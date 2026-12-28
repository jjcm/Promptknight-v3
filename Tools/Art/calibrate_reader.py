"""Replay a completed Sabin shoot with the shorter, opt-in training schedule.

Use a new folder and the same camera bytes, training examples and initial
weights. No changes to the original job, studio, or live reader selection.
"""
import argparse
import fcntl
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time


def run():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('release',type=Path)
    parser.add_argument('actor')
    parser.add_argument('label')
    parser.add_argument('--study')
    parser.add_argument('--workers',type=int,default=9)
    opts=parser.parse_args()
    os.umask(0o077)
    release=opts.release.resolve(strict=True)
    base=release.parent
    tools=release/'Tools/Forge'
    sys.path.insert(0,str(tools))
    import process
    import courier
    import footage
    import reader_review
    from courier import read,save,WORK
    if not 1<=opts.workers<=16 or not re.fullmatch(r'[a-z0-9_]{1,36}',opts.label):raise ValueError('Invalid calibration options')
    actor=courier.validate(dict(id=opts.actor))
    if WORK.resolve()!=(base/'jobs').resolve():raise ValueError('Unrecognized stage')
    original=WORK/actor
    if opts.study:
        if not re.fullmatch(r'[a-z0-9_]{1,36}',opts.study):raise ValueError('Invalid study name')
        original=base/'studies/reshoots'/opts.study
    if original.is_symlink():raise ValueError('Unexpected alias')
    out=base/'studies/readers'/opts.label
    out.mkdir(mode=0o700,parents=True,exist_ok=False)
    with (WORK/'production.lock').open('a') as guard:
        fcntl.flock(guard,fcntl.LOCK_EX)
        state=read(original/'state.json')
        if state['stage']!='ready' or state['generator']!='TRELLIS.2':raise ValueError('Require complete source')
        tracking=read(original/'tracking.json')
        kind=tracking['family']
        if tracking['actor']!=actor or kind not in ('legs6','legs8'):raise ValueError('Wrong training examples')
        folder=original/'Samples'/kind
        net=release/'Readers'/(kind+'.pt')
        dst=out/net.name
        if footage.digest(net)!=tracking['initial']:raise ValueError('Different initial weights')
        previous=read(original/'Readers'/(kind+'.json'))
        if previous['schedule']['name']!='reference':raise ValueError('Need a reference schedule')
        if process.free_vram()<30000:raise RuntimeError('Busy GPU')
        started=time.monotonic()
        env=dict(process.ENV,PYTHONPATH=str(process.CAP),MOCAP_CREATURE=str(original/'assets'/actor))
        args=[process.AM,'-u',tools/'adapt.py',folder,net,dst,'--policy','short','--seed',str(previous['seed'])]
        print('Reading',actor,kind,'from',original.name,flush=True)
        fit=subprocess.run(args,env=env,cwd=out)
        measured=time.monotonic()-started
        if not dst.with_suffix('.json').exists() and not dst.with_suffix('.short.json').exists():fit.check_returncode()
        brief=read(dst.with_suffix('.json' if fit.returncode==0 else '.short.json'))
        if any(previous[k]!=brief[k]for k in ('family','seed','count','validation')):raise ValueError('Validation split mismatch')
        def details(d):
            row=d['after'][d['selected']]
            return dict(passes=len(d['after']),selected=d['selected'],front=row['means']['front'],side=row['means']['side'],
                        p95=row['p95'],goal=d['goal_met'],elapsed=d['after'][-1]['elapsed'])
        report=dict(actor=actor,family=kind,study=opts.study,initial=tracking['initial'],reference=details(previous),
                    trial=details(brief),trial_wall_seconds=measured,split=brief['validation'],seed=brief['seed'])
        save(out/'training.json',report)
        print(json.dumps(report),flush=True)
        fit.check_returncode()
        if not brief['goal_met']:raise ValueError('Rejected short fit')
    reader_review.run(out/'review',actor,dst,opts.workers,opts.study)
    result=read(out/'review/comparison.json')
    if result['before']!=tracking['model'] or result['after']!=footage.digest(dst):raise ValueError('Wrong reader weights')
    print('Read',result['takes'],'takes,',result['clips'],'clips. Claw disagreement in cm',result['grips_cm'],flush=True)


if __name__=='__main__':run()
