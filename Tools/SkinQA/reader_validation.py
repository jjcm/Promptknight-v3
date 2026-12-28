"""Measure repeated CPU batch preparation for two original validation sets.

Uses only the held-out samples that were already rendered. No camera, GPU,
training, network calls, inference, or writes to the original study. Pinning
and model work can overlap with the loader on GPU runs. The CPU times below
cannot be subtracted from player wait time.
"""
import argparse
import fcntl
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
from reader_startup import stamp

SETS={'people':('fridge','hinge',1728),'paws2':('centaur','gauntlet',2016)}


def measure(family):
    if os.environ.get('CUDA_VISIBLE_DEVICES')!='-1':raise ValueError('CPU only')
    import process
    sys.path.insert(0,str(process.CAP))
    import torch
    from torch.utils.data import DataLoader
    from mocap.train import Views
    from reader_plan import choose
    torch.set_num_threads(1)
    if torch.cuda.is_initialized():raise RuntimeError('Unexpected GPU context')
    files=sorted(Path('samples').glob('*_meta.json'))
    count=SETS[family][-1]
    if len(files)!=count or any(p.name!=f'{i:05d}_meta.json' for i,p in enumerate(files)):
        raise ValueError('Incomplete synthetic source')
    heldout=files[::15]
    plan=choose(family,'reference')
    training_views=(len(files)-len(heldout))*2
    def loader():
        return DataLoader(Views(heldout,False),batch_size=plan.batch,shuffle=False,drop_last=False,
                          num_workers=3,pin_memory=False,persistent_workers=True,prefetch_factor=2)
    def elapsed(start):return round(time.perf_counter()-start,6)

    # Iterate the unmodified loader and then reuse only the first fixed
    # validation batch list. Prove every image, label and transform and
    # check the stream used to draw subsequent training permutations.
    torch.manual_seed(1793)
    source=loader()
    t=time.perf_counter()
    first=list(source)
    cold=elapsed(t)
    size=sum(x.nbytes for batch in first for x in batch)
    if (sum(len(x[0]) for x in first)!=len(heldout)*2 or size>700<<20 or
            any(x.device.type!='cpu' for batch in first for x in batch)):
        raise ValueError('Unexpected validation dimensions')
    durations=[]
    permutations=[]
    for _ in range(plan.main):
        permutations.append(torch.randperm(training_views))
        t=time.perf_counter()
        batch=list(source)
        durations.append(elapsed(t))
        if len(first)!=len(batch) or any(
            len(lhs)!=3 or len(rhs)!=3 or any(not torch.equal(a,b) for a,b in zip(lhs,rhs))
            for lhs,rhs in zip(first,batch)):
            raise ValueError('Validation tensors changed')
        del batch
    rng=torch.get_rng_state()
    del source
    torch.manual_seed(1793)
    again=loader()
    initial=list(again)
    del again
    if len(first)!=len(initial) or any(not torch.equal(a,b) for l,r in zip(first,initial) for a,b in zip(l,r)):
        raise ValueError('Cold reload changed samples')
    for expected in permutations:
        if not torch.equal(expected,torch.randperm(training_views)):raise ValueError('Sampler shifted')
    if not torch.equal(rng,torch.get_rng_state()) or torch.cuda.is_initialized():
        raise ValueError('Runtime state changed')
    return dict(family=family,policy=plan.name,batch=plan.batch,views=2*len(heldout),
                heldout_mib=round(size/(1<<20),3),first_s=cold,repeated_s=durations,
                median_reload_s=statistics.median(durations),total_reload_s=round(sum(durations),6),
                matching_tensors=len(first)*3*(plan.main+1),sampler_orders_matched=len(permutations),
                cpu_random_state_match=True,gpu_initialized=False)


def run(root):
    import process,courier,produce
    if courier.ROOT!=FORGE or not courier.WORK.is_dir():raise ValueError('Use a pinned Forge')
    root=study.private(root.resolve(strict=True))
    if any(root==p or root in p.parents or p in root.parents for p in (FORGE,courier.WORK)):
        raise ValueError('Use a private study root')
    rows=[]
    waiting=lambda:study.reserve(courier.WORK)
    for family,(actor,suffix,_) in SETS.items():
        if waiting():raise InterruptedError('Player work takes priority')
        source=study.private(root/'cases'/(actor+suffix))
        with (source/'study.lock').open('rb') as lock,tempfile.TemporaryDirectory(dir=root) as trial:
            fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
            req=courier.spec(study.request(study.cases()[actor]))
            base=produce.pretrained(family)
            tracker=courier.read(source/'tracking.json')
            if (courier.read(source/'request.json')!=req or (source/'reference.jpg').exists()
                    or tracker['family']!=family or tracker['actor']!=req['id']
                    or base is None or tracker['initial']!=stamp(base)
                    or courier.read(source/'state.json')['stage']!='ready'):
                raise ValueError('Use the original synthetic fixtures and reader family')
            (Path(trial)/'samples').symlink_to(source/'Samples'/family)
            env=dict(os.environ,CUDA_VISIBLE_DEVICES='-1',TMPDIR=trial,
                     MOCAP_CREATURE=str(source/'assets'/req['id']))
            if not priority.attempt([process.AM,'-B','-I',SCRIPT,'--cpu',family],waiting,env=env,cwd=trial):
                raise InterruptedError('Player work takes priority')
            rows.append(courier.read(Path(trial)/'timings.json'))
    result=dict(cpu_only=True,new_films=0,new_samples=0,pin_memory=False,workers=3,trials=rows)
    target=study.private(root/'replays')/('reader-validation-'+str(time.time_ns())+'.json')
    with target.open('x') as f:json.dump(result,f,indent=2,allow_nan=False)
    print('Measured',target.name,[r['total_reload_s'] for r in rows],flush=True)


if __name__=='__main__':
    os.umask(0o077)
    study.offline()
    os.environ['CUDA_VISIBLE_DEVICES']='-1'
    if len(sys.argv)==3 and sys.argv[1]=='--cpu' and sys.argv[2] in SETS:
        if {p.name for p in Path.cwd().iterdir()}!={'samples'}:raise ValueError('Use a clean scratch directory')
        with Path('timings.json').open('x') as f:json.dump(measure(sys.argv[2]),f,allow_nan=False)
    else:
        parser=argparse.ArgumentParser(description=__doc__)
        parser.add_argument('root',type=Path)
        run(parser.parse_args().root)
