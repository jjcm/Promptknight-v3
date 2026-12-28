"""Recover facial anchors on a verified, remeshed quadruped.

Use only the original concept and the same sculpt. Both cameras must find
a pair, with a visible socket on the head for each proposed eye. No change
to the neutral shape, joint layout or animation curves is permitted here.
"""
import json
import cv2
import numpy as np
from scipy import ndimage as ndi
import studio, ocular, faceview, eyelids, pose, facecues, fitcheck, pigment


def ramp(value):
    x = np.clip(value, 0., 1.)
    return x*x*(3. - 2.*x)


def source_boxes(image, detection):
    # Unlike a portrait, the head may be far to one side in full body
    # art. Check in actual pixels so portrait and landscape art both work.
    if detection.get("type") not in ("animal", "creature"):
        raise ValueError("No paired animal eyes in concept")
    h, w, channels = image.shape
    boxes = np.asarray(detection.get("eyes", []), float)
    if (channels != 4 or boxes.shape != (2, 4) or not np.isfinite(boxes).all() or
            boxes.min() < 3 or boxes.max() > 997):
        raise ValueError("Invalid concept boxes")
    boxes = boxes[np.argsort(boxes[:, 0])]*[w, h, w, h]/1000.
    sizes = boxes[:, 2:] - boxes[:, :2]
    mid = boxes[:, :2] + sizes*.5
    gap, rise = mid[1] - mid[0]
    if (gap < max(32, w*.04) or gap > w*.71 or abs(rise) > .18*gap or
            sizes.min() < max(10., gap*.085) or sizes.max() > .81*gap or
            (sizes.max(0) > 1.66*sizes.min(0)).any() or
            np.any(sizes[:, 0] < .54*sizes[:, 1]) or np.any(sizes[:, 0] > 2.95*sizes[:, 1])):
        raise ValueError("Unreliable spacing or foreshortening")
    for x, y, r, b in np.rint(boxes).astype(int):
        patch = image[y:b, x:r]
        light, high = np.quantile(patch[:, :, :3].mean(2), [.08, .985])
        if np.mean(patch[:, :, 3] > 220) < .98 or high-light < 49:
            raise ValueError("Eye is occluded or has no detail")
    return boxes


def center(image, box):
    # Favor local glints inside the detected eyeball over a large marking
    # on the coat. Bound the offset even with a strong off-axis reflection.
    middle = (box[:2]+box[2:])*.5
    span = box[2:]-box[:2]
    grid = np.mgrid[-.52:.52:101j, -.52:.52:101j][::-1].transpose(1, 2, 0)
    light = eyelids.sample(image, middle+grid*span).mean(2)
    detail = ndi.gaussian_filter(light, 2.) - ndi.gaussian_filter(light, 9.)
    weight = np.clip(detail/32., 0, 1)**2*ramp((.48-np.linalg.norm(grid, axis=2))/.17)
    delta = (grid*weight[:, :, None]).sum(axis=(0, 1))/max(1., weight.sum())
    return middle+np.clip(delta, -.17, .17)*span*.79


def anchor(actor, mesh, screen, eyes, spacing, step, front):
    """Transfer stray ear weights at the face. Fade to zero behind the skull."""
    head = actor.index["head"]
    ears = [actor.index[k] for k in ("earL", "earR")]
    x, y = ((screen[:, :2]-eyes.mean(0))/spacing).T
    z = (screen[:, 2]-front)/(step*spacing)
    keep = ramp((1.31-np.abs(x))/.42)*ramp((1.45-np.abs(y))/.51)*ramp((z+1.26)/.68)
    weights = np.zeros((len(screen), len(actor.names)))
    np.add.at(weights, (np.arange(len(screen))[:, None], mesh["joints"]), mesh["weights"])
    for point in eyes:
        near = (np.linalg.norm(screen[:, :2]-point, axis=1) < .2*spacing) & (np.abs(z) < .3)
        if near.sum() < 12 or np.quantile(weights[near][:, [head, *ears]].sum(1), .1) < .90:
            raise ValueError("Socket projects onto another body part")
    moved = weights[:, ears]*keep[:, None]
    weights[:, ears] -= moved
    weights[:, head] += moved.sum(1)
    # Don't reorder unrelated vertices or alter the rig's influence budget.
    touched = moved.sum(1) > 1.e-7
    if not touched.any():
        return 0
    order = np.argsort(-weights[touched], axis=1, kind="stable")[:, :4]
    top = np.take_along_axis(weights[touched], order, axis=1)
    if top.sum(1).min() < .96:
        raise ValueError("Weight overflow")
    mesh["weights"][touched] = top/top.sum(1, keepdims=True)
    mesh["joints"][touched] = order
    return int(touched.sum())


def transfer(mesh, screen, depth, drawing, source, eyes, step):
    """Use the measured camera baseline for scale and roll. Limit the
    transfer to the front visible layer around each eye, including UV seams.
    """
    n = len(mesh["tex"])
    vertices = np.ascontiguousarray(np.c_[mesh["uv"]*n-.5, screen], "f")
    faces = np.ascontiguousarray(mesh["f"], "i4")
    samples = np.zeros((n, n, 3), "f")
    used = np.zeros((n, n), "u1")
    studio.raster("attributes")(used.ctypes.data, samples.ctypes.data, n, n,
                                vertices.ctypes.data, faces.ctypes.data, len(faces), None, 5, 3)
    axis = eyes[1]-eyes[0]
    span = np.linalg.norm(axis)
    x, y = axis/span
    basis = np.array([[x, y], [-y, x]])
    a, b = source[1]-source[0]
    transform = np.array([[a, b], [-b, a]])
    ink = mesh["tex"].copy()
    counts = []
    for target, point in zip(eyes, source):
        ty, tx = np.nonzero((used == 1) & (np.abs(samples[:, :, 0]-target[0]) < span*.42) &
                            (np.abs(samples[:, :, 1]-target[1]) < span*.32))
        xy = samples[ty, tx, :2]
        local = ((xy-target)/span)@basis.T
        face = point+local@transform
        mark = eyelids.sample(drawing, face)
        error = np.abs(eyelids.sample(depth, xy)-samples[ty, tx, 2])
        region = np.linalg.norm(local/[.412, .298], axis=1)
        gain = ramp((1.-region)/.49)*ramp((mark[:, 3]-196)/56.)
        gain *= ramp((.066*span*step-error)/(.054*span*step))
        gain[~np.isfinite(gain) | (face < 0).any(1) |
             (face >= drawing.shape[1::-1]).any(1)] = 0.
        counts.append(int((gain > .5).sum()))
        if counts[-1] < 64:
            raise ValueError("Insufficient visible texels for an eye")
        tint = ink[ty, tx].astype("f")
        ink[ty, tx] = np.clip(np.rint(tint+(mark[:, :3]-tint)*gain[:, None]), 0, 255)
    y, x = ndi.distance_transform_edt(used == 0, return_distances=False, return_indices=True)
    mesh["tex"] = ink[y, x]
    return counts


def recover(actor, folder, calibration, drawing):
    read = lambda path: json.loads(path.read_text())
    if actor.kind != "quadruped" or pigment.sha(drawing) != pigment.sha(calibration/"portrait.png"):
        raise ValueError("Unrelated facial reference")
    detection = read(folder/"boxes.json")
    scene = eyelids.render(actor, folder)
    if detection.get("type") not in ("animal", "creature") or scene is None:
        raise ValueError("Missing portrait pair")
    image, depth, camera, pivot, pair, step = scene
    art = cv2.imread(str(drawing), -1)
    if art is None or art.ndim != 3 or art.shape[2] != 4 or art.dtype != np.uint8:
        raise ValueError("Need an original cutout with alpha")
    art = art[:, :, [2, 1, 0, 3]]
    src = source_boxes(art, read(calibration/"boxes.json"))
    source = np.array([center(art[:, :, :3], box) for box in src])
    eyes = np.array([center(image, box) for box in pair])
    spacing = np.linalg.norm(eyes[1]-eyes[0])
    distance = np.linalg.norm(source[1]-source[0])
    support = eyelids.sample(depth, eyes)
    if (not np.isfinite(support).all() or np.ptp(support) > .25*step*spacing or
            abs(eyes[1, 1]-eyes[0, 1]) > .2*spacing or
            abs(source[1, 1]-source[0, 1]) > .23*distance):
        raise ValueError("Eyes do not share a visible frontal plane")
    mesh = actor.surface()
    screen = (mesh["v"]-pivot)@camera
    screen[:, :2] = screen[:, :2]/step+len(depth)*.5
    count = anchor(actor, mesh, screen, eyes, spacing, step, np.median(support))
    texels = transfer(mesh, screen, depth, art, source, eyes, step)
    extent = np.clip((src[:, 2:]-src[:, :2])/distance, [.20, .16], [.325, .211])*spacing
    boxes = np.rint(np.c_[eyes-.5*extent, eyes+.5*extent]*1000/len(depth)).astype(int)
    updated = dict(type=detection["type"], eyes=boxes.tolist())
    if facecues.boxes(updated) is None:
        raise ValueError("Projected eyelids are not a valid pair")
    skin = actor.folder
    np.savez(skin/"surface.npz", **mesh)
    if not fitcheck.probe(actor.key, skin):
        raise ValueError("Face weights failed the deformation check")
    # Retain the solved camera, even if the new facial weights changed
    # the distribution of vertices from which its yaw was estimated.
    final = pose.Actor(skin)
    portrait, _ = faceview.draw(final, read(folder/"portrait.json"))
    if not cv2.imwrite(str(folder/"portrait.png"), portrait[:, :, ::-1]):
        raise ValueError("Could not write corrected portrait")
    faceview.write(folder/"boxes.json", updated)
    info = read(skin/"felt.json")
    info["facial_transfer"] = dict(reference=pigment.sha(drawing), anchors=count, texels=texels,
                                    detection=detection, calibration=pigment.sha(calibration/"boxes.json"))
    faceview.write(skin/"felt.json", info)
    fit = ocular.save(final, folder)
    if not fit or min(e["rigid"] for e in fit[1]["eyes"]) < .90:
        raise ValueError("Facial animation is detached from the skull")
    return fit
