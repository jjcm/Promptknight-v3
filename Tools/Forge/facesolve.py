"""Recover small rigid head motion and bone angles from a Sabin portrait.

A sample sees all bones beneath the first triangle along its camera ray.
Fit optical motion against those projected 3D skinning derivatives. A joint
solve keeps camera shake, skull tilt and nonskeletal detail out of the jaw.
"""
from pathlib import Path
import argparse,json
import cv2,numpy as np
from scipy.ndimage import gaussian_filter1d as gauss
from scipy.spatial.transform import Rotation
import studio,faceview,muscles,expression_rig,acting

class Lens:
    def __init__(self,data,ref=None):
        self.view=data
        self.names=[f['name'] for f in data.features]
        self.limit=np.array([f['limit'] for f in data.features])
        self.ref=ref if ref is not None else data.image
        a=data.actor
        m=a.surface()
        size=data.dim.astype(int)
        vx=m['v'].astype(float)
        render=lambda rgb:studio.project(m,*size,data.axes,data.step,size[1]*.5,data.mid,
                       paint=np.column_stack((rgb,np.ones(len(vx)))),flat=True)
        self.n=len(data.features)
        head=(((m['joints']==data.head)|np.isin(m['joints'],[a.index[x] for x in self.names]))*m['weights']).sum(1)
        surface,depth=render(np.broadcast_to(head[:,None]*255,(len(vx),3)))
        visible=(surface[:,:,0]>=183)
        weight=visible.copy()
        for l,t,r,b in data.eyes:
            # A blinking lid has large optical displacement but is independent
            # of the brow, jaw or orientation of the underlying skull.
            dx,dy=.125*(r-l),.19*(b-t)
            cv2.rectangle(weight.view('u1'),(round(l-dx),round(t-dy)),(round(r+dx),round(b+dy)),0,-1)
        self.base=cv2.cvtColor(self.ref,cv2.COLOR_BGR2GRAY)
        h,w=self.base.shape
        # Encourage uniform coverage even on stylized feature-poor faces.
        pts=cv2.goodFeaturesToTrack(self.base,1400,.00019,5,mask=weight.astype('u1'),blockSize=5)
        if pts is None or len(pts)<14:raise ValueError('Too little face contrast')
        yy,xx=np.mgrid[3:h:8,3:w:8]
        variance=cv2.cornerMinEigenVal(self.base,15)
        grid=weight[yy,xx]&(variance[yy,xx]>.00006)
        sparse=np.vstack((pts[:,0],np.column_stack((xx[grid],yy[grid]))))
        xy=np.unique(sparse.astype('i'),axis=0)
        self.xy=xy.astype('f').reshape(-1,1,2)
        x,y=xy.T
        z=depth[y,x]
        face=np.column_stack([xy-data.dim*.5,z/data.step])
        self.site=face
        self.center=np.median(face,0)
        # Unknowns are measured in units of plausible motion. The Jacobian
        # describes 2D displacement in pixels per unit for every sample.
        jaw=[]
        focus=[]
        for f in data.features:
            reach=np.cross(f['axis'],vx-f['center'])
            d=(reach@data.axes[:,:2])/data.step*f['limit']
            skin=((m['joints']==a.index[f['name']])*m['weights']).sum(1)
            delta=d*skin[:,None]
            maximum=max(.01,np.max(abs(delta))*1.015)
            color=np.column_stack((127.5+delta*(126./maximum),255.*skin))
            encoded,_=render(color)
            # Rasterization floors u8. Centering the encoding on 127.5
            # makes a vertex with zero velocity decode exactly to zero.
            direction=(encoded[y,x,:2].astype('d')-127.)*(maximum/126.)
            strength=encoded[y,x,2].astype('d')/255.
            direction[strength<.012]=0.
            jaw.append(direction)
            focus.append(strength)
        self.F=np.array(focus).T
        self.J=np.stack(jaw,axis=2)
        self.divisor=float(data.gap)
        self.modes=self.model()
        self.power=np.sum(self.J**2,axis=1)
        self.tot=self.power.sum(0).clip(1.,None)
        self.opt=dict(winSize=(25,25),maxLevel=3,criteria=(cv2.TERM_CRITERIA_EPS|cv2.TERM_CRITERIA_COUNT,23,.017))

    def model(self):
        x,y,z=(self.site-self.center).T
        a=np.full(len(x),self.divisor*.13)
        b=a*0.
        return np.stack([np.column_stack(q) for q in [
            (a,b),(b,a),(x*.095,y*.095),(-y*.16,x*.16),
            (z*.2,b),(b,z*.2)
        ]]+[k for k in self.J.transpose(2,0,1)],2)

    def fit(self,img):
        target=cv2.cvtColor(img,cv2.COLOR_BGR2GRAY)
        f,good,e=cv2.calcOpticalFlowPyrLK(self.base,target,self.xy,None,**self.opt)
        back,ok,r=cv2.calcOpticalFlowPyrLK(target,self.base,f,None,**self.opt)
        fresh=np.linalg.norm(self.xy-back,axis=2).ravel()
        shift=(f-self.xy)[:,0].astype(float)
        clean=np.isfinite(shift).all(1)&(good.ravel()>0)&(ok.ravel()>0)&(fresh<3.3)&(e.ravel()<32.)&(e.ravel()>=0.)
        shift[~clean]=0.
        # Lucas-Kanade leaves errors undefined for points that were lost.
        errors=np.where(clean,e.ravel(),0.).astype(float)
        roundtrip=np.where(clean,fresh,0.).astype(float)
        weight=clean.astype(float)/((1.+(roundtrip/1.6)**2)*(1.+(errors/16.)**2))
        # First solve the gross flow, then reduce the influence of highlights,
        # nonrigid fringes, the edges of the cheeks and the eyes.
        w=weight.copy()
        basis=self.modes.reshape(-1,6+self.n)
        regular=np.r_[np.full(6,2.),np.full(self.n,8.)]
        for scale in (11.,6.,3.5,2.4,2.,1.82):
            weighted=basis.T*np.repeat(w,2)[None,:]
            q=np.linalg.solve(weighted@basis+np.diag(regular),weighted@shift.ravel())
            error=np.linalg.norm(shift-self.modes@q,axis=1)
            # Give small expressive groups a robust loss relative to their
            # visible motion. A larger mouth motion must not be discarded.
            delta=scale+.095*np.linalg.norm(self.J@q[6:],axis=1)
            w=weight/(1.+(error/delta)**2)
        rate=np.sum(self.power*w[:,None],0)/self.tot
        pixels=np.sum((self.F>.23)*clean[:,None],0)
        quality=np.minimum(1.,np.minimum(rate/.36,pixels/13.))
        quality*=min(1.,np.sum(w)/(.24*len(w)))
        if abs(q[2])>2.14 or np.linalg.norm(q[3:6])>2.:quality*=.25
        return q[6:]*self.limit,quality,q[:6],float(np.sum(w)/len(w)),float(np.median(error[clean])) if clean.any() else 100.

def clean(values,quality,limit):
    filtered=np.zeros_like(values,dtype=float)
    for i,channel in enumerate(values.T):
        support=quality[:,i]
        available=support>.169
        if available.mean()<.28 or np.sum(support>.45)<8:continue
        t=np.arange(len(channel))
        s=np.interp(t,t[available],channel[available])
        check=gauss(s,.83,mode='nearest')
        trust=support*muscles.smooth((.58-abs(s-check)/limit[i])/.36)
        # Ignore spans without an identifiable control. Taper to the
        # photographed pose on either side of a long occlusion.
        trust=np.where(available,trust,0.)
        norm=gauss(trust,1.12,mode='nearest')
        value=gauss(trust*s,1.12,mode='nearest')/np.maximum(.015,norm)
        value*=muscles.smooth(norm/.331)
        value=gauss(value,.798,mode='nearest')
        if np.quantile(abs(value),.93)<.039*limit[i]:continue
        value=limit[i]*np.tanh(value/limit[i])
        filtered[:,i]=value*muscles.smooth(np.minimum(t,t[::-1])/7.)
    return filtered

def film(path):
    source=cv2.VideoCapture(str(path))
    try:
        if abs(source.get(cv2.CAP_PROP_FPS)-24.)>.01:raise ValueError('Unrecognized acting camera')
        while True:
            ok,img=source.read()
            if not ok:break
            yield img
    finally:source.release()

def solve(key,shared=False):
    home=Path('Expressions')/key
    role='eyes_'+key if shared else key
    folder=(Path('.') if shared else Path('Expressions'))/'runs'/role
    reference=folder/'ref'/'acting.png'
    digest=acting.digest(reference)
    if digest!=acting.digest(home/'acting.png'):raise ValueError('Wrong acting camera')
    data=muscles.Portrait(faceview.actor(key),home)
    if not data.features:
        print(key,'skipped',flush=True)
        return
    expression_rig.rig(data,data.features)
    lens=Lens(data)
    report=dict(ref=digest,marks=acting.digest(home/'marks.json'),features=[data.describe(f) for f in data.features],records={})
    values=dict(names=np.asarray(lens.names,dtype='<U16'))
    for label in ('breath','cheer'):
        meta=acting.read(folder/'films'/(label+'.json'))
        cue=acting.read(folder/'cues'/(label+'.json'))
        if not (all(meta[k]==cue[k] for k in ('role','action','ref','prompt','seed','frames'))
                and meta['role']==role and meta['action']==label and meta['frames']==124):raise ValueError('Missing facial record')
        movie=folder/'films'/(label+'.mp4')
        from portrait_act import Shot
        shot=Shot(data,list(film(movie)))
        rows=[lens.fit(frame) for frame in shot.stable]
        if len(rows)!=124:raise ValueError('Incomplete portrait take')
        raw,support,head,quality,dev=map(np.array,zip(*rows))
        signal=shot.integrate(clean(raw,support,lens.limit))
        for channel,curve in shot.curves.items():values[channel+'_'+label]=curve
        result=dict(digest=acting.digest(movie),seed=cue['seed'],frames=len(rows),coverage=round(float(np.mean(quality)),3),
                    residual_px=round(float(np.median(dev)),4),quality=support.mean(0).round(3).tolist(),
                    peak_degrees=np.degrees(abs(signal).max(0)).round(3).tolist())
        if shot.info:result['projection']=shot.info
        report['records'][label]=result
        values[label]=signal
        np.savez_compressed(home/(label+'.fit.npz'),quality=support,signals=raw,clean=signal,camera=head,residuals=dev)
        print(key,label,str(result)[110:],flush=True)
    np.savez_compressed(home/'acting.npz',**values)
    faceview.write(home/'facial.json',report)

def mouth(key):
    """Add lip controls to an older, already solved camera without
    changing its slate, lens fit, brow tracks, edit or soundless footage.
    """
    from provenance import require
    import human_read,ocular
    home=Path('Expressions')/key
    original=acting.read(home/'facial.json')
    folder=Path('runs')/('eyes_'+key)
    require(acting.digest(home/'acting.png')==original['ref']==acting.digest(folder/'ref'/'acting.png'),
            'Changed mouth camera')
    require(acting.digest(home/'marks.json')==original['marks'],'Changed feature marks')
    data=muscles.Portrait(faceview.actor(key),home)
    with np.load(home/'acting.npz',allow_pickle=False) as archive:values=dict(archive)
    require(data.tag=='human' and [f['name'] for f in data.features]==values['names'].tolist(),
            'Incompatible mouth camera')
    for label,record in original['records'].items():
        movie=folder/'films'/(label+'.mp4')
        require(acting.digest(movie)==record['digest'],'Changed portrait footage')
        frames=list(film(movie))
        require(len(frames)==record['frames']==124,'Incomplete mouth camera')
        performance,summary=human_read.measure(data,frames)
        if summary:
            values['smile_'+label]=performance
            record.setdefault('projection',{})['smile']=summary
            print(label,summary,flush=True)
        else:
            values.pop('smile_'+label,None)
            record.get('projection',{}).pop('smile',None)
    np.savez_compressed(home/'acting.npz',**values)
    faceview.write(home/'facial.json',original)
    ocular.relight(home)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('keys',nargs='+')
    p.add_argument('--shared',action='store_true')
    p.add_argument('--mouth',action='store_true')
    args=p.parse_args()
    cv2.setNumThreads(3)
    for key in args.keys:
        if args.mouth:mouth(key)
        else:solve(key,args.shared)
