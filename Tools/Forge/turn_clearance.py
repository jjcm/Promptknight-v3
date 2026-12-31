"""Restore a hidden arm or crossed step during an unarmed biped turn.

A turn can briefly hide one side from both cameras. Work in the moving
chest and pelvis frames. Do not replace the body's motion, smooth across
a loop boundary, or move the actor's head to follow an erroneous wrist.
"""
import numpy as np
from scipy.ndimage import maximum_filter1d
from timing import vectors,matrices,gaussian,interp,polar


def inverse(x):
    return x.swapaxes(-1,-2)


def steps(r):
    return np.rad2deg(np.linalg.norm(vectors(r[1:]@inverse(r[:-1])),axis=-1))


def extend(mask,seconds,hz):
    return maximum_filter1d(mask,2*round(seconds*hz)+1)


def envelope(mask,hz,pad,width):
    weight=gaussian(extend(mask.astype(float),pad,hz),width*hz)
    weight[0]=weight[-1]=0.
    return weight


def branch(a,node):
    selected={node}
    for j,parent in enumerate(a.parent):
        if parent in selected:selected.add(j)
    return sorted(selected)


def between_observations(rot,hidden,hz):
    # Never interpolate across an entire performance. Keep the measured
    # start and end poses, with reliable samples on both sides of a gap.
    n=len(rot)
    t=np.arange(n)
    hidden=hidden.copy()
    visible=t[~hidden]
    if len(visible)<2:return None
    hidden[:visible[0]]=False
    hidden[visible[-1]:]=False
    left=np.maximum.accumulate(np.where(hidden,0,t))
    right=np.minimum.accumulate(np.where(hidden,n-1,t)[::-1])[::-1]
    hidden&=(right-left)<=min(n*.54,.68*hz)
    if not hidden.any():return None
    alpha=(t-left)/np.maximum(1,right-left)
    goal=rot.copy()
    goal[hidden]=interp(rot[left[hidden]],rot[right[hidden]],alpha[hidden])
    return interp(rot,polar(gaussian(goal,.047*hz)),envelope(hidden,hz,.080,.047))


def positions(a,p,r,joints):
    # Use forward kinematics so the test sees the effects of the collar,
    # ankle roll and long sleeves instead of judging each local angle alone.
    q=p.copy()
    for j in joints:
        parent=a.parent[j]
        q[:,j]=q[:,parent]+r[:,parent]@a.rel[j]
    return q


def quality(a,p,r,base,joints,sign,span,arm):
    inv=inverse(r[:,base])
    at=np.einsum('bij,bkj->bki',inv,p[:,joints]-p[:,base,None])/span
    velocity=np.linalg.norm(np.diff(at,axis=0),axis=-1)
    rel=inverse(r[:,a.parent[joints]])@r[:,joints]
    if arm:
        # Ignore the hand when it is actually reaching out in front.
        proximity=np.clip((1.18-abs(at[:,-2:,0]))/.42,0.,1.)
        inside=np.maximum(0.,np.array([.77,.68])-sign*at[:,-2:,1])*proximity
    else:
        inside=np.maximum(0.,np.array([.65,.75,.5])[:len(joints)-1]-sign*at[:,1:,1])
    return np.array([inside.max(),inside.mean(),velocity.max(),
                     steps(inv[:,None]@r[:,joints]).max(),steps(rel).max()])


def improves(old,new):
    # A small tolerance allows roundoff and sub-centimetre adjustments.
    # Never trade less twisting for an arm buried in the chest or a kick.
    limits=np.array([.012,.002,.012,.25,.25])
    return bool(np.all(new<=old+limits) and np.any(new<old-limits))


def arms(a,p,r,hz):
    chest=a.index['chest']
    ribs=r[:,chest]
    local=inverse(ribs)
    flags={}
    for sign,side in [(1,'R'),(-1,'L')]:
        if 'clavicle'+side not in a.index:continue
        c,s,e,w=[a.index[k+side] for k in ('clavicle','shoulder','elbow','wrist')]
        span=abs(a.p[s,1]-a.p[chest,1])
        if span<=1.e-4:continue
        chain=branch(a,c)
        before=r.copy()
        changed={}
        collar=local@r[:,c]
        step=steps(collar)
        # A rotation passing through pi can flip a constrained collar from
        # one stop to the other. Correct this in the already limited frame.
        flips=step>16.
        if flips.any():
            gain=envelope(np.r_[0.,flips],hz,.086,.034)
            goal=matrices(gaussian(vectors(collar),.044*hz))
            candidate=interp(collar,goal,gain)
            if steps(candidate).max()<step.max():
                r[1:-1,c]=(ribs@candidate)[1:-1]
                changed['collar_step_deg']=round(float(step.max()),2)

        shoulder=local@r[:,s]
        elbow=np.einsum('bij,bj->bi',local,p[:,e]-p[:,chest])/span
        wrist=np.einsum('bij,bj->bi',local,p[:,w]-p[:,chest])/span
        # Reaching forward or across the body is allowed. Require both a
        # rapid orientation change and a joint inside the lateral envelope.
        def intrusion(arm,hand,depth):
            return (((sign*elbow[:,1]<arm)&(abs(elbow[:,0])<depth))|
                    ((sign*wrist[:,1]<hand)&(abs(wrist[:,0])<depth)))
        velocity=steps(shoulder)
        fast=extend(np.r_[0.,velocity],.10,hz)>17.
        suspect=intrusion(.77,.68,1.16)&fast
        if suspect.any():
            near=extend(suspect,.164,hz)
            hidden=extend(near&intrusion(.93,.81,1.20),.050,hz)
            hidden|=near&(np.linalg.norm(vectors(shoulder),axis=1)>2.18)
            candidate=between_observations(shoulder,hidden,hz)
            if candidate is not None and steps(candidate).max()<velocity.max():
                # Rotate the whole branch. Preserve the filmed elbow flexion,
                # forearm roll, hand gesture and all finger rotations.
                adjust=ribs@candidate@inverse(r[:,s])
                for j in branch(a,s):
                    r[1:-1,j]=(adjust@r[:,j])[1:-1]
                changed['hidden_samples']=int(hidden.sum())
        if changed:
            joints=[c,s,e,w]
            after=positions(a,p,r,chain)
            old=quality(a,p,before,chest,joints,sign,span,True)
            new=quality(a,after,r,chest,joints,sign,span,True)
            if improves(old,new):flags[side]=changed
            else:r[:,chain]=before[:,chain]
    return flags


def feet_apart(a,after,r,root,ankle,toe,sign,span,gain,hz):
    from pivot import yaw
    frame=r[:,root]
    local=inverse(frame)
    origin=np.einsum('bij,bj->bi',local,after[:,ankle]-after[:,root])
    foot=np.einsum('bij,bj->bi',local,after[:,toe]-after[:,ankle])
    # An inward-pointing shoe can still cross the centre after the ankle
    # clears. Rotate it only as far as needed. Skip a backward-facing foot.
    radius=np.linalg.norm(foot[:,:2],axis=1)
    target=(.18*span-sign*origin[:,1])/np.maximum(radius,1.e-5)
    yaw_error=np.arcsin(np.clip(target,-1.,1.))-np.arctan2(sign*foot[:,1],foot[:,0])
    shift=np.where((foot[:,0]>0.)&(radius>.10*span),np.clip(yaw_error,0.,.42),0.)
    if shift.max()<1.e-5:return
    adjust=frame@yaw(sign*gain*gaussian(shift,.038*hz))@local
    for j in branch(a,ankle):
        r[1:-1,j]=(adjust@r[:,j])[1:-1]


def stance(a,p,r,hz):
    from pivot import smooth_limit,yaw,heading,swing
    root=a.index['pelvis']
    pelvis=r[:,root]
    local=inverse(pelvis)
    legs=[[a.index[k+side] for k in ('hip','knee','ankle')] for side in 'RL']
    span=.5*abs(a.p[legs[0][0],1]-a.p[legs[1][0],1])
    if span<=1.e-4:return {}
    pos=np.einsum('bij,bskj->bski',local,p[:,legs]-p[:,root,None,None,:])
    side=pos[:,:,2,1]*np.array([1.,-1.])
    across=side.min(1)<0.
    if not across.any():return {}
    bad=(side.min(1)<.72*span)&extend(across,.26,hz)
    gain=envelope(bad,hz,.072,.056)
    delta=pos[:,:,1:]-pos[:,:,:1]
    lengths=np.linalg.norm(delta[:,:,:,1:],axis=3)
    if lengths.min()<.42*span:return {}
    # Find the minimum joint opening that puts the knee and ankle on
    # the observed side. Keep sagittal travel, soften excessive ankle roll,
    # then let the existing sole sweep establish ground contact.
    previous=r.copy()
    accepted=False
    for col,(sign,leg) in enumerate(zip((1,-1),legs)):
        chain=branch(a,leg[0])
        y,z=sign*delta[:,col,:,1],-delta[:,col,:,2]
        target=np.arcsin(np.clip(np.array([-.27,-.15])*span/lengths[:,col],-.99,.99))
        amount=np.maximum((target-np.arctan2(y,z)).max(1),0.)
        arc=np.zeros((len(p),3))
        arc[:,0]=sign*gaussian(amount,hz*.027)
        bias=matrices(arc)
        for i,j in enumerate(leg):
            prev=local@r[:,j]
            if i==2:
                goal=yaw(smooth_limit(heading(prev),.33,.67))@swing(prev,.55)
            else:
                straight=bias@prev
                angle=heading(straight)
                goal=straight@yaw(smooth_limit(angle,.3,.58)-angle)
            dest=polar(gaussian(goal,hz*.035))
            moved=pelvis@interp(prev,dest,gain)
            if i==2:
                adjust=moved@inverse(r[:,j])
                for child in branch(a,j)[1:]:
                    r[1:-1,child]=(adjust@r[:,child])[1:-1]
            r[1:-1,j]=moved[1:-1]
        toe=a.index.get('toe'+'RL'[col])
        check=leg+([toe] if toe in chain else [])
        after=positions(a,p,r,chain)
        if toe in chain and (side[:,col]<0.).any():
            feet_apart(a,after,r,root,leg[-1],toe,sign,span,gain,hz)
            after=positions(a,p,r,chain)
        old=quality(a,p,previous,root,check,sign,span,False)
        new=quality(a,after,r,root,check,sign,span,False)
        if improves(old,new) and new[1]<old[1]:accepted=True
        else:r[:,chain]=previous[:,chain]
    return {'crossed_samples':int(across.sum())} if accepted else {}


def refine(clip):
    if (clip.name!='turn' or clip.actor.kind!='biped' or clip.gun>=0 or clip.loop or
            'turn_clearance' in clip.meta or len(clip.poses)<8 or clip.duration<=0):return
    a=clip.actor
    baseline,rot=clip.matrices()
    hz=(len(rot)-1)/clip.duration
    arm=arms(a,baseline,rot,hz)
    legs=stance(a,baseline,rot,hz)
    if not arm and not legs:return
    for f,q in zip(clip.poses,rot):
        f.r=q
        f.fk()
    clip.meta['turn_clearance']=dict(arms=arm,**legs)
