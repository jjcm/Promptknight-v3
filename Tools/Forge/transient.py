"""Preserve the phase of a single take through short bursts of motion.

The run-up and impact occupy very few samples of the 24 fps source.
Use the paths of the joints to spend more frames on fast sections. The
fitted camera clock follows the edit and keeps the facial performance
aligned. Never retime an action with a weapon or a fixed support interval.
"""
import numpy as np
from scipy.interpolate import CubicSpline,PchipInterpolator
from timing import gaussian,pack_poses,polar,vectors
from fair import fair


ACTIONS=('start','stop','hit','landing')


def advance(clip):
    if clip.actor.kind!='biped' or clip.name not in ACTIONS or clip.loop or clip.gun>=0:return
    if 'pace' in clip.meta:return
    a=clip.actor
    p,r=clip.matrices()
    n=len(p)
    if n<12:return
    old=np.asarray(clip.meta['clock']['frames'])
    if len(old)!=n or np.any(np.diff(old)<0.):raise ValueError('Invalid source clock')
    hz=(n-1)/clip.duration
    # Compare travel to stature so a long step on a giant is still a
    # step. Limit angular speed independently for a small hand or foot.
    d=np.linalg.norm(np.diff(p,axis=0),axis=-1)
    w=np.linalg.norm(vectors(r[1:]@r[:-1].swapaxes(-1,-2)),axis=-1)
    need=np.maximum.reduce([d[:,a.index['head']]/(.036*a.h),d.max(1)/(.056*a.h),
                            w.max(1)/np.deg2rad(12.3)])*hz/60.
    if need.max()<1.32:return
    demand=gaussian(need,.021*hz)
    demand=np.maximum(demand,need*.812)
    demand*=min(1.,.831/np.mean(demand))
    lo,hi=.22,1.
    for _ in range(24):
        middle=.5*(lo+hi)
        speed=(demand**4+middle**4)**.25
        if np.mean(speed)>1.:hi=middle
        else:lo=middle
    keys=np.arange(n)
    rate=np.r_[0.,np.cumsum(speed)]
    rate*=(n-1)/rate[-1]
    rate[-1]=n-1
    # A source can stop almost completely during a landing. Bound the
    # displacement of its contact marker relative to its original frame.
    sample=PchipInterpolator(rate,keys)(keys)
    excursion=np.max(abs(sample-keys))
    sample=keys+(sample-keys)*min(1.,(.058*hz)/max(1.e-6,excursion))
    sample[0],sample[-1]=0.,n-1
    root=CubicSpline(keys,p[:,0])(sample)
    turns=polar(CubicSpline(keys,r)(sample))
    turns=fair(turns,.022*hz,False)
    clip.poses=pack_poses(a,gaussian(root,.018*hz),turns)
    clip.meta['clock']['frames']=np.interp(sample,keys,old).round(3).tolist()
    clip.meta['pace']=dict(peak_before=round(float(need.max()),4),
                 moved_ms=round(float(np.max(abs(sample-keys))*1.e3/hz),3))


def fold(clip):
    """Resolve a toe folding past vertical and coming back into view.

    Work in the ankle frame after clamping flexion, where a noisy
    tracking sample can otherwise snap a boot off the physical stop.
    The hips and the flight path are left intact.
    """
    if clip.actor.kind!='biped' or clip.gun>=0 or clip.name not in ('jump','glide','fall'):return
    if 'shoe' in clip.meta:return
    n=len(clip.poses)
    if n<8:return
    hz=(n-int(not clip.loop))/clip.duration
    a=clip.actor
    note={}
    for s in 'RL':
        ankle='ankle'+s
        r=np.stack([f.rot(ankle) for f in clip.poses])
        x=np.concatenate([r,r[:2]]) if clip.loop else r
        w=vectors(x[1:]@x[:-1].swapaxes(-1,-2))
        spin=np.max(np.linalg.norm(w,axis=1))*hz/60.
        snap=np.max(np.linalg.norm(np.diff(w,axis=0),axis=1))*(hz/60.)**2
        if spin<.162 and snap<.039:continue
        lock=np.zeros(n,dtype=bool)
        if not clip.loop:lock[0]=lock[-1]=True
        strength=np.clip(.028*max(spin/.162,np.sqrt(snap/.055)),.033,.058)
        q=fair(r[:,None],hz*strength,clip.loop,lock)[:,0]
        for frame,m in zip(clip.poses,q):
            frame.point(ankle,m)
            frame.point('toe'+s,m)
        note[s]=dict(spin=round(float(np.degrees(spin)),3),change=round(float(np.degrees(snap)),3))
    if note:clip.meta['shoe']=note

def cushion(clip):
    """Turn the elbow into the wrist plant over the final reach.

    Lock the entire supported interval and both filmed hand orientations.
    Only the shoulder and elbow between the lift and the first loaded
    frame may move. Do not introduce earlier floor or finger contact.
    """
    if clip.name!='down' or clip.actor.kind!='biped' or clip.gun>=0 or clip.loop:return
    from handplant import bottom
    a=clip.actor
    marks=clip.meta.get('hand_edit',{})
    for s in 'RL':
        mark=marks.get(s,{})
        if 'plant' not in mark or 'cushion' in mark:continue
        first=mark['plant']
        if first<8 or first>=len(clip.poses)-1:continue
        sh,e,w,h=[a.index[name+s] for name in ('shoulder','elbow','wrist','palm')]
        p,r=clip.matrices()
        hz=(len(r)-1)/clip.duration
        pair=[sh,e]
        base=r[:,pair]
        mask=np.arange(len(r))>=first
        mask[:max(1,first-round(.188*hz))]=True
        active=np.flatnonzero(~mask)
        def apply(q):
            for i in active:
                f=clip.poses[i]
                f.r[pair]=q[i]
                f.fk()
        for seconds in (.030,.021):
            trial=fair(base,seconds*hz,False,mask)
            apply(trial)
            pp,rr=clip.matrices()
            change=np.max(np.linalg.norm(pp[active,w]-p[active,w],axis=1))
            if change>.025*a.h:continue
            current=bottom(a,pp[active],rr[active],[w,h])
            if np.any(current<np.minimum(bottom(a,p[active],r[active],[w,h])-.006,.23)):continue
            mark['cushion']=dict(start=int(active[0]),peak_cm=round(float(change),3))
            break
        else:apply(base)
