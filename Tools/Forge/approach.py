"""Fit a discrete arm arc ending at a measured tangent in weapon space.

A pinned tip alone can let the incoming tentacle sweep through the slide
during reloads. Keep the web root, distal curl and pin fixed. Re-solve the
five middle links for the tangent, using the recorded bending plane.
"""
import numpy as np
from pose import axis,unit

def project(arc,length,orientation,limit=.95,support=False):
    a=arc[-1]
    old=(arc[-2]-a)/length[-1]
    basis=old@orientation
    d=basis[1]*(-1. if support else 1.)
    if d>=limit:return arc
    target=unit(np.array([.54,-1.,-.09] if support else [-.36,1.,.12]))
    strength=np.clip((limit-d)/.435,0.,1.)
    strength*=strength*(3.-2.*strength)
    tangent=orientation@unit(basis+(target-basis)*(.815*strength))
    shoulder=arc[1]
    delta=shoulder-a
    distance=np.linalg.norm(delta)
    if distance<.001:return arc
    along=unit(delta)
    L=length[-1]
    links=length[1:-1]
    free=links.sum()
    # Falling back to an abruptly unmodified arc at full extension produces
    # a snap. Reserve bend only as far as the original pin permits.
    reserve=min(.034*free,.58*max(0.,free-np.linalg.norm(arc[-2]-shoulder)))
    limit_dot=(distance*distance+L*L-(free-reserve)**2)/(2*distance*L)
    if limit_dot>=1.:return arc
    if tangent@along<limit_dot:
        side=tangent-along*(tangent@along)
        if np.linalg.norm(side)<1.e-5:return arc
        tangent=limit_dot*along+np.sqrt(max(0.,1.-limit_dot**2))*unit(side)
    goal=a+L*tangent
    # Move only as much as the new approach tangent requires. Retain the
    # individual curvatures in the recorded bend. Picking a fresh plane
    # from the farthest link can flip the normal between adjacent frames.
    import armfold
    bend=goal-shoulder
    original=np.diff(arc[1:-1],axis=0)/links[:,None]
    v=armfold.close(original,links,bend)
    if np.linalg.norm(v.sum(0)-bend)<.0002:
        return np.vstack([arc[:2],shoulder+np.cumsum(v,axis=0),a])
    phi=arc[-2]-shoulder
    u=unit(phi)
    v=arc[2:-2]-shoulder
    height=v-np.outer(v@u,u)
    pole=height[np.argmax(np.linalg.norm(height,axis=1))]
    if np.linalg.norm(pole)<1.e-5:return arc
    side=axis(phi,bend)@unit(pole)
    direction=unit(bend)
    phase=.5-(np.cumsum(links)-.5*links)/free
    lo,hi=0.,5.8
    R=np.linalg.norm(bend)
    for _ in range(22):
        mid=(lo+hi)*.5
        theta=phase*mid
        if np.hypot(links@np.cos(theta),links@np.sin(theta))>R:lo=mid
        else:hi=mid
    v=links[:,None]*(np.cos(theta)[:,None]*direction+np.sin(theta)[:,None]*side)
    v=v@axis(v.sum(0),bend).T
    if np.linalg.norm(bend-v.sum(0))>.0003:return arc
    return np.vstack([arc[:2],shoulder+np.cumsum(v,axis=0),a])

def solve(p,arm,limit=.95,support=False):
    keys=['t%d_%d'%(arm,i) for i in range(10)]
    ix=[p.idx[k] for k in keys]
    arc=p.p[ix[:8]]
    length=np.linalg.norm(p.a.rel[ix[1:8]],axis=1)
    out=project(arc,length,p.weaponR,limit,support)
    if out is arc:return
    last=p.r[ix[7:]].copy()
    p.chain(keys[:8],out)
    for j,r in enumerate(last):p.point(keys[j+7],r)
