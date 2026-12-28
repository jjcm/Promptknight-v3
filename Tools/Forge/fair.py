"""Minimum acceleration fairing on rotations from the video solves.

The metric uses increments on SO(3) so a rotating joint can cross a chart
boundary without reversing. In gait clips the support interval is immutable.
"""
import numpy as np
from timing import vectors,matrices,periodic_delta
from functools import lru_cache

@lru_cache(96)
def operators(n,loop,scale,anchors):
    keep=np.array(anchors,dtype=bool)
    I=np.eye(n)
    d1=I-np.roll(I,1,axis=1) # x_i - x_{i+1}
    if not loop:d1=d1[:-1]
    q=np.eye(len(d1))
    d2=q-np.roll(q,1,axis=1)
    if not loop:d2=d2[:-1]
    # Frequency penalty is weak on the overall turn and strong on small ripples.
    e=(scale**4)*(d2.T@d2)+(.18*scale)**2*q
    a=d1.T@e
    m=I+a@d1
    m[keep]=I[keep]
    a[keep]=0.
    response=np.linalg.solve(m,np.c_[I[:,~keep],a])
    return response[:,:np.sum(~keep)],response[:,np.sum(~keep):]

def fair(r,scale,loop=True,lock=None,steps=3):
    n=len(r)
    if lock is None:lock=np.zeros(n,bool)
    if np.all(lock) or n<6:return r
    w,d=operators(n,loop,round(scale,2),tuple(lock))
    x=r.copy()
    for i in range(steps):
        # Express position and acceleration residuals in the same component
        # space at each iteration. Endpoint corrections are exactly zero.
        vel=vectors(np.roll(x,-1,axis=0)@x.swapaxes(-2,-1))
        if not loop:vel=vel[:-1]
        err=vectors(r@x.swapaxes(-2,-1))[~lock]
        step=w@err.reshape(len(err),-1)+d@vel.reshape(len(vel),-1)
        v=step.reshape(r.shape[:-1])
        x=matrices(v)@x
    x[lock]=r[lock]
    return x

def finish_leg(clip,chain,sole,lock,scale):
    a=clip.actor
    rows=clip.poses
    upper,hinge,lower,digit=chain
    ids=np.array([a.index[name] for name in chain])
    r=fair(np.stack([row.r[ids] for row in rows]),scale,True,lock)
    tip=lower if a.kind=='biped' else digit
    # Project residual penetration out normal to the contact polygon.
    for i in np.flatnonzero(~lock):
        f=rows[i]
        f.r[ids]=r[i]
        f.fk()
        error=sole.height(f.rot(tip))-f.at(tip)[2]
        if error<=.0005:continue
        goal=f.at(lower).copy()
        goal[2]+=error
        pole=f.at(hinge)-f.at(upper)
        f.ik(upper,hinge,lower,goal,pole,f.rot(upper).copy())
        f.point(lower,r[i,2])
        f.point(digit,r[i,3])
