#include "NightFX.h"
#include "NightFinale.h"
#include "NightProfiling.h"
#include "NightTile.h"
#include "NightRules.h"
#include "NightFighter.h"
#include "Components/PointLightComponent.h"
#include "ReefGeometry.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Actor.h"

using namespace Reef;

TStatId UNightFX::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UNightFX,STATGROUP_Tickables);
}
void UNightFX::Clear()
{
    for(auto& Piece:Salvage)if(auto* Part=Piece.Part.Get())Part->DestroyComponent();
    Salvage.Reset();
    Imprints.Clear();
    Combat.Reset();
    FlashTime=0.f;
    if(MuzzleLamp)MuzzleLamp->SetVisibility(false);
    if(Shards)Shards->ClearAllMeshSections();
    if(Light)Light->ClearAllMeshSections();
    Sprites.Reset();
    Falls.Reset();
    if(Glass)Glass->ClearAllMeshSections();
    if(HeroRound)HeroRound->ClearAllMeshSections();
    if(HeroLight)HeroLight->ClearAllMeshSections();
    ReelVisible=false;
}
void UNightFX::Deinitialize()
{
    Clear();
    Glass=nullptr;
    Shards=nullptr;
    Light=nullptr;
    Stage=nullptr;
    MuzzleLamp=nullptr;
    Super::Deinitialize();
}
void UNightFX::Spark(V Point,V Velocity,C Hue,float Size,float Duration,float Trail,float Drag,float Gravity)
{
    if(Sprites.Num()>1600 || !FApp::CanEverRender())return;
    Sprites.Add(FNightSpark{Point,Velocity,Hue,Size,Duration,0.f,Trail,Drag,Gravity});
}
void UNightFX::Treasure(V Point)
{
    // A fan of gold rising clear of the broken sill. Keep it on the same
    // budget as the normal impact sparks, even if several cases break.
    Burst(Point,V::UpVector,26,0xffb222,560,7.f,.54f);
    for(int I=0;I<15 && Sprites.Num()<1600;++I)
    {
        const double Angle=2.4*I;
        const double Side=210.+92.*(I%5);
        const V Speed=V(cos(Angle)*Side,sin(Angle)*Side,790.+(I%4)*140.);
        Sprites.Add(FNightSpark{Point,Speed,Dye(I%3?0xffac17:0xffed7e),I%3?15.f:27.f,.73f,0.f,.054f,.88f,1350.f,true});
    }
}

void UNightFX::Burst(V Point,V Normal,int Count,uint32 Color,float Spread,float Size,float Life)
{
    for(int I=0;I<Count;++I)
    {
        V Delta=(Style.VRand()+Normal*.83)*Style.FRandRange(.35f,1.14f)*Spread;
        Spark(Point+Delta*.018,Delta,Dye(Color,Style.FRandRange(.61,1)),Size*Style.FRandRange(.47,1.2),Life*Style.FRandRange(.68,1.41),.039,3.6,413);
    }
}
void UNightFX::Launch(int Gun,int Tier,int Variant,V From,V Aim,int Seed,float Cone,int Pellets)
{
    if(!FApp::CanEverRender())return;
    const uint32 Tint=Tier?NightRules::TierColor(Tier):NightRules::Color(Gun);
    Style.Initialize(Seed);
    const bool Heavy=Gun==NightRules::Shotgun || Gun==NightRules::Sniper;
    Combat.Eject(*GetWorld(),From,Aim,Gun,Variant,Seed);
    if(const auto* PC=GetWorld()->GetFirstPlayerController();PC && PC->PlayerCameraManager &&
        FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(),From)<FMath::Square(835.))
    {
        FlashAt=From+Aim*8.;
        FlashTime=Heavy?.094f:.078f;
    }
    const float Flash=Heavy?13.f:8.f;
    Spark(From,Aim*218.,Dye(Tier?Tint:0xffda77),Flash,.086,.043,2.,0.);
    Spark(From+Aim*4.,Aim*541.,Dye(0xfff8bb),Flash*.6,.052,.027,1.,0.);
    Burst(From,Aim,7,Tint,266,1.7,.133);
    Combat.Gunfire.Launch(Gun,Tier,Variant,From,Aim,Seed,Cone,Pellets);
}

void UNightFX::Impact(V At,V Normal,int Seed,ENightStrike Contact,bool Pellet)
{
    if(FApp::CanEverRender())Combat.Gunfire.Impact(At,Normal,Seed,Contact,Pellet);
}

void UNightFX::Step(const AActor& Source,V P,V Heading,float Speed,const FString& Kind,int Side,float Scale,bool Accent)
{
    if(Imprints.Press(GetWorld(),Source,P,Heading,Speed,Kind,Side,Scale))return;
    if(!Accent || Speed<240 || Style.FRand()>.79)return;
    bool Gentle=Kind==TEXT("ray") || Kind==TEXT("radial") || Kind==TEXT("hover") || Kind==TEXT("serpent");
    Burst(P+V(0,0,5),V::UpVector,Gentle?4:3,Gentle?0x42d6e5:0xffecae,77.,1.8,.21);
}
void UNightFX::Slide(AActor& Rider,V At,V Travel,const FHitResult& Floor,float Strength)
{
    if(!Floor.bBlockingHit || Floor.bStartPenetrating || Strength<.01f)return;
    const V Up=Floor.ImpactNormal;
    if(Up.Z<.43)return;
    const V Along=V::VectorPlaneProject(Travel.GetSafeNormal2D(),Up).GetSafeNormal();
    if(Along.IsNearlyZero())return;
    const V Across=Up^Along;
    At=V::PointPlaneProject(At,V(Floor.ImpactPoint),Up)-Along*8.;
    Strength*=FMath::Clamp(float(Travel.Size2D())/910.f,.12f,1.f);
    const bool Open=Cast<UNightTile>(Floor.GetComponent())!=nullptr;
    const float White=Open?Imprints.Glide(Rider,At,Along,Up,Strength):0.f;
    if(White<0.f)return;
    const auto Tint=FMath::Lerp(Dye(Open?0xe0b77e:0xfed087),Dye(0xd3f3ff),White);
    for(int Sign:{-1,1})
    {
        if(Style.FRand()>Strength*(.43f+.48f*White))continue;
        const V Side=Across*Sign;
        const V Site=At+Side*Style.FRandRange(6.f,16.f)+Up*4.;
        const V Velocity=Along*Style.FRandRange(-76.f,94.f)+Side*Style.FRandRange(32.f,127.f)+Up*Style.FRandRange(52.f,119.f);
        FLinearColor Chip=Tint;
        Chip.A=.43f+.28f*White;
        Spark(Site,Velocity,Chip,Style.FRandRange(.87f,1.84f),.216f,.021f,2.5f,515.f);
    }
}
void UNightFX::Land(V P)
{
    Burst(P+V(0,0,4),V::UpVector,16,0xffd780,164,4,.45);
}
void UNightFX::Celebrate(V At)
{
    for(int J=0;J<120;++J)
    {
        const double A=2*PI*Style.FRand();
        V D(cos(A),sin(A),0);
        V P=At+D*Style.FRandRange(24,64);
        V Vel=D*Style.FRandRange(48,445)+V(0,0,Style.FRandRange(89,965));
        C Tint=Dye(J%2?0xffde56:0xf8ffbe);
        Spark(P,Vel,Tint,Style.FRandRange(2,6),Style.FRandRange(.45,3.4),.019,1.12,373);
    }
}
void UNightFX::SafeFall(ANightFighter& Rider)
{
    if(!Falls.ContainsByPredicate([&](const FSafeFall& F){return F.Rider.Get()==&Rider;}))
        Falls.Add(FSafeFall{&Rider});
}

// Four tapered points and a white centre. Batch into the same additive
// mesh as the other particles, even for simultaneous squad dismounts.
static void Glint(FReefMesh& Mesh,V P,V Up,V Right,C Tint,float Alpha)
{
    const V Normal=(Up^Right).GetSafeNormal();
    const int J=Mesh.P.Num();
    Mesh.Vertex(P,Normal,FPaint(C(1.f,1.f,1.f,Alpha)));
    const V Tip[]={Up,Right,-Up,-Right};
    for(int I=0;I<4;++I)
    {
        const V A=Tip[I],B=Tip[(I+1)%4];
        Tint.A=Alpha*.36f;
        Mesh.Vertex(P+A,Normal,FPaint(Tint));
        Tint.A=Alpha;
        Mesh.Vertex(P+(A+B)*.23,Normal,FPaint(Tint));
    }
    for(int I=0;I<8;++I)Mesh.Tri(J,J+1+I,J+1+(I+1)%8);
    // Soft coloured glow behind the core keeps it visible in bright snow.
    Tint.A=Alpha*.56f;
    Mesh.Vertex(P,Normal,FPaint(Tint));
    Tint.A=0.f;
    for(V Axis:Tip)Mesh.Vertex(P+Axis*1.38,Normal,FPaint(Tint));
    for(int I=0;I<4;++I)Mesh.Tri(J+9,J+10+I,J+10+(I+1)%4);
}
void UNightFX::Tick(float Dt)
{
    NIGHT_TIMED_SCOPE(FX);
    if(!FApp::CanEverRender())return;
    auto* W=GetWorld();
    Imprints.Tick(W,Dt);
    if(!Salvage.IsEmpty() && !W->bIsTearingDown)Debris(Dt);
    const auto* Replay=W->GetGameState<ANightState>();
    const float Clip=Replay?Replay->ReplayAge():-1.f;
    if((Clip<0.f && !ReelVisible && Sprites.IsEmpty() && Falls.IsEmpty() && !Combat.Live() && FlashTime<=0.f &&
        (!MuzzleLamp || !MuzzleLamp->IsVisible())) || W->bIsTearingDown)return;
    // Slow only local effects. Preserve network clocks, gameplay and input.
    if(const auto* State=W->GetGameState<ANightState>();State && State->Phase==ENightPhase::Results)
    {
        const float Age=NightRules::Now(W)-State->Started-State->FinalShot.SlowSeconds();
        if(Age>=0.f && Age<.83f)Dt*=.21f+.79f*FMath::SmoothStep(.34f,.83f,Age);
    }
    auto* PC=W->GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager)return;
    if(!IsValid(Glass))
    {
        Stage=W->SpawnActor<AActor>();
        auto* Root=NewObject<USceneComponent>(Stage,NAME_None,RF_Transient);
        Stage->SetRootComponent(Root);
        Root->RegisterComponent();
        Glass=Make<UProceduralMeshComponent>(Root);
        Glass->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Glass->SetCastShadow(false);
        Shards=Make<UProceduralMeshComponent>(Root);
        Light=Make<UProceduralMeshComponent>(Root);
        for(auto* Layer:{Shards.Get(),Light.Get()})
        {
            Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Layer->SetCastShadow(false);
            Layer->SetReceivesDecals(false);
            Layer->SetGenerateOverlapEvents(false);
        }
        Light->SetTranslucentSortPriority(2);
    }
    if(Clip>=0.f)
    {
        if(!IsValid(HeroRound))
        {
            HeroRound=Make<UProceduralMeshComponent>(Stage->GetRootComponent());
            HeroLight=Make<UProceduralMeshComponent>(Stage->GetRootComponent());
            for(auto* Layer:{HeroRound.Get(),HeroLight.Get()})
            {
                Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Layer->SetCastShadow(false);
                Layer->SetReceivesDecals(false);
                Layer->SetGenerateOverlapEvents(false);
            }
            HeroLight->SetTranslucentSortPriority(4);
        }
        NightFinale::Draw(Replay->FinalShot,Clip,HeroRound,HeroLight);
        ReelVisible=true;
    }
    else if(ReelVisible)
    {
        if(HeroRound)HeroRound->ClearAllMeshSections();
        if(HeroLight)HeroLight->ClearAllMeshSections();
        ReelVisible=false;
    }
    if(FlashTime>0.f)
    {
        if(!MuzzleLamp)
        {
            MuzzleLamp=Make<UPointLightComponent>(Stage->GetRootComponent());
            MuzzleLamp->SetCastShadows(false);
            MuzzleLamp->SetAttenuationRadius(258.f);
            MuzzleLamp->SetLightColor(Dye(0xffb756));
            MuzzleLamp->SetSourceRadius(15.f);
        }
        MuzzleLamp->SetWorldLocation(FlashAt);
        MuzzleLamp->SetVisibility(true);
        MuzzleLamp->SetIntensity(4200.f*FMath::Square(FlashTime/.094f));
        FlashTime-=Dt;
    }
    else if(MuzzleLamp && MuzzleLamp->IsVisible())MuzzleLamp->SetVisibility(false);
    if(Combat.Live())Combat.Draw(W,Dt,Shards,Light);
    if(Sprites.IsEmpty() && Falls.IsEmpty())return;
    FReefMesh M;
    const V Eye=PC->PlayerCameraManager->GetCameraLocation();
    const FRotationMatrix Basis(PC->PlayerCameraManager->GetCameraRotation());
    V Up=Basis.GetUnitAxis(EAxis::Z);
    V Right=Basis.GetUnitAxis(EAxis::Y);
    for(int K=Falls.Num()-1;K>=0;--K)
    {
        FSafeFall& F=Falls[K];
        const auto* Rider=F.Rider.Get();
        if(!Rider || !Rider->CableJump || !Rider->Standing() || Rider->Zipline() || Rider->Ride || Rider->Gliding)
        {
            Falls.RemoveAtSwap(K,1,EAllowShrinking::No);
            continue;
        }
        // Keep the stars in the rider's frame, even at terminal velocity.
        // Staggered fades hide the wrap as each rises from feet to shoulders.
        F.Age+=Dt;
        const V At=Rider->GetActorLocation();
        const double Distance=V::Dist(At,Eye);
        if(Distance>6500. || Distance<75.)continue;
        const float Flash=FMath::Max(0.f,1.f-F.Age*2.5f);
        for(int I=0;I<14;++I)
        {
            const float T=FMath::Frac(I*.619f+F.Age*(1.11f+.117f*(I%4)));
            const float Pulse=FMath::Square(FMath::Sin(PI*T));
            const double Angle=I*1.3464+F.Age*(I%2?1.8:-1.5);
            const double Radius=56.+(I%3)*12.+12.*T;
            const V P=At+V(Radius*cos(Angle),Radius*sin(Angle),-111.+207.*T);
            const double Size=(6.4+I%5)*(.44+.56*Pulse)*(1.+.27*Flash);
            // Leave a clear circle around the reticle while firing in the air.
            const V Offset=P-Eye;
            const double Gap=FVector2D(Offset|Right,Offset|Up).SizeSquared()/FMath::Max(1.,Offset.SizeSquared());
            const float Opacity=Pulse*FMath::SmoothStep(.036*.036,.083*.083,Gap);
            if(Opacity>.01f)Glint(M,P,Up*Size,Right*(Size*.76),Dye(I%3?0x50f4ff:0xffd05c),Opacity);
        }
    }
    for(int K=Sprites.Num()-1;K>=0;--K)
    {
        auto& S=Sprites[K];
        if(S.Age>S.Life){Sprites.RemoveAtSwap(K,1,EAllowShrinking::No);continue;}
        const float Fade=1.f-S.Age/S.Life;
        V P=S.At;
        V D=S.V*S.Tail;
        double Width=S.Width*(.38+.62*Fade);
        double Meters=(P-Eye).Size()*.01;
        Width*=FMath::Lerp(.34,1.,FMath::SmoothStep(1.2,5.,Meters));
        V Ax=Width*Up,Lat=Right*Width;
        if(D.SizeSquared()>Width*Width)
        {
            V N=(D^(P-Eye)).GetSafeNormal();
            if(!N.IsNearlyZero())Lat=N*Width;
            Ax=D.GetSafeNormal()*Width;
        }
        C Color=S.Color;
        Color.A*=Fade*FMath::Lerp(.24,1.,FMath::SmoothStep(1.5,5.4,Meters));
        if(S.Star)
        {
            const double Scale=Width*(1.15+.33*FMath::Sin(23.*S.Age));
            Glint(M,P,Up*Scale*1.45,Right*Scale,Color,Color.A);
            Lat*=.27;
            Ax*=.27;
        }
        auto Facet=[&](V A,V B,V C0,float A0,float A1,float A2)
        {
            int J=M.P.Num();
            for(auto E:{TPair<V,float>{A,A0},TPair<V,float>{B,A1},TPair<V,float>{C0,A2}})
            {
                C Lit=Color;
                Lit.A*=E.Value;
                M.Vertex(E.Key,Up,FPaint(Lit));
            }
            M.Tri(J,J+1,J+2);
        };
        // A feathered core leaves the sight picture clear on a close hit.
        V Center=P-D*.21;
        V A=P+Ax,B=P-D-Ax;
        for(double Q:{-1.,1.})
        {
            V Tip=Center+Lat*Q;
            Facet(A,Tip,Center,0,0,1);
            Facet(B,Center,Tip,0,1,0);
        }
        S.At+=S.V*Dt;
        S.V*=FMath::Exp(-S.Drag*Dt);
        S.V.Z-=S.Gravity*Dt;
        S.Age+=Dt;
    }
    if(!M.P.IsEmpty())M.Section(Glass,0,TEXT("Add"));
    else Glass->ClearAllMeshSections();
}
