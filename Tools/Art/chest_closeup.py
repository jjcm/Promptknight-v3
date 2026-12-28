"""Generate a fixed-clock close-up of the in-game treasure chest.

Generate the CSV with --views. Use Tools/ue.sh exercise with -NightSandbox
-NightExercise=survey -NightStillLife -NightViews=shellturn -NightFly
-NightLimit=500 -NightOut=TAG. Then use --render TAG to encode. Soundtrack
uses the two actual game source cues, mixed to match the camera approach.
"""

import math
import subprocess
import wave
from argparse import ArgumentParser
from pathlib import Path

import numpy as np
from PIL import Image
from still_life import write

ROOT = Path(__file__).resolve().parents[2]
SAVE = ROOT / "Saved"
FPS, PRESS, COUNT = 60, 285, 426
RATE = 48000


def ramp(x):
    x = max(0, min(x, 1))
    return x * x * (3 - 2 * x)


def views():
    shots = {"prelude": [], "hinge": []}
    for frame in range(COUNT):
        t = (frame - PRESS) / FPS
        phase = frame / (COUNT - 1)
        orbit = ramp(phase)
        # Settle on the wheel, follow the top of the shell, then see inside.
        opening = ramp((t + 0.57) / 1.22)
        above = ramp((t + 0.15) / 2.17)
        arrival = ramp(frame / (PRESS * 0.86))
        theta = math.radians(-61 + 76 * orbit + 20 * above)
        radius = 416 - 193 * arrival + 98 * opening - 61 * above
        eye = (
            radius * math.cos(theta),
            radius * math.sin(theta),
            98 - 31 * arrival + 67 * opening + 107 * above,
        )
        focus = (8 + 2 * arrival - 13 * opening, 0, 40 + 22 * opening + 3 * above)
        label = "prelude" if frame < PRESS else "hinge"
        shots[label].append(
            (f"{round(1000 * abs(t)):04}", eye, focus, round(49 + 6 * opening, 3))
        )
    return shots


def audio(path):
    def cue(name):
        with wave.open(str(SAVE / "AudioSource" / f"{name}.wav"), "rb") as f:
            assert (f.getframerate(), f.getnchannels(), f.getsampwidth()) == (
                RATE,
                1,
                2,
            )
            return np.frombuffer(f.readframes(f.getnframes()), "<i2").astype(np.float64)

    air, latch = cue("CofferNear"), cue("Coffer")
    out = np.zeros(COUNT * RATE // FPS)
    press = PRESS * RATE // FPS
    t = np.arange(len(air)) / RATE
    gain = np.clip(t / 1.9, 0, 1) ** 0.75 * np.clip(1 - (t - press / RATE) / 0.27, 0, 1)
    out[: len(air)] += air * gain * 0.77
    out[press : press + len(latch)] += latch * 0.92
    assert np.max(np.abs(out)) < 32767
    with wave.open(str(path), "wb") as f:
        f.setparams((1, 2, RATE, len(out), "NONE", ""))
        f.writeframes(np.rint(out).astype("<i2").tobytes())


def render(tag, dest):
    files = [
        SAVE / "Shots" / tag / f"{group}_{s[0]}.png"
        for group, samples in views().items()
        for s in samples
    ]
    assert len(set(files)) == COUNT and all(p.is_file() for p in files)
    wav = SAVE / "QA" / f"{tag}.wav"
    audio(wav)
    tmp = dest.with_suffix(".partial.mp4")
    with subprocess.Popen(
        [
            "ffmpeg",
            "-y",
            "-loglevel",
            "error",
            "-r",
            str(FPS),
            "-f",
            "image2pipe",
            "-vcodec",
            "png",
            "-i",
            "pipe:0",
            "-i",
            str(wav),
            "-c:v",
            "libx264",
            "-preset",
            "fast",
            "-crf",
            "15",
            "-threads",
            "6",
            "-g",
            str(FPS),
            "-vf",
            "scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p",
            "-colorspace",
            "bt709",
            "-color_primaries",
            "bt709",
            "-color_trc",
            "bt709",
            "-c:a",
            "aac",
            "-b:a",
            "192k",
            "-movflags",
            "+faststart",
            str(tmp),
        ],
        stdin=subprocess.PIPE,
    ) as proc:
        shape = None
        for p in files:
            with Image.open(p) as image:
                shape = shape or image.size
                assert image.size == shape
            proc.stdin.write(p.read_bytes())
        proc.stdin.close()
        assert proc.wait() == 0
    tmp.replace(dest)
    print(dest, shape, COUNT, "frames", PRESS / FPS, "s to opening")


if __name__ == "__main__":
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("--views", action="store_true")
    cli.add_argument("--render")
    cli.add_argument("--dest", type=Path, default=ROOT / "Proof/Coffer.mp4")
    args = cli.parse_args()
    if args.views:
        write(SAVE / "Views/shellturn.csv", views())
    if args.render:
        render(args.render, args.dest)
