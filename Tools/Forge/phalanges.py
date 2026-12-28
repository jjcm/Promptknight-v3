"""Joint chains for hands with individually reconstructed fingers.

Solve and skin in a consistent palm frame. A brush across the tip of a
finger must not paint the next finger across a narrow air gap. Use the
surface graph, with duplicate seam positions collapsed, for ownership.
"""
import numpy as np
from scipy.sparse import coo_matrix,diags
from scipy.sparse.csgraph import dijkstra
import palmfit,pose


def basis(a,k):
    if 'RL'[k] not in a.aux.get('handFans',{}):return
    cache=a.__dict__.setdefault('_hand_shape',{})
    if k not in cache:cache[k]=Hand(a,k)
    return cache[k]


def circle(c,s,axis):
    """Series of rotation matrices about an axis."""
    m=np.zeros((c.size,3,3))
    i,j=(axis+1)%3,(axis+2)%3
    m[:,axis,axis]=1.
    m[:,i,i]=m[:,j,j]=c
    m[:,j,i]=s
    m[:,i,j]=-s
    return m


def rotate(angles,axis):return circle(np.cos(angles),np.sin(angles),axis)


def thumbplace(q):return rotate(q[:,1],0)@rotate(-q[:,0],2)


def fingerplace(q):return rotate(q[:,0],2)@rotate(-q[:,1],1)


def bends(directions):
    u=directions/np.maximum(1.e-9,np.linalg.norm(directions,axis=-1,keepdims=True))
    x,y,z=u.T
    return np.stack([np.arctan2(y,x),np.arcsin(z.clip(-1.,1.))],1)


class Hand:
    def __init__(self,a,k):
        h=a.aux['handFans']['RL'[k]]
        self.key='RL'[k]
        self.hand=np.asarray(h['axes'])
        self.length=h['reach']
        self.wrist,self.palm=palmfit.group(a,k)
        self.ids,self.area=palmfit.samples(a,k)
        self.p=a.p[self.palm]
        self.rest=(a.surface()['v'][self.ids]-self.p)@self.hand
        bones=[(np.asarray(q)-self.p)@self.hand for q in h['digits']]
        # The first thumb joint is at the base of the thenar eminence.
        # Allow opposition here and at the first knuckle independently.
        heel=bones[0][0]*.49+np.array([-.078,0.,-.015])*self.length
        bones[0]=np.vstack([heel,bones[0]])
        self.chains=np.stack(bones)
        self.count=len(bones)
        self.size=self.count*3
        self.links=self.chains[:,1:]-self.chains[:,:3]
        d=self.links[0]/np.linalg.norm(self.links[0],axis=1)[:,None]
        thumb=np.stack([np.arcsin(d[:,0].clip(-1.,1.)),np.arctan2(d[:,2],d[:,1])],1)
        flex=bends(self.links[1:].reshape(-1,3))
        zero=flex.reshape(-1,3,2)[:,0].copy()
        self.straight=np.r_[thumb.ravel(),np.c_[zero,np.zeros((len(zero),2))].ravel()]
        self.neutral=np.concatenate((thumbplace(thumb),fingerplace(flex))).transpose(0,2,1)
        self.influence=self.paint(a)
        self.matrix,self.fixed=self.linear(self.rest,self.influence)

    def paint(self,a):
        m=a.surface()
        q,source,rev=np.unique(self.rest.round(4),axis=0,return_inverse=True,return_index=True)
        rev=rev.ravel()
        n=len(q)
        lookup=np.full(len(m['v']),-1)
        lookup[self.ids]=rev
        tri=lookup[m['f']]
        i,j=tri.ravel(),np.roll(tri,1,axis=1).ravel()
        ok=(i>=0)&(j>=0)&(i!=j)
        i,j=i[ok],j[ok]
        G=coo_matrix((np.ones(len(i)),(i,j)),shape=(n,n)).tocsr()
        G=G+G.T
        i,j=G.nonzero()
        G.data[:]=np.linalg.norm(q[i]-q[j],axis=1)
        scores=[];bands=[];gates=[]
        L=self.length
        for k,(piece,link) in enumerate(zip(self.chains,self.links)):
            # Find the closest point on a piecewise linear finger and
            # measure distance down that path in centimetres.
            length=np.linalg.norm(link,axis=1)
            S=np.r_[0.,length.cumsum()]
            u=link/length[:,None]
            x=q[:,None,:]-piece[None,:-1,:]
            t=(x*u).sum(2)
            r=np.linalg.norm(x-np.clip(t,0,length)[:,:,None]*u,axis=2)
            which=r.argmin(1)
            v=np.arange(n)
            along=S[which]+t[v,which]
            radius=r[v,which]
            distal=S[1]+length[1]*.31
            score=radius+np.maximum(0.,distal-along)*.89
            # Seed the free end on its own cylinder. Geodesic distance
            # gives a single stable branch at every point of the web.
            top=np.linalg.norm(q-piece[-1],axis=1)
            seeds=np.argsort(top)[:max(3,min(9,len(q)//180))]
            distance=dijkstra(G,indices=seeds,directed=False,min_only=True)
            path=np.where(np.isfinite(distance),distance,np.maximum(0.,S[-1]-along)+radius)
            gap=path-(S[-1]-distal)
            scores.append(.43*gap+.57*score)
            width=np.maximum(.088*L,np.minimum(.164*L,length*.87))
            bands.append(pose.ease((along[:,None]-S[:3])/width+.5))
            gates.append(1.-pose.ease((radius/L-.092)/.112))
        scores=np.stack(scores,1)
        vote=np.exp(-((scores-scores.min(1)[:,None])/(.038*L))**2)
        vote/=np.maximum(1.,vote.sum(1))[:,None]
        W=np.zeros((n,self.size))
        for i,band in enumerate(bands):
            splits=band-np.c_[band[:,1:],np.zeros(n)]
            W[:,3*i:3*i+3]=splits*(vote[:,i]*gates[i])[:,None]
        G.data[:]=1./np.maximum(G.data,.015*L)
        smooth=diags(1./np.maximum(.001,np.asarray(G.sum(1)).ravel()))@G
        anchor=W
        for _ in range(3):W=.35*anchor+.65*(smooth@W)
        capacity=(np.isin(m['joints'][self.ids],[self.wrist,self.palm])*m['weights'][self.ids]).sum(1)
        W*=pose.ease((capacity[source]-.798)/.19)[:,None]
        W[W<.005]=0.
        # Reserve one of four skin influences for the palm at a web.
        keep=np.argsort(-W,axis=1)
        np.put_along_axis(W,keep[:,3:],0.,axis=1)
        W/=np.maximum(1.,W.sum(1,keepdims=True))
        return W[rev]

    def rotations(self,angles):
        q=np.atleast_2d(angles)
        thumb=thumbplace(q[:,:6].reshape(-1,2)).reshape(len(q),3,3,3)
        f=q[:,6:].reshape(-1,4)
        flex=np.stack((np.repeat(f[:,0],3),np.cumsum(f[:,1:],axis=1).ravel()),1)
        bent=fingerplace(flex).reshape(len(q),self.size-3,3,3)
        result=np.concatenate((thumb,bent),axis=1)@self.neutral
        return result[0] if np.ndim(angles)==1 else result

    def joints(self,r):
        turns=r.reshape(-1,3,3,3)
        offsets=np.einsum('ijkl,ijl->ijk',turns,self.links)
        return self.chains[:,:1]+np.concatenate([np.zeros_like(offsets[:,:1]),offsets.cumsum(1)],1)

    def linear(self,v,w):
        # Combine all terms that depend only on the bind pose. The solve
        # can now evaluate the entire skin in one small matrix product.
        n=len(v)
        h=w.reshape(n,self.count,3)
        remaining=h[:,:,::-1].cumsum(2)[:,:,::-1]-h
        arm=(v[:,None,None,:]-self.chains[None,:,:3])*h[:,:,:,None]
        mat=arm+remaining[:,:,:,None]*self.links
        fixed=v+(h.sum(2)@self.chains[:,0])-v*w.sum(1,keepdims=True)
        return np.ascontiguousarray(mat.reshape(n,-1)),fixed

    def place(self,r):
        return self.fixed+self.matrix@r.transpose(0,2,1).reshape(-1,3)

def recover(h,setting,t):
    """Open the fingers to clear a rail, then close onto the moving cell."""
    import mechanism
    u=mechanism.catch(t)[:,None]
    y=pose.ease(u)
    relax=pose.ease(np.clip(np.sin(u*np.pi)*1.58,0.,1.))
    rise=np.asarray(setting['hold'])
    cell=np.asarray(setting['regrip'])
    angles=rise+(cell-rise)*y
    # The index extends first. The thumb stays opposed throughout.
    softness=np.r_[[.11,.08,.18,.21,.26,.25],np.tile([.24,.42,.52,.49],h.count-1)]
    return angles+(h.straight-angles)*relax*softness


def action(h,name,track,setting):
    import mechanism
    poses=track['poses']
    n=len(poses)
    if not setting:
        # A relaxed hand is driven by wrist travel in the extracted take.
        # Fold the last two digits a little more than the index at rest.
        p=np.stack([q.p[h.wrist]-q.p[0] for q in poses])
        loop=track.get('loop',False)
        if n>3:
            from scipy.ndimage import gaussian_filter1d
            # Cycles have no repeated endpoint. Differentiate across the
            # seam and smooth the activation in seconds, after saturation.
            hz=(n-int(not loop))/max(.01,track['length'])
            mode='wrap' if loop else 'nearest'
            dp=.5*(np.roll(p,-1,axis=0)-np.roll(p,1,axis=0)) if loop else np.gradient(p,axis=0)
            v=np.linalg.norm(dp,axis=1)*hz
            effort=pose.ease(gaussian_filter1d(v,.018*hz,mode=mode)/(h.length*9.2))
            speed=.402+.32*gaussian_filter1d(effort,.048*hz,mode=mode)
        else:speed=np.full(n,.402)
        rest=h.straight.copy()
        rest[:6]=[.388,.976,.474,1.087,.593,1.393]
        hand=np.array([[.106,.59,.82,.44],[.012,.67,.89,.536],[-.034,.78,.961,.611],[-.133,.869,1.02,.698]])
        rest[6:]=hand[:h.count-1].ravel()
        return h.straight+speed[:,None]*(rest-h.straight)
    if 'regrip' in setting:return recover(h,setting,np.linspace(0.,1.,n))
    angles=np.tile(setting['hold'],(n,1))
    if h.key=='R' and name.startswith('fire_'):
        curve=mechanism.timing(name,track)[:,1]
        phase=np.arange(n)
        lead=.013*(n-1)/track['length']
        pull=np.interp(phase+lead,phase,curve)
        pull[0]=pull[-1]=0.
        angles+=pull[:,None]*(np.asarray(setting['press'])-angles)
    return angles


def bind(a,h,n):
    m=a.surface()
    js,wt=m['joints'],m['weights']
    _,source=np.unique(np.round(m['v'],4),axis=0,return_inverse=True)
    source=source.ravel()
    remap=np.full(source.max()+1,-1)
    remap[source[h.ids]]=np.arange(len(h.ids))
    j=remap[source]
    pick=np.flatnonzero((j>=0)&(h.influence[j].sum(1)>.001))
    ids=h.ids[j[pick]]
    W=h.influence[j[pick]]
    row=np.arange(len(pick))[:,None]
    base=np.zeros((len(pick),n+h.size))
    np.add.at(base,(row,js[ids]),wt[ids])
    links=[h.wrist,h.palm]
    capacity=base[:,links].sum(1)
    base[:,links]*=1.-W.sum(1,keepdims=True)
    base[:,n:]=W*capacity[:,None]
    chosen=np.argsort(-base,axis=1)[:,:4]
    updated=np.take_along_axis(base,chosen,axis=1)
    updated/=updated.sum(1,keepdims=True)
    js[pick]=chosen
    wt[pick]=updated
    return len(pick)


def bake(a,clips):
    import copy
    if not getattr(a,'aux',{}).get('handFans'):return a,clips,{}
    out={name:dict(track,poses=[copy.copy(p) for p in track['poses']]) for name,track in clips.items()}
    meta={}
    for k,side in enumerate('RL'):
        h=basis(a,k)
        if not h:continue
        n=len(a.names)
        if n+h.size>128:raise ValueError('Too many finger links')
        names=['finger'+side+str(i) for i in range(h.size)]
        assert not set(names).intersection(a.names)
        count=bind(a,h,n)
        a.names=list(a.names)+names
        a.index={name:i for i,name in enumerate(a.names)}
        parent=n+np.arange(h.size)-1
        parent[::3]=h.palm
        rest=h.p+h.chains[:,:3].reshape(-1,3)@h.hand.T
        a.p=np.vstack([a.p,rest])
        a.parent=np.r_[a.parent,parent]
        a.rel=a.p-a.p[a.parent]
        a.rel[0]=a.p[0]
        stats={}
        for name,track in out.items():
            info=track.get('edit',{}).get('fingers',{}).get(side)
            angles=action(h,name,track,info)
            rotation=h.rotations(angles)
            mark=track.get('edit',{}).get('hand_edit',{}).get(side,{}).get('settle')
            if mark is not None:
                import timing
                # The landing was fitted to the splayed fingers of the
                # actual mesh. Close the gap before its first loaded frame.
                assert name=='down' and not info and len(mark)==len(track['poses'])
                press=track['edit']['hand_edit'][side].get('press')
                goal=np.eye(3) if press is None else h.rotations(np.array(press))
                rotation=timing.interp(rotation,goal,np.array(mark)[:,None])
            if info:
                stats[name]=dict(contact=info['contact'],pull_cm=info['pull_cm'],
                     loaded=info['loaded'],excursion_deg=np.degrees(np.ptp(angles,axis=0)).round(3).tolist())
            for p,r in zip(track['poses'],rotation):
                # Bones are children of the preceding phalanx. Export
                # component poses and let the writer store local channels.
                axes=p.r[h.palm]@h.hand
                anchors=h.joints(r)[:,:3].reshape(-1,3)
                p.p=np.vstack([p.p,p.p[h.palm]+anchors@axes.T])
                p.r=np.concatenate([p.r,axes@r@h.hand.T])
                p.a=a
                p.idx=a.index
        meta[side]=dict(names=names,model='phalanges',area_vertices=count,
                        chains=h.count,wrist_shift_cm=round(a.aux['handFans'][side]['shift_cm'],4),
                        tracks=stats)
    return a,out,meta

def reference(a,p,mesh):
    """Use the glove articulation on the film slate and pose examples.

    The optical reader still sees the original two hand landmarks. The
    additional knuckles are local to the palm, with no extra image labels.
    """
    import grasp
    for k in range(2):
        h=basis(a,k)
        if not h or 'finger'+h.key+'0' in a.index:continue
        g=p.weaponId if p.weapon is not None else -1
        if g>=0 and getattr(a,'shape_grip',False):
            q=grasp.seating(a,g,k,p.weaponS)[2]['hold']
        else:
            closed=grasp.seed(h,max(0,g),k,p.weaponS)[2]
            q=h.straight+(closed-h.straight)*(.194 if g<0 else .72)
        r=h.rotations(q)
        axes=p.r[h.palm]@h.hand
        mesh['v'][h.ids]+=(h.place(r)-h.rest)@axes.T
        direction=a.surface()['n'][h.ids]@h.hand
        delta=np.einsum('ij,jkl,il->ik',h.influence,r-pose.I,direction)
        mesh['n'][h.ids]+=delta@axes.T
