"""Replay gait film, detection and cutting under controlled camera changes on Sabin."""
import argparse,fcntl,json,os,re,shutil,subprocess,time
from pathlib import Path
import courier,footage,process,shotroom,stage_lines

HERE=Path(__file__).resolve().parent
HOME=courier.ROOT.parent
STUDIES=HOME/'studies'/'framing'
ARMS={31:'fixed',32:'ruled'}


def protected(name):
    if not re.fullmatch('[a-z0-9_]{3,32}',name):raise ValueError('Invalid study name')
    return STUDIES/name


def stamp(key,actions,run,entry):
    from footage import digest
    base=Path('runs')/key
    proofs={n:digest(base/'ref'/n)for n in ('ref.png','ruled.png')}
    materials=[Path('Binds/Local')/key/n for n in ('rig.json','surface.npz')]
    materials+=[Path('assets')/key/'creature.json',Path('tracking.json'),Path('Readers')/(run['family']+'.pt')]
    materials+=[base/'cues'/(n+'.json') for n in actions]
    marks={str(path):digest(path)for path in materials}
    if marks[str(materials[4])]!=run['model']:raise ValueError('Tracker changed')
    return dict(key=key,entry=entry,frames=124,tests=actions,refs=proofs,files=marks)


def plan(dest,origin,actions):
    import cv2
    source=origin.resolve(strict=True)
    if HOME not in source.parents:raise ValueError('Choose a Sabin studio source')
    run=courier.read(source/'tracking.json')
    key=courier.validate(dict(id=run['actor']))
    cfg=courier.read(source/'assets'/key/'creature.json')
    if cfg['bind']!='Binds/Local/'+key:raise ValueError('Expected the original local bind')
    if not actions or len(set(actions))!=len(actions) or not set(actions)<=stage_lines.MOVES.keys():
        raise ValueError('Choose unique gait cues')
    original=source/'runs'/key
    out=protected(dest)
    out.mkdir(parents=True,mode=0o700,exist_ok=False)
    os.chdir(out)
    for path in [Path(cfg['bind']),Path('assets')/key]:
        shutil.copytree(source/path,path)
    Path('Readers').mkdir()
    family=run['family']
    if family not in ('legs6','legs8','legs10'):raise ValueError('Unexpected tracker family')
    for item in ('tracking.json','spec.json','Readers/'+family+'.pt','Readers/'+family+'.json'):
        if (source/item).is_file():shutil.copy2(source/item,item)
    rig=courier.read(Path(cfg['bind'])/'rig.json')
    base=Path('runs')/key
    (base/'cues').mkdir(parents=True)
    (base/'ref').mkdir()
    shutil.copy2(original/'ref/ref.png',base/'ref/ref.png')
    control=cv2.imread(str(base/'ref/ref.png'))
    image=stage_lines.mark_plate(control[:,:,::-1],cfg)
    if not cv2.imwrite(str(base/'ref/ruled.png'),image[:,:,::-1]):raise OSError('Cannot write camera marks')
    # Only the neutral surround may change. The colored actor must retain
    # the original pose, FOV, screen position and calibration in both arms.
    import numpy as np
    delta=np.abs(control.astype(int)-image[:,:,::-1].astype(int)).max(2)
    colored=np.ptp(control,axis=2)>40
    changed=int(((delta>3)&colored).sum())
    if changed:raise ValueError(('Subject moved',changed,int(colored.sum())))
    tests=[]
    entry={}
    for keyframe in actions:
        job=courier.read(original/'cues'/(keyframe+'.json'))
        film=courier.read(original/'films'/(keyframe+'.json'))
        if (job['role']!=key or job['action']!=keyframe or job['ref']!='ref.png' or
                any(film[k]!=v for k,v in job.items())):raise ValueError('Mismatched control')
        entry[keyframe]=shotroom.check(source,key,keyframe)
        if entry[keyframe]['reader']!=run['model']:raise ValueError('Tracker mismatch')
        for number in ARMS:
            label=keyframe+'_v'+str(number)
            # The two experiments even share their caption. Only the
            # presence of the physical grid differs in the reference.
            cue=dict(job,name=label,prompt=stage_lines.direction(rig,keyframe),
                     ref='ref.png'if number==31 else 'ruled.png')
            courier.save(base/'cues'/(label+'.json'),cue)
            tests.append(label)
    courier.save(Path('study.json'),stamp(key,tests,run,entry))
    print(key,len(tests),'takes staged',out,flush=True)


def execute(dest):
    os.chdir(protected(dest))
    info=courier.read(Path('study.json'))
    key=courier.validate(dict(id=info['key']))
    base=Path('runs')/key
    cues=[base/'cues'/(label+'.json')for label in info['tests']]
    for c in cues:footage.take_name(c)
    def verify():
        if info!=stamp(key,info['tests'],courier.read(Path('tracking.json')),info['entry']):
            raise ValueError('Capture inputs changed')
    with (HOME/'jobs/production.lock').open('a') as guard:
        print('Waiting for the Sabin studio',flush=True)
        fcntl.flock(guard,fcntl.LOCK_EX)
        verify()
        todo=[c for c in cues if not footage.delivered(c)]
        if todo:
            while process.free_vram()<71000:time.sleep(24)
            menu=Path('todo.list')
            menu.write_text(''.join(str(k)+'\n' for k in todo))
            start=time.monotonic()
            print(len(todo),'films',time.asctime(),flush=True)
            with Path('film.log').open('ab') as out:
                subprocess.run(['bash',HERE/'film.sh',menu],check=True,stdout=out,stderr=out)
            print('Filmed in',round(time.monotonic()-start,2),flush=True)
        if not all(footage.delivered(c)for c in cues):raise ValueError('Incomplete take')
        missing=[c for c in cues if not process.done(c)]
        if missing:
            print('Reading',len(missing),'takes',flush=True)
            menu=Path('solve.list')
            menu.write_text(''.join(str(k)+'\n' for k in missing))
            with Path('solve.log').open('ab') as out:
                subprocess.run([process.PY,HERE/'process.py',menu,'--batch','24','--steps','470','--overlay'],
                               check=True,stdout=out,stderr=out)
        verify()
        assert all(process.done(c)for c in cues)
    report={}
    for name,baseline in info['entry'].items():
        result={'original':baseline}
        for n,title in ARMS.items():
            trial=shotroom.check(Path.cwd(),key,name+'_v'+str(n))
            if trial['reader']!=baseline['reader'] or trial['frames']!=baseline['frames']:
                raise ValueError('Tracker or frame count mismatch')
            result[title]=trial
        print(name,[(k,v['edge_frames'],v['both'],v['at_limit'])for k,v in result.items()])
        report[name]=result
    courier.save(Path('result.json'),report)

if __name__=='__main__':
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('name')
    parser.add_argument('--source',type=Path)
    parser.add_argument('--actions',nargs='+',default=list(stage_lines.MOVES))
    parser.add_argument('--shoot',action='store_true')
    args=parser.parse_args()
    if args.source:plan(args.name,args.source,args.actions)
    if args.shoot:execute(args.name)
