"""Projection and time continuity for the secondary crawler mallet tilt."""
import unittest
import numpy as np
from scipy.spatial.transform import Rotation
import gimbal

class Tilt(unittest.TestCase):
    def test_cap_and_axis(self):
        v=np.array([[21,0,65],[-21,0,65],[0,-12.4,65],[0,0,52.6],[23,0,65],[0,0,65]])
        np.testing.assert_allclose(gimbal.clearance(v),[0,0,0,0,2,-12.4],atol=1e-10)

    def test_approach(self):
        # One cap passes close to a long, curved feeler. Test both sides
        # and two weapon scales with a synthetic band of skin vertices.
        grid=np.linspace(0.,2.*np.pi,44)
        for side,scale in [(-1,.85),(1,1.2)]:
            frames=[]
            for i in range(61):
                x=side*(18.4+.085*(i-31)**2+.39*np.cos(grid))
                y=4.2+.32*np.sin(grid)
                z=74.5+.51*np.cos(grid)
                pts=np.stack((x,y,z),axis=1)
                frames.append(gimbal.nearby(pts,scale))
            self.assertLess(gimbal.clearance(frames[31]).min(),0.)
            turns=gimbal.diagonal(frames,scale)
            self.assertIsNotNone(turns)
            np.testing.assert_allclose(turns[[0,60]],np.repeat(np.eye(3)[None],2,axis=0))
            rot=Rotation.from_matrix(turns)
            self.assertLessEqual(rot.magnitude().max(),gimbal.LIMIT+1e-12)
            self.assertLess(np.linalg.norm(np.diff(rot.as_rotvec(),axis=0),axis=1).max(),.03)
            self.assertGreater(np.abs(rot.as_rotvec()[:,1]).max(),.01)
            gaps=[gimbal.clearance(v@r).min()*scale for v,r in zip(frames,turns) if len(v)]
            self.assertGreaterEqual(min(gaps),gimbal.MARGIN_CM)
            np.testing.assert_array_equal(turns,gimbal.diagonal(frames,scale))

    def test_rejections(self):
        frames=[[] for _ in range(61)]
        self.assertIsNone(gimbal.diagonal(frames,1.))
        frames[32]=np.array([[0.,0.,65.]])
        self.assertIsNone(gimbal.diagonal(frames,1.))
        frames[32]=[]
        frames[4]=np.array([[20.,12.,65.]])
        self.assertIsNone(gimbal.diagonal(frames,1.))

    def test_filter_conservative(self):
        rng=np.random.default_rng(372)
        tip=rng.uniform([-21.,-12.4,52.6],[21.,12.4,77.4],size=(4096,3))
        pts=tip[gimbal.clearance(tip)<0.]
        for axis in np.linspace(0,np.pi*2,12):
            r=Rotation.from_rotvec(gimbal.LIMIT*np.array([np.cos(axis),np.sin(axis),0.]))
            tilted=r.apply(pts)
            self.assertEqual(len(gimbal.nearby(tilted,1.4)),len(pts))

if __name__=="__main__":unittest.main()
