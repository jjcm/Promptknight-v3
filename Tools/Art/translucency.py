"""Check an Unreal Insights export and four fixed-camera comparison runs.

The paired frame-time tests stand on their own. GPU export timings are
diagnostic. Do not infer frame alignment from the root event counter on
Metal. Some Insights versions report interleaved timestamps on startup.
"""
import argparse
from collections import defaultdict, deque
import csv
import json
import math
from pathlib import Path
import re

import numpy as np
from PIL import Image

from hitches import BASE, sha


def check(base, tag, value):
    if not re.fullmatch(r"[a-z0-9_]+", tag):
        raise ValueError("Expected simple capture name")
    root = base / tag
    log = (root / "Saved/Logs/PromptsNight.log").read_text(errors="replace")
    actual = re.findall(r'r\.TranslucencyLightingVolume = "([01])"\s+LastSetBy: Console', log)
    if actual != [str(value)]:
        raise ValueError("The actual lighting mode was not confirmed by Unreal")
    return root


def shots(folder):
    path, = (folder / "Saved/Views").glob("*.csv")
    with path.open() as f:
        rows = list(csv.reader(f))
    settings = {}
    for key, *values in rows:
        if not re.fullmatch(r"[a-zA-Z0-9_]+", key) or key in settings or len(values) < 6:
            raise ValueError("Expected unique camera names")
        settings[key] = tuple(values)
    return list(settings.items())


def compare_views(base, runs):
    # ABBA. Compare the change across adjacent captures against shot noise
    # measured with the same setting. Restrict comparison to RGB at output.
    roots = [check(base, tag, value) for tag, value in zip(runs, [1, 0, 0, 1], strict=True)]
    scripts = [shots(root) for root in roots]
    if not scripts[0] or any(s != scripts[0] for s in scripts[1:]):
        raise ValueError("Survey cameras differ")
    differences = []
    for name, _ in scripts[0]:
        images = []
        for root in roots:
            with Image.open(root / "Saved/Shots" / root.name / (name + ".png")) as im:
                images.append(np.array(im.convert("RGB"), dtype=np.int16))
        if len({i.shape for i in images}) > 1:
            raise ValueError("Mismatched view sizes")
        def mae(i, j):
            return float(np.abs(images[i] - images[j]).mean())
        differences.append(dict(view=name,
                                toggle=(mae(0, 1) + mae(2, 3)) / 2,
                                repeat=(mae(0, 3) + mae(1, 2)) / 2))
    result = {key: round(float(np.mean([d[key] for d in differences])), 7) for key in ("toggle", "repeat")}
    return dict(runs=runs, settings=[1, 0, 0, 1], count=len(differences),
                width=images[0].shape[1], height=images[0].shape[0],
                rgb_mae_255=result, views=differences)


def spans(frame):
    """Only accept finite, ordered, fully nested intervals in the chosen tail."""
    stack = []
    times = defaultdict(float)
    for key, start, end, depth in frame:
        if (not math.isfinite(start) or not math.isfinite(end) or start > end
                or not 0 <= depth <= len(stack)):
            raise ValueError("Invalid GPU event")
        if depth > 0 and (start < stack[depth - 1][0] or end > stack[depth - 1][1]):
            raise ValueError("Child outside its parent")
        if depth < len(stack) and start < stack[depth][1]:
            raise ValueError("Overlapping events")
        stack[depth:] = [(start, end)]
        # Only aggregate passes at the same nesting level. Parent and
        # child spans are inclusive and must not be summed together.
        if depth in (0, 2) or key == "TranslucencyLightingVolume":
            times[key] += (end - start) * 1000.
    return times


PASSES = ("Frame - %d", "PrePass %s %s", "RenderVelocities(%s)", "BasePass",
          "ShadowDepths", "LightCompositionTasks_PreLighting", "RenderDeferredLighting",
          "TranslucencyLightingVolume", "PostProcessing")


def trace(base, tag, mode, count=600, pad=16):
    root = check(base, tag, mode)
    with (root / "timers.csv").open() as f:
        names = {int(row["Id"]): row["Name"] for row in csv.DictReader(f)}
    with (root / "gpu.csv").open() as f:
        tail = deque(maxlen=count + pad)
        frame = None
        for row in csv.DictReader(f):
            key = names[int(row["TimerId"])]
            depth = int(row["Depth"])
            start, end = float(row["StartTime"]), float(row["EndTime"])
            if depth == 0:
                frame = None
                if key == PASSES[0]:
                    frame = []
                    tail.append(frame)
            if frame is not None:
                frame.append((key, start, end, depth))
    if len(tail) != count + pad:
        raise ValueError("Incomplete GPU capture")
    selected = list(tail)[:count]
    if any(b[0][1] < a[0][2] for a, b in zip(selected, selected[1:])):
        raise ValueError("Overlapping GPU frames")
    times = [spans(f) for f in selected]
    result, collapsed = {}, {}
    for key in PASSES:
        if key == "TranslucencyLightingVolume" and mode == 0:
            if any(key in f for f in times):
                raise ValueError("Volume still executed")
            result[key] = None
            continue
        # Metal can collapse individual spans to zero during an overlap.
        # Count these explicitly, while preserving every root frame.
        data = [f[key] for f in times if key in f and f[key] > 0]
        if len(data) < .98 * len(times) or any(key not in f for f in times):
            raise ValueError("Missing GPU span " + key)
        if len(data) != len(times):
            collapsed[key] = len(times) - len(data)
        result[key] = [round(float(t), 4) for t in np.percentile(data, [50, 95, 99])]
    warnings = "interleaved" in (root / "insights-gpu.log").read_text(errors="replace")
    return dict(run=tag, frames=count, tail_excluded=pad, volume=mode,
                export_sha256=sha(root / "gpu.csv"), interleaved_warning=warnings,
                collapsed_events=collapsed, p50_p95_p99_ms=result)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--root", type=Path, default=BASE)
    cli.add_argument("--views", nargs=4, required=True, help="Survey runs on, off, off, on")
    cli.add_argument("--traces", nargs=2, required=True, help="Insights runs on then off")
    cli.add_argument("--out", type=Path, required=True)
    args = cli.parse_args()
    data = dict(views=compare_views(args.root, args.views),
                traces=[trace(args.root, name, 1 - i) for i, name in enumerate(args.traces)])
    print(data["views"]["rgb_mae_255"])
    for run in data["traces"]:
        print(run["run"], run["p50_p95_p99_ms"]["TranslucencyLightingVolume"])
    args.out.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")
