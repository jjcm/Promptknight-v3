"""Inspect the two animated glider attachments and six lines per actor."""
import argparse
import csv
import json
import re
from collections import defaultdict
from measure import ROOT, REPORTS, digest

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('run')
p.add_argument('--publish',action='store_true')
args=p.parse_args()
path=ROOT/'Saved'/args.run
log=path.with_suffix('.log').read_text()
assert 'Night bridles passed' in log and 'Error:' not in log
markers=defaultdict(dict)
for skin,side,vertex,joint,x,y,z in re.findall(
        r'Wing pin (\w+) (\d) / (\d+) (\w+) ([\d.-]+) ([\d.-]+) ([\d.-]+) ok',log):
    markers[skin][int(side)]=dict(vertex=int(vertex),bone=joint,bind_cm=list(map(float,(x,y,z))))
actors=defaultdict(list)
with path.with_suffix('.csv').open() as f:
    for row in csv.DictReader(f):
        actors[row['skin']].append(row)
out=dict(actors={},subjects=len(actors),poses=0,paths=0,max_anchor_error_cm=0,min_fabric_clearance_cm=1e6,
         method=('96 Motion Lab samples and 96 game animation updates per skin, with changing air speed and roll. '
                 'Compare both four-weight anchor positions to a separate skin deformation. '
                 'Check every skinned vertex under the span against a lower envelope of the sailcloth. '
                 'Trace two short rods and six support lines against the posed triangles per sample. '
                 'The first 6 cm of each rod sit inside the intentionally embedded fastener. '
                 'The paths count covers centerlines before landing.'))
expected={(s,j,k,l) for s in (0,1) for j in range(96) for k in (0,1) for l in (-1,0,1,2)}
for key,items in actors.items():
    assert len(items)==len(expected)
    assert {tuple(int(row[k]) for k in ('view','pose','side','span')) for row in items}==expected
    assert markers[key].keys()=={0,1}
    assert all(int(q['line_hit'])==0 for q in items)
    gap=min(float(q['canopy_gap']) for q in items)
    offset=max(float(q['fastener_error']) for q in items)
    width=min(float(q['seat_separation']) for q in items)
    assert offset<.01 and width>5 and gap>=3
    block=dict(height_cm=float(items[0]['height']),pins=list(markers[key].values()),min_fabric_clearance_cm=gap,
               max_anchor_error_cm=offset,min_anchor_distance_cm=width,intersections=0)
    if args.publish:
        block['package_sha256']=digest(ROOT/'Content/Wardrobe'/(key+'.pns'))
    out['actors'][key]=block
    out['min_fabric_clearance_cm']=min(out['min_fabric_clearance_cm'],gap)
    out['max_anchor_error_cm']=max(out['max_anchor_error_cm'],offset)
    out['poses']+=192
    out['paths']+=len(items)
if 'Post probes ' in log:
    count=int(re.search(r'Post probes (\d+)',log).group(1))
    assert count==out['poses']*2*10 and 'Post clip ' not in log
    out.update(post_probes=count,post_radius_cm=2.78)
    out['method']+=' Follow both posts along ten points around the 2.78 cm outer radius beyond each embedded fastener.'
if 'Wind probes ' in log:
    count=int(re.search(r'Wind probes (\d+)',log).group(1))
    assert count==out['poses']*3*3*2*6*7 and 'Wind clip ' not in log
    out.update(bank_probes=count,bank_settings=9,release_stages=[0.,.36],line_radius_cm=1.02)
    out['method']+=' Probe each line along its center and six outer points in nine pitch and bank settings, at full spread and during canopy release.'
assert out['poses']>0 and f"Night bridles passed {out['poses']} poses" in log
print({k:v for k,v in out.items() if k not in ('actors','method')})
if args.publish:
    assert set(actors)=={p.stem for p in (ROOT/'Content/Wardrobe').glob('*.pns')}
    (REPORTS/'Gliders.json').write_text(json.dumps(out,indent=2)+'\n')
