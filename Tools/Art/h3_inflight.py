"""Private Sabin trial from a matched camera plan through a playable skin.

Keep a real H3 station and a live tracker on the same GPU. Preserve the
unreviewed films and fits separately from the final selected performance.
No rental connections, queue writes, deployment or default recipe changes.
"""
import argparse
import fcntl
import json
import os
from pathlib import Path
import shutil
import re
import filmwire
import time

import film_pool
import footage
from filmwire import require
import h3_finish
import h3session
from overlap import ReadAhead
import process
import produce
import stream_solve


def cue_for(plan, name):
    actor = ("eyes_" if name in plan["portraits"] else "") + plan["actor"]
    return Path("runs") / actor / "cues" / (name+".json")


def validate(plan):
    require(plan["model"] == footage.digest(h3session.STAGE)
            and plan["reader"] == produce.read(Path("tracking.json"))["model"]
            and plan["steps"] == 2 and not plan["shots"], "Mismatched or used plan")
    require(set(plan["planned"]) == set(plan["body"] + plan["portraits"]), "Partial cue plan")
    for name, shot in plan["planned"].items():
        path = cue_for(plan, name)
        ref = path.parent.parent/"ref"/footage.take_name(path)["ref"]
        require(footage.digest(path) == shot["cue"] and footage.digest(ref) == shot["reference"]
                and not (path.parent.parent/"films"/(name+".mp4")).exists(), "Changed plan "+name)


def receipts(session):
    return session.receipts + ([session.pool.report] if session.pool else [])


def snapshot(source, data, pool, seconds, clocks):
    """Freeze initial cameras and poses before the review can switch them."""
    attempts = receipts(pool)
    require(all(not a["errors"] and not a["reused"] and a["stations"] == 1
                and a["recipe"]["steps"] == data["steps"] for a in attempts),
            "Interrupted camera session")
    takes = [x for a in attempts for x in a["shots"]]
    for name, inputs in data["planned"].items():
        cue = cue_for(data, name)
        row, = [x for x in takes if x["path"] == str(cue)]
        film = cue.parent.parent/"films"/(name+".mp4")
        require(footage.delivered(cue) and footage.digest(film) == row["sha256"]
                and footage.digest(cue) == inputs.get("freshCue", inputs["cue"]) and row["seconds"] > 0, "Invalid take "+name)
        if name in data["body"]:
            stream_solve.verify(cue, data["reader"], row["sha256"])
        data["shots"][name] = dict(**inputs, seconds=row["seconds"], movie=row["sha256"],
                                   peakGiB=round(row["peak_mib"]/1024, 3), delivered=row["at"])
    data.update(elapsed=round(seconds, 3), total=round(clocks["solved"], 3),
                solving=round(clocks["solved"]-clocks["captured"], 3),
                overlapped=True, streamMarks=clocks.copy())
    require(not (source/"result.json").exists(), "Already delivered")
    for actor in {cue_for(data, name).parts[1] for name in data["planned"]}:
        root = Path("runs")/actor
        for leaf in (["films", "clips", "cut"] if actor == data["actor"] else ["films"]):
            where = source/root/leaf
            require(not where.exists() or not any(where.iterdir()), "Existing run "+str(where))
            shutil.copytree(root/leaf, where, dirs_exist_ok=True)
    for name, shot in data["shots"].items():
        cue = cue_for(data, name)
        if "freshCue" in shot:
            # The reference study keeps the selected take's label. Restore
            # only this non-camera metadata on the archived copy for byte
            # matching. The live capture retains its own pool receipt.
            receipt = source/cue.parent.parent/"films"/cue.name
            require(produce.read(receipt) == filmwire.receipt(footage.take_name(cue))
                    and footage.digest(source/cue)==shot["cue"], "Unverified archive")
            original = produce.read(source/cue)
            require(original == dict(footage.take_name(cue),capture_label=original["capture_label"]),
                    "Archive camera changed")
            receipt.write_text(json.dumps(filmwire.receipt(original), indent=2)+"\n")
        require(shot["movie"] == footage.digest(source/cue.parent.parent/"films"/(name+".mp4")),
                "Snapshot copy failed")
    meta = json.dumps(data, indent=2, allow_nan=False)+"\n"
    for file in ("exposures.json", "result.json"):
        with (source/file).open("x") as out:
            out.write(meta)


def run(key, trial, dry):
    source = Path.cwd()/key
    home, data, job, _, _ = h3_finish.prepare(key, trial, streaming=True)
    validate(data)
    # A replay of a previous selection retains the selected seed and
    # prompt. Its original decision does not belong to this *new* pool.
    for name, inputs in data["planned"].items():
        cue = cue_for(data,name)
        row = footage.take_name(cue)
        if "capture_label" in row:
            require(re.fullmatch(re.escape(name)+r"_v[0-9]+",row.pop("capture_label")),
                    "Unknown archive label")
            cue.write_text(json.dumps(row, indent=2)+"\n")
            inputs["freshCue"]=footage.digest(cue)
    actions = [cue_for(data, name) for name in data["body"]]
    faces = [cue_for(data, name) for name in data["portraits"]]
    require(not os.getenv("NIGHT_CAMERA_STATIONS"), "Sabin test requires a local camera")
    if dry:
        print("Dry run", key, len(actions), "actions", len(faces), "portraits")
        return
    require(not (source/"result.json").exists(), "Input already used")
    clocks, stages = {}, {}
    with (home/"jobs/production.lock").open("a") as lease:
        fcntl.flock(lease, fcntl.LOCK_EX | fcntl.LOCK_NB)
        start = time.monotonic()
        def mark(label):
            clocks[label] = round(time.monotonic()-start, 4)
            print(label, clocks[label], flush=True)
        free = process.free_vram()
        require(free >= 84*1024, "Insufficient memory for simultaneous film and tracking")
        print("Free GPU memory", free, "MiB", flush=True)
        pool = job.camera_pool = film_pool.private_study(key, lease)
        with job.camera_stage(), ReadAhead(produce.ENV) as reader:
            job.acquire(actions, faces, reader)
            mark("captured")
            overlap = reader.finish()
            if not overlap:
                job.gpu(18000)
                produce.run(produce.PY, "-u", produce.HERE/"stream_solve.py",
                            "session.list", "--report", "solve.json", log="solve.log")
            require(all(process.done(cue) for cue in actions), "Unsolved body motion")
            mark("solved")
            # 'at' includes the transfer and camera startup. Track work may overlap.
            cameras = [x for p in receipts(pool) for x in p["shots"]
                       if Path(x["path"]).stem in data["planned"]]
            require(len(cameras) == len(data["planned"]), "Unexpected camera count")
            offset = pool.admitted - start
            last = offset + max(x["at"] for x in cameras)
            solved = produce.read(Path("solve.json"))
            require(solved["reader"] == data["reader"] and solved["takes"] == len(actions),
                    "A different tracker supplied the poses")
            done_at = solved["started_monotonic"] - start
            timeline = {x["take"]: round(done_at+x["complete"], 4) for x in solved["rows"]}
            if overlap:
                require(set(timeline) == set(data["body"]) and not solved["reused"],
                        "Inconsistent read-ahead receipts")
            snapshot(source, data, pool, last, clocks)
            mark("archived")
            job.review_paired()
            produce.run(produce.PY, "-u", produce.HERE/"stuntfit.py", key)
            mark("reviewed")
        mark("closed")
        job.align_face(faces)
        mark("aligned")
        job.finish()
        mark("delivered")
        stages.update(filming=last, afterLast=clocks["solved"]-last,
                      archive=clocks["archived"]-clocks["solved"],
                      review=clocks["reviewed"]-clocks["archived"],
                      release=clocks["closed"]-clocks["reviewed"],
                      expressions=clocks["aligned"]-clocks["closed"],
                      polishExport=clocks["delivered"]-clocks["aligned"])
    result = h3_finish.summarize(job, data, stages, None, True, True)
    sessions = result["passes"]
    require(all(not p["errors"] and not p["reused"] for p in sessions), "Partial delivery")
    result["stream"] = dict(overlap=overlap, freeMiB=free, timeline=clocks,
                            original=len(cameras), cameraOffset=offset, readerOffset=done_at,
                            poseReady=timeline, beforeLast=sum(v < last for v in timeline.values()),
                            captured=len(actions)+len(faces),
                            starts=sum(len(p["startup"]) for p in sessions),
                            seconds=clocks["delivered"])
    Path("post.json").write_text(json.dumps(result, indent=2, allow_nan=False)+"\n")
    print("Verified", trial, result["stream"], flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("key")
    parser.add_argument("trial")
    parser.add_argument("--dry", action="store_true")
    a = parser.parse_args()
    run(a.key, a.trial, a.dry)
