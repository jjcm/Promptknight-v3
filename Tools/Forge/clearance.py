"""Conservative face / prop separation measured on the actual skinned head.
Use support planes rather than relabelling a grip when a stock hits a cheek.
"""
import numpy as np
from functools import lru_cache
from pose import mix,ease,axis,unit,rx,ry,rz,blendrot,I,MUZZLES

@lru_cache(None)
def boxes(g):
    stock=[0,17,28,30,32][g]
    tip=MUZZLES[g,0]
    # Receiver, shoulder stock, barrel and optic. Same proxy as the runtime.
    bounds=[[-6,18,4,2,13.55 if not g else 16.4]]
    if g:
        bounds+=[[-stock-2.1,0,3.7,-1,12.6],[17,tip,4.3,4,14]]
        bounds.append([-18,21,5.15,16,26.1] if g==4 else [-2.4,2.4,3.24,16,20.9])
    low=np.array([[x,-y,z] for x,_,y,z,_ in bounds])
    high=np.array([[x,y,z] for _,x,y,_,z in bounds])
    return (high+low)*.5,(high-low)*.5

@lru_cache(None)
def normals(kind):
    if kind in ('quadruped','hover','serpent'):axes=[[0.,1.,z] for z in [-.78,-.37,0.,.42]]
    elif kind=='crawler':axes=[[0.,0.,1.],[-.20,0.,1.],[-.41,0.,1.]]
    elif kind=='ray':axes=[[0.,0.,-1.],[-.28,0.,-1.]]
    else:
        axes=[[np.cos(a),np.sin(a),z] for a in np.linspace(0.,np.pi*.5,7) for z in [-.92,-.42,0.,.37]]
        axes.append([0,0,-1.])
    return np.stack([unit(np.array(n)) for n in axes])

def face(a):
    if not hasattr(a,'face_pts'):
        m=a.surface()
        v=m['v'][(m['joints'][:,0]==a.index['head'])&(m['weights'][:,0]>.42)]-a.at('head')
        if a.kind not in ('quadruped','crawler'):v=v[v[:,0]>-.112*a.h]
        from scipy.spatial import ConvexHull
        if len(v)>12:v=v[ConvexHull(v).vertices]
        a.face_pts=v
    return a.face_pts

def gap(p,g,pos,R,s):
    v=face(p.a)
    if not len(v):return 100.
    verts=((p.at('head')-pos)@R+v@(p.rot('head').T@R))/s
    center,ext=boxes(g)
    d=np.abs(verts[:,None]-center[None])-ext[None]
    return float(d.max(2).min()*s)

def adjust(p,g,pos,R,s):
    a=p.a
    v=face(a)
    if not len(v):return pos
    center,ext=boxes(g)
    N=normals(a.kind)
    if 'sockets' in a.aux.get('claws',{}):
        N=np.array([[1.,y,z]for y in (0.,-.38,.38)for z in (0.,-.5,.45)])
        N=(N/np.linalg.norm(N,axis=1,keepdims=True))@p.r[0].T
    def separation(n):
        outer=np.max(v@(p.rot('head').T@n.T),axis=0)
        u=n@R
        inner=np.min(u@center.T-np.abs(u)@ext.T,axis=-1)
        return n@(pos-p.at('head'))+s*inner-outer
    margin=2.66 if a.kind=='biped' else 2.1 if a.kind=='radial' else 1.8
    distance=separation(N)
    if distance.max()>margin+1:return pos
    direction=unit(np.exp(1.23*(distance-distance.max()))@N)
    shift=np.clip(margin-separation(direction[None])[0],0,20.)
    return pos+shift*direction

def protract(p,shoulder,goal,radius):
    from pose import case_hinge,forward_mount
    if forward_mount(p.a):
        return case_hinge(p,shoulder[-1])
    clavicle='clavicle'+shoulder[-1]
    arm=p.pos(shoulder)
    rest=arm-p.at(clavicle)
    reach=goal-arm
    excess=np.linalg.norm(reach)-radius
    if excess>-9.:
        distance=1.45*np.logaddexp(0.,(excess+1.1)/1.45)
        angle=.70*np.tanh(1.61*distance/(.70*np.linalg.norm(rest)))
        full=np.arccos(np.clip(unit(rest)@unit(reach),-1.,1.))
        rotate=blendrot(I,axis(rest,reach),min(.73,angle/max(.001,full)))
        p.point(clavicle,rotate@p.rot(clavicle))
    return p.pos(shoulder).copy()

def lean(p,g,center,R,s):
    d=gap(p,g,center,R,s)
    amount=1.-ease((d-.24)/2.81)
    if amount>.001:
        rock=ry(-.19*amount)@rx(.093*amount)
        p.point('neck',rock@p.rot('neck'))
        p.point('head',blendrot(I,rock,.51)@p.rot('head'))
