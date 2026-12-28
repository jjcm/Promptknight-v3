"""Find a smooth rear-pad clearance on the captured, double-armed pose.

Solve only when a fitted sleeve or collar actually enters the rear housing.
The forearm can turn about the reach axis, and the clavicle can rotate.
Both gloves, the moving parts and the line of aim stay locked to the prop.
All decisions use the deformed surface in prop coordinates, in centimetres.
"""
from functools import lru_cache
import time
import numpy as np
from scipy.optimize import minimize
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation
import palmfit


@lru_cache(4)
def field(gun):
    return palmfit.Shell(gun,step=.275,part=0,full=True)


def samples(a):
    if hasattr(a,'_butt'):return a._butt
    m=a.surface()
    bones=[a.index[x] for x in ('pelvis','waist','chest','neck','clavicleR','clavicleL',
                                 'shoulderR','shoulderL','elbowR','elbowL','head')]
    use=np.isin(m['joints'][:,0],bones)
    v=m['v']
    use&=(v[:,2]>a.at('pelvis')[2]-.07*a.h)&(v[:,2]<a.at('head')[2]+.107*a.h)
    ids=np.flatnonzero(use)
    unique=np.unique(v[ids].round(4),axis=0,return_index=True)[1]
    a._butt=ids[unique]
    return a._butt


class Frame:
    def __init__(self,clip,*,bounded=False):
        self.bounded=bounded
        self.guard_reach=False
        self.outside_reach=False
        self.a=a=clip.actor
        self.clip=clip
        self.n=len(clip.poses)
        self.hz=(self.n-int(clip.loop))/clip.duration
        self.gun=clip.gun
        self.s=clip.poses[0].weaponS
        self.fp,self.fr=clip.matrices()
        self.fp=self.fp.astype(float)
        self.fr=self.fr.astype(float)
        self.g=np.stack([q.weapon for q in clip.poses])
        self.U=np.stack([q.weaponR for q in clip.poses]).astype(float)
        self.inv=self.U.transpose(0,2,1)
        self.P=(self.fp-self.g[:,None])@self.U/self.s
        self.R=self.inv[:,None]@self.fr
        self.cols=np.array([[a.index[j+s] for j in ('clavicle','shoulder','elbow','wrist','palm')] for s in 'RL'])
        self.ids=samples(a)
        self.D=field(self.gun)
        self.limit=(0.,0.,8.6,10.9,11.7)[clip.gun] if clip.name.startswith('carry_') else 0.
        self.phase=np.zeros((self.n,12),dtype=float)
        self.gaps=None

    def near(self,top=92):
        from inspect_motion import vertices
        best=[];rank=[];points=[]
        for i in range(0,self.n,16):
            sl=slice(i,i+16)
            v=vertices(self.a,self.fp[sl],self.fr[sl],self.ids)
            q=(v-self.g[sl,None])@self.U[sl]/self.s
            x,y,z=q.transpose(2,0,1)
            dist=np.full(x.shape,96.,np.float32)
            use=(x<-6.)&(x>-44.)&(abs(y)<14.)&(z>-13.)&(z<22.)
            dist[use]=self.D(q[use])
            b=np.argpartition(dist,top,axis=1)[:,:top]
            b=np.take_along_axis(b,np.argsort(np.take_along_axis(dist,b,axis=1),axis=1),axis=1)
            best.append(np.take_along_axis(dist,b,axis=1))
            rank.append(self.ids[b])
            points.append(np.take_along_axis(q,b[:,:,None],axis=1))
        self.gaps=np.vstack(best);self.rank=np.vstack(rank);self.points=np.vstack(points)
        return self.gaps[:,0]*self.s

    def model(self):
        import torch
        self.torch=torch
        torch.set_num_threads(1)
        t=lambda q:torch.as_tensor(q,dtype=torch.float64)
        self.eye=t(np.eye(3))
        self.rest=t(self.P[:,self.cols])
        self.links=torch.linalg.vector_norm(self.rest[:,:,2:4]-self.rest[:,:,1:3],dim=3)
        if self.bounded:
            self.basis=t(self.U[:,None,None])
            self.origins=t(self.R[:,self.cols[:,:3]])
        self.opening=t(self.points)
        a=self.a;m=a.surface()
        v=m['v'][self.rank]
        j=m['joints'][self.rank]
        w=m['weights'][self.rank]
        matrices=[];mobile=np.zeros(self.rank.shape)
        for side in self.cols:
            for joint in side[:3]:
                roots=(v-a.p[joint])@self.R[:,joint].transpose(0,2,1)/self.s
                weight=(w*(j==joint)).sum(2)
                matrices.extend([roots*weight[...,None],weight[...,None]])
            mobile+=np.sum(w*np.isin(j,side),2)
        matrices.append(1.-mobile[:,:,None])
        matrices.append(np.sum(w*np.isin(j,self.cols[1,3:]),2,keepdims=True))
        self.resting=t(np.isin(j[:,:,0],[a.index[key] for key in ('chest','waist','clavicleR','shoulderR','clavicleL')]))
        self.down=t([[[0.,0.,0.],[-1.,0.,0.]]])
        self.table=t(np.concatenate(matrices,2))
        self.gains=t(np.array([2.3,1.67,1.72,.115,.115,.115,.219,.108,.108,.108,.185,4.56]))
        self.vital=t(np.where(j[:,:,0]==a.index['head'],1.056,.426)/self.s)

    def pose(self,x):
        torch=self.torch
        def dot(a,b):return (a*b).sum(-1,keepdim=True)
        def norm(a):return torch.sqrt(dot(a,a)+1.e-14)
        def unit(a):return a/norm(a)
        cross=torch.linalg.cross
        # Apply (I+[v]+[v]^2/(1+c)) to avoid numerical ambiguity at neutral.
        def skew(a):
            x,y,z=a.unbind(-1)
            o=torch.zeros_like(x)
            return torch.stack([o,-z,y,z,o,-x,-y,x,o],-1).reshape(*x.shape,3,3)
        def align(a,b):
            a=unit(a);b=unit(b);v=cross(a,b)
            K=skew(v)
            return self.eye+K+(K@K)/(1.+dot(a,b).unsqueeze(-1)).clamp(min=.05)
        def exp(v):
            angle=norm(v).unsqueeze(-1)
            K=skew(v)
            return self.eye+K*torch.sinc(angle/np.pi)+.5*(K@K)*torch.sinc(angle/(2*np.pi)).square()
        def apply(M,v):return (M@v.unsqueeze(-1)).squeeze(-1)
        take=x*self.gains
        step=take[:,None,:3]
        arc=take[:,3:11].reshape(self.n,2,4)
        slide=self.down*take[:,11,None,None]
        D=exp(arc[:,:,:3])
        c,s,e,w,h=self.rest.unbind(2)
        original=w
        w=w+slide
        shoulder=c+apply(D,s-c)-step
        d=w-shoulder
        z=unit(d)
        length=norm(d)
        high,low=self.links.unbind(2)
        reach=high+low
        # Keep the projected hand fixed as the elbow folds. The admissible
        # interval is a little wider than the capture's 98.3% rest setting.
        difference=(high-low).abs()
        t=torch.minimum(length.squeeze(-1),reach*.99965)
        t=torch.maximum(t,difference+.013)
        mid=(high**2-low**2+t**2)/(2*t)
        width=torch.sqrt((high**2-mid**2).clamp(min=.00001))
        base=unit(original-s)
        normal=unit(e-s-dot(e-s,base)*base)
        swivel=exp(z*arc[:,:,3:])
        pole=apply(align(base,z),normal)
        straight=shoulder+mid.unsqueeze(-1)*z
        neutral=straight+width.unsqueeze(-1)*pole
        elbow=straight+width.unsqueeze(-1)*apply(swivel,pole)
        upper=swivel@align(e-s,neutral-shoulder)
        lower=swivel@align(original-e,w-neutral)
        rot=torch.stack([D,upper,lower],2)
        pt=torch.stack([c-step,shoulder,elbow],2)
        deltas=pt-self.rest[:,:,:3]
        angles=(rot-self.eye).transpose(3,4)
        coeff=torch.cat([torch.cat([angles,deltas.unsqueeze(3)],3).reshape(self.n,-1,3),-step,slide[:,1:]],1)
        verts=self.opening+torch.bmm(self.table,coeff)
        return verts,pt,rot,take[:,:3],length.squeeze(-1)-reach*.9932,difference+.21-length.squeeze(-1)

    def distance(self,q):
        torch=self.torch
        from grasp import field_at
        v=q.detach().numpy().reshape(-1,3)
        dist,grad=field_at(self.D,v)
        dist=torch.as_tensor(dist.reshape(q.shape[:2]))
        grad=torch.as_tensor(grad.reshape(q.shape))
        return dist+((q-q.detach())*grad).sum(-1)

# Minimize only the residual after the first, optical fitting pass.
    def cost(self,x):
        torch=self.torch
        inputs=torch.from_numpy(x.reshape(self.n,-1)).requires_grad_(True)
        q,p,r,shift,upper,lower=self.pose(inputs)
        depth=(self.vital-self.distance(q)).clamp_min(0.)
        def difference(v):
            return torch.roll(v,-1,0)-v if self.clip.loop else v[1:]-v[:-1]
        d=difference(inputs)
        jerk=difference(d)
        angles=inputs[:,3:11]
        bottom=q[:,:,0]+(0,17,28,30,32)[self.gun]+2.14-.08*(q[:,:,2]-5.2)
        side=(abs(q[:,:,1])-3.98).clamp_min(0.)
        up=(abs(q[:,:,2]-5.22)-7.38).clamp_min(0.)
        crush=(bottom-3.85*torch.sqrt(side.square()+up.square()+.005)).clamp_min(0.)*self.resting
        loss_behind=crush.amax(1).square().sum()*.963
        weights=(.97,40.,145.) if self.bounded else (.578,3.66,46.)
        loss=(loss_behind+depth.square().sum()*weights[0]+depth.amax(1).square().sum()*weights[1]
              +weights[2]*(upper.clamp_min(0.).square()+lower.clamp_min(0.).square()).sum()
              +.193*inputs.square().sum()+.292*(angles.abs()-2.).clamp_min(0.).square().sum()
              +(.039*self.hz)**2*d.square().sum()+(.021*self.hz)**4*jerk.square().sum())
        if self.bounded:
            # Changes in the IK pivot can produce large turns even if 'inputs'
            # barely move. Penalize the actual world-space arm rotation. For
            # rotation matrices ||A-B||_F/sqrt(2) = 2*sin(angle/2).
            dr=difference(self.basis@r@self.origins)
            chord=torch.sqrt(.5*dr.square().sum((-1,-2))+1.e-12)
            cap=2.*np.sin(np.radians(min(12.,1010./self.hz))*.5)
            loss=loss+8000.*(chord-cap).clamp_min(0).square().sum()+18.*difference(dr).square().sum()
            if self.guard_reach:
                # A smooth correction can still fail the camera-space reach
                # test. Steer looping grips away from the hard displacement
                # and speed limits early. Never relax the final clearance,
                # hand contact or line-of-sight tests to accept a new pose.
                move=shift*self.s
                reach=torch.linalg.vector_norm(move,dim=-1)
                step=torch.linalg.vector_norm(difference(move),dim=-1)
                loss=loss+120.*(reach-9.).clamp_min(0.).square().sum()+255.*(step-147./self.hz).clamp_min(0.).square().sum()
        loss.backward()
        return float(loss.detach()),inputs.grad.numpy().ravel()

    def apply(self,x):
        q,p,r,delta,err,low=self.pose(self.torch.from_numpy(x))
        p,r,step=p.numpy(),r.numpy(),delta.numpy()
        reach=self.links.sum(-1)
        if (err>.0054*reach).any() or low.max().item()>.131:return False
        ids=self.cols[:,:3].ravel()
        p=p.reshape(self.n,6,3)
        r=r.reshape(self.n,6,3,3)
        pos=self.g+(self.U@(step*self.s)[:,:,None])[:,:,0]
        fp,fr=self.fp.copy(),self.fr.copy()
        fr[:,ids]=self.U[:,None]@r@self.R[:,ids]
        fp[:,ids]=pos[:,None]+p@self.inv*self.s
        for k in self.cols[:,3:].ravel():
            fp[:,k]+=pos-self.g
        fp[:,self.cols[1,3:]]-=(self.U[:,:,0]*self.s*(self.gains[-1].item()*x[:,11,None]))[:,None]
        # Rebuild the same translations from bone lengths as the game.
        # Reject a correction that relies on even a small arm stretch.
        for col in self.cols:
            for b in col[1:]:
                parent=self.a.parent[b]
                measured=fp[:,parent]+fr[:,parent]@self.a.rel[b]
                if np.max(np.linalg.norm(measured-fp[:,b],axis=1))>.00035:return False
        for i,f in enumerate(self.clip.poses):
            f.p=fp[i].copy();f.r=fr[i].copy();f.weapon=pos[i].copy()
        return True

    def solve(self,repeat=2,show=False):
        torch=self.torch
        start=time.monotonic()
        x=self.phase.copy()
        original=self.gaps[:,0].copy()
        before=np.min(original)*self.s
        angles=(-5.55,5.55) if self.bounded else (None,None)
        bounds=([(None,None)]*3+[angles]*8+[(0.,self.limit/self.gains[-1].item())])*self.n
        if self.limit and not x.any():
            owed=gaussian_filter1d(np.maximum(0.,-original),max(.37,.05*self.hz),mode='wrap')
            x[:,0]=owed*.702
            x[:,11]=np.minimum(self.limit,owed*1.871)/self.gains[-1].item()
        for step in range(repeat):
            fit=minimize(self.cost,x.ravel(),jac=True,method='L-BFGS-B',bounds=bounds,
                           options=dict(maxiter=158 if self.bounded else 102,ftol=6.e-7,maxcor=9))
            x=fit.x.reshape(self.n,-1)
            if not np.isfinite(x).all() or not self.apply(x):return
            new=Frame(self.clip)
            after=new.near()
            if show:print('pass',step,'sec',round(time.monotonic()-start,2),'iterations',fit.nit,
                'loss',round(fit.fun,3),'before',round(before,3),'after',round(float(after.min()),3),
                'remaining',int(np.sum(after<-.28)),np.max(abs(x),0).round(2),flush=True)
            if np.min(after)>-.247 or step==repeat-1:break
            # Update the active set. Re-express these points on the
            # original take before solving for a new absolute correction.
            self.rank=np.concatenate([self.rank,new.rank],1)
            from inspect_motion import vertices
            selected=np.unique(self.rank)
            q=vertices(self.a,self.fp,self.fr,selected)
            which=np.searchsorted(selected,self.rank)
            self.points=(np.take_along_axis(q,which[:,:,None],1)-self.g[:,None])@self.U/self.s
            self.model()
        move,speed=reach_motion(self.gains[:3].numpy()*x[:,:3]*self.s,self.clip.loop)
        info=dict(slide_cm=round(float((x[:,11]*self.s*self.gains[-1].item()).max()),4),clearance_before_cm=round(float(before),4),clearance_after_cm=round(float(np.min(after)),4),
                  shift_cm=round(float(move.max()),4),step_cm=round(float(speed.max()),4),
                  swivel_deg=round(float(np.degrees(np.max(abs(x[:,[6,10]]*[.219,.185])))),3))
        if np.min(after)<before+.017:return
        if np.sum(np.maximum(0.,-after))>np.sum(np.maximum(0.,-original*self.s))*1.03:return
        import clearance
        face=min(clearance.gap(f,self.gun,f.weapon,f.weaponR,self.s) for f in self.clip.poses)
        if face<min(1.54,self.clip.meta.get('face_clearance_cm',1.54))-.042:return
        if move.max()>9.52 or speed.max()*self.hz>158.:
            self.outside_reach=True
            return
        if np.max(abs(x[:,3:]))>5.715:return
        self.phase=x
        self.clip.meta['face_clearance_cm']=round(float(face),4)
        return info

    def reset(self):
        for i,p in enumerate(self.clip.poses):
            p.p=self.fp[i].copy();p.r=self.fr[i].copy();p.weapon=self.g[i].copy()


def reach_motion(offsets,loop):
    """Measure displacement from the captured grip and step across the seam."""
    steps=np.diff(np.r_[offsets,offsets[:1]] if loop else offsets,axis=0)
    return np.linalg.norm(offsets,axis=1),np.linalg.norm(steps,axis=1)


def arm_risk(clip,cols):
    """Scale per-step turns, speed and signed reversals to watch thresholds."""
    from timing import vectors
    r=np.stack([f.r[cols[:,:3].ravel()] for f in clip.poses])
    if len(r)<3:return 0.
    rate=(len(r)-int(not clip.loop))/clip.duration
    extended=np.r_[r[-1:],r] if clip.loop else r
    omega=vectors(extended[1:]@extended[:-1].swapaxes(-1,-2))
    steps=np.degrees(np.linalg.norm(omega,axis=-1))
    increments=np.r_[omega,omega[:1]] if clip.loop else omega
    accel=np.degrees(np.linalg.norm(np.diff(increments,axis=0),axis=-1))*(rate/60.)**2
    return float(max(steps.max()/24.,steps.max()*rate/1680.,accel.max()/22.,
                     steps[0].max()/18. if clip.loop else 0.))


def fit(clip,show=False):
    if clip.gun<1 or clip.actor.kind!='biped':return
    model=Frame(clip)
    if len(model.ids)<98:return
    dist=model.near()
    if dist.min()>-.195:return
    model.model()
    old_meta=clip.meta.copy()
    record=model.solve(show=show)
    if record is None:
        model.reset()
        return
    risk=arm_risk(clip,model.cols)
    if risk>1.:
        # Solve from the same unmodified capture. Do not smooth a finished
        # pose, which would detach the hands and change the weapon contact.
        best=risk
        previous=[(f.p,f.r,f.weapon) for f in clip.poses]
        meta=clip.meta.copy()
        # A heavy sleeve can force a sudden swivel even with a fixed grip.
        # Start at rest. Only if that fails, seed the optimizer with the
        # low-frequency part of the accepted adjustment. Sliding grips get
        # a shorter first retry to preserve the reach during the stride.
        seeds=(0.,.021,.083) if model.limit else (0.,.065)
        def retry(sigma,guard):
            model.reset()
            clip.meta.clear()
            clip.meta.update(old_meta)
            alternate=Frame(clip,bounded=True)
            alternate.guard_reach=guard
            if sigma:
                alternate.phase=gaussian_filter1d(model.phase,sigma*model.hz,axis=0,
                                                  mode='wrap' if clip.loop else 'reflect')
            alternate.near()
            alternate.model()
            return alternate,alternate.solve(show=show)
        for sigma in seeds:
            if sigma and not model.phase.any():break
            alternate,candidate=retry(sigma,False)
            if candidate is None and alternate.outside_reach and clip.loop and not model.limit:
                alternate,candidate=retry(sigma,True)
            if candidate is None:continue
            after=arm_risk(clip,alternate.cols)
            if not after<best:continue
            record=dict(candidate,arm_risk_before=round(risk,3),arm_risk_after=round(after,3),
                        seed_seconds=sigma)
            if alternate.guard_reach:record['guided_reach']=True
            best=after
            previous=[(f.p,f.r,f.weapon) for f in clip.poses]
            meta=clip.meta.copy()
            if best<=1.:break
        # A failed optimization may have updated the trial pose. Reapply
        # the best candidate that passed every unmodified contact test.
        for f,(p,r,g) in zip(clip.poses,previous):
            f.p,f.r,f.weapon=p,r,g
        clip.meta.clear()
        clip.meta.update(meta)
    clip.meta['pad_fit']=record
    return record

def revise(key):
    from pathlib import Path
    import export,pose,json
    a=pose.Actor(json.loads((Path('assets')/key/'creature.json').read_text())['bind'])
    root=Path('runs')/key/'cut'
    for path in sorted(root.glob('*.json')):
        if json.loads(path.read_text())['weapon']<1:continue
        clip=export.load_clip(a,root,path.stem)
        result=fit(clip)
        import cuff
        front=cuff.fit(clip)
        if front:print(key,path.stem,'cuff',front,flush=True)
        if result or front:
            clip.store(root)
            print(key,path.stem,result,flush=True)


if __name__=='__main__':
    import argparse
    p=argparse.ArgumentParser()
    p.add_argument('keys',nargs='+')
    for key in p.parse_args().keys:revise(key)
