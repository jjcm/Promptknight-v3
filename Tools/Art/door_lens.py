"""Camera framing beside the buggy, with area samples on the posed meshes.

For both player exit positions compare a 360-degree orbit in the original
game and the new one. The third recording moves in 10 cm steps. All three
surveys come from NightGarageChecks, with no collision or actor visibility
overrides in the camera. Capture using -NightCheck -NightGarage -NightDoorLens.
Pass -NightDoorApproach on the last run. Set -NightOut to a unique key.
"""
from pathlib import Path
import argparse
import csv
import json
import re
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
SAVE=ROOT/'Saved'
ISLAND=ROOT/'Proof/Validation/Island'


def records(tag,walking):
    assert re.fullmatch('[a-z][a-z0-9_]+',tag)
    log=(SAVE/(tag+'.log')).read_text(errors='replace')
    assert 'Night check completed OK' in log
    fn=SAVE/(tag+'.csv')
    fields=fn.open().readline().strip().split(',')
    a=np.genfromtxt(fn,names=True,delimiter=',',dtype=['U20']+[float]*(len(fields)-1),encoding='utf-8')
    s=np.genfromtxt(SAVE/(tag+'-pose.csv'),names=True,delimiter=',')
    assert len(a)==len(s)==(134520 if walking else 32760)
    assert np.array_equal(s['frame'],np.arange(len(s)))
    assert np.array_equal(s['hide'],a['hide']) and np.min(s['heads'])>0 and np.min(s['total'])>0
    assert set(a['pitch'])=={-25,-12,0,8} and set(a['side'])=={-1,1}
    if walking:
        assert set(a['walk'])==set(range(0,581,10))
    else:
        assert set(a['slope'])=={-16,0,16}
    assert set(a['yaw'])==set(range(-180,181,20 if walking else 4))
    assert set(a['key'])=={'kiko','sol','sumi','dash','kite'}
    return a,s


def measure(tag,walking=False,baseline=False):
    a,s=records(tag,walking)
    v=s['in_frame']/s['total']
    h=s['head']/s['heads']
    eye=np.column_stack([a['d'+k] for k in 'xyz'])
    if walking:
        # Per gear and pitch the data alternates between two sides, with
        # a complete orbit of 19 samples at each side of each distance.
        order=np.arange(len(a)).reshape(-1,59,2,19).transpose(0,2,3,1).reshape(-1,59)
    else:
        order=np.arange(len(a)).reshape(-1,91)
    for k in ['key','side','pitch','slope','tool','ads','yaw' if walking else 'slope']:
        assert (a[k][order]==a[k][order[:,0,None]]).all()
    assert np.all(np.diff(a['walk' if walking else 'yaw'][order],axis=1)==(10 if walking else 4))
    step=np.linalg.norm(np.diff(eye[order],axis=1),axis=2)
    if not walking:assert np.max(abs(step-a['step'][order[:,1:]]))<.04
    def count(q):
        return dict(samples=int(q.sum()),hidden=int(a['hide'][q].sum()),blocked=int(a['blocked'][q].sum()),
                    no_head=int(sum(h[q]==0)),no_body=int(sum(v[q]==0)),near=int((s['near'][q]>0).sum()),
                    least_head_pct=round(100*float(h[q].min()),2),least_body_pct=round(100*float(v[q].min()),2),
                    median_head_pct=round(100*float(np.median(h[q])),2),median_body_pct=round(100*float(np.median(v[q])),2))
    stats=count(a['side']!=0)
    stats.update(p99_cm=round(float(np.percentile(step,99)),2),max_cm=round(float(step.max()),2))
    if not baseline:
        assert not sum(stats[key] for key in ['hidden','blocked','no_head','no_body']),stats
        assert stats['max_cm']<(25 if walking else 50),stats
    result=dict(source=tag,all=stats,skin={key:count(a['key']==key) for key in sorted(set(a['key']))},
                view={k:count(q) for k,q in [('hammer',a['tool']==1),('smg',a['tool']+a['ads']==0),('aim',a['ads']==1)]})
    return result


def main():
    p=argparse.ArgumentParser()
    p.add_argument('before')
    p.add_argument('after')
    p.add_argument('walking')
    p.add_argument('--publish',action='store_true')
    args=p.parse_args()
    report=dict(method="Both doors of an isolated Unreal buggy, five posed skins, hammer and SMG at hip and in aim. Four look pitches, three grades and a complete orbit every four degrees including both endpoints. The starting point follows the default exit in each revision, 187 cm or 232 cm from the vehicle centre. The approach adds a level walk of 5.8 m starting at the new exit every 10 cm, with headings every 20 degrees. Step distances are camera motion relative to the actor for one orbit step or walking step, in cm.",
        scope="Each camera is tested with the gameplay visibility guard and an independent 12 cm sweep from the upper body to the eye. Projection uses 1,024 samples distributed by triangle area on each animated model and its actual field of view at 16 by 9. Projection measures cropping, not occlusion by a limb or other object. Narrow exits, cover, steep pitches and different costumes can change the results.",
        before=measure(args.before,baseline=True),after=measure(args.after),walk=measure(args.walking,walking=True))
    if args.publish:(ISLAND/'DoorLens.json').write_text(json.dumps(report,indent=2,ensure_ascii=False)+'\n')
    for k in ['before','after','walk']:print(k,report[k]['all'])


if __name__=='__main__':main()
