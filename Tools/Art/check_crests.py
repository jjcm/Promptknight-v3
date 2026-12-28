"""Replay 64 unsteered routes in the island collision world at four frame rates.

Use after bash Tools/ue.sh editor. The extra 44 metres past each hill include
some trees and buildings. A forced run into a solid obstacle should stop at
the same place at every frame rate. A terrain triangle must never stop a car.
"""
from argparse import ArgumentParser
from pathlib import Path
import csv, json, math, re, shutil, subprocess

ROOT = Path(__file__).resolve().parents[2]
SAVE = ROOT / 'Saved'
PLAN = Path(__file__).with_name('crests.csv')
RATES = (24,30,60,120)
SEATS = (1,2,4)


def replay(tag, layout, hz):
    log = SAVE/(tag+'.log')
    if log.exists() or (SAVE/'Shots'/tag).exists():
        raise FileExistsError('Use a new tag, or --read to inspect prior runs')
    flags = ['-NightSandbox','-NightExercise=survey','-NightAscent','-NightTires','-NightFly',
             '-NightSkin=sol','-NightTravel=all','-NightTravelPlan=crests',f'-NightHz={hz}',
             f'-NightSeats={layout}',f'-NightOut={tag}',f'-NightCache={tag}','-NightLimit=2400',
             '-NoVSync','-nullrhi','-NightNoFrames','-NightSlopeTrace','-NightPark=2.8']
    with log.open('x') as stream:
        subprocess.run(['bash','Tools/ue.sh','exercise',*flags],cwd=ROOT,stdout=stream,stderr=subprocess.STDOUT,check=True)


def measure(tag, layout, hz, keys):
    text = (SAVE/(tag+'.log')).read_text()
    outcomes = re.findall(r'Night crossing (peak\d+) (ran|blocked) ',text)
    assert len(outcomes) == len(keys) and set(dict(outcomes)) == keys
    assert 'LogTemp: Error:' not in text
    hits = [line for line in text.splitlines() if 'UphillBlock ' in line]
    assert all('hitInstancedStaticMeshComponent_' in hit for hit in hits),tag
    blocked = sorted(k for k,end in outcomes if end=='blocked')
    assert len(blocked)<=len(hits)
    jumps, highest = 0, 0.
    for k in sorted(keys):
        with (SAVE/'Shots'/tag/(k+'.csv')).open() as stream:
            rows = list(csv.DictReader(stream))
        assert rows and abs(float(rows[1]['seconds'])-1/hz)<.00001
        assert all(math.isfinite(float(row['motor'])) and math.isfinite(float(row['clearance'])) for row in rows)
        flying = [r for r in rows if int(r['airborne'])]
        jumps += bool(flying)
        if flying:
            highest = max(highest,max(float(r['clearance']) for r in flying))
        if k in ('peak306','peak404','peak505','peak604'):
            # Open approaches where the old bumper guard could lose 38 HP
            # by mistaking the nose brushing a slope for a solid impact.
            assert k not in blocked and not any(int(a['airborne']) and float(a['motor'])>800
                and float(b['motor'])<0 for a,b in zip(rows,rows[1:])),(tag,k)
        if k=='peak306':
            assert len(flying)>hz and int(rows[-1]['airborne'])==0,(tag,k)
    assert jumps>20
    return dict(seats=layout,hz=hz,routes=len(keys),airborne_routes=jumps,highest_metres=round(highest/100,2),
                stopped_at_solid=blocked,terrain_stops=0)


def main():
    p=ArgumentParser(description=__doc__)
    p.add_argument('tag',help='Unique lowercase prefix, for example hills1')
    p.add_argument('--read',action='store_true')
    p.add_argument('--report',type=Path)
    a=p.parse_args()
    assert re.fullmatch('[a-z][a-z0-9]{1,16}',a.tag)
    keys={r[0] for r in csv.reader(PLAN.read_text().splitlines())}
    assert len(keys)==64
    if not a.read:
        (SAVE/'Views').mkdir(parents=True,exist_ok=True)
        shutil.copyfile(PLAN,SAVE/'Views'/PLAN.name)
    runs=[]
    for seats in SEATS:
        for rate in RATES:
            prefix=f'{a.tag}s{seats}f{rate}'
            if not a.read:replay(prefix,seats,rate)
            runs.append(measure(prefix,seats,rate,keys))
        assert len({tuple(r['stopped_at_solid']) for r in runs if r['seats']==seats})==1
    result=dict(routes=sum(r['routes'] for r in runs),
                airborne_routes=sum(r['airborne_routes'] for r in runs),
                stopped_at_solid=sum(len(r['stopped_at_solid']) for r in runs),
                terrain_stops=sum(r['terrain_stops'] for r in runs))
    print(result)
    if a.report:
        a.report.write_text(json.dumps(dict(**result,results=runs),indent=2)+'\n')


if __name__=='__main__':
    main()
