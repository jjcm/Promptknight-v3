"""Isolated tail detection with UV seams and intentional articulated parts."""
import itertools
import unittest

import numpy as np
from scipy.spatial import ConvexHull

import standing


def blocks(*volumes):
    """Build independent UV vertices per triangle to exercise positional welding."""
    points=[]
    for low,high in volumes:
        box=np.asarray(list(itertools.product(*zip(low,high))),float)
        points.extend(box[ConvexHull(box).simplices].reshape(-1,3))
    return np.array(points),np.arange(len(points)).reshape(-1,3)


class Integrity(unittest.TestCase):
    body=([0,0,0],[100,20,25])

    def test_reject_detached_tail_before_cast(self):
        mesh=blocks(self.body,([120,5,2],[190,15,12]))
        for scale in (.001,1.,5000.):
            v,f=mesh
            groups=standing.separated(v*scale,f)
            self.assertEqual(len(groups),1)
            self.assertAlmostEqual(groups[0]['gap_cm']/scale,np.sqrt(429),delta=.65)
            self.assertGreater(groups[0]['surface_fraction'],.12)
        import anatomy
        from unittest.mock import patch
        with patch.object(anatomy,'orient',return_value={}),patch.object(standing,'strip_stage'), \
             patch('facing.choose',return_value=None):
            with self.assertRaisesRegex(ValueError,'Disconnected serpent'):
                anatomy.Rig(dict(rig='serpent'),dict(v=mesh[0],f=mesh[1]))

    def test_welded_split_and_joints(self):
        self.assertFalse(standing.separated(*blocks(self.body)))
        joint=([101,1,0],[140,18,20])
        outer=([141,1,0],[205,16,18])
        self.assertFalse(standing.separated(*blocks(self.body,joint,outer)))
        self.assertFalse(standing.separated(*blocks(self.body,([-21,-10,-30],[-19,-9,-27]))))

    def test_empty(self):
        points,faces=blocks(self.body)
        points[:,2]=0.
        with self.assertRaises(ValueError):standing.separated(points,faces)


if __name__=='__main__':unittest.main()
