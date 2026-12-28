"""Audit a private H3 step study against the source actor. Runs on Sabin."""

import argparse
import json
import os
import re
from pathlib import Path

import camera_check
import courier
import dailies
import footage
import hammer_clear
import hammer_review
import numpy as np
import pose
import stuntfit
from filmwire import require


def numbers(track):
    require(np.isfinite(track).all(), "Invalid data")
    return [round(float(x), 4) for x in np.percentile(track, [50, 95, 100])]


def measure(folder, key, action, review=None):
    root = folder / "runs" / key
    clip = root / "clips" / action
    cfg = courier.read(folder / "assets" / key / "creature.json")
    rig = courier.read(folder / cfg["bind"] / "rig.json")
    fit = courier.read(clip / "fit.json")
    require(
        fit["film"] == footage.digest(root / "films" / (action + ".mp4")), "Wrong movie"
    )
    require(
        fit["reader"] == courier.read(folder / "tracking.json")["model"], "Wrong reader"
    )
    view = dailies.overlay(cfg, rig, clip, fit)
    with np.load(clip / "det.npz", allow_pickle=False) as det:
        confidence = np.stack(
            [np.median(det[side + "_conf"], axis=1) for side in ("front", "side")]
        )
    with np.load(clip / "fit.npz", allow_pickle=False) as raw:
        joints = raw["positions"]
        joints = joints - joints[:, 0:1]
        velocity = np.diff(joints, axis=0)
        accel = np.diff(velocity, axis=0)
    report = {
        "movie": fit["film"],
        "frames": int(fit["frames"]),
        "residualPx": view["median_residual"],
        "lowConfidenceFrames": int((np.min(confidence, axis=0) < 0.16).sum()),
        "medianConfidence": [round(float(x), 4) for x in np.median(confidence, axis=1)],
        "timingDriftFrames": view["max_retime"],
        "jointStepsCm": numbers(np.linalg.norm(velocity, axis=-1)),
        "jointSecondDifferenceCm": numbers(np.linalg.norm(accel, axis=-1)),
    }
    if action in stuntfit.TAKES:
        if folder == Path.cwd():
            actor = pose.Actor(cfg["bind"])
            _, details = stuntfit.phase(actor, clip, action)
        else:
            source = courier.read((review or folder) / "Stunts" / (key + ".json"))["takes"][action]
            require(source["film"] == fit["film"], "Travel baseline changed")
            details = {
                k: source[k]
                for k in ("energy", "support", "window", "maxStep", "channels")
            }
        report["stunt"] = details
    elif action == "swing":
        info = (
            hammer_clear.measure(key, count=24000, save=True)
            if folder == Path.cwd()
            else courier.read((review / "runs" / key / "clips" / action if review else clip) / "clearance.json")
        )
        require(info["film"] == fit["film"], "Melee study changed")
        report["hammer"] = {
            "passes": bool(hammer_review.quality(info)),
            "strikes": len(info["strikes"]),
            "results": info["strikes"],
            "frontFrames": info["frontObservations"],
            "sideFrames": info["profileObservations"],
        }
    else:
        check = camera_check.evaluate(folder, key, action)
        report["camera"] = {
            k: check[k] for k in ("weighted", "low_confidence", "score", "suspect")
        }
    return report


def reference_times(base, state, *, recaptured=False):
    """Look up the actual original render, including any selected retake."""
    clock = {}
    pattern = re.compile(
        r"Finished (runs/[^ ]+\.mp4) [^\r\n]*? in ([\d.]+) s\. Peak ([\d.]+) GiB"
    )
    for log in sorted(base.glob("*.log")):
        for name, seconds, peak in pattern.findall(log.read_text()):
            clock.setdefault(name, []).append(
                dict(log=log.name, seconds=float(seconds), peakGiB=float(peak))
            )
    matched = {}
    for name, shot in state["shots"].items():
        role = state["actor"]
        if name in state["portraits"]:
            role = "eyes_" + role
        run = Path("runs") / role
        cue = run / "cues" / (name + ".json")
        require(footage.digest(base / cue) == footage.digest(cue) == shot["cue"],
                "Baseline cue changed")
        ref = run / "ref" / footage.take_name(cue)["ref"]
        require(footage.digest(base / ref) == footage.digest(ref) == shot["reference"],
                "Baseline reference changed")
        movie = run / "films" / (name + ".mp4")
        spec = courier.read(base / movie.with_suffix(".json"))
        require(spec == dict(footage.take_name(cue), steps=4), "Not a four-step match")
        # A new controlled run keeps the inherited cue, but the camera
        # writes and times the primary filename even for a previous pickup.
        take = name if recaptured else spec.get("capture_label", name)
        require(bool(re.fullmatch(r"[a-z0-9_]+", take)), "Unexpected take name")
        source = movie.with_name(take + ".mp4")
        digest = footage.digest(base / movie)
        require(footage.digest(base / source) == digest, "Retake mismatch")
        require(len(clock.get(str(source), ())) == 1, "Ambiguous clock for " + name)
        matched[name] = dict(clock[str(source)][0], label=take, steps=4, movie=digest)
    return matched


def restored_times(key, state, label):
    """Accept only a four-step control with matching cues and camera calibration."""
    require(bool(re.fullmatch("stepstudy[0-9]{2,4}",label)), "Invalid control label")
    home = courier.WORK.parent / "studies"
    base = home / label / key
    source = courier.read(base / "result.json")
    require(base.resolve() == base and source["steps"] == 4
            and source.get("swingArchive") in ("check-swing02", "check-swing03")
            and all(source[k] == state[k] for k in
                    ("actor", "source", "reader", "swingArchive", "travelArchive"))
            and set(source["body"]) == set(state["body"])
            and set(source["portraits"]) == set(state["portraits"])
            and set(source["shots"]) == set(state["shots"]), "Unmatched control")
    if source.get("restored"):
        clocks = courier.read(base / "matched.json")
    else:
        # A fresh control can time a missing log. Never assign today's
        # time to an old film or substitute an old movie into this run.
        require(source.get("model") == state["model"] and not source.get("resumedFrom")
                and source["total"] >= source["elapsed"] > 0, "Incomplete control run")
        clocks = reference_times(base, source, recaptured=True)
        for name, tick in clocks.items():
            require(tick["log"] == "camera.log" and tick["label"] == name
                    and all(tick[k] == source["shots"][name][k]
                            for k in ("seconds", "movie", "peakGiB")),
                    "Wrong fresh control clock for " + name)
    require(set(clocks) == set(source["shots"]), "Incomplete control clocks")
    for name,trial in state["shots"].items():
        original=source["shots"][name]
        role=("eyes_" if name in state["portraits"] else "")+key
        run=Path("runs")/role
        cue=run/"cues"/(name+".json")
        ref=run/"ref"/footage.take_name(cue)["ref"]
        movie=base/run/"films"/(name+".mp4")
        require(footage.digest(base/cue)==original["cue"]==trial["cue"]==footage.digest(cue)
                and footage.digest(base/ref)==original["reference"]==trial["reference"]==footage.digest(ref)
                and footage.digest(movie)==original["movie"]==clocks[name]["movie"]
                and courier.read(movie.with_suffix(".json"))==dict(footage.take_name(cue),steps=4)
                and clocks[name]["steps"]==4 and clocks[name]["seconds"]>0,
                "Mismatched source "+name)
    return base,clocks


def compare(key, label, control=None, control_review=None):
    require(
        re.fullmatch("p[0-9a-f]{32}", key)
        and re.fullmatch("stepstudy[0-9]{2,4}", label),
        "Invalid study",
    )
    base = courier.WORK / key
    os.chdir(courier.WORK.parent / "studies" / label / key)
    state = courier.read(Path("result.json"))
    require(
        state["actor"] == key
        and state["reader"] == courier.read(base / "tracking.json")["model"],
        "Reader mismatch",
    )
    archive = set()
    if control:
        base,timings=restored_times(key,state,control)
    if not control and state.get("travelArchive"):
        require(state["travelArchive"] == "decks01", "Unknown travel origin")
        archive = {"skid", "clamber", "steer"}
        require(archive <= set(state["body"]), "Incomplete travel baseline")
    if not control:
        timings = reference_times(base, dict(state, shots={
            k:v for k,v in state["shots"].items() if k not in archive
        }))
    if archive:
        home = courier.WORK.parent / "studies"
        travel = home / "refit72" / key
        require(courier.read(travel / "tracking.json")["model"] == state["reader"],
                "Travel reader mismatch")
        timings.update(reference_times(home / "decks01", dict(state, shots={
            k:state["shots"][k] for k in sorted(archive)
        })))
    Path("matched.json").write_text(json.dumps(timings, indent=2) + "\n")
    review = None
    if control_review:
        require(control and re.fullmatch(r"review\d{2}", control_review), "Invalid control review")
        review = base.parent / control_review
    takes = {}
    for action in state["body"]:
        print("Checking", action, flush=True)
        old = measure(travel if action in archive else base, key, action, review)
        require(old["movie"] == timings[action]["movie"], "Unmatched original")
        require(old["frames"] == 124, "Unexpected baseline length")
        try:
            new = measure(Path.cwd(), key, action)
            require(
                new["frames"] == 124
                and new["movie"] == state["shots"][action]["movie"],
                "Wrong trial",
            )
        except (ValueError, ArithmeticError, AssertionError) as error:
            new = {"error": str(error)}
        takes[action] = {"baseline": old, "candidate": new}
    target = Path("measure.json")
    target.write_text(json.dumps(takes, allow_nan=False, indent=2) + "\n")
    print("Measured", len(takes), "body takes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("key")
    parser.add_argument("label")
    parser.add_argument("--control-review", help="Use rig audits for verified, unaltered takes from this review")
    parser.add_argument("--control", help="Matched four-step control from h3_reference.py or h3_study.py")
    opts = parser.parse_args()
    compare(opts.key, opts.label, opts.control, opts.control_review)
