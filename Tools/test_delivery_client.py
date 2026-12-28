"""Exercise empty, recovered and inconsistent delivery caches without Sabin."""
import hashlib
import importlib.util
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Barrier
from unittest import TestCase,main
from unittest.mock import patch

spec=importlib.util.spec_from_file_location('test_client',Path(__file__).resolve().parents[1]/'Content/Forge/client.py')
client=importlib.util.module_from_spec(spec)
spec.loader.exec_module(client)


class ReceiptTests(TestCase):
    def setUp(self):
        temp=TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path=Path(temp.name)/('p'+'a'*32)
        self.path.mkdir()
        self.job={'id':self.path.name}
        (self.path/'request.json').write_text(json.dumps(self.job))
        self.data={'portrait':b'picture','result':b'package'}
        self.art={k:hashlib.sha256(b).hexdigest() for k,b in self.data.items()}
        self.info=dict(self.job,stage='ready',message='Done',preview=True,preview_version='two',**self.art)
        self.calls=[]
        self.wire=patch.object(client,'rpc',self.ask)
        self.wire.start()
        self.addCleanup(self.wire.stop)
        self.barrier=None

    def ask(self,job,op):
        self.assertEqual(job,self.job)
        self.calls.append(op)
        if op in ('submit','status'):return self.info
        self.assertIn(op,self.data)
        if self.barrier:self.barrier.wait(4.)
        receipt=json.loads((self.path/'status.json').read_text())
        self.assertEqual(receipt['stage'],'fetch')
        return self.data[op]

    def installed(self):
        info=json.loads((self.path/'status.json').read_text())
        self.assertEqual(info['stage'],'ready')
        for key,data in self.data.items():
            self.assertEqual((self.path/client.NAMES[key]).read_bytes(),data)
            self.assertEqual(info[key],self.art[key])
        self.assertEqual(list(self.path.glob('*.part')),[])

    def test_parallel(self):
        self.barrier=Barrier(2)
        # A stale preview marker cannot affect final model pickup.
        (self.path/'preview.version').write_bytes(b'\xff')
        client.deliver(self.path)
        self.assertCountEqual(self.calls,['submit','portrait','result'])
        self.installed()
        self.calls.clear()
        client.deliver(self.path)
        self.assertEqual(self.calls,[])

    def test_missing_files(self):
        for key in self.data:
            with self.subTest(key=key):
                client.deliver(self.path)
                (self.path/client.NAMES[key]).unlink()
                self.calls.clear()
                client.deliver(self.path)
                self.assertEqual(self.calls,['status',key])
                self.installed()

    def test_partial(self):
        client.deliver(self.path)
        for key in self.data:
            with self.subTest(key=key):
                (self.path/client.NAMES[key]).write_bytes(b'x')
                self.calls.clear()
                client.deliver(self.path)
                self.assertEqual(self.calls,['status',key])
                self.installed()

    def test_mismatch(self):
        original=self.data['portrait']
        self.data['portrait']=b'changed after publication'
        with self.assertRaises(client.BadJob):client.deliver(self.path)
        self.assertNotEqual(json.loads((self.path/'status.json').read_text())['stage'],'ready')
        self.assertFalse((self.path/'portrait.png').exists())
        self.data['portrait']=original
        client.deliver(self.path)
        self.installed()

    def test_reconnect(self):
        tries=[]
        def transfer(job,op):
            if op=='result' and not tries:
                tries.append(op)
                raise ConnectionError()
            return self.ask(job,op)
        with patch.object(client,'rpc',transfer),patch.object(client.time,'sleep') as pause:
            client.deliver(self.path)
            pause.assert_called_once_with(3)
        self.assertEqual(self.calls,['submit','portrait','status','result'])
        self.installed()

    def test_failure_skips_optional_preview(self):
        info=dict(self.info,stage='failed',message='Could not fit.')
        self.assertTrue(client.collect(self.path,self.job,info))
        self.assertEqual(self.calls,[])
        self.assertEqual(json.loads((self.path/'status.json').read_text())['stage'],'failed')

    def test_intervals(self):
        self.assertEqual([client.interval(s) for s in ['queue','draw','film','finish','export']],[18,8,8,4,1])


if __name__=='__main__':
    main()
