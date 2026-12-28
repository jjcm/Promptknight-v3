"""Measure held weapons across all twelve live-motion challenges on a synthetic rig."""
from argparse import ArgumentParser
import csv
import itertools
import json
from pathlib import Path
import re
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from actor_crossplay import file_hash

RATES = (24, 30, 45, 60, 90, 120)


def read(folder, item, challenge, test, profiles):
    key = item["key"]
    qa = folder / "Saved/QA"
    if file_hash(qa / "stage/Skins" / (key+".pns")) != item["sha"]:
        raise ValueError("Rebuild the test from the same synthetic package")
    text = (folder/"fit.log").read_text(errors="replace")
    if not all(s in text for s in ("Night check completed OK", "-NightSweepHz", "-Night"+challenge,
                                  "-Night"+("Contact" if test=="touch" else "Tailor"))):
        raise ValueError("Incomplete check or wrong action")
    with (qa.parent/"fit.csv").open() as f:
        rows = [r for r in csv.DictReader(f) if r["skin"]==key]
    tests = set(itertools.product(RATES, profiles, range(5)))
    complete = {(int(r['hz']), int(r['profile']), int(r['weapon'])) for r in rows
                if int(r['frames'])==12*int(r['hz']) and float(r['grip_max_cm']) < .01}
    if complete != tests or len(rows) != len(tests):
        raise ValueError("Incomplete rate/weapon coverage or missed target")
    columns = ['hz','profile','gun','frame','visible','scale']
    columns += ['lower_cm'] if test=="hull" else ['release','hand','count','min_cm','touch_cm2']
    with (qa / f'fit-{key}-{test}.csv').open() as stream:
        names = next(stream).strip().split(',')
        data = np.loadtxt(stream, delimiter=',', usecols=[names.index(c) for c in columns])
    if not np.isfinite(data).all() or set(map(tuple,np.unique(data[:,:3],axis=0))) != tests:
        raise ValueError("Missing or invalid weapon samples")
    return data, sum(int(r["frames"]) for r in rows)


def take(item, challenge, hull, touch):
    profiles = range(8) if challenge=="Matrix" else range(8,12)
    body, n = read(hull, item, challenge, "hull", profiles)
    hands, m = read(touch, item, challenge, "touch", profiles)
    # The two native probes print scale at five and four places respectively.
    if (m!=n or len(hands)!=2*len(body) or (hands[:,7]!=np.arange(len(hands))%2).any() or
            not np.array_equal(hands[::2,:7], hands[1::2,:7]) or
            not np.allclose(body[:,:6], hands[::2,:6], rtol=0, atol=.0000551)):
        raise ValueError("Contact passes sampled different poses")
    if ((body[:,4]<0) | (body[:,4]>4) | (body[:,5]<=0) | (body[:,3]<0) |
            (body[:,3]>=12*body[:,0])).any() or (hands[:,8]<=0).any():
        raise ValueError("Invalid frame, scale, weapon or hand")
    if len(np.unique(body[:,:4],axis=0))!=len(body):
        raise ValueError("Duplicate rehearsal frame")
    return body,hands[::2],hands[1::2],n


def contact(values):
    return dict(samples=len(values), separated=int((values[:,9]>.70).sum()),
                no_touch=int((values[:,10]==0).sum()), over_1cm=int((values[:,9]<-1).sum()),
                deepest_cm=round(float(max(0,-values[:,9].min())),4),
                farthest_cm=round(float(max(0,values[:,9].max())),4),
                median_area_cm2=round(float(np.median(values[:,10])),2))


def summarize(cast, role, passes):
    item = json.loads((cast/"cast.json").read_bytes())[role]
    if not re.fullmatch("p[0-9a-f]{32}", item['key']):
        raise ValueError("Select a synthetic case")
    rows = [take(item, name, *folders) for name,folders in zip(("Matrix","Stress"),passes,strict=True)]
    body, right, left = (np.concatenate([r[i] for r in rows]) for i in range(3))
    visible = body[:,4].astype(int)
    # Exclude the dissolve, but score both sides of a full-size gun swap
    # against the currently drawn weapon, including its moving parts.
    size = np.array([body[visible==k,5].max() for k in range(5)])
    held = body[:,5] > .992*size[visible]
    result = dict(hz=RATES, seconds_per_pass=12, scenarios=12, frames=sum(r[3] for r in rows))
    for name, mask in [('pistol',visible==0), ('two_handed',visible>0)]:
        selected = mask & held
        hull = body[selected,6]
        result[name] = dict(trigger=contact(right[selected]),support=contact(left[selected & (left[:,6]<.012)]),
                            body_over_1cm=int((hull<-1.).sum()),body_deepest_cm=round(float(max(0,-hull.min())),4))
    return result


def fit_passed(result):
    for name in ("pistol", "two_handed"):
        entry = result[name]
        if entry["body_over_1cm"]:
            return False
        for hand in ("trigger", "support"):
            contact = entry[hand]
            if not contact["samples"] or any(contact[k] for k in ("separated", "no_touch", "over_1cm")):
                return False
    return True


if __name__ == "__main__":
    ap = ArgumentParser(description=__doc__)
    ap.add_argument("cast",type=Path)
    ap.add_argument("role")
    ap.add_argument("--require-fit", action="store_true",
                    help="Require both hands on held weapons and no penetration deeper than 1 cm")
    for name in ("matrix","stress"):
        ap.add_argument("--"+name, nargs=2, metavar=("HULL","HANDS"), type=Path, required=True)
    args = ap.parse_args()
    result = summarize(args.cast, args.role, [args.matrix, args.stress])
    print(json.dumps(result, indent=2, allow_nan=False))
    if args.require_fit and not fit_passed(result):
        raise SystemExit(1)
