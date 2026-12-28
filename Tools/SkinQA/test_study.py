"""Exercise the local-only runner and report boundaries without starting any render."""
import fcntl
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parent))
import study
import report
import board


def run_item(name):
    return dict(case=name,run=name,expected='hover',status='pending')


class Study(unittest.TestCase):
    def setUp(self):
        sandbox=tempfile.TemporaryDirectory()
        self.addCleanup(sandbox.cleanup)
        self.root=Path(sandbox.name)

    def test_hammer_kernel_needs_exact_matched_pairs_in_every_case(self):
        import grip_kernel
        row=dict(new_films=0,frames=122,vertices=3500,coordinates=122*3500*3,
                 exact_coordinates=True,identical_receipts=True,identical_guard_vertices=True,
                 seconds=dict(reference=[2.,3.],streamed=[.4,.6]),median_s=dict(reference=2.5,streamed=.5))
        for key in study.cases():
            path=self.root/(key+'.json')
            path.write_text(json.dumps(dict(row,case=key)))
        result=grip_kernel.summarize(self.root)
        self.assertEqual(result['actors'],15)
        self.assertEqual(result['median_s'],row['median_s'])
        self.assertEqual(result['coordinates'],row['coordinates']*15)
        for patch in (dict(case='invalid'),dict(new_films=1),dict(exact_coordinates=False),
                      dict(identical_receipts=False),dict(identical_guard_vertices=False),
                      dict(coordinates=112),dict(seconds=dict(reference=[1.],streamed=[.4,.6])),
                      dict(median_s=dict(reference=2.51,streamed=.5))):
            path.write_text(json.dumps({**row,'case':key,**patch}))
            with self.assertRaises(ValueError):grip_kernel.summarize(self.root)

    def test_cpu_finish_requires_failed_post_camera_cut(self):
        from contextlib import chdir
        from types import SimpleNamespace
        from unittest.mock import Mock
        state=dict(revision=3,generator='test',stage='finish')
        job=SimpleNamespace(state='state',summary=state,design=Mock())
        entry=dict(revision=3,phase='full',stage='finish',status='failed')
        receipts=SimpleNamespace(complete=Mock(return_value=True),surface_ready=Mock(return_value=True))
        def repair(attempt=entry,data=state):
            study.ready_to_repair(job,[attempt],lambda path:data,receipts)
        with chdir(self.root):
            with self.assertRaises(ValueError):repair()
            Path('choices.json').write_text('[]')
            for change in (dict(revision=1),dict(phase='fit'),dict(stage='reader'),dict(status='ready')):
                with self.assertRaises(ValueError):repair(dict(entry,**change))
            for change in (dict(stage='ready'),dict(result='existing'),dict(generator='different')):
                with self.assertRaises(ValueError):repair(data=dict(state,**change))
            job.design.assert_not_called()
            for check in (receipts.complete,receipts.surface_ready):
                check.return_value=False
                with self.assertRaises(ValueError):repair()
                check.return_value=True
            repair()
            repair(dict(entry,phase='finish'))
            job.key='sample'
            old=dict(entry,stage='export',reason='CalledProcessError')
            stopped=dict(state,stage='export')
            with self.assertRaises(ValueError):repair(old,stopped)
            target=Path('Export/sample.pns')
            target.parent.mkdir()
            target.with_suffix('.quality.json').write_text('{}')
            with self.assertRaises(ValueError):repair(old,stopped)
            ready=dict(stopped,passed=True)
            repair(old,ready)
            with self.assertRaises(ValueError):repair(dict(old,reason='Problem'),ready)
            with self.assertRaises(ValueError):repair(old,dict(ready,stage='finish'))
            target.write_bytes(b'packed')
            with self.assertRaises(ValueError):repair(old,ready)

    def test_retained_camera_pair_handoff(self):
        from contextlib import chdir
        from types import SimpleNamespace
        film=SimpleNamespace(delivered=lambda p:True,digest=lambda p:p.read_bytes())
        job=SimpleNamespace(key='p1')
        with chdir(self.root):
            Path('fitted.json').write_text('{"shots":42}')
            controls=Path('Expressions/p1/controls.json')
            controls.parent.mkdir(parents=True)
            controls.write_text('{"features":[]}')
            for role,names in [('p1',[str(i) for i in range(40)]),('eyes_p1',['blink','glance','breath','cheer'])]:
                base=Path('runs')/role
                (base/'cues').mkdir(parents=True)
                (base/'films').mkdir()
                for name in names:
                    (base/'cues'/(name+'.json')).write_text('{}')
                    if name in ('breath','cheer'):continue
                    for ext in ('json','mp4'):(base/'films'/(name+'.'+ext)).write_text('original')
            evidence=study.recordings(job,film)
            self.assertEqual(len(evidence),42)
            controls.write_text('{"features":["lips"]}')
            with self.assertRaises(ValueError):study.recordings(job,film)
            controls.write_text('{"features":[]}')
            blink=Path('runs/eyes_p1/films/blink.mp4')
            blink.write_text('changed')
            self.assertNotEqual(evidence,study.recordings(job,film))
            blink.unlink()
            with self.assertRaises(ValueError):study.recordings(job,film)
            blink.write_text('original')
            film.delivered=lambda p:p.stem!='glance'
            with self.assertRaises(ValueError):study.recordings(job,film)

    def test_no_mutable_anatomy_or_duplicate_seeds(self):
        inputs=list(study.cases().values())
        self.assertEqual((len(inputs),len({study.request(x)['id'] for x in inputs})),(15,15))
        for item in inputs:
            req=study.request(item)
            self.assertEqual(set(req),{'id','prompt'})
            self.assertEqual(study.request(dict(item,expected='invalid')),req)
            self.assertEqual(report.courier.spec(req)['rig'],'auto')

    def test_extra_claws_cannot_substitute_for_walking_pads(self):
        cases=study.cases()
        for name,pairs,arms,expected in [('crab',3,True,True),('crab',4,False,False),
                                       ('beetle',3,True,False),('beetle',3,False,True)]:
            self.assertEqual(study.matches(cases[name],dict(rig='crawler'),
                dict(pairs=pairs,claws=arms)),expected)
        self.assertFalse(study.matches(cases['fridge'],dict(rig='hover')))

    def test_offline_suppresses_billing_and_submissions(self):
        with patch.dict(os.environ,dict(FAL_KEY='test',NIGHT_FAL_OPERATOR='worker',
                NIGHT_RAPID='1',STRIPE_SECRET='test',NIGHT_CAMERA_LOCAL_STUDY='1'),clear=True):
            study.offline()
            self.assertFalse(set(os.environ)&{'FAL_KEY','NIGHT_RAPID','STRIPE_SECRET',
                                              'NIGHT_FAL_OPERATOR','NIGHT_CAMERA_LOCAL_STUDY'})
            self.assertEqual(os.environ['HF_HUB_OFFLINE'],'1')
            self.assertEqual(os.environ['NIGHT_H3_STEPS'],'2')

    def test_private_folders_and_aliases(self):
        target=study.private(self.root/'cases')
        alias=self.root/'other'
        alias.symlink_to(target)
        with self.assertRaises(ValueError):study.private(alias)
        target.chmod(0o755)
        with self.assertRaises(ValueError):study.private(target)
        for marker in ('/','..','a/b','UPPER','x'*25):
            with self.assertRaises(ValueError):study.slot(study.cases()['crab'],marker)
        self.assertEqual(study.slot(study.cases()['fridge'],'two'),'fridgetwo')

    def test_reserved_while_player_lock_held_only(self):
        folder=self.root/'p001'
        folder.mkdir()
        with (folder/'run.lock').open('a') as lock:
            fcntl.flock(lock,fcntl.LOCK_EX)
            self.assertTrue(study.reserve(self.root))
        self.assertFalse(study.reserve(self.root))

    def test_capture_preserves_failed_sculpt_without_old_report(self):
        key='p123'
        bind=study.private(self.root/'Binds/Local'/key)
        mesh=study.private(self.root/'Art/Local')/(key+'.glb')
        for name in ('spec.json','request.json'):
            (self.root/name).write_text('{}')
        mesh.write_bytes(b'sculpt')
        stale=bind/'fitcheck.json'
        stale.write_text('{}')
        os.utime(stale,(1,1))
        (bind/'rig.json').write_text('{}')
        study.capture_attempt(self.root,key,dict(attempt=1))
        mesh.write_bytes(b'other')
        study.capture_attempt(self.root,key,dict(attempt=1))
        saved=self.root/'Attempts/1'
        self.assertEqual((saved/mesh.relative_to(self.root)).read_bytes(),b'sculpt')
        self.assertTrue((saved/bind.relative_to(self.root)/'rig.json').is_file())
        self.assertFalse((saved/stale.relative_to(self.root)).exists())

    def test_reuse_keeps_fits_and_films_out_of_new_run(self):
        src=study.private(self.root/'wizard')
        dst=study.private(self.root/'wizard2')
        req=report.courier.spec(study.request(study.cases()['wizard']))
        save=report.checkpoint.write
        for name in ('Concepts','Plates','runs','Binds'):(src/name).mkdir()
        (src/'study.lock').touch()
        for name in ('request','spec','choices'):save(src/(name+'.json'),req)
        record=dict(id='1'*16,action='prop',name='wrong_case')
        receipt=src/'build-0.json'
        save(receipt,record)
        with self.assertRaises(ValueError):study.reuse_sculpt(src,dst,req,report.checkpoint)
        save(receipt,dict(record,name=req['id']))
        study.reuse_sculpt(src,dst,req,report.checkpoint)
        self.assertFalse((dst/'runs').exists() or (dst/'Binds').exists())
        self.assertEqual(receipt.read_bytes(),(dst/'build-0.json').read_bytes())
        self.assertNotEqual(receipt.stat().st_ino,(dst/'build-0.json').stat().st_ino)
        with self.assertRaises(ValueError):study.reuse_sculpt(src,dst,req,report.checkpoint)

    def test_replay_cost_requires_exact_first_sculpt(self):
        src=study.private(self.root/'wizard')
        dst=study.private(self.root/'wizard2')
        manifest=dict(id='9'*16,seed=42,concept=dict(choice=3))
        binding=dict(attempt=0,job=manifest['id'],verified=True,seed=42,index=3)
        for home in (src,dst):
            report.checkpoint.write(home/'build-0.json',manifest)
            for name in ('request','spec','choices'):
                report.checkpoint.write(home/(name+'.json'),dict(case='wizard'))
        report.checkpoint.write(src/'timeline.json',[
            dict(at=0,stage='queue'),dict(at=40,stage='concept'),dict(at=90,stage='mesh'),
            dict(at=240,stage='rig',attempt=1),dict(at=246,stage='mesh',attempt=2)])
        stages=dict(rig=10,samples=4,reader=60,video=900,track=30,finish=15,export=5)
        timing=dict(active_s=sum(stages.values()),seconds=stages)
        result=report.replay_estimate(src,dst,binding,timing)
        self.assertEqual(result['camera20_s'],324.)
        self.assertIsNone(report.replay_estimate(src,dst,dict(binding,seed=45),timing))
        self.assertIsNone(report.replay_estimate(src,dst,dict(binding,attempt=1),timing))
        build=dict(manifest,seed=48,id='7'*16)
        second=dict(binding,attempt=1,job=build['id'],seed=48)
        for home in (src,dst):
            report.checkpoint.write(home/'build-1.json',build)
        rows=report.read(src/'timeline.json')
        rows[2]['attempt']=1
        rows.append(dict(at=360,stage='rig',attempt=2))
        report.checkpoint.write(src/'timeline.json',rows)
        self.assertIsNone(report.replay_estimate(src,dst,second,timing))
        report.checkpoint.write(dst/'timeline.json',[dict(stage='rig',attempt=k) for k in (1,2)])
        self.assertEqual(report.replay_estimate(src,dst,second,timing)['camera20_s'],438.)
        report.checkpoint.write(dst/'build-0.json',dict(manifest,seed=43))
        self.assertIsNone(report.replay_estimate(src,dst,second,timing))

    def test_refit_can_use_the_next_unseen_drawing_once(self):
        source=study.private(self.root/'snake')
        replay=study.private(self.root/'snakecoil')
        save=report.checkpoint.write
        for side in (source,replay):
            for name in ('request','spec'):
                save(side/(name+'.json'),dict(id='demo'))
            save(side/'choices.json',dict(order=[3,1,2],plates={'1':dict(seed=44)}))
            save(side/'build-0.json',dict(id='first'))
        save(source/'timeline.json',[dict(at=0,stage='concept'),dict(at=10,stage='mesh',attempt=1),
             dict(at=60,stage='rig',attempt=1),dict(at=99,stage='samples')])
        save(replay/'replay.json',dict(source='snake',sculpts=1))
        rows=[dict(at=1,stage='rig',attempt=1),dict(at=2,stage='mesh',attempt=2),
              dict(at=43,stage='rig',attempt=2)]
        save(replay/'timeline.json',rows)
        fresh=dict(id='second',name='demo',seed=44,concept=dict(choice=1))
        save(replay/'build-1.json',fresh)
        binding=dict(index=1,seed=44,attempt=1,job='second',verified=True)
        stages=dict(mesh=41,rig=10,samples=4,reader=60,video=900,track=30,finish=15,export=5)
        timing=dict(active_s=sum(stages.values()),seconds=stages)
        def join():return report.replay_estimate(source,replay,binding,timing)
        result=join()
        self.assertEqual(result['combined_active_s'],timing['active_s']+60)
        self.assertEqual(result['camera20_s'],225)
        self.assertEqual((result['reused_sculpts'],result['sculpts']),(1,2))
        for bad in (dict(name='another'),dict(seed=45),dict(concept=dict(choice=3))):
            save(replay/'build-1.json',dict(fresh,**bad))
            self.assertIsNone(join())
        save(replay/'build-1.json',fresh)
        save(replay/'timeline.json',rows[1:])
        self.assertIsNone(join())

    def test_refuses_unrecognized_input_before_opening_any_media(self):
        loc=study.private(self.root/'cases'/'beetle')
        (loc/'request.json').write_text('{}')
        with self.assertRaisesRegex(ValueError,'synthetic'):report.collect(self.root,[])
        (loc/'request.json').write_text(json.dumps(report.courier.spec(study.request(study.cases()['beetle']))))
        (loc/'reference.jpg').touch()
        with self.assertRaisesRegex(ValueError,'synthetic'):report.collect(self.root,[])

    def test_measured_clock_excludes_operator_pause_and_queue(self):
        rows=[]
        for stage,start,films in [('queue',0,0),('concept',15,0),('mesh',35,0),
                ('rig',75,0),('queue',195,0),('samples',245,0),('reader',248,0),
                ('video',265,0),('video',280,1),('video',330,6),('track',330,6),
                ('finish',345,6),('export',350,6),('ready',355,6)]:
            rows.append(dict(stage=stage,at=start,films=films))
        result=report.clock(rows,95.)
        self.assertEqual(result['active_s'],190.)
        self.assertEqual(result['seconds']['queue'],65.)
        self.assertEqual(result['camera20_s'],125.)
        self.assertEqual(result['first_film_s'],15.)
        self.assertEqual(result['later_film_mean_s'],10.)
        self.assertNotIn('camera20_s',report.clock(rows[3:],95.))
        rows[2]['at']=12
        with self.assertRaises(ValueError):report.clock(rows,95.)

    def test_resume_excludes_interruption_but_counts_failed_work(self):
        rows=[dict(stage=k,at=t,films=40) for k,t in
              [('track',5.),('queue',501.),('track',535.),('finish',577.),('ready',601.)]]
        result=report.clock(rows,None,attempts=[dict(status='failed',end=11.),dict(status='ready')])
        self.assertEqual(result['seconds']['track'],48.)
        self.assertEqual(result['seconds']['queue'],34.)
        self.assertEqual(result['repair_pause_s'],490.)
        self.assertEqual(result['active_s'],72.)

    def test_recut_preserves_first_camera_cost_and_rejects_changed_inputs(self):
        source=study.private(self.root/'mantisraised')
        dest=study.private(self.root/'mantisfold')
        item=study.cases()['mantis']
        req=study.request(item)
        save=report.checkpoint.write
        for slot in (source,dest):
            for name in ('request','spec','binding','tracking','fitted','motion-complete'):
                save(slot/(name+'.json'),dict(req,at=4.))
        package=study.private(source/'Export')/(req['id']+'.pns')
        package.write_bytes(b'original')
        receipt=dict(source=source.name,result=report.checkpoint.digest(package))
        save(source/'state.json',dict(stage='ready',result=receipt['result']))
        baseline=[dict(stage=name,at=i,films=40)for i,name in enumerate(report.PHASES+['ready'])]
        save(source/'timeline.json',baseline)
        trial=dict(seconds=dict(finish=2.,export=5.),active_s=7.)
        def replay():return report.recut_history(item,dest,receipt,trial)
        self.assertEqual(replay()['combined_active_s'],14.)
        self.assertEqual(replay()['camera20_s'],31.)
        self.assertEqual(replay()['previous_finish_s'],2.)
        self.assertEqual(replay()['new_films'],0)
        trial['seconds']['video']=.1
        with self.assertRaisesRegex(ValueError,'camera work'):replay()
        del trial['seconds']['video']
        save(dest/'tracking.json',dict(req,at=5.))
        with self.assertRaisesRegex(ValueError,'Changed source'):replay()
        receipt['source']='mantisfold'
        with self.assertRaisesRegex(ValueError,'original study'):replay()

    def test_recut_of_replay_joins_only_the_matching_sculpt(self):
        art=study.private(self.root/'fridgethree')
        source=study.private(self.root/'fridgehinge')
        dest=study.private(self.root/'fridgeshell')
        item=study.cases()['fridge']
        req=study.request(item)
        save=report.checkpoint.write
        job=dict(id='9'*16,seed=42,concept=dict(choice=3))
        binding=dict(attempt=0,job=job['id'],verified=True,seed=42,index=3)
        for slot in (art,source,dest):
            for name in ('request','spec','choices','tracking','fitted','motion-complete'):
                save(slot/(name+'.json'),dict(req,at=4.))
            save(slot/'binding.json',binding)
            save(slot/'build-0.json',job)
        package=study.private(source/'Export')/(req['id']+'.pns')
        package.write_bytes(b'original')
        receipt=dict(source=source.name,result=report.checkpoint.digest(package))
        save(source/'state.json',dict(stage='ready',result=receipt['result']))
        save(art/'timeline.json',[dict(at=1,stage='concept'),dict(at=51,stage='mesh'),
                                  dict(at=201,stage='rig',attempt=1)])
        save(source/'timeline.json',[dict(stage=name,at=i,films=40)
                                      for i,name in enumerate(report.PHASES[2:]+['ready'])])
        save(source/'replay.json',dict(source=art.name,sculpts=1))
        trial=dict(seconds=dict(finish=2.,export=5.),active_s=7.)
        def record():return report.recut_history(item,dest,receipt,trial)
        self.assertEqual(record()['combined_active_s'],212.)
        self.assertEqual(record()['camera20_s'],229.)
        self.assertEqual(record()['prior_phases']['mesh'],150.)
        save(art/'build-0.json',dict(job,seed=43))
        self.assertNotIn('camera20_s',record())
        save(source/'replay.json',dict(source=dest.name,sculpts=1))
        with self.assertRaisesRegex(ValueError,'replay source'):record()

    def test_hold_is_immutable_and_belongs_to_exact_sculpt(self):
        item=study.cases()['jellyfish']
        folder=self.root/'cases'/'jellyfishsolid'
        study.private(folder)
        req=report.courier.spec(study.request(item))
        (folder/'request.json').write_text(json.dumps(req))
        receipt=folder/'binding.json'
        entry=dict(verified=True,id=req['id'],attempt=0)
        receipt.write_text(json.dumps(entry))
        with self.assertRaises(ValueError):study.hold(self.root,item,'solid','raw note')
        study.hold(self.root,item,'solid','face_reversed')
        self.assertEqual(study.visual_hold(folder,item),'face_reversed')
        with self.assertRaises(FileExistsError):study.hold(self.root,item,'solid','missing_eyes')
        self.assertEqual(report.measure(self.root,item,'solid')['status'],'visual_miss')
        receipt.write_text(json.dumps(dict(entry,attempt=1)))
        with self.assertRaises(ValueError):study.visual_hold(folder,item)

    def test_selected_projection_counts_each_camera_slate_once(self):
        sample=dict(status='ready',budget=dict(reader_only_x=1.4,concept_mesh_reader_x=1.3,all_nonfilm_x=1.2))
        first=dict(sample,clock=dict(paired_camera20_s=600.))
        second=dict(sample,replay_estimate=dict(paired_camera20_s=590.))
        third=dict(sample,recut=dict(paired_camera20_s=840.),
                   budget=dict(reader_only_x=None,concept_mesh_reader_x=2.1,all_nonfilm_x=1.5))
        rows=[first,second,third,dict(second,status='held'),dict(status='ready')]
        summary=report.selected_budget(rows)
        self.assertEqual([summary[k] for k in ('fresh','refit','recut','under_600_s')],[1,1,1,1])
        self.assertEqual(summary['seconds']['median'],600.)
        self.assertEqual(summary['reader_only_x'],dict(unreachable=1,required_for_all=None))
        self.assertEqual(summary['all_nonfilm_x'],dict(unreachable=0,required_for_all=1.5))
        self.assertEqual(report.selected_budget(rows[3:]),{})

    def test_interior_patch_must_match_packed_skin(self):
        tracks={k:dict(frames=30) for k in report.quality.TRACKS}
        package=dict(vertices=101212,triangles=81000)
        entry=dict(final_vertices=101212,final_triangles=81000,vertices=1212,triangles=2064,
                   edges=2595,frames=1530,front_views=5,holes_before=871,holes_after=12,
                   through_before=512,through_after=0,rear_support=12768,edge_min=.48,edge_max=1.55)
        self.assertEqual(report.lining_check(entry,package,tracks)['through_after'],0)
        for bad in (dict(edges=0),dict(final_triangles=81001),dict(front_views=3),dict(frames=1529),
                    dict(edge_min=.1),dict(edge_max=float('nan')),dict(through_after=220),dict(holes_after=190)):
            with self.assertRaises(ValueError):report.lining_check(dict(entry,**bad),package,tracks)

    def test_paused_camera_archive_identity(self):
        import handoff
        movie=self.root/'shot.mp4'
        movie.write_bytes(b'x'*1234)
        original=handoff.stamp(movie)
        receipt=[1,2,3,'abc']
        shot=[original,receipt]
        before=dict(reader=receipt,films={'a':shot})
        completed=dict(reader=receipt,films={'a':shot,'b':shot})
        self.assertEqual(handoff.compare(before,completed)['preserved_bytes'],1234)
        replacement=self.root/'other.mp4'
        replacement.write_bytes(movie.read_bytes())
        new=handoff.stamp(replacement)
        self.assertEqual(new[-1],original[-1])
        self.assertNotEqual(new[0],original[0])
        for bad in (dict(reader=new),dict(films={'a':shot}),dict(films={'b':shot,'c':shot}),
                    dict(films={'a':[new,receipt],'b':shot}),dict(films={'a':[original,new],'b':shot})):
            with self.assertRaises(ValueError):handoff.compare(before,dict(completed,**bad))
        alias=self.root/'copy.mp4'
        alias.symlink_to(movie)
        with self.assertRaises(ValueError):handoff.stamp(alias)

    def test_repeated_trials_have_one_explicit_order(self):
        history=report.history()
        self.assertIn(('wizard','drape'),history)
        self.assertLess(history.index(('penguin','visor')),history.index(('penguin','braced')))
        path=self.root/'trial-order.json'
        group={k:[] for k in study.cases()}
        for rows in ({},dict(group,pegasus=[]),dict(group,crab=[True]),dict(group,crab=['red','red']),
                     dict(group,crab=['../other']),dict(group,crab=['']),dict(group,crab='red')):
            path.write_text(json.dumps(rows))
            with self.assertRaises(ValueError):report.history(path)

    def test_crease_checks_both_sides_of_the_edit(self):
        tracks={k:dict(frames=30) for k in report.quality.TRACKS}
        package=dict(vertices=91000)
        first=dict(edges=11000,samples=1071,warnings=['crouch'],blockers=[],
                   tracks={k:dict(p01=.5,p99=1.8,worst=2.2) for k in tracks})
        first['tracks']['crouch']['p01']=.39
        later=dict(first,warnings=[],tracks=dict(first['tracks'],crouch=dict(p01=.464,p99=1.8,worst=2.2)))
        data=dict(original=first,package=later,hem=15100,final_vertices=91000)
        self.assertEqual(report.crease_check(data,package,tracks)['after'],.464)
        for bad in (dict(hem=195000),dict(original=later),dict(package=first),dict(final_vertices=3)):
            with self.assertRaises(ValueError):report.crease_check(dict(data,**bad),package,tracks)

    def test_separate_quantized_surface_audit(self):
        tracks={k:dict(frames=30) for k in report.quality.TRACKS}
        packed=dict(edges=11000,samples=1071,warnings=[],blockers=[],
                    tracks={k:dict(p01=.5,p99=1.8) for k in tracks})
        def result(**overrides):
            entry=dict(package=dict(packed,**overrides),final_vertices=3000)
            return report.shell_check(entry,dict(vertices=3000),tracks)
        self.assertEqual(result()['warnings'],0)
        for bad in (dict(samples=1070),dict(edges=0),dict(tracks={}),dict(blockers=['swap']),
                    dict(warnings=['swap'])):
            with self.assertRaises(ValueError):result(**bad)
        packed['tracks']['swap']['p99']=2.6
        with self.assertRaises(ValueError):result()
        self.assertEqual(result(warnings=['swap'])['warnings'],1)
        for value in (3.9,float('nan'),None,0.):
            packed['tracks']['swap']['p99']=value
            with self.assertRaises(ValueError):result()

    def test_portrait_split_requires_real_camera_markers(self):
        key='p'+'3'*32
        path=self.root/'film.log'
        stage='Retaking the eyes with a wider lens'
        rows=[dict(stage='track',at=1798477724.25,films=44,message=stage),
              dict(stage='track',at=1798477746.74,films=45)]
        first='Filming runs/eyes_'+key+'/films/watch.mp4 1024 576 Mon Dec 28 09:08:44 2026'
        end='Finished runs/eyes_'+key+'/films/watch.mp4 (3, 124, 576, 1024) in 18.6 s. Peak 60.78 GiB Mon Dec 28 09:09:02 2026'
        def get(sample=rows,stops=()):
            return report.paired_retakes(sample,{},stops,(self.root,key))
        self.assertIsNone(get())
        lines=first+'\n'+end+'\n'
        for text in (first,end,lines+lines,lines.replace('18.6','12.6'),
                     lines.replace(key,'p'+'4'*32),lines.replace('Dec 28','Dec 21'),
                     lines.replace('1024 576','1024 538'),lines.replace('09:09:02','09:09:19')):
            path.write_text(text)
            self.assertIsNone(get())
        path.write_text(lines)
        self.assertEqual(get(),dict(retry_camera_s=18.6,retry_waves=1,eye_retry_camera_s=18.6))
        self.assertIsNone(get(rows[:1]))
        self.assertIsNone(get(stops=[1798477726.]))
        self.assertIsNone(get([rows[0],dict(rows[-1],films=44)]))
        self.assertIsNone(get([rows[0],dict(rows[-1],stage='queue')]))
        self.assertIsNone(get(rows*2))

    def test_pair_only_complete_local_camera_intervals(self):
        rows=[dict(stage='track',at=t,pass_number=n,tool_pass=tool,retakes=count)
              for t,n,tool,count in [(0,1,False,0),(173,1,False,1),(194,1,False,2),
                        (204,1,False,2),(216,1,True,0),(236,1,True,1),
                        (249,2,True,0),(268,2,True,1)]]
        counts={(False,1):2,(True,1):1,(True,2):1}
        timing=report.paired_retakes(rows,counts,[])
        self.assertEqual(timing,dict(retry_camera_s=233.,retry_waves=2))
        self.assertEqual(report.paired_projection(1010,timing),dict(paired_camera20_s=817.))
        self.assertIsNone(report.paired_retakes(rows,counts,[90.]))
        self.assertIsNone(report.paired_retakes(rows[1:],counts,[]))
        self.assertIsNone(report.paired_retakes(rows[:-1],counts,[]))
        self.assertIsNone(report.paired_retakes(rows[:1]+[dict(stage='queue',at=9.)]+rows[1:],counts,[]))
        self.assertIsNone(report.paired_retakes(rows+[dict(message='Retaking the eyes with a wider lens')],counts,[]))
        self.assertFalse(report.paired_projection(1000,{}))

    def test_projection_includes_a_dependent_correction_wave(self):
        rows=[dict(stage=k,at=20*i,films=40) for i,k in enumerate(report.PHASES)]
        rows[6].update(pass_number=1,retakes=0)
        rows.insert(7,dict(stage='track',at=126,films=40,pass_number=1,retakes=1))
        rows.append(dict(stage='ready',at=180,films=41))
        result=report.clock(rows,None)
        self.assertEqual(result['active_s'],180)
        self.assertEqual(result['retry_waves'],1)
        self.assertEqual(result['camera20_s'],160)
        # A faster than 20 s local retry still pays for the entire hypothetical wave.
        self.assertEqual(result['paired_camera20_s'],174)

    def test_repeated_progress_updates_do_not_double_count_retries(self):
        rows=[dict(stage='track',at=i,pass_number=outcome,tool_pass=tool,retakes=count)
              for i,(outcome,tool,count) in enumerate([(1,False,1),(1,False,2),
                     (1,False,2),(2,False,1),(1,True,1),(1,True,1)])]
        self.assertEqual(report.clock(rows,None)['body_retakes'],4)

    def test_camera_retry_clock_excludes_an_interrupted_first_take(self):
        rows=[dict(stage='track',at=t,pass_number=n,tool_pass=False,retakes=count)
              for t,n,count in [(3,1,0),(152,1,1),(158,2,0),(176,2,1)]]
        self.assertEqual(report.clock(rows,None)['first_retry_s'],149.)
        failed=dict(status='failed',end=25.)
        self.assertNotIn('first_retry_s',report.clock(rows,None,attempts=[failed]))
        rows.insert(1,dict(stage='queue',at=10.))
        self.assertNotIn('first_retry_s',report.clock(rows,None))

    def test_repair_keeps_first_failure_in_denominator(self):
        miss=dict(run_item('beetle'),status='failed',stage='rig')
        better=dict(miss,run='beetlewide',status='fitted',fit={'match':True})
        result=report.summarize([[miss,better],[run_item('fridge')]])
        self.assertEqual(result['first_quality']['fit_miss_pct'],100.)
        self.assertEqual(result['latest_quality']['fit_miss_pct'],0.)
        self.assertEqual(result['latest_quality']['fit_checked'],1)
        self.assertIsNone(result['fresh_timing']['camera20_s'])

    def test_full_run_cost_survives_native_hold(self):
        baseline=[dict(stage=name,at=i,films=40) for i,name in enumerate(report.PHASES+['ready'])]
        failed=dict(run_item('mantis'),status='held',fit=dict(match=True),clock=report.clock(baseline,None))
        pending=dict(run_item('mantis'),run='mantisfold')
        result=report.summarize([[failed,pending]])
        self.assertEqual(result['first_quality']['full_miss_pct'],100.)
        self.assertIsNone(result['latest_quality']['full_miss_pct'])
        self.assertIsNone(result['fresh_timing']['active_s'])
        self.assertEqual(result['all_timing']['active_s']['median'],9.)
        self.assertEqual(result['all_timing']['camera20_s']['median'],26.)

    def test_empty_board_is_private_and_offline(self):
        data=report.collect(self.root,[])
        self.assertEqual(data['latest'],dict(pending=15))
        board.render(self.root,data)
        out=self.root/'index.html'
        self.assertFalse(out.stat().st_mode & 0o077)
        html=out.read_text()
        self.assertNotIn('https:',html)
        self.assertNotIn('<script',html)
        self.assertEqual(html.count('<article '),15)

    def test_board_separates_latest_from_previous_without_scripts(self):
        data=report.collect(self.root,[('wizard','drape'),('wizard','crease')])
        board.render(self.root,data)
        current,old=(self.root/'index.html').read_text().split('</main>')
        self.assertEqual(current.count('<article '),15)
        self.assertEqual(old.count('<article '),2)
        self.assertIn('wizard · crease',current)
        self.assertIn('wizard · drape',old)
        self.assertIn('Wizard · 2 earlier passes',old)
        chart=board.stages({'clock':{'seconds':{'rig':6.25,'video':40,'queue':900}}})
        self.assertIn('value="6.25"',chart)
        self.assertNotIn('900',chart)

    def test_anonymous_findings_and_retry_counts(self):
        import numeric_report
        data=report.collect(self.root,[])
        case=data['trials'][0]
        case.update(status='held',motion_issue='clipping',resumed_from=['track','finish','track'],
                    blockers=[dict(metric='gun_face_cm',point='private-pose')])
        result=numeric_report.summary(data,study,report)
        self.assertEqual(result['observations']['all_findings'],{'clipping':1})
        self.assertEqual(result['observations']['resumed_stages'],{'track':2,'finish':1})
        self.assertEqual(result['trials']['bulldog'][0]['blockers'],{'gun_face_cm':1})
        self.assertNotIn('private-pose',json.dumps(result))
        case['blockers'][0]['metric']='private-pose'
        with self.assertRaises(ValueError):numeric_report.summary(data,study,report)
        del case['blockers']
        case['resumed_from']=['private-pose']
        with self.assertRaises(ValueError):numeric_report.summary(data,study,report)

    def test_measurements_omit_input_and_reject_bad_fields(self):
        import numeric_report
        data=report.collect(self.root,[])
        case=data['trials'][0]
        case.update(run='bulldogprivate_suffix',prompt='raw input',path='/private/art',
                    clock=dict(seconds=dict(mesh=89.,operator='raw input')))
        result=json.dumps(numeric_report.summary(data,study,report))
        self.assertNotIn('private',result)
        self.assertNotIn('raw input',result)
        self.assertIn('89.0',result)
        case['clock']['seconds']['mesh']='raw input'
        with self.assertRaises(ValueError):numeric_report.summary(data,study,report)
        case['clock']['seconds']['mesh']=float('nan')
        with self.assertRaises(ValueError):numeric_report.summary(data,study,report)


class ProductionBudget(unittest.TestCase):
    def test_throughput_for_strict_wall_and_hidden_camera(self):
        from production_budget import required
        self.assertEqual(required(0.,0.,0.),1.)
        self.assertEqual(required(579.,0.,0.),1.)
        self.assertEqual(required(580.,0.,0.),1.01)
        self.assertEqual(required(120.,0.,400.,100.),1.21)
        self.assertEqual(required(0.,50.,555.,20.),2.01)
        self.assertIsNone(required(0.,5.,580.))
        self.assertIsNone(required(5.,25.,550.,50.))
        for bad in (-1,float('inf'),float('nan'),True):
            with self.assertRaises(ValueError):required(5.,7.,bad)

    def test_target_keeps_failed_retries_and_uses_replaced_finish(self):
        from production_budget import budget
        stages=dict(concept=100.,mesh=140.,rig=30.,samples=10.,reader=400.,
                    video=800.,track=280.,finish=40.,export=10.)
        timing=dict(seconds=stages,retry_waves=2,retry_camera_s=170.,paired_camera20_s=880.)
        fresh=dict(clock=timing,status='ready')
        expected=budget(fresh)
        self.assertEqual(expected['initial_wave_s'],410.)
        self.assertEqual(expected['before_camera_s'],270.)
        self.assertEqual(expected['review_to_export_s'],160.)
        self.assertEqual(expected['corrections_s'],40.)
        self.assertEqual(expected['required_savings_s'],280.)
        self.assertEqual(expected['reader_only_floor_s'],490.)
        self.assertEqual(expected['reader_only_x'],3.34)
        self.assertEqual(expected['all_nonfilm_x'],1.51)
        replay=dict(stages,mesh=80.)
        del replay['concept']
        reused=dict(status='ready',clock=dict(timing,seconds=replay),
                    replay_estimate=dict(original_concept_s=100.,original_mesh_s=60.,
                                         paired_camera20_s=880.))
        self.assertEqual(budget(reused),expected)
        changed=dict(status='ready',clock=dict(seconds=dict(finish=70.,export=20.)),
                     recut=dict(timing,paired_camera20_s=920.,prior_phases=stages))
        self.assertEqual(budget(changed)['required_savings_s'],320.)
        self.assertIsNone(budget(dict(fresh,status='held')))
        self.assertIsNone(budget(dict(fresh,clock=dict(seconds=stages))))
        for fields in (dict(retry_camera_s=290.),dict(retry_waves=0),dict(retry_waves=4),
                       dict(paired_camera20_s=876.),dict(seconds=dict(stages,mesh=None))):
            with self.assertRaises(ValueError):budget(dict(fresh,clock=dict(timing,**fields)))


class MatchedSchedule(unittest.TestCase):
    def setUp(self):
        self.probe=dict(artist_s=40.,flow_low_s=35.,flow_high_s=45.,min_sculpt_s=65.)
        self.run=dict(clock=dict(paired_camera20_s=800.,
                      seconds=dict(concept=132.,mesh=300.,samples=9.,reader=92.)))

    def test_only_old_loaders_receive_savings(self):
        from current_schedule import estimate
        plan=estimate(self.run,True,[(120.,False),(80.,False),(100.,True)],30.,self.probe)
        self.assertEqual(plan['mixed_s'],800.)
        self.assertEqual(plan['without_flow_credit_s'],730.)
        self.assertEqual(plan['lower_credit_s'],680.)
        self.assertEqual(plan['higher_credit_s'],670.)
        self.assertEqual(plan['old_flows'],2)
        fresh=estimate(self.run,False,[(300.,True)],0.,self.probe)
        self.assertEqual(fresh['higher_credit_s'],800.)
        self.assertEqual(fresh['lower_credit_s'],800.)
        self.assertEqual(fresh['artist_s'],0.)

    def test_respects_wave_and_replacement_times(self):
        from current_schedule import estimate
        # Removing 88 seconds from 101 leaves a 20-second camera wave.
        trial=estimate(self.run,False,[(300.,True)],88.,self.probe)
        self.assertEqual(trial['reader_s'],81.)
        replay=dict(clock=dict(seconds=dict(samples=9.,reader=92.,mesh=102.)),
            replay_estimate=dict(original_concept_s=132.,original_mesh_s=198.,paired_camera20_s=800.))
        recut=dict(clock=dict(seconds=dict(finish=35.)),
            recut=dict(prior_phases=self.run['clock']['seconds'],paired_camera20_s=800.))
        for record in (replay,recut):
            self.assertEqual(trial,estimate(record,False,[(300.,True)],88.,self.probe))

    def test_invalid_or_double_counted_stages(self):
        from current_schedule import estimate
        for stages in ([],[(300.,1)],[(300.,False),(100.,False)],[(float('nan'),False)]):
            with self.assertRaises(ValueError):
                estimate(self.run,False,stages,0.,self.probe)
        for probe in (dict(artist_s=201.),dict(flow_high_s=21.),dict(min_sculpt_s=-1.)):
            with self.assertRaises(ValueError):
                estimate(self.run,True,[(300.,False)],0.,dict(self.probe,**probe))


class ReaderBenchmark(unittest.TestCase):
    def test_motion_replay_requires_unmodified_weights_and_fresh_evaluation(self):
        import reader_motion as check
        metrics=dict(front=2.5,side=2.7,p95=9.,feet_p95=7.,face_p95=6.,worst_joint_mean=4.)
        ref=dict(fit_seconds=250.,validation_p95=9.,validation_goal=False,probes=metrics)
        row=dict(case='bulldog',training_set_pairs=2016,validation_pairs=135,test_pairs=192,joints=27,
                 measurements_per_model=10368,new_films=0,eligible_for_replay=True,
                 schedules=dict(reference=ref,late_six=dict(ref,fit_seconds=200.)))
        with tempfile.TemporaryDirectory() as place:
            dest=Path(place)
            original=dest/'original.pt'
            original.write_bytes(b'unchanged')
            (dest/'reference.pt').write_bytes(original.read_bytes())
            (dest/'late_six.pt').write_bytes(b'validated')
            info=dest/'comparison.json'
            receipt=dest/'models.json'
            def prepare(data):
                check.cp.write(info,data)
                check.cp.write(receipt,dict(layout='late_six',comparison=check.cp.digest(info),
                    weights={k:check.cp.digest(dest/(k+'.pt')) for k in row['schedules']}))
            prepare(row)
            self.assertEqual(check.verify(dest,original),'late_six')
            check.cp.write(info,dict(row,extra=True))
            with self.assertRaises(ValueError):check.verify(dest,original)
            for fields in (dict(test_pairs=188),dict(eligible_for_replay=False),dict(new_films=1),
                           dict(schedules=dict(reference=ref,late_six=dict(ref,fit_seconds=240.)))):
                prepare(dict(row,**fields))
                with self.assertRaises(ValueError):check.verify(dest,original)
            prepare(row)
            (dest/'late_six.pt').write_bytes(b'swapped')
            with self.assertRaises(ValueError):check.verify(dest,original)
            (dest/'late_six.pt').write_bytes(original.read_bytes())
            prepare(row)
            with self.assertRaises(ValueError):check.verify(dest,original)

    def test_motion_units_and_phase_changes(self):
        import reader_motion,numpy as np
        def pose(n):
            return dict(positions=np.zeros((n,26,3)),rotations=np.tile(np.eye(3),(n,26,1,1)))
        a,b=pose(3),pose(4)
        b['positions'][:]=[3,4,0]
        b['rotations'][:]=[[0,-1,0],[1,0,0],[0,0,1]]
        distance,angle,lengths=reader_motion.offsets(a,b)
        self.assertEqual(distance.shape,(4,26))
        self.assertTrue(lengths)
        np.testing.assert_allclose(distance,5.)
        np.testing.assert_allclose(angle,90.)
        b['positions'][0,5,2]=np.nan
        for bad in (b,pose(0),dict(a,rotations=np.ones((3,27,3,3)))):
            with self.assertRaises(ValueError):reader_motion.offsets(a,bad)

    def test_contact_phase_difference_uses_shortest_interval(self):
        from reader_phase import periodic_distance
        self.assertAlmostEqual(periodic_distance(.91,.07),.16)
        self.assertAlmostEqual(periodic_distance(.07,.91),.16)
        self.assertAlmostEqual(periodic_distance(0.,.5),.5)
        for value in (1.,-.1,float('nan'),True):
            with self.assertRaises(ValueError):periodic_distance(0.,value)

    def test_trial_accuracy_gate_uses_feet_and_face(self):
        import scale_replay
        metrics=dict(front=2.5,side=2.7,p95=9.,feet_p95=7.,face_p95=6.,worst_joint_mean=4.)
        ref=dict(fit_seconds=250.,validation_p95=9.,validation_goal=False,probes=metrics)
        candidate=dict(ref,fit_seconds=200.)
        self.assertTrue(scale_replay.qualifies(ref,candidate))
        self.assertFalse(scale_replay.qualifies(dict(ref,validation_goal=True),candidate))
        for bad in (dict(fit_seconds=238.),dict(fit_seconds=0.),dict(validation_p95=9.2),
                    dict(probes=dict(metrics,feet_p95=7.17)),dict(probes=dict(metrics,face_p95=6.16)),
                    dict(probes=dict(metrics,side=float('nan'))),dict(probes={})):
            self.assertFalse(scale_replay.qualifies(ref,dict(candidate,**bad)))

    def test_profile_covers_both_orders_and_each_stage(self):
        import reader_profile
        full=[[1.,2.,3.,4.]]*reader_profile.MEASURE
        self.assertEqual(reader_profile.summarize([full,full])['step_ms'],10.)
        for pair in ([full],[full,full[1:]],[full,[[0.,2.,3.,4.]]*reader_profile.MEASURE],
                     [full,[[float('inf'),2.,3.,4.]]*reader_profile.MEASURE]):
            with self.assertRaises(ValueError):reader_profile.summarize(pair)


class ReaderRejection(unittest.TestCase):
    def test_only_completed_hover_validation_misses(self):
        import pivot_replay,reader_plan
        plan=reader_plan.choose('hover','reference')
        history=[dict(epoch=i,means=dict(front=3.,side=3.),p95=12.-i*.5,elapsed=12.*(i+1))
                 for i in range(9)]
        data=dict(family='hover',floating_pivot=True,goal_met=False,validation=116,count=1728,
                  selected=8,schedule=vars(plan),passes=9,after=history)
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)
            def check(**fields):
                (path/'adapted.pivot.json').write_text(json.dumps(dict(data,**fields)))
                return pivot_replay.rejection(path)
            result=check()
            self.assertFalse(result['accepted'])
            self.assertEqual(result['training_pairs'],1612)
            self.assertEqual(result['validation_p95'],8.)
            for fields in (dict(family='people'),dict(after=history[:-1]),dict(goal_met=True),
                           dict(after=history[:8]+[dict(history[-1],p95=float('nan'))]),
                           dict(after=history[:8]+[dict(history[-1],p95=4.,means=dict(front=2.,side=2.))]),
                           dict(selected=1)):
                with self.assertRaises(ValueError):check(**fields)
            (path/'adapted.pt').touch()
            with self.assertRaises(ValueError):check()


class ForearmReview(unittest.TestCase):
    def test_arms_are_counted_independently(self):
        import forearms
        a=dict(floor_cm=-.5,under_floor=2,spread_cm=11.,crossed=0)
        b=dict(floor_cm=.5,under_floor=0,spread_cm=-1.,crossed=1)
        row=forearms.summarize(dict(walk=dict(frames=4,arms=dict(R=a,L=b))))
        self.assertEqual(row,dict(tracks=1,arm_frames=8,under_floor=2,crossed=1,
                                  lowest_cm=-.5,narrowest_cm=-1.))
        with self.assertRaises(ValueError):
            forearms.summarize(dict(walk=dict(frames=4,arms=dict(L=b))))


if __name__=='__main__':unittest.main()
