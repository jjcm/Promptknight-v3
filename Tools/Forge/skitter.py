"""Arthropod recording stage. Joint goals are in performer space in centimetres."""
from math import sin,cos
import numpy as np
from carapace import fan,leg
from pose import rx,ry,rz,TAU,unit,cycle,blendrot,I

def hinge(a,j,s):
    # Retain the measured bend of each leg. A world-up pole alone folds
    # strongly swept forelegs towards the eye when the body dips.
    base,knee,end=leg(j,s)
    axis=unit(a.at(end)-a.at(base))
    d=a.bone(knee)
    normal=d-axis*(d@axis)
    return unit(normal+np.array([0.,0.,.051*(np.linalg.norm(normal)+a.h*.22)]))

def stride(a):
    legs=fan(a.aux['pairs'])
    reach=[a.length(k)+a.length(f) for b,k,f in (leg(j,s) for j,s,_ in legs)]
    return min(float(np.quantile(reach,.35)),1.03*a.h)

def dorsal(p):
    return p.p[0]+p.r[0]@np.array([0.,0.,p.a.aux['dorsal']])

def gimbal(p,g,orient,kick=0.,offset=0.):
    if 'sockets' in p.a.aux.get('claws',{}):
        import pincer
        return pincer.gimbal(p,g,orient,kick,offset)
    from clearance import adjust
    scale=np.clip(p.a.size.max()/211,.75,1.09)
    span=np.array([2.4,0.,10.+float(g!=0)*2.5])
    anchor=dorsal(p)+p.r[0]@(span*scale)+offset
    support=np.array([-4.*kick,0.,0.])
    carrier=anchor+orient@support
    p.mount(g,adjust(p,g,carrier,orient,scale),orient,scale)

def calibration(p,t,idle=0,speed=0,crouch=0.,air=0.,direction=0.,g=-1,aim=1.,pitch=0.,kick=0.,reload=0.,**kw):
    """Optical reader reference poses only. Playable motion is fit from footage."""
    a=p.a
    ph=t*TAU
    walk=np.clip(speed,0,1)
    run=np.clip(speed-1,0,1)
    reach=stride(a)
    bob=(.017*idle+.023*cos(2*ph)*walk+.02*sin(ph)*run-.118*crouch+.139*air)
    p.root(np.array([-.006*idle,.024*sin(ph)*walk,bob-.019])*reach,
           ry(.036*idle+.066*run+.046*cos(2*ph)*walk-.084*air)@rx(.04*sin(ph)*walk)@rz(.059*cos(ph)*walk))
    p.point('chest',ry(.038*walk+.018*idle+.087*crouch)@rz(.027*cos(ph)*walk))
    p.point('abdomen',p.r[0]@ry(.047*sin(2*ph-.9)*walk+.026*idle+.081*air))
    p.point('head',rz(.135*idle-.036*cos(ph)*walk)@ry(.39*pitch-.105*idle-.076*air+.051*sin(2*ph-.42)*walk-.032*kick)@rx(.062*idle))
    rows=a.aux['pairs']
    for j,s,sign in fan(rows):
        # Odd and even tarsi alternate across the midline. Slight rear lead.
        offset=(j+(sign<0))*.5+(j-(rows-1)*.5)*(.062-.043*run)
        dx,lift=cycle(t+offset,.623-.178*run)
        base,knee,pad=leg(j,s)
        target=a.at(pad)+rz(direction)@np.array([
            dx*(.523+.348*run)*walk*(1-air),.044*sign*lift*walk,(.143+.094*run)*lift*walk])*reach
        target+=np.array([.063*(1.-j*2/(rows-1)),-.038*sign,.146])*air*reach
        p.ik(base,knee,pad,target,hinge(a,j,s),p.r[0])
        p.point(pad,blendrot(I,p.rot(knee),.66*lift*walk+.18))
    if 'claws' in a.aux:
        import chela
        chela.reference(p,ph,walk,idle,air,crouch,pitch,kick)
    if g>=0:
        q=rz(-.018*idle)@ry(.132*(1-aim)+pitch-.176*kick-.429*reload)@rx(.31*reload)
        gimbal(p,g,q,kick)
    return p

def carry_limbs(clip,raw,corrections):
    """Keep the recorded pose of the limbs relative to a turning shell."""
    a=clip.actor
    if 'claws' not in a.aux or clip.name not in ('turn','glide'):return
    from timing import gaussian,vectors,matrices,interp
    from pose import ease
    yaw=np.abs(raw[:,2])
    if yaw.max()<.60:return
    ratio=ease((yaw-.18)/.46)
    facing=matrices(raw)
    inv=facing.swapaxes(1,2)
    body=corrections[0]
    # A side-on source can turn through 90 degrees while gameplay
    # reserves most of the turn for the controller. Transfer the same
    # correction to every appendage in component space, exactly once.
    adjust=matrices(vectors(body@inv)*ratio[:,None])
    for i,f in enumerate(clip.poses):
        f.r[4:]=adjust[i]@f.r[4:]
    # In profile one camera can lose the face entirely. Read the head
    # lead in shell space and bridge backwards observations from the
    # neighbouring visible frames instead of letting the eyes flip.
    for label,span in [('chest',.088),('head',.394),('abdomen',.097)]:
        j=a.index[label]
        angles=vectors(inv@np.array([f.r[j]for f in clip.poses]))
        confidence=1.-ease((np.linalg.norm(angles,axis=1)-.63)/.69)
        ix=np.flatnonzero(confidence>.40)
        if len(ix):
            bridge=np.stack([np.interp(np.arange(len(angles)),ix,x[ix]) for x in angles.T],axis=1)
            safe=bridge+(angles-bridge)*confidence[:,None]
        else:safe=np.zeros_like(angles)
        desired=body@matrices(span*np.tanh(gaussian(safe,1.14)/(span+.034)))
        corrections[j]=interp(corrections[j],desired,ratio)


def filtered(clip,animated=False):
    """Remove slow optical drift, keep shell banks and the animal's gaze."""
    from timing import gaussian,polar,matrices,vectors
    a=clip.actor
    frames=clip.poses
    p,r=clip.matrices()
    sigma=np.clip(.016*len(frames)/clip.duration,.72,2.75)
    rot=lambda k:vectors(polar(gaussian(r[:,a.index[k]],sigma,clip.loop)))
    scale=stride(a)
    raw=rot('pelvis')
    limit=np.array([.16,.20,.19])*(1.67 if animated else 1.)
    tor=limit*np.tanh(raw/limit)
    mid=rot('chest')
    head=rot('head')
    body=rot('abdomen')
    angles=[tor,tor+.088*np.tanh((mid-tor)/.129),
            tor+.394*np.tanh((head-tor)/.428),tor+.097*np.tanh((body-tor)/.146)]
    corrections={a.index[k]:matrices(q) for k,q in zip(('pelvis','chest','head','abdomen'),angles)}
    carry_limbs(clip,raw,corrections)
    moving=clip.name in ('walk','run','sprint','left','right','reverse','crouch_walk')
    offset=gaussian(p[:,0]-a.p[0],sigma*1.17,clip.loop)
    if not animated:
        bias=np.median(offset,axis=0)
        bias[2]=0. if clip.name in ('crouch','crouch_walk','landing') else .64*bias[2]
        limit=np.array([.092,.056,.111])*scale
        if not moving:limit[:2]*=.73
        if clip.name in ('crouch','crouch_walk','landing'):limit[2]*=1.47
        offset=limit*np.tanh((offset-bias)/limit)
        offset[:,2]-=.012*scale
    for i,f in enumerate(frames):
        for idx,values in corrections.items():f.r[idx]=values[i]
        f.p[0]=a.p[0]+offset[i]
        f.fk()
    return p

def contact_origin(scores,centers,rows,grid):
    """Refine a support pattern on continuous contact times.

    The candidate neighbourhood is narrower than the gap between the
    alternating tripods. Marginalize over small timing errors in that single
    neighbourhood. No source poses, separate strides or legs are averaged.
    """
    candidates=centers[None]+grid[:,0:1]-grid[:,1:2]*rows
    u=candidates*scores.shape[1]
    i=np.floor(u).astype(int)
    f=u-i
    k=np.arange(len(centers))
    v=scores[k,i%scores.shape[1]]*(1.-f)+scores[k,(i+1)%scores.shape[1]]*f
    # Keep all six legs equally represented in the phase prior. A penalty
    # on the front row alone would pull it ahead of both other rows.
    center_shift=grid[:,0]-grid[:,1]*np.mean(rows)
    loss=v.mean(1)+6.8*center_shift**2+4.7*grid[:,1]**2
    weight=np.exp(-(loss-loss.min())/.036)
    return np.average(candidates,axis=0,weights=weight)

def choose_stride(take,candidates):
    """Compare similarly smooth video edits using alternating support.

    Keep the best seam per actual contact and never synthesize a stride from
    two cycles. Prefer front and rear legs on each side sharing stance with
    the opposite middle leg. One quarter cycle offset is heavily penalized.
    """
    from timing import periodic_delta
    distinct={}
    for loss,mid,size in sorted(candidates):
        distinct.setdefault(mid,(loss,size))
    first=min(candidates)[0]
    # Losing half a support interval takes a leg outside the common
    # touchdown. Penalize this as much as the whole seam tolerance.
    half_duty=.5*(.205 if take.key=='sprint' else .242)
    tolerance=.12
    options=[]
    legs=fan(take.a.aux['pairs'])
    targets=np.array([.5*((row+(sign<0))%2) for row,_,sign in legs])
    if len(distinct)==1:return tuple(min(candidates)[1:])
    for mid,(loss,size) in distinct.items():
        if loss>first+tolerance:break
        trial=take.edit(take.key,mid-.24*size,size,64,size/take.hz,True,.24,.41,.118)
        positions=trial.matrices()[0]
        phase,_=beats(trial,positions,take.axis())
        error=np.mean((periodic_delta(phase-targets)/half_duty)**2)
        options.append((loss+tolerance*error,mid,size))
    return min(options)[1:]

def beats(clip,raw,forward):
    """Rate the center of stance from vertical height & backward velocity.
    Fit a single delay between paired rows. Preserve individual deviations
    from the alternating lattice when a tarsus stays visible throughout.
    """
    from timing import periodic_delta,gaussian
    from scipy.ndimage import gaussian_filter1d
    a=clip.actor
    legs=fan(a.aux['pairs'])
    t=np.arange(len(raw))/len(raw)
    fast=clip.name in ('run','sprint')
    amp=stride(a)
    scores=[];centers=[];speeds=[]
    for j,s,sign in legs:
        pad=leg(j,s)[2]
        p=raw[:,a.index[pad]]
        z=gaussian(p[:,2],1.28,True)
        v=gaussian_filter1d(p@forward,1.46,order=1,mode='wrap')*len(p)
        height=(z-z.min())/max(np.ptp(z),.056*amp)
        velocity=np.clip(v/max(.28*amp,np.max(abs(v))),-1.,1.)
        score=height+.83*velocity
        avg=gaussian(score,2.88 if fast else 3.54,True)
        scores.append(avg)
        speeds.append(v)
        centers.append(.5*((j+(sign<0))%2))
    scores,speeds,centers=map(np.array,(scores,speeds,centers))
    j=np.arange(len(legs))//2
    x=np.stack(np.meshgrid(np.linspace(-.091,.091,13),np.linspace(-.095,.095,17)),axis=-1).reshape(-1,2)
    if fast and len(legs)==6:
        phase=contact_origin(scores,centers,j,x)
    else:
        candidates=centers[None]+x[:,0:1]-x[:,1:2]*j
        sample=np.rint(candidates*len(t)).astype(int)%len(t)
        loss=scores[np.arange(len(legs)),sample].mean(1)+6.8*x[:,0]**2+4.7*x[:,1]**2
        phase=candidates[np.argmin(loss)]
    dt=periodic_delta(t-phase[:,None])
    prob=np.exp(-3.86*scores-(dt/.116)**2)
    phase+=np.clip((prob*dt).sum(1)/prob.sum(1),-.067,.067)
    velocities=-np.nanmedian(np.where(abs(periodic_delta(t-phase[:,None]))<.074,speeds,np.nan),axis=1)
    bounds=np.array(dict(run=(1.28,1.87),sprint=(1.62,2.13),walk=(.55,.89),reverse=(.67,1.15),
                         left=(.51,.915),right=(.51,.915),crouch_walk=(.432,.697))[clip.name])*amp
    span=.68*np.clip(np.median(velocities),*bounds)+.32*np.mean(bounds)
    return phase%1,float(span)

def reachable(hips,center,axis,advance,lock,reach,z,*,reserve=False):
    """Nearest plant center in the intersection of the stance reach discs.
    The whole interval must be possible, including the two end positions."""
    # When the underside needs room, fit a slightly earlier contact
    # and don't spend the same vertical margin twice.
    mask=lock>(.5 if reserve else .87)
    tracks=hips[mask]+advance[mask,None]*axis
    depth=np.maximum(0.,tracks[:,2]-z-reach*(0. if reserve else .038))
    radius=np.sqrt(np.maximum(.05*reach**2,(.966*reach)**2-depth**2))
    goal=center.copy()
    for _ in range(8):
        delta=goal[:2]-tracks[:,:2]
        distance=np.linalg.norm(delta,axis=1)
        i=np.argmax(distance-radius)
        if distance[i]<=radius[i]+.02:break
        goal[:2]=tracks[i,:2]+delta[i]*(radius[i]/distance[i])
    return goal

def contact_sigma(sample_rate):
    # At 130 Hz a fixed 1.87-sample roll-off can drop the whole shell
    # through a narrow dip in one or two display frames. Spread the
    # approach to support over 28 ms, before solving the individual feet.
    return min(4.25,max(1.87,.028*sample_rate))


def constrain(clip,forward,moving):
    import crawler_support
    raw=filtered(clip)
    original=clip.matrices()
    def adjust(reserve):
        solve(clip,forward,moving,raw,guide=crawler_support.guide,reserve=reserve)
    solve(clip,forward,moving,raw)
    crawler_support.refine(clip,original,adjust)
    return clip


def solve(clip,forward,moving,raw,*,guide=None,reserve=False):
    import feet
    from timing import gaussian,periodic_delta
    from pose import mix,ease
    from fair import fair
    a=clip.actor
    legs=fan(a.aux['pairs'])
    frames=clip.poses
    p,_=clip.matrices()
    t=np.arange(len(raw))/len(raw)
    fast=clip.name in ('run','sprint')
    if moving:
        phase,clip.stride=beats(clip,raw,forward)
        dates=dict(duty={},forward=forward.tolist())
    goals=[]
    for k,(j,s,sign) in enumerate(legs):
        chain=leg(j,s)
        base,knee,pad=chain
        length=a.length(knee)+a.length(pad)
        sole=feet.get_sole(a,pad)
        z=sole.height(I)
        hips=p[:,a.index[base]]
        measured=gaussian(raw[:,a.index[pad]],1.39,clip.loop)
        center=a.at(pad).copy()
        center[2]=z
        if moving:
            duty=dict(run=.242,sprint=.205,walk=.512,reverse=.39,left=.379,right=.379,crouch_walk=.586)[clip.name]
            dates[pad]=float(phase[k])
            dates['duty'][pad]=duty
            q=periodic_delta(t-phase[k])
            hard=abs(q)<=duty*.5
            contact=1.-ease((abs(q)-duty*.5)/.088)
            weight=1.-ease((abs(q)-duty*.5)/.172)
            advance=q*clip.stride
        else:
            advance=np.zeros(len(t))
            hard=np.ones(len(t),bool)
            weight=contact=np.ones(len(t))
        center=reachable(hips,center,forward,advance,contact,length,z,reserve=reserve)
        dest=center-advance[:,None]*forward
        if moving:
            measured-=np.median(measured,axis=0)
            arc=np.array([cycle(tau+duty*.5,duty) for tau in q])
            rail=center+arc[:,0:1]*forward*clip.stride
            rail[:,2]+=arc[:,1]*length*(.261 if fast else .165)
            free=center+.327*length*np.tanh(measured/(.33*length))
            free[:,2]=np.maximum(free[:,2],z+arc[:,1]*.109*length)
            free[:,1]=sign*np.maximum(sign*free[:,1],.69*abs(center[1]))
            # The recorded lift, sling and lateral motion remain independent.
            free=mix(free,rail,.562 if abs(forward[0])>.7 else .711)
            dest=mix(free,dest,weight[:,None])
        goals.append(dict(chain=chain,goal=dest,contact=contact,weight=weight,hard=hard,sole=sole,
                          pole=hinge(a,j,s),sign=sign))
    if clip.name=='landing':feet.touch(frames,goals)
    else:
        sigma=contact_sigma(len(frames)/clip.duration) if moving else 1.87
        drop=feet.reach_curve(frames,goals,clip.loop,sigma,centered=moving)
    for g in goals:
        chain=g['chain']
        base,knee,pad=chain
        for i,f in enumerate(frames):
            if guide is None:pole=feet.knee_dir(f,g['sign'],base,knee,pad,g['pole'],.275)
            else:pole=guide(f,base,knee,pad,g['pole'],g['goal'][i])
            feet.two_links(f,base,knee,pad,g['goal'][i],pole,f.r[0],.036-.033*g['contact'][i])
            f.point(pad,blendrot(I,f.rot(knee),.41*(1.-g['weight'][i])))
        if moving:
            ids=np.array([a.index[name] for name in chain])
            rot=fair(np.stack([row.r[ids] for row in frames]),1.9 if fast else 2.5,True,g['hard'])
            for i in np.flatnonzero(~g['hard']):
                f=frames[i]
                f.r[ids]=rot[i]
                f.fk()
                target=f.at(pad).copy()
                floor=g['sole'].height(rot[i,2])
                if target[2]>=floor:continue
                target[2]=floor
                f.ik(*chain,target,f.at(knee)-f.at(base),f.rot(base).copy())
                f.point(pad,rot[i,2])
    if a.aux.get('pairs')==2:
        import chela
        chela.safe_forearms(clip)
    if moving:
        dates['max_drop_cm']=float(-drop.min())
        clip.meta['contact']=dates
    return clip

def gait(clip,forward):
    from feet import align_torso
    align_torso(clip)
    return constrain(clip,forward,True)

def settle(clip,key):
    if key in ('jump','fall','glide','win','down','start','stop','turn'):
        filtered(clip,True)
        if key in ('jump','fall','glide'):
            a=clip.actor
            for p in clip.poses:
                z=p.p[0,2]-a.p[0,2]
                p.p[:,2]+=.086*a.h*np.tanh(z/(.094*a.h))-z
            clip.meta['in_place']=True
        else:
            from cut import pin_surface
            pin_surface(clip,key=='win')
        return clip
    return constrain(clip,np.array([1.,0.,0.]),False)
