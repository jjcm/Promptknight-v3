"""CPU equivalence and timing of a selected synthetic mallet recording."""
import argparse
from contextlib import chdir
import copy
import fcntl
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time
from unittest.mock import patch

SCRIPT=Path(__file__).resolve()
FORGE=SCRIPT.parents[2]
sys.path[:0]=[str(SCRIPT.parent),str(FORGE/'Tools/Forge')]
import study
import hammer_review as review
import courier


def check():
    if study.reserve(courier.WORK):raise InterruptedError('Player work takes priority')


def verify(key,record):
    import numpy as np
    import hammer_clear as clearance
    import hammer_motion as bake
    import motion_kernel
    from statistics import median
    check()
    motion_kernel.grip_skinner() # Never compare the fallback against itself.
    take=record['take']
    options=dict(cuffs=tuple(record.get('adjusted_cuffs',())),compact=bool(record.get('compact_grip')),
                 support_roll=record.get('support_roll_rad',.45),windup=record.get('windup_pitch_rad')==.70)
    poses,meta,packet=bake.solve(key,take,save=False,**options)
    if (meta['film']!=record['film'] or meta['motion']!=record['motion'] or
            meta['performance']!=record['performance']):
        raise ValueError('The rehearsal changed')
    a=poses[0][0].a
    mesh=a.surface()
    ids=np.unique(np.round(np.linspace(0,len(mesh['v'])-1,min(180000,len(mesh['v'])))).astype(int))
    args=(mesh['joints'][ids].astype(int),mesh['weights'][ids],mesh['v'][ids],a.p)
    ordered=['reference','streamed','streamed','reference']
    samples={mode:[] for mode in ordered}
    count=0
    reference=clearance.original(*args)
    candidate=clearance.sampler(*args)
    if candidate.__code__ is reference.__code__:raise ValueError('Fallback comparison is invalid')
    def compare(p):
        nonlocal count
        if count%12==0:check()
        x=reference(p)
        y=candidate(p)
        if x.tobytes()!=y.tobytes() or not np.isfinite(x).all():raise ValueError('Joint transform changed')
        count+=1
    for hit in poses:
        for p in hit:
            if p.p.dtype!=np.float64 or p.r.dtype!=np.float64:raise ValueError('Expected double precision')
            compare(p)
    if count!=len(record['strikes'])*61:raise ValueError('Lost samples')
    expected=None
    def replay(*args,**kwargs):return poses,copy.deepcopy(meta),packet
    # Both timed arms start with the same solved poses and quantization.
    # Repeat the normal safety checks on the whole weighted surface.
    for mode in ordered:
        check()
        conflicts=set()
        kernel=clearance.original if mode=='reference' else clearance.sampler
        with patch.object(clearance,'sampler',kernel),patch.object(bake,'solve',replay):
            t=time.perf_counter()
            row=clearance.measure(key,take,180000,save=False,conflicts=conflicts,**options)
            samples[mode].append(round(time.perf_counter()-t,6))
        if not review.quality(row) or json.loads(json.dumps(row['strikes'],allow_nan=False))!=record['strikes']:
            raise ValueError('Release measurements changed')
        if expected is None:expected=(row,conflicts)
        elif expected!=(row,conflicts):raise ValueError('Grip clearance or witness changed')
    return dict(frames=count,vertices=len(ids),coordinates=count*len(ids)*3,exact_coordinates=True,
                identical_receipts=True,identical_guard_vertices=True,seconds=samples,
                median_s={k:round(median(v),6) for k,v in samples.items()})


def run(root,source,label):
    root=study.private(root.resolve(strict=True))
    source=study.private(source.resolve(strict=True))
    if (courier.ROOT!=FORGE or not courier.WORK.is_dir() or
            any(p==q or p in q.parents or q in p.parents for p in (root,source) for q in (FORGE,courier.WORK))):
        raise ValueError('Use a pinned Forge and the private study')
    item=study.cases()[label]
    suffixes=json.loads((SCRIPT.parent/'history.json').read_bytes())[label]
    if source.name!=study.slot(item,suffixes[-1] if suffixes else ''):raise ValueError('Wrong selected case')
    req=courier.spec(study.request(item))
    key=req['id']
    with (source/'study.lock').open('rb') as lock,tempfile.TemporaryDirectory(dir=root) as trial:
        fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
        check()
        if (courier.read(source/'request.json')!=req or (source/'reference.jpg').exists() or
                courier.read(source/'state.json')['stage']!='ready'):
            raise ValueError('Use original completed studies only')
        with chdir(source):_,record=review.selected(key)
        with chdir(trial):
            for part in ('Binds','assets'):Path(part).symlink_to(source/part)
            folder=Path('runs')/key
            folder.mkdir(parents=True)
            for part in ('ref','films','cues'):(folder/part).symlink_to(source/folder/part)
            clip=folder/'clips'/record['take']
            shutil.copytree(source/clip,clip)
            result=verify(key,record)
    return dict(case=label,new_films=0,**result)


def summarize(root):
    from statistics import median
    import math
    rows={}
    for name in study.cases():
        q=courier.read(root/(name+'.json'))
        frames,verts=q['frames'],q['vertices']
        if (q['case']!=name or q['new_films']!=0 or type(frames)!=int or frames not in (61,122)
                or type(verts)!=int or not 2048<=verts<=180000 or q['coordinates']!=3*frames*verts
                or not all(q[k] is True for k in ('exact_coordinates','identical_receipts',
                                                   'identical_guard_vertices'))):
            raise ValueError('Incomplete mallet match')
        times={}
        for label in ('reference','streamed'):
            pair=q['seconds'][label]
            if (not isinstance(pair,list) or len(pair)!=2 or
                    not all(type(v) in (int,float) and math.isfinite(v) and v>0 for v in pair)
                    or q['median_s'][label]!=round(median(pair),6)):
                raise ValueError('Inconsistent performance measurements')
            times[label]=pair
        rows[name]=dict(frames=frames,vertices=verts,seconds=times)
    return dict(actors=len(rows),frames=sum(r['frames'] for r in rows.values()),
                coordinates=sum(3*r['frames']*r['vertices'] for r in rows.values()),
                different_coordinates=0,different_clearances=0,different_guard_sets=0,
                new_films=0,ordered_runs=['reference','streamed','streamed','reference'],
                median_s={k:round(median(median(r['seconds'][k]) for r in rows.values()),6)
                          for k in ('reference','streamed')},
                trials=rows)


if __name__=='__main__':
    os.umask(0o077)
    study.offline()
    os.environ['CUDA_VISIBLE_DEVICES']='-1'
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('--summary',action='store_true')
    parser.add_argument('source',type=Path,nargs='?')
    parser.add_argument('case',nargs='?',choices=study.cases())
    args=parser.parse_args()
    if args.summary:
        if args.source or args.case:parser.error('Pass the measurements directory only')
        result=summarize(args.root)
    else:
        if not args.source or not args.case:parser.error('Select the completed case and folder')
        result=run(args.root,args.source,args.case)
    print(json.dumps(result,indent=2,allow_nan=False))
