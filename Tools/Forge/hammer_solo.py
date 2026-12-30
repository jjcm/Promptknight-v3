"""Single-hand Tidebreaker holds for broad bipeds.

The strike still comes from the actor's two cameras. Keep one point on the
haft fixed in the right palm and use the left arm as a counterweight.
"""
import numpy as np

from pose import axis, unit, rz
from scipy.spatial.transform import Rotation


def forward_depth(a):
    """Measure the front of the belly in units of shoulder-to-palm reach.

    Avoid using the bounding box. A tail, a cape and wide sleeves should
    not change the choice. Use the dressed, weighted mesh in the bind pose.
    """
    if a.kind!='biped':return 0.
    reach=sum(a.length(b+'R') for b in ('elbow','wrist','palm'))
    shoulders=(a.at('shoulderR')+a.at('shoulderL'))*.5
    pelvis=a.at('pelvis')
    span=shoulders[2]-pelvis[2]
    if not reach>0 or not span>0:return 0.
    mesh=a.surface()
    v=mesh['v']
    core=[a.index[n] for n in ('pelvis','waist','chest') if n in a.index]
    weight=(np.isin(mesh['joints'],core)*mesh['weights']).sum(1)
    band=((v[:,2]>pelvis[2]-.15*span)&(v[:,2]<pelvis[2]+.78*span)&
          (np.abs(v[:,1]-pelvis[1])<.14*a.h)&(weight>.5))
    if band.sum()<32:return 0.
    return float((np.percentile(v[band,0],99.5)-shoulders[0])/reach)


def preferred(a):
    # Leave enough forearm travel for the support hand to cross the body.
    return forward_depth(a)>=.60


# The wide-cuff variant offsets the palm farther around the same shaft.
# One fixed hold for both strikes, including the first and last frame.
# With a narrow hand the palm bone can follow its target exactly while
# every visible fingertip misses the shaft. For the last hold move the
# hand up from the butt and closer to the axis. Keep the same wide lane
# through the wind-up and follow-through. All distances use tool space.
HOLDS={'right':(.87,4.,-10.,.62,.14),'wide':(1.08,4.,-11.5,.82,.18),
       'snug':(1.08,.8,-4.,.82,.18)}


def balance(p,delta):
    # Keep the left wrist clear of the swing plane. Carry the measured
    # motion of the off hand through the backswing, braking at impact.
    a=p.a
    drift=(p.at('wristL')-p.pos('shoulderL'))/max(1.,a.length('wristL')+a.length('elbowL'))
    upper=unit(np.array([-.04+.22*delta[2],-.57,-.89])+.12*np.tanh(drift))
    lower=unit(np.array([.87,-.06,-.08+.42*delta[2]])+.20*np.tanh(drift))
    q0=axis(a.bone('elbowL'),upper)
    q1=axis(q0@a.bone('wristL'),lower)@q0
    p.point('shoulderL',q0)
    for name in ('elbowL','wristL','palmL'):p.point(name,q1)


def solve(p,center,turn,scale,hold):
    """Move the prop with the striking palm, without stretching the arm."""
    if p.a.kind!='biped' or hold not in HOLDS:raise ValueError('Unknown solo grip')
    yaw,rho,ring,swivel,lane=HOLDS[hold]
    a=p.a
    start=p.pos('shoulderR').copy()
    left=p.pos('shoulderL').copy()
    reach=sum(a.length(n+'R') for n in ('elbow','wrist','palm'))
    delta=(center-(start+left)*.5)/reach
    # The recording sets height, reach, pitch and sideways drift. The
    # shoulder defines a safe lane even when the camera sees a narrow arc.
    v=np.array([np.clip(.67+.53*(delta[0]-.51),.52,.96),lane+.15*np.tanh(delta[1]),
                np.clip(delta[2],-.7,.67)])
    target=start+reach*v
    axes=turn@rz(yaw)
    point=axes@np.array([-.4,rho,ring])*scale
    forward=unit(target+point-start)
    approach=forward+.33*axes[:,0]-1.11*axes[:,1]
    sweep=unit(approach-.66*(approach@turn[:,2])*turn[:,2])
    offset=point-a.length('palmR')*sweep
    direction=unit(target+offset-start)
    l0,l1=a.length('elbowR'),a.length('wristR')
    radius=np.clip(np.linalg.norm(target+offset-start),abs(l0-l1)+.1,(l0+l1)*.974)
    goal=start+radius*direction
    center=goal-offset
    p.mount(0,center,turn,scale)
    # An outward pole avoids the singularity at the top of the stroke.
    pole=unit(np.array([-.15+.67*delta[2],1.45,-.8]))
    pole=Rotation.from_rotvec(direction*swivel).apply(pole)
    pre=axis(a.bone('elbowR'),unit(np.array([.63,.69,-.68])))
    p.ik('shoulderR','elbowR','wristR',goal,pole,pre,twist=-.17)
    hand=axis(p.rot('elbowR')@a.bone('palmR'),sweep)@p.rot('elbowR')
    p.point('wristR',hand)
    p.point('palmR',hand)
    balance(p,delta)
    return float(np.linalg.norm(p.at('palmR')-center-point))
