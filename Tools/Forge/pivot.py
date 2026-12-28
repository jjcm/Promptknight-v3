"""Reconcile opposing estimates of heading in a two-view turn.

When a shoulder hides the opposite one, the side camera may report the
far cheek on the near side. A head and a chest each fit well in projection
even when their relative axial turn would be impossible. Use the measured
hip, clavicle and elbow baselines to recover the common turn. Preserve the
captured lead of the eyes and the local gestures carried on the ribs.
"""
import numpy as np
from timing import gaussian,matrices,vectors,interp


def yaw(angle):
    v=np.zeros((len(angle),3))
    v[:,2]=angle
    return matrices(v)


def inverse(r):return r.swapaxes(-2,-1)


def heading(r):
    # Axial part of a swing-twist decomposition, in component space.
    return np.arctan2(r[:,1,0]-r[:,0,1],r[:,0,0]+r[:,1,1])


def smooth_limit(x,free,cap):
    # Identity in the central range, with unit derivative at both joins.
    excess=np.maximum(0.,np.abs(x)-free)
    return x+np.sign(x)*((cap-free)*np.tanh(excess/(cap-free))-excess)


def swing(r,limit):
    tilt=vectors(yaw(-heading(r))@r)
    strength=np.linalg.norm(tilt,axis=1)
    new=smooth_limit(strength,limit*.59,limit)
    return matrices(tilt*(new/np.maximum(1.e-9,strength))[:,None])


def turn(a,p,r,hz):
    hip,chest,head=[r[:,a.index[k]] for k in ('pelvis','chest','head')]
    # Treat the film as a glance in place. A roll past 90 degrees in
    # the reference should not spin the whole skeleton through the floor.
    def delta(key):
        span=p[:,a.index[key+'R']]-p[:,a.index[key+'L']]
        return np.clip(-span[:,0]/np.maximum(.048*a.h,np.linalg.norm(span[:,:2],axis=1)),-1.,1.)
    lower=delta('hip')
    middle=delta('shoulder')
    outer=delta('elbow')
    torso=np.sin(heading(chest))
    common=.318*lower+.334*middle+.225*torso+.123*outer
    def filter(v):return gaussian(v,max(.65,.036*hz),False)
    hip_y=smooth_limit(filter(.52*common+.43*lower),.26,.62)
    ribs_y=smooth_limit(filter(.81*common+.22*torso+.12*outer),.37,.79)
    # Use a face tangent only where it agrees with the underlying turn.
    # Smooth the relative lead across a moment of self-occlusion. A real
    # glance while the body is still retains its own sign and amplitude.
    measured=heading(head)
    offset=measured-heading(chest)
    weight=np.clip((np.cos(offset)+.36)/.76,0.,1.)
    observed=np.sin(offset)*weight
    progress=filter(ribs_y)
    anticip=filter(np.gradient(progress))*hz*.071
    lead=filter(observed+.26*progress*(1.-weight)+anticip*(1.-weight))
    gaze=smooth_limit(ribs_y+smooth_limit(lead,.29,.71),.86,1.33)

    pelvis=yaw(hip_y)@swing(hip,.47)
    chest_new=yaw(ribs_y)@swing(chest,.51)
    face=yaw(gaze)@swing(head,.56)
    return pelvis,chest_new,face


def room(a,p,r,hz):
    # During the pivot one leg or sleeve can disappear behind the
    # other. Only open the disappearing limb, without widening the
    # rest of the step. Turn the whole limb about its socket, preserving
    # the filmed elbow and knee flexion and all link lengths.
    from pose import axis
    nodes=a.index
    for sign,side in ((1,'R'),(-1,'L')):
        for root,base,segments,fraction in [
                ('pelvis','hip',['knee','ankle','toe'],.54),
                ('chest','shoulder',['elbow','wrist','palm'],.74)]:
            socket=nodes[base+side]
            pivot=nodes[root]
            origin=p[:,socket]
            direction=r[:,pivot,:,1]*sign
            rest=abs(a.p[socket,1]-a.p[pivot,1])
            tip=nodes[segments[1]+side]
            goal=p[:,tip]-origin
            target=(p[:,tip]-p[:,pivot])
            depth=np.sum(target*r[:,pivot,:,0],axis=1)
            # A wrist extending comfortably in front may cross the
            # centreline. A hanging arm must clear the ribs.
            factor=(np.clip(1.19-np.abs(depth)/(rest*2.45),0.,1.)
                    if base=='shoulder' else 1.)
            minimum=rest*fraction*factor
            error=minimum-np.sum(direction*target,axis=1)
            if np.max(error)<0.:continue
            amount=gaussian(np.clip(error,0.,rest*.94),max(.75,.027*hz),False)
            bias=np.stack([axis(v,v+n*d) for v,n,d in zip(goal,direction,amount)])
            for name in [base,*segments]:
                j=nodes[name+side]
                r[:,j]=bias@r[:,j]


def align(clip):
    a=clip.actor
    if a.kind!='biped' or 'turn_alignment' in clip.meta:return
    p,r=clip.matrices()
    root,waist,chest,neck,head=[a.index[k] for k in ('pelvis','waist','chest','neck','head')]
    offset=vectors(inverse(r[:,chest])@r[:,head])
    length=np.linalg.norm(offset,axis=1)
    before=float(np.degrees(length.max()))
    if clip.name=='turn':
        hip,ribs,face=turn(a,p,r,(len(p)-1)/clip.duration)
        centre=interp(hip,ribs,.52)
        torso={root:hip,waist:centre,chest:ribs}
    else:
        if before<=70.:return
        # Retain a normal look or nod, including timing. Share only the
        # unobserved rotation beyond a comfortable neck excursion.
        scale=smooth_limit(length,.97,1.25)/np.maximum(length,1.e-8)
        face=r[:,chest]@matrices(offset*scale[:,None])
        ribs=r[:,chest]
        torso={}
    torso[neck]=interp(ribs,face,.62)
    torso[head]=face
    corrected=r.copy()
    # Transport the remaining branches as rigid frames. This rotates
    # gestures with the upper body and keeps the original limb articulation.
    for j,parent in enumerate(a.parent):
        if j in torso:
            corrected[:,j]=torso[j]
        elif j:
            corrected[:,j]=corrected[:,parent]@inverse(r[:,parent])@r[:,j]
    def apply():
        for frame,value in zip(clip.poses,corrected):
            frame.r=value
            frame.fk()
    apply()
    if clip.name=='turn':
        changed,_=clip.matrices()
        room(a,changed,corrected,(len(p)-1)/clip.duration)
        apply()
    angle=np.linalg.norm(vectors(inverse(corrected[:,chest])@corrected[:,head]),axis=1)
    clip.meta['turn_alignment']=dict(before_deg=round(before,3),
        after_deg=round(float(np.rad2deg(angle.max())),3))
