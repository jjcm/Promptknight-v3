"""Recover a known 3D movement from two rendered views, then measure the exported GLB.

Synthetic motion exercises the whole local reader. This is a regression test, not
an estimate of success on unseen characters or real image-to-video footage.
"""
import argparse
import contextlib
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SUBJECTS = {
    'sol': 'A knight in shining silver armor',
    'dash': 'A little corgi dog on four legs',
    'sumi': 'An octopus with eight tentacles',
}
FRAMES = 60
FPS = 24


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def record(mesh, description, folder):
    import camera
    import pose
    import workshop
    from PIL import Image
    surface = Path('rest.glb')
    workshop.canonical(mesh, surface)
    actor, cfg = workshop.bind(surface, workshop.route(description), folder, {'attempts': []})
    ref = np.array(Image.open(folder/'reference.png'))
    command = ['ffmpeg', '-nostdin', '-v', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgb24',
               '-s', '1280x720', '-r', str(FPS), '-i', '-', '-vf', 'scale=832:480:flags=area',
               '-an', '-c:v', 'libx264', '-threads', '2', '-pix_fmt', 'yuv420p', '-crf', '19',
               '-n', str(folder/'paired.mp4')]
    expected = []
    with subprocess.Popen(command, stdin=subprocess.PIPE) as writer:
        for i in range(FRAMES):
            t = i/FPS
            ramp = .5 - .5*np.cos(np.pi*min(1., i/11.))
            p = pose.sample(actor, .03 + 1.36*t + .04*np.sin(t*6), speed=ramp*(1.25 - .52*np.cos(t*3.5)),
                            direction=ramp*.33*np.sin(4*t), g=-1, aim=.73)
            frame = camera.studio_ref(actor, p, cfg, power=.66+.072*np.sin(t*4), gear=False)
            if i == 0 and not np.array_equal(ref, frame):
                raise ValueError('Synthetic film did not begin on the supplied reference')
            writer.stdin.write(frame.tobytes())
            expected.append(p.p.copy())
    if writer.returncode:
        raise RuntimeError('Failed to encode the paired take')
    return actor.names, np.stack(expected)


def check(folder, names, expected):
    from inspect_rig import Player
    out = folder/'observed'
    player = Player(out/'character.glb')
    if [node['name'] for node in player.glb.doc['nodes'][1:]] != list(names):
        raise ValueError('Joint mismatch between the source and exported skin')
    times, transforms = player.clips['run']
    if len(times) != FRAMES or not np.allclose(times, np.arange(FRAMES)/FPS, atol=1e-6, rtol=0):
        raise ValueError('Unexpected animation clock')
    # Strip the inverse bind. Convert glTF metres to game coordinates in centimetres.
    origins = (transforms @ np.linalg.inv(player.inverse))[..., :3, 3]
    actual = origins[..., [2, 0, 1]] * [100., -100., 100.]
    error = np.linalg.norm(actual - expected, axis=-1)
    if not np.isfinite(error).all():
        raise ValueError('Non-finite key data')
    receipt = json.loads((out/'receipt.json').read_bytes())
    winner, = [r for r in receipt['reprojection'] if r['selected']]
    if not receipt['passed'] or winner['solve']['film'] != digest(folder/'paired.mp4'):
        raise ValueError('Result was rejected or belongs to a different film')
    return dict(joints=len(names), samples=error.size, film=winner['solve']['film'],
                glb=digest(out/'character.glb'), selected_pass=winner['index'],
                mean_cm=round(float(error.mean()), 4), p95_cm=round(float(np.percentile(error, 95)), 4),
                peak_cm=round(float(error.max()), 4), front=winner['front'], side=winner['side'])


def run(scripts, name, folder):
    import engine
    folder.mkdir(mode=0o700)
    mesh = ROOT/'Art'/'Local'/(name+'.glb')
    with engine.private_imports(), tempfile.TemporaryDirectory(dir=folder) as tmp, contextlib.chdir(tmp):
        names, truth = record(mesh, SUBJECTS[name], folder)
    # No supplied observations. Truth remains in this process during the entire reconstruction.
    subprocess.run([sys.executable, '-IB', scripts/'rig.py', 'build', '--mesh', mesh,
                    '--description', SUBJECTS[name], '--film', folder/'paired.mp4',
                    '--movement', 'run', '--out', folder/'observed'], cwd=folder, check=True)
    result = check(folder, names, truth)
    np.save(folder/'truth.npy', truth, allow_pickle=False)
    result['mesh'] = digest(mesh)
    print(name, result['joints'], 'joints, mean distance', result['mean_cm'], 'cm, p95', result['p95_cm'], 'cm')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--actor', choices=SUBJECTS)
    parser.add_argument('--workshop', type=Path, default=ROOT/'Skills'/'prompt-to-rig')
    args = parser.parse_args()
    scripts = args.workshop.resolve(strict=True)/'scripts'
    sys.path.insert(0, str(scripts))
    folder = args.out.expanduser().absolute()
    folder.mkdir(parents=True, mode=0o700)
    summary = dict(source='synthetic', fps=FPS, frames=FRAMES, size=[832, 480], actors={})
    for subject in ([args.actor] if args.actor else SUBJECTS):
        summary['actors'][subject] = run(scripts, subject, folder/subject)
        (folder/'results.json').write_text(json.dumps(summary, indent=2)+'\n')
    if any(x['mean_cm'] > 3 or x['p95_cm'] > 8 for x in summary['actors'].values()):
        raise SystemExit('Known-motion regression. Inspect the individual joints.')


if __name__ == '__main__':
    main()
