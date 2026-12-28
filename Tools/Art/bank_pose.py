"""Audit steep slides in the actual Unreal pose evaluator and game camera.

Use -NightStunts -NightAllVertices -NightRequireTakes -NightSlideSlope on the
whole cast, first unmodified, then with -NightSlideAim and -NightSlideFollow.
Camera passes are the same -NightSled -NightFrameAudit itinerary on both builds.
No screen capture, estimate of the character bounds or bone-only measurement is
substituted for the deformed surface. Projection checks test framing, not occlusion.
"""

import argparse
import csv
import json
import math
import re
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median

ROOT = Path(__file__).resolve().parents[2]
SAVE = ROOT / "Saved"


def read(f):
    with f.open() as stream:
        return list(csv.DictReader(stream))


def summarize(tag):
    text = (SAVE / f"{tag}.log").read_text()
    assert "-NightAllVertices" in text and "-NightRequireTakes" in text
    assert "Night check completed OK" in text
    grade = float(re.search(r"-NightSlideSlope=([\d.]+)", text)[1])
    run = re.search(
        r"Night travel poses (\d+) frames across (\d+) performers, (\d+) surface samples, 0 invalid, 0 lack takes",
        text,
    )
    assert run
    rows = read(SAVE / f"{tag}.csv")
    assert len(rows) == int(run[1])
    by_skin = defaultdict(list)
    for r in rows:
        assert r["part"] == "slide" and int(r["inside"]) == 0
        by_skin[r["skin"]].append(r)
    assert len(by_skin) == int(run[2])
    mode = (
        "movingAim"
        if "-NightSlideAim" in text
        else "follow"
        if "-NightSlideFollow" in text
        else "level"
    )
    hz = {int(r["hz"]) for r in rows}
    assert len(hz) == 1

    def clearance(group):
        guns = [r for r in group if r["test"] != "5"]
        assert all(float(r["gunFace"]) >= 0 and float(r["prop"]) >= 2.48 for r in guns)
        floor = min(float(r["gap"]) for r in group)
        assert floor >= 0.94
        return {
            "body": floor,
            "firearm": min(float(r["prop"]) for r in guns),
            "gunToFace": min(float(r["gunFace"]) for r in guns),
        }

    details = {}
    for key, group in sorted(by_skin.items()):
        counts = Counter(int(r["test"]) for r in group)
        assert set(counts) == set(range(6)) and len(set(counts.values())) == 1
        for loadout in counts:
            track = [r for r in group if int(r["test"]) == loadout]
            assert all(int(r["frame"]) == i for i, r in enumerate(track))
            assert (
                float(track[0]["azimuth"]) == 0 and float(track[-1]["azimuth"]) == 360
            )
        details[key] = {
            "rig": group[0]["rig"],
            "poses": len(group),
            "minimumCm": clearance(group),
        }
    return {
        "tag": tag,
        "grade": grade,
        "degrees": round(math.degrees(math.atan(grade)), 2),
        "hz": hz.pop(),
        "mode": mode,
        "frames": len(rows),
        "surfaceSamples": int(run[3]),
        "gunFrames": sum(r["test"] != "5" for r in rows),
        "minimumCm": clearance(rows),
        "cast": details,
    }


def loaded(tag, skin):
    rows = [
        r
        for r in read(SAVE / f"{tag}.csv")
        if r["skin"] == skin
        and 0.55 < float(r["age"]) < 4.44
        and min(float(r["azimuth"]), 360.0 - float(r["azimuth"])) < 40.0
    ]
    assert rows
    report = {"tag": tag, "frames": len(rows)}
    if skin in {"kiko", "sol"}:
        gaps = [max(float(r["bootL"]), float(r["bootR"])) for r in rows]
        assert min(gaps) >= 0
        report.update(
            largerSoleGapMedianCm=round(median(gaps), 3), largerSoleGapMaxCm=max(gaps)
        )
    else:
        assert all(r["bind"] for r in rows)
        report["lowestSkinByJoint"] = dict(Counter(r["bind"] for r in rows))
        if skin == "sumi":
            report["fewestTrailingArmsWithin15cm"] = min(
                int(r["lowArms"]) for r in rows
            )
    return report


def framing(tag):
    source = SAVE / "Shots" / tag
    probes = {}
    for f in sorted((source / "Sight").glob("*.csv")):
        cam = read(f)
        path = read(source / f.name)
        assert len(cam) == len(path) and all(
            a["frame"] == b["frame"] for a, b in zip(cam, path)
        )
        slide = [a for a, b in zip(cam, path) if float(b["slide"]) >= 0]
        assert slide
        ratios = [int(a["inside"]) / int(a["total"]) for a in slide]
        probes[f.stem] = {
            "frames": len(slide),
            "hideGuard": sum(int(a["guard"]) for a in slide),
            "inside35cm": sum(int(a["near"]) > 0 for a in slide),
            "noHeadOrTrunk": sum(int(a["head"]) + int(a["trunk"]) == 0 for a in slide),
            "below80Percent": sum(v < 0.8 for v in ratios),
            "lowestFraction": round(min(ratios), 5),
        }
    assert probes
    log = (SAVE / f"{tag}.log").read_text()
    assert "-NightFrameAudit" in log and "-NightSled" in log
    pitch = re.search(r"NightSlidePitch=(-?[\d.]+)", log)
    return {
        "tag": tag,
        "initialPitch": float(pitch[1]) if pitch else -21.0,
        "minimumFraction": min(v["lowestFraction"] for v in probes.values()),
        **{
            k: sum(v[k] for v in probes.values())
            for k in next(iter(probes.values()))
            if k != "lowestFraction"
        },
        "cast": probes,
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--poses", nargs="+", required=True)
    p.add_argument(
        "--cameras", nargs=3, required=True, metavar=("PREVIOUS", "CURRENT", "LEVEL")
    )
    p.add_argument("--controls", required=True)
    p.add_argument("--boots", required=True)
    p.add_argument("--animals", required=True)
    p.add_argument("--publish", action="store_true")
    a = p.parse_args()
    runs = [summarize(tag) for tag in a.poses]
    assert len(runs) == 6 and len(runs[0]["cast"]) == 39
    cast = set(runs[0]["cast"])
    assert all(set(case["cast"]) == cast and case["hz"] == 30 for case in runs)
    assert {(r["grade"], r["mode"]) for r in runs} == {
        (g, m) for g in (1.54, 1.81) for m in ("level", "follow", "movingAim")
    }
    cameras = [framing(tag) for tag in a.cameras]
    previous, updated, level = cameras
    assert all(
        set(c["cast"]) == cast and c["frames"] == previous["frames"] for c in cameras
    )
    assert (
        updated["initialPitch"] == previous["initialPitch"] == -21.0
        and level["initialPitch"] == -6.0
    )
    assert updated["below80Percent"] == 0 and updated["minimumFraction"] > 0.9
    for c in (updated, level):
        assert c["noHeadOrTrunk"] == c["hideGuard"] == c["inside35cm"] == 0
    ref = next(r["tag"] for r in runs if r["grade"] == 1.54 and r["mode"] == "level")
    poses = {
        name: [loaded(old, name), loaded(ref, name)]
        for name, old in (
            ("kiko", a.boots),
            ("sol", a.boots),
            ("dash", a.animals),
            ("sumi", a.animals),
        )
    }
    for key in ("kiko", "sol"):
        assert poses[key][1]["largerSoleGapMaxCm"] < poses[key][0]["largerSoleGapMaxCm"]
    assert not poses["sumi"][1]["lowestSkinByJoint"].get("head", 0)
    assert poses["sumi"][1]["fewestTrailingArmsWithin15cm"] >= 5
    assert not any(k.startswith("tail") for k in poses["dash"][1]["lowestSkinByJoint"])
    text = (SAVE / f"{a.controls}.log").read_text()
    m = re.search(
        r"Night bank controls (\d+) steep floors, (\d+) adjusted views, (\d+) checks, 0 failures",
        text,
    )
    assert m and "Night check completed OK" in text and int(m[3]) == int(m[1]) * 9
    result = {
        "poses": sum(r["frames"] for r in runs),
        "surfaceSamples": sum(r["surfaceSamples"] for r in runs),
        "firearmPoses": sum(r["gunFrames"] for r in runs),
        "minimumCm": {
            key: min(r["minimumCm"][key] for r in runs)
            for key in ("body", "firearm", "gunToFace")
        },
        "method": "Each skin carries five firearms and a hammer through a full turn on two test planes. Level aim, a moving firing pose and a simulated downhill pitch track are measured separately. Body tests use all skinned vertices. Firearm tests compare weapon bounds to the ground and samples on the face.",
        "stanceWindow": "The loaded pose at 57 degrees, within 40 degrees of forward from 0.55 to 4.44 seconds. The lowest vertex uses its leading bone weight. Each sole uses its nearest boot or toe vertex.",
        "stance": poses,
        "controls": {
            "steepFloors": int(m[1]),
            "assisted": int(m[2]),
            "assertions": int(m[3]),
            "failures": 0,
        },
        "projection": "Frame samples on ice041 use a fixed 83 degree horizontal cone at 16 by 9, narrower than the normal sliding view. Only actual slide frames count. The hide guard and projected vertices are separate measurements. Projection does not measure occlusion.",
        "cameras": cameras,
        "runs": runs,
    }
    print(
        {k: result[k] for k in ("poses", "firearmPoses", "surfaceSamples", "minimumCm")}
    )
    print([c["below80Percent"] for c in cameras])
    if a.publish:
        dest = ROOT / "Proof/Validation/Island/BankPose.json"
        dest.write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    main()
