"""Separate two shoes joined by a paper-thin patch of reconstructed ground.

Work in oriented character space. Require a supported foot on each side,
a wide gap between them above the floor, and substantial *shared* surface
inside that empty gap. A wide sole, a skirt and two disconnected flat shoe
bottoms are not evidence of a patch. Weld UV corners only for the test.
"""
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components


def components(f,n):
    g=coo_matrix((np.ones(f.size,'u1'),(f.ravel(),np.roll(f,1,axis=1).ravel())),shape=(n,n))
    return connected_components(g,directed=False)[1]


def identify(v,f):
    h=float(np.ptp(v[:,2]))
    if h<=0:return
    z=(v[:,2]-v[:,2].min())/h
    y=v[:,1]/h
    # Estimate the inner shoe walls just above the projected shadow.
    band=(z>.004)&(z<.024)
    if np.count_nonzero(band)<25:return
    left=y[band&(y<0.)]
    right=y[band&(y>0.)]
    if min(len(left),len(right))<10:return
    gap=min(-np.quantile(left,.985),np.quantile(right,.015))
    if gap<.017:return
    low=np.max(z[f],axis=1)<.00112
    mid=np.abs(y[f].mean(1))<.82*gap
    if np.sum(low&mid)<9:return
    # Measure thickness out in the empty gap, away from the boot.
    level=np.quantile(z[f[low&mid]],.995)+.000046
    low=np.max(z[f],axis=1)<level
    x=v[f[low&mid],:2].astype(float)/h
    a,b=x[:,1]-x[:,0],x[:,2]-x[:,0]
    area=.5*np.abs(a[:,0]*b[:,1]-a[:,1]*b[:,0]).sum()
    if area<.020*gap:return
    points,base,ids=np.unique(v.round(4),axis=0,return_index=True,return_inverse=True)
    ids=ids.ravel()
    t=ids[f]
    group=components(t[low],len(points))[t[:,0]]
    keep=np.ones(len(f),bool)
    for code in np.unique(group[mid&low]):
        island=(group==code)&low
        span=y[f[island]]
        if span.max()<gap*.82 or span.min()>-gap*.82:continue
        keep[island]=False
    if keep.all():return
    if (~keep).mean()>.08:raise ValueError('A broad plinth occupies too much of this character')
    # Find only openings caused by detaching this surface. Any existing
    # holes elsewhere are left to the general seam pass.
    all_edges=np.stack([t,np.roll(t,-1,axis=1)],2).reshape(-1,2)
    key=np.sort(all_edges,axis=1)@np.array([len(points),1],dtype='int64')
    removed=~np.repeat(keep,3)
    live=~removed&(all_edges[:,0]!=all_edges[:,1])&(z[base[all_edges]].max(1)<level)
    _,j,occ=np.unique(key[live],return_index=True,return_counts=True)
    boundary=all_edges[live][j[occ==1]]
    # Part of the heel may already be an open contour. Carry only the
    # connected rim that contains an edge newly opened by the cut.
    if len(boundary):
        touched=np.isin(key[live][j[occ==1]],key[removed])
        ring=components(boundary,len(points))[boundary[:,0]]
        boundary=boundary[np.isin(ring,ring[touched])]
    return keep,base,boundary,float(area*h*h)


def close(v,base,e):
    """Preserve each seam by reusing the exact rim and skin weights."""
    if not len(e):return []
    code=components(e,len(base))
    parts=[]
    for c in np.unique(code[e[:,0]]):
        pairs=e[code[e[:,0]]==c]
        ring,counts=np.unique(pairs,return_counts=True)
        if (counts!=2).any() or len(ring)<3:continue
        seq=[pairs[0,1],pairs[0,0]]
        while len(seq)<len(ring):
            i=seq[-1]
            other=pairs[(pairs==i).any(1)].ravel()
            nxt=other[(other!=i)&(other!=seq[-2])][0]
            seq.append(nxt)
        boundary=base[seq]
        pos=v[boundary].astype(float)
        # The heel rim is usually almost convex. Triangulate around an
        # interior point and reject a fan that exits a concave perimeter.
        xy=pos[:,:2]-np.mean(pos[:,:2],axis=0)
        turn=xy[:,0]*np.roll(xy[:,1],-1)-xy[:,1]*np.roll(xy[:,0],-1)
        if not np.all(turn>=0.) and not np.all(turn<=0.):
            from scipy.optimize import linprog
            d=np.roll(xy,-1,axis=0)-xy
            side=np.column_stack([d[:,1],-d[:,0]])*np.sign(turn.sum())
            m=linprog([0.,0.,-1.],A_ub=np.column_stack([side,np.linalg.norm(side,axis=1)]),
                b_ub=np.sum(xy*side,axis=1),bounds=[(None,None),(None,None),(0.,None)],method='highs')
            if not m.success:continue
            center=pos.mean(0)
            center[:2]+=m.x[:2]
        else:center=pos.mean(0)
        if np.sum(turn)<0.:boundary=boundary[::-1]
        parts.append((boundary,center))
    return parts


def separate(m):
    v,f=m['v'],m['f']
    result=identify(v,f)
    if result is None:return
    keep,base,rim,area=result
    caps=close(v,base,rim)
    if len(rim) and sum(len(x[0]) for x in caps)!=len(rim):
        # An ambiguous opening cannot be sealed from a single centre.
        # A new fitting can use a different reconstruction candidate.
        raise ValueError('The projected floor touches an irregular open shoe edge')
    used=np.zeros(len(v),bool)
    used[f[keep]]=True
    remap=np.cumsum(used)-1
    faces=[remap[f[keep]]]
    fields=[k for k in ('v','n','uv','tan','joints','weights','bind_vital') if k in m]
    groups={k:[m[k][used]] for k in fields}
    offset=int(used.sum())
    for boundary,center in caps:
        n=len(boundary)
        side=v[boundary]
        # Use a small piece of the leather above this heel as its sole.
        # The UV of the photographed ground must not enter the game.
        dz=v[:,2]-center[2]
        height=np.ptp(v[:,2])
        near=np.flatnonzero(used&(dz>.007*height)&(dz<.018*height))
        if not len(near):raise ValueError('No shoe colour above the ground')
        sample=near[np.argmin(np.linalg.norm(v[near]-center,axis=-1))]
        order=np.r_[boundary,boundary[np.argmin(np.linalg.norm(side-center,axis=1))]]
        cap={k:m[k][order].copy() for k in fields}
        cap['v'][-1]=center
        cap['n'][:]=[0.,0.,-1.]
        cap['uv'][:]=m['uv'][sample]
        cap['uv']+=(cap['v'][:,:2]-center[:2])*(.031/height)
        cap['uv']=np.clip(cap['uv'],0.,1.)
        if 'tan' in cap:cap['tan'][:]=[1.,0.,0.,1.]
        for k in fields:groups[k].append(cap[k])
        i=offset+np.arange(n)
        faces.append(np.column_stack([i,np.roll(i,-1),np.full(n,offset+n)]))
        offset+=n+1
    for k in fields:m[k]=np.ascontiguousarray(np.concatenate(groups[k]),dtype=m[k].dtype)
    m['f']=np.ascontiguousarray(np.concatenate(faces),dtype=f.dtype)
    return dict(removed_faces=int((~keep).sum()),removed_points=int((~used).sum()),
                soles=len(caps),sealed_edges=int(len(rim)),gap_cm2=round(area,4))
