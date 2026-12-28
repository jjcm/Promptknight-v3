"""Fan out immutable two-view takes over warm stdio cameras and commit in completion order.

The producer supplies an approved executable per GPU. Local Sabin trials use
one worker. No worker has write access to the coordinator's job through this
protocol. We do not reserve machines, expose a listening port, or run a daemon.
"""
from collections import deque
from threading import Event
from concurrent.futures import ThreadPoolExecutor, wait, FIRST_COMPLETED
from dataclasses import dataclass
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

import filmwire as wire
from h3session import LENS, STAGE


@dataclass(frozen=True)
class CameraSpec:
    name: str
    command: tuple
    lease: int = -1

    @staticmethod
    def local(lease=None):
        lens = Path(__file__).resolve().with_name('filmlens.py')
        return CameraSpec('local', (str(LENS), '-I', '-u', str(lens)), -1 if lease is None else lease.fileno())

    @staticmethod
    def station(alias):
        # The alias comes only from a local operator's configuration. The
        # remote login uses an installed, fixed command with no arguments.
        wire.require(re.fullmatch(r'[a-z][a-z0-9-]{0,47}', alias), 'Invalid station alias')
        return CameraSpec(alias, ('ssh', '-T', '-oBatchMode=yes', '-oConnectTimeout=12',
              '-oStrictHostKeyChecking=yes', '-oForwardAgent=no', '-oClearAllForwardings=yes',
              '-oServerAliveInterval=10', '-oServerAliveCountMax=2', alias, 'prompts-night-camera'))


def install(path, data, check=None):
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, name = tempfile.mkstemp(prefix='.incoming-', suffix='.part', dir=path.parent)
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        if check:
            check(Path(name))
        os.replace(name, path)
    finally:
        Path(name).unlink(missing_ok=True)


@dataclass(frozen=True)
class Take:
    path: Path
    cue: dict
    image: bytes
    key: str

    @classmethod
    def load(cls, path, recipe):
        path = Path(path)
        record = json.loads(path.read_bytes())
        wire.require(str(path) == str(wire.cue_path(record)) and path.resolve() == Path.cwd()/path,
                     'Cue outside this job')
        ref = path.parent.parent/'ref'/record['ref']
        wire.require(re.fullmatch(r'[a-z0-9_]{1,48}\.png', record['ref']) and ref.resolve() == Path.cwd()/ref,
                     'Invalid reference')
        wire.require(ref.stat().st_size <= wire.POSTER, 'Oversized reference')
        image = ref.read_bytes()
        return cls(path, record, image, wire.identity(record, image, recipe))

    @property
    def outputs(self):
        dest = self.path.parent.parent/'films'
        proof = dest/'checks'/self.path.name
        stamp = dest/self.path.name
        targets = stamp.with_suffix('.mp4'), proof, stamp
        for p in targets:
            wire.require(p.resolve() == Path.cwd()/p and not p.is_symlink(), 'Invalid output location')
        return targets

    def delivered(self):
        movie, proof, stamp = self.outputs
        if not stamp.exists():
            return False
        wire.require(proof.is_file() and movie.is_file(), 'Unattributed film. Use a fresh stage.')
        record = json.loads(proof.read_bytes())
        wire.require(record['key'] == self.key and json.loads(stamp.read_bytes()) == wire.receipt(self.cue)
                     and movie.stat().st_size <= wire.FILM and wire.digest(movie.read_bytes()) == record['sha256'],
                     'Conflicting or damaged film. No files replaced.')
        return True

    def commit(self, recipe, fields, payload, check_time):
        wire.require(fields['key'] == self.key and wire.digest(payload) == fields['sha256'], 'Wrong take')
        # Detect both a changed cue and a remapped plate. The receipt is the
        # publication signal for the decoder and is always renamed last.
        wire.require(self.key == Take.load(self.path, recipe).key, 'Inputs changed while shooting')
        movie, proof, stamp = self.outputs
        wire.require(not stamp.exists(), 'A second producer delivered this shot')
        def validate(p):
            check_time()
            wire.verify(p, self.cue)
            check_time()
        install(movie, payload, validate)
        install(proof, wire.pack(dict(fields, recipe=recipe)))
        check_time()
        install(stamp, wire.pack(wire.receipt(self.cue)))


class Channel:
    def __init__(self, spec, recipe, log, stop):
        self.spec, self.recipe, self.log = spec, recipe, log
        self.process = None
        self.count = 0
        self.load = None
        self.stop = stop
        self.stopping = Event()

    def check_time(self):
        if self.stopping.is_set() or time.monotonic() >= self.stop:
            raise TimeoutError('Camera reservation closed')

    def interrupt(self):
        self.stopping.set()
        p = self.process
        if p and p.poll() is None:
            p.terminate()

    def open(self):
        start = time.monotonic()
        self.check_time()
        with self.log.open('ab') as log:
            settings = {}
            if self.spec.lease >= 0:
                settings.update(pass_fds=(self.spec.lease,), env=dict(os.environ, NIGHT_CAMERA_FD=str(self.spec.lease)))
            self.process = subprocess.Popen(self.spec.command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                            stderr=log, start_new_session=True, **settings)
        # Cancellation may have raced with Popen before a PID was available.
        if self.stopping.is_set():
            self.interrupt()
        self.check_time()
        packet = wire.receive(self.process.stdout, 0)
        wire.require(packet is not None, 'Camera unavailable')
        ready = packet[0]
        wire.require(ready['ready'] == wire.VERSION and ready['recipe'] == self.recipe, 'Mismatched camera version')
        self.count = 0
        self.load = dict(worker=self.spec.name, pid=ready['pid'], model_s=ready['load_s'],
                         ready_s=round(time.monotonic()-start, 4))
        return self.load

    def shoot(self, take):
        self.check_time()
        start = time.monotonic()
        wire.send(self.process.stdin, dict(key=take.key, cue=take.cue), take.image)
        packet = wire.receive(self.process.stdout, wire.FILM)
        wire.require(packet is not None, 'Camera departed')
        result, body = packet
        received = time.monotonic()
        wire.require(result['sequence'] == self.count, 'Out-of-order response')
        self.count += 1
        result.update(worker=self.spec.name, bytes=len(body), sent=len(take.image), pid=self.load['pid'],
                      return_s=round(received-start, 4))
        take.commit(self.recipe, result, body, self.check_time)
        return dict(result, path=str(take.path), publish_s=round(time.monotonic()-received, 4))

    def close(self, force=False):
        proc = self.process
        if not proc:
            return
        # This is our own finite child, never a system-wide process.
        if force and proc.poll() is None:
            proc.terminate()
        try:
            proc.stdin.close()
        except (BrokenPipeError, OSError):
            pass
        try:
            proc.wait(timeout=5 if force else 18)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        proc.stdout.close()
        self.process = None


class Pool:
    """A single bounded reservation across the first shot list and any retakes.

    Start before rendering references to hide model startup. All deadlines use
    a caller-owned monotonic start time. No retry can extend a reservation.
    """
    def __init__(self, specs, folder, *, recipe=None, budget=600, admitted=None, retries=1):
        wire.require(1 <= len(specs) <= 48 and len({s.name for s in specs}) == len(specs),
                     'Duplicate or invalid camera count')
        wire.require(0 < budget <= 7200 and 0 <= retries <= 3, 'Invalid camera budget')
        self.recipe = recipe or wire.description(STAGE)
        wire.require(self.recipe.get('steps') == wire.steps(), 'Camera stage recipe mismatch')
        self.folder = Path(folder)
        self.folder.mkdir(exist_ok=True, parents=True)
        self.ready = deque()
        self.active = {}
        self.retries = retries
        self.started = admitted if admitted is not None else time.monotonic()
        self.stop = self.started + budget
        self.cancelled = Event()
        self.channels = [Channel(s, self.recipe, self.folder/(s.name+'.log'), self.stop) for s in specs]
        self.calls = ThreadPoolExecutor(max_workers=len(specs), thread_name_prefix='h3')
        self.report = dict(version=wire.VERSION, recipe=self.recipe, budget=budget,
                           stations=len(specs), startup=[], shots=[], reused=[], errors=[])

    def clock(self):
        return round(time.monotonic()-self.started, 4)

    def save(self):
        self.report['elapsed_s'] = self.clock()
        install(self.folder/'batch.json', wire.pack(self.report))

    def start(self):
        wire.require(time.monotonic() < self.stop, 'No time left to open cameras')
        for channel in self.channels:
            self.active[self.calls.submit(channel.open)] = channel, None
        return self

    def deliver(self, paths, on_ready=None, poll=None):
        takes = [Take.load(p, self.recipe) for p in paths]
        wire.require(1 <= len(takes) <= 64 and len({t.path for t in takes}) == len(takes),
                     'Duplicate or invalid take list')
        waiting = deque()
        failures = {}
        for t in takes:
            if t.delivered():
                self.report['reused'].append(str(t.path))
                if on_ready:
                    on_ready(t.path)
            else:
                waiting.append(t)
        # Complete one intact pair on the next available camera, even if
        # another station is still loading. Never wait for a whole wave.
        next_poll = 0
        while waiting or any(t for _, t in self.active.values()):
            left = self.stop - time.monotonic()
            if self.cancelled.is_set():
                raise InterruptedError('Fitting stopped')
            if left <= 0:
                raise TimeoutError('Camera deadline expired')
            while self.ready and waiting:
                ch = self.ready.popleft()
                t = waiting.popleft()
                self.active[self.calls.submit(ch.shoot, t)] = ch, t
            if not self.active:
                raise RuntimeError('No camera available')
            done, _ = wait(self.active, timeout=min(left, .5), return_when=FIRST_COMPLETED)
            for task in done:
                ch, t = self.active.pop(task)
                try:
                    row = task.result()
                except Exception as error:
                    # Retire a failed worker. A healthy station may retry an
                    # unpublished shot. A lone local failure ends promptly.
                    self.report['errors'].append(dict(worker=ch.spec.name, at=self.clock(),
                        path=str(t.path) if t else None, kind=type(error).__name__))
                    self.save()
                    ch.close(force=True)
                    if t:
                        failures[t.key] = failures.get(t.key, 0) + 1
                        if failures[t.key] > self.retries or t.outputs[2].exists():
                            raise
                        waiting.appendleft(t)
                    if not (self.active or self.ready):
                        raise
                    continue
                row['at'] = self.clock()
                self.report['startup' if t is None else 'shots'].append(row)
                self.ready.append(ch)
                self.save()
                if t is not None and on_ready:
                    on_ready(t.path)
            if poll and (done or time.monotonic() >= next_poll):
                poll()
                next_poll = time.monotonic()+2
        if time.monotonic() > self.stop:
            raise TimeoutError('Last delivery outside camera deadline')
        self.save()
        return self.report

    def __enter__(self):
        return self.start()

    def __exit__(self, kind, error, tb):
        # Terminate stalled subprocesses before joining threads which might
        # still be reading their pipes. Never kill a different reservation.
        if kind:
            self.report['stopped'] = kind.__name__
        self.cancelled.set()
        for task, (ch, _) in self.active.items():
            task.cancel()
            ch.interrupt()
        with ThreadPoolExecutor(max_workers=len(self.channels)) as closing:
            list(closing.map(lambda c: c.close(force=bool(kind)), self.channels))
        self.calls.shutdown(wait=True, cancel_futures=True)
        # A launch in progress may have crossed the cancellation boundary.
        for ch in self.channels:
            if ch.process:
                ch.close(force=True)
        self.save()

class Session:
    """The same finite interface as h3session.Camera, with named stations.

    A coordinator can pass an explicit spec tuple for a private in-house test.
    Real rentals are opt-in operator configuration, never a player setting.
    Workers keep the same immutable role on every take. No UI path can
    select a command or ask a reader to open another character's movie.
    """
    def __init__(self, actor, specs, folder, *, budget=600, admitted=None, recipe=None):
        wire.require(wire.NAMES.fullmatch(actor), 'Invalid camera subject')
        self.actor = actor
        self.specs = tuple(specs)
        self.folder = Path(folder)
        self.recipe = recipe or wire.description(STAGE)
        wire.require(self.recipe.get('steps') == wire.steps(), 'Camera stage recipe mismatch')
        self.budget = budget
        self.admitted = time.monotonic() if admitted is None else admitted
        self.pool = None
        self.distributed = all(s.lease < 0 and s.name != 'local' for s in self.specs)
        self.round = 0
        self.receipts = []

    def live(self):
        return self.pool is not None

    def prepare(self, free, count=None):
        # A remote camera consumes no VRAM on the fitting host. Private
        # single-device trials keep the normal Sabin headroom requirement.
        if not self.distributed and free() < (16384 if self.live() else 71000):
            self.release()
            return False
        if self.pool is not None and not self.pool.active:
            workers = self.pool.ready
            if not workers or all(ch.process.poll() is not None for ch in workers):
                self.release()
        if self.pool is None:
            self.round += 1
            destination = self.folder / f'pass-{self.round:02d}'
            destination.mkdir(parents=True, exist_ok=False)
            if count is not None:
                wire.require(1 <= count <= 64, 'Invalid number of missing shots')
            # Starting forty-one cold workers for a single retake wastes
            # the GPU budget. Already warm cameras stay available.
            pool = Pool(self.specs[:count], destination, recipe=self.recipe,
                        budget=self.budget, admitted=self.admitted)
            try:
                self.pool = pool.start()
            except BaseException:
                pool.__exit__(*sys.exc_info())
                raise
        return True

    def pending(self, paths):
        """Validate cached deliveries before starting a reader or reserving GPUs.

        A published replacement has a renamed receipt. Authenticate it against
        the immutable source take and the camera editor's selection.
        """
        result = []
        for path in paths:
            p = Path(path)
            wire.require(len(p.parts) == 4 and p.parts[1] in (self.actor, 'eyes_'+self.actor),
                         'Foreign camera subject')
            record = json.loads(p.read_bytes())
            label = record.get('capture_label')
            if label is None:
                if not Take.load(p, self.recipe).delivered():
                    result.append(p)
                continue
            wire.require(isinstance(label, str) and re.fullmatch(re.escape(p.stem)+r'_v[0-9]+', label),
                         'Malformed selected take')
            source = Take.load(p.with_name(label+'.json'), self.recipe)
            wire.require(source.delivered() and record == dict(source.cue, name=p.stem, capture_label=label),
                         'Selected cue is not the approved film')
            expected = json.loads((p.parent.parent/'decision.json').read_bytes())
            stamp = p.parent.parent/'films'/p.name
            movie = stamp.with_suffix('.mp4')
            signature = json.loads(source.outputs[1].read_bytes())['sha256']
            wire.require(any(item['action']==p.stem and item['changed'] and
                         item['selected']['take']==label and item['selected']['film']==signature
                         for item in expected), 'Selection changed')
            wire.require(json.loads(stamp.read_bytes()) == wire.receipt(record)
                         and movie.stat().st_size <= wire.FILM and wire.digest(movie.read_bytes()) == signature,
                         'Selected film was changed')
        return result

    def during_training(self, cue_list, train, open_reader, poll):
        """Write only film files in the background. The foreground owns the UI,
        training lease and all fitted output, including on failed training.
        """
        wire.require(self.distributed and self.pool is not None, 'Training needs a separate camera GPU')
        pool = self.pool
        begin = pool.clock()
        with ThreadPoolExecutor(max_workers=1, thread_name_prefix='filming') as io:
            film = io.submit(self.film, cue_list)
            try:
                train()
                trained = pool.clock()
                if film.done():
                    film.result()
                open_reader()
                poll()
                while not film.done():
                    wait([film], timeout=.5)
                    poll()
                film.result()
            except BaseException:
                pool.cancelled.set()
                raise
        pool.report['training'] = dict(start_s=begin, end_s=trained)
        pool.save()

    def film(self, cue_list, poll=None):
        wire.require(self.pool is not None, 'Camera must be prepared first')
        paths = [Path(s) for s in Path(cue_list).read_text().splitlines() if s]
        for p in paths:
            wire.require(len(p.parts)==4 and p.parts[1] in (self.actor, 'eyes_'+self.actor),
                         'Foreign camera subject')
        try:
            return self.pool.deliver(paths, poll=poll)
        except BaseException:
            self.release(*sys.exc_info())
            raise

    def release(self, *reason):
        if self.pool is not None:
            pool, self.pool = self.pool, None
            pool.__exit__(*(reason or (None, None, None)))
            self.receipts.append(pool.report)


def private_study(actor, guard):
    """Exercise the full transport on the studio GPU under its production lock.

    This single-worker study has a separate two-hour filming limit. It must
    never be counted as a ten-minute pool, or coexist with a rental worker.
    """
    wire.require(not os.getenv('NIGHT_CAMERA_STATIONS'), 'Choose one camera configuration')
    root = Path('Camera')
    root.mkdir(exist_ok=True)
    path = Path(tempfile.mkdtemp(prefix='single-', dir=root))
    return Session(actor, [CameraSpec.local(guard)], path, budget=7200)


def configured(actor, admitted=None):
    """Opt in from the trusted coordinator process. No model work by default."""
    aliases = os.environ.get('NIGHT_CAMERA_STATIONS', '')
    if not aliases:
        return None
    names = aliases.split(',')
    wire.require(1 <= len(names) <= 48 and len(set(names)) == len(names), 'Invalid station list')
    specs = [CameraSpec.station(name) for name in names]
    root = Path('Camera')
    root.mkdir(exist_ok=True)
    folder = Path(tempfile.mkdtemp(prefix='reserve-', dir=root))
    return Session(actor, specs, folder, admitted=admitted)

