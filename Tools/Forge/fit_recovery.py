"""Apply one local, evidence-based correction to a failed biped before filming.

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
from fit_receipt import TIPS,problems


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


def relax(actor,trials):
    import tension
    frames=[sample(actor,.11+i*.23,**kw) for i,kw in enumerate(trials)]
    change=tension.fit(actor,[dict(poses=frames)],passes=22,strength=.74)
    # No large re-assignments of the silhouette to hide one binding issue.
    return change['peak']<.055*actor.h and change['moved']<=.025*len(actor.surface()['v'])


def correct(key,folder,base,probe,trials):
    """Return a checked candidate or the untouched original report with a reason."""
    failed={k for k,ok in base['checks'].items() if not ok}
    repair=dict(original=base['checks'],methods=[],result='ineligible')
    original=dict(base,recovery=repair)
    allowed={'seams','no widespread stretching'}|{'weighted '+k for k in TIPS}
    if base['kind']!='biped' or base['accepted'] or not failed or not failed<=allowed:
        return original
    if any((folder/name).exists() for name in ('anchors.npz','body.bin','body.version')):
        return original
    try:
        actor=Actor(folder)
        if actor.kind!='biped':return original
        methods=repair['methods']
        repair['result']='unchanged'
        if 'seams' in failed:
            if not seam(actor):return original
            methods.append('seam')
        for name in TIPS:
            if 'weighted '+name in failed:
                if not tip(actor,name):return original
                if 'tip' not in methods:methods.append('tip')
        # Test the minimal repair first. If a bad seam caused the strain, the
        # other vertices should not have to move at all.
        with tempfile.TemporaryDirectory(prefix='.refit-',dir=folder) as tmp:
            target=Path(tmp)
            shutil.copyfile(folder/'rig.json',target/'rig.json')
            with np.load(folder/'surface.npz',allow_pickle=False) as raw:surface=dict(raw)
            for refit in (False,True):
                if refit:
                    if 'no widespread stretching' not in failed:return original
                    methods.append('tension')
                    if not relax(actor,trials):
                        repair['result']='guard'
                        return original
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
                # Only the surface is replaced. The normal and held-out
                # passes both re-opened this exact file from disk.
                extra=json.loads(path.read_bytes())
                repair.update(result='accepted',remaining=[],holdout=extra['tests'])
                (target/'surface.npz').replace(folder/'surface.npz')
                return dict(clean,recovery=repair)
    except (ValueError,RuntimeError,KeyError,IndexError,ArithmeticError,OSError,subprocess.SubprocessError):
        # A failed repair still has the normal, bounded sculpt alternatives.
        repair['result']='error'
    return original
