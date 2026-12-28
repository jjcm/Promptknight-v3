"""Fast studio face-pass checks. No network calls, models or player data."""
import json
import os
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import findeyes
import facemarks
import portrait_cache

class PortraitCache(unittest.TestCase):
    def setUp(self):
        cwd=Path.cwd()
        self.tmp=TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.addCleanup(os.chdir,cwd)
        os.chdir(self.tmp.name)
        self.home=Path('Expressions')/'synthetic'
        self.home.mkdir(parents=True)
        self.final=self.home/'marks.json'
        self.early=self.home/'marks.proposed'
        self.image=self.home/'acting.png'
        self.image.write_bytes(b'first photo')
        self.stamp=dict(photo=sha256(self.image.read_bytes()).hexdigest(),tips=[],mouth=[],brows=[])
        self.boxes=dict(type='human',eyes=[[1,2,3,4],[5,2,7,4]])

    def test_unchanged(self):
        self.early.write_text(json.dumps(self.stamp))
        self.assertTrue(portrait_cache.current(self.home))
        self.assertFalse(self.early.exists())
        self.assertEqual(json.loads(self.final.read_bytes()),self.stamp)
        self.assertTrue(portrait_cache.current(self.home))
        with patch.object(facemarks.brief,'ask',side_effect=AssertionError):
            facemarks.label(None,self.home)

    def test_after_repair(self):
        old=json.dumps(self.stamp)
        self.final.write_text(old)
        self.early.write_text(old)
        self.image.write_bytes(b'new photo after a face repair')
        self.assertFalse(portrait_cache.current(self.home))
        self.assertFalse(self.early.exists())
        self.assertEqual(self.final.read_text(),old)
        change=dict(self.stamp,photo=sha256(self.image.read_bytes()).hexdigest())
        self.early.write_text(json.dumps(change))
        self.assertTrue(portrait_cache.current(self.home))
        self.assertEqual(json.loads(self.final.read_bytes()),change)

    def test_damaged_receipt(self):
        for s in ('{}','{','[]',json.dumps(dict(photo=self.stamp['photo']))):
            self.early.write_text(s)
            self.assertFalse(portrait_cache.current(self.home))
            self.assertFalse(self.early.exists())

    @patch('subprocess.run',side_effect=AssertionError)
    def test_no_eyes_or_existing_socket(self,run):
        for obj in [dict(type='animal',eyes=None),dict(type='human',eyes=[]),
                    dict(self.boxes,type='robot'),dict(self.boxes,type='hidden')]:
            findeyes.preview(None,self.home,obj)
        findeyes.preview(None,Path('Restoration/Calibration'),self.boxes)
        (self.home/'socket.json').write_text('{}')
        findeyes.preview(None,self.home,self.boxes)

    def test_read_same_model_once(self):
        model=object()
        def cpu(argv,check):
            self.assertEqual(str(argv[2]),'synthetic')
            self.assertTrue(check)
            (Path(argv[-1])/'acting.png').write_bytes(self.image.read_bytes())
        def inspect(agent,temporary):
            self.assertIs(agent,model)
            self.assertEqual((temporary/'acting.png').read_bytes(),self.image.read_bytes())
            (temporary/'marks.json').write_text(json.dumps(self.stamp))
        with patch('subprocess.run',side_effect=cpu) as run,patch.object(facemarks,'label',side_effect=inspect) as label:
            findeyes.preview(model,self.home,self.boxes)
            self.assertEqual((run.call_count,label.call_count),(1,1))
        self.assertTrue(self.early.is_file())
        self.assertFalse(self.final.exists())
        self.assertFalse(list(self.home.glob('.face-*')))
        self.assertTrue(portrait_cache.current(self.home))

    def test_socket_rejected(self):
        with patch('subprocess.run'),patch.object(facemarks,'label',side_effect=AssertionError):
            findeyes.preview(None,self.home,self.boxes)
        self.assertFalse(self.early.exists())


if __name__=='__main__':
    unittest.main()
