"""Check static camera contacts on synthetic biped rigs before any film.

These are distinct rest skeletons, often variations of one design. The
other two holds are probes and are never submitted as extra camera jobs.
"""
import argparse
from collections import Counter
from contextlib import redirect_stdout
import hashlib
import io
import json
from pathlib import Path
import shutil
import sys
import tempfile

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]
import clearance,fitcheck,grip,palmfit,phalanges,pose,rear_grip,study
from timing import Motion

PROBES=((.73,0.,0.,.03),(.2,0.,-.22,.77),(.95,.75,.27,1.1))


def variants(folders):
    fixtures={study.request(c)['id']:k for k,c in study.cases().items()}
    seen=set()
    for folder in folders:
        for p in sorted(folder.rglob('rig.json')):
            mesh=p.parent/'surface.npz'
            if not mesh.is_file() or mesh.is_symlink() or p.is_symlink():continue
            body=json.loads(p.read_bytes())
            spec=body.get('spec',{})
            if spec.get('rig')!='biped' or spec.get('id') not in fixtures:continue
            code=hashlib.sha256(np.asarray(body['rest'],float).round(4).astype('<f8').tobytes()).digest()
            if code in seen:continue
            seen.add(code)
            yield fixtures[spec['id']],pose.Actor(p.parent)


def passes_preflight(folder):
    """Classify the stored weights before any correction, without writing to them."""
    with tempfile.TemporaryDirectory() as tmp,redirect_stdout(io.StringIO()):
        here=Path(tmp)
        for f in ('rig.json','surface.npz'):shutil.copyfile(folder/f,here/f)
        return fitcheck.probe('study',here) and fitcheck.probe('study',here,phase=.109)


def contact(a,row,g):
    """Nearest signed distance on each posed and articulated hand, in cm."""
    m=a.deform(row)
    if a.aux.get('handFans'):phalanges.reference(a,row,m)
    out=[]
    for k in range(2):
        selection,_=palmfit.samples(a,k)
        relative=(m['v'][selection]-row.weapon)@row.weaponR/row.weaponS
        distance=palmfit.articulate(g,relative[None],np.zeros((1,2)))[0]*row.weaponS
        out.append(float(distance.min()))
    return out


def one(a,g,parameters):
    aim,kick,pitch,t=parameters
    a.shape_grip=False
    p=pose.sample(a,t,g=g,aim=aim,kick=kick,pitch=pitch)
    a.shape_grip=True
    grip.human(p,g,p.weapon,p.weaponR,p.weaponS,aiming=True)
    def measure(row):
        errors=[]
        for n,side in enumerate('RL'):
            seat,_=palmfit.glove(a,g,n,row.weaponS)
            errors.append(float(np.linalg.norm(row.weapon+row.weaponR@seat-row.at('palm'+side))))
        return errors+[clearance.gap(row,g,row.weapon,row.weaponR,row.weaponS)]+contact(a,row,g)
    before=measure(p)
    position=p.p.copy()
    rotation=p.r.copy()
    revised=rear_grip.reference(p,g)
    if not np.array_equal(p.p,position) or not np.array_equal(p.r,rotation):
        raise ValueError('Mutated camera input')
    after=measure(revised) if revised is not p else before
    if revised is not p:
        for new,old in zip(after[3:],before[3:]):
            if new>max(1.5,old)+1.e-4 or new<min(-4.,old)-1.e-4:
                raise ValueError('New hand surface miss')
        def sleeve(q):
            return rear_grip.sleeve_clearance(Motion(a,'reference',[q],1./30.,False,{},gun=g))
        if not sleeve(revised)>=min(sleeve(p),0.)-.01:raise ValueError('New sleeve collision')
        if before[0]<=1. and before[2]>=0.:raise ValueError('Edited an unaffected hold')
        for x,y in ((p.weapon,revised.weapon),(p.weaponR,revised.weaponR),
                    (p.weaponS,revised.weaponS),(p.at('palmL'),revised.at('palmL')),
                    (p.rot('palmR'),revised.rot('palmR'))):
            np.testing.assert_array_equal(x,y)
        actual=revised.p.copy()
        revised.fk()
        np.testing.assert_allclose(actual,revised.p,atol=1.e-5,rtol=0.)
    row=np.array([before,after],float)
    if not np.isfinite(row).all():raise ValueError('Missing measurements')
    return row,revised is not p


def summarize(data):
    gap=data[:,0]
    front=data[:,1]
    face=data[:,2]
    hands=data[:,3:]
    return dict(hand_samples=int(hands.size),hand_loose_over_1_5_cm=int(np.sum(hands>1.5)),
                hand_deeper_than_4_cm=int(np.sum(hands< -4.)),hand_min_cm=round(float(hands.min()),4),
                hand_max_cm=round(float(hands.max()),4),
                trigger_over_1_cm=int(np.sum(gap>1.)),trigger_peak_cm=round(float(gap.max()),4),
                support_peak_cm=round(float(front.max()),4),face_inside=int(np.sum(face<0.)),
                face_min_cm=round(float(face.min()),4))


def replay(folders):
    actors=Counter()
    rows=[[],[]]
    clean=[]
    changed=[0,0]
    for family,a in variants(folders):
        actors[family]+=1
        eligible=passes_preflight(a.folder)
        for nr,hold in enumerate(PROBES):
            bucket=int(nr!=0)
            for g in range(5):
                measurements,edited=one(a,g,hold)
                rows[bucket].append(measurements)
                if eligible:clean.append(measurements)
                changed[bucket]+=int(edited)
    if not actors:raise ValueError('No synthetic biped fixtures')
    report=dict(version=1,scope='Static fitted camera poses. Synthetic rest skeleton variants, not player requests or motion success rates.',
                variants=sum(actors.values()),designs=dict(sorted(actors.items())))
    for i,key in enumerate(('reference','other_poses')):
        old,new=np.stack(rows[i]).transpose(1,0,2)
        report[key]=dict(count=len(old),edited=changed[i],before=summarize(old),after=summarize(new))
    if clean:
        old,new=np.stack(clean).transpose(1,0,2)
        report['passing_both_preflight_phases']=dict(variants=len(clean)//(5*len(PROBES)),count=len(clean),
                                                     before=summarize(old),after=summarize(new))
    return report


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('roots',type=Path,nargs='+',help='Synthetic studio study directories, in fixture order')
    print(json.dumps(replay(parser.parse_args().roots),indent=2))
