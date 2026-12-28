"""Model sharing with no GPU, torch or network needed."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from reader_pool import CORE, sha, run


class StarterTests(unittest.TestCase):
    def setUp(self):
        tmp=TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.rev='trellis03'
        self.training=self.root/'practice'/self.rev/'Readers'
        self.training.mkdir(parents=True)
        models={}
        for family in CORE:
            source=self.training/(family+'.pt')
            source.write_bytes((family+'.fitted').encode())
            models[family]=dict(actors=[dict(actor='sol')],sha256=sha(source),generator='TRELLIS.2')
        self.lineage=json.dumps(dict(models=models,revision=self.rev))
        (self.training/'lineage.json').write_text(self.lineage)
        self.a=self.release('1')
        self.b=self.release('2')
        self.c=self.release('3')

    def release(self,hexchar):
        root=self.root/('forge-'+hexchar*20+'-'+self.rev)
        (root/'Readers').mkdir(parents=True)
        return root

    def legacy(self,stage):
        for f in self.training.iterdir():(stage/'Readers'/f.name).write_bytes(f.read_bytes())

    def test_shared_stages(self):
        a=run(self.root,self.rev,self.a.name)
        b=run(self.root,self.rev,self.b.name)
        self.assertEqual(a['copied_bytes'],sum(f.stat().st_size for f in self.training.glob('*.pt')))
        self.assertEqual(b['copied_bytes'],0)
        for src in self.training.glob('*.pt'):
            f=self.a/'Readers'/src.name
            self.assertFalse(src.samefile(f))
            self.assertTrue(f.samefile(self.b/'Readers'/src.name))
            self.assertEqual(0,f.stat().st_mode&0o222)
            src.write_bytes(b'changed during a later training job')
            self.assertNotEqual(src.read_bytes(),f.read_bytes())
        with self.assertRaises(ValueError):run(self.root,self.rev,self.c.name)

    def test_read_only_audit_and_skip(self):
        for d in self.a,self.b,self.c:self.legacy(d)
        (self.root/'forge').symlink_to(self.a)
        before={f:f.stat().st_ino for f in self.root.glob('forge-*/Readers/*')}
        survey=run(self.root,self.rev)
        self.assertFalse((self.root/'.reader-pool').exists())
        self.assertEqual(survey['identical_copies'],2*len(CORE))
        self.assertEqual(before,{f:f.stat().st_ino for f in before})
        with (self.b/'Readers'/'people.pt').open('rb') as old:
            action=run(self.root,self.rev,share=True,skip=[self.c.name])
            self.assertEqual((self.b/'Readers'/'people.pt').read_bytes(),old.read())
        self.assertEqual(action['new_links'],len(CORE))
        for path,ino in before.items():
            replaced=self.b in path.parents and path.suffix=='.pt'
            self.assertEqual(path.stat().st_ino!=ino,replaced)
        self.assertEqual(run(self.root,self.rev,share=True)['new_links'],len(CORE))
        self.assertEqual(run(self.root,self.rev,share=True)['new_links'],0)

    def test_refuse_symlinks_changed_archives_and_damaged_cache(self):
        self.legacy(self.a)
        bad=self.a/'Readers'/'wings.pt'
        bad.write_bytes(b'different')
        with self.assertRaises(ValueError):run(self.root,self.rev,share=True)
        self.assertEqual(bad.read_bytes(),b'different')
        bad.unlink()
        bad.symlink_to(self.training/'wings.pt')
        with self.assertRaises(ValueError):run(self.root,self.rev,share=True)
        self.assertTrue(bad.is_symlink())
        # Simulate a separate corrupted cache entry without changing a hardlink.
        model=next((self.root/'.reader-pool').glob('*.pt'))
        model.unlink()
        model.write_bytes(b'corrupt')
        model.chmod(0o444)
        with self.assertRaises(ValueError):run(self.root,self.rev,self.b.name)
        self.assertFalse(list((self.b/'Readers').glob('*.pt')))

    def test_reject_invalid_source(self):
        for stage in ('../test','forge-'+'a'*20+'-trellis04'):
            with self.assertRaises(ValueError):run(self.root,self.rev,stage)
        for change in ('sol_meshy',''):
            p=self.training/'lineage.json'
            p.write_text(self.lineage.replace('"sol"',json.dumps(change)) if change else self.lineage.replace('TRELLIS.2','other'))
            with self.assertRaises(ValueError):run(self.root,self.rev,self.a.name)


if __name__=='__main__':unittest.main()
