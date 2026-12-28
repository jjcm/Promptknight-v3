"""Scout the terrain from each real character's camera before recording.

Make a shortlist from climate_paths.py's wider crossings. Probe adjacent
lanes with -NightTravel=all -NightTravelPlan=framings -NightHz=60 in a
headless game. Keep the vegetation, collision and regular camera intact.
"""
from pathlib import Path
import argparse
import csv
import json
import re

import numpy as np
from ramble import PLATE, PLAN, SAVED, atlas, survey

CAST={
    'TeaSnow': 'guest_biscuit',
    'TeaKoi': 'kiko',
    'TeaMaple': 'guest_fox',
    'TeaDunes': 'sol',
    'TeaWind': 'guest_saffron',
    'TeaSalt': 'guest_mango',
    'SnowKoi': 'guest_tide',
    'SnowSalt': 'guest_scarab',
    'SnowMoon': 'guest_ice',
    'KoiMaple': 'guest_lagoon',
    'MapleDunes': 'dash',
    'DunesWind': 'guest_iris',
    'WindSalt': 'sumi',
    'SaltMoon': 'guest_velvet'
}
PATHS=PLAN.with_name('framings.csv')


def prepare(base):
    survey_data=json.loads((SAVED/'Shots'/base/'trails.json').read_bytes())
    table=json.loads(PLAN.with_name('trails.json').read_bytes())
    paths={}
    for edge,actor in CAST.items():
        selection=survey_data['candidates'][edge]
        count=3 if edge in ('TeaKoi','TeaSnow','SnowKoi') else 2
        for n,k in enumerate(selection[:count]):
            lane=table[k]
            x,y=lane['start']
            yaw=lane['yaw']
            u=np.deg2rad(yaw)
            steps=[0.,-2.1,2.1,-4.3,4.3,-6.7,6.7,-9.,9.] if count==3 else [0.,-3.,3.,-6.,6.]
            for j,dist in enumerate(steps):
                name=k+'b'+str(j)
                a,b=x-dist*np.sin(u),y+dist*np.cos(u)
                paths[name]=dict(edge=edge,actor=actor,fromLane=k,shift=dist,
                    xy=[round(a*100,3),round(b*100,3)],yaw=yaw,cm=100*lane['length'])
    with PATHS.open('w') as stream:
        w=csv.writer(stream,lineterminator='\n')
        for k,d in paths.items():w.writerow([k,*d['xy'],d['yaw'],d['cm'],d['actor']])
    PATHS.with_suffix('.json').write_text(json.dumps(paths,indent=2)+'\n')
    print('Scouting',len(paths),'routes and',len(CAST),'character cameras')


def camera(path,d,land):
    observed=survey(path,land,d['cm'])
    edge=d['edge']
    if not observed['complete'] or observed['fromRegion']+observed['toRegion']!=edge:return None
    data=np.genfromtxt(path,names=True,delimiter=',')
    gap=np.hypot(data['x']-data['eye_x'],data['y']-data['eye_y'])
    weights=np.column_stack([data[observed[n].lower()] for n in ('fromRegion','toRegion')])
    i=np.argmin(abs(weights[:,0]-weights[:,1])+np.maximum(0.,.7-weights.sum(1)))
    hz=len(gap)/data['seconds'][-1]
    zoom=gap/np.quantile(gap,.99)
    focus=zoom[max(0,i-round(3*hz)):i+round(3*hz)]
    drift=np.abs(np.diff(zoom)).max()
    hidden=observed['hidden']
    height=observed['heightRange']
    grade=50.*float(min(observed['shares']))-4.*min(hidden,20)-1.4*min(10,observed['air'])
    grade-=28.*(1.-min(1.,float(focus.min())))+11.*float(drift)+8.*(1.-min(1.,float(zoom.min())))
    grade-=100.*float(np.mean(zoom<.80))+.42*observed['lateralM']+.007*observed['groundM']
    grade-=10.*abs(.5-i/len(data))+.008*abs(d['shift'])
    return dict(grade=round(grade,3),minArm=round(float(zoom.min()),3),minAtJoin=round(float(focus.min()),3),
                visibility=round(float(1.-hidden/len(zoom)),5),peakChange=round(float(drift),4),
                **d,**observed)


def analyse(tag):
    root=SAVED/'Shots'/tag
    log=(SAVED/(tag+'.log')).read_text(errors='ignore')
    assert '-NightTravelPlan=framings' in log and '-NightHz=60' in log
    assert '-NightFell' not in log
    plans=json.loads(PATHS.with_suffix('.json').read_bytes())
    _,land=atlas(PLATE)
    crossings={edge:[] for edge in CAST}
    blocked=[]
    for key,params in plans.items():
        match=re.search(r'Night crossing '+key+r' [^\n]*?actor (\w+)',log)
        assert match and match[1]==params['actor'],key
        result=camera(root/(key+'.csv'),params,land)
        if result is None:blocked.append(key)
        else:crossings[params['edge']].append(result)
    choices={}
    for edge,rows in crossings.items():
        rows.sort(key=lambda d:-d['grade'])
        if not rows:continue
        top=rows[0]
        choices[edge]=top['lane']
        print(edge,len(rows),top['lane'],top['actor'],top['hidden'],top['air'],top['minArm'],
              top['minAtJoin'],min(top['shares']),flush=True)
    info=dict(checked=len(plans),blocked=blocked,selected=choices,routes=crossings)
    (root/'cameras.json').write_text(json.dumps(info,indent=2)+'\n')
    assert len(choices)==len(CAST)
    print('Checked',len(plans),'through',len(plans)-len(blocked))


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--prepare')
    p.add_argument('run',nargs='?')
    args=p.parse_args()
    if args.prepare:prepare(args.prepare)
    if args.run:analyse(args.run)
