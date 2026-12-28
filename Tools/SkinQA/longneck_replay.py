"""Replay the selected long-neck bind on a private synthetic subject, without filming."""
import argparse
import hashlib
import os
from pathlib import Path
import sys

import numpy as np
HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]
import study
import anatomy,faceview,fitcheck,pose
from production_checkpoint import write
from repairs import verified,read


def survey(a,folder,source_count):
    faceview.look(a,folder)
    m=a.surface()
    x,y,z=(m['v'][:source_count]/a.h).T
    # Anatomical control regions on this saved subject, independent of
    # the fitted joint locations. Include both tips of the horns.
    groups=dict(skull=((z>.861)&(np.abs(y)<.06),'head'),nose=((x>.410)&(z>.825),'head'),
                neck=((z>.685)&(z<.764),'neck'),horns=((z>.969),'head'),
                outer_left=((y<-.09)&(z>.898),'earL'),outer_right=((y>.09)&(z>.898),'earR'))
    weights={}
    for key,(mask,bone) in groups.items():
        ids=np.flatnonzero(mask)
        values=np.sum(m['weights'][ids]*(m['joints'][ids]==a.index[bone]),axis=1)
        if len(values)<50:raise ValueError('Different landmark geometry')
        weights[key]=dict(samples=len(values),mean=round(float(values.mean()),5))
    camera=read(folder/'portrait.json')
    # Verify that both eye strips actually project into the face pass.
    mask=(z>.884)&(z<.922)&(x>.35)&(x<.389)&(np.abs(y)>.03)
    pixels=(m['v'][:source_count][mask]-camera['mid'])@np.array(camera['axes'])[:,:2]/camera['step']
    inside=(np.abs(pixels).max(1)<camera['size']*.5)
    if np.count_nonzero(mask)<180 or min(np.sum(y[mask]*sign>0) for sign in (1,-1))<62:
        raise ValueError('Eye region unavailable')
    tests=read(a.folder/'fitcheck.json')
    if not tests['accepted'] or len(tests['tests'])!=8:raise ValueError('Missing geometry tests')
    return dict(weights=weights,head_height=round(float(a.at('head')[2]/a.h),5),
        stitch_vertices=len(m['v'])-source_count,
        eye_samples=len(inside),in_frame=round(float(inside.mean()),5),poses=len(tests['tests']),
        worst_crack_cm=round(max(r['crack_cm'] for r in tests['tests']),6))


def compare(source,destination):
    study.offline()
    import stitch
    source=study.private(source.resolve(strict=True))
    dest=study.private(destination.resolve())
    request,receipt=verified(source,'giraffe')
    key=request['id']
    bind=source/'Binds/Local'/key
    original=pose.Actor(bind)
    mesh=source/'Art/Local'/(key+'.glb')
    if (original.kind!='quadruped' or original.aux.get('long_neck') or
            hashlib.sha256(mesh.read_bytes()).hexdigest()!=receipt['mesh_sha256'] or
            hashlib.sha256((bind/'surface.npz').read_bytes()).hexdigest()!=receipt['bind_sha256']):
        raise ValueError('Wrong study mesh or binding')
    path=dest/'new'
    if path.exists():raise ValueError('Use an empty destination')
    anatomy.prepare(original.spec,mesh,path)
    raw=pose.Actor(path)
    v,f=[raw.surface()[name] for name in ('v','f')]
    stitch.stitch(raw,path)
    fitcheck.probe(key,path)
    revised=pose.Actor(path)
    # Seam repair can add different UV patch vertices after a change of
    # skin weights. Compare identical original vertex and triangle indices.
    for actor in (original,revised):
        if (actor.names!=raw.names or not np.array_equal(actor.parent,raw.parent) or
                not np.allclose(actor.surface()['v'][:len(v)],v,atol=.0004,rtol=0.) or
                not np.array_equal(actor.surface()['f'][:len(f)],f)):
            raise ValueError('Different surface, skeleton or hierarchy')
    before=survey(original,dest/'old',len(v))
    after=survey(revised,path,len(v))
    if (before['in_frame']>.025 or after['in_frame']<.995 or
            min(q['mean'] for q in after['weights'].values())<.87):
        raise ValueError('Unstable feature weights or eye framing')
    write(dest/'comparison.json',dict(bones=len(revised.names),vertices=len(v),
        triangles=len(f),before=before,after=after,new_films=0))


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('source',type=Path)
    ap.add_argument('destination',type=Path)
    args=ap.parse_args()
    os.umask(0o077)
    compare(args.source,args.destination)
