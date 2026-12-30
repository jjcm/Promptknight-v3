"""Separate humanoid arms from a second set of broad appendages on the back.

Work in the oriented rest frame, +X forward, Z up. A frontal outline can
hide the difference between a sleeve and a feather. On the welded surface,
a lateral cut can expose their separate attachments on both sides.
"""
from dataclasses import dataclass
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components, dijkstra


@dataclass
class Side:
    arm: np.ndarray
    rear: np.ndarray
    joints: np.ndarray


def _components(graph, region):
    take=np.flatnonzero(region)
    if not len(take):return []
    _,labels=connected_components(graph[take][:,take],directed=False)
    # Group once. Frayed edges and small islands can produce thousands of scraps.
    count=np.bincount(labels)
    starts=np.cumsum(count)-count
    order=take[labels.argsort(kind='stable')]
    return [order[i:i+n] for i,n in zip(starts,count) if n>=55]


def _reach(points,sign,graph,cut):
    x,y,z=points.T
    u=sign*y
    groups=_components(graph,u>cut)
    spans=[k for k in groups if u[k].min()<cut+.013 and u[k].max()>cut+.095]
    if len(spans)<2:return
    choices=[]
    for k in spans:
        end=np.quantile(u[k],.995)
        if not .236<end<.495 or not .32<z[k].min()<.72 or z[k].max()>.886:continue
        if np.ptp(x[k])>.176 or len(k)<90:continue
        # Trace a smooth downward or nearly horizontal branch from the shoulder.
        root=k[u[k]<cut+.034]
        tip=k[u[k]>end-.053]
        if min(len(root),len(tip))<9:continue
        high,low=np.median(z[root]),np.median(z[tip])
        if not (.56<high<.823 and -.034<high-low<.325):continue
        if np.ptp(z[root])>.164 or np.ptp(z[tip])>.157:continue
        depth=np.median(x[k])
        back=[g for g in spans if np.median(x[g])<depth-.035 and
              np.quantile(u[g],.98)>end+.016 and
              (z[g].max()>high+.093 or z[g].min()<low-.1)]
        if not back:continue
        rear=np.concatenate(back)
        if np.ptp(z[rear])<.238 or len(rear)<len(k)*.60:continue
        across=np.clip(end*.286,.083,min(cut-.019,.136))
        palm=end-.048
        wrist=palm-.036
        elbow=(across+wrist)*.50
        if elbow<cut-.015 or wrist<=cut+.022:continue
        def slice_at(t):
            near=k[np.abs(u[k]-max(t,cut+.012))<.015]
            if len(near)<7:return
            v=np.median(points[near],axis=0)
            v[1]=sign*t
            return v
        centers=[slice_at(t) for t in (cut+.012,elbow,wrist,palm)]
        if any(p is None for p in centers):continue
        shoulder,mid,cuff,hand=centers
        shoulder[1]=sign*across
        shoulder[2]+=np.clip((high-low)/(end-cut-.02),0.,1.25)*(cut+.012-across)
        lengths=np.linalg.norm(np.diff(centers,axis=0),axis=1)
        if not (.62<shoulder[2]<.84 and .07<min(lengths[:2]) and
                max(lengths[:2])<.242 and .025<lengths[2]<.085):continue
        choices.append(Side(k,rear,np.array(centers)))
    # Multiple plausible front branches need a different fitter.
    if len(choices)==1:return choices[0]


def separate(mesh,height):
    """Find matching foreground arms, independent of prompt text and UV cuts."""
    v=mesh['v']
    if height<=0 or np.ptp(v[:,1])<.62*height:return
    p,inv=np.unique(v.round(3),axis=0,return_inverse=True)
    p=p.astype(float)/height
    tri=inv.ravel()[mesh['f']]
    i,j=tri.ravel(),tri[:,[1,2,0]].ravel()
    graph=coo_matrix((np.ones(len(i)),(i,j)),shape=(len(p),len(p))).tocsr()
    graph=graph.maximum(graph.T)
    start,end=graph.nonzero()
    graph.data[:]=np.linalg.norm(p[start]-p[end],axis=1)
    graph.eliminate_zeros()
    for cut in (.14,.157,.175):
        sides=[_reach(p,sign,graph,cut) for sign in (1,-1)]
        if any(q is None for q in sides):continue
        right,left=sides
        mismatch=np.linalg.norm(right.joints-left.joints*[1,-1,1],axis=1)
        if mismatch.max()>.050:continue
        return sides,graph,cut,_legs(p,graph)


def _legs(points,graph):
    """A long robe can hide two complete, disconnected legs.

    Only the two sole-bearing components get to set the knee axis. A decorative
    spur near the ankle must have no vote, even if it is wider than the leg.
    """
    x,y,z=points.T
    groups=_components(graph,np.ones(len(z),dtype=bool))
    legs=[k for k in groups if z[k].min()<.012 and .32<z[k].max()<.56
          and .025<np.ptp(y[k])<.13 and np.ptp(x[k])>.055]
    if len(legs)!=2:return
    out=[]
    for k,sign in zip(sorted(legs,key=lambda k:-np.median(y[k])),(1,-1)):
        if np.mean(sign*y[k]>.002)<.90:return
        hip=np.quantile(z[k],.98)
        row=[]
        for level in (hip,hip*.54,.061):
            ring=k[np.abs(z[k]-level)<.024]
            if len(ring)<12:return
            pos=np.median(points[ring],axis=0)
            pos[2]=level
            row.append(pos)
        if not .02<abs(row[1][1])<.082:return
        out.append(np.array(row))
    if np.linalg.norm(out[0]-out[1]*[1,-1,1],axis=1).max()>.043:return
    return out


def install(rig):
    if rig.manual or rig.sleeves is not None or any(k in rig.aux for k in
           ('torso','low_tail','drape','collar')):return
    h=rig.size[2]
    solution=separate(rig.surface,h)
    if solution is None:return
    sides,graph,cut,legs=solution
    p=rig.p
    for i,(key,side) in enumerate(zip('RL',sides)):
        for name,xyz in zip(('shoulder','elbow','wrist','palm'),side.joints*h):
            # The existing segment map shares these endpoints.
            p[name+key][:]=xyz
        s=p['shoulder'+key]
        p['clavicle'+key][[0,2]]=s[[0,2]]
        delta=p['palm'+key]-p['wrist'+key]
        rig.aux['grip'][i]=float(np.linalg.norm(delta))
        rig.tip('palm'+key,p['palm'+key]+delta*.8)
    top=(p['shoulderR']+p['shoulderL'])*.5
    for key in 'RL':
        for n in ('clavicle','shoulder'):
            p[n+key][2]=top[2]
    rig.aux['shoulderZ']=float(top[2])
    rig.aux['separate_arms']=dict(cut=cut)
    if legs:
        for pair,key in zip(legs,'RL'):
            for n,pt in zip(('hip','knee','ankle'),pair):
                p[n+key][:]=pt*h
        p['pelvis'][:]=.5*(p['hipR']+p['hipL'])
        rig.aux['hipZ']=float(p['pelvis'][2])
        rig.aux['crotch']=float(p['pelvis'][2]-.048*h)
        rig.aux['separate_arms']['sole_axis']=True
    for name,t in [('waist',.41),('chest',.81)]:
        p[name][:]=p['pelvis']*(1-t)+top*t
    head=rig.v[(abs(rig.v[:,1])<.066*h)&(rig.v[:,2]>.86*h)]
    if len(head)>40:
        p['head'][0]=np.median(head[:,0])
        p['head'][2]=max(top[2]+.068*h,.862*h)
        rig.aux['headZ']=float(p['head'][2])
        rig.tip('head',p['head']+[0,0,.125*h])
    p['neck'][:]=top*.59+p['head']*.41
    return solution


def _ramp(t):
    t=np.clip(t,0.,1.)
    return t*t*(3.-2.*t)


def bind(rig,p,w,A):
    """Keep weights on the right branches, including the shoulder transition."""
    sides,graph,_,_=rig.arm_plan
    h=rig.size[2]
    # Extend the labels a short way inwards along the surface. A Euclidean
    # nearest-part test can jump from a fingertip to a feather behind it.
    d_arm,d_back=[dijkstra(graph,indices=np.concatenate([getattr(q,name) for q in sides]),
                  min_only=True,limit=.098) for name in ('arm','rear')]
    d_arm=np.minimum(d_arm,.1)
    d_back=np.minimum(d_back,.1)
    arm=_ramp((d_back-d_arm+.02)/.04)*_ramp((.087-d_arm)/.075)
    back=_ramp((d_arm-d_back+.02)/.04)*_ramp((.089-d_back)/.073)
    armcols=[rig.names.index(n+k) for k in 'RL' for n in ('clavicle','shoulder','elbow','wrist','palm')]
    # Suppress the old arm assignment on both the wings and their roots.
    transfer=w[:,armcols]*(1-arm[:,None])
    w[:,armcols]-=transfer
    w[:,rig.names.index('chest')]+=transfer.sum(axis=1)
    w*=1.-back[:,None]
    w[:,rig.names.index('chest')]+=back
    if rig.aux['separate_arms'].get('sole_axis'):
        # Loose boot decorations follow one lower leg as a single piece.
        for ids in _components(graph,np.ones(len(p),dtype=bool)):
            if p[ids,2].max()>.265*h or p[ids,2].min()<.013*h:continue
            if np.min(abs(p[ids,1]))<.025*h or np.mean(abs(p[ids,1]))>.18*h:continue
            key='R' if np.median(p[ids,1])>0 else 'L'
            w[ids]=0.
            w[ids,rig.names.index('knee'+key)]=1.
    first=w.copy()
    for _ in range(5):w=.22*first+.78*(A@w)
    return w


def contact_distances(names,rest,mesh):
    """Distance in scene units to vertices actually driven by each end joint."""
    v,w,j=(mesh[key] for key in ('v','weights','joints'))
    owner=j[np.arange(len(v)),w.argmax(1)]
    out={}
    for suffix in 'RL':
        for joint in ('palm','wrist'):
            name=joint+suffix
            k=names.index(name)
            driven=v[owner==k]
            if len(driven):
                out[name]=float(np.linalg.norm(driven-rest[k],axis=1).min())
    return out


def supported(distances,height,*,refit):
    # A broad mitten may surround a deep pivot, and a small cuff can entirely
    # share its neighbors' weights. Reserve the general stop for simultaneous
    # loss of both hands *and* both wrists. A new branch fit has a stricter
    # contract and must place each palm in reach of its own surface.
    if refit:
        return all(distances.get('palm'+s,np.inf)<.042*height for s in 'RL')
    return not (len(distances)==4 and min(distances.values())>.055*height)
