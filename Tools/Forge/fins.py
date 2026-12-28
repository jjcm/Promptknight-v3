"""Swim rig. Smooth missing wing samples along the fin as well as in time.
Keep the recorded bank, propagate a flexible tip, and constrain the belly height."""
import numpy as np
from scipy.ndimage import gaussian_filter1d
from timing import gaussian,polar,matrices,vectors,GAITS
from pose import mix,rx,ry,rz,SIDES
from feet import softlimit

def swim(clip,key):
    a=clip.actor
    if 'wing' in a.aux:
        from feathers import flight
        return flight(clip,key)
    span=a.size[1]
    moving=key in GAITS
    p,r=clip.matrices()
    n=len(p)
    hz=n/clip.duration
    sigma=np.clip(hz*.028,.86,2.75)
    smooth=lambda y:gaussian(y,sigma,clip.loop)
    base=vectors(polar(smooth(r[:,0])))
    base=softlimit(base,-.51,.51,.165)
    if key in ['left','right']:base[:,0]+=.18*(1 if key=='left' else -1)
    if key in ['run','sprint']:base[:,1]+=.048
    root=matrices(base)
    neutral=.272*span
    height=p[:,0,2]-a.p[0,2]
    center=np.median(height)
    target=neutral
    if key in ['crouch','crouch_walk']:target*=.54
    if key=='down':target=0.
    if key not in ['down','win']:
        height=target+softlimit(height-center,-.132*span,.142*span,.051*span)
    else:height=softlimit(height,-.065*span,.52*span,.031*span)
    loc=p[:,0].copy()
    loc[:,:2]=a.p[0,:2]+.103*span*np.tanh((loc[:,:2]-np.median(loc[:,:2],axis=0))/(.124*span))
    loc[:,2]=a.p[0,2]+height
    loc=smooth(loc)
    active=[*[('fin'+side,s) for side,s in SIDES],('tail',0)]
    for stem,s in active:
        ids=[a.index[stem+str(j)] for j in range(8)]
        local=r[:,0,None].transpose(0,1,3,2)@r[:,ids]
        q=vectors(local)
        if s:
            q[:,:,1]*=.36
            q[:,:,2]=softlimit(q[:,:,2],-.414,.414,.16)
            q[:,:,0]=softlimit(q[:,:,0],-1.31,1.31,.28)
        else:
            q[:,:,0]*=.29
            q=softlimit(q,-.92,.92,.34)
        q=gaussian_filter1d(smooth(q),.89,axis=1,mode='nearest')
        q[:,0]*=.62
        # Travel time down the fin survives occlusion in a rear view.
        for j in range(1,8):
            delay=max(1,round(hz*.017*j))
            lag=np.roll(q[:,max(0,j-2)],delay,axis=0)
            if not clip.loop:lag[:delay]=q[0,j-1]
            q[:,j]=mix(q[:,j],lag,.171)
        r[:,ids]=root[:,None]@matrices(q)
    k=a.index['head']
    r[:,k]=polar(smooth(r[:,k]))
    r[:,0]=root
    for i,f in enumerate(clip.poses):
        f.p[0]=loc[i]
        f.r=r[i]
        f.fk()
    low=np.stack([q.p[:,2].min() for q in clip.poses])
    clearance=(.006 if key=='down' else .053)*span
    correction=gaussian(np.maximum(0.,clearance-low),2.06,clip.loop)
    for i,f in enumerate(clip.poses):f.p[:,2]+=correction[i]
    if key=='down':
        # At rest the lowest point is often a fin edge or the manta's
        # belly between joints. Measure the actual skin on every frame.
        import envelope,feet
        body=envelope.measure(clip)[:,2]
        lift=-feet.smoother_min(np.minimum(body-.25,0.),2.45,clip.loop)
        for f,dz in zip(clip.poses,lift):f.p[:,2]+=dz
        clip.meta['belly_lift_cm']=round(float(lift.max()),4)
    if moving:
        clip.stride=float(span*dict(walk=1.59,crouch_walk=1.15,run=2.06,sprint=2.31,reverse=1.64,left=1.39,right=1.39)[key])
    return clip
