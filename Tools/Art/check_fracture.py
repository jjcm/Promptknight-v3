"""Screen the five fixed cameras for missing geometry or a grey fallback shader.

The thresholds only apply to NightCombatCheck's five specific shots. Inspect
the captures as well. The test does not try to classify arbitrary user skins.
"""
import argparse
import json
import re
from pathlib import Path
import subprocess
import shutil
import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'
NAMES=('sol','sumi','dash','kite','kiko')
STEPS=(23,30,33,35,37,39,42,47,60)

def logged(log):
    assert 'Fracture check passed. 5 poses, 95 live players' in log
    assert not any(token in log for token in ('Error:','ensure condition failed','Failed to compile Material','Fatal error:'))
    metrics=re.findall(r'Night fracture (\w+), (\d+) triangles, (\d+) plates, ([.\d]+) ms pose ([.\d]+) ms submit',log)
    assert [row[0] for row in metrics]==list(NAMES),metrics
    checks={key:dict(triangles=int(n),plates=int(m),pose_ms=float(p),submit_ms=float(s))
            for key,n,m,p,s in metrics}
    moves=re.findall(r'Fracture contact (\w+), speed ([.\d]+), airborne ([01])',log)
    assert [row[0] for row in moves]==list(NAMES)
    for key,speed,airborne in moves:
        checks[key].update(speed_cm_s=float(speed),airborne=bool(int(airborne)))
    assert checks['dash']['speed_cm_s']>=180. and checks['kiko']['airborne']
    return checks

def inspect(frames):
    # The landscape and dropped item alone are poor evidence for the shader.
    # Restrict to the centre of the incoming edge wave inside each portrait.
    result={}
    for name in NAMES:
        stats={}
        for step in STEPS:
            rgb=frames[name,step][65:197,189:291,:3].astype(np.float32)
            y=rgb.mean(axis=2)
            neutral=(np.ptp(rgb,axis=2)<20)&(y<162)&(y>25)
            band=(rgb[:,:,2]>rgb[:,:,1]+14)&(rgb[:,:,2]>rgb[:,:,0]+21)
            stats[step]=dict(gray_pct=round(float(neutral.mean()*100),2),
                             blue_pct=round(float(band.mean()*100),2))
        # For example, the first unprimed capture on Metal had 39.2% grey
        # pixels on Sol's first post-hit frame. His own steel reads at 24%.
        for step in (30,33,35,37,39):
            ceiling=28 if name=='sol' and step==30 else 23
            assert stats[step]['gray_pct']<ceiling,(name,step,'possible grey fallback',stats)
        peak=max(stats[step]['blue_pct'] for step in (33,35,37,39,42))
        assert peak>stats[60]['blue_pct']+1.2,(name,'no release wave',stats)
        result[name]=stats
    return result

def movie_test(path,report):
    # Decode the exact exported frames, including any trim or encoder shift.
    positions={round(report['markers'][f'Fracture_{name}_{step:02d}']*report['rate']):(name,step)
               for name in NAMES for step in STEPS}
    picks='+'.join('eq(n\\,'+str(f)+')' for f in sorted(positions))
    data=subprocess.check_output(['ffmpeg','-v','error','-threads','3','-i',str(path),'-vf',
        'select='+picks+',scale=480:270','-fps_mode','passthrough','-f','rawvideo','-pix_fmt','rgb24','-'])
    frames=np.frombuffer(data,dtype=np.uint8).reshape(-1,270,480,3)
    assert len(frames)==len(positions)
    return inspect({positions[f]:frame for f,frame in zip(sorted(positions),frames)})

def stress(tag,publish):
    assert re.fullmatch('[a-z][a-z0-9]{1,30}',tag)
    log=(SAVED/(tag+'.log')).read_text(errors='replace')
    assert not any(k in log for k in ('Error:','ensure condition failed','Failed to compile Material','Fatal error:'))
    assert all(k in log for k in ('-NightFractureCrowd','-NightScopeFracture','-NightSandbox',
        'Fracture check passed. 1 poses, 99 live players',
        'Fracture crowd 10 simultaneous deaths, 8 figures, 10 drops',
        'Fracture crowd passed. 0 figures, 10 settled rifles, 89 live players'))
    scope=re.search(r'Fracture scope ([.\d]+) cm at ([.\d]+) deg',log)
    distance,fov=map(float,scope.groups())
    assert distance>13000 and abs(fov-22.)<.1
    order=re.findall(r'Night fracture (\w+),',log)
    assert len(order)==9 and order[0]=='sol'
    assert set(order[1:])==set(NAMES)|{'guest_bulk','guest_shellseek','guest_fox'}
    print('Visible group passed',order[1:])
    out=ROOT/'Proof'/'Combat'
    paths={'Crowd':'Crowd_35','CrowdScatter':'Crowd_39','CrowdLoot':'Crowd_64','Scope':'Fracture_sol_35'}
    for filename,src in paths.items():
        path=SAVED/'Shots'/tag/(src+'.png')
        with Image.open(path) as f:assert f.size==(1920,1080)
        if publish:shutil.copyfile(path,out/(filename+'.png'))
    return dict(source=tag,scope_m=round(distance*.01,2),fov_deg=fov,
        method='At a scoped camera distance above 130 m, check for a full model. Then eliminate two offscreen and eight visible players in the same tick. Verify the positions and collision settings of all eight figures and the loaded rounds, reserve and tier of each of the ten dropped rifles.',
        visible=order[1:],simultaneous=10,rifles=10,figures_left_after_38_frames=0)

def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag')
    cli.add_argument('--publish',action='store_true')
    cli.add_argument('--crowd',help='optional separate scope and simultaneous elimination take')
    args=cli.parse_args()
    assert re.fullmatch('[a-z][a-z0-9]{1,30}',args.tag)
    log=(SAVED/(args.tag+'.log')).read_text(errors='replace')
    metrics=logged(log)
    frames={}
    for name in NAMES:
        for step in STEPS:
            path=SAVED/'Shots'/args.tag/f'Fracture_{name}_{step:02d}.png'
            with Image.open(path) as img:frames[name,step]=np.asarray(img.convert('RGB').resize((480,270)))
    colours=inspect(frames)
    for name,values in metrics.items():
        print(name,values,'grey at first pulse',colours[name][30]['gray_pct'])
    crowd=stress(args.crowd,args.publish) if args.crowd else None
    if args.publish:
        output=ROOT/'Proof'/'Combat'/'Fracture.json'
        report=dict(source=args.tag,method='Five standalone UE eliminations at 30 Hz. Times cover local CPU pose sampling and component submission only. Per-frame checks use the centre crop of each fixed camera.',skins=metrics,screen=colours)
        if crowd:report['stress']=crowd
        output.write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':main()
