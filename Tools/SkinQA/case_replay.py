"""Rebind the walking-appliance fixture without touching its archived mesh.

The 228 design poses are shared with hem_replay and bounded_replay. Report
another 384 poses separately, and check actual byte weights in every pose.
"""
from contextlib import redirect_stdout
from pathlib import Path
import argparse
import copy
import io
import json
import sys
import tempfile
import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
import reference_contacts as contacts
import bounded_replay,hem_replay
import anatomy,fitcheck,fit_receipt,influences,pose


def rebind(actor,target):
    m=actor.surface()
    working=dict(m,v=m['v'].astype(np.float64))
    rig=anatomy.Rig.__new__(anatomy.Rig)
    rig.spec=copy.deepcopy(actor.spec)
    rig.conversion=copy.deepcopy(actor.meta['conversion'])
    rig.layout(working)
    rig.weights(working)
    anatomy.fit_hands(rig,working,allow_mount=False)
    surface=dict(m,joints=working['joints'],weights=working['weights'],v=working['v'].astype('f'))
    anatomy.save(surface,rig,target)


def extra():
    rng=np.random.default_rng(3104817)
    for i in range(384):
        stance=i%8
        yield rng.random(),dict(speed=rng.uniform(.1,.65) if stance==0 else rng.uniform(.3,1.85),
            crouch=float(stance==0),direction=rng.uniform(-1.,1.),air=float(stance==1),
            g=int(rng.integers(-1,5)),kick=rng.uniform(.1,.94) if stance in (2,4) else 0.,
            reload=rng.uniform(.1,1.) if stance==3 else 0.,aim=rng.random(),pitch=rng.uniform(-.41,.41))


def read(a):
    a.surface()['weights'][:]=influences.quantize(a)/255.
    poses=list(hem_replay.exercise())+list(bounded_replay.challenges())
    other=list(extra())
    design=hem_replay.metrics(a,poses)
    fresh=hem_replay.metrics(a,other)
    h=contacts.summarize(np.array([contacts.one(a,g,p)[0][1] for g in range(5) for p in contacts.PROBES]))
    return dict(design_poses=len(poses),design=design,extra_poses=len(other),extra=fresh,
                weapons=5,holds_per_weapon=len(contacts.PROBES),hands=h)


def views(actor):
    import arsenal,grip,rear_grip,studio
    import cv2
    images=[]
    for g,yaw in ((-1,25),(3,7),(3,72),(3,173),(0,-41)):
        actor.shape_grip=False
        q=pose.sample(actor,.22,speed=.23 if g==3 else 1.38,g=g,aim=.73,pitch=0.)
        if g>=0:
            actor.shape_grip=True
            grip.human(q,g,q.weapon,q.weaponR,q.weaponS,aiming=True)
            q=rear_grip.reference(q,g)
        width,height=360,404
        scale=2
        camera=(width*scale,height*scale,studio.camera(yaw,7),actor.h*1.27/(width*scale),
                height*scale/2.,np.array([.101*actor.h,0,.487*actor.h]))
        buf=studio.project(actor.deform(q),*camera)
        for obj in arsenal.equip(q):studio.project(obj,*camera,buffer=buf)
        layer=buf[0]
        layer[layer[:,:,3]==0,:3]=[24,32,50]
        images.append(cv2.resize(layer[:,:,:3],(width,height),interpolation=cv2.INTER_AREA))
    return np.hstack(images)


def replay(folder,sheet=None):
    with tempfile.TemporaryDirectory() as tmp,redirect_stdout(io.StringIO()):
        root=Path(tmp)
        source=pose.Actor(folder)
        rebind(source,root)
        a=pose.Actor(root)
        with np.load(root/'surface.npz',allow_pickle=False) as m:
            original={k:m[k] for k in m if k not in ('joints','weights')}
        if fitcheck.probe(a.key,root):raise ValueError('Expected a rejected first assignment')
        before=read(a)
        if not fitcheck.initial(a.key,root):raise ValueError('Rejected on retry')
        note=fit_receipt.entry(root/'fitcheck.json')
        if note!=dict(issues=['stretch'],methods=['case_sleeves'],result='accepted',remaining=[]):
            raise ValueError('Unexpected recovery')
        with np.load(root/'surface.npz',allow_pickle=False) as m:
            if set(original)|{'joints','weights'}!=set(m.files):raise ValueError('Changed fields')
            for k,v in original.items():np.testing.assert_array_equal(m[k],v)
        b=pose.Actor(root)
        if b.names!=a.names or not np.array_equal(a.parent,b.parent):raise ValueError('Changed hierarchy')
        after=read(b)
        for stage in ('design','extra'):
            v=after[stage]
            if (v['p99_max']>=3.25 or v['p999_max']>=7.4 or v['split_cm']>=1. or
                    v['p01_min']<.27 or v['peak']>=min(12.,before[stage]['peak'])):
                raise ValueError(f'Unexpected byte deformation for {stage} {v}')
        h=after['hands']
        if (h['face_inside'] or h['hand_loose_over_1_5_cm'] or h['hand_deeper_than_4_cm']
                or h['trigger_peak_cm']>1. or h['support_peak_cm']>1.):
            raise ValueError('Failed contact')
        if sheet:
            import cv2
            ok,png=cv2.imencode('.png',np.vstack((views(a),views(b)))[:,:,::-1])
            if not ok:raise ValueError('Frame export failed')
            with sheet.open('xb') as f:f.write(png)
        return dict(fixture='Synthetic walking cabinet, one sculpt',receipt=note,
                    constant_surface_fields=sorted(original),same_hierarchy=True,
                    trials_per_phase=len(fitcheck.TRIALS),before=before,after=after)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path,help='Archived synthetic biped folder with rig.json and surface.npz')
    parser.add_argument('--sheet',type=Path,help='New PNG file of the selected case. Keep player examples private.')
    args=parser.parse_args()
    print(json.dumps(replay(args.folder,args.sheet),indent=2,allow_nan=False))
