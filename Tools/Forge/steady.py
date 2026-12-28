"""Remove frame-scale nods introduced when a weapon brushes the cheek.

Filter the two orientation curves in component space. Protect both the
collision hull and the skinned face. A tight section can decrease the
amount of filtering in its neighbourhood, including across the loop seam.
The hand frames, prop, contacts, and film time stay unchanged.
"""
from pathlib import Path
import numpy as np
from timing import vectors
import fair,clearance,facefit


def acceleration(rot,hz,loop):
    if loop:rot=np.concatenate([rot,rot[:2]])
    speed=vectors(rot[1:]@rot[:-1].swapaxes(-1,-2))
    change=np.diff(speed,axis=0)
    return float(np.degrees(np.linalg.norm(change,axis=-1).max())*(hz/60.)**2)


def profile(clip):
    hull=np.array([clearance.gap(b,clip.gun,b.weapon,b.weaponR,b.weaponS) for b in clip.poses])
    skin=facefit.clearance_path(clip)[0]
    return np.column_stack([hull,skin])


def finish(clip):
    a=clip.actor
    if a.kind!='biped' or clip.gun<0 or 'steadied' in clip.meta:return
    count=len(clip.poses)
    if count<6:return
    ids=[a.index[n] for n in ('neck','head')]
    hz=(count-int(not clip.loop))/clip.duration
    prior=np.stack([p.r[ids] for p in clip.poses])
    kick=acceleration(prior,hz,clip.loop)
    if kick<1.53:return
    # The speed of a recoil and the beginning of a weapon lift matter.
    # Leave their large-scale acceleration in place around the short ripple.
    sigma=max(1.07,.031*hz)
    before=profile(clip)
    limit=np.minimum(before-.019,[1.535,.863])
    def set_pose(rot):
        for row,parts in zip(clip.poses,rot):
            row.point('neck',parts[0])
            row.point('head',parts[1])
    # Pin the original pose wherever a visor or jaw would otherwise
    # touch the optic. Re-solve the neighbouring frames on both sides
    # of the pin instead of blending a single sharp nod back into place.
    lock=np.zeros(count,dtype=bool)
    best=kick
    saved=None
    for i in range(12):
        result=fair.fair(prior,sigma,clip.loop,lock)
        set_pose(result)
        current=profile(clip)
        error=(limit-current).max(1)
        bad=np.flatnonzero(error>0.)
        if not len(bad):
            peak=acceleration(result,hz,clip.loop)
            if peak<best:
                best=peak
                saved=result,current
            if best<1.53 or sigma>=.055*hz:break
            sigma=max(1.04,.055*hz)
            continue
        if lock[bad].all():break
        # Several adjacent samples can be in the same contact. Pick
        # its worst offender and let the other samples follow the curve.
        lock[np.argmax(np.where(lock,-np.inf,error))]=True
    if best<kick*.91:
        result,current=saved
        set_pose(result)
        clip.meta['steadied']=dict(before=round(kick,4),after=round(best,4),
              head_cm=round(float(current[:,0].min()),4),skin_cm=round(float(current[:,1].min()),4))
        clip.meta['face_clearance_cm']=round(float(current[:,0].min()),4)
        return clip.meta['steadied']
    set_pose(prior)


def upgrade(bind,folder):
    import export,pose
    a=pose.Actor(bind)
    changes={}
    for item in sorted(Path(folder).glob('*.json')):
        q=export.load_clip(a,folder,item.stem)
        report=finish(q)
        if report:
            changes[item.stem]=report
            q.store(folder)
    print('Smoothed',len(changes),'armed head movements',changes,flush=True)
