"""Estimate other riders' coverage of a chosen skin from the orbit test.
Use projections of captured vertices. Only compares occupants to one another.
"""
import argparse
from pathlib import Path
from functools import lru_cache
import numpy as np
import cv2
import eaves
from skin_motion import Skin
from road_camera import basis
W,H=448,252
origin=np.array([[99,-78,0],[99,78,0],[-124,-78,14],[-124,78,14]],float)+[-15,0,4]
def axis(p,y):return basis([p],[y],[0])[0].astype('f')
@lru_cache(None)
def posed(k,crew=('bulk','fox','tide','ice')):
    p=[]
    for i,(seat,name) in enumerate(zip("drlr",crew)):
        skin=Skin("seat321i"+seat,'guest_'+name)
        p.append((skin.mesh(k)+origin[i]).astype('f'))
    return p

def masks(crew,eye,pitch,yaw,fov):
    scale=W/(2*np.tan(np.radians(fov/2)))
    cam=axis(pitch,yaw)
    stack=[]
    for points in crew:
        p=(points-eye)@cam.T
        p=p[p[:,0]>12.]
        xy=np.rint(p[:,1:]*(scale/p[:,:1])*[1.,-1.]+[W/2,H/2]).astype(np.int32)
        x,y=xy[:,0],xy[:,1]
        ok=(x>=0)&(y>=0)&(x<W)&(y<H)
        depth=np.full((H,W),1.e6,np.float32)
        np.minimum.at(depth,(y[ok],x[ok]),p[ok,0])
        stack.append(cv2.erode(depth,np.ones((3,3),np.uint8)))
    return np.stack(stack)
def score(stack):
    whole=stack<1.e5
    visible=(stack==stack.min(0)) & whole
    return visible.sum((1,2))/whole.sum((1,2)).clip(min=1)
if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('tag')
    ap.add_argument('--route',default='w111b1')
    args=ap.parse_args()
    snapshots=eaves.source(args.tag)[args.route]
    crew=posed(36)
    for j in range(4):
        row=snapshots[-1,j,0]
        xyz=row[7:10].astype('f')
        yaw,tilt,fov=row[4],row[10],row[11]
        print('yaw',yaw,'at',xyz,tilt, fov)
        for dz in [0,30,55,80,110,145]:
            eye=xyz+[0,0,dz]
            look=tilt+np.degrees(np.arctan2(xyz[2]-130,np.linalg.norm(eye[:2]))-np.arctan2(eye[2]-130,np.linalg.norm(eye[:2])))
            result=score(masks(crew,eye.astype('f'),look,yaw,fov))
            print(dz,np.round(result,2))
