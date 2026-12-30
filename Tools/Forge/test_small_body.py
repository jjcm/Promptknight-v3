"""Arm landmarks on a synthetic large dome with two hanging sleeves."""
import unittest
import numpy as np
import small_body


def model():
    rng=np.random.default_rng(8794)
    rows=[]
    for sign in (-1,1):
        t=rng.uniform(.25,.62,5000)
        phi=rng.uniform(0.,2.*np.pi,len(t))
        rows.append(np.column_stack([.061*np.cos(phi),sign*t,.47-.70*(t-.28)+.068*np.sin(phi)]))
    dome=rng.normal(size=(9000,3))
    dome/=np.linalg.norm(dome,axis=1)[:,None]
    rows.append(dome*[.29,.32,.23]+[0.,0.,.763])
    shape=dict(shoulder=.694,socket=.334,collar=.89,pit=.39,seam=.28,width=.275,depth=.56,cap=.88)
    return np.vstack(rows),shape


class Hanging(unittest.TestCase):
    def test_dome(self):
        pts,shape=model()
        sample=small_body.hanging(pts,1.,.292,shape)
        self.assertIsNotNone(sample)
        self.assertLess(sample['shoulder'],.55)
        self.assertGreater(sample['shoulder'],.45)
        self.assertGreater(sample['collar'],sample['shoulder'])
        self.assertNotIn('hanging',shape)
        for key,s in [('R',1),('L',-1)]:
            arm=sample['hanging'][key]
            self.assertLess(arm[2][2],arm[0][2])
            self.assertGreater(arm[2][1]*s,arm[1][1]*s)
            self.assertTrue(all((np.linalg.norm(pts-q,axis=1)<.086).sum()>12 for q in arm))
        for scale in (115.,202.):
            m=small_body.hanging(pts*scale,scale,.292,{k:v*scale for k,v in shape.items()})
            np.testing.assert_allclose(m['shoulder']/scale,sample['shoulder'])

    def test_no_single_arm_or_special_mount(self):
        pts,shape=model()
        self.assertIsNone(small_body.hanging(pts[pts[:,1]<.27],1.,.292,shape))
        self.assertIsNone(small_body.hanging(pts,1.,.292,dict(shape,wing_mount=1)))
        self.assertIsNone(small_body.hanging(pts,1.,.292,dict(shape,shoulder=.485)))
        self.assertIsNone(small_body.hanging(pts[pts[:,2]<.58],1.,.292,shape))

    def test_raised_or_unbalanced_hands(self):
        pts,shape=model()
        pts[(pts[:,1]>.45),2]+=.30
        self.assertIsNone(small_body.hanging(pts,1.,.292,shape))

    def test_never_move_nonmatching_accessories(self):
        pts,_=model()
        pts[0]=[-.45,.36,.56]
        m=dict(v=pts.copy())
        self.assertIsNone(small_body.curl(m,1.,dict(original='a diver')))
        np.testing.assert_array_equal(pts,m['v'])


if __name__=='__main__':unittest.main()
