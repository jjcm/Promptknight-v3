"""Reproduce an angle branch jump at the limit of a measured tail bend."""
import unittest
import numpy as np
import paws

class TailSettling(unittest.TestCase):
    def test_gallop_smoothing_preserves_slower_cycles(self):
        for rate in (24,30,60,90,120,144):
            self.assertEqual(paws.swing_smoothing(rate,False),2.56)
        self.assertEqual(paws.swing_smoothing(60,True),1.79)
        self.assertAlmostEqual(paws.swing_smoothing(120,True)/120.,.024)
        self.assertEqual(paws.swing_smoothing(144,True),3.2)

    def test_trunk_pitch_is_continuous_when_facing_away(self):
        spine=np.array([[-.6,.8,z] for z in [.015,.003,-.001,-.008]])
        pitch=paws.trunk_pitch(spine,False)
        np.testing.assert_allclose(pitch,-np.arctan(spine[:,2]))
        self.assertLess(np.max(np.abs(np.diff(pitch))),.013)
        front=spine.copy()
        front[:,0]=1.
        np.testing.assert_array_equal(paws.trunk_pitch(front,True),-np.arctan2(front[:,2],front[:,0]))

    def test_preserve_normal_tracks(self):
        for rate in [24,30,60,120,144]:
            clean=np.zeros((2*rate,3))
            clean[:,1]=.7*np.sin(np.arange(2*rate)*np.pi*2/rate)
            for loop in (False,True):
                out,report=paws.damp_tail(clean,rate,loop)
                self.assertIs(out,clean)
                self.assertIsNone(report)

    def test_local_repair_preserves_mirror_and_limits(self):
        for rate in [24,30,60,120,144]:
            src=np.zeros((2*rate,3))
            src[:rate,2]=.715
            src[rate:,2]=-.715
            for loop in (True,False):
                with self.subTest(rate=rate,loop=loop):
                    out,report=paws.damp_tail(src,rate,loop)
                    self.assertEqual(report['samples'],[0,rate] if loop else [rate])
                    self.assertGreater(report['before_deg'],81.)
                    self.assertLess(report['after_deg']*rate,625.)
                    self.assertLessEqual(np.max(abs(out)),.716)
                    np.testing.assert_allclose(out,-out[::-1],atol=1e-12)
                    np.testing.assert_array_equal(out[rate//3:2*rate//3],src[rate//3:2*rate//3])
                    if not loop:np.testing.assert_array_equal(out[[0,-1]],src[[0,-1]])
                    self.assertIsNone(paws.damp_tail(out,rate,loop)[1])

    def test_wrap_only_when_looped(self):
        src=np.zeros((90,3))
        src[:,0]=np.linspace(-.71,.71,len(src))
        self.assertIsNone(paws.damp_tail(src,60,False)[1])
        out,report=paws.damp_tail(src,60,True)
        self.assertEqual(report['samples'],[0])
        self.assertLess(report['after_deg'],12.)
        np.testing.assert_array_equal(out[14:-14],src[14:-14])

if __name__=='__main__':unittest.main()
