"""Compare two trained, soft-hover readers on 192 independent paired views.

Run only from a pinned offline QA forge. This never writes a player model
or a camera take. Neither reader sees these synthetic probes while training.
"""
from concurrent.futures import ProcessPoolExecutor
from contextlib import chdir
import argparse
import fcntl
import os
from pathlib import Path
import shutil
import sys
import time

SCRIPT=Path(__file__).resolve()
FORGE=SCRIPT.parents[2]
sys.path[:0]=[str(SCRIPT.parent),str(FORGE/'Tools/Forge')]
import study
import priority
import replay


def score():
    """Invoked from the study in the local AnyMove interpreter."""
    import process
    sys.path.insert(0,str(process.CAP))
    import torch
    import numpy as np
    from mocap.model import JointReader,decode,SIZE,HM
    from mocap.train import Views
    from torch.utils.data import DataLoader
    import courier,production_checkpoint as checkpoint
    labels=[k['name'] for k in courier.read(Path('samples/labels.json'))['keypoints']]
    if labels[4]!='keel' or len(labels)!=18:raise ValueError('Expected a floating subject')
    paths=sorted(Path('holdout').glob('*_meta.json'))
    if [int(f.name[:5]) for f in paths]!=list(range(1728,1920)):
        raise ValueError('Incomplete or overlapping holdout')
    # Materialize exactly the same images, transforms and labels for both.
    samples=list(DataLoader(Views(paths,False),batch_size=32,num_workers=3))
    def evaluate(path):
        row=torch.load(path,map_location='cpu',weights_only=True)
        if row['names']!=labels:raise ValueError('Wrong landmarks in tracking model')
        model=JointReader(len(labels))
        model.load_state_dict(row['state_dict'],strict=True)
        model=model.cuda().eval()
        errors=[]
        with torch.inference_mode():
            for image,target,transform in samples:
                with torch.autocast('cuda',dtype=torch.bfloat16):
                    heat=model(image.cuda()).float()
                centers,_=decode(heat)
                delta=(centers.cpu()*(SIZE/HM)-target).norm(dim=-1)
                errors.append((delta*transform[:,None,2]/(SIZE*transform[:,None,3])).numpy())
        e=np.concatenate(errors)
        if e.shape!=(384,18) or not np.isfinite(e).all():raise ValueError('Invalid holdout scores')
        r=lambda x:round(float(x),4)
        return dict(epochs=int(row['epoch'])+1,front=r(e[::2].mean()),side=r(e[1::2].mean()),
                    p95=r(np.quantile(e,.95)),keel=r(e[:,4].mean()),keel_p95=r(np.quantile(e[:,4],.95)),
                    worst_joint_mean=r(e.mean(0).max()))
    result={label:evaluate(label+'.pt') for label in ('cold','adapted')}
    checkpoint.write(Path('holdout.json'),result)
    print('Holdout',result,flush=True)


def render(bind,out):
    import camera
    out.mkdir(mode=0o700)
    with ProcessPoolExecutor(6,initializer=camera.worker_init,initargs=([bind],out)) as pool:
        batches=[range(i,i+16) for i in range(1728,1920,16)]
        if sum(pool.map(camera.render_batch,batches))!=192:raise ValueError('Missing holdout views')


def rejection(folder):
    """Summarize a completed validation miss, keeping malformed runs as failures."""
    import math
    import courier,reader_plan
    train=courier.read(folder/'adapted.pivot.json')
    plan=reader_plan.choose('hover','reference')
    history=train['after']
    if (train['family']!='hover' or not train['floating_pivot'] or train['goal_met']
            or train['count']!=1728 or train['validation']!=116 or
            plan.main!=train['passes'] or plan.main!=len(history) or
            train['schedule']!={**vars(plan),'quality':list(plan.quality)} or
            any((folder/file).exists() for file in ('adapted.pt','adapted.partial','adapted.json'))):
        raise ValueError('Unexpected reader failure')
    scores=[]
    for i,row in enumerate(history):
        rank=plan.selection(i,row['means'],row['p95'])
        if (i!=row['epoch'] or not rank[0] or not math.isfinite(rank[1]) or
                not math.isfinite(row['elapsed']) or row['elapsed']<=0 or
                (i and row['elapsed']<=history[i-1]['elapsed'])):
            raise ValueError('Inconsistent reader validation history')
        scores.append(rank)
    chosen=scores.index(min(scores))
    if train['selected']!=chosen or min(scores)[1]>16:
        raise ValueError('Unexpected reader selection')
    selected=history[chosen]
    return dict(case='jellyfish',accepted=False,joints=18,units='camera layout pixels',
            training_pairs=train['count']-train['validation'],validation_pairs=train['validation'],
            test_pairs=0,new_films=0,fit_seconds=history[-1]['elapsed'],passes=train['passes'],
            selected_pass=chosen+1,goal=dict(mean=plan.quality[0],p95=plan.quality[1]),
            validation_p95=round(selected['p95'],4),
            validation_means={name:round(x,4) for name,x in selected['means'].items()})


def compare(root,suffix):
    study.offline()
    import courier,produce,process,reader_plan
    import production_checkpoint as checkpoint
    root=study.private(root.resolve(strict=True))
    if (courier.ROOT!=FORGE or not courier.WORK.is_dir() or
            any(root==p or p in root.parents or root in p.parents for p in (FORGE,courier.WORK))):
        raise ValueError('Use a dedicated study directory beside a pinned forge')
    item=study.cases()['jellyfish']
    source=study.private(root/'cases'/study.slot(item,suffix))
    req=courier.spec(study.request(item))
    key=req['id']
    seed=produce.pretrained('hover')
    if not seed:raise ValueError('Missing verified hover reader')
    # Wait outside the GPU lock for a finished, immutable source subject.
    with (source/'study.lock').open('rb') as lock:
        fcntl.flock(lock,fcntl.LOCK_SH)
        info=courier.read(source/'tracking.json')
        bind=Path('Binds/Local')/key
        model=source/'Readers/hover.pt'
        if (courier.read(source/'request.json')!=req or (source/'reference.jpg').exists()
                or info['initial'] or info['family']!='hover' or info['actor']!=key
                or info['generator']!=produce.GENERATOR or info['model']!=checkpoint.digest(model)
                or info['binding']!=checkpoint.digest(source/'binding.json')
                or courier.read(source/bind/'rig.json')['aux']['rigid']):
            raise ValueError('The source must be the original cold-trained, soft synthetic jellyfish')
        if shutil.disk_usage(root).free < 30<<30:raise OSError('Disk room for players')
        dest=study.private(root/'replays')/('pivot-'+str(time.time_ns()))
        study.private(dest)
        print('Pivot comparison',dest.name,flush=True)
        with chdir(dest):
            shutil.copytree(source/'assets','assets')
            shutil.copytree(source/bind,bind)
            shutil.copyfile(model,'cold.pt')
            shutil.copytree(source/'Samples/hover','samples')
    with chdir(dest):
        if [int(p.name[:5]) for p in sorted(Path('samples').glob('*_meta.json'))]!=list(range(1728)):
            raise ValueError('Expect exactly the original 1,728 training pairs')
        env=dict(produce.ENV,**produce.TRAINENV,MOCAP_CREATURE='assets/'+key)
        def guarded(cmd):
            while True:
                with replay.reserve_gpu(courier.WORK,process,required=41400):
                    start=time.monotonic()
                    if priority.attempt(cmd,lambda:study.reserve(courier.WORK),env=env):
                        return round(time.monotonic()-start,3)
                    print('Returning GPU to the queue',flush=True)
        while study.reserve(courier.WORK):time.sleep(5)
        import subprocess
        command=[produce.AM,'-u',produce.HERE/'adapt.py','samples',seed,'adapted.pt',
                 '--policy','reference','--floating-transfer']
        try:
            duration=guarded(command)
        except subprocess.CalledProcessError as error:
            if error.returncode!=1 or not Path('adapted.pivot.json').is_file():raise
            miss=rejection(Path('.'))
            checkpoint.write(Path('comparison.json'),miss)
            print('Reader held',miss,flush=True)
            return
        render(bind,Path('holdout'))
        train=courier.read(Path('adapted.json'))
        selected=train['after'][train['selected']]
        plan=reader_plan.choose('hover','reference')
        if (not train['floating_pivot'] or not train['goal_met'] or train['family']!='hover'
                or not plan.enough(selected['epoch'],selected['means'],selected['p95'])):
            raise ValueError('Transfer did not clear the standard validation targets')
        guarded([produce.AM,'-I','-B',SCRIPT,'--score'])
        test=courier.read(Path('holdout.json'))
        outcome=dict(case='jellyfish',accepted=True,views=384,joints=18,units='camera layout pixels',
            training_pairs=1728-train['validation'],test_pairs=192,new_films=0,adapted_wall_s=duration,
            passes=train['passes'],validation_pairs=train['validation'],
            validation_p95=round(selected['p95'],4),holdout=test)
        checkpoint.write(Path('comparison.json'),outcome)
        print('Compared',outcome,flush=True)


def main():
    os.umask(0o077)
    if sys.argv[1:]==['--score']:
        study.offline()
        return score()
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',required=True,type=Path)
    parser.add_argument('--suffix',required=True)
    args=parser.parse_args()
    compare(args.root,args.suffix)


if __name__=='__main__':main()
