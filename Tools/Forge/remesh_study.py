"""Controlled local TRELLIS.2 surface test on Sabin.

The standard skill run is immutable. In a private workspace repeat its exact
concept, model, seed and texture pass using the underlying sculptor's optional
dual-contouring topology rebuild. This never changes the system skill.
"""
from pathlib import Path
import os,re,sys,argparse,json,shutil,hashlib,fcntl,time,subprocess
import process
from process import PY

HOME=Path.home()
STUDIO=Path(__file__).resolve().parents[3]
def read(path):return json.loads(path.read_text())
def sha(path):
    with path.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()
def run(work,*cmd):
    env=dict(os.environ,HF_HUB_OFFLINE='1',TRANSFORMERS_OFFLINE='1',OMP_NUM_THREADS='6',
             CUDA_HOME='/usr/local/cuda-13.1',PYTHONPATH=str(HOME/'code/TRELLIS.2'),OPENBLAS_NUM_THREADS='1')
    env['PATH']=env['CUDA_HOME']+'/bin:'+env['PATH']
    with (work/'carve.log').open('ab') as log:
        subprocess.run(list(map(str,cmd)),check=True,cwd=work,stdout=log,stderr=log,env=env)
def attempt(tag,name,job,limit):
    src=HOME/'demoBuild/sabin-assets'/job
    data=read(src/'job.json')
    assert data['id']==job and data['action']=='prop'
    base=src/'result/Bake'/(data['name']+'.glb')
    work=STUDIO/'topology'/tag/name
    work.mkdir(parents=True,exist_ok=True)
    target=work/'Bake'/(name+'.glb')
    if (work/'receipt.json').is_file():
        assert sha(target)==read(work/'receipt.json')['model']
        return
    print(name,'waiting to carve',time.asctime(),flush=True)
    with (STUDIO/'jobs/production.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        while process.free_vram()<71000:time.sleep(20)
        if shutil.disk_usage(work).free<28*(1<<30):raise ValueError('Low space')
        t=time.monotonic()
        print(name,'study',time.asctime(),flush=True)
        (work/'Concepts').mkdir(exist_ok=True)
        seed=data['seed']
        assert sha(src/'source.png')==data['inputs']['source.png']
        shutil.copyfile(src/'source.png',work/'Concepts'/(name+'.png'))
        for f in ('sculpt.py','carve.sh','relief.py'):shutil.copyfile(src/f,work/f)
        args=['bash','carve.sh','--out','Bake','--master','Master','--seed',seed,'--mode','1536_cascade',
              '--tokens',data['tokens'],'--triangles',limit or data['triangles'],'--facade',0,'--size',data['size'],'--remesh',name]
        run(work,*args)
        assert read(target.with_suffix('.json'))['options']['remesh']
        run(work,PY,'-u','relief.py','--input','Bake','--output','Dense','--master','Master',
            '--size',data['size'],'--rays',data['rays'],name)
        record=dict(name=name,input=data['id'],seed=seed,source=data['inputs']['source.png'],baseline=sha(base),
                    model=sha(target),resolution=data['size'],command=args,seconds=round(time.monotonic()-t,2),
                    script=sha(work/'sculpt.py'),worker=sha(src/'worker.py'))
        (work/'receipt.json').write_text(json.dumps(record,indent=2)+'\n')
        print(name,'ready',record['seconds'],'s',flush=True)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('tag')
    ap.add_argument('keys',nargs='+')
    ap.add_argument('--faces',type=int,default=0)
    args=ap.parse_args()
    assert re.fullmatch('[a-z0-9_]{1,32}',args.tag)
    failures=[]
    for item in args.keys:
        name,_,ref=item.partition(':')
        assert re.fullmatch('[a-z0-9_]{1,32}',name)
        job=read(STUDIO/'jobs'/ref/'binding.json')['job'] if ref else read(Path('Art/Local/Job')/(name+'.json'))['id']
        assert re.fullmatch('[a-f0-9]{16}',job)
        try:attempt(args.tag,name,job,args.faces)
        except subprocess.CalledProcessError as exc:
            failures.append(name)
            print('Failed',name,str(exc),flush=True)
    if failures:raise RuntimeError('Unfinished studies '+','.join(failures))
