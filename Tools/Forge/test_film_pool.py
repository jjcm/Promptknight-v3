"""Offline protocol and scheduling tests. No model, accounts, or remote access."""
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

import filmwire as wire
from film_pool import Take, Pool, CameraSpec

RECIPE = dict(stage="test", engine="test", rate=24, steps=wire.steps())
THIS = str(Path(__file__).resolve())


def fixture(mode):
    if mode == 'silent':
        time.sleep(20)
        return
    send = sys.stdout.buffer
    wire.send(send, dict(ready=1, recipe=RECIPE, pid=os.getpid(), load_s=.001))
    i = 0
    while True:
        pair = wire.receive(sys.stdin.buffer, wire.POSTER)
        if pair is None:
            return
        fields, image = pair
        key = wire.identity(fields['cue'], image, RECIPE)
        if mode == 'drop' or (mode == 'once' and i == 0):
            return
        if mode == 'slow':
            time.sleep(.45)
        if mode == 'stale':
            with Path("runs/hero/ref/ref.png").open('ab') as f:
                f.write(b'New bind')
        film = Path("camera.mp4").read_bytes()
        if mode == 'malformed':
            film = film[:len(film)//2]
        wire.send(send, dict(key=key if mode != 'swap' else 'other', sequence=i,
                  sha256=wire.digest(film) if mode != 'corrupt' else '00', seconds=.1), film)
        i += 1


class FilmTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.addCleanup(os.chdir, Path.cwd())
        os.chdir(tmp.name)
        self.root = Path('runs/hero')
        self.ref = self.root/'ref/ref.png'
        self.ref.parent.mkdir(parents=True)
        (self.root/'cues').mkdir()
        # One stationary test chart. It carries no animation.
        subprocess.run(['ffmpeg','-nostdin','-v','error','-f','lavfi','-i','smptebars=size=1024x576:rate=24',
                        '-frames:v','1', str(self.ref), '-frames:v','124','-threads','2',
                        '-movflags','+faststart','-preset','ultrafast','-c:v','libx264','camera.mp4'],check=True)
        self.cues = []
        for name in ('idle', 'walk', 'run', 'swing'):
            cue=dict(role='hero', action=name, name=name, ref='ref.png', prompt='A still chart.',
                     frames=124, seed=8, width=1024, height=576, loop_pose=False)
            path=wire.cue_path(cue)
            path.write_bytes(wire.pack(cue))
            self.cues.append(path)
        self.target = self.root/'films'

    def pool(self,*modes,budget=12):
        specs = [CameraSpec('cam'+str(i), (sys.executable, THIS, mode)) for i,mode in enumerate(modes)]
        return Pool(specs, 'Proof', recipe=RECIPE, budget=budget)

    def test_two_step_stage_and_restart(self):
        import footage
        from h3session import Camera
        cue = self.cues[0]
        with patch.dict(os.environ, NIGHT_H3_STEPS='2', H3_STEPS='4'):
            fast = dict(RECIPE, steps=2)
            self.assertEqual(wire.description(THIS)['steps'], 2)
            self.assertEqual(Camera(os.environ).env['H3_STEPS'], '2')
            with self.assertRaises(ValueError):
                self.pool('fast')
            workers = [CameraSpec('study', (sys.executable, THIS, 'fast'))]
            with Pool(workers, 'Proof', recipe=fast, budget=12) as pool:
                pool.deliver([cue])
                self.assertTrue(Take.load(cue, fast).delivered())
                self.assertTrue(footage.delivered(cue))
                self.assertEqual(json.loads((self.target/cue.name).read_text())['steps'], 2)
                with self.assertRaises(ValueError):
                    wire.receipt(dict(footage.take_name(cue), steps=4))
        with patch.dict(os.environ, H3_STEPS='2'):
            self.assertEqual(wire.description(THIS)['steps'], 4)
            with self.assertRaises(ValueError):
                Take.load(cue, RECIPE).delivered()
            with self.assertRaises(ValueError):
                footage.delivered(cue)
        for steps in ('', '0', '3', '02', '4.0'):
            with patch.dict(os.environ, NIGHT_H3_STEPS=steps), self.assertRaises(ValueError):
                wire.description(THIS)

    def test_competing_stations_and_resume(self):
        ready = []
        with self.pool('fast','slow') as pool:
            report = pool.deliver(self.cues,ready.append)
            self.assertCountEqual(ready,self.cues)
            self.assertEqual({s['worker'] for s in report['shots']},{'cam0','cam1'})
            self.assertTrue(all(Take.load(c,RECIPE).delivered() for c in self.cues))
            pool.deliver(self.cues)
            self.assertEqual(len(report['reused']),4)
            self.assertEqual(len(report['shots']),4)
        with self.pool('fast') as other:
            self.assertEqual(other.deliver(self.cues)['shots'],[])
        # A reference change cannot be silently served from the previous job.
        self.ref.write_bytes(self.ref.read_bytes()+b'X')
        with self.assertRaises(ValueError):
            Take.load(self.cues[0],RECIPE).delivered()

    def test_recovery(self):
        with self.pool('drop','slow') as pool:
            report=pool.deliver(self.cues)
            self.assertEqual(len(report['errors']),1)
            self.assertEqual(len(report['shots']),4)

    def test_no_partial_delivery(self):
        for mode in ('swap','corrupt','malformed','stale'):
            with self.subTest(mode=mode):
                with self.assertRaises((ValueError, subprocess.CalledProcessError)):
                    with self.pool(mode) as pool:
                        pool.deliver(self.cues[:1])
                self.assertFalse((self.target/'idle.json').exists())
                self.assertFalse(list(self.target.glob('*.part')))

    def test_budget(self):
        t=time.monotonic()
        with self.assertRaises(TimeoutError):
            with self.pool('silent',budget=.23) as pool:
                pool.deliver(self.cues)
        self.assertLess(time.monotonic()-t,3.)
        self.assertFalse((self.target/'idle.json').exists())

    def test_retake_on_same_session(self):
        from film_pool import Session
        actors = [CameraSpec('worker', (sys.executable, THIS, 'fast'))]
        session = Session('hero', actors, 'Shoots', recipe=RECIPE, budget=15)
        self.addCleanup(session.release)
        original = self.cues[-1]
        data = json.loads(original.read_bytes())
        alternate = original.with_name('swing_v2.json')
        alternate.write_bytes(wire.pack(dict(data, name='swing_v2', seed=92)))
        for p in (original, alternate):
            self.assertTrue(session.prepare(lambda: 0))
            Path('jobs.list').write_text(str(p)+'\n')
            session.film('jobs.list')
            self.assertTrue(Take.load(p, RECIPE).delivered())
        self.assertTrue(session.live())
        self.assertNotEqual(Take.load(original, RECIPE).key, Take.load(alternate, RECIPE).key)
        Path('bad.list').write_text('runs/other/cues/idle.json\n')
        with self.assertRaises(ValueError):
            session.film('bad.list')
        session.release()
        self.assertFalse(session.live())
        self.assertEqual(len(session.receipts),1)
        self.assertEqual(len(session.receipts[0]['startup']),1)
        self.assertEqual([k['sequence'] for k in session.receipts[0]['shots']], [0,1])

    def test_operators_only(self):
        import film_pool
        from unittest.mock import patch
        with patch.dict(os.environ, NIGHT_CAMERA_STATIONS=''):
            self.assertIsNone(film_pool.configured('hero'))
        for s in ('node1,node1','host,$x','hostname,','-flag','foo bar'):
            with patch.dict(os.environ, NIGHT_CAMERA_STATIONS=s), self.assertRaises(ValueError):
                film_pool.configured('hero')
        with patch.dict(os.environ, NIGHT_CAMERA_STATIONS='lens-a,lens-b'), patch.object(film_pool,'STAGE',THIS):
            ticket = film_pool.configured('hero')
            self.assertTrue(ticket.distributed)
            self.assertFalse(ticket.live())
            self.assertEqual(len(ticket.specs), 2)
            self.assertEqual(ticket.specs[0].command[-1], 'prompts-night-camera')

    def test_interrupt_and_resume(self):
        completed=[]
        def interrupt(path):
            completed.append(path)
            if len(completed)==2:
                raise InterruptedError('Simulated disconnect')
        with self.assertRaises(InterruptedError):
            with self.pool('fast') as pool:
                pool.deliver(self.cues, on_ready=interrupt)
        with self.pool('fast') as pool:
            report=pool.deliver(self.cues)
        self.assertEqual(report['reused'],[str(p) for p in completed])
        self.assertEqual(len(report['shots']),2)
        self.assertFalse(list(self.target.rglob('*.part')))

    def session(self, count=4, mode='fast', folder='Studio'):
        from film_pool import Session
        cameras = [CameraSpec(f'stage-{k}', (sys.executable, THIS, mode)) for k in range(count)]
        stage = Session('hero', cameras, folder, recipe=RECIPE, budget=30)
        self.addCleanup(stage.release)
        return stage

    def test_acquire_complete_actor(self):
        """Exercise the production call site without a GPU or a private model."""
        import direct, produce
        from unittest.mock import patch, Mock
        from contextlib import redirect_stdout
        session = self.session(5)
        job = produce.Production({'id':'hero'}, camera_pool=session)
        job.name, job.kind = 'Chart', 'biped'
        dummy = json.loads(self.cues[0].read_bytes())
        def cue(role, action):
            packet = dict(dummy, role=role, name=action, action=action)
            p = wire.cue_path(packet)
            p.parent.mkdir(parents=True, exist_ok=True)
            ref = p.parent.parent/'ref/ref.png'
            ref.parent.mkdir(exist_ok=True)
            ref.write_bytes(self.ref.read_bytes())
            p.write_bytes(wire.pack(packet))
            return p
        body = [cue('hero', a) for a in direct.ACTIONS+['swing']]
        faces = [cue('eyes_hero', a) for a in ('blink','glance','breath','cheer')]
        home = Path('Expressions/hero')
        home.mkdir(parents=True)
        (home/'performance.json').write_text('{"needs_wide":false}')
        reader = Mock()
        def teach():
            # Force a real rendezvous. The first delivery must be present
            # before training returns or these tasks are still serial.
            until = time.monotonic()+10
            while not list(Path('runs/eyes_hero/films').glob('*.json')):
                self.assertLess(time.monotonic(), until)
                time.sleep(.02)
            reader.open.assert_not_called()
        with patch.object(produce, 'run') as offline, job.camera_stage(), redirect_stdout(io.StringIO()):
            job.acquire(body, faces, reader, train=teach)
            self.assertEqual(offline.call_count, 2)
        reader.open.assert_called_once_with(body, produce.process.free_vram, remote_camera=True)
        self.assertEqual(session.pending(body+faces), [])
        report = session.receipts[0]
        self.assertEqual(len(report['shots']),41)
        self.assertEqual(report['errors'],[])
        self.assertEqual(job.summary['films'],41)
        self.assertEqual(len(set(s['worker'] for s in report['shots'])), 5)
        self.assertLess(report['training']['start_s'], report['training']['end_s'])
        self.assertTrue((session.folder/'pass-01/batch.json').exists())
        self.assertFalse(any(Path('runs').rglob('*.part')))
        # Resume after successful photography and interrupted training.
        finish_training = Mock()
        with patch.object(produce, 'run'), job.camera_stage(), redirect_stdout(io.StringIO()):
            job.acquire(body, faces, reader, train=finish_training)
        finish_training.assert_called_once()
        self.assertEqual(len(session.receipts), 1)
        self.assertEqual(len(Path('session.list').read_text().splitlines()), 37)
        self.assertEqual(len(Path('remaining.list').read_text().splitlines()), 41)

    def test_resume_checks_selected_take(self):
        # After review the canonical cue can be a renamed alternate.
        session = self.session(6)
        dest = self.cues[0]
        name = 'idle_v23'
        spec = dict(json.loads(dest.read_bytes()), name=name, seed=909)
        alternate = wire.cue_path(spec)
        alternate.write_bytes(wire.pack(spec))
        session.prepare(lambda:0, 1)
        Path('one.list').write_text(str(alternate))
        session.film('one.list')
        session.release()
        self.assertEqual(session.receipts[0]['stations'], 1)
        source = Take.load(alternate, RECIPE)
        data = source.outputs[0].read_bytes()
        selected = dict(take=name, film=wire.digest(data))
        decisions = [dict(action='idle', changed=True, selected=selected)]
        (self.root/'decision.json').write_bytes(wire.pack(decisions))
        submitted = dict(spec, name='idle', capture_label=name)
        dest.write_bytes(wire.pack(submitted))
        (self.target/'idle.json').write_bytes(wire.pack(wire.receipt(submitted)))
        (self.target/'idle.mp4').write_bytes(data)
        self.assertEqual(session.pending([dest]), [])
        (self.target/'idle.mp4').write_bytes(data[:-1])
        with self.assertRaises(ValueError):
            session.pending([dest])
        (self.target/'idle.mp4').write_bytes(data)
        self.ref.write_bytes(self.ref.read_bytes()+b'REF')
        with self.assertRaises(ValueError):
            session.pending([dest])

    def test_abort_train_stops_camera(self):
        session = self.session(2,'silent')
        session.prepare(lambda:0)
        Path('jobs.list').write_text(str(self.cues[0]))
        def train():
            raise RuntimeError('Cannot teach this character')
        before = time.monotonic()
        with self.assertRaisesRegex(RuntimeError, 'Cannot teach'):
            session.during_training('jobs.list', train, self.fail, self.fail)
        self.assertLess(time.monotonic()-before, 3.)
        self.assertFalse(session.live())
        self.assertFalse((self.target/'idle.json').exists())

    def test_admission_time_counts(self):
        session = self.session(1)
        session.admitted = time.monotonic()-31
        with self.assertRaises(ValueError):
            session.prepare(lambda:0, 1)
        self.assertFalse(session.live())
        self.assertFalse((self.target/'idle.json').exists())

    def test_bad_inputs(self):
        c=self.cues[0]
        original=json.loads(c.read_bytes())
        for k,v in [('role','..'),('ref','../ref.png'),('name','other'),('frames',10000),
                    ('height',1),('seed',False),('prompt','x'*10000)]:
            c.write_bytes(wire.pack(dict(original, **{k:v})))
            with self.assertRaises(ValueError):
                Take.load(c, RECIPE)
        for data in (b'X', wire.HEADER.pack(wire.MARK, 6, wire.FILM+1),
                     wire.HEADER.pack(wire.MARK, 2, 7)+b'{}X'):
            with self.assertRaises(ValueError):
                wire.receive(io.BytesIO(data),wire.FILM)
        with self.assertRaises(ValueError):
            CameraSpec.station('-unexpected')


if __name__=='__main__':
    if len(sys.argv)==2 and not sys.argv[1].startswith('-'):
        fixture(sys.argv[1])
    else:
        unittest.main()
