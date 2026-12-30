"""Two synthetic feet, uneven shoulders and a low belly. CPU only."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import numpy as np
import crouch_space, direct, feet, pose, rider_mount, timing
from test_rider_mount import carrier


def subject(height=180.):
    r,_,_=carrier(h=height)
    r.spec.update(id='example',prompt='A stork riding a bicycle.')
    r.surface['n'][:]=[1.,0.,0.]
    r.surface['tan'][:]=[0.,1.,0.,1.]
    assert rider_mount.attach(r)
    r.aux['crouch_space']=crouch_space.room(r.names,r.bind,r.aux,height,r.surface)
    parents=[-1,0,1,2,3]
    for side in 'RL':
        origin=r.names.index('clavicle'+side)
        parents.extend([2,origin,origin+1,origin+2,origin+3,0,origin+5,origin+6,origin+7])
    data=dict(size=r.size.tolist(),spec=r.spec,names=r.names,parent=parents,rest=r.bind.tolist(),aux=r.aux)
    with tempfile.TemporaryDirectory() as path:
        folder=Path(path)
        (folder/'rig.json').write_text(json.dumps(data))
        np.savez(folder/'surface.npz',**r.surface)
        a=pose.Actor(folder)
        a.surface()
    return a


def take(a,name='crouch_walk',amount=1.,prepare=False):
    rows=[]
    for t in np.arange(64)/64:
        settings=dict(crouch=amount,speed=float(name=='crouch_walk'))
        if prepare:crouch_space.calibrate(a,settings)
        p=pose.sample(a,t,**settings)
        rows.append(p)
    return timing.Motion(a,name,rows,1.,True,{})


class MeasuredCrouch(unittest.TestCase):
    def test_capture_keeps_the_short_rider_on_foot(self):
        a=subject()
        def cue(key):return direct.cue('example',a.meta,key,0)
        ordinary=cue('walk')
        self.assertIn('folded bike',ordinary['prompt'])
        self.assertNotIn('riding a bicycle',ordinary['prompt'])
        for key in ('crouch','crouch_walk'):
            planned=cue(key)
            self.assertIn('belly',planned['prompt'])
            self.assertNotIn('a third',planned['prompt'])
            self.assertEqual(planned['frames'],ordinary['frames'])
        del a.aux['rear_mount']
        del a.aux['crouch_space']
        self.assertIn('a third',cue('crouch')['prompt'])
        self.assertIn('riding a bicycle',cue('crouch_walk')['prompt'])

    def test_less_room_during_a_step(self):
        for height in (98.,178.,235.):
            a=subject(height)
            plan=a.aux['crouch_space']
            self.assertTrue(.027<plan['walking']<plan['still']<.194)
            walk=dict(crouch=.7,speed=1.)
            crouch_space.calibrate(a,walk)
            self.assertAlmostEqual(walk['crouch']*.194,plan['walking']*.7)
            original=dict(crouch=0.,speed=0.,aim=1.)
            settings=dict(original)
            crouch_space.calibrate(a,settings)
            self.assertEqual(settings,original)
            a.aux['hipZ']=.47*height
            self.assertIsNone(crouch_space.room(a.names,a.p,a.aux,height,a.surface()))

    def test_high_waist_still_needs_knee_room(self):
        names=['pelvis','waist','chest','ankleR','ankleL']
        for h in (97.,164.,223.):
            m=dict(joints=np.zeros((56,4),'i'),weights=np.tile([1.,0.,0.,0.],(56,1)),
                   v=np.tile([0.,0.,.267*h],(56,1)))
            rest=np.zeros((len(names),3))
            rest[3:,2]=.059*h
            plan=crouch_space.room(names,rest,dict(hipZ=.373*h),h,m)
            self.assertAlmostEqual(plan['walking'],.47*(.373-.059)-.041)
            self.assertAlmostEqual(plan['still'],.47*(.373-.059)-.021)
            self.assertIsNone(crouch_space.room(names,rest,dict(hipZ=.272*h),h,m))
            m['v'][:,2]=.04*h
            self.assertIsNone(crouch_space.room(names,rest,dict(hipZ=.373*h),h,m))

    def test_continuous_reach_with_the_same_planted_targets(self):
        a=subject()
        raw=take(a)
        before=take(a)
        warm=take(a,prepare=True)
        forward=np.array([1.,0.,0.])
        feet._gait_biped(before,forward,False)
        feet.gait_biped(raw,forward)
        feet.gait_biped(warm,forward)
        self.assertLess(crouch_space.floor(before),-1.5)
        self.assertIn('crouch_lift_cm',raw.meta)
        self.assertNotIn('crouch_lift_cm',warm.meta)
        for m in (raw,warm):
            self.assertLess(abs(crouch_space.floor(m)),1.5)
            self.assertTrue(crouch_space.clean(m))
            self.assertIs(m.actor,a)
            self.assertEqual(len(m.poses),64)
            self.assertEqual(m.duration,1.)
            self.assertEqual(m.meta['contact']['duty'],before.meta['contact']['duty'])
            self.assertGreater(a.at('pelvis')[2]-np.mean([q.at('pelvis')[2] for q in m.poses]),a.h*.035)

    def test_short_stride_retry_is_independent_and_bounded(self):
        a=subject()
        m=take(a)
        seed=m.matrices()[0].copy()
        forward=np.array([1.,0.,0.])
        check=crouch_space.clean
        tried=[]
        def reject_first(candidate):
            tried.append(candidate)
            return len(tried)>1 and check(candidate)
        def replay(motion,extension):
            if extension:np.testing.assert_array_equal(motion.matrices()[0],seed)
            return feet._gait_biped(motion,forward,extension)
        with patch.object(crouch_space,'clean',side_effect=reject_first):
            crouch_space.solve(m,replay)
        self.assertEqual(len(tried),2)
        self.assertIsNot(tried[0].poses,tried[1].poses)
        self.assertAlmostEqual(m.meta['crouch_reserve_fraction'],.62)
        self.assertLessEqual(m.meta['crouch_lift_cm'],a.h*.172+.0001)
        self.assertTrue(check(m))
        self.assertLess(abs(crouch_space.floor(m)),1.5)
        self.assertGreater(np.ptp(m.matrices()[0][:,0,2]),.006*a.h)

    def test_missing_stance_never_counts_as_planted(self):
        import inspect_motion
        m=take(subject())
        feet.gait_biped(m,np.array([1.,0.,0.]))
        d=inspect_motion.audit(m)
        self.assertEqual(len(d['footing']),2)
        one=next(iter(d['footing'].values()))
        for missing in ({'min_z':0.,'max_z':0.}, {'frames':1,'gap_cm':{'max':0.}}):
            one.clear()
            one.update(missing)
            with patch.object(inspect_motion,'audit',return_value=d):
                self.assertFalse(crouch_space.clean(m))

    def test_minor_dip_never_gets_the_deep_stride_retry(self):
        m=take(subject(),amount=.60)
        forward=np.array([1.,0.,0.])
        with patch.object(crouch_space,'clean',return_value=False) as guard:
            feet.gait_biped(m,forward)
        guard.assert_called_once()
        self.assertNotIn('crouch_reserve_fraction',m.meta)
        self.assertGreater(crouch_space.floor(m),-5.)

    def test_rejected_lift_and_healthy_or_airborne_clips_are_unchanged(self):
        a=subject()
        forward=np.array([1.,0.,0.])
        original=take(a)
        attempt=take(a)
        feet._gait_biped(original,forward,False)
        with patch.object(crouch_space,'clean',return_value=False) as guard:
            feet.gait_biped(attempt,forward)
            self.assertEqual(guard.call_count,2)
        for x,y in zip(original.matrices(),attempt.matrices()):np.testing.assert_array_equal(x,y)
        self.assertEqual(original.meta,attempt.meta)
        for key in ('crouch','down','landing','hit','jump','crouch_walk'):
            motion=take(a,key,amount=.02)
            z=crouch_space.floor(motion)
            for q in motion.poses:q.p[:,2]-=z
            called=[]
            crouch_space.solve(motion,lambda _,retry:called.append(retry))
            self.assertEqual(called,[False])


if __name__=='__main__':unittest.main()
