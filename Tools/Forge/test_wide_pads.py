"""Low-profile insects with broad, separated walking shoes."""
import unittest
import numpy as np
from carapace import find_feet

BASE=np.array([-1.7,-1.6,0.])
DX=.025

def pads(*,pairs=3,shift=0.,raise_by=0.,missing=False,narrow=False,join=False):
    # The large front pad spans 0.45 x 0.35 in plan, normalized to
    # standing height. The smaller neighbours keep a lower profile.
    p=np.zeros((137,129,44),dtype=bool)
    for side in (1,-1):
        for j in range(pairs):
            if j==0 and side<0 and missing:continue
            center=1.14-.76*j if pairs>3 else .8-.8*j
            x=round((center+(shift if j==0 and side<0 else 0)-BASE[0])/DX)
            y=round((side*(.94 if j==0 else 1.1)-BASE[1])/DX)
            z=round((raise_by if j==0 else 0)/DX)
            a,b=(9,7) if j==0 and not narrow else (7,5)
            p[x-a:x+a+1,y-b:y+b+1,z:18]=True
        if join:p[68:101,round((side-BASE[1])/DX),:18]=True
    return p

class WalkingShoes(unittest.TestCase):
    def test_broad_symmetric_feet(self):
        for count in (3,4):
            evidence={}
            v=pads(pairs=count)
            pts,_=find_feet(v,BASE,DX,count,evidence=evidence)
            self.assertEqual(pts.shape,(count,2,3))
            self.assertEqual(evidence['broad_pads']['pairs'],count)
            np.testing.assert_allclose(pts[:,0],pts[:,1]*[1,-1,1],atol=.001)
            self.assertTrue(np.all(np.diff(pts[:,0,0])<-.6))

    def test_regular_pads_keep_the_original_solution(self):
        evidence={}
        pts,_=find_feet(pads(narrow=True),BASE,DX,3,evidence=evidence)
        self.assertEqual(pts.shape,(3,2,3))
        self.assertFalse(evidence)

    def test_no_surplus_or_lost_or_raised_pads(self):
        for problem in [dict(missing=True),dict(shift=.23),dict(raise_by=.125),
                        dict(pairs=4),dict(join=True)]:
            with self.subTest(problem),self.assertRaises(ValueError):
                find_feet(pads(**problem),BASE,DX,3)

if __name__=='__main__':unittest.main()
