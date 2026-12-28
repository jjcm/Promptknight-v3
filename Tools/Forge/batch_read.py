"""Read a complete body and weapon set with real GPU readers on Sabin.

This is a separate measurement from the simulated delivery replay. Every
detection, fit, cut and swing is recomputed in a fresh folder. Retained
camera selections, bundles and studio credentials stay put.
"""
from pathlib import Path
import argparse
import fcntl
import os
import subprocess
import time
import courier,footage,hammer_review,process,replay,stream_solve


def verify(key,original,travel=False):
    from stunts import TAKES
    count=37+len(TAKES) if travel else 37
    root=Path('runs')/key
    record=courier.read(Path('solver.json'))
    if (record['reused'] or len(record['rows'])!=count or sum(r['tracks'] for r in record['rows'])!=51 or
        record['streams']!=len(record['lanes']) or
        sorted(n for g in record['lanes'] for n in g)!=sorted(r['take'] for r in record['rows'])):
        raise ValueError(f'Require exactly {count} fresh solves')
    before=courier.read(original/root/'hammer.json')['selected']
    if (not before or before['take'] not in hammer_review.TAKES or
        before['take'] not in {r['take'] for r in record['rows']}):
        raise ValueError('Missing the approved hammer take')
    tests={}
    for label,kind in [('observations','det'),('poses','fit')]:
        paths=list((root/'clips').glob('*/'+kind+'.npz'))
        tests[label]=replay.compare(paths,lambda p:original/p,count)
    tests['animation']=replay.compare(list((root/'cut').glob('*.npz')),lambda p:original/p,51)
    # Check the final double swing and its floor, grip and surface clearances.
    t=time.monotonic()
    hammer_review.review(key,final=True)
    _,item=hammer_review.selected(key)
    if (before['performance']!=item['performance'] or before['film']!=item['film'] or
        before['reader']!=item['reader'] or before['surface']!=item['surface']):
        raise ValueError('Hammer motion or rig mismatch')
    tests['swing']=dict(exact=True,samples=item['samples'],strikes=len(item['strikes']),film=item['film'],
                       seconds=round(time.monotonic()-t,3),performance=item['performance'])
    if travel:
        import stuntfit
        source=original/'Stunts'/(key+'.pnv')
        original_grips=courier.read(source.with_suffix('.json'))
        started=time.monotonic()
        observed=stuntfit.solve(key,Path('Stunts'))
        seconds=round(time.monotonic()-started,3)
        if (source.read_bytes()!=(Path('Stunts')/source.name).read_bytes()
            or set(observed['takes'])!=set(TAKES)
            or original_grips['sha256']!=observed['sha256']
            or any(original_grips['takes'][k]['film']!=observed['takes'][k]['film'] for k in TAKES)):
            raise ValueError('Travel clip changed during batch replay')
        tests['travel']=dict(exact=True,count=len(TAKES),takes=sorted(TAKES),
                             seconds=seconds,performance=observed['sha256'])
    acct=courier.read(original/'state.json')
    return dict(key=key,bundle=acct['result'],title=acct['title'],rig=acct['rig'],tests=tests,**record)


def run(folder,key,streams,workers,audit=False,overlay=False,travel=False):
    key=courier.validate(dict(id=key))
    if folder.resolve().is_relative_to(courier.WORK.resolve()):raise ValueError('A private workspace is required')
    os.umask(0o077)
    if audit:
        os.chdir(folder)
        if courier.validate(courier.read(Path('request.json')))!=key:raise ValueError('Actor mismatch')
    else:
        if not 1<=workers<=24 or not 1<=streams<=8:raise ValueError('Pool size out of range')
        with (courier.WORK/'production.lock').open('a') as lock:
            fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
            if process.free_vram()<streams*6500+4000:raise RuntimeError('Busy GPU')
            folder.mkdir(parents=True,exist_ok=False)
            os.chdir(folder)
            replay.stage(key,hammer=True,travel=travel)
            cues=[Path(s) for s in Path('session.list').read_text().splitlines() if s]
            if not all(footage.delivered(c) for c in cues):raise ValueError('Missing camera')
            if any((c.parent.parent/'clips'/c.stem/'det.npz').exists() for c in cues):raise ValueError('Not a clean stage')
            model=subprocess.check_output(['nvidia-smi','--query-gpu=name','--format=csv,noheader'],text=True).strip()
            courier.save(Path('system.json'),dict(gpu=model,available_cores=len(os.sched_getaffinity(0))))
            stream_solve.run(cues,workers,timeout=600,streams=streams,overlay=overlay,report=Path('solver.json'))
    result=verify(key,courier.WORK/key,travel=travel)
    result['system']=courier.read(Path('system.json'))
    courier.save(Path('batch.json'),result)
    print('Verified',result['title'],result['elapsed'],'seconds on',result['streams'],'real readers,',
          result['workers'],'workers',result['tests']['swing']['strikes'],'strikes',flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('folder',type=Path)
    p.add_argument('key')
    p.add_argument('--streams',type=int,default=1)
    p.add_argument('--workers',type=int,default=12)
    p.add_argument('--audit',action='store_true')
    p.add_argument('--overlay',action='store_true')
    p.add_argument('--travel',action='store_true',help='Include current slide, wall climb and steering footage')
    run(**vars(p.parse_args()))
