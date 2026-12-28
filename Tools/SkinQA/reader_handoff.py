"""Rehearse a missed automatic schedule on a copy of a synthetic training run.

No training or inference. The trainer is stopped at its constructor. Times
exclude import, GPU startup and any work after routing to full training.
"""
import argparse
import fcntl
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time
from unittest.mock import patch

SCRIPT=Path(__file__).resolve()
FORGE=SCRIPT.parents[2]
sys.path[:0]=[str(SCRIPT.parent),str(FORGE/'Tools/Forge')]
import priority
import study
from reader_startup import stamp


def rehearse():
    if os.environ.get('CUDA_VISIBLE_DEVICES')!='-1':raise ValueError('CPU only')
    import process
    sys.path.insert(0,str(process.CAP))
    import adapt
    import torch
    import reader_resume
    from mocap import model,train,layout
    from reader_retry import decision,read
    if torch.cuda.is_initialized():raise RuntimeError('Unexpected GPU context')
    job=read('short.json')
    original=decision(job)
    if original['goal_met'] or not original['reroute'] or original['passes']!=2:
        raise ValueError('Use the two-pass biped miss')
    source=FORGE/'Readers/people.pt'
    out=Path('people.training')
    samples=Path('samples')
    plan=adapt.reader_plan.choose('people','auto')
    files=sorted(samples.glob('*_meta.json'))
    asset=Path('assets/creature.json')
    dependencies=[Path(v.__file__) for v in (model,train,layout)]+[asset]
    mock_device='CPU routing rehearsal'
    device=(str(torch.__version__),torch.version.cuda,mock_device,
            adapt.np.__version__,adapt.reader_views.cv2.__version__)
    if not reader_resume.ShortMiss.eligible(source,out,files,'auto',plan,False,False,asset):
        raise ValueError('Incomplete automatic inputs')
    key=reader_resume.identity(samples,source,files,plan,1793,False,dependencies,device)
    route=reader_resume.ShortMiss(out,key,'people',plan,1793,len(files))
    protected=[out.with_suffix(x) for x in ('.resume.json','.resumeB','.partial')]
    for p in protected:p.write_bytes(b'full fit placeholder')
    class ConstructorReached(Exception):pass
    def test(policy,checkpoint):
        with patch.object(torch.cuda,'get_device_name',return_value=mock_device), \
             patch.object(adapt,'JointReader',side_effect=ConstructorReached):
            started=time.perf_counter()
            try:adapt.train(samples,source,out,policy=policy,checkpoint=checkpoint)
            except ValueError as ex:
                if str(ex)!='Verified previous short miss, use the full tracking schedule':raise
                return round(time.perf_counter()-started,5)
            except ConstructorReached:return
            raise RuntimeError('Unexpected training')
    if test('auto',True) is not None:raise ValueError('Missing report was trusted')
    route.save(job)
    direct=test('auto',False)
    journal=test('auto',True)
    if direct is None or journal is None:raise ValueError('Repeated full source checks failed')
    if test('reference',True) is not None:raise ValueError('Full schedule skipped')
    picture=samples/'00171_side.png'
    if samples.is_symlink() or picture.is_symlink() or picture.stat().st_nlink!=1:
        raise ValueError('Expected a private copy of the sample set')
    data=picture.read_bytes()
    picture.write_bytes(data+b'altered')
    if test('auto',True) is not None:raise ValueError('Altered view was accepted')
    picture.write_bytes(data)
    if test('auto',True) is None:raise ValueError('Restored view was skipped')
    route.receipt.write_text('{')
    if test('auto',True) is not None:raise ValueError('Interrupted receipt was accepted')
    if (torch.cuda.is_initialized() or out.exists() or out.with_suffix('.pt').exists()
            or not all(p.read_bytes()==b'full fit placeholder' for p in protected)):
        raise ValueError('Rehearsal affected training state')
    stats=dict(family='people',original_short_fit_s=original['seconds'],rehearsal_cpu_only=True,
               pairs=len(files),views=len(files)*2,verified_route_s=direct,
               verified_private_route_s=journal,full_fit_reached_constructor=True,
               missing_or_partial_retry=True,changed_view_retry=True,
               provisional_files_preserved=True,accepted_model=False,gpu_initialized=False,new_films=0)
    Path('result.json').write_text(json.dumps(stats,allow_nan=False))


def run(root):
    import process,produce,courier
    if courier.ROOT!=FORGE or not courier.WORK.is_dir():raise ValueError('Use a pinned Forge')
    root=study.private(root.resolve(strict=True))
    if any(root==p or root in p.parents or p in root.parents for p in (FORGE,courier.WORK)):
        raise ValueError('Use a private study root')
    waiting=lambda:study.reserve(courier.WORK)
    if waiting():raise InterruptedError('Player work takes priority')
    source=study.private(root/'recovered/chickenspur')
    with tempfile.TemporaryDirectory(dir=root) as trial:
        tmp=Path(trial)
        with (source/'study.lock').open('rb') as lock:
            fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
            req=courier.spec(study.request(study.cases()['chicken']))
            base=produce.pretrained('people')
            tracker=courier.read(source/'tracking.json')
            if (courier.read(source/'request.json')!=req or (source/'reference.jpg').exists()
                    or tracker['family']!='people' or tracker['actor']!=req['id']
                    or base is None or tracker['initial']!=stamp(base)
                    or tracker['binding']!=stamp(source/'binding.json')
                    or tracker['model']!=stamp(source/'Readers/people.pt')
                    or courier.read(source/'state.json')['stage']!='track'
                    or courier.read(source/'Readers/people.json')['schedule']['name']!='reference'):
                raise ValueError('Use the original synthetic fixture and reader family')
            for path in ('binding.json','request.json'):shutil.copyfile(source/path,tmp/path)
            shutil.copyfile(source/'Readers/people.short.json',tmp/'short.json')
            shutil.copytree(source/'Samples/people',tmp/'samples')
            shutil.copytree(source/'assets'/req['id'],tmp/'assets')
        env=dict(os.environ,CUDA_VISIBLE_DEVICES='-1',TMPDIR=trial,MOCAP_CREATURE='assets')
        if not priority.attempt([process.AM,'-B','-I',SCRIPT,'--cpu'],waiting,env=env,cwd=trial):
            raise InterruptedError('Player work takes priority')
        result=courier.read(tmp/'result.json')
    target=study.private(root/'replays')/('reader-handoff-'+str(time.time_ns())+'.json')
    with target.open('x') as f:json.dump(result,f,indent=2,allow_nan=False)
    print('Measured',target.name,result['verified_route_s'],flush=True)


if __name__=='__main__':
    os.umask(0o077)
    study.offline()
    os.environ['CUDA_VISIBLE_DEVICES']='-1'
    if sys.argv[1:]==['--cpu']:
        if {p.name for p in Path.cwd().iterdir()}!={'binding.json','request.json','samples','assets','short.json'}:
            raise ValueError('Use a clean scratch directory')
        rehearse()
    else:
        parser=argparse.ArgumentParser(description=__doc__)
        parser.add_argument('root',type=Path)
        run(parser.parse_args().root)
