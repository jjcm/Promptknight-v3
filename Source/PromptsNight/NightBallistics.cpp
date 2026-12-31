#include "NightMode.h"
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightChest.h"
#include "NightBuggy.h"
#include "NightEvents.h"
#include "NightPilot.h"
#include "NightFX.h"
#include "NightSound.h"
#include "Performer.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

namespace NightFlight
{
using namespace NightRules;

struct FStrike
{
    FVector Point,Normal;
    double Distance=0;
    ANightFighter* Fighter=nullptr;
    ANightBuggy* Car=nullptr;
    ANightEvent* Fixture=nullptr;
    int Panel=INDEX_NONE;
    bool High=false,Solid=false,Metal=false;
    ENightStrike Material()const
    {
        return Fighter?ENightStrike::Body:Metal?ENightStrike::Metal:
               Panel!=INDEX_NONE?ENightStrike::Panel:ENightStrike::Dirt;
    }
};

// There is one small record per trigger pull, even for an eleven-pellet
// shotgun. A shooter can switch guns, be eliminated or leave the vehicle
// without changing the launched rounds.
struct FVolley
{
    TWeakObjectPtr<ANightFighter> Shooter;
    TWeakObjectPtr<ANightBuggy> Vehicle;
    TArray<FVector,TInlineAllocator<12>> Rays;
    TArray<TWeakObjectPtr<ANightFighter>,TInlineAllocator<4>> Alerted;
    FVector Origin;
    FBallistics Path;
    FNightGun Weapon;
    double Birth=0.,Age=0.;
    int Kind=0,Model=0,Seed=0;
    bool Bot=false,Counted=false,Reported=false;

    FStrike Trace(const ANightMode& Mode,FVector From,FVector Axis,double Length,
                 TArray<ANightFighter*,TInlineAllocator<8>>* Nearby=nullptr)const
    {
        FStrike Result;
        Result.Point=From+Axis*Length;
        Result.Normal=-Axis;
        auto* Owner=Shooter.Get();
        auto* Seat=Vehicle.Get();
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NightFlight),false,Owner);
        if(Seat)Q.AddIgnoredActor(Seat);
        FHitResult Scenery;
        Result.Solid=Mode.GetWorld()->LineTraceSingleByChannel(Scenery,From,Result.Point,ECC_Visibility,Q);
        FNightContact Surface;
        Surface.Distance=Result.Solid?Scenery.Distance:Length;
        if(Result.Solid)
        {
            Result.Car=Cast<ANightBuggy>(Scenery.GetActor());
            Result.Fixture=Cast<ANightEvent>(Scenery.GetActor());
            Result.Metal=Result.Car || Result.Fixture || Cast<ANightChest>(Scenery.GetActor());
            Result.Point=Scenery.ImpactPoint;
            Result.Normal=Scenery.ImpactNormal;
            if(Mode.Match && Mode.Match->Island)
                Result.Panel=Mode.Match->Island->Breakable(Scenery);
        }
        for(ANightFighter* Candidate:Mode.Fighters)
        {
            if(!IsValid(Candidate) || Candidate==Owner || (Seat && Candidate->Ride==Seat))continue;
            // Avoid posing distant rigs for a short sweep. The animation code
            // still decides the contact on the actual deformed skin.
            const FVector Delta=Candidate->GetActorLocation()-From;
            const double Along=Delta|Axis;
            const double Radius=Nearby && Candidate->Bot?430.:310.;
            if(Along < -Radius || Along > Surface.Distance+Radius ||
               Delta.SizeSquared()-Along*Along > Radius*Radius || !Candidate->Armed())continue;
            if(Nearby && Candidate->Bot && Owner && Mode.Match && !Owner->SameSide(*Candidate,*Mode.Match))
                Nearby->AddUnique(Candidate);
            if(Candidate->Body->TraceBody(From,Axis,Surface))Result.Fighter=Candidate;
        }
        if(Result.Fighter)
        {
            Result.Point=From+Axis*Surface.Distance;
            Result.Normal=Surface.Normal;
            Result.High=Surface.Critical;
            Result.Solid=true;
        }
        Result.Distance=Surface.Distance;
        return Result;
    }

    void Warn(ANightFighter& Other,FVector Closest)
    {
        if(!Other.Standing() || Alerted.Contains(&Other))return;
        const FVector Center=Other.Body->CenterMass();
        FCollisionQueryParams Sight(SCENE_QUERY_STAT(NightNearMiss),false,&Other);
        if(Other.GetWorld()->LineTraceTestByChannel(Center,Closest,ECC_Visibility,Sight))return;
        Other.Investigate(Origin,3.6f,true);
        Alerted.Add(&Other);
    }

    struct FBodyHit
    {
        float Total=0,Strongest=0;
        FVector Point=FVector::ZeroVector,Normal=FVector::UpVector;
        bool Critical=false;
    };
    struct FPanelHit {float Loss=0; FVector Point,Normal;};
    void Advance(ANightMode& Mode,double Until)
    {
        using FNearby=TArray<ANightFighter*,TInlineAllocator<8>>;
        auto* Owner=Shooter.Get();
        if(!Owner){Rays.Reset();return;}
        while(!Rays.IsEmpty() && Age<Path.Lifetime())
        {
            const double Next=FMath::Min(Age+FBallistics::Step,Path.Lifetime());
            if(Next>Until+1.e-7)break;
            TMap<ANightFighter*,FBodyHit> Hits;
            TMap<int,FPanelHit> Scars;
            TMap<ANightEvent*,FPanelHit> Props;
            TMap<ANightBuggy*,float> Impacts;
            struct FPass { ANightFighter* Bot; FVector Closest; };
            TArray<FPass,TInlineAllocator<8>> Passing;
            for(int Index=Rays.Num()-1;Index>=0;--Index)
            {
                const FVector From=Path.Point(Origin,Rays[Index],Age);
                const FVector Delta=Path.Point(Origin,Rays[Index],Next)-From;
                const double Length=Delta.Size();
                FNearby Nearby;
                const FStrike Contact=Trace(Mode,From,Delta/Length,Length,&Nearby);
                for(auto* Other:Nearby)
                {
                    if(Other==Contact.Fighter || Alerted.Contains(Other))continue;
                    // Defer this reaction until all the pellets have been
                    // swept so a direct hit always wins over a nearby miss.
                    const FVector Center=Other->Body->CenterMass();
                    const FVector Closest=FMath::ClosestPointOnSegment(Center,From,Contact.Point);
                    if(FVector::DistSquared(Center,Closest)<FMath::Square(296.)
                       && ((Center-Contact.Point)|Delta)<=0.)Passing.Add(FPass{Other,Closest});
                }
                if(!Contact.Solid)continue;
                const float Distance=float(Age*Path.Speed+Contact.Distance);
                if(auto* Hit=Contact.Fighter)
                {
                    const float Scale=Hit->Body->Rig->Balance.Damage(Contact.High);
                    const float Damage=Weapon.Impact(Scale,Distance,Bot);
                    auto& Mark=Hits.FindOrAdd(Hit);
                    Mark.Total+=Damage;
                    Mark.Critical|=Contact.High;
                    if(Damage>=Mark.Strongest)
                    {
                        Mark.Point=Contact.Point;
                        Mark.Normal=Contact.Normal;
                        Mark.Strongest=Damage;
                    }
                }
                else if(Contact.Car)Impacts.FindOrAdd(Contact.Car)+=Weapon.Impact(.84f,Distance,Bot);
                else if(Contact.Fixture && Contact.Fixture->Breakable())
                {
                    auto& Mark=Props.FindOrAdd(Contact.Fixture);
                    Mark.Loss+=Weapon.Impact(.84f,Distance,Bot);
                    Mark.Point=Contact.Point;
                    Mark.Normal=Contact.Normal;
                }
                else if(Contact.Panel!=INDEX_NONE)
                {
                    auto& Mark=Scars.FindOrAdd(Contact.Panel);
                    Mark.Loss+=Weapon.Impact(.53f,Distance,Bot);
                    Mark.Point=Contact.Point;
                    Mark.Normal=Contact.Normal;
                }
                if(!Reported)
                {
                    Owner->BroadcastLanding(Contact.Point,Contact.Normal,Seed,Contact.Material());
                    Reported=true;
                }
                Rays.RemoveAtSwap(Index,1,EAllowShrinking::No);
            }
            for(const auto& Pass:Passing)
                if(!Hits.Contains(Pass.Bot))Warn(*Pass.Bot,Pass.Closest);
            Age=Next;
            if(Age>=Path.Lifetime())Rays.Reset();
            // Resolve simultaneous pellets before removing a panel or hull.
            for(const auto& Pair:Impacts)if(IsValid(Pair.Key))Pair.Key->Dent(FMath::RoundToInt(Pair.Value));
            for(const auto& Pair:Props)if(IsValid(Pair.Key))
                Pair.Key->Strike(Owner,FMath::Max(1,FMath::RoundToInt(Pair.Value.Loss)),Pair.Value.Point,Pair.Value.Normal);
            if(Mode.Match->Island)for(const auto& Pair:Scars)
                Mode.Match->Island->Strike(Pair.Key,FMath::Max(1,FMath::RoundToInt(Pair.Value.Loss)),Pair.Value.Point,Pair.Value.Normal);
            for(const auto& Pair:Hits)
            {
                auto* Target=Pair.Key;
                if(!Target->Armed() || Mode.Match->Practice ||
                   Owner->SameSide(*Target,*Mode.Match))continue;
                // Record before Hurt can settle the winning shot.
                if(!Counted)
                {
                    ++Owner->Performance.Hits;
                    Owner->WeaponLog.Hit(Kind,Model);
                    Counted=true;
                }
                const auto& Mark=Pair.Value;
                Target->Hurt(Mark.Total,Owner,Kind,Mark.Point,Mark.Normal,Mark.Critical,Model);
                if(Mode.Match->Phase!=ENightPhase::Battle)return;
            }
        }
    }
};
}

struct FNightBallistics
{
    TArray<NightFlight::FVolley> Active;
};

int ANightMode::InFlight()const
{
    if(!Rounds)return 0;
    int Total=0;
    for(const auto& Burst:Rounds->Active)Total+=Burst.Rays.Num();
    return Total;
}

void ANightMode::AdvanceRounds(double Time)
{
    if(!Rounds || !Match)return;
    auto& Active=Rounds->Active;
    // Retain launch order, including when several rounds land in one frame.
    for(auto& Burst:Active)
    {
        if(Match->Phase!=ENightPhase::Battle)break;
        Burst.Advance(*this,Time-Burst.Birth);
    }
    if(Match->Phase!=ENightPhase::Battle)Active.Reset();
    else Active.RemoveAll([](const auto& Burst){return Burst.Rays.IsEmpty();});
}

float ANightFighter::FiringCone() const
{
    using namespace NightRules;
    if(!Gear.IsValidIndex(Gun) || Gun<0 || Gun>=Ammo)return 0.f;
    const auto Stats=WeaponStats();
    const int Variant=Gear[Gun].Variant;
    const float Focus=Gun==Sniper?(Variant==2?.058f:.01f):.29f;
    const float PaceFactor=FMath::SmoothStep(70.f,435.f,float(GetVelocity().Size2D()));
    float Spread=Stats.Spread*(IsAiming?Focus:1.f)*(1.f+.52f*PaceFactor);
    if(GetCharacterMovement()->IsFalling())Spread*=1.9f;
    if(bIsCrouched)Spread*=SlideProgress()>=0?1.14f:.76f;
    if(Gun!=Shotgun && Gun!=Sniper && !Bot)
    {
        const float Heat=Bloom.Current(Gun,Variant,Now());
        Spread*=.79f+.87f*Heat;
    }
    if(Bot)Spread=FMath::Max(Spread,Gun==Shotgun?5.5f:1.23f);
    if(Gun==Shotgun)
    {
        // Aiming tightens Riptide's pellet pattern at every tier. Keep
        // movement penalties when they exceed the aimed spread floor.
        const bool AimRiptide=Variant==2 && IsAiming && !Bot;
        Spread=FMath::Max(Spread,Stats.Spread*(AimRiptide?.60f:.71f));
    }
    return Spread;
}

void ANightFighter::Fire()
{
    using namespace NightRules;
    if(!HasAuthority() || !ReadyToFire())return;
    auto* Server=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Server || !Server->Match)return;
    BufferedPress=false;
    if(!Server->Rounds)Server->Rounds=MakeShared<FNightBallistics>();
    auto& Burst=Server->Rounds->Active.AddDefaulted_GetRef();
    Burst.Shooter=this;
    Burst.Vehicle=Ride;
    Burst.Kind=Gun;
    Burst.Bot=Bot;
    Burst.Model=(Gear[Gun].Tier<<8)|Gear[Gun].Variant;
    Burst.Path=Flight(Gun,Gear[Gun].Variant);
    Burst.Birth=GetWorld()->GetTimeSeconds();
    Burst.Weapon=WeaponStats();
    const auto& G=Burst.Weapon;
    --Gear[Gun].Loaded;
    ++Performance.Shots;
    WeaponLog.Fire(Burst.Kind,Burst.Model);
    const float T=Now();
    const float Dt=GetWorld()->GetDeltaSeconds();
    // The deadline can also come from drawing a different gun or a swing.
    // Only a recent firing cycle can contribute a fractional frame.
    const float Due=T-LastShot<=G.Interval+Dt+.00015f?NextShot:0.f;
    NextShot=NightHandling::NextDeadline(T,Due,G.Interval,Dt);
    LastShot=T;
    const FRotator Look=Sight();
    const FVector Anchor=AimOrigin();
    const FVector Camera=Bot?Anchor:CameraPoint(Look,LocalZoom);
    FVector Axis=Look.Vector();
    // Use the camera only to converge the muzzle. Neither this query nor
    // the clearance test is a damage event. Even a point-blank shot flies.
    const FVector Convergence=Burst.Trace(*Server,Camera,Axis,Burst.Path.Range).Point;
    const FVector Barrel=Body->PropId()==Gun?Body->Muzzle():Anchor;
    const FVector Shoulder=GetActorLocation()+FVector(0,0,FMath::Clamp(
        Barrel.Z-GetActorLocation().Z,-42.,double(GetCapsuleComponent()->GetScaledCapsuleHalfHeight())-13.));
    const FVector ClearAxis=(Barrel-Shoulder).GetSafeNormal(SMALL_NUMBER,Axis);
    const auto Obstacle=Burst.Trace(*Server,Shoulder,ClearAxis,FVector::Dist(Barrel,Shoulder));
    Burst.Origin=Obstacle.Solid?Shoulder:Barrel;
    if(Obstacle.Solid)Axis=ClearAxis;
    else if(((Convergence-Burst.Origin)|Axis)>5.)Axis=(Convergence-Burst.Origin).GetSafeNormal();
    const float Spread=FiringCone();
    Burst.Seed=int32(GetUniqueID()*196613U+(++Shots)*439681U);
    FRandomStream Pattern(Burst.Seed);
    for(int K=0;K<G.Pellets;++K)
        Burst.Rays.Add(Obstacle.Solid?Axis:Pattern.VRandCone(Axis,FMath::DegreesToRadians(Spread)));
    BroadcastLaunch(Gun,Gear[Gun].Tier,Gear[Gun].Variant,Burst.Origin,Burst.Rays[0],Burst.Seed);
    ForceNetUpdate();
}

void ANightFighter::BroadcastLaunch_Implementation(int32 Kind,uint8 Tier,uint8 Variant,FVector_NetQuantize Start,
                                                    FVector_NetQuantizeNormal LaunchAxis,int32 Entropy)
{
    LastShot=Now();
    Bloom.Spent(Kind,Variant,LastShot);
    if(GetNetMode()==NM_DedicatedServer)return;
    LastMuzzle=Start;
    GetWorld()->GetSubsystem<UNightSound>()->Shot(this,Kind,Variant,Start,Start,ENightStrike::Air,Entropy,LaunchAxis);
    if(auto* Local=Cast<ANightPilot>(GetWorld()->GetFirstPlayerController()))Local->ReportShot(this,Kind,Variant);
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
        FX->Launch(Kind,Tier,Variant,Start,LaunchAxis,Entropy);
}

void ANightFighter::BroadcastLanding_Implementation(FVector_NetQuantize End,FVector_NetQuantizeNormal Normal,
                                                    int32 Entropy,ENightStrike Contact)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
        FX->Impact(End,Normal,Entropy,Contact);
    if(auto* Audio=GetWorld()->GetSubsystem<UNightSound>())
        Audio->Impact(End,Contact,Entropy);
}
