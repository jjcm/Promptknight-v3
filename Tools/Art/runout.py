"""Paired Unreal downhill surveys from the same input and collision courses."""

import argparse
import csv
import json
from collections import Counter
import numpy as np
from bank_camera import DEST, FIELDS, SAMPLES, SAVED, measure, plan, read

OLD = SAVED / "QA" / "Conifer02" / "Saved"


def section(shots, route, hz):
    p, counts, detail = measure(shots, route, hz)
    view = read(shots / "Sight" / (route + ".csv"))
    slide = np.flatnonzero(p["slide"] >= 0)
    first, last = int(slide[0]), int(slide[-1])
    fraction = view["inside"] / view["total"]
    offset = np.column_stack([p["eye_" + d] - p[d] for d in "xyz"])
    sweep = np.r_[0, np.linalg.norm(np.diff(offset, axis=0), axis=1)]
    counts.update(runs=1, totalFrames=len(fraction), guardAll=int(p["hidden"].sum()))
    metrics = {}
    for key, part in [("approach", slice(0, first)), ("slide", slice(first, last + 1)),
                      ("after", slice(last + 1, None))]:
        indices = np.arange(len(fraction))[part]
        if not len(indices):
            continue
        minimum = int(indices[np.argmin(fraction[part])])
        maximum = int(indices[np.argmax(sweep[part])])
        counts.update({
            key + "RunsBelow80": int(fraction[minimum] < .8),
            key + "FramesBelow55": int((fraction[part] < .55).sum()),
            key + "HeadAbsent": int((view["head"][part] == 0).sum()),
            key + "StepsOver50Cm": int((sweep[part] > 50.).sum()),
        })
        metrics[key] = dict(minimum=float(fraction[minimum]), frame=minimum,
                            peakCm=float(sweep[maximum]), peakFrame=maximum)
    return p, counts, metrics


def pair(old, new, route, hz):
    a, b = [section(shots, route, hz) for shots in (old, new)]
    for field in FIELDS:
        assert np.array_equal(a[0][field], b[0][field]), (old, new, route, field)
    return a[1:], b[1:]


def aggregate(rows, choice):
    counts = sum((r[choice][0] for r in rows), Counter())
    # Counter addition removes zero values. Keep explicit zeroes in the receipt.
    out = {key: counts[key] for key in sorted(set().union(*(r[choice][0] for r in rows)))}
    for part in ("approach", "slide", "after"):
        values = [(row["tag"], row["route"], row["actor"], row[choice][1][part])
                  for row in rows if part in row[choice][1]]
        lo = min(values, key=lambda x:x[3]["minimum"])
        hi = max(values, key=lambda x:x[3]["peakCm"])
        out[part + "WorstFraming"] = dict(set=lo[0], route=lo[1], actor=lo[2],
                                         frame=lo[3]["frame"], fraction=lo[3]["minimum"])
        out[part + "LargestStep"] = dict(set=hi[0], route=hi[1], actor=hi[2],
                                        frame=hi[3]["peakFrame"], cm=round(hi[3]["peakCm"], 3))
    return out


def compare(name, after, subset="abc", *, previous=None):
    rows = []
    edge = name == "ridge"
    for letter in subset:
        i = "abc".index(letter)
        hz, pitch = SAMPLES[i]
        course = "rimgrade01" if edge else "horizon" + str(i)
        number = 156 if edge else 120
        oldtag = ["rigrim00", "rimbeforeb", "rimbeforec"][i] if edge else "bankland07" + letter
        tag = ("allrim" if edge else "bankland") + after + letter
        if previous is not None:
            oldtag = ("allrim" if edge else "bankland") + previous + letter
        old, first = plan(OLD if edge and previous is None else SAVED, oldtag, course, hz, pitch, expected_routes=number)
        new, second = plan(SAVED, tag, course, hz, pitch, expected_routes=number)
        assert first == second
        if edge:
            assert set(Counter(row[-1] for row in first).values()) == {4}
        for route, *_, actor in first:
            a, b = pair(old, new, route, hz)
            rows.append(dict(tag=letter, hz=hz, pitch=pitch, route=route, actor=actor,
                             before=a, after=b))
    report = dict(skins=len({r["actor"] for r in rows}),
                  before=aggregate(rows, "before"), after=aggregate(rows, "after"))
    for choice in ("before", "after"):
        item = report[choice]
        print(name, choice, item["runs"], item["slideFrames"], "skid", item["below80"],
              "tail", item["afterBelow80"], "guard", item["guardAll"], "worst",
              round(item["afterWorstFraming"]["fraction"], 3), "step", item["afterLargestStep"]["cm"])
    return rows, report


def publish(tag):
    data = dict(start="0.3.14", finish="0.3.15", identical=FIELDS, settings=dict(zip("abc", SAMPLES)),
                method=("1,024 posed surface samples per frame. Framing uses a fixed 83-degree horizontal field of view for both builds. The gameplay lens widens in a sprint or slide. "
                        "It does not test visibility behind scenery. Guard counts measure the local "
                        "wearer hide test. Step measures change in camera offset from the wearer, "
                        "including the first frame of each phase. The ridge cohort repeats four "
                        "hard routes from the wider course with each skin and is reported separately."))
    table = []
    for key in ("course", "ridge"):
        rows, report = compare(key, tag)
        data[key] = report
        assert report["after"]["hidden"] == report["after"]["afterHidden"] == 0
        assert report["after"]["below80"] == report["after"]["afterMissingHeadAndTrunk"] == 0
        assert report["after"]["afterBelow80"] < report["before"]["afterBelow80"]
        for r in rows:
            x = {k:v for k,v in r.items() if k not in ("before", "after")}
            x["set"] = key
            for choice in ("before", "after"):
                counts, metrics = r[choice]
                for k, v in counts.items():
                    x[choice + "_" + k] = v
                for phase, vals in metrics.items():
                    for k, v in vals.items():
                        x[choice + "_" + phase + "_" + k] = round(v, 7)
            table.append(x)
    assert data["ridge"]["skins"] == 39
    assert data["course"]["before"]["afterBelow80"] == 2894
    with (DEST / "Runout315.csv").open("w") as f:
        w = csv.DictWriter(f, fieldnames=list(dict.fromkeys(k for row in table for k in row)))
        w.writeheader()
        w.writerows(table)
    (DEST / "Runout315.json").write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("tag")
    parser.add_argument("--publish", action="store_true")
    options = parser.parse_args()
    if options.publish:
        publish(options.tag)
    else:
        for series in ("course", "ridge"):
            compare(series, options.tag)
