"""No model files or GPU needed. Covers reader stop, ranking and recovery."""
from math import isfinite, nan, inf
import unittest
from reader_plan import choose,floating_landmarks,persistent_biped_error

class Training(unittest.TestCase):
    def test_soft_hover_transfer_is_one_exact_landmark_layout(self):
        rigid='pelvis chest head crest motor finR0 finR1 finR2 finL0 finL1 finL2 tail0 tail1 tail2 nose faceL faceR rim'.split()
        soft=['keel' if s=='motor' else s for s in rigid]
        self.assertTrue(floating_landmarks('hover',tuple(rigid),soft))
        self.assertFalse(floating_landmarks('hover',soft,rigid))
        self.assertFalse(floating_landmarks('wings',rigid,soft))
        self.assertFalse(floating_landmarks('hover',rigid[:-1],soft[:-1]))
        for j in range(len(rigid)):
            for group in (rigid,soft):
                original=group[j]
                group[j]='another'
                self.assertFalse(floating_landmarks('hover',rigid,soft))
                group[j]=original

    def test_recovery_only_on_automatic_octopus(self):
        for family in ("coils","people","serpent","legs6","legs8","hover","paws"):
            automatic=choose(family,"auto")
            legacy=choose(family,"short" if family in ("coils","people") else "reference")
            if family!="coils":
                self.assertEqual(automatic,legacy)
                continue
            self.assertEqual((legacy.main,legacy.extra),(5,2))
            self.assertEqual((automatic.main,automatic.extra),(5,5))
            self.assertEqual(automatic.quality,legacy.quality)
            for j in range(5):
                for t in range(117):
                    self.assertEqual(automatic.steps(j,t,117),legacy.steps(j,t,117))
            for j in range(10):
                for t in range(117):
                    for rate in automatic.steps(j,t,117):
                        self.assertTrue(isfinite(rate) and 0<rate<=automatic.head)
            with self.assertRaises(ValueError): automatic.steps(10,0,117)
            with self.assertRaises(ValueError): automatic.steps(0,117,117)
            with self.assertRaises(ValueError): choose(family,"auto",batch=32)

    def test_crawler_calibration_is_opt_in(self):
        for layout in ('legs6','legs8'):
            plan=choose(layout,'short')
            self.assertEqual(plan.quality,choose(layout,'reference').quality)
            self.assertEqual(choose(layout,'auto'),choose(layout,'reference'))
            self.assertFalse(plan.enough(3,dict(front=2.,side=2.4),4.))
            self.assertFalse(plan.enough(3,dict(front=2.,side=2.2),5.1))
            self.assertTrue(plan.enough(3,dict(front=2.,side=2.2),4.8))

    def test_first_pass_is_never_undone(self):
        plan=choose("coils","auto")
        miss=plan.selection(6,dict(front=1.5,side=1.51),7.56)
        passed=plan.selection(8,dict(front=2.93,side=2.46),7.336)
        self.assertTrue(passed[1]>miss[1])
        self.assertLess(passed,miss)
        self.assertFalse(passed[0])
        self.assertTrue(miss[0])
        self.assertFalse(plan.enough(0,dict(front=1.,side=1.2),3.))
        self.assertTrue(plan.enough(1,dict(front=1.,side=1.2),3.))
        self.assertFalse(plan.enough(8,dict(front=3.12,side=2.),7.336))
        self.assertFalse(plan.enough(8,dict(front=2.93,side=2.),7.4))

    def test_persistent_biped_miss_skips_only_rejected_short_passes(self):
        def decide(seq,family='people',policy='auto',plan=None):
            return persistent_biped_error(family,policy,plan or choose(family,policy),seq)
        first=dict(epoch=0,means=dict(front=2.59,side=4.47),p95=8.40)
        second=dict(epoch=1,means=dict(front=2.07,side=3.99),p95=7.91)
        pair=[first,second]
        self.assertTrue(decide(pair))
        self.assertFalse(decide(pair,'coils'))
        self.assertFalse(decide(pair,'legs6'))
        self.assertFalse(decide(pair,policy='short'))
        self.assertFalse(decide(pair,policy='reference'))
        self.assertFalse(decide(pair,plan=choose('people','reference')))
        for seq in ([],[first],[first,first],[second,first],pair+[second]):
            self.assertFalse(decide(seq))
        # Retain both the late wizard recovery and a difficult but
        # improving single angle. Noise can move between cameras.
        for e in (dict(second,p95=5.77,means=dict(front=1.81,side=2.61)),
                  dict(second,p95=7.49),dict(second,p95=nan),dict(second,p95=inf),
                  dict(second,means=dict(front=3.99,side=2.07)),
                  dict(second,means=dict(front=2.07,side=3.599)),
                  dict(second,means=dict(front=-1.,side=3.99)),
                  dict(second,means=dict(front=nan,side=3.99)),
                  dict(second,means=dict(side=3.99)),None,{}):
            self.assertFalse(decide([first,e]),e)
        for view in ('front','side'):
            both=[dict(e,means={'front':2.,'side':2.,view:3.77}) for e in pair]
            self.assertTrue(decide(both))

    def test_finite_two_camera_measurements_required(self):
        for name in ("coils","people","legs6"):
            plan=choose(name,'auto')
            for scores,tail in [(dict(front=1.,side=nan),2.),(dict(front=2.),2.),
                                (dict(front=1.,side=1.),inf),(dict(front=-1.,side=1.),2.)]:
                self.assertFalse(plan.enough(7,scores,tail))
                self.assertEqual(plan.selection(7,scores,tail),(True,inf))

if __name__=="__main__":unittest.main()
