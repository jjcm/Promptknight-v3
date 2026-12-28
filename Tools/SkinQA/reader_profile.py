"""Compare paired-reader training steps on one fixed, full-resolution batch.

A private speed probe, separate from quality trials. No camera work, weights
saved, live job access or changes to production settings. Includes forward,
loss, backward, clipping and AdamW. Excludes loading and validation.
"""
import argparse
from contextlib import nullcontext
import fcntl
import json
import math
import os
from pathlib import Path
import shutil
import statistics
import sys
import tempfile
import time

SCRIPT=Path(__file__).resolve()
FORGE=SCRIPT.parents[2]
sys.path[:0]=[str(SCRIPT.parent),str(FORGE/'Tools/Forge')]
import priority
import production_checkpoint as checkpoint
import replay
import study

MODES={'reference':(False,0),'channels_last':(True,0),'late_six':(True,6),
       'late_two':(True,10),'head':(True,12)}
ATTENTION={'reference':None,'flash':'FLASH_ATTENTION','cudnn':'CUDNN_ATTENTION',
           'efficient':'EFFICIENT_ATTENTION'}
FIELDS=('forward','target','backward','update')
WARMUP=3
MEASURE=12


def restrict(model,count):
    """Leave the heatmap layers trainable in every arm."""
    if not count:return
    trunk=model.backbone
    blocks=trunk.encoder.layer
    if len(blocks)!=12 or not 1<=count<=12:raise ValueError('Expected DINOv2-B')
    if count==12:
        trunk.requires_grad_(False)
    else:
        trunk.embeddings.requires_grad_(False)
        for block in blocks[:count]:block.requires_grad_(False)


def summarize(series):
    rows=[]
    for values in series:
        if len(values)!=MEASURE:raise ValueError('Incomplete timing series')
        for sample in values:
            if len(sample)!=len(FIELDS) or any(t<=0 or not math.isfinite(t) for t in sample):
                raise ValueError('Invalid step timer')
            rows.append(sample)
    if len(series)!=2:raise ValueError('Expected both orders')
    def med(x):return round(statistics.median(x),4)
    result={k:med(values) for k,values in zip(FIELDS,zip(*rows),strict=True)}
    return dict(step_ms=med([sum(r) for r in rows]),first_ms=med([sum(r) for r in series[0]]),
                second_ms=med([sum(r) for r in series[1]]),stages_ms=result)


def measure(attention=False):
    import adapt
    import torch
    import reader_views
    from mocap.model import SIZE
    candidate=Path('paws2.pt')
    weights=torch.load(candidate,map_location='cpu',weights_only=True)
    paths=sorted(Path('samples').glob('*_meta.json'))
    if not len(paths)==16 or SIZE!=448:raise ValueError('Missing probe batch')
    data=reader_views.TrainingViews(paths,1793)
    image,target,_=torch.utils.data.default_collate([data[i] for i in range(32)])
    image,target=image.cuda(),target.cuda()
    if image.shape!=(32,3,448,448) or target.shape!=(32,27,2):
        raise ValueError('Unexpected batch geometry')
    plan=adapt.reader_plan.choose('paws2','reference')
    if plan.batch!=32:raise ValueError('Expected the 32-view schedule')
    modes={name:MODES['reference'] for name in ATTENTION} if attention else MODES
    def bench(name):
        torch.manual_seed(1793)
        use_nhwc,frozen=modes[name]
        model=adapt.JointReader(27)
        model.load_state_dict(weights['state_dict'],strict=True)
        model.train()
        if attention and model.backbone.config._attn_implementation!='sdpa':
            raise ValueError('Reader must dispatch to scaled dot product attention')
        restrict(model,frozen)
        model.to(device='cuda',memory_format=torch.channels_last if use_nhwc else torch.contiguous_format)
        if not frozen and not all(p.requires_grad for p in model.neck.parameters()):
            raise ValueError('Frozen head')
        feature=list(model.backbone.parameters())
        head=[p for k,p in model.named_parameters() if not k.startswith('backbone.')]
        opt=torch.optim.AdamW([{'params':feature},{'params':head}],weight_decay=.035,fused=True)
        n=WARMUP+MEASURE
        timers=[[torch.cuda.Event(enable_timing=True) for _ in range(5)] for _ in range(n)]
        torch.cuda.synchronize()
        torch.cuda.reset_peak_memory_stats()
        for i,row in enumerate(timers):
            opt.param_groups[0]['lr'],opt.param_groups[1]['lr']=plan.steps(0,i,117)
            row[0].record()
            with torch.autocast('cuda',dtype=torch.bfloat16):
                prediction=model(image)
            if i==0 and attention:first=prediction.detach()
            row[1].record()
            error=1000.*(prediction.float()-adapt.heatmaps(target)).square().mean()
            opt.zero_grad(set_to_none=True)
            row[2].record()
            error.backward()
            row[3].record()
            norm=torch.nn.utils.clip_grad_norm_(model.parameters(),1.1)
            opt.step()
            row[4].record()
        torch.cuda.synchronize()
        if not math.isfinite(error.item()) or not math.isfinite(norm.item()):
            raise ValueError('Unstable benchmark')
        measurements=[[a.elapsed_time(b) for a,b in zip(row,row[1:])] for row in timers[WARMUP:]]
        details=dict(trainable=sum(p.numel() for p in model.parameters() if p.requires_grad),
                     peak_mib=round(torch.cuda.max_memory_allocated()/(1<<20),1))
        if attention:
            # The reference feeds unmasked frames. Its unused mask token may
            # legitimately have no gradient. Require the entire active graph.
            unused=[name for name,p in model.named_parameters() if p.grad is None]
            if (not all(p.requires_grad for p in model.parameters()) or
                    any(name!='backbone.embeddings.mask_token' for name in unused)):
                raise ValueError(f'Unexpected frozen or unused weights {unused}')
            details.update(loss=error.item(),grad_norm=norm.item(),unused=unused)
            return measurements,details,(first.float().cpu(),prediction.detach().float().cpu())
        return measurements,details,None

    measures={k:[] for k in modes}
    info={}
    unsupported=[]
    reference=None
    for name in [*modes,*reversed(modes)]:
        if name in unsupported:continue
        torch.cuda.empty_cache()
        backend=ATTENTION[name] if attention else None
        ctx=nullcontext()
        if backend:
            from torch.nn.attention import sdpa_kernel,SDPBackend
            ctx=sdpa_kernel(getattr(SDPBackend,backend))
        try:
            with ctx:times,summary,outputs=bench(name)
        except RuntimeError as exc:
            reason=str(exc).lower()
            if (not backend or measures[name] or
                    not any(s in reason for s in ('no viable backend','no available kernel',
                                                  'no execution plans support','no execution plans built'))):
                raise
            unsupported.append(name)
            print(name,'not supported for this batch',flush=True)
            continue
        if attention:
            if reference is None:reference=outputs
            for moment,measured,control in zip(('initial','final'),outputs,reference,strict=True):
                error=(measured-control).abs()
                if not torch.isfinite(error).all():raise ValueError('Invalid heatmap')
                summary[moment+'_max_delta']=error.max().item()
                summary[moment+'_mean_delta']=error.mean().item()
        measures[name].append(times)
        info.setdefault(name,[]).append(summary)
        print(name,summary,'ms',round(statistics.median(map(sum,times)),3),flush=True)
    results={}
    for k,pair in info.items():
        stats=summarize(measures[k])
        if attention:
            if any((i['trainable'],i['unused'])!=(info['reference'][0]['trainable'],info['reference'][0]['unused']) for i in pair):
                raise ValueError('Mismatched number of trainable weights')
            results[k]=dict(runs=pair,**stats)
        else:results[k]=dict(pair[-1],**stats)
    extra=dict(attention=True,unsupported=unsupported) if attention else {}
    checkpoint.write(Path('profile.json'),dict(case='bulldog',batch=32,edge=448,warmup=WARMUP,
        measured=MEASURE,orders=2,units='CUDA milliseconds per batch, training only',
        device=torch.cuda.get_device_name(0),torch=str(torch.__version__),modes=results,**extra))


def run(root,source,attention=False):
    study.offline()
    import courier,process,produce
    item=study.cases()['bulldog']
    key=study.request(item)['id']
    root=study.private(root.resolve(strict=True))
    source=study.private(source.resolve(strict=True))
    if courier.ROOT!=FORGE or not courier.WORK.is_dir():raise ValueError('Expected a pinned Forge')
    for path in (root,source):
        if any(path==p or path in p.parents or p in path.parents for p in (FORGE,courier.WORK)):
            raise ValueError('Expected a private study')
    if shutil.disk_usage(root).free<32<<30 or shutil.disk_usage(FORGE).free<25<<30:
        raise OSError('Reserve headroom for players')
    receipt=study.private(root/'replays')
    with tempfile.TemporaryDirectory(dir=receipt) as where:
        folder=Path(where)
        with (source/'study.lock').open('rb') as lock:
            fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
            tracking=courier.read(source/'tracking.json')
            family=produce.pretrained('paws2')
            if (source.name!='bulldog' or (source/'reference.jpg').exists() or
                    courier.read(source/'request.json')!=courier.spec(study.request(item)) or
                    tracking['family']!='paws2' or tracking['actor']!=key or
                    not family or tracking['initial']!=checkpoint.digest(family) or
                    tracking['model']!=checkpoint.digest(source/'Readers/paws2.pt')):
                raise ValueError('Expected the recorded bulldog and family reader')
            (folder/'assets').symlink_to(source/'assets')
            shutil.copy2(family,folder/'paws2.pt')
            samples=study.private(folder/'samples')
            for i in [*range(1,15),16,17]:
                for suffix in ('_meta.json','_front.png','_side.png'):
                    name=f'{i:05}'+suffix
                    shutil.copy2(source/'Samples/paws2'/name,samples/name)
            env=dict(produce.ENV,**produce.TRAINENV,MOCAP_CREATURE='assets/'+key)
            cmd=[produce.AM,'-B','-u',SCRIPT,'--measure']
            if attention:cmd.append('--attention')
            while True:
                with replay.reserve_gpu(courier.WORK,process,41400):
                    if priority.attempt(cmd,lambda:study.reserve(courier.WORK),env=env,cwd=folder):
                        break
            result=courier.read(folder/'profile.json')
            checkpoint.write(receipt/f'reader-profile-{time.time_ns()}.json',result)
            print('Training milliseconds',{k:r['step_ms'] for k,r in result['modes'].items()},flush=True)


def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,required=True)
    parser.add_argument('--source',type=Path,required=True)
    parser.add_argument('--attention',action='store_true',
                        help='Test SDPA kernels with an unfrozen model and identical inputs')
    opts=parser.parse_args()
    run(opts.root,opts.source,opts.attention)


if __name__=='__main__':
    if sys.argv[1:] in (['--measure'],['--measure','--attention']):measure('--attention' in sys.argv)
    else:main()
