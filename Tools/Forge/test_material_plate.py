"""Unit tests for the optional TRELLIS.2 material sidecar. CPU only."""
from pathlib import Path
from types import SimpleNamespace
import tempfile, unittest
import numpy as np
import material_plate as plate

class Buffer:
    def __init__(self,data):self.data=data
    def detach(self):return self
    def cpu(self):return self
    def float(self):return self
    def numpy(self):return self.data


class Tests(unittest.TestCase):
    def setUp(self):
        t=tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.path=Path(t.name)
        self.master=self.path/'original.pt'
        self.master.write_bytes(b'master')
        self.photo=self.path/'source.png'
        self.photo.write_bytes(b'concept')
        self.fields=self.master.with_suffix('.pbr.npz')
        self.layout=dict(base_color=slice(0,3),metallic=slice(3,4),roughness=slice(4,5),alpha=slice(5,6))
        n=196608+7
        rng=np.random.default_rng(452)
        self.attrs=rng.uniform(-.012,1.13,(n,6)).astype('f')
        self.xyz=rng.integers(0,1536,(n,3),dtype='i')
        self.mesh=SimpleNamespace(layout=self.layout,origin=np.array([-.5]*3),voxel_size=1/1536,
                               attrs=Buffer(self.attrs),coords=Buffer(self.xyz))

    def test_field(self):
        plate.capture(self.mesh,self.master,self.photo)
        self.assertEqual(plate.lookup(self.master,self.photo),self.fields)
        with np.load(self.fields,allow_pickle=False) as v:
            self.assertEqual(float(v['voxel']),self.mesh.voxel_size)
            np.testing.assert_array_equal(v['coords'],self.xyz)
            # Old replay quantization and material channel order, bit for bit.
            expected=np.column_stack([self.attrs[:,self.layout[k]] for k in ('base_color','roughness','metallic','alpha')])
            np.testing.assert_array_equal(v['values'],np.clip(np.rint(expected*255.),0.,255.).astype('u1'))
        for p in (self.master,self.photo,self.fields,self.fields.with_suffix('.json')):
            with self.subTest(path=p):
                content=p.read_bytes()
                p.write_bytes(content[:-1]+bytes([content[-1]^1]))
                self.assertIsNone(plate.lookup(self.master,self.photo))
                p.write_bytes(content)
                self.assertEqual(plate.lookup(self.master,self.photo),self.fields)

    def test_unusable(self):
        self.xyz[-1,0]=-1
        self.assertRaises(ValueError,plate.store,self.mesh,self.master,self.photo,self.fields,np.zeros(5))
        self.assertIsNone(plate.lookup(self.master,self.photo))
        self.assertFalse(self.fields.exists())

    def test_staging(self):
        root=Path(__file__).resolve().parents[2]
        worker=root/'Skill/worker.py'
        if not worker.is_file():worker=Path.home()/'.codex/skills/sabin-assets/scripts/worker.py'
        original=worker.read_bytes()
        sculpt=Path.home()/'demoBuild/petalwake-mocap/understory/sculpt.py'
        if not sculpt.is_file():
            sculpt=self.path/'sample.py'
            sculpt.write_text('def run():\n    torch.save(a,args.master/(label+".pt"))\n'
                              '    print("Source", count, "faces", mesh.voxel_size)\n    mesh.simplify(8)\n')
        old=sculpt.read_bytes()
        manifest=plate.stage(self.path,worker,sculpt)
        self.assertEqual(len(manifest),2)
        for name,digest in manifest.items():self.assertEqual(digest,plate.sha(self.path/name))
        staged=(self.path/'keep_material.py').read_text()
        self.assertLess(staged.index('capture(mesh,'),staged.index('    mesh.simplify('))
        self.assertEqual(worker.read_bytes(),original)
        self.assertEqual(sculpt.read_bytes(),old)
        self.assertEqual(plate.stage(self.path,worker,self.photo),{})


if __name__=='__main__':unittest.main()
