"""Independent calibration against full-body footage using only forehead tracks.

Read the original raw H3 frames. This study never writes a performance file.
"""
from pathlib import Path
import numpy as np
import cv2
import readface as look
import faceview,studio
import argparse

def check(key,shot):
    a=faceview.actor(key)
    role=a.key+('_meshy' if a.folder.parent.name=='Meshy' else '')
    root=a.folder.parents[2]
    base=root/'runs'/role
    layout=look.read(root/'assets'/role/'creature.json')['layout']
    folder=Path('Expressions')/key
    data=np.load(folder/'sockets.npz')
    solve=base/'clips'/shot
    det=np.load(solve/'det.npz')
    fit=np.load(solve/'fit.npz')
    f=base/'films'/(shot+'.mp4')
    raw=cv2.VideoCapture(str(f))
    ok,frame=raw.read()
    raw.release()
    assert ok
    tag=a.index['head']
    loc=fit['positions'][0,tag]
    R=fit['rotations'][0,tag]
    cam=studio.camera(0)[:,:2]
    cal=cv2.invertAffineTransform(det['calib'])
    def project(c):
        scene=(c@R.T+loc)@cam/(layout['M_PER_PX']*100)+[layout['W_FRONT']*.5,layout['GROUND_V']]
        return scene@cal[:,:2].T+cal[:,2]
    boxes=[]
    for side in range(2):
        x=project(data['pts'+str(side)].reshape(-1,3))
        boxes.append([*x.min(0),*x.max(0)])
    boxes=np.array(boxes)
    center=np.mean(boxes.reshape(-1,2),axis=0)
    span=1.94*np.ptp(boxes.reshape(-1,2)[:,0])
    scale=518/span
    offset=center-span*.5
    # Stabilize the face independently of the torso. Crop at a fixed point,
    # masking out each eye so closing a lid cannot drag that eye's sample.
    def crop(image):
        return cv2.warpAffine(image,np.column_stack((np.eye(2),-offset))*scale,(518,518),flags=cv2.INTER_CUBIC)
    ref=crop(frame)
    regions=(boxes-np.tile(offset,2))*scale
    sample=ref.copy()
    for box in regions:
        x,y,r,b=np.rint(box).astype('i')
        cv2.rectangle(sample,(x,y),(r,b),(255,255,39),1)
    cv2.imwrite(str(folder/('wide_'+shot+'_first.jpg')),sample)
    curve,stats,info=look.study(ref,regions,look.stabilized(ref,f,regions,crop=crop))
    look.chart(folder/('wide_'+shot+'.jpg'),info,curve,stats['events'])
    np.savez_compressed(folder/('wide_'+shot+'.npz'),left=info[3][0],right=info[3][1],
                        measured=info[1],quality=info[2],observed=curve)
    faceview.write(folder/('wide_'+shot+'.json'),stats)
    print(key,shot,stats['events'],stats['peak_loss'],stats['gaze'],stats['consent'],flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('roles',nargs='+')
    p.add_argument('--clips',nargs='+',default=['idle'])
    args=p.parse_args()
    for key in args.roles:
        for shot in args.clips:check(key,shot)
