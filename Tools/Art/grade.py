"""Compare planted paw and boot heights on the actual Lantern Shoals collision mesh."""

from measure import ROOT, REPORTS, digest, read
import json, argparse, re
import numpy as np
import csv


def analyze(run, publish=False):
    table = ROOT / "Saved" / (run + ".csv")
    log = (ROOT / "Saved" / (run + ".log")).read_text(errors="replace")
    lanes, meters, steep = map(
        int,
        re.search(
            "Night grade (\\d+) lanes, (\\d+) samples, (\\d+) on slopes above", log
        ).groups(),
    )
    groups = {}
    with table.open() as f:
        for row in csv.DictReader(f):
            groups.setdefault(row["key"], [[], [], []])[int(row["mode"])].append(
                [
                    float(row[k])
                    for k in [
                        "lane",
                        "sample",
                        "foot",
                        "delta",
                        "rate",
                        "incline",
                        "x",
                        "y",
                        "load",
                    ]
                ]
            )

    def metrics(d):
        high = d[np.argmax(abs(d[:, 3]))]
        v = abs(d[:, 3])
        w = d[d[:, 5] >= 17.0]
        return dict(
            count=len(d),
            median_cm=float(np.median(v)),
            mean_cm=float(np.mean(v)),
            p95_cm=float(np.percentile(v, 95)),
            p99_cm=float(np.percentile(v, 99)),
            p95_hill_cm=float(np.percentile(abs(w[:, 3]), 95)),
            under_one_cm=float(np.mean(v < 1.0)),
            worst_cm=float(np.max(v)),
            largest_turn_degrees=float(np.max(d[:, 4])),
            at=dict(
                lane=int(high[0]),
                sample=int(high[1]),
                foot=int(high[2]),
                signed_gap_cm=float(high[3]),
                angle=float(high[5]),
                xy_cm=high[6:8].tolist(),
            ),
        )

    out = []
    print("Island test", lanes, "lanes", meters, "samples", steep, "on hills")
    for key, items in groups.items():
        old, base, current = map(np.array, items)
        assert all(len(s) > 500 and np.isfinite(s).all() for s in (old, base, current))
        assert len(old) == len(base) and len(current) >= 0.96 * len(old)
        report = dict(
            key=key,
            capsule=metrics(old),
            center=metrics(base),
            per_sole=metrics(current),
        )
        m = report["per_sole"]
        print(
            key,
            len(current),
            "p95",
            *[round(report[k]["p95_cm"], 3) for k in ("capsule", "center", "per_sole")],
            "p99 %.2f max %.2f  <1cm %.2f%%  at %d:%d"
            % (
                m["p99_cm"],
                m["worst_cm"],
                100 * m["under_one_cm"],
                m["at"]["lane"],
                m["at"]["sample"],
            ),
        )
        if publish:
            report["skin_sha256"] = digest(ROOT / "Content/Wardrobe" / (key + ".pns"))
        out.append(report)
    if publish:
        doc = dict(
            fps=60,
            lanes=lanes,
            timesteps=meters,
            slope_timesteps=steep,
            method="Repeat each route over the island collision triangles. A capsule swept down sets the base with 2.15 cm clearance. Measure the world height error of the lowest point in the skinned sole support hull against the collision triangles when the leg carries at least 86% of its stance weight. Ignore the first 21 frames of each uninterrupted traversal. The three conditions share every input and differ in ground alignment.",
            input_sha256=digest(table),
            comparisons=out,
        )
        (REPORTS / "Footing.json").write_text(json.dumps(doc, indent=2) + "\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("run")
    p.add_argument("--publish", action="store_true")
    analyze(**vars(p.parse_args()))
