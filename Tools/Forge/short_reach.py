"""Keep short-armed characters on their filmed weapons.

Work in component space. All corrections preserve the two-bone lengths and
world-space palm orientations. The reload keeps the magazine path intact.
"""
import numpy as np
import pose


def wide(a):
    if a.kind!='biped' or not a.aux.get('torso') or pose.forward_mount(a) or 'drape' in a.aux:return False
    width=np.linalg.norm(a.at('shoulderR')-a.at('shoulderL'))
    reach=sum(a.length(name+side) for side in 'RL' for name in ('elbow','wrist'))
    return width>reach>0.


def align(clip,style):
    """Keep measured pitch and head aim on wide bodies with very short arms."""
    if not wide(clip.actor):return
    aiming=style in ('aim','fire') and clip.gun>0
    if not aiming and style not in ('study','ready','reload'):return
    # A profile capture can send the support shoulder behind the shooter.
    # On a very broad torso no translation of the stock will put both hands
    # on the weapon. Distribute just this turn between chest and waist.
    span=np.array([p.at('clavicleR')-p.at('clavicleL') for p in clip.poses])
    yaw=np.arctan2(-span[:,0],span[:,1])
    if aiming:
        # Lead with the support shoulder. Use a constant offset for the
        # entire clip so a shot's filmed recoil curve is unchanged.
        turn=np.clip(.63-np.median(yaw),0.,.50)
        if turn<.01:return
        angle=np.full_like(yaw,turn)
    else:
        if yaw.min()>-.28 and yaw.max()<1.12:return
        band=.245
        angle=band*(np.logaddexp(0.,(-.2-yaw)/band)-np.logaddexp(0.,(yaw-1.04)/band))
    parts={'waist':.36,'chest':1.,'neck':.5}
    for side in 'RL':
        for name in ('clavicle','shoulder','elbow','wrist'):
            parts[name+side]=1.
    for frame,delta in zip(clip.poses,angle):
        for name,weight in parts.items():
            frame.point(name,pose.rz(weight*delta)@frame.rot(name))
        frame.fk()
    clip.meta['reach_yaw_deg']=round(float(np.degrees(np.abs(angle).max())),3)



def _length(x):return np.linalg.norm(x,axis=1,keepdims=True)
def _dot(a,b):return np.sum(a*b,axis=1,keepdims=True)


def _unit(v):
    length=_length(v)
    if length.min()<1.e-5:raise ValueError('Unresolved elbow plane')
    return v/length


def project(cp,sp,ep,wp,change,shift):
    """Closest feasible shoulder, then elbow, for a fixed target wrist."""
    smooth=lambda x:x+change@np.diff(x,axis=0)
    wrist=wp+shift
    arm=wrist-cp
    forward=_unit(arm)
    reach=_length(arm)
    clavicle=_length(sp-cp)
    upper=_length(ep-sp)
    lower=_length(wp-ep)
    if min(clavicle.min(),upper.min(),lower.min())<1.:raise ValueError('Short chain')
    proposed=_unit(smooth(sp)-cp)
    # The intersection of both reach spheres with the clavicle sphere is
    # a cap. Preserve direction along its rim and leave a little arm bend.
    low=(clavicle**2+reach**2-(upper+lower-.52)**2)/(2*clavicle*reach)
    alignment=_dot(forward,proposed)
    along=np.clip(np.maximum(alignment,low),-1.,1.)
    across=_unit(proposed-forward*alignment)
    shoulder=cp+clavicle*(forward*along+across*np.sqrt(1.-along**2))
    shoulder[[0,-1]]=sp[[0,-1]]
    fore=wrist-shoulder
    length=_length(fore)
    direction=_unit(fore)
    height=(length**2+upper**2-lower**2)/(2*length)
    square=upper**2-height**2
    if square.min()<.002:raise ValueError('Unreachable grip')
    pivot=shoulder+direction*height
    pole=smooth(ep)-pivot
    elbow=pivot+_unit(pole-direction*_dot(pole,direction))*np.sqrt(square)
    elbow[[0,-1]]=ep[[0,-1]]
    return shoulder,elbow,wrist


def settle(clip):
    """Bound the sharp reversal when a stock crosses the reach limit."""
    if clip.loop or clip.gun<1 or not clip.name.startswith(('reload','swap')):return
    a=clip.actor
    if not wide(a) or len(clip.poses)<8 or clip.duration<=0:return
    import bracing,fair,clearance
    rows=clip.poses
    n=len(rows)
    hz=(n-1)/clip.duration
    pos,rot=clip.matrices()
    q=np.stack([f.weapon for f in rows])
    cols=np.array([[a.index[name+side] for name in ('clavicle','shoulder','elbow')] for side in 'RL'])
    risk=bracing.arm_risk(clip,cols)
    accel=lambda v:float(_length(np.diff(v,n=2,axis=0)).max())*(hz/60.)**2
    prop=accel(q)
    if risk<=1. and prop<=4.:return
    lock=(True,)+(False,)*(n-2)+(True,)
    _,change=fair.operators(n,False,1.14,lock)
    shift=np.zeros_like(q)
    if clip.name=='swap' and prop>4.:
        _,remap=fair.operators(n,False,1.5,lock)
        shift=remap@np.diff(q,axis=0)
    if _length(shift).max()>.016*a.h:return
    plans=[]
    peak=0.
    for side in 'RL':
        names=[x+side for x in ('clavicle','shoulder','elbow','wrist','palm')]
        cp,sp,ep,wp=[pos[:,a.index[k]] for k in names[:4]]
        try:target=project(cp,sp,ep,wp,change,shift)
        except ValueError:return
        for old,new in zip((sp,ep),target):
            peak=max(peak,float(_length(new-old).max()))
        plans.append((names,(cp,sp,ep,wp),(cp,*target)))
    if peak>.019*a.h:return
    def distance():
        body=bracing.Frame(clip)
        if len(body.ids)<98:return None
        return float(body.near().min())
    before=distance()
    if before is None:return
    def clearance_min():
        return min(clearance.gap(p,clip.gun,p.weapon,p.weaponR,p.weaponS) for p in rows)
    gap=clearance_min()
    for keys,source,target in plans:
        for i in range(1,n-1):
            f=rows[i]
            for j,key in enumerate(keys[:3]):
                old=source[j+1][i]-source[j][i]
                new=target[j+1][i]-target[j][i]
                f.point(key,pose.axis(old,new)@f.rot(key))
            f.pos(keys[3])
            f.pos(keys[4])
    for i,f in enumerate(rows):f.weapon=q[i]+shift[i]
    after=bracing.arm_risk(clip,cols)
    prop_after=accel(q+shift)
    contacts=[a.index[x+s] for x in ('wrist','palm') for s in 'RL']
    delta=np.stack([f.p[contacts] for f in rows])-pos[:,contacts]
    error=np.linalg.norm(delta-shift[:,None],axis=2).max()
    # Never admit an unresolved hand, a new penetration or a new speed
    # warning. A rejected candidate restores the entire original shot.
    if (error<.001 and after<1. and prop_after<4. and max(after,prop_after/4.)<max(risk,prop/4.)
            and clearance_min()>=min(gap,1.5)-.002 and distance()>=min(before,0.)-.002):
        clip.meta['arm_recovery']=dict(risk=[round(risk,4),round(after,4)],
            acceleration=[round(prop,4),round(prop_after,4)],max_cm=round(peak,4))
        return
    for i,f in enumerate(rows):f.p=pos[i];f.r=rot[i];f.weapon=q[i]
