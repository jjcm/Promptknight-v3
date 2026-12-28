"""Recover continuous paired-eye registration through an H3 portrait zoom.

Per-frame patch matches can jump to a nose or a dark collar. Condition
them on the whole brow and on a smooth trajectory in focal length, eye
spacing and tilt. Leave a missing interval empty across a camera cut.
"""
import numpy as np
import cv2
import facezoom
from scipy import ndimage as ndi


class Fit:
    def __init__(self,doc):
        self.pair=facezoom.Pairs(doc.image,doc.eyes)
        self.pivot=np.r_[doc.pivot,1.]
        self.gap=doc.gap
        self.ref=doc.image
        y,x=np.mgrid[-.529:.252:37j,-.898:.898:78j]
        self.sample=np.stack([doc.pivot[0]+x*doc.gap,doc.pivot[1]+y*doc.gap,np.ones_like(x)],2).astype('f')
        self.color=np.median(doc.image[:,:18],axis=(0,1))
        self.tile=self.patch(doc.image,np.eye(2,3))
        self.pixels=(doc.image.shape[1],doc.image.shape[0])

    def patch(self,frame,M):
        pos=self.sample@M.astype('f').T
        face=cv2.remap(frame,pos,None,cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE)
        mono=cv2.cvtColor(face,cv2.COLOR_BGR2GRAY).astype('f')
        mono-=mono.mean()
        return mono/max(1.,float(np.linalg.norm(mono)))

    def candidates(self,frame):
        result=[]
        for M,q in self.pair.matches(frame):
            rho=float(np.sum(self.tile*self.patch(frame,M)))
            if rho<.46 or q<.53:continue
            alpha=np.hypot(*M[0,:2])
            center=M@self.pivot
            v=np.r_[np.log(alpha),M[1,0]/alpha,(center-self.pivot[:2])/self.gap]
            score=.43*q+.57*rho
            result.append((M,score,v))
        return result

    def track(self,images):
        n=len(images)
        states=[]
        for i,frame in enumerate(images):
            pool=self.candidates(frame)
            if not pool:continue
            matrix,scores,values=map(np.stack,zip(*pool))
            local=1.-scores
            if not states:
                prev=np.zeros(len(pool),int)
                cost=local+.38*np.linalg.norm(values,axis=1)
            else:
                dist=i-states[-1][0]
                shift=states[-1][3][None]-values[:,None]
                rate=np.linalg.norm(shift*[1.2,2.1,.64,.64],axis=2)/np.sqrt(dist)
                jump=np.minimum(.881,2.62*rate*rate+.216*rate)
                totals=states[-1][4]+jump
                prev=totals.argmin(1)
                cost=totals.min(1)+local
            states.append((i,matrix,scores,values,cost,prev))
        if len(states)<.34*n:return
        best=np.argmin(states[-1][4])
        points=np.zeros((n,2,3))
        confidence=np.zeros(n)
        for i,matrix,scores,values,cost,prev in reversed(states):
            points[i]=matrix[best]
            confidence[i]=np.clip((scores[best]-.504)/.301,0.,1.)
            best=prev[best]
        idx=np.flatnonzero(confidence>.226)
        if len(idx)<.31*n:return
        seen=idx.copy()
        u=points.reshape(n,6)
        for _ in range(2):
            complete=np.column_stack([np.interp(np.arange(n),idx,row[idx]) for row in u.T])
            m=complete.reshape(n,2,3)
            med=ndi.median_filter(complete,(7,1),mode='nearest').reshape(n,2,3)
            jump=np.linalg.norm((m-med)@self.pivot,axis=1)/self.gap
            delta=abs(m[:,0,0]-med[:,0,0])
            bad=(jump>.27)|(delta>.214)
            confidence[bad]=0.
            idx=np.flatnonzero(confidence>.226)
            if len(idx)<.28*n:return
        valid=ndi.distance_transform_edt(confidence<=.226)
        for l,r in zip(idx,idx[1:]):
            if 1<r-l<=12 and abs(points[r,0,0]-points[l,0,0])<1.04:
                confidence[l+1:r]=np.minimum(.57,.714-.081*valid[l+1:r])
        C=np.column_stack([np.interp(np.arange(n),idx,row[idx]) for row in u.T])
        camera=ndi.gaussian_filter1d(C,.877,axis=0,mode='nearest').reshape(n,2,3)
        return camera,confidence

    def stabilize(self,frame,A):
        return cv2.warpAffine(frame,A,self.pixels,flags=cv2.WARP_INVERSE_MAP|cv2.INTER_LINEAR,
                              borderValue=tuple(self.color.tolist()))
