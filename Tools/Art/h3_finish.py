"""Run a full, private post-production pass from a completed H3 step study.

Execute inside the study directory on Sabin with a private copy of Tools/Forge.
Retakes require explicit options and use the same GPU lease. The runner never
queues work or promotes trial bundles. Matched exposures stay immutable.
"""
import argparse
import fcntl
import json
import os
from pathlib import Path
import re
import shutil
import time

import filmwire
import footage
import process
import produce
import stream_solve
from filmwire import require


class Review(produce.Production):
    def update(self, stage, text, fraction=0., **extra):
        print(stage, text, flush=True)
        self.summary.update(stage=stage, **extra)

    def corrections(self, jobs, attempt):
        if self.camera_pool is not None:
            return super().corrections(jobs, attempt)
        require(not jobs.read_text().strip(), "A retake is required. See " + str(jobs))
        return False

    def gpu(self, required):
        if self.camera and self.camera.live() and process.free_vram() < required + 4096:
            self.camera.release()
        require(process.free_vram() >= required + 4096, "GPU busy")


def prepare(key, trial, *, streaming=False, review_class=Review):
    """Copy a single checked subject to a private workspace for its performance."""
    os.umask(0o077)
    home = Path.home() / "demoBuild/prompts-night"
    here = Path.cwd()
    require(re.fullmatch("stepstudy[0-9]{2,4}", here.name)
            and here.parent == home / "studies", "Must be in a private study")
    require(produce.HERE.is_relative_to(here), "Use the study copy of Forge")
    require(re.fullmatch("p[0-9a-f]{32}", key)
            and re.fullmatch("review[0-9]{2,4}", trial), "Invalid label")
    original = home / "jobs" / key
    source = here / key
    require(source.resolve() == source, "Check source path")
    data = produce.read(source / ("plan.json" if streaming else "result.json"))
    release = produce.read(original / "state.json")
    require(release["stage"] == "ready" and release["result"] == data["source"]
            and data["actor"] == key and filmwire.steps() == data["steps"],
            "Different subject or camera settings")
    source_face = original / "Expressions" / key
    eyes = produce.read(source_face / "socket.json")["enabled"]
    portraits = {"blink", "glance"} if eyes else set()
    full_face = (source_face / "acting.json").is_file()
    if full_face:
        require(eyes, "Acting enabled without an eye performance")
        portraits.update(("breath", "cheer"))
    require(set(data["body"]) == set(produce.direct.ACTIONS) | {"swing"} | set(produce.stunts.TAKES)
            and set(data["portraits"]) == portraits,
            "A complete performance is required")
    require(shutil.disk_usage(here).free > 24 * 2**30, "Low free space")
    require(bool(data["shots"]) != streaming, "Expected a fresh plan or completed footage")
    dest = here / trial
    dest.mkdir()
    os.chdir(dest)
    for name in ("Binds", "Readers", "assets", "runs"):
        shutil.copytree(source / name, name)
    for name in ("tracking.json", "session.list", "spec.json"):
        shutil.copyfile(source / name, name)
    for name in ("Art", "Concepts"):
        shutil.copytree(original / name, name)
    for name in ("binding.json", "choices.json", "fitting.pnf"):
        shutil.copyfile(original / name, name)
    face = Path("Expressions") / key
    face.mkdir(parents=True)
    files = ["boxes.json", "portrait.json", "portrait.png", "socket.json"]
    if eyes:
        files.extend(("crop.json", "sockets.npz"))
    if full_face:
        files.extend(("acting.json", "controls.json", "marks.json"))
        shutil.copyfile(Path("runs") / ("eyes_" + key) / "ref/acting.png", face / "acting.png")
    for name in files:
        shutil.copyfile(source_face / name, face / name)
    # Avoid stale measurements when processing a second run of the same study.
    (Path("runs") / key / "clips/swing/clearance.json").unlink(missing_ok=True)
    for name, shot in data["shots"].items():
        role = ("eyes_" if name in data["portraits"] else "") + key
        root = Path("runs") / role
        cue = root / "cues" / (name + ".json")
        require(footage.delivered(cue) and footage.digest(cue) == shot["cue"]
                and footage.digest(root / "ref" / footage.take_name(cue)["ref"]) == shot["reference"]
                and footage.digest(root / "films" / (name + ".mp4")) == shot["movie"],
                "Study input changed " + name)
        if role == key:
            stream_solve.verify(cue, data["reader"], shot["movie"])
    job = review_class({"id": key})
    job.spec = produce.read(job.bind / "rig.json")["spec"]
    job.kind = job.spec["rig"]
    job.name = release["title"]
    require(job.spec["name"] == job.name, "Wrong bind")
    return home, data, job, eyes, full_face


def summarize(job, data, stages, extra, retakes, paired):
    key = job.key
    require(job.summary["stage"] == "ready", "Incomplete performance")
    bundle = Path("Export") / (key + ".pns")
    require(job.summary["result"] == footage.digest(bundle), "Invalid bundle")
    report = dict(role=key, base=data["source"], steps=data['steps'],
                  bundle=job.summary["result"], bytes=bundle.stat().st_size,
                  stages={k:round(v, 3) for k,v in stages.items()})
    if extra:
        report["wide"] = extra
    if retakes:
        report["passes"] = job.camera_pool.receipts
        if paired:
            report["waves"] = [[Path(p).stem for p in f.read_text().splitlines() if p]
                               for f in sorted(Path(".").glob("paired-*.list"))]
        decisions = produce.read(job.runfolder / "selected.json")
        report["coverage"] = {d["action"]: dict(shot=d["take"], movie=d["film"],
                                suspect=d["suspect"], score=d["score"]) for d in decisions}
        report["hammer"] = produce.read(job.runfolder / "hammer.json")
        report["films"] = {c.stem: footage.digest(c) for c in (job.runfolder / "films").glob("*.mp4")}
    return report


def run(key, trial, allow_wide=False, retakes=False, paired=False):
    require(not paired or retakes, 'Pairing needs retakes')
    if allow_wide:
        import h3_study
    home, data, job, eyes, full_face = prepare(key, trial)
    face = Path("Expressions") / key
    py = produce.PY
    code = produce.HERE
    stages = {}
    extra = None
    with (home / "jobs/production.lock").open("a") as lease:
        fcntl.flock(lease, fcntl.LOCK_EX | fcntl.LOCK_NB)
        job.gpu(26500)
        t = time.monotonic()
        if eyes:
            produce.run(py, "-u", code/"readface.py", key, "--shared")
            if produce.read(face / "performance.json")["needs_wide"]:
                require(allow_wide, "Wider eye close-up required")
                require(data["model"] == footage.digest(h3_study.h3session.STAGE),
                        "Camera changed after study")
                shutil.copyfile(face / "performance.json", face / "initial.json")
                produce.run(py, code/"facecues.py", key, "--wide", "--shared", "--list", "wide.list")
                alternate = Path("runs") / ("eyes_" + key) / "cues/watch.json"
                require(alternate.is_file() and not footage.delivered(alternate),
                        "Expected an unfilmed wider cue")
                extra = h3_study.capture([alternate], data["steps"], lease, 600)
                require(footage.delivered(alternate), "Missing wide close-up")
                Path("wide.json").write_text(json.dumps(extra, indent=2) + "\n")
                produce.run(py, "-u", code/"readface.py", key, "--shared")
                review = produce.read(face / "performance.json")
                require(not review["needs_wide"] and "watch" in review["cameras"]
                        and review["samples"] > 0, "Eye performance incomplete")
                extra["accepted"] = review["cameras"]["watch"]["use"]
                extra["selected"] = review["order"]
        if full_face:
            produce.run(py, "-u", code/"facesolve.py", key, "--shared")
        stages["portraits"] = time.monotonic() - t
        t = time.monotonic()
        if retakes:
            from film_pool import private_study
            job.camera_pool = private_study(key, lease)
            # Production selects alternates using its existing confidence,
            # fit and strike criteria. Preserve every take in this copy.
            with job.camera_stage():
                if paired:
                    job.review_paired()
                else:
                    job.review()
                    job.check_tool()
        else:
            job.review()
            job.check_tool()
        produce.run(py, "-u", code/"stuntfit.py", key)
        stages["review"] = time.monotonic() - t
        t = time.monotonic()
        job.align_face(data["portraits"])
        stages["expressions"] = time.monotonic() - t
        t = time.monotonic()
        job.finish()
        stages["polishExport"] = time.monotonic() - t
    report = summarize(job, data, stages, extra, retakes, paired)
    Path("post.json").write_text(json.dumps(report, indent=2) + "\n")
    print("Verified", trial, report, flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("key")
    p.add_argument("trial")
    p.add_argument("--allow-wide", action="store_true")
    p.add_argument("--retakes", action="store_true", help="Use local production camera review and hammer reshoots")
    p.add_argument("--paired", action="store_true", help="Plan body and hammer retries together")
    options = p.parse_args()
    run(options.key, options.trial, options.allow_wide, options.retakes, options.paired)
