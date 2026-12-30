"""Fit a rigid weapon to the take and close the grasp against known handle geometry."""
import numpy as np
from scipy.interpolate import CubicSpline
import barrel,feet,pose,clearance,mechanism
from lenses import Capture
from pose import rx,ry,rz,mix,ease,axis,unit,I,WEAPONS,SUPPORT,blendrot
from timing import gaussian,polar,vectors,matrices

def filtered(x,s=.95):
    # Reject a single bad optical flow frame without suppressing the recoil.
    from scipy.ndimage import median_filter
    return gaussian(median_filter(x,size=(3,)+(1,)*(x.ndim-1),mode='nearest'),s)

def support_point(g):
    if g==0:return np.array([2.5,-4.2,-3.])
    if g==1:return np.array([17.,-1.7,-.35])
    return SUPPORT[g]+[-1.,-1.9,-2.25]

def human(p,g,center,R,scale,reload=0.,aiming=False,lock=False,calibrate=True,cell=0.,sweep=None):
    a=p.a
    if not lock:center=clearance.adjust(p,g,center,R,scale)
    # Project onto the convex intersection of the two reachable grip spheres.
    # Both forearms stay slightly bent at full extension.
    grips=[]
    for side,s in pose.SIDES:
        sh,el,wr,pa=[key+side for key in ('shoulder','elbow','wrist','palm')]
        start=p.pos(sh).copy()
        point=np.array([.0,1.75,-1.25]) if s==1 else mix(support_point(g),[9.,-8.,-10.],reload)
        direction=unit(R@np.array([.925,-.185*s,.26 if s>0 else .52]))
        contact=None
        blend=(1.-reload if s<0 else 1.)
        if calibrate and getattr(a,'shape_grip',False):
            import palmfit
            seated,contact=palmfit.glove(a,g,int(s<0),scale)
            point=seated/scale
            if s<0 and reload>0:
                # Travel around the fore-end instead of drawing a straight
                # line through it. Reach a separately fitted magazine grip.
                import gauntlet
                fetch,turn=gauntlet.seat(a,g,1,scale,magazine=True)
                t=ease(reload)
                arc=np.sin(np.pi*reload)
                drift=.65*a.length(pa)/scale+2.4
                point=mix(point,fetch/scale,t)+arc*drift*np.array([.03,-.81,-.89])
                point+=mechanism.TRAVEL[g,0]*cell
                contact=blendrot(contact,turn,t)
                if sweep is not None:
                    point+=sweep[0]
                    contact=sweep[1]@contact
            blend=1.
            direction=unit(R@contact@unit(a.bone(pa)))
        offset=R@point*scale-a.length(pa)*direction
        radius=(a.length(el)+a.length(wr))*.974
        start=clearance.protract(p,sh,center+offset,radius)
        delta=center+offset-start
        excess=np.linalg.norm(delta)-radius
        softness=max(4.6,a.length(pa)*.89)
        if excess>-softness:
            adjust=.72*ease((excess+softness)/(2.2*softness))
            aim=unit(center+R@point*scale-start)
            if contact is not None:
                # Let a fitted glove give less than a bare marker. Preserve
                # contact when an extended elbow tries to tip a large hand.
                offset_angle=np.arccos(np.clip(direction@aim,-1.,1.))
                width=.018 if s<0 else .028
                adjust=width*np.tanh(adjust*offset_angle/width)/max(offset_angle,1.e-7)
            direction=unit(mix(direction,aim,adjust))
            offset=R@point*scale-a.length(pa)*direction
        grips.append((sh,el,wr,pa,s,start,offset,radius,direction,contact,blend))
    center=center.copy()
    for i in range(5):
        for sh,el,wr,pa,s,start,offset,radius,direction,contact,blend in grips:
            d=center+offset-start
            center-=unit(d)*max(0.,np.linalg.norm(d)-radius)
    p.mount(g,center,R,scale)
    clearance.lean(p,g,center,R,scale)
    for sh,el,wr,pa,s,start,offset,radius,direction,contact,blend in grips:
        goal=center+offset
        v=unit(goal-start)
        observed=p.at(el)-start
        swivel=unit(observed-v*(v@observed))
        neutral=np.array([-.26,s*.63,-.92])
        strength=.51 if not aiming else .59
        proximity=ease((swivel@unit(neutral)+.3)*1.45)
        pole=unit(mix(unit(neutral),swivel,strength*proximity))
        # Respect the shoulder twist without inheriting noise in a hidden wrist.
        pre=blendrot(rz(-s*.16),p.rot(sh),.40)
        p.ik(sh,el,wr,goal,pole,pre)
        fore=p.rot(el)
        hand=axis(fore@a.bone(pa),direction)@fore
        if contact is not None:
            # Keep the recorded swivel on the upper arm. Once the hand
            # touches, lock roll to the prop until the palm lets go.
            desired=R@contact
            hand=blendrot(hand,axis(desired@a.bone(pa),direction)@desired,blend)
        p.point(wr,hand)
        p.point(pa,hand)

def grip_curve(p,keys,recorded,end,sign):
    """A discrete arc with measured unequal segment lengths. The first link
    follows the web. Solve total deflection, then align its chord to the grip.
    No distributed length error and no kink where two FABRIK passes meet."""
    a=p.a
    start=p.pos(keys[0])
    length=np.array([a.length(k) for k in keys[1:]])
    depart=unit(.75*unit(a.bone(keys[1]))+.25*unit(np.array([.63,sign*.69,.35])))
    shoulder=start+length[0]*depart
    target=end-shoulder
    axisX=unit(target)
    along=length[1:]
    if sign>0 and a.spec.get('curl_weights') and len(along)==6:
        import armfold
        anchor=shoulder-np.array([0.,0.,p.p[0,2]-a.p[0,2]])
        links=armfold.chain(along,target,recorded,anchor,a.h,sign)
        arc=np.vstack([start,shoulder,shoulder+np.cumsum(links,axis=0)])
        p.chain(keys,arc)
        return
    phase=.5-(np.cumsum(along)-.5*along)/along.sum()
    elbow=recorded[3]-.5*(recorded[0]+recorded[7])
    pole=unit(np.array([.38,sign*1.0,-.36]))+.27*unit(elbow)
    pole[2]=np.clip(pole[2],-.42,.0)
    axisY=unit(pole-axisX*(pole@axisX))
    chord=np.linalg.norm(target)
    # Choose the minimum-bending positive arc that satisfies the chord.
    lo=0.;hi=5.81
    for i in range(19):
        mid=(lo+hi)*.5
        theta=phase*mid
        dist=np.hypot(along@np.cos(theta),along@np.sin(theta))
        if dist>chord:lo=mid
        else:hi=mid
    v=along[:,None]*(np.cos(theta)[:,None]*axisX+np.sin(theta)[:,None]*axisY)
    v=v@axis(v.sum(0),target).T
    if a.spec.get('curl_weights',a.spec.get('graft_rear',False)):
        # Rotate the measured arc about the grip chord as a rigid curve.
        # Both end constraints and every segment length survive this step.
        # Rolling just enough to lift the elbow keeps a small pistol from
        # making the whole animal balance on one dangling forearm.
        bend=np.cumsum(v,axis=0)
        along_arc=bend@axisX
        span=bend@axisY
        upright=np.array([0.,0.,1.])-axisX*axisX[2]
        limit=np.linalg.norm(upright)
        if limit>.035 and span[:-1].max()>1.:
            floor=p.p[0,2]-a.p[0,2]+a.h*np.array([.145,.113,.083,.071,.068])
            deficit=floor-shoulder[2]-along_arc[:-1]*axisX[2]
            required=np.max(np.where(span[:-1]>.2,deficit/np.maximum(span[:-1],.2),-2.))
            top=unit(upright)
            side=unit(np.cross(axisX,top))
            if side@axisY<0:side=-side
            if required>axisY[2]-.053:
                shift=axisY[2]+.029*np.logaddexp(0.,(required-axisY[2])/.029)
                alpha=np.clip(shift/limit,-.98,.963)
                free=alpha*top+np.sqrt(1.-alpha*alpha)*side
                v=v@axis(axisY,free).T
    arc=np.vstack([start,shoulder,shoulder+np.cumsum(v,axis=0)])
    p.chain(keys,arc)

def wrap_frame(a,i,s):
    # Keep the last two links wrapped in the handle's own frame. Transporting
    # the twist from a moving sixth segment can reverse roll on the exact
    # frame when the outside of the curl is opposite to the shaft.
    cache=a.__dict__.setdefault('_handle',{})
    if i not in cache:
        p=pose.Pose(a)
        keys=[f't{i}_{j}' for j in range(10)]
        center=socket(p)+np.array([.027,-.03,.0])*a.h
        goal=center+np.array([0.,4.15,-.8] if s>0 else [16.,-6.,-.35])
        grip_curve(p,keys[:8],p.p[[p.idx[k] for k in keys]],goal,s)
        a.__dict__.setdefault('_incoming',{})[i]=p.rot(keys[6]).copy()
        side=np.array([0.,s,0.])
        up=np.array([0.,0.,1.])
        p.swing(keys[7],keys[8],p.pos(keys[7])+unit(.87*up-.40*side),p.rot(keys[6]))
        p.swing(keys[8],keys[9],p.pos(keys[8])+unit(-side-.52*up),p.rot(keys[7]))
        cache[i]=(p.rot(keys[7]).copy(),p.rot(keys[8]).copy())
    return cache[i]

def octopus(p,g,center,R,scale,reload=0.,lock=False,cell=0.,sweep=None):
    a=p.a
    if not lock:center=clearance.adjust(p,g,center,R,scale)
    p.mount(g,center,R,scale)
    for i,s in zip(a.aux['gripArms'],[1,-1]):
        grip=np.array([0.,.5,-.8]) if s>0 else mix(support_point(g),[8.,-12.,-9.],reload)
        goal=center+R@grip*scale
        keys=[f't{i}_{j}' for j in range(10)]
        original=p.p[[p.idx[k] for k in keys]]
        start=p.pos(keys[0])
        # Preserve observed curvature, then project it onto a reach-preserving
        # tentacle. Last two links wrap over the handle instead of stretching.
        side=R@np.array([0.,s,0.])
        primary,tip=wrap_frame(a,i,s)
        pin=goal+side*3.65
        if getattr(a,'shape_grip',False):
            import palmfit
            hand,end=primary,tip
            shift,primary,tip=palmfit.curls(a,g,int(s<0),scale,hand,end)
            if s<0 and reload>0.:
                fetch,d,e=palmfit.curls(a,g,1,scale,hand,end,magazine=True)
                t=ease(reload)
                # Roll the suckers away from the fore-end before curling
                # inwards again. The contact patch follows the moving part.
                arc=np.sin(np.pi*reload)
                shift=mix(shift,fetch,t)+scale*(arc*np.array([0.,-6.8,-5.7])+mechanism.TRAVEL[g,0]*cell)
                primary,tip=blendrot(primary,d,t),blendrot(tip,e,t)
                if sweep is not None:
                    shift+=scale*sweep[0]
                    primary,tip=sweep[1]@primary,sweep[1]@tip
            pin=center+R@shift
        grip_curve(p,keys[:8],original,pin,s)
        p.point(keys[7],R@primary)
        p.point(keys[8],R@tip)
        p.point(keys[9])

def socket(p):
    a=p.a
    if a.kind=='hover':
        import floatrig
        return floatrig.socket(p)
    if a.kind=='serpent':
        import serpent
        return serpent.socket(p)
    if a.kind=='quadruped':return p.at('chest')+p.rot('chest')@np.array([.014,.304,.142])*a.h
    if a.kind=='crawler':
        if 'sockets' in a.aux.get('claws',{}):
            import pincer
            return pincer.support(p)
        from skitter import dorsal
        return dorsal(p)+p.r[0]@np.array([2.4,0.,11.8])*np.clip(a.size.max()/211,.75,1.09)
    if 'wing' in a.aux:
        import feathers
        return feathers.socket(p)
    if a.kind=='ray':return p.p[0]+p.r[0]@np.array([.074,.027,-.211])*a.size[1]
    if a.kind=='radial':
        offset=a.aux.get('sightline',{}).get('offset',0.)
        return p.p[0]+(np.array([.37,.147,.475])+offset)*a.h-a.p[0]
    return p.at('palmR')

def prop_fit(take):
    """Fuse optical weapon tracking with two-view hand detections, in cm.
    On a soft lock or disappearing barrel, take the fitted palms as the reference."""
    c=Capture(take.role,take.name,take.dir.parent.name=='pilot')
    center,pitch,confidence=barrel.track(c)
    center=center/c.zoom[:,None]
    center[:,1]/=c.framing[:,0]
    a=take.a
    g=c.gun
    scale=c.ref.weaponS
    loose=take.key.startswith('reload') or take.key=='swap'
    q=filtered(confidence,1.03)
    x=filtered(center,.55)
    hand=np.zeros_like(x)
    if a.kind=='biped':
        hand=take.pt('palmR')+[0,-1.75*scale,1.25*scale]
    elif a.kind=='radial':
        hand=take.pt(f"t{a.aux['gripArms'][0]}_7")-[0,3.4,-.8]
    else:
        for j in range(take.N):
            p=pose.Pose(a)
            p.p=take.p[j];p.r=take.r[j]
            hand[j]=socket(p)
    # Do not chase a drifting prop beyond a plausible hand separation.
    weight=q[:,[0,1,0]]**1.4*[.86,.27,.84]
    residual=x-hand
    residual*=1./(1.+(np.abs(residual)/(a.h*.113))**4)
    action=hand+residual*weight
    action=filtered(action,.83)
    angle=filtered(np.clip(pitch,-1.3 if loose else -.72,1.12 if loose else .75),.67)
    angle=angle*np.maximum(.27,np.clip(q[:,0]*1.62,0.,1.))
    return c,CubicSpline(take.t,np.column_stack([action,angle,hand])),scale,q

def weapon_timing(take,props):
    c,f,scale,confidence=props
    action=f(take.t)
    height=action[:,2]
    # Most raised-weapon takes have a low ready -> aim -> pulse -> aim -> lower arc.
    # Pick stable windows from the middle, independent of the keyed duration.
    v=np.linalg.norm(np.gradient(action[:,:3],axis=0),axis=-1)
    score=-v-3.*np.abs(action[:,3])+.035*(height-height[0])
    window=round(.12*take.N)
    energy=gaussian(score,window*.42)
    middle=round(.15*take.N)+int(np.argmax(energy[round(.15*take.N):round(.79*take.N)]))
    recoil=action[:,0]-gaussian(action[:,0],5.)
    cue=round(.32*take.N)
    shot=cue+np.argmin((recoil+action[:,3]*5.)[cue:round(.72*take.N)])
    return middle,int(shot)

def focus(clip,style,coords):
    # Keep the captured tilt and roll, then bring the gaze back to the target
    # the performer is bracing against. Do not follow the instantaneous kick.
    a=clip.actor
    for i,p in enumerate(clip.poses):
        front=p.rot('head')[:,0]
        look=rz(-.004)@ry(.063+coords[i,3]*.098)[:,0]
        align=axis(front,look)
        neck=blendrot(I,align,.31)@p.rot('neck')
        head=blendrot(I,align,.775)@p.rot('head')
        p.point('neck',neck)
        p.point('head',head)

def pocket(p,g,center,R,scale):
    """Keep the stock on the padded area between the clavicle and arm.
    Preserve filmed movement around that pivot including the kick."""
    a=p.a
    pad=mix(p.at('shoulderR'),p.at('clavicleR'),.283)
    at=pad+R@np.array([.047,0.,.019 if g==1 else .043])*a.h
    end=R@np.array([-[0.,17.,28.,30.,32.][g]-1.79,0.,5.8])*scale
    rest=at-end
    spring=a.h*np.array([.0175,.024,.03])
    return rest+spring*np.tanh((center-rest)/(.118*a.h))

def pad_depth(clip):
    """Signed distance along the stock to the weighted shoulder. Negative
    means the heel is floating. Account for the rubber pad's small pitch."""
    from inspect_motion import vertices
    g=clip.gun
    a=clip.actor
    m=a.surface()
    if not hasattr(a,'sleeve'):
        allowed=[a.index[n] for n in ['chest','waist','neck','shoulderR','clavicleR']]
        relevant=np.isin(m['joints'][:,0],allowed)&(m['v'][:,1]>-a.h*.05)
        relevant&=np.linalg.norm(m['v']-a.at('shoulderR'),axis=1)<a.h*.184
        loc=np.flatnonzero(relevant)
        _,keep=np.unique(np.round(m['v'][loc],2),axis=0,return_index=True)
        a.sleeve=loc[keep]
    if len(a.sleeve)<20:return np.zeros(len(clip.poses))
    p,r=clip.matrices()
    v=vertices(a,p,r,a.sleeve)
    q=np.stack([row.weapon for row in clip.poses])
    rot=np.stack([row.weaponR for row in clip.poses])
    scale=clip.poses[0].weaponS
    x,y,z=np.einsum('nvi,nij->jnv',v-q[:,None,:],rot)/scale
    at=x+[0,17,28,30,32][g]+1.755-.08*(z-5.2)
    penalty=np.hypot(np.maximum(0,abs(y)-3.62),np.maximum(0.,abs(z-5.2)-6.76))
    depth=np.max(at-2.57*penalty,axis=1)*scale
    return np.clip(depth,-9.,12.)

def seat(clip,original,w,style):
    # Move the lifting shoulder into a stock which has been pushed outward
    # by the cheek. The shoulder arc pivots about the captured clavicle.
    p0,r0=original
    rows=clip.poses
    g=clip.gun
    slack=w@pad_depth(clip)
    correction=feet.softlimit(.98*slack-.39,-7.8,5.2,1.25)
    for j,p in enumerate(rows):
        R=p.weaponR
        goal=p.weapon+R[:,0]*correction[j]
        p.p=p0[j].copy()
        p.r=r0[j].copy()
        travel=np.clip((.14-slack[j])*.49,0.,3.8)
        shoulder=p.at('shoulderR')-p.at('clavicleR')
        press=axis(shoulder,shoulder+travel*R[:,0])
        p.point('clavicleR',press@p.rot('clavicleR'))
        human(p,g,goal,R,p.weaponS,aiming=True,lock=True)
    clip.meta['shoulder_fit_cm']=round(float(np.median(slack)),3)
    # The animated jaw and the simplified head hull can differ. Keep the
    # optic clear of both. Ease corrections over the whole recoil pulse.
    import facefit
    gap,shift=facefit.clearance_path(clip,1.36)
    shift=np.where(gap<1.24,shift,0.)
    for j,p in enumerate(rows):
        R=p.weaponR
        if clearance.gap(p,g,p.weapon,R,p.weaponS)>=1.2:continue
        for step in np.arange(.24,8.,.24):
            if clearance.gap(p,g,p.weapon+R[:,1]*step,R,p.weaponS)>1.46:
                shift[j]=max(shift[j],step)
                break
    if shift.max()>.01:
        needed=-feet.smoother_min(-np.minimum(shift,7.8),max(2.1,len(rows)*.065),clip.loop)
        for j,p in enumerate(rows):
            if needed[j]<.001:continue
            R=p.weaponR
            goal=p.weapon+R[:,1]*needed[j]
            # Keep the clavicle from the freshly pressed shoulder.
            press=p.rot('clavicleR').copy()
            p.p=p0[j].copy()
            p.r=r0[j].copy()
            p.point('clavicleR',press)
            human(p,g,goal,R,p.weaponS,aiming=True,lock=True)
        clip.meta['stock_lateral_cm']=round(float(needed.max()),3)

def polish_mount(clip,style,original):
    """Track the measured grip path with a minimum-acceleration constraint.

    A forearm near its reach limit and a stock brushing a cheek both amplify
    single-frame noise. Solve the whole constrained curve, then put the hands
    back on the rigid body. The barrel recoil stays in its own rotation track.
    """
    from fair import operators
    frames=clip.poses
    a=clip.actor
    g=clip.gun
    hz=(len(frames)-int(not clip.loop))/clip.duration
    center=np.stack([p.weapon for p in frames])
    seconds=dict(swap=.041,aim=.044,study=.034,ready=.04,carry=.033,reload=.034,fire=.020)[style]
    w,_=operators(len(frames),clip.loop,round(seconds*hz,2),(False,)*len(frames))
    pressed=a.kind=='biped' and g and style in ('aim','fire')
    if pressed:
        import shortwing
        # Keep the recorded forward mount when pulling the stock into
        # a conventional pocket would require a shorter upper arm.
        pressed=shortwing.stock_reachable(a,g,frames[0].weaponS)
        if not pressed:clip.meta['forward_stock']=True
    if pressed:
        # Settle into the upper sleeve while retaining the film's recoil.
        d=w@pad_depth(clip)
        correction=.94*d-(.39 if style=='aim' else .73)
        for j,p in enumerate(frames):center[j]+=p.weaponR[:,0]*correction[j]
        clip.meta['stock_travel_cm']=round(float(np.median(correction)),3)
    goal=w@center
    if a.kind=='radial':
        import mantle
        goal=mantle.avoid(clip,original,goal)
    if a.kind in ('biped','radial'):
        # Reproject both hands without applying a second protraction to the shoulder.
        p0,r0=original
        def project(i,p,adjustment=None):
            p.p=p0[i].copy()
            p.r=r0[i].copy()
            t=i/(len(frames)-1)
            arm=mechanism.catch(t) if style=='reload' else 0.
            cell=mechanism.detent(t,g) if style=='reload' else 0.
            if a.kind=='biped':human(p,g,goal[i],p.weaponR,p.weaponS,arm,style in ('aim','fire'),lock=True,cell=cell,sweep=adjustment)
            else:octopus(p,g,goal[i],p.weaponR,p.weaponS,arm,lock=True,cell=cell,sweep=adjustment)
        for i,p in enumerate(frames):project(i,p)
        if style=='reload':
            import withdraw
            refinement=withdraw.refine(clip)
            if refinement is not None:
                for i,p in enumerate(frames):
                    if np.any(refinement[0][i]):project(i,p,(refinement[0][i],refinement[1][i]))
    else:
        # A spring on the harness can absorb changes in the direction of
        # the separating plane when the cheek passes the end of the stock.
        for i,p in enumerate(frames):p.weapon=goal[i].copy()
    if pressed:
        seat(clip,original,w,style)
    clip.meta['mount_travel_adjustment_cm']=round(float(np.max(np.linalg.norm(goal-center,axis=1))),3)

def attach(clip,take,props,style='study'):
    c,f,scale,confidence=props
    g=c.gun
    a=take.a
    if a.kind=='biped':
        if ((a.folder/'hand_capture.json').is_file() and a.aux.get('handFans')) or pose.reach_scale(a)<.6999:
            # The camera and its time marks keep the original scale.
            # The finished stock must fit the *new* cuff and palm centres.
            clip.meta['capture_scale']=float(scale)
            scale=pose.reach_scale(a)
        import palmfit
        a.shape_grip=True
        clip.meta['grips_cm']=[palmfit.glove(a,g,k,scale)[0].tolist() for k in range(2)]
        if a.aux.get('handFans'):
            import grasp
            grasp.record(clip,g,scale,style)
        for side in range(2):
            fit=getattr(a,'_finger_drives',{}).get((int(g),side,round(float(scale),4)))
            if fit:clip.meta.setdefault('digits',{})['RL'[side]]=fit[1]
    if a.kind=='radial':
        import palmfit
        a.shape_grip=True
        clip.meta['grips_cm']=[palmfit.curls(a,g,k,scale,*wrap_frame(a,i,1-2*k))[0].tolist()
                               for k,i in enumerate(a.aux['gripArms'])]
    clip.gun=g
    x=clip.meta['clock']
    count=len(clip.poses)
    t=np.arange(count)/(count if clip.loop else count-1)
    if clip.loop:
        blend=x['overlap']
        u=(t+x['phase']+blend)%1.-blend
        weight=ease((u+blend)/(blend*2))
        coords=mix(f(np.clip(x['start']+(u+1)*x['span'],0.,take.N-1.)),
                   f(np.clip(x['start']+u*x['span'],0.,take.N-1.)),weight[:,None])
    else:
        coords=f(x['frames'])
    if style=='reload' and hasattr(clip,'prop_lift'):
        # The recovered camera displacement applies equally to the hand and
        # the observed weapon. Preserve their relative trajectory and pitch.
        coords[:,2]+=clip.prop_lift
        coords[:,6]+=clip.prop_lift
    width=.75*count/max(5.,x['span'])
    # A swap is a short cut from a much longer take. Suppress frequency
    # content above what the accelerated cut could play back smoothly.
    if style=='swap':width=max(width,count*.090)
    if style=='reload':width=max(width,count*.038)
    coords=gaussian(coords,width,clip.loop)
    clip.meta['weapon_tracking']=dict(side=float(confidence[:,0].mean()),front=float(confidence[:,1].mean()),
                                      rest_scale=float(scale),style=style,model=WEAPONS[g])
    ready=style=='ready'
    aiming=style in ['aim','fire']
    loose=style in ['reload','swap']
    mounted=[]
    import short_reach
    short_reach.align(clip,style)
    if a.kind=='biped' and aiming:focus(clip,style,coords)
    original=clip.matrices() if a.kind in ('biped','radial') else None
    for i,p in enumerate(clip.poses):
        pull=(np.sin(t[i]*np.pi)**1.5 if loose else 0.)
        reload=mechanism.catch(t[i]) if style=='reload' else 0.
        cell=mechanism.detent(t[i],g) if style=='reload' else 0.
        xyz=coords[i,:3].copy()
        angle=float(coords[i,3])
        yaw=-.018
        roll=-.029
        if ready:
            angle=.294+.37*angle
            xyz+=scale*np.array([-3.,3.,-8.])
        elif aiming:
            angle=angle*.155 if style=='aim' else angle*.64
            yaw=-.006
            if style=='fire':
                pulse=float(ease(t[i]/.18)*(1.-ease((t[i]-.19)/.81)))
                angle-=pulse*[.115,.073,.082,.171,.113][g]
                xyz+=scale*np.array([-3.36,0.,1.03])*pulse
        elif style=='reload':
            angle=angle*.5-.58*pull
            roll-=.71*pull
            yaw-=.21*pull
            xyz+=scale*np.array([-3.5,3.,-2.])*pull
        elif style=='swap':
            # Short animals lower the stock, leaving room for the long muzzle.
            reach=dict(hover=.39,serpent=.372,crawler=.327,biped=.645,quadruped=.427,ray=.305,radial=.482)[a.kind]
            angle=.34*angle+reach*pull
            roll+=.27*pull
            xyz+=scale*np.array([0.,4.2,-6.])*pull
        else:
            angle=float(np.clip(angle,-.35,.41))
        if a.kind=='ray' and g==4 and style=='reload':
            # A long scope on a belly mount runs out of rotation before
            # a shoulder-mounted rifle. Let the recorded roll carry the arc.
            angle=float(feet.softlimit(angle,-.406,.52,.125))
        R=rz(yaw)@ry(angle)@rx(roll)
        if a.kind=='biped':
            if style=='reload' and g:
                # Turn the rear plate inward over the elbow as the cell
                # clears its socket. Retain the captured pitch and timing.
                theta=[0.,.345,.428,.574,.592][g]
                alpha=[0.,.138,.152,.226,.232][g]
                R=R@rz(theta*pull)@ry(alpha*pull)
            if pose.forward_mount(a):
                # Preserve measured travel, recoil and pitch near a forward
                # mount. A conventional shoulder pocket lies inside the body.
                anchor=pose.case_origin(p,float(aiming))
                if getattr(a,'_stock_repair',(0,0))[1]<0:
                    band=np.array([.018,.026,.036])*a.h
                else:band=np.array([.023,.031,.065])*a.h
                xyz=anchor+band*np.tanh((xyz-anchor)/band)
                human(p,g,xyz,R,scale,reload,aiming,cell=cell)
                continue
            base=p.at('shoulderR')
            limits=np.array([.94,.94,.27])*a.h
            low=base-np.array([.014,.153,.255 if loose else .187])*a.h
            high=base+limits
            high[2]=base[2]+.044*a.h
            # A shoulder-aligned stock rather than one clipping through the jaw.
            if g!=0:
                low[0]=base[0]+[0.,22.,28.5,30.,32.][g]*scale*(.84 if loose else 1.)
                low[1]=max(4.06*scale,.34*base[1])
            band=np.minimum(.36*(high-low),np.array([2.8,2.2,2.9])*scale)
            xyz=feet.softlimit(xyz,low,high,np.maximum(.21,band))
            if g and aiming:xyz=pocket(p,g,xyz,R,scale)
            human(p,g,xyz,R,scale,reload,aiming,cell=cell)
        elif a.kind=='radial':
            anchor=socket(p)
            xyz=anchor+np.tanh((xyz-anchor)/(.121*a.h))*.105*a.h
            p.mount(g,clearance.adjust(p,g,xyz,R,scale),R,scale)
        else:
            off=(xyz-coords[i,4:])/max(a.h,92.)
            if 'sockets' in a.aux.get('claws',{}):
                import pincer
                anchor=pincer.support(p,g)
                # The measured grip and both claws move independently. Keep
                # the oscillation shared with the prop and bound residual
                # drift in the translation of its center swivel.
                relative=xyz-anchor
                origin=anchor+.076*a.h*np.tanh(relative/(.131*a.h))
            else:origin=socket(p)+np.tanh(off/.073)*.041*a.h
            if a.kind=='quadruped':R=rz(-.041)@R
            mounted.append(origin)
            p.mount(g,clearance.adjust(p,g,origin,R,scale),R,scale)
    if a.kind!='ray':polish_mount(clip,style,original)
    if a.kind=='ray':
        # Take off just enough for the *whole* animated prop to clear the
        # floor. Include the magazine, grip, cheek rest and the barrel.
        import arsenal
        surface=arsenal.weapon(g)['v']
        # A long scope rotating towards the belly can reach the end stop
        # of the mount. Keep the recorded motion and extend the gimbal only
        # through the affected part of the performance. Spread the correction
        # over neighbouring frames to avoid a hard cut into or out of contact.
        if style=='reload':
            start=np.stack(mounted)
            residual=np.stack([p.weapon for p in clip.poses])-start
            delta=gaussian(residual,max(1.3,.056*count/clip.duration),clip.loop)
            delta[:,2]=feet.smoother_min(residual[:,2],max(1.3,.057*count/clip.duration),clip.loop)
            for j,p in enumerate(clip.poses):p.weapon=start[j]+delta[j]
        polish_mount(clip,style,original)
        extend=np.zeros(count)
        for j,p in enumerate(clip.poses):
            if clearance.gap(p,g,p.weapon,p.weaponR,p.weaponS)>1.65:continue
            drop=np.array([0.,0.,1.])
            for zap in np.arange(.5,45.,.5):
                if clearance.gap(p,g,p.weapon-zap*drop,p.weaponR,p.weaponS)>2.82:
                    extend[j]=zap
                    break
        if extend.max()>0.:
            extension=-feet.smoother_min(-extend,max(1.7,.095*count/clip.duration),clip.loop)
            for p,d in zip(clip.poses,extension):p.weapon[2]-=d
            clip.meta['gimbal_extension_cm']=round(float(extension.max()),4)
        low=np.array([p.weapon[2]+p.weaponS*(surface@p.weaponR[2]).min() for p in clip.poses])
        lift=-feet.smoother_min(np.minimum(low-4.4,0.),max(1.4,.121*count/clip.duration),clip.loop)
        for p,dz in zip(clip.poses,lift):
            p.p[:,2]+=dz
            p.weapon[2]+=dz
        clip.meta['floor_lift']=round(float(lift.max()),4)
    if a.kind=='biped':
        import stock
        stock.fit(clip,3)
        import bracing
        bracing.fit(clip)
        import cuff
        cuff.fit(clip)
        short_reach.settle(clip)
        if style=='swap' and 'case' in a.aux.get('torso',{}):
            import appliance
            appliance.unwind(clip,lambda c:float(bracing.Frame(c).near()[1]))
    if a.kind not in ('biped','radial'):
        import mount
        mount.clear(clip)
    clip.meta['face_clearance_cm']=round(min(clearance.gap(p,g,p.weapon,p.weaponR,scale) for p in clip.poses),4)
    return clip
