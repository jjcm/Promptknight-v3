"""A compact rig for creatures and objects that move without walking.

Measure the outline of the actual reconstruction at each attachment. Closed
cases keep a single rigid transform even though the capture has many tracking
landmarks. Soft shapes get an independently tracked crown, tail and flanks.
"""
import re
import numpy as np

_SHAFT=re.compile(r'\b(?:pencils?|crayons?|(?:fountain |ballpoint |felt[- ]tip |marker )?pens?|markers?|chalk sticks?|drumsticks?|batons?|pool cues?)\b',re.I)
_SOFT=re.compile(r'\b(?:bendy|bending|flexible|floppy|jelly(?:fish)?|rubber|squishy|soft|plush|wiggly|noodle|balloon|slime|tentacles?)\b',re.I)
_ART=re.compile(r'\b(?:pencil|marker|crayon|pen)(?:[- ]and[- ]ink)?[- ](?:sketch|drawing|shading|art|illustration|style|drawn|strokes?)\b',re.I)


def rigid_shaft(spec,size):
    """Recognize tall hard props even on a preserved soft-rig take.

    A drawing medium, an accessory on a wide creature, and an explicitly
    flexible body should not remove local movement.
    """
    if size[2]<2.*max(size[:2]):return False
    subject=spec.get('original') or spec.get('prompt','')
    return bool(_SHAFT.search(subject) and not _SOFT.search(subject) and not _ART.search(subject))


def flex_gain(size):
    """Limit differential rotation where side weights converge on a thin shaft.

    Tip travel grows with height. The blend across the two sides only grows
    with their span. Keep root rotation, translation and bank independent.
    """
    return min(1.,2.*max(size[:2])/size[2])


def install(rig):
    v=rig.v
    size=rig.size
    d,w,h=size
    if min(d,w,h)<.11*max(size):raise ValueError('Very thin floating model')
    lo=v.min(0)
    # Work in the actor's own coordinates. The base stays level when
    # an off-centre accessory pulls the face silhouette to one side.
    u=(v-lo)/size
    x,y,z=u.T
    text=rig.spec.get('original','')+' '+rig.spec.get('prompt','')
    stiff=bool(re.search(r'\b(?:robot|cabinet|toaster|android|machine|satellite|television|monitor|box|tin|vehicle|drone|metal|tank|computer|console|truck|ship|tv|steel|mecha|chassis|spaceship|arcade|clock|crate|cannon|kettle|appliance)\b',text,re.I))
    stiff=stiff or rigid_shaft(rig.spec,size)
    center=np.array([.5,.5,.452])
    def joint(name,at,parent=None,tint=None):
        return rig.add(name,lo+size*np.asarray(at),parent,tint=tint,link=False)
    joint('pelvis',center)
    joint('chest',[.526,.5,.56],'pelvis')
    joint('head',[.598,.5,.628],'chest')
    joint('crest',[.53,.5,.862],'head')
    joint('motor' if stiff else 'keel',[.47,.5,.182],'pelvis')
    for side,s in [('R',1),('L',-1)]:
        parent='chest'
        for i,t in enumerate([.245,.364,.451]):
            b=.5+s*t
            subset=u[abs(y-b)<.046]
            cx,cz=(np.median(subset[:,[0,2]],axis=0) if len(subset)>=7 else [.5,.5])
            cx=.5+.7*np.clip(cx-.5,-.37,.37)
            cz=.478+.7*np.clip(cz-.478,-.32,.32)
            label='fin'+side+str(i)
            joint(label,[cx,b,cz],parent,'F'+side if not stiff else None)
            parent=label
    parent='pelvis'
    for i,t in enumerate([.319,.176,.064]):
        subset=u[abs(x-t)<.061]
        cy,cz=(np.median(subset[:,1:],axis=0) if len(subset)>=7 else [.5,.5])
        label='tail'+str(i)
        joint(label,[t,np.clip(cy,.32,.68),np.clip(cz,.26,.72)],parent)
        parent=label
    rig.aux.update(rigid=stiff,hover_cm=float(np.clip(38.+(112.-h)*.25,26.,63.)),
                   span=float(w),stature=float(h),headZ=float(rig.p['head'][2]))

def smooth(v):
    v=np.clip(v,0.,1.)
    return v*v*(3.-2.*v)

def weights(rig,pos):
    # Compact smooth influences with a stable, measurable core. The face
    # fills the forward upper part, including the screen on rigid objects.
    u=(pos-rig.v.min(0))/rig.size
    x,y,z=u.T
    out=np.zeros((len(pos),len(rig.names)),np.float32)
    def loc(name):return rig.names.index(name)
    def chain(k,t,w):
        t=np.clip(t,0.,2.)
        for i in range(3):
            out[:,loc(k+str(i))]=w*np.maximum(0.,1.-abs(t-i))
    rim=np.abs(y-.5)
    flap=smooth((rim-.216)/.171)
    tail=smooth((.314-x)/.195)*(1.-flap)
    chain('finR',(rim-.29)/.092,flap*(y>=.5))
    chain('finL',(rim-.29)/.092,flap*(y<.5))
    chain('tail',(.293-x)/.115,tail)
    body=1.-tail-flap
    hard=rig.aux['rigid']
    crown=smooth((z-.824)/.166)*body
    out[:,loc('crest')]=crown
    body-=crown
    shell=smooth((z-.47+.335*(x-.57))/.21)
    out[:,loc('head')]=body*shell
    body*=1.-shell
    keel=smooth((.353-z)/.22)*body
    out[:,loc('motor' if hard else 'keel')]=keel
    body-=keel
    lift=smooth((z-.35)/.232)
    out[:,loc('chest')]=lift*body
    out[:,loc('pelvis')]=body*(1.-lift)
    return out

def socket(p):
    width=p.a.size[1]
    return p.p[0]+p.r[0]@np.array([.021*p.a.size[0],.524*width+8.5,.095*p.a.h])

def calibration(p,t,idle=0.,speed=0.,air=0.,direction=0.,g=-1,crouch=0.,aim=1.,pitch=0.,kick=0.,reload=0.,**kw):
    from pose import rx,ry,rz,TAU,SIDES
    from math import sin,cos
    a=p.a
    rate=TAU*t
    thrust=np.clip(speed,0.,1.8)
    h=a.h
    altitude=a.aux['hover_cm']*(1.-.57*crouch)+(.044+.023*thrust)*h*sin(rate)+.18*h*air
    base=rz(.098*cos(rate)+.087*idle)@ry(.074*sin(rate+1.)+.107*thrust*cos(direction)-.22*air-.089*kick)@rx(.11*sin(rate)-.125*thrust*sin(direction))
    p.root(np.array([.018*h*sin(rate),.046*h*cos(rate),altitude]),base)
    if a.aux['rigid']:
        for key in a.names[1:]:p.point(key,base)
    else:
        p.point('chest',base@rz(.052*sin(rate+.33)))
        p.point('head',base@ry(.055*cos(rate+.65)+.26*pitch-.09*kick-.071*idle))
        p.point('crest',p.rot('head')@ry(.19*cos(rate-.88)))
        p.point('keel',base@rx(-.096*sin(rate)))
        for side,s in SIDES:
            for i in range(3):
                p.point(f'fin{side}{i}',base@rx(s*(.16+.16*thrust)*sin(rate-.37*i))@rz(s*.076*cos(rate-.46*i)))
        for i in range(3):
            p.point('tail'+str(i),base@rz((.198+.134*thrust)*sin(rate-.44*i))@ry(.146*sin(rate+.265-.57*i)))
    if g>=0:
        p.mount(g,socket(p)+[-3.8*kick,0.,0.],ry(pitch+.19*(1.-aim)-.159*kick-.44*reload),np.clip(max(a.size)/148.,.77,1.1))
    return p

def suspend(clip,key):
    """Preserve observed bank, pitch, target direction and bob. Resolve
    perspective drift and noisy shape estimates in the object frame."""
    from timing import vectors,matrices,polar,gaussian,GAITS
    import feet,envelope
    p,r=clip.matrices()
    a=clip.actor
    n=len(p)
    rate=n/clip.duration
    smooth=lambda x,t=.039:gaussian(x,max(.61,t*rate),clip.loop)
    root=p[:,0]
    # Older saved recordings name the same lower pivot keel instead of
    # motor. Fit their original points without editing the bind or the film.
    stiff=a.aux['rigid'] or rigid_shaft(a.spec,a.size)
    gain=flex_gain(a.size)
    height=a.aux['hover_cm']
    h=a.h
    mix=.24 if key in ('win','down','hit','turn') else .16
    flat=(root[:,:2]-np.median(root[:,:2],axis=0))
    xy=a.p[0,:2]+mix*h*np.tanh(flat/(mix*h))
    wave=(root[:,2]-np.median(root[:,2]))
    z=height+.22*h*np.tanh(wave/(.22*h))
    if key in ('crouch','crouch_walk'):z-=.59*height
    if key=='down':z*=1.-smooth(np.linspace(0,1,n)**.46);z-=.05*h
    loc=smooth(np.column_stack([xy,a.p[0,2]+z]))
    # A rigid body has a single orientation. Fit it directly to the 3D
    # landmark constellation at each instant, not to one arbitrary lever.
    if stiff:
        src=a.p-a.p[0]
        b=polar(np.einsum('tni,nj->tij',p-root[:,None],src))
        angles=vectors(polar(smooth(.37*r[:,0]+.63*b)))
    else:angles=vectors(polar(smooth(r[:,0])))
    stop=np.array([.55,.57,.68])*(1.51 if key in ('hit','down','win','turn') else 1.)
    angles=feet.softlimit(angles,-stop,stop,stop*.27)
    bank=matrices(angles)
    local=vectors(r[:,0,None].swapaxes(-2,-1)@r)
    for j,label in enumerate(a.names):
        if not j or stiff:r[:,j]=bank
        else:
            limit=.491 if label.startswith(('fin','tail')) else .178 if label=='head' else .13
            delta=smooth(local[:,j],.053)
            r[:,j]=bank@matrices(gain*limit*np.tanh(delta/limit))
    for i,frame in enumerate(clip.poses):
        frame.p[0]=loc[i]
        frame.r=r[i]
        frame.fk()
    if key in GAITS:
        clip.stride=float(dict(walk=177,crouch_walk=132,run=241,sprint=309,left=175,right=175,reverse=161)[key])
    low=envelope.measure(clip)[:,2]
    safe=.21 if key=='down' else 7.3
    lift=-feet.smoother_min(np.minimum(low-safe,0.),max(1.4,rate*.036),clip.loop)
    for q,dz in zip(clip.poses,lift):q.p[:,2]+=dz
    clip.meta.update(suspension='rigid' if stiff else 'soft',clearance_cm=float((low+lift).min()))
    if not stiff and gain<1.:clip.meta['flex_gain']=float(gain)
    return clip
