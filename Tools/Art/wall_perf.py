"""Measure the chase camera and timber impacts on a 60 Hz practice replay.

Run with -NightExercise=practice -NightFly -NightWallRun -NightTiming
-NightImpactTrace -NightHz=60 -NightLimit=81 -NoVSync without -NightBreakStudy.
The 81 second test budget writes the trace just after all four wall runs.
"""
import argparse
from pathlib import Path
import re,json
import numpy as np
SAVED=Path(__file__).resolve().parents[2]/'Saved'

def stats(d):
    assert np.all(np.isfinite(d)) and np.min(d)>0
    return dict(frames=len(d),medianMs=round(float(np.median(d)),3),p95=round(float(np.percentile(d,95)),3),
                p99=round(float(np.percentile(d,99)),3),peakMs=round(float(np.max(d)),3),
                under60Budget=int((d<=1000/60).sum()),over33Ms=int((d>1000/30).sum()))

def report(tag):
    assert re.fullmatch('[a-z0-9]+',tag)
    log=(SAVED/f'{tag}.log').read_text()
    data=np.genfromtxt(SAVED/f'QA/Timing/{tag}.csv',delimiter=',',names=True)
    assert '-NightBreakStudy' not in log and 'Night practice failed' not in log
    assert all(k in log for k in ('-NightTiming','-NightWallRun','-NightImpactTrace','-NightHz=60','-NoVSync','-RenderOffscreen'))
    start=int(re.search(r'\[ *(\d+)\]LogTemp: Display: Night scale settings',log)[1])
    w,h=[int(re.search(r'-'+key+r'=(\d+)',log)[1]) for key in ('ResX','ResY')]
    group,scale=map(float,re.search(r'Night scale settings group=([0-9.]+) render=([0-9.]+)',log).groups())
    assert group==scale
    driver=re.search('-NightSkin=(\\w+)',log)[1]
    parts={int(n):int(p) for n,p in re.findall(r'Night wall run (\d+) broke panel (\d+)',log)}
    assert len(parts)==4
    # Resolve the three-digit frame counter against the once-a-second log.
    ticks={}
    for mark,second,target in re.findall(r'\[ *(\d+)\]LogTemp: Display: (?:Night exercise practice (\d+)s|Impact contact (\d+) )',log):
        k=int(mark)
        if second:
            expected=(int(second)-1)*60
            frame=expected+((k-start-expected+500)%1000-500)
            assert abs(expected-frame)<=2
        elif int(target) in parts.values():
            shot=frame+(k-start-frame)%1000
            assert frame<=shot<=frame+61
            ticks[int(target)]=shot
    assert len(ticks)==4
    spans=[]
    near=[]
    rows=[]
    delta=np.diff(data['wall_ms'])
    for i,p in sorted(parts.items()):
        frame=ticks[p]
        assert np.all(data['phase'][frame-120:frame+90]==4)
        drive=delta[frame-120:frame+90]
        hit=delta[frame-6:frame+24]
        assert len(drive)==210 and len(hit)==30
        spans.append(drive)
        near.append(hit)
        rows.append(dict(wall=i+1,panel=p,frame=frame,drive=stats(drive),impact=stats(hit)))
    return dict(tag=tag,driver=driver,screen=[w,h],percent=scale,
        method='Offscreen Unreal game process, no sound or vertical sync, four animated seats and one local contestant. Fixed simulation at 60 Hz. Wall-clock deltas between game ticks. Each window spans 2 s before to 1.5 s after the first timber contact. Impact covers 0.1 s before to 0.4 s after. All intervals in milliseconds. Map travel and level loading are outside these windows.',
        drives=stats(np.concatenate(spans)),impacts=stats(np.concatenate(near)),routes=rows)

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('tags',nargs='+')
    ap.add_argument('--publish',action='store_true')
    args=ap.parse_args()
    records=[report(tag) for tag in args.tags]
    for row in records:print(row['tag'],row['drives'],row['impacts'])
    if args.publish:
        (SAVED.parent/'Proof/Validation/Island/WallTime323.json').write_text(json.dumps(records,indent=2)+'\n')
