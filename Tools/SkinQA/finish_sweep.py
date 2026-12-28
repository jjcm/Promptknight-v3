"""Replay the current CPU finishing path from already filmed synthetic studies."""
from argparse import ArgumentParser
from contextlib import ExitStack
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time
from unittest.mock import patch

HERE=Path(__file__).resolve().parent
FORGE=HERE.parents[1]
sys.path[:0]=[str(HERE),str(FORGE/'Tools/Forge')]
import study,priority
study.offline()
os.environ['CUDA_VISIBLE_DEVICES']='-1'
import courier,produce
import production_checkpoint as checkpoint
from production_checkpoint import digest
from courier import read
import report

class Finishing(produce.Production):
    def gpu(self,*args,**opts):raise RuntimeError('No GPU work in a replay')
    def update(self,stage,*args,**opts):
        if stage not in ('finish','export','ready'):raise RuntimeError('Finishing only')
        return super().update(stage,*args,**opts)


def actor(source,name):
    item=study.cases()[name]
    slot=source.name
    if slot not in {name}|{actor+suffix for actor,suffix in report.history() if actor==name}:
        raise ValueError('Unknown study slot')
    req=courier.spec(study.request(item))
    key=req['id']
    state=read(source/'state.json')
    if (source.parent.name!='cases' or read(source/'request.json')!=req
            or (source/'reference.jpg').exists() or study.visual_hold(source,item)
            or state['stage']!='ready' or state['revision'] not in (75,produce.REVISION)
            or state['result']!=digest(source/'Export'/(key+'.pns'))
            or state['portrait']!=digest(source/'Portraits'/(key+'.png'))):
        raise ValueError('Require the verified synthetic package and portrait')
    return key,state


def verify(job,revision):
    # The original two trials predate observation hashes. Require their
    # exact old receipt plus a separate check of every cue, fitted take and
    # movie. Never upgrade an old receipt or edit its revision.
    if revision==75 and produce.REVISION==76:
        import footage
        if job.key not in (study.request(study.cases()[k])['id'] for k in ('bulldog','beetle')):
            raise ValueError('Unknown historical subject')
        h=hashlib.sha256(json.dumps(job.request,sort_keys=True,ensure_ascii=False).encode())
        for name in ('spec.json','binding.json',job.bind/'rig.json','session.list','tracking.json'):
            h.update(bytes.fromhex(digest(Path(name))))
        old=dict(id=job.key,rig=job.kind,revision=75,evidence=h.hexdigest())
        if read(Path('motion-complete.json'))!=old:
            raise ValueError('Unverified historical camera receipt')
        signature=checkpoint.signature(job)
        for row in Path('session.list').read_text().splitlines():
            cue=Path(row)
            fitted=read(job.runfolder/'clips'/cue.stem/'fit.json')
            if (not footage.delivered(cue)
                    or digest(job.runfolder/'films'/(cue.stem+'.mp4'))!=fitted['film']):
                raise ValueError('Unverified historical take')
        return signature
    if revision!=produce.REVISION or not checkpoint.complete(job):
        raise ValueError('Unverified footage receipt')
    return read(Path('motion-complete.json'))


def interrupted(job):
    """Interrupt the real guard, then the recut, in an isolated copy."""
    class Stop(Exception):pass
    run=produce.run
    repairs=job.runfolder/'protected.json'
    repairs.unlink(missing_ok=True)
    lines=[]
    def step(python,script,*args,**opts):
        if script.name=='hammer_review.py':
            before=digest(job.bind/'surface.npz')
        result=run(python,script,*args,**opts)
        lines.append(script.name)
        if script.name==phase:
            if script.name=='hammer_review.py':
                if not repairs.is_file() or before==digest(job.bind/'surface.npz'):
                    raise ValueError('Expected a measured forearm repair')
            raise Stop
        return result
    for phase,stamped in [('hammer_review.py',False),('stream_solve.py',True)]:
        with patch.object(produce,'run',side_effect=step):
            try:job.finish()
            except Stop:pass
            else:raise ValueError('Missing expected interruption')
        if checkpoint.surface_ready(job)!=stamped:
            raise ValueError('Unexpected surface state at interruption')
    if lines!=['stretch.py','hammer_review.py','stretch.py','hammer_review.py','stream_solve.py']:
        raise ValueError('Unexpected interrupted sequence')


def finish(source,name,interrupt=False):
    if (Path.cwd()/'request.json').exists():raise ValueError('Use a fresh scratch directory')
    with ExitStack() as stack:
        guard=stack.enter_context((source/'study.lock').open('rb'))
        fcntl.flock(guard,fcntl.LOCK_NB|fcntl.LOCK_SH)
        key,state=actor(source,name)
        # Old recuts were made before weights had their own receipt. Start
        # from their verified pre-recut copy, exactly as the old cut did.
        # Applying stretch a third time to derived tracks is not a replay.
        material=source
        receipt=source/'recut.json'
        if receipt.is_file() and not (source/'surface-complete.json').exists():
            item=study.cases()[name]
            material=report.recut_source(item,source,read(receipt))
            guard=stack.enter_context((material/'study.lock').open('rb'))
            fcntl.flock(guard,fcntl.LOCK_NB|fcntl.LOCK_SH)
            if (material!=report.recut_source(item,source,read(receipt))
                    or actor(material,name)[1]['revision']!=state['revision']):
                raise ValueError('Unexpected recut input')
        if name=='mantis':
            os.environ['NIGHT_STUDY_FOREARMS']=key
            produce.ENV['NIGHT_STUDY_FOREARMS']=key
        for k in ('Art','Binds','Concepts','Readers','Expressions','Stunts','assets','runs'):
            shutil.copytree(material/k,k)
        for k in ('request.json','spec.json','tracking.json','binding.json','choices.json',
                  'motion-complete.json','fitted.json','session.list','state.json'):
            shutil.copyfile(material/k,k)
        for record in material.glob('build-*.json'):shutil.copyfile(record,record.name)
        surface=material/'surface-complete.json'
        if surface.exists():shutil.copyfile(surface,surface.name)
        job=Finishing(read(Path('request.json')))
        job.design()
        original=verify(job,state['revision'])
        saved=checkpoint.surface_ready(job)
        job.resume_surface=True
        if interrupt:
            if name!='fridge' or saved:raise ValueError('Require the original appliance footage')
            interrupted(job)
        started=time.monotonic()
        job.finish()
        elapsed=round(time.monotonic()-started,3)
        if verify(job,state['revision'])!=original:raise ValueError('Changed camera observations')
        if not checkpoint.surface_ready(job):raise ValueError('No completed surface')
        result=read(Path('state.json'))
        new=Path('Export')/(key+'.pns')
        audit=read(new.with_suffix('.quality.json'))
        actions=read(new.with_suffix('.json'))['tracks']
        old=read(source/new.with_suffix('.json'))['tracks']
        if (result['stage']!='ready' or result['result']!=digest(new)
                or not audit['passed'] or audit['blockers'] or set(actions)!=report.quality.TRACKS
                or set(actions)!=set(old) or any(actions[k]['digest']!=old[k]['digest'] for k in actions)):
            raise ValueError('Motion selection or release status changed')
        if actor(source,name)!=(key,state):raise ValueError('Original package changed during study')
        Path('study.lock').touch()
        checkpoint.write(Path('sweep.json'),dict(slot=source.name,source_revision=state['revision'],
            replayed_parent=source!=material,interruptions=2 if interrupt else 0,
            worker_revision=produce.REVISION,surface_receipt=saved,elapsed_s=elapsed,tracks=len(actions),
            warnings=len(audit['warnings']),matched_films=len(actions),new_films=0,
            matched_package=state['result']==result['result'],
            matched_portrait=state['portrait']==result['portrait']))


def sweep(source,output,name,interrupt=False):
    """A finite CPU-only check. On player arrival stop our process group and leave no partial result."""
    waiting=lambda:study.reserve(courier.WORK)
    if waiting():raise InterruptedError('Player work takes priority')
    if shutil.disk_usage(output).free < 32<<30 or shutil.disk_usage(FORGE).free < 25<<30:
        raise OSError('Keep space for players')
    target=study.private(output/'cases')/source.name
    if target.exists():raise ValueError('Choose a fresh output slot')
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        cmd=[sys.executable,'-B','-I','-u',Path(__file__).resolve(),name,'--source',source,'--child']
        if interrupt:cmd.append('--interrupt')
        if not priority.attempt(cmd,waiting,env=os.environ.copy(),cwd=tmp,
                                log=output/(source.name+'.log')):
            raise InterruptedError('Player work took priority')
        result=read(Path(tmp)/'sweep.json')
        # No films or training weights are needed to compare two packages.
        keep=study.private(Path(tmp)/'.finished')
        for label in ('Export','Portraits','Binds','Expressions','Concepts','Timing'):
            path=Path(tmp)/label
            if path.exists():path.rename(keep/label)
        for pattern in ('*.json','study.lock'):
            for path in Path(tmp).glob(pattern):path.rename(keep/path.name)
        keep.rename(target)
        print(result,flush=True)


if __name__=='__main__':
    os.umask(0o077)
    ap=ArgumentParser(description=__doc__)
    ap.add_argument('name',choices=study.cases())
    ap.add_argument('--source',type=Path,required=True)
    ap.add_argument('--interrupt',action='store_true',help='Exercise both appliance repair restart boundaries')
    mode=ap.add_mutually_exclusive_group(required=True)
    mode.add_argument('--output',type=Path)
    mode.add_argument('--child',action='store_true',help='Internal subprocess in a private empty directory')
    args=ap.parse_args()
    source=args.source.resolve(strict=True)
    if courier.ROOT!=FORGE or not courier.WORK.is_dir():raise ValueError('Use a pinned studio')
    for folder in (source,Path.cwd() if args.child else args.output.resolve()):
        if any(folder==other or folder in other.parents or other in folder.parents
               for other in (FORGE,courier.WORK)):
            raise ValueError('Use a private study workspace')
        study.private(folder)
    if args.child:
        if any(Path.cwd().iterdir()):raise ValueError('Scratch directory must be empty')
        finish(source,args.name,args.interrupt)
    else:
        output=args.output.resolve()
        if source==output or source in output.parents or output in source.parents:
            raise ValueError('Use a separate workspace')
        sweep(source,output,args.name,args.interrupt)
