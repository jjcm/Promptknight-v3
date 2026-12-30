"""Public, synthetic sizing probe for a single short GPU job.

No prompts, game assets, training weights, network access or credentials.
This measures a shape-matched transformer and heatmap head on random input.
Throughput is an optimistic bound, never a test of tracking accuracy.
"""
import json
import os
import statistics
import time

def emit(**values):
    print("PK_PROBE "+json.dumps(values,sort_keys=True),flush=True)

def run():
    import torch
    import torch.nn as nn
    import torch.nn.functional as F
    if torch.cuda.device_count()!=1:
        raise RuntimeError("expected one GPU")
    torch.manual_seed(405)
    gpu=torch.cuda.get_device_properties(0)
    bf16=gpu.major>=8
    dtype=torch.bfloat16 if bf16 else torch.float16
    emit(model=gpu.name,capability=[gpu.major,gpu.minor],vram_mib=gpu.total_memory//1048576,
         precision=str(dtype),torch=torch.__version__,cuda=torch.version.cuda,
         native_bf16=bf16,cores=len(os.sched_getaffinity(0)))

    class Block(nn.Module):
        def __init__(self):
            super().__init__()
            self.norm=nn.LayerNorm(768)
            self.qkv=nn.Linear(768,2304)
            self.proj=nn.Linear(768,768)
            self.mlp=nn.Sequential(nn.LayerNorm(768),nn.Linear(768,3072),nn.GELU(),nn.Linear(3072,768))

        def forward(self,x):
            n,s,d=x.shape
            q,k,v=self.qkv(self.norm(x)).reshape(n,s,3,12,64).permute(2,0,3,1,4).unbind(0)
            z=F.scaled_dot_product_attention(q,k,v)
            x=x+self.proj(z.transpose(1,2).reshape(n,s,d))
            return x+self.mlp(x)

    class Probe(nn.Module):
        def __init__(self):
            super().__init__()
            self.tokens=nn.Conv2d(3,768,kernel_size=14,stride=14)
            self.blocks=nn.Sequential(*(Block() for _ in range(12)),nn.LayerNorm(768))
            def up(a,b):
                return nn.Sequential(nn.Conv2d(a,b,3,padding=1),nn.GroupNorm(16,b),nn.GELU())
            self.head=nn.Sequential(up(768,256),nn.Upsample(scale_factor=2,mode="bilinear",align_corners=False),
                up(256,128),nn.Upsample(scale_factor=2,mode="bilinear",align_corners=False),up(128,128),
                nn.Conv2d(128,36,1))

        def forward(self,x):
            grid=self.tokens(x).flatten(2).transpose(1,2)
            encoded=self.blocks(F.pad(grid,(0,0,5,0)))[:,5:]
            return self.head(encoded.transpose(1,2).reshape(x.shape[0],768,32,32))

    model=Probe().to(device="cuda",memory_format=torch.channels_last)
    optimizer=torch.optim.AdamW(model.parameters(),lr=1.e-5)
    scaler=torch.amp.GradScaler("cuda",enabled=not bf16,init_scale=256)
    start=time.monotonic()

    def measure(n,train):
        model.train(train)
        torch.cuda.reset_peak_memory_stats()
        x=torch.rand(n,3,448,448,device="cuda")
        y=torch.rand(n,36,128,128,device="cuda")
        durations=[]
        with torch.set_grad_enabled(train):
            for step in range(7):
                before=time.perf_counter()
                optimizer.zero_grad(set_to_none=True)
                with torch.autocast("cuda",dtype=dtype):
                    z=model(x)
                loss=(z.float()-y).square().mean()
                if train:
                    scaler.scale(loss).backward()
                    scaler.unscale_(optimizer)
                    torch.nn.utils.clip_grad_norm_(model.parameters(),1.1)
                    scaler.step(optimizer)
                    scaler.update()
                torch.cuda.synchronize()
                if not torch.isfinite(loss).item():raise RuntimeError("nonfinite")
                if step>=2:durations.append(time.perf_counter()-before)
        rate=n/statistics.median(durations)
        emit(batch=n,train=train,peak_mib=torch.cuda.max_memory_allocated()//1048576,
             images_s=round(rate,2),epoch_floor_s=round((1612 if train else 116)/rate,2))

    for train in (False,True):
        for n in ((8,16,32) if not train else (2,4,8,16,32)):
            if time.monotonic()-start>200:break
            try:
                measure(n,train)
            except torch.cuda.OutOfMemoryError:
                emit(batch=n,train=train,oom=True)
                break
        optimizer.zero_grad(set_to_none=True)
        torch.cuda.empty_cache()
    emit(done=True,elapsed_s=round(time.monotonic()-start,2))

if __name__=="__main__":
    try:
        run()
    except Exception as exc:
        emit(error=type(exc).__name__,detail=str(exc).splitlines()[0][:180])
        raise
    finally:
        # Azure's live log endpoint only exposes an active replica.
        time.sleep(min(90,max(0,int(os.getenv("PK_PROBE_LOG_SECONDS","0")))))
