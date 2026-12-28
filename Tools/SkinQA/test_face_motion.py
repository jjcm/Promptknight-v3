"""Deterministic frame selection and follow-up clip coverage."""
from pathlib import Path
import sys
import unittest

import numpy as np
from scipy.spatial.transform import Rotation

sys.path.insert(0,str(Path(__file__).resolve().parent))
import face_motion as face


class FaceMotion(unittest.TestCase):
    def test_different_frames_for_pose_head_and_possible_obstruction(self):
        p=np.zeros((30,4,3))
        p[:,2]=[1,8,5]
        p[:,3]=[20,10,5]
        p[22,2]=[1,0,6]
        r=np.broadcast_to(np.eye(3),p.shape+(3,)).copy()
        r[5,3]=Rotation.from_euler('z',1.7).as_matrix()
        r[15,0]=Rotation.from_euler('y',1.3).as_matrix()
        choice=face.choices(p,r,0,1,np.array([[1,0,1],[-1,0,1]]),np.eye(3))
        self.assertEqual(choice,[5,15,22])
        r[3,2,0,0]=np.nan
        with self.assertRaises(ValueError):face.choices(p,r,0,1,np.ones((2,3)),np.eye(3))

    def test_static_head_still_gets_three_distinct_frames(self):
        p=np.zeros((10,3,3))
        r=np.broadcast_to(np.eye(3),p.shape+(3,))
        choices=face.choices(p,r,0,1,np.ones((2,3)),np.eye(3))
        self.assertEqual(len(set(choices)),3)

    def test_one_hand_in_front_of_the_face_can_cross_a_loop(self):
        checks=[dict(track='aim',frame=i,visible=[.25 if i in {0,1,7} else .9,.9]) for i in range(8)]
        loop=face.span(checks,{'aim':(1.,0,True,[0]*8)})
        cut=face.span(checks,{'aim':(.875,0,False,[0]*8)})
        self.assertEqual(loop['longest_below_half_s'],.375)
        self.assertEqual(cut['longest_below_half_s'],.25)
        self.assertEqual(loop['both_below_half'],0)
        self.assertEqual(loop['additional_frames'],8)
        with self.assertRaises(ValueError):face.span(checks[:-1],{'aim':(1.,0,True,[0]*8)})

    def test_stock_aggregate_contains_no_actor_names_or_operator_photos(self):
        import wardrobe_motion
        stub=dict(welded_splits=5,lip_splits=2,edges=100,tracks=51,frames=175,over_5pct=4,
                  over_10pct=0,peak_growth_cm=12.,worst='sensitive')
        controls=dict(controls=True,frames=153,projections=306,tracks=51,partially_occluded=1,
                      heavily_separated=0,both_occluded=0,baseline_visible=.83,
                      review=['local-file.jpg'])
        rows=[dict(name='test-case',surface=stub,eyes=controls),
              dict(name='test-two',surface=stub,eyes=dict(controls=False))]
        result=wardrobe_motion.summarize(rows)
        self.assertEqual(result['surface']['edge_frames'],35000)
        self.assertEqual(result['surface']['actors_over_5pct'],2)
        self.assertEqual(result['open_eye_geometry']['projections'],306)
        self.assertEqual(result['open_eye_geometry']['actors'],1)
        for text in ('sensitive','local-file','test-case','test-two'):
            self.assertNotIn(text,str(result))

    def test_reject_missing_or_invalid_measurements(self):
        checks=[dict(track=name,frame=i,visible=[.88,.93],separated=[.02,0.])
                for name in face.TRACKS for i in (3,7,9)]
        self.assertEqual(face.summary(checks)['projections'],306)
        with self.assertRaises(ValueError):face.summary(checks[:-1])
        checks[0]['visible'][1]=np.nan
        with self.assertRaises(ValueError):face.summary(checks)


if __name__=='__main__':unittest.main()
