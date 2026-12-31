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


def offset(cloud,scale,limit):
    """Choose one rigid displacement in the plane perpendicular to the shaft.

    The cloud is the actual deformed end of a tentacle, in hammer space
    at every sample. Keep low-weight influences from neighbouring links.
    The search is an estimate only. Rebuild both chains and check the full
    mesh afterwards, since the entry angle also changes when a pin moves.
    """
    if not .28<=scale<=2.75 or not 0<limit<=5.5:return None
    if cloud.ndim!=3 or not cloud.size or cloud.shape[-1]!=3 or not np.isfinite(cloud).all():return None
    # Only points close to the metal can help. The ends of the shaft still
    # participate. One very long tip must not score a hit past the end cap.
    x,y,z=cloud.transpose(2,0,1)
    cap=np.maximum(-13.-z,z-55.)
    near=((x*x+y*y<=(2.62+limit+.55/scale)**2)&(cap<=.55/scale)).any(axis=0)
    if not near.any():return None
    x,y,cap=(np.ascontiguousarray(v[:,near]) for v in (x,y,cap))
    def trial(dx,dy):
        shift=np.hypot(dx,dy)
        if shift>limit:return None
        gap=np.maximum(np.sqrt((x+dx)**2+(y+dy)**2)-2.62,cap)*scale
        low=gap.min(axis=1)
        if low.min()<-.96 or low.max()>.16:return None
        # Prefer a patch of contact to a single point. Avoid large changes
        # for a marginal improvement at one phase of the stroke.
        width=(gap<.42).sum(axis=1).min()
        if width<2:return None
        cost=np.max(abs(low+.30))+.14*np.mean(abs(low+.30))+.037*shift+.16/width
        return (cost,dx,dy)
    best=None
    for step,span in ((.5,11),(.1,4)):
        cx,cy=(0.,0.) if best is None else best[1:]
        for i in range(-span,span+1):
            for j in range(-span,span+1):
                item=trial(cx+i*step,cy+j*step)
                if item is not None and (best is None or item<best):best=item
        if best is None:return None
    return np.array([best[1],best[2],0.])*scale


def propose(tracks,arms,sampler):
    """Return fixed hammer-relative seats for just the failing curls."""
    first=tracks[0][0]
    a=first.a
    scale=first.weaponS
    m=a.surface()
    ids=m['joints']
    weights=m['weights']
    part=ids[np.arange(len(ids)),weights.argmax(1)]
    adjusted={}
    for i,sign in zip(a.aux['gripArms'],(1,-1)):
        if i not in arms:continue
        keys=[a.index[f't{i}_{k}'] for k in range(6,10)]
        rows=np.flatnonzero(np.isin(part,keys))
        if len(rows)<2:return None
        # Cap the cost of estimating an offset on a very dense surface.
        # Both subsequent contact audits use the full grip.
        if len(rows)>4096:rows=rows[np.linspace(0,len(rows)-1,4096,dtype=int)]
        skin=sampler(ids[rows],weights[rows],m['v'][rows],a.p)
        xyz=np.stack([(skin(p)-p.weapon)@p.weaponR/scale for track in tracks for p in track])
        delta=offset(xyz,scale,min(5.5,.047*a.h/scale))
        if delta is None or np.linalg.norm(delta)<1.e-5:return None
        # Reuse the measured rotations. Recomputing the distal bend at the
        # new radius would curl the tip right back through the cylinder.
        pin,primary,tip=wrap_slot(a,i,sign,scale,first.weaponR.T@first.rot(f't{i}_6'))
        adjusted[i]=(pin+delta,primary,tip,delta)
    return adjusted if adjusted and set(adjusted)==arms else None


def packed_contacts(a,packet,sampler):
    """Measure the real MAL2 rotations with the game's byte skin weights."""
    import hammer_seat,influences
    from types import SimpleNamespace
    m=a.surface()
    w=influences.quantize(a)/255.
    ids=m['joints']
    part=ids[np.arange(len(ids)),w.argmax(1)]
    surf=hammer_seat.Surface(a.names,a.parent,a.p.astype('<f4'),m['v'],ids,w)
    clip=hammer_seat.Motion(surf,packet)
    pos,rot,centers,turn=clip.pose()
    out=[]
    for arm in a.aux['gripArms']:
        sel=np.isin(part,[a.index[f't{arm}_{j}'] for j in range(6,10)])
        if not sel.any():return []
        skin=sampler(ids[sel],w[sel],m['v'][sel],surf.rest)
        nearest=[]
        deep=[]
        for p,r,center,t in zip(pos,rot,centers,turn):
            q=skin(SimpleNamespace(p=p,r=r))
            x,y,z=((q-center)@t/clip.scale).T
            d=np.maximum(np.hypot(x,y)-2.62,np.maximum(-13.-z,z-55.))*clip.scale
            nearest.append(float(d.min()))
            deep.append(float((d< -1.).mean()))
        out.append(dict(arm=int(arm),nearest=min(nearest),farthest=max(nearest),deep=max(deep)))
    return out
