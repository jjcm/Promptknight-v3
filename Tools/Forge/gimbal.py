"""A bounded secondary tilt for a back-mounted mallet on a crawler.

Local +Z follows the handle, the barrel runs along X. A pure rotation
about X can drag the rim against a tall head or a feeler. When that arc
fails, test one continuous diagonal tilt without changing the pivot or
the recorded impact time. Keep the independent skin and floor audit.
"""
import numpy as np
from scipy.spatial.transform import Rotation

LIMIT=.185
MARGIN_CM=1.65
HALF=21.
ARM=65.
RADIUS=12.4

def clearance(v):
    """Conservative gap to the entire capped head, in the weapon's frame."""
    return np.maximum(np.abs(v[:,0])-HALF,np.hypot(v[:,1],v[:,2]-ARM)-RADIUS)

def nearby(v,scale):
    # If a point can ever enter the expanded barrel, it can't start
    # further away than the tip of that volume travels at maximum tilt.
    extra=MARGIN_CM/scale
    bound=extra+2.*np.sin(.5*LIMIT)*np.hypot(HALF+extra,ARM+RADIUS+extra)
    mask=(np.abs(v[:,0])<=HALF+bound)&(np.abs(v[:,1])<=RADIUS+bound)&(np.abs(v[:,2]-ARM)<=RADIUS+bound)
    return v[mask]

def diagonal(frames,scale):
    """Return a local rotation for each pose or None if no safe arc fits."""
    margin=MARGIN_CM/scale
    relevant=[(i,pts,float(clearance(pts).min())) for i,pts in enumerate(frames) if len(pts)]
    relevant.sort(key=lambda sample:sample[2])
    tight=[i for i,pts,gap in relevant if gap<margin]
    if not tight or 0 in tight or len(frames)-1 in tight:return None
    # Sustain the smallest useful tilt through the closest approach and
    # taper it in and out. A single axis avoids flipping sides mid-swing.
    i=np.arange(len(frames))
    lo,hi=min(tight),max(tight)
    if min(lo,len(i)-1-hi)<7:return None
    phase=1.+np.minimum((i-lo)/min(lo,11),(hi-i)/min(len(i)-1-hi,11))
    rise=np.clip(phase,0.,1.)
    gain=rise*rise*(3.-2.*rise)
    directions=np.deg2rad(np.arange(0,360,15))
    axes=np.stack((np.cos(directions),np.sin(directions),np.zeros_like(directions)),axis=1)
    # Try smaller arcs first. At equal angles prefer more space between
    # shell and rim. Every candidate is checked at all affected samples.
    for angle in (.035,.055,.075,.095,.115,.135,.155,.17,LIMIT):
        best=None
        score=margin
        for axis in axes:
            turns=Rotation.from_rotvec((gain*angle)[:,None]*axis).as_matrix()
            gap=np.inf
            for j,pts,_ in relevant:
                if gain[j]==0.:continue
                gap=min(gap,float(clearance(pts@turns[j]).min()))
                if gap<score:break
            else:
                best,score=turns,gap
        if best is not None:return best
    return None
