#include "NightCanvas.h"
#include "NightPilot.h"
#include "NightStage.h"
#include "Performer.h"

// Evaluate the trajectory from the take itself, including frames before
// a seek. Never use render-time history, which changes when orbiting or
// playing in slow motion. Gameplay rehearsal uses the recorded IK poses.
bool UPerformer::JointTrail(int Joint,FName Take,float Seconds,float Cycle,TArray<FVector>& Path) const
{
    Path.Reset(21);
    const bool Tip=Joint==-2 && PropId()>=0;
    if(!Rig || (!Tip && !Space.IsValidIndex(Joint)) || Cycle<=0)return false;
    const bool Rehearsal=Take=="drive" || Take=="swing";
    const FNightTrack* Track=Rig->Find(Take);
    if(!Rehearsal && !Track)return false;
    const FVector Base=Tip?GetComponentTransform().InverseTransformPosition(Muzzle()):Space[Joint].GetLocation();
    Path.Add(Base);
    FNightFrame Sample;
    for(int Step=1;Step<=20;++Step)
    {
        const float T=Seconds-Step/60.f;
        if(Rehearsal)
        {
            if(T<0)break;
            const int A=FMath::FloorToInt(T*60.f);
            if(!Recorded.IsValidIndex(A+1))break;
            if(Tip && (!RecordedEquipment.IsValidIndex(A) || RecordedEquipment[A]!=PropId()))break;
            Sample=Recorded[A];
            Sample.Blend(Recorded[A+1],T*60.f-A);
        }
        else
        {
            if(T<0 && !Track->Loop)break;
            const float Phase=T/Cycle;
            Track->Sample(Phase,Sample);
            if(Take=="jump")Sample.Root.Z+=4.f*98.f*Phase*(1.f-Phase);
            if(Take=="fall" || Take=="glide")Sample.Root.Z+=Rig->FlightRoom();
        }
        if(Tip)
        {
            const FTransform Mount(FQuat(Sample.PropRotation),FVector(Sample.Prop),FVector(Sample.PropScale));
            // The sleeve extends during a swing. Use the length at
            // each past sample, including when seeking backwards.
            const FVector End=Take=="swing"?FVector(0.,0.,65.+Sample.Mechanism.X):Barrel;
            Path.Add(Mount.TransformPosition(End));
            continue;
        }
        FVector3f Delta=FVector3f::ZeroVector;
        for(int K=Joint;K>0;)
        {
            const int Parent=Rig->Parents[K];
            if(!Sample.Rotations.IsValidIndex(Parent) || Parent>=K)return false;
            Delta=Sample.Rotations[Parent].RotateVector(Delta+(Rig->Rest[K]-Rig->Rest[Parent]));
            K=Parent;
        }
        Path.Add(FVector(Delta+Sample.Root));
    }
    return true;
}

namespace Ink
{
void FUI::Skeleton()
{
    if(ReadOnly || !P.Stage || !P.Stage->Hero)return;
    const bool DualRig=P.TwoUp && UWardrobe::HasPair(P.StudioKey) && P.Stage->Twin;
    const int Total=DualRig?2:1;
    const double MinX=P.FullStage?L+21:375,MaxX=P.FullStage?R-21:1481;
    const double MinY=P.FullStage?Y0+42:153,MaxY=P.FullStage?Y1-86:752;
    auto Inside=[&](const Point& Pos)
    {
        return Pos.X>=MinX && Pos.X<=MaxX && Pos.Y>=MinY && Pos.Y<=MaxY;
    };
    auto Project=[&](FVector At,Point& Pos)
    {
        Point Pixel;
        if(!P.ProjectWorldLocationToScreen(At,Pixel,true))return false;
        Pos=(Pixel-Base)/S;
        return Inside(Pos);
    };
    const FName Name(*P.StudioClip);
    const auto* Track=P.Stage->Hero->Rig->Find(Name);
    const float Duration=Track?Track->Duration:12.f;
    UPerformer* Viewer[]={P.Stage->Hero.Get(),P.Stage->Twin.Get()};
    struct FPaint
    {
        Point Pos=Point::ZeroVector;
        bool Valid=false;
    };
    TArray<FPaint,TInlineAllocator<128>> Marks[2];
    double Closest=20.;
    for(int I=0;I<Total;++I)
    {
        auto* Model=Viewer[I];
        if(!Model || !Model->Rig)return;
        auto Body=Model->Skeleton();
        if(Body.Num()!=Model->Rig->Names.Num())return;
        Marks[I].SetNum(Body.Num());
        for(int J=0;J<Body.Num();++J)
        {
            auto& Mark=Marks[I][J];
            Mark.Valid=Project(Model->GetComponentTransform().TransformPosition(Body[J].GetLocation()),Mark.Pos);
            if(!Mark.Valid || P.Modal!=ENightPopup::None || P.MouseHold)continue;
            const double Gap=(M-Mark.Pos).Size();
            if(Gap<Closest){Closest=Gap;P.NearestJoint=Model->Rig->Names[J];}
        }
    }
    const FName MuzzleName(P.StudioClip==TEXT("swing")?TEXT("Maul tip"):TEXT("Muzzle"));
    for(int I=0;I<Total;++I)
    {
        Point End;
        if(Viewer[I]->PropId()>=0 && P.Modal==ENightPopup::None && !P.MouseHold && Project(Viewer[I]->Muzzle(),End))
        {
            const double Gap=(M-End).Size();
            if(Gap<Closest){Closest=Gap;P.NearestJoint=MuzzleName;}
        }
    }
    const bool Fixed=P.PinnedJoint!=NAME_None;
    const FName Selected=Fixed?P.PinnedJoint:P.NearestJoint;
    const auto Shade=Tint(Night,.84);
    bool Labeled=false;
    for(int I=0;I<Total;++I)
    {
        auto* Model=Viewer[I];
        const auto& Rig=*Model->Rig;
        const auto& Mark=Marks[I];
        const int Pick=Selected==MuzzleName && Model->PropId()>=0?-2:Rig.Bone(Selected);
        const int Head=Rig.Bone("head");
        const bool Meshy=Rig.Id.EndsWith(TEXT("_meshy"));
        const C Color=Meshy?Lilac:Sea;
        const bool Dense=DualRig || Rig.Names.Num()>42;
        for(int Pass=0;Pass<2;++Pass)
        for(int J=1;J<Mark.Num();++J)
        {
            const int K=Rig.Parents[J];
            if(!Mark[J].Valid || K<0 || !Mark[K].Valid)continue;
            Line(Mark[K].Pos,Mark[J].Pos,Pass?(Dense?2.1:2.85):(Dense?4.8:6.7),
                 Pass?(J==Pick?Lime:Color):Shade);
        }
        for(int J=0;J<Mark.Num();++J)
        {
            if(!Mark[J].Valid)continue;
            const double Size=J==Pick?7.:J==Head || J==0?5.8:Dense?2.8:3.8;
            const Point At=Mark[J].Pos;
            Disk(At.X,At.Y,Size+1.9,Night);
            Disk(At.X,At.Y,Size,J==Pick?Lime:J==Head?Sun:J==0?Color:Paper);
        }
        if(Model->PropId()>=0)
        {
            const auto& Held=Model->CurrentPose();
            Point Start,End;
            if(Project(Model->GetComponentTransform().TransformPosition(FVector(Held.Prop)),Start) &&
                Project(Model->Muzzle(),End))
            {
                Line(Start,End,5.,Night);
                Line(Start,End,2.,Sun);
                Disk(Start.X,Start.Y,6,Night);
                Disk(Start.X,Start.Y,4,Sun);
                Arc(End.X,End.Y,7.,Night,0,1,5.);
                Arc(End.X,End.Y,7.,Sun,0,1,2.6);
            }
        }
        if(Pick==INDEX_NONE)continue;
        TArray<FVector> Path;
        if(!Model->JointTrail(Pick,Name,P.StudioTime,Duration,Path))continue;
        Labeled=true;
        Point A;
        bool Valid=false;
        for(int J=Path.Num()-1;J>=0;--J)
        {
            Point B;
            const bool Visible=Project(Model->GetComponentTransform().TransformPosition(Path[J]),B);
            if(Valid && Visible)
            {
                const double FadeTo=1.-J/21.;
                Line(A,B,7.2*FadeTo,Tint(Night,.78));
                Line(A,B,4.*FadeTo,Tint(Lime,.87));
            }
            if(Visible)A=B;
            Valid=Visible;
        }
        if(Valid)
        {
            const auto& At=A;
            Disk(At.X,At.Y,9,Night);
            Disk(At.X,At.Y,6,Lime);
            Arc(At.X,At.Y,14,Lime,0,1,2.2);
        }
        const double Width=404.;
        const double CenterX=P.FullStage?(DualRig?(I?1172.:428.):800.):(DualRig?(I?1151.:622.):929.);
        const double X=CenterX-Width*.5;
        const double Y=P.FullStage?Y1-175.:843.;
        Box(X,Y,Width,51,Tint(Night,.91f),13);
        if(Fixed)Sign(Pin,X+23,Y+25,20,Lime);
        else Disk(X+23,Y+26,5.5,Lime);
        Text(Pick<0?MuzzleName.ToString():Rig.Names[Pick].ToString(),X+41,Y+25,19,Lime,Bold,Left,118);
        Text(FString::Printf(TEXT("Z  %.1f cm"),Path[0].Z),X+171,Y+25,17,Paper,Normal,Left,107);
        const FString Speed=Path.Num()>1?FString::Printf(TEXT("%.0f cm/s"),(Path[0]-Path[1]).Size()*60.):TEXT("Start");
        Text(Speed,X+Width-18,Y+25,18,Paper,Bold,Right,107);
    }
    if(!Labeled && !P.Showreel)
    {
        const double X=P.FullStage?800.:929.;
        const double Y=P.FullStage?Y1-151.:869.;
        const bool Armed=Viewer[0]->PropId()>=0;
        if(!P.FullStage)
            Text(Armed?TEXT("Click a joint or the muzzle to trace its path"):TEXT("Click a joint to trace its path"),
                 X-137,Y,18,Paper,Bold,Center);
        const double At=P.FullStage?X:X+235.;
        const double Half=Armed?151.:99.;
        Box(At-Half,Y-19,Half*2,38,Tint(Night,.76f),10);
        Disk(At-Half+21,Y,5,Sea);
        Text(TEXT("Joint"),At-Half+34,Y,17,Paper,Bold);
        Disk(At-Half+111,Y,5,Sun);
        Text(TEXT("Head"),At-Half+124,Y,17,Paper,Bold);
        if(Armed)
        {
            Arc(At-Half+202,Y,6,Sun,0,1,2.2);
            Text(MuzzleName.ToString(),At-Half+216,Y,17,Paper,Bold);
        }
    }
}
}
