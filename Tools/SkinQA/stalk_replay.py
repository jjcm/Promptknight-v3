"""Replay the four private mushroom sculpts on CPU with the original fit tests."""
import argparse
from contextlib import redirect_stdout,chdir
import fcntl
import json
import os
from pathlib import Path
import re
import sys
import tempfile
import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]
import anatomy,fitcheck,pose,refit,stitch,study,tufts
from production_checkpoint import digest


def pupils(actor):
    # This one text-only synthetic design has dark pupils on white or red.
    # Measure their head influence on the surface before any expression work.
    mesh=actor.surface()
    u,v=np.clip(mesh['uv'].T,0,1)
    tex=mesh['tex']
    rgb=tex[np.rint(v*(len(tex)-1)).astype(int),np.rint(u*(tex.shape[1]-1)).astype(int)]
    x,y,z=mesh['v'].T/actor.h
    dark=(rgb.max(1)<53)&(x>.035)&(z>.455)&(np.abs(y)>.024)&(np.abs(y)<.145)
    share=(mesh['weights']*(mesh['joints']==actor.index['head'])).sum(1)
    if min(np.sum(dark&(y>0)),np.sum(dark&(y<0)))<10:
        raise ValueError('Missing the two marked eye regions')
    return round(float(np.quantile(share[dark],.05)),4)


def fit(spec,model,dest):
    anatomy.prepare(spec.copy(),model,dest)
    raw=pose.Actor(dest).surface()
    tufts.apply(pose.Actor(dest),dest,0.)
    if not (dest/'felt.npy').is_file():
        stitch.stitch(pose.Actor(dest),dest)
    fitcheck.probe(model.stem,dest)
    actor=pose.Actor(dest)
    measured=refit.summarize(dest)
    measured.update(stalk='stalk' in actor.aux.get('collar',{}),pupil_head_p05=pupils(actor))
    if measured['accepted']:
        measured.update(refit.holds(actor,dest/'holds.jpg'))
    return raw,measured


def replay(root):
    req=dict(study.request(study.cases()['mushroom']),rig='auto')
    slot=root/'cases'/'mushroom'
    if (slot.resolve(strict=True)!=slot or (slot/'reference.jpg').exists()
            or refit.load(slot/'request.json')!=req):
        raise ValueError('Use the original text-only mushroom study')
    spec=refit.load(slot/'spec.json')
    if spec['rig']!='biped' or spec['original']!=req['prompt']:
        raise ValueError('Unexpected cast')
    results=[]
    with (slot/'study.lock').open('rb') as guard:
        fcntl.flock(guard,fcntl.LOCK_NB|fcntl.LOCK_SH)
        for i in range(4):
            job=refit.load(slot/f'build-{i}.json')
            if job['name']!=req['id'] or not re.fullmatch('[0-9a-f]{16}',job['id']):
                raise ValueError('Unexpected sculpt')
            base=Path.home()/'demoBuild/sabin-assets'/job['id']
            model=base/'result/Bake'/(req['id']+'.glb')
            plate=slot/'Concepts'/f"{job['concept']['choice']}.png"
            if (model.resolve(strict=True)!=model or refit.load(base/'job.json')!=job
                    or job['inputs']['source.png']!=digest(plate)
                    or digest(base/'source.png')!=digest(plate)):
                raise ValueError('Changed asset receipt')
            with tempfile.TemporaryDirectory(dir=root) as tmp,chdir(tmp),redirect_stdout(sys.stderr):
                source=slot/'Attempts'/str(i+1) if i<3 else slot
                old=source/'Binds/Local'/req['id']
                if (refit.load(source/'request.json')!=req or refit.load(source/'spec.json')!=spec
                        or digest(source/'Art/Local'/model.name)!=digest(model)):
                    raise ValueError('Changed fitting source')
                previous=pose.Actor(old)
                a=previous.surface()
                before=refit.summarize(old)
                before.update(stalk=False,pupil_head_p05=pupils(previous))
                b,after=fit(spec,model,Path('after'))
                if (not np.array_equal(a['f'][:len(b['f'])],b['f'])
                        or not np.allclose(a['v'][:len(b['v'])],b['v'],atol=.0004,rtol=0)):
                    raise ValueError('The sculpt changed')
                if before['accepted'] or after['accepted']!=(i!=2) or after['stalk']!=after['accepted']:
                    raise ValueError('Unexpected fit result')
                if after['accepted']:
                    if (after['head_min_cm']<0 or after['palm_max_cm']>.025 or after['contacts']!=10
                            or after['pupil_head_p05']<.9 or after['p999']>=before['p999']):
                        raise ValueError('Check the face, palms and strain')
                elif before!=after:raise ValueError('The rejected control changed')
                results.append(dict(before=before,after=after))
    return dict(sculpts=len(results),passed=sum(c['after']['accepted'] for c in results),new_films=0,
                paired_probes=len(results)*8,results=results)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    args=parser.parse_args()
    os.umask(0o077)
    study.offline()
    print(json.dumps(replay(args.root.resolve(strict=True)),indent=2,allow_nan=False))
