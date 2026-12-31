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

    def test_retargeted_swing_counts_once_per_player_request(self):
        contact=dict(zone='elbowR',quantized=True)
        self.job(swing_hold='wide',swing_strategy='retargeted',swing_conflicts=[contact]*4)
        self.job(swing_hold='right',swing_strategy='filmed')
        data=rig_outcomes.report(self.root)['groups'][0]
        self.assertEqual(data['counts']['resolved_swing_obstacle'],1)
        self.assertEqual(data['counts']['quantized_contact_ready'],1)
        self.assertEqual(data['contact_ready'],dict(elbowR=1))
        self.assertEqual(data['single_ready'],dict(retargeted=1,filmed=1))
        self.assertEqual(data['grip_ready'],dict(wide=1,right=1))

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

    def test_two_distinct_denominators_and_legacy_counts(self):
        self.job()
        self.job(revision=91)
        def note(*ops,phase='recovered'):
            return dict(version=1,phase=phase,local=['open_pose'],operations=list(ops),
                        model='gpt-6.3-astra' if ops else '')
        self.job(revision=91,intervention=note())
        self.job(revision=91,intervention=note('swing_side','swing_arc'))
        self.job(revision=91,status='failed',failure='concept',
                 intervention=note('spaced_view','cannot_repair',phase='exhausted'))
        self.job(revision=91,status='failed',failure='concept',policy_declined=True)
        self.job(revision=91,status='failed',failure='rig',intervention={'version':1})
        report=rig_outcomes.report(self.root)
        r=report['repairs']
        self.assertEqual(r['outcomes'],dict(direct=1,local=1,assisted=1,unresolved=1,missing=1,legacy=1))
        self.assertEqual(r['eligible'],4)
        self.assertEqual(r['sent_to_astra'],dict(count=2,total=4,rate=.5))
        self.assertEqual(r['failed_after_astra'],dict(count=1,total=2,rate=.5))
        self.assertEqual(r['failed_overall'],dict(count=1,total=4,rate=.25))
        self.assertIsNone(report['revisions'][0]['failed_overall']['rate'])
        self.assertEqual(report['ignored']['canceled_or_policy'],1)

    def test_agent_handoff_and_imperfect_grade_are_independent(self):
        proof=dict(version=1,phase='recovered',local=[],operations=['swing_arc','cannot_repair'],
                   model='gpt-6.3-astra')
        self.job(revision=123,intervention=proof,grade='imperfect',affected_animations=['swing'])
        self.job(revision=123,intervention=proof,grade='normal',affected_animations=[])
        self.job(revision=123,intervention=proof,grade='imperfect',affected_animations=['swing']*2)
        self.job(revision=104)
        self.job(revision=124,status='failed',failure='rig',intervention=dict(proof,phase='exhausted'))
        data=rig_outcomes.report(self.root)
        self.assertEqual(data['delivered'],dict(normal=2,imperfect=1,missing=1))
        self.assertEqual(data['repairs']['outcomes'],dict(direct=1,assisted=2,missing=1,unresolved=1))
        self.assertEqual(data['repairs']['sent_to_astra'],dict(count=3,total=4,rate=.75))
        self.assertEqual(data['repairs']['failed_after_astra'],dict(count=1,total=3,rate=.333333))

    def test_terminal_failures_do_not_disappear_when_review_is_missing(self):
        self.job(revision=103)
        self.job(status='failed',revision=103,failure='tool')
        self.job(status='failed',revision=103,failure='policy')
        self.job(revision=103,intervention=dict(version=1,phase='recovered',
            initial='motion',operations=[],local=['low_hold']))
        data=rig_outcomes.report(self.root)
        self.assertEqual(data['technical_failures'],dict(count=1,total=3,rate=.333333))
        self.assertEqual(data['repairs']['eligible'],2)
        self.assertEqual(data['by_first_obstacle'],dict(motion=dict(local=1)))
        self.assertEqual(data['latest_replays']['technical_failures'],dict(count=0,total=0,rate=None))

    def test_rebind_replaces_discarded_weights_but_retains_attempt_totals(self):
        def fit(methods):
            self.job(fit_diagnostics=[dict(issues=['stretch'],methods=methods,result='accepted',
                     attempt=2,graft=False)])
        fit(['tension','islands','compact'])
        fit(['tension','islands','compact','hem','damped'])
        fit(['seam','tip','tension'])
        fit(['sleeves'])
        data=rig_outcomes.report(self.root)['groups'][0]
        self.assertEqual(data['refit_tried'],dict(tension=3,islands=2,compact=2,hem=1,damped=1,seam=1,tip=1,sleeves=1))
        self.assertEqual(data['refit_ready'],dict(compact=1,damped=1,tension=1,seam=1,tip=1,sleeves=1))

    def test_no_agent_samples_never_imply_perfect_agent_success(self):
        self.job(revision=91)
        data=rig_outcomes.report(self.root)['repairs']
        self.assertIsNone(data['failed_after_astra']['rate'])
        self.assertEqual(data['failed_overall']['rate'],0)

    def test_retry_never_replaces_failed_baseline(self):
        for status in ('ready','failed','canceled','pending','invalid'):
            f=self.job(status='ready' if status in ('pending','invalid') else status,revision=96)
            first=dict(revision=91,stage='failed',rig='biped',failure='swing',
                       intervention=dict(version=1,local=[],model='gpt-6.3-astra',phase='exhausted',
                                         operations=['cannot_repair']))
            (f/'.first-outcome.json').write_text(json.dumps(dict(version=1,key=f.name,outcome=first)))
            if status=='pending':(f/'.settled.json').unlink()
            if status=='invalid':(f/'.settled.json').write_text('{}')
        report=rig_outcomes.report(self.root)
        self.assertEqual(report['replays'],dict(ready=1,failed=1,pending=1,canceled=1,invalid=1))
        self.assertEqual(report['repairs']['failed_overall'],dict(count=5,total=5,rate=1.))
        self.assertEqual(report['groups'][0]['failures'],dict(swing=5))
        self.assertNotIn(f.name,json.dumps(report))
        recent=rig_outcomes.report(self.root,minimum=95)
        self.assertEqual(recent['groups'],[])
        self.assertEqual(recent['replays'],{})
        replay=recent['latest_replays']
        self.assertEqual(replay['technical_failures'],dict(count=1,total=2,rate=.5))
        self.assertEqual(replay['repairs']['outcomes'],dict(direct=1,missing=1))
        self.assertEqual(replay['groups'][0]['revision'],96)
        self.assertEqual(recent['technical_failures']['total'],0)

    def test_retry_recovery_is_separate_and_uses_closed_labels(self):
        for initial in ('rig','private'):
            folder=self.job(revision=105,intervention=dict(version=1,local=['open_pose'],initial=initial,
                phase='recovered',operations=['new_sculpt'],model='gpt-6.3-astra'))
            first=dict(revision=88,stage='failed',rig='biped',failure='swing')
            (folder/'.first-outcome.json').write_text(json.dumps(dict(version=1,key=folder.name,outcome=first)))
        report=rig_outcomes.report(self.root)
        self.assertEqual(report['replays'],dict(ready=2))
        self.assertEqual(report['technical_failures']['rate'],1.)
        recent=report['latest_replays']
        self.assertEqual(recent['technical_failures']['rate'],0.)
        self.assertEqual(recent['by_first_obstacle'],dict(rig=dict(assisted=1),unknown=dict(assisted=1)))
        self.assertNotIn('private',json.dumps(report))

    def test_late_refusal_belongs_only_to_replay(self):
        f=self.job(status='failed',revision=105,failure='concept')
        (f/'declined.json').write_text('{}')
        initial=dict(revision=92,stage='failed',failure='concept')
        (f/'.first-outcome.json').write_text(json.dumps(dict(version=1,key=f.name,outcome=initial)))
        report=rig_outcomes.report(self.root)
        self.assertEqual(report['technical_failures']['count'],1)
        self.assertEqual(report['latest_replays']['technical_failures']['total'],0)
        self.assertEqual(report['replays'],dict(failed=1))

    def test_malformed_retry_cannot_count_as_new_success(self):
        first=self.job(revision=95)
        (first/'.first-outcome.json').write_text('{"version":1}')
        second=self.job(revision=96)
        (second/'.retry-prepared.json').write_text('{}')
        report=rig_outcomes.report(self.root)
        self.assertEqual(report['ignored'],dict(invalid=2))
        self.assertEqual(report['repairs']['eligible'],0)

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
