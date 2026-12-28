"""Derive a display phosphor from the fitted screen. Motion stays on
the same tracked lid curve and gaze components as the original take."""

import re
import numpy as np


def panel(a):
    return a is not None and a.kind == "hover" and a.aux.get("rigid", False)


def color(a, profile):
    text = a.spec.get("original", "") + " " + a.spec.get("prompt", "")
    # Prefer an explicit eye color, never the casing, joystick or trim.
    swatches = dict(
        mint=[86, 255, 198],
        jade=[63, 242, 167],
        turquoise=[41, 237, 212],
        green=[125, 255, 103],
        lime=[198, 255, 68],
        violet=[172, 116, 255],
        cyan=[72, 239, 255],
        blue=[79, 163, 255],
        white=[236, 255, 255],
        pink=[255, 105, 193],
        amber=[255, 184, 61],
        yellow=[255, 226, 61],
        red=[255, 50, 79],
        purple=[180, 101, 255],
        orange=[255, 144, 45],
    )
    hue = re.search(
        r"\b("
        + "|".join(swatches)
        + r")\s+(?:(?:neon|led|digital|glowing|screen|light)\s+){0,2}eyes?\b",
        text,
        re.I,
    )
    if hue:
        return np.array(swatches[hue[1].lower()], float)
    c = np.array(profile[3:6], float)
    return 255.0 * np.clip(c / max(1.0, c.max()), 0.45, 1.0) ** 2.9


def texture(a, profile, x, v, y, aim, edge):
    tint = color(a, profile)
    # Static screen lines are very faint. Shift the brighter center of
    # the illuminated area to follow the take's actual direction of gaze.
    d = (x - 0.5 - aim[0] * 1.38) ** 2 + (y - aim[1] * 1.49) ** 2
    lum = 0.79 + 0.22 * np.exp(-10.0 * d) + 0.017 * np.cos(97.0 * y)
    pixel = lum[:, :, None] * tint
    fade = np.clip((edge - 0.011) / 0.056, 0.0, 1.0)
    return np.clip(7.0 + (pixel - 7.0) * fade[:, :, None], 0.0, 255.0).astype("u1")
