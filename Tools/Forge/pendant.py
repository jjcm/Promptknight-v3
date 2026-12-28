"""Refit a broken collar bell on the actual reconstructed animal.

A small reflective pendant is often returned as two shells, bits of the slit,
and several chips hovering under them. Only accept an unambiguous cluster of
gold fragments below the face with a single matching gold neck attachment.
The socket, radius, drop and collar color come from that cluster.
"""

import re
import copy

import numpy as np
from scipy import sparse
from scipy.spatial.transform import Rotation


def locate(a):
    if a.kind != "quadruped" or not re.search(
        r"\bbell\b", a.spec.get("prompt", ""), re.I
    ):
        return
    m = a.surface()
    v, t = m["v"], m["f"]
    uv = m["uv"]
    rgb = m["tex"]
    x, y, z = v.T
    h = a.h
    neck = a.at("neck")
    allowed = (
        (x > neck[0] + 0.04 * h)
        & (abs(y - neck[1]) < 0.12 * h)
        & (z < neck[2] + 0.017 * h)
        & (z > neck[2] - 0.29 * h)
    )
    col = rgb[
        tuple(np.clip((uv * rgb.shape[0]).astype(int), 0, rgb.shape[0] - 1).T[::-1])
    ].astype(float)
    r, g, b = col.T
    gold = (r > 93) & (r > 1.30 * b) & (g > 0.55 * r) & (g < 1.06 * r)
    w, inv = np.unique(v.round(4), axis=0, return_inverse=True)
    inv = inv.ravel()
    i = inv[t]
    adj = sparse.csr_matrix(
        (np.ones(i.size, np.uint8), (i.ravel(), np.roll(i, 1, axis=1).ravel())),
        shape=(len(w), len(w)),
    )
    n, l = sparse.csgraph.connected_components(adj, directed=False)
    if not 4 <= n <= 1024:
        return
    labels = l[inv]
    count = np.bincount(labels)
    body = np.argmax(count)
    broken = (np.bincount(labels, allowed & gold) > 0.78 * count) & (
        count < 0.058 * len(v)
    )
    broken[body] = False
    if broken.sum() < 3:
        return
    pieces = broken[labels]
    parts = v[pieces]
    lo, hi = parts.min(0), parts.max(0)
    s = hi - lo
    R = 0.25 * (s[0] + s[1])
    if not (
        0.025 * h < R < 0.085 * h
        and abs(s[1] - s[0]) < R * 0.72
        and 0.66 * R < s[2] < 2.43 * R
    ):
        return
    center = 0.5 * (lo + hi)
    # Walk the gold connected to the original collar across UV chart seams.
    near = (
        (abs(y - center[1]) < 1.19 * R)
        & (x > center[0] - 1.38 * R)
        & (z < lo[2] + 2.45 * R)
        & (z > lo[2])
    )
    active = np.bincount(inv[(labels == body) & gold & near], minlength=len(w)) > 0
    if active.sum() < 18:
        return
    _, part = sparse.csgraph.connected_components(
        adj[active][:, active], directed=False
    )
    region = np.zeros(len(w), bool)
    region[np.flatnonzero(active)[part == np.argmax(np.bincount(part))]] = True
    stem = region[inv]
    if stem.sum() > 0.08 * len(v):
        return
    top = v[stem].max(0)
    if top[0] < center[0] + 0.35 * R or not 1.5 * R < top[2] - lo[2] < 2.46 * R:
        return
    zone = t[stem[t].sum(-1) == 1]
    if not 5 <= len(zone) <= 106:
        return
    # Keep the winding of the retained border. Close a single small open edge.
    edges = np.stack([np.roll(f, -np.argmax(stem[f]))[1:] for f in zone])
    rim = inv[edges]
    grade = np.bincount(rim.ravel())
    if grade.max() > 2 or (grade == 1).sum() > 2:
        return
    if (grade == 1).sum():
        start, end = (
            np.setdiff1d(rim[:, 0], rim[:, 1]),
            np.setdiff1d(rim[:, 1], rim[:, 0]),
        )
        if (
            len(start) != 1
            or len(end) != 1
            or np.linalg.norm(w[start] - w[end]) > 1.17 * R
        ):
            return
        edges = np.vstack(
            (
                edges,
                [edges[rim[:, 1] == end[0], 1][0], edges[rim[:, 0] == start[0], 0][0]],
            )
        )
    edge = np.unique(edges.ravel())
    if v[edge, 0].max() > center[0] + 0.08 * R or v[edge, 2].min() < lo[2] + 0.89 * R:
        return
    color = np.median(col[edge], axis=0)
    seat = v[edge].mean(0)
    seat[1] = center[1]
    pivot = center.copy()
    pivot[2] = top[2] - 0.23 * R
    pivot[0] = max(pivot[0], seat[0] + 0.79 * R)
    return dict(
        radius=float(R),
        center=center,
        seat=seat,
        pivot=pivot,
        edges=edges,
        color=color,
        remove=pieces | stem,
        fragments=int(broken.sum()),
        replaced=int((pieces | stem).sum()),
    )


def swing(a, clips, fit):
    from secondary import derivatives, response

    # The hinge is a direct child of the chest. A tiny loop bridges the soft
    # collar without inheriting the skull's aim correction on a weapon switch.
    base = a.index["chest"]
    hinge = len(a.names)
    pivot = fit["pivot"].astype(float)
    a.names = list(a.names) + ["bell"]
    a.index = {name: i for i, name in enumerate(a.names)}
    a.parent = np.r_[a.parent, base]
    a.p = np.vstack([a.p, pivot])
    a.rel = a.p - a.p[a.parent]
    a.rel[0] = a.p[0]
    length = 1.34 * fit["radius"]
    lever = np.array([0.111, 0.0, -1.0])
    summary = {}
    for label, clip in clips.items():
        poses = clip["poses"]
        loop = bool(clip.get("loop"))
        hz = (len(poses) - (not loop)) / clip["length"]
        q = np.stack([p.r[base] for p in poses])
        path = np.stack([p.p[base] for p in poses]) + q @ a.rel[hinge]
        speed, acc = derivatives(path, hz, loop)
        pull = np.einsum(
            "nji,nj->ni", q, [0.0, 0.0, -981.0] - 0.54 * acc - 1.22 * speed
        )
        drive = np.cross(lever, pull) / length
        spin = response(drive, hz, 2.97, 0.39, loop)
        spin[:, 0] = 0.39 * np.tanh(spin[:, 0] / 0.39)
        # Asymmetric stop. Let the bell fly forward freely and stop at the bib.
        spin[:, 1] = np.where(
            spin[:, 1] > 0,
            0.15 * np.tanh(spin[:, 1] / 0.15),
            0.52 * np.tanh(spin[:, 1] / 0.52),
        )
        spin[:, 2] = 0.12 * np.tanh(spin[:, 2] / 0.12)
        turn = Rotation.from_rotvec(spin).as_matrix()
        travel = (turn - np.eye(3)) @ (lever * length)
        step = np.linalg.norm(np.diff(travel, axis=0), axis=1)
        seam = float(np.linalg.norm(travel[-1] - travel[0])) if loop else 0.0
        if not np.isfinite(travel).all() or seam > 1.24 * step.max() + 0.051:
            raise ValueError(("Bell seam", label))
        summary[label] = dict(
            peak_cm=round(float(np.linalg.norm(travel, axis=1).max()), 4),
            step_cm=round(float(step.max()), 4),
            seam_cm=round(seam, 4),
            hz=round(hz, 3),
        )
        for j, p in enumerate(poses):
            p.a = a
            p.idx = a.index
            p.p = np.vstack([p.p, path[j]])
            p.r = np.concatenate((p.r, (q[j] @ turn[j])[None]))
    return summary


class Brass:
    def __init__(self, a, fit, rgb, surface):
        self.a = a
        self.pivot = fit["pivot"]
        self.radius = fit["radius"]
        self.m = m = a.surface()
        h, w = rgb.shape[:2]
        rows = 64
        shade = np.vstack(
            [
                fit["color"],
                [232, 151, 42],
                [252, 194, 66],
                [140, 69, 14],
                [37, 15, 17],
                [255, 218, 113],
            ]
        )
        finish = np.array(
            [[176, 6], [86, 152], [75, 159], [96, 173], [182, 23], [72, 145]]
        )
        idx = (np.arange(w) * len(shade)) // w
        self.uv = np.column_stack(
            (
                (np.arange(len(shade)) + 0.5) / len(shade),
                np.full(len(shade), 1.0 - rows * 0.5 / h),
            )
        )
        import cv2

        def extend(img, color):
            extra = np.tile(color[idx].astype(np.uint8), (rows, 1, 1))
            return np.vstack(
                [cv2.resize(img, (w, h - rows), interpolation=cv2.INTER_AREA), extra]
            )

        m["tex"] = extend(rgb, shade)
        m["uv"][:, 1] *= 1.0 - rows / h
        a._ornament = (
            m["tex"],
            extend(surface, np.column_stack([np.full((len(shade), 2), 128), finish])),
        )
        keep = ~fit["remove"]
        remap = np.cumsum(keep) - 1
        f = m["f"]
        m["f"] = remap[f[keep[f].all(1)]].astype(f.dtype)
        for key in ("v", "tan", "n", "uv", "joints", "weights", "bind_vital"):
            if key in m:
                m[key] = m[key][keep]
        ends = remap[fit["edges"]]
        # Duplicate the border with identical skinned positions and new UVs.
        ring = np.unique(ends)
        anchor = fit["seat"]
        ids = np.arange(len(ring))
        i = len(m["v"])
        for key in ("v", "tan", "n", "uv", "joints", "weights", "bind_vital"):
            if key in m:
                m[key] = np.concatenate([m[key], m[key][ring]])
        m["uv"][i:] = self.uv[0]
        c = i + len(ids)
        faces = np.column_stack(
            [np.searchsorted(ring, ends) + i, np.full(len(ends), c)]
        )
        self.add([anchor], faces, [[0.83, 0, -0.5578]], 0, "chest", absolute=True)

    def add(self, xyz, tri, normals, color, bone="bell", absolute=False):
        m = self.m
        xyz = np.asarray(xyz).reshape(-1, 3)
        normals = np.asarray(normals).reshape(-1, 3)
        count = len(xyz)
        faces = np.array(tri) if absolute else np.array(tri)[:, ::-1] + len(m["v"])
        m["f"] = np.vstack([m["f"], faces.astype(m["f"].dtype)])
        verts = xyz if absolute else self.pivot + xyz * self.radius
        d = dict(
            v=verts,
            n=normals,
            tan=np.tile([0, 1, 0, 1], (count, 1)),
            uv=np.tile(self.uv[color], (count, 1)),
            joints=np.tile([self.a.index[bone], 0, 0, 0], (count, 1)),
            weights=np.tile([1, 0, 0, 0], (count, 1)),
            bind_vital=np.zeros(count),
        )
        for key, arr in d.items():
            if key in m:
                m[key] = np.concatenate([m[key], np.asarray(arr, dtype=m[key].dtype)])

    def item(self, obj, pos, scale, color, turn=None, bone="bell"):
        if turn is None:
            turn = np.eye(3)
        obj.vertices = (obj.vertices * np.asarray(scale)) @ turn.T + np.asarray(pos)
        self.add(obj.vertices, obj.faces, obj.vertex_normals, color, bone)

    def build(self):
        import trimesh as tm

        ball = lambda: tm.creation.icosphere(subdivisions=2)
        ring = lambda radius, tube: tm.creation.torus(
            major_radius=radius, minor_radius=tube, major_sections=36, minor_sections=10
        )
        Rx, Ry = Rotation.from_rotvec(
            [[np.pi / 2, 0, 0], [0, np.pi / 2, 0]]
        ).as_matrix()
        # A beveled gold socket, pin and interlocking wire eye.
        self.item(ball(), [-0.662, 0, -0.102], [0.544, 0.437, 0.425], 3, bone="chest")
        self.item(ball(), [-0.590, 0, -0.089], [0.409, 0.414, 0.391], 2, bone="chest")
        self.item(ring(0.265, 0.069), [-0.24, 0, -0.07], 1.0, 2, Rx, "chest")
        self.item(ring(0.226, 0.069), [0.019, 0, -0.19], 1.0, 5, Ry)
        self.item(ball(), [0.058, 0, -0.427], [0.252, 0.233, 0.137], 3)
        # Rolled lip, shadow below it and brass dome.
        at = np.array([0.095, 0, -1.318])
        self.item(tm.creation.icosphere(subdivisions=3), at, [0.919, 0.919, 0.929], 1)
        self.item(ring(0.910, 0.045), at + [0, 0, -0.096], 1.0, 3)
        self.item(ring(0.916, 0.091), at + [0, 0, 0.004], 1.0, 2)
        self.item(ring(0.886, 0.019), at + [0, 0, 0.246], 1.0, 5)
        for theta in np.linspace(0.02, np.pi * 2 + 0.02, 4, endpoint=False):
            R = Rotation.from_rotvec([0, 0, theta]).as_matrix()
            self.item(
                ball(),
                at + R @ [0.777, 0, -0.47],
                [0.042, 0.121, 0.121],
                4,
                R @ Rotation.from_rotvec([0, 0.552, 0]).as_matrix(),
            )
            # Recessed slots shaded darker than the lip. Their centers follow
            # the curvature so they are flush at the lower pole.
            for t in [0.756, 1.093, 1.408]:
                T = R @ Rotation.from_rotvec([0, t, 0]).as_matrix()
                self.item(ball(), at + T @ [0.911, 0, 0], [0.032, 0.035, 0.2], 4, T)
            self.item(ball(), at + R @ [0.814, 0, 0.426], [0.041, 0.061, 0.061], 5, R)
        self.item(ball(), at + [0, 0, -0.923], [0.124, 0.124, 0.025], 4)


def install(a, clips, source):
    fit = locate(a)
    if fit is None:
        return clips, None
    from pack import textures

    rgb, surface = textures(a, source)
    prepared = {
        k: dict(track, poses=[copy.copy(q) for q in track["poses"]])
        for k, track in clips.items()
    }
    tracks = swing(a, prepared, fit)
    Brass(a, fit, rgb, surface).build()
    # A chart split bordering the former stem can lose its final face.
    # Strip those orphaned vertices before exporting either representation.
    m = a.surface()
    used, indices = np.unique(m["f"], return_inverse=True)
    m["f"] = indices.reshape(m["f"].shape).astype(m["f"].dtype)
    for key in ("v", "n", "tan", "joints", "weights", "uv", "bind_vital"):
        if key in m:
            m[key] = m[key][used]
    return prepared, dict(
        tracks=tracks,
        pivot=fit["pivot"].tolist(),
        radius=fit["radius"],
        fragments=fit["fragments"],
        replaced=fit["replaced"],
    )
