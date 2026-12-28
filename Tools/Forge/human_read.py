"""Measure a smile from the actor's own frontal portrait take.

Track the lip seam in units of the closed mouth. The jaw, lip corners, lids,
visible teeth and tongue need the same clock, even when closing the eyes
makes the pupil-based zoom camera lose lock through the middle of a laugh.
"""
import cv2
import numpy as np
from scipy import ndimage as ndi
from muscles import smooth
import mouth_read

class Stage:
    width=172.
    def __init__(self,data,feature,seam):
        self.data=data
        self.center=np.median(seam,0)
        self.size=np.ptp(seam[:,0])
        self.axis=np.mgrid[-.66:.62:221j,-.94:.94:325j][::-1].transpose(1,2,0)
        self.ref=self.crop(data.image)
        Y,X=np.mgrid[-.31:.31:68j,-.73:.73:165j]
        self.squares=[(np.stack((X,Y),axis=-1)*(b[2]-b[0])+mid).astype('f') for b,mid in zip(data.eyes,data.anchors)]
        self.eyelights=self.spark(data.image)
        self.nose=self.ref[35:80,122:203].copy()
        x,y=self.axis.transpose(2,0,1)
        baseline=cv2.cvtColor(self.ref,cv2.COLOR_BGR2GRAY)
        vicinity=(abs(x)<.391)&(abs(y)<.095)
        line=np.quantile(baseline[vicinity],.089)
        skin=np.median(baseline[(abs(x)>.529)&(abs(x)<.635)&(abs(y)<.135)])
        self.threshold=np.clip(.72*line+.28*skin,18.,56.)
        self.light=max(88.,np.quantile(self.ref[vicinity].min(1),.91)*1.16)
        # A permanent white band means the neutral sculpt already has
        # enamel. Locate that band before interpreting any moving frame.
        enamel=(self.ref.min(2)>109)&(np.ptp(self.ref,axis=2)<78)&vicinity
        self.bared=enamel.sum()>.011*self.width**2 and np.ptp(x[enamel])>.305
        if self.bared:
            self.light=max(92.,min(143.,np.quantile(self.ref[enamel].min(1),.57)*.776))
            jaw=(abs(x)>.501)&(abs(x)<.729)&(abs(y)<.218)
            self.shadow=np.clip(.54*np.median(self.ref[:,:,1][jaw]),31.,.463*self.light)
        self.neutral=self.find(self.ref)

    def crop(self,frame):
        site=self.axis*self.size+self.center
        if site.min()<1. or np.any(site>np.array(frame.shape[:2][::-1])-2.):
            raise ValueError('Cropped lip corners')
        return cv2.remap(frame,site.astype('f'),None,cv2.INTER_LINEAR)

    def spark(self,frame):
        # A shared closure loses both the specular point and the dark
        # pupil. An isolated glint disappearing during gaze is insufficient.
        eyes=np.stack([cv2.remap(frame,p,None,cv2.INTER_LINEAR) for p in self.squares])
        tone=eyes[:,12:56,19:146].astype('d')@[.17,.54,.29]
        a,b,c=np.quantile(tone,[.025,.95,.998],axis=(1,2))
        return (b*.32+c*.68-a)

    def find(self,frame):
        # Let the nose and the middle of the skull move a little with
        # the expression. Do not measure head translation as jaw opening.
        target=frame[:126,83:242]
        score=cv2.matchTemplate(target,self.nose,cv2.TM_CCOEFF_NORMED)
        _,reliability,_,(x0,y0)=cv2.minMaxLoc(score)
        offset=np.array([x0-39,y0-35])/self.width*smooth((reliability-.226)/.39)
        x,y=(self.axis-offset).transpose(2,0,1)
        lum=cv2.cvtColor(frame,cv2.COLOR_BGR2GRAY)
        pale=(frame.min(2)>self.light)&(np.ptp(frame,axis=2)<86)
        dark=(lum<self.threshold)
        limit=(np.abs(x)<.775)&(y<.392)&(y>-.238-.17*np.abs(x))
        if self.bared:
            # Rejoin teeth and visible oral cavity. A bright tongue may
            # meet the lower lip, dividing a single gesture into two
            # disconnected dark patches on the left and right.
            dark|=(frame[:,:,1]<self.shadow)&(frame[:,:,0]<self.light*.583)&(frame[:,:,2]<172)
            limit=(np.abs(x)<.81)&(y<.497-.425*x*x)&(y>-.18-.184*np.abs(x))
        mask=(pale|dark)&limit
        linked=cv2.morphologyEx(mask.astype('u1'),cv2.MORPH_CLOSE,np.ones((5,5),'u1'))
        total,indices,stats,_=cv2.connectedComponentsWithStats(linked)
        pick=None
        for k in range(1,total):
            i,j,w,h,count=stats[k]
            if w<.205*self.width or h>(.816 if self.bared else .68)*self.width:continue
            use=indices==k
            if np.min(np.abs(x[use]))>.105:continue
            if abs(np.median(y[use]))>(.323 if self.bared else .209):continue
            rank=w+count/368.-57.*abs(np.median(y[use]))
            if pick is None or pick[0]<rank:pick=(rank,k)
        if pick is None:return
        main=ndi.binary_fill_holes(indices==pick[1])
        # Reconstruct between corners when the lighter tongue separates
        # two edges of the cavity or the teeth form an isolated island.
        left,right=np.quantile(x[main],[.003,.997])
        extent=right-left
        if left>-.127 or right<.127:return
        focus=(x>.61*left)&(x<.61*right)&(abs(y)<.341)
        neutral=pale&focus
        if neutral.sum()>28:
            band=ndi.binary_dilation(main,iterations=14)&neutral
            main|=band
        h=main.shape[0]
        lo=np.where(main,y,np.inf).min(0)
        hi=np.where(main,y,-np.inf).max(0)
        mid=(lo<hi)&(abs(x[h//2])<.132)
        if mid.sum()<13:return
        above=float(np.median(lo[mid]))
        below=float(np.median(hi[mid]))
        # Use evidence of the opposing arc as well as the left and right
        # endpoints. Either one alone may pick up a shadow outside the lip.
        inner=main&(abs(x)<.314)
        rim=main&((x<left*.806)|(x>right*.806))
        color=frame[inner].astype('d')
        tongue=float(np.mean((color[:,2]-color[:,1]>44.)&(color[:,2]>88)))
        white=pale&inner
        teeth=white.sum()/self.width**2
        bend=float(.5*(above+below)-np.median(y[rim]))
        return np.array([above,below,extent,bend,teeth,tongue,reliability])

    def examine(self,images):
        if self.neutral is None or self.neutral[2]<.46:return
        rows=[];eyes=[]
        for frame in images:
            p=self.find(self.crop(frame))
            rows.append(p if p is not None else np.zeros(7))
            eyes.append(self.spark(frame)/np.maximum(15.,self.eyelights))
        raw=np.stack(rows)
        eyes=np.stack(eyes)
        good=(raw[:,2]>.351)&(raw[:,6]>.269)
        if good.sum()<58:return
        ref=self.neutral
        # Reject isolated split components. Interpolate across a short
        # failure only, tapering to rest across an unobserved passage.
        valid=np.flatnonzero(good)
        a=np.arange(len(good))
        mask=smooth((6.-ndi.distance_transform_edt(~good))/4.)*smooth(np.minimum(a,a[::-1])/6.)
        signals=np.stack([np.interp(a,valid,raw[good,i]) for i in range(7)],1)
        top,bot,span,bend,white,tongue,_=ndi.median_filter(signals,size=(3,1)).T
        air=np.clip(bot-top-(ref[1]-ref[0])*.71,0.,.5)
        open_white=smooth((white-.0018)/.024)
        air=np.maximum(air,.117*open_white)
        speaking=smooth((air-.066)/.093)
        tooth=np.maximum(speaking,open_white)
        opening=np.minimum(.487,(air+.062*open_white))*tooth
        if self.bared:
            extra=bot-top-(ref[1]-ref[0])
            open_white=smooth((extra-.034)/.108)
            speaking=open_white
            opening=np.clip(extra*1.034,0.,.41)*open_white
        wide=good&(opening>.16)&(white>.005)
        curve=np.minimum(.248,np.maximum(0.,bend-ref[3]))
        stretch=np.clip(.5*(span-ref[2]),0.,.227)
        lift=.65*curve+.35*stretch
        closure=smooth((.723-eyes.max(1))/.289)
        closure*=float(self.eyelights.min()>68)
        click=smooth((closure-.085)/.852)
        effort=np.column_stack([opening,tongue*speaking,lift,stretch,click,open_white])
        effort=ndi.gaussian_filter1d(effort*mask[:,None],1.14,axis=0,mode='nearest')
        if effort[:,0].max()<.08 and effort[:,2].max()<.067:return
        fixed=dict(kind='human',frames=int(good.sum()),wide=int(wide.sum()),
             width_px=round(float(self.size),3),peak_aperture=round(float(effort[:,0].max()),5),
             corner_lift=round(float(effort[:,2].max()),5),closure_frames=int((effort[:,4]>.65).sum()),
             teeth=dict(present=bool(self.bared),visible=int(((white>.005)&good).sum()),fill=round(float(white.max()),5)))
        return effort,fixed

def measure(data,frames):
    for feature in data.features:
        if feature['name']!='mandible':continue
        seam=mouth_read.line(data.image,feature['box'])
        if seam is None:break
        try:
            observed=Stage(data,feature,seam).examine(frames)
            if observed:return observed
        except ValueError as ex:print('No smile',str(ex),flush=True)
    return None,{}
