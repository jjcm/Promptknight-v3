"""Check one synthetic helmet from its fitted source through the packaged performance."""
import argparse
import hashlib
import json
from pathlib import Path
import sys
from types import SimpleNamespace

import cv2
import numpy as np
import trimesh

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge'),str(HERE.parent/'Art')]
from beats import unpack
from night_bundle import bundle
from repairs import read,verified
import eye_visibility,pose,visor


def check(path, expected):
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest()!=expected:
        raise ValueError('Source changed since the synthetic fit')


def run(root,before='penguin',after='penguinvisor'):
    before,after=root/'cases'/before,root/'cases'/after
    _,first=verified(before,'penguin')
    spec,second=verified(after,'penguin')
    key=first['id']
    if (first['mesh_sha256']!=second['mesh_sha256'] or first['index']!=second['index'] or
            first['seed']!=second['seed'] or not visor.eligible(spec,False) or
            read(before/'visual-hold.json')['issue']!='missing_eyes' or
            read(before/'Expressions'/key/'socket.json')['enabled']):
        raise ValueError('Use the same sculpt and original rejected helmet')
    source=root/(before.name+'-fitted')
    fitted=root/(after.name+'-fitted')
    original=source/'Binds/Local'/key
    repaired=fitted/'Binds/Local'/key
    glb=source/'Art/Local'/(key+'.glb')
    check(glb,first['mesh_sha256'])
    check(fitted/'Art/Local'/(key+'.glb'),first['mesh_sha256'])
    check(original/'surface.npz',first['bind_sha256'])
    check(repaired/'surface.npz',second['bind_sha256'])
    concept=before/'Concepts'/(str(first['index'])+'.png')
    check(after/'Concepts'/concept.name,hashlib.sha256(concept.read_bytes()).hexdigest())
    actor=pose.Actor(original)
    source_mesh=trimesh.load_scene(glb,process=False).to_geometry()
    raw=np.asarray(source_mesh.visual.material.baseColorTexture)
    pic=cv2.cvtColor(cv2.imread(str(concept),cv2.IMREAD_UNCHANGED),cv2.COLOR_BGRA2RGBA)
    info=visor.inspect_image(pic,actor.h)
    with np.load(original/'outer.npz',allow_pickle=False) as src:
        shell=visor.measure(dict(src),raw[:,:,3],actor.h,info)
    surface=actor.surface()
    if not shell or visor.see_both(surface,info,shell):
        raise ValueError('Did not reproduce the fitted occlusion')
    if not read(repaired/'fitcheck.json')['accepted']:
        raise ValueError('Repair failed deformation tests')
    repair=read(repaired/'visor.json')
    package=after/'Export'/(key+'.pns')
    source=read(package.with_suffix('.sources.json'))
    check(package,source['bundle_sha256'])
    if not (read(package.with_suffix('.quality.json'))['passed'] and set(source['face']['cameras'])=={'blink','glance'}):
        raise ValueError('Missing movement or gaze reports')
    rec={}
    who,_,bones,tracks,*_=bundle(package,portrait=rec)
    if who!=key or len(tracks)!=51 or len(rec.get('eyes',[]))!=2:
        raise ValueError('Unexpected package')
    names,_,rest=zip(*bones)
    rest=np.asarray(rest)
    head=names.index('head')
    def samples():
        yield 'rest',0,rest,np.broadcast_to(np.eye(3),(len(rest),3,3))
        for name,take in sorted(tracks.items()):
            p,r,_=unpack(bones,take)
            n=len(take[-1])
            i=eye_visibility.sample_index(name,r[:n])
            for frame in sorted({0,i,n//2,n-1}):
                yield name,frame,p[frame],r[frame]
    actor=SimpleNamespace(at=lambda name:rest[head],kind=rec['kind'],aux={},spec={})
    depth=eye_visibility.playback(actor,rec['eyes'],rec['profile'],rec['surface'],rest,head,samples())
    selected={(p['track'],p['frame']):p for p in depth['checks']}
    checkpoints=read(package.with_suffix('.aperture.json'))['checks']
    if len({(p['track'],p['frame']) for p in checkpoints})!=5:
        raise ValueError('Expected five distinct export checks')
    for point in checkpoints:
        actual=selected[(point['track'],point['frame'])]
        for field in ('visible','separated'):
            np.testing.assert_allclose(actual[field],point[field],rtol=0,atol=.0001)
    eyes=[p['visible'] for p in selected.values()]
    gaps=[p['separated'] for p in selected.values()]
    if depth['hidden'] or depth['detached']:
        raise ValueError('Eye control invisible in the delivered rig')
    return dict(subject='penguin',sameDrawingAndMesh=True,originalEyeControls=False,
                verifiedOcclusion=True,sourceEyes=len(shell.sockets),
                originalTriangles=len(surface['f']),repair=repair,
                selectedFilms=read(after/'state.json')['films'],
                retakes=sum(read(q)['takes'] for q in after.glob('retakes*.json')),
                faceFilms=sorted(source['face']['cameras']),tracks=len(tracks),
                eyes=dict(samples=len(selected),minVisiblePerEye=np.min(eyes,axis=0).round(5).tolist(),
                          maxSeparatedPerEye=np.max(gaps,axis=0).round(5).tolist(),
                          belowHalfVisible=int(np.count_nonzero(np.asarray(eyes)<.5)),
                          matchesFiveExportViews=True))


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('root',type=Path)
    opt=ap.parse_args()
    print(json.dumps(run(opt.root),indent=2,allow_nan=False))
