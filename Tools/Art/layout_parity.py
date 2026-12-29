"""Compare -NightLandscape solids from two or more packaged clients.

Run with mac=path/to/mac-solids.csv linux=... windows=... and --out FILE.
The order, collision transforms, support dependencies, room floors and terrain
checksums are part of the multiplayer contract. Retain the strict comparison
and separately count equivalent (q and -q) rotations and one last-place
rounding difference in a printed box or panel center. Never round IDs,
extents, strengths, dependency checksums, tile checksums or other metadata.
"""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import re


HEADER = "kind,index,panel,x,y,z,ax,ay,az,bx,by,bz,w".split(",")
KINDS = ("lot", "block", "panel", "door", "cache", "room", "walk", "tile")


def read(stream):
    rows = {k: [] for k in KINDS}
    data = csv.reader(stream)
    if next(data, []) != HEADER:
        raise ValueError("Unexpected solids header")
    for n, row in enumerate(data, 2):
        if len(row) != len(HEADER) or row[0] not in rows:
            raise ValueError(f"Invalid row {n}")
        kind, number, panel, *values = row
        v = tuple(map(float, values))
        if int(number) != len(rows[kind]) or not all(map(math.isfinite, v)):
            raise ValueError(f"Missing, duplicated or malformed record at row {n}")
        rows[kind].append((int(panel), *v))
    if not all(rows.values()) or len(rows["tile"]) != 64:
        raise ValueError("Incomplete island")
    for k in ("room", "block"):
        if any(not -1 <= r[0] < len(rows["panel"]) for r in rows[k]):
            raise ValueError(f"{k} references an unknown panel")
    return rows


def compare(ref, other):
    issues = {}
    for k, a in ref.items():
        b = other[k]
        changed = [i for i, (left, right) in enumerate(zip(a, b)) if left != right]
        unmatched = abs(len(a) - len(b))
        if changed or unmatched:
            issues[k] = dict(changed=len(changed), unmatched=unmatched,
                             first=changed[0] if changed else min(len(a), len(b)))
    return issues


def geometry(ref, other):
    """Distinguish representation from gameplay differences in the strict audit."""
    issues = {}
    sign_flips = []
    rounded = {}
    for kind, rows in ref.items():
        right = other[kind]
        changed = []
        for n, (a, b) in enumerate(zip(rows, right)):
            if a == b:
                continue
            if kind in {"block", "room"} and a[-4:] != b[-4:] and a[-4:] == tuple(-v for v in b[-4:]):
                sign_flips.append([kind, n])
                b = b[:-4] + a[-4:]
            if a == b:
                continue
            if (kind in {"block", "panel"} and a[0] == b[0] and a[4:] == b[4:]
                    and math.dist(a[1:4], b[1:4]) <= 0.001000001):
                rounded.setdefault(kind, []).append(n)
                continue
            changed.append(n)
        unmatched = abs(len(rows) - len(right))
        if unmatched or changed:
            issues[kind] = dict(changed=len(changed), unmatched=unmatched,
                                first=changed[0] if changed else min(len(rows), len(right)))
    return dict(gameplay_differences=issues, opposite_quaternion_sign=sign_flips,
                one_printed_unit_cm=0.001, rounded_centers=rounded)


def summary(tables):
    info = {}
    reference = None
    for name, path in tables:
        if not re.fullmatch(r"[a-zA-Z0-9_-]+", name) or name in info:
            raise ValueError("Expected distinct platform names")
        with path.open(encoding="utf-8-sig", newline="") as stream:
            current = read(stream)
        if reference is None:
            reference = current
        info[name] = dict(sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                          counts={k: len(rows) for k, rows in current.items()},
                          differences=compare(reference, current), **geometry(reference, current))
    if len(info) < 2:
        raise ValueError("At least two islands are needed")
    return dict(reference=next(iter(info)), clients=info,
                exact=all(not d["differences"] for d in info.values()),
                passed=all(not d["gameplay_differences"] for d in info.values()))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("manifests", nargs="+", metavar="platform=path")
    cli.add_argument("--out", type=Path)
    opts = cli.parse_args()
    pairs = [(label, Path(path)) for label, path in (spec.split("=", 1) for spec in opts.manifests)]
    result = summary(pairs)
    report = json.dumps(result, indent=2)
    print(report)
    if opts.out:
        opts.out.write_text(report + "\n")
    raise SystemExit(0 if result["passed"] else 1)
