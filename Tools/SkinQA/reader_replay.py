"""Interrupt a real offline paired-view fit. Compare every parameter and score.

The sample subset tests restart equivalence, not motion accuracy. Use only
on a private worker with the synthetic mantis and its verified reader.
"""
import argparse
import fcntl
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time

FORGE=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(FORGE/'Tools/SkinQA'),str(FORGE/'Tools/Forge')]
import priority
import study
import replay
import production_checkpoint as checkpoint


def check():
    import json
    import torch
    def load(label):
        data=json.loads(Path(label+'.json').read_bytes())
        if not (data['count']==300 and data['validation']==20 and data['passes']==3 and data['strict']):
            raise ValueError('Expected three deterministic passes on the same subset')
        model=torch.load(label+'.pt',map_location='cpu',weights_only=True)
        return data,model
    base,first=load('complete')
    other,last=load('resumed')
    if base['resumed_after']!=0 or not 0<other['resumed_after']<3:
        raise ValueError('Missing interruption')
    for x,y in zip(base['after'],other['after'],strict=True):
        if any(x[k]!=y[k] for k in ('means','epoch','p95')):raise ValueError('Validation drift')
    if (any(first[k]!=last[k] for k in ('epoch','names','val')) or
            first['state_dict'].keys()!=last['state_dict'].keys()):raise ValueError('Different reader')
    for key,value in first['state_dict'].items():
        other_value=last['state_dict'][key]
        if not torch.equal(value,other_value):raise ValueError('Parameter drift '+key)
    fields=first['state_dict']
    result=dict(paired_views=300,held_out=20,epochs=3,restored=other['resumed_after'],
                selected_epoch=int(first['epoch'])+1,identical_tensors=len(fields),
                identical_values=sum(t.numel() for t in fields.values()),
                identical_validation_scores=len(base['after'])*3,
                complete_s=base['after'][-1]['elapsed'],resumed_s=other['after'][-1]['elapsed'])
    checkpoint.write(Path('proof.json'),result)


def run(root,source):
    study.offline()
    import courier,process,produce
    item=study.cases()['mantis']
    key=study.request(item)['id']
    root=study.private(root.resolve(strict=True))
    source=study.private(source.resolve(strict=True))
    if courier.ROOT!=FORGE or not courier.WORK.is_dir():raise ValueError('Expected a pinned Forge')
    for path in (root,source):
        if any(path==p or path in p.parents or p in path.parents for p in (FORGE,courier.WORK)):
            raise ValueError('Only private studies are accepted')
    if shutil.disk_usage(root).free<32<<30 or shutil.disk_usage(FORGE).free<25<<30:
        raise OSError('Keep headroom for players')
    place=study.private(root/'replays')
    with tempfile.TemporaryDirectory(dir=place) as scratch:
        tmp=Path(scratch)
        reader=source/'Readers/legs6.pt'
        with (source/'study.lock').open('rb') as owner:
            fcntl.flock(owner,fcntl.LOCK_SH|fcntl.LOCK_NB)
            stamp=courier.read(source/'tracking.json')
            if (courier.read(source/'request.json')!=courier.spec(study.request(item)) or
                    (source/'reference.jpg').exists() or stamp['family']!='legs6' or stamp['actor']!=key
                    or stamp['model']!=checkpoint.digest(reader) or
                    stamp['binding']!=checkpoint.digest(source/'binding.json') or
                    courier.read(source/'state.json')['stage']!='ready'):
                raise ValueError('Use only a verified synthetic mantis')
            for name in ('request.json','binding.json'):shutil.copyfile(source/name,tmp/name)
            shutil.copyfile(reader,tmp/'legs6.pt')
            shutil.copytree(source/'assets',tmp/'assets')
            data=study.private(tmp/'samples')
            original=source/'Samples/legs6'
            shutil.copyfile(original/'labels.json',data/'labels.json')
            for i in range(300):
                for suffix in ('_meta.json','_front.png','_side.png'):
                    name=f'{i:05}'+suffix
                    shutil.copyfile(original/name,data/name)
        env=dict(produce.ENV,**produce.TRAINENV,MOCAP_CREATURE='assets/'+key,
                 CUBLAS_WORKSPACE_CONFIG=':4096:8')
        def fit(label,pause=False):
            args=[produce.AM,'-B','-u',FORGE/'Tools/Forge/adapt.py','samples','legs6.pt',
                  label+'.pt','--strict','--epochs','3']
            if label=='resumed':args.append('--checkpoint')
            stop=tmp/'resumed.resume.json'
            while True:
                with replay.reserve_gpu(courier.WORK,process,41400):
                    if priority.attempt(args,lambda:study.reserve(courier.WORK) or (pause and stop.is_file()),
                                        env=env,cwd=tmp,interval=.2):
                        if pause:raise ValueError('Checkpoint not observed during fit')
                        break
                if pause and stop.is_file():break
        fit('complete')
        fit('resumed',True)
        fit('resumed')
        if list(tmp.glob('*.resume*')):raise ValueError('Left an incomplete journal')
        import subprocess
        env['CUDA_VISIBLE_DEVICES']='-1'
        subprocess.run([produce.AM,'-I','-B',__file__,'--check'],env=env,cwd=tmp,check=True)
        row=courier.read(tmp/'proof.json')
        checkpoint.write(place/f'reader-restart-{time.time_ns()}.json',row)
        print('Reader preemption verified',row,flush=True)


if __name__=='__main__':
    os.umask(0o077)
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root',type=Path)
    p.add_argument('--source',type=Path)
    p.add_argument('--check',action='store_true')
    a=p.parse_args()
    if a.check:check()
    elif a.root and a.source:run(a.root,a.source)
    else:p.error('Expected a private study root and synthetic source')
