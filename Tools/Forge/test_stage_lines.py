"""Exercise gait directions, metrics and the original-camera contract."""
from pathlib import Path
import os
import tempfile
import unittest
from unittest.mock import patch

import cv2
import numpy as np
import camera_check
import direct
import lenses
import shotroom
import stage_lines as stage


def crab(pairs=4,armed=True):
    aux={'pairs':pairs}
    if armed:aux['claws']={'sockets':[[0,1,2],[0,-1,2]]}
    return {'spec':{'rig':'crawler','prompt':'A lagoon hermit crab.'},'aux':aux}


class Stage(unittest.TestCase):
    def test_stable_take(self):
        for pairs in [2,3,4,5]:
            for name in stage.MOVES:
                actor=crab(pairs)
                plain=direct.cue('hermit',actor,name,0)
                control=direct.cue('hermit',crab(pairs,False),name,0)
                self.assertEqual(plain['seed'],control['seed'])
                self.assertEqual(plain['frames'],124)
                self.assertIn('Locked-off',plain['prompt'])
                self.assertNotIn('Locked-off',control['prompt'])
                self.assertIn(str(2*pairs)+' color-marked',plain['prompt'])
                self.assertIn(stage.MOVES[name],plain['prompt'])
                self.assertEqual(plain['ref'],'ref.png')
                candidate=direct.cue('hermit',actor,name,22)
                self.assertEqual(candidate['ref'],'ruled.png')
                self.assertEqual(candidate['prompt'],plain['prompt'])
                self.assertNotEqual(plain['seed'],candidate['seed'])

    def test_sprint_is_scoped_to_free_four_step_initial_take(self):
        with patch.dict(os.environ,{'NIGHT_FREE_WORKER':'1'},clear=True):
            self.assertEqual(direct.free_steps(),4)
            os.environ['NIGHT_H3_STEPS']='2'
            self.assertEqual(direct.free_steps(),2)
            os.environ['NIGHT_RAPID']='1'
            self.assertIsNone(direct.free_steps())
        with patch.dict(os.environ,{},clear=True):
            self.assertIsNone(direct.free_steps())
        for pairs in (2,3,4,5):
            for claws in (False,True):
                actor=crab(pairs,claws)
                actor['aux']['feet']=list(range(2*pairs))
                for take in (0,22):
                    for action in (*stage.MOVES,'down','carry_rifle'):
                        old=direct.cue('sprinter',actor,action,take)
                        self.assertEqual(old,direct.cue('sprinter',actor,action,take,local_steps=2))
                        new=direct.cue('sprinter',actor,action,take,local_steps=4)
                        if take or action!='sprint' or claws or pairs not in (3,4):
                            self.assertEqual(new,old)
                        else:
                            self.assertEqual({k for k in new if new[k]!=old[k]},{'prompt'})
                            self.assertIn(str(2*pairs)+' distinct color-marked feet',new['prompt'])
                            self.assertNotIn('strong forward lean',new['prompt'])
        for actor in (crab(3,False),crab(4,False)):
            actor['aux']['feet']=['missing one']*(2*actor['aux']['pairs']-1)
            self.assertIsNone(stage.sprint(actor))

    def test_props(self):
        self.assertEqual(lenses.reference_prop('ruled.png'),-1)
        self.assertEqual(lenses.reference_prop('ref.png'),-1)
        self.assertEqual(lenses.reference_prop('mallet.png'),0)
        for name in direct.GUNS:
            for v in (0,21,22,23,24):
                cue=direct.cue('hermit',crab(),name,v)
                self.assertEqual(cue['ref'],name+'.png')
                self.assertGreaterEqual(lenses.reference_prop(cue['ref']),0)
        with self.assertRaises(ValueError):lenses.reference_prop('ruled.mov')
        with self.assertRaises(ValueError):lenses.reference_prop('typo.png')
        self.assertFalse(stage.paired({'spec':{'rig':'biped'}},'run'))
        self.assertFalse(stage.paired(crab(),'idle'))

    def test_same_subject(self):
        cfg={'layout':{'W_FRONT':512,'GROUND_V':490}}
        p=np.full((720,1280,3),[128,130,134],np.uint8)
        p[490:]=[152,154,158]
        p[:,510:514]=[34,34,38]
        p[270:490,97:426]=[202,51,21]
        p[290:490,628:1179]=[80,170,222]
        q=stage.mark_plate(p,cfg)
        held=~(np.all(p==[128,130,134],2)|np.all(p==[152,154,158],2))
        self.assertGreater(np.any(p!=q,2).sum(),15000)
        np.testing.assert_array_equal(p[held],q[held])
        self.assertFalse(shotroom.count_edge(q,512).any())
        with tempfile.TemporaryDirectory() as work:
            here=Path(work)
            self.assertTrue(cv2.imwrite(str(here/'ref.png'),p[:,:,::-1]))
            stage.ensure_plate(here,cfg)
            stage.ensure_plate(here,cfg)
            self.assertTrue(cv2.imwrite(str(here/'ruled.png'),p[:,:,::-1]))
            with self.assertRaises(ValueError):stage.ensure_plate(here,cfg)

    def test_boundary(self):
        # Test both the 1280x720 plate and the 1024x576 film.
        for w,h in [(1280,720),(1024,576)]:
            x=round(w*512/1280)
            for at,side in [(2,0),(x-7,0),(x+2,1),(w-7,1)]:
                p=np.full((h,w,3),96,np.uint8)
                p[:,x-2:x+2]=5
                p[40:43,at:at+5]=[255,60,41]
                self.assertFalse(shotroom.count_edge(p,512).any())
                p[43,at:at+5]=[255,60,41]
                self.assertEqual(shotroom.count_edge(p,512).tolist(),[side==0,side==1])

    def test_simultaneous_loss(self):
        d={'names':['pad'+str(k)for k in range(6)]}
        for v in ['front','side']:
            d[v+'_conf']=np.full((124,6),.85)
            d[v+'_uv']=np.full((124,6,2),120.)
        d['front_conf'][33:76,1]=.12
        d['side_conf'][50:90,1]=.2
        d['front_uv'][25:40,0,0]=9
        result=shotroom.observe(d,536,np.zeros((124,2),bool))
        self.assertEqual(result['both'],26)
        self.assertEqual(result['near'],[15,0])
        self.assertEqual(result['weak_frames'],26)
        nominal=np.asarray(['pad0R','pad0L','pad1R','pad1L','clawR','clawL'])
        self.assertEqual(shotroom.observe(dict(d,names=nominal),536)['feet'],4)
        nominal[-1]='head'
        with self.assertRaises(ValueError):shotroom.observe(dict(d,names=nominal),536)
        d['side_conf'][0,0]=np.nan
        with self.assertRaises(ValueError):shotroom.observe(d,536)

    def test_stationary_subject(self):
        t=np.linspace(0.,2*np.pi,124)
        p=np.zeros((124,7,3))
        p[:,:,0]=t[:,None]*100.
        self.assertEqual(shotroom.travel_range(p,list(range(1,7)),[1,0,0]),dict(sweep=0.,lift=0.))
        p[:,1:,0]+=12.*np.sin(t[:,None]*4)
        p[:,1:,2]=np.cos(t[:,None]*4)*4.
        r=shotroom.travel_range(p,list(range(1,7)),[1,0,0])
        self.assertGreater(r['sweep'],22.)
        self.assertGreater(r['lift'],7.)

    def test_review(self):
        report=dict(frames=124,feet=8,edge_frames=0,at_limit=0,both=0)
        flow=dict(source_cm=dict(lift=4.,sweep=20.),height_cm=100.,cycle_error=.12)
        good=shotroom.risk(report,flow)
        self.assertFalse(good['issues'])
        for label,inputs,change in [
                ('edge',dict(edge_frames=20),{}),('scale',dict(at_limit=22),{}),
                ('lost',dict(both=46),{}),('irregular',{},dict(cycle_error=.66)),
                ('still',{},dict(source_cm=dict(lift=.2,sweep=.3)))]:
            check=shotroom.risk(dict(report,**inputs),dict(flow,**change))
            self.assertIn(label,check['issues'])
            self.assertGreater(check['penalty'],good['penalty'])
        clean=dict(action='run',reader='same',take='run_v21',score=5.,suspect=False,front_px=2.,side_px=4.)
        old=dict(clean,take='run',score=20.,suspect=True)
        retry=dict(clean,take='run_v22',score=4.,suspect=True)
        self.assertEqual(camera_check.choose('hermit',[old],[clean,retry])[0]['selected'],clean)
        self.assertFalse(camera_check.choose('hermit',[dict(old,suspect=False)],[clean])[0]['changed'])
        with self.assertRaises(AssertionError):
            camera_check.choose('hermit',[old],[dict(clean,reader='different')])


if __name__=='__main__':unittest.main()
