"""Compare 1440p practice with one client, or a second, idle lobby.

Every background client uses a distinct -UserDir and a real-time lobbyrotate
exercise. The foreground uses the fixed-clock practice course. A lobby's
name is the corresponding course name followed by "idle".
"""
import argparse
from datetime import datetime
import json
from pathlib import Path
import re

import hitches


def event(log, key):
    hits = re.findall(r"^\[([0-9.:-]+)\]\[ *(\d+)\].*?" + key, log, re.M)
    if len(hits) != 1:
        raise ValueError("Missing or repeated event " + key)
    date, count = hits[0]
    return datetime.strptime(date, "%Y.%m.%d-%H.%M.%S:%f"), int(count)


def scene(root, name, probe):
    if not re.fullmatch(r"[a-z0-9_]+", name):
        raise ValueError("Invalid test name")
    raw = (root / name / 'measured.log').read_text(errors="replace")
    cmd, = re.findall(r"^LogCsvProfiler: .*?commandline=(.*)$", raw, re.M)
    if (not {"-NightSandbox", "-RenderOffscreen", "-NightRealtime", "-NightExercise=lobbyrotate",
             "-NoSound", "-NoVSync"} <= set(cmd.split())
            or ("-NightIdleProbe" in cmd.split()) != probe):
        raise ValueError("Expected a real-time offscreen test")
    if "NightRefocus=" not in cmd:
        if not {"-ResX=2560", "-ResY=1440"} <= set(cmd.split()):
            raise ValueError("Expected a second 1440p client")
        if re.search(r"t\.MaxFPS \d", cmd):
            raise ValueError("Do not force a rate during the concurrency comparison")
    if "r.TranslucencyLightingVolume 0" in cmd:
        raise ValueError("Use the packaged game settings")
    full = (root / name / "Saved/Logs/PromptsNight.log").read_text(errors="replace")
    if "NightRefocus=" not in cmd and hitches.launch_rate(full) != 120:
        raise ValueError("Expected the default 120 FPS background client before losing focus")
    if not re.search(r'r\.TranslucencyLightingVolume = "0"\s+LastSetBy: SystemSettingsIni', full):
        raise ValueError("Expected game project lighting settings")
    ready, _ = event(raw, "Lantern Shoals ready")
    end, _ = event(raw, "Closing logical shader library 'PromptsNight'")
    if probe:
        entered, _ = event(raw, r"Night lobby limit 1 cap 15\.00")
        if entered < ready or entered >= end:
            raise ValueError("Limiter active during world setup or missing")
    elif 'Night lobby limit' in raw:
        raise ValueError("Unexpected test limiter")
    return raw, ready, end


def focus(base, tag, expected):
    log, ready, done = scene(base, tag, True)
    t0, f0 = event(log, r"Night lobby limit 1 cap 15\.00")
    t1, f1 = event(log, rf"Night lobby limit 0 cap {expected}\.00")
    elapsed = (t1 - t0).total_seconds()
    if not 3 <= elapsed < 55 or t1 >= done:
        raise ValueError("Unexpected quiet interval")
    measured = (f1 - f0) % 1000 / elapsed
    return dict(run=tag, foreground=expected, restored=expected,
                inactive_seconds=elapsed, measured_fps=round(measured, 3))


def group(base, tags):
    result = {}
    for label, name in zip(("single", "overlap", "limited"), tags, strict=True):
        report = hitches.read(base, name, "practice")
        raw = (base / name / "measured.log").read_text(errors="replace")
        if "-NightPassRun" not in raw or "Snowcap course leg 9" not in raw:
            raise ValueError("Incomplete route")
        if "r.TranslucencyLightingVolume 0" in raw:
            raise ValueError("Use project lighting")
        if (report["setup"]["width"], report["setup"]["height"]) != (2560, 1440):
            raise ValueError("Expected a 1440p course")
        start, _ = event(raw, "Night exercise practice 1s phase")
        end, _ = event(raw, "Night times recorded " + name)
        if label != "single":
            menu, ready, closed = scene(base, name+"idle", label == "limited")
            report["background_limit_fps"] = 15 if label == "limited" else 120
            if not ready < start < end < closed or 'Night lobby limit 0 cap' in menu:
                raise ValueError("The lobby must be ready throughout the course")
            if label == "limited" and event(menu, "Night lobby limit 1 cap")[0] >= start:
                raise ValueError("Late focus change")
        result[label] = report
    if len({r["seed"] for r in result.values()}) != 1 or len({r["run"] for r in result.values()}) != 3:
        raise ValueError("Expected three runs of one seed")
    return result


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--base", type=Path, default=hitches.BASE)
    p.add_argument("--runs", action="append", nargs=3, required=True,
                   metavar=("SINGLE", "TWO", "LIMITED"))
    p.add_argument("--focus", action="append", nargs=2, required=True, metavar=("LOBBY", "FPS"))
    p.add_argument("--out", type=Path, required=True)
    args = p.parse_args()
    result = dict(drives=[group(args.base, tags) for tags in args.runs],
                  focus=[focus(args.base, tag, int(hz)) for tag, hz in args.focus])
    args.out.write_text(json.dumps(result, indent=2, allow_nan=False) + "\n")
    for item in result["drives"]:
        print(item["single"]["seed"], [r["fps"] for r in item.values()])
    print(result["focus"])
