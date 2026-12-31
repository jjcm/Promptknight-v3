"""Deterministic challenges for multi-view swing recovery, with no player footage."""
from pathlib import Path
import tempfile
from contextlib import chdir
from unittest.mock import patch
import hammer_clear
import hammer_track
import unittest
import json
from types import SimpleNamespace
import numpy as np
import hammer_motion
import hammer_recovery
import mallet


class Recovery(unittest.TestCase):
    def setUp(self):
        n=124
        t=np.arange(n,dtype=float)
        self.fall=fall=sum(np.exp(-((t-i)/5.)**2) for i in (35,89))
        self.head=np.array([20.,8.,151.])
        self.side=np.column_stack([20.+34.*fall,151.-90.*fall,np.full(n,1.4)])
        self.front=np.column_stack([8.-5.*fall,151.-90.*fall,np.full(n,1.1)])
        self.hidden=np.tile([20.,151.,0.],(n,1))
        obs=np.zeros((n,4,3))
        obs[:,0,2]=96.-58.*fall
        obs[:,1,2]=100.-61.*fall
        obs[:,2,2]=98.-8.*fall
        obs[:,3,2]=68.-5.*fall
        obs[:,:2,0]=(15.+26.*fall)[:,None]
        self.fit=dict(keys=['wristR','wristL','chest','pelvis'],weights=np.ones_like(obs),
                      observations=obs,timeline=t)

    def resolve(self,x,y,other=None,kind='biped'):
        return hammer_recovery.resolve(x,y,1.,self.head,self.fit,kind,hammer_motion.timings,other)

    def test_private_arc_still_needs_an_observed_descent(self):
        short=self.side.copy()
        short[:,1]=151.-16.*self.fall
        with self.assertRaises(hammer_recovery.NoArc):
            hammer_motion.timings(short,short,1.)
        x,y,beats,kind=hammer_recovery.partial(short,short,1.,self.fit,hammer_motion.timings)
        self.assertEqual((kind,len(beats)),('partial',1))
        self.assertIn(beats[0]['low'],(35,89))
        self.assertLess(beats[0]['span'],23)
        blank=short.copy()
        blank[:,2]=0.
        static=self.side.copy()
        static[:,1]=123.
        for array in (blank,self.hidden,static):
            with self.assertRaises(hammer_recovery.NoArc):
                hammer_recovery.partial(array,array,1.,self.fit,hammer_motion.timings)

    def test_shoulder_reach_is_symmetric_bounded_and_eased(self):
        origin=np.array([2.,1.,16.])
        for level,limit in ((1,.12),(2,.16)):
            points={}
            actor=SimpleNamespace(kind='biped',h=180.)
            p=SimpleNamespace(a=actor,point=points.__setitem__,rot=lambda name:np.eye(3))
            samples=[]
            for i in range(61):
                points.clear()
                v=hammer_motion.shoulder_reach(p,origin,i,level)
                if i<=1 or i>=54:
                    self.assertFalse(points)
                    np.testing.assert_array_equal(v,origin)
                if points:
                    right=points['clavicleR']
                    np.testing.assert_allclose(points['clavicleL'],right.T)
                    self.assertAlmostEqual(np.linalg.det(right),1.)
                    self.assertLessEqual(np.arccos(right[0,0]),limit+1.e-9)
                samples.append(v-origin)
            np.testing.assert_allclose(samples[20],np.array([.0225 if level==1 else .0337,0.,-.0225])*actor.h)
            self.assertLess(np.linalg.norm(np.diff(samples,axis=0),axis=1).max(),1.)
            for bad in (True,-1,0,3):
                with self.assertRaises(ValueError):hammer_motion.shoulder_reach(p,origin,20,bad)
            actor.kind='radial'
            with self.assertRaises(ValueError):hammer_motion.shoulder_reach(p,origin,20,level)

    def test_existing_take_unchanged(self):
        x,y,hits,source=self.resolve(self.side,self.front,lambda:self.fail('unneeded second decode'))
        self.assertIs(x,self.side)
        self.assertIs(y,self.front)
        self.assertIsNone(source)
        self.assertEqual(hits,hammer_motion.timings(self.side,self.front,1.))

    def test_one_handed_film_cannot_borrow_a_two_wrist_arc(self):
        with self.assertRaises(hammer_recovery.NoArc):
            hammer_recovery.resolve(self.hidden,self.hidden,1.,self.head,self.fit,'biped',
                                    hammer_motion.timings,right_only=True)
        _,_,hits,source=hammer_recovery.resolve(self.side,self.front,1.,self.head,self.fit,'biped',
                                                hammer_motion.timings,right_only=True)
        self.assertEqual(len(hits),2)
        self.assertIsNone(source)

    def test_occluded(self):
        base=self.resolve(self.side,self.front)[2]
        for front,other,want in ((self.front,None,'front'),(self.hidden,lambda:(self.hidden,self.front),'front_independent'),
                                 (self.hidden,None,'two_wrists')):
            with self.subTest(want):
                x,y,hits,source=self.resolve(self.hidden,front,other)
                self.assertEqual(source,want)
                self.assertEqual(len(hits),2)
                for a,b in zip(base,hits):
                    self.assertLessEqual(abs(a['contact']-b['contact']),2)
                    self.assertTrue(np.all(np.diff(hammer_motion.sample_times(b,len(x)))>=-1.e-8))
        self.assertEqual(self.hidden[:,2].sum(),0)

    def test_independent_witness(self):
        fixed=self.hidden.copy()
        fixed[:,2]=1.4
        self.assertRaises(hammer_recovery.NoArc,self.resolve,fixed,fixed)
        self.fit['weights'][:]=0
        for y in (self.front,self.hidden):
            self.assertRaises(hammer_recovery.NoArc,self.resolve,self.hidden,y)

    def test_noise_and_whole_body_motion(self):
        for bad in ('one_wrist','whole_body','invalid','wrong_clock','no_center'):
            self.setUp()
            obs=self.fit['observations']
            if bad=='one_wrist':obs[:,1,:]=obs[0,1,:]
            if bad=='whole_body':obs[:,2,2]=obs[:,0,2]
            if bad=='invalid':obs[66,1,0]=np.nan
            if bad=='wrong_clock':self.fit['timeline']=self.fit['timeline'][::-1]
            if bad=='no_center':self.fit['keys'][2]='shoulder'
            with self.subTest(bad):
                self.assertRaises(hammer_recovery.NoArc,self.resolve,self.hidden,self.hidden)

    def test_mounted_tool_requires_pitched_body(self):
        self.fit['keys']=['head','nose','chest','pelvis']
        self.assertEqual(self.resolve(self.hidden,self.front,kind='hover')[-1],'front')
        self.assertRaises(hammer_recovery.NoArc,self.resolve,self.hidden,self.hidden,None,'hover')
        self.fit['observations'][:]=0
        self.assertRaises(hammer_recovery.NoArc,self.resolve,self.hidden,self.front,None,'hover')

    def test_measure_does_not_replace_a_live_receipt(self):
        body=SimpleNamespace(names=['root'],kind='hover',p=np.zeros((1,3)))
        body.surface=lambda:dict(v=np.ones((1,3)),joints=np.zeros((1,4),int),weights=np.array([[1.,0.,0.,0.]]))
        pose=SimpleNamespace(a=body,p=body.p,r=np.eye(3)[None],weapon=np.zeros(3),weaponS=1.,
                             weaponR=np.eye(3),transfer=np.zeros(3))
        with tempfile.TemporaryDirectory() as tmp,chdir(tmp):
            path=Path('runs/test/clips/swing/clearance.json')
            path.parent.mkdir(parents=True)
            path.write_bytes(b'approved')
            with patch.object(hammer_motion,'solve',return_value=([[pose]],dict(strikes=[{}]),b'')):
                hammer_clear.measure('test',save=False)
                self.assertEqual(path.read_bytes(),b'approved')
                hammer_clear.measure('test',save=True)
                self.assertIn('bell',json.loads(path.read_bytes())['strikes'][0])

    def test_read_only_measurement_does_not_create_camera_cache(self):
        with tempfile.TemporaryDirectory() as tmp,chdir(tmp):
            root=Path('runs/test')
            (root/'ref').mkdir(parents=True)
            (root/'films').mkdir()
            (root/'films/swing.mp4').write_bytes(b'fixture')
            (Path('assets/test')).mkdir(parents=True)
            Path('assets/test/creature.json').write_text(json.dumps(dict(
                layout=dict(W_SIDE=640,W_FRONT=640,GROUND_V=620,M_PER_PX=.002))))
            np.savez(root/'ref/mallet.npz',scale=[1.],prop=np.zeros((1,3)),q=np.eye(3)[None])
            with patch.object(hammer_track,'track',return_value=(self.front.copy(),self.side.copy())):
                hammer_track.run('test',cache=False)
            self.assertFalse((root/'clips').exists())

    def test_targeted_existing_retakes(self):
        actor=SimpleNamespace(kind='biped',spec={},aux={})
        with tempfile.TemporaryDirectory() as folder:
            p=Path(folder)
            (p/'hammer.json').write_text(json.dumps(dict(attempts=[
                dict(take='swing',check='arc'),dict(take='swing_v1',check='shaft_clearance')])))
            self.assertEqual(mallet.retake(p,1),'arc')
            self.assertEqual(mallet.retake(p,2),'shaft_clearance')
            self.assertIsNone(mallet.retake(p,0))
        for i in (1,2):
            normal=mallet.action(actor,'example',i)
            corrected=mallet.action(actor,'example',i,reason='arc')
            self.assertNotEqual(corrected['prompt'],normal['prompt'])
            self.assertEqual(dict(corrected,prompt=normal['prompt']),normal)
            self.assertEqual(mallet.action(actor,'example',i,reason='private detail'),normal)
        self.assertIn('One deliberate',corrected['prompt'])
        self.assertNotIn('Repeat once',corrected['prompt'])


if __name__=='__main__':unittest.main()
