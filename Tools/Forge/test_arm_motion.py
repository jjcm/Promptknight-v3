"""Signed arm turns and rollback in the local stock-clearance solve."""
import unittest
from unittest.mock import patch
import numpy as np
from scipy.spatial.transform import Rotation

import bracing
from test_bracing import example


def turn(clip,angles,side='R'):
    joint=clip.actor.index['elbow'+side]
    for pose,angle in zip(clip.poses,angles):
        pose.r[joint]=Rotation.from_euler('y',angle,degrees=True).as_matrix()


class ArmMotion(unittest.TestCase):
    def setUp(self):
        self.actor,self.clip=example()
        self.clip.meta['face_clearance_cm']=1.9
        self.cols=np.array([[self.actor.index[joint+side]
                            for joint in ('clavicle','shoulder','elbow')] for side in 'RL'])

    def test_seam_is_measured_only_when_looping(self):
        turn(self.clip,np.arange(14)*2.,'L')
        self.assertGreater(bracing.arm_risk(self.clip,self.cols),1.)
        self.clip.loop=False
        self.assertLess(bracing.arm_risk(self.clip,self.cols),.1)

    def test_reach_speed_checks_the_return_to_frame_zero(self):
        offsets=np.array([[0.,0.,0.],[0.,1.5,2.],[0.,3.,4.]])
        for loop in (True,False):
            distance,speed=bracing.reach_motion(offsets,loop)
            np.testing.assert_allclose(distance,[0.,2.5,5.])
            np.testing.assert_allclose(speed,[2.5,2.5,5.] if loop else [2.5,2.5])
            self.assertEqual(speed.max()*45.>158.,loop)

    def test_visible_reversal_with_constant_speed(self):
        self.clip.duration=14./60.
        turn(self.clip,[0.,16.]*7)
        self.assertGreater(bracing.arm_risk(self.clip,self.cols),1.)
        turn(self.clip,[0.,2.]*7)
        self.assertLess(bracing.arm_risk(self.clip,self.cols),.2)

    def solve(self,before,after,reject=False,seed=False,reach=False):
        calls=[]
        def candidate(frame,**kw):
            calls.append(frame.bounded)
            self.assertEqual(frame.clip.meta['face_clearance_cm'],1.9)
            if not frame.bounded and seed:frame.phase[3,3]=1.
            trial=after(frame) if callable(after) and frame.bounded else after
            angle=trial if frame.bounded else before
            turn(frame.clip,[0.,angle]+[0.]*12)
            for pose in frame.clip.poses:
                pose.p=pose.p.copy()
                pose.r=pose.r.copy()
                pose.weapon=np.array([0.,0.,angle])
            frame.clip.meta['face_clearance_cm']=angle
            if frame.bounded and reach and not frame.guard_reach:
                frame.outside_reach=True
                return
            if frame.bounded and reject:return
            return dict(degrees=angle)
        with patch.object(bracing,'field',return_value=None), \
             patch.object(bracing.Frame,'model'), \
             patch.object(bracing.Frame,'near',return_value=np.array([-1.])), \
             patch.object(bracing.Frame,'solve',candidate):
            return bracing.fit(self.clip),calls

    def test_reach_retry_only_for_a_failed_loop_limit(self):
        self.clip.name='ready_smg'
        record,calls=self.solve(41.,13.,reach=True)
        self.assertEqual(calls,[False,True,True])
        self.assertTrue(record['guided_reach'])
        self.assertEqual(record['degrees'],13.)
        self.setUp()
        self.clip.name='ready_smg'
        self.clip.loop=False
        record,calls=self.solve(41.,13.,reach=True)
        self.assertEqual(calls,[False,True])
        self.assertEqual(record['degrees'],41.)

    def test_accept_reduced_turn_only(self):
        record,calls=self.solve(70.,14.)
        self.assertEqual(calls,[False,True])
        self.assertEqual(record['degrees'],14.)
        self.assertGreater(record['arm_risk_before'],record['arm_risk_after'])
        self.assertAlmostEqual(self.clip.meta['face_clearance_cm'],14.)

    def test_no_second_pass_on_stable_grip(self):
        record,calls=self.solve(4.,2.)
        self.assertEqual(calls,[False])
        self.assertEqual(record,dict(degrees=4.))

    def test_fixed_grip_can_retry_after_worse_turn(self):
        self.clip.name='ready_rifle'
        def turn_trial(frame):
            if not frame.phase.any():return 78.
            self.assertTrue(0.<frame.phase[2,3]<frame.phase[3,3]<1.)
            np.testing.assert_array_equal(frame.phase[:,11],0.)
            return 14.
        record,calls=self.solve(74.,turn_trial,seed=True)
        self.assertEqual(calls,[False,True,True])
        self.assertEqual(record['degrees'],14.)
        self.assertEqual(record['seed_seconds'],.065)
        self.assertEqual(self.clip.poses[1].weapon[2],14.)

    def test_later_slide_candidate_cannot_override_better_fit(self):
        angles=iter([61.,34.,57.])
        record,calls=self.solve(72.,lambda frame:next(angles),seed=True)
        self.assertEqual(calls,[False,True,True,True])
        self.assertEqual(record['degrees'],34.)
        self.assertEqual(record['seed_seconds'],.021)
        self.assertEqual(self.clip.meta['face_clearance_cm'],34.)
        self.assertEqual(self.clip.poses[1].weapon[2],34.)

    def test_rollback_after_worse_candidate_or_clearance_failure(self):
        for angle,rejected in [(75.,False),(7.,True)]:
            self.setUp()
            record,calls=self.solve(56.,angle,rejected)
            self.assertEqual(record,dict(degrees=56.))
            self.assertEqual(self.clip.meta['face_clearance_cm'],56.)
            self.assertEqual(self.clip.poses[6].weapon[2],56.)
            joint=self.actor.index['elbowR']
            matrix=Rotation.from_matrix(self.clip.poses[1].r[joint])
            self.assertAlmostEqual(np.degrees(matrix.magnitude()),56.)


if __name__=='__main__':unittest.main()
