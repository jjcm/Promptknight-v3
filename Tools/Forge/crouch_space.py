"""Size the rehearsal and recover deep recorded crouches from measured clearance.

A short rider can have 17 cm under the belly and receive a request to
sink 60 cm. Keep the original pose test aggressive. Change the capture
direction and camera examples, and check actual tracked motion separately.
"""
from copy import deepcopy
import numpy as np
from scipy.ndimage import gaussian_filter1d,maximum_filter1d


def supported(hip,bottom):
    # Some compact characters have a high waist. The knees still run out
    # of room when the torso drops by a fixed fraction of total height.
    # Require a measured lower body in the band below the hips.
    return .052<bottom<.245 or .245<=bottom<min(.302,hip-.032)


def room(names,rest,aux,h,m):
    """Safe fraction of standing height to lower the root at rest and in stride."""
    hip=aux.get('hipZ',h)/h
    if not .135<hip<.41:return
    if 'rear_center' in (aux.get('torso') or {}):
        # This lobe nearly touches the ground at rest and gets its own lift
        # after solving. Budget from the boots, reserving room for the turn.
        shoe=max(rest[names.index('ankle'+s),2]/h for s in 'RL')
        fixed=.30*(hip-shoe)-.012
        if not .03<fixed<.124:return
        return dict(still=round(float(fixed),6),walking=round(float(max(.022,fixed-.025)),6))
    torso=[names.index(k) for k in ('pelvis','waist','chest')]
    mass=(np.isin(m['joints'],torso)*m['weights']).sum(1)
    ids=(mass>.94)&(m['v'][:,2]<.302*h)
    if ids.sum()<32:return
    bottom=float(m['v'][ids,2].min()/h)
    if not supported(hip,bottom):return
    shoe=max(rest[names.index('ankle'+s),2]/h for s in 'RL')
    if not .01<shoe<hip-.054:return
    # Reserve height for an alternating step. The existing rehearsal also
    # lowers the root by ~4% of stature at walking speed.
    fixed=min(.194,max(.03,.77*bottom-.017),max(.028,.47*(hip-shoe)-.021))
    walking=min(fixed,max(.03,.69*bottom-.036),max(.028,.47*(hip-shoe)-.041))
    return dict(still=round(float(fixed),6),walking=round(float(walking),6))


def calibrate(a,opt):
    plan=a.aux.get('crouch_space')
    strength=opt.get('crouch',0.)
    if not plan or strength<=0 or a.kind!='biped':return
    previous=.194
    if a.aux.get('torso',{}).get('wing_mount'):
        previous=.073
    elif a.aux.get('torso',{}).get('close_hold'):
        previous=min(.194,(.255 if a.aux.get('low_tail') else .41)*a.aux['hipZ']/a.h)
    allowed=plan['walking' if opt.get('speed',0.)>0 else 'still']
    opt['crouch']=strength*min(1.,allowed/previous)


def floor(clip):
    import inspect_motion
    a=clip.actor
    p,r=clip.matrices()
    n=len(a.surface()['v'])
    low=np.full(len(p),np.inf)
    for i in range(0,n,4096):
        v=inspect_motion.vertices(a,p,r,np.arange(i,min(n,i+4096)))
        low=np.minimum(low,v[:,:,2].min(1))
    return float(low.min())


def clean(clip):
    """Recheck the corrected loop before replacing the first leg solve."""
    import inspect_motion,production_quality
    report=inspect_motion.audit(clip)
    edges=report['edge_length_ratio']
    if not (report['angular_step_degrees']['max']<45.
            and report['angular_speed_degrees']['max']<3000.
            and report['seam_degrees']['max']<33.
            and edges['p01']>production_quality.EDGE_MIN[1]
            and edges['p99']<production_quality.EDGE_MAX[1]):return False
    soles=report['footing']
    if len(soles)!=2:return False
    if clip.name=='crouch_walk':
        return all(1<row.get('frames',0)<=len(clip.poses) and
                   row['gap_cm']['max']<2. and row['integrated_slide_cm']<2.
                   and row['grounded_step_cm']['max']<1. for row in soles.values())
    return all(max(abs(row['min_z']),abs(row['max_z']))<2. for row in soles.values())


def solve(clip,fit):
    """Evaluate bounded corrections on private copies of the same recorded frames."""
    if (clip.name not in ('crouch','crouch_walk') or not clip.loop or clip.gun>=0
            or clip.actor.kind!='biped' or clip.actor.aux.get('hipZ',clip.actor.h)>.41*clip.actor.h
            or 'crouch_lift_cm' in clip.meta):
        return fit(clip,False)
    source=deepcopy(clip,{id(clip.actor):clip.actor})
    fit(clip,False)
    before=floor(clip)
    if before>=-1.5:return clip
    severe=clip.name=='crouch_walk' and before < -5.
    # A thick knee can meet the floor before the belly. Try one more bend
    # range only on a deep walking failure, always from the untouched take.
    for fraction in ((.46,.62) if severe else (.46,)):
        second=fraction>.46
        candidate=deepcopy(source,{id(source.actor):source.actor}) if severe and not second else source
        fit(candidate,fraction)
        if 'crouch_lift_cm' not in candidate.meta:continue
        after=floor(candidate)
        if not (-1.5<=after<1.5 and after>before+.5 and clean(candidate)):continue
        if second:
            # A capped lift must preserve the recorded loading and unloading
            # of the stride. Otherwise keep the failed motion for review.
            incoming=np.ptp([q.p[0,2] for q in clip.poses])
            outgoing=np.ptp([q.p[0,2] for q in candidate.poses])
            if outgoing<min(.006*clip.actor.h,.5*incoming):continue
        candidate.meta['crouch_floor_cm']=[round(before,3),round(after,3)]
        candidate.meta['crouch_reserve_fraction']=fraction
        clip.poses,clip.meta,clip.stride=candidate.poses,candidate.meta,candidate.stride
        break
    return clip


def clearance(clip,goals,fraction=.46):
    """Compute a lower bound for a crouch before solving the legs."""
    import feet
    a=clip.actor
    if (a.kind!='biped' or clip.name not in ('crouch','crouch_walk') or not clip.loop
            or clip.gun>=0 or len(goals)!=2 or a.aux.get('hipZ',a.h)>.41*a.h
            or 'crouch_lift_cm' in clip.meta):return
    m=a.surface()
    torso=[a.index[k] for k in ('pelvis','waist','chest')]
    mass=(np.isin(m['joints'],torso)*m['weights']).sum(1)
    ids=np.flatnonzero((mass>.94)&(m['v'][:,2]<.302*a.h))
    if len(ids)<32:return
    floor=m['v'][ids,2].min()
    if not supported(a.aux['hipZ']/a.h,float(floor/a.h)):return
    # Account for any skirt or hand that crosses the belly on the way down.
    legs=[a.index[k+s] for s in 'RL' for k in ('hip','knee','ankle','toe')]
    leg_mass=(np.isin(m['joints'],legs)*m['weights']).sum(1)
    ids=np.flatnonzero((leg_mass<.40)&(m['v'][:,2]<.615*a.h))
    import inspect_motion
    if not len(ids):return
    p,r=clip.matrices()
    n=len(p)
    if n<12 or not .25<clip.duration<8.:return
    z=np.full(n,np.inf)
    for i in range(0,len(ids),4096):
        pts=inspect_motion.vertices(a,p,r,ids[i:i+4096])
        z=np.minimum(z,pts[:,:,2].min(axis=1))
    # The lower leg can also roll through the ground when the belly
    # clears but the pelvis folds below a wide shoe. Reserve enough
    # hip-to-sole distance to keep a real bend in the knee.
    room=[]
    reserve=np.zeros(n)
    for goal in goals:
        base,hinge,end=goal['chain'][:3]
        delta=p[:,a.index[base]]-goal['goal']
        leg=a.length(hinge)+a.length(end)
        reach=.962*leg
        reserve=np.maximum(reserve,(fraction*leg-delta[:,2])*goal['contact'])
        up=np.sqrt(np.maximum(0.,reach**2-(delta[:,:2]**2).sum(1)))-delta[:,2]
        room.append(np.where(goal['contact']>.2,up,np.inf))
    depth=a.p[0,2]-.039*a.h-p[:,0,2]
    cap=np.maximum(0.,np.minimum.reduce([depth,*room]))
    rate=n/clip.duration
    lift=np.maximum(reserve,.013*a.h-z)
    if not np.any((lift>.5)&(np.roll(lift,1)>.5)):return
    # Never move more than the original 17.2% limit. Very short legs
    # can request more space than exists. On the second solve saturate
    # the lift and test the actual soles, floor and movement afterwards.
    if fraction>.46:cap=np.minimum(cap,.172*a.h)
    elif lift.max()>.172*a.h:return
    # Lead the bottom of the squat. Preserve most of the original
    # vertical motion and keep the upper body moving as one unit.
    lead=maximum_filter1d(lift,2*max(1,round(.056*rate))+1,mode='wrap')
    smooth=gaussian_filter1d(lead,max(1.,.047*rate),mode='wrap')
    up=np.maximum(lift,.68*smooth+.32*lead.max())
    up=np.minimum(up,np.maximum(0.,feet.smoother_min(cap,1.7,True,centered=True)))
    if np.min(z+up)<-.5 or np.max(abs(up-np.roll(up,1)))*rate>1.1*a.h:return
    if up.max()>.172*a.h+1.e-6:return
    for q,dz in zip(clip.poses,up):q.p[:,2]+=dz
    clip.meta['crouch_lift_cm']=round(float(up.max()),4)
    return True
