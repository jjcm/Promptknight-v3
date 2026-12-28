"""Re-film selected in-house TRELLIS.2 takes on Sabin in a fresh private study.

Use the exact stored references, seeds and joint reader, never a live player
request. Only the worker loads H3. The studio's normal detector, pose solver
and editor watch for atomically delivered body takes. Nothing is promoted.
"""
import argparse
import fcntl
import json
import os
from pathlib import Path
import re
import shutil
import time

import numpy as np
import courier
import film_pool
import filmwire as wire
import footage
from overlap import ReadAhead
import process
import stream_solve


def prepare(key, subjects, portraits):
    old = courier.WORK/key
    state = courier.read(old/'state.json')
    wire.require(state['stage'] == 'ready' and state['generator'] == 'TRELLIS.2', 'Need a completed studio study')
    wire.require(state['result'] == footage.digest(old/'Export'/(key+'.pns')), 'Costume changed')
    for name in ('Binds','Readers','assets'):
        shutil.copytree(old/name,Path(name))
    for name in ('tracking.json','spec.json'):
        shutil.copyfile(old/name,Path(name))
    def stage(role, names):
        run = Path('runs')/role
        shutil.copytree(old/run/'ref', run/'ref')
        (run/'cues').mkdir()
        result = [run/'cues'/(name+'.json') for name in names]
        for p in result:
            wire.require(not footage.delivered(p), 'Dirty workspace')
            shutil.copyfile(old/p,p)
            wire.require((old/run/'films'/p.with_suffix('.mp4').name).is_file(), 'No reference movie')
            footage.take_name(p)
        return result
    body = stage(key, subjects)
    face = stage('eyes_'+key,portraits) if portraits else []
    Path('session.list').write_text(''.join(str(p)+'\n' for p in body))
    return body,face


def validate(old, body, face):
    results = []
    for cue in body+face:
        run = cue.parent.parent
        film = run/'films'/cue.with_suffix('.mp4').name
        wire.require(footage.delivered(cue), 'Unpublished movie')
        record = dict(cue=cue.stem, equal_movie=footage.digest(film) == footage.digest(old/film))
        if cue in body:
            clip = run/'clips'/cue.stem
            reader = courier.read(Path('tracking.json'))['model']
            stream_solve.verify(cue,reader,footage.digest(film))
            wire.require(reader == courier.read(old/clip/'fit.json')['reader'], 'Reader changed')
            for key, field in [('det','det.npz'),('fit','fit.npz')]:
                with np.load(clip/field,allow_pickle=False) as a,np.load(old/clip/field,allow_pickle=False) as b:
                    wire.require(set(a.files) == set(b.files), 'Incomparable motion files')
                    same = [np.array_equal(a[n],b[n]) and a[n].dtype==b[n].dtype for n in a.files]
                    record[key] = dict(equal=all(same), fields=len(same), samples=sum(a[n].size for n in a.files))
                    if key=='fit':
                        gap=np.linalg.norm(a['positions']-b['positions'],axis=-1)
                        wire.require(np.isfinite(gap).all(), 'Non-finite fitted pose')
                        record['frames']=len(gap)
                        record['position_delta_max']=round(float(gap.max()),8)
        results.append(record)
    return results


def run(key, label, subjects, portraits, budget):
    wire.require(re.fullmatch('p[0-9a-f]{32}', key), 'Invalid test id')
    wire.require(re.fullmatch('camerapool[0-9]{2,4}', label), 'Invalid study label')
    wire.require(1<=len(subjects)<=40 and len(portraits)<=5 and
                 all(re.fullmatch(r'[a-z0-9_]+',n) for n in subjects+portraits), 'Select existing shot names')
    os.umask(0o077)
    folder = courier.WORK.parent/'studies'/label/key
    folder.mkdir(parents=True, exist_ok=False)
    os.chdir(folder)
    # Check native extensions before reserving the camera. In particular a
    # library compiled on an artist's Mac cannot run on a Linux node.
    import studio
    wire.require(studio.draw is not None, 'Projection kernel unavailable')
    body, face = prepare(key,subjects,portraits)
    print('Prepared', len(body), 'body takes and', len(face), 'portrait takes', flush=True)
    with (courier.WORK/'production.lock').open('a') as lease:
        fcntl.flock(lease, fcntl.LOCK_EX | fcntl.LOCK_NB)
        start=time.monotonic()
        free=process.free_vram()
        wire.require(free>=71000, 'Insufficient free VRAM')
        with ReadAhead(process.ENV, timeout=budget) as reader:
            overlap=reader.open(body,process.free_vram)
            fallback=False
            print('Free',free,'MiB. Overlap',overlap, flush=True)
            import produce
            cameras=[film_pool.CameraSpec.local(lease)]
            session=film_pool.Session(key,cameras,'Camera',budget=budget,admitted=start)
            job=produce.Production({'id':key},camera_pool=session)
            with job.camera_stage():
                for name,group in [('body',body),('face',face)]:
                    if not group:continue
                    job.camera_ready()
                    slate=Path(name+'.list')
                    slate.write_text(''.join(str(c)+'\n' for c in group))
                    seen=set()
                    def tick():
                        for cue in group:
                            if cue not in seen and footage.delivered(cue):
                                seen.add(cue)
                                print('Delivered',cue.stem,'at',session.pool.clock(),flush=True)
                    job.expose(slate,tick)
                    tick()
                    wire.require(len(seen)==len(group), 'Incomplete delivery')
            wire.require(job.camera is None and len(session.receipts)==1, 'Camera was not returned')
            data=session.receipts[0]
            wire.require(len(data['startup'])==1 and len(data['shots'])==len(body+face), 'Wrong batch size')
            wire.require(len({r['pid'] for r in data['shots']})==1, 'Camera lost')
            wire.require([r['sequence'] for r in data['shots']]==list(range(len(body+face))), 'Unexpected order')
            wire.require(not data['errors'] and not data['reused'], 'Incomplete camera trial')
            if overlap:
                fallback=not reader.finish()
        if not overlap or fallback:
            # Keep completed, verified takes. Detection is retried only for
            # missing or uncommitted clips under the same production lease.
            remaining=budget-(time.monotonic()-start)
            wire.require(remaining>0, 'Motion budget exhausted')
            stream_solve.run(body,workers=6,timeout=remaining,report=Path('solve.json'))
        wire.require(time.monotonic()-start<=budget,'Motion pass exceeded the deadline')
        measured = round(time.monotonic()-start,4)
    result = validate(courier.WORK/key, body,face)
    solver=courier.read(Path('solve.json'))
    summary=dict(actor=key, elapsed=measured,overlap=overlap, fallback=fallback,available_mib=free, checks=result,
                 timings=data,solver=solver)
    courier.save(Path('result.json'),summary)
    print('Finished',measured,'seconds.',json.dumps(result),flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('key')
    p.add_argument('label')
    p.add_argument('--subjects',nargs='+',default=['swing','smg','run','reload'])
    p.add_argument('--portraits',nargs='*',default=['blink'])
    p.add_argument('--budget',type=int,default=600)
    run(**vars(p.parse_args()))
