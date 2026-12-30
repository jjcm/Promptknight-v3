"""Render synthetic camera pairs for one subject. Labels come from its own forward kinematics."""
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


def collect(actor, cfg, count, seed=SEED):
    import camera
    import pose
    rng = np.random.default_rng(seed)
    bank = {}
    for i in range(count):
        p = pose.sample(actor, .03, g=-1, aim=.73) if not i else practice(actor, rng)
        # Match the film plate. A little random pigment strength helps the
        # model depend on silhouette and texture when colors wash out.
        views, meta = camera.pair(actor, p, cfg, scale=SCALE, power=rng.uniform(.5,.78), gear=False)
        for name, image in zip(('front', 'side'), views):
            bank.setdefault(name, []).append(image)
            bank.setdefault(name+'_uv', []).append(meta[name+'_uv'])
        if i % 128 == 127:
            print('Rehearsed', i+1, 'poses', flush=True)
    return {k: np.stack(v) for k, v in bank.items()}
