"""Replay a finished Sabin suit with an updated pose fit and cut, in isolation.

Run from the Sabin studio root via stdin under TRELLIS.2 Python. All filmed
views and detections are read from a completed study. The source wardrobe,
reader and GPU are never modified. A new label is required at every launch.
"""
from pathlib import Path
import argparse
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time


def read(path):
    return json.loads(path.read_text())


def digest(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()


def validate(s):
    if not re.fullmatch('[a-z0-9_]{1,36}',s):raise ValueError('Unexpected study key')
    return s


def compare(root,key,reader):
    folder=root/'runs'/key
    films={}
    tracks={}
    clocks={}
    for clip in sorted((folder/'cut').glob('*.json')):
        d=read(clip)
        origin=folder/'films'/(d['source']+'.mp4')
        if d['name']!=clip.stem or d['reader']!=reader or digest(origin)!=d['film']:
            raise ValueError('Mismatched edit or camera')
        tracks[clip.stem]=digest(clip.with_suffix('.npz'))
        films[clip.stem]=d['film']
        clocks[clip.stem]=d['length']
    if len(tracks)!=51:raise ValueError('Missing action')
    return dict(films=films,tracks=tracks,reader=reader,lengths=clocks)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('release',type=Path)
    parser.add_argument('tag',type=validate)
    parser.add_argument('study',type=validate)
    parser.add_argument('names',type=validate,nargs='+')
    parser.add_argument('--workers',type=int,default=8)
    parser.add_argument('--export',action='store_true')
    args=parser.parse_args()
    os.umask(0o077)
    release=args.release.resolve(strict=True)
    base=Path.cwd()
    if release.parent!=base or not release.name.startswith('forge-') or not 1<=args.workers<=12:
        raise ValueError('Invalid stage or worker count')
    tools=release/'Tools/Forge'
    sys.path.insert(0,str(tools))
    import stream_solve,hammer_review,direct
    root=base/'studies/revisions'/args.tag
    root.mkdir(mode=0o700,parents=True,exist_ok=False)
    reference=base/'studies/reshoots'/args.study
    original=read(reference/'tracking.json')
    key=original['actor']
    if not re.fullmatch('p[0-9a-f]{32}',key):raise ValueError('Unknown cast member')
    rig=original['family']
    if rig not in ('legs6','legs8'):raise ValueError('Require a claw rig')
    state=read(reference/'state.json')
    if state['stage']!='ready' or digest(reference/'Export'/(key+'.pns'))!=state['result']:
        raise ValueError('Unverified actor')
    sub=Path('runs')/key
    chosen=read(reference/sub/'hammer.json')['selected']['take']
    if chosen not in hammer_review.TAKES:raise ValueError('Unknown tool film')
    actions=direct.ACTIONS+[chosen]
    cues=[sub/'cues'/(name+'.json')for name in actions]
    matches={}
    for name in args.names:
        archive=base/'studies/readers'/name
        src=reference if name=='teacher' else archive/('review2' if (archive/'review2/comparison.json').is_file() else 'review')
        track=read(src/'tracking.json')
        if (src.is_symlink() or any(track[k]!=original[k]for k in ('actor','family','initial','generator')) or
                digest(src/'Readers'/(rig+'.pt'))!=track['model']):
            raise ValueError('Unmatched tracker')
        folder=Path('Binds/Local')/key
        for filename in ['rig.json','surface.npz']:
            if digest(src/folder/filename)!=digest(reference/folder/filename):raise ValueError('Unmatched skin')
        previous=compare(src,key,track['model'])
        dst=root/name
        dst.mkdir()
        for d in ('assets','Binds'):
            shutil.copytree(src/d,dst/d)
        (dst/'Readers').mkdir()
        (dst/'Readers'/(rig+'.pt')).symlink_to(src/'Readers'/(rig+'.pt'))
        for file in ('tracking.json','request.json','spec.json'):
            shutil.copy2(src/file,dst/file)
        for d in ('ref','cues','films'):
            (dst/sub).mkdir(parents=True,exist_ok=True)
            (dst/sub/d).symlink_to(src/sub/d)
        for take in actions:
            folder=sub/'clips'/take
            (dst/folder).mkdir(parents=True)
            shutil.copy2(src/folder/'det.npz',dst/folder/'det.npz')
            film=sub/'films'/(take+'.mp4')
            if digest(src/film)!=digest(reference/film):
                raise ValueError('Not the same camera take')
        os.chdir(dst)
        Path('session.list').write_text(''.join(str(k)+'\n'for k in cues))
        print(name,'replaying',len(cues),'finished detections',flush=True)
        start=time.monotonic()
        with ProcessPoolExecutor(max_workers=args.workers)as pool:
            jobs=[pool.submit(stream_solve.work,c,track['model'],470,False) for c in cues]
            rows=[f.result()for f in jobs]
        elapsed=time.monotonic()-start
        current=compare(dst,key,track['model'])
        if previous['films']!=current['films']:raise ValueError('Different footage')
        test=dict(study=args.study,actor=key,reader=track['model'],source=state['result'],release=release.name,
                  label=name,initial=track['initial'],geometry=digest(dst/'Binds/Local'/key/'surface.npz'),
                  actions=rows,before=previous,after=current,seconds=round(elapsed,3))
        def record():
            Path('comparison.json').write_text(json.dumps(test,indent=2)+'\n')
        record()
        print(name,'fits and edits complete',round(elapsed,3),flush=True)
        if args.export:
            shutil.copytree(reference/'Art',dst/'Art')
            times={}
            def run(program,*argv):
                t=time.monotonic()
                log=Path(program+'.log')
                with log.open('w')as f:
                    task=subprocess.run([sys.executable,'-Bu',tools/(program+'.py'),*argv],stdout=f,stderr=subprocess.STDOUT)
                if task.returncode:
                    print(log.read_text()[-1420:],flush=True)
                    task.check_returncode()
                times[program]=round(time.monotonic()-t,3)
                print(name,program,times[program],flush=True)
            run('hammer_review',key,'--final')
            for job in ('fitcheck','inspect_motion','envelope'):run(job,key)
            run('export',key,'--glb')
            test.update(bundle=digest(dst/'Export'/(key+'.pns')),audits=times,hammer=read(dst/sub/'hammer.json')['selected'])
            if test['hammer']['take']!=chosen:raise ValueError('Hammer source mismatch')
            record()
        matches[name]=digest(dst/'comparison.json')
        (root/'manifest.json').write_text(json.dumps(matches,indent=2)+'\n')
    print(len(matches),'verified replays',flush=True)


if __name__=='__main__':main()
