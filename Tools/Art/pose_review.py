"""Compare queued pose presentation and the collision skeleton at the render boundary."""
from pathlib import Path
import argparse
import json
import re

import numpy as np

ROOT = Path(__file__).resolve().parents[2]


def inspect(path, prior):
    log = path.read_text(errors='replace')
    missing = re.search(r'ensure condition failed|fatal error|: error:|\bassertion failed', log, re.I)
    if missing:
        raise RuntimeError(f'Check {path} for runtime errors')
    pattern = r'Night pose sync (\d+) bodies (\d+) bones (\d+) late ([.\d]+) cm'
    probes = re.findall(pattern, log)
    if len(probes) < 800 or not re.search('Night launch 1 humans on seed 712', log):
        raise ValueError(f'Incomplete audit in {path}')
    rows = np.array(probes, dtype=float)
    total, joints, missed = (int(rows[:, i].sum()) for i in range(3))
    if total < 30000 or joints < total or np.min(rows[:, 1]) < 1 or not np.isfinite(rows).all():
        raise ValueError(f'Invalid audit in {path}')
    if prior and missed < 100 or not prior and missed:
        raise ValueError(f'Unexpected count of late poses in {path} ({missed} of {total})')
    return dict(frames=len(probes), body_samples=total, joints=joints, late_body_samples=missed,
                median_worst_cm=round(float(np.median(rows[:, 3])), 6),
                p95_worst_cm=round(float(np.quantile(rows[:, 3], .95)), 6),
                worst_cm=float(rows[:, 3].max()))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('before', type=Path)
    p.add_argument('after', type=Path)
    p.add_argument('--output', type=Path)
    args = p.parse_args()
    result = dict(scenario='Solo, seed 712, Sol, 100 fighters, 60 Hz simulation, offscreen Metal.',
        method='Compare every queued fighter’s component-space joint positions against the collision skeleton after the asynchronous animation pass. The two runs use independent bot decisions.',
        tolerance_cm=.025,
        limit='Counts cover distant fighters during the drop and battle. Worst values are the maximum joint separation within each sampled frame. The check ends before GPU skinning.',
        before=inspect(args.before, True), after=inspect(args.after, False))
    body = json.dumps(result, ensure_ascii=False, allow_nan=False, indent=2) + '\n'
    if args.output:
        args.output.write_text(body)
    print(body, end='')


if __name__ == '__main__':
    main()
