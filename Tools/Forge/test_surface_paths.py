"""An anonymous, reproducible rig with sleeves and a loose strip behind the arm."""
import json
from pathlib import Path
import tempfile
from unittest.mock import patch
import unittest

import numpy as np
from pose import Actor
import fitcheck,fit_recovery,fit_receipt,surface_paths as pathfit


def body(path,h=178.,arms=.14,reach=0.):
    names=[]
    points=[]
    parents=[]
    def bone(name,x,y,z,parent=None):
        parents.append(names.index(parent) if parent else -1)
        names.append(name)
        points.append([x,y,z])
    bone('pelvis',0.,0.,.45)
    for name,z in [('waist',.55),('chest',.67),('neck',.81),('head',.91)]:
        bone(name,0.,0.,z,names[-1])
    parts=[]
    def tube(start,end,r=.025,steps=32,ring=16):
        p=np.asarray(start,dtype=float)
        axis=np.asarray(end)-p
        across=np.cross(axis,[1.,0.,0.])
        across/=np.linalg.norm(across)
        front=np.cross(across,axis)/np.linalg.norm(axis)
        theta=np.linspace(0.,2*np.pi,ring+1)
        rim=np.cos(theta[:,None])*front+np.sin(theta[:,None])*across
        rim[-1]=rim[0]
        v=p+np.linspace(0.,1.,steps)[:,None,None]*axis+r*rim[None,:,:]
        i=np.arange(steps*(ring+1)).reshape(steps,-1)[:-1,:-1].ravel()
        tri=np.vstack([np.column_stack([i,i+1,i+ring+2]),np.column_stack([i,i+ring+2,i+ring+1])])
        parts.append((v.reshape(-1,3),tri,ring))
    tube([0,0,.38],[0,0,1.],.121,54,32)
    for side,s in [('L',-1),('R',1)]:
        bone('clavicle'+side,0.,s*.056,.734,'chest')
        for name,u,z in [('shoulder',arms,.739),('elbow',arms+.11,.645),('wrist',arms+.205,.568),
                         ('palm',arms+.239,.532)]:
            bone(name+side,reach*(u-arms)/.239,s*u,z,names[-1])
        tube(points[-4],points[-1],.032)
        bone('hip'+side,0.,s*.061,.45,'pelvis')
        for name,x,z in [('knee',0.,.25),('ankle',0.,.06),('toe',.092,.02)]:
            bone(name+side,x,s*.08,z,names[-1])
        tube(points[-4],points[-2],.035)
        tube(points[-2],points[-1],.025,14)
    # The loose strip passes close to the shoulder but has no path to a hand.
    tube([-.13,arms+.08,.77],[-.13,arms+.12,.56],.012)
    n=0
    verts,faces=[],[]
    for v,t,ring in parts:
        verts.append(v)
        faces.append(n+t)
        n+=len(v)
    v=np.vstack(verts)*h
    p=np.asarray(points)*h
    rig=dict(spec=dict(rig='biped',id='study'),size=[.3*h,.9*h,h],aux={},rest=p.tolist(),names=names,parent=parents)
    (path/'rig.json').write_text(json.dumps(rig))
    slots=np.zeros((n,4),dtype='i4')
    slots[:,0]=np.argmin(np.linalg.norm(v[:,None]-p,axis=-1),axis=1)
    np.savez(path/'surface.npz',v=v,f=np.vstack(faces),joints=slots,
             weights=np.tile(np.array([1.,0.,0.,0.],'f'),(n,1)),n=np.tile([1.,0.,0.],(n,1)),
             tan=np.tile([0.,1.,0.,1.],(n,1)),uv=np.zeros((n,2)),material=np.array([67]))
    return Actor(path)


def failed():
    return dict(kind='biped',accepted=False,tests=[dict(max=30.)],
                checks={'no widespread stretching':False,'seams':True},recovery=dict(methods=['tension'],result='guard'))


class SurfacePaths(unittest.TestCase):
    def test_real_holdouts_and_unchanged_sculpt(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)
            a=body(path)
            raw=a.surface()
            rig=(path/'rig.json').read_bytes()
            self.assertFalse(fitcheck.probe('study',path))
            failure=json.loads((path/'fitcheck.json').read_bytes())
            self.assertEqual([k for k,ok in failure['checks'].items() if not ok],['no widespread stretching'])
            failure['recovery']=failed()['recovery']
            report=pathfit.retry('study',path,failure,fitcheck.probe)
            self.assertTrue(report['accepted'])
            self.assertEqual([len(report['recovery'][k]) for k in ['holdout','packed']],[8,8])
            self.assertEqual((path/'rig.json').read_bytes(),rig)
            after=Actor(path)
            for key in raw.keys()-{'joints','weights'}:
                np.testing.assert_array_equal(raw[key],after.surface()[key])
            (path/'fitcheck.json').write_text(json.dumps(report))
            self.assertEqual(fit_receipt.entry(path/'fitcheck.json')['methods'],['tension','surface_paths'])
            weights=fit_recovery.dense(after)
            self.assertAlmostEqual(float(weights[-1,0:5].sum()),1.,places=5)
            _,idx,rev=np.unique(raw['v'],axis=0,return_index=True,return_inverse=True)
            self.assertLess(len(idx),len(weights))
            np.testing.assert_array_equal(weights,weights[idx[rev.ravel()]])

    def test_scale_and_width(self):
        with tempfile.TemporaryDirectory() as tmp:
            for width in (.13,.23):
                baseline=None
                for h in (90.,178.,238.):
                    a=body(Path(tmp),h,width)
                    self.assertTrue(pathfit.rebind(a))
                    now=fit_recovery.dense(a)
                    if baseline is not None:np.testing.assert_allclose(baseline,now,atol=2.e-5)
                    baseline=now
                    np.testing.assert_allclose(now.sum(1),1.,atol=2.e-6)
                    self.assertLessEqual(int(np.max((now>0).sum(1))),4)

    def test_two_forward_hands(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            for h in (90.,178.,238.):
                a=body(p,h,reach=.158)
                self.assertTrue(pathfit.forward_pair(a))
                self.assertTrue(pathfit.rebind(a))
                weights=fit_recovery.dense(a)
                np.testing.assert_allclose(weights.sum(1),1.,atol=2.e-6)
                # One side can be a prop on the back. A one-sided reach
                # must not open the extended-arm path.
                for key in ('elbow','wrist','palm'):
                    a.p[a.index[key+'L'],0]*=-1
                self.assertFalse(pathfit.eligible(a))
            a=body(p,reach=.158)
            a.p[a.index['elbowL'],0]-=.09*a.h
            self.assertFalse(pathfit.eligible(a))
            self.assertFalse(pathfit.eligible(body(p,reach=.25)))

    def test_unreachable_or_folded_arm(self):
        with tempfile.TemporaryDirectory() as tmp:
            a=body(Path(tmp))
            a.p[a.index['palmL'],1]=.07*a.h
            self.assertFalse(pathfit.rebind(a))
            a=body(Path(tmp))
            a.surface()['v'][:,1]=abs(a.surface()['v'][:,1])
            self.assertFalse(pathfit.rebind(a))

    def test_refuses_unsafe_inputs(self):
        with tempfile.TemporaryDirectory() as tmp,patch('pose.Actor',side_effect=AssertionError):
            p=Path(tmp)
            for overrides in [dict(kind='quadruped'),dict(accepted=True),dict(tests=[]),
                              dict(checks={'seams':False}),dict(recovery={'result':'holdout'})]:
                first=dict(failed(),**overrides)
                self.assertIs(pathfit.retry('qa',p,first,None),first)
            for name in ['anchors.npz','body.bin','body.version']:
                (p/name).touch()
                first=failed()
                self.assertIs(pathfit.retry('qa',p,first,None),first)
                (p/name).unlink()

    def test_bad_pose_never_installs(self):
        for bad in [0.,.109,.41]:
            with self.subTest(phase=bad),tempfile.TemporaryDirectory() as tmp:
                path=Path(tmp)
                body(path)
                raw=(path/'surface.npz').read_bytes()
                def check(key,p,*,phase):
                    if phase==bad:return False
                    return fitcheck.probe(key,p,phase=phase)
                self.assertFalse(pathfit.retry('study',path,failed(),check)['accepted'])
                self.assertEqual((path/'surface.npz').read_bytes(),raw)
                self.assertFalse(list(path.glob('.paths-*')))


if __name__=='__main__':unittest.main()
