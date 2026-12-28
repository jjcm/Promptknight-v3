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
import reader_plan,reader_views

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

def train(folder,source,out,epochs=None,batch=None,policy='reference',seed_value=1793,strict=False):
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
    fields=json.loads((folder/"labels.json").read_text())["keypoints"]
    joints=[k["name"] for k in fields]
    model=JointReader(len(joints))
    seed=torch.load(source,map_location="cpu",weights_only=False)
    if list(seed["names"])!=joints:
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
    files=sorted(folder.glob("*_meta.json"))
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
    for epoch in range(plan.main+plan.extra):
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
        if rank<best:
            best=rank
            chosen=epoch
            torch.save(dict(state_dict=model.state_dict(),names=joints,epoch=epoch,val=scores),out.with_suffix(".partial"))
        if plan.enough(epoch,scores,p95):break
    # DataLoader workers are persistent. Drop the last references before a
    # failed short fit raises and the traceback holds this frame alive.
    del study,validation
    if best[1]>16:raise ValueError('Reader fit outside acceptable error for this body')
    out.with_suffix(".json").write_text(json.dumps(dict(baseline=evaluation,initial_p95=old95,after=history,
                count=len(files),validation=len(val_paths),family=source.stem,
                schedule=vars(plan),selected=chosen,seed=seed_value,passes=len(history),
                strict=strict,goal_met=plan.enough(chosen,history[chosen]['means'],history[chosen]['p95'])),indent=2))
    if plan.name=='short' and not plan.enough(chosen,history[chosen]['means'],history[chosen]['p95']):
        out.with_suffix(".json").replace(out.with_suffix(".short.json"))
        out.with_suffix(".partial").unlink()
        raise ValueError('Use the full tracking schedule for this actor')
    out.with_suffix(".partial").replace(out)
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
    a=p.parse_args()
    train(a.folder,a.source,a.out,a.epochs,a.batch,a.policy,a.seed,a.strict)
