"""Run and verify the shared free-hinge wall correction on all shipped mounts."""
import argparse
import csv
import fcntl
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parent))
import combat
from exercise import SAVED,PROJECT,cache_env,cache_options,digest,study,write
from roster import expected_cast
from night_bundle import bundle


def mounts():
    folder=PROJECT/'Content/Wardrobe'
    records={}
    for key in sorted(expected_cast()):
        package=folder/(key+'.pns')
        portrait={}
        swing={}
        bundle(package,portrait=portrait,hammer=swing)
        kind=portrait['kind']
        if kind in ('biped','radial'):continue
        record=dict(kind=kind,skin=digest(package))
        if not swing:record['swing']=digest(folder/'Swing'/(key+'.pnm'))
        records[key]=record
    if not records:raise ValueError('Missing mounted skins')
    return records


def analyze(folder,job,verify_hull=False):
    tag=folder.name
    ids=job.keys()
    log=(folder/(tag+'.log')).read_text(errors='replace')
    cmd=next(v for v in log.splitlines() if 'commandline=' in v.lower())
    for arg in ['-NightCast='+'+'.join(ids),'-NightOut='+tag,'-NightCache='+tag,*combat.MODES['hammer']]:
        if arg not in cmd:raise ValueError('Different Unreal command')
    tokens=cmd.replace('"',' ').split()
    audit='-NightCheckSites' in tokens and '-NightAllSites' not in tokens
    if verify_hull and not audit:
        raise ValueError('Requested full broad phase verification but the editor did not run it')
    failed=[]
    checked={}
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        for suffix in ['.csv','-tool.csv','-poses.csv']:
            outputs={}
            try:
                with (folder/(tag+suffix)).open() as f:
                    rows=csv.DictReader(f)
                    for key in ids:
                        stream=(Path(tmp)/(key+suffix)).open('w',newline='')
                        writer=csv.DictWriter(stream,fieldnames=rows.fieldnames)
                        outputs[key]=stream,writer
                        writer.writeheader()
                    for row in rows:outputs[row['skin']][1].writerow(row)
            finally:
                for stream,_ in outputs.values():stream.close()
        for key in ids:
            result=combat.hammer(Path(tmp)/(key+'.csv'),key,log,expected_swings=72*len(job))
            checked[key]=result
            if result['failures']:failed.append(key)
    write(folder/'checks.json',checked)
    write(folder/'totals.json',dict(totals(checked.values()),verify_hull=audit))
    total=lambda k:sum(r['surface'][k] for r in checked.values())
    print('Shipped mounts',len(checked),'strikes',len(checked)*72,'vertices',total('vertices'),
          'core',total('core'),'edge',total('edge'),'failed',failed,flush=True)
    if failed:raise ValueError('Mounted melee checks failed')


def totals(rows):
    """Return measurements only. No player, actor, prompt, path or file identifiers."""
    items=list(rows)
    if not items:raise ValueError('Empty contact study')
    def count(field,key):return sum(r[field][key] for r in items)
    def peak(key):return max(r['contacts'][key] for r in items)
    gaps={k:min(r['surface']['minimum_cm'][k] for r in items)
          for k in ('bell','shaft','trim','collar')}
    return dict(packages=len(items),swings=count('contacts','swings'),misses=count('contacts','misses'),
                max_cue_gap_cm=peak('max_cue_gap_cm'),max_frame_gap_cm=peak('max_tick_gap_cm'),
                frames=count('surface','frames'),samples=count('surface','vertices'),
                rim_overlaps=count('surface','edge'),core_overlaps=count('surface','core'),
                impact_samples=count('impact','vertices'),impact_frames=count('impact','frames'),
                min_clearance_cm=gaps,failures=sum(r['failures'] for r in items))


def compare(root,subject,original,corrected):
    """Read both complete captures of exactly the same privately cooked subject."""
    import math
    item=study.cases()[subject]
    actor=study.request(item)['id']
    def read(tag):
        if not tag.startswith('skinlab_') or Path(tag).name!=tag:raise ValueError('Expected a private editor tag')
        where=root/'Unreal'/tag
        job=combat.report.read(where/'job.json')
        if (job['mode']!='hammer' or job['run']!=study.slot(item,job['run'][len(subject):]) or
                digest(root/'cases'/job['run']/'Export'/(actor+'.pns'))!=job['sha256']):
            raise ValueError('Unrecognized synthetic comparison')
        check=combat.analyze(where,actor)
        rows=combat.table(where/(tag+'-poses.csv'),actor,('station','tick'))[0]
        return job,check,rows
    first,before,left=read(original)
    last,after,right=read(corrected)
    if not before['failures'] or after['failures'] or first['sha256']!=last['sha256']:
        raise ValueError('Expected a repaired, identical package')
    if bool(first.get('verify_hull'))!=bool(last.get('verify_hull')):
        raise ValueError('Mismatched broad phase verification')
    if before['surface']['vertices']!=after['surface']['vertices']:
        raise ValueError('Changed mesh or sample count')
    changed=0
    peak=0.
    for a,b in zip(left,right,strict=True):
        if any(a[k]!=b[k] for k in ('station','tick','stroke','phase','aim_x','aim_y','aim_z')):
            raise ValueError('Different target or camera')
        def tip(row):return [float(row['tip_'+s]) for s in 'xyz']
        movement=math.dist(tip(a),tip(b))
        peak=max(peak,movement)
        changed+=movement>.01
    if not changed:raise ValueError('Expected a trajectory change')
    outcome=dict(before=totals([before]),after=totals([after]),tip_frames_changed=changed,
                 max_tip_difference_cm=round(peak,4),max_tip_step_cm=[v['contacts']['step_cm'] for v in (before,after)],
                 verify_hull=bool(last.get('verify_hull')))
    if before['surface']['core']:
        origin=min((before['closest'][k] for k in ('bell','shaft')),key=lambda r:r['gap_cm'])
        outcome['prior_overlap']={k:origin[k] for k in ('station','tick','stroke','phase','gap_cm')}
    write(root/'Unreal'/corrected/'contact-pair.json',outcome)
    print('Same-actor contact comparison',outcome,flush=True)
    return outcome


def main():
    os.umask(0o077)
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('root',type=Path)
    mode=p.add_mutually_exclusive_group()
    mode.add_argument('--analyze')
    mode.add_argument('--compare',nargs=3,metavar=('CASE','BEFORE','AFTER'))
    p.add_argument('--verify-hull',action='store_true',help='Compare the live broad phase against every site')
    a=p.parse_args()
    root=study.private(a.root.resolve(strict=True))
    if a.compare:return compare(root,*a.compare)
    base=study.private(root/'Unreal')
    entries=mounts()
    if a.analyze:
        if not a.analyze.startswith('skinlab_') or Path(a.analyze).name!=a.analyze:
            raise ValueError('Expected a private editor tag')
        dst=base/a.analyze
        if combat.report.read(dst/'job.json')!=entries:raise ValueError('Different mounted skins')
        return analyze(dst,entries,a.verify_hull)
    with (base/'editor.lock').open('a') as lock,tempfile.TemporaryDirectory(prefix='skinlab_',dir=SAVED/'QA') as tmp:
        fcntl.flock(lock,fcntl.LOCK_EX)
        cache=Path(tmp)
        tag=cache.name
        dst=study.private(base/tag)
        write(dst/'job.json',entries)
        print('Private mounted-skin review',tag,len(entries),'characters',flush=True)
        cmd=[PROJECT/'Tools/ue.sh','exercise','-nullrhi','-NightCheck',*cache_options(cache),
             '-NightCache='+tag,'-NightCast='+'+'.join(entries),'-NightOut='+tag,
             '-abslog='+str(SAVED/(tag+'.log')),*combat.MODES['hammer']]
        if a.verify_hull:cmd.append('-NightCheckSites')
        try:
            with (dst/'process.log').open('wb') as log:
                proc=subprocess.run(cmd,cwd=PROJECT,env=cache_env(cache),stdin=subprocess.DEVNULL,
                    stdout=log,stderr=subprocess.STDOUT)
        finally:
            for ext in ('.log','.csv','-tool.csv','-poses.csv'):
                f=SAVED/(tag+ext)
                if f.is_file():shutil.move(f,dst/f.name)
    if not proc.returncode or (dst/(tag+'.csv')).exists():analyze(dst,entries,a.verify_hull)
    proc.check_returncode()


if __name__=='__main__':main()
