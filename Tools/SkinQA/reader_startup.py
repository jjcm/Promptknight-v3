"""Time the CPU-only module and family-weight setup for a private biped trial.

No GPU context, training, inference, camera or player storage. The alternate
pass uses the same Python process and a new model, optimizer state is never
reused. Check all tensors and the CPU random stream before reporting.
"""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import statistics
import sys
import tempfile
import time

SCRIPT=Path(__file__).resolve()
FORGE=SCRIPT.parents[2]
sys.path[:0]=[str(SCRIPT.parent),str(FORGE/'Tools/Forge')]
import priority
import study


def stamp(path):
    with path.open('rb') as stream:
        import hashlib
        return hashlib.file_digest(stream,'sha256').hexdigest()


def pair(source):
    if os.environ.get('CUDA_VISIBLE_DEVICES')!='-1':
        raise ValueError('CPU only')
    elapsed=lambda a:round(time.perf_counter()-a,5)
    t=time.perf_counter()
    import process
    sys.path.insert(0,str(process.CAP))
    import adapt
    import torch
    loaded=elapsed(t)
    if torch.cuda.is_initialized():raise RuntimeError('Unexpected GPU context')
    rows=[]
    for attempt in range(2):
        torch.manual_seed(1793)
        t=time.perf_counter()
        model=adapt.JointReader(23)
        built=elapsed(t)
        t=time.perf_counter()
        seed=torch.load(source,map_location='cpu',weights_only=True)
        if len(seed['names'])!=23:raise ValueError('Expected the biped reader')
        model.load_state_dict(seed['state_dict'],strict=True)
        assigned=elapsed(t)
        if torch.cuda.is_initialized():raise RuntimeError('Unexpected GPU context')
        # Exclude the checks below from both construction timings.
        rng=sha256(torch.get_rng_state().numpy().tobytes()).hexdigest()
        proof=sha256()
        size=0
        for name,tensor in model.state_dict().items():
            if tensor.device.type!='cpu' or not torch.equal(tensor,seed['state_dict'][name]):
                raise ValueError('Family state changed')
            proof.update(name.encode())
            proof.update(tensor.contiguous().view(torch.uint8).numpy().tobytes())
            size+=tensor.numel()
        current=(rng,proof.hexdigest())
        if attempt and expected!=current:raise ValueError('Nonrepeatable weighting or CPU seed')
        expected=current
        rows.append(dict(construct_s=built,assign_s=assigned,parameters_and_buffers=size,
                         tensors=len(model.state_dict())))
        del model,seed
    Path('timings.json').write_text(json.dumps(dict(import_s=loaded,cold=rows[0],warm=rows[1],
        repeated_setup_s=round(loaded+rows[0]['construct_s']+rows[0]['assign_s'],5),
        difference_s=round(loaded+rows[0]['construct_s']+rows[0]['assign_s']-
                           rows[1]['construct_s']-rows[1]['assign_s'],5),
        all_tensors_match=True,cpu_random_state_match=True,gpu_initialized=False)))


def run(root):
    import process,courier,produce
    if courier.ROOT!=FORGE or not courier.WORK.is_dir():raise ValueError('Use a pinned Forge')
    root=study.private(root.resolve(strict=True))
    if any(root==p or root in p.parents or p in root.parents for p in (FORGE,courier.WORK)):
        raise ValueError('Use a private study root')
    source=study.private(root/'cases/fridgehinge')
    req=courier.spec(study.request(study.cases()['fridge']))
    base=produce.pretrained('people')
    tracker=courier.read(source/'tracking.json')
    if (courier.read(source/'request.json')!=req or (source/'reference.jpg').exists()
            or tracker['family']!='people' or tracker['actor']!=req['id']
            or base is None or tracker['initial']!=stamp(base)):
        raise ValueError('Use the original biped family and synthetic fixture')
    rows=[]
    waiting=lambda:study.reserve(courier.WORK)
    for _ in range(3):
        if waiting():raise InterruptedError('Player work takes priority')
        with tempfile.TemporaryDirectory(dir=root) as trial:
            env=dict(os.environ,CUDA_VISIBLE_DEVICES='-1',TMPDIR=trial,
                     MOCAP_CREATURE=str(source/'assets'/req['id']))
            if not priority.attempt([process.AM,'-B','-I',SCRIPT,'--cpu'],waiting,env=env,cwd=trial):
                raise InterruptedError('Player work takes priority')
            rows.append(courier.read(Path(trial)/'timings.json'))
    stats=dict(model='biped',trials=rows,median_import_s=statistics.median(x['import_s'] for x in rows),
               median_difference_s=statistics.median(x['difference_s'] for x in rows),new_films=0)
    target=study.private(root/'replays')/('reader-startup-'+str(time.time_ns())+'.json')
    with target.open('x') as f:json.dump(stats,f,indent=2,allow_nan=False)
    print('Measured',target.name,'CPU setup difference',stats['median_difference_s'],flush=True)


if __name__=='__main__':
    os.umask(0o077)
    study.offline()
    os.environ['CUDA_VISIBLE_DEVICES']='-1'
    if sys.argv[1:]==['--cpu']:
        if any(Path.cwd().iterdir()):raise ValueError('Use a fresh scratch directory')
        pair(FORGE/'Readers/people.pt')
    else:
        parser=argparse.ArgumentParser(description=__doc__)
        parser.add_argument('root',type=Path)
        run(parser.parse_args().root)
