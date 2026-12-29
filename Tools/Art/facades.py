"""Compare the old per-frame wall uniforms with the persistent scene data.

Pass two fixed-clock NightMaskProof runs per platform in baseline, candidate
order. Publish only counts and digests. Screens and logs stay in the QA tree.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image

from hitches import BASE, sha
from translucency import shots


STATES = ("Whole", "Holes", "Gaps", "Restore")


def samples(folder, baseline):
    log = (folder / "measured.log").read_text(errors="replace")
    command, = re.findall(r"^LogCsvProfiler: .*?commandline=(.*)$", log, re.M)
    flags = set(command.strip('"').split())
    required = {"-NightSandbox", "-NightExercise=survey", "-NightFilm", "-FixedSeed", "-RenderOffscreen",
                "-ResX=1600", "-ResY=900", "-NightStillFrames=19", "-NightHz=30", "-NightFront=1",
                "-NightStocked=8179", "-NightSeed=8179", "-NightQuality=0", "-NightMaskProof"}
    if not required <= flags or ("-NightPrivateFacades" in flags) != baseline:
        raise ValueError("Use matched 900p captures with private buffers on the baseline only")
    if ("Closing logical shader library 'PromptsNight'" not in log
            or "Fatal error" in log or "Ensure condition failed" in log):
        raise ValueError("Failed or incomplete capture")
    series = shots(folder)
    masks = re.findall(r"Night wall sample (\w+)\. (\d+) hidden of (\d+) including (\d+) cloth", log)
    if not series or len(series) % 4 or len(series) != len(masks):
        raise ValueError("Expected four visibility states per camera")
    counts = {}
    for i, ((name, camera), (label, hidden, total, cloth)) in enumerate(zip(series, masks)):
        key = STATES[i % 4]
        if i % 4 == 0:
            first, pos = name[:-len(key)], camera
        if name != first + key or label != name or camera != pos:
            raise ValueError("Camera or state changed within a comparison")
        section = int(hidden), int(total), int(cloth)
        if (not 0 <= section[2] <= section[0] <= section[1] or section[1] <= 0 or
                section != counts.setdefault(key, section)):
            raise ValueError("Invalid or inconsistent visibility count")
    if (counts["Whole"][0] or counts["Restore"] != counts["Whole"]
            or not 0 < counts["Holes"][0] < counts["Gaps"][0] < counts["Whole"][1]
            or not counts["Holes"][2] or len({c[1] for c in counts.values()}) != 1):
        raise ValueError("Incomplete destruction or restoration")
    return series, counts, "-LLM" in flags


def load(folder, name):
    with Image.open(folder / "Saved/Shots" / folder.name / (name + ".png")) as im:
        if im.size != (1600, 900):
            raise ValueError("Unexpected image dimensions")
        return np.asarray(im.convert("RGB"), dtype=np.int16)


def compare(root, a, b):
    if a == b or not all(re.fullmatch("[a-z0-9_]+", tag) for tag in (a, b)):
        raise ValueError("Expected two distinct test tags")
    left, right = root / a, root / b
    original = samples(left, True)
    if original != samples(right, False):
        raise ValueError("Cameras, tracker settings or visibility masks differ")
    series, counts, _ = original
    errors, visible = [], []
    for i, (name, _) in enumerate(series):
        old, new = load(left, name), load(right, name)
        diff = np.abs(old - new)
        errors.append((float(diff.mean()), int((diff.max(axis=2) > 36).sum())))
        if i % 4 == 0:
            intact = new
        if i % 4 == 2:
            visible.append(int((np.abs(intact - new).max(axis=2) > 36).sum()))
    # A solid-colour frame or an ignored visibility mask could match perfectly.
    if max(visible) < 1600 * 900 // 20:
        raise ValueError("No camera saw a substantial change when removing sections")
    return dict(before=a, after=b, comparisons=len(errors), width=1600, height=900,
                camera_sha256=sha(next((left / "Saved/Views").glob("*.csv"))),
                states={k: dict(hidden=v[0], total=v[1], clothHidden=v[2]) for k, v in counts.items()},
                mean_abs_rgb_255=round(float(np.mean([e[0] for e in errors])), 8),
                max_pixels_over_36=max(e[1] for e in errors), most_pixels_changed_by_damage=max(visible))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--root", type=Path, default=BASE)
    p.add_argument("--out", type=Path)
    p.add_argument("pairs", nargs="+", help="platform:baseline:candidate")
    args = p.parse_args()
    tests = []
    for pair in args.pairs:
        name, a, b = pair.split(":")
        if name not in {"mac", "linux", "windows_wine"}:
            p.error("Use mac, linux or windows_wine")
        tests.append(dict(platform=name, **compare(args.root, a, b)))
    report = json.dumps(tests, indent=2) + "\n"
    if args.out:
        args.out.write_text(report)
    else:
        print(report, end="")
