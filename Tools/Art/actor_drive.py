"""Compare the exact matrices of the same rehearsal on two Unreal builds.

Use with -NightDriveTrace, after identifying a visual mismatch in the
synthetic cross-play reel. Keep the packages and traces in Saved. Output
only aggregate distances and frame indices for the selected actions.
"""
from argparse import ArgumentParser
import json
from pathlib import Path
import re
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from actor_crossplay import SHOTS
from skin_motion import Skin, norm


def compare(a, b, shot):
    scenario, gun, start, frames, *_ = SHOTS[shot]
    if scenario > 7:
        raise ValueError("Drive trace supports weapon rehearsals only")
    if a.bones != b.bones or a.parent != b.parent or not all(
            np.array_equal(getattr(a, k), getattr(b, k)) for k in
            ("rest", "p", "links", "weights", "tri", "index", "rate", "test")):
        raise ValueError("Mismatched rig, mesh, weapon or sample times")
    for s in (a, b):
        if (s.frames != frames or not np.all(s.test == gun) or not np.all(s.rate == 30)
                or not np.allclose(s.phase, start + np.arange(frames) / 30., atol=1e-5, rtol=0)):
            raise ValueError(f"Not the {shot} cross-play rehearsal")
    # Pin checks in Skin verify the independent replay of game transforms.
    # Sample every vertex for this comparison, including the cuff blends.
    ids = np.arange(len(a.p))
    surface = []
    for i in range(0, frames, 4):
        t = slice(i, i+4)
        d = norm(a.points(ids, t) - b.points(ids, t))
        surface.extend(d.max(axis=1))
    joint = norm(a.at - b.at)
    cosine = ((a.spin*b.spin).sum(axis=(2, 3))-1.)*.5
    angle = np.degrees(np.arccos(np.clip(cosine, -1., 1.)))
    i, j = np.unravel_index(np.argmax(joint), joint.shape)
    return dict(frames=frames, vertices=len(ids),
                gun_cm=round(float(norm(a.lip-b.lip).max()), 6),
                joint_cm=round(float(joint[i,j]), 6),
                joint_deg=round(float(angle.max()), 5),
                vertex_cm=round(float(max(surface)), 6),
                peak_frame=int(np.argmax(surface)),
                frames_above_mm=int((np.array(surface) > .1).sum()),
                peak_joint=a.bones[j],
                pin_error_cm=round(max(a.delta, b.delta), 6))


def run(cast, role, tests):
    options = json.loads((cast / 'cast.json').read_bytes())
    key = options[role]['key']
    if not __debug__ or not re.fullmatch('p[0-9a-f]{32}', key):
        raise ValueError("Expected a synthetic cast key and enabled validation")
    result = {}
    for shot, first, second in tests:
        if (shot not in SHOTS or shot in result or first == second or
                any(not re.fullmatch('[A-Za-z0-9_-]+', tag) for tag in (first,second))):
            raise ValueError("Expected a new shot and two different local trace names")
        result[shot] = compare(Skin(first, key), Skin(second, key), shot)
    return result


if __name__ == '__main__':
    p = ArgumentParser(description=__doc__)
    p.add_argument("cast", type=Path)
    p.add_argument("role")
    p.add_argument("--compare", action="append", nargs=3, required=True,
                   metavar=("SHOT", "MAC", "LINUX"))
    args = p.parse_args()
    results = run(args.cast, args.role, args.compare)
    print(json.dumps(results, indent=2, allow_nan=False))
    if any(s['frames_above_mm'] or s['gun_cm'] > .1 or s['joint_cm'] > .1 for s in results.values()):
        raise SystemExit(1)
