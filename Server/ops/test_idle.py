"""Service-only releases stop on live relay traffic and keep the old symlink."""
import io
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch

import idle
import deploy


class Usage(unittest.TestCase):
    def test_observe_connections(self):
        row="0      0    127.0.0.1:17490   127.0.0.1:35550\n    rcv bytes_received:1024 segs_out:2\n"
        with patch.object(idle.subprocess,'check_output') as read:
            for text,expected in [('',0),(row,1024),(row+row,None),('unexpected',None)]:
                read.return_value=text
                self.assertEqual(idle.activity(),expected)

    def test_reject_active_or_unverified(self):
        with patch.object(idle.time,'sleep'),patch.object(idle,'activity') as count,patch.object(idle,'loopback') as ping:
            for values,live,expect in [([None],True,False),([71,84],True,False),
                                        ([0,0],False,False),([1,1,1],True,False),
                                        ([12,12,None],True,False),([0,0,20,39],True,False),
                                        ([0,0,20,20],True,True),([22,22,25,25],True,True)]:
                count.side_effect=values
                ping.return_value=live
                self.assertEqual(idle.quiet(),expect)
            count.side_effect=[None]*3
            with self.assertRaises(RuntimeError):idle.require_quiet()

    def test_service_only_package(self):
        with tempfile.TemporaryDirectory() as scratch,patch.object(deploy,'OPS',Path(scratch)),patch.object(deploy,'settings') as settings:
            (Path(scratch)/'promptknight').write_bytes(b'placeholder')
            buf=deploy.pack('service')
            with tarfile.open(fileobj=io.BytesIO(buf),mode='r:gz') as bundle:
                self.assertEqual(set(bundle.getnames()),{'promptknight','idle.py','install.py'})
            settings.assert_not_called()

    def test_busy_health_and_rollback(self):
        # Run the shipped symlink operation on an isolated fixture.
        source=(Path(__file__).with_name('install.py')).read_text()
        start=source.index('if mode=="service":')
        end=source.index('\nrelease.mkdir()',start)
        helpers=source[source.index('def switch'):source.index('def caddy')]
        for busy,bad in [(True,False),(False,True),(False,False)]:
            with tempfile.TemporaryDirectory() as tmp:
                base=Path(tmp).resolve()
                previous=base/'releases'/'old'
                previous.mkdir(parents=True)
                (previous/'promptknight').touch()
                (base/'current').symlink_to(previous)
                (base/'site').mkdir()
                (base/'site/index.html').touch()
                commands=[]
                def run(*args):
                    commands.append(args)
                    if busy:raise RuntimeError('busy')
                def install(_,dst,perms):dst.write_bytes(b'hello')
                def healthy():return not bad or (base/'current').resolve()==previous
                values=dict(run=run,healthy=healthy,install=install,base=base,
                    sys=sys,inbox=base,mode='service',releases=previous.parent,tag='fixture',
                    release=previous.parent/'new')
                with self.assertRaises(RuntimeError if (busy or bad) else SystemExit):
                    exec(helpers+source[start:end],values)
                self.assertEqual((base/'current').resolve(),previous if (busy or bad) else previous.parent/'new')
                self.assertEqual(len(commands),1 if busy else 3 if bad else 2)
                self.assertTrue((previous/'promptknight').exists())


if __name__=='__main__':unittest.main()
