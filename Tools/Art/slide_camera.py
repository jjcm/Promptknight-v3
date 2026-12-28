"""Validate two full Unreal downhill runs with the same control inputs.

The 120 routes are each repeated at two look angles at 30 Hz and again at
60 Hz. Report the four-route cast sweep separately to avoid double counting
the most challenging landings. Compare like frame rates directly.
"""
import argparse
import csv
import json
import re

import numpy as np
from bank_camera import SAVED, DEST, SAMPLES, FIELDS, read
from runout import compare


def motion(path):
    p = read(path)
    eye = np.column_stack([p["eye_" + d] for d in "xyz"])
    feet = np.column_stack([p[d] for d in "xyz"])
    step = np.diff(eye, axis=0, prepend=eye[:1])
    def length(v):
        return np.linalg.norm(v, axis=1)
    offset = length(np.diff(eye - feet, axis=0, prepend=(eye - feet)[:1]))
    speed = length(step)
    velocity_change = length(np.diff(step, axis=0, prepend=step[:1]))
    turn = abs(np.diff(p["pitch"], prepend=p["pitch"][0]))
    slide = np.flatnonzero(p["slide"] >= 0)
    assert len(slide) > 1 and slide[0] >= 2
    after = slide[-1] + 1
    stats = dict(entryFrame=int(slide[0]), finalFrame=int(slide[-1]), frames=len(slide))
    for name, values in (("relativeCm", offset), ("worldCm", speed),
                         ("changeCm", velocity_change), ("pitchDegrees", turn)):
        frame = int(slide[np.argmax(values[slide])])
        stats[name] = round(float(values[frame]), 5)
        stats[name + "At"] = frame
    stats["impactCm"] = round(float(offset[after]), 5) if after < len(eye) else None
    stats["postCm"] = round(float(offset[after:].max()), 5) if after < len(eye) else None
    for n in (25, 40, 50, 70):
        stats[f"over{n}"] = int(np.count_nonzero(offset[slide] > n))
    return stats


def aggregate(group, key):
    result = dict(runs=len(group))
    for name in ("frames", "over25", "over40", "over50", "over70"):
        result[name] = sum(row[key][name] for row in group)
    for name in ("relativeCm", "worldCm", "changeCm", "pitchDegrees", "impactCm", "postCm"):
        observed = [row for row in group if row[key][name] is not None]
        row = max(observed, key=lambda row: row[key][name])
        result[name] = dict(value=row[key][name], route=row["route"], actor=row["actor"],
                            tag=row["tag"], frame=row[key].get(name + "At"))
        if name == "impactCm":
            result[name]["frame"] = row[key]["finalFrame"] + 1
        if name == "postCm":
            del result[name]["frame"]
    return result


def report(tag, publish):
    assert re.fullmatch(r"[0-9]{2,4}", tag)
    data = dict(start="0.3.15", finish="0.3.16", baseline="21", candidate=tag,
                identical=FIELDS, settings=dict(zip("abc", SAMPLES)),
                method=("Independent Unreal runs from identical starts. The first slide sample includes "
                        "its change from the last sprint sample. Distances are cm per frame. Relative motion "
                        "subtracts the feet position from the camera. World motion includes player travel. "
                        "Change measures the length of the difference between consecutive camera moves. "
                        "Impact means the first frame after a slide, including normal exits on flat ground. "
                        "Framing uses 1,024 posed surface points and a common 83-degree horizontal field of view. "
                        "It does not measure occlusion by terrain. A guard flag means the game hid the wearer. "
                        "The 39-skin ridge cohort repeats four routes and stays separate from the course."))
    flat = []
    for name in ("course", "ridge"):
        rows, summary = compare(name, tag, previous=data["baseline"])
        prefix = "allrim" if name == "ridge" else "bankland"
        records = []
        for row in rows:
            values = {k: row[k] for k in ("tag", "pitch", "hz", "route", "actor")}
            record = dict(cohort=name, **values)
            for code, side in ((data["baseline"], "before"), (tag, "after")):
                folder = SAVED / "Shots" / (prefix + code + row["tag"])
                m = motion(folder / (row["route"] + ".csv"))
                counts, frame = row[side]
                assert counts["slideFrames"] == m["frames"] and counts["slideStepsOver50Cm"] == m["over50"]
                m["inFrame"] = round(frame["slide"]["minimum"], 6)
                m["onFoot"] = round(frame["after"]["minimum"], 6) if "after" in frame else None
                m["hidden"] = counts["guardAll"]
                values[side] = m
                record.update({side + "_" + k: v for k, v in m.items()})
            records.append(values)
            flat.append(record)
        summary["byRate"] = {}
        for hz in (30, 60):
            group = [r for r in records if r["hz"] == hz]
            by_side = {side: aggregate(group, side) for side in ("before", "after")}
            assert by_side["before"]["frames"] == by_side["after"]["frames"]
            summary["byRate"][str(hz)] = by_side
            print(name, hz, [(v["frames"], v["over50"], v["relativeCm"]["value"],
                              v["worldCm"]["value"]) for v in by_side.values()], flush=True)
        data[name] = summary
    assert data["ridge"]["skins"] == 39 and len(flat) == 360 + 468
    assert data["course"]["before"]["slideFrames"] == 121898
    if not publish:
        return
    for name in ("course", "ridge"):
        base, current = (data[name][k] for k in ("before", "after"))
        assert current["guardAll"] == current["below80"] == current["afterMissingHeadAndTrunk"] == 0
        assert current["afterBelow80"] <= base["afterBelow80"]
        assert current["afterStepsOver50Cm"] <= base["afterStepsOver50Cm"]
        assert current["slideStepsOver50Cm"] <= base["slideStepsOver50Cm"]
    with (DEST / "SlideCamera316.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(flat[0]))
        writer.writeheader()
        writer.writerows(flat)
    (DEST / "SlideCamera316.json").write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("tag")
    cli.add_argument("--publish", action="store_true")
    args = cli.parse_args()
    report(args.tag, args.publish)
