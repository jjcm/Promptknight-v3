"""Audit a four-second sustained skid on a tilted platform in Unreal.

Use the same quantized phase and braced portion of each captured take as a
live player. Rotate the facing direction 360 degrees while sliding downhill.
Positive clearance is above the plane, in cm. The five gun classes use
their support geometry. The hammer trial measures the skin only. Hovering
characters can stay above the ground by design. Surface tests use all
skinned vertices, including those between collision probes.
"""
from collections import defaultdict
from pathlib import Path
import argparse
import csv
import json
import math
import re

BASE=Path(__file__).resolve().parents[2]
SAVED=BASE/'Saved'
REPORT=BASE/'Proof'/'Validation'/'Island'/'SlideSurface.json'


def location(point,field='gap'):
    return dict(skin=point['skin'],weapon=int(point['test']),hz=int(point['hz']),
                second=float(point['age']),bearing=float(point['azimuth']),
                cm=float(point[field]),joint=point['bind'] or None)


def scan(tag):
    log=(SAVED/(tag+'.log')).read_text()
    assert 'Night check completed OK' in log and 'NightAllVertices' in log,tag
    grade=float(re.search(r'NightSlideSlope=([\d.]+)',log).group(1))
    counts=re.search(r'Night travel poses (\d+) frames across (\d+) performers, (\d+) surface samples, 0 invalid, 0 lack takes',log)
    assert counts,tag
    total,actors,points=map(int,counts.groups())
    groups=defaultdict(list)
    observed=0
    with (SAVED/(tag+'.csv')).open() as f:
        for r in csv.DictReader(f):
            assert r['part']=='slide' and float(r['prop'])>=-.002, (tag,r)
            observed+=int(r['points'])
            groups[(r['skin'],int(r['hz']),int(r['test']))].append(r)
    assert observed==points and sum(map(len,groups.values()))==total
    assert actors==len(set(i for i,h,w in groups))
    rates=sorted(set(h for i,h,w in groups))
    assert len(groups)==actors*len(rates)*6
    details=[]
    for (actor,hz,test),lines in groups.items():
        assert 0<=test<=5 and len(lines)==round(4.84*hz)+1
        assert [int(q['frame']) for q in lines]==list(range(len(lines)))
        assert float(lines[0]['azimuth'])==0 and float(lines[-1]['azimuth'])==360
        assert max(abs(float(q['bank'])) for q in lines)>.98*grade/math.hypot(1,grade)
        held=[q for q in lines if .9<=float(q['age'])<=4.4]
        phase=[float(q['phase']) for q in held]
        assert min(phase)>.47 and max(phase)<.65 and max(phase)-min(phase)>.1
        low=min(lines,key=lambda q:float(q['gap']))
        details.append(dict(**location(low),below=sum(float(q['gap'])<-.05 for q in lines),
                            buried=sum(int(q['inside'])for q in lines),
                            gunClearance=min(float(q['prop']) for q in lines) if test<5 else None,
                            maxBodyMotion=max(float(q['move'])for q in held)))
    result=dict(capture=tag,grade=grade,degrees=round(math.degrees(math.atan(grade)),2),
                frames=total,actors=actors,rates=rates,tests=len(groups),samples=points,
                framesBelowHalfMillimetre=sum(q['below']for q in details),
                pointsBelow15mm=sum(q['buried']for q in details),
                minSkin=min(q['cm'] for q in details),
                minGun=min(q['gunClearance']for q in details if q['gunClearance']is not None),
                worst=min(details,key=lambda q:q['cm']))
    print(tag,result['frames'],result['framesBelowHalfMillimetre'],result['pointsBelow15mm'],result['minSkin'],result['minGun'],result['worst'])
    return dict(**result,trials=details)


if __name__=='__main__':
    cmd=argparse.ArgumentParser(description=__doc__)
    cmd.add_argument('tag',nargs='+')
    cmd.add_argument('--old',nargs='+',default=[])
    cmd.add_argument('--publish',action='store_true')
    args=cmd.parse_args()
    old=list(map(scan,args.old))
    new=list(map(scan,args.tag))
    print(sum(q['tests'] for q in new),'slides',sum(q['frames']for q in new),'frames',sum(q['samples']for q in new),'samples')
    if args.publish:
        assert all(q['minSkin']>=-.05 and q['minGun']>=-.05 for q in new)
        for baseline in old:
            def signature(q):
                return q['grade'],q['samples'],q['frames'],q['rates'],sorted((r['skin'],r['weapon'],r['hz']) for r in q['trials'])
            assert any(signature(q)==signature(baseline) for q in new)
        REPORT.write_text(json.dumps(dict(method=__doc__,before=old,after=new),indent=1)+'\n')
