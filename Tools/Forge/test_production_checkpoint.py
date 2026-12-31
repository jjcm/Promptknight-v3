"""No renderer or external calls. Exercise restart boundaries inside a production."""
from contextlib import chdir, redirect_stdout
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

import produce
import production_checkpoint as checkpoint


class CheckpointTests(unittest.TestCase):
    def test_failed_sculpt_cannot_echo_into_its_own_log(self):
        # Refuse same-inode redirection inside this toy child, so even a
        # regression cannot cause unbounded growth during a test.
        case=Path('sculpt')
        case.mkdir()
        (case/'worker.py').write_text("""import os,sys
from pathlib import Path
p=Path('job.log')
p.write_bytes(b'partial mesh\\n')
if os.path.samestat(os.fstat(1),p.stat()):sys.exit(17)
print(p.read_text(),end='')
sys.exit(2)
""")
        with self.assertRaises(subprocess.CalledProcessError) as caught:
            self.job.run_sculpt(case)
        self.assertEqual(caught.exception.returncode,2)
        self.assertEqual((case/'job.log').read_bytes(),b'partial mesh\n')
        self.assertEqual((case/'launcher.log').read_bytes(),b'partial mesh\n')
        (case/'launcher.log').unlink()
        (case/'launcher.log').hardlink_to(case/'job.log')
        with self.assertRaises(OSError):self.job.run_sculpt(case)

    def setUp(self):
        self.enterContext(chdir(self.enterContext(tempfile.TemporaryDirectory())))
        self.enterContext(redirect_stdout(io.StringIO()))
        self.request={"id":"example","rig":"auto","prompt":"blue wren"}
        self.job=produce.Production(self.request)
        self.job.kind="biped"
        self.job.bind.mkdir(parents=True)
        for item in ("spec.json","binding.json","tracking.json",self.job.bind/"rig.json"):
            checkpoint.write(Path(item),{"test":"stable"})
        root=self.job.runfolder
        for path in (root/'cues/idle.json',root/'films/idle.json',root/'clips/idle/det.npz',
                     root/'clips/idle/fit.json',root/'clips/idle/fit.npz'):
            path.parent.mkdir(parents=True,exist_ok=True)
            path.write_bytes(b'complete')
        Path('session.list').write_text(str(root/'cues/idle.json')+'\n')

    def test_bounded_fit_checks(self):
        self.job.spec={'rig':'biped'}
        self.job.choices={'order':[0],'plates':{'0':{'seed':12}}}
        self.job.sculpt=Mock(return_value=(Path('.'),[]))
        def reject(script):
            return subprocess.CalledProcessError(1,('/private/location',script,'confidential'))
        errors=[reject(s) for s in ['anatomy.py','membrane.py','fitcheck.py','/secret']]
        with patch.object(produce,'run',side_effect=errors),self.assertRaises(produce.Problem) as caught:
            self.job.model()
        self.assertEqual(caught.exception.code,'rig')
        self.assertEqual(self.job.summary['fit_checks'],['anatomy','membrane','fitcheck','sculpt'])
        self.job.sculpt.side_effect=reject('worker.py')
        with self.assertRaises(produce.Problem) as caught:self.job.model()
        self.assertEqual(caught.exception.code,'')

    def test_missing_or_replaced_fit_reenters_the_solver(self):
        checkpoint.remember(self.job)
        for path in (self.job.runfolder/'clips/idle/det.npz',self.job.runfolder/'clips/idle/fit.npz'):
            path.unlink()
            self.assertFalse(checkpoint.complete(self.job))
            path.write_bytes(b'other')
            self.assertFalse(checkpoint.complete(self.job))
            path.write_bytes(b'complete')
            self.assertTrue(checkpoint.complete(self.job))

    def test_same_identity_only(self):
        self.assertFalse(checkpoint.complete(self.job))
        checkpoint.remember(self.job)
        self.assertTrue(checkpoint.complete(self.job))
        for item in ("spec.json","binding.json","tracking.json","session.list",self.job.bind/"rig.json","reference.jpg"):
            file=Path(item)
            old=file.read_bytes() if file.is_file() else None
            file.write_bytes(b"other")
            self.assertFalse(checkpoint.complete(self.job),item)
            if old:file.write_bytes(old)
            else:file.unlink()
        self.job.request["prompt"]="new"
        self.assertFalse(checkpoint.complete(self.job))

    def recorded(self):
        job=self.job
        old=job.summary['revision']-1
        job.summary['revision']=old
        job.family='paws2'
        parts=[job.bind/'anchors.npz',job.bind/'surface.npz',Path('Readers/paws2.pt'),
               Path('Art/Local/example.glb'),job.runfolder/'films/idle.mp4']
        for i,path in enumerate(parts):
            path.parent.mkdir(parents=True,exist_ok=True)
            path.write_bytes(bytes([i+1])*128)
        checkpoint.write(Path('binding.json'),dict(id=job.key,verified=True,
                   generator=produce.GENERATOR,mesh_sha256=checkpoint.digest(parts[3])))
        reader=checkpoint.digest(parts[2])
        checkpoint.write(Path('tracking.json'),dict(actor=job.key,model=reader,family=job.family,
            generator=produce.GENERATOR,binding=checkpoint.digest(Path('binding.json'))))
        checkpoint.write(job.runfolder/'clips/idle/fit.json',dict(take='idle',reader=reader,
                         role=job.key,film=checkpoint.digest(parts[4])))
        checkpoint.remember(job)
        checkpoint.remember_surface(job,checkpoint.surface_signature(job))
        job.summary['revision']=old+1
        return old,parts

    def test_verified_motion_survives_only_an_explicit_staged_transfer(self):
        old,parts=self.recorded()
        sig=json.loads(Path('motion-complete.json').read_bytes())
        self.assertFalse(checkpoint.complete(self.job))
        with patch('footage.delivered',return_value=True):
            self.assertEqual(checkpoint.reuse_motion(self.job,old,generator=produce.GENERATOR),1)
        self.assertTrue(checkpoint.complete(self.job))
        self.assertTrue(checkpoint.surface_ready(self.job))
        self.assertEqual(json.loads(Path('motion-complete.json').read_bytes()),dict(sig,revision=old+1))
        self.assertEqual(checkpoint.digest(parts[1]),json.loads(Path('motion-reuse.json').read_bytes())['surface'])
        with self.assertRaises(ValueError):
            checkpoint.reuse_motion(self.job,old,generator=produce.GENERATOR)

    def test_restore_rehearsal_only_reproduces_sealed_original_bind(self):
        import numpy as np
        import hashlib
        old,parts=self.recorded()
        job=self.job
        job.summary['revision']=old
        layout=np.eye(3)
        skin=dict(v=layout,joints=np.zeros((3,4),'u1'),weights=np.eye(3,4,dtype='f'))
        buf=io.BytesIO()
        np.savez(buf,**skin)
        bind=job.bind
        record=json.loads(Path('binding.json').read_bytes())
        checkpoint.write(Path('binding.json'),dict(record,bind_sha256=hashlib.sha256(buf.getvalue()).hexdigest()))
        np.savez(parts[0],layout=layout,weights=skin['weights'],joints=skin['joints'])
        checkpoint.remember(job)
        checkpoint.remember_surface(job,checkpoint.surface_signature(job))
        job.summary['revision']=old+1
        with patch('pose.Actor') as actor:
            actor.return_value.p=layout
            actor.return_value.surface.side_effect=lambda:dict(skin,weights=skin['weights']*0)
            Path('state.json').touch()
            with self.assertRaises(ValueError):checkpoint.restore_rehearsal_bind(job,old)
            Path('state.json').unlink()
            anchors=parts[0].read_bytes()
            parts[0].write_bytes(b'corrupt')
            with self.assertRaises(ValueError):checkpoint.restore_rehearsal_bind(job,old)
            parts[0].write_bytes(anchors)
            skin['v']=layout+1
            before=parts[1].read_bytes()
            with self.assertRaisesRegex(ValueError,'reproduce'):checkpoint.restore_rehearsal_bind(job,old)
            self.assertEqual(parts[1].read_bytes(),before)
            self.assertTrue(Path('surface-complete.json').is_file())
            skin['v']=layout
            (bind/'body.bin').touch()
            checkpoint.restore_rehearsal_bind(job,old)
        self.assertFalse(checkpoint.complete(job))
        self.assertFalse(checkpoint.surface_ready(job))
        self.assertFalse((bind/'body.bin').exists())
        self.assertEqual(parts[1].read_bytes(),buf.getvalue())
        self.assertEqual(parts[0].read_bytes(),anchors)

    def test_offline_blinks_require_votes_from_the_actual_movie_and_frame(self):
        self.recorded()
        base=Path('Expressions')/self.job.key/'evidence'
        base.mkdir(parents=True)
        panel=base/'idle_2.jpg'
        panel.write_bytes(b'panel')
        movie=self.job.runfolder/'films/idle.mp4'
        sha=checkpoint.digest(movie)
        checkpoint.write(base/'idle.json',dict(source=sha,events=[dict(view=panel.name)]))
        def verify():checkpoint.verify_blinks(self.job,['idle'])
        for answers in ({},{panel.name:dict(digest=checkpoint.digest(panel),source='other')}):
            checkpoint.write(base/'answers.json',answers)
            with self.assertRaises(ValueError):verify()
        checkpoint.write(base/'answers.json',{panel.name:dict(source=sha,digest=checkpoint.digest(panel),shut=[1,1,1])})
        verify()
        panel.write_bytes(b'substitute')
        with self.assertRaises(ValueError):verify()
        panel.write_bytes(b'panel')
        movie.write_bytes(b'other')
        with self.assertRaises(ValueError):verify()

    def test_changed_movie_reader_mesh_weights_or_take_are_rejected(self):
        old,parts=self.recorded()
        records=[Path('motion-complete.json'),Path('surface-complete.json')]
        before=[q.read_bytes() for q in records]
        def reject():
            with self.assertRaises(ValueError):
                checkpoint.reuse_motion(self.job,old,generator=produce.GENERATOR)
            self.assertFalse(Path('motion-reuse.json').exists())
            self.assertEqual([q.read_bytes() for q in records],before)
        with patch('footage.delivered',return_value=False):reject()
        with patch('footage.delivered',return_value=True):
            for path in parts+[self.job.runfolder/'clips/idle/fit.npz',Path('session.list')]:
                with self.subTest(path=path):
                    original=path.read_bytes()
                    path.write_bytes(b'changed')
                    reject()
                    path.write_bytes(original)
            Path('state.json').touch()
            reject()

    def test_missing_transferred_receipt_never_falls_back_to_rendering(self):
        Path('motion-reuse.json').touch()
        self.job.draw=Mock(side_effect=AssertionError('unrequested sketch'))
        with self.assertRaisesRegex(ValueError,'Missing design'):self.job.design()
        Path('jobs').mkdir()
        self.job.design=Mock()
        self.job.fit_before_cameras=Mock(side_effect=AssertionError('unrequested refit'))
        with patch.object(produce.courier,'WORK',Path('jobs')), patch.object(produce.shutil,'disk_usage',return_value=Mock(free=99<<30)):
            with self.assertRaisesRegex(ValueError,'preserved motion'):self.job.run()

    def test_reenter_finish_without_another_movie(self):
        self.job.summary.update(fraction=.941,films=39)
        checkpoint.write(self.job.state,self.job.summary)
        checkpoint.remember(self.job)
        Path("jobs").mkdir()
        with patch.object(produce.courier,"WORK",Path("jobs")), patch.dict(os.environ,{"NIGHT_FREE_WORKER":"1","NIGHT_RAPID":"0"}):
            job=produce.Production(self.request)
            job.kind="biped"
            job.design=Mock()
            job.fit_before_cameras=Mock(side_effect=AssertionError("unnecessary refit"))
            job.teach=Mock(side_effect=AssertionError("reader retrained"))
            job.film=Mock(side_effect=AssertionError("cameras restarted"))
            job.finish=Mock()
            with patch.object(produce.shutil,"disk_usage",return_value=Mock(free=99<<30)):job.run()
            job.finish.assert_called_once()
            self.assertEqual(job.summary["fraction"],.941)
            self.assertEqual(job.summary["films"],39)

    def test_atomic_after_interruption(self):
        file=Path("surface.npz")
        file.write_bytes(b"last complete file")
        with self.assertRaises(InterruptedError):
            with checkpoint.pending(file) as partial:
                partial.write(b"partial")
                raise InterruptedError()
        self.assertEqual(file.read_bytes(),b"last complete file")
        self.assertFalse(list(Path().glob("*.part")))

    def test_reader_rename_can_be_resumed_without_a_gpu(self):
        Path('tracking.json').unlink()
        self.job.family='paws2'
        model=Path('Readers/paws2.pt')
        model.parent.mkdir()
        staged=model.with_suffix('.training')
        model.write_bytes(b'unrecognised older model')
        self.assertFalse(checkpoint.reader_ready(self.job,model,produce.GENERATOR))
        staged.write_bytes(b'calibrated reader')
        replace=Path.replace
        def interrupt(path,target):
            if path==staged:raise InterruptedError()
            return replace(path,target)
        with patch.object(Path,'replace',interrupt),self.assertRaises(InterruptedError):
            checkpoint.publish_reader(self.job,model,produce.GENERATOR,None)
        with patch.object(produce,'run',side_effect=AssertionError('unexpected retrain')):
            self.job.teach()
            self.job.teach()
        self.assertFalse(staged.exists())
        self.assertEqual(model.read_bytes(),b'calibrated reader')
        with patch.object(self.job,'key','foreign'),self.assertRaises(ValueError):self.job.teach()
        with patch.object(self.job,'family','people'),self.assertRaises(ValueError):self.job.teach()
        Path('binding.json').write_bytes(b'other character')
        with self.assertRaises(ValueError):self.job.teach()
        checkpoint.write(Path('binding.json'),{'test':'stable'})
        model.write_bytes(b'damaged reader')
        with self.assertRaises(ValueError):self.job.teach()

    def test_interrupted_subprocess_is_not_an_artistic_failure(self):
        for status in (130,137,143):
            with self.assertRaises(InterruptedError):
                produce.run(sys.executable,"-c",f"raise SystemExit({status})")
        with self.assertRaises(subprocess.CalledProcessError):produce.run(sys.executable,"-c","raise SystemExit(1)")

    def test_resume_sculpt_reuses_original_seed(self):
        self.job.kind="radial"
        self.job.name="Wren"
        self.job.gpu=Mock()
        self.job.update=Mock()
        home=Path.cwd()
        old=home/"demoBuild/sabin-assets/123456789abcdef0"
        old.mkdir(parents=True)
        receipt={"seed":604,"name":self.job.key,"concept":{"choice":1},"id":old.name}
        checkpoint.write(Path("build-0.json"),receipt)
        for name in ("Concepts/1.png","Concepts/1.txt","Skill/worker.py","understory/sculpt.py"):
            target=home/name
            target.parent.mkdir(exist_ok=True)
            target.write_text("fixture")
        with patch.multiple(produce,HOME=home,ROOT=home,run=Mock(),validate_sculpt=Mock(return_value=[])),patch.object(produce.process,"CAP",home):
            folder,_=self.job.sculpt(1,604,0)
            self.assertNotEqual(folder,old)
            self.assertTrue(old.is_dir())
            resumed=json.loads((folder/"job.json").read_bytes())
            for prop in ("seed","name","concept"):self.assertEqual(resumed[prop],receipt[prop])
            self.assertEqual(json.loads(next(Path().glob("interrupted-*.json")).read_text()),receipt)

    def test_completed_sculpt_recheck_binds_the_original_drawing(self):
        home=Path.cwd()
        old=home/'demoBuild/sabin-assets/123456789abcdef0'
        (old/'result').mkdir(parents=True)
        checkpoint.write(old/'result/files.json',{})
        ref=Path('Concepts/1.png')
        ref.parent.mkdir()
        ref.write_bytes(b'blue wren')
        ref.with_suffix('.txt').write_bytes(b'blue feather')
        inputs={'source.png':produce.sha(ref),'prompt.txt':produce.sha(ref.with_suffix('.txt'))}
        policy=dict(seed=604,name=self.job.key,concept=dict(choice=1),id=old.name,
                    action='prop',inputs=inputs)
        checkpoint.write(Path('build-0.json'),policy)
        checkpoint.write(old/'job.json',policy)
        validate=Mock(return_value=['wren.glb'])
        with patch.multiple(produce,HOME=home,validate_sculpt=validate):
            self.assertEqual(self.job.sculpt(1,604,0),(old,['wren.glb']))
            for key,value in [('seed',22),('name','other'),('id','../other'),('concept',dict(choice=2))]:
                checkpoint.write(Path('build-0.json'),{**policy,key:value})
                with self.assertRaises(produce.Problem):self.job.sculpt(1,604,0)
            checkpoint.write(Path('build-0.json'),policy)
            checkpoint.write(old/'job.json',dict(policy,seed=500))
            with self.assertRaises(produce.Problem):self.job.sculpt(1,604,0)
            checkpoint.write(old/'job.json',policy)
            for file in (ref,ref.with_suffix('.txt')):
                image=file.read_bytes()
                file.write_bytes(b'changed')
                with self.assertRaises(produce.Problem):self.job.sculpt(1,604,0)
                file.write_bytes(image)
        validate.assert_called_once_with(old,self.job.key)


if __name__=="__main__":unittest.main()
