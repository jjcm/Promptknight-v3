"""Measure expressive closures from action cameras and align to the exact edit.

Solve positions from the fitted skull in the two-lens calibration. The eye
aperture is measured on the original front film, so use the fitted camera
delay curve when returning to edited body frames. No body or rig time is
changed, including across slow motion or jump cuts.
"""
from pathlib import Path
import argparse,json
import cv2,numpy as np
from scipy import ndimage as ndi
from scipy.interpolate import PchipInterpolator
import studio,faceview,readface as look

def cameras(a,expr,layout,base):
    info=np.load(expr/'sockets.npz')
    with np.load(base/'det.npz') as det:cal=cv2.invertAffineTransform(det['calib'])
    tag=a.index['head']
    with np.load(base/'fit.npz') as fit:
        R=fit['rotations'][:,tag]
        pos=fit['positions'][:,tag]
        timeline=fit['timeline']
        zoom=fit['zoom']
        if 'framing' in fit:
            zoom=zoom*fit['framing'][:,0]
            drift=fit['framing'][:,1]
        else:drift=np.zeros(len(pos))
    # The output bind can have a more precise collar. Recover the equivalent
    # local origin of this skull in its original performance calibration.
    old=a.folder/'capture.json'
    delta=a.p[tag]-np.array(look.read(old)['rest'][tag]) if old.exists() else np.zeros(3)
    frames=len(pos)
    def front(q):
        z=q.reshape(frames,-1)
        mapped=np.stack([np.interp(np.arange(frames),timeline,row) for row in z.T],1)
        return mapped.reshape(q.shape)
    axis=studio.camera(0)[:,:2]
    def project(v):
        P=pos[:,None,:]+(v.reshape(-1,3)+delta)@R.transpose(0,2,1)
        scene=P@axis/(layout['M_PER_PX']*100)*zoom[:,None,None]+[layout['W_FRONT']*.5,layout['GROUND_V']]
        scene[:,:,1]+=drift[:,None]
        return front(scene@cal[:,:2].T+cal[:,2])
    shots=[project(info['pts'+str(k)][::3,::3]) for k in range(2)]
    centers=np.stack([q.mean(1) for q in shots],axis=1)
    directions=centers[:,1]-centers[:,0]
    size=np.linalg.norm(directions,axis=1)
    X=directions/np.maximum(.1,size[:,None])
    Y=np.column_stack([-X[:,1],X[:,0]])
    lens=np.stack([X,Y],axis=2)
    axes=[];rating=[]
    for k,q in enumerate(shots):
        projection=(q-centers[:,k,None])@lens
        span=np.ptp(projection,axis=1)
        extent=span[0]
        # Limit perspective foreshortening. An eye turning out of sight is
        # not evidence of a blink.
        depth=front(R@info['forward'+str(k)])[:,0]
        ratio=np.clip(1.+.7*(span/(.001+extent)-1.),.75,1.29)
        rating.append(look.smooth((depth-.32)/.36)*look.smooth((span[:,0]-3.4)/4.5))
        axes.append(np.concatenate([lens*(ratio*extent)[:,None,:],centers[:,k,:,None]],axis=2))
    quality=np.minimum(*rating)*look.smooth((size/(size[0]+.001)-.34)/.29)
    return np.stack(axes,1),quality,timeline

def windows(path,views,panels=None):
    video=cv2.VideoCapture(str(path))
    try:
        if abs(video.get(cv2.CAP_PROP_FPS)-24.)>.01:raise ValueError('Bad film rate')
        for t in range(len(views)):
            ok,image=video.read()
            if not ok:raise ValueError('Incomplete action shot')
            if panels is not None:
                centers=views[t,:,:,2]
                mid=centers.mean(0)
                radius=np.clip(np.linalg.norm(centers[1]-centers[0]),18.,277.)
                ratio=104./radius
                M=np.column_stack((np.eye(2)*ratio,np.array([146.,114.])-ratio*mid))
                panels.append(cv2.warpAffine(image,M,(292,243),flags=cv2.INTER_CUBIC))
            yield [look.tile(image,[-.5,-.5,.5,.5],A) for A in views[t]]
    finally:video.release()

def reference(tile):
    """Two small colour palettes separate the iris from the eyelid."""
    c=look.lab(tile)
    pupil=look.radius<.29
    face=(look.radius>.574)&(look.radius<.855)&(np.abs(look.u)<.45)
    pos=look.clusters(c[pupil])
    neg=look.clusters(c[face])
    sample=np.median(c[pupil],axis=0)
    contrast=np.percentile(look.distance(c,neg)[pupil],62)
    dark=np.quantile(c[pupil,0],.24)
    bright=np.quantile(c[face,0],.64)
    gate=min(dark+57.,dark+.532*(bright-dark))
    return pos,neg,contrast,gate,(bright-dark)

def observe(model,tile):
    c=look.lab(tile)
    a,b,_,gate,separation=model
    iris=look.distance(c,a)
    skin=look.distance(c,b)
    vote=look.smooth((skin-iris+4.)/26.)*look.smooth((61.-iris)/35.)
    if separation>37. and gate<127.:
        shade=look.smooth((gate+12.-c[:,:,0])/22.)
        # A palette can contain the brightly lit rim of an eye. Its
        # disappearance is meaningful only when the dark centre also goes.
        vote=.22*vote+.78*shade
    # Search a small ellipse for the largest *contiguous* aperture. Blink
    # creases, eyebrows and scattered dark pixels cannot fill a pupil.
    opening=cv2.erode(vote,cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(7,7)))
    q=cv2.GaussianBlur(opening,(0,0),6.32)
    penalty=.092*(look.v**2+.6*look.u**2)
    inside=(np.abs(look.v)<.466)&(np.abs(look.u)<.437)
    ind=np.unravel_index(np.argmax(np.where(inside,q-penalty,-1)),q.shape)
    mass=cv2.boxFilter(vote,-1,(29,25))[ind]
    return float(.69*q[ind]+.31*mass),np.array([look.u[ind],look.v[ind]])

def study(a,home,base,layout,shot):
    views,quality,timeline=cameras(a,home,layout,base/'clips'/shot)
    path=base/'films'/(shot+'.mp4')
    panels=[]
    stack=list(windows(path,views,panels))
    models=[reference(tile) for tile in stack[0]]
    rows=[[observe(model,tile) for model,tile in zip(models,item)] for item in stack]
    field=np.asarray([[entry[0] for entry in row] for row in rows])
    offset=np.asarray([[entry[1] for entry in row] for row in rows])
    support=np.stack([look.normalize(q) for q in field.T],1)
    contrast=np.array([model[2] for model in models])
    curve,events=select(support,quality,contrast)
    return curve,events,dict(panels=panels,timeline=timeline,support=support,locations=offset,contrast=contrast,
                             quality=quality,frames=np.asarray(stack),raw=field)

def select(support,quality,contrast):
    close=np.zeros(len(support))
    if min(contrast)<20.:return close,[]
    covered=1.-support
    shared=covered.min(1)*.61+covered.mean(1)*.39
    strength=ndi.gaussian_filter1d(shared,.48,mode='nearest')
    regions,n=ndi.label(strength>.28)
    events=[]
    for tag in range(1,n+1):
        k=np.flatnonzero(regions==tag)
        first,last=k[0],k[-1]
        if first<1 or last>len(close)-2 or not 1<len(k)<76:continue
        peak=k[np.argmax(strength[k])]
        if covered[peak].min()<.426 or strength[peak]<.461:continue
        if strength[peak]<.67 and (len(k)<4 or len(k)>19 or np.mean(abs(np.diff(covered[k],axis=1)))>.156):continue
        if np.mean(quality[k])<.39 or np.mean(abs(np.diff(covered[k],axis=1)))>.27:continue
        start,end=max(0,first-3),min(len(close),last+4)
        if np.mean(shared[start:first])>.26 or np.mean(shared[last+1:end])>.26:continue
        sample=np.arange(start,end)
        profile=np.clip((strength[sample]-.108)/max(.58,strength[peak]*.83-.108),0.,1.)
        profile[[0,-1]]=0.
        profile*=min(1.,strength[peak]/.783)
        close[sample]=np.maximum(close[sample],profile)
        events.append(dict(start=int(first),end=int(last),peak=int(peak),amount=round(float(profile.max()),4),loss=round(float(strength[peak]),4),quality=round(float(quality[k].mean()),4)))
    return close,events

def record(home,shot,panels,curve,events,signals,base):
    folder=home/'evidence'
    folder.mkdir(exist_ok=True)
    for e in events:
        # Ask only about stills from the observed event. Include its actual
        # pre-event frame so the reader can recognize unusual anatomy.
        start,end=e['start'],e['end']
        def sharp(i):
            gray=look.gray(panels[i])
            focus=cv2.Laplacian(gray,cv2.CV_32F).var()
            return focus**.5*min(1.,curve[i]/max(.03,.87*e['amount']))
        mid=(start+end)//2
        left=max(range(start,max(mid,start+1)),key=sharp)
        right=max(range(min(mid+1,end),end+1),key=sharp)
        t=[0,left,e['peak'],right]
        quad=np.vstack([np.hstack([panels[i] for i in row]) for row in [t[:2],t[2:]]])
        name=shot+'_'+str(e['peak'])+'.jpg'
        assert cv2.imwrite(str(folder/name),quad,[cv2.IMWRITE_JPEG_QUALITY,96])
        e.update(view=name,sample=t)
    src=look.sha(base/'films'/(shot+'.mp4'))
    faceview.write(folder/(shot+'.json'),dict(events=events,source=src,shot=shot))
    np.savez_compressed(folder/(shot+'.npz'),curve=curve,**signals)

def test(key,shot):
    a=faceview.actor(key)
    role=a.key+('_meshy' if a.folder.parent.name=='Meshy' else '')
    home=Path('Expressions')/key
    root=a.folder.parents[2]
    base=root/'runs'/role
    layout=look.read(root/'assets'/role/'creature.json')['layout']
    curve,events,signals=study(a,home,base,layout,shot)
    out=home/('action_'+shot)
    thumbnails=signals.pop('frames')
    panels=signals.pop('panels')
    record(home,shot,panels,curve,events,signals,base)
    look.chart(out.with_suffix('.jpg'),([np.hstack(z) for z in thumbnails],0,signals['quality'],
                 [(1.-s)[:,None] for s in signals['support'].T]),curve[:,None],events)
    print(key,shot,signals['contrast'].round(1),np.round(signals['quality'].mean(),2),
          [(e['start'],e['end']) for e in events],flush=True)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('keys',nargs='+')
    parser.add_argument('--clips',nargs='+',default=['idle','win'])
    args=parser.parse_args()
    for key in args.keys:
        for shot in args.clips:test(key,shot)
