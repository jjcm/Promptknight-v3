#include "NightAmbulance.h"
#include "NightFighter.h"
#include "NightBuggy.h"
#include "NightIsland.h"
#include "NightMode.h"
#include "NightPilot.h"
#include "NightAtlas.h"
#include "NightTile.h"
#include "NightSound.h"
#include "NightFX.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

namespace NightMedic
{
    const FVector Box(266.,114.,129.);
    const FVector Offset(0,0,137.);
}

ANightAmbulance::ANightAmbulance()
{
    bReplicates=true;
    bAlwaysRelevant=true;
    SetReplicateMovement(false);
    SetNetUpdateFrequency(5);
    SetMinNetUpdateFrequency(.5);
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    auto* Hull=CreateDefaultSubobject<UBoxComponent>(TEXT("Ambulance"));
    Hull->SetupAttachment(RootComponent);
    Hull->SetRelativeLocation(NightMedic::Offset);
    Hull->SetBoxExtent(NightMedic::Box);
    Hull->SetGenerateOverlapEvents(false);
    Hull->SetCanEverAffectNavigation(false);
    Hull->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Hull->CanCharacterStepUpOn=ECB_No;
}

void ANightAmbulance::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ANightAmbulance,Medic);
    DOREPLIFETIME(ANightAmbulance,Patient);
    DOREPLIFETIME(ANightAmbulance,Since);
    DOREPLIFETIME(ANightAmbulance,Available);
}

void ANightAmbulance::BeginPlay()
{
    Super::BeginPlay();
    if(FApp::CanEverRender() && GetNetMode()!=NM_DedicatedServer)Build();
}

void ANightAmbulance::Park(ANightMode& Mode,const ANightIsland& Island)
{
    // Put the stations off the principal entrances. Use an independent
    // stream so an extra bay cannot move a chest or a player spawn.
    FRandomStream Draw(Mode.Match->Seed^0x312fad6);
    const auto& Lots=NightReach::Lots();
    int Placed[8]={};
    for(int Pass=0;Pass<3;++Pass)
    for(const auto& Lot:Lots)
    {
        const int Coast=NightReach::Climate(FVector2D(Lot.Origin)).Region();
        if(Placed[Coast]>Pass || (Pass==0 && Lot.Kind/10!=4))continue;
        for(int Attempt=0;Attempt<18;++Attempt)
        {
            const double Theta=Lot.Yaw+(Attempt%2?1.:-1.)*(.18+Attempt*.112);
            const double Radius=Lot.Radius+Draw.FRandRange(854.f,1725.f);
            const FVector P=ANightIsland::At(Lot.Origin.X+cos(Theta)*Radius,Lot.Origin.Y+sin(Theta)*Radius);
            const FVector N=ANightIsland::Normal(P.X,P.Y);
            if(P.Z<120 || N.Z<.994 || !Island.Room(P,555))continue;
            bool Near=false;
            for(const ANightBuggy* Car:Mode.Motors)if(FVector::DistSquared2D(Car->GetActorLocation(),P)<FMath::Square(1410.))Near=true;
            for(const ANightAmbulance* Van:Mode.Ambulances)if(FVector::DistSquared2D(Van->GetActorLocation(),P)<FMath::Square(31000.))Near=true;
            if(Near)continue;
            const auto R=FRotationMatrix::MakeFromZX(N,FRotator(0,FMath::RadiansToDegrees(Theta)+90.,0).Vector()).Rotator();
            for(double X:{-196.,196.})for(double Y:{-99.,99.})
            {
                const FVector Foot=P+R.RotateVector(FVector(X,Y,0.));
                if(FMath::Abs(ANightIsland::Height(Foot.X,Foot.Y)-Foot.Z)>11.)Near=true;
            }
            if(Near || Mode.GetWorld()->OverlapBlockingTestByChannel(P+N*170.,R.Quaternion(),ECC_Pawn,
                FCollisionShape::MakeBox(FVector(422,255,137))))continue;
            if(auto* Van=Mode.GetWorld()->SpawnActor<ANightAmbulance>(P,R))
            {
                Mode.Ambulances.Add(Van);
                ++Placed[Coast];
                break;
            }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Night ambulances %d, bays %d %d %d %d %d %d %d %d"),Mode.Ambulances.Num(),
        Placed[0],Placed[1],Placed[2],Placed[3],Placed[4],Placed[5],Placed[6],Placed[7]);
}

bool ANightAmbulance::Reachable(const ANightFighter& F) const
{
    if(!F.Standing() || F.Bot || F.Ride || !F.Armed() || F.PullProgress()>=0)return false;
    const FVector Here=F.GetActorLocation();
    if(FVector::DistSquared(Here,GetActorLocation())>FMath::Square(589.))return false;
    const FVector Local=GetActorTransform().InverseTransformPositionNoScale(Here);
    if(Local.Z<15. || Local.Z>226.)return false;
    const FBox Volume(NightMedic::Offset-NightMedic::Box,NightMedic::Offset+NightMedic::Box);
    if(Volume.ComputeSquaredDistanceToPoint(Local)>FMath::Square(202.))return false;
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(NightAmbulance),false,&F);
    Sight.AddIgnoredActor(this);
    return !GetWorld()->LineTraceTestByChannel(Here,GetActorTransform().TransformPosition(Volume.GetClosestPointTo(Local)),ECC_Visibility,Sight);
}

ANightAmbulance* ANightAmbulance::Nearby(const ANightFighter& F)
{
    if(F.Bot || !F.Standing() || F.Ride)return nullptr;
    for(TActorIterator<ANightAmbulance> It(F.GetWorld());It;++It)
        if(It->Reachable(F))return *It;
    return nullptr;
}

ANightFighter* ANightAmbulance::PatientFor(const ANightFighter& F)
{
    auto* State=F.GetWorld()->GetGameState<ANightState>();
    auto* Self=State?State->FindSeat(F.User):nullptr;
    if(!Self || !Self->Team || !F.Standing() || State->Practice || State->Phase!=ENightPhase::Battle)return nullptr;
    ANightFighter* Next=nullptr;
    for(TActorIterator<ANightFighter> It(F.GetWorld());It;++It)
    {
        if(It->Bot || It->Place<=1 || !It->TokenRecovered || It->ScoreIssued || !State->Squad(It->User,F.User))continue;
        if(F.HasAuthority() && (!IsValid(It->Pilot) || !It->Pilot->ActiveRound || It->Pilot->Fighter()!=*It))continue;
        bool Reserved=false;
        for(TActorIterator<ANightAmbulance> Van(F.GetWorld());Van;++Van)
            if(Van->Active() && Van->Medic!=&F && Van->Patient==*It){Reserved=true;break;}
        if(!Reserved && (!Next || It->EndAt<Next->EndAt || (It->EndAt==Next->EndAt && It->User<Next->User)))Next=*It;
    }
    return Next;
}

float ANightAmbulance::Wait() const
{
    return FMath::Max(0.f,Available-NightRules::Now(GetWorld()));
}
float ANightAmbulance::Progress() const
{
    return Active()?FMath::Clamp((NightRules::Now(GetWorld())-Since)/HoldTime,0.f,1.f):0.f;
}

bool ANightAmbulance::Start(ANightFighter& F,uint16 Ticket)
{
    if(!HasAuthority() || !Ticket || Active() || Wait()>0 || !Reachable(F) || F.HandsBusy() ||
       F.SwingPhase()>=0 || F.HealAt>=0 || !F.Pilot || !F.Pilot->ActiveRound)return false;
    Patient=PatientFor(F);
    if(!Patient)return false;
    Medic=&F;
    F.Release();
    F.ReloadAt=-20;
    F.Helping=true;
    F.ForceNetUpdate();
    Confirmed=Called=false;
    Serial=Ticket;
    Since=Contact=NightRules::Now(GetWorld());
    ForceNetUpdate();
    return true;
}

void ANightAmbulance::Pulse(ANightFighter& F,uint16 Ticket,bool Commit)
{
    if(!HasAuthority() || Medic!=&F || Serial!=Ticket || !Active())return;
    Contact=NightRules::Now(GetWorld());
    Confirmed|=Commit;
}

void ANightAmbulance::Stop(bool Success)
{
    if(!HasAuthority() || !Active())return;
    if(Success)Available=NightRules::Now(GetWorld())+Recharge;
    if(IsValid(Medic))
    {
        Medic->Helping=false;
        Medic->ForceNetUpdate();
        if(IsValid(Medic->Pilot))Medic->Pilot->ClientAidDone(Serial);
    }
    Since=-1;
    Medic=Patient=nullptr;
    ForceNetUpdate();
}

bool ANightAmbulance::Landing(FVector& At) const
{
    // Try the rear doors, each side and then the front. Check headroom
    // against solid geometry and the actual capsule before charging a use.
    for(const FVector& Spot:{FVector(-408,0,0),FVector(-390,135,0),FVector(-390,-135,0),
                              FVector(-130,261,0),FVector(-130,-261,0),FVector(412,0,0)})
    {
        FVector P=GetActorTransform().TransformPosition(Spot);
        FHitResult Ground;
        if(!GetWorld()->LineTraceSingleByChannel(Ground,P+FVector(0,0,66),P-FVector(0,0,160),ECC_Visibility) ||
           Ground.ImpactNormal.Z<.76 || Ground.bStartPenetrating)continue;
        const auto* Shape=Patient->GetCapsuleComponent();
        P=Ground.ImpactPoint+FVector(0,0,Shape->GetScaledCapsuleHalfHeight()+6.);
        if(GetWorld()->OverlapBlockingTestByChannel(P,FQuat::Identity,ECC_Pawn,Shape->GetCollisionShape()))continue;
        At=P;
        return true;
    }
    return false;
}

void ANightAmbulance::Tick(float Dt)
{
    Super::Tick(Dt);
    const float Now=NightRules::Now(GetWorld());
    if(HasAuthority() && Active())
    {
        auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
        if(!Mode || !IsValid(Medic) || !IsValid(Patient) || !IsValid(Medic->Pilot) || Medic->Pilot->Fighter()!=Medic ||
           !Medic->Helping || !Reachable(*Medic) || !IsValid(Patient->Pilot) || !Patient->Pilot->ActiveRound ||
           Patient->Pilot->Fighter()!=Patient || !Patient->TokenRecovered || Patient->ScoreIssued || Patient->Place<=1 ||
           !Mode->Match->Squad(Medic->User,Patient->User) || Now-Contact>1.45f)
        {
            Stop(false);
        }
        else
        {
            if(!Called && Now-Since>.6f && Now-LastAlarm>=5.f)
            {
                Called=true;
                LastAlarm=Now;
                int Listeners=0;
                for(ANightFighter* Bot:Mode->Fighters)
                {
                    if(!IsValid(Bot) || !Bot->Bot || !Bot->Standing() || Bot->Gliding ||
                       FVector::DistSquared2D(Bot->GetActorLocation(),GetActorLocation())>FMath::Square(12100.) ||
                       Bot->Quarry.IsValid() || (HashCombineFast(Bot->RoamSeed,GetTypeHash(Serial))%100)>=38)continue;
                    Bot->Investigate(GetActorLocation(),8.6f);
                    if(++Listeners>=3)break;
                }
            }
            if(Confirmed && Now-Since>=HoldTime)
            {
                FVector At;
                const bool Success=Landing(At) && Mode->ReturnPlayer(*Patient,*Medic,At,FRotator(0,GetActorRotation().Yaw+180.,0));
                if(!Success && Medic->Pilot)Medic->Pilot->ClientNotice(TEXT("Ambulance blocked. Clear the doors and try again."));
                Stop(Success);
            }
        }
    }
    if(Lamps)UpdateLights(Now);
}
