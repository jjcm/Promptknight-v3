"""Render synthetic camera pairs for one subject. Labels come from its own forward kinematics."""
from concurrent.futures import ThreadPoolExecutor
import os

import numpy as np

SCALE = .2
SEED = 86103


def practice(actor, rng):
    import camera
    import pose
    p = camera.rehearse(actor, rng)
    if actor.kind == 'ray' and 'wing' not in actor.aux and rng.random() < .78:
        # The glide rehearsal keeps fins near level. Video also shows the
        # two extreme bank poses. Include them in training, in no fixed order.
        amplitude, curl = rng.uniform(-1.3, 1.25), rng.uniform(-1.1, 1.2)
        for side, sign in pose.SIDES:
            bias = rng.normal(0, .11)
            for n in range(8):
                angle = amplitude + bias + curl * n / 8 + rng.normal(0, .06)
                p.r[p.idx[f'fin{side}{n}']] = p.r[0] @ pose.rx(sign*angle)
        p.fk()
    return p


def ordered(fn, samples):
    """Keep time order and bound CPU and per-frame scratch memory."""
    threads = getattr(os, 'process_cpu_count', os.cpu_count)() or 1
    if hasattr(os, 'sched_getaffinity'):
        threads = min(threads, len(os.sched_getaffinity(0)))
    if threads < 2:
        yield from map(fn, samples)
        return
    with ThreadPoolExecutor(max_workers=min(4, threads)) as workers:
        yield from workers.map(fn, samples)


def collect(actor, cfg, count, seed=SEED):
    import camera
    import pose
    rng = np.random.default_rng(seed)
    bank = {}
    # Bones, weights and tint are immutable throughout this rehearsal.
    # Material strength varies. Only the alpha column changes with strength.
    palette = camera.pigment(actor, 1.)

    def render(sample):
        p, power = sample
        marks = palette.copy()
        marks[:, 3] *= power
        return camera.pair(actor, p, cfg, scale=SCALE, marks=marks, gear=False)

    def samples():
        # Consume every random draw here, independent of completion order.
        for i in range(count):
            p = pose.sample(actor, .03, g=-1, aim=.73) if not i else practice(actor, rng)
            yield p, rng.uniform(.5, .78)

    for i, (views, meta) in enumerate(ordered(render, samples())):
        for name, image in zip(('front', 'side'), views):
            bank.setdefault(name, []).append(image)
            bank.setdefault(name+'_uv', []).append(meta[name+'_uv'])
        if i % 128 == 127:
            print('Rehearsed', i+1, 'poses', flush=True)
    return {k: np.stack(v) for k, v in bank.items()}
