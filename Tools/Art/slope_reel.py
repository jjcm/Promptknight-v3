"""Cut two timestamp-matched Unreal runs, with actual slide states and course profiles.

Use a -NightSled -NightSideSlide -NightTravel=ice041 -NightHz=30 take
from each build. -NightSled sends the same single press of crouch in
both runs. The player and landscape are entirely from Unreal.
"""

import argparse
import csv
import json
import subprocess
from pathlib import Path

from ledge_reel import FOG, ICE, PALE, PROOF, SAVE, TINT, WHITE, ground, label
from PIL import Image, ImageDraw

W, H = 1920, 960
RATE = 30
PREVIOUS = SAVE / "QA/Runoff312/Saved/Shots/icetrailold1"
TINTS = (PALE, TINT)
LEFTS = (36, 972)


def read(root):
    with (root / "travel.csv").open() as f:
        data = [{k: float(v) for k, v in row.items()} for row in csv.DictReader(f)]
    assert len(data) - 1 == len(list(root.glob("f??????.png")))
    data.pop()
    assert all(
        r["frame"] == j and abs(r["seconds"] - j / RATE) < 0.0003 and not r["hidden"]
        for j, r in enumerate(data)
    )
    start = next(j for j, r in enumerate(data) if r["slide"] >= 0)
    end = next(j for j, r in enumerate(data) if j > start and r["slide"] < 0)
    assert all(r["slide"] < 0 for r in data[end:])
    return data, start, end


def summary(path, data, first, end):
    return {
        "take": path.name,
        "startFrame": first,
        "releaseFrame": end,
        "secondsSliding": round((end - first) / RATE, 4),
        "slideForwardMetres": round(
            (data[end - 1]["station"] - data[first]["station"]) / 100, 3
        ),
        "slideDropMetres": round((data[first]["z"] - data[end - 1]["z"]) / 100, 3),
    }


def background(sets):
    canvas = Image.new("RGB", (W, H), "#0b1227")
    canvas.paste(ground("Snowcap Pass"))
    pen = ImageDraw.Draw(canvas)
    label(pen, 960, 44, "ONE TAP DOWNHILL", 55, WHITE, "heavy", "mm")
    for x, hue, edition, (rows, _, _) in zip(LEFTS, TINTS, ("0.3.12", "0.3.13"), sets):
        pen.rounded_rectangle((x, 95, x + 912, 916), 20, "#18294b")
        pen.ellipse((x + 24, 116, x + 36, 128), fill=hue)
        label(pen, x + 49, 122, edition, 26, hue)
        pen.line((x + 24, 755, x + 888, 755), fill="#2b4165", width=2)
        points = [position(x, row) for row in rows]
        pen.polygon([(x + 24, 885), *points, (points[-1][0], 885)], "#243c60")
        pen.line(points, fill="#6584b3", width=3, joint="curve")
    return canvas


def position(x, r):
    return (x + 24 + round(864 * r["station"] / 13125), 886 - round(r["z"] * 0.011))


def render(original, sets, paths, i):
    out = original.copy()
    pen = ImageDraw.Draw(out)
    label(pen, 1884, 46, f"RUN TIME   {i / RATE:05.2f} s", 29, FOG, "bold", "rm")
    start = sets[1][1]
    for x, hue, (rows, _, end), path in zip(LEFTS, TINTS, sets, paths):
        r = rows[i]
        with Image.open(path / f"f{i:06d}.png") as image:
            assert image.size == (1440, 810)
            # Keep the same view and actor scale on the two sides.
            out.paste(
                image.crop((36, 0, 1404, 810)).resize(
                    (912, 540), Image.Resampling.LANCZOS
                ),
                (x, 150),
            )
        moving = r["slide"] >= 0
        state = (
            "SLIDING"
            if moving
            else "AIRBORNE"
            if r["fall"]
            else "SPRINTING"
            if i < start
            else "ON FOOT"
        )
        label(pen, x + 885, 122, state, 25, hue if moving else FOG, "bold", "rm")
        seconds = max(0, min(end, i + 1) - start) / RATE
        label(pen, x + 23, 721, f"{seconds:.2f} s in slide", 32, hue)
        label(pen, x + 456, 721, f"{r['speed'] / 100:.1f} m/s", 31, WHITE, "bold", "mm")
        label(pen, x + 888, 721, f"{r['station'] / 100:.1f} m", 31, WHITE, "bold", "rm")
        route = [position(x, s) for s in rows[: i + 1]]
        if i:
            pen.line(route, fill=hue, width=5, joint="curve")
        tx, ty = route[-1]
        pen.ellipse(
            (tx - 11, ty - 11, tx + 11, ty + 11), fill=hue, outline="#13233d", width=3
        )
        pen.ellipse((tx - 3, ty - 3, tx + 3, ty + 3), fill="#13233d")
    if i < start:
        hint = "Sprint to the crest"
    elif i < start + RATE:
        hint = "C pressed once"
    elif i < sets[1][2]:
        hint = "C released    /    Keep moving forward"
    else:
        hint = "Back on foot as the hill levels out"
    label(pen, 39, 937, hint, 23, ICE)
    label(
        pen,
        1881,
        937,
        "COURSE PROFILE     /     131.25 m     •     30 FPS",
        21,
        FOG,
        "bold",
        "rm",
    )
    return out


def make(source, old, dest, preview):
    paths = [old, source]
    sets = [read(p) for p in paths]
    (a, first, end), (b, start, stop) = sets
    assert first == start == 29 and end == 30 and stop == 428 and len(a) > len(b)
    for u, v in zip(a[: start + 1], b[: start + 1]):
        for name in ("x", "y", "z", "station", "speed"):
            assert abs(u[name] - v[name]) < 0.03, (u["frame"], name, u[name], v[name])
    assert all(not row["fall"] for row in b[start:stop])
    log = (SAVE / (source.name + ".log")).read_text()
    for flag in (
        "-NightSled",
        "-NightSideSlide",
        "-NightHz=30",
        "-NightTravel=ice041",
        "-NightSkin=kiko",
    ):
        assert flag in log
    bg = background(sets)
    cover = render(bg, sets, paths, 105)
    if preview:
        cover.save(preview)
        return
    dest.parent.mkdir(parents=True, exist_ok=True)
    part = dest.with_suffix(".part.mp4")
    cmd = [
        "ffmpeg",
        "-loglevel",
        "error",
        "-y",
        "-nostdin",
        "-f",
        "rawvideo",
        "-pix_fmt",
        "rgb24",
        "-s",
        f"{W}x{H}",
        "-framerate",
        str(RATE),
        "-i",
        "pipe:0",
        "-an",
        "-c:v",
        "libx264",
        "-vf",
        "scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p",
        "-colorspace",
        "bt709",
        "-color_primaries",
        "bt709",
        "-color_trc",
        "bt709",
        "-crf",
        "15",
        "-threads",
        "5",
        "-preset",
        "fast",
        "-g",
        "30",
        "-movflags",
        "+faststart",
        "-metadata",
        "title=PromptKnight • One tap downhill",
        str(part),
    ]
    with subprocess.Popen(cmd, stdin=subprocess.PIPE) as process:
        for i in range(len(b)):
            frame = render(bg, sets, paths, i)
            process.stdin.write(frame.tobytes())
        process.stdin.close()
        if process.wait():
            raise RuntimeError(f"video encode failed with {process.returncode}")
    part.replace(dest)
    cover.save(dest.with_suffix(".jpg"), quality=94, subsampling=0)
    report = {
        "fps": RATE,
        "frames": len(b),
        "route": "ice041",
        "courseMetres": 131.25,
        "camera": "Side view in Unreal, equal clock and fixed framing",
        "runs": [summary(p, *data) for p, data in zip(paths, sets)],
    }
    dest.with_suffix(".json").write_text(json.dumps(report, indent=2) + "\n")
    print(report)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tag")
    parser.add_argument("--previous", type=Path, default=PREVIOUS)
    parser.add_argument(
        "--movie", type=Path, default=PROOF / "Hills/Snowcap/Chutes.mp4"
    )
    parser.add_argument("--preview", type=Path)
    args = parser.parse_args()
    make(SAVE / "Shots" / args.tag, args.previous, args.movie, args.preview)
