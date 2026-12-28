"""Intersect the final skinned surfaces on each ledge in the Unreal capture.

Select triangles whose three corners have a dominant influence in the same
region. Palms include their wrists and digit chains. The torso includes the
waist, chest, pelvis, neck and clavicles. These regions never share a face.
Each output is a length in centimetres along a crossing, not an estimate
of penetration depth. Fully enclosed surfaces and coplanar contact give
no crossing. Use this with contact traces and the matched views.
"""

import ctypes as ct
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from argparse import ArgumentParser
from functools import lru_cache
from pathlib import Path

import numpy as np
from skin_motion import SAVED, Skin


@lru_cache
def kernel():
    src = Path(__file__).with_suffix(".cpp")
    key = hashlib.sha256(src.read_bytes()+src.with_name("surface_cut.h").read_bytes()).hexdigest()[:18]
    dylib = SAVED / (
        "gloves-" + key + (".dylib" if sys.platform == "darwin" else ".so")
    )
    if not dylib.exists():
        SAVED.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=SAVED) as temp:
            path = Path(temp) / dylib.name
            subprocess.run(
                [
                    "c++",
                    "-O3",
                    "-std=c++17",
                    "-fPIC",
                    "-shared",
                    "-Wall",
                    "-Wextra",
                    "-Werror",
                    str(src),
                    "-o",
                    str(path),
                ],
                check=True,
            )
            os.replace(path, dylib)
    f = ct.CDLL(str(dylib)).intersectHands
    i, p = ct.c_int, ct.c_void_p
    f.argtypes = [i, i, i, p, p, p, p, p, i, p, i, p, i, p, p]
    f.restype = None
    return f


def calculate(points, links, weights, spin, off, core, left, right):
    p = np.ascontiguousarray(points, dtype=np.float64)
    j = np.ascontiguousarray(links, dtype=np.uint8)
    w = np.ascontiguousarray(weights, dtype=np.float64)
    q = np.ascontiguousarray(spin, dtype=np.float64)
    d = np.ascontiguousarray(off, dtype=np.float64)
    a, b, c = [np.ascontiguousarray(f, dtype=np.int32) for f in (core, left, right)]
    n, bones = q.shape[:2]
    assert q.shape == (n, bones, 3, 3) and d.shape == (n, bones, 3)
    assert (
        p.shape == (len(p), 3) and j.shape == w.shape == (len(p), 4) and j.max() < bones
    )
    assert all(
        f.shape == (len(f), 3) and f.min() >= 0 and f.max() < len(p) for f in (a, b, c)
    )
    output = np.zeros((n, 2), dtype=np.float64)
    kernel()(
        n,
        bones,
        len(p),
        p.ctypes.data,
        j.ctypes.data,
        w.ctypes.data,
        q.ctypes.data,
        d.ctypes.data,
        len(a),
        a.ctypes.data,
        len(b),
        b.ctypes.data,
        len(c),
        c.ctypes.data,
        output.ctypes.data,
    )
    assert np.isfinite(output).all()
    return output


def self_test():
    # The transverse face cuts a segment of length two in both windings.
    # The other hand shares a tangent edge, then both move away.
    p = np.array(
        [
            [-4, -4, 0],
            [4, -4, 0],
            [0, 5, 0],
            [-2, 0, -1],
            [2, 0, -1],
            [0, 0, 1],
            [0, 0, 0],
            [1, 0, 0],
            [0, 1, 1],
        ]
    )
    j = np.zeros((len(p), 4), np.uint8)
    j[3:, 0] = 1
    w = np.zeros_like(j, dtype=float)
    w[:, 0] = 1
    q = np.tile(np.eye(3), (2, 2, 1, 1))
    offs = np.zeros((2, 2, 3))
    offs[1, 1, 2] = 4
    for body in ([0, 1, 2], [1, 0, 2]):
        out = calculate(p, j, w, q, offs, [body], [[3, 4, 5]], [[6, 7, 8]])
        assert np.allclose(out, [[2, 0], [0, 0]], atol=1e-8), out


def regions(s):
    labels = np.zeros(len(s.bones), dtype=int)
    for i, name in enumerate(s.bones):
        if name in ("pelvis", "waist", "chest", "neck", "clavicleL", "clavicleR"):
            labels[i] = 1
        elif name in ("wristL", "wristR"):
            labels[i] = 2 if name.endswith("L") else 3
        elif s.parent[i] >= 0 and labels[s.parent[i]] >= 2:
            labels[i] = labels[s.parent[i]]
    vertex = labels[s.links[np.arange(len(s.p)), s.weights.argmax(axis=1)]]
    groups = vertex[s.tri]
    return [s.tri[np.all(groups == i, axis=1)] for i in (1, 2, 3)]


def measure(tag, key, start, end):
    s = Skin(tag, key)
    ids = np.flatnonzero(
        (s.test >= 6) & (s.test <= 8) & (s.phase >= start) & (s.phase <= end)
    )
    assert set(s.test[ids]) == {6, 7, 8}
    faces = regions(s)
    values = calculate(s.p, s.links, s.weights, s.spin[ids], s.off[ids], *faces)
    i, j = map(int, np.unravel_index(np.argmax(values), values.shape))
    return {
        "key": key,
        "faces": list(map(len, faces)),
        "hands": int(values.size),
        "over_one": int((values > 1.0).sum()),
        "peak_cm": round(float(values[i, j]), 3),
        "mean_cm": round(float(values.mean()), 5),
        "test": int(s.test[ids[i]]),
        "frame": int(s.index[ids[i]]),
        "phase": round(float(s.phase[ids[i]]), 4),
        "side": "LR"[j],
        "events": [
            [
                int(s.test[idx]),
                int(s.index[idx]),
                round(float(s.phase[idx]), 5),
                *np.round(values[m], 3),
            ]
            for m, idx in enumerate(ids)
            if max(values[m]) > 0.001
        ],
    }


def report(tag, keys, start, end):
    items = [measure(tag, k, start, end) for k in keys]
    n = sum(i["hands"] for i in items)
    return {
        "source": tag,
        "phase": [start, end],
        "hands": n,
        "over_one": sum(i["over_one"] for i in items),
        "peak_cm": max(i["peak_cm"] for i in items),
        "mean_cm": round(sum(i["mean_cm"] * i["hands"] for i in items) / n, 5),
        "items": items,
    }


def main():
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("tag", nargs="+")
    cli.add_argument("--keys", nargs="+")
    cli.add_argument("--start", type=float, default=0.16)
    cli.add_argument("--end", type=float, default=0.42)
    cli.add_argument("--out", type=Path)
    args = cli.parse_args()
    self_test()
    result = []
    for tag in args.tag:
        keys = args.keys or sorted(
            p.stem
            for p in (SAVED / tag).glob("*.nsb")
            if "wristL" in Skin(tag, p.stem).bones
        )
        r = report(tag, keys, args.start, args.end)
        result.append(r)
        print(
            tag,
            r["over_one"],
            r["hands"],
            r["peak_cm"],
            r["mean_cm"],
            " ".join(
                i["key"].replace("guest_", "") + "=" + str(i["over_one"])
                for i in r["items"]
                if i["over_one"]
            ),
            flush=True,
        )
    if args.out:
        args.out.write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    main()
