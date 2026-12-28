#include "NightFX.h"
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
    if(Glass)Glass->ClearAllMeshSections();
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
void UNightFX::Burst(V Point,V Normal,int Count,uint32 Color,float Spread,float Size,float Life)
{
    for(int I=0;I<Count;++I)
    {
        V Delta=(Style.VRand()+Normal*.83)*Style.FRandRange(.35f,1.14f)*Spread;
        Spark(Point+Delta*.018,Delta,Dye(Color,Style.FRandRange(.61,1)),Size*Style.FRandRange(.47,1.2),Life*Style.FRandRange(.68,1.41),.039,3.6,413);
    }
}
void UNightFX::Launch(int Gun,int Tier,int Variant,V From,V Aim,int Seed)
{
    if(!FApp::CanEverRender())return;
    const uint32 Tint=Tier?NightRules::TierColor(Tier):NightRules::Color(Gun);
    const auto Flight=NightRules::Flight(Gun,Variant);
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
    if(Sprites.Num()>1598)return;
    for(int Layer=0;Layer<2;++Layer)
    {
        Spark(From,Aim*Flight.Speed,Dye(Layer?0xfffee8:Tint,Layer?.91f:.65f),
            (Heavy?1.84f:1.32f)*(Layer?.58f:1.f),Flight.Lifetime(),Layer?.0027f:.0052f,0,Flight.Gravity);
        Sprites.Last().Tracer=Seed?Seed:1;
    }
}

void UNightFX::Impact(V At,V Normal,int Seed,ENightStrike Contact)
{
    Sprites.RemoveAllSwap([&](const FNightSpark& S){return S.Tracer==(Seed?Seed:1);},EAllowShrinking::No);
    Style.Initialize(Seed);
    if(Contact==ENightStrike::Body || Contact==ENightStrike::Air)return;
    if(Contact==ENightStrike::Metal)Burst(At+Normal*2.,Normal,12,0xffce7b,463,1.64,.25);
    else if(Contact==ENightStrike::Panel)Burst(At+Normal*2.,Normal,4,0xffc27a,288,1.2,.14);
    if(const auto* PC=GetWorld()->GetFirstPlayerController();PC && PC->PlayerCameraManager &&
        FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(),At)<FMath::Square(19800.))
        Combat.Strike(At,Normal,Contact,Seed);
}

void UNightFX::Shot(int Gun,int Tier,V From,V To,V Normal,int Seed,bool Solid,bool Hit)
{
    const uint32 Tint=Tier>0?NightRules::TierColor(Tier):NightRules::Color(Gun);
    Style.Initialize(Seed);
    const V Delta=To-From;
    const V Aim=Delta.GetSafeNormal();
    const bool Loud=Gun==NightRules::Shotgun || Gun==NightRules::Sniper;
    const float Flash=Loud?13:8;
    Spark(From,Aim*218.,Dye(Tier>0?Tint:0xffda77),Flash,.086,.043,2.,0.);
    Spark(From+Aim*4.,Aim*541.,Dye(0xfff8bb),Flash*.6,.052,.027,1.,0.);
    Burst(From,Aim,7,Tint,266,1.7,.133);
    const float Time=.078f;
    Spark(To,V::ZeroVector,Dye(Tint,.9),Loud?3.3:1.84,Time,0,0,0);
    // A full bright segment fades to a narrow line. Encode its extent as a
    // negative trail so the endpoints remain pinned as the light decays.
    Spark(To,Delta,Dye(Tint,.89),Loud?2.35:1.12,Time,-1,0,0);
    Spark(To,Delta,Dye(0xfffee8),Loud?1.2:.66,.056,-1,0,0);
    if(Gun==NightRules::Shotgun)
    {
        for(int K=0;K<6;++K)
        {
            V Travel=Style.VRandCone(Aim,.048)*FMath::Min(2310.,Delta.Size());
            Spark(From+Travel,Travel,Dye(Tier>0?Tint:0xffb091,.62f),.69,.07,-1,0,0);
        }
    }
    if(Solid && !Hit)Burst(To+Normal*2.,Normal,10,0xffce7b,387,1.76,.29);
}
void UNightFX::Step(V P,V Heading,float Speed,const FString& Kind,int Side,float Scale,bool Accent)
{
    if(Imprints.Press(GetWorld(),P,Heading,Speed,Kind,Side,Scale))return;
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
void UNightFX::Tick(float Dt)
{
    NIGHT_TIMED_SCOPE(FX);
    if(!FApp::CanEverRender())return;
    auto* W=GetWorld();
    Imprints.Tick(W,Dt);
    if(!Salvage.IsEmpty() && !W->bIsTearingDown)Debris(Dt);
    if((Sprites.IsEmpty() && !Combat.Live() && FlashTime<=0.f && (!MuzzleLamp || !MuzzleLamp->IsVisible())) || W->bIsTearingDown)return;
    // Slow only local effects. Preserve network clocks, gameplay and input.
    if(const auto* State=W->GetGameState<ANightState>();State && State->Phase==ENightPhase::Results)
    {
        const float Age=NightRules::Now(W)-State->Started;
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
    if(Sprites.IsEmpty())return;
    FReefMesh M;
    const V Eye=PC->PlayerCameraManager->GetCameraLocation();
    const FRotationMatrix Basis(PC->PlayerCameraManager->GetCameraRotation());
    V Up=Basis.GetUnitAxis(EAxis::Z);
    V Right=Basis.GetUnitAxis(EAxis::Y);
    for(int K=Sprites.Num()-1;K>=0;--K)
    {
        auto& S=Sprites[K];
        if(S.Age>S.Life){Sprites.RemoveAtSwap(K,1,EAllowShrinking::No);continue;}
        const float Fade=1.f-S.Age/S.Life;
        const bool Beam=S.Tail<0;
        V P=S.At;
        V D=Beam?S.V:S.V*(S.Tracer?FMath::Min(S.Tail,S.Age):S.Tail);
        double Width=S.Width*(.38+.62*Fade);
        double Meters=(P-Eye).Size()*.01;
        if(!Beam)Width*=FMath::Lerp(.34,1.,FMath::SmoothStep(1.2,5.,Meters));
        V Ax=Width*Up,Lat=Right*Width;
        if(D.SizeSquared()>Width*Width)
        {
            V N=(D^(P-Eye)).GetSafeNormal();
            if(!N.IsNearlyZero())Lat=N*Width;
            Ax=D.GetSafeNormal()*Width;
        }
        C Color=S.Color;
        Color.A*=Fade*(Beam?1.:FMath::Lerp(.24,1.,FMath::SmoothStep(1.5,5.4,Meters)));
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
        if(Beam)
        {
            for(double Q:{-1.,1.})
            {
                V A=P-D,B=P;
                Facet(A,A+Lat*Q,B,1,0,1);
                Facet(A+Lat*Q,B+Lat*Q,B,0,0,1);
            }
        }
        else
        {
            V Center=P-D*.21;
            V A=P+Ax,B=P-D-Ax;
            for(double Q:{-1.,1.})
            {
                V Tip=Center+Lat*Q;
                Facet(A,Tip,Center,0,0,1);
                Facet(B,Center,Tip,0,1,0);
            }
        }
        if(!Beam)
        {
            S.At+=S.V*Dt;
            if(S.Tracer)S.At.Z-=.5*S.Gravity*Dt*Dt;
            S.V*=FMath::Exp(-S.Drag*Dt);
            S.V.Z-=S.Gravity*Dt;
        }
        S.Age+=Dt;
    }
    if(!M.P.IsEmpty())M.Section(Glass,0,TEXT("Add"));
    else Glass->ClearAllMeshSections();
}
