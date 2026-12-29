"""Check actual host placement at the end of formation. Inputs stay local."""
import argparse
from collections import Counter
import csv
from hashlib import sha256
import json
import math
from pathlib import Path
import re

HEADER = "actor,index,x,y,z,pitch,yaw,roll,kind,variant,extra".split(",")


def parse(path, practice):
    with path.open() as f:
        rows = csv.reader(f)
        if next(rows, []) != HEADER:
            raise ValueError("Invalid formation header")
        counts = Counter()
        for row in rows:
            if (len(row) != len(HEADER) or row[0] not in {"start", "motor", "clinic", "chest", "event"}
                    or int(row[1]) != counts[row[0]] or not all(math.isfinite(float(x)) for x in row[2:8])):
                raise ValueError("Invalid formation row")
            for value in row[8:]:
                int(value)
            counts[row[0]] += 1
        if (counts["start"] != (1 if practice else 100) or (counts["clinic"] == 0) != practice
                or not all(counts[k] for k in ("motor", "chest", "event"))):
            raise ValueError("Incomplete formation")
    return dict(counts=counts, sha256=sha256(path.read_bytes()).hexdigest())


def compare(before, after):
    names = {p.name for p in before.glob("*.csv")}
    if not names or names != {p.name for p in after.glob("*.csv")} or before.samefile(after):
        raise ValueError("Need two independent, matching sets of CSV files")
    samples = []
    for name in sorted(names):
        match = re.fullmatch(r"([sp])([0-9]+)\.csv", name)
        if not match:
            raise ValueError("Use s<seed>.csv or p<seed>.csv")
        practice = match[1] == "p"
        a, b = before / name, after / name
        original = parse(a, practice)
        if a.samefile(b) or original != parse(b, practice) or a.read_bytes() != b.read_bytes():
            raise ValueError(f"Mismatch in {name}")
        samples.append(dict(seed=int(match[2]), practice=practice, **original))
    return dict(samples=samples, fields=HEADER, location_decimals=5, identical=True,
                total=sum(sum(t["counts"].values()) for t in samples))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("before", type=Path)
    cli.add_argument("after", type=Path)
    cli.add_argument("--out", type=Path, required=True)
    opts = cli.parse_args()
    result = compare(opts.before, opts.after)
    opts.out.write_text(json.dumps(result, indent=2) + "\n")
    print(len(result["samples"]), "pairs and", result["total"], "placements match")
