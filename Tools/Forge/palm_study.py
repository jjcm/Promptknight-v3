"""Photograph an actual glove in bind or prop space for tuning on Sabin."""
import argparse,json
from pathlib import Path
import numpy as np,cv2
import pose,studio,arsenal,palmfit,review

def image(source,key,clip=None,k=0,prop=False,radius=29.,shape=288,angle=None,frame=.5,seat=None):
    a=pose.Actor(source/json.loads((source/'assets'/key/'creature.json').read_text())['bind'])
    m=a.surface()
    p=pose.Pose(a)
    if clip:
        cut=dict(np.load(source/'runs'/key/'cut'/(clip+'.npz')))
        p=review.get(a,cut,round((len(cut['positions'])-1)*frame))
        if seat is not None:
            wr,pa=palmfit.group(a,k)
            target,rotation=seat
            p.p[pa]=p.weapon+p.weaponR@target
            p.r[wr]=p.r[pa]=p.weaponR@rotation
            p.p[wr]=p.p[pa]-p.r[wr]@a.rel[pa]
        m=a.deform(p)
    wrist,palm=palmfit.group(a,k)
    ctr=p.p[palm]
    ids,_=palmfit.samples(a,k)
    mask=np.isin(m['f'],ids).all(axis=1)
    m=dict(m,f=m['f'][mask])
    if clip:
        shift=ctr-p.weapon
        center=p.weapon if k==0 else p.weapon+p.weaponR[:,0]*(p.weaponR[:,0]@shift)
        radius*=p.weaponS
        m.update(v=(m['v']-center)@p.weaponR,n=m['n']@p.weaponR)
        center=np.array([2.1,0.,-1.5])*p.weaponS
    else:center=ctr
    panes=[]
    angles=angle or [(0,0),(75,-23),(165,9),(-70,26),(0,86)]
    for yaw,pitch in angles:
        cam=studio.camera(yaw,pitch)
        args=(shape,shape,cam,radius/shape,shape*.5,center)
        rgb,d=studio.project(m,*args)
        if prop and clip:
            gun=arsenal.weapon(p.weaponId)
            offset=p.weaponR[:,0]@shift if k==1 else 0.
            studio.project(dict(gun,v=gun['v']*p.weaponS-[offset,0.,0.]),*args,buffer=(rgb,d))
        rgb[rgb[:,:,3]==0,:3]=[36,42,67]
        panes.append(rgb[:,:,:3])
    return np.hstack(panes)

def write(label,rows):
    canvas=np.vstack(rows)
    cv2.imwrite(str(label),canvas[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,97])
