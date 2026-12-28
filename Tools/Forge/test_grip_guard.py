"""Exercise the post-stretch contact repair without footage or a GPU."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import numpy as np
import grip_guard as guard


def fixture():
    # A strip, an isolated triangle a hair from its end and a UV-split twin.
    p=[[float(x),float(y),0.] for x in range(14) for y in range(2)]
    p.extend([[0.,0.,.01],[0.,1.,.01],[1.,0.,.01],p[0]])
    f=[]
    for i in range(0,26,2):f.extend([[i,i+1,i+2],[i+1,i+3,i+2]])
    f.append([28,29,30])
    surface=dict(v=np.array(p),f=np.array(f),joints=np.tile([4,1,2,3],(len(p),1)),
                 weights=np.tile([.94,.03,.02,.01],(len(p),1)))
    rest=dict(joints=np.tile([1,0,2,3],(len(p),1)),weights=np.tile([.7,.21,.08,.01],(len(p),1)))
    return surface,rest


class ProtectionTests(unittest.TestCase):
    def test_welded_and_local(self):
        surface,rest=fixture()
        before=surface["weights"].copy()
        result,n=guard.feather(surface,rest,[31],5)
        self.assertTrue(3<n<28)
        np.testing.assert_allclose(result["weights"].sum(axis=1),1.)
        self.assertTrue(np.isfinite(result["weights"]).all() and result["weights"].min()>=0)
        for field in ("weights","joints"):
            np.testing.assert_allclose(result[field][31],result[field][0])
            np.testing.assert_allclose(result[field][0],rest[field][0])
            np.testing.assert_allclose(result[field][24:31],surface[field][24:31])
        np.testing.assert_array_equal(before,surface["weights"])
        self.assertTrue(any(0.1<x<.7 for x in result["weights"][:,0]))
        self.assertTrue(np.array_equal(result["v"],surface["v"]))

    def test_interrupt_keeps_previous_file(self):
        with tempfile.TemporaryDirectory() as temp:
            d=Path(temp)
            model,_=fixture()
            guard.install(d,model)
            last=(d/"surface.npz").read_bytes()
            with patch.object(np,"savez",side_effect=OSError("full")):
                with self.assertRaises(OSError):guard.install(d,model)
            self.assertEqual(last,(d/"surface.npz").read_bytes())


if __name__=="__main__":unittest.main()
