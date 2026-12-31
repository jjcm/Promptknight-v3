"""The smoothing prior must represent the same bind as four-slot skinning."""
import unittest
import numpy as np
from stretch import prior_weights


class AnchorTests(unittest.TestCase):
    def test_zero_padding_and_split_weights_keep_their_joint(self):
        joints=np.array([[4,15,4,4],[4,4,1,15],[4,4,4,4]],dtype='u1')
        weights=np.array([[.925,.075,0.,0.],[.8,.125,0.,.075],[1.,0.,0.,0.]],dtype='f')
        expanded=prior_weights(joints,weights,23)
        np.testing.assert_allclose(expanded[:,4],[.925,.925,1.])
        np.testing.assert_allclose(expanded[:,15],[.075,.075,0.])
        # Direct skinning sums all slots. Check deformation equivalence, too.
        rng=np.random.default_rng(127)
        bones=rng.normal(size=(23,3))
        expected=(bones[joints]*weights[:,:,None]).sum(axis=1)
        np.testing.assert_allclose(expanded@bones,expected,atol=1.e-12)

    def test_all_bodies_match_slotwise_skinning_independent_of_order(self):
        rng=np.random.default_rng(87)
        for n in (14,20,23,26,83):
            joints=rng.integers(n,size=(600,4))
            weights=rng.random(joints.shape)
            joints[::2,2:]=joints[::2,:1]
            weights[::3,1:]=0
            weights/=weights.sum(1,keepdims=True)
            expected=np.zeros((len(joints),n))
            for i in range(4):
                expected[np.arange(len(joints)),joints[:,i]]+=weights[:,i]
            order=rng.permutation(4)
            np.testing.assert_allclose(prior_weights(joints[:,order],weights[:,order],n),expected)

    def test_invalid_slots_never_change_joint_ownership_or_get_normalized(self):
        for j,w in (([0,1,0,-1],[1.,0,0,0]),([0,1,0,3],[1.,0,0,0]),
                    ([0,1,0,0],[1.,0,np.nan,0]),([0,0,0,0],[1.5,-.5,0,0]),
                    ([0,1,0,0],[.5,0,0,0]),([1],[1.])):
            with self.assertRaises(ValueError):
                prior_weights(np.array([j]),np.array([w]),3)


if __name__=='__main__':unittest.main()
