"""Check loaded, turning buggies on real terrain and preserve the route coordinates.

From the project root build the editor with bash Tools/ue.sh editor.
Pass --commands to see one way to record each batch. --publish copies
the data for the eight-region report into Proof/Validation/Island.
"""

import argparse
import csv
import io
import itertools
import json
import math
import re
from collections import Counter
from statistics import median

from hills import NAMES, PROOF, SAVE

RATES = (24, 30, 45, 60, 90, 120)
SEEDS = (412095, 56781, 3693, 3579003, 106199)
FOLDER = PROOF / "Validation" / "Island"


def collect(tag):
    log = (SAVE / f"{tag}.log").read_text()
    assert "Night check completed OK" in log and "-NightSwitchbacks" in log
    seed = int(m[1]) if (m := re.search(r"NightRoadSeed=(\d+)", log)) else 412095
    count = int(m[1]) if (m := re.search(r"NightBends=(\d+)", log)) else 8
    assert (
        f"Switchbacks {count * 8}/{count * 8} sites, {count * 48} tests, 0 failed"
        in log
    )
    with (SAVE / f"{tag}.csv").open() as f:
        rows = [dict(seed=seed, **row) for row in csv.DictReader(f)]
    keys = Counter((int(r["region"]), int(r["site"]), int(r["hz"])) for r in rows)
    assert keys == Counter(itertools.product(range(8), range(count), RATES))
    sites = {}
    for r in rows:
        k = (r["region"], r["site"])
        start = (r["x"], r["y"], r["yaw"], r["hand"])
        assert sites.setdefault(k, start) == start
        assert int(r["hand"]) == (1 if int(r["site"]) % 2 else -1)
        assert r["safe"] == r["still"] == "1"
        assert 59 < float(r["turn"]) < 82 and float(r["restart_cm"]) > 706
        assert float(r["launch_cm_s"]) > 250 and float(r["loss_cm_s"]) < 185
        assert r["hp"] == "460" and float(r["rise_cm"]) > 0
        assert all(math.isfinite(float(x)) for x in r.values())
    return rows


def stats(rows):
    def series(k):
        return [float(r[k]) for r in rows]

    grades = series("stop_grade")
    uphill = sum(g > 0 for g in grades)
    return {
        "sites": len({(r["x"], r["y"]) for r in rows}),
        "trials": len(rows),
        "uphillAtBrakeRelease": uphill,
        "levelOrDippingAtBrakeRelease": len(rows) - uphill,
        "maxStartAngleDeg": round(math.degrees(math.atan(max(grades))), 2),
        "medianStartAngleDeg": round(math.degrees(math.atan(median(grades))), 2),
        "minRestartMeters": round(min(series("restart_cm")) * 0.01, 3),
        "minRiseMeters": round(min(series("rise_cm")) * 0.01, 3),
        "maxSpeedLossCmPerSecond": max(series("loss_cm_s")),
        "airFrames": sum(map(int, series("air"))),
        "minHP": int(min(series("hp"))),
    }


def check(tags, publish):
    rows = [row for tag in tags for row in collect(tag)]
    summary = stats(rows)
    assert summary["sites"] * len(RATES) == summary["trials"]
    report = {
        "method": (
            "A seated driver starts 68 degrees across the local uphill direction, accelerates "
            "with full steering lock, brakes for one second and then holds the accelerator "
            "for 1.65 seconds rounded up to a whole frame. The same starts run on six clocks. "
            "Every path gains elevation after the restart. A dip at the brake point counts "
            "separately. Terrain, water and scenery checks choose a clear strip before driving."
        ),
        "units": (
            "World positions, distance and lift are in cm. Heading and turn use degrees. "
            "Grade is vertical change per horizontal cm along the buggy's heading. "
            "Launch speed is measured after half a second. Speed loss is the largest "
            "decrease between frames under power. Air counts frames without ground contact."
        ),
        "sources": tags,
        "rates": RATES,
        "all": summary,
        "regions": {
            label: stats([r for r in rows if int(r["region"]) == i])
            for i, label in enumerate(NAMES)
        },
    }
    print(summary)
    if publish:
        assert {int(r["seed"]) for r in rows} == set(SEEDS)
        assert all(r["sites"] == 104 for r in report["regions"].values())
        buf = io.StringIO()
        writer = csv.DictWriter(buf, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
        (FOLDER / "Switchbacks.csv").write_text(buf.getvalue())
        (FOLDER / "Switchbacks.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tags", nargs="*")
    parser.add_argument("--publish", action="store_true")
    parser.add_argument("--commands", action="store_true")
    args = parser.parse_args()
    if args.commands:
        for i, seed in enumerate(SEEDS):
            tag = f"switchback{i + 1}"
            print(
                "bash Tools/ue.sh capture -nullrhi -NightCheck -NightGarage -NightSwitchbacks"
                f" -NightBends={24 if i else 8} -NightRoadSeed={seed}"
                f" -NightOut={tag} -NightCache={tag} >Saved/{tag}.log 2>&1"
            )
    elif args.tags:
        check(args.tags, args.publish)
    else:
        parser.print_help()
