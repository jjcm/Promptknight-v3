"""Replay a real failed fit and its repair on the same procedural movement.

Only used for the bundled stationmaster. All frames are rasterized from
the exported triangles and weighted joints. No network assets or accounts.
"""
from __future__ import annotations

import base64
import io
import json
from pathlib import Path

import numpy as np
from PIL import Image

from glb_io import require
from inspect_rig import Player, measure, test_edges
import workshop


def correspondence(first, final):
    """Refuse to compare different source geometry or different performances."""
    for k in ('v', 'normal', 'f', 'uv', 'texture'):
        require(np.array_equal(getattr(first, k), getattr(final, k)), 'Different surface at '+k)
    count = first.n
    require(final.names == first.names+['brush'] and np.array_equal(first.parent, final.parent[:count])
            and np.array_equal(first.rest, final.rest[:count]), 'Different source skeletons')
    before, a = first.clips['mobility']
    after, b = final.clips['mobility']
    require(len(before) == 37 and np.array_equal(before, after) and np.array_equal(a, b[:, :count]),
            'The shared joints must move identically')


def strain(p, edges):
    a, b, reference = edges
    factor = np.linalg.norm(p[a] - p[b], axis=1) / reference
    # Color the strongest adjoining edge. Shared and repeated edges use
    # the same rest-length cutoff as the independent exported-file check.
    maximum = np.ones(len(p))
    for key in (a, b):
        np.maximum.at(maximum, key, factor)
    weight = np.clip((maximum - 1.5) / 1.75, 0., 1.)
    color = np.empty((len(p), 4))
    color[:, :3] = [255., 190., 48.] + weight[:, None] * [0., -143., 35.]
    color[:, 3] = np.clip((maximum - 1.4)*5., 0., 1.)
    return float(np.quantile(factor, .99)), color


def frame_pair(players):
    """Render one fixed side view. Keep scale, time and projection locked."""
    import studio
    w, h = 640, 484
    rotation = studio.camera(108, 5)
    axes = np.array([1., -1., 1.])
    view = lambda v: v[:, [2, 0, 1]]*axes
    base = players[0]
    low, high = np.full(3, np.inf), np.full(3, -np.inf)
    for avatar in players:
        for matrix in avatar.clips['mobility'][1]:
            points = view(avatar.skin(matrix)) @ rotation
            low = np.minimum(low, points.min(0))
            high = np.maximum(high, points.max(0))
    focus = rotation @ ((low+high)*.5)
    scale = 1.09*max((high[:2]-low[:2])/[w, h])
    mesh = dict(tex=np.asarray(Image.open(io.BytesIO(base.texture)).convert('RGB')), f=base.f, uv=base.uv)
    edges = test_edges(base)
    for i in range(37):
        cell = {'photo': [], 'stress': [], 'p99': []}
        for avatar in players:
            p, normals = avatar.skin(avatar.clips['mobility'][1][i], normals=True)
            amount, accent = strain(p, edges)
            cell['p99'].append(round(amount, 6))
            mesh.update(v=view(p), n=studio.normalize(view(normals)))
            for kind, paint in (('photo', None), ('stress', accent)):
                rgba, _ = studio.project(mesh, w, h, rotation, scale, .5*h, focus, paint=paint)
                file = io.BytesIO()
                Image.fromarray(rgba).save(file, 'WEBP', quality=86, method=3)
                cell[kind].append(base64.b64encode(file.getvalue()).decode('ascii'))
        yield cell


def compare(before, after, out, receipt):
    a, b = Player(before), Player(after)
    correspondence(a, b)
    old, new = measure(a), workshop.load(out/'inspection.json')
    require(not old['passed'] and new['passed'] and new['sha256'] == workshop.digest(after),
            'Expected one rejected and one approved playback')
    require('stretch' in receipt['attempts'][0]['failed'] and receipt['attempts'][0]['passed'],
            'Expected to repair an initial stretch failure')
    require(old['checked_edges'] == new['checked_edges'], 'Different edge samples')
    frames = list(frame_pair((a, b)))
    for i, assessment in enumerate((old, new)):
        peak = assessment['clips']['mobility']['peaks']['p99']['value']
        require(abs(peak-max(r['p99'][i] for r in frames)) < 1e-6, 'Playback and chart disagree')
    summary = dict(shared_joints=a.n, frames=len(frames), measured_edges=old['checked_edges'],
                   first=old, repaired=new, p99_by_frame=[r['p99'] for r in frames],
                   motion='Procedural mobility probe. No film or new training.')
    workshop.dump(out/'recovery.json', summary)
    # No raw model strings, file names, player text or external resources
    # are embedded. Only numeric arrays and the rendered WebP frames.
    payload = json.dumps(dict(edges=old['checked_edges'], shared=a.n, frames=frames),
                         allow_nan=False, separators=(',', ':'))
    template = Path(__file__).with_name('recovery.html').read_text(encoding='utf8')
    require(template.count('__RIG_FRAMES__') == 1, 'Invalid playback template')
    (out/'recovery.html').write_text(template.replace('__RIG_FRAMES__', payload), encoding='utf8')
    receipt['comparison'] = dict(before_passed=False, after_passed=True, shared_joints=a.n,
                                 measured_edges=old['checked_edges'], frames=len(frames))
