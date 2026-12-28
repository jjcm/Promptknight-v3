"""Compare H3 camera starts using an existing synthetic running take.

Run from a private scratch directory on Sabin. Each process owns one
camera in one empty directory. It acquires the same production lease and
gives it back if a player arrives. Movies and all tensors stay transient.
Only hashes, counts and wall times remain. No hosted generation.
"""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import resource
import shutil
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / 'Forge')]
import study, replay, priority, process, filmwire, filmlens, h3session, lens_loader

WORK = Path.home() / 'demoBuild/prompts-night/jobs'


def source(root):
    fixture = study.cases()['bulldog']
    spec = dict(study.request(fixture), rig='auto')
    actor = root / 'cases/bulldog'
    if ((actor / 'reference.jpg').exists() or
            json.loads((actor / 'request.json').read_bytes()) != spec or
            not (actor / 'motion-complete.json').is_file()):
        raise ValueError('Requires the completed synthetic bulldog')
    path = actor / 'runs' / spec['id']
    cue = json.loads((path / 'cues/run.json').read_bytes())
    if cue['role'] != spec['id'] or cue['name'] != 'run' or cue['ref'] != 'ref.png':
        raise ValueError('Wrong running take')
    photo = (path / 'ref/ref.png').read_bytes()
    filmwire.check(cue, photo)
    return cue, photo


def weights(engine):
    """Hash every tensor, including nonpersistent buffers and tied names."""
    torch = engine['torch']
    groups = {}
    result = {}
    for component in ('transformer', 'text_encoder', 'vae', 'audio_vae', 'color'):
        model = engine['color_encoder'] if component == 'color' else getattr(engine['pipeline'], component)
        for group, walk in [('param', model.named_parameters), ('buffer', model.named_buffers)]:
            for key, tensor in walk(remove_duplicate=False):
                if tensor.is_meta:
                    raise ValueError('Unallocated tensor')
                alias = groups.setdefault((str(tensor.device), tensor.untyped_storage().data_ptr()), len(groups))
                data = tensor.detach().contiguous().view(-1).view(torch.uint8)
                digest = sha256()
                for block in data.split(64 << 20):
                    digest.update(memoryview(block.cpu().numpy()))
                result[f'{component}/{group}/{key}'] = dict(dtype=str(tensor.dtype), shape=list(tensor.shape),
                    stride=list(tensor.stride()), alias=alias, offset=int(tensor.storage_offset()),
                    device=str(tensor.device), grad=tensor.requires_grad,
                    bytes=data.numel(), sha256=digest.hexdigest())
    if (sum(name.endswith('.qweight') for name in result) != 348 + 473 or
            sum(name.endswith('.qscale') for name in result) != 348 + 473):
        raise ValueError('Unexpected camera model layout')
    return result


def session(cue, photo):
    """Use the real first-batch entry point and then the same warm camera."""
    path = filmwire.cue_path(cue)
    run_dir = path.parent.parent
    path.parent.mkdir(parents=True)
    (run_dir/'ref').mkdir()
    (run_dir/'ref'/cue['ref']).write_bytes(photo)
    path.write_bytes(filmwire.pack(cue))
    script = Path('session.list')
    script.write_text(str(path)+'\n')
    results = []
    camera = h3session.Camera(os.environ)
    try:
        for mode in ('first', 'warm'):
            if mode == 'warm' and not camera.prepare(process.free_vram):
                raise RuntimeError('Camera did not stay warm')
            start = time.monotonic()
            camera.film(script)
            elapsed = time.monotonic()-start
            status = run_dir/'films'/path.name
            video = status.with_suffix('.mp4')
            filmwire.require(filmwire.receipt(cue)==json.loads(status.read_bytes()), 'Session receipt changed')
            filmwire.verify(video, cue)
            results.append(dict(mode=mode, seconds=round(elapsed, 3), movie_sha256=sha256(video.read_bytes()).hexdigest()))
            # The repeated synthetic take must really render, even if a
            # future camera learns to reuse an existing movie.
            status.unlink()
            video.unlink()
    finally:
        camera.release()
    log = Path('film.log').read_text(errors='replace')
    if any(log.count('Camera placed '+n+' linears directly') != 1 for n in ('348','473')):
        raise ValueError('Expected one direct camera start')
    if results[0]['movie_sha256'] != results[1]['movie_sha256']:
        raise ValueError('The running take changed on the second call')
    info = dict(mode='session', steps=filmwire.steps(), subject='synthetic bulldog', take='run', runs=results)
    Path('completed.json').write_text(json.dumps(dict(info=info), allow_nan=False))


def run(mode):
    """Invoked in the disposable camera interpreter by the lease owner."""
    cue = json.loads(Path('run.json').read_bytes())
    photo = Path('ref.png').read_bytes()
    filmwire.check(cue, photo)
    if mode == 'session':
        session(cue, photo)
        return
    start = time.monotonic()
    if mode == 'direct' and not lens_loader.eligible(h3session.STAGE, filmwire.steps()):
        raise ValueError('Unknown camera stage')
    # This exercises the actual camera loader. A direct run must also log
    # both groups of staged layers or the comparison is rejected below.
    engine = filmlens.warm(placement=mode == 'direct')
    cuda = engine['torch'].cuda
    cuda.synchronize()
    ready = time.monotonic()
    info = dict(mode=mode, steps=filmwire.steps(), ready_s=round(ready-start, 3),
                allocated_bytes=cuda.memory_allocated(), peak_bytes=cuda.max_memory_allocated(),
                reserved_bytes=cuda.max_memory_reserved(),
                host_peak_kib=resource.getrusage(resource.RUSAGE_SELF).ru_maxrss)
    tensors = weights(engine)
    frame = time.monotonic()
    movie = filmlens.take(engine, cue, photo)
    cuda.synchronize()
    info.update(take_s=round(time.monotonic()-frame, 3), movie_sha256=sha256(movie).hexdigest(),
                movie_bytes=len(movie), tensor_names=len(tensors), named_bytes=sum(t['bytes'] for t in tensors.values()))
    Path('completed.json').write_text(json.dumps(dict(info=info, tensors=tensors), allow_nan=False))


def trial(mode, root, scratch, steps):
    cue, photo = source(root)
    with tempfile.TemporaryDirectory(dir=scratch) as tmp:
        dest = Path(tmp)
        (dest / 'run.json').write_bytes(filmwire.pack(cue))
        (dest / 'ref.png').write_bytes(photo)
        cmd = [h3session.LENS, '-B', '-I', '-u', '-c',
               'import sys;sys.path.insert(0,sys.argv[1]);import camera_start;camera_start.run(sys.argv[2])',
               HERE, mode]
        env = dict(process.ENV, OMP_NUM_THREADS='6', OPENBLAS_NUM_THREADS='1', NIGHT_H3_STEPS=str(steps),
                   PI_H3_ROOT=str(Path.home()/'models/pi-h3'), H3_STEPS=str(steps))
        log = scratch / (mode+'.log')
        print(mode, 'waiting for an idle studio', flush=True)
        with replay.reserve_gpu(WORK, process, 74000):
            if min(shutil.disk_usage(p).free for p in (dest, WORK)) < 25 << 30:
                raise OSError('Keep space for players')
            if study.reserve(WORK):
                return
            try:
                ok = priority.attempt(cmd, lambda: study.reserve(WORK), env=env, cwd=dest, log=log)
            except (subprocess.CalledProcessError, InterruptedError):
                print(log.read_text(errors='replace')[-1100:], flush=True)
                raise
        if not ok:
            return
        result = json.loads((dest / 'completed.json').read_bytes())
        if mode == 'direct':
            report = log.read_text(errors='replace')
            if any('Camera placed '+n+' linears directly' not in report for n in ('348','473')):
                raise ValueError('Did not use the GPU staging path')
        print(json.dumps(result['info']), flush=True)
        return result


def compare(first, second):
    if first['info']['mode'] == second['info']['mode']:
        raise ValueError('Use one run per loader')
    if first['info']['steps'] != second['info']['steps']:
        raise ValueError('Different H3 settings')
    a, b = first['tensors'], second['tensors']
    different = sorted(name for name in set(a) | set(b) if a.get(name) != b.get(name))
    if different:
        raise ValueError(f'{len(different)} different parameters or buffers. First is {different[0]}')
    if first['info']['movie_sha256'] != second['info']['movie_sha256']:
        raise ValueError('Movie bytes differ')
    return dict(subject='synthetic bulldog', take='run', width=1024, height=576, frames=124, steps=first['info']['steps'],
                layers=821, exact_tensors=True, exact_movie=True,
                tensor_manifest_sha256=sha256(filmwire.pack(a)).hexdigest(),
                runs=[trial['info'] for trial in (first, second)])


def main():
    os.umask(0o077)
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('root', type=Path)
    modes = ap.add_mutually_exclusive_group()
    modes.add_argument('--direct-first', action='store_true')
    modes.add_argument('--session', action='store_true', help='Time one cold and one warm take in the local worker')
    ap.add_argument('--steps', type=int, choices=(2,4), default=4)
    opt = ap.parse_args()
    study.offline()
    for key in tuple(process.ENV):
        if key.startswith(('FAL_', 'STRIPE_', 'OPENAI_', 'AZURE_', 'AWS_', 'NIGHT_')):
            del process.ENV[key]
    root = opt.root.resolve(strict=True)
    if root.name != study.STUDY or Path.cwd() == root or WORK in Path.cwd().parents:
        raise ValueError('Use a private scratch directory')
    scratch = Path.cwd() / 'measure'
    scratch.mkdir(mode=0o700)
    results = []
    order = ('direct', 'stock') if opt.direct_first else ('stock', 'direct')
    for mode in (('session',) if opt.session else order):
        while True:
            result = trial(mode, root, scratch, opt.steps)
            if result:
                results.append(result)
                break
            print('Yielded to player', flush=True)
            time.sleep(5)
    if not opt.session:
        print(json.dumps(compare(*results)), flush=True)


if __name__ == '__main__':
    main()
