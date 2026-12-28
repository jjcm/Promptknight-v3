"""Summarize the camera and prop sweep, with optional stance and skin breakdowns."""
from pathlib import Path
import argparse
import csv
import json
from collections import defaultdict
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('sweeps',nargs='+')
parser.add_argument('--by',default='skin')
parser.add_argument('--only',nargs='+')
parser.add_argument('--publish',action='store_true')
args=parser.parse_args()
groups=defaultdict(list)
all_rows=[]
for tag in args.sweeps:
    for row in csv.DictReader((ROOT/'Saved'/f'{tag}.csv').open()):
        if args.only and row['skin'] not in args.only:
            continue
        group='.'.join(row[k] for k in args.by.split(','))
        groups[group].append(row)
        all_rows.append(row)

def stats(rows):
    def col(k):
        return np.array([float(r[k]) for r in rows])
    body,prop=col('body'),col('prop')
    delta=np.maximum(col('body_need'),col('prop_need'))-col('side')
    def mins(x):
        return list(map(float,np.round(np.percentile(x,[0,1,50]),2)))
    return dict(frames=len(rows),intersections=int(sum(col('contact'))),body_deg=mins(body),
                prop_deg=mins(prop),within_one_degree=int((np.minimum(body,prop)<1).sum()),
                within_three_degrees=int((np.minimum(body,prop)<3).sum()),
                peak_extra_offset_cm=round(float(delta.max()),2))

def printrow(k,rows):
    d=stats(rows)
    r=rows[0]
    def fmt(key):
        return ' '.join(f'{n:5.2f}' for n in d[key])
    print(f"{k:20s} {float(r['x']):3.0f} {float(r['y']):3.0f} {float(r['z']):3.0f} {d['intersections']:4}  {fmt('body_deg')}  {fmt('prop_deg')} {d['within_one_degree']:4} {d['within_three_degrees']:4} {d['peak_extra_offset_cm']:6.1f}")

print("group                  X   Y   Z hits   min    p1   p50   gun    p1   p50   <1   <3  extra")
for k,v in groups.items():
    printrow(k,v)
printrow("all",all_rows)

if args.publish:
    assert args.by=='skin' and not args.only
    out=dict(method="Unreal player camera and skeleton at 60 Hz on flat ground, unoccluded by level geometry. Exact ray against the fully skinned body, angular clearance to vertices and weapon hull samples. Zoomed sniper hides the character and is excluded.",
             rows="Standing, crouching, walking forward, right, left and crouching left. Five weapons at hip, four in aim. Pitch from -82 to 72 degrees at 10 stops. Five frames around firing.",
             percentiles=[0,1,50],summary=stats(all_rows),actors={k:stats(v) for k,v in groups.items()})
    for k,v in groups.items():
        assert len({(r['pitch'],r['gun'],r['stance'],r['zoom'],r['tick']) for r in v})==len(v)==2700,k
    assert not out['summary']['intersections'] and not out['summary']['within_one_degree']
    (ROOT/'Proof/Validation/Sights.json').write_text(json.dumps(out,indent=2)+'\n')
