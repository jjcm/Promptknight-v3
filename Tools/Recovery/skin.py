"""Small read-only bridge from finished PromptKnight skins to motion backfill.

Uses the exact skeleton, influence weights, clip times and pose samples that the
client consumes. No prompt, reference image or retired source folder is needed.
"""
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
import argparse
import hashlib
import json
import math
import re
import struct
import zlib


@dataclass(frozen=True)
class Take:
    frames: int
    duration: float
    stride: float
    loop: bool
    payload: memoryview


class Skin:
    def __init__(self, file):
        with Path(file).open("rb") as stream:
            packed = stream.read((40 << 20) + 1)
        if not 16 <= len(packed) <= 40 << 20:
            raise ValueError("Unexpected skin size")
        slots = {b"PNS4": 0, b"PNS5": 4, b"PNS6": 8, b"PNS7": 10}.get(packed[:4])
        size = struct.unpack_from("<I", packed, 4)[0]
        if slots is None or not 64 <= size <= 80 << 20:
            raise ValueError("Unsupported skin header")
        self.digest = hashlib.sha256(packed).hexdigest()
        z = zlib.decompressobj()
        raw = memoryview(z.decompress(packed[8:], size + 1))
        if len(raw) != size or not z.eof or z.unused_data:
            raise ValueError("Incomplete skin data")
        cursor = 0

        def take(n):
            nonlocal cursor
            if not 0 <= n <= len(raw) - cursor:
                raise ValueError("Truncated skin section")
            cursor += n
            return raw[cursor-n:cursor]

        def unpack(fmt):
            fmt = "<" + fmt
            return struct.unpack(fmt, take(struct.calcsize(fmt)))

        def integer(hi, lo=0):
            number, = unpack("i")
            if not lo <= number <= hi:
                raise ValueError("Unexpected skin count")
            return number

        def string():
            return take(integer(256, 1)).tobytes().decode("utf8")

        self.key, _, self.kind, _ = (string() for i in range(4))
        if not re.fullmatch(r"[a-z0-9_]{1,56}", self.key):
            raise ValueError("Bad skin key")
        self.size = unpack("fff")
        if self.kind not in {"biped", "quadruped", "radial", "ray", "crawler", "hover", "serpent"}:
            raise ValueError("Unknown skeleton family")
        if not all(0 < value <= 650 for value in self.size):
            raise ValueError("Bad skin dimensions")
        bones = integer(128, 2)
        self.names, self.parents, self.rest = [], [], []
        for i in range(bones):
            self.names.append(string())
            self.parents.append(integer(i - 1, 0 if i else -1))
            self.rest.append(unpack("fff"))
        if len({n.casefold() for n in self.names}) != bones or not all(math.isfinite(v) for p in self.rest for v in p):
            raise ValueError("Bad bind pose")
        if self.names[0] != "pelvis" or "head" not in self.names:
            raise ValueError("Missing root or head")
        head = self.names.index("head")
        facial = {"mandible", "brow0", "brow1", "upperLip", "tongue", "cheekR", "cheekL"}
        body = bones
        while body > head + 1 and self.names[body-1] in facial and self.parents[body-1] == head:
            body -= 1
        self.body_bones = body
        if ((self.kind == "hover" and body != 14) or
                (self.kind == "serpent" and body != 20) or
                (self.kind == "crawler") != (slots >= 8) or
                (slots == 8 and body not in (22, 28, 34)) or
                (slots == 10 and body not in (34, 40))):
            raise ValueError("Unexpected body layout")
        vertices, indices = integer(260000, 3), integer(900000, 3)
        if indices % 3:
            raise ValueError("Incomplete triangle")
        self.surface = take(vertices * 56)
        self.faces = take(indices * 4)
        for i in range(2):
            take(integer(44 << 20))  # Skip the colour and material maps.
        if slots:
            if slots > 4:
                take(4)
            take(8)
            for _ in range(integer(slots)):
                integer(bones - 1)
                take(integer(4096) * 12)
        self.tracks = {}
        left = 25000
        for _ in range(integer(180, 1)):
            name = string()
            count = integer(min(1200, left), 1)
            left -= count
            length, stride, weapon, loop = unpack("ffii")
            if (not .015 <= length <= 60 or name in self.tracks or not 0 <= stride <= 1600
                    or not -1 <= weapon < 5):
                raise ValueError("Invalid motion descriptor")
            take(slots * 8)
            self.tracks[name] = Take(count, length, stride, bool(loop), take(count * (36 + 8 * bones)))

    def missing(self):
        clip = self.tracks.get("down")
        if not clip or clip.frames < 2 or not .015 <= clip.duration <= 60 or clip.loop:
            return True
        # A track label alone misses frozen placeholder poses. Rotation q
        # and -q are identical. A blink or hidden prop cannot knock a body down.
        n = len(self.names)
        size = 36 + 8 * n
        if len(clip.payload) != size * clip.frames:
            return True
        for i in range(clip.frames):
            offset = i * size
            root = struct.unpack_from("<3f", clip.payload, offset)
            prop = struct.unpack_from("<3f", clip.payload, offset + 12 + 8 * n)
            scale, = struct.unpack_from("<f", clip.payload, offset + size - 4)
            if not all(abs(v) <= 550 for v in (*root, *prop)) or not .02 <= scale <= 4:
                return True
            pose = []
            for joint in range(n + 1):
                start = offset + 12 + 8 * joint + (12 if joint == n else 0)
                q = struct.unpack_from("<4h", clip.payload, start)
                if abs(sum(v*v for v in q) / 32767**2 - 1.) > .003:
                    return True
                if joint < self.body_bones:
                    pose.append(q)
            if not i:
                origin, rest = root, pose
                moving = False
            elif not moving:
                moving = math.dist(root, origin) > .05 or any(
                    min(sum((a-b)**2 for a, b in zip(q, r)),
                        sum((a+b)**2 for a, b in zip(q, r))) > 32**2 for q, r in zip(pose, rest))
        return not moving


def survey(paths, expected=None):
    if expected is not None and (not isinstance(expected, list) or not expected
            or not all(isinstance(h, str) and re.fullmatch("[a-f0-9]{64}", h) for h in expected)
            or len(set(expected)) != len(expected)):
        raise ValueError("Expected a nonempty list of distinct SHA-256 digests")
    summary, counts = Counter(), Counter()
    seen = set()
    for path in paths:
        skin = Skin(path)
        if skin.digest in seen:
            continue
        seen.add(skin.digest)
        summary[(skin.kind, len(skin.tracks), skin.missing())] += 1
        counts.update(skin.tracks.keys())
    if not seen:
        raise ValueError("No skin exports to check")
    if expected is not None and set(expected) != seen:
        raise ValueError(f"Export set changed ({len(set(expected)-seen)} missing, {len(seen-set(expected))} unexpected)")
    return summary, counts


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Count missing recovery tracks without exposing account data.")
    parser.add_argument("directory", type=Path)
    parser.add_argument("--manifest", type=Path, help="JSON array of all distinct published bundle SHA-256 digests")
    args = parser.parse_args()
    try:
        expected = json.loads(args.manifest.read_bytes()) if args.manifest else None
        if args.manifest and expected is None:
            raise ValueError("Manifest must be an array")
        summary, counts = survey(sorted(args.directory.glob("*.pns")), expected)
    except (ValueError, OSError, zlib.error) as error:
        parser.error(str(error))
    print("family,tracks,needs_recovery,skins")
    for key, total in sorted(summary.items()):
        print(*key, total, sep=",")
    print("All", sum(summary.values()), "Missing", sum(v for k, v in summary.items() if k[-1]))
