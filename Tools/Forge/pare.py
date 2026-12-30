"""Remove one matched surplus pair from a textured crawling sculpture.

A candidate must have the correct number of *separate* toes after surgery.
Use actual welded connectivity for the shoulder cuts, retaining chart seams
for interpolation. All thresholds are fractions of total vertical extent.
"""
import numpy as np
from scipy import sparse
from scipy.interpolate import PchipInterpolator

def unit(x):
    return x/np.maximum(np.linalg.norm(x,axis=-1,keepdims=True),1.e-9)

def loose_sockets(v,f,feet,index):
    """Find both complete chains when the generated ball joints are separate.

    A slice through an isolated shin leaves an orphaned thigh. Weld chart
    seams first. Permit a small gap between links, excluding the shell from
    that search so one joint at the shoulder cannot consume the whole body.
    Any ambiguity falls through to the ordinary surface cut.
    """
    from scipy.spatial import cKDTree
    u,inverse=np.unique(v.round(5),axis=0,return_inverse=True)
    inverse=inverse.ravel()
    tri=inverse[f]
    edges=np.concatenate([tri[:,[k,k-1]] for k in range(3)])
    graph=sparse.coo_matrix((np.ones(len(edges),dtype='b'),edges.T),shape=(len(u),)*2)
    total,part=sparse.csgraph.connected_components(graph,directed=False)
    if total<3:return
    torso=np.bincount(part).argmax()
    trunk=u[part==torso]
    if len(trunk)<len(u)*.32 or abs(trunk[:,1].mean())>.18:return
    toes=part[cKDTree(u).query(feet)[1]]
    if torso in toes[index] or toes[index,0]==toes[index,1]:return
    near=cKDTree(trunk)
    selected=[]
    roots=[]
    for j,limb in enumerate(toes[index]):
        side=np.sign(feet[index,j,1])
        vsign=u[:,1]*side
        member=part==limb
        # Include disconnected cuffs, then the proximal segments. Expand
        # only through the same half of the sculpture.
        for _ in range(8):
            candidates=(part!=torso)&~member&(vsign>.088)
            if not candidates.any():break
            d=cKDTree(u[member]).query(u[candidates],distance_upper_bound=.024)[0]
            more=np.unique(part[candidates][np.isfinite(d)])
            if not len(more):break
            member|=np.isin(part,more)
        else:return
        if np.isin(toes,part[member]).sum()!=1:return
        chain=u[member]
        if len(chain)<36 or len(chain)>.14*len(u):return
        lo=(chain[:,1]*side).min()
        if not .082<lo<min(.55,.65*abs(feet[index,j,1])):return
        if chain[:,2].min()>.17 or chain[:,2].max()>.72:return
        dist=near.query(chain)[0]
        if dist.min()>.035:return
        root=chain[dist.argmin()]*[1,side,1]
        if root[1]>lo+.155:return
        roots.append(root)
        selected.append(chain.mean(0)*[1,side,1])
        if j==0:mask=member
        else:mask|=member
    if np.linalg.norm(roots[0]-roots[1])>.14:return
    if np.linalg.norm(selected[0]-selected[1])>.135:return
    return mask[inverse],float(np.mean(roots,axis=0)[1])

def remove_islands(m,mask):
    """Preserve every retained GLB vertex and chart, including coincident UV seams."""
    tri=m['f']
    choice=mask[tri]
    if np.any(choice.any(1)!=choice.all(1)):raise ValueError('Cut through attached link')
    remap=np.cumsum(~mask)-1
    result={k:np.ascontiguousarray(m[k][~mask]) for k in ('n','uv','v')}
    result['f']=np.ascontiguousarray(remap[tri[~choice.any(1)]],dtype=tri.dtype)
    result['tex']=m['tex']
    return result

def sockets(v,f,feet,index):
    u,ids=np.unique(v.round(5),axis=0,return_inverse=True)
    ids=ids.ravel()
    tri=ids[f]
    edges=np.vstack([tri[:,[k,k-1]] for k in range(3)])
    toes=np.argmin(np.linalg.norm(u[:,None]-feet.reshape(-1,3),axis=2),0).reshape(-1,2)
    if len(np.unique(toes))!=len(feet)*2:raise ValueError('Coincident foot')
    reach=min(abs(feet[index,:,1]))
    choices=[]
    for y in np.arange(.235,reach*.707,.0183):
        active=(abs(u[:,1])>=y)
        a=active[edges].all(1)
        g=sparse.coo_matrix((np.ones(a.sum(),dtype='b'),edges[a].T),shape=(len(u),)*2)
        labels=sparse.csgraph.connected_components(g,directed=False)[1]
        tips=labels[toes]
        this=tips[index]
        if np.isin(tips,this).sum()!=2 or this[0]==this[1]:continue
        mask=np.isin(labels,this)[ids]
        if mask.mean()>.307 or mask.mean()<.013:continue
        # The narrowest viable socket nearest the shell minimizes the
        # amount of exposed UV chart around the repaired area.
        rim=edges[(np.isin(labels[edges],this)).sum(axis=1)==1]
        if len(rim)<12:continue
        p,q=u[rim[:,0]],u[rim[:,1]]
        t=(y-abs(p[:,1]))/(abs(q[:,1])-abs(p[:,1]))
        if t.min()<-.0001 or t.max()>1.0001:continue
        cut=p+(q-p)*t[:,None]
        r=[np.ptp(d[:,[0,2]],axis=0) for d in (cut[cut[:,1]>0],cut[cut[:,1]<0]) if len(d)>5]
        if len(r)!=2 or np.min(r)<.041 or np.max(r)>.362:continue
        if np.max(r)/np.min(r)>2.8:continue
        choices.append((np.mean(r)+.28*y,y,mask))
        if len(choices)>6:break
    if not choices:raise ValueError('No separate pair at the shoulder')
    _,y,mask=min(choices,key=lambda x:x[0])
    return mask,y

def clip(m,h,mask,y):
    """Interpolate triangles along the socket and cap with a rounded disk.
    Cap positions match across UV islands. Each island samples its own rim."""
    v=np.column_stack((m['v']/h,m['n'],m['uv'])).astype('d')
    f=m['f']
    remove=mask[f]
    keep=f[~remove.any(1)]
    split=f[remove.any(1)&~remove.all(1)]
    ring={1:[],-1:[]}
    cache={}
    out=list(v)
    def edge(i,j):
        key=min(i,j),max(i,j)
        if key in cache:return cache[key]
        a,b=v[i],v[j]
        t=(y-abs(a[1]))/(abs(b[1])-abs(a[1]))
        if not -.01<=t<=1.01:raise ValueError('Non-sagittal shoulder boundary')
        p=a+np.clip(t,0.,1.)*(b-a)
        p[1]=np.sign(p[1])*y
        cache[key]=len(out)
        out.append(p)
        return cache[key]
    faces=[]
    for t in split:
        polygon=[]
        for k,i in enumerate(t):
            j=t[(k+1)%3]
            if not mask[i]:polygon.append(int(i))
            if mask[i]!=mask[j]:polygon.append(edge(i,j))
        for j in range(2,len(polygon)):faces.append((polygon[0],polygon[j-1],polygon[j]))
        for i,j in zip(polygon,polygon[1:]+polygon[:1]):
            if min(i,j)>=len(v):ring[int(np.sign(out[i][1]))].append((i,j))
    for sign,edges in ring.items():
        points=np.stack([out[i] for i,j in edges])
        center=(points[:,:3].min(0)+points[:,:3].max(0))*.5
        center[1]+=sign*.012
        # Match the short cap's normal across the old seam. Use the
        # same geometry for each copy of the seam in another UV chart.
        normal=np.array([0.,sign,0.])
        for i in set(q for edge in edges for q in edge):
            out[i][3:6]=unit(out[i][3:6]+normal*.68)
        for i,j in edges:
            # Sampling the material just inside the edge keeps the albedo
            # local even if adjacent islands are at opposite atlas corners.
            uv=(out[i][6:]+out[j][6:])*.5
            faces.append((j,i,len(out)))
            out.append(np.r_[center,normal,uv])
    f=np.vstack([keep,np.asarray(faces)])
    q=np.stack(out)
    tri=q[f,:3]
    f=f[np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)>3.e-10]
    used,remap=np.unique(f,return_inverse=True)
    q=q[used]
    return dict(m,v=q[:,:3].copy()*h,n=unit(q[:,3:6]),uv=q[:,6:].copy(),f=remap.reshape(-1,3).astype('i4'))

def spread(m,h,feet,index,*,raised=False):
    """Redistribute the freed negative space smoothly across both fans."""
    v=m['v']/h
    q=np.delete(feet,index,axis=0)
    for k,s in enumerate([1,-1]):
        x,y,_=q[:,k].T
        old=np.arctan2(y*s,x)
        if np.min(np.diff(old))<.124:raise ValueError('Inconsistent leg order')
        new=np.linspace(old[0],old[-1],len(old))
        adjust=np.clip(new-old,-.225,.225)*.84
        interp=PchipInterpolator(np.r_[0,old,np.pi],np.r_[0,adjust,0])
        sel=v[:,1]*s>0.
        X,Y=v[sel,0],v[sel,1]
        dist=np.hypot(X,Y)
        slope=np.clip((dist-.62)/(.939*np.median(np.hypot(x,y))-.62),0.,1.)
        delta=s*interp(np.arctan2(Y*s,X))*slope*slope*(3.-2.*slope)
        if raised:
            low=np.clip((.48-v[sel,2])/.26,0.,1.)
            delta*=low*low*(3.-2.*low)
        for a in (m['v'],m['n']):
            u,w=a[sel,0],a[sel,1]
            a[sel,0]=np.cos(delta)*u-np.sin(delta)*w
            a[sel,1]=np.sin(delta)*u+np.cos(delta)*w
        if raised:
            # Removing a wide centre pair narrows the remaining stance.
            # Restore the original median width at the pads (6% limit),
            # tapering to zero where the legs meet the shell.
            old_span=np.median(abs(feet[:,k,1]))
            target=np.median(abs(q[:,k,1]))
            factor=float(np.clip(old_span/target-1,0.,.06))
            m['v'][sel,1]*=1.+factor*low*slope
    m['v'][:,2]-=m['v'][:,2].min()

def prune(m,pairs,*,raised=False):
    from carapace import shell,find_feet
    height=np.ptp(m['v'][:,2])
    v=m['v']/height
    base,dx,vol=shell(v,m['f'])
    feet,_=find_feet(vol,base,dx,pairs+1)
    err=np.linalg.norm(feet[:,0]-feet[:,1]*[1,-1,1],axis=1)
    if np.median(err)>.174 or np.max(err)>.35:raise ValueError('Asymmetric contacts')
    ix=np.argmin(np.abs(feet[1:-1,:,0].mean(1)))+1
    loose=loose_sockets(v,m['f'],feet,ix)
    if loose is not None:
        mask,cut=loose
        fixed=remove_islands(m,mask)
    else:
        mask,cut=sockets(v,m['f'],feet,ix)
        fixed=clip(m,height,mask,cut)
    spread(fixed,height,feet,ix,raised=raised)
    if np.ptp(fixed['v'],axis=0)[1]<.818*np.ptp(m['v'],axis=0)[1]:raise ValueError('Very narrow fan')
    return fixed,dict(pairs=pairs,original_pairs=pairs+1,removed_pair=int(ix),socket_cm=float(cut*height),
                      method='whole_links' if loose is not None else 'capped_socket',
                      original_triangles=len(m['f']),corrected_triangles=len(fixed['f']))
