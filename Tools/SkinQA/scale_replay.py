"""Measure reader warmup resolution on one synthetic actor. No new films.

Each schedule sees exactly the same paired samples and learns the original
448px heatmaps. A separate CPU replay checks 192 new poses without taking
the GPU away from players. The generated models stay in the private study.
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
import fcntl
import os
from pathlib import Path
import re
import shutil
import sys
import time

SCRIPT=Path(__file__).resolve()
FORGE=SCRIPT.parents[2]
sys.path[:0]=[str(SCRIPT.parent),str(FORGE/'Tools/Forge')]
import study
import priority
import replay

LAYOUTS=('channels_last','late_six','late_two','head')
FULL_FIRST=4


def trial(data,base,early,resolution,passes):
    import adapt,torch
    from mocap.model import SIZE,MEAN,STD
    from torch.nn.functional import interpolate
    class Reader(adapt.JointReader):
        def __init__(self,n):
            super().__init__(n)
            self.epoch=-1
        def train(self,mode=True):
            if mode and not self.training:
                self.epoch+=1
                print('Epoch',self.epoch,'edge',resolution if self.epoch<early else SIZE,flush=True)
            return super().train(mode)
        def forward(self,x):
            if not self.training or self.epoch>=early:return super().forward(x)
            x=interpolate(x,size=(resolution,resolution),mode='bilinear',align_corners=False)
            tokens=self.backbone(pixel_values=(x-MEAN.to(x))/STD.to(x)).last_hidden_state
            g=resolution//14
            f=tokens[:,1+self.n_reg:].transpose(1,2).reshape(len(x),-1,g,g)
            f=self.neck(f)
            f=self.up1(interpolate(f,size=(64,64),mode='bilinear',align_corners=False))
            f=self.up2(interpolate(f,size=(128,128),mode='bilinear',align_corners=False))
            return self.out(f)
    if resolution%14 or SIZE!=448 or not 224<=resolution<=448 or not 1<=early<passes<=9:
        raise ValueError('Bad calibration')
    adapt.JointReader=Reader
    adapt.train(data,base,Path('candidate.pt'),epochs=passes,policy='reference')


def layout_trial(data,base,mode):
    """Full resolution throughout, with optional late freezing of the backbone."""
    import adapt,reader_profile,torch
    if mode not in LAYOUTS:raise ValueError('Invalid reader experiment')
    channels,last=reader_profile.MODES[mode]
    if not channels:raise ValueError('Expected channels-last test')
    class Reader(adapt.JointReader):
        def __init__(self,n):
            super().__init__(n)
            self.epoch=-1
        def cuda(self,device=None):
            if device is not None:raise ValueError('Expected the default GPU')
            return self.to(device='cuda',memory_format=torch.channels_last)
        def train(self,mode=True):
            if mode and not self.training:
                self.epoch+=1
                if self.epoch==FULL_FIRST:reader_profile.restrict(self,last)
            return super().train(mode)
    adapt.JointReader=Reader
    adapt.train(data,base,Path('candidate.pt'),epochs=9,policy='reference')


def qualifies(reference,candidate):
    """Demand a useful speedup and no substantial error increase on fresh poses."""
    if reference['validation_goal'] and not candidate['validation_goal']:return False
    if (not 0<candidate['fit_seconds']<.92*reference['fit_seconds'] or
            not 0<=candidate['validation_p95']<=reference['validation_p95']+.1):return False
    before=reference['probes']
    actual=candidate['probes']
    limits=dict(front=.10,side=.10,p95=.15,feet_p95=.15,face_p95=.15,worst_joint_mean=.20)
    return set(before)==set(actual)==set(limits) and all(
        0<=actual[k]<=before[k]+t for k,t in limits.items())


def fit(folder,samples,seed,passes,env,layout=None):
    import produce,courier,process
    command=[produce.AM,'-u','-B',SCRIPT,'layout' if layout else 'train',samples,seed,layout or passes]
    while True:
        with replay.reserve_gpu(courier.WORK,process,41400):
            if priority.attempt(command,lambda:study.reserve(courier.WORK),env=env,cwd=folder):return


def render(bind):
    import camera
    dest=Path('holdout')
    dest.mkdir(mode=0o700,exist_ok=True)
    batches=[range(i,i+16) for i in range(2016,2208,16)]
    with ProcessPoolExecutor(3,initializer=camera.worker_init,initargs=([bind],dest)) as pool:
        if sum(pool.map(camera.render_batch,batches))!=192:raise ValueError('Missing holdout views')


def score(layout=None):
    import process
    sys.path.insert(0,str(process.CAP))
    import courier,production_checkpoint as cp
    import numpy as np
    import torch
    from torch.utils.data import DataLoader
    from mocap.model import JointReader,decode,SIZE,HM
    from mocap.train import Views
    torch.set_num_threads(4)
    labels=[k['name'] for k in courier.read(Path('labels.json'))['keypoints']]
    if len(labels)!=27:raise ValueError('Expected four-foot companion')
    feet=[labels.index(k+s) for k in ('front','back') for s in 'RL']
    face=[labels.index(k) for k in ('head','earR','earL','nose')]
    paths=sorted(Path('holdout').glob('*_meta.json'))
    if [int(p.name[:5]) for p in paths]!=list(range(2016,2208)):raise ValueError('Invalid holdout')
    samples=list(DataLoader(Views(paths,False),batch_size=12,num_workers=2))
    results={}
    def rounded(x):return round(float(x),4)
    def p95(x):return rounded(np.quantile(x,.95))
    if layout is not None and layout not in LAYOUTS:raise ValueError('Unexpected layout')
    for name in (('reference',layout) if layout else ('reference','reduced','progressive')):
        report=courier.read(Path(name+'.json'))
        selected=report['after'][report['selected']]
        state=torch.load(name+'.pt',map_location='cpu',weights_only=True)
        if state['names']!=labels or state['epoch']!=selected['epoch'] or state['val']!=selected['means']:
            raise ValueError('Reader selection does not match the training receipt')
        model=JointReader(len(labels))
        model.load_state_dict(state['state_dict'],strict=True)
        model.eval()
        errors=[]
        with torch.inference_mode():
            for image,target,transform in samples:
                centers,_=decode(model(image).float())
                diff=(centers*(SIZE/HM)-target).norm(dim=-1)
                errors.append((diff*transform[:,None,2]/(SIZE*transform[:,None,3])).numpy())
        e=np.concatenate(errors)
        if e.shape!=(384,27) or not np.isfinite(e).all():raise ValueError('Invalid probe measurements')
        results[name]=dict(early_edge=448 if layout or name=='reference' else 336,full_edge=448,
            passes=report['passes'],selected_pass=int(state['epoch'])+1,
            fit_seconds=report['after'][-1]['elapsed'],validation_p95=rounded(selected['p95']),
            validation_goal=bool(report['goal_met']),
            probes=dict(front=rounded(e[::2].mean()),side=rounded(e[1::2].mean()),
                p95=p95(e),feet_p95=p95(e[:,feet]),face_p95=p95(e[:,face]),
                worst_joint_mean=rounded(e.mean(0).max())))
        print(name,results[name],flush=True)
    extra={}
    if layout:
        extra=dict(full_backbone_passes=9 if layout=='channels_last' else FULL_FIRST,
                   eligible_for_replay=qualifies(results['reference'],results[layout]))
        print('Eligible for motion replay',extra['eligible_for_replay'],flush=True)
    cp.write(Path('comparison.json'),dict(case='bulldog',training_set_pairs=2016,validation_pairs=135,
        test_pairs=192,joints=27,measurements_per_model=384*27,early_passes=0 if layout else 4,**extra,
        units='camera layout pixels',test='disjoint weighted poses, full precision CPU',new_films=0,
        schedules=results))
    if layout:
        # Never put these private artifact hashes into a comparison report.
        cp.write(Path('models.json'),dict(layout=layout,comparison=cp.digest(Path('comparison.json')),
            weights={k:cp.digest(Path(k+'.pt')) for k in results}))


def run(root,previous,original,layout=None):
    if layout and (previous or layout not in LAYOUTS):raise ValueError('Invalid comparison')
    study.offline()
    import courier,produce,production_checkpoint as cp
    root=study.private(root.resolve(strict=True))
    if (courier.ROOT!=FORGE or not courier.WORK.is_dir() or
            any(root==p or p in root.parents or root in p.parents for p in (FORGE,courier.WORK))):
        raise ValueError('Expected private study and pinned forge')
    if shutil.disk_usage(root).free < 30<<30 or shutil.disk_usage(FORGE).free<25<<30:
        raise OSError('Reserve studio space')
    key=study.request(study.cases()['bulldog'])['id']
    source=study.private((original or root/'cases/bulldog').resolve(strict=True))
    if source.name!='bulldog':raise ValueError('Expected the private bulldog fixture')
    store=study.private(root/'train-bench')
    job=study.private(store/('scale-'+str(time.time_ns())))
    print('Reader comparison',job.name,flush=True)
    with (source/'study.lock').open('rb') as lock:
        fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
        item=study.request(study.cases()['bulldog'])
        seed=produce.pretrained('paws2')
        track=courier.read(source/'tracking.json')
        state=courier.read(source/'state.json')
        samples=source/'Samples/paws2'
        reference=source/'Readers/paws2.pt'
        if ((source/'reference.jpg').exists() or courier.read(source/'request.json')!=courier.spec(item)
                or track['actor']!=key or track['family']!='paws2' or track['model']!=cp.digest(reference)
                or not seed or track['initial']!=cp.digest(seed) or state['stage']!='ready'
                or state['result']!=cp.digest(source/'Export'/(key+'.pns'))
                or [int(p.name[:5]) for p in sorted(samples.glob('*_meta.json'))]!=list(range(2016))):
            raise ValueError('Use the original completed synthetic bulldog')
        base=courier.read(reference.with_suffix('.json'))
        if (base['count'],base['validation'],base['passes'])!=(2016,135,9):
            raise ValueError('Different calibration set')
        (job/'assets').symlink_to(source/'assets')
        shutil.copy2(samples/'labels.json',job/'labels.json')
        for ext in ('.pt','.json'):shutil.copy2(reference.with_suffix(ext),job/('reference'+ext))
        env=dict(produce.ENV,**produce.TRAINENV,MOCAP_CREATURE='assets/'+key)
        while study.reserve(courier.WORK):time.sleep(5)
        modes=((layout,9),) if layout else (('reduced',7),('progressive',9))
        for i,(name,epochs) in enumerate(modes):
            if previous:
                if not re.fullmatch('[0-9]{19}',previous[i]):raise ValueError('Unexpected study slot')
                folder=study.private((store/previous[i]).resolve(strict=True))
                info=courier.read(folder/'run.json')
                if (folder.parent!=store or (info['early'],info['resolution'],info['passes'])!=(4,336,epochs)
                        or (folder/'assets').resolve(strict=True)!=(source/'assets').resolve(strict=True)):
                    raise ValueError('Unexpected warmup receipt or asset source')
            else:
                folder=study.private(job/name)
                (folder/'assets').symlink_to(source/'assets')
                fit(folder,samples,seed,epochs,env,layout)
            candidate=courier.read(folder/'candidate.json')
            if (any(candidate[k]!=base[k] for k in ('family','count','validation','seed'))
                    or candidate['schedule']!={**base['schedule'],'main':epochs}
                    or (candidate['passes']!=epochs and not (layout and candidate['goal_met'] and
                                                             5<=candidate['passes']<epochs))):
                raise ValueError('Different training inputs')
            for ext in ('.pt','.json'):shutil.copy2(folder/('candidate'+ext),job/(name+ext))
        for cmd in ([sys.executable,'-I','-B',SCRIPT,'render',source/'Binds/Local'/key],
                    [produce.AM,'-I','-B',SCRIPT,'score']+([layout] if layout else [])):
            while True:
                while study.reserve(courier.WORK):time.sleep(5)
                if priority.attempt(cmd,lambda:study.reserve(courier.WORK),
                                    env=dict(env,CUDA_VISIBLE_DEVICES='-1'),cwd=job):break


if __name__=='__main__':
    os.umask(0o077)
    if len(sys.argv)==5 and sys.argv[1]=='train':
        trial(Path(sys.argv[2]),Path(sys.argv[3]),4,336,int(sys.argv[4]))
    elif len(sys.argv)==5 and sys.argv[1]=='layout':
        layout_trial(Path(sys.argv[2]),Path(sys.argv[3]),sys.argv[4])
    elif len(sys.argv)==3 and sys.argv[1]=='render':
        study.offline()
        render(Path(sys.argv[2]))
    elif len(sys.argv) in (2,3) and sys.argv[1]=='score':
        study.offline()
        score(sys.argv[2] if len(sys.argv)==3 else None)
    else:
        ap=argparse.ArgumentParser(description=__doc__)
        ap.add_argument('--root',required=True,type=Path)
        mode=ap.add_mutually_exclusive_group()
        mode.add_argument('--trained',nargs=2,metavar=('SEVEN','NINE'))
        mode.add_argument('--layout',choices=LAYOUTS)
        ap.add_argument('--source',type=Path)
        args=ap.parse_args()
        run(args.root,args.trained,args.source,args.layout)
