#include "NightBuggy.h"
#include "NightChest.h"
#include "NightProfiling.h"
#include "Async/Async.h"
#include <atomic>
#include "NightEvents.h"
#include "NightMotorArt.h"
#include "NightMotorTune.h"
#include "Camera/PlayerCameraManager.h"
#include "NightCabin.h"
#include "NightSupport.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightTile.h"
#include "NightFighter.h"
#include "Performer.h"
#include "NightPilot.h"
#include "NightAtlas.h"
#include "NightDestinations.h"
#include "NightFX.h"
#include "NightSound.h"
#include "NightBook.h"
#include "ReefGeometry.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWave.h"

namespace
{
    using V=FVector;
    const V Nose(0,0,79);

    // On a high bank the door may be above the rider's shoulders or
    // down beside a knee. Keep the same interaction reach and measure
    // from the upright capsule axis. Local is relative to the chassis.
    double DoorGap2(const FTransform& Car,V Local,V Bounds)
    {
        const FBox Box(-Bounds,Bounds);
        const double Mid=Box.ComputeSquaredDistanceToPoint(Local);
        const V Up=Car.InverseTransformVectorNoScale(V::UpVector);
        if(Up.Z>=.78 || Mid<=FMath::Square(143.))return Mid;
        const V Axis=Up*50.;
        return FMath::Min3(Mid,Box.ComputeSquaredDistanceToPoint(Local+Axis),Box.ComputeSquaredDistanceToPoint(Local-Axis));
    }
}

ANightBuggy::ANightBuggy()
{
    bReplicates=true;
    bAlwaysRelevant=true;
    SetReplicateMovement(false);
    SetNetUpdateFrequency(24);
    SetMinNetUpdateFrequency(2);
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Suspension")));
    Hull=CreateDefaultSubobject<UBoxComponent>(TEXT("Chassis"));
    Hull->SetupAttachment(RootComponent);
    Hull->SetRelativeLocation(Nose);
    Hull->SetBoxExtent(NightCabin::Bounds(Capacity));
    Hull->SetGenerateOverlapEvents(false);
    Hull->SetCanEverAffectNavigation(false);
    Hull->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Hull->CanCharacterStepUpOn=ECB_No;
}
void ANightBuggy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ANightBuggy,Motor);
    DOREPLIFETIME(ANightBuggy,Driver);
    DOREPLIFETIME(ANightBuggy,RadioAt);
    DOREPLIFETIME(ANightBuggy,Capacity);
    DOREPLIFETIME(ANightBuggy,Passengers);
    DOREPLIFETIME(ANightBuggy,HP);
    DOREPLIFETIME(ANightBuggy,Livery);
    DOREPLIFETIME_CONDITION(ANightBuggy,Edition,COND_InitialOnly);
}
void ANightBuggy::BeginPlay()
{
    Super::BeginPlay();
    if(HasAuthority())
    {
        Hub=GetActorLocation();
        Angle=GetActorRotation();
        Ready=true;
        SendFrame();
    }
    else if(!Ready)OnRep_Motor();
}
void ANightBuggy::EndPlay(const EEndPlayReason::Type Reason)
{
    for(UAudioComponent* Loop:Engine)if(IsValid(Loop))Loop->Stop();
    Super::EndPlay(Reason);
}

void ANightBuggy::Park(ANightMode& Match,const ANightIsland& Island)
{
    FRandomStream Dice(Match.Match->Seed^0x2e7078);
    for(int I=0;I<8;++I)ParkCoast(Match,Island,I,Dice);
}

void ANightBuggy::ParkCoast(ANightMode& Match,const ANightIsland& Island,int I,FRandomStream& Dice)
{
    auto* World=Match.GetWorld();
    const auto& Lots=NightReach::Lots();
    auto Space=[&](V P,double Heading,int Seats)
    {
        if(P.Z<89 || ANightIsland::Normal(P.X,P.Y).Z<.978)return false;
        if(Match.Match->Practice && FMath::PointDistToSegment(V(P.X,P.Y,0.),
            NightDestinations::SnowFoot,NightDestinations::SnowCrest)<640.)return false;
        for(const ANightBuggy* Other:Match.Motors)
            if(V::DistSquared2D(P,Other->GetActorLocation())<FMath::Square(11700.))return false;
        const FRotator Rot(0,Heading,0);
        const V Exit=Rot.Vector()*(Seats==4?442.:362.);
        if(!Island.Room(P,Seats==4?380:324) || !Island.Room(P+Exit,234))return false;
        for(int K=0;K<4;++K)
        {
            const V Q=P+Rot.RotateVector(NightCabin::Axle(Seats,K));
            if(FMath::Abs(ANightIsland::Height(Q.X,Q.Y)-P.Z)>24.)return false;
        }
        return !World->OverlapBlockingTestByChannel(P+V(0,0,145.),Rot.Quaternion(),ECC_Pawn,FCollisionShape::MakeBox(NightCabin::Bounds(Seats)+V(52,86,56)));
    };
    auto Spawn=[&](V P,double Heading,int Color,int Seats,bool Alt)
    {
        if(!Space(P,Heading,Seats))return false;
        const FRotator Rot=FRotationMatrix::MakeFromZX(ANightIsland::Normal(P.X,P.Y),FRotator(0,Heading,0).Vector()).Rotator();
        auto* Car=World->SpawnActor<ANightBuggy>(P+V(0,0,2),Rot);
        if(!Car)return false;
        Car->Livery=Color;
        Car->Edition=Alt;
        Car->SetLayout(Seats);
        Match.Motors.Add(Car);
        return true;
    };
    {
        TArray<int> List;
        for(int K=0;K<Lots.Num();++K)
            if(NightReach::Climate(FVector2D(Lots[K].Origin)).Region()==I)List.Add(K);
        for(int J=List.Num()-1;J>0;--J)List.Swap(J,Dice.RandRange(0,J));
        // First offer each landmark a bay. Smaller settlements fill the
        // remaining slots. No random number is taken from the loot stream.
        List.StableSort([&](int A,int B){return (Lots[A].Kind/10==4)>(Lots[B].Kind/10==4);});
        int Count=0;
        for(int Index:List)
        {
            const auto& S=Lots[Index];
            for(int Try=0;Try<24;++Try)
            {
                const double Theta=S.Yaw+(Try<6?(Try%2?1:-1)*(.16+Try*.105):Dice.FRandRange(-PI,PI));
                const double Range=S.Radius+Dice.FRandRange(460.,1330.);
                const V P=ANightIsland::At(S.Origin.X+FMath::Cos(Theta)*Range,S.Origin.Y+FMath::Sin(Theta)*Range);
                if(Spawn(P,FMath::RadiansToDegrees(Theta)+(Try%2?55:-55),I,Count%3==0?4:Count%3==1?2:1,((I+Count/3)%2)!=0)){++Count;break;}
            }
            if(Count>=8)break;
        }
        UE_LOG(LogTemp,Display,TEXT("Night parking %s %d bays"),NightReach::Region(I),Count);
    }
}

bool ANightBuggy::HasDriver() const {return IsValid(Driver);}
bool ANightBuggy::ToggleRadio(const ANightFighter& F,int Ticket)
{
    if(!HasAuthority() || Driver!=&F || F.Ride!=this || Ticket<=0 || Ticket!=F.DriveTicket ||
       HP<=0 || !F.Standing())return false;
    if(StationEpoch<0.f)StationEpoch=NightRules::Now(GetWorld());
    RadioAt=RadioOn()?-1.f:StationEpoch;
    OnRep_Radio();
    ForceNetUpdate();
    return true;
}
void ANightBuggy::OnRep_Radio()
{
    if(RadioAt>=0.f && GetNetMode()!=NM_DedicatedServer)
        if(auto* Audio=GetWorld()->GetSubsystem<UNightSound>())Audio->Tune(*this);
}
void ANightBuggy::SetLayout(int Seats)
{
    if(!HasAuthority() || HasDriver() || Paint || (Seats!=1 && Seats!=2 && Seats!=4))return;
    Capacity=Seats;
    Passengers.SetNum(Seats-1);
    OnRep_Layout();
    ForceNetUpdate();
}
void ANightBuggy::OnRep_Layout()
{
    Hull->SetBoxExtent(NightCabin::Bounds(Capacity));
}
const TCHAR* ANightBuggy::ModelName() const
{
    if(Edition)return Capacity==4?TEXT("RIDGE HAULER"):Capacity==2?TEXT("SUNSET GT"):TEXT("DUST DEVIL");
    return Capacity==4?TEXT("REEF ROVER"):Capacity==2?TEXT("TIDE RUNNER"):TEXT("DUNE BUGGY");
}
ANightFighter* ANightBuggy::Rider(int Index) const
{
    auto* F=Index==0?Driver.Get():Passengers.IsValidIndex(Index-1)?Passengers[Index-1].Get():nullptr;
    return IsValid(F)?F:nullptr;
}
int ANightBuggy::FreeSeat() const
{
    if(!PracticeSkins.IsEmpty())return HasDriver()?INDEX_NONE:0;
    for(int I=0;I<Capacity;++I)if(!Rider(I))return I;
    return INDEX_NONE;
}
int ANightBuggy::Place(const ANightFighter* F) const
{
    if(F)for(int I=0;I<Capacity;++I)if(Rider(I)==F)return I;
    return INDEX_NONE;
}
int ANightBuggy::Riders() const
{
    int N=0;
    for(int I=0;I<Capacity;++I)N+=Rider(I)!=nullptr;
    return N;
}
bool ANightBuggy::CanUse(const ANightFighter& F) const
{
    const int Index=FreeSeat();
    if(Index==INDEX_NONE || HP<=0 || !F.Alive() || F.Gliding || F.Staged || F.Ride || F.HandsBusy() ||
       F.SlideProgress()>=0 || F.SwingPhase()>=0)return false;
    const V From=F.GetActorLocation();
    const V Local=GetActorTransform().InverseTransformPosition(From)-Nose;
    // The standing capsule's center is above the door test on the roof.
    // Measure the lower cap against the tilted top of the actual hull.
    // Accept a small suspension / replication gap, including the landing frame.
    const V Bounds=NightCabin::Bounds(Capacity);
    const auto* Capsule=F.GetCapsuleComponent();
    const double Radius=Capsule->GetScaledCapsuleRadius();
    const V Cap=Local-GetActorTransform().InverseTransformVectorNoScale(V::UpVector)*
        (Capsule->GetScaledCapsuleHalfHeight()-Radius);
    const bool Roof=FMath::Abs(Cap.X)<=Bounds.X+8. && FMath::Abs(Cap.Y)<=Bounds.Y+8. &&
        FMath::Abs(Cap.Z-Radius-Bounds.Z)<=14.;
    if(!Roof && (Air || F.GetCharacterMovement()->IsFalling() || FMath::Abs(Local.Z)>125. ||
        DoorGap2(GetActorTransform(),Local,Bounds)>FMath::Square(146.)))return false;
    FCollisionQueryParams Filter(SCENE_QUERY_STAT(NightBoard),false,&F);
    Filter.AddIgnoredActor(this);
    return !GetWorld()->LineTraceTestByChannel(From,SeatAt(Index).GetLocation(),ECC_Visibility,Filter);
}
ANightBuggy* ANightBuggy::Underfoot(const ANightFighter& F)
{
    auto* Base=Cast<UPrimitiveComponent>(F.GetMovementBaseObject());
    auto* Car=Base?Cast<ANightBuggy>(Base->GetOwner()):nullptr;
    return IsValid(Car) && Car->CanUse(F)?Car:nullptr;
}
ANightBuggy* ANightBuggy::Nearby(const ANightFighter& F)
{
    if(auto* Car=Underfoot(F))return Car;
    ANightBuggy* Best=nullptr;
    double D=FMath::Square(480.);
    for(TActorIterator<ANightBuggy> It(F.GetWorld());It;++It)
    {
        const double Gap=V::DistSquared(It->GetActorLocation(),F.GetActorLocation());
        if(Gap<D && It->CanUse(F)){Best=*It;D=Gap;}
    }
    return Best;
}

bool ANightBuggy::Board(ANightFighter& F)
{
    if(!HasAuthority() || !CanUse(F))return false;
    F.Release();
    F.ReloadAt=F.SwapAt=F.HealAt=-20.f;
    F.UnCrouch();
    F.Travel()->UnCrouch(false);
    const auto EntryLook=F.Sight();
    F.Ride=this;
    if(++F.DriveTicket==0)++F.DriveTicket;
    const int Index=FreeSeat();
    if(Index==0)
    {
        Driver=&F;
        SetPedals(0);
        OnRep_Driver();
    }
    else
    {
        Passengers[Index-1]=&F;
        F.SeatHeading=FRotator::CompressAxisToShort(EntryLook.Yaw);
        F.Pitch=EntryLook.Pitch;
        // Keep the active gun, drawing the first available slot if the
        // player approached the door with a hammer out.
        if(!F.Gear.IsValidIndex(F.Gun) || !F.Gear[F.Gun].Equipped)
            for(int K=0;K<F.Gear.Num();++K)if(F.Gear[K].Equipped){F.Gun=K;break;}
        if(F.Gear.IsValidIndex(F.Gun) && F.Gear[F.Gun].Equipped)F.Mallet=false;
    }
    F.OnRep_Ride();
    F.ForceNetUpdate();
    ForceNetUpdate();
    return true;
}
bool ANightBuggy::FindExit(V& To,bool Forced,const ANightFighter* Who) const
{
    if(!Who)Who=Driver.Get();
    const int Index=Place(Who);
    if(Index==INDEX_NONE)return false;
    const V Bounds=NightCabin::Bounds(Capacity);
    UWorld* World=GetWorld();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NightExitCar),false,this);
    Q.AddIgnoredActor(Who);
    const auto Shape=FCollisionShape::MakeCapsule(38.2f,88.f);
    const FRotator Flat(0,Angle.Yaw,0);
    const V Door=SeatAt(Index).GetLocation();
    const FTransform Chassis=GetActorTransform();
    // Ignore our own shell along the path from the seat, but never
    // accept a destination overlapping it, including under a high door.
    FCollisionQueryParams Footing(SCENE_QUERY_STAT(NightStandByCar),false,Who);
    TOptional<V> Reserve;
    double Best=MAX_dbl;
    const double FootLimit=Who->Travel()->GetWalkableFloorZ();
    auto Try=[&](V P,bool Wide,bool Bank)
    {
        FHitResult Hit;
        const double Top=Bank?41.:160.;
        if(!World->LineTraceSingleByChannel(Hit,P+V(0,0,Top),P-V(0,0,Forced?2400.:240.),ECC_Pawn,Q) ||
           Hit.ImpactNormal.Z<(Bank?FootLimit:.73) || Hit.ImpactPoint.Z<10. || Cast<APawn>(Hit.GetActor()))return false;
        if(Bank && !Cast<UNightTile>(Hit.GetComponent()))return false;
        const V Stand=Hit.ImpactPoint+V(0,0,90.6+38.*(1./Hit.ImpactNormal.Z-1.));
        const V Local=Chassis.InverseTransformPosition(Stand)-Nose;
        const double Reach2=DoorGap2(Chassis,Local,Bounds);
        const bool Close=FMath::Abs(Local.Z)<=120. && Reach2<=FMath::Square(143.);
        if(Wide && !Close)return false;
        if(World->OverlapBlockingTestByChannel(Stand,FQuat::Identity,ECC_Pawn,Shape,Footing) ||
           World->SweepTestByChannel(Door,Stand,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(36.),Q))return false;
        if(!Forced)
        {
            bool Stable=true;
            if(Hit.ImpactNormal.Z<.84)
            {
                FHitResult Support;
                Stable=World->SweepSingleByChannel(Support,Stand,Stand-V(0,0,10.),FQuat::Identity,ECC_Pawn,Shape,Q)
                    && Support.ImpactNormal.Z>=FootLimit;
            }
            if(!Close || !Stable)
            {
                const double Score=Reach2+(Stable?0.:1000000.);
                if(Score<Best){Reserve=Stand;Best=Score;}
                return false;
            }
        }
        To=Stand;
        return true;
    };
    const V SeatOrigin=NightCabin::Station(Capacity,Index);
    const V Extra=Bounds-NightCabin::Bounds(1);
    if(Capacity>1)
    {
        for(double Gap:{98.,76.,131.})
        for(double Side:{FMath::Sign(SeatOrigin.Y),-FMath::Sign(SeatOrigin.Y)})
            if(Try(Hub+Flat.RotateVector(V(SeatOrigin.X-15.,Side*(Bounds.Y+Gap),0.)),false,false))return true;
    }
    for(double Multiplier:{1.,1.32,1.7,2.2})
    {
        if(!Forced && Multiplier>1.36)break;
        for(V Aim:{V(0,-232,0),V(0,232,0),V(0,-187,0),V(0,187,0),V(-269,0,0),V(269,0,0),V(151,-186,0),V(151,186,0),V(-147,-186,0),V(-147,186,0)})
        {
            const bool Wide=FMath::Abs(Aim.Y)==232.;
            if(Wide && (Multiplier>1. || Forced))continue;
            Aim+=V(FMath::Sign(Aim.X)*Extra.X,FMath::Sign(Aim.Y)*Extra.Y,0.);
            if(Try(Hub+Flat.RotateVector(Aim*Multiplier),Wide,false))return true;
        }
        if(Multiplier==1. && !Forced && Chassis.GetUnitAxis(EAxis::Z).Z<.94)
        {
            // Flat offsets can land metres below a banked door. Search
            // just beyond the sills in the tilted car's own frame, then
            // validate the full upright capsule against real terrain.
            for(double Side:{202.,225.,180.})
            for(double X:{0.,-89.,89.,-159.,159.,-198.,198.})
            for(double Hand:{-1.,1.})
                if(Try(Chassis.TransformPosition(V(X,Hand*(Side+Extra.Y),86.)),false,true))return true;

            // On a crossfall both doors can open over unwalkable ground.
            // Follow the rounded corners of the interaction area to look
            // for a shelf beyond a fender or beside either bumper.
            for(double Radius:{94.,131.,155.,175.})
            for(int Sector=0;Sector<=9;++Sector)
            {
                const double T=Sector*(UE_DOUBLE_PI/18.);
                const double X=Bounds.X+Radius*FMath::Cos(T),Y=Bounds.Y+Radius*FMath::Sin(T);
                for(double Fx:{1.,-1.})for(double Fy:{-1.,1.})
                    if(Try(Chassis.TransformPosition(V(X*Fx,Y*Fy,48.)),false,true))return true;
            }
        }
    }
    if(Reserve.IsSet()){To=Reserve.GetValue();return true;}
    if(!Forced)return false;
    To=Hub+Flat.RotateVector(V(SeatOrigin.X,SeatOrigin.Y,246));
    return true;
}
bool ANightBuggy::Leave(bool Forced)
{
    return HasDriver() && LeaveRider(*Driver,Forced);
}
bool ANightBuggy::LeaveRider(ANightFighter& F,bool Forced)
{
    if(!HasAuthority() || F.Ride!=this)return false;
    const int Index=Place(&F);
    V To;
    if(Index==INDEX_NONE || !FindExit(To,Forced,&F))return false;
    if(Index==0)
    {
        RadioAt=-1.f;
        Driver=nullptr;
        SetPedals(Brake);
        // The driver's seat stays free. A passenger may be aiming a weapon,
        // so keep their exact seat, control mode and boarding ticket.
        OnRep_Driver();
    }
    else Passengers[Index-1]=nullptr;
    F.Ride=nullptr;
    F.SetActorLocation(To,false,nullptr,ETeleportType::TeleportPhysics);
    F.OnRep_Ride();
    F.ClientExitMotor(To);
    F.Release();
    F.ForceNetUpdate();
    ForceNetUpdate();
    return true;
}

void ANightBuggy::OnRep_Driver()
{
    // A parked actor ticks every third of a second. Wake its scheduler on
    // entry and never charge the first steering command for that idle span.
    FreshSeat=HasDriver();
    PrimaryActorTick.UpdateTickIntervalAndCoolDown(0.f);
    AtRest=0;
    History.Reset();
    Ramp=PreviewRamp=0;
    RampView={};
    Launched=false;
    Inputs.Reset();
    Correction.Reset();
    RunUp={};
    if(GetNetMode()!=NM_DedicatedServer && FApp::CanEverRender())
        GetWorld()->GetSubsystem<UNightSound>()->At(Driver,HasDriver()?"MotorOn":"MotorOff",GetActorLocation(),.46f);
}
void ANightBuggy::SetPedals(uint8 Buttons)
{
    Pedals=Buttons&Controls;
    LastPedals=NightRules::Now(GetWorld());
}
void ANightBuggy::PredictPedals(uint8 Buttons,uint16 Ticket,uint16& Clock,uint16& Held)
{
    // A stall before pressing W is time spent parked. Don't give a
    // fresh press the whole hitch locally or date it before the hitch
    // on the server. Held throttle and moving cars keep every substep.
    const bool Starting=!(Pedals&(Gas|Back)) && (Buttons&(Gas|Back)) &&
        !Air && !Rebound.Moving() && FMath::Abs(Pace)<1.f && LastDriveFrame!=GFrameCounter;
    const double Rest=Starting?FMath::Clamp(GetWorld()->GetDeltaSeconds()-.05f,0.f,.35f):0.;
    SetPedals(Buttons);
    History.Record(Ticket,Pedals,Rest);
    Clock=NightWheelTime(History.AtInput());
    Held=History.HeldMs();
}
void ANightBuggy::QueuePedals(uint8 Buttons,uint16 Ticket,uint16 Clock,uint16 Held)
{
    LastPedals=NightRules::Now(GetWorld());
    // After idle the motor clocks may be several frames apart. Anchor the
    // first pull-away to its input boundary while there is no motion to lose.
    if(!(Pedals&(Gas|Back)) && (Buttons&(Gas|Back)) && Inputs.Pending.IsEmpty() &&
        !Air && !Rebound.Moving() && FMath::Abs(Pace)<1.f)
        Inputs.Reset();
    Inputs.Accept(Ticket,Clock,Held,Buttons&Controls,Pedals);
}
FTransform ANightBuggy::Seat(const ANightFighter* Who) const
{
    return SeatAt(Who?FMath::Max(0,Place(Who)):0);
}
FTransform ANightBuggy::SeatAt(int Index) const
{
    return SeatAt(Index,GetActorTransform());
}
FTransform ANightBuggy::SeatAt(int Index,const FTransform& Body) const
{
    const FQuat Lean=NightCabin::Roll(Steering,FMath::Abs(Pace)/Limit).Quaternion();
    return FTransform(Body.GetRotation()*Lean,Body.TransformPosition(Lean.RotateVector(NightCabin::Hip+NightCabin::Station(Capacity,Index))+V(0,0,Spring)));
}
void ANightBuggy::DriveView(FRotator Look,FMinimalViewInfo& View)
{
    const double Rush=FMath::Clamp(double(FMath::Abs(Pace)/Limit),0.,1.);
    Look.Pitch=FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch),-49.,16.);
    Look.Roll=0;
    const V Here=GetActorLocation();
    const V Aim=Here+V(0,0,Capacity==4?190.:166.);
    V Arm=-Look.Vector()*(605.+(Capacity==4?162.:Capacity==2?63.:0.)+88.*Rush)+V(0,0,96.);
    FHitResult Hit;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BuggyCamera),false,this);
    if(Driver)Q.AddIgnoredActor(Driver);
    const auto Sphere=FCollisionShape::MakeSphere(17);
    auto* World=GetWorld();
    double& LastLook=Orbit.LastLook;
    double& Reach=Orbit.Reach;
    double& Rise=Orbit.Rise;
    const double T=World->GetTimeSeconds(),Dt=T-LastLook;
    // The road at the camera can be very different from the ground at
    // the front axle. Look a short way ahead to ease the lens up before
    // crossing a crest, keeping the camera on the same side of the hill.
    auto Clearance=[&](V Where)
    {
        double Amount=0.;
        for(const double Band:{.48,.74,1.})
        {
            const V At=Where+Arm*Band;
            const double Room=At.Z-ANightIsland::Height(At.X,At.Y);
            Amount=FMath::Max(Amount,(126.-Room)/Band);
        }
        return Amount;
    };
    const double Required=Clearance(Aim);
    double Lift=Required;
    if(Rush>.10)
    {
        const V Ahead=GetActorRotation().Vector()*Pace;
        const double Floor=ANightIsland::Height(Aim.X,Aim.Y);
        for(const double Seconds:{.075,.15,.225,.30,.375,.45,.525})
        {
            V Future=Aim+V(Ahead.X,Ahead.Y,0.)*Seconds;
            Future.Z+=ANightIsland::Height(Future.X,Future.Y)-Floor;
            Lift=FMath::Max(Lift,Clearance(Future)+21.-Seconds*320.);
        }
    }
    if(Dt<0. || Dt>.25)Rise=Lift;
    else
    {
        const double Step=(Lift-Rise)*(1.-FMath::Exp(-Dt*(Lift>Rise?12.:5.2)));
        Rise+=FMath::Clamp(Step,-630.*Dt,630.*Dt);
    }
    Rise=FMath::Clamp(FMath::Max(Required-12.,Rise),0.,534.);
    Arm.Z+=Rise;
    // A ray grazing the edge of a trunk or eave can lose half of its
    // length in one frame. Start moving in while there is still room.
    // Only refine the closest clearance if the wider probe is blocked.
    constexpr double Lens=17.,Pad=92.;
    // Scan the width swept by the cabin during the next fraction of a
    // second. An overhang often reaches the side camera first. Enter low
    // early and leave slowly, keeping the player's chosen bearing.
    const V Ahead=GetActorRotation().Vector()*Pace;
    const V Delta=Ahead*.46;
    const V Probe=Aim+V(0,0,44.)+Delta*.5;
    const FQuat Axis=FRotator(0.,GetActorRotation().Yaw,0.).Quaternion();
    const auto Span=FCollisionShape::MakeBox(V(155.+Delta.Size2D()*.5,154.,99.));
    // As the overhead view comes down, restore its horizontal distance.
    // Keeping the short top-down radius at eye level crops the near tyres.
    const double Level=FMath::Cos(FMath::DegreesToRadians(FMath::Max(-27.,Look.Pitch)));
    const double Flat=Level/FMath::Cos(FMath::DegreesToRadians(Look.Pitch));
    bool Under=false;
    if(World->SweepSingleByChannel(Hit,Probe,Probe+V(Arm.X*Flat,Arm.Y*Flat,117.),Axis,ECC_Camera,Span,Q))
    {
        const bool Across=FMath::Abs(Axis.GetAxisX()|Arm.GetSafeNormal2D())<.81;
        Under=Across && !Hit.bStartPenetrating;
        if(const auto* Site=Cast<ANightIsland>(Hit.GetActor()))
        {
            const int Id=Site->Breakable(Hit);
            if(Id!=INDEX_NONE)
            {
                const auto& Panel=Site->Architecture.Panels[Id];
                Under|=!Panel.Wild && !Panel.Paving;
            }
        }
    }
    const double Goal=Under?1.:0.;
    double& Shelter=Orbit.Shelter;
    Shelter=(Dt<0. || Dt>.25)?Goal:FMath::FInterpConstantTo(Shelter,Goal,Dt,Under?3.32:.88);
    const double Low=FMath::SmoothStep(0.,1.,Shelter);
    const double Width=FMath::Lerp(1.,Flat,Low);
    Arm.X*=Width;
    Arm.Y*=Width;
    const double Aisle=Capacity==4?Low*FMath::SmoothStep(.53,.82,-(Axis.GetAxisX()|Arm.GetSafeNormal2D())):0.;
    if(Aisle>0.)
    {
        const V Across=Axis.GetAxisY();
        Arm-=Across*(.60*Aisle*(Arm|Across));
    }
    // The lift already compensates for looking up from below the car.
    // Only keep the portion required by the terrain under a roof.
    const double Extra=FMath::Clamp(Arm.Z-60.,0.,FMath::Max(0.,Rise-14.));
    Arm.Z=FMath::Lerp(Arm.Z,60.+Extra,Low);
    const V GuardArm(Arm.X,Arm.Y,FMath::Max(Arm.Z,224.-164.*Low));
    auto ClearanceLimit=[&](V Ray)
    {
        if(World->SweepSingleByChannel(Hit,Aim,Aim+Ray,FQuat::Identity,ECC_Camera,Sphere,Q))return double(Hit.Time);
        if(!World->SweepSingleByChannel(Hit,Aim,Aim+Ray,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(Pad),Q))return 1.;
        double Free=Lens,Blocked=Pad,Near=Hit.Time;
        for(int N=0;N<6;++N)
        {
            const double R=.5*(Free+Blocked);
            if(World->SweepSingleByChannel(Hit,Aim,Aim+Ray,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(R),Q))
            {
                Blocked=R;
                Near=Hit.Time;
            }
            else Free=R;
        }
        return FMath::Lerp(Near,1.,FMath::SmoothStep(Lens,Pad,Blocked));
    };
    double Fraction=ClearanceLimit(Arm);
    if(GuardArm.Z>Arm.Z)Fraction=FMath::Min(Fraction,ClearanceLimit(GuardArm));
    // Keep a side view close to the body going through a narrow opening.
    // The camera behind a car can stay much farther back in open air.
    const double Facing=-(Axis.GetAxisX()|Look.Vector().GetSafeNormal2D());
    const double EndRoom=Facing>0.?428.:655.;
    const double SideRoom=Capacity==1?167.:269.;
    double Room=FMath::InvSqrt(FMath::Lerp(1./FMath::Square(SideRoom),1./FMath::Square(EndRoom),Facing*Facing));
    // The narrow buggy can punch through one wall section leaving the
    // frame next to it standing. Anticipate the side camera crossing that
    // frame so it does not shoot straight up when the bumper gets through.
    if(Capacity==1 && Low>.02 && FMath::Abs(Facing)<.91 && Rush>.08)
    {
        const V ProbeEye=Aim+Arm.GetSafeNormal2D()*(Room*.9);
        const V Advance=Ahead*.30;
        if(World->SweepSingleByChannel(Hit,ProbeEye,ProbeEye+Advance,FQuat::Identity,ECC_Camera,
            FCollisionShape::MakeSphere(75.),Q))
        {
            const double Tight=88./FMath::Max(.62,FMath::Sqrt(FMath::Max(0.,1.-Facing*Facing)));
            Room=FMath::Lerp(FMath::Min(Room,Tight),Room,FMath::SmoothStep(.19,1.,double(Hit.Time)));
        }
    }
    Fraction=FMath::Min(Fraction,FMath::Lerp(1.,FMath::Min(1.,Room/Arm.Size2D()),Low));
    // Retract immediately at a wall, then ease back into open air. The camera
    // is also sampled by the review path in the same frame as the player.
    if(Dt<0. || Dt>.25)Reach=Fraction;
    else
    {
        // A shallow view travels farther vertically on its way out from
        // under a tree. Ease it out over a longer interval at those angles.
        const double Speed=1.15/(1.+1.12*FMath::SmoothStep(31.,262.,GuardArm.Z-Arm.Z));
        // The close sweep can skim a joint in a trunk. When creeping
        // past it, follow the buggy instead of chasing each small gap.
        const double Passing=FMath::Lerp(.23,1.15,FMath::SmoothStep(.02,.31,Rush));
        const double Release=FMath::Min(Speed,Fraction<1.?Passing:9.*(1.-Reach));
        Reach=FMath::Min(Fraction,Reach+Dt*Release);
    }
    LastLook=T;
    const double Short=1.-FMath::SmoothStep(.16,1.,Reach);
    Arm.Z=FMath::Lerp(Arm.Z,GuardArm.Z,FMath::SmoothStep(0.,.67,Short));
    const double Close=1.-FMath::SmoothStep(38.,263.,Arm.Size2D()*Reach);
    // The single seat fits beneath the low timber by the door. A tall
    // lift there would move the lens through the trim above the opening.
    const double LensLift=FMath::Lerp(216.*Short,9.+(Capacity==1?64.:124.)*Close,Low);
    const V End=Aim+Arm*Reach+V::UpVector*(LensLift+Aisle*FMath::Min(160.,Arm.Size2D()*Reach*.245));
    // Leave room for trim that projects past the collision box.
    View.Location=Short>0. && World->SweepSingleByChannel(Hit,Aim,End,FQuat::Identity,ECC_Camera,
        FCollisionShape::MakeSphere(Lens+8.*Low),Q)?Hit.Location:End;
    const double Pop=T-BurstTime;
    const double Kick=FMath::SmoothStep(0.,.07,Pop)*(1.-FMath::SmoothStep(.07,.57,Pop));
    View.FOV=84.f+10.f*Rush+float(11.*Short+7.*Kick);
    View.Rotation=Look;
    const double Field=FMath::Tan(FMath::DegreesToRadians(.5*View.FOV));
    const double Frame=FMath::RadiansToDegrees(FMath::Atan(Field*(.112+.055*Rush-.129*Short)));
    // Keep the seat low in frame with tyres still visible over a crest.
    // This only affects framing. The player's orbit and controls stay free.
    View.Rotation.Pitch=FMath::Clamp((Here+V(0,0,94)-View.Location).Rotation().Pitch+Frame,-78.,23.);
    View.bConstrainAspectRatio=false;
    View.AspectRatioAxisConstraint=EAspectRatioAxisConstraint::AspectRatio_MaintainYFOV;
    // A high, retracted view can crop the rear bench before any heads
    // touch the camera. Centre the cabin in angular space in tight rooms.
    if(Capacity>=2 && FVector::Dist2D(Here,View.Location)<420.)
    {
        const FQuat Back=FRotator(0.,View.Rotation.Yaw,0.).Quaternion().Inverse();
        double Top=-180.,Bottom=180.;
        for(int J=0;J<Capacity;++J)
        {
            const auto Chair=SeatAt(J);
            for(double Height:{24.,86.})
            {
                const V To=Back.RotateVector(Chair.TransformPosition(V(0.,0.,Height))-View.Location);
                const double Tuck=FMath::RadiansToDegrees(FMath::Atan2(To.Z,To.X));
                Top=FMath::Max(Top,Tuck);
                Bottom=FMath::Min(Bottom,Tuck);
            }
        }
        const double Tilt=FMath::Clamp(.5*(Top+Bottom),-86.,8.);
        const double Fill=1.-FMath::SmoothStep(218.,420.,FVector::Dist2D(Here,View.Location));
        View.Rotation.Pitch=FMath::Lerp(View.Rotation.Pitch,Tilt,Fill);
        const double Need=FMath::Max(Top-View.Rotation.Pitch,View.Rotation.Pitch-Bottom);
        const double Slope=FMath::Tan(FMath::DegreesToRadians(FMath::Min(Need,48.)));
        View.FOV=FMath::Max(View.FOV,float(2.*FMath::RadiansToDegrees(FMath::Atan(Slope*16./9.))));
    }
}

bool ANightBuggy::SampleWheels(V Where,double Yaw,double& Height,FRotator& Slope,float* Travel,int& Ground,double* Warp,V* Peak) const
{
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BuggySuspension),false,this);
    if(Driver)Q.AddIgnoredActor(Driver);
    const FCollisionObjectQueryParams Static(ECC_WorldStatic);
    const FRotator Flat(0,Yaw,0);
    const V LastUp=Angle.RotateVector(V::UpVector);
    const double Z=FMath::Max(.45,LastUp.Z);
    int OnLand=0;
    double H[4]{};
    Ground=0;
    // The origin is at road level. A fixed ray at hub +72 starts
    // underground as soon as a leading tyre is high enough on a rise.
    // Cast around the previous contact plane, with room for a grade
    // change during this step, while keeping the ray below a ceiling.
    auto FloorAt=[&](V Delta,double Top,double Bottom,double& Surface,bool HillOnly=false)
    {
        const V P=Where+V(Delta.X,Delta.Y,0);
        FHitResult Floor;
        if(GetWorld()->LineTraceSingleByObjectType(Floor,P+V(0,0,Top),P+V(0,0,Bottom),Static,Q) &&
           !Floor.bStartPenetrating)
        {
            const bool Land=Cast<UNightTile>(Floor.GetComponent())!=nullptr;
            if((HillOnly && !Land) || Floor.ImpactNormal.Z<=(Land?.45:.62))return false;
            OnLand+=Land?1:0;
            Surface=Floor.ImpactPoint.Z;
            return true;
        }
        return false;
    };
    for(int K=0;K<4;++K)
    {
        const V Contact=Flat.RotateVector(NightCabin::Axle(Capacity,K)-V(0,0,40));
        const double Grade=FMath::Clamp(-(Contact|LastUp)/Z,-109.,211.);
        const double Up=92.+FMath::Max(0.,Grade);
        bool Found=FloorAt(Contact,Up,-445.,H[K]);
        if(!Found)
        {
            // A parked car may not have a contact plane yet. A probe
            // already below the hill cannot see the upward-facing tile.
            // Use atlas height only to place a second, short trace just
            // above the actual surface. Don't search upwards for roofs.
            const double Hill=ANightIsland::Height(Where.X+Contact.X,Where.Y+Contact.Y)-Where.Z;
            if(Hill>Up-2. && Hill<288.)
                Found=FloorAt(Contact,Hill+8.,Hill-8.,H[K],true);
        }
        if(Found)++Ground;
        else H[K]=Where.Z-82.;
    }
    const double Front=(H[0]+H[1]-H[2]-H[3])*.5/(NightCabin::Axle(Capacity,0).X-NightCabin::Axle(Capacity,2).X);
    const double RightGrade=(H[1]+H[3]-H[0]-H[2])*.25/NightCabin::Axle(Capacity,1).Y;
    const double Mid=(H[0]+H[1]+H[2]+H[3])*.25;
    const double Length=FMath::Sqrt(1.+Front*Front+RightGrade*RightGrade);
    Slope=FRotator(FMath::RadiansToDegrees(FMath::Atan(Front)),Yaw,
        -FMath::RadiansToDegrees(FMath::Atan2(RightGrade,FMath::Sqrt(1.+Front*Front))));
    const double Twist=FMath::Abs(H[0]+H[3]-H[1]-H[2])*.25;
    if(Warp)*Warp=Twist;
    if(Peak)
    {
        int Highest=0;
        for(int K=1;K<4;++K)if(H[K]>H[Highest])Highest=K;
        *Peak=NightCabin::Axle(Capacity,Highest);
        Peak->Z=-Nose.Z;
    }
    Height=Mid+2.+40.*(Length-1.)+FMath::Max(0.,Twist-8.);
    // Let the suspension lift the bumper at the foot of a ramp and
    // the belly when a sharp crest is between the axles. A downward
    // shape cast covers the whole wheelbase, including diagonal ridges
    // and the gaps between tyre contacts. Never climb a wall by probing
    // from inside it. The full chassis is swept again on the way there.
    if(Ground>=3 && (!Air || Height>Where.Z-175.))
    {
        const V Center(Where.X,Where.Y,Height);
        const V At=Center+Slope.RotateVector(Nose);
        const V Clearance(0.,0.,14.);
        FHitResult Under;
        if(GetWorld()->SweepSingleByObjectType(Under,At+V(0,0,42.),At-Clearance,Slope.Quaternion(),
            Static,FCollisionShape::MakeBox(NightCabin::Bounds(Capacity)),Q) && !Under.bStartPenetrating &&
           (Under.ImpactNormal.Z>.72 || (OnLand==4 && Under.ImpactNormal.Z>.45 && Cast<UNightTile>(Under.GetComponent()))))
            Height+=FMath::Clamp(Under.Location.Z+Clearance.Z-At.Z,0.,32.);
    }
    for(int K=0;K<4;++K)
    {
        const V Local=Slope.RotateVector(NightCabin::Axle(Capacity,K));
        const V Plan=Flat.UnrotateVector(Local);
        const double Contact=Mid+Plan.X*Front+Plan.Y*RightGrade+(H[K]-Mid-NightCabin::Axle(Capacity,K).X*Front-NightCabin::Axle(Capacity,K).Y*RightGrade);
        Travel[K]=FMath::Clamp(float(Contact+40.*Length-Local.Z-Height),-14.f,11.f);
    }
    return OnLand==4;
}

int ANightBuggy::ImpactDamage(double NormalSpeed,int Capacity)
{
    // Kinetic energy on the contact normal. A glancing pass and a slow
    // parking nudge shouldn't pulp a wall. At maximum road speed a single
    // buggy breaks timber (160 HP) but leaves sound masonry (260 HP).
    constexpr double Free=325.;
    if(NormalSpeed<=Free)return 0;
    const double Energy=(FMath::Square(NormalSpeed)-Free*Free)/(Limit*Limit-Free*Free);
    return FMath::RoundToInt(FMath::Clamp(Energy,0.,1.)*(Capacity>=4?250.:Capacity==2?226.:205.));
}

// An airborne car can strike the top of a stem while its wheels are
// still metres above the hill. A trunk cap is not a drivable surface.
static bool StruckStem(const FHitResult& Hit)
{
    const auto* Site=Cast<ANightIsland>(Hit.GetActor());
    if(!Site || !Hit.IsValidBlockingHit())return false;
    const int Part=Site->Breakable(Hit);
    if(Part==INDEX_NONE)return false;
    const auto& Panel=Site->Architecture.Panels[Part];
    return Panel.Wild && Panel.Type==ENightPart::Timber;
}

// A swept character capsule isn't a wall. Predict only how much speed the
// driver sheds. Damage, launch and hit feedback all belong to the authority.
bool ANightBuggy::PassFighter(ANightFighter& Foot,const FHitResult& Hit,V Direction)
{
    if(!HasDriver() || &Foot==Driver || Foot.Ride)return false;
    if(!Foot.Alive() || !Foot.Armed())return true;
    const auto* Match=GetWorld()->GetGameState<ANightState>();
    if(!Match || Match->Practice || Foot.SameSide(*Driver,*Match))return true;
    const V Along=Direction*FMath::Sign(Pace);
    // An overlap after a server correction has no known approach speed.
    // Clear it without dealing damage a second time or bouncing the car.
    if(Hit.bStartPenetrating)return true;
    const double Face=FMath::Clamp(-(Along|Hit.ImpactNormal),0.,1.);
    const double Speed=FMath::Abs(Pace)*Face;
    const V Away=(Along*.61-Hit.ImpactNormal*.39).GetSafeNormal2D();
    if(Speed<=325.)
    {
        // At walking pace a bumper gives a gentle shove. Brushing the
        // edge of a capsule at speed should never stop the chassis.
        Pace*=float(1.-.19*Face*Speed/325.);
        if(HasAuthority() && Speed>45.)
        {
            Foot.LaunchCharacter(Away*(Speed*.9),false,false);
            Foot.ForceNetUpdate();
        }
        return true;
    }

    // A corner clips less of a player than the centre of the bumper.
    // Use the signed direction for reverse and the normal speed in cm/s.
    const double SpeedMS=(Speed-325.)*.01;
    const double Weight=Capacity>=4?1.10:Capacity==2?1.04:1.;
    const float Damage=float(FMath::Clamp(Weight*SpeedMS*(4.1+.053*SpeedMS),1.,192.));
    const double Loss=FMath::Lerp(.19,.105,FMath::SmoothStep(325.,3100.,Speed))*Face/Weight;
    Pace*=float(1.-Loss);
    if(!HasAuthority())return true;
    Foot.Hurt(Damage,Driver,NightRules::MotorElimination,Hit.ImpactPoint,Hit.ImpactNormal);
    if(Foot.Alive())
    {
        const double Forward=FMath::Min(3300.,Speed*1.10+135.);
        const double Lift=FMath::Min(805.,160.+Speed*.23);
        Foot.LaunchCharacter(Away*Forward+V(0.,0.,Lift),true,true);
        Foot.ForceNetUpdate();
    }
    if(UntilHit<=0.f)
    {
        UntilHit=.24f;
        Crash(Hit.ImpactPoint,false);
        Dent(FMath::Max(1,FMath::RoundToInt(Damage*.09f)));
    }
    return true;
}

// Call a likely jump or a short run on approach. Include the host's
// decision in every motor snapshot through the jump, even if the first
// packet gets lost.
void ANightBuggy::ReadRamp(V Direction,float Before,float Dt)
{
    const int Previous=Ramp;
    const auto* Match=GetWorld()->GetGameState<ANightState>();
    const auto* Site=Match?Match->Island.Get():nullptr;
    if(!HasDriver() || !Site || !Site->Ready() || Pace<0.f || (!Previous && Pace<1.f))
    {
        Ramp=0;
        Launched=false;
        return;
    }
    const auto& Plan=Site->Architecture;
    const FVector2D Ahead(Direction);
    const bool Braking=(Pedals&(Brake|Back))!=0;
    const int Current=FMath::Abs(Previous)-1;
    const int First=Previous?Current:0;
    const int Last=Previous?Current+1:Plan.Pavilions.Num();
    Ramp=0;
    for(int I=First;I<Last && Plan.Pavilions.IsValidIndex(I);++I)
    {
        const auto& Loft=Plan.Pavilions[I];
        const FVector2D D=FVector2D(Hub)-Loft.Toe;
        const double Along=-(D|Loft.Out);
        if(Along< -2200. || Along>Loft.Length+750. || !Plan.IsLive(Loft.Deck))continue;
        const double Forward=-(Ahead|Loft.Out);
        if(Forward<.8 || FMath::Abs(D^Loft.Out)>620.)continue;
        if(Launched)
        {
            if(Air || Fall>0.f)Ramp=Previous;
            break;
        }
        // Project the actual line onto the lip. A passing car beside the
        // building, or one cutting back across the roof, has no claim.
        const double ToLip=Loft.Length-Along;
        if(FMath::Abs((D+Ahead*(ToLip/Forward))^Loft.Out)>355.)continue;
        // A high or offset run can clear the rail and first touch the
        // canopy. Keep the call across the loft, never start one on it.
        if(!Previous && (ToLip<0. || Air || FMath::Abs(Hub.Z-Loft.BaseZ)>185.))continue;
        if(!Loft.Members.ContainsByPredicate([&](int Id){return Plan.IsLive(Id);}))continue;
        // A driver already at speed can commit farther out. For a short
        // run, forecast speed at the line 1.25 m before the toe using
        // v² + 2as. Hold back 5% of the measured pull as torque falls.
        const double Room=(-125.-Along)/Forward-RunUp.Gap;
        const double Pull=FMath::Max(0.,double(Pace-Before)/Dt)*.95;
        // A charged boost has enough pull to call even a short run
        // on the first few metres. Allow more for torque falloff over
        // that extra distance. Keep ordinary starts and coasting local.
        const bool Boosted=Burning && Charge*BoostDuration>.55f;
        const double AheadTime=Boosted?.55:.34;
        if(Previous<0)Ramp=Previous;
        else if(Braking || (Previous>0 && Pace<865.f && (Room<=0. || Pull<=0.)))
        {
            if(Room<=Pace*Dt)Ramp=-(I+1);
        }
        // Give the driver a round trip of headroom even on a fast
        // approach. Only extend the call for a car already at speed.
        else if(Previous>0 || (AtRampSpeed(Before) && Along>=-1.2*Before))Ramp=I+1;
        else
        {
            // At low frame rates the first boost step can end just
            // outside the forecast. Call a strong launch one update
            // sooner. Marginal runs still use the usual decision line.
            constexpr double Early=.65;
            const bool Decide=Room<=AheadTime*(Before+.5*Pull*AheadTime);
            if(Decide || (Boosted && Charge*BoostDuration>Early && Room<=Early*(Before+.5*Pull*Early)))
            {
                const double Energy=FMath::Square(double(Before))+2.*Pull*(Boosted?.95:1.)*FMath::Max(0.,Room);
                if(Decide)Ramp=AtRampSpeed(FMath::Sqrt(Energy))?I+1:-(I+1);
                else if(Energy>=FMath::Square(1.03*RampKmh/.036))Ramp=I+1;
            }
        }
        break;
    }
    if(!Ramp)Launched=false;
}

float ANightBuggy::ApproachStep(V Heading,float Dt)
{
    const auto* Match=GetWorld()->GetGameState<ANightState>();
    const auto* Site=Match?Match->Island.Get():nullptr;
    const int Id=FMath::Abs(int(Ramp))-1;
    if(!Site || !Site->Architecture.Pavilions.IsValidIndex(Id))return Dt;
    const auto& Loft=Site->Architecture.Pavilions[Id];
    const double Forward=-(FVector2D(Heading)|Loft.Out);
    const double ToLip=Loft.Length+((FVector2D(Hub)-Loft.Toe)|Loft.Out);
    if(Forward<.8 || ToLip<=0.)return Dt;
    return RampView.Travel(Dt,ToLip-NightCabin::Bounds(Capacity).X,Pace*Forward);
}

void ANightBuggy::LaunchRamp()
{
    Launched=true;
    Pace=FMath::Max(Pace,ExitKmh/.036f);
    Fall=FMath::Max(Fall,1120.f);
    UntilHit=.26f;
}

ANightBuggy::ERoofHit ANightBuggy::MeetRoof(const FHitResult& Hit,V Direction,V Next)
{
    if(!Ramp || Launched || !HasDriver() || Pace<=0.f || Hit.ImpactNormal.Z>=.55)return ERoofHit::Miss;
    auto* Site=Cast<ANightIsland>(Hit.GetActor());
    const int Index=FMath::Abs(int(Ramp))-1;
    if(!Site || !Site->Architecture.Pavilions.IsValidIndex(Index))return ERoofHit::Miss;
    const auto& Loft=Site->Architecture.Pavilions[Index];
    const int Id=Site->Breakable(Hit);
    const auto& Plan=Site->Architecture;
    if(!Loft.Members.Contains(Id) || !Plan.IsLive(Loft.Deck) || !Plan.IsLive(Id) ||
        (FVector2D(Direction)|Loft.Out)>-.8)return ERoofHit::Miss;
    const bool Hold=Ramp<0 || (Pedals&(Brake|Back)) || Pace<865.f || Fall<=260.f;
#if !UE_BUILD_SHIPPING
    static const bool Crew=FParse::Param(FCommandLine::Get(),TEXT("NightCrewRamp"));
    if(Crew && (Pace>400.f || !Motor.Sample.Ramp))
        UE_LOG(LogTemp,Display,TEXT("Ramp crew contact time=%.4f call=%d stop=%d speed=%.1f"),
            GetWorld()->GetTimeSeconds(),int(Ramp),int(Hold),Pace);
#endif
    if(Hold)
    {
        // Settle against the sill. Held throttle cannot chip the gate,
        // rattle the chase camera or turn a stopped run into a launch.
        if(HasAuthority() && Pace>420.f)Crash(Hit.ImpactPoint,false);
        if((Ramp<0 || (Pedals&(Brake|Back))) && !Air && !Hit.bStartPenetrating)
            Hub=FMath::Lerp(Hub,Next,double(Hit.Time));
        Pace=0.f;
        Fall=0.f;
        Slip=0.f;
        return ERoofHit::Stop;
    }
    // A rotating chassis can start a little inside the uphill sill.
    if(Hit.bStartPenetrating && (Hit.PenetrationDepth>.07*NightCabin::Bounds(Capacity).X ||
       (Hit.ImpactNormal|Direction)>-.25))return ERoofHit::Miss;
    const V Point=Hit.ImpactPoint;
    if(HasAuthority())
    {
        if(!Site->Strike(Id,Plan.Panels[Id].Remaining,Point,-Direction,Loft.Members))return ERoofHit::Miss;
        if(auto* Host=GetWorld()->GetAuthGameMode<ANightMode>())
            for(ANightChest* Chest:Host->Chests)
                if(IsValid(Chest) && Chest->Footing==Loft.Deck)Chest->Smash(*this);
        BreakThrough(Point);
    }
    else
    {
        if(!Driver->IsLocallyControlled() || !Site->PreviewBurst(Loft,Id,Point,-Direction))return ERoofHit::Miss;
        // Replays from before this sweep see an already hidden collider.
        // Remember only the crossing, never replay damage, VFX or loot.
        PreviewAt=FMath::Lerp(Hub,Next,FMath::Max(.01f,Hit.Time));
        PreviewRamp=Ramp;
    }
    LaunchRamp();
    return ERoofHit::Through;
}

bool ANightBuggy::ResolveImpact(const FHitResult& Hit,V Direction,float SharedSpeed)
{
    if(!HasDriver() || ImpactLock>0.f)return false;
    if(!HasAuthority() || !Hit.IsValidBlockingHit())return false;
    const bool Crown=Air && Fall<0 && Hit.ImpactNormal.Z>.64 && StruckStem(Hit);
    if(FMath::Abs(Hit.ImpactNormal.Z)>.64 && !Crown)return false;
    V Travel=Direction*(SharedSpeed!=0.f?SharedSpeed:Pace);
    if(Crown)Travel.Z=Fall;
    ANightBuggy* Other=Cast<ANightBuggy>(Hit.GetActor());
    const V Relative=Other?Travel-Other->Angle.Vector().GetSafeNormal2D()*Other->Pace:Travel;
    // The top face of the stem is horizontal. The contact normal
    // returned for an edge can follow the tilted chassis instead,
    // cancelling most of the fall speed on alternate physics steps.
    const double NormalSpeed=Crown?-Relative.Z:-(Relative|Hit.ImpactNormal);
    const int Damage=ImpactDamage(NormalSpeed,Capacity);
    if(Damage<=0)return false;
    bool Clear=false;
    double Loss=1.;
    if(auto* Site=Cast<ANightIsland>(Hit.GetActor()))
    {
        const int Id=Site->Breakable(Hit);
        if(Id==INDEX_NONE)return false;
        const auto& Piece=Site->Architecture.Panels[Id];
        // Rolling over a floor or a sloped stair run is suspension travel.
        // The upright face of a stairwell can still take a direct hit,
        // including a second hit after the bumper breaks through a wall.
        if(Piece.Paving || Piece.Bedrock || Piece.Type==ENightPart::Floor ||
           (Piece.Type==ENightPart::Stair && FMath::Abs(Hit.ImpactNormal.Z)>.18))return false;
        const int Resist=Piece.Remaining;
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightImpactTrace")))
            UE_LOG(LogTemp,Display,TEXT("Impact contact %d pos %.2f %.2f face %.3f %.3f distance %.3f speed %.1f shared %.1f damage %d on %d material %d normal %.1f fall %.1f"),
                Id,Hub.X,Hub.Y,Hit.ImpactNormal.X,Hit.ImpactNormal.Y,Hit.Distance,Pace,SharedSpeed,Damage,Resist,int(Piece.Type),NormalSpeed,Fall);
#endif
        if(!Site->Strike(Id,Damage,Hit.ImpactPoint,Hit.ImpactNormal))return false;
        Clear=!Site->Architecture.IsLive(Id);
        if(Id==PracticePanel)PracticeImpact(NormalSpeed,Damage,Piece.Remaining);
        Loss=FMath::Min(1.,double(Resist)/Damage)*(SharedSpeed==0.f?1.:.35);
    }
    else if(auto* Chest=Cast<ANightChest>(Hit.GetActor()))
    {
        if(NormalSpeed<1120. || !Chest->Smash(*this))return false;
        Pace*=.97f;
        return true;
    }
    else if(auto* Obstacle=Cast<ANightEvent>(Hit.GetActor());Obstacle && Obstacle->Breakable())
    {
        const int Resist=Obstacle->HP;
        Obstacle->Strike(Driver,Damage,Hit.ImpactPoint,Hit.ImpactNormal);
        Clear=Obstacle->Wrecked();
        Loss=FMath::Min(1.,double(Resist)/Damage);
    }
    else if(Other && Other->HP>0)
    {
        // The peer can sweep back into us on its own tick. Resolve the
        // relative velocity once and share the short collision lock.
        Other->ImpactLock=.22f;
        Other->UntilHit=.32f;
        Other->Dent(FMath::RoundToInt(Damage*.74));
        Clear=Other->HP<=0;
    }
    else return false;
    if(!Clear)ImpactLock=.22f;
    if(UntilHit<=0.f)
    {
        UntilHit=.26f;
        Crash(Hit.ImpactPoint,false);
        Dent(FMath::Max(1,FMath::RoundToInt(Damage*(Other?.42:.16)*Loss)));
    }
    if(Clear && HP>0)
    {
        Pace*=float(FMath::Sqrt(FMath::Max(.16,1.-.72*Loss)));
        return true;
    }
    return false;
}

float ANightBuggy::TractionAt(FVector At)
{
    const FVector2D Pt(At);
    // Do not give rooftops above a road the grip of the lane below.
    if(FMath::Abs(At.Z-ANightIsland::Height(At.X,At.Y))>115.)return 0.f;
    const float Dirt=DirtGrip*(1.f-FMath::SmoothStep(165.f,416.f,NightReach::Trail(Pt)));
    const float Paved=NightReach::Paved(Pt);
    return FMath::Lerp(Dirt,1.f,Paved);
}

// Part of the car's replayable simulation. Reboarding, packet
// retransmission and switching drivers never refill the tank.
void ANightBuggy::Reservoir(float Dt,bool Request)
{
    Burning=Request && !Exhausted && Charge>0.f && !Air && Pace>=0.f;
    if(Burning)
    {
        Charge=FMath::Max(0.f,Charge-Dt/BoostDuration);
        Cool=.8f;
        if(Charge<=0.f)Exhausted=true;
    }
    else
    {
        Charge=FMath::Min(1.f,Charge+FMath::Max(0.f,Dt-Cool)/RefillTime);
        Cool=FMath::Max(0.f,Cool-Dt);
        // Hold through empty without pulsing on each recovered drop.
        if(Charge>=1.f || (Charge>=.22f && !Request))Exhausted=false;
    }
}

FTransform ANightBuggy::Chassis() const
{
    return Rebound.Pose(Hub,Angle,NightCabin::Axle(Capacity,1),Nose);
}

void ANightBuggy::Deflect(V Motion,V Point,V Normal)
{
    // Keep the part travelling along the face and return a fraction of
    // the incoming velocity normal to it. This also handles a vertical
    // fall onto the edge of a rock while moving almost horizontally.
    const double Speed=FMath::Max(0.,-(Motion|Normal));
    const V Tangent=Motion+Normal*Speed;
    const double Springiness=FMath::Lerp(.04,.32,FMath::SmoothStep(162.,1300.,Speed));
    const double Friction=FMath::Min(.27,Speed*.16/FMath::Max(Tangent.Size(),60.));
    V Out=Tangent*(1.-Friction)+Normal*(Speed*Springiness);
    if(Speed>210.)
    {
        const V Center=Chassis().TransformPosition(Nose);
        Rebound.Strike(Angle.UnrotateVector(Point-Center),Angle.UnrotateVector(Normal),NightCabin::Bounds(Capacity),Speed);
        if(!Air && Normal.Z>-.25 && Normal.Z<.28)Out.Z+=FMath::Max(0.,Speed-1250.)*.105;
        Touchdown=FMath::Max(Touchdown,float(Speed*.68));
        if(HasAuthority() && Speed>805. && UntilHit<=0.f && ImpactLock<=0.f)
        {
            UntilHit=.36f;
            ImpactLock=.16f;
            Crash(Point,false);
            const float Energy=FMath::Square(float(Speed*.001))-.64f;
            Dent(FMath::Max(1,FMath::RoundToInt(Energy*15.f)));
        }
    }
    const V Local=FRotator(0.,Angle.Yaw,0.).UnrotateVector(Out);
    Pace=Out.Size2D()*(Local.X<0.?-1.f:1.f);
    if(FMath::Abs(Pace)<9.f)Pace=0.f;
    Slip=Pace!=0.f?FRotator::NormalizeAxis((Local*FMath::Sign(Pace)).Rotation().Yaw):0.f;
    Fall=FMath::Clamp(float(Out.Z),-3100.f,1290.f);
    if(Fall>83.f)Air=true;
    else if(Normal.Z>.58 && Fall<75.f && Fall>-60.f){Air=false;Fall=0.f;}
    else if(!Air)Fall=0.f;
}

void ANightBuggy::HitGround(float Compression,FRotator Grade,V Corner)
{
    // A single high tyre, unlike landing on a flat road, exerts a
    // moment about both axles. Let it kick the cabin into the air.
    if(Compression<340.f)return;
    const double Lift=FMath::Clamp((Compression-210.)*.245,0.,447.);
    const V Normal=Grade.RotateVector(V::UpVector);
    const V Motion=FRotator(0,Angle.Yaw+Slip,0).Vector()*Pace;
    const V From=Motion+V(0.,0.,Fall-Compression);
    Deflect(From,Hub+Angle.RotateVector(Corner+Nose),Normal);
    Fall=FMath::Max(Fall,float(Lift));
    Air=true;
}

void ANightBuggy::Advance(float Dt)
{
    const bool Stop=(Pedals&Brake)!=0 || !HasDriver() || FMath::Abs(Rebound.Deflection.Roll)>56.;
    const float Demand=float((Pedals&Gas)!=0)-float((Pedals&Back)!=0);
    const float Wheel=float((Pedals&Right)!=0)-float((Pedals&Left)!=0);
    const float Before=Pace;
    const float InFall=Fall;
    const bool WasAir=Air;
    const auto PrevBody=Chassis();
    const double SpinTurn=Rebound.Step(Dt,Air);
    Reservoir(Dt,!Stop && Demand>0 && (Pedals&Boost));
    if(!Air)
    {
        Grip=TractionAt(Hub);
#if !UE_BUILD_SHIPPING
        if(SurfaceOverride.IsSet())Grip=SurfaceOverride.GetValue();
#endif
    }
    const auto Tune=FNightMotorTune::At(Capacity,Edition,Grip);
    const float Response=(1.f+.55f*Grip)*Tune.Rack;
    Steering=FMath::FInterpConstantTo(Steering,Wheel,Dt,Response*(Wheel==0?5.f:3.51f));
    if(!Air)
    {
        const float Cruise=FMath::Lerp(Limit,Highway,Grip)*Tune.Cruise*(Burning?BoostGain:1.f);
        if(Stop)Pace=FMath::FInterpConstantTo(Pace,0.f,Dt,HasDriver()?(1870.f+1110.f*Grip)*Tune.Brake:2520.f);
        else if(Demand!=0)
        {
            const float Climb=float(Angle.Vector().Z)*Demand;
            const float Gear=FMath::SmoothStep(.58f,.84f,Climb);
            const float Max=Demand>0?FMath::Lerp(Cruise,820.f,Gear):FMath::Lerp(-914.f-154.f*Grip,-588.f,Gear);
            const float Torque=(1020.f-365.f*FMath::Clamp(Pace/Cruise,0.f,1.f))*(1.f+.34f*Grip)*Tune.Motor;
            // The shoulder bleeds off speed instead of clamping the car to
            // a lower speed limit the instant it leaves the road.
            const bool RunOut=Pace>Max && Demand>0 && Gear<.01f;
            const float Acceleration=Pace*Demand<0?1640.f+710.f*Grip:RunOut?423.f:Torque*(Burning?1.97f:1.f);
            Pace=FMath::FInterpConstantTo(Pace,Max,Dt,Acceleration);
        }
        else Pace=FMath::FInterpConstantTo(Pace,0.f,Dt,284.f-99.f*Grip);
        if(FMath::Abs(Pace)>8.f && !Stop)
        {
            const float Cap=FMath::Max(Cruise,FMath::Min(Pace,Highway*BoostGain*FMath::Max(Tune.Cruise,1.f)));
            Pace=FMath::Clamp(Pace-float(Angle.Vector().Z)*Dt*547.f,-980.f-Grip*157.f,Cap);
        }
    }
    const double Speed=FMath::Abs(Pace);
    const double Rush=FMath::Min(1.,Speed/Limit);
    const double TurnRate=Tune.Steer*Steering*(Stop && !Air?1.24:1.)*FMath::Clamp(Pace/696.f,-1.f,1.f)*(101.-34.*Rush+12.*Grip*Rush);
    const double Turn=TurnRate*(Air?.12:1.)*Dt+SpinTurn;
    const double Yaw=FRotator::NormalizeAxis(Angle.Yaw+Turn);
    // On soil the tires need a little time to line up with a turn. Once
    // airborne, rotating the body cannot redirect linear momentum.
    Slip-=float(Turn);
    if(!Air)
    {
        const float Bite=FMath::Lerp(7.4f,33.f,Grip)*Tune.Bite+(1.f-float(Rush))*27.f;
        // Tire friction progressively takes up lateral velocity after
        // impact. Clamping slip to the steering limit here would turn
        // a glancing bounce straight back into the wall.
        const float Free=FMath::SmoothStep(0.f,.21f,Rebound.Slide);
        Slip=FRotator::NormalizeAxis(Slip)*FMath::Exp(-FMath::Lerp(Bite,1.8f,Free)*Dt);
        if(!Rebound.Moving())Slip=FMath::Clamp(Slip,-18.f,18.f);
    }
    const FRotator Flat(0,Yaw,0);
    const V Heading=FRotator(0,Yaw+Slip,0).Vector();
    // Forecast a short run on the wheel timeline as well, so an
    // unacknowledged throttle packet cannot carry the driver past a
    // solid sill. A local forecast never authorizes a break or lift.
    float TravelDt=Dt;
    RampView.Easing=false;
    if(HasAuthority())ReadRamp(Heading,Before,Dt);
    else if(HasDriver() && Driver->IsLocallyControlled())
    {
        if(!Motor.Sample.Ramp)ReadRamp(Heading,Before,Dt);
        if(Ramp && Ramp!=RampView.Ready && !Launched && !Air && !Stop && Demand>0.f && Pace>0.f)
            TravelDt=ApproachStep(Heading,Dt);
        if(!Motor.Sample.Ramp && Ramp>0)Ramp=0;
    }
    if(Ramp || Air || Stop || Demand<=0.f || AtRampSpeed(Pace))RunUp={};
    else RunUp.Advance(Before,Pace,Dt);
    // SHORT limits a powered approach. With the brakes on, the host
    // cancels JUMP before that change reaches the driver's next motor
    // sample. Both must keep the same braking distance through the change.
    if(Ramp<0 && !(Pedals&(Brake|Back)))Pace=FMath::Min(Pace,(RampKmh-1)/.036f);
    V Next=Hub+Heading*Pace*TravelDt;
    double Height=Hub.Z;
    FRotator Slope=Flat;
    float Travel[4];
    int Ground=0;
    double Twist=0.;
    V Corner;
    const bool Terrain=SampleWheels(Next,Yaw,Height,Slope,Travel,Ground,&Twist,&Corner);
    const FRotator Surface=Slope;
    const bool Water=ANightIsland::Height(Next.X,Next.Y)<32. && Height<43.;
    const double Gap=Height-Hub.Z;
    const double Road=Pace*Dt*FMath::Tan(FMath::DegreesToRadians(Angle.Pitch));
    // Four tyre contacts on the continuous island mesh can support a
    // banked turn even at a large roll angle. Keep the step and wall
    // guards on built surfaces, tree trunks and unsupported edges.
    const double RiseStep=Terrain?FMath::Max(Road,FMath::Abs(Pace)*Dt*.5):FMath::Abs(Pace)*Dt*.5;
    const bool Edge=Ground>=3 && !Terrain && (FMath::Abs(Slope.Pitch)>47. || FMath::Abs(Slope.Roll)>50.);
    const bool Stable=Terrain || (Ground==4 && Twist<=4. && !Edge);
    const bool Unsupported=Ground<3;
    // A grade supplies a vertical component of velocity. Relax it at
    // gravity on a convex crest instead of conforming to each downslope
    // sample. Terrain normals come from the same four wheel contacts
    // on the server and predicting driver. No fixed height step or timer.
    constexpr float Gravity=1130.f;
    const float Tangent=Ground>=3?FMath::Clamp(float(Pace*FMath::Tan(FMath::DegreesToRadians(Slope.Pitch))),-1200.f,1090.f):0.f;
    const float Inherited=FMath::Clamp(Fall,-1200.f,1090.f);
    const bool Crest=Speed>865. && Inherited-Tangent>94.f &&
        (Inherited>126.f || Tangent<-208.f) && Gap<(Inherited-42.-.5*Gravity*Dt)*Dt;
    const bool Ledge=Unsupported || (Gap<-13.+FMath::Min(0.,Road) && Speed>210.);
    bool Block=!Air && ((Ground>=3 && Gap>36.+RiseStep) || Edge || Water || (Unsupported && Speed<95.));
    bool Landed=false;
    float Compression=0.f;
    if(Block)Slope=Angle;
    if(Air || (!Block && (Crest || Ledge)))
    {
        const float Takeoff=Air?Fall:Inherited;
        Air=true;
        Fall=FMath::Max(-3100.f,Takeoff-Gravity*Dt);
        Next.Z+=.5*(Takeoff+Fall)*Dt;
        if(!Unsupported && Next.Z<=Height+.55 && Fall<=Tangent+15.f)
        {
            Next.Z=Height;
            Air=false;
            Landed=true;
            Compression=Tangent-Fall;
            Spring=FMath::Clamp(-Compression*.014f,-13.f,-2.f);
            Fall=Tangent;
        }
        else
        {
            const double Arc=FMath::RadiansToDegrees(FMath::Atan2(double(Fall)*FMath::Sign(Pace),FMath::Max(540.,Speed)));
            const double NoseGoal=FMath::Clamp(Arc*.68,-29.,28.);
            const double FlightPitch=FMath::Lerp(Angle.Pitch,NoseGoal,1.-FMath::Exp(-4.35*Dt));
            const double FlightRoll=Angle.Roll*FMath::Exp(-1.24*Dt);
            // Bring the wheels parallel to the landing before a bumper
            // can touch down. Estimate time to contact relative to the
            // grade, even when the car is still climbing. Four coplanar
            // wheel samples also permit landing on a road, bridge or roof.
            const double Closing=Tangent-Fall;
            double Settle=0.;
            if(Stable && Closing>0.)
            {
                const double Room=FMath::Max(0.,Next.Z-Height);
                const double Remaining=2.*Room/(FMath::Sqrt(Closing*Closing+2.*Gravity*Room)+Closing);
                const double Weight=1.-FMath::SmoothStep(.025,.24,Remaining);
                Settle=1.-FMath::Pow(1.-Weight,Dt*17.);
            }
            Slope.Pitch=FMath::Lerp(FlightPitch,Slope.Pitch,Settle);
            Slope.Roll=FMath::Lerp(FlightRoll,Slope.Roll,Settle);
        }
    }
    else if(!Block)
    {
        Next.Z=Height;
        // Let short changes of grade unload the suspension before they
        // separate the tires. On smooth roads Fall follows road velocity.
        Fall=Speed<865.?Tangent:FMath::Max(Tangent,Inherited-Gravity*Dt);
        if(Gap>0. && Tangent<=0.f && FMath::Abs(Gap)>24.)Fall=Tangent;
    }
    const double LeanLimit=Terrain || Air?64.:50.;
    Slope.Pitch=FMath::Clamp(Slope.Pitch,-LeanLimit,LeanLimit);
    Slope.Roll=FMath::Clamp(Slope.Roll,-LeanLimit,LeanLimit);
    const V Start=Hub+Angle.RotateVector(Nose),OriginalNext=Next;
    // Test the swept hull in the pose it will occupy. Keep the normal
    // suspension probe independent so a roll does not raise the terrain.
    const auto Shifted=Rebound.Pose(Next,Slope,NightCabin::Axle(Capacity,1),Nose);
    const FQuat Turned=Shifted.GetRotation();
    const V SweepStart=PrevBody.TransformPosition(Nose);
    const V SweepEnd=Shifted.TransformPosition(Nose);
    FCollisionQueryParams Filter(SCENE_QUERY_STAT(NightBumper),false,this);
    if(Driver)Filter.AddIgnoredActor(Driver);
    UWorld* World=GetWorld();
    // LaunchCharacter takes effect on the target’s next movement tick.
    // Exclude just that capsule from re-sweeps and prediction replays.
    const double Now=World->GetTimeSeconds();
    for(auto It=Bumped.CreateIterator();It;++It)
    {
        if(!It.Key().IsValid() || Now>=It.Value())It.RemoveCurrent();
        else Filter.AddIgnoredActor(It.Key().Get());
    }
    FHitResult Hit;
    const FCollisionShape Body=FCollisionShape::MakeBox(NightCabin::Bounds(Capacity));
    auto Sweep=[&](V Target)
    {
        if(!World->SweepSingleByChannel(Hit,SweepStart,Target,Turned,ECC_Pawn,Body,Filter))
            return World->OverlapBlockingTestByChannel(Target,Turned,ECC_Pawn,Body,Filter);
        // Chaos sweeps use one orientation over the entire step. On a
        // crest the *next* pitch can already penetrate the tree at the
        // old hub, losing a real impact at a few particular frame rates.
        // Only recover a contact the old orientation independently confirms
        // on the identical collider. True starting overlaps remain solid.
        if(Hit.bStartPenetrating && Hit.PenetrationDepth<=4.f && FMath::Abs(Pace)>325.f)
        {
            FHitResult FromRoad;
            if(World->SweepSingleByChannel(FromRoad,SweepStart,Target,PrevBody.GetRotation(),ECC_Pawn,Body,Filter) &&
                FromRoad.IsValidBlockingHit() && FromRoad.GetComponent()==Hit.GetComponent() &&
                FromRoad.Item==Hit.Item && (FromRoad.ImpactNormal|Hit.ImpactNormal)>.85)
                Hit=FromRoad;
        }
        return true;
    };
    if(!Block && Sweep(SweepEnd))
    {
        // A shallow tire brush on a ramp is suspension contact, not an impact.
        const bool Relieve=Hit.bStartPenetrating && Hit.PenetrationDepth<4.f && Stable && Hit.Normal.Z>.76;
        Block=(!Relieve && (Hit.bStartPenetrating || !Hit.IsValidBlockingHit())) || Hit.ImpactNormal.Z<.77 ||
            (Air && Fall<0.f && (StruckStem(Hit) || !Stable));
        if(Relieve)Block=false;
    }
    UntilHit=FMath::Max(0.f,UntilHit-Dt);
    ImpactLock=FMath::Max(0.f,ImpactLock-Dt);
    // A replay can end with a fraction of a tick. That tiny throttle
    // step fits inside the sweep skin and repeatedly restarts a stopped
    // car. Check one centimetre up the slope for the same live sill.
    // Reverse, missing rails and ordinary obstacles still move normally.
    if(!Block && Ramp<0 && !Air && Before>=0.f && Before<1.f && Pace>0.f)
    {
        FHitResult Sill;
        if(World->SweepSingleByChannel(Sill,SweepStart,SweepStart+Angle.Vector(),PrevBody.GetRotation(),ECC_Pawn,Body,Filter) &&
           MeetRoof(Sill,Heading,Hub)==ERoofHit::Stop)return;
    }
    auto ContactReady=[&]()
    {
        return Hit.IsValidBlockingHit() || Hit.bStartPenetrating;
    };
    if(Block && ContactReady())
    {
        // A wide bumper can meet two adjacent panels on the same tick.
        // Resolve a single plane at its incoming speed. Anything deeper
        // sees only the remaining speed. Always leave a final sweep so
        // the bounded loop cannot push through a wall it didn't remove.
        const FVector Face=Hit.ImpactNormal;
        const float Incoming=Pace;
        const double Contact=Hit.Distance;
        const auto* Site=Cast<ANightIsland>(Hit.GetActor());
        for(int K=0;Block && ContactReady() && K<4;++K)
        {
            const bool Same=K>0 && Site && Hit.GetActor()==Site && (Face|Hit.ImpactNormal)>.998 &&
                FMath::Abs(Hit.Distance-Contact)<8.;
            const float StartPace=Pace;
#if !UE_BUILD_SHIPPING
            if(K && FParse::Param(FCommandLine::Get(),TEXT("NightImpactTrace")))
            {
                const int Index=Site?Site->Breakable(Hit):INDEX_NONE;
                UE_LOG(LogTemp,Display,TEXT("Impact recheck %d panel %d edge %.3f aligned %.3f same %d"),K,Index,Hit.Distance-Contact,Face|Hit.ImpactNormal,int(Same));
            }
#endif
            if(auto* Foot=Cast<ANightFighter>(Hit.GetActor()))
            {
                if(!PassFighter(*Foot,Hit,Heading))break;
                // A player on a bursting deck still gets the normal hit,
                // but cannot snatch momentum out of an earned jump.
                if(Launched)
                {
#if !UE_BUILD_SHIPPING
                    if(Pace!=StartPace && FParse::Param(FCommandLine::Get(),TEXT("NightCrewRamp")))
                        UE_LOG(LogTemp,Display,TEXT("Ramp crew crossing retained=%.1f contact=%.1f"),StartPace,Pace);
#endif
                    Pace=StartPace;
                }
                Bumped.Add(Foot,Now+.85);
                Filter.AddIgnoredActor(Foot);
            }
            else
            {
                const ERoofHit Roof=MeetRoof(Hit,Heading,Next);
                if(Roof==ERoofHit::Stop)return;
                if(Roof==ERoofHit::Miss && !ResolveImpact(Hit,Heading,Same?Incoming:0.f))break;
            }
            const double Fraction=Hit.Time+(1.-Hit.Time)*FMath::Clamp(double(FMath::Abs(Pace)/FMath::Max(1.f,FMath::Abs(StartPace))),0.,1.);
            Next=FMath::Lerp(Hub,Next,Fraction);
            const V Check=SweepEnd+(Next-OriginalNext);
            Hit=FHitResult();
            Block=Sweep(Check);
        }
    }
    if(HP<=0)return;
    if(Block)
    {
#if !UE_BUILD_SHIPPING
        if(!FirstBlock.IsSet())
        {
            const auto* Land=Cast<ANightIsland>(Hit.GetActor());
            FirstBlock=Land?Land->Breakable(Hit):INDEX_NONE;
            BlockSpeed=-(Heading*Pace|Hit.ImpactNormal);
        }
        if(FMath::Abs(Before)>480.f && FParse::Param(FCommandLine::Get(),TEXT("NightSlopeTrace")))
        {
            UE_LOG(LogTemp,Display,TEXT("UphillBlock %.0f %.1f gap %.1f slope %.2f %.2f last %.2f n %.3f %.3f %.3f start %d depth %.1f t %.3f water %d ground %d hit%s %s"),
                Hub.X,Hub.Z,Gap,Slope.Pitch,Slope.Roll,Angle.Pitch,Hit.ImpactNormal.X,Hit.ImpactNormal.Y,Hit.ImpactNormal.Z,
                Hit.bStartPenetrating?1:0,Hit.PenetrationDepth,Hit.Time,int(Water),Ground,*GetNameSafe(Hit.GetComponent()),*Hit.ImpactPoint.ToCompactString());
        }
#endif
        // A slope change may have rejected the desired ride height
        // before a hull sweep. Probe actual travel before calling that
        // a wall. Tires can walk off an uneven perch at parking speed.
        if(!Hit.bBlockingHit && !Water && Ground>=2)
        {
            const V Attempt=Heading*Pace*TravelDt;
            if(!World->SweepSingleByChannel(Hit,SweepStart,SweepStart+Attempt,PrevBody.GetRotation(),ECC_Pawn,Body,Filter))
            {
                Hub+=Attempt;
                Hub.Z+=FMath::Clamp(Gap,-145.*Dt,190.*Dt);
                Angle=FMath::RInterpConstantTo(Angle,Surface,Dt,112.);
                Angle.Pitch=FMath::Clamp(Angle.Pitch,-53.,53.);
                Angle.Roll=FMath::Clamp(Angle.Roll,-55.,55.);
                return;
            }
        }
        // A hull can brush a steep bank for several steps before the
        // tyres find ground. Reusing InFall on each blocked step erases
        // gravity and lets the car hang against the face indefinitely.
        const bool HitBank=WasAir && Cast<UNightTile>(Hit.GetComponent());
        const float Vertical=HitBank?FMath::Max(-3100.f,InFall-Gravity*Dt):(WasAir?InFall:Fall);
        const V Motion=Heading*Pace+V(0,0,Vertical);
        const V Fallback=FMath::Abs(Pace)>1.f?-Heading*FMath::Sign(Pace):V::UpVector;
        const V Normal=(Hit.bStartPenetrating?Hit.Normal:Hit.ImpactNormal).GetSafeNormal(SMALL_NUMBER,Fallback);
        if(Hit.bStartPenetrating)
        {
            // The new angle can begin partially embedded even if the last
            // one was free. Move out of the overlap, never through a panel.
            const double Depth=FMath::Clamp(double(Hit.PenetrationDepth)+.65,.65,19.);
            Hub+=Normal*Depth;
        }
        else if(Hit.IsValidBlockingHit())
        {
            Hub+=Heading*Pace*TravelDt*FMath::Clamp(double(Hit.Time),0.,1.);
            Hub+=Normal*.37;
        }
        const V Point=Hit.bBlockingHit?Hit.ImpactPoint:SweepStart+Heading*FMath::Sign(Pace)*NightCabin::Bounds(Capacity).X;
        Deflect(Motion,Point,Normal);
        if(HP<=0)return;
        // Ensure a side brush really glides along the face on the next
        // sweep, including when the initial contact was a tiny overlap.
        if(FMath::Abs(Pace)>92.f && FMath::Abs(Normal.Z)<.65 && FMath::Abs(Slip)>18.f)
            Rebound.Slide=FMath::Max(.21f,Rebound.Slide);
        if(!Air && FMath::Abs(Before)<167.f && Demand!=0 && !Water && Ground>=2)
        {
            const V Out=Angle.Vector().GetSafeNormal2D()*Demand*135.*Dt;
            if((Out|Normal)>.01 && !World->SweepTestByChannel(Start,Start+Out,Angle.Quaternion(),ECC_Pawn,Body,Filter))
            {
                Hub+=Out;
                Pace=Demand*96.f;
                Slip=0.f;
            }
        }
        return;
    }
    for(int K=0;K<4;++K)Shocks[K]=FMath::FInterpTo(Shocks[K],Air?-9.f:Travel[K],Dt,18.f);
    if(Landed)Touchdown=FMath::Max(Touchdown,Compression);
    if(!Landed)Spring=FMath::FInterpTo(Spring,Air?2.f:FMath::Clamp(float(-Gap)*.34f,-5.f,5.f),Dt,13.f);
    if(PreviewRamp>0 && PreviewRamp==Ramp && !Launched && Pace>=865.f && Fall>260.f &&
        !(Pedals&(Brake|Back)) && ((Hub-PreviewAt)|Heading)<0. && ((Next-PreviewAt)|Heading)>=0. &&
        V::DistSquared(Next,PreviewAt)<FMath::Square(132.))LaunchRamp();
    Hub=Next;
    Angle=Slope;
    if(Landed && !Terrain && (Twist>6. || Edge))HitGround(Compression,Surface,Corner);
}

void ANightBuggy::SendFrame()
{
    Motor.Hub=Hub;
    Motor.Angle=Angle;
    Motor.Speed=FMath::RoundToInt(Pace);
    Motor.Fall=FMath::RoundToInt(Fall);
    Motor.Slip=FMath::RoundToInt(Slip*100.f);
    Motor.Steer=FMath::RoundToInt(Steering*100);
    Motor.Keys=Pedals;
    Motor.Air=Air;
    if(Motor.Sample.Ramp!=Ramp || Motor.Sample.Launched!=Launched)ForceNetUpdate();
    Motor.Sample.Ramp=Ramp;
    Motor.Sample.Launched=Launched;
    Motor.PitchRate=FMath::RoundToInt(Rebound.Rate.Pitch*10.);
    Motor.RollRate=FMath::RoundToInt(Rebound.Rate.Roll*10.);
    Motor.YawRate=FMath::RoundToInt(Rebound.Rate.Yaw*10.);
    Motor.NoseLift=FMath::RoundToInt(Rebound.Deflection.Pitch*100.);
    Motor.Heel=FMath::RoundToInt(Rebound.Deflection.Roll*100.);
    Motor.Drift=FMath::RoundToInt(Rebound.Slide*1000.f);
    Motor.Charge=FMath::RoundToInt(Charge*65535.f);
    Motor.Cool=FMath::RoundToInt(Cool*250.f);
    Motor.Firing=Burning;
    Motor.Exhausted=Exhausted;
    Motor.Sample.Stamp=NightRules::Now(GetWorld());
    Motor.Ticket=Inputs.Ticket;
    Motor.Through=NightWheelTime(Inputs.Cursor);
}
void ANightBuggy::OnRep_Motor()
{
    const bool Predict=HasDriver() && Driver->IsLocallyControlled();
    const V Seen=GetActorLocation();
    const FRotator Facing=GetActorRotation();
    Hub=Motor.Hub;
    Pace=Motor.Speed;
    // Compressed axes can decode a slight nose-down pitch as 359 degrees.
    // Flight eases pitch and roll as signed slopes before clamping them.
    Angle=Motor.Angle.GetNormalized();
    Steering=Motor.Steer*.01f;
    Fall=Motor.Fall;
    Slip=Motor.Slip*.01f;
    Air=Motor.Air;
    Ramp=Motor.Sample.Ramp;
    RampView.Receive(Ramp);
    RunUp={};
    Launched=Motor.Sample.Launched;
    // The car and the island are replicated on different channels. A
    // confirmed launch must not sweep into a restored rail during replay.
    if(Predict && Launched && Ramp>0 && Ramp==PreviewRamp)
        if(auto* State=GetWorld()->GetGameState<ANightState>();State && State->Island)
            State->Island->ConfirmBurst(Ramp-1);
    if(Launched || Ramp!=PreviewRamp)PreviewRamp=0;
    Rebound.Rate=FRotator(Motor.PitchRate*.1,Motor.YawRate*.1,Motor.RollRate*.1);
    Rebound.Deflection=FRotator(Motor.NoseLift*.01,0.,Motor.Heel*.01);
    Rebound.Slide=Motor.Drift*.001f;
    Charge=Motor.Charge/65535.f;
    Cool=Motor.Cool*.004f;
    Burning=Motor.Firing;
    Exhausted=Motor.Exhausted;
    const uint8 Current=Predict?Pedals:Motor.Keys;
    if(HasDriver() && Ready)
    {
        // Re-simulate in button order on the same terrain, without sending
        // transforms, elapsed times or damage claims from the client.
        const auto Replay=[&](uint8 Keys,float Span)
        {
            Pedals=Keys;
            while(Span>.00001f)
            {
                const float Step=FMath::Min(Span,1.f/60.f);
                Advance(Step);
                Span-=Step;
            }
        };
        const bool Replayed=Predict && Driver->DriveTicket==History.Ticket &&
            History.Replay(Motor.Ticket,Motor.Through,Replay);
        if(!Replayed)
        {
            // Observers have no local wheel history. Extend just to the
            // estimated server frame and ease the new pose in below.
            Replay(Motor.Keys,FMath::Clamp(NightRules::Now(GetWorld())-Motor.Sample.Stamp,0.f,.24f));
        }
    }
    Pedals=Current;
    const FTransform Body=Chassis();
    const FRotator Residual=(Facing-Body.Rotator()).GetNormalized();
    if(Ready && V::DistSquared(Seen,Body.GetLocation())<FMath::Square(1000.) &&
       FMath::Abs(Residual.Yaw)<92. && (HasDriver() || FMath::Abs(Pace)>0 || !Offset.IsNearlyZero()))
    {
        Offset=Seen-Body.GetLocation();
        Bank=Residual;
    }
    else
    {
        SetActorLocationAndRotation(Body.GetLocation(),Body.GetRotation());
        Offset=V::ZeroVector;
        Bank=FRotator::ZeroRotator;
        Correction.Reset();
    }
    Ready=true;
    SetActorTickInterval(0);
}
void ANightBuggy::Tick(float Dt)
{
    NIGHT_TIMED_SCOPE(Cars);
    Super::Tick(Dt);
    if(!Ready || HP<=0)return;
    if(FreshSeat)
    {
        FreshSeat=false;
        const float Frame=GetWorld()->GetDeltaSeconds();
        if(Frame>0 && Dt>Frame+.005f)Dt=Frame;
    }
    const bool Moving=HasDriver() || Air || Rebound.Moving() || FMath::Abs(Pace)>.1f || Offset.SizeSquared()>.0001 || !Bank.IsNearlyZero(.001);
    if(Moving)
    {
        AtRest=0;
        const bool Predict=!HasAuthority() && HasDriver() && Driver->IsLocallyControlled();
        // Render stalls of 200-300 ms happen on map loads. Integrate
        // the game clock in short sweeps so neither peer drops distance
        // or loses the timestamp of the next brake/boost transition.
        float Time=FMath::Min(Dt,.4f);
        if(HasAuthority())
        {
            if(NightRules::Now(GetWorld())-LastPedals>.36f)
            {
                Pedals=Brake;
                // Continue acknowledging the current seat's elapsed time.
                // A zero ticket would replay throttle from before the stall.
                Inputs.Pending.Reset();
            }
        }
        if(Predict)
        {
            RampView.BeginTick(Motor.Sample.Ramp);
            LastDriveFrame=GFrameCounter;
            const double Parked=History.AtInput()-History.LocalTime;
            History.LocalTime+=Time;
            Time=FMath::Max(0.f,Time-float(Parked));
        }
        auto* State=HasAuthority() && HasDriver()?GetWorld()->GetGameState<ANightState>():nullptr;
        const bool Harvest=State && State->OnIsland() && State->Phase!=ENightPhase::Results &&
            State->Island && State->Island->Ready();
        auto HullPose=[&]()
        {
            auto Pose=Chassis();
            Pose.AddToTranslation(Pose.TransformVector(Nose));
            return Pose;
        };
        auto Previous=Harvest?HullPose():FTransform::Identity;
        while(Time>.0001f && HP>0)
        {
            const float Step=Inputs.Step(FMath::Min(Time,FNightRunUp::Step),Pedals);
            Advance(Step);
            // Use the resolved path, including slides and stops. Client
            // prediction and replays never spend a replicated harvest.
            if(Harvest && HP>0 && HasDriver())
            {
                const auto Current=HullPose();
                if(V::DistSquared2D(Previous.GetLocation(),Current.GetLocation())>KINDA_SMALL_NUMBER)
                    State->Island->Orchard.DriveThrough(*State,*this,Previous,Current,NightCabin::Bounds(Capacity));
                Previous=Current;
            }
            Time-=Step;
        }
        const auto Body=Chassis();
        if(!HasAuthority())
        {
            // On a short approach use part of the forward travel to take
            // up any lead of the drawn car. Keeping a fixed per-frame
            // budget through a stall lets the bumper cross a solid sill.
            const V Stride=Body.GetLocation()+Offset-GetActorLocation();
            const double Closing=Predict && (Ramp<0 || RampView.Easing)?FMath::Max(0.,Stride|Offset.GetSafeNormal()):0.;
            Correction.Step(Dt,Offset,Bank,Predict,Closing);
        }
        SetActorLocationAndRotation(Body.GetLocation()+Offset,Body.Rotator()+Bank);
        if(HasAuthority())SendFrame();
#if !UE_BUILD_SHIPPING
        static const bool DriveTrace=FParse::Param(FCommandLine::Get(),TEXT("NightDriveTrace"));
        if(DriveTrace && HasDriver() && Driver->IsLocallyControlled())
        {
            const V Seen=GetActorLocation();
            UE_LOG(LogTemp,Display,TEXT("Night wheel %d %.6f %.6f %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f"),
                int(Driver->DriveTicket),GetWorld()->GetTimeSeconds(),Dt,int(Pedals),Seen.X,Seen.Y,Seen.Z,
                GetActorRotation().Yaw,Pace,Steering,Slip,Offset.Size(),Bank.Yaw,NightRules::Now(GetWorld())-Motor.Sample.Stamp);
        }
#endif
    }
    else
    {
        AtRest+=Dt;
        if(Charge<1.f || Burning || Exhausted)
        {
            Reservoir(Dt,false);
            if(HasAuthority())SendFrame();
        }
    }
    if(FApp::CanEverRender() && GetNetMode()!=NM_DedicatedServer)Present(Dt);
    if(AtRest>.8f && PracticeSkins.IsEmpty())SetActorTickInterval(AwaitPanels?0.f:.33f);
}

// Only the vertex arrays cross threads. A worker can finish safely after
// a car is destroyed, respawned with new seats, or its world is torn down.
struct FNightBodywork
{
    const int Color,Seats;
    const bool Edition;
    Reef::FReefMesh Shell,Controls,Frame,Bottom,Rest;
    std::atomic<bool> Done{false};

    FNightBodywork(int InColor,int InSeats,bool InEdition)
        :Color(InColor),Seats(InSeats),Edition(InEdition){}

    void Build()
    {
        if(Edition)NightMotorArt::SpecialBody(Shell,Color,Seats);
        else NightMotorArt::Body(Shell,Color,Seats);
        NightMotorArt::Handwheel(Controls,Color);
        if(Seats==1)NightMotorArt::Rollbar(Frame,Color);
        NightMotorArt::Upholstery(Bottom,Rest,Color);
        Done.store(true,std::memory_order_release);
    }
};

void ANightBuggy::Dress(double Distance)
{
    // A sleeping car checks range three times per second. Start outside
    // the original reveal radius, including at full road boost. Avoid
    // holding a spare mesh for cars that were only grazed by that ring.
    if(Distance>=48600.){Panels.Reset();return;}
    if(!Panels && Distance>=46500.)return;
    NIGHT_TIMED_SCOPE(CarBody);
    bool Immediate=Distance<3500. || Aboard();
#if !UE_BUILD_SHIPPING
    static const bool Serial=FParse::Param(FCommandLine::Get(),TEXT("NightSerialCars"));
    static const bool Studio=FParse::Param(FCommandLine::Get(),TEXT("NightStillLife"));
    if(Serial && Distance>=41800.)return;
    Immediate|=Serial || Studio;
#endif
    if(!Panels || Panels->Color!=Livery || Panels->Seats!=Capacity || Panels->Edition!=Special())
    {
        Panels=MakeShared<FNightBodywork,ESPMode::ThreadSafe>(Livery,Capacity,Special());
        if(Immediate)Panels->Build();
        else Async(EAsyncExecution::ThreadPool,[Part=Panels](){Part->Build();});
    }
    if(Distance>=41800. || !Panels->Done.load(std::memory_order_acquire))return;
    // Register at most one distant body per frame, especially on a map
    // jump. Never hold back a boarding player or change physics timing.
    static uint64 Last=MAX_uint64;
    if(!Immediate && Last==GFrameCounter)return;
    Last=GFrameCounter;
    const auto Parts=MoveTemp(Panels);
    Paint=Parts->Shell.Render(RootComponent);
    Handwheel=Parts->Controls.Render(Paint);
    if(Capacity==1)Guard=Parts->Frame.Render(Paint);
    for(int I=0;I<Capacity;++I)
    {
        auto* Station=NewObject<USceneComponent>(this);
        Station->SetupAttachment(Paint);
        Station->SetRelativeLocation(NightCabin::Station(Capacity,I));
        Station->RegisterComponent();
        Cushions.Add(Parts->Bottom.Render(Station));
        SeatBacks.Add(Parts->Rest.Render(Station));
    }
}

void ANightBuggy::SetWheelDetail(bool Distant)
{
    NIGHT_TIMED_SCOPE(CarWheels);
    // Reuse immutable geometry on both axles and on other cars of the
    // same livery. Only the mesh section changes. Keep the four original
    // components, suspension, travel and spin through a level change.
    check(IsInGameThread());
    static Reef::FReefMesh Shapes[8][2][2];
    const int Style=FMath::Clamp(int(Livery),0,7);
    auto& Pair=Shapes[Style][int(Distant)];
    const bool Create=Wheels.IsEmpty();
    for(int Side=0;Side<2;++Side)
        if(Pair[Side].P.IsEmpty())NightMotorArt::Wheel(Pair[Side],Style,Side?1:-1,Distant);
    for(int I=0;I<4;++I)
    {
        const Reef::FReefMesh& Shape=Pair[I%2];
        if(Create)Wheels.Add(Shape.Render(RootComponent));
        else Shape.Section(Wheels[I],0,TEXT("Enamel"));
    }
    DistantWheels=Distant;
}

void ANightBuggy::Present(float Dt)
{
    auto* Player=GetWorld()->GetFirstPlayerController();
    auto* Target=Player?Player->GetViewTarget():nullptr;
    // Consume once per presentation, even if several physics substeps or
    // a prediction correction contributed the same ground contact.
    const float Force=FMath::SmoothStep(360.f,1740.f,Touchdown);
    Touchdown=0.f;
    LandingCooldown=FMath::Max(0.f,LandingCooldown-Dt);
    if(!Target)return;
    const double Distance=V::Dist(GetActorLocation(),Target->GetActorLocation());
    if(Force>.015f && LandingCooldown<=0.f && UntilHit<=0.f && Distance<5200.)
    {
        LandingCooldown=.42f;
        if(auto* Sounds=GetWorld()->GetSubsystem<UNightSound>())
            Sounds->At(Driver,TEXT("MotorBump"),Hub,.12f+.47f*Force,.87f-.16f*Force);
        if(auto* FX=GetWorld()->GetSubsystem<UNightFX>(); FX && Force>.1f && Grip<.94f)
        {
            const int Region=NightReach::Climate(FVector2D(Hub)).Region();
            const uint32 Soil=Region==1?0xe4f8ff:Region==4?0xe4b479:Region==6?0xeedaba:0xbb9b70;
            for(int I=0;I<4;++I)
            {
                const V At=GetActorTransform().TransformPosition(NightCabin::Axle(Capacity,I)+V(0,0,Shocks[I]-35.));
                FX->Burst(At,(GetActorUpVector()+GetActorRightVector()*(I%2?.72:-.72)).GetSafeNormal(),
                    2+FMath::RoundToInt(6.f*Force),Soil,115.f+108.f*Force,2.5f+Force,.28f+.16f*Force);
            }
        }
    }
    if(!Paint)Dress(Distance);
    AwaitPanels=Panels.IsValid() && Distance<41800.;
    if(!Paint)return;
    const bool Show=Distance<43000.;
    if(Show)
    {
        // Use angular size so a scope, spectator or high resolution
        // display sees the detailed hubs from farther away. The two
        // thresholds keep camera bob from toggling between meshes.
        const auto* View=Player->PlayerCameraManager.Get();
        const double Range=View?V::Dist(GetActorLocation(),View->GetCameraLocation()):Distance;
        const double Fov=View?FMath::Clamp(double(View->GetFOVAngle()),5.,150.):90.;
        int32 W=0,H=0;
        Player->GetViewportSize(W,H);
        const double Coverage=40.*FMath::Clamp(W,1920,3840)/FMath::Max(1.,Range*FMath::Tan(FMath::DegreesToRadians(Fov*.5)));
        bool Distant=Coverage<(DistantWheels?17.:13.);
#if !UE_BUILD_SHIPPING
        static const bool Study=FParse::Param(FCommandLine::Get(),TEXT("NightStillLife"));
        static const bool Far=FParse::Param(FCommandLine::Get(),TEXT("NightWheelFar"));
        static const bool Auto=FParse::Param(FCommandLine::Get(),TEXT("NightWheelAuto"));
        if(Study && !Auto)Distant=Far;
        if(Study && Auto)
            UE_LOG(LogTemp,Display,TEXT("Rim view %.1f cm fov %.2f width %d coverage %.3f distant %d"),
                Range,Fov,W,Coverage,int(Distant));
#endif
        if(Wheels.IsEmpty() || Distant!=DistantWheels)SetWheelDetail(Distant);
    }
    if(Paint->IsVisible()!=Show)
    {
        Paint->SetVisibility(Show);
        Handwheel->SetVisibility(Show);
        for(UProceduralMeshComponent* Rim:Wheels)Rim->SetVisibility(Show);
    }
    if(!PracticeSkins.IsEmpty())ShowPracticeCrew(Dt,Show);
    // Fold the frame into the rear deck for broad mantles, tails and wings.
    // Only the artwork moves. The drive, seat transform and collision are
    // identical on server and clients, including before a new skin streams in.
    bool Open=false;
    for(int I=0;I<Cushions.Num();++I)
    {
        const auto* F=Rider(I);
        const FNightRig* Rig=F && F->Body?F->Body->Rig.Get():nullptr;
        if(!Rig && PracticeCrew.IsValidIndex(I-1))Rig=PracticeCrew[I-1]->Rig.Get();
        if(Rig && NightSupport::FoldGuard(*Rig))Open=true;
        const auto& Fit=Rig?Rig->Seat:FNightSeatFit{};
        Folded[I]=FMath::FInterpConstantTo(Folded[I],Fit.LowBack?1.f:0.f,Dt,Fit.LowBack?8.f:4.f);
        Fit.Place(Cushions[I],SeatBacks[I],FMath::SmoothStep(0.f,1.f,Folded[I]),Show);
    }
    if(Guard)
    {
        Stowed=FMath::FInterpConstantTo(Stowed,Open?1.f:0.f,Dt,Open?7.f:3.4f);
        const float Travel=FMath::SmoothStep(0.f,1.f,Stowed);
        if(Guard->IsVisible()!=(Show && Stowed<1.f))Guard->SetVisibility(Show && Stowed<1.f);
        if(Guard->IsVisible())Guard->SetRelativeLocation(V(0,0,-74*Travel));
    }
    RoadLights(Dt,Distance,Show);
    if(Show)Crumple(Distance);
    if(!Show && Engine.IsEmpty())return;
    Rev(Dt,Distance);
    const float Ratio=FMath::Min(1.f,FMath::Abs(Pace/Limit));
    Spin=FMath::Fmod(Spin-Pace*Dt/40.f,2.f*PI);
    const FRotator Lean=NightCabin::Roll(Steering,Ratio);
    Handwheel->SetRelativeLocationAndRotation(NightCabin::Hub+NightCabin::Station(Capacity,0),NightCabin::Turn(Steering));
    Paint->SetRelativeLocationAndRotation(V(0,0,Spring),Lean);
    for(int I=0;I<4;++I)
    {
        const FQuat SteeringWheel(V::UpVector,I<2?FMath::DegreesToRadians(Steering*24.f):0.f);
        Wheels[I]->SetRelativeLocationAndRotation(NightCabin::Axle(Capacity,I)+V(0,0,Shocks[I]),SteeringWheel*FQuat(V::RightVector,-Spin));
    }
    SmokeTime=FMath::Max(0.f,SmokeTime-Dt);
    if(HP<MaxHP*.37f && Distance<13100. && SmokeTime<=0.f)
    {
        SmokeTime=HP<MaxHP*.16f?.036f:.088f;
        const V EngineBay=Paint->GetComponentTransform().TransformPosition(V(-135.+NightCabin::Chassis(Capacity,Capacity-1).X,0.,87.));
        if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
        {
            FX->Combat.Smoke(EngineBay,GetActorForwardVector()*Pace,false);
            if(HP<MaxHP*.16f)FX->Burst(EngineBay,V::UpVector,2,0xff822f,204,3.f,.3f);
        }
    }
    Plume=FMath::Max(0.f,Plume-Dt);
    if(Burning && Distance<9640. && Plume<=0.f)
    {
        Plume=.021f;
        const V Rear=NightCabin::Chassis(Capacity,Capacity-1);
        if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
            for(int Side:{-1,1})
            {
                // Follow both bent brass outlets as the suspension moves.
                const V Tip=Paint->GetComponentTransform().TransformPosition(V(Rear.X-183.,(38.+Rear.Y)*Side,67.5));
                const V Jet=GetActorQuat().RotateVector(V(-420.,60.*Side,205.));
                FX->Spark(Tip,Jet,FLinearColor(.095f,.73f,1.f,.9f),5.4f,.13f,.04f,3.5f,58.f);
                FX->Spark(Tip,Jet*.59,FLinearColor(.82f,1.f,1.f,1.f),3.f,.067f,.038f,3.5f,58.f);
            }
    }
    if(Distance<5200. && !Air && FMath::Abs(Pace)>24.f)
    {
        auto* FX=GetWorld()->GetSubsystem<UNightFX>();
        if(FX)for(int I=2;I<4;++I)
        {
            const V Foot=GetActorTransform().TransformPosition(NightCabin::Axle(Capacity,I)+V(0,0,Shocks[I]-40.));
            FX->Roll(*this,I==3,Foot,GetActorRightVector(),Pace,(Pedals&Brake)!=0);
        }
    }
}

void ANightBuggy::Rev(float Dt,double Range)
{
    if((!HasDriver() || Range>=9350.) && Engine.IsEmpty())return;
    if(auto* Audio=GetWorld()->GetSubsystem<UNightSound>())
        Audio->Drive(*this,DriveMix,Engine,Dt,Range,Pedals,Slip);
}
void ANightBuggy::Dent(int Damage)
{
    if(!HasAuthority() || Damage<1 || HP<=0)return;
    HP=FMath::Max(0,HP-Damage);
    ForceNetUpdate();
    if(HP>0)return;
    Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for(int I=Capacity-1;I>=0;--I)if(auto* F=Rider(I))LeaveRider(*F,true);
    Crash(Chassis().TransformPosition(V(0,0,98)),true);
    SetActorHiddenInGame(true);
    SetLifeSpan(.22f);
}

void ANightBuggy::BreakThrough_Implementation(FVector_NetQuantize Where)
{
    if(!FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)return;
    BurstTime=GetWorld()->GetTimeSeconds();
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
    {
        const V Spray=(GetActorForwardVector()+V::UpVector).GetSafeNormal();
        FX->Burst(Where,Spray,36,0xffbe57,930,4.8f,.48f);
        FX->Burst(Where,Spray,21,0xfff1bd,1260,2.8f,.32f);
    }
    GetWorld()->GetSubsystem<UNightSound>()->At(Driver,"MotorBump",Where,.91f,.81f);
}

void ANightBuggy::Crash_Implementation(FVector_NetQuantize Where,bool Total)
{
    if(!FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)return;
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
    {
        FX->Burst(Where,V::UpVector,Total?48:11,0xffad37,Total?634:246,Total?6.7f:2.6f,Total?.61f:.31f);
        if(Total)
        {
            const V Motion=TravelVelocity();
            FX->Burst(Where,V::UpVector,27,0x1f3142,312,9.5f,.75f);
            FX->Combat.Smoke(Where,Motion,true);
            FX->Wreck(Paint,Wheels,Motion);
        }
    }
    GetWorld()->GetSubsystem<UNightSound>()->At(Driver,Total?"MotorBreak":"MotorBump",Where,Total?.93f:.64f);
}
