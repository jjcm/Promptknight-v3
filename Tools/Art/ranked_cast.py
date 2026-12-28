"""Re-evaluate a prompt's immutable ranked TRELLIS.2 candidates on Sabin.

Use only inputs and verified sculpts from the original job. The staged
release chooses the order by default. --compare-attempt isolates a single
candidate for a controlled comparison, recording the override in both
manifests. Every fit, camera take and motion solve runs again. A missing
sculpt stops the experiment.
"""
import argparse
import os
from pathlib import Path
import re
import sys


def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('release',type=Path)
    parser.add_argument('actor')
    parser.add_argument('study')
    parser.add_argument('--fit-only',action='store_true')
    parser.add_argument('--compare-attempt',type=int,choices=range(4))
    args=parser.parse_args()
    if not re.fullmatch(r'p[0-9a-f]{32}',args.actor) or not re.fullmatch(r'[a-z0-9_]{1,36}',args.study):
        parser.error('Invalid actor or study name')
    release=args.release.resolve(strict=True)
    root=release.parent
    source=root/'jobs'/args.actor
    if not source.is_dir() or source.is_symlink():raise ValueError('Missing production archive')
    work=root/'studies'/'reshoots'/args.study
    work.mkdir(exist_ok=False,mode=0o700,parents=True)
    sys.path.insert(0,str(release/'Tools/Forge'))
    os.chdir(work)
    import courier,produce,refit_study
    if courier.WORK.resolve()!=source.parent:raise ValueError('Wrong release')
    req=courier.spec(courier.read(source/'request.json'))
    if req['id']!=args.actor:raise ValueError('Different production request')
    for name in ('request.json','spec.json','choices.json'):
        produce.copy(source/name,Path(name))
    for pattern in ('Concepts/*.png','Concepts/*.txt','Plates/*.png','Plates/*.json'):
        for p in source.glob(pattern):produce.copy(p,p.relative_to(source))
    job=produce.Production(req)
    if args.compare_attempt is not None:
        courier.save(Path('studio-choice.json'),dict(attempt=args.compare_attempt))
    calls=[]
    original=refit_study.from_source(job,source,calls)
    def take(index,seed,attempt):
        if args.compare_attempt is not None and attempt!=args.compare_attempt:
            raise ValueError('Comparison candidate failed acceptance')
        result=original(index,seed,attempt)
        name='build-'+str(attempt)+'.json'
        produce.copy(source/name,Path(name))
        courier.save(Path('ranked.json'),dict(actor=args.actor,revision=produce.REVISION,
            compare_attempt=args.compare_attempt,original_order=courier.read(Path('choices.json'))['order'],calls=calls))
        return result
    job.sculpt=take
    if args.fit_only:
        os.environ['CUDA_VISIBLE_DEVICES']=''
        job.design()
        job.model()
    else:
        job.run()
        if courier.read(Path('state.json'))['stage']!='ready':raise ValueError('Missing export')
    result=courier.read(Path('binding.json'))
    assert result['verified'] and result['attempt']==calls[-1]['attempt']
    print(args.study,result['mesh_sha256'],len(calls),'checked')


if __name__=='__main__':main()
