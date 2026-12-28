"""Measure whether reusing a bind-edge sample changes any cut audit.

Read-only. This runner accepts only the archived synthetic study and emits
aggregate timings and verification counts. No camera or GPU work.
"""
import argparse
import json
import os
from pathlib import Path
import sys
import time

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import study
sys.path.insert(0,str(HERE.parent/'Forge'))
from inspect_motion import audit, audit_actions, load_clip, pose


def measure(root,label):
    source=root.resolve(strict=True)
    item=study.cases()[label]
    request=json.loads((source/'request.json').read_bytes())
    if request!=dict(study.request(item),rig='auto') or (source/'reference.jpg').exists():
        raise ValueError('Only archived synthetic actors can be measured here')
    key=request['id']
    bind=json.loads((source/'assets'/key/'creature.json').read_bytes())['bind']
    if (source/bind).resolve()!=(source/'Binds/Local'/key).resolve():
        raise ValueError('Use a local archived bind')
    folder=source/'runs'/key/'cut'
    names=sorted(f.stem for f in folder.glob('*.json'))
    if len(names)!=51:
        raise ValueError('Missing archived actions')
    timings={'direct':[],'shared':[]}
    expected=None
    old=Path.cwd()
    order=('direct','shared','shared','direct')
    try:
        os.chdir(source)
        for mode in order:
            actor=pose.Actor(bind)
            t=time.perf_counter()
            if mode=='shared':
                rows=dict(audit_actions(actor,folder,names))
            else:
                rows={n:audit(load_clip(actor,folder,n)) for n in names}
            elapsed=time.perf_counter()-t
            if list(rows)!=names or any('edge_length_ratio' not in rows[k] for k in names):
                raise ValueError('Incomplete motion QA')
            data=json.dumps(rows,allow_nan=False)
            if expected is None:
                expected=data
            elif expected!=data:
                raise ValueError('Changed audit')
            timings[mode].append(round(elapsed,3))
    finally:
        os.chdir(old)
    return dict(case=label,actions=len(names),different=0,ordered_runs=order,seconds=timings)


def hand_audits(source,label,folder):
    """Compare final moving hand contact against the whole 51-action cut."""
    import gc
    import io
    import shutil
    from contextlib import redirect_stdout
    from tempfile import TemporaryDirectory
    import test_touch,palmfit,contact_fields

    # measure() already established actor, bind and take counts.
    actor=study.request(study.cases()[label])['id']
    seconds={'direct':[],'mapped':[]}
    order=('direct','mapped','mapped','direct')
    saved=Path.cwd()
    previous=os.environ.get('NIGHT_GRIP_FIELDS')
    expected=None
    with TemporaryDirectory(dir=folder.parent) as name:
        tmp=Path(name)
        for item in ('Binds','assets',Path('runs')/actor/'cut'):
            shutil.copytree(source/item,tmp/item)
        try:
            os.chdir(tmp)
            for mode in order:
                os.environ['NIGHT_GRIP_FIELDS']=str(folder if mode=='mapped' else tmp/'disabled')
                if bool(contact_fields.directory())!=(mode=='mapped'):
                    raise ValueError('Check the owner and permissions on the volume directory')
                palmfit.shell.cache_clear()
                palmfit.part.cache_clear()
                gc.collect()
                with redirect_stdout(io.StringIO()):
                    t=time.perf_counter()
                    test_touch.run(actor,'cut')
                    seconds[mode].append(round(time.perf_counter()-t,3))
                result=(tmp/'runs'/actor/'cut_grips.json').read_bytes()
                if expected is None:expected=result
                elif expected!=result:raise ValueError('Moving hand measurements changed')
                if palmfit.part.cache_info().misses!=15:
                    raise ValueError('Expected to see all five weapons and their moving parts')
        finally:
            os.chdir(saved)
            if previous is None:os.environ.pop('NIGHT_GRIP_FIELDS',None)
            else:os.environ['NIGHT_GRIP_FIELDS']=previous
    rows=json.loads(expected)
    if len(rows)!=31:raise ValueError('Use a full armed biped performance')
    return dict(actions=len(rows),frames=sum(v['frames'] for v in rows.values()),
                different=0,ordered_runs=order,seconds=seconds)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('--label',choices=study.cases(),default='wizard')
    parser.add_argument('--fields',type=Path,help='Measure moving hand audits on an armed biped')
    args=parser.parse_args()
    os.umask(0o077)
    result=measure(args.folder,args.label)
    if args.fields:
        result['hand_audits']=hand_audits(args.folder.resolve(),args.label,args.fields.resolve(strict=True))
    print(json.dumps(result,indent=2))
