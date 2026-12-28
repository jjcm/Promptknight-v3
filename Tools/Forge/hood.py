"""Measure the facing of an upright flared hood and turn it toward travel.

Side-view reference images can leave the face perpendicular to the tail.
Apply an axial turn only through the narrow raised portion of the neck.
The eyes and top of the hood have one rigid transform. The tail stays still.
"""

import numpy as np


def align(m, conversion):
    v = m["v"]
    x, y, z = v.T
    h = np.ptp(z)
    level = (z - z.min()) / h
    # The minor axes of multiple cross sections agree on a broad neck
    # shield. Do not infer heading from a flexible spike, horn or wing.
    angles = []
    stations = []
    for t in np.linspace(0.475, 0.755, 8):
        slice_ = v[abs(level - t) < 0.024, :2]
        if len(slice_) < 22:
            continue
        vals, vec = np.linalg.eigh(np.cov(slice_.T))
        if vals[1] < 6.25 * vals[0] or np.sqrt(vals[1]) < 0.084 * h:
            continue
        f = vec[:, 0]
        if f[0] < 0:
            f = -f
        angles.append(np.arctan2(f[1], f[0]))
        stations.append(np.median(slice_, axis=0))
    if len(angles) < 4:
        return
    yaw = np.median(angles)
    if abs(yaw) < 0.133 or np.quantile(abs(angles - yaw), 0.8) > 0.14:
        return
    center = np.median(stations, axis=0)
    snout = v[level > 0.854, :2]
    if len(snout) < 30:
        return
    facing = np.array([np.cos(yaw), np.sin(yaw)])
    view = (snout - center) @ facing
    if np.median(view) < -0.04 * h or np.quantile(view, 0.9) < 0.085 * h:
        return
    shaft = v[(level > 0.3) & (level < 0.366), :2]
    if len(shaft) < 15:
        return
    pivot = (np.percentile(shaft, 3, axis=0) + np.percentile(shaft, 97, axis=0)) * 0.5
    rr = np.linalg.norm(v[:, :2] - pivot, axis=1) / h
    if np.percentile(np.linalg.norm(shaft - pivot, axis=1), 95) > 0.23 * h:
        return
    # A separate tail loop can be as high as the narrow neck.
    if np.any((level > 0.319) & (level < 0.455) & (rr > 0.334)):
        return
    start = max(
        0.199, float(level[(rr > 0.26) & (level < 0.319)].max(initial=0.17)) + 0.012
    )
    stop = 0.575
    u = np.clip((level - start) / (stop - start), 0.0, 1.0)
    turn = -yaw * u * u * (3.0 - 2.0 * u)
    derivative = -yaw * 6.0 * u * (1.0 - u) / ((stop - start) * h)
    c, s = np.cos(turn), np.sin(turn)

    def rot(q):
        return np.column_stack((c * q[:, 0] - s * q[:, 1], s * q[:, 0] + c * q[:, 1]))

    moved = rot(v[:, :2] - pivot)
    # Shift the centerline by at most a tenth of the length above the
    # shoulder. The offset dies out below the upright segment.
    lateral = np.clip(-pivot[1], -0.071 * h, 0.071 * h)
    a = np.clip((level - start) / (0.704 - start), 0.0, 1.0)
    moved_y = lateral * a * a * (3.0 - 2.0 * a)
    dy = lateral * 6.0 * a * (1.0 - a) / ((0.704 - start) * h)
    shift = np.column_stack((-moved[:, 1] * derivative, moved[:, 0] * derivative + dy))
    out = v.copy()
    out[:, :2] = moved + pivot
    out[:, 1] += moved_y
    # Protect discontinuous or unusually thin reconstructions from a
    # spurious fit before any of these adjustments reach the bind.
    f = m["f"]

    def edges(q):
        p = q[f]
        return np.linalg.norm(np.roll(p, -1, axis=1) - p, axis=-1)

    lengths = edges(v)
    changes = (edges(out) + 0.025) / (lengths + 0.025)
    if np.percentile(changes, 99.8) > 1.68 or changes.max() > 2.10:
        return
    n = m["n"].copy()
    n[:, :2] = rot(n[:, :2])
    n[:, 2] -= (shift * n[:, :2]).sum(-1)
    n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1.0e-10)
    m.update(v=out, n=n)
    conversion["hood"] = dict(
        turn_degrees=round(float(-np.degrees(yaw)), 4),
        height=[float(start * h), float(stop * h)],
        pivot=pivot.tolist(),
        shift_cm=float(lateral),
        stretch_p99=round(float(np.percentile(changes, 99)), 4),
        stretch_max=round(float(changes.max()), 4),
    )
