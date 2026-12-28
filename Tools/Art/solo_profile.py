"""Read unabridged start-of-combat frame intervals from Unreal's -NightTiming."""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'
WINDOW=20

def stats(times):
    assert len(times) and np.isfinite(times).all() and times.min()>0
    return dict(frames=len(times),
                ms={f'p{n}':round(float(np.percentile(times,n)),3) for n in (50,90,95,99,100)},
                over60Hz=int((times>1000/60).sum()),over30Hz=int((times>1000/30).sum()),
                fractionAt60Hz=round(float(np.mean(times<=1000/60)),5))

def capture(name,width=1600,height=900):
    log=(SAVED/(name+'.log')).read_text()
    params=next(r for r in log.splitlines() if 'commandline=' in r)
    seed=int(re.search(r'-NightSeed=(\d+)',params).group(1))
    for axis,value in [('x',width),('y',height)]:
        values=re.findall(r'systemresolution\.res'+axis+r'="(\d+)"',log,re.I)
        assert values and int(values[-1])==value,(name,axis,values,value)
    for token in ['-NightHz=60',f'-ResX={width}',f'-ResY={height}','-NightTiming','-NightFly',
                  '-NoVSync','-NightSkin=sol','-NightExercise=skipper','-RenderOffscreen']:
        assert token in params,(name,token)
    assert 'Night times recorded '+name in log and 'Fatal error' not in log
    arr=np.genfromtxt(SAVED/'QA/Timing'/(name+'.csv'),delimiter=',',names=True)
    delta=np.diff(arr['wall_ms'],prepend=np.nan)
    play=(arr['phase']==4)&(arr['active']==100)
    first=play&(arr['elapsed']<=WINDOW)
    assert 1200<=first.sum()<=1201 and arr['alive'][first].max()==100
    assert np.median(arr['gpu'][first])>0
    crowded=play&(arr['alive']>=91)
    return dict(seed=seed,run=name,loaded=int(arr['active'][first].max()),
                aliveAfter20Seconds=int(arr['alive'][first][-1]),opening=stats(delta[first]),
                crowded=stats(delta[crowded]),medianThreadMs={k:round(float(np.median(arr[k][first])),3) for k in ('game','render','gpu')},
                botsWithPickupLoggedByEndOfRun=len({x for x in re.findall(r'Night first weapon (\S+) ',log) if x.startswith('guest_')})),delta[first],delta[crowded]

def study(tags,out):
    groups=defaultdict(list)
    for name in tags:
        row,opening,crowded=capture(name)
        groups[row['seed']].append((row,opening,crowded))
    by_seed={}
    for seed,entries in groups.items():
        runs,first,high=zip(*entries)
        result=dict(runs=runs,opening=stats(np.concatenate(first)),crowded=stats(np.concatenate(high)))
        by_seed[str(seed)]=result
        print(seed,'first 20s',result['opening'],'crowded',result['crowded'])
    combined=stats(np.concatenate([v[1] for rows in groups.values() for v in rows]))
    report=dict(scene='Solo. Sol with 99 bots. Scripted gameplay on one Mac at 60 simulation ticks per second.',
                host='M2 Ultra, Unreal 5.9 Editor in game mode, 1600 by 900 offscreen, VSync and audio off.',
                method='Consecutive wall-clock intervals. The first 20 seconds of combat include stalls. The crowded sample runs from 100 through 91 remaining. Thread counters refer to recently completed frames. The test excludes monitor presentation, capture, menus, loading and the initial drop.',
                seeds=by_seed,opening=combined)
    out.write_text(json.dumps(report,indent=2)+'\n')
    print('Combined opening',combined)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tags',nargs='+')
    parser.add_argument('--out',required=True,type=Path)
    args=parser.parse_args()
    study(args.tags,args.out)
