"""Attach measured skull controls, retaining the original skin around each eye."""
from pathlib import Path
import json,copy
import numpy as np
from scipy.spatial.transform import Rotation
import faceview,muscles

def limit_gradient(data,channels,requested,fixed=False):
    """Limit the displacement gradient at every edge, including chart seams.

    A vertex already using four joints cannot gain another. A shortest path
    from those locked vertices and every other boundary tapers the weight,
    instead of leaving cracks or a single immovable point inside the jaw.
    """
    from scipy.sparse import coo_matrix,csgraph
    m=data.m
    v=m['v'].astype('d')
    _,first,item=np.unique(np.round(v,5),axis=0,return_index=True,return_inverse=True)
    item=item.ravel()
    n=len(first)
    faces=item[m['f']]
    pairs=np.vstack([faces[:,[0,1]],faces[:,[1,2]],faces[:,[2,0]]])
    i,j=np.unique(np.sort(pairs,axis=1),axis=0).T
    gap=np.linalg.norm(v[first[i]]-v[first[j]],axis=1)
    axial=1.e-6
    allowed=np.maximum(0,4-(m['weights']>axial).sum(1))
    if not fixed:requested[np.sum(requested>0.,axis=1)>allowed]=0.
    result=[]
    for f,target in zip(channels,requested.T):
        reach=np.linalg.norm(np.cross(v[first]-f['center'],f['axis']),axis=1)*f['limit']
        budget=.244*gap/np.maximum(.142,np.maximum(reach[i],reach[j]))
        source=np.ones(n)
        np.minimum.at(source,item,target)
        graph=coo_matrix((np.r_[budget,budget,source],
                          (np.r_[i,j,np.full(n,n)],np.r_[j,i,np.arange(n)])),shape=(n+1,n+1)).tocsr()
        upper=csgraph.dijkstra(graph,directed=True,indices=n)
        result.append(upper[item])
    return np.stack(result,axis=1)

def seat_ears(data,ears):
    if not ears:return
    a=data.actor
    m=data.m
    joints=m['joints']
    values=m['weights']
    cols=[a.index[f['name']] for f in ears]
    orig=np.column_stack([np.sum(values*(joints==i),axis=1) for i in cols])
    # Remove spill under the goggle rims and taper each ear toward the
    # cranium. The same rig still supports the original acceleration lag.
    soft=orig.copy()
    for i,f in enumerate(ears):
        x,y=f['pivot_px']
        edge=1. if x>data.pivot[0] else -1.
        inward=edge*(data.x-x)/f['lever']
        low=(data.y-y)/f['lever']
        soft[:,i]*=muscles.smooth((inward+.69)/.61)*muscles.smooth((.54-low)/.61)
    limit=[dict(f,limit=.254) for f in ears]
    field=limit_gradient(data,limit,soft,fixed=True)
    active=orig.sum(1)>.000001
    if not active.any():return
    # Skin the quiet root and moving cartilage separately. A fixed basal
    # part follows the cranium without becoming a critical part of the
    # target. Reassigning those vertices to 'head' changed the vulnerable
    # area even when no bone moved.
    root=len(a.names)
    a.names=list(a.names)+['earBase']
    a.parent=np.r_[a.parent,data.head]
    a.index={k:i for i,k in enumerate(a.names)}
    a.p=np.vstack([a.p,np.mean(a.p[cols],0)])
    a.rel=a.p-a.p[a.parent]
    a.rel[0]=a.p[0]
    base=np.maximum(0.,orig[active].sum(1)-field[active].sum(1))
    keep=~np.isin(joints[active],cols+[data.head])
    rest=values[active]*keep
    # Reserve a slot for the skull when present. Merge any fourth
    # noncritical influence into the strongest noncritical control.
    head=data.skull[active]
    noncritical=np.column_stack([rest,field[active],base])
    options=np.column_stack([joints[active],np.broadcast_to(cols+[root],(active.sum(),len(ears)+1))])
    order=np.argsort(-noncritical,axis=1,kind='stable')[:,:4]
    packed=np.take_along_axis(noncritical,order,1)
    keys=np.take_along_axis(options,order,1)
    present=head>0.
    packed[present,-1]=head[present]
    keys[present,-1]=data.head
    packed[:,0]+=1.-packed.sum(1)
    assert np.min(packed)>-1.e-6
    order=np.argsort(-packed,axis=1,kind='stable')
    values[active]=np.take_along_axis(np.maximum(packed,0.),order,1)
    joints[active]=np.take_along_axis(keys,order,1)
    if abs(np.sum(values*(joints==data.head),axis=1)-data.skull).max()>1.e-5:
        raise ValueError('Ear binding changed critical regions')

def rig(data,features):
    a=data.actor
    m=a.surface()
    head=a.index['head']
    import influences
    influences.preserve(a)
    seat_ears(data,[f for f in features if f['field'] is None])
    n=len(a.names)
    channels=[f for f in features if f['field'] is not None]
    if not channels:return
    names=[f['name'] for f in channels]
    assert not set(names)&set(a.names) and len(names)+n<128
    a.names=list(a.names)+names
    a.parent=np.r_[a.parent,np.full(len(names),head)]
    a.index={k:i for i,k in enumerate(a.names)}
    a.p=np.vstack([a.p,[f['center'] for f in channels]])
    a.rel=a.p-a.p[a.parent]
    a.rel[0]=a.p[0]
    w0=m['weights'].copy()
    j=m['joints']
    # Every new influence comes only from the existing skull weight.
    # Sum of the resulting facial influences remains equal to that weight.
    region=np.column_stack([f['field'] for f in channels])
    region*=np.minimum(1.,.992/np.maximum(.01,region.sum(1,keepdims=True)))
    extra=limit_gradient(data,channels,region*data.skull[:,None])
    fraction=extra.sum(1,keepdims=True)/np.maximum(1.e-7,data.skull[:,None])
    j1=np.broadcast_to(np.arange(n,len(a.names),dtype='i'),extra.shape)
    joints=np.column_stack((j,j1))
    w=np.column_stack((w0*np.where(j==head,1.-fraction,1.),extra))
    order=np.argsort(-w,axis=1,kind='stable')[:,:4]
    packed=np.take_along_axis(w,order,axis=1)
    active=(region.sum(1)>.00012)&(packed.sum(1)>.99997)
    m['joints'][active]=np.take_along_axis(joints,order,axis=1)[active]
    m['weights'][active]=packed[active]/packed[active].sum(1,keepdims=True)
    skullset=[head]+[a.index[name] for name in names]
    after=(m['weights']*np.isin(m['joints'],skullset)).sum(1)
    if abs(after-data.skull).max()>.00008:raise ValueError('Skull influence changed')
    # The first ear fit on an upright animal separates the long cartilage
    # from the cranium. Keep jaw and brow quantization identical elsewhere.
    outside=[a.index[f['name']] for f in channels if f.get('external')]
    if outside:
        mask=np.isin(m['joints'],outside)
        select=(mask*m['weights']).sum(1)>.000001
        deltas=np.rint(m['weights']*255.).astype('i4')
        deltas[:,0]+=255-deltas.sum(1)
        m['bind_vital'][select]=(deltas*influences.face(a)).sum(1)[select]

def animate(data,features,poses,signals):
    a=data.actor
    n=len(a.names)
    assert len(poses)==len(signals) and len(features)==signals.shape[1]
    head=a.index['head']
    extra=n-len(poses[0].p)
    matrices=Rotation.from_rotvec((signals[:,:,None]*np.array([f['axis'] for f in features])).reshape(-1,3))
    rotations=matrices.as_matrix().reshape(len(signals),len(features),3,3)
    for frame,turns in zip(poses,rotations):
        frame.p=np.vstack([frame.p,np.zeros((extra,3))])
        frame.r=np.concatenate([frame.r,np.zeros((extra,3,3))])
        frame.a=a
        frame.idx=a.index
        R=frame.r[head]
        if 'earBase' in a.index:
            b=a.index['earBase']
            frame.r[b]=R
            frame.p[b]=frame.p[head]+R@a.rel[b]
        for i,f in enumerate(features):
            index=a.index[f['name']]
            if f['field'] is not None:
                frame.r[index]=R@turns[i]
                frame.p[index]=frame.p[head]+R@a.rel[index]
            else:
                frame.r[index]=R@turns[i]@R.T@frame.r[index]

def probe(data,features):
    import pose,studio,eyeview,cv2
    model=data.actor
    signals=np.array([[0.,0.],[-1.,1.],[1.,-1.],[0.,-1.]])
    pose0=[pose.Pose(model) for _ in signals]
    limits=np.array([f['limit'] for f in features])
    idx=[0 if f['name']=='mandible' else 1 for f in features]
    side=[-1 if f['name']=='earR' else 1 for f in features]
    rig(data,features)
    animate(data,features,pose0,signals[:,idx]*limits*np.array(side))
    m=model.surface()
    edges=np.sort(np.vstack([m['f'][:,(0,1)],m['f'][:,(1,2)],m['f'][:,(2,0)]]),1)
    active=(m['weights']*np.isin(m['joints'],[model.index[f['name']] for f in features])).sum(1)>.005
    i,j=edges[active[edges].any(1)].T
    base=np.linalg.norm(m['v'][i]-m['v'][j],axis=1)
    gallery=[]
    results=[]
    for p in pose0:
        skin=model.deform(p)
        length=np.linalg.norm(skin['v'][i]-skin['v'][j],axis=1)
        ratio=length/np.maximum(.01,base)
        results.append([*(np.quantile(ratio[base>.066],[0,.005,.995,1.])),np.max(abs(length-base))])
        model.m=skin
        img,boxes=eyeview.photo(model,data.home,1024,576,data.axes,data.step,data.mid)
        model.m=m
        gallery.append(img[:,205:-205,::-1])
    canvas=np.vstack([np.hstack(gallery[:2]),np.hstack(gallery[2:])])
    cv2.imwrite(str(data.home/'range.jpg'),canvas,[cv2.IMWRITE_JPEG_QUALITY,95])
    results=np.array(results)
    print(data.home.name,len(model.names),'stretch lower / upper',results.min(0)[:2].round(3),results.max(0)[2:].round(3),flush=True)

if __name__=='__main__':
    import argparse
    cli=argparse.ArgumentParser()
    cli.add_argument('keys',nargs='+')
    for key in cli.parse_args().keys:
        folder=Path('Expressions')/key
        view=muscles.Portrait(faceview.actor(key),folder)
        if view.features:probe(view,view.features)
        else:print(key,'no controls',flush=True)
