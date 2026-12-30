"""Keep an oversized head off the stock without sacrificing finger contact.

Try a small head adjustment first. A broader stance can advance one
shoulder and bring a short support arm down the rail toward the receiver.
Aim and recoil use the same settings or both stay on the original take.
The weapon orientation, timing, scale and primary grip are fixed.
"""
from copy import deepcopy

import numpy as np

import pose
import rear_grip
import steady


def eligible(clip):
    a=clip.actor
    if (a.kind!='biped' or not 0<=clip.gun<5 or len(clip.poses)<12 or
            pose.forward_mount(a) or a.aux.get('handFans') or
            'cheek_room' in clip.meta or 'grips_cm' not in clip.meta):
        return False
    if not .4<=clip.poses[0].weaponS<=.74:return False
    reach=sum(a.length(j+'L') for j in ('elbow','wrist','palm'))
    if not .15*a.h<=reach<=.31*a.h:return False
    import clearance
    face=clearance.face(a)
    return len(face)>12 and np.ptp(face[:,1])>.32*a.h


def rail(clip):
    # Unit-prop stations on the fore-end. Bound travel before the trigger
    # guard and recheck contact against the real mesh after posing.
    g=clip.gun
    if g==0 or clip.name.startswith('reload'):return np.zeros(3)
    scale=clip.poses[0].weaponS
    back,y,z=scale*np.array([(0,0,0),(14,1.9,2.8),(18.5,7.4,5.1),
                             (15,0,0),(24,6.5,5.5)][g])
    rear,front=np.asarray(clip.meta['grips_cm'],float)
    back=min(back,front[0]-max(6.*scale,rear[0]+8.*scale))
    if back<=0:raise ValueError('No free rail')
    return np.array([back,y,z])


def candidate(c,turn,shift,travel,pitch=-.145,roll=.095,look=0.):
    a=c.actor
    z=deepcopy(c,{id(a):a})
    lean=pose.ry(pitch)@pose.rx(roll)
    for q in z.poses:
        q.point('waist',pose.rz(.35*turn)@q.rot('waist'))
        q.point('chest',pose.rz(turn)@q.rot('chest'))
        if not look:q.point('neck',pose.rz(.28*turn)@lean@q.rot('neck'))
        q.point('head',pose.rz(look)@lean@q.rot('head'))
        q.fk()
    if not turn and not np.any(shift) and not np.any(travel):return z
    p,r=c.matrices()
    hz=(len(p)-int(not c.loop))/c.duration
    pos,_=z.matrices()
    # The secondary grip moves in prop space. Move the actual wrist
    # through the same displacement for every frame, including recoil.
    hand=np.stack([q.weaponR for q in z.poses])@travel
    grips=np.asarray(z.meta['grips_cm'],float).copy()
    grips[1]-=travel
    if np.any(travel) and rear_grip.length(grips[1]-grips[0])<max(
            a.length('palmL'),a.length('palmR')):
        raise ValueError('Insufficient room between palms')
    z.meta['grips_cm']=grips.tolist()
    delta=np.broadcast_to(shift,hand.shape)
    # Intersect both reach spheres. Leave a bend in each elbow so the
    # pole does not reverse when the stock moves back into the shoulder.
    for _ in range(3):
        for side in ('R','L'):
            u=p[:,a.index['wrist'+side]]-pos[:,a.index['clavicle'+side]]+delta
            if side=='L':u=u-hand
            limit=sum(a.length(k+side) for k in ('shoulder','elbow','wrist'))-.38
            delta=delta-rear_grip.unit(u)*np.maximum(rear_grip.length(u)-limit,0.)[:,None]
    if not np.isfinite(delta).all() or rear_grip.length(delta).max()>.148*a.h:
        raise ValueError('Excessive gun movement')
    for side in ('R','L'):
        chain=[x+side for x in ('clavicle','shoulder','elbow','wrist','palm')]
        cols=[a.index[k] for k in chain]
        if any(a.parent[j]!=i for i,j in zip(cols,cols[1:])):
            raise ValueError('Unexpected arm')
        cp,sp,ep,wp=(p[:,j] for j in cols[:4])
        wrist=wp+delta-(hand if side=='L' else 0.)
        links=[a.length(k) for k in chain[1:4]]
        newcp=pos[:,cols[0]]
        shoulder,elbow=rear_grip.project(newcp,sp+(newcp-cp),ep,wrist,links,.27,hz,c.loop,rim=.37)
        for i,q in enumerate(z.poses):
            for n,(old,new) in enumerate(((sp,shoulder),(ep,elbow),(wp,wrist))):
                j=cols[n]
                q.point(chain[n],pose.axis(old[i]-p[i,j],new[i]-q.at(chain[n]))@r[i,j])
                q.pos(chain[n+1])
            if side=='R':q.weapon=q.weapon+delta[i]
    for q in z.poses:q.fk()
    return z


def surface(c):
    """Per frame, return the minimum stock distances for the head,
    trunk and each sleeve. Include the forehead above the pad region.
    """
    import bracing
    from inspect_motion import vertices
    a=c.actor
    m=a.surface()
    labels=np.full(len(a.names),-1)
    for part,group in enumerate((('head',),('neck','chest','waist','pelvis'),
                  ('clavicleR','shoulderR','elbowR'),('clavicleL','shoulderL','elbowL'))):
        for k in group:labels[a.index[k]]=part
    region=labels[m['joints'][:,0]]
    ids=np.flatnonzero((region>=0)&(m['v'][:,2]>a.at('pelvis')[2]-.07*a.h))
    indices=region[ids]
    if len(np.unique(indices))!=4:raise ValueError('Missing head, torso or arms')
    p,r=c.matrices()
    field=bracing.field(c.gun)
    stop=field.start+(field.shape-1)*field.step
    g=np.stack([q.weapon for q in c.poses])
    rot=np.stack([q.weaponR for q in c.poses])
    s=np.array([q.weaponS for q in c.poses])
    result=np.full((len(g),4),5.)
    for i in range(0,len(g),16):
        sl=slice(i,i+16)
        pts=(vertices(a,p[sl],r[sl],ids)-g[sl,None])@rot[sl]/s[sl,None,None]
        x,y,z=pts.transpose(2,0,1)
        lx,ly,lz=field.start
        hx,hy,hz=stop
        t,j=np.nonzero((x>=lx)&(y>=ly)&(z>=lz)&(x<=hx)&(y<=hy)&(z<=hz))
        if len(j):
            np.minimum.at(result,(i+t,indices[j]),field(pts[t,j])*s[i+t])
    return result


def stable(c):
    """Apply the motion acceptance limits before replacing any take."""
    from inspect_motion import audit
    from test_touch import measure
    d=audit(c,full=True)
    if not (d['max_fk_error_cm']<=.0005 and d['angular_step_degrees']['max']<28
            and d['angular_speed_degrees']['max']<1750
            and d['angular_accel_deg_per_60hz_step2']['max']<24
            and (not c.loop or d['seam_degrees']['max']<19)
            and d['edge_length_ratio']['p01']>.45 and d['edge_length_ratio']['p99']<2.35
            and d['gear_floor_cm']>2. and d['prop_accel_cm_per_60hz_step2']['max']<4.
            and d['rear_grip_error_cm']['max']<.15):return False
    if c.name.startswith(('aim_','fire_')) and not (
            d['fore_grip_distance_cm']['max']<.5 and d['heading_offset_degrees']['max']<24):
        return False
    touch=measure(c.actor,c)
    for key in ('primary','support'):
        hand=touch[key]
        if key=='support' and hand['release'] and c.name.startswith('reload'):continue
        dist=hand['min_distance_cm']
        if not (hand['samples'] and -2.05<=dist['min']<=dist['max']<=.39):return False
    return True


def stances(c):
    # Try an unchanged grip first. Larger translations use the spare
    # length available on two-handed fore-ends. Offsets in reference cm.
    yield 0.,np.zeros(3),np.zeros(3),-.17
    if c.name.startswith('carry_'):
        # Running has no fixed sight line. Look over the optic, keeping
        # the neck on its original path and leaving the sleeves untouched.
        yield 0.,np.zeros(3),np.zeros(3),-.255,.175,.12
    scale=c.poses[0].weaponS/.54
    if c.name.startswith('reload') or c.gun==0:
        for turn,x,y,z in [(.31,6.5,5.,-2.5),(.36,13.,4.,4.),(.4,11.,15.,-4.)]:
            yield turn,scale*np.array([x,y,z]),np.zeros(3),-.145
        return
    travel=rail(c)
    near=(.35,2.2,3.,-3.)
    low=(.48,3.2,6.,-4.)
    raised=(.53,6.,13.,2.)
    wide=(.38,5.,14.,5.)
    if c.name.startswith('carry_'):options=[near,low,raised]
    elif c.gun==4:options=[raised,wide,(.33,8.,19.,-4.)]
    elif c.name.startswith(('aim_','fire_')):options=[low,raised,wide]
    else:options=[raised,wide,low]
    for turn,x,y,z in options:
        yield turn,np.array([travel[0],0.,0.])+scale*np.array([x,y,z]),travel,-.145


def fit(clips):
    """All or nothing across aim / fire. Leave every input immutable."""
    if not clips or not all(eligible(c) for c in clips):return clips
    first=clips[0]
    if any(c.actor is not first.actor or c.gun!=first.gun for c in clips):return clips
    if len(clips)>1 and any(not np.allclose(c.meta['grips_cm'],first.meta['grips_cm'],atol=.02)
                            for c in clips):return clips
    try:
        gap=min(float(steady.profile(c).min()) for c in clips)
        if gap>=-.45 or not np.isfinite(gap):return clips
        previous=[surface(c) for c in clips]
        for turn,offset,travel,*lean in stances(first):
            try:
                trials=[candidate(c,turn,offset,travel,*lean) for c in clips]
                after=min(float(steady.profile(c).min()) for c in trials)
                if not after>=.23:continue
                shifts=[np.stack([q.weapon-p.weapon for p,q in zip(c.poses,t.poses)])
                        for c,t in zip(clips,trials)]
                if len(clips)>1:
                    center=shifts[0].mean(0)
                    if max(rear_grip.length(m-center).max() for m in shifts)>2.2:continue
                for trial,base in zip(trials,previous):
                    mesh=surface(trial)
                    if mesh[:,0].min()<.14:break
                    # A current contact with the butt is OK. No new
                    # buried sleeve or shoulder and no deeper contact.
                    trunk=mesh[:,1:]
                    if np.any(trunk.min(0)<np.minimum(0.,base[:,1:].min(0))-.045):break
                    if np.any(np.minimum(trunk,0.).mean(0)<np.minimum(base[:,1:],0.).mean(0)-.06):break
                    if not stable(trial):break
                else:
                    for t,d in zip(trials,shifts):
                        t.meta['cheek_room']=dict(before_cm=round(gap,3),after_cm=round(after,3),
                            turn_deg=round(float(np.degrees(turn)),2),
                            shift_cm=round(float(rear_grip.length(d).max()),3),
                            rail_cm=round(float(travel[0]),3))
                    return trials
            except (ValueError,ArithmeticError):
                continue
    except (ValueError,ArithmeticError):
        pass
    return clips


def finish(clips):
    """Group by prop and keep the original order written by the cutter."""
    groups={}
    for i,c in enumerate(clips):
        if c.gun<0:continue
        pair=c.name.startswith(('aim_','fire_'))
        groups.setdefault((c.gun,None if pair else i),[]).append(i)
    result=list(clips)
    for (_,single),ids in groups.items():
        batch=[clips[i] for i in ids]
        if single is None and (len(batch)!=2 or {c.name.split('_')[0] for c in batch}!={'aim','fire'}):
            continue
        for i,c in zip(ids,fit(batch)):result[i]=c
    return result
