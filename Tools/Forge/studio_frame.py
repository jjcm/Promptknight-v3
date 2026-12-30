"""Detect clipped concepts before sculpting. Never fill in a missing body part."""

BORDER = 6
REASONS = ('frame_cut', 'feet_fused', 'split_subject', 'no_subject')
PROFILES = {'wider_view': 11327, 'spaced_view': 15731}


def margin(mask):
    import numpy as np
    ys, xs = np.nonzero(mask)
    if not xs.size:
        return -1
    return int(min(xs.min(), ys.min(), mask.shape[1]-1-xs.max(), mask.shape[0]-1-ys.max()))


def quiet_margin(image, distance, white):
    """Rescue *complete* figures that only lack the blank studio surround.

    Look at the unmodified pixels using a stricter cutoff than the cutout.
    Neither raising the alpha threshold nor eroding the mask is allowed to
    turn a clipped plate into an acceptable one. Leave uncertain edges alone.
    """
    import numpy as np
    if np.min(white) < 228 or np.ptp(white) > 14:
        return image, distance, 0
    rim = max(distance[0].max(), distance[-1].max(), distance[:,0].max(), distance[:,-1].max())
    if not np.isfinite(rim) or rim > 20:
        return image, distance, 0
    h, w = distance.shape
    if min(h,w) < BORDER * 4:
        return image, distance, 0
    # Most images have ample room already. Check the narrow rim only.
    if max(distance[:BORDER].max(),distance[-BORDER:].max(),
           distance[:,:BORDER].max(),distance[:,-BORDER:].max()) <= 22:
        return image, distance, 0
    pad = max(8, round(.045 * min(h,w)))
    framed = np.empty((h+pad*2,w+pad*2,3),dtype=image.dtype)
    framed[:] = white
    framed[pad:-pad,pad:-pad] = image
    return framed, np.pad(distance, pad), pad


def redraw(profile, kind, text):
    if profile not in PROFILES:
        return text
    direction = ("Wide product photograph. A single whole character, centered and entirely visible. "
                 "Pull the camera far back. The figure fills only the middle two thirds of the image. "
                 "A generous band of empty pure white studio space surrounds it on all four sides. ")
    if profile == 'spaced_view':
        direction += ("The body is continuous. Every attachment joins it with solid material. "
                      "Its outer tips are all separate and fully inside the frame. ")
        if kind == 'biped':
            direction += ("Feet planted wide apart, white space between the legs down to the floor. "
                          "Wrists well outside the hips. Both hands and both soles are fully visible. ")
    return direction + text + " Full length, white margins above, below and on both sides."


def placement(reasons):
    """Choose the second slate from measurements of the rejected originals."""
    return 'wider_view' if reasons.count('frame_cut') >= 2 else 'spaced_view'
