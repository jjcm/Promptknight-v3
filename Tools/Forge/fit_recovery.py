"""Try bounded local corrections to a failed rig before filming.

No change to geometry, skeleton, rest pose or UVs. The regular motion checks
and a second set of off-phase poses must pass on the serialized candidate.
"""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

import numpy as np
from pose import Actor,sample
from fit_receipt import TIPS,PAWS,PADS,problems


def dense(actor):
    m=actor.surface()
    rows=np.zeros((len(m['v']),len(actor.names)),dtype=np.float64)
    np.add.at(rows,(np.arange(len(rows))[:,None],m['joints']),m['weights'])
    return rows


def assign(m,idx,rows):
    if not len(idx):return
    slot=np.argsort(-rows,axis=1,kind='stable')[:,:4]
    value=np.take_along_axis(rows,slot,axis=1)
    if not np.isfinite(value).all() or np.any(value<0) or np.any(value.sum(axis=1)<.999):
        raise ValueError('Not enough support in four slots')
    m['weights'][idx]=value/value.sum(axis=1,keepdims=True)
    m['joints'][idx]=np.where(value>0,slot,slot[:,:1])


def seam(actor):
    """Tie coincident UV copies to the member best supported by adjoining faces."""
    m=actor.surface()
    _,first,group,count=np.unique(np.round(m['v']*500.),axis=0,return_index=True,
                                 return_inverse=True,return_counts=True)
    group=group.ravel()
    weights=dense(actor)
    conflict=np.max(abs(weights-weights[first[group]]),axis=1)>1.e-5
    if not conflict.any():return False
    affected=np.unique(group[conflict])
    idx=np.flatnonzero(np.isin(group,affected))
    if len(idx)>.08*len(weights):return False
    # Compare complete existing assignments. Averaging an arm label with
    # the torso can close a crack while leaving both parts stretched.
    f=m['f']
    left=f.ravel()
    right=np.roll(f,1,axis=1).ravel()
    u=np.concatenate([left,right])
    v=np.concatenate([right,left])
    use=np.isin(group[u],affected)&(group[u]!=group[v])
    if not use.any():return False
    around=np.zeros((len(count),len(actor.names)))
    np.add.at(around,group[u[use]],weights[v[use]])
    near=around[affected]
    totals=near.sum(axis=1,keepdims=True)
    if (totals<1.).any():return False
    target=near/totals
    which=np.searchsorted(affected,group[idx])
    error=np.linalg.norm(weights[idx]-target[which],axis=1)
    order=np.lexsort((idx,error,which))
    best=order[np.r_[True,np.diff(which[order])!=0]]
    # A sharp disagreement with *every* vertex indicates a different problem.
    if np.any(error[best]>.84):return False
    chosen=idx[best[which]]
    for key in ('joints','weights'):m[key][idx]=m[key][chosen]
    return True


def tip(actor,name):
    """A hand or toe exists but follows the wrist or ankle as one solid piece."""
    if name not in TIPS:return False
    m=actor.surface()
    target=actor.index[name]
    parent=actor.parent[target]
    if actor.names[parent]!=('wrist' if name.startswith('palm') else 'ankle')+name[-1]:return False
    v=m['v'].astype('d')
    start=actor.p[parent]
    axis=actor.p[target]-start
    size=float(actor.h)
    length=np.linalg.norm(axis)
    if not .012*size<length<.16*size:return False
    # Require vertices distal to the parent on its own side. Never borrow
    # weight from a neighbouring sleeve, leg, weapon, or unassigned vertex.
    t=(v-start)@axis/(length*length)
    gap=np.linalg.norm(v-start-t[:,None]*axis,axis=1)/size
    reach=np.linalg.norm(v-actor.p[target],axis=1)/size
    weights=dense(actor)
    valid=((t>.34)&(gap<.052)&(reach<.058)&
           (v[:,1]*actor.p[target,1]>0)&(weights[:,parent]>.36)&
           ((weights[:,target]>0)|((weights>0).sum(axis=1)<4)))
    # Reject a row of seam duplicates, stubs and points far from the joint.
    core=valid&(t>.80)&(reach<.043)&(weights[:,parent]>.54)
    points=np.unique(v[core].round(3),axis=0)
    if len(points)<9 or np.linalg.norm(np.ptp(points,axis=0))<.009*size:return False
    idx=np.flatnonzero(valid)
    def smooth(x):
        x=np.clip(x,0,1)
        return x*x*(3.-2.*x)
    blend=.82*smooth((t[idx]-.34)/.82)*smooth((.052-gap[idx])/.027)*smooth((.058-reach[idx])/.024)
    shared=weights[idx,parent]+weights[idx,target]
    shift=np.maximum(0.,shared*blend-weights[idx,target])
    if not np.any(shift>0):return False
    weights[idx,parent]-=shift
    weights[idx,target]+=shift
    keep=idx[shift>0]
    assign(m,keep,weights[keep])
    return True


def pad(actor,name):
    """Recover a real sole following its own last leg bone.

    Only redistribute paired weights on an existing, grounded patch of
    that leg. A nearby belly, claw or second foot must never supply mass.
    """
    crawler=actor.kind=='crawler'
    if crawler:
        feet=actor.aux.get('feet',[])
        if name not in feet or name not in PADS:return False
        expected='knee'+name[3:]
    elif actor.kind=='quadruped':
        feet=PAWS
        if name not in feet:return False
        expected=('carpal' if name.startswith('front') else 'hock')+name[-1]
    else:return False
    i=actor.index[name]
    parent=actor.parent[i]
    if actor.names[parent]!=expected:return False
    scale=float(actor.h)
    if not np.isfinite(scale) or scale<=0:return False
    joint=actor.p[i]
    up=(actor.p[parent]-joint)/scale
    length=np.linalg.norm(up)
    if not (0.<=joint[2]/scale<.16 and up[2]>.016 and .035<length<(.94 if crawler else .24)):
        return False
    m=actor.surface()
    v=m['v'].astype('d')
    relative=(v-joint)/scale
    distance=np.linalg.norm(relative,axis=1)
    next_pad=np.minimum.reduce([np.linalg.norm((v-actor.p[actor.index[other]])/scale,axis=1)
                                for other in feet if other!=name])
    def ease(u):
        x=np.clip(u,0.,1.)
        return x*x*(3.-2.*x)
    # Use the same distal-axis falloff as the original anatomy solver.
    if crawler:
        t=relative@up/(length*length)
        gain=1.-ease((t-.052)/.214)
        radius=min(.245,.55*length)
    else:
        gain=1.-ease((relative[:,2]-.005)/.051)
        radius=.174
    gain*=ease((radius-distance)/(.30*radius))*ease((next_pad-distance)/.065)
    w=dense(actor)
    valid=((gain>0)&(w[:,parent]>.36)&(v[:,1]*joint[1]>0)&
           ((w[:,i]>0)|((w>0).sum(axis=1)<4)))
    # A contact cannot be invented from the cut end of a tibia. Require
    # a patch of distinct samples near the floor and below the joint.
    core=valid&(gain>.64)&(v[:,2]<=min(.062*scale,joint[2]))&(w[:,parent]>.54)
    points=np.unique(v[core].round(3),axis=0)
    if len(points)<12 or np.linalg.norm(np.ptp(points[:,:2],axis=0))<.016*scale:return False
    idx=np.flatnonzero(valid)
    increase=np.maximum(0.,gain[idx]*(w[idx,parent]+w[idx,i])-w[idx,i])
    if not np.any(increase>0):return False
    w[idx,parent]=np.maximum(0.,w[idx,parent]-increase)
    w[idx,i]+=increase
    changed=idx[increase>0]
    assign(m,changed,w[changed])
    return True


def displacement(actor,idx,delta,poses):
    """Largest trajectory change from a weight delta at each affected point."""
    v=actor.surface()['v'][idx]
    peak=np.zeros(len(idx))
    for pose in poses:
        t=pose.p-np.einsum('bij,bj->bi',pose.r,actor.p)
        r=(delta@pose.r.reshape(len(actor.names),9)).reshape(len(idx),3,3)
        move=delta@t+np.einsum('nij,nj->ni',r,v)
        peak=np.maximum(peak,np.linalg.norm(move,axis=1))
    return peak


def sweep_bound(actor,idx,delta):
    """Conservative root-relative bound for *any* rigid rotation of each bone.

    Expand every changed influence as a lever at its pivot plus a path up
    to the root. A child offset moves with its parent, weighted by the
    total change below it. Collect all terms sharing a rotation before
    applying the triangle inequality. No motion samples or camera needed.
    """
    if delta.shape!=(len(idx),len(actor.p)) or not np.isfinite(delta).all():
        raise ValueError('Invalid sweep')
    out=np.empty(len(idx))
    for start in range(0,len(idx),1024):
        batch=slice(start,start+1024)
        mass=delta[batch].copy()
        v=actor.surface()['v'][idx[batch]]
        arms=mass[:,:,None]*(v[:,None,:]-actor.p[None,:,:])
        for bone in range(len(actor.p)-1,0,-1):
            up=actor.parent[bone]
            if not 0<=up<bone:raise ValueError('Invalid sweep hierarchy')
            arms[:,up]+=mass[:,bone,None]*(actor.p[bone]-actor.p[up])
            mass[:,up]+=mass[:,bone]
        out[batch]=np.linalg.norm(arms,axis=2).sum(axis=1)
    return out


def relax(actor,trials,*,transfer=False,damped=False):
    """Return None only for a proposal over budget before testing held-out poses."""
    import tension
    frames=[sample(actor,.11+i*.23,**kw) for i,kw in enumerate(trials)]
    before=dense(actor)
    change=tension.fit(actor,[dict(poses=frames)],passes=22,strength=.74,
                       relaxation=.56 if transfer else 2./3. if damped else 1.)
    limit=.055*actor.h
    if not np.isfinite(change['peak']) or change['peak']<0:return False
    if change['peak']>=1.4*limit or change['moved']>.025*len(before):return None
    # A few isolated rows can overshoot while the remainder are valid.
    # Only shorten those deltas. Linear skinning scales the per-pose
    # displacement by the same factor as the change in the weight vector.
    delta=dense(actor)-before
    idx=np.flatnonzero(np.any(delta!=0,axis=1))
    if not len(idx):return False
    # On the single reduced retry, guard even unsampled extreme rotations.
    # The authored bind keeps at least one third of its prior influence.
    peak=sweep_bound(actor,idx,delta[idx]) if damped else displacement(actor,idx,delta[idx],frames)
    excess=peak>=limit
    if np.any(excess):
        rows=idx[excess]
        scale=.98*limit/peak[excess]
        assign(actor.surface(),rows,before[rows]+delta[rows]*scale[:,None])
        delta=dense(actor)-before
    if damped and not np.all(sweep_bound(actor,idx,delta[idx])<limit):return False
    # Check actual stored values on every pose. The second phase is
    # held out of the solver and never used for further adjustments.
    extra=[sample(actor,.219+i*.23,**kw) for i,kw in enumerate(trials)]
    bound=displacement(actor,idx,delta[idx],frames+extra)
    return bool(np.all(bound<limit) and np.count_nonzero(bound>4.)<=.025*len(before))


def correct(key,folder,base,probe,trials,*,transfer=False):
    """Return a checked candidate or the untouched original report with a reason."""
    failed={k for k,ok in base['checks'].items() if not ok}
    repair=dict(original=base['checks'],methods=[],result='ineligible')
    original=dict(base,recovery=repair)
    kind=base['kind']
    if kind not in ('biped','crawler','quadruped','ray','hover','radial','serpent'):return original
    tips=dict(biped=TIPS,quadruped=PAWS,crawler=PADS).get(kind,())
    allowed={'seams'}|{'weighted '+k for k in tips}
    if tips:allowed.add('no widespread stretching')
    if base['accepted'] or not failed or not failed<=allowed:
        return original
    if any((folder/name).exists() for name in ('anchors.npz','body.bin','body.version')):
        return original
    try:
        actor=Actor(folder)
        if actor.kind!=kind:return original
        methods=repair['methods']
        repair['result']='unchanged'
        if 'seams' in failed:
            if not seam(actor):return original
            methods.append('seam')
        bind,method=(tip,'tip') if kind=='biped' else (pad,'pad')
        for name in tips:
            if 'weighted '+name in failed:
                if not bind(actor,name):return original
                if method not in methods:methods.append(method)
        # Test the minimal repair first. If a bad seam caused the strain, the
        # other vertices should not have to move at all.
        with tempfile.TemporaryDirectory(prefix='.refit-',dir=folder) as tmp:
            target=Path(tmp)
            shutil.copyfile(folder/'rig.json',target/'rig.json')
            with np.load(folder/'surface.npz',allow_pickle=False) as raw:surface=dict(raw)
            # Reserve the independent anatomical rebind for a pristine early
            # body which failed ONLY stretch. Once filming/transfer starts
            # we cannot infer part ownership from this fit alone.
            retry=not transfer and kind=='biped' and failed=={'no widespread stretching'}
            steps=('local','tension','islands','compact','hem','damped') if retry else ('local','tension')
            over_budget=False
            for step in steps:
                if step=='hem':
                    import hem_fit
                    actor=Actor(folder)
                    if not hem_fit.rebind(actor):continue
                    methods.append('hem')
                elif step=='compact':
                    import compact_fit
                    actor=Actor(folder)
                    if not compact_fit.rebind(actor):continue
                    methods.append('compact')
                elif step=='islands':
                    import fit_islands
                    # The tension trial may have modified its private actor.
                    # Start over at the original on disk with unchanged rig.
                    actor=Actor(folder)
                    if not fit_islands.rebind(actor,dense(actor),assign):continue
                    methods.append('islands')
                elif step=='tension':
                    if 'no widespread stretching' not in failed:return original
                    methods.append('tension')
                    passed=relax(actor,trials,transfer=transfer)
                    if not passed:
                        over_budget=passed is None
                        repair['result']='guard'
                        continue
                elif step=='damped':
                    # One smaller step from the original skin, only if the
                    # full step would exceed the motion budget. Never tune
                    # against the holdout or iterate a rejected assignment.
                    if not over_budget:continue
                    actor=Actor(folder)
                    methods.append('damped')
                    if not relax(actor,trials,damped=True):
                        repair['result']='guard'
                        continue
                elif not methods:continue
                for name in ('joints','weights'):surface[name]=actor.surface()[name]
                np.savez(target/'surface.npz',**surface)
                path=target/'fitcheck.json'
                if not probe(key,target):
                    rejected=json.loads(path.read_bytes())
                    repair.update(result='rejected',remaining=problems(rejected['checks']))
                    if repair['remaining']==['stretch']:continue
                    return original
                clean=json.loads(path.read_bytes())
                if not probe(key,target,phase=.109):
                    extra=json.loads(path.read_bytes())
                    repair.update(result='holdout',remaining=problems(extra['checks']))
                    return original
                if kind=='crawler' and (json.loads((target/'rig.json').read_bytes())!=
                        json.loads((folder/'rig.json').read_bytes())):
                    # A pincer layout update also needs a new rig. Never
                    # install only half of such a change.
                    repair['result']='guard'
                    return original
                # Only the surface is replaced. The normal and held-out
                # passes both re-opened this exact file from disk.
                extra=json.loads(path.read_bytes())
                if step in ('islands','compact','hem','damped'):
                    # Percentiles alone can miss a tiny detached part.
                    # Inspect every edge in both passes. The worst edge
                    # must improve too, even when the outlier count is low.
                    previous=max(r['max'] for r in base['tests'])
                    after=max(r['max'] for r in clean['tests']+extra['tests'])
                    if not np.isfinite(previous) or not after<min(12.,previous):
                        repair['result']='guard'
                        return original
                repair.update(result='accepted',remaining=[],holdout=extra['tests'])
                (target/'surface.npz').replace(folder/'surface.npz')
                return dict(clean,recovery=repair)
    except (ValueError,RuntimeError,KeyError,IndexError,ArithmeticError,OSError,subprocess.SubprocessError):
        # A failed repair still has the normal, bounded sculpt alternatives.
        repair['result']='error'
    return original
