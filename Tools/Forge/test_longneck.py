"""Geometry controls for the narrow-neck, paired ear adjustment."""
import unittest
import numpy as np
import longneck


class LongNeck(unittest.TestCase):
    def draw(self,height=1.,sign=1.,spec=None,kind='both',neck=.62):
        rng=np.random.default_rng(421)
        def cloud(center,width,n=320):
            return center+rng.uniform(-1.,1.,size=(n,3))*width
        vertices=[cloud([.205,0.,.62],[.04,.062,.02]),
                  cloud([.23,0.,.72],[.04,.049,.02]),
                  cloud([.255,0.,.78],[.04,.049,.02]),
                  cloud([.455,0.,.85],[.035,.034,.016]),
                  cloud([.32,0.,.943],[.018,.033,.04])]
        for side in (1.,-1.):
            if kind in ('both','wide','short') or (side>0 and kind=='single'):
                vertices.append(cloud([.32,.081*side,.918],[.015,.034,.017]))
        if kind=='wide':
            vertices.append(cloud([.255,0.,.78],[.04,.18,.02]))
        if kind=='short':
            vertices[3][:,2]-=.11
        v=np.concatenate(vertices)*[height,height*sign,height]
        hint={} if spec is None else spec
        return longneck.measure(dict({'original':'Giraffe in a vest','rig':'quadruped'},**hint),
                                v,height,height*.213,height*neck)

    def test_measured_skull_and_lateral_ears(self):
        for h,sign in ((1.,1.),(183.,-1.),(2.4,1.)):
            for hint in ('A llama','two giraffes','Long-necked quadruped'):
                result=self.draw(h,sign,dict(original=hint))
                np.testing.assert_allclose(np.array(result['head'])/h,[.32,0.,.875],atol=.01)
                np.testing.assert_allclose(np.array(result['neck'])/h,[.205,0.,.62],atol=.01)
                self.assertGreater(result['nose'][0],.12*h)
                self.assertGreater(result['earR']['tip'][1],.084*h)
                self.assertLess(result['earL']['tip'][1],-.084*h)

    def test_require_original_hint_rig_and_both_ears(self):
        for hint in (dict(original='Bulldog',prompt='Like a giraffe'),dict(original='giraffelike'),
                     dict(rig='humanoid'),dict(landmarks={'head':[0.,0.,.9]})):
            self.assertIsNone(self.draw(spec=hint))
        for kind in ('single','horns','wide','short'):
            self.assertIsNone(self.draw(kind=kind))
        for neck in (.25,.78):
            self.assertIsNone(self.draw(neck=neck))

    def test_horns_do_not_follow_ear_tips(self):
        for h in (1.,167.):
            spot=self.draw(h)
            v=np.array([[.15,.1,.44],[-.20,.1,.94],[.23,0.,.72],[.49,0.,.85],
                        [.318,.03,.97],[.318,-.03,.97],[.32,.11,.94],[.32,-.11,.94],
                        [.31,.03,.60],[.32,-.056,.92]])*h
            names=['spine','hipL','neck','head','earR','earL']
            before=np.tile([.85,.15,0.,0.,0.,0.],(len(v),1))
            changed=longneck.blend(spot,v,names,h,before)
            self.assertGreaterEqual(changed.min(),0.)
            np.testing.assert_allclose(changed.sum(axis=1),1.)
            np.testing.assert_array_equal(changed[:2],before[:2])
            np.testing.assert_array_equal(changed[2:8],np.eye(6)[[2,3,3,3,4,5]])
            self.assertGreater(changed[8,0],0.)
            self.assertGreater(changed[8,2],0.)


if __name__=='__main__':unittest.main()
