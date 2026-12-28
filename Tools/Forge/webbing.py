"""Repair a missing rear arm on a nearly bilateral eight-armed reconstruction.

Only for the specific pattern of three visible pairs and zero or one rear
limb. Retain the face and costume, angularly redistribute the existing arm
fan, and graft from the model's own painted back arms under the web.
All changes are made to the bind geometry before training or filming.
"""
import numpy as np
from scipy.interpolate import CubicHermiteSpline
from studio import normalize

def smooth(x):
    y=np.clip(x,0,1)
    return y*y*(3.-2.*y)

def angle(x):
    return (x+np.pi)%(2.*np.pi)-np.pi

def morph(v,n,op):
    # Inverse-transpose normals for a continuous nonlinear warp.
    dx=.004
    pos=op(v)
    jac=np.stack([(op(v+d)-op(v-d))/(2.*dx) for d in np.eye(3)*dx],axis=1)
    if not np.isfinite(jac).all() or np.linalg.det(jac).min()<.051:
        raise ValueError('A web repair would fold the surface')
    changed=normalize(np.linalg.solve(jac,n[:,:,None])[:,:,0])
    return pos,changed

def process(rig,centers):
    m=rig.surface
    v,n,f=m['v'],m['n'],m['f']
    x,y,z=v.T
    h=rig.size[2]
    radius=np.hypot(x,y)
    reach=np.quantile(radius,.999)
    if not (.62<reach/h<1.68):raise ValueError('Not a compact fan')
    theta=np.arctan2(y,x)
    cuff=theta[(z<h*.38)&(radius>reach*.535)&(radius<reach*.84)]
    measured=[]
    for root in centers:
        values=cuff[abs(angle(cuff-root))<.281]
        if len(values)<38:raise ValueError('Missing branch in second cross-section')
        measured.append(root+np.median(angle(values-root)))
    # Index around the mantle from the two forward grips to the back.
    src=np.sort(np.mod(measured,2*np.pi))
    pairs=np.r_[src[:3],src[-3:]-2*np.pi]
    if np.any(abs(pairs-np.radians([28,87,140,-140,-87,-28]))>.309):
        raise ValueError('No bilateral front fan')
    if len(src)==7 and abs(src[3]-np.pi)>.146:
        raise ValueError('Only a centre rear arm can be paired')
    if np.min(np.diff(np.r_[src,src[0]+np.pi*2]))<.509:
        raise ValueError('Overlapping branch candidates')
    stations=np.arange(8)*np.pi/4+np.pi/8
    dst=np.delete(stations,[4] if len(src)==7 else [3,4])
    # Shift each centreline in a single piece. Let the unoccupied space
    # between branches absorb most of the compression or expansion.
    sx=np.r_[src[-1]-2*np.pi,src,src[0]+2*np.pi]
    sy=np.r_[dst[-1]-2*np.pi,dst,dst[0]+2*np.pi]
    curve=CubicHermiteSpline(sx,sy-sx,np.zeros_like(sy))
    def turn(p):
        r=np.hypot(*p[:,:2].T)
        t=np.mod(np.arctan2(p[:,1],p[:,0]),np.pi*2)
        alpha=smooth((r-.21*h)/(.265*h))*smooth((.52*h-p[:,2])/(.181*h))
        q=t+alpha*curve(t)
        return np.stack((r*np.cos(q),r*np.sin(q),p[:,2]),axis=-1)
    moved,normal=morph(v,n,turn)
    out=dict(v=[moved],n=[normal],uv=[m['uv']],f=[f])
    info=[]
    # Placement of the root is referenced to the actual centre of the
    # underside. TRELLIS can leave a cavity underneath the central mantle.
    center=z[(radius<.153*h)&(z<.387*h)]
    if len(center)<30:raise ValueError('Missing central web')
    pivot=np.clip(np.quantile(center,.81)+.035*h,.143*h,.269*h)
    for donor,index in ([(3,4)] if len(src)==7 else [(2,3),(3,4)]):
        origin=src[donor]
        dest=stations[index]
        u=np.array([np.cos(origin),np.sin(origin),0.])
        b=np.array([-u[1],u[0],0.])
        along=v@u
        perp=v@b
        length=np.quantile(along,.999)
        if length<.60*reach:raise ValueError('Rear arm is too short')
        # Choose a clean narrow cross-section distal to the bell or skirt.
        cut=.543*length
        valid=(along>cut)&(abs(perp)<along*.32)&(z<h*.455)
        faces=f[np.all(valid[f],axis=1)]
        ids,inv=np.unique(faces.ravel(),return_inverse=True)
        if len(ids)<320:raise ValueError('Insufficient donor tissue')
        t=along[ids]
        band=(t<cut+.053*h)
        if np.count_nonzero(band)<12:raise ValueError('Sparse donor cross section')
        dv=perp[ids][band]
        dh=z[ids][band]
        low,high=np.quantile(dh,[.02,.98])
        mid=.5*(high+low)
        shift=(np.quantile(dv,.02)+np.quantile(dv,.98))*.5
        if high-low>.345*h:raise ValueError('Arm base not clear of the mantle')
        forward=np.array([np.cos(dest),np.sin(dest),0.])
        side=np.array([-forward[1],forward[0],0.])
        up=np.array([.0,.0,1.])
        # Reuse the same physical texels including normal and roughness.
        # Taper the graft into the web, preserving the distal curl exactly.
        def graft(p):
            s=p@u
            q=(s-cut)/(.232*length)
            mask=1.-smooth(q)
            ramp=np.maximum(1.-q,0.)
            station=s-(cut-.072*h)*ramp**2*(1.+1.82*np.maximum(q,0.))
            spread=(.77+.23*smooth(q))*(.34+.66*smooth((station-.125*h)/(.256*h)))
            lateral=(p@b-shift*mask)*spread
            elevation=p[:,2]+mask*(pivot-mid)+(spread-1.)*(p[:,2]-mid)
            return station[:,None]*forward+lateral[:,None]*side+elevation[:,None]*up
        new,norm=morph(v[ids],n[ids],graft)
        # All cut edges must finish inside the central body, never outside
        # the web. Keep the material seams split as in the original donor.
        inside=np.zeros(len(v),bool)
        inside[ids]=True
        rim=f[~np.all(inside[f],axis=1)&np.any(inside[f],axis=1)]
        rim=np.unique(rim[inside[rim]])
        ends=new[np.searchsorted(ids,rim)]
        if len(ends) and np.quantile(np.hypot(*ends[:,:2].T),.99)>.24*h:
            raise ValueError('The cut misses the shared web')
        info.append(dict(donor=int(donor),source=ids.tolist(),degrees=round(float(np.degrees(dest)),3),
                         vertices=len(ids),root_height_cm=float(pivot)))
        out['f'].append((inv.reshape((-1,3))+sum(map(len,out['v']))).astype(f.dtype))
        out['uv'].append(m['uv'][ids])
        out['v'].append(new)
        out['n'].append(norm)
    for name,parts in out.items():m[name]=np.concatenate(parts)
    rig.v=m['v']
    rig.size=np.ptp(rig.v,axis=0)
    rig.aux['repair']=dict(type='posterior_graft',rawBranches=len(src),grafts=info,originalVertices=len(v),
                           sourceAngles=np.degrees(src).tolist())

def collar(rig,points):
    """Keep low-set eyes on the moving mantle above the flexible neck.

    A broad base of the mantle can extend far over the arm ring. Keep
    the front patch continuous through the eyes and the returning edge
    of the bell, leaving the underside and outer coils independent.
    """
    h=rig.size[2]
    offset=rig.aux.get('sightline',{}).get('offset',[0.,0.,0.])
    amount=np.clip(-offset[2]/.193,0.,1.)
    x,y,z=(points/h).T
    width=np.hypot(x+.078,y)
    # Keep the transition mostly horizontal at the front. Moving the
    # entire underside with the face would tug on the web in a turn.
    support=(1.-smooth((width-.37)/.146))*smooth((x+.33)/.27)
    support*=amount*smooth((z-.194)/.099)
    return support


def distal_arc(arc,dist,outer,h):
    """Calibrate the last four steps only if this branch has its own observed cap."""
    if np.count_nonzero(outer)<96:return arc
    cap=np.quantile(dist[outer],.93)
    if arc[2]+.132*h<cap<arc[-1]-.002*h:
        span=(cap-arc[2])/(arc[-1]-arc[2])
        if span>.57:
            arc=arc.copy()
            arc[3:]=arc[2]+(arc[3:]-arc[2])*span
    return arc


def layers(rig,points,coarse,neighbors,faces):
    """Attach a collar to the mantle and track distance along each coiling arm.
    A straight closest-bone assignment jumps from the shaft to the curled tip
    as soon as they touch. Use a single smooth local arc coordinate instead.
    """
    from scipy import sparse
    from scipy.spatial import cKDTree
    h=rig.size[2]
    x,y,z=points.T
    radius=np.hypot(x,y)
    azimuth=np.arctan2(y,x)
    angles=np.array(rig.aux['angles'])
    reach=rig.aux['reach']
    out=np.zeros_like(coarse)
    # One arm may be fully overhead while its neighbour remains on the
    # floor. Do not blend that entire rotation into a bell on the centreline.
    waist=smooth((z/h-.134)/.205)
    core=smooth((z/h-.365)/.146)
    steady=collar(rig,points)
    core+=steady*(1.-core)
    out[:,0]=(1.-waist)*(1.-core)
    out[:,1]=waist*(1.-core)
    out[:,2]=core
    arm=np.zeros_like(out)
    edges=np.unique(np.sort(np.vstack([faces[:,[0,1]],faces[:,[1,2]],faces[:,[2,0]]]),axis=1),axis=0)
    lengths=np.linalg.norm(points[edges[:,0]]-points[edges[:,1]],axis=1)
    graph=sparse.coo_matrix((lengths,edges.T),shape=(len(points),len(points))).tocsr()
    graph=graph+graph.T
    for i,theta in enumerate(angles):
        keys=[rig.names.index(f't{i}_{j}') for j in range(10)]
        axis=rig.bind[keys]
        far=np.max(np.hypot(*axis[:,:2].T))
        delta=np.abs(angle(azimuth-theta))
        weight=1.-smooth((delta-.088)/.294)
        active=(weight>0)&(z<h*.51)&(radius>far*.152)
        part=points[active]
        xdir=np.array([np.cos(theta),np.sin(theta),0.])
        u=part@xdir
        r=u/far
        a=axis[:-1]
        b=np.diff(axis,axis=0)
        residual=part[:,None]-a[None]
        t=np.clip(np.sum(residual*b[None],axis=2)/np.sum(b*b,axis=1),0.,1.)
        d=np.sum((residual-b[None]*t[:,:,None])**2,axis=2)
        # Distinguish the underside from the returning curl. The upper
        # branch of a tight spiral frequently lies above link four.
        if axis[-1,2]-axis[5,2]>.086*h:
            height=part[:,2]-axis[5,2]
            upper=smooth((height-.281*(axis[-1,2]-axis[5,2]))/(.379*(axis[-1,2]-axis[5,2])))
            portion=upper*smooth((r-.616)/.099)
            d[:,:6]+=(.51*h*portion[:,None])**2
            d[:,7:]+=(.178*h*(1.-portion[:,None]))**2
        prob=np.exp(-(d-d.min(1,keepdims=True))/(.042*h)**2)
        fit=np.sum((np.arange(len(a))+t)*prob,axis=1)/np.sum(prob,axis=1)
        # Measure distance *around* the sucker side as well as along the
        # silhouette. A hook returning above a lower section keeps the same
        # label even when the radial cross-section contains three surfaces.
        origin=axis[3]@xdir
        seed=active&(abs(points@xdir-origin)<h*.017)&(z<.225*h)
        if np.count_nonzero(seed)>=6:
            dist=sparse.csgraph.dijkstra(graph,indices=np.flatnonzero(seed),min_only=True)[active]
            loc=np.isfinite(dist)&(dist<1.32*far)
            if loc.sum()>260 and np.count_nonzero(loc&(r>.89))>45:
                if np.any(~loc):
                    near=cKDTree(points[active][loc]).query(points[active][~loc])[1]
                    dist[~loc]=dist[loc][near]
                steps=np.r_[0,np.cumsum(np.linalg.norm(b[3:],axis=1))]
                # Median arclengths at the measured joints also account for
                # the increasing proportion of outer surface on a sharp turn.
                arc=steps.copy()
                for j,locate in enumerate(axis[4:],1):
                    norm=np.linalg.norm(points[active]-locate,axis=1)
                    indices=np.argpartition(norm,48)[:48]
                    measured=np.median(dist[indices])
                    arc[j]=max(arc[j-1]+.034*h,np.clip(measured,steps[j]-.08*h,steps[j]+.11*h))
                # The final two rest joints can lie farther along a curl
                # than the actual path along its skin. Calibrate that end
                # against the observed distal cap. Ignore points reassigned
                # from a different connected component, the mantle and other
                # arms. Leave the measured root and grip spacing alone.
                distal=loc&(r>.734)&(weight[active]>.52)
                arc=distal_arc(arc,dist,distal,h)
                intrinsic=np.interp(dist,arc,np.arange(3,10))
                # Hairline seams can shift a surface distance. Blend through
                # the first portion of the near-straight segment only.
                fit=intrinsic
        longitudinal=np.interp(u,axis[:6]@xdir,np.arange(6))
        blend=smooth((r-.553)/.186)
        u=longitudinal*(1.-blend)+fit*blend-.50
        idx=weight[active]
        for j in range(-2,12):
            q=np.abs(u-j)
            part=np.where(q<1,(4.-6.*q*q+3.*q*q*q)/6.,np.maximum(2.-q,0.)**3/6.)
            arm[active,keys[min(9,max(0,j))]]+=part*idx
    w=arm.sum(1)
    # Cuffs can hang between neighbouring arms. Attenuate the middle of
    # the gap even when the upper parts of the two branches touch.
    factor=smooth((radius/reach-.205)/.324)
    capacity=1.-smooth((z/h-.121)/.173)*(1.-smooth((radius/reach-.343)/.207))
    gate=factor*capacity*(1.-smooth((z/h-.405)/.104))
    strength=np.minimum(1.,w*(1.24+2.6*smooth((radius/reach-.37)/.189)))*gate*(1.-steady)
    out*=1.-strength[:,None]
    out+=arm*(strength/np.maximum(w,1.e-7))[:,None]
    # Diffuse only through actual mesh edges, so arms crossing in a
    # projection do not acquire each other's weights.
    smooth_weights=out
    for _ in range(13):smooth_weights=.116*out+.884*(neighbors@smooth_weights)
    return smooth_weights/np.maximum(smooth_weights.sum(1,keepdims=True),1.e-8)
