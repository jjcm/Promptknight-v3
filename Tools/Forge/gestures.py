"""Time editing and anatomical cleanup for single, non-repeating takes.

The two cameras see soles edge-on during a forward landing. The heel can
momentarily be read as the toe. Preserve the fitted shin direction and follow
the observed sagittal turn through that occlusion.
"""
import numpy as np
from scipy.interpolate import PchipInterpolator
from pose import rx,ry,rz,unit,axis,SIDES,ease,mix
from timing import gaussian,polar,vectors,matrices
from fair import fair

def bow_end(height,stature):
    y=gaussian(height,2.3,False)
    start=max(33,int(.24*len(y)))
    stop=int(.86*len(y))
    speed=np.abs(np.gradient(y))
    envelope=y+1.2*speed
    if stop<=start:return len(y)-3
    low=start+int(np.argmin(envelope[start:stop]))
    # If there is no measurable descent, the authored central hold is
    # a steadier ending than a return to the opening stance.
    return low if np.median(y[:7])-y[low]>.024*stature else int(.61*len(y))

def camera_activity(take):
    """A timing signal from the two recorded silhouettes.

    A small shift of an occluded landmark must not move the fastest
    moment of an action several playback frames. Measure motion in
    the actual take, before any joint predictions or retargeting.
    """
    import cv2
    path=take.dir.parents[1]/'films'/(take.name+'.mp4')
    clip=cv2.VideoCapture(str(path))
    try:
        energy=[]
        last=None
        while True:
            ok,image=clip.read()
            if not ok:break
            current=cv2.resize(image,(192,108),interpolation=cv2.INTER_AREA)
            if last is not None:
                diff=cv2.absdiff(last,current).max(axis=-1).astype(float)
                # Discard quantization flutter on the grey cyclorama.
                # Truncate highlights moving over shiny plates.
                energy.append(np.clip(diff-3.,0.,54.).mean())
            last=current
    finally:clip.release()
    if len(energy)!=take.N-1 or sum(energy)<.01:return None
    return np.asarray(energy)


def gesture(take,duration):
    key=take.key
    lo,hi=2.,float(take.N-4)
    p=gaussian(take.p,1.38,False)
    if key=="down":
        y=.45*p[:,0,2]+.55*p[:,take.a.index['head'],2]
        high=np.median(y[:6])
        low=np.median(y[-12:])
        if high-low>take.a.h*.065:
            depth=(high-y)/(high-low)
            active=np.flatnonzero(depth>.074)
            landed=np.flatnonzero(depth>.92)
            if len(active) and len(landed):
                lo=float(max(1,active[0]-15))
                hi=float(min(take.N-3,max(lo+33,landed[0]+25)))
        if take.a.spec.get("winged"):
            # A return to open wings locks the camera scale. Stop on the
            # lowest sustained bow, before the upward recovery. Favour a
            # soft end over a single outlying frame of a fast wing beat.
            lo=2.
            hi=float(bow_end(y,take.a.h))
    # A short, fast movement embedded in a long hold can disappear between
    # display frames. Spend some of the duration on the filmed arc, leaving
    # most on the original clock. Never reorder samples or extend a shot.
    t=np.arange(int(lo),int(hi)+1)
    count=round(duration*60.)
    speed=p[t[1:]]-p[t[:-1]]
    delta=np.linalg.norm(speed,axis=-1)
    roll=polar(gaussian(take.r,1.56,False))[t]
    spin=np.linalg.norm(vectors(roll[1:]@roll[:-1].swapaxes(-2,-1)),axis=-1)
    cost=.62*np.quantile(delta,.90,axis=1)/take.a.h+.10*np.quantile(spin,.91,axis=1)+.052*spin.max(1)
    cost=gaussian(cost,1.65,False)+1.e-5
    cost/=cost.sum()
    if 'sockets' in take.a.aux.get('claws',{}) and key in ('turn','heal','win'):
        movement=camera_activity(take)
        if movement is not None:
            focus=gaussian(movement[t[:-1]],1.65,False)+.001
            cost=.14*cost+.86*focus/focus.sum()
    weight=dict(down=.42,heal=.502,turn=.27,win=.35).get(key,.28)
    timing=np.r_[0.,np.cumsum((1.-weight)/len(cost)+weight*cost)]
    frames=PchipInterpolator(timing/timing[-1],t)(np.linspace(0,1,count))
    return take.edit(key,lo,hi-lo,count,duration,False,soft=.79,path=frames)

def settle_motion(clip,r):
    # Work in the rotation group. Preserve dynamic turns where limb and
    # torso agree, round sharp kinks of an elbow or a hidden wrist.
    hz=(len(r)-1)/clip.duration
    duration=dict(heal=.046,turn=.033,win=.036,down=.036)[clip.name]
    initial=fair(r,max(1.15,hz*duration),False)
    delta=np.linalg.norm(vectors(initial[1:]@initial[:-1].swapaxes(-2,-1)),axis=2)
    peak=delta.max(0)*hz
    unstable=np.flatnonzero(peak>11.6)
    if len(unstable):
        secondary=fair(initial[:,unstable],hz*duration*1.62,False)
        amount=ease((peak[unstable]-11.6)/6.8)
        initial[:,unstable]=polar(mix(initial[:,unstable],secondary,amount[None,:,None,None]))
    return initial

def fall_timing(clip):
    """Spread a rapid filmed fall over adjacent frames on its own clock.

    Even a well-conditioned pelvis can move the head too fast when two
    cameras see it pass a shoulder at once. Measure the finished skeleton.
    Give that part of the same arc more time, then rebuild from rotations
    so no limb stretches. Keep the facial track on the revised source time.
    """
    from scipy.interpolate import CubicSpline
    from timing import pack_poses
    a=clip.actor
    if clip.name!='down' or clip.gun>=0 or clip.loop or a.kind!='biped' or 'fall_speed' in clip.meta:return
    p,r=clip.matrices()
    n=len(p)
    if n<16:return
    old=np.asarray(clip.meta['clock']['frames'])
    if len(old)!=n or np.any(np.diff(old)<0.):raise ValueError('Invalid source clock')
    hz=(n-1)/clip.duration
    step=np.linalg.norm(np.diff(p,axis=0),axis=-1)*(hz/60.)
    spin=vectors(r[1:]@r[:-1].transpose(0,1,3,2))
    angle=np.linalg.norm(spin,axis=-1).max(1)*(hz/60.)
    demand=np.maximum.reduce([step[:,a.index['head']]/(.036*a.h),
        step.max(1)/(.054*a.h),angle/np.deg2rad(12.)])
    if np.max(demand)<1.41:return
    # The integral under the time map must be the original duration.
    # Use a smooth floor to borrow from holds, preserving the lead-in.
    need=np.maximum(gaussian(demand,1.18,False),demand*.877)
    need*=min(1.,.77/np.mean(need))
    lo,hi=.0,1.
    for _ in range(22):
        floor=(lo+hi)*.5
        rate=(need**4+floor**4)**.25
        if rate.mean()<1.:lo=floor
        else:hi=floor
    keys=np.arange(n)
    clock=np.r_[0.,np.cumsum(rate)]
    clock*=(n-1)/clock[-1]
    clock[-1]=n-1
    time=PchipInterpolator(clock,keys)(keys).clip(0,n-1)
    time[0],time[-1]=0.,n-1
    # Fit a differentiable curve on the rotation matrices and return to
    # SO(3). All intervals are well inside the local chart after clean-up.
    root=CubicSpline(keys,p[:,0],axis=0)(time)
    turns=polar(CubicSpline(keys,r,axis=0)(time))
    # Resolve the sub-frame changes in direction at knee impact.
    # Two views may disagree about the precise instant of contact.
    mask=ease(np.minimum(keys,n-1-keys)/5.)
    turns=polar(mix(turns,gaussian(turns,.0201*hz,False),mask[:,None,None,None]))
    root=mix(root,gaussian(root,.0146*hz,False),mask[:,None])
    clip.poses=pack_poses(a,root,turns)
    frames=np.round(np.interp(time,keys,old),3)
    clip.meta["clock"]["frames"]=frames.tolist()
    clip.meta["fall_speed"]=dict(rate=[round(float(k),5) for k in (rate.min(),rate.max())],
                                 peak_before=round(float(demand.max()),4))

def recover_feet(clip):
    a=clip.actor
    p,r=clip.matrices()
    facing=np.median((p[-9:,a.index['head'],0]-p[-9:,0,0])/a.h)
    settled=np.median(p[-9:,0,2])/a.at("pelvis")[2]
    if facing<.115 or settled>.869:
        clip.meta['foot_roll']='free'
        return
    from pose import blendrot
    from inspect_motion import vertices
    from feet import two_links
    mask=a.surface()['joints'][:,0]
    n=len(p)
    def load(fraction):
        return ease((np.maximum.accumulate(gaussian(fraction,2.,False))-.18)/.65)
    # On a two-knee drop both shins are supporting the thigh. The posterior
    # markers can be occluded independently. Transfer the front and lateral
    # measurements of the joints to a supported pose on the same ground.
    knee_keys=[a.index['knee'+k] for k,_ in SIDES]
    palms=[a.index['palm'+k] for k,_ in SIDES]
    z=p[:,knee_keys,2].mean(1)
    contact=load((np.median(z[:4])-z)/max(5.,np.median(z[:4])-np.quantile(z,.12)))
    waist=(p[:,0,2]+p[:,a.index["chest"],2])*.5
    dz=p[:,palms,2].mean(1)-waist
    catch=load((-.012*a.h-dz)/(.13*a.h))*contact
    for side,sign in SIDES:
        hip,knee,ankle,toe=[a.index[k+side] for k in ('hip','knee','ankle','toe')]
        thigh=p[:,knee]-p[:,hip]
        shin=p[:,ankle]-p[:,knee]
        foot=p[:,toe]-p[:,ankle]
        observed=np.arctan2(-foot[:,2],foot[:,0])
        angle=np.arctan2(-shin[:,0],-shin[:,2])
        base=np.arctan2(-a.rel[toe,2],a.rel[toe,0])
        flex=(observed-base-angle+np.pi)%(2*np.pi)-np.pi
        drive=ease((angle-.47)/1.07)
        direction=angle+mix(np.clip(flex,-.55,1.22),.99,drive*.68)
        direction=gaussian(np.clip(direction,-.53,2.89),2.1,False)
        femur=a.length('knee'+side)
        spread=np.clip(np.median(sign*thigh[-10:,1])/femur,.28,.49)
        fore=np.clip(np.median(thigh[-10:,0])/femur,-.245,.18)
        mean_dir=unit(np.array([fore,spread*sign,-1.]))
        filtered=gaussian(thigh,.9)
        for i,row in enumerate(clip.poses):
            w=contact[i]
            rig=unit(mix(filtered[i]/femur,mean_dir,w))
            ref=rz(sign*.051)
            row.r[hip]=axis(ref@a.rel[knee],rig)@ref
            leg=unit(mix(unit(shin[i]),np.array([-1.,sign*.127,.042]),w))
            pitch=mix(angle[i],np.pi*.5,w)
            frame=ry(pitch)
            row.r[knee]=axis(frame@a.rel[ankle],leg)@frame
            row.r[ankle]=ry(mix(direction[i],2.718,w))@rz(.113*sign)
            row.r[toe]=row.r[ankle].copy()
    p,r=clip.matrices()
    legs=[a.index[k+s] for s,_ in SIDES for k in ('hip','knee','ankle','toe')]
    r[:,legs]=fair(r[:,legs],2.2,False)
    for i,row in enumerate(clip.poses):
        row.r=r[i].copy()
        # An occluded hip may have been tracked higher than its neighbour.
        # Share the load across the two planted knees before solving hands.
        forward=row.r[0]@np.array([1.,0.,0.])
        desired=ry(np.arctan2(-forward[2],forward[0]))
        row.r[0]=blendrot(row.r[0],desired,contact[i]*.97)
        for name,angle in [('waist',.133),('chest',.204),('neck',.08),('head',.171)]:
            j=a.index[name]
            row.r[j]=ry(catch[i]*angle)@row.r[j]
        row.fk()
    def bottom(ids):
        p,r=clip.matrices()
        sub=np.flatnonzero(np.isin(mask,ids))
        if not len(sub):return np.min(p[:,ids,2],1)
        return vertices(a,p,r,sub)[:,:,2].min(1)
    boots=[a.index[k+s] for s,_ in SIDES for k in ('ankle','toe')]
    knees=bottom(knee_keys)
    for s,sign in SIDES:
        calf=a.index['knee'+s]
        hock=a.index['ankle'+s]
        shoe=bottom([hock,a.index['toe'+s]])
        step=gaussian(np.clip((shoe-knees-.2)/a.length('ankle'+s),-.2,.2),1.93)
        for i,row in enumerate(clip.poses):
            row.r[calf]=ry(-contact[i]*step[i])@row.r[calf]
            row.fk()
    ground=gaussian(bottom(knee_keys+boots),1.45)
    # A forward catch takes weight through both arms. Settle the higher
    # shoulder toward the floor instead of extending an elbow past its reach.
    # Use the measured neck and chest angle as the reference for each frame.
    shoulders=[a.index["shoulder"+s] for s,_ in SIDES]
    length=np.mean([a.length("elbow"+s)+a.length("wrist"+s) for s,_ in SIDES])
    before,r=clip.matrices()
    diff=before[:,shoulders[0]]-before[:,shoulders[1]]
    roll=gaussian(np.arctan2(diff[:,2],diff[:,1]),2.81)
    above=before[:,shoulders,2].mean(1)-ground
    dx=np.maximum(.15*a.h,before[:,shoulders,0].mean(1)-before[:,0,0])
    correction=gaussian(np.maximum(0.,np.arctan2(above-length*.940,dx)),2.4)
    for i,row in enumerate(clip.poses):
        c=catch[i]
        bend=ry(c*correction[i])
        for k in ("pelvis","waist","chest","neck","head","clavicleR","clavicleL"):
            j=a.index[k]
            row.r[j]=bend@row.r[j]
            if k in ("chest","clavicleR","clavicleL","neck","head"):
                row.r[j]=rx(-c*roll[i]*(.44 if k in ("neck","head") else .89))@row.r[j]
        row.fk()
    for s,sign in SIDES:
        sh,el,wr,pa=[key+s for key in ('shoulder','elbow','wrist','palm')]
        actual=np.array([row.at(wr)[2] for row in clip.poses])
        depth=bottom([a.index[wr],a.index[pa]])-actual
        arm=p[:,a.index[wr]]-p[:,a.index[sh]]
        for i,row in enumerate(clip.poses):
            strength=catch[i]
            if strength<.0001:continue
            qold=row.r.copy()
            shoulder=row.pos(sh).copy()
            desired=shoulder+arm[i]
            desired[0]=shoulder[0]+np.clip(arm[i,0],.045*a.h,.114*a.h)
            desired[1]=mix(desired[1],sign*a.h*.124,.52)
            desired[2]=ground[i]-min(-.023*a.h,depth[i])
            pole=unit(np.array([-.79,sign*.67,-.69]))
            two_links(row,sh,el,wr,desired,pole,row.rot(sh),.026)
            for k in (sh,el):
                j=a.index[k]
                row.r[j]=blendrot(qold[j],row.r[j],strength)
            row.fk()
    p,r=clip.matrices()
    ids=[a.index[k+s] for s,_ in SIDES for k in ('shoulder','elbow','wrist','palm')]
    r[:,ids]=fair(r[:,ids],2.28,False)
    for row,q in zip(clip.poses,r):
        row.r=q
        row.fk()
    # Refine residual height against the deformed gloves. A wrist point is
    # often several cm above the tips, and the gap changes during the catch.
    floor=bottom(knee_keys+boots)
    for s,sign in SIDES:
        sh,el,wr,pa=[key+s for key in ('shoulder','elbow','wrist','palm')]
        for _ in range(3):
            error=gaussian(bottom([a.index[wr],a.index[pa]])-floor-.19,1.42)
            for i,row in enumerate(clip.poses):
                strength=ease((catch[i]-.35)/.65)
                if strength<.0001:continue
                desired=row.at(wr).copy()
                desired[2]-=np.clip(error[i],-3.5,3.5)*strength
                start=row.at(sh)
                direction=unit(desired-start)
                elbow=row.at(el)-start
                pole=unit(elbow-direction*(direction@elbow))
                old=row.rot(wr).copy()
                fore=row.rot(el).copy()
                bone=a.bone(wr)
                two_links(row,sh,el,wr,desired,pole,row.rot(sh),.011)
                row.point(el,axis(fore@bone,row.rot(el)@bone)@fore)
                row.point(wr,old)
                row.pos(pa)
    clip.meta['foot_roll']='supported forward landing'
