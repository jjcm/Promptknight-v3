"""Verify the actual shoulder camera against movable collision fixtures."""
import argparse
import csv
import json
from collections import Counter, defaultdict
from pathlib import Path

root=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("tag")
parser.add_argument("--publish",action="store_true")
args=parser.parse_args()
seen=defaultdict(set)
summary=defaultdict(Counter)
with (root/"Saved"/(args.tag+".csv")).open() as stream:
    for r in csv.DictReader(stream):
        scope=r['gun']=='4' and r['zoom']=='1'
        hit=r['hit']=='1'
        hidden=r['hidden']=='1'
        assert not hit or hidden
        assert r['blocked']=='0' and r['passed']=='1',r
        assert r['scene']!='open' or hidden==scope
        k=(r['scene'],r['gun'],r['zoom'],r['pitch'])
        assert k not in seen[r['skin']]
        seen[r['skin']].add(k)
        summary[r['scene']].update(dict(samples=1,scope=int(scope),masked=int(hidden and not scope),
                                        occluded=int(hit and not scope),exposed=int(hit and not hidden)))
assert seen and all(len(v)==450 for v in seen.values())
info=dict(method='The Unreal player camera is swept against collision boxes at nine placements. Five weapon classes, five inclinations and two aim states. Check that a clear view exists to the pivot and that the local renderer masks any intersecting skin. Masks do not change the authoritative shot target.',
          actors=list(seen),frames=sum(map(len,seen.values())),scenes=summary)
print(info["frames"],"views,",sum(v["occluded"] for v in summary.values()),"occlusions",summary['open'])
if args.publish:
    (root/"Proof/Validation/Occlusion.json").write_text(json.dumps(info,indent=2)+"\n")
