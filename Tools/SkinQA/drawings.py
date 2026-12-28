"""Audit the pre-sculpt split check against the isolated synthetic study.

Read-only. Pass --copies to look up previously copied synthetic PNGs when
running off the GPU workstation. No texts, images or actor IDs in the output.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import sys
import tempfile

import cv2

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'Forge'))
sys.path.insert(0, str(HERE))
import study
import detached
import silhouette


def read(path):
    return json.loads(path.read_bytes())


def cases(root, copies, slots):
    allowed = {study.request(row)['id']: row for row in study.cases().values()}
    for name in slots:
        if not re.fullmatch('[a-z]+', name):
            raise ValueError('Invalid study slot')
        folder = root/'cases'/name
        req = read(folder/'request.json')
        row = allowed.get(req['id'])
        if (not row or not name.startswith(row['name']) or
                req != {**study.request(row), 'rig':'auto'} or (folder/'reference.jpg').exists()):
            raise ValueError('Use synthetic text-only studies')
        plates = copies/name if copies else folder/'Plates'
        choices = read(folder/'choices.json')
        yield name, plates, choices, req


def evaluate(root, copies, slots, temp):
    seen = set()
    alarms = []
    reviewed = changed = 0
    for name, plates, choices, req in cases(root, copies, slots):
        ranked = {}
        for index in choices['order']:
            key = str(index)
            item = choices['plates'][key]
            source = plates/(key+'.png')
            if not copies:
                receipt = read(source.with_suffix('.json'))
                if receipt['seed'] != item['seed'] or any(receipt['request'].get(k) != v for k,v in req.items()):
                    raise ValueError('Unexpected drawing receipt')
            raw = source.read_bytes()
            digest = sha256(raw).digest()
            path = temp/'in.png'
            path.write_bytes(raw)
            path.with_suffix('.json').write_text('{"prompt":""}')
            meta = silhouette.cut(path, temp/'out.png', item['threshold'])
            ranked[index] = {}
            if 'detached' in meta:
                ranked[index]['detached'] = meta['detached']
                if digest not in seen:
                    alarms.append(dict(slot=name, plate=index, **meta['detached']))
            seen.add(digest)
            reviewed += 1
        valid = detached.eligible(ranked)
        if not valid or choices['order'][0] not in valid:
            changed += 1
    return dict(study=study.STUDY, slots=len(slots), reviewed=reviewed, unique=len(seen),
                split_drawings=alarms, prior_first_choices_affected=changed)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('study', type=Path)
    ap.add_argument('out', type=Path)
    ap.add_argument('slots', nargs='+')
    ap.add_argument('--copies', type=Path)
    args = ap.parse_args()
    cv2.setNumThreads(1)
    with tempfile.TemporaryDirectory() as d:
        metrics = evaluate(args.study, args.copies, args.slots, Path(d))
    with args.out.open('x') as stream:
        stream.write(json.dumps(metrics, indent=2)+'\n')
