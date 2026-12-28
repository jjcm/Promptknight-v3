"""Time a finite burst of 36 previously observed movies on the CPU.

All motion readouts are the original, hash-checked captures. No GPU runs
during this test. For --readers the arrival times are simulated, using
measured time per movie from the same test. The CPU fitting, editing and
comparisons are real in both modes. No production files change.
"""
from concurrent.futures import ProcessPoolExecutor,as_completed
from pathlib import Path
import argparse
import json
import os
import shutil
import time

import direct
import footage
import replay
import stream_solve
from courier import WORK,read,save,validate


def launch_order(rows,readers):
    if not 0<=readers<=36:raise ValueError('Out of range reader count')
    times=[0.]*readers
    result=[]
    for r in sorted(rows,key=lambda x:footage.priority(x['take'])):
        arrive=0.
        if readers:
            which=times.index(min(times))
            times[which]+=r['read']
            arrive=times[which]
        result.append((arrive,r['take']))
    return sorted(result,key=lambda x:x[0])


def process(cue,reader,base):
    started=time.monotonic()-base
    result=stream_solve.work(cue,reader,470,False)
    return dict(result,started=round(started,3),complete=round(time.monotonic()-base,3))


def run(folder,key,record,workers,readers):
    validate(dict(id=key))
    if not 1<=workers<=24 or not 0<=readers<=36:raise ValueError('Invalid worker count')
    if folder.resolve().is_relative_to(WORK.resolve()):raise ValueError('Require a private replay')
    data=read(record)
    if len(data['rows'])!=36 or {r['take'] for r in data['rows']}!=set(direct.ACTIONS):
        raise ValueError('Wrong camera set')
    src=WORK/key
    if data['bundle']!=read(src/'state.json')['result']:raise ValueError('Wrong source skin')
    os.umask(0o077)
    os.environ['CUDA_VISIBLE_DEVICES']=''
    folder.mkdir(parents=True,exist_ok=False)
    os.chdir(folder)
    replay.stage(key)
    root=Path('runs')/key
    model=read(Path('tracking.json'))
    if (model['model']!=data['reader'] or model['model']!=footage.digest(Path('Readers')/(model['family']+'.pt'))):
        raise ValueError('Reader mismatch')
    for row in data['rows']:
        name=row['take']
        if footage.digest(root/'films'/(name+'.mp4'))!=row['film']:
            raise ValueError('Source film was changed. Use an unmodified test.')
        dest=root/'clips'/name/'det.npz'
        dest.parent.mkdir(exist_ok=True,parents=True)
        shutil.copyfile(src/dest,dest)
    schedule=launch_order(data['rows'],readers)
    rows=[]
    start=time.monotonic()
    with ProcessPoolExecutor(max_workers=workers) as pool:
        futures={}
        for arrival,name in schedule:
            wait=start+arrival-time.monotonic()
            if wait>0:time.sleep(wait)
            cue=root/'cues'/(name+'.json')
            futures[pool.submit(process,cue,model['model'],start)]=round(arrival,3)
        for f in as_completed(futures):
            rows.append(dict(f.result(),delivery=futures[f]))
    seconds=round(time.monotonic()-start,3)
    poses=replay.compare(list((root/'clips').glob('*/fit.npz')),lambda p:src/p,36)
    clips=replay.compare(list((root/'cut').glob('*.npz')),lambda p:src/p,51)
    result=dict(skin=data['skin'],bundle=data['bundle'],reader=model['model'],readers=readers,
                workers=workers,elapsed=seconds,poses=poses,clips=clips,rows=rows)
    save(Path('report.json'),result)
    print('Checked',poses['count'],'poses',clips['count'],'clips',workers,'CPU workers',
          readers,'simulated readers',seconds,'s',flush=True)


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('folder',type=Path)
    ap.add_argument('key')
    ap.add_argument('record',type=Path)
    ap.add_argument('--workers',type=int,default=6)
    ap.add_argument('--readers',type=int,default=0)
    run(**vars(ap.parse_args()))
