"""Can we avoid the sprint retake altogether? Use only the pinned offline film kit.

The decision and all twelve paired seeds for each fixture are fixed before filming.
Screen both views of the unedited take, then check that the solved sprint can loop.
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
import lens_report as measure
import lens_rescue as rescue
from lens_report import PAIRS, require
import study

TRIALS=12
MODES=('original','locked')


def pairs(slug):
    for n in range(TRIALS):
        s=hashlib.sha256(f'pk-sprint-1/{slug}/{n}'.encode()).hexdigest()
        for take in (n%2,1-n%2):
            # Alternate recording order on successive pairs.
            yield f'sprint_v{60+n*2+take}',n,MODES[take],int(s[:7],16)


def slate(key,rig,slug):
    import direct
    primary=direct.cue(key,rig,'sprint',0)
    other=lens.locked(rig,'sprint')
    require(primary['ref']=='ref.png' and primary['loop_pose'] is False
            and primary['prompt']!=other,'Baseline or opening pose changed')
    for name,_,mode,n in pairs(slug):
        yield dict(primary,name=name,seed=n,prompt=primary['prompt'] if mode=='original' else other)


def capture(forge,root,slug,run):
    import courier,filmwire,footage,produce
    require(courier.ROOT==forge and courier.WORK.is_dir() and filmwire.steps()==4,
            'Require original rig and local four-step sampler')
    ref=study.private(root/'confirm'/slug)
    folder=study.private(root/'sprint'/slug)
    with contextlib.chdir(folder),Path('study.lock').open('a') as guard:
        fcntl.flock(guard,fcntl.LOCK_EX|fcntl.LOCK_NB)
        key,rig,_=lens.prepare(forge,slug)
        lens.reuse_reader(ref,key,slug,produce.GENERATOR)
        _,receipt=lens.reader_for(key,slug,produce.GENERATOR)
        work=Path('runs')/key
        script=list(slate(key,rig,slug))
        cues=[]
        for line in script:
            dest=work/'cues'/(line['name']+'.json')
            lens.immutable(dest,line)
            filmwire.check(footage.take_name(dest),(work/'ref'/line['ref']).read_bytes())
            cues.append(dest)
        book={c.stem:lens.digest(c) for c in cues}
        lens.immutable(Path('sprint-cues.json'),book)
        print('Prepared',len(book),'sprint shots for',slug,flush=True)
        if not run:return
        lens.private_capture(forge,folder,key,rig,cues)
        result=lens.observe(key,rig,cues)
        require(result['reader']==receipt['model'],'Changed reader')
        for path,t,(name,i,mode,seed) in zip(cues,result['takes'],pairs(slug),strict=True):
            film=work/'films'/(name+'.mp4')
            stamp=lens.read(film.with_suffix('.json'))
            require(not film.is_symlink() and path.stem==name and book[name]==lens.digest(path)
                    and footage.delivered(path) and stamp.get('steps')==4 and 'imported' not in stamp
                    and t['seed']==seed,'Changed or incomplete shot')
            t.update(movie=lens.digest(film),pair=i,mode=mode,label=name)
            measure.check_take(t,PAIRS[slug])
        lens.prepare(forge,slug)
        lens.immutable(Path('sprint-results.json'),result)
        lens.immutable(Path('verified.json'),dict(v=1,steps=4,fixture=slug,
                       plan=lens.digest(Path('sprint-cues.json')),results=lens.digest(Path('sprint-results.json'))))
        print('Completed',slug,flush=True)


def matched(slug,report,book,ref,used,seeds):
    require(report['v']==1 and report['camera']==ref['camera']
            and report['reader']==ref['reader'],'Trial changed the calibrated views or tracker')
    expected={name:(n,mode,s) for name,n,mode,s in pairs(slug)}
    require(set(expected)==set(book) and len(set(book.values()))==len(expected)
            and all(re.fullmatch('[a-f0-9]{64}',v) for v in book.values()),'Unmatched or duplicate directions')
    require(len({s for _,_,s in expected.values()})==TRIALS,'Random seed repeated')
    records={}
    scale=next(t['motion']['height_cm'] for t in ref['takes'] if t['action']=='sprint')
    for t in report['takes']:
        measure.check_take(t,PAIRS[slug])
        require(t['action']=='sprint' and t['motion']['height_cm']==scale,'Changed action or scale')
        require(type(t['pair']) is int and t['label'] in expected and t['seed'] not in seeds
                and (t['pair'],t['mode'],t['seed'])==expected.pop(t['label']),'Invalid pair, mode or seed')
        require(re.fullmatch('[a-f0-9]{64}',t['movie']) and t['movie'] not in used,'Reused or invalid take')
        used.add(t['movie'])
        records[t['pair'],t['mode']]=t
    require(not expected,'Missing comparison take')
    return [(records[n,'original'],records[n,'locked']) for n in range(TRIALS)]


def assess(group):
    pairs=[]
    for a,b in group:
        # Sprint needs a real interval between contacts even on an otherwise clean plate.
        pairs.append(tuple(dict(t,suspect=t['suspect'] or t['motion']['footfalls']<2) for t in (a,b)))
    row=measure.paired(pairs,MODES)
    a,b=(row[k] for k in MODES)
    row['supports_change']=bool(len(group)==TRIALS and row['cleared']-row['regressed']>=2
            and row['regressed']<=1 and b['clipped']<=a['clipped'] and b['still']==0
            and b['weighted_px']<=max(5.,1.2*a['weighted_px'])
            and b['worse_view_px']<=max(4.,1.2*a['worse_view_px'])
            and b['lost_pads']-a['lost_pads']<=.01*b['pad_frames'])
    return row


def report(root):
    stats={}
    for slug in PAIRS:
        d=root/'sprint'/slug
        record=lens.read(d/'verified.json')
        a,b=d/'sprint-cues.json',d/'sprint-results.json'
        require(record==dict(v=1,fixture=slug,steps=4,plan=lens.digest(a),results=lens.digest(b)),
                'Changed batch')
        ref,prior=measure.sealed(root/'confirm',slug,4)
        trial,_=rescue.validate(root,slug)
        old=ref['takes']+[x for pair in trial for x in pair if x]
        used=set(prior.values())|{t['movie'] for t in old if 'movie' in t}
        pairs=matched(slug,lens.read(b),lens.read(a),ref,used,{t['seed'] for t in old})
        stats[slug]=dict(receipt=lens.digest(d/'verified.json'),**assess(pairs))
    return dict(v=1,steps=4,pairs_per_body=TRIALS,fixtures=stats,
                both_support_change=all(x['supports_change'] for x in stats.values()))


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
