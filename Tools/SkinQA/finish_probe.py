"""Verify that final CPU work can leave Sabin to the other lane.

Use isolated copies of completed synthetic films. Never use a player
credential, launch a camera or take the studio's actual GPU reservation.
"""
from contextlib import chdir, ExitStack
import argparse
import fcntl
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time


HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import study

def perform(root, item, suffix, scratch):
    import courier, produce, production_checkpoint as checkpoint
    label = study.slot(item, suffix)
    target = root / 'cases' / label
    if target.is_symlink() or not target.is_dir():
        raise ValueError('Select an existing study directory')
    recut = target / 'recut.json'
    # A correction began with an earlier cut. Match the inputs of that
    # original correction so that the final rehearsal has the same poses.
    source = courier.read(recut)['source'] if recut.exists() else label
    if not source.startswith(item['name']) or source != study.slot(item, source[len(item['name']):]):
        raise ValueError('Unknown source')
    base = root / 'cases' / source
    key = study.request(item)['id']
    package = Path('Export') / (key + '.pns')
    portrait = Path('Portraits') / (key + '.png')
    if base.is_symlink() or not base.is_dir() or (base / 'reference.jpg').exists():
        raise ValueError('Expected an isolated synthetic run')
    study.private(base)
    if shutil.disk_usage(scratch).free < 30 << 30:
        raise ValueError('Reserve space for player work')
    with tempfile.TemporaryDirectory(dir=scratch) as tmp, chdir(tmp):
        with (base / 'study.lock').open('rb') as lock:
            fcntl.flock(lock, fcntl.LOCK_SH | fcntl.LOCK_NB)
            state = courier.read(base / 'state.json')
            req = courier.spec(study.request(item))
            if (courier.read(base / 'request.json') != req or study.visual_hold(base, item)
                    or state['stage'] != 'ready' or state['revision'] != produce.REVISION
                    or state['result'] != checkpoint.digest(base / package)
                    or state['portrait'] != checkpoint.digest(base / portrait)):
                raise ValueError('Select a verified package at the current revision')
            for name in ('assets', 'Binds', 'Art', 'Expressions', 'runs', 'Stunts', 'Readers'):
                shutil.copytree(base / name, name)
            for name in ('spec.json', 'tracking.json', 'binding.json', 'request.json', 'session.list',
                         'choices.json', 'motion-complete.json'):
                shutil.copyfile(base / name, name)
        if target != base:
            with (target / 'study.lock').open('rb') as lock:
                fcntl.flock(lock, fcntl.LOCK_SH | fcntl.LOCK_NB)
                if courier.read(recut) != dict(source=base.name, result=state['result']):
                    raise ValueError('Wrong correction input')
                state = courier.read(target / 'state.json')
                if (study.visual_hold(target,item) or state['stage'] != 'ready'
                        or courier.read(target / 'request.json') != req
                        or state['result'] != checkpoint.digest(target / package)
                        or state['portrait'] != checkpoint.digest(target / portrait)):
                    raise ValueError('Wrong correction result')
        class TestFinish(produce.Production):
            def gpu(self, *args):
                raise ValueError('No GPU during final checks')
            def finish(self):
                if os.environ.get("CUDA_VISIBLE_DEVICES") != "-1" or produce.ENV.get("CUDA_VISIBLE_DEVICES") != "-1":
                    raise ValueError("Final subprocesses should use CPU")
                with Path('reservation').open("a") as other:
                    fcntl.flock(other, fcntl.LOCK_EX | fcntl.LOCK_NB)
                    super().finish()
        job = TestFinish(req)
        job.design()
        if not checkpoint.complete(job):
            raise ValueError('Incomplete or mismatched source')
        started = time.monotonic()
        with ExitStack() as stub:
            job.guard = stub.enter_context(Path('reservation').open("a"))
            fcntl.flock(job.guard, fcntl.LOCK_EX | fcntl.LOCK_NB)
            job.final_stage(stub)
        seconds = time.monotonic() - started
        result = courier.read(Path("state.json"))
        if result["stage"] != "ready" or not checkpoint.complete(job):
            raise ValueError('Source recordings or completion status changed')
        # Model an interrupted final write. The disposable copy keeps its
        # checked films, fits and post-stretch weights. Remove one derived
        # action to ensure the resumed edit does not depend on a stale cut.
        skin, icon = checkpoint.digest(package), checkpoint.digest(portrait)
        if not checkpoint.surface_ready(job):
            raise ValueError("Missing surface receipt")
        (job.runfolder / 'cut' / 'idle.npz').write_bytes(b'interrupted')
        job = TestFinish(req)
        job.design()
        if not checkpoint.complete(job):
            raise ValueError('Camera receipt lost after interrupted edit')
        started = time.monotonic()
        with ExitStack() as stub:
            job.guard = stub.enter_context(Path('reservation').open("a"))
            fcntl.flock(job.guard, fcntl.LOCK_EX | fcntl.LOCK_NB)
            job.final_stage(stub)
        resumed = time.monotonic() - started
        if not checkpoint.surface_ready(job) or courier.read(Path('state.json'))['stage']!='ready':
            raise ValueError('Failed to recover a partial edit')
        record = dict(case=item['name'], tracks=len(courier.read(package.with_suffix('.json'))['tracks']),
                      interrupted_recut=True, second_seconds=round(resumed,3),
                      stable_skin=skin == checkpoint.digest(package), stable_portrait=icon == checkpoint.digest(portrait),
                      seconds=round(seconds, 3), cpu=True, released=True,
                      identical_skin=state['result'] == checkpoint.digest(package),
                      identical_portrait=state['portrait'] == checkpoint.digest(portrait))
        print("Replayed", json.dumps(record, sort_keys=True), flush=True)
        return record


if __name__ == '__main__':
    os.umask(0o077)
    study.offline()
    os.environ.update(NIGHT_CPU_FINISH='1', CUDA_VISIBLE_DEVICES='-1')
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("actors", nargs="+")
    parser.add_argument('--forearms', action='store_true',
                        help='Accept the same optional, offline mantis study as study.py')
    args = parser.parse_args()
    if args.forearms:
        if not any(a.partition('+')[0] == 'mantis' for a in args.actors):
            parser.error("The private four-foot study applies only to the mantis")
        os.environ['NIGHT_STUDY_FOREARMS'] = study.request(study.cases()['mantis'])['id']
    root = study.private(args.root.resolve(strict=True))
    scratch = study.private(Path.cwd())
    sys.path.insert(0, str(HERE.parent / 'Forge'))
    records = []
    for actor in args.actors:
        name, _, suffix = actor.partition("+")
        records.append(perform(root, study.cases()[name], suffix, scratch))
    if not all(r['identical_skin'] and r['identical_portrait'] and r['stable_skin'] and r['stable_portrait']
               for r in records):
        raise SystemExit("Output changed and needs review")
