"""Two-view tracking of the Tidebreaker rehearsal head.

Calibration and timings live next to the per-skin body fit. Images stay
on the motion workstation. Positions and tolerances below are in cm.
"""
from pathlib import Path
import json
import hashlib
from footage import digest,calibration
import argparse
import cv2
import numpy as np
from scipy.ndimage import gaussian_filter1d as smooth
from scipy.signal import find_peaks

cv2.setNumThreads(1)


def detect(im,r,front):
    # Colour signatures of enamel, brass and the deep-blue striking face.
    # Use integral images over nested boxes. The two sides of the tool
    # differ markedly. A blue limb by itself must score poorly.
    h,s,v=cv2.split(cv2.cvtColor(im,cv2.COLOR_BGR2HSV))
    def inside(lo,hi,chroma,value):
        return ((h>=lo)&(h<=hi)&(v>=value)&(s>=chroma)).astype('f')
    c=inside(71,93,79,76)
    blue=inside(94,110,132,53)
    gold=inside(10,34,82,106)
    def box(x,m):
        k=2*round(r*m)+1
        return cv2.boxFilter(x,-1,(k,k),borderType=cv2.BORDER_CONSTANT)
    fill=c+blue*(.99 if front else .74)
    outer=1.90 if front else 2.24
    ink=box(fill,1.)
    enamel=box(c,.94)
    rim=box(gold,outer)
    inner=box(blue,.64)
    signal=ink+.3*enamel+.37*inner+np.minimum(3.7*rim,.36)-box(fill,outer)*.81
    if not front:signal+=.2*enamel+.13*ink
    # Non-maximum suppression gives a short list that is stable through
    # an occlusion. The centroid refinement below removes box bias.
    k=2*round(.93*r)+1
    corners=(signal>=cv2.dilate(signal,np.ones((k,k),np.uint8)))&(signal>.16)
    pix=np.argwhere(corners)
    score=signal[corners]
    res=[]
    for j in np.argsort(-score)[:38]:
        y,x=map(int,pix[j])
        if any((x-a)**2+(y-b)**2<r*r for a,b,_ in res):continue
        limit=round(r*1.67)
        left,up=max(0,x-limit),max(0,y-limit)
        patch=fill[up:y+limit+1,left:x+limit+1]
        m=cv2.moments(patch)
        if m['m00']>0:
            x=.24*x+.76*(left+m['m10']/m['m00'])
            y=.24*y+.76*(up+m['m01']/m['m00'])
        # Markers on knees and feet are also cyan or blue. Only a real
        # profile has a brass boss encircled by navy and jade. The front
        # cap has a navy disc and a thin outer brass rim instead.
        dx,dy=x-left,y-up
        gy,gx=np.ogrid[:patch.shape[0],:patch.shape[1]]
        d2=((gx-dx)**2+(gy-dy)**2)/r**2
        def mass(mask,size):
            q=mask[up:yend,left:xend]
            return float(q[d2<size*size].mean())
        yend,xend=up+patch.shape[0],left+patch.shape[1]
        core=mass(blue,.53)
        middle=mass(blue,1.46)
        edge=mass(gold,1.89)
        jade=mass(c,1.24)
        if front:
            signature=1.04*min(1.,core*1.75)+min(.72,edge*6.)+min(.52,jade*2.8)-.82*max(0.,middle-.63)
        else:
            boss=mass(gold,.57)
            signature=(min(.96,boss*5.3)+min(.69,core*1.63)+min(.55,jade*1.35)
                +min(.33,edge*2.15)-min(.71,abs(middle-.17)*3.))
        res.append((x,y,max(.06,float(.77*score[j]+signature-1.24))))
        if len(res)==9:break
    return np.asarray(res,dtype=float).reshape(-1,3)


def follow(candidates,start,r,profile=None):
    # Dynamic program with a clipped robust motion cost. Ghost tracks
    # retain hypotheses for short periods of image loss, then decay.
    old=start[None]
    vel=np.zeros_like(old)
    value=np.zeros(1)
    ages=np.zeros(1)
    history=[]
    # Set the rejection floor from each case's distractors. A jade-scaled
    # serpent is more difficult than an orange octopus. Even a blurred cap
    # has excellent contrast on a clear background.
    runners=[np.partition(x[:,2],-2)[-2] if len(x)>1 else .06 for x in candidates]
    threshold=np.clip(np.percentile(runners,66)+.14,.41,1.35)
    if profile is not None:threshold=np.clip(threshold,.55,1.14)
    for t,now in enumerate(candidates):
        seen=len(now)
        if seen:
            pos=now[:,:2]
            dist=np.linalg.norm(pos[:,None]-old[None],axis=-1)/r
            # A fast strike can displace the head 3-5 radii in one frame.
            predicted=np.linalg.norm(pos[:,None]-(old+vel)[None],axis=-1)/r
            prior=value[None,:]-.18*np.log1p((dist/2.4)**2)-.34*np.log1p((predicted/1.8)**2)
            prior-=.19*np.minimum(21.,np.maximum(0.,dist-5.8))
            best=np.argmax(prior,axis=1)
            weight=np.maximum(-.37,(now[:,2]-threshold)*1.4)+.2*(now[:,2]>.62)
            if profile is not None:
                # A second, independent camera can lead by several frames.
                # Align the near face to the common height across that band.
                a,b=max(0,t-6),min(len(profile),t+7)
                match=np.abs(pos[:,1,None]-profile[None,a:b,1])/r
                off=np.abs(np.arange(a,b)-t)
                err=np.min(match+.39*off[None],axis=1)
                weight+=.55*np.exp(-.5*(err/1.1)**2)-np.minimum(1.74,.21*err)
            cost=prior[np.arange(seen),best]+weight
            if t<3:cost-=np.minimum(4.5,.6*np.linalg.norm(pos-start,axis=1)/r)*(1.-t/4.)
            age=np.zeros(seen)
        else:
            best=np.zeros(0,dtype=int)
            cost=age=np.zeros(0)
        choices=np.vstack((now,np.column_stack((old+vel*.76,np.zeros(len(old))))))
        best=np.r_[best,np.arange(len(old))]
        cost=np.r_[cost,value-.12-.045*np.minimum(ages,12)]
        age=np.r_[age,ages+1]
        keep=np.argsort(-cost)[:15]
        value=cost[keep]
        value-=value.max()
        ages=age[keep]
        vel=.22*vel[best[keep]]+.78*(choices[keep,:2]-old[best[keep]])
        old=choices[keep,:2]
        history.append((choices[keep],best[keep]))
    path=[]
    j=0
    for choices,best in history[::-1]:
        path.append(choices[j])
        j=best[j]
    pts=np.array(path[::-1])
    valid=pts[:,2]>.175
    if valid.sum()>1:
        for i in range(2):
            pts[:,i]=np.interp(np.arange(len(pts)),np.flatnonzero(valid),pts[valid,i])
    return pts


def track(movie,scale,head,layout,*,front_first=False):
    capture=cv2.VideoCapture(str(movie))
    if not capture.isOpened():raise OSError(movie)
    r=12.*scale/(100*layout['M_PER_PX'])
    sx=layout['W_FRONT']
    sensor=np.array([layout['W_SIDE']*.5,sx*.5,layout['GROUND_V']])
    ref=head/(100*layout['M_PER_PX'])*[1.,-1.,-1.]+sensor
    # Reduce for colour search only. The saved det and fit are full res.
    w=round(sx*.4)
    front=[]
    side=[]
    while True:
        ok,img=capture.read()
        if not ok:break
        img=cv2.resize(img,(512,288),interpolation=cv2.INTER_AREA)
        front.append(detect(img[:,:w],r*.4,True))
        side.append(detect(img[:,w:],r*.4,False))
    capture.release()
    if len(front)<40 or len(front)>300:raise ValueError('Incomplete Tidebreaker film')
    result=[]
    profile=follow(side,ref[[0,2]]*.4,r*.4)
    # Re-read the original frontal take without bias from the profile.
    # Keep the second camera independent for corroboration.
    frontal=follow(front,ref[[1,2]]*.4,r*.4,None if front_first else profile)
    for data in (frontal,profile):
        data[:,:2]=(data[:,:2]+.5)*2.5-.5
        result.append(data)
    return result


def calibrated(front,side,layout):
    if not len(front) or len(front)!=len(side):
        raise ValueError('Missing second hammer camera')
    for view,axis,sign in ((side,'W_SIDE',1.),(front,'W_FRONT',-1.)):
        view[:,:2]-=np.array([layout[axis]*.5,layout['GROUND_V']])
        view[:,:2]*=100*layout['M_PER_PX']*np.array([sign,-1.])
    return side,front


def front_first(movie,scale,head,layout):
    return calibrated(*track(movie,scale,head,layout,front_first=True),layout)


def extrema(trace,scale):
    valid=trace[:,2]>.29
    # Wide-window peaks are the lifts and contacts, not little bounces.
    z=smooth(trace[:,1],1.25)
    candidates=[]
    for sign in (1,-1):
        peak,prop=find_peaks(sign*z,distance=13,prominence=11.*scale)
        for j,x in enumerate(peak):
            candidates.append((int(x),round(float(z[x]),1),round(float(prop['prominences'][j]),1)))
    return int(valid.sum()),sorted(candidates)


def run(role,take='swing',replace=False,*,cache=True):
    folder=Path('runs')/role
    meta=json.loads((Path('assets')/role/'creature.json').read_bytes())
    layout=meta['layout']
    root=folder/'clips'/take
    saved=root/'mallet.npz'
    with np.load(folder/'ref'/(calibration(take)+'.npz')) as f:
        scale=float(f['scale'][0])
        head=f['prop'][0]+65*scale*f['q'][0,:,2]
    movie=folder/'films'/(take+'.mp4')
    basis=[digest(movie),digest(folder/'ref'/(calibration(take)+'.npz')),digest(Path(__file__)),layout]
    signature=hashlib.sha256(json.dumps(basis,sort_keys=True).encode()).hexdigest()
    if saved.exists() and not replace:
        with np.load(saved,allow_pickle=False) as f:
            if 'signature' in f and str(f['signature'])==signature:
                return f['side'],f['front'],head,scale
    front,side=track(movie,scale,head,layout)
    calibrated(front,side,layout)
    if not cache:return side,front,head,scale
    root.mkdir(parents=True,exist_ok=True)
    partial=saved.with_suffix('.part.npz')
    np.savez_compressed(partial,side=side,front=front,head=head,scale=scale,signature=signature)
    partial.replace(saved)
    return side,front,head,scale


if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--take',default='swing')
    ap.add_argument('--force',action='store_true')
    ap.add_argument('--both',action='store_true')
    args=ap.parse_args()
    for role in args.roles:
        side,front,head,scale=run(role,args.take,args.force)
        print(role[:9],round(scale,2),'profile',*extrema(side,scale),flush=True)
        if args.both:print('front',*extrema(front,scale))
