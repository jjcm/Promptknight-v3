"""Check a suspect quadruped skull against its own pre-simplification surface.

Silhouette overlap misses holes that reveal the inside of the head. Look
for connected patches that moved *behind* solid material in multiple views.
An intentional opening in a helmet is open in both depths and costs nothing.
"""
from pathlib import Path
import argparse, json, shutil
import cv2
import numpy as np
import faceview, pose, studio


def deficit(original, fitted, scale):
    n = len(original)
    if original.shape != (n, n) or fitted.shape != original.shape or n < 128 or not scale > 0:
        raise ValueError("Mismatched depth buffers")
    # Discontinuities at the silhouette and steep flanks are expected.
    # Require dense, smoothly connected support in the original sculpture.
    depth = np.where(np.isfinite(original), original, -4*scale).astype("f")
    kernel = np.ones((5, 5), "u1")
    support = (cv2.dilate(depth, kernel) - cv2.erode(depth, kernel)) < .043*scale
    loss = np.isfinite(original) & support & (fitted < depth - .062*scale)
    y, x = np.ogrid[:n, :n]
    loss &= (np.abs(y/n - .443) < .192) & (np.abs(x/n - .50) < .277)
    islands = cv2.morphologyEx(loss.astype("u1"), cv2.MORPH_OPEN, np.ones((3, 3), "u1"))
    _, _, stats, _ = cv2.connectedComponentsWithStats(islands)
    return float(np.max(stats[1:, 4], initial=0) / n**2)


def inspect(raw, fitted, cam):
    n = 512
    scale = cam["step"]*cam["size"]
    center = np.array(cam["mid"])
    def depth(mesh):
        return studio.project(mesh, n, n, view, scale/n, n*.5, center, flat=True)[1]
    scores = []
    for turn in (0., -12., 12.):
        view = studio.camera(cam["yaw"]+turn, 2.)
        scores.append(round(deficit(depth(raw), depth(fitted), scale), 7))
    return dict(yaw=round(cam["yaw"], 3), deficit=scores,
                severe=sum(v > .0024 for v in scores) >= 2)


def original(actor, master, source, cam):
    import torch
    if master.stem != actor.key or source.stem != actor.key or actor.kind != "quadruped":
        raise ValueError("Unrelated master")
    raw = torch.load(master, map_location="cpu", weights_only=True)
    v = raw["vertices"].float().numpy()
    f = raw["faces"].int().numpy()
    if (v.ndim != 2 or f.ndim != 2 or v.shape[1] != 3 or f.shape[1] != 3 or
            not 0 < len(f) <= 18000000 or f.min() < 0 or f.max() >= len(v) or not np.isfinite(v).all()):
        raise ValueError("Invalid master")
    cfg = actor.meta["conversion"]
    src = studio.load(str(source))["v"]
    lo, hi = src.min(0), src.max(0)
    v = v[:, [1, 0, 2]]*np.array([-1., -1., 1.], "f")
    v = (v - np.float32((hi+lo)*.5)) @ np.asarray(cfg["rotation"], "f").T * np.float32(cfg["scale"])
    v[:, 2] += (hi[2]-lo[2])*.5*cfg["scale"]
    v[:, :2] -= np.array(cfg["offset_xy"])
    # Keep only the head and a safety margin. Never crop on depth near the
    # eyes or on the original mesh's bone weights, which may be asymmetric.
    axis = studio.camera(cam["yaw"], 0.)
    scale = cam["size"]*cam["step"]
    q = (v-np.float32(cam["mid"])) @ axis.astype("f")
    keep = ((np.abs(q[:, 0]) < scale*.61) & (np.abs(q[:, 1]) < scale*.35) &
            (np.abs(q[:, 2]) < scale*.78))
    remap = np.cumsum(keep, dtype="i4")-1
    f = remap[f[keep[f].all(1)]]
    v = v[keep]
    if len(f) < 200:raise ValueError("Skull registration failed")
    return dict(v=v, f=f, n=np.zeros_like(v), uv=np.zeros((len(v), 2), "f"),
                tex=np.full((4, 4, 3), 128, "u1"))


def main():
    p = argparse.ArgumentParser()
    p.add_argument("action", choices=["inspect", "pose", "confirm"])
    for key in ["bind", "source", "master", "home", "stage"]:p.add_argument(key, type=Path)
    p.add_argument("--drawing", type=Path)
    opt = p.parse_args()
    stage, portrait = opt.stage, opt.stage/"Portrait"
    cv2.setNumThreads(1)
    if opt.action == "pose":
        actor = pose.Actor(stage/"Skin")
        if not faceview.look(actor, portrait):raise ValueError("Missing recovered face")
        if opt.drawing:
            (stage/"Calibration").mkdir(exist_ok=True)
            shutil.copyfile(opt.drawing, stage/"Calibration/portrait.png")
        return
    prev = pose.Actor(opt.bind)
    cam = json.loads((opt.home/"portrait.json").read_text())
    raw = original(prev, opt.master, opt.source, cam)
    if opt.action == "inspect":
        report = inspect(raw, prev.surface(), cam)
        print("Measured skull loss", report, flush=True)
        faceview.write(stage/"skull.json", report)
        return
    import ocular
    new = pose.Actor(stage/"Skin")
    after = inspect(raw, new.surface(), cam)
    faceview.write(stage/"restored.json", after)
    before = json.loads((stage/"skull.json").read_text())
    if after["severe"] or np.median(after["deficit"]) > .25*np.median(before["deficit"]):
        raise ValueError("A facial opening remains in the new contour")
    boxes = json.loads((portrait/"boxes.json").read_text())
    if not before["severe"] or new.kind != prev.kind or new.key != prev.key:
        raise ValueError("Recovery lacks a damaged source skull")
    fit = ocular.save(new, portrait)
    if (not fit or min(e["coverage"] for e in fit[1]["eyes"]) < .94) and opt.drawing:
        import animal_face
        fit = animal_face.recover(new, portrait, stage/"Calibration", opt.drawing)
    if boxes.get("type") not in ("animal", "creature") or not fit or len(fit[1]["eyes"]) != 2:
        raise ValueError("Both animal eyes must fit the recovered face")
    if min(e["coverage"] for e in fit[1]["eyes"]) < .94:
        raise ValueError("Unsupported eye socket")


if __name__ == "__main__":
    main()
