"""Compare four camera booms on identical physics frames, including clothed rigs.
Generate the traces with -NightVisit=30 -NightLenses -NightItinerary=30.sol+...
and the normal -NightFly -NightHz=30 -nullrhi -NightNoFrames settings.
"""
from pathlib import Path
import argparse
import csv
import json
import math
import numpy as np
from workshop import walk_stats
from roster import expected_cast

ROOT=Path(__file__).resolve().parents[2]


# The chosen stair per architecture is kept fixed across the full roster.
ISLAND=(30,35,373,396,414,429,447,463,481,507,43,63,86,41,50,55,46,77,22,563,574,619,585,595,605,550,537,732,738,763,745,753,757,725,717)
WALKS=(30,35,373,396,414,429,447,463,481,507,43,63,86,41,50,55,46,77,22)


def read_trial(folder,active):
    with (folder/'walk.csv').open() as src: rows=list(csv.DictReader(src))
    trace=np.array([list(map(float,r.values())) for r in rows],float)
    assert len(trace)>90 and np.isfinite(trace).all()
    assert np.array_equal(trace[:,0],np.arange(len(trace)))
    assert np.max(np.abs(np.diff(trace[:,1])-1/30))<.00002
    assert np.array_equal(np.unique(trace[:,10]),np.array([0.,1.])) and (np.diff(trace[:,10])>=0).all()
    lenses=np.loadtxt(folder/'lens.csv',delimiter=',',skiprows=1)
    assert np.isfinite(lenses).all()
    test={}
    profiles=[('initial',0),('overhead',1),('playable',active)]
    if active!=3 and 3 in lenses[:,1]:profiles.append(('prior',3))
    for label,i in profiles:
        cam=lenses[lenses[:,1]==i]
        assert np.array_equal(cam[:,0],trace[:,0])
        if label=='playable':
            assert np.allclose(cam[:,2:5],trace[:,11:14],atol=.015,rtol=0),folder
            assert np.array_equal(cam[:,5],trace[:,14]),folder
        # The central exclusion zone is a conservative screen-space estimate,
        # not a claim that a shot hit the bell. Depth and offsets are in cm.
        side,up,depth,lateral,lift,back=cam[:,7:].T
        bell=(depth>0)&(np.hypot(side,up)<16+.028*depth)
        near=(depth>0)&(depth<185)
        # Camera is nominally 83 degrees horizontal at 16:9 in a normal run.
        tan=math.tan(math.radians(83/2))
        on_screen=(abs(lateral)<tan*back)&(abs(lift)<tan*back*9/16)
        step=np.linalg.norm(np.diff(cam[:,2:5],axis=0),axis=1)
        # Mirror ANightPilot's 130 ms local hold at the probe's fixed rate.
        last=np.maximum.accumulate(np.where(cam[:,5]>0,trace[:,1],-1))
        held=(trace[:,1]-last)<.13
        test[label]=dict(rows=cam,step=step,bell=bell,close=near,visible=on_screen,held=held)
    return dict(frames=len(rows),**walk_stats(rows)),test


def combine(cases):
    summary={}
    percent=lambda x:round(float(np.mean(x)*100),3) if len(x) else None
    assert all(set(case)==set(cases[0]) for case in cases)
    for name in cases[0]:
        select=lambda key:np.concatenate([case[name][key] for case in cases])
        log=select('rows')
        step=select('step')
        close=select('close')
        hit=select('bell')
        summary[name]=dict(samples=len(log),hidden_frames=int(log[:,5].sum()),hidden_percent=percent(log[:,5]),
            held_frames=int(select('held').sum()),routes_hidden=sum(int(case[name]['held'].any()) for case in cases),
            tool_zone_frames=int(hit.sum()),near_tool_frames=int(hit[close].sum()),tool_zone_percent=percent(hit),
            near_frames=int(close.sum()),near_tool_zone_percent=percent(hit[close]),
            face_center_inside_percent=percent(select('visible')),p99_step_cm=round(float(np.quantile(step,.99)),2),
            peak_step_cm=round(float(step.max()),2),median_probe_us=round(float(np.median(log[:,6])),2))
    return summary


def report(groups,lens,source=ROOT/'Saved/Shots',sweep=False,walks=WALKS):
    a=[]
    rounds=[]
    for prefix in groups:
        group=[]
        for folder in sorted(source.glob(prefix+'_*')):
            if not folder.is_dir():continue
            walk,actor=folder.name[len(prefix)+1:].split('_',1)
            summary,trial=read_trial(folder,lens)
            group.append(trial)
            a.append(dict(walk=int(walk),actor=actor,session=prefix,**summary,lenses=combine([trial])))
        assert group,prefix
        rounds.append(group)
    if sweep:
        seen={(row['walk'],row['actor']) for row in a}
        expected={(n,k) for n in walks for k in expected_cast()}
        assert len(a)==len(seen) and seen==expected,('missing',sorted(expected-seen),'extra',sorted(seen-expected))
        assert set(rounds[0][0])=={'initial','overhead','prior','playable'}
    return dict(complete_matrix=sweep,walks=sorted({row['walk'] for row in a}),climbs=len(a),hz=30,hold_ms=130,method='Identical Unreal character and collision poses through doors, stairs and interaction at 30 Hz. Every route opened the destination chest. A face centre outside the frame can leave part of the avatar visible. Hidden is an instantaneous camera guard, excluding the short hold before showing the body again. Held frames also include that 130 ms delay.',
        tool='Near means the head of the hammer is less than 1.85 m in front of the camera. The central zone uses a 16 cm radius plus 2.8 percent of depth. It estimates intrusion during carry.',
        sessions={k:combine(g) for k,g in zip(groups,rounds)},actors=len(set(row['actor'] for row in a)),
        summary=combine(sum(rounds,[])),routes=a)

def outside_walks(file=ROOT/'Proof/Validation/Island/Terraces.json'):
    rows=json.loads(file.read_text())['lots']
    exteriors={f'{kind}.0' for kind in range(40,48)}|{f'{kind}.{edition}' for kind in range(60,68) for edition in range(3)}
    assert set(rows)==exteriors,sorted(set(rows)^exteriors)
    walks=sorted(row['route']['walk'] for row in rows.values())
    assert len(set(walks))==len(exteriors)
    return walks


def confirm_runups(results,source,file=ROOT/'Proof/Validation/Island/Terraces.json'):
    routes=[v['route']for v in json.loads(file.read_text())['lots'].values()]
    assert len({r['walk'] for r in routes})==len(routes)
    approaches={r['walk']:r for r in routes}
    # Each start is measured from the exterior, with the character below
    # the guard. A normal trip up the interior stairs can't stand in for it.
    for run in results['routes']:
        path=source/(run['session']+'_'+str(run['walk'])+'_'+run['actor'])/'walk.csv'
        trace=np.loadtxt(path,delimiter=',',skiprows=1)
        spot=approaches[run['walk']]
        assert np.linalg.norm(trace[0,2:4]-spot['origin'][:2])<=2.5,path
        assert abs(trace[0,4]-spot['origin'][2])<=6.,path
        assert abs((trace[0,6]-spot['yaw']+180)%360-180)<.25,path
        assert trace[:,4].max()>=spot['balcony']-2.,path
        assert spot['balcony']-trace[0,4]>185.,path
        assert (trace[:,10]>0).any(),path
    results.update(outside=True,method='Thirty-two measured exterior starts, one for each of eight forts and twenty-four terraces. Held jump, climbed the facade, landed on the balcony and opened a chest in Unreal. Four camera models were probed on the same physics ticks. A hidden frame is an instantaneous guard. Held frames include the delay before the character is shown again.')


if __name__=='__main__':
    cmd=argparse.ArgumentParser(description=__doc__)
    cmd.add_argument('groups',nargs='+')
    cmd.add_argument('--lens',type=int,default=2)
    cmd.add_argument('--source',type=Path,default=ROOT/'Saved/Shots')
    cmd.add_argument('--sweep',action='store_true',help='Require every skin on all 19 stairs')
    modes=cmd.add_mutually_exclusive_group()
    modes.add_argument('--over-the-wall',action='store_true',help='Require every skin to start at each of the 32 measured exterior approaches')
    modes.add_argument('--whole-island',action='store_true',help='Require all 39 skins on the original stairs plus eight forts and eight shop terraces')
    cmd.add_argument('--out',type=Path)
    args=cmd.parse_args()
    want=outside_walks() if args.over_the_wall else ISLAND if args.whole_island else WALKS
    result=report(args.groups,args.lens,args.source,args.sweep or args.whole_island or args.over_the_wall,want)
    if args.over_the_wall:confirm_runups(result,args.source)
    print(len(result['routes']),'chests reached by',result['actors'],'actors')
    print(result['summary']['playable'])
    if args.out:
        args.out.parent.mkdir(exist_ok=True,parents=True)
        args.out.write_text(json.dumps(result,indent=2,allow_nan=False)+'\n')
