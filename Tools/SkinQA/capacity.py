"""Account for retained artifacts of completed synthetic studies only.

Samples are fixed here, not worker-supplied paths. Apparent sizes count
a shared hard link once per study, as if storing the character alone.
Never inspect live job directories or follow a symbolic link.
"""
import argparse
import collections
import json
import os
from pathlib import Path
import stat
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
import study

SAMPLES=dict(bulldog='',beetle='wide',mantis='fold',crab='crest',giraffe='neck',
             jellyfish='front',wizard='drape',fridge='hinge',snake='coil')
GROUPS=('Art','Binds','Concepts','Export','Expressions','Portraits','Readers','runs','Stunts')


def sample(base,name):
    if name not in SAMPLES:raise ValueError('Unexpected test case')
    root=base/'cases'/study.slot(study.cases()[name],SAMPLES[name])
    if (root.is_symlink() or (root/'request.json').is_symlink() or not (root/'request.json').is_file() or
        json.loads((root/'request.json').read_bytes())!=dict(study.request(study.cases()[name]),rig='auto') or
        (root/'reference.jpg').exists()):
        return
    if (root/'motion-complete.json').is_symlink() or not (root/'motion-complete.json').is_file():return
    seen=set()
    sizes=collections.Counter()
    links=0
    for parent,folders,files in os.walk(root,followlinks=False):
        links+=sum((Path(parent)/p).is_symlink() for p in folders)
        for file in files:
            path=Path(parent)/file
            s=path.lstat()
            if not stat.S_ISREG(s.st_mode):
                links+=int(stat.S_ISLNK(s.st_mode))
                continue
            identity=(s.st_dev,s.st_ino)
            if identity in seen:continue
            seen.add(identity)
            parts=path.relative_to(root).parts
            group=parts[0]
            if group=='runs' and len(parts)>2 and parts[2] in ('ref','films','pose','cues','tracking'):
                group='runs/'+parts[2]
            elif group not in GROUPS:group=path.suffix if path.suffix in ('.npz','.bin','.mp4','.npy') else 'other'
            sizes[group]+=s.st_size
    return dict(actor=study.slot(study.cases()[name],SAMPLES[name]),skippedLinks=links,bytes=sum(sizes.values()),retained=dict(sorted(sizes.items())))


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('roots',type=Path,nargs='+',help='Private ShapeStudy01 directories, in lookup order')
    roots=cli.parse_args().roots
    if any(root.name!=study.STUDY or root.is_symlink() or (root/'cases').is_symlink() for root in roots):
        raise ValueError('Use private study directories')
    rows=[]
    for name in SAMPLES:
        for root in roots:
            result=sample(root,name)
            if result:
                rows.append(result)
                break
    print(json.dumps(dict(scope='completed synthetic fixtures only',rows=rows),indent=2))
