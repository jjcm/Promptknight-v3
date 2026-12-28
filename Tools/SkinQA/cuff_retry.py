"""Rerun actual two-handed clearance on synthetic recordings without filming."""
from contextlib import chdir
import argparse
import fcntl
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time

SCRIPT=Path(__file__).resolve()
FORGE=SCRIPT.parents[2]
sys.path[:0]=[str(SCRIPT.parent),str(FORGE/'Tools/Forge')]
import study
import hammer_review as review
import courier

ACTORS={'chicken':'spur','wizard':'drape','fridge':'hinge','gorilla':''}
WINDUP={'mushroom':'cap','wizard':'drape','fridge':'hinge','gorilla':''}


def check():
    if study.reserve(courier.WORK):raise InterruptedError('Player work takes priority')


def stats(info):
    rows=info['strikes']
    return dict(clean=review.quality(info),swings=len(rows),handle_min_cm=round(min(r['handle'][0] for r in rows),5),
                bell_min_cm=round(min(r['bell'][0] for r in rows),5),
                joint_peak_deg=round(max(r['maxJointStep'] for r in rows),5),
                wrist_error_cm=round(max(r['maxSlip'] for r in rows),5),
                floor_min_cm=round(min(r['minFloor'] for r in rows),5),
                bad_grip=max(r['badGrip'] for r in rows),opposed=bool(info.get('opposed_grip')))


def compare(actor,key,selected):
    import hammer_clear
    result={}
    for take in review.TAKES if selected is None else (selected['take'],):
        check()
        record=review.evidence(key,take)
        after=review.measure_grip(key,take)
        if record!=review.evidence(key,take) or after['film']!=record['film'] or after['motion']!=record['motion']:
            raise ValueError('Tracking or film changed')
        if selected is not None:
            if (not review.quality(after) or after.get('opposed_grip') or 'windup_pitch_rad' in after or
                    selected['performance']!=after['performance']):
                raise ValueError('A control motion changed')
            result[take]=dict(replayed=stats(after),identical=True)
            continue
        check()
        first=hammer_clear.measure(key,take,180000,save=False)
        if actor=='mushroom':
            if (not review.head_obstruction(first) or review.quality(first)
                    or after.get('windup_pitch_rad')!=.70
                    or [r['beat'] for r in first['strikes']]!=[r['beat'] for r in after['strikes']]):
                raise ValueError('Unverified wind-up')
            result[take]=dict(previous=stats(first),replayed=stats(after),unchanged_beats=True,
                              windup_pitch_rad=after['windup_pitch_rad'])
            continue
        cuffs=review.cuff_sides(first)
        if 'R' not in cuffs:raise ValueError('Unknown start condition')
        before=hammer_clear.measure(key,take,180000,save=False,cuffs=cuffs)
        if (not before.get('both_cuffs') or review.quality(before) or
                not review.quality(after) or not after.get('opposed_grip')
                or [r['beat'] for r in before['strikes']]!=[r['beat'] for r in after['strikes']]):
            raise ValueError('Unverified correction')
        result[take]=dict(previous=stats(before),replayed=stats(after),unchanged_beats=True)
    if actor=='mushroom' and not any(q['replayed']['clean'] for q in result.values()):
        raise ValueError('Unresolved helmet')
    return result


def collect(root,actor,suffix):
    pending_actor=actor in ('chicken','mushroom')
    source=study.private(root/('recovered' if pending_actor else 'cases')/(actor+suffix))
    req=courier.spec(study.request(study.cases()[actor]))
    key=req['id']
    with (source/'study.lock').open('rb') as lock,tempfile.TemporaryDirectory(dir=root) as trial:
        fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
        check()
        if (courier.read(source/'request.json')!=req or (source/'reference.jpg').exists() or
                courier.read(source/'tracking.json')['actor']!=key):
            raise ValueError('Use original synthetic inputs only')
        with chdir(source):
            if pending_actor:
                if courier.read(Path('state.json'))['stage']!='track':
                    raise ValueError('Use a retained copy of the failed camera stage')
                pending=courier.read(Path('runs')/key/'hammer.json')
                if pending['selected'] or pending['count']!=0 or len(pending['attempts'])!=3:
                    raise ValueError('Expected three uncleared clips')
                selected=None
            else:
                _,selected=review.selected(key)
        with chdir(trial):
            for part in ('Binds','assets'):Path(part).symlink_to(source/part)
            shutil.copyfile(source/'tracking.json','tracking.json')
            folder=Path('runs')/key
            folder.mkdir(parents=True)
            for part in ('ref','films','cues'):(folder/part).symlink_to(source/folder/part)
            for clip in (source/folder/'clips').glob('swing*'):
                shutil.copytree(clip,folder/'clips'/clip.name)
            return compare(actor,key,selected)


def run(root,windup=False):
    root=study.private(root.resolve(strict=True))
    if (courier.ROOT!=FORGE or not courier.WORK.is_dir() or
            any(root==p or root in p.parents or p in root.parents for p in (FORGE,courier.WORK))):
        raise ValueError('Use a pinned Forge and private study')
    results=dict(new_films=0,cpu_only=True,cases={})
    for actor,suffix in (WINDUP if windup else ACTORS).items():
        results['cases'][actor]=collect(root,actor,suffix)
        print(actor,'passed',flush=True)
    prefix='windup-retry-' if windup else 'cuff-retry-'
    path=study.private(root/'replays')/(prefix+str(time.time_ns())+'.json')
    with path.open('x') as out:json.dump(results,out,allow_nan=False,indent=2)
    print('Measured',path.name,flush=True)


if __name__=='__main__':
    os.umask(0o077)
    study.offline()
    os.environ['CUDA_VISIBLE_DEVICES']='-1'
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('--windup',action='store_true')
    args=parser.parse_args()
    run(args.root,args.windup)
