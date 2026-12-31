"""Refit filmed biped strikes against the final skin on Sabin.

Use the finished finger and wrist poses, after sleeve rolls and glove weighting.
Only adjust the chain from shoulder to fingertips. Timing, camera observations,
the chest performance and the moving lower body are unaffected.
"""
import hashlib
import io
import struct

import numpy as np
from scipy.spatial.transform import Rotation


class ClearanceError(ValueError):
    """A geometric fault that another measured grip may be able to resolve."""
    def __init__(self,check,message):
        super().__init__(message)
        self.check=check


def unit(x):
    return x/np.maximum(np.linalg.norm(x,axis=-1,keepdims=True),1.e-10)


def act(r,v):
    return np.einsum('...ij,...j->...i',r,v)


def inv(r):
    return np.swapaxes(r,-1,-2)


def turn(q):
    return Rotation.from_quat(np.asarray(q).reshape(-1,4)).as_matrix().reshape(q.shape[:-1]+(3,3))


def pack(q):
    if not np.isfinite(q).all():raise ValueError('Invalid hand transform')
    x=Rotation.from_matrix(q.reshape(-1,3,3)).as_quat()
    return np.rint(x*32767.).astype('<i2').reshape(q.shape[:-2]+(4,))


def twist(x):
    return Rotation.from_rotvec(x.reshape(-1,3)).as_matrix().reshape(x.shape[:-1]+(3,3))


def between(fr,to):
    a,b=unit(fr),unit(to)
    axis=np.cross(a,b)
    d=np.arctan2(np.linalg.norm(axis,axis=-1),np.sum(a*b,axis=-1))
    return twist(unit(axis)*d[...,None])


class Surface:
    def __init__(self,names,parents,rest,v,joints,weights):
        self.names=list(names)
        self.parent=np.asarray(parents,dtype=int)
        self.rest=np.asarray(rest,dtype=float)
        self.offset=self.rest-self.rest[self.parent]
        self.offset[0]=0.
        self.pos=np.asarray(v,dtype=float)
        self.i={n:k for k,n in enumerate(names)}
        self.bones=joints
        self.weights=weights

    def pose(self,local):
        p=np.zeros(local.shape[:2]+(3,))
        r=np.empty_like(local)
        r[:,0]=local[:,0]
        for j,t in enumerate(self.parent[1:],1):
            p[:,j]=p[:,t]+act(r[:,t],self.offset[j])
            r[:,j]=r[:,t]@local[:,j]
        return p,r

    def subset(self,ids):
        q=self.pos[ids]
        joints=self.bones[ids]
        w=self.weights[ids]
        # Weighted offsets remain fixed for the entire film.
        offsets=(q[:,None]-self.rest[joints])*w[...,None]
        def skin(p,r):
            return (act(r[:,joints],offsets)+p[:,joints]*w[...,None]).sum(2)
        return skin


class Motion:
    def __init__(self,a,packet):
        self.a=a
        f=io.BytesIO(packet)
        def name():return f.read(struct.unpack('<I',f.read(4))[0]).decode()
        tag,bodies,self.reps,self.length,self.scale=struct.unpack('<4sIIIf',f.read(20))
        if tag!=b'MAL2' or self.reps not in (1,2) or self.length!=61 or not .28<=self.scale<=2.75:
            raise ValueError('Unsupported motion packet')
        self.anchor=a.i[name()]
        self.mask={}
        for _ in range(bodies):
            bone=a.i[name()]
            self.mask[bone]=struct.unpack('<ff',f.read(8))
        self.frames=self.reps*self.length
        fields=[('transfer','<f4',3),('center','<f4',3),('pose','<i2',(1+bodies,4))]
        shots=np.frombuffer(f.read(),dtype=fields)
        assert len(shots)==self.frames and len(self.mask)==bodies
        self.move=shots['transfer']
        self.center=shots['center'].astype(float)
        arc=turn(shots['pose'])
        self.turn=arc[:,0]
        self.local=np.broadcast_to(np.eye(3),(self.frames,len(a.names),3,3)).copy()
        self.local[:,list(self.mask)]=arc[:,1:]

    def pose(self):
        p,r=self.a.pose(self.local)
        return p,r,p[:,self.anchor]+act(r[:,self.anchor],self.center),r[:,self.anchor]@self.turn

    def write(self):
        f=io.BytesIO()
        def put(s):
            t=s.encode()
            f.write(struct.pack('<I',len(t))+t)
        f.write(struct.pack('<4sIIIf',b'MAL2',len(self.mask),self.reps,self.length,self.scale))
        put(self.a.names[self.anchor])
        for j,v in self.mask.items():
            put(self.a.names[j])
            f.write(struct.pack('<ff',*v))
        turns=pack(np.concatenate([self.turn[:,None],self.local[:,list(self.mask)]],axis=1))
        for j in range(self.frames):
            f.write(self.move[j].astype('<f4').tobytes())
            f.write(self.center[j].astype('<f4').tobytes())
            f.write(turns[j].tobytes())
        return f.getvalue()


class Palm:
    def __init__(self,a,side):
        self.side=side
        self.sign=1 if side=='R' else -1
        self.a=a
        self.sh,self.el,self.wr,self.pa=[a.i[n+side] for n in ('shoulder','elbow','wrist','palm')]
        self.upper=np.linalg.norm(a.offset[self.el])
        self.lower=np.linalg.norm(a.offset[self.wr])
        self.digits=[i for i,n in enumerate(a.names) if n.startswith(('finger'+side,'digit'+side))]
        self.set=[self.wr,self.pa]+self.digits
        score=(np.isin(a.bones,self.set)*a.weights).sum(1)
        ids=np.flatnonzero(score>.55)
        self.ids=ids
        self.skin=a.subset(ids)

    def measure(self,m):
        p,r,c,g=m.pose()
        pts=np.concatenate([
            np.einsum('tvi,tij->tvj',self.skin(p[start:start+10],r[start:start+10])-c[start:start+10,None],
                      g[start:start+10])/m.scale for start in range(0,len(p),10)])
        z=pts[...,2]
        rho=np.linalg.norm(pts[...,:2],axis=2)
        gap=np.hypot(rho,np.maximum(0.,abs(z-6.)-18.))-2.55
        inner=gap.min(1)
        # Count directions around the shaft occupied by a fingertip, palm or mitt.
        bins=np.floor(np.arctan2(pts[...,1],pts[...,0])*6/np.pi).astype(int)%12
        wraps=np.array([np.any((bins==i)&(gap<1.8),axis=1) for i in range(12)]).sum(0)
        return dict(minimum_cm=float(inner.min()*m.scale),worst_cm=float(inner.max()*m.scale),
                    empty=int(np.sum(inner*m.scale>.48)),contact=int(np.sum(inner*m.scale<=.48)),
                    sectors=int(wraps.min()),mean_sectors=float(wraps.mean()),vertices=len(self.ids),
                    peak_overlap_fraction=float((gap<-.95).mean(1).max()))


def clamp_cylinder(points,side):
    """Locate an inscribed grip, keeping the thick cuff away from the shaft."""
    from scipy.optimize import minimize
    if len(points)<15:raise ValueError('No surface on hand')
    median=np.median(points,0)
    size=np.ptp(np.percentile(points,[4,96],0),axis=0)
    width=np.clip(np.mean(size[:2])*.52,3.,12.)
    center=median.copy()
    center[:2]+=[.08*width,-side*.32*width]
    center[2]=np.median(points[:,2])
    # One contribution per voxel. A decorative patch on the back of the
    # hand can have more triangles than the entire palm.
    chosen=np.unique(np.rint(points/(width*.078)).astype('i'),axis=0,return_index=True)[1]
    q=points[chosen]-center
    limit=max(2.7,.62*width)
    def unpack(x):
        v=np.array([x[2],x[3],0.])
        return np.r_[x[:2],0.],twist(v)
    def loss(x):
        xy,r=unpack(x)
        t=(q-xy)@r.T
        u=t[:,:2]
        d=np.sqrt((u*u).sum(1)+.001)
        near=np.exp(-.5*((d-2.65)/1.23)**2)*np.exp(-.5*(t[:,2]/5.5)**2)
        contact=near.sum()
        bias=np.linalg.norm((u*(near/d)[:,None]).sum(0))/(contact+.1)
        clip=np.minimum(0.,d-2.04)
        score=(contact-.79*(clip@clip)-.39*contact*bias)/len(u)
        return -score+.004*np.sum((x[:2]/limit)**2)+.048*np.sum(x[2:]**2)
    grid=np.linspace(-limit*.94,limit*.94,7)
    x=min((np.array([i,j,0.,0.]) for i in grid for j in grid),key=loss)
    extent=[limit,limit,.48,.44]
    best=minimize(loss,x,bounds=[(-v,v) for v in extent],method='L-BFGS-B',options={'maxiter':22,'ftol':1e-7})
    v,r=unpack(best.x)
    return center+v,r


def slide(hand,m,p,c,g,grips):
    a=hand.a
    q,at,gun,scale=grips['aim_pistol']
    pos,world=a.pose(q[None])
    points=(hand.skin(pos,world)[0]-at)@gun/m.scale
    pivot,bend=clamp_cylinder(points,hand.sign)
    relative=bend@gun.T
    wrist=relative@(pos[0,hand.wr]-at)-m.scale*pivot@bend.T
    target=relative@world[0,hand.wr]
    import hammer_grasp
    fingers=hammer_grasp.grip(hand,m.scale)
    if fingers is not None:
        target,wrist,local=fingers
        q=np.broadcast_to(np.eye(3),q.shape).copy()
        for j,d in zip(hand.digits,local):
            q[j]=d
            m.local[:,j]=d
            m.mask[j]=(1.,1.)
        pos,world=a.pose(q[None])
        points=((hand.skin(pos,world)[0]-pos[0,hand.wr])@target.T+wrist)/m.scale
        pivot=np.zeros(3)
        bend=np.eye(3)
    # Both cuffs can roll about the shaft, without changing their grip.
    # Preserve left and right ordering as the recorded arc passes overhead.
    from_shoulder=act(inv(g),c-p[:,hand.sh])
    ray=unit(from_shoulder[:,:2])
    direction=unit(-wrist[:2])
    sine=ray[:,1]*direction[0]-ray[:,0]*direction[1]
    yaw=.94*np.tanh(sine*.96)
    spin=twist(yaw[:,None]*np.array([0.,0.,1.]))
    along=((points-pivot)@bend.T)[:,2]
    lo,hi=np.percentile(along,[5,95])
    return dict(hand=hand,wrist=act(spin,wrist),world=g@spin@target,palm=q[hand.pa],lo=lo,hi=hi)



def solve_arm(arm,p,wrist):
    sh,el,wr=arm.sh,arm.el,arm.wr
    v=wrist-p[:,sh]
    d=np.linalg.norm(v,axis=1)
    j=unit(v)
    before=p[:,el]-p[:,sh]
    # Parallel-transport the recorded bend from the original reach to
    # the new wrist. A direct projection can flip on straight frames.
    pre=act(between(p[:,wr]-p[:,sh],v),before)
    pole=unit(pre-j*np.sum(pre*j,1,keepdims=True))
    reach=np.clip(d,abs(arm.upper-arm.lower)+.02,.997*(arm.upper+arm.lower))
    advance=(arm.upper**2-arm.lower**2+reach**2)/(2.*reach)
    high=np.sqrt(np.maximum(0.,arm.upper**2-advance**2))
    up=j*advance[:,None]+pole*high[:,None]
    return up,j*reach[:,None]-up,d,reach



def handle(links,p,c,g,m):
    """Solve for the handle's translation, both axial rolls, the two elbow
    planes and a small allowance for compression of the leather. Minimise
    wrist deviation while preserving the filmed shoulder and tool paths."""
    from scipy.ndimage import gaussian_filter1d
    refs=[]
    for link in links:
        arm=link['hand']
        palm=unit(act(inv(g)@link['world'],arm.a.offset[arm.pa]))
        neutral=unit(act(inv(g)@link['world'],arm.a.offset[arm.wr]))
        direction=unit(.25*palm-.53*unit(link['wrist'])+.22*neutral)
        refs.append((link,link['z']*m.scale,inv(g)@link['world'],direction))
    def pose(x,save=False):
        handle=c+m.scale*x[:,:3]
        penalties=[x[:,:3]*.061]
        for i,(link,z,roll,axis) in enumerate(refs):
            arm=link['hand']
            v=x[:,3+i*4:7+i*4]
            tilt=twist(v[:,:3]*[1.,1.,0.])
            spin=twist(v[:,:3]*[0.,0.,1.])
            bend=g@spin@tilt
            ofs=g[:,:,2]*z+act(bend,link['wrist'])
            position=handle+ofs
            up,down,d,reach=solve_arm(arm,p,position)
            plane=twist(v[:,3:]*unit(position-p[:,arm.sh]))
            fwd=unit(act(plane,down))
            error=act(bend,axis)-fwd
            stretch=np.clip(d/(arm.upper+arm.lower)-.948,0.,None)
            tilt_weight=4.44 if len(arm.digits)>=12 else 1.61
            penalties.extend([error*1.38,stretch[:,None]*9.,v*[tilt_weight,tilt_weight,.18,.31]])
            if save:
                link['offset']=ofs
                link['world']=bend@roll
                link['pole']=v[:,3:].copy()
        if save:return handle
        return np.column_stack(penalties)
    count=3+4*len(links)
    x=np.zeros((len(c),count))
    eps=np.array([.035]*3+[.003]*8)
    damping=np.array([.008]*3+[.19,.19,.12,.17]*2)
    for iteration in range(9):
        val=pose(x)
        jac=np.stack([(pose(x+step)-val)/h for step,h in zip(np.diag(eps),eps)],axis=-1)
        h=inv(jac)@jac+np.diag(damping)
        step=np.linalg.solve(h,(inv(jac)@val[...,None]))[...,0]
        limit=np.array([1.7]*3+[.1,.1,.54,.35]*2)
        y=x-.83*np.clip(step,-limit,limit)
        fresh=gaussian_filter1d(y.reshape(m.reps,m.length,count),1.6,axis=1,mode='nearest')
        fresh[:,0]=fresh[:,-1]=np.mean(fresh[:,[0,-1]],axis=(0,1))
        x=fresh.reshape(-1,count)
        for i,(link,*_) in enumerate(refs):
            v=x[:,3+i*4:7+i*4]
            tilt=.072 if len(link['hand'].digits)>=12 else .305
            v[:,:2]/=np.maximum(1.,np.linalg.norm(v[:,:2],axis=1,keepdims=True)/tilt)
            v[:,2]=np.clip(v[:,2],-1.61,1.61)
            v[:,3]=np.clip(v[:,3],-.78,.78)
    return pose(x,True)


def forearm(m,axis,lower,destination):
    """Distribute pronation along the forearm. Avoid winding through a
    full turn if a fitted rotation goes past the quaternion hemisphere."""
    from scipy.ndimage import gaussian_filter1d
    q=Rotation.from_matrix(inv(lower)@destination).as_quat()
    t=2.*np.arctan2(q[:,:3]@axis,q[:,3])
    t=np.unwrap(t.reshape(m.reps,m.length),axis=1)
    t-=2*np.pi*np.rint(t[:,:1]/(2*np.pi))
    if np.ptp(t[:,0])>np.pi:
        t[1]-=np.sign(t[1,0]-t[0,0])*2*np.pi
    t=gaussian_filter1d(t,1.37,axis=1,mode='nearest')
    t=t-np.round(t.mean()/(2*np.pi))*2*np.pi
    a=np.clip(.76*t,-1.42,1.42)
    a[:,0]=a[:,-1]=np.mean(a[:,[0,-1]])
    return lower@twist(a.ravel()[:,None]*axis)


def remodel(m,grips):
    a=m.a
    p,r,c,g=m.pose()
    links=[slide(Palm(a,s),m,p,c,g,grips) for s in 'RL']
    first,second=links
    first['z']=np.clip(-10.7-first['lo'],-6.2,1.5)
    second['z']=np.clip(first['z']+first['hi']-second['lo']+2.,9.4,23.-.24*second['hi'])
    at=handle(links,p,c,g,m)
    for k in range(11):
        for link in links:
            arm=link['hand']
            v=at+link['offset']-p[:,arm.sh]
            exceed=np.linalg.norm(v,axis=1)-.985*(arm.upper+arm.lower)
            at-=unit(v)*np.maximum(0.,exceed)[:,None]
    m.center=act(inv(r[:,m.anchor]),at-p[:,m.anchor])
    report=dict(center_cm=float(np.max(np.linalg.norm(at-c,axis=1))))
    for link in links:
        arm=link['hand']
        sh,el,wr,pa=arm.sh,arm.el,arm.wr,arm.pa
        before=p[:,el]-p[:,sh]
        up,down,d,reach=solve_arm(arm,p,at+link['offset'])
        plane=twist(link['pole']*unit(up+down))
        up,down=act(plane,up),act(plane,down)
        upper=between(before,up)@r[:,sh]
        lower=between(p[:,wr]-p[:,el],down)@r[:,el]
        lower=forearm(m,unit(a.offset[wr]),lower,link['world'])
        m.local[:,sh]=inv(r[:,a.parent[sh]])@upper
        m.local[:,el]=inv(upper)@lower
        m.local[:,wr]=inv(lower)@link['world']
        m.local[:,pa]=link['palm']
        report[arm.side]=dict(ring=float(link['z']),limit_cm=float(np.max(np.abs(d-reach))))
    return report


def fit(a,packet,grips):
    m=Motion(a,packet)
    report=remodel(m,grips)
    return m.write(),report


def compact_clearance(m,*,solo=False,imperfect=False):
    """Check the recorded narrow hold on the actual exported skin.

    The barrel may never touch a hand. The palms may only wrap the shaft.
    Also check the two sleeve links the game can turn during a strike.
    """
    import sleeve_roll
    a=m.a
    part=a.bones[np.arange(len(a.pos)),a.weights.argmax(1)]
    allowed=('palmR','wristR','digitR','fingerR') if solo else ('palm','wrist','digit','finger')
    hand=np.array([k.startswith(allowed) for k in a.names])[part]
    def distances(ids):
        p,r,c,g=m.pose()
        skin=a.subset(ids)
        shaft=bell=np.inf
        for j in range(0,m.frames,5):
            sl=slice(j,j+5)
            v=np.einsum('tvi,tij->tvj',skin(p[sl],r[sl])-c[sl,None],g[sl])/m.scale
            radial=np.hypot(v[...,1],v[...,2]-65.)
            cap=np.maximum(np.abs(v[...,0])-21.,radial-12.4)
            pole=np.maximum(np.hypot(v[...,0],v[...,1])-2.62,np.maximum(-13.-v[...,2],v[...,2]-55.))
            shaft=min(shaft,float(pole[:,~hand[ids]].min()*m.scale))
            bell=min(bell,float(cap.min()*m.scale))
            if not np.isfinite(v).all():raise ValueError('Invalid compact sleeve pose')
        return shaft,bell
    shaft,bell=distances(np.arange(len(part)))
    touched=np.zeros(len(part),bool)
    for side in 'RL':
        links=[a.i.get('roll'+side+str(i)) for i in range(2)]
        if None in links:continue
        wrist=a.i['wrist'+side]
        axis=unit(a.offset[wrist])
        angle=sleeve_roll.twist(Rotation.from_matrix(m.local[:,wrist]).as_quat(),axis)
        for link,share in zip(links,sleeve_roll.SHARE):
            m.local[:,link]=twist((angle*share)[:,None]*axis)
            touched|=((a.bones==link)&(a.weights>0.)).any(1)
    if (touched&~hand).any():
        moving,cap=distances(np.flatnonzero(touched))
        shaft=min(shaft,moving)
        bell=min(bell,cap)
    if not shaft>=(-1.5 if imperfect else -.3) or not bell>(-1. if imperfect else 0.):
        raise ClearanceError('head_clearance' if bell<=0 else 'shaft_clearance',
                             'Compact grip intersects the final sleeve')
    return dict(handle_cm=shaft,bell_cm=bell,links=int(touched.sum()),frames=m.frames)


def striking_hand(skin,packet,clips,*,snug=False):
    """Attach the free hand's idle fingers and the best measured power grip.

    Avoid applying a second hand's pistol support pose during a one-handed
    swing. Measure every candidate on quantized joints, at a fixed grasp
    across both strikes. Fall back to the uncurled reference if necessary.
    """
    import hammer_digits
    right,left=[Palm(skin,s) for s in 'RL']
    if not (right.digits or left.digits):return packet
    def middle(name):
        poses=clips.get(name,{}).get('poses')
        if poses:return poses[len(poses)//2].local()
        return np.broadcast_to(np.eye(3),(len(skin.names),3,3))
    idle=middle('idle')
    plain=np.broadcast_to(np.eye(3),idle.shape)
    def angles(hand,style):
        if not hand.digits:return {}
        q=pack(style[hand.digits])
        return {skin.names[j]:x.tobytes() for j,x in zip(hand.digits,q)}
    candidates=[]
    for free in (idle,plain):
        support=angles(left,free)
        for name in ('aim_pistol','aim_smg','idle',None):
            grip=angles(right,middle(name) if name else plain)
            shot=hammer_digits.append(packet,{**grip,**support})
            m=Motion(skin,shot)
            active=right.measure(m)
            if active['empty'] or not np.isfinite(active['minimum_cm']):continue
            if snug:
                import hammer_review
                if not hammer_review.snug_contact(active):continue
            passive=left.measure(m)
            if passive['contact'] or not passive['minimum_cm']>1.:continue
            # Prefer material on several sides of the handle. Deeply
            # embedded fingertips are a less convincing way to gain wrap.
            score=active['mean_sectors']-22.*active['peak_overlap_fraction']
            candidates.append((score,shot))
            if not right.digits:break
        if candidates:break
    if not candidates:raise ClearanceError('slip','Missing quantized finger grip')
    chosen=max(candidates,key=lambda pair:pair[0])[1]
    if not hammer_digits.unchanged(packet,chosen,len(right.digits),len(left.digits)):
        raise ValueError('Finger bake changed the filmed motion')
    return chosen


def finished(a,packet,clips,*,compact=False,windup=False,solo=None,imperfect=False):
    """Use the same int16 angles, rest positions and skin weights as a client."""
    import influences
    import pack as wardrobe
    mesh=a.surface()
    weights=influences.quantize(a).astype(float)/255.
    skin=Surface(a.names,a.parent,a.p.astype('<f4'),mesh['v'].astype('<f4'),
                 mesh['joints'],weights)
    import hammer_review
    if solo is not None and (compact or not windup or solo not in hammer_review.HOLDS[1:]):
        raise ValueError('Invalid free-hand calibration')
    if compact or windup:
        # Re-centering these hands on the default pistol grip can pull
        # the sleeve through the handle or the hammer back into the cap.
        data=striking_hand(skin,packet,clips,snug=solo=='snug') if solo else packet
        details=dict(center_cm=0.,R=dict(limit_cm=0.),L=dict(limit_cm=0.))
        details['compact' if compact else 'windup']=compact_clearance(Motion(skin,data),solo=bool(solo),imperfect=imperfect)
        if solo:details['one_hand']=solo
        if compact:
            details['R']['ring']=-8.5
            details['L']['ring']=5.5
    else:
        bank=clips['aim_pistol']['poses']
        p=bank[len(bank)//2]
        hold=(turn(wardrobe.quantize_quats(p.local())),
              p.weapon.astype('<f4').astype(float)-p.p[0].astype('<f4'),
              turn(wardrobe.quantize_quats(p.weaponR)[0]),float(np.float32(p.weaponS)))
        data,details=fit(skin,packet,dict(aim_pistol=hold))
    # Re-read the bytes. A surface can be fitted perfectly before export
    # and have a misplaced fingertip after joint/weight quantisation.
    check=Motion(skin,data)
    source=Motion(skin,packet)
    if (not np.array_equal(source.move,check.move) or
            np.max(np.abs(source.turn-check.turn))>2.e-4 or source.anchor!=check.anchor):
        raise ValueError("Grip pass changed the recorded swing")
    for side in 'RL':
        hand=Palm(skin,side)
        audit=hand.measure(check)
        audit['digits']=len(hand.digits)
        details[side]['surface']=audit
        if solo and side=='L':
            if audit['contact'] or not audit['minimum_cm']>1. or not np.isfinite(audit['minimum_cm']):
                raise ClearanceError('shaft_clearance','Free hand brushes the hammer during the swing')
            continue
        if imperfect:
            if not hammer_review.playable_grip(audit,check.frames):
                raise ClearanceError('slip','Private hammer is detached from the hand')
            continue
        if solo=='snug' and not hammer_review.snug_contact(audit):
            raise ClearanceError("slip","Insufficient wrap or excessive overlap on the narrow grip")
        if audit['empty'] or not np.isfinite(audit['minimum_cm']):
            raise ClearanceError("slip","Hand no longer meets the haft during the swing")
    details['source']=hashlib.sha256(packet).hexdigest()
    details['performance']=hashlib.sha256(data).hexdigest()
    return data,details
