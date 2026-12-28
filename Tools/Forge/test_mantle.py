"""Motion regression for low-eyed octopuses with steep filmed turns."""
import numpy as np
from types import SimpleNamespace
import mantle,pose,timing

def record(low=False,turn=1.54,hz=30):
    names=['pelvis','waist','head','t0_0','t0_1']
    a=SimpleNamespace(names=names,kind='radial',index={name:i for i,name in enumerate(names)},
        parent=np.array([0,0,1,0,3]),p=np.array([[0,0,22],[0,0,33],[1,0,65],[9,3,20],[18,6,12]],float),
        aux={'sightline':dict(offset=[0,0,-.19])} if low else {})
    a.rel=a.p-a.p[a.parent]
    poses=[]
    for k in range(hz):
        t=2.*np.pi*k/hz
        p=pose.Pose(a)
        base=pose.rx(.45*np.cos(t))@pose.rz(-1.7)
        p.root(np.array([1.,3.,np.sin(t)]),base)
        p.point('waist',base@pose.rz(.49*turn*np.sin(t)))
        p.point('head',base@pose.rz(turn*np.sin(t)))
        p.point('t0_0',base@pose.ry(t/8.))
        p.point('t0_1',base@pose.ry(.58*np.sin(t)))
        p.mount(1,np.array([45.,.1,30.]),base,.88)
        poses.append(p)
    return timing.Motion(a,'turn',poses,1.,True,{},gun=1)


def check(hz):
    sample=record(hz=hz)
    low=record(True,hz=hz)
    mild=record(turn=.20,hz=hz)
    neutral=mild.matrices()
    before=sample.matrices()
    held=np.array([(p.weapon,p.weaponR[0],p.weaponR[1],p.weaponR[2]) for p in sample.poses])
    for c in [sample,low,mild]:
        mantle.lean(c)
        p,r=c.matrices()
        shift=p[:,2]-p[:,1]
        np.testing.assert_allclose(shift,r[:,1]@c.actor.rel[2],atol=1.e-8)
        np.testing.assert_allclose(np.linalg.det(r),1.,atol=1.e-7)
        world=timing.vectors(r[:,0].swapaxes(-2,-1)@r[:,2])
        np.testing.assert_allclose(world[0],0.,atol=1.e-8)
        assert np.argmax(world[:,2]) in {hz//4,hz//4+1}
        np.testing.assert_allclose(world[:,2],-world[(-np.arange(hz))%hz,2],atol=2.e-7)
        assert 0.<world[1,2]/np.sin(2.*np.pi/hz)<2.
        mantle.lean(c)
        np.testing.assert_array_equal(p,c.matrices()[0])
        np.testing.assert_array_equal(r,c.matrices()[1])
    a=sample.meta['mantle']
    b=low.meta['mantle']
    assert 87<a['before_deg']<89 and 35.<b['after_deg']<a['after_deg']<46.,(a,b)
    np.testing.assert_array_equal(held,[(p.weapon,p.weaponR[0],p.weaponR[1],p.weaponR[2]) for p in sample.poses])
    for x,y in zip(neutral,mild.matrices()):
        np.testing.assert_allclose(x,y,atol=1.e-10)
    for x,y in zip(before,sample.matrices()):
        np.testing.assert_array_equal(x[:,[0,3,4]],y[:,[0,3,4]])
    untouched=record()
    untouched.actor.kind='biped'
    mantle.lean(untouched)
    assert untouched.meta=={}


def clearance():
    # A picked-up gun at the centre of the mantle has to move away
    # from it. A gun already in open air cannot shift by a single pixel.
    clip=record()
    a=clip.actor
    a.h=102.
    m=dict(v=np.array([[1.,0.,22.],[-1.,0.,22.],[0.,2.,22.],[0.,-2.,22.]]),
           weights=np.tile([1.,0.,0.,0.],(4,1)),joints=np.zeros((4,4),'u1'))
    a.surface=lambda:m
    roots=clip.matrices()
    center=roots[0][:,0].copy()
    start=center.copy()
    clear=mantle.avoid(clip,roots,center)
    np.testing.assert_array_equal(start,center)
    assert np.all(np.linalg.norm(clear-center,axis=1)>0.)
    assert np.all(np.linalg.norm(clear-center,axis=1)<26.001)
    assert clip.meta['body_travel_cm'][1]>.5
    distant=center+[180.,40.,0.]
    np.testing.assert_allclose(mantle.avoid(clip,roots,distant),distant,atol=1.e-6)

if __name__=='__main__':
    clearance()
    for hz in [24,30,45,60,90,120]:check(hz)
    print('Mantle, eye socket, loop phase, gesture and prop checks passed at six sample rates')
