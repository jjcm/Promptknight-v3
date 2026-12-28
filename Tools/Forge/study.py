"""Inspect the real weighted surface from fixed cameras before recording a take."""
from pathlib import Path
import cv2,sys
import numpy as np
import pose,studio

def capture(a,p,angle=0,el=0,size=512,marked=False,zoom=1.0,gear=True):
    m=a.deform(p)
    h,w=size,size
    z=0.5*a.h+a.aux.get('hover_cm',0.) if a.kind!='ray' else 84.
    scale=a.size.max()*1.14/zoom/w
    cam=studio.camera(angle,el)
    c=np.array([0,0,z])
    if a.kind=='biped' and p.weapon is not None and abs(angle)<155:c[0]=31
    params=(w,h,cam,scale,h*.5,c)
    img,d=studio.project(m,*params)
    if p.weapon is not None and gear:
        try:
            import arsenal
            for obj in arsenal.equip(p):
                studio.project(obj,*params,buffer=(img,d))
        except ModuleNotFoundError:
            pass
    bg=np.array([45,55,77])[None,None,:]+np.arange(h)[:,None,None]*28/h
    img=np.where(img[:,:,3:]!=0,img[:,:,:3],bg).astype(np.uint8)
    def xy(v):return np.round((np.array(v)-c)@cam[:,:2]/scale+size*.5).astype(int)
    floor=xy([0,0,0])[1]
    if floor<h and el==0:
        img[floor:]=np.clip(img[floor:].astype(int)+21,0,255)
    if marked:
        for i,k in enumerate(a.parent):
            if k<0:continue
            cv2.line(img,xy(p.p[k]),xy(p.p[i]),(255,225,76),1,cv2.LINE_AA)
        if p.weapon is not None:
            for pt in [np.zeros(3),pose.SUPPORT[p.weaponId]]:
                cv2.circle(img,xy(p.weapon+p.weaponR@(pt*p.weaponS)),5,(246,23,80),-1,cv2.LINE_AA)
    return img

def study(folder):
    a=pose.Actor(folder)
    rows=[]
    for times,angles,settings in [([.12,.12,.12],[0,90,172],dict(idle=.1)),([.0,.25,.44],[48,90,130],dict(speed=2)),([.17,.17,.17],[18,78,195],dict(g=2)),([.33,.33,.33],[10,70,192],dict(g=0,crouch=1,aim=.77))]:
        cells=[]
        for t,angle in zip(times,angles):
            p=pose.sample(a,t,**settings)
            cells.append(capture(a,p,angle,size=388))
        rows.append(np.hstack(cells))
    cv2.imwrite(str(Path(folder)/'posture.jpg'),np.vstack(rows)[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,96])
    print(folder,flush=True)
if __name__=='__main__':
    for folder in sys.argv[1:]:study(folder)
