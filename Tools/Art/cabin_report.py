"""Summarise the UE rider trace and require a clean repeat for publication."""
from pathlib import Path
import csv
import json
from collections import defaultdict

ROOT=Path(__file__).resolve().parents[2]
ART=ROOT/'Proof/Validation/Island'
SAVED=ROOT/'Saved'
QA=SAVED/'QA'

def read(tag):
    return json.loads((QA/(tag+'.json')).read_text())

def compact(tag,n):
    record=read(tag)
    assert record['poses']==list(range(n)) and record['hz']==30
    assert len(record['skins'])==39
    assert record['placements']==10647 and record['framePairTests']==10647*n
    assert record['maxReconstructionErrorCm']<.002
    record['poses']=n
    for row in record['rows'].values():
        assert len(row.pop('pairs'))==row['placementsOverTolerance']
        if not row['maxCm']:row.pop('worst')
    return record

def publish(key='321i',garage='321z'):
    original=compact('complete320',52)
    corrected=compact('complete'+key,52)
    circuit=compact('steercircuit'+key,409)
    independent=read('skew'+key)
    assert original['placementsOverTolerance']==3483
    assert original['skins']==corrected['skins']==circuit['skins']==independent['skins']
    assert corrected['maxCm']==circuit['maxCm']==independent['maxCm']==0
    assert independent['framePairTests']==409**2*10647
    regression=read('initialskew321c')
    assert regression['placementsWithCuts']==2 and regression['phasePairsWithCuts']==284
    grips=defaultdict(list)
    with (SAVED/f'seat{key}d.csv').open() as f:
        for row in csv.DictReader(f):
            pair=(float(row['zoneL']),float(row['zoneR']))
            assert pair in {(0.,0.),(-1.,-1.)}
            grips[row['skin']].append(pair[0])
    assert sorted(grips)==circuit['skins']
    assert all(len(values)==409 and len(set(values))==1 for values in grips.values())
    excluded=sorted(name for name,v in grips.items() if v[0]<0.)
    assert len(excluded)==9
    assigned=[name for name in sorted(grips) if name not in excluded]
    arms=defaultdict(list)
    with (SAVED/f'seat{key}d-grippers.csv').open() as f:
        for row in csv.DictReader(f):
            assert float(row['weight'])==1.
            arms[row['skin']].append(row)
    assert sorted(arms)==excluded
    assert all([(int(r['frame']),int(r['hand'])) for r in rows]==[(i//2,i%2) for i in range(818)] for rows in arms.values())
    clamp=max(float(row['contact']) for arm in arms.values() for row in arm)
    mount=max(float(row['anchor']) for arm in arms.values() for row in arm)
    assert max(clamp,mount)<.001
    before=read('sole321e')
    paws=read('sole'+key)
    assert sorted(paws['skins'])==sorted(before['skins']) and len(paws['skins'])==6
    for entry in paws['skins'].values():
        for paw in entry.values():
            assert paw['frames']==409 and paw['floatFrames']==paw['sunkenFrames']==0
            assert -.43<paw['min']<=paw['max']<-.37
    checks={}
    for name,pattern in [('garage','Garage checks 812 cases, 0 failed.'),('wallcrash','Impact course 194 walls, 48 breaches, 1 masonry stops after timber, 12 glancing checks, 0 failures, 1 stair stops'),('bays','Night parking survey 1024 real starts across 16 rounds, 0 failed.'),('banked','Parked exits 1156, 0 faults. 0 stuck, 0 blocked, 0 no return, 0 sliding.')]:
        s=(SAVED/(name+garage+'.log')).read_text()
        assert 'Night check completed OK' in s and pattern in s
        checks[name]=pattern
    out=dict(metric='Intersections of different occupants in all seven seat pairs on the Tide Runner and Reef Rover. Ordered pairs include duplicates. A crossing is the length in centimetres where one triangulated skin cuts through the other. A single tangent point does not count. The before count uses a threshold of 0.05 cm. No positive crossing was measured on the final traces.',
             scope='Recorded poses at 30 Hz. The longer circuit contains six steering cycles with acceleration and deceleration over 13.6 seconds. Both the synchronized and independent tests use these samples. This does not check every continuous pose, the body of the car, weapons, steering wheels or upholstery.',
             original=original,fold=corrected,circuit=circuit,
             independent=dict(method='Swept triangle bounds rule out disjoint regions. For remaining regions test all 409 by 409 frame combinations on original triangles. The Runner and Rover share an identical front seat spacing so one result covers both.',
                              firstPass='The wings of two Tango dragons crossed at 142 frame pairs on each of the two front benches. These crossings were absent with synchronized start times.',
                              **independent),
             wheel=dict(method='Zone test at the actual leather grips. A hand, paw, pincer or tentacle touching the grip can be offset at the joint. A zero gap alone does not measure finger pressure.',
                        anatomical=assigned,anatomicalDriverFrames=sum(len(grips[k]) for k in assigned),maxZoneGapCm=0,
                        assisted=excluded,assistedDriverFrames=409*len(excluded),clampSamples=sum(len(v)for v in arms.values()),
                        hardwareTest='Pair of retractable arms fitted to the animated skin. Measure each mount against the deformed surface and the centers of the clamp bands against the three leather sections.',
                        clampErrorCm=clamp,mountErrorCm=mount),
             rearPaws=dict(method='Lowest visible paw vertices relative to an upper envelope of the seat cushion sampled every 1.25 mm. Negative gaps describe compression. The target is 4 mm. The earlier pass already included the longer seat runners.',
                           prior=before,fitted=paws),driving=checks)
    links=read('hardware321k')
    assert links['bodyTrace']=='seat'+key and links['contactSamples']==22086
    assert links['armToBody']==9828 and links['armToArm']==2268
    assert all(sorted(keys)==excluded for keys in links['contact'].values())
    assert links['maxAnchorErrorCm']<.001 and links['maxContactErrorCm']<.001
    out['hardware']=links
    for file,data in [('Independent321.json',independent),('Clamps321.json',links),('Cabin321.json',out)]:
        (ART/file).write_text(json.dumps(data,indent=2)+'\n')
    print('Passenger clearance, grip zones, rear paws and driving checks passed.')

if __name__=='__main__':
    publish()
