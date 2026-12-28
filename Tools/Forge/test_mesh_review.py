"""UV seams, overlapping sheets and a small intentionally low-poly surface."""
import json,tempfile,unittest
from pathlib import Path
import numpy as np
import mesh_review as review


class SurfaceReview(unittest.TestCase):
    def test_measure(self):
        v=np.array([[0,0,0],[1,0,0],[1,1,0],[0,1,0],[1,1,0],[0,0,0]],dtype=float)
        f=np.array([[0,1,2],[5,4,3],[1,1,3]])
        a=review.measure(v,f,72000)
        self.assertEqual((a['edges'],a['triangles'],a['boundary'],a['shared']),(5,2,4,0))
        self.assertFalse(review.damaged(a))
        b=review.measure(v,np.vstack((f,[4,5,1])),72000)
        self.assertEqual(b['shared'],1)
        with self.assertRaises(ValueError):
            review.measure(v,f+17,72000)

    def test_screen(self):
        # Simulate reduction that leaves coincident sheets across a garment.
        v=np.arange(140*3,dtype=float).reshape(-1,3)
        v[:,1]=np.cos(v[:,0])
        f=np.array([[i,i+1,i+2] for i in range(len(v)-2)])
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/'human.glb'
            report=Path(d)/'Inspections/mesh-0.json'
            path.with_suffix('.json').write_text(json.dumps(dict(options=dict(triangles=72000))))
            with self.assertRaisesRegex(ValueError,'overlapping'):
                review.screen(dict(v=v,f=np.tile(f,(3,1))),path,report)
            self.assertTrue(json.loads(report.read_text())['rejected'])
            review.screen(dict(v=v,f=f),path,report)
            self.assertFalse(json.loads(report.read_text())['rejected'])

    def test_decision(self):
        def test(n,e,shared):
            return review.damaged(dict(triangles=n,budget=72000,edges=e,shared=shared))
        self.assertTrue(test(29227,40523,4131))
        self.assertFalse(test(63846,105113,575))
        self.assertFalse(test(70854,107390,34))
        self.assertFalse(test(29000,42000,72))


if __name__=='__main__':
    unittest.main()
