"""Witness that a paused private camera slate is reused after a player arrives.

Capture once on a suspended synthetic case and verify it on the completed
one. The only write is a private witness next to the study folders.
"""
from argparse import ArgumentParser
from contextlib import chdir
from pathlib import Path
import json
import os
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import study
sys.path.insert(0,str(HERE.parent/'Forge'))
import footage


def read(path):
    return json.loads(Path(path).read_bytes())


def stamp(file):
    stat=file.stat()
    identity=stat.st_ino
    key=footage.digest(file)
    final=file.stat()
    if (stat.st_size<=0 or not file.is_file() or file.is_symlink() or
            (identity,stat.st_mtime_ns,stat.st_size)!=(final.st_ino,final.st_mtime_ns,final.st_size)):
        raise ValueError('Need a stable, complete local file')
    return [identity,stat.st_mtime_ns,stat.st_size,key]


def snapshot(item,stage):
    request=read('request.json')
    if request!=dict(study.request(item),rig='auto') or Path('reference.jpg').exists():
        raise ValueError('Use only the text-only synthetic study')
    actor=request['id']
    cuts={}
    state=read('state.json')
    if state['stage']!=stage:raise ValueError('Unexpected production stage')
    for group in (actor,'eyes_'+actor):
        home=Path('runs')/group
        for path in sorted((home/'films').glob('*.mp4')):
            cue=home/'cues'/path.with_suffix('.json').name
            if not footage.delivered(cue):raise ValueError('Invalid delivered movie')
            cuts[str(cue)]=[stamp(path),stamp(path.with_suffix('.json'))]
    reader=read('tracking.json')
    source=Path('Readers')/(reader['family']+'.pt')
    if reader['actor']!=actor or reader['model']!=footage.digest(source):
        raise ValueError('Reader does not match the trained actor')
    if read('state.json')['stage']!=stage:raise ValueError('Slate changed during capture')
    return dict(reader=stamp(source),films=cuts)


def compare(before,after):
    resumed=before['films']
    current=after['films']
    if not resumed or len(resumed)>=len(current):raise ValueError('Expected partial camera work')
    if before['reader']!=after['reader']:raise ValueError('Reader was replaced')
    if any(mark!=current.get(key) for key,mark in resumed.items()):
        raise ValueError('A delivered take was replaced or lost')
    return dict(reused=len(resumed),final=len(current),remaining=len(current)-len(resumed),
                reader_reused=True,movies_rewritten=0,receipts_rewritten=0,
                preserved_bytes=sum(row[0][2] for row in resumed.values()))


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('label',choices=study.cases())
    parser.add_argument('--suffix',default='')
    parser.add_argument('--capture',action='store_true')
    args=parser.parse_args()
    os.umask(0o077)
    study.offline()
    root=args.root.resolve(strict=True)
    item=study.cases()[args.label]
    name=study.slot(item,args.suffix)
    source=root/'cases'/name
    evidence=root/(name+'-handoff.json')
    if source.resolve(strict=True)!=source:raise ValueError('Use the private physical study volume')
    with chdir(source):
        if args.capture:
            data=snapshot(item,'queue')
            if not data['films']:raise ValueError('Wait for a completed camera take')
            with evidence.open('x') as out:json.dump(data,out)
            print('Intact delivered takes',len(data['films']))
        else:
            print(json.dumps(compare(read(evidence),snapshot(item,'ready')),indent=2))


if __name__=='__main__':main()
