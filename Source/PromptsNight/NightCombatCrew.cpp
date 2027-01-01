#include "NightCombatCheck.h"

#if !UE_BUILD_SHIPPING
#include "NightPilot.h"
#include "InputKeyEventArgs.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightUse.h"
#include "Performer.h"
#include "EngineUtils.h"
#include "Components/PoseableMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

// Isolated listen-server exercise. Drive authority damage only. The guest
// must see it via normal replication and pick up loot via the ordinary RPC.
void NightCombatCheck::Crew(ANightPilot& Pilot,ANightState& Match,TFunctionRef<void(const TCHAR*)> Capture)
{
    using namespace NightRules;
    const bool Server=Pilot.IsHost();
    auto* World=Pilot.GetWorld();
    auto* Me=Pilot.Fighter();
    static float VerifyUntil=-1.f;
    if(VerifyUntil>=0.f)
    {
        if(Pilot.Time()>=VerifyUntil)FPlatformMisc::RequestExit(false);
        return;
    }
    if(!Me || Match.Roster.Num()!=2)return;
    ANightFighter* Them=nullptr;
    for(TActorIterator<ANightFighter> It(World);It;++It)
        if(*It!=Me && !It->Bot && !It->User.IsEmpty()){Them=*It;break;}
    if(!Them)return;
    ANightFighter& Winner=Server?*Them:*Me;
    ANightFighter& Victim=Server?*Me:*Them;
    static int Step=0;
    static float Epoch=-1.f;
    static bool Shield=false,Spill=false,Waited=false,Settled=false,Ask=false,Done=false;
    static bool Scattered=false,SawAmmo=false;
    static float Success=-1.f;
    static float PulseAt=-1.f;
    static const TCHAR* PulseName=nullptr;
    if(!Winner.Gear.IsValidIndex(Rifle) || !Victim.Gear.IsValidIndex(Rifle))return;
    auto Fail=[](const TCHAR* What)
    {
        UE_LOG(LogTemp,Error,TEXT("Salvage crew failed. %s"),What);
        FPlatformMisc::RequestExitWithStatus(false,27);
    };
    if(Epoch<0.f)Epoch=Pilot.Time();
    const float Age=Pilot.Time()-Epoch;
    if(PulseName && Age>=PulseAt)
    {
        Capture(PulseName);
        PulseName=nullptr;
    }
    if(Server && Step==0)
    {
        auto* Host=World->GetAuthGameMode<ANightMode>();
        for(auto Bot:Host->Fighters)if(Bot->Bot)
        {
            Bot->SetActorTickEnabled(false);
            Bot->SetActorHiddenInGame(true);
            Bot->SetActorEnableCollision(false);
            Bot->GetCharacterMovement()->DisableMovement();
        }
        for(auto* Actor:{&Winner,&Victim})
        {
            const bool Collect=Actor==&Winner;
            Actor->Gliding=false;
            Actor->SetActorLocationAndRotation(ANightIsland::At(Collect?7472.:7376.,Collect?218.:143.,99),
                FRotator(0.,Collect?180.:0.,0.),false,nullptr,ETeleportType::TeleportPhysics);
            Actor->GetCharacterMovement()->StopMovementImmediately();
            Actor->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
            // Different fruit on each player. Only the owner should receive the bag.
            Actor->FruitBag={Collect?163:180};
            Actor->SyncStacks();
            Actor->Shield=50;
            Actor->Health=100;
            Actor->ForceNetUpdate();
        }
        Winner.Gun=Pistol;
        Winner.Mallet=false;
        auto& Sidearm=Winner.Gear[Pistol];
        Sidearm.Equipped=true;
        Sidearm.Tier=3;
        Sidearm.Loaded=9;
        Sidearm.Spare=15;
        if(FParse::Param(FCommandLine::Get(),TEXT("NightCrewAim")))
        {
            Winner.Gun=Sniper;
            auto& Scope=Winner.Gear[Sniper];
            Scope.Equipped=true;
            Scope.Tier=Scope.Variant=0;
            Scope.Loaded=4;
        }
        Victim.Gun=Rifle;
        Victim.Mallet=false;
        auto& Bag=Victim.Gear[Rifle];
        Bag.Equipped=true;
        Bag.Tier=MaxTier;
        Bag.Loaded=7;
        Bag.Spare=19;
        Match.Phase=ENightPhase::Battle;
        Match.Started=Match.BattleStart=NightRules::Now(World);
        Match.ForceNetUpdate();
        ++Step;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightCrewAim")))
    {
        // Exercise the owning client's real input path. A delayed ADS echo can
        // both pull the scope off screen and leak back into saved movement.
        static bool SawAim=false,Released=false,Logged=false;
        static int Shots=0;
        if(Age>20.f)return Fail(TEXT("aim exercise timed out"));
        if(Server)
        {
            if(Winner.IsAiming)SawAim=true;
            if(Winner.Performance.Shots!=Shots)
            {
                if(!Winner.bIsCrouched || !Winner.IsAiming)return Fail(TEXT("shot outside crouched ADS"));
                ++Shots;
            }
            if(SawAim && Shots==2 && !Winner.IsAiming && !Winner.bIsCrouched)
            {
                UE_LOG(LogTemp,Display,TEXT("Aim crew passed host, two aimed shots while crouched, then released"));
                VerifyUntil=Pilot.Time()+2.f;
            }
            return;
        }
        if(!Pilot.Playing() || Winner.Gliding || Winner.Gun!=Sniper || Match.Phase!=ENightPhase::Battle)return;
        static float Start=Pilot.Time();
        const float Elapsed=Pilot.Time()-Start;
        auto Key=[&](FKey K,bool Down)
        {
            FInputKeyEventArgs Input{};
            Input.Key=K;
            Input.Event=Down?IE_Pressed:IE_Released;
            Input.AmountDepressed=Down?1.f:0.f;
            Pilot.InputKey(Input);
        };
        static int Edge=0,Wrong=0,Dips=0;
        static bool Aim=false,AimForZoom=false;
        static float Previous=0;
        if(Winner.IsAiming!=Aim)++Wrong;
        // The exercise injects button edges AFTER FieldControls. The
        // fighter integrates this frame's zoom after this sample, so a
        // release and immediate re-press can still show the last release.
        // Count a dropped scope only across two held samples. Still
        // validate every single predicted aim flag, including all edges.
        if(AimForZoom && Aim && Previous>NightHandling::ScopeThreshold && Winner.LocalZoom<=NightHandling::ScopeThreshold)
        {
            ++Dips;
            UE_LOG(LogTemp,Warning,TEXT("Aim crew dip at %.3f edge %d, zoom %.3f -> %.3f, input %d, aim %d armed %d swap %.3f heal %.3f"),
                Elapsed,Edge,Previous,Winner.LocalZoom,int(Aim),int(Winner.IsAiming),int(Winner.Armed()),Winner.SwapAt,Winner.HealAt);
        }
        Previous=Winner.LocalZoom;
        AimForZoom=Aim;
        static constexpr float Edges[]={.6f,.75f,.9f,1.05f,1.2f,1.35f,1.5f};
        if(Edge<UE_ARRAY_COUNT(Edges) && Elapsed>=Edges[Edge])
        {
            ++Edge;
            Aim=!Aim;
            UE_LOG(LogTemp,Display,TEXT("Aim edge at %.3f button %d zoom %.3f"),Elapsed,int(Aim),Winner.LocalZoom);
            Key(EKeys::RightMouseButton,Aim);
        }
        static int Action=0;
        auto StepKey=[&](FKey K,bool Down){Key(K,Down);++Action;};
        if(Action==0 && Elapsed>=1.8f)
        {
            Key(EKeys::LeftShift,true);
            StepKey(EKeys::C,true);
        }
        if(Action==1 && Elapsed>=2.4f)StepKey(EKeys::LeftMouseButton,true);
        if(Action==2 && Elapsed>=2.5f)StepKey(EKeys::LeftMouseButton,false);
        if(Action==3 && Elapsed>=2.7f)StepKey(EKeys::C,false);
        if(Action==4 && Elapsed>=3.4f)StepKey(EKeys::LeftControl,true);
        if(Action==5 && Elapsed>=4.2f)StepKey(EKeys::LeftMouseButton,true);
        if(Action==6 && Elapsed>=4.3f)StepKey(EKeys::LeftMouseButton,false);
        if(Action==7 && Elapsed>=4.9f)
        {
            if(!Winner.bIsCrouched || Winner.LocalZoom<.98f || Winner.Sprinting || Pilot.ScopeSway.Steady<1.f)
                return Fail(TEXT("guest did not settle in crouched focus"));
            StepKey(EKeys::LeftControl,false);
            Key(EKeys::RightMouseButton,false);
            Aim=false;
            Released=true;
        }
        if(Released && Elapsed>=5.8f && !Logged)
        {
            Logged=true;
            Key(EKeys::LeftShift,false);
            if(!Winner.Sprinting || Pilot.ScopeSway.Active)return Fail(TEXT("guest did not resume sprint"));
            UE_LOG(LogTemp,Display,TEXT("Aim crew guest, %d wrong aim frames, %d scope drops, %d rounds left"),
                Wrong,Dips,Winner.Gear[Sniper].Loaded);
            if(Wrong || Dips || Winner.LocalZoom>.02f || Winner.bIsCrouched || Winner.Gear[Sniper].Loaded!=2)
                return Fail(TEXT("guest aim or crouch"));
            UE_LOG(LogTemp,Display,TEXT("Aim crew passed guest, rapid ADS, C and Control fire, clean release"));
            VerifyUntil=Pilot.Time()+.3f;
        }
        return;
    }
    static bool SentFruit=false,VerifiedFruit=false;
    if(!Server)
    {
        if(!Victim.FruitBag.IsEmpty())return Fail(TEXT("received another player's fruit"));
        if(!SentFruit && Winner.FruitBag.Contains(163) && Winner.Shield==50 &&
           Match.Phase==ENightPhase::Battle && !Winner.Gliding)
        {
            Pilot.ServerAction(NightKeys::EatFruit,163);
            Pilot.ServerAction(NightKeys::EatFruit,163);
            SentFruit=true;
        }
    }
    if(!VerifiedFruit && Winner.FruitBag.IsEmpty() && Winner.Shield==75 && (Server || SentFruit))
    {
        VerifiedFruit=true;
        UE_LOG(LogTemp,Display,TEXT("Salvage crew fruit verified one owner, one serving after repeated use"));
    }
    if(Me->Alive())Pilot.SetControlRotation(FRotator(-9.,Server?0.:180.,0.));
    if(Server && Step==1 && Age>2.5)
    {
        Winner.BroadcastShot(Pistol,Winner.Gear[Pistol].Tier,Winner.Gear[Pistol].Variant,Winner.Body->Muzzle(),
            Victim.Body->CenterMass(),FVector::ForwardVector,324,ENightStrike::Body);
        Victim.Hurt(16,&Winner,Pistol);
        ++Step;
    }
    if(Server && Step==2 && Age>4.1)
    {
        // Both updates occur in the very same replication frame.
        Victim.Hurt(15,&Winner,SMG);
        Victim.Hurt(29,&Winner,SMG);
        ++Step;
    }
    if(Server && Step==3 && Age>5.9)
    {
        if(!Victim.FruitBag.Contains(180))return Fail(TEXT("host bag changed"));
        Victim.FruitBag.Reset(); // Keep the existing two-parcel salvage fixture.
        Victim.Hurt(150,&Winner,Pistol);
        ++Step;
    }
    if(!Shield && Victim.Shield==34 && Victim.Health==100 && Victim.Wound.Blocked==16 && Victim.Wound.Lost==0)
    {
        if(FApp::CanEverRender() && Victim.WardFlash<0)return Fail(TEXT("first shield flash"));
        Shield=true;
        Capture(TEXT("Shield"));
        PulseAt=Age+.113f;PulseName=TEXT("Flash");
        UE_LOG(LogTemp,Display,TEXT("Salvage crew shield 16"));
    }
    if(!Spill && Victim.Shield==0 && Victim.Health==90 && Victim.Wound.Blocked==50 &&
       Victim.Wound.Breaks==1 && Victim.Wound.Lost==10)
    {
        if(FApp::CanEverRender() && (Victim.ShatterFlash<0 || Victim.HealthFlash<0 ||
                                   Winner.WardFlash>=0 || Winner.HealthFlash>=0))return Fail(TEXT("coalesced hit response"));
        Spill=true;
        Capture(TEXT("Break"));
        PulseAt=Age+.177f;PulseName=TEXT("Fragments");
        UE_LOG(LogTemp,Display,TEXT("Salvage crew same-frame break and 10 HP"));
    }
    // PNG encoding and network replication can both outlast a few frames.
    // Take the second picture on the local shader's clock. Seeing the rifle
    // in flight is insufficient evidence that the guest saw the pose.
    if(!Server && FApp::CanEverRender() && Victim.Place>1 && !Scattered)
    {
        for(TActorIterator<AActor> It(World);It;++It)
        {
            if(It->GetClass()!=AActor::StaticClass())continue;
            auto* Figure=Cast<UPoseableMeshComponent>(It->GetRootComponent());
            if(!Figure)continue;
            auto* Look=Cast<UMaterialInstanceDynamic>(Figure->GetMaterial(0));
            if(!Look || Figure->GetCollisionEnabled()!=ECollisionEnabled::NoCollision ||
               Figure->GetGenerateOverlapEvents() || Figure->CastShadow || !Figure->IsVisible())
                return Fail(TEXT("invalid guest fracture"));
            const float Phase=Look->K2_GetScalarParameterValue(TEXT("Age"));
            if(Phase<.252f)break;
            if(Phase>.52f)return Fail(TEXT("missed guest scatter"));
            Scattered=true;
            Capture(TEXT("Scatter"));
            UE_LOG(LogTemp,Display,TEXT("Salvage crew guest fracture at %.4f seconds"),Phase);
            break;
        }
    }
    const auto& Slot=Winner.Gear[Rifle];
    if(!Done && Victim.Place>1 && Victim.Wound.Lost==100 && Victim.IsHidden())
    {
        for(TActorIterator<ANightSupply> It(World);It;++It)
        {
            auto* Drop=*It;
            if(!IsValid(Drop))continue;
            const bool Pile=Drop->Kind==Ammo && Drop->Cargo.AmmoFor==Rifle;
            if(!Pile && !Drop->Cargo.Recovered())continue;
            if(Pile)
            {
                if(Drop->Cargo.Reserve!=19 || Drop->Cargo.Recovered())return Fail(TEXT("ammo payload"));
                SawAmmo=true;
            }
            else if(Drop->Kind!=Rifle || Drop->Cargo.Tier!=MaxTier || Drop->Cargo.Reserve!=0 || Drop->Cargo.Loaded!=7)
                return Fail(TEXT("changed payload"));
            if(Drop->InFlight())
            {
                if(Winner.CanTake(*Drop))return Fail(TEXT("in-flight pickup"));
                if(!Waited && !Scattered)Capture(TEXT("Burst"));
                Waited=true;
                continue;
            }
            if(!Settled)
            {
                UE_LOG(LogTemp,Display,TEXT("Salvage crew landed gold 7 + separate pile of 19, gap %.1f cm"),
                    FVector::Distance(Winner.GetActorLocation(),Drop->GetActorLocation()));
                Capture(TEXT("Ground"));
                Settled=true;
            }
            if(!Server && Age>7.4 && !Pile && !Ask && FNightUse(Winner).Item==Drop)
            {
                Pilot.Interact();
                Ask=true;
            }
            if(Server && Pile && Slot.Equipped && Age>8.f)
            {
                if(Slot.Loaded!=7 || Slot.Spare!=0)return Fail(TEXT("reserve bundled into rifle"));
                // Step onto the pile. No second E or client pickup RPC.
                Winner.SetActorLocation(Drop->GetActorLocation()+FVector(0,0,94),false,nullptr,ETeleportType::TeleportPhysics);
            }
        }
        if(Slot.Equipped && Slot.Tier==MaxTier && Slot.Loaded==7 && Slot.Spare==19 &&
           !Victim.Gear[Rifle].Equipped && Winner.Takedowns==1)
        {
            if(!VerifiedFruit || Winner.Shield!=75 || !Winner.FruitBag.IsEmpty())return Fail(TEXT("remote fruit use"));
            if(!Shield || !Spill || !Settled || !SawAmmo || (!Server && !Ask))return Fail(TEXT("missed milestone"));
            if(!Server && FApp::CanEverRender() && !Scattered)return Fail(TEXT("guest missed fracture"));
            const bool Finish=Match.Feed.ContainsByPredicate([&](const FNightMessage& Message)
            {
                return Message.From==Winner.Alias && Message.Victim==Victim.Alias &&
                    Message.Cause==Pistol && Message.Tier==3;
            });
            if(!Finish)return Fail(TEXT("replicated weapon finish"));
            if(!Server)
            {
                // The inventory and the reliable pickup card travel independently.
                const bool Announced=Pilot.Upgrades.ContainsByPredicate([&](const FNightUpgradeCard& Card)
                {
                    return Card.Kind==Rifle && Card.Model==Slot.Variant && Card.From==0 && Card.Tier==MaxTier && Card.Found;
                });
                if(!Announced)
                {
                    if(Age<18.f)return;
                    return Fail(TEXT("missing upgrade breakdown on receiving client"));
                }
                if(!Winner.WeaponStats().Optic || Winner.WeaponStats().Magazine!=RankedGun(Rifle,MaxTier,Slot.Variant).Magazine)
                    return Fail(TEXT("replicated perks"));
                UE_LOG(LogTemp,Display,TEXT("Salvage crew confirmed all four rifle parts on guest"));
            }
            UE_LOG(LogTemp,Display,TEXT("Salvage crew Epic pistol feed, Legendary rifle recovered"));
            Capture(TEXT("Recovered"));
            Done=true;
            Success=Pilot.Time();
        }
    }
    if(Done && Pilot.Time()-Success>.79f)
    {
        for(TActorIterator<ANightSupply> It(World);It;++It)
            if(IsValid(*It) && It->Cargo.Recovered())return Fail(TEXT("duplicate drop"));
        UE_LOG(LogTemp,Display,TEXT("Salvage crew passed %s, 50 shield, 100 HP, 2 drops, 2 pickups, 7/19 legendary, observed toss %d"),
            Server?TEXT("host"):TEXT("guest"),int(Waited));
        VerifyUntil=Pilot.Time()+(Server?2.1f:.65f);
        return;
    }
    if(Age>22.f)
    {
        UE_LOG(LogTemp,Error,TEXT("Salvage crew timeout %d %d %d %d %d %d, health %d, place %d, distance %.0f"),
            Step,int(Shield),int(Spill),int(Settled),int(Ask),int(Done),Victim.Health,Victim.Place,
            FVector::Distance(Winner.GetActorLocation(),Victim.GetActorLocation()));
        FPlatformMisc::RequestExitWithStatus(false,28);
    }
}
#endif
