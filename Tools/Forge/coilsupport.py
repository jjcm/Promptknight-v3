"""Distribute contact along the underside of a coiled or extended body.

The original rig, link lengths and take clock are fixed. At each sample,
allow one shared height adjustment and one pitch for each intervertebral
link, in *world* space. A wave in yaw is free to pass along the back.
"""
import numpy as np
from timing import matrices,gaussian


class Spine:
    def __init__(self,a):
        self.a=a
        # The raised neck branches away at the first link. Its rotation
        # never propagates into the tail after the split.
        self.bones=b=np.r_[0,[a.index['tail%d'%i] for i in range(13)]]
        assert np.all(np.asarray(a.parent)[b[1:]]==b[:-1])
        self.links=np.diff(a.p[b],axis=0)
        m=a.surface()
        main=m['joints'][np.arange(len(m['v'])),np.argmax(m['weights'],axis=1)]
        # Sample the lower convex envelope and low spots at regular
        # intervals. A knot or a heavy ornament is part of the surface.
        theta=np.arange(16)*np.pi/8.
        rays=np.array([[s*np.cos(t),s*np.sin(t),1.] for t in theta for s in (.15,.51,1.27)])
        selected=[]
        self.zones=[]
        for k,j in enumerate(b):
            ids=np.flatnonzero(main==j)
            if not len(ids):continue
            xyz=m['v'][ids]
            lower=np.argmin(xyz@rays.T,axis=0)
            order=xyz[:,2].argsort()
            _,tiling=np.unique(np.floor(xyz[order,:2]/3.),axis=0,return_index=True)
            corners=order[tiling]
            corners=corners[xyz[corners,2]<np.min(xyz[:,2])+6.6]
            selected.append(ids[np.unique(np.r_[lower,corners])])
            self.zones.append(k)
        count=max(map(len,selected))
        use=np.stack([np.pad(f,(0,count-len(f)),mode='edge') for f in selected])
        self.v=m['v'][use]
        self.j=m['joints'][use].astype(int)
        self.w=m['weights'][use]
        self.chain=np.full(len(a.p),-1)
        self.chain[b]=np.arange(len(b))
        self.heights=np.min(self.v[:,:,2],axis=1)
        self.ends=np.arange(len(self.zones))[None,:]

    def minimum(self,p,r):
        zrot=r[:,:,2]
        zoff=p[:,:,2]-np.einsum('tbj,bj->tb',zrot,self.a.p)
        height=np.zeros((len(r),*self.j.shape[:2]))
        for i in range(4):
            q=self.j[:,:,i]
            height+=self.w[None,:,:,i]*(np.einsum('tsdj,sdj->tsd',zrot[:,q],self.v)+zoff[:,q])
        pick=height.argmin(2)
        return height[np.arange(len(r))[:,None],self.ends,pick],pick

    def derivative(self,p,r,pick,axis):
        # Changing a global angle translates every downstream link by
        # the same amount. At the pivot use the actual four-influence
        # skinning equation, including the fraction shared with a parent.
        b=self.bones
        q=self.j[self.ends,pick]
        weights=self.w[self.ends,pick]
        xyz=self.v[self.ends,pick]
        labels=self.chain[q]
        # Row 2 of the infinitesimal rotation about each pitch axis.
        dz=np.stack([-axis[:,:,1],axis[:,:,0],axis[:,:,2]*0.],axis=-1)
        lever=np.sum(np.diff(p[:,b],axis=1)*dz,axis=-1)
        ids=np.arange(len(b)-1)
        after=np.sum((labels[:,:,:,None]>ids)*weights[:,:,:,None],axis=2)
        diff=after*lever[:,None]
        # A few proximal belly vertices have weights on the other
        # branch. Its first link shares the pelvis rotation, but not
        # the lever from the pelvis to tail0.
        root=p[:,self.a.index['rise0']]-p[:,0]
        neck=np.sum(dz[:,0]*root,axis=1)
        diff[:,:,0]+=np.sum((labels<0)*weights,axis=2)*neck[:,None]
        for i in range(4):
            idx=q[:,:,i]
            rotation=r[np.arange(len(r))[:,None],idx]
            offset=np.einsum('tsij,tsj->tsi',rotation,xyz-self.a.p[idx])
            value=np.einsum('tsj,tkj->tsk',offset,dz)
            diff+=(labels[:,:,i,None]==ids)*weights[:,:,i,None]*value
        return np.concatenate((np.ones((*diff.shape[:2],1)),diff),axis=2)

    def settle(self,clip,key):
        a=self.a
        n=len(clip.poses)
        b=self.bones
        orig,rotation=clip.matrices()
        p,r=orig.copy(),rotation.copy()
        link=np.diff(orig[:,b],axis=1)
        axis=np.stack([link[:,:,1],-link[:,:,0],link[:,:,0]*0.],axis=2)
        axis/=np.maximum(1.e-6,np.linalg.norm(axis,axis=2,keepdims=True))
        # Keep natural lifting of a tip or a loop, especially during
        # gestures. The group bearing a ring should not be the only
        # thing holding the rest of the body above the floor.
        low,_=self.minimum(p,r)
        reference=orig[:,0,2,None]-a.p[0,2]+self.heights
        lift=low-reference
        weight=.41 if key in ("win","down") else .19
        desired=.24+weight*np.maximum(0.,lift-.75)
        off=np.maximum(0.,self.heights-np.percentile(self.heights,55)-1.2)
        # A sculpt with an arched back can have most of its underside
        # above its head-end support in the rest pose. Reaching the floor
        # then needs much more than a few degrees of pitch at the first
        # mobile links. Estimate this from that actor's own underside.
        pitch=.211
        if len(self.heights)==len(b):
            rise=np.abs(np.diff(self.heights))
            step=np.maximum(1.,np.linalg.norm(self.links[:,:2],axis=-1))
            pitch=np.clip(1.06*np.arctan2(rise,step)+.18,.211,.68)
        desired+=off*.072
        strength=np.clip(1.-off/21.,.12,1.)
        desired=gaussian(desired,1.15,clip.loop)
        state=np.zeros((n,len(b)))
        regularizer=np.diag(np.r_[.015,np.full(len(b)-1,3.17**2)])
        # Penalize bending neighbouring pitches in opposite directions.
        d=np.diff(np.eye(len(b)),axis=0)[1:]
        regularizer+=3.2**2*d.T@d
        from feet import softlimit
        for _ in range(4):
            low,pick=self.minimum(p,r)
            J=self.derivative(p,r,pick,axis)
            t=desired-low+np.einsum('tij,tj->ti',J,state)
            JW=J.transpose(0,2,1)*strength
            rhs=JW@t[:,:,None]
            step=np.linalg.solve(JW@J+regularizer,rhs)[:,:,0]
            step[:,1:]=softlimit(step[:,1:],-pitch,pitch,pitch*.26)
            step[:,0]=np.clip(step[:,0],-18.,18.)
            state=gaussian(step,min(2.3,max(.9,.026*n/clip.duration)),clip.loop)
            r[:,b[:-1]]=matrices(axis*state[:,1:,None])@rotation[:,b[:-1]]
            p[:,0]=orig[:,0]
            p[:,0,2]+=state[:,0]
            for j in range(1,len(a.p)):
                k=a.parent[j]
                p[:,j]=p[:,k]+r[:,k]@a.rel[j]
        for j,row in enumerate(clip.poses):
            row.p[:]=p[j]
            row.r[:]=r[j]
        clip.meta['support']=dict(stations=len(self.zones),
             angle_deg=round(float(np.degrees(np.abs(state[:,1:]).max())),4))


def settle(clip,key):
    a=clip.actor
    if not hasattr(a,'spine_contact'):a.spine_contact=Spine(a)
    a.spine_contact.settle(clip,key)
