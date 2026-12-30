"""A rigid rear prop can separate for one frame between sparse samples."""
import struct
import sys
from pathlib import Path
import unittest

import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
import packed_mount


class Attachment(unittest.TestCase):
    def setUp(self):
        self.bones=[('base',0,(0.,0.,0.)),('pack',0,(0.,0.,10.))]
        self.mesh=dict(points=np.array([[4,0,10],[4.1,0,10],[-4,0,10],[-4.2,0,10]]),
                       weights=np.tile([1.,0,0,0],(4,1)),
                       joints=np.array([[0,0,0,0],[1,0,0,0],[0,0,0,0],[1,0,0,0]]))
        self.pairs=[[0,1],[2,3]]
        self.tracks={k:(1.,-1,k=='walk',[self.frame(i) for i in range(72)])
                     for k in packed_mount.TRACKS}

    def frame(self,i,bent=False):
        return struct.pack('<3f8h',i,-i,5,0,0,0,32767,0,0,
                           23170 if bent else 0,23170 if bent else 32767)

    def analyze(self):
        return packed_mount.measure(self.mesh,self.bones,self.tracks,self.pairs,100.)

    def test_same_root_and_seam(self):
        r=self.analyze()
        self.assertTrue(r['accepted'])
        self.assertEqual(r['frames'],72*51)
        np.testing.assert_allclose(r['peak_cm'],[.1,.2])

    def test_single_bad_frame_between_samples(self):
        self.tracks['swap'][3][29]=self.frame(29,True)
        r=self.analyze()
        self.assertFalse(r['accepted'])
        self.assertEqual(r['passes'],50)
        self.assertEqual(r['worst'],'swap')
        self.assertGreater(r['swap_cm'],5.)

    def test_invalid_anchor_or_missing_track(self):
        for pairs in ([[0,1],[2,4]],[[0,0],[2,3]],[[0,1],[0,1]],[[0,1],[1,0]]):
            self.pairs=pairs
            with self.assertRaises(ValueError):self.analyze()
        self.pairs=[[0,1],[2,3]]
        del self.tracks['swap']
        with self.assertRaises(ValueError):self.analyze()


if __name__=='__main__':unittest.main()
