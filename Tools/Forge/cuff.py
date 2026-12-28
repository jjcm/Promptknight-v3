"""Preserve the moving support contact while clearing the inside of a sleeve.

The shoulder, wrist and elbow have a different line of reach for each
character. At reload the cuff can catch the rear grip despite the palm
staying in contact with the carrier. Roll about the actual contact patch,
then recover the nearest two-link pose on both sides of the detent.
"""
import numpy as np
from scipy.spatial.transform import Rotation
import mechanism,palmfit,pose
from inspect_motion import vertices


class Cuff:
    def __init__(self,clip):
        self.clip=clip
        self.g=clip.gun
        self.a=a=clip.actor
        self.p,self.r=clip.matrices()
        self.s,self.e,self.w,self.h=[a.index[name+'L'] for name in ('shoulder','elbow','wrist','palm')]
        self.scale=clip.poses[0].weaponS
        self.center=np.array([p.weapon for p in clip.poses])
        self.rot=np.array([p.weaponR for p in clip.poses])
        n=len(clip.poses)
        self.t=np.linspace(0.,1.,n)
        self.catch=mechanism.catch(self.t)
        self.travel=mechanism.timing(clip.name,clip.as_track())
        self.ids=np.flatnonzero(a.surface()['joints'][:,0]==self.e)
        self.hand,self.area=palmfit.samples(a,1)
        self.length=[a.length(k+'L') for k in ('elbow','wrist')]

    def local(self,p,r,ids):
        return (vertices(self.a,p,r,ids)-self.center[:,None])@self.rot/self.scale

    def distances(self,X):
        return palmfit.articulate(self.g,X,self.travel)*self.scale

    def contact(self):
        X=self.local(self.p,self.r,self.hand)
        shift=self.travel[:,0,None]*mechanism.TRAVEL[self.g,0]
        centered=X-shift[:,None]
        D=palmfit.part(self.g,1)(centered)*self.scale
        self.held=(self.catch>.987)&(self.travel[:,0]>.12)
        if not self.held.any():return False
        flow=np.exp(-np.square(D[self.held]/.394))*self.area
        if flow.sum()<.155:return False
        # The material point moves with the magazine in prop coordinates.
        place=np.einsum('ij,ijk->k',flow,centered[self.held])/flow.sum()
        self.pivot=self.center+np.einsum('ijk,ik->ij',self.rot,(place+shift)*self.scale)
        self.carrier=D[self.held].min(1)
        self.palm_depth=self.distances(X).min()
        return True

    def candidate(self,angle,outward=0.):
        p=self.p.copy()
        r=self.r.copy()
        s,e,w,h=self.s,self.e,self.w,self.h
        weights=mechanism.ease(.435,.991,self.catch)
        spin=self.rot@Rotation.from_rotvec(np.asarray(angle)*weights[:,None]).as_matrix()@self.rot.transpose(0,2,1)
        near,far=self.length
        for i in np.flatnonzero(weights>.00001):
            turn=spin[i]
            # A few millimetres of travel at the back of a glove can
            # free the cuff without letting go of the moving carrier.
            target=self.pivot[i]+turn@(p[i,w]-self.pivot[i])-self.rot[i,:,1]*(outward*weights[i])
            L=target-p[i,s]
            span=np.linalg.norm(L)
            if span<abs(near-far)+.021 or span>near+far-.021:return None
            direction=L/span
            bias=p[i,e]-p[i,s]
            pole=pose.unit(bias-direction*(bias@direction))
            step=(near*near+span*span-far*far)/(2.*span)
            joint=p[i,s]+step*direction+np.sqrt(max(0.,near*near-step*step))*pole
            r[i,s]=pose.axis(bias,joint-p[i,s])@r[i,s]
            r[i,e]=pose.axis(p[i,w]-p[i,e],target-joint)@r[i,e]
            r[i,w]=turn@r[i,w]
            r[i,h]=turn@r[i,h]
            p[i,e]=joint
            p[i,w]=target
            p[i,h]=target+r[i,w]@self.a.rel[h]
        return p,r

    def check(self,p,r):
        X=self.local(p,r,self.hand)
        part=X-self.travel[:,0,None,None]*mechanism.TRAVEL[self.g,0]
        d=palmfit.part(self.g,1)(part[self.held]).min(1)*self.scale
        impact=self.distances(X).min()
        if np.max(d)>max(.211,self.carrier.max()+.053):return
        if impact<min(-.494,self.palm_depth-.076):return
        gap=self.distances(self.local(p,r,self.ids)).min()
        return gap,impact,d.max()

    def solve(self,debug=False):
        if not len(self.ids) or self.travel is None:return
        base=self.distances(self.local(self.p,self.r,self.ids))
        start=base.min()
        if start>-.268 or not self.contact():return
        options=[]
        for vec in [[0.,0.,1.],[.24,.46,1.],[-.336,.591,1.],[.727,.418,.471]]:
            for step in [.126,.18,.068,-.102,-.155]:
                angle=pose.unit(np.array(vec))*step
                outward=abs(step)*1.819
                pose0=self.candidate(angle,outward)
                if not pose0:continue
                read=self.check(*pose0)
                if read is None:continue
                gap,impact,upper=read
                loss=max(0.,.19-gap)**2+.13*max(0.,-impact-.244)**2+.63*step**2
                if debug:print('trial',angle.round(2),np.round([gap,impact,upper,loss],4))
                if gap>start+.079:options.append((loss,gap,angle,outward,pose0))
        if not options:return
        _,gap,angle,outward,(p,r)=min(options,key=lambda x:x[0])
        for i,frame in enumerate(self.clip.poses):
            frame.p=p[i]
            frame.r=r[i]
        info=dict(before_cm=round(float(start),4),after_cm=round(float(gap),4),
                  shift_cm=round(outward,4),rotation_degrees=np.degrees(angle).round(3).tolist())
        self.clip.meta['cuff_fit']=info
        return info

def fit(clip,debug=False):
    if not clip.name.startswith('reload') or clip.actor.kind!='biped' or clip.gun<0:return
    if 'L' in clip.actor.aux.get('handFans',{}):return
    return Cuff(clip).solve(debug)
