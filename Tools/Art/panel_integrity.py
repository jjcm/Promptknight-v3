"""Validate raw UE panel geometry captured with -NightModelTrace before upload.

Scan every painted and cloth section written by NightModelTrace::Save.
Reef-mesh triangle checks are performed in the stored local float32 geometry.
This does not measure the baked instanced foliage, lighting or skeletal meshes.
"""

import argparse
import json
import re
from pathlib import Path

import numpy as np
from edge_lighting import chunks, norm

ROOT = Path(__file__).resolve().parents[2]
SAVED = ROOT / "Saved"
AREA2 = 1.0e-4
EPS = 0.01


def scan(tag):
    log = (SAVED / f"{tag}.log").read_text()
    measurement = re.search(
        rf"Night model study {re.escape(tag)}, (\d+) vertices, (\d+) triangles, (\d+) panels",
        log,
    )
    assert measurement and "-NightGeometry" in log
    vertices = triangles = zeros = short = bad = 0
    failing = []
    catalog = {}
    for panel, layer, role, origin, v, f in chunks(tag):
        assert np.isfinite(origin).all()
        key = (panel, layer)
        assert key not in catalog
        catalog[key] = role
        vertices += len(v)
        triangles += len(f)
        a, b, c = v[f, :3].transpose((1, 0, 2))
        twice = norm(np.cross(a - b, c - b))
        length = norm(v[:, 3:6])
        assert np.isfinite(twice).all() and np.isfinite(length).all()
        collapsed = int(np.count_nonzero(twice == 0.0))
        tiny = int(np.count_nonzero(twice < AREA2))
        skewed = int(np.count_nonzero(np.abs(length - 1.0) > EPS))
        zeros += collapsed
        short += tiny
        bad += skewed
        if tiny or skewed:
            failing.append(
                {
                    "panel": panel,
                    "layer": layer,
                    "zeroArea": collapsed,
                    "nearZeroIncludingZero": tiny,
                    "invalidNormals": skewed,
                }
            )
    assert (vertices, triangles) == tuple(map(int, measurement.groups()[:2]))
    return {
        "tag": tag,
        "totalPanelSlots": int(measurement[3]),
        "sections": len(catalog),
        "panelsWithGeometry": len({p for p, _ in catalog}),
        "vertices": vertices,
        "triangles": triangles,
        "zeroArea": zeros,
        "nearZeroIncludingZero": short,
        "invalidNormals": bad,
        "failures": failing,
    }, catalog


def compare(old, new):
    before, keys = scan(old)
    after, remaining = scan(new)
    assert before["totalPanelSlots"] == after["totalPanelSlots"]
    assert keys == remaining, "Panel membership, layers or material roles changed"
    return {
        "capture": "Raw Unreal NightModelTrace, local float32 positions, every populated paint or cloth section before upload. Baked scenery, character rigs and lighting are separate tests.",
        "checks": "Finite positions, normals, paint and UVs, valid indices and matching panel IDs, layers and roles. Normal magnitude within 0.01 of 1.0. The near-zero count includes zero area.",
        "minimumFaceAreaCm2": AREA2 / 2,
        "normalLengthTolerance": EPS,
        "matchingSections": len(keys),
        "changeInTrianglesPercent": round(
            100 * (after["triangles"] / before["triangles"] - 1), 3
        ),
        "before": before,
        "after": after,
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline")
    parser.add_argument("current")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    result = compare(args.baseline, args.current)
    for key in ("before", "after"):
        print(key, {k: v for k, v in result[key].items() if k != "failures"})
    if result["after"]["failures"]:
        print(result["after"]["failures"][:10])
        raise SystemExit(1)
    if args.out:
        args.out.write_text(json.dumps(result, indent=2) + "\n")
