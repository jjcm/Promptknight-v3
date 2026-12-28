"""Summarise paired offscreen passes. Read local logs but publish only aggregate metrics and hashes."""
from pathlib import Path
import argparse
import hashlib
import json
import re

import numpy as np

from gpu_passes import ROOT, OUT, WORK, PRESETS, take

ROUTES = ((712, 0), (712, 1), (712, 2), (8179, 2), (8179, 1), (8179, 0))


def collect(tag, seed, tier, mount):
    path = ROOT / 'Saved' / (tag + '.log')
    log = path.read_text(errors='replace')
    for text in (f'Night launch 1 humans on seed {seed}', f'Night times recorded {tag}',
                 '-NightFront=4', '-NightHz=60', f'-NightQuality={tier}', '-NightSkin=sol'):
        if text not in log:
            raise ValueError(f'{tag} missing {text}')
    if re.search(r'error: |ensure condition failed|night video override|night video unavailable', log, re.I):
        raise ValueError(f'Check {tag} diagnostics')
    if tier and f'Night video {PRESETS[tier]}, verified' not in log:
        raise ValueError(f'Check {tag} video preset')
    data = take(tag, seed, tier)
    if data['matchedSequence'] != data['frames']:
        raise ValueError(f'Missed Unreal CSV sample in {tag}')
    if mount is not None and ('-NightFineMounts' in log) != mount:
        raise ValueError(f'Incorrect mount setting for {tag}')
    # The data have independent frame pacing. Use all frames, including stalls.
    game = np.genfromtxt(WORK / tag / 'Saved/QA/Timing' / (tag + '.csv'), delimiter=',', names=True)
    include = (game['phase'] == 4) & (game['elapsed'] <= 20)
    wall = np.diff(game['wall_ms'], prepend=0)[include]
    if int(include.sum()) != data['frames'] or game['alive'][include].max() != 100:
        raise ValueError(f'Check roster or sample window for {tag}')
    measures = dict(fps=data['fps'], within60Hz=data['within60Hz'], wallP95=data['ms']['wall']['p95'],
                    **{key: data['ms'][key]['median'] for key in ('game', 'render', 'gpu', 'rhi')})
    stat = lambda label: data['project'][label]['mean']
    timers = ('Animation', 'Bot', 'Fighter', 'Solve', 'PublishPose', 'Ensemble', 'HUD', 'FX', 'Cars')
    if mount is not None:
        timers += ('UploadBones', 'WeaponMount', 'PoseEffects')
        measures.update(mounts=stat('Mounts'), mountVertices=stat('MountVerts'), chestCallbacks=stat('ChestCalls'))
    measures['statsMean'] = {key: stat(key) for key in timers if key in data['project']}
    top = ('Basepass', 'ShadowDepths', 'RenderDeferredLighting', 'RenderVelocities',
           'SSAO', 'ShadowProjection', 'SkyAtmosphereEditor', 'Postprocessing', 'Unaccounted')
    measures['metalMedian'] = {key: data['metal'][key]['median'] for key in top if key in data['metal']}
    return dict(seed=seed, preset=PRESETS[tier], frames=data['frames'],
                sourcePair=hashlib.sha256((data['sampleSHA256']+data['captureSHA256']).encode()).hexdigest(),
                verifiedFrameIds=data['matchedSequence'], **measures), wall


def compare(first, second, mounting):
    output = []
    for i, (stem, label) in enumerate(zip((first, second), ('before', 'after'))):
        runs, samples = zip(*(collect(stem+chr(97+j), seed, tier, i == 0 if mounting else None)
                              for j, (seed, tier) in enumerate(ROUTES)))
        wall = np.concatenate(samples)
        if len({row['sourcePair'] for row in runs}) != len(runs):
            raise ValueError(f'Repeated evidence for {label}')
        perf = dict(phase=label, frames=len(wall), fps=round(1000. / wall.mean(), 2),
                    meanRunFPS=round(float(np.mean([r['fps'] for r in runs])), 2),
                    p95ms=round(float(np.quantile(wall, .95)), 3),
                    within60Hz=int((wall <= 1000 / 60).sum()))
        if mounting:
            n = sum(r['mounts'] * r['frames'] for r in runs)
            if n <= 0:
                raise ValueError(f'Missing mounts in {label}')
            perf.update(verticesPerMount=round(sum(r['mountVertices'] * r['frames'] for r in runs) / n, 1),
                        mountMS=round(float(np.mean([r['statsMean']['WeaponMount'] for r in runs])), 4))
        print(label, perf)
        output.append(dict(summary=perf, runs=runs))
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pose-pair', nargs=2, metavar=('OLD', 'NEW'))
    parser.add_argument('--mount-pair', nargs=2, metavar=('FULL', 'SCALED'))
    parser.add_argument('--output', type=Path, default=OUT / 'Island070.json')
    args = parser.parse_args()
    if not args.pose_pair and not args.mount_pair:
        parser.error('Supply the two series name prefixes')
    evidence = dict(
        machine='Apple M2 Ultra, 64 GB, Metal, 1920 × 1080 at 100 percent scale.',
        mode='Unreal 5.9 editor game, offscreen. VSync and audio off. Sol in a 100-fighter Solo rain round.',
        route='Skipper on two seeds with three presets in reverse order for the second seed. Continuous first 20 seconds of battle with a fixed 60 Hz simulation.',
        method='Wall time includes slow frames. FPS uses all frame intervals. meanRunFPS gives equal weight to each of six runs. Asynchronous GPU statistics can include waits. Project timings can overlap, and nested timers are included in parent timers.',
        units='Times in milliseconds. Engine threads and GPU passes use medians. Actor counts, vertices, project timers and chest callbacks use arithmetic means per frame.',
        limits='Independent fights can diverge. CPU and GPU load vary. These figures describe the sampled routes and machine only.')
    if args.pose_pair:
        evidence['pose'] = dict(change='Publish each deferred pose before rendering. Stagger idle chest ticks away from the camera. The original group ran first.',
                                series=compare(*args.pose_pair, False))
    if args.mount_pair:
        evidence['mounts'] = dict(change='Use screen size to simplify distant mechanical mounts, preserving joint and weapon motion. Each pair alternates which setting runs first.',
                                  series=compare(*args.mount_pair, True))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(evidence, indent=2, allow_nan=False) + '\n')


if __name__ == '__main__':
    main()
