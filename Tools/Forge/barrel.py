"""Track the actual prop painted into each weapon film.
A mask rasterized at the reference pose excludes fingers, sleeves and the harness.
Use short-baseline forward/backward optical flow plus a direct reference fit to
limit drift. This recovers aiming and recoil, never changes the weapon scale.
"""
import argparse,json
from pathlib import Path
import cv2
import numpy as np
import camera,pose
from lenses import Capture,interpolate,smooth
cv2.setNumThreads(1)
def corners(ref,mask):
    pts=cv2.goodFeaturesToTrack(ref,maxCorners=132,qualityLevel=.003,minDistance=4,mask=mask,blockSize=4)
    if pts is None or len(pts)<6:
        y,x=np.where(mask>0)
        pts=np.column_stack([x,y])[::5,None].astype('f')
    return pts

def flow(a,b,points,prediction):
    lk=dict(winSize=(19,19),maxLevel=3,criteria=(cv2.TERM_CRITERIA_EPS|cv2.TERM_CRITERIA_COUNT,20,.015))
    new,status,e=cv2.calcOpticalFlowPyrLK(a,b,points,prediction.copy(),flags=cv2.OPTFLOW_USE_INITIAL_FLOW,**lk)
    back,ok,err=cv2.calcOpticalFlowPyrLK(b,a,new,points.copy(),flags=cv2.OPTFLOW_USE_INITIAL_FLOW,**lk)
    keep=(np.linalg.norm(points-back,axis=-1)<1.8)&(status==1)&(ok==1)&(e<34.)
    return new,keep.ravel()

def move(points,A):return cv2.transform(points,A)

def lock(frames,points,origin):
    table=[]
    base=frames[0]
    A=np.eye(2,3,dtype=np.float32)
    u=points.copy()
    prev=base
    for t,f in enumerate(frames):
        if len(points)<4:
            table.append([*origin,0.,0.,1.])
            continue
        xy=move(points,A)
        v,keep=flow(prev,f,u,xy)
        current=xy.copy()
        current[keep]=v[keep]
        fresh,good=flow(base,f,points,current)
        current[good]=fresh[good]
        keep|=good
        val=0.
        if keep.sum()>=4:
            B,used=cv2.estimateAffinePartial2D(points[keep],current[keep],method=cv2.RANSAC,
                         ransacReprojThreshold=3.,maxIters=110,confidence=.998,refineIters=8)
            if B is not None:
                scale=np.linalg.norm(B[:,0])
                confidence=used.sum()/len(keep)
                err=np.linalg.norm((B-A)@np.r_[origin,1.])
                if .67<scale<1.45 and confidence>.115 and err<86.:
                    A=B.astype(np.float32)
                    val=confidence
                else:keep[:]=False
        predicted=move(points,A)
        keep&=(np.linalg.norm(predicted-current,axis=-1)[:,0]<4.)
        u=predicted
        u[keep]=current[keep]
        prev=f
        table.append([*(A@np.r_[origin,1.]),np.arctan2(A[1,0],A[0,0]),val,np.linalg.norm(A[:,0])])
    return np.stack(table)

def masks_for(c):
    # Use the same pixels even if final skin weights were adjusted after
    # shooting. A single covered corner can shift the chosen recoil frame.
    if hasattr(c,'prop_masks'):return c.prop_masks
    actor,p=c.actor,c.ref
    source=actor.folder/'anchors.npz'
    if source.is_file():
        import copy
        m=dict(actor.surface())
        with np.load(source,allow_pickle=False) as snapshot:
            if (not np.array_equal(snapshot['layout'],actor.p) or
                    snapshot['weights'].shape!=m['weights'].shape or
                    snapshot['joints'].shape!=m['joints'].shape):
                raise ValueError('Camera anchors do not match this rig')
            m.update(weights=snapshot['weights'],joints=snapshot['joints'])
        actor=copy.copy(actor)
        actor.m=m
        p=copy.copy(p)
        p.a=actor
    return camera.silhouette(actor,p,c.cfg)


def recover(c):
    assert c.gun>=0
    L=c.layout
    p=c.ref
    masks=masks_for(c)
    movie=cv2.VideoCapture(str(c.movie))
    frames=[]
    while True:
        valid,frame=movie.read()
        if not valid:break
        gray=cv2.cvtColor(frame,cv2.COLOR_BGR2GRAY)
        frames.append(cv2.warpAffine(gray,c.det['calib'],(1280,720)))
    movie.release()
    frames=np.stack(frames)
    wf=L['W_FRONT']
    output=[]
    for angle,arr,mask in [(0,frames[:,:,:wf],masks[0]),(90,frames[:,:,wf:],masks[1])]:
        pivot=p.weapon@camera.studio.camera(angle)[:,:2]/c.mpp+np.array([mask.shape[1]/2.,L['GROUND_V']])
        pts=corners(arr[0],mask)
        track=lock(arr,pts,pivot)
        output.append(track)
    front=interpolate(output[0],c.timeline)
    side=output[1]
    center=(np.stack([side[:,0],front[:,0],side[:,1]],axis=-1)-c.sensor)*[1.,-1.,-1.]*c.mpp
    pitch=side[:,2]+np.arctan2(-p.weaponR[2,0],p.weaponR[0,0])
    pitch=np.unwrap(pitch)
    # These are observations, not authoritative attach points. Wary of scale
    # changes from diffusion, drift after foreshortening, and weak feature sets.
    confidence=np.stack([side[:,3],front[:,3]],axis=-1)
    scale=np.stack([side[:,4],front[:,4]],axis=-1)
    confidence*=np.exp(-((scale-1.)/.21)**2)
    np.savez_compressed(c.src/'prop.npz',center=center,pitch=pitch,confidence=confidence,scale=scale,
                        front=front,side=side,film=c.det['film'])
    print(c.role,c.name,'tracked',np.round(confidence.mean(0),2),'deg',np.round(np.degrees(np.percentile(pitch,[3,50,97])),1),
          'excursion',np.round(np.ptp(center,axis=0),1),flush=True)
    return center,pitch,confidence

def track(c,force=False):
    cached=c.src/'prop.npz'
    if not force and cached.exists() and cached.stat().st_mtime>(c.src/'det.npz').stat().st_mtime:
        d=dict(np.load(cached))
        return d['center'],d['pitch'],d['confidence']
    return recover(c)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--actions',nargs='+',default=list(pose.WEAPONS))
    ap.add_argument('--force',action='store_true')
    ap.add_argument('--pilot',action='store_true')
    args=ap.parse_args()
    for key in args.roles:
        for name in args.actions:
            if (Path('runs')/key/('pilot' if args.pilot else 'clips')/name/'det.npz').exists():
                track(Capture(key,name,args.pilot),args.force)
