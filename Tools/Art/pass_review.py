"""Audit Snowcap Pass in Island Practice, then prepare the annotated replay.

Default inputs are captured with -NightExercise=practice -NightPassRun
and -NightSandbox. All positions and vehicle velocities in the raw files
use Unreal centimetres. Reported distances use metres.
"""

import csv
import json
import re
import shutil
from argparse import ArgumentParser
from itertools import product
from pathlib import Path

import numpy as np
from hills import PROOF, SAVE, encode
from workshop import cue_time, pcm

ASSETS = PROOF / "Hills/Snowcap"
REPORT = PROOF / "Validation/Island"
RATES = (24, 30, 45, 60, 90, 120)
STOPS = (
    "map",
    "board",
    "seat",
    "climb",
    "brake",
    "exit",
    "return",
    "crest",
    "run",
    "slide",
    "finish",
)


def table(path):
    d = np.genfromtxt(path, delimiter=",", names=True)
    assert len(d) > 50, path
    for k in d.dtype.names:
        assert np.isfinite(d[k]).all(), (path, k)
    return d


def audit_run(tag):
    log = (SAVE / (tag + ".log")).read_text(errors="replace")
    summary = re.search(
        r"Snowcap course passed. ([\d.]+) cm climb, ([\d.]+) cm descent, (\d+) frames",
        log,
    )
    assert summary and "Snowcap course failed" not in log, tag
    assert "Night practice visit 10 at" in log and "Night practice visit 11 at" in log
    hz = int(re.search(r"-NightHz=(\d+)", log)[1])
    skin = re.search(r"-NightSkin=(\w+)", log)[1]
    d = table(SAVE / "Shots" / tag / "pass.csv")
    n = len(d)
    assert n == int(summary[3]) and np.array_equal(d["frame"], np.arange(n))
    assert np.max(abs(d["frame"] / hz - d["t"])) < 0.001
    changes = np.flatnonzero(np.r_[True, np.diff(d["leg"]) != 0])
    assert np.array_equal(d["leg"][changes], np.arange(len(STOPS)))
    when = dict(zip(STOPS, map(int, changes)))

    def during(a, b):
        return slice(when[a], when[b])

    keys = d["keys"].astype(int)
    assert np.array_equal(d["map"], np.isin(d["leg"], [0, 6]))
    assert d["mark"][when["board"] :].all()
    assert np.array_equal(d["seated"], np.isin(d["leg"], [2, 3, 4]))
    assert (keys[during("climb", "brake")][1:] == 1).all()
    assert (keys[during("brake", "exit")] == 2).all()
    assert np.flatnonzero(keys & 4).tolist() == [when["slide"]]
    assert (keys[during("slide", "finish")] & 1).all()
    assert not np.any(keys[when["finish"] :])
    assert abs(d["speed"][when["exit"]]) < 1
    assert d["speed"][when["climb"] + hz : when["brake"]].min() > 280
    rise = float(summary[1]) / 100
    descent = float(summary[2]) / 100
    assert 42 < rise < 48 and 42 < descent < 48, (rise, descent)
    s = np.flatnonzero(d["slide"] >= 0)
    i, j = map(int, s[[0, -1]])
    assert when["slide"] <= i <= when["slide"] + hz * 0.15
    assert j + 1 == when["finish"] and len(s) == j - i + 1 and not d["flight"][s].any()
    assert len(s) / hz > 10 and d["pace"][s].min() > 155
    distance = np.hypot(d["x"][j] - d["x"][i], d["y"][j] - d["y"][i]) * 0.01
    assert distance > 100
    drive = d[during("climb", "exit")]
    climb = np.hypot(np.diff(drive["car_x"]), np.diff(drive["car_y"])).sum() * 0.01
    assert 137 < climb < 148
    heading = drive["heading"]
    assert np.max(np.abs(heading - 82.87498)) < 0.01
    lateral = (
        (drive["car_x"] + 128062.5) - (drive["car_y"] - 79500) * 0.125
    ) / np.hypot(1, 0.125)
    drift = float(np.abs(lateral).max())
    assert drift < 8.0
    facts = {
        "source": tag,
        "skin": skin,
        "fps": hz,
        "frames": n,
        "climb_m": rise,
        "max_lateral_cm": round(drift, 3),
        "drive_horizontal_m": round(float(climb), 2),
        "top_kmh": round(float(drive["speed"].max() * 0.036), 2),
        "slide_horizontal_m": round(float(distance), 2),
        "slide_s": round(len(s) / hz, 3),
        "descent_m": descent,
        "contact_frames": len(s),
        "slide_start": i,
        "slide_end": j,
        "keys": when,
    }
    return facts, d


def audit_roads(tag):
    path = SAVE / (tag + ".csv")
    d = table(path)
    assert "Buggy survey 144/144 island climbs, 0 failed" in (
        SAVE / (tag + ".log")
    ).read_text(errors="replace")
    combos = set(product(RATES, (-714, 0, 1120, 2260), (-1, 1)))
    actual = list(zip(d["hz"], d["launch"], np.sign(d["lift"])))
    assert set(actual) == combos and len(d) == 144
    for key in combos:
        where = [k for k, v in enumerate(actual) if v == key]
        assert len(where) == 3
        assert np.allclose(np.diff(np.sort(d["x"][where])), 160.0)
    assert np.all(d["safe"] == 1) and np.all(d["hp"] == 460)
    assert d["slow_ticks"].sum() == d["air_ticks"].sum() == 0
    assert d["travelled"].min() >= 14200 and d["min_speed"].min() > 180
    assert np.min(abs(d["lift"])) > 4300
    return {
        "drives": len(d),
        "directions": 2,
        "lanes": 3,
        "starts": 4,
        "hz": RATES,
        "shortest_horizontal_m": round(float(d["travelled"].min()) * 0.01, 2),
        "max_ascent_m": round(float(d["lift"].max()) * 0.01, 2),
        "max_speed_drop_kmh": round(float(d["peak_loss"].max()) * 0.036, 4),
        "slow_ticks": int(d["slow_ticks"].sum()),
        "airborne_ticks": int(d["air_ticks"].sum()),
    }


def audit_sleds(prefix):
    rows = []
    for hz in RATES:
        tag = prefix + str(hz)
        log = (SAVE / (tag + ".log")).read_text(errors="replace")
        assert f"-NightHz={hz} " in log and "-NightSled" in log
        for ver, aim in product(range(3), repeat=2):
            name = f"back{ver}{aim}"
            match = re.search(f"Night crossing {name} ran [^\\n]* actor (\\w+)", log)
            assert match, (tag, name)
            d = table(SAVE / "Shots" / tag / (name + ".csv"))
            s = np.flatnonzero(d["slide"] >= 0)
            i, j = map(int, s[[0, -1]])
            assert np.all(np.diff(s) == 1) and not d["fall"][s].any()
            assert 528 < d["station"][i] < 664 and len(s) > 10 * hz
            assert d["grade"][j] < 0.185 and j < len(d) - 2
            dx = (d["station"][j] - d["station"][i]) * 0.01
            assert dx > 100
            shot = table(SAVE / "Shots" / tag / "Sight" / (name + ".csv"))
            assert np.array_equal(shot["frame"], d["frame"])
            rows.append(
                {
                    "route": name,
                    "skin": match[1],
                    "hz": hz,
                    "start": i,
                    "end": j,
                    "frames": len(s),
                    "seconds": round(len(s) / hz, 3),
                    "horizontal_along_course_m": round(float(dx), 2),
                    "drop_m": round(float(d["z"][i] - d["z"][j]) * 0.01, 2),
                    "last_grade": float(d["grade"][j]),
                    "minimum_visible_fraction": round(
                        float(np.min(shot["inside"][s] / shot["total"][s])), 3
                    ),
                }
            )
    assert len(rows) == 54 and len({a["skin"] for a in rows}) >= 5
    return rows


def audit_map(tag, earlier):
    # Compare the real shape manifest. Objects that follow the snow surface
    # move vertically or tilt. Every record keeps its slot and panel ID.
    def read(stem):
        with (SAVE / (stem + "-solids.csv")).open() as f:
            return list(csv.reader(f))[1:]

    before, after = map(read, (earlier, tag))
    assert len(before) == len(after)
    delta = []
    for a, b in zip(before, after):
        if a != b:
            assert a[0:3] == b[0:3] and a[0] in ("tile", "block", "panel")
            if a[0] != "tile":
                assert -131000 < float(b[3]) < -122000 and 80500 < float(b[4]) < 96200
            delta.append({"kind": a[0], "index": int(a[1]), "panel": int(a[2])})
    assert sum(t["kind"] == "tile" for t in delta) == 1
    assert not (SAVE / (tag + "-findings.csv")).read_text().strip().count("\n")
    return {"records": len(after), "before": earlier, "after": tag, "changed": delta}


def guide(info, rows):
    # Use game telemetry, rather than deriving speed from compressed pixels.
    # During the short map transitions park the marker at its last point.
    events = info["keys"]
    i = events["board"]
    j = events["crest"]
    x, y = rows["x"].copy(), rows["y"].copy()
    x[:i], y[:i] = -128062.5, 79500.0
    x[i:j], y[i:j] = rows["car_x"][i:j], rows["car_y"][i:j]
    unit = np.array([0.125, 1.0]) / np.hypot(0.125, 1.0)
    station = ((x + 128062.5) * unit[0] + (y - 79500.0) * unit[1]) * 0.01
    lateral = ((x + 128062.5) * unit[1] - (y - 79500.0) * unit[0]) * 0.01
    assert abs(lateral[i:j]).max() < 0.1
    velocity = np.where(rows["seated"], rows["speed"], rows["pace"]) * 0.036
    # The photographed ridge is also the walking collision sample path.
    feet = table(SAVE / "Shots" / "walkpass40" / "pass1.csv")
    rise = (feet["z"] - feet["z"][0]) * 0.01
    shape = np.interp(np.arange(143), feet["station"] * 0.01, rise)
    return {
        "rate": info["fps"],
        "times": events,
        "rise": info["climb_m"],
        "glide": info["slide_horizontal_m"],
        "frames": info["frames"],
        "elevation": np.round(shape, 2).tolist(),
        "tape": np.round(
            np.column_stack([station, velocity, rows["keys"], rows["slide"]]), 2
        ).tolist(),
    }


def mix(info):
    tag = info["source"]
    rate = info["fps"]
    wave = pcm(SAVE / "BouncedWavFiles" / (tag + ".wav"))
    lead = len(wave) / 48000 - (info["frames"] + 1) / rate
    events = []
    for cue, key in [("MotorOn", "seat"), ("MotorOff", "exit")]:
        frame = info["keys"][key]
        expected = frame / rate
        start, level = cue_time(
            wave, pcm(SAVE / "AudioSource" / (cue + ".wav")), 1.0, expected + lead
        )
        events.append(
            {
                "cue": cue,
                "frame": frame,
                "level": round(float(level), 5),
                "lead": round(float(start - expected), 6),
            }
        )
    trim = float(np.mean([item["lead"] for item in events]))
    error = max(abs(trim - e["lead"]) for e in events)
    assert error < 1 / rate and abs(lead - trim) < 2 / rate, (events, lead)
    return {"trim_s": trim, "sync_error_ms": round(error * 1000, 3), "events": events}


def assets():
    # Take a matched pair of establishing frames, using the same camera
    # and lens before and after cutting and painting the western approach.
    for old, new in [("summitbefore02", "Earlier"), ("summitafter04", "Overlook")]:
        shutil.copyfile(SAVE / "Shots" / old / "gas0.png", ASSETS / (new + ".png"))


def main():
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("runs", nargs="+")
    cli.add_argument("--recording")
    cli.add_argument("--drives", default="drivepass40c")
    cli.add_argument("--slides", default="sled40hz")
    cli.add_argument("--map", default="belt40b")
    cli.add_argument("--previous", default="belt39a")
    cli.add_argument("--publish", action="store_true")
    cli.add_argument("--reuse", action="store_true")
    arg = cli.parse_args()
    runs = [audit_run(tag)[0] for tag in arg.runs]
    assert {r["fps"] for r in runs} == set(RATES) and len(
        {r["skin"] for r in runs}
    ) >= 6
    audit = {
        "controls": "Six unsteered practice runs. M, 9, E, W and Space to climb and stop. E, M, 0, W and one frame of C to descend.",
        "land": audit_map(arg.map, arg.previous),
        "wheels": audit_roads(arg.drives),
        "slides": audit_sleds(arg.slides),
        "trials": runs,
    }
    print(
        len(runs),
        "round trips,",
        len(audit["slides"]),
        "separate slide checks,",
        audit["wheels"]["drives"],
        "drives",
    )
    if not arg.recording:
        assert not arg.publish
        return
    info, d = audit_run(arg.recording)
    info["sound"] = mix(info)
    print(info["sound"], flush=True)
    audit["recording"] = info
    web = guide(info, d)
    web["checks"] = [audit["wheels"]["drives"], len(audit["slides"]), len(runs)]
    if not arg.publish:
        return
    ASSETS.mkdir(exist_ok=True, parents=True)
    vid = ASSETS / "Pass.mp4"
    if not arg.reuse:
        encode(arg.recording, info, vid, crf=16, lead=info["sound"]["trim_s"])
    assert vid.is_file()
    assets()
    med = int(info["keys"]["map"] + info["fps"] * 0.6)
    shutil.copyfile(
        SAVE / "Shots" / arg.recording / f"f{med:06d}.png", ASSETS / "Map.png"
    )
    (REPORT / "SnowPass.json").write_text(json.dumps(audit, indent=2) + "\n")
    page = Path(__file__).with_suffix(".html").read_text()
    (PROOF / "Pass.html").write_text(
        page.replace("__REPLAY__", json.dumps(web, separators=(",", ":")))
    )


if __name__ == "__main__":
    main()
