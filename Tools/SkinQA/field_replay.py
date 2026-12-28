"""Compare 25 weapon fields and optionally recut five archived camera actions.

Read-only for the private source take and prewarmed tables. Never launches
the film or diffusion services. The output contains only aggregate counts.
"""
import argparse
from contextlib import redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory
import gc
import io
import json
import os
import shutil
import sys
import time

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import study
sys.path.insert(0,str(HERE.parent/'Forge'))
import contact_fields as fields
import palmfit

TRIES=('reload_smg','rifle','carry_pistol','reload_shotgun','carry_sniper')


def compare(folder):
    cells=probes=n=0
    cold=warm=0.
    rng=np.random.default_rng(994)
    for spec in fields.specifications():
        def timed(cache):
            begin=time.monotonic()
            table=palmfit.Shell(*spec,cache=cache)
            elapsed=time.monotonic()-begin
            if table.cached!=bool(cache):raise ValueError('Field unavailable or incomplete')
            return table,elapsed
        if n%2==0:
            a,t=timed(False)
            b,u=timed(folder)
        else:
            b,u=timed(folder)
            a,t=timed(False)
        cold+=t
        warm+=u
        samples=a.start+rng.uniform(-.1,1.1,(4096,3))*a.shape*a.step
        if (not np.array_equal(a.start,b.start) or not np.array_equal(a.shape,b.shape) or
                not np.array_equal(a.field,b.field) or not np.array_equal(a(samples),b(samples))):
            raise ValueError('A distance or probe changed')
        probes+=len(samples)
        cells+=a.field.size
        n+=1
    return dict(fields=n,voxels=cells,bytes=cells*4,contacts=probes,changed=0,
                direct_s=round(cold,3),mapped_s=round(warm,3))


def prepare(source,actor,target):
    if (source/'reference.jpg').exists():raise ValueError('Use a synthetic study sample')
    for name in ('Binds','assets'):shutil.copytree(source/name,target/name)
    for action in TRIES:
        base=Path('runs')/actor
        clip=base/'clips'/action
        (target/clip).mkdir(parents=True)
        for name in ('fit.json','fit.npz','det.npz','prop.npz'):
            shutil.copy2(source/clip/name,target/clip/name)
        det,prop=(target/clip/name for name in ('det.npz','prop.npz'))
        if prop.stat().st_mtime<=det.stat().st_mtime:
            raise ValueError('Include the matching weapon tracks')
    for name in ('cues','ref'):shutil.copytree(source/base/name,target/base/name)
    bind=json.loads((target/'assets'/actor/'creature.json').read_bytes())['bind']
    if (target/bind).resolve()!=(target/'Binds/Local'/actor).resolve():
        raise ValueError('Use the private local bind')


def recut(source,folder):
    item=study.cases()['wizard']
    request=json.loads((source/'request.json').read_bytes())
    if request!=dict(study.request(item),rig='auto'):
        raise ValueError('Expected the archived synthetic wizard')
    actor=request['id']
    os.environ.update(CUDA_VISIBLE_DEVICES='-1',OMP_NUM_THREADS='1',MKL_NUM_THREADS='1',OPENBLAS_NUM_THREADS='1')
    import bracing,cut,torch
    torch.set_num_threads(1)
    samples={'direct':[],'mapped':[]}
    with TemporaryDirectory(dir=folder.parent) as work:
        root=Path(work)
        prepare(source,actor,root)
        saved=os.getcwd()
        previous=os.environ.get('NIGHT_GRIP_FIELDS')
        try:
            os.chdir(root)
            for n,mode in enumerate(('direct','mapped','mapped','direct')):
                os.environ['NIGHT_GRIP_FIELDS']=str(folder if mode=='mapped' else root/'no_cache')
                palmfit.shell.cache_clear()
                palmfit.part.cache_clear()
                bracing.field.cache_clear()
                gc.collect()
                with redirect_stdout(io.StringIO()):
                    tic=time.monotonic()
                    cut.run(actor,TRIES,force=True,dest='probe'+str(n))
                    samples[mode].append(round(time.monotonic()-tic,3))
        finally:
            os.chdir(saved)
            if previous is None:os.environ.pop('NIGHT_GRIP_FIELDS',None)
            else:os.environ['NIGHT_GRIP_FIELDS']=previous
        variants=[root/'runs'/actor/('probe'+str(i)) for i in range(4)]
        expected=sorted(p.stem for p in variants[0].glob('*.npz'))
        if len(expected)!=8:raise ValueError('Expected five actions plus three rifle states')
        values=count=0
        for name in expected:
            meta=(variants[0]/(name+'.json')).read_bytes()
            with np.load(variants[0]/(name+'.npz'),allow_pickle=False) as data:
                for candidate in variants[1:]:
                    if (candidate/(name+'.json')).read_bytes()!=meta:raise ValueError('Take metadata changed')
                    with np.load(candidate/(name+'.npz'),allow_pickle=False) as other:
                        if set(data.files)!=set(other.files):raise ValueError('Different channels')
                        for k in data.files:
                            a,b=data[k],other[k]
                            if a.shape!=b.shape or a.dtype!=b.dtype or a.tobytes()!=b.tobytes():
                                raise ValueError('Motion changed')
                values+=sum(data[k].size for k in data.files)
                count+=len(data.files)
    return dict(actions=len(TRIES),tracks=len(expected),arrays=count,values=values,different=0,
                ordered_runs=['direct','mapped','mapped','direct'],seconds=samples)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('folder',type=Path)
    p.add_argument('--wizard',type=Path)
    args=p.parse_args()
    folder=args.folder.resolve(strict=True)
    os.umask(0o077)
    result=compare(folder)
    if args.wizard:result['weapon_edits']=recut(args.wizard.resolve(strict=True),folder)
    print(json.dumps(result,indent=2,allow_nan=False))
