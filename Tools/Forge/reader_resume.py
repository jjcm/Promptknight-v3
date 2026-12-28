"""Automatic reader retry receipts and an optional private epoch journal.

Only validated improvements are saved. Resume restores the selected epoch,
its optimizer and its random streams. Nothing here is a publishable reader.
"""
from pathlib import Path
import hashlib
import json
import math
import shutil

import production_checkpoint as commit


def identity(folder,source,files,plan,seed,strict,dependencies,device):
    """Tie a fit to the actual paired pictures, labels, schedule, model and code."""
    home=Path(__file__).resolve().parent
    inputs=[source,folder/'labels.json',Path(__file__),home/'adapt.py',home/'reader_plan.py',
            home/'reader_views.py',*dependencies]
    for optional in ('binding.json','request.json'):
        path=Path(optional)
        if path.is_file():inputs.append(path)
    for meta in files:
        inputs.extend([meta,meta.with_name(meta.name.replace('_meta.json','_front.png')),
                       meta.with_name(meta.name.replace('_meta.json','_side.png'))])
    options=dict(schema=1,device=device,plan=vars(plan),seed=seed,strict=strict)
    stamp=hashlib.sha256(json.dumps(options,sort_keys=True,allow_nan=False).encode())
    for path in inputs:
        stamp.update(hashlib.sha256(path.name.encode()).digest())
        stamp.update(bytes.fromhex(commit.digest(path)))
    return stamp.hexdigest()


class ShortMiss:
    """Only remember a fully measured automatic miss, never a usable model.

    A matching receipt sends the caller through the normal reference fit.
    Check it before opening the optional epoch journal since that journal
    may already belong to the full schedule.
    """
    def __init__(self,out,stamp,family,plan,seed,count):
        self.report=out.with_suffix('.short.json')
        self.receipt=out.with_suffix('.handoff.json')
        self.stamp=stamp
        self.family=family
        self.plan=plan
        self.seed=seed
        self.count=count

    @staticmethod
    def eligible(source,out,files,policy,plan,strict,floating,creature):
        import reader_plan
        count={'people':1728,'coils':2016}.get(source.stem)
        return (count is not None and policy=='auto' and not strict and not floating and
                out.name==source.stem+'.training' and plan==reader_plan.choose(source.stem,'auto')
                and len(files)==count and all(p.name==f'{i:05d}_meta.json' for i,p in enumerate(files))
                and creature is not None and creature.is_file() and Path('binding.json').is_file()
                and Path('request.json').is_file())

    def measured(self,report):
        import reader_plan
        def natural(x):
            return type(x) in (int,float) and math.isfinite(x) and x>=0
        def scores(means,p95):
            return (isinstance(means,dict) and means.keys()=={'front','side'} and
                    all(natural(v) for v in (*means.values(),p95)))
        rows=report['after']
        if (not isinstance(rows,list) or not 2<=len(rows)<=self.plan.main+self.plan.extra
                or not scores(report['baseline'],report['initial_p95'])):return False
        elapsed=0
        ranks=[]
        retry=False
        for i,row in enumerate(rows):
            if (retry or type(row['epoch'])!=int or row['epoch']!=i or not natural(row['elapsed'])
                    or row['elapsed']<=elapsed or not scores(row['means'],row['p95'])):return False
            elapsed=row['elapsed']
            rank=self.plan.selection(i,row['means'],row['p95'])
            if not rank[0]:return False
            ranks.append(rank)
            retry=reader_plan.persistent_biped_error(self.family,'auto',self.plan,rows[:i+1])
        resumed=report['resumed_after']
        if (type(resumed)!=int or not 0<=resumed<len(rows) or min(ranks)[1]>16 or
                not retry and len(rows)!=self.plan.main+self.plan.extra):return False
        expected=dict(count=self.count,validation=(self.count+14)//15,family=self.family,
                      schedule=vars(self.plan),selected=ranks.index(min(ranks)),seed=self.seed,
                      passes=len(rows),strict=False,floating_pivot=False,goal_met=False)
        def canonical(v):return json.dumps(v,sort_keys=True,allow_nan=False)
        return canonical({k:report[k] for k in expected})==canonical(expected)

    def route_to_full(self):
        for path in (self.receipt,self.report):
            if path.is_symlink():raise ValueError('Use ordinary local tracking reports')
        try:
            if (not self.receipt.is_file() or self.receipt.stat().st_size>1024 or
                    not self.report.is_file() or self.report.stat().st_size>65536):return False
            proof=json.loads(self.receipt.read_bytes())
            raw=self.report.read_bytes()
            return (proof==dict(version='short-miss-v1',identity=self.stamp,
                                report=hashlib.sha256(raw).hexdigest()) and
                    self.measured(json.loads(raw)))
        except (ValueError,KeyError,TypeError,OverflowError,RecursionError,FileNotFoundError):
            return False

    def save(self,report):
        if not self.measured(report):raise ValueError('Incomplete tracking retry')
        commit.write(self.report,report)
        commit.write(self.receipt,dict(version='short-miss-v1',identity=self.stamp,
                                       report=commit.digest(self.report)))


class Journal:
    """Keep the previous slot valid until its replacement receipt is durable."""

    def __init__(self,out,stamp,plan):
        self.stamp=stamp
        self.plan=plan
        self.ledger=out.with_suffix('.resume.json')
        self.files=[out.with_suffix('.resume'+i) for i in ('A','B')]
        self.slot=None
        for path in [self.ledger,*self.files]:
            if path.is_symlink():raise ValueError('Use ordinary local reader outputs')
            # A hard stop can strand the temporary file of a pending write.
            # The training directory has one exclusive owner.
            for tmp in path.parent.glob('.'+path.name+'.*.part'):
                if tmp.is_file() and not tmp.is_symlink():tmp.unlink()

    def drop(self):
        self.ledger.unlink(missing_ok=True)
        for path in self.files:path.unlink(missing_ok=True)
        self.slot=None

    def read(self):
        if not self.ledger.is_file():return
        try:
            meta=json.loads(self.ledger.read_bytes())
            if type(meta.get('slot')) is not int or meta['slot'] not in (0,1):return
            src=self.files[meta['slot']]
            if (meta.get('identity')!=self.stamp or not src.is_file() or
                    not 0<src.stat().st_size<2<<30 or meta.get('digest')!=commit.digest(src)):
                return
            import torch
            state=torch.load(src,map_location='cpu',weights_only=True)
            history=state['history']
            if (state['identity']!=self.stamp or len(history)!=meta['epochs'] or
                    not 0<len(history)<self.plan.main+self.plan.extra):return
            best=(True,math.inf)
            for i,row in enumerate(history):
                if row['epoch']!=i or not math.isfinite(row['elapsed']) or row['elapsed']<0:return
                rank=self.plan.selection(i,row['means'],row['p95'])
                if not rank[0] or not math.isfinite(rank[1]):return
                if rank<best:best=rank
                elif i+1==len(history):return
            self.slot=meta['slot']
            return state
        except (ValueError,KeyError,TypeError,AttributeError,FileNotFoundError):
            return

    def save(self,model,optimizer,history):
        import torch
        # A checkpoint must never crowd out active work. Free space is
        # measured on the filesystem that actually holds the private fit.
        if shutil.disk_usage(self.ledger.parent).free<28<<30:return
        slot=int(self.slot==0)
        target=self.files[slot]
        state=dict(identity=self.stamp,history=history,model=model.state_dict(),
                   optimizer=optimizer.state_dict(),cpu=torch.get_rng_state(),
                   gpu=torch.cuda.get_rng_state() if next(model.parameters()).is_cuda else None)
        with commit.pending(target) as stream:torch.save(state,stream)
        commit.write(self.ledger,dict(identity=self.stamp,epochs=len(history),slot=slot,
                                      digest=commit.digest(target)))
        self.slot=slot
        self.files[1-slot].unlink(missing_ok=True)


def restore(state,model,optimizer,loader):
    import torch
    model.load_state_dict(state['model'],strict=True)
    optimizer.load_state_dict(state['optimizer'])
    # The first iterator creation consumes a worker seed. An uninterrupted
    # persistent loader paid for it on epoch one. Isolate that extra draw
    # while keeping samples on the restored default RandomSampler stream.
    if loader.sampler.generator is not None or not loader.persistent_workers:
        raise ValueError('Expected the standard paired training loader')
    loader.generator=torch.Generator()
    torch.set_rng_state(state['cpu'])
    if state['gpu'] is not None:torch.cuda.set_rng_state(state['gpu'])
