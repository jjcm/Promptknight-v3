"""Re-test the EXACT archived TRELLIS.2 meshes on both rig builders, on Sabin.

Only copy the original sculpt inputs into disposable directories. The published
skin, its samples and all footage are left intact. Run with the sculpt Python.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


def read(path):
    return json.loads(path.read_text())


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def replay(archive,before,after,surface,report):
    rows=[]
    for folder in archive:
        spec=read(folder/'spec.json')
        key=spec['id']
        assert spec['rig']=='quadruped' and key.isalnum()
        actor=folder/'Art/Local'/key
        seed=read(actor.with_suffix('.json'))['seed']
        job=after.parent/'jobs'/key
        assert seed==read(job/f'build-{len(rows)}.json')['seed']
        stages={}
        for rev,version in [('original',before),('replay',after)]:
            code=version/'Tools/Forge'
            with tempfile.TemporaryDirectory() as dest:
                work=Path(dest)
                shutil.copytree(folder/'Art',work/'Art')
                shutil.copyfile(folder/'spec.json',work/'spec.json')
                bind=Path('Binds/Local')/key
                def launch(python,script,*args):
                    env=dict(os.environ,PYTHONPATH=str(code),PYTHONDONTWRITEBYTECODE='1')
                    return subprocess.run([python,code/(script+'.py'),*args],cwd=work,env=env,
                                          stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
                start=time.monotonic()
                r=launch(sys.executable,'anatomy','Local/'+key)
                if rev=='original':
                    msg='Four separate lower legs could not be resolved'
                    assert r.returncode and msg in r.stdout, r.stdout[-512:]
                    stages[rev]=dict(accepted=False,reason=msg)
                    continue
                assert not r.returncode,r.stdout[-512:]
                launch(surface,'undercoat',bind,'--auto').check_returncode()
                if not (work/bind/'felt.npy').exists():launch(surface,'stitch','--bind',bind).check_returncode()
                launch(sys.executable,'fitcheck',key).check_returncode()
                elapsed=time.monotonic()-start
                study=read(work/bind/'fitcheck.json')
                assert study['accepted'] and all(study['checks'].values()) and study['key']==key
                study['elapsed_s']=round(elapsed,3)
                study['bones']=len(read(work/bind/'rig.json')['names'])
                study['surface_sha256']=digest(work/bind/'surface.npz')
                stages[rev]=study
                shutil.copyfile(work/bind/'landmarks.jpg',report.with_name(f'{report.stem}.{len(rows)+1}.jpg'))
        rows.append(dict(seed=seed,source_sha256=digest(actor.with_suffix('.glb')),**stages))
        print('Replay',len(rows),stages['replay']['bones'],'bones',stages['replay']['elapsed_s'],'seconds')
    assert len(set(row['source_sha256'] for row in rows))==len(rows)
    report.write_text(json.dumps(dict(actor=key,original=before.name,release=after.name,rows=rows,
        note='Timing begins with an existing 3D asset on disk and ends at the last rig test. Video and training are not included.'),
        allow_nan=False,indent=2)+'\n')


if __name__=='__main__':
    arg=argparse.ArgumentParser(description=__doc__)
    arg.add_argument('archive',type=Path,nargs='+')
    for name in ['before','after','surface','report']:
        arg.add_argument('--'+name,type=lambda p:Path(p).absolute(),required=True)
    replay(**vars(arg.parse_args()))
