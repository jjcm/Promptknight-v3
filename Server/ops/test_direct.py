"""Isolated promotion of signed direct steps without network access."""
import json
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import direct
import publish


class Direct(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base=Path(tmp.name)
        self.output=self.base/'archives'
        self.output.mkdir()
        self.enterContext(patch.object(publish,'run',self.local))
        self.enterContext(patch.object(publish,'OUTPUT',self.output))

    def local(self,command,*,input):
        args=shlex.split(command)
        self.assertEqual(args[:-1],['sudo','-nu','promptknight','/usr/bin/python3','-I','-c'])
        script=args[-1].replace('/var/lib/promptknight',str(self.base))
        subprocess.run([sys.executable,'-I','-c',script],input=input,check=True,capture_output=True)

    def test_chain_and_recovery(self):
        for platform in ('linux','mac','windows'):
            v=['0.7.0','0.7.1','0.7.2']
            def record(i,j):
                info={'format':'PromptKnight/delta-1','platform':platform,'from':v[i],'to':v[j],
                      'sha256':str(i+j)*64,'base':str(i)*64,'target':str(j)*64,
                      'installed':5000,'bytes':120,'notarized':platform=='mac'}
                return dict(release=info,signature='Z'*86+'==')
            current=dict(bytes=3000,version=v[2],sha256='f'*64)
            if platform=='mac':current['notarized']=True
            where=self.base/('release.json' if platform=='mac' else 'release-'+platform+'.json')
            where.write_text(json.dumps(current))
            for i in (0,1):
                data=json.dumps(record(i,i+1))
                (self.base/f'delta-{platform}-{v[i]}.json').write_text(data)
                (self.output/f'PromptKnight-{platform}-{v[i]}-to-{v[i+1]}.pkd.json').write_text(data)
            history=direct.records(platform,v)
            index=record(0,2)
            target=self.base/f'direct-{platform}-0.7.0-to-0.7.2.json'
            for change in ({'base':'2'*64},{'target':'0'*64},{'installed':1},{'bytes':240},{'from':'0.6.0'},
                           {'to':'0.8.0'},{'notarized':platform!='mac'}):
                broken=dict(index,release={**index['release'],**change})
                with self.assertRaises(subprocess.CalledProcessError):direct.promote(broken,history,current)
                self.assertFalse(target.exists())
            with self.assertRaises(subprocess.CalledProcessError):
                direct.promote(index,history,dict(current,version=v[1]))
            with self.assertRaises(subprocess.CalledProcessError):
                direct.promote(index,list(reversed(history)),current)
            for _ in range(2):direct.promote(index,history,current)
            self.assertEqual(json.loads(target.read_bytes()),index)
            changed=dict(index,release=dict(index['release'],sha256='8'*64))
            with self.assertRaises(subprocess.CalledProcessError):direct.promote(changed,history,current)
            for i in (0,1):
                self.assertEqual(json.loads((self.base/f'delta-{platform}-{v[i]}.json').read_bytes()),history[i])
            self.assertEqual(json.loads(target.read_bytes()),index)

    def test_eight_steps_and_limit(self):
        platform='linux'
        versions=[f"0.7.{n}" for n in range(10)]
        release=dict(bytes=3000,version=versions[8],sha256='f'*64)
        (self.base/'release-linux.json').write_text(json.dumps(release))
        def record(i,j):
            details=dict(platform=platform,format="PromptKnight/delta-1",base=f"{i:064x}",
                         target=f"{j:064x}",installed=801,notarized=False,
                         sha256=f"{32*i+j:064x}",**{"from":versions[i],"to":versions[j],"bytes":100})
            return dict(release=details,signature='Z'*86+'==')
        for i in range(8):
            data=json.dumps(record(i,i+1))
            (self.base/f'delta-linux-{versions[i]}.json').write_text(data)
            (self.output/f'PromptKnight-linux-{versions[i]}-to-{versions[i+1]}.pkd.json').write_text(data)
        history=direct.records(platform,versions[:9])
        direct.promote(record(0,8),history,release)
        self.assertEqual(json.loads((self.base/'direct-linux-0.7.0-to-0.7.8.json').read_bytes()),record(0,8))
        with self.assertRaises(ValueError):direct.records(platform,versions)

    def test_invalid_routes(self):
        for args in [('mac',['0.7.0','0.7.2']),('linux',['0.7.0','0.7.0','0.7.3']),
                     ('mac',['0.7.1','0.7.0','0.7.2']),('linux',['../u','0.7.1','0.7.4']),
                     ('mac',['0.7.0']*6),('other',['0.7.0','0.7.1','0.7.2'])]:
            with self.assertRaises((ValueError,RuntimeError,SystemExit)):direct.records(*args)


if __name__=='__main__':unittest.main()
