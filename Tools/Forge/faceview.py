"""Head cameras for the optional eyelid and gaze capture. Run on Sabin."""
import json,math,hashlib
from pathlib import Path
import cv2
import numpy as np
from scipy.spatial import cKDTree
from scipy.optimize import minimize
import pose,studio

def write(p,obj):
    p.parent.mkdir(exist_ok=True,parents=True)
    tmp=p.with_suffix('.part')
    tmp.write_text(json.dumps(obj,indent=2)+'\n')
    tmp.replace(p)

def symmetric(points):
    """Approximate front of a face that was sculpted at three-quarters."""
    y=points[:,1]
    base=(np.min(points,0)+np.max(points,0))*.5
    span=np.ptp(points,0).max()
    p=(points-base)/span
    region=p[(p[:,2]>-.36)&(p[:,2]<.283)]
    if len(region)<140:region=p
    a=region[np.random.default_rng(529).choice(len(region),min(1200,len(region)),replace=False)]
    ref=cKDTree(p)
    def score(off):
        theta,bias=off
        n=np.array([-math.sin(theta),math.cos(theta),0.])
        mirror=a-2*(a@n-bias)[:,None]*n
        d=ref.query(mirror)[0]
        return np.minimum(.07,d).mean()+.0025*abs(theta)+.014*abs(bias)
    scores=[(score((t,b)),t,b) for t in np.radians(np.arange(-57,58,3.)) for b in (-.112,-.062,-.029,0.,.029,.062,.112)]
    _,t,b=min(scores)
    sol=minimize(score,[t,b],method='Powell',bounds=[(t-.075,t+.075),(b-.047,b+.047)],options=dict(maxiter=10))
    theta,bias=sol.x
    middle=base+span*bias*np.array([-math.sin(theta),math.cos(theta),0.])
    return middle,float(np.degrees(theta))

def look(a,folder):
    m=a.surface()
    tag=a.index['head']
    points=m['v'][(m['joints'][:,0]==tag)&(m['weights'][:,0]>.46)].astype(float)
    if len(points)<64:return
    c,yaw=symmetric(points)
    if a.kind=='quadruped':
        import pinna
        ears=pinna.measure(m['v'],a.h,a.at('head'))
        if ears:
            axis=np.asarray(ears['direction'])
            angle=np.degrees(np.arctan2(axis[1],axis[0]))
            # A tilted muzzle can hide an eye from the trunk camera. Recenter
            # using the paired ear tips whenever the two estimates agree.
            if abs(angle-yaw)<37.:
                yaw=.82*angle+.18*yaw
                side=np.array([-axis[1],axis[0]])
                c[:2]+=side*(side@(np.asarray(ears['center'])-c[:2]))*.9
    if a.kind=='radial':yaw=np.clip(yaw,-21.,21.)
    # Retain natural asymmetry and use a level camera for the lid track.
    camera=studio.camera(yaw,2.)
    q=(points-c)@camera
    low,high=np.quantile(q,[.004,.996],axis=0)
    c=c+camera[:,1]*(low[1]+high[1])*.5
    scale=max(high[0]-low[0],high[1]-low[1])*1.078
    crown=a.aux.get('claws',{}).get('stalks')
    if crown:
        # On tall pincers the frontal view can see the belly and both
        # wrists while clipping both eyes. Aim just above the wrists.
        pair=np.array(crown)
        camera=studio.camera(0.,28.)
        scale=max(np.ptp(pair[:,1])*1.985,a.h*.535)
        c=pair.mean(0)+camera[:,1]*.105*scale
        yaw=0.
    size=864
    cam=dict(axes=camera.tolist(),mid=c.tolist(),step=scale/size,size=size,yaw=float(yaw),form=a.kind)
    img,_=draw(a,cam)
    folder.mkdir(parents=True,exist_ok=True)
    write(folder/'portrait.json',cam)
    assert cv2.imwrite(str(folder/'portrait.png'),img[:,:,::-1])
    print(folder,a.kind,'camera',round(float(yaw),1),round(scale,2),'cm',flush=True)
    return cam

def draw(a,cam):
    n=cam['size']
    angle=np.array(cam['axes'])
    img,z=studio.project(a.surface(),n,n,angle,cam['step'],n*.5,np.array(cam['mid']))
    img[img[:,:,3]==0,:3]=[76,83,107]
    return img[:,:,:3],z

def actor(role):
    return pose.Actor(json.loads((Path('assets')/role/'creature.json').read_text())['bind'])

if __name__=='__main__':
    import argparse
    p=argparse.ArgumentParser()
    p.add_argument('keys',nargs='+')
    p.add_argument('--out',type=Path,default=Path('Expressions'))
    opt=p.parse_args()
    for role in opt.keys:look(actor(role),opt.out/role)
