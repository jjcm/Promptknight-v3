"""Inspect the approach to each ledge, including the step before grab."""

import csv
import json
from argparse import ArgumentParser
from itertools import groupby

import glove_sweep
import numpy as np
import reach_rate
from skin_motion import SAVED


def analyze_entry(tag):
    path = SAVED.parent / f"{tag}-entry.csv"
    rows = list(csv.DictReader(path.open()))
    summary = []
    for (key, rate, test), items in groupby(
        rows, lambda r: (r["skin"], int(r["hz"]), int(r["test"]))
    ):
        group = list(items)
        count = len(group)
        frames = [int(r["frame"]) for r in group]
        i = frames.index(0)
        assert i > 0 and np.array_equal(np.arange(count), np.array(frames) + i)

        def samples(name, group=group):
            return np.array([float(r[name]) for r in group])

        x = samples("root")
        body = samples("chest")
        clock = samples("t")
        base = samples("reach")
        if int(group[0]["travel"]):
            assert clock[i - 1] < 0 and clock[i] >= -1.0e-5
        dx = np.diff(x)
        db = np.diff(body)
        j = i + int(np.searchsorted(clock[i:], 0.18))
        # A moving chest may lean back. Track its position separately from
        # the root, including any backwards movement on the first sample.
        k = max(0, i - 3)
        lag = x[k:j]
        retreat = float(np.max(np.maximum.accumulate(lag) - lag))
        summary.append(
            {
                "key": key,
                "test": test,
                "hz": rate,
                "first": round(float(dx[i - 1]), 3),
                "first_chest": round(float(db[i - 1]), 3),
                "retreat": round(retreat, 3),
                "peak_back": round(float(dx[k:j].min(initial=0)), 3),
                "peak_forward": round(float(dx[i:j].max(initial=0)), 3),
                "step_before": round(float(dx[i - 2]) if i > 1 else 0, 3),
                "root": round(float(x[i]), 3),
                "offset": round(float(x[i] - base[i]), 3),
                "runout": bool(int(group[0]["travel"])),
            }
        )
    assert len(summary) == 3 * len({row["key"] for row in summary})
    return summary


def analyze(tag, mesh=True):
    movement = analyze_entry(tag)
    keys = sorted({r["key"] for r in movement})
    with (SAVED.parent / f"{tag}.csv").open() as f:
        climbs = [
            r for r in csv.DictReader(f) if r["rig"] == "biped" and r["part"] == "climb"
        ]
    assert {r["skin"] for r in climbs} == set(keys)
    gaps = [
        (
            max(float(r["zoneR"]), float(r["zoneL"])),
            r["skin"],
            int(r["test"]),
            float(r["t"]),
        )
        for r in climbs
        if 0.22 <= float(r["t"]) <= 0.36
    ]
    wall = max(float(r["depth"]) for r in climbs if float(r["t"]) <= 1)
    body = glove_sweep.report(tag, keys, 0.0, 1.0) if mesh else None
    runout = movement[0]["runout"]
    intensity = None if runout else reach_rate.measure(tag)
    return {
        "source": tag,
        "entry": movement,
        "skin": body,
        "peaks": intensity,
        "wall": wall,
        "hold": max(gaps)[0],
        "faults": [e for e in gaps if e[0] > 1.0],
        "holds": len(gaps),
        "frames": len(climbs),
    }


def short(r):
    movement = r["entry"]
    first = min(movement, key=lambda a: a["first"])
    high = max(movement, key=lambda a: a["retreat"])
    back = min(movement, key=lambda a: a["peak_back"])
    fwd = max(movement, key=lambda a: a["peak_forward"])
    g = r["skin"]
    speed = r["peaks"]
    status = "-" if g is None else f"{g['over_one']} / {g['hands']}"
    rate = "-" if speed is None else f"{speed['bones']['peak'][0]:.1f}"
    print(
        f"{r['source']} | {first['first']:.1f} {first['key']} | {high['retreat']:.1f} {high['key']} | {back['peak_back']:.1f} {fwd['peak_forward']:.1f} | {status} | {r['hold']:.2f} ({len(r['faults'])}) | {r['wall']:.2f} | {rate}",
        flush=True,
    )


if __name__ == "__main__":
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("tags", nargs="+")
    cli.add_argument("--out", action="store_true")
    cli.add_argument("--fast", action="store_true")
    args = cli.parse_args()
    if not args.fast:
        glove_sweep.self_test()
    print(
        "source | first root step cm | cumulative retreat | step range | hand crossings | worst gap (over 1) | wall | peak arm rad/s"
    )
    for tag in args.tags:
        data = analyze(tag, not args.fast)
        short(data)
        if args.out:
            target = SAVED.parent / "QA" / f"{tag}-entry.json"
            target.write_text(json.dumps(data, indent=2) + "\n")
