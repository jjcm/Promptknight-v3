"""Qualification replay on two clean copies of one completed synthetic skin.

Only a named reader that already passed the fixed/probe error and timing
budgets can enter. Both arms must pass the current full solver, camera
review, quality gate and export. A request for *any* retake disqualifies
the candidate here. No camera, uploaded reference or publishing step.
"""
import argparse
from contextlib import chdir
import fcntl
from functools import partial
import json
import os
from pathlib import Path
import re
import shutil
import sys
import time

SCRIPT=Path(__file__).resolve()
FORGE=SCRIPT.parents[2]
sys.path[:0]=[str(SCRIPT.parent),str(FORGE/'Tools/Forge')]
import priority
import production_checkpoint as cp
import replay
import scale_replay
import study


def read(path):
    return json.loads(Path(path).read_bytes())


def verify(folder,original):
    receipt=read(folder/'models.json')
    mode=receipt['layout']
    if mode not in scale_replay.LAYOUTS:raise ValueError('Unrecognized reader layout')
    info=read(folder/'comparison.json')
    schedules=info['schedules']
    if (receipt['comparison']!=cp.digest(folder/'comparison.json')
            or set(schedules)!={'reference',mode} or info['case']!='bulldog'
            or info['measurements_per_model']!=10368 or info['test_pairs']!=192
            or info['validation_pairs']!=135 or info['new_films']!=0
            or info['training_set_pairs']!=2016 or info['joints']!=27
            or not info['eligible_for_replay']
            or not scale_replay.qualifies(schedules['reference'],schedules[mode])
            or receipt['weights']!={k:cp.digest(folder/(k+'.pt')) for k in schedules}
            or receipt['weights'][mode]==receipt['weights']['reference']
            or receipt['weights']['reference']!=cp.digest(original)):
        raise ValueError('Reader or scorecard changed, or too much held-out error')
    return mode


def offsets(first,other):
    """Measure actual spatial displacement and minimal joint angle change.

    Compare phases without assuming cuts have equal lengths. Keep the fact
    that lengths changed separate from the positional and angular metrics.
    """
    import numpy as np
    def sample(group):
        pos,rot=group['positions'],group['rotations']
        if (pos.ndim!=3 or pos.shape[1:]!=(26,3) or len(pos)<1
                or rot.shape!=(*pos.shape,3) or not np.isfinite(pos).all()
                or not np.isfinite(rot).all()):
            raise ValueError('Invalid motion geometry')
        return pos.astype(float),rot.astype(float)
    a,r=sample(first)
    b,s=sample(other)
    # Nearest frame keeps each rotation orthonormal. This deliberately
    # includes at most half a frame of phase mismatch if lengths differ.
    n=max(len(a),len(b))
    i=np.rint(np.linspace(0,len(a)-1,n)).astype(int)
    j=np.rint(np.linspace(0,len(b)-1,n)).astype(int)
    delta=np.linalg.norm(a[i]-b[j],axis=-1)
    rel_trace=(r[i]*s[j]).sum(axis=(-2,-1))
    degrees=np.rad2deg(np.arccos(np.clip((rel_trace-1)*.5,-1,1)))
    return delta,degrees,len(a)!=len(b)


def compare(left,right,key):
    import numpy as np
    from production_quality import TRACKS
    def cuts(base):
        directory=base/'runs'/key/'cut'
        table={f.stem:f for f in directory.glob('*.npz')}
        if set(table)!=TRACKS or len(table)!=51:raise ValueError('Incomplete action library')
        return table
    a,b=cuts(left),cuts(right)
    distances=[]
    angles=[]
    changes=[]
    groups={}
    def stats(values):
        return {k:round(float(np.quantile(values,q)),5) for k,q in (('p50',.5),('p95',.95),('max',1.))}
    for label in sorted(a):
        with np.load(a[label],allow_pickle=False) as x,np.load(b[label],allow_pickle=False) as y:
            dist,angle,different=offsets(x,y)
        distances.append(dist)
        angles.append(angle)
        if different:changes.append(label)
        groups[label]=dict(frames=len(dist),cm=stats(dist),degrees=stats(angle))
    return dict(tracks=len(groups),measurements=sum(d.size for d in distances),
                changed_lengths=changes,position_cm=stats(np.concatenate(distances)),
                degrees=stats(np.concatenate(angles)),by_track=groups)


def rig():
    import courier,produce
    class Recorded(produce.Production):
        def no_camera(self,*args,**kwargs):
            raise ValueError('Retake or new generation requested during reader trial')
        camera_ready=expose=sculpt=teach=corrections=no_camera
    if not Path('choices.json').is_file():raise ValueError('Use an existing drawing')
    req=courier.spec(study.request(study.cases()['bulldog']))
    if read('request.json')!=req or Path('reference.jpg').exists():
        raise ValueError('Expected the private bulldog')
    actor=Recorded(req)
    actor.design()
    if actor.family!='paws2':raise ValueError('Wrong reader family')
    actor.summary['films']=44
    return actor


def solve():
    import footage,produce
    actor=rig()
    if not cp.reader_ready(actor,Path('Readers/paws2.pt'),produce.GENERATOR):
        raise ValueError('Training receipt missing')
    eyes=[Path('runs')/('eyes_'+actor.key)/'cues'/(k+'.json') for k in ('blink','glance','breath','cheer')]
    slate=Path('session.list')
    body=[Path(p) for p in slate.read_text().splitlines() if p]
    if (len(set(body))!=40 or len(body)!=40 or
            {p for p in Path('runs').glob('*/cues/*.json')}!=set(body+eyes)
            or not all(footage.delivered(cue) for cue in body+eyes)):
        raise ValueError('Expected the original slate without retakes')
    run=partial(produce.run,produce.PY,'-u',produce.HERE/'stream_solve.py',slate,
                '--report','solve.json','--streams','3',log='solve.log')
    actor.portrait_motion(eyes,44,solve_body=run)
    summary=read('solve.json')
    if (summary['takes']!=40 or summary['streams']!=3 or summary['reused']
            or summary['reader']!=read('tracking.json')['model']):
        raise ValueError('Expected forty fresh solves with this reader')
    actor.review_paired()
    produce.run(produce.PY,produce.HERE/'stuntfit.py',actor.key)
    actor.align_face(eyes)
    cp.remember(actor)


def run(root,source,trial):
    import courier,process,produce
    root=study.private(root.resolve(strict=True))
    source=study.private(source.resolve(strict=True))
    if not re.fullmatch(r'scale-[0-9]{19}',trial):raise ValueError('Invalid comparison')
    base=study.private((root/'train-bench'/trial).resolve(strict=True))
    if (base.parent!=root/'train-bench' or source.name!='bulldog' or
            courier.ROOT!=FORGE or not courier.WORK.is_dir() or
            any(p==q or p in q.parents or q in p.parents for p in (root,source) for q in (FORGE,courier.WORK))):
        raise ValueError('Expected an isolated study and pinned Forge')
    if shutil.disk_usage(root).free<32<<30 or shutil.disk_usage(FORGE).free<25<<30:
        raise OSError('Insufficient studio reserve')
    with (source/'study.lock').open('rb') as lock:
        fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
        req=courier.spec(study.request(study.cases()['bulldog']))
        key=req['id']
        state=read(source/'state.json')
        track=read(source/'tracking.json')
        original=source/'Readers/paws2.pt'
        if (read(source/'request.json')!=req or (source/'reference.jpg').exists()
                or state['stage']!='ready' or state['films']!=44
                or state['result']!=cp.digest(source/'Export'/(key+'.pns'))
                or track['actor']!=key or track['model']!=cp.digest(original)
                or track['initial']!=cp.digest(produce.pretrained('paws2'))):
            raise ValueError('Unrecognized source skin')
        mode=verify(base,original)
        dest=study.private(base/('motion-'+str(time.time_ns())))
        print('Replay',trial,dest.name,flush=True)
        result=dict(case='bulldog',layout=mode,new_films=0,per_arm_films=44,stages={})
        def launch(stage,arm,**env):
            return priority.attempt([sys.executable,'-I','-B',SCRIPT,stage],
                lambda:study.reserve(courier.WORK),env=dict(os.environ,**env),cwd=arm,log=arm/(stage+'.log'))
        for label in ('reference',mode):
            arm=dest/label
            while True:
                replay.copy_source(source,arm,key)
                with chdir(arm):
                    actor=rig()
                    model=Path('Readers/paws2.pt')
                    staged=model.with_suffix('.training')
                    shutil.copyfile(base/(label+'.pt'),staged)
                    if cp.digest(staged)!=read(base/'models.json')['weights'][label]:
                        raise ValueError('Changed reader')
                    cp.publish_reader(actor,model,produce.GENERATOR,track['initial'])
                    shutil.copyfile(base/(label+'.json'),model.with_suffix('.json'))
                with replay.reserve_gpu(courier.WORK,process):
                    if launch('solve',arm):break
                arm.rename(dest/(label+'-yield-'+str(time.time_ns())))
            while True:
                while study.reserve(courier.WORK):time.sleep(5)
                if launch('finish',arm,CUDA_VISIBLE_DEVICES='-1'):break
            state=read(arm/'state.json')
            if (state['stage']!='ready' or state['films']!=44
                    or state['result']!=cp.digest(arm/'Export'/(key+'.pns'))):
                raise ValueError('Unverified movement export')
            result['stages'][label]=dict(
                tracks=len(read(arm/'Export'/(key+'.json'))['tracks']),
                warnings=len(read(arm/'Export'/(key+'.quality.json'))['warnings']),
                solves=read(arm/'solve.json')['takes'])
            print(label,result['stages'][label],flush=True)
        result['difference']=compare(dest/'reference',dest/mode,key)
        cp.write(dest/'movement.json',result)
        print('Displacement (cm)',result['difference']['position_cm'],flush=True)


if __name__=='__main__':
    os.umask(0o077)
    study.offline()
    if sys.argv[1:] in (['solve'],['finish']):
        if not re.fullmatch('motion-[0-9]{19}',Path.cwd().parent.name):
            raise ValueError('Use the private paired runner')
        if sys.argv[1]=='solve':solve()
        else:
            actor=rig()
            if os.environ.get('CUDA_VISIBLE_DEVICES')!='-1' or not cp.complete(actor):
                raise ValueError('Expected CPU finish on a verified solve')
            actor.resume_surface=True
            actor.finish()
    else:
        parser=argparse.ArgumentParser(description=__doc__)
        parser.add_argument('--root',required=True,type=Path)
        parser.add_argument('--source',required=True,type=Path)
        parser.add_argument('--trial',required=True)
        run(**vars(parser.parse_args()))
