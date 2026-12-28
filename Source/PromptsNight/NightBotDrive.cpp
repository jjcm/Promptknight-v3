#include "NightBotDrive.h"
#include "NightBuggy.h"
#include "NightCabin.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightPaving.h"
#include "Engine/World.h"

namespace NightBots
{
namespace Wheels
{
using Car=ANightBuggy;

static bool Open(const Car& Motor,const ANightFighter& Who,const ANightMode& Host)
{
    if(Motor.HP<120 || Motor.Airborne() || FMath::Abs(Motor.Speed())>260.f || Motor.FreeSeat()==INDEX_NONE)return false;
    if(!Motor.Aboard())return true;
    // Empty driver's seats are not invitations to take a stranger's crew.
    return Motor.HasDriver() && Motor.Driver->Bot && Who.SameSide(*Motor.Driver,*Host.Match);
}

static FVector Door(const Car& Motor,const FVector& Here)
{
    const auto& Body=Motor.GetActorTransform();
    const FVector Size=NightCabin::Bounds(Motor.Seats());
    FVector Point=Body.InverseTransformPosition(Here);
    Point.Z=0;
    const FVector Edge=Point.BoundToBox(-Size,Size);
    const FVector Out=(Point-Edge).GetSafeNormal2D(UE_SMALL_NUMBER,FVector::RightVector);
    return Body.TransformPosition(Edge+Out*72.);
}

// Probe the width of the body rather than its centre ray. Interpolate
// slopes a short segment at a time to avoid mistaking a ramp for a wall.
// Do not rely on a pedestrian navmesh to decide whether a four-seater fits.
struct FLane
{
    double Clear=0,Angle=0;
    bool Water=false;
};

static FLane Probe(const Car& Motor,const FCollisionQueryParams& Filter,double Angle,double Span)
{
    const FVector Origin=Motor.GetActorLocation();
    const FRotator Arc(0,Motor.GetActorRotation().Yaw+Angle,0);
    const FVector Dir=Arc.Vector();
    const FVector Size=NightCabin::Bounds(Motor.Seats());
    FLane Result{0.,Angle,false};
    const double Initial=ANightIsland::Height(Origin.X,Origin.Y);
    const bool Deck=Origin.Z-Initial>154.;
    const auto Box=FCollisionShape::MakeBox(FVector(24.,Size.Y+13.,44.));
    FVector From=Origin+FVector(0,0,98.);
    const double Total=Span+Size.X;
    for(double Start=0.;Start<Total;Start+=885.)
    {
        const double Run=FMath::Min(Total,Start+885.);
        FVector To=Origin+Dir*Run;
        const double Terrain=ANightIsland::Height(To.X,To.Y);
        if(!Deck && Terrain<72.)
        {
            Result.Water=true;
            break;
        }
        To.Z=(Deck?Origin.Z:Terrain)+98.;
        const double Grade=(To.Z-From.Z)/(Run-Start);
        if(!Deck && (Grade<-.88 || Grade>.75))break;
        FHitResult Hit;
        // ECC_Pawn is the channel the real vehicle hull sweeps. Other
        // cars, bystanders and environmental solids all affect the plan.
        const auto Tilt=FRotationMatrix::MakeFromXZ(To-From,FVector::UpVector).ToQuat();
        if(Motor.GetWorld()->SweepSingleByChannel(Hit,From,To,Tilt,ECC_Pawn,Box,Filter))
        {
            Result.Clear=FMath::Max(0.,Start+(Run-Start)*Hit.Time-Size.X);
            break;
        }
        Result.Clear=FMath::Max(0.,Run-Size.X);
        From=To;
    }
    return Result;
}

static bool CanWait(const Car& Motor,const ANightFighter& Who,const ANightMode& Host)
{
    if(!Who.BotSquad || Motor.FreeSeat()==INDEX_NONE)return false;
    for(const ANightFighter* Mate:Host.Fighters)
    {
        if(!IsValid(Mate) || Mate==&Who || !Mate->Standing() || Mate->Gliding || Mate->Ride ||
           !Who.SameSide(*Mate,*Host.Match) || Mate->Quarry.IsValid())continue;
        if(FVector::DistSquared2D(Motor.GetActorLocation(),Mate->GetActorLocation())<FMath::Square(2250.))return true;
    }
    return false;
}

static double Turn(const FVector& Direction,double Yaw)
{
    return FMath::FindDeltaAngleDegrees(Yaw,Direction.Rotation().Yaw);
}
}

void FBotTrip::Cancel(float T,bool Inaccessible)
{
    if(Inaccessible && Candidate.IsValid())
    {
        Skipped=Candidate;
        ParkedAt=Candidate->GetActorLocation();
        AvoidUntil=T+60.f;
    }
    Candidate.Reset();
    NextCheck=T+2.55f;
}

bool FBotTrip::Approach(ANightFighter& Who,ANightMode& Host,const FNightCircle& Zone,ERole Style,
    FVector& Goal,float T,bool Balked,bool Urgent)
{
    const FVector Here=Who.GetActorLocation();
    const bool Fan=Style==ERole::Daredevil;
    if(Candidate.IsValid())
    {
        if(Balked || T>=WalkUntil)Cancel(T,true);
        else if(!Wheels::Open(*Candidate.Get(),Who,Host))Cancel(T);
    }
    if(!Candidate.IsValid())
    {
        if(T<NextCheck || Who.Gliding || Who.IsGuard())return false;
        NextCheck=T+1.25f+float((Traits(Who.RoamSeed)>>4)&15)*.06f;
        const double Length=FVector::Dist2D(Here,Goal);
        const bool Seek=Zone.NextRadius>5500. && Length>(Fan?4860.:8430.);
        if(!Seek && !Who.BotSquad)return false;
        if(Here.Z-ANightIsland::Height(Here.X,Here.Y)>238.)return false;
        double Cost=MAX_dbl;
        for(ANightBuggy* Motor:Host.Motors)
        {
            if(!IsValid(Motor) || !Wheels::Open(*Motor,Who,Host))continue;
            const FVector Place=Motor->GetActorLocation();
            const double ToCar=FVector::Dist2D(Here,Place);
            const bool Join=Motor->HasDriver();
            if(!Join && T<AvoidUntil && Skipped.Get()==Motor &&
               FVector::DistSquared(Place,ParkedAt)<FMath::Square(625.) &&
               (ToCar>535. || !Motor->CanUse(Who)))continue;
            if(Join)
            {
                if(ToCar>2460.)continue;
            }
            else
            {
                if(!Seek || ToCar>Profiles[int(Style)].Car || !Zone.Contains(Place,780.f))continue;
                const double FromCar=FVector::Dist2D(Place,Goal);
                if(ToCar+(FromCar/4.2)>Length*(Fan?1.25:Urgent?.69:.85))continue;
                if(Urgent && FVector2D::Distance(Zone.Next,FVector2D(Place))>
                    FVector2D::Distance(Zone.Next,FVector2D(Here))+180.)continue;
            }
            const double Price=Join?ToCar-10000.:ToCar+FVector::Dist2D(Place,Goal)*.22-
                (Who.BotSquad && Motor->Seats()>1?1450.:0.);
            if(Price>=Cost)continue;
            Cost=Price;
            Candidate=Motor;
        }
        if(!Candidate.IsValid())return false;
        Destination=Goal;
        WalkUntil=T+5.5f+float(FVector::Dist2D(Candidate->GetActorLocation(),Here)/317.);
#if !UE_BUILD_SHIPPING
        ++Attempts;
#endif
    }
    Goal=Wheels::Door(*Candidate.Get(),Here);
    // The travel allowance covers the long walk. Once beside the car,
    // allow a few steps to find a seat even if the street chart ends
    // before its door. Stop trying if the actual boarding test fails.
    if(FVector::DistSquared2D(Here,Goal)<FMath::Square(495.))
        WalkUntil=FMath::Min(WalkUntil,T+3.6f);
    return true;
}

bool FBotTrip::Enter(ANightFighter& Who,ANightMode& Host,float T)
{
    auto* Motor=Candidate.Get();
    if(!Motor || FVector::DistSquared2D(Motor->GetActorLocation(),Who.GetActorLocation())>FMath::Square(535.))return false;
    if(!Wheels::Open(*Motor,Who,Host)){Cancel(T);return false;}
    if(!Motor->Board(Who))return false;
    Candidate.Reset();
    Keys=ANightBuggy::Brake;
    Who.Quarry.Reset();
    CourseAt=ReverseTo=0;
    CheckAt=Started=LastGain=T;
    Rest=Motor->GetActorLocation();
    Closest=MAX_dbl;
    PreviousArc=0;
    Backups=0;
    Exiting=Reversing=false;
    WaitUntil=T+(Wheels::CanWait(*Motor,Who,Host)?4.55f:.25f);
#if !UE_BUILD_SHIPPING
    ++Boards;
#endif
    return true;
}

bool FBotTrip::Exit(ANightFighter& Who,ANightBuggy& Motor,float T)
{
    if(!Exiting){Exiting=true;StoppingAt=T;}
    const bool Driver=Motor.Driver==&Who;
    if(Driver)Motor.SetPedals(ANightBuggy::Brake);
    if(Motor.Airborne() || FMath::Abs(Motor.Speed())>295.f)return false;
    if(!Motor.LeaveRider(Who))
    {
        // A blocked door is not a teleport. Nudge the car free and retry.
        if(Driver && T>StoppingAt+1.2f)
        {
            Exiting=false;
            ReverseTo=T+.68f;
            CourseAt=0;
            PreviousArc=PreviousArc>0?-74.:74.;
            Reversing=true;
        }
        return false;
    }
    NextCheck=T+11.f;
    Exiting=false;
    Candidate.Reset();
    Who.Quarry.Reset();
#if !UE_BUILD_SHIPPING
    ++Exits;
#endif
    return true;
}

uint8 FBotTrip::Drive(ANightFighter& Who,ANightMode& Host,ERole Style,const FNightCircle& Zone,ANightFighter* Enemy,float T)
{
    using Car=ANightBuggy;
    Car& Motor=*Who.Ride;
    const FVector Here=Motor.GetActorLocation();
    const double Yaw=Motor.GetActorRotation().Yaw;
    const double Speed=FMath::Abs(Motor.Speed());
    const bool Fan=Style==ERole::Daredevil;
    if(T<WaitUntil && !Enemy && Wheels::CanWait(Motor,Who,Host))return Car::Brake;
    const bool InRain=!Zone.Contains(Here,620.f);
    const double Outside=FVector2D::Distance(FVector2D(Destination),Zone.Next)-Zone.NextRadius;
    if(InRain || Outside>FMath::Max(1800.,double(Zone.UntilClosed)*340.))
    {
        // Head for a point well inside the next circle before dismounting.
        const FVector2D At=Zone.Next+(FVector2D(Here)-Zone.Next).GetSafeNormal()*Zone.NextRadius*.65;
        Destination=ANightIsland::At(At.X,At.Y);
        Closest=MAX_dbl;
    }
    const double Gap=FVector::Dist2D(Here,Destination);
    const FVector Ahead=FRotator(0,Yaw,0).Vector();
    const FVector Delta=Enemy?Enemy->GetActorLocation()-Here:FVector::ZeroVector;
    const double Rival=Enemy?Delta.Size2D():MAX_dbl;
    const bool Ram=Enemy && !Enemy->Downed && !Enemy->Ride && FMath::Abs(Delta.Z)<280. &&
        Rival<(Fan?5790.:2550.) && (Ahead|Delta.GetSafeNormal2D())>(Fan?.52:.91);
    const double StopRange=Speed*Speed/(2.*(1870.+1110.*Motor.Traction()));
    if(!Reversing && (Motor.HP<68 || T-Started>76.f || Backups>=4 ||
       (!InRain && !Ram && (Gap<960.+StopRange || Zone.NextRadius<3550. || (Rival<2110. && Speed<715.))) ||
       (!InRain && T-LastGain>12.f)))
    {
        Exit(Who,Motor,T);
        return Car::Brake;
    }
    if(T<ReverseTo)
    {
        if(Speed>1050.)return Car::Brake;
        return Car::Back|(PreviousArc>=0?Car::Left:Car::Right);
    }
    if(Reversing){Reversing=false;Rest=Here;CheckAt=T;}
    if(Gap<Closest-280.){LastGain=T;Closest=Gap;}
    FCollisionQueryParams Filter(SCENE_QUERY_STAT(BotRoad),false,&Motor);
    for(int I=0;I<Motor.Seats();++I)if(auto* Rider=Motor.Rider(I))Filter.AddIgnoredActor(Rider);
    FVector Target=Destination;
    if(Ram)
    {
        Filter.AddIgnoredActor(Enemy);
        Target=Enemy->GetActorLocation()+Enemy->GetVelocity()*FMath::Min(.72,Rival/FMath::Max(900.,Speed))*.81;
#if !UE_BUILD_SHIPPING
        ++Rams;
#endif
    }
    else if(Gap>5100.)
    {
        FVector2D Turn;
        if(NightPaving::Guide(FVector2D(Here),FVector2D(Target),FMath::Clamp(860.+Speed*.53,1060.,2550.),Turn))
            Target=FVector(Turn,Here.Z);
    }
    const double Desire=Wheels::Turn(Target-Here,Yaw);
    const double Horizon=FMath::Clamp(940.+StopRange+Speed*.62,1450.,5350.);
    const auto Nose=Wheels::Probe(Motor,Filter,0.,Horizon);
    double Best=-MAX_dbl,Arc=FMath::Clamp(Desire,-88.,88.),Open=0.,PreviousArcTarget=Arc;
    // On a straight stretch the first clear lane wins. Probe more
    // headings only when approaching obstacles or negotiating a hairpin.
    for(double Offset:{0.,-19.,19.,-41.,41.,-67.,67.,-96.,96.})
    {
        const double Angle=FMath::Clamp(Arc+Offset,-106.,106.);
        const auto Lane=FMath::Abs(Angle)<2.?Nose:Wheels::Probe(Motor,Filter,Angle,Horizon);
        const double Score=Lane.Clear-Horizon*(FMath::Abs(FMath::FindDeltaAngleDegrees(Desire,Angle))*.0053+
            FMath::Abs(Angle-PreviousArc)*.0012)-(Lane.Water?650.:0.);
        if(Score>Best)
        {
            Best=Score;
            Open=Lane.Clear;
            PreviousArcTarget=Angle;
        }
        if(Offset==0. && Lane.Clear>=Horizon-.01)break;
    }
    Arc=PreviousArcTarget;
    if(T>CheckAt+1.85f)
    {
        const double Moved=FVector::Dist2D(Rest,Here);
#if !UE_BUILD_SHIPPING
        Odometer+=float(Moved);
#endif
        if(Moved>1650.)Backups=0;
        Rest=Here;
        CheckAt=T;
        if(Moved<270.)Arc=Arc<0.?-85.:85.;
    }
    if(Speed<465. && (Nose.Clear<230. || FMath::Abs(Desire)>112. || Open<245. ||
        (FMath::Abs(Arc)>80. && T-LastGain>1.25f)))
    {
        ++Backups;
        const auto Behind=Wheels::Probe(Motor,Filter,180.,830.);
        if(Behind.Clear>=260.)
        {
            Reversing=true;
            ReverseTo=T+float(FMath::Clamp(Behind.Clear/764.,.52,1.17));
            PreviousArc=Arc;
            return Car::Back|(Arc>=0.?Car::Left:Car::Right);
        }
        if(Nose.Clear<255.){Exit(Who,Motor,T);return Car::Brake;}
    }
    // Counter-steer on the approach to the lane, accounting for gradual
    // steering return. One tap on the brake tightens sharp entries.
    const double Turn=Arc-Motor.Turn()*FMath::Min(13.,Speed*.013);
    uint8 Controls=FMath::Abs(Turn)<2.8?0:Turn>0?Car::Right:Car::Left;
    const double Bend=FMath::Abs(Arc);
    const double Cruise=FMath::Lerp(Fan?2990.:2350.,615.,FMath::SmoothStep(9.,69.,Bend));
    const bool Straight=Bend<7. && Nose.Clear>=Horizon-.01 && Open>=Horizon-.01;
    if((Nose.Clear<StopRange+Speed*.21 && Speed>475.) || Speed>Cruise+225.)Controls|=Car::Brake;
    else if(Speed<Cruise)
    {
        Controls|=Car::Gas;
        if(Straight && (Fan || InRain || Motor.Traction()>.71f || Ram) &&
           Speed>1280. && (Gap>5950. || Ram) && Motor.Fuel()>.08f)
            Controls|=Car::Boost;
    }
    PreviousArc=Arc;
    return Controls;
}

void FBotTrip::Update(ANightFighter& Who,ANightMode& Host,ERole Style,const FNightCircle& Zone,ANightFighter* Enemy,float T)
{
    ANightBuggy* Motor=Who.Ride;
    if(!Motor)return;
    if(Motor->Driver!=&Who)
    {
        if(!Motor->HasDriver() || !Who.SameSide(*Motor->Driver,*Host.Match) || Motor->HP<68)
            Exit(Who,*Motor,T);
        return;
    }
    if(Exiting){Exit(Who,*Motor,T);return;}
    if(T>=CourseAt)
    {
#if !UE_BUILD_SHIPPING
        const uint8 Previous=Keys;
#endif
        CourseAt=T+.118f;
        Keys=Drive(Who,Host,Style,Zone,Enemy,T);
#if !UE_BUILD_SHIPPING
        if(Keys!=Previous)++Changes;
        if((Keys&ANightBuggy::Boost) && !(Previous&ANightBuggy::Boost))++Boosts;
        Top=FMath::Max(Top,FMath::Abs(Motor->Speed()));
#endif
    }
    if(Who.Ride)Motor->SetPedals(Keys);
    Who.BotLook=FRotator(0,Motor->GetActorRotation().Yaw,0);
}
}
