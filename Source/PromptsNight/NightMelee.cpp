#include "NightFighter.h"
#include "NightMode.h"
#include "NightWildlife.h"
#include "NightBuggy.h"
#include "NightEvents.h"
#include "NightIsland.h"
#include "NightPilot.h"
#include "NightSound.h"
#include "NightFX.h"
#include "Performer.h"
#include "Engine/World.h"
#include "Wardrobe.h"

namespace
{
    constexpr double Reach=204.;
    struct FToolContact
    {
        FVector Point=FVector::ZeroVector,Normal=FVector::ZeroVector;
        ANightFighter* Other=nullptr;
        ANightBuggy* Car=nullptr;
        ANightEvent* Fixture=nullptr;
        int Panel=INDEX_NONE,Animal=INDEX_NONE;
        bool Critical=false;
        bool Solid=false;
    };

    // Align the swing with the visible reticle, then trace from inside the
    // fighter. A camera or a long tentacle sticking out of a wall cannot
    // earn a hit on the far side. All bodies have identical gameplay reach.
    FToolContact Probe(const ANightFighter& Self,ANightIsland& Island,ANightMode* Host)
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NightDemolish),false,&Self);
        UWorld* World=Self.GetWorld();
        const FVector Origin=Self.AimOrigin();
        const FRotator Look=Self.Sight();
        const FVector Eye=Self.Bot?Origin:Self.CameraPoint(Look,Self.LocalZoom);
        const FVector Aim=Look.Vector();
        auto Ray=[&](FVector Start,FVector Axis,double Span)
        {
            FToolContact Contact;
            Contact.Point=Start+Axis*Span;
            FHitResult Hit;
            Contact.Solid=World->LineTraceSingleByChannel(Hit,Start,Contact.Point,ECC_Visibility,Query);
            FNightContact Skin;
            Skin.Distance=Contact.Solid?Hit.Distance:Span;
            if(Contact.Solid)
            {
                Contact.Car=Cast<ANightBuggy>(Hit.GetActor());
                Contact.Fixture=Cast<ANightEvent>(Hit.GetActor());
                Contact.Panel=Island.Breakable(Hit);
                Contact.Point=Hit.ImpactPoint;
                Contact.Normal=Hit.ImpactNormal;
            }
            if(Host)
            {
                for(ANightFighter* Rival:Host->Fighters)
                {
                    if(!IsValid(Rival) || Rival==&Self || !Rival->Armed() || !Rival->Body->Rig ||
                       FVector::DistSquared(Rival->GetActorLocation(),Origin)>FMath::Square(630.))continue;
                    if(Rival->Body->TraceBody(Start,Axis,Skin))Contact.Other=Rival;
                }
                if(Host->Wildlife)
                {
                    const int Animal=Host->Wildlife->Trace(Start,Axis,Skin);
                    if(Animal!=INDEX_NONE)
                    {
                        Contact=FToolContact{};
                        Contact.Animal=Animal;
                    }
                }
                if(Contact.Other || Contact.Animal!=INDEX_NONE)
                {
                    Contact.Point=Start+Axis*Skin.Distance;
                    Contact.Normal=Skin.Normal;
                    Contact.Panel=INDEX_NONE;
                    Contact.Critical=Skin.Critical;
                    Contact.Solid=true;
                }
            }
            return Contact;
        };
        const auto Pick=Ray(Eye,Aim,(Origin-Eye).Size()+Reach+30.);
        FVector Direction=(Pick.Point-Origin).GetSafeNormal();
        const FVector Ahead=FRotator(0.,Look.Yaw,0.).Vector();
        if(FMath::Max(Direction|Aim,Direction|Ahead)<.29)Direction=Aim;
        const auto Center=Ray(Origin,Direction,Reach);
        if(Center.Solid)return Center;
        // A blunt face is wider than a bullet. Use a short fan of real
        // visibility rays, with no bypass when the centre already hit cover.
        const FVector Across=Look.RotateVector(FVector::RightVector);
        const FVector Lift=Look.RotateVector(FVector::UpVector);
        FToolContact Best=Center;
        double Distance=Reach*Reach;
        for(const FVector& Offset:{Across,-Across,Lift,-Lift})
        {
            auto Hit=Ray(Origin,(Direction+.094*Offset).GetSafeNormal(),Reach);
            const double Gap=FVector::DistSquared(Hit.Point,Origin);
            if(Hit.Solid && Gap<Distance){Best=Hit;Distance=Gap;}
        }
        return Best;
    }
}

float ANightFighter::SwingPhase() const
{
    if(SwingAt<0 || !Alive())return -1.f;
    const float Age=Now()-SwingAt;
    return Age<FNightSwing::Seconds?FMath::Max(0.f,Age/FNightSwing::Seconds):-1.f;
}

void ANightFighter::SelectTool(bool Equip)
{
    if(!HasAuthority() || !Armed() || HandsBusy() || SwingPhase()>=0 || PendingBlow)return;
    if(Equip==Mallet || (!Equip && (!Gear.IsValidIndex(Gun) || !Gear[Gun].Equipped)))return;
    HeldStack=HeldKind=INDEX_NONE;
    Mallet=Equip;
    SwapAt=-20.f; // Cancel the draw, preserving NextShot for both guns and swings.
    IsAiming=Holding=false;
    ReloadAt=HealAt=-20.f;
    ForceNetUpdate();
}

void ANightFighter::Swing()
{
    if(!HasAuthority() || !Armed() || HandsBusy() || SwingPhase()>=0 || PendingBlow ||
       SwapAt>=0 || Now()<NextShot)return;
    IsAiming=false;
    ReloadAt=HealAt=-20.f;
    SwingAt=Now();
    ++Stroke;
    WeaponLog.Fire(NightRules::HammerElimination);
    PendingBlow=true;
    NextShot=SwingAt+FNightSwing::Seconds;
    ForceNetUpdate();
}

int ANightFighter::ToolTarget() const
{
    const auto* State=GetWorld()->GetGameState<ANightState>();
    if(!Armed() || !State || !State->Island || !State->Island->Ready())return INDEX_NONE;
    return Probe(*this,*State->Island,nullptr).Panel;
}

void ANightFighter::FindToolPlane(FNightDrive& D)
{
    // Get a pose constraint ahead of impact. Keep it through the recovery
    // if the strike itself removed this piece of scenery.
    if(!Body || !Body->Rig)
    {
        ToolStroke=-1;
        return;
    }
    auto* State=GetWorld()->GetGameState<ANightState>();
    if(!State || !State->Island || !State->Island->Ready())return;
    if(ToolStroke!=int32(Stroke) || D.Swing<=FNightSwing::Impact)
    {
        auto Hit=Probe(*this,*State->Island,nullptr);
        if(Hit.Solid && !Hit.Normal.IsNearlyZero())
        {
            ToolSpot=Hit.Point;
            ToolAxis=-Hit.Normal;
            ToolStroke=Stroke;
        }
        else if(D.Swing<.37f)ToolStroke=-1;
    }
    if(ToolStroke!=int32(Stroke))return;
    const FTransform& Basis=Body->GetComponentTransform();
    D.ToolNormal=FVector3f(Basis.InverseTransformVectorNoScale(ToolAxis));
    D.ToolPoint=FVector3f(Basis.InverseTransformPosition(ToolSpot));
    D.ToolDepth=D.ToolPoint.GetValue()|D.ToolNormal;
    const bool Downward=D.ToolNormal.Z<-.72f && D.ToolPoint.GetValue().Z<119.f;
    if(!Downward && (D.ToolDepth<=0 || D.ToolNormal.X<.43f))D.ToolNormal=FVector3f::ZeroVector;
}

void ANightFighter::ImpactTool()
{
    if(!HasAuthority() || !PendingBlow)return;
    if(Now()-SwingAt<FNightSwing::Seconds*FNightSwing::Impact)return;
    PendingBlow=false;
    auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Armed() || !Host || !Host->Match || !Host->Match->Island)return;
    auto* Island=Host->Match->Island.Get();
    auto Hit=Probe(*this,*Island,Host);
    if(!Hit.Solid)return;
    if(Hit.Animal!=INDEX_NONE)Host->Wildlife->Hit(Hit.Animal,this);
    else if(Hit.Other)
    {
        const float Loss=31.f*Hit.Other->Body->Rig->Balance.Damage(Hit.Critical);
        Hit.Other->Hurt(Loss,this,NightRules::HammerElimination,Hit.Point,Hit.Normal,Hit.Critical);
    }
    else if(Hit.Car)Hit.Car->Dent(NightRules::HammerWallDamage);
    else if(Hit.Fixture)Hit.Fixture->Strike(this,NightRules::HammerWallDamage,Hit.Point,Hit.Normal);
    else if(Hit.Panel!=INDEX_NONE)
    {
        // Keep the server's reticle and hit decision. Place splinters on
        // the same panel at the height of the actual moving head, including
        // short mounts and low tentacles. An intervening object vetoes it.
        if(Body && Body->PropId()==FNightSwing::VisualId)
        {
            FVector Tip=Body->Muzzle();
            const FVector Projected=FVector::PointPlaneProject(Tip,Hit.Point,Hit.Normal);
            FHitResult Test;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(NightHammerMark),false,this);
            if(FVector::DistSquared(Hit.Point,Projected)<FMath::Square(139.) &&
               GetWorld()->LineTraceSingleByChannel(Test,AimOrigin(),Projected-Hit.Normal*2.,ECC_Visibility,Params) &&
               Island->Breakable(Test)==Hit.Panel)
            {
                Hit.Point=Test.ImpactPoint;
                Hit.Normal=Test.ImpactNormal;
            }
        }
        Island->Strike(Hit.Panel,NightRules::HammerWallDamage,Hit.Point,Hit.Normal);
#if !UE_BUILD_SHIPPING
        if(Bot && Wedge==Hit.Panel)
        {
            ++ReliefHits;
            if(!Island->Architecture.IsLive(Hit.Panel))++ReliefClears;
        }
#endif
    }
    ToolContact(Hit.Point,Hit.Normal,Hit.Other!=nullptr,Hit.Car || Hit.Fixture || Hit.Panel!=INDEX_NONE);
}

void ANightFighter::ToolContact_Implementation(FVector_NetQuantize Spot,FVector_NetQuantizeNormal Face,bool Player,bool Breakable)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    if(auto* Sound=GetWorld()->GetSubsystem<UNightSound>())
    {
        Sound->At(this,Player?"Tag":"Anvil",Spot,Player?.64f:.71f,.938f+.041f*(Stroke%3));
        if(!Breakable && !Player)Sound->At(this,"Metal",Spot,.36f,.92f+.064f*(Stroke%3));
    }
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>();FX && !Player)
        FX->Burst(Spot,Face,10,0xffcd68,217.f,3.8f,.17f);
}
