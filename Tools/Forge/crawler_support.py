"""Clear the shell against the entire weighted skin with the walking pads planted.

A correctly planted foot doesn't tell us whether the skin between two
leg sockets crossed the floor. The ordinary solve is also our control.
Keep it verbatim unless the measured alternative is an improvement.
"""
from copy import deepcopy

import numpy as np

# Keep a margin beneath the delivery thresholds, including at loop seams.
LIMITS=(('step',26.),('speed',1640.),('seam',18.))
FLOOR=-.5


def guide(p,base,hinge,end,forward,target):
    """Carry the observed knee swivel to the hip-to-planted-pad axis."""
    from pose import axis,ease,unit
    origin=p.at(base)
    f=unit(p.at(end)-origin)
    v=p.at(hinge)-origin
    k=v-f*(f@v)
    lead=forward-f*(f@forward)
    src=unit(lead)
    alpha=.275*ease(np.linalg.norm(k)/(.061*p.a.h))*ease(1.3*(unit(k)@src))
    # Preserve the filmed swivel where it has a well-defined sign. Fade
    # toward the measured rest bend for straight legs and hidden knees.
    bank=unit(k)@np.cross(f,src)
    turn=np.arctan2(alpha*bank,1.-alpha+alpha*(src@unit(k)))
    turn*=ease(np.linalg.norm(lead)/.39)
    g=unit(target-origin)
    # A second projection of the old pole can point through the leg and
    # invert its bend. Transport the calibrated plane by a minimal swing.
    rest=unit(p.a.at(end)-p.a.at(base))
    bend=forward-rest*(rest@forward)
    if np.linalg.norm(bend)<1.e-5:
        # A nearly straight stock leg has no reliable rest plane. Use
        # one stationary tangent, never pick a new basis per frame.
        seed=np.eye(3)[np.argmin(abs(rest))]
        bend=seed-rest*(rest@seed)
    dst=axis(rest,g)@unit(bend)
    return np.cos(turn)*dst+np.sin(turn)*np.cross(g,dst)


def verify(clip):
    import envelope
    p,r=clip.matrices()
    if not np.isfinite(p).all() or not np.isfinite(r).all():raise ValueError('Invalid support pose')
    # The trace of R(i) @ R(i-1).T measures the turn without Euler wraps.
    step=np.sum(r*np.roll(r,1,axis=0),axis=(2,3))
    turns=np.degrees(np.arccos(np.clip((step-1.)*.5,-1.,1.)))
    if not clip.loop:turns=turns[1:]
    angle=float(turns.max())
    rate=len(turns)/clip.duration
    # Preserve the filmed compression on first impact.
    low=(np.zeros(len(p)) if clip.name=='landing' else
         envelope.measure(clip)[:,2].astype(float))
    if not np.isfinite(low).all():raise ValueError('Invalid shell clearance')
    return dict(low=low,step=angle,speed=angle*rate,
                seam=float(turns[0].max()) if clip.loop else 0.,p=p,r=r)


def needs_room(measure):
    return min(measure['low'])<FLOOR or any(measure[k]>v for k,v in LIMITS)


def consistent(old,new):
    # Allow small changes on healthy joints but never introduce a new
    # warning to fix an old one. The full delivery checks still run later.
    if any(new[k]>max(old[k],v)+1.e-4 for k,v in LIMITS):return False
    if min(new['low'])<min(FLOOR,min(old['low']))-.001:return False
    return (min(new['low'])>min(old['low'])+.05 or
            any(new[k]+.01<old[k] and old[k]>v for k,v in LIMITS))


def contact_ok(clip,pose):
    if not clip.meta.get('contact'):return True
    from inspect_motion import contact
    feet=contact(clip.actor,clip,pose['p'],pose['r'])
    if set(feet)!=set(clip.actor.aux['feet']):return False
    for pad in feet.values():
        if pad.get('frames',0)<2 or pad['gap_cm']['max']>.5:return False
        if pad['integrated_slide_cm']>.5 or pad['grounded_step_cm']['max']>.25:return False
    return True


def lift(low,clip):
    from feet import smoother_min
    # Look ahead about 45 ms so the shell starts rising before the
    # obstruction. Match the ends of a looping stride at the same time.
    sigma=np.clip(len(low)/clip.duration*.045,1.6,10.)
    return -smoother_min(np.minimum(low*1.04-.38,0.),sigma,clip.loop,centered=True)


def restore(clip,p,r):
    for i,f in enumerate(clip.poses):
        f.p[:]=p[i]
        f.r[:]=r[i]


def refine(clip,filtered,solve):
    """Try at most two leg solves. Never resample or re-time a recording."""
    original=verify(clip)
    if not needs_room(original):return
    best=original
    saved=deepcopy(clip.meta)
    stride=clip.stride
    schedule=deepcopy(clip.meta.get('contact',{}))
    schedule.pop('max_drop_cm',None)
    p,r=filtered
    low=original['low']
    start=original['p'][:,0,2]
    limit=.14*clip.actor.h
    for _ in range(2):
        restore(clip,p,r)
        reserve=min(low)<FLOOR
        if reserve:
            wanted=np.minimum(start+lift(low,clip),original['p'][:,0,2]+limit)
            for i,f in enumerate(clip.poses):f.p[:,2]+=wanted[i]-p[i,0,2]
        solve(reserve)
        if (stride!=clip.stride or schedule!={k:v for k,v in clip.meta.get('contact',{}).items()
                                              if k!='max_drop_cm'}):
            raise ValueError('Support changed the measured stride or foot timing')
        proposed=verify(clip)
        if consistent(best,proposed) and contact_ok(clip,proposed):
            best=proposed
            saved=deepcopy(clip.meta)
        if not needs_room(best) or min(proposed['low'])>=FLOOR:break
        start=proposed['p'][:,0,2]
        low=proposed['low']
    restore(clip,best['p'],best['r'])
    clip.meta=saved
    if best is not original:
        def metrics(data):
            return dict(low_cm=round(float(min(data['low'])),3),
                        step_deg=round(data['step'],3),speed_deg_s=round(data['speed'],3))
        clip.meta['shell_support']=dict(before=metrics(original),after=metrics(best))
