"""Measure the same lobby on different opening routes.

Skipper exercises use -NightJourney -NightLandingTrace, optionally
-NightFieldTrace for full-island observation. No player accounts are needed.
"""
import argparse
import json
import math
import re
import statistics
from pathlib import Path

from opener import summary
from round_pace import row

ROOT = Path(__file__).resolve().parents[2]
METRICS = ['after60','after120','after240','after360','after540','peakQuiet',
           'duration','firstOut','openers','guns15','gunsFirst10','hammersFirst10',
           'firstHalf','lastEight','lastFour','stormLosses','rank','kills']
CONTACTS = ['firstFiring','midFire','longSilence','earlyFiring','endFire',
            'midContact','firingFraction','lateNear','fullMinutesStill']


def census(lines,begin,field=32):
    frames = []
    live = set(range(field))
    for text in lines:
        if 'Night census ' not in text:continue
        t,stage,x,y,r,nx,ny,nr,*players=text.split('Night census ',1)[1].split()
        t=round(float(t)-begin,3)
        frame=[t,*map(int,(stage,x,y,r,nx,ny,nr))]
        people = []
        for record in players:
            entry = list(map(int,record.split(',')))
            i,px,py,pz,hp,shield,gun,flags,target,tags=entry
            assert 0<=i<field and 1<=hp<=100 and 0<=shield<=100 and -1<=gun<=4 and -1<=target<field
            assert 0<=flags<=15 and 0<=tags<field
            people.append(entry)
        ids={p[0] for p in people}
        assert ids<=live and len(ids)==len(people) and len(ids)>=2,(t,ids,live)
        if frames: assert .92<t-frames[-1][0]<1.08
        live=ids
        frames.append(frame+[people])
    return frames


def contact_stats(frames,duration):
    # True if a player fired within a second of the sample and is still alive.
    # Death between samples can erase a final shot.
    firing=[]
    close=[]
    idle={}
    near_mid=0
    still=0
    for frame in frames:
        t,people=frame[0],frame[-1]
        if any(p[7]&2 for p in people):firing.append(t)
        if any(p[8]>=0 for p in people) and 120<=t<540:near_mid+=1
        if t>=120:
            nearest=min(math.dist(a[1:3],b[1:3]) for i,a in enumerate(people) for b in people[:i])
            close.append(nearest*.01)
        for p in people:
            if p[0]==0:continue
            since,pos=idle.setdefault(p[0],(t,p[1:3]))
            if math.dist(pos,p[1:3])>300:
                idle[p[0]]=t,p[1:3]
            elif t-since>=60:
                still+=1
                idle[p[0]]=t,p[1:3]
    times=[120]+[t for t in firing if t>=120]+[duration]
    return dict(firstFiring=round(firing[0],2) if firing else duration,
                midFire=sum(120<=t<540 for t in firing),longSilence=round(max(b-a for a,b in zip(times,times[1:])),1),
                earlyFiring=sum(t<120 for t in firing),endFire=sum(t>=540 for t in firing),
                midContact=near_mid,firingFraction=round(len(firing)/len(frames),4),
                lateNear=round(statistics.median(close),1),fullMinutesStill=still)


def study(tag,field=32):
    path=ROOT/'Saved'/(tag+'.log')
    text=path.read_text(errors='replace')
    assert text.count('Night champion ')==1 and text.count('Night finish #')==field-1,tag
    begin=float(re.search(r'Night journey ([\d.]+)',text)[1])
    settings=next(line for line in text.splitlines() if '-NightSeed=' in line and '-NightHz=' in line)
    args=re.search(r'-NightFans=(\d+)',settings)
    trace=census(text.splitlines(),begin,field)
    opening=summary(tag)
    pace=row(tag)
    assert opening['landed']==field-1 and opening['rank'] and opening['field']==field
    assert opening['seed']==pace['seed']
    assert bool(trace)==('-NightFieldTrace' in settings)
    deaths=pace['knockouts']
    def reach(count):return next(t for t,k in deaths if k<=count)
    victims=[int(i) for i in re.findall(r'Night finish #\d+ .+? \((\d+)\)',text)]
    assert len(victims)==field-1
    data=dict(**opening)
    data.update(pace)
    data.update(firstHalf=reach(field//2),lastEight=reach(8),lastFour=reach(4),
                stormLosses=sum(v==8 for v in victims),
                route=int(args[1]) if args else None,causes=victims)
    if trace:
        assert len(trace)>=pace['duration']-4 and trace[0][0]<1.2
        data.update(contact_stats(trace,pace['duration']))
    return data,trace


def group(tags):
    results=[study(tag) for tag in tags]
    runs=[a for a,b in results]
    assert len({(r['seed'],r['hz']) for r in runs})==len(runs)
    stats = METRICS+(CONTACTS if all(b for a,b in results) else [])
    return dict(median={k:round(statistics.median(r[k] for r in runs),3) for k in stats},
                mean={k:round(statistics.mean(r[k] for r in runs),3) for k in stats},
                runs=runs)


def compare(groups):
    keys=list(groups)
    reference=[(r['seed'],r['hz'],r['field']) for r in groups[keys[0]]['runs']]
    for name,g in groups.items():
        assert [(r['seed'],r['hz'],r['field']) for r in g['runs']]==reference,name
    print('median',*keys)
    for k in METRICS+CONTACTS:
        if all(k in g['median'] for g in groups.values()):
            print(k,*[g['median'][k] for g in groups.values()])
    return dict(
        method=f'Isolated full length Unreal rounds, one automated pilot and {reference[0][2]-1} server bots, on the same ordered seeds. Match timing and combat decisions vary between repetitions. Medians are per match.',
        terms=dict(firstHalf=f'Seconds until {reference[0][2]//2} remain, sampled at 1 Hz.',
                   lastEight='Seconds until eight remain.',lastFour='Seconds until four remain.',
                   peakQuiet='Longest interval without eliminations starting after second 15. Fighting or flanking can occur during these gaps.',
                   duration='Seconds from deployment to the end of the battle, estimated within about two seconds.',
                   after120='Contestants remaining at two minutes. All afterNNN measures include the test pilot if alive.',
                   firstOut='Approximate time to first elimination after deployment, in seconds.',
                   gunsFirst10='Gun kills among the first ten eliminations.',openers='Bots that opened a chest during this round.',
                   stormLosses='Eliminations from storm damage.',guns15='Bots armed within 15 seconds of landing.',
                   firstFiring='First one-second sample with fire from a still living contestant. Activity between samples can be missed.',
                   midFire='Seconds with a recent shot from minute two through minute nine. Early and end counts cover the rest.',
                   midContact='Seconds with at least one bot tracking a target in the same seven minutes.',
                   longSilence='Longest interval after two minutes with no recent shot in the samples, in seconds.',
                   firingFraction='Fraction of all samples with recent fire.',
                   lateNear='Median separation in metres of the two nearest living players after two minutes.',
                   fullMinutesStill='Total bot minutes spent within three metres of a point, ignoring partial minutes.'),
        groups=groups)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--set',action='append',nargs='+',metavar=('NAME','LOG'),required=True)
    parser.add_argument('--write',type=Path)
    opts=parser.parse_args()
    report=compare({name:group(tags) for name,*tags in opts.set})
    if opts.write:opts.write.write_text(json.dumps(report,indent=1)+'\n')
