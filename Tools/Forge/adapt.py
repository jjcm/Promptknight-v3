"""Fine-tune a video joint reader for the actual new mesh before optical tracking.
Uses existing AnyMove image augmentation, joint model and continuous decoder.
"""
from pathlib import Path
import argparse,sys,json,time,os
import numpy as np
import torch
from torch.utils.data import DataLoader
from mocap.model import JointReader,decode,SIZE,HM
from mocap.train import Views,heatmaps
import reader_plan,reader_views,reader_resume

def grade(model,loader):
    with torch.inference_mode():
        model.eval()
        results=[]
        for image,target,transform in loader:
            with torch.autocast("cuda",dtype=torch.bfloat16):
                heat=model(image.cuda(non_blocking=True)).float()
            centers,reliability=decode(heat)
            error=(centers.cpu()*(SIZE/HM)-target).norm(dim=-1)
            error*=transform[:,None,2]/(SIZE*transform[:,None,3])
            results.append(error.numpy())
        e=np.concatenate(results)
        return {kind:float(e[j::2].mean()) for j,kind in enumerate(("front","side"))},float(np.quantile(e,.95))

def train(folder,source,out,epochs=None,batch=None,policy='reference',seed_value=1793,strict=False,
          checkpoint=False,floating_transfer=False):
    plan=reader_plan.choose(source.stem,policy,epochs,batch)
    batch=plan.batch
    if strict:
        if os.environ.get("CUBLAS_WORKSPACE_CONFIG") != ":4096:8":
            raise RuntimeError("Set CUBLAS_WORKSPACE_CONFIG=:4096:8 before starting this study")
        import random
        random.seed(seed_value)
        np.random.seed(seed_value)
        torch.use_deterministic_algorithms(True)
        torch.backends.cudnn.benchmark=False
    torch.manual_seed(seed_value)
    t0=time.monotonic()
    files=sorted(folder.glob("*_meta.json"))
    creature=Path(os.environ['MOCAP_CREATURE'])/'creature.json' if os.environ.get('MOCAP_CREATURE') else None
    remember=reader_resume.ShortMiss.eligible(source,out,files,policy,plan,strict,floating_transfer,creature)
    handoff=None
    if checkpoint or remember:
        from mocap import model as net,train as sample,layout
        dependencies=[Path(v.__file__) for v in (net,sample,layout)]
        if creature and creature.is_file():dependencies.append(creature)
        device=(str(torch.__version__),torch.version.cuda,torch.cuda.get_device_name(),
                np.__version__,reader_views.cv2.__version__)
        stamp=reader_resume.identity(folder,source,files,plan,seed_value,strict,dependencies,device)
        if remember:
            handoff=reader_resume.ShortMiss(out,stamp,source.stem,plan,seed_value,len(files))
            if handoff.route_to_full():
                # The caller already handles this miss by running the full
                # fit. Let that fit own its journal and all weight files.
                raise ValueError('Verified previous short miss, use the full tracking schedule')
    fields=json.loads((folder/"labels.json").read_text())["keypoints"]
    joints=[k["name"] for k in fields]
    model=JointReader(len(joints))
    seed=torch.load(source,map_location="cpu",weights_only=False)
    # The rigid family has the right pivot but the soft subject missed its
    # quality target after nine passes. Keep that comparison offline.
    floating=floating_transfer and reader_plan.floating_landmarks(source.stem,seed['names'],joints)
    if list(seed["names"])!=joints and not floating:
        if source.stem not in ('legs6','legs8'):
            raise ValueError("Joint layout is different from the family reader")
        import chela
        selection=chela.channels(seed['names'],joints)
        for field in ['out.weight','out.bias']:
            seed['state_dict'][field]=seed['state_dict'][field][selection]
    model.load_state_dict(seed["state_dict"],strict=True)
    del seed
    if strict:
        # DINOv2 downsamples the learned position table with an antialiased
        # bicubic filter. Its CUDA backward is nondeterministic. Keep the
        # family position table intact while adapting all other weights.
        position=[p for name,p in model.backbone.named_parameters()
                  if name.endswith(".position_embeddings")]
        if len(position)!=1:raise RuntimeError("Unknown image reader embedding layout")
        position[0].requires_grad_(False)
    if plan.name=='short':
        torch.set_float32_matmul_precision("high")
        model.to(device="cuda",memory_format=torch.channels_last)
    else:model.cuda()
    train_paths=[p for p in files if int(p.name[:5])%15]
    val_paths=[p for p in files if not int(p.name[:5])%15]
    if len(val_paths)<20:raise ValueError("No held-out motion samples")
    def batches(group,learning,workers):
        dataset=reader_views.TrainingViews(group,seed_value) if learning else Views(group,False)
        return DataLoader(dataset,batch_size=batch,shuffle=learning,drop_last=learning,
                   pin_memory=True,num_workers=workers,persistent_workers=True,prefetch_factor=2)
    study=batches(train_paths,True,plan.workers)
    if not len(study):raise ValueError("Not enough training views")
    validation=batches(val_paths,False,3)
    print(len(train_paths),"training,",len(val_paths),"validation",len(joints),"joints",flush=True)
    evaluation,old95=grade(model,validation)
    print("Before fitting",evaluation,old95,flush=True)
    feature=list(model.backbone.parameters())
    head=[v for k,v in model.named_parameters() if not k.startswith("backbone.")]
    opt=torch.optim.AdamW([{"params":feature},{"params":head}],weight_decay=.035,fused=True)
    best=(True,float("inf"))
    history=[]
    journal=None
    resumed=0
    if checkpoint:
        journal=reader_resume.Journal(out,stamp,plan)
        state=journal.read()
        if state:
            reader_resume.restore(state,model,opt,study)
            history=state['history']
            resumed=len(history)
            chosen=resumed-1
            selected=history[-1]
            best=plan.selection(chosen,selected['means'],selected['p95'])
            t0-=selected['elapsed']
            torch.save(dict(state_dict=model.state_dict(),names=joints,epoch=chosen,val=selected['means']),
                       out.with_suffix('.partial'))
            del state
            print('Resuming paired tracking after epoch',resumed,flush=True)
        else:journal.drop()
    for epoch in range(resumed,plan.main+plan.extra):
        study.dataset.epoch.fill_(epoch)
        model.train()
        for i,(image,target,_) in enumerate(study):
            opt.param_groups[0]["lr"],opt.param_groups[1]["lr"]=plan.steps(epoch,i,len(study))
            with torch.autocast("cuda",dtype=torch.bfloat16):
                heat=model(image.cuda(non_blocking=True))
            expected=heatmaps(target.cuda(non_blocking=True))
            err=1000.*(heat.float()-expected).square().mean()
            opt.zero_grad(set_to_none=True)
            err.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(),1.1)
            opt.step()
        scores,p95=grade(model,validation)
        rank=plan.selection(epoch,scores,p95)
        print(epoch,scores,"p95",p95,"in",round(time.monotonic()-t0,2),flush=True)
        history.append(dict(epoch=epoch,means=scores,p95=p95,elapsed=round(time.monotonic()-t0,3)))
        retry=reader_plan.persistent_biped_error(source.stem,policy,plan,history)
        if rank<best:
            best=rank
            chosen=epoch
            torch.save(dict(state_dict=model.state_dict(),names=joints,epoch=epoch,val=scores),out.with_suffix(".partial"))
            if journal and rank[0] and not retry and epoch+1<plan.main+plan.extra:
                journal.save(model,opt,history)
        if plan.enough(epoch,scores,p95):break
        if retry:
            # Use the existing missed-fit path, including deletion of
            # the provisional weights and the caller's unchanged fallback.
            print('Persistent biped error, switching to full tracking',flush=True)
            break
    # DataLoader workers are persistent. Drop the last references before a
    # failed short fit raises and the traceback holds this frame alive.
    del study,validation
    if best[1]>16:
        if journal:journal.drop()
        raise ValueError('Reader fit outside acceptable error for this body')
    report=dict(baseline=evaluation,initial_p95=old95,after=history,
                count=len(files),validation=len(val_paths),family=source.stem,
                schedule=vars(plan),selected=chosen,seed=seed_value,passes=len(history),
                strict=strict,floating_pivot=floating,resumed_after=resumed,
                goal_met=plan.enough(chosen,history[chosen]['means'],history[chosen]['p95']))
    if (plan.name=='short' or floating) and not report['goal_met']:
        out.with_suffix(".partial").unlink()
        if journal:journal.drop()
        if handoff:handoff.save(report)
        else:out.with_suffix(".pivot.json" if floating else ".short.json").write_text(json.dumps(report,indent=2))
        raise ValueError('Use the full tracking schedule for this actor')
    out.with_suffix(".json").write_text(json.dumps(report,indent=2))
    out.with_suffix(".partial").replace(out)
    if journal:journal.drop()
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument('folder',type=Path)
    p.add_argument('source',type=Path)
    p.add_argument('out',type=Path)
    p.add_argument('--epochs',type=int)
    p.add_argument('--policy',choices=['short','reference','auto'],default='reference')
    p.add_argument('--seed',type=int,default=1793)
    p.add_argument('--batch',type=int)
    p.add_argument('--strict',action='store_true',help='Fixed CUDA path for same-machine comparison studies')
    p.add_argument('--checkpoint',action='store_true',help='Resume the last improved pass of a private, preemptible fit')
    p.add_argument('--floating-transfer',action='store_true',help='Private hover layout transfer comparison')
    a=p.parse_args()
    train(a.folder,a.source,a.out,a.epochs,a.batch,a.policy,a.seed,a.strict,a.checkpoint,a.floating_transfer)
