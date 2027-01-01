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
            count.side_effect=None
            count.return_value=None
            with patch.object(idle,'pool_quiet',return_value=False),patch.object(idle.time,'monotonic',side_effect=[0.,0.,48.,51.,52.]):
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


class Safety(unittest.TestCase):
    def run_probe(self, traffic, health=True):
        clock=[0.]
        probes=[]
        def advance(dt):clock[0]+=dt
        def loopback():
            probes.append(clock[0])
            return health
        def observed():return traffic(clock[0],len(probes))
        with patch.object(idle,'pool_quiet',return_value=False),patch.object(idle.time,'monotonic',side_effect=lambda: clock[0]), \
             patch.object(idle.time,'sleep',side_effect=advance), \
             patch.object(idle,'loopback',side_effect=loopback), \
             patch.object(idle,'activity',side_effect=observed):
            idle.require_quiet()
        return probes,clock[0]

    def test_multi_connection_probe(self):
        clock=[0.]
        probes=[]
        def advance(dt):clock[0]+=dt
        def check(flow):
            clock[0]=0.
            probes.clear()
            def counters():
                now=clock[0]
                state={'one':int(now/3.)*413+252*len(probes),'other':123}
                if flow=='relay':state['other']+=int(now/15.)
                if flow=='replaced' and probes:state['third']=state.pop('other')
                return state
            with patch.object(idle.time,'monotonic',side_effect=lambda:clock[0]),patch.object(idle.time,'sleep',side_effect=advance),patch.object(idle,'sockets',side_effect=counters),patch.object(idle,'loopback',side_effect=lambda:probes.append(clock[0]) or True):
                with patch.object(idle,'health_wave',return_value=True):
                    return idle.pool_quiet()
        self.assertFalse(check('relay'))
        self.assertFalse(check('replaced'))
        self.assertTrue(check('http'))
        self.assertGreaterEqual(probes[0],35.)
        self.assertEqual(len(probes),1)

    def test_distinct_http_channels(self):
        def check(flow):
            first={'a':1600,'b':2400,'idle':666}
            state=first.copy()
            def wave(count,pad):
                self.assertEqual(count,2)
                size=245+pad
                state['a']+=size
                state['b']+=size
                if flow=='upgrade':state['b']-=size-1
                if flow=='duplicate':
                    state['b']-=size
                    state['a']+=size
                if flow=='new':state['new']=100
                if flow=='other':state['idle']+=1
                if flow=='background' and pad>=1536:
                    state['a']+=37
                    state['b']+=37
                return flow!='unhealthy'
            def finish(dt):
                if flow=='racing':state['a']+=6
            with (patch.object(idle,'sockets',side_effect=lambda:state.copy()),
                 patch.object(idle,'health_wave',side_effect=wave),patch.object(idle.time,'sleep',side_effect=finish)):
                return idle.prove_http(first,{'a','b'})
        self.assertTrue(check('http'))
        for flow in ('upgrade','duplicate','new','other','background','unhealthy','racing'):
            self.assertFalse(check(flow),flow)

    def test_align_and_verify(self):
        probes,end=self.run_probe(lambda t,n:int((t+2.)/3.8)+100*n)
        self.assertGreaterEqual(probes[0],4.3)
        self.assertGreaterEqual(end-probes[0],1.)

    def test_refuse_active_or_ambiguous(self):
        for traffic in [lambda t,n:None,lambda t,n:100,lambda t,n:int(10*t)+100*n,
                        lambda t,n:100*n+int(t/3.)]:
            with self.assertRaisesRegex(RuntimeError,'Relay is busy'):
                self.run_probe(traffic)
        with self.assertRaisesRegex(RuntimeError,'Relay is busy'):
            self.run_probe(lambda t,n:n,health=False)


if __name__=='__main__':
    unittest.main()
