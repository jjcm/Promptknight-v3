"""Fit and move a winged vertebrate. Keep the 26-joint flight interchange.

The motion pass only consumes the actor's recovered camera rotations. The
pose sampler is exclusively for generating its training and reference poses.
"""
import numpy as np
from scipy.ndimage import gaussian_filter1d
from anatomy import SIDES,centre,mix


def ease(x):
    u=np.clip(x,0,1)
    return u*u*(3.-2.*u)


def shorten_tail(rig):
    """Compress an unrequested, rod-shaped continuation behind a bat.

    Identify a thin cylindrical run well aft of both folded feet. Leave
    requested tails, other species, membranes, short tips and swept wings
    alone. Remap the original vertices and keep texture coordinates intact.
    """
    import re
    text=rig.spec.get('original',rig.spec.get('prompt','')).lower()
    if not re.search(r'\b(?:fruit[ -]?)?bat\b',text) or 'tail' in text:return
    span=rig.size[1]
    xyz=rig.v
    x,y,z=xyz.T
    end=x.min()
    if end>-.235*span:return
    # Stop at the first broad cross-section. Use a contiguous sequence
    # of thin central slices to avoid confusing wings with a tail.
    step=.014*span
    edge=end
    for a in np.arange(end,-.081*span,step):
        band=xyz[(x>=a)&(x<a+step)&(np.abs(y)<.1*span)]
        if len(band)<4:break
        centre=np.median(band,axis=0)
        height=np.ptp(band,axis=0)
        if abs(centre[1])>.036*span or max(height[1:])>.043*span:break
        edge=a+step
    if edge-end<.132*span:return
    core=(x<edge)&(np.abs(y)<.1*span)
    bridge=core[rig.surface['f']]
    split=rig.surface['f'][bridge.any(1)&~bridge.all(1)]
    if len(split) and x[split].min()<edge-.034*span:return
    if np.any(core&(np.abs(y)>.048*span)):
        raise ValueError('Unexpected crosspiece behind the bat')
    root=xyz[core & (x>edge-step)]
    centre=np.median(root,axis=0)
    dist=edge-x[core]
    # Derivative one and zero radial displacement where the surface
    # meets the back. Even the very last slice retains positive length.
    short=dist*(.022+.978/(1.+dist/(.020*span)))
    radius=1.-.674*ease(dist/(.147*span))
    xyz[core,0]=edge-short
    xyz[core,1:]=centre[1:]+(xyz[core,1:]-centre[1:])*radius[:,None]
    faces=rig.surface['f']
    a,b,c=xyz[faces].transpose(1,0,2)
    normal=np.cross(b-a,c-a)
    sums=np.zeros_like(xyz)
    for k in range(3):np.add.at(sums,faces[:,k],normal)
    w=np.linalg.norm(sums,axis=1)
    use=core & (w>1.e-10)
    sums[use]*=np.where(np.sum(sums[use]*rig.surface['n'][use],1)<0,-1.,1.)[:,None]
    rig.surface['n'][use]=sums[use]/w[use,None]
    rig.size=np.ptp(xyz,axis=0)
    rig.aux['repair']=dict(mode='bat_tail',before_cm=round(float(edge-end),3),
                           after_cm=round(float(short.max()),3),affected=int(np.count_nonzero(core)))


def install(rig):
    shorten_tail(rig)
    xyz=rig.v
    x,y,z=xyz.T
    span=rig.size[1]
    if not .16*span<rig.size[0]<1.12*span or rig.size[2]>.73*span:
        raise ValueError('Spread both wings horizontally and centre the body')
    # Estimate the side of the breast from where both the chord and
    # the local airfoil thickness abruptly increase near the centre.
    levels=np.arange(.04,.29,.012)
    profile=[]
    for distance in levels:
        band=xyz[np.abs(np.abs(y)-span*distance)<span*.012]
        if len(band)<6:raise ValueError('Disconnected wing')
        spread=np.ptp(np.quantile(band,[.067,.933],axis=0),axis=0)
        profile.append((spread[0]+2.6*spread[2])/span)
    profile=gaussian_filter1d(np.array(profile),.92)
    fall=np.maximum(0.,-np.gradient(profile))
    use=(levels<.183)&(levels>.05)
    q=fall*use
    width=float(np.clip(np.sum(q**2*levels)/max(1.e-9,np.sum(q**2)),.063,.163))
    core=xyz[np.abs(y)<span*width*.84]
    mid=centre(core,.091)
    front=np.quantile(core[:,0],.999)
    rear=np.quantile(core[:,0],.002)
    wing=xyz[(abs(y)>span*(width+.016))&(abs(y)<span*(width+.081))]
    joint=centre(wing,.073)
    root=np.array([np.clip(joint[0],mid[0]-.074*span,mid[0]+.044*span),0.,.7*mid[2]+.3*joint[2]])
    if front-root[0]<span*.061 or root[0]-rear<span*.035:
        raise ValueError('Indistinct flight axis')
    rig.add('pelvis',root)
    # A long beak or horns should turn with the skull, but neither
    # should shift the pivot up to the crown or out to the beak tip.
    face=core[core[:,0]>root[0]+(front-root[0])*.24]
    head=centre(face,.19)
    head[0]=root[0]+np.clip((head[0]-root[0])*.71,.038*span,.123*span)
    head[1]=0.
    pivot=rig.add('head',head,'pelvis')
    beak=centre(core[core[:,0]>=np.quantile(core[:,0],.97)])
    rig.tip('head',beak)
    # Shoulder, humerus, elbow, radius, wrist, hand and two primary
    # feather stations. Each pivot is nearer to the leading edge.
    shoulder=width*.81
    levels=shoulder+(.492-shoulder)*np.array([0,.121,.275,.394,.526,.667,.829,1])
    for side,s in SIDES:
        key='fin'+side
        positions=[]
        for t in levels:
            station=max(width+.014,t)
            band=xyz[abs(s*y-span*station)<.022*span]
            if len(band)<6:raise ValueError('No wingtip at '+side)
            lo,hi=np.quantile(band,[.066,.934],axis=0)
            point=centre(band,.15)
            point[0]=lo[0]*.337+hi[0]*.663
            point[1]=span*t*s
            positions.append(point)
        points=gaussian_filter1d(np.stack(positions),.63,axis=0,mode='nearest')
        for i,pos in enumerate(points):
            pos[1]=levels[i]*s*span
            rig.add(key+str(i),pos,key+str(i-1) if i else 'pelvis',key,'F'+side,i>0)
        rig.tip(key+'7',points[-1]+(points[-1]-points[-2])*.16)
    # A bat has a short uropatagium, while the bird's tail extends
    # beyond its feet. Follow the actual posterior centreline in both.
    length=root[0]-rear
    begin=rear+max(length*.51,length-min(.084*span,length*.366))
    end=rear+.033*length
    tail=[]
    for t in np.linspace(begin,end,8):
        section=core[np.abs(core[:,0]-t)<max(length*.11,.013*span)]
        pos=centre(section,.155) if len(section)>4 else mid.copy()
        pos[:2]=[t,0]
        tail.append(pos)
    tail=gaussian_filter1d(np.stack(tail),.77,axis=0,mode='nearest')
    for i,pos in enumerate(tail):
        rig.add('tail'+str(i),pos,'tail'+str(i-1) if i else 'pelvis','tail','HR',i>0)
    rig.tip('tail7',tail[-1]+(tail[-1]-tail[-2])*.23)
    belly=np.percentile(core[:,2],2.)
    socket=np.array([.042*span,0,belly-root[2]-.115*span])
    rig.aux.update(stature=float(rig.size[2]),span=float(span),shoulderZ=float(joint[2]),
        wing=dict(radius=width*float(span),beak=(beak-pivot).tolist(),
                  tail=float(begin-end),socket=socket.tolist(),thickness=float(root[2]-belly)))


def weights(rig,pos,A,channel,base):
    x,y,z=pos.T
    span=rig.size[1]
    breast=rig.aux['wing']['radius']
    neck=rig.p['head']
    # Blend the face by front position and height. Protect ears and
    # attached goggles above the wing plane from the flight chain.
    height=(z-rig.p['pelvis'][2])/span
    front=(x-neck[0]+.021*span)/(.069*span)+.91*height
    head=ease(front)
    body=np.zeros_like(base)
    body[:,0]=1.-head
    body[:,1]=head
    aft=rig.p['tail0'][0]
    k=max(.028*span,min(.09*span,.49*rig.aux['wing']['tail']))
    tail=ease((aft+k*.34-x)/k)
    rear=channel('tail',-x,[-rig.p['tail'+str(i)][0] for i in range(8)])
    body=mix(body,rear,tail[:,None])
    fins=np.zeros_like(base)
    # Leading and trailing edges share a joint station. Starting the
    # transition inboard of the shoulder keeps the root supple.
    wing=ease((np.abs(y)-breast*.625)/(.058*span+breast*.25))
    near=1.-ease((np.abs(y)-breast*.88)/(.086*span))
    wing*=1.-near*ease((height-.066)/.08)*ease(front+.42)
    for side,s in SIDES:
        key='fin'+side
        knots=[s*rig.p[key+str(i)][1] for i in range(8)]
        fins+=channel(key,y*s,knots)*(s*y>0.)[:,None]
    intent=mix(body,fins,wing[:,None])
    result=intent
    for i in range(9):result=.204*intent+.796*(A@result)
    return result


def socket(p):
    return p.p[0]+p.r[0]@np.asarray(p.a.aux['wing']['socket'])


def calibrate(p,t,idle,speed,crouch,air,direction,g,aim,pitch,kick,reload):
    """Calibration targets for the local landmark reader, never exported as actions."""
    from pose import rx,ry,rz,TAU
    from math import sin,cos
    phase=TAU*t
    a=p.a
    span=a.size[1]
    fast=np.clip(speed,0.,1.4)
    amount=.27+.203*fast
    height=(.303-.094*crouch+.067*air+.024*sin(phase-1.14))*span
    p.root(np.array([0.,.017*span*sin(phase),height]),
           rx(.059*idle-.19*direction)@ry(.046*cos(phase)+.108*fast-.183*air)@rz(.062*sin(phase+.6)))
    p.point('head',rz(.12*idle)@ry(.047*cos(phase-.4)+.37*pitch-.089*kick))
    up=max(0.,cos(phase))
    for side,sgn in SIDES:
        for i in range(8):
            elbow=ease((i-.15)/2.6)
            hand=ease((i-2.3)/3.)
            angle=.097+amount*sin(phase-.042*i-.19*hand)-hand*(.05+.236*up)
            fold=(.14-.31*elbow+.43*hand)*up
            p.point('fin'+side+str(i),p.r[0]@rz(sgn*fold)@rx(sgn*angle)@ry(.057*hand*cos(phase)))
    for i in range(8):
        p.point('tail'+str(i),p.r[0]@ry(.097*sin(phase-i*.069))@rz(.109*sin(phase*.5-i*.041)))
    if g>=0:
        p.mount(g,socket(p)+[-4*kick,0,0],ry(pitch+.145*(1-aim)-.167*kick-.411*reload),span/226.)
    return p

def flight(clip,key):
    """Couple a measured pair of strokes while keeping bank and wrist folds.

    Derive the upstroke from the measured angular velocity of the leading
    edge. Nothing in this filter supplies a cycle or stroke frequency.
    """
    from timing import GAITS,gaussian,polar,matrices,vectors
    from feet import softlimit,smoother_min
    import envelope
    a=clip.actor
    span=a.size[1]
    p,r=clip.matrices()
    n=len(r)
    hz=n/clip.duration
    def smooth(x,dt=.035):
        return gaussian(x,max(.75,hz*dt),clip.loop)
    body=vectors(polar(smooth(r[:,0])))
    body=softlimit(body,-.54,.54,.145)
    root=matrices(body)
    local=r[:,0:1].swapaxes(-1,-2)@r
    shoulder=[]
    for side,sign in SIDES:
        ids=[a.index['fin'+side+str(i)] for i in range(8)]
        q=smooth(vectors(local[:,ids]),.027)*[sign,1,sign]
        shoulder.append(q)
    shoulder=np.stack(shoulder,axis=1)
    centre=shoulder.mean(axis=1)
    # Half of the difference between wings survives as intentional
    # steering. The full recorded body bank is already on the root.
    mean=gaussian_filter1d(centre,.83,axis=1,mode='nearest')
    correction=softlimit(shoulder-centre[:,None],-.48,.48,.12)
    asym=.68 if key in ('turn','left','right','glide') else .48
    drive=np.mean(mean[:,:5,0],axis=1)
    arcs=smooth(drive,.038)
    speed=np.gradient(arcs)*hz
    if clip.loop:
        speed=(np.roll(arcs,-1)-np.roll(arcs,1))*hz*.5
    lift=np.tanh(np.maximum(speed,0.)*.47)
    sweep=np.tanh(np.maximum(-speed,0.)*.53)
    # Couple the segments on either side of the elbow and wrist,
    # preserving any delayed motion actually measured at the tips.
    members=np.arange(8)
    upper=ease((members-3.)/2.6)
    hand=ease((members-2.25)/2.35)
    fold=(.086-.231*ease((members-.19)/2.44)+.293*hand)
    for (side,sign),delta in zip(SIDES,correction.transpose(1,0,2,3)):
        ids=[a.index['fin'+side+str(i)] for i in range(8)]
        v=mean+asym*delta
        q=np.empty_like(v)
        for lo,hi in ((0,2),(2,4),(4,8)):
            section=v[:,lo:hi]
            q[:,lo:hi]=mix(section,section.mean(axis=1,keepdims=True),.53 if lo<4 else .32)
        q[:,:,2]=softlimit(q[:,:,2],-.56,.56,.17)
        q[:,:,1]=softlimit(q[:,:,1],-.36,.36,.104)*.58
        q[:,:,0]=softlimit(q[:,:,0],-1.02,1.35,.219)
        q[:,:,0]-=(.097*lift-.033*sweep)[:,None]*upper
        q[:,:,2]+=lift[:,None]*fold
        q[:,:,1]+=upper*.042*np.tanh(speed*.286)[:,None]
        baseline=np.mean(q[:,:3,0],axis=1)
        residual=softlimit(q[:,:,0]-baseline[:,None],-.86,.94,.22)
        q[:,:,0]=baseline[:,None]+residual
        q=gaussian_filter1d(smooth(q,.016),.53,axis=1,mode='nearest')
        r[:,ids]=root[:,None]@matrices(q*[sign,1,sign])
    tail=[a.index['tail'+str(i)] for i in range(8)]
    v=gaussian_filter1d(smooth(vectors(local[:,tail]),.062),2.82,axis=1,mode='nearest')
    v=softlimit(v,-.367,.367,.138)
    v*=np.array([.25,.71,.76])*np.clip(a.aux['wing']['tail']/(span*.125),.33,1.)
    r[:,tail]=root[:,None]@matrices(v)
    head=a.index['head']
    v=vectors(polar(smooth(r[:,head],.046)))
    r[:,head]=matrices(softlimit(v,-.59,.59,.19))
    r[:,0]=root
    loc=p[:,0].copy()
    loc[:,:2]=a.p[0,:2]+.079*span*np.tanh((loc[:,:2]-np.median(loc[:,:2],axis=0))/(.081*span))
    z=p[:,0,2]-a.p[0,2]
    if key=='down':
        loc[:,2]=a.p[0,2]+softlimit(z,-.057*span,.5*span,.04*span)
    else:
        clearance=.191 if key in ('crouch','crouch_walk') else .318
        limit=.153 if key in ('win','jump','landing') else .082
        loc[:,2]=a.p[0,2]+span*clearance+softlimit(z-np.median(z),-limit*span,limit*span,.041*span)
    loc=smooth(loc)
    for j,row in enumerate(clip.poses):
        row.p[0]=loc[j]
        row.r=r[j]
        row.fk()
    low=envelope.measure(clip)[:,2]
    margin=.32 if key=='down' else .031*span
    correction=-smoother_min(np.minimum(0.,low-margin),max(1.78,hz*.067),clip.loop)
    for row,dz in zip(clip.poses,correction):
        row.p[:,2]+=dz
    clip.meta['flight']=dict(measured_stroke_deg=round(float(np.degrees(np.ptp(drive))),3),
               clearance_cm=round(float(np.min(low+correction)),3),
               floor_adjust_cm=round(float(correction.max()),3))
    if key in GAITS:clip.stride=float(span*dict(walk=1.35,crouch_walk=1.12,run=1.77,sprint=2.05,reverse=1.38,left=1.25,right=1.25)[key])
    return clip
