#include "NightForge.h"
#include "NightStage.h"
#include "NightPilot.h"
#include "NightCanvas.h"
#include "Performer.h"
#include "ReefGeometry.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"

void UNightForge::ResetView()
{
    Zoom=1.f;
    Orbiting=false;
    StudyStyle=0;
    Turn=SampleRig && (SampleRig->IsHound() || SampleRig->IsSerpent())?52.f:21.f;
    Elevation=SampleRig && (SampleRig->IsOctopus() || SampleRig->IsCrawler() || SampleRig->IsRay())?29.f:9.f;
}

bool ANightStage::Fitting(ANightPilot* P)
{
    UNightForge* J=P->Forge;
    if(!J || !J->Studying || P->Modal!=ENightPopup::Production || !J->SampleRig || !J->SampleMesh ||
       P->StateOfPlay()->Phase==ENightPhase::Countdown)
    {
        if(Sample && Sample->GetSkinnedAsset())
        {
            Sample->SetHiddenInGame(true);
            Sample->SetMaterial(0,nullptr);
            Sample->SetSkinnedAssetAndUpdate(nullptr);
            Hero->SetHiddenInGame(false,true);
        }
        return false;
    }
    if(!Sample)
    {
        Sample=Reef::Make<UPoseableMeshComponent>(RootComponent);
        Sample->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Sample->SetGenerateOverlapEvents(false);
        Sample->SetCastShadow(true);
    }
    if(Sample->GetSkinnedAsset()!=J->SampleMesh)
    {
        Sample->SetSkinnedAssetAndUpdate(J->SampleMesh);
        Sample->SetHiddenInGame(false);
        Hero->SetHiddenInGame(true,true);
        if(Twin)Twin->SetHiddenInGame(true,true);
        Pedestals[1]->SetHiddenInGame(true,true);
    }
    auto* Mask=J->StudyStyle==2?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Zones.M_Zones")):nullptr;
    Sample->SetMaterial(0,Mask);

    const auto& R=*J->SampleRig;
    const FVector Size=J->Envelope.GetSize();
    const FVector Center=J->Envelope.GetCenter();
    const double Lift=R.IsHover()?R.NaturalLift():R.IsRay()?46.:0.;
    const FVector Origin(-Center.X,-Center.Y,Lift-J->Envelope.Min.Z);
    const double Height=Size.Z+Lift;
    const double Width=FMath::Max(Size.X,Size.Y);
    const double Tilt=J->Elevation;
    // Keep the model centred throughout a manual orbit. A long dragon's
    // geometric centre can be well behind the root of its skeleton.
    const double Range=FMath::Sqrt(FMath::Square(Size.X)+FMath::Square(Size.Y));
    const double Rad=FMath::DegreesToRadians(Tilt);
    const double Vertical=FMath::Max(Height,Height*FMath::Cos(Rad)+.74*Width*FMath::Sin(Rad));
    const double Span=FMath::Max(Vertical*1.37,Range*.97)/J->Zoom;
    int W=0,H=0;
    P->GetViewportSize(W,H);
    const double VH=FMath::Max(900.,1600.*FMath::Max(1,H)/FMath::Max(1,W));
    const double Fov=26.;
    const double Distance=Span*VH/900.*.5/(FMath::Tan(FMath::DegreesToRadians(Fov*.5))*9./16.);
    const double Scale=FMath::Max(1.,Distance/1240.);
    Cyclorama->SetRelativeScale3D(FVector(Scale));
    Cyclorama->SetRelativeLocation(FVector(0,0,16.*(Scale-1.)));
    auto* Pad=Pedestals[0].Get();
    Pad->SetRelativeLocation(FVector::ZeroVector);
    double Radius=FMath::Clamp(FMath::Max(Width*.565,Height*.54),79.,206.)/156.;
    Pad->SetRelativeScale3D(FVector(Radius,Radius,.83));
    Sample->SetRelativeLocationAndRotation(Origin,FRotator::ZeroRotator);
    const FVector Right=FRotationMatrix(FRotator(0,J->Turn+180.,0)).GetUnitAxis(EAxis::Y);
    Backdrop(true,Distance,P->Decor);
    Look(J->Turn,Tilt,Distance,FVector(0.,0.,Height*.51)-Right*(Span*.19),Fov);
    return true;
}

void Ink::FUI::InspectFitting()
{
    auto& J=*P.Forge;
    const auto& Rig=*J.SampleRig;
    Tap(TEXT("orbitfit"),L,Y0,R-L,Y1-Y0);
    Fade(L,Y0,617-L,Y1-Y0,Hue(0x0b112e,.88f),Tint(Night,0),true);
    Fade(L,Y1-180,R-L,180,Tint(Night,0),Hue(0x080d23,.81));

    if(J.StudyStyle==1 && P.Stage && P.Stage->Sample)
    {
        const FTransform Root=P.Stage->Sample->GetComponentTransform();
        const int Count=Rig.Names.Num();
        TArray<Point,TInlineAllocator<128>> Mark;
        Mark.SetNumZeroed(Count);
        int Selected=-1;
        double Near=22.;
        for(int I=0;I<Count;++I)
        {
            FVector At=Root.TransformPosition(FVector(Rig.Rest[I]));
            FVector2D Screen;
            if(!P.ProjectWorldLocationToScreen(At,Screen,true))continue;
            Mark[I]=(Screen-Base)/S;
            double D=(M-Mark[I]).Size();
            if(D<Near){Selected=I;Near=D;}
        }
        const int Head=Rig.Bone("head");
        for(int Pass=0;Pass<2;++Pass)
        for(int I=1;I<Count;++I)
        {
            const int Parent=Rig.Parents[I];
            Line(Mark[I],Mark[Parent],Pass?3.2:7.,Pass?(I==Selected?Lime:Sea):Tint(Night,.88f));
        }
        for(int I=0;I<Count;++I)
        {
            const double Radius=I==Selected?10.:I==Head || I==0?7.:4.4;
            Disk(Mark[I].X,Mark[I].Y,Radius+2.2,Night);
            Disk(Mark[I].X,Mark[I].Y,Radius,I==Selected?Lime:I==Head?Sun:Paper);
        }
        if(Selected>=0)
        {
            FString Name=Rig.Names[Selected].ToString();
            if(Rig.IsRay() && Name.StartsWith(TEXT("fin")))Name=TEXT("wing")+Name.Mid(3);
            const double W=Measure(Name,19,Bold).X+32.;
            const Point At=Mark[Selected];
            const double X=FMath::Min(At.X+22.,1571.-W);
            Box(X,At.Y-52,W,36,Night,10);
            Text(Name,X+W*.5,At.Y-34,19,Lime,Bold,Center);
        }
    }

    Sign(Lab,77,84,36,Sea);
    Text(TEXT("FITTING ROOM"),110,83,31,Sea,Tall);
    Text(Rig.Title.ToUpper(),55,167,77,Paper,Heavy,Left,483);
    // The flight skeleton serves rays, birds and bats. Use the motion
    // family here, since a freshly fitted skin has no house catalogue entry.
    const FString Form=Rig.IsRay()?TEXT("WINGED"):Rig.Kind.ToUpper();
    const FString Spec=FString::Printf(TEXT("%s   /   %d bones"),*Form,Rig.Names.Num());
    Text(Spec,60,228,22,Paper,Bold);
    const auto Size=J.Envelope.GetSize();
    FString Dimensions=FString::Printf(TEXT("%.0f cm tall   ·   %.0f cm wide"),Size.Z,Size.Y);
    if(Size.X>FMath::Max(Size.Y,Size.Z)*1.2)Dimensions+=FString::Printf(TEXT("   ·   %.0f cm long"),Size.X);
    Text(Dimensions,60,264,21,Soft,Normal,Left,498);
    const TCHAR* Labels[]={TEXT("Surface"),TEXT("Skeleton"),TEXT("Hit zones")};
    const ESign Icons[]={Eye,Dual,Target};
    for(int I=0;I<3;++I)
    {
        const FString Tag=FString::Printf(TEXT("fit.%d"),I);
        const double Y=332.+I*62.;
        const bool Active=I==J.StudyStyle;
        const C Color=Active?Night:Paper;
        Tap(Tag,59,Y,255,54);
        Box(59,Y,255,54,Active?Lime:Hot(Tag)?Hue(0x384d88):Tint(Night,.72),11);
        Sign(Icons[I],90,Y+27,24,Color);
        Text(Labels[I],119,Y+27,22,Color,Bold);
        if(Active)Sign(Check,284,Y+27,20,Color);
    }
    if(J.StudyStyle==2)
    {
        Disk(70,568,7,Hue(0x31caff));
        Text(TEXT("Body"),89,568,20,Paper,Bold);
        Disk(193,568,7,Sun);
        Text(TEXT("Critical"),212,568,20,Paper,Bold);
        Text(TEXT("Damage is calculated after filming."),60,608,18,Soft);
    }
    else
    {
        Text(J.StudyStyle?TEXT("Hover over a joint to see its name."):TEXT("Showing the fitted rest pose."),60,562,19,Soft);
    }
    Button(TEXT("back"),TEXT("PRODUCTION"),1294,53,250,58,false,Back);
    Text(TEXT("Drag to rotate    ·    Scroll to zoom"),962,790,19,Paper,Bold,Center);
    Button(TEXT("spin"),J.Orbiting?TEXT("Pause"):TEXT("Spin"),797,815,155,51,J.Orbiting,J.Orbiting?Pause:Play);
    Button(TEXT("resetfit"),TEXT("Reset"),967,815,155,51,false,Replay);
    Text(J.Line,60,801,20,Sea,Bold,Left,447);
    Box(60,836,412,8,Tint(Paper,.22),4);
    Box(60,836,412*FMath::Clamp(J.Progress,.01f,1.f),8,Lime,4);
    Text(FString::Printf(TEXT("%d%%"),FMath::RoundToInt(J.Progress*100)),489,840,19,Lime,Bold);
}
