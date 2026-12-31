#!/usr/bin/env python3
"""Offline prompt-to-rig workshop. No accounts, sockets, job queue or generative API."""
from __future__ import annotations

import argparse
import contextlib
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time
import traceback

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
import engine
for variable in ['OPENBLAS_NUM_THREADS', 'OMP_NUM_THREADS', 'MKL_NUM_THREADS', 'VECLIB_MAXIMUM_THREADS']:
    os.environ[variable] = '1'
sys.dont_write_bytecode = True
DEMO = {
    'sky-quilt.glb': '3a54b78fd4737c7349f2bb8d97390eff29653372caf35533d5e90e8181e2d510',
    'fin-stroke.npz': '5244e1b4db2593beef1fbb08b0cee5a50ffd0bd9828936cd3fae80f22fa3daf4',
    'fin-stroke.mp4': '59ee21ac331ed82bd58236a30d7bf4a15ba95ceebc9083eab653fe716ddb1272',
}
DEMO_PROMPT = 'A chubby sky manta with two great quilted emerald wings, a cream underside and a single long tail.'


REPAIR_MODEL = {'switchyard.glb': '19751649997c8eaca35819d12eca59427e50e55e6319274c8579baa058bb9c50'}
REPAIR_PROMPT = 'A red panda stationmaster standing upright on two short legs with a striped tail.'


def example(assets=DEMO):
    paths = []
    for name, expected in assets.items():
        path = ROOT/'assets'/name
        if path.is_symlink() or not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError('Missing or altered example '+name)
        paths.append(path)
    return paths


def doctor():
    import importlib
    example()
    example(REPAIR_MODEL)
    if not shutil.which('c++'):
        raise ValueError('Install a C++17 compiler in PATH for CPU rasterization')
    for name in ('numpy', 'scipy', 'PIL', 'cv2', 'trimesh', 'networkx', 'xatlas', 'pymeshlab',
                 'skimage', 'fast_simplification', 'rtree', 'studio', 'anatomy', 'fit', 'pack'):
        importlib.import_module(name)
    print('Demo verified. CPU geometry and motion imports passed.')
    print('Movie export', 'available' if shutil.which('ffmpeg') else 'requires ffmpeg in PATH')


def review(file, out, movie, receipt):
    from inspect_rig import Player, measure
    import workshop
    import showcase
    player = Player(file)
    check = measure(player)
    workshop.dump(out/'inspection.json', check)
    receipt['inspection'] = {'passed': check['passed'], 'sha256': check['sha256']}
    for index, name in enumerate(player.clips):
        # Clip names are untrusted data, never path components.
        showcase.sheet(player, name, out/f'views-{index}.png')
        if movie:
            showcase.movie(player, name, out/f'playback-{index}.mp4')
    if not check['passed']:
        raise ValueError('Exported skin failed playback. See inspection.json and the frame sheets.')


def run(args):
    if args.action == 'doctor':
        doctor()
        return
    import workshop
    if args.action == 'plan':
        import design
        spec, art = design.plan(args.description)
        print(json.dumps(dict(body=spec['rig'], walking_pairs=spec.get('pairs'), art=art), indent=2))
        return
    if args.movie and not shutil.which('ffmpeg'):
        raise ValueError('Install ffmpeg or omit --movie')
    if args.action == 'demo':
        args.mesh, args.points, args.film = example()
        args.description, args.movement = DEMO_PROMPT, 'run'
    if args.action == 'repair-demo':
        args.mesh, = example(REPAIR_MODEL)
        args.description, args.film, args.points = REPAIR_PROMPT, None, None
    if args.action == 'build' and args.film and not args.points:
        if not all(shutil.which(name) for name in ('ffmpeg', 'ffprobe')):
            raise ValueError('Raw take reading requires ffmpeg and ffprobe in PATH')
    for attr in ('mesh', 'points', 'film', 'concept'):
        name = getattr(args, attr, None)
        if name:
            p = Path(name).expanduser().resolve(strict=True)
            if not p.is_file():
                raise ValueError('Expected a local file for '+attr)
            setattr(args, attr, p)
    out = Path(args.out).expanduser().absolute()
    if out.exists() or out.is_symlink():
        raise ValueError('Choose a new output folder. Existing results are never overwritten.')
    out.mkdir(parents=True, mode=0o700)
    out = out.resolve()
    t = time.monotonic()
    receipt = dict(schema=1, mode=args.action, attempts=[], passed=False, stage='setup')

    def stage(label):
        receipt['stage'] = label
        workshop.dump(out/'receipt.json', receipt)

    try:
        if args.action == 'inspect':
            stage('check playback')
            review(args.mesh, out, args.movie, receipt)
        else:
            stage('identify anatomy')
            spec = workshop.route(args.description)
            receipt['body'] = spec['rig']
            receipt['prompt_included'] = False
            # Native stages use local relative folders. Do not share any
            # intermediates between builds or load captures from another rig.
            with tempfile.TemporaryDirectory(prefix='rig-', dir=out) as tmp, contextlib.chdir(tmp):
                stage('validate input')
                src = Path('source.glb')
                receipt['input'] = workshop.canonical(args.mesh, src)
                stage('bind and stress test')
                compare = args.action == 'repair-demo'
                concept = None
                if getattr(args, 'concept', None):
                    import sculpt
                    concept = Path('concept.png')
                    sculpt.cutout(args.concept).save(concept)
                    receipt['concept_sha256'] = workshop.digest(args.concept)
                actor, cfg = workshop.bind(src, spec, out, receipt, capture_initial=compare, concept=concept)
                if args.film and not args.points:
                    import compare_pair
                    stage('learn landmarks and compare silhouettes')
                    clips = {args.movement: compare_pair.fit(actor, cfg, args.film, out, receipt, args.movement)}
                    receipt['motion'] = 'CPU reading of paired footage'
                elif args.points:
                    stage('fit paired observations')
                    clip = workshop.solve(actor, cfg, args.points, args.film, out, receipt, args.movement)
                    clips = {args.movement: clip}
                    receipt['motion'] = 'paired observations'
                else:
                    clips = {'mobility': workshop.motion_test(actor)}
                    receipt['motion'] = 'procedural stress sample'
                stage('export')
                import low_tail
                import pack
                # Add the brush only after fitting. Input points and reference views
                # stay in the exact capture hierarchy, even for animated tails.
                actor, clips, brush = low_tail.install(actor, clips)
                if brush:
                    receipt['tail'] = brush
                    workshop.dump(out/'export-skeleton.json', dict(
                        names=actor.names, parent=actor.parent.tolist(),
                        rest=actor.p.tolist(), size=actor.meta['size']))
                workfile = Path('candidate.glb')
                pack.editable(actor, src, workfile, clips)
                stage('check playback')
                review(workfile, out, args.movie, receipt)
                if compare:
                    stage('compare recovered poses')
                    import recovery_demo
                    recovery_demo.compare(Path('first.glb'), workfile, out, receipt)
                workfile.replace(out/'character.glb')
        receipt.update(passed=True, stage='complete')
    except Exception as exc:
        receipt.update(error=type(exc).__name__, reason=str(exc)[:360])
        raise
    finally:
        receipt['elapsed_seconds'] = round(time.monotonic()-t, 2)
        workshop.dump(out/'receipt.json', receipt)
    print('Passed', out, f"({receipt['elapsed_seconds']} s)")


def main():
    from workshop import MOVEMENTS
    os.umask(0o077)
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--debug', action='store_true')
    commands = p.add_subparsers(dest='action', required=True)
    commands.add_parser('doctor', help='Check native dependencies and the demo checksums')
    for name in ('plan', 'demo', 'repair-demo', 'build', 'inspect'):
        sub = commands.add_parser(name)
        if name in ('plan', 'build'):
            sub.add_argument('--description', required=True, help='Short description of a character and stance')
        if name != 'plan':
            sub.add_argument('--out', required=True, help='New private directory for this run')
            sub.add_argument('--movie', action='store_true', help='Also export silent multi-view MP4s')
        if name in ('inspect','build'):
            sub.add_argument('--mesh', type=Path, required=True, help='One local, self-contained GLB')
        if name == 'build':
            sub.add_argument('--concept', type=Path,
                             help='Original transparent PNG for comparing front and back markings')
            sub.add_argument('--points', type=Path, help='24 fps front/side observations as a numeric NPZ')
            sub.add_argument('--film', type=Path, help='Read a paired take, or verify the film digest with --points')
            sub.add_argument('--movement', choices=MOVEMENTS, default='run')
    args = p.parse_args()
    try:
        with engine.private_imports():
            run(args)
    except Exception as e:
        if args.debug:
            traceback.print_exc()
        print('Stopped at a check.', str(e) or type(e).__name__, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
