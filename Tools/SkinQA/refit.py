"""Compare the same private biped sculpts before and after a binding change."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile

import numpy as np
HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]
import anatomy
import clearance
import fitcheck
import grip
import palmfit
import pose
import studio
import study


def load(path):
    return json.loads(path.read_bytes())


def summarize(path):
    report=load(path/'fitcheck.json')
    tests=report['tests']
    if len(tests)!=8:raise ValueError('Expected the same eight fit trials')
    return dict(accepted=report['accepted'],**{
        key:round(max(t[key] for t in tests),4) for key in ('p99','p999','crack_cm','max')})


def holds(a,path):
    """Sample the actual calibrated grip for each gun. Independent of film quality."""
    import cv2
    a.shape_grip=True
    distances=[]
    margins=[]
    hands=[]
    for i in range(5):
        p=pose.sample(a,.3,g=i,aim=.9)
        grip.human(p,i,p.weapon.copy(),p.weaponR.copy(),p.weaponS,aiming=True)
        margins.append(clearance.gap(p,i,p.weapon,p.weaponR,p.weaponS))
        for hand,letter in enumerate(('R','L')):
            contact=palmfit.glove(a,i,hand,p.weaponS)[0]
            distances.append(np.linalg.norm(p.at('palm'+letter)-p.weapon-p.weaponR@contact))
        hands.append(studio.sheet(a.deform(p),[(0,0),(52,3),(-65,3)],230))
    if not cv2.imwrite(str(path),np.vstack(hands)[:,:,::-1]):raise OSError('Could not save poses')
    return dict(contacts=len(distances),palm_max_cm=round(float(max(distances)),5),
                head_min_cm=round(float(min(margins)),3))


def trial(folder,expected,output):
    data=load(folder/'request.json')
    if any(data.get(k)!=v for k,v in study.request(study.cases()[expected]).items()):
        raise ValueError('Only the specified synthetic prompt can be compared')
    key=data['id']
    old=folder/'Binds/Local'/key
    actual=folder/'Art/Local'/(key+'.glb')
    base=pose.Actor(old)
    if base.kind!='biped':raise ValueError('Use a biped study')
    out=study.private(output)
    with tempfile.TemporaryDirectory(dir=out) as scratch:
        target=Path(scratch)
        import tufts,stitch
        anatomy.prepare(base.spec.copy(),actual,target)
        raw=pose.Actor(target).surface()
        tufts.apply(pose.Actor(target),target,0.)
        if not (target/'felt.npy').is_file():
            stitch.stitch(pose.Actor(target),target)
        fitcheck.probe(key,target)
        actor=pose.Actor(target)
        prev=base.surface()
        surface=actor.surface()
        # Stitching can add different patch triangles for different
        # weights. Require both repairs to preserve the original indexed
        # surface exactly and show their respective patch sizes.
        for repaired in (prev,surface):
            if (not np.array_equal(raw['f'],repaired['f'][:len(raw['f'])]) or
                    not np.allclose(raw['v'],repaired['v'][:len(raw['v'])],atol=.0004,rtol=0)):
                raise ValueError('Rest mesh changed between fits')
        before=summarize(old)
        after=summarize(target)
        before['patch_vertices']=len(prev['v'])-len(raw['v'])
        after['patch_vertices']=len(surface['v'])-len(raw['v'])
        if [r['trial'] for r in load(old/'fitcheck.json')['tests']]!=[
                r['trial'] for r in load(target/'fitcheck.json')['tests']]:
            raise ValueError('Pose trials for the original differ')
        after.update(holds(actor,out/'holds.jpg'))
        return dict(sha256=hashlib.sha256(actual.read_bytes()).hexdigest(),vertices=len(raw['v']),
                    before=before,after=after)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('sculpts',nargs='+',metavar='CASE:DIRECTORY')
    args=parser.parse_args()
    os.umask(0o077)
    root=study.private(args.root.resolve(strict=True))
    out=study.private(root/'Refit')
    result={}
    for name in args.sculpts:
        label,suffix=name.split(':',1)
        folder=(root/suffix).resolve(strict=True)
        if root not in folder.parents:raise ValueError('Keep the study in its private directory')
        results=result.setdefault(label,[])
        data=trial(folder,label,out/(label+str(len(results)+1)))
        results.append(data)
        print(label,len(results),data['after'],flush=True)
    (out/'refit.json').write_text(json.dumps(result,indent=2,allow_nan=False)+'\n')
    for sculpts in result.values():
        for row in sculpts:
            current=row['after']
            if (not current['accepted'] or current['head_min_cm']<0
                    or current['palm_max_cm']>.025 or current['contacts']!=10):
                raise ValueError('A binding still needs attention. Inspect Refit and its pose sheets.')


if __name__=='__main__':main()
