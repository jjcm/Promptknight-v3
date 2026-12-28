"""Screen Unreal's dev-only NightAlbum contact sheet for clipped/blocked views, missing shots and duplicates.

Usage: .venv/bin/python Tools/check_album.py Saved/Shots/nightA Saved/Shots/nightB --out Saved/survey.json
Each label is prefixed with a number usable as -NightFirst=n -NightViews=1.
A flag requests a manual review. It doesn't by itself prove a rendering bug.
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import re

import cv2
import numpy as np


def inspect(entry):
    number, label, path, camera = entry
    rgb = cv2.imread(str(path), cv2.IMREAD_COLOR)
    if rgb is None or rgb.ndim != 3:
        return dict(index=number, label=label, camera=camera, flags=['unreadable'])
    grey = cv2.cvtColor(rgb, cv2.COLOR_BGR2GRAY)
    h, w = grey.shape
    center = grey[h//3:h*2//3, w//3:w*2//3]
    low, med, high = map(float, np.percentile(grey[::3,::3], (2, 50, 98)))
    blocked = float(center.std())
    focus = float(cv2.Laplacian(center, cv2.CV_32F).std())
    stress = float(np.mean(grey>251))
    dark = float(np.mean(grey<13))
    flags = []
    if med < 21 or dark>.25:
        flags.append('underexposed')
    if stress > .12 or low>172:
        flags.append('blown highlights')
    if high-low<50 or blocked<8:
        flags.append('low contrast')
    if focus<3.3:
        flags.append('obstructed or soft')
    if np.mean((rgb[:,:,1]<36)&(rgb[:,:,2]>240)&(rgb[:,:,0]>225))>.04:
        flags.append('magenta')
    return dict(index=number, label=label, image=str(path), camera=camera, flags=flags,
                focus=round(focus,1), contrast=round(blocked,1), light=[low,med,high],
                darkness=round(dark,3), clipping=round(stress,3),
                digest=hashlib.sha256(grey.tobytes()).hexdigest()[:20])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folders', type=Path, nargs='+')
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--require', type=int, default=0, help='require complete run starting at index 0')
    cfg = parser.parse_args()
    queue = {}
    for folder in cfg.folders:
        log = folder.parents[1]/(folder.name+'.log')
        translations = {}
        if log.is_file():
            for name, coords in re.findall(r'Album camera (\w+) ([-\d ]+)', log.read_text(errors='replace')):
                translations[name]=[int(x) for x in coords.split()]
            if re.search(r'Fatal error:|Error: .*Shader|Ensure condition failed:',log.read_text(errors='replace')):
                raise RuntimeError('Check Unreal diagnostics in '+str(log))
        for img in sorted(folder.glob('[0-9]*_*.png')):
            label = img.stem
            i = int(label.split('_')[0])
            queue[i]=(i, label, img, translations.get(label,[]))
    if not queue:
        raise RuntimeError('No numbered NightAlbum captures found')
    cv2.setNumThreads(1)
    with ThreadPoolExecutor(max_workers=4) as pool:
        rows = list(pool.map(inspect, [queue[k] for k in sorted(queue)]))
    seen={}
    for row in rows:
        key=row.get('digest')
        if key in seen:
            row['flags'].append('identical to '+seen[key])
        if key:
            seen[key]=row['label']
    counts=Counter(r['label'].split('_')[1] for r in rows)
    pending=[r['label'] for r in rows if r['flags']]
    missing=sorted(set(range(cfg.require))-set(queue))
    cfg.out.parent.mkdir(parents=True,exist_ok=True)
    cfg.out.write_text(json.dumps(dict(summary=counts, flagged=pending, missing=missing, shots=rows),indent=2)+'\n')
    print(len(rows), 'unique view numbers', counts)
    print(len(pending), 'review', ' '.join(pending[:45]))
    if missing or any('unreadable' in r['flags'] for r in rows):
        raise RuntimeError(f'Missing or unreadable views. Missing indices {missing}')


if __name__=='__main__':
    main()
