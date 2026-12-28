#include "NightVictory.h"
#include "NightComposition.h"
#include "NightFighter.h"
#include "Performer.h"
#include "Components/RectLightComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"

namespace Victory
{
using V=FVector3f;
struct FDirection
{
    V Axis;
    V Point=V::ZeroVector;
    float Support=-MAX_flt;
    explicit FDirection(V In):Axis(In){}
};

static void Outline(const FNightRig& Rig,const FNightTrack& Clip,int Samples,FNightVictory::FOutline& Target)
{
    TArray<FDirection,TInlineAllocator<80>> Hull;
    Hull.Emplace(V::UpVector);
    Hull.Emplace(-V::UpVector);
    for(int At=0;At<12;++At)
    {
        float A=At*PI/6;
        for(float Z:{-2.1f,-.79f,-.31f,.0f,.53f,1.53f})Hull.Emplace(V(cos(A),sin(A),Z));
    }
    const auto& Mesh=Rig.Surface.Vertices;
    FNightFrame Pose;
    TArray<V,TInlineAllocator<128>> Position;
    TArray<FQuat4f,TInlineAllocator<128>> Turn;
    Position.SetNumUninitialized(Rig.Rest.Num());
    Turn.SetNumUninitialized(Rig.Rest.Num());
    const int Step=FMath::Max(1,Mesh.Num()/1880);
    for(int Frame=0;Frame<Samples;++Frame)
    {
        Clip.Sample(float(Frame)/(Samples-1),Pose);
        Position[0]=Pose.Root;
        Turn[0]=Pose.Rotations[0];
        for(int J=1;J<Rig.Rest.Num();++J)
        {
            int K=Rig.Parents[J];
            Turn[J]=(Turn[K]*Pose.Rotations[J]).GetNormalized();
            Position[J]=Position[K]+Turn[K].RotateVector(Rig.Rest[J]-Rig.Rest[K]);
        }
        for(int I=(Frame*71)%Step;I<Mesh.Num();I+=Step)
        {
            const auto& Vertex=Mesh[I];
            V P=V::ZeroVector;
            for(int K=0;K<4;++K)if(Vertex.Weight[K])
            {
                const int J=Vertex.Joint[K];
                P+=(Turn[J].RotateVector(Vertex.Bind-Rig.Rest[J])+Position[J])*float(Vertex.Weight[K]);
            }
            P/=255.f;
            for(auto& H:Hull)
            {
                const float U=V::DotProduct(H.Axis,P);
                if(U>H.Support)
                {
                    H.Support=U;
                    H.Point=P;
                }
            }
        }
    }
    for(auto& H:Hull)Target.Points.AddUnique(H.Point);
}
}

void FNightVictory::Bind(const FNightRig& Rig)
{
    if(const auto* Win=Rig.Find("win"))
    {
        Duration=Win->Duration;
        Victory::Outline(Rig,*Win,26,Action);
    }
    if(const auto* Loop=Rig.Find("idle"))
    {
        Victory::Outline(Rig,*Loop,9,Idle);
        Action.Points.Append(Idle.Points);
    }
}

FVector FNightVictory::FOutline::Compose(FRotator View,double Aspect) const
{
    if(Points.IsEmpty())return View.RotateVector(FVector(-440,-64,94));
    // Bounds on projected width and height translate to linear constraints
    // on the center and distance. Solve for the nearest admissible camera,
    // leaving the entire left card clear, including on a narrow display.
    constexpr double Frame=16./9.;
    const double H=FMath::Tan(FMath::DegreesToRadians(.5*Lens))/Frame;
    const double W=H*FMath::Min(Aspect,Frame);
    const double L=-.147*W,R=.836*W,B=-.668*H,T=.703*H;
    double MinY=-1.e6,MaxY=1.e6,MinZ=-1.e6,MaxZ=1.e6,Near=0.;
    const FQuat Camera=View.Quaternion();
    for(auto& Vert:Points)
    {
        const FVector P=Camera.UnrotateVector(FVector(Vert));
        MinY=FMath::Max(MinY,P.Y-R*P.X);
        MaxY=FMath::Min(MaxY,P.Y-L*P.X);
        MinZ=FMath::Max(MinZ,P.Z-T*P.X);
        MaxZ=FMath::Min(MaxZ,P.Z-B*P.X);
        Near=FMath::Max(Near,65.-P.X);
    }
    const double Arm=FMath::Max3((MinY-MaxY+8.)/(R-L),(MinZ-MaxZ+9.)/(T-B),Near);
    return Camera.RotateVector(FVector(-Arm,(MinY+MaxY-(L+R)*Arm)*.5,(MinZ+MaxZ-(B+T)*Arm)*.5));
}

FVector FNightVictory::Compose(FRotator View,double Aspect,double Elapsed) const
{
    const double Ease=FMath::SmoothStep(Duration*.86,Duration+1.25,Elapsed);
    return FMath::Lerp(Action.Compose(View,Aspect),Idle.Compose(View,Aspect),Ease);
}

void FNightFinishView::Illuminate(const ANightFighter& F,double Age,double Height)
{
    if(!FApp::CanEverRender())return;
    // The sun can be behind the champion or entirely blocked by a building.
    // Put the winner on a separate lighting channel for the portrait.
    if(!Key.IsValid())
    {
        TInlineComponentArray<UPrimitiveComponent*> Parts;
        F.GetComponents(Parts);
        for(auto* P:Parts)if(P->IsAttachedTo(F.Body))P->SetLightingChannels(true,true,false);
        auto Lamp=[&](FVector Location,FLinearColor Hue,float Width,float Size)
        {
            auto* L=NewObject<URectLightComponent>(F.Body.Get(),NAME_None,RF_Transient);
            L->SetupAttachment(F.Body);
            L->SetMobility(EComponentMobility::Movable);
            L->SetLightingChannels(false,true,false);
            L->SetRelativeLocation(FVector(0,0,Height)+Location);
            L->SetRelativeRotation((-Location).Rotation());
            L->SetSourceWidth(Width);
            L->SetSourceHeight(Size);
            L->SetLightColor(Hue);
            L->SetIntensityUnits(ELightUnits::Lumens);
            L->SetIntensity(0);
            L->SetAttenuationRadius(676);
            L->SetCastShadows(false);
            L->RegisterComponent();
            return L;
        };
        Key=Lamp({246,-131,131},{1,.81,.658},174,193);
        Edge=Lamp({-166,125,116},{.32,.777,1.},79,207);
        Fill=Lamp({183,184,54},{.69,.75,1.},211,164);
    }
    const double Grade=FMath::SmoothStep(.21,1.41,Age);
    Key->SetIntensity(69.*Grade);
    Edge->SetIntensity(35.*Grade);
    Fill->SetIntensity(22.*Grade);
}

void FNightFinishView::Present(const ANightFighter& F,double Age,FVector& Eye,FRotator& Face,float& Field)
{
    if(!F.Body || !F.Body->Rig)return;
    const auto& Rig=*F.Body->Rig;
    const UWorld* World=F.GetWorld();
    FVector2D Display(1600,900);
    if(auto* Viewport=World->GetGameViewport())Viewport->GetViewportSize(Display);
    const double Aspect=Display.Y>0.?FMath::Clamp(Display.X/Display.Y,.56,4.2):16./9.;
    const double Height=Rig.IsRay()?97.:Rig.NaturalLift()+Rig.Dimensions.Z*(Rig.IsHound()?.575:Rig.IsOctopus()?.449:.513);
    Illuminate(F,Age+1.1,Height);
    const FNightComposition Shot(Rig,Age,Aspect);
    const FQuat Facing=F.Body->GetComponentQuat();
    Eye=F.Body->GetComponentLocation()+Facing.RotateVector(Shot.Eye);
    Face=(Facing*Shot.Angle.Quaternion()).Rotator();
    Field=FNightVictory::Lens;
}
