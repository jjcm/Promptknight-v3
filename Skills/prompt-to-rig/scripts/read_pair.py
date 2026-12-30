"""Read a locked two-view film locally with the subject's own rehearsal data."""
import hashlib
import json
from pathlib import Path
import subprocess

import cv2
import numpy as np
from scipy import linalg
from scipy.spatial.distance import cdist

import rehearsal
from glb_io import require

VIEWS = ('front', 'side')
PLATE = (1280, 720)


def decode(path):
    # No URLs or playlists. Bound the decode by frame count AND raster size.
    with Path(path).open('rb') as f:
        require(f.read(8)[4:] == b'ftyp', 'Use a self-contained MP4 file')
    require(path.stat().st_size <= 64 << 20, 'Use one take under 64 MiB')
    base = ['-v', 'error', '-protocol_whitelist', 'file', '-f', 'mov', '-enable_drefs', '0']
    probe = ['ffprobe', *base, '-select_streams', 'v:0', '-show_entries',
             'stream=width,height,avg_frame_rate,r_frame_rate,codec_name', '-of', 'json', str(path)]
    meta = json.loads(subprocess.check_output(probe, timeout=15))['streams'][0]
    w, h = meta['width'], meta['height']
    require(360 <= h <= 1080 and 1.68 <= w/h <= 1.86 and meta['codec_name'] in ('h264','hevc','mpeg4','av1','vp9'),
            'Expected one 16:9 paired movie at 360p to 1080p')
    require(meta['avg_frame_rate'] == meta['r_frame_rate'] == '24/1', 'Use constant 24 fps')
    # Work on the paired canvas at half scale. Discard audio, metadata and extra streams.
    args = ['ffmpeg', '-nostdin', *base, '-threads', '2', '-noautorotate', '-i', str(path), '-map', '0:v:0',
            '-filter_threads', '1', '-vf', 'scale=640:360:flags=area', '-frames:v', '361',
            '-an', '-pix_fmt', 'rgb24', '-f', 'rawvideo', '-threads', '1', 'pipe:1']
    images = np.frombuffer(subprocess.check_output(args, timeout=90), np.uint8).reshape((-1, 360, 640, 3))
    require(12 <= len(images) <= 360, 'Use 12 to 360 frames at 24 fps')
    return images, [w, h]


def calibrate(frames, reference, split):
    ref = cv2.resize(reference, (640, 360), interpolation=cv2.INTER_AREA)
    target, first = [cv2.cvtColor(x, cv2.COLOR_RGB2GRAY).astype(np.float32) for x in (ref, frames[0])]
    score, warp = cv2.findTransformECC(target, first, np.eye(2, 3, dtype=np.float32), cv2.MOTION_AFFINE,
                                      (cv2.TERM_CRITERIA_EPS | cv2.TERM_CRITERIA_COUNT, 80, 1e-6), None, 5)
    require(score > .80 and np.isfinite(warp).all() and np.max(np.abs(warp[:, :2]-np.eye(2))) < .10
            and np.max(np.abs(warp[:, 2])) <= 18, 'Start from reference.png in a fixed, two-view camera')
    matrix = cv2.invertAffineTransform(warp)
    expected = split // 2
    # Follow the full-height divider, never a single dark limb. Reject moving cameras.
    means = frames[:, :, expected-18:expected+19].mean(axis=(1, 3))
    dividers = means.argmin(axis=1)
    require(np.ptp(dividers) <= 4 and np.max(means.min(axis=1)) < 103,
            'The divider moved or vanished. Check both views throughout the film.')
    return matrix, round(float(score), 4)


def views(frames, cfg, matrix):
    layout = cfg['layout']
    split = layout['W_FRONT']
    panels = {k: [] for k in VIEWS}
    for frame in frames:
        for key, left in (('front', 0), ('side', split)):
            w = layout['W_'+key.upper()]
            transform = matrix.copy()*2
            transform[0, 2] -= left
            view = cv2.warpAffine(frame, transform*rehearsal.SCALE, (int(w*rehearsal.SCALE), 144),
                                  flags=cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)
            # Estimate the backdrop for each row using narrow bands clear of the divider.
            edges = np.hstack((view[:, 3:9], view[:, -9:-3]))
            back = np.median(edges, axis=1, keepdims=True)
            delta = np.abs(view - back).max(axis=2)
            alpha = (delta >= 18).astype('u1')
            alpha[:, :2] = alpha[:, -2:] = 0
            count, ids, stats, _ = cv2.connectedComponentsWithStats(alpha)
            sizes = stats[:, cv2.CC_STAT_AREA].copy()
            sizes[0] = 0
            sizes[stats[:, cv2.CC_STAT_WIDTH] > w*rehearsal.SCALE*.92] = 0
            sizes[stats[:, cv2.CC_STAT_HEIGHT] >= 138] = 0
            keep = sizes[ids] >= max(6, sizes.max()*.004)
            require(keep.sum() >= 85, 'Lost the '+key+' silhouette')
            panels[key].append(np.dstack((view, keep.astype('u1')*255)))
    return {k: np.stack(v) for k,v in panels.items()}


def descriptor(x):
    mask = (x[:, :, 3] != 0).astype('f')
    v,u = np.nonzero(mask)
    origin = np.array([u.mean(), v.mean()], 'f')
    # Center silhouettes first. Preserve the camera scale and the painted colors.
    rgb = (x[:, :, :3].astype('f') - 128)/90.
    tile = np.dstack((mask*1.3, mask[:, :, None]*rgb))
    affine = np.array([[1,0,72-origin[0]],[0,1,72-origin[1]]], 'f')
    tile = cv2.warpAffine(tile, affine, (144,144))
    result = cv2.resize(tile, (24,24), interpolation=cv2.INTER_AREA).ravel()
    return result, origin/rehearsal.SCALE


def predict(training, labels, rendered, hold=144):
    # Kernel ridge regression in offsets from the observed silhouette center.
    # Front and side predictions are made independently. Reserve the last
    # 72 rehearsals to measure per-landmark errors on poses never used for fitting.
    all_data = [descriptor(image) for sample in (training, rendered) for image in sample]
    features, centers = [np.stack(z) for z in zip(*all_data)]
    n = len(training)-hold
    squared = cdist(features, features[:n], metric='sqeuclidean')
    length = np.median(squared[:n])
    require(length > 1., 'No variation in rehearsal')
    kernel = np.exp(-squared/(length*1.9))
    y = labels[:n] - centers[:n, None]
    average = y.mean(axis=0)
    k = kernel[:n] + .022*np.eye(n)
    weights = linalg.solve(k, (y-average).reshape(n, -1), assume_a='pos')
    guess = (kernel[n:] @ weights).reshape(-1, *y.shape[1:]) + average + centers[n:, None]
    guess = better(training, labels, rendered, guess, squared[n:], centers, hold)
    half = hold // 2
    err = np.linalg.norm(guess[half:hold] - labels[n+half:], axis=-1)
    dist = np.sqrt(squared[n:].min(axis=1))
    ratio = dist[hold:]/np.percentile(dist[half:hold], 90).clip(min=1)
    conf = np.exp(-np.mean(err, axis=0)[None]/31 - np.maximum(0, ratio[:, None]-1)*1.9)
    return guess[hold:], conf, err, ratio


def ink(x):
    alpha = x[..., 3] > 0
    # Use foreground and material in a common luminance space.
    light = .19*x[..., 0] + .43*x[..., 1] + .38*x[..., 2]
    padded = np.where(alpha, 251-.51*light, 9)
    return cv2.GaussianBlur(padded.astype('u1'), (5, 5), .88)


def better(train, labels, tests, guess, squared, centers, hold, k=4):
    from scipy.ndimage import map_coordinates
    n = len(train) - hold
    nearest = np.stack([np.argsort(row)[:k] for row in squared])
    memo = {j: ink(train[j]) for j in np.unique(nearest)}

    def match(pair):
        i, image = pair
        flow = cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_MEDIUM)
        flow.setFinestScale(0)
        flow.setGradientDescentIterations(13)
        flow.setVariationalRefinementIterations(3)
        target = ink(image)
        ref = []
        for j in nearest[i]:
            delta = (centers[i+n] - centers[j]) * rehearsal.SCALE
            former = cv2.warpAffine(memo[j], np.c_[np.eye(2), delta].astype('f'),
                                    (target.shape[1], target.shape[0]), borderValue=9)
            uv = labels[j]*rehearsal.SCALE + delta
            warp = flow.calc(former, target, None)
            dxy = np.stack([map_coordinates(w, uv.T[::-1], order=1, mode='nearest') for w in warp.transpose(2, 0, 1)], 1)
            ref.append((uv + dxy) / rehearsal.SCALE)
        return np.mean(ref, axis=0)

    proposals = np.array(list(rehearsal.ordered(match, enumerate([*train[n:], *tests]))))
    delta = proposals - guess
    # Learn which landmarks transfer, including those hidden in one camera.
    adjust = hold // 2
    d = labels[n:n+adjust] - guess[:adjust]
    factor = (delta[:adjust] * d).sum(axis=0) / ((delta[:adjust]**2).sum(axis=0) + 25*adjust)
    return guess + np.clip(factor, 0, 1) * delta


def read(actor, cfg, film, out):
    """Fit to the unarmed plate with no remote calls or pretrained reader."""
    import workshop
    from PIL import Image
    cv2.setNumThreads(1)
    frames, size = decode(film)
    layout = cfg['layout']
    reference = np.array(Image.open(out/'reference.png').convert('RGB'))
    matrix, score = calibrate(frames, reference, layout['W_FRONT'])
    panels = views(frames, cfg, matrix)
    cfg_bytes = (out/'camera.json').read_bytes()
    fingerprint = hashlib.sha256(cfg_bytes)
    for source in (__file__, rehearsal.__file__):
        fingerprint.update(Path(source).read_bytes())
    stats = dict(method='Subject-specific kernel ridge and local optical flow', size=size, frames=len(frames),
                 alignment=score, rehearsal_seed=rehearsal.SEED, train=624, calibration=72, held_out=72, views={})
    bank = rehearsal.collect(actor, cfg, stats['train'] + stats['calibration'] + stats['held_out'])
    # Exact observations and rehearsal seed are reproducible without saving the training images.
    dest = dict(names=np.asarray([x['name'] for x in cfg['keypoints']]), fps=24.,
                film=workshop.digest(film), calib=matrix * 2 @ np.diag([640/size[0], 360/size[1], 1]))
    for key in VIEWS:
        train, known = bank.pop(key), bank.pop(key+'_uv')
        fingerprint.update(train)
        fingerprint.update(known)
        points, conf, err, rarity = predict(train, known, panels[key])
        stats['views'][key] = dict(holdout_px_p50=round(float(np.median(err)), 3),
                                   holdout_px_p95=round(float(np.percentile(err, 95)), 3),
                                   mean_confidence=round(float(conf.mean()), 4),
                                   distance_p90=round(float(np.percentile(rarity, 90)), 3))
        workshop.dump(out/'read.json', stats)
        require(np.percentile(err, 50) < 22 and np.percentile(err, 95) < 76,
                'Landmark guesses failed held-out poses for '+key+'. Use a trained reader.')
        require(np.percentile(rarity, 90) < 2.2,
                'The film left the rehearsed range in '+key+'. Check the view or use a trained reader.')
        dest[key+'_uv'], dest[key+'_conf'] = points, conf
    dest['reader'] = fingerprint.hexdigest()
    np.savez_compressed(out/'detected.npz', **dest)
    return dest, panels
