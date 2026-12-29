"""Rasterize the hand-painted Lantern Shoals biome contacts.

The SVG is the source for all cover shapes. Read the existing ground colors
and terrain to preserve paint detail, paving, and wet shore at each mark.

    .venv/bin/python Tools/Art/biome_paint.py
    .venv/bin/python Tools/Art/biome_paint.py --publish

Publishing writes the two derived paint files. Reload them with Tools/ue.sh assets.
"""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import struct
import subprocess
import xml.etree.ElementTree as ET
import zlib

import cv2
import numpy as np
from PIL import Image


ROOT = Path(__file__).resolve().parents[2]
ISLANDS = Path("Art/Islands")
ATLAS = Path("Content/Archipelago/Lantern.pni")
SVG = "{http://www.w3.org/2000/svg}"
REGIONS = ("tea", "snow", "koi", "maple", "dunes", "wind", "salt", "moon")
# Shared outlines are read from the drawing. These lists close the eight
# faces using the same outline on both sides, including the off-island joins.
FACES = {
    "tea": ("tea-koi", "tea-maple", "tea-dunes", "tea-wind", "tea-salt", "tea-snow"),
    "snow": ("-tea-snow", "snow-salt", "snow-moon", (0, 598), "-snow-koi"),
    "koi": ("koi-maple", "-tea-koi", "snow-koi", (0, 164)),
    "maple": ("maple-dunes", "-tea-maple", "-koi-maple", (0, 0), (646, 0)),
    "dunes": ("-maple-dunes", (1024, 0), (1024, 437), "-dunes-wind", "-tea-dunes"),
    "wind": ("dunes-wind", (1024, 812), "-wind-salt", "-tea-wind"),
    "salt": ("wind-salt", (1024, 1024), (528, 1024), "-salt-moon", "-snow-salt", "-tea-salt"),
    "moon": ("-snow-moon", "salt-moon", (0, 1024), (0, 836)),
}
NUMBER = re.compile(r"-?\d*\.?\d+")


def points(d):
    numbers = [float(n) for n in NUMBER.findall(d)]
    return list(zip(numbers[::2], numbers[1::2]))


def point(p):
    return f"{p[0]:g} {p[1]:g}"


def face(perimeter, edges):
    first = current = None
    commands = []
    for side in perimeter:
        if isinstance(side, tuple):
            commands.append("L " + point(side))
            current = side
            continue
        d = edges[side.lstrip("-")]
        curve = points(d)
        if side.startswith("-"):
            curve.reverse()
        if first is None:
            first = current = curve[0]
            commands.append("M " + point(first))
        if current != curve[0]:
            raise ValueError(f"Open corner at {side} {current}, expected {curve[0]}")
        commands.extend("C " + " ".join(map(point, curve[n:n + 3])) for n in range(1, len(curve), 3))
        current = curve[-1]
    if first != current:
        raise ValueError(f"Open perimeter at {first}.")
    return " ".join((*commands, "Z"))


def raster(path, size, bounds):
    x, y, width, height = bounds
    scale = size / 1024
    # The clipped view box is on the same pixel grid as the full-size plate.
    # ImageMagick does the ordinary SVG fill including the cubic curves.
    w, h = int(round(width * scale)), int(round(height * scale))
    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}"
         viewBox="{x:g} {y:g} {width:g} {height:g}">
      <rect x="{x:g}" y="{y:g}" width="{width:g}" height="{height:g}" fill="black"/>
      <path d="{path}" fill="white"/>
    </svg>'''
    result = subprocess.run(
        ["magick", "svg:-", "-depth", "8", "gray:-"],
        input=svg.encode(), stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True,
    )
    return np.frombuffer(result.stdout, dtype=np.uint8).reshape(h, w).astype(np.float32) / 255


def blur(mask, sigma):
    return cv2.GaussianBlur(mask, (0, 0), sigma) if sigma >= .19 else mask


def coverage(source, size):
    drawing = ET.parse(source).getroot()
    boundaries = drawing.find(f"{SVG}g[@id='boundaries']")
    edges = {path.attrib["id"]: path.attrib["d"] for path in boundaries}
    uses = [side.lstrip("-") for perimeter in FACES.values() for side in perimeter if isinstance(side, str)]
    if set(edges) != set(uses) or any(uses.count(edge) != 2 for edge in edges):
        raise ValueError("Each painted boundary must have exactly two faces.")
    scale = size / 1024
    result = np.empty((size, size, len(REGIONS)), np.float32)
    for k, key in enumerate(REGIONS):
        # Snow has a closer edge than stains in grass or dry litter.
        result[:, :, k] = blur(raster(face(FACES[key], edges), size, (0, 0, 1024, 1024)),
                               scale * (.20 if key == "snow" else .78))
    total = result.sum(axis=2, keepdims=True)
    if total.min() < .32:
        raise ValueError(f"Unpainted gap between faces: {total.min():.3f}.")
    result /= total

    deposits = drawing.find(f"{SVG}g[@id='deposits']")
    for path in deposits.iter(SVG + "path"):
        d = path.attrib["d"]
        feather = float(path.get("data-feather", ".35"))
        opacity = float(path.get("opacity", "1"))
        target = REGIONS.index(path.attrib["data-cover"])
        # SVG control points bound the path. Leave enough for the brush's
        # explicitly authored soft edge before rasterizing a local crop.
        xs, ys = zip(*points(d))
        margin = 3 * feather + 2
        x0, y0 = np.floor((np.min(xs) - margin) * scale), np.floor((np.min(ys) - margin) * scale)
        x1, y1 = np.ceil((np.max(xs) + margin) * scale), np.ceil((np.max(ys) + margin) * scale)
        x0, y0, x1, y1 = np.clip([x0, y0, x1, y1], 0, size).astype(int)
        bounds = (x0 / scale, y0 / scale, (x1 - x0) / scale, (y1 - y0) / scale)
        ink = blur(raster(d, size, bounds), feather * scale) * opacity
        area = result[y0:y1, x0:x1]
        area *= 1 - ink[:, :, None]
        area[:, :, target] += ink
    return result


def unpack(path):
    raw = path.read_bytes()
    magic, side, stride, count = struct.unpack_from("<4sIII", raw)
    if magic != b"PNI2" or side != 1025 or stride != 18 or len(raw) != 16 + 28 * count + stride * side**2:
        raise ValueError("Unexpected Lantern terrain survey.")
    lots = [struct.unpack_from("<2f", raw, 16 + 28 * k) for k in range(8)]
    land = np.frombuffer(raw, dtype=[
        ("height", "<i2"), ("road", "<u2"), ("clearance", "<i2"),
        ("weights", "u1", 8), ("color", "u1", 4),
    ], offset=16 + 28 * count).reshape((side, side))
    return raw, lots, land


def smooth(a, b, x):
    v = np.clip((x - a) / (b - a), 0, 1)
    return v * v * (3 - 2 * v)


def to_linear(x):
    x = x.astype(np.float32) / 255
    return np.where(x <= .04045, x / 12.92, ((x + .055) / 1.055)**2.4)


def to_srgb(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= .0031308, x * 12.92, 1.055 * x**(1 / 2.4) - .055)


def ink_amount(height, slope, path):
    # Ground under existing features retains its original material.
    strand = smooth(.15, 3.5, height)
    rigid_rock = 1 - .69 * smooth(.46, 1.03, slope)
    passage = 1 - smooth(.08, .74, path)
    return strand * rigid_rock * passage


def corrected(base, old, cover, dyes, ink):
    before = old @ dyes
    after = cover @ dyes
    # Scale the difference in pigments by the existing shade and brushwork.
    # Measure in neutral value so snow laid on purple soil carries no purple
    # color cast. Genuine substrate tint stays visible through lighter marks.
    luminance = np.array([.2126, .7152, .0722], dtype=np.float32)
    value = (base @ luminance) / np.maximum(before @ luminance, .026)
    value = np.clip(value, .34, 1.55)
    # Let the old texture supply value and small color variation wherever
    # the cover changes, with a bounded residue so it cannot tint fresh snow
    # green or carry a salt pan's cyan into the yellow grass.
    delta = np.abs(cover - old).sum(axis=2) * .5
    snow_change = np.abs(cover[:, :, 1] - old[:, :, 1])
    winter = np.maximum(0, cover[:, :, 1] - old[:, :, 1])
    after = after * value[:, :, None]
    after += (.24 * smooth(.16, .85, winter))[:, :, None] * np.array([.45, .47, .48], np.float32)
    residue = np.clip(base - before * value[:, :, None], -.12, .12)
    after += (.57 - .45 * snow_change)[:, :, None] * residue
    lift = np.clip(delta * (1.28 + .85 * snow_change), 0, 1) * (.73 + .27 * snow_change) * ink
    return np.clip(base + (after - base) * lift[:, :, None], 0, 1)


def grid_at(field, x, y):
    return cv2.remap(field, x, y, cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)


def render(land, lots, paint, cover):
    size = len(cover)
    height = land["height"].astype(np.float32) * .01
    slope = np.hypot(*np.gradient(height, 3.75))
    old = land["weights"].astype(np.float32)
    old /= old.sum(axis=2, keepdims=True)
    atlas_base = to_linear(land["color"][:, :, :3])
    core = (height >= 8) & (land["road"] >= 600) & (slope < .58)
    dyes = np.array([atlas_base[core & (old[:, :, k] > .98)].mean(axis=0) for k in range(len(REGIONS))])
    if not np.isfinite(dyes).all():
        raise ValueError("Every region needs base pigments.")
    # Runtime chart nodes lie on the archive vertices. The Unreal texture
    # samples pixel centers, half a pixel in from the same bounding box.
    axis = np.arange(1025, dtype=np.float32) * (size / 1024) - .5
    x, y = np.meshgrid(axis, axis)
    cover_at_nodes = grid_at(cover, x, y)
    chart_ink = ink_amount(height, slope, np.zeros_like(height))
    chart = corrected(atlas_base, old, blur(cover_at_nodes, 1.03), dyes, chart_ink)
    for index, (wx, wy) in enumerate(lots):
        cx, cy = np.rint((np.array([wx, wy]) + 192000) / 375).astype(int)
        if cover_at_nodes[cy, cx, index] < .97:
            raise ValueError(f"{REGIONS[index]} no longer covers its town center.")
    art = cv2.resize(paint, (size, size), interpolation=cv2.INTER_AREA) if size != len(paint) else paint.copy()
    axis = (np.arange(size, dtype=np.float32) + .5) / (size / 1024)
    for start in range(0, size, 128):
        stop = min(start + 128, size)
        x, y = np.meshgrid(axis, axis[start:stop])
        strip = art[start:stop]
        v = corrected(
            strip[:, :, :3].astype(np.float32) / 255, grid_at(old, x, y), cover[start:stop], dyes,
            ink_amount(grid_at(height, x, y), grid_at(slope, x, y), strip[:, :, 3] / 255),
        )
        strip[:, :, :3] = np.rint(v * 255).astype(np.uint8)
    return art, np.rint(to_srgb(chart) * 255).astype(np.uint8), cover_at_nodes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project", type=Path, default=ROOT)
    parser.add_argument("--art", type=Path)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--size", type=int, choices=(1024, 2048, 4096), default=4096)
    parser.add_argument("--publish", action="store_true")
    args = parser.parse_args()
    if not shutil.which("magick"):
        parser.error("ImageMagick 7 is required to rasterize the hand-drawn SVG.")
    root = args.project
    art = args.art or root / ISLANDS / "BiomeSeams.svg"
    out = args.out or root / "Saved/QA/Paint078"
    out.mkdir(parents=True, exist_ok=True)
    if args.publish and args.size != 4096:
        parser.error("--publish needs the full 4096-pixel palette.")
    raw, lots, land = unpack(root / ATLAS)
    cover = coverage(art, args.size)
    old_paint = np.asarray(Image.open(root / ISLANDS / "Palette.png").convert("RGBA"))
    paint, chart, cover_at_nodes = render(land, lots, old_paint, cover)
    archive_stamp = zlib.crc32(raw)
    header = struct.pack("<4sII", b"PNP1", archive_stamp, len(chart))
    palette_path = root / ISLANDS / "BiomePaint.png" if args.publish else out / "BiomePaint.png"
    atlas_path = root / ATLAS.parent / "LanternPaint.pni" if args.publish else out / "LanternPaint.pni"
    if args.publish and not np.array_equal(paint[:, :, 3], old_paint[:, :, 3]):
        raise ValueError("The new palette changed the road mask.")
    next_palette = palette_path.with_suffix(".png.tmp")
    next_atlas = atlas_path.with_suffix(".pni.tmp")
    Image.fromarray(paint).save(next_palette, format="PNG", compress_level=4)
    next_atlas.write_bytes(header + chart.tobytes())
    next_palette.replace(palette_path)
    next_atlas.replace(atlas_path)
    if not args.publish:
        Image.fromarray(chart).save(out / "ChartPaint.png")
        np.savez_compressed(out / "Coverage.npz", cover=cover_at_nodes.astype(np.float16))
    print(f"Lantern terrain {archive_stamp:08x}, palette {hashlib.sha256(palette_path.read_bytes()).hexdigest()[:12]}, "
          f"chart {hashlib.sha256(atlas_path.read_bytes()).hexdigest()[:12]}.")


if __name__ == "__main__":
    main()
