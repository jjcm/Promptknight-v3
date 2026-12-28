"""Bounded, ahead-of-inference preparation for the Sabin AnyMove reader.

Retain the two independent camera transforms and exact sample order. Only
the video decoder, affine warps and optional review overlay run off-thread.
"""
from concurrent.futures import ThreadPoolExecutor
from collections import deque
import json

import cv2
import numpy as np


def view(frames):
    # AnyMove's detect.prep centers on the (possibly half-pixel) square.
    # Its padding image is used only to compute this affine transform.
    from mocap.model import SIZE
    h,w=frames.shape[1:3]
    edge=max(h,w)
    ox,oy=(edge-w)//2,(edge-h)//2
    scale=SIZE/edge
    matrix=np.array([[scale,0,ox*scale],[0,scale,oy*scale]],dtype=np.float32)
    out=np.empty((len(frames),SIZE,SIZE,3),dtype=np.uint8)
    for frame,resized in zip(frames,out):
        cv2.warpAffine(frame,matrix,(SIZE,SIZE),dst=resized,flags=cv2.INTER_AREA,
                       borderMode=cv2.BORDER_CONSTANT,borderValue=tuple(float(x) for x in frame[2,2]))
    return out,(ox,oy,edge)


def prepare(job,root,wf,ws,keep):
    from mocap import detect
    movie,dest=job
    cue=json.loads((root/'cues'/(movie.stem+'.json')).read_bytes())
    ref=cv2.imread(str(root/'ref'/cue['ref']))[...,::-1]
    recording=cv2.VideoCapture(str(movie))
    try:
        fps=recording.get(cv2.CAP_PROP_FPS)
        if abs(fps-24)>.01:raise ValueError('Unexpected frame rate')
        frames=np.empty((cue['frames'],720,wf+ws,3),np.uint8)
        for i,frame in enumerate(frames):
            read,raw=recording.read()
            if not read:raise ValueError('Truncated camera take '+str(movie))
            rgb=cv2.cvtColor(raw,cv2.COLOR_BGR2RGB)
            if i==0:
                transform=detect.calibrate(rgb,ref)
                if (np.max(np.abs(transform[:,:2]-np.eye(2)*1.25))>.125
                    or np.max(np.abs(transform[:,2]))>30):
                    raise ValueError('Unexpected calibration for '+str(movie))
            cv2.warpAffine(rgb,transform,(wf+ws,720),dst=frame,flags=cv2.INTER_AREA)
        if recording.read()[0]:raise ValueError('Unexpected extra frames')
    finally:recording.release()
    return movie,dest,transform,fps,view(frames[:,:,:wf]),view(frames[:,:,wf:]),frames if keep else None


def read(model,prepared,batch=12):
    import torch
    from mocap.model import SIZE,HM,decode
    clips,(ox,oy,edge)=prepared
    positions,confidence=[],[]
    with torch.no_grad(),torch.autocast('cuda',dtype=torch.bfloat16):
        for start in range(0,len(clips),batch):
            chunk=torch.from_numpy(clips[start:start+batch]).permute(0,3,1,2)
            u,c=decode(model(chunk.cuda().float()/255).float())
            positions.append(u)
            confidence.append(c)
        uv=torch.cat(positions).cpu().numpy()*SIZE/HM
    return uv*edge/SIZE-np.array([ox,oy]),torch.cat(confidence).cpu().numpy()


def consume(jobs,root,wf,ws,model,keep):
    """One producer discovers complete takes, including a slow camera.
    Don't block the GPU waiting to fill a batch if only one take is ready.
    """
    from queue import Queue,Full
    from threading import Event,Thread
    pending=Queue(maxsize=1)
    closing=Event()
    def submit(value):
        while not closing.is_set():
            try:
                pending.put(value,timeout=.2)
                break
            except Full:pass
    def fill():
        try:
            for job in jobs:
                if closing.is_set():break
                submit(pool.submit(prepare,job,root,wf,ws,keep))
        except Exception as exc:submit(exc)
        finally:submit(None)
    with ThreadPoolExecutor(max_workers=2) as pool:
        loader=Thread(target=fill,daemon=True)
        loader.start()
        try:
            while True:
                future=pending.get()
                if future is None:break
                if isinstance(future,Exception):raise future
                movie,dest,A,fps,front,side,frames=future.result()
                yield movie,dest,A,fps,*read(model,front),*read(model,side),frames
                del frames,front,side,future
        finally:
            closing.set()
            loader.join(timeout=.6)


def stream(root,jobs,model,digest,names,links,wf,ws,rig,cfg,overlay,sha):
    overlays=deque()
    serpent=rig['spec']['rig']=='serpent'
    with ThreadPoolExecutor(max_workers=2) as drawings:
        for movie,dest,A,fps,fuv,fc,suv,sc,frames in consume(jobs,root,wf,ws,model,serpent or bool(overlay)):
            dest.mkdir(parents=True,exist_ok=True)
            if overlay:
                if len(overlays)>=2:overlays.popleft().result()
                overlays.append(drawings.submit(overlay,dest/'overlay.mp4',fps,frames,
                    [fuv,suv],[fc,sc],[0,wf],names,links))
            extra={}
            if serpent:
                import lenspair
                framing=lenspair.sample(frames,wf,cfg['layout']['GROUND_V'])
                if framing[:,0].max()>1.001:extra['framing']=framing
            np.savez_compressed(dest/'det.tmp.npz',front_uv=fuv,front_conf=fc,side_uv=suv,side_conf=sc,
                                fps=fps,names=np.array(names),calib=A,reader=digest,film=sha(movie),**extra)
            (dest/'det.tmp.npz').replace(dest/'det.npz')
            print('Tracked',movie.stem,round(float(fc.mean()),3),round(float(sc.mean()),3),flush=True)
        for task in overlays:task.result()
