"""Recover the two-eye camera if an H3 portrait changes focal length.

Use matching iris pairs to register the frame after a zoom. Require the
new scale in BOTH eye sizes and their separation. A cut to a single eye
cannot satisfy that constraint and does not drive the performance.
"""
import cv2,numpy as np
from scipy.ndimage import median_filter,gaussian_filter1d

class Rings:
    """Register eye *sockets* when an iris moves during the zoom.

    Fit one opponent colour axis to both eyes. A strongly coloured face
    can separate sclera and pupils from skin even while the pupil moves
    most of the way across the opening. Require the same silhouette and
    spacing in the still and the take. Reject a full-frame single eye.
    """
    def __init__(self,ref,boxes):
        self.valid=False
        self.factor=.417
        self.size=np.mean(boxes[:,2:]-boxes[:,:2],0)
        self.centers=(boxes[:,2:]+boxes[:,:2])*.5
        self.normal=self.centers[1]-self.centers[0]
        self.middle=self.centers.mean(0)
        v,u=np.mgrid[-.955:.955:73j,-.955:.955:73j]
        inner,outer=[],[]
        for c,wh in zip(self.centers,boxes[:,2:]-boxes[:,:2]):
            xx,yy=c
            x,y=wh
            patch=cv2.remap(ref,np.float32(xx+x*u),np.float32(yy+y*v),cv2.INTER_LINEAR)
            radius=np.hypot(u,v)
            inner.append(patch[radius<.367].astype(float))
            outer.append(patch[(radius>.563)&(radius<.73)].astype(float))
        choices=[]
        for vector in ([1.,-.5,-.5],[-.5,1.,-.5],[-.5,-.5,1.],[1.,-1.,0.],[1.,0.,-1.],[0.,1.,-1.]):
            for sign in [-1.,1.]:
                axis=np.array(vector)*sign
                high=min(np.quantile(colors@axis,.068) for colors in inner)
                low=max(np.quantile(colors@axis,.966) for colors in outer)
                choices.append((high-low,axis,low+.657*(high-low)))
        score,self.axis,self.mid=max(choices,key=lambda c:c[0])
        if score<56.:return
        self.axis=self.axis.astype('f')
        self.valid=True
        verify,conf=self.find(ref)
        if verify is None or conf<.49 or abs(verify[0,0]-1.)>.146:
            self.valid=False
            return
        # Undo any constant offset between a fitted ellipse and the boxes
        # provided by the initial portrait camera.
        self.inv=cv2.invertAffineTransform(verify)
    def find(self,frame):
        if not self.valid:return None,0.
        scale=self.factor
        view=cv2.resize(frame,None,fx=scale,fy=scale,interpolation=cv2.INTER_AREA)
        field=cv2.transform(view.astype('f'),self.axis[None,:])
        active=(field>self.mid).astype('u1')
        active=cv2.morphologyEx(active,cv2.MORPH_CLOSE,np.ones((3,3),'u1'))
        contours=cv2.findContours(active,cv2.RETR_EXTERNAL,cv2.CHAIN_APPROX_SIMPLE)[0]
        eyes=[]
        for c in contours:
            x,y,w,h=cv2.boundingRect(c)
            if min(h,w)<11 or min(x,y)<1 or x+w>=view.shape[1]-1 or y+h>=view.shape[0]-1:continue
            if not .63<=w/h<=1.63 or cv2.contourArea(c)<w*h*.52:continue
            target=np.array([x+w*.5,y+h*.5])/scale
            ext=np.array([w,h])/scale/self.size
            eyes.append((target,ext))
        best=.397;out=None
        for left,a in eyes:
            for right,b in eyes:
                delta=right-left
                if delta[0]<=0 or abs(delta[1])>.198*delta[0]:continue
                c=self.normal@delta/(self.normal@self.normal)
                if c<.52 or c>3.91:continue
                s=(self.normal[0]*delta[1]-self.normal[1]*delta[0])/(self.normal@self.normal)
                endpoints=np.log(np.stack([a,b])/np.hypot(c,s))
                disparity=abs(endpoints[0]-endpoints[1])
                if abs(endpoints).max()>.498 or disparity.max()>.465:continue
                score=.988-.42*np.mean(disparity)-.61*abs(endpoints).max()-.4*abs(s/c)
                if score<=best:continue
                rot=np.array([[c,-s],[s,c]])
                out=np.column_stack((rot,(right+left)*.5-rot@self.middle))
                if hasattr(self,'inv'):out=out@np.vstack([self.inv,[0.,0.,1.]])
                best=score
        return out,float(best)

class Pairs:
    def __init__(self,image,rects):
        self.centers=(rects[:,2:]+rects[:,:2])*.5
        self.before=self.centers[1]-self.centers[0]
        self.middle=self.centers.mean(0)
        self.origin=np.array(image.shape[:2][::-1])*.5
        self.step=.211
        self.templates=[]
        for box,at in zip(rects,self.centers):
            w,h=np.maximum(15,np.rint((box[2:]-box[:2])*1.206).astype(int))
            crop=cv2.getRectSubPix(image,(int(w),int(h)),tuple(at))
            self.templates.append(cv2.cvtColor(crop,cv2.COLOR_BGR2GRAY))
        self.prepared=[]
        for scale in np.geomspace(.675,2.45,19):
            k=scale*self.step
            views=[cv2.resize(t,None,fx=k,fy=k,interpolation=cv2.INTER_AREA) for t in self.templates]
            if min(min(t.shape[:2]) for t in views)>=5:self.prepared.append((scale,views))
    def matches(self,image):
        view=cv2.resize(cv2.cvtColor(image,cv2.COLOR_BGR2GRAY),None,fx=self.step,fy=self.step,interpolation=cv2.INTER_AREA)
        height,width=view.shape
        half=int(.54*width)
        for factor,pair in self.prepared:
            if any(t.shape[1]>half or t.shape[0]>height for t in pair):continue
            scores=[]
            pos=[]
            for pattern,start in zip(pair,[0,width-half]):
                values=cv2.matchTemplate(view[:,start:start+half],pattern,cv2.TM_CCOEFF_NORMED)
                _,score,_,spot=cv2.minMaxLoc(values)
                center=np.array(spot)+np.array(pattern.shape[::-1])*.5+[start,0]
                pos.append(center/self.step)
                scores.append(score)
            if min(scores)<.534:continue
            now=pos[1]-pos[0]
            denom=self.before@self.before
            c=(self.before@now)/denom
            s=(self.before[0]*now[1]-self.before[1]*now[0])/denom
            k=np.hypot(c,s)
            if k<.51:continue
            ratio=abs(np.log(k/factor))
            if abs(s)>.187*k or ratio>.236:continue
            match=.622*min(scores)+.378*np.mean(scores)-.32*ratio
            rot=np.array([[c,-s],[s,c]])
            yield np.column_stack((rot,np.mean(pos,0)-rot@self.middle)),float(match)

    def find(self,image):
        result=None
        best=.628
        for A,match in self.matches(image):
            if match>best:
                best=match
                result=A
        return result,float(np.clip((best-.53)/.39,0.,1.))

def correct(ref,boxes,rows):
    n=len(rows)
    if not n:return
    quality=np.array([q for _,_,q in rows])
    if np.mean(quality<.14)<.028:
        yield from rows
        return
    pair=Pairs(ref,boxes)
    rings=Rings(ref,boxes)
    camera=np.stack([m for _,m,_ in rows]).astype(float)
    for i in np.flatnonzero(quality<.166):
        mat,q=rings.find(rows[i][0])
        if mat is None:mat,q=pair.find(rows[i][0])
        if mat is None:continue
        camera[i]=mat
        quality[i]=.55*q
    # Allow the lens to change while both eyes are covered only between
    # two measured endpoints. Do not bridge a single-eye insert.
    seen=np.flatnonzero(quality>=.158)
    if len(seen)>=4:
        frames=np.arange(n)
        filled=np.column_stack([np.interp(frames,seen,col[seen]) for col in camera.reshape(n,6).T]).reshape(n,2,3)
        for left,right in zip(seen,seen[1:]):
            if right-left<=1 or right-left>22:continue
            missing=slice(left+1,right)
            camera[missing]=filled[missing]
            quality[missing]=.126
    for (frame,_,_),A,q in zip(rows,camera,quality):
        yield frame,A.astype('f'),q
