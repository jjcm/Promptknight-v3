"""Finite, isolated H3 worker for an authorized GPU. Standard I/O only.

The worker owns its own lease on this host. A prompt never chooses a host,
a filesystem root or an executable. The model remains warm while the owning
process has work and is released on EOF, an idle timeout or an error.
"""
import contextlib
import fcntl
import gc
import json
import os
from pathlib import Path
import select
import shutil
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import filmwire as wire
import lens_loader
import process
from h3session import STAGE

BASE = Path.home()/'demoBuild/prompts-night'
LEASE = BASE/'jobs/production.lock'
CACHE = BASE/'studies/camera-scratch'
IDLE_LIMIT = 120
MAX_TASKS = 96


@contextlib.contextmanager
def private():
    """No user data or cached takes survive a normal departure."""
    os.umask(0o077)
    CACHE.mkdir(parents=True, exist_ok=True)
    LEASE.parent.mkdir(parents=True, exist_ok=True)
    passed = os.environ.pop('NIGHT_CAMERA_FD', '')
    with (os.fdopen(int(passed), 'a') if passed else LEASE.open('a')) as guard:
        wire.require(os.path.samestat(os.fstat(guard.fileno()), LEASE.stat()), 'Unrecognized GPU lease')
        os.set_inheritable(guard.fileno(), False)
        fcntl.flock(guard, fcntl.LOCK_EX | fcntl.LOCK_NB)
        wire.require(process.free_vram() >= 71000, 'Insufficient free VRAM')
        wire.require(shutil.disk_usage(CACHE).free > 4*(1 << 30), 'Camera scratch space exhausted')
        with tempfile.TemporaryDirectory(prefix='stage-', dir=CACHE) as path:
            before = Path.cwd()
            try:
                os.chdir(path)
                yield
            finally:
                os.chdir(before)


def warm(*, placement=True):
    """Load the same local weights and attention settings as production.

    H3 supports a queue ending in a stop marker. Start with that marker in
    our empty private directory. The initialized render function is then
    available without generating a throwaway take or polling another job.
    """
    os.environ.update(H3_STEPS=str(wire.steps()), PI_H3_ROOT=str(Path.home()/'models/pi-h3'),
                      HF_HUB_OFFLINE='1', TRANSFORMERS_OFFLINE='1',
                      OMP_NUM_THREADS='6', OPENBLAS_NUM_THREADS='1')
    marker = Path('queue/stop')
    marker.parent.mkdir()
    marker.touch()
    sys.path.insert(0, str(STAGE.parent))
    sys.argv = [str(STAGE)]
    return lens_loader.run_stage(STAGE, wire.steps(), placement=placement)


def take(engine, cue, image):
    wire.require(process.free_vram() >= 16384, 'GPU headroom lost')
    # Everything goes into a brand-new private run, including retries.
    path = wire.cue_path(cue)
    run = path.parent.parent
    path.parent.mkdir(parents=True)
    (run/'ref').mkdir()
    (run/'ref'/cue['ref']).write_bytes(image)
    path.write_bytes(wire.pack(cue))
    try:
        engine['render'](path)
        result = run/'films'/path.name
        meta = json.loads(result.read_bytes())
        wire.require(wire.receipt(cue) == meta, 'Camera receipt changed')
        movie = result.with_suffix('.mp4')
        wire.require(0 < movie.stat().st_size <= wire.FILM, 'Invalid movie size')
        return movie.read_bytes()
    finally:
        shutil.rmtree(run)
        gc.collect()
        engine['torch'].cuda.empty_cache()


def serve(source, sink):
    with private():
        start = time.monotonic()
        recipe = wire.description(STAGE)
        engine = warm()
        wire.send(sink, dict(ready=wire.VERSION, recipe=recipe,
                             load_s=round(time.monotonic()-start, 4), pid=os.getpid()))
        for index in range(MAX_TASKS):
            if not select.select([source], [], [], IDLE_LIMIT)[0]:
                return
            packet = wire.receive(source, wire.POSTER)
            if packet is None:
                return
            fields, image = packet
            cue = fields['cue']
            key = wire.identity(cue, image, recipe)
            wire.require(fields.get('key') == key, 'Wrong camera or inputs')
            t = time.monotonic()
            film = take(engine, cue, image)
            wire.send(sink, dict(key=key, sequence=index, sha256=wire.digest(film),
                                 seconds=round(time.monotonic()-t, 4),
                                 peak_mib=round(engine['torch'].cuda.max_memory_allocated() / 2**20)), film)


if __name__ == '__main__':
    # Keep CUDA, library and renderer diagnostics away from the protocol,
    # including writes made below Python's sys.stdout by a native library.
    with os.fdopen(os.dup(1), 'wb') as output:
        os.dup2(2, 1)
        serve(sys.stdin.buffer, output)
