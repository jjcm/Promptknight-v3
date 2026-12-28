"""Verify the extended NightGradeTour matrix and preserve replay coordinates.

Each row uses real island collision with a seated driver and pedals held.
Travel and lift are measured in cm, grade and bank are height / run,
speed is cm/s, loss is the largest drop over one displayed frame and
loss_at is distance along the route. The slowest speed for a standing
start excludes its first half second. Rest, rolling, full and reverse
starts use distinct clear stretches, all 41.2 m long horizontally.
"""
from collections import Counter
import argparse
import csv
import io
import itertools
import json
from math import degrees,atan
import re

from hills import SAVE, PROOF, NAMES, publish_page

RATES=(24,60,120)
SPEEDS=(0,1120,2260,-714)
TITLES=('From rest','Rolling','Full speed','Reverse')


def read(tag):
    log=(SAVE/(tag+'.log')).read_text()
    assert 'Night check completed OK' in log and 'NightApproach' in log
    m=re.search(r'NightRoadSeed=(\d+)',log)
    seed=int(m.group(1)) if m else 258361
    assert 'Buggy survey 768/768 island climbs, 0 failed.' in log
    with (SAVE/(tag+'.csv')).open() as source:
        rows=[dict(seed=seed,**item) for item in csv.DictReader(source)]
    trios=Counter((int(r['region']),int(r['hz']),float(r['launch'])) for r in rows)
    assert trios==Counter({k:8 for k in itertools.product(range(len(NAMES)),RATES,SPEEDS)})
    for r in rows:
        assert int(r['safe'])==1 and int(r['hp'])==460 and int(r['slow_ticks'])==0,r
        assert float(r['travelled'])>=4120 and float(r['lift'])>=220,r
        assert float(r['min_speed'])>=180 and 0<=float(r['peak_loss'])<185,r
    return rows


def totals(rows):
    return dict(runs=len(rows),completed=sum(int(x['safe'])for x in rows),
                slowestKmh=round(.036*min(float(x['min_speed']) for x in rows),3),
                largestDropKmh=round(.036*max(float(x['peak_loss']) for x in rows),3),
                maxPitch=round(degrees(atan(max(float(x['grade']) for x in rows))),2),
                maxBank=round(degrees(atan(max(float(x['bank']) for x in rows))),2),
                maxLiftMetres=round(max(float(x['lift']) for x in rows)/100,2),
                stallTicks=sum(int(x['slow_ticks'])for x in rows),
                airTicks=sum(int(x['air_ticks'])for x in rows))


def main():
    cmd=argparse.ArgumentParser(description=__doc__)
    cmd.add_argument('runs',nargs='+')
    cmd.add_argument('--publish',action='store_true')
    a=cmd.parse_args()
    rows=[r for tag in a.runs for r in read(tag)]
    seeds=sorted(set(r['seed'] for r in rows))
    assert len(seeds)==len(a.runs)
    assert len(set((r['x'],r['y'],r['yaw']) for r in rows))==len(rows)
    summary=totals(rows)
    print(summary)
    data=dict(method=__doc__,seeds=seeds,all=summary,
              entry=[dict(name=name,initialKmh=round(speed*.036,2),
                          **totals([r for r in rows if float(r['launch'])==speed]))
                     for speed,name in zip(SPEEDS,TITLES)],
              regions={name:totals([r for r in rows if int(r['region'])==i])
                       for i,name in enumerate(NAMES)},
              rate={str(hz):totals([r for r in rows if int(r['hz'])==hz])for hz in RATES})
    if a.publish:
        dest=PROOF/'Validation'/'Island'
        stream=io.StringIO()
        writer=csv.DictWriter(stream,fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
        (dest/'Approaches.csv').write_text(stream.getvalue())
        (dest/'Approaches.json').write_text(json.dumps(data,indent=1)+'\n')
        publish_page(json.loads((dest/'Hills.json').read_text()))


if __name__=='__main__':
    main()
