"""Build reusable AnyMove initial weights from local TRELLIS.2 rigs only.

Run from cast01/ on Sabin. The paired evaluation library and its readers
remain intact. Production weights have their own manifest and training tree.
"""
import argparse,fcntl,os,re,shutil,subprocess,sys,time
from pathlib import Path
import hashlib,json

HERE=Path(__file__).resolve().parent
HOME=Path.home()
PY=HOME/'code/TRELLIS.2/.venv/bin/python'
AM=HOME/'code/anymove_local/anymove/.venv/bin/python'
CAP=HOME/'demoBuild/petalwake-mocap'
os.environ.update(OMP_NUM_THREADS="1",OPENBLAS_NUM_THREADS="1",PYTHONDONTWRITEBYTECODE="1",
                  HF_HUB_OFFLINE="1",TRANSFORMERS_OFFLINE="1",PYTHONPATH=str(CAP))
def digest(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def save(path,obj):
    tmp=path.with_suffix('.new')
    tmp.write_text(json.dumps(obj,indent=2)+'\n')
    tmp.replace(path)
def read(path):return json.loads(path.read_text())
def main():
    args=argparse.ArgumentParser()
    args.add_argument('revision')
    args.add_argument('--person',nargs='*',default=[])
    args.add_argument('--animal',nargs='*',default=[])
    args.add_argument('--prepare',action='store_true')
    cfg=args.parse_args()
    assert re.fullmatch('trellis[0-9]+',cfg.revision)
    cast=Path.cwd()
    root=cast.parent
    plan=dict(people=(['sol','kiko']+cfg.person,3072,17),
              paws2=(['dash']+cfg.animal,2688,17),
              coils=(['sumi'],2896,18),wings=(['kite'],2272,16))
    stage=root/'practice'/cfg.revision
    stage.mkdir(mode=0o700,parents=True,exist_ok=True)
    os.chdir(stage)
    for name in ['Binds/Local','Readers','logs','Samples','assets']:
        Path(name).mkdir(exist_ok=True,parents=True)
    active=Path('Tools/Forge')
    if not active.exists():
        shutil.copytree(HERE,active,ignore=shutil.ignore_patterns('__pycache__','*.so','*.pyc'))
    data={}
    for group,(roster,n,epochs) in plan.items():
        records=[]
        dirs=[]
        for item in roster:
            if ':' in item:
                version,key=item.split(':')
                assert re.fullmatch(r'r[0-9]+',version) and re.fullmatch(r'p[0-9a-f]{32}',key)
                source=root/'studies'/version/key
            else:
                assert item in ['sol','dash','kiko','sumi','kite']
                key=item
                source=cast
            bind=Path('Binds/Local')/key
            bind.mkdir(exist_ok=True)
            seed=source/'Art/Local'/key
            info=read(seed.with_suffix('.json'))
            assert info['options']['names']==[key] and info['options']['mode']=='1536_cascade'
            for name in ['surface.npz','rig.json']:
                if not (bind/name).is_file():shutil.copyfile(source/bind/name,bind/name)
            assert read(bind/'rig.json')['spec']['id']==key
            records.append(dict(actor=key,source=digest(seed.with_suffix('.glb')),
                                geometry=digest(bind/'surface.npz'),skeleton=digest(bind/'rig.json')))
            dirs.append(bind)
        note=Path('Samples')/(group+'.json')
        spec=dict(generator='TRELLIS.2',actors=records,poses=n,epochs=epochs)
        if note.exists():assert read(note)==spec
        else:save(note,spec)
        path=Path('Samples')/group
        cmd=[PY,'-u',active/'camera.py']
        if not (Path('assets')/roster[0]/'creature.json').exists():
            subprocess.run(cmd+['ref',dirs[0]],check=True)
        if len(list(path.glob('*_meta.json')))!=n:
            subprocess.run(cmd+['samples',*dirs,'--name',group,'--count',str(n),'--workers','7'],check=True)
        assert len(list(path.glob('*_meta.json')))==n and len(list(path.glob('*.png')))==2*n
        data[group]=spec
    if cfg.prepare:return
    for group,info in data.items():
        stem=info['actors'][0]['actor']
        dest=Path('Readers')/(group+'.pt')
        log=Path('logs')/(group+'.txt')
        path=Path('Samples')/group
        if not dest.exists():
            print(group,'ready to train',time.asctime(),flush=True)
            with (root/'jobs/production.lock').open('a') as guard:
                fcntl.flock(guard,fcntl.LOCK_EX)
                free=int(subprocess.check_output(['nvidia-smi','--query-gpu=memory.free','--format=csv,noheader,nounits'],text=True).splitlines()[0])
                if free<41000:raise RuntimeError('Other workload on Sabin. Resume after it finishes.')
                env=dict(os.environ,MOCAP_CREATURE='assets/'+stem)
                print(group,'train',time.asctime(),flush=True)
                tmp=dest.with_suffix('.training')
                with log.open('w') as f:
                    subprocess.run([AM,'-u','-m','mocap.train',path,path/'labels.json',tmp,str(info['epochs']),'32'],
                                   env=env,check=True,stdout=f,stderr=subprocess.STDOUT)
                tmp.replace(dest)
        rows=re.findall(r'epoch (\d+) val mean px error .*?front ([.0-9]+) side ([.0-9]+)',log.read_text())
        assert len(rows)==info['epochs']
        err=list(map(float,rows[-1][1:]))
        print(group,len(rows),'held-out layout pixel errors',err,flush=True)
        if not max(err)<10.:raise RuntimeError('Review joint detections before publication')
        info.update(held_out_pixel_error=err,sha256=digest(dest))
    save(Path('Readers/lineage.json'),dict(revision=cfg.revision,models=data))

if __name__=='__main__':main()
