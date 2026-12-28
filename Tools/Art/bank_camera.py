"""Compare gameplay cameras over identical UE downhill runs.

Each build runs -NightTravel=all -NightSled -NightFrameAudit -NightSlopeAudit
with all three plans and the indicated -NightHz and -NightSlidePitch values.
The player never steers the camera during these runs. Separate in-engine
controls check manual override, sprint with a gun and rate limiting.
"""

import argparse
import csv
import json
import re
import shutil
from collections import Counter
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SAVED = ROOT / "Saved"
DEST = ROOT / "Proof" / "Validation" / "Island"
SAMPLES = ((30, -6), (30, -21), (60, -6))
FIELDS = [
    "frame",
    "seconds",
    "x",
    "y",
    "z",
    "station",
    "cross",
    "speed",
    "fall",
    "tea",
    "snow",
    "koi",
    "maple",
    "dunes",
    "wind",
    "salt",
    "moon",
    "trail",
    "panel",
    "hp",
    "swings",
    "slide",
    "grade",
    "motor",
    "integrity",
]


def read(path):
    with path.open() as f:
        header = next(csv.reader(f))
        data = np.loadtxt(f, delimiter=",", ndmin=2)
    assert (
        data.shape[1] == len(set(header)) == len(header) and np.isfinite(data).all()
    ), path
    return dict(zip(header, data.T, strict=True))


def plan(folder, tag, key, hz, pitch, *, expected_routes=120):
    settings = (SAVED / f"{tag}.log").read_text()
    command = next(
        line for line in settings.splitlines() if "-NightTravelPlan=" in line
    )
    for token in (
        "-NightSled",
        "-NightTravel=all",
        "-NightFrameAudit",
        "-NightSlopeAudit",
        f"-NightTravelPlan={key}",
        f"-NightHz={hz}",
        f"-NightSlidePitch={pitch}",
    ):
        assert token in command.replace('"', " ").split(), (tag, token)
    with (folder / "Views" / f"{key}.csv").open() as f:
        rows = list(csv.reader(f))
    names = {row[0] for row in rows}
    shots = folder / "Shots" / tag
    assert (
        names
        == {f.stem for f in shots.glob("*.csv")}
        == {f.stem for f in (shots / "Sight").glob("*.csv")}
    )
    assert len(rows) == len(names) == expected_routes
    for name, *_, skin in rows:
        assert re.search(rf"Night crossing {name} [^\n]*\bactor {skin}\b", settings), (
            tag,
            name,
            skin,
        )
    return shots, rows


def measure(shots, name, hz):
    p = read(shots / (name + ".csv"))
    q = read(shots / "Sight" / (name + ".csv"))
    f = p["frame"]
    assert np.array_equal(q["frame"], f) and np.array_equal(f, np.arange(len(f)))
    assert np.allclose(f / hz, p["seconds"], rtol=0, atol=0.00001)
    assert np.array_equal(p["hidden"], q["guard"])
    for sample, total in (("inside", "total"), ("head", "heads"), ("trunk", "trunks")):
        assert np.all((0 <= q[sample]) & (q[sample] <= q[total]) & (q[total] > 0))
    assert np.all(q["total"] == 1024)
    on = p["slide"] >= 0
    ids = np.flatnonzero(on)
    assert len(ids) and np.all(np.diff(ids) == 1)
    fraction = q["inside"] / q["total"]
    lost = (q["head"] + q["trunk"]) == 0
    off = fraction < 0.8
    offset = np.stack([p["eye_" + k] - p[k] for k in "xyz"], axis=1)
    step = np.linalg.norm(np.diff(offset[on], axis=0), axis=1)
    counts = Counter(
        slideFrames=len(ids),
        sampledVertices=int(q["total"][on].sum()),
        hidden=int(q["guard"][on].sum()),
        missingHeadAndTrunk=int(lost[on].sum()),
        nearPlane=int((q["near"][on] > 0).sum()),
        below80=int(off[on].sum()),
        approachFrames=int(ids[0]),
        approachBelow80=int(off[: ids[0]].sum()),
        afterFrames=len(f) - int(ids[-1]) - 1,
        afterHidden=int(q["guard"][ids[-1] + 1 :].sum()),
        afterBelow80=int(off[ids[-1] + 1 :].sum()),
        afterMissingHeadAndTrunk=int(lost[ids[-1] + 1 :].sum()),
    )
    worst = int(ids[np.argmin(fraction[on])])
    detail = {
        "minimumInFrame": round(float(fraction[worst]), 6),
        "worstFrame": worst,
        "largestRelativeStepCm": round(float(step.max()), 2),
    }
    return p, counts, detail


def test_controls(tag):
    log = (SAVED / f"{tag}.log").read_text()
    assert "Night check completed OK" in log and "-NightSweepHz" in log
    tests = {}
    for key, pattern in (
        (
            "manualSlide",
            r"Night bank controls \d+ steep floors, (\d+) adjusted views, (\d+) checks, (\d+) failures",
        ),
        (
            "sprint",
            r"Night downhill approach (\d+) adjusted, (\d+) checks, (\d+) failures",
        ),
    ):
        m = re.search(pattern, log)
        assert m and int(m[1]) and int(m[2]) and int(m[3]) == 0
        tests[key] = {"adjusted": int(m[1]), "checks": int(m[2]), "errors": 0}
    return tests


def course(tags, cast):
    # All actors cross the same bank in these runs. Check each trajectory
    # separately so a change in pitch cannot hide a movement regression.
    from bank_pose import framing

    passes = []
    for u, v, pitch in ((tags[0], tags[2], -21), (tags[1], tags[3], -6)):
        a, b = framing(u), framing(v)
        assert set(a["cast"]) == cast == set(b["cast"])
        assert a["initialPitch"] == pitch == b["initialPitch"]
        assert a["frames"] == b["frames"]
        for actor in cast:
            source, target = (
                read(SAVED / "Shots" / tag / f"{actor}.csv") for tag in (u, v)
            )
            for key in FIELDS:
                assert np.array_equal(source[key], target[key]), (actor, key)
        for rule in ("hideGuard", "inside35cm", "noHeadOrTrunk", "below80Percent"):
            assert not b[rule], (v, rule, b[rule])
        passes.append({"before": a, "after": b})
    return passes


def compare(args):
    old_root = SAVED / "QA" / args.snapshot / "Saved"
    cases = []
    cast = set()
    results = []
    total = {k: Counter() for k in ("before", "after")}
    for index, (hz, angle) in enumerate(SAMPLES):
        key = "horizon" + str(index)
        baseline = args.before[index]
        current = args.after[index]
        old, rows = plan(old_root, baseline, key, hz, angle)
        new, paths = plan(SAVED, current, key, hz, angle)
        assert rows == paths
        stats = {k: Counter() for k in total}
        for name, *_, skin in rows:
            cast.add(skin)
            case = {"route": name, "hz": hz, "pitch": angle, "skin": skin}
            a, counts_a, detail_a = measure(old, name, hz)
            b, counts_b, detail_b = measure(new, name, hz)
            for field in FIELDS:
                assert np.array_equal(a[field], b[field]), (key, name, field)
            for version, counts, details in (
                ("before", counts_a, detail_a),
                ("after", counts_b, detail_b),
            ):
                stats[version].update(counts)
                total[version].update(counts)
                case.update(
                    {version + "_" + k: v for k, v in {**counts, **details}.items()}
                )
            cases.append(case)
        results.append(
            {
                "plan": key,
                "hz": hz,
                "pitch": angle,
                "routes": len(rows),
                "baseline": baseline,
                "current": current,
                **stats,
            }
        )
    assert len(cast) == 39
    summary = {
        "builds": ["0.3.13", "0.3.14"],
        "matchedRuns": len(cases),
        "uniqueSkins": len(cast),
        "conditions": "One crouch tap from a sprint with melee equipped. No steering or manual look. Same terrain, movement and loadout per pair.",
        "measurement": "UE projects 1,024 posed mesh samples per frame at 83 degrees horizontal by 16:9. The gameplay lens widens during a sprint or slide. This checks framing, not occlusion by scenery. Hidden counts use the game aim guard. Below 80 means fewer than 80 percent of these samples projected inside the frame.",
        "intervals": "Slide counts include the first and last slide frames. Approach and after cover all other frames in the recordings, including stops and subsequent moves.",
        "trajectory": "Frame, time, feet, station, lateral displacement, speed, airborne flag, environment, panel, HP, swings, slide phase, slope and vehicle telemetry matched exactly at recorded precision.",
        "controls": test_controls(args.controls),
        **total,
        "passes": results,
    }
    if args.course:
        summary["sameBankAllSkins"] = course(args.course, cast)
    for label, counts in total.items():
        print(label, dict(counts))
    if args.publish:
        for rule in (
            "hidden",
            "nearPlane",
            "missingHeadAndTrunk",
            "below80",
            "afterHidden",
            "afterMissingHeadAndTrunk",
        ):
            assert total["after"][rule] == 0, (rule, total["after"][rule])
        DEST.mkdir(exist_ok=True, parents=True)
        with (DEST / "BankCamera.csv").open("w") as output:
            out = csv.DictWriter(output, fieldnames=cases[0])
            out.writeheader()
            out.writerows(cases)
        (DEST / "BankCamera.json").write_text(json.dumps(summary, indent=2) + "\n")
        for result in results:
            f = result["plan"] + ".csv"
            shutil.copyfile(SAVED / "Views" / f, DEST / f)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--before", nargs=3, default=["orbitpass01", "orbitpass02", "orbitpass03"]
    )
    ap.add_argument("--snapshot", default="Bank313")
    ap.add_argument("--after", nargs=3, required=True)
    ap.add_argument("--controls", required=True)
    ap.add_argument(
        "--course",
        nargs=4,
        help="Previous bank runs at -21° and -6°, then the matching current runs",
    )
    ap.add_argument("--publish", action="store_true")
    compare(ap.parse_args())
