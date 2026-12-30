"""Reproject a provisional solution and check it against the actual foreground in each panel."""
import cv2
import numpy as np
from scipy.ndimage import map_coordinates, gaussian_filter1d

import read_pair
from rehearsal import SCALE, ordered


def flow_reader():
    flow = cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_MEDIUM)
    flow.setFinestScale(0)
    flow.setGradientDescentIterations(15)
    flow.setVariationalRefinementIterations(4)
    return flow


def inspect(actor, cfg, poses, panels, timeline):
    import camera
    result, quality, overlaps = {}, [], []
    marks = camera.pigment(actor, .66)

    def compare(pair):
        i, p = pair
        flow = flow_reader()
        offsets = {}
        im, dots = camera.pair(actor, p, cfg, scale=SCALE, marks=marks, gear=False)
        row, cells = [], []
        for key, projected in zip(read_pair.VIEWS, im):
            t = round(timeline[i]) if key == 'front' else i
            filmed = panels[key][t]
            a, b = (q[:, :, 3] > 0 for q in (projected, filmed))
            row.append((a & b).sum() / max(1, (a | b).sum()))
            pair = np.zeros_like(projected[:, :, :3])
            pair[a], pair[b], pair[a & b] = (32, 207, 241), (250, 116, 60), (231, 244, 255)
            cells.append(pair)
            source, target = read_pair.ink(projected), read_pair.ink(filmed)
            uv = np.array(dots[key+'_uv'])
            warp = flow.calc(source, target, None)
            dxy = np.stack([map_coordinates(w, (uv * SCALE).T[::-1], order=1, mode='nearest')
                            for w in warp.transpose(2, 0, 1)], 1)
            offsets[key] = (uv, dxy/SCALE)
        return row, offsets, np.hstack(cells)

    for row, offsets, image in ordered(compare, enumerate(poses)):
        for key, change in offsets.items():
            result.setdefault(key, []).append(change)
        quality.append(row)
        overlaps.append(image)
    return np.array(quality), {k: np.array(v) for k,v in result.items()}, overlaps


def correct(previous, result, timeline, settle=False):
    out = previous.copy()
    for view in read_pair.VIEWS:
        vec = result[view]
        delta = gaussian_filter1d(vec[:, 1], 1.16 if settle else .96, axis=0)
        delta *= np.minimum(1, 45./(np.linalg.norm(delta, axis=-1, keepdims=True) + .0001))
        base = vec[:, 0]
        propose = base + delta * 1.19
        if view == 'front':
            # Return displacements to video time before the next clock alignment.
            t = np.interp(np.arange(len(timeline)), timeline, np.arange(len(timeline)))
            left = np.minimum(t.astype(int), len(timeline)-2)
            propose = propose[left] + (propose[left+1]-propose[left])*(t-left)[:, None, None]
        key = view+'_uv'
        if settle:
            out[key] = gaussian_filter1d(.93 * propose + .07 * previous[key], .55, axis=0)
        else:
            out[key] = .84 * propose + .16 * previous[key]
    return out


def stats(scores, poses):
    out = {}
    for k,key in enumerate(read_pair.VIEWS):
        out[key] = dict(iou_median=round(float(np.median(scores[:, k])), 4),
                        iou_p10=round(float(np.percentile(scores[:, k], 10)), 4))
    accel = np.diff(np.stack([p.p for p in poses]), n=2, axis=0)
    out['p99_step_change_cm'] = round(float(np.percentile(np.linalg.norm(accel, axis=2), 99)), 4)
    return out


def assess(s):
    mean = np.mean([.6*s[k]['iou_median'] + .4*s[k]['iou_p10'] for k in read_pair.VIEWS])
    return float(mean)


MAX_FITS = 6


def usable(s):
    return all(s[k]['iou_median'] >= .53 and s[k]['iou_p10'] >= .34 for k in read_pair.VIEWS)


def another(index, selected, best, current):
    """Allow at most two extra fits, and only while the movie still provides evidence of progress."""
    if index + 1 >= MAX_FITS or min(best[k]['iou_p10'] for k in read_pair.VIEWS) >= .8:
        return False
    return index < 3 or (selected >= index-1 and assess(current) + .006 >= assess(best))


def improves(candidate, best, start):
    # Do not trade a bad camera for a higher average. Reject improvements
    # which need a jump in acceleration or an implausible landmark shift.
    if candidate['p99_step_change_cm'] > 1.35 * start['p99_step_change_cm'] + .3:
        return False
    if any(candidate[k][metric] + .03 < best[k][metric]
           for k in read_pair.VIEWS for metric in ('iou_median', 'iou_p10')):
        return False
    if usable(best) != usable(candidate):
        return usable(candidate)
    return assess(candidate) > assess(best) + .006


def panel(path, overlap, scores):
    from PIL import Image, ImageDraw, ImageFont
    frames = sorted(set([int(scores.mean(axis=1).argmin()), *np.rint(np.linspace(0, len(scores)-1, 5)).astype(int)]))
    width, height, gap = overlap[0].shape[1]*2, 288, 14
    canvas = Image.new('RGB', (2*width+gap*3, 72+((len(frames)+1)//2)*(height+gap)), '#10192b')
    draw = ImageDraw.Draw(canvas)
    font = ImageFont.load_default(size=16)
    draw.text((gap, 20), 'White   shared silhouette          Cyan   rig only          Orange   film only',
              fill='#e1f3ff', font=font)
    for i, frame in enumerate(frames):
        x, y = gap+(width+gap)*(i%2), 60+(height+gap)*(i//2)
        img = Image.fromarray(overlap[frame]).resize((width, height), Image.Resampling.NEAREST)
        canvas.paste(img, (x, y))
        draw.text((x+10, y+10), f'{frame+1:03}      {scores[frame,0]:.0%}  /  {scores[frame,1]:.0%}',
                  font=font, fill='#aedaf7')
    canvas.save(path)


def fit(actor, cfg, video, out, receipt, action):
    """Keep the best measured result of a bounded number of retries on this same film."""
    import workshop
    from glb_io import require
    from pathlib import Path

    original, panels = read_pair.read(actor, cfg, video, out)
    evidence = original
    history = receipt['reprojection'] = []
    best = start = None
    best_q = None
    selected = -1
    for i in range(MAX_FITS):
        folder = out/f'pass-{i}'
        folder.mkdir()
        points = folder/'observations.npz'
        np.savez_compressed(points, **evidence)
        sub = {}
        trial = dict(index=i, selected=False, method='initial' if i == 0 else 'settle' if i >= 3 else 'flow')
        history.append(trial)
        prior = Path('runs')/cfg['name']/'clips'/action
        if prior.exists():
            prior.rename(prior.with_name('pass-'+str(i-1)))
        try:
            q = workshop.solve(actor, cfg, points, video, folder, sub, action)
        except ValueError as e:
            trial['failed'] = str(e)
            if best is None:
                raise
            break
        poses = q['poses']
        with np.load(prior/'fit.npz', allow_pickle=False) as data:
            timeline, zoom = data['timeline'], data['zoom']
        # Avoid attributing a shifting camera to a limb. Our unarmed
        # workshop needs a locked plate. Production can track some zooms.
        require(np.max(np.abs(zoom-1)) < .08, 'Camera changed scale during the take')
        scores, changes, overlays = inspect(actor, cfg, poses, panels, timeline)
        metrics = stats(scores, poses)
        trial.update(**metrics, solve=sub['solve'])
        panel(folder/'overlap.png', overlays, scores)
        if start is None:
            start = metrics
        if best is None or improves(metrics, best, start):
            for earlier in history[:-1]:
                earlier['selected'] = False
            best, best_q, selected = metrics, q, i
            trial['selected'] = True
            receipt['solve'] = sub['solve']
            for name in ('observations.npz', 'overlap.png', 'solve.json'):
                (out/name).write_bytes((folder/name).read_bytes())
        if not another(i, selected, best, metrics):
            break
        # Keep sharp initial motion. On later passes, sub-frame filtering
        # lets evidence from neighbouring frames resolve a noisy contour.
        evidence = correct(original, changes, timeline, settle=i >= 2)
    require(best is not None and usable(best),
            'Silhouettes diverged. Inspect overlap.png before attempting a new film.')
    return best_q
