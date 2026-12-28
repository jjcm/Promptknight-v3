"""Four-beat plant schedule recovered from profile paw height and velocity.
Fore elbows fold back, hocks fold forward. Keep pads planted and the rear
timing independent of the shoulder timing even on a short-legged skeleton.
"""
import numpy as np
from scipy.ndimage import gaussian_filter1d
import feet,pose
from pose import unit,ease,mix,rx,ry,rz,axis,I,blendrot
from timing import polar,gaussian,vectors,matrices,periodic_delta,GAITS
from feet import softlimit,get_sole

LEGS=[('frontR','shoulderR','elbowR','carpalR',1,1),
      ('frontL','shoulderL','elbowL','carpalL',1,-1),
      ('backR','hipR','kneeR','hockR',-1,1),
      ('backL','hipL','kneeL','hockL',-1,-1)]

def signals(clip):
    a=clip.actor
    rows=clip.poses
    p,r=clip.matrices()
    hz=len(rows)/clip.duration
    sigma=np.clip(hz*.018,.82,2.6)
    gait=clip.name in GAITS
    planted=not gait and clip.name not in ('jump','win','down','start','stop','landing','glide','fall','crouch')
    # A motion model can paint a long fox tail onto a bobtail. Transfer
    # direction and angular impulse, never the observed size.
    root=polar(gaussian(r[:,0],sigma,clip.loop))
    theta=vectors(root)
    theta[:,0]=softlimit(theta[:,0],-.24,.24,.09)
    theta[:,2]=softlimit(theta[:,2],-.29,.29,.11)
    theta[:,1]=softlimit(theta[:,1],-.55,.58,.14)
    r[:,0]=matrices(theta)
    neck=r[:,a.index['neck']]
    head=r[:,a.index['head']]
    chest=r[:,a.index['chest']]
    # A corgi's short legs and long trunk make a small disagreement
    # between cameras look like a large local kink in the lumbar spine.
    # Estimate curvature across the full pelvis-to-shoulder baseline.
    trunk=p[:,a.index['chest']]-p[:,0]
    baseline=np.stack((.45*theta[:,0],-np.arctan2(trunk[:,2],trunk[:,0]),
                       np.arctan2(trunk[:,1],trunk[:,0])),axis=1)
    baseline=softlimit(gaussian(baseline,sigma*1.35,clip.loop),-.32,.32,.12)
    if clip.name=='landing':
        baseline=.109*np.tanh(baseline/.155)
    if planted:
        # The ground of an optical source can drift down as a subject
        # grows larger on screen. Leave room to flex the short carpal.
        offset=p[:,0]-a.p[0]
        relative=offset-.8*np.median(offset,axis=0)
        radius=np.array([.042,.031,.038])*a.h
        offset=radius*np.tanh(relative/radius)
        for k,frame in enumerate(rows):frame.p[0]=a.p[0]+offset[k]
        baseline=.092*np.tanh(baseline/.137)
    for name,strength in [('pelvis',.56),('waist',.41),('chest',.49)]:
        idx=a.index[name]
        observed=vectors(polar(gaussian(r[:,idx],sigma*1.33,clip.loop)))
        bend=softlimit(observed-baseline,-.303,.303,.113)
        if clip.name=='landing':strength*=.48
        r[:,idx]=matrices(baseline+strength*bend)
    nr=softlimit(vectors(polar(gaussian(neck,sigma,clip.loop))),-.48,.53,.16)
    r[:,a.index['neck']]=matrices(.74*nr+.26*baseline)
    # A camera sees the ears move with the head. Their flexible tips lag
    # the angular impulse and vertical load by a few tens of milliseconds.
    smooth=lambda x:gaussian(x,sigma,clip.loop)
    h=vectors(polar(smooth(head)))
    if gait:
        h=softlimit(h,-.39,.39,.13)
        h[:,1]*=.65
    elif planted:
        h=softlimit(h,-.52,.54,.14)
        h[:,2]=softlimit(h[:,2],-.46,.42,.17)
        h[:,1]*=.83
    H=matrices(h)
    k=a.index['head']
    z=p[:,k,2]/a.h
    accel=gaussian_filter1d(z,sigma*1.34,order=2,mode='wrap' if clip.loop else 'nearest')*hz**2
    jerk=smooth(np.gradient(h[:,2])*hz)
    time=np.arange(len(rows))/hz
    lean=.104 if gait else .025
    for s,side in pose.SIDES:
        lag=round((.032 if side==1 else .045)*hz)
        delayed=lambda x:np.roll(x,lag) if clip.loop else x[np.maximum(0,np.arange(len(rows))-lag)]
        pitch=-lean-.15*np.tanh(delayed(accel)*.29)
        roll=side*.058*np.tanh(delayed(accel)*.34)+.047*np.tanh(delayed(jerk)*.66)
        angles=np.stack((roll,pitch,.053*side*np.tanh(delayed(jerk)*.72)),axis=1)
        # Apply compliance after saturation. At impact the acceleration
        # crosses both limits in one frame, the ear cannot follow instantly.
        angles=gaussian(angles,np.clip(.029*hz,1.,2.9),clip.loop)
        r[:,a.index['ear'+s]]=H@matrices(angles)
    r[:,k]=H
    for i in range(3):
        idx=a.index['tail'+str(i)]
        local=r[:,0].transpose(0,2,1)@r[:,idx]
        vec=vectors(local)
        vec[:,0]*=.23
        vec=softlimit(smooth(vec),-.72,.72,.22)
        r[:,idx]=r[:,0]@matrices(vec)
    for i,q in enumerate(rows):
        q.r=r[i].copy()
        q.fk()

def footprint(clip,p,foot,fwd,expected,fast):
    # Look for a low, backward-moving paw near the expected contact beat.
    v=p[:,clip.actor.index[foot]]
    t=np.arange(len(v))/len(v)
    height=gaussian(v[:,2],1.65,True)
    speed=gaussian_filter1d(v@fwd,1.4,order=1,mode='wrap')
    height=(height-np.min(height))/max(np.ptp(height),1.25)
    score=height+.74*np.clip(speed/np.maximum(.45,np.max(np.abs(speed))),-1.,1.)
    err=periodic_delta(t-expected)
    score+=(6.1 if fast else 3.7)*err**2
    phase=np.argmin(score)
    d=periodic_delta(t-t[phase])
    w=np.exp(-score*3.4-(d/.135)**2)
    fitted=t[phase]+np.sum(d*w)/w.sum()
    return float((expected+np.clip(periodic_delta(fitted-expected),-.109,.109))%1.)

def constrain(clip,forward,moving):
    rows=clip.poses
    a=clip.actor
    n=len(rows)
    signals(clip)
    p,r=clip.matrices()
    name=clip.name
    fast=name in ['run','sprint']
    t=np.arange(n)/n
    sideway=abs(forward[1])>.7
    goals=[]
    if moving:
        stride=feet.measured_stride(clip,forward)
        expected=[0,.086,.482,.567] if fast else [0,.51,.51,.01]
        phases=[footprint(clip,p,key[0],forward,e,fast) for key,e in zip(LEGS,expected)]
        # Preserve the observed lead side, avoiding simultaneous gallop contacts.
        if fast:
            for base in [0,2]:
                d=periodic_delta(phases[base+1]-phases[base])
                if abs(d)<.042:phases[base+1]=(phases[base]+.053)%1.
        dates=dict(forward=forward.tolist(),duty={})
        clip.stride=stride
    for j,(pad,root,hinge,end,d,s) in enumerate(LEGS):
        observed=p[:,a.index[pad]]
        ankleR=r[:,a.index[end]]
        sole=get_sole(a,pad)
        length=a.length(hinge)+a.length(end)+a.length(pad)
        lateral=np.abs(a.at(root)[1])
        center=a.at(pad).copy()
        center[2]=0.
        center[1]=s*max(.92*lateral,.76*abs(center[1]))
        if moving:
            duty=dict(run=.156,sprint=.143,walk=.457,left=.377,right=.377,reverse=.373,crouch_walk=.52)[name]
            if d<0 and fast:duty+=.021
            dates[pad]=float(phases[j])
            dates['duty'][pad]=float(duty)
            q=periodic_delta(t-phases[j])
            weight=1.-ease((abs(q)-duty*.5)/(.116 if fast else .119))
            contact=1.-ease((abs(q)-duty*.5)/.075)
            drift=q[:,None]*stride*forward
            if sideway:center[1]+=s*.096*stride
        else:
            weight=contact=np.ones(n)
            q=np.zeros(n)
            drift=np.zeros((n,3))
            med=np.median(observed,axis=0)
            center[:2]=mix(center[:2],med[:2],.29)
        # The digit pad has its own orientation. Bend the carpal above it
        # under load, release the metacarpal just past toe-off and let it trail.
        paw_pitch=np.zeros(n)
        if moving:
            paw_pitch=(1.-weight)*np.clip(vectors(ankleR)[:,1],-.59,.97)
            paw_pitch+=.227*ease(q/.16)*weight
        pitch=gaussian(softlimit(vectors(ankleR)[:,1],-1.1,1.09,.26),.85,clip.loop)
        pitch=mix(pitch,.037*d+.14*ease(q/.14),weight)
        if moving:
            pitch+=np.clip(q*stride/length,-.36,.36)*weight
        target=[];orient=[];toes=[]
        for i,f in enumerate(rows):
            R=rz(.042*s)@ry(pitch[i])
            digit=rz(.046*s)@ry(paw_pitch[i])
            goal=center-drift[i]
            z=sole.height(digit)
            goal+=sole.roll(rz(.046*s),digit)
            free=observed[i].copy()
            free[1]=s*max(.67*lateral,s*free[1])
            free[2]=max(free[2],z+length*.131*(1.-weight[i]))
            if moving:
                # Where both paws disappeared in profile, the opposite contact and
                # measured cycle still determine the timing of the swing.
                stride_frac,lift=pose.cycle(q[i]+duty*.5,duty)
                rail=center+forward*stride*stride_frac
                rail[2]=z+length*(.48 if fast else .25)*lift
                trust=.25 if not sideway and name!='reverse' else .77
                free=mix(free,rail,trust)
            dest=mix(free,goal,weight[i])
            target.append(dest-R@a.bone(pad))
            orient.append(R);toes.append(digit)
        goals.append(dict(chain=[root,hinge,end,pad],goal=np.stack(target),r=orient,contact=contact,
                          toe=toes,fore=d,side=s,sole=sole))
    if name=='crouch':
        # A thick bib can touch the floor before a short-legged animal's
        # paws. Lift the shoulder line before solving against fixed pad goals.
        import inspect_motion
        m=a.surface()
        select=np.flatnonzero(np.isin(m['joints'][:,0],[a.index[k] for k in ('pelvis','chest','waist','neck')]))
        if len(select):
            pp,rr=clip.matrices()
            z=inspect_motion.vertices(a,pp,rr,select)[:,:,2].min(1)
            raise_by=-feet.smoother_min(np.minimum(z-.95,0.),2.8,clip.loop)
            for f,dz in zip(rows,raise_by):f.p[:,2]+=dz
            clip.meta['chest_lift_cm']=round(float(raise_by.max()),4)
    if name=='landing':feet.touch(rows,goals)
    else:drop=feet.reach_curve(rows,goals,clip.loop,1.9)
    for g in goals:
        base,hinge,end,pad=g['chain']
        d,s=g['fore'],g['side']
        for i,f in enumerate(rows):
            anchor=g['contact'][i]
            lead=np.array([-float(d),s*.128,0.])
            pole=feet.knee_dir(f,s,base,hinge,end,lead,.37)
            pre=blendrot(I,f.rot(base),.22)
            target=g['goal'][i]
            feet.two_links(f,base,hinge,end,target,pole,pre,.043-.04*anchor)
            f.point(end,g['r'][i])
            f.point(pad,g['toe'][i])
    if moving:
        from fair import finish_leg
        for g in goals:
            pad=g['chain'][-1]
            contact=np.abs(periodic_delta(t-dates[pad]))<=dates['duty'][pad]*.5
            finish_leg(clip,g['chain'],g['sole'],contact,1.79 if fast else 2.56)
        dates['max_drop_cm']=float(-np.min(drop))
        clip.meta['contact']=dates
    return clip

def settle(clip,key):
    if key in ['jump','fall','glide','win','down','start','stop']:
        signals(clip)
        if key in ['jump','glide','fall']:
            a=clip.actor
            for p in clip.poses:
                p.p[:,2]+=.045*a.h*np.tanh((p.p[0,2]-a.p[0,2])/(.051*a.h))+a.p[0,2]-p.p[0,2]
            clip.meta['in_place']=True
        else:
            from cut import pin_surface
            pin_surface(clip,key=='win')
        return clip
    return constrain(clip,np.array([1.,0.,0.]),False)

def gait(clip,forward):
    feet.align_torso(clip)
    return constrain(clip,forward,True)
