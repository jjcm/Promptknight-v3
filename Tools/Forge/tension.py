"""Project stretched surface edges against the extreme poses of one skin."""
import ctypes,time
import numpy as np
from scipy import sparse
import motion_kernel


def limits(a,m,first):
    v=m['v'][first]
    j=m['joints'][first]
    w=m['weights'][first]
    resist=np.ones(len(v))
    def mass(labels):
        return np.sum(w*np.isin(j,[i for i,key in enumerate(a.names) if key.startswith(labels)]),axis=1)
    # Avoid disturbing the soles, surface-fitted weapon contact, or eyes.
    if a.kind=='biped':
        # Keep the supporting sole fixed, ease into the high cuff. A
        # hard lock up to the shin can trap a knee spike on tall boots.
        resist[v[:,2]<.088*a.h]=3.5
        resist[(v[:,2]<.052*a.h)|(mass(('palm','finger','wrist'))>.074)]=0.
        resist[v[:,2]>a.at('head')[2]+.062*a.h]=0.
        resist[(mass(('braid','brow','mandible'))>.09)]=0.
    elif a.kind in ('quadruped','crawler'):
        resist[v[:,2]<.057*a.h]=0.
        if a.kind=='quadruped':
            resist[mass(('mandible','ear','jaw','brow'))>.10]=27.
            head=a.at('head')
            # An ear can sit on the same island as the scruff. The eye
            # and muzzle stay locked, while rear joins may ease into the
            # neck under the extremes of pitch in a dive.
            rear=(v[:,0]<head[0]-.075*a.h)
            high=(v[:,2]>head[2]-.019*a.h)
            resist[high&rear]=np.maximum(resist[high&rear],3.1)
            resist[high&~rear]=0.
    elif a.kind=='radial':
        resist[v[:,2]>.371*a.h]=0.
        for arm in a.aux['gripArms']:
            keys=tuple(f't{arm}_{i}' for i in range(1,10))
            resist[mass(keys)>.1]=0.
    return resist


def extremes(poses,count):
    if len(poses)<=count:return poses
    # Include the frame furthest from any already represented rotation.
    # A fast cuff swing may fall entirely between two uniform samples.
    r=np.stack([p.r for p in poses]).reshape(len(poses),-1).astype('f')
    seen=np.zeros(len(r),bool)
    dist=np.full(len(r),np.inf)
    i=0
    for _ in range(count):
        seen[i]=True
        diff=r-r[i]
        dist=np.minimum(dist,np.einsum('ij,ij->i',diff,diff))
        i=int(np.argmax(dist))
        if dist[i]<1.e-7:break
    return [poses[i]for i in np.flatnonzero(seen)]


def source(a,clips,samples):
    frames=[]
    for clip in clips:
        poses=clip['poses'] if isinstance(clip,dict) else clip.poses
        frames.extend(extremes(poses,samples))
    q=np.array([t.r for t in frames])
    p=np.array([t.p for t in frames])
    if p.shape!=(len(frames),len(a.names),3) or q.shape!=p.shape+(3,) or not len(p):
        raise ValueError('Motion library must use the current rig')
    origin=p-np.einsum('tbij,bj->tbi',q,a.p)
    return np.ascontiguousarray(np.concatenate((q,origin[:,:,:,None]),axis=3),'d')


def fit(a,clips,passes=22,samples=15,strength=1.,mount=None,*,relaxation=1.):
    if not 0.<relaxation<=1.:raise ValueError('Invalid relaxation')
    start=time.monotonic()
    m=a.surface()
    _,first,inv=np.unique(m['v'].astype('d').round(4),axis=0,return_index=True,return_inverse=True)
    inv=inv.ravel()
    v=m['v'][first].astype('d')
    f=inv[m['f']]
    if mount is not None:
        # After expressions are baked, the broken bell is replaced by
        # a moving brass eye with a chest pin. Include that exact fan in
        # the fit now, before freezing the head's mass for hit detection.
        # Keep the virtual pin outside the original index set.
        ring=inv[mount['edges']]
        fan=np.c_[ring,np.full(len(ring),len(v))]
        f=np.vstack([f[~mount['remove'][m['f']].any(1)],fan])
        v=np.vstack([v,mount['seat']])
    edges=np.c_[f.ravel(),np.roll(f,1,axis=1).ravel()]
    edges=np.unique(np.sort(edges,axis=1),axis=0)
    edges=np.ascontiguousarray(edges[edges[:,0]!=edges[:,1]],'i4')
    n=len(v)
    prior=np.zeros((n,len(a.names)))
    np.add.at(prior,(np.arange(len(first))[:,None],m['joints'][first]),m['weights'][first])
    if mount is not None:prior[-1,a.index['chest']]=1.
    near=sparse.coo_matrix((np.ones(len(edges)),edges.T),shape=(n,n)).tocsr()
    around=(near+near.T)@prior
    # Nonzero joints retain their slots. A spare slot may follow a
    # neighbour across a join, never an unrelated part of the skeleton.
    candidate=np.argsort(-((prior>0)*1.e5+around+prior),axis=1,kind='stable')[:,:4]
    joints=np.where(np.take_along_axis(prior+around,candidate,axis=1)>0,candidate,candidate[:,:1])
    weights=np.take_along_axis(prior,candidate,axis=1)
    weights/=weights.sum(axis=1,keepdims=True)
    previous=weights.copy()
    joints=np.ascontiguousarray(joints,'i4')
    weights=np.ascontiguousarray(weights,'d')
    anchors=limits(a,m,first)
    base=np.linalg.norm(v[edges[:,0]]-v[edges[:,1]],axis=1)
    scale=np.clip(a.size.max()/167.,.86,1.27)
    budget=strength*np.minimum(4.47*scale,2.08*scale+.385*base)
    if mount is not None:
        anchors=np.r_[anchors,0.]
        budget[(edges==n-1).any(1)]=min(1.26,.22*mount['radius'])
    report=np.zeros(5)
    transforms=source(a,clips,samples)
    fn=motion_kernel.library().settle_edges
    fn.argtypes=[ctypes.c_int]*4+[ctypes.c_void_p]*8+[ctypes.c_int]
    fn.restype=ctypes.c_int
    args=[v,edges,transforms,joints,weights,anchors,budget,report]
    if not all(x.flags.c_contiguous for x in args):raise RuntimeError('Noncontiguous input')
    if any(not np.isfinite(x).all() for x in args) or min(n,len(edges),len(a.names))<1:
        raise ValueError('Invalid motion geometry')
    if v.shape!=(n,3) or edges.shape[1]!=2 or joints.shape!=(n,4) or weights.shape!=(n,4):
        raise ValueError('Expected triangular surface with four influences')
    if edges.min()<0 or edges.max()>=n or joints.min()<0 or joints.max()>=len(a.names):
        raise ValueError('Invalid joint or vertex')
    steps=fn(n,len(edges),len(transforms),len(a.names),*[x.ctypes.data for x in args],passes)
    # An unused slot in the optimiser can refer to the same link as the
    # primary support. Combine these columns before GLB and byte packing.
    # Its contribution to every trajectory is unchanged.
    for k in range(3):
        for l in range(k+1,4):
            same=joints[:,k]==joints[:,l]
            weights[same,k]+=weights[same,l]
            weights[same,l]=0.
    if not np.isfinite(weights).all() or weights.min()<0 or np.abs(weights.sum(1)-1.).max()>1.e-5:
        raise RuntimeError('Invalid simplex solution')
    # Preserve the measured bind on a newly reconstructed thin shell. Mix
    # here, before quantization and the displacement test, while the solver
    # still uses the same four influences as the original point.
    if relaxation<1.:
        weights=previous*(1.-relaxation)+weights*relaxation
    diff=np.abs(weights-previous).sum(1)
    active=np.flatnonzero(diff>1.e-5)
    if np.any(anchors[active]==0):raise RuntimeError('Changed a locked vertex')
    # Measure the maximum displacement before accepting a new skin. A
    # single tiny weight on a far joint can move farther than expected.
    change=np.zeros(n)
    for k in range(0,len(active),512):
        rows=active[k:k+512]
        X=np.c_[v[rows],np.ones(len(rows))]
        delta=weights[rows]-previous[rows]
        movement=np.zeros((len(transforms),len(rows),3))
        for l in range(4):
            loc=transforms[:,joints[rows,l]]
            movement+=np.einsum('tnab,nb->tna',loc,X)*delta[:,l][None,:,None]
        change[rows]=np.sqrt(np.einsum('tni,tni->tn',movement,movement).max(0))
    changed=diff[inv]>1.e-5
    order=np.argsort(-weights,axis=1)
    m['joints'][changed]=np.take_along_axis(joints,order,axis=1)[inv[changed]]
    m['weights'][changed]=np.take_along_axis(weights,order,axis=1)[inv[changed]]
    return dict(before=round(float(report[0]),3),remaining=round(float(report[2]),3),bad=int(report[1]),
                last=int(report[3]),steps=steps,points=len(active),peak=round(float(change.max()),2),
                moved=int((change>4.).sum()),sec=round(time.monotonic()-start,3))
