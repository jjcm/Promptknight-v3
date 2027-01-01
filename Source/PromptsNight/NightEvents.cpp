#include "NightEvents.h"
#include "NightProfiling.h"
#include "NightBotCrew.h"
#include "NightChest.h"
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightMode.h"
#include "NightRules.h"
#include "NightAtlas.h"
#include "NightPilot.h"
#include "NightFX.h"
#include "NightFacade.h"
#include "NightStructure.h"
#include "NightSound.h"
#include "ReefGeometry.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Net/UnrealNetwork.h"

using EEventKind=ENightEvent;
ANightEvent::ANightEvent()
{
    bReplicates=true;
    SetReplicateMovement(false);
    SetNetUpdateFrequency(2.f);
    SetNetCullDistanceSquared(FMath::Square(43000.f));
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Anchor")));
    RootComponent->SetMobility(EComponentMobility::Movable);
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PrePhysics;
}
void ANightEvent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ANightEvent,Kind,COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ANightEvent,Origin,COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ANightEvent,End,COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ANightEvent,Number,COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ANightEvent,Start,COND_InitialOnly);
    DOREPLIFETIME(ANightEvent,HP);
    DOREPLIFETIME(ANightEvent,Switched);
    DOREPLIFETIME(ANightEvent,Active);
    DOREPLIFETIME(ANightEvent,Reward);
}
ANightEvent* ANightEvent::Spawn(ANightMode& Host,ENightEvent Which,const FTransform& Where,int Index,FVector Goal,float Time)
{
    auto* A=Host.GetWorld()->SpawnActorDeferred<ANightEvent>(StaticClass(),Where,nullptr,nullptr,
                                                            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!A)return nullptr;
    A->Kind=Which;
    A->Origin=Where.GetLocation();
    A->End=Goal;
    A->Start=Time;
    A->Number=Index;
    A->HP=Which==EEventKind::Bridge?280:Which==EEventKind::Door?105:Which==EEventKind::Window?16:58;
    A->bAlwaysRelevant=A->Mobile() || Which==EEventKind::Airdrop || Which==EEventKind::Station ||
        Which==EEventKind::Garage || Which==EEventKind::Cavern || Which==EEventKind::Cable;
    A->FinishSpawning(Where);
    return A;
}
UBoxComponent* ANightEvent::Block(FVector Center,FVector Half,FQuat Turn,USceneComponent* Parent)
{
    // Deterministic names let CharacterMovement resolve a replicated moving
    // floor on the other machine. Always build solids even on headless hosts.
    const FName Name(*FString::Printf(TEXT("Plate_%d"),Solids.Num()));
    auto* Box=NewObject<UBoxComponent>(this,Name,RF_Transient);
    Box->SetupAttachment(Parent?Parent:RootComponent.Get());
    Box->SetNetAddressable();
    Box->SetCanEverAffectNavigation(false);
    Box->SetRelativeLocationAndRotation(Center,Turn);
    Box->SetMobility(EComponentMobility::Movable);
    Box->SetBoxExtent(Half);
    Box->SetGenerateOverlapEvents(false);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionObjectType(Mobile() || Kind==EEventKind::Door?ECC_WorldDynamic:ECC_WorldStatic);
    Box->SetCollisionResponseToAllChannels(ECR_Block);
    Box->RegisterComponent();
    Solids.Add(Box);
    return Box;
}
UProceduralMeshComponent* ANightEvent::Draw(const Reef::FReefMesh& Mesh,const TCHAR* Finish,USceneComponent* Parent)
{
    if(!LocalArt() || Mesh.P.IsEmpty())return nullptr;
    auto* C=Mesh.Render(Parent?Parent:RootComponent.Get(),Finish);
    C->SetCullDistance(Mobile() || Kind==EEventKind::Station?135000.f:42500.f);
    return C;
}
void ANightEvent::Relief(Reef::FReefMesh& Mesh)
{
    if(!LocalArt() || Mesh.P.IsEmpty())return;
    if(!UNightFacade::Carved()){Draw(Mesh,TEXT("Lacquer"));return;}
    // Use the house engraver's smoothing fans, triplanar bedrock normals
    // and real mortar relief. Gameplay collision stays on the event boxes.
    FNightPanel Panel;
    Panel.Section=0;
    Panel.Bedrock=Kind==ENightEvent::Cavern;
    Panel.Type=Kind==ENightEvent::Bridge?ENightPart::Timber:ENightPart::Masonry;
    Panel.Paint=MakeUnique<Reef::FReefMesh>(MoveTemp(Mesh));
    // A replicated site that first becomes relevant during a match
    // still draws immediately. Only stage work behind the loading screen.
    auto* State=GetWorld()->GetGameState<ANightState>();
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightSingleFormation")))State=nullptr;
#endif
    if(State && State->Phase==ENightPhase::Countdown && State->LaunchAt<=0)
    {
        State->QueueSurface(*this,MoveTemp(Panel));
        return;
    }
    auto* ReliefMesh=NewReliefMesh();
    Panel.Paint->Section(ReliefMesh,0,TEXT("Masonry"));
    ReliefMesh->Engrave(Panel);
    ReliefMesh->RegisterComponent();
}
UNightFacade* ANightEvent::NewReliefMesh()
{
    auto* ReliefMesh=NewObject<UNightFacade>(this,NAME_None,RF_Transient);
    ReliefMesh->SetupAttachment(RootComponent);
    ReliefMesh->SetMobility(EComponentMobility::Movable);
    ReliefMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ReliefMesh->SetGenerateOverlapEvents(false);
    ReliefMesh->SetCanEverAffectNavigation(false);
    ReliefMesh->SetCullDistance(Kind==ENightEvent::Cavern?115000.f:65400.f);
    return ReliefMesh;
}
void ANightEvent::Stow(ANightMode& Host,FVector Pad,bool Attach)
{
    if(Reward || !HasAuthority())return;
    const FTransform Pose(GetActorQuat(),WorldPoint(Pad));
    Reward=ANightChest::Prize(*this,Pose,int32(uint32(Host.Match->Seed)+uint32(Number)));
    if(!Reward)return;
    Host.Chests.Add(Reward);
    if(Attach)
    {
        Reward->bAlwaysRelevant=bAlwaysRelevant;
        Reward->AttachToActor(this,FAttachmentTransformRules::KeepWorldTransform);
        Reward->ForceNetUpdate();
    }
    ForceNetUpdate();
}
void ANightEvent::BeginPlay()
{
    Super::BeginPlay();
    // Replication can deliver every train car, station and cave in one
    // packet burst. Give a loading client the same staged work as the host.
    // Objects discovered in play still need their collision immediately.
    if(!HasAuthority() && LocalArt())
    {
        auto* State=GetWorld()->GetGameState<ANightState>();
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightImmediateSites")))State=nullptr;
#endif
        if(State && State->Phase==ENightPhase::Countdown && State->LaunchAt<=0)
        {
            State->QueueSite(*this);
            return;
        }
    }
    Fit();
}
void ANightEvent::Fit()
{
    if(Assembled)return;
    switch(Kind)
    {
        case EEventKind::Coach: Coach(); break;
        case EEventKind::Station: Station(); break;
        case EEventKind::Caravan:
        case EEventKind::Airdrop: Outpost(); break;
        case EEventKind::Cavern: Cave(); break;
        default: Streets();
    }
    Assembled=true;
    if(Wrecked() || Kind==EEventKind::Door)Changed();
    if(Kind==EEventKind::Pad && Flag)SetActorTickInterval(.05f);
    else if(Kind==EEventKind::Garage)SetActorTickInterval(.125f);
    else if(!Mobile() && Kind!=EEventKind::Airdrop && Kind!=EEventKind::Door)SetActorTickEnabled(false);
}
void ANightEvent::Tick(float Dt)
{
    NIGHT_TIMED_SCOPE(Events);
    Super::Tick(Dt);
    if(!Assembled)return;
    const auto* State=GetWorld()->GetGameState<ANightState>();
    if(!State || !State->OnIsland() || State->Phase==ENightPhase::Results)return;
    const float T=State->Phase==ENightPhase::Battle?FMath::Max(0.,State->GetServerWorldTimeSeconds()-State->BattleStart):0.;
    if(Kind==EEventKind::Pad && Flag)
    {
        if(!Flag->WasRecentlyRendered(.35f))return;
        if(const auto* PC=GetWorld()->GetFirstPlayerController())
        {
            FVector Eye;
            FRotator Look;
            PC->GetPlayerViewPoint(Eye,Look);
            const double Wave=FMath::Sin(T*4.3+Number);
            const FVector Base=Origin+FVector(0,0,76.+Wave*6.);
            Flag->SetWorldLocationAndRotation(Base,FRotator(0.,(Eye-Base).Rotation().Yaw,0.));
        }
        return;
    }
    if(Mobile())Move(Dt,T);
    if(Kind==EEventKind::Airdrop || Kind==EEventKind::Caravan)Cargo(Dt,T);
    if(Kind==EEventKind::Door)SetDoor(Dt);
    if(Kind==EEventKind::Garage && State->Phase==ENightPhase::Battle)Service(Dt);
}
void ANightEvent::Move(float Dt,float Clock)
{
    // Local integration absorbs small time-sync changes. Correct a join or
    // map restart directly instead of racing to catch up across the island.
    const auto* State=GetWorld()->GetGameState<ANightState>();
    if(MotorClock<0. || FMath::Abs(MotorClock-Clock)>.55 || Clock<=0.f)MotorClock=Clock;
    else
    {
        MotorClock+=Dt;
        MotorClock+=FMath::Clamp(double(Clock)-MotorClock,-Dt*.041,Dt*.041);
    }
    FTransform Pose;
    if(Kind==EEventKind::Coach)Pose=NightEvents::TrainPose(State->Seed,MotorClock,Number,&TravelSpeed);
    else
    {
        FVector Forward;
        const auto P=NightExcursion::Convoy(Start+280.*(Active?Switched:MotorClock),Forward);
        Pose=FTransform(FRotationMatrix::MakeFromZX(ANightIsland::Normal(P.X,P.Y),Forward).ToQuat(),P);
        TravelSpeed=Active?0.f:280.f;
    }
    SetActorTransform(Pose,false,nullptr,ETeleportType::None);
    if(HasAuthority() && Kind==EEventKind::Caravan && (GuardClock-=Dt)<=0.f)
    {
        GuardClock=.24f;
        auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
        if(Host)NightBots::Escort(*Host,GetActorLocation(),GetActorForwardVector(),!Active && Clock<410.f);
    }
}
void NightEvents::Clear(UWorld* World)
{
    for(TActorIterator<ANightEvent> It(World);It;++It)It->Destroy();
}
bool NightEvents::Locomotive(UWorld* World,FVector& Position,float& SpeedCm)
{
    if(World)for(TActorIterator<ANightEvent> It(World);It;++It)
        if(It->Kind==EEventKind::Coach && It->Number==0)
        {
            Position=It->GetActorLocation();
            SpeedCm=It->TravelSpeed;
            return true;
        }
    return false;
}
bool ANightEvent::VisibleOnChart()const
{
    switch(Kind)
    {
        case EEventKind::Coach:return !Number;
        case EEventKind::Caravan:return !Active;
        case EEventKind::Airdrop:return !Active && !IsHidden();
        case EEventKind::Garage:
        case EEventKind::Station:
        case EEventKind::Cavern:return true;
        default:return false;
    }
}
