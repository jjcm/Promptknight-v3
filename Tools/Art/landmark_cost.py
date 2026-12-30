"""Compare 18 matched building views on two packaged Unreal Development clients.

Run capture in an empty folder, then report in a separate process. Keep the
actor, graphics settings and cooked content identical. Supply both binaries.
The script never changes the user's settings or connects to a match.
"""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import statistics
import subprocess

SCENES = Path(__file__).with_name("landmark_views.csv").read_text().splitlines()
START, LENGTH, PAIRS = 22, 90, 6
FRAMES = START + LENGTH*len(SCENES)
FLAGS = """-RenderOffscreen -NoSound -NoFocus -NoSplash -NoScreenMessages -NoCrashReports
-unattended -windowed -ResX=2560 -ResY=1440 -stdout -NightSandbox
-NightExercise=survey -NightSeed=17 -NightStillFrames=90 -NightHz=30 -NightTiming
-NightQuality=0 -FixedSeed -NoVSync -NightLimit=135
-ini:GameUserSettings:[ScalabilityGroups]:sg.ResolutionQuality=100""".split()
FLAGS.extend([f"-csvCaptureFrames={FRAMES}", "-ExecCmds=t.MaxFPS 0"])
NAMES = ("FrameTime", "GPUTime", "GameThreadTime", "RenderThreadTime")
PLACES = ("Nocturne", "Foundry", "Hangar")


def views(i):
    first = (6*i + i//3*3) % len(SCENES)
    return SCENES[first:] + SCENES[:first]


def launch(folder, command, i):
    tag = folder.name
    sub = folder/"Saved"/"Views"
    sub.mkdir(parents=True, exist_ok=False)
    (folder/"Saved"/"QA"/"Timing").mkdir(parents=True)
    (sub/(tag+".csv")).write_text("\n".join(views(i))+"\n")
    flags = FLAGS + [f"-UserDir={folder}/", f"-NightOut={tag}", f"-NightCache={tag}",
                     f"-NightSession={tag}", f"-NightViews={tag}", f"-abslog={folder}/unreal.log"]
    with (folder/"stdout.log").open("xb") as stream:
        subprocess.run([str(command.resolve(strict=True)), *flags], stdout=stream, stderr=subprocess.STDOUT,
                       check=True, timeout=200)


def capture(root, before, now):
    root.mkdir(parents=True, exist_ok=False)
    clients = [("before", before), ("now", now)]
    for name, exe in clients:
        launch(root/("warm"+name), exe, 0)
    for i in range(PAIRS):
        for name, exe in (clients[::-1] if i%2 else clients):
            launch(root/f"{name}pair{i+1}", exe, i)


def read(folder, i):
    log = (folder/"unreal.log").read_text(errors="replace")
    required = FLAGS[:-1] + ["Cmd: t.MaxFPS 0"] + ["Night scale settings group=100.00 render=100.00",
                        "Lantern Shoals ready.", "Log file closed"]
    if any(x not in log for x in required) or "Empty survey" in log:
        raise ValueError(f"Missing settings, cameras or clean shutdown in {folder.name}")
    reel = folder/"Saved"/"Views"/(folder.name+".csv")
    if reel.read_text().splitlines() != views(i):
        raise ValueError("Unmatched cameras")
    path, = (folder/"Saved"/"Profiling"/"CSV").glob("*.csv")
    # A single startup event field can contain the full shader log.
    csv.field_size_limit(16 << 20)
    with path.open(encoding="utf-8-sig") as file:
        # Stat columns can appear mid-round. Use the final header. Ignore UE metadata.
        table = list(csv.reader(line for line in file if not line.startswith("[")))
    data, header = table[1:-1], table[-1]
    if len(data) != FRAMES or header[0] != "EVENTS":
        raise ValueError("Incomplete Unreal trace")
    col = header.index("PromptKnight/Sample")
    samples = {int(row[col]): row for row in data if row[col] != "0"}
    result = {}
    for k, camera in enumerate(views(i)):
        # No camera-cut or first-frame work. A GPU counter may lag the game
        # thread by a few frames. Drop 25 frames at the start and five at the end.
        begin = START + LENGTH*k + 1
        shot = camera.split(",")[0]
        rows = [[float(samples[n][header.index(key)]) for key in NAMES]
                for n in range(begin+25, begin+LENGTH-5)]
        if not all(math.isfinite(v) and v>0 for r in rows for v in r):
            raise ValueError("Missing GPU or thread counters")
        result[shot] = rows
    return result, hashlib.sha256(path.read_bytes()).hexdigest()


def metrics(rows):
    frames, gpu, game, render = zip(*rows)
    return [statistics.median(z) for z in (frames, gpu, game, render)] + [
        sorted(x)[math.ceil(.95*len(x))-1] for x in (frames, gpu)]


def report(root):
    traces = {"before": [], "now": []}
    hashes = {}
    for variant, runs in traces.items():
        for i in range(PAIRS):
            tag = f"{variant}pair{i+1}"
            shots, hashes[tag] = read(root/tag, i)
            runs.append(shots)
    shots = list(traces["now"][0])
    if len(shots) != 18 or len(set(hashes.values())) != 2*PAIRS:
        raise ValueError("Missing view or duplicate trace")

    def summary(group):
        result = {}
        for variant, runs in traces.items():
            per_run = [metrics([r for shot in group for r in run[shot]]) for run in runs]
            result[variant] = [round(statistics.median(xs), 4) for xs in zip(*per_run)]
            if len(group)>1:
                result[variant+"_gpu_by_run"] = [round(row[1], 4) for row in per_run]
        return result

    return dict(method="Six pairs with alternating launch order and rotated cameras. Median of per-run measurements in ms. Percentiles use nearest rank. Static views only.",
                resolution=[2560,1440], samples_per_view_per_run=60, pairs=PAIRS,
                metrics=["frame_ms","gpu_ms","game_ms","render_ms","frame_p95_ms","gpu_p95_ms"],
                all_views=summary(shots),
                by_site={p:summary([s for s in shots if s.startswith(p)]) for p in PLACES},
                by_view={s:summary([s]) for s in shots}, source_sha256=hashes)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--capture", nargs=2, type=Path, metavar=("BEFORE","AFTER"))
    args = parser.parse_args()
    root = args.root.resolve()
    if args.capture:
        capture(root, *args.capture)
    else:
        print(json.dumps(report(root), indent=2))
