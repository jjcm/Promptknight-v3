"""Contact constraints on top of a recovered gait.

During stance the planted contact moves exactly opposite to world travel. Roll
about an actual point of the skinned sole and adjust the pelvis before applying
IK. During swing retain the measured path, torsion and timing of the video.
"""
import numpy as np
from scipy.spatial import ConvexHull
from scipy.ndimage import maximum_filter1d
import pose
from pose import unit,mix,ease,axis,rx,ry,rz,I,blendrot
from timing import periodic_delta,gaussian,matrices,vectors

def softlimit(v,lo,hi,band=.15):
    u=np.maximum(0,v-hi+band)
    v=np.minimum(v,hi-band)+band*np.tanh(u/band)
    u=np.maximum(0,lo+band-v)
    return np.maximum(v,lo+band)-band*np.tanh(u/band)

class Sole:
    """A rigid support hull for the visible boot. Preserve its actual offset
    from the ankle even for asymmetric footwear, oversized shoes and paw pads."""
    def __init__(self,a,end,children=()):
        m=a.surface()
        x=(np.isin(m['joints'],[a.index[n] for n in (end,*children)])*m['weights']).sum(1)
        v=m['v'][x>.66].astype(float)
        if len(v)<8:raise RuntimeError('No support vertices for '+end)
        v=v-a.at(end)
        self.hull=v[ConvexHull(v).vertices] if len(v)>15 else v
        self.floor=float(self.hull[:,2].min())
        self.origin=a.at(end)
    def height(self,R):
        return -np.min(self.hull@R[2])
    def roll(self,N,R):
        # Rotate the boot about the supporting point, not about its ankle.
        lo=self.hull@R[2]
        weights=np.exp(-(lo-lo.min())/.095)
        pivot=weights@self.hull/weights.sum()
        correction=(N-R)@pivot
        correction[2]=self.height(R)
        return correction

def get_sole(a,name,children=()):
    if not hasattr(a,'soles'):a.soles={}
    if name not in a.soles:a.soles[name]=Sole(a,name,children)
    return a.soles[name]

def smoother_min(z,sigma,periodic=True,*,centered=False):
    # Round the bottom of a reach constraint. The output must remain below z.
    soft=gaussian(z,sigma,periodic)
    span=max(3,round(sigma*1.6))
    if centered:span|=1
    for j in range(3):
        deficit=np.maximum(0.,soft-z)
        soft-=gaussian(maximum_filter1d(deficit,span,mode='wrap' if periodic else 'nearest'),
                       sigma*.7,periodic)
    return np.minimum(z,soft)

def reach_curve(rows,goals,periodic=True,sigma=1.7,extension=.987,*,max_drop=.285,centered=False):
    """Compute permissible root height for each supporting chain. Smooth the
    maximum downward correction in advance of touchdown for a soft impact."""
    a=rows[0].a
    count=len(rows)
    desired=np.array([p.p[0,2] for p in rows])
    z=desired.copy()
    for limb in goals:
        base,hinge,ankle=limb['chain'][:3]
        orig=np.stack([p.at(base) for p in rows])
        offsets=orig-limb['goal']
        dist=np.linalg.norm(offsets[:,:2],axis=1)
        full=(a.length(hinge)+a.length(ankle))*extension
        headroom=np.sqrt(np.maximum(0.,full**2-dist**2))
        drop=np.maximum(0,offsets[:,2]-headroom)
        z=np.minimum(z,desired-np.minimum(drop,full*max_drop)*limb['contact'])
    fixed=smoother_min(z-desired,sigma,periodic,centered=centered)
    for i,p in enumerate(rows):p.p[:,2]+=fixed[i]
    return fixed

def touch(rows,goals):
    """Fit the deceleration arc between the first impact and leg compression.
    Root trajectory in a landing shot includes the last few frames of flight.
    CharacterMovement already supplies that fall. Preserve relative loading
    and timing in the filmed body, leaving flexion in the shortest limb."""
    a=rows[0].a
    z=np.array([p.p[0,2] for p in rows])
    cap=np.full(len(rows),np.inf)
    scale=np.inf
    for limb in goals:
        base,hinge,ankle=limb['chain'][:3]
        origins=np.stack([p.at(base) for p in rows])
        v=origins-limb['goal']
        length=a.length(hinge)+a.length(ankle)
        scale=min(scale,length)
        available=np.sqrt(np.maximum(0.,(.962*length)**2-(v[:,:2]**2).sum(1)))
        cap=np.minimum(cap,z+available-v[:,2])
    raw=np.minimum(z,cap)
    low=a.p[0,2]-(.365 if a.kind=='quadruped' else .385)*scale
    # Limit compression when both hips and neck dive below the marker plane.
    # Spread the bend through touchdown where small changes to leg extension
    # translate into a large angle change at a straight knee.
    signal=softlimit(raw,low,np.max(raw)+scale,.135*scale)
    size=max(len(rows)*.066,1.38)
    desired=gaussian(signal,size,False)
    desired-=np.maximum(0.,-smoother_min(np.minimum(0.,cap-desired),size,False))
    for i,row in enumerate(rows):row.p[:,2]+=desired[i]-z[i]

def knee_dir(p,side,base,hinge,end,forward,prior=.47,target=None):
    # Preserve the filmed plane of the knee unless the observed joint
    # is nearly straight or bends the wrong way during an occlusion.
    f=unit(p.at(end)-p.at(base))
    v=p.at(hinge)-p.at(base)
    k=v-f*(f@v)
    lead=forward-f*(f@forward)
    alpha=prior*ease(np.linalg.norm(k)/(.061*p.a.h))*ease(1.3*(unit(k)@unit(lead)))
    if target is None:
        return unit(mix(unit(lead),unit(k),alpha))
    # Fixing the boot to the ground changes the hip-to-ankle axis. In
    # a deep squat the old pole can end up parallel to this new axis,
    # flipping the knee through the heel. Transfer its signed swivel
    # between the two planes, measured from each plane's own forward.
    g=unit(target-p.at(base))
    front=forward-g*(g@forward)
    # The forward projection is poorly conditioned with a horizontal
    # thigh. A second tangent points up when the foot is in front.
    def tangent(direction,vec):
        up=np.array([0.,0.,1.])
        reach=direction@forward
        bank=np.sign(reach)*ease((abs(reach)-.51)/.36)
        return unit(vec+bank*(up-direction*direction[2]))
    src=tangent(f,lead)
    dst=tangent(g,front)
    bank=unit(k)@np.cross(f,src)
    angle=np.arctan2(alpha*bank,1.-alpha+alpha*(src@unit(k)))
    angle*=ease(np.linalg.norm(lead)/.39)
    return np.cos(angle)*dst+np.sin(angle)*np.cross(g,dst)

def two_links(p,base,hinge,end,goal,pole,pre,soft=.025):
    length=p.a.length(hinge)+p.a.length(end)
    start=p.pos(base)
    if soft>0:
        dst=goal-start
        dist=np.linalg.norm(dst)
        # Compression toward a soft limit prevents a one-frame knee inversion.
        band=length*soft
        if dist>length-band:
            goal=start+unit(dst)*(length-band*np.exp((length-band-dist)/band))
    return p.ik(base,hinge,end,goal,pole,pre)

def measured_stride(clip,forward):
    a=clip.actor
    name=clip.name
    N=len(clip.poses)
    if a.kind=='biped':
        length=.5*sum(a.length('knee'+s)+a.length('ankle'+s) for s in 'RL')
        cl=dict(run=(2.92,3.71),sprint=(3.32,4.14),walk=(1.33,1.74),reverse=(1.44,2.33),
                left=(1.03,1.68),right=(1.03,1.68),crouch_walk=(.83,1.35))
        bounds=np.array(cl[name])*length
        anchor='ankleR'
    else:
        cl=dict(run=(1.44,2.04),sprint=(1.77,2.22),walk=(.57,.83),reverse=(.60,.92),
                left=(.45,.76),right=(.45,.76),crouch_walk=(.38,.66))
        bounds=np.array(cl[name])*a.h
        anchor='frontR'
    q=periodic_delta(np.arange(N)/N)
    x=np.stack([p.at(anchor) for p in clip.poses])@forward
    ix=np.abs(q)<.09
    slope=-np.polyfit(q[ix],x[ix],1)[0]
    bias=.3 if name in ('run','sprint','walk') else .47
    return float(mix(np.clip(slope,*bounds),np.mean(bounds),bias))

def align_torso(clip):
    """Remove camera drift slowly. Keep the captured shoulder, pelvis and knee twist."""
    poses=clip.poses
    a=clip.actor
    d=np.stack([p.p[0] for p in poses])
    mean=np.mean(d,axis=0)
    drift=mean-a.p[0]
    drift[2]=0.
    for j,p in enumerate(poses):
        shift=d[j]-mean
        delta=drift+shift*np.array([.07,.025,0.])
        p.p-=delta

def settle_spine(clip):
    """One-child joints have no observed axial twist. Distribute the filmed
    hip to shoulder turn progressively up the spine and collar, preserving
    elbow timing. Anchor the gaze during foot impact."""
    a=clip.actor
    poses=clip.poses
    moving=clip.name in ['run','walk','sprint','reverse','left','right','crouch_walk']
    for p in poses:
        chest=p.rot('chest')
        pelvis=p.r[0]
        face=p.rot('head')
        if moving:
            rv=vectors(pelvis)
            rv[2]=softlimit(.72*rv[2],-.29,.29,.102)
            rv[0]*=.85
            p.r[0]=matrices(rv)
            cv=vectors(chest)
            cv[2]=softlimit(cv[2]*.84,-.394,.394,.165)
            cv[1]=softlimit(cv[1]*.91,-.2,.53,.14)
            cv[0]*=.72
            chest=matrices(cv)
            hv=vectors(face)
            hv[0]*=.83
            hv[1]=softlimit(hv[1]*.67,-.21,.24,.065)
            hv[2]=softlimit(hv[2],-.3,.3,.16)
            face=matrices(hv)
        waist=blendrot(p.r[0],chest,.51)
        neck=blendrot(chest,face,.68)
        p.r[a.index['waist']]=blendrot(p.rot('waist'),waist,.82)
        p.r[a.index['chest']]=chest
        p.r[a.index['neck']]=blendrot(p.rot('neck'),neck,.88)
        p.r[a.index['head']]=face
        for side,s in pose.SIDES:
            clav='clavicle'+side
            q=p.rot(clav)
            v=vectors(chest.T@q)
            v[0]=softlimit(v[0]*.37,-.178,.178,.062)
            v[1]*=.12
            v[2]=softlimit(v[2]*.72,-.26,.26,.079)
            p.r[a.index[clav]]=chest@matrices(v)
        p.fk()

def gait_biped(clip,forward):
    import crouch_space
    return crouch_space.solve(clip,lambda take,recover:_gait_biped(take,forward,recover))


def _gait_biped(clip,forward,recover):
    a=clip.actor
    rows=clip.poses
    n=len(rows)
    align_torso(clip)
    if clip.name in ('left','right','reverse','crouch_walk'):
        # Stabilize the reciprocal sleeve motion when a hand passes in front
        # of the body in both views. Leave knee and heel contacts unchanged.
        from fair import fair
        keep=[i for i,k in enumerate(a.names) if k.rstrip('LR') not in ('hip','knee','ankle','toe')]
        p,r=clip.matrices()
        lateral=clip.name in ('left','right')
        swing=fair(r[:,keep],n*(.065 if lateral else .042),True)
        walk=gaussian(p[:,0,:2],n*(.057 if lateral else .023),True)
        for i,q in enumerate(rows):
            q.r[keep]=swing[i]
            q.p[0,:2]=.73*walk[i] if lateral else walk[i]
            q.fk()
    settle_spine(clip)
    fast=clip.name in ['run','sprint']
    sideway=abs(forward[1])>.9
    backward=forward[0]<-.9
    stride=measured_stride(clip,forward)
    clip.stride=stride
    duty=dict(run=.237,sprint=.208,walk=.529,left=.387,right=.387,reverse=.401,crouch_walk=.558)[clip.name]
    goals=[]
    t=np.arange(n)/n
    length=a.length('kneeR')+a.length('ankleR')
    for label,s in pose.SIDES:
        half=duty*.5
        start=0 if s==1 else .5
        q=periodic_delta(t-start)
        weight=1.-ease((abs(q)-half)/(.124 if fast else .109))
        stance=1.-ease((abs(q)-half)/(.069 if fast else .081))
        boot,toe='ankle'+label,'toe'+label
        chain=['hip'+label,'knee'+label,boot,toe]
        sole=get_sole(a,boot,[toe])
        observed=np.stack([p.at(boot) for p in rows])
        ankle=np.stack([p.rot(boot) for p in rows])
        root=np.stack([p.p[0] for p in rows])
        center=np.median(observed[abs(q)<.079],0)
        center[0]=a.p[0,0]-(length*.067 if fast else .03*length)
        center[1]=s*np.clip(s*center[1],abs(a.at(chain[0])[1])*.72,abs(a.at(chain[0])[1])*1.36)
        if sideway:
            center[1]=s*(abs(a.at(chain[0])[1])+.157*stride)
        center[2]=0.
        if clip.name in ['left','right','reverse','crouch_walk']:
            # Strafe videos often drift forward. Project into the requested lane and
            # reserve the crossing step for the trailing foot.
            x,lift=np.array([pose.cycle((z+half)%1.,duty) for z in q]).T
            swing=center+x[:,None]*stride*forward
            swing[:,2]=sole.height(I)+length*(.15 if sideway else .207)*lift
            if sideway:swing[:,0]+=forward[1]*s*lift*.24*length
            observed=mix(observed,swing,.72)
        pitch=np.arctan2(-ankle[:,2,0],ankle[:,0,0])
        pitch=np.where(pitch<-1.75,pitch+2.*np.pi,pitch)
        pitch=gaussian(softlimit(pitch,-.34,1.40 if fast else .88,.27),1.4,True)
        yaw0=.023*s
        roll=softlimit(vectors(ankle)[:,0],-.09,.09,.05)
        yaw=softlimit(np.arctan2(ankle[:,1,0],ankle[:,0,0]),-.117,.117,.068)
        if sideway or backward:
            pitch*=.34;roll*=.5
        target=[];orient=[];sole_heights=[]
        for i,p in enumerate(rows):
            z=q[i]/half
            late=ease((z-.025)/1.34)
            early=ease((-z-.34)/.86)
            roll_angle=(.619 if fast else .47)*late-(.119 if fast else .167)*early
            if sideway:roll_angle*=.27
            if backward:roll_angle=-.34*roll_angle
            w=weight[i]
            y=yaw0+(.32*forward[1] if sideway else 0.)
            normal=rz(y)
            R=rz(y+(1.-w)*yaw[i])@ry(float(mix(pitch[i],roll_angle,w)))@rx(float((1-w)*roll[i]))
            orient.append(R)
            pivot=sole.roll(normal,R)
            foot=center-q[i]*stride*forward+pivot
            # Ease out of stance tangentially, with no upward velocity at release.
            ground=sole.height(R)
            sole_heights.append(ground)
            free=observed[i].copy()
            free[1]=s*max(.067*length,s*free[1])
            if sideway:free[1]=s*max(abs(a.at(chain[0])[1])*.77,s*free[1])
            free[2]=max(free[2],ground+(1.-w)*length*.089)
            shift=foot-free
            aim=free+w*shift
            aim[2]=max(ground,aim[2])
            target.append(aim)
        # Integrate the rolling constraint dX = -dR . contact along both halves.
        # Differentiating a moving pivot itself would add a small horizontal slip.
        fixed=np.stack(target)
        mid=int(np.argmin(abs(q)))
        for step in (1,-1):
            delta=np.zeros(3)
            prev=mid
            for j in range(1,n//2):
                i=(mid+step*j)%n
                if weight[i]<1.e-6:break
                w=.5*(orient[i][2]+orient[prev][2])
                pivot=sole.hull[np.argmin(sole.hull@w)]
                delta-=(orient[i]-orient[prev])@pivot
                pos=center-q[i]*stride*forward+delta
                fixed[i,:2]=mix(observed[i,:2],pos[:2],weight[i])
                prev=i
        goals.append(dict(chain=chain,goal=fixed,r=orient,contact=stance,phase=q,sign=s,
                          sole=sole,floor=np.array(sole_heights)))
    import crouch_space
    lifted=recover and crouch_space.clearance(clip,goals,recover)
    drop=reach_curve(rows,goals,sigma=1.76)
    for spec in goals:
        h,k,b,toe=spec['chain']
        s=spec['sign']
        for i,p in enumerate(rows):
            planted=spec['contact'][i]
            fy=np.array([1.,s*.137+.23*forward[1],0.])
            target=spec['goal'][i]
            # After a substantial lift the old knee pole can be parallel
            # to the new stance. Transfer the filmed swivel to its new plane.
            pole=knee_dir(p,s,h,k,b,fy,.42,target) if lifted else knee_dir(p,s,h,k,b,fy,.58)
            start=p.at(h)
            pre=rz(.055*s+.138*forward[1])
            r=p.rot(h).copy()
            r=axis(r@a.bone(k),p.at(k)-start)@r
            pre=blendrot(pre,r,.32)
            two_links(p,h,k,b,target,pole,pre,.036-.034*planted)
            R=spec['r'][i]
            p.point(b,R)
            p.point(toe,R)
        from fair import finish_leg
        finish_leg(clip,spec['chain'],spec['sole'],np.abs(spec['phase'])<=duty*.5,2.19 if fast else 3.34)
    clip.meta['contact']=dict(duty=duty,forward=forward.tolist(),max_drop_cm=round(float(-drop.min()),2),
                              right=0.,left=.5)
    return clip

def recover_stance(clip,goals):
    """Remove a common camera descent before fitting a reload to the floor.

    A short-legged subject can dip so far below both tracked soles that
    locking the ankles would put the hips *under* them. Only intervene for
    a sustained error in both boots together with excessive leg compression.
    A squat, a single missed ankle or an airborne take retains its own pose.
    """
    if clip.loop or not clip.name.startswith('reload') or len(goals)!=2:return
    actor=clip.actor
    rows=clip.poses
    floors=[];minimum=[];maximum=[]
    for limb in goals:
        hip,knee,ankle=limb['chain'][:3]
        goal=limb['goal'][:,2]
        leg=actor.length(knee)+actor.length(ankle)
        floors.append(goal-np.array([p.at(ankle)[2] for p in rows]))
        offset=goal-np.array([p.at(hip)[2] for p in rows])
        minimum.append(offset+.55*leg)
        maximum.append(offset+.96*leg)
    below=np.min(floors,axis=0)
    compressed=np.max(minimum,axis=0)
    bad=(below>.085*actor.h)&(compressed>.04*actor.h)
    if not np.any(bad[2:]&bad[1:-1]&bad[:-2]):return
    free=np.min(maximum,axis=0)
    target=np.clip(below,0.,np.maximum(0.,free))
    # Severe tracking loss cannot be cured by moving the entire body.
    # Let the existing deformation checks hold an implausible result.
    if np.max(target)>.33*actor.h:return
    shift=gaussian(target,min(3.6,max(1.4,len(rows)*.026)),False)
    for row,up in zip(rows,shift):row.p[:,2]+=up
    clip.prop_lift=shift
    clip.meta['stance_recovery_cm']=round(float(shift.max()),4)


def planted_biped(clip,multiplier=1.):
    if multiplier!=1.:return _planted_biped(clip,multiplier,False)
    import crouch_space
    return crouch_space.solve(clip,lambda take,recover:_planted_biped(take,multiplier,recover))


def _planted_biped(clip,multiplier,recover):
    """Retain weight transfers while anchoring both soles in a stationary shot."""
    a=clip.actor
    rows=clip.poses
    n=len(rows)
    goals=[]
    for side,s in pose.SIDES:
        hip,knee,ankle,toe=[k+side for k in ('hip','knee','ankle','toe')]
        v=np.stack([p.at(ankle) for p in rows])
        center=np.median(v,axis=0)
        center[1]=s*np.clip(s*center[1],abs(a.at(hip)[1])*.90,abs(a.at(hip)[1])*1.81)
        center[0]=np.clip(center[0],a.p[0,0]-.147*a.h,a.p[0,0]+.147*a.h)
        normal=rz(.061*s)
        sole=get_sole(a,ankle,[toe])
        center[2]=sole.height(normal)
        goals.append(dict(chain=[hip,knee,ankle,toe],goal=np.tile(center,(n,1)),contact=np.full(n,multiplier),
                          normal=normal,sign=s))
    if multiplier==1.:recover_stance(clip,goals)
    if recover:
        import crouch_space
        crouch_space.clearance(clip,goals,recover)
    if clip.name=='landing':touch(rows,goals)
    elif clip.name=='hit':reach_curve(rows,goals,False,2.3,.974)
    else:reach_curve(rows,goals,clip.loop,max(2.,n*.023))
    for goal in goals:
        h,k,b,e=goal['chain']
        s=goal['sign']
        for i,p in enumerate(rows):
            target=mix(p.at(b),goal['goal'][i],multiplier)
            pole=knee_dir(p,s,h,k,b,np.array([1.,s*.18,0.]),.42,target)
            R=blendrot(p.rot(b),goal['normal'],multiplier)
            two_links(p,h,k,b,target,pole,rz(.066*s),.004)
            p.point(b,R)
            p.point(e,R)
    return clip

def gait(take,held=False):
    clip=take.gait()
    if clip.actor.kind=='biped':
        return gait_biped(clip,take.axis())
    if clip.actor.kind=='radial':
        import tentacles
        tentacles.slide_wrap(take.a,clip.poses,clip,take.key,take.axis(),held)
        if not held:tentacles.ground(clip)
        return clip
    if clip.actor.kind=='quadruped':
        import paws
        return paws.gait(clip,take.axis())
    if clip.actor.kind=='crawler':
        import skitter
        return skitter.gait(clip,take.axis())
    if clip.actor.kind=='hover':
        import floatrig
        return floatrig.suspend(clip,take.key)
    if clip.actor.kind=='serpent':
        import serpent
        return serpent.slither(clip,take.key)
    if clip.actor.kind=='ray':
        import fins
        return fins.swim(clip,take.key)
    raise ValueError(clip.actor.kind)
