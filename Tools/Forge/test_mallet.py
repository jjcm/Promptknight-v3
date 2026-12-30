"""No-GPU publishing and resume checks with deterministic, fake media."""
import json
import os
from pathlib import Path
import struct
import tempfile
import unittest

import footage
import hammer_review as review
import process
import stream_solve


class Mallet(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.addCleanup(os.chdir,os.getcwd())
        os.chdir(temp.name)
        self.name='kestrel'
        self.src=Path('runs')/self.name
        self.take='swing_v1'
        self.cue=self.src/'cues'/(self.take+'.json')
        self.folder=self.src/'clips'/self.take
        for p in [self.folder,self.cue.parent,self.src/'ref',self.src/'films',Path('assets')/self.name,Path('Bind')]:
            p.mkdir(parents=True,exist_ok=True)
        cue=dict(action='swing',role=self.name,ref='mallet.png',name=self.take,seed=113)
        self.cue.write_text(json.dumps(cue))
        film=self.src/'films'/self.cue.name
        film.write_text(json.dumps(dict(cue,steps=4)))
        self.movie=film.with_suffix('.mp4')
        self.movie.write_bytes(b'F'*8469)
        (Path('assets')/self.name/'creature.json').write_text(json.dumps(dict(bind='Bind')))
        for path in [self.src/'ref'/n for n in ('mallet.png','mallet.npz')]+[Path('Bind/surface.npz'),self.folder/'det.npz']:
            path.write_bytes(b'123')
        self.assertFalse(process.done(self.cue))
        (self.folder/'fit.json').write_text(json.dumps(dict(role=self.name,take=self.take,action='swing',reader='a',
                film=footage.digest(self.movie),frames=124)))
        self.assertFalse(process.done(self.cue))
        (self.folder/'fit.npz').write_bytes(b'456')
        Path('tracking.json').write_text(json.dumps(dict(actor=self.name,model='a',generator='TRELLIS.2')))
        info=review.evidence(self.name,self.take)
        self.pkt=self.folder/'swing.pnm'
        self.pkt.write_bytes(struct.pack('<4sIIIf',b'MAL2',3,1,61,1.)+bytes(4096))
        self.row=dict(bell=[1],handle=[.1],badGrip=0,minFloor=1.7,maxSlip=.03,maxJointStep=22.,loopDelta=.001,
                      travel=250.,impact=7.)
        self.info=dict(info,samples=61,strikes=[self.row],performance=footage.digest(self.pkt))
        self.receipt=self.src/'hammer.json'
        self.receipt.write_text(json.dumps(dict(final=True,selected=self.info)))

    def test_costume_retries_keep_camera_and_change_direction(self):
        import mallet
        from types import SimpleNamespace
        actor=SimpleNamespace(kind='biped',spec=dict(original='A woman dressed as a hot dog'))
        shots=[mallet.action(actor,'uniform',n) for n in range(3)]
        self.assertEqual(len({s['prompt'] for s in shots}),3)
        self.assertEqual({s['ref'] for s in shots},{'mallet.png'})
        self.assertEqual({(s['frames'],s['width'],s['height']) for s in shots},{(124,1024,576)})
        actor.spec['original']='A skater in blue'
        self.assertEqual(len({mallet.action(actor,'plain',n)['prompt'] for n in range(3)}),1)

    def test_rejection_details_preserve_gate_boundaries(self):
        self.assertIsNone(review.obstruction(self.info))
        for error,patch in [('head_clearance',dict(bell=[0.])),('shaft_clearance',dict(handle=[-.31])),
                            ('shaft_clearance',dict(badGrip=1)),('slip',dict(maxSlip=1)),
                            ('floor',dict(minFloor=1.)),('loop',dict(loopDelta=.01)),
                            ('travel',dict(travel=130)),('impact',dict(impact=3)),
                            ('step',dict(maxJointStep=42)),('finite',dict(impact=float('nan')))]:
            info=dict(self.info,strikes=[self.row,dict(self.row,**patch)])
            self.assertFalse(review.quality(info))
            self.assertEqual(review.obstruction(info),error)
            self.assertIn(error,review.CHECKS)

    def test_exclusion_from_body_bank(self):
        self.assertTrue(process.done(self.cue))
        self.assertEqual(stream_solve.targets(self.cue)[1],[])
        stream_solve.verify(self.cue,'a',footage.digest(self.movie))
        with self.assertRaises(ValueError):stream_solve.verify(self.cue,'b',footage.digest(self.movie))
        data,info=review.selected(self.name)
        self.assertEqual(data,self.pkt.read_bytes())
        self.assertEqual(info,self.info)

    def test_refit_receipt(self):
        import hashlib,zlib
        self.info.update(rig='biped')
        source=dict(final=True,selected=self.info)
        self.receipt.write_text(json.dumps(source))
        original=self.pkt.read_bytes()
        fitted=original[:20]+b'fitted joints'+original[31:]
        digest=hashlib.sha256(fitted).hexdigest()
        hand=dict(surface=dict(empty=0,contact=61))
        grip=dict(source=self.info['performance'],performance=digest,R=hand,L=hand)
        header=b'bone and grip data'
        motion=dict(self.info,performance=digest,grip=grip,channel=dict(offset=len(header),bytes=len(fitted)))
        folder=Path('Export')
        folder.mkdir()
        def save(payload,receipt):
            raw=header+payload+b'gun mechanisms and eye blinks'
            (folder/(self.name+'.pns')).write_bytes(b'PNS5'+struct.pack('<I',len(raw))+zlib.compress(raw))
            (folder/(self.name+'.mallet.json')).write_text(json.dumps(dict(source,selected=receipt)))
        save(fitted,motion)
        self.assertEqual(review.packed(self.name,folder),motion)
        for patch in (dict(channel=dict(offset=1,bytes=len(fitted))),dict(film='other'),
                      dict(grip=dict(grip,source='other')),dict(grip=dict(grip,R=dict(surface=dict(empty=1,contact=60))))):
            save(fitted,dict(motion,**patch))
            with self.assertRaises(ValueError):review.packed(self.name,folder)
        save(original,motion)
        with self.assertRaises(ValueError):review.packed(self.name,folder)
        self.info['windup_pitch_rad']=.7
        self.receipt.write_text(json.dumps(source))
        tilted=dict(motion,windup_pitch_rad=.7)
        save(fitted,tilted)
        with self.assertRaises(ValueError):review.packed(self.name,folder)
        tilted['grip']=dict(grip,windup=dict(frames=61,handle_cm=.1,bell_cm=2.))
        save(fitted,tilted)
        with self.assertRaises(ValueError):review.packed(self.name,folder)
        tilted['performance']=tilted['grip']['performance']=self.info['performance']
        tilted['channel']['bytes']=len(original)
        save(original,tilted)
        self.assertEqual(review.packed(self.name,folder),tilted)
        self.info['compact_grip']=True
        self.receipt.write_text(json.dumps(source))
        proof=dict(frames=61,handle_cm=.01,bell_cm=15.)
        compact=dict(self.info,grip=dict(grip,compact=proof,performance=self.info['performance']),
                     channel=dict(offset=len(header),bytes=len(original)))
        save(original,compact)
        self.assertEqual(review.packed(self.name,folder),compact)
        for change in [dict(frames=60),dict(handle_cm=-.31),dict(bell_cm=0.),dict(bell_cm=float('nan'))]:
            entry=dict(compact,grip=dict(compact['grip'],compact=dict(proof,**change)))
            save(original,entry)
            with self.assertRaises(ValueError):review.packed(self.name,folder)

    def test_single_hold_cannot_mask_a_missing_or_touching_hand(self):
        import zlib
        self.row.update(palm_contact=.08,free_gap=23.,grasp_frames=61)
        self.info.update(rig='biped',one_hand='wide',recorded_one_hand=False,windup_pitch_rad=.7)
        source=dict(final=True,selected=self.info)
        self.receipt.write_text(json.dumps(source))
        packet=self.pkt.read_bytes()
        folder=Path('Export')
        folder.mkdir()
        (folder/(self.name+'.pns')).write_bytes(b'PNS5'+struct.pack('<I',len(packet))+zlib.compress(packet))
        empty=dict(empty=61,contact=0,minimum_cm=12.,digits=0)
        grasp=dict(empty=0,contact=61,minimum_cm=-.1,digits=0)
        proof=dict(frames=61,handle_cm=.41,bell_cm=2.1)
        grip=dict(one_hand='wide',source=self.info['performance'],performance=self.info['performance'],
                  R=dict(surface=grasp),L=dict(surface=empty),windup=proof)
        def verify(**update):
            record=dict(self.info,grip=dict(grip,**update),channel=dict(offset=0,bytes=len(packet)))
            (folder/(self.name+'.mallet.json')).write_text(json.dumps(dict(source,selected=record)))
            self.assertEqual(review.packed(self.name,folder),record)
        verify()
        for change in [dict(L=dict(surface=grasp)),dict(L=dict(surface=dict(empty,minimum_cm=.9))),
                       dict(R=dict(surface=empty)),dict(one_hand='right'),
                       dict(L=dict(surface=dict(empty,digits=1))),dict(windup=dict(proof,bell_cm=0.))]:
            with self.assertRaises(ValueError):verify(**change)

    def test_mutations(self):
        for item in (self.movie,self.pkt,self.folder/'fit.npz',self.folder/'det.npz',
                     self.src/'ref'/'mallet.npz',Path('Bind/surface.npz')):
            data=item.read_bytes()
            item.write_bytes(data+b'xx')
            with self.assertRaises(ValueError):review.selected(self.name)
            item.write_bytes(data)
        self.receipt.write_text(json.dumps(dict(final=False,selected=self.info)))
        with self.assertRaises(ValueError):review.selected(self.name)

    def test_wrap_contact(self):
        pad=dict(arm=0,nearest=-1.04,farthest=-.03,deep=.00085)
        def accepted(patches):
            return review.quality(dict(self.info,rig='radial',strikes=[dict(self.row,wraps=patches)]))
        self.assertTrue(accepted([pad,dict(pad,arm=7)]))
        for patches in ([],[pad],[pad,pad]):self.assertFalse(accepted(patches))
        for delta in [dict(nearest=-2.),dict(farthest=.8),dict(deep=.005),dict(farthest=float('nan'))]:
            self.assertFalse(accepted([pad,dict(pad,arm=7,**delta)]))

    def test_clearance_retry_only_for_cuffs(self):
        def retry(bone='elbowR',depth=-.75,rig='biped',**kwargs):
            row=dict(self.row,handle=[depth,bone,3],badGrip=2)
            return review.cuff_sides(dict(self.info,rig=rig,strikes=[dict(row,**kwargs)]))
        self.assertEqual(retry(),('R',))
        self.assertEqual(retry(bone='elbowL'),('L',))
        self.assertFalse(retry(depth=-3.4))
        self.assertFalse(retry(maxSlip=2.))
        self.assertFalse(retry(rig='quadruped'))
        self.assertFalse(retry(bone='chest'))
        self.assertFalse(retry(bell=[-1.]))
        self.assertFalse(retry(maxJointStep=61.))
        self.assertFalse(retry(minFloor=-3.))

    def test_fail_closed(self):
        for changes in [dict(badGrip=2),dict(bell=[0]),dict(handle=[-.32]),dict(maxSlip=float('nan')),
                        dict(minFloor=0),dict(maxJointStep=42),dict(travel=20),dict(impact=2),dict(loopDelta=.1)]:
            self.assertFalse(review.quality(dict(self.info,strikes=[dict(self.row,**changes)])))

    def test_raised_helmet_clearance_only(self):
        from unittest.mock import patch
        import hammer_motion
        samples=[hammer_motion.windup_pitch(frame) for frame in range(61)]
        self.assertEqual(max(samples),.7)
        self.assertEqual(samples[:2]+samples[25:],[0.]*38)
        self.assertLess(max(abs(a-b) for a,b in zip(samples,samples[1:])),.15)
        row=dict(self.row,bell=[-6.6,'head',16],handle=[-1.5,'head',14],badGrip=8)
        first=dict(self.info,rig='biped',strikes=[row])
        self.assertTrue(review.head_obstruction(first))
        self.assertFalse(review.head_obstruction(dict(first,rig='quadruped')))
        for change in (dict(bell=[-1.,'head',25]),dict(bell=[-7.01,'head',16]),dict(bell=[-3.,'chest',16]),
                       dict(bell=[float('nan'),'head',16]),dict(handle=[-.45,'chest',12]),
                       dict(handle=[-.45,'head',32]),dict(handle=[-2.2,'elbowL',12]),
                       dict(maxSlip=1.),dict(minFloor=.5),dict(impact=2.),dict(maxJointStep=45.)):
            self.assertFalse(review.head_obstruction(dict(first,strikes=[row,dict(row,**change)])))
        cuff=dict(first,strikes=[dict(self.row,handle=[-.6,'elbowL',37],badGrip=4)])
        ok=dict(first,strikes=[self.row])
        calls=[]
        def run(*rows):
            calls.clear()
            def measure(*args,**kwargs):
                calls.append((kwargs.get('windup'),kwargs.get('cuffs'),kwargs.get('support_roll')))
                return rows[len(calls)-1]
            with patch('hammer_clear.measure',measure):
                return review.quality(review.measure_grip(self.name,self.take))
        self.assertTrue(run(first,cuff,ok))
        self.assertEqual(calls,[(None,None,None),(True,None,None),(True,('L',),.10)])
        self.assertFalse(run(first,cuff,cuff))
        self.assertTrue(run(first,ok))
        self.assertEqual(len(calls),2)
        self.assertFalse(run(first,first))
        self.assertEqual(len(calls),2)

    def test_chest_repair_preserves_quality_limits(self):
        from unittest.mock import patch
        row=dict(self.row,bell=[-3.98,'head',17],handle=[-1.47,'chest',18],badGrip=120,maxSlip=1.59)
        clean=dict(self.row,bell=[9.,'palmL',17],handle=[.16,'chest',20])
        def build(*rows,rig='biped'):return dict(self.info,rig=rig,strikes=list(rows))
        first=build(row,dict(row,bell=[.5,'head',15]))
        passed=build(clean,clean)
        self.assertTrue(review.chest_obstruction(first))
        self.assertFalse(review.quality(first))
        self.assertFalse(review.chest_obstruction(passed))
        self.assertFalse(review.chest_obstruction(build(row,rig='radial')))
        for change in (dict(handle=[-2.11,'chest',18]),dict(handle=[-1.,'head',18]),
                       dict(handle=[-1.,'chest',45]),dict(bell=[-2.,'chest',17]),
                       dict(bell=[-7.01,'head',14]),dict(maxSlip=2.01),dict(maxSlip=float('nan')),
                       dict(impact=3.),dict(minFloor=1.),dict(loopDelta=.01),dict(maxJointStep=42.)):
            self.assertFalse(review.chest_obstruction(build(row,dict(row,**change))))
        self.assertFalse(review.chest_obstruction(build(row,dict(clean,maxSlip=1.01))))
        def attempt(*series):
            with patch('hammer_clear.measure',side_effect=series) as m:
                result=review.measure_grip(self.name,self.take)
            self.assertEqual([c.kwargs.get('reach') for c in m.call_args_list],
                             [None,1,2][:len(series)])
            for c in m.call_args_list[1:]:
                self.assertTrue(c.kwargs['windup'])
                self.assertEqual(c.args[2],180000)
            return review.quality(result)
        self.assertTrue(attempt(passed))
        self.assertTrue(attempt(first,passed))
        self.assertTrue(attempt(first,first,passed))
        self.assertFalse(attempt(first,first,first))
        self.assertFalse(attempt(first,build(dict(clean,maxSlip=1.))))
        self.assertFalse(attempt(first,build(dict(clean,maxJointStep=42.))))

    def test_compact_grip_never_masks_a_different_problem(self):
        from unittest.mock import patch
        def test(*rows):
            hits=set()
            seen=[]
            def check(actor,take,limit,save,conflicts,**kw):
                self.assertEqual((actor,take,limit,save),(self.name,self.take,180000,True))
                self.assertFalse(conflicts)
                conflicts.add(len(seen))
                seen.append(kw.get('support_roll'))
                return dict(self.info,rig='biped',strikes=[rows[len(seen)-1]])
            with patch('hammer_clear.measure',check):
                review.measure_grip(self.name,self.take,hits)
            self.assertEqual(hits,{len(seen)-1})
            return seen
        cuff=dict(self.row,handle=[-.7,'elbowL',9],badGrip=3)
        self.assertEqual(test(cuff,cuff,cuff,self.row),[None,None,.45,.10])
        self.assertEqual(test(cuff,cuff,self.row),[None,None,.45])
        self.assertEqual(test(cuff,cuff,dict(cuff,impact=1.)),[None,None,.45])
        self.assertEqual(test(cuff,dict(cuff,handle=[-.4,'elbowR',3])),[None,None])
        self.assertEqual(test(self.row),[None])

    def test_opposed_grip_requires_two_measured_sleeves(self):
        from unittest.mock import patch
        primary=dict(self.row,handle=[-1.45,'elbowR',24],badGrip=6)
        def attempt(*,both=True,retry=primary,last=None):
            calls=[]
            def measure(actor,take,limit,save,conflicts,**kw):
                self.assertEqual((actor,take,limit,save),(self.name,self.take,180000,True))
                calls.append(kw)
                row=(primary,retry,last or self.row)[len(calls)-1]
                return dict(self.info,rig='biped',strikes=[row],both_cuffs=both)
            with patch('hammer_clear.measure',measure):
                result=review.measure_grip(self.name,self.take)
            self.assertEqual(calls[:2],[{},dict(cuffs=('R',))])
            if len(calls)>2:self.assertEqual(calls[2:], [dict(cuffs=('L','R'),compact=True)])
            return len(calls),review.quality(result)
        self.assertEqual(attempt(),(3,True))
        self.assertEqual(attempt(last=primary),(3,False))
        self.assertEqual(attempt(both=False),(2,False))
        self.assertEqual(attempt(retry=self.row),(2,True))
        for extra in (dict(minFloor=.5),dict(impact=2.),dict(maxSlip=1.),dict(bell=[-.1]),
                      dict(handle=[-.6,'head',8]),dict(handle=[-2.3,'elbowR',8])):
            self.assertEqual(attempt(retry=dict(primary,**extra)),(2,False))


if __name__=='__main__':unittest.main()
