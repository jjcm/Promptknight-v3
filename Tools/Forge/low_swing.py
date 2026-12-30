"""Raise low swinging hems and knuckles on stocky, short-legged bipeds.

Condition the *edited* gait, never the verified bind, timing or stance.
A whole leg can pass its boot test while the weighted underside goes
through the floor. Fit a small arc from those vertices, then check the
entire affected region, including heel and toe, after smoothing.
"""
import numpy as np
from scipy.ndimage import gaussian_filter1d, maximum_filter1d
from scipy.spatial.transform import Rotation
import inspect_motion as review
from timing import periodic_delta


def turn(a,p,r,ids,axis,angles,arm):
    """Lift at the shoulder or hip. Preserve the world-space boot roll."""
    p=p.copy()
    r=r.copy()
    delta=Rotation.from_rotvec(angles[:,None]*axis).as_matrix()
    rotate=ids if arm else ids[:2]
    r[:,rotate]=delta[:,None]@r[:,rotate]
    for j in ids[1:]:
        parent=a.parent[j]
        p[:,j]=p[:,parent]+r[:,parent]@a.rel[j]
    return p,r


def solve(clip,p,r,side,arm):
    a=clip.actor
    m=a.surface()
    keys=('shoulder','elbow','wrist','palm') if arm else ('hip','knee','ankle','toe')
    ids=[a.index[k+side] for k in keys]
    sign=1. if side=='R' else -1.
    n=len(p)
    hz=n/clip.duration
    # Keep a loose fist outside the body. For the leg, measure the
    # direction from the actual offending vertices below.
    axis=np.array([sign*.8,-.6,0.])
    if arm:
        strength=np.ones(n)
    else:
        contact=clip.meta['contact']
        phase=contact['right' if side=='R' else 'left']
        free=np.abs(periodic_delta(np.arange(n)/n-phase))-.5*contact['duty']
        strength=np.clip(free/(.34*(1.-contact['duty'])),0.,1.)
        strength=strength**2*(3.-2.*strength)
    mass=np.isin(m['joints'],ids)*m['weights']
    driven=np.flatnonzero(mass.sum(1)>.51)
    if not len(driven):return
    def positions(points,rot,part):
        return review.vertices(a,points,rot,driven[part])
    pieces=[slice(k,k+8192) for k in range(0,len(driven),8192)]
    z=np.column_stack([positions(p,r,piece)[:,:,2].copy() for piece in pieces])
    low=z.min(1)
    active=(low<-.65)&(strength>.1)
    if not active.any():return
    if not arm:
        ii,jj=np.where(z < .67*low.min())
        indices,inverse=np.unique(jj,return_inverse=True)
        points=positions(p,r,indices)
        v=points[ii,inverse.ravel(),:2]-p[ii,ids[0],:2]
        x,y=np.mean(v,axis=0)
        if np.hypot(x,y)<.02*a.h:return
        axis=np.array([y,-x,0.])/np.hypot(x,y)
    # Each weight contribution travels on a circle in the same frame,
    # or is fixed. Reconstruct its exact vertical sinusoid from two probes.
    danger=z.min(0)<-.18
    samples=driven[danger]
    base=z[:,danger]
    def height(angle):
        q,t=turn(a,p,r,ids,axis,np.full(n,angle),arm)
        return review.vertices(a,q,t,samples)[:,:,2]
    center=(base+height(np.pi))*.5
    cosine=base-center
    sine=height(.5*np.pi)-center
    best=base.min(1)
    amount=np.zeros(n)
    for step in range(1,23):
        trial=center+cosine*np.cos(np.deg2rad(step))+sine*np.sin(np.deg2rad(step))
        now=trial.min(1)
        choice=(best<.18)&(now>best)
        amount[choice]=step
        best[choice]=now[choice]
    blur=max(.045*hz,1.)
    broad=maximum_filter1d(amount,2*int(blur)+1,mode='wrap')
    angle=np.deg2rad(gaussian_filter1d(broad,blur,mode='wrap')*strength)
    q,t=turn(a,p,r,ids,axis,angle,arm)
    after=np.minimum.reduce([positions(q,t,piece)[:,:,2].min(1) for piece in pieces])
    speed=abs(np.diff(np.r_[angle,angle[0]])).max()*hz
    if (speed>5. or after.min()>a.h*.022 or after.min()-low.min()<.5 or
        (np.minimum(0.,after)-np.minimum(0.,low)).min()<-.5 or
        (not arm and np.any(sign*q[:,ids[2],1]<np.minimum(.024*a.h,sign*p[:,ids[2],1])))):
        return
    return q,t,dict(before=round(float(low.min()),3),after=round(float(after.min()),3),
                    max_angle=round(float(np.rad2deg(angle.max())),2))


def apply(clip):
    a=clip.actor
    from production_quality import GAITS,EDGE_MIN,EDGE_MAX
    if (clip.name not in GAITS or a.kind!='biped' or not clip.loop or
        'low_swing' in clip.meta or clip.duration<=0 or
        not 10<=len(clip.poses)/clip.duration<=240):return
    body=a.aux.get('torso',{})
    if (body.get('depth',0.)<.4*a.h or a.aux.get('hipZ',a.h)>.39*a.h or
        any(k in body for k in ('wing_mount','case','hinges','breast'))):return
    data=clip.meta.get('contact')
    if not data or not {'left','right'}<=data.keys() or not 0.<data.get('duty',0.)<1.:return
    before_p,before_r=clip.matrices()
    p,r=before_p,before_r
    report={}
    for arm in (False,True):
        if arm and (clip.gun>=0 or clip.name.startswith('carry_')):continue
        for side in 'RL':
            solved=solve(clip,p,r,side,arm)
            if solved is None:continue
            p,r,change=solved
            report[('hand' if arm else 'leg')+side]=change
    if not report:return
    # Keep the original take on a new intersection or worse strain.
    # Include vertices with no dominant motor, especially the centre seam.
    m=a.surface()
    def floor(p,r):
        return np.minimum.reduce([review.vertices(a,p,r,np.arange(i,min(i+8192,len(m['v']))))[:,:,2].min(1)
                                  for i in range(0,len(m['v']),8192)])
    base=floor(before_p,before_r)
    now=floor(p,r)
    if now.min()<base.min()+.5 or np.min(now-np.minimum(base,0.))<-.5:return
    edges=review.edge_sample(a)
    old=review.stretch(a,before_p,before_r,sample=edges)
    new=review.stretch(a,p,r,sample=edges)
    if (new['p01']<max(EDGE_MIN[0],old['p01']-.004) or
        new['p99']>min(EDGE_MAX[0],old['p99']+.008)):return
    for frame,rotation in zip(clip.poses,r):
        frame.r=rotation
        frame.fk()
    clip.meta['low_swing']=report
    return report
