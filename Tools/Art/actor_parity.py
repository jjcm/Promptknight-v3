"""Check the same Unreal rehearsal against the distributed Mac game.

Record matching shots with actor_reel.py, once with each executable. Use
only the private guest folders. The public receipt includes measurements
for the approved synthetic cases without any source packages or actor IDs.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import sys
import zlib

import cv2
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from actor_reel import directory, ready, study, TAKES

# Subpixel highlights and temporal AA can round differently in Shipping.
# Hold any frame whose mean changes by over 0.01 of a code value or whose
# differences above 20 cover over 0.01 percent of the picture.
LIMIT = {"mean_rgb": .01, "percent_above_20": .01}
SIGNATURE = b"\x89PNG\r\n\x1a\n"


def read_png(path, w, h):
    raw = path.read_bytes()
    if (not raw.startswith(SIGNATURE) or raw[12:16] != b'IHDR' or
            raw[16:24] != w.to_bytes(4,'big') + h.to_bytes(4,'big') or
            int.from_bytes(raw[29:33],'big') != zlib.crc32(raw[12:29]) or
            not raw.endswith(b'IEND\xaeB`\x82')):
        raise ValueError("Invalid PNG frame")
    return raw


def difference(a, b):
    def rgb(data):
        result = cv2.imdecode(np.frombuffer(data, dtype=np.uint8), cv2.IMREAD_COLOR)
        if result is None:
            raise ValueError("Unreadable frame")
        return result
    delta = cv2.absdiff(rgb(a), rgb(b))
    if not delta.any():
        return None
    return float(delta.mean()), int(np.count_nonzero(delta.max(2)>20)), int(delta.max())


def receipt(folder):
    return json.loads((folder / 'cut.json').read_bytes())


def compare(root, left, right):
    source, release = directory(left), directory(right)
    dev, ship = receipt(source), receipt(release)
    if dev.get('shipping', False) or not ship['shipping'] or ship['build'] == dev['build']:
        raise ValueError("Expected Development and Shipping recordings")
    for k in ('actors', 'rate', 'height', 'lenses'):
        if ship[k] != dev[k] or (k in ('actors','lenses') and list(ship[k]) != list(dev[k])):
            raise ValueError("Captures differ in " + k)
    names = list(dev['shots'])
    if not names or names != list(ship['shots']) or names != list(ship['lenses']):
        raise ValueError("Missing shots")
    fps, h = dev['rate'], dev['height']
    w = h * 16 // 9
    if fps not in (24,30,60) or h not in (720,900,1080):
        raise ValueError("Unexpected capture format")
    info = dict(width=w, height=h, fps=fps, shots=names, subjects={})
    for slot, item in dev['actors'].items():
        name = next(n for n in sorted(study.cases(),key=len,reverse=True) if slot.startswith(n))
        run, actor, _, digest = ready(root, name + "+" + slot[len(name):])
        if run!=slot or item!=dict(actor=actor,sha256=digest):
            raise ValueError("Changed source identity")
        count = same = identical = 0
        worst_mean = worst_fraction = 0.
        peak = above = cut = 0
        previous = None
        for shot in names:
            values = dev['shots'][shot][slot]
            if not math.isfinite(values['maxGripError']):
                raise ValueError("Missing Development measurements")
            frames = round(fps * TAKES[shot][3])
            if (ship['lenses'][shot] != list(TAKES[shot]) or values['frames']!=frames
                    or ship['shots'][shot][slot]['frames']!=frames):
                raise ValueError("Require full cuts with matched camera settings")
            for index in range(frames):
                rel = Path("Saved/Review") / shot / f"{actor}_drive_{index:05d}.png"
                a,b = (read_png(p/rel,w,h) for p in (source,release))
                key = hashlib.sha256(b).digest()
                if key == previous:
                    raise ValueError(f"Repeated Shipping frame in {name} {shot} at {index}")
                previous = key
                count += 1
                if a == b:
                    same += 1
                    identical += 1
                    continue
                result = difference(a,b)
                if result is None:
                    identical += 1
                    continue
                mean, pixels, amplitude = result
                fraction = 100 * pixels / (w*h)
                worst_mean = max(worst_mean,mean)
                worst_fraction = max(worst_fraction,fraction)
                peak, above = max(peak,amplitude), max(above,pixels)
                if mean>LIMIT['mean_rgb'] or fraction>LIMIT['percent_above_20']:
                    cut += 1
                    if cut < 4:
                        print('Review',name,shot,index,mean,pixels,flush=True)
        if name in info['subjects']:
            raise ValueError('Use a single version of each subject per comparison')
        record = dict(frames=count, identical_png=same, identical_rgb=identical, flagged=cut,
                      max_mean_rgb=round(worst_mean,8), max_channel=peak,
                      max_pixels_above_20=above, max_percent_above_20=round(worst_fraction,8))
        print(name, record, flush=True)
        info['subjects'][name] = record
    if not info['subjects']:
        raise ValueError("No tested actors")
    return info


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('study', type=Path)
    parser.add_argument('--pair', action='append', nargs=2, metavar=('DEV','SHIP'), required=True)
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    cv2.setNumThreads(1)
    checks = [compare(args.study,*pair) for pair in args.pair]
    rows = [item for check in checks for item in check['subjects'].values()]
    totals = {k: sum(i[k] for i in rows) for k in ('frames','identical_png','identical_rgb','flagged')}
    report = dict(builds=['Mac Development','Mac Shipping'], limits=LIMIT,
                  source='Private synthetic Unreal recordings', totals=totals, comparisons=checks)
    print(totals)
    if args.out:
        with args.out.open('x') as target:
            target.write(json.dumps(report,indent=2)+'\n')
    if totals['flagged']:
        raise SystemExit("Review the changed frames")
