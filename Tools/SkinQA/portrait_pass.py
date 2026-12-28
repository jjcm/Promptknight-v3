"""Replay the local eye and expression readings on synthetic assets only.

Compare two separate vision loads to one. Use a new working folder for each
run, the same camera image and fit, no camera generation and no player data.
"""
from contextlib import chdir
from hashlib import sha256
import argparse
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time

HERE=Path(__file__).resolve().parent
FORGE=HERE.parent/'Forge'
sys.path[:0]=[str(HERE),str(FORGE)]

import study,replay,priority,process

WORK=Path.home()/'demoBuild/prompts-night/jobs'
IDEA=Path.home()/'models/ideogram4.6/venv/bin/python'
ENV=dict(os.environ,HF_HUB_OFFLINE='1',TRANSFORMERS_OFFLINE='1',OPENBLAS_NUM_THREADS='1',
         OMP_NUM_THREADS='1',PYTHONDONTWRITEBYTECODE='1',TOKENIZERS_PARALLELISM='false',
         PY=str(process.PY))


def copy(root,name,suffix):
    item=study.cases()[name]
    req=dict(study.request(item),rig="auto")
    key=req['id']
    parent=root/'cases'/study.slot(item,suffix)
    if json.loads((parent/'request.json').read_text())!=req or (parent/'reference.jpg').exists():
        raise ValueError('Only the unmodified synthetic subject is allowed')
    dest=Path('Binds/Local')/key
    photo=Path('Expressions')/key
    cache=Path('assets')/key
    for p in (dest,cache,photo):p.mkdir(parents=True,exist_ok=False)
    for n in ['rig.json','surface.npz','undercoat.json','felt.json','felt.npy','trim.npy']:
        if (parent/dest/n).is_file():shutil.copyfile(parent/dest/n,dest/n)
    rig=json.loads((dest/'rig.json').read_bytes())
    if not (dest/'surface.npz').is_file() or rig['spec']['id']!=key:
        raise ValueError('Need complete synthetic shape')
    for n in ['portrait.png','portrait.json']:shutil.copyfile(parent/photo/n,photo/n)
    (cache/'creature.json').write_text(json.dumps(dict(bind=str(dest))))
    return key,photo


def run(key,home,paired):
    def call(py,script,*rest):
        cmd=[py,'-u',FORGE/script,*rest]
        if not priority.attempt(cmd,lambda:study.reserve(WORK),env=ENV,log=Path('fit.log')):
            raise priority.InterruptedTake()
    start=time.monotonic()
    call(IDEA,'findeyes.py',home,'--device','cuda',*(['--pair'] if paired else []))
    if not (home/'socket.json').exists():
        call(process.PY,'ocular.py',key)
    if not json.loads((home/'socket.json').read_bytes())['enabled']:
        raise ValueError('Need a visible paired subject')
    call(process.PY,'acting.py',key,'--shared')
    if paired:
        import portrait_cache
        if not portrait_cache.current(home):raise ValueError('The second view was not reusable')
    else:
        call(IDEA,'facemarks.py',key,'--device','cuda')
    elapsed=time.monotonic()-start
    evidence={}
    for n in ('portrait.png','socket.json','boxes.json','acting.png','acting.json','marks.json'):
        evidence[n]=sha256((home/n).read_bytes()).hexdigest()
    import numpy as np
    with np.load(home/'sockets.npz',allow_pickle=False) as archive:
        proof=sha256()
        for k in sorted(archive):
            a=archive[k]
            proof.update(str((k,a.shape,a.dtype)).encode())
            proof.update(a.tobytes())
        evidence['sockets']=proof.hexdigest()
    return dict(seconds=round(elapsed,3),evidence=evidence)


def trial(root,name,suffix,paired):
    while True:
        with replay.reserve_gpu(WORK,process,26500):
            if min(shutil.disk_usage(p).free for p in (WORK,Path.cwd()))<25<<30:
                raise OSError('Study disk reserve')
            if study.reserve(WORK):continue
            with tempfile.TemporaryDirectory(dir=Path.cwd()) as d,chdir(d):
                key,home=copy(root,name,suffix)
                try:
                    return run(key,home,paired)
                except priority.InterruptedTake:pass
                except Exception:
                    if Path('fit.log').exists():
                        print(Path('fit.log').read_text(errors='ignore')[-700:])
                    raise
        print('Player arrived during portrait reading',flush=True)
        time.sleep(4)


if __name__=='__main__':
    os.umask(0o077)
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('root',type=Path)
    ap.add_argument('name',choices=('bulldog','wizard','giraffe'))
    ap.add_argument('--suffix',default='')
    ap.add_argument('--paired-first',action='store_true')
    args=ap.parse_args()
    root=args.root.resolve(strict=True)
    if not (WORK/'production.lock').is_file() or not IDEA.exists():
        raise OSError('Run on the production studio host with the shared GPU guard')
    with tempfile.TemporaryDirectory(dir=Path.cwd()) as d,chdir(d):copy(root,args.name,args.suffix)
    record=dict(actor=args.name,first='paired' if args.paired_first else 'standard')
    print('Waiting for an idle studio',flush=True)
    for combine in [args.paired_first,not args.paired_first]:
        label='paired' if combine else 'standard'
        result=trial(root,args.name,args.suffix,combine)
        record[label+'_s']=result['seconds']
        print(label,result['seconds'],flush=True)
        if record.setdefault('evidence',result['evidence'])!=result['evidence']:
            raise ValueError('Different '+', '.join(k for k in record['evidence']
                             if record['evidence'][k]!=result['evidence'][k]))
    print(json.dumps(record),flush=True)
