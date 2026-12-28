#include "NightStage.h"
#include "NightGarden.h"
#include "NightSeascape.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

using namespace Reef;
using namespace ShoalArt;

void ANightStage::BuildHarbor()
{
    Harbor=Make<USceneComponent>(RootComponent);
    Horizon(Harbor,true,.347f,-57.,.806f);
    auto* View=Make<USceneComponent>(Harbor);
    View->SetRelativeRotation(FRotator(0,-159,0));
    Islands(View,true);
    FPort Quay;
    FNursery Cove;
    auto* Scenery=Make<USceneComponent>(View);
    Scenery->SetRelativeLocation(V(0,0,-57));
    // Low tide. The lighthouse sits to the right of the figure with
    // separate islands behind it to keep the shoulders readable.
    auto Spit=[&](V Base,double Width,double Rise,int Sections)
    {
        FRandomStream Rand{int32(Width)};
        for(int I=0;I<Sections;I++)
        {
            double T=(I+.5)/Sections*2.-1.;
            V Pos=Base+V(Rand.FRandRange(-543,619),T*Width,-277.);
            double Height=Rise*(1.-.81*FMath::Square(T));
            Cove.Add("Gneiss",Pos,FQuat(V::UpVector,1.5+T),V(7.6,10.,(Height+282.)/148.));
            if(I%2==0)
            {
                Cove.Add("StonePine",Pos+V(0,0,Height+171.),T,1.74);
                Cove.Add("StonePine",Pos+V(-89.,263.,Height+97.),T+.68,2.25);
            }
        }
    };
    Spit(V(11000,2670,0),1370,542,7);
    Quay.Light(V(10610,2550,396),.553);
    Spit(V(14040,-2930,0),2260,659,9);
    Spit(V(21400,-6040,0),4900,1270,13);
    for(int K=-4;K<5;K++)
    {
        V Porch(12073+K*173.,-2718+K*342.,32.);
        Quay.Shell.Box(Porch,V(281.,211.,146.),FPaint(0x9f5466));
        Quay.Shell.Box(Porch+V(-283,0,44),V(4.,147.,57.),FPaint(0xffae56,.38,.24,2.63));
        for(int I=-2;I<=2;I++)
            Quay.Shell.Box(Porch+V(-289,I*61,44),V(5,7,63),FPaint(0x48283d));
        for(int S:{-1,1})
        {
            Quay.Shell.Box(Porch+V(0,S*118,222.),V(313.,132.,14.),FPaint(0x183350),
                           FQuat(V::ForwardVector,-S*.47));
            Quay.Wick(Porch+V(-322,S*157.,149.),24.);
        }
    }
    Quay.Skiff(V(7230,-659,0),1.18,.812,0xf75c42);
    Quay.Skiff(V(4871,1830,0),2.01,.82,0x258aae);
    Quay.Skiff(V(9047,-1778,0),2.18,.91,0x323e95);
    Cove.Add("Kingfisher",V(3520,908,-24.),1.92,.81);
    Cove.Add("Kingfisher",V(961,-380,-48.),.91,.8);
    // Submerged pilings, harbour lights and small warm points of reflected light.
    for(int K=-1;K<=1;K+=2)
    {
        for(int I=0;I<6;I++)
        {
            V P(445.+137*I,K*(356.+I*60.)-13.,-57.);
            Cove.Add("Piling",P,I*1.77,.91+.21*sin(I+K));
            if(I%3==0)Quay.Wick(P+V(0,0,164.+31.*sin(I+K)),15.);
            if(I==2)Cove.Add("Hawser",P+V(0,0,145.),.65,.64);
        }
    }
    Cove.Finish(Scenery,true);
    Quay.Render(Scenery);
    for(int K=0;K<3;K++)
    {
        auto* Layer=Make<USceneComponent>(View);
        Firelights[K]=Layer;
        FPort Glow;
        FRandomStream R(3661+7924*K);
        for(int J=0;J<38;J++)
        {
            double X=R.FRandRange(890,6410);
            double Depth=X+1030;
            double Y=R.FRandRange(-.38,.36)*Depth-101;
            double Z=R.FRandRange(-.039,.189)*Depth+76;
            if(Z<57 || FMath::Abs(Y/Depth-.065)<.051)continue;
            Glow.Wick(V(X,Y,Z),R.FRandRange(.0011,.0038)*Depth,J%3==0?0xff5c34:0xff9835,7);
        }
        Glow.Render(Layer);
    }
}

void ANightStage::Backdrop(bool Study,double Distance,double Time)
{
    if(!Camera || !Harbor)return;
    if(Harbor->IsVisible()==Study)
    {
        Harbor->SetVisibility(!Study,true);
        Cyclorama->SetVisibility(Study,true);
    }
    if(!Study)
    {
        for(int I=0;I<3;I++)
        {
            Firelights[I]->SetRelativeLocation(V(0,19.*sin(Time*.19+I),57.*sin(.224*Time+I*1.6)));
        }
    }
    auto& FX=Camera->GetCameraComponent()->PostProcessSettings;
    FX.bOverride_DepthOfFieldEnabled=true;
    FX.DepthOfFieldEnabled=!Study;
    FX.bOverride_DepthOfFieldFocalDistance=!Study;
    FX.bOverride_DepthOfFieldFstop=!Study;
    FX.bOverride_DepthOfFieldMinFstop=!Study;
    FX.bOverride_DepthOfFieldSensorWidth=!Study;
    FX.DepthOfFieldFocalDistance=Study?0:Distance;
    FX.DepthOfFieldFstop=2.32;
    FX.DepthOfFieldMinFstop=1.3;
    FX.DepthOfFieldSensorWidth=FMath::Clamp(Distance*.051,27.,106.);
    FX.BloomIntensity=Study?.32f:.365f;
}
