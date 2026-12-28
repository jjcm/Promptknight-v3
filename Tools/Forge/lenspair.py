"""Estimate independent framing from the silhouettes in synchronized orthographic cameras.

True height in a wide silhouette is independent of azimuth. If the front
subject both grows wider and fills significantly more of the frame than
the profile subject, the two views are no longer at the same scale.
This uses the original movie pixels, never joint residuals or the fitted
skeleton. The inverse projection stays available for review on the film.
"""
from pathlib import Path
import cv2
import json
import numpy as np

def blur(values,sigma):
    """One-dimensional, with repeated endpoints on the two Sabin interpreters."""
    radius=int(4.*sigma+.5)
    exp=np.exp(-.5*(np.arange(-radius,radius+1)/sigma)**2)
    pad=[(radius,radius)]+[(0,0)]*(values.ndim-1)
    data=np.pad(values,pad,mode='edge')
    windows=np.lib.stride_tricks.sliding_window_view(data,len(exp),axis=0)
    return np.sum(windows*(exp/exp.sum()),axis=-1)

def silhouette(rgb):
    h,w=rgb.shape[:2]
    img=cv2.resize(rgb,(w//2,h//2),interpolation=cv2.INTER_AREA)
    # Static neutral backdrop. Sample a strip inside each panel to avoid
    # counting the black seam or the join between the wall and the floor.
    band=img[:,np.r_[5:13,-13:-5]].astype(np.float32)
    bg=np.median(band,axis=(1,2)).astype(np.int16)
    hi=np.max(img,axis=2).astype(np.int16)
    lo=np.min(img,axis=2).astype(np.int16)
    front=(hi-lo>25)|((hi+lo)>(2*bg[:,None]+74))|((hi+lo)<(2*bg[:,None]-74))
    front[:,:3]=False
    front[:,-3:]=False
    front[:3]=False
    front[-3:]=False
    mask=cv2.morphologyEx(front.astype('uint8'),cv2.MORPH_OPEN,np.ones((3,3),'uint8'))
    n,labels,stats,_=cv2.connectedComponentsWithStats(mask,8)
    if n<=1:return np.zeros(5)
    j=1+np.argmax(stats[1:,-1])
    x,y,bw,bh,pixels=stats[j]
    if bh<18 or bw<8 or pixels<120:return np.zeros(5)
    active=(labels[y:y+max(4,int(.7*bh))]==j)
    breadth=np.quantile(active.sum(axis=1),.82)
    return np.array([y*2,bh*2,bw*2,breadth*2,pixels*4],float)

def observe(frame,divider):
    return np.stack((silhouette(frame[:,:divider]),silhouette(frame[:,divider:])))

def measure(movie,divider):
    reader=cv2.VideoCapture(str(movie))
    rows=[]
    while reader.isOpened():
        ok,frame=reader.read()
        if not ok:break
        rows.append(observe(frame,divider))
    reader.release()
    return np.array(rows)

def cleaned(rows):
    ok=(rows[:,:,1]>24).all(axis=1)
    if ok.sum()<.94*len(rows) or not ok[0]:return None
    grid=np.arange(len(rows))
    raw=rows.copy()
    for view in range(2):
        for i in range(5):
            target=raw[:,view,i]
            target[~ok]=np.interp(grid[~ok],grid[ok],target[ok])
    pads=np.pad(raw,((2,2),(0,0),(0,0)),mode='edge')
    return blur(np.median(np.lib.stride_tricks.sliding_window_view(pads,5,axis=0),axis=-1),1.5)

def inspect(key):
    base=Path('runs')/key
    cfg=json.loads((Path('assets')/key/'creature.json').read_text())
    divider=round(cfg['layout']['W_FRONT']*.8)
    for shot in sorted((base/'films').glob('*.mp4')):
        f=base/'clips'/shot.stem/'framing.npy'
        if not f.exists():np.save(f,measure(shot,divider))
        raw=cleaned(np.load(f))
        if raw is None:
            print(shot.stem,"missing")
            continue
        ratio=raw[:,0,1]/raw[:,1,1]
        width=raw[:,0,3]/raw[0,0,3]
        sw=raw[:,1,2]/raw[0,1,2]
        bottom=raw[:,0,0]+raw[:,0,1]-raw[:,1,0]-raw[:,1,1]
        print(f"{shot.stem:19s}",' '.join(f'{v:.2f}' for v in [ratio[0],*np.quantile(ratio,[.5,.9]),
              *np.quantile(width,[.5,.9]),*np.quantile(sw,[.5,.9]),np.median(abs(bottom))]),flush=True)


def curve(rows,ground):
    """Return front scale about (panel centre, floor) and vertical shift.

    Do not correct a change of attitude, a hop, or a normal body sway.
    Require both longer vertical extent relative to the side and extra
    breadth on the head. Simultaneous close-ups still need a new take.
    """
    result=np.zeros((len(rows),2),float)
    result[:,0]=1.
    raw=cleaned(rows)
    if raw is None or raw[0,0,3]<12.:return result
    f,s=raw[:,0],raw[:,1]
    ratio=np.minimum(2.88,np.maximum(1.,f[:,1]/np.maximum(s[:,1],10)))
    wider=f[:,3]/f[0,3]
    flag=(ratio>1.25)&(wider>1.27)
    if flag.mean()<.15:return result
    strong=np.clip((ratio-1.08)/.20,0.,1.)*np.clip((wider-1.1)/.19,0.,1.)
    strength=blur(strong,2.55)
    growth=1.+(ratio-1.)*strength
    drift=f[:,0]+f[:,1]-ground-(s[:,0]+s[:,1]-ground)*growth
    result[:,0]=blur(growth,1.44)
    result[:,1]=blur(strength*np.clip(drift,-74.,74.),2.1)
    result[0]=[1.,0.]
    return result

def sample(frames,wf,ground):
    index=np.unique(np.r_[np.arange(0,len(frames),4),len(frames)-1])
    rows=np.stack([observe(frames[i],wf) for i in index])
    return from_samples(rows,index,len(frames),ground)

def from_samples(rows,index,n,ground):
    raw=np.stack([np.interp(np.arange(n),index,vec) for vec in rows.reshape(len(rows),-1).T],axis=-1)
    return curve(raw.reshape(n,2,5),ground)

if __name__=="__main__":
    import sys
    cv2.setNumThreads(1)
    inspect(sys.argv[1])
