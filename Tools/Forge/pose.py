"""Pose composition in component space. No rest axis assumptions from a third party rig."""
import json
from pathlib import Path
from math import cos,sin,pi
import numpy as np
from scipy.spatial.transform import Rotation
from anatomy import SIDES,unit,mix

I=np.eye(3)
TAU=2*pi
def rx(a):
    c,s=cos(a),sin(a)
    return np.array([[1.,0,0],[0,c,-s],[0,s,c]])
def ry(a):
    c,s=cos(a),sin(a)
    return np.array([[c,0,s],[0,1.,0],[-s,0,c]])
def rz(a):
    c,s=cos(a),sin(a)
    return np.array([[c,-s,0],[s,c,0],[0,0,1.]])
def axis(a,b):
    """Minimal swing, opposite vectors choose a stable orthogonal direction."""
    x=unit(a)
    y=unit(b)
    v=np.cross(x,y)
    t=1+x@y
    if t<1.e-6:
        u=unit(np.cross(x,np.eye(3)[np.argmin(abs(x))]))
        return 2*np.outer(u,u)-I
    K=np.array([[0,-v[2],v[1]],[v[2],0,-v[0]],[-v[1],v[0],0]])
    return I+K+(K@K)/t
def frame(aim,pole):
    x=unit(aim)
    y=unit(np.cross(pole,x))
    return np.stack((x,y,np.cross(x,y)),axis=1)
def blendrot(a,b,alpha):
    return Rotation.from_rotvec(Rotation.from_matrix(b@a.T).as_rotvec()*alpha).as_matrix()@a
def ease(t):
    t=np.clip(t,0,1)
    return t*t*(3-2*t)

def finish_tangents(m):
    # A few UV islands in the remeshed geometry can collapse to zero area.
    # Copy the nearest valid tangent frame, usually the matching seam vertex,
    # instead of passing zero normals into an interpolated lighting calculation.
    n,t=m['n'],m['tan']
    bad=(np.linalg.norm(n,axis=1)<.9)|(np.linalg.norm(t[:,:3],axis=1)<.9)
    if not bad.any():return
    from scipy.spatial import cKDTree
    valid=np.flatnonzero(~bad)
    if not len(valid):raise ValueError("Surface has no usable tangent frames")
    distance,source=cKDTree(m['v'][valid]).query(m['v'][bad])
    n[bad]=n[valid[source]]
    t[bad]=t[valid[source]]

class Actor:
    def __init__(self,folder):
        self.folder=Path(folder)
        self.meta=json.loads((self.folder/'rig.json').read_text())
        self.spec=self.meta['spec']
        self.kind=self.spec['rig']
        self.aux=self.meta['aux']
        self.names=self.meta['names']
        self.index={name:i for i,name in enumerate(self.names)}
        self.parent=np.array(self.meta['parent'])
        self.p=np.array(self.meta['rest'])
        self.rel=self.p-self.p[self.parent]
        self.rel[0]=self.p[0]
        self.h=self.meta['size'][2]
        self.size=np.array(self.meta['size'])
        self.scale=self.h/180
        self.key=self.spec['id']
        self.m=None
    def surface(self):
        if self.m is None:
            self.m=dict(np.load(self.folder/'surface.npz'))
            self.m['v']=self.m['v'].astype(np.float32)
            self.m['n']=self.m['n'].astype(np.float32)
            finish_tangents(self.m)
        return self.m
    def at(self,n):return self.p[self.index[n]]
    def bone(self,n):return self.rel[self.index[n]]
    def length(self,n):return np.linalg.norm(self.bone(n))
    def deform(self,pose):
        m=self.surface()
        r=pose.r
        t=pose.p-np.einsum('bij,bj->bi',r,self.p)
        mat=np.concatenate([r,t[:,:,None]],axis=-1).astype('f')
        joints=m['joints']
        w=m['weights']
        t=np.zeros((len(joints),3,4),np.float32)
        for i in range(4):
            t+=mat[joints[:,i]]*w[:,i,None,None]
        return dict(m,v=np.einsum('vij,vj->vi',t[:,:,:3],m['v'])+t[:,:,3],
                    n=np.einsum('vij,vj->vi',t[:,:,:3],m['n']))

class Pose:
    def __init__(self,actor):
        self.a=actor
        self.idx=actor.index
        self.p=actor.p.copy()
        self.r=np.tile(I,(len(self.p),1,1))
        self.weapon=None
        self.weaponR=I.copy()
        self.weaponS=1.
        self.weaponId=-1
    def at(self,name):return self.p[self.idx[name]]
    def rot(self,name):return self.r[self.idx[name]]
    def root(self,offset,rot=I):
        self.p[0]=self.a.p[0]+offset
        self.r[0]=rot
    def pos(self,name):
        k=self.idx[name]
        if k:
            parent=self.a.parent[k]
            self.p[k]=self.p[parent]+self.r[parent]@self.a.rel[k]
        return self.p[k]
    def point(self,name,rot=None):
        k=self.idx[name]
        self.r[k]=rot if rot is not None else self.r[self.a.parent[k]]
        return self.pos(name)
    def fk(self):
        for i,p in enumerate(self.a.parent):
            if i:self.p[i]=self.p[p]+self.r[p]@self.a.rel[i]
    def local(self):
        local=np.einsum('bji,bjk->bik',self.r[self.a.parent],self.r)
        local[0]=self.r[0]
        return local
    def from_local(self,root,local):
        self.p[0]=root
        self.r[0]=local[0]
        for i,p in enumerate(self.a.parent):
            if i:
                self.p[i]=self.p[p]+self.r[p]@self.a.rel[i]
                self.r[i]=self.r[p]@local[i]
        return self
    def swing(self,name,child,goal,pre=I):
        p=self.pos(name)
        self.r[self.idx[name]]=axis(pre@self.a.bone(child),goal-p)@pre
    def ik(self,n0,n1,n2,target,pole,pre=I,twist=0):
        """Two-link solution, with swivel pole expressed in component coordinates."""
        p=self.pos(n0)
        dx=target-p
        f=unit(dx)
        l0,l1=self.a.length(n1),self.a.length(n2)
        length=np.clip(np.linalg.norm(dx),abs(l0-l1)+.04,l0+l1-.015)
        side=unit(np.asarray(pole)-f*(f@pole))
        b=(length*length+l0*l0-l1*l1)/(2*length)
        beta=np.sqrt(max(0.,l0*l0-b*b))
        joint=p+f*b+side*beta
        self.swing(n0,n1,joint,pre)
        if twist:
            self.r[self.idx[n0]]=Rotation.from_rotvec(unit(joint-p)*twist).as_matrix()@self.rot(n0)
        self.swing(n1,n2,p+f*length,self.rot(n0))
        self.point(n2)
        return np.linalg.norm(self.at(n2)-target)
    def chain(self,keys,points):
        # Parallel transport avoids the discontinuity of independent 180-degree swings.
        prev=I
        prevTangent=None
        for i,k in enumerate(keys[:-1]):
            a=self.a.bone(keys[i+1])
            b=points[i+1]-points[i]
            if i:
                prev=axis(prev@a,b)@prev
            else:
                prev=axis(a,b)
            self.point(k,prev)
        self.point(keys[-1],prev)
    def fabrik(self,keys,points,end,iterations=10):
        lengths=np.array([self.a.length(k) for k in keys[1:]])
        pts=np.array(points,float)
        start=self.pos(keys[0])
        for _ in range(iterations):
            pts[-1]=end
            for i in range(len(pts)-2,-1,-1):
                pts[i]=pts[i+1]+unit(pts[i]-pts[i+1])*lengths[i]
            pts[0]=start
            for i in range(1,len(pts)):
                pts[i]=pts[i-1]+unit(pts[i]-pts[i-1])*lengths[i-1]
            if np.linalg.norm(pts[-1]-end)<.002:break
        self.chain(keys,pts)
        return pts
    def mount(self,g,center,r,scale):
        self.weaponId=g
        self.weapon=np.asarray(center,dtype=float)
        self.weaponR=r
        self.weaponS=scale

# Weapon coordinate system. The rear grip centre is the origin.
WEAPONS=('pistol','smg','rifle','shotgun','sniper')
SUPPORT=np.array([[6,-2,1],[17,0,1],[27,0,3.5],[31,0,3.5],[32,0,3.5]])
MUZZLES=np.array([[22,0,8],[37,0,9],[59,0,9],[64,0,9],[82,0,9]])
def forward_mount(a):
    if hasattr(a,'_stock_repair'):return a._stock_repair[0]
    body=a.aux.get('torso',{})
    return body.get('case') or body.get('wing_mount') or body.get('close_hold')

def reach_scale(a):
    arm=a.length('elbowR')+a.length('wristR')+a.length('palmR')
    # A wide, low jaw can take up half a short character's arm span.
    # Below that reach the usual smallest stock passes through the shoulder
    # before both hands reach the rail. Preserve a proper two-hand hold.
    ratio=arm/71.
    lower=np.interp(ratio,[.48,.65],[.44,.70])
    if forward_mount(a):
        return float(np.clip(.83*ratio,.44,.68))
    return float(np.clip(ratio,lower,1.14))

def case_hinge(p,side):
    # Rotate both rigid shoulder sockets forward, never shorten the bones.
    # Keep this identical on the camera, the tracker and final glove solve.
    turn=(p.a.aux.get('torso') or {}).get('elbow_turn',1.10)
    p.point('clavicle'+side,p.rot('chest')@rz(-turn if side=='R' else turn))
    return p.pos('shoulder'+side).copy()

def case_origin(p,aim=1.):
    drop=getattr(p.a,'_stock_repair',(0.,0.))[1]
    return p.at('chest')+p.rot('chest')@np.array(
        [forward_mount(p.a),.008*p.a.h,(.034-.061*(1.-aim))*p.a.h+drop])

def human_hold(p,g,aim=1.,pitch=0.,kick=0.,reload=0.,jitter=None):
    a=p.a
    scale=a.scale
    right=p.pos('shoulderR').copy()
    left=p.pos('shoulderL').copy()
    arm=a.length('elbowR')+a.length('wristR')+a.length('palmR')
    is_pistol=g==0
    gunScale=reach_scale(a)
    dist=arm*([.81,.57,.43,.405,.394][g]-.051*kick)
    # Center the stock on the firing shoulder, stock kept just in front
    # of the collar. Sight picture rises smoothly when aiming.
    offset=gunScale*np.array([0, -6.5-aim*4., -13.+15*aim+1.4*kick])
    tilt=pitch+(1.-aim)*.29-.19*kick-.72*reload
    weaponR=rz(-.045-.20*reload)@ry(tilt)@rx(-.05-.74*reload)
    center=right+offset+ry(pitch)@[dist,0,0]
    if forward_mount(a):
        for side,s in SIDES:case_hinge(p,side)
        center=case_origin(p,aim)+gunScale*np.array([-3.*kick,0.,1.4*kick-24.*np.sin(pitch)])
    center+=np.array([-4*reload,2.4*reload,-3*reload])*scale
    if jitter is not None:center+=jitter
    p.mount(g,center,weaponR,gunScale)
    for side,s in SIDES:
        palm='palm'+side
        wrist='wrist'+side
        shoulder='shoulder'+side
        elbow='elbow'+side
        point=np.array([0.,1.4,-.6]) if s==1 else SUPPORT[g]+[-1.,-1.,-1.]
        if s<0:
            point=mix(point,np.array([6,-7,-11]),reload)
            if is_pistol:point=np.array([3.,-5.5,-3.7])
        target=center+weaponR@point*gunScale
        axisVector=unit(weaponR@np.array([.93,-s*.16,.27 if s==1 else .53]))
        handToPalm=a.length(palm)
        hand=target-axisVector*handToPalm
        pol=np.array([-.26,s*.62,-1.0])
        # If a support reach is long, slide the palm back along the fore-end.
        maximum=a.length(wrist)+a.length(elbow)-.3
        delta=hand-p.pos(shoulder)
        if np.linalg.norm(delta)>maximum and s<0:
            hand-=unit(delta)*(np.linalg.norm(delta)-maximum)
        p.ik(shoulder,elbow,wrist,hand,pol,rz(s*(-.17)))
        pre=p.rot(elbow)
        targetRotation=axis(pre@a.bone(palm),axisVector)@pre
        p.point(wrist,targetRotation)
        p.point(palm,targetRotation)

def cycle(t,stance):
    """Foot relative to a treadmill. Preserve velocity at contact and lift-off."""
    t%=1.
    if t<stance:return .5*stance-t,0.
    q=(t-stance)/(1-stance)
    return -.5*stance-(1-stance)*q+ease(q),sin(pi*q)**1.5

def biped(p,t,idle=0,speed=0,crouch=0.,air=0.,direction=0.,g=-1,aim=1.,pitch=0.,kick=0.,reload=0.,**kw):
    a=p.a
    h=a.h
    ph=t*TAU
    walk=np.clip(speed,0.,1.)
    run=np.clip(speed-1.,0.,1.)
    move=walk
    leg=a.length('kneeR')+a.length('ankleR')
    scale=a.scale
    stride=leg*(1.51+1.63*run)
    bh=-.003-.036*walk-.013*(g>=0)+(.013+.049*run)*cos(2*ph+pi*.9)*walk+.10*air-.003*idle-.194*crouch
    if a.aux.get('torso',{}).get('wing_mount'):
        # The belly hangs much lower than the knee. Limit the drop in
        # rehearsal images while retaining the bend and crouch silhouette.
        bh+=.121*crouch
    elif a.aux.get('torso',{}).get('close_hold'):
        # Keep a compact character's boots below the jacket hem.
        fraction=.255 if a.aux.get('low_tail') else .41
        bh+=max(0.,.194-fraction*a.aux['hipZ']/h)*crouch
    # Lean follows the direction of travel, chest rotation opposes the hips.
    pelvisYaw=(-.119*sin(ph+.15)*move+.12*(g>=0))
    pelvis=rz(pelvisYaw)@rx(-.035*cos(ph)*move)@ry(.03+.15*run+.12*crouch)
    sit=.081 if a.aux.get('low_tail') else .099
    offset=np.array([-.011-sit*crouch,.024*cos(ph)*move+.011*idle,bh])*h
    p.root(offset,pelvis)
    chestYaw=(.18*sin(ph+.13)*move+.036*idle) if g<0 else (.28+.06*cos(ph)+.05*idle)
    lean=.035+.171*run+.246*crouch+.117*air+.017*idle+.045*kick
    side=.042*sin(ph)*move-.026*idle
    chest=rz(chestYaw)@rx(side)@ry(lean+.24*pitch)
    p.point('waist',blendrot(pelvis,chest,.58))
    p.point('chest',chest)
    head=rz(-.037*sin(ph)*move+.07*idle)@ry(-.046*idle+.037*cos(2*ph)*run+.76*pitch)@rx(.02*sin(ph))
    p.point('neck',blendrot(chest,head,.64))
    p.point('head',head)
    for side,s in SIDES:
        frac=(t+(.5 if s<0 else 0)+.25)%1.
        dx,lift=cycle(frac,.58-.28*run)
        travel=rz(direction)
        heel=a.at('ankle'+side).copy()
        heel[1]=s*(a.at('hipR')[1]*.95+.017*h*crouch)
        heel[0]+=(-.031*h*s if g>=0 else .013*h*s)-.012*h
        heel+=travel@np.array([dx*stride,0,0])*move*(1-air)
        heel+=np.array([.12*h*s-.062*h,0,h*(.115+.045*s)])*air
        heel[2]+=leg*(.142+.29*run)*lift*move
        pace=(lift*move*(.36+run*.81)-.18*move*cos(TAU*frac))*(1-air)
        heel[0]-=leg*.22*run*lift*(1-air)
        orient=rz(s*.063+direction*.26*move)@ry(pace+air*(.47-s*.28))
        p.ik('hip'+side,'knee'+side,'ankle'+side,heel,travel@[1,.12*s,0] if abs(direction)<1.1 else [1,.17*s,0],rz(pelvisYaw))
        p.point('ankle'+side,orient)
        p.point('toe'+side,orient@ry(-.40*pace))
        p.point('clavicle'+side,chest@rz(-s*.09*(g>=0)))
        if g<0:
            sh=p.pos('shoulder'+side)
            # Swing opposite the corresponding thigh. Elbows stay soft at idle.
            armSwing=s*sin(ph+.12)*move
            bend=.24+.36*move+.68*run+.38*air
            forward=.09+armSwing*(.56+.39*run)-.53*air
            upper=unit(np.array([-sin(forward),s*(.15+.27*air),-cos(forward)]))
            fore=unit(np.array([sin(bend-forward),s*.055,-cos(bend-forward)]))
            p.swing('shoulder'+side,'elbow'+side,sh+upper)
            elbow=p.pos('elbow'+side)
            p.swing('elbow'+side,'wrist'+side,elbow+fore,p.rot('shoulder'+side))
            p.point('wrist'+side,p.rot('elbow'+side)@rx(-.14*s))
            p.point('palm'+side)
    if g>=0:human_hold(p,g,aim,pitch,kick,reload,kw.get('jitter'))
    return p

def paw_swing(p,base,hinge,ankle,contact,side,fore,walk,rise):
    """Limit a lifted paw by the space below its moving shoulder or hip."""
    a=p.a
    origin=p.pos(base)
    span0,span1=a.length(hinge),a.length(ankle)
    span=span0+span1
    standing=a.at(base)[2]-a.at(ankle)[2]
    # Never shorten a bone to lift a paw above its own joint. Round the
    # transition into the reachable region to avoid a hitch at the limit.
    keep=min(.78*standing,max(.43*span,abs(span0-span1)+.1*span))
    gap=origin[2]-contact[2]-keep
    band=.08*span
    if gap<band and rise>0.:
        trim=-gap if gap<-band else (band-gap)**2/(4.*band)
        # Reserve enough lift to keep crouch-walking paws from sliding.
        room=origin[2]-contact[2]+rise-(abs(span0-span1)+.085*span)
        minimum=min(.15*rise,max(0.,room))
        contact[2]-=min(trim,rise-minimum)
    # Carry the elbow or knee plane from vertical through the stride.
    # A fixed pole parallel to the leg can flip the joint in one frame.
    pole=np.array([-1 if fore else 1,side*.155,0.])
    if walk>0:
        pole=mix(pole,axis([0.,0.,-1.],contact-origin)@pole,walk)
    p.ik(base,hinge,ankle,contact,pole)


def quadruped(p,t,idle=0,speed=0,crouch=0.,air=0.,direction=0.,g=-1,aim=1.,pitch=0.,kick=0.,reload=0.,**kw):
    a=p.a
    h=a.h
    ph=t*TAU
    walk=np.clip(speed,0,1)
    run=np.clip(speed-1,0,1)
    # Scale the dip for a short-legged body. Head height alone can put a
    # crouching dog's shoulder below its front paw.
    if crouch>0.:
        reach=min(a.at(base+s)[2]-a.at(joint+s)[2]
                  for s,_ in SIDES for base,joint in (('shoulder','carpal'),('hip','hock')))
        crouch*=np.clip(reach/(.29*h),.2,1.)
    height=-.026+.018*idle+.026*cos(2*ph)*walk+.042*sin(ph)*run-.105*crouch+.12*air
    p.root(np.array([-.012*idle,.021*sin(ph)*walk,height])*h,
           ry(.06*idle-.14*sin(ph+.2)*run+.095*air)@rz(.077*sin(ph)*walk))
    p.point('waist',ry(.04*idle+.03*run*cos(ph)))
    p.point('chest',ry(-.017*idle+.082*sin(ph)*run+.195*crouch-.083*air)@rz(-.088*sin(ph)*walk))
    p.point('neck',ry(.075*crouch+.09*run*cos(ph)-.05*idle))
    p.point('head',rz(.178*idle+.06*cos(ph)*walk)@ry(.43*pitch-.15*idle-.105*air+.06*cos(2*ph+.8)*walk-.049*kick)@rx(.102*idle))
    for i in range(3):
        p.point('tail'+str(i),rz((.17+.24*i)*sin(ph-.9*i+.56))@ry((.23+.07*i)*cos(ph-.6*i)))
    for side,s in SIDES:
        p.point('ear'+side,p.rot('head')@ry(-.09-.184*walk*(.6+.4*sin(2*ph-.48*s))-.168*air)@rx(-.081*s*idle))
        for fore in [True,False]:
            base='shoulder' if fore else 'hip'
            hinge='elbow' if fore else 'knee'
            ankle='carpal' if fore else 'hock'
            end='front' if fore else 'back'
            delay=(0. if s>0 else .5)+(.5 if fore else 0)
            phase=mix(delay,(.11 if s>0 else .29)+(.45 if fore else 0),run)
            dx,lift=cycle(t+phase,.542-.274*run)
            target=a.at(end+side).copy()
            rise=(.117+.094*run)*lift*walk*h
            stride=rz(direction)@np.array([dx*h*(.65+.99*run)*walk*(1-air),.014*s*h*lift,rise])
            # Strafe without forcing the paws through one another. The
            # ordinary straight-ahead step stays in the linear region.
            radius=max(.03*h,.78*abs(target[1]))
            excess=abs(stride[1])-.55*radius
            if excess>0.:
                free=.45*radius
                stride[1]-=np.sign(stride[1])*(excess-free*np.tanh(excess/free))
            target+=stride
            target+=np.array([.068 if fore else -.103,0,.105])*h*air
            # Treat short metacarpals separately from upper-leg IK.
            foot=ry((.53*walk*lift+.268*air)*(-1 if fore else 1))
            lower=a.bone(end+side)
            contact=target-foot@lower
            paw_swing(p,base+side,hinge+side,ankle+side,contact,s,fore,walk,rise)
            p.point(ankle+side,foot)
            p.point(end+side,ry(.4*walk*lift+.19*air))
    if g>=0:
        q=rz(-.053)@ry(.17*(1-aim)+pitch-.23*kick-.52*reload)@rx(.42*reload)
        center=p.at('chest')+p.rot('chest')@np.array([.014,.304,.142])*h
        p.mount(g,center+[-4*kick,0,0],q,.88*h/105)
    return p

def grasp(p,index,sign,target,weaponR):
    keys=[f't{index}_{j}' for j in range(10)]
    start=p.pos(keys[0])
    h=p.a.h
    # A soft elbow bends outward, then the last two joints close around the grip.
    curve=[]
    for t in np.linspace(0,1,8):
        c=mix(start,target,t)
        c+=sin(pi*t)*np.array([h*(t-.48)*.23,sign*.383*h,-.107*h])
        curve.append(c)
    side=weaponR@np.array([0,sign,0.])
    p.fabrik(keys[:8],curve,target+side*3.5,24)
    up=weaponR[:,2]
    middle=p.pos(keys[7])
    p.swing(keys[7],keys[8],middle+unit(up*.9-side*.38),p.rot(keys[6]))
    top=p.pos(keys[8])
    p.swing(keys[8],keys[9],top+unit(-side-up*.39),p.rot(keys[7]))
    p.point(keys[9])

def radial(p,t,idle=0,speed=0,crouch=0.,air=0.,direction=0.,g=-1,aim=1.,pitch=0.,kick=0.,reload=0.,**kw):
    a=p.a
    ph=t*TAU
    h=a.h
    walk=np.clip(speed,0,1)
    run=np.clip(speed-1,0,1)
    offset=np.array([.038*idle,.035*sin(ph)*walk,.043*idle+.029*walk*sin(2*ph)+.25*air-.057*crouch])*h
    p.root(offset,rz(.064*sin(ph)*walk))
    p.point('waist',ry(.08*idle+.15*walk+.1*run)@rx(.073*sin(ph)))
    p.point('head',rz(.129*idle+.034*sin(ph+.8))@ry(.096*run+.38*pitch-.08*kick+.044*sin(ph-1.1))@rx(.04*idle))
    grip=a.aux['gripArms']
    if g>=0:
        center=np.array([.37-.042*kick,.147,.409+.066*aim-.033*idle])*h+offset
        if 'sightline' in a.aux:
            center+=np.asarray(a.aux['sightline']['offset'])*h
        weaponR=rz(-.069-.19*reload)@ry(pitch+.28*(1-aim)-.165*kick-.65*reload)@rx(.41*reload)
        p.mount(g,center,weaponR,h/130)
        if a.spec.get('curl_weights',a.spec.get('graft_rear',False)):
            # Film at the actual two grip points with the same cheek clearance
            # used for final playback. Leave the web below the receiver.
            from grip import octopus
            octopus(p,g,center+np.array([.035,.057,-.027])*h,weaponR,p.weaponS,reload)
    for i,angle in enumerate(a.aux['angles']):
        if g>=0 and i in grip:
            if a.spec.get('curl_weights',a.spec.get('graft_rear',False)):continue
            isRight=i==grip[0]
            support=SUPPORT[g]+[0.,-1.5,0] if g>0 else np.array([8,-2.,2.])
            goal=center+weaponR@(np.zeros(3) if isRight else mix(support,[7,-14,-7],reload))*p.weaponS
            grasp(p,i,1 if isRight else -1,goal,weaponR)
            continue
        phase=ph+angle*2.01
        keys=[f't{i}_{k}' for k in range(10)]
        drive=rz(direction)
        points=[p.pos(keys[0])]
        for j in range(1,10):
            u=j/9
            ripple=phase-u*4.48
            q=a.at(keys[j]).copy()
            q+=offset*(1-u)**2
            q+=drive@np.array([(.24*walk+.087*run)*h*sin(phase-.4*u),.056*h*cos(ripple)*walk,0])*min(1.,u*1.5)
            q+=rz(angle)@np.array([-.13*air*u*h,.107*h*u*sin(ripple),.052*h*u*(1+cos(ripple))])
            q[2]+=h*(walk*.139*max(0.,sin(ripple+.95))**2*u+air*(.08+.24*(1-u)))
            points.append(q)
        pts=np.array(points)
        tipOffset=pts[6]-a.at(keys[6])
        # Preserve the arc length of every segment.
        p.chain(keys,pts)
    return p

def ray(p,t,idle=0,speed=0,crouch=0.,air=0.,direction=0.,g=-1,aim=1.,pitch=0.,kick=0.,reload=0.,**kw):
    a=p.a
    if 'wing' in a.aux:
        from feathers import calibrate
        return calibrate(p,t,idle,speed,crouch,air,direction,g,aim,pitch,kick,reload)
    ph=t*TAU
    h=a.h
    walk=np.clip(speed,0,1)
    span=a.aux['span']
    height=61.*span/224
    p.root(np.array([0.,.023*span*sin(ph),height+.033*span*sin(ph-.7)-.10*span*crouch+.105*span*air]),
           rx(.059*sin(ph)+.14*idle)@ry(.094*cos(ph)-.16*air+.086*walk)@rz(.081*sin(ph+.6)))
    p.point('head',rz(.05*idle)@ry(.063*cos(ph-.4)+.39*pitch-.097*kick))
    for side,sgn in SIDES:
        for i in range(8):
            lag=i*.318
            p.point(f'fin{side}{i}',p.r[0]@rx(sgn*((.222+.024*i+.18*walk)*sin(ph-lag)-.067*i+.23*air)))
    for i in range(8):
        p.point('tail'+str(i),p.r[0]@ry(.218*sin(ph-i*.48))@rz((.17+.045*i)*sin(ph-i*.5)))
    if g>=0:
        center=p.p[0]+p.r[0]@np.array([.074,.027,-.211])*span
        p.mount(g,center+[-4*kick,0,0],ry(pitch+.19*(1-aim)-.176*kick-.56*reload),span/219)
    return p

def hover(p,t,**kwargs):
    from floatrig import calibration
    return calibration(p,t,**kwargs)

def serpent(p,t,**kwargs):
    from serpent import calibration
    return calibration(p,t,**kwargs)

def crawler(p,t,**kwargs):
    from skitter import calibration
    return calibration(p,t,**kwargs)

def sample(a,t,**kwargs):
    return globals()[a.kind](Pose(a),t,**kwargs)
