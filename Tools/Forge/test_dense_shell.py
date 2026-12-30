"""Exercise the recovery at the real sculpt/rig boundary with tiny inputs."""
import contextlib
import io
import json
from pathlib import Path
from subprocess import CalledProcessError
import tempfile
import unittest
from unittest.mock import patch

import numpy as np

import dense_shell as shell
import produce


def field():
    # Opaque round body plus a detached flat support and transparent rim.
    x=np.array(np.meshgrid(range(11,53),range(11,53),range(9,56))).reshape(3,-1).T
    body=x[np.linalg.norm(x-32.,axis=1)<21]
    floor=np.array([[i,j,6] for i in range(25,40) for j in range(26,39)])
    coords=np.concatenate([body,floor,x[:3500]]).astype('u2')
    ink=np.full((len(coords),6),255,dtype='u1')
    ink[-3500:,5]=0
    return coords,ink


class ContourTests(unittest.TestCase):
    def test_material_mask(self):
        x,ink=field()
        use,r=shell.choose(x,ink,64)
        self.assertEqual(r['floor'],7)
        self.assertEqual(x[use,2].min(),12)
        self.assertEqual(ink[use,5].min(),255)
        ink[:,5]=255
        with self.assertRaises(ValueError):shell.choose(x,ink,64)
        ink[:,5]=0
        with self.assertRaises(ValueError):shell.choose(x,ink,64)

    def test_source_support(self):
        x,ink=field()
        ink[:,1]=93
        values,gap=shell.colors(x[::819].astype(float),x,ink)
        self.assertTrue(np.all(values[:,1]==93))
        self.assertEqual(gap[-1],0.)
        with self.assertRaises(ValueError):shell.colors(x[::819].astype(float)+99,x,ink)

    def test_scope(self):
        with tempfile.TemporaryDirectory() as d:
            receipt=Path(d)/'material.json'
            spec={'rig':'hover'}
            issue={'issues':['endpoint']}
            self.assertFalse(shell.eligible(spec,issue,receipt))
            for cells in (0,1,90000000,23000000):
                receipt.write_text(json.dumps(dict(cells=cells,method='source_volume')))
                self.assertEqual(shell.eligible(spec,issue,receipt),cells==23000000)
            for other in (dict(rig='radial'),dict(rig='hover',original='A glass frog')):
                self.assertFalse(shell.eligible(other,issue,receipt))
            self.assertFalse(shell.eligible(spec,{'issues':['endpoint','seams']},receipt))

    def simulate(self,rejection=None):
        with tempfile.TemporaryDirectory() as root,contextlib.chdir(root),contextlib.redirect_stdout(io.StringIO()):
            job=produce.Production(dict(id='fixture'))
            job.kind='hover'
            job.name='Trial'
            job.spec=dict(rig=job.kind)
            job.choices={'order':[1,2],'plates':{'1':dict(seed=10),'2':dict(seed=30)}}
            job.bind.mkdir(parents=True)
            Path('Master').mkdir()
            produce.save(Path('Master/fixture.pbr.json'),dict(method='source_volume',cells=24000000))
            Path('result/Bake').mkdir(parents=True)
            Path('result/Bake/fixture.glb').write_bytes(b'original')
            Path('Portraits').mkdir()
            Path('Portraits/fixture.png').write_bytes(b'portrait')
            requests=[]
            fitted=[]
            def fetch(i,seed,attempt):
                requests.append(attempt)
                return Path('.'),['Bake/fixture.glb']
            job.sculpt=fetch
            def command(*cmd):
                step=Path(cmd[1]).stem
                if step=='dense_shell':
                    if rejection=='bake':raise CalledProcessError(1,cmd)
                    out=cmd[-1]
                    out.parent.mkdir(parents=True)
                    out.write_bytes(b'solid')
                    produce.save(out.with_suffix('.json'),dict(mesh=produce.sha(out)))
                if step=='anatomy':
                    produce.save(job.bind/'rig.json',dict(aux={}))
                    (job.bind/'surface.npz').write_bytes(b'fit')
                if step!='fitcheck':return
                shape=Path('Art/Local/fixture.glb').read_bytes()
                fitted.append(shape)
                self.assertEqual('--verify-contour' in cmd,shape==b'solid')
                bad=requests[-1]==0 and (shape==b'original' or rejection=='weight')
                produce.save(job.bind/'fitcheck.json',dict(key=job.key,accepted=not bad,
                                   checks={'weighted finL2':not bad}))
                if bad:raise CalledProcessError(1,cmd)
            with patch.object(produce,'run',side_effect=command):
                job.model()
                job.model()
            self.assertEqual(fitted,[b'original']+([] if rejection=='bake' else [b'solid'])+
                             ([b'original'] if rejection else []))
            b=produce.read(Path('binding.json'))
            self.assertEqual(b['attempt'],int(bool(rejection)))
            if not rejection:
                self.assertEqual(b['contour']['mesh'],b['mesh_sha256'])
                self.assertEqual(set(requests),{0})
            self.assertEqual(Path('result/Bake/fixture.glb').read_bytes(),b'original')

    def test_promote_after_independent_fit(self):self.simulate()
    def test_failed_bake_advances(self):self.simulate('bake')
    def test_failed_weight_advances(self):self.simulate('weight')


if __name__=='__main__':unittest.main()
