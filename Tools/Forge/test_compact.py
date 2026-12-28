"""Final packet checks with a moving cuff and a hand intentionally on the shaft."""
import unittest
import numpy as np
import hammer_seat as seat


class Compact(unittest.TestCase):
    def sample(self,x):
        m=object.__new__(seat.Motion)
        coords=[[x,0.,12.],[0.,0.,8.]]
        m.a=seat.Surface(['root','elbowL','wristL','palmL','rollL0','rollL1'],
                         [0,0,1,2,1,1],np.array([[0,0,0]]*2+[[0,0,5]]*4),
                         np.array(coords),np.array([[4,0,0,0],[3,0,0,0]]),
                         np.array([[1.,0,0,0]]*2))
        m.anchor=0
        m.frames=61
        m.local=np.broadcast_to(np.eye(3),(61,6,3,3)).copy()
        m.turn=np.broadcast_to(np.eye(3),(61,3,3))
        m.scale=1.
        m.center=np.zeros((61,3))
        return m

    def test_touches_are_limited_to_the_hand(self):
        result=seat.compact_clearance(self.sample(3.1))
        self.assertEqual((result['frames'],result['links']),(61,1))
        self.assertAlmostEqual(result['handle_cm'],.48)
        with self.assertRaises(ValueError):seat.compact_clearance(self.sample(1.2))

    def test_no_contact_with_barrel_even_on_last_frame(self):
        shot=self.sample(38.)
        shot.center[-1,2]=-57.
        with self.assertRaises(ValueError):seat.compact_clearance(shot)

    def test_sleeve_may_not_rotate_into_grip(self):
        shot=self.sample(2.95)
        shot.a.pos[0,1]=2.7
        shot.a.offset[4,0]=-1.4
        shot.a.rest[4,0]=-1.4
        shot.local[13,2]=seat.twist(np.array([0.,0.,1.6]))
        shot.center[:,1]=2.7
        with self.assertRaises(ValueError):seat.compact_clearance(shot)


if __name__=='__main__':unittest.main()
