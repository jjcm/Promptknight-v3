"""Consume a finite shot list on Sabin, staging receipts beside each film.

Run after film.sh or while it owns the GPU. A video is ready only after its
MP4 and matching metadata have both been atomically delivered. This never
starts a video model or another trainer. Stopping and resuming is safe.
"""
from pathlib import Path
from collections import defaultdict
import sys,os,subprocess,time,json,argparse
import stunts

HERE=Path(__file__).resolve().parent
HOME=Path.home()
PY=Path(os.environ.get("PY",HOME/"code/TRELLIS.2/.venv/bin/python"))
AM=Path(os.environ.get("AM",HOME/"code/anymove_local/anymove/.venv/bin/python"))
CAP=Path(os.environ.get("CAP",HOME/"demoBuild/petalwake-mocap"))
ENV=dict(os.environ,OMP_NUM_THREADS='1',OPENBLAS_NUM_THREADS='1',HF_HUB_OFFLINE='1',
         TRANSFORMERS_OFFLINE='1',PYTHONDONTWRITEBYTECODE='1')

def call(script,*args):
    py=AM if script=='track' else PY
    env=dict(ENV,PYTHONPATH=str(CAP)) if script=='track' else ENV
    subprocess.run([str(py),str(HERE/(script+'.py')),*map(str,args)],check=True,env=env)

def free_vram():
    cmd=['nvidia-smi','--query-gpu=memory.free','--format=csv,noheader,nounits']
    return int(subprocess.check_output(cmd,text=True).strip().splitlines()[0])

def ready(cue):
    base=cue.parent.parent/'films'/cue.name
    return base.is_file() and base.stat().st_size>40 and base.with_suffix('.mp4').is_file()

def done(cue):
    root=cue.parent.parent
    name=cue.stem
    base=name.split('_v')[0]
    folder='variant/'+name if '_v' in name else 'cut'
    src=root/'clips'/name/'fit.json'
    if base=='swing' or base in stunts.TAKES:return src.is_file() and src.with_suffix('.npz').is_file()
    dst=root/folder/(base+'.json')
    if not (dst.is_file() and src.is_file()):return False
    try:
        info=json.loads(dst.read_text())
        return info.get('stage')=='clips' and info['film']==json.loads(src.read_text())['film'] and info['source']==name
    except (ValueError,KeyError):return False

def chunk(batch,overlay=False,steps=440):
    roles=defaultdict(list)
    for cue in batch:
        receipt=cue.parent.parent/'films'/cue.name
        src=json.loads(cue.read_text())
        out=json.loads(receipt.read_text())
        assert all(src[k]==out[k] for k in ('role','name','action','seed','ref','frames','prompt')),cue
        roles[src['role']].append(src['name'])
    actions=sorted(set(v for vs in roles.values() for v in vs))
    print('Reading',len(batch),'films',time.asctime(),flush=True)
    call('track',*roles.keys(),*(['--overlay'] if overlay else []),'--actions',*actions)
    call('fit',*roles.keys(),'--steps',steps,'--actions',*actions)
    for role,keys in roles.items():
        # Multiple retakes of the same performance can share a batch.
        # Each has its own edit bank and hashes until the camera review.
        outputs=defaultdict(list)
        for key in keys:
            outputs['variant/'+key if '_v' in key else 'cut'].append(key)
        for target,names in outputs.items():
            call('cut',role,'--dest',target,'--actions',*names)
    for cue in batch:
        if not done(cue):raise RuntimeError('No verified motion output for '+str(cue))

def run(args):
    cues=[Path(line.strip()) for path in args.lists for line in path.read_text().splitlines() if line.strip()]
    assert all(p.is_file() and p.parent.name=='cues' for p in cues)
    endtime=time.monotonic()+args.limit*60.
    pending=[cue for cue in cues if not done(cue)]
    while pending:
        can=[c for c in pending if ready(c)]
        if can and (len(can)>=args.batch or len(can)==len(pending) or not args.live):
            if free_vram()>=11000:
                batch=can[:args.batch]
                chunk(batch,args.overlay,args.steps)
                pending=[c for c in pending if c not in batch]
                print('Complete',len(cues)-len(pending),'of',len(cues),time.asctime(),flush=True)
                continue
            if not args.live:raise RuntimeError('No room for a joint reader on the GPU')
        if not args.live:break
        if time.monotonic()>endtime:raise TimeoutError(f'Waiting for {len(pending)} remaining motion jobs')
        time.sleep(8.)
    print(len(cues)-len(pending),'solved;',len(pending),'not yet delivered',flush=True)
    return len(pending)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('lists',type=Path,nargs='+')
    ap.add_argument('--steps',type=int,default=440)
    ap.add_argument('--batch',type=int,default=8)
    ap.add_argument('--overlay',action='store_true')
    ap.add_argument('--live',action='store_true')
    ap.add_argument('--limit',type=float,default=360.,help='total minutes to allow the film batch')
    args=ap.parse_args()
    if args.batch<1:raise ValueError('batch must be positive')
    run(args)
