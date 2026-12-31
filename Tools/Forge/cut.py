"""Convert filmed, fitted movement into the in-place game library on Sabin.
Performer uses the same library for inspection, locomotion and combat.
"""
from pathlib import Path
import argparse,json,time
import numpy as np
from scipy.ndimage import gaussian_filter1d
import direct,feet,grip,pose,tentacles,timing,gestures
from timing import Take,Motion,gaussian,polar,vectors,matrices
from pose import ease,mix,unit,rx,ry,rz,axis,I,blendrot,WEAPONS
from export import load_clip

def soft(t,sigma):return gaussian(t,sigma,False)
def between(a,b,n):return np.clip(n,a,b)

def peak(take,bias=None,first=.1,last=.87,kind='fast'):
    n=take.N
    energy=take.energy() if bias is None else bias
    if kind=='slow':energy=-energy
    e=soft(energy,.96)
    i,j=round(first*n),round(last*n)
    return int(i+np.argmax(e[i:j]))

def clip_range(take,name,mid,width,seconds,loop=False,soft=.69,samples=None):
    span=min(width,take.N-2.)
    start=np.clip(mid-span*.5,.35,take.N-1.35-span)
    count=round(seconds*50) if samples is None else samples
    return take.edit(name,float(start),float(span),count,seconds,loop,0.,soft,.153 if width<98 else .065)

def hold(take):
    key=take.key
    a=take.a
    head=take.pt('head')[:,2]
    root=take.p[:,0,2]
    energy=take.energy()
    if key=='idle':return take.edit(key,2.,119.,232,4.98,True,0.,.93,.044)
    if key=='crouch':
        signal=soft(-(.51*root+.49*head)-2.5*energy,4.)
        low=peak(take,signal,.21,.79)
        return clip_range(take,key,low,32.,2.42,True,1.03)
    if key in ['glide','fall']:
        stable=peak(take,soft(-energy,7.),.31,.71)
        return clip_range(take,key,stable,59.,2.25,True,.99)
    if key in ['down','win','heal','turn']:
        duration=dict(down=1.35,win=3.8,heal=1.97,turn=1.31)[key]
        return gestures.gesture(take,duration)
    if key=='hit':
        middle=peak(take,soft(energy,1.7))
        return clip_range(take,key,middle+2,41.,.47,False,1.03,32)
    if key in ['start','stop']:
        # First acceleration and last braking, including the settling overshoot.
        active=soft(energy,2.1)
        threshold=np.percentile(active[4:-3],92)*.49
        peaks=np.flatnonzero(active>threshold)
        if key=='start':
            at=peaks[0] if len(peaks) else 10
            mid=at+4
        else:
            at=peaks[-1] if len(peaks) else 89
            mid=at-2
        return clip_range(take,key,mid,23.,.41,False,.66,30)
    if key in ['jump','landing']:
        if a.kind=='biped':ends=['ankleR','ankleL']
        elif a.kind=='crawler':ends=a.aux['feet']
        elif a.kind=='quadruped':ends=['frontR','frontL','backR','backL']
        else:ends=['pelvis']
        series=np.stack([take.pt(j)[:,2] for j in ends])
        # A forepaw-led bound can start on the hind legs. A single rear
        # paw in contact must not hide the entire action. The octopus launches
        # its mantle before gathering its tips, so use the mantle as the clock.
        contact=series.min(0) if a.kind=='biped' else series.mean(0)
        height=soft(contact+.32*root,1.37)
        apex=peak(take,height,.12,.83)
        floor=np.percentile(height,23)
        threshold=floor+.113*(height[apex]-floor)
        before=np.flatnonzero(height[:apex]<threshold)
        after=np.flatnonzero(height[apex:]<threshold)
        lift=before[-1] if len(before) else apex-16
        landing=apex+(after[0] if len(after) else 16)
        if key=='landing':
            return clip_range(take,key,min(take.N-10.,landing+7.),26.,.38,False,.87,27)
        start=max(.35,min(lift,apex-7)-1.)
        last=min(take.N-1.35,max(landing,apex+7)+1.)
        clip=take.edit(key,start,last-start,51,.75,False,0.,.77)
        clip.meta['launch']={'apex':int(apex),'lift':int(lift),'land':int(landing)}
        return clip
    raise ValueError('No time direction for '+key)

def common_filter(clip):
    """Filter high-frequency axial jitter of occluded distal bones. Keep the
    body root and the filmed gesture, and let the contact pass handle the sole."""
    a=clip.actor
    rows=clip.poses
    p,r=clip.matrices()
    hz=len(p)/clip.duration
    width=max(.43,min(1.56,hz*.0175))
    if clip.name=='swap':width=max(width,len(p)*.069)
    if clip.name.startswith('reload'):width=max(width,len(p)*.026)
    rr=polar(gaussian(r,width,clip.loop))
    if clip.name in ['turn','down','win','heal']:
        rr=gestures.settle_motion(clip,rr)
    elif clip.name in ['jump','landing','fall','start','stop','hit','glide']:
        from fair import fair
        s=.036 if clip.name in ['jump','glide','fall'] else .025
        if a.kind=='biped':
            s=dict(start=.041,stop=.035,hit=.030,landing=.038).get(clip.name,s)
        rr=fair(rr,np.clip(s*hz,1.,3.1),clip.loop)
    # Preserve the shoulder impulse while the knees take the load.
    trunk=max(width,.031*hz) if a.kind=='biped' and clip.name=='hit' else width
    root=gaussian(p[:,0],trunk,clip.loop)
    center=np.median(root,0)-a.p[0]
    center[2]=0.
    # Remove camera translation. Small visible side-to-side weight shifts survive.
    if clip.name not in ['down','start','stop','win']:
        root[:,:2]-=center[:2]*.89
    drift=root[:,:2]-a.p[0,:2]
    limit=.195*a.h
    root[:,:2]=a.p[0,:2]+limit*np.tanh(drift/limit)
    for i,q in enumerate(rows):
        q.p[0]=root[i]
        q.r=rr[i].copy()
        q.fk()
    return clip

def human_air(clip):
    """Actor movement owns the ballistic trajectory. Retain the filmed folding
    and extension in the legs and torso relative to that trajectory."""
    rows=clip.poses
    a=clip.actor
    ref=a.p[0,2]
    for p in rows:
        rel=p.p[0,2]-ref
        p.p[:,2]+=ref+.024*a.h+.045*a.h*np.tanh(rel/(.091*a.h))-p.p[0,2]
        for label,s in pose.SIDES:
            hip,knee,boot,toe=[n+label for n in ('hip','knee','ankle','toe')]
            pre=p.rot(boot).copy()
            # Prevent knee inversion, or a toe looping behind its own heel.
            pole=feet.knee_dir(p,s,hip,knee,boot,np.array([1.,s*.15,0.]),.61)
            d=(p.at(boot)-p.at(hip)).copy()
            d[1]=np.clip(d[1],-.074*a.h,.074*a.h)
            target=p.at(hip)+d
            feet.two_links(p,hip,knee,boot,target,pole,rz(s*.037),.045)
            pitch=np.arctan2(-pre[2,0],pre[0,0])
            pitch=feet.softlimit(pitch if pitch>-1.7 else pitch+np.pi*2,-.42,1.27,.17)
            p.point(boot,rz(s*.071)@ry(pitch))
            p.point(toe,p.rot(boot))
    import transient
    transient.fold(clip)
    clip.meta['in_place']=True
    return clip

def pin_surface(clip,airborne=False):
    """Sweep actual sole vertices. This catches heel and toe roll, and
    unanticipated contact after a stumble or a full-body celebration."""
    from inspect_motion import vertices
    a=clip.actor
    p,r=clip.matrices()
    m=a.surface()
    select=np.flatnonzero((m['v'][:,2]<.224*a.h) if clip.name!='down' else np.ones(len(m['v']),bool))
    low=[]
    for j in range(0,len(p),18):
        low.extend(vertices(a,p[j:j+18],r[j:j+18],select)[:,:,2].min(axis=1))
    low=np.array(low)
    keep=np.minimum(low,0.) if airborne else low
    offset=feet.smoother_min(keep,1.63,clip.loop)
    for i,frame in enumerate(clip.poses):frame.p[:,2]-=offset[i]
    return clip

def compose(take,clip,held=False):
    a=clip.actor
    common_filter(clip)
    key=take.key
    air=key in ('jump','fall','glide')
    if a.kind=='biped':
        if not held:
            import transient
            transient.advance(clip)
        feet.settle_spine(clip)
        import pivot
        pivot.align(clip)
        if key=='turn' and not held:
            import turn_clearance
            turn_clearance.refine(clip)
        if key=='win':
            import deltoid
            deltoid.follow(clip)
        if key=='down':
            gestures.recover_feet(clip)
            gestures.fall_timing(clip)
        if key in ['start','stop','win','turn','down']:
            pin_surface(clip,key=='win')
        elif air:human_air(clip)
        else:feet.planted_biped(clip)
    elif a.kind=='radial':
        tentacles.slide_wrap(a,clip.poses,clip,key,take.axis(),held)
        if not held:
            tentacles.ground(clip,air or key=='win')
            if air:
                # Stakes in the ground and free flight have different origins.
                # Remove the arc of the mantle. Keep the filmed relative distance
                # to every arm and allow tips to trail under it in free flight.
                n=len(clip.poses)
                eta=np.linspace(0.,1.,n)
                low=tentacles.envelope(a,clip.poses)
                height=np.array([f.p[0,2]-a.p[0,2] for f in clip.poses])
                flight=(np.sin(np.pi*eta)**2) if key=='jump' else np.ones(n)
                shift=height-a.h*.103*np.tanh(height/(a.h*.13))
                safe=np.maximum(low+.325*a.h*flight,0.)
                shift=feet.smoother_min(np.minimum(shift,safe),2.,clip.loop)
                for i,f in enumerate(clip.poses):f.p[:,2]-=shift[i]
                clip.meta.update(in_place=True,flight_cm=[round(float(t),3) for t in shift])
    elif a.kind=='quadruped':
        import paws
        paws.settle(clip,key)
    elif a.kind=='crawler':
        import skitter
        skitter.settle(clip,key)
    elif a.kind=='hover':
        import floatrig
        floatrig.suspend(clip,key)
    elif a.kind=='serpent':
        import serpent
        serpent.slither(clip,key)
    elif a.kind=='ray':
        import fins
        fins.swim(clip,key)
    if air and a.kind not in ('ray','hover','serpent'):
        from inspect_motion import vertices
        if a.kind=='radial':z=tentacles.envelope(a,clip.poses)
        else:
            p,r=clip.matrices()
            m=a.surface()
            sample=np.flatnonzero(m['v'][:,2]<.235*a.h)
            z=vertices(a,p,r,sample)[:,:,2].min(1)
        if key=='jump':
            t=np.linspace(0.,1.,len(z))
            weight=1.-ease(np.minimum(t,1.-t)/.216)
            pin=gaussian(z,1.3)*weight
            pin[0]=z[0]
            pin[-1]=z[-1]
            for i,f in enumerate(clip.poses):f.p[:,2]-=pin[i]
        clip.meta['in_place']=True
    return clip

def arms(clip,take,props,style):
    if take.a.kind=='biped':
        import short_reach,steady,rear_grip
        def hold(shot):
            grip.attach(shot,take,props,style)
            steady.finish(shot)
        from hold_profile import stance
        with stance(take.a,clip.name) as reserve:
            raw=short_reach.rehearsal(clip,style)
            hold(clip)
            return rear_grip.fit(short_reach.regrip(clip,raw,style,hold),style,reserve=reserve)
    grip.attach(clip,take,props,style)
    if take.a.kind=='radial':
        import approach
        for p in clip.poses:
            approach.solve(p,take.a.aux['gripArms'][0])
            if take.a.spec.get('curl_weights'):
                approach.solve(p,take.a.aux['gripArms'][1],.71,support=True)
        tentacles.ground(clip)
    return clip

def weapon(shot):
    props=grip.prop_fit(shot)
    aim,fire=grip.weapon_timing(shot,props)
    name=shot.key
    if name.startswith('carry_'):
        # Recover an independent run for this prop. Align phase with the
        # unarmed cycle for blending in the locomotion controller.
        shot.key='run'
        clip=feet.gait(shot,held=True)
        shot.key=clip.name=name
        yield arms(clip,shot,props,'carry')
        return
    if name in ('swap','reload') or name.startswith('reload_'):
        kind='swap' if name=='swap' else 'reload'
        length=.61 if name=='swap' else (1.87 if name in ['reload_shotgun','reload_sniper'] else 1.45)
        if kind=='swap':
            # Keep one continuous dip from the film. Fitting all five seconds
            # into an equip gesture amplified small tracking errors tenfold.
            motion=props[1](shot.t)
            dip=peak(shot,-soft(motion[:,2]-shot.p[:,0,2],4.4),.18,.80)
            clip=clip_range(shot,name,dip,52.,length,False,1.04,72)
        else:
            clip=clip_range(shot,name,61.5,118.,length,False,.68,96)
        yield arms(compose(shot,clip,True),shot,props,kind)
        return
    for style,cut in [
        ('study',shot.edit(name,2.,118.,248,4.95,True,0.,.69,.065)),
        ('ready',clip_range(shot,'ready_'+name,16,29.,2.55,True,1.14,112)),
        ('aim',clip_range(shot,'aim_'+name,aim,29.,2.03,True,.99,94)),
        ('fire',clip_range(shot,'fire_'+name,fire+4.,19.,.28,False,.64,22))]:
        yield arms(compose(shot,cut,True),shot,props,style)

def edit(shot):
    for clip in assemble(shot):
        if clip.actor.kind=='radial':
            import mantle,openhook
            mantle.lean(clip)
            openhook.open_arms(clip)
        yield clip

def assemble(shot):
    if shot.key in timing.GAITS:yield feet.gait(shot)
    elif shot.key in WEAPONS or shot.key in ['reload','swap'] or shot.key.startswith(('reload_','carry_')):
        yield from weapon(shot)
    else:
        clip=hold(shot)
        yield compose(shot,clip)

def run(role,take_names=None,pilot=False,force=False,dest='cut',crown=False):
    root=Path('runs')/role
    stage='pilot' if pilot else 'clips'
    cfg=json.loads((Path('assets')/role/'creature.json').read_text())
    import stock_reference
    a=stock_reference.actor(cfg['bind'],root/'ref')
    actions=take_names or direct.ACTIONS
    out=root/dest
    for name in actions:
        name_in_file=name.split('_v')[0] if '_v' in name else name
        data=root/stage/name/'fit.npz'
        if not data.is_file():continue
        target=out/(name_in_file+'.json')
        if not force and target.is_file() and target.stat().st_mtime>=data.stat().st_mtime:continue
        stamp=time.monotonic()
        take=Take(role,a,name,stage,crown=crown)
        edits=list(edit(take))
        for clip in edits:
            if a.kind=='biped' and clip.gun<0:
                import handpose,wing_clearance
                handpose.finish(clip)
                wing_clearance.apply(clip)
                if clip.name=='down':pin_surface(clip)
            if a.kind=='biped' and clip.loop:
                import low_swing
                low_swing.apply(clip)
        if a.kind=='biped' and any(c.gun>=0 for c in edits):
            import cheek_room
            edits=cheek_room.finish(edits)
        for clip in edits:
            if crown:clip.meta['crown_fit']=take.revised
            if clip.gun>=0 and a.restored_mount:
                clip.meta['restored_mount']=a.restored_mount
            clip.meta['stage']=stage
            clip.store(out)
        print(role,name,'=>',','.join(clip.name for clip in edits),round(time.monotonic()-stamp,2),'s',flush=True)
if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--pilot',action='store_true')
    ap.add_argument('--actions',nargs='+')
    ap.add_argument('--crown',action='store_true')
    ap.add_argument('--dest',default='cut')
    ap.add_argument('--force',action='store_true')
    args=ap.parse_args()
    for role in args.roles:run(role,args.actions,args.pilot,args.force,args.dest,args.crown)
