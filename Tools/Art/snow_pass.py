"""Shape a snow chute between the two spruce stands on the western horn.

Generate a candidate from a frozen pre-pass atlas. Heights are metres, with
world +Y along the image rows. Only the edited patch gets new elevation and
colour. Cover samples ground height on load. Keep its order and the identities
of every destructible tree and boulder intact.
"""

import hashlib
import json
import shutil
import struct
import zlib
from pathlib import Path

import numpy as np


def snow_pass(z, x, y):
    """Ease the reverse slope of the western horn. Units are metres."""
    from scipy.interpolate import PchipInterpolator

    def fade(t):
        a = np.clip(t, 0.0, 1.0)
        return a * a * (3.0 - 2.0 * a)

    # Follow the saddle from the pines. Leave the summit and steep drop
    # to the sea alone. Across the route, feather into the wind cut snow.
    cross = x + 1275.0 - 0.125 * (y - 840.0) - 0.91 * np.sin((y - 875.0) * 0.079)
    profile = PchipInterpolator(
        [834, 845, 858, 875, 891, 903, 914, 924, 936, 945],
        [53.2, 58.0, 64.25, 73.7, 83.0, 88.6, 91.65, 94.15, 97.3, 98.9],
    )
    crest = (
        profile(np.clip(y, 834.0, 945.0))
        - 0.012 * cross**2
        + 0.097 * np.sin(0.34 * cross + 0.117 * y)
    )
    blend = (
        fade((21.0 + 1.5 * np.sin(0.114 * y) - np.abs(cross)) / 15.0)
        * fade((y - 836.0) / 16.0)
        * fade((950.0 - y) / 15.0)
    )
    z += (crest - z) * blend


def smooth(t):
    u = np.clip(t, 0.0, 1.0)
    return u * u * (3.0 - 2.0 * u)


def chute(x, y):
    """Powder in the lee. The streaks follow deflected wind, not grid axes."""

    def field(x, y, seed):
        from scipy.ndimage import map_coordinates

        rng = np.random.default_rng(seed)
        data = rng.standard_normal((128, 128))
        return map_coordinates(data, [y, x], order=3, mode="grid-wrap")

    gust = field(x / 10.0, y / 18.0, 751)
    broken = field(x / 3.1, y / 7.0, 352)
    curl = field((x + 0.55 * gust) / 1.32, y / 3.66, 556)
    grain = field(x / 1.9, y / 1.35, 267)
    line = x + 1275.0 - 0.125 * (y - 840.0) + 1.22 * gust
    lee = x + 1272.0 - 0.097 * (y - 840.0) + 2.36 * np.sin(0.096 * y)
    flank = abs(line + 1.08 * broken + 0.4 * curl)
    zone = smooth((y - 839.0) / 23.0) * smooth((965.0 - y) / 28.0)
    soft = smooth((21.0 - abs(lee)) / 7.5)
    lobe = 2.2 * gust + 0.91 * broken + 0.93 * curl + 0.34 * grain
    apron = zone * smooth((15.6 - flank + lobe) / 10.8)
    stone = (
        soft
        * zone
        * smooth(
            (0.52 * gust + 0.29 * broken - 0.09 * grain + 0.26 * curl + 0.22) / 1.1
        )
    )
    mask = np.maximum(apron, 0.76 * stone)
    # Wide bands of blue shadow where the snow is compacted. A few higher
    # value brush marks continue over the edge of the drifts.
    bright = smooth(
        0.487
        + 0.16 * gust
        + 0.13 * broken
        + 0.079 * curl
        + 0.041 * grain
        - 0.072 * np.tanh(0.67 * line - 0.14 * (y - 890.0))
        + 0.066 * np.tanh((y - 895.0) / 22.0)
    )
    colour = np.array([0.132, 0.246, 0.471]) + bright[..., None] * np.array(
        [0.479, 0.465, 0.405]
    )
    wind = field((line - 0.16 * curl) / 1.51, (y + 0.36 * gust) / 11.0, 913)
    ripple = field((line - 0.35 * curl) / 5.3, (y + 0.81 * gust) / 1.8, 347)
    packed = smooth((wind + 0.42 * ripple + 0.23 * grain + 0.16 * broken - 0.2) / 2.1)
    colour *= 1.0 - packed[..., None] * np.array([0.39, 0.335, 0.221])
    return mask[..., None], colour


def powder(table, centred=True):
    size = table.shape[0]
    step = 3840.0 / (size if centred else size - 1)
    axis = np.arange(size) * step - 1920.0 + (0.5 * step if centred else 0.0)
    xs, ys = (
        slice(*np.searchsorted(axis, limits)) for limits in ((-1315, -1215), (834, 970))
    )
    x, y = np.meshgrid(axis[xs], axis[ys])
    mask, colour = chute(x, y)
    # Table for the map is in display space. World albedo is linear.
    if not centred:
        colour = np.power(colour, 1.0 / 2.4) * 1.055 - 0.055
    tile = table[ys, xs, :3]
    tile[:] = np.clip(np.rint(tile * (1.0 - mask) + mask * 255.0 * colour), 0.0, 255.0)


def verge(points):
    # Shift the one large stone pine away from the run-out, keeping its
    # original form and size and its place within the forest cell.
    x, y = points.T
    i = np.flatnonzero((np.abs(x + 1276.7) < 0.1) & (np.abs(y - 828.4) < 0.1))
    if len(i) == 1:
        target = np.array([-1265.7, 826.9])
        others = np.delete(points, i, axis=0)
        assert np.min(np.linalg.norm(others - target, axis=1)) > 9.0
        points[i] = target
    return len(i)


def stage(current, dest):
    """Copy and resurface a candidate without redistributing any flora."""
    import cv2

    dest.mkdir(exist_ok=True, parents=True)
    if dest.resolve() == current.resolve():
        raise ValueError("Choose a separate output directory")
    data = bytearray((current / "Lantern.pni").read_bytes())
    old = zlib.crc32(data)
    header, n, stride, count = struct.unpack_from("<4sIII", data)
    assert (header, n, stride) == (b"PNI2", 1025, 18)
    entries = np.frombuffer(
        data,
        offset=16 + 28 * count,
        dtype=[
            ("z", "<i2"),
            ("road", "<u2"),
            ("clear", "<i2"),
            ("w", "u1", 8),
            ("colour", "u1", 4),
        ],
    ).reshape(n, n)
    z = entries["z"] * 0.01
    y, x = np.indices(z.shape) * 3.75 - 1920.0
    snow_pass(z, x, y)
    diff = np.round(z * 100.0) - entries["z"]
    area = diff != 0
    assert area.sum() == 322 and -815 < diff.min() and diff.max() < 670
    assert entries["road"][area].min() > 17400 and entries["clear"][area].min() > 4100
    entries["z"][:] = np.round(z * 100.0)
    powder(entries["colour"], False)
    stamp = zlib.crc32(data)
    (dest / "Lantern.pni").write_bytes(data)
    print(
        "Edited",
        int(area.sum()),
        "vertices. Peak cut and fill in cm",
        diff.min(),
        diff.max(),
    )
    for file in ("Copse.pnf", "Briar.pnf"):
        rec = bytearray((current / file).read_bytes())
        checksum, n = struct.unpack_from("<II", rec, 4)
        assert checksum == old and len(rec) == 12 + 24 * n
        if file == "Copse.pnf":
            p = np.ndarray((n, 2), dtype="<f4", buffer=rec, offset=12, strides=(24, 4))
            xy = p.astype(float) * 0.01
            if verge(xy) != 1:
                raise ValueError("Expected the stone pine in the old approach")
            p[:] = xy * 100.0
        struct.pack_into("<I", rec, 4, stamp)
        (dest / file).write_bytes(rec)
    table = cv2.imread(str(current / "Palette.png"), cv2.IMREAD_UNCHANGED)
    assert table.shape == (4096, 4096, 4)
    powder(table[:, :, 2::-1])
    if not cv2.imwrite(str(dest / "Palette.png"), table):
        raise OSError("Unable to save the palette")
    for file in ("plots.json", "Camps.json", "Camps.csv"):
        if (current / file).is_file():
            shutil.copyfile(current / file, dest / file)

    def signature(folder):
        return {
            key: hashlib.sha256((folder / key).read_bytes()).hexdigest()
            for key in ("Lantern.pni", "Copse.pnf", "Briar.pnf", "Palette.png")
        }

    surface = {
        "vertices": int(area.sum()),
        "lowest_delta_cm": int(diff.min()),
        "highest_delta_cm": int(diff.max()),
        "closest_road_cm": int(entries["road"][area].min()),
        "nearest_lot_clearance_cm": int(entries["clear"][area].min()),
    }
    report = {
        "surface": surface,
        "trees_changed": 1,
        "source": signature(current),
        "target": signature(dest),
    }
    (dest / "SnowPass.json").write_text(json.dumps(report, indent=2) + "\n")
    return report


def publish(folder, report):
    root = Path(__file__).resolve().parents[2]
    files = {
        name: root
        / ("Art/Islands" if name == "Palette.png" else "Content/Archipelago")
        / name
        for name in report["source"]
    }
    for name, path in files.items():
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        if digest not in (report["source"][name], report["target"][name]):
            raise RuntimeError(f"Island changed after staging. Recheck {name}")
    for name, path in files.items():
        tmp = path.with_suffix(path.suffix + ".staged")
        shutil.copyfile(folder / name, tmp)
        tmp.replace(path)
    print("Source saved. Run bash Tools/ue.sh assets to import the palette.")


if __name__ == "__main__":
    from argparse import ArgumentParser

    parser = ArgumentParser(description=__doc__)
    parser.add_argument(
        "previous", type=Path, help="Source folder after camps and ground paint"
    )
    parser.add_argument("destination", type=Path)
    parser.add_argument("--publish", action="store_true")
    args = parser.parse_args()
    report = stage(args.previous, args.destination)
    if args.publish:
        publish(args.destination, report)
