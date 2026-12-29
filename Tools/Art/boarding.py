"""Match whole Unreal frames to the interval between Play and the drop.

Read only sandbox profiles. The output contains counts, timings and digests.
A controller sample and a CSV frame have different boundaries. Report the
longest interval in each, without combining their measurements.
"""
import argparse
import json
import re
from pathlib import Path

import numpy as np

import hitches


def frames(log, trace, csv):
    slots = np.flatnonzero(trace["phase"] == 2)
    if (not slots.size or not slots[0] or slots[-1] >= len(trace) - 1 or np.any(np.diff(slots) != 1)
            or trace["phase"][slots[0] - 1] != 0 or trace["phase"][slots[-1] + 1] not in (3, 4)):
        raise ValueError("Expected one complete boarding interval")
    (count, ready), = re.findall(r"Night cast ready (\d+) in ([\d.]+) s", log)
    wall = np.diff(trace["wall_ms"])[slots - 1]
    if (not np.isfinite(wall).all() or min(wall) <= 0 or not np.all(trace["active"][slots] == int(count))
            or not np.isfinite(float(ready)) or float(ready) <= 0):
        raise ValueError("Missing fighters or invalid clock")
    rows = hitches.engine_rows(csv)
    keys = rows[-1]
    if keys[0] != "EVENTS" or rows[0][0] != "EVENTS":
        raise ValueError("Expected complete engine recording")
    stamp = keys.index("PromptKnight/Sample")
    samples = [row for row in rows[1:-1] if len(row) > stamp and row[stamp]
               and slots[0] < float(row[stamp]) <= slots[-1] + 1]
    if not np.array_equal([float(r[stamp]) for r in samples], slots + 1):
        raise ValueError("Missing or repeated controller sample")

    def counter(key):
        index = keys.index(key)
        data = np.array([float(r[index] or 0) if index < len(r) else 0. for r in samples])
        if np.any(~np.isfinite(data)) or np.any(data < 0):
            raise ValueError("Bad timing counter")
        return data

    full = counter("FrameTime")
    if not min(full) or abs(full.sum() - wall.sum()) > 100:
        raise ValueError("Engine and controller timelines disagree")
    prefix = "PromptKnight/GameThread/"
    peaks = {}
    for name in keys:
        if name.startswith(prefix):
            value = float(np.max(counter(name)))
            if value >= .25:
                peaks[name[len(prefix):]] = round(value, 3)
    return dict(fighters=int(count), ready_s=float(ready), frames=len(slots),
                seconds=round(float(full.sum()) / 1000, 3), peak_tick_ms=round(float(max(wall)), 3),
                peak_ms=round(float(max(full)), 3), p95_ms=round(float(np.percentile(full, 95)), 3),
                over_25_ms=int(sum(full > 25)), over_50_ms=int(sum(full > 50)),
                over_100_ms=int(sum(full > 100)), section_peaks_ms=peaks)


def read(base, tag):
    if not re.fullmatch("[a-z0-9_]+", tag):
        raise ValueError("Invalid capture tag")
    folder = base / tag
    text = (folder / "measured.log").read_text(errors="replace")
    opts = hitches.settings(text, True)
    if ("Night times recorded " + tag not in text or len(re.findall(r"Night fly-in began with 1 ready", text)) != 1
            or "-NightSandbox " not in text or any((folder / "Saved/Shots").rglob("*.png"))
            or any(k in text for k in ("-trace=", "-NightProofFormation", "-NightSingleFormation", "-NightIdleProbe"))):
        raise ValueError("Expected a single clean real-time run")
    log, = re.findall(r"^LogCsvProfiler: .*?commandline=(.*)$", text, re.M)
    expected = "-NightExplore" if opts["exercise"] == "skipper" else "-NightPassRun"
    if expected not in log.split():
        raise ValueError("Unexpected route")
    seed, = re.findall(r"Night launch 1 humans on seed (\d+)", text)
    clock = folder / f"Saved/QA/Timing/{tag}.csv"
    engine, = (folder / "Saved/Profiling/CSV").glob("*.csv")
    sample = frames(text, np.genfromtxt(clock, delimiter=",", names=True), engine)
    if sample["fighters"] != (100 if opts["exercise"] == "skipper" else 1):
        raise ValueError("Wrong lobby size")
    return dict(run=tag, seed=int(seed), setup=opts, engine_sha256=hitches.sha(engine),
                timing_sha256=hitches.sha(clock), **sample)


def compare(base, groups):
    seen = set()
    results = []
    for left, right in groups:
        if left == right or seen.intersection((left, right)):
            raise ValueError("Expected independent runs")
        seen.update((left, right))
        before, after = read(base, left), read(base, right)
        if any(before[k] != after[k] for k in ("seed", "setup", "fighters")):
            raise ValueError("Mismatched recording conditions")
        results.append(dict(before=before, after=after))
    return results


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--base", type=Path, default=hitches.BASE)
    cli.add_argument("--pair", nargs=2, action="append", required=True, metavar=("OLD", "NEW"))
    cli.add_argument("--out", type=Path, required=True)
    args = cli.parse_args()
    tests = compare(args.base, args.pair)
    args.out.write_text(json.dumps(tests, indent=2, allow_nan=False) + "\n")
    for test in tests:
        print([(r["run"], r["seconds"], r["peak_ms"], r["over_50_ms"]) for r in test.values()])
