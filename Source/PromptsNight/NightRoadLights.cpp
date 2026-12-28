#include "NightBuggy.h"
#include "NightCabin.h"
#include "NightWeather.h"
#include "NightMotorArt.h"
#include "ReefGeometry.h"
#include "Components/SpotLightComponent.h"

namespace
{
using V=FVector;
struct FLampMount
{
    V Head,Tail;
    double Lens,Ruby;
    static FLampMount Fit(bool Special,int Seats)
    {
        if(Special)
        {
            if(Seats==4)return {{271.,80.,88.},{-286.,116.,101.},8.,4.2};
            if(Seats==2)return {{175.5,141.,82.},{-186.,50.,80.},8.1,4.7};
            return {{161.5,36.,79.},{-176.,15.,93.},6.4,3.8};
        }
        const auto Bay=NightCabin::Chassis(Seats,Seats-1);
        const double Spacing=Seats==1?15.:15.*(1.+Bay.Y/17.);
        return {{185.+NightCabin::Chassis(Seats,0).X,Spacing,84.},{-169.+Bay.X,79.+Bay.Y,93.3},5.,4.8};
    }
};
}

void ANightBuggy::RoadLights(float Dt,double Distance,bool Show)
{
    using namespace Reef;
    const bool Driven=HasDriver() && Show && HP>0 && Distance<17600.;
    const bool Braking=Driven && ((Pedals&Brake)!=0 || ((Pedals&Back)!=0 && Pace>5.));
    if(Driven && (LightCheck-=Dt)<=0.f)
    {
        const auto Sky=NightWeather::At(GetWorld(),GetActorLocation());
        Dusk=Sky.Daylight<.65f || Sky.Fog>.42f || Sky.Rain>.32f || Sky.Dust>.31f || Sky.Snow>.4f;
        LightCheck=.54f;
    }
    if(!Driven)LightCheck=0;
    const bool Lit=Driven && Dusk;
    const auto Feet=FLampMount::Fit(Edition,Capacity);
    const bool Pool=Lit && Distance<4590.;
    if(Pool && !Beams)
    {
        Beams=Make<USpotLightComponent>(Paint);
        Beams->SetCastShadows(false);
        Beams->SetSourceRadius(30.f);
        Beams->SetAttenuationRadius(2350.f);
        Beams->SetInnerConeAngle(16.f);
        Beams->SetOuterConeAngle(34.f);
        Beams->SetIntensity(68000.f);
        Beams->SetLightColor(Dye(Edition?0xfff6df:0xffe2ac));
        Beams->SetRelativeLocationAndRotation(V(Feet.Head.X+5.,0,Feet.Head.Z),FRotator(-7.,0,0));
    }
    if(Beams && Beams->IsVisible()!=Pool)Beams->SetVisibility(Pool);
    const int State=int(Driven)+int(Lit)*2+int(Braking)*4;
    if(State==Lamps)return;
    Lamps=State;
    if(RunningLights)RunningLights->SetVisibility(Driven);
    if(!Driven)return;
    FReefMesh Light;
    for(int Side:{-1,1})
    {
        const V Mirror(1.,Side,1.);
        const V Tail=Feet.Tail*Mirror;
        const double R=Feet.Ruby;
        Light.Globe(Tail,V(.56*R,R,R),Dye(Braking?0xff543a:0xff102d,Braking?1.f:.38f),10);
        if(Braking)Light.Globe(Tail,V(R,R,R)*1.7,Dye(0xff431d,.12f),10);
        if(!Lit)continue;
        auto Beam=[&](V At,double Size)
        {
            Light.Globe(At,V(.45,1.,1.)*Size,Dye(0xfff3c4),12);
            Light.Globe(At+V(2,0,0),V(1.2,1.,1.)*Size*1.85,Dye(0xffea93,.112f),10);
        };
        Beam(Feet.Head*Mirror,Feet.Lens);
        if(Edition && Capacity==4)Beam(V(292.,Side*30.,128.5),5.6);
    }
    if(!RunningLights)RunningLights=Light.Render(Paint,TEXT("Add"),false);
    else Light.Section(RunningLights,0,TEXT("Add"));
}

void ANightBuggy::Crumple(double Distance)
{
    if(Distance>11100.)return;
    const int Level=HP<MaxHP*.17f?3:HP<MaxHP*.38f?2:HP<MaxHP*.68f?1:0;
    if(Crushed==Level)return;
    // Rebuild only on a visible change of damage band. A repaired car
    // returns to its as-built mesh without accumulating visual deformation.
    Crushed=Level;
    Reef::FReefMesh Shell;
    if(Edition)NightMotorArt::SpecialBody(Shell,Livery,Capacity);
    else NightMotorArt::Body(Shell,Livery,Capacity);
    const double Bow=NightCabin::Chassis(Capacity,0).X;
    const double Stern=NightCabin::Chassis(Capacity,Capacity-1).X;
    for(int K=0;K<Shell.P.Num() && Level;++K)
    {
        auto& P=Shell.P[K];
        const double Run=FMath::Max(P.X-Bow,Stern-P.X);
        const double Edge=FMath::SmoothStep(92.,179.,Run);
        if(Edge<=0.)continue;
        const double Wave=.5+.29*sin(P.Y*.12+P.X*.09)+.21*cos(P.Z*.26-P.Y*.04);
        // Keep the lenses aligned with their emissive counterparts.
        const double Dent=Edge*Level*(1.-FMath::SmoothStep(38.,71.,P.Z));
        P.X+=(P.X>0.?-1.:1.)*Dent*(1.4+2.35*Wave);
        P.Z-=Dent*(Wave*2.77-1.05);
        const double Grime=FMath::Clamp(Edge*Level*(.05+.29*Wave),0.,.85);
        auto& Tone=Shell.Colors[K];
        Tone=FMath::Lerp(Tone,Reef::Dye(0x21182a,Tone.A),float(Grime));
    }
    Shell.Section(Paint,0,TEXT("Enamel"));
}
