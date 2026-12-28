"""Audit the timed wall strikes inside the game's 204 cm melee cast.

For each surface, reconstruct the point on the aim ray independently of
the animator, then compare the hammer's support plane and tangential offset.
Keep out-of-range stress tests separate from actual damage directions.
"""
import argparse
import csv
import gzip
import io
import itertools
import json
import math
import re
import numpy as np
from roster import expected_cast
from deck_contacts import ROOT,SAVED,REPORT,FREQUENCIES,require,fingerprint,mallet_digest

BEARINGS=(-58,-34,-15,0,15,34,58)
DEPTHS=(25,30,35,38,44,52,58,65,90,110,132,155,180,201)
PITCHES=(-31,0,24)
WARDROBE=ROOT/'Content/Wardrobe'


def geometry(depth,bearing,elevation):
    c,s=math.cos(math.radians(bearing)),math.sin(math.radians(bearing))
    x=depth/c
    dz=x*math.tan(math.radians(elevation))
    reach=math.hypot(x,dz)
    return x,dz+136,c,s,reach


def reachable(d,b,e):
    if d>132 and b:return False
    _,z,_,_,dist=geometry(d,b,e)
    return z>=0 and dist<=204.


def cases(cast):
    angles=[(d,b,e) for d,b,e in itertools.product(DEPTHS,BEARINGS,PITCHES) if reachable(d,b,e)]
    for actor,hz,stroke,(depth,b,e) in itertools.product(cast,FREQUENCIES,(0,1),angles):
        yield actor,hz,stroke,depth,b,e


def ingest(tags,publish):
    cases_seen={}
    sources={}
    extra=free=0
    for tag in tags:
        require(re.fullmatch('[a-z][a-z0-9_-]+',tag),'Invalid take name')
        path=SAVED/(tag+'.csv')
        with path.with_suffix('.log').open(errors='replace') as log:
            cmd=next((line for line in log if 'commandline=' in line.lower()),'')
        for flag in ('-NightHammers','-NightAngles'):
            require(flag in cmd,(tag,flag))
        for flag in ('-NightFloorBlows','-NightPlainGrip','-NightRamp'):
            require(flag not in cmd,(tag,flag))
        if publish:require('-NightSweepHz' in cmd,(tag,'Frame rate sweep'))
        pitch=re.search(r'-NightElevation=(-?\d+)(?=\s|")',cmd)
        el=int(pitch[1]) if pitch else 0
        require(el in PITCHES,(tag,el))
        sources[tag]=dict(elevation=el,sha256=fingerprint(path))
        with path.open() as csvfile:
            for r in csv.DictReader(csvfile):
                hz,stroke,d,b=(int(r[k]) for k in ['hz','stroke','depth','azimuth'])
                require(all(math.isfinite(float(v)) for k,v in r.items() if k not in ['skin','joint_peak_name']),tag)
                if not d:
                    free+=1
                    continue
                if not reachable(d,b,el):
                    extra+=1
                    continue
                key=(r['skin'],hz,stroke,d,b,el)
                require(key not in cases_seen,('Duplicate strike',key))
                x,z,c,s,dist=geometry(d,b,el)
                across=(float(r['center_x'])-x)*(-s)+float(r['center_y'])*c
                height=float(r['center_z'])-z
                # Positions are logged to millimetre or finer precision.
                require(abs(math.hypot(across,height)-float(r['projected_cm']))<.024,('Aim point mismatch',key))
                cases_seen[key]=dict(elevation=el,cast_cm=round(dist,4),horizontal_cm=round(across,4),
                    vertical_cm=round(height,4),**r)
    return cases_seen,sources,free,extra


def describe(rows):
    def a(k):
        return np.fromiter((float(r[k]) for r in rows),float)
    def span(values):
        return np.percentile(values,[0,50,95,99,100]).round(4).tolist()
    misses=np.abs(a('gap_at_hit'))
    through=np.maximum(0,-a('closest_cm'))
    floor=np.maximum(0,-a('floor_gap'))
    slip=a('retarget_slip_cm')
    grip=slip>.01
    peak=a('joint_peak')*a('hz')/60
    step=a('step_max_cm')*a('hz')/60
    return dict(samples=len(rows),misses_over_5mm=int((misses>.5).sum()),through_over_5mm=int((through>.5).sum()),
        below_over_5mm=int((floor>.5).sum()),grip_over_0_1mm=int(grip.sum()),gap_cm=span(misses),
        through_cm=span(through),below_cm=span(floor),relative_grip_cm=span(slip),
        offset_cm=span(a('projected_cm')),horizontal_cm=span(abs(a('horizontal_cm'))),
        vertical_cm=span(abs(a('vertical_cm'))),recovery_cm=span(a('late_cm')),
        joint_degrees=span(a('joint_peak')),joint_per_60hz_frame=span(peak),tip_per_60hz_frame_cm=span(step),
        arc_cm=span(a('arc_cm')),joint_over_60=int((peak>60).sum()),tip_over_80=int((step>80).sum()))


def build(tags,publish):
    receipts={p.stem:json.loads(p.read_text()) for p in sorted((REPORT/'Mallet').glob('*.json'))}
    actors={k:v['rig'] for k,v in receipts.items()}
    data,sources,free,extra=ingest(tags,publish)
    allow=set(cases(actors))
    require(data and set(data)<=allow,('Invalid sample',next(iter(set(data)-allow),None)))
    rows=[data[k] for k in sorted(data)]
    out=dict(totals=describe(rows),sources=sources,percentiles=[0,50,95,99,100],
        air_excluded=free,beyond_reach_excluded=extra,
        measurements=dict(contact='First sampled frame at or past phase 26/60. Measured to the support plane of the hammer head.',
            through='Peak penetration from phase 0.2 through 0.8. Recovery minimum starts at phase 0.62.',
            offset='Distance along the wall from the requested aim point to the projected hammer center.',
            grip='Maximum displacement of the contact points relative to the moving handle after correction.',
            motion='Peak turn and tip travel are normalized to one sixtieth of a second. These are diagnostics.'))
    for name,values in (('rigs',lambda r:actors[r['skin']]),('rates',lambda r:r['hz']),('pitches',lambda r:r['elevation']),
                       ('bearings',lambda r:r['azimuth']),('depths',lambda r:r['depth']),('skins',lambda r:r['skin'])):
        groups={}
        for r in rows:groups.setdefault(values(r),[]).append(r)
        out[name]={k:describe(v) for k,v in groups.items()}
    for k,result in [*out['pitches'].items(),('total',out['totals'])]:
        print(k,result['samples'],'miss/through/floor/grip',*(result[n] for n in ('misses_over_5mm','through_over_5mm',
            'below_over_5mm','grip_over_0_1mm')),'offset',result['offset_cm'],'turn',result['joint_per_60hz_frame'][-1],
            'step',result['tip_per_60hz_frame_cm'][-1])
    if publish:
        require(set(actors)==expected_cast() and len(set(actors.values()))==7 and set(data)==allow,('Incomplete grid',len(data),len(allow)))
        for metric in ('misses_over_5mm','through_over_5mm','below_over_5mm','grip_over_0_1mm'):
            require(out['totals'][metric]==0,('Failed',metric,out['totals'][metric]))
        out['bundles']={k:fingerprint(WARDROBE/(k+'.pns')) for k in actors}
        out['mallets']={k:mallet_digest(WARDROBE,k,receipts[k]) for k in actors}
        out['templates']={k:fingerprint(WARDROBE/'Hands'/(k+'.pnh')) for k in actors if (WARDROBE/'Hands'/(k+'.pnh')).is_file()}
        buf=io.StringIO()
        writer=csv.DictWriter(buf,fieldnames=list(rows[0].keys()),lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)
        archive=REPORT/'WallContacts.csv.gz'
        archive.write_bytes(gzip.compress(buf.getvalue().encode(),mtime=0))
        out['archive_sha256']=fingerprint(archive)
        (REPORT/'WallContacts.json').write_text(json.dumps(out,indent=2)+'\n')
    return out


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tags',nargs='+')
    parser.add_argument('--publish',action='store_true')
    a=parser.parse_args()
    build(a.tags,a.publish)
