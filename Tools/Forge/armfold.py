"""Fit the grasping arm into the space in front of a radial body.

A flat circular arc can fold directly back through the web if the contact is
almost above the arm base. At 180 degrees the transported sucker row then
has no defined roll. Give each link a preferred tangent around the outside
of the mantle, and solve for a single direction bias which puts the tip
exactly on the measured contact. No change to segment lengths or prop poses.
"""
import numpy as np

# Tangents in character space, sampled between the central web and the
# grasp. Outward low by the web, up on the outside, then in to the grip.
# The two end links are controlled by the physical contact fit.
CURL=np.array([[.74,.70,-.06],[.16,1.,.18],[-.68,.69,.43],
               [-.55,-.70,.41],[.12,-.95,.27],[.63,-.87,-.05]])
CURL/=np.linalg.norm(CURL,axis=1)[:,None]
IDENTITY=np.eye(3)

def chain(lengths, target, observed, shoulder, height, side=1):
    """Use six preferred tangents and keep the measured grip endpoint."""
    distance=np.linalg.norm(target)
    # Preserve the lateral sweep of the filmed elbow about the chord.
    # More influence at the middle, none at the calibrated grip.
    mid=observed[3]-(observed[1]*.57+observed[7]*.43)
    direction=target/max(distance,1.e-6)
    across=mid-direction*(mid@direction)
    lateral=across/max(np.linalg.norm(across),height*.21)
    base=CURL*np.array([1.,side,1.])
    d=base+np.array([.04,.11,.07,-.07,-.11,-.04])[:,None]*lateral
    # The first link is near the stage. Resist displacements there and
    # ask the upper arm to take up the remaining clearance.
    d*=np.array([1.31,1.11,1.,1.,1.06,1.18])[:,None]
    z=np.clip((.12*height-shoulder[2])/max(1.,lengths[0]),-.28,.41)
    d[:,2]+=np.array([.97,.52,.02,-.31,-.43,-.55])*z
    return close(d,lengths,target)

def close(d,lengths,target):
    """Project small changes onto each link's tangent plane.

    Use transverse components of a shared update. Solve the resulting
    3 by 3 endpoint Jacobian and renormalise, preserving lengths even at
    high curvature. Regularisation handles nearly extended chains.
    """
    reach=lengths.sum()
    distance=np.linalg.norm(target)
    if distance>=reach-.00001:
        return lengths[:,None]*(target/max(distance,1e-6))
    stiffness=np.linalg.norm(d,axis=1)
    u=d/stiffness[:,None]
    inv=1./stiffness
    w=lengths*inv
    for _ in range(30):
        gap=target-lengths@u
        old=gap@gap
        if old<1.e-11:break
        h=IDENTITY*(w.sum()+.0000005)-(u.T*w)@u
        bias=np.linalg.solve(h,gap)
        du=(bias[None,:]-(u@bias)[:,None]*u)*inv[:,None]
        for _ in range(16):
            v=u+du
            v/=np.linalg.norm(v,axis=1)[:,None]
            remaining=target-lengths@v
            if remaining@remaining<old:break
            du*=.5
        u=v
    return lengths[:,None]*u
