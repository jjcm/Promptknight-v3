"""Measure local driving corrections in check_crew.py --relay --drive-trace logs.

The residual is the distance between the on-screen displacement and what
the wheels could have travelled during that frame. Sample only adjacent
frames from one seat assignment. Print world units and normalized speeds
so frame rate differences cannot hide a discontinuity.
"""
import argparse
from collections import namedtuple
import json
import math
from pathlib import Path

Row = namedtuple('Row', 'ticket time dt keys x y z yaw speed steer slip smoothing bank age')


def summary(values):
    seq = sorted(values)
    if not seq:
        raise ValueError('no adjacent driving samples found')
    return {f'p{p}': round(seq[round((len(seq)-1)*p/100)], 3) for p in (50, 90, 95, 99, 100)}


def read(path):
    rows = []
    for line in Path(path).read_text(errors='replace').splitlines():
        if 'Night wheel ' not in line:
            continue
        fields = list(map(float, line.split('Night wheel ', 1)[1].split()))
        rows.append(Row(*fields))
    return rows


def measure(rows):
    jump, slip, turns, speed, duration = [], [], [], [], []
    for a, b in zip(rows, rows[1:]):
        if a.ticket != b.ticket or b.dt <= 0 or abs(b.time-a.time-b.dt) > .002:
            continue
        # Estimate wheel travel using the same terminal velocity step as
        # ANightBuggy::Advance. A long frame contains several physics steps
        # and a shorter tail. Interpolate velocity on the shortest arc.
        heading = a.yaw + a.slip
        sweep = (b.yaw + b.slip - heading + 180) % 360 - 180
        dx, dy = b.x - a.x, b.y - a.y
        elapsed = 0.
        while elapsed < b.dt:
            step = min(b.dt - elapsed, 1/60)
            elapsed += step
            alpha = elapsed / b.dt
            distance = (a.speed + (b.speed - a.speed)*alpha)*step
            theta = math.radians(heading + sweep*alpha)
            dx -= distance*math.cos(theta)
            dy -= distance*math.sin(theta)
        residual = math.hypot(dx, dy)
        jump.append(residual)
        slip.append(residual*.01/b.dt)
        turn = (b.yaw-a.yaw+180) % 360-180
        turns.append(abs(turn/b.dt))
        speed.append(b.speed*.036)
        duration.append(b.dt*1000)
    return dict(samples=len(jump), trips=len({r.ticket for r in rows}), frame_ms=summary(duration),
                display_correction_cm=summary(jump), correction_speed_mps=summary(slip),
                jumps_over_25cm=sum(r > 25 for r in jump), jumps_over_1m=sum(r > 100 for r in jump),
                peak_kmh=round(max(speed), 2), reverse_kmh=round(min(speed), 2),
                yaw_deg_per_s=summary(turns), steering_frames=sum(bool(int(r.keys) & 12) for r in rows))


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('logs', type=Path, nargs='+')
    args.add_argument('--out', type=Path)
    args.add_argument('--check', action='store_true', help='require a complete relay with continuous motion')
    opts = args.parse_args()
    report = [measure(read(path)) for path in opts.logs]
    data = json.dumps(report, indent=2)
    if opts.out:
        opts.out.write_text(data+'\n')
    print(data)
    if opts.check:
        for result in report:
            assert result['trips'] >= 2 and result['peak_kmh'] > 43 and result['reverse_kmh'] < -6
            assert result['steering_frames'] and result['samples'] > 80
            assert result['jumps_over_25cm'] == 0 and result['correction_speed_mps']['p95'] < 3.


if __name__ == '__main__':
    main()
