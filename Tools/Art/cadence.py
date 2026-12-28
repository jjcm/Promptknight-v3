"""Summarize per-chain motion of real Unreal gameplay poses in animation trials."""
from collections import defaultdict
import argparse
import csv
import json
import math

import numpy as np

from measure import ROOT, REPORTS, digest
from matrix import PROFILES, ARMS


def ingest(tags):
    result = defaultdict(list)
    seen = set()
    for tag in tags:
        table = ROOT/"Saved"/(tag+"-cadence.csv")
        with table.open() as stream:
            for row in csv.DictReader(stream):
                hz, profile, gun, frames = map(int, (row["hz"],row["profile"],row["gun"],row["frames"]))
                region, metric = row["region"], row["metric"]
                skin = row["skin"]
                identity = (skin,profile,gun,hz,region,metric)
                if identity in seen:
                    raise ValueError(f"Duplicate trial {identity}")
                seen.add(identity)
                for k in ("p95","p99","peak","seconds"):
                    row[k] = float(row[k])
                    assert math.isfinite(row[k])
                assert 0 <= row["p95"] <= row["p99"] <= row["peak"]
                assert 0 <= row["seconds"] < 12 and 24<=hz<=144
                assert frames == hz*12-1-int(metric.endswith("2"))
                result[(skin,region,metric)].append(dict(row,profile=profile,gun=gun,hz=hz,frames=frames))
    if not result:
        raise ValueError("No joint records")
    return result


def summarize(rows):
    worst = max(rows, key=lambda row:row["peak"])
    return dict(peak=worst["peak"], at=worst["seconds"], joint=worst["joint"],
                gun=ARMS[worst["gun"]], rate=worst["hz"], action=PROFILES[worst["profile"]],
                typical_p95=round(float(np.median([row["p95"] for row in rows])),5),
                typical_p99=round(float(np.median([row["p99"] for row in rows])),5),
                typical_peak=round(float(np.median([row["peak"] for row in rows])),5))


def publish(data):
    catalog={p.stem:digest(p) for p in (ROOT/"Content/Wardrobe").glob("*.pns")}
    assert set(catalog) == {k[0] for k in data}
    expected={(gun,profile,hz) for gun in range(5) for profile in range(8) for hz in (24,30,45,60,90,120)}
    report = dict(method="On each tick take the largest joint step in each body region. "
                  "Use the shortest angular displacement in actor space, including parent transforms. "
                  "Record its direction when measuring the change from the preceding step. "
                  "Reported typical values are medians across trials. "
                  "Steps and their differences are normalized to 1/60 second and its square. "
                  "Measurements exclude world locomotion and camera motion.",
                  units={"deg":"degrees per step","deg2":"change in angular step, degrees",
                         "cm":"centimetres per step","cm2":"change in linear step, centimetres"},
                  trials=len(expected)*len(catalog),
                  frames=sum(hz*12 for gun,profile,hz in expected)*len(catalog),cast={})
    for key,sha in catalog.items():
        regions = defaultdict(dict)
        for (actor,region,metric),rows in data.items():
            if actor!=key:
                continue
            assert {(r["gun"],r["profile"],r["hz"]) for r in rows}==expected
            regions[region][metric]=summarize(rows)
        for values in regions.values():
            assert set(values)==set(report["units"])
        report["cast"][key]=dict(bundle=sha,regions=regions)
    target=REPORTS/"Cadence.json"
    target.write_text(json.dumps(report,indent=2,ensure_ascii=False)+"\n")
    print(target, report["frames"],"frames")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("tags",nargs="+")
    p.add_argument("--publish",action="store_true")
    args=p.parse_args()
    data=ingest(args.tags)
    combined=defaultdict(list)
    for (_,area,metric),rows in data.items():
        combined[(area,metric)].extend(rows)
    for (area,metric),rows in combined.items():
        stats=summarize(rows)
        who=max(rows,key=lambda r:r["peak"])["skin"]
        print(f"{area:>8} {metric:<4} {stats['typical_p95']:8.3f} {stats['typical_p99']:8.3f} "
              f"{stats['peak']:8.3f}  {who} {stats['joint']} {stats['at']:.3f}s  {stats['rate']} Hz")
    if args.publish:
        publish(data)
