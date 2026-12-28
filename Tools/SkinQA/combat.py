"""Run live animation checks against one private PNS and the installed editor.

Use the five-weapon gameplay matrix and six aimed melee surfaces in a
unique NightCache. No player account, build, save, GPU or shared DDC.
"""
import argparse
import csv
import fcntl
import json
import math
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import tempfile

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from exercise import PROJECT,SAVED,cache_options,cache_env,digest,report,study,write
import practice

MODES=dict(drive=['-NightSweepHz','-NightMatrix'],
           hammer=['-NightHammers','-NightPractice','-NightBlows',
                   '-NightToolClearance','-NightFullSurface'])
HZ=(24,30,45,60,90,120)


def execute(root,item,suffix,modes,diagnose=False,verify_hull=False):
    run=study.slot(item,suffix)
    checked=report.measure(root,item,suffix,include_travel=False)
    # Keep the original reviewed failure for a regression replay. It
    # remains held independently of the outcome of the contact test.
    if checked['status']!='ready' and not (
            diagnose and checked['status']=='held' and checked.get('package') and
            checked['audit']['passed'] and checked.get('visual_issue')):
        raise ValueError('Only a verified complete study may be played')
    bundle=root/'cases'/run
    actor=study.request(item)['id']
    state=report.read(bundle/'state.json')
    package=bundle/'Export'/(actor+'.pns')
    base=study.private(root/'Unreal')
    (SAVED/'QA').mkdir(exist_ok=True,parents=True)
    failed=[]
    with (base/'editor.lock').open('a') as guard:
        fcntl.flock(guard,fcntl.LOCK_EX)
        for mode in modes:
            with tempfile.TemporaryDirectory(prefix='skinlab_',dir=SAVED/'QA') as tmp:
                cache=Path(tmp)
                tag=cache.name
                target=study.private(base/tag)
                local=study.private(cache/'Skins')/(actor+'.pns')
                shutil.copyfile(package,local)
                if digest(local)!=state['result']:raise ValueError('Copy differs from study')
                cmd=[PROJECT/'Tools/ue.sh','exercise','-nullrhi','-NightCheck',
                     *cache_options(cache),
                     '-NightCache='+tag,'-NightOut='+tag,'-NightCast='+actor,
                     '-abslog='+str(SAVED/(tag+'.log')),*MODES[mode]]
                print('Private check',run,mode,tag,flush=True)
                check_all=verify_hull and mode=='hammer'
                if mode=='hammer':cmd.append('-NightPoseTiming')
                if check_all:cmd.append('-NightCheckSites')
                write(target/'job.json',dict(mode=mode,run=run,sha256=state['result'],verify_hull=check_all))
                try:
                    with (target/'process.log').open('wb') as log:
                        subprocess.run(cmd,cwd=PROJECT,env=cache_env(cache),stdin=subprocess.DEVNULL,
                            stdout=log,stderr=subprocess.STDOUT,check=True)
                finally:
                    for ext in ('.log','.csv','-tool.csv','-poses.csv','-times.csv'):
                        path=SAVED/(tag+ext)
                        if path.is_file():shutil.move(path,target/path.name)
                if verify(root,item,suffix,target)['failures']:failed.append(mode)
    if failed:raise ValueError('Held for gameplay review: '+', '.join(failed))


def main():
    os.umask(0o077)
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('root',type=Path)
    p.add_argument('name',choices=tuple(study.cases()))
    p.add_argument('--suffix',default='')
    p.add_argument('--mode',choices=tuple(MODES))
    p.add_argument('--diagnose',action='store_true',help='Replay a verified study held for visual review')
    p.add_argument('--verify-hull',action='store_true',help='Compare the live broad phase against every site')
    p.add_argument('--analyze',help='Re-read a specific private report folder')
    args=p.parse_args()
    root=study.private(args.root.resolve(strict=True))
    item=study.cases()[args.name]
    if args.analyze:
        if not args.analyze.startswith('skinlab_') or Path(args.analyze).name!=args.analyze:
            raise ValueError('Expected a private check tag')
        result=verify(root,item,args.suffix,root/'Unreal'/args.analyze)
        if result['failures']:raise ValueError('Held for gameplay review')
    else:execute(root,item,args.suffix,[args.mode] if args.mode else tuple(MODES),args.diagnose,args.verify_hull)

def table(path,actor,unique,labels=()):
    with path.open() as stream:rows=list(csv.DictReader(stream))
    seen=set()
    for row in rows:
        key=tuple(int(row[k]) for k in unique)
        if row['skin']!=actor or key in seen:raise ValueError('Duplicate or wrong actor')
        for column,value in row.items():
            if column!='skin' and column not in labels and not math.isfinite(float(value)):
                raise ValueError('Non-finite measurement')
        seen.add(key)
    return rows,seen


def drive(src,actor,log):
    rows,seen=table(src,actor,('weapon','profile','hz'),('joint',))
    if seen!={(g,p,hz) for g in range(5) for p in range(8) for hz in HZ}:
        raise ValueError('Incomplete five-weapon gameplay matrix')
    if any(int(r['frames'])!=12*int(r['hz']) or int(r['tracks'])!=51 for r in rows):
        raise ValueError('Incomplete source tracks or 12-second samples')
    limits=dict(grip_max_cm=.85,joint_max_deg=85.,root_max_cm=24.,plant_p95_cm=3.5)
    failures=sum(any(float(row[k])>=v for k,v in limits.items()) for row in rows)
    if 'Night drive checks completed' not in log:failures=max(failures,1)
    peaks={k:max(float(r[k]) for r in rows) for k in (*limits,'slide_max_cm_per_frame',
        'slide_p95_cm_per_frame','joint_p95_deg','gear_turn_max')}
    return dict(combinations=len(rows),frames=sum(int(r['frames']) for r in rows),
                hz=list(HZ),failures=failures,peaks=peaks)


def hammer(src,actor,log,*,expected_swings=72):
    import tool_clearance as tc
    main,seen=table(src,actor,('station','stroke'),('link',))
    if seen!={(s,i) for s in range(1,7) for i in range(12)}:
        raise ValueError('Expected 12 strikes at each of six stations')
    for r in main:
        if abs(float(r['at'])-(.23+.928*int(r['stroke'])+.79*26/60))>=.00001:
            raise ValueError('Incorrect impact time')
    def extra(name):return src.with_name(src.stem+'-'+name+'.csv')
    samples,order=table(extra('poses'),actor,('station','tick'))
    tools,steps=table(extra('tool'),actor,('station','tick'),tuple(p+'_bone' for p in tc.PARTS))
    if order!={(s,i) for s in range(1,7) for i in range(tc.TICKS)} or order!=steps:
        raise ValueError('Incomplete melee surface sampling')
    surface=tc.bucket()
    impact=tc.bucket()
    closest={}
    hits=set()
    mesh=int(tools[0]['vertices'])
    for pose,tool in zip(samples,tools):
        # Pose and surface exports share one clock. Even a matching pair
        # from a frozen or shortened clip is not a complete impact study.
        t=int(pose['tick'])/60-.23
        stroke=max(0,min(11,int(t/.928)))
        phase=min(1.,max(0.,(t-stroke*.928)/.79))
        if (any(pose[k]!=tool[k] for k in ('station','stroke','tick','phase')) or
                int(pose['stroke'])!=stroke or abs(float(pose['phase'])-phase)>.0001 or
                int(tool['vertices'])!=mesh or mesh<100 or int(tool['every'])!=1):
            raise ValueError('Mismatched or subsampled melee surface')
        gaps=[float(tool[k+'_cm']) for k in tc.PARTS]
        for k,gap in zip(tc.PARTS,gaps):
            if gap<surface['minimum_cm'][k]:
                closest[k]=dict(station=int(pose['station']),stroke=stroke,tick=int(pose['tick']),
                    phase=round(phase,4),gap_cm=gap,joint=tool.get(k+'_bone'))
        tc.add(surface,mesh,gaps)
        if abs(phase-tc.IMPACT)<.03:
            hits.add((int(pose['station']),stroke))
            tc.add(impact,mesh,gaps)
    if surface['frames']!=len(samples) or hits!=seen:raise ValueError('Missing impact profile')
    summary=practice.snapshot(main)
    residual=max(float(r['ankle_error_cm']) for r in samples)
    failures=sum(summary[key] for key in ('misses','through','slid'))+int(residual>.01)
    # Brass trim and collar are conservative outer bounds. A solid bell
    # or exposed shaft crossing the body is an independent review hold.
    failures+=int(surface['core']>0)
    if f'Night practice checks {expected_swings}/{expected_swings} contacts' not in log:failures=max(failures,1)
    return dict(contacts=summary,surface=surface,closest=closest,impact=impact,ankle_cm=residual,failures=failures)


def timing(src,actor):
    """Report editor pose evaluation only. Rendering and surface probes are outside the timer."""
    rows,seen=table(src,actor,('station','tick'))
    if seen!={(s,i) for s in range(1,7) for i in range(721)}:
        raise ValueError('Incomplete practice timing')
    intervals=[float(r['us']) for r in rows]
    if min(intervals)<0. or max(intervals)<=0.:raise ValueError('Invalid practice timing')
    percentile=statistics.quantiles(intervals,n=100,method='inclusive')
    return dict(poses=len(intervals),median_us=round(statistics.median(intervals),2),
                mean_us=round(statistics.mean(intervals),2),p95_us=round(percentile[94],2),
                p99_us=round(percentile[98],2))


def analyze(target,actor):
    tag=target.name
    job=report.read(target/'job.json')
    mode=job['mode']
    log=(target/(tag+'.log')).read_text(errors='replace')
    cmd=next(r for r in log.splitlines() if 'commandline=' in r.lower())
    for arg in [*MODES[mode],'-nullrhi','-NightCache='+tag,'-NightCast='+actor,'-NightOut='+tag]:
        if arg not in cmd:raise ValueError('Incorrect Unreal command for saved measurements')
    tokens=cmd.replace('"',' ').split()
    if job.get('verify_hull') and ('-NightCheckSites' not in tokens or '-NightAllSites' in tokens):
        raise ValueError('Missing collision broad phase review')
    folder=target/(tag+'.csv')
    result=(drive if mode=='drive' else hammer)(folder,actor,log)
    if mode=='hammer' and '-NightPoseTiming' in cmd:
        result['timing']=timing(target/(tag+'-times.csv'),actor)
        result['timing']['verify_hull']=bool(job.get('verify_hull'))
    return result


def verify(root,item,suffix,target):
    job=report.read(target/'job.json')
    run=study.slot(item,suffix)
    actor=study.request(item)['id']
    bundle=root/'cases'/run/'Export'/(actor+'.pns')
    if job['run']!=run or job['mode'] not in MODES or digest(bundle)!=job['sha256']:
        raise ValueError('Saved measurements refer to another package')
    result=analyze(target,actor)
    data={**job,'data':result}
    write(target/'checks.json',data)
    write(root/(run+'.'+job['mode']+'.json'),data)
    print('Gameplay',run,job['mode'],json.dumps(result,allow_nan=False),flush=True)
    return result


if __name__=='__main__':main()
