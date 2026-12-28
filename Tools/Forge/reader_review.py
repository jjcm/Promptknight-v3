"""Re-read exactly the original local takes with a candidate reader.

Never write to the original production. Both readers must use the same body,
training family and film bytes. Differences between two fits are diagnostics,
not an independent estimate of error on a generated video.
"""
import argparse
import fcntl
import os
import re
from pathlib import Path
import shutil

import numpy as np
import camera_check
import direct
import footage
import hammer_review
import process
import replay
from courier import WORK, read, save, validate

HERE=Path(replay.__file__).resolve().parent


def distribution(items):
    x=np.concatenate(items)
    if not len(x) or not np.isfinite(x).all():raise ValueError('Invalid observations')
    return dict(zip(('median','p90','p95','p99','max'),np.round(np.percentile(x,[50,90,95,99,100]),4).tolist()))


def comparison(key,source=None):
    origin=source if source is not None else WORK/key
    root=Path('runs')/key
    base=origin/root
    trial=read(Path('tracking.json'))
    teacher=read(origin/'tracking.json')
    checks=read(Path('solver.json'))
    hammer=(base/'hammer.json').is_file()
    count=len(direct.ACTIONS)+int(hammer)
    if checks['reader']!=trial['model'] or checks['reused'] or len(checks['rows'])!=count:
        raise ValueError('Each take needs a fresh solve')
    names={k['take']:k for k in checks['rows']}
    expected=set(direct.ACTIONS)
    strike=None
    if hammer:
        previous=read(base/'hammer.json')['selected']
        expected.add(previous['take'])
        hammer_review.review(key,final=True)
        _,present=hammer_review.selected(key)
        if (any(previous[field]!=present[field] for field in ('take','film','surface','reference'))
              or present['reader']!=trial['model'] or len(present['strikes'])<len(previous['strikes'])):
            raise ValueError('Hammer regression or source mismatch')
        strike=dict(take=present['take'],film=present['film'],strikes=len(present['strikes']),
                    before=previous['performance'],after=present['performance'])
    if set(names)!=expected or sum(t['tracks']for t in names.values())!=51:
        raise ValueError('Expected all 51 animation clips')
    rows=[]
    directions=[]
    disagreements=[]
    claw_paths=[]
    avatar=read(origin/'Binds/Local'/key/'rig.json')
    sockets=avatar['aux'].get('claws',{}).get('sockets')
    for take in direct.ACTIONS:
        old=camera_check.evaluate(origin,key,take)
        new=camera_check.evaluate(Path.cwd(),key,take)
        if old['film']!=new['film'] or new['film']!=names[take]['film']:
            raise ValueError('Different footage for '+take)
        if old['reader']!=teacher['model'] or new['reader']!=trial['model']:
            raise ValueError('Unexpected reader for '+take)
        # Both fits use the original profile clock. Compare in body space
        # to separate registration/scale from the limbs' articulation.
        f=Path('clips')/take/'fit.npz'
        with np.load(root/f)as a,np.load(base/f)as b:
            for name in ['points','keys']:
                if a[name].shape!=b[name].shape:raise ValueError('Geometry mismatch')
            if a['keys'].tolist()!=b['keys'].tolist():raise ValueError('Joint order')
            if sockets:
                def handles(fit):
                    p=fit['positions']
                    r=fit['rotations']
                    def one(index,side):
                        i=avatar['names'].index('claw'+side)
                        return p[:,i]-p[:,0]+r[:,i]@np.asarray(sockets[index][:3])
                    return np.stack([one(0,'R'),one(1,'L')],1)
                grip_cm=np.linalg.norm(handles(a)-handles(b),axis=2).ravel()
                claw_paths.append(grip_cm)
            delta=a['points']-b['points']
            relative=np.linalg.norm(delta-delta[:,:1],axis=2)[:,1:].ravel()
            d=np.linalg.norm(delta,axis=2).ravel()
            disagreements.append(d)
            directions.append(relative)
        fields=('front_px','side_px','low_confidence','weighted','score','suspect')
        def trim(v):return {k:v[k]for k in fields}
        rows.append(dict(action=take,film=old['film'],before=trim(old),after=trim(new),
                         body_relative_cm=distribution([relative]),absolute_cm=distribution([d]),
                         grips_cm=distribution([grip_cm]) if sockets else None))
    def summary(k):
        return dict(cameras_px=distribution([np.array([x[k][o+'_px'] for o in ['front','side']]) for x in rows]),
                    score=distribution([np.array([x[k]['score']for x in rows])]),
                    flagged=[x['action']for x in rows if x[k]['suspect']])
    return dict(actor=key,family=trial['family'],initial=trial['initial'],
            before=teacher['model'],after=trial['model'],reference=summary('before'),
            trial=summary('after'),takes=len(names),clips=51,seconds=checks['elapsed'],
            absolute_cm=distribution(disagreements),body_relative_cm=distribution(directions),rows=rows,hammer=strike,
            grips_cm=distribution(claw_paths) if claw_paths else None)


def run(workspace,key,net,workers,study=None):
    net=net.resolve(strict=True)
    origin=WORK/key
    if study is not None:
        if not re.fullmatch(r'[a-z0-9_]{1,36}',study):raise ValueError('Unknown study')
        origin=WORK.parent/'studies/reshoots'/study
        if origin.is_symlink() or read(origin/'spec.json')['id']!=key:raise ValueError('Mismatched study')
    if workspace.resolve().is_relative_to(origin.resolve()):raise ValueError('Read-only study')
    if workspace.resolve().is_relative_to(WORK.resolve()):raise ValueError('Use an isolated workspace')
    workspace.mkdir(parents=True,exist_ok=False)
    os.chdir(workspace)
    replay.stage(key,hammer=(origin/'runs'/key/'hammer.json').is_file(),source=origin)
    record=read(Path('tracking.json'))
    if net.name!=record['family']+'.pt':raise ValueError('Training family mismatch')
    output=Path('Readers')/net.name
    if not output.is_file() or not record.get('initial') or record['model']!=footage.digest(output):
        raise ValueError('Unverified original reader')
    record['model']=footage.digest(net)
    shutil.copyfile(net,output)
    save(Path('tracking.json'),record)
    with (WORK/'production.lock').open('a')as guard:
        fcntl.flock(guard,fcntl.LOCK_EX|fcntl.LOCK_NB)
        if process.free_vram()<20000:raise RuntimeError('Busy GPU')
        replay.run(HERE/'stream_solve.py','session.list','--report','solver.json',
                   '--workers',str(workers),'--without-overlay')
    result=comparison(key,origin)
    save(Path('comparison.json'),result)
    for field in ['reference','trial','body_relative_cm','seconds']:print(field,result[field],flush=True)


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('workspace',type=Path)
    ap.add_argument('key')
    ap.add_argument('model',type=Path)
    ap.add_argument('--workers',type=int,default=9)
    ap.add_argument('--study',help='Name of a finished, isolated reshoot of this same actor')
    args=ap.parse_args()
    os.umask(0o077)
    run(args.workspace,validate(dict(id=args.key)),args.model,args.workers,args.study)
