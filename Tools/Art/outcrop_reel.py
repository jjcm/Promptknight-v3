"""Compose the three shoulder-camera regressions from paired in-game PNG runs."""

import argparse
import json
import subprocess
from dataclasses import dataclass

import numpy as np
from bank_camera import FIELDS, SAVED, measure, read
from ledge_reel import FOG, ICE, PALE, PROOF, TINT, WHITE, ground, label
from PIL import Image, ImageDraw

SIZE = (1920, 928)
FPS = 30
DEST = PROOF / "Hills/Snowcap/Outcrops.mp4"
LEFT = (36, 972)
TINTS = (PALE, TINT)


@dataclass(frozen=True)
class Shot:
    name: str
    route: str
    hz: int
    old: str
    new: str
    impact: int


SHOTS = (
    Shot("THE SANDSTONE LEDGE", "ice045", 30, "01", "14", 117),
    Shot("THE CHERRY GROVE", "ice026", 60, "11", "15", 189),
    Shot("THE MOONLIT WOODS", "ice118", 30, "13", "16", 212),
)


def record(shot, old):
    tag = "ledgeview" + (shot.old if old else shot.new)
    root = SAVED / "QA/Bank313/Saved" if old else SAVED
    folder = root / "Shots" / tag
    track, counts, _ = measure(folder, "travel", shot.hz)
    sight = read(folder / "Sight/travel.csv")
    log = (SAVED / (tag + ".log")).read_text()
    assert all(
        word in log
        for word in (
            f"-NightTravel={shot.route} ",
            f"-NightHz={shot.hz} ",
            "-NightFrameAudit",
            "-NightSled",
        )
    )
    if not old:
        assert counts["hidden"] == counts["below80"] == 0
    assert track["slide"][shot.impact] >= 0
    return folder, track, sight["inside"] / sight["total"]


def backdrop(shot, n, data, start, finish, *, versions=("0.3.13", "0.3.14"), caption="CHARACTER IN FRAME"):
    out = Image.new("RGB", SIZE, "#0b1227")
    out.paste(ground("Downhill"))
    pen = ImageDraw.Draw(out)
    label(pen, 960, 46, shot.name, 51, WHITE, "heavy", "mm")
    label(pen, 1884, 47, f"{n + 1:02d}   /   {len(SHOTS):02d}", 26, FOG, "bold", "rm")
    for x, color, version, (_, _, v) in zip(
        LEFT, TINTS, versions, data, strict=True
    ):
        pen.rounded_rectangle((x, 94, x + 912, 860), 20, "#18294b")
        pen.ellipse((x + 24, 119, x + 37, 132), fill=color)
        label(pen, x + 51, 126, version, 28, color)
        label(pen, x + 24, 720, caption, 24, WHITE)
        yr = 829
        for i in range(3):
            y = yr - 32 * i
            pen.line((x + 26, y, x + 886, y), fill="#30496f", width=2)
        curve = [
            (x + 26 + 860 * (j - start) / (finish - start), yr - 64 * v[j])
            for j in range(start, finish + 1)
        ]
        pen.line(curve, color, 4, joint="curve")
    label(
        pen,
        37,
        894,
        "Matching runs in Unreal   /   1,024 surface samples at an 83° field of view",
        23,
        FOG,
        "regular",
    )
    return out


def still(template, shot, data, first, last, i, pause):
    frame = template.copy()
    pen = ImageDraw.Draw(frame)
    for x, ink, (folder, p, v) in zip(LEFT, TINTS, data, strict=True):
        with Image.open(folder / f"f{i:06d}.png") as image:
            assert image.width * 9 == image.height * 16
            frame.paste(
                image.convert("RGB").resize((912, 513), Image.Resampling.LANCZOS),
                (x, 158),
            )
        state = "Sliding" if p["slide"][i] >= 0 else "On foot"
        if p["hidden"][i]:
            state = "Hidden by camera guard"
        label(pen, x + 888, 126, state, 23, WHITE, "regular", "rm")
        label(pen, x + 886, 716, f"{100 * v[i]:.1f}%", 42, ink, "heavy", "rm")
        u = x + 26 + 860 * (i - first) / (last - first)
        y = 829 - v[i] * 64
        pen.line((u, 757, u, 837), fill=WHITE, width=2)
        pen.ellipse((u - 7, y - 7, u + 7, y + 7), fill=ink, outline=WHITE, width=2)
    mode = "Hold" if pause else "Half speed"
    label(
        pen,
        1884,
        894,
        f"{mode}    /    {shot.hz} Hz    /    Frame {i}",
        23,
        ICE,
        "bold",
        "rm",
    )
    return frame


def sequence(index, preview=False):
    shot = SHOTS[index]
    data = [record(shot, old) for old in (True, False)]
    for name in FIELDS:
        assert np.array_equal(data[0][1][name], data[1][1][name]), (shot.route, name)
    first = shot.impact - shot.hz
    last = shot.impact + round(0.7 * shot.hz)
    template = backdrop(shot, index, data, first, last)
    for i in range(first, last + 1):
        pause = i == shot.impact
        if preview and not pause:
            continue
        view = still(template, shot, data, first, last, i, pause)
        yield view, 34 if pause else 2 * FPS // shot.hz


def make(destination=DEST, render=sequence, length=len(SHOTS)):
    destination.parent.mkdir(exist_ok=True, parents=True)
    part = destination.with_suffix(".part.mp4")
    process = subprocess.Popen(
        [
            "ffmpeg",
            "-nostdin",
            "-loglevel",
            "error",
            "-y",
            "-f",
            "rawvideo",
            "-pix_fmt",
            "rgb24",
            "-s",
            "1920x928",
            "-framerate",
            str(FPS),
            "-i",
            "-",
            "-an",
            "-c:v",
            "libx264",
            "-crf",
            "16",
            "-threads",
            "6",
            "-preset",
            "fast",
            "-pix_fmt",
            "yuv420p",
            "-movflags",
            "+faststart",
            str(part),
        ],
        stdin=subprocess.PIPE,
    )
    count = 0
    try:
        for i in range(length):
            for view, repeats in render(i):
                pixels = view.tobytes()
                for _ in range(repeats):
                    process.stdin.write(pixels)
                count += repeats
    finally:
        process.stdin.close()
        result = process.wait()
    assert result == 0
    info = json.loads(
        subprocess.check_output(
            ["ffprobe", "-v", "error", "-show_streams", "-of", "json", str(part)]
        )
    )["streams"][0]
    assert int(info["nb_frames"]) == count and info["avg_frame_rate"] == "30/1"
    part.replace(destination)
    print(count, destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preview", type=int, choices=(0, 1, 2))
    params = parser.parse_args()
    if params.preview is None:
        make()
    else:
        image, _ = next(sequence(params.preview, True))
        image.save(SAVED / f"outcrop_cut{params.preview}.png")
