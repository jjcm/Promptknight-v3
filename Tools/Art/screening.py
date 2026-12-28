"""QA the actual master, chapter boundaries and source cue alignment."""

from pathlib import Path
import subprocess
import hashlib
import json
import numpy as np
from PIL import Image, ImageDraw, ImageFont

from premiere import VIDEO, valid
from measure import ROOT, REPORTS, read, digest


def screen():
    ledger = read(REPORTS / "Debut.json")
    count = ledger["frames"]
    assert digest(VIDEO) == ledger["sha256"]
    info = valid(VIDEO, count)
    width, height = 320, 180
    ffmpeg = [
        "ffmpeg",
        "-hide_banner",
        "-v",
        "error",
        "-threads",
        "3",
        "-i",
        str(VIDEO),
    ]
    process = subprocess.Popen(
        ffmpeg
        + [
            "-vf",
            f"scale={width}:{height}:flags=area",
            "-an",
            "-pix_fmt",
            "rgb24",
            "-threads",
            "2",
            "-f",
            "rawvideo",
            "-",
        ],
        stdout=subprocess.PIPE,
    )
    dst = ROOT / "Saved/QA/Performance"
    dst.mkdir(parents=True, exist_ok=True)
    cuts = ledger["cuts"]
    sheet = Image.new("RGB", (3 * (width + 4), len(cuts) * (height + 27)), "#101738")
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.truetype(str(ROOT / "Content/Type/Reef-Medium.ttf"), 14)
    seen = set()
    rec = []
    for i, cut in enumerate(cuts):
        start = cut["frame"]
        n = cut["count"]
        y = i * (height + 27)
        draw.text(
            (4, y + 1),
            f"{start}   /   {cut['actor']}   /   {cut['clip']}    •    {cut['tag']}",
            font=font,
            fill="#f5ffe3",
        )
        changes = []
        prev = None
        for j in range(n):
            body = process.stdout.read(width * height * 3)
            assert len(body) == width * height * 3
            arr = np.frombuffer(body, dtype="uint8").reshape(height, width, 3)
            assert abs(float(arr.std())) > 7.0, (start + j, arr.std())
            sig = hashlib.sha256(body).hexdigest()
            assert sig not in seen, (start + j, "Repeat")
            seen.add(sig)
            if prev is not None:
                changes.append(np.mean(np.abs(arr.astype("f") - prev)))
            prev = arr
            if j in (0, n // 2, n - 1):
                sheet.paste(
                    Image.fromarray(arr),
                    ((0 if not j else 1 if j == n // 2 else 2) * (width + 4), y + 23),
                )
        rec.append(
            dict(
                frame=start,
                frames=n,
                peak=int(start + np.argmax(changes) + 1),
                largest=float(np.max(changes)),
                median=float(np.median(changes)),
            )
        )
    assert len(seen) == count
    assert not process.stdout.read(1) and process.wait() == 0
    assert len(cuts) == 33 and len(info["chapters"]) == 9
    sheet.save(dst / "cuts.jpg", quality=94)
    audio = subprocess.check_output(
        ffmpeg + ["-vn", "-f", "f32le", "-ac", "2", "-ar", "48000", "-"]
    )
    mix = np.frombuffer(audio, "<f4").reshape(-1, 2)
    assert len(mix) >= count * 800 and len(mix) < count * 800 + 2048
    assert np.isfinite(mix).all() and np.max(abs(mix)) < 1.0
    output = dict(
        pictures=len(seen),
        shots=rec,
        peak=float(np.max(abs(mix))),
        rms=np.sqrt(np.mean(mix**2, axis=0)).tolist(),
    )
    (REPORTS / "Screening.json").write_text(json.dumps(output, indent=2) + "\n")
    print("Frames, peak, rms", len(seen), output["peak"], output["rms"])
    for r in sorted(rec, key=lambda e: e["largest"], reverse=True)[:5]:
        print(r["frame"], r["peak"], round(r["largest"], 2), round(r["median"], 2))


if __name__ == "__main__":
    screen()
