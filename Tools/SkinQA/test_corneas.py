"""Exercise the real quantized PNS eye path. All mutations stay in memory."""
from pathlib import Path
import sys
import unittest

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import corneas
from night_bundle import bundle


class EyeDepth(unittest.TestCase):
    def setUp(self):
        self.rec={}
        path=HERE.parents[1]/'Content/Wardrobe/guest_biscuit.pns'
        _,_,self.bones,self.tracks,*_=bundle(path,portrait=self.rec)

    def measure(self):
        return corneas.check(self.rec,self.bones,self.tracks)

    def displace(self,distance):
        e=self.rec['eyes'][0]
        e['lid']=e['lid'].astype('d')+distance*np.asarray(e['forward'])

    def test_real_paired_eyes(self):
        paired=corneas.precheck(self.rec,self.bones)
        self.assertEqual(len(paired),2)
        self.assertTrue(all(t['visible']>.90 and t['separated']<.1 for t in paired))
        record=self.measure()
        self.assertTrue(record['controls'])
        self.assertGreater(record['minimum'],.9)
        self.assertFalse(record['hidden'] or record['detached'])
        self.assertEqual(len(record['checks']),5)

    def test_occlusion_by_face(self):
        self.displace(-6.)
        with self.assertRaisesRegex(ValueError,'occluded aperture'):
            corneas.precheck(self.rec,self.bones)
        record=self.measure()
        self.assertEqual(record['hidden'],[0])
        self.assertFalse(record['detached'])

    def test_export_depth_is_checked_again_after_weight_edits(self):
        result=corneas.reassemble(self.rec,self.bones,self.tracks)
        self.assertFalse(result['hidden'] or result['detached'])
        self.assertAlmostEqual(result['minimum'],self.measure()['minimum'],delta=.001)
        self.displace(-6.)
        self.assertEqual(corneas.reassemble(self.rec,self.bones,self.tracks)['hidden'],[0])
        self.displace(12.)
        self.assertEqual(corneas.reassemble(self.rec,self.bones,self.tracks)['detached'],[0])

    def test_floating_eye(self):
        self.displace(6.)
        with self.assertRaisesRegex(ValueError,'detached aperture'):
            corneas.precheck(self.rec,self.bones)
        record=self.measure()
        self.assertFalse(record['hidden'])
        self.assertEqual(record['detached'],[0])

    def test_reject_invalid_eye_attachment(self):
        eye=self.rec['eyes'][1]
        eye['joints']=eye['joints'].copy()
        eye['joints'][0,0]=255
        with self.assertRaisesRegex(ValueError,'geometry'):self.measure()

    def test_no_forced_controls(self):
        del self.rec['eyes']
        self.assertEqual(self.measure(),dict(controls=False))


if __name__=='__main__':unittest.main()
