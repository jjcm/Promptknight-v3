"""No models. Check the deterministic candidate and retry sequence."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import produce


class FittingTests(unittest.TestCase):
    def test_distinct_sculpts(self):
        self.assertEqual(produce.fitting_order('crawler'),
                         [(i,r) for i in range(4) for r in (False,True)])
        radial=produce.fitting_order('radial')
        self.assertEqual(radial[:3],[(i,False) for i in range(3)])
        self.assertEqual(radial[3:6],[(i,True) for i in range(3)])
        self.assertEqual(radial[6:],[(i+3,flag) for i,flag in radial[:6]])
        for kind in ('ray','biped','serpent','quadruped','hover'):
            self.assertEqual(produce.fitting_order(kind),[(i,False) for i in range(4)])

    def test_control(self):
        import refit_study
        self.assertEqual(refit_study.before('crawler'),
                         [(i,r) for r in (False,True) for i in range(4)])
        self.assertEqual(refit_study.before('radial'),produce.fitting_order('radial'))

    def test_broken_validator_never_spends_a_second_sculpt(self):
        import fit_receipt
        with tempfile.TemporaryDirectory() as root,contextlib.chdir(root),contextlib.redirect_stdout(io.StringIO()):
            job=produce.Production(dict(id='fixture'))
            job.kind='biped'
            job.name='Trial'
            job.spec=dict(rig=job.kind)
            job.choices={'order':[1],'plates':{'1':{'seed':51}}}
            job.bind.mkdir(parents=True)
            report=job.bind/'fitcheck.json'
            produce.save(report,dict(key=job.key,accepted=False,checks={'head':False}))
            self.assertTrue(fit_receipt.rejected(report,job.key,1))
            self.assertFalse(fit_receipt.rejected(report,'wrong',1))
            self.assertFalse(fit_receipt.rejected(report,job.key,-9))
            def broken(*cmd):
                if Path(cmd[1]).name=='fitcheck.py':
                    self.assertFalse(report.exists())
                    raise produce.subprocess.CalledProcessError(1,cmd)
            with patch.object(job,'sculpt',return_value=(Path('.'),[])) as sculpt,patch.object(produce,'run',side_effect=broken):
                with self.assertRaises(produce.Problem) as error:
                    job.model()
                self.assertEqual(error.exception.code,'')
                self.assertEqual(job.summary['failed_tool'],'fitcheck')
                sculpt.assert_called_once()
            report.write_bytes(b'{')
            self.assertFalse(fit_receipt.rejected(report,job.key,1))

    def test_preserve_first_rejection_and_applied_refit_on_resume(self):
        with tempfile.TemporaryDirectory() as root,contextlib.chdir(root),contextlib.redirect_stdout(io.StringIO()):
            job=produce.Production(dict(id='fixture'))
            job.kind='biped'
            job.name='Trial'
            job.spec=dict(rig=job.kind)
            job.choices={'order':[1,2,3],'plates':{str(i):{'seed':50+i} for i in range(1,4)}}
            job.bind.mkdir(parents=True)
            Path('Art/Local').mkdir(parents=True)
            Path('Art/Local/fixture.glb').write_bytes(b'mesh')
            Path('Portraits').mkdir(exist_ok=True)
            Path('Portraits/fixture.png').write_bytes(b'portrait')
            calls=[]
            def fetch(index,seed,attempt):
                calls.append(attempt)
                return Path('.'),[]
            job.sculpt=fetch
            def command(*cmd):
                if Path(cmd[1]).name=='anatomy.py':
                    produce.save(job.bind/'rig.json',dict(aux={}))
                    (job.bind/'surface.npz').write_bytes(b'fitted')
                if Path(cmd[1]).name!='fitcheck.py':return
                self.assertIn('--repair',cmd)
                if len(calls)==1:
                    produce.save(job.bind/'fitcheck.json',dict(key=job.key,accepted=False,checks={'head':False}))
                    raise produce.subprocess.CalledProcessError(1,cmd)
                produce.save(job.bind/'fitcheck.json',dict(accepted=True,checks={'seams':True},
                    recovery=dict(original={'seams':False},result='accepted',methods=['seam'])))
            with patch.object(produce,'run',side_effect=command):
                job.model()
                job.update('samples','Training',.2)
                resumed=produce.Production(dict(id='fixture'))
                resumed.model()
            self.assertEqual(calls,[0,1])
            self.assertEqual(resumed.summary['fit_checks'],['fitcheck'])
            self.assertEqual(resumed.summary['fit_diagnostics'],[
                dict(issues=['head'],attempt=1,graft=False),
                dict(issues=['seams'],attempt=2,graft=False,methods=['seam'],result='accepted')])
            self.assertEqual(resumed.summary['attempt'],2)

    def test_first_cached_fix(self):
        with tempfile.TemporaryDirectory() as root, contextlib.chdir(root), contextlib.redirect_stdout(io.StringIO()):
            job=produce.Production(dict(id='fixture'))
            job.kind='crawler'
            job.spec={'rig':'crawler'}
            job.name='Trial'
            job.choices={'order':[2,3,1],'plates':{'2':dict(seed=424)}}
            job.bind.mkdir(parents=True)
            Path('Art/Local').mkdir(parents=True)
            Path('Art/Local/fixture.glb').write_bytes(b'source')
            Path('Portraits').mkdir(exist_ok=True)
            Path('Portraits/fixture.png').write_bytes(b'portrait')
            calls=[]
            def fetch(index,seed,attempt):
                self.assertEqual((index,seed,attempt),(2,424,0))
                calls.append(job.spec['mirror_legs'])
                return Path('existing'),[]
            job.sculpt=fetch
            def command(*cmd):
                if Path(cmd[1]).name=='anatomy.py':
                    if not job.spec['mirror_legs']:
                        raise produce.subprocess.CalledProcessError(1,'anatomy')
                    produce.save(job.bind/'rig.json',dict(aux=dict(repair={'pairs':3})))
                    (job.bind/'surface.npz').write_bytes(b'fitted')
            with patch.object(produce,'run',side_effect=command):
                job.update('mesh','Shape',.09)
                job.model()
                job.model()
                job.update('mesh','Resume',.09)
            self.assertEqual([False,True],calls)
            self.assertTrue(produce.read(Path('binding.json'))['verified'])
            self.assertEqual(produce.read(Path('binding.json'))['shape_repair'],dict(pairs=3))
            fractions=[t['fraction'] for t in job.times]
            self.assertEqual(fractions,sorted(fractions))


if __name__=='__main__':
    unittest.main()
