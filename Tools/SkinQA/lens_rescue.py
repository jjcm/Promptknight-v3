"""Test one conditional retake per weak multi-legged action, with two retakes per slate.

Use new random seeds, two unseen actions and the four-step production recipe.
Never change the published worker, the queue, the approved film or the thresholds.
"""
import argparse
import contextlib
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
import crawler_lens as lens
from lens_report import PAIRS,check_take,counts,require,sealed
import study

MOVES=('walk','run','sprint','reverse','right','left','crouch_walk')
REPEATS=(1,2,3)
LIMIT=2


def seed(slug,run,action):
    require(slug in PAIRS and run in REPEATS and action in MOVES,'Unsupported rescue shot')
    return int(hashlib.sha256(f'lens-replay-v1/{slug}/{run}/{action}'.encode()).hexdigest()[:7],16)


def ok(t):
    return not (t['suspect'] or t['issues'])


def shortlist(takes):
    """Use only the source measurements. Protect a good clip even if another looks sharper."""
    require(len(takes)==len(MOVES) and {t['action'] for t in takes}==set(MOVES),
            'A complete first pass is required')
    def order(t):
        risk=set(t['issues'])
        return (-int(t['suspect'] or 'still' in risk),-int(bool(risk & {'lost','edge','scale'})),
                -len(risk),-t['weak']-t['clip']-t['zoom'],-t['motion']['cycle_error'],t['action'])
    return [t['action'] for t in sorted((t for t in takes if not ok(t)),key=order)[:LIMIT]]


def adopt(before,after):
    require((before['seed'],before['action'],before['motion']['height_cm'])==
            (after['seed'],after['action'],after['motion']['height_cm']),'Unmatched retake')
    def worst(t):return max(t['front_px'],t['side_px'])
    return (not ok(before) and ok(after) and after['motion']['footfalls']>=2
            and worst(after)<=max(4.,worst(before)*1.25)
            and after['weighted']<=max(5.,before['weighted']*1.25))


def cue_for(key,rig,slug,run,action,redo):
    import direct
    source=direct.cue(key,rig,action,0)
    require(not source['loop_pose'] and source['ref']=='ref.png','Primary direction or plate changed')
    return dict(source,name=action+'_v'+str((50 if redo else 40)+run),seed=seed(slug,run,action),
                prompt=lens.locked(rig,action) if redo else source['prompt'])


def plan(key,rig,slug,requested,redo):
    import filmwire,footage
    base=Path('runs')/key
    cues=[]
    record={}
    for run,actions in requested.items():
        for action in actions:
            take=cue_for(key,rig,slug,run,action,redo)
            path=base/'cues'/(take['name']+'.json')
            lens.immutable(path,take)
            filmwire.check(footage.take_name(path),(base/'ref'/take['ref']).read_bytes())
            record[path.stem]=lens.digest(path)
            cues.append(path)
    lens.immutable(Path('second.json' if redo else 'first.json'),record)
    return cues


def scan(key,rig,slug,cues,redo,receipt):
    import filmwire,footage
    folder=Path('runs')/key
    target='second' if redo else 'first'
    record=lens.read(Path(target+'.json'))
    require(filmwire.steps()==4 and len(record)==len(cues),'Incomplete four-step batch')
    if not cues:return []
    result=lens.observe(key,rig,cues,set(MOVES))
    require(result['reader']==receipt['model'],'Reader mismatch')
    for cue,t in zip(cues,result['takes'],strict=True):
        movie=folder/'films'/(cue.stem+'.mp4')
        delivery=lens.read(movie.with_suffix('.json'))
        require(not movie.is_symlink() and record[cue.stem]==lens.digest(cue)
                and footage.delivered(cue) and delivery.get('steps')==4 and 'imported' not in delivery,
                'Incomplete local four-step receipt')
        n=int(cue.stem.split('_v')[-1])-(50 if redo else 40)
        require(t['seed']==seed(slug,n,t['action']),'Seed drift')
        t.update(run=n,mode='locked' if redo else 'original',movie=lens.digest(movie))
        check_take(t,PAIRS[slug],MOVES)
    lens.immutable(Path(target+'-results.json'),result)
    return result['takes']


def capture(forge,root,slug,execute):
    import courier,produce
    require(courier.ROOT==forge and courier.WORK.is_dir(),'Need the original pinned worker')
    source=study.private(root/'confirm'/slug)
    folder=study.private(root/'rescue'/slug)
    with contextlib.chdir(folder),Path('study.lock').open('a') as guard:
        fcntl.flock(guard,fcntl.LOCK_EX|fcntl.LOCK_NB)
        key,rig,_=lens.prepare(forge,slug)
        lens.reuse_reader(source,key,slug,produce.GENERATOR)
        _,receipt=lens.reader_for(key,slug,produce.GENERATOR)
        first=plan(key,rig,slug,{n:MOVES for n in REPEATS},False)
        print('Prepared',len(first),'new first takes for',slug,flush=True)
        if not execute:return
        lens.private_capture(forge,folder,key,rig,first)
        initial=scan(key,rig,slug,first,False,receipt)
        requested={n:shortlist([t for t in initial if t['run']==n]) for n in REPEATS}
        second=plan(key,rig,slug,requested,True)
        print('Selected',len(second),'retakes on original verdicts only',flush=True)
        if second:lens.private_capture(forge,folder,key,rig,second)
        scan(key,rig,slug,second,True,receipt)
        # Check both slates after the last solve, including after a restart.
        lens.prepare(forge,slug)
        scan(key,rig,slug,first,False,receipt)
        names=['first.json','second.json','first-results.json']
        if second:names.append('second-results.json')
        lens.immutable(Path('verified.json'),dict(v=1,fixture=slug,steps=4,limit=LIMIT,
                       files={name:lens.digest(Path(name)) for name in names}))
        print('Finished',slug,flush=True)


def validate(folder,slug):
    """Recreate the decision without trusting a saved pass flag or an edited clip."""
    original,base_movies=sealed(folder/'confirm',slug,4)
    used=set(base_movies.values())
    seen={t['seed'] for t in original['takes']}
    root=folder/'rescue'/slug
    receipt=lens.read(root/'verified.json')
    require(receipt['fixture']==slug and receipt['v']==1 and receipt['limit']==LIMIT
            and receipt['steps']==4,'Unknown validation recipe')
    files=receipt['files']
    def read(name):
        item=lens.read(root/name)
        require(lens.digest(root/name)==files.get(name),'Unverified trial file')
        return item

    def collect(batch,expected):
        manifest=read(batch+'.json')
        require(set(manifest)==set(expected) and
                all(re.fullmatch('[a-f0-9]{64}',v) for v in manifest.values()),'Unplanned take')
        if not expected:return {}
        r=read(batch+'-results.json')
        require(r['v']==1 and r['reader']==original['reader'] and r['camera']==original['camera'],
                'The rig, reader or camera changed')
        result={}
        for t in r['takes']:
            check_take(t,PAIRS[slug],MOVES)
            k=t['run'],t['action']
            require(type(k[0]) is int and k in expected.values() and k not in result,
                    'Unexpected trial or duplicate')
            require(t['seed']==seed(slug,*k) and t['seed'] not in seen,'Reused or unmatched seed')
            require(t['mode']==('original' if batch=='first' else 'locked'),'Wrong camera')
            require(re.fullmatch('[a-f0-9]{64}',t['movie']) and t['movie'] not in used,
                    'Reused or invalid film')
            used.add(t['movie'])
            result[k]=t
        require(len(result)==len(expected),'Missing measurements')
        return result

    primary=collect('first',{f'{a}_v{40+n}':(n,a) for n in REPEATS for a in MOVES})
    require(len({t['seed'] for t in primary.values()})==len(primary),'Duplicate first-take seed')
    require(len({t['motion']['height_cm'] for t in primary.values()}|
                {t['motion']['height_cm'] for t in original['takes'] if 'motion' in t})==1,'Changed rig size')
    requests={n:shortlist([primary[n,a] for a in MOVES]) for n in REPEATS}
    retry=collect('second',{f'{a}_v{50+n}':(n,a) for n in REPEATS for a in requests[n]})
    expected={'first.json','second.json','first-results.json'}
    if retry:expected.add('second-results.json')
    require(set(files)==expected and (root/'second-results.json').exists()==bool(retry),
            'Unexpected or stale validation report')
    return [(primary[k],retry.get(k)) for k in sorted(primary)],lens.digest(root/'verified.json')


def outcomes(pairs):
    source=[a for a,_ in pairs]
    chosen=[b if b and adopt(a,b) else a for a,b in pairs]
    return dict(primary=counts(source,MOVES),selected=counts(chosen,MOVES),
                tried=sum(b is not None for _,b in pairs),
                selected_retakes=sum(a is not b for a,b in zip(source,chosen)),
                passed_before=sum(map(ok,source)),passed_after=sum(map(ok,chosen)),
                regressed=sum(ok(a) and not ok(b) for a,b in zip(source,chosen)))


def by_move(pairs):
    """Keep the held-out results visible even when one common action dominates."""
    record={}
    for name in MOVES:
        group=[(a,b) for a,b in pairs if a['action']==name]
        before=sum(ok(a) for a,_ in group)
        extra=sum(b is not None for _,b in group)
        accepted=sum(b is not None and adopt(a,b) for a,b in group)
        record[name]=dict(count=len(group),passed_before=before,
                          tried=extra,passed_after=before+accepted)
    return record


def report(root):
    batches={s:validate(root,s) for s in PAIRS}
    joined=[pair for pairs,_ in batches.values() for pair in pairs]
    return dict(limit=LIMIT,repeat_count=len(REPEATS),sampler_steps=4,
                total=outcomes(joined),by_action=by_move(joined),
                unseen_actions=outcomes([(a,b) for a,b in joined if a['action'] not in lens.TRAVEL]),
                by_fixture={s:dict(receipt=digest,**outcomes(pairs)) for s,(pairs,digest) in batches.items()})


def main():
    os.umask(0o077)
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('fixture',choices=tuple(PAIRS),nargs='?')
    p.add_argument('--forge',type=Path)
    p.add_argument('--root',type=Path,required=True)
    p.add_argument('--run',action='store_true')
    p.add_argument('--report',action='store_true')
    args=p.parse_args()
    if args.report:
        if args.fixture or args.forge or args.run:p.error('Use only --root and --report')
        print(json.dumps(report(args.root),indent=2,allow_nan=False))
        return
    if not args.fixture or not args.forge:p.error('Capture needs a fixture and --forge')
    study.offline()
    os.environ['NIGHT_H3_STEPS']='4'
    forge=args.forge.resolve(strict=True)
    sys.path.insert(0,str(forge/'Tools/Forge'))
    root=study.private(args.root).resolve(strict=True)
    require(all(root!=d and root not in d.parents and d not in root.parents for d in
                (forge,forge.parent/'jobs')),'Use the separate study folder')
    capture(forge,root,args.fixture,args.run)


if __name__=='__main__':main()
