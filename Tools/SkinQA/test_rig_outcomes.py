"""Anonymous reporting, including interrupted and historical jobs."""
import json
from pathlib import Path
import tempfile
import unittest
import rig_outcomes


class Settled(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.count=0

    def job(self,status='ready',**fields):
        self.count+=1
        folder=self.root/('p%032x'%self.count)
        folder.mkdir()
        data=dict(dict(stage=status,revision=78,rig='biped',title='private',attempt=2,repair=False,
                       result='a'*64,portrait='b'*64),**fields)
        src=folder/'state.json'
        src.write_text(json.dumps(data))
        tag=dict(key=folder.name,stage=status,generated_ns=src.stat().st_mtime_ns,
                 result='a'*64,portrait='b'*64)
        (folder/'.settled.json').write_text(json.dumps(tag))
        return folder

    def test_selected_repair_and_strikes(self):
        fix=dict(issues=['seams'],methods=['seam'],result='accepted',graft=False,attempt=2)
        self.job(fit_diagnostics=[dict(fix,attempt=1,methods=['tip']),fix],fit_checks=['anatomy'],
                 swing_source='two_wrists',swing_checks=['arc','arc'],swing_attempts=3)
        self.job(status='failed',fit_diagnostics=[dict(fix,result='holdout')],failure='swing_arc',
                 swing_checks=['arc']*3)
        data=rig_outcomes.report(self.root)['groups'][0]
        self.assertEqual(data['counts'],dict(ready=1,failed=1,fit_history=1,after_rejected_sculpt_ready=1,
                         with_refit_ready=1,resolved_swing_obstacle=1))
        self.assertEqual(data['swing_ready'],dict(two_wrists=1))
        self.assertEqual(data['refit_ready'],dict(seam=1))
        self.assertEqual(data['rejected_attempts'],dict(holdout=1))
        self.assertEqual(data['fit_issues'],dict(seams=2))
        self.assertEqual(data['swing_obstacles'],dict(arc=2))
        self.assertEqual(data['failures'],dict(swing_arc=1))

    def test_one_take_reach_and_retakes_count_once_per_skin(self):
        self.job(swing_checks=[],swing_reach=1,swing_attempts=1)
        self.job(swing_checks=['shaft_clearance'],swing_reach=2,swing_attempts=2)
        for bad in (0,True,3,'private'):self.job(swing_reach=bad)
        data=rig_outcomes.report(self.root)['groups'][0]
        self.assertEqual(data['counts']['resolved_swing_obstacle'],2)
        self.assertEqual(data['shoulder_reach_ready'],{1:1,2:1})

    def test_filters_and_invalid_receipts(self):
        self.job(status='canceled')
        self.job(status='failed',failure='concept')
        self.job(status='failed',revision=74,message='Please describe an original, fully clothed character.')
        self.job(status='failed',revision=74,message='No clear hammer swing. Try a less crowded silhouette.')
        self.job(status='failed',revision=74,message='Sabin stopped during concept. Job saved for inspection.')
        self.job(status='failed',revision=74,message='This shape did not fit the rig. Try clearer, separated limbs or another body type.')
        self.job(result='d'*64)
        a=self.job()
        b=self.job()
        (b/'state.json').unlink()
        (b/'state.json').symlink_to(a/'state.json')
        (a/'.settled.json').unlink()
        data=rig_outcomes.report(self.root)
        self.assertEqual(data['ignored'],dict(canceled_or_policy=3,invalid=2,unsettled=1))
        self.assertEqual(data['groups'][0]['failures'],dict(rig=1,swing=1,concept=1))
        self.assertEqual(rig_outcomes.report(self.root,minimum=78)['groups'],[])

    def test_no_user_identifiers(self):
        folder=self.job(status='failed',rig='private',failure='private',swing_checks=['private'],
                        swing_source='private',failed_tool='private',fit_checks=['private'],
                        motion_checks=['private'],weapon_refits=['private'],
                        fit_diagnostics=[dict(issues=['private'],methods=['private'],graft=False,
                                              attempt=2,result='accepted')])
        text=json.dumps(rig_outcomes.report(self.root))
        self.assertNotIn(folder.name,text)
        self.assertNotIn('private',text)
        self.assertNotIn('b'*64,text)


if __name__=='__main__':unittest.main()
