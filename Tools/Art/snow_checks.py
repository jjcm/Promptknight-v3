"""Check the Snowcap shoulder drives, physical obstacles and door clearances.

Use editor captures with -NightCheck -nullrhi -NightGarage and -NightOut=TAG.
The two shoulder captures also take -NightGradeTour -NightSnowCrown -NightSnowLanes=8.
Use -NightGradeTour -NightSnowObstacles to check the longer trip past the trees.
Capture -NightBankDoors -NightHz=RATE once per rate with tags PREFIX24, PREFIX30, etc.
The course geometry comes from a -NightLandscape snapshot, TAG-solids.csv.
"""

import csv
import io
import itertools
import json
import math
import re
from argparse import ArgumentParser
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SAVED = ROOT / "Saved"
FOLDER = ROOT / "Proof/Validation/Island"
HZ = (24, 30, 45, 60, 90, 120)
RATES = (0, 1120, 2260, -714)


def table(tag, *expected):
    text = (SAVED / f"{tag}.log").read_text()
    assert all(word in text for word in expected), (tag, expected)
    with (SAVED / f"{tag}.csv").open() as f:
        rows = list(csv.DictReader(f))
    assert rows and all(math.isfinite(float(v)) for r in rows for v in r.values())
    return rows


def write(file, rows):
    buf = io.StringIO()
    out = csv.DictWriter(buf, fieldnames=list(rows[0]), lineterminator="\n")
    out.writeheader()
    out.writerows(rows)
    (FOLDER / file).write_text(buf.getvalue())


def doors(prefix):
    result = []
    flags = (
        "seated",
        "left",
        "clear",
        "access",
        "walkable",
        "upright",
        "landed",
        "visible",
    )
    # Each pair is the same station with the buggy pointing the other way.
    keys = Counter(
        itertools.product(range(-1280, 1281, 160), range(0, 6601, 200), (-1, 1))
    )
    for hz in HZ:
        rows = table(
            f"{prefix}{hz}",
            "-NightBankDoors",
            "Parked exits 1156, 0 faults",
            "Night check completed OK",
        )
        assert keys == Counter(
            (int(r["offset"]), int(r["station"]), int(r["direction"])) for r in rows
        )
        for r in rows:
            assert int(r["hz"]) == hz and all(r[k] == "1" for k in flags)
            assert float(r["normal_z"]) >= math.cos(math.radians(46)) - 1e-4
        result.extend(rows)
    return {
        "source": prefix,
        "positions": len(keys),
        "rates": HZ,
        "trials": len(result),
        "outAndBack": sum(r["access"] == "1" for r in result),
        "maxAbsRoll": max(abs(float(r["roll"])) for r in result),
        "maxAbsPitch": max(abs(float(r["pitch"])) for r in result),
        "maxTravelAfterExitCm": round(
            max(
                math.dist(
                    [float(r["to_" + k]) for k in "xyz"],
                    [float(r["final_" + k]) for k in "xyz"],
                )
                for r in result
            ),
            2,
        ),
    }, result


def lane(r):
    # The x offset in cm is constant along each 1:8 line. Centres are
    # fixed by NightDestinations and independent of the sampling rate.
    x, y = float(r["x"]), float(r["y"])
    lateral = (x + 127500 - (y - 84000) * 0.125) / 160.0
    assert math.isclose(round(lateral), lateral, abs_tol=0.0001)
    return round(lateral)


def matrix(rows):
    keys = Counter(itertools.product(range(-8, 9), (False, True), HZ, RATES))
    assert (
        Counter(
            (lane(r), float(r["yaw"]) > 0, int(r["hz"]), int(float(r["launch"])))
            for r in rows
        )
        == keys
    )
    assert all(int(r["region"]) == 1 for r in rows)


def audit(a, b):
    before = table(a, "-NightSnowCrown", "-NightSnowLanes=8", "Buggy survey 816/816")
    after = table(b, "-NightSnowCrown", "-NightSnowLanes=8", "Night check completed OK")
    for group in (before, after):
        matrix(group)
    both = []
    keys = ("region", "x", "y", "yaw", "lift", "grade", "bank", "launch", "hz")
    for left, right in zip(before, after, strict=True):
        assert all(left[k] == right[k] for k in keys)
        assert int(right["safe"]) and right["hp"] == "460"
        assert int(right["slow_ticks"]) == int(right["air_ticks"]) == 0
        # The trace rounds distance to the nearest millimetre.
        assert float(right["travelled"]) >= round(math.hypot(6700, 837.5), 1)
        assert float(right["peak_loss"]) < 185
        both.append(
            dict(
                lane=lane(left),
                **{k: left[k] for k in keys},
                **{
                    side + "_" + k: r[k]
                    for r, side in ((left, "old"), (right, "new"))
                    for k in left
                    if k not in keys
                },
            )
        )

    def report(rows):
        return {
            "completed": sum(int(r["safe"]) for r in rows),
            "fullHealth": sum(r["hp"] == "460" for r in rows),
            "stalled": sum(int(r["slow_ticks"]) > 0 for r in rows),
            "maxDropKmh": round(0.036 * max(float(r["peak_loss"]) for r in rows), 2),
        }

    return {
        "sources": [a, b],
        "trials": len(after),
        "before": report(before),
        "after": report(after),
    }, both


def scenery(run, atlas):
    rows = table(run, "-NightSnowObstacles", "Night check completed OK")
    matrix(rows)
    with (SAVED / f"{atlas}-solids.csv").open() as f:
        blocks = {r["panel"]: r for r in csv.DictReader(f) if r["kind"] == "block"}
    contacts = Counter()
    locations = {}
    for r in rows:
        line = lane(r)
        assert line == int(r["lane"]) and r["expected_result"] == "1"
        direction = 1 if float(r["yaw"]) > 0 else -1
        assert int(r["obstacle_expected"]) == int(abs(line) > 5)
        k = r["first_panel"]
        if abs(line) <= 5:
            assert k == "-1" and int(r["safe"]) and r["hp"] == "460"
            contacts["clear"] += 1
            continue
        kind = "rock" if line < 0 and (line != -8 or direction > 0) else "tree"
        assert r["material"] == ("1" if kind == "rock" else "0")
        assert k in blocks and not int(r["safe"]) and int(r["slow_ticks"]) > 0
        # Require the actual contact object to be near the front bumper.
        # A stop partway to the obstacle is a failure even on a blocked lane.
        dist = float(r["travelled"])
        angle = math.radians(float(r["yaw"]))
        end = (
            float(r["x"]) + dist * math.cos(angle),
            float(r["y"]) + dist * math.sin(angle),
        )
        center = [float(blocks[k][j]) for j in "xy"]
        assert math.dist(center, end) < 392
        contacts[kind] += 1
        locations[k] = {"object": kind, "xy": center}
    assert contacts == {"tree": 168, "rock": 120, "clear": 528}
    assert len(locations) == 4
    return {
        "source": run,
        "landscape": atlas,
        "trials": len(rows),
        "results": dict(contacts),
        "colliders": locations,
    }, rows


def parking(tag):
    log = (SAVED / f"{tag}.log").read_text()
    assert "Night check completed OK" in log and "-NightParkingTour" in log
    m = re.search(
        r"Night parking survey (\d+) real starts across (\d+) rounds, 0 failed", log
    )
    assert m and int(m[1]) == int(m[2]) * 64
    return {"source": tag, "starts": int(m[1]), "rounds": int(m[2])}


def main():
    p = ArgumentParser(description=__doc__)
    p.add_argument("--before", default="snowedge01")
    p.add_argument("--after", default="pilothilledge01")
    p.add_argument("--obstacles", default="treecheck02")
    p.add_argument("--atlas", default="belt45")
    p.add_argument("--doors", default="vergedoor1h")
    p.add_argument("--parking", default="snowlot01")
    p.add_argument("--publish", action="store_true")
    args = p.parse_args()
    crest, both = audit(args.before, args.after)
    seen, obs = scenery(args.obstacles, args.atlas)
    steps, samples = doors(args.doors)
    start = parking(args.parking)
    data = {
        "method": (
            "Matched drives above the tree line use the same inputs and collision map. "
            "17 lanes, ascent and descent, 6 clocks, 4 starts. The longer 17-lane test "
            "includes three trees and a boulder and expects physical stops there. "
            "Exit testing uses both headings at 578 sites. Each driver must leave the car, "
            "clear the body, stay grounded for a quarter second and reboard. "
            "Parked starts use vehicle locations from the actual lobby generator."
        ),
        "units": "Positions and distances in cm. Motor speeds in cm/s. Angles in degrees. Lane spacing 160 cm.",
        "upperPass": crest,
        "entirePass": seen,
        "parkedExits": steps,
        "parking": start,
    }
    print(crest)
    print(seen)
    print(steps)
    print(start)
    if args.publish:
        write("UpperPass.csv", both)
        write("TreeLine.csv", obs)
        write("BankDoors.csv", samples)
        (FOLDER / "Shoulders.json").write_text(json.dumps(data, indent=2) + "\n")


if __name__ == "__main__":
    main()
