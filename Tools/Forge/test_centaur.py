"""Shape checks for a biped torso on a four-hoofed trunk."""
import unittest
from types import SimpleNamespace
import numpy as np

import centaur
import paws
from timing import matrices,vectors


class UpperTorso(unittest.TestCase):
    def cloud(self,h=1.,spec=None,side='both',back=.3,offset=0.):
        rng=np.random.default_rng(491)
        def patch(center,span,count=1450):
            return center+rng.uniform(-1.,1.,(count,3))*span
        v=[patch([.31,0.,.7],[.08,.133,.107],3400),patch([.345,offset,.892],[.062,.063,.094])]
        if side!='none':
            v.append(patch([.35,.217,.625],[.064,.055,.116]))
        if side in ('both','helmet'):
            v.append(patch([.35,-.218,.616],[.064,.052,.11]))
        if side=='helmet':
            v.append(patch([.34,0.,.89],[.066,.19,.103],3800))
        person=dict(original='A centaur with four hooves and a human torso with two arms.',rig='quadruped')
        return centaur.measure(dict(person,**(spec or {})),np.concatenate(v)*h,h,h*back,.606*h)

    def test_reserved_for_four_hooves_and_two_arms(self):
        for override in (dict(original='A horse.'),dict(original='A pair of human arms.'),
                         dict(rig='biped'),dict(landmarks={'head':[0.,0.,.9]})):
            self.assertIsNone(self.cloud(spec=override))
        for k in ('one','none','helmet'):
            self.assertIsNone(self.cloud(side=k))
        self.assertIsNone(self.cloud(back=-.32))

    def test_preserves_upper_body_turn(self):
        for sign in (-1.,1.):
            layout=self.cloud(offset=.037*sign)
            self.assertTrue(.029<layout['head'][1]*sign<.044)
            self.assertEqual(layout['neck'][1],0.)
            self.assertLess(layout['earL']['tip'][1],layout['head'][1])
            self.assertGreater(layout['earR']['tip'][1],layout['head'][1])
        self.assertIsNone(self.cloud(offset=.104))

    def test_horizontal_snout_needs_both_geometry_and_clear_intent(self):
        sample=dict(rig='quadruped',original='A centaur with four hooves and a human torso with two arms.')
        rng=np.random.default_rng(17)
        skull=rng.uniform([.305,-.049,.83],[.413,.049,.95],(2800,3))
        muzzle=rng.uniform([.295,-.054,.83],[.59,.054,.95],(2900,3))
        crest=muzzle[muzzle[:,2]>.913]
        for h in (1.,141.):
            q=self.cloud(h)
            def reject(v,**overrides):
                return centaur.wrong_head(dict(sample,**overrides),q,v*h,h)
            self.assertTrue(reject(muzzle))
            self.assertFalse(reject(skull))
            self.assertFalse(reject(np.vstack([skull,crest])))
            self.assertFalse(reject(muzzle*[1.,1.92,1.]))
            self.assertFalse(reject(muzzle-[.179,0.,0.]))
            self.assertFalse(reject(muzzle[::64]))
            self.assertFalse(reject(muzzle,landmarks=dict(head=[0.,0.,1.])))
            for description in (' with a horse head',' with a hood',' with a mane',' wearing a helmet',
                                ' with a long nose',' with a beard',' wearing a mask'):
                self.assertFalse(reject(muzzle,original=sample['original']+description))

    def test_crown_and_sleeves_are_separate(self):
        for h in (1.,131.):
            layout=self.cloud(h)
            self.assertGreater(layout['head'][2]/h,.8)
            self.assertLess(layout['head'][2]/h,.876)
            self.assertLess(layout['neck'][2],layout['head'][2]-.11*h)
            self.assertLess(layout['earL']['base'][1],0.)
            self.assertGreater(layout['earR']['base'][1],0.)
            names=['chest','leg','earR','earL','head','neck']
            before=np.tile([.54,.1,.2,.16,0.,0.],(7,1))
            pts=np.array([[-.28,0.,.61],[.33,.057,.30],[.35,.25,.55],[.33,-.21,.54],
                          [.33,.07,.72],[.34,0.,.94],[.36,.072,.98]])
            after=centaur.blend(layout,pts*h,names,h,before)
            self.assertTrue(np.isfinite(after).all())
            self.assertGreaterEqual(after.min(),0.)
            np.testing.assert_allclose(after.sum(1),1.)
            np.testing.assert_array_equal(after[:2],before[:2])
            np.testing.assert_array_equal(after[2:],np.eye(6)[[5,5,5,4,4]])


class Hindquarters(unittest.TestCase):
    def trial(self,name='down',centaur_body=True,tilt=None):
        keys=['pelvis','tail0','tail1','tail2','hipR','hipL']
        actor=SimpleNamespace(index={k:i for i,k in enumerate(keys)},aux={'centaur':centaur_body})
        clip=SimpleNamespace(name=name,actor=actor)
        v=np.zeros((5,6,3))
        v[:,1:4,2]=.11
        v[:,1:4,1]=[[.61,.21,.19],[.4,.1,.2],[-.05,-.11,-.14],[.71,-.72,-.68],[.63,.25,.28]]
        v[:,4:,1]=[[-.2,-.28],[-.57,-.41],[-1.4,-1.4],[-1.26,-1.25],[-1.21,-1.2]]
        root=matrices(np.asarray(tilt or [0.,0.,0.]))
        r=root@matrices(v)
        before=r.copy()
        paws.ease_centaur_tail(clip,r)
        np.testing.assert_array_equal(r[:,[0,4,5]],before[:,[0,4,5]])
        return v,vectors(root.T@r)

    def test_only_during_opposing_folds(self):
        for overrides in (dict(centaur_body=False),dict(name='walk'),dict(name='sprint')):
            before,after=self.trial(**overrides)
            np.testing.assert_allclose(after,before,atol=1e-12)
        v,w=self.trial()
        np.testing.assert_allclose(w[:3],v[:3],atol=1e-12)
        np.testing.assert_allclose(w[:,:,[0,2]],v[:,:,[0,2]],atol=1e-12)
        self.assertTrue(np.all((w[3:,1,1]>0.)&(w[3:,1,1]<.16)))
        self.assertGreaterEqual(w[:,1:4,1].min(),-.72-1e-12)
        self.assertAlmostEqual(v[4,1,1]-w[4,1,1],3.*(v[4,2,1]-w[4,2,1]))
        _,tilted=self.trial(tilt=[.49,-.77,.27])
        np.testing.assert_allclose(tilted,w,atol=1e-12)


if __name__=='__main__':unittest.main()
