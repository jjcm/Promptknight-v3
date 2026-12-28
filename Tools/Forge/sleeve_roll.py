"""Carry forearm rotation down the sleeve without moving either end.

The actor's motion supplies the elbow and hand frames. Resolve the axial
part of their relative rotation only. Splitting that across two intermediate
links protects rigid cuffs from the loss of radius in linear skinning.
"""
import copy
import numpy as np
from scipy.spatial.transform import Rotation

SHARE=np.array([.408,.817])
CENTERS=np.array([.442,.822])


def ease(x,lower,upper):
    f=np.clip((x-lower)/(upper-lower),0.,1.)
    return f*f*(3.-2.*f)


def twist(q,axis):
    """Projected swing/twist decomposition, xyzw. Match FNightAnimator."""
    along=q[...,:3]@axis
    w=q[...,3]
    mag=along*along+w*w
    # The component is undefined for a half-turn about a cross axis.
    # Make q and -q identical and go to zero at both branch boundaries.
    sign=np.where(w<0.,-1.,1.)
    x=2.*np.arctan2(along*sign,np.abs(w))
    return x*ease(mag,.071,.311)*(1.-ease(np.abs(x),2.59,np.pi))


def roll(poses,e,w,axis):
    r=np.stack([p.r[[e,w]] for p in poses])
    q=Rotation.from_matrix(r[:,0].transpose(0,2,1)@r[:,1]).as_quat()
    return twist(q,axis)


def divide(a,e,w,axis,n):
    m=a.surface()
    js,wt=m['joints'],m['weights']
    total=((js==e)*wt).sum(1)
    t=((m['v']-a.p[e])@axis)/np.linalg.norm(a.rel[w])
    # Do not retarget the hand. Wrist, palm and fingers retain their
    # original pose. Give the proximal sleeve a clean lead into the cuff.
    amount=np.interp(t,[.088,*CENTERS],[0.,1.,2.])
    ids=np.flatnonzero((total>.00001)&(amount>.0001))
    if len(ids)<86:return
    weights=np.maximum(0.,1.-np.abs(amount[ids,None]-np.arange(3)))
    table=np.zeros((len(ids),n+2))
    row=np.arange(len(ids))[:,None]
    np.add.at(table,(row,js[ids]),wt[ids])
    table[:,[e,n,n+1]]=weights*total[ids,None]
    order=np.argsort(-table,axis=1)[:,:4]
    kept=np.take_along_axis(table,order,axis=1)
    js[ids]=order
    wt[ids]=kept/kept.sum(1,keepdims=True)
    return ids


def bake(a,clips):
    if a.kind!='biped' or not clips:return a,clips,{}
    out={};meta={}
    for side in 'LR':
        e,w=(a.index[k+side] for k in ['elbow','wrist'])
        span=np.linalg.norm(a.rel[w])
        if a.parent[w]!=e or span<7.5:continue
        axis=a.rel[w]/span
        angles={name:roll(track['poses'],e,w,axis) for name,track in clips.items()}
        peaks=[np.abs(v).mean() for k,v in angles.items() if k.startswith('aim_')]
        # A quiet aim can conceal a much deeper bend under the stock
        # during a swap or when bracing in the sand. Check the whole cut.
        # In linear blending an evenly split cuff loses more than a
        # quarter of its radius at a sustained 84 degree twist.
        if not peaks:continue
        if max(peaks)<1.15:
            def sustained(key):
                turn=np.abs(angles[key])
                length=float(clips[key].get('length',len(turn)/60.))
                span=max(2,round(.121*len(turn)/max(length,.001)))
                return len(turn)>=span and np.convolve(turn,np.ones(span)/span,'valid').max()>1.461
            if not any(sustained(k) for k in angles):continue
        n=len(a.names)
        if n+2>128:raise ValueError('Too many sleeve links')
        names=['roll'+side+str(i) for i in range(2)]
        assert not set(names).intersection(a.names)
        ids=divide(a,e,w,axis,n)
        if ids is None:continue
        if not out:out={key:dict(t,poses=[copy.copy(p) for p in t['poses']]) for key,t in clips.items()}
        a.names=list(a.names)+names
        a.index={name:i for i,name in enumerate(a.names)}
        a.parent=np.r_[a.parent,[e,e]]
        local=CENTERS[:,None]*a.rel[w]
        a.p=np.vstack([a.p,a.p[e]+local])
        a.rel=np.vstack([a.rel,local])
        stats={}
        for name,t in out.items():
            angle=angles[name]
            step=angle[:,None,None]*SHARE[None,:,None]*axis[None,None]
            spin=Rotation.from_rotvec(step.reshape(-1,3)).as_matrix().reshape(-1,2,3,3)
            for frame,r in zip(t['poses'],spin):
                base=frame.r[e]
                frame.p=np.vstack([frame.p,frame.p[e]+local@base.T])
                frame.r=np.concatenate([frame.r,base@r])
                frame.a=a
                frame.idx=a.index
            stats[name]=dict(median_deg=round(float(np.degrees(np.median(angle))),3),
                             max_deg=round(float(np.degrees(np.max(np.abs(angle)))),3))
        meta[side]=dict(names=names,station=CENTERS.tolist(),share=SHARE.tolist(),
                        vertices=len(ids),tracks=stats)
    # A quiet wrist can still have a folding elbow. Settle both wing
    # tips after choosing the independent roll links for each side.
    if getattr(a,'aux',{}).get('torso',{}).get('wing_mount'):
        import shortwing
        corrected={s:shortwing.feather_grip(a,s) for s in 'RL'}
        if any(corrected.values()):meta['feather_vertices']=corrected
    return a,out or clips,meta
