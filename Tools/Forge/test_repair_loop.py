"""Exercise the real tool boundary with an offline Azure transport and tiny jobs."""
from contextlib import chdir,redirect_stderr
import io,json,os,tempfile,unittest
from pathlib import Path
from unittest.mock import patch,Mock

import astra_repair as ai
import produce
import production_checkpoint as checkpoint
import repair_loop as loop
import repair_tools
import footage


class RepairTest(unittest.TestCase):
    def setUp(self):
        td=tempfile.TemporaryDirectory()
        self.addCleanup(td.cleanup)
        self.enterContext(chdir(td.name))
        self.enterContext(redirect_stderr(io.StringIO()))
        self.enterContext(patch('builtins.print'))
        self.env={}
        self.events=[]
        self.menus=[]
        self.interrupt=False
        self.steps=[]
        case=self
        class Render(produce.Production):
            def run(self):
                self.kind='biped'
                self.summary.update(rig='biped')
                op=getattr(self,'intervention','initial')
                case.events.append((op,dict(case.env)))
                step=case.steps.pop(0)
                if step=='interrupt':raise InterruptedError()
                if step=='ready':
                    self.update('ready','ok',1.)
                    return
                if isinstance(step,list) or step=='motion':
                    rows=step if isinstance(step,list) else None
                    step='motion'
                    self.update('finish','review',.967)
                    Path('motion-complete.json').touch()
                    Path('Export').mkdir(exist_ok=True)
                    checkpoint.write(Path('Export')/(self.key+'.quality.json'),
                        dict(blockers=rows if rows is not None else [dict(track='aim_rifle',metric='gun_face_cm',value=-4.98,limit=-3),
                                       dict(track='fire_rifle',metric='joint_step_deg',value=176,limit=45)]))
                if step=='rig':
                    self.update('rig','review',.16,fit_checks=['fitcheck']*4,
                                fit_diagnostics=[dict(issues=['endpoint','stretch'])])
                    Path('choices.json').touch()
                if step=='swing':
                    Path('tracking.json').touch()
                    self.update('track','review',.91,swing_checks=['shaft_clearance']*3)
                if step=='concept':Path('declined.json').touch()
                raise produce.Problem('player-private',code=step)
        self.factory=lambda:Render(dict(id='p'+'1'*32,prompt='player-private',rig='auto'))

    def agent(self,reports,options):
        self.menus.append(options)
        if self.interrupt:raise ai.Unavailable()
        return dict(operation=options[0],tokens=88)

    def start(self,steps):
        self.steps=steps
        return loop.run(self.factory,problem=produce.Problem,env=self.env,agent=self.agent)

    def status(self):
        return json.loads(Path('state.json').read_bytes())

    def test_reviewed_cast_format_recovery_is_alternate_and_scoped(self):
        from subprocess import CalledProcessError
        job=self.factory()
        job.update('concept','design',.012)
        Path('Plates').mkdir(exist_ok=True)
        checkpoint.write(Path('Plates/casting.json'),dict(version=1,attempts=[
            dict(form='standard',issue='incomplete'),dict(form='compact',issue='syntax')]))
        err=CalledProcessError(1,['python','-u','artist.py'])
        item=loop.diagnosis(job,err,'initial',problem=produce.Problem)
        self.assertEqual(item['checks'],['casting_format'])
        self.assertEqual(ai.evidence(item)['checks'],{'casting_format':1})
        book=dict(phase='running',calls=[],reports=[item])
        self.assertEqual(loop.choices(job,book),['retry_saved'])
        self.assertNotIn('player-private',json.dumps(item))
        book['calls'].append(dict(operation='retry_saved',actor='astra',tokens=58))
        loop.configure(job,book,self.env)
        self.assertEqual(self.env.get('NIGHT_CAST_REVIEW'),'1')
        loop.configure(job,dict(calls=[]),self.env)
        self.assertNotIn('NIGHT_CAST_REVIEW',self.env)
        Path('spec.json').touch()
        self.assertNotIn('casting_format',loop.diagnosis(job,err,'retry_saved',problem=produce.Problem)['checks'])

    def test_short_arms_clear_a_flip_and_palm_gap_on_only_the_affected_gun(self):
        rows=[dict(track=t,metric=m) for t,m in [
            ('aim_sniper','joint_step_deg'),('aim_sniper','rear_grip_cm'),
            ('fire_sniper','palm_gap_cm'),('sniper','palm_gap_cm'),('carry_sniper','palm_gap_cm'),
            ('aim_rifle','skin_clearance_cm'),('swap','rear_grip_cm')]]
        evidence=dict(upper_arm_cm=20,forearm_cm=15,shoulder_width_cm=79)
        plan=loop.local_holds(dict(evidence,blockers=rows))
        for name in ('aim_sniper','fire_sniper','ready_sniper','sniper','carry_sniper'):
            self.assertEqual(plan[name],'low_hold')
        self.assertEqual(plan['aim_rifle'],'forward_hold')
        self.assertEqual(plan['swap'],'fold_margin')
        for other in (dict(evidence,shoulder_width_cm=67,blockers=rows),
                      dict(evidence,blockers=rows[1:]),
                      dict(evidence,blockers=rows+[dict(track='fire_sniper',metric='gun_face_cm')])):
            self.assertEqual(loop.local_holds(other)['aim_sniper'],'forward_hold')

    def test_short_fold_selects_lower_gestures_and_keeps_the_sights(self):
        tracks=('swap','carry_shotgun','reload','reload_sniper','aim_sniper')
        item=dict(upper_arm_cm=21,forearm_cm=44,
                  blockers=[dict(track=t,metric='rear_grip_cm') for t in tracks])
        item['blockers'].extend(dict(track=t,metric='gun_face_cm') for t in ('swap','aim_sniper'))
        plan=loop.local_holds(item)
        for t in tracks[:-1]:self.assertEqual(plan[t],'low_hold')
        for t in ('ready_sniper','aim_sniper','fire_sniper'):self.assertEqual(plan[t],'forward_hold')
        for u in (None,43,0):
            ordinary=loop.local_holds(dict(item,upper_arm_cm=u))
            self.assertEqual(ordinary['swap'],'forward_hold')
            self.assertEqual(ordinary['reload'],'fold_margin')

    def test_normal_never_contacts_agent(self):
        self.assertEqual(self.start(['ready']),0)
        self.assertFalse(self.menus)
        self.assertFalse(loop.JOURNAL.exists())

    def test_motion_local_then_model_and_no_other_tracks(self):
        self.assertEqual(self.start(['motion','motion','ready']),0)
        self.assertEqual([x[0] for x in self.events],['initial','forward_hold','low_hold'])
        self.assertEqual(self.events[1][1]['NIGHT_RECUT_TRACKS'],'aim_rifle,fire_rifle,ready_rifle')
        self.assertNotIn('forward_hold',self.menus[0])
        self.assertEqual(self.status()['intervention']['phase'],'recovered')
        self.assertNotIn('player-private',loop.JOURNAL.read_text())

    def test_every_delivery_check_reaches_a_known_azure_track(self):
        import production_quality as quality
        self.assertEqual(ai.TRACKS,quality.TRACKS)
        for name in sorted(quality.TRACKS|{'private-user-text','reload_rifle'}):
            with self.subTest(name=name):
                item=dict(blockers=[dict(track=name,metric='gun_face_cm',value=-6,limit=-2)])
                note=ai.evidence(item)['worst']['gun_face_cm']
                self.assertEqual(note['track'],name if name in quality.TRACKS else 'unknown')
                affected=set(loop.tracks(item))
                if name in quality.ARMED:
                    self.assertIn(name,affected)
                    self.assertTrue(affected<=quality.ARMED)
                else:self.assertFalse(affected)

    def test_study_and_reload_get_their_own_local_repair(self):
        self.assertEqual(self.start([[
            dict(track='pistol',metric='gun_face_cm',value=-6,limit=-2),
            dict(track='reload_sniper',metric='gun_face_cm',value=-7,limit=-2)] ,'ready']),0)
        self.assertFalse(self.menus)
        self.assertEqual(self.events[-1][0],'forward_hold')
        self.assertEqual(self.events[-1][1]['NIGHT_RECUT_TRACKS'],'pistol,reload_sniper')

    def test_next_weapon_does_not_undo_the_previous_repair(self):
        from hold_profile import stance
        from types import SimpleNamespace
        self.assertEqual(self.start(['motion',[
            dict(track='ready_shotgun',metric='joint_step_deg',value=71,limit=45)],'interrupt']),75)
        self.env.clear()
        self.assertEqual(self.start(['ready']),0)
        self.assertEqual(self.events[-1],self.events[-2])
        self.assertEqual(self.events[-1][0],'low_hold')
        avatar=SimpleNamespace(kind='biped')
        with patch.dict(os.environ,self.env,clear=True),patch('hold_profile.offset',side_effect=lambda a,op:op):
            for weapon,expected in [('rifle','forward_hold'),('shotgun','low_hold'),('smg',None)]:
                for action in ('ready','aim','fire'):
                    with stance(avatar,action+'_'+weapon):
                        self.assertEqual(getattr(avatar,'_stock_repair',None),expected)
                    self.assertFalse(hasattr(avatar,'_stock_repair'))
            for other in ('carry_rifle','rifle','reload','swap'):
                with stance(avatar,other):self.assertFalse(hasattr(avatar,'_stock_repair'))
        loop.configure(self.factory(),dict(calls=[]),self.env)
        self.assertFalse(self.env)

    def test_replacement_retargets_only_the_failed_weapon_group(self):
        from hold_profile import stance
        from types import SimpleNamespace
        def block(name):return dict(track=name,metric='gun_face_cm',value=-6,limit=-2)
        self.assertEqual(self.start([[block('aim_smg'),block('reload_pistol')],[block('fire_smg')],'ready']),0)
        actor=SimpleNamespace(kind='biped')
        with patch.dict(os.environ,self.env,clear=True),patch('hold_profile.offset',side_effect=lambda a,op:op):
            for clip in ('ready_smg','aim_smg','fire_smg','reload_pistol'):
                with stance(actor,clip):
                    self.assertEqual(actor._stock_repair,'forward_hold' if clip=='reload_pistol' else 'low_hold')
            self.assertFalse(hasattr(actor,'_stock_repair'))

    def test_initial_recut_uses_each_weapons_measurements(self):
        # Disturbances in an old chicken rig separated both palms from
        # the pistol. Its swap needed a lower mount on the very same film.
        def issue(name,metric):
            return dict(track=name,metric=metric,value=2.7,limit=1.5)
        self.assertEqual(self.start([[
            issue('fire_pistol','palm_gap_cm'),issue('aim_shotgun','front_grip_cm'),
            issue('ready_sniper','loop_join_deg'),issue('swap','palm_gap_cm'),
            issue('carry_smg','rear_grip_cm'),issue('jump','joint_step_deg'),
            issue('reload','foot_gap_cm')],'interrupt']),75)
        self.env.clear()
        self.assertEqual(self.start(['ready']),0)
        self.assertEqual(self.events[-1],self.events[-2])
        expected={f'{cut}_{gun}':'low_hold' if gun=='sniper' else 'forward_hold'
                  for cut in ('aim','ready','fire') for gun in ('pistol','shotgun','sniper')}
        expected.update(swap='low_hold',carry_smg='fold_margin')
        self.assertEqual(json.loads(self.env['NIGHT_RECUT_PLAN']),expected)
        self.assertFalse(self.menus)
        self.assertEqual(set(self.status()['intervention']['local']),set(repair_tools.HOLDS))
        self.assertEqual(len(json.loads(loop.JOURNAL.read_bytes())['calls']),1)

    def test_try_same_hold_on_an_independent_group_only(self):
        def gap(name):return dict(track=name,metric='palm_gap_cm',value=2,limit=1.5)
        self.assertEqual(self.start([[gap('aim_pistol'),gap('swap')],[gap('swap')],'ready']),0)
        self.assertEqual(self.menus,[['forward_hold','fold_margin']])
        self.assertEqual(self.env['NIGHT_RECUT_PROFILE'],'forward_hold')
        self.assertEqual(self.env['NIGHT_RECUT_TRACKS'],'aim_pistol,fire_pistol,ready_pistol,swap')
        journal=json.loads(loop.JOURNAL.read_bytes())
        self.assertEqual(journal['calls'][1]['holds'],dict(swap='forward_hold'))
        self.assertEqual(ai.evidence(journal['reports'][1])['holds'],dict(swap='low_hold'))

    def test_fold_keeps_the_repaired_mount_and_cleans_up(self):
        from hold_profile import stance
        from types import SimpleNamespace
        self.assertEqual(self.start(['motion',[
            dict(track='ready_rifle',metric='rear_grip_cm',value=1.2,limit=1.)],'ready']),0)
        self.assertEqual(self.events[-1][0],'fold_margin')
        a=SimpleNamespace(kind='biped',h=180.,length=lambda key:15.)
        with patch.dict(os.environ,self.env,clear=True),patch('hold_profile.offset',return_value=(60.,0.)) as mount:
            with self.assertRaises(InterruptedError):
                with stance(a,'fire_rifle') as pad:
                    self.assertEqual(a._stock_repair,(60.,0.))
                    self.assertAlmostEqual(pad,7.35)
                    raise InterruptedError()
            self.assertFalse(hasattr(a,'_stock_repair'))
            with stance(a,'fire_sniper') as pad:
                self.assertIsNone(pad)
                self.assertFalse(hasattr(a,'_stock_repair'))
            mount.assert_called_once_with(a,'forward_hold')

    def test_unrelated_move_cannot_steer_a_grip_repair(self):
        self.assertEqual(self.start([[
            dict(track='idle',metric='gun_face_cm',value=-5,limit=-3),
            dict(track='carry_smg',metric='joint_step_deg',value=62,limit=45)],'ready']),0)
        self.assertEqual(self.env['NIGHT_RECUT_PROFILE'],'low_hold')
        self.assertEqual(self.env['NIGHT_RECUT_TRACKS'],'carry_smg')
        self.assertFalse(self.menus)

    def test_mixed_recut_rejects_unmeasured_targets_on_resume(self):
        self.assertEqual(self.start(['motion','interrupt']),75)
        book=json.loads(loop.JOURNAL.read_bytes())
        for field,value in (('reload','low_hold'),('aim_rifle','invented'),('fire_rifle','low_hold')):
            call=book['calls'][0]
            old=dict(call['holds'])
            call['holds'][field]=value
            with self.assertRaises(ValueError):loop.configure(self.factory(),book,{})
            call['holds']=old

    def test_unknown_stances_and_track_names_are_never_forwarded(self):
        rec=dict(holds={'fire_rifle':'forward_hold+fold_margin','private':'low_hold','swap':'private'})
        evidence=ai.evidence(rec)
        self.assertEqual(evidence['holds'],{'fire_rifle':'forward_hold+fold_margin'})
        self.assertNotIn('private',json.dumps(ai.payload([rec],['low_hold'])))

    def test_repeated_limb_failures_try_new_view_before_model(self):
        self.assertEqual(self.start(['rig','ready']),0)
        self.assertEqual(self.events[-1][0],'open_pose')
        self.assertFalse(self.menus)

    def test_known_faults_get_one_local_pass_each(self):
        self.assertEqual(self.start(['rig','swing','motion','size','ready']),0)
        self.assertFalse(self.menus)
        expected=['open_pose','swing_side','forward_hold','texture_budget']
        self.assertEqual(self.status()['intervention']['local'],expected)
        self.assertEqual(self.status()['intervention']['phase'],'recovered')
        self.assertEqual(self.env['NIGHT_RECUT_TRACKS'],'aim_rifle,fire_rifle,ready_rifle')
        self.assertEqual(self.env['NIGHT_REPACK'],'1')
        self.assertEqual(self.env['NIGHT_RECUT_PROFILE'],'forward_hold')
        self.assertEqual([e[0] for e in self.events],['initial',*expected])

    def test_changing_symptoms_at_one_step_still_need_review(self):
        for a,b in (('swing','swing_arc'),('swing_arc','swing'),('rig','eyes'),('tool','unknown')):
            left={'category':a}
            right=dict(category=b,stage='review',checks=['shaft_clearance']*2)
            with self.subTest(first=a,next=b):
                self.assertIsNone(loop.first_remedy([left,right]))
        self.assertEqual(loop.first_remedy([dict(category='motion'),dict(category='size')]),'texture_budget')

    def test_second_problem_after_model_can_still_be_local(self):
        self.assertEqual(self.start(['swing','swing','motion','ready']),0)
        self.assertEqual(self.menus,[['swing_arc']])
        self.assertEqual(self.status()['intervention']['local'],['swing_side','forward_hold'])
        self.assertEqual(self.status()['intervention']['operations'],['swing_arc'])

    def test_restart_preserves_both_fixes_and_escalates_unresolved_fault(self):
        self.assertEqual(self.start(['rig','motion','interrupt']),75)
        self.assertFalse(self.menus)
        self.assertEqual(self.start(['motion','ready']),0)
        self.assertEqual([x[0] for x in self.events],['initial','open_pose','forward_hold','forward_hold','low_hold'])
        self.assertEqual(self.events[2][1],self.events[3][1])
        self.assertEqual(self.menus,[['low_hold','fold_margin']])
        self.assertEqual(self.status()['intervention']['local'],['open_pose','forward_hold'])

    def test_later_diagnoses_preserve_overall_action_budget_and_last_review(self):
        self.assertEqual(self.start(['rig','swing','swing','motion','motion','motion']),1)
        self.assertEqual(len(self.events),6)
        self.assertEqual(self.menus,[['swing_arc'],['low_hold','fold_margin'],['cannot_repair']])
        self.assertEqual(self.status()['intervention']['local'],['open_pose','swing_side','forward_hold'])
        self.assertEqual(self.status()['intervention']['phase'],'exhausted')
        self.assertEqual(self.start([]),1)
        self.assertEqual(len(self.menus),3)

    def test_interruption_resumes_selected_action(self):
        self.assertEqual(self.start(['swing','interrupt']),75)
        self.assertEqual(self.status()['stage'],'queue')
        self.assertEqual(self.start(['ready']),0)
        self.assertEqual([x[0] for x in self.events],['initial','swing_side','swing_side'])
        self.assertFalse(self.menus)
        self.assertEqual(self.status()['intervention']['local'],['swing_side'])

    def test_consistent_strikes_have_one_local_remedy(self):
        for issues,op in ((['arc','impact','arc'],'swing_arc'),
                          (['shaft_clearance','head_clearance'],'swing_side'),
                          (['arc','shaft_clearance'],None),(['samples'],None)):
            self.assertEqual(loop.local_action(dict(category='swing',checks=issues)),op)
        self.assertEqual(self.start(['swing','ready']),0)
        self.assertEqual(self.status()['intervention']['local'],['swing_side'])
        self.assertEqual(self.status()['intervention']['operations'],[])
        self.assertFalse(self.menus)

    def test_outage_is_not_an_attempt_or_a_failure(self):
        self.interrupt=True
        self.assertEqual(self.start(['swing','swing']),75)
        now=self.status()['retry_at']
        self.assertEqual(self.status()['stage'],'repair')
        self.assertEqual(self.start([]),75)
        self.assertEqual(len(self.menus),1)
        self.interrupt=False
        with patch.object(loop.time,'time',return_value=now+1):self.assertEqual(self.start(['ready']),0)
        self.assertEqual(self.status()['intervention']['operations'],['swing_arc'])

    def test_empty_slate_routes_to_fresh_drawings_instead_of_replaying_dead_end(self):
        job=Mock(summary={'stage':'concept'},runfolder=Path('runs/x'),bind=Path('bind'))
        Path("Plates").mkdir()
        Path("spec.json").write_text('{}')
        Path("Plates/rejected.json").write_text(json.dumps(dict(rig='biped',reasons=['frame_cut']*5)))
        item=loop.diagnosis(job,ValueError(),'initial',problem=produce.Problem)
        self.assertEqual(item['category'],'concept')
        self.assertEqual(loop.local_action(item),'wider_view')
        book={'reports':[item],'calls':[dict(operation='wider_view',actor='local')]}
        self.assertEqual(loop.choices(job,book),['spaced_view'])
        book['calls'].append(dict(operation='spaced_view',actor='astra'))
        self.assertEqual(loop.choices(job,book),[])
        Path('declined.json').touch()
        self.assertEqual(loop.choices(job,dict(reports=[item],calls=[])),[])
        with self.assertRaises(ValueError):repair_tools.redraw(produce,job,'wider_view')

    def test_replacement_reuses_original_cast_and_publishes_receipt_last(self):
        job=Mock(runfolder=Path('runs/x'))
        for f in ('spec.json','request.json','reference.jpg'):Path(f).write_text('{}')
        Path('Plates').mkdir()
        Path('Plates/rejected.json').write_text('{}')
        def draw(work,profile):
            self.assertEqual(profile,'spaced_view')
            self.assertEqual((work/'reference.jpg').read_text(),'{}')
            (work/'Concepts').mkdir()
            for ext in ('.png','.txt','.json'):
                (work/'Concepts'/('1'+ext)).write_text('replacement')
            checkpoint.write(work/'choices.json',dict(order=[1],plates={'1':{'seed':19}}))
        job.draw.side_effect=draw
        repair_tools.redraw(produce,job,'spaced_view')
        self.assertEqual(json.loads(Path('choices.json').read_text())['redraw'],'spaced_view')
        self.assertEqual(Path('Concepts/1.png').read_text(),'replacement')
        Path('choices.json').unlink()
        repair_tools.redraw(produce,job,'spaced_view')
        job.draw.assert_called_once()
        Path('choices.json').unlink()
        Path('reference.jpg').write_text('changed')
        with self.assertRaises(ValueError):repair_tools.redraw(produce,job,'spaced_view')

    def test_different_operation_after_review_and_explicit_terminal_call(self):
        self.assertEqual(self.start(['swing']*3),1)
        self.assertEqual(self.menus,[['swing_arc'],['cannot_repair']])
        self.assertEqual(self.status()['stage'],'failed')
        self.assertEqual(self.status()['intervention']['tokens'],176)
        self.assertEqual(self.status()['intervention']['phase'],'exhausted')
        self.assertEqual(self.start([]),1)
        self.assertEqual(len(self.menus),2)

    def preserved_swing(self):
        job=self.factory()
        job.runfolder.mkdir(parents=True)
        for path in (Path('choices.json'),Path('session.list'),job.runfolder/'hammer.json'):
            checkpoint.write(path,{})
        return job

    def test_only_terminal_astra_decision_opens_private_grade_pass(self):
        self.preserved_swing()
        self.assertEqual(self.start(['swing']*3+['ready']),0)
        self.assertEqual(self.menus,[['swing_arc'],['cannot_repair']])
        self.assertEqual(self.events[-1][0],'')
        self.assertEqual(self.status()['intervention']['phase'],'recovered')
        self.assertEqual(self.start([]),0)
        self.assertEqual(len(self.events),4)

    def test_private_review_resume_never_reasks_agent(self):
        self.preserved_swing()
        self.assertEqual(self.start(['swing']*3+['interrupt']),75)
        self.assertEqual(self.start(['ready']),0)
        self.assertEqual(len(self.menus),2)
        # Even a crash between saving ready and committing the journal must
        # not re-run the final solver or convert a success into a failure.
        book=json.loads(loop.JOURNAL.read_bytes())
        book['phase']='exhausted'
        loop.store(book)
        self.assertEqual(self.start([]),0)
        self.assertEqual(self.status()['stage'],'ready')
        self.assertEqual(len(self.events),5)

    def test_private_review_never_turns_a_second_failure_into_success(self):
        self.preserved_swing()
        self.assertEqual(self.start(['swing']*3+['size']),1)
        self.assertEqual(len(self.events),4)
        self.assertEqual(self.status()['stage'],'failed')
        self.assertEqual(len(self.menus),2)

    def test_approved_specs_only(self):
        self.assertEqual(self.start(['concept']),1)
        self.assertEqual(self.menus,[['cannot_repair']])
        self.assertTrue(self.status()['policy_declined'])

    def test_wire_excludes_user_values_and_unbounded_fields(self):
        secret='player-private'
        packet=ai.payload([dict(stage=secret,rig=secret,title=secret,reference=secret,tool=secret,
                         category=secret,after=secret,checks=[secret],height_cm=float('inf'),
                         blockers=[dict(metric='gun_face_cm',track=secret,value=5.,limit=-3,point=secret)])],
                          ['forward_hold'])
        self.assertNotIn(secret,json.dumps(packet,allow_nan=False))
        self.assertFalse(packet['store'])
        self.assertTrue(packet['tools'][0]['strict'])

    def test_no_model_result_can_bypass_gate(self):
        call=dict(type='function_call',name=ai.FUNCTION,arguments='{"operation":"low_hold"}')
        body=dict(status='completed',model=ai.DEPLOYMENT,output=[call])
        self.assertEqual(ai.parse(body,['low_hold'])['operation'],'low_hold')
        for value in ({'operation':'ready'},{'operation':'cannot_repair'},{'operation':'low_hold','cmd':'shell'}):
            call['arguments']=json.dumps(value)
            with self.assertRaises(ai.Unavailable):ai.parse(body,['low_hold'])
        with self.assertRaises(ai.Unavailable):ai.parse(dict(body,status='incomplete'),['low_hold'])
        with self.assertRaises(ai.Unavailable):ai.parse(dict(body,output=[call,call]),['low_hold'])

    def test_azure_settings_must_be_private_and_no_url_redirect(self):
        file=Path('api.json')
        for host in ('http://service.services.ai.azure.com','https://service.services.ai.azure.com.evil.net',
                     'https://evil.net@service.openai.azure.com','https://service.openai.azure.com/url'):
            checkpoint.write(file,dict(endpoint=host,key='k'*44))
            with self.assertRaises(ai.Unavailable):ai.credentials(file)
        checkpoint.write(file,dict(endpoint='https://service.services.ai.azure.com',key='k'*44))
        self.assertEqual(ai.credentials(file)[0],'service.services.ai.azure.com')
        file.chmod(0o644)
        with self.assertRaises(ai.Unavailable):ai.credentials(file)

    def test_no_resculpt_after_footage(self):
        job=self.factory()
        (job.runfolder/'films').mkdir(parents=True)
        with self.assertRaises(ValueError):repair_tools.alternatives(produce,job,'open_pose')

    def test_paid_swing_uses_existing_rapid_controller(self):
        from types import SimpleNamespace
        job=self.factory()
        job.camera_pool=job
        job.corrections=Mock()
        job.note_swing=Mock()
        job.runfolder.mkdir(parents=True)
        checkpoint.write(job.runfolder/'hammer.json',dict(count=1))
        Path('hammer.list').write_text(str(job.runfolder/'cues/swing_v3.json')+'\n')
        api=SimpleNamespace(PY='python',HERE=Path('.'),run=Mock(),Production=Mock(),os=os)
        with patch.dict(os.environ,NIGHT_RAPID='1'):
            repair_tools.extra_swing(api,job,'swing_side')
            api.Production.assert_not_called()
            job.corrections.assert_called_once_with(Path('hammer.list'),3)
            job.camera_pool=None
            with self.assertRaisesRegex(RuntimeError,'dedicated camera'):
                repair_tools.extra_swing(api,job,'swing_side')
            api.Production.assert_not_called()

    def test_fal_strike_pins_its_cue_plate_and_movie(self):
        cue=Path('runs/actor/cues/swing_v4.json')
        film=Path('runs/actor/films/swing_v4.mp4')
        plate=Path('runs/actor/ref/mallet_arc.png')
        for p in (cue,film,plate):p.parent.mkdir(parents=True,exist_ok=True)
        data=dict(role='actor',name=cue.stem,action='swing',ref=plate.name)
        checkpoint.write(cue,data)
        film.write_bytes(b'x'*8192)
        plate.write_bytes(b'plate')
        record=dict(cue=footage.digest(cue),reference=footage.digest(plate),movie=footage.digest(film),
                    provider="minimax/h3-max-turbo/image-to-video")
        checkpoint.write(Path('manifest'),{str(cue):record})
        checkpoint.write(film.with_suffix('.json'),dict(data,imported=record))
        with patch.dict(os.environ,NIGHT_RAPID='1',NIGHT_IMPORTED_PLATES='manifest'):
            self.assertTrue(footage.delivered(cue))
            plate.write_bytes(b'changed')
            with self.assertRaises(ValueError):footage.delivered(cue)
            plate.write_bytes(b'plate')
            checkpoint.write(film.with_suffix('.json'),dict(data,steps=footage.filmwire.steps()))
            with self.assertRaises(ValueError):footage.delivered(cue)
            checkpoint.write(Path('manifest'),{})
            with self.assertRaises(ValueError):footage.delivered(cue)

    def test_dedicated_local_strike_does_not_weaken_paid_receipts(self):
        cue=Path('runs/actor/cues/swing_v3.json')
        movie=Path('runs/actor/films/swing_v3.mp4')
        for p in (cue,movie):p.parent.mkdir(parents=True,exist_ok=True)
        movie.write_bytes(b'x'*8192)
        data=dict(role='actor',name=cue.stem,action='swing',ref='mallet_side.png')
        checkpoint.write(cue,data)
        checkpoint.write(movie.with_suffix('.json'),dict(data,steps=footage.filmwire.steps()))
        checkpoint.write(Path('manifest'),{})
        with patch.dict(os.environ,{'NIGHT_IMPORTED_PLATES':'manifest'}):
            self.assertTrue(footage.delivered(cue))
            checkpoint.write(Path('manifest'),{str(cue):{}})
            with self.assertRaises(ValueError):footage.delivered(cue)
            checkpoint.write(Path('manifest'),{})
            checkpoint.write(movie.with_suffix('.json'),dict(data,steps=footage.filmwire.steps(),imported={}))
            with self.assertRaises(ValueError):footage.delivered(cue)

if __name__=='__main__':unittest.main()
