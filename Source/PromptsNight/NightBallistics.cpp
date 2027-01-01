#include "NightMode.h"
#include "NightWildlife.h"
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightVideo.h"
#include "NightChest.h"
#include "NightSupply.h"
#include "NightBuggy.h"
#include "NightEvents.h"
#include "NightPilot.h"
#include "NightFX.h"
#include "NightSound.h"
#include "Performer.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace NightFlight
{
using namespace NightRules;

// Use the same posed surface and cover limit for the viewfinder and shots.
// Cull before preparing a rig. This is a broad phase, never a capsule hit.
static bool InLane(const ANightFighter& Other,FVector From,FVector Axis,double Limit,double Radius)
{
    const FVector Delta=Other.GetActorLocation()-From;
    const double Along=Delta|Axis;
    return Along>=-Radius && Along<=Limit+Radius &&
        Delta.SizeSquared()-Along*Along<=Radius*Radius && Other.Body && Other.Armed();
}

static FVector ShoulderAt(const ANightFighter& Who,FVector Barrel)
{
    const FVector Feet=Who.GetActorLocation();
    return Feet+FVector(0,0,FMath::Clamp(Barrel.Z-Feet.Z,-42.,
        double(Who.GetCapsuleComponent()->GetScaledCapsuleHalfHeight())-13.));
}

struct FStrike
{
    FVector Point,Normal;
    double Distance=0;
    ANightFighter* Fighter=nullptr;
    ANightBuggy* Car=nullptr;
    ANightEvent* Fixture=nullptr;
    int Panel=INDEX_NONE,Animal=INDEX_NONE;
    bool High=false,Solid=false,Metal=false;
    ENightStrike Material()const
    {
        return Fighter?ENightStrike::Body:Metal?ENightStrike::Metal:
               Panel!=INDEX_NONE?ENightStrike::Panel:ENightStrike::Dirt;
    }
};

// There is one small record per trigger pull, even for a sixteen-pellet
// shotgun. A shooter can switch guns, be eliminated or leave the vehicle
// without changing the launched rounds.
struct FVolley
{
    TWeakObjectPtr<ANightFighter> Shooter;
    TWeakObjectPtr<ANightBuggy> Vehicle;
    struct FRay
    {
        FVector Axis;
        uint8 Index;
        FRay(const FVector& InAxis,int InIndex=0):Axis(InAxis),Index(uint8(InIndex)){}
    };
    TArray<FRay,TInlineAllocator<16>> Rays;
    TArray<TWeakObjectPtr<ANightFighter>,TInlineAllocator<4>> Alerted;
    FVector Origin;
    FBallistics Path;
    FNightGun Weapon;
    double Birth=0.,Age=0.;
    int Kind=0,Model=0,Seed=0;
    bool Rocket=false;
    bool Bot=false,Counted=false,Reported=false,Fan=false;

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
            if(!InLane(*Candidate,From,Axis,Surface.Distance,Nearby && Candidate->Bot?430.:310.))continue;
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
        if(Mode.Wildlife)
        {
            const int Animal=Mode.Wildlife->Trace(From,Axis,Surface);
            if(Animal!=INDEX_NONE)
            {
                Result=FStrike{};
                Result.Animal=Animal;
                Result.Point=From+Axis*Surface.Distance;
                Result.Normal=Surface.Normal;
                Result.Solid=true;
            }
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
        float Total=0,Strongest=0,TravelTime=0;
        FVector Point=FVector::ZeroVector,Normal=FVector::UpVector;
        bool Critical=false;
    };
    struct FPanelHit {float Loss=0; FVector Point,Normal;};
    void Advance(ANightMode& Mode,double Until)
    {
        using FNearby=TArray<ANightFighter*,TInlineAllocator<8>>;
        auto* Owner=Shooter.Get();
        if(!Owner){Rays.Reset();return;}
        TArray<FNightPelletMark> Marks;
        auto SendMarks=[&]()
        {
            if(Marks.IsEmpty())return;
            Owner->BroadcastPelletMarks(Seed,!Reported,Marks);
            Reported=true;
        };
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
                const FVector From=Path.Point(Origin,Rays[Index].Axis,Age);
                const FVector Delta=Path.Point(Origin,Rays[Index].Axis,Next)-From;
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
                if(Rocket)
                {
                    for(const auto& Target:Mode.Fighters)
                    {
                        if(!IsValid(Target) || Target==Owner || Target.Get()==Contact.Fighter || !Target->Standing())continue;
                        const FVector Spot=Target->GetActorLocation();
                        const double DistanceToBlast=FVector::Dist(Spot,Contact.Point);
                        if(DistanceToBlast<440. && !Mode.GetWorld()->LineTraceTestByChannel(
                            Contact.Point+Contact.Normal*8,Spot,ECC_Visibility,FCollisionQueryParams(NAME_None,false,Target)))
                            Target->Hurt(Weapon.Damage*(1.-DistanceToBlast/440.),Owner,Kind,Spot,Contact.Normal);
                    }
                }
                const float Distance=float(Age*Path.Speed+Contact.Distance);
                if(Contact.Animal!=INDEX_NONE)Mode.Wildlife->Hit(Contact.Animal,Owner);
                else if(auto* Hit=Contact.Fighter)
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
                        Mark.TravelTime=float(Distance/Path.Speed);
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
                if(Weapon.Pellets>1 && Fan)
                {
                    auto& Mark=Marks.AddDefaulted_GetRef();
                    Mark.Point=Contact.Point;
                    Mark.Normal=Contact.Normal;
                    Mark.Index=Rays[Index].Index;
                    Mark.Material=Contact.Material();
                }
                else if(!Reported)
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
                const int PreviousLoot=Mode.Items.Num();
                Target->Hurt(Mark.Total,Owner,Kind,Mark.Point,Mark.Normal,Mark.Critical,Model);
                if(Mode.Match->Phase!=ENightPhase::Battle)
                {
                    // Only the pellet that settled the round earns a replay.
                    // Other elims, downed players, storm and melee never set it.
                    if(Mode.Match->Phase==ENightPhase::Results && Target->Place>1 &&
                       Mode.Match->FinalShot.Flight<0.f && Mark.TravelTime>0.f)
                    {
                        auto& Shot=Mode.Match->FinalShot;
                        Shot.Origin=Origin;
                        Shot.Hit=Mark.Point;
                        Shot.Flight=Mark.TravelTime;
                        Shot.Seed=Seed;
                        Target->FinalHold=Shot.SlowSeconds();
                        // These drops belong to the last elimination. Reveal
                        // them on impact, including on late spectator frames.
                        for(int I=PreviousLoot;I<Mode.Items.Num();++I)
                            if(IsValid(Mode.Items[I]))Mode.Items[I]->DelayTossUntil(Mode.Match->Started+Target->FinalHold);
                        Target->ForceNetUpdate();
                        Mode.Match->ForceNetUpdate();
                    }
                    SendMarks();
                    return;
                }
            }
        }
        SendMarks();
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
        Spread=FMath::Max(Spread,Stats.Spread*(AimRiptide?.65f:.71f));
    }
    return Spread;
}

ANightFighter::FShotLine ANightFighter::ShotLine(FRotator Look) const
{
    const FVector Eye=GlassEye(),Axis=Look.Vector();
    const double Reach=BarrelReach();
    const FVector Tip=Eye+Axis*Reach;
    auto* World=GetWorld();
    bool Blocked=false;
    if(const auto* Mode=World->GetAuthGameMode<ANightMode>())
    {
        NightFlight::FVolley Check;
        Check.Shooter=const_cast<ANightFighter*>(this);
        Check.Vehicle=Ride;
        Blocked=Check.Trace(*Mode,Eye,Axis,Reach).Solid;
    }
    else
    {
        FNightContact Touch;
        Touch.Distance=Reach;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NightBore),false,this);
        if(Ride)Q.AddIgnoredActor(Ride);
        Blocked=World->LineTraceTestByChannel(Eye,Tip,ECC_Visibility,Q) || NightFauna::InWay(World,Eye,Axis,Reach);
        for(TActorIterator<ANightFighter> It(World);It && !Blocked;++It)
        {
            auto* Other=*It;
            if(Other==this || (Ride && Ride==Other->Ride))continue;
            if(NightFlight::InLane(*Other,Eye,Axis,Reach,310.))
                Blocked=Other->Body->TraceBody(Eye,Axis,Touch);
        }
    }
    // Keep first contact in front of the start, including inside the
    // near clip plane. Even blocked shots must travel through ballistics.
    return {Eye,Blocked?Eye:Tip,Axis,Blocked};
}

ANightFighter* ANightFighter::SightTarget(FVector Eye,FVector Axis,int& RangeMetres,bool& Blocked) const
{
    Blocked=false;
    RangeMetres=-1;
    if(!Armed() || !Body)return nullptr;
    const bool Glass=ThroughGlass();
    if(Glass)
    {
        const auto Line=ShotLine(Axis.Rotation());
        Blocked=Line.Blocked;
        if(Blocked)return nullptr;
        Eye=Line.Start;
    }
    const FVector Anchor=Glass?Eye:AimOrigin();
    const bool Tool=UsingTool();
    const int Model=Gear.IsValidIndex(Gun)?Gear[Gun].Variant:0;
    const double Limit=Tool?25000.:NightRules::Flight(Gun,Model).Range;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NightRanging),false,this);
    if(Ride)Q.AddIgnoredActor(Ride);
    auto* World=GetWorld();
    FHitResult Cover;
    FNightContact Surface;
    Surface.Distance=World->LineTraceSingleByChannel(Cover,Eye,Eye+Axis*Limit,ECC_Visibility,Q)?Cover.Distance:Limit;
    ANightFighter* Focus=nullptr;
    auto Consider=[&](ANightFighter* Candidate)
    {
        if(!IsValid(Candidate) || Candidate==this || (Ride && Ride==Candidate->Ride) ||
           !NightFlight::InLane(*Candidate,Eye,Axis,Surface.Distance,310.))return;
        if(Candidate->Body->TraceBody(Eye,Axis,Surface))Focus=Candidate;
    };
    if(const auto* Mode=World->GetAuthGameMode<ANightMode>())
    {
        for(ANightFighter* Other:Mode->Fighters)Consider(Other);
    }
    else for(TActorIterator<ANightFighter> It(World);It;++It)Consider(*It);
    const FVector Point=Eye+Axis*Surface.Distance;
    if(Surface.Distance<Limit)RangeMetres=FMath::RoundToInt(FVector::Dist(Anchor,Point)*.01);
    if(!Focus || NightFauna::InWay(World,Eye,Axis,Surface.Distance))return nullptr;
    if(Glass)return Focus;
    // The shoulder camera can see over cover that blocks the muzzle.
    const FVector Barrel=!Tool && Body->PropId()==Gun?Body->Muzzle():Anchor;
    const FVector Shoulder=NightFlight::ShoulderAt(*this,Barrel);
    if((!Tool && World->LineTraceTestByChannel(Shoulder,Barrel,ECC_Visibility,Q)) ||
        World->LineTraceTestByChannel(Barrel,Point,ECC_Visibility,Q) ||
        NightFauna::InWay(World,Barrel,(Point-Barrel).GetSafeNormal(),(Point-Barrel).Size()))return nullptr;
    return Focus;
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
    Burst.Rocket=Gear[Gun].Signature==4;
    if(Burst.Rocket)Burst.Path.Speed=4800.;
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
    bool Blocked=false;
    const double Align=NightHandling::Align(GlassProgress());
    if(Align>=1.)
    {
        // No aiming trace to a target or dependence on the displayed prop.
        const auto Line=ShotLine(Look);
        Burst.Origin=Line.Start;
        Axis=Line.Axis;
        Blocked=Line.Blocked;
    }
    else
    {
        const FVector Convergence=Burst.Trace(*Server,Camera,Axis,Burst.Path.Range).Point;
        FVector Barrel=Body->PropId()==Gun?Body->Muzzle():Anchor;
        FVector Shoulder=NightFlight::ShoulderAt(*this,Barrel);
        if(Align>0.)
        {
            const FVector Eye=GlassEye();
            Barrel=FMath::Lerp(Barrel,Eye+Axis*BarrelReach(),Align);
            Shoulder=FMath::Lerp(Shoulder,Eye,Align);
        }
        const FVector ClearAxis=(Barrel-Shoulder).GetSafeNormal(SMALL_NUMBER,Axis);
        Blocked=Burst.Trace(*Server,Shoulder,ClearAxis,FVector::Dist(Barrel,Shoulder)).Solid;
        Burst.Origin=Blocked?Shoulder:Barrel;
        if(Blocked)Axis=ClearAxis;
        else if(((Convergence-Burst.Origin)|Axis)>5.)Axis=(Convergence-Burst.Origin).GetSafeNormal();
    }
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightBoreShot")))
    {
        const FVector ViewAxis=Look.Vector();
        const double Gap=((Burst.Origin-Camera)^ViewAxis).Size();
        UE_LOG(LogTemp,Display,TEXT("Rail launch gun %d eye %s start %s lateral_cm %.6f angle_deg %.6f blocked %d"),
            Gun,*Camera.ToString(),*Burst.Origin.ToString(),Gap,
            FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Axis|ViewAxis,-1.,1.))),int(Blocked));
        TestLaunch={Camera,Burst.Origin,Axis,Blocked};
        TestLaunchAt=GetWorld()->GetTimeSeconds();
    }
#endif
    const float Spread=Blocked?0.f:FiringCone();
    Burst.Fan=G.Pellets>1 && Spread>0.f;
    Burst.Seed=int32(GetUniqueID()*196613U+(++Shots)*439681U);
    FRandomStream Pattern(Burst.Seed);
    for(int K=0;K<G.Pellets;++K)
        Burst.Rays.Emplace(FireRay(Pattern,Axis,Spread),K);
    // A single muzzle event carries the real cone and seed. Keep sending
    // the resolved direction for individual rounds and blocked barrels.
    BroadcastLaunch(Gun,Gear[Gun].Tier,Gear[Gun].Variant,Burst.Origin,
                    Burst.Fan?Axis:Burst.Rays[0].Axis,Burst.Seed,Burst.Fan?Spread:0.f,Burst.Fan?G.Pellets:1);
    ForceNetUpdate();
}

void ANightFighter::BroadcastLaunch_Implementation(int32 Kind,uint8 Tier,uint8 Variant,FVector_NetQuantize Start,
                                                    FVector_NetQuantizeNormal LaunchAxis,int32 Entropy,float Cone,uint8 Pellets)
{
    LastShot=Now();
    Bloom.Spent(Kind,Variant,LastShot);
    if(GetNetMode()==NM_DedicatedServer)return;
    LastMuzzle=Start;
    // Local foliage responds only to the viewed player's own shot.
    if(const auto* Watch=GetWorld()->GetFirstPlayerController();Watch && Watch->GetViewTarget()==this &&
       FNightVideo::ForController(Watch).Scenery)
        if(const auto* State=GetWorld()->GetGameState<ANightState>();State && IsValid(State->Island.Get()))
            State->Island->Rustle(Start);
    GetWorld()->GetSubsystem<UNightSound>()->Shot(this,Kind,Variant,Start,Start,ENightStrike::Air,Entropy,LaunchAxis);
    if(auto* Local=Cast<ANightPilot>(GetWorld()->GetFirstPlayerController()))Local->ReportShot(this,Kind,Variant);
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
        FX->Launch(Kind,Tier,Variant,Start,LaunchAxis,Entropy,Cone,Pellets);
}

void ANightFighter::BroadcastPelletMarks_Implementation(int32 Entropy,bool Audible,const TArray<FNightPelletMark>& Marks)
{
    if(GetNetMode()==NM_DedicatedServer || Marks.IsEmpty())return;
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
        for(const auto& Mark:Marks)
            FX->Impact(Mark.Point,Mark.Normal,NightRules::PelletSeed(Entropy,Mark.Index),Mark.Material,true);
    // One crack and one shell ejection per trigger, even on a flat wall.
    if(Audible)if(auto* Audio=GetWorld()->GetSubsystem<UNightSound>())
        Audio->Impact(Marks[0].Point,Marks[0].Material,Entropy);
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

#if !UE_BUILD_SHIPPING
bool NightFinaleTest(ANightMode& Mode,ANightFighter& Shooter)
{
    auto* World=Mode.GetWorld();
    if(World->GetNetMode()!=NM_Standalone || !Mode.Match->Practice || Mode.Fighters.Num()!=1)return false;
    // Use the real elimination path with all scoring disabled. No user
    // match, network ticket, locker change or submitted analytics.
    Shooter.ScoreIssued=true;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const bool Near=FParse::Param(FCommandLine::Get(),TEXT("NightPointBlank"));
    const double Range=Near?141.:1920.;
    const FVector Foot=Shooter.GetActorLocation()+FVector(Range,0.,0.);
    const FVector At=ANightIsland::At(Foot.X,Foot.Y,Shooter.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+1.);
    auto* Victim=World->SpawnActor<ANightFighter>(At,FRotator(0.,180.,0.),Params);
    if(!Victim)return false;
    Victim->Enter(TEXT("last"),TEXT("Last rival"),TEXT("sol"),true,324);
    Victim->Gliding=false;
    Victim->Health=1;
    Victim->Shield=0;
    Victim->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Victim->EquipRangePistol();
    for(int Frame=0;Frame<15;++Frame)Victim->Animate(1.f/30.f);
    if(!Victim->Body->Rig)return false;
    Mode.Fighters.Add(Victim);
    Mode.Match->Alive=Mode.Match->Field=2;
    Mode.Match->Practice=false;
    NightFlight::FVolley Shot;
    Shot.Shooter=&Shooter;
    Shot.Kind=Near?NightRules::Shotgun:NightRules::Sniper;
    Shot.Path=NightRules::Flight(Shot.Kind,0);
    Shot.Weapon=NightRules::Gun(Shot.Kind,0);
    Shot.Seed=639;
    const FVector Center=Victim->Body->CenterMass();
    for(double Offset:{0.,14.,-12.,27.})
    {
        Shot.Origin=Center-FVector(Range,0.,Offset);
        if(Shot.Trace(Mode,Shot.Origin,FVector::ForwardVector,Range+100.).Fighter==Victim)break;
    }
    for(int K=0;K<Shot.Weapon.Pellets;++K)Shot.Rays.Add(FVector::ForwardVector);
    const int Before=Shooter.Takedowns;
    Shot.Advance(Mode,.21);
    const auto& Path=Mode.Match->FinalShot;
    return Mode.Match->Phase==ENightPhase::Results && Shooter.Takedowns==Before+1 && Victim->Place==2 &&
        Shooter.Winner && Victim->FinalHold>0.f && Victim->FinalHold==Path.SlowSeconds() &&
        Path.At(0.).Equals(Shot.Origin,.1) && Path.At(1.).Equals(Path.Hit,.1) &&
        Shot.Path.Point(Shot.Origin,FVector::ForwardVector,Path.Flight).Equals(Path.Hit,.1);
}

bool NightCheckWildlife(ANightMode& Mode,ANightFighter& Shooter)
{
    if(!Mode.Wildlife || !Mode.Match->Practice)return false;
    auto& Habitat=*Mode.Wildlife;
    const int Before=Shooter.Takedowns,Alive=Mode.Match->Alive;
    int Hit=0;
    for(auto& Pair:Habitat.Residents)
    {
        auto* Animal=Pair.Value.Get();
        if(!Animal || Animal->Animal.Life<.27f)continue;
        const auto& Body=Animal->Animal;
        const FTransform Frame=Body.Transform();
        const FVector Center=Frame.TransformPositionNoScale(FVector(-4,0,Body.Hare?18:29));
        const FVector Across=Frame.GetUnitAxis(EAxis::Y);
        const FVector From=Center-Across*89.;
        FNightContact Probe;
        Probe.Distance=38.;
        if(Animal->Trace(From,Across,Probe))return false;
        Probe.Distance=164.;
        if(Animal->Trace(From+FVector(0,0,110),Across,Probe) || Animal->Trace(From,-Across,Probe))return false;
        if(!Animal->Trace(From,Across,Probe) || !FMath::IsNearlyEqual(Probe.Distance,76.,.02))return false;
        NightFlight::FVolley Shot;
        Shot.Shooter=&Shooter;
        Shot.Path=NightRules::Flight(NightRules::Pistol,0);
        Shot.Weapon=NightRules::Gun(NightRules::Pistol,0);
        Shot.Kind=NightRules::Pistol;
        Shot.Origin=From;
        Shot.Rays.Add(Across);
        if(Shot.Trace(Mode,From,Across,180.).Animal!=Pair.Key)continue; // real intervening cover
        Shot.Advance(Mode,.1);
        if(!Shot.Rays.IsEmpty() || !Animal->Pose.Fallen || !Habitat.Cleared.Contains(Pair.Key) ||
           Animal->Trace(From,Across,Probe))return false;
        ++Hit;
    }
    UE_LOG(LogTemp,Display,TEXT("Wildlife check. %d residents, %d hits, player eliminations %d, field delta %d"),
           Habitat.Residents.Num(),Hit,Shooter.Takedowns-Before,Mode.Match->Alive-Alive);
    return Hit>=1 && Habitat.CheckSky() && Shooter.Takedowns==Before && Mode.Match->Alive==Alive;
}
#endif
