"""Offline A/B check for a TRELLIS.2 sculpt from the synthetic test list.

Verify and replay just the original concept, settings, seed and dense
material pass. Write to a fresh private scratch directory. The normal
production lock is acquired before every GPU run. Yield to a waiting player.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
import time

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'Forge'))
sys.path.insert(0,str(HERE))
import material_plate as plate
import priority
import process
import replay
import sculpt_loader
import study

ASSETS=Path.home()/'demoBuild/sabin-assets'
WORK=Path.home()/'demoBuild/prompts-night/jobs'
TOOLS=process.CAP/'understory'


def read(p):
    return json.loads(p.read_bytes())


def verified(root, name, suffix, index):
    item=study.cases()[name]
    req={**study.request(item), 'rig':'auto'}
    case=root/'cases'/study.slot(item,suffix)
    if read(case/'request.json')!=req or (case/'reference.jpg').exists():
        raise ValueError('Use a completed text-only synthetic exercise')
    job=read(case/f'build-{index}.json')
    if (job['name']!=req['id'] or not re.fullmatch('[a-f0-9]{16}',job['id']) or
            (job['tokens'],job['triangles'],job['size'],job['facade'])!=(104000,72000,2048,0)):
        raise ValueError('Unrecognized sculpt')
    parent=ASSETS/job['id']
    concept=case/'Concepts'/f"{int(job['concept']['choice'])}.png"
    photo=parent/'source.png'
    worker=parent/'worker.py'
    master=parent/'Master'/(req['id']+'.pt')
    if (parent.is_symlink() or read(parent/'job.json')!=job or
            plate.sha(photo)!=job['inputs']['source.png'] or plate.sha(photo)!=plate.sha(concept) or
            plate.sha(worker)!=job['worker_sha256'] or
            job.get('sculpt_source')!=plate.sha(TOOLS/'sculpt.py') or
            job['inputs'].get('material_plate.py')!=plate.sha(Path(plate.__file__)) or
            not plate.lookup(master,photo)):
        raise ValueError('Requires the verified original material and dense master')
    return job,parent,master


def stage(tmp, job, parent):
    # The launcher changes to its own directory before reading Concepts.
    # Keep both the launcher and its outputs inside the private replay.
    shutil.copyfile(TOOLS/'carve.sh',tmp/'carve.sh')
    shutil.copyfile(parent/'worker.py',tmp/'worker.py')
    for f in ['material_plate.py','keep_material.py']:
        if plate.sha(parent/f)!=job['inputs'][f]:
            raise ValueError('Original inputs changed')
        shutil.copyfile(parent/f,tmp/f)
    slots=sculpt_loader.stage(tmp,TOOLS/'sculpt.py',job['inputs'])
    if len(slots)!=2 or any(plate.sha(tmp/f)!=sig for f,sig in slots.items()):
        raise ValueError('Sculpt shortcut unavailable')
    (tmp/'Concepts').mkdir()
    shutil.copyfile(parent/'source.png',tmp/'source.png')
    shutil.copyfile(parent/'source.png',tmp/'Concepts'/'study.png')


def compare(master, tmp):
    import torch
    import numpy as np

    new=tmp/'Master/study.pt'
    v1=master.with_suffix('.pbr.npz')
    v2=plate.lookup(new,tmp/'source.png')
    if not v2:
        raise ValueError('Missing material output')
    label=read(tmp/'Scans/study.json')
    data=(tmp/'run.log').read_text(errors='replace')
    m=re.search(r'^Sculpt networks (\d+) seconds ([.\d]+)',data,re.M)
    if not m or int(m[1])!=len(sculpt_loader.CONFIGS):
        raise ValueError('Incomplete loader trial')
    out=dict(flows=int(m[1]),load_s=float(m[2]),sculpt_s=label['seconds'],
             seed=label['seed'],triangles=label['triangles'],arrays={})
    def check(k, a, b):
        changed=int(np.count_nonzero(a!=b)) if a.shape==b.shape and a.dtype==b.dtype else -1
        out['arrays'][k]=dict(elements=int(a.size), changed=changed)
    old,new=[torch.load(p,map_location='cpu',weights_only=True) for p in (master,new)]
    for k in ['vertices','faces']:
        check(k,old[k].numpy(),new[k].numpy())
    with np.load(v1,allow_pickle=False) as a,np.load(v2,allow_pickle=False) as b:
        for k in ('coords','values','voxel','origin'):
            check(k,a[k],b[k])
    return out


def bench(args):
    job,parent,master=verified(args.root,args.name,args.suffix,args.index)
    print('Verified',args.name,'waiting for an idle studio',flush=True)
    while True:
        with tempfile.TemporaryDirectory(dir=Path.cwd()) as fresh:
            tmp=Path(fresh)
            stage(tmp,job,parent)
            env=dict(process.ENV,SCULPT='direct_sculpt.py',CUDA_HOME='/usr/local/cuda-13.1',
                     TRELLIS2=str(Path.home()/'code/TRELLIS.2'),OMP_NUM_THREADS='8',
                     PYTHONPATH=str(Path.home()/'code/TRELLIS.2'),ATTN_BACKEND='xformers')
            cmd=['bash',tmp/'carve.sh','--master','Master','--seed',job['seed'],'--mode','1536_cascade',
                 '--tokens',job['tokens'],'--triangles',job['triangles'],'--size',job['size'],'study']
            with replay.reserve_gpu(WORK,process,70000):
                if min(shutil.disk_usage(p).free for p in (tmp,WORK)) < 25 << 30:
                    raise OSError('Studio disk reserve')
                if study.reserve(WORK):
                    continue
                try:
                    start=time.monotonic()
                    done=priority.attempt(cmd,lambda:study.reserve(WORK),env=env,cwd=tmp,log=tmp/'run.log')
                    elapsed=time.monotonic()-start
                except Exception:
                    print((tmp/'run.log').read_text(errors='ignore')[-1250:])
                    raise
            if done:
                result=compare(master,tmp)
                if result['seed']!=job['seed']:
                    raise ValueError('Wrong seed')
                print(json.dumps(dict(study=study.STUDY,actor=args.name,wall_s=round(elapsed,3),**result)))
                if any(o['changed'] for o in result['arrays'].values()):
                    raise ValueError('Review sculpt differences')
                return
        print('Returned studio to player',flush=True)
        time.sleep(5)


if __name__=='__main__':
    os.umask(0o077)
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('root',type=Path)
    ap.add_argument('name',choices=study.cases())
    ap.add_argument('--suffix',default='')
    ap.add_argument('--index',type=int,choices=range(5),default=0)
    bench(ap.parse_args())
