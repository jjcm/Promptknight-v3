"""Check timing stability for a running hexapod without a GPU."""
import unittest
from types import SimpleNamespace
from unittest.mock import patch
import numpy as np
import skitter
from timing import periodic_delta

class AlternatingSupport(unittest.TestCase):
    def setUp(self):
        self.center=np.array([0.,.5,.5,0.,0.,.5])
        self.rows=np.arange(6)//2
        self.grid=np.stack(np.meshgrid(np.linspace(-.091,.091,13),
                                       np.linspace(-.095,.095,17)),axis=-1).reshape(-1,2)
    def solve(self,cost):
        return skitter.contact_origin(cost,self.center,self.rows,self.grid)
    def test_flat_evidence(self):
        np.testing.assert_allclose(self.solve(np.zeros((6,64))),self.center,atol=1e-12)
    def test_fast_support_uses_time_before_locking(self):
        from feet import smoother_min
        self.assertEqual(skitter.contact_sigma(48),1.87)
        self.assertAlmostEqual(skitter.contact_sigma(125)/125.,.028)
        self.assertEqual(skitter.contact_sigma(240),4.25)
        # A single short reach across the wrap must clear the same target
        # without the head snapping down and up over a pair of frames.
        delta=periodic_delta(np.arange(64)/64.)
        ceiling=-7.5*np.exp(-(delta/.029)**2)
        old=smoother_min(ceiling,1.87)
        new=smoother_min(ceiling,skitter.contact_sigma(127),centered=True)
        def acceleration(z):return np.abs(np.roll(z,1)+np.roll(z,-1)-2.*z).max()
        self.assertTrue(np.all(new<=ceiling))
        self.assertLess(acceleration(new),acceleration(old)*.6)
        self.assertAlmostEqual(new[-1],new[1],places=7)
    def test_contact_across_loop_seam(self):
        t=np.arange(64)/64.
        for shift in (-.06,.06):
            cost=-np.cos(2*np.pi*(t-self.center[:,None]-shift))
            phase=self.solve(cost)
            np.testing.assert_allclose(phase,self.center+shift,atol=.027)
            error=np.random.default_rng(823).normal(0,.006,cost.shape)
            self.assertLess(np.abs(periodic_delta(phase-self.solve(cost+error))).max(),.005)
    def test_support_is_a_tiebreaker(self):
        # Two cuts with similar seam error, only one with a coherent
        # front/middle/rear sequence. A poor seam remains disqualifying.
        take=SimpleNamespace(key="sprint",hz=24.,a=SimpleNamespace(aux={'pairs':3}),
            edit=lambda *args:SimpleNamespace(matrices=lambda:[args[1]]),axis=lambda:None)
        def contacts(clip,x,axis):
            return self.center+(.21 if x<40. else .02),1.
        with patch.object(skitter,"beats",contacts):
            self.assertEqual(skitter.choose_stride(take,[(.8,22.,10.),(.86,71.,11.)]),(71.,11.))
            self.assertEqual(skitter.choose_stride(take,[(.8,22.,10.),(1.6,71.,11.)]),(22.,10.))
            self.assertEqual(skitter.choose_stride(take,[(.8,22.,10.)]),(22.,10.))

if __name__=="__main__":unittest.main()
