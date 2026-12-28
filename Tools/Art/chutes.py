"""Verify six frame rates on fixed chutes and identify why each longer descent ended.

Use -NightCheck -NightChutes -NightSweepHz for the paired movement tests.
For the longer runs use the view plan as -NightTravelPlan with -NightSled,
-NightTravel=all, -NightSkin=kiko, -NightHz=60 and -NightNoFrames.
The buildings and woodland are from -NightLandscape on the same island.
"""

import argparse
import csv
import json
import math
import shutil
from collections import Counter
from itertools import product
from pathlib import Path

import numpy as np
from scipy.spatial import cKDTree
from scipy.spatial.transform import Rotation

ROOT = Path(__file__).resolve().parents[2]
SAVE = ROOT / "Saved"
REPORT = ROOT / "Proof/Validation/Island"
HZ = (24, 30, 45, 60, 90, 120)


def read_course(tag):
    with (SAVE / f"{tag}.csv").open() as source:
        rows = list(csv.DictReader(source))
    index = {(int(r["lane"]), int(r["hz"])): r for r in rows}
    assert len(rows) == len(index) and set(index) == set(product(range(120), HZ))
    log = (SAVE / f"{tag}.log").read_text()
    assert f"{len(index)} slides" in log
    assert all(int(r["entered"]) == 1 and int(r["restarted"]) == 0 for r in rows)
    return index


def pairs(old, new):
    before, after = read_course(old), read_course(new)
    common = ["x", "y", "z", "yaw", "course_cm", "degrees", "start_cm"]
    for k, a in before.items():
        b = after[k]
        assert all(a[field] == b[field] for field in common), (k, a, b)
        assert int(b["passed"]) == 1 and int(b["broken"]) == int(b["airborne"]) == 0
        assert (
            float(b["finish_cm"]) >= float(b["course_cm"]) and float(b["slowest"]) > 155
        )
        if a["passed"] == "1":
            assert all(
                a[field] == b[field]
                for field in ("finish_cm", "seconds", "slowest", "drop_cm")
            ), (k, a, b)
    assert "Night check completed OK" in (SAVE / f"{new}.log").read_text()
    steep = [k for k, b in after.items() if float(b["peak_contact"]) > 46.0]
    return {
        "routes": len(after) // len(HZ),
        "rates": list(HZ),
        "runs": len(after),
        "before": sum(int(a["passed"]) for a in before.values()),
        "after": len(after),
        "steep": len(steep),
        "recovered": sum(before[k]["passed"] == "0" for k in steep),
        "peak_degrees": max(float(r["peak_contact"]) for r in after.values()),
        "minimum_kmh": round(
            min(float(r["slowest"]) for r in after.values()) * 0.036, 2
        ),
    }


class Solids:
    def __init__(self, tag):
        with (SAVE / f"{tag}-solids.csv").open() as f:
            b = np.loadtxt((s[6:] for s in f if s.startswith("block,")), delimiter=",")
        self.c, self.e = b[:, 2:5], b[:, 5:8]
        self.rot = Rotation.from_quat(b[:, 8:]).inv().as_matrix()
        self.panels = b[:, 1].astype(int)
        self.tree = cKDTree(self.c)

    def contact(self, steps):
        # A crouched capsule is 120 cm tall with 38 cm endcaps. Sample the
        # 44 cm line between the two centres at 1 cm intervals and compute
        # distance to oriented collision boxes in the last few frames.
        j = np.asarray(self.tree.query_ball_point(steps[-1], 2500), dtype=int)
        assert len(j), steps
        p = (
            steps[:, None, :]
            + np.column_stack([np.zeros(45), np.zeros(45), np.arange(38, 83)])[
                None, :, :
            ]
        )
        local = np.einsum(
            "nki,npi->npk", self.rot[j], p.reshape(1, -1, 3) - self.c[j, None, :]
        )
        dist = (
            np.linalg.norm(
                np.maximum(0, np.abs(local) - self.e[j, None, :]), axis=2
            ).min(1)
            - 38.0
        )
        k = dist.argmin()
        return int(self.panels[j[k]]), round(float(dist[k]), 3)


def descents(tag, plan, solids):
    scenery = Solids(solids)
    with (SAVE / f"Views/{plan}.csv").open() as f:
        courses = {key: list(map(float, rest)) for key, *rest in csv.reader(f)}
    assert len(courses) == 120
    results = []
    for key, (x, y, yaw, length) in courses.items():
        a = np.genfromtxt(
            SAVE / "Shots" / tag / f"{key}.csv", names=True, delimiter=","
        )
        run = np.flatnonzero(a["slide"] >= 0)
        assert len(run) > 1 and np.all(np.diff(run) == 1), key
        start, end = run[0], run[-1]
        assert end + 1 < len(a), ("extend the route", key)
        v = a[run]
        assert np.max(v["fall"]) == 0, key
        assert abs(a[start]["station"] - 560) < 50, key
        row = {
            "lane": key,
            "x_cm": x,
            "y_cm": y,
            "yaw": yaw,
            "course_cm": length,
            "first": int(start),
            "last": int(end),
            "seconds": round(len(v) / 60.0, 3),
            "horizontal_m": round(
                float(np.hypot(np.diff(v["x"]), np.diff(v["y"])).sum()) * 0.01, 2
            ),
            "drop_m": round(float(v[0]["z"] - v[-1]["z"]) * 0.01, 2),
            "peak_degrees": round(math.degrees(math.atan(float(v["grade"].max()))), 2),
            "last_grade": float(v["grade"][-1]),
            "end": "runout",
            "panel": "",
            "gap_cm": "",
        }
        if row["last_grade"] > 0.1851:
            steps = np.column_stack([a[k][end - 3 : end + 2] for k in ("x", "y", "z")])
            panel, gap = scenery.contact(steps)
            assert 0 <= panel and gap < 1.5 and a["speed"][end + 1] < 155.1, (
                key,
                panel,
                gap,
            )
            row.update(end="obstacle", panel=panel, gap_cm=gap)
        results.append(row)
    stops = Counter(s["end"] for s in results)
    return {
        "runs": len(results),
        "outcomes": stops,
        "longest": max(results, key=lambda r: r["seconds"]),
        "max_obstacle_gap_cm": max(
            q["gap_cm"] for q in results if q["end"] == "obstacle"
        ),
    }, results


def main():
    arg = argparse.ArgumentParser(description=__doc__)
    for key in ("before", "after", "trace", "plan", "solids"):
        arg.add_argument(key)
    arg.add_argument("--publish", action="store_true")
    args = arg.parse_args()
    results = pairs(args.before, args.after)
    longer, rows = descents(args.trace, args.plan, args.solids)
    report = {
        "method": "Unreal movement and terrain collision. Each short run releases sprint, taps crouch for one frame and releases all controls. The 60 Hz travel runs hold forward, tap crouch once at 5.48 m and continue through the exit. All distances are horizontal except for vertical drop. Obstacle gaps compare the crouched capsule with oriented solids in the last frames. A collision requires both a speed below 1.55 m/s and a gap below 1.5 cm.",
        "short": results,
        "extended": longer,
        "inputs": {k: v for k, v in vars(args).items() if k != "publish"},
    }
    print(json.dumps(report, indent=2))
    if args.publish:
        for name, tag in (("ChutesBefore", args.before), ("ChutesAfter", args.after)):
            shutil.copyfile(SAVE / f"{tag}.csv", REPORT / f"{name}.csv")
        shutil.copyfile(SAVE / "Views" / f"{args.plan}.csv", REPORT / "ChuteRoutes.csv")
        with (REPORT / "ChuteEnds.csv").open("w", newline="") as out:
            w = csv.DictWriter(out, fieldnames=list(rows[0]))
            w.writeheader()
            w.writerows(rows)
        (REPORT / "Chutes.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
