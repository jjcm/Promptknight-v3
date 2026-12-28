"""Sabin CPU check. Finish a short-reader replay without modifying its source.

Run via stdin from the studio root with the same release as calibrate_reader.
The study is private and never enters the wardrobe or the production queue.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time


def read(path):
    return json.loads(path.read_text())


def digest(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()


def timed_summary(folder,src,depot):
    clock=read(folder/'clock.json')
    who=clock['actor']
    family=clock['family']
    config=clock['config']
    study=config['source']
    if (family not in ('legs6','legs8') or not re.fullmatch(r'p[0-9a-f]{32}',who) or
            not re.fullmatch(r'[a-z0-9_]{1,36}',study) or config['label']!=folder.name):
        raise ValueError('Unexpected timed study')
    path=depot/'studies/reshoots'/study
    if not path.is_dir() and study==who:
        study=None
        path=depot/'jobs'/who
    previous=read(path/'Readers'/(family+'.json'))
    trial=read(folder/(family+'.json'))
    if (any(previous[k]!=trial[k]for k in ('family','seed','count','validation')) or
            trial!=clock['fit'] or not trial['goal_met'] or
            digest(folder/(family+'.pt'))!=clock['output'] or read(src/'comparison.json')['after']!=clock['output']):
        raise ValueError('Mismatched experiment')
    def details(d):
        row=d['after'][d['selected']]
        return dict(passes=len(d['after']),selected=d['selected'],front=row['means']['front'],side=row['means']['side'],
                    p95=row['p95'],goal=d['goal_met'],elapsed=d['after'][-1]['elapsed'])
    return dict(actor=who,family=family,study=study,initial=clock['initial'],reference=details(previous),
                trial=details(trial),split=trial['validation'],seed=trial['seed'],recipe=config,
                trial_wall_seconds=clock['duration'])


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('release',type=Path)
    ap.add_argument('label')
    ap.add_argument('take')
    ap.add_argument('--timed',metavar='REVIEW',help='Replay directory for a reader_speed run')
    a=ap.parse_args()
    if a.timed and not re.fullmatch('review[0-9]*',a.timed):raise ValueError('Invalid replay')
    if not all(re.fullmatch(r'[a-z0-9_]{1,36}',s) for s in (a.label,a.take)):
        raise ValueError('Invalid study')
    os.umask(0o077)
    depot=a.release.resolve(strict=True).parent
    tools=a.release.resolve()/'Tools/Forge'
    folder=depot/'studies/readers'/a.label
    src=folder/(a.timed or 'review')
    summary=timed_summary(folder,src,depot) if a.timed else read(folder/'training.json')
    comparison=read(src/'comparison.json')
    key=summary['actor']
    if not re.fullmatch(r'p[0-9a-f]{32}',key) or not summary['trial']['goal']:
        raise ValueError('Invalid or rejected reader')
    if comparison['actor']!=key or comparison['clips']!=51 or comparison['takes']!=37:
        raise ValueError('Incomplete replay')
    study=summary['study']
    if study is not None and not re.fullmatch(r'[a-z0-9_]{1,36}',study):raise ValueError('Invalid archive')
    ref=depot/'studies/reshoots'/study if study else depot/'jobs'/key
    status=read(ref/'state.json')
    if status['stage']!='ready' or digest(ref/'Export'/(key+'.pns'))!=status['result']:
        raise ValueError('Unverified source')
    for bank,tag in [(src,'after'),(ref,'before')]:
        track=read(bank/'tracking.json')
        if track['actor']!=key or track['model']!=comparison[tag] or track['initial']!=comparison['initial']:
            raise ValueError('Changed reader')
    dst=folder/a.take
    if dst.exists():raise FileExistsError(dst)
    if src.is_symlink() or not src.resolve().is_relative_to(depot/'studies'):
        raise ValueError('Invalid source')
    shutil.copytree(src,dst,ignore=shutil.ignore_patterns('*.log','*.tmp','*.lock'))
    shutil.copytree(ref/'Art',dst/'Art')
    if digest(dst/'Art/Local'/(key+'.glb'))!=digest(ref/'Art/Local'/(key+'.glb')):
        raise ValueError('Mismatched sculpt')
    if a.timed:(dst/'training.json').write_text(json.dumps(summary,indent=2)+'\n')
    os.chdir(dst)
    os.environ.update(OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1',CUDA_VISIBLE_DEVICES='',PYTHONDONTWRITEBYTECODE='1')
    times={}
    def run(tool,*args):
        start=time.monotonic()
        print(tool,flush=True)
        with open(tool+'.log','w') as log:
            p=subprocess.run([sys.executable,'-u',tools/(tool+'.py'),*args],stdout=log,stderr=subprocess.STDOUT)
        if p.returncode:
            print(Path(tool+'.log').read_text()[-1200:],flush=True)
            p.check_returncode()
        times[tool]=round(time.monotonic()-start,3)
    # replay.stage copies the final source weights. Never refit the geometry
    # in this comparison. Only change the tracker and subsequent motion.
    run('hammer_review',key,'--final')
    run('stream_solve','session.list','--recut','--without-overlay','--workers','3','--report','polish.json')
    for tool in ('fitcheck','inspect_motion','envelope'):run(tool,key)
    run('export',key,'--glb')
    results=[]
    for root,track in [(ref,'before'),(dst,'after')]:
        data=root/'runs'/key
        cuts=sorted((data/'cut').glob('*.json'))
        if len(cuts)!=51:raise ValueError('Incomplete cut')
        for p in cuts:
            d=read(p)
            if d['reader']!=comparison[track] or digest(data/'films'/(d['source']+'.mp4'))!=d['film']:
                raise ValueError('Mismatched cut')
        results.append(dict(bundle=digest(root/'Export'/(key+'.pns')),reader=comparison[track],
                            films={p.stem:read(p)['film'] for p in cuts},
                            tracks={p.stem:digest(p.with_suffix('.npz')) for p in cuts}))
    if results[0]['films']!=results[1]['films']:raise ValueError('Mismatched films')
    receipt=dict(key=key,source=study,label=a.label,before=results[0],after=results[1],elapsed=times)
    Path('finished.json').write_text(json.dumps(receipt,indent=2)+'\n')
    print(key,'exported',results[1]['bundle'],times,flush=True)


if __name__=='__main__':main()
