"""One recorded profile tick per column pair. Direct detection, then actual fitted vertices."""
from pathlib import Path
import argparse,json
import numpy as np
import cv2
import camera,review,pose
from lenses import Capture
def panel(c,d,t,frames):
    L=c.layout; a=c.actor
    f=review.get(a,d,t)
    views,labels=camera.pair(a,f,c.cfg,power=0.,gear=False)
    pl=[]
    for image in views:
        rows=np.arange(image.shape[0])[:,None,None]
        bg=np.where(rows<L['GROUND_V'],np.array([31,39,59]),np.array([59,72,92]))
        pl.append(np.where(image[:,:,3:]>0,image[:,:,:3],bg).astype('u1')[:,:,::-1])
    wf=L['W_FRONT']
    h,w=frames.shape[1:3]
    # The matching front timestamp is fractional. Use the closest recorded frame for display.
    tf=int(round(c.timeline[t]))
    source=np.hstack([frames[tf,:,:wf],frames[t,:,wf:]])
    return np.hstack([source,*pl])

def export(role,name,pilot=False):
    c=Capture(role,name,pilot)
    d=dict(np.load(c.src/'fit.npz'))
    video=cv2.VideoCapture(str(c.src/'overlay.mp4'))
    frames=[]
    while True:
        valid,bgr=video.read()
        if not valid:break
        frames.append(bgr)
    frames=np.array(frames)
    assert len(frames)==c.N
    output=Path('Angles')
    output.mkdir(exist_ok=True)
    key=f'{role}_{name}_raw'
    dest=output/(key+'.mp4')
    import subprocess
    cmd=['ffmpeg','-loglevel','error','-hide_banner','-y','-f','rawvideo','-s','2048x692','-pix_fmt','bgr24',
         '-r',str(c.hz),'-i','-','-c:v','libx264','-threads','4','-preset','fast','-crf','16','-pix_fmt','yuv420p',
         '-movflags','+faststart',str(dest)]
    ft=cv2.FONT_HERSHEY_DUPLEX
    file=subprocess.Popen(cmd,stdin=subprocess.PIPE)
    canvas=np.full((692,2048,3),(45,27,18),np.uint8)
    cv2.putText(canvas,'01   /   JOINT READER      +      ALIGNED TAKE',(40,46),ft,.86,(128,249,224),1,cv2.LINE_AA)
    cv2.putText(canvas,'02   /   RAW SKELETAL FIT      +      WEIGHTED SURFACE',(1064,46),ft,.86,(255,212,115),1,cv2.LINE_AA)
    for t in range(c.N):
        frame=canvas.copy()
        frame[68:644]=cv2.resize(panel(c,d,t,frames),(2048,576),interpolation=cv2.INTER_AREA)
        cv2.putText(frame,'PROMPTKNIGHT     /     '+c.actor.spec['name'].upper()+'     /     '+name.upper()+
                    f'     /     SIDE {t:03d}   FRONT {c.timeline[t]:05.1f}',(39,677),ft,.63,(248,233,212),1,cv2.LINE_AA)
        cv2.putText(frame,'SABIN     /     BEFORE CONTACT CORRECTION',(1488,677),ft,.63,(248,233,212),1,cv2.LINE_AA)
        file.stdin.write(frame.tobytes())
    file.stdin.close()
    if file.wait():raise RuntimeError(dest)
    print(dest,flush=True)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('role')
    parser.add_argument('name')
    parser.add_argument('--pilot',action='store_true')
    args=parser.parse_args()
    export(**vars(args))
