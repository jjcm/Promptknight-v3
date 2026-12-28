#include "NightEvents.h"
#include "NightAtlas.h"
#include "NightPaving.h"
#include "NightRules.h"
#include "NightChest.h"
#include "NightFX.h"
#include "NightIsland.h"
#include "NightBotCrew.h"
#include "NightMode.h"
#include "NightFighter.h"
#include "NightSound.h"
#include "ReefGeometry.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/BoxComponent.h"

namespace NightExcursion
{
using namespace Reef;
FVector Convoy(double Distance,FVector& Aim)
{
    struct FLane
    {
        TArray<FVector2D> P=NightPaving::CaravanLoop();
        TArray<double> Arc;
        FLane()
        {
            Arc.Add(0);
            for(int I=0;I<P.Num();++I)Arc.Add(Arc.Last()+(P[I]-P[(I+1)%P.Num()]).Size());
        }
        V At(double D)const
        {
            const double T=FMath::Fmod(D+Arc.Last(),Arc.Last());
            int I=0,J=P.Num();
            while(J-I>1)
            {
                const int Mid=(I+J)/2;
                if(Arc[Mid]>T)J=Mid;
                else I=Mid;
            }
            const FVector2D C=FMath::Lerp(P[I],P[J%P.Num()],(T-Arc[I])/FMath::Max(.01,Arc[J]-Arc[I]));
            return ANightIsland::At(C.X,C.Y,6.);
        }
    };
    static const FLane Lane;
    if(Lane.Arc.Last()<100.){Aim=FVector::ForwardVector;return ANightIsland::At(0,0);}
    Aim=(Lane.At(Distance+143.)-Lane.At(Distance-143.)).GetSafeNormal();
    return Lane.At(Distance);
}

void Caravan(ANightMode& Host,FRandomStream& Random)
{
    using Kind=ENightEvent;
    FVector Axis;
    const double Init=Random.FRandRange(4900,21500);
    const auto Where=Convoy(Init,Axis);
    if(auto* Wagon=ANightEvent::Spawn(Host,Kind::Caravan,FTransform(Axis.Rotation(),Where),48,{},Init))
    {
        Wagon->Stow(Host,V(-160,0,88));
        if(Wagon->Reward)Wagon->Reward->Locked=!Host.Match->Practice;
        if(!Host.Match->Practice)NightBots::Escort(Host,Where,Axis,true);
    }
}

// A clear vertical column does not guarantee room to stand at the latch.
// Check an upright fighter at eight bearings. Leave a little headroom for
// the difference between sampled terrain and its collision mesh.
static bool CanCollect(UWorld& World,FVector Site)
{
    const auto Body=FCollisionShape::MakeCapsule(38.f,88.f);
    const FVector Latch=Site+FVector(0,0,55.);
    int Clear=0;
    for(int I=0;I<8;++I)
    {
        const FVector P=Site+FRotator(0,45.*I,0).Vector()*176.;
        const FVector Stand=ANightIsland::At(P.X,P.Y,110.);
        if(FVector::DistSquared(Stand,Latch)<FMath::Square(219.) &&
           !World.OverlapBlockingTestByChannel(Stand,FQuat::Identity,ECC_Pawn,Body) &&
           !World.LineTraceTestByChannel(Stand,Latch,ECC_Visibility))++Clear;
        if(Clear+7-I<6)return false;
    }
    return Clear>=6;
}

void Airdrops(ANightMode& Host,FRandomStream& Random)
{
    using Kind=ENightEvent;
    // Pick landing sites once, on the match host, from future safe circles.
    // The drop is visible for 23 seconds before the gold chest can open.
    constexpr int Times[]={48,145,241,337,415,502,578};
    for(int K=0;K<UE_ARRAY_COUNT(Times);++K)
    {
        const float Release=Host.Match->Practice?8.f+K*68.f:Times[K];
        const auto Eye=NightRules::Tide(Release+47.f,Host.Match->Seed);
        for(int I=0;I<47;++I)
        {
            const double R=Random.FRandRange(.14f,.79f)*Eye.Radius;
            const double A=Random.FRand()*2.*PI;
            const FVector2D Dot=Eye.Center+FVector2D(cos(A),sin(A))*R;
            const V P=ANightIsland::At(Dot.X,Dot.Y);
            if(P.Z<200. || NightReach::Clearance(Dot)<530 || NightReach::Trail(Dot)<374 ||
                ANightIsland::Normal(Dot.X,Dot.Y).Z<.972 || !Host.Match->Island->Room(P,275) ||
                Host.GetWorld()->SweepTestByChannel(P+V(0,0,136),P+V(0,0,18600),FQuat::Identity,
                        ECC_Visibility,FCollisionShape::MakeSphere(98.)) ||
                !CanCollect(*Host.GetWorld(),P))continue;
            ANightEvent::Spawn(Host,Kind::Airdrop,FTransform(FRotator(0,63.*K,0),P),K,P,Release);
            break;
        }
    }
}

static void SkyParcel(FReefMesh& M)
{
    // Scalloped, alternating canopy gores with a real vent and individual risers.
    constexpr int Lobes=16;
    const FPaint Rope(0xffeac7,.66),Cream(0xffffe0,.71,.21,.17),
        Gold(0xffbb19,.57,.05,.11),Ruby(0xfc3157,.53,.10,.12);
    for(int I=0;I<Lobes;++I)
    {
        auto P=[&](int K,int J)
        {
            const double Q=K/5.,A=UE_DOUBLE_TWO_PI*(I+Q)/Lobes,B=.10+1.35*J/10.;
            const double Puff=27.*sin(PI*Q)*sin(B);
            return V(cos(A)*(432.+Puff)*sin(B),sin(A)*(432.+Puff)*sin(B),487.+(230.+Puff)*cos(B)+Puff);
        };
        for(int K=0;K<5;++K)for(int J=0;J<10;++J)
        {
            const auto A=P(K,J),B=P(K+1,J),C0=P(K+1,J+1),D=P(K,J+1);
            const auto Tone=J==8 || I%4==0?Cream:I%2?Ruby:Gold;
            M.Quad(A,D,C0,B,Tone);
            M.Quad(B,C0,D,A,Tone);
        }
        V Tip=P(0,10);
        M.Rod(Tip,V(Tip.X>0?90.:-90.,Tip.Y>0?90.:-90.,113.),2.3,Rope,6);
        for(int I0=0;I0<10;++I0)M.Rod(P(0,I0),P(0,I0+1),2.7,Rope,5);
        for(int J=0;J<5;++J)M.Rod(P(J,10),P(J+1,10),2.6,Cream,6);
    }
}

static void Trolley(FReefMesh& M)
{
    const FPaint Teal(0x14727c,.31,.46),Shadow(0x18243e,.42,.33),Red(0xcc2842,.32,.4),
        Gold(0xffb348,.28,.75),Lime(0xf4ff80,.28,.25,1.25),Warm(0xd07738,.72),
        Cream(0xffedbe),Rubber(0x151627,.89);
    M.Box(V(0,0,55),V(332,144,22),Teal);
    M.Box(V(0,0,26),V(346,142,8),Shadow);
    for(int I=0;I<10;++I)M.Box(V(-76.,(I-4.5)*28.,81),V(250,13.6,5),I%2?FPaint(0x9f5037):Warm);
    M.Box(V(202,0,152),V(103,136,84),Red);
    M.Box(V(227,0,251),V(67,116,20),Shadow);
    M.Box(V(304,0,122),V(44,129,55),Teal);
    for(int I=-4;I<=4;++I)M.Box(V(349,I*12.,129),V(3.5,2.25,34),Gold);
    for(int S:{-1,1})
    {
        const auto Turn=FQuat(V::ForwardVector,UE_HALF_PI);
        M.Box(V(0,S*144.,68),V(335,4,6),Gold);
        M.Box(V(199,S*136.,180),V(88,4,41),Shadow);
        for(int I:{0,1})M.Box(V(199,S*142.,177+29.*I),V(93,4,2),Gold);
        M.Box(V(309,88.*S,167),V(39,36,15),Shadow);
        M.Globe(V(350,S*91.,156),V(5,23,13),Lime,12);
        for(int I:{-278,58})
        {
            const V Post(I,129.*S,82);
            M.Rod(Post,Post+V(0,0,234),7,Red);
            M.Drum(Post+V(0,0,48),10,96,Gold,10);
            M.Globe(Post+V(0,0,233),V(18),Gold,10);
            M.Drum(Post+V(0,0,159),13,22,Lime,10);
        }
        for(int I:{-233,-81,218})
        {
            const V Wheel(I,S*136.,54);
            M.Drum(Wheel,56,35,Rubber,24,Turn);
            M.Drum(Wheel+V(0,19*S,0),41,7,Red,24,Turn);
            M.Hoop(Wheel+V(0,24*S,0),39,4,Gold,24,6,Turn);
            M.Drum(Wheel+V(0,24*S,0),18,11,Gold,12,Turn);
            for(int K=0;K<6;++K)
            {
                const double A=K*PI/3.;
                M.Globe(Wheel+V(cos(A)*26.,S*26.,sin(A)*26.),V(4),Cream,6);
            }
            M.Hoop(Wheel,68,9,Teal,24,6,Turn,0.,PI);
        }
        if(S>0)for(int I=0;I<12;++I)
        {
            const double A=I*PI/12.,B=A+PI/12.;
            const V P(0,cos(A)*153.,sin(A)*72.+295.);
            const V Q(0,cos(B)*153.,sin(B)*72.+295.);
            M.Quad(P+V(-305,0,0),Q+V(-305,0,0),Q+V(97,0,0),P+V(97,0,0),I%3?Red:Cream);
            M.Quad(P+V(97,0,0),Q+V(97,0,0),Q+V(-305,0,0),P+V(-305,0,0),I%3?Red:Cream);
            M.Rod(P+V(97,0,0),Q+V(97,0,0),5,Gold);
            M.Rod(P+V(-305,0,0),Q+V(-305,0,0),5,Gold);
        }
    }
    M.Box(V(-337,0,64),V(8,141,8),Gold);
    for(int I:{-1,1})M.Box(V(-346,102.*I,56),V(5,28,10),FPaint(0xff2431,.24,.3,2));
    M.Rod(V(-44,0,358),V(-44,0,521),5,Gold);
    M.Globe(V(-44,0,521),V(14),Lime);
    M.Box(V(-108,0,468),V(69,3,36),Red);
    M.Box(V(-105,0,468),V(17,5,17),Lime,FQuat(V::RightVector,PI*.25));
}
}

void ANightEvent::Outpost()
{
    using namespace Reef;
    FReefMesh M;
    if(Kind==ENightEvent::Caravan)
    {
        Block(V(0,0,47),V(334,146,39));
        Block(V(207,0,165),V(112,135,84));
        Block(V(-104,0,319),V(202,144,26));
        if(LocalArt()){NightExcursion::Trolley(M);Draw(M);}
    }
    else
    {
        if(LocalArt())
        {
            NightExcursion::SkyParcel(M);
            Flag=Draw(M);
            FReefMesh Crate;
            const FPaint Bright(0xffa322,.445,.24,.15),Frame(0x1a4269,.39,.60);
            Crate.Box(V(0,0,55),V(87,87,55),Frame);
            Crate.Box(V(0,0,57),V(90,90,45),Bright);
            for(int Side:{-1,1})
            {
                Crate.Box(V(Side*58,0,58),V(7,93,56),Frame);
                Crate.Box(V(0,Side*58,58),V(93,7,56),Frame);
                Crate.Box(V(Side*91,0,58),V(5,21,21),FPaint(0xe12244),FQuat(V::ForwardVector,PI*.25));
            }
            Pivot=Draw(Crate);
        }
        SetActorHiddenInGame(true);
    }
}

void ANightEvent::Cargo(float Dt,float Clock)
{
    if(Kind==ENightEvent::Caravan)
    {
        if(HasAuthority() && Reward)
        {
            if(!Active && !Reward->Closed())
            {
                Active=true;
                Switched=Clock;
                ForceNetUpdate();
            }
            if(Reward->Locked)
            {
                const auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
                bool Guarded=false;
                if(Host)for(const auto& F:Host->Fighters)
                    if(IsValid(F) && F->IsGuard() && F->Standing() &&
                       FVector::DistSquared2D(F->GetActorLocation(),GetActorLocation())<FMath::Square(4000.))
                        Guarded=true;
                if(!Guarded && Clock>27.f)
                {
                    Reward->Locked=false;
                    Reward->ForceNetUpdate();
                }
            }
        }
        return;
    }
    const auto* S=GetWorld()->GetGameState<ANightState>();
    const float Age=(S->Practice?Clock:S->BattleSeconds())-Start;
    if(Age<0.f)return;
    if(!Arrived)
    {
        SetActorHiddenInGame(false);
        if(Age<23.f)
        {
            const float A=FMath::Clamp(Age/23.f,0.f,1.f);
            const double R=1.-A;
            SetActorLocation(Origin+FVector(1640.*R*cos(A*5),1090.*R*sin(A*8),17900.*R),false);
            if(Flag)Flag->SetRelativeRotation(FRotator(4.*sin(A*19),13.*cos(A*13),6.*cos(A*23)));
            if(!LastTick || LastTick<0.)
                GetWorld()->GetSubsystem<UNightSound>()->Event(ENightSoundEvent::Chute,GetActorLocation());
            LastTick=Age;
            return;
        }
        Arrived=true;
        SetActorLocation(Origin);
        if(Flag)Flag->SetVisibility(false);
        if(Pivot)Pivot->SetVisibility(false);
        if(HasAuthority() && !Reward)
        {
            auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
            if(Host)Stow(*Host,FVector(0,0,2),false);
        }
        if(Age<24.f && LocalArt())
        {
            GetWorld()->GetSubsystem<UNightSound>()->Event(ENightSoundEvent::DropLand,Origin);
            GetWorld()->GetSubsystem<UNightFX>()->Burst(Origin,FVector::UpVector,38,0xffcd78,355,7,.61f);
        }
    }
    if(Reward && !Reward->Closed() && HasAuthority())
    {
        Active=true;
        ForceNetUpdate();
    }
    if(Active){SetActorTickEnabled(false);return;}
    if(!LocalArt())return;
    EffectTime-=Dt;
    if(EffectTime<=0.)
    {
        EffectTime=.11;
        const double T=Age*2.5;
        const uint32 Color=Number%2?0xff495f:0x50dffc;
        GetWorld()->GetSubsystem<UNightFX>()->Spark(Origin+FVector(61,0,44),FVector(36.*cos(T),34.*sin(T),420.),
            Reef::Dye(Color,.73f),22.f,3.1f,83.f,.12f,26.f);
    }
}
