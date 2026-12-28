"""Recompute action expressions from private clips, with the camera and GPU disabled."""
import argparse
import fcntl
from pathlib import Path
import shutil
import os
import sys
import tempfile
import time

SCRIPT=Path(__file__).resolve()
FORGE=SCRIPT.parents[2]
sys.path[:0]=[str(SCRIPT.parent),str(FORGE/'Tools/Forge')]
import study
import priority
import production_checkpoint as commit


def fingerprint(key,shots):
    import numpy as np
    root=Path('Expressions')/key
    summary={}
    for family in ('evidence','actions'):
        where=root/family
        samples=values=0
        files={}
        for name in shots:
            with np.load(where/(name+'.npz'),allow_pickle=False) as z:
                for v in z.values():
                    if v.dtype.kind=='f':
                        if not np.isfinite(v).all():raise ValueError('Missing facial measurement')
                        values+=v.size
                samples+=len(z['curve'])
        for path in sorted(where.iterdir()):
            if path.name!='answers.json':files[path.name]=commit.digest(path)
        summary[family]=dict(frames=samples,values=values,files=files)
    return summary


def measure(key,mode):
    import produce,rapid
    shots=produce.FACIAL_ACTIONS
    if (Path('assets')/key/'creature.json').is_symlink():raise ValueError('Require a scratch copy')
    if produce.read(Path('assets')/key/'creature.json')['bind']!=str(Path('Binds/Local')/key):
        raise ValueError('Expected a local binding')
    start=time.monotonic()
    if mode=='serial':
        produce.run(produce.PY,'-u',produce.HERE/'actionface.py',key,'--clips',*shots)
        produce.run(produce.PY,'-u',produce.HERE/'liveface.py',key,'--shots',*shots)
    else:rapid.action_readers(key,True,lanes=int(mode))
    duration=round(time.monotonic()-start,4)
    evidence=fingerprint(key,shots)
    commit.write(Path('trial.json'),dict(seconds=duration,evidence=evidence))


def compare(source,root,lanes):
    import courier
    item=study.cases()['bulldog']
    key=study.request(item)['id']
    root=study.private(root.resolve(strict=True))
    source=study.private(source.resolve(strict=True))
    if courier.ROOT!=FORGE or not courier.WORK.is_dir():raise ValueError('Use a private Forge')
    for path in (root,source):
        if any(path==p or path in p.parents or p in path.parents for p in (FORGE,courier.WORK)):
            raise ValueError('Require an offline source and scratch folder')
    if shutil.disk_usage(root).free<32<<30:raise OSError('Keep room for players')
    place=study.private(root/'replays')
    with tempfile.TemporaryDirectory(dir=place) as scratch:
        template=Path(scratch)/'original'
        with (source/'study.lock').open('rb') as lock:
            fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
            if (courier.read(source/'request.json')!=courier.spec(study.request(item)) or
                    (source/'reference.jpg').exists() or
                    courier.read(source/'state.json')['result']!=commit.digest(source/'Export'/(key+'.pns'))):
                raise ValueError('Use the original synthetic bulldog')
            for name in ('assets','Binds','Expressions'):
                shutil.copytree(source/name,template/name,ignore=shutil.ignore_patterns('actions','evidence'))
            for name in ('clips','films'):
                sub=Path('runs')/key/name
                shutil.copytree(source/sub,template/sub)
        proof=None
        order=['serial',str(lanes),str(lanes),'serial']
        seconds={k:[] for k in order}
        for mode in order:
            with tempfile.TemporaryDirectory(dir=scratch) as run:
                folder=Path(run)
                for name in ('assets','Binds','runs'):
                    (folder/name).symlink_to(template/name,target_is_directory=True)
                shutil.copytree(template/'Expressions',folder/'Expressions')
                cmd=[sys.executable,'-u','-I','-B',SCRIPT,'--measure',mode]
                while True:
                    while study.reserve(courier.WORK):time.sleep(5)
                    if priority.attempt(cmd,lambda:study.reserve(courier.WORK),cwd=folder,env=os.environ):
                        break
                row=courier.read(folder/'trial.json')
                if proof is None:proof=row['evidence']
                if row['evidence']!=proof:raise ValueError('Different eyes, facial controls or blink samples')
                seconds[mode].append(row['seconds'])
                print('Action readers',mode,row['seconds'],flush=True)
    summary={family:dict(frames=row['frames'],values=row['values'],files=len(row['files']))
             for family,row in proof.items()}
    result=dict(source='Synthetic bulldog',lanes=lanes,new_films=0,cpu_only=True,
                serial_s=seconds['serial'],parallel_s=seconds[str(lanes)],identical=summary)
    commit.write(place/f'action-readers-{time.time_ns()}.json',result)
    print('Compared',result,flush=True)


if __name__=='__main__':
    os.umask(0o077)
    study.offline()
    os.environ.update(CUDA_VISIBLE_DEVICES='-1',OPENCV_FOR_THREADS_NUM='1',OPENCV_FFMPEG_THREADS='1')
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--measure',choices=('serial','1','2','3'))
    p.add_argument('--source',type=Path)
    p.add_argument('--root',type=Path)
    p.add_argument('--lanes',type=int,choices=(1,2,3),default=2)
    args=p.parse_args()
    if args.measure:measure(study.request(study.cases()['bulldog'])['id'],args.measure)
    elif args.root and args.source:compare(args.source,args.root,args.lanes)
    else:p.error('Expected a synthetic source and private scratch directory')
