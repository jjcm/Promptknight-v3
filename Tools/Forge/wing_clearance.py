"""Find where a folded, short wing disappears inside a wide chest.

Only move a free wing on ordinary standing and walking clips. The swing
uses the existing shoulder joint, no elbow or wrist retarget, and retains
all filmed time samples. A camera hold never goes through this solve.
"""
import numpy as np
from scipy.ndimage import gaussian_filter, gaussian_filter1d, maximum_filter, map_coordinates
from scipy.spatial.transform import Rotation

MOVES=frozenset('idle walk left right reverse turn start stop crouch_walk run sprint'.split())


def envelope(a):
    """Symmetric lateral reach, in a grid of chest-local X and Z samples."""
    import wing_cover
    if wing_cover.anchors(a) is None:return
    m=a.surface()
    core=[a.index[k] for k in ('pelvis','waist','chest')]
    selected=(np.isin(m['joints'],core)*m['weights']).sum(1)>.8
    v=m['v'][selected]/a.h
    if len(v)<500:return
    # A symmetric allowance from the narrower side avoids overcorrecting
    # for an accessory. Never use the wing tips to measure the torso.
    grid=[]
    for sign in (-1.,1.):
        x,y,z=v[sign*v[:,1]>0].T
        ok=(abs(x)<.4)&(z>.14)&(z<.75)&(abs(y)<.36)
        if ok.sum()<160:return
        coords=np.rint(96*np.array([x[ok]+.5,z[ok]])).astype(int)
        span=np.zeros((97,97))
        np.maximum.at(span,tuple(coords),abs(y[ok]))
        grid.append(maximum_filter(span,size=7))
    radii=gaussian_filter(np.minimum(*grid),1.35)
    if not .2<radii.max()<.35:return
    return radii


def space(a,point,grid):
    x,_,z=(point/a.h).T
    edge=map_coordinates(grid,[96*(x+.5),96*z],order=1)
    return np.where(edge>.135,edge+.033,0.)*a.h


def relax(a,p,r,hz,loop,grid):
    """Find the first clear point on a short arc, then smooth the motion."""
    from wing_cover import unit
    center=a.index['chest']
    p=p.copy()
    r=r.copy()
    report={}
    for suffix,sign in (('L',-1.),('R',1.)):
        shoulder,wrist,tip=[a.index[n+suffix] for n in ('shoulder','wrist','palm')]
        axis=r[:,center]
        chest=p[:,center]
        pivot=p[:,shoulder]
        lateral=sign*axis[:,:,1]
        reach=p[:,tip]-pivot
        normal=np.cross(reach,lateral)
        usable=(np.linalg.norm(normal,axis=1)>.095*a.h)&((reach*axis[:,:,2]).sum(1)<-.07*a.h)
        normal=unit(normal)
        radius=unit(reach)
        # Travel along the great circle from the tip to the outside.
        def clearance(turn):
            block=[]
            for end in (wrist,tip):
                new=pivot+(turn@(p[:,end]-pivot)[:,:,None])[:,:,0]
                rel=a.p[center]+(axis.swapaxes(1,2)@(new-chest)[:,:,None])[:,:,0]
                block.append(sign*rel[:,1]-space(a,rel,grid))
            return np.minimum(*block)
        width=np.zeros(len(p))
        low=clearance(np.eye(3))
        flagged=usable&(low<-.018*a.h)
        if flagged.mean()<.09:continue
        # Test the original and several subsets of the available travel.
        limit=np.minimum(np.deg2rad(38.),np.arccos(np.clip(np.sum(lateral*radius,axis=1),-1.,1.)))
        best=low.copy()
        for i in range(1,22):
            now=limit*(i/21.)
            result=clearance(Rotation.from_rotvec(normal*now[:,None]).as_matrix())
            take=usable&(best<0.)&(result>best)
            width[take]=now[take]
            best[take]=result[take]
        region='wrap' if loop else 'nearest'
        width=gaussian_filter1d(width,.082*hz,mode=region)
        swing=gaussian_filter1d(normal*width[:,None],.04*hz,axis=0,mode=region)
        velocity=np.diff(swing if not loop else np.vstack((swing,swing[0])),axis=0)
        if np.max(np.linalg.norm(velocity,axis=1))*hz>5.:continue
        delta=Rotation.from_rotvec(swing).as_matrix()
        relief=clearance(delta)
        # Losing positive clearance is harmless. Bound any extra
        # intersection below 1.2 percent of the actor's height.
        gain=np.minimum(relief,0.)-np.minimum(low,0.)
        if np.median(gain[flagged])<.019*a.h or gain.min()<-.012*a.h:continue
        chain={shoulder}
        for j,parent in enumerate(a.parent):
            if parent in chain:chain.add(j)
        for j in sorted(chain):
            r[:,j]=delta@r[:,j]
            if j!=shoulder:
                parent=a.parent[j]
                p[:,j]=p[:,parent]+r[:,parent]@a.rel[j]
        report[suffix]=dict(frames=len(p),before=int(sum(low<-.028*a.h)),after=int(sum(relief<-.028*a.h)),
            median_gain_cm=round(float(np.median(gain[flagged])),3),
            max_angle=round(float(np.rad2deg(np.max(np.linalg.norm(swing,axis=1)))),2))
    return p,r,report


def apply(clip):
    if (clip.gun>=0 or clip.name not in MOVES or 'wing_lift' in clip.meta or
            len(clip.poses)<4 or clip.duration<=0):return
    a=clip.actor
    if not getattr(a,'aux',{}).get('torso',{}).get('wing_mount'):return
    if a.kind!='biped' or 'chest' not in a.index:return
    if not hasattr(a,'_wing_envelope'):a._wing_envelope=envelope(a)
    if a._wing_envelope is None:return
    hz=(len(clip.poses)-int(not clip.loop))/clip.duration
    if not 10<=hz<=240:return
    old_p,old_r=clip.matrices()
    p,r,report=relax(a,old_p,old_r,hz,clip.loop,a._wing_envelope)
    if not report:return
    # A prettier silhouette must not exchange an occlusion for a seam
    # or an excessive deformation. Compare the very same surface edges.
    import inspect_motion as review
    from production_quality import EDGE_MIN,EDGE_MAX
    if not hasattr(a,'_wing_edges'):a._wing_edges=review.edge_sample(a)
    before=review.stretch(a,old_p,old_r,sample=a._wing_edges)
    after=review.stretch(a,p,r,sample=a._wing_edges)
    if not (after['p01']>=max(EDGE_MIN[0],before['p01']-.004) and
            after['p99']<=min(EDGE_MAX[0],before['p99']+.008)):
        return
    for frame,rotation in zip(clip.poses,r):
        frame.r=rotation
        frame.fk()
    clip.meta['wing_lift']=report
    return report
