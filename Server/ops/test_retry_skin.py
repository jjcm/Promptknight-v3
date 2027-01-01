"""Exercise operator retries against the actual SQL schema and a disposable worker."""
from pathlib import Path
import sqlite3
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock

import retry_skin as retry
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'worker'))
import retention as keep


KEY='p'+'f'*32
OTHER='p'+'a'*32
RELEASE='forge-'+'7'*20+'-trellis03'
PROMPT='A grand piano with tap shoes'


class TestAdmission(unittest.TestCase):
    def setUp(self):
        db=self.db=sqlite3.connect(':memory:',isolation_level=None)
        self.addCleanup(db.close)
        schema=Path(__file__).resolve().parents[1].joinpath('schema.go').read_text().split('`')[1]
        db.executescript(schema)
        db.execute('PRAGMA foreign_keys=ON')
        db.executemany('INSERT INTO users VALUES (?,?,?,0,0,1)',[(x,x,x) for x in ('one','two')])
        self.skin(KEY,'free','failed','one',PROMPT)
        db.execute("INSERT INTO workers VALUES ('free',950)")
        db.execute("INSERT INTO studio_reports(skin,report) VALUES (?,?)",(KEY,'{"failure":"motion"}'))
        self.ticket=retry.eligible(db,1)

    def skin(self,key,lane,state,user,description):
        self.db.execute("""INSERT INTO skins (id,uid,prompt,rig,lane,state,created,finished,price,attempts,progress)
                         VALUES (?,?,?,'auto',?,?,1,100,'price_set_at_checkout',3,0.8)""",
                        (key,user,description,lane,state))

    def test_same_job_no_extra_entitlement_or_payment(self):
        self.assertTrue(retry.admit(self.db,self.ticket,1000))
        self.assertEqual(self.db.execute("""SELECT id,uid,prompt,seq,state,queued,finished,attempts,progress,
            label,ownership,amount,payment,refund,price FROM skins""").fetchall(),[
            (KEY,'one',PROMPT,1,'queued',1000,0,3,0,'Retrying with an improved rig','trial',0,'','','price_set_at_checkout')])
        self.assertEqual(self.db.execute("SELECT COUNT(*) FROM studio_reports").fetchone(),(0,))
        self.assertEqual(self.db.execute('SELECT skin,initial FROM studio_retries').fetchall(),
                         [(KEY,'{"failure":"motion"}')])
        self.assertFalse(retry.admit(self.db,self.ticket,1000))

    def test_busy_both_lanes_including_a_late_arrival(self):
        for lane in ('free','rapid'):
            for state in ('queued','working','checkout'):
                self.assertTrue(retry.available(self.db,1000))
                self.skin(OTHER,lane,state,'two','test')
                self.assertFalse(retry.admit(self.db,self.ticket,1000))
                self.assertFalse(self.db.in_transaction)
                self.db.execute('DELETE FROM skins WHERE id=?',(OTHER,))
        self.assertFalse(retry.admit(self.db,self.ticket,1041))
        self.assertEqual(self.db.execute("SELECT state FROM skins").fetchone(),('failed',))

    def test_profile_receipt_or_attempt_changed(self):
        db=self.db
        for col,bad in dict(lane='rapid',uid='two',state='ready',amount=1,payment='pi_1',checkout='cs_1',
                            refund='ref',ownership='kept',bundle='a',portrait='b',finished=900,
                            attempts=4,prompt='Someone else').items():
            before=db.execute(f'SELECT {col} FROM skins').fetchone()[0]
            db.execute(f'UPDATE skins SET {col}=?',(bad,))
            with self.subTest(col=col),self.assertRaises(ValueError):retry.admit(db,self.ticket,1000)
            self.assertFalse(db.in_transaction)
            db.execute(f'UPDATE skins SET {col}=?',(before,))
        for state in ('canceled','refunded'):
            db.execute('UPDATE skins SET state=?',(state,))
            with self.assertRaises(ValueError):retry.eligible(db,1)

    def test_decline_even_if_worker_file_missing(self):
        self.db.execute("UPDATE studio_reports SET report=?",('{"policy":true}',))
        with self.assertRaises(ValueError):retry.admit(self.db,self.ticket,1000)
        self.assertEqual(self.db.execute("SELECT state FROM skins").fetchone(),('failed',))

    def test_already_delivered_by_later_attempt(self):
        self.skin(OTHER,'rapid','ready','one',' '+PROMPT.upper())
        with self.assertRaises(ValueError):retry.admit(self.db,self.ticket,1000)
        self.db.execute("UPDATE skins SET uid='two' WHERE id=?",(OTHER,))
        self.assertTrue(retry.admit(self.db,self.ticket,1000))


class TestWorker(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        home=Path(tmp.name).resolve()
        self.settings=home/'.config/promptknight'
        self.settings.mkdir(parents=True)
        keep.write(self.settings/'free.json',dict(release=RELEASE))
        root=self.root=home/'demoBuild/prompts-night'
        forge=root/RELEASE/'Tools/Forge'
        forge.mkdir(parents=True)
        (forge/'produce.py').write_text('REVISION = 94\n')
        work=self.work=root/'jobs'/KEY
        work.mkdir(parents=True)
        self.stage=work.parent/('.retry-'+KEY)
        keep.write(work/'state.json',dict(stage='failed',revision=91))
        keep.write(work/'request.json',dict(id=KEY,rig='auto',prompt=PROMPT))
        keep.acknowledged(work)
        self.ticket=dict(id=KEY,seq=1,prompt=retry.digest(PROMPT),finished=11,attempts=1,owner=retry.digest('one'))
        usage=mock.patch.object(retry.shutil,'disk_usage',return_value=SimpleNamespace(free=80<<30))
        self.addCleanup(usage.stop)
        self.free=usage.start()

    def attempt(self,op='prepare',plate=False):
        return retry.prepare(self.root,self.settings,dict(op=op,ticket=self.ticket,plate=plate),keep)

    def test_handoff_and_repeat_invocation_before_admission(self):
        work=self.work
        path=self.root.parent/'sabin-assets'/('a'*16)
        path.mkdir(parents=True)
        tag=dict(id=path.name,name=KEY,action='prop',host='sabin')
        for p in (work/'build-3.json',path/'job.json'):keep.write(p,tag)
        before=set(work.iterdir())
        self.assertEqual(self.attempt('inspect'),dict(revision=94,old=91,source=True,photo=False))
        self.assertEqual(before,set(work.iterdir()))
        self.assertTrue(self.attempt()['prepared'])
        self.assertTrue(self.attempt()['prepared'])
        self.assertFalse((work/'state.json').exists())
        self.assertEqual((work/'distribution').read_text(),RELEASE)
        self.assertEqual(keep.read(work/'request.json'),dict(id=KEY,rig='auto',prompt=PROMPT))
        self.assertEqual(keep.read(work/'Repair/Previous'/KEY/'state.json')['revision'],91)
        self.assertEqual(keep.sculpts(work,path.parent),{path:tag})
        self.assertEqual(keep.read(work/'.first-outcome.json')['outcome'],dict(stage='failed',revision=91))
        work.rename(self.stage)
        self.assertTrue(self.attempt()['prepared'])
        self.assertFalse(self.stage.exists())
        self.assertTrue(work.is_dir())

    def test_prepared_retry_hands_the_first_sketch_to_a_fresh_worker(self):
        import base64,hashlib,poller
        drawing=b'\x89PNG\r\n\x1a\n'+b'first synthetic sketch for the current ticket'
        self.assertTrue(self.attempt()['prepared'])
        job=dict(id=KEY,lane='free',prompt=PROMPT,reference='',retrySketch=base64.b64encode(drawing).decode())
        poller.carry_drawing(self.work,job)
        repair=self.work/'Repair'
        self.assertEqual((repair/'guide.png').read_bytes(),drawing)
        self.assertEqual(keep.read(repair/'guide.json'),dict(id=KEY,prompt=retry.digest(PROMPT),
                         sha=hashlib.sha256(drawing).hexdigest(),source='thumbnail'))
        self.assertFalse((self.work/'reference.jpg').exists())
        self.assertEqual(keep.read(self.work/'request.json'),dict(id=KEY,rig='auto',prompt=PROMPT))
        self.assertEqual(keep.sweep(self.root,self.settings)['trimmed'],0)
        keep.write(self.work/'state.json',dict(stage='sketch'))
        poller.carry_drawing(self.work,dict(job,retrySketch=base64.b64encode(drawing+b'new').decode()))
        self.assertEqual((repair/'guide.png').read_bytes(),drawing)

    def test_recovery_survives_real_retention_cycle(self):
        import hashlib,os
        work=self.work
        sculpt=self.root.parent/'sabin-assets'/('7'*16)
        sculpt.mkdir(parents=True)
        tag=dict(id=sculpt.name,name=KEY,action='prop',host='sabin')
        for item in (work/'build-2.json',sculpt/'job.json'):keep.write(item,tag)
        (sculpt/'original.glb').write_bytes(b'sculpt')
        self.assertTrue(self.attempt()['prepared'])
        self.assertEqual(keep.sweep(self.root,self.settings)['trimmed'],0)
        self.assertTrue(sculpt.exists())
        self.assertFalse((work/keep.RECEIPT).exists())
        for i,job in enumerate([work]+[work.parent/('p'+str(j)*32) for j in range(3)]):
            job.mkdir(exist_ok=True)
            for name,ext in (('Export','pns'),('Portraits','png')):
                (job/name).mkdir()
                (job/name/(job.name+'.'+ext)).write_bytes(b'validated')
            sha=hashlib.sha256(b'validated').hexdigest()
            keep.write(job/'state.json',dict(stage='ready',revision=94,result=sha,portrait=sha))
            os.utime(job/'state.json',(10000+i,10000+i))
            keep.acknowledged(job)
        self.assertEqual(keep.sweep(self.root,self.settings),dict(retained=3,trimmed=1,sculpts=1,deferred=0))
        self.assertFalse(sculpt.exists())
        self.assertFalse((work/'Repair').exists())
        self.assertEqual(keep.read(work/'.first-outcome.json')['outcome'],dict(stage='failed',revision=91))
        self.assertEqual((work/'Export'/(KEY+'.pns')).read_bytes(),b'validated')
        self.assertEqual(keep.sweep(self.root,self.settings)['trimmed'],0)

    def test_keep_first_outcome_only(self):
        old=dict(stage='failed',revision=74,prompt=PROMPT,title='private',
                 message='No clear hammer swing. Try a less crowded silhouette.')
        result=retry.origin(self.work,old,keep)
        self.assertEqual(result['outcome'],dict(stage='failed',revision=74,failure='swing'))
        keep.write(self.work/'.first-outcome.json',result)
        self.assertEqual(retry.origin(self.work,dict(revision=94),keep),result)

    def test_missing_receipt_or_wrong_revision(self):
        (self.work/keep.RECEIPT).unlink()
        with self.assertRaises(FileNotFoundError):self.attempt()
        for bad in (dict(revision=94),dict(revision=91,policy_declined=True),
                    dict(revision=91,message='Please describe an original character')):
            keep.write(self.work/'state.json',dict(stage='failed',**bad))
            keep.acknowledged(self.work)
            with self.assertRaises(ValueError):self.attempt()
        self.assertFalse(self.stage.exists())

    def test_original_reference_required(self):
        message='Create an original playable character inspired by this reference.'
        keep.write(self.work/'request.json',dict(id=KEY,rig='auto',prompt=message))
        self.ticket['prompt']=retry.digest(message)
        with self.assertRaises(ValueError):self.attempt()
        (self.work/'reference.jpg').write_bytes(b'jpeg')
        self.assertTrue(self.attempt()['prepared'])
        self.assertEqual((self.work/'reference.jpg').read_bytes(),b'jpeg')

    def test_speculative_copy_never_follows_links(self):
        outside=self.root/'private'
        outside.write_bytes(b'private file')
        (self.work/'reference.jpg').symlink_to(outside)
        with self.assertRaises(ValueError):self.attempt()
        self.assertFalse(self.stage.exists())
        self.assertEqual(outside.read_bytes(),b'private file')
        (self.work/'Concepts').mkdir()
        (self.work/'Concepts/art.png').symlink_to(outside)
        with self.assertRaises(ValueError):retry.copy_source(self.work,'Concepts',self.root,keep)

    def test_hammer_retry_replays_recordings_without_authorizing_export(self):
        work=self.work
        data=dict(op='prepare',ticket=self.ticket,recordings=True)
        def replay(**kw):
            return retry.prepare(self.root,self.settings,dict(data,**kw),keep)
        for opts in (dict(motion=True),dict(plate=True),dict(sculpt=0),dict(recordings='yes')):
            with self.assertRaisesRegex(ValueError,'Select only one'):replay(**opts)
        with self.assertRaisesRegex(ValueError,'preserved hammer'):replay()
        keep.write(work/'state.json',dict(stage='failed',revision=91,generator='TRELLIS.2',
                                          failure='swing',rig='biped'))
        keep.acknowledged(work)
        with self.assertRaisesRegex(ValueError,'Incomplete recordings'):replay()
        for f in retry.RECORDING_FILES:(work/f).touch()
        for key in (OTHER,KEY):
            keep.write(work/'binding.json',dict(id=key,generator='TRELLIS.2',verified=True))
            if key==OTHER:
                with self.assertRaisesRegex(ValueError,'Invalid recorded binding'):replay()
        (work/'motion-complete.json').touch()
        with self.assertRaisesRegex(ValueError,'completed motion'):replay()
        (work/'motion-complete.json').unlink()
        self.assertTrue(replay(op='inspect')['recordings'])
        with mock.patch.object(retry,'recover_recordings',side_effect=ValueError('bad take')):
            with self.assertRaisesRegex(ValueError,'bad take'):replay()
        self.assertFalse(self.stage.exists())
        self.assertEqual(keep.read(work/keep.RECEIPT),keep.describe(work))
        def transfer(src,dest,forge,r,original):
            r.write(dest/'recording-reuse.json',dict(previous=91,revision=94))
            r.write(dest/'binding.json',dict(id=KEY))
        with mock.patch.object(retry,'recover_recordings',side_effect=transfer) as called:
            self.assertTrue(replay()['prepared'])
            self.assertTrue(replay()['prepared'])
            called.assert_called_once()
            for f in ('motion-complete.json','motion-reuse.json','surface-complete.json','interventions.json'):
                self.assertFalse((work/f).exists())
            self.assertEqual(keep.read(work/'Repair/Previous'/KEY/'state.json')['failure'],'swing')
            with self.assertRaisesRegex(ValueError,'Prepared request changed'):replay(recordings=False)

    def test_only_a_preserved_motion_failure_can_transfer(self):
        work=self.work
        data=dict(op='prepare',ticket=self.ticket,motion=True)
        def retrying(**overrides):
            return retry.prepare(self.root,self.settings,dict(data,**overrides),keep)
        with self.assertRaisesRegex(ValueError,'preserved'):retrying()
        for overrides in (dict(plate=True),dict(sculpt=0),dict(motion=1)):
            with self.assertRaisesRegex(ValueError,'motion or a sculpt'):retrying(**overrides)
        keep.write(work/'state.json',dict(stage='failed',revision=91,generator='TRELLIS.2',
                                          failure='motion',rig='biped'))
        keep.acknowledged(work)
        with self.assertRaisesRegex(ValueError,'Incomplete motion'):retrying()
        for f in retry.MOTION_FILES:(work/f).touch()
        keep.write(work/'motion-complete.json',dict(id=KEY,rig='biped',revision=91))
        keep.write(work/'surface-complete.json',dict(actor=OTHER,revision=91))
        with self.assertRaisesRegex(ValueError,'Mismatched motion'):retrying()
        keep.write(work/'surface-complete.json',dict(actor=KEY,revision=91))
        self.assertTrue(retrying(op='inspect')['motion'])
        with mock.patch.object(retry,'recover_motion',side_effect=ValueError('bad movie')):
            with self.assertRaisesRegex(ValueError,'bad movie'):retrying()
        self.assertFalse(self.stage.exists())
        self.assertEqual(keep.read(work/keep.RECEIPT),keep.describe(work))
        def transfer(src,dest,forge,r,original):
            r.write(dest/'motion-reuse.json',dict(previous=91,revision=94))
            r.write(dest/'binding.json',dict(id=KEY))
        with mock.patch.object(retry,'recover_motion',side_effect=transfer) as called:
            self.assertTrue(retrying()['prepared'])
            self.assertTrue(retrying()['prepared'])
            called.assert_called_once()
            self.assertFalse((work/'interventions.json').exists())
            self.assertEqual(keep.read(work/'Repair/Previous'/KEY/'state.json')['failure'],'motion')
            with self.assertRaisesRegex(ValueError,'Prepared request changed'):retrying(motion=False)

    def test_motion_reference_requires_matching_private_book(self):
        work=self.work
        self.assertIsNone(retry.motion_reference(work,keep))
        book=work/'Repair'/'clear_face'
        book.mkdir(parents=True)
        keep.write(work/'spec.json',{'model':'A'})
        keep.write(book/'spec.json',{'model':'A'})
        keep.write(book/'request.json',keep.read(work/'request.json'))
        (book/'reference.jpg').write_bytes(b'\xff\xd8source')
        self.assertEqual(retry.motion_reference(work,keep),book)
        keep.write(book/'request.json',dict(id=OTHER,rig='auto',prompt=PROMPT))
        with self.assertRaisesRegex(ValueError,'Alternate does not match'):
            retry.motion_reference(work,keep)
        keep.write(book/'request.json',keep.read(work/'request.json'))
        second=work/'Repair'/'open_pose'
        retry.shutil.copytree(book,second)
        (second/'reference.jpg').write_bytes(b'\xff\xd8other')
        with self.assertRaisesRegex(ValueError,'references disagree'):
            retry.motion_reference(work,keep)
        (second/'reference.jpg').unlink()
        (second/'reference.jpg').symlink_to(book/'reference.jpg')
        with self.assertRaisesRegex(ValueError,'Unsafe alternate'):
            retry.motion_reference(work,keep)
        (work/'reference.jpg').write_bytes(b'\xff\xd8source')
        self.assertEqual(retry.motion_reference(work,keep),work)

    def test_restore_loads_pose_with_the_rigging_interpreter(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(Path,'home',return_value=Path(tmp)):
            self.assertEqual(retry.motion_python(False),sys.executable)
            with self.assertRaisesRegex(ValueError,'rigging environment'):retry.motion_python(True)
            target=Path(tmp)/'code/TRELLIS.2/.venv/bin/python'
            target.parent.mkdir(parents=True)
            target.symlink_to(sys.executable)
            self.assertEqual(retry.motion_python(True),str(target))

    def test_repolish_requires_only_late_strain_and_intact_anchors(self):
        work=self.work
        source=dict(stage='failed',revision=91,generator='TRELLIS.2',failure='tool',
                    failed_tool='fitcheck',failed_step='finish',rig='biped')
        for f in retry.MOTION_FILES:
            if f!='Binds':(work/f).touch()
        keep.write(work/'motion-complete.json',dict(id=KEY,rig='biped',revision=91))
        keep.write(work/'surface-complete.json',dict(actor=KEY,revision=91))
        bind=work/'Binds'/'Local'/KEY
        bind.mkdir(parents=True)
        (bind/'anchors.npz').touch()
        checks={k:True for k in ('surface','skeleton','weights','finite','seams')}
        fit=dict(key=KEY,kind='biped',accepted=False,checks=dict(checks,**{'no widespread stretching':False}))
        for change in (dict(key=OTHER),dict(kind='hover'),dict(accepted=True),dict(checks=checks),
                       dict(checks=dict(fit['checks'],seams=False))):
            keep.write(bind/'fitcheck.json',dict(fit,**change))
            with self.assertRaises(ValueError):retry.motion_source(work,source,keep)
        keep.write(bind/'fitcheck.json',fit)
        for change in (dict(failed_step='bind'),dict(failed_tool='export'),dict(failure='safety')):
            with self.assertRaises(ValueError):retry.motion_source(work,dict(source,**change),keep)
        self.assertTrue(retry.motion_source(work,source,keep))
        self.assertFalse(retry.motion_source(work,dict(source,failure='motion'),keep))
        (bind/'anchors.npz').unlink()
        with self.assertRaises(ValueError):retry.motion_source(work,source,keep)

    def test_standard_sculpt_zero_is_a_real_selection(self):
        data=dict(op='prepare',ticket=self.ticket,sculpt=0)
        keep.write(self.work/'build-0.json',dict(id='3'*16,name=KEY,action='prop',host='sabin'))
        calls=[]
        def rebound(work,dest,forge,r,*,sculpt=None):
            calls.append(sculpt)
            r.write(dest/'binding.json',dict(id=KEY,attempt=sculpt))
        with mock.patch.object(retry,'recover_plate',side_effect=rebound):
            self.assertEqual(retry.prepare(self.root,self.settings,dict(data,op='inspect'),keep)['sculpt'],0)
            self.assertFalse(calls)
            self.assertTrue(retry.prepare(self.root,self.settings,data,keep)['prepared'])
            self.assertTrue(retry.prepare(self.root,self.settings,data,keep)['prepared'])
            self.assertEqual(calls,[0])
            for overrides in (dict(sculpt=None),dict(sculpt=1),dict(sculpt=None,plate=True)):
                with self.assertRaisesRegex(ValueError,'Prepared request changed'):
                    retry.prepare(self.root,self.settings,dict(data,**overrides),keep)

    def test_retained_repair_sculpts_use_their_own_receipts(self):
        data=dict(op='inspect',ticket=self.ticket)
        for attempt in (6,7,9,10,11):
            with self.assertRaisesRegex(ValueError,'No retained'):
                retry.prepare(self.root,self.settings,dict(data,sculpt=attempt),keep)
            keep.write(self.work/('build-%d.json'%attempt),dict(id='9'*16))
            self.assertEqual(retry.prepare(self.root,self.settings,dict(data,sculpt=attempt),keep)['sculpt'],attempt)

    def test_alternate_reuses_only_the_sealed_plate_family(self):
        for i,profile in ((8,'open_pose'),(9,'open_pose'),(10,'clear_face'),(11,'clear_face')):
            with self.subTest(sculpt=i):
                work=self.work
                for name in ('Concepts','Repair/open_pose','Repair/clear_face'):
                    (work/name).mkdir(parents=True,exist_ok=True)
                    keep.write(work/name/'choices.json',{'family':name})
                    if name.startswith('Repair/'):
                        (work/name/'Concepts').mkdir(exist_ok=True)
                        (work/name/'reference.jpg').write_bytes(b'expired nested test fixture')
                        for part in ('spec.json','request.json'):keep.write(work/name/part,{})
                for name in ('spec.json','choices.json','Repair/guide.json',f'build-{i}.json'):
                    keep.write(work/name,dict(id='9'*16))
                dest=work.parent/('stage%d'%i)
                (dest/'Repair').mkdir(parents=True)
                with mock.patch.object(retry.subprocess,'run',side_effect=RuntimeError('stop')) as child:
                    with self.assertRaisesRegex(RuntimeError,'stop'):
                        retry.recover_plate(work,dest,self.root,keep,sculpt=None if i==8 else i)
                    command=child.call_args.args[0]
                    self.assertEqual(command[-2:],[str(i),profile])
                    self.assertEqual(child.call_args.kwargs['env']['CUDA_VISIBLE_DEVICES'],'')
                    compile(command[command.index('-c')+1],'<offline>','exec')
                self.assertEqual(list(dest.glob('Repair/*/choices.json')),[dest/'Repair'/profile/'choices.json'])
                self.assertEqual(list(dest.glob('build-*.json')),[dest/f'build-{i}.json'])
                self.assertTrue((dest/'Repair/guide.json').is_file())
                self.assertFalse(list(dest.rglob('reference.jpg')))
                keep.write(work/'Repair'/profile/'declined.json',{})
                (work.parent/('blocked%d'%i)).mkdir()
                with self.assertRaisesRegex(ValueError,'Declined alternate'):
                    retry.recover_plate(work,work.parent/('blocked%d'%i),self.root,keep,sculpt=i)
                (work/'Repair'/profile/'declined.json').unlink()

    def test_invalid_selection_leaves_rejected_job_intact(self):
        data=dict(op='prepare',ticket=self.ticket)
        for choice in (True,False,1.5,'1',-1,4,5,8,12):
            with self.assertRaisesRegex(ValueError,'Select one'):
                retry.prepare(self.root,self.settings,dict(data,sculpt=choice),keep)
        with self.assertRaisesRegex(ValueError,'Select one'):
            retry.prepare(self.root,self.settings,dict(data,sculpt=1,plate=True),keep)
        with self.assertRaisesRegex(ValueError,'No retained'):
            retry.prepare(self.root,self.settings,dict(data,sculpt=2),keep)
        self.assertFalse(self.stage.exists())
        self.assertEqual(keep.read(self.work/keep.RECEIPT),keep.describe(self.work))

    def test_cpu_preflight_failure_or_interrupted_by_new_player(self):
        with mock.patch.object(retry,'recover_plate',side_effect=RuntimeError):
            with self.assertRaises(RuntimeError):self.attempt(plate=True)
        with mock.patch.object(keep,'claim_keys',side_effect=[set(),set(),{OTHER}]):
            with self.assertRaises(ValueError):self.attempt()
        self.assertFalse(self.stage.exists())
        self.assertEqual(keep.read(self.work/keep.RECEIPT),keep.describe(self.work))

    def test_fail_closed_busy_or_low_space(self):
        for lane in ('free','rapid'):
            busy=self.settings/(lane+'-claim.json')
            keep.write(busy,dict(id=OTHER))
            with self.assertRaises(ValueError):self.attempt()
            busy.unlink()
        self.free.return_value=SimpleNamespace(free=25<<30)
        with self.assertRaises(ValueError):self.attempt()
        self.assertFalse(self.stage.exists())


if __name__=='__main__':unittest.main()
