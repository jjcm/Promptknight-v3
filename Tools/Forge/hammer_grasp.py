"""Fit an opposed power grip to the final skinned digits of a two-handed tool.

The shaft is aligned to the row of knuckles rather than a projectile axis.
Work in the palm frame (forward, thumbward, inward) at unit prop scale. A
matrix maps the rotating phalanges directly to sleeve-free skinned points.
The solve only needs to run once per hand, not per frame of the performance.
"""
import numpy as np
from scipy.optimize import minimize


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1.e-9)


def turn(a,b):
    """Columns of Rz(a) Ry(-b), plus partials, over parallel phalanges."""
    x,y=np.cos(a),np.sin(a)
    c,s=np.cos(b),np.sin(b)
    z=np.zeros_like(x)
    return tuple(np.stack(m,1).reshape(-1,3,3) for m in (
        (x*c,-y,-x*s,y*c,x,-y*s,s,z,c),
        (-y*c,-x,y*s,x*c,-y,-x*s,z,z,z),
        (-x*s,z,-x*c,-y*s,z,-y*c,c,z,-s)))


def prepare(arm,scale):
    a=arm.a
    fingers=np.array(arm.digits)
    if len(fingers) not in (12,15) or not a.names[fingers[0]].startswith('finger'):return
    chain=fingers.reshape(-1,3)
    if not ((a.parent[chain[:,0]]==arm.pa).all() and (a.parent[chain[:,1:]]==chain[:,:2]).all()):return
    wr=a.rest[arm.wr]
    anchors=a.rest[chain]
    x=unit(anchors[1:,-1].mean(0)-wr)
    y=anchors[1,0]-anchors[-1,0]
    y=unit(y-x*(x@y))
    basis=np.stack([x,y,np.cross(x,y)*arm.sign],1)
    if abs(np.linalg.det(basis))<.999:return
    pts=(a.pos[arm.ids]-wr)@basis/scale
    bone=(anchors-wr)@basis/scale
    parents=a.bones[arm.ids]
    w=a.weights[arm.ids]
    influence=((parents[:,:,None]==fingers[None,None])*w[:,:,None]).sum(1)
    # Infer the distal axis using its actual fleshy end. Surface weighting
    # keeps UV seam duplicates and individual nail caps from dominating.
    chain_length=np.linalg.norm(np.diff(bone,axis=1),axis=2)
    tail=unit(bone[:,2]-bone[:,1])
    for j,row in enumerate(chain):
        group=(influence[:,3*j+2]>.48)
        if group.sum()<6:continue
        v=pts[group]-bone[j,2]
        d=v@tail[j]
        q=unit(v[d>=np.percentile(d,70.)].mean(0))
        if q@tail[j]>.65:tail[j]=unit(tail[j]+q)
    if chain_length.min()<.1:return
    orient=np.concatenate([unit(np.diff(bone,axis=1)),tail[:,None]],axis=1).reshape(-1,3)
    neutral=turn(np.arctan2(orient[:,1],orient[:,0]),np.arcsin(orient[:,2].clip(-1,1)))[0].transpose(0,2,1)
    reach=float(bone[1:,0,0].mean())
    width=np.ptp(bone[1:,0,1])
    if reach<3.4 or width<2.2:return
    # Sample one point in each small volume and limit this solve's cost.
    use=np.unique(np.rint(pts/.255).astype('i'),axis=0,return_index=True)[1]
    if len(use)>1690:use=use[np.linspace(0,len(use)-1,1690,dtype=int)]
    pts=pts[use]
    weights=influence[use].reshape(len(use),len(chain),3)
    # Each joint moves its own weighted surface vertices and carries all
    # children with it. The upstream pivot contributions depend only on
    # the bind geometry and are fixed during optimisation.
    arm_vec=pts[:,None,None]-bone
    matrix=arm_vec*weights[...,None]
    matrix[:,:,:2]+=np.diff(bone,axis=1)*np.stack([weights[:,:,1:].sum(2),weights[:,:,2]],axis=2)[...,None]
    fixed=pts*(1.-weights.sum((1,2)))[:,None]+weights.sum(2)@bone[:,0]
    matrix=matrix.reshape(len(pts),-1)
    return basis,neutral,bone,reach,width,fixed,matrix,weights


def grip(arm,scale):
    params=prepare(arm,scale)
    if params is None:return
    basis,neutral,bone,reach,width,fixed,matrix,weights=params
    count=len(bone)-1
    length=len(neutral)
    # Angles are expressed in radians. Fingers bend at the base, middle
    # and distal joints. The thumb can oppose at the saddle independently.
    thumb=np.array([[1.21,.86],[.59,1.12],[-.52,.89]])
    base=np.tile([.87,1.23,.79],(count,1))
    side=np.linspace(.015,-.04,count)
    tip=bone[1:,0].mean(0)
    guess=np.r_[tip[0]-.22*reach,tip[2]+2.4+.169*reach,.0,.0,thumb.ravel(),base.ravel(),side]
    palm=unit(arm.a.offset[arm.pa]@basis)
    slope=.19 if arm.sign==1 else .5
    guess[2]=np.clip((slope-palm[1])/max(.7,palm[0]),-.12,.67)
    limits=[(.36*reach,reach*1.25),(tip[2]+2.45,tip[2]+12.3),(-.18,.72),(-.27,.27),
            (.25,1.75),(.14,1.38),(-1.6,1.48),(.3,1.45),(-1.85,.87),(-.6,1.52)]
    limits+=[(.01,1.63),(.23,1.88),(.05,1.46)]*count+[(-.23,.23)]*count
    cost=np.r_[[.14,.145,6.5,2.45],[.28,.32,.19,.23,.2,.24],np.tile([.33,.31,.35],count),np.full(count,1.2)]
    touch=weights.max(2).sum(1)
    # Encourage grip on every digit and the inside of the palm. Harder
    # penalties apply to contact embedded beyond the leather wrapping.
    attraction=(.12+touch)*np.clip(fixed[:,0]/reach+touch+.04,0.,1.)
    attraction/=attraction.sum()
    factor=29./len(matrix)
    def pose(v):
        th=v[4:10].reshape(3,2)
        bend=np.cumsum(v[10:-count].reshape(count,3),axis=1).ravel()
        yaw=np.repeat(v[-count:],3)
        deformed=turn(np.r_[th[:,0],yaw],np.r_[th[:,1],bend])
        return tuple(r@neutral for r in deformed)
    def loss(v):
        twist,dyaw,dflex=pose(v)
        angles=twist.swapaxes(1,2).reshape(-1,3)
        samples=fixed+matrix@angles
        # Orthogonal distance to the inclined shaft line, keeping the
        # forearm in line with the grasp across the entire backswing.
        x,y,z=samples.T
        t=((x-v[0])*v[2]+y+(z-v[1])*v[3])/(1.+v[2]**2+v[3]**2)
        u=x-v[0]-v[2]*t
        w=z-v[1]-v[3]*t
        d=np.sqrt(u*u+w*w+(y-t)**2+.0001)
        gap=d-2.65
        delta=np.minimum(0.,gap+.29)
        error=np.sqrt(1.+(gap/2.)**2)
        hard=np.minimum(0.,gap+.63)
        value=(attraction@(error-1.))+factor*(delta@delta)+.27*(hard@hard)
        dr=(attraction*gap/(4.*error)+2.*factor*delta+.54*hard)/d
        dx,dz=u*dr,w*dr
        force=np.stack([dx,-v[2]*dx-v[3]*dz,dz],1)
        grad=np.zeros_like(v)
        grad[:4]=[-dx.sum(),-dz.sum(),-dx@t,-dz@t]
        back=(matrix.T@force).reshape(length,3,3).transpose(0,2,1)
        ta=np.sum(back*dyaw,axis=(1,2))
        tb=np.sum(back*dflex,axis=(1,2))
        grad[4:10]=np.stack([ta[:3],tb[:3]],1).ravel()
        grad[10:-count]=np.cumsum(tb[3:].reshape(count,3)[:,::-1],1)[:,::-1].ravel()
        grad[-count:]=ta[3:].reshape(count,3).sum(1)
        # Soft limits discourage reverse bends and crossed fingers.
        penalty=cost*(v-guess)
        strength=.085
        value+=strength*(penalty@penalty)
        grad+=2*strength*cost*penalty
        return value,grad
    # In a high-volume mitten there can be a false minimum inside the
    # knuckle row. Also approach from the open side of the hand.
    trial=guess.copy()
    trial[0]+=.182*reach
    trial[1]=min(limits[1][1],tip[2]+3.2+.361*reach)
    trial[10:-count]=np.tile([.72,1.08,.68],count)
    high=trial.copy()
    high[0]-=.33*reach
    high[1]+=.68
    forward=trial.copy()
    forward[:2]=[1.13*reach,tip[2]+7.8]
    forward[10:-count]=np.tile([.34,.82,.54],count)
    near=trial.copy()
    near[:2]=[.72*reach,tip[2]+9.4]
    near[10:-count]=np.tile([1.12,.9,.53],count)
    def find(x):
        return minimize(loss,x,jac=True,bounds=limits,method='L-BFGS-B',options={'maxiter':105,'ftol':1.e-8})
    first=find(guess)
    if first.fun>.82:
        first=min([first,find(trial),find(high)],key=lambda q:q.fun)
    if first.fun>1.35:
        first=min([first,find(near),find(forward)],key=lambda q:q.fun)
    v=first.x
    turns=pose(v)[0]
    # Convert component-space channels into local joint rotations.
    world=basis@turns@basis.T
    local=world.copy()
    for j in range(len(local)):
        if j%3:local[j]=world[j-1].T@world[j]
    axis=unit(basis@np.array([v[2],1.,v[3]]))
    y=unit(np.cross(axis,basis[:,0]))
    frame=np.stack([np.cross(y,axis),y,axis])
    pivot=frame@basis@np.array([v[0],0.,v[1]])*scale
    return frame,-pivot,local
