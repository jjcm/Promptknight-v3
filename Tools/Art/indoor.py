"""Compare real stair and chest visits with an earlier Unreal build.

Run both with -NightVisit -NightLenses -NightFrameAudit -NightHz=30. The
compared lens is always the one driving the view in that build. Validate
identical walks, aim, loot interaction and body samples before comparing
the projection in the 83 degree, 16:9 game view.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path

import numpy as np

from doorways import ISLAND, ROOT
from roster import expected_cast

SAVED = ROOT / "Saved"
CONTROL = SAVED / "QA/Bevel315/Saved/Shots"
VERSIONS = ("0.3.15", "0.3.16")
WALK = "frame,seconds,x,y,z,end_cm,yaw,pitch,speed,ascending,open,eye_x,eye_y,eye_z,hidden"
SAMPLES = "frame,lens,guard,climbing,inside,total,head,heads,trunk,trunks,near"
LENS = "frame,lens,x,y,z,hidden,microseconds,tool_side,tool_rise,tool_depth,head_side,head_rise,head_depth"


def table(file, header):
    with file.open() as f:
        assert f.readline().strip() == header, file
        rows = np.loadtxt(f, delimiter=",", ndmin=2)
    assert rows.shape[1] == len(header.split(",")) and np.isfinite(rows).all(), file
    return rows


def read(folder):
    walk = table(folder/"walk.csv", WALK)
    n = len(walk)
    assert n > 90 and np.array_equal(walk[:, 0], np.arange(n))
    assert np.allclose(np.diff(walk[:, 1]), 1/30, rtol=0, atol=.00002)
    assert np.array_equal(np.unique(walk[:, 10]), [0, 1]) and np.all(np.diff(walk[:, 10]) >= 0)

    def live(name, header):
        rows = table(folder/name, header)
        selected = rows[rows[:, 1] == 2]
        assert np.array_equal(selected[:, 0], walk[:, 0]), folder
        return selected

    cam, geo = live("lens.csv", LENS), live("frame.csv", SAMPLES)
    assert np.array_equal(geo[:, 2], cam[:, 5]) and np.array_equal(geo[:, 2], walk[:, -1]), folder
    assert np.allclose(cam[:, 2:5], walk[:, 11:14], rtol=0, atol=.015), folder
    assert (geo[:, 5] == 1024).all() and (geo >= 0).all()
    for j in (4, 6, 8):
        assert (geo[:, j] <= geo[:, j+1]).all()
    assert (geo[:, 10] <= geo[:, 4]).all()
    guard = geo[:, 2] != 0
    last = np.maximum.accumulate(np.where(guard, walk[:, 1], -1))
    held = walk[:, 1] - last < .13
    fraction = geo[:, 4] / geo[:, 5]
    depth = cam[:, 9]
    close = (depth > 0) & (depth < 185)
    bell = (depth > 0) & (np.hypot(cam[:, 7], cam[:, 8]) < 16 + .028*depth)
    fields = {
        "guard": guard, "includingHold": held, "outside": fraction == 0,
        "maskedOrOutside": held | (fraction == 0),
        "belowTenPercent": fraction < .1, "belowHalf": fraction < .5,
        "noHeadOrCore": (geo[:, 6] + geo[:, 8]) == 0,
        "pointsUnder35cm": geo[:, 10] > 0, "nearTool": close, "nearToolAtCentre": close & bell,
        "toolAtCentre": bell,
    }
    return walk, geo, fraction, fields


def match(a, b):
    assert np.array_equal(a[0][:, :11], b[0][:, :11]), "Route or aim changed"
    # Total, sampled head and trunk counts, and vault state must also match.
    assert np.array_equal(a[1][:, [3, 5, 7, 9]], b[1][:, [3, 5, 7, 9]]), "Body samples changed"


def cases(root, prefix):
    results = {}
    for i in range(1, 8):
        tag = f"{prefix}{i}"
        dirs = sorted(root.glob(tag + "_*"))
        assert dirs, tag
        for folder in dirs:
            number, name = folder.name[len(tag)+1:].split("_", 1)
            pair = int(number), name
            assert pair not in results
            results[pair] = folder
    assert set(results) == {(j, k) for j in ISLAND for k in expected_cast()}
    return results


def summary(sequence):
    frames = sum(x["frames"] for x in sequence)
    info = dict(frames=frames)
    for name in sequence[0]:
        if name in {"walk", "actor", "frames", "opening", "share", "peakCm"}:
            continue
        info[name] = sum(x[name] for x in sequence)
    info.update(routesHidden=sum(x["guard"] > 0 for x in sequence),
                routesOutOfView=sum(x["maskedOrOutside"] > 0 for x in sequence),
                averageSampleFraction=round(sum(x["share"] * x["frames"] for x in sequence)/frames, 6),
                peakStepCm=max(x["peakCm"] for x in sequence))
    return info


def report(before, after, output, clean):
    sets = cases(CONTROL, before), cases(SAVED/"Shots", after)
    stats = {v: [] for v in VERSIONS}
    matches = hashlib.sha256()
    for route in sorted(sets[0]):
        trials = [read(paths[route]) for paths in sets]
        match(*trials)
        matches.update(json.dumps(route).encode())
        matches.update(trials[0][0][:, :11].astype("<f8").tobytes())
        for version, (walk, _, fraction, masks) in zip(VERSIONS, trials, strict=True):
            movement = np.linalg.norm(np.diff(walk[:, 11:14], axis=0), axis=1)
            stats[version].append(dict(
                walk=route[0], actor=route[1], frames=len(walk), opening=int(np.argmax(walk[:, 10])),
                share=float(fraction.mean()), peakCm=round(float(movement.max()), 3),
                **{name: int(mask.sum()) for name, mask in masks.items()}))
    totals = {v: summary(rows) for v, rows in stats.items()}
    if clean:
        assert totals[VERSIONS[1]]["maskedOrOutside"] == 0, totals[VERSIONS[1]]
    output.parent.mkdir(exist_ok=True, parents=True)
    with output.with_suffix(".csv").open("w") as target:
        writer = csv.DictWriter(target, fieldnames=["version", *stats[VERSIONS[0]][0]])
        writer.writeheader()
        for version, rows in stats.items():
            writer.writerows({"version": version, **row} for row in rows)
    data = dict(prefixes=[before, after], actors=len(expected_cast()), rooms=len(ISLAND),
                routes=len(sets[0]), hz=30, matched=WALK.split(",")[:11],
                movementHash=matches.hexdigest(), summary=totals,
                method="Unreal measured the playing camera on identical ascents to stocked rooms. "
                "A hide means the local guard fired. Reveal adds 130 ms. Outside means none of 1,024 "
                "posed surface samples projected into the viewport. Neither test measures occlusion "
                "by furniture. Tool proximity uses the hammer centre within 185 cm of the camera "
                "and a 16 cm plus 2.8% of depth radius around the reticle.")
    output.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")
    print(json.dumps(totals, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", default="inside15")
    parser.add_argument("--after", default="inside16")
    parser.add_argument("--require-clear", action="store_true")
    parser.add_argument("--out", type=Path, default=ROOT/"Proof/Validation/Island/Indoor316.json")
    args = parser.parse_args()
    report(args.before, args.after, args.out, args.require_clear)
