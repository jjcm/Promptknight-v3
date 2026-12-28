"""Instrument private Mac copies to measure the rendered light change on entry and exit.

Only the lens transform and FOV are fixed after CalcCamera. The character,
seat, post processing, viewport and E key handling continue through Unreal.
"""
import argparse, json, re, subprocess, hashlib, sys
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
QA=ROOT/'Saved/QA'
NAMES=['Snow','Buggy','Runner','Rover']
HEADER=r'''
#pragma once
#include "Camera/CameraTypes.h"

namespace NightMeter
{
    struct FStand
    {
        bool Active=false;
        FVector Eye=FVector::ZeroVector;
        FRotator Look=FRotator::ZeroRotator;
        float Fov=83.f;
    };
    inline FStand Stand;
    // The actual on-foot and in-car settings have already been written
    // when this scope ends. Do not copy any post-processing fields.
    struct FPosition
    {
        FMinimalViewInfo& Shot;
        ~FPosition()
        {
            if(!Stand.Active)return;
            Shot.Location=Stand.Eye;
            Shot.Rotation=Stand.Look;
            Shot.FOV=Stand.Fov;
            Shot.bConstrainAspectRatio=false;
            Shot.AspectRatioAxisConstraint=EAspectRatioAxisConstraint::AspectRatio_MaintainYFOV;
        }
    };
}
'''

PRACTICE=r'''
    if(FParse::Param(FCommandLine::Get(),TEXT("NightSeatMeter")))
    {
        using namespace NightMeter;
        const TCHAR* Labels[]={TEXT("Snow"), TEXT("Buggy"), TEXT("Runner"), TEXT("Rover")};
        // Visit parked vehicles before spawning a training buggy. Practice picks the nearest one.
        const int Index=(TestStep-2)/9,Phase=(TestStep-2)%9;
        const int Number=(Index+1)%CASES;
        if(Index==CASES)
        {
            if(Hero->Ride)return Fail(TEXT("Still seated"));
            Stand.Active=false;
            UE_LOG(LogTemp,Display,TEXT("Night light study passed"));
            TestStep=-1;
            FPlatformMisc::RequestExit(false);
            return;
        }
        auto Take=[&](const TCHAR* Id)
        {
            const FString Name=FString(Labels[Number])+TEXT("_")+Id;
            Capture(*Name);
            UE_LOG(LogTemp,Display,TEXT("Night exposure frame %s mounted %d time %.3f"),*Name,int(IsValid(Hero->Ride)),TestClock);
        };
        NextPhoto=TestClock+.47f;
        if(Phase==0)
        {
            Stand.Active=false;
            Map();
            if(Number==0)Tap(EKeys::Nine);
            else Invoke(Number==1?TEXT("visit_car"):Number==2?TEXT("visit_runner"):TEXT("visit_rover"));
            if(InputMap || Hero->Ride)return Fail(TEXT("Vehicle visit failed"));
            NextPhoto=TestClock+.95f;
        }
        else if(Phase==1)
        {
            auto* Car=ANightBuggy::Nearby(*Hero);
            if(!Car)return Fail(TEXT("No vehicle near foot"));
            FMinimalViewInfo Lens;
            Car->DriveView(FRotator(-11.,Car->GetActorRotation().Yaw,0.),Lens);
            Stand.Eye=Lens.Location;
            Stand.Look=Lens.Rotation;
            Stand.Fov=Lens.FOV;
            Stand.Active=true;
            NextPhoto=TestClock+1.f;
        }
        else if(Phase==2)Take(TEXT("Foot"));
        else if(Phase==3)
        {
            Tap(EKeys::E);
            if(!Hero->Ride)return Fail(TEXT("Did not board"));
            NextPhoto=TestClock+.1f;
        }
        else if(Phase==4){Take(TEXT("Early"));NextPhoto=TestClock+1.1f;}
        else if(Phase==5)Take(TEXT("Driver"));
        else if(Phase==6)
        {
            Tap(EKeys::E);
            if(Hero->Ride)return Fail(TEXT("Did not disembark"));
            NextPhoto=TestClock+.1f;
        }
        else if(Phase==7){Take(TEXT("Leave"));NextPhoto=TestClock+1.1f;}
        else Take(TEXT("Back"));
        ++TestStep;
        return;
    }
'''

def cp(source,dest):
    subprocess.run(['cp','-cR',str(source),str(dest)],check=True)

def prepare(version):
    assert version in ('316','319')
    old=version=='316'
    origin=QA/'Look316' if old else QA/'Build0319'
    target=QA/('Light'+version)
    target.mkdir()
    for name in ['Config','Source','PromptsNight.uproject','Content']:
        asset=origin/name
        cp(asset if asset.exists() else ROOT/name,target/name)
    (target/'Saved').mkdir()
    (target/'Tools').mkdir()
    cp(ROOT/'Tools/ue.sh',target/'Tools/ue.sh')
    code=target/'Source/PromptsNight'
    sources={}
    (code/'NightMeter.h').write_text(HEADER)
    for name,token,extra in [
        ('NightFighter.cpp','void ANightFighter::CalcCamera(float Dt,FMinimalViewInfo& View)\n{',
         '\n    NightMeter::FPosition FixedFrame{View};'),
        ('NightPracticeCheck.cpp','    NextPhoto=TestClock+Wait;\n    if(TestStep==2)',
         PRACTICE.replace('CASES',str(2 if old else 4)))]:
        file=code/name
        curr=file.read_text()
        sources[name]=hashlib.sha256(curr.encode()).hexdigest()
        assert curr.count(token)==1
        if 'Fighter' in name:
            curr=curr.replace(token,token+extra)
        else:
            curr=curr.replace(token,'    NextPhoto=TestClock+Wait;\n'+extra+'    if(TestStep==2)')
        curr=curr.replace('\n','\n#include "NightMeter.h"\n',1)
        file.write_text(curr)
    (target/'input.json').write_text(json.dumps(sources,indent=2)+'\n')
    print(target)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--prepare',choices=['316','319'],required=True)
    a=p.parse_args()
    prepare(a.prepare)
