"""UV copies, exterior seams and visible holes in a two-layer costume."""
import unittest
from types import SimpleNamespace
from unittest.mock import patch

import numpy as np

import surface_gaps as gaps


def panels(recess=9.,split=.1,scale=1.):
    # Orthographic view looks from +X. Two panels are separated at the
    # middle. A third lies behind both. Outer hems are all open.
    vertices=[]
    faces=[]
    for x,lo,hi in [(0.,-32.,-split),(0.,split,32.),(-recess,-32.,32.)]:
        base=len(vertices)
        vertices.extend([[x,lo,14.],[x,hi,14.],[x,hi,86.],[x,lo,86.]])
        faces.extend([[base,base+1,base+2],[base,base+2,base+3]])
    return dict(v=np.array(vertices)*scale,f=np.array(faces,'i4'),uv=np.zeros((12,2)),
                tex=np.full((4,4,3),255,'u1'),n=np.tile([1.,0.,0.],(12,1)))


def measure(m,h=100.):
    lines,_=gaps.open_lines(m['v'],m['f'])
    return gaps.gap(m,lines,h,0.,grid=384)


class Visibility(unittest.TestCase):
    def test_only_inside_gaps(self):
        self.assertEqual(measure(panels(split=0.))['edges'],0)
        self.assertEqual(measure(panels(recess=.2,split=3.))['edges'],0)
        wide=measure(panels(split=3.))
        self.assertEqual(wide['edges'],2)
        self.assertAlmostEqual(wide['gap'],1.439,places=2)
        self.assertEqual(measure(panels(split=3.,scale=.2),20.),wide)
        self.assertFalse(gaps.widespread(gaps.score(panels(split=3.),100.)))

    def test_ignore_flat_duplicated_uvs(self):
        m=panels(split=0.)
        v=m['v'][m['f'].ravel()]
        f=np.arange(len(v)).reshape(-1,3)
        lines,edges=gaps.open_lines(v,f)
        self.assertEqual(len(lines),10)
        self.assertEqual(edges,14)
        self.assertIsNone(gaps.score(m,100.,screen=True))

    def test_multiple_views_needed(self):
        sheet=dict(open=6800,ratio=.058,visible=[240,233,229,132],gap=[2.5,2.5,2.2,1.2])
        self.assertTrue(gaps.widespread(sheet))
        for clean in (None,dict(sheet,ratio=.014),dict(sheet,open=24),
                      dict(sheet,gap=[2.,.3,.3,3.]),dict(sheet,visible=[240,3,8,128])):
            self.assertFalse(gaps.widespread(clean))
        self.assertFalse(gaps.improved(sheet,sheet))
        self.assertFalse(gaps.improved(sheet,dict(sheet,open=60,gap=[0.,0.,0.,1.3])))
        repaired=dict(sheet,open=220,gap=[.01,.02,.03,.02])
        self.assertTrue(gaps.improved(sheet,repaired))
        self.assertFalse(gaps.improved(sheet,dict(repaired,open=4400)))
        self.assertFalse(gaps.improved(sheet,dict(repaired,gap=[.6]*4)))

    def test_rejects_broken_fits(self):
        import fitcheck
        a=SimpleNamespace(key='sample',folder='private',surface=lambda:panels(),h=100.)
        self.assertIsNone(gaps.validate({'severe':True},a))
        audit=dict(rebuild_surface=True,openings=dict(open=5500,ratio=.05,visible=[200]*4,gap=[2.2]*4))
        with patch.object(gaps,'score',return_value=dict(open=0,ratio=0,visible=[0]*4,gap=[0]*4)),\
             patch.object(fitcheck,'probe',side_effect=[False,True,False,True,True]) as probe:
            with self.assertRaises(ValueError):gaps.validate(audit,a)
            with self.assertRaises(ValueError):gaps.validate(audit,a)
            self.assertEqual(gaps.validate(audit,a)['open'],0)
            self.assertEqual(probe.call_count,5)

    def test_invalid_mesh(self):
        m=panels()
        with self.assertRaises(ValueError):gaps.score(m,0.)
        with self.assertRaises(ValueError):gaps.open_lines(m['v'],m['f']-1)
        with self.assertRaises(ValueError):gaps.open_lines(m['v'],np.zeros_like(m['f']))


if __name__=='__main__':unittest.main()
