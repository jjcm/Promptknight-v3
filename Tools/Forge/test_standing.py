"""A highly tessellated shadow is not a large plinth."""
import unittest

import numpy as np

import standing


def fixture(dz=.001, floor=.0004, segments=9, scale=1.):
    # One connected subject with welded UV seams over a separate thin sheet.
    # The ground sheet has one tenth of the vertices, as in an early crab
    # reconstruction. Height and material coordinates are independent.
    a=np.linspace(0.,2*np.pi,36,endpoint=False)
    circle=np.column_stack([np.cos(a)*1.1,np.sin(a)*.6])
    points=[]
    def row(p,q):
        for j in range(len(p)):
            k=j-1
            points.extend((p[k],p[j],q[j],q[j],q[k],p[k]))
    def level(z):
        return np.column_stack([circle,np.full(len(a),z)])
    for x,y in zip(np.linspace(floor,1.,21)[:-1],np.linspace(floor,1.,21)[1:]):
        row(level(x),level(y))
    n=len(points)
    def line(x,z):
        return np.column_stack([np.full(segments,x),np.linspace(-.56,.56,segments),np.full(segments,z)])
    for x in np.linspace(-1.02,1.02,segments):
        row(line(x,0),line(x+.015,dz))
    # Connect all strips into a single ground component.
    for x,y in zip(np.linspace(-1.02,1.02,segments)[:-1],np.linspace(-1.02,1.02,segments)[1:]):
        points.extend([line(x,0)[0],line(x+.015,dz)[0],line(y,0)[0]])
    v=np.array(points,'f')*scale
    return dict(v=v,n=v*2,uv=np.arange(len(v)*2,dtype='f').reshape(-1,2),
                f=np.arange(len(v),dtype='i').reshape(-1,3)),n


class StageTests(unittest.TestCase):
    def test_detached_shadow_keeps_uv_seams(self):
        for scale in (1.,108.,.57):
            mesh,n=fixture(scale=scale)
            with self.subTest(scale=scale):
                use=len(mesh['v'])
                self.assertTrue(.09<(use-n)/use<.25)
                expected={k:m[:n//3 if k=='f' else n].copy() for k,m in mesh.items()}
                report=standing.strip_stage(mesh)
                self.assertEqual(report['parts'],1)
                self.assertEqual(report['vertices'],use-n)
                self.assertEqual(report['faces'],(use-n)//3)
                for k,value in mesh.items():
                    np.testing.assert_array_equal(value,expected[k])
                self.assertIsNone(standing.strip_stage(mesh))

    def test_ambiguous_shapes_rejected(self):
        for cfg in [dict(dz=.016),dict(floor=.021),dict(segments=30)]:
            mesh,n=fixture(**cfg)
            with self.subTest(**cfg), self.assertRaises(ValueError):
                standing.strip_stage(mesh)


if __name__=='__main__':
    unittest.main()
