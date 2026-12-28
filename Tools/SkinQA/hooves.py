"""Replay hoof rotations on the six bundled quadrupeds and compare a held study."""
import argparse
from collections import Counter
import csv
import fcntl
import os
from pathlib import Path
import shutil
import sys
import tempfile
import subprocess

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import combat
from exercise import PROJECT,SAVED,cache_options,cache_env,digest,report,study,write
import night_bundle


def stock(root):
    # Read the installed cast, including alternate starters. Calls use one
    # private settings directory, cache and in-memory derived-data graph.
    cast={}
    for path in sorted((PROJECT/'Content/Wardrobe').glob('*.pns')):
        name,_,bones,tracks,*_=night_bundle.bundle(path)
        if 'frontL' not in [j[0] for j in bones]:continue
        if name!=path.stem or len(tracks)!=51:raise ValueError('Changed shipped quadruped')
        cast[name]=digest(path)
    if len(cast)<6:raise ValueError('Incomplete shipped cast')
    base=study.private(root/'Unreal')
    (SAVED/'QA').mkdir(exist_ok=True,parents=True)
    with (base/'editor.lock').open('a') as guard, tempfile.TemporaryDirectory(
            prefix='skinlab_',dir=SAVED/'QA') as tmp:
        fcntl.flock(guard,fcntl.LOCK_EX)
        cache=Path(tmp)
        tag=cache.name
        target=study.private(base/tag)
        names='+'.join(cast)
        command=[PROJECT/'Tools/ue.sh','exercise','-nullrhi','-NightCheck',*cache_options(cache),
                 '-NightCache='+tag,'-NightCast='+names,'-NightOut='+tag,
                 '-abslog='+str(SAVED/(tag+'.log')),*combat.MODES['drive']]
        write(target/'job.json',dict(mode='hooves',cast=cast))
        print('Private shipped quadruped check',tag,flush=True)
        try:
            with (target/'process.log').open('wb') as log:
                subprocess.run(command,cwd=PROJECT,env=cache_env(cache),stdin=subprocess.DEVNULL,stdout=log,
                               stderr=subprocess.STDOUT,check=True)
        finally:
            for ext in ('.log','.csv'):
                path=SAVED/(tag+ext)
                if path.is_file():shutil.move(path,target/path.name)
        with (target/(tag+'.csv')).open() as stream:
            rows=list(csv.DictReader(stream))
        log=(target/(tag+'.log')).read_text(errors='replace')
        if {r['skin'] for r in rows}!=set(cast):raise ValueError('Wrong drive cast')
        result={}
        for key in cast:
            path=target/(key+'.csv')
            with path.open('w') as stream:
                table=csv.DictWriter(stream,fieldnames=list(rows[0]))
                table.writeheader()
                table.writerows(r for r in rows if r['skin']==key)
            result[key]=combat.drive(path,key,log)
            print(key,result[key]['peaks'],flush=True)
        write(target/'checks.json',result)
        if any(row['failures'] for row in result.values()):raise ValueError('Shipped leg check failed')
        return result


def paired(root,old,new):
    item=study.cases()['giraffe']
    actor=study.request(item)['id']
    def lookup(name):
        if not name.startswith('skinlab_') or name!=Path(name).name:
            raise ValueError('Use the original private Unreal folders')
        base=root/'Unreal'/name
        job=report.read(base/'job.json')
        if job['mode']!='drive' or not job['run'].startswith('giraffe'):
            raise ValueError('Use the same synthetic quadruped')
        suffix=job['run'][len('giraffe'):]
        source=root/'cases'/study.slot(item,suffix)
        if (digest(source/'Export'/(actor+'.pns'))!=job['sha256'] or (source/'reference.jpg').exists()):
            raise ValueError('Different package')
        results=combat.analyze(base,actor)
        with (base/(name+'.csv')).open() as stream:
            rows=list(csv.DictReader(stream))
        turns={(r['weapon'],r['profile'],r['hz']):float(r['joint_max_deg']) for r in rows}
        flags=Counter(r['joint'] for r in rows if float(r['joint_max_deg'])>85.)
        return job['sha256'],results,turns,flags
    origin,before,a,joints=lookup(old)
    out,after,b,remaining=lookup(new)
    if (origin!=out or a.keys()!=b.keys() or not joints or
            set(joints)-{'frontL','frontR'} or remaining or after['failures'] or
            sum(joints.values())!=before['failures']):
        raise ValueError('Expected recovery of isolated front-hoof discontinuities')
    if (after['peaks']['plant_p95_cm']>before['peaks']['plant_p95_cm']+.01 or
            after['peaks']['slide_max_cm_per_frame']>before['peaks']['slide_max_cm_per_frame']+.01):
        raise ValueError('A contact worsened')
    return dict(case='giraffe',new_films=0,before=before,after=after,failed_joints=dict(joints),
                worst_step_increase_deg=round(max(b[k]-a[k] for k in a),5))


if __name__=='__main__':
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('--pair',nargs=2,metavar=('BEFORE','AFTER'))
    args=parser.parse_args()
    root=study.private(args.root.resolve(strict=True))
    if args.pair:write(root/'hoof-pair.json',paired(root,*args.pair))
    else:write(root/'hoof-stock.json',stock(root))
