"""Build the offline, synchronized Sabin film comparison from checked studies.

Run h3_study.py and h3_compare.py for each subject on Sabin. Copy the reports,
the released films to old/ and the re-filmed ones to new/ under Saved/QA/StepsNN.
Nothing in the studio, the cast or the user's locker is modified here.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import statistics
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROOF = ROOT / "Proof"
DEST = PROOF / "Validation/Timing/Steps"
SAVED = ROOT / "Saved/QA"
CAST = [
    ("hare", "Honey Hare", "Biped", "skid"),
    ("pearl", "Coral Pearl", "Octopus", "swing"),
    ("sun", "Sunspot", "Corgi", "run"),
    ("claw", "Clawbeam", "Crab", "sprint"),
    ("course", "Honey Hare", "Full session", "clamber"),
]


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def metadata(path):
    raw = subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0",
        "-show_entries", "stream=width,height,r_frame_rate,nb_frames,codec_name",
        "-of", "json", path
    ])
    video, = json.loads(raw)["streams"]
    check(video["r_frame_rate"] == "24/1" and int(video["nb_frames"]) == 124
          and video["codec_name"] == "h264", f"Incorrect timing or codec {path}")
    return video["width"], video["height"]


def proof_clip(job):
    files, expected, out = job
    for f, digest in zip(files, expected, strict=True):
        check(sha(f) == digest and metadata(f) == (1024, 576), f"Wrong source movie {f}")
    stamp = out.with_suffix(".sha256")
    signature = hashlib.sha256(("1/" + "/".join(expected)).encode()).hexdigest()
    if (out.is_file() and stamp.is_file() and
            stamp.read_text().strip() == signature + " " + sha(out)):
        return
    # One stream prevents independent player clocks drifting during scrubs,
    # loops and slow motion. Neither side is interpolated or retimed.
    with tempfile.TemporaryDirectory(dir=out.parent) as stage:
        tmp = Path(stage) / "both.mp4"
        subprocess.run([
            "ffmpeg", "-v", "error", "-xerror", "-threads", "2", "-i", files[0],
            "-threads", "2", "-i", files[1], "-filter_complex_threads", "2",
            "-filter_complex", "hstack=inputs=2,scale=1536:432:flags=lanczos",
            "-an", "-map_metadata", "-1", "-c:v", "libx264", "-threads", "4",
            "-preset", "fast", "-crf", "17", "-pix_fmt", "yuv420p",
            "-movflags", "+faststart", "-g", "12", tmp
        ], check=True)
        check(metadata(tmp) == (1536, 432), f"Invalid comparison {tmp}")
        tmp.replace(out)
        stamp.write_text(signature + " " + sha(out) + "\n")


def eye_retry(path, actor, post, shots):
    # The extra cue uses a different composition. Keep it out of the matched pairs.
    trial, = [p.parent for p in path.glob("review*/post.json")
              if json.loads(p.read_bytes()) == post]
    read = lambda name: json.loads((trial / (name + ".json")).read_bytes())
    before, after = read("initial"), read("performance")
    take = post["wide"]
    wide, = take["shots"].values()
    check(before["key"] == after["key"] == actor and before["needs_wide"]
          and not after["needs_wide"] and take["selected"] == after["order"],
          "Incomplete eye comparison")
    for name, item in before["cameras"].items():
        check(item["film"] == shots[name]["movie"] == after["cameras"][name]["film"],
              "Original portrait changed")
    retry = after["cameras"]["watch"]
    source = trial / "watch.mp4"
    check(retry["film"] == wide["movie"] == sha(source)
          and retry["use"] == take["accepted"] and metadata(source) == (1024, 576),
          "Unverified wide take")
    rejected = before["cameras"]["glance"]
    check(not rejected["use"] and rejected["consent"] < .66
          and 0 < wide["seconds"] <= take["elapsed"] <= post["stages"]["portraits"],
          "Unexpected retry timing or reason")
    cpu = read("retry_cpu")
    check(cpu["actor"] == actor and cpu["movie"] == wide["movie"] and len(cpu["samples"]) == 3,
          "Incorrect eye retry measurements")
    totals = []
    for row in cpu["samples"]:
        check(row["cue"] > 0 and row["read"] > 0
              and round(row["cue"] + row["read"], 4) == row["total"], "Invalid eye clock")
        totals.append(row["total"])
    check(statistics.median(totals) == cpu["median"], "Incorrect eye retry median")
    warm = read("warm")
    check(warm["actor"] == actor and warm["startup"]["worker"] == "local"
          and warm["steps"] == 2 and warm["initialRetry"] and warm["sameCurves"]
          and warm["selected"] == after["order"], "Different performance on retained camera")
    for i, name in enumerate(("blink", "glance", "watch")):
        row = warm["records"][name]
        seen = after["cameras"][name]
        check(row["sequence"] == i and row["matched"] and row["sha256"] == seen["film"]
              and row["fraction"] == seen["consent"] and row["accepted"] == seen["use"],
              "Different eye take on retained camera")
    times = warm["times"]
    check(all(x > 0 for x in times.values())
          and abs(sum(times[k] for k in ("preparation","camera","review")) - times["retry"]) < .001
          and abs(sum(times[k] for k in ("loadAndPair","initialFit","retry")) - times["complete"]) < .001,
          "Retained timing error")
    out = DEST / actor / "Watch.mp4"
    # The local PID has no bearing on speed after the worker has exited.
    warm["startup"].pop("pid", None)
    (out.parent / "Warm.json").write_text(json.dumps(warm, indent=2) + "\n")
    shutil.copyfile(trial / "retry_cpu.json", out.parent / "Retry.json")
    shutil.copyfile(source, out)
    return dict(original=rejected["consent"], retry=retry["consent"], used=retry["use"],
                file=out.relative_to(DEST).as_posix(), sha256=wide["movie"],
                render=wide["seconds"], elapsed=take["elapsed"], selected=after["order"], cpu=cpu["median"], retained=times["retry"])


def body_retries(folder, result, post, study, jobs):
    """Keep raw pairs intact. Any replacement must have been verified and exported."""
    trial, = [p.parent for p in folder.glob("review*/post.json")
              if json.loads(p.read_bytes()) == post]
    if study["id"] == "shell":
        # The independent schedule replay must reproduce all selected films
        # and the shipped bytes before its timing can appear in the estimator.
        replay = folder / "review03"
        staged = json.loads((replay / "post.json").read_bytes())
        check(staged["waves"] and all(staged[k] == post[k] for k in
              ("role", "base", "steps", "coverage", "hammer", "films", "bundle", "bytes"))
              and sha(replay / "Export" / (result["actor"] + ".pns")) == post["bundle"],
              "Grouped review changed the selected performance")
        shutil.copyfile(replay / "post.json", DEST / result["actor"] / "Paired.json")
    else:
        requested = [name for wave in post["waves"] for name in wave]
        filmed = [Path(s["path"]).stem for p in post["passes"] for s in p["shots"]]
        if "stream" in post:
            # Streaming keeps the camera hot. One pass contains every
            # primary, followed by the failed takes requested in review.
            primary = result["shots"]
            reported = [s for p in post["passes"] for s in p["shots"]
                        if Path(s["path"]).stem in primary]
            check(sorted(filmed) == sorted([*primary, *requested]) and
                  all(s["sha256"] == primary[Path(s["path"]).stem]["movie"] for s in reported) and
                  post["stream"]["captured"] == len(primary) and post["stream"]["starts"] == 1,
                  "Streaming primary set or camera clock changed")
            filmed = [name for name in filmed if name not in primary]
        check(requested and sorted(requested) == sorted(filmed), "Mismatch in review requests")
    clips = trial / "variants"
    actor = result["actor"]
    summary = json.loads((trial / "Export" / (actor + ".json")).read_bytes())
    check(sha(trial / "Export" / (actor + ".pns")) == post["bundle"] == summary["sha256"],
          "Unverified actor")
    original = {x["action"]: x for x in json.loads((trial / "coverage.json").read_bytes())}
    camera = {x["action"]: x for x in json.loads((trial / "selected.json").read_bytes())}
    check(len(original) == 36 and original.keys() == camera.keys() == post["coverage"].keys(),
          "Incomplete main camera records")
    for action, entry in camera.items():
        check(original[action]["film"] == result["shots"][action]["movie"]
              and post["coverage"][action]["movie"] == entry["film"]
              and not entry["suspect"], "Unresolved camera check " + action)
    for clip in summary["tracks"].values():
        check(clip["digest"] == camera[clip["take"].split("_v")[0]]["film"], "Wrong game clip")
    hammer = post["hammer"]["selected"]
    check(hammer["film"] == summary["mallet"]["film"] and len(hammer["strikes"]) == post["hammer"]["count"]
          and post["hammer"]["count"] > 0, "No validated hammer strike")
    edits = {}
    count, seconds, selected = 0, 0., 0.
    for session in post["passes"]:
        check(not session["errors"] and not session["reused"] and session["recipe"]["steps"] == 2,
              "Camera pass was interrupted")
        for shot in session["shots"]:
            file = Path(shot["path"])
            take = file.stem
            if "stream" in post and take in result["shots"]:
                continue
            basic, version = take.split("_v")
            check(file == Path("runs") / actor / "cues" / (take + ".json") and version.isdigit()
                  and (basic == "swing" or basic in original and original[basic]["suspect"]),
                  "Unexpected alternate view")
            src = clips / (take + ".mp4")
            digest = shot["sha256"]
            check(sha(src) == digest == post["films"][take] and metadata(src) == (1024, 576),
                  "Wrong retake film")
            seconds += shot["seconds"]
            count += 1
            row = edits.setdefault(basic, {"attempts": []})
            row["attempts"].append(dict(name=take, seconds=shot["seconds"], movie=digest))
            pick = hammer["film"] if basic == "swing" else camera[basic]["film"]
            if digest == pick:
                out = DEST / (study["id"] + "-retry-" + basic + ".mp4")
                jobs.append(([folder / "new" / (basic + ".mp4"), src],
                             (result["shots"][basic]["movie"], digest), out))
                row.update(selected=take, seconds=shot["seconds"], file=out.name)
                if basic == "swing":
                    row.update(strikes=post["hammer"]["count"])
                else:
                    row.update(first=original[basic]["score"], final=camera[basic]["score"])
                selected += 1
    check(count > 0 and selected == len(edits) and all("file" in x for x in edits.values()),
          "Incomplete retakes for " + study["title"])
    if study["id"] == "shell":
        check(count == 6 and set(edits) == {"walk", "run", "left", "right", "swing"},
              "Incomplete Shellseek retries")
    if study["id"] == "jade":
        check(count == 1 and set(edits) == {"fall"}, "Incomplete Jadeflow retake")
    return dict(count=count, render=round(seconds, 3), clips=edits,
                startups=[s["ready_s"] for p in post["passes"] for s in p["startup"]],
                review=post["stages"]["review"])


def validate(path, label, jobs):
    exposures, result, matched, measures = [
        json.loads((path / (leaf + ".json")).read_bytes())
        for leaf in ("exposures", "result", "matched", "measure")
    ]
    check(all(exposures[k] == result[k] for k in exposures), "Result has different inputs")
    check(result["steps"] == 2 and set(result["body"]) == measures.keys(),
          "Missing or unexpected motion")
    check(len(result["body"]) + len(result["portraits"]) == len(result["shots"])
          and (set(result["body"]) | set(result["portraits"])) ==
          result["shots"].keys() == matched.keys(), "Camera list changed")
    key, title, rig, default = label
    rows = []
    for name, new in result["shots"].items():
        old = matched[name]
        check(0 < new["seconds"] < 100 and 0 < old["seconds"] < 100 and old["steps"] == 4,
              f"Invalid reference take {name}")
        check(name.isidentifier() and name.isascii() and name.islower(), "Invalid take name")
        ref = measures.get(name)
        if ref is not None:
            for edition, record in zip(("baseline", "candidate"), (old, new), strict=True):
                side = ref[edition]
                if "error" not in side:
                    check(side["movie"] == record["movie"] and side["frames"] == 124,
                          f"Fit film mismatch for {name}")
        out = DEST / (key + "-" + name + ".mp4")
        jobs.append(([path / typ / (name + ".mp4") for typ in ("old", "new")],
                     (old["movie"], new["movie"]), out))
        rows.append(dict(name=name, original=old, trial=new, fits=ref, file=out.name))
    return dict(id=key, title=title, rig=rig, default=default, source=result["source"],
                role=result["actor"], reader=result["reader"], model=result["model"],
                filming=result["elapsed"], fitSeconds=result.get("solving"),
                recoveredFromFits=result.get("resumed_from_verified_fits", False), rows=rows)


def summarize(group):
    rows = [row for study in group for row in study["rows"]]
    old = [t["original"]["seconds"] for t in rows]
    new = [t["trial"]["seconds"] for t in rows]
    bodies = [t["fits"] for t in rows if t["fits"]]
    summaries = {}
    for key, times in (("baseline", old), ("candidate", new)):
        invalid = sum("error" in t[key] for t in bodies)
        valid = [t[key] for t in bodies if "error" not in t[key]]
        errors = [max(t["residualPx"]) for t in valid]
        summaries[key] = dict(
            shots=len(times), seconds=round(sum(times), 2),
            minSeconds=min(times), maxSeconds=max(times),
            medianSeconds=round(statistics.median(times), 3), frames=sum(t["frames"] for t in valid),
            bodies=len(bodies), errors=invalid, flagged=sum(bool(t.get("camera", {}).get("suspect"))
                                                            for t in valid),
            hammerStrikes=sum(t["hammer"]["strikes"] for t in valid
                              if t.get("hammer", {}).get("passes")),
            lowConfidence=sum(t["lowConfidenceFrames"] for t in valid),
            medianResidualPx=round(statistics.median(errors), 4), maxResidualPx=max(errors))
    summaries["saving"] = round(100 * (1 - sum(new) / sum(old)), 2)
    return summaries


def build(full=False, movies=True, html=True):
    DEST.mkdir(parents=True, exist_ok=True)
    jobs = []
    studies = [validate(SAVED / f"Steps{n:02d}", label, jobs)
               for n, label in enumerate(CAST[:5 if full else 4], start=1)]
    check(len(set(x["role"] for x in studies[:4])) == 4, "Expected four different actors")
    check(len(set(x["model"] for x in studies)) == 1, "The film stage changed")
    pilot = summarize(studies[:4])
    check(pilot["baseline"]["shots"] == 35 and pilot["baseline"]["bodies"] == 32, "Pilot set")
    course = None
    if full:
        check(all(studies[-1][k] == studies[0][k] for k in ("role", "reader", "source")),
              "Different full-session bind")
        course = summarize(studies[-1:])
        check(course["baseline"]["shots"] == 44 and course["baseline"]["bodies"] == 40,
              "Incomplete session")
        studies[-1]["summary"] = course
        studies[-1]["runtime"] = "Runtime.mp4"
        for index, number, label in [
            (2, 7, ("sunspot", "Sunspot", "Corgi", "sprint")),
            (1, 8, ("coral", "Coral Pearl", "Octopus", "steer")),
            (None, 9, ("shell", "Shellseek", "Crab", "swing")),
            (None, 10, ("jade", "Jadeflow", "Serpent", "fall")),
            (None, 13, ("spike", "Spike Cap", "Hover", "skid")),
        ]:
            path = SAVED / f"Steps{number:02d}"
            if index is None:
                # Some later sessions have no earlier entry in the pilot.
                if not (path / "result.json").is_file():
                    continue
                actor = json.loads((path / "result.json").read_bytes())["actor"]
                roles = {9: "p6372ff9c20094c7387e84fc1199c09e5",
                         10: "pcf6b753f78846e8bca861d1ca8691e40",
                         13: "pee55d0e59a78ef3a1c05214bcac2cbf3"}
                check(actor == roles[number], "Unexpected source for " + label[1])
            else:
                actor = studies[index]["role"]
            movie = DEST / actor / "Runtime.mp4"
            if not movie.exists():
                continue
            current = validate(path, label, jobs)
            check(current["model"] == studies[0]["model"], "Different film stage")
            if index is not None:
                expected = studies[index]
                check(all(current[k] == expected[k] for k in ("role", "reader", "source")),
                      "Session and pilot use different inputs")
            proof = json.loads(movie.with_suffix(".json").read_bytes())
            result = json.loads((path / "result.json").read_bytes())
            check(proof["film"] == sha(movie) and proof["frames"] == 1420 and proof["fps"] == 60,
                  "Unverified Unreal comparison")
            group = summarize([current])
            check(group["baseline"]["bodies"] == 40 and group["baseline"]["shots"] == {7: 44, 8: 42, 9: 40, 10: 42, 13: 42}[number],
                  "Incomplete additional session")
            current.update(summary=group, runtime=movie.relative_to(DEST).as_posix())
            post = json.loads((movie.parent / "Post.json").read_bytes())
            check(post["role"] == actor and post["base"] == current["source"] and post["steps"] == 2,
                  "Wrong runtime actor")
            if "passes" in post:
                current["retakes"] = body_retries(path, result, post, current, jobs)
            if "stream" in post:
                current["overlap"] = post["stream"]
            if "wide" in post:
                current["wide"] = eye_retry(path, actor, post, result["shots"])
            if "resumedFrom" in result:
                resumed = sum("origin" in row for row in result["shots"].values())
                check(resumed > 0, "No recovered shots")
                current.update(recoveredTakes=resumed, filming=None,
                               finalAttemptSeconds=result["elapsed"])
            studies.append(current)
    print(json.dumps(dict(pilot=pilot, course=course), indent=2), flush=True)
    if movies:
        with ThreadPoolExecutor(max_workers=3) as pool:
            list(pool.map(proof_clip, jobs))
    else:
        for job in jobs:
            files, expected, out = job
            check(out.is_file() and metadata(out) == (1536, 432), f"Missing pair {out}")
            check(tuple(map(sha, files)) == expected, "Moved source")
    data = dict(
        methodology="Same actor, rig, per-actor reader, reference image, prompt and seed for each pair. "
                    "One Sabin RTX PRO 6000 Blackwell. Timings cover rendering after loading. "
                    "Each pair runs at 24 fps in a single file. Pose quality uses the larger of the two "
                    "median camera reprojection errors in the 1024 by 576 originals. No pose scores "
                    "are assigned to portraits. Full sessions are reported separately from the pilot. Repeated prompts overlap.",
        pilot=pilot, course=course, studies=studies)
    dest = DEST / "Study.json"
    dest.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")
    if html:
        shell = Path(__file__).with_name("steps.html").read_text()
        safe = json.dumps(data, separators=(",", ":"), allow_nan=False).replace("<", "\\u003c")
        check(shell.count("__STUDY__") == 1, "Missing study field")
        (PROOF / "Steps.html").write_text(shell.replace("__STUDY__", safe))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--full", action="store_true")
    parser.add_argument("--no-movies", action="store_true")
    parser.add_argument("--no-html", action="store_true")
    args = parser.parse_args()
    build(args.full, not args.no_movies, not args.no_html)
