"""Test the experimental six-leg reader against a second body on Sabin.

Run from a new private studies/chirptest* folder, with Tools/Forge on
PYTHONPATH. Use only our own archived demo. Reuse the fitted six-legged rig,
rendered training views, and local films. Never invoke a camera or delivery.
"""
from pathlib import Path
import argparse,fcntl,os,shutil,time
import courier,produce
from produce import HERE,AM,PY,run,sha,save,read

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--reference',action='store_true')
args=parser.parse_args()
key='pe9b9deb93dd1a01f34d93536d4dc50b4'
src=courier.WORK/key
out=Path.cwd()
os.umask(0o077)
assert out.parent==courier.WORK.parent/'studies' and out.name.startswith('chirptest')
assert not os.getenv("NIGHT_FAL_OPERATOR") and not os.getenv("FAL_KEY")
assert read(src/'state.json')['stage']=='ready'
assert read(src/'tracking.json')['family']=='legs6'
assert not (out/'tracking.json').exists()

class Offline(produce.Production):
    def corrections(self,jobs,attempt):
        cues=[s for s in Path(jobs).read_text().splitlines() if s]
        if cues:raise ValueError('Existing local film did not pass review, stopping before any new capture')
        return 0
    def expose(self,*a,**kw):
        raise RuntimeError('New camera shots are disabled')

with (courier.WORK/'production.lock').open('a') as lock:
    fcntl.flock(lock,fcntl.LOCK_EX)
    for folder in ('Art','Binds','Samples','assets','Expressions','Plates'):
        if not (src/folder).is_dir():continue
        shutil.copytree(src/folder,out/folder)
    for item in ('choices.json','spec.json','binding.json','session.list'):
        shutil.copyfile(src/item,out/item)
    for prefix in (key,'eyes_'+key):
        for item in ('cues','films','ref'):
            path=Path('runs')/prefix/item
            if (src/path).is_dir():shutil.copytree(src/path,path)
    request=courier.spec(read(src/'request.json'))
    assert request['id']==key
    job=Offline(request)
    job.design()
    job.guard=lock
    job.free_worker=True
    job.summary.update(walking_legs=6,films=42)
    job.shot_count=42
    job.family='legs6'
    base=produce.pretrained(job.family)
    assert sha(base)==read(src/'tracking.json')['initial']
    model=Path('Readers/legs6.pt')
    model.parent.mkdir()
    start=time.monotonic()
    job.gpu(41400)
    policy='reference' if args.reference else 'short'
    job.update('reader','Teaching the reader',.205)
    env=dict(produce.TRAINENV,MOCAP_CREATURE="assets/"+key,CUBLAS_WORKSPACE_CONFIG=':4096:8')
    run(AM,'-u',HERE/'adapt.py',Path('Samples/legs6'),base,model,'--policy',policy,'--strict',env=env)
    save(Path('tracking.json'),dict(generator=produce.GENERATOR,model=sha(model),
        family=job.family,initial=sha(base),actor=key))
    job.gpu(26500)
    job.update("track","Solving the movement in 3D",.81)
    run(PY,'-u',HERE/'stream_solve.py','session.list','--report','solve.json','--streams','3',log="solve.log")
    job.review_paired()
    run(PY,HERE/'stuntfit.py',key)
    # This arm of the experiment reuses the approved portrait observations.
    # Body fitting changes no camera clip. Leave the same eye and blink data.
    job.finish()
    assert read(Path('state.json'))['stage']=='ready'
    sources=Path('Export')/(key+'.sources.json')
    before=read(src/sources)
    after=read(sources)
    def cameras(data):
        return sorted(row['film'] for row in [*data['films'].values(),
            *data['face']['cameras'].values(),*data['travel']['takes'].values(),data['mallet']])
    assert cameras(before)==cameras(after)
    print("Held-out replay passed",len(cameras(after)),"movies in",round(time.monotonic()-start,2),flush=True)
