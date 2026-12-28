"""Cut loops from the measured sequences. All time indices refer to the original profile camera."""
from pathlib import Path
from dataclasses import dataclass
import json
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.interpolate import CubicSpline
from scipy.spatial.transform import Rotation
from scipy.signal import find_peaks
import pose
from pose import mix,ease

GAITS=('walk','run','sprint','left','right','reverse','crouch_walk')
def periodic_delta(t):
    return (t+.5)%1.-.5
def gaussian(x,s=.8,periodic=False):
    return gaussian_filter1d(x,s,axis=0,mode='wrap' if periodic else 'nearest') if s>0 else x.copy()

def polar(r):
    # Project the average of nearby rotations to the nearest proper orthogonal frame.
    u,s,v=np.linalg.svd(r)
    bad=np.linalg.det(u@v)<0
    u[bad,:,2]*=-1.
    return u@v

def vectors(m):
    return Rotation.from_matrix(m.reshape(-1,3,3)).as_rotvec().reshape(m.shape[:-1])
def matrices(v):
    return Rotation.from_rotvec(v.reshape(-1,3)).as_matrix().reshape(v.shape+(3,))
def interp(a,b,w):
    return matrices(vectors(b@a.swapaxes(-2,-1))*np.asarray(w)[...,None])@a

def clip_periodic(x,n,axis=0):
    y=np.concatenate((x,x[:1]),axis=axis)
    return CubicSpline(np.linspace(0.,1.,len(y)),y,bc_type='periodic')(np.arange(n)/n)

def pack_poses(a,p,r):
    rows=[]
    for t in range(len(r)):
        q=pose.Pose(a)
        q.r=r[t].copy()
        q.p[0]=p[t]
        q.fk()
        rows.append(q)
    return rows

@dataclass
class Motion:
    actor:pose.Actor
    name:str
    poses:list
    duration:float
    loop:bool
    meta:dict
    stride:float=0.
    gun:int=-1

    def as_track(self):
        return dict(poses=self.poses,length=self.duration,loop=self.loop,stride=self.stride,weapon=self.gun,
                    contact=self.meta.get('contact',{}),edit=self.meta)

    def matrices(self):
        return np.stack([p.p for p in self.poses]),np.stack([p.r for p in self.poses])

    def store(self,base):
        base.mkdir(exist_ok=True,parents=True)
        p,r=self.matrices()
        args=dict(positions=p,rotations=r,gun=self.gun)
        if self.gun>=0:
            args.update(prop=np.stack([k.weapon for k in self.poses]),
                        q=np.stack([k.weaponR for k in self.poses]),
                        scale=np.array([k.weaponS for k in self.poses]))
        np.savez_compressed(base/(self.name+'.npz'),**args)
        desc=dict(name=self.name,length=self.duration,loop=self.loop,stride=self.stride,weapon=self.gun,
                  frames=len(p),**self.meta)
        (base/(self.name+'.json')).write_text(json.dumps(desc,indent=2,default=lambda v:v.item()))

class Take:
    def __init__(self,role,a,name,stage='clips',crown=False):
        self.dir=Path('runs')/role/stage/name
        self.a=a
        self.role=role
        self.name=name
        self.source=json.loads((self.dir/'fit.json').read_text())
        self.key=self.source['action']
        self.hz=self.source['hz']
        self.pts=d=dict(np.load(self.dir/'fit.npz'))
        self.p=d['positions']
        self.r=d['rotations']
        self.N=len(self.p)
        alignment=a.folder/'capture.json'
        hands=a.folder/'hand_capture.json'
        if hands.exists():alignment=hands
        if alignment.exists():
            # An offline revision of the shoulder placement can use the same
            # observations without modifying the source fit or its receipt.
            # Carry the measured segment directions onto the revised lengths.
            ref=json.loads(alignment.read_text())
            assert a.kind=='biped' and ref['spec']['id']==a.key and ref['names']==a.names
            bind=np.array(ref['rest'])
            self.p=self.p.copy()
            self.r=self.r.copy()
            for side in 'RL':
                for segment in ('elbow','wrist','palm'):
                    i=a.index[segment+side]
                    parent=a.parent[i]
                    swing=pose.axis(a.rel[i],bind[i]-bind[parent])
                    self.r[:,parent]=self.r[:,parent]@swing
            # Preserve the source phase and timing landmarks when only
            # fingers and cuffs change. Updated FK uses the new lengths.
            if not hands.exists():
                for i,parent in enumerate(a.parent):
                    if i:self.p[:,i]=self.p[:,parent]+self.r[:,parent]@a.rel[i]
        sweep=a.folder/'sweep_capture.json'
        if sweep.exists():
            # Measure tempo and choose the cut on the original camera
            # motion. Rebuilding the tip in these coordinates would alter
            # the phase estimator. Row sampling below uses root translation
            # and rotations alone, so FK uses the new tail lengths.
            ref=json.loads(sweep.read_text())
            assert a.spec.get('winged') and ref['spec']['id']==a.key and ref['names']==a.names
            fixed=[i for i,k in enumerate(a.names) if not k.startswith('tail')]
            np.testing.assert_allclose(np.asarray(ref['rest'])[fixed],a.p[fixed])
        if crown:
            # Replay the same observations on the archived mesh and use
            # the new neck angle only. The source fit remains available
            # to the camera viewer and keeps its original timing and error.
            import fit
            if a.kind!='biped':raise ValueError('Head refinement needs the human front markers')
            recorded=fit.Capture(role,name,pilot=stage=='pilot')
            for field in ('reader','film'):
                if str(recorded.det[field])!=self.source[field]:raise ValueError('Head observation mismatch')
            solve=fit.MotionFit(recorded)
            self.revised={'guided':solve.guided_crown}
            if solve.guided_crown:
                _,r,_=solve.solve(470)
                self.r=self.r.copy()
                self.p=self.p.copy()
                i=a.index['head']
                old=self.r[:,i].copy()
                for k in ['neck','head']:
                    j=a.index[k]
                    self.r[:,j]=r[:,j]
                    parent=a.parent[j]
                    self.p[:,j]=self.p[:,parent]+self.r[:,parent]@a.rel[j]
                delta=vectors(old.swapaxes(1,2)@self.r[:,i])
                self.revised['max_deg']=round(float(np.degrees(np.linalg.norm(delta,axis=1)).max()),3)
                print('Revised',name,self.revised,flush=True)
        self.t=np.arange(self.N)
        # Only the root carries translation. FK reproduces the sampled positions.
        self.channels=CubicSpline(self.t,np.hstack((self.p[:,0],self.r.reshape(self.N,-1))),axis=0)
        e=np.linalg.norm(d['points']-d['observations'],axis=2)/self.source['scale_cm_px']
        self.quality=np.mean(np.minimum(e,54),axis=1)
        self.quality+=9.*(1.-d['weights'].mean((1,2)))

    def pt(self,name):return self.p[:,self.a.index[name]]
    def axis(self):
        if self.key=='left':return np.array([0.,-1.,0.])
        if self.key=='right':return np.array([0.,1.,0.])
        if self.key=='reverse':return np.array([-1.,0.,0.])
        return np.array([1.,0.,0.])
    def energy(self):
        return np.linalg.norm(np.gradient(self.p,axis=0),axis=2).mean(1)
    def signals(self):
        kind=self.a.kind
        keys=dict(crawler=self.a.aux.get('feet',[])+['head'],biped=['ankleR','ankleL','kneeR','kneeL','elbowR','elbowL'],
                  quadruped=['frontR','frontL','backR','backL','head'],
                  hover=['finR2','finL2','crest','head','tail2'],
                  serpent=['tail1','tail5','tail9','tail12','neck','head'],
                  ray=['finR7','finL7','finR3','finL3','head','tail7'],
                  radial=[f't{j}_6' for j in range(8)]+['head'])[kind]
        rel=np.stack([self.pt(k)-self.p[:,0] for k in keys],1).reshape(self.N,-1)
        signal=np.hstack((rel,2.*self.p[:,0,2:3]))
        return gaussian(signal,.45)

    def measure(self):
        """Estimate the dominant full cycle with all leg signals, keeping
        anatomical left and right separate. The first 0.4s is usually a wind-up."""
        s=self.signals()
        mini,maxi=9,40
        if self.a.kind in ('ray','radial','hover','serpent'):mini,maxi=13,54
        if self.key in ('walk','crouch_walk'):mini+=3
        motion=s[10:-4]
        avg=np.mean(motion,axis=0)
        centered=motion-avg
        def error(k):
            x=centered[:-k]; y=centered[k:]
            n=(np.sum(x*x+y*y,axis=-1)+1.)
            e=np.sum((x-y)**2,axis=-1)/n
            return np.median(e)*.6+np.mean(np.minimum(e,1.2))*.4
        lags=np.arange(maxi+2)
        curve=np.array([error(n) if n>0 else 1. for n in lags])
        valid=np.where((curve[1:-1]<=curve[:-2])&(curve[1:-1]<curve[2:]))[0]+1
        valid=valid[(valid>=mini)&(valid<=maxi)]
        if len(valid)==0:
            best=np.argmin(curve[mini:maxi])+mini
        else:
            best=min(valid,key=lambda k:curve[k]+k*.0039)
        a,b,c=curve[best-1:best+2]
        period=float(best+np.clip(.5*(a-c)/max(1.e-6,a+c-2*b),-.48,.48))
        return period,float(b)

    def contacts(self,period):
        if self.a.kind in ['radial','ray','hover','serpent']:
            x=self.pt('finR7' if self.a.kind=='ray' else 'head')
            wave=gaussian(self.pt('tail9')[:,1] if self.a.kind=='serpent' else x[:,2],1.0)
            found=find_peaks(wave,distance=period*.69)[0]
            return [float(i) for i in found if i>=6]
        end='ankleR' if self.a.kind=='biped' else 'pad0R' if self.a.kind=='crawler' else 'frontR'
        rest=self.a.at(end)-self.a.p[0]
        foot=self.pt(end)
        forward=(foot-self.p[:,0]-rest)@self.axis()
        center=np.quantile(forward[11:],.5)*.37
        crossings=[]
        for j,(f,g) in enumerate(zip(forward[:-1],forward[1:])):
            if j<6 or g>center or f<=center:continue
            time=j+(f-center)/(f-g)
            if foot[j,2]>np.quantile(foot[9:,2],.66):continue
            if crossings and time-crossings[-1]<period*.62:continue
            crossings.append(float(time))
        if len(crossings)<2:
            z=gaussian(foot[:,2],.82)
            indices=find_peaks(-z,distance=period*.68)[0]
            return [float(i) for i in indices if i>=5]
        return crossings

    def best_stride(self):
        period,cost=self.measure()
        marks=self.contacts(period)
        sig=self.signals()
        ss=CubicSpline(self.t,sig)
        level=np.mean(np.square(sig[10:]-np.mean(sig[10:],axis=0)))+.01
        candidates=[]
        grip=None
        if self.source['action'].startswith('carry_') and 'sockets' in self.a.aux.get('claws',{}):
            # Two equally smooth strides can straddle a one-off lift of
            # the gun. Prefer the typical carry in the shell's own frame.
            pins=[self.a.index['claw'+s]for s in 'RL']
            local=np.asarray(self.a.aux['claws']['sockets'])[:,:3]
            knots=self.p[:,pins]-self.p[:,0:1]+(self.r[:,pins]@local[...,None])[...,0]
            around=knots@self.r[:,0]
            scale=max(.105*self.a.h,4.)
            typical=np.median(around[10:-4],axis=0)
            grip=CubicSpline(self.t,(around-typical)/scale)
        centers=marks or list(np.arange(period*.7,self.N-period*.5,4.))
        spread=.32 if cost<.42 else .42
        for mid in centers:
            if mid<8+period*.32 or mid>self.N-4-period*.54:continue
            for size in period+np.arange(-max(2,.15*period),max(2,.15*period)+.1,.35):
                left=mid-.24*size
                right=left+size
                if left<2 or right>self.N-3:continue
                window=np.linspace(-.095,.095,7)*size
                jump=np.mean(np.square(ss(left+window)-ss(right+window)))/level
                diff=np.mean(np.square(ss(left+window,1)-ss(right+window,1)))/level
                quality=np.mean(self.quality[int(left):int(right)+1])
                penalty=(size/period-1.)**2*7
                score=jump*2+diff+quality*.055+penalty
                if grip is not None:
                    hold=grip(np.linspace(left,right,13))
                    drift=np.mean(np.sum(hold.mean(0)**2,axis=-1))
                    seam=np.mean(np.sum((grip(left+window)-grip(right+window))**2,axis=-1))
                    score+=.38*min(drift,8.)+.29*min(seam,4.)
                candidates.append((score,mid,size))
        if not candidates:
            mid=self.N*.43
            size=period
        else:
            score,mid,size=min(candidates)
            if self.a.kind=='crawler' and self.a.aux.get('pairs')==3 and self.key in ('run','sprint'):
                # Near-equal cuts can reverse which feet lead. Compare each
                # complete stride on all six tarsi before final selection.
                import skitter
                mid,size=skitter.choose_stride(self,candidates)
        return float(mid),float(size),period,cost,marks

    def edit(self,key,start,span,count,duration,loop=False,phase=0.,soft=.45,blend=.14,path=None):
        x=np.arange(count)/(count if loop else count-1)
        if loop:
            # Crossfade about the seam, not just at the last sample. Both value
            # and velocity are continuous as the phase wraps around.
            t=(x+phase)%1.
            tt=(t+blend)%1.-blend
            w=ease((tt+blend)/(2.*blend))
            high=np.clip(start+tt*span,0,self.N-1)
            low=np.clip(start+(tt+1.)*span,0,self.N-1)
            y=mix(self.channels(low),self.channels(high),w[:,None])
            time=np.where(w>.5,high,low)
        else:
            time=np.clip(start+x*span if path is None else path,0,self.N-1)
            y=self.channels(time)
        y=gaussian(y,soft*count/max(span,1.),loop)
        root=y[:,:3]
        r=polar(y[:,3:].reshape(count,-1,3,3))
        rows=pack_poses(self.a,root,r)
        meta=dict(source=self.name,film=self.source['film'],reader=self.source['reader'],
                  clock=dict(start=float(start),span=float(span),phase=float(phase),overlap=float(blend if loop else 0.),
                             frames=np.round(time,3).tolist()),fit_error=self.source['error'])
        return Motion(self.a,key,rows,float(duration),loop,meta)

    def gait(self):
        mid,length,estimate,error,contacts=self.best_stride()
        # The transition between clips shares the right mid-stance at phase zero.
        # Leave the seam in flight, one quarter cycle before this contact.
        clip=self.edit(self.key,mid-.24*length,length,64,length/self.hz,True,.24,.41,.118)
        clip.meta['period']=dict(autocorrelation=estimate,error=error,contacts=contacts,center=mid)
        return clip
