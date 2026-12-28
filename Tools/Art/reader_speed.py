"""Measure per-batch GPU work and exposed input stalls during a local tracker fit.

Run with the Sabin AnyMove interpreter and a staged Forge on PYTHONPATH.
Only use completed TRELLIS.2 jobs as sources. Results go in a new study,
leaving the player's reader, source views and takes untouched.
"""
import argparse
import fcntl
import os
from pathlib import Path
import re
import time


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('release',type=Path)
    p.add_argument('label')
    p.add_argument('source',type=Path)
    p.add_argument('--workers',type=int)
    p.add_argument('--gain',type=float,default=1.)
    p.add_argument('--head-gain',type=float,default=1.)
    p.add_argument('--freeze-after',type=int,default=0,choices=range(10))
    p.add_argument('--freeze',type=int,default=0,choices=range(13))
    p.add_argument('--passes',type=int)
    p.add_argument('--coarse-epochs',type=int,default=0,choices=range(7))
    p.add_argument('--patches',type=int,default=24,choices=range(16,33))
    p.add_argument('--layout',choices=['nchw','nhwc'],default='nchw')
    args=p.parse_args()
    os.umask(0o077)
    release=args.release.resolve(strict=True)
    root=release.parent
    source=args.source.resolve(strict=True)
    if (not re.fullmatch(r'[a-z0-9_]{1,36}',args.label) or
            source.parent not in (root/'jobs',root/'studies/reshoots') or
            not .25<=args.gain<=5 or not .25<=args.head_gain<=5 or
            (args.workers is not None and not 1<=args.workers<=20) or
            (args.passes is not None and not 1<=args.passes<=12)):
        raise ValueError('Check study parameters')
    import courier,process,footage
    if courier.WORK.resolve()!=root/'jobs':
        raise ValueError('Wrong stage')
    out=root/'studies/readers'/args.label
    info=courier.read(source/'tracking.json')
    actor=courier.validate(dict(id=info['actor']))
    net=release/'Readers'/(info['family']+'.pt')
    original=courier.read(source/'Readers'/net.with_suffix('.json').name)
    if (courier.read(source/'state.json')['stage']!='ready' or
            courier.read(source/'state.json')['generator']!='TRELLIS.2' or
            net.parent!=release/'Readers' or net.stem!=info['family'] or
            footage.digest(net)!=info['initial'] or original['schedule']['name']!='reference'):
        raise ValueError('Unmatched studio inputs')
    os.environ['MOCAP_CREATURE']=str(source/'assets'/actor)
    out.mkdir(mode=0o700,parents=True,exist_ok=False)
    os.chdir(out)
    with (courier.WORK/'production.lock').open('a') as guard:
        fcntl.flock(guard,fcntl.LOCK_EX)
        if process.free_vram()<41500:
            raise RuntimeError('GPU is busy')
        import adapt
        import torch
        import numpy as np
        t0=time.monotonic()
        record=dict(config=vars(args)|dict(release=release.name,source=source.name),
                    actor=actor,family=info['family'],initial=info['initial'],seed=original['seed'],
                    device=torch.cuda.get_device_name(),passes=[])
        class TrialComplete(Exception):pass
        from mocap.model import MEAN,STD,HM
        from torch.nn import functional as fn
        class TimedModel(adapt.JointReader):
            def forward(self,x):
                # Reduce patch count during early updates only. Keep all
                # training targets, heatmaps and held-out renders full size.
                if not self.training or self.updates>=args.coarse_epochs:
                    return super().forward(x)
                n=args.patches
                x=fn.interpolate(x,size=(14*n,14*n),mode='bilinear',align_corners=False,antialias=True)
                features=self.backbone(pixel_values=(x-MEAN.to(x))/STD.to(x)).last_hidden_state
                f=self.neck(features[:,1+self.n_reg:].transpose(1,2).reshape(x.shape[0],-1,n,n))
                f=self.up1(fn.interpolate(f,size=(2*n,2*n),mode='bilinear',align_corners=False))
                return self.out(self.up2(fn.interpolate(f,size=(HM,HM),mode='bilinear',align_corners=False)))
            def __init__(self,*a,**kw):
                super().__init__(*a,**kw)
                record['layers']=len(self.backbone.encoder.layer)
                record['trainable']=sum(p.numel() for p in self.parameters() if p.requires_grad)
                record['attention']=self.backbone.config._attn_implementation
                self.updates=0
                self.sample=None
                def stamp(stage):
                    e=torch.cuda.Event(enable_timing=True)
                    e.record()
                    self.sample.append((stage,e))
                def hook(stage):
                    def sample(module,inputs,out):
                        if self.sample is None:return
                        stamp(stage)
                        tensor=out if isinstance(out,torch.Tensor) else out.last_hidden_state
                        if tensor.requires_grad:tensor.register_hook(lambda grad:stamp(stage+'_grad'))
                    return sample
                for k in ('backbone','neck','up1','up2','out'):
                    getattr(self,k).register_forward_hook(hook(k))
                models.append(self)
            def cuda(self,*a,**kw):
                if args.layout=='nhwc':return self.to(device='cuda',memory_format=torch.channels_last)
                return super().cuda(*a,**kw)
        models=[]
        adapt.JointReader=TimedModel
        class ClockedLoader(adapt.DataLoader):
            def __init__(self,dataset,*a,**kw):
                self.training=kw['shuffle']
                if self.training and args.workers:
                    kw['num_workers']=args.workers
                super().__init__(dataset,*a,**kw)
            def __iter__(self):
                rows=[]
                t=time.monotonic()
                updates=sum(k['stage']=='update' for k in record['passes'])
                models[-1].updates=updates
                if args.freeze and self.training and updates==args.freeze_after:
                    backbone=models[-1].backbone
                    backbone.embeddings.requires_grad_(False)
                    for layer in backbone.encoder.layer[:args.freeze]:
                        layer.requires_grad_(False)
                    record['tuned_remaining']=sum(w.numel() for w in models[-1].parameters() if w.requires_grad)
                batches=super().__iter__()
                samples=[]
                def event():
                    e=torch.cuda.Event(enable_timing=True)
                    e.record()
                    return e
                for i in range(len(self)):
                    first=event()
                    start=time.monotonic()
                    batch=next(batches)
                    delay=time.monotonic()-start
                    run=event()
                    if self.training and i%7==4:
                        samples.append([('input',run)])
                        models[-1].sample=samples[-1]
                    yield batch
                    end=event()
                    if models[-1].sample is not None:
                        samples[-1].append(('remaining',end))
                        models[-1].sample=None
                    rows.append((first,run,end,delay))
                torch.cuda.synchronize()
                wall=time.monotonic()-t
                part='update' if self.training else 'grade'
                entry=dict(stage=part,workers=self.num_workers,seconds=round(wall,4),
                    gpu_work=round(sum(b.elapsed_time(c)for a,b,c,d in rows)/1e3,4),
                    exposed_input=round(sum(a.elapsed_time(b)for a,b,c,d in rows)/1e3,4),
                    cpu_get=round(sum(d for a,b,c,d in rows),4),
                    median_ms=round(float(np.median([b.elapsed_time(c)for a,b,c,d in rows])),3),
                    batches=len(rows),elapsed=round(time.monotonic()-t0,4))
                if samples:
                    entry['step_ms']={name:round(float(np.median([s[j-1][1].elapsed_time(s[j][1]) for s in samples])),4)
                        for j,(name,_) in enumerate(samples[0]) if j}
                    entry['peak_mib']=round(torch.cuda.max_memory_allocated()/1048576)
                    print(record['attention'],args.layout,flush=True)
                print(entry,flush=True)
                record['passes'].append(entry)
                courier.save(out/'clock.json',record)
                if args.passes and not self.training and sum(k['stage']=='update' for k in record['passes'])>=args.passes:
                    raise TrialComplete()
        adapt.DataLoader=ClockedLoader
        import dataclasses
        choose=adapt.reader_plan.choose
        def adjust(*aa,**kk):
            profile=choose(*aa,**kk)
            return dataclasses.replace(profile,backbone=profile.backbone*args.gain,head=profile.head*args.head_gain)
        adapt.reader_plan.choose=adjust
        try:
            adapt.train(source/'Samples'/info['family'],net,out/net.name,
                        policy='reference',seed_value=original['seed'])
        except TrialComplete:
            record['truncated']=True
            (out/net.with_suffix('.partial').name).unlink(missing_ok=True)
        else:
            record['output']=footage.digest(out/net.name)
            record['fit']=courier.read(out/net.with_suffix('.json').name)
        record['duration']=round(time.monotonic()-t0,4)
        courier.save(out/'clock.json',record)
        print('Timing complete',record['duration'],flush=True)


if __name__=='__main__':
    main()
