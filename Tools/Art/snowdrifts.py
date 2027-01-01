"""Lift the Snowcap ink and the sculptor's crest strokes onto the Lantern collision grid.

Run after biome_paint.py. Coordinates in both drawings are the same 3.75 m survey
squares. The fine lattice exists only around snowbanks. Its edge midpoint flags
are shared across cell and tile boundaries, including at a change in detail.
"""
import argparse
import struct
import xml.etree.ElementTree as ET
import zlib

import cv2
import numpy as np

from biome_paint import ROOT, ISLANDS, ATLAS, SVG, FACES, blur, face, points, raster, smooth, grid_at, unpack

N = 8
PITCH = 375 / N
CELL = np.dtype([("key", "<u4"), ("sample", "u1", (N + 1, N + 1, 2))])
# Includes all four painted approaches, their off-shore continuation and soft margins.
X0, Y0, X1, Y1 = 0, 460, 592, 876
# Filled snow pillows. Lengths in cm.
EASE = 2000.  # Taper from the neck to avoid a second ridge inside winter.
PINHOLE = 160             # Largest enclosed gap, in fine samples, that is bridged.
VAST = 4000.              # Without a winter mask, deeper bodies are open country.


def brush(path, target):
    d = path.attrib["d"]
    feather = float(path.get("data-feather", ".35"))
    xs, ys = zip(*points(d))
    margin = 3 * feather + 2
    x0 = max(0, int(np.floor((min(xs) - X0 - margin) * N)))
    y0 = max(0, int(np.floor((min(ys) - Y0 - margin) * N)))
    x1 = min(target.shape[1], int(np.ceil((max(xs) - X0 + margin) * N)))
    y1 = min(target.shape[0], int(np.ceil((max(ys) - Y0 + margin) * N)))
    if x0 >= x1 or y0 >= y1:
        if path.get("data-cover") == "snow" or path.get("data-cm"):
            raise ValueError("Expand the snow crop to include " + d)
        return
    area = target[y0:y1, x0:x1]
    if path.get("data-cover") not in ("snow", None) and not area.any():
        return
    bounds = X0 + (x0 - .5) / N, Y0 + (y0 - .5) / N, (x1 - x0) / N, (y1 - y0) / N
    ink = blur(raster(d, 1024 * N, bounds), feather * N) * float(path.get("opacity", "1"))
    if path.get("data-cm"):
        np.maximum(area, ink * float(path.get("data-cm")), out=area)
    elif path.get("data-cover") == "snow":
        area += (1 - area) * ink
    else:
        area *= 1 - ink


def pinholes(ice):
    """Tiny gaps fully enclosed by snow, which would otherwise dig pits."""
    _, labels, stats, _ = cv2.connectedComponentsWithStats(1 - ice, connectivity=4)
    x, y, w, h, area = stats.T
    small = (area <= PINHOLE) & (x > 0) & (y > 0) & (x + w < ice.shape[1]) & (y + h < ice.shape[0])
    small[0] = False
    return small[labels]


def signed_distance(snow):
    """Signed distance in cm, following the ink's actual outline."""
    ice = (snow > .43).astype(np.uint8)
    ice[pinholes(ice)] = 1
    distance = cv2.distanceTransform(ice, cv2.DIST_L2, 5) - cv2.distanceTransform(1 - ice, cv2.DIST_L2, 5)
    return ice, blur(distance, .88) * PITCH


def shore_lift(distance):
    """Edge of the continuous winter region. A short round lip rolls into a
    gentler shoulder. Within deep, uninterrupted snow, meet the already white
    terrain again."""
    lip = smooth(-47., 74., distance)
    body = smooth(-24., 249., distance)
    return (26. * lip + 13. * body) * (1 - smooth(235., 680., distance))


def pillow(distance):
    """The same lip, so the painted footprint stays opaque up to its edge,
    over a body that only swells toward the heart. Peaks below 47 cm."""
    lip = smooth(-47., 74., distance)
    body = smooth(-24., 249., distance)
    crown = -np.expm1(-np.clip(distance - 100., 0., 1e4) / 450.)
    return 26. * lip + 12. * body + 9. * crown


def settle(lift, knee=52., top=60.):
    """Ease stacked depth under the validated ceiling without a flat clip."""
    over = np.maximum(lift - knee, 0.)
    return lift - over - (top - knee) * np.expm1(-over / (top - knee))


def infill(ice, distance, winter=None):
    """Share of the pillow profile. Every body apart from the mainland is
    filled, even when it holds a scrap of the winter face. Lobes painted out
    from the mainland are filled too and ease back inside the face."""
    count, labels, stats, _ = cv2.connectedComponentsWithStats(ice, connectivity=8)
    solid = labels > 0
    main = np.zeros(count, bool)
    if winter is None:
        main[labels[solid & (distance > VAST)]] = True
        winter = solid
    else:
        winter = np.asarray(winter, bool)
        area = np.bincount(labels[solid & winter], minlength=count)
        area = np.where(area > 0, stats[:, cv2.CC_STAT_AREA], 0)
        main = (area > 0) & (area >= .5 * area.max())
    body = main[labels]
    weight = np.zeros(ice.shape, np.float32)
    lobe = body & ~winter
    if lobe.any():
        away = cv2.distanceTransform((~lobe).astype(np.uint8), cv2.DIST_L2, 5) * PITCH
        weight = (1 - smooth(0., EASE, away)).astype(np.float32)
    loose = solid & ~body
    if loose.any():
        # Carry the weight just past the outline to cover the foot of the lip.
        weight[(cv2.dilate(loose.astype(np.uint8), np.ones((7, 7), np.uint8)) > 0) & ~body] = 1
    return weight


def sculpt(snow, crests=None, winter=None):
    """Lift in cm for a snow coverage field. `winter` marks the biome face."""
    snow = np.asarray(snow, np.float32)
    ice, distance = signed_distance(snow)
    gaps = (ice > 0) & (snow <= .43)
    if gaps.any():
        healed = (cv2.dilate(gaps.astype(np.uint8), np.ones((7, 7), np.uint8)) > 0) & (ice > 0)
        snow = np.where(healed, np.float32(1), snow)
    accent = 0. if crests is None else np.asarray(crests, np.float32) * smooth(.2, .91, snow)
    # A crest can keep rising after the winter shoulder recedes.
    lift = shore_lift(distance) + accent
    weight = infill(ice, distance, winter)
    lift += weight * (settle(pillow(distance) + .5 * accent) - lift)
    lift *= smooth(.014, .71, snow)
    return lift.astype(np.float32, copy=False)


def banks(land, folder):
    drawing = ET.parse(folder / "BiomeSeams.svg").getroot()
    edges = {p.attrib["id"]: p.attrib["d"] for p in drawing.find(f"{SVG}g[@id='boundaries']")}
    bounds = X0 - .5 / N, Y0 - .5 / N, X1 - X0 + 1 / N, Y1 - Y0 + 1 / N
    snow = blur(raster(face(FACES["snow"], edges), 1024 * N, bounds), .16 * N)
    winter = snow > .43
    for path in drawing.find(f"{SVG}g[@id='deposits']").iter(SVG + "path"):
        brush(path, snow)
    crests = np.zeros_like(snow)
    for path in ET.parse(folder / "DriftCrests.svg").iter(SVG + "path"):
        brush(path, crests)

    lift = sculpt(snow, crests, winter)
    del winter, crests, snow

    # Fade away well before the edge of a road, the waterline or a floor.
    # Match the two triangles of each base cell. A central difference
    # underestimates the steeper side of a ridge and overfills its lip.
    z = land["height"].astype("f") / (N * PITCH)
    nw, ne, sw, se = z[:-1, :-1], z[:-1, 1:], z[1:, :-1], z[1:, 1:]
    worst = np.maximum(np.hypot(ne - nw, se - ne), np.hypot(se - sw, sw - nw))
    slope = np.zeros_like(z)
    for corner in (slope[:-1, :-1], slope[:-1, 1:], slope[1:, :-1], slope[1:, 1:]):
        np.maximum(corner, worst, out=corner)
    for first in range(0, len(lift), 256):
        patch = lift[first:first + 256]
        y, x = np.indices(patch.shape, dtype="f")
        x = X0 + x / N
        y = Y0 + (y + first) / N
        patch *= smooth(300, 555, grid_at(land["road"].astype("f"), x, y))
        patch *= smooth(-25, 230, grid_at(land["clearance"].astype("f"), x, y))
        patch *= smooth(130, 380, grid_at(land["height"].astype("f"), x, y))
        patch *= 1 - smooth(.36, .76, grid_at(slope, x, y))
    lift = blur(lift, .62)
    # A crest can sit astride the sharper outer lip. Round only those
    # steep overlaps. A steep combined edge would catch a wheel on approach.
    for _ in range(4):
        grade = np.hypot(*np.gradient(lift / PITCH))
        if grade.max() <= .46:
            break
        influence = cv2.dilate(smooth(.37, .455, grade), np.ones((5, 5), "u1"))
        lift += (blur(lift, .89) - lift) * blur(influence, 1.)
    else:
        # Validate the last smoothing pass, even if it used the full budget.
        grade = np.hypot(*np.gradient(lift / PITCH))
    if lift.max() > 63 or grade.max() > .48:
        raise ValueError(f"Invalid drift profile at {lift.max():.1f} cm, slope {grade.max():.2f}")
    print(f"Maximum additional grade {grade.max():.3f}")
    if np.any(lift[[0, -1]]) or np.any(lift[:, [0, -1]]):
        raise ValueError("Bank meets the edge of its crop")
    # A faint trace of ambient occlusion just outside the foot. Any stronger
    # and it draws a thin outline around every pillow.
    shade = np.clip((blur(lift, 1.08) - lift) * .14, 0., 1.) * (1 - smooth(5., 13., lift))
    return np.rint(lift * 4).astype("u1"), np.rint(shade * 127).astype("u1")


def refinement(height, shade):
    """Mark bisected edges bottom up. Enforce a diamond whenever either side
    needs the midpoint. The two base triangles run from NW to SE in the atlas.
    """
    keep = np.zeros_like(height, dtype=bool)
    depth = height.astype("i2")
    shadow = shade.astype("i2")

    def detail(mid, a, b):
        return ((np.abs(2 * depth[mid] - depth[a] - depth[b]) > 12) |
                (np.abs(2 * shadow[mid] - shadow[a] - shadow[b]) > 100))

    for s in (1, 2, 4):
        odd, lo, hi = slice(s, -s, 2 * s), slice(None, -2 * s, 2 * s), slice(2 * s, None, 2 * s)
        even, inner = slice(None, None, 2 * s), slice(2 * s, -2 * s, 2 * s)
        mid = keep[odd, odd]
        plus = detail((odd, odd), (lo, lo), (hi, hi))
        minus = detail((odd, odd), (lo, hi), (hi, lo))
        if s < N // 2:
            plus[::2, 1::2] = minus[::2, 1::2]
            plus[1::2, ::2] = minus[1::2, ::2]
        keep[even, odd] |= detail((even, odd), (even, lo), (even, hi))
        keep[odd, even] |= detail((odd, even), (lo, even), (hi, even))
        if s > 1:
            # A child centre needs the two coarser edges facing it. Folding
            # over all four children also covers neighbours across cells.
            sub = keep[s // 2::s, s // 2::s]
            pair = sub[:, 0::2] | sub[:, 1::2]
            keep[inner, odd] |= pair[1:-1:2] | pair[2::2]
            pair = sub[0::2] | sub[1::2]
            keep[odd, inner] |= pair[:, 1:-1:2] | pair[:, 2::2]
        mid |= plus | keep[lo, odd] | keep[hi, odd] | keep[odd, lo] | keep[odd, hi]
    return keep


def check_surface(data, keep, terrain):
    """Visit the same two triangle trees per cell as NightDrifts::Surface.
    Count every midpoint on both sides of a seam and check the final faces,
    including the original terrain slope under each packed snow sample.
    """
    hits = np.zeros_like(keep, dtype="u1")
    keys = data["key"].astype("i4")
    i, j = keys % 1024, keys // 1024
    x, y = (i - X0) * N, (j - Y0) * N
    limit = np.tan(np.deg2rad(46))  # ANightFighter's walkable floor angle
    faces = 0

    def check_grade(rows, a, b, c, ground):
        nonlocal faces
        if not len(rows):
            return
        # Each child inherits the plane of its parent before the lift.
        # Solve the two edge equations to recover the extra slope from
        # quantized heights. A central difference can miss a steep lip.
        coords = np.array([a, b, c])
        steps = (coords[1:] - coords[0]) * PITCH
        depth = data["sample"][rows[:, None], coords[:, 1], coords[:, 0], 0] * .25
        extra = np.linalg.solve(steps, (depth[:, 1:] - depth[:, :1]).T).T
        before = ground[rows]
        blocked = (np.hypot(*before.T) <= limit) & (np.hypot(*(before + extra).T) > limit)
        if blocked.any():
            k = rows[blocked.argmax()]
            raise ValueError(f"Snow blocks a walkable face in cell ({i[k]}, {j[k]}) at {a}, {b}, {c}")
        faces += len(rows)

    def visit(indices, a, b, c, left, ground):
        if not len(indices):
            return
        if not left:
            check_grade(indices, a, b, c, ground)
            return
        mx, my = (a[0] + b[0]) // 2, (a[1] + b[1]) // 2
        divide = data["sample"][indices, my, mx, 1] >= 128
        check_grade(indices[~divide], a, b, c, ground)
        split = indices[divide]
        hits[y[split] + my, x[split] + mx] += 1
        visit(split, c, a, (mx, my), left - 1, ground)
        visit(split, b, c, (mx, my), left - 1, ground)

    rows = np.arange(len(keys))
    z = terrain.astype("f8") / (N * PITCH)
    nw, ne = z[j, i], z[j, i + 1]
    sw, se = z[j + 1, i], z[j + 1, i + 1]
    visit(rows, (0, 0), (N, N), (N, 0), 6, np.column_stack((ne - nw, se - ne)))
    visit(rows, (N, N), (0, 0), (0, N), 6, np.column_stack((se - sw, sw - nw)))
    bad = np.count_nonzero(hits != 2 * keep)
    if bad:
        raise ValueError(f"{bad} unmatched terrain splits")
    print(f"Matched both sides of all {keep.sum()} adaptive edge splits")
    print(f"Checked {faces} terrain faces for newly blocked slopes")
    return faces


def pack(height, shade, stamp, terrain):
    keep = refinement(height, shade)
    active = (height > 0) | (shade > 0) | keep
    windows = np.lib.stride_tricks.sliding_window_view(active, (N + 1, N + 1))[::N, ::N]
    j, i = np.nonzero(windows.any(axis=(-1, -2)))
    data = np.empty(len(i), dtype=CELL)
    data["key"] = i + X0 + 1024 * (j + Y0)
    for k, field in enumerate((height, shade | (keep.astype("u1") << 7))):
        window = np.lib.stride_tricks.sliding_window_view(field, (N + 1, N + 1))
        data["sample"][..., k] = window[j * N, i * N]
    check_surface(data, keep, terrain)
    payload = data.tobytes()
    print(f"{len(i)} bank cells, {keep.sum()*2} extra triangles, {height.max()/4:.2f} cm peak, "
          f"{len(payload)/1048576:.2f} MiB")
    return struct.pack("<4sIII", b"PND1", stamp, len(data), zlib.crc32(payload)) + payload


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--publish", action="store_true")
    args = parser.parse_args()
    raw, _, land = unpack(ROOT / ATLAS)
    height, shade = banks(land, ROOT / ISLANDS)
    result = pack(height, shade, zlib.crc32(raw), land["height"])
    folder = ROOT / ATLAS.parent if args.publish else ROOT / "Saved/QA/Paint078"
    folder.mkdir(parents=True, exist_ok=True)
    dest = folder / "LanternDrifts.pni"
    tmp = dest.with_suffix(".pni.tmp")
    tmp.write_bytes(result)
    tmp.replace(dest)


if __name__ == "__main__":
    main()
