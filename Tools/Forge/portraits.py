"""Rasterize locker and inventory icons directly from the fitted surface."""
from pathlib import Path
import argparse,json
import cv2
import numpy as np
import studio,arsenal,pose,review

def render(path,m,cam,center,width,size,rows=None,layers=(),lighting=None):
    oversample=3
    w=size*oversample
    h=(rows or size)*oversample
    img,depth=studio.project(m,w,h,cam,width/w,h*.5,center,lighting=lighting)
    for extra in layers:
        studio.project(extra,w,h,cam,width/w,h*.5,center,buffer=(img,depth))
    # Resolve coverage in premultiplied space as part of the rasterizer.
    rgba=img.reshape(h//oversample,oversample,w//oversample,oversample,4).mean((1,3))
    rgba[:,:,:3]*=255/np.maximum(1.,rgba[:,:,3:])
    rgba=np.uint8(np.clip(np.rint(rgba),0,255))
    assert cv2.imwrite(str(path),rgba[:,:,[2,1,0,3]])
    return path

def inset_claws(a):
    """A shell with low eyes needs a different view from a pair of tall eye stalks."""
    claws=getattr(a,'aux',{}).get('claws',{})
    return (a.kind=='crawler' and claws.get('raised') and not claws.get('stalks')
            and all('claw'+side in a.index for side in 'RL'))


def portrait(key,folder):
    a=pose.Actor(json.loads((Path('assets')/key/'creature.json').read_text())['bind'])
    p=pose.Pose(a)
    src=Path('runs')/key/'cut/idle.npz'
    if src.is_file():p=review.get(a,dict(np.load(src)),0)
    cam=studio.camera(*{'biped':(20,2),'ray':(26,9),'radial':(12,3),'crawler':(16,8),'serpent':(25,5),
                       'quadruped':(28,4),'hover':(21,6)}[a.kind])
    if a.kind=='crawler' and a.aux.get('claws',{}).get('raised'):
        cam=studio.camera(0.,13. if inset_claws(a) else 28.)
    import finish
    if a.kind=="crawler":
        import feelers
        def material():
            rgb=a.surface()['tex']
            return rgb,np.full((*rgb.shape[:2],4),128,dtype='u1')
        feelers.repair(a,material)
    finish.prepare(a)
    m=a.deform(p)
    layers=[]
    path=Path('Expressions')/key/'sockets.npz'
    if path.is_file():
        import gltf_eyes,eyeview
        with np.load(path,allow_pickle=False) as eye:
            for i in range(2):
                patch=eyeview.surface(a,eye,i)
                layers.append(patch)
                idx,wt=gltf_eyes.weighting(a,eye,str(i),eye['pts'+str(i)].shape[1])
                patch['v']=np.sum(wt[:,:,None]*(p.p[idx]+np.einsum('vkij,vkj->vki',p.r[idx],patch['v'][:,None]-a.p[idx])),axis=1)
                patch['n']=studio.normalize(np.sum(wt[:,:,None]*np.einsum('vkij,vj->vki',p.r[idx],patch['n']),axis=1))
    center,width,light=compose(a,p,m,cam,layers)
    return render(folder/(key+'.png'),m,cam,center,width,384,layers=layers,lighting=light)

def compose(a,p,m,cam,layers):
    # Match eye placement and visible skull size across rigs. Tall ears,
    # feathers and antennae can extend well above the head pivot.
    head=p.at('head')
    local=(m['v']-head)@cam
    mass=(m['weights']*(m['joints']==a.index['head'])).sum(axis=1)
    mask=mass>.53
    if mask.sum()<16:mask=mass>=np.percentile(mass,90)
    face=local[mask]
    lo,hi=face.min(0),face.max(0)
    h,w=hi[1]-lo[1],hi[0]-lo[0]
    frac={'biped':.305,'radial':.763,'ray':.414,'quadruped':.702,
          'crawler':.963,'hover':1.174,'serpent':.71}[a.kind]
    total=a.size[1] if a.kind=='ray' else a.h
    top=local[:,1].min()
    if a.kind=='ray':
        top=min(lo[1],float(np.quantile(local[:,1],.008)))
        if a.spec.get('winged'):frac=.354
    if a.kind=='biped' and hi[1]-top>.285*total:frac=.378
    width=max(w*1.28,h*1.34,total*frac)
    if a.kind=='radial':width=max(w*1.19,h*1.19,total*frac)
    middle=(lo[0]+hi[0])*.5
    if layers:
        look=np.array([np.median((obj['v']-head)@cam,axis=0) for obj in layers]).mean(0)
        # A high crown needs negative space to stay inside a small icon.
        desired=.5 if a.kind not in ('radial','ray','crawler') else .577
        width=max(width,(look[1]-top)/(desired-.08))
        middle=.63*middle+.37*look[0]
    if a.kind=='ray':width=max(width,(hi[1]-top)*1.41)
    if a.kind=='biped':width=max(width,(hi[1]-top)*1.34)
    u=middle-.021*width
    v=top+.424*width
    if layers and a.kind!='hover':
        v=min(v,look[1]+(.069 if a.kind=='ray' else .139)*width)
    if a.kind=='ray' and a.spec.get('winged'):v=max(v,top+.34*width)
    tips=getattr(a,'aux',{}).get('claws',{}).get('stalks')
    if tips and not layers:
        # Match the small paired landmarks in the actual idle pose. The
        # tips travel with the head even if the shell is pitched forward.
        look=np.mean((np.array(tips)-a.at('head'))@p.r[a.index['head']].T@cam,axis=0)
        v=min(v,max(top+.315*width,look[1]+.155*width))
        u=.5*(u+look[0])
    if not layers and inset_claws(a):
        # The shell may extend far above the eyes. Frame the head and
        # paired pincers together instead of hanging the crop from the dome.
        tips=(np.array([p.at('claw'+side) for side in 'RL'])-head)@cam
        width=max(width,1.32*np.ptp(tips[:,0]),1.18*a.h)
        u,v=tips[:,:2].mean(axis=0)*.5
        v-=.013*width
    center=head+cam[:,0]*u+cam[:,1]*v
    # Meter the diffuse texture at visible head samples. This keeps
    # different pigments legible without lighting the calibration films.
    tex=m['tex']
    uv=m['uv'][mask]
    x,y=np.minimum((uv*np.array([tex.shape[1],tex.shape[0]])).astype(int),np.array([tex.shape[1]-1,tex.shape[0]-1])).T
    tone=tex[np.maximum(y,0),np.maximum(x,0),:3]@np.array([.30,.52,.18])
    brightness=np.clip(115/max(36.,np.percentile(tone,84)),1.,1.62)**.49
    # Cap the gain where a bright coat or helmet shares a portrait with
    # dark skin or an unlit visor.
    maximum=1.+(1.-np.clip((np.percentile(tone,94)-120.)/118.,0.,1.))*.272
    brightness=min(maximum,brightness)
    def lights(n):
        key=np.maximum(0,n@[-.516,-.601,.608])
        side=np.maximum(0,n@[.832,-.18,.5])
        shine=np.maximum(0,n@[-.323,-.373,.866])**28
        edge=np.maximum(0,n@[-.75,-.612,-.262])**2.1
        bottom=np.maximum(0,n@[.85,.47,-.15])**3.8
        glow=.06*shine+.19*edge+.073*bottom
        paint=np.empty((len(n),4))
        paint[:,:3]=[163.,212.,255.]
        paint[:,3]=glow
        return brightness*(.713+.372*key+.204*side+.058*shine),paint
    return center,width,lights


def inventory(gear,folder):
    m=arsenal.weapon(gear)
    cam=studio.camera(81,8)
    v=m['v']@cam
    center=.5*(v.min(0)+v.max(0))@cam.T
    width=max(np.ptp(v,0)[0],np.ptp(v,0)[1]*2.43)*1.068
    return render(folder/f'gear{gear}.png',m,cam,center,width,544,224)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('roles',nargs='*')
    p.add_argument('--gear',action='store_true')
    p.add_argument('--out',type=Path,default=Path('Portraits'))
    args=p.parse_args()
    args.out.mkdir(exist_ok=True,parents=True)
    for key in args.roles:print(portrait(key,args.out),flush=True)
    if args.gear:
        for idx in range(5):print(inventory(idx,args.out),flush=True)
