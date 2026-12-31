#include "NightLineup.h"
#include "NightStage.h"
#include "NightCanvas.h"
#include "Wardrobe.h"
#include "Performer.h"
#include "NightBook.h"
#include "NightFracture.h"
#include "Camera/CameraActor.h"
#include "Components/PoseableMeshComponent.h"
#include "ReefGeometry.h"
#include "Engine/World.h"

bool ANightStage::LineUp(ANightPilot* Pilot)
{
    const FNightLineup Group(*Pilot);
    if(!Group.Count)
    {
        if(Grouped)
        {
            Grouped=false;
            Hero->SetRelativeScale3D(FVector::OneVector);
            Hero->SetHiddenInGame(false,true);
            for(auto& Guest:Guests)if(Guest)Guest->SetHiddenInGame(true,true);
            for(int I=1;I<4;++I)Pedestals[I]->SetHiddenInGame(true,true);
        }
        return false;
    }
    if(!Grouped)
    {
        Grouped=true;
        ClearProps();
        if(Twin)Twin->SetHiddenInGame(true,true);
        if(Sample)Sample->SetHiddenInGame(true);
        for(auto& Piece:Breakaway)if(Piece)Piece->SetHiddenInGame(true);
    }
    auto* Closet=GetWorld()->GetSubsystem<UWardrobe>();
    constexpr double Space=431.,Fov=31.,Az=21.,Tilt=3.2;
    const double Unit=Space/900.;
    int W=0,H=0;
    Pilot->GetViewportSize(W,H);
    const double Ratio=FMath::Clamp(double(FMath::Max(1,W))/FMath::Max(1,H),.6,4.1);
    const double Range=.5*Space*(16./9.)*FMath::Max(1.,16./(9.*Ratio))/FMath::Tan(Fov*PI/360.);
    const FRotator AxisView(-Tilt,Az+180.,0);
    const FVector Right=FRotationMatrix(AxisView).GetUnitAxis(EAxis::Y);
    const FVector Up=FRotationMatrix(AxisView).GetUnitAxis(EAxis::Z);
    const FVector Aim=Up*(135.*Unit)-Right*(294.*Unit);
    Backdrop(false,Range,Pilot->Decor);
    Look(Az,Tilt,Range,Aim,Fov);
    const FVector Eye=Camera->GetActorLocation()-GetActorLocation();
    for(int I=0;I<4;++I)
    {
        auto* Pad=Pedestals[I].Get();
        Pad->SetHiddenInGame(I>=Group.Count,true);
        if(I>=Group.Count)
        {
            if(I && Guests[I-1])Guests[I-1]->SetHiddenInGame(true,true);
            continue;
        }
        if(I && !Guests[I-1])Guests[I-1]=Reef::Make<UPerformer>(RootComponent);
        auto* Actor=I?Guests[I-1].Get():Hero.Get();
        const FVector Pos=Aim+Right*((Group.X(I)-800.)*Unit)-Up*((I?117.:149.)*Unit);
        const double Span=Group.Width()*(I?.872:.978);
        Pad->SetRelativeLocationAndRotation(Pos,FQuat::Identity);
        Pad->SetRelativeScale3D(FVector(Span*Unit/312.,Span*Unit/312.,.48));
        const bool Result=Group.Finished();
        const FString Skin=Result?Group.Results[I]->Skin:I?Group.Members[I]->Skin:Pilot->ActiveSkin();
        const auto* Local=!Result && !I && Pilot->Book?Pilot->Book->Find(Skin):nullptr;
        const int Grade=Result?(I?1:3):I?FNightLegacy::Trim(Group.Members[I]->Crowns):Local?Local->Trim():0;
        FinishDisc(I,Grade,Pilot->Decor);
        const bool Ready=!Skin.IsEmpty() && Closet->Loaded(Skin) &&
                         (Result || !I || Pilot->Service->HasSyncedSkin(Skin)) && Actor->Dress(Skin);
        if(Actor->bHiddenInGame==Ready)Actor->SetHiddenInGame(!Ready,true);
        if(!Ready)continue;
        Actor->ShowZones(false);
        const auto& Rig=*Actor->Rig;
        const double Width=Rig.SideMount() || Rig.IsCrawler()?Rig.Dimensions.GetMax()+34.:
            Rig.IsOctopus()?278.:Rig.IsHound()?144.:Rig.IsRay()?246.:FMath::Max(108.,double(Rig.Dimensions.Y)*.83);
        const double Height=Rig.Dimensions.Z+Rig.NaturalLift();
        const double Fit=Unit*FMath::Min((I?354.:422.)/FMath::Max(1.,Height),Span/Width);
        const double Turn=Result?(I?(Group.X(I)>1094.?17.:-17.):0.):
            I?Group.Members[I]->Turn.View(FPlatformTime::Seconds()):Pilot->Orbit;
        const double Facing=(Eye-Pos).Rotation().Yaw-Turn-2.8*FMath::Sin(Pilot->Decor*.64+I*2.4);
        Actor->SetRelativeScale3D(FVector(Fit));
        Actor->SetRelativeLocationAndRotation(Pos,FRotator(0,Facing,0));
        Actor->Pose("idle",FMath::Frac(Pilot->Decor*.39+I*.346));
        Actor->ShowGlider(false,0.,FVector::ZeroVector,false);
        Actor->Shade(nullptr);
    }
    return true;
}

bool Ink::FUI::PartyNames()
{
    const FNightLineup Group(P);
    if(!Group.Count || Group.Finished())return false;
    for(int I=0;I<Group.Count;++I)
    {
        const auto& Member=*Group.Members[I];
        const bool Lead=Member.Id==P.Service->Leader;
        const bool Ready=I?!Member.Skin.IsEmpty() && P.Service->HasSyncedSkin(Member.Skin):!P.ActiveSkin().IsEmpty();
        const C Tone=!I?Lime:Member.Ready?Sea:Paper;
        const double X=Group.X(I),Y=I?624.:649.;
        const double Width=FMath::Min(Group.Width()-12.,FMath::Max(123.,Measure(Member.Name,20,Bold).X+61.));
        const FString Who=TEXT("net.person.")+Member.Id;
        // Only the local pedestal starts a drag. Guest nameplates keep
        // their existing friend actions, even while the preview is loading.
        if(!I)Tap(TEXT("rotate"),X-.5*Group.Width(),129.,Group.Width(),Y-20.-129.);
        else Tap(Who,X-.5*Width,Y-20,Width,40);
        Cut(X-.5*Width,Y-20,Width,40,I && Hot(Who)?Hue(0x364876):Tint(Night,.91),6,6);
        Sign(Lead?Crown:!Ready?Clock:Member.Ready?Check:Player,X-.5*Width+23,Y,21,Lead?Sun:Tone);
        Text(Member.Name,X+14,Y,20,Tone,Bold,Center,Width-49);
        if(!Ready)Text(Member.Skin.IsEmpty()?TEXT("Choosing…"):TEXT("Loading…"),X,Y-70,18,Paper,Bold,Center,Width,1);
    }
    return true;
}
