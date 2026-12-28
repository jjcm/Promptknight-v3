"""Sabin regression for weapon clearance, cyclic gaze and hand dynamics."""
from types import SimpleNamespace
import numpy as np
import trimesh
import pose,timing,steady,phalanges
from test_torso import big


def filmed(hz,tight=False):
    a=big()
    v=trimesh.creation.icosphere(subdivisions=2).vertices*np.array([10.,12.,15.])+a.at('head')
    a.m=dict(v=v,joints=np.tile([a.index['head'],0,0,0],(len(v),1)),
             weights=np.tile([1.,0.,0.,0.],(len(v),1)))
    poses=[]
    for k in range(hz+int(tight)):
        u=2.*np.pi*k/hz
        nod=-.244 if k==(hz//2 if tight else 0) else 0.
        f=pose.Pose(a)
        f.point('neck',pose.ry(.02*np.sin(u)+nod))
        f.point('head',pose.rz(.106*np.sin(u))@pose.ry(nod*.67))
        x=44.03 if nod and tight else 53.
        f.mount(4,np.array([x,0.,161.]),pose.I,1.)
        poses.append(f)
    clip=timing.Motion(a,'carry_sniper',poses,1.,not tight,{},gun=4)
    pos,rot=clip.matrices()
    prop=np.stack([f.weapon for f in poses])
    before=steady.profile(clip)
    report=steady.finish(clip)
    after=steady.profile(clip)
    assert report and report['after']<min(1.55,.25*report['before']),report
    assert np.all(after+1.e-5>=np.minimum(before-.019,[1.535,.863]))
    if tight:
        np.testing.assert_allclose(rot[hz//2],clip.matrices()[1][hz//2],atol=1.e-6)
    np.testing.assert_array_equal(prop,np.stack([f.weapon for f in poses]))
    p,r=clip.matrices()
    ids=[j for j in range(len(a.p)) if a.names[j] not in ('neck','head')]
    np.testing.assert_array_equal(p[:,ids],pos[:,ids])
    np.testing.assert_array_equal(r[:,ids],rot[:,ids])
    np.testing.assert_allclose(np.linalg.det(r),1.,atol=1.e-6)
    assert steady.finish(clip) is None
    np.testing.assert_array_equal(r,clip.matrices()[1])


def gestures(hz):
    h=SimpleNamespace(wrist=1,length=12.,straight=np.zeros(22),count=5)
    steps=np.arange(hz)/hz
    frames=[SimpleNamespace(p=np.array([[40.*t,0.,0.],[40.*t,21*np.sin(2*np.pi*t),6*np.cos(2*np.pi*t)]])) for t in steps]
    def run(row,loop):
        return phalanges.action(h,'run',dict(poses=row,length=1.,loop=loop),None)
    a=run(frames,True)
    assert np.ptp(a[:,5])>.17
    for n in (1,7,hz//2):
        alt=run(frames[n:]+frames[:n],True)
        np.testing.assert_allclose(a,np.roll(alt,n,axis=0),atol=1.e-8)
    # Very short and non-cyclic clips can contain one large wrist correction.
    # The response should be smooth even if the velocity was saturated.
    frames[hz//2].p[1,1]+=35.
    curve=run(frames,False)
    assert np.degrees(np.abs(np.diff(curve,n=2,axis=0))).max()*(hz/60.)**2<2.46
    assert run(frames[:3],False).shape==(3,22)


if __name__=='__main__':
    for rate in (30,60,120):
        filmed(rate)
        filmed(rate,True)
        gestures(rate)
    print('Cyclic and pinned neck solves, exact prop tracks, relaxed wrist response and phase invariance passed')
