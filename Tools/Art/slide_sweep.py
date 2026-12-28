"""Measure free-arm contact on continuous downhill slides from -NightSlideSlope."""
from argparse import ArgumentParser
from collections import Counter
import csv
import json
import math
from pathlib import Path
import re
from statistics import mean

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'


def measure(rows):
    def vector(k):
        return [float(q[k]) for q in rows]
    def percent(k):
        return round(100*mean(float(q[k])/int(q['points']) for q in rows),3)
    guns=[q for q in rows if int(q['test'])<5]
    face=[float(q['gunFace']) for q in guns if q.get('gunFace')]
    return dict(
        frames=len(rows),
        meanLow=round(mean(vector('lowArms')),3),
        allLow=sum(q['lowArms']=='6' for q in rows),
        arms=dict(sorted(Counter(q['lowArms'] for q in rows).items())),
        meanNear5=percent('near5'),
        meanNear15=percent('near15'),
        minGap=min(vector('gap')),minGun=min(float(r['prop']) for r in guns),
        minFace=min(face) if face else None,gunFrames=len(guns),
        maxGunStep=max(float(q['local']) for q in guns),
        gunFramesOver10=sum(float(q['local'])>10 for q in guns),
        maxGap=max(vector('gap')),meanCore=round(mean(vector('core')),3),
        maxCore=max(vector('core')),maxBodyStep=max(vector('move')),
        maxLocalStep=max(vector('local')))


def check(tag):
    log=(SAVED/(tag+'.log')).read_text()
    grade=float(re.search(r' -NightSlideSlope=([.0-9]+)',log)[1])
    with (SAVED/(tag+'.csv')).open() as f:
        all_rows=list(csv.DictReader(f))
    assert 'Night check completed OK' in log and '-NightAllVertices' in log
    assert all(row['part']=='slide' and row['rig']=='radial' for row in all_rows)
    rate,=set(int(row['hz']) for row in all_rows)
    casts=sorted(set(row['skin'] for row in all_rows))
    assert len(casts)==6
    groups=Counter((row['skin'],int(row['test'])) for row in all_rows)
    assert len(groups)==36 and len(set(groups.values()))==1
    for name in casts:
        for w in range(6):
            sample=[r for r in all_rows if r['skin']==name and int(r['test'])==w]
            assert [int(r['frame']) for r in sample]==list(range(groups[name,w]))
            assert float(sample[0]['azimuth'])==0 and float(sample[-1]['azimuth'])==360
    rows=[row for row in all_rows if 1<float(row['age'])<4.35]
    return dict(source=tag,aim='-NightSlideAim' in log,hz=rate,grade=grade,degrees=round(math.degrees(math.atan(grade)),2),
                full=measure(all_rows),settled=measure(rows),
                actors={k:measure([q for q in rows if q['skin']==k]) for k in casts})


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('takes',nargs='+')
    parser.add_argument('--baseline')
    parser.add_argument('--out',type=Path)
    parser.add_argument('--bank',help='Reference take of the steepest turn before fitting the stock')
    parser.add_argument('--aim-reference',help='Identical moving aim trial before the crown and free-arm correction')
    args=parser.parse_args()
    runs=[check(k) for k in args.takes]
    earlier=check(args.baseline) if args.baseline else None
    if earlier:
        record=runs[0]
        for k in ['grade','hz']:
            assert earlier[k]==record[k]
        assert earlier['settled']['frames']==record['settled']['frames']
        assert list(earlier['actors'])==list(record['actors'])
    report=dict(
        protocol='Six radial performers with six held tools each, on an inclined plane. The slope rotates 360 degrees relative to the character through a four-second slide hold. This isolates the animation, independent of movement and braking.',
        units='Distances in centimetres. Step maxima are per rendered frame. Grade is rise over run.',
        settled='Frames between 1.00 and 4.35 seconds. The full trace includes entry and recovery.',
        meanLow='Mean count of the six free arms with a dominant-weight vertex within 15 cm of the plane. Proximity measures support, not weight or force.',
        allLow='Frames in which all six free arms pass the proximity check.',
        meanNear15='Mean percentage of body vertices at most 15 cm from the plane. Near5 uses 5 cm.',
        minGap='Minimum clearance of any sampled body vertex from the support plane.',
        minGun='Minimum clearance of the five guns. The melee trial has no gun.',
        maxLocalStep='Largest displacement of a joint after subtracting body translation.',
        minFace='Smallest gap between the sampled head and conservative boxes around barrel, stock, optic and receiver. Guns only.',
        maxGunStep='Max local joint displacement across all joints during the five firearm trials, in cm per frame.',
        aim='With aim enabled the camera tracks a moving target through a pitch range of 84 degrees and a yaw range of 66 degrees.',
        earlier=earlier,bank=check(args.bank) if args.bank else None,runs=runs)
    if args.aim_reference:
        ref=report['aimReference']=check(args.aim_reference)
        assert ref['aim']
        match,=[r for r in runs if r['aim'] and r['grade']==ref['grade'] and r['hz']==ref['hz']]
        assert set(match['actors'])==set(ref['actors'])
        assert match['settled']['frames']==ref['settled']['frames']
        assert match['settled']['allLow']>ref['settled']['allLow']
        assert match['settled']['maxGunStep']<=ref['settled']['maxGunStep']+.01
    if args.bank:
        ref=report['bank']
        match,=[r for r in runs if r['hz']==ref['hz'] and r['grade']==ref['grade'] and r['aim']==ref['aim']]
        assert match['settled']['maxGunStep']<ref['settled']['maxGunStep']
    for run in ([earlier] if earlier else [])+runs:
        print(run['source'],run['hz'],run['degrees'],run['settled'])
    for run in runs:
        held=run['settled']
        assert held['allLow']==held['frames'],run['source']
        if held['minFace'] is not None:assert held['minFace']>0,run['source']
        assert run['full']['minGap']>=.94 and run['full']['minGun']>=2.49,run['source']
    if args.out:
        args.out.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
