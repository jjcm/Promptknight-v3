"""Support a soft mantle in a turn and clear the stock from the arm ring."""
from functools import lru_cache
from scipy.spatial import ConvexHull
from pose import unit
import numpy as np
from scipy.ndimage import gaussian_filter1d
from timing import vectors,matrices


@lru_cache(None)
def carrier(g):
    import arsenal
    xyz=arsenal.weapon(g)['v']
    return xyz[ConvexHull(xyz).vertices]

@lru_cache(None)
def planes():
    return np.array([unit(np.array([np.cos(a),np.sin(a),z]))
                     for a in np.linspace(-.56,1.51,12) for z in (-.71,-.36,0.,.29,.72)])

def sites(actor):
    if hasattr(actor,'mantle_sites'):return actor.mantle_sites
    m=actor.surface()
    v=m['v']
    pts=[]
    axes=planes()
    joints=m['joints']
    waist,pelvis=actor.index['waist'],actor.index['pelvis']
    web=(m['weights']*np.isin(joints,[waist,pelvis])).sum(1)
    # Travel of the head and neighbouring arms can expose vertices that
    # are interior to the bind-pose hull. Keep separate supports for skin
    # influenced by different bones at the edge of the web.
    use=(v[:,0]>-.13*actor.h)&(web>=.20)
    influence=np.where(web>.95,-1,np.where(joints[:,0]==waist,joints[:,1],joints[:,0]))
    for link in np.unique(influence[use]):
        ids=np.flatnonzero(use&(influence==link))
        sel=(v[ids]@axes.T).argmax(axis=0)
        pts.extend(ids[sel])
    actor.mantle_sites=np.unique(pts).astype(int)
    return actor.mantle_sites

def avoid(clip,original,goal,margin=2.16):
    from inspect_motion import vertices
    import feet
    a=clip.actor
    ids=sites(a)
    if not len(ids):return goal
    p,r=original
    points=vertices(a,p,r,ids)
    shape=carrier(clip.gun)
    plane=planes()
    axis=unit(np.array([.84,.54,.085]))
    basis=np.maximum(plane@axis,.19)
    distance=[]
    for j,frame in enumerate(clip.poses):
        shroud=(points[j]-goal[j])@plane.T
        gun=shape@(frame.weaponR.T@plane.T)
        need=(shroud.max(0)+margin-frame.weaponS*gun.min(0))/basis
        distance.append(np.clip(need.min(),0.,26.))
    rise=-feet.smoother_min(-np.array(distance),1.89,clip.loop)
    clip.meta['body_travel_cm']=[round(float(i),3) for i in np.percentile(rise,[5,50,100])]
    return goal+rise[:,None]*axis


def cushion(points,limit,knee=.53):
    """Map the outer part of an ellipsoid smoothly onto its boundary."""
    radius=np.linalg.norm(points/np.radians(limit),axis=1,keepdims=True)
    excess=np.maximum(0.,radius-knee)
    safe=knee+(1.-knee)*np.tanh(excess/(1.-knee))
    return points*np.minimum(1.,safe/np.maximum(1.e-9,radius))


def lean(clip):
    """Constrain the tilt of the head with respect to the support web.

    The two cameras can assign a large turn to the spherical mantle without
    appreciable change in silhouette. A cornea at its lower front makes
    this especially visible. Keep the measured beat of the nod and the
    body translation. Remove excess local twist and share the bend with
    the waist so the flexible neck never acts like a hinge below the eyes.
    """
    a=clip.actor
    if a.kind!='radial' or 'mantle' in clip.meta:return
    if not clip.poses:return
    root=a.index['pelvis']
    waist=a.index['waist']
    eye=a.index['head']
    assert a.parent[eye]==waist and a.parent[waist]==root
    base,middle,cap=np.swapaxes(np.stack([p.r[[root,waist,eye]] for p in clip.poses]),0,1)
    inv=base.swapaxes(-1,-2)
    head=vectors(inv@cap)
    hinge=vectors(inv@middle)
    low=np.clip(-a.aux.get('sightline',{}).get('offset',[0.]*3)[2]/.19,0.,1.)
    turn=clip.name=='turn'
    lunge=clip.name in ('down','win','hit','roll')
    quiet=clip.name in ('idle','crouch')
    roll=26. if lunge else 17. if quiet else 21.
    pitch=29. if lunge else 17. if quiet else 23.
    yaw=45. if turn else 39. if lunge else 31.
    limit=np.array([roll,pitch,yaw])*(1.-np.array([.20,.29,.18])*low)
    # Retain play between the two levels. Only the component that bends
    # back against the total rotation can put a sharp fold in the neck.
    cap_goal=cushion(head,limit)
    support=cushion(hinge-.49*head,limit*.37)
    waist_goal=support+.49*cap_goal
    sigma=max(.32,min(2.,len(head)/max(.15,clip.duration)*.016))
    def follow(original,goal):
        delta=gaussian_filter1d(goal-original,sigma,axis=0,mode='wrap' if clip.loop else 'nearest')
        return base@matrices(original+delta)
    hi=follow(head,cap_goal)
    lo=follow(hinge,waist_goal)
    for i,p in enumerate(clip.poses):
        p.r[waist],p.r[eye]=lo[i],hi[i]
        p.p[eye]=p.p[waist]+lo[i]@a.rel[eye]
    def peak(rot):
        return round(float(np.degrees(np.linalg.norm(rot,axis=-1)).max()),3)
    clip.meta['mantle']=dict(before_deg=peak(head),after_deg=peak(vectors(inv@hi)),
                             tilt_budget_deg=limit.round(2).tolist())
