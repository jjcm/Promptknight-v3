"""Validate a complete Unreal down / crawl / revive sweep.

Use -NightCheck -NightKnockdowns -NightRecovery plus -NightSweepHz or
-NightHz=60. The CSV contains private skin keys. The report deliberately
contains only aggregate statistics. Run on the same host as the test.
"""
import argparse
import csv
import json
import math
from pathlib import Path


RATES = (24, 30, 45, 60, 90, 120)


def verify(stream, expected, rates=RATES):
    """One row per frame from 0.1 s before the fall to 10 s after it."""
    if expected < 1 or not rates or len(set(rates)) != len(rates) or not set(rates) <= set(RATES):
        raise ValueError("Expected a positive cast size and standard sample rates")
    cases = {}
    fields = ("t", "low", "high", "turn", "root_step", "head_speed", "change")
    for i, row in enumerate(csv.DictReader(stream), 2):
        hz = int(row["hz"])
        if not row["skin"] or hz not in rates:
            raise ValueError(f"Unexpected case at row {i}")
        key = (row["skin"], hz)
        run = cases.setdefault(key, dict(count=0, low=math.inf, turn=0., step=0., head=0.,
                                        movement=0., restored=0., crawl=0., prone=0.))
        t, low, high, turn, step, speed, change = (float(row[x]) for x in fields)
        if not all(map(math.isfinite, (t, low, high, turn, step, speed, change))):
            raise ValueError(f"Non-finite sample at row {i}")
        if high <= low or min(turn, step, speed, change) < 0:
            raise ValueError(f"Invalid sample at row {i}")
        tick = run["count"] - hz // 10
        if abs(tick / hz - t) > .00001 or tick > hz * 10:
            raise ValueError(f"Missing or duplicate frame at row {i}")
        # Aid begins 3.6 seconds after the knock and takes 5 seconds.
        down = 0 <= tick * 5 < 43 * hz
        if (int(row["knocked"]), int(row["gun"])) != (int(down), -1 if down else 0):
            raise ValueError(f"Incorrect state or weapon at row {i}")
        run["count"] += 1
        run["low"] = min(low, run["low"])
        run["turn"] = max(run["turn"], turn * hz / 60.)
        run["step"] = max(run["step"], step * hz / 60.)
        run["head"] = max(run["head"], speed)
        if down:
            run["movement"] = max(run["movement"], change)
        # A full collapse can pivot a flying or oversized rig quickly.
        # Once settled, even a root flip lasting one frame should fail.
        if 1.55 < t < 8.6:
            run["prone"] = max(run["prone"], step * hz / 60.)
        if 2.1 < t < 3.5:
            run["crawl"] = max(run["crawl"], turn * hz / 60.)
        if t > 9.9:
            run["restored"] = max(run["restored"], change)
    roster = {key for key, hz in cases}
    if len(roster) != expected or len(cases) != expected * len(rates):
        raise ValueError("Roster or sample rates incomplete")
    for (_, rate), case in cases.items():
        if case["count"] != 10 * rate + rate // 10 + 1:
            raise ValueError("Incomplete take")
        if case["movement"] <= .2 or case["crawl"] == 0.:
            raise ValueError("Indistinct or still pose")
        if case["prone"] > 8.:
            raise ValueError("Root jump while down")
        if case["low"] < -1.5 or case["turn"] > 45 or case["restored"] >= .5:
            raise ValueError("Floor, rotation or recovery outside tolerance")

    def extreme(field, op=max):
        return round(op(c[field] for c in cases.values()), 4)

    return dict(skins=len(roster), rates_hz=list(rates), cases=len(cases),
                samples=sum(c["count"] for c in cases.values()),
                minimum_floor_cm=extreme("low", min), peak_turn_degrees_per_60hz=extreme("turn"),
                peak_root_cm_per_60hz=extreme("step"), peak_head_cm_s=extreme("head"),
                peak_prone_root_cm_per_60hz=extreme("prone"),
                minimum_peak_knock_displacement_cm=extreme("movement", min),
                maximum_final_difference_cm=extreme("restored"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--skins", type=int, required=True)
    parser.add_argument("--hz", type=int, choices=RATES)
    args = parser.parse_args()
    with args.csv.open(newline="") as handle:
        print(json.dumps(verify(handle, args.skins, (args.hz,) if args.hz else RATES), indent=2))
