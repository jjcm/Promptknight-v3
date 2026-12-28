"""Pair four matched Unreal chest visits without changing perspective."""
import argparse
from dataclasses import dataclass
import hashlib
import json

import numpy as np
from PIL import Image, ImageDraw

from indoor import CONTROL, SAVED, VERSIONS, WALK, match, read
from ledge_reel import ICE, FOG, WHITE, PROOF, ground, label
from outcrop_reel import LEFT, TINTS, make, SIZE


@dataclass(frozen=True)
class Scene:
    suffix: int
    room: int
    actor: str
    heading: str
    frame: int
    before: int
    after: int


SCENES = (
    Scene(2, 757, "guest_mochi", "PAW BELL   /   CHEST ON THE BALCONY", 446, 58, 34),
    Scene(3, 429, "guest_viper", "VIPER RING   /   TURNING THE CORNER", 201, 33, 41),
    Scene(1, 22, "guest_cabinet", "PIXEL JET   /   UNDER THE AWNING", 30, 24, 34),
    Scene(4, 22, "sumi", "SUMI   /   UP TO THE LANDING", 62, 46, 31),
)


def load(scene, prefix, archive, batch):
    tag = prefix + str(scene.suffix)
    home = archive/tag
    cmd = next(line for line in (SAVED/(tag+".log")).read_text().splitlines()
               if " -NightVisit=" in line).replace('"', " ").split()
    assert all(x in cmd for x in (f"-NightVisit={scene.room}", f"-NightSkin={scene.actor}",
               "-NightFrameAudit", "-NightLenses", "-NightHz=30", "-NightFly"))
    trial = read(home)
    frames = [int(f.stem[1:]) for f in home.glob("f??????.png")]
    assert sorted(frames) == list(range(len(trial[0])-1)), tag
    reference, = archive.glob(f"{batch}[1-7]_{scene.room}_{scene.actor}")
    expected = read(reference)
    for x, y in zip(trial[:2], expected[:2], strict=True):
        assert np.array_equal(x, y), (tag, reference)
    return home, trial


def scene_frames(index, proof, prefix, quick=False):
    scene = SCENES[index]
    shots = (load(scene, "entrybefore", CONTROL, "inside15"),
             load(scene, prefix, SAVED/"Shots", "inside16"))
    match(shots[0][1], shots[1][1])
    first, last = scene.frame-scene.before, scene.frame+scene.after
    span = slice(first, last+1)
    board = Image.new("RGB", SIZE, "#0b1227")
    board.paste(ground("Stairways"))
    pen = ImageDraw.Draw(board)
    assert label(pen, 1053, 47, scene.heading, 43, WHITE, "heavy", "mm") < 993
    label(pen, 1884, 47, f"{index+1:02d}   /   {len(SCENES):02d}", 26, FOG, "bold", "rm")
    receipt = dict(actor=scene.actor, walk=scene.room, first=first, last=last,
                   hold=scene.frame, samples={})
    panels = []
    for x, ink, edition, (folder, (walk, _, fraction, flags)) in zip(LEFT, TINTS, VERSIONS, shots, strict=True):
        held = flags["includingHold"]
        plotted = np.where(held, 0., fraction)
        assert 0 <= first <= scene.frame <= last < len(walk)-1
        receipt["samples"][edition] = dict(
            positions=hashlib.sha256((folder/"walk.csv").read_bytes()).hexdigest(),
            projection=hashlib.sha256((folder/"frame.csv").read_bytes()).hexdigest(),
            atHold=float(plotted[scene.frame]), lowest=float(plotted[span].min()),
            hidden=int(held[span].sum()), outOfFrame=int(flags["outside"][span].sum()))
        pen.rounded_rectangle((x, 94, x+912, 860), 20, "#18294b")
        pen.ellipse((x+24, 119, x+37, 132), fill=ink)
        label(pen, x+51, 126, edition, 28, ink)
        label(pen, x+24, 719, "POSE IN VIEW", 24, WHITE)
        for row in (759, 794, 829):
            pen.line((x+26, row, x+886, row), fill="#364e77", width=2)
        curve = [(x+26+860*k/(last-first), 829-70*v) for k, v in enumerate(plotted[span])]
        pen.line(curve, ink, 4, joint="curve")
        panels.append((folder, x, ink, curve, held, plotted, walk[:, 10]))
    proof["clips"].append(receipt)
    assert receipt["samples"][VERSIONS[0]]["atHold"] == 0
    assert receipt["samples"][VERSIONS[1]]["lowest"] > 0
    label(pen, 37, 894, "1,024 projected surface points per frame    /    Hidden poses count as zero", 23, FOG, "regular")
    for i in range(first, last+1):
        hold = i == scene.frame
        if quick and not hold:
            continue
        page = board.copy()
        pen = ImageDraw.Draw(page)
        for folder, x, ink, curve, held, plotted, opened in panels:
            with Image.open(folder/f"f{i:06d}.png") as image:
                assert image.size == (1152, 648)
                page.paste(image.convert("RGB").resize((912, 513), Image.Resampling.LANCZOS), (x, 158))
            state = "Hidden" if held[i] else "Out of frame" if not plotted[i] else "Chest opened" if opened[i] else "Approaching"
            label(pen, x+888, 126, state, 23, WHITE, "regular", "rm")
            label(pen, x+886, 717, f"{plotted[i]*100:.1f}%", 42, ink, "heavy", "rm")
            u, y = curve[i-first]
            pen.line((u, 754, u, 839), fill=WHITE, width=2)
            pen.ellipse((u-7, y-7, u+7, y+7), fill=ink, outline=WHITE, width=2)
        suffix = "Hold" if hold else "Half speed"
        label(pen, 1884, 894, f"{suffix}    /    30 Hz    /    Frame {i}", 23, ICE, "bold", "rm")
        yield page, 29 if hold else 2


if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("--prefix", default="entryafter")
    args.add_argument("--preview", type=int, choices=range(len(SCENES)))
    opt = args.parse_args()
    record = dict(versions=VERSIONS, frameRate=30, sameFields=WALK.split(",")[:11], clips=[])
    if opt.preview is not None:
        img, _ = next(scene_frames(opt.preview, record, opt.prefix, True))
        img.save(SAVED/"QA"/f"stairs{opt.preview}.png")
    else:
        dest = PROOF/"Lookouts/Stairways.mp4"
        make(dest, lambda i: scene_frames(i, record, opt.prefix), len(SCENES))
        record["movie"] = hashlib.sha256(dest.read_bytes()).hexdigest()
        dest.with_suffix(".json").write_text(json.dumps(record, indent=2, allow_nan=False)+"\n")
