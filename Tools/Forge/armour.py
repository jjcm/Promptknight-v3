"""Locate paired trim rings on massive mechanical shoulders.

A recessed ball is covered when the arm hangs naturally. The visible joint
follows the clavicle as the upper sleeve rotates around its own pivot.
"""
import numpy as np
from scipy.optimize import least_squares

def hinges(m,spec,d,h):
    if not any(k in spec.get('prompt','').lower() for k in ('robot','mech','automaton','android','armored','armoured')):return
    v=m['v']
    x,y,z=v.T
    uv=np.clip((m['uv']*len(m['tex'])).astype(int),0,len(m['tex'])-1)
    rgb=m['tex'][uv[:,1],uv[:,0]].astype(float)
    # Need a highlight band of actual albedo. Do not fit the bulb of a
    # sleeve or a specular highlight that only exists in the rendered view.
    shape=[]
    counts=[]
    for s in (-1,1):
        light=(np.ptp(rgb,axis=1)<54)&(rgb.min(1)>124)
        block=light&(abs(y-s*d['socket'])<h*.077)&(z>d['pit']+.025*h)&(z<d['cap']+.011*h)
        if block.sum()<60:return
        u=v[block]*[1,s,1]
        def residual(params):
            c=u-params[:3]
            along=c@np.array([params[3],1,-params[4]])/np.linalg.norm([params[3],1,params[4]])
            rad=np.linalg.norm(c,axis=1)
            return np.r_[along,(rad-params[5])*.87]
        solution=least_squares(residual,[0.,d['socket'],d['shoulder'],0.,.3,.078*h],loss='cauchy',f_scale=.009*h)
        ray=solution.x
        if not np.isfinite(ray).all() or abs(ray[3])>.165 or not (-.12<ray[4]<1.45):return
        if not .047*h<ray[5]<.129*h or abs(ray[2]-d['shoulder'])>.048*h:return
        if abs(ray[1]-d['socket'])>.037*h or abs(ray[0])>.054*h:return
        a,b=residual(ray).reshape(2,-1)
        inliers=(abs(a)<.021*h)&(abs(b)<.0175*h)
        if inliers.sum()<49 or inliers.mean()<.635:return
        angles=np.arctan2(*(u[inliers]-ray[:3])[:,[0,2]].T)
        if len(np.unique(np.floor((angles+np.pi)*6/np.pi)))<9:return
        shape.append(ray)
        counts.append(int(inliers.sum()))
    if np.any(np.ptp(shape,axis=0)>np.array([.019*h,.018*h,.023*h,.12,.18,.014*h])):return
    p=np.mean(shape,axis=0)
    d['shoulder']=float(p[2])
    d['socket']=float(p[1])
    d['hinges']=dict(front=float(p[0]),out=float(p[1]),up=float(p[2]),plane=p[3:5].tolist(),
                      radius=float(p[5]),observations=counts)
    return d['hinges']

def separate(points,h,amount=.314,width=.22):
    x,y,z=points.T
    dx,dz=h['plane']
    r=h['radius']
    plane=(abs(y)-h['out'])+(x-h['front'])*dx-(z-h['up'])*dz
    # Put the entire row of rivets on the rotating side. Use an inner
    # transition so the hidden folds take up the relative movement.
    t=(plane/r+amount)/width+.5
    t=np.clip(t,0.,1.)
    return t*t*(3.-2.*t)

def bearing(a,m,radius=.812,sink=.362,rows=24):
    """Seat polished gimbals inside the two calibrated sleeves.

    This is an extra rigid surface. It never replaces either moving sleeve.
    The profile of the brushed bands is in a separate narrow texture strip.
    """
    import trimesh,cv2
    hinge=a.aux.get('torso',{}).get('hinges')
    if not hinge:return m,0
    shape=trimesh.creation.icosphere(3,radius=1.)
    norm=np.asarray(shape.vertices)
    faces=np.asarray(shape.faces)[:,::-1]
    span=hinge['radius']
    dx,dz=hinge['plane']
    width=len(m['tex'])
    # White brass, gunmetal and a small recess. Dedicated gutters prevent
    # any wrap from unrelated charts when sampling distant mip levels.
    x=(np.arange(width)+.5)/width
    u=np.clip((x-.04)/.92,0,1)
    line=np.abs(((u+.055)/.205)%1.-.5)
    bevel=np.interp(line,[0.,.062,.11,.164,.25,.47,.5],[.33,.48,1.32,1.15,.87,.86,.86])
    body=np.array([68,83,98])[None]*bevel[:,None]
    brass=np.array([217,164,85])[None]*bevel[:,None]
    stripe=np.clip((.061-abs(u-.532))/.011,0.,1.)[:,None]
    bands=body+(brass-body)*stripe
    strip=np.tile(np.rint(bands).clip(0,255).astype('u1')[None],(rows,1,1))
    part=dict(m)
    base=cv2.resize(m['tex'],(width,width-rows),interpolation=cv2.INTER_AREA)
    part['tex']=np.vstack((base,strip))
    part['uv']=part['uv']*[1.,(width-rows)/width]
    for side,sign in [('R',1.),('L',-1.)]:
        axis=np.array([dx,sign,-dz])
        axis/=np.linalg.norm(axis)
        pivot=a.at('shoulder'+side)-axis*span*sink
        bone=a.index['shoulder'+side]
        tangent=np.cross(norm,axis)
        small=np.linalg.norm(tangent,axis=1)<.001
        tangent[small]=np.cross(norm[small],[1.,0,0])
        tangent/=np.linalg.norm(tangent,axis=1,keepdims=True)
        n=len(norm)
        xyz=pivot+norm*span*radius
        uv=np.column_stack([.50+.46*(norm@axis),1.-rows*.5/width+.26*(rows/width)*norm[:,0]])
        data=dict(v=xyz,n=norm,tan=np.column_stack([tangent,np.ones(n)]),uv=uv,
                  joints=np.tile([bone,0,0,0],(n,1)),weights=np.tile([1.,0,0,0],(n,1)),f=faces+len(part['v']))
        for field,val in data.items():part[field]=np.vstack([part[field],val.astype(part[field].dtype)])
    return part,rows

def hold(a,m,gain=.974):
    """Keep raised rivets on their own band after the strain solve.

    Treat the inside of the hinge as the blend region. Cast seams sharing
    positions use the same spatial mask, even when mapped to separate charts.
    """
    hinge=a.aux.get('torso',{}).get('hinges')
    if not hinge:return
    h=hinge
    dx,dz=h['plane']
    r=h['radius']
    x,y,z=np.round(m['v'],3).T
    plane=(np.abs(y)-h['out'])+(x-h['front'])*dx-(z-h['up'])*dz
    raw=np.column_stack((x-h['front'],np.abs(y)-h['out'],z-h['up']))
    band=np.linalg.norm(raw,axis=1)/r
    def smooth(t):
        t=np.clip(t,0.,1.)
        return t*t*(3.-2.*t)
    active=smooth((plane/r+.363)/.206)*smooth((1.57-band)/.28)*smooth((band-.61)/.146)
    for side,sign in [('R',1),('L',-1)]:
        i=a.index['shoulder'+side]
        indices=m['joints']
        w=m['weights']
        mask=indices==i
        strength=(w*mask).sum(1)
        bias=gain*smooth((strength-.457)/.295)*active*(sign*y>0)
        w[:]=w*(1.-bias[:,None])+mask*bias[:,None]
    assert abs(w.sum(1)-1.).max()<1.e-4
