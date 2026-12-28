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
    def setUp(self):
        self.enterContext(chdir(self.enterContext(tempfile.TemporaryDirectory())))
        self.enterContext(redirect_stdout(io.StringIO()))
        self.request={"id":"example","rig":"auto","prompt":"blue wren"}
        self.job=produce.Production(self.request)
        self.job.kind="biped"
        self.job.bind.mkdir(parents=True)
        for item in ("spec.json","binding.json","tracking.json","session.list",self.job.bind/"rig.json"):
            checkpoint.write(Path(item),{"test":"stable"})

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


if __name__=="__main__":unittest.main()
