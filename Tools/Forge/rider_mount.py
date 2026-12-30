"""Seat a detached model bike and keep a short rider's wings independent.

Some open poses have a plausible two-legged body and a detailed folded
bike hanging in space. The bike's dense spokes pull the neck pivot behind
the head. Use the grounded component for pivots, and move all parts of the
pack by one rigid translation. Never deform or simplify the prop itself.
"""
from types import SimpleNamespace

import numpy as np
from scipy import sparse
from scipy.sparse.csgraph import connected_components, dijkstra
from scipy.spatial import cKDTree

import rider


def ease(x,lo,hi):
    t=np.clip((x-lo)/(hi-lo),0.,1.)
    return t*t*(3.-2.*t)


def topology(m,h):
    v,source,inv=np.unique(np.round(m['v'].astype(float)/h,6),axis=0,
                           return_index=True,return_inverse=True)
    inv=inv.reshape(-1)
    tri=inv[m['f']]
    edges=np.c_[tri.ravel(),np.roll(tri,1,axis=1).ravel()]
    edges=np.unique(np.sort(edges[edges[:,0]!=edges[:,1]],axis=1),axis=0)
    edges=np.concatenate([edges,edges[:,::-1]])
    dist=np.linalg.norm(v[edges[:,0]]-v[edges[:,1]],axis=1)
    graph=sparse.csr_matrix((dist,edges.T),shape=(len(v),)*2)
    return v,source,inv,graph


def partition(a,v,graph):
    """Two planted feet that join, two hands that do not, one rear load."""
    x,y,z=v.T
    hip=a.aux['hipZ']/a.h
    neck=a.at('neck')[2]/a.h
    sh=a.at('shoulderR')[2]/a.h
    palms=[a.at('palm'+s)/a.h for s in 'RL']
    level=min(sh-.064,max(p[2] for p in palms)+.059)
    if not (.256<hip<.36 and hip+.207<sh<.72 and sh<neck<.809
            and .40<level<.56 and abs(palms[0][2]-palms[1][2])<.029):return

    def split(mask):
        labels=np.full(len(z),-1)
        _,labels[mask]=connected_components(graph[mask][:,mask],directed=False)
        return labels

    def which(labels,target,radius):
        hits=(labels>=0)&(np.linalg.norm(v-a.at(target)/a.h,axis=1)<radius)
        if hits.sum()<32:return -1
        counts=np.bincount(labels[hits])
        return int(counts.argmax()) if counts.max()>=.7*hits.sum() else -1

    lows=split(z<.081)
    below=split(z<level)
    boots=[which(lows,'ankle'+side,.102) for side in 'RL']
    trunk=[which(below,'ankle'+side,.102) for side in 'RL']
    tips=[which(below,'palm'+side,.077) for side in 'RL']
    if (-1 in boots+trunk+tips or len(set(boots))!=2 or trunk[0]!=trunk[1]
            or len(set(tips+trunk))!=3):return
    # A low wheel, kickstand or tail cannot be a third planted leg.
    if np.sum((lows>=0)&~np.isin(lows,boots))>.02*np.sum(lows>=0):return
    main=below==trunk[0]
    count,fitted=connected_components(graph,directed=False)
    body=fitted==fitted[main][0]
    if body.mean()<.42 or z[body].max()<.965:return
    pads,ends=[],[]
    for j,(side,s) in enumerate([('R',1),('L',-1)]):
        pad=lows==boots[j]
        tip=below==tips[j]
        if (not np.all(body[pad|tip]) or min(tip.sum(),pad.sum())<.008*len(v)
                or (s*y[pad]).min()<.014 or z[pad].min()>.014
                or (s*y[tip]).min()<.128 or z[tip].min()<max(.305,hip+.012)):return
        shoulder,elbow,wrist,palm,knee,ankle,toe=(
            a.at(name+side)/a.h for name in ('shoulder','elbow','wrist','palm','knee','ankle','toe'))
        if not (.058<s*shoulder[1]<.177 and .245<s*palm[1]<.445
                and s*(elbow[1]-shoulder[1])>.046 and s*(wrist[1]-elbow[1])>.045
                and s*(palm[1]-wrist[1])>.012 and abs(palm[0])<.13
                and shoulder[2]>elbow[2]>palm[2] and .11<knee[2]<hip-.035
                and .02<ankle[2]<.09 and toe[0]-ankle[0]>.043):return
        pads.append(pad)
        ends.append(tip)

    # Component bounds, not the vertex density of a spoke or seat. Every
    # vertex in a selected part must lie behind and above the pelvis.
    rear=np.full(count,-np.inf)
    lateral=rear.copy()
    top=rear.copy()
    bottom=-rear.copy()
    np.maximum.at(rear,fitted,x)
    np.maximum.at(lateral,fitted,abs(y))
    np.maximum.at(top,fitted,z)
    np.minimum.at(bottom,fitted,z)
    selected=(rear<-.026)&(bottom>hip+.084)&(top<neck+.15)&(lateral<.209)
    pack=selected[fitted]
    if (selected.sum()<2 or not .035<pack.mean()<.51
            or (body|pack).mean()<.957 or np.any(pack&body)):return
    p=v[pack]
    depth,span,height=np.ptp(p,axis=0)
    if not (.07<depth<.34 and .155<span<.418 and .045<height<.245
            and abs(p[:,1].min()+p[:,1].max())<.043
            and p[:,2].min()>hip+.105):return
    return SimpleNamespace(main=main,level=level,pads=pads,ends=ends,pack=pack,body=body,
                           hip=hip,sh=sh,neck=neck)


def dock(a,v,source,parts):
    """Seat the prop at the measured back. Check both mounting points."""
    pack=v[parts.pack].copy()
    body=v[parts.body]
    target=cKDTree(body)
    gap=target.query(pack)[0].min()
    if not .034<gap<.165:return
    chest=a.at('chest')/a.h
    dz=chest[2]-.5*(pack[:,2].max()+pack[:,2].min())
    if not -.167<dz<.064:return
    pack[:,2]+=dz
    back=body[(body[:,0]<chest[0])&(np.abs(body[:,1])<.09)&(np.abs(body[:,2]-chest[2])<.117)]
    if len(back)<56:return
    dist,idx=cKDTree(back[:,1:]).query(pack[:,1:])
    hits=(dist<.012)&(abs(pack[:,1])<.09)
    if hits.sum()<60:return
    depth=back[idx[hits],0]-pack[hits,0]
    # A little overlap prevents a sliver of daylight above a curved back.
    dx=min(np.quantile(depth,.005)+.004,np.quantile(depth,.055))
    if not (.008<dx<.159 and .0004<dx-depth.min()<.024 and np.mean(depth<dx)<.074):return
    pack[:,0]+=dx
    if pack[:,0].max()>chest[0]+.015:return
    dist,match=target.query(pack)
    supporting=body[match]
    ties=[]
    for sign in (-1,1):
        hits=np.flatnonzero((pack[:,1]*sign>.005)&(dist<.007)&
                            (abs(supporting[:,1])<.087)&(abs(supporting[:,2]-chest[2])<.071))
        if len(hits)<4:return
        i=hits[np.argmin(dist[hits])]
        ties.append([int(source[parts.pack][i]),int(source[parts.body][match[i]])])

    # Correct a pivot biased by a detached part. A pivot that already
    # sits in the skull stays where it is.
    pivots={}
    for k in ('neck','head'):
        x,_,z=a.at(k)/a.h
        pts=body[(abs(body[:,2]-z)<.022)&(abs(body[:,1])<.055)]
        if len(pts)<42:return
        if x<np.quantile(pts[:,0],.04)-.01:
            offset=float(np.quantile(pts[:,0],.275)-x)
            if not .01<offset<.236:return
            pivots[k]=offset
    return np.array([dx,0.,dz]),pivots,ties,float(gap)


def weights(a,v,graph,p):
    x,y,z=v.T
    hip,neck,sh,level,main=p.hip,p.neck,p.sh,p.level,p.main
    n=len(v)

    def reach(seed):
        return np.minimum(.84,dijkstra(graph,indices=np.flatnonzero(seed),min_only=True,limit=.84))

    # Work along the welded surface. A hand near the belly can still be
    # a long way from it along the skin. Kinks blend at measured joints.
    legs=[]
    arms=[]
    for j,(side,s) in enumerate([('R',1),('L',-1)]):
        at=lambda k:a.at(k+side)/a.h
        k=y*s
        pad=p.pads[j]
        shin=at('knee')[2]
        a0=at('ankle')
        toe=at('toe')
        h=toe-a0
        along=(v-a0)@h/(h@h)
        step=ease(along,.07,.94)
        ankle=ease(z,.043,.123)
        knee=ease(z,shin-.057,shin+.072)
        pole=reach(pad)
        leg=(1.-ease(z,.090,.272))*(1.-ease(pole,.058,.272))*ease(k,.001,.072)
        leg=np.maximum(leg,pad.astype(float))
        legs.append((side,leg,knee,ankle,step))
        tip=p.ends[j]
        distal=reach(tip)
        core=reach(main|(z>sh+.111)|(x<-.113)|(k<.054))
        arm=ease(core-distal,-.177,.194)
        arm*=ease(k,.055,.188)*(1.-ease(z,sh-.026,sh+.102))
        # Tip islands at a feather edge
        arm=np.maximum(arm,ease(k,.176,.226)*ease(z,.302,.35)*(1.-ease(z,level-.018,level+.044))*ease(x,-.117,-.052))
        arm*=ease(z,.239,.341)
        center=at('elbow')
        end=at('wrist')
        hand=at('palm')
        hinge=ease(k,center[1]*s-.068,center[1]*s+.04)
        wrist=ease(k,end[1]*s-.060,end[1]*s+.009)
        palm=ease(k,hand[1]*s-.029,hand[1]*s+.011)
        arms.append((side,arm,hinge,wrist,palm))
    W=np.zeros((n,len(a.names)))
    for s,leg,knee,ankle,step in legs:
        for key,b in [('hip',knee),('knee',(1.-knee)*ankle),
                       ('ankle',(1.-knee)*(1.-ankle)*(1.-step)),('toe',(1.-knee)*(1.-ankle)*step)]:
            W[:,a.index[key+s]]=leg*b
    for s,arm,hinge,wrist,palm in arms:
        for key,b in [('shoulder',1.-hinge),('elbow',hinge*(1.-wrist)),('wrist',hinge*wrist*(1.-palm)),('palm',hinge*wrist*palm)]:
            W[:,a.index[key+s]]=arm*b
    rest=np.maximum(0.,1.-W.sum(1))
    torso=ease(z,hip-.035,hip+.128)
    chest=ease(z,hip+.128,sh-.022)
    cap=ease(z,neck-.056,neck+.097)
    cap[p.pack]=0.
    W[:,a.index['pelvis']]=rest*(1.-cap)*(1.-torso)
    W[:,a.index['waist']]=rest*(1.-cap)*torso*(1.-chest)
    W[:,a.index['chest']]=rest*(1.-cap)*torso*chest
    W[:,a.index['head']]=rest*cap
    W/=W.sum(1,keepdims=True)
    g=graph.copy()
    g.data=1./np.maximum(g.data,.002)
    degree=g@np.ones(n)
    J=sparse.diags(1./np.where(degree>0,degree,1.))@g+sparse.diags((degree==0).astype(float))
    initial=W.copy()
    for _ in range(10):W=.26*initial+.74*(J@W)

    # The whole load and its seat move rigidly with the chest. The
    # shoulder and neck keep their distinct motion past a short margin.
    fixed=ease(-x,-.061,-.009)*(1-ease(abs(y),.094,.167))*ease(z,.386,.516)*(1-ease(z,.614,.754))*p.body
    fixed[p.pack]=1.
    W*=1.-fixed[:,None]
    W[:,a.index['chest']]+=fixed
    slots=np.argsort(-W,axis=1,kind='stable')[:,:4]
    selected=np.take_along_axis(W,slots,axis=1)
    mass=selected.sum(axis=1,keepdims=True)
    if not np.isfinite(selected).all() or mass.min()<.88 or selected.min()<0:return
    return slots,selected/mass


def attach(r):
    """Only on the dismounted design, before computing any camera views."""
    spec=r.spec
    if (spec.get('rig')!='biped' or spec.get('landmarks') or spec.get('winged')
            or any(k in r.aux for k in ('torso','drape','collar','handFans','low_tail','rear_mount'))
            or not rider.alternative(spec)):return
    a=SimpleNamespace(at=r.p.__getitem__,index={k:i for i,k in enumerate(r.names)},
                      names=r.names,h=r.size[2],aux=r.aux)
    m=r.surface
    v,src,inv,g=topology(m,a.h)
    p=partition(a,v,g)
    if p is None:return
    place=dock(a,v,src,p)
    if place is None:return
    shift,pivots,ties,gap=place
    assignment=weights(a,v,g,p)
    if assignment is None:return
    slots,w=assignment
    mask=p.pack[inv]
    moved=m['v'].copy()
    moved[mask]+=shift*a.h
    # The load belongs inside the original silhouette bounds. Changing
    # the overall dimensions would invalidate downstream scale and sockets.
    if not np.allclose(np.ptp(moved,axis=0),r.size,rtol=1.e-5,atol=1.e-4):return
    m['v'][:]=moved
    m['joints'][:]=slots[inv]
    m['weights'][:]=w[inv]
    for k,dx in pivots.items():
        r.p[k][0]+=dx*a.h
        r.bind[a.index[k]]=r.p[k]
    r.aux['rear_mount']=dict(pairs=ties,offset_cm=(shift*a.h).tolist(),
                             original_gap_cm=float(gap*a.h),vertices=int(mask.sum()))
    return True


def check(a,xyz):
    """Recheck after seam welding, serialization and posed deformation."""
    pairs=np.asarray(a.aux['rear_mount']['pairs'])
    if pairs.shape!=(2,2) or pairs.dtype.kind not in 'iu' or pairs.min()<0 or pairs.max()>=len(xyz):return False
    gap=np.linalg.norm(xyz[pairs[:,0]]-xyz[pairs[:,1]],axis=1)
    return bool(np.max(gap)<.008*a.h)
