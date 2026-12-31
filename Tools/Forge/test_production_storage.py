"""No model loading, payment calls or queue access."""
from contextlib import chdir
import fcntl
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

import produce


class ReserveTest(unittest.TestCase):
    def setUp(self):
        self.enterContext(chdir(self.enterContext(tempfile.TemporaryDirectory())))
        self.enterContext(patch.dict(os.environ, NIGHT_FREE_WORKER='1', NIGHT_RAPID='0', NIGHT_CPU_FINISH='1'))
        self.enterContext(patch.dict(produce.ENV, CUDA_VISIBLE_DEVICES='test'))
        self.enterContext(patch.object(produce.courier, 'WORK', Path.cwd()))
        self.space = self.enterContext(patch.object(produce.shutil, "disk_usage"))
        self.space.return_value.free = 28 << 30
        self.job = produce.Production(dict(id="blue", rig="auto", prompt="blue wren"))
        self.job.update = Mock()
        self.job.design = Mock()
        self.job.finish = Mock()
        self.job.fit_before_cameras = Mock(return_value=[])
        self.job.teach = Mock()
        self.job.film = Mock()
        self.resume = self.enterContext(patch.object(produce.checkpoint, "complete", return_value=True))
        self.publish = produce.checkpoint.remember
        self.mark = self.enterContext(patch.object(produce.checkpoint, "remember"))
        Path('fitting.pnf').write_bytes(b'fitted')

    def available(self, name):
        with Path(name).open("a") as file:
            try:
                fcntl.flock(file, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                return False
            return True

    def test_fit_receipt_is_bound_to_the_original_camera_slate_and_weights(self):
        self.job.bind.mkdir(parents=True)
        marker = Path("motion-complete.json")
        anchors = self.job.bind / "anchors.npz"
        surface = self.job.bind / "surface.npz"
        rig = self.job.bind / "rig.json"
        for path in (anchors, surface, rig, marker):
            path.write_bytes(b"original")
        self.assertFalse(produce.checkpoint.surface_ready(self.job))
        approved=produce.checkpoint.surface_signature(self.job)
        with self.assertRaisesRegex(ValueError, "approved swing"):
            produce.checkpoint.remember_surface(self.job,dict(approved,surface="unapproved"))
        self.assertFalse(produce.checkpoint.surface_ready(self.job))
        with patch.object(produce.checkpoint.os,"fsync",side_effect=OSError("disk full")):
            with self.assertRaises(OSError):
                produce.checkpoint.remember_surface(self.job,approved)
        self.assertFalse(produce.checkpoint.surface_ready(self.job))
        produce.checkpoint.remember_surface(self.job,approved)
        self.assertTrue(produce.checkpoint.surface_ready(self.job))
        for path in (anchors, surface, rig, marker):
            path.write_bytes(b"replaced")
            with self.assertRaisesRegex(ValueError, "Surface"):
                produce.checkpoint.surface_ready(self.job)
            path.write_bytes(b"original")
        with patch.object(produce.checkpoint, "signature", return_value=dict(slate=2)):
            self.publish(self.job)
        self.assertFalse(produce.checkpoint.surface_ready(self.job))

    def test_interruption_during_recut_never_reuses_partial_clips_for_stretch(self):
        job = self.job
        job.finish = produce.Production.finish.__get__(job)
        job.bind.mkdir(parents=True)
        (job.bind / "rig.json").write_text("{}")
        Path("motion-complete.json").write_text("{}")
        commands = []
        def interrupt(python, script, *args, **kwargs):
            commands.append(script.name)
            if script.name=="stretch.py":
                (job.bind / "surface.npz").write_bytes(b"final")
                (job.bind / "anchors.npz").write_bytes(b"fixed")
            if script.name=="stream_solve.py":
                raise InterruptedError("Stopped during recut")
        with patch.object(produce, "run", side_effect=interrupt), patch(
                "hammer_review.selected",side_effect=lambda key,private=False:(
                    b"",dict(surface=produce.sha(job.bind/"surface.npz")))):
            for _ in range(2):
                with self.assertRaises(InterruptedError):
                    job.run()
        self.assertEqual(commands, ["stretch.py", "hammer_review.py", "stream_solve.py",
                                    "hammer_review.py", "stream_solve.py"])

    def test_repaired_forearm_must_be_validated_before_recut(self):
        job=self.job
        job.finish=produce.Production.finish.__get__(job)
        job.bind.mkdir(parents=True)
        (job.bind/"rig.json").write_text("{}")
        Path("motion-complete.json").write_text("{}")
        anchors=job.bind/"anchors.npz"
        surface=job.bind/"surface.npz"
        commands=[]
        steps=iter(("killed","rejected","mismatch","fitted","fitted","tamper"))
        def process(python,script,*args,**kwargs):
            commands.append(script.name)
            if script.name=="stretch.py":
                anchors.write_bytes(b"original")
                surface.write_bytes(b"rounded")
            if script.name=="hammer_review.py":
                step=next(steps)
                surface.write_bytes(b"protected")
                if step=="killed":
                    raise InterruptedError("Stopped in the guard")
                if step=="rejected":
                    raise ValueError("Failed swing review")
                if step=="mismatch":
                    anchors.write_bytes(b"other actor")
                if step=="tamper":
                    surface.write_bytes(b"different surface")
            if script.name=="stream_solve.py":
                self.assertTrue(produce.checkpoint.surface_ready(job))
                self.assertEqual(surface.read_bytes(),b"protected")
                raise InterruptedError("Stopped during recut")
        with patch.object(produce,"run",side_effect=process),patch(
                "hammer_review.selected",side_effect=lambda key,private=False:(
                    b"",dict(surface=produce.sha(surface)))):
            for error in (InterruptedError,ValueError,ValueError):
                with self.assertRaises(error):
                    job.run()
                self.assertFalse(produce.checkpoint.surface_ready(job))
                self.assertNotIn("stream_solve.py",commands)
            for _ in range(2):
                with self.assertRaisesRegex(InterruptedError,"during recut"):
                    job.run()
            with self.assertRaisesRegex(ValueError,"Surface"):
                job.run()
            self.assertEqual(commands.count("stretch.py"),4)
            self.assertEqual(commands.count("stream_solve.py"),2)

    def test_worker_after_wait_remains_resumable(self):
        for lane in ("free", "rapid"):
            with self.subTest(lane=lane):
                self.space.return_value.free = (22 << 30) - 1
                with patch.dict(os.environ, NIGHT_RAPID=str(int(lane == "rapid")),
                                NIGHT_FREE_WORKER=str(int(lane == "free"))):
                    with self.assertRaises(InterruptedError):
                        self.job.run()
                    self.assertTrue(self.available("production.lock"))
                    self.assertFalse(Path("rapid.lock").exists())
                    self.job.update.assert_called_with("queue","Preparing the rapid studio" if lane=="rapid" else "Waiting for Sabin",.001)
                    self.job.design.assert_not_called()
                    self.job.finish.assert_not_called()

    def test_roles_are_exclusive(self):
        with patch.dict(os.environ,NIGHT_RAPID="1",NIGHT_FREE_WORKER="1"):
            with self.assertRaisesRegex(RuntimeError,"Incompatible studio roles"):
                self.job.run()
        self.job.design.assert_not_called()

    def test_operator_keeps_disk_warning(self):
        self.space.return_value.free = 21 << 30
        with patch.dict(os.environ, NIGHT_FREE_WORKER='0'):
            with self.assertRaises(produce.Problem):
                self.job.run()

    def test_shared_host_draws_before_interrupting_gpu(self):
        self.resume.return_value=False
        def draw():
            self.assertTrue(self.available("production.lock"))
            self.assertFalse(Path("rapid.lock").exists())
        def film(*args):
            self.assertFalse(self.available("production.lock"))
            self.assertFalse(self.available("rapid.lock"))
        self.job.design.side_effect=draw
        self.job.film.side_effect=film
        with patch.dict(os.environ,NIGHT_RAPID='1',NIGHT_FREE_WORKER='0',NIGHT_SHARED_GPU='1'):
            self.job.run()
        self.job.design.assert_called_once()
        self.assertTrue(self.available("rapid.lock"))

    def test_locks_on_fresh_export(self):
        self.resume.return_value = False
        def recording(*args):
            self.assertFalse(self.available("production.lock"))
            self.assertFalse(Path("rapid.lock").exists())
            self.assertEqual(produce.ENV['CUDA_VISIBLE_DEVICES'], 'test')
        def finish():
            self.mark.assert_called_once_with(self.job)
            self.assertTrue(self.available("production.lock"))
            self.assertFalse(Path("rapid.lock").exists())
            self.assertFalse(self.available("run.lock"))
            self.assertEqual(os.environ["CUDA_VISIBLE_DEVICES"], "-1")
            self.assertEqual(produce.ENV["CUDA_VISIBLE_DEVICES"], "-1")
        self.job.film.side_effect = recording
        self.mark.side_effect = recording
        self.job.finish.side_effect = finish
        with patch.dict(os.environ, NIGHT_RAPID='1', NIGHT_FREE_WORKER='0'), Path("run.lock").open("a") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            self.job.run()
            self.job.film.assert_called_once()
            self.job.finish.assert_called_once()
        self.assertEqual(produce.ENV['CUDA_VISIBLE_DEVICES'], 'test')

    def test_resumed_export_keeps_review_gates_and_releases_on_error(self):
        def reject():
            self.assertTrue(self.available("production.lock"))
            self.assertEqual(produce.ENV["CUDA_VISIBLE_DEVICES"], "-1")
            raise produce.Problem("Synthetic quality failure")
        self.job.finish.side_effect = reject
        with self.assertRaises(produce.Problem):
            self.job.run()
        self.job.film.assert_not_called()
        self.assertEqual(produce.ENV["CUDA_VISIBLE_DEVICES"], "test")

    def test_private_runner_retains_existing_guard(self):
        self.job.finish.side_effect = lambda: self.assertFalse(self.available("production.lock"))
        with patch.dict(os.environ, NIGHT_CPU_FINISH='0'):
            self.job.run()
        self.job.finish.assert_called_once()

    def test_open_camera_prevents_early_release(self):
        self.job.camera = object()
        with self.assertRaises(RuntimeError):
            self.job.run()
        self.job.finish.assert_not_called()


if __name__ == "__main__":
    unittest.main()
