"""No generation, downloads or writes outside a temporary tree."""
import tempfile
from pathlib import Path
import unittest
from unittest.mock import patch
import courier, produce, restage


class Restage(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root=Path(tmp.name)
        def use(mod,key,value):
            p=patch.object(mod,key,value)
            p.start()
            self.addCleanup(p.stop)
        use(produce,'ROOT',root)
        use(produce,'HOME',root)
        use(produce.process,'CAP',root)
        self.build=root/'demoBuild/sabin-assets/1111111111111111'
        self.folder=root/'jobs/sample'
        for file in [root/'Skill/worker.py',root/'understory/sculpt.py',self.build/'worker.py',
                     self.folder/'Concepts/2.png',self.folder/'Concepts/2.txt']:
            file.parent.mkdir(parents=True,exist_ok=True)
            file.write_text(file.name)
        courier.save(self.folder/'choices.json',dict(order=[2,3,1],plates={'2':{'seed':3044}}))
        self.job=dict(id=self.build.name,name='sample',action='prop',seed=3044,concept=dict(choice=2),
            inputs={'source.png':produce.sha(self.folder/'Concepts/2.png'),
                    'prompt.txt':produce.sha(self.folder/'Concepts/2.txt')},
            installed_worker=produce.sha(root/'Skill/worker.py'),
            sculpt_source=produce.sha(root/'understory/sculpt.py'),worker_sha256=produce.sha(self.build/'worker.py'))
        courier.save(self.folder/'build-0.json',self.job)
        courier.save(self.build/'job.json',self.job)

    @patch.object(produce,'validate_sculpt')
    def test_checked(self,check):
        self.assertEqual(len(restage.cached_inputs(self.folder,'sample')),3)
        check.assert_called_once_with(self.build,'sample')
        (self.folder/'Concepts/2.png').write_text('another picture')
        with self.assertRaises(ValueError):restage.cached_inputs(self.folder,'sample')
        check.assert_called_once()

    def test_inputs(self):
        for k,v in [('id','../another'),('name','different'),('seed',3043),('action','other')]:
            courier.save(self.folder/'build-0.json',{**self.job,k:v})
            with self.assertRaises(ValueError):restage.cached_inputs(self.folder,'sample')
        courier.save(self.folder/'build-0.json',self.job)
        (self.build/'worker.py').write_text('changed')
        with self.assertRaises(ValueError):restage.cached_inputs(self.folder,'sample')

    def test_receipt_required(self):
        with self.assertRaises(FileNotFoundError):restage.cached_inputs(self.folder,'sample')

if __name__=='__main__':unittest.main()
