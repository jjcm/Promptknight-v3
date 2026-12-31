#include "NightFighter.h"
#include "NightFX.h"
#include "NightRules.h"
#include "Performer.h"
#include "ReefGeometry.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

namespace Medal
{
using namespace Reef;

void Build(UPerformer* Hero)
{
    // Size the plinth from the idle silhouette. A long tail needs room
    // behind the body, even when the pivot is directly under the shoulders.
    const auto& Rig=*Hero->Rig;
    FBox2D Footprint(ForceInit);
    for(FVector3f P:Rig.Victory.Idle.Points)Footprint+=FVector2D(P.X,P.Y);
    const FVector2D Mid=Footprint.bIsValid?Footprint.GetCenter():FVector2D::ZeroVector;
    double R=79.;
    for(FVector3f P:Rig.Victory.Idle.Points)
        R=FMath::Max(R,FVector2D::Distance(FVector2D(P.X,P.Y),Mid)*1.084+19.);
    R=FMath::Min(330.,R);
    const FVector O(Mid,0.);
    const FPaint Gold(0xf5ab3e,.23,.63,.245),Edge(0xffeb98,.24,.4,.713),Amber(0xc0702e,.39,.76,.13),
        Lamp(0xffce46,.22,.27,3.2),Hole(0x1b224b,.23,.47),Slate(0x363f69,.47,.41,.08);
    FReefMesh Disk;
    auto Rim=[&](double L,double H,double A,double B,FPaint Hue,int Steps=112)
    {
        Disk.Lathe(O,L,H,A*R,B*R,Hue,Steps);
    };
    Rim(-28,-23,.73,.96,Hole);
    Rim(-23,-20,.96,.97,Lamp);
    Rim(-20,-9,.97,1.,Amber);
    Rim(-9,-7,1.,1.,Edge);
    Rim(-7,-5,1.,1.,Hole);
    Rim(-5,-2,1.,1.013,Gold);
    Rim(-2,0,1.013,1.,Edge);
    Rim(0,0,1.,.94,Gold);
    Rim(0,0,.94,.928,Edge);
    Rim(0,0,.928,.919,Hole);
    Rim(0,0,.919,.906,Lamp);
    Rim(0,0,.906,.89,Hole);
    Rim(0,0,.89,.73,FPaint(0x354372,.45,.61,.09));
    Rim(0,0,.73,.723,Gold);
    Rim(0,0,.723,0.,Slate);
    for(int J=0;J<72;++J)
    {
        const double A=J*(2.*PI/72.);
        const V D(cos(A),sin(A),0),L(-sin(A),cos(A),0);
        if(J%9)
        {
            Disk.Lathe(O,.056,.056,.872*R,R*(J%3?.856:.813),J%3?FPaint(0x8596bc,.36,.44):Gold,2,A-.006,A+.006);
            continue;
        }
        Disk.Lathe(O,-17,-12,.994*R,1.007*R,Gold,8,A-.08,A+.08);
        Disk.Lathe(O,-16.3,-12.7,.995*R,1.009*R,Lamp,4,A-.048,A+.048);
        // Four-point enamel stars echo the title mark.
        const V Center=O+V(0,0,.12)+D*.808*R;
        for(int Leaf=0;Leaf<4;++Leaf)
        {
            auto Axis=[&](int I){return I%4==0?D:I%4==1?L:I%4==2?-D:-L;};
            const V U=Axis(Leaf),V0=Axis(Leaf+1);
            const double A0=Leaf%2?.078:.061,A1=Leaf%2?.061:.078;
            Disk.Quad(Center,Center+U*R*A0,Center+(U+V0)*.018*R,Center+V0*R*A1,Leaf<2?Edge:Gold);
        }
    }
    Disk.Render(Hero,TEXT("Enamel"),true);
}
}

float ANightFighter::CelebrationTime() const
{
    // Hold the last sightline for the slowed explosion before the iris.
    const auto* State=GetWorld()->GetGameState<ANightState>();
    const float Hold=State && State->Phase==ENightPhase::Results?State->FinalShot.SlowSeconds():0.f;
    return DownTime()-FMath::Max(FallSeconds(),.69f+Hold)-.46f;
}
void ANightFighter::Celebrate()
{
    if(OnPodium || !Winner)return;
    OnPodium=true;
    // The contest has ended. Only the local presentation moves. Preserve
    // the winning location in the world and on the replicated pawn.
    const FVector PlaceAt=GetMesh()->GetComponentLocation();
    const FVector Skyline(PlaceAt.X,PlaceAt.Y,FMath::Max(3270.,PlaceAt.Z+2060.));
    const double Angle=PlaceAt.Size2D()>2050.?FMath::RadiansToDegrees(atan2(PlaceAt.Y,PlaceAt.X)):37.;
    Body->SetWorldLocationAndRotation(Skyline,FRotator(0,Angle,0));
    if(!FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)return;
    Medal::Build(Body);
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())FX->Celebrate(Skyline+FVector(0,0,27));
}
