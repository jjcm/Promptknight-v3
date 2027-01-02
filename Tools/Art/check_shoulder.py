"""Compare the same armed stair itinerary on two builds at 60 Hz."""
import argparse
import csv
import math
from pathlib import Path


def walk(path, motion=None):
    poses, steps, depths = [], [], []
    hidden = 0
    with path.open() as stream:
        for i, row in enumerate(csv.DictReader(stream)):
            if int(row['frame']) != i or not math.isclose(float(row['seconds']), i/60, abs_tol=.00001):
                raise ValueError(f'{path} missing frame or wrong rate at {i}')
            poses.append(tuple(float(row[k]) for k in ('x', 'y', 'z', 'yaw', 'pitch')))
            yaw, pitch = (math.radians(a) for a in poses[-1][3:])
            x, y, z = (float(row['eye_'+k])-float(row[k]) for k in 'xyz')
            fwd = x*math.cos(yaw) + y*math.sin(yaw)
            side = y*math.cos(yaw) - x*math.sin(yaw)
            up = z*math.cos(pitch) - fwd*math.sin(pitch)
            depth = fwd*math.cos(pitch) + z*math.sin(pitch)
            if not all(map(math.isfinite, (side, up, depth))):
                raise ValueError(f'{path} invalid eye at {i}')
            if i:
                delta = side-last_side, up-last_up, depth-last_depth
                steps.append(math.hypot(*delta[:2]))
                depths.append(abs(delta[2]))
                if motion is not None:
                    turn = abs(math.remainder(poses[-1][3]-poses[-2][3], 360))
                    if i > 1:
                        # A reversal can be more abrupt than a longer steady sweep.
                        change = math.dist(delta, previous)
                        motion.append((i, turn, steps[-1], change))
                    previous = delta
            last_side, last_up, last_depth = side, up, depth
            hidden += int(row['hidden'])
    if not steps or row['open'] != '1':
        raise ValueError(f'{path} incomplete chest walk')
    return poses, steps, depths, hidden


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('before', type=Path, help='Baseline path prefix, e.g. Saved/Shots/stairs01')
    parser.add_argument('after', type=Path, help='Candidate path prefix')
    args = parser.parse_args()
    if args.before == args.after:
        parser.error('Choose two different runs')
    baseline = {}
    for prefix in (args.before, args.after):
        steps, depths, frames, hidden = [], [], 0, 0
        paths = sorted(prefix.parent.glob(prefix.name + '_*_*/walk.csv'))
        if not paths:
            parser.error(f'No walks for {prefix}')
        changes = []
        for path in paths:
            route = path.parent.name[len(prefix.name)+1:]
            motion = []
            poses, side, depth, blocked = walk(path, motion)
            changes.extend(motion)
            if prefix == args.before:
                baseline[route] = poses
            elif baseline.pop(route, None) != poses:
                parser.error(f'{route} missing or different player motion')
            frames += len(poses)
            steps.extend(side)
            depths.extend(depth)
            hidden += blocked
            print(f'{route} peak {max(side):.2f} cm at frame {side.index(max(side))+1}, '
                  f'peak depth {max(depth):.2f} cm, hidden {blocked}')
            if motion:
                frame, turn, _, peak = max(motion, key=lambda m: m[3])
                print(f'  peak step change {peak:.2f} cm/frame² at frame {frame} '
                      f'({turn:.2f}° yaw step)')
        print(f'{prefix} across {len(paths)} walks, {frames} frames, {hidden} hidden')
        for label, values in [('transverse', steps), ('depth', depths)]:
            values.sort()
            print(f'{label} p95 {values[int(.95*len(values))]:.2f} cm, peak {values[-1]:.2f} cm, '
                  f'{sum(v > 10 for v in values)} over 10 cm')
        if changes:
            quiet = sum(turn < 1 and size > 10 for _, turn, size, _ in changes)
            abrupt = sum(change > 10 for _, _, _, change in changes)
            print(f'From frame 2, {quiet} transverse steps over 10 cm with yaw under 1°/frame, '
                  f'{abrupt} step changes over 10 cm/frame²')
    if baseline:
        parser.error(f'Missing candidate walks {sorted(baseline)}')


if __name__ == '__main__':
    main()
