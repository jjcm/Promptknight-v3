"""Controlled Sabin camera test on archived studio characters, outside live production.

Run with the frozen Forge modules on PYTHONPATH and an empty private study
directory. Each new pass has its own references, cue receipts, fits and log.
No job, worker deployment, live camera protocol or player bundles are changed.
"""

import argparse
import fcntl
import json
import os
import re
import shutil
import subprocess
import time
from pathlib import Path

import camera_pilot
import courier
import footage
import h3session
import process
import stream_solve
from filmwire import require

HOME = Path.home()
STUDIES = courier.WORK.parent / "studies"
DEFAULT_BODY = ("idle", "sprint", "skid", "steer", "clamber", "smg", "pistol", "swing")


def receipt(cue, expected, root=Path()):
    spec = footage.take_name(cue)
    run = cue.parent.parent
    movie = root / run / "films" / (cue.stem + ".mp4")
    delivered = courier.read(movie.with_suffix(".json"))
    require(
        all(delivered.get(k) == v for k, v in spec.items())
        and delivered.get("steps") == expected,
        "Camera recipe mismatch",
    )
    require(movie.stat().st_size > 8192, "Empty output")
    return footage.digest(movie)


def copy_subject(key, label, body, portraits, travel=False, hammer=None):
    require(
        re.fullmatch("p[0-9a-f]{32}", key)
        and re.fullmatch("stepstudy[0-9]{2,4}", label),
        "Invalid study identifier",
    )
    require(
        0 < len(body) <= 40
        and len(portraits) <= 4
        and len(set(body + portraits)) == len(body + portraits),
        "Invalid shot count",
    )
    require(
        all(re.fullmatch("[a-z0-9_]+", token) for token in body + portraits),
        "Invalid shot",
    )
    old = courier.WORK / key
    folder = STUDIES / label / key
    require(shutil.disk_usage(STUDIES).free > 24 * 2**30, "Low free space")
    folder.mkdir(parents=True, exist_ok=False)
    os.chdir(folder)
    supplemental = {"steer", "clamber", "skid"} if travel else set()
    archives = {k:STUDIES / "decks01" for k in supplemental}
    if hammer:
        require(hammer in ("check-swing02","check-swing03") and "swing" in body, "Invalid mallet source")
        archives["swing"] = courier.WORK.parent / hammer
    shots, faces = camera_pilot.prepare(key, [n for n in body if n not in archives], portraits)
    if hammer:
        run = Path("runs") / key
        cue = run / "cues/swing.json"
        base = archives["swing"]
        require(not (old/cue).exists(), "Actor already has a mallet take")
        fit = courier.read(base/run/"clips/swing/fit.json")
        require(fit["reader"] == courier.read(Path("tracking.json"))["model"]
                and fit["film"] == footage.digest(base/run/"films/swing.mp4"),
                "Mallet film or reader changed")
        shutil.copyfile(base/cue, cue)
        for ext in ("png","npz"):
            ref = run / "ref" / ("mallet." + ext)
            require(not ref.exists(), "Unexpected mallet reference")
            shutil.copyfile(base/ref, ref)
        shots.append(cue)
    if supplemental:
        require(supplemental <= set(body), "Incomplete travel set")
        deck = STUDIES / "decks01"
        for name in body:
            if name in supplemental:
                cue = Path("runs") / key / "cues" / (name + ".json")
                require(not cue.exists() and not (old / cue).exists(), "Unexpected travel cue")
                shutil.copyfile(deck / cue, cue)
                shots.append(cue)
    if archives:
        Path("session.list").write_text("".join(str(c) + "\n" for c in shots))
    for cue in shots + faces:
        original = archives.get(cue.stem,old)
        receipt(cue, 4, original)
        ref = cue.parent.parent / "ref" / footage.take_name(cue)["ref"]
        require(footage.digest(ref) == footage.digest(original / ref), "Reference changed")
    return old, shots, faces


def logged_takes(log):
    rows = {}
    for line in log.read_text().splitlines():
        m = re.search(
            r"Finished (runs/[^ ]+\.mp4) .* in ([\d.]+) s\. Peak ([\d.]+) GiB", line
        )
        if m:
            name = Path(m[1]).stem
            require(name not in rows, "Ambiguous timing " + name)
            rows[name] = {"seconds": float(m[2]), "peakGiB": float(m[3])}
    return rows


def recover(key, prior, cues, steps):
    """Only salvage complete, decoded and independently timed exposures."""
    require(re.fullmatch("stepstudy[0-9]{2,4}", prior), "Bad previous label")
    source = STUDIES / prior / key
    require(source.resolve() == source and source != Path.cwd(), "Bad source")
    log = source / "camera.log"
    require(h3session.STAGE.stat().st_mtime <= log.stat().st_mtime, "Film script changed")
    times = logged_takes(log)
    output = {}
    for cue in cues:
        if cue.stem not in times:
            continue
        root = cue.parent.parent
        ref = root / "ref" / footage.take_name(cue)["ref"]
        require((source / cue).read_bytes() == cue.read_bytes()
                and footage.digest(source / ref) == footage.digest(ref),
                "Changed cue or plate " + cue.stem)
        digest = receipt(cue, steps, source)
        movie = root / "films" / (cue.stem + ".mp4")
        stream = subprocess.check_output(
            ["ffprobe", "-v", "error", "-select_streams", "v:0",
             "-show_entries", "stream=width,height,nb_read_frames", "-count_frames",
             "-of", "json", str(source / movie)], text=True)
        media = json.loads(stream)["streams"][0]
        spec = footage.take_name(cue)
        require((int(media["nb_read_frames"]), media["width"], media["height"]) ==
                (spec["frames"], spec["width"], spec["height"]), "Bad video " + cue.stem)
        movie.parent.mkdir(exist_ok=True)
        for dest in [movie, movie.with_suffix(".json")]:
            require(not dest.exists(), "Duplicate exposure")
            shutil.copyfile(source / dest, dest)
        require(receipt(cue, steps) == digest, "Copy changed")
        output[cue.stem] = dict(times[cue.stem], movie=digest, cue=footage.digest(cue),
                                reference=footage.digest(ref), origin=prior)
    require(bool(output), "No valid exposures")
    print("Reusing", len(output), "verified takes from", prior, flush=True)
    return output


def capture(cues, steps, lease, timeout):
    env = dict(
        process.ENV,
        H3_STEPS=str(steps),
        PI_H3_ROOT=str(HOME / "models/pi-h3"),
        OMP_NUM_THREADS="6",
    )
    env.pop("PYTHONPATH", None)
    free = process.free_vram()
    require(free >= 71000, "Insufficient free memory for H3")
    start = time.monotonic()
    print(
        "Starting H3",
        steps,
        "steps.",
        len(cues),
        "takes.",
        free,
        "MiB free.",
        flush=True,
    )
    with Path("camera.log").open("x") as out:
        subprocess.run(
            [str(h3session.LENS), "-B", "-u", str(h3session.STAGE), *map(str, cues)],
            stdout=out,
            stderr=subprocess.STDOUT,
            env=env,
            timeout=timeout,
            check=True,
            pass_fds=(lease.fileno(),),
        )
    elapsed = time.monotonic() - start
    records = logged_takes(Path("camera.log"))
    require(len(records) == len(cues), "Missing timings")
    for cue in cues:
        info = records[cue.stem]
        info.update(
            movie=receipt(cue, steps),
            reference=footage.digest(
                cue.parent.parent / "ref" / footage.take_name(cue)["ref"]
            ),
            cue=footage.digest(cue),
        )
    return {"elapsed": round(elapsed, 3), "shots": records}


def verify_and_cut(key, shots, results):
    edits = []
    for cue in shots:
        require(
            receipt(cue, results["steps"]) == results["shots"][cue.stem]["movie"],
            "Changed take",
        )
        fit_path = cue.parent.parent / "clips" / cue.stem / "fit.json"
        fit = courier.read(fit_path)
        require(
            fit["film"] == results["shots"][cue.stem]["movie"]
            and fit["reader"] == results["reader"],
            "Unexpected fit",
        )
        # Only general body actions belong in the locomotion/weapon editor.
        # Slide, climb and driving have their own processor, as does melee.
        if stream_solve.targets(cue)[1]:
            edits.append(cue.stem)
    if edits:
        process.call("cut", key, "--dest", "cut", "--actions", *edits)
    for cue in shots:
        require(process.done(cue), "Missing edited motion")
        stream_solve.verify(cue, results["reader"], results["shots"][cue.stem]["movie"])


def finish_offline(args):
    require(
        re.fullmatch("p[0-9a-f]{32}", args.key)
        and re.fullmatch("stepstudy[0-9]{2,4}", args.label),
        "Invalid study",
    )
    os.chdir(STUDIES / args.label / args.key)
    results = courier.read(Path("exposures.json"))
    require(
        results["actor"] == args.key
        and args.steps == results["steps"]
        and results["body"] == args.body
        and results["portraits"] == args.portraits,
        "Study mismatch",
    )
    require(not Path("result.json").exists(), "Already completed")
    shots = [Path("runs") / args.key / "cues" / (name + ".json") for name in args.body]
    verify_and_cut(args.key, shots, results)
    results["resumed_from_verified_fits"] = True
    Path("result.json").write_text(json.dumps(results, indent=2) + "\n")
    print("Verified camera and recovered offline edits", args.label)


def study(args):
    os.umask(0o077)
    old, shots, faces = copy_subject(args.key, args.label, args.body, args.portraits, args.archived_travel, args.archived_swing)
    lease_path = courier.WORK / "production.lock"
    with lease_path.open("a") as lease:
        fcntl.flock(lease, fcntl.LOCK_EX | fcntl.LOCK_NB)
        start = time.monotonic()
        cues = shots + faces
        saved = recover(args.key, args.recover, cues, args.steps) if args.recover else {}
        remaining = [p for p in cues if p.stem not in saved]
        results = (capture(remaining, args.steps, lease, args.timeout) if remaining
                   else {"shots": {}, "elapsed": 0.})
        results["shots"].update(saved)
        require(set(results["shots"]) == {p.stem for p in cues}, "Missing shots")
        if saved:
            results.update(resumedFrom=args.recover, reusedSeconds=sum(r["seconds"] for r in saved.values()),
                           elapsedScope="current attempt only")
        if args.archived_swing:
            results["swingArchive"] = args.archived_swing
        if args.archived_travel:
            results["travelArchive"] = "decks01"
        results.update(
            steps=args.steps,
            actor=args.key,
            model=footage.digest(h3session.STAGE),
            reader=courier.read(Path("tracking.json"))["model"],
            source=courier.read(old / "state.json")["result"],
            body=args.body,
            portraits=args.portraits,
        )
        Path("exposures.json").write_text(json.dumps(results, indent=2) + "\n")
        print("Filming finished in", results["elapsed"], "seconds", flush=True)
        t = time.monotonic()
        # This is the existing offline read and fit path. Live streaming
        # requires four-step films and cannot consume this study's receipts.
        require(process.free_vram() >= 10000, "Insufficient memory for joint reader")
        process.call("track", args.key, "--overlay", "--actions", *args.body)
        process.call("fit", args.key, "--steps", "470", "--actions", *args.body)
        verify_and_cut(args.key, shots, results)
        results.update(
            solving=round(time.monotonic() - t, 3),
            total=round(time.monotonic() - start, 3),
        )
    Path("result.json").write_text(json.dumps(results, indent=2) + "\n")
    print("Study complete", args.label, results["total"], "seconds")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("key")
    parser.add_argument("label")
    parser.add_argument("--steps", type=int, choices=(2, 4), required=True)
    parser.add_argument("--body", nargs="+", default=list(DEFAULT_BODY))
    parser.add_argument("--portraits", nargs="*", default=["blink"])
    parser.add_argument("--timeout", type=int, default=2100)
    parser.add_argument("--archived-swing", choices=("check-swing02","check-swing03"),
                        help="Include the later four-step mallet film for pre-melee characters")
    parser.add_argument("--archived-travel", action="store_true",
                        help="Use the three original travel takes for pre-travel characters")
    parser.add_argument("--recover", help="Reuse complete exposures from an interrupted private study")
    parser.add_argument(
        "--finish",
        action="store_true",
        help="Recheck and edit an interrupted study with complete fits",
    )
    options = parser.parse_args()
    if options.finish:
        finish_offline(options)
    else:
        study(options)
