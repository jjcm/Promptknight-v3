"""Reconstruct large, non-rigid ear gestures when a frontal film is available.

The observation is the visible part of the folded ear. Test poses of the
actual 3D ear, including foreshortening and occlusion at the camera edges.
Store rotations, not a 2D outline. Small readings still use the calibrated
optical solve. Neither a zoom nor a missing tip alone implies a fold.
"""
import numpy as np
import cv2
from scipy import ndimage as ndi
from scipy.spatial.transform import Rotation
from scipy.spatial.distance import cdist
from scipy.interpolate import PchipInterpolator

# Cartilage is stiffer at its root and the last few cm.
STATIONS=np.array([0.,.147,.267,.384,.5,.618,.729,.836])
CURVE=np.array([0.,.111,.264,.434,.598,.752,.886,1.])
DELTA=np.diff(CURVE,prepend=0.)


def unit(v):
    return v/np.maximum(1.e-9,np.linalg.norm(v,axis=-1,keepdims=True))


def shape(f):
    points=np.array([*f['joints'],f['tip']])
    arc=np.linalg.norm(np.diff(points,axis=0),axis=1).cumsum()
    return PchipInterpolator(np.r_[0.,arc/arc[-1]],points)(STATIONS)


def station(v,f):
    # Slice perpendicular to the shaft. A vertical coordinate would split
    # the near and far sides of one ring between different joints.
    t=np.vstack([*f['joints'],f['tip']])
    slope=t[-1]-t[0]
    dist=(v-t[0])@slope
    return np.interp(dist,(shape(f)-t[0])@slope,np.arange(len(STATIONS)))


def bend_vectors(f,axes,side,beta,plane):
    forward=np.asarray(axes)[:,2]
    outward=np.asarray(axes)[:,0]*side
    direction=forward*np.cos(plane)[...,None]+outward*np.sin(plane)[...,None]
    tangent=np.asarray(f['tip'])-np.array(f['center'])
    return unit(np.cross(tangent,direction))*np.asarray(beta)[...,None]


def driver(f,mesh,params,axes,side):
    # Return per-proposal projected skin points for the same transforms
    # used by the final skeletal rig.
    v=mesh['v']
    part=station(v,f)
    n=len(CURVE)
    nodes=shape(f)
    axis=f['axis']
    splay,tilt,plane=params.T
    base=Rotation.from_rotvec(splay[:,None]*side*axis).as_matrix()
    bend=bend_vectors(f,axes,side,tilt,plane)
    add=Rotation.from_rotvec((bend[:,None]*CURVE[None,:,None]).reshape(-1,3))
    rot=base[:,None]@add.as_matrix().reshape(len(params),n,3,3)
    offsets=np.cumsum((rot[:,:-1]@np.diff(nodes,axis=0)[None,:,:,None])[:,:,:,0],axis=1)
    p=np.zeros((len(params),n,3))
    p[:,1:]=offsets
    M=rot.transpose(0,1,3,2)@axes[:,:2]
    shift=p@axes[:,:2]-(nodes[None,:,None,:]@M)[:,:,0]
    points=np.zeros((len(params),len(v),2),np.float32)
    table=weights(part)
    for i in range(n):
        weight=table[:,i]
        use=weight>0.
        points[:,use]+=(v[use]@M[:,i]+shift[:,i,None])*weight[use,None]
    return points*np.array([side,1.],np.float32),part


class Chart:
    # Uniform bins in the rest ear's projected height.
    H,W=83,76
    SCALE=56.
    X,Y=12.,62.
    def __init__(self,data,f,fit):
        self.f=f
        self.gap=data.gap
        self.mid=np.array(f['pivot_px'])
        self.length=f['lever']
        self.side=np.sign(self.mid[0]-data.pivot[0])
        self.axes=data.axes
        self.color=fit.color.astype(np.float32)
        y,x=np.mgrid[:self.H,:self.W]
        dx=(x-self.X)/self.SCALE
        dy=(y-self.Y)/self.SCALE
        q=self.mid+np.stack([dx*self.side,dy],-1)*self.length
        self.coords=np.dstack([q,np.ones_like(y)]).astype(np.float32)
        half=(q[:,:,0]-data.pivot[0])*self.side
        # Ignore the crown and cheeks even if they rise when the mouth moves.
        self.keep=(half>.077*self.gap)&((dy<-.041)|(half>1.179*self.gap))&(dy<.314)
        self.turn=(half>1.18*self.gap)&(dy>-.015)&(dy<.282)
        ids=np.flatnonzero(f['field']>.148)
        if len(ids)>2600:ids=ids[::(len(ids)+2599)//2600]
        self.vertices=data.m['v'][ids].astype(float)
        self.step=data.step
        self.reference=self.observe(data.image,np.eye(2,3))

    def observe(self,frame,transform):
        h,w=frame.shape[:2]
        uv=self.coords@transform.astype(np.float32).T
        visible=self.keep&(uv[:,:,0]>2)&(uv[:,:,0]<w-3)&(uv[:,:,1]>2)&(uv[:,:,1]<h-3)
        pixel=cv2.remap(frame,uv,None,cv2.INTER_LINEAR).astype('f')
        distance=np.linalg.norm(pixel-self.color,axis=2)
        fg=(distance>30.).astype(np.uint8)
        fg=cv2.morphologyEx(fg,cv2.MORPH_CLOSE,np.ones((3,3),np.uint8))
        return visible,fg*visible

    def samples(self):
        # Splay, curl and plane of bend. No plane ambiguity at zero curl.
        table=[]
        for s in [-.161,-.081,0.,.079,.164,.221]:
            table.append((s,0.,.62))
            for beta in np.deg2rad(np.arange(8.,189.,7.5)):
                for phi in np.deg2rad([8.,22.,36.,50.,64.,78.,92.]):
                    table.append((s,beta,phi))
        params=np.array(table)
        transformed,part=driver(self.f,{'v':self.vertices},params,self.axes,self.side)
        px=transformed*(self.SCALE/(self.step*self.length))+[self.X,self.Y]
        ix=np.rint(px*16).astype('i4')
        bank=np.zeros((len(params),self.H,self.W),np.uint8)
        slices=[]
        for i in np.arange(0.,len(STATIONS)-1,.54):
            ids=(part>=i-.09)&(part<=i+.67)
            if ids.sum()>4:slices.append(np.ascontiguousarray(ix[:,ids]))
        for ring in slices:
            for im,v in zip(bank,ring):
                cv2.fillConvexPoly(im,cv2.convexHull(v),1,shift=4)
        return params,bank

    def observe_all(self,images,camera):
        vis,primary=map(np.stack,zip(*(self.observe(frame,P) for frame,P in zip(images,camera))))
        extra=np.sum(primary*self.turn,(1,2))
        diff=np.sum(abs(primary.astype('i2')-self.reference[1].astype('i2'))*vis,(1,2))
        return vis,primary,extra,diff

    def measure(self,images,camera,confidence):
        seen,primary,extra,diff=self.observe_all(images,camera)
        # Without a clear side lobe we cannot reliably distinguish folding
        # from a drooping head or another partially hidden ear.
        lively=(extra>37)&(diff>89)&(confidence>.264)
        if lively.sum()<5:return
        params,masks=self.samples()
        def flatten(a):return np.ascontiguousarray(a.reshape(len(a),-1),dtype='f')
        k=flatten(masks)
        overlap=flatten(primary)@k.T
        area=flatten(seen)@k.T
        truth=primary.sum((1,2)).astype('f')
        fit=2*overlap/(area+truth[:,None]+.003)
        weights=np.clip((truth-35)/123,0.,1.)*confidence
        n=len(fit)
        norms=params*np.array([.28,.021,.023])
        reg=np.sum(norms**2,1)
        local=(1.-fit)*weights[:,None]+reg
        best=np.argpartition(local,85,axis=1)[:,:85]
        coords=np.column_stack([params[:,0]*.714,params[:,1]*.142,
                                    np.minimum(params[:,1],1.)*(params[:,2]-.64)*.226])
        steps=[]
        for i,ids in enumerate(best):
            if i:
                edge=cdist(coords[ids],coords[best[i-1]])
                total=cost+np.minimum(.243,3.13*edge*edge+.063*edge)
                prev=total.argmin(1)
                cost=total.min(1)+local[i,ids]
            else:
                prev=np.zeros(len(ids),int)
                cost=local[i,ids]+.227*np.sum(coords[ids]**2,1)
            steps.append(prev)
        path=np.zeros(n,int)
        j=np.argmin(cost)
        for i in reversed(range(n)):
            path[i]=best[i,j]
            j=steps[i][j]
        a=params[path]
        score=fit[np.arange(n),path]
        ref=fit[:,params[:,1]<.001].max(1)
        accept=lively&(score>.57)&(score-ref>.08)&(a[:,1]>.659)
        if accept.sum()<5:return
        return dict(measure=a,score=score,straight=ref,confidence=weights,lobe=extra,usable=accept,
                    template=masks[path],view=seen,observed=primary)

def weights(t):
    place=np.abs(t[:,None]-np.arange(len(STATIONS)))
    soft=np.where(place>=1.,np.power(np.maximum(2.-place,0.),3)/6.,
                      (4.-6.*place**2+3.*place**3)/6.)
    # Continue the spline with reflected control points outside each
    # end. At station zero all of the attachment remains on the skull.
    lo=np.maximum(0.,1.-t)**3/6.
    hi=np.maximum(0.,1.-(len(STATIONS)-1-t))**3/6.
    soft[:,0]+=2.*lo
    soft[:,1]-=lo
    soft[:,-1]+=2.*hi
    soft[:,-2]-=hi
    soft=np.maximum(soft,0.)
    soft/=soft.sum(1,keepdims=True)
    return soft


def measure(data,frames,fit,camera,confidence):
    from muscles import smooth
    result={}
    tracks=np.zeros((len(frames),len(data.features),4))
    for i,f in enumerate(data.features):
        if not f.get('external'):continue
        chart=Chart(data,f,fit)
        estimate=chart.measure(frames,camera,confidence)
        if estimate is None:continue
        visible=estimate['usable']
        score=estimate['score']
        splay,bend,plane=estimate['measure'].T
        # Grow out to the start/end of an identified flip. Do not fill
        # across a jump in the camera track or infer a curl from a blink.
        near=ndi.distance_transform_edt(~visible)
        trust=smooth((12.-near)/4.)*smooth((score-.458)/.171)*smooth(confidence/.476)
        keep=trust*smooth((bend-.065)/.369)
        axis=bend_vectors(f,data.axes,chart.side,np.minimum(bend,np.deg2rad(181.)),plane)
        tracks[:,i,0]=chart.side*splay*keep
        tracks[:,i,1:]=axis*keep[:,None]
        result[f['name']]=dict(frames=int(visible.sum()),first=int(np.flatnonzero(visible)[0]),
            last=int(np.flatnonzero(visible)[-1]),overlap=round(float(score[visible].mean()),5),
            straight=round(float(estimate['straight'][visible].mean()),5),
            bend_deg=round(float(np.degrees(bend[visible].max())),3))
    if not result:return None,{}
    # Reported angles are measurements. Dampen the two-frame timing noise
    # and leave room for secondary motion before sending them to the rig.
    u=np.arange(len(tracks))
    envelope=smooth(np.minimum(u,u[::-1])/5.5)
    tracks=ndi.gaussian_filter1d(tracks,1.443,axis=0,mode='nearest')
    tracks*=envelope[:,None,None]
    return tracks,result
