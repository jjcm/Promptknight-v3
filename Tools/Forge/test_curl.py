"""Distal arc calibration for reconstructed, curled octopus arms."""
import unittest

import numpy as np

from webbing import distal_arc


class TentacleTests(unittest.TestCase):
    def test_arc_in_raised_return(self):
        # A dorsal tip returns before the last rest joint, measured in cm.
        raw=np.array([0.,18.8,28.5,61.6,65.9,69.9,80.7])
        distance=np.r_[np.linspace(39.,75.,500),np.full(230,90.)]
        observed=np.arange(len(distance))<500
        actual=distal_arc(raw,distance,observed,114.5)
        self.assertTrue(np.array_equal(actual[:3],raw[:3]))
        self.assertTrue(np.all(np.diff(actual)>0))
        self.assertAlmostEqual(actual[-1],72.48)
        self.assertEqual(raw[-1],80.7)
        self.assertGreater(np.count_nonzero((distance>actual[-1])&observed),20)

    def test_skip_broken_or_unmeasured_arm(self):
        raw=np.arange(7,dtype=float)*13.
        for outer,reach in ((16,66.),(95,62.),(100,0.),(141,38.),(137,80.),(150,96.)):
            with self.subTest(outer=outer,reach=reach):
                observed=np.arange(351)<outer
                fixed=distal_arc(raw,np.full(len(observed),reach),observed,136.)
                self.assertTrue(np.array_equal(fixed,raw))


if __name__=="__main__":unittest.main()
