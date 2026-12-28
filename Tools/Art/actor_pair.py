"""Put two private Motion Lab recordings on the same 60 Hz clock for review."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
from actor_reel import ROOT, TAKES, digest, directory, ready

TITLES = {
    "moving": ("SMG", "Run, aim and reload"),
    "recover": ("NECTAR", "Heal and re-equip"),
    "tool": ("HAMMER", "Swing on the move"),
    "turn": ("SNIPER", "Strafe, pivot and crouch"),
    "wins": ("VICTORY", "Return to the podium"),
    "cabin": ("DRIVE", "Seat and steering"),
    "wheel": ("GRIP", "Wheel contact"),
}
INK = "#0d132d"
PAPER = "#fffbed"
ICE = "#69e5ff"
LIME = "#deff40"
TYPE = ROOT / "Content/Type"
W, H = 1920, 860


def artwork(width, height):
    scale = 2
    page = Image.new("RGBA", (width * scale, height * scale), INK)
    draw = ImageDraw.Draw(page)
    fonts = {}
    def text(x, y, line, size, color=PAPER, anchor="lm", bold=True):
        path = "BarlowCondensed-ExtraBold.ttf" if bold else "Reef-Medium.ttf"
        if (size, path) not in fonts:
            fonts[size, path] = ImageFont.truetype(str(TYPE / path), size * scale)
        font = fonts[size, path]
        draw.text((x * scale, y * scale), line, fill=color, anchor=anchor, font=font)
        return x + draw.textlength(line, font=font) / scale

    def polygon(points, fill):
        draw.polygon([(x * scale, y * scale) for x, y in points], fill)

    def star(x, y, s, fill):
        polygon([(x + dx * s, y + dy * s) for dx, dy in (
            (0, -1), (.26, -.26), (.92, 0), (.26, .26), (0, 1),
            (-.26, .26), (-.92, 0), (-.26, -.26))], fill)

    def rect(x0, y0, x1, y1, fill):
        draw.rectangle((x0*scale, y0*scale, x1*scale-1, y1*scale-1), fill=fill)

    return page, text, polygon, star, rect


def overlay(file, numbers, current, names, rate):
    page, text, polygon, star, rect = artwork(W,H)
    rect(0, 0, W, 112, "#141e3f")
    star(55, 56, 27, ICE)
    x = text(98, 52, "PROMPT", 55)
    x = text(x, 52, "KNIGHT", 55, LIME)
    rect(round(x + 32), 32, round(x + 35), 80, "#485274")
    text(x + 68, 56, "Motion Lab", 31, PAPER, bold=False)
    text(1861, 56, f"UNREAL    /    {rate} FPS", 30, ICE, "rm")
    for i, name in enumerate(names):
        x = 38 + 960 * i
        rect(i * 962, 112, i * 962 + 958, 652, (0, 0, 0, 0))
        star(x + 11, 698, 14, LIME if not i else ICE)
        text(x + 42, 695, name.upper(), 47)
    rect(38, 744, W - 38, 746, "#303a5d")
    _, title = TITLES[current]
    text(38, 792, title, 29, PAPER, bold=False)
    text(1880, 792, f"{list(numbers).index(current)+1:02d}  /  {len(numbers):02d}", 34, "#92abd1", "rm")
    pitch = min(220, 1060 // len(numbers))
    for i, name in enumerate(numbers):
        x = (W - pitch * len(numbers) + 12) // 2 + pitch * i
        if name == current:
            polygon([(x+10, 764), (x+pitch-12, 764), (x+pitch-22, 821), (x, 821)], LIME)
        text(x + (pitch-12)/2, 790, TITLES[name][0], 31, INK if name == current else "#adbedc", "mm")
    page.resize((W, H), Image.Resampling.LANCZOS).save(file)


def pair(base, study_root, actors, out, takes=None, additional=(), baseline=None):
    meta = json.loads((base / "cut.json").read_bytes())
    prior = json.loads((baseline / "cut.json").read_bytes()) if baseline else None
    if prior:
        for key in ("build", "height", "rate", "shipping"):
            if prior[key] != meta[key]:
                raise ValueError("Baseline uses a different " + key)
    names, subjects = [], []
    for i, actor in enumerate(actors):
        run, key, _, sha = ready(study_root, actor)
        record = prior if i == 0 and prior else meta
        if record["actors"][run] != dict(actor=key, sha256=sha):
            raise ValueError("Package changed since recording")
        folder = study_root / "cases" / run
        name = json.loads((folder / "state.json").read_bytes())["title"]
        names.append(name)
        subjects.append((run, key))
    if prior:
        if (len(subjects) != 2 or subjects[0][1] != subjects[1][1] or
                prior["actors"][subjects[0][0]]["sha256"] == meta["actors"][subjects[1][0]]["sha256"]):
            raise ValueError("Expected two versions of the same study character")
        names = [name + ("   /   Before" if i == 0 else "   /   After") for i, name in enumerate(names)]
    sources = dict.fromkeys(meta["shots"], base)
    for other in additional:
        patch = json.loads((other / "cut.json").read_bytes())
        for k in ("actors", "build", "height", "rate"):
            if patch[k] != meta[k]:
                raise ValueError("Retake uses a different " + k)
        for name, data in patch["shots"].items():
            meta["shots"][name] = data
            meta["lenses"][name] = patch["lenses"][name]
            sources[name] = other
    fps = meta["rate"]
    height = meta["height"]
    if fps not in {24, 30, 60} or height not in {720, 900, 1080} or len(set(subjects)) != 2:
        raise ValueError("Unexpected recording")
    shots = dict.fromkeys(takes) if takes else meta["shots"]
    counts = {s: round(TAKES[s][3] * fps) for s in shots}
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        tmp = Path(tmp)
        args = ["ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "error"]
        graph, pairs = [], []
        for index, (shot, count) in enumerate(counts.items()):
            for i, (run, key) in enumerate(subjects):
                record = prior if i == 0 and prior else meta
                source = baseline if i == 0 and prior else sources[shot]
                if record["lenses"][shot] != meta["lenses"][shot]:
                    raise ValueError("Compare the same orbit and timing")
                if record["shots"][shot][run]["frames"] != count:
                    raise ValueError("Only complete recordings can be paired")
                frames = source / "Saved/Review" / shot / (key + "_drive_%05d.png")
                args += ["-framerate", str(fps), "-threads", "2", "-i", str(frames)]
                graph.append(f"[{3*index+i}:v]trim=end_frame={count},setpts=PTS-STARTPTS,"
                             f"scale=960:540:flags=lanczos,setsar=1,crop=958:540:0:0[p{index}_{i}]")
            labels = tmp / f"{shot}.png"
            overlay(labels, counts, shot, names, fps)
            args.extend(["-framerate", str(fps), "-i", str(labels)])
            graph.extend([
                f"[p{index}_0]pad=1920:860:0:112[left{index}]",
                f"[left{index}][p{index}_1]overlay=962:112:shortest=1[pair{index}]",
                f"[pair{index}][{3*index+2}:v]overlay=0:0:repeatlast=1[shot{index}]"
            ])
            pairs.append(f"[shot{index}]")
        graph.append("".join(pairs) + f"concat=n={len(pairs)}:v=1:a=0,format=yuv420p[film]")
        args += ["-filter_complex_threads", "4", "-filter_complex", ";".join(graph),
                 "-map", "[film]", "-an", "-c:v", "libx264", "-threads", "5", "-preset", "fast",
                 "-crf", "16", "-fps_mode", "passthrough", "-movflags", "+faststart", "-n", str(out)]
        subprocess.run(args, check=True)
    check = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-show_entries", "stream=width,height,nb_frames,avg_frame_rate",
        "-of", "json", str(out)]))["streams"][0]
    if ((check["width"], check["height"]) != (W,H) or int(check["nb_frames"]) != sum(counts.values())
            or check["avg_frame_rate"] != f"{fps}/1"):
        raise ValueError("Rendered length or layout differs from the Unreal source")
    print(json.dumps(dict(frames=counts, seconds=sum(counts.values())/fps, sha256=digest(out))))


if __name__ == "__main__":
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("study", type=Path)
    parser.add_argument("tag")
    parser.add_argument("actors", nargs=2)
    parser.add_argument("--shots", nargs="+", choices=tuple(TAKES))
    parser.add_argument("--retake", action="append", default=[], help="Additional run tag with matching actors and player")
    parser.add_argument("--baseline", help="Earlier run tag of the same character on this build")
    parser.add_argument("--out", default="Pair")
    opts = parser.parse_args()
    if not re.fullmatch("[a-zA-Z0-9_-]{1,40}", opts.out):
        parser.error("Use a simple tag and output stem")
    folder = directory(opts.tag)
    pair(folder, opts.study, opts.actors, folder / (opts.out + ".mp4"), opts.shots,
         [directory(tag) for tag in opts.retake], directory(opts.baseline) if opts.baseline else None)
