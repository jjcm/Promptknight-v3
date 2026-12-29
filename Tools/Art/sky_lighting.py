"""Matched camera checks for the shared lobby and island skylight.

Provide one A B B A capture group per weather code, with independent
before and after runs. Freeze the clock with -NightFilm -FixedSeed so
fire and water do not drift between samples.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image

import hitches
import translucency


def group(base, runs):
    if len(runs) != 4 or len(set(runs)) != 4 or not all(re.fullmatch("[a-z0-9_]+", n) for n in runs):
        raise ValueError("Supply four distinct captures")
    roots = [base / n for n in runs]
    cameras = [translucency.shots(r) for r in roots]
    if not cameras[0] or any(c != cameras[0] for c in cameras[1:]):
        raise ValueError("Camera scripts must match")
    front = None
    raw = []
    for r in roots:
        text = (r / "measured.log").read_text(errors="replace")
        line, = re.findall(r"^LogCsvProfiler: .*?commandline=(.*)$", text, re.M)
        flags = {"-NightSandbox", "-NightExercise=survey", "-NightStocked=8179",
                 "-ResX=1600", "-ResY=900", "-NightStillFrames=19", "-NightHz=30",
                 "-NoSound", "-NoVSync", "-NightQuality=0", "-NightSeed=8179",
                 "-NightFilm", "-FixedSeed"}
        if (not flags <= set(line.split()) or "NightFly" in line
                or "Closing logical shader library 'PromptsNight'" not in text):
            raise ValueError(f"Incorrect setup in {r.name}")
        steps = re.findall(r"Night exercise survey .*? dt ([\d.]+) roster ", text)
        if len(steps) < 2 or any(abs(float(v) - 1 / 30) > 0.00005 for v in steps):
            raise ValueError(f"Expected fixed steps in {r.name}")
        code, = re.findall(r"-NightFront=([1-7])\b", line)
        if front and code != front:
            raise ValueError("Expected a fixed weather setup")
        front = code
        raw.append(r / "Saved/Shots" / r.name)
    result = {}
    for name, _ in cameras[0]:
        pictures = []
        for path in raw:
            with Image.open(path / (name + ".png")) as im:
                if im.size != (1600, 900):
                    raise ValueError("Expected a 900p capture")
                pictures.append(np.asarray(im.convert("RGB"), dtype=np.int16))

        def error(i, j):
            return float(np.abs(pictures[i] - pictures[j]).mean())

        result[name] = dict(change=round((error(0, 1) + error(2, 3)) / 2, 7),
                            repeat=round((error(0, 3) + error(1, 2)) / 2, 7))
    camera, = (roots[0] / "Saved/Views").glob("*.csv")
    return int(front), dict(runs=runs, cameras=hitches.sha(camera), mean_abs_rgb_255=result)


def study(base, groups):
    modes = {}
    for tags in groups:
        mode, report = group(base, tags)
        if mode in modes or any(r["cameras"] != report["cameras"] for r in modes.values()):
            raise ValueError("Repeated weather or changed camera set")
        modes[mode] = report
    all_views = [v for r in modes.values() for v in r["mean_abs_rgb_255"].values()]
    summary = {k: round(float(np.mean([v[k] for v in all_views])), 7) for k in ("change", "repeat")}
    return dict(comparisons=len(all_views), mean_abs_rgb_255=summary, weather=modes)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--base", type=Path, default=hitches.BASE)
    cli.add_argument("--captures", nargs=4, action="append", required=True, metavar=("OLD", "NEW", "NEW2", "OLD2"))
    cli.add_argument("--out", type=Path, required=True)
    opts = cli.parse_args()
    report = study(opts.base, opts.captures)
    opts.out.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
    print(report["comparisons"], report["mean_abs_rgb_255"])
