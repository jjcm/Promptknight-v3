"""Check what the one-piece sculpt would omit, using the existing component pass.

An artist can draw an apparently complete body with clear studio background
between torso and hips. Looking at the cutout alone hides that error. Measure
the other regions before the mask is reduced to its largest island.
"""
import numpy as np


def from_components(stats, main, pixels):
    # OpenCV lists background at index zero. Filter cheap area bounds before
    # iterating, even for a stippled subject with thousands of tiny specks.
    x, y, w, h, area = map(int, stats[main])
    substantial = np.flatnonzero(stats[:, 4] >= max(.12 * area, .012 * pixels))
    omitted = []
    for i in substantial:
        if i == 0 or i == main:
            continue
        u, v, s, t, mass = map(int, stats[i])
        # Ignore a floor shadow, or a highlight enclosed inside the body.
        if s < w * .12 or t < h * .12:
            continue
        width = max(x+w, u+s) - min(x, u)
        height = max(y+h, v+t) - min(y, v)
        extent = max(1-w/width, 1-h/height)
        if extent < .18:
            continue
        omitted.append(dict(relative_area=round(mass/area, 5), missing_extent=round(extent, 5)))
    return max(omitted, key=lambda item: item['relative_area'], default=None)


def eligible(choices):
    """Rank complete drawings before any retries, within the original budget."""
    whole = {i: item for i, item in choices.items() if 'detached' not in item}
    if whole:
        return whole
    # A small floating accessory in every drawing can still leave a viable
    # body. For two disconnected halves there is no safe part to publish.
    return {i: item for i, item in choices.items()
            if item['detached']['relative_area'] < .4}
