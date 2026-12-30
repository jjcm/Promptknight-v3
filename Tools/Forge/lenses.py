"""Calibrated two-view observations. Keep measurements, edits and solver inputs separate.

A video model can change phase independently in the two halves. The profile view is
the clock. Re-time the front centroids monotonically according to vertical motion.
Hinges that coincide in one view should not swap labels on the following stride.
"""
import json
from pathlib import Path
import numpy as np
from scipy.ndimage import gaussian_filter1d, median_filter
from scipy.interpolate import PchipInterpolator
import pose,camera

def read(p):return json.loads(Path(p).read_text())

def smooth(x,sigma=.7,axis=0):
    return gaussian_filter1d(x,sigma,axis=axis,mode='nearest') if sigma>0 else x.copy()

def weight(c):
    return np.clip((c-.095)/.68,.012,1.)**1.65

def confmean(x,w,axis=-1):
    return (x*w).sum(axis=axis)/np.maximum(w.sum(axis=axis),1.e-8)

def soft(x,cut=12):
    return (np.hypot(x,cut)-cut)

def sweep_constraint(f,s,mf,ms,actor,names):
    """Compare possible pairs of frames using the actual spine lengths.

    A slither can travel entirely in the horizontal plane. Uniform ground
    height gives a vertical time aligner no phase information. The two
    views together still have to describe the same set of rigid links.
    Long chords suppress joint jitter. Their targets use the median over
    the take to avoid mistaking the curvature of a coil for a lag.
    """
    chain=['pelvis']+['tail'+str(i) for i in range(13)]
    ids=[names.index(k) for k in chain]
    def clean(x,w):
        w=w[:,ids].copy()
        z=x[:,ids].copy()
        # Outliers must not contaminate adjacent high-confidence frames.
        amp=np.minimum(w,np.clip(1.-abs(z-median_filter(z,(3,1),mode='nearest'))/58.,0.,1.))
        return smooth(z*amp,.72)/np.maximum(smooth(amp,.72),1e-5)
    side=clean(s[:,:,0],ms)
    rise=clean(s[:,:,1],ms)
    front=clean(f[:,:,0],mf)
    ws=ms[:,ids]
    wf=mf[:,ids]
    cost=[]
    for span in (1,2,3):
        diff=lambda q:q[:,span:]-q[:,:-span]
        du=diff(side)**2+diff(rise)**2
        dv=diff(front)**2
        length=np.sqrt(du[:,None,:]+dv[None,:,:])
        expected=np.median(np.sqrt(du+dv),axis=0)
        w=(ws[:,span:]*ws[:,:-span])[:,None]*(wf[:,span:]*wf[:,:-span])[None,:,:]
        cost.append(confmean(soft(length-expected,3.1),w))
    return np.mean(cost,axis=0)

def warp(f,s,fc,sc,actor,names):
    # Time warps are bounded and penalized. An unconstrained match tends to lock
    # an occluded boot for half a second, then skip an entire swing.
    N=len(f)
    mf=weight(fc);ms=weight(sc)
    anchor=['pelvis','head','chest','waist','neck']
    importance=np.array([1.44 if n in anchor else .45 if n.startswith(('toe','tail','palm')) else 1. for n in names])
    lowpass=lambda x:smooth(median_filter(x,(3,1),mode='nearest'),.52)
    yf=lowpass(f[:,:,1])
    ys=lowpass(s[:,:,1])
    dy=ys[:,None,:]-yf[None,:,:]
    dc=ms[:,None]*mf[None]*importance
    D=confmean(soft(dy,8),dc)
    if actor.kind=='serpent':D+=2.64*sweep_constraint(f,s,mf,ms,actor,names)
    n=np.arange(N)
    rw=n[:,None]-n[None,:]
    D+=.065*np.abs(rw)+.049*rw**2
    D=np.minimum(D,64.)
    loss=np.full_like(D,1.e8)
    links=np.zeros_like(D,dtype=np.int32)
    # (side, front) steps. A two-step transition limits local time stretch to 2:1.
    loss[0,0]=D[0,0]
    for i in range(1,N):
        for j in range(max(1,i-12),min(N,i+13)):
            opts=[loss[i-1,j-1],
                  loss[i-2,j-1]+D[i-1,j]*.5+D[i-1,j-1]*.5+1.2 if i>1 else 1.e10,
                  loss[i-1,j-2]+1.2 if j>1 else 1.e10]
            k=min(range(3),key=opts.__getitem__)
            loss[i,j]=opts[k]+D[i,j]
            links[i,j]=k
    i=j=N-1
    path=[]
    while i>0 and j>0:
        path.append([i,j])
        k=links[i,j]
        i-=1+(k==1)
        j-=1+(k==2)
    x,y=np.array([[0,0]]+path[::-1]).T
    dt=PchipInterpolator(x,y)(n)-n
    dt=smooth(dt,.86)
    dt[0]=dt[-1]=0.
    return n+dt

def interpolate(values,t):
    return PchipInterpolator(np.arange(len(values)),values,axis=0)(t)

def magnification(a,keys,f,s,mpp):
    """Undo coherent camera-scale drift in a take. Where body lengths disagree,
    hold the original calibration instead of following a single moving limb."""
    if a.kind not in ('quadruped','biped','crawler'):return np.ones(len(f))
    cloud=np.stack((s[:,:,0],-f[:,:,0],-.5*(s[:,:,1]+f[:,:,1])),axis=-1)*mpp
    spans=[('pelvis','waist'),('waist','chest'),('chest','pelvis'),('pelvis','neck'),
           ('hipL','shoulderL'),('hipR','shoulderR'),('shoulderL','shoulderR'),('chest','head')]
    if a.kind=='quadruped':spans += [('earR','earL'),('head','neck')]
    if a.kind=='crawler':
        spans+=[('chest','abdomen'),('pelvis','abdomen')]
        spans+=[(f'coxa{j}R',f'coxa{j}L') for j in range(a.aux['pairs'])]
    ratios=[]
    for l,r in spans:
        if l in keys and r in keys:
            length=np.linalg.norm(cloud[:,keys.index(l)]-cloud[:,keys.index(r)],axis=1)
            ratios.append(length/max(.01,np.linalg.norm(a.at(l)-a.at(r))))
    ratios=smooth(np.stack(ratios,axis=1),1.33)
    typical=np.median(ratios,axis=1)
    evidence=np.quantile(ratios,.32,axis=1)
    amount=pose.ease((evidence-1.036)/.068)*pose.ease((smooth(typical,4.57)-1.048)/.051)
    zoom=1.+smooth(np.clip(typical-1.,0,.47)*amount,1.26)
    zoom[0]=1.
    return zoom

def remove_swaps(p,c,l0,l1,k0,k1,expected,front=False):
    """A two-state shortest path through the detected pair. Penalize impossible
    projected lengths, identity changes at high confidence, and acceleration.
    No exchanges across bones or within the self-symmetric radial rig.
    """
    T=len(c)
    k=[k0,k1]
    start=p[:,[l0,l1]]
    pts=np.stack([p[:,k],p[:,k[::-1]]],1)
    conf=c[:,k]
    length=np.linalg.norm(pts-start[:,None],axis=3)
    excess=np.maximum(length-expected*1.05,0)
    cost=np.sum(soft(excess)*.98,axis=-1)
    if not front:
        cost+=np.sum(soft(np.maximum(expected*.68-length,0))*.21,axis=-1)
    cost[:,1]+=16.+conf.sum(1)*8
    best=np.full((T,2,2),1e12)
    best[0,0,0]=0
    prev=np.zeros_like(best,dtype=np.int32)
    acc=pts[2:,:,None,None]-2*pts[1:-1,None,:,None]+pts[:-2,None,None,:]
    acc=np.sum(soft(np.linalg.norm(acc,axis=-1),19),axis=-1)
    vel=np.sum(soft(np.linalg.norm(pts[1:,:,None]-pts[:-1,None,:],axis=-1),25),axis=-1)
    for t in range(1,T):
        a=0.22*acc[t-2] if t>=2 else 0.
        B=best[t-1][None,:,:]+a
        best[t]=cost[t,:,None]+B.min(-1)+.114*vel[t-1]+np.array([[0,4],[4,0]])
        prev[t]=B.argmin(-1)
    b,a=np.unravel_index(best[-1].argmin(),(2,2))
    path=np.zeros(T,dtype=bool)
    for t in range(T-1,0,-1):
        path[t]=b
        b,a=a,prev[t,b,a]
    if path.any():
        p[path,k0],p[path,k1]=p[path,k1].copy(),p[path,k0].copy()
        c[path,k0],c[path,k1]=c[path,k1].copy(),c[path,k0].copy()
    return int(path.sum())

def attenuate(actor,cfg,names,uv,cf,px):
    """Use projected lengths, acceleration and peak score to flag occlusions."""
    out=weight(cf)
    d=np.linalg.norm(uv[1:-1]*2-uv[2:]-uv[:-2],axis=-1)
    out[1:-1]*=1./(1.+(d/54.)**3)
    swaps=0
    if actor.kind in ['biped','quadruped','crawler']:
        chains=([['hip','knee','ankle','toe'],['shoulder','elbow','wrist','palm']]
                if actor.kind=='biped' else
                [['hip','knee','hock','back'],['shoulder','elbow','carpal','front']])
        if actor.kind=='crawler':
            chains=[[k+str(j) for k in ('coxa','knee','pad')] for j in range(actor.aux['pairs'])]
        for chain in chains:
            for a,b in zip(chain,chain[1:]):
                for label in ['L','R']:
                    j,k=[names.index(item+label) for item in (a,b)]
                    length=actor.length(b+label)/px
                    span=np.linalg.norm(uv[:,j]-uv[:,k],axis=1)
                    bad=np.maximum(span-length*1.1,0.)
                    out[:,k]/=1.+(bad/(.2*length+8))**2
                    out[:,j]/=1.+(bad/(.31*length+16))**2
    return np.maximum(.004,out)

def reference_prop(name):
    """Identity of the object in the filming reference, independent of the set."""
    if name in ('ref.png','ruled.png'):return -1
    if name in ('mallet.png','mallet_side.png','mallet_arc.png'):return 0
    if not name.endswith('.png'):raise ValueError("Expected a PNG reference")
    return pose.WEAPONS.index(name[:-4])


class Capture:
    def __init__(self,role,take,pilot=False):
        home=Path('runs')/role
        self.home=home
        self.src=home/('pilot' if pilot else 'clips')/take
        self.movie=home/'films'/(take+'.mp4')
        self.cfg=cfg=read(Path('assets')/role/'creature.json')
        self.actor=a=pose.Actor(cfg['bind'])
        self.layout=L=cfg['layout']
        self.mpp=mpp=100*L['M_PER_PX']
        self.cue=cue=read(home/'cues'/(take+'.json'))
        self.role=role
        self.name=take
        self.action=cue['action']
        self.gun=reference_prop(cue['ref'])
        recorded=(home/'ref'/cue['ref']).with_suffix('.npz')
        if recorded.exists():
            import review
            with np.load(recorded,allow_pickle=False) as data:
                self.ref=review.get(a,data,0)
                if 'prop_front' in data or 'prop_side' in data:
                    self.prop_masks=(data['prop_front'],data['prop_side'])
                    for mask,w in zip(self.prop_masks,[L['W_FRONT'],L['W_SIDE']]):
                        if mask.shape!=(720,w) or mask.dtype!=np.uint8:
                            raise ValueError('Wrong recorded weapon mask')
            if self.ref.weaponId!=self.gun or self.ref.p.shape!=a.p.shape:
                raise ValueError('Reference rig differs from recorded capture')
        else:self.ref=pose.sample(a,.03,g=self.gun,aim=.73)
        self.det=d=dict(np.load(self.src/'det.npz',allow_pickle=False))
        self.names=keys=d['names'].tolist()
        assert keys==[k['name'] for k in cfg['keypoints']]
        self.N=len(d['front_uv'])
        self.hz=float(d['fps'])
        self.length=(self.N-1)/self.hz
        self.sensor=np.array([L['W_SIDE']*.5,L['W_FRONT']*.5,L['GROUND_V']])
        self.raw_gap=float(np.mean(np.abs(d['side_uv'][:,:,1]-d['front_uv'][:,:,1])))
        self.swaps=0
        arrays=[]
        for view in ['front','side']:
            p=d[view+'_uv'].copy()
            c=d[view+'_conf'].copy()
            if a.kind in ('biped','quadruped','crawler'):
                if a.kind=='biped':
                    chains=[['hip','knee','ankle','toe'],['shoulder','elbow','wrist','palm']]
                else:
                    chains=[['hip','knee','hock','back'],['shoulder','elbow','carpal','front']]
                if a.kind=='crawler':
                    chains=[[k+str(j) for k in ('coxa','knee','pad')] for j in range(a.aux['pairs'])]
                for chain in chains:
                    for l,k in zip(chain,chain[1:]):
                        ids=[keys.index(n+s) for n in (l,k) for s in 'RL']
                        self.swaps+=remove_swaps(p,c,*ids,(a.length(k+'L')+a.length(k+'R'))*.5/mpp,view=='front')
            arrays.append((p,c))
        (f,fc),(s,sc)=arrays
        # Zoom and floor drift are measured from the two raw silhouettes.
        # Move observations into the calibration plane before retiming.
        self.framing=np.zeros((self.N,2))
        self.framing[:,0]=1.
        if 'framing' in d and not np.array_equal(d['framing'],self.framing):
            motion=d['framing']
            assert motion.shape==(self.N,2) and np.isfinite(motion).all()
            assert motion[:,0].min()>=.999 and motion[:,0].max()<=2.89 and abs(motion[:,1]).max()<=75.
            self.framing=motion
            f=f-self.sensor[[1,2]]
            f[:,:,1]-=motion[:,None,1]
            f=f/motion[:,None,:1]+self.sensor[[1,2]]
        self.timeline=t=warp(f,s,fc,sc,a,keys)
        self.framing=interpolate(self.framing,t)
        f=interpolate(f,t)
        fc=interpolate(fc,t)
        self.zoom=magnification(a,keys,f,s,mpp)
        # Both lenses share the optical ground line for this correction.
        center=self.sensor[[1,2]]
        f=(f-center)/self.zoom[:,None,None]+center
        center=self.sensor[[0,2]]
        s=(s-center)/self.zoom[:,None,None]+center
        wf=attenuate(a,cfg,keys,f,fc,mpp)
        ws=attenuate(a,cfg,keys,s,sc,mpp)
        self.front,self.side,self.fc,self.sc=f,s,fc,sc
        self.gap=np.abs(s[:,:,1]-f[:,:,1])
        self.agreement=np.minimum(wf,ws)
        # Height conflict outside the torso: trust whichever view identifies
        # the near limb, otherwise the profile yields better foot trajectories.
        color=np.array([.96 if n in ['head','pelvis','neck','chest','waist'] else
                        (.47 if n.endswith('R') else .74) for n in keys])
        if a.kind in ['ray','radial','hover','serpent']:color[:]=1.
        fz,sz=wf*color,ws
        conflict=1./(1+(self.gap/19.)**2)
        zl=np.where(fz>sz*1.5,fz,fz*conflict)
        zr=np.where(fz>sz*1.5,sz*conflict,sz)
        z=(f[:,:,1]*zl+s[:,:,1]*zr)/(zl+zr)
        self.points=(np.stack((s[:,:,0],f[:,:,0],z),-1)-self.sensor)*[mpp,-mpp,-mpp]
        self.weights=np.stack((ws,wf,(zl+zr)*.86),-1)
        self.points0=camera.estimate(self.ref,cfg)
        self.bias=self.points[0]-self.points0
        self.edges=[]
        for key in cfg['tracked']:
            j=a.index[key]
            line=[]
            while j>0:
                line.append((a.parent[j],a.rel[j]))
                j=a.parent[j]
            self.edges.append(line)
        for parent,delta in cfg['markers'].values():
            self.edges.append(self.edges[keys.index(parent)]+[(a.index[parent],np.array(delta))])
        assert np.isfinite(self.points).all() and np.isfinite(self.weights).all()

    def residual(self,x):
        """Raw pixel residuals and robust confidence-weighted metrics, before retargeting."""
        p=x/self.mpp*[1,-1,-1]+self.sensor
        front=(p[:,:,[1,2]]-self.front)*self.zoom[:,None,None]*self.framing[:,None,:1]
        side=(p[:,:,[0,2]]-self.side)*self.zoom[:,None,None]
        w=self.weights
        # Also store the unweighted numbers, including occluded joints, so a
        # new reader cannot improve a score simply by predicting lower scores.
        vec=[('front_x',np.abs(front[:,:,0]),w[:,:,1]),('front_y',np.abs(front[:,:,1]),w[:,:,1]),
             ('side_x',np.abs(side[:,:,0]),w[:,:,0]),('side_y',np.abs(side[:,:,1]),w[:,:,0]),
             ('side',np.linalg.norm(side,axis=-1),w[:,:,0]),('gap',self.gap,self.agreement)]
        return {k:{'mean':round(float(v.mean()),3),'p90':round(float(np.percentile(v,90)),3),
                   'weighted':round(float((v*weight).sum()/weight.sum()),3)} for k,v,weight in vec}
