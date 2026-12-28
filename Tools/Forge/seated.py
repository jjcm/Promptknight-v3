"""Settle a filmed backward fall on the underside of the actual character."""
import numpy as np
from pose import axis,ease
from timing import gaussian


def support(points,center,stiff,prior):
    """Regularized support plane below the centre of load.

    The highest plane beneath every vertex touching the shape is a small
    convex problem. Add the most exposed vertex for each candidate rather
    than building a convex hull of all the overlapping layers of clothing.
    """
    from scipy.optimize import minimize
    normal=np.r_[prior,1.]
    offset=points-center
    index=[]
    target=normal[:2].copy()
    def cost(x):
        delta=x[:2]-prior
        return .5*stiff*(delta@delta)+x[2],np.r_[stiff*delta,1.]
    for _ in range(16):
        gap=offset@np.r_[target,1.]
        low=int(np.argmin(gap))
        if low in index:break
        index.append(low)
        active=offset[index]
        coef=np.column_stack((active[:,:2],np.ones(len(index))))
        def dist(x):return coef@x+active[:,2]
        guess=np.r_[target,-gap[low]]
        result=minimize(cost,guess,jac=True,method='SLSQP',
            constraints={'type':'ineq','fun':dist,'jac':lambda x:coef},
            options=dict(ftol=1.e-8,maxiter=48))
        if not np.isfinite(result.x).all() or dist(result.x).min()<-.02:break
        target=result.x[:2]
    size=np.linalg.norm(target)
    return target*(min(1.,.421/max(size,.0001)))


def settle(clip):
    a=clip.actor
    if a.kind!='biped' or clip.name!='down' or clip.loop or clip.gun>=0:return
    if clip.meta.get('foot_roll')!='free' or clip.meta.get('seated'):return
    p,r=clip.matrices()
    n=len(r)
    if n<12:return
    hz=(n-1)/clip.duration
    # Only adjust a descent that ends with the hips near the stage.
    # Prevent a held lunge or midair hit from being fitted as a seat.
    if np.median(p[-9:,0,2])>.295*a.h:return
    tags=['pelvis','waist','chest','head']+[k+s for k in ['elbow','wrist','knee','ankle'] for s in 'RL']
    mass=np.array([12,11,12,8,5,5,1,1,10,10,12,12])
    center=np.average(p[:,[a.index[k] for k in tags]],axis=1,weights=mass)
    load=np.median(p[-9:,0,2])
    under=np.flatnonzero(p[:,0,2]<load+.047*a.h)
    if not len(under):return
    # Support belongs to the boots until the pelvis meets the ground.
    # Let the turn develop through the final part of the descent.
    t=(np.arange(n)-under[0])/hz
    blend=ease((t+.034)/.193)
    if blend[-1]<.3:return
    normals=np.zeros((n,2))
    scans={}
    floor=np.zeros(n)
    from inspect_motion import vertices
    m=a.surface()
    ix=np.arange(len(m['v']))
    for i in np.flatnonzero(blend>.0001):
        cloud=vertices(a,p[i:i+1],r[i:i+1],ix)[0]
        floor[i]=cloud[:,2].min()
        low=cloud[cloud[:,2]<floor[i]+.28*a.h]
        # Downsample in narrow vertical columns for the angle search.
        # The final height is checked against every vertex after rotation.
        ids=(low[:,:2]//(.0056*a.h)).astype('i')
        cols=np.unique(ids[:,0]*4096+ids[:,1],return_inverse=True)[1].ravel()
        minima=np.full(cols.max()+1,np.inf)
        np.minimum.at(minima,cols,low[:,2])
        low=low[low[:,2]<=minima[cols]]
        scans[i]=low
        normals[i]=support(low,center[i],.184*a.h,np.zeros(2))
    if not scans:return
    first=min(scans)
    normals[:first]=normals[first]
    avg=gaussian(normals,.078*hz)
    for i,points in scans.items():
        normals[i]=support(points,center[i],.594*a.h,avg[i]*.83)
    normals[:first]=normals[first]
    final=gaussian(gaussian(normals,.059*hz)*blend[:,None],.042*hz)
    for i,frame in enumerate(clip.poses):
        origin=np.r_[center[i,:2],floor[i]]
        turn=axis(np.r_[final[i],1.],np.array([0.,0.,1.]))
        frame.p=(p[i]-origin)@turn.T+origin
        frame.r=turn@r[i]
    clip.meta['seated']=dict(peak_tilt=round(float(np.degrees(np.arctan(np.linalg.norm(final,axis=1))).max()),3))
