"""A single character's finite pose pass on Sabin.

Use one AnyMove process by default. For a batch with independent readers,
assign takes statically by priority. Consume each completed detection
on the local CPU pool. Finish all pending cameras before committing scores.
An explicit --recut reuses the verified fits after updating surface weights.
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
import json
from pathlib import Path
import re
import subprocess
import time
import zipfile
import zlib

import courier
import direct,stunts
import footage
import process

HERE=Path(__file__).resolve().parent


def targets(cue):
    name=cue.stem
    action,variant,_=name.partition('_v')
    target=cue.parent.parent/('variant/'+name if variant else 'cut')
    names=[] if action=='swing' or action in stunts.TAKES else [action]
    if action in direct.GUNS:names.extend(style+'_'+action for style in ('ready','aim','fire'))
    return target,names


def verify(cue,reader,film):
    folder=cue.parent.parent/'clips'/cue.stem
    fit=courier.read(folder/'fit.json')
    if fit['reader']!=reader or fit['film']!=film or fit['take']!=cue.stem or fit['role']!=cue.parts[1]:
        raise ValueError('Fit belongs to a different take or reader')
    dest,names=targets(cue)
    for name in names:
        desc=courier.read(dest/(name+'.json'))
        if desc['reader']!=reader or desc['film']!=film or desc['source']!=cue.stem or desc['stage']!='clips':
            raise ValueError('Wrong motion source '+name)
        if (dest/(name+'.npz')).stat().st_size<100:raise ValueError('Missing edited motion '+name)


def archive(path,fields):
    """Catch a short or interrupted array write before calling it a solved take."""
    try:
        with zipfile.ZipFile(path) as data:
            return (all(field+'.npy' in data.namelist() for field in fields)
                    and data.testzip() is None)
    except (FileNotFoundError,EOFError,zipfile.BadZipFile,zlib.error):
        return False


def resume(cue,reader,film):
    """Preserve verified detections if a CPU fit or just one derived cut was lost."""
    import numpy as np
    source=cue.parent.parent/'clips'/cue.stem
    detections=source/'det.npz'
    if not archive(detections,('film','reader','front_uv','side_uv','front_conf','side_conf')):
        return 'track'
    with np.load(detections,allow_pickle=False) as saved:
        if str(saved['film'])!=film or str(saved['reader'])!=reader:
            raise ValueError('Source changed during detection')
    dest,names=targets(cue)
    if not process.done(cue) or not archive(source/'fit.npz',('positions','rotations','points')):
        return 'refit'
    if not all(archive(dest/(name+'.npz'),('positions','rotations')) for name in names):
        return 'refit'
    try:verify(cue,reader,film)
    except (FileNotFoundError,json.JSONDecodeError,UnicodeDecodeError,KeyError):return 'refit'
    return 'complete'


def work(cue,reader,steps,recut):
    import numpy as np
    import fit,cut
    start=time.monotonic()
    role=cue.parts[1]
    if not footage.delivered(cue):raise ValueError('Missing take '+str(cue))
    root=cue.parent.parent
    film=footage.digest(root/'films'/cue.with_suffix('.mp4').name)
    with np.load(root/'clips'/cue.stem/'det.npz',allow_pickle=False) as data:
        if str(data['film'])!=film or str(data['reader'])!=reader:
            raise ValueError('Source changed during detection')
    if not recut:
        fit.run((role,cue.stem,False,steps,1.,False))
    mid=time.monotonic()
    dest,names=targets(cue)
    if names:cut.run(role,[cue.stem],force=True,dest=str(dest.relative_to(root)))
    verify(cue,reader,film)
    return dict(take=cue.stem,fit=round(mid-start,3),cut=round(time.monotonic()-mid,3),
                tracks=len(names),film=film)


def distribute(cues,streams):
    if not 1<=streams<=8:raise ValueError('Invalid reader count')
    # A single camera delivers in sequence. Multiple readers are useful
    # when a camera pool (or an isolated replay) can deliver a whole batch.
    return [cues[i::streams] for i in range(min(len(cues),streams))]


def run(cues,workers=6,steps=470,timeout=3600.,recut=False,overlay=True,report=None,streams=1):
    start=time.monotonic()
    cues=footage.unique(cues)
    role=cues[0].parts[1]
    for cue in cues:
        spec=footage.take_name(cue)
        name=cue.stem
        action=name.partition('_v')[0]
        if (spec['role']!=role or spec['action']!=action or (action not in direct.ACTIONS and action!='swing' and action not in stunts.TAKES) or
            not re.fullmatch(re.escape(action)+r'(?:_v\d+)?',name)):
            raise ValueError('Unexpected body take '+str(cue))
    if not 1<=workers<=32 or not 0<timeout<=86400:raise ValueError('Invalid work limits')
    track=courier.read(Path('tracking.json'))
    reader=track['model']
    if (track['actor']!=role or track['generator']!='TRELLIS.2' or
        footage.digest(Path('Readers')/(track['family']+'.pt'))!=reader):
        raise ValueError('Training receipt does not match this actor')
    rows=[]
    waiting={}
    pending=[]
    reused=[]
    refitted=[]
    for cue in cues:
        detections=cue.parent.parent/'clips'/cue.stem/'det.npz'
        if recut:
            if not detections.exists():raise ValueError('Missing joint observations')
            waiting[cue]=detections
            continue
        if footage.delivered(cue) and detections.exists():
            film=footage.digest(cue.parent.parent/'films'/cue.with_suffix('.mp4').name)
            state=resume(cue,reader,film)
            if state=='complete':
                reused.append(cue.stem)
                continue
            if state=='refit':
                refitted.append(cue.stem)
                waiting[cue]=detections
                continue
        if detections.exists():detections.replace(detections.with_suffix('.interrupted'))
        pending.append(cue)
        waiting[cue]=detections
    procs=[]
    groups=distribute(pending,streams)
    if len(groups)>1 and process.free_vram()<(len(groups)*6500+3000):
        raise RuntimeError('Insufficient free memory for this number of readers')
    futures={}
    def elapsed():return round(time.monotonic()-start,3)
    try:
        for group in groups:
            cmd=[process.AM,'-u',HERE/'track.py',role,'--stream','--timeout',str(timeout),
                 *(['--overlay'] if overlay else []),'--actions',*[c.stem for c in group]]
            procs.append(subprocess.Popen(cmd,env=dict(process.ENV,PYTHONPATH=str(process.CAP)),stdin=subprocess.DEVNULL))
        with ProcessPoolExecutor(max_workers=workers) as pool:
            while waiting or futures:
                if any(p.poll() not in (None,0) for p in procs):raise RuntimeError('Tracking failed')
                if elapsed()>timeout:raise TimeoutError('Tracking took too long')
                for cue,dest in list(waiting.items()):
                    if dest.is_file():
                        futures[pool.submit(work,cue,reader,steps,recut)]=elapsed()
                        del waiting[cue]
                for future,at in list(futures.items()):
                    if future.done():
                        rows.append(dict(future.result(),observed=at,complete=elapsed()))
                        del futures[future]
                if waiting and procs and all(p.poll()==0 for p in procs) and not any(d.is_file() for d in waiting.values()):
                    raise ValueError('Tracker ended early')
                if waiting or futures:time.sleep(.048)
        for p in procs:
            if p.wait(timeout=45.)!=0:raise RuntimeError('Tracking failed at shutdown')
    finally:
        for p in procs:
            if p.poll() is None:p.terminate()
        for p in procs:
            try:p.wait(timeout=8)
            except subprocess.TimeoutExpired:
                p.kill()
                p.wait()
    stat=dict(started_monotonic=start,takes=len(cues),streams=len(groups),lanes=[[c.stem for c in g] for g in groups],workers=workers,steps=steps,overlay=overlay,reader=reader,recut=recut,
              elapsed=elapsed(),reused=reused,refitted=refitted,rows=rows)
    print('Solved',len(cues),'takes in',stat['elapsed'],'seconds',flush=True)
    if report:courier.save(report,stat)
    return stat


if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('list',type=Path)
    ap.add_argument('--recut',action='store_true')
    ap.add_argument('--workers',type=int,default=6)
    ap.add_argument('--streams',type=int,default=1)
    ap.add_argument('--timeout',type=float,default=3600.)
    ap.add_argument('--report',type=Path)
    ap.add_argument('--without-overlay',action='store_false',dest='overlay')
    args=vars(ap.parse_args())
    cues=[Path(line) for line in args.pop('list').read_text().splitlines() if line]
    run(cues,**args)
