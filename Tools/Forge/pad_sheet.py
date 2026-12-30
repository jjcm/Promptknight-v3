"""Recover a walking fan joined by both faces of a projected contact shadow.

The ordinary one-sided trim can leave the second wall behind. Work from the
original reconstruction on the *repair* pass, not an already open surface.
Accept the smallest horizontal cut that makes separate, closed toe rims.
Never use a height test alone to decide that a surface is disposable.
"""
import re

import numpy as np
from groundprint import close

PRESERVE=re.compile(r"\b(?:base|stand|pedestal|stage|plinth|disc|disk|platform|board|wheelchair|"
                    r"raft|skateboard|sled|vehicle|skis?|hoverboard|puddle|rug|rugged ground|carpet|"
                    r"cloud under|shadow|wheel|float|sit(?:s|ting) on|stand(?:s|ing) on)\b",re.I)


def evidence(mesh):
    xyz,faces=mesh['v'],mesh['f']
    extent=np.ptp(xyz,axis=0)
    if min(extent)<=0:return
    p=(xyz-xyz.min(0))/extent[2]
    t=p[faces]
    n=np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0])
    nz=n[:,2]
    flat=(np.ptp(t[:,:,2],axis=1)<.0014)&(t[:,:,2].max(1)<.008)
    flat&=np.abs(nz)>.98*np.linalg.norm(n,axis=1)
    if flat.sum()<200:return
    area=np.abs(nz)*.5
    signs=[flat&(nz*s>0) for s in (1,-1)]
    halves=[area[mask].sum() for mask in signs]
    if min(halves)<max(.24,.18*np.prod(extent[:2]/extent[2]),.55*max(halves)):return
    tex=mesh['tex']
    depth=[]
    result=[]
    for mask in signs:
        span=np.ptp(t[mask,:,:2].reshape(-1,2),axis=0)*extent[2]/extent[:2]
        if min(span)<.48:return
        uv=mesh['uv'][faces[mask]].mean(1)
        if not np.isfinite(uv).all() or uv.min()<0 or uv.max()>1:return
        x,y=np.rint(uv*(np.array(tex.shape[1::-1])-1)).astype(int).T
        col=tex[y,x,:3]
        neutral=(np.ptp(col,axis=1)<24)&(col.min(1)>120)
        light=float(np.average(neutral,weights=area[mask]))
        if light<.97:return
        z=t[mask,:,2].mean(1)
        depth.append(float(np.average(z,weights=area[mask])))
        result.append(dict(area_over_height2=round(float(area[mask].sum()),5),neutral=round(light,5)))
    if not .0002<abs(depth[0]-depth[1])<.006:return
    return result


def rims(mesh,pairs,z,unit):
    """Intersect by edge, preserving UV seams. Only weld the rim *for the test*."""
    f=mesh['f']
    top=unit[:,2]>z
    selected=top[f]
    crossing=f[selected.any(1)&~selected.all(1)]
    if not 30<len(crossing)<1200:return
    a=top[crossing]
    b=np.roll(a,-1,axis=1)
    pos=np.stack([np.argmax(~a&b,1),np.argmax(a&~b,1)],1)
    start=crossing[np.arange(len(pos))[:,None],pos]
    end=crossing[np.arange(len(pos))[:,None],(pos+1)%3]
    # Always interpolate from low index toward high index, including
    # duplicated chart edges. Near-coincident rims must not change topology.
    low=np.minimum(start,end)
    high=np.maximum(start,end)
    edges,ix=np.unique(np.stack([low,high],axis=2).reshape(-1,2),axis=0,return_inverse=True)
    i,j=edges.T
    fraction=((z-unit[i,2])/(unit[j,2]-unit[i,2]))[:,None]
    if fraction.min()<1.e-5 or fraction.max()>1-1.e-5:return
    def at(array):return array[i]+fraction*(array[j]-array[i])
    cut=at(unit)
    weld,base,ids=np.unique(cut.round(7),axis=0,return_index=True,return_inverse=True)
    segments=ids.ravel()[ix.reshape(-1,2)]
    # TRELLIS can duplicate and reverse individual UV islands. Winding
    # of the retained faces stays unchanged. Require unoriented simple loops.
    if (not np.all(np.bincount(segments.ravel(),minlength=len(weld))==2)
            or np.any(segments[:,0]==segments[:,1])
            or len(np.unique(np.sort(segments,axis=1),axis=0))!=len(segments)):return
    caps=close(cut,base,segments)
    if len(caps) not in (pairs*2,pairs*2+2) or sum(len(r) for r,_ in caps)!=len(segments):return
    centers=np.array([q for _,q in caps])
    if np.min(np.linalg.norm(centers[:,None]-centers[None,:],axis=2)+np.eye(len(caps)))<.15:return
    sizes=[]
    for ring,center in caps:
        radius=np.linalg.norm(cut[ring]-center,axis=1)
        if len(ring)<8 or not .012<radius.mean()<.115 or radius.max()>.175:return
        sizes.append(radius.mean())
    if max(sizes)>3.8*min(sizes):return
    return crossing,top,at,ix.reshape(-1,2),caps,cut


def clip(mesh,unit,h,level,geometry):
    """Retain every unaffected corner and create one cap per foot, never a bridge."""
    crossing,top,at,indices,caps,cut=geometry
    f=mesh['f']
    inside=top[f].all(1)
    first=np.cumsum(top)-1
    faces=[first[f[inside]]]
    n=int(top.sum())
    new=[]
    for tri,(entry,leave) in zip(crossing,indices):
        # Starting at the first above-plane corner gives a triangle or
        # a quadrilateral with the same winding as the original surface.
        mask=top[tri]
        i=int(np.flatnonzero(mask&~np.roll(mask,1))[0])
        polygon=[n+entry,*first[np.roll(tri,-i)[:int(mask.sum())]],n+leave]
        new.extend((polygon[0],polygon[k-1],polygon[k]) for k in range(2,len(polygon)))
    faces.append(np.array(new))
    normal=at(mesh['n'])
    length=np.linalg.norm(normal,axis=1,keepdims=True)
    if np.min(length)<1.e-5:return
    fields={k:[mesh[k][top]] for k in ('v','n','uv')}
    fields['v'].append(at(mesh['v']))
    fields['n'].append(normal/length)
    fields['uv'].append(at(mesh['uv']))
    offset=n+len(cut)
    sample=np.flatnonzero((unit[:,2]>level+.006)&(unit[:,2]<level+.03))
    if not len(sample):return
    for ring,center in caps:
        d=np.linalg.norm(unit[sample]-center,axis=1)
        if d.min()>.15:return
        k=sample[d.argmin()]
        poly=np.vstack([fields['v'][1][ring],center*h+[0,0,mesh['v'][:,2].min()]])
        fields['v'].append(poly)
        fields['n'].append(np.tile([0.,0.,-1.],(len(poly),1)))
        # Tiny UV footprint on an existing piece of this foot. No white floor texels.
        delta=(poly[:,:2]-poly[-1,:2])*.012/h
        fields['uv'].append(np.clip(mesh['uv'][k]+delta,0.,1.))
        rim=offset+np.arange(len(ring))
        faces.append(np.column_stack([rim,np.roll(rim,-1),np.full(len(rim),offset+len(ring))]))
        offset+=len(poly)
    result={k:np.ascontiguousarray(np.concatenate(vals),dtype=mesh[k].dtype) for k,vals in fields.items()}
    result['f']=np.ascontiguousarray(np.concatenate(faces),dtype=f.dtype)
    # No dangling rim or extra holes are allowed. A new boundary anywhere
    # on a previously sealed foot is a failed repair.
    if not closed_below(result,h):return
    return result


def closed_below(m,h):
    pts=m['v']
    base=pts[:,2].min()
    _,ids=np.unique(((pts-pts.min(0))/h).round(7),axis=0,return_inverse=True)
    hit=pts[m['f'],2].min(1)<base+.0001*h
    t=ids.ravel()[m['f'][hit]]
    e=np.column_stack([t.ravel(),np.roll(t,-1,axis=1).ravel()])
    low=ids.ravel()[pts[:,2]<base+.0001*h]
    e=e[np.isin(e,low).any(1)]
    if not len(e) or np.any(e[:,0]==e[:,1]):return False
    u,counts=np.unique(np.sort(e,axis=1),axis=0,return_counts=True)
    return (counts==2).all()


def recover(m,spec):
    """On success change the surface as a unit, ahead of all normal rig and motion checks."""
    if (spec.get('rig')!='crawler' or not spec.get('mirror_legs') or
            spec.get('pairs') not in (3,4,5) or not spec.get('original') or
            PRESERVE.search(spec['original'])):return
    report=evidence(m)
    if report is None:return
    h=np.ptp(m['v'][:,2])
    unit=(m['v']-[0,0,m['v'][:,2].min()])/h
    for z in (.0082,.0117,.015):
        shape=rims(m,spec['pairs'],z,unit)
        if not shape:continue
        result=clip(m,unit,h,z,shape)
        if not result:continue
        record=dict(planes=report,trim_fraction=z,sealed_rims=len(shape[4]),
                    before=len(m['f']),after=len(result['f']))
        m.update(result)
        return record
