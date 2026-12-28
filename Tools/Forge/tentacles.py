"""Flexible multi-contact retargeting for a real eight-chain octopus.

H3 often moves the arms in unison and occasionally makes a tip longer, or
sends it through the floor. Stagger the recovered motion, solve fixed arc
lengths and keep the visible suction surfaces in contact. A grasp replaces
only the two designated curves, leaving the other six alive under the prop.
"""
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.interpolate import CubicSpline
import pose
from timing import periodic_delta,gaussian,polar,matrices,vectors
from feet import softlimit
from pose import mix,ease,axis,unit,ry,rz,rx

def normalize(x):
    return x/np.maximum(1.e-6,np.linalg.norm(x,axis=-1,keepdims=True))

def skirt(a):
    if hasattr(a,'skirts'):return a.skirts
    m=a.surface()
    v=m['v']
    armCount=a.aux['armCount']
    ids=np.array([[a.index[f't{i}_{j}'] for j in range(10)] for i in range(armCount)])
    rest=a.p[ids]
    floor=[]
    for row,angle in zip(ids,a.aux['angles']):
        along=np.array([np.cos(angle),np.sin(angle),0.])
        radius=[]
        for j in row:
            near=v[(m['joints'][:,0]==j)&(abs((v-a.p[j])@along)<a.h*.041)]
            radius.append(np.percentile(a.p[j,2]-near[:,2],97.5) if len(near)>=5 else 0.)
        floor.append(radius)
    # Estimate cross sections robustly over sibling arms to exclude mantle overlap.
    profile=np.quantile(floor,.6,axis=0)
    bounds=np.array([.134,.11,.08,.061,.042,.034,.032,.027,.022,.018])*a.h
    profile=np.clip(profile,bounds*.8,bounds*1.27)
    profile[:2]*=.95
    profile[-3:-1]=np.maximum(bounds[-3:-1],profile[-3:-1])
    profile[-1]=min(.032*a.h,profile[-1])
    a.skirts=ids,rest,profile
    return a.skirts

def curves(a,start,goal,floor,passes=48):
    """Vectorized alternate projection of bending, length and unilateral floor constraints."""
    ids,rest,hull=skirt(a)
    length=np.linalg.norm(np.diff(rest,axis=1),axis=-1)[None,:,:,None]
    x=goal.copy()
    x[:,:,0]=start
    floor=np.broadcast_to(floor,goal.shape[:-1])
    # First smooth over the repeated samples. Preserve the last curled knuckle.
    x[:,:,1:8]=mix(x[:,:,1:8],.5*(x[:,:,:7]+x[:,:,2:9]),.26)
    for it in range(passes):
        if it<passes//2:
            x=mix(x,goal,.088*(1.-2.*it/passes))
        for step in [0,1]:
            left=x[:,:,step:-1:2]
            right=x[:,:,1+step::2]
            d=right-left
            shift=(d-normalize(d)*length[:,:,step::2])*.5
            left+=shift
            right-=shift
            if step==0:
                x[:,:,1]-=shift[:,:,0]
                x[:,:,0]=start
            x[:,:,1:,2]=np.maximum(x[:,:,1:,2],floor[:,:,1:])
    # A final FK pass eliminates even submillimetre length error.
    d=normalize(np.diff(x,axis=2))*length
    x[:,:,1:]=start[:,:,None,:]+np.cumsum(d,axis=2)
    return x

def slide_wrap(a,poses,clip,action,forward,held):
    ids,rest,thickness=skirt(a)
    h=a.h
    n=len(poses)
    F=len(ids)
    T=np.arange(n)/n
    moving=action in ['walk','run','sprint','left','right','reverse','crouch_walk']
    jumping=action in ['jump','landing','win','fall']
    allpts=np.stack([p.p[ids] for p in poses])
    center=np.stack([p.p[0] for p in poses])
    roots=center-a.p[0]
    angles=np.asarray(a.aux['angles'])
    along=np.stack((np.cos(angles),np.sin(angles),np.zeros(F)),axis=1)
    across=np.stack((-np.sin(angles),np.cos(angles),np.zeros(F)),axis=1)
    reach=along@forward
    amount=0 if not moving else (.87 if action in ['run','sprint'] else .63)
    if moving:
        period=np.arange(n+1)/n
        # Each arm changes phase in mantle space. Offsetting its world-space
        # location as well sends the arm behind the shoulder on a long strafe.
        local=allpts-roots[:,None,None,:]
        wrap=CubicSpline(period,np.concatenate([local,local[:1]]),axis=0,bc_type='periodic')
        phase=.128*reach+.066*(across@forward)+.062*np.cos(3.*angles+.5)
        for j,t in enumerate(phase):
            allpts[:,j]=wrap((T+t)%1.)[:,j]
        # The generated performer sometimes hops on all arms together.
        # Keep its impulse low enough that the six-arm stance can support it.
        roots[:,2]=.035*h+.052*h*np.tanh((roots[:,2]-.022*h)/(.13*h))
        drift=roots[:,:2]-np.mean(roots[:,:2],0)
        roots[:,:2]=gaussian(.055*h*np.tanh(drift/(.106*h)),1.85,True)
        allpts+=roots[:,None,None,:]
    if not jumping:
        roots[:,2]=softlimit(roots[:,2],-.009*h,.223*h,.031*h)
    for i,p in enumerate(poses):
        p.p[0]=a.p[0]+roots[i]
        p.r[0]=matrices(softlimit(vectors(p.r[0])*.62,-.2,.2,.079))
        if moving:
            k=a.index['head']
            p.r[k]=ry(amount*.072)@matrices(softlimit(vectors(p.r[k])*.79,-.331,.369,.15))
        # A soft mantle doesn't hinge back on itself. Use the observed
        # intermediate bend where it agrees with the longer head baseline.
        mid=pose.blendrot(p.r[0],p.rot('head'),.54)
        p.r[a.index['waist']]=pose.blendrot(mid,p.rot('waist'),.226)
        p.fk()
    u=np.linspace(0.,1.,10)[None,None,:,None]
    start=np.stack([p.p[ids[:,0]] for p in poses])
    # Preserve long-wavelength motion and the filmed wave moving down each arm.
    bias=(.19+.072*u) if moving else (.11+.19*u)
    base=rest[None]+roots[:,None,None,:]*(1-u)**1.21
    # Bias across chains increases for uncertain rear tips in either view.
    goal=mix(allpts,base,bias)
    goal=gaussian(goal,max(.5,n*.011),clip.loop)
    if moving:
        # The rolling contact fraction follows the recorded body pulse.
        # Advance and pull a little earlier at the front of the skirt.
        lag=.077*(across@forward)+.126*reach
        x=T[:,None,None,None]+lag[None,:,None,None]-.128*u
        pull=-np.sin(2.*np.pi*(x-.01))
        goal+=forward[None,None,None,:]*pull*amount*h*.156*ease(u*1.56)
        goal[:,:,:,2]+=amount*.038*h*np.maximum(0,np.sin(2*np.pi*x[:,:,:,0]))**2*u[0,:,:,0]
    if not jumping:
        # A weighted ring of staggered supports. The filmed arms supply all shape
        # changes; bias toward the floor only in the current region of contact.
        if moving:
            contact=ease((np.cos(2*np.pi*(T[:,None]+angles[None,:]/np.pi-.18))+.51)/1.02)
        else:contact=np.zeros((n,F))+.34
        if moving:
            contact=.235+.765*contact
            # Limit the common lift of the skirt but allow the recovered
            # individual tip curls to continue above the planted arm.
            ext=goal[:,:,:,2]-thickness[None,None,:]
            cap=(.092+.135*ease((u[0,0,:,0]-.53)*2.4))*h
            goal[:,:,:,2]=thickness[None,None,:]+np.tanh(ext/cap)*cap
        k=np.array([0.,0.,.092,.41,.82,.979,.925,.47,.16,0.])
        w=k[None,None,:]*contact[:,:,None]
        goal[:,:,:,2]=mix(goal[:,:,:,2],thickness[None,None,:],w)
    # Keep the free arms in separate sectors. Use the measured side excursion
    # inside each sector, including sign, to avoid crossing through a neighbour.
    relative=goal-roots[:,None,None,:]
    out=np.einsum('tfbk,fk->tfb',relative,along)
    lateral=np.einsum('tfbk,fk->tfb',relative,across)
    radius=softlimit(out,np.linalg.norm(rest[:,:,:2],axis=2)[None]*.335,
                     a.aux['reach']*1.10,.061*h)
    side=np.tanh(lateral/(np.maximum(radius,1.)*.327))*.34*radius
    goal+=along[None,:,None,:]*(radius-out)[...,None]+across[None,:,None,:]*(side-lateral)[...,None]
    # The proximal ring is embedded in a shared web. Let the camera
    # drive it, retaining an outward tangent at the first two links.
    anchor=start[:,:,None,:]+rest[None]-rest[None,:,:1]
    support=np.array([1.,.74,.52,.29,.115,.025,0.,0.,0.,0.])
    goal=mix(goal,anchor,support[None,None,:,None])
    goal[:,:,0]=start
    # Leave the two far curled digits free in air. Prevent unphysical inversions.
    bend=np.diff(rest[:,7:],axis=1)
    for j in (8,9):
        v=goal[:,:,j]-goal[:,:,j-1]
        restv=bend[None,:,j-8]
        keep=ease((np.sum(normalize(v)*normalize(restv),axis=-1)+.69)/1.08)[...,None]
        goal[:,:,j]=goal[:,:,j-1]+mix(restv,v,.27+.49*keep)
    solved=curves(a,start,goal,thickness)
    for i,p in enumerate(poses):
        for j,row in enumerate(ids):
            if held and j in a.aux['gripArms']:continue
            keys=[a.names[z] for z in row]
            p.chain(keys,solved[i,j])
    # A common ambiguity in a single silhouette is the sign of the shallow
    # bend of a straightened arm. Smooth in orientation space after projection,
    # so solving length constraints cannot re-introduce a one-frame flip.
    R=np.stack([p.r[ids] for p in poses])
    # Remove an entire turn around an occluded digit, where unobservable
    # axial twist would otherwise unwind down the chain in only a few frames.
    rv=vectors(R)
    angle=np.linalg.norm(rv,axis=-1,keepdims=True)
    cap=np.array([.73,.84,1.075,1.245,1.37,1.45,1.53,1.71,1.81,1.81])[None,None,:,None]
    rv=normalize(rv)*softlimit(angle,-.5,cap,.22)
    weight=ease((np.pi-angle)/.65)
    rv=rv*weight
    # Smooth the limited rotations in one chart first. Projecting an
    # averaged matrix directly can prefer a full turn across a loop seam.
    width=min(3.2,max(1.,n/max(.5,clip.duration)*.031))
    R=matrices(gaussian(rv,width,clip.loop))
    from fair import fair
    R=fair(R,min(5.1,max(2.4,n/max(.6,clip.duration)*.094)),clip.loop,steps=4)
    if moving:
        delta=vectors(R@np.roll(R,1,axis=0).swapaxes(-1,-2))
        worst=np.linalg.norm(delta,axis=-1).max(0)
        # A short stride is played faster in the game than in the take.
        # Filter only the digit where the recovered turn would be too quick.
        for j,k in zip(*np.where(worst>.185)):
            sigma=np.clip(1.6+6.*(worst[j,k]-.185),1.6,4.4)
            R[:,j,k]=matrices(gaussian(vectors(R[:,j,k]),sigma,True))
    # Dampen high-curvature base joints. Keep the distal coils free.
    X=polar(gaussian_filter1d(R,.86,axis=2,mode='nearest'))
    R=polar(mix(R,X,np.array([.28,.51,.46,.39,.34,.27,.23,.21,.12,.1])[None,None,:,None,None]))
    for i,p in enumerate(poses):
        for j,row in enumerate(ids):
            if held and j in a.aux['gripArms']:continue
            p.r[row]=R[i,j]
        p.fk()
    if moving:
        clip.stride=float(h*dict(walk=.89,run=1.86,sprint=2.23,reverse=.91,left=.84,right=.84,crouch_walk=.73)[action])
        clip.meta['contact']=dict(forward=forward.tolist(),support='distributed')
    return clip

def envelope(a,poses,include_grip=True):
    """Actual skin height including webbing, suction cups and curled tips."""
    m=a.surface()
    limbs,_,_=skirt(a)
    involved=limbs.ravel() if include_grip else np.delete(limbs,a.aux['gripArms'],axis=0).ravel()
    indices=np.flatnonzero((np.isin(m['joints'][:,0],list(involved)+[0,1]))&(m['v'][:,2]<.4*a.h))
    p=np.stack([x.p for x in poses])
    r=np.stack([x.r for x in poses])
    low=[]
    for t in range(0,len(p),24):
        z=r[t:t+24,:,2,:].astype('f')
        offset=(p[t:t+24,:,2]-np.einsum('tjk,jk->tj',z,a.p)).astype('f')
        v=m['v'][indices]
        y=np.zeros((len(z),len(v)),dtype='f')
        for i in range(4):
            j=m['joints'][indices,i]
            y+=(np.einsum('tvj,vj->tv',z[:,j],v)+offset[:,j])*m['weights'][indices,i]
        low.extend(y.min(axis=1))
    return np.array(low)

def ground(clip,allow_jump=False):
    """Track the support envelope. Airborne takes keep the vertical displacement."""
    rows=clip.poses
    low=envelope(clip.actor,rows)
    if allow_jump:low=np.minimum(0.,low)
    from feet import smoother_min
    shift=smoother_min(low,1.47 if clip.loop else 2.3,clip.loop)
    for i,p in enumerate(rows):
        p.p[:,2]-=shift[i]
        if p.weapon is not None:p.weapon[2]-=shift[i]
    clip.meta['skin_contact']=dict(minimum_cm=float((low-shift).min()),maximum_cm=float((low-shift).max()),
                                   correction_cm=np.round([shift.min(),shift.max()],3).tolist())
    return clip
