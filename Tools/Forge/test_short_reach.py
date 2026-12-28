"""Verify the reach correction without camera models or player captures."""
from types import SimpleNamespace
import unittest

import numpy as np
import short_reach
import pose


def clip_for(yaw,half=40.,arm=16.,case=False):
    a=object.__new__(pose.Actor)
    a.names=[]
    a.index={}
    a.parent=[]
    a.p=[]
    a.kind='biped'
    a.h=178.
    a.aux=dict(torso=dict(width=half,case=case))
    def add(name,parent,p):
        a.index[name]=len(a.names)
        a.names.append(name)
        a.parent.append(a.index[parent])
        a.p.append(p)
    add('pelvis','pelvis',[0,0,72.])
    add('waist','pelvis',[0,0,84.])
    add('chest','waist',[1,0,100.])
    add('neck','chest',[1,0,123.])
    add('head','neck',[2,0,144.])
    for side,sign in [('R',1.),('L',-1.)]:
        add('clavicle'+side,'chest',[0,sign*6,111.])
        add('shoulder'+side,'clavicle'+side,[0,sign*half,111.])
        add('elbow'+side,'shoulder'+side,[0,sign*(half+arm),111.])
        add('wrist'+side,'elbow'+side,[0,sign*(half+2*arm),111.])
        add('palm'+side,'wrist'+side,[0,sign*(half+2*arm+5.),111.])
    a.p=np.array(a.p)
    a.parent=np.array(a.parent)
    a.rel=a.p-a.p[a.parent]
    shot=SimpleNamespace(actor=a,poses=[],meta={},gun=0)
    for angle in yaw:
        p=pose.Pose(a)
        for name in a.names:
            if name.startswith(('pelvis','waist','head')):continue
            p.point(name,pose.rz(angle)@pose.ry(.19))
        p.fk()
        shot.poses.append(p)
    return shot


class ShortReach(unittest.TestCase):
    def test_preserve_aim_pitch_lengths_and_loop(self):
        yaw=np.linspace(-1.4,.98,33)
        for style in ('study','ready','reload'):
            clip=clip_for(np.r_[yaw,yaw[::-1]])
            a=clip.actor
            original=[(p.rot('head').copy(),p.rot('chest')[2].copy(),p.at('pelvis').copy()) for p in clip.poses]
            short_reach.align(clip,style)
            self.assertGreater(clip.meta['reach_yaw_deg'],65.)
            angles=[]
            for f,(head,vertical,root) in zip(clip.poses,original):
                np.testing.assert_array_equal(root,f.at('pelvis'))
                np.testing.assert_array_equal(head,f.rot('head'))
                np.testing.assert_allclose(vertical,f.rot('chest')[2])
                lengths=np.linalg.norm(f.p-f.p[a.parent],axis=1)
                np.testing.assert_allclose(lengths,np.linalg.norm(a.rel,axis=1))
                span=f.at('clavicleR')-f.at('clavicleL')
                angles.append(np.arctan2(-span[0],span[1]))
            self.assertGreater(min(angles),-.201)
            self.assertLess(max(abs(np.diff(angles))),.08)
            np.testing.assert_array_equal(clip.poses[0].p,clip.poses[-1].p)

    def test_aim_moves_lead_shoulder_without_changing_recoil(self):
        yaw=np.linspace(-.02,.27,32)
        c=clip_for(yaw)
        c.gun=3
        original=np.stack([row.rot('head') for row in c.poses])
        short_reach.align(c,'fire')
        span=np.stack([r.at('clavicleR')-r.at('clavicleL') for r in c.poses])
        corrected=np.arctan2(-span[:,0],span[:,1])
        np.testing.assert_allclose(np.diff(corrected),np.diff(yaw),atol=1.e-9)
        self.assertGreater(np.median(corrected),.59)
        np.testing.assert_array_equal(original,np.stack([row.rot('head') for row in c.poses]))

    def test_project_preserves_lengths_fixed_grip_and_endpoints(self):
        from fair import operators
        n=31
        cp=np.zeros((n,3))
        t=np.linspace(0.,np.pi,n)
        pivot=np.column_stack((np.sin(t*.4),np.cos(t*.4),np.zeros(n)))
        sp=cp+22.*pivot
        ep=sp+[5.,4.,-14.]
        wp=ep+[16.,-3.,0.]
        change=operators(n,False,1.2,(True,)+(False,)*(n-2)+(True,))[1]
        shift=np.zeros_like(wp)
        shift[13:19,1]=.55
        s,e,w=short_reach.project(cp,sp,ep,wp,change,shift)
        for orig,result in zip((sp,ep,wp),(s,e,w)):
            np.testing.assert_array_equal(result[[0,-1]],orig[[0,-1]])
        for src,dst in [(sp-cp,s-cp),(ep-sp,e-s),(wp-ep,w-e)]:
            np.testing.assert_allclose(np.linalg.norm(src,axis=1),np.linalg.norm(dst,axis=1))
        np.testing.assert_allclose(w,wp+shift)
        for dx in [cp-wp,np.full_like(wp,400.)]:
            with self.assertRaises(ValueError):short_reach.project(cp,sp,ep,wp,change,dx)

    def test_limited_elbow_reversal_keeps_wrist_and_rolls_back_new_contact(self):
        import bracing
        from unittest.mock import patch
        from scipy.spatial.transform import Rotation
        from timing import Motion
        sample=clip_for(np.zeros(51))
        clip=Motion(sample.actor,'reload_smg',sample.poses,50./60.,False,{},gun=1)
        a=clip.actor
        a.face_pts=np.zeros((1,3))
        for i,f in enumerate(clip.poses):
            f.weapon=np.array([70.,30.,95.])
            for side,s in [('R',1.),('L',-1.)]:
                f.point('shoulder'+side,pose.rz(-.72*s))
                f.point('elbow'+side,pose.rz(-2.65*s))
                f.fk()
            if i==25:
                axis=pose.unit(f.at('wristR')-f.at('shoulderR'))
                turn=Rotation.from_rotvec(.22*axis).as_matrix()
                for key in ('shoulderR','elbowR'):f.point(key,turn@f.rot(key))
                f.fk()
        pos,rot=clip.matrices()
        wrists=[a.index[x+s] for s in 'RL' for x in ('palm','wrist')]
        # A newly obstructed body must reject a candidate even if every
        # angular measurement improved.
        with patch.object(bracing,'Frame') as guard:
            guard.return_value.ids=np.arange(100)
            guard.return_value.near.side_effect=[np.array([.011]),np.array([-.4])]
            short_reach.settle(clip)
            self.assertEqual(guard.return_value.near.call_count,2)
            self.assertNotIn('arm_recovery',clip.meta)
            p,r=clip.matrices()
            np.testing.assert_array_equal(pos,p)
            np.testing.assert_array_equal(rot,r)
            guard.return_value.near.side_effect=[np.array([.011]),np.array([.1])]
            short_reach.settle(clip)
        before,after=clip.meta['arm_recovery']['risk']
        self.assertGreater(before,1.)
        self.assertLess(after,1.)
        p,r=clip.matrices()
        np.testing.assert_array_equal(r[[0,-1]],rot[[0,-1]])
        np.testing.assert_array_equal(p[[0,-1]],pos[[0,-1]])
        np.testing.assert_allclose(p[:,wrists],pos[:,wrists],atol=1.e-6)
        np.testing.assert_array_equal(r[:,wrists],rot[:,wrists])

    def test_leave_regular_reach_and_other_tracks_alone(self):
        for options,style,angle in [({'half':31.},'study',-1.),
                                     ({'case':True},'ready',-1.),
                                     ({},'study',.5)]+[({},name,-1.) for name in ('fire','aim','swap','carry')]:
            clip=clip_for([angle],**options)
            frame=clip.poses[0]
            before=frame.p.copy(),frame.r.copy()
            short_reach.align(clip,style)
            self.assertFalse(clip.meta)
            np.testing.assert_array_equal(before[0],frame.p)
            np.testing.assert_array_equal(before[1],frame.r)


if __name__=='__main__':unittest.main()
