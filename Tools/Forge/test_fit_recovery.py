"""No GPU, credentials, source recordings or downloaded models."""
import json
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace
import tempfile
import unittest
from unittest.mock import patch

import numpy as np

import fitcheck,fit_recovery as rescue,fit_receipt


def surface():
    # A small distal arc plus a separate group on the wrong side.
    x=np.linspace(3.,7.,20)
    y=np.r_[np.full(12,16.),np.full(8,-16.)]
    positions=np.column_stack([x,y,np.full(len(x),42.)])
    return dict(v=positions,f=np.array([[1,2,3]]),
                joints=np.tile([1,0,0,0],(len(x),1)).astype('uint8'),
                weights=np.tile([1.,0.,0.,0.],(len(x),1)).astype('f'),
                uv=np.zeros((len(x),2),'f'),sentinel=np.array(['unchanged']))


def actor(m):
    names=['root','wristL','palmL','hipR','hipL']
    return SimpleNamespace(p=np.array([[0.,0.,0.],[0.,16.,42.],[4.,16.,42.],
                                      [1.,-4.,37.],[1.,4.,37.]]),h=100.,
        parent=[-1,0,1,0,0],names=names,index={k:i for i,k in enumerate(names)},
        kind='biped',surface=lambda:m)


class FitCorrection(unittest.TestCase):
    def test_both_worker_commands_write_the_diagnosis(self):
        # Run the file as a subprocess exactly like produce.py. This tiny
        # invalid skeleton should give a known rejection, never a crash.
        with tempfile.TemporaryDirectory() as root:
            dest=Path(root)/'Binds/Local/fixture'
            dest.mkdir(parents=True)
            data=surface()
            n=len(data['v'])
            np.savez(dest/'surface.npz',**data,n=np.tile([0.,0.,1.],(n,1)),
                     tan=np.tile([1.,0.,0.,1.],(n,1)))
            rig=dict(spec=dict(id='fixture',rig='biped'),names=['root','head'],
                     size=[30.,30.,100.],parent=[-1,0],rest=[[0.,0.,0.],[0.,0.,90.]],aux={})
            (dest/'rig.json').write_text(json.dumps(rig))
            for options in (['--repair'],[]):
                path=dest/'fitcheck.json'
                path.unlink(missing_ok=True)
                run=subprocess.run([sys.executable,'-B',Path(fitcheck.__file__).resolve(),'fixture',*options],
                                   cwd=root,capture_output=True,text=True,timeout=30)
                self.assertEqual(run.returncode,1,run.stderr)
                self.assertNotIn('Traceback',run.stderr)
                result=json.loads(path.read_bytes())
                self.assertFalse(result['accepted'])
                self.assertFalse(result['checks']['skeleton'])
                self.assertEqual('recovery' in result,bool(options))

    def test_only_borrow_from_a_matching_grounded_leg(self):
        for crawler in (True,False):
            with self.subTest(crawler=crawler):
                m=surface()
                m['v'][:12]=np.column_stack([np.tile(np.linspace(1.,5.,4),3),np.repeat([14.,16.,18.],4),np.ones(12)])
                a=actor(m)
                a.kind='crawler' if crawler else 'quadruped'
                a.names=(['root','knee0L','pad0L','pad0R','pad1L'] if crawler else
                         ['root','carpalL','frontL','frontR','backL','backR'])
                a.index={name:i for i,name in enumerate(a.names)}
                foot=a.names[2]
                a.aux=dict(feet=a.names[2:])
                a.p=np.array([[0.,0.,60.],[3.,16.,40. if crawler else 12.],
                              [3.,16.,5.],[3.,-16.,5.],[-18.,16.,5.],[-18.,-16.,5.]])
                # Other bones cannot supply this foot even if nearby.
                m['joints'][:]=0
                self.assertFalse(rescue.pad(a,foot))
                m['joints'][:,0]=1
                m['v'][:12,2]=8.
                self.assertFalse(rescue.pad(a,foot))
                m['v'][:12,2]=1.
                a.p[4]=a.p[2]
                self.assertFalse(rescue.pad(a,foot))
                a.p[4,0]=-18.
                self.assertTrue(rescue.pad(a,foot))
                w=rescue.dense(a)
                self.assertTrue(np.all(w[:12,2]>.19))
                self.assertFalse(w[12:,2].any())
                np.testing.assert_allclose(w.sum(axis=1),1.)

    def test_bound_uses_actual_pose_displacement(self):
        m=surface()
        a=actor(m)
        q=SimpleNamespace(p=a.p.copy(),r=np.tile(np.eye(3),(len(a.p),1,1)))
        q.p[2]+=[3.,-4.,0.]
        move=rescue.displacement(a,np.array([0,1]),np.array([[0.,-1.,1.,0.,0.],[0.,-.5,.5,0.,0.]]),[q])
        np.testing.assert_allclose(move,[5.,2.5])

    def test_parent_transfer_is_local(self):
        m=surface()
        a=actor(m)
        m['weights'][:10,:2]=[.94,.06]
        before=rescue.dense(a)
        self.assertTrue(rescue.tip(a,'palmL'))
        after=rescue.dense(a)
        self.assertGreaterEqual((after[:12,2]>.19).sum(),9)
        np.testing.assert_allclose(before[:,[0,3,4]],after[:,[0,3,4]])
        np.testing.assert_allclose(after.sum(axis=1),1.,atol=1.e-6)
        np.testing.assert_array_equal(before[12:],after[12:])

    def test_insufficient_evidence(self):
        for case in ('far','no_mass','wrong_parent','stub','copies','no_slot'):
            with self.subTest(case=case):
                m=surface()
                a=actor(m)
                if case=='far':m['v'][:,2]+=70.
                if case=='no_mass':m['joints'][:]=4
                if case=='wrong_parent':a.parent[2]=0
                if case=='stub':m['v'][:,0]=.5
                if case=='copies':m['v'][:]=m['v'][1]
                if case=='no_slot':
                    m['weights'][:]=[.86,.05,.05,.04]
                    m['joints'][:]=[1,4,3,0]
                before=rescue.dense(a)
                self.assertFalse(rescue.tip(a,'palmL'))
                np.testing.assert_array_equal(before,rescue.dense(a))

    def test_seam_prefers_neighbour_evidence(self):
        m=surface()
        m['v']=np.vstack([m['v'],m['v']+25])
        m['joints']=np.vstack([m['joints']]*2)
        m['weights']=np.vstack([m['weights']]*2)
        m['f']=np.array([[0,2,5],[1,3,4]])
        m['v'][1]=m['v'][0]
        m['joints'][0,0]=4
        a=actor(m)
        old=m['v'].copy()
        self.assertTrue(rescue.seam(a))
        self.assertTrue((m['joints'][:,0]==1).all())
        self.assertFalse(rescue.seam(a))
        np.testing.assert_array_equal(m['v'],old)

    def test_consume_only_approved_candidate(self):
        for verdict in ('accepted','rejected','holdout','ineligible','error'):
            with self.subTest(verdict=verdict),tempfile.TemporaryDirectory() as folder:
                m=surface()
                where=Path(folder)
                np.savez(where/'surface.npz',**m)
                before=(where/'surface.npz').read_bytes()
                (where/'rig.json').write_text('{}')
                if verdict=='ineligible':(where/'anchors.npz').touch()
                base=dict(kind='biped',accepted=False,checks={'weighted palmL':False})
                phases=[]
                def probe(key,path,*,phase=0.):
                    self.assertNotEqual(where,path)
                    self.assertEqual((where/'surface.npz').read_bytes(),before)
                    phases.append(phase)
                    if verdict=='error':raise RuntimeError('private')
                    ok=verdict!='rejected' and not (phase and verdict=='holdout')
                    (path/'fitcheck.json').write_text(json.dumps(dict(kind='biped',accepted=ok,
                                      checks={'weighted palmL':True,'seams':ok},tests=[{}]*8)))
                    return ok
                with patch.object(rescue,'Actor',return_value=actor(m)):
                    result=rescue.correct('fixture',where,base,probe,fitcheck.TRIALS)
                self.assertEqual(result['accepted'],verdict=='accepted')
                self.assertEqual(result['recovery']['result'],verdict)
                self.assertNotIn('private',json.dumps(result))
                self.assertFalse(list(where.glob('.refit-*')))
                if verdict=='accepted':
                    self.assertEqual(phases,[0.,.109])
                    with np.load(where/'surface.npz') as data:
                        self.assertTrue(np.any(data['joints']==2))
                        np.testing.assert_array_equal(data['uv'],m['uv'])
                        self.assertEqual(data['sentinel'][0],'unchanged')
                else:self.assertEqual(before,(where/'surface.npz').read_bytes())

    def test_contour_preserves_initial_acceptance_and_rechecks_failures(self):
        for transfer in (False,True):
            for accepted in (False,True):
                with tempfile.TemporaryDirectory() as folder:
                    target=Path(folder)
                    report=target/'fitcheck.json'
                    def check(key,where):
                        self.assertEqual(where,target)
                        report.write_text(json.dumps(dict(accepted=accepted)))
                        return accepted
                    with patch.object(fitcheck,'probe',check),patch.object(rescue,'correct') as repair:
                        repair.return_value=dict(accepted=False)
                        self.assertEqual(fitcheck.initial('actor',target,transfer=transfer),accepted)
                        if accepted:repair.assert_not_called()
                        else:repair.assert_called_once_with('actor',target,dict(accepted=False),check,
                                                               fitcheck.TRIALS,transfer=transfer)
                        self.assertEqual(json.loads(report.read_bytes())['accepted'],accepted)

    def test_original_success_skips_repair(self):
        with tempfile.TemporaryDirectory() as folder,patch.object(fitcheck,'probe',return_value=True),\
                patch.object(rescue,'correct') as attempt:
            self.assertTrue(fitcheck.initial('fixture',Path(folder)))
            attempt.assert_not_called()

    def test_no_repair_on_invalid_geometry_or_unsupported_family(self):
        for kind,issue in [('biped','head'),('hover','no widespread stretching'),('biped','finite'),
                           ('biped','pose 3'),('biped','weighted palmZ'),('biped','bone lengths')]:
            with patch.object(rescue,'Actor') as load:
                base=dict(kind=kind,accepted=False,checks={issue:False,'seams':False})
                result=rescue.correct('fixture',None,base,None,None)
                self.assertFalse(result['accepted'])
                self.assertEqual(result['recovery']['result'],'ineligible')
                load.assert_not_called()

    def test_receipt_never_contains_free_text(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'report'
            data=dict(accepted=False,recovery=dict(original={'weighted palmL':False,'opaque':False,'seams':False},
                methods=['tip','opaque','tip'],result='accepted',remaining=['stretch','opaque']))
            path.write_text(json.dumps(data))
            self.assertEqual(fit_receipt.entry(path),dict(issues=['endpoint','other','seams'],
                methods=['tip'],result='error',remaining=['stretch']))
            for value in (b'',b'{}',b'[]',b'{"checks":null}'):
                path.write_bytes(value)
                self.assertIsNone(fit_receipt.entry(path))


if __name__=='__main__':unittest.main()
