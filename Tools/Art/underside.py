"""Measure support of the actual skinned underside against the island."""
import argparse
import csv
import json
from collections import defaultdict
from pathlib import Path
import re

import numpy as np

from measure import ROOT, REPORTS, digest


def study(run):
    source=ROOT/'Saved'/(run+'.csv')
    log=source.with_suffix('.log').read_text(errors='replace')
    lanes,samples,hills=map(int,re.search(r'Night grade (\d+) lanes, (\d+) samples, (\d+) on slopes',log).groups())
    data=defaultdict(list)
    with source.open() as f:
        for row in csv.DictReader(f):
            data[(row['key'],int(row['mode']))].append(row)
    out={}
    for (key,method),rows in data.items():
        label=['capsule','center','skinned'][method]
        def col(name):
            v=np.array([float(r[name]) for r in rows])
            assert np.isfinite(v).all(),(run,key,name)
            return v
        dz=col('delta')
        absolute=abs(dz)
        angle=col('incline')
        steps=col('sample')
        assert len(steps)>500 and np.min(np.diff(steps))>=1
        joints=col('rate')
        def spot(i):
            r=rows[i]
            return dict(lane=int(r['lane']),sample=int(steps[i]),bone=r['bone'],
                        signed_cm=dz[i],degrees=angle[i],cells=int(r['cells']))
        m=dict(samples=len(rows),p50_cm=np.median(absolute),p95_cm=np.percentile(absolute,95),
               p99_cm=np.percentile(absolute,99),hills_p95_cm=np.percentile(absolute[angle>17],95),
               worst_cm=np.max(absolute),mean_cm=np.mean(absolute),under_one_cm=np.mean(absolute<1),
               below_minus_two_cm=int(np.sum(dz< -2)),above_two_cm=int(np.sum(dz>2)),
               lowest=spot(np.argmin(dz)),highest=spot(np.argmax(dz)),
               p95_joint_turn=np.percentile(joints,95),max_joint_turn=np.max(joints),
               mean_low_cells=np.mean(col('near')),below_cells=int(np.sum(col('pierce'))))
        if 'root_z' in rows[0] and (np.diff(steps)==1).any():
            z=col('root_z')
            v=abs(np.diff(z))[np.diff(steps)==1]
            a=abs(np.diff(z,n=2))[steps[2:]-steps[:-2]==2]
            m.update(root_delta_p95_cm=np.percentile(v,95),root_delta_max_cm=np.max(v),
                     root_change_rms_cm=float(np.mean(a*a)**.5),root_change_p99_cm=np.percentile(a,99))
        out.setdefault(key,{})[label]=m
        print('%-13s %-8s %d  p95 %.3f  p99 %.3f  [%.2f, %.2f]  >2cm %d %d  d2 %.3f  turn %.2f  contact %.1f'%(
            key,label,len(rows),m['p95_cm'],m['p99_cm'],np.min(dz),np.max(dz),m['below_minus_two_cm'],m['above_two_cm'],
            m.get('root_change_rms_cm',0.),m['max_joint_turn'],m['mean_low_cells']))
    return dict(lanes=lanes,samples=samples,steep=hills,source_sha256=digest(source),skins=out)

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('runs',nargs='+')
    ap.add_argument('--publish',action='store_true')
    opts=ap.parse_args()
    doc=dict(tag='Unreal · Lantern Shoals',hz=60,
        method='At each measured frame, skin every vertex with its production weights. Retain the lowest along the local normal in each occupied 8.33 cm square and query the collision surface. Use the smallest signed vertical gap in cm across these locations. In skinned mode recheck individual vertices at less than 32 cm above the local plane whenever that gap exceeds 0.84 cm in magnitude. Negative means below. Ignore the first 21 frames after each restart. Judge support and smoothness together. A lifted tip may be intentional.',
        tests=[study(k) for k in opts.runs])
    if opts.publish:
        assert all('skinned' in values for run in doc['tests'] for values in run['skins'].values())
        (REPORTS/'Underside.json').write_text(json.dumps(doc,indent=2)+'\n')
if __name__=='__main__':main()
