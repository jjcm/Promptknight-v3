"""Explicit, offline, one-character regression runs. No publishing or API client."""
import argparse
from contextlib import chdir
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
import time


CASES=Path(__file__).with_name('cases.json')
STUDY='ShapeStudy01'


def cases():
    rows=json.loads(CASES.read_bytes())
    names={r['name'] for r in rows}
    if len(names)!=len(rows) or any(not re.fullmatch('[a-z]+',name) for name in names):
        raise ValueError('Invalid study names')
    return {r['name']:r for r in rows}


def request(item):
    # Stable IDs make art seeds comparable across isolated runs. The expected
    # anatomy belongs to the evaluator and never reaches the casting model.
    key='p'+hashlib.sha256((STUDY+'|'+item['prompt']).encode()).hexdigest()[:32]
    return dict(id=key,prompt=item['prompt'])


def matches(item,spec,aux=None):
    if item['expected']!=spec['rig']:return False
    if aux is not None and 'walkingPairs' in item:
        if aux.get('pairs')!=item['walkingPairs']:return False
        if bool(aux.get('claws'))!=item.get('claws',False):return False
    return True


def slot(item,suffix=''):
    if not re.fullmatch('[a-z0-9]{0,24}',suffix):
        raise ValueError('Choose a short lowercase run suffix')
    name=item['name']+suffix
    if suffix and name in cases():raise ValueError('Reserved study name')
    return name


def reserve(root):
    """A live player owns run.lock even while waiting for production.lock."""
    for path in root.glob('p*/run.lock'):
        try:
            with path.open('rb') as lock:fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
        except BlockingIOError:return True
        except FileNotFoundError:continue
    return False


def private(path):
    if path.is_symlink():raise ValueError('Expected an ordinary study directory')
    path.mkdir(exist_ok=True,parents=True,mode=0o700)
    stat=path.stat()
    if not path.is_dir() or stat.st_uid!=os.getuid() or stat.st_mode&0o077:
        raise ValueError('The study directory must be private to the operator')
    return path


ISSUES=('face_reversed','missing_eyes','extra_limbs','damaged_surface','wrong_facing','misplaced_head',
        'unsteady_grip','clipping','wrong_character','detached_body')


def finding(folder,item,issue):
    """Bind a manual QA finding to one exact, synthetic reconstruction."""
    if issue not in ISSUES:raise ValueError('Unknown visual defect')
    req={**request(item),'rig':'auto'}
    if (json.loads((folder/'request.json').read_bytes())!=req or
            (folder/'reference.jpg').exists()):
        raise ValueError('Only original synthetic actors can be reviewed')
    receipt=(folder/'binding.json').read_bytes()
    binding=json.loads(receipt)
    if not binding['verified'] or binding['id']!=req['id']:raise ValueError('Unexpected sculpt')
    return dict(issue=issue,binding=hashlib.sha256(receipt).hexdigest())


def visual_hold(folder,item):
    path=folder/'visual-hold.json'
    if not path.exists():return
    data=json.loads(path.read_bytes())
    if data!=finding(folder,item,data['issue']):raise ValueError('Image review belongs to another sculpt')
    return data['issue']


def hold(root,item,suffix,issue):
    folder=private(root)/'cases'/slot(item,suffix)
    if not folder.is_dir() or folder.parent.is_symlink():raise ValueError('Select an existing private case')
    private(folder)
    with (folder/'study.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        entry=finding(folder,item,issue)
        with (folder/'visual-hold.json').open('x') as out:json.dump(entry,out)


def offline():
    for k in list(os.environ):
        if k.startswith(('FAL_', 'NIGHT_', 'STRIPE_', 'OPENAI_', 'AZURE_', 'AWS_')) or k=='PYTHONPATH':
            del os.environ[k]
    os.environ.update(NIGHT_FREE_WORKER='1',NIGHT_H3_STEPS='2',HF_HUB_OFFLINE='1',
                      TRANSFORMERS_OFFLINE='1',OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1')


def capture_attempt(folder,key,summary):
    """Keep rejected study sculpts before a retry replaces their work files."""
    attempt=summary.get('attempt')
    mesh=folder/'Art/Local'/(key+'.glb')
    if type(attempt) is not int or attempt not in range(1,7) or not mesh.is_file():return
    label=str(attempt)+('-repair' if summary.get('repair') else '')
    dest=private(folder/'Attempts')/label
    if dest.exists():return
    stamp=mesh.stat().st_mtime_ns
    # The studio reuses an actor ID. A rejected or interrupted fit may
    # predate its replacement. Never attribute an older report to it.
    bind=Path('Binds/Local')/key
    files=[Path('spec.json'),Path('request.json'),mesh.relative_to(folder)]
    for name in ('rig.json','surface.npz','undercoat.json','fitcheck.json'):
        path=folder/bind/name
        if path.is_file() and path.stat().st_mtime_ns>=stamp:files.append(bind/name)
    with tempfile.TemporaryDirectory(dir=dest.parent) as temp:
        draft=Path(temp)
        for name in files:
            private((draft/name).parent)
            shutil.copyfile(folder/name,draft/name)
        draft.rename(dest)


def reuse_sculpt(source,folder,request,checkpoint):
    """Repeat only an original synthetic study's rig fit. Preserve its receipts."""
    if (not source.is_dir() or source.is_symlink() or folder==source or
            (source/'reference.jpg').exists() or
            json.loads((source/'request.json').read_bytes())!=request):
        raise ValueError('Replay needs the same synthetic study')
    with (source/'study.lock').open('rb') as lock:
        fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
        if any(path.name!='study.lock' for path in folder.iterdir()):
            raise ValueError('Start in a fresh study slot, or resume without --reuse-sculpt')
        names=['spec.json','choices.json']
        builds=sorted(source.glob('build-*.json'))
        if not builds:raise ValueError('No sculpt receipts to verify')
        for path in builds:
            row=json.loads(path.read_bytes())
            if (not re.fullmatch(r'build-\d+\.json',path.name) or row['name']!=request['id'] or
                    row['action']!='prop' or not re.fullmatch('[0-9a-f]{16}',row['id'])):
                raise ValueError('Invalid synthetic sculpt receipt')
            names.append(path.name)
        # Production validates each immutable mesh against the installed
        # asset receipts again before binding. No poses or weights cross over.
        for name in names:shutil.copyfile(source/name,folder/name)
        for name in ('Concepts','Plates'):shutil.copytree(source/name,folder/name)
        checkpoint.write(folder/'replay.json',dict(source=source.name,sculpts=len(builds)))


def ready_to_repair(job, entries, read, checkpoint):
    """Accept a failed post-camera check only, never a held, new or ready run."""
    old=entries[-1] if entries else {}
    stage=old.get('stage')
    if (old.get('phase') not in ('full','finish') or
            old.get('revision')!=job.summary['revision'] or stage not in ('finish','export') or
            old.get('status')!='failed' or not Path('choices.json').is_file()):
        raise ValueError('CPU repair requires an existing failed final review')
    state=read(job.state)
    if (state.get('stage')!=stage or state.get('revision')!=job.summary['revision'] or
            state.get('generator')!=job.summary['generator'] or 'result' in state):
        raise ValueError('Only a failed current review can be repaired in place')
    if stage=='export':
        package=Path('Export')/(job.key+'.pns')
        proof=package.with_suffix('.quality.json')
        if (old.get('reason')!='CalledProcessError' or package.exists() or not proof.is_file()
                or read(proof).get('passed') is not True):
            raise ValueError('Only an interrupted, unpacked current export may be repaired')
    job.design()
    if not checkpoint.complete(job) or not checkpoint.surface_ready(job):
        raise ValueError('Need complete camera and surface receipts to repair the cut')


def recordings(job,footage):
    """Hash all accepted body, face and retake films around an offline repair."""
    cues=set(Path('runs').glob('*/cues/*.json'))
    films=set(Path('runs').glob('*/films/*.mp4'))
    planned=json.loads(Path('fitted.json').read_bytes())['shots']
    # The expression planner writes both optional cues before discovering
    # whether those muscles exist. No movies are due if they don't.
    unused={Path('runs')/('eyes_'+job.key)/'cues'/(k+'.json') for k in ('breath','cheer')}
    if planned==42 and unused<=cues:
        controls=Path('Expressions')/job.key/'controls.json'
        if not json.loads(controls.read_bytes())['features']:cues-=unused
    if planned not in (40,42,44) or len(cues)<planned or len(cues)!=len(films):
        raise ValueError('Incomplete synthetic slate')
    result={}
    for cue in cues:
        if (cue.parts[1] not in (job.key,'eyes_'+job.key) or not footage.delivered(cue)):
            raise ValueError('Use the original delivered takes')
        movie=cue.parent.parent/'films'/(cue.stem+'.mp4')
        if movie not in films:raise ValueError('Missing original movie')
        result[str(cue)]=(footage.digest(movie),footage.digest(movie.with_suffix('.json')))
    return result


def run(root,forge,item,phase,suffix='',reuse=False,source='',forearms=False,recorded_only=False):
    offline()
    if recorded_only and (phase!='full' or reuse or source or forearms):
        raise ValueError('Use --recorded-only on an interrupted full study')
    if phase=='finish':
        if reuse or source or forearms:raise ValueError('Repair the original capture in its own folder')
        os.environ['CUDA_VISIBLE_DEVICES']='-1'
    sys.path.insert(0,str(Path(__file__).resolve().parent))
    import priority
    if forearms:
        if item['name']!='mantis':raise ValueError('The four-foot study needs the mantis')
        os.environ['NIGHT_STUDY_FOREARMS']=request(item)['id']
    forge=forge.resolve(strict=True)
    sys.path.insert(0,str(forge/'Tools/Forge'))
    import courier,direct,process,produce,production_checkpoint as checkpoint,stunts
    if courier.ROOT!=forge or not (forge/'Skill/worker.py').is_file() or not courier.WORK.is_dir():
        raise ValueError('Use a pinned Sabin worker beside its existing shared job directory')
    root=root.resolve()
    if any(root==path or root in path.parents or path in root.parents for path in (courier.WORK,forge)):
        raise ValueError('Keep QA separate from all worker and job files')
    private(root)
    folder=private(private(root/'cases')/slot(item,suffix))
    dense=private(root/'masters')
    req=courier.spec(request(item))
    revision=produce.REVISION
    waiting=lambda:reserve(courier.WORK)
    class Fitted(Exception):pass

    class Study(produce.Production):
        def space(self):
            if shutil.disk_usage(forge).free < 25<<30 or shutil.disk_usage(root).free < 25<<30:
                raise OSError('Studio space reserved for players')

        def yield_priority(self):
            # No registered queue entry. Release the camera and shared guard
            # between local takes or stages whenever a player takes priority.
            while waiting():
                priority.retire_camera(self)
                if getattr(self,'solver',None):self.solver.close()
                previous=self.summary.copy()
                self.update('queue','Waiting for player work')
                fcntl.flock(self.guard,fcntl.LOCK_UN)
                while waiting():time.sleep(5)
                fcntl.flock(self.guard,fcntl.LOCK_EX)
                self.summary=previous
                if previous.get('stage')!='queue':
                    self.update(previous['stage'],previous['message'],previous['fraction'])
            self.space()

        def gpu(self,required):
            if phase=='finish':raise ValueError('CPU repair cannot start a new GPU operation')
            while True:
                self.yield_priority()
                if self.camera and self.camera.live() and process.free_vram()<required+4096:
                    self.camera.release()
                if process.free_vram()>=required:return
                fcntl.flock(self.guard,fcntl.LOCK_UN)
                time.sleep(12)
                fcntl.flock(self.guard,fcntl.LOCK_EX)

        def sculpt(self,*args):
            if recorded_only:raise ValueError('No new sculptures during capture recovery')
            while True:
                self.yield_priority()
                capture_attempt(folder,self.key,self.summary)
                try:return super().sculpt(*args)
                except priority.InterruptedSculpt:
                    # The normal crash-recovery path retains the old job and
                    # retries the same design and seed in a clean directory.
                    continue

        def camera_ready(self,count=None):
            if recorded_only:raise ValueError('No new recordings during capture recovery')
            return super().camera_ready(count)

        def expose(self,jobs,poll=None):
            if recorded_only:raise ValueError('No new recordings during capture recovery')
            return priority.camera(self,waiting,super().expose,jobs,poll)

        def acquire(self,body,expressions,reader=None,**kwargs):
            # ReadAhead is a separate process holding its own GPU memory.
            # A player preemption may drop the batch. The regular finish
            # pass resumes any missing fitted tracks from disk.
            self.solver=reader
            try:return super().acquire(body,expressions,reader,**kwargs)
            finally:self.solver=None

        def fit_before_cameras(self):
            faces=super().fit_before_cameras()
            rig=courier.read(self.bind/'rig.json')
            good=matches(item,rig['spec'],rig['aux'])
            if phase=='fit':
                self.body_cues()
                if not Path('fitting.pnf').exists():produce.run(produce.PY,produce.HERE/'fitting.py',self.bind)
            fitted=Path('fitted.json')
            if not fitted.exists():
                checkpoint.write(fitted,dict(at=time.time(),rig=self.kind,revision=revision,
                    shots=len(direct.ACTIONS)+1+len(stunts.TAKES)+len(faces),match=good,
                    binding=courier.read(Path('binding.json'))))
            if not good:raise ValueError('Unexpected anatomy. Holding cameras for inspection.')
            if phase=='fit':raise Fitted()
            return faces

        def finish(self):
            if phase=='finish':
                self.space()
                while waiting():time.sleep(5)
                return super().finish()
            self.yield_priority()
            return super().finish()

    with chdir(folder),Path('study.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        if visual_hold(folder,item):raise ValueError('Held by QA. Test repairs under a fresh suffix.')
        if reuse or source:
            if not suffix:raise ValueError('Give the replay its own suffix')
            reuse_sculpt(root/'cases'/slot(item,source),folder,req,checkpoint)
        state=Path('request.json')
        if state.exists() and courier.read(state)!=req:raise ValueError('Study input changed')
        if (phase=='finish' or recorded_only) and not state.is_file():raise ValueError('Missing capture request')
        if not state.exists():checkpoint.write(state,req)
        previous=Path('study.json')
        entries=courier.read(previous) if previous.exists() else []
        job=Study(req)
        if phase=='finish':
            import footage
            ready_to_repair(job,entries,courier.read,checkpoint)
            slate=recordings(job,footage)
        if recorded_only:
            import footage
            if (not entries or entries[-1].get('revision')!=revision or
                    entries[-1].get('phase')!='full' or entries[-1].get('stage')!='track' or
                    entries[-1].get('status')!='failed' or not Path('choices.json').is_file()):
                raise ValueError('Expected an interrupted tracking stage')
            job.design()
            if not checkpoint.reader_ready(job,Path('Readers')/(job.family+'.pt'),produce.GENERATOR):
                raise ValueError('Expected validated tracking weights')
            slate=recordings(job,footage)
        if phase=='fit' and checkpoint.complete(job):
            raise ValueError('Already filmed. Use full to recheck the saved motion.')
        entry=dict(phase=phase,start=time.time(),revision=revision,status='running')
        entries.append(entry)
        checkpoint.write(previous,entries)
        try:
            if phase=='finish':
                # Run only the downstream production checks. No worker
                # submission, production.lock, cameras, reader or sculpture.
                produce.ENV['CUDA_VISIBLE_DEVICES']='-1'
                job.resume_surface=True
                job.finish()
            else:
                with priority.command_gate(produce,job,dense,waiting):
                    job.run()
            if recorded_only or phase=='finish':
                if recordings(job,footage)!=slate:raise ValueError('Source movies changed during repair')
                entry['preserved_films']=len(slate)
            entry.update(status='ready')
        except Fitted:
            entry.update(status='fitted')
        except BaseException as exc:
            entry.update(status='failed',stage=job.summary.get('stage'),reason=type(exc).__name__)
            raise
        finally:
            entry.update(end=time.time())
            checkpoint.write(previous,entries)


def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('phase',nargs='?',choices=('plan','fit','full','finish','hold'),default='plan')
    parser.add_argument('name',nargs='?',choices=tuple(cases()))
    parser.add_argument('--root',type=Path)
    parser.add_argument('--forge',type=Path)
    parser.add_argument('--suffix',default='',help='Keep a new experiment separate from the baseline')
    parser.add_argument('--issue',choices=ISSUES,help='Record a private visual finding and hold this run')
    parser.add_argument('--forearms',action='store_true',help='Private four-foot mantis reader test')
    replay=parser.add_mutually_exclusive_group()
    replay.add_argument('--reuse-sculpt',action='store_true',help='Refit the same synthetic baseline in a fresh slot')
    replay.add_argument('--reuse-from',default='',help='Refit an existing synthetic run by its suffix')
    replay.add_argument('--recorded-only',action='store_true',help='Resume failed tracking without a new camera session')
    args=parser.parse_args()
    if args.phase=='hold':
        if not all([args.name,args.root,args.issue]):parser.error('Choose one case, --root and --issue')
        hold(args.root,cases()[args.name],args.suffix,args.issue)
        return
    if args.issue:parser.error('Only hold takes --issue')
    if args.phase=='plan':
        for item in cases().values():print(item['name'],item['expected'],item['prompt'])
        return
    if not all([args.name,args.root,args.forge]):parser.error('Choose one case, --root and --forge')
    run(args.root,args.forge,cases()[args.name],args.phase,args.suffix,args.reuse_sculpt,args.reuse_from,
        args.forearms,args.recorded_only)


if __name__=='__main__':main()
