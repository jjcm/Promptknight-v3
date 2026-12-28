"""Make the offline route viewer from two clock-matched Unreal recordings."""

import csv
import json
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROOF = ROOT / "Proof"
SHOTS = ROOT / "Saved/Shots"
DEST = PROOF / "Hills/Snowcap"
STILL = 77


def read(key):
    with (SHOTS / key / "travel.csv").open() as f:
        return list(csv.DictReader(f))[:-1]


def movie(name):
    info = subprocess.check_output(
        [
            "ffprobe",
            "-v",
            "error",
            "-select_streams",
            "v:0",
            "-show_entries",
            "stream=nb_frames,avg_frame_rate",
            "-of",
            "json",
            str(DEST / name),
        ]
    )
    video = json.loads(info)["streams"][0]
    assert int(video["nb_frames"]) == 447 and video["avg_frame_rate"] == "30/1"


def build():
    side = read("chutefinal01")
    view = read("chutecam01")
    assert len(side) == len(view) == 447
    for i, (a, b) in enumerate(zip(side, view)):
        assert int(a["frame"]) == i
        assert all(
            a[k] == b[k]
            for k in ("frame", "seconds", "station", "cross", "z", "slide", "pitch", "speed")
        )
    movie("Chutes.mp4")
    movie("Orbit.mp4")
    meta = json.loads((DEST / "Chutes.json").read_text())
    assert meta["runs"][1]["take"] == "chutefinal01"
    assert (
        meta["runs"][1]["startFrame"] == 29 and meta["runs"][1]["releaseFrame"] == 428
    )
    poses = json.loads((PROOF / "Validation/Island/BankPose.json").read_text())
    assert poses["poses"] == 204984 and poses["cameras"][1]["below80Percent"] == 0
    samples = [
        [
            round(float(r["station"]) / 100, 1),
            round(float(r["speed"]) / 100, 1),
            round((float(side[0]["z"]) - float(r["z"])) / 100, 2),
        ]
        for r in side
    ]
    for label, tag in {
        "BootsBefore": "icefilm01",
        "BootsNow": "chutefinal01",
        "PawsBefore": "icetakea1",
        "PawsNow": "powder023",
        "ArmsBefore": "icetakea0",
        "ArmsNow": "powder022",
        "LensBefore": "icehero01",
        "LensNow": "chutecam01",
    }.items():
        r = read(tag)[STILL]
        for k in ("station", "z", "seconds", "slide", "cross"):
            assert abs(float(r[k]) - float(side[STILL][k])) < 0.02, (tag, k)
        source = SHOTS / tag / f"f{STILL:06d}.png"
        shutil.copyfile(source, DEST / f"{label}.png")
    template = Path(__file__).with_name("chute_review.html").read_text()
    assert template.count("/*RUN*/[]") == 1
    (PROOF / "Chutes.html").write_text(
        template.replace("/*RUN*/[]", json.dumps(samples, separators=(",", ":")))
    )


if __name__ == "__main__":
    build()
