"""Private studio preemption. All locks and children are disposable test fixtures."""
from contextlib import chdir
import fcntl
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import Mock,patch

sys.path.insert(0,str(Path(__file__).resolve().parent))
import priority
import study


class Preemption(unittest.TestCase):
    def setUp(self):
        work=tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root=Path(work.name).resolve()
        self.enterContext(chdir(self.root))
        self.owners=self.root/'fake_jobs'
        (self.owners/'p001').mkdir(parents=True)
        self.claim=self.enterContext((self.owners/'p001/run.lock').open('a'))
        self.waiting=lambda:study.reserve(self.owners)
        self.masters=self.root/'masters'
        self.masters.mkdir()
        self.produce=SimpleNamespace(ENV=os.environ.copy(),run=Mock(),read=lambda p:json.loads(p.read_bytes()))
        self.job=SimpleNamespace(gpu=Mock(),key='study',yield_priority=Mock(),camera_pool=None)
        self.gate=lambda:priority.command_gate(self.produce,self.job,self.masters,self.waiting)

    def test_root_sketch_still_runs_in_a_private_copy(self):
        Path('request.json').write_text('{"id":"study"}')
        Path('spec.json').write_text('{"rig":"biped"}')

        def draw(cmd,waiting,*,cwd,**options):
            self.assertEqual(cwd.parent,self.root)
            self.assertNotEqual(cwd,self.root)
            for name in ('request.json','spec.json'):
                self.assertEqual((cwd/name).read_bytes(),Path(name).read_bytes())
            self.assertFalse((cwd/'reference.jpg').exists())
            (cwd/'choices.json').write_text('{"order":[1]}')
            return True

        with self.gate(),patch.object(priority,'attempt',side_effect=draw) as sketch:
            for folder in (None,Path('.')):
                self.produce.run('python','-u','artist.py',cwd=folder)
                self.assertEqual(json.loads(Path('choices.json').read_bytes()),{'order':[1]})
            for folder in (Path('Repair/other'),Path('..'),self.root):
                with self.assertRaisesRegex(ValueError,'isolated'):
                    self.produce.run('python','-u','artist.py',cwd=folder)
            for name in ('missing','spec.json'):
                ref=Path('reference.jpg')
                ref.symlink_to(name)
                with self.assertRaisesRegex(ValueError,'isolated'):
                    self.produce.run('python','-u','artist.py',cwd=Path('.'))
                ref.unlink()
            self.assertEqual(sketch.call_count,2)

    def test_handoff(self):
        guard=self.enterContext((self.owners/'production.lock').open('a'))
        fcntl.flock(guard,fcntl.LOCK_EX)
        code="""
from pathlib import Path
import time,signal
signal.signal(signal.SIGTERM,signal.SIG_IGN)
Path('ready').touch()
time.sleep(20)
Path('leaked').touch()
"""
        def claimant():
            if Path('ready').exists() and not self.waiting():
                self.start=time.monotonic()
                fcntl.flock(self.claim,fcntl.LOCK_EX)
            return self.waiting()
        ok=priority.attempt([sys.executable,'-I','-B','-c',code],claimant,env=self.produce.ENV)
        self.assertFalse(ok)
        fcntl.flock(guard,fcntl.LOCK_UN)
        with (self.owners/'production.lock').open('a') as player:
            fcntl.flock(player,fcntl.LOCK_EX|fcntl.LOCK_NB)
        elapsed=time.monotonic()-self.start
        print('Claim observed to handoff including SIGTERM-resistant child:',round(elapsed,3),'seconds')
        self.assertLess(elapsed,3)
        self.assertFalse(Path('leaked').exists())

    def test_bad_command_is_never_a_replay(self):
        with self.assertRaises(subprocess.CalledProcessError) as failure:
            priority.attempt([sys.executable,'-I','-c','raise SystemExit(47)'],self.waiting,env=self.produce.ENV)
        self.assertEqual(failure.exception.returncode,47)

    def test_journal_for_supported_private_reader_only(self):
        script=self.root/'adapt.py'
        script.touch()
        with self.gate(),patch.object(priority,'attempt',return_value=True) as call:
            self.produce.run(sys.executable,script)
            self.assertNotIn('--checkpoint',call.call_args.args[0])
            script.with_name('reader_resume.py').touch()
            self.produce.run(sys.executable,script)
            self.assertEqual(call.call_args.args[0].count('--checkpoint'),1)
            self.produce.run(sys.executable,script,'--checkpoint')
            self.assertEqual(call.call_args.args[0].count('--checkpoint'),1)
            self.produce.run(sys.executable,'-m','mocap.train')
            self.assertNotIn('--checkpoint',call.call_args.args[0])

    def test_replay_real_reader_process(self):
        baseline=self.produce.run
        Path('adapt.py').write_text("""
from pathlib import Path
import time
if not Path('began').exists():
    Path('began').touch()
    time.sleep(30)
else:
    Path('second').touch()
""")
        def waiting():
            if Path('began').exists() and not Path('cleared').exists():
                fcntl.flock(self.claim,fcntl.LOCK_EX)
            return study.reserve(self.owners)
        def pause():
            if study.reserve(self.owners):
                fcntl.flock(self.claim,fcntl.LOCK_UN)
                Path('cleared').touch()
        self.waiting=waiting
        self.job.yield_priority=pause
        with self.gate():
            self.produce.run(sys.executable,'-I','-B',Path('adapt.py'))
        self.assertTrue(Path('second').is_file())
        self.job.gpu.assert_called_once_with(41400)
        self.assertIs(self.produce.run,baseline)

    def test_failed_sketch_never_supplies_next_sketch(self):
        Path('request.json').write_text('original')
        outputs=iter([False,True])
        def draw(*_,cwd,**kwargs):
            self.assertEqual((cwd/'request.json').read_text(),'original')
            self.assertFalse((cwd/'Concepts').exists())
            valid=next(outputs)
            (cwd/'Concepts').mkdir()
            (cwd/'Concepts/3.png').write_text('final' if valid else 'partial')
            (cwd/'choices.json').write_text('done' if valid else 'bad')
            return valid
        with patch.object(priority,'attempt',side_effect=draw),self.gate():
            self.produce.run(sys.executable,'artist.py')
        self.assertEqual(Path('choices.json').read_text(),'done')
        self.assertEqual(Path('Concepts/3.png').read_text(),'final')

    def test_sculpt_keeps_its_private_master_and_requires_a_clean_retry(self):
        folder=self.root/'demoBuild/sabin-assets/phase1'
        folder.mkdir(parents=True)
        info=dict(id=folder.name,name='other',action='prop')
        with patch.object(Path,'home',return_value=self.root),self.gate(),patch.object(priority,'attempt',return_value=False):
            (folder/'job.json').write_text(json.dumps(info))
            with self.assertRaises(ValueError):
                self.produce.run(sys.executable,'worker.py','run',cwd=folder)
            self.assertFalse((folder/'Master').exists())
            info['name']=self.job.key
            (folder/'job.json').write_text(json.dumps(info))
            with self.assertRaises(priority.InterruptedSculpt):
                self.produce.run(sys.executable,'worker.py','run',cwd=folder)
            self.assertEqual((folder/'Master').resolve(),self.masters/folder.name)
            with self.assertRaises(FileExistsError):
                self.produce.run(sys.executable,'worker.py','run',cwd=folder)

    def test_private_camera_only_reshoots_missing_takes(self):
        self.job.camera=Mock()
        self.job.camera.live.return_value=True
        Path('test.list').write_text('a/cues/one.json\na/cues/two.json\n')
        Path('a/films').mkdir(parents=True)
        Path('a/films/two.mp4').write_bytes(b'partial')
        attempts=[]
        def shoot(jobs,progress):
            attempts.append(Path(jobs).read_text().splitlines())
            if len(attempts)==1:progress()
        checker=SimpleNamespace(delivered=lambda cue:cue.stem=='one')
        with patch.dict(sys.modules,footage=checker):
            priority.camera(self.job,lambda:True,shoot,Path('test.list'),None)
            self.job.camera_pool=object()
            with self.assertRaises(ValueError):
                priority.camera(self.job,lambda:True,shoot,Path('test.list'),None)
        self.assertEqual(attempts,[['a/cues/one.json','a/cues/two.json'],['a/cues/two.json']])
        self.assertTrue(Path('a/films/two.interrupted').exists())
        self.job.camera.worker.terminate.assert_called_once()
        self.job.yield_priority.assert_called_once()

    def test_samples_retain_finished_pairs(self):
        valid=Path('00000_meta.json')
        partial=Path('00001_meta.json')
        valid.write_text('{"samples":[1]}')
        partial.write_text('{"samples":[')
        priority.incomplete_samples(Path.cwd())
        self.assertTrue(valid.exists())
        self.assertFalse(partial.exists())
        self.assertTrue(partial.with_suffix('.interrupted').exists())

    def test_commands(self):
        for executable,args,kind in [('mocap.train',(), 'reader'),('camera.py',('samples',),'samples'),
               ('artist.py',(),'concept'),('stream_solve.py',(),'solve'),
               ('renew.py',(),'contour'),('pigment.py',('extract',),'extract'),('pigment.py',('bake',),'atlas'),
               ('stream_solve.py',('--recut',),None),('blinkjudge.py',(),'face')]:
            self.assertEqual(priority.category((sys.executable,executable,*args)),kind)

    def test_atomic_material_output_finishes_once(self):
        target=Path('field.npz')
        def preempt(*args,**kwargs):
            target.write_bytes(b'committed')
            return False
        with self.gate(),patch.object(priority,'attempt',side_effect=preempt) as process:
            def extract():self.produce.run(sys.executable,'pigment.py','extract','dense','photo',target)
            extract()
            process.assert_called_once()
            self.assertEqual(target.read_bytes(),b'committed')
            with self.assertRaises(ValueError):extract()


if __name__=='__main__':unittest.main()
