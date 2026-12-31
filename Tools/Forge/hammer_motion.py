"""Solve two personalized, event-aligned hammer arcs from a Sabin performance.

The actor, marker and film stay in the original camera units until retiming.
Only the upper-body mask and the prop transform RELATIVE to its support
bone are written. Lower-body planting, gliding and expression stay live.
"""
from pathlib import Path
from footage import calibration
import io
import json
import argparse
import hashlib
import struct
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.interpolate import PchipInterpolator
from scipy.spatial.transform import Rotation
from scipy.signal import find_peaks

import pose
import grip
import hammer_track
import hammer_solo
import hammer_recovery
from hammer_curl import wrap_slot
from pose import rx,ry,rz,unit,mix,ease,blendrot

SAMPLES=61
CONTACT=.43333333333333335
CLOCK=np.linspace(0.,1.,SAMPLES)
BEATS=np.array([0.,.16,.27,CONTACT,.538,.665,.865,1.])


def filtered(data,width=1.):
    return gaussian_filter1d(np.asarray(data,dtype=float),width,axis=0,mode='nearest')


def quaternion(m):
    return Rotation.from_matrix(m.reshape(-1,3,3)).as_quat().reshape(*m.shape[:-2],4)


def cleaned(m):
    q=quaternion(m)
    sign=np.where(np.sum(q[:-1]*q[1:],axis=-1,keepdims=True)<0.,-1.,1.)
    q[1:]*=np.cumprod(sign,axis=0)
    return filtered(q,1.06)


def sample(y,f):
    i=np.clip(np.floor(f).astype(int),0,len(y)-2)
    t=np.clip(f-i,0.,1.)
    return y[i]+(y[i+1]-y[i])*t.reshape((len(i),)+(1,)*(y.ndim-1))


def timings(side,front,scale,*,partial=False):
    # The side camera records the complete arc. Find a high-energy descent
    # and rebound, then use the front camera for independent wrist drift.
    x=filtered(side[:,0],1.35)
    z=filtered(side[:,1],1.24)
    depth=filtered(front[:,1],1.4)
    confidence=np.clip(side[:,2]/1.42,0.,1.)
    trust=filtered(confidence,2.3)
    agreement=1./(1.+((depth-z)/(22*scale))**2)
    z+=(depth-z)*agreement*(.29+.42*(1.-trust))
    hits,info=find_peaks(-z,distance=15,prominence=(7 if partial else 17)*scale)
    out=[]
    for hit,prom in zip(hits,info['prominences']):
        # Sometimes the raised hammer is higher in the original reference
        # than at the wind-up. Use backward travel to resolve that ambiguity.
        early=max(hit-32,0)
        if hit-early<7 or hit>len(x)-5:continue
        cand=np.arange(early,hit-4)
        lift=cand[np.argmax(z[cand]-.82*x[cand]+.23*(cand-hit))]
        fall=np.maximum(0.,-np.gradient(z))
        center=int(lift+np.argmax(fall[lift:hit+1]))
        center=min(max(lift+2,center),hit-2)
        approach=np.arange(early,center)
        high=int(approach[np.argmax(z[approach])])
        span=float(z[high]-z[hit])
        covered=float(np.mean(trust[lift:hit+1]))
        if span<(10. if partial else 23.)*scale or covered<.135:continue
        score=(.45*prom+.55*span)*(.49+.51*covered)*(.82+.18*np.mean(agreement[lift:hit+1]))
        if min(hit,len(x)-1-hit)<9:score*=.65
        out.append(dict(lift=int(lift),contact=int(center),low=int(hit),high=high,span=span,
                        score=float(score),coverage=covered))
    if not out:raise hammer_recovery.NoArc()
    out=sorted(out,key=lambda t:-t['score'])
    clean=[out[0]]
    for t in out[1:]:
        if abs(t['contact']-out[0]['contact'])>18 and t['score']>.43*out[0]['score']:
            clean.append(t)
            break
    return sorted(clean,key=lambda t:t['contact'])


def sample_times(beat,n):
    a,b,c=beat['lift'],beat['contact'],beat['low']
    # Keep the order, acceleration and follow-through of the take. Align
    # max head speed with the common network damage event, regardless of
    # how long the filmed actor paused above its shoulder.
    marks=[max(0,a-13),max(0,a-4),a,b,c,min(n-1,c+5),min(n-1,c+13),min(n-1,c+21)]
    return PchipInterpolator(BEATS,marks)(CLOCK)


def components(a):
    # value = (how much during carry, how much at full drive, excursion cap).
    weights={}
    for name in a.names:
        if a.kind=='biped':
            if name in ('waist','chest','neck','head'):
                weights[name]=(.39,.89,.51 if name in ('waist','chest') else .55)
            elif name.startswith(('clavicle','shoulder','elbow','wrist','palm')):
                weights[name]=(1.,1.,.37 if name.startswith('clavicle') else .85)
        elif a.kind=='radial':
            if name.startswith(tuple('t%d_'%n for n in a.aux['gripArms'])):
                weights[name]=(1.,1.,.86)
            elif name in ('waist','head'):weights[name]=(.15,.88,.69)
            elif name.startswith('t') and name.endswith(('_0','_1','_2','_3')):
                weights[name]=(0.,.24,.28)
        elif a.kind=='serpent':
            if name in ('rise0','chest','rise2','rise3','neck','head'):
                weights[name]=(.17,.84,.71)
        elif a.kind=='quadruped':
            if name in ('waist','chest','neck','head'):weights[name]=(.07,.63,.47)
            elif name.startswith(('ear','tail')):weights[name]=(.0,.48,.49)
        elif a.kind=='crawler':
            if name in ('chest','head','abdomen'):weights[name]=(.09,.85,.66)
            elif name.startswith('claw') and 'sockets' in a.aux.get('claws',{}):
                weights[name]=(1.,1.,.67)
        elif a.kind in ('ray','hover'):
            if name=='pelvis':weights[name]=(.04,.74,.71)
            elif name.startswith(('chest','head','fin','wing','tail','motor')):
                weights[name]=(.06,.61,.8)
    anchor={'biped':'chest','serpent':'neck','quadruped':'chest'}.get(a.kind,'pelvis')
    if not weights:raise ValueError('Missing upper body mask for '+a.kind)
    return anchor,weights


def two_hands(p,center,turn,scale,cuffs=(),compact=False,support_roll=.45):
    """Project both wrists onto the same rigid shaft. The upper hand
    travels with the boss and the lower hand absorbs the follow-through."""
    a=p.a
    weight=ease((a.size[0]/a.h-.26)/.14)
    opposed=compact and cuffs==('L','R')
    grips=[]
    for suffix,sign in pose.SIDES:
        names=[n+suffix for n in ('shoulder','elbow','wrist','palm')]
        sh,el,wr,pa=names
        shoulder=p.pos(sh).copy()
        radius=(a.length(el)+a.length(wr))*.976
        # On a measured sleeve collision, roll only the involved arm.
        # Keep the same shaft and hand spacing along it. The six-millimetre
        # allowance is in prop space, before the final finger/grasp solve.
        clear=suffix in cuffs
        radius_grip=(2.61 if sign>0 else 3.13)+(.6 if clear else 0.)
        ring=-6.4-.7*weight if sign>0 else 9.4-1.28*weight
        # A wide support sleeve can catch the end cap even after rolling.
        # Move both palms toward the butt, keeping 14 prop cm between them.
        # Fixed offsets throughout both swings avoid a sliding grip.
        if compact:ring=-8.5 if sign>0 else 5.5
        axes=turn
        if opposed:
            # Seat broad hands on opposite quadrants of the same shaft.
            # The offsets are fixed in prop space and bounded in body cm.
            axes=turn@rz(.80 if sign>0 else -.21)
            radius_grip+=min(1.2,.75/scale) if sign>0 else min(3.,1.8/scale)
        point=axes@np.array([-.4,sign*radius_grip,ring])*scale
        # Let the forearm roll around the handle instead of making the
        # wrist inherit the entire change in hammer pitch.
        target=center+point
        forward=unit(target-shoulder)
        # Oppose the lower grip and keep both wrists out of the butt cap.
        roll=(.76 if sign>0 else 1.78)+(.35 if clear else 0.)
        tangent=forward+.33*axes[:,0]-roll*sign*axes[:,1]
        sweep=unit(tangent-.53*(tangent@turn[:,2])*turn[:,2])
        offset=point-a.length(pa)*sweep
        grips.append((names,sign,shoulder,radius,offset,sweep,point))
    center=center.copy()
    for i in range(8):
        for names,sign,start,radius,offset,sweep,point in grips:
            d=center+offset-start
            center-=unit(d)*max(0.,np.linalg.norm(d)-radius)
    p.mount(0,center,turn,scale)
    worst=0.
    for names,sign,start,radius,offset,sweep,point in grips:
        sh,el,wr,pa=names
        goal=center+offset
        axis=unit(goal-start)
        film=p.at(el)-start
        swivel=unit(film-axis*(film@axis))
        # When the opposite hand crosses above the shoulder the elbow must
        # track in front of the chest. A downward pole becomes antiparallel
        # to the reach vector there and can flip the elbow over in one frame.
        high=ease((axis[2]+.18)/.68)
        pole=unit(np.array([-.26+1.16*high,sign*(.97+.68*weight),-.9]))
        pole=unit(pole+.19*swivel*ease(.7*(1.+swivel@pole)))
        park=pose.axis(a.bone(el),unit(np.array([.61,.57*sign,-.72])))
        pre=blendrot(park,p.rot(sh),.24)
        clear=sh[-1] in cuffs
        angle=.72 if compact else .40
        if opposed:angle=.40 if sign>0 else .36
        if clear:pole=Rotation.from_rotvec(axis*(angle*sign)).apply(pole)
        p.ik(sh,el,wr,goal,pole,pre,twist=-.17*sign if clear else 0.)
        if clear and compact and not opposed:
            # Pronate around the bone. The solved wrist stays put.
            p.r[p.idx[el]]=p.rot(el)@Rotation.from_rotvec(unit(a.bone(wr))*(support_roll*sign)).as_matrix()
        elbow=p.rot(el)
        hand=pose.axis(elbow@a.bone(pa),sweep)@elbow
        p.point(wr,hand)
        p.point(pa,hand)
        worst=max(worst,np.linalg.norm(p.at(pa)-center-point))
    return worst


def tentacles(p,center,turn,scale,seats=None):
    """Seat both measured curls on brass rings at different handle depths."""
    a=p.a
    pins=[]
    for i,sign in zip(a.aux['gripArms'],(1,-1)):
        names=[f't{i}_{j}' for j in range(10)]
        recorded=p.p[[p.idx[k] for k in names]]
        root=p.pos(names[0]).copy()
        upper=sum(a.length(k)for k in names[2:8])
        depart=unit(.75*unit(a.bone(names[1]))+.25*unit(np.array([.63,sign*.69,.35])))
        pivot=root+depart*a.length(names[1])
        seat=seats.get(i) if seats else None
        shift=turn@(seat[0] if seat else wrap_slot(a,i,sign,scale)[0])
        pins.append((i,sign,names,pivot,recorded,upper*.96,shift))
    center=center.copy()
    for _ in range(7):
        for _,_,_,pivot,_,upper,shift in pins:
            ray=center+shift-pivot
            center-=unit(ray)*max(0.,np.linalg.norm(ray)-upper)
    p.mount(0,center,turn,scale)
    worst=0.
    for i,sign,names,pivot,recorded,upper,shift in pins:
        grip.grip_curve(p,names[:8],recorded,center+shift,sign)
        seat=seats.get(i) if seats else None
        if seat:primary,tip=seat[1:3]
        else:_,primary,tip=wrap_slot(a,i,sign,scale,turn.T@p.rot(names[6]))
        p.point(names[7],turn@primary)
        p.point(names[8],turn@tip)
        p.point(names[9])
        worst=max(worst,np.linalg.norm(p.at(names[7])-center-shift))
    return worst

def curve(values):
    return PchipInterpolator(BEATS,np.asarray(values))(CLOCK)


def clear_dorsal_mallet(a,poses):
    """Steer a dorsal gimbal around the actual shell without moving its pivot.

    In mallet space each nearby vertex blocks an interval of angles about
    the barrel axis. Take the smallest continuous detour on one side of the
    actor. Never turn a deep intersection into a large unfilmed excursion.
    The separate post-skinning audit still has the final say.
    """
    import gimbal
    radius,arm=gimbal.RADIUS,gimbal.ARM
    frames=[[] for _ in poses]
    branches=np.zeros((2,len(poses)))
    for i,p in enumerate(poses[1:-1],1):
        points=(a.deform(p)['v']-p.weapon)@p.weaponR/p.weaponS
        margin=gimbal.MARGIN_CM/p.weaponS
        frames[i]=gimbal.nearby(points,p.weaponS)
        points=points[np.abs(points[:,0])<=gimbal.HALF+margin]
        r=np.hypot(points[:,1],points[:,2])
        valid=np.abs(r-arm)<radius+margin
        if not valid.any():continue
        r=r[valid]
        phi=np.arctan2(-points[valid,1],points[valid,2])
        half=np.arccos(np.clip((r*r+arm*arm-(radius+margin)**2)/(2*r*arm),-1.,1.))
        if not np.any(np.abs(phi)<half):continue
        for branch,direction in enumerate((1.,-1.)):
            lo=direction*phi-half
            hi=direction*phi+half
            reach=float(np.max(hi[lo<=0.]))
            while reach<gimbal.LIMIT:
                outer=float(np.max(hi[lo<=reach]))
                if outer<=reach:break
                reach=outer
            branches[branch,i]=reach
    side=int(np.argmin(branches.max(axis=1)+.15*branches.mean(axis=1)))
    arc=branches[side]
    if not arc.any():return
    if arc.max()>gimbal.LIMIT:
        tilt=gimbal.diagonal(frames,poses[0].weaponS)
        if tilt is not None:
            for p,turn in zip(poses,tilt):p.weaponR=p.weaponR@turn
        return
    # Spread each constrained point across neighbouring samples. The envelope
    # follows the recorded acceleration, with zero offset at both loop ends.
    k=np.arange(len(poses))
    smooth=(np.exp(-.5*((k[:,None]-k[None,:])/3.4)**2)*arc[:,None]).max(axis=0)
    steering=(1.-2.*side)*np.maximum(arc,filtered(smooth,.93)*1.07)
    steering*=ease(CLOCK/.092)*ease((1.-CLOCK)/.092)
    for p,angle in zip(poses,steering):
        p.weaponR=p.weaponR@rx(angle)


def windup_pitch(frame):
    """Tip the rising hammer forward. Release before the impact stencil."""
    return .70*ease((frame-1)/11)*ease((25-frame)/7)


def shoulder_reach(p,center,frame,level):
    """Protract the clavicles so two nearly straight arms can clear a wide chest.

    Rotate from the filmed pose, then solve both wrists against the same
    rigid handle. Never lengthen an arm or translate a hand on its own.
    """
    if type(level)!=int or level not in (1,2) or p.a.kind!='biped':raise ValueError('Unexpected shoulder reach')
    blend=ease((frame-1.)/12.)*ease((54.-frame)/14.)
    if blend<=0:return center
    theta=.12 if level==1 else .16
    for side,sign in pose.SIDES:
        name='clavicle'+side
        p.point(name,rz(-sign*theta*blend)@p.rot(name))
    shift=np.array([.0225 if level==1 else .0337,0.,-.0225])
    return center+shift*(p.a.h*blend)


def montage(a,ref,side,front,fit,beat,mask,cuffs=(),compact=False,support_roll=.45,windup=False,reach_level=0,solo=None,seats=None):
    frames=sample_times(beat,len(side))
    q=sample(cleaned(fit['rotations']),frames)
    r=Rotation.from_quat(q.reshape(-1,4)).as_matrix().reshape(SAMPLES,len(a.names),3,3)
    local=np.swapaxes(r[:,a.parent],-1,-2)@r
    local[:,0]=r[:,0]
    chalk=pose.Pose(a)
    chalk.r=ref['rotations'][0].copy()
    chalk.p=ref['positions'][0].copy()
    home=chalk.local()
    scale=float(ref['scale'][0])
    sxy=sample(filtered(side[:,:2],1.32),frames)
    # Match the two wrist observations using the fitted side-to-front time
    # warp. Limited lateral excursion protects the shoulder when views differ.
    fxy=sample(filtered(front[:,:2],1.58),np.interp(frames,fit['timeline'],np.arange(len(front))))
    pos=sample(filtered(fit['positions'],1.51),frames)
    swing=curve([0,.67,1,1,1,.83,.24,0])
    extend=curve([0,.04,.12,.89,1,.51,.08,0])
    charge=curve([0,.52,1,.039,0,0,0,0])
    peak=beat['span']
    lo=side[beat['low'],1]
    lift=filtered(np.clip((sxy[:,1]-lo)/peak,0.,1.),1.61)
    frontlift=np.clip((fxy[:,1]-lo)/peak,0.,1.)
    lift+=.17*(frontlift-lift)/(1+((lift-frontlift)*3.3)**2)
    # Recorded displacement from the initial grip in fore / side / height.
    center=ref['prop'][0]
    ray=filtered((np.column_stack((sxy[:,0],fxy[:,0],sxy[:,1]))-center)/(65.*scale),2.35)
    across=np.clip(ray[:,1],-1.,1.)
    width=curve([0,.22,.42,.1,-.11,-.22,-.11,0])
    curl=curve([.0,-.52,-.88,1.36,2.27,1.88,.32,0])
    # Source-body motion relative to the actual first frame, bounded only
    # where a single camera cannot observe axial twist. Never bake a second
    # displacement into the running legs.
    reference=fit['rotations'][0]
    local0=np.swapaxes(reference[a.parent],-1,-2)@reference
    local0[0]=reference[0]
    delta=Rotation.from_matrix((local@local0.transpose(0,2,1)).reshape(-1,3,3)).as_rotvec()
    delta=filtered(delta.reshape(SAMPLES,-1,3),2.)
    for name,(_,_,cap) in mask.items():
        j=a.index[name]
        axis=delta[:,j]
        size=np.linalg.norm(axis,axis=-1,keepdims=True)
        delta[:,j]*=cap*np.tanh(size/cap)/np.maximum(size,1.e-7)
    measured=filtered(sxy[:,0]/(scale*65.),1.13)
    # The cameras also see the weight transfer into the forward foot.
    # Bound translations by the actual hip height, keep ankles in gameplay
    # space and let the planted-leg solver take up the change in leg length.
    pressure=np.zeros((SAMPLES,3))
    if a.kind=='biped':
        hip=np.clip(chalk.p[0,2],28.,107.)
        movement=filtered(pos[:,0]-np.median(fit['positions'][:3,0],axis=0),2.12)
        limit=np.array([.079,.047,.182])*hip
        pressure=limit*np.tanh(movement/limit)
        pressure[:,2]=np.minimum(0.,pressure[:,2])-.029*hip*extend
        pressure=filtered(pressure,1.65)*swing[:,None]
        pressure[:,0]+=.035*hip*extend
        pressure[0]=pressure[-1]=0.
    poses=[]
    handles=[]
    miss=[]
    phase=curve([0.,.06,.11,.65,.97,.84,.15,0.])
    for i,t in enumerate(CLOCK):
        amt=swing[i]
        film=Rotation.from_rotvec(delta[i]*amt).as_matrix()@home
        p=pose.Pose(a).from_local(chalk.p[0].copy(),film)
        # A normalised rail constrains range, the individual recording
        # determines where on that rail the character pulls, hits and lifts.
        tip=measured[i]
        pitch=ref['q'][0]
        twist=width[i]+amt*.18*across[i]
        observed=np.arctan2(ray[i,0],ray[i,2])
        target=curl[i]
        diff=np.sin(observed-target)*min(1.,np.hypot(ray[i,0],ray[i,2]))
        reach=target+.32*np.tanh(diff/.81)+.22*(phase[i]-(1.-lift[i]))
        turn=rz(-.43*width[i])@rx(-twist)@ry(reach)
        orientation=blendrot(pitch,turn,amt)
        error=0.
        if a.kind=='biped':
            # Observed twist and drop plus a short, bounded swing from the
            # torso, so even the heaviest helmet clears the rising handle.
            chest='chest'
            reach0=sum(a.length(b+'R') for b in ('elbow','wrist','palm'))
            top=ease((a.h-a.at('head')[2])/reach0-.52)
            if top>0.:
                # Broad heads and tall hair send the return arc forward
                # until the striking face can pass the temple.
                outward=.68*top*ease((orientation[2,2]-.18)/.72)
                orientation=ry(outward)@orientation
            upper=(p.at('shoulderR')+p.at('shoulderL'))*.5
            forward=.67+.20*extend[i]-.22*charge[i]+.10*np.tanh(tip-1.)
            lateral=.16+width[i]*.71+.085*across[i]-.06*extend[i]
            vertical=-.22+.54*charge[i]-.32*extend[i]+.41*(lift[i]-.46)
            # Hand evidence enters relative to the filmed torso. The target
            # already includes the live parent, so no video root translation.
            filmHands=(pos[i,a.index['palmR']] if solo and ref.get('right_only',False)
                       else np.mean(pos[i,[a.index['palmR'],a.index['palmL']]],axis=0))
            raw=(filmHands-pos[i,a.index[chest]])/reach0
            d=np.array([forward,lateral,vertical])
            d+=np.tanh((raw-d)/.42)*np.array([.11,.094,.13])
            socket=upper+reach0*d
            move=mix(center,socket,amt)+np.array([4.9*top,1.8*top,0.])

        elif a.kind=='radial':
            lever=(a.size[0]*.26+a.h*.47)*.5
            push=np.clip(.18+.17*extend[i]-.16*charge[i]+.12*np.tanh(tip-1.),-.14,.39)
            drift=np.array([push,.56*width[i]+.15*across[i],.9*(lift[i]-.51)+.13*charge[i]])
            filmHands=np.mean([pos[i,a.index[f't{arm}_7']] for arm in a.aux['gripArms']],axis=0)
            drift+=.16*np.tanh((filmHands-center)/lever-drift)
            mantle=ease((a.size[1]/a.h-1.57)/1.1)
            move=center+lever*drift*amt+a.h*np.array([.043+.051*mantle,0.,.018*mantle])

        else:
            socket=grip.socket(p)
            # The chest, carapace or belly is always the fixed end of the
            # pivot. Never copy the camera's apparent slip into the socket.
            bias=0.
            if a.kind=='ray':
                # Maintain an underslung position through a wing beat.
                target=1.36+.70*(1.-lift[i])-.22*charge[i]
                reach=target+.27*np.sin(observed-target)
                bias=5.*extend[i]
            else:
                reach=np.clip(reach,-1.06,2.51)
                bias=8.*extend[i]
            push=amt*scale*np.array([bias+2.5*np.tanh(tip),2.6*across[i],(lift[i]-.34)*4.3])
            turn=rz(-.07*width[i])@rx(-.15-.19*twist)@ry(reach)
            if a.kind=='ray':
                # The pivot underneath the keel sweeps laterally, clearing
                # the leading edge even at maximum wing pitch.
                turn=rz(1.17*charge[i]-.64*extend[i]+.19*across[i])@turn
            orientation=blendrot(pitch,turn,amt)
            move=mix(center,socket,amt)+push
            if 'sockets' in a.aux.get('claws',{}):
                # The head swings in a forward arc. A rearward backswing
                # would put the cap through the eyes of a low crawler.
                safe=.265+np.logaddexp(0.,(reach-.265)/.143)*.143
                turn=rz(-.158*width[i])@rx(-.11-.164*twist)@ry(safe)
                orientation=blendrot(pitch,turn,amt)
                move[2]+=amt*scale*(4.*extend[i]+6.*lift[i])
            elif a.kind=='crawler':
                move[2]+=a.h*.143+7.*scale*extend[i]
            if a.kind=='quadruped':
                move[1]+=max(2.,a.size[1]*.56-a.h*.304)
        handles.append((move.copy(),orientation.copy()))
        poses.append(p)
    # Denoise the measured shaft as a rigid object before projecting the
    # grips. Filtering joint angles after IK causes visible handle skating.
    translations=filtered([k[0]for k in handles],2.8)
    turns=Rotation.from_quat(filtered(cleaned(np.array([k[1] for k in handles])),2.27)).as_matrix()
    end=ease(CLOCK/.118)*ease((1.-CLOCK)/.118)
    for i,p in enumerate(poses):
        center0=mix(handles[0][0],translations[i],end[i])
        rot=blendrot(handles[0][1],turns[i],end[i])
        # Some broad caps protrude well outside the skull landmarks.
        # Tilt the prop before solving the wrists, only on a measured
        # backswing obstruction. Keep both planted feet and the impact.
        if windup and 1<i<25:rot=ry(windup_pitch(i))@rot
        # Rounded head plus the rim of the two caps. Enforce clearance in
        # the rehearsal frame. The live anchor still follows slope and gait.
        size=scale*(21.*abs(rot[2,0])+13.*np.hypot(rot[2,1],rot[2,2]))
        gap=center0[2]+65.*scale*rot[2,2]-size
        gap+=pressure[i,2]
        if gap<11.:
            amount=np.logaddexp(0.,(5.-gap)/2.3)*2.3
            if a.kind=='radial':
                center0[2]+=amount
            else:
                fraction=np.clip((5.+size-center0[2]-pressure[i,2])/(65.*scale),-.985,.985)
                correction=np.arcsin(fraction)-np.arcsin(np.clip(rot[2,2],-1.,1.))
                soft=.05*np.logaddexp(0.,correction/.05)
                axis=unit(np.cross(rot[:,2],np.array([0.,0.,1.])))
                rot=Rotation.from_rotvec(axis*soft).as_matrix()@rot
        error=0.
        if reach_level:center0=shoulder_reach(p,center0,i,reach_level)
        if solo:error=hammer_solo.solve(p,center0,rot,scale,solo)
        elif a.kind=='biped':error=two_hands(p,center0,rot,scale,cuffs,compact,support_roll)
        elif a.kind=='radial':error=tentacles(p,center0,rot,scale,seats)
        else:p.mount(0,center0,rot,scale)
        p.fk()
        p.transfer=pressure[i]
        miss.append(error)
    if a.kind=='crawler' and 'sockets' not in a.aux.get('claws',{}):
        clear_dorsal_mallet(a,poses)
    return poses,frames,np.array(miss)


def pack_quat(m):
    q=quaternion(np.array(m))
    if not np.isfinite(q).all():raise ArithmeticError('Unusable swing')
    return np.rint(q*32767.).astype('<i2').tobytes()


def packet(a,anchor,mask,takes):
    handle=io.BytesIO()
    def text(value):
        data=value.encode()
        handle.write(struct.pack('<I',len(data))+data)
    handle.write(struct.pack('<4sIIIf',b'MAL2',len(mask),len(takes),SAMPLES,takes[0][0].weaponS))
    text(anchor)
    indices=[]
    for name,(idle,drive,limit) in mask.items():
        text(name)
        handle.write(struct.pack('<ff',idle,drive))
        indices.append(a.index[name])
    for take in takes:
        if len(take)!=SAMPLES:raise ValueError('Frame count changed')
        for j,p in enumerate(take):
            # Store the shaft relative to its support, so any live
            # root correction or ground offset moves both as one piece.
            handle.write(np.asarray(p.transfer,dtype='<f4').tobytes())
            parent=p.rot(anchor).T
            handle.write(np.asarray(parent@(p.weapon-p.at(anchor)),dtype='<f4').tobytes())
            handle.write(pack_quat(parent@p.weaponR))
            handle.write(pack_quat(p.local()[indices]))
    return handle.getvalue()


def solve(role,take='swing',save=True,cuffs=(),*,compact=False,support_roll=.45,windup=False,reach=0,solo=None,seats=None,partial=False):
    src=Path('runs')/role
    root=src/'clips'/take
    cfg=json.loads((Path('assets')/role/'creature.json').read_bytes())
    a=pose.Actor(cfg['bind'])
    if seats and (a.kind!='radial' or not set(seats).issubset(a.aux['gripArms'])):
        raise ValueError('Unexpected tentacle grip')
    if type(reach)!=int or (reach and (not windup or compact or cuffs or reach not in (1,2))):
        raise ValueError('Shoulder reach requires the two-handed windup')
    if windup and a.kind!='biped':raise ValueError('Only a biped can angle the hammer over its head')
    if compact and (a.kind!='biped' or cuffs not in (('L',),('L','R'))):
        raise ValueError('Compact grip requires a measured support sleeve conflict')
    if support_roll!=.45 and (not compact or cuffs!=('L',) or support_roll!=.10):
        raise ValueError('Unknown support grip')
    anchor,mask=components(a)
    with np.load(src/'ref'/(calibration(take)+'.npz'),allow_pickle=False) as data:ref=dict(data)
    recorded_solo=bool(ref.get('right_only',False))
    if recorded_solo and solo is None:solo='right'
    if solo is not None:
        if solo not in hammer_solo.HOLDS or a.kind!='biped' or cuffs or reach or compact:
            raise ValueError('Invalid one-handed correction')
        windup=True
    side,front,head,scale=hammer_track.run(role,take,cache=save)
    fit=dict(np.load(root/'fit.npz'))
    if fit['positions'].shape!=(len(side),len(a.names),3):raise ValueError('Incompatible recording')
    def alternate():
        return hammer_track.front_first(src/'films'/(take+'.mp4'),scale,head,cfg['layout'])
    try:
        side,front,beats,restored=hammer_recovery.resolve(side,front,scale,head,fit,a.kind,timings,alternate,right_only=recorded_solo)
    except hammer_recovery.NoArc:
        if not partial:raise
        side,front,beats,restored=hammer_recovery.partial(side,front,scale,fit,timings)
    tracks=[]
    summaries=[]
    for beat in beats:
        poses,frames,miss=montage(a,ref,side,front,fit,beat,mask,cuffs,compact,support_roll,windup,reach,solo,seats)
        tracks.append(poses)
        centers=np.array([p.transfer+p.weapon+p.weaponR[:,2]*(65*scale) for p in poses])
        v=np.diff(centers,axis=0)
        speed=np.linalg.norm(v,axis=1)
        ij=round(CONTACT*(SAMPLES-1))
        rotation=np.array([p.local() for p in poses])[:,[a.index[k]for k in mask]]
        delta=rotation[1:]@np.swapaxes(rotation[:-1],-2,-1)
        step=Rotation.from_matrix(delta.reshape(-1,3,3)).magnitude().reshape(SAMPLES-1,-1)
        pivot=np.unravel_index(np.argmax(step),step.shape)
        row=dict(beat=beat,maxSlip=float(max(miss)),contact=centers[ij].round(2).tolist(),
                 travel=float(speed.sum()),peakStep=float(speed.max()),
                 drop=float(-min(p.transfer[2] for p in poses)),minHeight=float(centers[:,2].min()),maxJointStep=float(np.degrees(step.max())),
                 hotJoint=list(mask)[pivot[1]],at=int(pivot[0]),
                 impact=float(np.linalg.norm(centers[ij+1]-centers[ij-1])*.5),
                 loopDelta=float(np.max(abs(centers[0]-centers[-1]))))
        summaries.append(row)
    payload=packet(a,anchor,mask,tracks)
    model=dict(role=role,take=take,rig=a.kind,samples=SAMPLES,anchor=anchor,
        performance=hashlib.sha256(payload).hexdigest(),motion=hashlib.sha256((root/'fit.npz').read_bytes()).hexdigest(),
        film=hashlib.sha256((src/'films'/(take+'.mp4')).read_bytes()).hexdigest(),
        profileObservations=int((side[:,2]>.18).sum()),frontObservations=int((front[:,2]>.18).sum()),
        strikes=summaries)
    if solo:model.update(one_hand=solo,recorded_one_hand=recorded_solo)
    if restored:model['arc_source']=restored
    if cuffs:model['adjusted_cuffs']=list(cuffs)
    if windup:model['windup_pitch_rad']=.7
    if reach:model['shoulder_reach']=reach
    if compact and cuffs==('L','R'):model.update(compact_grip=True,opposed_grip=True)
    elif compact:model.update(compact_grip=True,support_roll_rad=support_roll)
    if save:save_packet(root,payload,model)
    return tracks,model,payload


def save_packet(root,payload,model):
    (root/'swing.pnm').write_bytes(payload)
    (root/'swing.json').write_text(json.dumps(model,indent=2,allow_nan=False)+'\n')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('roles',nargs='+')
    parser.add_argument('--take',default='swing')
    args=parser.parse_args()
    failed=[]
    for role in args.roles:
        try:
            tracks,meta,_=solve(role,args.take)
            worst=max(meta['strikes'],key=lambda x:x['maxJointStep'])
            print(role[:9],meta['rig'],len(tracks),'swing',
                  'joint %.1f'%worst['maxJointStep'],worst['hotJoint'],worst['at'],
                  'step %.1f slip %.2f low %.1f'%(worst['peakStep'],worst['maxSlip'],worst['minHeight']),
                  'at',np.round(worst['contact']).astype(int),flush=True)
        except Exception:
            import traceback
            traceback.print_exc()
            failed.append(role)
    if failed:raise SystemExit('Rejected '+str(failed))
