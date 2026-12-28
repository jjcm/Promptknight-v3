"""Check automatic reader retries on the synthetic biped studies."""
import argparse
import fcntl
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

FORGE=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(FORGE/'Tools/SkinQA'),str(FORGE/'Tools/Forge')]
import priority,study,replay,reader_plan
import production_checkpoint as checkpoint

SLOTS={'wizard':'drape','fridge':'hinge','penguin':'visor','grandma':'',
       'gorilla':'','mushroom':'cap','chicken':'spur'}


def read(path):
    return json.loads(Path(path).read_bytes())


def decision(report):
    plan=reader_plan.choose('people','auto')
    schedule=json.loads(json.dumps(vars(plan)))
    rows=report['after']
    if (report['schedule']!=schedule or report['family']!='people' or
            report['count']!=1728 or report['validation']!=116 or
            report['passes']!=len(rows) or [r['epoch'] for r in rows]!=list(range(len(rows))) or
            not 2<=len(rows)<=5 or len(rows)<=report['selected'] or report['selected']<0):
        raise ValueError('Use the measured short biped schedule')
    passed=any(plan.enough(r['epoch'],r['means'],r['p95']) for r in rows)
    if (passed!=report['goal_met'] or
            any(not 0<a['elapsed']<b['elapsed'] for a,b in zip(rows,rows[1:]))):
        raise ValueError('Stale outcome or invalid interval')
    retry=reader_plan.persistent_biped_error('people','auto',plan,rows[:2])
    cutoff=rows[1]['elapsed']
    return dict(passes=len(rows),goal_met=passed,reroute=retry,
                pass_two_p95=round(rows[1]['p95'],3),
                pass_two_worst_view=round(max(rows[1]['means'].values()),3),
                seconds=round(rows[-1]['elapsed'],3),
                remaining_at_retry_s=round(rows[-1]['elapsed']-cutoff,3) if retry else 0.)


def summary(root):
    results={}
    for alias,suffix in SLOTS.items():
        slot=root/'cases'/(alias+suffix)
        if not (slot/'Readers/people.json').exists():continue
        req=study.request(study.cases()[alias])
        if ((slot/'reference.jpg').exists() or
                any(read(slot/'request.json').get(k)!=v for k,v in req.items())):
            raise ValueError('Use only the private synthetic study')
        path=slot/'Readers/people.short.json'
        q=decision(read(path if path.is_file() else slot/'Readers/people.json'))
        if q['goal_met']==path.is_file():raise ValueError('Missing fallback receipt')
        results[alias]=q
    return dict(probes=results,wrong_early_exits=sum(q['goal_met'] and q['reroute'] for q in results.values()),
                projected_avoided_short_fit_s=round(sum(q['remaining_at_retry_s'] for q in results.values()
                                                      if not q['goal_met']),3),new_films=0)


def retry(root):
    """Exercise the automatic handoff without running another full nine-pass fit."""
    study.offline()
    import courier,produce,process
    root=study.private(root.resolve(strict=True))
    if courier.ROOT!=FORGE or not courier.WORK.is_dir():raise ValueError('Expected a pinned Forge')
    if any(root==p or root in p.parents or p in root.parents for p in (FORGE,courier.WORK)):
        raise ValueError('Use only a private study root')
    if shutil.disk_usage(root).free<32<<30 or shutil.disk_usage(FORGE).free<25<<30:
        raise OSError('Keep headroom for player jobs')
    place=study.private(root/'replays')
    source=root/'cases/fridgehinge'
    item=study.cases()['fridge']
    key=study.request(item)['id']
    with tempfile.TemporaryDirectory(dir=place) as scratch:
        tmp=Path(scratch)
        base=produce.pretrained('people')
        with (source/'study.lock').open('rb') as owner:
            fcntl.flock(owner,fcntl.LOCK_SH|fcntl.LOCK_NB)
            stamp=read(source/'tracking.json')
            if (read(source/'request.json')!=courier.spec(study.request(item)) or
                    (source/'reference.jpg').exists() or source.is_symlink() or
                    stamp['actor']!=key or stamp['family']!='people' or
                    stamp['binding']!=checkpoint.digest(source/'binding.json') or
                    stamp['initial']!=checkpoint.digest(base) or
                    stamp['model']!=checkpoint.digest(source/'Readers/people.pt') or
                    read(source/'state.json')['stage']!='ready'):
                raise ValueError('Use the completed synthetic cabinet')
            proof=decision(read(source/'Readers/people.short.json'))
            if proof['goal_met'] or not proof['reroute'] or proof['passes']!=5:
                raise ValueError('Use the original five-pass failed fit')
            for path in ('request.json','binding.json'):shutil.copyfile(source/path,tmp/path)
            shutil.copytree(source/'Samples/people',tmp/'samples')
            shutil.copytree(source/'assets',tmp/'assets')
        env=dict(produce.ENV,**produce.TRAINENV,MOCAP_CREATURE='assets/'+key)
        args=[produce.AM,'-B','-u',FORGE/'Tools/Forge/adapt.py','samples',base,
              'test.training','--policy','auto','--checkpoint']
        while True:
            with replay.reserve_gpu(courier.WORK,process,41400):
                try:
                    if priority.attempt(args,lambda:study.reserve(courier.WORK),env=env,cwd=tmp,log=tmp/'fit.log'):
                        raise ValueError('Expected a clean handoff to the regular schedule')
                except subprocess.CalledProcessError as error:
                    failure=(tmp/'fit.log').read_text(errors='replace')
                    if error.returncode!=1 or not failure.strip().endswith(
                            'ValueError: Use the full tracking schedule for this actor'):raise
                    break
        remaining=[p.name for p in tmp.glob('test.*')]
        if remaining!=['test.short.json']:raise ValueError('Partial reader survived the handoff')
        trial=decision(read(tmp/'test.short.json'))
        if not trial['reroute'] or trial['passes']!=2 or trial['goal_met']:
            raise ValueError('Unexpected retry criterion')
        result=dict(before=proof,trial=trial,observed_s_difference=round(proof['seconds']-trial['seconds'],3),
                    released_checkpoint=True,new_films=0)
        checkpoint.write(place/f'early-fit-{time.time_ns()}.json',result)
        return result


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('--exercise',action='store_true')
    args=parser.parse_args()
    os.umask(0o077)
    print(json.dumps((retry if args.exercise else summary)(args.root),indent=2,allow_nan=False))
