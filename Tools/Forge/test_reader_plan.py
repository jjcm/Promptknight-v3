"""No model files or GPU needed. Covers reader stop, ranking and recovery."""
from math import isfinite, nan, inf
import unittest
from reader_plan import choose

class Training(unittest.TestCase):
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

    def test_finite_two_camera_measurements_required(self):
        for name in ("coils","people","legs6"):
            plan=choose(name,'auto')
            for scores,tail in [(dict(front=1.,side=nan),2.),(dict(front=2.),2.),
                                (dict(front=1.,side=1.),inf),(dict(front=-1.,side=1.),2.)]:
                self.assertFalse(plan.enough(7,scores,tail))
                self.assertEqual(plan.selection(7,scores,tail),(True,inf))

if __name__=="__main__":unittest.main()
