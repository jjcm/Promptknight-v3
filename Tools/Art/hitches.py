"""Compare complete game-clock windows from paired -NightTiming runs.

python3 -B Tools/Art/hitches.py landing:old1:new1 garage:old2:new2
Runs live at Saved/QA/Passes/<tag> with their own -UserDir, a measured.log
and Saved/QA/Timing/<tag>.csv. Only approved aggregate fields leave a run.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re

import numpy as np
from pacing import distribution


# Half-open intervals in simulated seconds. Keeping identical first and last
# ticks on both sides prevents an isolated spike from choosing the window.
WINDOWS = {
    "flight": (3, 1., 15., 100),
    # The first lights near the Night Market rooftop appear at ~16 seconds.
    # Keep the turn and the arrival in a second window, including the first frame.
    "drop": (3, 0., 17.5, 100),
    "landing": (3, 16.55, 17.16, 100),
    "first_hud": (4, 0., .1, 1),
    "garage": (4, .1, .65, 1),
    "map": (4, .78, 1., 1),
    "practice": (4, 0., 24., 1),
    "battle": (4, 0., 20., 100),
}
BASE = Path(__file__).resolve().parents[2] / "Saved/QA/Passes"


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def measure(trace, window):
    phase, start, end, actors = WINDOWS[window]
    if trace.ndim != 1 or len(trace) < 2:
        raise ValueError("Incomplete timing file")
    if any(not np.isfinite(trace[k]).all() for k in trace.dtype.names):
        raise ValueError("Non-finite timing")
    wall = np.diff(trace["wall_ms"])
    if np.any(wall <= 0):
        raise ValueError("Non-monotonic timing")
    elapsed = trace["elapsed"]
    sel = np.flatnonzero((trace["phase"] == phase) & (elapsed >= start) & (elapsed < end))
    if not len(sel) or sel[0] == 0 or not np.all(np.diff(sel) == 1):
        raise ValueError("Missing or split window")
    ticks = np.arange(int(np.ceil(start * 60)), int(np.ceil(end * 60)))
    if len(sel) != len(ticks) or np.any(abs(elapsed[sel] - ticks / 60) > .0003):
        raise ValueError("Expected a complete 60 Hz simulation window")
    if not np.all(trace["active"][sel] == actors):
        raise ValueError("Unexpected number of participants")
    frames = trace[sel]
    durations = wall[sel - 1]
    i = int(np.argmax(durations))
    result = distribution(np.rec.fromarrays([durations] + [frames[k] for k in ("game", "render", "rhi", "gpu", "wait")],
                                            names="ms,game,render,rhi,gpu,wait"))
    if window == "drop":
        # Retain individual hitches so a spike that just crosses the end
        # of the flight interval cannot be mistaken for a fix.
        result["long_frames"] = [
            dict(tick=int(ticks[j]), wall_ms=round(float(frames["wall_ms"][j]), 3),
                 duration_ms=round(float(durations[j]), 3))
            for j in np.flatnonzero(durations > 25)
        ]
    result["peak_tick"] = int(ticks[i])
    result["game_peak_ms"] = round(float(frames["game"].max()), 3)
    return result


def engine_rows(path):
    """The CSV header grows when new counters first appear."""
    # EngineInit packs many startup markers into a single large field.
    old = csv.field_size_limit(16 << 20)
    try:
        with path.open() as f:
            return [r for r in csv.reader(f) if r and r[0] not in {"[Metadata]", "[HasHeaderRowAtEnd]"}]
    finally:
        csv.field_size_limit(old)


def scopes(folder, selected):
    """Use tagged samples to avoid assuming the game starts on the first CSV frame."""
    files = list((folder / "Saved/Profiling/CSV").glob("*.csv"))
    if not files:
        return {}
    path, = files
    rows = engine_rows(path)
    header = next(r for r in reversed(rows) if "PromptKnight/Sample" in r)
    stamp = header.index("PromptKnight/Sample")
    samples = {}
    for r in rows:
        if len(r) <= stamp or not r[stamp] or r[stamp] == "PromptKnight/Sample":
            continue
        i = int(float(r[stamp])) - 1
        if i in selected:
            if i in samples:
                raise ValueError("Duplicate engine sample")
            samples[i] = r
    if set(samples) != selected:
        raise ValueError("Incomplete engine timing capture")
    fields = {name: j for j, name in enumerate(header) if name.startswith("PromptKnight/GameThread/")}
    times = {}
    for name, col in fields.items():
        vals = [float(row[col] or 0) if col < len(row) else 0. for row in samples.values()]
        peak = max(vals)
        if peak > .05:
            times[name.rsplit("/", 1)[-1]] = round(peak, 3)
    return {"engine_sha256": sha(path), "peak_section_ms": times}


def settings(log, realtime=False):
    """Only whitelist reportable fields. Never store a full launch line."""
    cmd, = re.findall(r"^LogCsvProfiler: .*?commandline=(.*)$", log, flags=re.M)
    if cmd.startswith('""') and cmd.endswith('""'):
        cmd = cmd[2:-2]  # CsvProfiler quotes the value, including its final option.
    tokens = set(cmd.split())
    if not {"-NightTiming", "-NightFly", "-NoVSync", "-RenderOffscreen"} <= tokens:
        raise ValueError("Expected offscreen timing run with VSync disabled")
    audio = tokens.intersection({"-NoSound", "-NonRealtimeAudio", "-DeterministicAudio"})
    mixing = audio == {"-NonRealtimeAudio"} and realtime
    if mixing:
        if ("Initializing audio mixer using platform API: 'NonRealtime'" not in log
                or not re.search(r"Audio device \d+ render mode: NonRealtime\b", log)):
            raise ValueError("No offline audio mixer in the log")
    elif audio != {"-NoSound"}:
        raise ValueError("Unknown audio mode or mixed timing options")
    if ("-NightRealtime" in tokens) != realtime:
        raise ValueError("Unexpected simulation clock")

    def value(name, pattern=r"\d+"):
        val, = re.findall(r"(?:^|\s)-" + name + "=(" + pattern + r")(?=\s|$)", cmd)
        return val

    opts = dict(width=int(value("ResX")), height=int(value("ResY")), quality=int(value("NightQuality")),
                exercise=value("NightExercise", r"skipper|practice"), hz=int(value("NightHz")))
    if opts["hz"] != 60 or opts["quality"] != 0 or not min(opts["width"], opts["height"]):
        raise ValueError("Expected 60 Hz setup and Quality graphics")
    if "-NightSkin=sol" not in tokens:
        raise ValueError("Unexpected test skin")
    if "Night scale settings group=100.00 render=100.00" not in log:
        raise ValueError("Expected full resolution")
    if "-LLM" in tokens:
        opts["memory_tracker"] = True
    if "-NightGlidePass" in tokens:
        opts["glide_district"] = int(value("NightGlideDistrict"))
        if "-FixedSeed" not in tokens or not re.search(r"Night signal own set pin -?\d+ -?\d+\s*$", log, re.M):
            raise ValueError("Invalid or missing drop district or seed control")
    if mixing:
        opts['audio'] = 'offline'
    return opts


def hardware(log):
    """Report fixed names only. GPU metadata can include untrusted user text."""
    def field(key):
        value, = re.findall(r'LogCsvProfiler: Display: Metadata set : ' + key + r'="([^"\n]*)"\s*$', log, re.M)
        return value

    platform, rhi = field("platform"), field("rhiname")
    renderer = {("Mac", "Metal"): "metal", ("Linux", "Vulkan"): "vulkan",
                ("Windows", "D3D11"): "d3d11", ("Windows", "D3D12"): "d3d12",
                ("Windows", "Vulkan"): "windows-vulkan"}.get((platform, rhi))
    if renderer is None:
        raise ValueError("Unsupported platform and graphics API")
    name = {"Apple M2 Ultra": "Apple M2 Ultra",
            "NVIDIA RTX PRO 6000 Blackwell Workstation Edition": "RTX PRO 6000 Blackwell"}
    return dict(renderer=renderer, device=name.get(field("gpu"), "Other GPU"))


def launch_rate(log):
    """Read the engine limit separately from VSync and the fixed simulation rate."""
    rates = re.findall(r"LogWorld: Bringing World .* up for play \(max tick rate (\d+)\)", log)
    if len(rates) != 1 or not 0 <= int(rates[0]) <= 1000:
        raise ValueError("Expected one world and its initial frame limit")
    # ExecCmds run after map creation and can supersede the reported value.
    if re.search(r"\bt\.MaxFPS(?:[ \t]+|[ \t]*=[ \t]*)[-+.\d]", log, re.I):
        raise ValueError("Explicit rate override in a default-rate test")
    return int(rates[0])


def flight_path(log):
    """Reject a changed map choice, timing or pilot path in a glide comparison."""
    ticks = (32, 37, 38, 39, 41, 42, 50, 72, 168, 300, 480, 720, 900)
    samples = re.findall(r"Night glide (\d+) (\d+\.\d+) (-?\d+\.\d+ -?\d+\.\d+ -?\d+\.\d+)\s*$",
                         log, flags=re.M)
    if len(samples) != len(ticks) or any(
            int(mark) != i or abs(float(t) - ticks[i] / 60) > .0006
            for i, (mark, t, _) in enumerate(samples)):
        raise ValueError("Missing or mistimed glide camera samples")
    return hashlib.sha256("\n".join(xyz for _, _, xyz in samples).encode()).hexdigest()


def launcher_record(text):
    """Read only the launcher's public hash and the driver cache size."""
    fields = re.fullmatch(r"([a-f0-9]{64})  PromptKnight\.sh\n"
                          r"(?:No NVIDIA disk cache|driver cache KiB ([1-9]\d{0,8}))\n?", text)
    if not fields:
        raise ValueError("Invalid launcher measurement")
    return dict(sha256=fields[1], cache_kib=int(fields[2] or 0))


def dxvk_cache(log, trace):
    """A repeat launch reuses driver pipelines, never a saved match or user profile."""
    start = re.findall(r"^Cache before (\d{1,12})$", log, re.M)
    end = re.findall(r"^Final driver cache bytes ([1-9]\d{0,11})$", log, re.M)
    if len(start) != 1 or len(end) != 1:
        raise ValueError("Missing DXVK cache measurements")
    # The DX11 experiment hits the roof one tick after the Vulkan experiment.
    where = np.flatnonzero((trace["phase"] == WINDOWS["drop"][0])
                           & (np.abs(trace["elapsed"] - 965 / 60) < .0003))
    if len(where) != 1 or where[0] == 0:
        raise ValueError("Missing DXVK roof sample")
    j = where[0]
    return dict(starting_cache_bytes=int(start[0]), final_nvidia_bytes=int(end[0]),
                roof_ms=round(float(trace["wall_ms"][j] - trace["wall_ms"][j-1]), 3))


def read(root, tag, window):
    if not re.fullmatch("[a-z0-9_]+", tag):
        raise ValueError("Expected a simple capture tag")
    folder = root / tag
    src = folder / "Saved/QA/Timing" / (tag + ".csv")
    log = (folder / "measured.log").read_text(errors="replace")
    if "Night times recorded " + tag not in log:
        raise ValueError("Interrupted run")
    if any((folder / "Saved/Shots").rglob("*.png")):
        raise ValueError("Screen captures distort frame times")
    opts = settings(log)
    if window in {"flight", "drop"}:
        if opts["exercise"] != "skipper" or "glide_district" not in opts:
            raise ValueError("Flight window requires a controlled glide")
        opts["route_sha256"] = flight_path(log)
        if "-ExecCmds=" in log:
            engine = (folder / "Saved/Logs/PromptsNight.log").read_text(errors="replace")
            for name in ("NumBufferedOcclusionQueries", "Occlusion.ResetHoldsBufferedFrames",
                         "AllowOcclusionQueries"):
                pattern = r'r\.' + re.escape(name) + r' = "(\d+|true|false)" +LastSetBy:'
                values = re.findall(pattern, engine)
                if values:
                    opts[name] = values[-1]
    seed, = re.findall(r"Night launch 1 humans on seed (\d+)", log)
    trace = np.genfromtxt(src, delimiter=",", names=True)
    result = measure(trace, window)
    if window == "drop":
        if "-trace=" in log or "-tracefile=" in log:
            raise ValueError("Use a separate run for tracing")
        # Keep platform labels separate even when the resolution and seed match.
        if (folder / "launcher.txt").exists():
            result["launcher"] = launcher_record((folder / "launcher.txt").read_text())
        if "LogMetal:" in log:
            opts["renderer"] = "metal"
        elif "LogVulkanRHI:" in log:
            opts["renderer"] = "vulkan"
        elif "LogD3D11RHI:" in log and "DXVK: v" in log:
            opts["renderer"] = "dxvk"
            if "Cache before " in log or "Final driver cache bytes " in log:
                result.update(dxvk_cache(log, trace))
        else:
            raise ValueError("Unknown renderer in drop measurement")
    if window in {"flight", "drop"}:
        result["private_buffers"] = "-NightPrivateFacades" in log
    phase, start, end, _ = WINDOWS[window]
    sel = (trace["phase"] == phase) & (trace["elapsed"] >= start) & (trace["elapsed"] < end)
    return dict(run=tag, setup=opts, seed=int(seed), timing_sha256=sha(src), **result,
                **scopes(folder, set(np.flatnonzero(sel))))


def compare(root, pair):
    label, left, right = pair.split(":")
    if label not in WINDOWS or left == right:
        raise ValueError("Choose a valid window and two distinct captures")
    before, after = [read(root, name, label) for name in (left, right)]
    if label == "flight" and (not before["private_buffers"] or after["private_buffers"]):
        raise ValueError("Use -NightPrivateFacades on the baseline flight only")
    if "launcher" in before or "launcher" in after:
        old, new = before.get("launcher"), after.get("launcher")
        if (not old or not new or old["sha256"] == new["sha256"] or old["cache_kib"] or not new["cache_kib"]
                or before["private_buffers"] or after["private_buffers"] or before["setup"]["renderer"] != "vulkan"):
            raise ValueError("Expected two Linux launchers, same walls and a newly populated cache")
    if "starting_cache_bytes" in before or "starting_cache_bytes" in after:
        if (before.get("starting_cache_bytes") != 0 or
                after.get("starting_cache_bytes", 0) < before["final_nvidia_bytes"]
                or before["private_buffers"] != after["private_buffers"]):
            raise ValueError("Expected a fresh profile and then a populated driver cache with the same walls")
    if before["setup"] != after["setup"]:
        raise ValueError("Capture settings differ")
    if before["seed"] != after["seed"] or ("engine_sha256" in before) != ("engine_sha256" in after):
        raise ValueError("Use the same seed and profiling mode")
    return dict(window=label, phase=WINDOWS[label][0], interval_s=list(WINDOWS[label][1:3]),
                before=before, after=after, peak_saved_ms=round(before["peak_ms"] - after["peak_ms"], 3))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("pairs", nargs="+", help="window:baseline:candidate")
    p.add_argument("--root", type=Path, default=BASE)
    p.add_argument("--out", type=Path)
    args = p.parse_args()
    comparisons = [compare(args.root, pair) for pair in args.pairs]
    if args.out:
        args.out.write_text(json.dumps(comparisons, indent=2) + "\n")
    for pair in comparisons:
        a, b = pair["before"], pair["after"]
        print(pair["window"], a["seed"], a["frames"], "frames, peak", a["peak_ms"], "to", b["peak_ms"], "ms")
