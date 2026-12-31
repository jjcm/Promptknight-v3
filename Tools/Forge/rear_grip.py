"""Keep the recorded gun path inside both ends of the trigger arm's reach.

A long upper arm can fold only to |upper - forearm|. Projections against the
outer sphere alone can strand a calibrated hand inside this inner sphere.
Turn the clavicle by the smallest amount that admits the recorded wrist,
then project the recorded elbow onto the intersection of its two spheres.
The hand orientation, arm lengths, prop, off hand and timing stay fixed.
"""
from copy import deepcopy

import numpy as np
import pose
from feet import smoother_min

CHAIN=('clavicleR','shoulderR','elbowR','wristR','palmR')


def length(v):
    return np.linalg.norm(v,axis=-1)


def unit(v):
    d=length(v)
    if not np.isfinite(d).all() or np.min(d)<1.e-7:raise ValueError("Degenerate reach")
    return v/d[:,None]


def project(cp,sp,ep,wrist,lengths,pad,hz,loop,*,rim=.7):
    collar,upper,lower=lengths
    if min(lengths)<.1:raise ValueError("Collapsed link")
    axis=unit(wrist-cp)
    radius=length(wrist-cp)
    inner=abs(upper-lower)+pad
    outer=upper+lower-rim
    if inner>=outer:raise ValueError("No usable bend")
    high=(collar**2+radius**2-inner**2)/(2*collar*radius)
    low=(collar**2+radius**2-outer**2)/(2*collar*radius)
    if np.min(high)<-1.00001 or np.max(low)>1.00001:raise ValueError("Out of reach")
    radial=unit(sp-cp)
    cos=(axis*radial).sum(1)
    theta=np.arccos(np.clip(cos,-1,1))
    first=np.arccos(np.clip(high,-1,1))
    last=np.arccos(np.clip(low,-1,1))
    # Anticipate the pressure on both sides of a reload or a loop seam.
    sigma=max(1.4,hz*.044)
    bend=-smoother_min(-np.maximum(first-theta,0.),sigma,loop,centered=True)
    extend=smoother_min(np.minimum(last-theta,0.),sigma,loop,centered=True)
    new=theta+np.clip(bend+extend,first-theta,last-theta)
    phase=unit(radial-axis*cos[:,None])
    shoulder=cp+collar*(np.cos(new)[:,None]*axis+np.sin(new)[:,None]*phase)
    direction=unit(wrist-shoulder)
    d=length(wrist-shoulder)
    t=(upper**2+d*d-lower**2)/(2*d)
    if (upper**2-t*t).min()<.01:raise ValueError("Straight elbow")
    h=np.sqrt(upper**2-t*t)
    pivot=shoulder+t[:,None]*direction
    base=ep-pivot
    elbow=pivot+h[:,None]*unit(base-direction*(base*direction).sum(1)[:,None])
    return shoulder,elbow


def error(clip):
    grip=np.asarray(clip.meta['grips_cm'][0],float)
    if grip.shape!=(3,) or not np.isfinite(grip).all():raise ValueError("Invalid grip")
    return np.stack([q.weapon+q.weaponR@grip-q.at('palmR') for q in clip.poses])


def candidate(clip,delta,pad):
    a=clip.actor
    p,r=clip.matrices()
    cols=[a.index[name] for name in CHAIN]
    if any(a.parent[j]!=i for i,j in zip(cols,cols[1:])):raise ValueError("Unexpected arm")
    cp,sp,ep,wp=(p[:,j] for j in cols[:4])
    wrist=wp+delta
    links=[a.length(k) for k in CHAIN[1:4]]
    hz=(len(p)-int(clip.loop))/clip.duration
    shoulder,elbow=project(cp,sp,ep,wrist,links,pad,hz,clip.loop)
    shift=max(float(length(y-x).max()) for x,y in ((sp,shoulder),(ep,elbow),(wp,wrist)))
    if not np.isfinite(shift) or shift>min(13.,.079*a.h):raise ValueError("Excessive shift")
    out=deepcopy(clip,{id(a):a})
    for i,q in enumerate(out.poses):
        for n,(old,new) in enumerate(((sp,shoulder),(ep,elbow),(wp,wrist))):
            j=cols[n]
            q.point(CHAIN[n],pose.axis(old[i]-p[i,j],new[i]-q.at(CHAIN[n]))@r[i,j])
            q.pos(CHAIN[n+1])
        q.pos('palmR')
    if length(error(out)).max()>.001:raise ValueError("Grip still open")
    return out,shift


def sleeve_clearance(c):
    import bracing
    frame=bracing.Frame(c)
    if len(frame.ids)<98:raise ValueError("Missing surface")
    return float(frame.near().min())


def safe(raw,trial):
    import inspect_motion
    report=inspect_motion.audit(trial,full=False)
    if (report['angular_step_degrees']['max']>=28 or report['angular_speed_degrees']['max']>=1750 or
        trial.loop and report['seam_degrees']['max']>=19):
        return False
    # A correction can press the stock into a sleeve. Keep the old take if
    # there is a new obstruction. The full surface and palm checks still run.
    before,after=sleeve_clearance(raw),sleeve_clearance(trial)
    return np.isfinite([before,after]).all() and after>=min(before,0.)-.01


def fit(clip,style,*,reserve=None):
    a=clip.actor
    if (a.kind!='biped' or clip.gun<0 or len(clip.poses)<12 or clip.duration<=0 or
        style not in ('study','ready','reload','swap','carry','aim','fire') or
        'grips_cm' not in clip.meta or 'trigger_refit' in clip.meta):return clip
    try:
        delta=error(clip)
        peak=float(length(delta).max())
        if not np.isfinite(peak) or peak>min(12.,.075*a.h):return clip
        pad=1.5
        if style=='carry' and clip.gun>0:
            # Blending a running arm into a raised weapon consumes the bend
            # margin. Protect only markedly unequal arms that actually fold.
            u,l=(a.length(k) for k in ('elbowR','wristR'))
            if abs(u-l)>.29*(u+l):
                margin=min(.071*a.h,.66*min(u,l),12.2)
                small=min(np.linalg.norm(q.at('wristR')-q.at('shoulderR')+e)
                          for q,e in zip(clip.poses,delta))
                if small<abs(u-l)+margin-.1:pad=max(pad,margin)
        if style in ('aim','fire'):
            # Recoil and the sight line share a stock. Take only enough
            # clavicle travel to seat the palm. Reserving a carry-sized
            # margin here can flip the elbow across the shoulder plane.
            pad=.24
        elif reserve is not None:pad=float(np.clip(reserve,.45,13.))
        # Ready loops can miss the trigger by a few millimetres for only a
        # few frames. Keep the stock and wrist orientation fixed and allow a
        # small arm correction only if the actual palms still pass review.
        fine=peak<=1. and pad<=1.5
        if fine:
            if style!='ready' or peak<=.15:return clip
            pad=.24
        out,shift=candidate(clip,delta,pad)
        if shift<.01 or (fine and shift>1.5) or not safe(clip,out):return clip
        if fine:
            import cheek_room
            if not cheek_room.stable(out):return clip
    except (ValueError,FloatingPointError,ArithmeticError):
        return clip
    out.meta['trigger_refit']=dict(before_cm=round(peak,4),shift_cm=round(shift,4),
                                  reserve_cm=round(pad,4),after_cm=round(float(length(error(out)).max()),5))
    return out


def swivel(trial,angle):
    """Rotate the chain about fixed clavicle and wrist pivots for a still."""
    from scipy.spatial.transform import Rotation
    p,=trial.poses
    axis=unit((p.at('wristR')-p.at('clavicleR'))[None])[0]
    turn=Rotation.from_rotvec(angle*axis).as_matrix()
    for name in CHAIN[:3]:
        p.point(name,turn@p.rot(name))
    for name in CHAIN[3:]:p.pos(name)


def reference(p,g):
    """Check just the posed camera plate. Never alter its prop or rest rig."""
    if p.a.kind!='biped' or not 0<=g<=4 or not getattr(p.a,'shape_grip',False):return p
    from timing import Motion
    import clearance,palmfit
    a=p.a
    seated,_=palmfit.glove(a,g,0,p.weaponS)
    raw=Motion(a,'reference',[p],1/30.,False,{'grips_cm':[seated]},gun=g)
    try:
        delta=error(raw)
        gap=float(length(delta)[0])
        face=clearance.gap(p,g,p.weapon,p.weaponR,p.weaponS)
        if not np.isfinite([gap,face]).all() or gap>min(12.,.075*a.h):return p
        if gap<=1. and face>=0:return p
        before=sleeve_clearance(raw)
        if not np.isfinite(before):return p
        limit=min(before,0.)-.01
        current=raw
        if gap>1.:
            # Find a seat without pulling a sleeve through the butt. Small
            # changes of the swivel cost no wrist or support-hand travel.
            for pad,turn in ((.24,0.),(.24,-.06),(.24,.06),(.24,-.12),(.24,.12),
                             (.06,0.),(.60,0.),(1.8,0.)):
                try:
                    trial,_=candidate(raw,delta,pad)
                    if turn:swivel(trial,turn)
                    q=trial.poses[0]
                    if (max(np.linalg.norm(q.at(k)-p.at(k)) for k in CHAIN)>min(13.,.079*a.h)
                        or length(error(trial))[0]>.001 or not sleeve_clearance(trial)>=limit):
                        continue
                    current=trial
                    break
                except ValueError:continue
            else:return p
        if face<0:
            # Give the stock room under the cheek. The head follows half
            # of the neck roll so the sight line stays close to the camera.
            for pitch,roll in ((-.08,0.),(0.,.10),(-.08,.08),(-.12,.11),
                               (-.14,.14),(-.08,.18),(-.14,.18),(-.19,.14)):
                trial=deepcopy(current,{id(a):a})
                q=trial.poses[0]
                tilt=pose.ry(pitch)@pose.rx(roll)
                q.point('neck',tilt@p.rot('neck'))
                q.point('head',pose.blendrot(pose.I,tilt,.51)@p.rot('head'))
                if clearance.gap(q,g,q.weapon,q.weaponR,q.weaponS)>.1 and sleeve_clearance(trial)>=limit:
                    return q
        return current.poses[0]
    except (ValueError,FloatingPointError,ArithmeticError):
        return p
