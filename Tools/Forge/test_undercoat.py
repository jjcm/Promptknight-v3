"""The silhouette of an animal can look solid even when the outer mesh is in pieces."""
import unittest
import numpy as np
import trimesh
import undercoat
from topology_report import stats


class Coverage(unittest.TestCase):
    def test_small_holes_do_not_mask_many_open_edges(self):
        views=[.00333,.001868,.005816,.003038,.002808,.003103]
        self.assertEqual(undercoat.recovery('quadruped',406,14652,66902,views),'closed')
        self.assertEqual(undercoat.recovery('quadruped',406,14652,66902,[0]*6),'closed')

    def test_safe_controls(self):
        self.assertEqual(undercoat.recovery('quadruped',1,80,66000,[.011]*6),'none')
        self.assertEqual(undercoat.recovery('quadruped',99,1090,66000,[.002]*6),'none')
        self.assertEqual(undercoat.recovery('quadruped',71,540,66000,[.009]*6),'wrap')
        self.assertEqual(undercoat.recovery('crawler',71,6800,66000,[0]*6),'wrap')
        self.assertEqual(undercoat.recovery('biped',277,11600,66000,[.03]*6),'none')

    def test_texture_seams_are_not_holes(self):
        mesh=trimesh.creation.icosphere(subdivisions=2)
        tri=mesh.triangles.reshape(-1,3)
        split=np.arange(len(tri)).reshape(-1,3)
        for faces,open_edges in ((split,0),(split[1:],3)):
            top=stats(dict(v=tri,f=faces))
            self.assertEqual(top['boundary_edges'],open_edges)
            self.assertEqual(top['nonmanifold'],0)
            self.assertEqual(top['components'],1)


if __name__=='__main__':
    unittest.main()
