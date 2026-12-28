"""Fit a hanging tail independently of the left and right flight surfaces.

Use the radial cross-sections of the low appendage, then the arc length
of its medial line. Both the original capture and an offline correction
consume this same fit. A flat fan of feathers keeps the chord-based rig.
"""
import numpy as np
from scipy.ndimage import gaussian_filter1d


def smooth(u):
    u=np.clip(u,0.,1.)
    return u*u*(3.-2.*u)


def trace(verts,root,span):
    v=(verts-root)/span
    x,y,z=v.T
    # Only accept a slender feature with a distinct low tip behind the
    # breast. Do not follow a swept wing, a folded foot or a broad fan.
    d=np.linalg.norm(v,axis=1)
    distal=(x<-.061)&(z<-.132)&(np.abs(y)<.183)
    if distal.sum()<48:return
    end=np.quantile(d[distal],.993)
    if not .171<end<.425:return
    start=.086
    line=[]
    for t in np.linspace(start,end,int((end-start)/.009)+1):
        select=(np.abs(d-t)<.0065)&(x<-.015)&(z<-.075)&(np.abs(y)<.184)
        if line:
            select&=np.linalg.norm(v-line[-1],axis=1)<.041
        if select.sum()<5:return
        band=v[select]
        mid=np.median(band,axis=0)
        # Keep the hinge within the measured shell. Slanted sections
        # can move their geometric median well inside the sphere.
        line.append(mid*t/np.linalg.norm(mid))
        if t>.16 and np.quantile(np.linalg.norm(band-mid,axis=1),.85)>.036:return
    p=gaussian_filter1d(np.stack(line),.86,axis=0,mode='nearest')
    if p[-1,0]>-.061 or p[-1,2]>-.13 or np.abs(p[-1,1])<.036:return
    distance=np.r_[0.,np.cumsum(np.linalg.norm(np.diff(p,axis=0),axis=1))]
    if distance[-1]<.092 or distance[-1]>1.88*(end-start):return
    lengths=np.linspace(0,distance[-1],8)
    joints=np.column_stack([np.interp(lengths,distance,c) for c in p.T])
    return joints*span+root


def fit(meta,m):
    if not meta['spec'].get('winged') or 'sweep' in meta['aux']['wing']:return
    span=meta['size'][1]
    xyz=m['v']
    cloud=np.unique(np.round(xyz,4),axis=0)
    rest=np.asarray(meta['rest'])
    tail=trace(cloud,rest[0],span)
    if tail is None:return
    ids=[meta['names'].index('tail'+str(i)) for i in range(8)]
    # Calculate nearest arclength including the base. Smoothly introduce
    # full tail weight behind the hinge while retaining the breast.
    lines=np.diff(tail,axis=0)
    rel=xyz[:,None]-tail[:-1]
    t=np.clip(np.sum(rel*lines,axis=2)/np.sum(lines*lines,axis=1),0.,1.)
    dist=np.linalg.norm(rel-t[:,:,None]*lines,axis=2)/span
    u=np.argmin(dist,axis=1)
    rows=np.arange(len(u))
    param=t[rows,u]+u
    # Sections straddling the hinge keep a little of the root signal.
    trunk=(xyz-rest[0])/span
    radius=np.linalg.norm(trunk,axis=1)
    strength=(1.-smooth((dist[rows,u]-.028)/.038))*smooth((radius-.082)/.048)
    strength*=smooth((-trunk[:,2]-.059)/.047)*smooth((-trunk[:,0]-.004)/.033)
    j,w=m['joints'],m['weights']
    old=np.isin(j,ids)
    selection=(strength>0.)|np.any(old&(w>0.),axis=1)
    k=np.flatnonzero(selection)
    mask=old[k]
    base=np.zeros((len(k),len(rest)))
    np.add.at(base,(np.arange(len(k))[:,None],np.where(mask,0,j[k])),w[k])
    base*=1.-strength[k,None]
    for i in range(-1,9):
        r=np.abs(param[k]-i)
        kernel=np.where(r<1.,(4.-6.*r*r+3.*r**3)/6.,np.maximum(2.-r,0.)**3/6.)
        base[:,ids[min(7,max(0,i))]]+=kernel*strength[k]
    group=np.argsort(-base,axis=1)[:,:4]
    weights=np.take_along_axis(base,group,axis=1)
    weights/=weights.sum(axis=1,keepdims=True)
    if np.sum(weights[group==ids[-1]]>.19)<12:return
    if np.min(np.sum(base[:,ids],axis=0))<5.:return
    fins=[i for i,name in enumerate(meta['names']) if name.startswith('fin')]
    end=k[param[k]>5.5]
    end=end[strength[end]>.996]
    if len(end)<16:return
    peak=float(np.sum(np.isin(j[end],fins)*w[end],axis=1).max())
    j[k]=group
    w[k]=weights
    rest[ids]=tail
    meta['rest']=rest.tolist()
    settings=meta['aux']['wing']
    settings['tail']=float(np.linalg.norm(lines,axis=1).sum())
    note=dict(tip_lateral_cm=round(float(tail[-1,1]),3),
              rest_arc_cm=round(settings['tail'],3),vertices=int(len(k)),
              prior_wing_at_tip=round(peak,5),
              wing_at_tip=round(float(np.sum(np.isin(j[end],fins)*w[end],axis=1).max()),5))
    settings['sweep']=note
    return note


def revise(folder):
    """Carry the recorded rotations onto an improved tail in a private study."""
    import json
    ref=folder/'rig.json'
    receipt=folder/'sweep_capture.json'
    meta=json.loads(ref.read_text())
    if receipt.exists() and 'sweep' in meta['aux']['wing']:return
    with np.load(folder/'surface.npz') as surface:m=dict(surface)
    report=fit(meta,m)
    if report is None:raise ValueError("No distinct low tail to revise")
    receipt.write_text(ref.read_text())
    ref.write_text(json.dumps(meta,indent=2))
    np.savez(folder/'surface.npz',**m)
    print('Tail fit',report,flush=True)
