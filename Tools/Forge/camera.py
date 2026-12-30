"""Generate paired camera references and anatomically labelled rehearsals for AnyMove.
Only the actual subject and current weapon appear in reference renders.
"""
import argparse,json,math,os,sys,time
from pathlib import Path
import numpy as np
from concurrent.futures import ProcessPoolExecutor
import cv2
import pose,studio,arsenal
from pose import WEAPONS,MUZZLES,rx,ry,rz
from scipy.spatial.transform import Rotation
cv2.setNumThreads(1)
BG=(128,130,134)
FLOOR=(152,154,158)
MARKS=dict(FR=(45,97,250),FL=(246,68,205),HR=(29,208,221),HL=(255,214,34),
           OR=(155,71,224),OL=(239,114,32),BR=(139,222,72),BL=(74,218,150),
           CR=(239,54,49),CL=(65,186,255),IR=(136,68,250),IL=(119,246,51))

def design(a):
    size=a.size
    ratio=1.
    if a.kind=='biped':
        wf,ground=614,626
        ratio=a.h/519
        feet=['ankleR','ankleL']
        keys=[n for n in a.names if not n.startswith('clavicle')]
    elif a.kind=='quadruped':
        wf,ground=440,569
        ratio=max(size[0]/598,a.h/396)
        feet=['frontR','frontL','backR','backL']
        keys=a.names
    elif a.kind in ('hover','serpent'):
        wf=595 if a.kind=='hover' else 444
        ground=579
        ratio=max((size[0]+92)/(1280-wf-71),(size[1]+59)/(wf-71),(a.h+a.aux.get('hover_cm',0)+35)/486)
        feet=[]
        keys=a.names
    elif a.kind=='crawler':
        wf=int(np.clip(1280*size[1]/sum(size[:2]),498,770))
        ground=551
        ratio=max(size[0]/(1280-wf-101),size[1]/(wf-101),(a.h+43)/436)
        if 'sockets' in a.aux.get('claws',{}):
            # A front-held rifle is much longer than a shell-mounted one.
            # Keep the same calibrated projection in all clips and reader
            # rehearsals, budgeting both sides for the longest equipped cue.
            import pincer
            wf,ground,ratio=pincer.layout(a)
        feet=a.aux['feet']
        keys=a.names
    elif a.kind=='radial':
        wf,ground=640,524
        ratio=max(size[:2])/546
        if 'sightline' in a.aux:
            reach=.405+a.aux['sightline']['offset'][0]+max(MUZZLES[:,0])/130.
            ratio=max(ratio,reach*a.h/291.)
        feet=[]
        keys=[n for n in a.names if '_' not in n or n.endswith(('_2','_4','_6','_9'))]
    else:
        wf,ground=704,570
        ratio=size[1]/453
        feet=[]
        keys=[n for n in a.names if n in ('pelvis','head') or n.endswith(('1','3','5','7'))]
    # Include rigid pseudo-landmarks to recover head pitch and rotation.
    extra={'crown': ('head', [0.,0.,.895*a.h-a.at('head')[2]]),
           'nose': ('head',[a.h*.076,0.,.037*a.h])}
    if a.kind=='quadruped':
        nose=a.aux.get('long_neck',a.aux.get('centaur',{})).get('nose',[.202*a.h,0.,-.083*a.h])
        extra={'nose':('head',nose)}
    if a.kind=='radial':extra={'crown':('head',[-.25*a.h,0.,.34*a.h]),
                               'nose':('head',[.255*a.h,0.,.042*a.h])}
    if a.kind=='crawler':extra={'nose':('head',[.66*a.aux['snout'],0.,-.021*a.h]),
                                'crest':('head',[.24*a.aux['snout'],0.,.122*a.h])}
    if a.kind=='hover':
        extra={'nose':('head',[.371*size[0],0.,0.]),'faceL':('head',[.255*size[0],-.167*size[1],0.]),
               'faceR':('head',[.255*size[0],.167*size[1],0.]),'rim':('pelvis',[.27*size[0],0.,-.302*a.h])}
    if a.kind=='serpent':
        extra={'nose':('head',[max(.082*a.h,a.aux['snout']*.81),0.,0.]),
               'crown':('head',[0.,0.,a.h-a.at('head')[2]]),
               'jaw':('head',[.081*a.h,.112*a.h,-.07*a.h])}
    if a.kind=='ray':
        extra={'nose':('head',a.aux.get('wing',{}).get('beak',[.065*size[1],0.,0.]))}
        if 'wing' in a.aux:
            ratio=max(size[1]/487.,(size[0]+91)/(1280-wf-54),(a.h+size[1]*.51)/497.)
            extra['crown']=('head',[0.,0.,max(.052*size[1],.958*a.h-a.at('head')[2])])
    return dict(layout=dict(W_FRONT=wf,W_SIDE=1280-wf,GROUND_V=ground,M_PER_PX=ratio*.01),
                feet=feet,tracked=keys,markers=extra,
                keypoints=[dict(name=n) for n in keys+list(extra)],name=a.key)

def pigment(a,power):
    m=a.surface()
    table=np.array([(*MARKS[a.meta['tint'][n]],1) if n in a.meta['tint'] else (0,0,0,0) for n in a.names],np.float32)
    palette=np.sum(table[m['joints']]*m['weights'][:,:,None],axis=1)
    palette[:,:3]/=np.maximum(.001,palette[:,3:])
    palette[:,3]*=power
    return palette

def estimate(p,cfg):
    return np.stack([p.at(n) for n in cfg['tracked']]+[p.at(n)+p.rot(n)@xyz for n,xyz in cfg['markers'].values()])

def pair(a,p,cfg,scale=1.,power=.66,gear=True,*,marks=None):
    m=a.deform(p)
    if a.aux.get('handFans'):
        import phalanges
        phalanges.reference(a,p,m)
    loc=cfg['layout']
    ground=loc['GROUND_V']
    if marks is None and power>0:marks=pigment(a,power)
    points=estimate(p,cfg)
    result=dict(scale=scale)
    views=[]
    equipment=gear if isinstance(gear,list) else (arsenal.equip(p) if gear else [])
    for name,angle in [('front',0),('side',90)]:
        width=loc['W_'+name.upper()]
        mpp=loc['M_PER_PX']*100
        cam=studio.camera(angle)
        params=(int(width*scale),int(720*scale),cam,mpp/scale,ground*scale)
        image,depths=studio.project(m,*params,paint=marks)
        for obj in equipment:
            studio.project(obj,*params,buffer=(image,depths))
        views.append(image)
        result[name+'_uv']=((points@cam[:,:2])/mpp+[width*.5,ground]).tolist()
    return views,result

def silhouette(a,p,cfg):
    """Freeze the visible prop pixels in each recorded camera."""
    visible=pair(a,p,cfg,power=.68,gear=True)[0]
    alone=pair(a,p,cfg,power=.68,gear=False)[0]
    return tuple((np.any(v!=b,axis=-1)*255).astype('u1') for v,b in zip(visible,alone))


def studio_ref(a,p,cfg,power=.66,gear=True):
    # Supersample silhouettes, gloves and narrow feelers on the reference frame.
    views,_=pair(a,p,cfg,scale=2,power=power,gear=gear)
    loc=cfg['layout']
    im=np.hstack(views)
    bg=np.full_like(im[:,:,:3],BG)
    bg[loc['GROUND_V']*2:]=FLOOR
    out=np.where(im[:,:,3:]!=0,im[:,:,:3],bg)
    x=loc['W_FRONT']*2
    out[:,x-4:x+4]=[34,34,38]
    return cv2.resize(out,(1280,720),interpolation=cv2.INTER_AREA)

def role_for(folder):
    return folder.parts[-1] if folder.parent.name=='Local' else folder.parts[-1]+'_'+folder.parent.name.lower()

def references(folder,role=None):
    a=pose.Actor(folder)
    key=role or role_for(folder)
    ref=Path('runs')/key/'ref'
    ref.mkdir(parents=True,exist_ok=True)
    cfg=design(a)
    desc=Path('assets')/key
    desc.mkdir(exist_ok=True,parents=True)
    cfg['bind']=str(folder)
    (desc/'creature.json').write_text(json.dumps(cfg,indent=2))
    # A shared calibrated rest for each cue family, plus reference with each prop.
    for g,name in enumerate(['ref']+list(WEAPONS),-1):
        a.shape_grip=False
        p=pose.sample(a,.03,g=g,aim=.73)
        if g>=0 and a.kind in {'radial','biped'}:
            # Film against the same surface fit used to finish a take.
            # Save the reference used in the render for the 2-view solve.
            import grip
            a.shape_grip=True
            if a.kind=='radial':
                grip.octopus(p,g,p.weapon,p.weaponR,p.weaponS)
            else:
                import rear_grip
                grip.human(p,g,p.weapon,p.weaponR,p.weaponS,aiming=True)
                p=rear_grip.reference(p,g)
            front,side=silhouette(a,p,cfg)
            np.savez_compressed(ref/(name+'.npz'),positions=p.p[None],rotations=p.r[None],
                     prop=p.weapon[None],q=p.weaponR[None],scale=np.array([p.weaponS]),gun=g,
                     prop_front=front,prop_side=side)
        im=studio_ref(a,p,cfg,.68 if a.kind!='radial' else .78)
        cv2.imwrite(str(ref/(name+'.png')),im[:,:,::-1])
    print('Studio ready',key,cfg['layout'],len(cfg['keypoints']),'landmarks',flush=True)

def rehearse(a,rng):
    r=rng.random
    mode=r()
    armed=r()<.44
    t=r()
    opt=dict(idle=r()*2-1,speed=0 if mode<.38 else r()*2.,crouch=0 if mode>.35 else r(),
             air=r() if mode>.85 else 0.,direction=rng.uniform(-.77,.77) if r()<.33 else 0.,
             g=int(r()*5) if armed else -1,aim=r(),pitch=rng.uniform(-.35,.35),
             kick=r() if armed and r()<.22 else 0.,reload=r() if armed and r()<.31 else 0.)
    if mode<.04:opt=dict(g=opt["g"],aim=.77)
    if a.kind=='biped' and opt.get('crouch'):
        import crouch_space
        crouch_space.calibrate(a,opt)
    p=pose.sample(a,t,**opt)
    local=p.local()
    # Include generic twists and recoveries, not just idealized poses. Limit
    # high-frequency rotations in long appendages so their reach stays plausible.
    scale=r()**1.5
    if a.kind=='biped' and not armed:
        for side,sgn in pose.SIDES:
            if r()<.37:
                pre=p.rot('shoulder'+side)
                mat=ry(rng.uniform(-.39,1.31))@rx(rng.uniform(-.15,1.1)*sgn)
                local[a.index['shoulder'+side]]=mat@local[a.index['shoulder'+side]]
                local[a.index['elbow'+side]]=ry(-r()*.88)@local[a.index['elbow'+side]]
    factor=.078 if a.kind in ('ray','radial') else .11
    jitter=rng.normal(size=(len(a.p),3))*scale*factor
    jitter[0]*=1.7
    jitter[a.index['head']]*=1.68
    local=Rotation.from_rotvec(jitter).as_matrix()@local
    if a.kind=='hover' and a.aux['rigid']:local[1:]=np.eye(3)
    original=p.at('chest').copy() if 'chest' in a.index else p.p[0].copy()
    root=p.p[0]+rng.normal(size=3)*a.h*[.033,.015,.022]
    p.from_local(root,local)
    if armed:
        if a.kind=='biped':
            pose.human_hold(p,opt['g'],opt.get('aim',.68),opt.get('pitch',0),opt.get('kick',0),opt.get('reload',0))
        else:
            p.weapon+=p.at('chest')-original if 'chest' in a.index else p.p[0]-original
    return p

def worker_init(paths,out):
    global sources,target
    target=out
    sources=[]
    for folder in paths:
        a=pose.Actor(folder)
        a.surface()
        sources.append((a,design(a)))
    for k in range(5):arsenal.weapon(k)

def render_batch(indices):
    for i in indices:
        meta=target/f'{i:05d}_meta.json'
        if meta.exists():continue
        rng=np.random.default_rng(712733+i)
        a,cfg=sources[i%len(sources)]
        p=rehearse(a,rng)
        views,desc=pair(a,p,cfg,.5,power=rng.uniform(.35,.9))
        for k,im in zip(['front','side'],views):
            assert cv2.imwrite(str(target/f'{i:05d}_{k}.png'),im[:,:,[2,1,0,3]],[cv2.IMWRITE_PNG_COMPRESSION,1])
        meta.write_text(json.dumps(desc,separators=(',',':')))
    return len(indices)

def dataset(args):
    folder=Path('Samples')/args.name
    folder.mkdir(exist_ok=True,parents=True)
    info=design(pose.Actor(args.binds[0]))
    assert all(design(pose.Actor(p))['keypoints']==info['keypoints'] for p in args.binds)
    (folder/'labels.json').write_text(json.dumps(info))
    start=time.monotonic()
    with ProcessPoolExecutor(args.workers,initializer=worker_init,initargs=(args.binds,folder)) as pool:
        count=0
        jobs=[range(i,min(i+16,args.count)) for i in range(0,args.count,16)]
        for add in pool.map(render_batch,jobs):
            count+=add
            if count%256==0 or count==args.count:
                print(args.name,count,'in',round(time.monotonic()-start,1),'s',flush=True)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('mode',choices=['ref','samples'])
    parser.add_argument('binds',nargs='+',type=Path)
    parser.add_argument('--name')
    parser.add_argument('--count',type=int,default=3200)
    parser.add_argument('--workers',type=int,default=9)
    args=parser.parse_args()
    if args.mode=='samples':dataset(args)
    else:
        for item in args.binds:references(item)
