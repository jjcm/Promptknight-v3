"""Compare real-time lobby island assembly at 1440p.

The test runs exactly one client with no forced focus probe. Unreal's
CSV FrameTime includes the whole frame, including waits. Assembly is the
scoped work placing the island. Never add nested scopes to their parents.
"""
import argparse
import json
from pathlib import Path
import re
import statistics

import numpy as np

import hitches


def metrics(rows, expected):
    if rows[-1][0] != "EVENTS" or rows[0][0] != "EVENTS":
        raise ValueError("Expected the complete first and last CSV headers")
    header = rows[-1]
    data = rows[1:-1]
    if len(data) != expected or any(row[0] == "EVENTS" for row in data):
        raise ValueError("Missing or repeated frames")

    def series(name):
        i = header.index(name)
        a = np.asarray([float(r[i] or 0) if i < len(r) else 0. for r in data])
        if not np.isfinite(a).all() or min(a) < 0:
            raise ValueError(f"Invalid counter {name}")
        return a

    wall = series("FrameTime")
    prefix = "PromptKnight/GameThread/"
    scope = series(prefix + "Assemble")
    active = np.flatnonzero(scope)
    if len(active) < 2 or active[-1] >= expected - 1:
        raise ValueError("Expected a closed assembly interval")
    start, end = active[0], active[-1] + 1
    frames = wall[start:end]
    if min(wall) <= 0 or len(wall) < 3:
        raise ValueError("Nonpositive frame time")

    def timed(a):
        return dict(total_ms=round(float(a.sum()), 2), peak_ms=round(float(a.max()), 3),
                    frames=int(np.count_nonzero(a)))

    work = {name: timed(series(prefix + name)) for name in
            ("Assemble", "WallBuild", "WallRegister", "WallSections", "Railroad", "Background", "Horizon", "Offshore")}
    # Unreal's first CSV frame includes startup and the next includes
    # presentation of the first view. Keep both and report all subsequent
    # frames separately, including frames after the last assembly step.
    lobby = wall[2:]
    window = dict(engine_ms=round(float(wall[0]), 3),
                  first_present_ms=round(float(wall[1]), 3),
                  remaining_frames=len(lobby), peak_ms=round(float(max(lobby)), 3),
                  p95_ms=round(float(np.percentile(lobby, 95)), 3),
                  over_25_ms=int((lobby > 25).sum()), over_50_ms=int((lobby > 50).sum()),
                  through_assembly_ms=round(float(wall[1:end].sum()), 2))
    return dict(work=work, entire_capture=window, elapsed_ms=round(float(frames.sum()), 2),
                frames=len(frames), frame_peak_ms=round(float(frames.max()), 3),
                p95_ms=round(float(np.percentile(frames, 95)), 3),
                over_25_ms=int((frames > 25).sum()), over_50_ms=int((frames > 50).sum()))


def capture(base, tag):
    if not re.fullmatch("[a-z0-9_]+", tag):
        raise ValueError("Expected a simple recording label")
    folder = base / tag
    text = (folder / "measured.log").read_text(errors="replace")
    cmd, = re.findall(r"^LogCsvProfiler: .*?commandline=(.*)$", text, re.M)
    flags = {"-NightSandbox", "-RenderOffscreen", "-NightExercise=lobbyrotate",
             "-ResX=2560", "-ResY=1440", "-NightQuality=0", "-NightRealtime",
             "-NoSound", "-NoVSync", "-NightSkin=sol", "-NightSeed=5479",
             "-csvCaptureFrames=720", "-ini:GameUserSettings:[ScalabilityGroups]:sg.ResolutionQuality=100"}
    if not flags <= set(cmd.split()) or any(k in cmd for k in ("NightPlainWalls", "NightProofWalls",
                                                              "NightIdleProbe", "t.MaxFPS", "NightSingleBoxes",
                                                              "NightSerialBuffers", "NightSharedReaders",
                                                              "NightAuditFracture", "-trace=")):
        raise ValueError("Unexpected lobby workload")
    layout, = re.findall(r"Night walls\. (\d+) components, (\d+) sections, (\d+) material ranges before culling. Split switch 0", text)
    ready, = re.findall(r"Lantern Shoals ready\. (\d+) colliders, (\d+) caches\. Assembly ([0-9.]+) ms, peak ([0-9.]+) ms", text)
    if "Closing logical shader library 'PromptsNight'" not in text:
        raise ValueError("No clean shutdown")
    path, = (folder / "Saved/Profiling/CSV").glob("*.csv")
    report = metrics(hitches.engine_rows(path), 720)
    assembly = report["work"]["Assemble"]
    if (abs(float(ready[2]) - assembly["total_ms"]) > 6 or
            abs(float(ready[3]) - assembly["peak_ms"]) > 1):
        raise ValueError("CSV timings disagree with the game log")
    counts = dict(zip(("components", "sections", "ranges", "colliders", "caches"),
                      map(int, layout + ready[:2]), strict=True))
    prepared = re.findall(r"Night prepared skin (\w+) in ([0-9.]+) ms on game thread", text)
    if len(prepared) != 34 or len({k for k, _ in prepared}) != 34:
        raise ValueError("Expected the full current roster after Sol")
    counts["primed_skins"] = len(prepared)
    per_skin = [float(n) for _, n in prepared]
    return dict(run=tag, geometry=counts, timing_sha256=hitches.sha(path),
                skin_upload_p50_ms=round(statistics.median(per_skin), 3),
                skin_upload_max_ms=max(per_skin), **report)


def study(base, groups):
    runs = {}
    seen = set()
    shape = None
    for name, *tags in groups:
        if not tags or name in runs or len(tags) != len(set(tags)) or seen.intersection(tags):
            raise ValueError("Each group needs independent captures")
        seen.update(tags)
        batch = [capture(base, tag) for tag in tags]
        for sample in batch:
            shape = shape or sample["geometry"]
            if shape != sample["geometry"]:
                raise ValueError("Island geometry changed")
        runs[name] = batch
        print(name, "assembly, slowest scope, railway, background, elapsed, p95 and total peak frame (ms)")
        print([statistics.median(m) for m in zip(*[
            (r["work"]["Assemble"]["total_ms"], r["work"]["Assemble"]["peak_ms"],
             r["work"]["Railroad"]["peak_ms"], r["work"]["Background"]["peak_ms"],
             r["elapsed_ms"], r["p95_ms"], r["frame_peak_ms"]) for r in batch])])
    return runs


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, default=hitches.BASE)
    parser.add_argument("--group", action="append", required=True, nargs="+")
    parser.add_argument("--out", type=Path, required=True)
    opts = parser.parse_args()
    result = study(opts.base, opts.group)
    opts.out.write_text(json.dumps(result, indent=2, allow_nan=False) + "\n")
