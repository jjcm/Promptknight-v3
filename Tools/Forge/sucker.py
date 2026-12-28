"""Localize skin weights to the bend on a grasping octopus arm.

The broadly feathered base weights let link six rotate vertices well past
the next two joints. This couples aiming pitch to the inside of the curl.
Fade these distant influences across the last straight stretch of arm and
give them back to the two adjacent links, keeping the outer tip free.
"""

from pathlib import Path
import numpy as np
import argparse, shutil
from pose import Actor


def localize(a, gain=1.0):
    m = a.surface()
    j = m["joints"]
    w = m["weights"]
    change = []
    if not 0.0 <= gain <= 1.0:
        raise ValueError("Pad correction outside [0,1]")
    for arm in a.aux["gripArms"]:
        chain = [a.index["t%d_%d" % (arm, i)] for i in range(10)]
        base = chain[7]
        next_tip = chain[8]
        candidates = np.isin(j, [base, next_tip]).any(axis=1)
        pos = np.flatnonzero(candidates)
        bones = j[pos]
        weights = w[pos].copy()
        proximal = np.isin(bones, chain[:7])
        distal = np.isin(bones, chain[7:])
        before = (weights * proximal).sum(1)
        q = a.p[base]
        radius = np.linalg.norm(a.p[next_tip] - q)
        axis = (a.p[next_tip] - q) / radius
        arc = (m["v"][pos] - q) @ axis / radius
        fade = np.clip((arc + 0.75) / 1.07, 0.0, 1.0)
        fade *= fade * (3.0 - 2.0 * fade)
        strength = gain * fade * np.clip((weights * distal).sum(1) / 0.53, 0.0, 1.0)
        pad = distal * weights
        add = (strength * before) / np.maximum(1.0e-7, pad.sum(1))
        weights += pad * add[:, None] - weights * proximal * strength[:, None]
        order = np.argsort(-weights, axis=1, kind="stable")
        j[pos] = np.take_along_axis(bones, order, axis=1)
        w[pos] = np.take_along_axis(weights, order, axis=1)
        change.append(int(np.count_nonzero(strength * before > 0.001)))
    assert np.isfinite(w).all() and w.min() >= 0
    np.testing.assert_allclose(w.sum(1), 1.0, atol=1e-4)
    return change


def edition(src, target, gain):
    a = Actor(src)
    assert a.kind == "radial"
    changed = localize(a, gain)
    target.mkdir(exist_ok=True, parents=True)
    data = dict(np.load(src / "surface.npz"))
    import distal
    repaired = distal.follow(a, a.surface())
    keys = ("joints", "weights", "v", "n", "tan") if repaired else ("joints", "weights")
    data.update({k: a.surface()[k] for k in keys})
    for key in (
        "rig.json",
        "undercoat.json",
        "patches.npz",
        "patches.json",
        "trim.npy",
    ):
        if src.resolve() != target.resolve() and (src / key).is_file():
            shutil.copyfile(src / key, target / key)
    tmp = target / ".grip.tmp.npz"
    np.savez_compressed(tmp, **data)
    tmp.replace(target / "surface.npz")
    for cache in ("anchors.npz", "body.bin", "body.version"):
        (target / cache).unlink(missing_ok=True)
    print(target, gain, changed)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("src", type=Path)
    p.add_argument("target", type=Path)
    p.add_argument("--gain", type=float, default=1.0)
    edition(**vars(p.parse_args()))
