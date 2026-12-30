"""Synthetic sleeve and hem checks for clothed bipeds."""
from types import SimpleNamespace
import unittest
import numpy as np
import drape


class DrapedBiped(unittest.TestCase):
    def setUp(self):
        y=np.linspace(-.4,.4,601)
        # Two straight forty-degree sleeves and a broad knee-length hem.
        self.y=np.r_[y,np.linspace(-.19,.19,801)]
        self.z=np.r_[.86-.81*np.abs(y),np.full(801,.269)]

    def detect(self,text='A blue robe',*,seam=.26,y=None,z=None):
        return drape.measure({'prompt':text},self.y if y is None else y,
                             self.z if z is None else z,seam,.51,.12)

    def test_both_sleeves_and_hem_required(self):
        self.assertIsNone(self.detect('A blue dress shirt and jeans'))
        self.assertIsNone(self.detect(seam=.44))
        self.assertIsNone(self.detect(y=self.y[:601],z=self.z[:601]))
        # A loose hat or backpack on one side does not count as a sleeve.
        self.assertIsNone(self.detect(y=np.abs(self.y)))
        z=self.z.copy()
        z[(self.y>.24)&(self.y<.275)]=.84
        self.assertIsNone(self.detect(z=z))

    def test_cloth_ridge_can_overrule_a_cuff_mistaken_for_a_shoulder(self):
        def choose(text='long silk robe',height=180.,socket=.245,shoulder=.64,z=None):
            outline=dict(socket=socket*height,shoulder=shoulder*height)
            return drape.long_sleeves({'prompt':text},self.y,self.z if z is None else z,
                                      .26,.51,.12,outline,height)
        for h in (66.,180.,236.):
            self.assertEqual(choose(height=h),self.detect())
        self.assertIsNone(choose(text='round man with a winter coat'))
        self.assertIsNone(choose(socket=.17))
        self.assertIsNone(choose(shoulder=.702))
        # One lifted sleeve cannot determine both shoulder positions.
        z=self.z.copy()
        z[(self.y<-.14)&(z>.34)]+=.09
        self.assertIsNone(choose(z=z))

    def test_shoulder_comes_from_sleeves(self):
        measure=self.detect()
        self.assertAlmostEqual(measure['shoulder'],.721,delta=.009)
        self.assertGreater(measure['hip'],.42)
        self.assertLess(measure['sleeve_error'],.01)
        for text in ('silk gown','long navy dress','pleated skirt','purple robes'):
            self.assertEqual(measure,self.detect(text))

    def test_hem_moves_as_one_piece_without_losing_boot_weights(self):
        rig=SimpleNamespace(aux={'drape':self.detect()},size=np.array([.4,.8,1.]),
             names=['pelvis','waist','chest','head','neck','kneeR','kneeL','hipR','hipL','ankleR'])
        y=np.linspace(-.17,.17,341)
        pos=np.column_stack([np.zeros_like(y),y,np.full(len(y),.22)])
        base=np.zeros((len(y),len(rig.names)))
        base[:,-1]=1.
        coat=drape.weights(rig,pos,base)
        self.assertGreater(coat[0,6],.5)
        self.assertGreater(coat[-1,5],.5)
        np.testing.assert_allclose(coat[:,5],coat[::-1,6],atol=1.e-8)
        self.assertLess(np.abs(np.diff(coat,axis=0)).max(),.01)
        self.assertGreaterEqual(coat.min(),0.)
        np.testing.assert_allclose(coat.sum(1),1.)
        pos[:,2]=.039
        np.testing.assert_array_equal(drape.weights(rig,pos,base),base)


class Fold(unittest.TestCase):
    def setUp(self):
        n=301
        j=np.tile([2,3,4,5],(n,1)).astype('u1')
        m=dict(v=np.zeros((n,3)),joints=j,weights=np.tile([.15,.35,.10,.40],(n,1)))
        m['v'][:,0]=-.07*170
        m['v'][:,2]=np.linspace(.01,.41,n)*170
        m['joints'][114]=[0,1,2,3]
        self.old=m
        self.a=SimpleNamespace(kind='biped',h=170.,surface=lambda:m,aux=dict(drape=dict(hip=.44)),
                index=dict(hipR=2,kneeR=3,hipL=4,kneeL=5))

    def test_weave_preserves_each_leg_and_unrelated_joints(self):
        # Keep enough pure knee samples for the coverage gate.
        self.old['v'][51:295,2]=np.linspace(.15,.35,244)*170
        revised,coverage=drape.crease(self.a)
        self.assertGreater(coverage,200)
        for i in (0,114,300):
            for key in self.old:np.testing.assert_array_equal(self.old[key][i],revised[key][i])
        self.assertIs(revised['v'],self.old['v'])
        self.assertGreater(np.abs(revised['weights']-self.old['weights']).max(),.1)
        for side in (2,4):
            def share(m):
                return (m['weights']*np.isin(m['joints'],[side,side+1])).sum(1)
            np.testing.assert_allclose(share(revised),share(self.old),atol=1.e-8)
        self.assertGreaterEqual(revised['weights'].min(),0.)
        np.testing.assert_allclose(revised['weights'].sum(1),1.)

    def test_no_short_or_unrelated_body(self):
        self.assertIsNone(drape.crease(self.a))
        self.a.aux={}
        self.assertIsNone(drape.crease(self.a))
        self.a.kind='crawler'
        self.assertIsNone(drape.crease(self.a))

    def test_keep_warnings_or_damage_out_of_candidate(self):
        track=dict(p01=.62,p99=1.5,worst=2.)
        before=dict(edges=11000,samples=1071,warnings=['crouch'],blockers=[],
                    tracks=dict(crouch=dict(track,p01=.398),run=track))
        after=dict(before,warnings=[],tracks=dict(crouch=dict(track,p01=.464),run=track))
        self.assertTrue(drape.improved(before,after))
        for bad in (dict(warnings=['crouch']),dict(blockers=['crouch']),dict(edges=5),
                    dict(samples=1000),dict(tracks={})):
            self.assertFalse(drape.improved(before,dict(after,**bad)))
        for bad in (dict(p01=.54),dict(p99=1.56),dict(worst=2.04),dict(p01=float('nan'))):
            changed=dict(after,tracks=dict(after['tracks'],run=dict(track,**bad)))
            self.assertFalse(drape.improved(before,changed))


if __name__=='__main__':unittest.main()
