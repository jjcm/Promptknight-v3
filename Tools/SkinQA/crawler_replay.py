"""Rehearse clearance and camera dropouts on original crawler fixtures.

CPU only. No films, remote calls or player records. The two solves share
the same recorded joint arrays. Measure all skinned vertices and the actual
planted pads in each pass. Do not pool every frame as an independent actor.
"""
import argparse
from collections import Counter
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
from pathlib import Path
import sys

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'Forge'))
import crawler_support, envelope, inspect_motion, pose, skitter, timing

SIGNALS={
 'level':dict(count=64,phase=.015,roll=.035,depth=.0,noise=.02),
 'dip':dict(count=57,phase=.123,roll=.114,depth=.072,noise=.047),
}
ACTIONS=(*timing.GAITS,'idle','heal')


def trajectory(a,action,signal):
    """Repeatable body height, lean, measurement ripple and partial occlusion."""
    g=SIGNALS[signal]
    yaw={'left':-np.pi/2,'right':np.pi/2,'reverse':np.pi}.get(action,0.)
    fast=action in ('run','sprint')
    stride=1.96 if fast else 1. if action in timing.GAITS else 0.
    duration=.562 if fast else 1.86 if stride==0 else .93
    frames=[]
    reach=skitter.stride(a)
    for t in np.arange(g['count'])/g['count']:
        u=t+g['phase']+.022*np.cos(t*pose.TAU)
        ph=u*pose.TAU
        p=pose.sample(a,u,speed=stride,idle=.46 if not stride else 0.,
                      direction=yaw,crouch=float(action=='crouch_walk'))
        p.p[0]+=reach*np.array([.035,.017,.023*np.sin(ph)-g['depth']*(1.+.64*np.cos(ph))])
        p.r[0]=p.r[0]@pose.ry(g['roll']*np.cos(ph))@pose.rx(.6*g['roll']*np.sin(ph))
        for k in range(4,len(p.r)):p.r[k]=p.r[k]@pose.rx(g['noise']*np.cos(k+ph*5.))
        if action=='heal':
            # A foreleg is temporarily read as pointing up along its own
            # resting bend. The actual planted goal stays in the same place.
            j=0
            base,knee,pad=skitter.leg(j,'R')
            p.pos(base)
            bend=skitter.hinge(a,j,'R')
            dist=.80*(a.length(knee)+a.length(pad))
            rest=pose.unit(a.at(pad)-a.at(base))
            target=p.at(base)+dist*pose.unit(bend*np.cos(ph)+rest*np.sin(ph))
            p.ik(base,knee,pad,target,rest,p.r[0])
        p.fk()
        frames.append(p)
    return timing.Motion(a,action,frames,duration,action!='heal',{}),pose.rz(yaw)[:,0]


def measure(clip):
    a=clip.actor
    q=crawler_support.verify(clip)
    p,r=q['p'],q['r']
    diff=np.linalg.norm(p[:,1:]-p[:,a.parent[1:]],axis=-1)-np.linalg.norm(a.rel[1:],axis=1)
    if not np.isfinite(diff).all() or np.abs(diff).max()>.0001:raise ValueError('Bone length changed')
    row=dict(low=round(float(q['low'].min()),4),step=round(q['step'],4),
             speed=round(q['speed'],4),seam=round(q['seam'],4))
    if clip.name in timing.GAITS:
        pads=inspect_motion.contact(a,clip,p,r)
        if len(pads)!=len(a.aux['feet']):raise ValueError('Unmeasured walking pads')
        row.update(gap=max(v['gap_cm']['max'] for v in pads.values()),
                   slip=max(v['integrated_slide_cm'] for v in pads.values()),
                   shift=max(v['grounded_step_cm']['max'] for v in pads.values()))
    return row


def run(pair):
    path,signal=pair
    a=pose.Actor(path)
    out=[]
    for action in ACTIONS:
        clip,axis=trajectory(a,action,signal)
        if action in timing.GAITS:
            from feet import align_torso
            align_torso(clip)
        raw=skitter.filtered(clip)
        initial=clip.matrices()
        moving=action in timing.GAITS
        skitter.solve(clip,axis,moving,raw)
        old=measure(clip)
        saved=clip.matrices()
        def solve(reserve):
            skitter.solve(clip,axis,moving,raw,guide=crawler_support.guide,reserve=reserve)
        crawler_support.refine(clip,initial,solve)
        changed='shell_support' in clip.meta
        if not changed and not all(np.array_equal(x,y) for x,y in zip(saved,clip.matrices())):
            raise ValueError('Altered the control without reporting')
        out.append(dict(action=action,signal=signal,old=old,new=measure(clip) if changed else old,
                        changed=changed,frames=len(clip.poses),pads=len(a.aux['feet'])))
    return out


def cohort(roots):
    seen=set()
    for folder in roots:
        for path in sorted(folder.rglob('rig.json')):
            if path.is_symlink() or not (path.parent/'surface.npz').is_file():continue
            raw=path.read_bytes()
            rig=json.loads(raw)
            if rig.get('spec',{}).get('rig')!='crawler':continue
            layout={key:rig[key] for key in ('names','parent','rest')}
            code=hashlib.sha256(json.dumps(layout,sort_keys=True).encode()).hexdigest()
            if code in seen:continue
            seen.add(code)
            yield path.parent


LIMITS=dict(low=-5.,step=45.,speed=3000.,seam=33.,gap=2.,slip=2.,shift=1.)


def issues(row):
    return {key for key,v in row.items() if (v<LIMITS[key] if key=='low' else v>LIMITS[key])}


def total(rows):
    def measures(side):
        entries=[r[side] for r in rows]
        checks=Counter(k for r in entries for k in issues(r))
        worst={k:(min if k=='low' else max)(r[k] for r in entries if k in r)
               for k in LIMITS if any(k in r for r in entries)}
        return dict(outside=sum(bool(issues(r)) for r in entries),by_check=dict(checks),worst=worst)
    return dict(cuts=len(rows),frames=sum(r['frames'] for r in rows),
                reworked=sum(r['changed'] for r in rows),
                regressions=sum(bool(issues(r['new'])-issues(r['old'])) for r in rows),
                original=measures('old'),refined=measures('new'))


def study(roots,workers=1):
    actors=list(cohort(roots))
    if not actors:raise ValueError('No crawler fixtures')
    by_size=Counter(len(pose.Actor(p).aux['feet']) for p in actors)
    envelope.extents()
    rows=[]
    with ProcessPoolExecutor(max_workers=workers) as pool:
        for batch in pool.map(run,[(p,s) for s in SIGNALS for p in actors]):
            rows.extend(batch)
    return dict(study='Planted crawler clearance',unit='distinct rest skeleton',skeletons=len(actors),
                by_feet=dict(sorted(by_size.items())),recorded_video=False,
                actions=ACTIONS,signals=SIGNALS,limits=LIMITS,all=total(rows),
                conditions={k:total([r for r in rows if r['signal']==k]) for k in SIGNALS},
                movements={k:total([r for r in rows if r['action']==k]) for k in ACTIONS})


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('roots',type=Path,nargs='+')
    parser.add_argument('--workers',type=int,default=1,choices=range(1,13))
    args=parser.parse_args()
    print(json.dumps(study(args.roots,args.workers),indent=2,allow_nan=False))
