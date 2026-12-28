"""Compare two isolated Motion Lab recordings, pixel for pixel and by edges.

Use a paired Metal and software Vulkan recording. Reject mismatched inputs
before scoring. Compare the entire frame, including borders, shadows and
glints. Write aggregate statistics and synthetic study names only.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
from pathlib import Path
import sys

import cv2
import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import actor_crossplay as game
from actor_parity import read_png
from actor_reel import study

# Different render backends can move a glint or round a shadow. Require
# at least 97% edge agreement within 2 pixels, no more than 0.1% of pixels
# with a large channel error, and reject a coherent block of missing colour.
LIMIT = dict(mean_rgb=6, percent_above_64=.1, unmatched_edges=3.0, block_size=10)


def pictures(folder, expected, cast):
    if folder.is_symlink():
        raise ValueError('No links for a capture')
    proof = json.loads((folder/'check.json').read_bytes())
    if (proof['platform'] != expected or proof['cast'] != cast or proof['fps'] != game.RATE or
            not 540 <= proof['h'] <= 1080 or 9*proof['w'] != 16*proof['h']):
        raise ValueError('Unexpected platform, actors, speed or resolution')
    return proof


def evaluate(a, b):
    diff = cv2.absdiff(a, b)
    peak = cv2.max(cv2.max(diff[:,:,0],diff[:,:,1]),diff[:,:,2])
    over = (peak>64).astype(np.uint8)
    pts = []
    for rgb in (a,b):
        luma = cv2.cvtColor(rgb, cv2.COLOR_BGR2GRAY)
        # Compare strong edges to a lower threshold in the opposite frame.
        # A few shades of cross-backend exposure shift can otherwise move
        # the very same line either side of one absolute Canny cutoff.
        pts.append((cv2.Canny(luma, 60, 140, L2gradient=True),
                    cv2.Canny(luma, 28, 70, L2gradient=True)))
    # Count unmatched edges in each direction to catch a vanishing detail
    # as well as an additional one. Empty or nearly blank frames fail.
    near = np.ones((5,5), np.uint8)
    def missed(u,v):
        u, v = u[0], v[1]
        n = cv2.countNonZero(u)
        if n < 320:
            return 100.
        return 100 * cv2.countNonZero(cv2.subtract(u,cv2.dilate(v,near))) / n
    # A connected region could be one legitimate pixel-wide specular line.
    # A filled square of that size is a separate signal.
    padded = cv2.copyMakeBorder(over,1,1,1,1,cv2.BORDER_CONSTANT,value=0)
    block = int(2*cv2.minMaxLoc(cv2.distanceTransform(padded,cv2.DIST_C,3))[1])
    return dict(mean_rgb=round(float(diff.mean()),6),
                percent_above_64=round(100*cv2.countNonZero(over)/over.size,6),
                unmatched_edges=round(max(missed(*pts),missed(*pts[::-1])),5),
                block_size=block)


def compare(mac, linux, inputs, *, concurrent=4):
    manifest = (inputs/'cast.json').read_bytes()
    cast = json.loads(manifest)
    allowed = study.cases()
    if not cast or not set(cast).issubset(allowed):
        raise ValueError("Use the synthetic cast")
    for name, item in cast.items():
        key = study.request(allowed[name])['id']
        if item['key'] != key or item['sha'] != game.file_hash(inputs/(key+'.pns')):
            raise ValueError("Test actors changed after capture")
    pair = [pictures(p, name, sha256(manifest).hexdigest()) for p,name in ((mac,'Mac'),(linux,'Linux'))]
    m,l = pair
    if {**m,'platform':'Linux'} != l or m['names'] != list(cast):
        raise ValueError("The paired cameras or actors differ")
    if m['checked'] != {k:v[3]*len(cast) for k,v in game.SHOTS.items()}:
        raise ValueError("Use the complete set of actions")
    w,h = m['w'],m['h']
    def frame(filename):
        frames = []
        for root in (mac,linux):
            p = root/filename
            if p.is_symlink():
                raise ValueError("Linked frame")
            data = np.frombuffer(read_png(p,w,h),dtype=np.uint8)
            a = cv2.imdecode(data,cv2.IMREAD_COLOR)
            if a is None or a.shape != (h,w,3):
                raise ValueError('Unexpected image')
            frames.append(a)
        return evaluate(*frames)

    stats = dict(system=['Metal', 'Linux CPU Vulkan'], w=w,h=h,fps=m['fps'],
                 actions=list(game.SHOTS), limits=LIMIT, actors={}, frames=0, flagged=0)
    cv2.setNumThreads(1)
    with ThreadPoolExecutor(concurrent) as pool:
        for name in cast:
            row = dict(frames=0, flagged=0, worst={}, p95={})
            records = {k:[] for k in LIMIT}
            for shot, params in game.SHOTS.items():
                names = [f'{name}_{shot}_{i:03d}.png' for i in range(params[3])]
                for i,result in enumerate(pool.map(frame,names)):
                    for key, value in result.items():
                        records[key].append(value)
                    row['frames'] += 1
                    if any(result[k] > LIMIT[k] for k in LIMIT):
                        row['flagged'] += 1
                        if row['flagged'] <= 4:
                            print(name,shot,i,result,flush=True)
            for k,values in records.items():
                row['worst'][k] = max(values)
                row['p95'][k] = round(float(np.percentile(values,95)),5)
            stats['frames'] += row['frames']
            stats['flagged'] += row['flagged']
            stats['actors'][name] = row
            print(name,row,flush=True)
    return stats


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('inputs',type=Path)
    ap.add_argument('mac',type=Path)
    ap.add_argument('linux',type=Path)
    ap.add_argument('out',type=Path)
    args=ap.parse_args()
    report=compare(args.mac,args.linux,args.inputs)
    with args.out.open('x') as f:
        f.write(json.dumps(report,indent=2)+'\n')
    if report['flagged']:
        raise SystemExit('Inspect the flagged frames')
