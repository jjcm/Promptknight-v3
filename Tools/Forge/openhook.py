"""Keep the end of a hooked tentacle clear of its moving upper arm in flight."""
import numpy as np
from scipy.ndimage import gaussian_filter1d,maximum_filter1d
from timing import vectors,matrices


def envelope(p,radius):
    """Distance to a short chain of overlapping spheres on the same skin."""
    a=p[:,:len(radius)]
    b=p[:,len(radius):]
    d=a[:,:,None,:]-b[:,None,:,:]
    d2=np.einsum('ijkl,ijkl->ijk',d,d)
    return (np.sqrt(d2.min(axis=2))-radius).min(axis=1)


def hooks(a):
    m=a.surface()
    v=m['v']
    w=m['weights']
    j=m['joints'].astype(int)
    for number in range(8):
        chain=np.array([a.index[f't{number}_{i}'] for i in range(10)])
        path=a.p[chain]
        radius=np.linalg.norm(path[:,:2],axis=1)
        if radius.max()-radius[-1]<.047*a.h or path[-1,2]-path[4,2]<.093*a.h:continue
        value=np.zeros(len(a.names))
        value[chain]=np.arange(10)
        member=np.sum(np.isin(j,chain)*w,axis=1)
        along=(value[j]*w).sum(1)
        reach=(member>.985)&(along>7.22)
        shaft=(member>.954)&(along>2.13)&(along<5.11)
        if np.count_nonzero(reach)<24 or np.count_nonzero(shaft)<26:continue
        # Skin both parts in the same material frame. Attachment is
        # determined by the actual fitted skin weights, including UVs.
        ids=np.flatnonzero(shaft|reach)
        coeff=np.zeros((len(ids),10,4))
        for k,i in enumerate(chain):
            mass=((j[ids]==i)*w[ids]).sum(1)
            coeff[:,k,:3]=(v[ids]-a.p[i])*mass[:,None]
            coeff[:,k,3]=mass
        coeff/=coeff[:,:,3].sum(1)[:,None,None]
        coeff=coeff.reshape(len(ids),-1)
        tip=np.flatnonzero(reach[ids])
        # Preserve the boundaries and inside of the hook. A small voxel
        # grid avoids oversampling finely tessellated suction cups.
        _,take=np.unique(np.rint(v[ids[tip]]/(.022*a.h)),axis=0,return_index=True)
        tip=tip[take]
        cells=[]
        radii=[]
        step=radius.max()*.042
        r=np.linalg.norm(v[ids,:2],axis=1)
        near=shaft[ids]
        for center in np.arange(np.percentile(r[near],5),np.percentile(r[near],96),step):
            sel=near&(np.abs(r-center)<step*.77)
            if sel.sum()<6:continue
            nodes=v[ids[sel]]
            mean=nodes.mean(0)
            d=nodes-mean
            axis=mean.copy()
            axis[2]=0.
            axis/=max(1.e-5,np.linalg.norm(axis))
            radius_here=np.percentile(np.linalg.norm(d-(d@axis)[:,None]*axis,axis=1),77)
            cells.append(coeff[sel].mean(0))
            radii.append(np.clip(radius_here,.022*a.h,.108*a.h))
        if len(cells)<4:continue
        cells=np.vstack([np.stack(cells),coeff[tip]])
        rest=np.concatenate([np.tile(np.eye(3),(10,1,1)),path[:,:,None]],axis=2)
        opened=cells@rest.transpose(0,2,1).reshape(-1,3)
        free=envelope(opened[None],np.array(radii))[0]
        if free<.017*a.h:continue
        yield number,chain,cells,np.array(radii),free


def open_arms(clip):
    if clip.actor.kind!='radial' or clip.gun>=0 or 'hooks' in clip.meta:return
    if clip.name not in ('jump','glide','fall'):return
    a=clip.actor
    if not hasattr(a,'spirals'):a.spirals=list(hooks(a))
    if not a.spirals:return
    log={}
    n=len(clip.poses)
    sigma=max(.61,min(3.,.032*n/clip.duration))
    mode='wrap' if clip.loop else 'nearest'
    for arm,chain,coeff,radius,free in a.spirals:
        ids=chain[4:]
        rest=a.rel[ids[1:]]
        r=np.stack([p.r[chain] for p in clip.poses])
        pos=np.stack([p.p[chain] for p in clip.poses])
        basis=r[:,4]
        local=vectors(basis.transpose(0,2,1)[:,None]@r[:,4:])
        def rotate(alpha):
            return basis[:,None]@matrices(local*(1.-alpha[:,None,None]))
        def gap(alpha):
            pose=rotate(alpha)
            r[:,4:]=pose
            pos[:,5:]=pos[:,4,None]+np.cumsum((pose[:,:-1]@rest[:,:,None])[:,:,:,0],axis=1)
            transform=np.concatenate([r,pos[:,:,:,None]],axis=3)
            points=coeff@transform.transpose(0,1,3,2).reshape(n,-1,3)
            return envelope(points,radius)
        baseline=gap(np.zeros(n))
        safe=min(.52*free,.024*a.h)
        if baseline.min()>safe:continue
        # Limit only the part of the measured bend which turns the tip
        # through the shaft. Work along the continuous arc from the open
        # side, since a tightly curled tip can emerge on the other side.
        lo=np.zeros(n)
        hi=np.ones(n)
        for alpha in np.arange(.125,1.,.125):
            lo=np.where(gap(np.full(n,alpha))<safe,alpha,lo)
        hi=np.minimum(1.,lo+.125)
        hi[(baseline>=safe)&(lo==0)]=0.
        for _ in range(5):
            mid=(lo+hi)*.5
            below=gap(mid)<safe
            lo=np.where(below,mid,lo)
            hi=np.where(below,hi,mid)
        effort=gaussian_filter1d(maximum_filter1d(hi,size=1+2*int(np.ceil(sigma*1.45)),mode=mode),
                                 sigma,mode=mode)
        effort=np.clip(effort,0.,1.)
        new=rotate(effort)
        final=gap(effort)
        for i,p in enumerate(clip.poses):
            if effort[i]<1.e-6:continue
            p.r[ids[1:]]=new[i,1:]
            p.p[ids[2:]]=pos[i,6:]
        log[str(arm)]=dict(before_cm=round(float(baseline.min()),3),after_cm=round(float(final.min()),3),
                           maximum_mix=round(float(effort.max()),4))
    if log:clip.meta['hooks']=log
