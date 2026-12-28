"""Fit a fixed-length 3D skeleton to both filmed views on Sabin.

Parameterize each non-leaf joint by a rotation in component space relative to
its calibrated neutral frame. The position of a landmark is then a sum of
rotated measured offsets. This gives a very small, constant incidence matrix
even for the 83-bone octopus, and exact derivatives without an expensive tape.

Rotation-vector velocity and acceleration terms remove one-frame jitters.
The robust reprojection term respects visibility and tolerates occlusions.
The inference and this fit are retained separately from authored loop edits.
"""
import argparse,json,time
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from scipy.optimize import minimize
from scipy.spatial.transform import Rotation
import pose
from lenses import Capture,smooth

def exp(v):
    return Rotation.from_rotvec(v.reshape(-1,3)).as_matrix().reshape(*v.shape,3)

def log(m):
    return Rotation.from_matrix(m.reshape(-1,3,3)).as_rotvec().reshape(m.shape[:-1])

def cross(a,b):
    x,y,z=a[...,0],a[...,1],a[...,2]
    l,m,n=b[...,0],b[...,1],b[...,2]
    return np.stack((y*n-z*m,z*l-x*n,x*m-y*l),-1)

def adjoint(w,r,grad):
    """VJP for rotation exp(w).base. Apply J_left(w).T to spatial torque."""
    h=np.sqrt(np.maximum(1e-12,(w*w).sum(axis=-1,keepdims=True)))
    # Sum over the three rotated basis vectors.
    u=np.stack(((r[...,1,:]*grad[...,2,:]-r[...,2,:]*grad[...,1,:]).sum(-1),
                (r[...,2,:]*grad[...,0,:]-r[...,0,:]*grad[...,2,:]).sum(-1),
                (r[...,0,:]*grad[...,1,:]-r[...,1,:]*grad[...,0,:]).sum(-1)),-1)
    t=cross(w,u)
    return u-((1-np.cos(h))/h**2)*t+((h-np.sin(h))/h**3)*cross(w,t)

def dynamics(x,grad,vel,acc):
    a=x[1:]-x[:-1]
    b=a[1:]-a[:-1]
    dv=vel*a
    da=acc*b
    v=np.sum(a*dv)+np.sum(b*da)
    dv[:-1]-=da
    dv[1:]+=da
    grad[:-1]-=dv
    grad[1:]+=dv
    return v

def crown_target(c,observed,weights):
    """Keep the wide view from turning a small scale error into a sideways nod.

    A marker on a long vertical lever can be a few pixels short in profile.
    If the front view of that marker is weak, two equally good 3D solutions
    then put it far to the left or far to the right. Use the frontal trace
    when the head, nose and crown stay vertically aligned in that view.
    """
    if c.actor.kind!='biped' or not all(k in c.names for k in ('head','crown','nose')):return 0
    h,q,n=(c.names.index(k) for k in ('head','crown','nose'))
    bone,tip=c.cfg['markers']['crown']
    if bone!='head' or abs(tip[0])+abs(tip[1])>1.e-6 or tip[2]<=0.:return 0
    span=tip[2]
    # A real turn, a flick of the bangs or a hidden nose is not a
    # reason to impose symmetry. Fade out as soon as either view turns.
    def gate(x):
        x=np.clip(x,0.,1.)
        return x*x*(3.-2.*x)
    lateral=(observed[:,q,1]-observed[:,h,1])/span
    nose=(observed[:,n,1]-observed[:,h,1])/max(3.,np.linalg.norm(c.cfg['markers']['nose'][1]))
    center=gate((.196-np.abs(lateral))/.11)*gate((.45-np.abs(nose))/.28)
    center*=gate((weights[:,h,1]-.14)/.31)*gate((weights[:,n,1]-.10)/.28)
    center*=gate((c.fc[:,q]-.075)/.083)*gate((c.sc[:,q]-.16)/.36)
    support=gate((smooth(center,1.32)-.27)/.53)*center
    # Do not train a roll towards zero. Retain signed measurements in
    # the camera plane, smoothing jitter only for unreliable centroids.
    strength=np.maximum(0.,.287*support-weights[:,q,1])
    if not np.any(strength>0.):return 0
    observed[:,q,1]+=span*(smooth(lateral,1.34)-lateral)*strength/.287
    weights[:,q,1]+=strength
    return int(np.count_nonzero(strength))


def shell_heading(c):
    """Estimate a common signed yaw from the roots fixed to the shell."""
    a=c.actor
    if a.kind!='crawler' or 'claws' not in a.aux or c.action not in ('turn','glide'):return
    keys=[k for k in c.names if k in a.index and a.parent[a.index[k]]==0 and
          (k.startswith(('coxa','clawBase')) or k in ('chest','abdomen'))]
    if len(keys)<6:return
    ix=[c.names.index(k)for k in keys]
    rest=c.points0[ix,:2]
    seen=c.points[:,ix,:2]
    # Rotation is visible even if the animal pivoted to one side of
    # the original framing. Use a separate centre in each frame.
    w=np.sqrt(np.prod(c.weights[:,ix,:2],axis=-1,keepdims=True))
    w/=np.maximum(1.e-6,w.sum(1,keepdims=True))
    def center(x):return x-(x*w).sum(1,keepdims=True)
    x=center(rest)
    y=center(seen)
    cos=(w*x*y).sum((1,2))
    sin=(w[...,0]*(x[...,0]*y[...,1]-x[...,1]*y[...,0])).sum(1)
    signal=np.hypot(cos,sin)
    scale=np.sqrt((w*x*x).sum((1,2))*(w*y*y).sum((1,2)))
    trust=np.clip((signal/np.maximum(scale,1.e-4)-.45)*3.,0.,1.)
    reliable=np.flatnonzero((trust>.65)&(scale>1.e-5))
    if len(reliable)<3:return
    yaw=np.unwrap(np.arctan2(sin[reliable],cos[reliable]))
    yaw=smooth(np.interp(np.arange(len(sin)),reliable,yaw),1.23)
    yaw[0]=0.
    if np.max(np.abs(yaw))<.66:return
    return yaw


def claw_guides(c):
    """Weak, body-relative observations for a pincer hidden in either view."""
    a=c.actor
    if a.kind!='crawler' or 'claws' not in a.aux:return
    # Don't resist a reach over the shell, an overhead hold or a swap.
    if c.action in ('glide','win','swap') or c.action.startswith('swing'):return
    ends=['clawElbow'+s for s in 'RL']+['claw'+s for s in 'RL']
    if any(k not in c.names for k in ends):return
    parent_keys=[a.names[a.parent[a.index[k]]] for k in ends]
    if any(k not in c.names for k in parent_keys):return
    fore=[c.names.index(k) for k in ends]
    base=[c.names.index(k) for k in parent_keys]
    # A bad observation on one camera can look like a claw folded
    # backwards along its own forearm. Use the photographed rest
    # vector only where the endpoint is hard to see. Trust matching
    # observations from both cameras, including big gestures.
    direction=(c.points0[fore]-c.points0[base])@c.ref.r[0]
    trust=c.weights[:,fore,:2].min(-1)
    weight=np.clip(1.-trust/.45,0.,1.)
    weight=weight**2*(3.-2.*weight)
    # A reloading claw deliberately lets go. Keep that release even if
    # it briefly vanishes. If too few elbows and claws stay visible to
    # triangulate them, ease back toward the filmed open-arm pose.
    # Scale the guide once per shot. A clear frame still has zero pull.
    if c.action.startswith('reload') or c.action in ('walk','run','sprint','reverse','left','right','crouch_walk'):
        loss=np.clip((weight.mean()-.20)/.25,0.,1.)
        poor=loss*loss*(3.-2.*loss)
        weight*=2.5*poor if c.action.startswith('reload') else 1.+2.5*poor
    factor=weight[...,None]*np.array([.09,.09,.20,.20])[None,:,None]
    # Aimed shots have the fixed, two-claw support in the calibration
    # frame. Discourage the front link from folding under the stock as
    # the barrel sweeps across one camera. The shoulder and elbow
    # positions can still follow recoil. Release this constraint during
    # swaps and reloads.
    if c.gun>=0 and c.action in pose.WEAPONS:factor[:,2:]+=.35
    if not np.any(factor>1.e-5):return
    return base,fore,direction,factor


class MotionFit:
    def __init__(self,c,detail=1.):
        self.c=c
        a=c.actor
        self.n=c.N
        self.active=np.unique([i for path in c.edges for i,delta in path])
        self.dim=len(self.active)
        self.labels=[a.names[i] for i in self.active]
        self.children=np.full(len(a.names),-1)
        incidence=np.zeros((self.dim,3,len(c.names)),dtype=float)
        for j,path in enumerate(c.edges):
            for parent,delta in path:
                incidence[np.searchsorted(self.active,parent),:,j]+=delta
        self.paths=incidence.reshape(-1,len(c.names))
        self.baseline=c.ref.r[self.active]
        self.scale=c.mpp/.37
        self.pp=c.mpp
        self.neutral=c.ref.p[0].copy()
        # Precondition displacements by each bone's measured lever arm.
        norms=np.maximum(np.sqrt((incidence**2).sum(axis=(1,2))),5*self.scale)
        self.pre=1./np.r_[np.sqrt(len(c.names)),norms][:,None]
        self.obs=c.points.copy()
        self.w=c.weights.copy()
        self.guided_crown=crown_target(c,self.obs,self.w)
        self.w[:1]*=8.
        self.obs[0]=c.points0
        # Trust z in the near side view, and x in front when the arm is foreshortened.
        self.w[:,:,:2]*=[1.,1.34]
        self.delta=(10.8*c.mpp)
        self.detail=detail
        stiff=[];vel=[];acc=[]
        for k in self.labels:
            if k.startswith(('hip','knee','coxa')):params=(4.,4.,17.)
            elif k.startswith(('shoulder','elbow')):params=(4.5,4.,17.)
            elif k.startswith(('ankle','hock','carpal','wrist')):params=(4.,6.,19.)
            elif k.startswith(('head','neck')):params=(9.,7.,30.)
            elif k.startswith(('waist','pelvis','chest','clavicle')):params=(10.,8.,30.)
            elif k.startswith(('fin','tail','t')):params=(3.7,5.,18.)
            else:params=(6.,6.,21.)
            stiff.append(params[0]);vel.append(params[1]);acc.append(params[2])
        self.K=(np.array(stiff)[None,:,None]*self.pp)**2
        self.V=(np.array(vel)[None,:,None]*self.pp/detail)**2
        self.A=(np.array(acc)[None,:,None]*self.pp/detail)**2
        self.warm=np.zeros((self.n,self.dim+1,3))
        self.warm[:,0]=smooth(c.points[:,0]-self.neutral,.55)/self.pre[0]
        self.warm[0]=0
        # Seed all links in the same shell frame. A hidden elbow can
        # otherwise converge on the opposite side of its own claw.
        self.pincers=claw_guides(c)
        self.shell_yaw=shell_heading(c)
        if self.shell_yaw is not None:self.warm[:,1:,2]=self.shell_yaw[:,None]/self.pre[1:,0]

    def coords(self,x):
        w=x.reshape(self.n,self.dim+1,3)*self.pre
        root=w[:,0]+self.neutral
        rot=exp(w[:,1:])@self.baseline
        block=np.ascontiguousarray(rot.transpose(0,2,1,3)).reshape(self.n*3,-1)
        points=(block@self.paths).reshape(self.n,3,-1).transpose(0,2,1)+root[:,None,:]
        return root,rot,points,w

    def evaluate(self,x):
        root,r,p,w=self.coords(x)
        e=p-self.obs
        cost=np.sqrt(self.delta**2+e*e)
        data=self.delta*np.sum(self.w*(cost-self.delta))
        dp=self.w*e*(self.delta/cost)
        # A small joint-space smoothing term removes residual depth shimmer.
        data+=.5*dynamics(p,dp,.0011,.052/(self.detail**2))
        if self.pincers is not None:
            base,fore,direction,factor=self.pincers
            delta=p[:,fore]-p[:,base]-direction@r[:,0].swapaxes(-1,-2)
            push=factor*delta
            data+=.5*np.sum(push*delta)
            dp[:,fore]+=push
            dp[:,base]-=push
        grad=np.empty_like(w)
        grad[:,0]=dp.sum(1)
        rgrad=dp.transpose(0,2,1).reshape(self.n*3,-1)@self.paths.T
        rgrad=rgrad.reshape(self.n,3,self.dim,3).transpose(0,2,1,3)
        if self.pincers is not None:rgrad[:,0]-=push.transpose(0,2,1)@direction
        v=w[:,1:]
        grad[:,1:]=adjoint(v,r,rgrad)
        regular=self.K*v
        objective=data+.5*np.sum(regular*v)
        grad[:,1:]+=regular
        objective+=.5*dynamics(v,grad[:,1:],self.V,self.A)
        objective+=.5*dynamics(w[:,0],grad[:,0],.012,1.7/(self.detail**2))
        # Calibrated first frame, common to video and rig.
        objective+=.5*np.sum(v[0]*v[0])*26*self.scale**2
        grad[0,1:]+=v[0]*26*self.scale**2
        return objective,(grad*self.pre).ravel()

    def derivative_test(self):
        rng=np.random.default_rng(323)
        x=self.warm.ravel()+rng.normal(0.,.82,self.warm.size)
        direction=rng.normal(size=x.shape)
        eps=1e-5
        y,g=self.evaluate(x)
        d=(self.evaluate(x+eps*direction)[0]-self.evaluate(x-eps*direction)[0])/(2*eps)
        err=abs(d-g@direction)/(1.+abs(d))
        assert err<2e-6,err
        return err

    def solve(self,steps=145):
        result=minimize(self.evaluate,self.warm.ravel(),method='L-BFGS-B',jac=True,
                        options={'maxiter':steps,'ftol':2.e-9,'gtol':3e-5,'maxcor':9})
        root,rot,p,w=self.coords(result.x)
        self.iterations=int(result.nit)
        self.energy=float(result.fun)
        self.status=str(result.message)
        assert np.isfinite(root).all() and np.isfinite(rot).all() and np.isfinite(p).all()
        a=self.c.actor
        locations=np.empty((self.n,len(a.names),3))
        rotations=np.empty((self.n,len(a.names),3,3))
        for i,j in enumerate(a.parent):
            if i:
                locations[:,i]=locations[:,j]+rotations[:,j]@a.rel[i]
            else:locations[:,i]=root
            if i in self.active:rotations[:,i]=rot[:,np.searchsorted(self.active,i)]
            else:rotations[:,i]=rotations[:,j]
        np.testing.assert_allclose(p[:,:len(self.c.cfg['tracked'])],
            locations[:,[a.index[k] for k in self.c.cfg['tracked']]],atol=2.e-6)
        return locations,rotations,p

def run(job):
    role,name,pilot,iterations,detail,test=job
    start=time.monotonic()
    c=Capture(role,name,pilot)
    fit=MotionFit(c,detail)
    if test:print('Directional derivative relative error',fit.derivative_test(),flush=True)
    pts,r,x=fit.solve(iterations)
    ix=c.timeline-np.arange(c.N)
    meta=dict(role=role,take=name,action=c.action,film=str(c.det['film']),reader=str(c.det['reader']),
              frames=c.N,hz=c.hz,iterations=fit.iterations,energy=round(fit.energy,3),result=fit.status,
              raw_height_gap=round(c.raw_gap,3),guided_crown=fit.guided_crown,swaps=c.swaps,scale_cm_px=c.mpp,unit='layout pixels',
              peak_zoom=round(float(c.zoom.max()),4),
              front_peak=round(float(c.framing[:,0].max()),4),
              worst_alignment_frames=round(float(np.max(abs(ix))),2),error=c.residual(x))
    if fit.shell_yaw is not None:meta['shell_yaw_deg']=round(float(np.rad2deg(np.abs(fit.shell_yaw).max())),3)
    (c.src/'fit.json').write_text(json.dumps(meta,indent=2))
    np.savez_compressed(c.src/'fit.tmp.npz',positions=pts,rotations=r,points=x,timeline=c.timeline,
                        observations=c.points,weights=c.weights,keys=np.array(c.names),zoom=c.zoom,framing=c.framing)
    (c.src/'fit.tmp.npz').replace(c.src/'fit.npz')
    print(f'{role:14} {name:14} {time.monotonic()-start:.2f}s/{fit.iterations:3d} iters',
          ' '.join(f"{k} {v['mean']:.2f}/{v['weighted']:.2f}" for k,v in meta['error'].items()
                  if k in ('front_x','side','gap')),flush=True)
    return meta

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('roles',nargs='+')
    parser.add_argument('--actions',nargs='+')
    parser.add_argument('--pilot',action='store_true')
    parser.add_argument('--test',action='store_true')
    parser.add_argument('--force',action='store_true')
    parser.add_argument('--workers',type=int,default=4)
    parser.add_argument('--steps',type=int,default=145)
    parser.add_argument('--detail',type=float,default=1.)
    args=parser.parse_args()
    jobs=[]
    for role in args.roles:
        for data in sorted((Path('runs')/role/('pilot' if args.pilot else 'clips')).glob('*/det.npz')):
            if args.actions and data.parent.name not in args.actions:continue
            output=data.parent/'fit.npz'
            if output.exists() and not args.force and output.stat().st_mtime>data.stat().st_mtime:continue
            jobs.append((role,data.parent.name,args.pilot,args.steps,args.detail,args.test))
    if not jobs:return
    if len(jobs)==1:return run(jobs[0])
    with ProcessPoolExecutor(min(len(jobs),args.workers)) as pool:list(pool.map(run,jobs))
if __name__=='__main__':main()
