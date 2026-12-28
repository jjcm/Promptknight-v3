"""Frame-matched Snowcap shoulder runs, recorded at 60 Hz in Unreal."""

import argparse
import csv
import json
import subprocess
from functools import cache
from pathlib import Path

from ledge_reel import FOG, PALE, PROOF, SAVE, TINT, WHITE, ground, label
from PIL import Image, ImageDraw

WIDTH, HEIGHT = 1920, 872
TRACKS = [
    ("horn", "UPHILL", "West shoulder", 80, 280, 159),
    ("lip", "ACROSS THE BANK", "East shoulder", 144, 306, 220),
    ("larch", "HILL START", "From rest", 0, 229, 24),
]
EDITIONS = ("0.3.11", "0.3.12")


def ready(tag, course, old):
    root = SAVE / "Shots" / tag
    log = (SAVE / f"{tag}.log").read_text()
    assert "-NightAscent" in log and "-NightHz=60" in log and "-NightSkin=kiko" in log
    outcome = "blocked" if old else "ran"
    assert f"Night crossing {course} {outcome}" in log
    with (root / "travel.csv").open() as f:
        rows = [{k: float(v) for k, v in r.items()} for r in csv.DictReader(f)]
    # The finish line is evaluated before the next screenshot is requested.
    assert len(rows) == len(list(root.glob("f*.png"))) + 1
    frames = rows[:-1]
    assert all(
        r["frame"] == i
        and abs(r["seconds"] - i / 60) < 0.0003
        and r["hidden"] == 0
        and abs(r["cross"]) < 1.0
        for i, r in enumerate(frames)
    )
    if old:
        assert abs(frames[-1]["motor"]) < 1
    else:
        assert min(r["integrity"] for r in frames) == 460
    return root, frames


def pair(tag, n):
    name, _, _, _, _, frame = TRACKS[n]
    paths = [ready(f"{tag}{n + 1}{end}", name, end == "a") for end in "ab"]
    a, b = (p[1] for p in paths)
    assert (
        next(i for i, (x, y) in enumerate(zip(a, b)) if x["station"] != y["station"])
        == frame
    )
    for x, y in zip(a[:frame], b[:frame]):
        # The earlier ride also clamps roll at 39 degrees. Its body can
        # start tipping differently while travel is still identical.
        for key in ("x", "y", "z", "integrity", "angle", "yaw"):
            assert abs(x[key] - y[key]) < 0.02, (name, key, x[key], y[key])
    return paths


@cache
def sheet(index):
    _, title, where, *_ = TRACKS[index]
    bg = Image.new("RGB", (WIDTH, HEIGHT), "#0b1227")
    bg.paste(ground("Snowcap Pass"))
    d = ImageDraw.Draw(bg)
    label(d, 960, 43, title, 54, WHITE, "heavy", "mm")
    label(d, 1884, 45, f"{index + 1} / 3     {where}", 28, FOG, "bold", "rm")
    for x, caption, tint, edition in zip(
        (36, 972), ("EARLIER", "UPDATED"), (PALE, TINT), EDITIONS
    ):
        d.rounded_rectangle((x, 93, x + 912, 782), 20, "#18294b")
        d.ellipse((x + 22, 113, x + 36, 127), fill=tint)
        label(d, x + 51, 120, caption, 25, tint)
        label(d, x + 883, 120, edition, 24, FOG, "bold", "rm")
    return bg


def picture(index, paths, frame, frozen=False):
    out = sheet(index).copy()
    d = ImageDraw.Draw(out)
    for (root, rows), x, tint in zip(paths, (36, 972), (PALE, TINT)):
        i = min(frame, len(rows) - 1)
        row = rows[i]
        with Image.open(root / f"f{i:06d}.png") as image:
            assert image.size == (1440, 810)
            view = image.crop((72, 0, 1368, 810)).resize(
                (912, 570), Image.Resampling.LANCZOS
            )
            out.paste(view, (x, 147))
        speed = round(abs(row["motor"]) * 0.036)
        label(d, x + 22, 747, str(speed), 46, tint, "heavy")
        label(d, x + 86, 749, "km/h", 25, WHITE)
        label(
            d, x + 456, 749, f"{row['station'] * 0.01:.1f} m", 31, WHITE, "bold", "mm"
        )
        hp = int(row["integrity"])
        label(
            d,
            x + 888,
            749,
            f"{hp} HP",
            29,
            WHITE if hp == 460 else "#ffbb76",
            "bold",
            "rm",
        )
        if frame > i:
            d.rounded_rectangle((x + 19, 166, x + 240, 215), 9, "#101934")
            label(d, x + 130, 190, "LAST FRAME", 23, tint, "bold", "mm")
    d.rounded_rectangle((36, 802, 245, 850), 13, "#243a65")
    label(d, 140, 825, "HOLD" if frozen else "0.5× SPEED", 26, WHITE, "bold", "mm")
    label(
        d,
        272,
        825,
        "Kiko holds the accelerator on the same line in both runs.",
        29,
        WHITE,
        "regular",
    )
    label(d, 1882, 825, f"FRAME   {frame:03d}", 24, FOG, "bold", "rm")
    return out


def publish(tag, dest):
    dest.parent.mkdir(exist_ok=True, parents=True)
    tmp = dest.with_suffix(".part.mp4")
    encoder = [
        "ffmpeg",
        "-loglevel",
        "error",
        "-nostdin",
        "-y",
        "-f",
        "rawvideo",
        "-pix_fmt",
        "rgb24",
        "-s",
        f"{WIDTH}x{HEIGHT}",
        "-framerate",
        "30",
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
        "-g",
        "30",
        "-crf",
        "15",
        "-threads",
        "5",
        "-preset",
        "fast",
        "-movflags",
        "+faststart",
        "-metadata",
        "title=PromptKnight • Snowcap shoulders",
        str(tmp),
    ]
    routes = []
    count = 0
    paths = [pair(tag, i) for i in range(len(TRACKS))]
    with subprocess.Popen(encoder, stdin=subprocess.PIPE) as pipe:
        for index, (name, _, _, start, end, split) in enumerate(TRACKS):
            sequence = paths[index]
            print(name, count, "first difference", split, flush=True)
            runs = []
            for source, frames in sequence:
                runs.append(
                    {
                        "source": source.name,
                        "recorded": len(frames),
                        "meters": frames[-1]["station"] / 100,
                        "hp": int(frames[-1]["integrity"]),
                        "topSpeedKmh": round(
                            max(r["motor"] for r in frames) * 0.036, 2
                        ),
                        "peakPitch": max(abs(r["angle"]) for r in frames),
                        "peakRoll": max(abs(r["bank"]) for r in frames),
                    }
                )
            routes.append(
                {
                    "course": name,
                    "atSeconds": round(count / 30, 3),
                    "range": [start, end - 1],
                    "firstDifferentPosition": split,
                    "before": runs[0],
                    "after": runs[1],
                }
            )
            for frame in range(start, end):
                snap = picture(index, sequence, frame)
                pipe.stdin.write(snap.tobytes())
                if frame == [220, 235, 92][index]:
                    snap.save(
                        dest.with_name(name + ".jpg"), "JPEG", quality=96, subsampling=0
                    )
                count += 1
            held = picture(index, sequence, end - 1, True).tobytes()
            for _ in range(18):
                pipe.stdin.write(held)
                count += 1
        pipe.stdin.close()
        assert pipe.wait() == 0
    result = json.loads(
        subprocess.check_output(
            [
                "ffprobe",
                "-v",
                "error",
                "-count_frames",
                "-show_streams",
                "-of",
                "json",
                str(tmp),
            ]
        )
    )
    (stream,) = result["streams"]
    assert stream["width"] == WIDTH and stream["height"] == HEIGHT
    assert stream["r_frame_rate"] == "30/1" and int(stream["nb_read_frames"]) == count
    assert abs(float(stream["duration"]) - count / 30) < 0.04
    print("verified", count, "frames,", count / 30, "seconds")
    data = {
        "method": (
            "Two Unreal development builds on the same map with Kiko and constant forward input. "
            "Recorded at 60 frames per second. Each input frame is shown once at 30 fps, "
            "with a short hold at each cut. An ended run stays on its last recorded frame. "
            "Distance measures horizontal progress on the test line. Speed is the magnitude "
            "of motor speed. Measurements end on the last screenshot before the finish line."
        ),
        "editions": EDITIONS,
        "frames": count,
        "routes": routes,
    }
    dest.with_suffix(".json").write_text(json.dumps(data, indent=2) + "\n")
    tmp.replace(dest)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--tag", default="bankvid")
    p.add_argument("--out", type=Path, default=PROOF / "Hills/Snowcap/Shoulders.mp4")
    args = p.parse_args()
    publish(args.tag, args.out)
