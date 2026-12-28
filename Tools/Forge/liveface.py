"""Study facial controls on the original front take, using the rig's camera solve.

These views are much smaller than a dedicated facial take. Do not guess
a pose through occlusions. Retain both raw measurements and confidence.
"""
from pathlib import Path
import argparse,copy,json
import numpy as np
import cv2
from scipy.ndimage import gaussian_filter1d
import faceview,actionface,facesolve,studio,expression_rig,muscles,acting

def camera(data):
    a=data.actor
    state=copy.copy(data)
    state.axes=studio.camera(0.)
    with np.load(data.home/'sockets.npz') as eyes:
        cloud=np.stack([eyes['pts'+str(i)][::3,::3].reshape(-1,3)+a.at('head') for i in (0,1)])
    centers=cloud.mean(1)
    mid=centers.mean(0)
    span=np.linalg.norm((centers@state.axes)[0,:2]-(centers@state.axes)[1,:2])
    tall=any(f.get('external') for f in data.features)
    state.step=span/(49. if tall else 72. if data.dog else 82.)
    state.dim=np.array([344,296])
    state.mid=mid-state.axes[:,1]*state.step*(49. if tall else 15. if data.dog else -18.)
    screen=state.project(cloud)[:,:,:2]
    state.eyes=np.hstack([screen.min(1),screen.max(1)])
    state.anchors=screen.mean(1)
    state.gap=span/state.step
    state.pivot=state.anchors.mean(0)
    return state

def reframe(movie,state,views):
    center=views[:,:,:,2]
    d=center[:,1]-center[:,0]
    span=np.linalg.norm(d,axis=1)
    e=d/(span[:,None]+1.e-7)
    norm=state.anchors[1]-state.anchors[0]
    norm/=np.linalg.norm(norm)
    c=e@norm
    s=e[:,1]*norm[0]-e[:,0]*norm[1]
    scale=state.gap/np.clip(span,.87*span[0],1.11*span[0])
    for i,img in enumerate(facesolve.film(movie)):
        r=scale[i]*np.array([[c[i],s[i]],[-s[i],c[i]]])
        A=np.column_stack([r,state.pivot-r@center[i].mean(0)])
        yield cv2.warpAffine(img,A,tuple(state.dim),flags=cv2.INTER_CUBIC)

def study(data,source,layout,key):
    file=source/'films'/(key+'.mp4')
    views,rating,timeline=actionface.cameras(data.actor,data.home,layout,source/'clips'/key)
    lens=None
    ref=camera(data)
    rows=[]
    frames=[]
    for i,frame in enumerate(reframe(file,ref,views)):
        if lens is None:lens=facesolve.Lens(ref,frame)
        if rating[i]<.093:
            result=(np.zeros(lens.n),np.zeros(lens.n),np.zeros(6),0.,50.)
        else:result=lens.fit(frame)
        rows.append(result)
        frames.append(frame)
    raw,local,head,rigid,residual=map(np.array,zip(*rows))
    nominal=local*rating[:,None]
    strong=nominal*muscles.smooth((rigid[:,None]-.103)/.26)
    fix=strong*muscles.smooth((.209-np.linalg.norm(head[:,4:6],axis=1)[:,None]*.2)/.091)
    scaled=raw/lens.limit
    q=fix*muscles.smooth((3.54-abs(scaled))/1.63)
    signal=facesolve.clean(raw,q,lens.limit)
    target=data.home/'actions'
    target.mkdir(exist_ok=True,parents=True)
    np.savez_compressed(target/(key+'.npz'),measured=raw,quality=q,camera=head,curve=signal,timeline=timeline,
            rating=rating,rigid=rigid,local=local,residual=residual,names=np.asarray(lens.names,dtype='<U16'))
    summary=dict(source=acting.digest(file),names=lens.names,readable=(q>.43).mean(0).round(3).tolist(),
                 quality=q.mean(0).round(3).tolist(),peak=np.degrees(abs(signal).max(0)).round(3).tolist())
    faceview.write(target/(key+'.json'),summary)
    panel=[]
    for k in range(lens.n):
        low=np.argmin(signal[:,k])
        high=np.argmax(signal[:,k])
        chosen=[0,low,high] if abs(signal[:,k]).max()>.0001 else [0,np.argmax(q[:,k]),np.argmax(abs(raw[:,k]))]
        crops=[]
        for n in chosen:
            crop=frames[n].copy()
            cv2.putText(crop,'%s %d  %.2f deg   %.2f'%(lens.names[k],n,np.degrees(signal[n,k]),q[n,k]),
                        (11,279),cv2.FONT_HERSHEY_DUPLEX,.54,(172,255,168),1,cv2.LINE_AA)
            crops.append(crop)
        panel.append(np.hstack(crops))
    panel=np.vstack(panel)
    plot=np.zeros((160,panel.shape[1],3),'u1')+38
    for color,z in zip([(167,220,55),(51,157,251),(251,174,76)],(signal/lens.limit).T):
        pts=np.stack([np.linspace(0,len(plot[0])-1,len(z)),80.-75.*z],1)
        cv2.polylines(plot,[np.rint(pts).astype('i')],False,color,2,cv2.LINE_AA)
    cv2.imwrite(str(target/(key+'.jpg')),np.vstack([panel,plot]))
    print(data.home.name,key,summary['readable'],summary['peak'],flush=True)

def main(key,shots):
    home=Path('Expressions')/key
    a=faceview.actor(key)
    role=a.key+('_meshy' if a.folder.parent.name=='Meshy' else '')
    source=a.folder.parents[2]
    layout=acting.read(source/'assets'/role/'creature.json')['layout']
    data=muscles.Portrait(a,home)
    if not data.features:return
    expression_rig.rig(data,data.features)
    for shot in shots:study(data,source/'runs'/role,layout,shot)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('keys',nargs='+')
    p.add_argument('--shots',nargs='+',default=['idle','win'])
    args=p.parse_args()
    cv2.setNumThreads(3)
    for key in args.keys:main(key,args.shots)
