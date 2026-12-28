"""Record matched moving views in separate development builds.

Only add a screenshot stream and scripted steering input to the same Unreal
survey used for vehicle stills. Reuse real boarding / seat animations.
"""
import argparse
import hashlib
import json
import math
import os
import re
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace

from seat_meter import cp,ROOT,QA
sys.path.insert(0,str(ROOT/'Tools'))
import plates

START=r'''
        static const bool Recording=Objects && FParse::Param(FCommandLine::Get(),TEXT("NightPipe"));
        if(TestStep==0 && Recording)
        {
            FString Tag;
            if(!FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Tag) || !UWardrobe::IsKey(Tag) ||
               !FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")) ||
               !NightFrames::Start(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Plates")/Tag)))
            {
                FPlatformMisc::RequestExitWithStatus(false,11);
                return;
            }
        }
'''

RACK=r'''
        if(Recording && StillLife.CarRoot.IsValid())
        {
            if(auto* Motor=Cast<ANightBuggy>(StillLife.CarRoot->GetOwner()))
            {
                float Hz=60;
                FParse::Value(FCommandLine::Get(),TEXT("NightHz="),Hz);
                const double T=I/Hz;
                const double Signal=FMath::Sin(T*2.45);
                const int Direction=Signal>.27?ANightBuggy::Left:Signal<-.27?ANightBuggy::Right:0;
                Motor->SetPedals(ANightBuggy::Brake|Direction);
                if(I%12==0)
                    UE_LOG(LogTemp,Display,TEXT("Cabin shot %d/%d. %d of %d. Steer %.4f. Speed %.2f"),
                           I,List.Num(),Motor->Riders(),Motor->Seats(),Motor->Turn(),Motor->Speed());
            }
        }
'''

def prepare(key,base=None):
    target=QA/key
    source=QA/base if base else ROOT
    target.mkdir(exist_ok=False)
    for name in ('Source','Config','Content','PromptsNight.uproject'):
        f=source/name
        cp(f if f.exists() else ROOT/name,target/name)
    (target/'Tools').mkdir()
    cp(ROOT/'Tools/ue.sh',target/'Tools/ue.sh')
    (target/'Saved/Views').mkdir(parents=True)
    code=target/'Source/PromptsNight'
    p=code/'NightExercise.cpp'
    s=p.read_text()
    def add(anchor,content,after=False):
        nonlocal s
        assert s.count(anchor)==1,anchor
        s=s.replace(anchor,(anchor+content) if after else (content+anchor))
    add('#include "NightPilot.h"', '\n#include "NightFrames.h"\n#include "NightSound.h"',True)
    add('        static const bool Flying=FParse::Param',START)
    add('            if(++TestStep>List.Num()*Settle+33)', '            if(Recording && I==List.Num() && TestStep==List.Num()*Settle+22){NightFrames::Finish();GetWorld()->GetSubsystem<UNightSound>()->FinishBounce();}\n')
    add('        const FNightLook& L=List[I];',RACK,True)
    p.write_text(s)
    files={}
    for name in ('NightCabin.h','NightSeatFold.h','NightSeatPan.h','NightSeatFit.cpp','NightSeatFit.h','NightMotorArt.cpp','NightStuntPose.cpp','NightBuggy.cpp','NightFighter.cpp','NightExercise.cpp'):
        f=code/name
        if f.is_file():files[name]=hashlib.sha256(f.read_bytes()).hexdigest()
    (target/'source.json').write_text(json.dumps(files,indent=2)+'\n')
    subprocess.run(['bash','Tools/ue.sh','editor'],cwd=target,check=True)

CREWS={
    'twins':'sumi+sumi+kite+kite',
    'friends':'kite+kiko+sumi+dash',
    'team':'kiko+sol+dash+sumi',
    'bugs':'guest_scarab+guest_velvet+guest_shellseek+guest_bulk',
    'mantle':'guest_lagoon+guest_scarab+guest_mochi+guest_atlas',
    'tide':'guest_tide+guest_tide+guest_tango+guest_tango',
    'rays':'guest_tango+guest_tango',
    'hounds':'guest_mochi+dash_meshy+guest_biscuit+dash',
    'runner':'kite+guest_tango'
}

def plan(path,count,high=0):
    cues=[]
    for frame in range(count):
        u=frame/(count-1)
        ease=.5-.5*math.cos(math.pi*u)
        az=math.radians(-63.+136.*ease)
        pitch=math.radians(18.+(48+high)*math.sin(math.pi*u)**2)
        target=137.-15.*math.sin(math.pi*u)
        radius=706.-127.*math.sin(math.pi*u)
        x,y=radius*math.cos(az)*math.cos(pitch),radius*math.sin(az)*math.cos(pitch)
        z=target+radius*math.sin(pitch)
        cues.append(f'buggy_{frame:04},{x:.4f},{y:.4f},{z:.4f},{-math.degrees(pitch):.6f},{math.degrees(az)+180.:.6f},55,water')
    path.write_text('\n'.join(cues)+'\n')

def record(key,crew,tag,hz,width,seconds):
    folder=QA/key
    os.chdir(folder)
    save=folder/'Saved'
    directory=save/'Plates'/tag
    directory.mkdir(parents=True)
    seats=len(CREWS[crew].split('+'))
    plan(save/'Views'/(tag+'.csv'),round(hz*seconds))
    os.environ.update(NIGHT_WIDTH=str(width),NIGHT_HEIGHT=str(width*9//16),NIGHT_CRF='15',NIGHT_MIXDOWN='1')
    options=SimpleNamespace(name=tag,out=directory/'raw.mp4',rate=hz,switches=[
        '-NightFly','-NightCache='+tag,'-NightLimit=2000','-NoLoadingScreen',
        '-NightListen=60','-NightBounce='+tag,'-NightViews='+tag,'-NightStillLife',
        '-NightSeats='+str(seats),'-NightCrew='+str(seats),'-NightPaint=1','-NightRiders='+CREWS[crew]])
    n=plates.stream(directory,None,options,['-NightExercise=survey'])
    assert n==round(hz*seconds)
    log=(directory/'take.log').read_text()
    t=re.findall(r'Cabin shot (\d+)/\d+. (\d+) of (\d+). Steer ([-\d.]+). Speed ([-\d.]+)',log)
    assert len(t)>=n//12
    assert all(int(a)==int(b)==seats and abs(float(v))<5 for i,a,b,w,v in t)
    assert min(float(w)for i,a,b,w,v in t)<-.9 and max(float(w)for i,a,b,w,v in t)>.9
    assert 'Night mixer finished' in log
    print(key,tag,crew,n,flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('key')
    p.add_argument('--prepare',action='store_true')
    p.add_argument('--base')
    p.add_argument('--crew',choices=list(CREWS))
    p.add_argument('--out')
    p.add_argument('--hz',type=int,default=60)
    p.add_argument('--seconds',type=float,default=7.)
    p.add_argument('--width',type=int,default=1600)
    opt=p.parse_args()
    assert re.fullmatch('Cabin[0-9a-z]+',opt.key)
    if opt.base:assert re.fullmatch('Build[0-9a-z]+',opt.base)
    if opt.prepare:prepare(opt.key,opt.base)
    if opt.crew:
        assert opt.out and re.fullmatch('[a-z0-9]+',opt.out)
        record(opt.key,opt.crew,opt.out,opt.hz,opt.width,opt.seconds)
