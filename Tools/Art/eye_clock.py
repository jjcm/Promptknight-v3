"""Repeat cue preparation and eye fitting for an existing private wider view.

Run inside stepstudyNN on Sabin, with the review tag and actor ID.
No GPU is required. A separate scratch copy is used for each pass.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main(actor, trial):
    root = Path.cwd()
    assert root.parent == Path.home() / "demoBuild/prompts-night/studies"
    assert re.fullmatch("stepstudy[0-9]{2,4}", root.name)
    assert re.fullmatch("review[0-9]{2,4}", trial)
    assert re.fullmatch("p[0-9a-f]{32}", actor)
    base = root / trial
    code = root / ("stage" + trial) / "Tools/Forge"
    report = json.loads((base / "wide.json").read_bytes())
    film = report["shots"]["watch"]
    eyes = Path("runs") / ("eyes_" + actor)
    take = eyes / "films/watch.mp4"
    assert digest(base / take) == film["movie"]
    face = Path("Expressions") / actor
    initial = json.loads((base / face / "initial.json").read_bytes())
    final = json.loads((base / face / "performance.json").read_bytes())
    assert initial["needs_wide"] and not final["needs_wide"] and "watch" in final["order"]
    samples = []
    for run in range(3):
        with tempfile.TemporaryDirectory(dir=root) as tmp:
            scratch = Path(tmp)
            for folder in (face, eyes, Path("assets") / actor, Path("Binds")):
                shutil.copytree(base / folder, scratch / folder)
            for name in (face / "performance.json", face / "performance.npy", face / "wide.json",
                         eyes / "ref/portrait.png", eyes / "cues/watch.json", take, take.with_suffix(".json")):
                (scratch / name).unlink()
            def timed(script, *args):
                start = time.perf_counter()
                subprocess.run([sys.executable, "-B", str(code / script), actor, "--shared", *args],
                               cwd=scratch, check=True)
                return round(time.perf_counter() - start, 4)
            prep = timed("facecues.py", "--wide", "--list", "wide.list")
            assert digest(scratch / eyes / "cues/watch.json") == film["cue"]
            assert digest(scratch / eyes / "ref/portrait.png") == film["reference"]
            for name in (take, take.with_suffix(".json")):
                shutil.copyfile(base / name, scratch / name)
            solve = timed("readface.py")
            assert json.loads((scratch / face / "performance.json").read_bytes()) == final
            assert digest(scratch / face / "performance.npy") == digest(base / face / "performance.npy")
            samples.append(dict(cue=prep, read=solve, total=round(prep + solve, 4)))
    result = dict(actor=actor, movie=film["movie"], performance=digest(base / face / "performance.npy"),
                  samples=samples, median=statistics.median(s["total"] for s in samples))
    (base / "retry_cpu.json").write_text(json.dumps(result, indent=2) + "\n")
    print(result, flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("actor")
    p.add_argument("trial")
    args = p.parse_args()
    main(args.actor, args.trial)
