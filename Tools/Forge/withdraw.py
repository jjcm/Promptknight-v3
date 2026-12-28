"""Clearance for a moving support hand on the captured reload.

The inside of a bent finger or a sucker at the tip of a coil can be on the
opposite side of a fore-end from its wrist. Pulling the wrist directly out
then pushes the tip through the prop. Refine the *sweep* of the contact
frame and solve all links again. The two seated poses and their velocities
are fixed. No part of the filmed weapon trajectory is overwritten here.
"""
import numpy as np
from scipy.spatial.transform import Rotation
from scipy.optimize import minimize
from scipy.ndimage import map_coordinates
import mechanism,palmfit
from inspect_motion import vertices

def basis(t):
    # Four smooth controls, symmetric in time for the return. Normalized
    # phase has zero velocity on the fore-end and on the sliding carrier.
    u=mechanism.catch(t)
    v=1.-u
    return np.stack((v**3,3.*u*v*v,3.*u*u*v,u**3),axis=1)*(4.*u*v)[:,None]

def refine(clip):
    a=clip.actor
    g=clip.gun
    ids,weight=palmfit.samples(a,1)
    joint=palmfit.group(a,1)[1]
    m=a.surface()
    if a.kind=='radial':
        # The entry tangent follows the shoulder, separately from the tip.
        w=m['weights'][ids]*np.isin(m['joints'][ids],palmfit.group(a,1)[1:])
        weight=weight*np.clip(w.sum(1)*1.24,0.,1.)
    p,r=clip.matrices()
    t=np.linspace(0.,1.,len(p))
    rel=basis(t)
    samples=np.flatnonzero((rel.sum(1)>.034)&(mechanism.detent(t,g)<.025))
    if not len(samples):return
    if len(samples)>40:samples=samples[np.rint(np.linspace(0,len(samples)-1,40)).astype(int)]
    scale=clip.poses[0].weaponS
    frames=[clip.poses[i] for i in samples]
    align=np.stack([q.weaponR for q in frames])
    center=np.stack([q.weapon for q in frames])
    xyz=vertices(a,p[samples],r[samples],ids)
    if clip.meta.get('fingers',{}).get('L'):
        # Predict the baked phalanges as they unfold and take the latch.
        # With a large open hand the resting fingers lie on a completely
        # different side of the fore-end from their loaded position.
        import phalanges
        h=phalanges.basis(a,1)
        settings=clip.meta['fingers']['L']
        angles=phalanges.recover(h,settings,t[samples])
        for row,spin,i in zip(xyz,h.rotations(angles),samples):
            row+=(h.place(spin)-h.rest)@(r[i,joint]@h.hand).T
    local=np.einsum('fji,fjk->fik',align,xyz.swapaxes(1,2)-center[:,:,None]).swapaxes(1,2)/scale
    pivot=np.einsum('fji,fj->fi',align,p[samples,joint]-center)/scale
    field=palmfit.shell(g)
    d=field(local)
    articulated='L' in clip.meta.get('fingers',{})
    if d.min()*scale>(-.52 if articulated else -.92):return
    candidate=(d.min(0)<5.8)&(weight>1.e-5)
    if not candidate.any():return
    # Approximate the visible patch by area-weighted samples. Keep each
    # cell's most constrained point, rather than the centroid of its chart.
    active=np.flatnonzero(candidate)
    coord=m['v'][ids[active]]/max(.39,.55*scale)
    u,group=np.unique(np.rint(coord),axis=0,return_inverse=True)
    group=group.ravel()
    rank=np.argsort(d[:,active].min(0))
    picked=np.empty(len(u),int)
    picked[group[rank[::-1]]]=active[rank[::-1]]
    area=np.minimum(3.,np.bincount(group,weights=weight[active]))
    delta=local[:,picked]-pivot[:,None]
    mat=rel[samples]
    cap=np.array([6.,10.,11.,.7,.7,.7])
    def loss(x):
        controls=x.reshape(-1,6)*cap
        move=mat@controls
        orient=Rotation.from_rotvec(move[:,3:]).as_matrix()
        vec=delta@orient.swapaxes(1,2)
        pts=vec+(pivot+move[:,:3])[:,None]
        uv=((pts-field.start)/field.step).reshape(-1,3).T
        values=map_coordinates(field.field,uv,order=1,mode='constant',cval=20.,prefilter=False)
        depth=np.minimum(0.,values.reshape(len(pts),-1)*scale+(.235 if articulated else .54))
        # A small area of knuckle compression is preferable to a gap under
        # the grip. Penalize deep intersections even on very small patches.
        cost=np.sum((depth**2+.34*depth**4)*(area+.054))/len(pts)
        gradient=np.zeros_like(pts)
        mask=depth.ravel()<0.
        if mask.any():
            w=uv[:,mask]
            diff=np.empty((mask.sum(),3))
            for axis in range(3):
                step=np.eye(3)[:,axis,None]*.55
                diff[:,axis]=(map_coordinates(field.field,w+step,order=1,mode='nearest',prefilter=False)-
                              map_coordinates(field.field,w-step,order=1,mode='nearest',prefilter=False))/(1.1*field.step)
            factor=(2.*depth+1.36*depth**3)*(area+.054)*(scale/len(pts))
            gradient.reshape(-1,3)[mask]=diff*factor.ravel()[mask,None]
        torque=np.cross(vec,gradient).sum(1)
        # Left Jacobian transports the spatial torque to exponential coords.
        turn=move[:,3:]
        th=np.maximum(np.linalg.norm(turn,axis=1,keepdims=True),.0001)
        side=np.cross(turn,torque)
        torque=torque-((1.-np.cos(th))/th**2)*side+((th-np.sin(th))/th**3)*np.cross(turn,side)
        grad=(mat.T@np.column_stack([gradient.sum(1),torque]))*cap
        raw=x.reshape(-1,6)
        diff=np.diff(raw,axis=0)
        cost+=.034*np.sum(x*x)+.124*np.sum(diff*diff)
        grad+=.068*raw
        grad[:-1]-=.248*diff
        grad[1:]+=.248*diff
        return float(cost),grad.ravel()
    flat=np.zeros(24)
    init,_=loss(flat)
    if init<(.000035 if articulated else .015):return
    def solve(x):
        return minimize(loss,x,jac=True,method='L-BFGS-B',bounds=[(-1.,1.)]*24,
                        options=dict(maxiter=31,ftol=.00017,gtol=.00035,maxls=13))
    best=solve(flat)
    if best.fun>.077:
        for dy,dz,rx in [(.24,-.68,-.35),(-.53,-.61,.38),(0.,-.97,-.14)]:
            start=flat.reshape(-1,6).copy()
            start[:,:]=[0.,dy,dz,rx,0.,0.]
            alt=solve(start.ravel())
            if alt.fun<best.fun:best=alt
            if best.fun<.042:break
    if best.fun>=init*.974:return
    change=rel@(best.x.reshape(-1,6)*cap)
    clip.meta['withdrawal']=dict(original=round(init,5),refined=round(float(best.fun),5),
         movement_cm=round(float(np.linalg.norm(change[:,:3],axis=1).max()*scale),4),
         roll_deg=round(float(np.degrees(np.linalg.norm(change[:,3:],axis=1)).max()),3))
    return change[:,:3],Rotation.from_rotvec(change[:,3:]).as_matrix()
