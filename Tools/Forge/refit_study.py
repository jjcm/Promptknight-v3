"""CPU-only replay of a staged candidate order against immutable TRELLIS sculpts.

Run under Sabin's TRELLIS interpreter from a staged Tools/Forge tree. The
study gets a private folder. No requests, archives or live jobs are edited.
Missing or mismatched artwork ends a replay instead of launching a model.
"""
import argparse
from contextlib import chdir
from pathlib import Path
import os
import re
import shutil
import time
import traceback

import numpy as np
import courier
import produce
from courier import read,save


def from_source(job,origin,calls):
    def archived(index,seed,attempt):
        record=origin/f'build-{attempt}.json'
        if not record.is_file():raise ValueError('Archived candidate unavailable')
        policy=read(record)
        if (policy['name']!=job.key or policy['seed']!=seed or
            not re.fullmatch('[0-9a-f]{16}',policy['id'])):
            raise ValueError('Archived source or seed changed')
        where=Path.home()/'demoBuild/sabin-assets'/policy['id']
        names=produce.validate_sculpt(where,job.key)
        if policy['inputs']['source.png']!=produce.sha(origin/f'Concepts/{index}.png'):
            raise ValueError('Plate no longer matches')
        calls.append(dict(index=index,seed=seed,attempt=attempt,
                          repair=job.spec.get('mirror_legs',job.spec.get('graft_rear',False))))
        return where,names
    return archived


def compare(path,original):
    if not original.is_file():return {}
    with np.load(path,allow_pickle=False) as left, np.load(original,allow_pickle=False) as right:
        return {key:bool(key in right and np.array_equal(left[key],right[key])) for key in left
                if key in {'v','n','uv','f','weights','joints','indices','tan'}}


def before(kind):
    """Keep all rig and silhouette tests identical, change only attempt order."""
    if kind=='crawler':return [(i,repair) for repair in (False,True) for i in range(4)]
    if kind=='radial':return produce.fitting_order(kind)
    raise ValueError(kind)


def replay(label,origin,control=False):
    for name in ['spec.json','choices.json','request.json']:
        shutil.copyfile(origin/name,name)
    req=courier.spec(read(Path('request.json')))
    if req['id']!=origin.name or req['id']!=label:raise ValueError('Wrong character')
    job=produce.Production(req)
    job.design()
    if job.kind not in {'radial','crawler'}:raise ValueError('No paired contacts to replay')
    old=read(origin/'binding.json')
    calls=[]
    job.sculpt=from_source(job,origin,calls)
    start=time.monotonic()
    job.model(order=before if control else produce.fitting_order)
    elapsed=round(time.monotonic()-start,4)
    bound=read(Path('binding.json'))
    checks=read(job.bind/'fitcheck.json')
    if not checks['accepted']:raise ValueError('Fitting checks failed')
    raw=origin/job.bind/'surface.npz'
    exact=compare(job.bind/'surface.npz',raw)
    timeline=read(origin/'timeline.json')
    mesh=[i for i,t in enumerate(timeline) if t['stage']=='mesh']
    runs=[]
    for i in mesh:
        for t in timeline[i+1:]:
            if t['stage'] in ('rig','mesh'):
                runs.append(round(t['at']-timeline[i]['at'],4))
                break
    return dict(actor=label,rig=job.kind,title=job.name,revision=produce.REVISION,
                order='control' if control else 'candidate',mesh=bound['mesh_sha256'],
                bind=bound['bind_sha256'],portrait=produce.sha(Path('preview.png')),
                calls=calls,elapsed=elapsed,archived_sculpts=len(list(origin.glob('build-*.json'))),
                archived_mesh_seconds=runs,archived_choice=old['attempt'],chosen=bound['attempt'],
                same_source=old.get('mesh_sha256')==bound['mesh_sha256'],same_bind=old.get('bind_sha256')==bound['bind_sha256'],
                exact=exact,repair=bound['shape_repair'],checked=len(checks['tests']),
                strain_p99=max(t['p99'] for t in checks['tests']),crack_cm=max(t['crack_cm'] for t in checks['tests']),
                same_portrait=produce.sha(Path('preview.png'))==produce.sha(origin/'preview.png'))


def main():
    os.umask(0o077)
    os.environ['CUDA_VISIBLE_DEVICES']=''
    cli=argparse.ArgumentParser()
    cli.add_argument('name')
    cli.add_argument('--control',action='store_true',help='Try every original before repairing a crawler')
    cli.add_argument('keys',nargs='+')
    args=cli.parse_args()
    if not re.fullmatch('[a-z0-9]{1,32}',args.name):raise ValueError('Study name')
    root=produce.ROOT.parent/'studies'/args.name
    root.mkdir(exist_ok=False,parents=True)
    for k in args.keys:
        source=courier.WORK/courier.validate(dict(id=k))
        folder=root/k
        folder.mkdir()
        with chdir(folder):
            try:
                info=replay(k,source,args.control)
            except Exception as error:
                traceback.print_exc()
                info=dict(actor=k,order='control' if args.control else 'candidate',rejected=type(error).__name__,reason=str(error)[:140])
            save(Path('result.json'),info)
            print('Result',k,info.get('title'),len(info.get('calls',[])),info.get('same_bind'),
                  info.get('elapsed'),info.get('reason'),flush=True)


if __name__=='__main__':
    main()
