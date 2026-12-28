"""Rigid plate fitting for Sol's overlapping pauldrons and vambraces.

Start with the stitched TRELLIS.2 shell in the study, keep every vertex and UV,
and adapt only the two bands on the arms and shoulders. Leave the original
binding untouched. The feet, fingers and plume have separate solves.
"""

from pathlib import Path
import argparse
import shutil

import numpy as np
from pose import Actor


# The inner bronze and outer silver surfaces are about one centimetre apart.
# Euclidean neighborhoods tie the two shells together across narrow air gaps.
# Fall off over the top of the armor so the base of the helmet can turn freely.
def temper(a, spread=3.0, head=0.76, arm=0.47):
    from scipy.spatial import cKDTree

    m = a.surface()
    v = m["v"]
    anchors = a.p
    span = (
        np.linalg.norm(anchors[a.index["shoulderL"]] - anchors[a.index["shoulderR"]])
        / 44.86
    )
    h = anchors[a.index["shoulderL"], 2]

    def fade(t):
        w = np.clip(t, 0.0, 1.0)
        return w * w * (3 - 2 * w)

    whole = (
        fade((v[:, 2] - h + 23 * span) / (span * 13))
        * fade((h + 15 * span - v[:, 2]) / (span * 7))
        * fade((abs(v[:, 1]) / span - 4.0) / 5.0)
    )
    whole *= fade((39.0 - abs(v[:, 1]) / span) / 8.0)
    whole = np.minimum(1.0, whole)
    sub = np.where(whole > 0.0001)[0]
    w = np.zeros((len(v), len(a.names)))
    np.add.at(w, (np.arange(len(v))[:, None], m["joints"]), m["weights"])
    _, indices = np.unique(v.round(4), axis=0, return_index=True)
    tree = cKDTree(v[indices])
    G = tree.sparse_distance_matrix(
        cKDTree(v[sub]), max_distance=spread * span * 2.5, output_type="coo_matrix"
    ).T.tocsr()
    G.data = np.exp(-0.5 * (G.data / (spread * span)) ** 2)
    smooth = (G @ w[indices]) / G.sum(1).A
    cap = a.index["head"]
    smooth[:, a.index["chest"]] += head * smooth[:, cap]
    smooth[:, cap] *= 1.0 - head
    for joint in ["waist", "neck"]:
        smooth[:, a.index["chest"]] += head * smooth[:, a.index[joint]]
        smooth[:, a.index[joint]] *= 1.0 - head
    upper = fade((v[sub, 2] - h + 4 * span) / (span * 8))
    for side in ("R", "L"):
        q = smooth[:, a.index["shoulder" + side]] * upper * head
        smooth[:, a.index["clavicle" + side]] += q
        smooth[:, a.index["shoulder" + side]] -= q
    adjusted = w[sub] + whole[sub, None] * (smooth - w[sub])
    # Trim to four joints using a smooth suppression floor.
    j = np.argsort(-adjusted, axis=1, kind="stable")
    top = np.take_along_axis(adjusted, j[:, :5], axis=1)
    ww = top[:, :4].copy()
    ww *= fade(1.0 - top[:, 4:] / np.maximum(ww, 1.0e-8))
    assert np.all(ww.sum(1) > 1.0e-4)
    ww /= ww.sum(1, keepdims=True)
    m["joints"][sub] = j[:, :4]
    m["weights"][sub] = ww
    # Fade across the wide elbow trim. Keep the more distant gauntlet fixed.
    for side, sign in [("R", 1.0), ("L", -1.0)]:
        shoulder = a.index["shoulder" + side]
        elbow = a.index["elbow" + side]
        taper = arm * fade(
            (v[:, 1] * sign - abs(anchors[elbow, 1]) - 1.7 * span) / (5.15 * span)
        )
        taper *= fade((v[:, 2] - 118.) / 5.)
        part = m["weights"] * (m["joints"] == shoulder)
        select = np.where((part.sum(1) > 0.0) & (taper > 0.0))[0]
        real = np.zeros((len(select), len(a.names)))
        np.add.at(
            real,
            (np.arange(len(select))[:, None], m["joints"][select]),
            m["weights"][select],
        )
        move = real[:, shoulder] * taper[select]
        real[:, shoulder] -= move
        real[:, elbow] += move
        top = np.argsort(-real, axis=1)[:, :4]
        wg = np.take_along_axis(real, top, axis=1)
        m["joints"][select] = top
        m["weights"][select] = wg / wg.sum(1, keepdims=True)


def fit(base, out):
    a = Actor(base)
    if not ("knight" in a.spec.get("prompt", "").lower() and a.kind == "biped"):
        raise ValueError("This fit requires the knight")
    data = dict(np.load(base / "surface.npz"))
    prior = a.surface()
    values = {name: prior[name].copy() for name in ("joints", "weights")}
    temper(a)
    m = a.surface()
    np.testing.assert_allclose(m["weights"].sum(1), 1.0, atol=0.0001)
    assert (m["weights"] >= 0).all()
    for name in values:
        data[name] = m[name].astype(data[name].dtype)
    # Stray hip influence trapped in the armpit is also removed. Below the
    # sleeve seam every influence must remain identical.
    below = m["v"][:, 2] < 117.
    for name, old in values.items():
        np.testing.assert_array_equal(old[below], m[name][below])
    for joint in (
        "hipL",
        "hipR",
        "kneeL",
        "kneeR",
        "wristL",
        "wristR",
        "palmL",
        "palmR",
    ):
        idx = a.index[joint]

        def amount(m):
            return (m["weights"] * (m["joints"] == idx)).sum(1)

        assert np.abs(amount(values) - amount(m)).max() < 0.012, joint
    out.mkdir(parents=True, exist_ok=True)
    for name in (
        "rig.json",
        "patches.npz",
        "patches.json",
        "trim.npy",
        "undercoat.json",
    ):
        if (base / name).is_file():
            shutil.copy2(base / name, out / name)
    np.savez_compressed(out / "surface.npz", **data)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("base", type=Path)
    p.add_argument("out", type=Path)
    args = p.parse_args()
    fit(args.base, args.out)
