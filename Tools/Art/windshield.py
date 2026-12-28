"""Exercise the buggy chase camera with manual pitch and with every body type.
Generate the two route tables first via the NightGarage and NightPickHills checks.
These runs use the real pillared road, uneven terrain and fixed forward throttle.
"""
from pathlib import Path
import argparse
import csv
import json
import re
import subprocess
import numpy as np
from road_camera import read,ROOT
from roster import expected_cast

SAVE=ROOT/'Saved'
VIEWS=SAVE/'Views'
ANGLES=(-49,-26,-18,-12,-9,-6,-3,0,3,6,8,10,12,14,15,16)
ROUTES=[('uphills','713',2400),('uphills','415',9000),('downhills','415',9000),('downhills','015',6800)]
PEOPLE=[('uphills','713',2400,(-49,-12,0,16)),('uphills','415',9000,(16,)),('downhills','415',9000,(16,)),('downhills','411',7400,(-12,))]

def routes(drivers):
    paths={}
    for tag in ('uphills','downhills'):
        with (VIEWS/(tag+'.csv')).open() as f:
            paths[tag]={key:row for key,*row in csv.reader(f)}
    spans=PEOPLE if drivers else [(tag,key,distance,range(-49,17) if key=='713' else ANGLES) for tag,key,distance in ROUTES]
    for tag,key,distance,angles in spans:
        x,y,yaw,length=paths[tag]['peak'+key]
        for angle in angles:
            for skin in (sorted(expected_cast()) if drivers else ['guest_fox']):
                label='peak'+tag[0]+key+'p'+str(angle+50)+('_'+skin if drivers else '')
                yield label,x,y,yaw,min(float(length),distance),skin,angle

def plan(chart,drivers):
    with (VIEWS/(chart+'.csv')).open('w') as f:
        csv.writer(f,lineterminator='\n').writerows(routes(drivers))

def shoot(tag,chart,hz,drivers):
    if (SAVE/'Shots'/tag).exists():raise FileExistsError(tag)
    cmd=['bash','Tools/ue.sh','exercise','-NightSandbox','-NightExercise=survey','-NightTravel=all',
         '-NightTravelPlan='+chart,'-NightAscent','-NightFly','-NightSkin=guest_fox','-nullrhi',
         '-NightNoFrames','-NoVSync','-NightHz='+str(hz),'-NightOut='+tag,'-NightCache='+tag]
    if drivers:cmd.append('-NightFrameAudit')
    with (SAVE/(tag+'.log')).open('w') as log:
        subprocess.run(cmd,check=True,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT)


def people(path,summary):
    full=np.genfromtxt(path,delimiter=',',names=True)
    skin=full[-summary['frames']:]
    if not np.array_equal(full['frame'],np.arange(len(full))) or not np.isfinite(full.view(float)).all():
        raise ValueError(f'Discontinuous or invalid sample in {path}')
    if len(skin)!=summary['frames'] or (skin['total']<=0).any():raise ValueError(f'No driver in {path}')
    def retention(points,total):
        valid=skin[total]>0
        return round(float(min(skin[points][valid]/skin[total][valid])),6) if valid.any() else None
    minimum=int(np.argmin(skin['inside']/skin['total']))
    return dict(minimum=retention('inside','total'),minHead=retention('head','heads'),
                minTorso=retention('trunk','trunks'),worstFrame=int(skin['frame'][minimum]),
                hidden=int(np.count_nonzero(skin['guard'])),near=int(np.count_nonzero(skin['near'])),
                represented=int(skin['total'].sum()),inside=int(skin['inside'].sum()),
                clipped=int(np.count_nonzero(skin['inside']<skin['total'])))

def score(tag,hz,drivers,publish):
    root=SAVE/'Shots'/tag
    jobs=list(routes(drivers))
    rows=[]
    for name,x,y,yaw,cm,skin,pitch in jobs:
        path=root/(name+'.csv')
        row=read(path)
        row.update(actor=skin,inputPitch=pitch)
        with path.open() as f:
            start=next(csv.DictReader(f))
        if any(abs(float(start[k])-float(v))>.04 for k,v in [('x',x),('y',y)]) or abs((float(start['yaw'])-float(yaw)+180)%360-180)>.025:
            raise ValueError(f'Unexpected start on {name}')
        if row['hz']!=hz or row['ranCm']+.02<cm or row['hp']!=460 or row['kmh']>81.4:
            raise ValueError(f'Incomplete pass on {name}')
        if drivers:row['body']=people(root/'Sight'/path.name,row)
        rows.append(row)
    log=(SAVE/(tag+'.log')).read_text(errors='replace')
    receipts=re.findall(r'Night crossing (\w+) ran .*?actor (\w+)',log)
    if receipts!=[(k,who) for k,_,_,_,_,who,_ in jobs] or '-NightAscent' not in log or '-NightDrivePitch=' in log:
        raise ValueError(f'Capture or roster changed for {tag}')
    summary=dict(capture=tag,hz=hz,roles=len({q['actor'] for q in rows}),drives=len(rows),
                 secondsInactive=.35,frames=sum(q['frames'] for q in rows),outside=sum(q['frames']-q['inside'] for q in rows),
                 pitchPerFrame=max(q['maxPitchDeg'] for q in rows),armStepCm=max(q['maxMotionCm'] for q in rows))
    if drivers:
        bodies=[r['body'] for r in rows]
        summary.update({key:sum(q[key] for q in bodies) for key in ('represented','inside','hidden','clipped','near')})
        summary['uncovered']=sum(q['minHead'] is None for q in bodies)
        summary['minFrame']=min(q['minimum'] for q in bodies)
    print(summary)
    if publish:
        if summary['outside'] or (drivers and (summary['hidden'] or summary['near'] or summary['minFrame']<.98)):
            raise ValueError('Camera check failed')
        summary['measure']='After 0.35 seconds for boarding, compare the 18 car reference points with the 16:9 viewport. Arm step is translation relative to the car. The angles are player input, before automatic camera response.'
        if drivers:
            summary['sample']='Project points from the moving skin with the actual chase camera position, rotation and FOV. Reports the fraction in frame. Vehicle and terrain occlusion are separate tests.'
        summary['trials']=rows
        name='DriverCoverage' if drivers else 'Orbit'
        (ROOT/'Proof/Validation/Island'/f'{name}{hz}.json').write_text(json.dumps(summary,indent=1)+'\n')

if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('action',choices=('plan','run','score'))
    cli.add_argument('tag')
    cli.add_argument('--hz',type=int,default=30)
    cli.add_argument('--drivers',action='store_true')
    cli.add_argument('--publish',action='store_true')
    args=cli.parse_args()
    if not re.fullmatch('[a-z][a-z0-9_]{0,27}',args.tag):cli.error('Use a short tag')
    if args.action=='plan':plan(args.tag,args.drivers)
    else:
        if args.action=='run':
            plan(args.tag+'path',args.drivers)
            shoot(args.tag,args.tag+'path',args.hz,args.drivers)
        score(args.tag,args.hz,args.drivers,args.publish)
