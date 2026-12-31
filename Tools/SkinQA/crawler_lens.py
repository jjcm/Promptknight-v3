"""Compare matched H3 camera directions on two original non-pincer game rigs.

No requests, cloud renders, purchases, uploads or result publication. Use an
isolated folder, a pinned worker release and the original offline art trials.
Retain request priority through sampling, tracker training, film and solve.
"""
import argparse
import contextlib
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import time

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import study,priority

# Accepted synthetic sculpts, both from the second drawing.
FIXTURES={
 'velvet':('4c4ad511bed54426131f24fe0e5ab1617dc694671540a93273af0655671c9d67',
           '25ea24d99b54d22f5ef716e728aa4a63d214fa7327773a366d9a382e4a237bd2'),
 'scarab':('2f68d7e8b09811d3e4134186dec4e50dce9787482d4ff4700874557f0b1d67d3',
           '862545c82771b7050c6000a5404fb9ec5233d16c9de110901bfde7a27c2b9d6e')}
ACTIONS=('walk','sprint','reverse','right','stop','carry_sniper','carry_pistol',
         'reload_smg','crouch_walk','fall','down','idle')
TRAVEL={'walk','sprint','reverse','right','crouch_walk'}
LOOPS=TRAVEL|{'carry_sniper','carry_pistol'}


def locked(rig,name):
    import direct,stage_lines
    aux=rig['aux']
    if (rig['spec']['rig']!='crawler' or aux.get('claws') or aux['pairs'] not in (3,4,5)
            or len(aux['feet'])!=aux['pairs']*2):
        raise ValueError('Expected a measured crawler without raised claws')
    steps=stage_lines.MOVES.get(name)
    if name=='crouch_walk':
        steps='Bend the knees and keep the belly low but clear. March in place, four careful cycles.'
    elif name=='stop':
        steps='Take three quick steps in place, then brake. Bend the legs to absorb the stop. Settle and hold still.'
    elif name=='down':
        steps='Tuck the legs close and lower the body to rest on the ground. Lean to one side. Hold this pose.'
    elif name=='fall':
        steps='Suspended just above the floor in a gentle updraft. Curl the feet inward and bank to one side.'
    elif name.startswith('carry_'):
        steps=('March in place, four alternating cycles. Keep the same prop attached to the upper back. '
               'The prop rises and settles with the gait. Keep every walking foot free.')
    elif name.startswith('reload_'):
        steps=('The same prop stays attached to a pivot on the upper back. Tip it up, tip it to one side, '
               'give it a quick loading shake, then settle it back into its opening position. The feet stay planted.')
    if not steps:steps=direct.action('crawler',name)
    motion=(' The body stays over the original mark. Each foot lifts, reaches forward, presses down and sweeps back.'
            if name in ('walk','sprint','crouch_walk') or name.startswith('carry_') else '')
    return ('Locked wide studio shot. Two fixed cameras show the same small creature exactly as pictured. '
            'Left panel sees the front, right panel sees the side facing screen right. '
            'The two actions stay in sync. '+steps+motion+
            ' Preserve all '+str(len(aux['feet']))+' distinct color-marked feet and every marking. '
            'In each panel the body stays centered at its original size with empty space all around it. '
            'The floor line, grey wall and black divider stay perfectly still. Keep the first framing to the last frame.')


def digest(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()


def immutable(p,data):
    import production_checkpoint as cp
    if p.is_symlink():raise ValueError('Linked working file')
    if p.exists():
        if json.loads(p.read_bytes())!=data:raise ValueError('Study input changed '+p.name)
    else:cp.write(p,data)


def matrix(key,rig,action):
    """Vary just the direction, then vary just the final-frame condition."""
    import direct
    if action not in ACTIONS:raise ValueError('Unknown study action')
    original=direct.cue(key,rig,action,0)
    trials=[original,dict(original,name=action+'_v31',prompt=locked(rig,action))]
    if original['prompt']==trials[-1]['prompt']:
        raise ValueError('The pinned baseline already uses the experimental camera')
    if action in LOOPS:
        if original['loop_pose']:raise ValueError('Unexpected return pose')
        trials.append(dict(trials[-1],name=action+'_v32',loop_pose=True))
    return trials


def prepare(forge,slug):
    import courier,filmwire,footage,produce
    src=forge.parent/'trials'/'bugs01'/slug/'models/1/Binds/Local'
    candidates=[p for p in src.glob('p*/rig.json') if not p.is_symlink() and digest(p)==FIXTURES[slug][0]]
    if len(candidates)!=1:raise ValueError('Need the synthetic trial rig')
    attach=candidates[0].parent
    key=courier.validate({'id':attach.name})
    if not courier.read(attach/'fitcheck.json')['accepted']:raise ValueError('Pose check failed')
    dest=Path('Binds/Local')/key
    dest.mkdir(parents=True,exist_ok=True)
    for name,expected in zip(('rig.json','surface.npz'),FIXTURES[slug]):
        before=attach/name
        after=dest/name
        if before.is_symlink() or after.is_symlink() or digest(before)!=expected:raise ValueError('Changed source')
        if not after.exists():shutil.copyfile(before,after)
        if digest(after)!=expected:raise ValueError('Changed working rig')
    rig=courier.read(dest/'rig.json')
    immutable(Path('binding.json'),dict(source=slug,pinned=forge.name,files=list(FIXTURES[slug])))
    base=Path('runs')/key
    folder=base/'cues'
    folder.mkdir(parents=True,exist_ok=True)
    if not Path('plan.json').exists():
        produce.run(produce.PY,produce.HERE/'camera.py','ref',dest,log='reference.log')
    refs={}
    slate=[]
    for action in ACTIONS:
        for cue in matrix(key,rig,action):
            target=folder/(cue['name']+'.json')
            immutable(target,cue)
            picture=base/'ref'/cue['ref']
            refs[cue['ref']]=digest(picture)
            filmwire.check(footage.take_name(target),picture.read_bytes())
            slate.append(target)
    config=Path('assets')/key/'creature.json'
    immutable(Path('plan.json'),dict(actor=key,refs=refs,layout=digest(config),
              takes={c.stem:digest(c) for c in slate}))
    print('Validated synthetic fixture',slug,len(slate),'unmetered local takes',flush=True)
    return key,rig,slate


def private_capture(forge,root,key,rig,cues):
    import courier,footage,process,produce,production_checkpoint as cp
    waiting=lambda:study.reserve(courier.WORK)

    class CameraStudy(produce.Production):
        free_worker=True

        def yield_priority(self):
            while waiting():
                priority.retire_camera(self)
                print('Waiting for player work',flush=True)
                fcntl.flock(self.guard,fcntl.LOCK_UN)
                while waiting():time.sleep(5)
                fcntl.flock(self.guard,fcntl.LOCK_EX)
            if min(shutil.disk_usage(p).free for p in (root,forge))<25<<30:
                raise OSError('Studio space reserved for players')

        def gpu(self,required):
            while True:
                self.yield_priority()
                if self.camera and self.camera.live() and process.free_vram()<required+4096:
                    self.camera.release()
                if process.free_vram()>=required:return
                fcntl.flock(self.guard,fcntl.LOCK_UN)
                time.sleep(12)
                fcntl.flock(self.guard,fcntl.LOCK_EX)

        def expose(self,jobs,poll=None):
            return priority.camera(self,waiting,super().expose,jobs,poll)

    job=CameraStudy({'id':key})
    job.kind='crawler'
    job.family=produce.family(rig['spec'])
    if job.family!='legs'+str(2*rig['aux']['pairs']):raise ValueError('Unexpected tracking family')
    job.name='Bench'
    job.spec=rig['spec']
    if (job.camera_pool or not job.free_worker or os.environ.get('NIGHT_RAPID')
            or os.environ.get('NIGHT_CAMERA_STATIONS')):
        raise ValueError('Expected the single local offline lens')
    with (courier.WORK/'production.lock').open('a') as guard:
        job.guard=guard
        fcntl.flock(guard,fcntl.LOCK_EX)
        with priority.command_gate(produce,job,root,waiting):
            job.yield_priority()
            job.teach()
            if not cp.reader_ready(job,Path('Readers')/(job.family+'.pt'),produce.GENERATOR):
                raise ValueError('Missing joint reader')
            slate=Path('lens.list')
            missing=[c for c in cues if not footage.delivered(c)]
            if missing:
                slate.write_text(''.join(str(c)+'\n' for c in missing))
                def progress():
                    n=sum(footage.delivered(c) for c in cues)
                    if n!=job.summary.get('films'):
                        job.update('video','Filming local comparison',.32,films=n,planned=len(cues))
                with job.camera_stage():
                    job.expose(slate,progress)
                if not all(footage.delivered(c) for c in cues):raise ValueError('Missing paired film')
            if any(not process.done(c) for c in cues):
                job.gpu(18000)
                job.update('track','Solving the paired recordings',.80)
                slate.write_text(''.join(str(c)+'\n' for c in cues))
                produce.run(produce.PY,'-u',produce.HERE/'stream_solve.py',slate,
                            '--report','solve.json',log='solve.log')
            if not all(process.done(c) for c in cues):raise ValueError('Missing motion')
    job.guard=None


def observe(key,rig,cues,travel=TRAVEL):
    import camera_check,shotroom,courier
    waves=[]
    ids=set()
    base=Path('runs')/key
    for cue in cues:
        name=cue.stem
        action=name.partition('_v')[0]
        raw=camera_check.evaluate(Path('.'),key,name)
        ids.add(raw['reader'])
        shot=shotroom.check(Path('.'),key,name)
        if shot['reader']!=raw['reader'] or shot['film']!=raw['film']:
            raise ValueError('Tracking data does not match the paired film')
        n=shot['frames']
        if n!=124:raise ValueError('Truncated comparison')
        view=dict(action=action,mode=('locked_return' if name.endswith('_v32') else
                  'locked' if name.endswith('_v31') else 'original'),seed=raw['seed'],
                  front_px=raw['front_px'],side_px=raw['side_px'],suspect=raw['suspect'],
                  clip=shot['edge_frames'],zoom=shot['at_limit'],weak=shot['weak_frames'],
                  lost=shot['both'],feet=shot['feet'],frames=n,
                  # The tracker rounds np.mean to a numpy.float64. Return
                  # the same JSON scalar both in memory and after restart.
                  weighted=float(raw['weighted']))
        if action in travel:
            stage=base/'cut' if action==name else base/'variant'/name
            flow=shotroom.movement(base/'clips'/name,stage,rig,courier.read(stage/(action+'.json')),shot)
            view['motion']=flow
            view['issues']=shotroom.risk(shot,flow)['issues']
        waves.append(view)
    if len(ids)!=1:raise ValueError('Readers differ')
    return dict(v=1,reader=ids.pop(),camera=digest(Path('plan.json')),takes=waves)


def measurements(key,rig,cues):
    data=observe(key,rig,cues)
    immutable(Path('results.json'),data)
    waves=data['takes']
    print('Measured',len(waves),'local camera solves',flush=True)


def read(path):
    if path.is_symlink() or not path.is_file():raise ValueError('Missing or linked receipt '+path.name)
    return json.loads(path.read_bytes())


def reader_for(key,slug,generator):
    family={'velvet':'legs8','scarab':'legs6'}[slug]
    relative=Path('Readers')/(family+'.pt')
    receipt=read(Path('tracking.json'))
    if (receipt['actor']!=key or receipt['family']!=family or receipt['generator']!=generator
            or receipt['binding']!=digest(Path('binding.json')) or relative.is_symlink()
            or not relative.is_file() or relative.stat().st_size<=4 or digest(relative)!=receipt['model']):
        raise ValueError('Wrong reader for the paired exposure')
    return relative,receipt


def seal(key,slug,cues,steps):
    """Record the real sampler recipe from each delivered film, including resumed runs."""
    import filmwire,footage,produce
    if filmwire.steps()!=steps or steps not in (2,4):raise ValueError('Unexpected sampler')
    _,receipt=reader_for(key,slug,produce.GENERATOR)
    results=read(Path('results.json'))
    plan=read(Path('plan.json'))
    if (results['camera']!=digest(Path('plan.json')) or results['reader']!=receipt['model']
            or plan['actor']!=key or set(plan['takes'])!={c.stem for c in cues}):
        raise ValueError('Comparison is missing its paired tracking data')
    movies={}
    for cue in cues:
        movie=cue.parent.parent/'films'/(cue.stem+'.mp4')
        film=read(movie.with_suffix('.json'))
        if (not footage.delivered(cue) or film.get('steps')!=steps or 'imported' in film
                or plan['takes'][cue.stem]!=digest(cue) or movie.is_symlink()):
            raise ValueError('Unpaired local film')
        movies[cue.stem]=digest(movie)
        track=read(cue.parent.parent/'clips'/cue.stem/'fit.json')
        if track['film']!=movies[cue.stem] or track['reader']!=receipt['model']:
            raise ValueError('Unpaired solve')
    immutable(Path('recipe.json'),dict(v=1,steps=steps,fixture=slug,
              results=digest(Path('results.json')),movies=movies))


def reuse_reader(source,key,slug,generator):
    """Carry across only the adapted reader, never movies, detections or solutions."""
    if any(digest(source/f)!=digest(Path(f)) for f in ('plan.json','binding.json')):
        raise ValueError('Different references, rig, camera or generator between recipes')
    with contextlib.chdir(source):
        path,receipt=reader_for(key,slug,generator)
    after=study.private(path.parent)/path.name
    if after.is_symlink():raise ValueError('Linked reader')
    if not after.exists():
        tmp=after.with_suffix('.copy')
        if tmp.is_symlink():raise ValueError('Linked reader copy')
        shutil.copyfile(source/path,tmp)
        if digest(tmp)!=receipt['model']:raise ValueError('Incomplete reader copy')
        tmp.replace(after)
    if digest(after)!=receipt['model']:raise ValueError('A different reader was used')
    immutable(Path('tracking.json'),receipt)
    reader_for(key,slug,generator)


def run(args,forge,root):
    import courier,produce
    if courier.ROOT!=forge or not courier.WORK.is_dir():raise ValueError('Need the pinned worker')
    source=root/args.fixture
    steps=4 if args.confirm else 2
    if args.confirm:
        # Old two-step trials did not write recipe.json. Recheck each film
        # and solve before making a new declaration, even for a partial restart.
        if not (source/'results.json').is_file():raise ValueError('Finish the first comparison')
        with contextlib.chdir(study.private(source)),Path('study.lock').open('a') as guard:
            fcntl.flock(guard,fcntl.LOCK_EX|fcntl.LOCK_NB)
            key,_,cues=prepare(forge,args.fixture)
            seal(key,args.fixture,cues,2)
        os.environ['NIGHT_H3_STEPS']=produce.ENV['NIGHT_H3_STEPS']='4'
        root=study.private(root/'confirm')
    folder=study.private(root/args.fixture)
    with contextlib.chdir(folder),Path('study.lock').open('a') as guard:
        fcntl.flock(guard,fcntl.LOCK_EX|fcntl.LOCK_NB)
        key,rig,cues=prepare(forge,args.fixture)
        if args.confirm:reuse_reader(source,key,args.fixture,produce.GENERATOR)
        if not args.run:return
        private_capture(forge,root,key,rig,cues)
        prepare(forge,args.fixture)
        measurements(key,rig,cues)
        seal(key,args.fixture,cues,steps)


def main():
    os.umask(0o077)
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('fixture',choices=tuple(FIXTURES))
    ap.add_argument('--forge',type=Path,required=True)
    ap.add_argument('--root',type=Path,required=True)
    ap.add_argument('--run',action='store_true',help='Use only the local GPU with queue priority')
    ap.add_argument('--confirm',action='store_true',
                    help='Repeat the same shots at four steps with the identical reader')
    args=ap.parse_args()
    study.offline()
    forge=args.forge.resolve(strict=True)
    sys.path.insert(0,str(forge/'Tools/Forge'))
    root=study.private(args.root).resolve(strict=True)
    if any(p==root or root in p.parents or p in root.parents for p in (forge,forge.parent/'jobs')):
        raise ValueError('Keep the study separate from the worker')
    run(args,forge,root)


if __name__=='__main__':main()
