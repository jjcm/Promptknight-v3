"""Actual rapid orchestration with tiny synchronised stand-ins. No network or GPU."""
from contextlib import chdir
import os
from pathlib import Path
from threading import Barrier
import tempfile
import unittest
from unittest.mock import patch, Mock

import courier
import produce
import rapid


class RapidOverlap(unittest.TestCase):
    def setUp(self):
        self.enterContext(chdir(self.enterContext(tempfile.TemporaryDirectory())))
        self.enterContext(patch.dict(os.environ,NIGHT_FAL_OPERATOR=''))
        self.enterContext(patch.dict(produce.ENV))
        self.job=rapid.Rapid({'id':'study'})
        self.job.kind='quadruped'
        self.job.gpu=Mock()
        self.job.update=Mock()
        self.job.review_paired=Mock()
        self.job.align_face=Mock()
        self.body=[Path('runs/study/cues')/(n+'.json') for n in ['idle','walk','swap']]
        self.portraits=[Path('runs/eyes_study/cues')/(n+'.json') for n in ('blink','glance','breath','cheer')]
        self.job.body_cues=lambda:self.body
        self.job.submit=Mock(side_effect=AssertionError('Unbudgeted call'))
        self.job.pending=Mock(return_value=[])
        self.path=Path('Expressions/study/performance.json')
        self.path.parent.mkdir(parents=True)
        courier.save(self.path,dict(needs_wide=False))

    def test_verified_readers_overlap(self):
        ready=Barrier(2,timeout=4)
        readers=Barrier(3,timeout=4)
        self.job.pending=Mock(side_effect=[self.body+self.portraits,[],[]])
        self.job.submit=Mock(side_effect=lambda _:ready.wait())
        def solve(*args,**opts):
            if any(str(x).endswith(('readface.py','facesolve.py','stream_solve.py')) for x in args):
                self.assertEqual(self.job.pending.call_count,3)
                readers.wait()
        with patch.object(rapid,'run',solve),patch.object(produce,'run',solve):
            self.job.film(self.portraits,train=lambda:ready.wait())
        self.job.submit.assert_called_once_with(self.body+self.portraits)
        for phase,count in [('capture',2),('tracking',3)]:
            rows=courier.read(Path('Timing')/(phase+'.json'))['tasks']
            self.assertEqual(len(rows),count)
            self.assertTrue(all(row['passed'] for row in rows.values()))
        self.assertEqual(Path('session.list').read_text().splitlines(),list(map(str,self.body)))
        self.job.review_paired.assert_called_once()
        self.job.align_face.assert_called_once_with(self.portraits)

    def test_reader_failure_prevents_commit(self):
        with patch.object(rapid,'run'),patch.object(produce,'run',side_effect=InterruptedError('halt')):
            with self.assertRaises(InterruptedError):self.job.film(self.portraits)
        self.job.review_paired.assert_not_called()
        self.job.align_face.assert_not_called()
        self.job.submit.assert_not_called()
        state=courier.read(Path('Timing/tracking.json'))['tasks']
        self.assertFalse(state['eyes']['passed'])
        self.assertIn('end',state['body'])

    def test_actions_have_one_writer_and_wait_before_review(self):
        for portraits in (4,2,0):
            barrier=Barrier(4 if portraits==4 else 2,timeout=3)
            completed=[]
            def solve(*args,**opts):
                code=args[2].name
                if code=='blinkjudge.py':
                    self.assertEqual(len(completed),barrier.parties)
                    self.assertNotIn('env',opts)
                    completed.append('review')
                else:
                    self.assertEqual(opts['env']['CUDA_VISIBLE_DEVICES'],'-1')
                    barrier.wait()
                    completed.append((code,args[5:]))
            with patch.object(rapid,'run',solve):
                rapid.Rapid.align_face(self.job,self.portraits[:portraits])
            if not portraits:
                self.assertFalse(completed)
                continue
            self.assertEqual(completed.pop(),'review')
            for code in ('actionface.py','liveface.py'):
                shots=[s for job,items in completed if job==code for s in items]
                self.assertCountEqual(shots,produce.FACIAL_ACTIONS if portraits==4 or code=='actionface.py' else [])

    def test_partial_optical_measurement_holds_review(self):
        def broken(*args,**kw):
            if args[2].name=='liveface.py':raise InterruptedError('stopped')
        with patch.object(rapid,'run',side_effect=broken):
            with self.assertRaises(InterruptedError):rapid.Rapid.align_face(self.job,self.portraits)
        self.job.gpu.assert_not_called()

    def test_one_wide_retry_after_all_readers_close(self):
        courier.save(self.path,dict(needs_wide=True))
        alt=Path('runs/eyes_study/cues/watch.json')
        self.job.pending=Mock(side_effect=[[],[],[],[alt],[]])
        def retry(path):
            self.assertEqual(path,'Expressions/wide.list')
            self.assertTrue(all(v['passed'] for v in courier.read(Path('Timing/tracking.json'))['tasks'].values()))
        self.job.expose=Mock(side_effect=retry)
        with patch.object(rapid,'run'),patch.object(produce,'run') as calls:
            self.job.film(self.portraits)
        self.job.submit.assert_not_called()
        self.job.expose.assert_called_once()
        scripts=[arg.name for call in calls.call_args_list for arg in call.args if isinstance(arg,Path)]
        self.assertEqual(scripts.count('facesolve.py'),1)
        self.assertEqual(scripts.count('readface.py'),2)
        self.assertEqual(self.job.summary['films'],len(self.body)+len(self.portraits)+1)

    def test_no_face_runs_only_body(self):
        with patch.object(rapid,'run') as calls,patch.object(produce,'run') as eye_reader:
            self.job.film([])
        eye_reader.assert_not_called()
        self.job.submit.assert_not_called()
        self.assertEqual(calls.call_count,2)
        self.assertFalse(Path('Timing/tracking.json').exists())


class Standby(unittest.TestCase):
    def setUp(self):
        self.enterContext(chdir(self.enterContext(tempfile.TemporaryDirectory())))
        self.job=produce.Production({'id':'study'})
        self.job.free_worker=True
        self.job.body_cues=Mock(return_value=[Path('idle.json')])
        self.job.acquire=Mock()
        self.job.update=Mock()
        self.job.align_face=Mock()
        self.job.yield_priority=Mock()
        self.camera=self.enterContext(patch.object(produce,'Camera')).return_value
        self.camera.live.return_value=True
        self.camera.release.side_effect=lambda:setattr(self.camera.live,'return_value',False)
        self.free=self.enterContext(patch.object(produce.process,'free_vram',return_value=28026))
        self.run=self.enterContext(patch.object(produce,'run'))

    def tracking(self):
        self.job.track_shots=Mock(return_value=None)
        self.job.track_shots.side_effect=lambda *args:self.assertTrue(self.camera.live())
        self.job.film([])
        self.job.track_shots.assert_called_once()

    def test_warm_camera_yields_before_fit_and_closes_before_stunts(self):
        self.run.side_effect=lambda *args:self.assertFalse(self.camera.live())
        self.tracking()
        self.job.yield_priority.assert_called_once()
        self.job.align_face.assert_called_once()
        self.assertIsNone(self.job.camera)

    def test_cold_on_pressure_or_player_priority(self):
        for priority in (False,True):
            self.camera.live.return_value=True
            self.free.return_value=31000 if priority else 26499
            if priority:self.job.yield_priority.side_effect=self.camera.release
            self.job.track_shots=Mock(side_effect=lambda *args:self.assertFalse(self.camera.live()))
            self.job.film([])
            self.job.track_shots.assert_called_once()

    def test_reader_failure_releases_reservation(self):
        self.job.track_shots=Mock(side_effect=InterruptedError('halt'))
        with self.assertRaises(InterruptedError):self.job.film([])
        self.assertFalse(self.camera.live())
        self.assertIsNone(self.job.camera)
        self.job.align_face.assert_not_called()
        self.run.assert_not_called()

    def test_pressure_during_tracking_releases_only_standby(self):
        self.job.camera=self.camera
        self.job.gpu=Mock()
        self.job.review=Mock()
        self.job.check_tool=Mock()
        def solve(*args,poll,**kw):
            self.assertTrue(self.camera.live())
            self.free.return_value=16383
            poll()
            self.assertFalse(self.camera.live())
            self.job.yield_priority.assert_not_called()
        self.run.side_effect=solve
        with patch.object(produce.process,'done',return_value=True):
            self.job.track_shots(self.job.body_cues(),Path('session.list'))
        self.job.review.assert_called_once()
        self.job.check_tool.assert_called_once()


if __name__=='__main__':unittest.main()
