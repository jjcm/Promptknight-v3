"""Recorded two-link reach, including the short side of its workspace."""
import unittest
from unittest.mock import patch
import numpy as np

import pose
from timing import Motion
from test_short_reach import clip_for
import rear_grip


def sample(amount=6.,folded=True,name='reload_smg',*,bend=None):
    a=clip_for([],half=34,arm=23).actor
    a.p[a.index['elbowR']]=[0,70,111]
    a.p[a.index['wristR']]=[0,87,111]
    a.p[a.index['palmR']]=[0,93,111]
    a.rel=a.p-a.p[a.parent]
    poses=[]
    for t in np.linspace(0,2*np.pi,64,endpoint=False):
        q=pose.Pose(a)
        q.point('shoulderR',pose.rz(-1.19))
        angle=1.20 if name.startswith('carry_') else 1.72
        q.point('elbowR',pose.rz((angle if folded else .04) if bend is None else bend))
        q.fk()
        f=q.at('wristR')-q.at('shoulderR')
        q.weapon=q.at('palmR')-f/np.linalg.norm(f)*amount*(.55+.45*np.cos(t))
        poses.append(q)
    return Motion(a,name,poses,1.15,True,{'grips_cm':[[0,0,0],[1,0,0]]},gun=1)


class RearGrip(unittest.TestCase):
    def test_small_ready_miss_requires_surface_and_motion_checks(self):
        original=sample(.6008,name='ready_sniper',bend=1.20)
        before=rear_grip.error(original)
        with patch.object(rear_grip,'safe',return_value=True),patch('cheek_room.stable',return_value=True) as stable:
            fixed=rear_grip.fit(original,'ready')
            self.assertIsNot(fixed,original)
            self.assertIs(stable.call_args.args[0],fixed)
            self.assertLess(rear_grip.length(rear_grip.error(fixed)).max(),.001)
            self.assertLess(fixed.meta['trigger_refit']['shift_cm'],1.5)
            np.testing.assert_array_equal(before,rear_grip.error(original))
            for a,b in zip(original.poses,fixed.poses):
                np.testing.assert_array_equal(a.weapon,b.weapon)
                np.testing.assert_array_equal(a.weaponR,b.weaponR)
                np.testing.assert_array_equal(a.rot('wristR'),b.rot('wristR'))
                np.testing.assert_array_equal(a.at('palmL'),b.at('palmL'))
            # The same gap with a tightly folded elbow would move the arm
            # more than three cm. A cosmetic correction must not do this.
            folded=sample(.6008,name='ready_sniper')
            self.assertIs(rear_grip.fit(folded,'ready'),folded)
            stable.return_value=False
            self.assertIs(rear_grip.fit(original,'ready'),original)
            self.assertEqual(stable.call_count,2)
        with patch.object(rear_grip,'candidate',side_effect=AssertionError):
            for good in (sample(.14,name='ready_smg'),fixed):
                self.assertIs(rear_grip.fit(good,'ready'),good)
            self.assertIs(rear_grip.fit(original,'reload'),original)

    def test_folded_reach(self):
        src=sample()
        before=rear_grip.error(src)
        self.assertAlmostEqual(np.linalg.norm(before[0]),6.)
        with patch.object(rear_grip,'safe',return_value=True):
            dst=rear_grip.fit(src,'reload')
        self.assertIsNot(src,dst)
        self.assertLess(np.abs(rear_grip.error(dst)).max(),1.e-6)
        np.testing.assert_array_equal(before,rear_grip.error(src))
        self.assertNotIn('trigger_refit',src.meta)
        self.assertIs(rear_grip.fit(dst,'reload'),dst)
        for p,q in zip(src.poses,dst.poses):
            for name in ('clavicleR','palmL','elbowL','neck','pelvis'):
                np.testing.assert_array_equal(q.at(name),p.at(name))
            np.testing.assert_array_equal(q.weapon,p.weapon)
            np.testing.assert_array_equal(q.weaponR,p.weaponR)
            np.testing.assert_array_equal(q.rot('palmR'),p.rot('palmR'))
            old=q.p.copy()
            q.fk()
            np.testing.assert_allclose(q.p,old,atol=1.e-6)
        a,b=dst.poses[0],dst.poses[-1]
        self.assertLess(np.linalg.norm(a.at('elbowR')-b.at('elbowR')),.18)

    def test_aim_and_recoil_keep_the_same_stock_and_wrist_orientation(self):
        for style in ('aim','fire'):
            src=sample(5.5,name=style+'_sniper')
            src.loop=style=='aim'
            with patch.object(rear_grip,'safe',return_value=True):
                dst=rear_grip.fit(src,style,reserve=11.)
            self.assertIsNot(src,dst)
            self.assertAlmostEqual(dst.meta['trigger_refit']['reserve_cm'],.24)
            self.assertLess(np.max(np.abs(rear_grip.error(dst))),1.e-6)
            for old,new in zip(src.poses,dst.poses):
                np.testing.assert_array_equal(old.weapon,new.weapon)
                np.testing.assert_array_equal(old.weaponR,new.weaponR)
                np.testing.assert_array_equal(old.at('palmL'),new.at('palmL'))
                np.testing.assert_array_equal(old.rot('wristR'),new.rot('wristR'))
            with patch.object(rear_grip,'safe',return_value=False):
                self.assertIs(src,rear_grip.fit(src,style))
            good=sample(0.,name=src.name)
            self.assertIs(good,rear_grip.fit(good,style,reserve=11.))

    def camera(self,amount):
        p=sample(amount).poses[0]
        p.a.shape_grip=True
        self.enterContext(patch('palmfit.glove',return_value=(np.zeros(3),np.eye(3))))
        return p

    def test_reference_fits_inner_limit_without_moving_stock(self):
        p=self.camera(5.5)
        with patch('clearance.gap',return_value=2.),patch.object(rear_grip,'sleeve_clearance',
                side_effect=[-.1,-1.1,.1]):
            q=rear_grip.reference(p,2)
        self.assertIsNot(q,p)
        self.assertAlmostEqual(np.linalg.norm(p.at('palmR')-p.weapon),5.5)
        np.testing.assert_allclose(q.at('palmR'),p.weapon,atol=1e-6)
        np.testing.assert_array_equal(q.weaponR,p.weaponR)
        np.testing.assert_array_equal(q.rot('palmR'),p.rot('palmR'))
        np.testing.assert_array_equal(q.at('palmL'),p.at('palmL'))
        prior=q.p.copy()
        q.fk()
        np.testing.assert_allclose(q.p,prior,atol=1.e-6)

    def test_clean_plates_and_new_intersections_are_untouched(self):
        healthy=self.camera(0.)
        blocked=self.camera(4.)
        with patch('clearance.gap',return_value=.5),patch.object(rear_grip,'sleeve_clearance',
                side_effect=[.05]+[-1.]*8) as check:
            self.assertIs(rear_grip.reference(healthy,2),healthy)
            self.assertEqual(check.call_count,0)
            self.assertIs(rear_grip.reference(blocked,2),blocked)
        blocked.a.shape_grip=False
        self.assertIs(rear_grip.reference(blocked,2),blocked)

    def test_cheek_clearance_changes_only_neck_and_head(self):
        p=self.camera(0.)
        with patch('clearance.gap',side_effect=[-1.,-.4,.2]),patch.object(
                rear_grip,'sleeve_clearance',return_value=.5):
            q=rear_grip.reference(p,4)
        self.assertIsNot(q,p)
        self.assertGreater(np.linalg.norm(p.at('head')-q.at('head')),.01)
        for n in p.a.names:
            if n not in ('head','neck'):
                np.testing.assert_array_equal(p.at(n),q.at(n))
                np.testing.assert_array_equal(p.rot(n),q.rot(n))
        with patch('clearance.gap',return_value=-1.),patch.object(
                rear_grip,'sleeve_clearance',return_value=.5):
            self.assertIs(rear_grip.reference(p,4),p)

    def test_motion_or_sleeve_rejection_is_atomic(self):
        src=sample()
        before=src.matrices()
        with patch.object(rear_grip,'safe',return_value=False) as validate:
            self.assertIs(src,rear_grip.fit(src,'reload'))
            validate.assert_called_once()
        for old,new in zip(before,src.matrices()):np.testing.assert_array_equal(old,new)

    def test_reserve_a_bend_only_for_unequal_carry(self):
        src=sample(0.,name='carry_smg')
        with patch.object(rear_grip,'safe',return_value=True):
            self.assertIs(src,rear_grip.fit(src,'study'))
            edited=rear_grip.fit(src,'carry')
            self.assertIsNot(src,edited)
            self.assertLess(np.abs(rear_grip.error(edited)).max(),1.e-6)
            self.assertGreater(edited.meta['trigger_refit']['reserve_cm'],9.)

    def test_reject_huge_or_uncalibrated(self):
        for src in [sample(32.),sample(.5,False),sample()]:
            if np.isclose(np.linalg.norm(rear_grip.error(src)[0]),6.):src.meta={}
            self.assertIs(src,rear_grip.fit(src,'reload'))
            self.assertIs(src,rear_grip.fit(src,'aim'))
        raw=sample(0.)
        raw.actor.kind='radial'
        self.assertIs(raw,rear_grip.fit(raw,'carry'))

    def test_project_outer_after_shoulder_reposition(self):
        n=32
        cp=np.zeros((n,3))
        sp=cp+[0,22,0]
        ep=sp+[10,9,-8]
        wrist=sp+[45,4,1]
        S,E=rear_grip.project(cp,sp,ep,wrist,(22.,21.,20.),1.5,48,False)
        for arr,goal in ((S,22.),(E-S,21.),(wrist-E,20.)):
            np.testing.assert_allclose(rear_grip.length(arr),goal,atol=1.e-6)
        with self.assertRaises(ValueError):
            rear_grip.project(cp,sp,ep,wrist*3,(22.,21.,20.),1.5,48,False)


if __name__=='__main__':unittest.main()
