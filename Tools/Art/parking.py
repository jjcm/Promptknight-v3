"""Verify and publish the parking survey from NightGarageChecks."""
import argparse
import csv
from collections import Counter
from math import atan, degrees
import json
import re
from hills import PROOF,SAVE,NAMES


def sample(tag):
    assert re.fullmatch('[a-z][a-z0-9_]+',tag)
    data=(SAVE/(tag+'.log')).read_text(errors='replace')
    assert 'Night check completed OK' in data
    totals=re.search(r'Night parking survey (\d+) real starts across (\d+) rounds, (\d+) failed',data)
    assert totals and totals[3]=='0'
    with (SAVE/(tag+'.csv')).open() as f:
        entries=list(csv.DictReader(f))
    permutations=Counter((r['seed'],int(r['biome'])) for r in entries)
    assert len(entries)==int(totals[1]) and len(permutations)==8*int(totals[2])
    assert set(permutations.values())=={8}
    for row in entries:
        assert int(row['biome']) in range(8) and int(row['hz']) in (24,60,120)
        assert all(row[field]=='1' for field in ('board','stopped','exit','safe','reenter')),row
        assert row['slow']=='0' and int(row['hp'])==460 and float(row['travel'])>=350.,row
    return entries


def summarize(rows):
    return dict(starts=len(rows),rounds=len(set(r['seed'] for r in rows)),
        max_incline_deg=round(max(degrees(atan(float(r['grade']))) for r in rows),2),
        min_exit_speed_kmh=round(min(float(r['pace'])*.036 for r in rows),2),
        slow_frames=sum(int(r['slow']) for r in rows),damaged=sum(int(r['hp'])<460 for r in rows),
        reentered=sum(int(r['reenter']) for r in rows),
        exit_range_cm=[min(float(r['door']) for r in rows),max(float(r['door']) for r in rows)],
        failed=sum(not int(r['safe']) for r in rows))


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tags',nargs='+')
    p.add_argument('--publish',action='store_true')
    args=p.parse_args()
    rows=[r for tag in args.tags for r in sample(tag)]
    assert len(set((r['seed'],r['index']) for r in rows))==len(rows)
    assert set(r['hz'] for r in rows)=={'24','60','120'}
    report=dict(method='Every vehicle in each match is tested where the game parked it. Kiko boards from the side and steps out while stationary. Wait up to one second to land, then re-enter from the same spot without walking. Accelerate straight from rest for 3.5 metres, then leave the moving car. The door value is the first exit distance from the centre of the vehicle in the ground plane. Each start uses one of three tick rates and no additional path selection. Positions and travel in cm, speeds in cm/s and grade in vertical cm per horizontal cm. A slow frame is below 1 m/s after the first third of a second.',
        summary=summarize(rows),biomes={name:summarize([r for r in rows if int(r['biome'])==i]) for i,name in enumerate(NAMES)},
        hz={rate:summarize([r for r in rows if r['hz']==rate]) for rate in ('24','60','120')})
    if args.publish:
        target=PROOF/'Validation/Island'
        (target/'Parking.json').write_text(json.dumps(report,indent=2)+'\n')
        with (target/'Parking.csv').open('w',newline='') as out:
            writer=csv.DictWriter(out,fieldnames=list(rows[0]))
            writer.writeheader()
            writer.writerows(rows)
    print(report['summary'])
