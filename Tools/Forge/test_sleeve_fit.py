"""No geometry downloads or player data. Two sleeves under a wide head."""
import json
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import numpy as np

import fitcheck,fit_receipt,sleeve_fit as fit


D=dict(pit=.49,seam=.17,shoulder=.69)
STRETCH='no widespread stretching'


def model():
    rng=np.random.default_rng(719)
    u=rng.uniform(.16,.354,4200)
    phi=rng.uniform(0,2*np.pi,len(u))
    sleeve=np.c_[.04+.04*np.sin(phi),u,.56-.82*(u-.19)+.038*np.cos(phi)]
    shell=rng.uniform([-.11,.16,.68],[.151,.29,.93],size=(12000,3))
    half=np.vstack((sleeve,shell))
    return np.vstack((half,half*[1,-1,1]))


def failed(**overrides):
    return dict(dict(key='qa',kind='biped',accepted=False,checks={STRETCH:False,'weighted palmR':False},
                     tests=[dict(max=19.)],recovery=dict(result='unchanged')),**overrides)


class Geometry(unittest.TestCase):
    def test_only_clearly_separate_bilateral_sleeves(self):
        points=model()
        found=fit.trace(points,.371,D)
        self.assertTrue(.53<found['shoulder']<.58)
        self.assertLess(found['cap'],found['collar'])
        self.assertLess(found['collar'],.68)
        left,right=(found['hanging'][side] for side in 'LR')
        np.testing.assert_allclose(left,right*[1,-1,1])
        self.assertTrue(np.all(np.diff(left[:,2])<0))
        self.assertIsNone(fit.trace(points[points[:,1]>0],.371,D))
        self.assertIsNone(fit.trace(points[points[:,2]<.68],.371,D))
        self.assertIsNone(fit.trace(points,.371,dict(D,shoulder=.571)))

    def test_one_closed_gap_or_asymmetry_does_not_count(self):
        points=model()
        filled=np.random.default_rng(31).uniform([.01,.17,.544],[.09,.247,.79],(5200,3))
        self.assertIsNone(fit.trace(np.vstack((points,filled)),.371,D))
        points[(points[:,1]<0)&(points[:,2]<.68),0]+=.09
        self.assertIsNone(fit.trace(points,.371,D))

    def test_exclusions_require_no_mesh_read(self):
        class Actor:
            kind='biped'
            spec={}
            aux={'torso':D}
            def length(self,bone):return .8 if 'wrist' in bone else 1.
            def surface(self):raise AssertionError('ineligible')
        a=Actor()
        self.assertIsNone(fit.propose(a))
        a.length=lambda k:.22 if 'wrist' in k else 1.
        for tag in ('low_tail','collar','rear_mount','drape','centaur'):
            a.aux={'torso':D,tag:True}
            self.assertIsNone(fit.propose(a))
        for tag in ('case','hanging','wing_mount','breast','hinges'):
            a.aux={'torso':dict(D,**{tag:True})}
            self.assertIsNone(fit.propose(a))
        a.aux={'torso':D}
        a.spec={'landmarks':{'head':True}}
        self.assertIsNone(fit.propose(a))

    def test_cheek_and_rear_are_not_hands(self):
        actor=SimpleNamespace(size=(65,95,150),names=['pelvis','waist','chest','head','palmR'],
                              aux={'torso':{'sleeve_front':7.,'collar':90.},'hipZ':55.})
        positions=np.array([[10,46,117],[-25,23,57],[7.,46,57],[7.,46,57]])
        w=np.zeros((4,5))
        w[:,4]=1
        out=fit.separate(actor,positions,w)
        np.testing.assert_allclose(out.sum(1),1.)
        self.assertGreaterEqual(out.min(),0.)
        self.assertEqual(out[0,3],1.)
        self.assertEqual(out[1,4],0.)
        np.testing.assert_array_equal(out[2:],w[2:])


class Safety(unittest.TestCase):
    def test_only_eligible_failures_before_video(self):
        with tempfile.TemporaryDirectory() as tmp,patch('pose.Actor',side_effect=AssertionError('read')):
            path=Path(tmp)
            for base in (failed(kind='crawler'),failed(accepted=True),failed(checks={'seams':False}),
                         failed(checks={'weighted toeR':False}),failed(checks={'weights':False}),
                         failed(recovery=dict(result='holdout')),failed(recovery=dict(result='error'))):
                self.assertIs(fit.retry('qa',path,base,None),base)
            base=failed()
            self.assertIs(fit.retry('qa_meshy',path,base,None),base)
            for name in ('anchors.npz','body.bin','body.version'):
                (path/name).touch()
                self.assertIs(fit.retry('qa',path,base,None),base)
                (path/name).unlink()
            with patch('fit_recovery.correct',return_value=base),patch.object(fit,'retry') as retry:
                def reject(key,p):
                    (p/'fitcheck.json').write_text(json.dumps(base))
                    return False
                with patch.object(fitcheck,'probe',reject):
                    self.assertFalse(fitcheck.initial('qa',path,transfer=True))
                    retry.assert_not_called()

    def test_all_three_checks_and_no_partial_replacement(self):
        self.exercise_guard(fit,{},'sleeves')

    def test_case_rebuild_has_the_same_replacement_rules(self):
        import case_fit
        self.exercise_guard(case_fit,{'torso':{'case':65.}},'case_sleeves')

    def exercise_guard(self,module,aux,method):
        for mode in ('ok','held','float_spike','byte_spike','worse','packed'):
            with self.subTest(mode=mode),tempfile.TemporaryDirectory() as tmp:
                path=Path(tmp)
                for name in ('surface.npz','rig.json','landmarks.jpg'):(path/name).write_bytes(b'old')
                def candidate(a,s,target):
                    np.savez(target/'surface.npz',weights=np.array([[.7,.3,0.,0.]]),sentinel=119)
                    for name in ('rig.json','landmarks.jpg'):(target/name).write_bytes(b'new')
                    return True
                phases=[]
                def probe(key,p,*,phase):
                    phases.append(phase)
                    with np.load(p/'surface.npz') as data:
                        self.assertEqual(int(data['sentinel']),119)
                        value=178./255. if phase==.41 else .7
                        self.assertAlmostEqual(data['weights'][0,0],value,6)
                    peak=9.
                    if (mode=='byte_spike' and phase==.41) or (mode=='float_spike' and not phase):peak=12.
                    ok=not ((mode=='held' and phase==.109) or (mode=='packed' and phase==.41))
                    (p/'fitcheck.json').write_text(json.dumps(dict(key=key,kind='biped',checks={STRETCH:ok},
                                                                  accepted=ok,tests=[dict(max=peak)])))
                    return ok
                old=failed(tests=[dict(max=8.9 if mode=='worse' else 22.)])
                if method=='case_sleeves':old['checks']={STRETCH:False}
                with patch('pose.Actor',return_value=SimpleNamespace(key='qa',aux=aux)),\
                     patch.object(module,'propose',return_value={'sleeve_front':.05}),\
                     patch.object(module,'rebuild',side_effect=candidate),\
                     patch('influences.quantize',return_value=np.array([[178,77,0,0]])):
                    report=fit.retry('qa',path,old,probe)
                self.assertEqual(report['accepted'],mode=='ok')
                if mode=='ok':
                    self.assertEqual(phases,[0.,.109,.41])
                    self.assertEqual((path/'landmarks.jpg').read_bytes(),b'new')
                    self.assertEqual((path/'rig.json').read_bytes(),b'new')
                    with np.load(path/'surface.npz') as result:
                        self.assertEqual(result['weights'][0,0],.7)
                    record=path/'fitcheck.json'
                    record.write_text(json.dumps(report))
                    self.assertEqual(fit_receipt.entry(record)['methods'],[method])
                else:
                    self.assertTrue(all(f.read_bytes()==b'old' for f in path.iterdir()))

    def test_disk_error_rolls_back_all_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)
            trial=path/'test'
            trial.mkdir()
            names=('landmarks.jpg','surface.npz','rig.json')
            for name in names:
                (path/name).write_bytes(b'old')
                (trial/name).write_bytes(b'candidate')
            replace=Path.replace
            def interrupt(src,dest):
                if src==trial/'rig.json':raise OSError('interrupted')
                return replace(src,dest)
            with patch.object(Path,'replace',interrupt),self.assertRaises(OSError):
                fit.install(path,trial)
            self.assertTrue(all((path/n).read_bytes()==b'old' for n in names))


if __name__=='__main__':unittest.main()
