"""Keep a trailing brush clear of boots and the floor using the recorded hip motion.

One optional export joint for the low, asymmetric tails identified by compact_fit.
No new camera take, reader features, or special client animation code.
"""
import copy
import numpy as np
from scipy.ndimage import gaussian_filter1d,maximum_filter1d
from scipy.spatial import ConvexHull,QhullError
from scipy.spatial.transform import Rotation
from compact_fit import ramp


def locate(a):
    if (a.kind=='biped' and 'rear_center' in (a.aux.get('torso') or {})
            and 'brush' not in a.index and len(a.names)<224):
        import rear_contact
        return rear_contact.brush(a)
    if (a.kind!='biped' or not a.aux.get('low_tail') or 'brush' in a.index
            or len(a.names)>=224):return
    root=a.index['pelvis']
    m=a.surface()
    v=np.asarray(m['v'],float)
    x,y,z=(v/a.h).T
    attached=(m['weights']*(m['joints']==root)).sum(1)
    active=ramp((-x-.131)/.181)*ramp((.439-z)/.162)*ramp((attached-.5)/.49)
    # Four skinning slots are available in-game. Fade the extra hinge out
    # before it could replace a meaningful fourth influence.
    active*=1.-ramp((m['weights'].min(1)-.003)/.006)
    distal=active>.975
    if (np.count_nonzero(distal)<96 or x[distal].min()>-.33 or
            np.quantile(z[distal],.02)>.091 or np.ptp(y[distal])<.18):return
    pivot=np.array([-.143,0.,min(.27,a.p[root,2]/a.h)])*a.h
    points=v[distal]-pivot
    try:
        # Only the hull can reach the floor, at any rotation.
        support=points[ConvexHull(points).vertices]
    except QhullError:return
    return pivot,active,support


def animate(a,track,pivot,support):
    from secondary import derivatives,response
    poses=track['poses']
    loop=bool(track.get('loop'))
    hz=(len(poses)-(not loop))/track['length']
    if not 1.<hz<420.:raise ValueError('Invalid brush sample rate')
    root=a.index['pelvis']
    r=np.stack([p.r[root] for p in poses])
    anchor=np.stack([p.p[root] for p in poses])+r@(pivot-a.p[root])
    mode='wrap' if loop else 'nearest'
    # Give the tail some inertia when the actor changes direction.
    tip=anchor+r@np.median(support,axis=0)
    speed,accel=derivatives(tip,hz,loop)
    force=np.einsum('ti,ti->t',accel+1.6*speed,r[:,:,1])/(.34*a.h)
    turn=response(force[:,None],hz,3.1,.71,loop)[:,0]
    yaw=.124*np.tanh(turn/.124)
    rest=r@Rotation.from_rotvec(yaw[:,None]*[0.,0.,1.]).as_matrix()
    def raise_by(pitch):
        return rest@Rotation.from_rotvec(pitch[:,None]*[0.,1.,0.]).as_matrix()
    def floor(q):
        return anchor[:,2]+np.min(q[:,2,:]@support.T,axis=1)
    # Smallest safe lift for each stance. Limit the correction even for a
    # prone or falling character, where a ground plane may not be meaningful.
    gap=.012*a.h
    low=np.zeros(len(poses))
    high=low+.47
    needed=(floor(rest)<gap)&(rest[:,2,2]>.65)&(floor(raise_by(high))>floor(rest))
    for _ in range(9):
        test=(low+high)*.5
        high_enough=floor(raise_by(test))>=gap
        high=np.where(high_enough,test,high)
        low=np.where(high_enough,low,test)
    lift=np.where(needed,high,0.)
    # Lead a landing and let the weight settle. Wrap only looped tracks.
    pad=max(1,round(hz*.053))
    lead=maximum_filter1d(lift,2*pad+1,mode=mode)
    pitch=gaussian_filter1d(lead,max(.64,hz*.041),mode=mode)
    pitch=np.maximum(lift,pitch)
    q=raise_by(pitch)
    if not np.isfinite(q).all():raise ValueError('Invalid brush motion')
    out=[]
    for source,c,rot in zip(poses,anchor,q):
        dest=copy.copy(source)
        dest.p=np.vstack([source.p,c])
        dest.r=np.concatenate([source.r,rot[None]])
        out.append(dest)
    stats=dict(peak_lift_rad=round(float(pitch.max()),4),peak_lag_rad=round(float(abs(yaw).max()),4),
               before_cm=round(float(floor(rest).min()),3),after_cm=round(float(floor(q).min()),3))
    return dict(track,poses=out),stats


def install(a,clips):
    shape=locate(a)
    if shape is None:return a,clips,None
    pivot,active,support=shape
    m=a.surface()
    root=a.index['pelvis']
    # Split only the pelvis weight. Never steal influence from a boot or sleeve.
    selected=np.flatnonzero(active>0.)
    old=m['weights'][selected].astype(float)
    bones=m['joints'][selected]
    shift=(bones==root)*old*active[selected,None]
    weights=np.column_stack((old-shift,shift.sum(1)))
    pending=np.column_stack((bones,np.full(len(selected),len(a.names))))
    top=np.argsort(-weights,axis=1,kind='stable')[:,:4]
    weights=np.take_along_axis(weights,top,axis=1)
    if weights.sum(1).min()<.99:return a,clips,None
    report={}
    prepared={}
    for name,track in clips.items():
        prepared[name],report[name]=animate(a,track,pivot,support)
    a.p=np.vstack([a.p,pivot])
    a.parent=np.r_[a.parent,root]
    a.rel=np.vstack([a.rel,pivot-a.p[root]])
    a.names=[*a.names,'brush']
    a.index={n:i for i,n in enumerate(a.names)}
    for track in prepared.values():
        for p in track['poses']:p.a,p.idx=a,a.index
    m['joints'][selected]=np.take_along_axis(pending,top,axis=1)
    m['weights'][selected]=weights/weights.sum(1,keepdims=True)
    return a,prepared,dict(names=['brush'],vertices=len(selected),track=report)
