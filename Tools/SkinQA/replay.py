"""Compare tracking policies or verify a complete export on identical private films."""
import argparse
from contextlib import chdir,contextmanager
import fcntl
from functools import partial
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time

sys.path.insert(0,str(Path(__file__).resolve().parent))
import study


@contextmanager
def reserve_gpu(work,process,required=26500):
    with (work/'production.lock').open('a') as guard:
        while True:
            fcntl.flock(guard,fcntl.LOCK_EX)
            if not study.reserve(work) and process.free_vram()>=required:break
            fcntl.flock(guard,fcntl.LOCK_UN)
            time.sleep(5)
        yield


def copy_source(source,dest,key):
    if dest.exists():raise ValueError('Use a new private replay folder')
    study.private(dest)
    for name in ('request.json','choices.json','session.list','spec.json','binding.json','tracking.json'):
        shutil.copyfile(source/name,dest/name)
    for name in ('Art','Readers','Expressions','assets','Binds'):
        shutil.copytree(source/name,dest/name)
    for actor in (key,'eyes_'+key):
        for name in ('cues','films','ref'):
            folder=Path('runs')/actor/name
            shutil.copytree(source/folder,dest/folder)


def compare(left,right,key):
    import numpy as np
    def difference(sets,files):
        errors=[]
        for src in files:
            with np.load(left/src,allow_pickle=False) as first,np.load(right/src,allow_pickle=False) as other:
                if set(first)!=set(other):raise ValueError('Different channels')
                for label in sets or first:
                    a,b=first[label],other[label]
                    if a.shape!=b.shape:raise ValueError('Different sample counts')
                    if a.dtype.kind in 'fi':errors.extend(abs(a.astype(float)-b).ravel())
                    elif not np.array_equal(a,b):raise ValueError('Different metadata')
        values=np.asarray(errors)
        return dict(max=float(values.max()),p99=float(np.quantile(values,.99)),samples=len(errors))
    cuts=sorted(p.relative_to(left) for p in (left/'runs'/key/'cut').glob('*.npz'))
    if len(cuts)!=51:raise ValueError('Expected a full set of character actions')
    face=Path('Expressions')/key
    report=dict(cuts=len(cuts),position_cm=difference(('positions',),cuts),
                rotation_matrix=difference(('rotations',),cuts),
                expressions=difference(None,[face/'acting.npz']))
    for tag in ('performance.npy','facial.json','performance.json'):
        report[tag]=(left/face/tag).read_bytes()==(right/face/tag).read_bytes()
    return report


def reassemble(root,source,item,key,recut):
    """Exercise the production packer on copies. Never replace the first result."""
    import courier,export,production_checkpoint as checkpoint
    with (source/'study.lock').open('rb') as lock:
        fcntl.flock(lock,fcntl.LOCK_SH|fcntl.LOCK_NB)
        state=courier.read(source/'state.json')
        package=Path('Export')/(key+'.pns')
        if (state['stage']!='ready' or study.visual_hold(source,item)
                or state['result']!=checkpoint.digest(source/package)):
            raise ValueError('Use a verified completed study package')
        if study.reserve(courier.WORK):raise RuntimeError('Player work takes priority')
        if shutil.disk_usage(root).free < 30<<30:raise OSError('Studio space reserved for players')
        with tempfile.TemporaryDirectory(dir=root) as scratch,chdir(scratch):
            for name in ('assets','Binds','Art','Expressions','runs','Stunts','Readers'):
                shutil.copytree(source/name,name)
            for name in ('spec.json','tracking.json','binding.json','request.json','session.list'):
                shutil.copyfile(source/name,name)
            if recut:return polish(root,source,item,key,state,recut)
            # The cabinet repair reads the selected drawing to distinguish
            # the appliance shell from painted marks on ordinary bipeds.
            if (source/'Concepts').is_dir():shutil.copytree(source/'Concepts','Concepts')
            start=time.monotonic()
            movie=export.convert(key,'cut',package.parent,glb=True)
            seconds=round(time.monotonic()-start,3)
            if len(movie)!=51 or package.read_bytes()!=(source/package).read_bytes():
                raise ValueError('Changed tracks or package bytes')
            path=package.with_suffix('.aperture.json')
            socket=Path('Expressions')/key/'socket.json'
            controlled=socket.is_file() and courier.read(socket)['enabled']
            if path.is_file()!=controlled:raise ValueError('Unexpected eye controls')
            eyes=courier.read(path) if controlled else {}
            if controlled and (eyes['hidden'] or eyes['detached'] or len(eyes['checks'])!=5):
                raise ValueError('Moving eye test failed')
    record=dict(case=item['name'],tracks=len(movie),seconds=seconds,
                byte_identical=True,minimum_visible=eyes.get('minimum'))
    checkpoint.write(study.private(root/'replays')/(source.name+'-export.json'),record)
    print('Reassembled',record,flush=True)


def polish(root,source,item,key,state,suffix):
    """Reuse a completed camera slate. A correction never overwrites its baseline."""
    import courier,produce,production_checkpoint as checkpoint
    if not source.name.startswith(item['name']) or source!=root/'cases'/study.slot(item,source.name[len(item['name']):]):
        raise ValueError('Select the original study slot on this volume')
    dest=study.private(root/'cases')/study.slot(item,suffix)
    if dest.exists() or (source/'recut.json').exists():raise ValueError('Recut from the original into a fresh slot')
    for name in ('choices.json','motion-complete.json','fitted.json','state.json'):
        shutil.copyfile(source/name,name)
    shutil.copytree(source/'Concepts','Concepts')
    for path in source.glob('build-*.json'):shutil.copyfile(path,path.name)
    job=produce.Production(courier.read(Path('request.json')))
    job.design()
    if job.key!=key or not checkpoint.complete(job):raise ValueError('Mismatched camera receipt')
    receipt=source/'surface-complete.json'
    if receipt.exists():
        # Recutting an already corrected bind must not reapply the surface
        # fitter to derived poses. Older study pins lack this checkpoint.
        shutil.copyfile(receipt,receipt.name)
        if not checkpoint.surface_ready(job):raise ValueError('Unexpected surface identity')
        job.resume_surface=True
    Path('study.lock').touch()
    started=time.time()
    job.finish()
    if not checkpoint.complete(job):raise ValueError('Changed source recordings')
    checkpoint.write(Path('study.json'),[dict(phase='recut',status='ready',start=started,end=time.time(),
                                              revision=produce.REVISION)])
    checkpoint.write(Path('recut.json'),dict(source=source.name,result=state['result']))
    # Keep the temporary directory itself in place for its context manager.
    # Atomic rename makes the output visible only after the full review.
    staging=study.private(Path('.verified'))
    for entry in list(Path('.').iterdir()):
        if entry!=staging:entry.rename(staging/entry)
    staging.rename(dest)


def run(root,forge,source,item,repeats,check_export=False,recut=None):
    study.offline()
    if check_export or recut:os.environ['CUDA_VISIBLE_DEVICES']='-1'
    forge=forge.resolve(strict=True)
    root=root.resolve(strict=True)
    source=source.resolve(strict=True)
    sys.path.insert(0,str(forge/'Tools/Forge'))
    import courier,footage,process,produce,production_checkpoint as checkpoint
    if courier.ROOT!=forge or not courier.WORK.is_dir():raise ValueError('Expected a pinned worker')
    for path in (root,source):
        study.private(path)
        if any(path==r or r in path.parents or path in r.parents for r in (courier.WORK,forge)):
            raise ValueError('Only isolated studies allowed')
    req=courier.spec(study.request(item))
    if (courier.read(source/'request.json')!=req or (source/'reference.jpg').exists()):
        raise ValueError('Unrecognized study character')
    key=req['id']
    if check_export or recut:
        # The four-foot writer stays limited to this verified private actor,
        # including when only testing exporter compatibility on a saved cut.
        if item['name']=='mantis':os.environ['NIGHT_STUDY_FOREARMS']=key
        try:return reassemble(root,source,item,key,recut)
        finally:os.environ.pop('NIGHT_STUDY_FOREARMS',None)
    if (courier.read(source/'state.json')['stage']!='ready' or
            not (source/f'Export/{key}.pns').is_file() or
            not (source/f'Expressions/{key}/facial.json').is_file() or
            (source/f'runs/eyes_{key}/cues/watch.json').exists()):
        raise ValueError('Use a completed four-portrait study with no retakes')
    class Offline(produce.Production):
        def camera_ready(self,*args):raise ValueError('No cameras during replay')
        def expose(self,*args):raise ValueError('No cameras during replay')

    dest=study.private(root/'replays')/(item['name']+'-'+str(time.time_ns()))
    study.private(dest)
    print('Replaying',dest,flush=True)
    summary={'case':item['name'],'measurements':[],'comparisons':[]}
    for i in range(repeats):
        for policy in (('serial','parallel') if i%2==0 else ('parallel','serial')):
            if shutil.disk_usage(root).free < 30<<30:raise OSError('Studio space reserved for players')
            folder=dest/(policy+str(i))
            copy_source(source,folder,key)
            with chdir(folder):
                actor=Offline(req)
                actor.design()
                slate=Path('session.list')
                eyes=[Path('runs')/('eyes_'+key)/'cues'/(name+'.json') for name in ('blink','glance','breath','cheer')]
                body=[Path(path) for path in slate.read_text().splitlines() if path]
                if len(body)!=40 or any(not footage.delivered(cue) for cue in eyes+body):
                    raise ValueError('Incomplete original H3 slate')
                solve=partial(produce.run,produce.PY,'-u',produce.HERE/'stream_solve.py',slate,
                              '--report','solve.json','--streams','3',log='solve.log')
                with reserve_gpu(courier.WORK,process):
                    start=time.monotonic()
                    if policy=='parallel':
                        actor.portrait_motion(eyes,44,solve_body=solve)
                    else:
                        actor.portrait_motion(eyes,44)
                        solve()
                    elapsed=round(time.monotonic()-start,3)
                work=courier.read(Path('solve.json'))
                if work['reused'] or work['takes']!=40 or work['streams']!=3:raise ValueError('Cold solves only')
                metric=dict(policy=policy,seconds=elapsed,body_seconds=work['elapsed'])
                if policy=='parallel':metric['overlap']=courier.read(Path('Timing/tracking.json'))
                print('Measured',metric,flush=True)
                summary['measurements'].append(metric)
                checkpoint.write(dest/'results.json',summary)
        delta=compare(dest/('serial'+str(i)),dest/('parallel'+str(i)),key)
        summary['comparisons'].append(delta)
        print('Differences',delta,flush=True)
        checkpoint.write(dest/'results.json',summary)


def main():
    os.umask(0o077)
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('name',choices=tuple(study.cases()))
    ap.add_argument('--source',type=Path,required=True)
    ap.add_argument('--root',type=Path,required=True)
    ap.add_argument('--forge',type=Path,required=True)
    mode=ap.add_mutually_exclusive_group()
    mode.add_argument('--pairs',type=int,choices=(1,2,3),default=1)
    mode.add_argument('--check-export',action='store_true',help='Reassemble in scratch space on CPU')
    mode.add_argument('--recut',metavar='SUFFIX',help='Run final quality and packing from the verified camera receipt')
    args=ap.parse_args()
    if args.recut=='':ap.error('Use a new study suffix')
    run(args.root,args.forge,args.source,study.cases()[args.name],args.pairs,args.check_export,args.recut)


if __name__=='__main__':main()
