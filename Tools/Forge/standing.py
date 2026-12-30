"""Resolve the standing pose before placing joints. Operates on the new skin only."""
import numpy as np
import scipy.sparse as sp
from scipy.spatial import cKDTree
import cv2

def parts(v,f,h):
    """Ignore UV seams without changing the mesh or its original indices."""
    dummy,inv=np.unique(np.round(v/(h*1.e-5)).astype('int32'),axis=0,return_inverse=True)
    inv=inv.ravel()
    uv=inv[f]
    graph=sp.coo_matrix((np.ones(uv.size,'u1'),(uv.ravel(),np.roll(uv,1,axis=1).ravel())),shape=(len(dummy),)*2)
    count,part=sp.csgraph.connected_components(graph,directed=False)
    return count,part[inv]


def separated(v,f):
    """Measure large disconnected parts of a body in centimetres.

    Weight by surface area so UV splits and dense ornamental tessellation
    cannot turn a loose accessory into the main body. Tiny accidental
    islands, nearby articulation gaps and seams do not count. Distances
    are nearest vertex samples, only used on dense reconstructions.
    """
    size=np.ptp(v,axis=0)
    span=float(size.max())
    if not np.isfinite(v).all() or size[2]<=0 or not len(f):raise ValueError('Empty sculpture')
    count,group=parts(v,f,size[2])
    if count==1:return []
    p,q,r=v[f].transpose(1,0,2)
    area=np.linalg.norm(np.cross(q-p,r-p),axis=1)
    if area.sum()==0:raise ValueError('Empty surface')
    shares=np.bincount(group[f[:,0]],weights=area/area.sum(),minlength=count)
    main=np.argmax(shares)
    candidates=np.flatnonzero(shares>=.015)
    if len(candidates)<2:return []
    findings=[]
    for i in candidates:
        if i==main:continue
        points=v[group==i]
        length=float(np.ptp(points,axis=0).max())
        if length<span*.18:continue
        # A shin can be attached via a separate thigh, never directly to
        # the trunk. Test the distance to its closest neighbour.
        gap=float(cKDTree(v[group!=i]).query(points)[0].min())
        if gap/span<.035:continue
        findings.append(dict(surface_fraction=round(float(shares[i]),5),span_cm=round(length,3),
            gap_cm=round(gap,3),relative_gap=round(gap/span,5)))
    return sorted(findings,key=lambda v:v['surface_fraction'],reverse=True)


def strip_stage(mesh):
    """TRELLIS sometimes interprets a cast shadow as detached geometry.
    Discard only a thin horizontal plate spanning both axes under the subject.
    Reindex vertices as a unit so the original UV islands stay intact.
    """
    v,f=mesh['v'],mesh['f']
    z=v[:,2]-np.min(v[:,2])
    h=np.max(z)
    if h<1.e-6:raise ValueError('Empty sculpture')
    count,group=parts(v,f,h)
    lo,hi=np.full(count,np.inf),np.full(count,-np.inf)
    np.minimum.at(lo,group,z)
    np.maximum.at(hi,group,z)
    width=np.ptp(v[:,:2],0)
    remove=np.zeros(count,bool)
    for i in np.where((hi<.052*h)&(hi-lo<.018*h)&(np.bincount(group)>15))[0]:
        span=np.ptp(v[group==i,:2],0)
        if (span>.29*h).all() and (span>.38*width).all():
            remove[i]=True
    # A thin circular base can be joined to one foot. Detect a single
    # planar group over a large area, retain any triangles directly under
    # a leg. Never remove a foot just because its sole is flat.
    keep_faces=np.ones(len(f),bool)
    if not np.any(remove):
        t=(v[f]-[0,0,v[:,2].min()])/h
        ns=np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0])
        dz=np.ptp(t[:,:,2],axis=1)
        flat=(dz<.00095)&(t[:,:,2].max(1)<.029)&(np.abs(ns[:,2])>.981*np.linalg.norm(ns,axis=1))
        heights=np.rint(2200*t[:,:,2].mean(1)).astype(int)
        area=np.abs(ns[:,2])*.5
        hist=np.bincount(heights[flat],weights=area[flat])
        if not len(hist) or hist.max()<.147:return None
        level=hist.argmax()/2200.
        plate=(np.abs(t[:,:,2]-level).max(1)<.0025)
        if not (np.ptp(t[plate,:,:2].reshape(-1,2),0)>.35).all():return None
        above=(z/h>level+.004)&(z/h<level+.028)
        if not np.any(above):return None
        near=cKDTree(v[above,:2]/h).query(v[:,:2]/h)[0]<.019
        keep_faces=~plate | near[f].all(1)
        if np.count_nonzero(~keep_faces)<50:return None
    keep=~remove[group]
    if keep.mean()<.91:
        # Tessellation density is unrelated to thickness. A cast shadow can
        # use more vertices than several legs yet be thinner than a painted
        # outline. Require a detached sheet at ground level and a dominant,
        # complete subject reaching that same floor. Keep the conservative
        # rejection for plinths, raised props and ambiguous disconnected parts.
        main=int(np.argmax(np.bincount(group[keep],minlength=count)))
        sheet=(keep.mean()>=.68 and np.all(hi[remove]<.003*h) and
               np.sum(group==main)>=.9*np.sum(keep) and not remove[main] and
               lo[main]<.007*h and hi[main]>.97*h and
               np.all(np.ptp(v[group==main,:2],0)>.73*width))
        if not sheet:raise ValueError('The reference includes a large base')
    # A reconstructed shadow sometimes leaves a few white triangles
    # beside the plate. Only retire actually detached slivers sharing
    # its plane and tone. A foot, a coloured detail or a real accessory
    # may be small, or low, or pale in isolation.
    if remove.sum()==1 and 'tex' in mesh:
        slab=int(np.argmax(remove))
        face_group=group[f[:,0]]
        candidates=np.flatnonzero((np.bincount(face_group,minlength=count)<=4)&
                                   (hi<.012*h)&(hi-lo<.0006*h)&
                                   (lo>=lo[slab]-.0006*h)&(hi<=hi[slab]+.0006*h))
        tex=mesh['tex']
        def pigment(i):
            uv=mesh['uv'][f[face_group==i]].mean(axis=1)
            if not len(uv) or not np.all(np.isfinite(uv)&(uv>=0)&(uv<=1)):return
            x,y=np.rint(uv*(np.array(tex.shape[1::-1])-1)).astype(int).T
            colors=tex[y,x,:3]
            grey=(colors.min(1)>138)&(np.ptp(colors,axis=1)<22)
            if grey.mean()>.96:return np.median(colors,axis=0)
        if 0<len(candidates)<=48 and (tone:=pigment(slab)) is not None:
            for i in candidates:
                if np.ptp(v[group==i,:2],axis=0).max()>.078*h:continue
                other=pigment(i)
                if other is not None and np.max(np.abs(other-tone))<=22:remove[i]=True
            keep=~remove[group]
    retain=keep[f].all(1)
    retain&=keep_faces
    keep[:]=False
    keep[f[retain]]=True
    remap=np.cumsum(keep)-1
    for key in ('v','n','uv'):mesh[key]=np.ascontiguousarray(mesh[key][keep])
    mesh['f']=np.ascontiguousarray(remap[f[retain]],dtype=np.int32)
    return dict(parts=int(remove.sum()),vertices=int((~keep).sum()),faces=int((~retain).sum()))

def low_pads(v):
    """A short dog's breast or low-hanging coat can join both shins.
    Require the same four separate footprints at several lower sections.
    Reject claws, a bridge at ground level and any ambiguous fifth foot.
    """
    sections=[]
    for z in (.009,.017,.026,.034):
        p=v[np.abs(v[:,2]-z)<.010,:2]
        if len(p)<96:continue
        cell=np.rint((p-p.min(0))*180+6).astype('i4')
        if cell.max()>1600:continue
        mask=np.zeros(cell.max(0)+8,'u1')
        mask[tuple(cell.T)]=1
        labels=cv2.connectedComponents(cv2.dilate(mask,np.ones((7,7),'u1')))[1][tuple(cell.T)]
        parts=[]
        for label in np.unique(labels):
            a=p[labels==label]
            if len(a)<18:continue
            width=np.ptp(a,0)
            if max(width)<.044:continue
            if min(width)<.032 or np.linalg.norm(width)>.39:break
            parts.append(np.quantile(a,[.06,.94],axis=0).mean(0))
        else:
            if len(parts)!=4:continue
            a=np.array(parts)
            a=a[a[:,0].argsort()]
            if a[2,0]-a[1,0]<.25:continue
            a=np.vstack([pair[np.argsort(-pair[:,1])]for pair in (a[:2],a[2:])])
            if (a[::2,1]-a[1::2,1]).min()<.125:continue
            if (a[2:,0]-a[:2,0]).mean()<.343:continue
            sections.append((a,z))
    if len(sections)>=3 and sections[0][1]<.01:
        feet=np.stack([a for a,z in sections])
        anchor=np.median(feet,axis=0)
        if np.linalg.norm(feet-anchor,axis=2).max()<.052:
            return anchor,sections[1][1]
    raise ValueError("Four separate lower legs could not be resolved")


def pads(v):
    """Infer four ankle seeds from a stack of sections through the shins.
    Even a slightly lifted paw has a trace above the contact plane. Do not
    seed a k-means with each quadrant; an extended foot can cross the axis.
    v is normalized by height and already approximately forward.
    """
    choices=[]
    for z in (.073,.096,.116,.136,.157,.179,.056,.047):
        p=v[np.abs(v[:,2]-z)<.024]
        if len(p)<100:continue
        q=np.rint((p[:,:2]-p[:,:2].min(0))*171+8).astype('i4')
        if q.max()>1600:continue
        map=np.zeros(q.max(0)+9,'u1')
        map[tuple(q.T)]=1
        ids=cv2.connectedComponents(cv2.dilate(map,np.ones((7,7),'u1')))[1][tuple(q.T)]
        part=[]
        for j in np.unique(ids):
            region=p[ids==j,:2]
            if len(region)<14:continue
            center=np.quantile(region,[.06,.94],axis=0).mean(0)
            width=np.linalg.norm(np.ptp(region,0))
            if width>.39 or width<.028:continue
            part.append((len(region),*center))
        if len(part)<4:continue
        q=np.array(sorted(part,reverse=True)[:4])
        q=q[q[:,1].argsort()]
        q=np.vstack([c[np.argsort(-c[:,2])] for c in [q[:2],q[2:]]])
        # staggered walk, hand painted fur and boots are all acceptable.
        if np.min(q[::2,2]-q[1::2,2])<.049:continue
        span=(q[2:,1]-q[:2,1]).mean()
        if span<.343:continue
        score=abs(z-.09)+np.exp(-q[:,0].min()/42.)*.053
        choices.append((score,q[:,1:],z))
    if not choices:return low_pads(v)
    return min(choices,key=lambda k:k[0])[1:]

def level(v):
    """Use the line between the midpoints of each ankle pair as the
    anterior axis. Resolve perspective drift with the upper trunk."""
    from scipy.optimize import minimize
    import math
    h=np.ptp(v[:,2])
    p=v/h
    pairs,z=pads(p)
    mid=(pairs[::2]+pairs[1::2])*.5
    nose=mid[1]-mid[0]
    theta=-np.arctan2(nose[1],nose[0])
    body=p[(p[:,2]>.49)&(p[:,2]<.89)]
    if len(body)<45:raise ValueError("Trunk missing")
    sample=body[np.random.default_rng(173).choice(len(body),min(960,len(body)),replace=False)]
    tree=cKDTree(body)
    def score(q):
        a,d=q
        n=np.array([math.sin(a),math.cos(a),0.])
        err=tree.query(sample-2*(sample@n-d)[:,None]*n)[0]
        return np.mean(np.minimum(err,.07))+.057*np.mean(np.abs(mid@n[:2]-d))+.004*abs(a)
    # A slightly asymmetric pack or collar can bias a reflection. Compare
    # it only to a small bounded range around the support baseline.
    trials=[]
    for a in np.linspace(theta-.14,theta+.14,13):
        n=np.array([np.sin(a),np.cos(a)])
        d=np.mean(mid@n)
        for offset in (-.035,0,.035):
            trials.append((score((a,d+offset)),a,d+offset))
    err,a,d=min(trials)
    sol=minimize(score,[a,d],method='Powell',bounds=[(a-.051,a+.051),(d-.032,d+.032)],options=dict(maxiter=7))
    a,d=sol.x
    rot=np.array([[np.cos(a),-np.sin(a),0],[np.sin(a),np.cos(a),0],[0,0,1]])
    ref=pairs@rot[:2,:2].T
    off=np.array([ref[:,0].mean(),d,0])
    return rot,h*off,ref-off[:2],z

def ease(x):
    y=np.clip(x,0,1)
    return y*y*(3.-2.*y)

def settle(mesh,v,reference,base):
    """Repose the lower limbs of a staggered stance with a small as-rigid-as-
    possible solve. Use a lattice of occupied positions rather than the UV
    graph. A stray tuft of fur next to a paw should follow the leg too."""
    pts=v[:,:2]
    dist=np.linalg.norm(pts[:,None]-reference[None],axis=2)
    label=np.argmin(dist,1)
    pad=[]
    for i,seed in enumerate(reference):
        mask=(dist[:,i]<.161)&(label==i)
        low=v[mask,2].min()
        points=v[mask&(v[:,2]<low+.049)]
        if low>.137 or len(points)<22:raise ValueError('Raised pad beyond neutral reach')
        p=np.quantile(points,[.08,.92],axis=0).mean(0)
        p[2]=low
        pad.append(p)
    pad=np.stack(pad)
    # Keep a small authored lead, never reproduce an entire stride in bind.
    wanted=pad.copy()
    for start in (0,2):
        side=slice(start,start+2)
        group=pad[side]
        mid=group.mean(0)
        lead=np.clip((group[0,0]-group[1,0])*.5,-.023,.023)
        width=np.clip((group[0,1]-group[1,1])*.5,.112,.228)
        wanted[side]=np.array([[mid[0]+lead,width,0],[mid[0]-lead,-width,0]])
    delta=wanted-pad
    if abs(delta).max()>.294:raise ValueError('Overextended paw')
    if abs(delta).max()<.024 and pad[:,2].max()<.011:return dict(shift=0)
    return apply_stance(mesh,v,reference,pad,wanted)

def replay(mesh, height, stance):
    """Apply the recorded paw constraints to a second surface of the same sculpt."""
    pad=np.asarray(stance.get("source"),dtype=float)
    wanted=np.asarray(stance.get("target"),dtype=float)
    if (pad.shape!=(4,3) or wanted.shape!=(4,3) or not np.isfinite([pad,wanted]).all()
            or not np.isfinite(height) or height<=0 or
            abs(np.abs(wanted-pad).max()-stance["shift"])>1.1e-5):
        raise ValueError("Unverified paw constraints")
    v=mesh["v"]/height
    # Use foot centres instead of finding new ankle positions on the
    # denser coat. The constraints remain those of the original bind.
    receipt=apply_stance(mesh,v,pad[:,:2],pad,wanted)
    mesh["v"]=v*height
    return receipt

def apply_stance(mesh,v,reference,pad,wanted):
    from scipy.sparse.linalg import factorized
    delta=wanted-pad
    if abs(delta).max()>.294:raise ValueError("Overextended paw")
    # Only build the domain below the spine. 26 neighbours supply diagonal
    # shear constraints. Surface filaments share the surrounding cage.
    pitch=.024
    active=v[:,2]<.536
    p=v[active]
    coarse=np.unique(np.rint(p/pitch).astype(int),axis=0)
    nodes=coarse*pitch
    tree=cKDTree(nodes)
    edges=tree.query_pairs(pitch*1.77,output_type="ndarray")
    a,b=edges.T
    d=nodes[a]-nodes[b]
    w=1./(np.sum(d*d,1)/pitch**2)
    idx=np.arange(len(edges))
    grad=sp.coo_matrix((np.r_[w,-w],(np.r_[a,b],np.r_[idx,idx])),shape=(len(nodes),len(edges))).tocsr()
    B=sp.coo_matrix((np.tile([1.,-1.],(len(edges),1)).ravel(),(np.repeat(idx,2),edges.ravel())),shape=(len(edges),len(nodes))).tocsr()
    z=nodes[:,2]
    spread=np.linalg.norm(nodes[:,None,:2]-reference[None],axis=2)
    j=spread.argmin(1)
    proximity=1.-ease((spread.min(1)-.134)/.087)
    tip=proximity*(1.-ease((z-pad[j,2]-.062)/.093))
    upper=ease((z-.291)/.137)
    stiff=.0009+tip*9.+upper*14.
    local=nodes+delta[j]*(1.-upper[:,None])*proximity[:,None]
    rest=local*stiff[:,None]
    Q=grad@B
    solve=factorized((Q+sp.diags(stiff)).tocsc())
    # Alternate the least-squares displacement and the closest proper rotation.
    guide=solve(rest+Q@nodes)
    for _ in range(12):
        steps=guide[a]-guide[b]
        outer=(steps[:,:,None]*d[:,None,:]).reshape(len(d),9)
        u,s,vt=np.linalg.svd((abs(grad)@outer).reshape(-1,3,3),full_matrices=False)
        u[np.linalg.det(u@vt)<0,:,-1]*=-1.
        rot=u@vt
        rotated=np.einsum('nij,nj->ni',(rot[a]+rot[b])*.5,d)
        guide=solve(rest+grad@rotated)
    # Fit a differentiable displacement to adjacent lattice samples. The
    # same derivative transports normals by its inverse transpose.
    bias=guide-nodes
    for begin in range(0,len(p),6400):
        which=np.flatnonzero(active)[begin:begin+6400]
        q=v[which]
        dist,ids=tree.query(q,28)
        prob=np.exp(-(dist/(pitch*1.14))**2)
        prob/=prob.sum(1)[:,None]
        avg=np.einsum('ni,nij->nj',prob,bias[ids])
        jac=np.einsum('nk,nki,nkj->nij',prob,bias[ids]-avg[:,None],nodes[ids]-q[:,None])
        jac*=2./(pitch*1.14)**2
        gate=1.-ease((q[:,2]-.433)/.072)
        jac=jac*gate[:,None,None]+np.eye(3)[None]
        normal=np.linalg.solve(jac.transpose(0,2,1),mesh['n'][which,:,None])[:,:,0]
        mesh['n'][which]=normal/np.maximum(np.linalg.norm(normal,axis=1,keepdims=True),1.e-8)
        v[which]+=gate[:,None]*avg
    # Re-seat each pad after lattice interpolation. This final move is small
    # and dies out below the ankle so it cannot bias the joint positions.
    for i,target in enumerate(wanted):
        dist=np.linalg.norm(v[:,:2]-target[:2],axis=1)
        low=np.min(v[dist<.114,2])
        v[:,2]-=low*(1.-ease((v[:,2]-.042)/.044))*(1.-ease((dist-.084)/.082))
    v[:,2]=np.maximum(0.,v[:,2])
    return dict(shift=float(abs(delta).max()),source=pad.round(5).tolist(),target=wanted.round(5).tolist(),
                nodes=len(nodes))

def four(mesh,conversion):
    h=np.ptp(mesh['v'][:,2])
    rot,off,p,z=level(mesh['v'])
    v=(mesh['v']@rot.T-off)/h
    mesh['n']=mesh['n']@rot.T
    old=np.array(conversion['rotation'])
    conversion['rotation']=(rot@old).tolist()
    conversion['offset_xy']=(rot[:2,:2]@conversion['offset_xy']+off[:2]).tolist()
    conversion['stance']=settle(mesh,v,p,z)
    mesh['v']=v*h
