"""Replay a completed studio test on Sabin without changing its original files.

Use exactly the selected two-view movies, references, rig and reader. Check
motion array values, not ZIP container timestamps. Compare edited tracks
against a sequential edit on the same revision and with the same weights.
"""
import argparse
import fcntl
import json
import os
from pathlib import Path
import shutil
import subprocess
import time

import numpy as np
import direct
from courier import read,save,validate,WORK
import footage
import process

HERE=Path(__file__).resolve().parent


def compare(files,reference,expected):
    if len(files)!=expected:raise ValueError('Unexpected number of comparison files')
    fields=set()
    neutral=0
    values=0
    for p in sorted(files):
        with np.load(p,allow_pickle=False) as a,np.load(reference(p),allow_pickle=False) as b:
            legacy=p.name=='fit.npz' and 'framing' in a and 'framing' not in b
            if legacy:
                # Older fits predate lens correction. Require a neutral
                # transform in every frame and compare all original fields.
                frame=a['framing']
                if frame.shape!=(len(a['positions']),2) or not np.all(frame==[1.,0.]):
                    raise ValueError('Unexpected lens correction')
                neutral+=1
            if set(a.files)!=set(b.files)|({'framing'} if legacy else set()):
                raise ValueError('Different fields in '+str(p))
            for name in b.files:
                x,y=a[name],b[name]
                if x.dtype!=y.dtype or not np.array_equal(x,y):
                    raise ValueError('Different values for '+name+' in '+str(p))
                values+=x.size
                fields.add(name)
    return dict(count=expected,fields=sorted(fields),values=values,exact=True,legacyNeutral=neutral)


def measured(key):
    if not Path('session.list').exists():raise ValueError('Missing session list')
    root=Path('runs')/key
    src=WORK/key/'runs'/key
    selected={t['action']:t for t in read(src/'selected.json')}
    timing=read(Path('solver.json'))
    if len(timing['rows'])!=36 or timing['reused']:raise ValueError('Require all 36 freshly solved body films')
    if sum(x['tracks'] for x in timing['rows'])!=51:raise ValueError('Incomplete track set')
    for row in timing['rows']:
        if (row['film']!=selected[row['take']]['film'] or
                timing['reader']!=selected[row['take']]['reader']):
            raise ValueError('Different film or pose reader')
    tests={}
    for group,name in [('marks','det'),('poses','fit')]:
        files=list((root/'clips').glob('*/'+name+'.npz'))
        tests[group]=compare(files,lambda p:src/p.relative_to(root),36)
    serial=None
    if Path('serial.json').exists():
        serial=read(Path('serial.json'))['elapsed']
        tests['animations']=compare(list((root/'cut').glob('*.npz')),lambda p:root/'before'/p.name,51)
    changed=[t['action'] for t in read(root/'coverage.json') if t['suspect']]
    polish=read(Path('editor.json'))['elapsed'] if Path('editor.json').exists() else None
    return dict(name=read(Path('spec.json'))['name'],form=read(Path('spec.json'))['rig'],files=tests,
                tracks=51,solver=timing['elapsed'],workers=timing['workers'],steps=timing['steps'],
                lastDetection=max(r['observed'] for r in timing['rows']),
                flagged=changed,polish=polish,serialPolish=serial,reader=timing['reader'],
                shots=[{k:r[k] for k in ('take','observed','complete','film')} for r in timing['rows']])


def run(*args):
    t0=time.monotonic()
    subprocess.run([process.PY,'-u',*args],check=True,env=process.ENV)
    return round(time.monotonic()-t0,3)


def stage(key,*,hammer=False,source=None,travel=False):
    old=source if source is not None else WORK/key
    state=read(old/'state.json')
    if state['stage']!='ready' or state['generator']!='TRELLIS.2':
        raise ValueError('This test requires a finished TRELLIS.2 character')
    if state['result']!=footage.digest(old/'Export'/(key+'.pns')):
        raise ValueError('Unverified source skin')
    for name in ('Binds','Readers','assets'):
        shutil.copytree(old/name,Path(name))
    for name in ('session.list','request.json','tracking.json','spec.json'):
        shutil.copyfile(old/name,Path(name))
    root=Path('runs')/key
    files=[Path(p) for p in Path('session.list').read_text().splitlines() if p]
    actions=set(direct.ACTIONS)
    if hammer:actions.add('swing')
    if travel:
        from stunts import TAKES
        actions.update(TAKES)
    if {f.stem for f in files}!=actions or len(files)!=len(actions):raise ValueError('Wrong action list')
    if hammer:
        # The body cameras keep their committed names after review. A
        # mallet retake keeps its own stem, seed and source digest instead.
        import hammer_review
        chosen=read(old/root/'hammer.json')['selected']['take']
        if chosen not in hammer_review.TAKES:raise ValueError('Unknown swing retake')
        files=[p.with_name(chosen+'.json') if p.stem=='swing' else p for p in files]
        Path('session.list').write_text(''.join(str(p)+'\n' for p in files))
    # Use a clean variant namespace. An archived test can have earlier
    # versions of retake directions beside the final selected cameras.
    shutil.copytree(old/root/'ref',root/'ref')
    for folder in ('cues','films'):(root/folder).mkdir()
    for f in files:
        if f!=root/'cues'/f.name:raise ValueError('Foreign camera')
        for p in [f,root/'films'/f.name,root/'films'/f.with_suffix('.mp4').name]:
            shutil.copyfile(old/p,p)


def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('folder',type=Path,help='A fresh isolated working folder')
    ap.add_argument('--test',help='Explicit ID of a completed in-house test from this project')
    ap.add_argument('--audit-only',action='store_true')
    ap.add_argument('--serial',action='store_true',help='Compare edited animation against the sequential editor')
    args=ap.parse_args()
    os.umask(0o077)
    if args.audit_only:
        if args.test:raise ValueError('Choose a new test or an audit')
        os.chdir(args.folder)
        key=validate(read(Path('request.json')))
        if Path.cwd().is_relative_to(WORK.resolve()):raise ValueError('Use a private replay folder')
    else:
        key=validate({'id':args.test})
        if args.folder.resolve().is_relative_to(WORK.resolve()):raise ValueError('Use a private replay folder')
        args.folder.mkdir(parents=True,exist_ok=False)
        os.chdir(args.folder)
        stage(key)
        with (WORK/'production.lock').open('a') as lock:
            fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
            if process.free_vram()<18000:raise RuntimeError('Busy GPU')
            run(HERE/'stream_solve.py','session.list','--report','solver.json')
        run(HERE/'camera_check.py',key,'--plan','fixes.list')
        run(HERE/'stream_solve.py','session.list','--recut','--report','editor.json')
    if args.serial:
        seconds=run(HERE/'cut.py',key,'--force','--dest','before')
        save(Path('serial.json'),dict(elapsed=seconds))
    report=measured(key)
    save(Path('report.json'),report)
    print(report['name'],report['solver'],'s',list(report['files']),report['flagged'])


if __name__=='__main__':main()
