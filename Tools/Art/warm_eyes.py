"""Replay a verified private eye retry through one retained Sabin worker.

Run at the root of stepstudyNN with the review copy of Tools/Forge on
PYTHONPATH. Uses the normal single GPU lease. No upload or promotion path.
"""
import argparse
import fcntl
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

import film_pool
import filmwire
import footage
import process
from filmwire import require


def read(path):
    return json.loads(path.read_bytes())


def run(actor, trial, label, dry=False):
    os.umask(0o077)
    home = Path.home() / "demoBuild/prompts-night"
    here = Path.cwd()
    require(here.parent == home / "studies" and re.fullmatch("stepstudy[0-9]{2,4}", here.name),
            "Expected a private study")
    require(re.fullmatch("review[0-9]{2,4}", trial) and re.fullmatch("warm[0-9]{2,4}", label)
            and re.fullmatch("p[0-9a-f]{32}", actor), "Unexpected study labels")
    code = here / ("stage" + trial) / "Tools/Forge"
    require(Path(film_pool.__file__).resolve().parent == code, "Use the review code")
    original = here / trial
    data = read(here / actor / "result.json")
    old = read(original / "post.json")
    require(actor == old["role"] == data["actor"] and data["steps"] == old["steps"] == filmwire.steps()
            and old["wide"]["accepted"] and data["model"] == footage.digest(film_pool.STAGE),
            "Need a matching verified portrait retry")
    require(shutil.disk_usage(here).free > 24 * 2**30, "Insufficient disk headroom")
    dest = here / label
    dest.mkdir()
    os.chdir(dest)
    face = Path("Expressions") / actor
    root = Path("runs") / ("eyes_" + actor)
    for folder in (Path("assets") / actor, Path("Binds")):
        shutil.copytree(original / folder, folder)
    face.mkdir(parents=True)
    for name in ("boxes.json", "portrait.json", "portrait.png", "socket.json", "sockets.npz", "crop.json"):
        shutil.copyfile(original / face / name, face / name)
    for section in ("ref", "cues", "films"):
        (root / section).mkdir(parents=True)
    shutil.copyfile(original / root / "ref/eyes.png", root / "ref/eyes.png")
    cues = [root / "cues" / (name + ".json") for name in ("blink", "glance")]
    for cue in cues:
        shutil.copyfile(original / cue, cue)
    Path("eyes.list").write_text("".join(str(p) + "\n" for p in cues))
    shots = {**data["shots"], **old["wide"]["shots"]}

    def check_input(cue):
        row = shots[cue.stem]
        ref = root / "ref" / footage.take_name(cue)["ref"]
        require(footage.digest(cue) == row["cue"] and footage.digest(ref) == row["reference"],
                "Portrait input changed")
        require(not (root / "films" / (cue.stem + ".mp4")).exists(), "Film exists")

    for cue in cues:
        check_input(cue)

    def fit():
        subprocess.run([sys.executable, "-B", str(code / "readface.py"), actor, "--shared"], check=True)
        return read(face / "performance.json")

    if dry:
        recipe = filmwire.description(film_pool.STAGE)
        for cue in cues:
            film_pool.Take.load(cue, recipe)
        print("Inputs verified", actor, filmwire.steps())
        return
    with (home / "jobs/production.lock").open("a") as guard:
        fcntl.flock(guard, fcntl.LOCK_EX | fcntl.LOCK_NB)
        station = film_pool.private_study(actor, guard)
        clock = time.monotonic
        start = clock()
        try:
            require(station.prepare(process.free_vram, len(cues)), "Camera busy")
            print("First two views", flush=True)
            station.film("eyes.list")
            require(all(footage.delivered(p) for p in cues), "Missing first exposures")
            loaded = clock()
            initial = fit()
            require(read(original / face / "initial.json")["needs_wide"], "No archived retry")
            # The archived failure fixes the experiment's treatment even
            # when a fresh render would make the extra view optional.
            print("First review", initial["needs_wide"], flush=True)
            retry = clock()
            subprocess.run([sys.executable, "-B", str(code / "facecues.py"), actor, "--shared",
                            "--wide", "--list", "wide.list"], check=True)
            extra = root / "cues/watch.json"
            check_input(extra)
            require(station.prepare(process.free_vram, 1), "Retained camera unavailable")
            ready = clock()
            station.film("Expressions/wide.list")
            require(footage.delivered(extra), "Missing wide shot")
            returned = clock()
            final = fit()
            finish = clock()
            receipt = station.pool.report
            launch, = receipt["startup"]
            movies = receipt["shots"]
            require(station.round == 1 and not receipt["reused"] and len(movies) == 3
                    and [m["sequence"] for m in movies] == [0, 1, 2]
                    and {m["pid"] for m in movies} == {launch["pid"]}, "Camera restarted")
        finally:
            station.release(*sys.exc_info())
    require(not final["needs_wide"] and "watch" in final["cameras"], "Missing observation")
    records = {}
    for cue, film in zip([*cues, extra], movies, strict=True):
        name = cue.stem
        record = final["cameras"][name]
        require(str(cue) == film["path"] and record["film"] == film["sha256"] and
                record["reference"] == shots[name]["reference"], "Mismatched film")
        records[name] = dict(sha256=record["film"], matched=record["film"] == shots[name]["movie"],
                             accepted=record["use"], fraction=record["consent"],
                             seconds=film["seconds"], payload=film["bytes"], sequence=film["sequence"])
    times = dict(loadAndPair=loaded-start, initialFit=retry-loaded, preparation=ready-retry,
                 camera=returned-ready, review=finish-returned, retry=finish-retry, complete=finish-start)
    report = dict(actor=actor, steps=old["steps"], recipe=station.recipe, startup=launch,
                  times={k: round(v, 4) for k, v in times.items()}, records=records, selected=final["order"],
                  initialRetry=initial["needs_wide"], sameCurves=footage.digest(face / "performance.npy")
                  == footage.digest(original / face / "performance.npy"))
    Path("warm.json").write_text(json.dumps(report, indent=2) + "\n")
    print("Complete", report, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("actor")
    parser.add_argument("review")
    parser.add_argument("tag")
    parser.add_argument("--dry", action="store_true", help="Check inputs without using the camera")
    a = parser.parse_args()
    run(a.actor, a.review, a.tag, a.dry)
