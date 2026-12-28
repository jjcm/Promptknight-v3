"""Verify the UE flight harness and/or Motion Lab scrub comparison."""
import csv, json, argparse, math
from pathlib import Path
from collections import defaultdict
from measure import ROOT,REPORTS,digest

RATES=[24,30,45,60,90,120]
ROUTES=['Standing jump','Running jump','Glider','Fast fall','Slow descent']


def trails(rows):
    assert len(rows)==52 and len(set(r['clip'] for r in rows))==52
    assert all(int(r['poses'])==3 and int(r['marks'])>=10 for r in rows)
    assert 'drive' in {r['clip'] for r in rows}
    joint=max(float(r['max_joint_cm']) for r in rows)
    tip=max(float(r['max_muzzle_cm']) for r in rows)
    assert joint<.015 and tip<.015
    return dict(trajectories=len(rows),comparisons=sum(int(r['samples']) for r in rows),
                worst_joint_cm=joint,worst_muzzle_cm=tip)


def landing(rows):
    partition=defaultdict(list)
    for r in rows:
        partition[int(r['route']),int(r['hz'])].append(r)
        assert all(math.isfinite(float(r[k])) for k in
                   ['bottom_cm','clearance_cm','travel','time_s','turn','gear_cm','visible_z'])
    assert set(partition)=={(i,hz) for i in range(len(ROUTES)) for hz in RATES}
    episodes=[]
    for (i,hz),group in sorted(partition.items()):
        frames=[int(r['frame']) for r in group]
        assert frames==list(range(frames[0],frames[-1]+1))
        assert len(frames)>hz and {r['air'] for r in group}=={'0','1'}
        low=min(group,key=lambda r:float(r['bottom_cm']))
        gear=min(float(r['gear_cm']) for r in group)
        assert float(low['bottom_cm'])>-2.,low
        assert gear>0.,(i,hz,gear)
        episodes.append(dict(route=ROUTES[i],hz=hz,frames=len(group),lowest=low['lowest'],
            at_s=float(low['time_s']),minimum_cm=float(low['bottom_cm']),minimum_gear_cm=gear,
            max_root_step_cm=round(max(float(r['travel']) for r in group)*hz/60,4),
            max_bone_step_deg=round(max(float(r['turn']) for r in group)*hz/60,4)))
    return dict(frames=len(rows),minimum_cm=min(r['minimum_cm'] for r in episodes),
                worst_step_cm=max(r['max_root_step_cm'] for r in episodes),episodes=episodes)


def summarize(tag,check,publish,require):
    doc=dict(skins={},source_runs=[])
    if check==landing:
        doc.update(
            method='Replay five approaches to a flat landing with the Unreal gameplay animator at six update rates. Skin every body vertex, add the test capsule clearance and measure the lowest point, including after touchdown. Measure the active weapon independently. The jump uses 502 cm/s and gravity scaled by 1.31. The three descending trials start at constant speeds of 368, 872 and 182 cm/s. The tests supply true ground distance to separate motion from terrain sampling.',
            units='All heights in cm relative to the plane. Negative indicates penetration. Time relative to touchdown. Step sizes normalized to 60 Hz. Selected frames begin 0.12 s before launch or 0.44 s into a descent and continue to 0.61 s after landing.',
            rates=RATES)
    else:
        doc.update(method='Scrub from a late pose to a point near the start, then to a third subframe, for all 51 takes and the 12 s gameplay rehearsal. Check every point in a 20-frame history plus the current pose against direct Unreal playback with a rotated and translated stage. Include the muzzle when a weapon is held.')
    current={}
    for run in tag:
        path=ROOT/'Saved'/(run+'.csv')
        log=path.with_suffix('.log').read_text(errors='replace')
        assert 'RequestExitWithStatus(0, 0)' in log and 'LogTemp: Error:' not in log
        if check==trails:assert 'checks, result 1' in log
        groups=defaultdict(list)
        with path.open() as f:
            for row in csv.DictReader(f):groups[row['skin']].append(row)
        assert groups
        doc['source_runs'].append(dict(label=run,sha256=digest(path)))
        for key,records in groups.items():
            assert key not in current
            item=check(records)
            body=ROOT/'Content/Wardrobe'/(key+'.pns')
            if body.is_file():item['sha256']=digest(body)
            elif publish:raise AssertionError('Trial skin is not installed '+key)
            current[key]=item
    if publish or require:
        expected={x.stem for x in (ROOT/'Content/Wardrobe').glob('*.pns')}
        assert set(current)==expected,expected^set(current)
    doc['skins']=current
    if check==landing:
        doc.update(trials=len(current)*30,frames=sum(r['frames'] for r in current.values()),
            minimum_cm=min(r['minimum_cm'] for r in current.values()),
            worst_step_cm=max(r['worst_step_cm'] for r in current.values()))
    else:
        doc.update(checks=sum(r['comparisons'] for r in current.values()),
            worst_joint_cm=max(r['worst_joint_cm'] for r in current.values()),
            worst_muzzle_cm=max(r['worst_muzzle_cm'] for r in current.values()))
    print(len(current),'skins',{k:v for k,v in doc.items() if isinstance(v,(int,float))})
    if publish:
        target=REPORTS/('Landing.json' if check==landing else 'Trails.json')
        target.write_text(json.dumps(doc,indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--land',nargs='+')
    p.add_argument('--trails',nargs='+')
    p.add_argument('--publish',action='store_true')
    p.add_argument('--all',action='store_true')
    opts=p.parse_args()
    assert opts.land or opts.trails
    if opts.land:summarize(opts.land,landing,opts.publish,opts.all)
    if opts.trails:summarize(opts.trails,trails,opts.publish,opts.all)
