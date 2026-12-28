"""Survey snow against different soils in real, lit overhead game frames.

Run shoreline.py and groundcheck.py --plan before --plan. Capture with
-NightExercise=survey -NightViews=snowline -NightStillFrames=19.
Scores describe the appearance including shadows and planting. They are
estimates for comparing renders taken with identical lenses and lighting.
"""
from pathlib import Path
import argparse
import json
import math

import cv2
import numpy as np
from scipy import ndimage as nd
from scipy.spatial import cKDTree

from shoreline import atlas, CELL, HALF, ROOT, TITLES

STEPS = (4, 12, 23, 34, 50, 66, 77, 88, 96)
# Pale salt cannot be separated reliably by green excess. Inspect the
# Salt/Snow seam in the existing ground, overhead and aerial views.
NEIGHBOURS = (0, 2, 7)
HEIGHT = 15.90
FOV = 74
SPAN = 2 * HEIGHT * math.tan(math.radians(FOV * .5))


def plan():
    folder = ROOT / "Content/Archipelago"
    _, land = atlas(folder / "Lantern.pni")
    forest = np.fromfile(folder / "Copse.pnf", offset=12, dtype=[("p", "<f4", 2), ("rest", "u1", 16)])
    openings = cKDTree(forest["p"] * .01)
    height = land["z"] * .01
    weights = land["w"].astype(float)
    weights /= np.maximum(1, weights.sum(2, keepdims=True))
    snow = weights[:, :, 1]
    slope = nd.maximum_filter(np.hypot(*np.gradient(height, CELL)), size=5)
    centers = []
    views = []

    def choose(ij, score, clearance):
        if not len(ij):
            raise ValueError("No suitable field for the requested climate")
        xy = ij[:, ::-1] * CELL - HALF
        scores = np.minimum(26., openings.query(xy)[0]) - np.minimum(60., 58. * slope[tuple(ij.T)]) + score
        if centers:
            scores -= np.maximum(0., clearance - cKDTree(centers).query(xy)[0])
        best = np.argmax(scores)
        centers.append(xy[best])
        return xy[best]

    for k in NEIGHBOURS:
        field = (land["z"] > 400) & (land["clear"] > 1700) & (land["road"] > 1650) & (weights[:, :, k] + snow > .97)
        for pct in STEPS:
            indices = np.argwhere(field & (np.abs(snow - pct * .01) < .032) & (weights[:, :, k] > .005))
            score = -np.abs(snow[tuple(indices.T)] - pct * .01) * 126
            x, y = choose(indices, score, 34.)
            label = f"Patch{TITLES[k]}{pct:02d}"
            views.append(f"{label},{x*100:.2f},{y*100:.2f},{HEIGHT*100:.0f},-90,0,{FOV}")
    third = np.sort(weights, axis=-1)[:, :, -3]
    for k in range(4):
        indices = np.argwhere((height > 3) & (third > .195) & (land["road"] > 900) & (land["clear"] > 1350))
        x, y = choose(indices, third[tuple(indices.T)] * 56, 200.)
        views.append(f"Triple{k},{x*100:.2f},{y*100:.2f},4600,-77,0,74")
    folder = ROOT / "Saved/Views"
    for name in ("earth", "seams"):
        views.extend((folder / f"{name}.csv").read_text().splitlines())
    (folder / "snowline.csv").write_text("\n".join(views) + "\n")
    print("Planned", len(views), "views")


def sample(file):
    src = cv2.imread(str(file), cv2.IMREAD_COLOR)
    if src is None or src.shape[1] < 640:
        raise ValueError(f"Missing or too small: {file}")
    # Average fine flowers and grass stems under 7 cm.
    im = cv2.resize(src, (360, 203), interpolation=cv2.INTER_AREA)
    return cv2.medianBlur(im, 3).astype(float)


def scores(im, region):
    b, g, r = im.transpose(2, 0, 1)
    if region == "Moon":
        # Ultraviolet turf has a large blue excess even in open sun.
        return (g - b + 76.) / 57.
    # Green excess survives changes of exposure and subtracts most of
    # the value variation caused by slopes. Shadows bias this high.
    return 1. - (g - b + 4.) / (110. if region == "Tea" else 70.)


def measure(folder, region, pct):
    name = f"Patch{region}{pct:02d}"
    values = scores(sample(folder / (name + ".png")), region)
    mask = nd.binary_opening(values > .68, iterations=2)
    # The interior distance at a typical white pixel increases with
    # drift size. Padding limits the width to what is visible.
    widths = nd.distance_transform_edt(np.pad(mask, 1))[1:-1, 1:-1][mask] * (2 * SPAN / mask.shape[1])
    # Look for unequivocal changes between neighbours 54 cm apart. A
    # uniform intermediate pigment will have little edge contrast.
    delta = np.concatenate([np.abs(values[8:] - values[:-8]).ravel(),
                            np.abs(values[:, 8:] - values[:, :-8]).ravel()])
    return dict(name=name, climate=pct, snow=round(float(mask.mean()), 4),
                innerDiameterM=round(float(np.median(widths)) if widths.size else 0., 3),
                localEdges=round(float(np.mean(delta > .4)), 5),
                twoTones=round(float(2 * min(np.mean(values > .75), np.mean(values < .35))), 4))


def review(folder, output):
    rows = []
    for k in NEIGHBOURS:
        name = TITLES[k]
        batch = [measure(folder, name, pct) for pct in STEPS]
        rows.extend(batch)
        for key in ("snow", "innerDiameterM", "localEdges", "twoTones"):
            print(name, key, *[round(r[key], 3) for r in batch])
    output.parent.mkdir(exist_ok=True, parents=True)
    output.write_text(json.dumps(rows, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--plan", action="store_true")
    parser.add_argument("--shots", type=Path)
    parser.add_argument("--out", type=Path, default=ROOT / "Saved/Reach/Shore/snowline.json")
    args = parser.parse_args()
    if args.plan:
        plan()
    if args.shots:
        review(args.shots, args.out)
