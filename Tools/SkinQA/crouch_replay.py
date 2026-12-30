"""Rehearse unarmed crouches on the synthetic short-legged biped archive.

Test the depth prescription and the independent repair for bad incoming
motion separately. The second signal changes depth, start phase, ripple,
cadence and frame count. Neither signal is captured player footage.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import sys

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]
import crouch_space,feet,handpose,influences,inspect_motion,low_swing
import pose,reference_contacts,timing,wing_clearance

SIGNALS={
    'deep':dict(count=64,duration=.93,amount=1.,shift=0.,sway=.022,harmonic=5),
    'shifted':dict(count=57,duration=1.11,amount=.87,shift=.143,sway=.017,harmonic=3)}
EXTRA={
    'quick':dict(count=47,duration=.817,amount=.92,shift=.271,sway=.01,harmonic=4,bank=.029),
    'slow':dict(count=83,duration=1.302,amount=.793,shift=.432,sway=.035,harmonic=2,bank=-.032)}
LIMITS=dict(floor_cm=-5.,foot_gap_cm=2.,slip_cm=2.,step_cm=1.,edge_p01=.27,
            edge_p99=3.25,angle_deg=45.,speed_deg_s=3000.,join_deg=33.)
MINIMUM={'floor_cm','edge_p01'}
MODES=('original','repair_only','measured')


def motion(a,key,signal,mode):
    if key not in ('crouch','crouch_walk') or mode not in MODES:raise ValueError((key,mode))
    s=(SIGNALS|EXTRA)[signal]
    opt=dict(speed=float(key=='crouch_walk'),direction=0.,crouch=s['amount'])
    if mode=='measured':crouch_space.calibrate(a,opt)
    frames=[]
    for t in np.arange(s['count'])/s['count']+s['shift']:
        u=t+s['sway']*np.cos(pose.TAU*t)
        p=pose.sample(a,u,**opt)
        p.p+=np.array([4.1,1.75,1.7+1.1*np.sin(t*pose.TAU)])
        p.r[0]=p.r[0]@pose.ry(.047*np.cos(u*pose.TAU))
        if 'bank' in s:
            p.r[0]=p.r[0]@pose.rx(s['bank']*np.sin(2.*u*pose.TAU))
            p.p[0,1]+=a.h*.009*np.cos(t*pose.TAU)
        for j in range(4,len(p.r)):
            p.r[j]=p.r[j]@pose.rx(.021*np.cos(j+u*pose.TAU*s['harmonic']))
        p.fk()
        frames.append(p)
    m=timing.Motion(a,key,frames,s['duration'],True,{})
    if key=='crouch':
        feet.settle_spine(m)
        if mode=='original':feet._planted_biped(m,1.,False)
        else:feet.planted_biped(m)
    else:
        front=np.array([1.,0.,0.])
        if mode=='original':feet._gait_biped(m,front,False)
        else:feet.gait_biped(m,front)
    handpose.finish(m)
    wing_clearance.apply(m)
    low_swing.apply(m)
    return m


def measure(m):
    d=inspect_motion.audit(m)
    foot=list(d['footing'].values())
    if len(foot)!=2:raise ValueError('Missing foot contacts')
    if m.name=='crouch':
        # Use the two stationary sole heights for the gap. Slip and planted
        # step length are defined only over the stance windows of the walk.
        gap=max(max(abs(x['min_z']),abs(x['max_z'])) for x in foot)
        extra={}
    else:
        gap=max(x['gap_cm']['max'] for x in foot)
        extra=dict(slip_cm=max(x['integrated_slide_cm'] for x in foot),
                   step_cm=max(x['grounded_step_cm']['max'] for x in foot))
    row=dict(floor_cm=crouch_space.floor(m),foot_gap_cm=gap,
             edge_p01=d['edge_length_ratio']['p01'],edge_p99=d['edge_length_ratio']['p99'],
             angle_deg=d['angular_step_degrees']['max'],speed_deg_s=d['angular_speed_degrees']['max'],
             join_deg=d['seam_degrees']['max'],**extra)
    if not np.isfinite(list(row.values())).all():raise ValueError('Non-finite measurement')
    bad=[k for k,x in row.items() if (x<LIMITS[k] if k in MINIMUM else x>LIMITS[k])]
    return dict(failed=bad,adjusted='crouch_lift_cm' in m.meta,
                knee_retry=m.meta.get('crouch_reserve_fraction')==.62,
                measures={k:float(x) for k,x in row.items()})


def aggregate(pairs):
    out=dict(tracks=len(pairs))
    for mode in MODES:
        rows=[r[mode] for r in pairs]
        worst={}
        for k in LIMITS:
            values=[r['measures'][k] for r in rows if k in r['measures']]
            if values:worst[k]=round((min if k in MINIMUM else max)(values),4)
        out[mode]=dict(outside=sum(bool(x['failed']) for x in rows),
                corrected=sum(bool(r['original']['failed']) and not r[mode]['failed'] for r in pairs),
                regressions=sum(not r['original']['failed'] and bool(r[mode]['failed']) for r in pairs),
                lifts=sum(x['adjusted'] for x in rows),
                knee_retries_used=sum(x['knee_retry'] for x in rows),
                counts=dict(sorted(Counter(k for x in rows for k in x['failed']).items())),worst=worst)
    return out


def prepare(a):
    plan=crouch_space.room(a.names,a.p,a.aux,a.h,a.surface())
    if not plan:return False
    if not reference_contacts.passes_preflight(a.folder):return False
    a.aux['crouch_space']=plan
    # Match the four byte weights used in play. No files are changed.
    a.surface()['weights'][:]=influences.quantize(a)/255.
    return True


def replay(roots,progress=None,extra=False):
    signals=EXTRA if extra else SIGNALS
    seen=0
    count=Counter()
    rows={s:[] for s in signals}
    for tag,a in reference_contacts.variants(roots):
        seen+=1
        if not prepare(a):continue
        count[tag]+=1
        for signal in signals:
            for key in ('crouch_walk','crouch'):
                row={mode:measure(motion(a,key,signal,mode)) for mode in MODES}
                if progress:progress(tag,seen,signal,key,row)
                rows[signal].append(row)
    if not count:raise ValueError('No eligible synthetic biped archive')
    return dict(study='Short-leg crouch rehearsal',unit='distinct rest skeleton',
                source='synthetic rehearsal with byte weights and a periodic disturbance',
                includes_generated_video=False,distinct_bipeds=seen,
                measured_before_two_crouches=dict(sorted(count.items())),
                limits=LIMITS,minimum_metrics=sorted(MINIMUM),signals=signals,
                results={s:aggregate(r) for s,r in rows.items()})


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('fixtures',type=Path,nargs='+')
    ap.add_argument('--extra',action='store_true',help='Vary root roll, cadence and lateral motion')
    args=ap.parse_args()
    print(json.dumps(replay(args.fixtures,extra=args.extra),indent=2))
