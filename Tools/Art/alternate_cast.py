"""Film an archived TRELLIS.2 candidate on Sabin with no writes to the live job.
Same sculpt receipt, fresh fit, fresh joint training, fresh video and motion.
Studio-only, one output directory per attempt. Use the normal production lock.
"""
from pathlib import Path
import argparse
import os
import re
import sys


def replay(release,key,number,label,expected,graft=False,fit_only=False):
    if not re.fullmatch(r'[a-z0-9_]{1,36}',label):raise ValueError('Unsafe study name')
    root=release.parent
    base=root/'jobs'/key
    if not re.fullmatch('p[a-f0-9]{32}',key) or not base.is_dir():raise ValueError('Bad actor')
    stage=root/'studies'/'reshoots'/label
    stage.mkdir(mode=0o700,parents=True,exist_ok=False)
    os.chdir(stage)
    sys.path.insert(0,str(release/'Tools/Forge'))
    import courier,produce
    assert courier.WORK.resolve()==(root/'jobs').resolve()
    request=courier.spec(courier.read(base/'request.json'))
    rig=courier.read(base/'spec.json')['rig']
    assert request['id']==key and rig in ('biped','quadruped','radial','crawler','ray','serpent','hover')
    assert not graft or rig in ('radial','crawler')
    src=base/f'build-{number}.json'
    receipt=courier.read(src)
    assert re.fullmatch(r'[a-f0-9]{16}',receipt['id'])
    original=Path.home()/'demoBuild/sabin-assets'/receipt['id']
    names=produce.validate_sculpt(original,key)
    mesh=next(original/'result'/item for item in names if item.endswith('.glb'))
    assert produce.sha(mesh)==expected
    for name in ('request.json','spec.json','choices.json','caption.json',src.name):
        if (base/name).is_file():produce.copy(base/name,stage/name)
    for glob in ('Concepts/*.png','Concepts/*.txt','Plates/*.png'):
        for p in base.glob(glob):produce.copy(p,stage/p.relative_to(base))
    courier.save(stage/'studio-choice.json',dict(attempt=number,source=receipt['id'],
        mirror_legs=graft and rig=='crawler',graft_rear=graft and rig=='radial'))
    class Candidate(produce.Production):
        def sculpt(self,index,seed,attempt):
            if attempt!=number:raise RuntimeError('The selected sculpt failed. Refusing a different character.')
            return super().sculpt(index,seed,attempt)
    job=Candidate(request)
    if fit_only:
        os.environ['CUDA_VISIBLE_DEVICES']=''
        job.design()
        job.model()
        assert courier.read(Path('binding.json'))['mesh_sha256']==expected
        print('Verified independent fit for',label,expected)
        return
    job.run()
    assert courier.read(Path('binding.json'))['mesh_sha256']==expected
    assert courier.read(Path('state.json'))['stage']=='ready'
    print('Verified independent motion and export for',label,expected)


if __name__=='__main__':
    os.umask(0o077)
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('release',type=Path)
    p.add_argument('key')
    p.add_argument('number',type=int,choices=(0,1))
    p.add_argument('label')
    p.add_argument('expected')
    p.add_argument('--graft',action='store_true')
    p.add_argument('--fit-only',action='store_true')
    a=p.parse_args()
    replay(a.release.resolve(),a.key,a.number,a.label,a.expected,a.graft,a.fit_only)
