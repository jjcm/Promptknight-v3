"""Exercise the narrow three-contact guard with generated points. No user assets."""
import json
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import numpy as np

import fitcheck,fit_receipt,pose,rear_contact as rear,sleeve_fit,timing

STRETCH='no widespread stretching'


def patches():
    rng=np.random.default_rng(871)
    boot=rng.uniform([.022,.067,0.],[.207,.216,.145],(3800,3))
    tail=rng.uniform([-.33,-.061,.002],[-.088,.063,.144],(3800,3))
    return boot,boot*[1.,-1.,1.],tail


class Ground(unittest.TestCase):
    def test_two_bands_and_symmetric_front_pair(self):
        a,b,c=patches()
        points=np.vstack([a,b,c])
        self.assertAlmostEqual(rear.footprints(points),.1145,delta=.003)
        self.assertAlmostEqual(rear.footprints(points[::-1]),.1145,delta=.003)
        # Missing, one thin decal, side appendage, fourth boot, skewed boots,
        # tall shift between bands, an attached film and an out-of-frame point.
        connected=np.random.default_rng(42).uniform([.068,-.09,0.],[.11,.09,.139],(2300,3))
        for group in ([a,b],[a,b,c[c[:,2]<.035]],[a,b,c+[0.,-.11,0.]],
                      [a,b,c,c+[0.,.31,0.]],[a,b+[.045,0.,0.],c],
                      [a,b,c[c[:,2]<.07],c[c[:,2]>=.07]-[.075,0.,0.]],
                      [points,connected],[points,[[1.,0.,.1]]]):
            self.assertIsNone(rear.footprints(np.vstack(group)))

    def test_requires_both_short_forearms_and_misplaced_ankle(self):
        a=SimpleNamespace(kind='biped',aux=dict(torso=dict(seam=25.),hipZ=30.),spec={},h=100.,
                          length=lambda n:2. if n.startswith('wrist') else 13.,
                          at=lambda n:[-9. if n=='ankleL' else 0.])
        self.assertTrue(rear.suspect(a))
        for tag in ('rear_mount','drape','collar','centaur','low_tail','claws'):
            a.aux[tag]=True
            self.assertFalse(rear.suspect(a))
            del a.aux[tag]
        for tag in ('hanging','case','breast','wing_mount','hinges'):
            a.aux['torso'][tag]=True
            self.assertFalse(rear.suspect(a))
            del a.aux['torso'][tag]
        a.spec={'landmarks':{'head':True}}
        self.assertFalse(rear.suspect(a))
        a.spec={}
        a.length=lambda n:1. if n=='wristR' else 14.
        self.assertFalse(rear.suspect(a))
        a.length=lambda n:2. if n.startswith('wrist') else 13.
        a.at=lambda n:[0.]
        self.assertFalse(rear.suspect(a))

    def test_planted_feet_keep_toe_ratio_and_central_weight(self):
        a=SimpleNamespace(size=[70,80,100],names=['pelvis','ankleR','toeR','ankleL','toeL','kneeL'])
        points=np.array([[-36,3,0],[3,10,.3],[-6,-10,1.3],[4,-11,16],[-22,-2,40]])
        weights=np.zeros((5,6))
        weights[:,5]=1.
        weights[1]=[.2,.2,.6,0,0,0]
        out=rear.seat(a,points,weights)
        np.testing.assert_allclose(out.sum(1),1.)
        self.assertGreaterEqual(out.min(),0.)
        np.testing.assert_allclose(out[1],[0,.25,.75,0,0,0])
        np.testing.assert_allclose(out[:,[0,3,5]],[[1,0,0],[0,0,0],[0,1,0],[0,0,1],[0,0,1]])


def prime(tmp):
    a=pose.Actor.__new__(pose.Actor)
    a.kind='biped'
    a.aux={'torso':{'rear_center':10.}}
    a.h=100.
    a.names=['pelvis']
    a.index={'pelvis':0}
    a.p=np.array([[0.,0.,30.]])
    a.parent=np.array([-1])
    a.rel=a.p.copy()
    a.folder=Path(tmp)
    pts=np.random.default_rng(91).uniform([-44.,-5.8,.3],[-28.,5.8,18.],(510,3))
    a.m=dict(v=pts,n=np.zeros_like(pts),joints=np.zeros((len(pts),4),np.int32),
             weights=np.tile([1.,0.,0.,0.],(len(pts),1)))
    poses=[pose.Pose(a) for i in range(50)]
    for i,q in enumerate(poses):
        q.p[0,2]-=5.+3.*np.cos(2*np.pi*i/len(poses))
    return timing.Motion(a,'walk',poses,.9,True,{})


class Export(unittest.TestCase):
    def test_extra_joint_stays_out_of_tracking_and_clears_floor(self):
        with tempfile.TemporaryDirectory() as temp:
            raw=prime(temp)
            before=raw.actor.deform(raw.poses[0])['v'][:,2].min()
            self.assertLess(before,-7.)
            for sample in range(2):
                final=rear.articulated(raw)
                self.assertEqual(final.actor.names,['pelvis','brush'])
                self.assertEqual(raw.actor.names,['pelvis'])
                self.assertIs(final.poses[0].a,final.actor)
                self.assertIs(raw.poses[0].a,raw.actor)
                for name in ('weights','joints'):
                    self.assertFalse(np.shares_memory(raw.actor.m[name],final.actor.m[name]))
                self.assertEqual(0,int(raw.actor.m['joints'].max()))
                self.assertEqual(1,int(final.actor.m['joints'].max()))
                for q in final.poses:
                    self.assertGreater(final.actor.deform(q)['v'][:,2].min(),1.1)
                self.assertAlmostEqual(before,raw.actor.deform(raw.poses[0])['v'][:,2].min())

    def test_every_gait_frame_counts_after_rounding(self):
        import production_quality as gate
        a=SimpleNamespace(index={'brush':1})
        clips={name:{'poses':[name]*37} for name in gate.TRACKS}
        gaps={'walk':-5.001,'reverse':-5.,'sprint':-1.51,'left':-1.5}
        def all_frames(actor,poses,quantize):
            self.assertEqual(len(poses),37)
            return poses,None
        def floor(actor,p,r):
            out=np.zeros((len(p),3))
            out[-2,2]=gaps.get(p[0],0.)
            return out
        with patch('inspect_motion.packet_actor',return_value=a),\
             patch('inspect_motion.packet_review',return_value=dict(warnings=['walk'],blockers=['walk'])),\
             patch('inspect_motion.packet_transforms',side_effect=all_frames),patch('envelope.sweep',side_effect=floor):
            review=rear.verify_packet(a,clips,None)
            self.assertEqual(set(review['floor_cm']),gate.GAITS|{'idle'})
            self.assertEqual(review['blockers'],['walk'])
            self.assertEqual(review['warnings'],['reverse','sprint'])
            gaps['idle']=np.nan
            with self.assertRaisesRegex(ValueError,'floor'):rear.verify_packet(a,clips,None)
        del clips['idle']
        with self.assertRaisesRegex(ValueError,'motion'):rear.verify_packet(a,clips,None)

    def test_flat_or_reserved_surface_does_not_get_a_hinge(self):
        with tempfile.TemporaryDirectory() as temp:
            a=prime(temp).actor
            a.m['weights'][:]=[.67,.11,.11,.11]
            self.assertIsNone(rear.brush(a))
            a.m['weights'][:]=[1.,0.,0.,0.]
            a.m['v'][:,1]=0.
            self.assertIsNone(rear.brush(a))


def report(peak=20.,passed=True):
    return dict(kind='biped',key='qa',accepted=passed,checks={STRETCH:passed},tests=[dict(max=peak)])


class Safety(unittest.TestCase):
    def test_ignore_clean_finished_or_imported(self):
        with tempfile.TemporaryDirectory() as tmp,patch('pose.Actor',side_effect=AssertionError('read')):
            path=Path(tmp)
            for data in (report(11.99),report(21.,False),dict(report(),kind='crawler'),dict(report(),tests=[])):
                self.assertIsNone(rear.challenge('qa',path,data,None))
            self.assertIsNone(rear.challenge('qa_meshy',path,report(),None))
            for name in ('anchors.npz','body.bin','body.version'):
                (path/name).touch()
                self.assertIsNone(rear.challenge('qa',path,report(),None))
                (path/name).unlink()
            def received(k,p):
                (p/'fitcheck.json').write_text(json.dumps(report()))
                return True
            with patch.object(fitcheck,'probe',received),patch.object(rear,'challenge') as check:
                self.assertTrue(fitcheck.initial('qa',path,transfer=True))
                check.assert_not_called()

    def test_offset_is_decisive_and_all_three_new_sets_are_required(self):
        for mode in ('clean','wrong','no_pivot','fail_offset','fat_byte','ok'):
            with self.subTest(mode=mode),tempfile.TemporaryDirectory() as tmp:
                path=Path(tmp)
                for name in ('landmarks.jpg','rig.json','surface.npz'):(path/name).write_bytes(b'initial')
                phases=[]
                initial=[]
                def first():
                    initial.append(json.loads((path/'fitcheck.json').read_bytes()))
                def candidate(actor,shape,where):
                    np.savez(where/'surface.npz',weights=np.array([[.7,.3,0.,0.]]))
                    for name in ('landmarks.jpg','rig.json'):(where/name).write_bytes(b'new')
                    return True
                def probe(key,where,*,phase=0.):
                    phases.append(phase)
                    if where==path:
                        row=report()
                    elif (where/'rig.json').read_bytes()==b'initial':
                        row=report(19.,mode=='clean')
                        if mode=='wrong':row['checks']['seams']=False
                    else:
                        row=report(12.2 if mode=='fat_byte' and phase==.41 else 9.,
                                   not (mode=='fail_offset' and phase==.109))
                    (where/'fitcheck.json').write_text(json.dumps(row))
                    return row['accepted']
                with patch('pose.Actor',return_value=SimpleNamespace(key='qa')),\
                     patch.object(rear,'alternative',return_value={'rear_center':10.}),\
                     patch.object(rear,'brush',return_value=None if mode=='no_pivot' else (1,2,3)),\
                     patch.object(sleeve_fit,'rebuild',side_effect=candidate),\
                     patch('influences.quantize',return_value=np.array([[178,77,0,0]])),\
                     patch.object(fitcheck,'probe',probe):
                    passed=fitcheck.initial('qa',path,capture=first)
                self.assertEqual(passed,mode in ('clean','ok'))
                self.assertEqual(initial,[report()])
                self.assertEqual(phases[:2],[0.,.109])
                record=fit_receipt.entry(path/'fitcheck.json')
                if mode=='clean':self.assertIsNone(record)
                else:
                    self.assertIn('stretch',record['issues'])
                    self.assertEqual(record['methods'],['footprints'])
                    self.assertEqual(record['result'],'accepted' if mode=='ok' else 'guard')
                if mode=='ok':
                    self.assertEqual(phases,[0.,.109,0.,.109,.41])
                    self.assertEqual((path/'landmarks.jpg').read_bytes(),b'new')
                    self.assertEqual((path/'rig.json').read_bytes(),b'new')
                else:
                    self.assertTrue(all(f.read_bytes()==b'initial' for f in path.iterdir() if f.name!='fitcheck.json'))


if __name__=='__main__':unittest.main()
