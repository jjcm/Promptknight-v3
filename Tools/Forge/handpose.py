"""Condition the free hand in the moving forearm frame.

The two body cameras do not always agree on which way the knuckles face.
A disappearing palm can be tracked inside a sleeve. Preserve the measured
elbow, wrist and action clock. Work on the distal orientation alone.
"""
import numpy as np
from scipy.spatial.transform import Rotation
from timing import gaussian, matrices, vectors
from pose import unit,axis,ease


def channels(relative,arm,hand):
    """Swing and axial roll of the hand about its straight rest alignment."""
    neutral=axis(hand,arm)
    frame=relative@neutral.T
    direction=frame@arm
    # Cross products keep the signs continuous when the palm folds all
    # the way through the sleeve. Ease a backward read toward neutral.
    cross=np.cross(arm,direction)
    sine=np.linalg.norm(cross,axis=-1)
    cosine=direction@arm
    theta=np.arctan2(sine,cosine)
    size=np.minimum(theta,.495)+.401*np.tanh(np.maximum(0.,theta-.495)/.401)
    fade=np.where(cosine>0.,1.,sine)
    lift=cross*(size*fade/np.maximum(1.e-8,sine))[:,None]
    # Use both components of the projected twist, invariant under q -> -q.
    # This has the local derivative of atan2 near zero. It does not snap
    # across a branch cut when the reader turns the wrist past pi.
    q=Rotation.from_matrix(frame).as_quat()
    s=q[:,:3]@arm
    w=q[:,3]
    val=w*w+s*s
    turn=2.*s*w/(w*w+.393*s*s+.24*(1.-val)**2)
    return np.column_stack((lift,turn)),neutral


def settle(samples,hz,loop):
    """Keep the finish of a wave or a fist pump on its filmed beat."""
    # A brief symmetric window removes phase noise. Broaden it only
    # where the reader was changing the hand faster than the arm can roll.
    result=gaussian(samples,.024*hz,loop)
    for width in (.039,.061,.093):
        pairs=np.roll(result,-1,axis=0)-result
        if not loop:pairs[-1]=0.
        change=np.linalg.norm(pairs,axis=1)*hz
        support=gaussian(change,.019*hz,loop)
        weight=ease((support-5.7)/5.6)
        if weight.max()<.0001:break
        target=gaussian(samples,width*hz,loop)
        result+=gaussian(weight,.82*width*hz,loop)[:,None]*(target-result)
    return result


def finish(clip):
    a=clip.actor
    if a.kind!='biped' or clip.gun>=0 or 'hand_edit' in clip.meta:return
    import handplant
    p,r=clip.matrices()
    old=(p,r.copy()) if clip.name=="down" else None
    hz=(len(r)-int(not clip.loop))/clip.duration
    report={}
    for side in 'RL':
        e,w,h=[a.index[k+side] for k in ('elbow','wrist','palm')]
        if a.parent[w]!=e or a.parent[h]!=w:raise ValueError('Invalid wrist chain')
        arm=unit(a.rel[w])
        hand=unit(a.rel[h])
        relative=r[:,e].transpose(0,2,1)@r[:,w]
        data,neutral=channels(relative,arm,hand)
        refined=settle(data,hz,clip.loop)
        joint=matrices(refined[:,:3])@matrices(refined[:,3,None]*arm)@neutral
        # The tracker has no additional joint in the palm. A bind revision
        # can leave its old wrist-to-knuckle offset in the final column.
        # Rigidly carry the metacarpals, then fit fingertips in digits.bake.
        r[:,w]=r[:,e]@joint
        r[:,h]=r[:,w]
        def bend(rot):
            return round(float(np.rad2deg(np.arccos(((rot@hand)@arm).clip(-1.,1.))).max()),3)
        report[side]=dict(before=bend(relative),after=bend(joint))
    for frame,rot in zip(clip.poses,r):
        frame.r=rot
        frame.fk()
    clip.meta['hand_edit']=report
    if old:
        import seated
        handplant.rest(clip,old,hz)
        import transient
        transient.cushion(clip)
        seated.settle(clip)

def upgrade(bind,folder):
    """Edit an independent copy, preserving held contact and camera receipts."""
    import cut,gestures,export,pose
    a=pose.Actor(bind)
    if a.kind!='biped':raise ValueError('Expected a biped')
    for path in sorted(folder.glob('*.npz')):
        clip=export.load_clip(a,folder,path.stem)
        if clip.gun>=0 or 'hand_edit' in clip.meta:continue
        if path.is_symlink():raise ValueError('Needs an independent take')
        gestures.fall_timing(clip)
        finish(clip)
        if clip.name=='down':cut.pin_surface(clip)
        clip.store(folder)
