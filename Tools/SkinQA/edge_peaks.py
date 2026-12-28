"""Measure every visible skin edge throughout the decoded motion library.

Use after normal quality checks. The faster shipping checks sample 11,000
edges and at most 21 frames per clip. This offline pass checks for isolated
spikes and cracked seams without changing the exported asset or cameras.
"""
import argparse
from contextlib import contextmanager
import ctypes as ct
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge'),str(HERE.parent/'Art')]
from repairs import read, verified
from inspect_motion import vertices
from production_quality import TRACKS
from night_bundle import bundle
import beats
import report
import study


@contextmanager
def kernel():
    with tempfile.TemporaryDirectory() as temp:
        name=Path(temp)/'peak.so'
        subprocess.run(['c++','-std=c++17','-O3','-fPIC','-shared','-ffp-contract=off',
                        str(HERE/'edge_peaks.cpp'),'-o',str(name)],check=True)
        fn=ct.CDLL(str(name)).measure_edge_peaks
        fn.argtypes=[ct.c_size_t]*3+[ct.c_uint32]+[ct.c_void_p]*4
        fn.restype=ct.c_int

        def update(points,pair,peak,when,start):
            if (points.ndim!=3 or points.shape[2]!=3 or not points.size or pair.shape!=(len(peak),2)
                    or peak.ndim!=1 or not peak.size or peak.shape!=when.shape or
                    not (0<=start<2**32-len(points)) or not peak.flags.writeable or not when.flags.writeable):
                raise ValueError('Unexpected peak buffer size')
            data=(points,pair,peak,when)
            for a,dtype in zip(data,('f4','u4','f4','u4')):
                if not a.flags.c_contiguous or not a.flags.aligned or a.dtype!=dtype:
                    raise ValueError('Unexpected peak buffer layout')
            if fn(len(points),points.shape[1],len(pair),start,*(a.ctypes.data for a in data)):
                raise ValueError('Out-of-range vertex or invalid deformation')
        yield update


def mouth_separation(m,bones,rep,changed):
    # Some authored faces have both lip rims at the same neutral points.
    # They must remain distinct. Verify the location and actual influences.
    if not bones or len(changed)>256:return False
    lookup={b[0]:i for i,b in enumerate(bones)}
    if not {'mandible','upperLip'}<=set(lookup):return False
    ids=np.unique(np.r_[changed,rep[changed]])
    active=m['joints'][ids][m['weights'][ids]>0]
    used={bones[i][0] for i in np.unique(active)}
    if not {'mandible','upperLip'}<=used<= {'head','cheekL','cheekR','mandible','upperLip'}:
        return False
    v=m['v'][ids]
    span=np.ptp(m['v'],axis=0).max()
    if np.any(np.ptp(v,axis=0)>span*np.array([.04,.13,.04])):return False
    for key in ('upperLip','mandible'):
        if np.max(np.linalg.norm(v-np.asarray(bones[lookup[key]][2]),axis=1))>.11*span:
            return False
    return True


def welded(m,*,bones=None,stats=None):
    # UV splits are safe to merge for positional analysis only if their
    # four bind influences also match. Never combine nearby vertices.
    v=m['v']
    if (v.ndim!=2 or v.shape[1]!=3 or not len(v) or not np.isfinite(v).all()
            or m['joints'].shape!=(len(v),4) or m['weights'].shape!=(len(v),4)
            or m['f'].dtype.kind not in 'iu' or not m['f'].size
            or m['f'].min()<0 or m['f'].max()>=len(v)):
        raise ValueError('Invalid surface')
    u,ids,alias=np.unique(v,axis=0,return_index=True,return_inverse=True)
    alias=alias.ravel()
    rep=ids[alias]
    w=m['weights']
    if not np.isfinite(w).all() or np.any(w<0) or not np.allclose(w.sum(1),1.):
        raise ValueError('Invalid weights')
    changed=np.flatnonzero(((w!=w[rep])|((m['joints']!=m['joints'][rep])&(w>0))).any(1))
    if len(changed):
        if not mouth_separation(m,bones,rep,changed):
            raise ValueError('A coincident vertex has different bind influences')
        alias[changed]=len(ids)+np.arange(len(changed))
        ids=np.r_[ids,changed]
        u=v[ids]
    if stats is not None:stats['lip_splits']=len(changed)
    f=alias[m['f'].reshape(-1,3)]
    x,y=np.stack([f,np.roll(f,1,axis=1)])
    left,right=np.minimum(x,y),np.maximum(x,y)
    edges=np.unique((left*len(u)+right)[left!=right])
    pair=np.ascontiguousarray(np.column_stack(divmod(edges,len(u))),dtype=np.uint32)
    rest=np.linalg.norm(u[pair[:,0]]-u[pair[:,1]],axis=1)
    if not len(rest) or np.any(rest<=0):raise ValueError('No measurable surface')
    return ids,pair,rest


def measure(m,bones,tracks,update):
    stats={}
    ids,pair,rest=welded(m,bones=bones,stats=stats)
    # The private decoder promotes byte weights to doubles. Sample with
    # the 32-bit four-influence path used in the final motion audit.
    m=dict(m,weights=m['weights'].astype('f4',copy=False))
    actor=SimpleNamespace(p=np.asarray([b[2] for b in bones]),surface=lambda:m)
    span=float(np.ptp(m['v'],axis=0).max())
    result=dict(**stats,welded_splits=len(m['v'])-len(ids),edges=len(pair),span_cm=round(span,3),
                tracks=len(tracks),frames=0,peak_growth_cm=0.,worst=None)
    all_max=np.zeros_like(rest)
    for name,track in sorted(tracks.items()):
        p,r,_=beats.unpack(bones,track)
        n=len(track[3])
        result['frames']+=n
        peak=np.zeros(len(pair),'f4')
        when=np.zeros(len(pair),'u4')
        for start in range(0,n,24):
            s=slice(start,min(start+24,n))
            points=vertices(actor,p[s],r[s],ids)
            update(points,pair,peak,when,start)
        growth=np.sqrt(peak)-rest
        i=growth.argmax()
        if growth[i]>result['peak_growth_cm']:
            result.update(peak_growth_cm=float(growth[i]),worst=name,
                frame=int(when[i]),start_cm=round(float(rest[i]),3),
                peak_cm=round(float(np.sqrt(peak[i])),3),vertex_indices=ids[pair[i]].tolist())
        np.maximum(growth,all_max,out=all_max)
    result.update(peak_growth_cm=round(float(all_max.max()),3),
        p999_growth_cm=round(float(np.quantile(all_max,.999)),3),
        over_5pct=int((all_max>.05*span).sum()),over_10pct=int((all_max>.10*span).sum()))
    return result


def inspect(case,folder,update):
    actor,_=verified(folder,case)
    path=folder/'Export'/(actor['id']+'.pns')
    state=read(folder/'state.json')
    if state['stage']!='ready' or state['result']!=hashlib.sha256(path.read_bytes()).hexdigest():
        raise ValueError('Require a verified final packet')
    portrait={}
    name,_,bones,tracks,*_=bundle(path,portrait=portrait)
    if set(tracks)!=TRACKS or name!=actor['id']:raise ValueError('Invalid actions or actor')
    return measure(portrait['surface'],bones,tracks,update)


def numbers(reviews,latest):
    """Restrict published evidence to aggregate counts and fixed test labels."""
    from numeric_report import numbers as select
    known={(name,name+suffix) for name,suffix in report.history()}|set(latest.items())
    trials={}
    before={}
    for (name,slot),row in reviews.items():
        if (name,slot) not in known:
            raise ValueError('Unexpected study subject')
        clean=select(row,('welded_splits','lip_splits','edges','span_cm','tracks','frames','peak_growth_cm',
                          'start_cm','peak_cm','p999_growth_cm','over_5pct','over_10pct'))
        target=trials if latest[name]==slot else before
        target[slot]=clean
    totals={k:sum(r[k] for r in trials.values())
            for k in ('welded_splits','lip_splits','edges','tracks','frames','over_5pct','over_10pct')}
    totals['edge_frames']=sum(r['frames']*r['edges'] for r in trials.values())
    return dict(actors=len(trials),totals=totals,selected=trials,earlier=before)


def main():
    if not __debug__:raise ValueError('Enable packet checks')
    os.umask(0o077)
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('root',type=Path)
    p.add_argument('cases',nargs='*',help='Approved study labels, default all')
    p.add_argument('--compare',nargs=2,action='append',default=[],metavar=('CASE','SUFFIX'),
                   help='Also inspect an earlier approved slot from the same study')
    p.add_argument('--numbers',action='store_true',help='Print only sanitized measurement summaries')
    args=p.parse_args()
    known=report.history()
    latest={k:k for k in study.cases()}
    for name,suffix in known:latest[name]=name+suffix
    runs=[(name,latest[name]) for name in args.cases or latest]
    for name,suffix in args.compare:
        if (name,suffix) not in known:
            raise ValueError('Choose an approved slot in the case history')
        runs.append((name,name+suffix))
    reviews={}
    with kernel() as update:
        for name,slot in dict.fromkeys(runs):
            review=inspect(name,args.root/'cases'/slot,update)
            reviews[name,slot]=review
            if not args.numbers:
                print(json.dumps(dict(case=name,slot=slot,**review),allow_nan=False),flush=True)
    if args.numbers:print(json.dumps(numbers(reviews,latest),indent=2,allow_nan=False))


if __name__=='__main__':main()
