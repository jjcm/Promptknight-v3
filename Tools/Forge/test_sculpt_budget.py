"""Small in-memory stand-ins for a dense candidate in the skin studio."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock
import numpy as np
import sculpt_budget as guard


class Budget(unittest.TestCase):
    def test_small_mesh_uses_verified_gpu_path(self):
        m=Mock()
        m.faces=range(125000)
        guard.simplify(m,4096)
        m.simplify.assert_called_once_with(4096)

    def test_cluster_keeps_extent_and_winding(self):
        v=np.array([[0,0,0],[0,.0001,0],[1,0,0],[0,1,0]],np.float32)
        f=np.array([[0,2,3],[1,2,3],[0,1,2],[2,3,1]],np.int32)
        a,b=guard.cluster(v,f,256)
        self.assertEqual((len(a),len(b)),(3,1))
        self.assertTrue(np.allclose(np.ptp(a,axis=0),[1,1,0],atol=.001))
        p,q,r=a[b[0]]
        self.assertGreater(np.cross(q-p,r-q)[2],0)
        self.assertTrue(np.array_equal(f,[[0,2,3],[1,2,3],[0,1,2],[2,3,1]]))
        for idx in (-1,5):
            f[0,0]=idx
            with self.assertRaises(ValueError):guard.cluster(v,f,64)

    def test_stage_updates_both_hashes_only_on_known_source(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            p=root/'direct_sculpt.py'
            p.write_text('def simplify(mesh):\n    mesh.simplify(100)\n')
            self.assertEqual(guard.stage(root),{})
            p.write_text('def simplify(mesh):\n    mesh.simplify(16777216)\n')
            manifest=guard.stage(root)
            self.assertEqual(set(manifest),{'direct_sculpt.py','sculpt_budget.py'})
            for name in manifest:
                self.assertEqual(guard.hashlib.sha256((root/name).read_bytes()).hexdigest(),manifest[name])
            self.assertEqual(guard.stage(root),{})

    def test_collapsed_and_invalid_data_rejected(self):
        f=np.array([[0,1,2]],np.int32)
        for v in (np.zeros((3,3)),np.full((3,3),np.nan)):
            with self.assertRaises(ValueError):guard.cluster(v,f,16)
