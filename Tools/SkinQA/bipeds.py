"""Live editor regression for the biped swap and ledge reach guards.

A private cache separates tests from the game. All selected skins are
verified members of the shipped cast. No external services or profiles.
"""
import argparse
import fcntl
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parent))
from exercise import SAVED,PROJECT,cache_env,cache_options,digest,study,write
from night_bundle import bundle
from roster import expected_cast
from report import read

MODES=dict(exchange=['-NightScenario=3'],
           ledge=['-NightStunts','-NightContacts','-NightAllVertices','-NightRequireTakes'])


def bipeds():
    skins=PROJECT/'Content/Wardrobe'
    result={}
    for key in sorted(expected_cast()):
        file=skins/(key+'.pns')
        portrait={}
        name,n,*_=bundle(file,portrait=portrait)
        if name!=key:raise ValueError('Unexpected packaged character')
        if portrait['kind']=='biped':
            result[key]=dict(vertices=n,package=digest(file))
    if not result:raise ValueError('No starter bipeds')
    return result


def collect(root):
    os.umask(0o077)
    root=study.private(root.resolve(strict=True))
    folder=study.private(root/'Unreal')
    entries=bipeds()
    check=study.private(Path(tempfile.mkdtemp(prefix='bipeds_',dir=folder)))
    write(check/'actors.json',entries)
    print('Testing',check.name,len(entries),'bipeds',flush=True)
    with (folder/'editor.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        for mode,flags in MODES.items():
            with tempfile.TemporaryDirectory(prefix='skinlab_',dir=SAVED/'QA') as tmp:
                cache=Path(tmp)
                label=cache.name
                where=study.private(check/mode)
                write(where/'command.json',dict(label=label))
                cmd=[PROJECT/'Tools/ue.sh','exercise','-nullrhi','-NightCheck','-NightSweepHz',
                     *cache_options(cache),'-NightCache='+label,'-NightOut='+label,
                     '-NightCast='+'+'.join(entries),'-abslog='+str(SAVED/(label+'.log')),*flags]
                print('Suite',mode,flush=True)
                try:
                    with (where/'process.log').open('wb') as stream:
                        job=subprocess.run(cmd,cwd=PROJECT,env=cache_env(cache),stdin=subprocess.DEVNULL,
                                           stdout=stream,stderr=subprocess.STDOUT)
                finally:
                    for ext in ('.csv','.log','-pads.csv','-grippers.csv'):
                        path=SAVED/(label+ext)
                        if path.is_file():shutil.move(path,where/path.name)
                if not (where/(label+'.csv')).is_file():
                    job.check_returncode()
                    raise ValueError('Missing actor measurements')
                write(where/'status.json',dict(exit_code=job.returncode))
                print('Finished',mode,job.returncode,flush=True)
    return check


def check_rows(path,people,keys,labels):
    import csv
    import math
    seen=set()
    with path.open() as stream:
        for row in csv.DictReader(stream):
            person=row['skin']
            indices=tuple(int(row[k]) for k in keys)
            if person not in people or (person,indices) in seen:
                raise ValueError('Unexpected or repeated actor measurement')
            seen.add((person,indices))
            for k,value in row.items():
                if k not in labels and not math.isfinite(float(value)):
                    raise ValueError('Non-finite actor measurement')
            yield person,indices,row


def exchanges(path,people):
    from combat import HZ
    from itertools import product
    expected=set(product(people,range(5),HZ))
    limits=dict(grip_max_cm=.85,joint_max_deg=85.,root_max_cm=24.,plant_p95_cm=3.5)
    peak={k:0. for k in limits}
    peak['swap_max_deg']=0.
    frames=0
    failed=[]
    for key,(gun,hz),row in check_rows(path,people,('weapon','hz'),('skin','joint')):
        if (key,gun,hz) not in expected or int(row['profile'])!=3 or int(row['tracks'])!=51 or int(row['frames'])!=12*hz:
            raise ValueError('Incomplete gun exchange sweep')
        expected.remove((key,gun,hz))
        frames+=int(row['frames'])
        for col in peak:
            value=float(row[col])
            if value<0:raise ValueError('Negative maximum')
            peak[col]=max(peak[col],value)
            if col in limits and value>=limits[col]:
                failed.append((key,hz,gun,col,value,row['joint'],row['time_s']))
    if expected:raise ValueError('Missing gun exchange results')
    return dict(weapons=5,profiles=1,sequences=len(people)*5*len(HZ),frames=frames,peaks=peak),failed


def contacts(path,people,*,all_tracks=False):
    from combat import HZ
    from check_travel import HEIGHTS,ordered
    expected={}
    for key in people:
        for hz in HZ:
            for test in range(6,10):
                sec=1.7 if test==9 else .37+.00147*HEIGHTS[test-6]+.00062*92.4
                expected[key,hz,test]=int(sec*hz+.5)
    samples=0
    pairs={'steer':[],'climb':[]}
    failed=[]
    frames=0
    for key,(hz,test,n),row in check_rows(path,people,('hz','test','frame'),('skin','rig','part','bind')):
        if all_tracks and 0<=test<6 and row['part']=='slide':continue
        count=expected[key,hz,test]
        t=float(row['t'])
        seat=test==9
        phase='steer' if seat else 'climb'
        if (row['rig']!='biped' or row['part']!=phase or n<0 or n>count or abs(n/count-t)>.00006 or
                int(row['points'])!=people[key]['vertices'] or
                (not seat and not n and abs(float(row['dz'])-HEIGHTS[test-6])>.1)):
            raise ValueError('Missing or incorrect surface sweep')
        samples+=int(row['points'])
        frames+=1
        if int(row['inside']) or float(row['depth'])>1.5:
            failed.append((key,hz,test,n,'intrusion',row['depth']))
        if seat or .235<=t<=.363:
            gaps=[float(row[k]) for k in ('zoneL','zoneR')]
            if min(gaps)<0 or max(gaps)>(1.5 if seat else 2.5):
                failed.append((key,hz,test,n,'palm',gaps))
            pairs[phase].extend(gaps)
    if frames!=sum(n+1 for n in expected.values()):raise ValueError('Missing grip results')
    return dict(heights_cm=list(HEIGHTS),frames=frames,vertices=samples,palm_gap_cm={
        k:ordered(values) for k,values in pairs.items()}),failed


def analyze(folder,modes):
    from combat import HZ
    people=read(folder/'actors.json')
    details=dict(actors=len(people),hz=list(HZ))
    failed=[]
    for mode,flags in modes.items():
        where=folder/mode
        tag=read(where/'command.json')['label']
        if not tag.startswith('skinlab_') or Path(tag).name!=tag:raise ValueError('Unexpected result tag')
        log=(where/(tag+'.log')).read_text(errors='replace')
        cmd=next(s for s in log.splitlines() if 'commandline=' in s.lower())
        if not all(arg in cmd for arg in ('-NightCast='+'+'.join(people),'-NightOut='+tag,
                '-NightCache='+tag,'-NightSweepHz',*flags)):
            raise ValueError('Unexpected motion flags or character selection')
        summary,issues=(exchanges if mode=='exchange' else contacts)(where/(tag+'.csv'),people)
        verdict='Night drive checks completed' if mode=='exchange' else (
            f"Night travel poses {summary['frames']} frames across {len(people)} performers, "
            f"{summary['vertices']} surface samples, 0 invalid, 0 lack takes")
        if verdict not in log or 'Night check completed OK' not in log or read(where/'status.json')['exit_code']:
            issues.append((mode,'Native check held'))
        details[mode]=dict(summary,failures=len(issues))
        failed.extend(issues)
    write(folder/'metrics.json',details)
    print(details,flush=True)
    if failed:
        print('For local review',failed[:15])
        raise ValueError('Biped motion checks held')


def compare(root,case,suffix,drive_before,drive_after,climb_before,climb_after):
    """Verify repeated probes of one exact private actor, returning numbers only."""
    import combat
    from check_travel import HEIGHTS
    item=study.cases()[case]
    name=study.slot(item,suffix)
    actor=study.request(item)['id']
    folder=root/'cases'/name
    if read(folder/'request.json')!={**study.request(item),'rig':'auto'} or (folder/'reference.jpg').exists():
        raise ValueError('Expected one original synthetic actor')
    file=folder/'Export'/(actor+'.pns')
    stamp=digest(file)
    if stamp!=read(folder/'state.json')['result']:raise ValueError('Changed actor')
    keys={actor:dict(vertices=bundle(file)[1])}
    def capture(tag):
        if not tag.startswith('skinlab_') or Path(tag).name!=tag:raise ValueError('Private editor tag required')
        path=root/'Unreal'/tag
        return path,path/(tag+'.csv')
    def sweep(tag):
        path,source=capture(tag)
        job=read(path/'job.json')
        if job['mode']!='drive' or job['run']!=name or job['sha256']!=stamp:
            raise ValueError('Wrong gun exchange source')
        data=combat.analyze(path,actor)
        rows,seen=combat.table(source,actor,('weapon','hz','profile'),('joint',))
        cases=[r for r in rows if r['profile']=='3']
        def measure(col):return max(float(r[col]) for r in cases)
        return dict(matrix_frames=data['frames'],combinations=data['combinations'],
                    failed=data['failures'],overall_max_deg=data['peaks']['joint_max_deg'],
                    swap_scenarios=len(cases),swap_max_deg=measure('swap_max_deg'),
                    step_max_deg=measure('joint_max_deg'),grip_max_cm=measure('grip_max_cm'))
    def grasp(tag):
        path,source=capture(tag)
        data=read(path/'checks.json')
        if data['tag']!=tag or data['run']!=name or data['performers'][actor]['sha256']!=stamp:
            raise ValueError('Wrong ledge source')
        metrics,misses=contacts(source,keys,all_tracks=True)
        if (metrics['palm_gap_cm']!=data['contact'] or len(misses)!=len(data['failures'])
                or any(m[4]!='palm' or m[2]==9 for m in misses)):
            raise ValueError('Unexpected contact issue')
        return dict(**metrics,failed=len(misses),missed_heights_cm=sorted({HEIGHTS[m[2]-6] for m in misses}))
    early=dict(exchange=sweep(drive_before),ledge=grasp(climb_before))
    late=dict(exchange=sweep(drive_after),ledge=grasp(climb_after))
    if any(not early[key]['failed'] or late[key]['failed'] for key in late):
        raise ValueError('Expected a held case followed by a passing one')
    write(root/'Unreal'/climb_after/'pair.json',dict(case=case,before=early,after=late,new_films=0))
    print('Same-actor biped comparison passed')


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('root',type=Path)
    command=ap.add_mutually_exclusive_group()
    command.add_argument('--analyze')
    command.add_argument('--compare',nargs=6,metavar=('CASE','SUFFIX','DRIVE1','DRIVE2','GRIP1','GRIP2'))
    args=ap.parse_args()
    if args.compare:
        compare(study.private(args.root.resolve(strict=True)),*args.compare)
        sys.exit(0)
    if args.analyze:
        if not args.analyze.startswith('bipeds_') or Path(args.analyze).name!=args.analyze:
            raise ValueError('Private biped test directory required')
        where=study.private(args.root.resolve(strict=True)/'Unreal'/args.analyze)
    else:where=collect(args.root)
    if read(where/'actors.json')!=bipeds():raise ValueError('Starter packages changed')
    analyze(where,MODES)
