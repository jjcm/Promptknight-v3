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


def snap(half=19.,arm=34.,amplitude=2.5,n=72):
    """Two hands follow the same sudden dip on an ordinary biped."""
    from timing import Motion
    sample=clip_for(np.zeros(n),half=half,arm=arm)
    a=sample.actor
    a.aux=dict(rear_mount={})
    clip=Motion(a,'swap',sample.poses,.61,False,{},gun=2)
    dz=amplitude*np.exp(-.5*((np.arange(n)-.5*n)/1.15)**2)
    shift=np.zeros((n,3))
    shift[:,2]=-dz
    for i,p in enumerate(clip.poses):
        p.weapon=np.array([52.,0.,111.])+shift[i]
        for side,s in [('R',1.),('L',-1.)]:
            p.point('shoulder'+side,pose.rz(-.80*s))
            p.point('elbow'+side,pose.rz(-2.65*s))
        p.fk()
    xyz=clip.matrices()[0]
    for side in 'RL':
        keys=[k+side for k in ('clavicle','shoulder','elbow','wrist')]
        orig=[xyz[:,a.index[name]] for name in keys]
        shoulder,elbow,tip=short_reach.project(*orig,np.zeros((n,n-1)),shift)
        after=(orig[0],shoulder,elbow,tip)
        for i,p in enumerate(clip.poses):
            for j,name in enumerate(keys[:3]):
                before_axis=orig[j+1][i]-orig[j][i]
                after_axis=after[j+1][i]-after[j][i]
                p.point(name,pose.axis(before_axis,after_axis)@p.rot(name))
            p.fk()
    return clip


class ShortReach(unittest.TestCase):
    def test_refit_of_rejected_shots_only(self):
        from unittest.mock import patch
        import bracing,inspect_motion
        row=dict(angular_step_degrees={'max':8.6},angular_speed_degrees={'max':650.},
                 prop_accel_cm_per_60hz_step2={'max':1.54},rear_grip_error_cm={'max':0.},
                 fore_grip_distance_cm={'max':0.},face_gap_cm=2.,gear_floor_cm=70.)
        failed=dict(row,angular_step_degrees={'max':59.},prop_accel_cm_per_60hz_step2={'max':22.6})
        slip=dict(row,rear_grip_error_cm={'max':2.73})
        angle=np.linspace(-.61,1.47,22)
        shot=clip_for(angle)
        shot.duration=.28
        shot.loop=False
        shot.gun=1
        raw=short_reach.rehearsal(shot,'fire')
        def test(reports,style='fire',distance=.0,raw=raw):
            frames=[]
            def fit(c):
                frames.append(c)
                self.assertIs(c.actor,shot.actor)
                self.assertIsNot(c,raw)
                self.assertEqual(c.duration,raw.duration)
                for old,p in zip(raw.poses,c.poses):
                    np.testing.assert_array_equal(p.p[0],old.p[0])
                    for name in ('elbowR','elbowL','wristR','wristL'):
                        np.testing.assert_array_equal(p.rot(name),old.rot(name))
                    lengths=np.linalg.norm(p.p[1:]-p.p[p.a.parent[1:]],axis=1)
                    np.testing.assert_allclose(lengths,np.linalg.norm(p.a.rel[1:],axis=1),atol=1.e-8)
            def stock(c):
                return SimpleNamespace(ids=range(123),near=lambda:np.array([distance if c is not shot else 0.]))
            with patch.object(inspect_motion,'audit',side_effect=reports),patch.object(bracing,'Frame',stock):
                result=short_reach.regrip(shot,raw,style,fit)
            return result,len(frames)
        self.assertEqual(test([row])[1],0)
        saved,n=test([failed,row])
        self.assertEqual(n,1)
        self.assertEqual(saved.meta['shoulder_refit']['step_deg'],[59.,8.6])
        saved,n=test([slip,slip,row],'swap')
        self.assertEqual(n,2)
        self.assertEqual(saved.meta['shoulder_refit']['rear_cm'],[2.73,0.])
        self.assertIs(test([failed,failed,slip])[0],shot)
        self.assertIs(test([failed,row,row],distance=-2.)[0],shot)
        self.assertIs(test([failed,dict(row,face_gap_cm=-3.),slip])[0],shot)
        for frame,yaw in zip(raw.poses,angle):frame.point('pelvis',pose.rz(yaw))
        self.assertEqual(test([failed])[1],0)
        self.assertNotIn('shoulder_refit',shot.meta)
        for style in ('reload','carry','aim','ready'):self.assertIsNone(short_reach.rehearsal(shot,style))
        shot.loop=True
        self.assertIsNone(short_reach.rehearsal(shot,'fire'))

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

    def test_dense_swap_resolves_only_inside_existing_hand_budget(self):
        from fair import operators
        n=72
        lock=(True,)+(False,)*(n-2)+(True,)
        q=np.tile([52.,20.,97.],(n,1))
        q[:,2]+=7.5*np.exp(-.5*((np.arange(n)-36)/1.7)**2)
        def accel(p):return np.linalg.norm(np.diff(p,n=2,axis=0),axis=1).max()*(138./60.)**2
        first=operators(n,False,1.5,lock)[1]@np.diff(q,axis=0)
        self.assertGreater(accel(q),9.)
        self.assertGreater(accel(q+first),4.)
        shift=short_reach.swap_shift(q,lock,138.,2.8)
        self.assertIsNotNone(shift)
        np.testing.assert_allclose(shift[[0,-1]],0.,atol=1.e-12)
        self.assertLessEqual(np.linalg.norm(shift,axis=1).max(),2.8)
        self.assertLess(accel(q+shift),4.)
        self.assertIsNone(short_reach.swap_shift(q,lock,138.,1.5))
        np.testing.assert_allclose(short_reach.swap_shift(q,lock,120.,2.8),first)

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

    def test_backpack_swap_preserves_both_contacts_and_endpoints(self):
        from unittest.mock import patch
        import bracing,clearance
        with patch.object(bracing,'Frame') as hull,patch.object(clearance,'gap',return_value=6.):
            hull.return_value.ids=np.arange(110)
            hull.return_value.near.return_value=np.array([.12])
            for half,arm in ((19.,34.),(24.,25.),(27.,17.)):
                with self.subTest(half=half):
                    clip=snap(half,arm,3.1)
                    a=clip.actor
                    ids=[a.index[k+s] for s in 'RL' for k in ('wrist','palm')]
                    self.assertFalse(short_reach.wide(a))
                    def states():
                        p,r=clip.matrices()
                        gun=np.stack([f.weapon for f in clip.poses])
                        return p,r,gun,p[:,ids]-gun[:,None]
                    p,r,g,contact=states()
                    short_reach.settle(clip)
                    new,turn,gun,after=states()
                    acc=clip.meta['arm_recovery']['acceleration']
                    self.assertGreater(acc[0],4.)
                    self.assertLess(acc[1],4.)
                    np.testing.assert_allclose(after,contact,atol=1.e-6)
                    np.testing.assert_array_equal(turn[:,ids],r[:,ids])
                    np.testing.assert_array_equal(new[:,0],p[:,0])
                    for x,y in ((new,p),(turn,r),(gun,g)):
                        np.testing.assert_array_equal(x[[0,-1]],y[[0,-1]])
                    self.assertLessEqual(np.linalg.norm(gun-g,axis=1).max(),.016*a.h)
                    for t,parent in enumerate(a.parent):
                        if t:
                            length=lambda x:np.linalg.norm(x[:,t]-x[:,parent],axis=1)
                            np.testing.assert_allclose(length(p),length(new),atol=1.e-7)

    def test_regular_swap_keeps_original_when_clear_or_obstructed(self):
        from unittest.mock import patch
        import bracing,clearance
        for case in ('clear','reload','drape','case','obstructed'):
            with self.subTest(case=case):
                clip=snap(amplitude=1. if case=='clear' else 3.)
                if case=='drape':clip.actor.aux['drape']={}
                if case=='case':clip.actor.aux['torso']=dict(case=True)
                if case=='reload':clip.name='reload'
                def state():return (*clip.matrices(),np.stack([f.weapon for f in clip.poses]))
                prior=state()
                with patch.object(bracing,'Frame') as hull,patch.object(clearance,'gap',return_value=6.):
                    hull.return_value.ids=np.arange(110)
                    hull.return_value.near.side_effect=[np.array([.12]),np.array([-.2])]
                    short_reach.settle(clip)
                    self.assertEqual(hull.call_count,2 if case=='obstructed' else 0)
                self.assertNotIn('arm_recovery',clip.meta)
                for old,new in zip(prior,state()):np.testing.assert_array_equal(old,new)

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
