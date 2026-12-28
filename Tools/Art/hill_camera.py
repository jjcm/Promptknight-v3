"""Reproduce the hill framing trial in the development game.

Use 'plan' after -NightGarage -NightPickHills, 'run' with the chosen
capture tag and frame rate, and 'score' to check the saved positions.
"""
import argparse
from pathlib import Path
import csv
import json
import subprocess
import numpy as np

from hills import SAVE,PROOF,load,run
from roster import expected_cast,ROOT

CASES=('peak410','peak411','peak511','peak701','peak010')
VIEWS=SAVE/'Views'

def plan(name):
    with (VIEWS/'downhills.csv').open() as f:
        spans={row[0]:row[1:] for row in csv.reader(f)}
    with (VIEWS/(name+'.csv')).open('w') as target:
        writer=csv.writer(target,lineterminator='\n')
        for skin in sorted(expected_cast()):
            for route in CASES:
                writer.writerow([route+'_'+skin,*spans[route],skin])

def shoot(tag,chart,hz):
    if (SAVE/'Shots'/tag).exists():raise FileExistsError(tag)
    plan(chart)
    cmd=['nice','-n','14','bash','Tools/ue.sh','exercise','-NightSandbox','-NightExercise=survey',
         '-NightTravel=all','-NightTravelPlan='+chart,'-NightSled','-NightFrameAudit','-NightFly',
         '-NightSkin=dash','-NightNoFrames','-nullrhi','-NoVSync','-NightHz='+str(hz),
         '-NightOut='+tag,'-NightCache='+tag]
    with (SAVE/(tag+'.log')).open('w') as log:
        subprocess.run(cmd,check=True,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT)

def frames(tag,route,hz):
    directory=SAVE/'Shots'/tag
    motion=np.genfromtxt(directory/(route+'.csv'),names=True,delimiter=',')
    screen=np.genfromtxt(directory/'Sight'/(route+'.csv'),names=True,delimiter=',')
    assert len(motion)>0 and len(motion)==len(screen)
    assert np.array_equal(motion['frame'],screen['frame'])
    assert np.array_equal(motion['hidden'],screen['guard'])
    assert np.all(screen['total']==1024)
    assert np.all(screen['lens']==2)
    inside=screen['inside']/screen['total']
    eye=np.column_stack([motion['eye_'+axis]-motion[axis] for axis in 'xyz'])
    step=np.linalg.norm(np.diff(eye,axis=0),axis=1)
    assert np.isfinite(step).all()
    return dict(frames=len(motion),hidden=int(np.count_nonzero(screen['guard'])),
                clipped=int(np.count_nonzero(inside==0)),
                below_10_percent=int(np.count_nonzero(inside<.10)),
                missing_head_and_trunk=int(np.sum((screen['head']+screen['trunk'])==0)),
                near=int(np.count_nonzero(screen['near'])),min_visible=round(float(inside.min()),4),
                peak_cm=round(float(step.max()),2),peak_frame=int(step.argmax()+1),
                p99_cm=round(float(np.percentile(step,99)),2))

def score(tag,hz,publish):
    roster=expected_cast()
    rows={q['key']:q for q in load(VIEWS/'hills.csv')}
    paths={}
    for skin in sorted(roster):
        for terrain in CASES:
            key=terrain+'_'+skin
            trial=run(tag,key,False,rows[terrain],hz)
            metrics=frames(tag,key,hz)
            assert metrics['frames']==trial['frames']+1
            paths[key]=dict(slide_m=trial['distance'],slide_s=trial['time'],**metrics)
    totals={k:sum(row[k] for row in paths.values()) for k in
            ('frames','hidden','clipped','below_10_percent','missing_head_and_trunk','near')}
    totals['minimum_in_frame']=min(q['min_visible'] for q in paths.values())
    worst=max(paths,key=lambda key:paths[key]['peak_cm'])
    totals.update(peak_cm=paths[worst]['peak_cm'],peak_at=worst)
    print(len(roster),'skins on',len(CASES),'routes at',hz,'Hz',totals)
    assert not totals['hidden'] and not totals['clipped'],[k for k,v in paths.items() if v['hidden'] or v['clipped']]
    if publish:
        data=dict(hz=hz,actors=sorted(roster),routes=[rows[r] for r in CASES],measurements=totals,
            definitions=dict(coverage='1,024 posed surface points weighted by triangle area at rest, projected at 83 degrees horizontal, 16 to 9. No world occlusion test.',
                             hidden='Frames when the camera requests hiding the model.',
                             peak_cm='Largest one-frame displacement of the camera relative to the ground position of the player.',
                             near='Frames with any visible samples less than 35 cm from the lens.'),
            trials=paths)
        file=PROOF/'Validation/Island'/f'SlideCamera{hz}.json'
        file.write_text(json.dumps(data,indent=2)+'\n')

if __name__=='__main__':
    cmd=argparse.ArgumentParser(description=__doc__)
    cmd.add_argument('action',choices=('plan','run','score'))
    cmd.add_argument('tag')
    cmd.add_argument('--hz',type=int,default=24)
    cmd.add_argument('--publish',action='store_true')
    args=cmd.parse_args()
    if not args.tag.isidentifier() or not args.tag.isascii():
        cmd.error('Use an alphanumeric test name')
    if args.action=='plan':plan(args.tag)
    else:
        if args.action=='run':shoot(args.tag,args.tag+'plan',args.hz)
        score(args.tag,args.hz,args.publish)
