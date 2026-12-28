"""Paired telescoping arms for performers that carry equipment in flight.

The bearings, knuckles and foot pegs remain separate, editable meshes in
glTF. Bind pins and link lengths are in the same centimetres as the game.
"""
from functools import lru_cache
import math
import numpy as np
from pose import axis,rz,I

def choose(v,root,span):
    x,y,z=(v-root).T
    sockets=[]
    toes=[]
    for s in (-1,1):
        cost=z+((x-.035*span)**2+2.7*(y-s*.036*span)**2)/(.054*span)
        k=int(np.argmin(cost+np.maximum(0,.016*span-s*y)*10.))
        sockets.append(k)
        cost=z+((x-.084*span)**2+2.7*(y-s*.023*span)**2)/(.04*span)
        i=int(np.argmin(cost+np.maximum(0,.015*span-s*y)*11.))
        if x[i]<x[k]+.03*span or z[i]>z[k]+.014*span or z[i]>-.057*span or s*y[i]<.014*span:continue
        # A local trough distinguishes a folded toe from the line of
        # the belly. Never pair a wrist on one side with a toe on the other.
        aft=(abs(x-x[i]+.026*span)<.006*span)&(abs(y-y[i])<.01*span)
        if aft.sum()>=4 and z[aft].min()-z[i]>.004*span:toes.append(i)
    folded=len(toes)==2 and abs(z[toes[0]]-z[toes[1]])<.017*span
    return np.asarray(toes if folded else sockets),folded

def pins(a):
    if not hasattr(a,'_talons'):
        a._talons=choose(a.surface()['v'],a.p[0],a.size[1])[0]
    return a._talons

def anchor(m,a):
    # A forward projection alone can bind folded digits beneath the
    # muzzle to the skull. Redistribute their weight before tracking so
    # they stay on the torso and do not contribute to the critical zone.
    ids,tucked=choose(m['v'],a.p[0],a.size[1])
    if not tucked:return
    j,w=m['joints'],m['weights']
    zz=(m['v'][:,2]-np.mean(m['v'][ids,2]))/a.size[1]
    u=np.clip((zz-.019)/.045,0.,1.)
    transfer=1.-u*u*(3.-2.*u)
    head=a.index['head']
    target=np.flatnonzero((transfer>0)&(w*(j==head)).sum(1).astype(bool))
    if not len(target):return
    total=np.zeros((len(target),len(a.names)))
    np.add.at(total,(np.arange(len(target))[:,None],j[target]),w[target])
    carry=total[:,head]*transfer[target]
    total[:,0]+=carry
    total[:,head]-=carry
    groups=np.argsort(-total,axis=1)[:,:4]
    weights=np.take_along_axis(total,groups,axis=1)
    w[target]=weights/weights.sum(1)[:,None]
    j[target]=groups
    return dict(vertices=ids.tolist(),adjusted=len(target))

def touch(p):
    a=p.a
    m=a.surface()
    i=pins(a)
    j=m['joints'][i]
    points=m['v'][i,None]-a.p[j]
    skin=p.p[j]+np.einsum('nkij,nkj->nki',p.r[j],points)
    return np.einsum('nki,nk->ni',skin,m['weights'][i])

def align(clip):
    import feet
    # Preserve the recorded elevation and rotation. Keep the optic below
    # both pegs, with freedom to slide the case a little to either side.
    pegs=np.stack([(touch(p)-p.weapon)@p.weaponR/p.weaponS for p in clip.poses])
    y=pegs[:,:,1].mean(1)
    side=y-2.04*np.tanh(y/2.04)
    roof=[18.4,25.46,25.46,25.46,32.4][clip.gun]
    need=np.maximum(0.,roof-pegs[:,:,2].min(1))
    down=-feet.smoother_min(-need,max(1.45,.058*len(need)/clip.duration),clip.loop)
    for p,lateral,lift in zip(clip.poses,side,down):
        p.weapon=p.weapon+p.weaponR@np.array([0.,lateral,-lift])*p.weaponS
    clip.meta['cradle']=dict(pins=pins(clip.actor).tolist(),overhead=roof,
                             lateral=round(float(np.abs(side).max()),4),
                             vertical=round(float(down.max()),4))

def points(g,s,foot):
    out=10.7 if g==4 else 8.57 if g else 8.31
    pivot=np.array([6.2,s*out,8.34]) if g else np.array([2.,s*out,5.1])
    stud=pivot.copy()
    stud[1]=s*(3.2 if g else 1.84)
    bend=pivot+.55*(foot-pivot)
    w=s*bend[1]-out
    bend[1]=s*(out+.5*(w+math.sqrt(w*w+1.)))
    top=30.6 if g==4 else 23.51 if g else 16.8
    clearance=8.15 if g==4 else 6.65
    t=min(1.,max(0.,(clearance+1.45-s*foot[1])/5.))
    rise=top-bend[2]
    bend[2]+=.5*t*t*(3.-2.*t)*(rise+math.sqrt(rise*rise+.36))
    return stud,pivot,bend

@lru_cache(None)
def geometry(j):
    from arsenal import Hull
    ink=(24,32,59,.33,.51,0.)
    silver=(180,199,215,.31,.58,0.)
    brass=(248,166,61,.25,.62,0.)
    blue=(101,248,246,.24,.09,1.37)
    grip=(48,45,67,.86,.01,0.)
    h=Hull()
    # All stretchable elements are drawn along X. Cylinders with fixed
    # radii stay independent of the motion of a neighbouring link.
    def tube(a,b,r,c):h.barrel(((a+b)*.5,0,0),b-a,r,c,sides=10)
    if j==0:tube(-.5,.5,1.28,ink)
    elif j==1:
        tube(-1.78,1.78,2.54,brass)
        tube(1.52,2.20,1.97,ink)
        tube(2.08,2.38,1.07,blue)
    elif j==2:
        tube(-.5,.5,1.64,ink)
        tube(-.11,.27,1.71,silver)
        tube(.3,.44,1.85,blue)
    elif j==3:
        tube(-1.96,1.96,2.14,ink)
        tube(1.65,2.28,1.31,brass)
    elif j==4:
        tube(-.5,.5,1.19,silver)
        tube(.25,.50,1.66,brass)
    elif j==5:
        tube(-3.46,3.46,1.78,grip)
        tube(2.915,3.785,2.04,brass)
    else:raise ValueError(j)
    return h.data()

def hardware():
    return [(geometry(i),f'{label}_{side}') for side in ('L','R')
            for i,label in enumerate(('Pin','Socket','Cylinder','Knuckle','Rod','Stirrup'))]

def mounts(p):
    feet=(touch(p)-p.weapon)@p.weaponR/p.weaponS
    parts=[]
    direction=np.array([1.,0.,0.])
    for s,foot in zip((-1,1),feet):
        stud,pivot,bend=points(p.weaponId,s,foot)
        for step,(a,b) in enumerate(((stud,pivot),(pivot,bend),(bend,foot))):
            length=np.linalg.norm(b-a)
            orientation=axis(direction,b-a) if length>1.e-6 else I
            parts.append((geometry(2*step),p.weapon+p.weaponR@((a+b)*(.5*p.weaponS)),
                          p.weaponR@orientation,p.weaponS*np.array([max(length,.01),1.,1.])))
            parts.append((geometry(2*step+1),p.weapon+p.weaponR@b*p.weaponS,
                          p.weaponR@rz(s*np.pi/2.),np.full(3,p.weaponS)))
    return parts
