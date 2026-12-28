"""Test the Video settings scale range at a fixed resolution in Unreal.
    
The profile is private. No changes to the monitor or the player's locker.
No screenshots are taken in the measured section. The same two recorded
openings run in opposite order at each end of the scale range.
"""
import argparse
from collections import defaultdict
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import numpy as np
from solo_profile import ROOT,SAVED,capture,stats

ORDER=(100,80,60,90,70)
SEEDS=(8179,712)

def check_run(tag,w,h,scale,seed):
    log=(SAVED/f'{tag}.log').read_text()
    values=re.findall(r'Night scale settings group=([0-9.]+) render=([0-9.]+)',log)
    assert values==[(f'{scale:.2f}',f'{scale:.2f}')],(tag,values)
    row,first,crowded=capture(tag,w,h)
    assert row['seed']==seed and row['loaded']==100
    assert 'Tracing Screenshot' not in log
    return row,first,crowded

def launch(tag,w,h,scale,seed):
    sandbox=SAVED/'QA'/'ScreenPerf'/tag
    dest=SAVED/'QA/Timing'/f'{tag}.csv'
    log=SAVED/f'{tag}.log'
    assert not dest.exists() and not log.exists() and not sandbox.exists(),tag
    sandbox.mkdir(parents=True)
    out=sandbox/'Saved/QA/Timing'/dest.name
    flags=['bash','Tools/ue.sh','exercise','-NightSandbox','-NightExercise=skipper',
           '-NightLimit=49','-NightLandingTrace','-NightFieldTrace','-NightTiming',
           '-NightHz=60','-NightFly','-NightSkin=sol',f'-NightSeed={seed}',
           f'-NightCache={tag}',f'-NightOut={tag}','-NoVSync',f'-UserDir={sandbox}/',
           f'-ini:GameUserSettings:[ScalabilityGroups]:sg.ResolutionQuality={scale}']
    env=dict(os.environ,NIGHT_WIDTH=str(w),NIGHT_HEIGHT=str(h),NIGHT_MIXDOWN='0')
    with log.open('x') as f:
        subprocess.run(flags,env=env,cwd=ROOT,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=210)
    if out.exists():
        dest.parent.mkdir(parents=True,exist_ok=True)
        assert not dest.exists()
        shutil.copyfile(out,dest)

def run(args):
    w,h=args.width,args.height
    report=dict(scene='The first 20 seconds of Solo combat with 99 bots, Sol, two matched seeds per scale. The settings group and renderer percentage are checked in Unreal.',
                host='M2 Ultra, Unreal Engine 5.9 editor in game mode. Offscreen, no sound or VSync. No concurrent copy of the game.',
                method='Consecutive wall-clock frame intervals at fixed 60 Hz simulation. Includes stalls. Excludes startup, drop, physical display presentation, screenshot capture and menus. The crowded sample includes only the time at 91 to 100 players alive. Target sizes are rounded before any internal renderer alignment.',
                display=[w,h],seeds=list(SEEDS),scales=[])
    sets=defaultdict(list)
    for i,seed in enumerate(SEEDS):
        for scale in (ORDER if i==0 else ORDER[::-1]):
            tag=f'{args.prefix}{i}p{scale}'
            if args.launch and (not args.resume or not (SAVED/'QA/Timing'/f'{tag}.csv').exists()):
                launch(tag,w,h,scale,seed)
            row,first,crowded=check_run(tag,w,h,scale,seed)
            sets[scale].append((row,first,crowded))
            print(tag,row['opening'],flush=True)
    for scale,records in sorted(sets.items(),reverse=True):
        rows,first,crowded=zip(*records)
        item=dict(percent=scale,target=[round(w*scale/100),round(h*scale/100)],
                  runs=rows,opening=stats(np.concatenate(first)),crowded=stats(np.concatenate(crowded)))
        report['scales'].append(item)
        print(scale,item['opening'],flush=True)
    args.out.write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('prefix',type=str)
    parser.add_argument('--width',type=int,default=5120)
    parser.add_argument('--height',type=int,default=1440)
    parser.add_argument('--out',type=Path,required=True)
    parser.add_argument('--launch',action='store_true')
    parser.add_argument('--resume',action='store_true')
    args=parser.parse_args()
    assert re.fullmatch('[a-z][a-z0-9]{1,8}',args.prefix)
    run(args)
