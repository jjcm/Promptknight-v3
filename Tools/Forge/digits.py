"""Contact rig for a visibly open thumb and curled fingers.

Measure a cavity through the cross section of each glove. The hollow in
the inside of a *solid* mitten has the opposite normal orientation. Only
enable bends with positive exterior evidence and two well separated lips.
The topology of the reconstructed surface remains unchanged.
"""
from dataclasses import dataclass
import numpy as np
from scipy.spatial import cKDTree
from scipy.spatial.transform import Rotation
from scipy.sparse import coo_matrix
import pose,palmfit

@dataclass
class Glove:
    side:int
    palm:int
    wrist:int
    reach:float
    indices:np.ndarray
    anchors:np.ndarray
    influence:np.ndarray
    void:np.ndarray
    gap:float
    inward:float

    def rotations(self,angles):
        signs=1-2*self.side
        # Four natural flexion zones and limited abduction at the thumb
        # and index. The mesh can be fused between adjacent knuckles.
        v=np.asarray(angles)
        out=np.zeros(v.shape[:-1]+(4,3))
        out[...,0,:]=v[...,0:3]*[signs,1.,signs]
        out[...,1,:]=v[...,3:6]*[signs,1.,signs]
        out[...,2,0]=v[...,6]*signs
        out[...,3,0]=v[...,7]*signs
        return Rotation.from_rotvec(out.reshape(-1,3)).as_matrix().reshape(*out.shape,3)

    def flex(self,points,angles,weights=None):
        # In palm-local centimetres, rest axes. Full surface or an
        # explicitly supplied set of subsamples.
        w=self.influence if weights is None else weights
        R=self.rotations(angles)
        out=points.copy()
        for i in range(4):
            out+=w[:,i,None]*((points-self.anchors[i])@(R[i].T-np.eye(3)))
        return out

def inspect(a,k):
    lookup=a.__dict__.setdefault('_finger_shape',{})
    if k not in lookup:lookup[k]=analyze(a,k)
    return lookup[k]

def analyze(a,k):
    if a.kind!='biped':return
    ids,area=palmfit.samples(a,k)
    wrist,palm=palmfit.group(a,k)
    reach=a.length('palm'+'RL'[k])
    if reach<3.7 or len(ids)<350:return
    sign=np.array([1.,1.-2.*k,1.])
    m=a.surface()
    q=(m['v'][ids]-a.p[palm])*sign/reach
    x,y,z=q.T
    v=(x>-.1)&(x<.64)
    if v.sum()<70:return
    # The thumb lies across from the index and middle fingers. Recover
    # the maximal opening in that slab, irrespective of the cuff.
    yy,zz=np.meshgrid(np.linspace(-.64,-.21,31),np.linspace(-.31,.06,31))
    sites=np.stack([yy,zz],2).reshape(-1,2)
    clearance=cKDTree(q[v,1:]).query(sites)[0]
    select=np.argmax(clearance-.26*np.linalg.norm(sites-[-.46,-.14],axis=1))
    c=sites[select]
    gap=clearance[select]
    if not .117<gap<.36:return
    dist=np.linalg.norm(q[:,1:]-c,axis=1)
    facing=(m['n'][ids,1:]*sign[1:]*(c-q[:,1:])).sum(1)/np.maximum(dist,.0001)
    inside=v&(dist<gap+.174)
    if area[inside].sum()<reach**2*.2:return
    inward=area[inside]@facing[inside]/area[inside].sum()
    if inward<.289:return
    theta=np.arctan2(z-c[1],y-c[0])
    rim=np.histogram(theta[inside],np.linspace(-np.pi,np.pi,9),weights=area[inside])[0]
    if np.count_nonzero(rim>.011*reach*reach)<6:return
    finger=(y>c[0]-.06)&(z<c[1]-.232)&(y<.54)
    thumb=(y<c[0]-.126)&(z<c[1]+.07)&(x>-.18)
    if min(thumb.sum(),finger.sum())<32:return
    left,right=np.quantile(x[finger],[.022,.98])
    if not .48<right-left<1.95:return
    # Fan from the knuckle band into three zones. Separate the index
    # where possible. The last two digits can move together at the heel.
    cut=c[0]-.059
    boundary=pose.ease((cut+.068-y)/.136)
    across=np.clip((x-left)/(right-left),0.,1.)
    amount=pose.ease((c[1]+.132-z)/.452)
    index=pose.ease((across-.65)/.18)
    little=pose.ease((.51-across)/.23)
    base=amount*(1.-boundary)
    tip=pose.ease((c[1]+.538-z)/.73)*boundary*pose.ease((x+.46)/.59)
    mask=np.isin(m['joints'][ids],[palm,wrist])
    capacity=(mask*m['weights'][ids]).sum(1)
    blend=pose.ease((capacity-.883)/.089)
    W=np.stack([tip,index*base,(1.-index-little)*base,little*base],axis=1)*blend[:,None]
    # Diffuse only across welded neighbours. Smoothing in 3D can tie
    # fingertips to the thumb through a small air gap.
    xyz,ref,rev=np.unique(q.round(4),axis=0,return_index=True,return_inverse=True)
    rev=rev.ravel()
    table=np.full(len(m['v']),-1)
    table[ids]=rev
    tri=table[m['f']]
    i,j=tri.ravel(),np.roll(tri,1,axis=1).ravel()
    keep=(i>=0)&(j>=0)&(i!=j)
    i,j=i[keep],j[keep]
    graph=coo_matrix((np.ones(len(i)),(i,j)),shape=(len(ref),)*2).tocsr()
    graph=graph+graph.T
    graph.data[:]=1.
    norm=1.+np.asarray(graph.sum(1))
    soft=W[ref]
    for _ in range(6):soft=.201*W[ref]+.799*(soft+graph@soft)/norm
    soft=soft[rev]*blend[:,None]
    soft[soft<.003]=0.
    # The wrist/palm weights do not vote near a rotational seam unless
    # there is enough distal surface to drive each new joint.
    total=area@soft
    # The thumb's usable area shrinks where the base shares a sleeve
    # weight. Allow that overlap without relaxing the three finger pads.
    if (total<np.array([.252,.34,.34,.34])*reach**2).any():return
    pivots=[]
    for h,active in enumerate([thumb,finger,finger,finger]):
        support=soft[:,h]*active*area
        if support.sum()<.035*reach*reach:return
        p=support@q/support.sum()
        p[1]=np.median(y[thumb])+.077 if h==0 else np.quantile(y[finger],.763)
        p[2]=c[1]+(.395 if h==0 else .069)
        pivots.append(p*sign*reach)
    return Glove(k,palm,wrist,reach,ids,np.stack(pivots),soft,c,gap,inward)

def drive(a,g,k,scale,seat,verbose=False):
    """Resolve pressure inside a rigid grip, preserving the wrist frame."""
    import sleeve
    from scipy.optimize import least_squares
    cache=a.__dict__.setdefault('_finger_drives',{})
    signature=(int(g),k,round(float(scale),4))
    if signature in cache:return cache[signature]
    glove=inspect(a,k)
    if glove is None:return
    pos,R=seat
    if k and g<2:return
    field=sleeve.swept(g) if k else palmfit.shell(g)
    original=palmfit.shell(g)
    m=a.surface()
    w=glove.influence
    idx,area=palmfit.samples(a,k)
    coords=m['v'][idx]-a.p[glove.palm]
    pts=(pos+coords@R.T)/scale
    gap=field(pts)*scale
    select=(gap<(5.1 if k else 3.09))
    if select.sum()<18:return
    part=coords[select]
    ww=w[select]
    weight=np.sqrt(np.minimum(area[select],1.7))
    index=np.where(ww[:,1]>.421)[0]
    fingertip=np.array([4.02,.664,3.37])
    if not k and (len(index)<3 or np.linalg.norm(pts[select][index]-fingertip,axis=1).min()>4.62):return
    nominal=np.array([.18,.13,.115,.201,.159,.138,.165,.15])
    nominal=np.r_[nominal,[.52,.63,.47,.065,.086,.061]]
    if k:
        # Seat the pads across the underside. Check both extremes of
        # shoulder protraction. The thumb should stay on the near side
        # even when the far fingers unroll to pass the magazine well.
        pads=[np.flatnonzero(ww[:,i]>.36) for i in range(4)]
        if min(map(len,pads))<4:return
        off=[sleeve.RETRACT[g],0.,0.]
        def pads_on_rail(local):
            fore=original(local)*scale
            back=original(local-off)*scale
            high=np.array([np.sort(fore[ids])[:3].mean() for ids in pads])
            low=np.array([np.sort(back[ids])[:3].mean() for ids in pads])
            return np.r_[np.maximum(0.,high-.17)*[.231,.179,.188,.136],
                         np.maximum(0.,low-.14)*[.144,.137,.134,.091],
                         1.36*max(0.,low.min()+.079),1.27*max(0.,high.min()+.069)]
    def align(x):
        return pos+x[8:11],Rotation.from_rotvec(x[11:]).as_matrix()@R
    def sample(x,points=part,W=ww):
        seat,turn=align(x)
        return (seat+glove.flex(points,x[:8],W)@turn.T)/scale
    def cost(x,press):
        local=sample(x)
        d=field(local).astype(float)*scale
        peak=np.sort(np.minimum(0.,d+.306))[:14]
        A=np.r_[weight*np.minimum(0.,d+.184)*.37,peak*.364,peak[:4]*.68,
                x/nominal*.057,np.diff(x[[3,6,7]])*.97]
        if k:
            A=np.r_[A,pads_on_rail(local)]
        else:
            d=np.linalg.norm(local[index]-(fingertip+[-.252*press,.33*(1.-press),.19*(1.-press)]),axis=1)
            # The index tracks the stroke. On a fused hand spread this
            # over the first knuckle so there is no break at the web.
            A=np.r_[A,(.21+.16*press)*np.maximum(0.,np.sort(d)[:4]-.36)]
        return A
    hi=nominal*(1.71 if not k else 1.97)
    def optim(start,pressed):
        def jac(x):
            h=.00027
            return np.column_stack([(cost(x+d,pressed)-cost(x-d,pressed))/(2*h) for d in h*np.eye(len(start))])
        return least_squares(lambda x:cost(x,pressed),start,bounds=(-hi,hi),ftol=.00031,jac=jac,max_nfev=21).x
    neutral=np.zeros(14)
    hold=optim(neutral,0.)
    push=hold.copy()
    if not k:
        def stroke(b):
            test=hold.copy()
            test[:8]=b
            return np.r_[cost(test,1.),.7*(b-hold[:8])]
        push[:8]=least_squares(stroke,hold[:8],bounds=(-hi[:8],hi[:8]),ftol=.0005,
                               jac='3-point',diff_step=.003,max_nfev=21).x
    def evaluate(u):
        v=sample(u,coords,w)
        contact=original(v)*scale
        t=float(np.linalg.norm(v[select][index]-fingertip,axis=1).min()) if not k else 0.
        return np.array([field(v).min()*scale,area[np.abs(contact)<.62].sum(),t])
    base=evaluate(neutral)
    altered=evaluate(hold)
    closed=evaluate(push)
    if verbose:print('before',base.round(3),'hold',altered.round(3),'press',closed.round(3),'angle',hold.round(3),'step',(push-hold).round(3),flush=True)
    if min(closed[0],altered[0])<min(-.667,base[0]-.031) or min(closed[1],altered[1])<6.*scale:return
    if k:
        # Probe every centimetre of the moving seat, including the gap
        # between the receiver and the raised forward rail.
        grip=sample(hold,coords,w)
        if min(closed[0],altered[0])<-.714:return
        for step in np.arange(sleeve.RETRACT[g]+1.):
            if original(grip-[step,0.,0.]).min()*scale>.572:return
    adjusted=align(hold)
    report=dict(hold=hold[:8].tolist(),press=push[:8].tolist(),original=base.round(4).tolist(),
                after=altered.round(4).tolist(),peak=closed.round(4).tolist())
    cache[signature]=(adjusted,report)
    return cache[signature]

def bake(a,clips):
    import copy,mechanism,phalanges
    a,clips,separate=phalanges.bake(a,clips)
    active=sorted(set(k for track in clips.values()
                  for k in track.get('edit',{}).get('digits',{})))
    if not active:return a,clips,separate
    gloves={side:inspect(a,'RL'.index(side)) for side in active}
    out={name:dict(track,poses=[copy.copy(p) for p in track['poses']]) for name,track in clips.items()}
    meta=dict(separate)
    for side,glove in gloves.items():
        if glove is None:raise ValueError('Grasp geometry changed since tracking')
        if len(a.names)+4>128:raise ValueError('Too many finger pivots')
        n=len(a.names)
        names=['digit'+side+str(j) for j in range(4)]
        assert not set(names).intersection(a.names)
        a.names=list(a.names)+names
        a.index={name:i for i,name in enumerate(a.names)}
        a.p=np.vstack([a.p,a.p[glove.palm]+glove.anchors])
        a.parent=np.r_[a.parent,np.full(4,glove.palm)]
        a.rel=a.p-a.p[a.parent]
        a.rel[0]=a.p[0]
        m=a.surface()
        js,wt=m['joints'],m['weights']
        # Use one skinning blend on both sides of every duplicated UV
        # boundary, including the separate corners on repaired seams.
        _,source=np.unique(np.round(m['v'],4),axis=0,return_inverse=True)
        source=source.ravel()
        remap=np.full(source.max()+1,-1)
        remap[source[glove.indices]]=np.arange(len(glove.indices))
        j=remap[source]
        pick=np.flatnonzero((j>=0)&(glove.influence[j].sum(1)>.001))
        ids=glove.indices[j[pick]]
        W=glove.influence[j[pick]]
        row=np.arange(len(pick))[:,None]
        base=np.zeros((len(pick),len(a.names)))
        np.add.at(base,(row,js[ids]),wt[ids])
        # Take all new weight from the two original hand links. Preserve
        # the sleeve's response to forearm pronation.
        amount=W.sum(1)
        links=[glove.wrist,glove.palm]
        available=base[:,links].sum(1)
        base[:,links]*=1.-amount[:,None]
        base[:,n:]=W*available[:,None]
        chosen=np.argsort(-base,axis=1)[:,:4]
        updated=np.take_along_axis(base,chosen,axis=1)
        updated/=updated.sum(1)[:,None]
        js[pick]=chosen
        wt[pick]=updated
        report={}
        for name,track in out.items():
            poses=track['poses']
            settings=track.get('edit',{}).get('digits',{}).get(side)
            angles=np.zeros((len(poses),8))
            if settings:
                hold=np.asarray(settings['hold'])
                press=np.asarray(settings['press'])
                angles[:]=hold
                if side=='R' and name.startswith('fire_'):
                    # The measured recoil controls the finger. A short
                    # lead seats the index before the slide moves.
                    curve=mechanism.timing(name,track)[:,1]
                    phase=np.arange(len(curve))
                    lead=.013*(len(curve)-1)/track['length']
                    pressure=np.interp(phase+lead,phase,curve)
                    pressure[0]=pressure[-1]=0.
                    angles+=pressure[:,None]*(press-hold)
                if side=='L' and name.startswith('reload'):
                    release=mechanism.catch(np.linspace(0.,1.,len(poses)))
                    angles*=1.-pose.ease(release[:,None]*1.67)
                report[name]=dict(original=settings['original'],after=settings['after'],
                                  press=settings['peak'],flex=np.degrees(np.ptp(angles,axis=0)).round(3).tolist())
            rots=glove.rotations(angles)
            for frame,rot in zip(poses,rots):
                parent=frame.r[glove.palm]
                frame.p=np.vstack([frame.p,frame.p[glove.palm]+glove.anchors@parent.T])
                frame.r=np.concatenate([frame.r,parent@rot])
                frame.a=a
                frame.idx=a.index
        meta[side]=dict(names=names,area_vertices=len(pick),opening_cm=round(glove.gap*glove.reach,4),
                        facing=round(glove.inward,5),tracks=report)
    return a,out,meta
