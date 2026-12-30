"""One-handed hammer regression tests. Synthetic landmark and motion records only."""
from contextlib import chdir
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch
import json
import tempfile
import unittest
import numpy as np

import hammer_clear
import hammer_review as review
import hammer_solo
import mallet
import hammer_digits,hammer_seat as seat
from test_phalanges import Model
import struct,pose,phalanges,grasp,sleeve_roll

def build_hands():
    a=Model()
    tracks={}
    for name in ['idle','aim_pistol']:
        frames=[pose.Pose(a) for _ in range(3)]
        edits={}
        if name!='idle':
            edits['fingers']={}
            for k in range(2):
                h=phalanges.basis(a,k)
                q=grasp.seed(h,0,k,.84)[2].tolist()
                edits['fingers'][h.key]=dict(contact=[],hold=q,press=q,loaded=[],pull_cm=.36)
            for frame in frames:frame.mount(0,np.array([26.,0.,93.]),pose.ry(0.),.84)
        tracks[name]=dict(poses=frames,length=.2,weapon=-1 if name=='idle' else 0,edit=edits)
    a,clips,_=phalanges.bake(a,tracks)
    for p in clips['aim_pistol']['poses']:
        for side in 'RL':
            wrist=a.index['wrist'+side]
            turn=seat.twist(pose.unit(a.rel[wrist])*1.53)
            for j in range(len(a.names)):
                if j==wrist or a.names[j].startswith(('finger'+side,'palm'+side)):
                    p.r[j]=turn@p.r[j]
    return sleeve_roll.bake(a,clips)[:2]

def strikes(pivot):
    header=struct.pack('<4sIIIfI4sI6sff',b'MAL2',1,2,61,1.,4,b'root',6,b'wristR',1.,1.)
    def frame(j):
        turn=seat.twist(np.array([0.,.8,-.6])*.036*np.sin(j*np.pi/30))
        return (struct.pack('<6f',j*.05,0.,0.,*pivot)
                +seat.pack(np.eye(3)).tobytes()+seat.pack(turn).tobytes())
    return header+b''.join(frame(j) for j in range(122))


def build(reach=50.,front=32.):
    roots=dict(shoulderR=[2,16,134],shoulderL=[2,-16,134],pelvis=[3,0,96])
    # A cape, a pair of gloves and a brim project farther than the abdomen.
    # Neither prompt text nor the dimensions of those accessories matter.
    parts=np.repeat([[front,1,103],[-97,2,103],[99,65,105],[99,1,155],[91,2,103]],60,axis=0)
    joints=np.repeat([[1],[0],[2],[2],[3]],60,axis=0)
    mesh=dict(v=parts,joints=joints,weights=np.ones_like(joints,dtype=float))
    return SimpleNamespace(kind='biped',index=dict(pelvis=0,waist=1,chest=2,wristR=3),
                           at=lambda k:np.array(roots[k]),surface=lambda:mesh,h=170.,
                           spec=dict(original='A person in a fitted suit'),length=lambda k:reach/3.)


def trial(**changes):
    row=dict(handle=[1.3,'elbowR',31],bell=[7.,'head',12],badGrip=0,minFloor=15.,maxSlip=.01,
             maxJointStep=20.,loopDelta=0.,travel=230.,impact=12.)
    row.update(changes)
    return dict(rig='biped',samples=61,strikes=[row])


def single(**changes):
    row=dict(palm_contact=.1,free_gap=6.,grasp_frames=61)
    row.update(changes)
    return dict(trial(**row),one_hand='right',recorded_one_hand=True,windup_pitch_rad=.70)


class Solo(unittest.TestCase):
    def test_weighted_front_band(self):
        self.assertTrue(hammer_solo.preferred(build(front=32.1)))
        self.assertFalse(hammer_solo.preferred(build(front=31.9)))
        self.assertFalse(hammer_solo.preferred(build(reach=80.,front=36.)))
        self.assertFalse(hammer_solo.preferred(build(front=10.)))
        self.assertTrue(hammer_solo.preferred(build(reach=22.,front=18.)))
        self.assertFalse(hammer_solo.preferred(SimpleNamespace(kind='radial')))
        a=build()
        a.surface()['weights'][:60]=.3
        self.assertFalse(hammer_solo.preferred(a))

    def test_shoot_and_retake_only_the_dominant_hand(self):
        for number in range(3):
            cue=mallet.action(build(),'fixture',number,reason='shaft_clearance',solo=True)
            self.assertIn('right hand alone',cue['prompt'])
            self.assertIn('free left arm',cue['prompt'])
            self.assertNotIn('Both hands',cue['prompt'])
            self.assertEqual(cue['ref'],'mallet.png')
            self.assertEqual(cue['frames'],124)
        with self.assertRaises(ValueError):
            mallet.action(SimpleNamespace(kind='hover',spec={}), 'fixture',solo=True)

    def test_reuse_existing_camera_calibration(self):
        with tempfile.TemporaryDirectory() as path,chdir(path),patch('pose.Actor',return_value=build()):
            src=Path('runs/helper')
            for folder in (Path('assets/helper'),src/'ref',src/'cues',src/'films'):folder.mkdir(parents=True)
            Path('assets/helper/creature.json').write_text('{"bind":"Bind"}')
            (src/'ref/mallet.png').write_bytes(b'camera')
            (src/'films/swing.mp4').write_bytes(b'film')
            (src/'cues/swing.json').write_text('{}')
            for n,settings in enumerate(({},dict(right_only=True)),1):
                np.savez(src/'ref/mallet.npz',**settings)
                shot=json.loads(mallet.prepare('helper',n).read_text())
                self.assertEqual('right hand alone' in shot['prompt'],bool(settings))

    def test_geometry_only_no_retiming(self):
        take=trial(handle=[-1.8,'waist',21],badGrip=2)
        history=[]
        review.snapshot(take,history)
        narrow=single(handle=[-.15,'elbowR',14])
        wide=dict(single(),one_hand='wide',recorded_one_hand=False)
        with patch('hammer_clear.measure',side_effect=[narrow,wide]) as measurement:
            selected=review.try_single('fixture','swing',take,history=history)
        self.assertIs(selected,wide)
        self.assertEqual([m.kwargs['solo'] for m in measurement.call_args_list],['right','wide'])
        self.assertTrue(all(m.args==('fixture','swing',180000) for m in measurement.call_args_list))
        self.assertEqual([k['zone'] for k in history],['waist','elbowR'])
        for other in [trial(),trial(impact=2.),trial(maxJointStep=50.),trial(travel=100.),
                      trial(loopDelta=.3),dict(take,rig='hover')]:
            with patch('hammer_clear.measure') as measurement:
                self.assertIs(review.try_single('fixture','swing',other),other)
                measurement.assert_not_called()

    def test_export_rounding_can_trigger_wider_grip(self):
        first=dict(single(),quantized_failure='shaft_clearance')
        self.assertFalse(review.quality(first))
        with patch('hammer_clear.measure',return_value=dict(single(),one_hand='wide')) as check:
            fixed=review.try_single('fixture','swing',first)
        self.assertTrue(review.quality(fixed))
        self.assertEqual(check.call_count,1)
        self.assertEqual(check.call_args.kwargs['solo'],'wide')

    def test_slender_hand_reuses_observed_swing(self):
        self.assertEqual(tuple(hammer_solo.HOLDS),review.HOLDS[1:])
        for grip in (single(palm_contact=1.08),dict(single(),quantized_failure='slip')):
            history=[]
            wide=dict(single(palm_contact=1.06),one_hand='wide')
            tight=dict(single(palm_contact=.07),one_hand='snug',recorded_one_hand=False)
            with patch('hammer_clear.measure',side_effect=[grip,wide,tight]) as measure:
                fixed=review.try_single('fixture','swing_v4',trial(maxSlip=1.3),history=history)
            self.assertIs(fixed,tight)
            self.assertTrue(review.quality(fixed))
            self.assertEqual([x.kwargs['solo'] for x in measure.call_args_list],['right','wide','snug'])
            self.assertTrue(all(x.args==('fixture','swing_v4',180000) for x in measure.call_args_list))
            self.assertEqual([x['hold'] for x in history],['right','wide'])
            self.assertFalse(review.quality(dict(tight,one_hand='unknown')))
            self.assertFalse(review.quality(dict(tight,quantized_failure='slip')))

    def test_only_seek_a_tighter_hold_for_a_measured_slip(self):
        narrow=single(handle=[-.15,'elbowR',25])
        wide=dict(narrow,one_hand='wide')
        with patch('hammer_clear.measure',side_effect=[narrow,wide]) as measure:
            result=review.try_single('fixture','swing',trial(badGrip=1))
        self.assertIs(result,wide)
        self.assertEqual(measure.call_count,2)
        self.assertFalse(review.quality(result))
        too_short=dict(single(travel=100.),one_hand='wide')
        with patch('hammer_clear.measure',side_effect=[too_short]) as measure:
            result=review.try_single('fixture','swing',single(palm_contact=1.3))
        self.assertEqual(measure.call_count,1)
        self.assertEqual(review.obstruction(result),'travel')

    def test_snug_grip_needs_wrapped_contact_and_limited_penetration(self):
        audit=dict(minimum_cm=-1.09,worst_cm=.07,sectors=3,mean_sectors=6.85,
                   peak_overlap_fraction=.0175)
        self.assertTrue(review.snug_contact(audit))
        for update in [dict(minimum_cm=-1.46),dict(worst_cm=.26),dict(sectors=1),dict(sectors=8),
                       dict(mean_sectors=3.9),dict(peak_overlap_fraction=.041)]:
            self.assertFalse(review.snug_contact(dict(audit,**update)))
        for k in audit:
            for bad in (None,float('nan'),True,float('inf')):
                self.assertFalse(review.snug_contact(dict(audit,**{k:bad})))

    def test_free_hand_and_full_coverage(self):
        self.assertTrue(review.quality(single()))
        for test in [single(palm_contact=.49),single(free_gap=1.),single(free_gap=float('nan')),
                     single(grasp_frames=60),single(handle=[.05,'elbowR',10]),
                     dict(single(),one_hand='left'),dict(single(),adjusted_cuffs=['L']),
                     dict(single(),rig='hover'),dict(single(),recorded_one_hand=1),
                     dict(single(),shoulder_reach=1),dict(single(),windup_pitch_rad=.71),
                     dict(trial(),recorded_one_hand=True)]:
            self.assertFalse(review.quality(test))

    def test_finger_bake_does_not_change_recorded_motion(self):
        header=struct.pack('<4sIIIf',b'MAL2',1,1,61,1.)
        header+=struct.pack('<I5sI6sff',5,b'chest',6,b'wristR',1.,1.)
        identity=struct.pack('<4h',0,0,0,32767)
        packet=header+(bytes(24)+identity*2)*61
        plus=hammer_digits.append(packet,dict(fingerR0=identity,digitL3=identity))
        self.assertTrue(hammer_digits.unchanged(packet,plus,1,1))
        self.assertFalse(hammer_digits.unchanged(packet,plus,2,0))
        for i in (8,24,51,len(header)+4,len(header)+20,len(plus)//2,-11):
            bad=bytearray(plus)
            bad[i]^=1
            self.assertFalse(hammer_digits.unchanged(packet,bytes(bad),1,1))
        with self.assertRaises(ValueError):hammer_digits.append(packet,dict(chest=identity))

    def test_one_hand_after_finger_and_sleeve_bake(self):
        # Real export order. The two arms have separate sets of five
        # segmented digits and two sleeve joints. The idle hand must not
        # receive the stock-support curl from the two-handed pistol pose.
        a,clips=build_hands()
        src=strikes([-3.5,67.,-7.])
        data,report=seat.finished(a,src,clips,windup=True,solo='right')
        self.assertTrue(hammer_digits.unchanged(src,data,15,15))
        self.assertEqual(report['R']['surface']['contact'],122)
        self.assertEqual(report['L']['surface']['contact'],0)
        self.assertGreater(report['windup']['handle_cm'],0)
        self.assertGreater(report['windup']['links'],0)
        self.assertEqual(report['R']['surface']['peak_overlap_fraction'],0)
        m=seat.Motion(SimpleNamespace(i=a.index,names=a.names),data)
        for side,key in [('R','aim_pistol'),('L','idle')]:
            ids=[j for j,name in enumerate(a.names) if name.startswith('finger'+side)]
            expected=clips[key]['poses'][1].local()[ids]
            np.testing.assert_allclose(m.local[0,ids],expected,atol=.0001)
            self.assertTrue(np.array_equal(m.local[0,ids],m.local[-1,ids]))
        with self.assertRaises(seat.ClearanceError):
            seat.finished(a,strikes([-40.,67.,-7.]),clips,windup=True,solo='right')

    def test_bounded_diagnostics(self):
        history=[]
        review.snapshot(trial(handle=[-.8,'private',11]),history)
        review.snapshot(single(handle=[-.6,'elbowR',33]),history)
        self.assertEqual(history[0]['zone'],'other')
        attempt=dict(conflicts=history)
        notes=review.diagnostics(dict(attempts=[attempt]*4))
        self.assertEqual(len(notes),6)
        self.assertEqual(notes[1],dict(hold='right',check='shaft_clearance',zone='elbowR',
                                      frame=33,strike=1,take=1,gap_cm=-.6))
        bad=dict(history[-1],frame=True,zone='private',gap_cm=float('nan'))
        notes=review.diagnostics(dict(attempts=[dict(conflicts=[bad,dict(bad,hold='private')])]))
        self.assertEqual(notes,[dict(hold='right',check='shaft_clearance',take=1)])


if __name__=='__main__':unittest.main()
