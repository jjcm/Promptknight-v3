"""A/B the Grand Sunspire render against the unsplit facade mesh.

Run after building PromptsNightEditor. The report contains triangles and
pixel distances. Use a graphics profiler for GPU time or draw-call cost.
"""
import argparse
from collections import defaultdict
import json
import math
import os
from pathlib import Path
import re
import subprocess

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
HOME = ROOT / "Saved/Tests/Sunspire"
BASE = (91500, 40125, 7850)
WIDTH, HEIGHT = 1600, 900
# Local eye, target and horizontal lens. The two scopes have precisely the
# same eye and direction as two distant, wide-angle cameras.
VIEWS = {
    "Door": (4170, 1240, 185, 2940, 745, 147, 76),
    "Beds": (-880, -365, 148, -1048, -962, 115, 79),
    "Lobby": (2100, 623, 176, 1400, 1070, 138, 82),
    "Band": (6470, 4914, 3480, 120, 0, 2160, 73),
    "Roof": (-5237, -6994, 5874, 0, 0, 3900, 71),
    "Border": (19004, -5810, 5768, 0, 0, 1918, 82),
    "North": (-13190, 21998, 9020, 0, 0, 2303, 77),
    "East": (27580, -5905, 9990, 0, 0, 2632, 73),
    "Scope": (27580, -5905, 9990, 0, 0, 2632, 17),
    "Sun": (41600, 2890, 8019, 0, 0, 2380, 69),
    "Zoom": (-13190, 21998, 9020, 0, 0, 2303, 22),
}
CUTS = ("Whole", "Holes", "Gaps", "Restore")
FULL = {"Door", "Beds", "Lobby", "Band", "Roof", "Scope", "Zoom"}
WIDE = {"North", "Sun", "East"}
DAMAGE = re.compile(r"Night wall sample (\w+)\. (\d+) hidden of (\d+) including (\d+) cloth")
SHAPE = re.compile(
    r"Night trim view (\d+) at (-?\d+) (-?\d+) (-?\d+) lens (\d+), "
    r"(\d+) / (\d+) omitted, component (\d+), visible (\d+)"
)


def samples(cameras=VIEWS):
    for camera, (x, y, z, a, b, c, lens) in cameras.items():
        pitch = math.degrees(math.atan2(c - z, math.hypot(a - x, b - y)))
        yaw = math.degrees(math.atan2(b - y, a - x))
        eye = x + BASE[0], y + BASE[1], z + BASE[2]
        for cut in CUTS:
            yield camera, cut, eye, pitch, yaw, lens


def capture(folder, original):
    cues = folder / "Saved/Views"
    cues.mkdir(parents=True)
    plan = []
    for camera, cut, eye, pitch, yaw, lens in samples():
        xyz = ",".join(map(str, eye))
        plan.append(f"{camera}{cut},{xyz},{pitch:.3f},{yaw:.3f},{lens},water")
    (cues / "detail.csv").write_text("\n".join(plan) + "\n")
    command = [
        "bash", "Tools/ue.sh", "exercise", "-port=24931", "-NightSandbox", "-NoVSync", "-NoSound",
        "-NightProfile=spirelod", "-NightCache=spirelod", f"-UserDir={folder}/", "-NightOut=spirelod",
        "-NightExercise=survey", "-NightViews=detail", "-NightStillFrames=36", "-NightHz=30",
        "-NightLimit=280", "-NightSeed=8179", "-NightStocked=8179", "-NightQuality=0",
        "-NightMaskProof", "-NightTrimSurvey",
    ]
    if original:
        command.append("-NightOriginalTrim")
    env = dict(os.environ, NIGHT_WIDTH=str(WIDTH), NIGHT_HEIGHT=str(HEIGHT))
    env.pop("NIGHT_MIXDOWN", None)
    with (folder / "render.log").open("xb") as out:
        subprocess.run(command, cwd=ROOT, check=True, env=env, stdout=out, stderr=subprocess.STDOUT)


def inventory(folder, original):
    log = (folder / "render.log").read_text(errors="replace")
    if re.search(r"Fatal error|Ensure condition failed|Log\w+: Error:|Failed to compile Material", log):
        raise ValueError(f"Review Unreal errors under {folder}")
    expected = list(samples())
    entries = list(DAMAGE.finditer(log))
    if len(entries) != len(expected):
        raise ValueError("Every viewpoint needs intact, partly damaged, largely damaged and restored shots.")
    masks, geometry = {}, {}
    for i, (camera, cut, eye, _, _, lens) in enumerate(expected):
        hit = entries[i]
        name = camera + cut
        if name != hit[1]:
            raise ValueError(f"Unexpected frame {hit[1]}, wanted {name}")
        masks[name] = tuple(map(int, hit.groups()[1:]))
        if original:
            continue
        end = entries[i+1].start() if i+1 < len(entries) else len(log)
        # A shadow or auxiliary pass may submit a component again. Use one
        # record per primitive per frame, at this shot's exact lens and eye.
        pixels = WIDTH * .5 / math.tan(math.radians(lens) * .5)
        frames = defaultdict(dict)
        for record in SHAPE.findall(log, hit.end(), end):
            frame, x, y, z, focal, omitted, fine, component, visible = map(int, record)
            if (x, y, z) != eye or abs(pixels - focal) > 1:
                continue
            if not (0 <= omitted <= fine <= visible) or not component:
                raise ValueError(f"Invalid triangle counts at {name}")
            frames[frame][component] = (omitted, fine, visible)
        # Ignore the first sample while the render thread catches up with
        # changes to component visibility. Use a single settled frame.
        if not frames:
            raise ValueError(f"No trim sample at {name}")
        last = frames[max(frames)]
        skipped, fine, visible = (sum(col) for col in zip(*last.values()))
        if camera in FULL and skipped:
            raise ValueError(f"Detail lost in close view {name}")
        if cut in ("Whole", "Restore") and camera in WIDE and not skipped:
            raise ValueError(f"No distant triangle reduction at {name}")
        geometry[name] = dict(components=len(last), submittedFull=visible,
                              eligible=fine, skipped=skipped, submitted=visible-skipped)
    return masks, geometry


def rgb(folder, name):
    with Image.open(folder / "Saved/Shots/spirelod" / f"{name}.png") as image:
        if image.size != (WIDTH, HEIGHT):
            raise ValueError(f"Wrong image size for {name}")
        return np.asarray(image.convert("RGB"), dtype=np.int16)


def compare(base):
    before, after = base / "original", base / "adaptive"
    reference, _ = inventory(before, True)
    masks, geometry = inventory(after, False)
    if reference != masks:
        raise ValueError("Compared different section masks")
    states = {k: masks["Door"+k] for k in CUTS}
    if not (states["Whole"] == states["Restore"] and states["Whole"][0] == 0
            and 0 < states["Holes"][0] < states["Gaps"][0] < states["Gaps"][1]):
        raise ValueError("Invalid damage progression")
    views = {}
    for camera, cut, *_ in samples():
        name = camera+cut
        if masks[name] != states[cut]:
            raise ValueError(f"Unexpected change to mask at {name}")
        a, b = rgb(before, name), rgb(after, name)
        diff = np.abs(a-b)
        peak = diff.max(axis=2)
        middle = diff[HEIGHT*3//8:HEIGHT*5//8, WIDTH*3//8:WIDTH*5//8]
        stats = dict(rgbMAE=round(float(diff.mean()), 5), centreMAE=round(float(middle.mean()), 5),
                     pixelsOver32=int((peak > 32).sum()))
        views[name] = {**geometry[name], **stats}
    return dict(pixels=[WIDTH, HEIGHT], centre="middle quarter of width and height",
                units="8-bit RGB. Triangle counts cover sampled components carrying fine detail.",
                masks={key: dict(hidden=a, total=b, clothHidden=c) for key, (a, b, c) in states.items()},
                views=views)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--name", required=True, help="New folder in Saved/Tests/Sunspire")
    cli.add_argument("--compare", action="store_true", help="Read an existing pair of runs")
    args = cli.parse_args()
    if not re.fullmatch(r"[a-z][a-z0-9_-]{0,32}", args.name):
        cli.error("Use a short lower-case name.")
    base = HOME / args.name
    if not args.compare:
        base.mkdir(parents=True)
        capture(base / "original", True)
        capture(base / "adaptive", False)
    report = compare(base)
    (base / "Detail.json").write_text(json.dumps(report, indent=2) + "\n")
    worst = max(report["views"], key=lambda k: report["views"][k]["centreMAE"])
    print("Largest centre difference", worst, report["views"][worst]["centreMAE"])
    for camera in VIEWS:
        entry = report["views"][camera+"Whole"]
        print(camera, entry["skipped"], "omitted of", entry["submittedFull"], "sampled triangles")


if __name__ == "__main__":
    main()
