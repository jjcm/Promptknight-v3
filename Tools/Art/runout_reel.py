"""The split view uses the original Unreal frames, even when the wearer disappears."""
import argparse

import numpy as np

from bank_camera import FIELDS, SAVED, measure, read
from outcrop_reel import Shot, backdrop, still, make, PROOF
from runout import OLD

SHOTS = (
    Shot("OCTOPUS   /   THE LAST SLIDE FRAME", "r054f06", 30, "eyeold01", "01", 148),
    Shot("CRAB   /   CLEARING THE ROCK", "r067f38", 30, "eyeold02", "02", 264),
    Shot("SERPENT   /   THE TIGHTEST VIEW", "r090f20", 30, "eyeold03", "03", 266),
)


def record(shot, root, tag, batch):
    folder = root / "Shots" / tag
    data, _, _ = measure(folder, "travel", shot.hz)
    log = (SAVED / (tag + ".log")).read_text()
    assert all(word in log for word in (
        "-NightTravel=" + shot.route + " ", "-NightTravelPlan=rimgrade01", "-NightSled",
        "-NightHz=30", "-NightFrameAudit", "-NightSlidePitch=-6", "-NightSlopeAudit"))
    sight = read(folder / "Sight/travel.csv")
    if batch:
        expected = root / "Shots" / batch
        for path, actual in ((expected, data), (expected / "Sight", sight)):
            reference = read(path / (shot.route + ".csv"))
            for field in actual:
                assert np.array_equal(reference[field], actual[field]), (batch, tag, field)
    fraction = np.where(data["hidden"], 0., sight["inside"] / sight["total"])
    return folder, data, fraction


def render(index, prefix="crag", batch="allrim21a", preview=False):
    shot = SHOTS[index]
    a = record(shot, OLD, shot.old, "rigrim00")
    b = record(shot, SAVED, prefix + shot.new, batch)
    for k in FIELDS:
        assert np.array_equal(a[1][k], b[1][k]), (shot.route, k)
    stop = np.flatnonzero(b[1]["slide"] >= 0)[-1]
    assert not np.any(b[1]["hidden"])
    if index == 0:
        assert a[1]["hidden"][shot.impact] and stop == shot.impact
    if index == 1:
        assert a[2][shot.impact] == a[2][stop:].min()
    if index == 2:
        assert b[2][shot.impact] == b[2][stop:].min()
    first = int(stop) - 24
    last = int(stop) + 65
    template = backdrop(shot, index, (a, b), first, last, versions=("0.3.14", "0.3.15"),
                        caption="FRAMING AT 83°")
    for i in range(first, last + 1):
        pause = i == shot.impact
        if preview and not pause:
            continue
        yield still(template, shot, (a, b), first, last, i, pause), 30 if pause else 2


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preview", type=int, choices=(0, 1, 2))
    parser.add_argument("--prefix", default="crag")
    parser.add_argument("--batch", default="allrim21a")
    args = parser.parse_args()
    if args.preview is not None:
        image, _ = next(render(args.preview, args.prefix, args.batch, True))
        image.save(SAVED / f"runout{args.preview}.png")
    else:
        make(PROOF / "Hills/Snowcap/Runout.mp4", lambda n: render(n, args.prefix, args.batch), len(SHOTS))
