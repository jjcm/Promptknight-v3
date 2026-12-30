"""Check the order of the production camera and hammer gates without GPUs."""
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import produce


class Review(unittest.TestCase):
    def setUp(self):
        home = tempfile.TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.addCleanup(os.chdir, os.getcwd())
        os.chdir(home.name)
        self.job = produce.Production({"id": "creature"})
        self.job.runfolder.mkdir(parents=True)
        self.shots = []
        self.angles = [[], [], []]
        self.hits = [2]
        self.saved = 0
        self.job.update = lambda *a, **k: None
        self.job.corrections = self.shoot
        self.job.commit_cameras = self.commit
        calls = patch.object(produce, "run", self.run_script)
        calls.start()
        self.addCleanup(calls.stop)

    def commit(self):
        self.saved += 1

    def shoot(self, jobs, attempt):
        self.assertEqual(attempt, len(self.shots) + 1)
        wave = [Path(n).stem for n in jobs.read_text().splitlines()]
        self.assertTrue(wave)
        self.assertEqual(len(wave), len(set(wave)))
        self.shots.append(wave)
        return len(wave)

    def run_script(self, py, script, role, *args):
        self.assertEqual(role, self.job.key)
        if script.name == "hammer_review.py":
            receipt = self.job.runfolder / "hammer.json"
            receipt.write_text(json.dumps({"count": self.hits.pop(0)}))
            return
        if script.name == "camera_check.py":
            shots = self.angles.pop(0)
        else:
            self.assertEqual(script.name, "mallet.py")
            shots = ["swing_v" + str(args[1])]
        args[-1].write_text("".join("runs/creature/cues/" + s + ".json\n" for s in shots))

    def expect(self, *waves):
        self.job.review_paired()
        self.assertEqual(self.shots, list(waves))
        self.assertEqual(self.saved, 1)
        self.assertFalse(self.hits)

    def test_clean(self):
        self.expect()

    def test_one_hit_needs_one_retry(self):
        self.hits = [1, 1]
        self.expect(["swing_v1"])

    def test_crab(self):
        self.hits = [0, 1]
        first = [a + "_v21" for a in ("walk", "run", "left", "right")]
        self.angles = [first, ["right_v22"], []]
        self.expect(first + ["swing_v1"], ["right_v22"])

    def test_both_miss_twice(self):
        self.hits = [0, 0, 2]
        self.angles = [["run_v21"], ["run_v22"], ["run_v23", "run_v24"]]
        self.expect(["run_v21", "swing_v1"], ["run_v22", "swing_v2"], ["run_v23", "run_v24"])

    def test_stop_at_good_body(self):
        self.hits = [0, 0, 1]
        self.angles = [["left_v21"], []]
        self.expect(["left_v21", "swing_v1"], ["swing_v2"])

    def test_no_hammer_no_commit(self):
        self.hits = [0, 0, 0]
        with self.assertRaisesRegex(produce.Problem, "No clear hammer swing"):
            self.job.review_paired()
        self.assertEqual(self.shots, [["swing_v1"], ["swing_v2"]])
        self.assertEqual(self.saved, 0)

    def test_failure_keeps_only_bounded_diagnostics(self):
        data=dict(attempts=[dict(check='travel'),dict(check='arc',reason='test-only'),
                            dict(check='/path/private'),dict(check='slip')])
        with self.assertRaises(produce.Problem) as raised:
            self.job.swing_failure(data)
        self.assertEqual(raised.exception.code,'swing')
        self.assertEqual(self.job.summary['swing_checks'],['travel','arc'])

    def test_all_missing_arcs(self):
        result=dict(attempts=[dict(check='arc',reason='not public') for _ in range(3)])
        with self.assertRaises(produce.Problem) as raised:self.job.swing_failure(result)
        self.assertEqual(raised.exception.code,'swing_arc')
        self.assertEqual(self.job.summary['swing_attempts'],3)
        self.assertNotIn('not public',str(self.job.summary))
        resumed=produce.Production(self.job.request)
        self.assertEqual(resumed.summary['swing_checks'],['arc']*3)
        self.assertEqual(resumed.summary['swing_attempts'],3)
        self.assertNotIn('not public',str(resumed.summary))

    def test_recovery_receipt(self):
        self.job.note_swing(dict(selected=dict(arc_source='two_wrists'),
                                 attempts=[dict(check='arc'),dict(check=None)]))
        self.assertEqual(self.job.summary['swing_checks'],['arc'])
        self.assertEqual(self.job.summary['swing_source'],'two_wrists')
        self.assertEqual(self.job.summary['swing_attempts'],2)

    def test_grip_follows_final_review(self):
        selected=dict(rig='biped',one_hand='wide',recorded_one_hand=False)
        hit=dict(check='shaft_clearance',hold='right',frame=14,strike=1,zone='waist',gap_cm=-1.06)
        self.job.note_swing(dict(selected=selected,attempts=[dict(conflicts=[hit])]))
        self.assertEqual(self.job.summary['swing_hold'],'wide')
        self.assertEqual(self.job.summary['swing_strategy'],'retargeted')
        self.assertEqual(self.job.summary['swing_conflicts'],[dict(hit,take=1)])
        self.job.note_swing(dict(selected=dict(selected,recorded_one_hand=True)))
        self.assertEqual(self.job.summary['swing_strategy'],'filmed')
        self.job.note_swing(dict(selected=None))
        for key in ('swing_strategy','swing_hold','swing_conflicts'):
            self.assertNotIn(key,self.job.summary)

    def test_reach_follows_only_the_approved_take(self):
        for value in (2,1,True,3,None):
            self.job.note_swing(dict(selected=dict(shoulder_reach=value,rig='biped')))
            expected=value if type(value)==int and value in (1,2) else None
            self.assertEqual(self.job.summary.get('swing_reach'),expected)
        self.job.note_swing(dict(selected=dict(shoulder_reach=1,rig='biped')))
        self.job.note_swing(dict(selected=None))
        self.assertNotIn('swing_reach',self.job.summary)

    def test_preserve_selected(self):
        (self.job.runfolder / "decision.json").write_text("[]")
        with patch.object(self.job, "review") as body, patch.object(self.job, "check_tool") as tool:
            self.job.review_paired()
            body.assert_called_once_with()
            tool.assert_called_once_with()
        self.assertEqual(self.shots, [])
        self.assertEqual(self.saved, 0)

    def test_suspicious_gear_path(self):
        self.hits = [0]
        def wrong(py, script, role, *args):
            if script.name == "mallet.py":
                args[-1].write_text("runs/second/cues/swing_v1.json\n")
            else:
                self.run_script(py, script, role, *args)
        with patch.object(produce, "run", wrong), self.assertRaisesRegex(produce.Problem, "Unexpected hammer cue"):
            self.job.review_paired()
        self.assertEqual(self.shots, [])
        self.assertEqual(self.saved, 0)


if __name__ == "__main__":
    unittest.main()
