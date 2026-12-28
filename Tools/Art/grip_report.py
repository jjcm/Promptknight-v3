"""Compare final skinned glove and torso surfaces in two controlled Unreal runs.

Generate with -NightStunts -NightContacts -NightPoseTrace -NightSkinTrace
-NightRequireTakes, once per rate. Add -NightDeckExit for the running series.
Both stems use NAME60 and NAMEout60 etc. Optionally check the other loadouts
from -NightHeld=N using a prefix like load (load3h60 for a shotgun at 60 Hz).
"""

import csv
import json
from argparse import ArgumentParser
from collections import Counter
from pathlib import Path

import glove_sweep
import numpy as np
import reach_rate
from ledge_check import rates
from skin_motion import ROOT, Skin

SAVED = ROOT / "Saved"
LEDGES = {6: 162, 7: 230, 8: 102}
ITEMS = ["Pistol", "SMG", "Rifle", "Shotgun", "Sniper", "Melee"]


def cast():
    roster = json.loads((ROOT / "Proof/Sections/index.json").read_text())
    return sorted(k for k, r in roster.items() if r["shape"] == "Biped")


def replay(before, after, hz, keys):
    checked = 0
    for key in keys:
        a, b = Skin(before, key), Skin(after, key)
        assert a.bones == b.bones and a.parent == b.parent, key
        for name in (
            "p",
            "weights",
            "links",
            "tri",
            "rest",
            "index",
            "phase",
            "rate",
            "test",
        ):
            assert np.array_equal(getattr(a, name), getattr(b, name)), (key, name)
        assert LEDGES.keys() <= set(a.test) <= LEDGES.keys() | {9} and set(a.rate) == {
            hz
        }
        checked += 2 * int(((a.test <= 8) & (a.phase >= 0) & (a.phase <= 1)).sum())
    return checked


def contact(tag, keys, hz):
    samples, high, lip = [], 0, 0
    seen = set()
    with (SAVED / f"{tag}.csv").open() as file:
        for row in csv.DictReader(file):
            if row["rig"] != "biped" or row["part"] != "climb":
                continue
            assert int(row["hz"]) == hz
            who, test, phase = row["skin"], int(row["test"]), float(row["t"])
            seen.add((who, test))
            if 0 <= phase <= 1:
                lip = max(lip, float(row["depth"]))
            if 0.22 <= phase <= 0.36:
                gap = max(float(row["zoneR"]), float(row["zoneL"]))
                high += int(gap > 1)
                samples.append(gap)
    assert seen == {(k, ledge) for k in keys for ledge in LEDGES}
    return {"holds": len(samples), "misses": high, "maxGap": max(samples), "wall": lip}


def sample(tag, keys, hz, controlled):
    record = contact(tag, keys, hz)
    mesh = glove_sweep.report(tag, keys, 0.0, 1.0)
    bad = Counter()
    for item in mesh["items"]:
        assert min(item["faces"]) > 0
        if item["over_one"]:
            bad[item["key"]] += item["over_one"]
    record.update(hands=mesh["hands"], crossings=mesh["over_one"], skins=dict(bad))
    assert sum(bad.values()) == mesh["over_one"]
    if controlled:
        turns = reach_rate.measure(tag)["bones"]
        record["peak"] = round(float(turns["peak"][0]), 3)
        record["turnsOver30"] = turns["over30"]
        record["p99"] = round(turns["p99"], 3)
    return record


def summarize(rows):
    out = {
        k: sum(r[k] for r in rows) for k in ("holds", "misses", "hands", "crossings")
    }
    out.update({k: max(r[k] for r in rows) for k in ("maxGap", "wall")})
    if "peak" in rows[0]:
        out["peak"] = max(r["peak"] for r in rows)
        out["turnsOver30"] = sum(r["turnsOver30"] for r in rows)
    return out


def matched(old, new, keys):
    reports = []
    for suffix in ("", "out"):
        rows = []
        for hz in rates:
            a, b = [f"{stem}{suffix}{hz}" for stem in (old, new)]
            count = replay(a, b, hz, keys)
            pair = {
                "hz": hz,
                "before": sample(a, keys, hz, not suffix),
                "after": sample(b, keys, hz, not suffix),
            }
            assert pair["before"]["hands"] == count == pair["after"]["hands"]
            assert pair["before"]["holds"] == pair["after"]["holds"]
            print(
                a,
                b,
                pair["before"]["crossings"],
                pair["after"]["crossings"],
                "of",
                count,
                "hands",
                flush=True,
            )
            rows.append(pair)
        report = {"mode": "running" if suffix else "controlled", "rates": rows}
        for k in ("before", "after"):
            report[k] = summarize([r[k] for r in rows])
        reports.append(report)
    return reports


def loadouts(prefix, hz_list, keys):
    result = []
    for gun in range(1, len(ITEMS)):
        for hz in hz_list:
            tag = f"{prefix}{gun}h{hz}"
            seen = (SAVED / f"{tag}.log").read_text(errors="replace")
            target = next(line for line in seen.splitlines() if "commandline=" in line)
            assert f"-NightHeld={gun}" in target and "-NightDeckExit" not in target
            result.append(dict(item=ITEMS[gun], hz=hz, **sample(tag, keys, hz, True)))
    return result


def main():
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("before")
    cli.add_argument("after")
    cli.add_argument("--weapons")
    cli.add_argument("--weapon-hz", nargs="+", type=int, default=[60, 120])
    cli.add_argument("--out", type=Path, required=True)
    args = cli.parse_args()
    glove_sweep.self_test()
    keys = cast()
    report = {
        "method": "Matched Unreal skin traces, compared with the same meshes, weights, clock and ledges. Controlled climbs begin from a fixed jump. Running climbs include the approach and the transition back to the weapon.",
        "crossing": "One hand at one sample where intersections between hand and trunk triangles total over 1 cm of curve. Faces are assigned by dominant skin influence. Excludes faces spanning groups, coplanar contact and fully enclosed geometry. This is a surface check, not a measure of penetration depth.",
        "hold": "Each pair of hands from 22 to 36 percent of a climb counts once. A miss means either hand is over 1 cm from the target patch. Wall depth and gap are in cm.",
        "rate": "Arm joint rotations in radians per second during the first 36 percent of the controlled climb. Counts over 30 include every checked joint and time step.",
        "keys": keys,
        "ledgesCm": list(LEDGES.values()),
        "paired": matched(args.before, args.after, keys),
    }
    if args.weapons:
        report["equipment"] = loadouts(args.weapons, args.weapon_hz, keys)
        report["extra"] = summarize(report["equipment"])
    for case in report["paired"]:
        print(case["mode"], case["before"], case["after"])
    if "extra" in report:
        print("other equipment", report["extra"])
    args.out.write_text(json.dumps(report, allow_nan=False, indent=2) + "\n")


if __name__ == "__main__":
    main()
