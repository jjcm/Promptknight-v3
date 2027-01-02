#include "NightFighter.h"
#include "NightFinale.h"
#include "NightOrchard.h"
#include "NightBounce.h"
#include "NightProfiling.h"
#include "NightEvents.h"
#include "NightSlide.h"
#include "NightView.h"
#include "NightVideo.h"
#include "NightBoom.h"
#include "Wardrobe.h"
#include "NightGround.h"
#include "NightMode.h"
#include "NightPilot.h"
#include "NightBuggy.h"
#include "NightIsland.h"
#include "NightSupply.h"
#include "NightBook.h"
#include "NightFX.h"
#include "NightSound.h"
#include "NightFootfall.h"
#include "NightChest.h"
#include "Performer.h"
#include "ReefGeometry.h"
#include "NightFiligree.h"
#include "ProceduralMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Engine/ScopedMovementUpdate.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

using namespace NightRules;

float UNightMovement::GetMaxSpeed() const
{
    if(auto* OwnerFighter=Cast<ANightFighter>(GetOwner()))return OwnerFighter->Speed();
    return Super::GetMaxSpeed();
}

ANightFighter::ANightFighter(const FObjectInitializer& Init)
 : Super(Init.SetDefaultSubobjectClass<UNightMovement>(ACharacter::CharacterMovementComponentName))
{
    PrimaryActorTick.bCanEverTick=true;
    bReplicates=true;
    bAlwaysRelevant=true;
    SetNetUpdateFrequency(38);
    SetMinNetUpdateFrequency(15);
    SetReplicateMovement(true);
    GetCapsuleComponent()->InitCapsuleSize(38.f,88.f);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetMesh()->SetRelativeLocation(FVector(0,0,-88));
    Body=CreateDefaultSubobject<UPerformer>(TEXT("Contender"));
    Body->SetupAttachment(GetMesh());
    bUseControllerRotationYaw=true;
    bUseControllerRotationPitch=false;
    bUseControllerRotationRoll=false;
    auto* Movement=GetCharacterMovement();
    Movement->GetNavAgentPropertiesRef().bCanCrouch=true;
    Movement->SetCrouchedHalfHeight(60);
    Movement->bRunPhysicsWithNoController=true;
    Movement->bOrientRotationToMovement=false;
    Movement->AirControl=.71f;
    Movement->AirControlBoostMultiplier=1.09f;
    Movement->MaxAcceleration=2690.f;
    Movement->GroundFriction=7.6f;
    Movement->BrakingDecelerationWalking=1930.f;
    Movement->BrakingDecelerationFalling=139.f;
    Movement->MaxStepHeight=43.f;
    // Preserve the 50 ms substep through the engine's longest clamped tick.
    Movement->MaxSimulationIterations=16;
    Movement->JumpZVelocity=NightRules::JumpLift;
    Movement->GravityScale=.076f;
    Movement->SetWalkableFloorAngle(46);
    Movement->MaxWalkSpeed=SprintSpeed;
    JumpMaxHoldTime=NightRules::JumpHold;
}
void ANightFighter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ANightFighter,Ride);
    DOREPLIFETIME_CONDITION(ANightFighter,DriveTicket,COND_OwnerOnly);
    DOREPLIFETIME(ANightFighter,User);
    DOREPLIFETIME(ANightFighter,Alias);
    DOREPLIFETIME(ANightFighter,Skin);
    DOREPLIFETIME(ANightFighter,Bot);
    DOREPLIFETIME(ANightFighter,Guardian);
    DOREPLIFETIME(ANightFighter,Arriving);
    DOREPLIFETIME(ANightFighter,PrizeTaken);
    DOREPLIFETIME(ANightFighter,PostHome);
    DOREPLIFETIME(ANightFighter,PostRegion);
    DOREPLIFETIME_CONDITION(ANightFighter,Relic,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ANightFighter,OwlContacts,COND_OwnerOnly);
    DOREPLIFETIME(ANightFighter,GuardPost);
    DOREPLIFETIME(ANightFighter,PursuedBy);
    DOREPLIFETIME(ANightFighter,CrownRank);
    DOREPLIFETIME(ANightFighter,Health);
    DOREPLIFETIME(ANightFighter,Helping);
    DOREPLIFETIME(ANightFighter,TokenRecovered);
    DOREPLIFETIME(ANightFighter,Raising);
    DOREPLIFETIME(ANightFighter,Rescuer);
    DOREPLIFETIME(ANightFighter,RescueDue);
    DOREPLIFETIME(ANightFighter,RescueCount);
    DOREPLIFETIME(ANightFighter,Downed);
    DOREPLIFETIME(ANightFighter,CableTime);
    DOREPLIFETIME(ANightFighter,FromHigh);
    DOREPLIFETIME_CONDITION_NOTIFY(ANightFighter,Cable,COND_None,REPNOTIFY_Always);
    DOREPLIFETIME(ANightFighter,CableJump);
    DOREPLIFETIME(ANightFighter,Shield);
    DOREPLIFETIME(ANightFighter,Takedowns);
    DOREPLIFETIME(ANightFighter,Gun);
    DOREPLIFETIME(ANightFighter,Mallet);
    DOREPLIFETIME(ANightFighter,SwingAt);
    DOREPLIFETIME(ANightFighter,Stroke);
    DOREPLIFETIME(ANightFighter,Place);
    DOREPLIFETIME(ANightFighter,Tonics);
    DOREPLIFETIME(ANightFighter,HeldKind);
    DOREPLIFETIME(ANightFighter,CastAt);
    DOREPLIFETIME(ANightFighter,CastKind);
    DOREPLIFETIME_CONDITION(ANightFighter,HeldStack,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ANightFighter,Shells,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ANightFighter,StackRows,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ANightFighter,FruitBag,COND_OwnerOnly);
    // The owner already predicts this from the held button. An older echo
    // would also be sampled as the next move's aim flag and sent back.
    DOREPLIFETIME_CONDITION(ANightFighter,IsAiming,COND_SkipOwner);
    DOREPLIFETIME(ANightFighter,Sprinting);
    DOREPLIFETIME_CONDITION(ANightFighter,TravelHint,COND_SimulatedOnly);
    DOREPLIFETIME_CONDITION(ANightFighter,JumpHint,COND_SimulatedOnly);
    DOREPLIFETIME_CONDITION(ANightFighter,GripAt,COND_SimulatedOnly);
    DOREPLIFETIME(ANightFighter,Walking);
    DOREPLIFETIME(ANightFighter,Gliding);
    DOREPLIFETIME(ANightFighter,Staged);
    DOREPLIFETIME(ANightFighter,Winner);
    DOREPLIFETIME(ANightFighter,Pitch);
    DOREPLIFETIME_CONDITION(ANightFighter,SeatHeading,COND_SkipOwner);
    DOREPLIFETIME(ANightFighter,ReloadAt);
    DOREPLIFETIME(ANightFighter,SwapAt);
    DOREPLIFETIME(ANightFighter,HealAt);
    DOREPLIFETIME(ANightFighter,HitAt);
    DOREPLIFETIME(ANightFighter,Wound);
    DOREPLIFETIME(ANightFighter,EndAt);
    DOREPLIFETIME(ANightFighter,FinalHold);
    DOREPLIFETIME(ANightFighter,EndDrop);
    DOREPLIFETIME(ANightFighter,EndVelocity);
    DOREPLIFETIME(ANightFighter,Gear);
    DOREPLIFETIME(ANightFighter,OtherModels);
}
void ANightFighter::BeginPlay()
{
    Super::BeginPlay();
    TurnPrev=GetActorRotation().Yaw;
    AddTickPrerequisiteComponent(GetCharacterMovement());
}
void ANightFighter::Enter(const FString& Id,const FString& Name,const FString& Costume,bool IsBot,int Seed,bool Preview)
{
    User=Id;
    Alias=Name;
    Skin=Costume;
    Bot=IsBot;
    BotSquad=GuardPost=0;
    WasGuard=false;
    BotNotes.Reset();
    RoamSeed=Seed;
    Strategy.Initialize(Seed);
    BotLook=GetActorRotation();
    OtherModels.Reset();
    Gear.SetNum(5);
    for(int I=0;I<5;++I)
    {
        auto& Slot=Gear[I];
        Slot.Position=INDEX_NONE;
        Slot.Type=I;
        Slot.Equipped=false;
        Slot.Signature=Slot.Tier=Slot.Variant=0;
        Slot.Loaded=Slot.Spare=0;
    }
    // Every contestant begins with the permanent melee tool. Even the
    // sidearm, its first magazine and all healing must come from a chest.
    Mallet=true;
    TradeItem.Reset();
    TradeConfirmed=false;
    NextSweep=NextAction=0;
    StackRows.Reset();
    Tonics=Shells=0;
    CastAt=-20.f;CastKind=INDEX_NONE;
    HeldKind=HeldStack=INDEX_NONE;
    GroundDrink.Reset();
    FruitBag.Reset();
    if(IsBot)bUseControllerRotationYaw=false;
    Staged=Preview;
    if(Staged)
    {
        GetCharacterMovement()->DisableMovement();
        ForceNetUpdate();
    }
    else LaunchFromSky();
}

#if !UE_BUILD_SHIPPING
// Fixed equipment for offline range, trajectory and animation fixtures.
void ANightFighter::EquipRangePistol()
{
    check(GetNetMode()==NM_Standalone && !Staged);
    Mallet=false;
    Gun=Pistol;
    auto& Slot=Gear[Pistol];
    Slot.Equipped=true;
    Slot.Variant=0;
    Slot.Loaded=NightRules::Gun(Pistol).Magazine;
    Slot.Spare=NightRules::Gun(Pistol).Supply;
}
#endif

void ANightFighter::OnRep_Ride()
{
    const bool Seated=IsValid(Ride);
    if(SeatTick.IsValid())RemoveTickPrerequisiteActor(SeatTick.Get());
    SeatTick.Reset();
    bUseControllerRotationYaw=!Seated && !Bot && !Zipline();
    if(Seated)
    {
        SpringCredit=0.;CableJump=false;
        if(HasAuthority() && HoldingSupply())
        {
            HeldStack=HeldKind=INDEX_NONE;
            Mallet=!Gear.IsValidIndex(Gun) || !Gear[Gun].Equipped;
        }
    }
    auto* M=Travel();
    M->Reach=false;
    M->Motion.Running=false;
    M->Motion.Slide=M->Motion.Duration=0;
    M->StopMovementImmediately();
    PreviousPoseLocation.Reset();
    // The seat follows both axles. Restore the upright character capsule
    // before walking physics queries the ground on the server or client.
    if(!Seated)SetActorRotation(FRotator(0,Sight().Yaw,0),ETeleportType::TeleportPhysics);
    GetCapsuleComponent()->SetCollisionEnabled(Seated?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryAndPhysics);
    if(HasAuthority())SetReplicateMovement(!Seated);
    if(Seated)
    {
        M->DisableMovement();
        M->SetComponentTickEnabled(false);
        AddTickPrerequisiteActor(Ride);
        SeatTick=Ride.Get();
        SetActorTransform(Ride->Seat(this),false,nullptr,ETeleportType::TeleportPhysics);
    }
    else if(Alive())
    {
        M->SetComponentTickEnabled(true);
        M->SetMovementMode(MOVE_Falling);
    }
}
void ANightFighter::ClientExitMotor_Implementation(FVector_NetQuantize10 Where)
{
    if(!HasAuthority() && Alive())
    {
        if(Ride){Ride=nullptr;OnRep_Ride();}
        SetActorLocationAndRotation(Where,FRotator(0,Sight().Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
    }
}

void ANightFighter::LaunchFromSky()
{
    Staged=false;
    auto* M=GetCharacterMovement();
    M->SetMovementMode(MOVE_Falling);
    M->Velocity=FVector(0,0,-459.f);
    ForceNetUpdate();
}

float ANightFighter::Now() const {return NightRules::Now(GetWorld());}
bool ANightFighter::CanBurst() const
{
    return Sprinting && !Walking && !IsAiming && !bIsCrouched && HealAt<0 && ReloadAt<0 &&
           SwapAt<0 && SwingPhase()<0 && Now()-LastShot>.28f;
}
float ANightFighter::Speed() const
{
    if(Place!=0)return 0;
    if(Downed)return CrawlSpeed;
    if(Gliding)return 1520;
    if(Dashing())return NightRules::DashGroundSpeed;
    if(DashJumping())return NightRules::DashJumpSpeed;
    if(SlideProgress()>=0)return 930;
    if(bIsCrouched)return CrouchSpeed;
    if(HealAt>0 || Walking)return WalkSpeed;
    if(IsAiming)return AimSpeed;
    if(SwingPhase()>=0)return RunSpeed*.74f;
    if(Bursting() && CanBurst())return Relic==2?SprintSpeed*1.1f:SprintSpeed;
    return RunSpeed;
}
bool ANightFighter::Armed() const
{
    const auto* Match=GetWorld()->GetGameState<ANightState>();
    return Alive() && !Gliding && Match && Match->Phase==ENightPhase::Battle;
}
bool ANightFighter::Passenger() const
{
    return Standing() && IsValid(Ride) && Ride->Place(this)>0;
}
bool ANightFighter::ReadyToFire() const
{
    return ReadyBy(Now());
}
bool ANightFighter::ReadyBy(float Deadline) const
{
    return Armed() && CanUseGun() && !UsingTool() && !PendingBlow && Gear.IsValidIndex(Gun) && Gear[Gun].Equipped && SwapAt<0 && ReloadAt<0 && HealAt<0 &&
           NextShot<=Deadline && Gear[Gun].Loaded>0;
}
float ANightFighter::ReloadPhase() const {return ReloadAt<0?-1:FMath::Clamp((Now()-ReloadAt)/WeaponStats().Reload,0.f,1.f);}
float ANightFighter::SwapPhase() const {return SwapAt<0?-1:FMath::Clamp((Now()-SwapAt)/SwapSeconds,0.f,1.f);}
float ANightFighter::HealPhase() const {return HealAt<0?-1:FMath::Clamp((Now()-HealAt)/HealSeconds,0.f,1.f);}
float ANightFighter::DownTime() const {return EndAt<0?-1:FMath::Max(0.f,Now()-EndAt);}
void ANightFighter::CheckJumpInput(float DeltaTime)
{
    if(Downed || Zipline()){StopJumping();return;}
    // Runs on the original input, the server and movement replays, before
    // Unreal tests CanJump. Its capsule expansion tests the actual ceiling.
    auto* Move=Travel();
    if(bPressedJump && Alive() && !Staged && !Gliding && !Ride && !Move->Motion.Pulling() &&
       (Move->IsMovingOnGround() || Move->IsFalling()) && (bIsCrouched || Move->bWantsToCrouch))
    {
        const bool Low=Move->bWantsToCrouch;
        Move->bWantsToCrouch=false;
        if(bIsCrouched && Move->IsMovingOnGround())
        {
            Move->UnCrouch(false);
            if(bIsCrouched && Move->Motion.Slide>0.f && Move->CurrentFloor.IsWalkableFloor())
            {
                // On fast downhill transitions the base of the expanded
                // capsule can touch the previous triangle. Try a small
                // swept lift, then rerun the engine's full clearance test.
                // A low roof keeps the original crouch, pose and position.
                FScopedMovementUpdate Lift(GetCapsuleComponent(),EScopedUpdate::DeferredUpdates);
                FHitResult Stop;
                AddActorWorldOffset(FVector(0,0,4.5),true,&Stop,ETeleportType::TeleportPhysics);
                if(!Stop.bBlockingHit)Move->UnCrouch(false);
                if(bIsCrouched)Lift.RevertMove();
            }
        }
#if !UE_BUILD_SHIPPING
        if(bIsCrouched && FParse::Param(FCommandLine::Get(),TEXT("NightSlideJump")))
            UE_LOG(LogTemp,Display,TEXT("Night jump ceiling at %s floor %.4f separation %.3f mode %d"),
                *GetActorLocation().ToString(),Move->CurrentFloor.HitResult.ImpactNormal.Z,Move->CurrentFloor.FloorDist,int(Move->MovementMode));
#endif
        if(!bIsCrouched)
        {
            // Preserve downhill velocity and lockout. Holding crouch should
            // lower us on landing without granting another speed impulse.
            Move->Motion.Slide=0;
            Move->Motion.WasLow=Low;
        }
        Super::CheckJumpInput(DeltaTime);
        Move->bWantsToCrouch=Low;
        return;
    }
    Super::CheckJumpInput(DeltaTime);
}

void ANightFighter::SetControls(bool Aim,bool Sprint,bool Walk,bool CrouchKey)
{
    if(!Standing() || Ride || Helping)return;
    IsAiming=Aim && !UsingTool();
    Sprinting=Sprint && !Aim;
    Walking=Walk;
    if(Gliding)return;
    if(CrouchKey)Crouch();else UnCrouch();
}
void ANightFighter::Release()
{
    Holding=BufferedPress=false;
    Sprinting=IsAiming=Walking=false;
    Travel()->Reach=false;
    StopJumping();
}
void ANightFighter::Trigger(bool Down)
{
    if(!HasAuthority())return;
    BufferedPress=false;
    Holding=Down && !HoldingSupply() && Armed() && CanUseGun() && !(Ride && UsingTool());
    if(!Holding || !Gear.IsValidIndex(Gun))return;
    HealAt=-20.f;
    if(Mallet){Swing();return;}
    if(ReadyToFire())Fire();
    else if(Gear[Gun].Loaded==0)Reload();
    // A slightly early semi-auto press may finish the current cycle while
    // held. Never queue across a reload, draw or other use of the hands.
    else if(!WeaponStats().Repeating && ReadyBy(Now()+NightHandling::PressWindow))BufferedPress=true;
}
const FNightSlot* ANightFighter::AtKey(int Key) const
{
    if(!Gear.IsValidIndex(Key))return nullptr;
    for(const auto& S:Gear)if(S.Equipped && S.Key()==Key)return &S;
    for(const auto& S:OtherModels)if(S.Key()==Key)return &S;
    return nullptr;
}

// Keep collection order for 7-9 and select the nth fruit of a single
// effect for numbered stacks. A new variety never changes an existing key.
int ANightFighter::FruitCount(bool Blue) const
{
    int Count=0;
    for(int Token:FruitBag)if(!(Token&FNightFruit::BounceFlag) && FNightFruit::FromToken(Token).Blue==Blue)++Count;
    return Count;
}

int ANightFighter::FruitToken(int Stack,int Offset) const
{
    const bool Bounce=Stack==BounceStack;
    if(Stack<HealthStack || Stack>BounceStack || Offset<0 || Offset>=(Bounce?3:PerStack))return INDEX_NONE;
    int Skip=(Stack%2)*PerStack+Offset;
    for(int Token:FruitBag)
    {
        const auto Fruit=FNightFruit::FromToken(Token);
        if(Fruit.Bounce==Bounce && (Bounce || Fruit.Blue==(Stack>=ShieldStack)) && Skip--==0)return Token;
    }
    return INDEX_NONE;
}

int ANightFighter::StackSize(int Stack) const
{
    if(Stack<0 || Stack>=StackCount)return 0;
    if(IsShell(Stack))return FMath::Clamp(Shells-(Stack-ShellStack)*PerStack,0,PerStack);
    if(Stack==BounceStack)
    {
        int Count=0;
        for(int Token:FruitBag)if(Token&FNightFruit::BounceFlag)++Count;
        return Count;
    }
    const int Total=Stack<HealthStack?Tonics:FruitCount(Stack>=ShieldStack);
    return FMath::Clamp(Total-(Stack%2)*PerStack,0,PerStack);
}

void ANightFighter::SyncStacks()
{
    if(StackRows.Num()!=StackCount)StackRows.Init(INDEX_NONE,StackCount);
    for(int I=0;I<StackCount;++I)if(!StackSize(I))StackRows[I]=INDEX_NONE;
    for(int I=0;I<StackCount;++I)
    {
        if(StackRows[I]!=INDEX_NONE || !StackSize(I))continue;
        for(int J=Ammo-1;J>=0;--J)
            if(!AtKey(J) && !StackRows.Contains(J)){StackRows[I]=J;break;}
    }
    if(!HoldingSupply())return;
    if(!StackSize(HeldStack))
    {
        HeldStack=HeldKind=INDEX_NONE;
        Mallet=!Gear.IsValidIndex(Gun) || !Gear[Gun].Equipped;
        NextShot=FMath::Max(NextShot,Now()+SwapSeconds);
        return;
    }
    HeldKind=HeldStack<HealthStack?Tonic:IsShell(HeldStack)?Armor:
        FNightFruit::FromToken(FruitToken(HeldStack,0)).Kind();
}

int ANightFighter::ActiveRow() const
{
    if(HoldingSupply() && StackRows.IsValidIndex(HeldStack))return StackRows[HeldStack];
    if(!UsingTool() && Gear.IsValidIndex(Gun) && Gear[Gun].Equipped)return Gear[Gun].Key();
    return Ammo; // permanent hammer
}

void ANightFighter::SelectSupply(int Stack)
{
    if(!HasAuthority() || !Armed() || Staged || HandsBusy() || PendingBlow || SwingPhase()>=0 ||
       !StackRows.IsValidIndex(Stack) || StackAt(StackRows[Stack])!=Stack || HeldStack==Stack)return;
    Holding=BufferedPress=IsAiming=Mallet=false;
    SwapAt=HealAt=ReloadAt=-20.f;
    HeldStack=Stack;
    SyncStacks();
    ForceNetUpdate();
}

void ANightFighter::UseHeld(int Expected,int Receipt,const FRotator& Aim,bool Aimed)
{
    if(!CanHandleInventory() || Expected!=HeldStack || !StackRows.IsValidIndex(Expected))return;
    const int Row=StackRows[Expected];
    if(StackAt(Row)!=Expected || DropToken(Row)!=Receipt)return;
    if(!Aimed){if(Expected==BounceStack)EatFruit(Receipt,&Aim);else UseSupply(Row);return;}
    const bool Bottle=Expected<HealthStack,Shell=IsShell(Expected);
    if(!Bottle && !Shell && (Receipt<=0 || !FruitBag.Contains(Receipt)))return;
    const int Kind=Bottle?Tonic:Shell?Armor:FNightFruit::FromToken(Receipt).Kind();
    if(!ANightBounce::Toss(*this,&Aim,Kind,true))return;
    if(Bottle)--Tonics;
    else if(Shell)--Shells;
    else FruitBag.RemoveSingle(Receipt);
    SyncStacks();
    NextAction=Now()+.28f;
    ForceNetUpdate();
}

int ANightFighter::StackAt(int Row) const
{
    if(!Gear.IsValidIndex(Row) || AtKey(Row))return INDEX_NONE;
    const int I=StackRows.Find(Row);
    return StackSize(I)?I:INDEX_NONE;
}

int ANightFighter::SupplyAt(int Row) const
{
    const int I=StackAt(Row);
    return I<HealthStack || IsShell(I)?StackSize(I):-StackSize(I);
}

// Quick use follows the missing meter. A direct key explicitly selects
// the effect, so a wounded player can still choose to restore shield.
int ANightFighter::QuickToken(int Row) const
{
    for(int J=0;J<Ammo;++J)
    {
        if(Row!=INDEX_NONE && J!=Row)continue;
        const int I=StackAt(J);
        if(I==INDEX_NONE)continue;
        if(I==BounceStack)
        {
            if(Row!=INDEX_NONE)return FruitToken(I,0);
            continue;
        }
        const bool Blue=I>=ShieldStack;
        if(Row==INDEX_NONE && Blue!=(Health>=100))continue;
        if((Blue?Shield:Health)>=100)continue;
        return I<HealthStack?0:IsShell(I)?ShellToken:FruitToken(I,0);
    }
    return INDEX_NONE;
}

void ANightFighter::UseSupply(int Row)
{
    if(!HasAuthority())return;
    const int Token=QuickToken(Row);
    if(Token==0)Heal();
    else if(Token==ShellToken)
    {
        if(!CanHandleInventory() || Shells<=0 || Shield>=100)return;
        --Shells;
        SyncStacks();
        RestoreShell();
        NextAction=Now()+.28f;
        ForceNetUpdate();
    }
    else if(Token>0)EatFruit(Token);
}

bool ANightFighter::CanPack(bool Blue,bool Bounce) const
{
    const int Packed=StackSize(BounceStack);
    if(Bounce)return Packed<FNightFruit::Bunch && (Packed || FreeKey()!=INDEX_NONE);
    const int Count=FruitCount(Blue);
    return Count<2*PerStack && (Count%PerStack || FreeKey()!=INDEX_NONE);
}

int ANightFighter::FreeKey() const
{
    for(int I=0;I<Ammo;++I)if(!AtKey(I) && !SupplyAt(I))return I;
    return INDEX_NONE;
}

const FNightSlot* ANightFighter::FindWeapon(int Kind,int Model) const
{
    if(!Gear.IsValidIndex(Kind))return nullptr;
    if(Gear[Kind].Matches(Model))return &Gear[Kind];
    for(const auto& S:OtherModels)if(S.Type==Kind && S.Matches(Model))return &S;
    return nullptr;
}

void ANightFighter::MoveWeapon(int Request)
{
    if(!CanHandleInventory() || Request<0 || Request>=Ammo*Variants*2)return;
    const int Id=Request/2;
    const auto* Weapon=FindWeapon(Id%Ammo,Id/Ammo);
    if(!Weapon)return;
    const int From=Weapon->Key(),To=From+(Request%2?1:-1);
    SwapRows(From,To,Id,ModelAt(To));
}

int ANightFighter::ModelAt(int Row) const
{
    const auto* Weapon=AtKey(Row);
    if(Weapon)return Weapon->Type+Ammo*Weapon->Variant;
    const int Stack=StackAt(Row);
    return Stack==INDEX_NONE?INDEX_NONE:Ammo*Variants+1+Stack;
}

// One atomic exchange. Never replay intermediate moves through occupied
// slots or move a replacement that arrived while the pointer was down.
void ANightFighter::SwapRows(int From,int To,int ExpectedFrom,int ExpectedTo)
{
    if(!CanHandleInventory() || From==To || !Gear.IsValidIndex(From) || !Gear.IsValidIndex(To) ||
       ExpectedFrom<0 || ModelAt(From)!=ExpectedFrom || ModelAt(To)!=ExpectedTo)return;
    auto* A=const_cast<FNightSlot*>(AtKey(From));
    auto* B=const_cast<FNightSlot*>(AtKey(To));
    const int First=StackAt(From),Second=StackAt(To);
    if(A)A->Position=To;
    else StackRows[First]=To;
    if(B)B->Position=From;
    else if(Second!=INDEX_NONE)StackRows[Second]=From;
    ForceNetUpdate();
}

void ANightFighter::CycleKey(int Key,bool RedirectDraw)
{
    auto* S=const_cast<FNightSlot*>(AtKey(Key));
    if(!S || !HasAuthority() || !Standing() || !CanUseGun() || Gliding || PendingBlow || SwingPhase()>=0)return;
    if(SwapAt>=0 && !RedirectDraw)return;
    const int Kind=S->Type;
    auto& Primary=Gear[Kind];
    if(S!=&Primary)
    {
        Swap(*S,Primary);
        Swap(S->Spare,Primary.Spare);
        if(Gun==Kind)Mallet=true; // force the normal draw delay even within a class
    }
    Cycle(Kind,RedirectDraw);
}

void ANightFighter::RemoveWeapon(int Kind,int Model)
{
    auto& S=Gear[Kind];
    const bool Primary=S.Matches(Model);
    const int Index=OtherModels.IndexOfByPredicate([&](const FNightSlot& W){return W.Type==Kind && (Primary || W.Matches(Model));});
    if(Primary)
    {
        const int Reserve=S.Spare;
        S=Index==INDEX_NONE?FNightSlot{}:OtherModels[Index];
        S.Type=Kind;
        if(S.Equipped)S.Spare=Reserve;
    }
    if(Index!=INDEX_NONE)OtherModels.RemoveAtSwap(Index);
}

void ANightFighter::Cycle(int Slot,bool RedirectDraw)
{
    if(!HasAuthority() || !Standing() || !CanUseGun() || Gliding || !Gear.IsValidIndex(Slot) || !Gear[Slot].Equipped ||
       (Gun==Slot && !Mallet && !HoldingSupply()) || (SwapAt>=0 && !RedirectDraw) || PendingBlow || SwingPhase()>=0)return;
    // A new player choice replaces the draw in progress. Restart the
    // entire draw interval before the newly selected gun can fire.
    if(Mallet || HoldingSupply())Holding=BufferedPress=false;
    HeldStack=HeldKind=INDEX_NONE;
    Mallet=false;
    Gun=Slot;
    SwapAt=Now();
    HealAt=ReloadAt=-20;
    NextShot=FMath::Max(NextShot,SwapAt+SwapSeconds);
    ForceNetUpdate();
}
void ANightFighter::Reload()
{
    if(!HasAuthority() || !Standing() || !CanUseGun() || Gliding || UsingTool() || ReloadAt>0 || SwapAt>0 || !Gear.IsValidIndex(Gun))return;
    auto& Slot=Gear[Gun];
    if(Slot.Loaded>=WeaponStats().Magazine || Slot.Spare<=0)return;
    HealAt=-20;
    ReloadAt=Now();
    ForceNetUpdate();
}
void ANightFighter::Heal(ANightSupply* Ground)
{
    if(!HasAuthority() || Downed || Helping || !Armed() || SwingPhase()>=0 || PendingBlow ||
        (!Ground && Tonics<=0) || Health>=100 || SwapAt>=0 || HealAt>=0)return;
    GroundDrink=Ground;
    HealAt=Now();
    Holding=false;
    ReloadAt=-20;
    ForceNetUpdate();
}
void ANightFighter::SetBase(FMovementBaseInterfaceData* Surface,const FName BoneName,bool Notify)
{
    // Locally reconstructed terrain has world-space collision and cannot move.
    // Don't attach relative movement or network object references to it.
    if(Surface && Surface->IsValid())
    {
        UObject* BaseOwner=Surface->GetMovementBaseObjectOwner();
        if(Cast<ANightIsland>(BaseOwner))Surface=nullptr;
        // All rigid cargo shares the deck's reference frame. Basing on a
        // chest instead drops the carrier's tick prerequisite for one frame
        // and rotates network corrections about a different origin.
        if(auto* Chest=Cast<ANightChest>(BaseOwner))
            if(auto* Carrier=Cast<ANightEvent>(Chest->GetAttachParentActor()))
                if(auto* Deck=Carrier->MovingDeck())
                {
                    FMovementBaseInterfaceData Platform(Deck);
                    return Super::SetBase(&Platform,NAME_None,Notify);
                }
    }
    Super::SetBase(Surface,BoneName,Notify);
}
void ANightFighter::Landed(const FHitResult& Hit)
{
    const auto* Move=GetCharacterMovement();
    const bool ScoreFall=HasAuthority() && Armed() && !CableJump && !Zipline() && !Ride && !Gliding && !Winner;
    CableJump=false;
    const float Fall=ScoreFall?LandingLoss(Move->Velocity,Hit.ImpactNormal,FMath::Abs(Move->GetGravityZ()),SpringCredit):0.f;
    SpringCredit=0.;
    Super::Landed(Hit);
    LandAge=0;
    LandingDip=!IsAiming && LocalZoom<=0.f;
    if(Fall>0.f)Hurt(Relic==5?Fall*.5f:Fall,nullptr,FallElimination,Hit.ImpactPoint,Hit.ImpactNormal);
    if(Gliding)
    {
#if !UE_BUILD_SHIPPING
        if(Bot && HasAuthority() && FParse::Param(FCommandLine::Get(),TEXT("NightLandingTrace")))
        {
            const FVector Target=Scavenge.IsValid()?Scavenge->GetActorLocation():Goal;
            const FVector Here=GetActorLocation();
            UE_LOG(LogTemp,Display,TEXT("Night touchdown %s %.3f %.1f %.1f"),*User,Now(),Here.X,Here.Y);
            UE_LOG(LogTemp,Display,TEXT("Glider arrival loot=%d gap=%.2f speed=%.2f above=%.2f feet=%.2f"),
                int(Scavenge.IsValid()),FVector::Dist2D(Here,Target),GetVelocity().Size2D(),
                Hit.ImpactPoint.Z-Target.Z,Hit.ImpactPoint.Z);
        }
#endif
        Gliding=false;
        GetCharacterMovement()->GravityScale=1.31f;
        if(HasAuthority())ForceNetUpdate();
    }
    if(!FApp::CanEverRender())return;
    GetWorld()->GetSubsystem<UNightSound>()->Landing(this,Hit);
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())FX->Land(Hit.ImpactPoint);
}

int ANightFighter::AmmoRoom(int Kind,bool Automatic) const
{
    if(!Gear.IsValidIndex(Kind))return 0;
    const auto& Bag=Gear[Kind];
    int Unit=NightRules::Gun(Kind,Bag.Equipped?Bag.Variant:0).Supply;
    for(const auto& W:OtherModels)if(W.Type==Kind)Unit=FMath::Max(Unit,NightRules::Gun(Kind,W.Variant).Supply);
    const int Limit=!Automatic?4*Unit:Bag.Equipped?2*Unit:FMath::Max(1,Unit/4);
    return FMath::Max(0,Limit-Bag.Spare);
}

int ANightFighter::BoxRounds(const ANightSupply& Item,int Kind,bool Automatic) const
{
    const auto& Left=Item.Cargo.Remaining;
    const int Count=Left.IsValidIndex(Kind)?Left[Kind]:NightRules::Gun(Kind).Supply;
    return FMath::Min(Count,AmmoRoom(Kind,Automatic));
}

bool ANightFighter::Usable(int Kind) const
{
    if(!Alive() || Gliding || HandsBusy())return false;
    if(Kind==Armor)return Bot?Shield<100:Shells<ShellLimit && (Shells%PerStack || FreeKey()!=INDEX_NONE);
    if(Kind==Tonic)return Tonics<NectarLimit && (Tonics%PerStack || FreeKey()!=INDEX_NONE);
    if(FNightFruit::IsFruit(Kind))return !Bot && Armed() && !Staged && CanPack(FNightFruit::FromKind(Kind).Blue,Kind==FNightFruit::BounceKind);
    if(Kind==Ammo)
    {
        for(auto& Slot:Gear)
            if((!Bot || Slot.Equipped) && AmmoRoom(Slot.Type,false)>0)return true;
        return false;
    }
    return Gear.IsValidIndex(Kind) && (!Gear[Kind].Equipped || Gear[Kind].Tier<MaxTier || Gear[Kind].Spare<NightRules::Gun(Kind,Gear[Kind].Variant).Supply*4);
}

bool ANightFighter::DifferentModel(const ANightSupply& Item) const
{
    return Gear.IsValidIndex(Item.Kind) && Gear[Item.Kind].Equipped && Gear[Item.Kind].Variant!=Item.Cargo.Variant;
}

bool ANightFighter::NeedsHold(const ANightSupply& Item) const
{
    if(Bot || !Gear.IsValidIndex(Item.Kind))return false;
    if(const auto* S=FindWeapon(Item.Kind,Item.Cargo.Variant))return S->Tier<MaxTier;
    return FreeKey()==INDEX_NONE;
}

bool ANightFighter::CanTake(const ANightSupply& Item) const
{
    if((HealAt>=0 && GroundDrink.Get()==&Item) || Downed || Item.InFlight() || Item.Cargo.Variant>=NightRules::Variants)return false;
    if(!Bot && Gear.IsValidIndex(Item.Kind))
    {
        if(!Alive() || Gliding || HandsBusy() || PendingBlow || SwingPhase()>=0 || SwapAt>=0)return false;
        if(const auto* S=FindWeapon(Item.Kind,Item.Cargo.Variant))
            return S->Tier<MaxTier || (AmmoRoom(Item.Kind,false)>0 && (!Item.Cargo.Recovered() || Item.Cargo.Rounds()>0));
        return FreeKey()!=INDEX_NONE || (Gear.IsValidIndex(Gun) && Gear[Gun].Equipped);
    }
    // AI keeps its current model to avoid trading the same loot forever.
    if(Bot && DifferentModel(Item))return false;
    if(Bot && Gear.IsValidIndex(Item.Kind) && !Gear[Item.Kind].Equipped && FreeKey()==INDEX_NONE)return false;
    if(!Usable(Item.Kind))return false;
    if(Item.Kind==Ammo)
    {
        if(Item.Cargo.AmmoFor>=0)return SharedRounds(Item)>0;
        for(const auto& S:Gear)if((!Bot || S.Equipped) && BoxRounds(Item,S.Type,false)>0)return true;
        return false;
    }
    if(!Item.Cargo.Recovered() || !Gear.IsValidIndex(Item.Kind))return true;
    const auto& Bag=Gear[Item.Kind];
    // An empty gun still grants a weapon or a rarity upgrade, but it
    // cannot replenish a Legendary gun.
    return !Bag.Equipped || Bag.Tier<MaxTier || Item.Cargo.Rounds()>0;
}

ANightSupply* ANightFighter::ClosestSupply(float Range,bool IncludeUse,ANightSupply* Requested) const
{
    // The client names its pick. Test the exact parcel against the
    // authoritative world, independent of the server's camera or ordering.
    if(Requested)
    {
        if(!IsValid(Requested) || Requested->GetWorld()!=GetWorld() ||
            (!CanTake(*Requested) && !(IncludeUse && !Requested->InFlight() && CanUseNow(Requested->Kind))))return nullptr;
        return CanReachSupply(*Requested,Range)?Requested:nullptr;
    }
    // Symmetric chest drops can differ by millimetres after replication.
    // Form one band around the actual nearest reachable parcel, then use
    // replicated fields to break ties independently of actor iteration order.
    constexpr double Tie=2.;
    // Only the local player has the displayed camera, including collision
    // easing and the vertical FOV. The server validates the named actor.
    const bool Framing=IncludeUse && Pilot && Pilot->IsLocalController() && Pilot->GetViewTarget()==this;
    FVector Eye,Axis;
    if(Framing)
    {
        FRotator Look;
        Pilot->GetPlayerViewPoint(Eye,Look);
        Axis=Look.Vector();
    }
    struct FChoice {ANightSupply* Item;double Distance;};
    TArray<FChoice,TInlineAllocator<4>> Choices;
    double Nearest=Range;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NearbyLoot),false,this);
    for(TActorIterator<ANightSupply> It(GetWorld());It;++It)
    {
        if(!IsValid(*It))continue;
        const FVector To=It->GetActorLocation()+FVector(0,0,50);
        const double Sq=FVector::DistSquared(GetActorLocation(),To);
        if(Sq>=FMath::Square(double(Range)) || (!Framing && Sq>FMath::Square(Nearest+Tie)) ||
           (!CanTake(**It) && !(IncludeUse && !It->InFlight() && CanUseNow(It->Kind))) ||
           GetWorld()->LineTraceTestByChannel(GetActorLocation(),To,ECC_Visibility,Params))continue;
        double Distance=FMath::Sqrt(Sq);
        if(Framing)
        {
            // Angular distance from the live crosshair, independent of
            // screen resolution. Keep foot pickup when looking elsewhere.
            const FVector Delta=To-Eye;
            const double Depth=Delta|Axis;
            const double Miss=Depth>1.?(Delta-Axis*Depth).Size()/Depth:MAX_dbl;
            if(Miss<.38 && !GetWorld()->LineTraceTestByChannel(Eye,To,ECC_Visibility,Params))
            {
                const double Intent=1.-FMath::SmoothStep(.15,.38,Miss);
                const double Bias=It->Kind==Ammo?10.:Gear.IsValidIndex(It->Kind)?-4.:0.;
                const double Sticky=FocusedLoot.Get()==*It?7.:0.;
                Distance=FMath::Lerp(Distance,470.*Miss+.065*Distance+Bias-Sticky,Intent);
            }
        }
        Nearest=FMath::Min(Nearest,Distance);
        Choices.Add(FChoice{*It,Distance});
    }
    auto First=[](const ANightSupply& A,const ANightSupply& B)
    {
        if(A.Kind!=B.Kind)return A.Kind<B.Kind;
        if(A.Cargo.Tier!=B.Cargo.Tier)return A.Cargo.Tier>B.Cargo.Tier;
        if(A.Cargo.Variant!=B.Cargo.Variant)return A.Cargo.Variant<B.Cargo.Variant;
        const FVector P=A.GetActorLocation(),Q=B.GetActorLocation();
        if(P.X!=Q.X)return P.X<Q.X;
        if(P.Y!=Q.Y)return P.Y<Q.Y;
        return P.Z<Q.Z;
    };
    ANightSupply* Best=nullptr;
    for(const auto& Choice:Choices)
        if(Choice.Distance<=Nearest+Tie && (!Best || First(*Choice.Item,*Best)))Best=Choice.Item;
    if(Framing)FocusedLoot=Best;
    return Best;
}
bool ANightFighter::CanReachSupply(const ANightSupply& Item,float Range) const
{
    const FVector Target=Item.GetActorLocation()+FVector(0,0,50);
    if(FVector::DistSquared(GetActorLocation(),Target)>FMath::Square(Range))return false;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(TakeLoot),false,this);
    return !GetWorld()->LineTraceTestByChannel(GetActorLocation(),Target,ECC_Visibility,Params);
}

void ANightFighter::SweepPickups()
{
    // Only the server scans. Use the small list of loose drops (never all
    // actors), one pass per human every 60 ms. Gather compatible refills
    // together so a sprint through overlapping piles doesn't miss one.
    const float T=Now();
    if(T<NextSweep || !Alive() || HandsBusy() || Gliding || Staged || Bot)return;
    NextSweep=T+.06f;
    const auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Host || !Host->Match || !Host->Match->OnIsland() || Host->Match->Phase==ENightPhase::Results)return;
    TArray<ANightSupply*,TInlineAllocator<8>> Refills;
    const double RadiusSq=FMath::Square(double(AutoRadius));

    for(ANightSupply* Loot : Host->Items)
    {
        if(!IsValid(Loot))continue;
        const double D=FVector::DistSquared(GetActorLocation(),Loot->GetActorLocation()+FVector(0,0,50));
        if(Loot->SharedBy.Get()==this)
        {
            const double Clear=FMath::Max(double(CollectRadius),double(AutoRadius)+25.);
            if(T<Loot->SharedUntil || D<FMath::Square(Clear))continue;
            Loot->SharedBy.Reset();
        }
        if(Loot->Kind==Ammo && D<RadiusSq && CanTake(*Loot) && CanReachSupply(*Loot,AutoRadius))
            Refills.Add(Loot);
    }
    // Recompute the soft limit after each overlapping pile.
    for(auto* Loot:Refills)Collect(Loot,false,true);
}

void ANightFighter::RequestTrade(ANightSupply* Item,bool Confirm)
{
    if(!HasAuthority() || Bot)return;
    if(!IsValid(Item))
    {
        TradeItem.Reset();
        TradeConfirmed=false;
        return;
    }
    if(Confirm)
    {
        if(TradeItem.Get()==Item)TradeConfirmed=true;
        return;
    }
    TradeItem.Reset();
    TradeConfirmed=false;
    if(!NeedsHold(*Item) || !CanTake(*Item) || !CanReachSupply(*Item,CollectRadius))return;
    TradeTarget=FindWeapon(Item->Kind,Item->Cargo.Variant)?INDEX_NONE:Gun+Gear[Gun].Variant*Ammo;
    TradeItem=Item;
    TradeStart=Now();
}

void ANightFighter::UpdateTrade()
{
    if(auto* Item=TradeItem.Get())
    {
        // Bind a hold to the visible actor. A different item sliding under the
        // player, an intervening wall, leaving range or a lost client cancels it.
        const float Age=Now()-TradeStart;
        if(Age>3.f || !CanTake(*Item) || !NeedsHold(*Item) ||
           (TradeTarget!=INDEX_NONE && (Gun+Gear[Gun].Variant*Ammo!=TradeTarget || FindWeapon(Item->Kind,Item->Cargo.Variant))) ||
           (TradeTarget==INDEX_NONE && !FindWeapon(Item->Kind,Item->Cargo.Variant)) || !CanReachSupply(*Item,CollectRadius+6.f))
        {
            TradeItem.Reset();
            return;
        }
        if(!TradeConfirmed || Age<TradeSeconds || Now()<NextAction)return;
        TradeItem.Reset();
        TradeConfirmed=false;
        Collect(Item,true);
    }
}

// A fruit keeps its species and an individual receipt even when two
// identical fruits change places. A delayed use cannot consume a replacement.
void ANightFighter::PackFruit(int Kind)
{
    if(++FruitSerial>=FNightFruit::BounceFlag/FNightFruit::Varieties)FruitSerial=1;
    FruitBag.Add(FruitSerial*FNightFruit::Varieties+
        (Kind==FNightFruit::BounceKind?FNightFruit::BounceFlag:Kind-FNightFruit::FirstKind));
    SyncStacks();
}

bool ANightFighter::CanHandleInventory() const
{
    return HasAuthority() && Armed() && !Staged && !HandsBusy() && !PendingBlow && SwingPhase()<0 &&
        SwapAt<0.f && HealAt<0.f && Now()>=NextAction;
}

void ANightFighter::EatFruit(int32 Token,const FRotator* Aim)
{
    if(!CanHandleInventory() || !FruitBag.Contains(Token))return;
    const auto Fruit=FNightFruit::FromToken(Token);
    if(Fruit.Bounce)
    {
        if(!ANightBounce::Toss(*this,Aim,Fruit.Kind()))return;
    }
    else if(!Fruit.Restore(*this))return;
    FruitBag.RemoveSingle(Token);
    SyncStacks();
    NextAction=Now()+.28f;
    ForceNetUpdate();
}

int ANightFighter::DropToken(int Row) const
{
    const int Stack=StackAt(Row);
    if(Stack==INDEX_NONE)return 0;
    if(IsShell(Stack))return -Ammo-1;
    return Stack<HealthStack?-Row-1:FruitToken(Stack,0);
}

void ANightFighter::DropSupply(int32 Token)
{
    if(!CanHandleInventory())return;
    const bool Shell=Token==-Ammo-1;
    const int Row=Token<0 && Token>=-Ammo?-Token-1:INDEX_NONE;
    if(Shell)
    {
        if(Shells<=0)return;
    }
    else if(Token<0)
    {
        if(Row==INDEX_NONE || DropToken(Row)!=Token)return;
    }
    else if(!FruitBag.Contains(Token))return;
    const int Kind=Shell?Armor:Token<0?Tonic:FNightFruit::FromToken(Token).Kind();
    if(!PlaceDrop(Kind,nullptr))return;
    if(Shell)--Shells;
    else if(Token<0)--Tonics;
    else FruitBag.RemoveSingle(Token);
    SyncStacks();
    if(Pilot)Pilot->ClientPickup(TEXT("Dropped ")+ItemName(Kind),false);
    ForceNetUpdate();
}

bool ANightFighter::PlaceDrop(int Kind,const FNightSlot* Payload)
{
    auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Host || !Host->Match || Host->Match->Phase!=ENightPhase::Battle)return false;

    // Place a reachable parcel on this floor. Back up to the feet when
    // facing a wall. Never spend ammo or unequip on a failed placement.
    const FVector Here=GetActorLocation(),Up=FVector::UpVector;
    const FVector Forward=FRotator(0.,GetBaseAimRotation().Yaw,0.).Vector();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NightShare),false,this);
    const FCollisionObjectQueryParams Ground(ECC_WorldStatic);
    ANightSupply* Loot=nullptr;
    // On a broad rig the shoulder can be farther from the centre line
    // than the original toss. Leave room to turn the reticle onto it.
    const auto Down=FNightView::Plan(Body?Body->Rig.Get():nullptr,-60.,0.f,CrouchAlpha);
    const double Lead=FMath::Clamp(Down.Offset+40.,156.,207.);
    for(const double Offset:{Lead,116.,65.,0.})
    {
        const FVector Above=Here+Forward*Offset;
        FHitResult Floor;
        if(!GetWorld()->LineTraceSingleByObjectType(Floor,Above,Above-Up*186.,Ground,Query) ||
            !Floor.IsValidBlockingHit() || Floor.ImpactNormal.Z<.55)continue;
        if(GetWorld()->SweepTestByChannel(Here,Floor.ImpactPoint+Up*44.,FQuat::Identity,
            ECC_Visibility,FCollisionShape::MakeSphere(18.f),Query))continue;
        Loot=Host->Supply(Host->SpreadLoot(Floor.ImpactPoint,Here,Query),Kind,Payload);
        break;
    }
    if(!Loot)
    {
        if(Pilot)Pilot->ClientPickup(TEXT("No room to drop here"),false);
        return false;
    }
    NextAction=Now()+.28f;
    TradeItem.Reset();
    TradeConfirmed=false;
    Loot->SharedBy=this;
    Loot->SharedUntil=Now()+.85f;
    Loot->TossFrom(Here-Up*12.,100.f);
    Loot->ForceNetUpdate();
    return true;
}

// The hotkeys can only drop the gun in hand. An inventory request can
// target another slot, but both requests still identify its exact model.
void ANightFighter::DropHeld(int Selection,bool AmmoOnly,bool Inventory)
{
    if(!CanHandleInventory() || Selection<0 || Selection>=Ammo*Variants)return;
    const int Kind=Selection%Ammo;
    if(!Gear.IsValidIndex(Kind) || (!Inventory && (UsingTool() || Kind!=Gun)))return;
    auto& Slot=Gear[Kind];
    const auto* Chosen=FindWeapon(Kind,Selection/Ammo);
    if(!Chosen && !(Inventory && AmmoOnly && !Slot.Equipped && Selection==Kind))return;
    if(!Inventory && Chosen!=&Slot)return;
    const bool Active=Chosen==&Slot && Gun==Kind;
    FNightSlot Drop=Chosen?*Chosen:Slot;
    const auto Stats=Profile(Drop);
    const int Count=FMath::Min<int>(Stats.Magazine,Slot.Spare);
    if(AmmoOnly && Count<=0)
    {
        if(Pilot)Pilot->ClientPickup(TEXT("No spare ammo"),false);
        return;
    }
    if(OtherModels.ContainsByPredicate([&](const FNightSlot& S){return S.Type==Kind;}))Drop.Spare=0;
    if(AmmoOnly)Drop.Spare=Count;
    if(!PlaceDrop(AmmoOnly?Ammo:Kind,&Drop))return;
    if(AmmoOnly)
    {
        Slot.Spare-=Count;
        if(Pilot)Pilot->ClientPickup(FString::Printf(TEXT("Dropped %d %s ammo"),Count,Stats.Class),false);
    }
    else
    {
        RemoveWeapon(Kind,Selection/Ammo);
        if(Active && !HoldingSupply())
        {
            const bool KeepHammer=Mallet;
            Holding=BufferedPress=IsAiming=false;
            ReloadAt=-20.f;
            Mallet=true;
            for(int I=1;I<=Ammo;++I)
            {
                const int Next=(Drop.Key()+I)%Ammo;
                const auto* W=AtKey(Next);
                if(!W)continue;
                if(KeepHammer)Gun=W->Type;
                else CycleKey(Next);
                break;
            }
        }
        if(Pilot)Pilot->ClientPickup(FString::Printf(TEXT("Dropped %s · %s"),Stats.Name,Stats.Role),false);
    }
    ForceNetUpdate();
}

int ANightFighter::SharedRounds(const ANightSupply& Item) const
{
    const int Kind=Item.Cargo.AmmoFor;
    if(Item.Kind!=NightRules::Ammo || !Gear.IsValidIndex(Kind) || (Bot && !Gear[Kind].Equipped))return 0;
    return FMath::Clamp<int>(Item.Cargo.Reserve,0,AmmoRoom(Kind,false));
}

bool ANightFighter::CanUseNow(int Kind) const
{
    if(!Armed() || Staged || HandsBusy() || HealAt>=0)return false;
    if(Kind==Tonic)return Health<100;
    if(Kind==Armor)return Shield<100;
    if(!FNightFruit::IsFruit(Kind))return false;
    const auto Fruit=FNightFruit::FromKind(Kind);
    return Fruit.Bounce || (Fruit.Blue?Shield:Health)<100;
}

void ANightFighter::RestoreShell()
{
    const int Gain=FMath::Min(ShellGain,100-Shield);
    Shield+=Gain;
    if(Pilot)Pilot->ClientPickup(FString::Printf(TEXT("+%d shield"),Gain),false);
}

void ANightFighter::UseNow(ANightSupply* Item)
{
    if(!CanHandleInventory() || !IsValid(Item) || Item->InFlight() || !CanUseNow(Item->Kind) ||
       !CanReachSupply(*Item,CollectRadius))return;
    if(Item->Kind==Tonic)
    {
        // Start the usual drink even with a full bag. The bottle stays on
        // the ground until completion, so cancelling costs no carried dose.
        Heal(Item);
        return;
    }
    if(Item->Kind==Armor)RestoreShell();
    else if(Item->Kind==FNightFruit::BounceKind)
    {
        if(!ANightBounce::Toss(*this,nullptr,Item->Kind))return;
    }
    else if(!FNightFruit::FromKind(Item->Kind).Restore(*this))return;
    NextAction=Now()+.28f;
    FinishPickup(Item,FString());
}

void ANightFighter::Pickup(ANightSupply* Item)
{
    Collect(Item,false);
}

void ANightFighter::Collect(ANightSupply* Item,bool Trade,bool Automatic)
{
    if(!HasAuthority() || !IsValid(Item) || !CanTake(*Item))return;
    // Stowing a supply is not an activation. Let E, selection and click
    // arrive in one frame without eating the click. Actual uses still
    // obey NextAction, as do gun pickups and bots applying a loose shell.
    const bool TakesAction=Gear.IsValidIndex(Item->Kind) || (Bot && Item->Kind==Armor);
    if(TakesAction && Now()<NextAction)return;
    if(Trade!=NeedsHold(*Item) || !CanReachSupply(*Item,CollectRadius+15.f))return;
    // Class is not a slot, even for bots. A carried bottle can already occupy that key.
    int Key=FreeKey();
    const bool Replace=Trade && !FindWeapon(Item->Kind,Item->Cargo.Variant);
    if(Replace)
    {
        auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
        if(!Host || !Host->Match || Host->Match->Phase==ENightPhase::Results)return;
        FNightSlot Previous=Gear[Gun];
        Key=Previous.Key();
        if(OtherModels.ContainsByPredicate([&](const FNightSlot& S){return S.Type==Gun;}))Previous.Spare=0;
        auto* Out=Host->Supply(Item->GetActorLocation()-FVector(0,0,3),Gun,&Previous);
        if(!Out)return;
        Out->TossFrom(GetActorLocation()-FVector(0,0,33),92.f);
        RemoveWeapon(Gun,Previous.Variant);
        Holding=BufferedPress=IsAiming=false;
        ReloadAt=HealAt=-20.f;
        Mallet=true;
    }
    if(TakesAction)NextAction=Now()+.17f;
#if !UE_BUILD_SHIPPING
    if(Bot && Now()<TakeUntil)++RoomItems;
#endif
    const int K=Item->Kind;
    bool Announced=false;
    FString Notice=TEXT("+  ")+ItemName(K,Item->Cargo.Variant);
    if(K==Tonic){Tonics++;SyncStacks();}
    else if(FNightFruit::IsFruit(K))PackFruit(K);
    else if(K==Armor)
    {
        if(Bot)RestoreShell();
        else {++Shells;SyncStacks();}
    }
    else if(K==Ammo && Item->Cargo.AmmoFor>=0)
    {
        const int Count=FMath::Min(SharedRounds(*Item),AmmoRoom(Item->Cargo.AmmoFor,Automatic));
        if(Count<=0)return;
        auto& Bag=Gear[Item->Cargo.AmmoFor];
        Bag.Spare+=Count;
        Item->Cargo.Reserve-=Count;
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightAuditLoot")))
            UE_LOG(LogTemp,Display,TEXT("Ammo collected %s %d %d %d"),*Item->GetName(),int(Item->Cargo.AmmoFor),
                   Count,int(Item->Cargo.Reserve));
#endif
        Notice=FString::Printf(TEXT("+%d %s ammo"),Count,NightRules::Gun(Bag.Type,Bag.Variant).Class);
        if(Item->Cargo.Reserve>0)
        {
            if(Pilot)Pilot->ClientPickup(Notice,false);
            ForceNetUpdate();
            Item->ForceNetUpdate();
            return;
        }
    }
    else if(K==Ammo)
    {
        auto& Left=Item->Cargo.Remaining;
        if(Left.IsEmpty())for(int I=0;I<Ammo;++I)Left.Add(NightRules::Gun(I).Supply);
        int Taken=0;
        for(auto& S:Gear)
        {
            if(Bot && !S.Equipped)continue;
            const int Count=BoxRounds(*Item,S.Type,Automatic);
            S.Spare+=Count;
            Left[S.Type]-=Count;
            Taken+=Count;
        }
        if(!Taken)return;
        if(Left.ContainsByPredicate([](int N){return N>0;}))
        {
            if(Pilot)Pilot->ClientPickup(Notice,false);
            ForceNetUpdate();
            Item->ForceNetUpdate();
            return;
        }
    }
    else
    {
        auto& Bag=Gear[K];
        auto* Existing=const_cast<FNightSlot*>(FindWeapon(K,Item->Cargo.Variant));
        const bool New=!Existing;
        auto& Slot=Existing?*Existing:Bag.Equipped?OtherModels.AddDefaulted_GetRef():Bag;
        const int Tier=Slot.AfterPickup(Item->Cargo.Tier,Item->Cargo.Variant);
        const auto Stats=RankedGun(K,Tier,Item->Cargo.Variant);
        const int PreviousTier=New?0:Slot.Tier;
        const bool Salvaged=Item->Cargo.Recovered();
        int Rounds=Salvaged?(New?Item->Cargo.Reserve:Item->Cargo.Rounds()):Stats.Supply;
        if(New)
        {
            const bool FirstWeapon=!Gear.IsValidIndex(Gun) || !Gear[Gun].Equipped;
#if !UE_BUILD_SHIPPING
            if(Bot && FirstWeapon && FParse::Param(FCommandLine::Get(),TEXT("NightLandingTrace")))
                UE_LOG(LogTemp,Display,TEXT("Night first weapon %s %.3f %d %d"),*User,Now(),K,RoomOpens);
#endif
            Slot.Type=K;
            Slot.Position=Key;
            Slot.Equipped=true;
            Slot.Variant=Item->Cargo.Variant;
            Slot.Signature=Item->Cargo.Signature;
            Slot.Loaded=Salvaged?Item->Cargo.Loaded:Stats.Magazine;
            if(FirstWeapon)Gun=K;
            if(Replace)Notice=TEXT("Swapped to ")+ItemName(K,Slot.Variant);
        }
        else if(Slot.Tier<MaxTier)
        {
            // Only the new magazine space may be filled by a duplicate.
            // A depleted player drop cannot mint ammunition or skip a reload.
            const int Added=Stats.Magazine-RankedGun(K,PreviousTier,Slot.Variant).Magazine;
            const int Fill=FMath::Clamp(Rounds,0,Added);
            Slot.Loaded+=Fill;
            Rounds-=Fill;
        }
        else Notice=FString::Printf(TEXT("+  %s ammo · %s"),Stats.Name,Stats.Role);
        Slot.Tier=uint8(Tier);
        Bag.Spare+=FMath::Min(Rounds,AmmoRoom(K,false));
        if(New)
        {
            if(!Bot)CycleKey(Key);
            else if(Mallet || Gun==Pistol || Gun==Sniper)Cycle(K);
        }
        if(Pilot && Tier>PreviousTier)
        {
            Pilot->ClientUpgrade(uint8(K),Item->Cargo.Variant,uint8(PreviousTier),uint8(Tier),New);
            Announced=true;
        }
    }
    FinishPickup(Item,Announced?FString():Notice);
}

void ANightFighter::FinishPickup(ANightSupply* Item,const FString& Notice)
{
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightAuditLoot")))
    {
        const int K=Item->Kind;
        int Expected=OtherModels.Num();
        for(int I=0;I<StackCount;++I)if(StackSize(I))++Expected;
        for(const auto& Weapon:Gear)if(Weapon.Equipped)++Expected;
        int Occupied=0;
        for(int Row=0;Row<Ammo;++Row)if(AtKey(Row) || SupplyAt(Row))++Occupied;
        if(Expected!=Occupied)
            UE_LOG(LogTemp,Error,TEXT("Inventory slot discrepancy %d items in %d rows"),Expected,Occupied);
        UE_LOG(LogTemp,Display,TEXT("Loot collected %s %d %d %d %d %d"),*Item->GetName(),K,
            int(Item->Cargo.Tier),int(Item->Cargo.Loaded),int(Item->Cargo.Reserve),int(Item->InFlight()));
    }
#endif
    if(Pilot && !Notice.IsEmpty())Pilot->ClientPickup(Notice,false);
    if(auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())Mode->Items.RemoveSingleSwap(Item);
    Item->Destroy();
    ForceNetUpdate();
}
void ANightFighter::Hurt(float Amount,ANightFighter* Source,int Reason,FVector Point,FVector Normal,bool Critical,int ShotModel)
{
    if(!HasAuthority() || !Alive() || !Armed() || Source==this || Arriving || Amount<=0)return;
    if(const auto* State=GetWorld()->GetGameState<ANightState>();State &&
        (State->Practice || (Source && SameSide(*Source,*State))))return;
    if(Guardian==3 && Source && !Critical &&
        FVector::DotProduct(GetActorForwardVector(),Source->GetActorLocation()-GetActorLocation())>0.)Amount*=.45f;
    int Gone=FMath::Max(1,FMath::RoundToInt(Amount));
    // Only weapon damage can be absorbed by shields.
    int Buff=Source?FMath::Min(Shield,Gone):0;
    const int Loss=FMath::Min(Health,Gone-Buff);
    Shield-=Buff;
    Health-=Loss;
#if !UE_BUILD_SHIPPING
    if(Guardian>=6 && Source && Source->RelayOrder.IsValid())
        UE_LOG(LogTemp,Display,TEXT("Relay hit %d unit=%d damage=%d"),Guardian,int(Source->BotSquad),Loss+Buff);
#endif
    Performance.Taken+=Loss+Buff;
    if(Source)Source->Performance.Damage+=Loss+Buff;
    HitAt=Now();
    Recharge.Pause();
    if(Source && RescueTicket)StopRevive();
    const bool Broken=Buff>0 && Shield==0;
    const FNightWound Previous=Wound;
    if(Normal.IsNearlyZero())
    {
        Point=Body->CenterMass();
        Normal=Source?(Source->GetActorLocation()-Point).GetSafeNormal():FVector::UpVector;
    }
    Wound.Offset=GetActorTransform().InverseTransformPositionNoScale(Point);
    Wound.Normal=GetActorTransform().InverseTransformVectorNoScale(Normal.GetSafeNormal());
    Wound.Blocked+=Buff;
    Wound.Lost+=Loss;
    if(Broken)++Wound.Breaks;
    Wound.Direct=Source!=nullptr;
    Wound.Shot=Source && Loss>0 && Reason>=0 && Reason<NightRules::Ammo;
    OnRep_Wound(Previous);
    if(Source)
    {
        HealAt=-20;
        Threat=Source;
        PlanIn=0;
    }
    const bool Knock=Health<=0 && TryDown(Source,Reason);
    if(Knock)KnockModel=ShotModel;
    if(Knock && Source)++Source->Performance.Knockdowns;
    if(Source)Source->WeaponLog.Hurt(Reason,ShotModel,Loss+Buff,Knock);
    if(Source && Source->Pilot)Source->Pilot->ClientHit(this,uint8(Buff),uint8(Loss),Critical,Health<=0,Broken,Knock);
    if(Pilot)Pilot->ClientHurt(Source?Source->GetActorLocation():GetActorLocation(),Buff+Loss);
    ForceNetUpdate();
    if(Health<=0)
    {
        if(Guardian!=0){Finish(2,Source?Source->Alias:FString());return;}
        if(auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())Mode->Death(this,Source,Reason,ShotModel);
    }
}
float ANightFighter::FallSeconds() const
{
    return EndDrop>0?FMath::Clamp(FMath::Sqrt(2.f*EndDrop/1284.f),.115f,1.97f):0.f;
}
float ANightFighter::FallShift(float Age) const
{
    if(EndDrop<=0)return 0;
    const float Progress=FMath::Clamp(Age/FallSeconds(),0.f,1.f);
    return EndDrop*Progress*Progress;
}
void ANightFighter::Finish(int Rank,const FString& Who)
{
    if(Place>0)return;
    if(RescueTicket)StopRevive();
    StopRescuers();
    // Leaving a seat and disabling movement both clear velocity. Preserve
    // the last impulse for the particles, including on remote clients.
    if(Rank>1)
    {
        const FVector Travel=IsValid(Ride)?Ride->GetActorForwardVector()*Ride->Speed():GetVelocity();
        EndVelocity=Travel.GetClampedToMaxSize(510.);
    }
    if(IsValid(Ride))Ride->LeaveRider(*this,true);
    if(Zipline())EndCable();
    if(Downed)
    {
        Downed=false;
        if(Rank==1)Health=ReviveHealth;
        KnockSource.Reset();
    }
    Winner=Rank==1;
    Place=Rank;
    DefeatedBy=Who;
    EndAt=Now();
    // Finish can arrive at the apex of a jump, after the wall takes the
    // last opponent. Keep the final replicated pawn position intact and
    // complete the landing visually, on the same clock for every viewer.
    if(Winner && (Gliding || GetCharacterMovement()->IsFalling()))
    {
        FHitResult Floor;
        const FVector Start=GetMesh()->GetComponentLocation();
        const FCollisionObjectQueryParams Surface(ECC_WorldStatic);
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(FinishGround),false,this);
        if(GetWorld()->LineTraceSingleByObjectType(Floor,Start+FVector(0,0,14),Start-FVector(0,0,8192),Surface,Query)
                && !Floor.bStartPenetrating && Floor.ImpactNormal.Z>.54)
        {
            const double Height=Start.Z-Floor.ImpactPoint.Z;
            if(Height>3.)EndDrop=float(Height);
        }
    }
    IsAiming=Sprinting=Walking=false;
    Release();
    HealAt=SwapAt=ReloadAt=-20;
    Gliding=false;
    if(!Winner)Health=0;
    GetCharacterMovement()->DisableMovement();
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ForceNetUpdate();
}

FVector ANightFighter::AimOrigin() const
{
    return GetActorLocation()+FVector(0,0,(bIsCrouched?96.f:136.f)-GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}
FRotator ANightFighter::Sight() const
{
    if(Passenger() && !(Bot && HasAuthority()) && !IsLocallyControlled())
        return FRotator(Pitch,FRotator::DecompressAxisFromShort(SeatHeading),0.);
    FRotator R=Bot && HasAuthority()?BotLook:(Controller?Controller->GetControlRotation():FRotator(Pitch,GetActorRotation().Yaw,0));
#if !UE_BUILD_SHIPPING
    if(!Controller && !Bot && IsValid(Ride))
    {
        static const float ReviewOrbit=[](){
            float Offset=0.f;
            if(FParse::Param(FCommandLine::Get(),TEXT("NightAscent")))
                FParse::Value(FCommandLine::Get(),TEXT("NightDriveYaw="),Offset);
            return Offset;
        }();
        R.Yaw+=ReviewOrbit;
    }
#endif
    R.Roll=0;
    R.Pitch=FMath::Clamp(FRotator::NormalizeAxis(R.Pitch),-82.,72.);
    return R;
}
bool ANightFighter::HasGlass() const
{
    return !Bot && !Winner && !OnPodium && !Gliding && Standing() && SwapAt<0 && !UsingTool() &&
        Gear.IsValidIndex(Gun) && (Gun==NightRules::Sniper || WeaponStats().Optic);
}

double ANightFighter::BarrelReach() const
{
    // Grip-to-tip distance comes from the weapon asset. Use a fixed eye
    // relief so changing skin or disabling rendering cannot move a shot.
    const auto* Kit=GetWorld()->GetSubsystem<UWardrobe>();
    return 17.+FMath::Clamp(Kit?Kit->Muzzle(Gun).X:35.,12.,105.);
}

FVector ANightFighter::GlassEye() const
{
    const FVector Anchor=AimOrigin();
    if(!Passenger())return Anchor;
    const double Side=(Ride->Place(this)&1)?1.:-1.;
    const FVector Perch=GetActorLocation()+GetActorRightVector()*(Side*31.)+FVector(0,0,105.);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NightSightSeat),false,this);
    Q.AddIgnoredActor(Ride);
    FHitResult Hit;
    if(GetWorld()->SweepSingleByChannel(Hit,Anchor,Perch,FQuat::Identity,ECC_Visibility,
        FCollisionShape::MakeSphere(6.f),Q))return Hit.bStartPenetrating?Anchor:Hit.Location;
    return Perch;
}

FVector ANightFighter::CameraPoint(FRotator R,float Ads) const
{
    const FVector Boom=ShoulderCamera(R,Ads);
    if(Ads<=0.f || !HasGlass())return Boom;
    const FVector Eye=GlassEye();
    const double Weight=NightHandling::Align(Ads);
    if(Weight<=0.)return Boom;
    if(Weight>=1.)return Eye;
    const FVector PullEye=FMath::Lerp(Boom,Eye,Weight);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NightSightPull),false,this);
    if(Ride)Q.AddIgnoredActor(Ride);
    FHitResult Hit;
    if(GetWorld()->SweepSingleByChannel(Hit,Eye,PullEye,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(8.f),Q))
        return Hit.bStartPenetrating?Eye:Hit.Location;
    return PullEye;
}

FVector ANightFighter::ShoulderCamera(FRotator R,float Ads) const
{
    if(Passenger())
    {
        // Orbit beyond the outside shoulder, including while firing back
        // over the trunk. Use this same unobstructed pivot for convergence.
        const int Seat=Ride->Place(this);
        const double Side=Seat&1?1.:-1.;
        const FVector Perch=GetActorLocation()+GetActorRightVector()*(Side*31.)+FVector(0,0,105.);
        const FVector Target=Perch+R.RotateVector(FVector(-FMath::Lerp(300.,164.,Ads),76.*Side,17.));
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NightWindow),false,this);
        Q.AddIgnoredActor(Ride);
        FHitResult Near;
        if(GetWorld()->SweepSingleByChannel(Near,Perch,Target,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(11.),Q))
            return Near.Location;
        return Target;
    }
    FNightView Plan=FNightView::Plan(Body?Body->Rig.Get():nullptr,R.Pitch,Ads,CrouchAlpha,Gliding);
    if(CableView>0.f && !Gliding)
    {
        // Widen across the shoulder to see the player and the line
        // together. Never steer the view or interfere with aiming on exit.
        const double Amount=FMath::SmoothStep(0.f,1.f,CableView)*(1.f-Ads);
        Plan.Arm+=Amount*94.;
        Plan.Offset+=Amount*54.;
        Plan.Raise+=Amount*18.;
    }
    const FVector Bare=NightBoom::Position(*this,R,Plan,{},Ads);
    const FVector ViewGoal=NightBoom::KeepFrame(*this,R,Plan,Bare,Ads);
    // Trial shots and AI convergence must never advance the player's camera.
    if(Gliding || IsValid(Ride) || Winner || !Alive() || !Body || !Body->Rig ||
        !FMath::IsNearlyEqual(Ads,LocalZoom,.005f) ||
        !Sight().Equals(R,.05))return ViewGoal;
    const double Time=GetWorld()->GetTimeSeconds();
    const FVector Top=GetMesh()->GetComponentLocation()+FVector(0,0,Plan.Height);
    if(Lens.Now!=Time)
    {
        Lens.Dt=Time-Lens.Now;
        Lens.Previous=Lens.Latest;
        Lens.Start=Lens.Shown;
        Lens.StartAim=Lens.Aim;
        Lens.StartYaw=Lens.Yaw;
        Lens.Base=Lens.Pivot;
        Lens.Now=Time;
    }
    // Store in view space. Mouse input, jumping and moving across the
    // ground act immediately. Only changes in the collision correction lag.
    const bool Tracking=Lens.Dt>0. && Lens.Dt<.14 && FVector::DistSquared(Top,Lens.Base)<FMath::Square(180.);
    const FVector Prior=Tracking?Top+R.RotateVector(Lens.Previous):ViewGoal;
    const FVector Solved=NightBoom::Dolly(*this,R,Plan,Prior,ViewGoal,Tracking?Lens.Dt:0.);
    // Keep the collision solver's original history independent of the
    // displayed boom. Repeated sight / pose / render queries in one frame
    // always start from the previous frame's state.
    const FVector Eye=Tracking?NightBoom::EaseContact(*this,R,Plan,Top+R.RotateVector(Lens.Start),
        Solved,Lens.Dt,FMath::Abs(Ads-Lens.StartAim),FMath::FindDeltaAngleDegrees(Lens.StartYaw,R.Yaw)):Solved;
    Lens.Latest=R.UnrotateVector(Solved-Top);
    Lens.Shown=R.UnrotateVector(Eye-Top);
    Lens.Aim=Ads;
    Lens.Yaw=R.Yaw;
    Lens.Pivot=Top;
    return Eye;
}

bool ANightFighter::HidesWearer(FVector Eye,FRotator Look) const
{
    // The scope hides the fighter by design. Keep solving physical
    // clearance behind the overlay so zooming out has a valid starting point.
    if(GlassProgress()>=NightHandling::HideAt)return true;
    return ClipsWearer(Eye,Look);
}

bool ANightFighter::ClipsWearer(FVector Eye,FRotator Look) const
{
    if(Gliding || Winner || !Alive())return false;
    if(IsValid(Ride))
    {
        // The driver has no aim reticle. A steep orbit can look directly
        // through the seated rig, which is fine unless the lens is inside it.
        if(!Body || !Body->Rig)return false;
        const FVector ToSeat=GetActorLocation()-Eye;
        if(ToSeat.SizeSquared()<FMath::Square(42.))return true;
        FNightContact Near;
        Near.Distance=42.;
        return Body->TraceBody(Eye,ToSeat.GetSafeNormal(),Near) && Near.Distance<42.;
    }
    const FVector Offset=Eye-GetActorLocation(),Axis=Look.Vector();
    const double Depth=FMath::Max(0.,-FVector::DotProduct(Axis,Offset));
    const double Side=Offset|FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
    if(!Body || !Body->Rig)return Side<21. || (Depth<75. && Side<48.);
    // Keep the performer in view while the hands are occupied. The
    // reticle may cross the back during a vault, but the player cannot
    // shoot then. Keep the near-plane guard even when not aiming.
    const bool VaultView=PullPose()>=0 || RailView>.02f || (UsingTool() && ReachView>.02f);
    if(VaultView && Depth>66.)
    {
        FNightContact Near;
        Near.Distance=42.;
        return Body->TraceBody(Eye,Axis,Near) && Near.Distance<42.;
    }
    const auto View=FNightView::Plan(Body->Rig.Get(),Look.Pitch,LocalZoom,CrouchAlpha);
    // A wall along the shoulder may leave plenty of boom length, yet put
    // the camera inside the wing. Keep the whole rig for everyone else.
    const FVector Top=GetMesh()->GetComponentLocation()+FVector(0,0,View.Height);
    const double Rise=(Eye-Top)|FRotationMatrix(Look).GetUnitAxis(EAxis::Z);
    // On a narrow stair the camera can be directly over the wearer's
    // crown. A short boom alone is not evidence of an obstructed view.
    const double Clearance=Eye.Z-GetMesh()->GetComponentLocation().Z-Body->Rig->Dimensions.Z-Body->Rig->NaturalLift();
    // The hammer can be carried over either shoulder. Leave the wearer
    // visible when the camera is well behind them and the actual aim ray
    // clears the posed mesh. Keep the near guard over the top of the skull.
    // A centred lens can see over a low mantle while still seeing the
    // wearer below the crosshair. Keep the actual posed-mesh trace below.
    const bool Aligned=Depth>90. && FMath::Abs(Side)<2. && Rise>13. &&
        (Body->Rig->IsOctopus() || Body->Rig->IsHound() || Body->Rig->IsRay());
    const bool Above=Aligned || (Rise>36. && (Depth>66. || Clearance>13.)) ||
        (Mallet && (Rise>21. || Rise+.76*NightBoom::Silhouette(*this,Look)>23.) && Depth>82.);
    // Floating rigs bank through the low opening before the capsule
    // clears the lintel. Require the entire posed mesh to be in front
    // of the lens and below the sightline. Still trace the aim ray.
    const bool Floating=!Above && Mallet && Depth>82. && Body->Rig->IsHover() &&
        Body->BelowLens(Eye,Look);
    // A compressed shoulder by itself doesn't obstruct the view. Use
    // the animated surface for a reticle hit, with a short near guard
    // only when the lens is close enough to clip the face.
    if(!Above && !Floating && Depth<61. && FMath::Abs(Side)<39.)
    {
        FNightContact Guard;
        const double MinRange=FMath::Lerp(24.,15.,double(LocalZoom));
        Guard.Distance=MinRange;
        if(Body->TraceBody(Eye,(Body->CenterMass()-Eye).GetSafeNormal(),Guard) && Guard.Distance<MinRange)return true;
    }
    FNightContact Self;
    Self.Distance=1200.;
    if(Body->TraceBody(Eye,Axis,Self))return true;
    if((!IsAiming && LocalZoom<.05f) || Side>=View.Offset-2. || Body->PropId()<0 || Body->PropId()>=5)return false;
    const auto& Pose=Body->CurrentPose();
    const auto Grip=FTransform(FQuat(Pose.PropRotation),FVector(Pose.Prop),FVector(Pose.PropScale))*Body->GetComponentTransform();
    for(auto P:Body->Rig->Equipment[Body->PropId()])
    {
        const FVector D=Grip.TransformPosition(FVector(P))-Eye;
        const double T=D|Axis;
        if(T>0. && (D-Axis*T).SizeSquared()<FMath::Square(3.5+T*.014))return true;
    }
    return false;
}

void ANightFighter::BroadcastShot_Implementation(int32 Kind,uint8 Tier,uint8 Variant,FVector_NetQuantize Start,FVector_NetQuantize End,FVector_NetQuantizeNormal Normal,int32 Entropy,ENightStrike Contact)
{
    const bool Solid=Contact!=ENightStrike::Air;
    LastShot=Now();
    if(GetNetMode()==NM_DedicatedServer)return;
    if(Body->Rig && Body->PropId()==Kind)
    {
        const FVector Nozzle=Body->Muzzle();
        // If the barrel sticks past cover keep the flash on the near side.
        if(!Solid || ((End-Nozzle)|(End-Start))>0.)Start=Nozzle;
    }
    LastMuzzle=Start;
    GetWorld()->GetSubsystem<UNightSound>()->Shot(this,Kind,Variant,Start,End,Contact,Entropy);
    if(auto* PilotLocal=Cast<ANightPilot>(GetWorld()->GetFirstPlayerController()))
        PilotLocal->ReportShot(this,Kind,Variant);
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
    {
        FX->Launch(Kind,Tier,Variant,Start,(End-Start).GetSafeNormal(),Entropy);
        FX->Impact(End,Normal,Entropy,Contact);
    }
}

float ANightFighter::WearerFov(FVector Eye,FRotator Look,float Wide,float Scene) const
{
    const float Zoom=ScopeProgress();
    if(Zoom<=0.f || Zoom>=NightHandling::HideAt || Gliding || Winner || OnPodium || IsValid(Ride) || !Alive() ||
       !Body)return Scene;
    return Body->ScopeFov(Eye,Look,Scene,Wide,Zoom/NightHandling::ScopeThreshold);
}

// A cosmetic receiver only for the local camera. The authoritative muzzle,
// world weapon and aiming solution never follow its first-person transform.
void ANightFighter::FrameSight(FMinimalViewInfo& View)
{
    const float Zoom=GlassProgress();
    if(Zoom<NightHandling::HideAt || Gun==NightRules::Sniper || !Alive() || Winner || OnPodium)
    {
        if(SightGun)SightGun->SetVisibility(false);
        return;
    }
    if(!SightGun)
    {
        SightGun=NewObject<UProceduralMeshComponent>(this,NAME_None,RF_Transient);
        SightGun->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        SightGun->SetGenerateOverlapEvents(false);
        SightGun->SetCanEverAffectNavigation(false);
        SightGun->SetCastShadow(false);
        SightGun->SetReceivesDecals(false);
        SightGun->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
        SightGun->RegisterComponent();
    }
    const auto& Slot=Gear[Gun];
    const int Key=(Gun*(NightRules::MaxTier+1)+Slot.Tier)*NightRules::Variants+Slot.Variant;
    if(Key!=SightModel)
    {
        GetWorld()->GetSubsystem<UWardrobe>()->DressProp(SightGun,Gun,Slot.Tier,Slot.Variant);
        SightPivot=NightFiligree::MountSight(*SightGun,Gun,Slot.Tier);
        SightModel=Key;
    }
    View.bUseFirstPersonParameters=true;
    View.FirstPersonFOV=74.f;
    View.FirstPersonScale=.91f;
    // The front of the gun must already be on screen when the body
    // disappears. Never show the local receiver and world rig together.
    const double Raise=FMath::SmoothStep(.20,.80,double(Zoom));
    const double Relief=Gun==NightRules::Pistol?22.:Gun==NightRules::SMG?25.:29.;
    // Pivot the draw about the opening, finishing on the same frame as
    // the optical camera. The receiver can kick along the axis only.
    const double Lower=1.-Raise;
    const double Age=double(Now()-Bloom.At);
    const auto* Book=GetGameInstance()->GetSubsystem<UNightBook>();
    const bool Fired=Bloom.Model==Gun*NightRules::Variants+Slot.Variant && Age>=0. && Age<.16;
    const double Slide=Fired && Book && Book->Shake?FMath::Sin(PI*Age/.16)*FMath::Exp(-Age*19.)*
        (Gun==NightRules::Pistol?1.7:Gun==NightRules::SMG?.86:1.43):0.;
    const FVector Aperture(Relief+Lower*4.-Slide,3.6*Lower,-(Relief*.61+3.)*Lower);
    const FQuat Draw=View.Rotation.Quaternion()*FQuat(FVector::ForwardVector,-.21*Lower);
    SightGun->SetWorldLocationAndRotation(View.Location+View.Rotation.RotateVector(Aperture)-Draw.RotateVector(SightPivot),Draw);
    SightGun->SetVisibility(true);
}

void ANightFighter::EndViewTarget(APlayerController* PC)
{
    if(Body && PC && PC->IsLocalController())Body->FrameForScope(false);
    if(SightGun)SightGun->SetVisibility(false);
    Super::EndViewTarget(PC);
}

void ANightFighter::CalcCamera(float Dt,FMinimalViewInfo& View)
{
    const auto W=WeaponStats();
    const float Age=Now()-LastShot;
    FRotator Face=Sight();
    // Keep one grade for the whole shot. Entering a seat changes the
    // framing, never the scene exposure, colour or motion blur.
    View.PostProcessBlendWeight=1.f;
    auto& FX=View.PostProcessSettings;
    FX.bOverride_AutoExposureBias=FX.bOverride_MotionBlurAmount=FX.bOverride_BloomIntensity=true;
    FX.AutoExposureBias=-.65;
    FX.MotionBlurAmount=0;
    FX.BloomIntensity=.28f;
    FX.bOverride_ColorContrast=FX.bOverride_ColorSaturation=FX.bOverride_VignetteIntensity=true;
    FX.ColorContrast=FVector4(1,1,1,1.045);
    FX.ColorSaturation=FVector4(1.03,1,1.02,1.1);
    FX.VignetteIntensity=.28f+(IsValid(Ride)?0.f:LocalZoom*.21f);
    // Anchor to the player, so swinging the camera or zooming across a
    // boundary cannot change the grade. Keep the victory replay independent.
    View.bUseFirstPersonParameters=false;
    if(const auto* State=GetWorld()->GetGameState<ANightState>();State && State->ReplayAge()>=0.f)
    {
        if(Body)Body->FrameForScope(false);
        if(SightGun)SightGun->SetVisibility(false);
        NightFinale::Camera(GetWorld(),State->FinalShot,State->ReplayAge(),View);
        return;
    }
    const auto* PC=GetWorld()->GetFirstPlayerController();
    NightWeather::Grade(FX,GetActorLocation(),!OnPodium && FNightVideo::ForController(PC).BiomeColor);
    if(IsValid(Ride) && (!Passenger() || UsingTool()))
    {
        if(Body)Body->FrameForScope(false);
        if(SightGun)SightGun->SetVisibility(false);
        Ride->DriveView(Face,View);
        return;
    }
    // Smooth locomotion separately. A new gun can be in hand while the
    // old zoom is winding down. Never apply that zoom to the incoming lens.
    float Wide=83.f;
    if(Gliding)Wide=91;
    else if(DashJumping() && !IsAiming)Wide=93;
    else if(Dashing())Wide=90;
    else if(!IsAiming && SlideProgress()>=0)Wide=94-6*SlideProgress();
    else if(Bursting() && GetVelocity().Size2D()>400 && !IsAiming)Wide=91;
    TravelFov=CameraFov>1.f?FMath::FInterpTo(TravelFov,Wide,Dt,18.f):Wide;
    // Hold the outgoing lens during a swap. If a duplicate upgrades the
    // optic mid-aim, ease just that change without delaying normal entry.
    if(LocalZoom<=0.f || AimLens<=1.f)AimLens=W.Lens;
    else if(SwapAt<0.f)AimLens=FMath::FInterpTo(AimLens,W.Lens,Dt,18.f);
    CameraFov=NightHandling::AimFov(TravelFov,AimLens,NightHandling::LensTime(LocalZoom,HasGlass()));
    View.Location=CameraPoint(Face,LocalZoom);
    if(OnPodium)
    {
        FinishView.Present(*this,CelebrationTime(),View.Location,Face,CameraFov);
        View.AspectRatio=16.f/9.f;
    }
    if(auto* Book=GetGameInstance()->GetSubsystem<UNightBook>();Book && Book->Shake)
    {
        // Control recoil already moves the sight. Roll about the optical
        // axis keeps the drawn dot on the same ray used to aim the muzzle.
        if(Age>=0.f && Age<.23f)
            Face.Roll+=FMath::Sin(Age*27.f)*FMath::Exp(-Age*17.f)*FMath::Min(1.4f,W.Kick*.42f)*(1.f-.55f*LocalZoom);
        if(LandingDip && !IsAiming && LocalZoom<=0.f)
            View.Location.Z-=8.*FMath::Sin(LandAge*15.f)*FMath::Exp(-LandAge*8.);
    }
#if !UE_BUILD_SHIPPING
    // A fixed lateral dolly for checking slide contacts in the recorded
    // travel courses. It never supplies control rotation or affects aim.
    static const bool Observe=FParse::Param(FCommandLine::Get(),TEXT("NightSideSlide")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightSled")) &&
        FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"));
    if(Observe)
    {
        const FRotator Course(0.,GetActorRotation().Yaw,0.);
        const FVector Target=GetCharacterMovement()->GetActorFeetLocation()+Course.Vector()*16.+FVector(0.,0.,74.);
        const double Pull=Body && Body->Rig?FMath::Max(432.,double(Body->Rig->Dimensions.X)*1.3):432.;
        View.Location=Target+Course.RotateVector(FVector(-32.,Pull,107.));
        Face=(Target-View.Location).Rotation();
        CameraFov=57.f;
    }
    static const bool Portrait=FParse::Param(FCommandLine::Get(),TEXT("NightCloseDetails")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightSeasons")) &&
        FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"));
    if(Portrait && !Ride)
    {
        const FVector Front=FRotator(0.,GetActorRotation().Yaw,0.).Vector();
        const FVector Side=FVector::UpVector^Front;
        const FVector Foot=GetCharacterMovement()->GetActorFeetLocation();
        if(Face.Pitch<-26.)
        {
            View.Location=Foot-Front*220.+Side*122.+FVector(0,0,205);
            Face=(Foot-Front*169.-View.Location).Rotation();
            CameraFov=69.f;
        }
        else if(Face.Pitch<0. && Body && Body->Rig)
        {
            const auto& Rig=*Body->Rig;
            const int Bone=Rig.Eyes?Rig.Eyes->Head:Rig.Bone(TEXT("head"));
            if(Rig.Names.IsValidIndex(Bone))
            {
                const FVector Head=Body->Center(Rig.Names[Bone]);
                View.Location=Head+Front*78.+Side*131.+FVector(0,0,14);
                Face=(Head+Front*21.-View.Location).Rotation();
                CameraFov=52.f;
            }
        }
        else
        {
            const FVector Axis=FRotator(0.,Face.Yaw,0.).Vector();
            View.Location=Foot-Axis*1050.+FVector(0,0,1370);
            Face.Pitch=12.+(LastShot>0.?17.*FMath::SmoothStep(0.,2.,double(Now()-LastShot)):0.);
            CameraFov=78.f;
        }
    }
#endif
    View.Rotation=Face;
    View.FOV=CameraFov;
    View.FirstPersonFOV=WearerFov(View.Location,Face,TravelFov,CameraFov);
    View.FirstPersonScale=1.f;
    View.bUseFirstPersonParameters=View.FirstPersonFOV>CameraFov;
    if(PC && PC->IsLocalController() && PC->GetViewTarget()==this)
    {
        if(Body)Body->FrameForScope(View.bUseFirstPersonParameters);
        FrameSight(View);
    }
    View.bConstrainAspectRatio=false;
    View.AspectRatioAxisConstraint=EAspectRatioAxisConstraint::AspectRatio_MaintainYFOV;
}

void ANightFighter::PresentGlider(float Dt)
{
    if(Gliding)GliderFold=0.;
    else if(GliderFold>1.)return;
    else GliderFold+=Dt/.29;
    FVector Air=GetActorQuat().UnrotateVector(GetVelocity());
    SailVelocity=FMath::Lerp(SailVelocity,Air,1.-exp(-6.2*Dt));
    Body->ShowGlider(Gliding || GliderFold<1.,Now(),SailVelocity,GliderFold);
}

void ANightFighter::Animate(float Dt)
{
    NIGHT_TIMED_SCOPE(Animation);
    if(Place>1 || Skin.IsEmpty())return;
    if(!Drawn)
    {
        RetryDress-=Dt;
        if(RetryDress>0)return;
        Drawn=Body->Dress(Skin);
        RetryDress=.86f;
        if(!Drawn)return;
        if(!Bot && !Glowing && WardFlash<0)
        {
            // Prime the translucent skeletal pass once per human player.
            // The final, transparent sample is detached on the next tick.
            // Otherwise Metal can miss the first shield pulse on a cold start.
            Body->Ward(GetActorLocation(),.9999f,false);
            Glowing=true;
        }
    }
    auto* M=GetCharacterMovement();
    FNightDrive D;
    for(int I=0;I<int(UE_ARRAY_COUNT(Body->Ranks));++I)
    {
        const bool Visible=Gear.IsValidIndex(I) && Gear[I].Equipped;
        Body->Ranks[I]=Visible?Gear[I].Tier:0;
        Body->Models[I]=Visible?Gear[I].Variant:0;
    }
    const FQuat Facing=GetActorQuat();
    D.Gun=Gun;
    D.Velocity=FVector3f(Facing.UnrotateVector(GetVelocity()));
    const FVector Location=Body->GetComponentLocation();
    if(PreviousPoseLocation.IsSet() && Dt>.0001f && Dt<.16f && Place<=0)
    {
        // Use the displacement the viewer actually saw, including network
        // smoothing. Skip jumps in position from respawn or teleportation.
        const FVector Delta=Location-PreviousPoseLocation.GetValue();
        if(Delta.Size2D()<Dt*880.f+4.f)D.Displacement=FVector3f(Facing.UnrotateVector(Delta));
    }
    PreviousPoseLocation=Location;
    const float FinishTime=Place>0?DownTime():-1.f;
    const float Descent=Place>0?FallSeconds():0.f;
    const float Drop=Place>0?FallShift(FinishTime):0.f;
    if(!Place && !Gliding && !Downed)
    {
        D.Skid=SlideProgress();
        D.Climb=PullPose();
        if(D.Climb>=0)
        {
            const FVector Lip=GetLocalRole()==ROLE_SimulatedProxy?FVector(GripAt):Travel()->Motion.Lip;
            D.Ledge=FVector3f(Facing.UnrotateVector(Lip-Location)).GetClampedToMaxSize(282.f);
            // Resolve an oblique approach in the same space as the hands.
            D.Approach=D.Ledge.X>1.f?D.Ledge.GetSafeNormal2D():FVector3f::ForwardVector;
        }
        else if(!Ride && D.Skid<0.f && ((M->IsFalling() && Travel()->Reach && D.Velocity.Z>-550.f) ||
            (M->IsMovingOnGround() && Body->Rig->IsHuman() && D.Velocity.X>244.f &&
             !bIsCrouched && !IsAiming && SwingPhase()<0.f && Now()-LastShot>.16f)))
        {
            // Start making room for a biped's forearms on the last stride.
            // A low vault can leave just one airborne sample before the grab.
            // Only the presentation moves. Combat, the capsule and lip stay put.
            const FVector Face=GetActorForwardVector();
            const FVector Origin=Location+FVector(0,0,FMath::Min(93.f,Body->Rig->Dimensions.Z*.64f));
            FHitResult Front;
            if(GetWorld()->LineTraceSingleByObjectType(Front,Origin,Origin+Face*196.,
                FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(NightBrace),false,this))
                && !Front.bStartPenetrating && (Front.ImpactNormal|Face)<-.6)
            {
                D.Wall=FMath::Max(.1f,float((Origin-Front.ImpactPoint)|Front.ImpactNormal));
                D.Approach=FVector3f(Facing.UnrotateVector(-Front.ImpactNormal.GetSafeNormal2D()));
            }
        }
        if(D.Skid>=0)
        {
            SkidAge+=Dt;
            D.Skid=NightSlide::Pose(D.Skid,SkidAge,float(GetVelocity().Size2D()));
            D.Displacement=FVector3f::ZeroVector;
            D.Velocity=FVector3f::ZeroVector;
        }
        if(IsValid(Ride))
        {
            D.Seated=true;
            if(Ride->Seats()>1)
            {
                const int Index=Ride->Place(this);
                if(Index>=0)
                {
                    D.Inboard=(Index&1)?-1:1;
                    D.Bench=Ride->Seats()>2?(Index>=2?1:-1):0;
                }
            }
            D.Wheel=Ride->Driver==this?Ride->Turn():0.f;
            D.Throttle=FMath::Clamp(FMath::Abs(Ride->Speed())/ANightBuggy::Limit,0.f,1.f);
        }
    }
    if(D.Skid<0)SkidAge=0.f;
    D.Crouching=(Downed || bIsCrouched || Ride) && !Place;
    D.Aiming=IsAiming && !Place;
    D.Airborne=Place>0?FinishTime<Descent:M->IsFalling() || Gliding || Zipline() || D.Climb>=0;
    D.Gliding=Gliding && !Place;
    if(Place>0)
    {
        D.Gun=-1;
        D.Velocity=FVector3f(0,0,D.Airborne?-2.f*EndDrop*FinishTime/FMath::Square(Descent):0.f);
        D.FloorDistance=D.Airborne?EndDrop-Drop:0.f;
    }
    FNightGround Ground;
    float GroundShift=0;
    if(OnPodium)
    {
        Ground.UsePlatform();
        D.Ground=&Ground;
    }
    else if(!D.Seated && !D.Airborne && (Place>0 || M->CurrentFloor.IsWalkableFloor()))
    {
        if(!Place)D.Floor=FVector3f(Facing.UnrotateVector(M->CurrentFloor.HitResult.ImpactNormal));
        if(Ground.Place(GetWorld(),GetMesh()->GetComponentLocation()-FVector(0,0,Drop),Facing,D.Skid>=0.f))
        {
            D.Ground=&Ground;
            D.Floor=Ground.Normal();
            GroundShift=Ground.Offset();
        }
    }
    if(!Place && D.Airborne && D.Velocity.Z<0)
    {
        // Anticipate the end of a drop using the same static surfaces as
        // foot placement. Pickups and other players do not lift the feet.
        const FVector Origin=GetMesh()->GetComponentLocation();
        FHitResult Hit;
        const FCollisionObjectQueryParams Terrain(ECC_WorldStatic);
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(NightDescent),false,this);
        if(GetWorld()->LineTraceSingleByObjectType(Hit,Origin+FVector(0,0,9),Origin-FVector(0,0,298),Terrain,Query)
            && !Hit.bStartPenetrating && Hit.ImpactNormal.Z>.69)
            D.FloorDistance=FMath::Max(0.f,float(Origin.Z-Hit.ImpactPoint.Z));
    }
    // Leave collision, replicated transforms and visual network smoothing
    // to CharacterMovement. Move the complete skin, muzzle and hit surface.
    const float PriorShift=Body->GetRelativeLocation().Z+FallApplied;
    FallApplied=Drop;
    const float SpeedLimit=FMath::Max(2.5f,Dt*(D.Airborne?113.f:272.f));
    const float Shift=PriorShift+FMath::Clamp(GroundShift-PriorShift,-SpeedLimit,SpeedLimit);
    if(!OnPodium)Body->SetRelativeLocation(FVector(0,0,Shift-Drop));
    D.AimPitch=Sight().Pitch;
    D.AimYaw=FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,Sight().Yaw);
    D.YawSpeed=FMath::Clamp(float(FMath::FindDeltaAngleDegrees(double(TurnPrev),GetActorRotation().Yaw))/FMath::Max(Dt,.001f),-720.f,720.f);
    TurnPrev=GetActorRotation().Yaw;
    D.ShotAge=FMath::Max(0.f,Now()-LastShot);
    D.HitAge=FMath::Max(0.f,Now()-HitAt);
    D.Reload=ReloadPhase();
    D.Swap=SwapPhase();
    D.Heal=HealPhase();
    D.Swing=SwingPhase();
    if(D.Seated && Passenger())
    {
        D.Displacement.Reset();
        D.Velocity=FVector3f::ZeroVector;
        D.Passenger=!UsingTool() && Gear.IsValidIndex(Gun) && Gear[Gun].Equipped;
        const auto Local=Facing.UnrotateVector(Sight().Vector()).Rotation();
        D.AimPitch=Local.Pitch;
        D.AimYaw=0;
        D.SeatYaw=Local.Yaw;
        if(!D.Passenger)D.Gun=-1;
    }
    else if(Downed || Ride || PullProgress()>=0)
    {
        D.Gun=-1;
        D.Aiming=false;
        D.AimPitch=D.AimYaw=0;
        D.Reload=D.Swap=D.Heal=D.Swing=-1;
        D.Displacement.Reset();
        if(Ride)D.Velocity=FVector3f::ZeroVector;
    }
    D.Knocked=Downed && !Place;
    if(D.Knocked)D.AimPitch=-30.f;
    D.Mallet=!Place && !HandsBusy() && (Mallet || D.Swing>=0.f);
    const float CastAge=Now()-CastAt;
    const bool Casting=CastKind!=INDEX_NONE && CastAge>=0.f && CastAge<.275f;
    if(Casting && !Place && !HandsBusy() && !Gliding)D.Mallet=false;
    if((HeldKind!=INDEX_NONE || Casting) && !D.Mallet && !Place && !HandsBusy() && !Gliding)
    {
        D.Utility=Casting?CastKind:HeldKind;
        D.ReleasedUtility=Casting && CastAge>=ANightBounce::Windup;
        // Drive the fitted arm and wrist through the usual rig solver.
        // Lift back briefly, then send the palm down through release.
        const float Cock=FMath::SmoothStep(0.f,.052f,CastAge)*(1.f-FMath::SmoothStep(.052f,.11f,CastAge));
        const float Cast=FMath::SmoothStep(.05f,.134f,CastAge)*(1.f-FMath::SmoothStep(.144f,.275f,CastAge));
        D.AimPitch=FMath::Lerp(D.AimPitch,42.f,Cock);
        D.AimPitch=FMath::Lerp(D.AimPitch,FMath::Max(-82.f,D.AimPitch-34.f),Cast);
        D.AimYaw+=27.f*Cock-14.f*Cast;
        D.Gun=Pistol; // reuse the rig's fitted single-hand grip
        D.Aiming=Casting;
        D.ShotAge=10.f;
    }
    D.Stroke=FMath::Max(0,int(Stroke)-1);
    if(D.Mallet)
    {
        D.Gun=0;
        D.Aiming=false;
        D.ShotAge=10.f;
        FindToolPlane(D);
    }
    if(Place>0)D.AimPitch=D.AimYaw=0;
    if(Winner)D.Win=OnPodium?FMath::Max(0.f,CelebrationTime()):-1.f;
    if(Bot && !Staged && !Place && GetWorld()->GetSubsystem<UWardrobe>()->Queue(*this,D,Dt))return;
    Body->Drive(D,Dt);
    PoseEffects(D,Dt);
}

void ANightFighter::PoseEffects(const FNightDrive& D,float Dt)
{
    NIGHT_TIMED_SCOPE(PoseEffects);
#if !UE_BUILD_SHIPPING
    if(D.Mallet && D.Swing>=0.f && FParse::Param(FCommandLine::Get(),TEXT("NightMalletTrace")))
    {
        if(D.ToolPoint.IsSet() && D.Swing>.417f && D.Swing<.48f)
            UE_LOG(LogTemp,Display,TEXT("Mallet spot %d,%.4f,%.2f,%.2f,%.2f"),D.Stroke,D.Swing,D.ToolPoint.GetValue().X,D.ToolPoint.GetValue().Y,D.ToolPoint.GetValue().Z);
        const auto& Pose=Body->CurrentPose();
        const auto Tip=Pose.Prop+Pose.PropRotation.GetAxisZ()*((65.f+Pose.Mechanism.X)*Pose.PropScale);
        const auto N=Pose.PropRotation.UnrotateVector(D.ToolNormal);
        const float Span=20.8f*FMath::Abs(N.X)+12.25f*FMath::Sqrt(N.Y*N.Y+N.Z*N.Z);
        const float Gap=D.ToolDepth-(Tip|D.ToolNormal)-Pose.PropScale*Span;
        UE_LOG(LogTemp,Display,TEXT("Mallet sample %d,%.4f,%.2f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f"),
            D.Stroke,D.Swing,D.ToolDepth,D.ToolNormal.X,D.ToolNormal.Y,D.ToolNormal.Z,
            Pose.Prop.X,Pose.Prop.Y,Pose.Prop.Z,Tip.X,Tip.Y,Tip.Z,Pose.Mechanism.X,Gap,D.AimPitch,D.AimYaw);
    }
#endif
    if(!FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)return;
    PresentGlider(Dt);
    if(Zipline())Body->ShowTrolley(Cable);
    Body->Shade(D.Ground,D.Airborne?D.FloorDistance:0.f);
    auto* Audio=GetWorld()->GetSubsystem<UNightSound>();
    auto Cue=[&](FName Sample,float Gain,float RateShift=1.f)
    {
        Audio->At(this,Sample,GetActorLocation(),Gain,RateShift);
    };
    if(!Alive())return;
    const float Skid=SlideProgress(),Pull=PullPose();
    if(Skid>=0 && LastSkid<0)Audio->SlideStart(*this);
    if(Pull>=0 && LastPull<0)Cue("Handhold",.384f);
    if(Pull>=.78f && LastPull<.78f)Cue("VaultTop",.337f);
    if(WasWinded && !Winded() && IsLocallyControlled() && !Bot)Cue("WindBack",.257f);
    WasWinded=Winded();
    if(IsLocallyControlled() && !Bot)
    {
        const auto& M=Travel()->Motion;
        const bool NowDash=M.Dashing();
        const bool NowDashJump=M.DashJumped;
        const int FullBars=FMath::FloorToInt(M.Energy/NightRules::StaminaBar);
        if(NowDash && !WasDashing)Cue("Rush",.42f,M.DashAir?1.14f:1.f);
        if(NowDashJump && !WasDashJumped)
        {
            Cue("Rush",.48f,1.22f);
            Cue("WindBack",.24f,1.18f);
        }
        if(M.AirJumps>LastAirJumps)Cue("Rush",.36f,1.28f);
        if(FullBars>LastFullBars && FullBars<=NightRules::StaminaBars)Cue("WindBack",.16f,.95f+.08f*FullBars);
        WasDashing=NowDash;
        WasDashJumped=NowDashJump;
        LastAirJumps=M.AirJumps;
        LastFullBars=FullBars;
    }
    LastSkid=Skid;
    LastPull=Pull;
    if(Skid<0.f)SkidClock=0.f;
    else if((SkidClock-=Dt)<=0.f)
    {
        // Carry the sample remainder across frames. A high refresh rate
        // must not lay down more snow than a 30 Hz client.
        SkidClock=FMath::Max(0.f,SkidClock+1.f/30.f);
        const auto& Floor=GetCharacterMovement()->CurrentFloor;
        if(Floor.IsWalkableFloor())if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
        {
            FVector At=Body->GetComponentLocation();
            if(Body->Rig->IsHuman() && Body->Rig->Feet.Num()==2)
            {
                const auto& R=*Body->Rig;
                At=(Body->Center(R.Names[R.Feet[0].Bone])+Body->Center(R.Names[R.Feet[1].Bone]))*.5;
            }
            FX->Slide(*this,At,GetVelocity(),Floor.HitResult,
                FMath::SmoothStep(0.f,.17f,Skid)*(1.f-FMath::SmoothStep(.73f,1.f,Skid)));
        }
    }
    if(D.Swap>=0 && !Drawing)Cue("Swap",.272f);
    if(D.Aiming && D.Utility==INDEX_NONE && !WasAiming && !D.Gliding && D.Swap<0)Cue("Focus",.154f);
    if(D.Swing>=.18f && D.Swing<.67f && Stroke!=LastStroke)
    {
        LastStroke=Stroke;
        Cue("Rush",.49f,.981f+.033f*(Stroke%2));
    }
    if(D.Heal>=0 && LastHeal<0)Cue("Drink",.226f);
    if(D.Heal>.91f && LastHeal<=.91f)Cue("Heal",.269f);
    LastHeal=D.Heal;
    Drawing=D.Swap>=0;
    WasAiming=D.Aiming;
    const auto Rail=Body->CurrentPose().Mechanism;
    // The case can return along the recorded path after an interruption.
    // A cancelled reload must still seat and click, just once.
    const bool Firearm=Body->PropId()>=0 && Body->PropId()<FNightSwing::VisualId;
    if(Firearm && !Drawing)
    {
        if(Rail.X>=.082f && LastCell<.082f)Cue("Open",.36f,1.117f-.049f*Gun);
        if(Rail.X<.134f && LastCell>=.134f)Cue("Latch",.417f,1.039f-.047f*Gun);
        if(Rail.Y>.39f && LastSlide<=.39f && D.Reload>=0)Cue("Slide",.33f,1.073f-.046f*Gun);
    }
    LastCell=Firearm?Rail.X:0.f;
    LastSlide=Firearm?Rail.Y:0.f;
    const auto& Rig=*Body->Rig;
    const float Pace=D.Velocity.Size2D();
    const bool Stepping=!D.Airborne && SlideProgress()<0 && !HandsBusy() && Pace>31.f && LandAge>.126f;
    uint16 CurrentFeet=0;
    for(int J=0;J<Rig.Feet.Num();++J)
        if(Body->Motion.WeightOnFoot(J)>.57f)CurrentFeet|=uint16(1)<<J;
    const uint16 New=CurrentFeet & ~LoadedFeet;
    LoadedFeet=CurrentFeet;
    FootClock+=Dt;
    const bool Ripple=Rig.IsOctopus() && FootClock>FMath::Clamp(72.f/FMath::Max(1.f,Pace),.237f,.47f);
    if(!Stepping || (!New && !Ripple))return;
    // A gallop can plant both paws in the same frame. Stamp each actual
    // contact, then voice the accented foot once for the whole stride.
    const bool Accent=FootClock>(Rig.IsCrawler()?.105f:.13f);
    const FVector Root=Body->GetComponentLocation();
    FVector Contact=Root;
    auto* FX=GetWorld()->GetSubsystem<UNightFX>();
    const float Size=Rig.IsHuman()?Rig.Dimensions.Z/177.f:
        Rig.IsHound()?Rig.Dimensions.X/136.f:FMath::Max(Rig.Dimensions.X,Rig.Dimensions.Y)/166.f;
    const FVector Heading=Body->GetForwardVector();
    const FVector Across=Body->GetRightVector();
    uint16 Remaining=New;
    do
    {
        FVector Pressed=Root;
        float FootScale=FMath::Clamp(Size,.64f,1.36f);
        if(Remaining)
        {
            const auto& Sole=Rig.Feet[FMath::CountTrailingZeros(uint32(Remaining))];
            Pressed=Body->Center(Rig.Names[Sole.Bone]);
            Pressed.Z=Root.Z;
            if((Rig.IsHuman() || Rig.IsHound()) && Sole.Support.Num()>=4)
            {
                FBox3f Extent(ForceInit);
                for(auto Pad:Sole.Support)Extent+=Pad;
                const auto Span=Extent.GetSize();
                const float Length=FMath::Max(Span.X,Span.Y);
                FootScale=FMath::Lerp(FootScale,FMath::Clamp(Length/(Rig.IsHound()?10.6f:29.8f),.59f,1.46f),.68f);
            }
        }
        const bool First=Remaining==New;
        if(First)Contact=Pressed;
        const int Side=((Pressed-Root)|Across)>=0.?1:-1;
        if(FX)FX->Step(*this,Pressed,Heading,Pace,Rig.Kind,Side,FootScale,First && Accent);
        Remaining&=Remaining-1;
    }while(Remaining);
    if(Accent)
    {
        FootClock=0;
        const TCHAR* Kind=Rig.IsCrawler()?TEXT("Claw"):Rig.IsHound()?TEXT("Paw"):Ripple?TEXT("Splash"):TEXT("Boot");
        FRandomStream Vary(int32(++ContactSerial*1097+RoamSeed));
        float Weight=FMath::Clamp(Pace/520.f,.46f,1.f)*(D.Crouching?.49f:1.f);
        const float StepPitch=NightFootfall::SizePitch(Rig.Balance)*Vary.FRandRange(.977f,1.023f);
        Audio->Footstep(this,FName(*FString::Printf(TEXT("%s%d"),Kind,ContactSerial%3)),Contact,
                  Weight*(Ripple?.18f:.237f),StepPitch,ContactSerial,D.Crouching || Pace<=NightRules::AimSpeed+37.f);
    }
}
// Only the owning player's visible body, hands and camera are eased.
// Capsule sweeps, damage and fire eligibility still follow the server.
void ANightFighter::StabilizeCatch(float Dt)
{
    const auto* Move=Travel();
    const bool Corrected=Move->CorrectionSequence!=SeenCorrection;
    SeenCorrection=Move->CorrectionSequence;
    const bool Reset=Catch.Offset;
    FVector Shift=FVector::ZeroVector;
    if(GetLocalRole()==ROLE_AutonomousProxy && Alive() && !Ride && !Staged && !Gliding && Move->Motion.Pulling())
        Shift=Catch.Step(Move->Motion,GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),Dt,Corrected);
    else if(Catch.Phase>=0.f)Catch={};
    if(Catch.Offset || Reset)
        GetMesh()->SetRelativeLocation(GetBaseTranslationOffset()+GetActorTransform().InverseTransformVector(Shift));
}

#if !UE_BUILD_SHIPPING
namespace NightRelay { void ObservePose(ANightFighter& Fighter,float Dt); }
#endif
void ANightFighter::WeaponClock()
{
    if(BufferedPress && (!Holding || !ReadyBy(Now()+NightHandling::PressWindow)))BufferedPress=false;
    if(SwapPhase()>=1.f)SwapAt=-20;
    if(ReloadPhase()>=1.f)
    {
        auto& Slot=Gear[Gun];
        int Fill=FMath::Min(WeaponStats().Magazine-Slot.Loaded,Slot.Spare);
        Slot.Loaded+=Fill;
        Slot.Spare-=Fill;
        ReloadAt=-20;
        ForceNetUpdate();
    }
    if(PendingBlow)ImpactTool();
    if(Holding && Mallet)Swing();
    else if(Holding && (BufferedPress || WeaponStats().Repeating) && ReadyToFire())Fire();
    if(!UsingTool() && Gear[Gun].Loaded==0 && Now()>LastShot+.22f && ReloadAt<0 && HealAt<0)Reload();
}

// Resolve once per slide on the authority, outside all movement replays.
// A shallow glancing hit sends a rival sideways. It never inflicts damage.
bool ANightFighter::ShoulderCheck(const FVector& Velocity)
{
    const double Speed2D=Velocity.Size2D();
    if(!HasAuthority() || !Armed() || HandsBusy() || Speed2D<455.)return false;
    auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Host || !Host->Match || Host->Match->Practice)return false;
    const FVector Here=GetActorLocation();
    const FVector Axis=Velocity.GetSafeNormal2D();
    ANightFighter* Pick=nullptr;
    double Closest=105.;
    const float Stamp=Now();
    for(ANightFighter* Other:Host->Fighters)
    {
        if(!IsValid(Other) || Other==this || !Other->Standing() || Other->Gliding || Other->HandsBusy() ||
           Stamp-Other->LastBump<.64f)continue;
        const FVector D=Other->GetActorLocation()-Here;
        if(FMath::Abs(D.Z)>86. || D.SizeSquared2D()>=Closest*Closest)continue;
        const double Ahead=Axis|D;
        if(Ahead<12. || D.SizeSquared2D()-Ahead*Ahead>FMath::Square(68.) ||
           ((Velocity-Other->GetVelocity())|Axis)<260. || SameSide(*Other,*Host->Match))continue;
        FCollisionQueryParams Gap(SCENE_QUERY_STAT(SlideContact),false,this);
        Gap.AddIgnoredActor(Other);
        if(GetWorld()->LineTraceTestByChannel(Here,Here+D,ECC_Visibility,Gap))continue;
        Pick=Other;
        Closest=D.Size2D();
    }
    if(!Pick)return false;
    const FVector Normal=(Pick->GetActorLocation()-Here).GetSafeNormal2D();
    const FVector PushHeading=(Axis*.56+Normal*.44).GetSafeNormal2D();
    Pick->LastBump=Stamp;
    const double Strength=FMath::Clamp(Speed2D*.76,415.,885.);
    Pick->LaunchCharacter(PushHeading*Strength+FVector(0,0,191.+Strength*.12),true,true);
    Pick->ForceNetUpdate();
    return true;
}

void ANightFighter::Tick(float Dt)
{
    NIGHT_TIMED_SCOPE(Fighter);
    Super::Tick(Dt);
    if(Relic)GetCharacterMovement()->JumpZVelocity=JumpLift*(Relic==5?1.118f:1.f);
    if(HasAuthority() && Downed)
    {
        CheckBleedOut();
        if(Alive() && RescueCount)CheckRevive();
    }
    if(HasAuthority() && RescueTicket && (!IsValid(Raising) || !Raising->Downed))StopRevive();
    if(Zipline())SlideCable(Dt);
    if(Zipline() || CableView>0.f)
        CableView=FMath::FInterpConstantTo(CableView,Zipline()?1.f:0.f,Dt,Zipline()?3.2f:2.6f);
    if(PendingImpact.IsSet() && (FinalHold<=0.f || DownTime()>=FinalHold))
    {
        ShowWound(*PendingImpact);
        PendingImpact.Reset();
    }
    if(Glowing)UpdateWard();
    if(GetLocalRole()==ROLE_AutonomousProxy || Catch.Phase>=0.f)StabilizeCatch(Dt);
#if !UE_BUILD_SHIPPING
    static const bool Relay=FParse::Param(FCommandLine::Get(),TEXT("NightRelay"));
    if(Relay)NightRelay::ObservePose(*this,Dt);
#endif
    if(Staged)
    {
        // Prime() owns asynchronous loading. Never wait for a worker here.
        if(!Drawn)
        {
            if(!GetWorld()->GetSubsystem<UWardrobe>()->Loaded(Skin))return;
            if(auto* State=GetWorld()->GetGameState<ANightState>();State && !State->BuildThisFrame(true))return;
        }
        Animate(Dt);
        return;
    }
    if(IsValid(Ride) && Alive())
    {
        SetActorTransform(Ride->Seat(this),false,nullptr,ETeleportType::TeleportPhysics);
        CrouchAlpha=ReachView=RailView=SlideView=0;
        if(Bot && HasAuthority())PilotBot(Dt);
        const bool Gunner=Passenger();
        LocalZoom=Gunner?NightHandling::AdvanceZoom(LocalZoom,IsAiming && Armed() && SwapAt<0,Dt):0.f;
        if(Gunner && HasAuthority())
        {
            if(Bot || IsLocallyControlled())
            {
                const auto Look=Sight();
                Pitch=Look.Pitch;
                SeatHeading=FRotator::CompressAxisToShort(Look.Yaw);
            }
            WeaponClock();
        }
        Animate(Dt);
        return;
    }
    LandAge+=Dt;
    GetCharacterMovement()->GravityScale=Gliding?.076f:1.31f;
    LocalZoom=NightHandling::AdvanceZoom(LocalZoom,IsAiming && Armed() && HealAt<0 && SwapAt<0,Dt);
    if(LocalZoom>0.f)LandingDip=false;
    // Restore the normal ceiling margin before crossing a parapet.
    // Dropping down on the far side can otherwise put the rail between
    // a low character and the extended camera in just one tick.
    const float Vault=PullPose();
    const bool Braced=Alive() && !Gliding && (Vault>=0?Vault<.625f:Travel()->Reach && Travel()->Motion.Lockout<=0);
    // Follow the head through the step down. A body landing one metre
    // below a parapet should not reset the camera on the contact tick.
    RailView=Vault>=0?FMath::SmoothStep(.09f,.425f,Vault):FMath::Max(0.f,RailView-3.2f*Dt);
    ReachView=FMath::FInterpConstantTo(ReachView,Braced?1.f:0.f,Dt,Braced?5.6f:3.1f);
    // A collision can end the slide before the player stands up. Ease
    // the search area for nearby branches back to normal as they rise.
    const float Phase=SlideProgress();
    if(Phase<0)CheckedSlide=false;
    else if(HasAuthority() && !CheckedSlide)CheckedSlide=ShoulderCheck(GetVelocity());
    const float Skid=Phase>=0.f?float(NightBoom::SlideWeight(Phase)):0.f;
    SlideView=Gliding || !Alive() || Vault>=0 || !UsingTool()?0.f:
        FMath::Max(Skid,SlideView-2.3f*Dt);
    // Limit the eye shift per second. A hitch must not spend the entire
    // crouch transition in a single camera update.
    CrouchAlpha=FMath::FInterpConstantTo(CrouchAlpha,bIsCrouched?1.f:0.f,Dt,5.75f);
    if(Place>0)
    {
        if(!Lifting)
        {
            Lifting=true;
            GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            GetCharacterMovement()->DisableMovement();
        }
        if(Place>1)
        {
            // Keep the last posed skin still at the contact point. Its
            // elimination and collision already settled on the authority.
            if(FinalHold>0.f && DownTime()<FinalHold)return;
            if(!Departed)
            {
                Departed=true;
                if(GetNetMode()!=NM_DedicatedServer && FApp::CanEverRender())
                {
                    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())
                        FX->Combat.Detonate(*Body,EndVelocity,Wound.Lost?
                            GetActorTransform().TransformPositionNoScale(Wound.Offset):Body->CenterMass());
                    Body->Shade(nullptr,1000.f);
                    GetWorld()->GetSubsystem<UNightSound>()->At(this,"NovaOut",GetActorLocation(),.68f,1.f);
                }
                SetActorHiddenInGame(true);
            }
            return;
        }
        if(!Departed && Winner && DownTime()>=FallSeconds() && CelebrationTime()>=-1.15f)
        {
            Departed=true;
            if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())FX->Celebrate(GetActorLocation()-FVector(0,0,EndDrop));
        }
        if(Winner && !OnPodium && CelebrationTime()>=0 && Body->Rig)Celebrate();
        Animate(Dt);
        return;
    }
    if(HasAuthority() && !User.IsEmpty())
    {
        const float Clock=Now();
        const bool Active=Standing() && !Staged && Armed();
        const int OldShield=Shield;
        Shield=Relic==3?Recharge.Advance(Shield,Clock,Active,50,10.):Recharge.Advance(Shield,Clock,Active);
        if(Shield!=OldShield)ForceNetUpdate();
        if(Bot && Active && Clock>=NextForage && (Shield<100 || Health<100))
        {
            // Take fruit a route already passes. Bots don't seek out and
            // strip the best cover before the ring gets there.
            NextForage=Clock+.47f;
            const FNightFruit Nearby=FNightFruit::Near(*this);
            if(Nearby.Id!=INDEX_NONE && !Nearby.Bounce && !Nearby.Full)FNightFruit::Eat(*this,Nearby.Id);
        }
        if(Bot){if(!Guardian)PilotBot(Dt);}
        else
        {
            UpdateTrade();
            SweepPickups();
        }
        Pitch=Sight().Pitch;
        if(HealAt>=0 && !GroundDrink.IsExplicitlyNull() &&
           (!GroundDrink.IsValid() || !CanReachSupply(*GroundDrink.Get(),CollectRadius) || Health>=100))
        {
            GroundDrink.Reset();
            HealAt=-20;
            ForceNetUpdate();
        }
        if(HealPhase()>=1.f)
        {
            if(auto* Bottle=GroundDrink.Get())FinishPickup(Bottle,FString());
            else {--Tonics;SyncStacks();}
            GroundDrink.Reset();
            Health=FMath::Min(100,Health+NectarGain);
            HealAt=-20;
            ForceNetUpdate();
        }
        WeaponClock();
        if(GetActorLocation().Z<-800 && Alive())
        {
            if(auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())Mode->Death(this,nullptr,10);
        }
    }
    Animate(Dt);
    // The authoritative muzzle uses the same wall response as the client.
    if(!Bot && HasAuthority() && Controller && !IsLocallyControlled() && Alive() && !IsValid(Ride))
        CameraPoint(Sight(),LocalZoom);
}
