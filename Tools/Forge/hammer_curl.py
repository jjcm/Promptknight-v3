"""One steady, two-handed grip fitted to an individual radial skin on Sabin."""
import numpy as np

import grip
import pose
from pose import unit


def wrap_slot(a,i,sign,scale,incoming=None):
    # Shape each grasp around the cylinder. A bent end must meet the brass
    # tangentially. Curling it through the shaft would erase the sucker row.
    key=(i,round(float(scale),4),incoming is not None)
    cache=a.__dict__.setdefault('_hammer',{})
    if key in cache:return cache[key]
    names=[f't{i}_{k}' for k in range(10)]
    mesh=a.surface()
    w=mesh['weights']
    part=mesh['joints'][np.arange(len(w)),w.argmax(1)]
    width=[]
    for k in [6,7,8]:
        at=names[k]
        pts=mesh['v'][part==a.index[at]]-a.at(at)
        along=unit(a.bone(names[k+1]))
        distances=pts@along
        radius=np.linalg.norm(pts-distances[:,None]*along,axis=1)
        width.append(float(np.median(radius)) if len(radius) else a.h*.029)
    thick=np.clip(.63*width[1]+.37*width[2],.017*a.h,.051*a.h)
    c=2.62*scale
    first,second=(a.length(names[k])for k in (8,9))
    span=max(1.,first+second)
    slope=np.clip(10.*scale/span,.22,.65)
    horizontal=np.sqrt(1.-slope*slope)
    radius=max(c+.88*thick, np.hypot(c+.7*thick,.5*second*horizontal))
    entry=max(7.40*scale,c+1.34*width[1],radius-.92*scale)
    # Choose the entry before placing the rest of the arm. Its centre
    # cannot be inferred from tip length alone on a tapered or forked tip.
    placing=incoming is None
    if not placing:
        entry=abs(wrap_slot(a,i,sign,scale)[0][1])
    r=np.array([0.,sign*entry,(-5.4 if sign>0 else 11.4)*scale])
    # The last two joints inherit one distal rotation. Factor the LBS into
    # just two weighted offsets once per arm and evaluate the contact patch
    # against the actual brass cylinder, including the ends.
    ids=mesh['joints']
    u=(w*(ids==a.index[names[7]])).sum(1)
    v=(w*np.isin(ids,[a.index[names[8]],a.index[names[9]]])).sum(1)
    fore=(w*(ids==a.index[names[6]])).sum(1)
    valid=((u+v+fore)>.998) & (u+v>.02)
    uv=np.maximum(1.e-6,u[valid]+v[valid]+fore[valid])[:,None]
    distal=(mesh['v'][valid]-a.at(names[8]))*v[valid,None]/uv
    base=mesh['v'][valid]-a.at(names[7])-distal
    sleeve=(mesh['v'][valid]-a.at(names[7]))*fore[valid,None]/uv
    base-=sleeve
    pre,_=grip.wrap_frame(a,i,sign)
    sleeve=sleeve@(pre if placing else incoming).T
    def fit(delta,tilt,at=entry):
        pin=r.copy()
        pin[1]=sign*at
        reach=max(c+.35*scale,radius+delta*scale)
        # Transport orientation from the measured resting curl. Hold this
        # frame rigid relative to the haft through wind-up and both hits.
        prev=pre
        angle=0.
        radial=at
        seg=[]
        pitch=slope+tilt
        for k,ell in ((8,first),(9,second)):
            planar=ell*np.sqrt(1.-pitch*pitch)
            next_radius=np.clip(reach,radial-planar*.75,radial+planar*.5)
            next_radius=max(next_radius,planar-radial+.05*scale)
            cosine=np.clip((radial**2+next_radius**2-planar**2)/(2.*radial*next_radius),-.9999,.9999)
            t=angle+np.arccos(cosine)
            d=sign*np.array([next_radius*np.sin(t)-radial*np.sin(angle),
                             next_radius*np.cos(t)-radial*np.cos(angle),0.])
            d[2]=ell*pitch
            prev=pose.axis(prev@a.bone(names[k]),d)@prev
            seg.append(prev)
            angle=t
            radial=next_radius
        score=.015*abs(delta)+.32*abs(tilt)
        nearest=np.inf
        if len(base):
            x,y,z=((base@seg[0].T+distal@seg[1].T+sleeve+pin)/scale).T
            gap=np.maximum(np.hypot(x,y)-2.62,np.maximum(-13.-z,z-55.))
            score+=abs(gap.min()+.16)+.12*max(0.,np.sort(gap)[min(len(gap)-1,3)]-.2)
            nearest=gap.min()*scale
        return score,(pin,*seg),nearest
    best=min((fit(dx,dz) for dz in (0.,-.12,.12)
              for dx in np.linspace(-3.,3.,41)),key=lambda x:x[0])
    if len(base) and not -.75<=best[2]<=.25:
        # Long terminal segments can force the last bend away from the
        # wood. Test entry radii using deformed vertices before committing
        # to a reach, then refine at the real orientation in the next call.
        def variants():
            first=max(c+1.5*scale,entry-6.*scale)
            positions=np.linspace(entry,first,9) if placing else [entry]
            for at in positions:
                for dz in (0.,-.12,.12,.26,-.26,.31,-.31):
                    for dx in np.linspace(min(-3.,(c-radius)/scale),3.,54):
                        score,pose_data,nearest=fit(dx,dz,at)
                        yield score+.022*abs(entry-at)/scale,pose_data,nearest
        best=min(best,min(variants(),key=lambda x:x[0]),key=lambda x:x[0])
    cache[key]=(best[1][0],None,None) if placing else best[1]
    return cache[key]
