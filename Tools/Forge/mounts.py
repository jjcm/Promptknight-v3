"""Recover a broken stand under a rigid light on a crawling creature.

The input is the textured mesh in centimetres, post bind. Keep the named
object, take its material from the existing post, and use the same skin
influences as its attachment point on the shell. Require physical evidence
of both the stem and the light. Leave intentional floating items alone.
"""
import re
import numpy as np
from scipy import sparse
from scipy.spatial import cKDTree


def requested(spec):
    words=(spec.get('original') or spec.get('prompt','')).lower()
    return (spec.get('rig')=='crawler'
            and re.search(r'\b(?:head|search|flash|spot|diving)?(?:lamp|lantern|light|beacon|torch)\b',words)
            and re.search(r'\b(?:shell|back|carapace|mounted|mount|attached|saddle|post)\b',words)
            and not re.search(r'\b(?:float\w*|hover\w*|orbit\w*|levitat\w*|suspend\w*|detached|flying)\b',words))


def locate(m):
    v=m['v']
    h=np.ptp(v[:,2])
    if h<1:return
    u,inv=np.unique(v.round(4),axis=0,return_inverse=True)
    inv=inv.ravel()
    tri=inv[m['f']]
    edges=np.concatenate([tri[:,[k,k-1]] for k in range(3)])
    graph=sparse.coo_matrix((np.ones(len(edges),dtype='b'),edges.T),shape=(len(u),)*2)
    count,part=sparse.csgraph.connected_components(graph,directed=False)
    if count<3 or count>2000:return
    sizes=np.bincount(part)
    main=sizes.argmax()
    if sizes[main]<.25*len(u):return
    trunk=u[part==main]
    body=cKDTree(trunk)
    centre=v[:,2].min()
    candidates=[]
    for idx in np.where((sizes>80)&(sizes<.14*len(u)))[0]:
        shell=u[part==idx]
        extent=np.ptp(shell,axis=0)
        if extent.min()<.05*h or extent.max()>.42*h:continue
        if shell[:,2].min()<centre+.66*h or abs(shell[:,1].mean())>.14*h:continue
        if abs(shell[:,0].mean())>.49*h or shell[:,2].max()<centre+.85*h:continue
        gap=body.query(shell)[0].min()
        if .035*h<=gap<.24*h:candidates.append((idx,gap))
    if len(candidates)!=1:return
    idx,gap=candidates[0]
    housing=part==idx
    lamp=u[housing]
    top=cKDTree(lamp)
    # Collect the small fragments in the corridor between both sockets.
    # Inspect whole islands so removing them never opens a chart or a hole.
    center=lamp.mean(0)
    leftover=(sizes[part]<.18*sizes[idx])&(u[:,2]>centre+.53*h)
    pick=np.flatnonzero(leftover)
    if len(pick)<8:return
    sub=u[pick]
    near=top.query(sub)[0]
    foot=body.query(sub)[0]
    band=(near<1.72*gap)&(foot<2.1*gap)&(sub[:,2]<center[2]+.018*h)
    band&=np.abs(sub[:,1]-center[1])<.078*h
    keep=np.bincount(part[pick[band]],minlength=count)==sizes
    shards=keep[part]
    remnants=u[shards]
    if len(remnants)<8 or len(remnants)>.56*len(lamp):return
    dist,ref=body.query(remnants)
    span,out=top.query(remnants)
    if dist.min()>.042*h or span.min()>.033*h:return
    if np.ptp(remnants[:,2])<.43*gap:return
    # Robust median support for a rounded foot. The nearest faces at
    # either end usually include a few very thin triangles.
    a=np.median(trunk[ref[dist<dist.min()+.014*h]],axis=0)
    b=np.median(lamp[out[span<span.min()+.011*h]],axis=0)
    a=trunk[body.query(a)[1]]
    b=lamp[top.query(b)[1]]
    delta=b-a
    length=np.linalg.norm(delta)
    if length>.30*h or delta[2]<.57*length or abs(delta[1])>.055*h:return
    axis=delta/length
    off=remnants-a
    heights=off@axis
    lateral=np.linalg.norm(off-heights[:,None]*axis,axis=1)
    if lateral.max()>.10*h or heights.min()<-.03*h or heights.max()>length+.024*h:return
    if np.diff(np.sort(np.r_[0.,heights,length])).max()>.078*h:return
    # Include any cap screws touching the upper housing.
    cap=(sizes[part]<max(24,.06*sizes[idx]))&(u[:,2]>lamp[:,2].min())
    screws=cap.copy()
    if cap.any():
        screws[cap]=top.query(u[cap])[0]<.015*h
    housing|=(np.bincount(part[screws],minlength=count)==sizes)[part]
    housing&=~shards
    base=int(np.flatnonzero((part[inv]==main)&(np.linalg.norm(v-a,axis=1)<.002))[0])
    return dict(a=a,b=b,gap=float(gap),h=h,base=base,shards=shards[inv],housing=housing[inv],
                radius=float(np.clip(np.min(np.ptp(lamp,axis=0))*.079,.007*h,.017*h)))


def cartridge(a,b,r,uv,rings=14):
    """Short turned metal part with a bevel and two flat end caps."""
    axis=b-a
    length=np.linalg.norm(axis)
    axis=axis/length
    right=np.cross(axis,np.eye(3)[np.argmin(abs(axis))])
    right/=np.linalg.norm(right)
    up=np.cross(axis,right)
    bevel=min(.24*r,.22*length)
    angles=np.arange(rings)*2*np.pi/rings
    rim=np.outer(np.cos(angles),right)+np.outer(np.sin(angles),up)
    points=[]
    normals=[]
    faces=[]
    # The reconstruction has clockwise exterior triangles in UE space.
    for z,rad,cos,sin in ((0,r-bevel,.2,-.98),(bevel,r,1,0),(length-bevel,r,1,0),
                          (length,r-bevel,.2,.98)):
        start=len(points)
        if start:
            for j in range(rings):
                p=start+j
                q=start+(j+1)%rings
                faces.extend(((p-rings,p,q-rings),(q-rings,p,q)))
        points.extend(a+axis*z+rim*rad)
        normals.extend(rim*cos+axis*sin)
    for idx,end,sign in ((0,a,-1),(3*rings,b,1)):
        center=len(points)
        points.append(end)
        normals.append(sign*axis)
        for j in range(rings):
            p=idx+j
            q=idx+(j+1)%rings
            faces.append((p,q,center) if sign<0 else (q,p,center))
    return dict(v=np.array(points),n=np.array(normals),uv=np.tile(uv,(len(points),1)),f=np.array(faces))


def reinforce(m,spec):
    if not requested(spec):return
    data=locate(m)
    if data is None:return
    # Pick unbroken chart samples from the broken post itself. Interpolating
    # between islands can sweep across unrelated parts of the skin atlas.
    colors=m['uv'][data['shards']]
    tex=m['tex']
    size=np.array(tex.shape[:2])
    ij=np.clip((colors[:,::-1]*size).astype(int),0,size-1)
    levels=tex[tuple(ij.T)]@[.21,.72,.07]
    colors=colors[np.argsort(levels)]
    brass=colors[int(.71*len(colors))]
    trim=colors[int(.89*len(colors))]
    dark=colors[int(.39*len(colors))]
    r=data['radius']
    a,b=data['a'].astype(float),data['b'].astype(float)
    up=np.array([0.,0.,1.])
    pivot=a+up*(b[2]-a[2])*.46
    head=b-pivot
    head/=np.linalg.norm(head)
    axle=np.cross(up,head)
    axle=axis_safe(axle)
    # Seat both ends inside the original geometry, including during turns.
    rods=[cartridge(a-up*1.8*r,pivot+up*.21*r,r,brass),
          cartridge(a-up*.62*r,a+up*.93*r,1.45*r,trim),
          cartridge(pivot-head*.28*r,b+head*1.8*r,.88*r,brass),
          cartridge(b-head*1.19*r,b+head*.78*r,1.32*r,dark),
          cartridge(pivot-axle*1.23*r,pivot+axle*1.23*r,1.35*r,trim),
          cartridge(pivot-axle*1.42*r,pivot+axle*1.42*r,.76*r,dark,10)]
    remove=data['shards']
    keep=~remove
    valid=keep[m['f']]
    if np.any(valid.any(axis=1)!=valid.all(axis=1)):return
    remap=np.cumsum(keep)-1
    tri=[remap[m['f'][valid.all(axis=1)]]]
    count=int(keep.sum())
    for item in rods:
        tri.append(item['f']+count)
        count+=len(item['v'])
    suffix=count-int(keep.sum())
    # Hold the lamp and all its fittings in the local frame of a single
    # patch on the shell. The original head must not drag it away in a nod.
    for key in ('joints','weights'):
        frame=m[key][data['base']].copy()
        m[key][data['housing']]=frame
        m[key]=np.concatenate((m[key][keep],np.tile(frame,(suffix,1))))
    for key in ('v','n','uv'):
        m[key]=np.concatenate([m[key][keep]]+[p[key] for p in rods]).astype(m[key].dtype)
    m['f']=np.concatenate(tri).astype(m['f'].dtype)
    return dict(post=[x.round(4).tolist() for x in [a,pivot,b]],span_cm=round(data['gap'],4),
                shards=int(remove.sum()),mounted=int(data['housing'].sum()),vertices=suffix)


def axis_safe(v):
    d=np.linalg.norm(v)
    return v/d if d>.001 else np.array([0.,1.,0.])
