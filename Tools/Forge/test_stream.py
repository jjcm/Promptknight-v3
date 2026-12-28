"""Exercise camera handoff and the foreground fallback without starting a GPU."""
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import direct,footage,overlap,stream_solve


class CameraJobs(unittest.TestCase):
    def setUp(self):
        old=Path.cwd()
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.addCleanup(os.chdir,old)
        os.chdir(tmp.name)
        self.home=Path('runs')/'player'
        for folder in ['cues','ref','films']:
            (self.home/folder).mkdir(parents=True)
        self.idle=self.shot('idle')
        self.reader=overlap.ReadAhead({})
        self.addCleanup(self.reader.close)

    def shot(self,action):
        path=self.home/'cues'/(action+'.json')
        meta=dict(role='player',ref='ref.png',action=action.partition('_v')[0],name=action,
                  prompt='film two views',seed=3105,frames=124)
        path.write_text(json.dumps(meta))
        return path

    def write(self,cue,**extra):
        receipt=self.home/'films'/cue.name
        receipt.with_suffix('.mp4').write_bytes(b'x'*9000)
        receipt.write_text(json.dumps(dict(footage.take_name(cue),steps=4,**extra)))

    def test_resume_only_the_missing_weapon_pass(self):
        import numpy as np
        cue=self.shot('rifle')
        self.write(cue)
        source=self.home/'clips'/'rifle'
        source.mkdir(parents=True)
        dst,labels=stream_solve.targets(cue)
        dst.mkdir()
        film=footage.digest(self.home/'films'/'rifle.mp4')
        state=lambda:stream_solve.resume(cue,'camera',film)
        self.assertEqual(state(),'track')
        uv=np.zeros((124,5,2))
        np.savez(source/'det.npz',front_uv=uv,side_uv=uv,front_conf=uv[:,:,0],
                 side_conf=uv[:,:,0],film=film,reader='camera')
        self.assertEqual(state(),'refit')
        meta=dict(role='player',take='rifle',film=film,reader='camera')
        (source/'fit.json').write_text(json.dumps(meta))
        np.savez(source/'fit.npz',positions=uv,rotations=uv,points=uv)
        for label in labels:
            self.assertEqual(state(),'refit')
            (dst/(label+'.json')).write_text(json.dumps(dict(meta,source='rifle',stage='clips')))
            np.savez(dst/(label+'.npz'),positions=uv,rotations=uv)
        self.assertEqual(state(),'complete')
        (dst/'aim_rifle.npz').write_bytes(b'interrupted')
        self.assertEqual(state(),'refit')
        with self.assertRaises(ValueError):stream_solve.resume(cue,'different',film)
        with self.assertRaises(ValueError):stream_solve.resume(cue,'camera','other')
        (source/'det.npz').write_bytes(b'interrupted')
        self.assertEqual(state(),'track')

    def test_immutable_optics(self):
        from types import SimpleNamespace
        import numpy as np
        import barrel
        skin=dict(weights=np.full((45,4),.25),joints=np.zeros((45,4),int))
        raw=np.eye(4)[np.arange(45)%4]
        a=SimpleNamespace(folder=self.home,surface=lambda:skin,p=np.zeros((6,3)))
        p=SimpleNamespace(a=a)
        c=SimpleNamespace(actor=a,ref=p,cfg={})
        np.savez(self.home/'anchors.npz',weights=raw,joints=skin['joints'],layout=a.p)
        with patch('barrel.camera.silhouette') as render:
            barrel.masks_for(c)
            obj,ref,_=render.call_args.args
            self.assertTrue(obj is ref.a and obj is not a)
            np.testing.assert_array_equal(obj.m['weights'],raw)
            self.assertTrue(np.all(skin['weights']==.25) and c.ref.a is a)
            c.prop_masks=('front','side')
            self.assertEqual(barrel.masks_for(c),('front','side'))
            render.assert_called_once()
            del c.prop_masks
            a.p[0,1]=239.
            with self.assertRaises(ValueError):barrel.masks_for(c)

    def test_arrivals(self):
        import arrival
        takes=[dict(take=key,read=sec) for key,sec in [('stop',1.6),('jump',1.2),('smg',3.2)]]
        self.assertEqual(arrival.launch_order(takes,0),[(0.,'smg'),(0.,'jump'),(0.,'stop')])
        self.assertEqual(arrival.launch_order(takes,2),[(1.2,'jump'),(2.8,'stop'),(3.2,'smg')])
        with self.assertRaises(ValueError):arrival.launch_order(takes,-2)

    def test_visibility(self):
        self.assertFalse(footage.delivered(self.idle))
        receipt=self.home/'films'/self.idle.name
        receipt.with_suffix('.mp4').write_bytes(b'x'*9000)
        self.assertFalse(footage.delivered(self.idle))
        receipt.write_text('{')
        self.assertFalse(footage.delivered(self.idle))
        self.write(self.idle,seed=7)
        with self.assertRaises(ValueError):footage.delivered(self.idle)
        self.write(self.idle)
        self.assertTrue(footage.delivered(self.idle))

    def test_order(self):
        gun=self.shot('rifle')
        kick=self.shot('hit')
        self.write(kick)
        arrivals=footage.deliveries([gun,self.idle,kick],1)
        self.assertEqual(next(arrivals),kick)
        self.write(gun)
        self.write(self.idle)
        self.assertEqual(list(arrivals),[gun,self.idle])
        with self.assertRaises(ValueError):footage.unique([kick,kick])
        with self.assertRaises(TimeoutError):next(footage.deliveries([self.shot('jump')],0))

    def test_plan(self):
        shots=[self.shot(k) for k in direct.ACTIONS]
        tracks=[str(folder/name) for cue in shots for folder,names in [stream_solve.targets(cue)] for name in names]
        self.assertEqual(len(tracks),51)
        self.assertEqual(len(set(tracks)),51)
        dest,names=stream_solve.targets(self.shot('rifle_v21'))
        self.assertEqual(dest,self.home/'variant/rifle_v21')
        self.assertEqual(names,['rifle','ready_rifle','aim_rifle','fire_rifle'])
        with self.assertRaises(ValueError):footage.take_name(Path('../p/cues/crouch.json'))

    @patch('overlap.subprocess.Popen')
    def test_resources(self,start):
        worker=start.return_value
        worker.wait.return_value=0
        self.assertFalse(self.reader.open(direct.ACTIONS,lambda:75000))
        self.assertFalse(self.reader.open([self.idle],lambda:90000))
        self.assertTrue(self.reader.open(direct.ACTIONS,lambda:90000))
        self.assertFalse(self.reader.open(direct.ACTIONS,lambda:90000))
        self.assertTrue(self.reader.finish())
        start.assert_called_once()
        self.assertIsNone(self.reader.worker)

    @patch('overlap.subprocess.Popen')
    def test_fallback(self,start):
        start.return_value.wait.return_value=5
        self.assertTrue(self.reader.open(direct.ACTIONS,lambda:90000))
        self.assertFalse(self.reader.finish())
        self.assertIsNone(self.reader.worker)


if __name__=='__main__':unittest.main()
