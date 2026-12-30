"""Look for a body that follows a supporting leg, even when the feet pass.

Run on the synthetic red bird study. Compare two identical binds with and
without the underside pass. Include the automatic crouch plan, gait solver,
byte weights and a second rehearsal after projecting stretched edges.
These timed poses do not use an account or synthesize any video.
"""
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch
import argparse
import hashlib
import io
import json
import sys
import tempfile
import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
import case_replay,crouch_replay
import reference_contacts as contacts
import feet,fitcheck,handpose,influences,inspect_motion,low_swing,pose,shortwing,tension,timing,wing_clearance

GAITS={'walk':(.64,0.,1.10),'run':(1.45,0.,.79),'sprint':(1.88,0.,.617),
       'reverse':(.92,np.pi,.84),'left':(1.07,-np.pi*.5,.93),'right':(1.07,np.pi*.5,.93)}
ACTIONS=(*GAITS,'crouch','crouch_walk')


def exercise(a,name,shift=False):
    if name not in GAITS:
        return crouch_replay.motion(a,name,'quick' if shift else 'deep','measured')
    speed,angle,duration=GAITS[name]
    count=49 if shift else 56
    if shift:
        duration*=.92
        speed*=.87
    frames=[pose.sample(a,t,speed=speed,direction=angle)
            for t in np.arange(count)/count+(.127 if shift else 0.)]
    clip=timing.Motion(a,name,frames,duration,True,{})
    feet.gait_biped(clip,np.array([np.cos(angle),np.sin(angle),0.]))
    handpose.finish(clip)
    wing_clearance.apply(clip)
    low_swing.apply(clip)
    return clip


def patch_ids(a):
    x,y,z=(a.surface()['v']/a.h).T
    ids=np.flatnonzero((abs(y)<.024)&(abs(x)<.11)&(z>.115)&(z<.19))
    if len(ids)<30:raise ValueError('Missing feathers')
    return ids


def patch_weights(a):
    ids=patch_ids(a)
    m=a.surface()
    shares=np.bincount(m['joints'][ids].ravel(),weights=m['weights'][ids].ravel())/len(ids)
    return dict(vertices=int(len(ids)),mean_by_bone={a.names[i]:round(float(k),6)
                for i,k in enumerate(shares) if k>.000001})


def displacement(clip):
    """Departure from the rigid pelvis, measured on a fixed central patch."""
    a=clip.actor
    p,r=clip.matrices()
    ids=patch_ids(a)
    v=a.surface()['v']
    world=inspect_motion.vertices(a,p,r,ids)
    carried=(v[ids]-a.p[0])@np.swapaxes(r[:,0],1,2)+p[:,0,None]
    return np.linalg.norm(world-carried,axis=2).max(axis=1)


def drift(clip):
    return round(float(np.max(displacement(clip))),4)


def assess(clips):
    rows=[crouch_replay.measure(m) for m in clips]
    report={}
    for k in crouch_replay.LIMITS:
        values=[r['measures'][k] for r in rows if k in r['measures']]
        report[k]=round((min if k in crouch_replay.MINIMUM else max)(values),4)
    return dict(frames=sum(len(m.poses) for m in clips),tracks=len(rows),outside=sum(bool(r['failed']) for r in rows),
                worst=report,patch=patch_weights(clips[0].actor),drift_cm={m.name:drift(m) for m in clips})


def rehearsal(a,shift):
    a.surface()['weights'][:]=influences.quantize(a)/255.
    clips=[exercise(a,s,shift) for s in ACTIONS]
    yield clips
    tension.fit(a,clips)
    a.surface()['weights'][:]=influences.quantize(a)/255.
    yield clips


def process(a,shift):
    passes=rehearsal(a,shift)
    return dict(before_projection=assess(next(passes)),after_projection=assess(next(passes)))


def replay(source):
    with tempfile.TemporaryDirectory() as tmp,redirect_stdout(io.StringIO()):
        folder=Path(tmp)
        result={}
        for mode in ('before','after'):
            fn=(lambda names,v,w:w) if mode=='before' else shortwing.shins
            with patch.object(shortwing,'shins',fn):case_replay.rebind(source,folder)
            if not fitcheck.probe(source.key,folder):raise ValueError('Expected a passing reference')
            result[mode]={key:process(pose.Actor(folder),shift) for key,shift in [('design',False),('shifted',True)]}
        for variant in ('design','shifted'):
            for stage,row in result['after'][variant].items():
                old=result['before'][variant][stage]
                if (row['outside']>old['outside'] or max(row['drift_cm'].values())>=1.
                        or row['worst']['floor_cm']<min(-.5,old['worst']['floor_cm'])):
                    raise ValueError(f'Contact regression in {variant} {stage} {row}')
        return result


def fixtures(root):
    seen=set()
    for kind,a in contacts.variants([root]):
        if kind!='chicken':continue
        v=a.surface()['v']/a.h
        signature=hashlib.sha256(v.tobytes()).digest()
        if signature in seen:continue
        seen.add(signature)
        with tempfile.TemporaryDirectory() as tmp,redirect_stdout(io.StringIO()):
            path=Path(tmp)
            case_replay.rebind(a,path)
            body=pose.Actor(path).aux.get('torso',{})
        if 'breast' in body and 'wing_mount' not in body and shortwing.underside(v) is not None:yield a


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    rows=[replay(a) for a in fixtures(parser.parse_args().root)]
    if len(rows)!=2:raise ValueError('Need the two eligible bird surfaces')
    print(json.dumps(dict(fixture='Short wings, one bird design',sculpts=rows),indent=2,allow_nan=False))
