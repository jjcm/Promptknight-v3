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

def symmetric(points,limit=57):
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
    scores=[(score((t,b)),t,b) for t in np.radians(np.arange(-limit,limit+1,3.)) for b in (-.112,-.062,-.029,0.,.029,.062,.112)]
    _,t,b=min(scores)
    sol=minimize(score,[t,b],method='Powell',bounds=[(t-.075,t+.075),(b-.047,b+.047)],options=dict(maxiter=10))
    theta,bias=sol.x
    middle=base+span*bias*np.array([-math.sin(theta),math.cos(theta),0.])
    return middle,float(np.degrees(theta))

def skull(a,m,center,yaw):
    """Compare the current view with a plane fitted to the whole crown.

    A turned muzzle can extend into either ear's default skinning region.
    Restricting the fit to the largest head weight then fits the chest.
    Validate against a separate, welded sample of the upper skull.
    """
    tags=[a.index[k] for k in ('earL','head','earR') if k in a.index]
    if len(tags)!=3:return
    v=m['v']
    use=np.isin(m['joints'][:,0],tags)&(v[:,2]>=a.at('head')[2])
    p=np.unique(v[use],axis=0).astype(float)
    if len(p)<280 or np.ptp(p,axis=0).min()<.059*a.h:return
    rng=np.random.default_rng(394)
    frame=rng.permutation(p)
    c,angle=symmetric(frame[::2],limit=84)
    if abs(angle-yaw)<12. or abs(angle)>86.:return
    test=frame[1::2]
    tree=cKDTree(p)
    width=np.ptp(p,axis=0).max()
    def residual(c,t):
        n=studio.camera(t,0.)[:,0]
        lateral=(test-c)@n
        mirrored=test-2*lateral[:,None]*n
        d=tree.query(mirrored)[0]/width
        # Require real supporting surfaces on both sides of the face.
        return np.minimum(.067,d).mean(),min(np.mean(lateral>0.),np.mean(lateral<0.))
    cost,balance=residual(c,angle)
    if cost>.029 or balance<.26 or cost>.74*residual(center,yaw)[0]:return
    return p,c,angle

def look(a,folder):
    m=a.surface()
    tag=a.index['head']
    points=m['v'][(m['joints'][:,0]==tag)&(m['weights'][:,0]>.46)].astype(float)
    if 'centaur' in a.aux:
        # Hair and helmet UV charts can outnumber the actual face. Frame
        # this human head from its collar and surface area, omitting the
        # horse ear and skull searches.
        from torso import silhouette
        q=a.aux['centaur']
        sample=silhouette(m['v'],m['f'])
        x,y,z=sample.T
        area=sample[(z>q['collar'])&(abs(y-q['head'][1])<.103*a.h)&(abs(x-q['head'][0])<.14*a.h)]
        if len(area)>=120:points=area
    if len(points)<64:return
    c,yaw=symmetric(points)
    if a.kind=='quadruped' and 'centaur' not in a.aux:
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
        crown=skull(a,m,c,yaw)
        if crown is not None:points,c,yaw=crown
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
