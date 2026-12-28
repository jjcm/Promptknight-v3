"""Compare the reach into a ledge, measured on skin points and arm bones.

Input is the raw -NightStunts -NightPoseTrace -NightContacts trace for one rate.
Use the same species, ledge heights and contact interval as arm_sweep.py.
"""

import csv
import json
from argparse import ArgumentParser
from collections import Counter
from itertools import groupby
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SAVED = ROOT / "Saved"


def measure(tag):
    stem = SAVED / tag
    travel = []
    with stem.with_suffix(".csv").open() as inp:
        for line in csv.DictReader(inp):
            if line["rig"] == "biped" and line["part"] == "climb":
                travel.append(line)
    speed = int(travel[0]["hz"])
    known = {r["skin"] for r in travel}
    tests = {
        (r["skin"], int(r["test"]), int(r["frame"])): float(r["t"]) for r in travel
    }
    assert len(tests) == len(travel) and {r["hz"] for r in travel} == {str(speed)}
    held = [r for r in travel if 0.22 <= float(r["t"]) <= 0.36]
    gap = [max(float(r["zoneR"]), float(r["zoneL"])) for r in held]
    bad = [
        [row["skin"], int(row["test"]), float(row["t"]), distance]
        for row, distance in zip(held, gap)
        if distance > 1.0
    ]
    events = []
    skin = []
    lines = []
    with (SAVED / f"{tag}-links.csv").open() as inp:
        for line in inp:
            if not (
                "wrist" in line
                or "elbow" in line
                or "palm" in line
                or "shoulder" in line
                or "clavicle" in line
            ):
                continue
            key, hz, kind, index, phase, bone, _, _, _, _, _, _, _, move, angle = (
                line.split(",")
            )
            if key not in known or bone[:-1] not in (
                "wrist",
                "elbow",
                "palm",
                "shoulder",
                "clavicle",
            ):
                continue
            t = float(phase)
            if int(index) == 0 or t > 0.36 or (key, int(kind), int(index)) not in tests:
                continue
            assert tests[(key, int(kind), int(index))] == t and int(hz) == speed
            events.append(
                (
                    float(angle) * speed * np.pi / 180,
                    key,
                    int(kind),
                    bone,
                    t,
                    float(move) * speed * 0.01,
                )
            )
    with (SAVED / f"{tag}-pads.csv").open() as inp:
        rows = (
            r
            for r in csv.DictReader(inp)
            if r["skin"] in known
            and (r["skin"], int(r["test"]), int(r["frame"])) in tests
        )
        for (key, kind), group in groupby(
            rows, key=lambda r: (r["skin"], int(r["test"]))
        ):
            both = list(group)
            assert len(both) == sum(2 for k, h, i in tests if h == kind and k == key)
            for hand in (0, 1):
                side = [a for a in both if int(a["hand"]) == hand]
                for index, a in enumerate(side):
                    assert index == int(a["frame"])
                p = np.array([[float(a["center" + c]) for c in "XYZ"] for a in side])
                v = np.diff(p, axis=0) * speed * 0.01
                a = np.diff(v, axis=0) * speed
                for j, (row, velocity) in enumerate(zip(side[1:], v)):
                    t = float(row["t"])
                    if t > 0.36:
                        break
                    skin.append(
                        (
                            float(np.linalg.norm(velocity)),
                            key,
                            kind,
                            hand,
                            t,
                            float(np.linalg.norm(a[j - 1])) if j else 0.0,
                        )
                    )
                for start, stop in [(0.14, 0.22), (0.22, 0.36)]:
                    ids = [
                        i for i, r in enumerate(side) if start <= float(r["t"]) <= stop
                    ]
                    d = np.array([float(side[i]["zone"]) for i in ids])
                    lines.append((key, kind, hand, start, round(float(np.mean(d)), 4)))
    assert len(events) == len(skin) * 5

    def summarize(items):
        peak = max(items)
        return {
            "n": len(items),
            "peak": peak,
            "over30": sum(it[0] > 30 for it in items),
            "p95": float(np.percentile([it[0] for it in items], 95)),
            "p99": float(np.percentile([it[0] for it in items], 99)),
            "other_peak": max(items, key=lambda p: p[-1]),
        }

    peak_by_hand = Counter()
    for rate, key, kind, bone, t, velocity in events:
        peak_by_hand[key] = max(peak_by_hand[key], rate)
    return {
        "source": tag,
        "hz": speed,
        "frames": len(travel),
        "hold": len(gap),
        "max_gap": max(gap),
        "gap_faults": bad,
        "max_depth": max(float(r["depth"]) for r in travel),
        "bones": summarize(events),
        "skin": summarize(skin),
        "by_skin": peak_by_hand,
        "approach_mean": float(np.mean([v[-1] for v in lines if v[3] == 0.14])),
        "planted_mean": float(np.mean([v[-1] for v in lines if v[3] == 0.22])),
    }


def row(rep):
    b, s = rep["bones"], rep["skin"]
    rate, key, kind, bone, t, _ = b["peak"]
    print(
        f"{rep['source']} | {rate:.1f} {key} {kind} {bone} {t:.3f} | "
        f"{b['p99']:.1f} {b['over30']} | {s['peak'][0]:.1f} "
        f"{s['p99']:.1f} {s['other_peak'][-1]:.0f} | "
        f"{rep['approach_mean']:.2f} {rep['max_gap']:.2f} {len(rep['gap_faults'])} {rep['max_depth']:.2f}",
        flush=True,
    )


if __name__ == "__main__":
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("tags", nargs="+")
    cli.add_argument("--out", type=Path)
    arg = cli.parse_args()
    reports = []
    print(
        "source | arm peak rad/s, skin, ledge, bone, phase | p99, over 30 | palm peak m/s, p99, peak acceleration | approach, hold gap cm, misses, wall cm"
    )
    for tag in arg.tags:
        rep = measure(tag)
        row(rep)
        reports.append(rep)
    if arg.out:
        arg.out.write_text(json.dumps(reports, indent=2) + "\n")
