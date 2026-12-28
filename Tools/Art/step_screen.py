"""Label synchronized Unreal footage. The poses and camera are unchanged."""
import json
import argparse
import subprocess
import re

from PIL import Image, ImageDraw
from ledge_reel import ground, label, WHITE, ICE, TINT, FOG
from step_preview import CUTS, DEST, QA, ROOT, digest, stage

SHOTS = [
    ("Idle", "idle"),
    ("Sprint", "sprint"),
    ("Hammer slide", "skid"),
    ("Wall pull", "clamber"),
    ("Hammer swing", "swing"),
    ("Rifle aim", "rifle"),
    ("SMG reload", "reload_smg"),
    ("Glide", "glide"),
    ("Steering", "steer"),
    ("Victory", "win"),
]
HEIGHT = 216


def probe(file, dims):
    meta = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-show_streams", "-select_streams", "v:0",
        "-of", "json", str(file)
    ]))["streams"][0]
    assert int(meta["nb_frames"]) == sum(s[1] for s in CUTS)
    assert meta["r_frame_rate"] == "60/1" and (meta["width"], meta["height"]) == dims


def ribbon(title, i, record, character, headings=None):
    canvas = Image.new("RGB", (1920, HEIGHT), "#0d172e")
    canvas.paste(ground(character.upper()).crop((0, 0, 1920, 96)))
    d = ImageDraw.Draw(canvas)
    label(d, 960, 44, title.upper(), 54, WHITE, "heavy", "mm")
    label(d, 1876, 45, f"IN UNREAL     /     {i + 1:02d}  OF  10", 25, FOG, "bold", "rm")
    for start, heading, color, key in (
        (0, "FOUR STEPS", ICE, "original"),
        (960, "TWO STEPS", TINT, "trial"),
    ):
        if headings:
            heading = headings[key]
        d.rectangle((start, 96, start + 959, 100), fill=color)
        label(d, start + 44, 154, heading, 47, color, "heavy")
        what = "the selected retake" if "_v" in record[key]["selected"] else "the source film"
        label(d, start + 914, 158, f"{record[key]['seconds']:.1f} s to render {what}",
              26, WHITE, "regular", "rm")
    return canvas.tobytes()


def run(study, trial, label, films):
    path = QA / f"Steps{study:02d}"
    before, after = stage(label, trial, False, path)
    data = json.loads((path / "result.json").read_bytes())
    actor = data["actor"]
    rig = json.loads((path / trial / "Export" / (actor + ".json")).read_bytes())
    rows = {name: {"original": record, "trial": after[name]}
            for name, record in before.items()}
    stages = list(zip((label + "four", label + "two"), films, strict=True))
    output = DEST if study == 5 else DEST / actor
    render_pair(stages, output, actor, rig, rows)


def render_pair(stages, output, actor, rig, rows, headings=None):
    output.mkdir(parents=True, exist_ok=True)
    sources = []
    for cache, name in stages:
        root = QA / cache
        source = root / (name + ".mp4")
        probe(source, (1536, 864))
        capture = ROOT / "Saved/Plates" / name
        log = (capture / "take.log").read_text(errors="replace")
        assert f"Dressed {actor} with {rig['bones']} bones, 51 tracks" in log
        assert not re.search(r"LogTemp: Error:|Fatal error|No motion in", log)
        lines = (capture / "cues.txt").read_text().splitlines()
        assert all(v.split()[0] == actor for v in lines)
        assert [v.split()[1] for v in lines if int(v.split()[-1]) >= 0] == [
            s[0] for s in CUTS for _ in range(s[1])]
        if sources:
            assert lines == expected
        expected = lines
        sources.append(source)
    film = output / "Runtime.mp4"
    draft = film.with_suffix(".part.mp4")
    cmd = [
        "ffmpeg", "-v", "error", "-y", "-xerror", "-threads", "3", "-i", sources[0],
        "-threads", "3", "-i", sources[1], "-f", "rawvideo", "-s", "1920x216",
        "-pix_fmt", "rgb24", "-r", "60", "-i", "pipe:0", "-filter_complex_threads", "4",
        "-filter_complex",
        "[0:v]crop=960:864:288:0[a];[1:v]crop=960:864:288:0[b];"
        "[a][b]hstack=2,drawbox=x=957:y=0:w=6:h=864:t=fill:c=0x0d172e[mid];"
        "[2:v]format=yuv420p,split[txt][cap];"
        "[txt]crop=1920:96:0:0[head];[cap]crop=1920:120:0:96[foot];"
        "[head][mid][foot]vstack=inputs=3:shortest=1,format=yuv420p",
        "-c:v", "libx264", "-preset", "fast", "-threads", "8", "-crf", "16",
        "-g", "30", "-an", "-movflags", "+faststart", draft
    ]
    reels = []
    at = 0
    with subprocess.Popen(cmd, stdin=subprocess.PIPE) as render:
        for i, ((title, name), cut) in enumerate(zip(SHOTS, CUTS, strict=True)):
            payload = ribbon(title, i, rows[name], rig["title"], headings)
            for _ in range(cut[1]):
                render.stdin.write(payload)
            actual = {k: {f: x[f] for f in ("movie","selected","seconds")} for k, x in rows[name].items()}
            reels.append(dict(title=title, take=name, start=at, length=cut[1], sources=actual))
            at += cut[1]
        render.stdin.close()
        assert render.wait() == 0
    probe(draft, (1920, 1080))
    draft.replace(film)
    proof = dict(frames=at, fps=60, sequence=reels, film=digest(film),
                 builds=[digest(QA / cache / "Skins" / (actor + ".pns")) for cache, _ in stages],
                 inputs=[digest(s) for s in sources], notes="One Unreal build. Same artist camera, shot order and clock. Center crops at original scale. No retiming.")
    (output / "Runtime.json").write_text(json.dumps(proof, indent=2) + "\n")
    print("Verified", film.name, at, "frames")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--study", type=int, default=5)
    p.add_argument("--trial", default="review04")
    p.add_argument("--label", default="takea")
    p.add_argument("--films", nargs=2, default=["eyehare02","eyehare03"])
    args = p.parse_args()
    run(args.study, args.trial, args.label, args.films)
