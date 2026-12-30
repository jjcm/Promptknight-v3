"""A preserved pass of a hovering prop and a soft creature with the same proportions."""
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import numpy as np

import floatrig
import pose
import timing


def pillar(subject,dimensions=(30.,30.,137.)):
    # Cross-sections sample the entire height, including the tapered top.
    t,z=np.meshgrid(np.arange(32)*np.pi/16.,np.linspace(0.,1.,49))
    r=.5*np.minimum(1.,5.1*(1.-z))
    v=np.stack((r*np.cos(t),r*np.sin(t),z),axis=2).reshape(-1,3)*dimensions
    a=SimpleNamespace(spec={'original':subject},v=v,size=np.ptp(v,axis=0),
                      names=[],p={},parent=[],aux={},kind='hover')
    def add(name,point,parent,**kw):
        a.names.append(name)
        a.p[name]=point
        a.parent.append(a.names.index(parent) if parent else -1)
    a.add=add
    floatrig.install(a)
    a.p=np.array([a.p[name] for name in a.names])
    a.h=a.size[2]
    a.rel=a.p-a.p[a.parent]
    a.rel[0]=a.p[0]
    a.index={name:i for i,name in enumerate(a.names)}
    return a


def take(a):
    rows=[]
    for k in range(36):
        p=pose.Pose(a)
        t=k/36.
        floatrig.calibration(p,t,speed=1.,crouch=1.)
        p.r[a.index['finR2']]=pose.rx(.63*np.sin(2.*np.pi*t))
        p.fk()
        rows.append(p)
    clip=timing.Motion(a,'crouch',rows,1.2,True,{})
    with patch('envelope.measure',return_value=np.full((len(rows),10),12.)):
        floatrig.suspend(clip,'crouch')
    return clip


class Hover(unittest.TestCase):
    def test_body_and_medium(self):
        for s in ['a floating pencil','An orange crayon','a felt-tip pen','a magic baton']:
            self.assertTrue(pillar(s).aux['rigid'])
        for s in ['a pencil drawing of a squid','a bendy pencil','a plush marker',
                  'a pencil-sketch jellyfish','a floating slug']:
            self.assertFalse(pillar(s).aux['rigid'])
        self.assertFalse(pillar('a cloud with a pencil',(130.,100.,98.)).aux['rigid'])

    def test_prior_soft_manifest_keeps_evidence_and_single_rigid_transform(self):
        a=pillar('opaque cylinder')
        a.spec['original']='a cheerful blue pencil'
        clip=take(a)
        self.assertFalse(a.aux['rigid'])
        self.assertIn('keel',a.names)
        self.assertEqual(clip.meta['suspension'],'rigid')
        p,r=clip.matrices()
        np.testing.assert_allclose(p,p[:,:1]+(a.p-a.p[:1])@r[:,0].transpose(0,2,1),atol=1.e-6)
        self.assertLess(np.max(abs(r-r[:,:1])),1.e-8)
        self.assertGreater(np.ptp(p[:,0,2]),5.)
        self.assertGreater(np.ptp(r[:,0,0,2]),.01)

    def test_soft_keeps_motion_and_limb_amplitude_depends_on_leverage(self):
        a=pillar('a tube of jelly')
        clip=take(a)
        self.assertEqual(clip.meta['suspension'],'soft')
        self.assertAlmostEqual(clip.meta['flex_gain'],60./137.)
        p,r=clip.matrices()
        self.assertGreater(np.max(abs(r-r[:,:1])),.05)
        self.assertGreater(np.ptp(p[:,0,2]),5.)
        for size in [(95.,55.,99.),(35.,96.,98.),(30.,60.,120.)]:
            self.assertEqual(floatrig.flex_gain(size),1.)

    def test_new_and_existing_takes_use_same_lower_pivot_and_influences(self):
        hard=pillar('pencil')
        soft=pillar('sea creature')
        self.assertIn('motor',hard.names)
        np.testing.assert_allclose(hard.p,soft.p)
        np.testing.assert_array_equal(floatrig.weights(hard,hard.v),floatrig.weights(soft,soft.v))


if __name__=='__main__':unittest.main()
