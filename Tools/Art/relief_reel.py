"""Validate the published collision overlay and prepare a matching Unreal survey.

Run from the root with .venv/bin/python Tools/Art/relief_reel.py. The paths are
terrain-only walking proxies. They exclude jumps, glides, vehicles and buildings.
"""
import heapq
import json
from math import degrees, atan2, hypot, tan, radians
from pathlib import Path
import struct
import zlib

import numpy as np
from scipy import ndimage as nd

from relief import AXIS, HOME, OUT, STEP, clearances, read

REGIONS = ('Tea', 'Snow', 'Bloom', 'Maple', 'Dune', 'Gold', 'Mirror', 'Marsh')


def uploaded(land, stamp):
    raw = (HOME / 'LanternRelief.pni').read_bytes()
    magic, source, count, crc = struct.unpack_from('<4sIII', raw)
    assert (magic, source, crc) == (b'PNR1', stamp, zlib.crc32(raw[16:]))
    patch = np.frombuffer(raw, dtype=[('i', '<u4'), ('z', '<i2')], offset=16)
    assert len(patch) == count and np.all(patch['i'][1:] > patch['i'][:-1])
    z = land['z'].copy()
    z.ravel()[patch['i']] = patch['z']
    return z*.01


def cells(z):
    # NightAtlas uses the NW/SE diagonal. Require both triangles of each
    # square to be below the 46 degree walk limit. Never cut a blocked corner.
    u, v = np.diff(z, axis=1)/STEP, np.diff(z, axis=0)/STEP
    slope = np.maximum(np.hypot(u[:-1], v[:, 1:]), np.hypot(u[1:], v[:, :-1]))
    level = .5*(z[:-1, :-1]+z[1:, 1:])
    walk = (level > .55) & (slope <= tan(radians(46)))
    labels, _ = nd.label(walk)
    mainland = labels == np.bincount(labels[walk]).argmax()
    return level, mainland, float(mainland.sum()/walk.sum())


def walk_metres(world, a, b):
    heights, good, _ = world
    last = len(good)-1
    y1, x1 = b
    queue = [(0., 0., a)]
    cost = {a: 0.}
    while queue:
        _, travelled, spot = heapq.heappop(queue)
        if spot == b:
            return float(travelled)
        if travelled > cost[spot]:
            continue
        y, x = spot
        for sy, sx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (-1, 1), (1, -1), (-1, -1)):
            i, j = y+sy, x+sx
            if i < 0 or j < 0 or i > last or j > last or not good[i, j]:
                continue
            if sx and sy and not (good[y, j] and good[i, x]):
                continue
            moved = travelled + hypot(STEP*sy, STEP*sx, heights[i,j]-heights[spot])
            if moved < cost.get((i, j), 1e10):
                cost[i, j] = moved
                heapq.heappush(queue, (moved + STEP*hypot(y1-i, x1-j), moved, (i, j)))
    raise ValueError('No walking connection')


def detours(before, after):
    old, new = cells(before), cells(after)
    nearest = nd.distance_transform_edt(~(old[1] & new[1]), return_distances=False, return_indices=True)
    ranges = json.loads(Path(__file__).with_name('relief.json').read_text())
    sample = []
    for region in ranges.values():
        for title, _, *ridge in region:
            pts = np.array(ridge, dtype=float)
            middle = int(pts[:,2].argmax())
            x, y, _, width = pts[middle]
            dx, dy = pts[min(len(pts)-1,middle+1), :2]-pts[max(0,middle-1), :2]
            side = np.array([-dy,dx])*(width+30)/hypot(dx,dy)
            ends = []
            for sign in (-1,1):
                col, row = np.floor((np.array([x,y])+sign*side-AXIS[0])/STEP).astype(int)
                assert 0 <= row < len(new[1]) and 0 <= col < len(new[1])
                ends.append(tuple(map(int, nearest[:,row,col])))
            assert ends[0]!=ends[1], title
            a, b = (walk_metres(world,*ends) for world in (old,new))
            sample.append(dict(section=title,endpoints=ends,original=round(a,1),now=round(b,1)))
    increase = np.array([s['now']/s['original'] for s in sample])
    return dict(samples=sample,mainlandFraction=round(new[2],5),
        medianRatio=round(float(np.median(increase)),3),over25=int((increase>1.25).sum()))


def cameras(land, z, buffers):
    rows = []
    train, lot, road = buffers
    dy, dx = np.gradient(z, STEP)
    grade = np.hypot(dx, dy)
    cliff = grade > 1.35
    extent = nd.gaussian_filter(cliff.astype(float), 3.)
    read_z = lambda xy: nd.map_coordinates(z, ((xy-AXIS[0])/STEP)[::-1], order=1, mode='nearest')
    for k, name in enumerate(REGIONS):
        solid = (land['w'][:, :, k]>180) & (lot>19) & (road>16) & (train>22) & cliff
        value = (extent + .22*np.minimum(2.5,grade) + .16*np.clip((z-.01*land['z'])/35.,0.,1.))*solid
        for i in np.argsort(value.ravel())[::-1][:500]:
            y,x = np.unravel_index(i,z.shape)
            if value[y,x] <= 0:
                break
            normal = np.array([-dx[y,x], -dy[y,x]])/grade[y,x]
            along = np.array([-normal[1], normal[0]])
            look = np.array([AXIS[x],AXIS[y]])
            height = z[y,x]
            picks = []
            for label, distance, yaw_offset, down, lens in (
                    ('Wall', 25, -.46, 7, 71), ('Stone', 5.8, .14, 1.3, 68), ('Cut', 73, .38, 1.5, 72)):
                eye = look+distance*(normal+yaw_offset*along)
                up = height-down
                t = np.linspace(.0,.96,25)
                ray = eye[:,None]*(1.-t)+look[:,None]*t
                if np.min((1.-t)*up+t*height-read_z(ray)) < .21:
                    break
                yaw = degrees(atan2(*(look-eye)[::-1]))
                pitch = degrees(atan2(down,np.linalg.norm(look-eye)))
                picks.append(f'{name}{label},{eye[0]*100:.1f},{eye[1]*100:.1f},{up*100:.1f},{pitch:.2f},{yaw:.2f},{lens},water')
            if len(picks)==3:
                rows.extend(picks)
                break
        assert len(rows) == (k+1)*3, name
    return rows


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    land, pads, stamp = read()
    current = uploaded(land, stamp)
    shots = cameras(land, current, clearances(land,pads))
    (OUT/'cliffs.csv').write_text('\n'.join(shots)+'\n')
    trial = detours(.01*land['z'],current)
    (OUT/'routes.json').write_text(json.dumps(trial, indent=2)+'\n')
    print(len(shots), 'cameras',len(trial.pop('samples')), 'routes',trial)
