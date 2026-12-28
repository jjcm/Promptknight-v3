"""Local operator recovery for completed films with the old radial grip failure.

Only run in the matching Sabin job directory. This is deliberately separate
from the player courier. No new filming or replacement motion is permitted.
"""
from pathlib import Path
import fcntl
import os
import shutil
import sys
import traceback

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import courier, direct, footage, hammer_review, produce
from courier import read,save
from produce import Production,sha,run,PY


def require(ok,label):
    if not ok:raise ValueError(label)


def verified():
    request=courier.spec(read(Path('request.json')))
    role=request['id']
    require(Path.cwd()==courier.WORK/role,'Wrong folder')
    old=read(Path('state.json'))
    require(old['stage']=='failed' and old['message']=='No clear hammer swing. Try a less crowded silhouette.'
            and old['rig']=='radial' and 44<=old['revision']<produce.REVISION
            and old['generator']==produce.GENERATOR,'Expected terminal grip failure')
    require(not Path('Export').exists(),'Existing export')
    job=Production(request)
    require(job.times[-1]['stage']=='failed' and Path('choices.json').is_file(),'Missing production log')
    job.summary.update(old,revision=produce.REVISION)
    job.design()
    binding=read(Path('binding.json'))
    require(job.kind=='radial' and binding['id']==role and binding['generator']==produce.GENERATOR and
            binding['bind_sha256']==sha(job.bind/'surface.npz'),'Unverified bind')
    src=job.runfolder
    report=read(src/'hammer.json')
    require(not report['selected'] and report['count']==0,'Already approved')
    for take in hammer_review.TAKES:hammer_review.evidence(role,take)
    shots=read(src/'decision.json')
    require({d['action'] for d in shots}==set(direct.ACTIONS),'Incomplete selection')
    for d in shots:
        row=d['selected']
        require(row['take'].partition('_v')[0]==d['action'] and
                footage.delivered(src/'cues'/(row['take']+'.json')) and
                row['film']==sha(src/'films'/(row['take']+'.mp4')),'Different movie')
    eyes=Path('runs')/('eyes_'+role)
    expressions=sorted((eyes/'cues').glob('*.json'))
    require(len(expressions)+37==old['films'] and all(footage.delivered(f) for f in expressions),
            'Missing close-up film')
    return job,expressions


def repair(job,expressions):
    src=job.runfolder
    archive=Path('Repair')/('grip-'+str(produce.REVISION))
    archive.mkdir(exist_ok=False,parents=True)
    for path in [Path('state.json'),Path('timeline.json'),src/'hammer.json',*Path('.').glob('retakes-*.json'),
                 *(src/'clips'/t/f for t in hammer_review.TAKES for f in ('clearance.json','swing.json','swing.pnm'))]:
        if path.is_file():
            (archive/path).parent.mkdir(exist_ok=True,parents=True)
            shutil.copy2(path,archive/path)
    films={str(p):sha(p) for p in Path('runs').glob('*/films/*.mp4')}
    save(archive/'manifest.json',dict(revision=produce.REVISION,films=films))
    try:
        job.update('track','Fitting the curled arms to the hammer',.9145,repair='grip',seconds=92)
        run(PY,HERE/'hammer_review.py',job.key)
        require(read(src/'hammer.json')['count']==2,'No pair of clean swings')
        job.align_face(expressions)
        require(films=={str(p):sha(p) for p in Path('runs').glob('*/films/*.mp4')},'Film changed')
        job.finish()
    except Exception:
        traceback.print_exc()
        job.update('failed','Unable to complete the grip repair. Job saved for inspection.',job.summary['fraction'])
        raise


if __name__=='__main__':
    os.umask(0o077)
    if sys.argv[1:] not in (['--check'],['--repair']):raise SystemExit('Choose --check or --repair')
    with Path('run.lock').open('r+') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        job,expressions=verified()
        print('Verified',job.key,job.summary['films'],'initial films',flush=True)
        if sys.argv[1]=='--repair':
            with (courier.WORK/'production.lock').open('a') as guard:
                fcntl.flock(guard,fcntl.LOCK_EX)
                repair(*verified())
