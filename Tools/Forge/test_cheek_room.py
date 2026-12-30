"""Two-arm stock tests, entirely synthetic. No captured player data."""
from copy import deepcopy
import unittest
from unittest.mock import patch

import numpy as np

import cheek_room as cheek
import pose
from test_short_reach import clip_for
from timing import Motion


def sample(name='aim_sniper',actor=None):
    a=actor or clip_for([],half=16.,arm=16.).actor
    a.face_pts=np.array([[30.,y,0.] for y in range(-35,36,5)])
    poses=[]
    for t in np.linspace(0.,2*np.pi,32,endpoint=False):
        q=pose.Pose(a)
        q.root([np.cos(t),0.,np.sin(t)])
        for side,theta in [('L',(1.23,2.2,2.3)),('R',(-.55,-2.6,-2.5))]:
            for name0,angle in zip(('shoulder','elbow','wrist'),theta):
                q.point(name0+side,pose.rz(angle))
        q.fk()
        q.mount(4,q.at('palmR')+[1.,-4.,2.],pose.I,.54)
        poses.append(q)
    seats=[(q.at('palm'+side)-q.weapon).tolist() for side in 'RL']
    return Motion(a,name,poses,.68,not name.startswith('fire_'),dict(grips_cm=seats),gun=4)


def contact(c):
    return np.array([[(p.at('palm'+side)-p.weapon)@p.weaponR for side in 'RL'] for p in c.poses])


class Room(unittest.TestCase):
    def test_measured_width_and_reach_required(self):
        src=sample()
        self.assertTrue(cheek.eligible(src))
        for field,value in [('case',31.),('wing_mount',20.),('close_hold',23.)]:
            with patch.dict(src.actor.aux['torso'],{field:value}):
                self.assertFalse(cheek.eligible(src))
        with patch.dict(src.actor.aux,{'handFans':{'R':True}}):
            self.assertFalse(cheek.eligible(src))
        src.actor.face_pts*=.71
        self.assertFalse(cheek.eligible(src))
        with patch.object(cheek.steady,'profile',side_effect=AssertionError):
            self.assertIs(cheek.fit([src])[0],src)

    def test_both_actual_hands_follow_their_own_station(self):
        raw=sample()
        seats=deepcopy(raw.meta['grips_cm'])
        travel=np.array([2.,1.,.25])
        out=cheek.candidate(raw,.16,np.array([3.,2.,-.8]),travel)
        self.assertEqual(out.duration,raw.duration)
        self.assertEqual(raw.meta['grips_cm'],seats)
        self.assertGreater(np.linalg.norm(out.poses[0].weapon-raw.poses[0].weapon),1.)
        before,after=contact(raw),contact(out)
        np.testing.assert_allclose(after[:,0],before[:,0],atol=1.e-6)
        np.testing.assert_allclose(after[:,1],before[:,1]-travel,atol=1.e-6)
        np.testing.assert_allclose(out.meta['grips_cm'],after[0],atol=1.e-6)
        for p,q in zip(raw.poses,out.poses):
            np.testing.assert_array_equal(p.weaponR,q.weaponR)
            self.assertEqual(p.weaponS,q.weaponS)
            for k in ['pelvis','wristR','palmR','wristL','palmL']:
                np.testing.assert_array_equal(p.rot(k),q.rot(k))
            r=q.p.copy()
            q.fk()
            np.testing.assert_allclose(q.p,r,atol=1.e-7)
            for j,parent in enumerate(q.a.parent[1:],1):
                self.assertAlmostEqual(np.linalg.norm(q.p[j]-q.p[parent]),np.linalg.norm(q.a.rel[j]))

    def test_secondary_stops_before_trigger_and_never_moves_for_reloads(self):
        c=sample()
        rail=cheek.rail(c)
        self.assertGreater(rail[0],0.)
        self.assertGreaterEqual(c.meta['grips_cm'][1][0]-rail[0],.54*6.-1.e-5)
        c.name='reload_sniper'
        for turn,offset,travel,*lean in cheek.stances(c):
            np.testing.assert_array_equal(travel,np.zeros(3))
        c.name='aim_sniper'
        c.meta['grips_cm'][1][0]=1.
        with self.assertRaises(ValueError):cheek.rail(c)
        c.gun=0
        np.testing.assert_array_equal(cheek.rail(c),np.zeros(3))

    def test_running_look_keeps_arm_and_neck_still(self):
        c=sample('carry_sniper')
        out=cheek.candidate(c,*list(cheek.stances(c))[1])
        for p,q in zip(c.poses,out.poses):
            np.testing.assert_allclose(p.p,q.p)
            self.assertGreater(np.linalg.norm(p.rot('head')-q.rot('head')),.1)
            for j in ('neck','waist','clavicleR','elbowR','wristR','palmL'):
                np.testing.assert_array_equal(p.rot(j),q.rot(j))
            np.testing.assert_array_equal(p.weapon,q.weapon)

    def test_skin_follows_the_nearest_material_on_each_frame(self):
        class Ball:
            start=np.full(3,-8.)
            shape=np.array([17]*3)
            step=1.
            def __call__(self,xyz):return np.linalg.norm(xyz,axis=1)-1.
        c=sample()
        a=c.actor
        # Positions match the gun only at the start. The sampled sleeve
        # vertex passes into the central sphere halfway through the clip.
        q=c.poses[0]
        v=np.array([[2.,0.,0.],[3.,0.,0.],[4.,0.,0.],[0.,4.,0.],[0.,0.,3.]])
        j=np.array([a.index[k] for k in ('head','neck','chest','elbowR','elbowL')])
        points=((q.weapon+v*q.weaponS-q.p[j])[:,None,:]@q.r[j])[:,0,:]+a.p[j]
        a.m=dict(v=points.astype('f'),joints=np.repeat(j[:,None],4,axis=1),
                 weights=np.tile(np.array([1,0,0,0],dtype='f'),(len(j),1)))
        c.poses[16].p[j[3]]-=v[3]*q.weaponS
        with patch('bracing.field',return_value=Ball()):
            profile=cheek.surface(c)
        self.assertEqual(profile.shape,(32,4))
        np.testing.assert_allclose(profile[0],np.array([1.,2.,3.,2.])*.54,atol=1.e-4)
        self.assertEqual(profile[:,2].argmin(),16)
        self.assertAlmostEqual(profile[16,2],-.54,places=4)

    def test_unobstructed_hold_needs_no_contact_grid(self):
        c=sample('carry_smg')
        with patch.object(cheek.steady,'profile',return_value=np.array([[.4,1.3]])),\
             patch.object(cheek,'surface',side_effect=AssertionError):
            self.assertIs(cheek.finish([c])[0],c)

    def test_aim_and_recoil_must_both_pass(self):
        aim=sample()
        fire=sample('fire_sniper',aim.actor)
        def gap(c):
            return np.full(
                (len(c.poses),2),-1.5 if c is aim or c is fire else .5)
        def shell(c):
            return np.ones((len(c.poses),4))
        with patch.object(cheek.steady,'profile',side_effect=gap),patch.object(
                cheek,'surface',side_effect=shell),patch.object(cheek,'stable',side_effect=lambda c:c.loop):
            a,b=cheek.finish([aim,fire])
            self.assertIs(a,aim)
            self.assertIs(b,fire)
        with patch.object(cheek.steady,'profile',side_effect=gap),patch.object(
                cheek,'surface',side_effect=shell),patch.object(cheek,'stable',return_value=True):
            a,b=cheek.finish([aim,fire])
            self.assertEqual(a.meta['cheek_room'],b.meta['cheek_room'])
            self.assertEqual(cheek.finish([a,b])[0].meta,a.meta)
            self.assertIs(cheek.finish([aim])[0],aim)
            self.assertNotIn('cheek_room',aim.meta)

    def test_face_cannot_be_fixed_at_expense_of_a_sleeve(self):
        raw=sample('sniper')
        def surface(c):
            d=np.ones((32,4))
            if c is not raw:d[6,2]=-.45
            return d
        with patch.object(cheek.steady,'profile',side_effect=lambda c:np.array([-2. if c is raw else 2.])),\
             patch.object(cheek,'surface',side_effect=surface),patch.object(cheek,'stable',return_value=True):
            self.assertIs(cheek.finish([raw])[0],raw)


if __name__=='__main__':unittest.main()
