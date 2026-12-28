#include "NightStage.h"
#include "NightCabin.h"
#include "NightMotorArt.h"
#include "NightTravelLab.h"
#include "Performer.h"
#include "NightSupport.h"

namespace
{
    USceneComponent* MakeLedge(USceneComponent* Parent,int Task)
    {
        using namespace Reef;
        const double H=NightTravelLab::Deck(Task);
        FReefMesh M;
        const FPaint Black(0x213151,.44,.56),Alloy(0xa5bfd0,.31,.7),Bolt(0x303647,.32,.73);
        const FPaint Lip(0x59d9cb,.25,.4,.2),Line(0xe1ff87,.32,.05,.4);
        M.Box(V(110,0,H*.5-4),V(108,95,H*.5-4),Black);
        for(int K=0;K<11;++K)
            M.Box(V(10.+20.*K,0,H-4.),V(9.82,98,4.),FPaint(K%3==0?0xac6a41:K%3==1?0xc78050:0xb57448,.82));
        M.Box(V(1.4,0,H-4.1),V(1.4,98,3.9),Lip);
        M.Box(V(2.5,0,H-10.),V(2.4,98,1.8),Bolt);
        for(int S:{-1,1})
        {
            const double Side=96.*S;
            M.Box(V(110,Side,4),V(110,2,4),Alloy);
            M.Box(V(110,Side,H-12),V(110,2,4),Alloy);
            for(int K=0;K<2;++K)
            {
                const double X=K==0?6.:214.;
                M.Box(V(X,Side,H*.5-4.),V(6.,2,H*.5-4),Alloy);
                for(double Z:{12.,H-19.})M.Rod(V(X,Side,Z),V(X,Side+S*3.,Z),2,Bolt,8);
            }
            // Inlaid chevrons and a 25 cm measuring scale on both sides.
            for(int K=1;K*25.<H-16.;++K)
            {
                const bool Major=!(K%2);
                M.Box(V(5,Side+2.1*S,25.*K),V(Major?5.:2.,.1,.57),Major?Line:Black);
            }
            for(int K=0;K<3;++K)
            {
                const double Z=H*.52+16.*(K-1);
                M.Rod(V(86,Side,Z-6),V(108,Side,Z+5),2.6,Lip,7);
                M.Rod(V(108,Side,Z+5),V(130,Side,Z-6),2.6,Lip,7);
            }
            M.Box(V(12,Side*.52,H+.03),V(2.6,35,.04),Line);
            M.Box(V(1.04,Side*.85,H*.5-7),V(1.,8,H*.5-11.),Bolt);
        }
        return M.Render(Parent);
    }
    void Hidden(USceneComponent* Part,bool Hide=true)
    {
        if(Part && Part->bHiddenInGame!=Hide)Part->SetHiddenInGame(Hide,true);
    }
}

void ANightStage::ClearProps()
{
    for(auto* Group:{Motors[0].Get(),Motors[1].Get()})Hidden(Group);
    for(auto& Item:Plinths)Hidden(Item);
}

void ANightStage::Props(int Slot,int Task,float Seconds,int Gun,FVector Origin,FRotator Facing,bool Inspect)
{
    using namespace Reef;
    const int Edge=NightTravelLab::Pull(Task)?Task-NightTravelLab::Step:-1;
    for(int K=0;K<3;++K)
    {
        auto& Shelf=Plinths[Slot*3+K];
        if(Edge!=K){Hidden(Shelf);continue;}
        if(!Shelf)Shelf=MakeLedge(RootComponent,Task);
        Shelf->SetRelativeLocationAndRotation(Origin,Facing);
        Hidden(Shelf,false);
    }
    auto& Motor=Motors[Slot];
    if(Task!=NightTravelLab::Buggy){Hidden(Motor);return;}
    constexpr int Paint=6;
    if(!Motor)
    {
        Motor=Make<USceneComponent>(RootComponent);
        FReefMesh Body,Wheel;
        NightMotorArt::Body(Body,Paint);
        FReefMesh FrameBar;
        NightMotorArt::Rollbar(FrameBar,Paint);
        Bars[Slot]=FrameBar.Render(Motor);
        Bonnets[Slot]=Body.Render(Motor);
        FReefMesh Bottom,Back;
        NightMotorArt::Upholstery(Bottom,Back,Paint);
        Cushions[Slot]=Bottom.Render(Motor);
        Backrests[Slot]=Back.Render(Motor);
        NightMotorArt::Handwheel(Wheel,Paint);
        Rims[Slot]=Wheel.Render(Motor);
        for(int K=0;K<4;++K)
        {
            FReefMesh Rubber;
            NightMotorArt::Wheel(Rubber,Paint,K%2?1:-1);
            Tyres[Slot*4+K]=Rubber.Render(Motor);
        }
    }
    const auto RigSample=NightTravelLab::At(Task,Seconds,Gun);
    const float Turn=RigSample.Pose.Wheel;
    Hidden(Motor,false);
    Hidden(Bonnets[Slot],Inspect);
    const auto* Driver=(Slot?Twin:Hero).Get();
    const auto& Fit=Driver && Driver->Rig?Driver->Rig->Seat:FNightSeatFit{};
    Fit.Place(Cushions[Slot],Backrests[Slot],Fit.LowBack?1.:0.,!Inspect);
    Hidden(Bars[Slot],Inspect || (Driver && Driver->Rig && NightSupport::FoldGuard(*Driver->Rig)));
    Motor->SetRelativeLocationAndRotation(Origin,Facing);
    Rims[Slot]->SetRelativeLocationAndRotation(NightCabin::Hub,NightCabin::Turn(Turn));
    for(int K=0;K<4;++K)
    {
        const FQuat TireAngle(V::UpVector,K<2?FMath::DegreesToRadians(Turn*24.):0.);
        auto* Tyre=Tyres[Slot*4+K].Get();
        Hidden(Tyre,Inspect);
        Tyre->SetRelativeLocationAndRotation(V(K<2?122.:-122.,K%2?87.:-87.,40.),
                                             TireAngle*FQuat(V::RightVector,-RigSample.WheelRoll));
    }
}
