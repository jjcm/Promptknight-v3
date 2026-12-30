"""Independent glTF playback. No training code, original rig or game engine required."""
from __future__ import annotations

import hashlib
import numpy as np
from scipy.spatial.transform import Rotation

from glb_io import GLB, at, integer, require


class Player:
    """Read the actual skin, inverse binds, parent-relative keys and triangles in the output file."""
    def __init__(self, path):
        self.glb = g = GLB(path)
        doc = g.doc
        v, f, self.uv, self.texture, attr = g.surface()
        self.v, self.f = v.astype(np.float64), f
        self.normal = g.array(attr['NORMAL'], 'VEC3', {5126})
        self.joint = g.array(attr['JOINTS_0'], 'VEC4', {5121, 5123})
        self.weight = g.array(attr['WEIGHTS_0'], 'VEC4', {5126})
        require(len(doc['skins']) == 1 and doc['nodes'][0].get('skin') == 0
                and doc['nodes'][0].get('mesh') == 0 and doc['scenes'][0]['nodes'] == [0, 1],
                'Expected a PromptKnight editable skin with one mesh and a separate skeleton')
        skin = doc['skins'][0]
        self.n = n = len(skin['joints'])
        require(2 <= n <= 255 and skin['joints'] == list(range(1, n + 1)) and len(doc['nodes']) == n+1
                and skin['skeleton'] == 1, 'Unsupported skeleton ordering')
        require(self.joint.max() < n and self.weight.min() >= 0 and self.weight.max() <= 1.00001
                and np.max(np.abs(self.weight.sum(axis=1)-1)) < .0001, 'Invalid four-joint weights')
        self.parent = np.full(n, -1, dtype=int)
        self.rest = np.zeros((n, 3))
        self.names = []
        for i, node in enumerate(doc['nodes']):
            require(not any(k in node for k in ('matrix', 'rotation', 'scale')), 'Unexpected bind transform')
            if i == 0:
                require('translation' not in node and not node.get('children'), 'Nonidentity mesh node')
                continue
            t = np.asarray(node['translation'], float)
            require(np.max(np.abs(t)) <= 1000., 'Bind translation outside expected scale')
            require(t.shape == (3,) and np.isfinite(t).all(), 'Invalid bind translation')
            self.names.append(node['name'])
            self.rest[i - 1] = t
            for child in node.get('children', []):
                k = integer(child, i+1, n) - 1
                require(self.parent[k] == -1, 'Duplicate bone parent')
                self.parent[k] = i-1
        require(np.all(self.parent[1:] >= 0) and len(set(self.names)) == n, 'Unreachable or duplicate bones')
        bind = g.array(skin['inverseBindMatrices'], 'MAT4', {5126})
        require(len(bind) == n, 'Missing inverse binds')
        self.inverse = bind.reshape(n, 4, 4).transpose(0, 2, 1)
        self.identity = np.tile(np.eye(4), (1, n, 1, 1))
        self.identity[0, :, :3, 3] = self.rest
        rest_error = float(np.abs(self.world(self.identity.copy()) - np.eye(4)).max())
        require(rest_error < 2.e-5, 'Inverse binds do not reconstruct the rest mesh')
        self.rest_error = rest_error
        self.clips = {}
        total = 0
        require(len(doc.get('animations', [])) <= 64, 'Too many animation clips')
        for animation in doc.get('animations', []):
            require(len(animation['channels']) == n+1, 'Expected one root and one rotation per joint')
            key = animation['name']
            require(isinstance(key, str) and key and key not in self.clips, 'Duplicate or empty animation name')
            moments, local, seen = None, None, set()
            for channel in animation['channels']:
                sampler = at(animation['samplers'], channel['sampler'])
                require(sampler.get('interpolation', 'LINEAR') == 'LINEAR', 'Expected linear curves')
                times = g.array(sampler['input'], 'SCALAR', {5126})
                if moments is None:
                    total += len(times)
                    require(total <= 1024 and len(times) >= 2 and times[0] == 0 and
                            (np.diff(times) > 0).all() and times[-1] <= 60, 'Invalid playback clock or oversized clip')
                    moments = times
                    local = np.repeat(self.identity, len(times), axis=0)
                require(np.array_equal(moments, times), 'Unsynchronized channels')
                bone = integer(channel['target']['node'], 1, n) - 1
                target = channel['target']['path']
                require((bone, target) not in seen, 'Duplicate channel')
                seen.add((bone, target))
                if target == 'translation' and bone == 0:
                    tr = g.array(sampler['output'], 'VEC3', {5126})
                    require(len(tr) == len(times) and np.max(np.abs(tr)) <= 1000, 'Missing root key')
                    local[:, 0, :3, 3] = tr
                else:
                    require(target == 'rotation', 'Unexpected articulation channel')
                    q = g.array(sampler['output'], 'VEC4', {5126})
                    require(len(q) == len(times) and np.max(np.abs(np.linalg.norm(q, axis=1)-1)) < .0001,
                            'Invalid rotation keys')
                    require(np.min((q[1:]*q[:-1]).sum(axis=1)) > -.0001, 'Quaternion sign discontinuity')
                    local[:, bone, :3, :3] = Rotation.from_quat(q).as_matrix()
            require(len(seen) == n+1, 'Missing rotation or root channel')
            self.clips[key] = (moments, self.world(local))
        require(self.clips, 'Missing animation to inspect')

    def world(self, local):
        for i in range(1, self.n):
            local[:, i] = local[:, self.parent[i]] @ local[:, i]
        return local @ self.inverse

    def skin(self, matrix, normals=False):
        blend = np.zeros((len(self.v), 3, 4))
        for k in range(4):
            blend += matrix[self.joint[:, k], :3] * self.weight[:, k, None, None]
        positions = np.einsum('ijk,ik->ij', blend[:, :, :3], self.v) + blend[:, :, 3]
        if normals:
            return positions, np.einsum('ijk,ik->ij', blend[:, :, :3], self.normal)
        return positions


def test_edges(player):
    # Distances in the GLB are metres. Mirror the physical edge and seam
    # definitions of the pre-camera check, across every exported key.
    v, f = player.v, player.f
    a, b = np.concatenate([f[:, [i, (i+1) % 3]] for i in range(3)]).T
    length = np.linalg.norm(v[a] - v[b], axis=1)
    ok = length > max(.002, np.ptp(v, axis=0).max() * .00165)
    require(ok.sum() >= 36, 'No usable edges')
    return a[ok], b[ok], length[ok]


def measure(player):
    v, f = player.v, player.f
    a, b, length = test_edges(player)
    _, first, group = np.unique(np.round(v*50000.), axis=0, return_index=True, return_inverse=True)
    pair = first[group.flatten()]
    duplicate = np.flatnonzero(pair != np.arange(len(pair)))
    result = dict(sha256=hashlib.sha256(player.glb.raw).hexdigest(), bones=player.n,
                  vertices=len(v), triangles=len(f), inverse_bind_error=player.rest_error,
                  checked_edges=len(a), coincident_vertices=len(duplicate), clips={})
    for name, (clock, matrices) in player.clips.items():
        frames, start, motion = [], None, 0.
        for matrix in matrices:
            p = player.skin(matrix)
            require(np.isfinite(p).all(), 'Non-finite skinned vertex')
            stretch = np.linalg.norm(p[a] - p[b], axis=1) / length
            gaps = np.linalg.norm(p[duplicate] - p[pair[duplicate]], axis=1)
            q99, q999 = np.quantile(stretch, [.99, .999])
            frames.append((q99, q999, np.max(stretch), 100 * gaps.max(initial=0.)))
            if start is None:
                start = p
            motion = max(motion, float(np.linalg.norm(p-start, axis=1).max()))
        values = np.array(frames)
        peaks = {key: dict(value=float(values[:, i].max()), frame=int(values[:, i].argmax()))
                 for i, key in enumerate(('p99', 'p999', 'peak', 'crack_cm'))}
        ok = values[:, 0].max() < 3.25 and values[:, 1].max() < 7.4 and values[:, 3].max() < 1.
        result['clips'][name] = dict(frames=len(clock), seconds=float(clock[-1]),
                                     motion_cm=round(100*motion, 4), peaks=peaks,
                                     passed=bool(ok and motion > .0001))
    result['passed'] = all(row['passed'] for row in result['clips'].values())
    return result
