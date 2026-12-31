"""Paired offscreen timing of the Grand Sunspire with full and adaptive trim.

Run with a built editor on an otherwise idle Mac. The camera moves by cuts,
never while measuring. No screenshot encoding, scene logging or damage.
"""
import argparse
import csv
import json
import math
import os
from pathlib import Path
import re
from statistics import median
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sunspire_detail as detail


# Keep both modes in one executable. The two near cameras and the scope
# are controls, since the adaptive version should draw everything there.
ORDER = ("full", "adaptive", "adaptive", "full")
VIEWS = ("Door", "Beds", "North", "East", "Scope", "Sun")
CONTROL = {"Door", "Beds", "Scope"}
# The two-project test needs controls where the building is behind us.
# Each has the same eye and field of view as a shot facing the tower.
BUILD_ORDER = ("before", "after", "after", "before")
EXTRA = {
    "Uphill": (27580, -5905, 9990, 55640, -5905, 2362, 73),
    "Fields": (-13190, 21998, 9020, -38190, 49998, 1420, 77),
    "Stairs": (1610, -129, 553, 2468, -178, 705, 77),
    "Pool": (721, -349, 4381, 213, -555, 4180, 77),
    "Clock": (1500, -1733, 5028, 0, 0, 4928, 76),
    "Facade": (3976, -2688, 1891, 1225, -1203, 2172, 69),
}
BUILD_VIEWS = ("Uphill", "Door", "Beds", "North", "East", "Scope", "Sun",
               "Fields", "Facade", "Stairs", "Pool", "Clock")
BUILD_CONTROL = {"Uphill", "Fields"}
HOLD = 90
WARM, TAIL = 30, 5
VIEW = re.compile(r"Night survey timing (\w+) rows (\d+)-(\d+) cap ([-\d.]+)")
SCALE = re.compile(r"Night scale settings group=([\d.]+) render=([\d.]+)")
KEYS = ("wall", "game", "render", "rhi", "gpu")


def views(cameras=VIEWS):
    # Each camera appears at a different position in the second and
    # third traversals, in identical order across the paired launches.
    available = {v[0]: v[2:] for v in detail.samples(detail.VIEWS | EXTRA)}
    for i, turn in enumerate((0, 4, 2)):
        for key in cameras[turn:] + cameras[:turn]:
            eye, pitch, yaw, lens = available[key]
            yield key, f"{key}{i}", (*eye, f"{pitch:.3f}", f"{yaw:.3f}", lens, "water")


def capture(folder, mode, cameras=VIEWS, project=detail.ROOT):
    cues = folder / "Saved/Views"
    cues.mkdir(parents=True)
    (folder / "Saved/QA/Timing").mkdir(parents=True)
    (cues / "bench.csv").write_text("".join(
        ",".join(map(str, (name, *pose))) + "\n" for _, name, pose in views(cameras)
    ))
    cmd = [
        "bash", "Tools/ue.sh", "exercise", "-port=24932", "-NightSandbox", "-NoVSync", "-NoSound",
        "-NightProfile=spiregpu", "-NightCache=spiregpu", f"-UserDir={folder}/", "-NightOut=spiregpu",
        "-NightExercise=survey", "-NightViews=bench", f"-NightStillFrames={HOLD}", "-NightHz=30",
        "-NightLimit=180", "-NightSeed=8179", "-NightStocked=8179", "-NightQuality=0",
        "-NightTiming", "-NightNoFrames", "-FixedSeed",
        "-ini:GameUserSettings:[/Script/Engine.GameUserSettings]:FrameRateLimit=0.0",
        "-ini:GameUserSettings:[ScalabilityGroups]:sg.ResolutionQuality=100",
    ]
    if mode == "full":
        cmd.append("-NightOriginalTrim")
    env = dict(os.environ, NIGHT_WIDTH=str(detail.WIDTH), NIGHT_HEIGHT=str(detail.HEIGHT))
    env.pop("NIGHT_MIXDOWN", None)
    with (folder / "measure.log").open("xb") as log:
        subprocess.run(cmd, cwd=project, check=True, env=env, stdout=log, stderr=subprocess.STDOUT)


def statistics(points):
    def quantile(v, p):
        return round(sorted(v)[math.ceil(len(v)*p)-1], 4)
    return {k: [round(median(vals), 4), quantile(vals, .95)]
            for k in KEYS if (vals := [r[k] for r in points if r[k] > 0])}


def parse(folder, mode, cameras=VIEWS, project=None):
    log = (folder / "measure.log").read_text(errors="replace")
    if project is not None and str(project / "PromptsNight.uproject") not in log:
        raise ValueError(f"Unexpected project in {folder}")
    scale = SCALE.search(log)
    settings = ("-NightNoFrames", "-NightTiming", "-NightQuality=0", "-NoVSync", "-NightStocked=8179",
                f"-ResX={detail.WIDTH}", f"-ResY={detail.HEIGHT}", f"-NightStillFrames={HOLD}")
    if (("-NightOriginalTrim" in log) != (mode == "full") or
            any(value not in log for value in settings) or "-NightFullTrim" in log):
        raise ValueError(f"Unexpected render configuration in {folder}")
    sheet = (folder / "Saved/Views/bench.csv").read_text().splitlines()
    if sheet != [",".join(map(str, (name, *pose))) for _, name, pose in views(cameras)]:
        raise ValueError(f"Camera inputs changed in {folder}")
    if (not scale or tuple(map(float, scale.groups())) != (100., 100.) or
            "Night times recorded spiregpu" not in log or
            re.search(r"Fatal error|Ensure condition failed|Log\w+: Error:|Tracing Screenshot", log)):
        raise ValueError(f"Missing or contaminated trace at {folder}")
    with (folder / "Saved/QA/Timing/spiregpu.csv").open() as f:
        samples = [{k: float(v) for k, v in row.items()} for row in csv.DictReader(f)]
    marks = VIEW.findall(log)
    out = {key: [] for key in cameras}
    previous = None
    for (key, name, _), (actual, first, last, cap) in zip(views(cameras), marks, strict=True):
        if float(cap) != 0:
            raise ValueError(f"Unexpected frame cap {cap} in {folder}")
        a, b = int(first)-1, int(last)
        if name != actual or b-a != HOLD or a < 0 or b > len(samples) or previous not in (None, a):
            raise ValueError(f"Wrong camera range {actual} at {folder}")
        previous = b
        for i in range(a+WARM, b-TAIL):
            row = samples[i]
            row["wall"] = row["wall_ms"] - samples[i-1]["wall_ms"]
            if row["wall"] <= 0 or any(not math.isfinite(v) for v in row.values()):
                raise ValueError(f"Invalid sample {i} at {folder}")
            out[key].append(row)
    return [float(v) for v in scale.groups()], out


def run(root, order, replay, baseline=None):
    cameras = BUILD_VIEWS if baseline else VIEWS
    control = BUILD_CONTROL if baseline else CONTROL
    reference, subject = ("away", "hotel") if baseline else ("near_and_zoom", "wide")
    if baseline and baseline.resolve() == detail.ROOT.resolve():
        raise ValueError("Choose a different project for --versus")
    settings, runs = None, []
    for i, mode in enumerate(order):
        folder = root / f"{i}-{mode}"
        project = baseline if mode == "before" else detail.ROOT
        if not replay:
            capture(folder, mode, cameras, project)
        value, by_camera = parse(folder, mode, cameras, project if baseline else None)
        if settings is not None and settings != value:
            raise ValueError("Screen percentage changed during capture")
        settings = value
        sets = {reference: control, subject: set(cameras)-control}
        groups = {group: [r for c in chosen for r in by_camera[c]] for group, chosen in sets.items()}
        totals = {name: statistics(rows) for name, rows in (by_camera | groups).items()}
        readings = {key: sum(row["gpu"] > 0 for row in data) for key, data in by_camera.items()}
        if any(count != len(by_camera[k]) for k, count in readings.items()):
            raise ValueError(f"Missing GPU timestamps in {folder}")
        runs.append(dict(mode=mode, milliseconds=totals, gpu_samples=readings))
        print(i, mode, subject, totals[subject], "controls", totals[reference], flush=True)
    report = dict(order=order, cap_fps=0, resolution=[detail.WIDTH, detail.HEIGHT], scale=settings,
                  statistic=["median", "p95"], hold=HOLD, skip_start=WARM, skip_end=TAIL,
                  samples_per_view=3*(HOLD-WARM-TAIL), controls=sorted(control), runs=runs)
    if len(order) == 4:
        # Compare within adjacent pairs. Do not infer a speedup that can't
        # be separated from the variation at full-detail control views.
        deltas = {}
        for group in runs[0]["milliseconds"]:
            ms = [r["milliseconds"][group] for r in runs]
            deltas[group] = {k: [round(ms[i][k][0]-ms[j][k][0], 4) for i, j in ((1, 0), (2, 3))]
                             for k in KEYS if all(k in v for v in ms)}
        metric = "after_minus_before" if baseline else "adaptive_minus_full"
        report["paired_median_ms_"+metric] = deltas
        if baseline:
            report["above_control_ms"] = {
                k: [round(a-b, 4) for a, b in zip(deltas[subject][k], deltas[reference][k], strict=True)]
                for k in KEYS if k in deltas[subject] and k in deltas[reference]
            }
    return report


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--name", required=True)
    ap.add_argument("--trial", action="store_true", help="validate the readout from one full-detail run")
    ap.add_argument("--replay", action="store_true", help="read previously captured traces only")
    ap.add_argument("--versus", type=Path, help="compare with a separate built Unreal checkout, using each project's default detail")
    args = ap.parse_args()
    if args.versus:
        args.versus = args.versus.resolve()
        if args.versus == detail.ROOT or not (args.versus / "PromptsNight.uproject").is_file():
            ap.error("Use a different built PromptKnight checkout for --versus")
    if not re.fullmatch(r"[a-z][a-z0-9]{1,19}", args.name):
        ap.error("Use a lowercase session name")
    root = detail.HOME / args.name
    if not args.replay:
        root.mkdir(parents=True, exist_ok=False)
    order = BUILD_ORDER if args.versus else ORDER
    data = run(root, order[:1] if args.trial else order, args.replay, args.versus)
    text = json.dumps(data, indent=2, allow_nan=False) + "\n"
    if args.replay:
        if (root / "Pacing.json").read_text() != text:
            raise ValueError("Stored report differs from traces")
    else:
        (root / "Pacing.json").write_text(text)


if __name__ == "__main__":
    main()
