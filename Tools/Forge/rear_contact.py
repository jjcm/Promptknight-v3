"""Separate a middle rear contact from two boots on a short biped.

The rear lobe can be connected to the torso. Count independent floor patches
at two heights, before any change to the neutral frame. A clipped shadow,
third foot beside a boot or single thin slice is not enough.
"""
import numpy as np


def footprints(points):
    from scipy.ndimage import binary_dilation,label
    bands=[]
    for lo,hi in ((-.002,.061),(.076,.127)):
        samples=points[(points[:,2]>lo)&(points[:,2]<hi)]
        if len(samples)<550 or np.max(np.abs(samples[:,:2]))>.613:return
        grid=np.zeros((256,256),bool)
        i,j=np.floor(200*(samples[:,:2].T+.64)).astype(int)
        grid[i,j]=True
        pieces,count=label(binary_dilation(grid,iterations=2))
        ids=pieces[i,j]
        sizes=np.bincount(ids)
        keep=np.flatnonzero(sizes>=64)
        if (len(keep)!=3 or sizes[keep].min()<.086*len(ids)
                or sizes[keep].sum()<.969*len(ids)):return
        patches=[np.quantile(samples[ids==k,:2],[.02,.98],axis=0) for k in keep]
        patches.sort(key=lambda p:p[:,0].mean())
        rear=patches[0]
        boots=sorted(patches[1:],key=lambda p:p[:,1].mean())
        left,right=boots
        span=np.diff(boots,axis=1)[:,0]
        if (np.min(span)<.069 or np.max(span)>.262 or np.ptp(span,axis=0).max()>.054
                or right[0,1]-left[1,1]<.051):return
        centers=np.mean(boots,axis=1)
        middle=centers.mean(axis=0)
        if (abs(middle[1])>.047 or np.ptp(centers[:,0])>.026 or abs(rear[:,1].mean()-middle[1])>.046
                or rear[1,1]-rear[0,1]>.207 or rear[0,0]>middle[0]-.329
                or min(left[0,0],right[0,0])-rear[1,0]<.035):return
        if not .065<middle[0]<.226:return
        bands.append(np.r_[middle,.5*(centers[1,1]-centers[0,1]),rear[0,0]])
    if np.max(np.ptp(bands,axis=0))>.051:return
    return float(np.mean(bands,axis=0)[0])


def suspect(a):
    t=a.aux.get('torso',{})
    if (a.kind!='biped' or not t or a.spec.get('landmarks') or a.spec.get('winged')
            or set(t)&{'case','hinges','breast','wing_mount','hanging'}
            or set(a.aux)&{'low_tail','rear_mount','drape','collar','centaur','claws'}):return False
    if not (.21<t['seam']/a.h<.276 and .226<a.aux['hipZ']/a.h<.399):return False
    # Both wrists appear to be nearly at the elbow. At least one of
    # the original ankles was also dragged well behind its own knee.
    return (all(0<a.length('wrist'+s)<.45*a.length('elbow'+s) for s in 'RL')
            and any((a.at('knee'+s)[0]-a.at('ankle'+s)[0])>.06*a.h for s in 'RL'))


def alternative(a):
    import torso,sleeve_fit
    if not suspect(a) or 'yaw' in a.spec:return
    m=a.surface()
    if 'bind_vital' in m:return
    cloud=torso.silhouette(m['v'],m['f'])/a.h
    shift=footprints(cloud)
    if shift is None:return
    cloud[:,0]-=shift
    d=a.aux['torso']
    fit=sleeve_fit.trace(cloud,a.aux['hipZ']/a.h,{k:d[k]/a.h for k in ('pit','seam','shoulder')},inside=True)
    if not fit or not .026<fit['sleeve_front']<.14:return
    return sleeve_fit.shape(d,fit,a.h,rear_center=shift*a.h)


def seat(rig,points,w):
    from compact_fit import ramp
    x,y,z=points.T/rig.size[2]
    # A low central extension follows the pelvis, never either boot. Near
    # the base retain the ordinary torso contribution.
    blend=ramp((-.070-x)/.087)*(1.-ramp((z-.205)/.176))
    w*=1.-blend[:,None]
    w[:,rig.names.index('pelvis')]+=blend
    # An ankle recovered from a rear lobe may have been well behind the
    # heel. A planted sole must not follow the knee as it rolls forward.
    # Preserve toe articulation, then fade the change out above the shoe.
    level=(1.-ramp((z-.022)/.081))*ramp((x+.151)/.043)
    for sign,side in ((1.,'R'),(-1.,'L')):
        ankle,toe=(rig.names.index(k+side) for k in ('ankle','toe'))
        sole=level*ramp((sign*y-.016)/.035)
        digit=w[:,toe]/np.maximum(1.e-9,w[:,toe]+w[:,ankle])
        w*=1.-sole[:,None]
        w[:,ankle]+=sole*(1.-digit)
        w[:,toe]+=sole*digit
    return w


def brush(a):
    from scipy.spatial import ConvexHull,QhullError
    from compact_fit import ramp
    m=a.surface()
    x,y,z=m['v'].T/a.h
    mass=(m['weights']*(m['joints']==a.index['pelvis'])).sum(1)
    active=ramp((-.083-x)/.116)*ramp((.32-z)/.11)*ramp((mass-.45)/.53)
    active*=1.-ramp((m['weights'].min(1)-.003)/.006)
    pivot=np.array([-.072,0.,.23])*a.h
    pts=m['v'][active>.96]-pivot
    if len(pts)<96 or np.min(pts[:,2])>-.17*a.h:return
    try:return pivot,active,pts[ConvexHull(pts).vertices]
    except QhullError:return


def challenge(key,folder,original,probe):
    """An otherwise passing first phase may hide both crossed knees and
    short arms. Ask for an alternate only if another timing proves it.
    A failed offset check cannot be converted back to a pass.
    """
    from pathlib import Path
    import json,shutil,tempfile
    import sleeve_fit
    from pose import Actor
    if (original.get('kind')!='biped' or original.get('accepted') is not True
            or key.endswith('_meshy') or not original.get('tests')
            or max(t['max'] for t in original['tests'])<12.
            or any((folder/f).exists() for f in ('anchors.npz','body.bin','body.version'))):return
    a=Actor(folder)
    if a.key!=key:return
    with tempfile.TemporaryDirectory(prefix='.footprints-',dir=folder) as tmp:
        path=Path(tmp)
        declined=None
        try:
            shape=alternative(a)
            if not shape:return
            for name in ('surface.npz','rig.json'):shutil.copyfile(folder/name,path/name)
            if probe(key,path,phase=.109):return
            held=json.loads((path/'fitcheck.json').read_bytes())
            if held['key']!=key or held.get('accepted') is not False:
                raise RuntimeError('Invalid footprint check')
            repair=dict(original=held['checks'],methods=['footprints'],offset_before=held['tests'])
            declined=dict(held,recovery=dict(repair,result='guard'))
            if {k for k,ok in held['checks'].items() if not ok}!={'no widespread stretching'}:return declined
            if not sleeve_fit.rebuild(a,shape,path) or not brush(Actor(path)):return declined
            tested=sleeve_fit.validate(key,path,max(t['max'] for t in original['tests']),probe)
            if not tested:return declined
            clean,extra,packed=tested
        except (ValueError,ArithmeticError,KeyError,IndexError):
            return declined
        sleeve_fit.install(folder,path)
        return dict(clean,recovery=dict(repair,result='accepted',remaining=[],holdout=extra,packed=packed))


def articulated(clip):
    from copy import copy
    from dataclasses import replace
    import secondary
    # Never add the joint to the tracker or leave its weight on the next clip.
    actor=copy(clip.actor)
    m=actor.surface()
    actor.m=dict(m,joints=m['joints'].copy(),weights=m['weights'].copy())
    actor,done,_=secondary.resolve(actor,{clip.name:clip.as_track()})
    if 'brush' not in actor.index:raise ValueError('Rear contact needs its export pivot')
    return replace(clip,actor=actor,poses=done[clip.name]['poses'])


def verify_packet(a,clips,quantize):
    """Check full geometry again, including final dressing and byte weights."""
    import inspect_motion,envelope,production_quality as quality
    if 'brush' not in a.index or set(clips)!=quality.TRACKS:
        raise ValueError('Missing rear contact or motion')
    final=inspect_motion.packet_actor(a)
    report=inspect_motion.packet_review(a,clips,quantize)
    floors={}
    for name in sorted(quality.GAITS|{'idle'}):
        p,r=inspect_motion.packet_transforms(final,clips[name]['poses'],quantize)
        low=float(envelope.sweep(final,p,r)[:,2].min())
        if not np.isfinite(low):raise ValueError('Invalid packed floor')
        floors[name]=round(low,4)
        if low<quality.FLOOR[1]:report['blockers'].append(name)
        elif low<quality.FLOOR[0]:report['warnings'].append(name)
    blockers=set(report['blockers'])
    return dict(report,floor_cm=floors,blockers=sorted(blockers),
                warnings=sorted(set(report['warnings'])-blockers))
