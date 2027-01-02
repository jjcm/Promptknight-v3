#include "NightPilot.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "NightDiagnostics.h"
#include "NightUpdate.h"
#include "NightMode.h"
#include "NightDestinations.h"
#include "NightTravelLab.h"
#include "NightFracture.h"
#include "NightIsland.h"
#include "NightAnimator.h"
#include "NightChest.h"
#include "NightBuggy.h"
#include "NightFighter.h"
#include "NightBook.h"
#include "NightOnline.h"
#include "NightHUD.h"
#include "NightSound.h"
#include "NightForge.h"
#include "NightSupply.h"
#include "NightUse.h"
#include "Performer.h"
#include "NightStage.h"
#include "Engine/World.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "InputKeyEventArgs.h"
#include "InputCoreTypes.h"
#include "Framework/Application/SlateApplication.h"
#if PLATFORM_MAC
#include "Mac/MacApplication.h"
#endif

namespace NightKeys
{
    static const FKey Digits[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight};
    static const FKey Movement[]={EKeys::W,EKeys::A,EKeys::S,EKeys::D,EKeys::LeftShift,EKeys::RightShift,
        EKeys::LeftAlt,EKeys::LeftControl,EKeys::C};
    static bool Driving(const ANightFighter* F)
    {
        return F && IsValid(F->Ride) && F->Ride->Driver==F;
    }
    static_assert(UE_ARRAY_COUNT(Digits)==NightDestinations::FortCount);
    static int GetDigit(const FKey& Key,int Count=5)
    {
        for(int I=0;I<Count;++I)if(Key==Digits[I])return I;
        return -1;
    }
    int Limit(ENightEdit Field)
    {
        return (Field==ENightEdit::Name || Field==ENightEdit::Friend || Field==ENightEdit::FriendSearch)?18:(Field==ENightEdit::Address?22:240);
    }
}

void ANightPilot::SendWheel(ANightFighter& Who,uint8 Buttons)
{
    uint16 Clock=0,Held=0;
    if(!HasAuthority())Who.Ride->PredictPedals(Buttons,Who.DriveTicket,Clock,Held);
    ServerWheel(Buttons,Who.DriveTicket,++DriveSequence,Clock,Held);
}
void ANightPilot::ServerWheel_Implementation(uint8 Buttons,uint16 Ticket,uint16 Sequence,uint16 Clock,uint16 Held)
{
    auto* F=Fighter();
    if(!F || !F->Alive() || !IsValid(F->Ride) || F->Ride->Driver!=F || Ticket!=F->DriveTicket)return;
    // A delayed throttle packet must not cancel a newer brake, or control
    // the next car after a rapid exit and re-entry. Allow sequence wrap.
    if(Ticket==ReceivedTicket && int16(Sequence-ReceivedSequence)<=0)return;
    ReceivedTicket=Ticket;
    ReceivedSequence=Sequence;
    if(IsLocalController())F->Ride->SetPedals(Buttons);
    else F->Ride->QueuePedals(Buttons,Ticket,Clock,Held);
}
void ANightPilot::ServerControls_Implementation(bool Aim,bool Sprint,bool Walk,bool CrouchKey)
{
    if(auto* F=Fighter())F->SetControls(Aim,Sprint,Walk,CrouchKey);
}
void ANightPilot::ServerAttack(bool Pressed)
{
    const auto* F=Fighter();
    if(!F || !F->Gear.IsValidIndex(F->Gun))return;
    const auto Look=GetControlRotation();
    const auto& Slot=F->Gear[F->Gun];
    ServerTrigger(Pressed,++FireSerial,FRotator::CompressAxisToShort(Look.Yaw),
        FRotator::CompressAxisToShort(Look.Pitch),F->IsAiming,F->Gun,Slot.Variant,Slot.Tier);
}

void ANightPilot::ServerTrigger_Implementation(bool Pressed,uint16 Sequence,uint16 Yaw,uint16 Elevation,
    bool Aim,int32 Weapon,int32 Model,int32 Tier)
{
    if(ReceivedFire && int16(Sequence-AcceptedFire)<=0)return;
    ReceivedFire=true;
    AcceptedFire=Sequence;
    auto* F=Fighter();
    if(!F)return;
    if(!Pressed){F->Trigger(false);return;}
    if(F->Ride || F->Gun!=Weapon || !F->Gear.IsValidIndex(Weapon) || F->Gear[Weapon].Variant!=Model ||
       F->Gear[Weapon].Tier!=Tier || !F->Standing() || F->Helping)return;
    // The first edge may beat a movement packet. For held fire ordinary
    // movement continues supplying the latest accepted control rotation.
    if(!IsLocalController())
    {
        const double Pitch=FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(Elevation));
        SetControlRotation(FRotator(FMath::Clamp(Pitch,-82.,72.),FRotator::DecompressAxisFromShort(Yaw),0.));
        F->IsAiming=Aim && !F->UsingTool() && !F->Gliding;
    }
    F->Trigger(true);
}

bool ANightPilot::AimingThrow() const
{
    return Playing() && !InputMap && !MiniHeld && !InventoryHeld && HeldKeys.Contains(EKeys::RightMouseButton);
}

void ANightPilot::ServerUseHeld_Implementation(int32 Stack,int32 Receipt,uint16 Yaw,uint16 Elevation,bool Aimed)
{
    if(auto* F=Fighter())
    {
        const float Pitch=FMath::Clamp(FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(Elevation)),-82.,72.);
        F->UseHeld(Stack,Receipt,FRotator(Pitch,FRotator::DecompressAxisFromShort(Yaw),0),Aimed);
    }
}

void ANightPilot::ServerHandleSupply_Implementation(ANightSupply* Item,bool Consume)
{
    auto* F=Fighter();
    if(!F || !F->Standing() || F->HandsBusy() || !IsValid(Item) || FNightUse(*F,Item).Item!=Item)return;
    if(Consume)F->UseNow(Item);
    else F->Pickup(Item);
}

void ANightPilot::SeatLook(const FRotator& Look,bool Aim,bool Pressed)
{
    auto* F=Fighter();
    if(!F || !F->Passenger())return;
    const uint16 Yaw=FRotator::CompressAxisToShort(Look.Yaw),Elevation=FRotator::CompressAxisToShort(Look.Pitch);
    F->IsAiming=Aim && !F->UsingTool();
    // Movement replication is disabled in a seat. Send a complete sample
    // with each trigger edge, even if the last unreliable update was lost.
    if(Pressed)ServerSeatFire(F->DriveTicket,++AimSerial,Yaw,Elevation,Aim);
    else ServerSeatLook(F->DriveTicket,++AimSerial,Yaw,Elevation,Aim);
}

void ANightPilot::ServerSeatLook_Implementation(uint16 Ticket,uint16 Sequence,uint16 Yaw,uint16 Elevation,bool Aim)
{
    auto* F=Fighter();
    if(!F || Ticket!=F->DriveTicket || !F->Passenger())return;
    if(Ticket==LastSeatTicket && int16(Sequence-LastSeatSerial)<=0)return;
    LastSeatTicket=Ticket;
    LastSeatSerial=Sequence;
    F->SeatHeading=Yaw;
    F->Pitch=FMath::Clamp(FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(Elevation)),-62.,52.);
    F->IsAiming=Aim && !F->UsingTool();
    if(!IsLocalController())SetControlRotation(FRotator(F->Pitch,FRotator::DecompressAxisFromShort(Yaw),0.));
}

void ANightPilot::ServerSeatFire_Implementation(uint16 Ticket,uint16 Sequence,uint16 Yaw,uint16 Elevation,bool Aim)
{
    auto* F=Fighter();
    if(!F || Ticket!=F->DriveTicket || !F->Passenger())return;
    if(Ticket==LastSeatTicket && int16(Sequence-LastSeatSerial)<=0)return;
    ServerSeatLook_Implementation(Ticket,Sequence,Yaw,Elevation,Aim);
    F->Trigger(true);
}
void ANightPilot::UpdateCableGrip()
{
    auto* F=Fighter();
    if(!F)return;
    const bool Grip=Playing() && HeldKeys.Contains(EKeys::E) && F->Standing() && !F->Gliding && !F->Ride &&
                    !AidSubject.IsValid() && !Trading.IsValid();
    if(Grip==F->WantsCable)return;
    // Send only button transitions. The host decides which line, where
    // along the span and which way to ride from the actual falling move.
    F->WantsCable=Grip;
    ServerAction(NightKeys::CableGrip,Grip?1:0);
}
void ANightPilot::Interact()
{
    // Choose the verb from the seat the player can actually see. Both
    // requests are reliable, but a second press can beat replication of
    // the first one. It must never turn an entry into an immediate exit.
    auto* F=Fighter();
    if(!F || !F->Alive())return;
    if(F->Downed)return;
    if(F->Zipline())
    {
        ServerAction(NightKeys::LeaveCable,F->CableMark());
        if(!HasAuthority())F->EndCable(ECableExit::Jump);
    }
    else if(IsValid(F->Ride))ServerAction(NightKeys::ExitRide,F->DriveTicket);
    else if(const int Prize=F->NearbyPrize();Prize>0)ServerAction(NightKeys::ClaimPrize,Prize);
    else if(const FNightUse Use(*F);Use.Patient || Use.Van)
    {
        if(AidSubject.IsValid())return;
        AActor* Subject=Use.Patient?static_cast<AActor*>(Use.Patient):static_cast<AActor*>(Use.Van);
        AidSubject=Subject;
        AidPulse=AidPressed=Time();
        AidCommitted=false;
        if(++AidTicket==0)++AidTicket;
        ServerAid(Subject,AidTicket,1);
    }
    else if(Use.Item && F->NeedsHold(*Use.Item))
    {
        Trading=Use.Item;
        TradePressed=Time();
        ServerTrade(Use.Item,false);
    }
    else if(Use.Fruit.Id!=INDEX_NONE)ServerAction(NightKeys::PackFruit,Use.Fruit.Id);
    else if(Use.Item)ServerHandleSupply(Use.Item,false);
    else ServerAction(NightKeys::Take,0);
}

void ANightPilot::ServerTrade_Implementation(ANightSupply* Item,bool Confirm)
{
    auto* F=Fighter();
    if(!F)return;
    if(Item && !Confirm && (!IsValid(Item) || FNightUse(*F,Item).Item!=Item))Item=nullptr;
    F->RequestTrade(Item,Confirm);
}
float ANightPilot::TradeProgress(const ANightSupply* Item) const
{
    if(TradePressed<0.f || !Item || Trading.Get()!=Item)return -1.f;
    return FMath::Clamp((Time()-TradePressed)/NightRules::TradeSeconds,0.f,1.f);
}
void ANightPilot::StopTrade(bool Release)
{
    if(TradePressed<0.f)return;
    auto* Item=Trading.Get();
    const auto* F=Fighter();
    if(Release && TradeProgress(Item)>=1.f && F && F->Alive() && FNightUse(*F).Item==Item)
        ServerTrade(Item,true);
    else if(F)ServerTrade(nullptr,false);
    Trading.Reset();
    TradePressed=-1.f;
}
void ANightPilot::UpdateTradeInput()
{
    if(TradePressed<0.f)return;
    auto* Item=Trading.Get();
    const auto* F=Fighter();
    if(!Item || !Playing() || !HeldKeys.Contains(EKeys::E) || !F || !F->NeedsHold(*Item) || FNightUse(*F).Item!=Item)
        StopTrade();
    else if(TradeProgress(Item)>=1.f)StopTrade(true);
}

void ANightPilot::ServerSwapRows_Implementation(int32 From,int32 To,int32 ExpectedFrom,int32 ExpectedTo)
{
    if(auto* F=Fighter();F && F->Standing())F->SwapRows(From,To,ExpectedFrom,ExpectedTo);
}

void ANightPilot::ServerAction_Implementation(int32 Action,int32 Value)
{
    auto* F=Fighter();
    if(!F)return;
    if(Action==NightKeys::CableGrip)
    {
        F->WantsCable=Value!=0 && F->Standing() && !F->Gliding && !F->Ride;
        return;
    }
    if(!F->Standing())return;
    if(Action==NightKeys::LeaveCable)
    {
        F->JumpFromCable(Value);
        return;
    }
    if(Action==NightKeys::ExitRide)
    {
        // Reuse the ticket that protects steering. An old exit cannot
        // evict this player from their next ride or open nearby loot.
        if(IsValid(F->Ride) && Value>0 && Value==F->DriveTicket)
            F->Ride->LeaveRider(*F);
        return;
    }
    if(Action==NightKeys::Radio)
    {
        if(IsValid(F->Ride))F->Ride->ToggleRadio(*F,Value);
        return;
    }
    if(Action==NightKeys::DrawModel)
    {
        if(Value>=0 && Value<HammerFocus)
            if(const auto* S=F->FindWeapon(Value%NightRules::Ammo,Value/NightRules::Ammo))F->CycleKey(S->Key(),true);
        return;
    }
    if(F->Passenger())
    {
        if(Action==NightKeys::Cycle)F->CycleKey(Value,true);
        if(Action==NightKeys::Reload)F->Reload();
        return;
    }
    if(F->HandsBusy())return;
    switch(Action)
    {
        case NightKeys::ClaimPrize:
            if(auto* State=GetWorld()->GetGameState<ANightState>();State && Value>0 && Value==F->NearbyPrize())
                for(ANightFighter* Boss:State->Guardians)
                    if(IsValid(Boss) && Boss->Guardian==Value){F->ReceivePrize(*Boss);break;}
            break;
        case NightKeys::Take:
            if(const FNightUse Use(*F);Use.Chest)Use.Chest->Open(F);
            else if(Use.Action)Use.Action->Use(*F);
            else if(Use.Car)Use.Car->Board(*F);
            else if(Use.Item)F->Pickup(Use.Item);
            break;
        case NightKeys::Forage:
            if(Value>=0 && FNightUse(*F).Fruit.Id==Value)FNightFruit::Eat(*F,Value);
            break;
        case NightKeys::PackFruit:
            if(Value>=0 && FNightUse(*F).Fruit.Id==Value)FNightFruit::Stow(*F,Value);
            break;
        case NightKeys::EatFruit:F->EatFruit(Value);break;
        case NightKeys::DropSupply:F->DropSupply(Value);break;
        case NightKeys::BagGun:
        case NightKeys::BagAmmo:F->DropHeld(Value,Action==NightKeys::BagAmmo,true);break;
        case NightKeys::MoveGun:F->MoveWeapon(Value);break;
        case NightKeys::SelectSupply:F->SelectSupply(Value);break;
        case NightKeys::Cycle:F->CycleKey(Value,true);break;
        case NightKeys::DropGun:
        case NightKeys::DropAmmo:F->DropHeld(Value,Action==NightKeys::DropAmmo);break;
        case NightKeys::Mallet:F->SelectTool(Value!=0);break;
        case NightKeys::Swing:F->Swing();break;
        case NightKeys::Reload:F->Reload();break;
        case NightKeys::QuickUse:F->UseSupply();break;
        case NightKeys::UseRow:if(F->Gear.IsValidIndex(Value))F->UseSupply(Value);break;
        case NightKeys::Restore:F->Heal();break;
    }
}
int ANightPilot::BagPreview(const ANightFighter& Who) const
{
    constexpr int N=NightRules::Ammo;
    const int Id=BagFocus!=INDEX_NONE?BagFocus:BagHover;
    if(Id==HammerFocus)return N;
    if(Id>HammerFocus)
        for(int J=0;J<N;++J)if(Who.ModelAt(J)==Id)return J;
    if(Id>=0)if(const auto* S=Who.FindWeapon(Id%N,Id/N))return S->Key();
    return Who.ActiveRow();
}

bool ANightPilot::BagKey(FKey Key)
{
    auto* F=Fighter();
    if(!F)return false;
    constexpr int N=NightRules::Ammo;
    const int Digit=Key==EKeys::Nine?8:NightKeys::GetDigit(Key,8);
    if(Digit>=N)
    {
        if(F->SwapAt>=0 || F->HealAt>=0)return true;
        const int Fruit=Digit-N-1;
        if(Fruit<0)ServerAction(NightKeys::Restore,0);
        else
        {
            int J=0;
            for(int Token:F->FruitBag)
                if(!FNightFruit::FromToken(Token).Bounce && J++==Fruit){ServerAction(NightKeys::EatFruit,Token);break;}
        }
        return true;
    }

    if(Key==EKeys::G || Key==EKeys::H)
    {
        ServerAction(NightKeys::QuickUse,0);
        return true;
    }
    if(Key==EKeys::I){BagDetails=!BagDetails;return true;}
    const bool Browse=Key==EKeys::Up || Key==EKeys::Down;
    const bool Move=Key==EKeys::Left || Key==EKeys::Right;
    if(!Browse && !Move && Digit<0 && Key!=EKeys::Q && Key!=EKeys::Enter && Key!=EKeys::F)return false;
    int Row=BagPreview(*F);
    if(Digit>=0)Row=Digit;
    else if(Key==EKeys::F)Row=N;
    else if(Browse || Key==EKeys::Q)
    {
        // Q cycles carried items. Arrows also visit the hammer without
        // starting a draw timer, so rapid comparisons are possible.
        const int Count=Browse?N+1:N;
        if(!Browse && Row==N)Row=N-1;
        for(int I=0;I<Count;++I)
        {
            Row=(Row+(Key==EKeys::Up?Count-1:1))%Count;
            if(Row==N || F->AtKey(Row) || F->SupplyAt(Row))break;
        }
    }
    if(Row==N)
    {
        if(!Move)BagFocus=HammerFocus;
        if(!Browse && !Move)
        {
            WheelUntil=RequestedUntil=-1.f;
            ServerAction(NightKeys::Mallet,1);
        }
        return true;
    }
    if(F->SupplyAt(Row))
    {
        BagFocus=F->ModelAt(Row);
        if(Move)
        {
            const int To=Row+(Key==EKeys::Right?1:-1);
            if(F->Gear.IsValidIndex(To))ServerSwapRows(Row,To,BagFocus,F->ModelAt(To));
        }
        else if(Key==EKeys::Enter)ServerAction(NightKeys::UseRow,Row);
        else if(!Browse)SetGun(Row);
        return true;
    }
    const auto* Weapon=F->AtKey(Row);
    if(!Weapon)return true;
    BagFocus=Weapon->Type+N*Weapon->Variant;
    if(Move)ServerAction(NightKeys::MoveGun,2*BagFocus+int(Key==EKeys::Right));
    else if(!Browse)SetGun(Row);
    return true;
}

void ANightPilot::SetGun(int Slot)
{
    if(Playing() || InventoryOpen())
    {
        auto* F=Fighter();
        if(!F)return;
        const int Stack=F->StackAt(Slot);
        if(Stack!=INDEX_NONE)
        {
            if(F->Passenger())return;
            // Reliable input order permits a click in the same frame as
            // selection, before the owner's replicated loadout comes back.
            RequestedStack=Stack;
            RequestedUntil=Time()+.5f;
            ServerAction(NightKeys::SelectSupply,Stack);
        }
        else if(F->AtKey(Slot))
        {
            RequestedUntil=-1.f;
            // Inventory input follows the exact model through a concurrent
            // reorder. Both paths interrupt the previous draw.
            if(InventoryOpen())ServerAction(NightKeys::DrawModel,F->ModelAt(Slot));
            else ServerAction(NightKeys::Cycle,Slot);
        }
        else return;
        WheelRow=Slot;
        WheelUntil=Time()+NightRules::SwapSeconds;
    }
    else if(Screen==ENightScreen::Studio)
    {
        if(StudioClip==TEXT("swing"))Frozen=false;
        InspectGun=StudioGun=FMath::Clamp(Slot,0,4);
        if(StudioGroup==3)
        {
            if(StudioClip==TEXT("slide_hammer"))StudioClip=TEXT("slide");
            else if(StudioClip!=TEXT("slide"))Invoke(TEXT("clip.slide"));
            return;
        }
        if(StudioClip!=TEXT("drive"))
        {
            int32 Underscore;
            FString Prefix;
            if(StudioClip.FindLastChar('_',Underscore))Prefix=StudioClip.Left(Underscore+1);
            if(!Prefix.IsEmpty() && !(Prefix==TEXT("ready_") || Prefix==TEXT("aim_") || Prefix==TEXT("carry_") ||
                Prefix==TEXT("reload_") || Prefix==TEXT("fire_")))Prefix.Reset();
            if(StudioClip==TEXT("reload"))Prefix=TEXT("reload_");
            StudioClip=Prefix==TEXT("reload_") && StudioGun==2?
                FString(TEXT("reload")):Prefix+NightRules::GunKey(StudioGun);
            StudioTime=0;
            StudioGroup=1;
        }
    }
}
void ANightPilot::FieldControls(float Dt)
{
    auto* F=Fighter();
    if(!F || !CanTravel())return;
    if(!IsValid(F->Ride) || F->Ride->Driver!=F || (HornSeat.IsSet() && *HornSeat!=F->DriveTicket))HornSeat.Reset();
    if(IsValid(F->Ride))
    {
        F->FollowSlide(GetControlRotation(),Dt,true);
        const auto Down=[&](FKey Key){return HeldKeys.Contains(Key);};
        // A short tap spans several motor snapshots. A held button releases
        // with the other controls on a focus change or a new seat ticket.
        if(HornTap<=0.f && !Down(EKeys::LeftMouseButton))HornSeat.Reset();
        HornTap=FMath::Max(0.f,HornTap-Dt);
        const uint8 Keys=(HornSeat.IsSet()?ANightBuggy::Horn:0)|(Down(EKeys::W)?ANightBuggy::Gas:0)|(Down(EKeys::S)?ANightBuggy::Back:0)|
            (Down(EKeys::A)?ANightBuggy::Left:0)|(Down(EKeys::D)?ANightBuggy::Right:0)|(Down(EKeys::SpaceBar)?ANightBuggy::Brake:0)|
            ((Down(EKeys::LeftShift)||Down(EKeys::RightShift))?ANightBuggy::Boost:0);
        PedalTimer-=Dt;
        const bool Driving=F->Ride->Driver==F;
        if(Driving && (Keys!=LastPedals || PedalTimer<=0))
        {
            // Repeat transitions promptly. Ordinary heartbeats are cheaper.
            PedalTimer=Keys!=LastPedals?.016f:.05f;
            LastPedals=Keys;
            SendWheel(*F,Keys);
        }
        PreviousControls=-1;
        FRotator R=GetControlRotation();
        if(!AimOffset.IsNearlyZero())LookTime=1.27f;
        LookTime-=Dt;
        const bool Scope=!Driving && !InputMap && !MiniHeld && !InventoryHeld && Down(EKeys::RightMouseButton);
        const double Gain=Book->Sensitivity*.136f*(1.f-F->LocalZoom*.52f)*(Driving?1.:F->OpticGain());
        ScopeSway.Stop();
        if(Driving){Recoil={};F->IsAiming=false;}
        Recoil.Turn(R,Dt,{AimOffset.X*Gain,AimOffset.Y*Gain*(Book->Invert?-1.:1.)},Driving?-49.:-62.,Driving?16.:52.);
        R.Roll=0;
        if(Driving && LookTime<=0 && (FMath::Abs(F->Ride->Speed())>88.f || LastPedals==0))
        {
            const double Rear=F->Ride->Speed()<-235.f?180.:0.;
            // Clear the back row on a full Rover. Mouse look still wins
            // immediately and the spring takes over when input settles.
            const double Pitch=F->Ride->Seats()==4 && F->Ride->Aboard()>=3?-21.:-12.;
            R=FMath::RInterpTo(R,FRotator(Pitch,F->Ride->GetActorRotation().Yaw+Rear,0),Dt,4.7f);
        }
        SetControlRotation(R);
        if(!Driving && ((AimSample-=Dt)<=0 || (Scope && !F->UsingTool())!=F->IsAiming))
        {
            SeatLook(R,Scope);
            AimSample=.033f;
        }
        AimOffset=FVector2D::ZeroVector;
        return;
    }
    LastPedals=255;
    if(F->Zipline())
    {
        // Look independently of the cable tangent. Consume mouse deltas
        // here so the rider cannot inherit a queued spin on dismount.
        Recoil={};
        ScopeSway.Stop();
        F->IsAiming=false;
        PreviousControls=-1;
        F->Travel()->Reach=false;
        const float Gain=Book->Sensitivity*.125f;
        FRotator Look=GetControlRotation();
        Look.Yaw=FRotator::NormalizeAxis(Look.Yaw+AimOffset.X*Gain);
        Look.Pitch=FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch)+AimOffset.Y*Gain*(Book->Invert?-1.:1.),-82.,72.);
        Look.Roll=0.;
        SetControlRotation(Look);
        AimOffset=FVector2D::ZeroVector;
        return;
    }
    const bool CanControl=F->Standing() && !F->Helping && !F->Gliding;
    const bool Aim=CanControl && !InputMap && !MiniHeld && !InventoryHeld && !F->UsingTool() && HeldKeys.Contains(EKeys::RightMouseButton);
    F->Travel()->Reach=HeldKeys.Contains(EKeys::SpaceBar) && !F->Gliding && !F->Downed;
    bool Walk=HeldKeys.Contains(EKeys::LeftAlt);
    bool Sprint=HeldKeys.Contains(EKeys::LeftShift);
    bool Crouching=HeldKeys.Contains(EKeys::C) || HeldKeys.Contains(EKeys::LeftControl);
    int Bits=int(Aim)+2*int(Sprint)+4*int(Walk)+8*int(Crouching);
    // A key held through a landing or revive must take effect when control
    // returns. Only send reliable transitions, including that first sample.
    if(!CanControl)
    {
        F->IsAiming=false;
        PreviousControls=-1;
    }
    else
    {
        const bool Stale=!HasAuthority() && (F->IsAiming!=Aim || F->Sprinting!=(Sprint && !Aim) ||
            F->Walking!=Walk || F->Travel()->bWantsToCrouch!=Crouching);
        if(Bits!=PreviousControls || Stale)F->SetControls(Aim,Sprint,Walk,Crouching);
        if(Bits!=PreviousControls)
        {
            PreviousControls=Bits;
            ServerControls(Aim,Sprint,Walk,Crouching);
        }
    }
    FRotator R=GetControlRotation();
    // Only ease an untouched view toward the horizon. Looking around
    // hands pitch control to the player for the rest of this flight.
    if(FollowDrop)
    {
        if(!F->Gliding || !AimOffset.IsNearlyZero(.01))FollowDrop=false;
        else
        {
            if(LaunchLook==0.)LaunchLook=FMath::Clamp(FRotator::NormalizeAxis(R.Pitch),-55.,-30.);
            const FVector At=F->GetActorLocation();
            const double Above=At.Z-FMath::Max(0.,ANightIsland::Height(At.X,At.Y));
            const double Sightline=FMath::Lerp(-15.,LaunchLook,FMath::SmoothStep(425.,11000.,Above));
            R.Pitch=FMath::FInterpTo(FRotator::NormalizeAxis(R.Pitch),Sightline,double(Dt),6.);
        }
    }
    float Lens=1.f-F->LocalZoom*(F->Gun==NightRules::Sniper?.72f:.36f);
    const double Gain=Lens*Book->Sensitivity*.125f*F->OpticGain();
    Recoil.Turn(R,Dt,{AimOffset.X*Gain,AimOffset.Y*Gain*(Book->Invert?-1.:1.)},-82.,72.);
    if(Aim && F->Scoped() && F->CanUseGun() && F->HealAt<0)
    {
        const bool Still=F->Travel()->IsMovingOnGround() && F->SlideProgress()<0 && F->GetVelocity().Size2D()<10.;
        const auto Drift=ScopeSway.Advance(Dt,Sprint || HeldKeys.Contains(EKeys::RightShift),Still);
        R.Yaw+=Drift.X;
        R.Pitch=FMath::Clamp(R.Pitch+Drift.Y,-82.,72.);
    }
    else ScopeSway.Stop();
    R.Pitch=F->FollowSlide(R,Dt,!Book->FollowSlope || Aim || HeldKeys.Contains(EKeys::LeftMouseButton) ||
        FMath::Abs(AimOffset.Y)>.01 || FMath::Abs(Recoil.Offset.Y)>.003);
    R.Roll=0;
    AimOffset=FVector2D::ZeroVector;
    SetControlRotation(R);
    if(ScopeSway.Active && ScopeSway.Steady<1.f)
    {
        // AController ignores changes under .001 degrees. Keep only the
        // unapplied fraction so high frame rates don't erase breathing.
        const auto Left=(R-GetControlRotation()).GetNormalized();
        ScopeSway.Remainder=FVector2D(Left.Yaw,Left.Pitch);
    }
    // A settled scope must never add residual sway to the next mouse input.
    else ScopeSway.Remainder=FVector2D::ZeroVector;
    R.Pitch=0;
    F->FaceRotation(R,Dt);
    const float X=int(HeldKeys.Contains(EKeys::W))-int(HeldKeys.Contains(EKeys::S));
    const float Y=int(HeldKeys.Contains(EKeys::D))-int(HeldKeys.Contains(EKeys::A));
    if(X || Y)F->AddMovementInput(R.RotateVector(FVector(X,Y,0).GetSafeNormal()));
}
bool ANightPilot::InputKey(const FInputKeyEventArgs& Params)
{
    if(!Book || IsReview() || !IsLocalController())return Super::InputKey(Params);
    if((Patch && Patch->Installing) || (Service && Service->Updating()))return true;
    const FKey& K=Params.Key;
    if(Params.Event==IE_Axis)
    {
        if((K==EKeys::MouseX || K==EKeys::MouseY) && Playing())
        {
            if(K==EKeys::MouseX)AimOffset.X+=Params.AmountDepressed;
            else AimOffset.Y+=Params.AmountDepressed;
            return true;
        }
        return Super::InputKey(Params);
    }
    auto BagTarget=[&]() -> FString
    {
        const auto* HUD=Cast<ANightHUD>(GetHUD());
        if(!HUD || !InventoryOpen())return {};
        FVector2D At=LastMouse;
#if !UE_BUILD_SHIPPING
        if(!FParse::Param(FCommandLine::Get(),TEXT("NightInventoryVisit")))
#endif
        {
            float MX,MY;
            if(!GetMousePosition(MX,MY))return {};
            At=FVector2D(MX,MY);
        }
        return HUD->Target(At);
    };
    if(Params.Event==IE_Released)
    {
        HeldKeys.Remove(K);
        if(K==EKeys::LeftMouseButton && DragRow!=INDEX_NONE)
        {
            const int From=DragRow;
            DragRow=INDEX_NONE;
            FString Tag=BagTarget();
            FString Row,Model;
            if(Tag.RemoveFromStart(TEXT("rack.")) && Tag.Split(TEXT("."),&Row,&Model))
            {
                const int To=FCString::Atoi(*Row);
                if(From!=To)ServerSwapRows(From,To,DragWeapon,FCString::Atoi(*Model));
                else if(FCString::Atoi(*Model)==DragWeapon)BagDetails=!BagDetails;
            }
            return true;
        }
        if(K==EKeys::E){UpdateCableGrip();ReleaseAid(true);StopTrade(true);}
        if(K==EKeys::LeftMouseButton)
        {
            if(InBattle() && Fighter())ServerAttack(false);
            Pointer(false);
        }
        if(K==EKeys::SpaceBar && Fighter()){Fighter()->Travel()->Reach=false; Fighter()->StopJumping();}
        if(K==EKeys::MiddleMouseButton && PointerFree && !MouseHold)Pointer(false);
        if(K==EKeys::T && MiniHeld)
        {
            MiniHeld=false;
            Focus();
            return true;
        }
        if(K==EKeys::Tab && (InventoryHeld || TabMap))
        {
            if(TabMap)InputMap=TabMap=false;
            DragRow=INDEX_NONE;
            InventoryHeld=false;
            Focus();
            return true;
        }
        return Super::InputKey(Params);
    }
    if(Params.Event!=IE_Pressed && Params.Event!=IE_Repeat && Params.Event!=IE_DoubleClick)return Super::InputKey(Params);
    bool Repeated=Params.Event==IE_Repeat;
    // An ignored click or a held key must not become an action on release.
    if(Repeated && Screen==ENightScreen::Field && Modal==ENightPopup::None)return true;
    if(DragRow!=INDEX_NONE && (K==EKeys::Escape || K==EKeys::RightMouseButton))
    {
        DragRow=INDEX_NONE;
        return true;
    }
    if(InventoryOpen() && Params.Event==IE_Pressed && BagKey(K)){DragRow=INDEX_NONE;return true;}
    if(InventoryHeld && K==EKeys::LeftMouseButton)
    {
        // Dispatch only the action on the actual card drawn last frame. A
        // disappearing row must never turn a click into a shot or another item.
        if(Params.Event==IE_Pressed && InventoryOpen())
        {
            FString Tag=BagTarget();
            FString SourceRow,Model;
            if(Tag.RemoveFromStart(TEXT("rack.")) && Tag.Split(TEXT("."),&SourceRow,&Model))
            {
                const int Row=FCString::Atoi(*SourceRow);
                if(auto* F=Fighter();F && F->ModelAt(Row)!=INDEX_NONE && F->ModelAt(Row)==FCString::Atoi(*Model))
                {
                    DragRow=Row;
                    DragWeapon=F->ModelAt(Row);
                    BagFocus=INDEX_NONE;
                }
                return true;
            }
            FString Kind,Value;
            if(Tag==TEXT("details"))BagDetails=!BagDetails;
            else if(Tag.RemoveFromStart(TEXT("bag.")) && Tag.Split(TEXT("."),&Kind,&Value))
                ServerAction(FCString::Atoi(*Kind),FCString::Atoi(*Value));
        }
        return true;
    }
    if(InventoryHeld && K!=EKeys::Escape && K!=EKeys::M && K!=EKeys::F1 &&
       !MakeArrayView(NightKeys::Movement).Contains(K) &&
       !(K==EKeys::SpaceBar && NightKeys::Driving(Fighter())))return true;
    HeldKeys.Add(K);
    if(Service && Modal==ENightPopup::None && (Screen==ENightScreen::Play || Screen==ENightScreen::Network))
    {
        if(K==EKeys::RightMouseButton && !Repeated)
        {
            float MX,MY;
            if(GetMousePosition(MX,MY))PartyMenuAt(FVector2D(MX,MY));
            else Service->PartyContact.Reset();
            return true;
        }
        if(K==EKeys::Escape && (!Service->PartyContact.IsEmpty() || !Service->FriendOptions.IsEmpty()))
        {
            Service->PartyContact.Reset();
            Service->FriendOptions.Reset();
            return true;
        }
        if(Screen==ENightScreen::Network && Service->Panel==1)
        {
            const int Delta=K==EKeys::MouseScrollUp?-1:K==EKeys::MouseScrollDown?1:
                            K==EKeys::PageUp?-6:K==EKeys::PageDown?6:0;
            if(Delta)
            {
                Service->FriendOptions.Reset();
                Service->FriendOffset=FMath::Max(0,Service->FriendOffset+Delta);
                return true;
            }
        }
    }
    if(Editing!=ENightEdit::None && !K.IsMouseButton())
    {
        bool Ctrl=HeldKeys.Contains(EKeys::LeftCommand) || HeldKeys.Contains(EKeys::RightCommand) ||
                  HeldKeys.Contains(EKeys::LeftControl) || HeldKeys.Contains(EKeys::RightControl);
        auto& Value=InputText();
        if(K==EKeys::Escape)
        {
            if(Modal==ENightPopup::Name || Modal==ENightPopup::Prompt)Popup(ENightPopup::None);
            else Edit(ENightEdit::None);
        }
        else if(K==EKeys::Enter && !Repeated)
        {
            if(Editing==ENightEdit::Address)Connect(false);
            else if(Editing==ENightEdit::Name)Invoke(TEXT("savename"));
            else if(Editing==ENightEdit::Friend)Invoke(TEXT("net.add"));
            else if(Editing==ENightEdit::FriendSearch)Edit(ENightEdit::None);
            else Prompt();
        }
        else if(K==EKeys::BackSpace || K==EKeys::Delete)
        {
            if(SelectingAll)Value.Reset();
            else if(!Value.IsEmpty())
            {
                int N=Value.Len();
                bool Pair=N>=2 && Value[N-1]>=0xdc00 && Value[N-1]<=0xdfff &&
                          Value[N-2]>=0xd800 && Value[N-2]<=0xdbff;
                Value.LeftChopInline(Pair?2:1,EAllowShrinking::No);
            }
            SelectingAll=false;
        }
        else if(Ctrl && K==EKeys::A)SelectingAll=true;
        else if(Ctrl && K==EKeys::V && !Repeated)
        {
            FString Clip;
            FPlatformApplicationMisc::ClipboardPaste(Clip);
            if(SelectingAll)Value.Reset();
            Value=UNightBook::Clean(Value+Clip,NightKeys::Limit(Editing));
            SelectingAll=false;
        }
        else if(Ctrl && (K==EKeys::C || K==EKeys::X) && SelectingAll)
        {
            FPlatformApplicationMisc::ClipboardCopy(*Value);
            if(K==EKeys::X)Value.Reset();
        }
        return true;
    }
    if(Modal==ENightPopup::Production && Forge->Screening && Forge->Take)
    {
        if(K==EKeys::Left || K==EKeys::Right)
        {
            Invoke(K==EKeys::Left?TEXT("prevframe"):TEXT("nextframe"));
            return true;
        }
        if(K==EKeys::Home || K==EKeys::End){Forge->Seek(K==EKeys::End?Forge->Frames()-1:0);return true;}
    }
    if(Repeated)return true;
    const int Wheel=K==EKeys::MouseScrollUp?1:K==EKeys::MouseScrollDown?-1:0;
    if(PointerFree && Modal==ENightPopup::None &&
       (Wheel || K==EKeys::MiddleMouseButton || K==EKeys::LeftMouseButton))
    {
        auto* HUD=Cast<ANightHUD>(GetHUD());
        const auto* Round=StateOfPlay();
        if(HUD && HUD->ChartView.Visible && HUD->ChartView.Big!=MiniHeld &&
           (MiniHeld || InputMap || (Round && Round->Phase==ENightPhase::Countdown)))
        {
            // The cursor can move between the last tick and the click.
#if !UE_BUILD_SHIPPING
            if(!FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")))
#endif
            {
                float MX,MY;
                if(GetMousePosition(MX,MY))MovePointer({MX,MY});
            }
            if(Wheel)
            {
                HUD->ChartView.Zoom(LastMouse,Wheel);
                return true;
            }
        }
    }
    if(const auto* Round=StateOfPlay();Round && Round->Phase==ENightPhase::Countdown)
    {
        if(Round->LaunchAt>0 && !Round->Practice)
        {
            if(K==EKeys::LeftMouseButton)Pointer(true);
            if(K==EKeys::MiddleMouseButton && PointerFree)PointerPress(true);
            if(K==EKeys::RightMouseButton)Signal(FVector2D::ZeroVector,true);
        }
        return true;
    }
    if(K==EKeys::MiddleMouseButton && Modal==ENightPopup::None && Screen==ENightScreen::Field)
    {
        if((InputMap || MiniHeld) && PointerFree)PointerPress(true);
        else if(Playing() || SquadWatching)PingSight();
        return true;
    }
    if(K==EKeys::LeftMouseButton)
    {
        if(auto* F=Fighter();Playing() && F && IsValid(F->Ride) && F->Ride->Driver==F)
        {
            HornSeat=F->DriveTicket;
            HornTap=.17f;
        }
        else if(Playing() && Fighter() && Fighter()->Passenger())
            SeatLook(GetControlRotation(),HeldKeys.Contains(EKeys::RightMouseButton),true);
        else if(Playing())
        {
            auto* Hero=Fighter();
            if(!Hero)return true;
            if(Hero->HeldStack==RequestedStack || HasAuthority())RequestedUntil=-1.f;
            const int Stack=Time()<RequestedUntil?RequestedStack:Hero->HeldStack;
            if(Stack==INDEX_NONE)ServerAttack(true);
            else
            {
                const auto Look=GetControlRotation();
                if(Hero->StackRows.IsValidIndex(Stack))
                    ServerUseHeld(Stack,Hero->DropToken(Hero->StackRows[Stack]),FRotator::CompressAxisToShort(Look.Yaw),
                        FRotator::CompressAxisToShort(Look.Pitch),AimingThrow());
            }
        }
        else Pointer(true);
        return true;
    }
    if(K==EKeys::Escape)
    {
        Invoke(TEXT("back"));
        return true;
    }
    if(Modal!=ENightPopup::None)
    {
        if(Modal==ENightPopup::Depart && K==EKeys::Enter)Invoke(TEXT("quitround"));
        if(Modal==ENightPopup::Production && Forge->Studying)
        {
            if(K==EKeys::SpaceBar)Invoke(TEXT("spin"));
            if(K==EKeys::MouseScrollUp)Forge->Zoom=FMath::Min(1.88f,Forge->Zoom*1.087f);
            if(K==EKeys::MouseScrollDown)Forge->Zoom=FMath::Max(.75f,Forge->Zoom/1.087f);
            if(K==EKeys::R)Invoke(TEXT("resetfit"));
            if(K==EKeys::H)Forge->StudyStyle=Forge->StudyStyle==2?0:2;
            if(K==EKeys::B)Forge->StudyStyle=Forge->StudyStyle==1?0:1;
            if(K==EKeys::Left || K==EKeys::Right)
            {
                Forge->Orbiting=false;
                Forge->Turn+=K==EKeys::Left?-15.f:15.f;
            }
            return true;
        }
        if(Modal==ENightPopup::Production && Forge->Take)
        {
            if(K==EKeys::SpaceBar)Invoke(TEXT("footage"));
            if(K==EKeys::Enter)Invoke(Forge->Screening?TEXT("back"):TEXT("watchtake"));
            if(Forge->Screening)return true;
            if(K==EKeys::Left || K==EKeys::Right)
                Forge->Camera=(Forge->Camera+(K==EKeys::Right?1:2))%3;
        }
        return true;
    }
    if(K==EKeys::F1){Popup(ENightPopup::Help);return true;}
    int Digit=NightKeys::GetDigit(K);
    if(Screen==ENightScreen::Field)
    {
        if(K==EKeys::M || K==EKeys::Tab || K==EKeys::T)
        {
            const bool Tab=K==EKeys::Tab,Mini=K==EKeys::T;
            if((Tab || Mini) && (InputMap || (!Watching && !CanTravel())))return true;
            if(!InputMap)
            {
                // Keep moving, but release the trigger and cancel any hold
                // to swap or revive before handing the cursor to the HUD.
                const auto Before=HeldKeys;
                // The view has already moved. Let the spring return it to the
                // aiming point while the cursor is free, even during a burst.
                const FNightRecoil Recover=Recoil;
                Blur();
                Recoil=Recover;
                for(const FKey& Move:NightKeys::Movement)
                    if(Before.Contains(Move))HeldKeys.Add(Move);
                if(Before.Contains(EKeys::SpaceBar) && NightKeys::Driving(Fighter()))HeldKeys.Add(EKeys::SpaceBar);
            }
            DragRow=INDEX_NONE;
            BagDetails=false;
            BagFocus=BagHover=INDEX_NONE;
            InventoryHeld=Tab && !Watching;
            TabMap=Tab && Watching;
            MiniHeld=Mini;
            InputMap=!Mini && !InventoryHeld && !InputMap;
            Focus();
            if(Mini)
            {
                const auto* HUD=Cast<ANightHUD>(GetHUD());
                if(HUD && HUD->ChartView.Visible && !HUD->ChartView.Big)
                {
                    const auto& Bounds=HUD->ChartView.Frame;
                    if(!Bounds.Contains(LastMouse))
                    {
                        const FVector2D Center=(Bounds.Lo+Bounds.Hi)*.5;
                        if(!FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")))
                            SetMouseLocation(FMath::RoundToInt(Center.X),FMath::RoundToInt(Center.Y));
                        MovePointer(Center);
                    }
                }
            }
            return true;
        }
        if(MiniHeld)return true;
        if(K==EKeys::SpaceBar && !Repeated && CanTravel() && Fighter()->Zipline())
        {
            Interact();
            return true;
        }
        if(InputMap)
        {
            if(const auto* Round=StateOfPlay();Round && Round->Practice && !Repeated)
            {
                const int Fort=NightKeys::GetDigit(K,NightDestinations::FortCount);
                if(Fort>=0)Invoke(FString::Printf(TEXT("fort.%d"),Fort));
                else if(K==EKeys::Nine)Invoke(TEXT("pass_up"));
                else if(K==EKeys::Zero)Invoke(TEXT("pass_down"));
                else if(K==EKeys::B)Invoke(TEXT("wall_run"));
                else if(K==EKeys::J)Invoke(TEXT("roof_jump"));
            }
            return true;
        }
        if(Watching)
        {
            if(K==EKeys::E && !Repeated && !Vacancy.IsEmpty() && Service && Service->Observing() &&
               NightRules::Now(GetWorld())<VacancyUntil)ServerSubstitute(MatchTicket,Vacancy);
            const bool Previous=K==EKeys::Left || K==EKeys::A;
            const bool Next=K==EKeys::Right || K==EKeys::D || K==EKeys::SpaceBar;
            if(Wheel || (!Repeated && (Previous || Next)))Watch(Previous || Wheel<0?-1:1);
            return true;
        }
        if(!Playing())return true;
        if(K==EKeys::E && !Repeated){Interact();UpdateCableGrip();return true;}
        if(K==EKeys::B)
        {
            const FNightUse Use(*Fighter());
            if(Use.Fruit.Id!=INDEX_NONE && !Use.Fruit.Bounce && !Use.Fruit.Full)ServerAction(NightKeys::Forage,Use.Fruit.Id);
            else if(Use.Item && Fighter()->CanUseNow(Use.Item->Kind))ServerHandleSupply(Use.Item,true);
            return true;
        }
        if(Fighter()->Zipline())return true;
        const bool Passenger=Fighter()->Passenger();
        if(Fighter()->Downed)return true;
        if(IsValid(Fighter()->Ride) && !Passenger)
        {
            if(K==EKeys::R && !Repeated && Fighter()->Ride->Driver==Fighter())
                ServerAction(NightKeys::Radio,Fighter()->DriveTicket);
            return true;
        }
        if(Passenger && (K==EKeys::SpaceBar || K==EKeys::X || K==EKeys::Z || K==EKeys::G || K==EKeys::V ||
                         K==EKeys::F || K==EKeys::H))return true;
        if(Digit>=0)SetGun(Digit);
        if(K==EKeys::F && !Repeated)
        {
            WheelUntil=RequestedUntil=-1.f;
            ServerAction(NightKeys::Mallet,!Fighter()->Mallet);
        }
        if((K==EKeys::Z || K==EKeys::X) && !Repeated)
        {
            auto* F=Fighter();
            if(F->HoldingSupply() && K==EKeys::Z)ServerAction(NightKeys::DropSupply,F->DropToken(F->ActiveRow()));
            else if(!F->UsingTool() && F->Gear.IsValidIndex(F->Gun) && F->Gear[F->Gun].Equipped)
                ServerAction(K==EKeys::Z?NightKeys::DropGun:NightKeys::DropAmmo,F->Gun+F->Gear[F->Gun].Variant*NightRules::Ammo);
        }
        if(K==EKeys::V && !Repeated)ServerAction(NightKeys::Swing,0);
        if(Wheel || K==EKeys::Q)
        {
            auto* F=Fighter();
            const int Count=NightRules::Ammo;
            const bool Pending=!HasAuthority() && Time()<WheelUntil &&
                (F->AtKey(WheelRow) || (!Passenger && F->SupplyAt(WheelRow)));
            if(!Pending && F->Mallet && F->Gear.IsValidIndex(F->Gun) && F->Gear[F->Gun].Equipped)
            {
                SetGun(F->Gear[F->Gun].Key());
                return true;
            }
            const int Row=Pending?WheelRow:F->ActiveRow();
            const int Start=Row==Count?(Wheel>0?0:Count-1):Row;
            for(int J=1;J<=Count;++J)
            {
                const int Index=(Start+(Wheel>0?-J:J)+Count)%Count;
                if(F->AtKey(Index) || (!Passenger && F->SupplyAt(Index))){SetGun(Index);break;}
            }
        }
        if(K==EKeys::SpaceBar && !Fighter()->Gliding){Fighter()->Travel()->Reach=true; Fighter()->Jump();}
        if(K==EKeys::R)ServerAction(NightKeys::Reload,0);
        if((K==EKeys::G || K==EKeys::H) && !Repeated)ServerAction(NightKeys::QuickUse,0);
        return true;
    }
    if(Screen==ENightScreen::Studio && Digit>=0){SetGun(Digit);return true;}
    Navigation(K);
    return Super::InputKey(Params) || K.IsValid();
}

void ANightPilot::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    Blur();
}
void ANightPilot::Blur()
{
    WheelUntil=RequestedUntil=-1.f;
    DragRow=INDEX_NONE;
    MiniHeld=InventoryHeld=false;
    if(TabMap)InputMap=TabMap=false;
    ReleaseAid();
    StopTrade();
    HeldKeys.Reset();
    UpdateCableGrip();
    HornSeat.Reset();
    HornTap=0.f;
    AimOffset=FVector2D::ZeroVector;
    Recoil={};
    ScopeSway.Stop();
    PreviousControls=-1;
    MouseHold=false;
    Drag.Reset();
    if(IsLocalController() && Book && Fighter() && Fighter()->Alive())
    {
        ServerAttack(false);
        if(Fighter()->Ride && Fighter()->Ride->Driver==Fighter())
        {
            SendWheel(*Fighter(),ANightBuggy::Brake);
        }
        ServerControls(false,false,false,false);
        Fighter()->Release();
    }
}
bool ANightPilot::Text(TCHAR Ch)
{
    if(!Book || Editing==ENightEdit::None)return false;
    if(Ch<32 || Ch==127 || (Ch>=0xf700 && Ch<=0xf8ff) || HeldKeys.Contains(EKeys::LeftCommand) || HeldKeys.Contains(EKeys::LeftControl))return true;
    auto& Value=InputText();
    if(SelectingAll)Value.Reset();
    if(Value.Len()<NightKeys::Limit(Editing))Value.AppendChar(Ch);
    SelectingAll=false;
    return true;
}
FString& ANightPilot::InputText()
{
    switch(Editing)
    {
        case ENightEdit::Address:return JoinIP;
        case ENightEdit::Name:return AliasEdit;
        case ENightEdit::Friend:return Service->FriendName;
        case ENightEdit::FriendSearch:return Service->FriendSearch;
        default:return Draft;
    }
}

EMouseCursor::Type ANightPilot::GetMouseCursor() const
{
    // Use the platform cursor so the tip never trails the pointer by a
    // rendered frame. All three drawings share one click point.
    if(!PointerFree || !ShouldShowMouseCursor())return EMouseCursor::None;
    if(DragRow!=INDEX_NONE || (MouseHold && !Drag.IsEmpty()))return EMouseCursor::GrabHandClosed;
    if(Hovered.StartsWith(TEXT("rack.")))
        return Hovered.EndsWith(TEXT(".-1"))?EMouseCursor::Default:EMouseCursor::GrabHand;
    return Hovered.IsEmpty()?EMouseCursor::Default:EMouseCursor::Hand;
}

void ANightPilot::SetCursorMode(bool Free)
{
    PointerFree=Free;
    if(MouseIsFree==Free)return;
    RequestedCursor=EMouseCursor::None;
    MouseIsFree=Free;
    if(FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")))
    {
        bShowMouseCursor=false;
        return;
    }
#if PLATFORM_MAC
    // Unreal normally translates Control + left click to right click. Keep
    // that convention in the menus, and let crouched players shoot in game.
    if(MacApplication)MacApplication->SetIsRightClickEmulationEnabled(Free);
#endif
    bShowMouseCursor=Free;
    if(Free)
    {
        FInputModeGameAndUI Mode;
        Mode.SetHideCursorDuringCapture(false);
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        SetInputMode(Mode);
    }
    else
    {
        FInputModeGameOnly Mode;
        Mode.SetConsumeCaptureMouseDown(false);
        SetInputMode(Mode);
    }
}
void ANightPilot::Focus()
{
    if(InventoryHeld && !InventoryOpen()){InventoryHeld=false;DragRow=INDEX_NONE;}
    if(MiniHeld && (Screen!=ENightScreen::Field || InputMap || (!Watching && !CanTravel())))MiniHeld=false;
    if(Drag==TEXT("pan") && !InputMap && !MiniHeld && Screen==ENightScreen::Field)Pointer(false);
    SetCursorMode(Screen!=ENightScreen::Field || InputMap || MiniHeld || InventoryHeld || Modal!=ENightPopup::None);
    if(!PointerFree)return;
    float MX,MY;
    if(!GetMousePosition(MX,MY))return;
    MovePointer({MX,MY});
}
void ANightPilot::MovePointer(FVector2D At)
{
    if(InventoryHeld && !At.Equals(LastMouse,.5) && BagFocus!=INDEX_NONE)
    {
        BagHover=BagFocus;
        BagFocus=INDEX_NONE;
    }
    FVector2D UV;
    auto* H=Cast<ANightHUD>(GetHUD());
    Hovered=H?H->Target(At,&UV):FString();
    // Slate may see the pointer before the new frame's HUD hit test.
    // Resolve once again on a state change, even with a stationary mouse.
    const EMouseCursor::Type Shape=GetMouseCursor();
    if(Shape!=RequestedCursor && FSlateApplication::IsInitialized())
    {
        RequestedCursor=Shape;
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightPointerTrace")))
            UE_LOG(LogTemp,Display,TEXT("Night pointer %.0f %.0f shape %d active %d"),At.X,At.Y,int32(Shape),int32(FSlateApplication::Get().IsActive()));
#endif
        FSlateApplication::Get().QueryCursor();
    }
    if(MouseHold && !Drag.IsEmpty())
    {
        FVector2D Delta=At-LastMouse;
        if(Drag==TEXT("pan") && H)H->ChartView.Pan(Delta);
        else if(Drag==TEXT("orbitfit") && Forge->Studying)
        {
            Forge->Orbiting=false;
            Forge->Turn=FMath::UnwindDegrees(Forge->Turn+float(Delta.X*.36));
            Forge->Elevation=FMath::Clamp(Forge->Elevation+float(Delta.Y*.25),.75f,68.f);
        }
        else if(Drag==TEXT("rotate"))
        {
            Orbit+=Delta.X*.35;
            Tilt=FMath::Clamp(Tilt+float(Delta.Y*.23),1.f,58.f);
        }
        else if((Drag==TEXT("scrub") || Drag==TEXT("takebar")) && H)
        {
            for(auto& Item:H->Buttons)if(Item.Name==Drag)
            {
                float U=(At.X-Item.Lo.X)/(Item.Hi.X-Item.Lo.X);
                if(Drag==TEXT("takebar"))Forge->Seek(FMath::RoundToInt(FMath::Clamp(U,0.f,1.f)*(Forge->Frames()-1)));
                else Scrub(FMath::Clamp(U,0.f,1.f));
            }
        }
        else if(Drag.StartsWith(TEXT("level.")) && H)
        {
            for(auto& Item:H->Buttons)if(Item.Name==Drag)
            {
                float U=FMath::Clamp(float((At.X-Item.Lo.X)/(Item.Hi.X-Item.Lo.X)),0.f,1.f);
                if(Drag==TEXT("level.mouse"))Book->Sensitivity=.15f+3.85f*U;
                if(Drag==TEXT("level.volume"))Book->Volume=U;
                if(Drag==TEXT("level.music"))Book->Music=U;
            }
        }
    }
    LastMouse=At;
}
void ANightPilot::PartyMenuAt(FVector2D Point)
{
    if(!Service)return;
    auto* H=Cast<ANightHUD>(GetHUD());
    const FString Hit=H?H->Target(Point):FString();
    if(Hit.StartsWith(TEXT("net.person.")) || Hit.StartsWith(TEXT("net.row.")))Invoke(Hit);
    else Service->PartyContact.Reset();
}

bool ANightPilot::Pointer(bool Pressed)
{
    if(!Pressed)
    {
        if(Joints && Screen==ENightScreen::Studio && Drag==TEXT("rotate") &&
            Modal==ENightPopup::None && (LastMouse-JointStart).Size()<5.)
            PinnedJoint=PinnedJoint==PressedJoint?NAME_None:PressedJoint;
        PressedJoint=NAME_None;
        if(Drag.StartsWith(TEXT("level.")) && Book)Book->Write();
        MouseHold=false;
        Drag.Reset();
        return false;
    }
    if(!PointerFree)return false;
    Focus();
    return PointerPress();
}
bool ANightPilot::PointerPress(bool MarkOnly)
{
    auto* H=Cast<ANightHUD>(GetHUD());
    FVector2D UV;
    auto Key=H?H->Target(LastMouse,&UV):FString();
    if(MarkOnly && Key!=TEXT("mark"))return false;
    if(!MarkOnly)
    {
        MouseHold=true;
        Drag=Key;
        if((Key==TEXT("mark") || Key==TEXT("pan")) && H && H->ChartView.CanPan())
        {
            Drag=TEXT("pan");
            return true;
        }
    }
    if(Key==TEXT("rotate") && Joints)
    {
        PressedJoint=NearestJoint;
        JointStart=LastMouse;
    }
    if(Key==TEXT("scrub")){Scrub(UV.X);return true;}
    if(Key==TEXT("takebar")){Forge->Seek(FMath::RoundToInt(UV.X*(Forge->Frames()-1)));return true;}
    if(Key==TEXT("rotate") || Key==TEXT("orbitfit") || Key.StartsWith(TEXT("level.")))return true;
    if(Key==TEXT("mark"))
    {
        if(!H || !H->ChartView.Visible || H->ChartView.Big==MiniHeld)return true;
        const FVector2D Spot=H->ChartView.Spot(UV);
        if(NightRules::CanMark(Spot))Signal(Spot);
        return true;
    }
    if(Key!=TEXT("text") && Key!=TEXT("namebox") && Key!=TEXT("address") && Key!=TEXT("net.friend") && Key!=TEXT("net.search"))Edit(ENightEdit::None);
    if(Key.IsEmpty())return false;
    Invoke(Key);
    return true;
}
void ANightPilot::Toast(const FString& Line,float Duration)
{
    Message=Line;
    ToastEnd=Time()+Duration;
    TravelTip=false;
}
bool ANightPilot::CanUseMotionLab() const
{
#if WITH_EDITOR || UE_BUILD_DEVELOPMENT || UE_BUILD_DEBUG
    return true;
#else
    // A local nickname, cached locker, LAN host or launch flag isn't a grant.
    return Service && Service->MayUseLab();
#endif
}

TArray<FString> ANightPilot::LabCast() const
{
    TArray<FString> Keys;
    if(!CanUseMotionLab())return Keys;
    if(Service)Service->AppendLab(Keys);
    const TSet<FString> Online(Keys);
    for(const auto& Key:Book->Studio())
        if(!Online.Contains(Key))Keys.Add(Key);
    return Keys;
}
FString ANightPilot::LabTitle(const FString& Id) const
{
    if(Service)if(const auto* Item=Service->LabItem(Id))return Item->Title;
    return Book->Title(Id);
}

void ANightPilot::Menu(ENightScreen Next)
{
    if(Next==ENightScreen::Studio && !CanUseMotionLab())return;
    if(Screen==ENightScreen::Field && Screen!=Next)Blur();
    if(Service){Service->PartyContact.Reset();Service->FriendOptions.Reset();Service->MovingMember.Reset();Service->PendingKick.Reset();}
    const bool KeepTurn=Service && Service->InParty() &&
        (Screen==ENightScreen::Play || Screen==ENightScreen::Network) &&
        (Next==ENightScreen::Play || Next==ENightScreen::Network);
    Screen=Next;
    DragRow=INDEX_NONE;
    InputMap=TabMap=MiniHeld=InventoryHeld=false;
    Popup(ENightPopup::None);
    PageAge=0;
    FocusIndex=0;
    if(Screen!=ENightScreen::Studio){Dolly=1;if(!KeepTurn)Orbit=21;Tilt=6;FullStage=false;Zones=false;Joints=false;PinnedJoint=NAME_None;StudioLens=0;}
    Focus();
}
void ANightPilot::Popup(ENightPopup Type)
{
    if(Modal==ENightPopup::Options && Book)Book->Write();
    if(Modal==ENightPopup::Video)DisplayOptions.Restore();
    if(Type==ENightPopup::Video)DisplayOptions.Open(GetWorld());
    if(Type!=ENightPopup::None)Blur();
    Modal=Type;
    if(Forge && Type!=ENightPopup::Production)Forge->Studying=Forge->Screening=false;
    Edit(ENightEdit::None);
    if(Modal==ENightPopup::Name){AliasEdit=Book->SafeName();Edit(ENightEdit::Name);SelectingAll=true;}
    if(Modal==ENightPopup::Prompt)Edit(ENightEdit::Prompt);
    Focus();
}
void ANightPilot::Edit(ENightEdit Field)
{
    Editing=Field;
    SelectingAll=false;
}
void ANightPilot::Scrub(float Fraction)
{
    Frozen=true;
    const int Trip=NightTravelLab::Kind(*StudioClip);
    float Duration=NightTravelLab::Duration(Trip);
    if(Trip<0 && Stage && Stage->Hero && Stage->Hero->Rig)
        if(auto* Track=Stage->Hero->Rig->Find(FName(*StudioClip)))Duration=Track->Duration;
    if(StudioClip==TEXT("fracture"))Duration=NightFracture::Duration;
    StudioTime=Duration*FMath::Min(.99999f,Fraction);
}
void ANightPilot::Step(int By)
{
    bool Studio=Screen==ENightScreen::Studio;
    if(!Studio && (InBattle() || Book->Committed() || (Service && Service->Locked())))return;
    auto Keys=Studio?LabCast():Book->Available();
    if(!Studio && Keys.Num()<=1)return;
    if(Keys.IsEmpty())return;
    int Index=Keys.Find(Studio?StudioKey:Book->Selected);
    if(Index<0)Index=By<0?0:-1;
    FString Key=Keys[(Index+By+Keys.Num())%Keys.Num()];
    if(Studio)
    {
        StudioKey=Key;
        PinnedJoint=NAME_None;
        if(!UWardrobe::HasPair(Key)){TwoUp=false;StudioSource=0;}
    }
    else
    {
        Book->Select(Key);
        RosterChanged();
    }
}
void ANightPilot::RosterChanged()
{
    if(!Book)return;
    LastPlayerKey=Book->Selected;
    if(auto* State=StateOfPlay();State && State->Phase!=ENightPhase::Countdown && !State->OnIsland())Handshake();
    Flash=Time();
}
void ANightPilot::Ready()
{
    if(!Book || InBattle())return;
    if(Service && Service->Locked())
    {
        if(GetNetMode()==NM_Standalone){Service->Panel=0;Menu(ENightScreen::Network);}
        return;
    }
    if(Book->Selected.IsEmpty()){Invoke(TEXT("blend"));return;}
    auto* State=StateOfPlay();
    if(!State)return;
    if(!ReadyToStart())
    {
        Toast(TEXT("Waiting for the crew and their skins."));
        return;
    }
    if(IsHost())
    {
        Handshake();
        ServerStart();
    }
    else if(auto* Seat=State->FindSeat(Book->PlayerId))ServerReady(!Seat->Ready);
}
void ANightPilot::Connect(bool Hosting)
{
    if(!Book || Book->Committed() || (Service && Service->Locked()))return;
    if(GetNetMode()!=NM_Standalone)return;
    if(Hosting)
    {
        Book->Write();
        UGameplayStatics::OpenLevel(this,FName(TEXT("/Engine/Maps/Entry")),true,TEXT("listen"));
        return;
    }
    auto Address=NightRules::CleanIP(JoinIP);
    if(Address.IsEmpty())
    {
        Toast(TEXT("Enter the host’s IPv4 address."));
        return;
    }
    Book->LastHost=Address;
    Book->Write();
    Edit(ENightEdit::None);
    Toast(TEXT("Connecting to ")+Address,9.f);
    ClientTravel(Address+FString::Printf(TEXT(":%d"),NightRules::Port),TRAVEL_Absolute);
}
void ANightPilot::ExitRoom()
{
    if(Service && Service->Matched()){Service->EndSession(true);return;}
    if(Book->Committed())Book->Forfeit();
    UGameplayStatics::OpenLevel(this,FName(TEXT("/Engine/Maps/Entry")),true,TEXT(""));
}

void ANightPilot::Navigation(const FKey& K)
{
    if(Screen==ENightScreen::Result)
    {
        if(K==EKeys::Tab)Invoke(TEXT("report"));
        if(K==EKeys::Enter)Invoke(TEXT("home"));
        if(K==EKeys::SpaceBar)Invoke(TEXT("spectate"));
        return;
    }
    if(StateOfPlay() && StateOfPlay()->Phase==ENightPhase::Countdown)return;
    if(K==EKeys::Left || K==EKeys::A)Step(-1);
    if(K==EKeys::Right || K==EKeys::D)Step(1);
    if(Screen==ENightScreen::Studio)
    {
        if(K==EKeys::SpaceBar)Invoke(TEXT("pause"));
        if(K==EKeys::F)Invoke(TEXT("fullstage"));
        if(K==EKeys::Zero || K==EKeys::X){
            if(StudioGroup==3)Invoke(TEXT("skidtool"));
            else {StudioGroup=1;Invoke(TEXT("clip.swing"));}
        }
        if(K==EKeys::V)Invoke(StudioClip==TEXT("swing")?TEXT("surface"):StudioClip==TEXT("drive")?TEXT("routine"):TEXT("canopy"));
        if(K==EKeys::H)Invoke(TEXT("zones"));
        if(K==EKeys::J)Invoke(TEXT("joints"));
        if(K==EKeys::G && !TwoUp)Invoke(FString::Printf(TEXT("lens.%d"),(StudioLens+1)%4));
        if(Zones && K==EKeys::Q)Invoke(TEXT("probe_prev"));
        if(Zones && K==EKeys::E)Invoke(TEXT("probe_next"));
        if(K==EKeys::B)Invoke(TEXT("compare"));
        if(K==EKeys::R)Invoke(TEXT("resetcam"));
        if(K==EKeys::MouseScrollUp)Dolly=FMath::Min(StudioLens?2.27f:3.15f,Dolly*1.099f);
        if(K==EKeys::MouseScrollDown)Dolly=FMath::Max(.71f,Dolly/1.099f);
        if(K==EKeys::Comma || K==EKeys::Period)
        {
            Frozen=true;
            StudioTime=FMath::Max(0.f,StudioTime+(K==EKeys::Comma?-1.f:1.f)/60.f);
        }
    }
    else
    {
        if(K==EKeys::Enter && (Screen==ENightScreen::Play || Screen==ENightScreen::Room))Ready();
        if(K==EKeys::L)Invoke(TEXT("locker"));
        if(K==EKeys::Tab && CanUseMotionLab())Invoke(TEXT("studio"));
        if(K==EKeys::B)Invoke(TEXT("blend"));
    }
}

void ANightPilot::Prompt()
{
    if(!Book || !Forge || InBattle())return;
    if(Forge->Busy()){Toast(TEXT("A character is already in production."));return;}
    FString Clean=UNightBook::Clean(Draft,240);
    if(Service && !UNightForge::Local())
    {
        if(!Service->SignedIn())
        {
            Service->PromptAfterLink=true;
            Menu(ENightScreen::Network);
            Service->Panel=0;
            Service->Link();
        }
        else if(!Service->LocalGame())Service->OpenStudio(Clean);
        else if(Service->CurrentJob()){Menu(ENightScreen::Network);Service->Panel=3;}
        else if(Clean.Len()>=3)Service->Create(Clean);
        else Popup(ENightPopup::Prompt);
        return;
    }
    if(Clean.Len()<3){Popup(ENightPopup::Prompt);return;}
    if(Forge->Begin(*Book,Clean))
    {
        Popup(ENightPopup::None);
        Toast(TEXT("Sent to Sabin. Play a match while it works."));
    }
    else Toast(Forge->Error);
}
void ANightPilot::Invoke(FString Tag)
{
    if(!Book || Tag.IsEmpty())return;
    auto* State=StateOfPlay();
    if(!State)return;
    if(State->Phase==ENightPhase::Countdown)
    {
        if(Tag==TEXT("drop.reset"))Signal(FVector2D::ZeroVector,true);
        return;
    }
    if(!Tag.StartsWith(TEXT("level.")) && Tag!=TEXT("timeline"))
    {
        const bool Exit=Tag==TEXT("back") || Tag==TEXT("home");
        const bool Small=Tag.StartsWith(TEXT("clip.")) || Tag==TEXT("rate") || Tag==TEXT("pause");
        GetWorld()->GetSubsystem<UNightSound>()->Play(Exit?"Back":Small?"Tap":"Click",Small?.097f:.154f);
    }
    if((Patch && Patch->Installing) || (Service && Service->Updating()))return;
    if(Tag==TEXT("patch") && Patch && State->Phase==ENightPhase::Lobby && Screen==ENightScreen::Play && GetNetMode()==NM_Standalone)
    {
        if(Patch->Manual())
        {
            FPlatformProcess::LaunchURL(TEXT("https://promptknight.fun/"),nullptr,nullptr);
            return;
        }
        if(Service)Service->RestartForUpdate();
        return;
    }
    if(HostingOnly && Modal==ENightPopup::None)
    {
        if(Tag==TEXT("options") || Tag==TEXT("back"))Popup(ENightPopup::Options);
        return;
    }
    if(Service && Tag.StartsWith(TEXT("net.")) && Service->Handle(Tag))return;
    if(Service && Service->Locked())
    {
        if(Tag==TEXT("practice") || Tag==TEXT("rename") || Tag==TEXT("savename") ||
            Tag.StartsWith(TEXT("wear.")) || Tag==TEXT("blend"))
        {
            Toast(TEXT("Leave matchmaking to change skins or start practice."));
            return;
        }
        if(Service->Matched() && (Tag==TEXT("play") || Tag==TEXT("locker") || Tag==TEXT("studio")))return;
    }
    if(Modal==ENightPopup::Video)
    {
        if(DisplayOptions.Waiting())
        {
            if(Tag==TEXT("video.keep"))
            {
                DisplayOptions.Keep();
                Popup(ENightPopup::Options);
            }
            else if(Tag==TEXT("back") || Tag==TEXT("close") || Tag==TEXT("video.undo"))DisplayOptions.Restore();
        }
        else if(Tag==TEXT("back") || Tag==TEXT("close"))Popup(ENightPopup::Options);
        else if(Tag==TEXT("video.apply"))
        {
            if(DisplayOptions.Try())Popup(ENightPopup::Options);
        }
        else DisplayOptions.Pick(Tag);
        return;
    }
    if(Tag==TEXT("logs") && Modal==ENightPopup::Options)
    {
        if(!NightDiagnostics::Reveal())Toast(TEXT("Couldn’t open the local log folder."));
        return;
    }
    if(Tag==TEXT("video") && Modal==ENightPopup::Options){Popup(ENightPopup::Video);return;}
    if(Tag==TEXT("back"))
    {
        if(Modal==ENightPopup::Production && Forge->Studying){Forge->Studying=false;return;}
        if(Modal==ENightPopup::Production && Forge->Screening){Forge->Screening=false;return;}
        if(Modal==ENightPopup::None && FullStage){FullStage=false;return;}
        if(Modal==ENightPopup::Options || Modal==ENightPopup::Help || Modal==ENightPopup::Depart)
        {
            Popup(InBattle() && Position==0 && !SquadWatching?ENightPopup::Pause:ENightPopup::None);
            return;
        }
        if(Modal!=ENightPopup::None){Popup(ENightPopup::None);return;}
        if(MiniHeld || InputMap || TabMap || InventoryHeld)
        {
            Pointer(false);
            MiniHeld=InputMap=TabMap=InventoryHeld=false;
            Focus();
            return;
        }
        if(Screen==ENightScreen::Result){Invoke(ShowReport?TEXT("report"):TEXT("home"));return;}
        if(Screen==ENightScreen::Field)
        {
            if(Service && Service->Observing())Service->EndSession(true);
            else if(SquadWatching){if(CanLeaveEarly())Popup(ENightPopup::Depart);}
            else if(Watching){Watching=false;Menu(ENightScreen::Result);}
            else Popup(ENightPopup::Pause);
            return;
        }
        if(Screen==ENightScreen::Network && Service)
        {
            if(Service->SquadsOpen){Service->SquadsOpen=false;Service->MovingMember.Reset();return;}
            if(Service->Panel!=0){Service->Panel=0;Edit(ENightEdit::None);return;}
            if(Service->Matched())return;
        }
        if(Screen==ENightScreen::Profile)
        {
            auto Dest=BeforeProfile;
            if(State->InRoom() && (Dest==ENightScreen::Play || Dest==ENightScreen::Network))Dest=ENightScreen::Room;
            if((Dest==ENightScreen::Studio && !CanUseMotionLab()) || (Dest==ENightScreen::Room && !State->InRoom()))
                Dest=State->InRoom()?ENightScreen::Room:ENightScreen::Play;
            Menu(Dest);
            return;
        }
        if(Screen==ENightScreen::Play){Popup(ENightPopup::Options);return;}
        if(Screen==ENightScreen::Room){Popup(ENightPopup::Depart);return;}
        Menu(State->InRoom()?ENightScreen::Room:ENightScreen::Play);
        return;
    }
    if(Tag==TEXT("close"))Popup(ENightPopup::None);
    else if(Tag==TEXT("options"))Popup(ENightPopup::Options);
    else if(Tag==TEXT("help"))Popup(ENightPopup::Help);
    else if(Tag==TEXT("rename"))
    {
        if(!Service || !Service->SignedIn())Popup(ENightPopup::Name);
    }
    else if(Tag==TEXT("namebox"))Edit(ENightEdit::Name);
    else if(Tag==TEXT("savename"))
    {
        if(Service && Service->SignedIn())return;
        Book->Alias=UNightBook::Clean(AliasEdit,18);
        Book->Alias=Book->SafeName();
        Book->Write();
        RosterChanged();
        Popup(ENightPopup::None);
    }
    else if(Tag==TEXT("mute.blur"))
    {
        // The engine applies this on the next platform focus change.
        // Keep this machine setting independent of account and mixer gains.
        FApp::SetUnfocusedVolumeMultiplier(FApp::GetUnfocusedVolumeMultiplier()>0.f?0.f:1.f);
        GConfig->Flush(false,GEngineIni);
    }
    else if(Tag==TEXT("invert"))Book->Invert=!Book->Invert;
    else if(Tag==TEXT("shake"))Book->Shake=!Book->Shake;
    else if(Tag==TEXT("slopes"))Book->FollowSlope=!Book->FollowSlope;
    else if(Tag==TEXT("hints"))Book->ShowHints=!Book->ShowHints;
    else if(Tag==TEXT("resume"))Popup(ENightPopup::None);
    else if(Tag==TEXT("leave"))Popup(ENightPopup::Depart);
    else if(Tag==TEXT("quitround"))
    {
        if(CanLeaveEarly())RequestRetirement();
        else if(Service && Service->Matched() && InBattle() && Fighter() && Fighter()->Alive() && !MatchTicket.IsEmpty())
        {
            if(!LeavingEarly)
            {
                LeavingEarly=true;
                ServerDepart(MatchTicket);
            }
        }
        else if(GetNetMode()!=NM_Standalone)ExitRoom();
        else if(InBattle())ServerLeave();
        else UKismetSystemLibrary::QuitGame(GetWorld(),this,EQuitPreference::Quit,false);
    }
    else if(Tag==TEXT("report") && Screen==ENightScreen::Result && !ReportRows.IsEmpty())
        ShowReport=!ShowReport;
    else if(Tag==TEXT("home"))
    {
        if(CanLeaveEarly())RequestRetirement();
        else if(Service && Service->Matched() && (State->Phase==ENightPhase::Results || !IsHost()))Service->EndSession(true);
        else if(IsHost() && (GetNetMode()==NM_Standalone || State->Phase==ENightPhase::Results))ServerLeave();
        else if(IsHost() && InBattle())Invoke(TEXT("spectate"));
        else if(!IsHost() && InBattle())ExitRoom();
        else Menu(ENightScreen::Play);
    }
    else if(Tag==TEXT("spectate"))
    {
        if(State->Phase==ENightPhase::Results)return;
        Watching=true;
        Spectating.Reset();
        Watch(1);
        Menu(ENightScreen::Field);
    }
    else if(Tag==TEXT("remove_mark")){Signal(FVector2D::ZeroVector,true);}
    else if(State->Practice && InputMap && GetNetMode()==NM_Standalone &&
            (Tag.StartsWith(TEXT("fort.")) || Tag==TEXT("visit_mark") || Tag==TEXT("visit_car") ||
             Tag==TEXT("visit_runner") || Tag==TEXT("visit_rover") || Tag==TEXT("wall_run") || Tag==TEXT("roof_jump") ||
             Tag==TEXT("pass_up") || Tag==TEXT("pass_down") || Tag==TEXT("rain")))
    {
        if(auto* Host=GetWorld()->GetAuthGameMode<ANightMode>())
        {
            if(Tag==TEXT("rain"))Host->Weather(this,!State->PracticeRain);
            else
            {
                const int Destination=Tag==TEXT("visit_car")?NightDestinations::Garage:
                    Tag==TEXT("visit_runner")?NightDestinations::Runner:
                    Tag==TEXT("visit_rover")?NightDestinations::Rover:
                    Tag==TEXT("wall_run")?NightDestinations::WallRun:
                    Tag==TEXT("roof_jump")?NightDestinations::RoofJump:
                    Tag==TEXT("pass_up")?NightDestinations::SnowDrive:
                    Tag==TEXT("pass_down")?NightDestinations::SnowSlide:
                    Tag==TEXT("visit_mark")?NightDestinations::Waypoint:FCString::Atoi(*Tag.Mid(5));
                if(!Host->Visit(this,Destination))return;
                Blur();
            }
            InputMap=TabMap=false;
            Focus();
        }
    }
    else if(InBattle())return;
    else if(Tag==TEXT("play"))Menu(State->InRoom()?ENightScreen::Room:ENightScreen::Play);
    else if(Tag==TEXT("trialfirst"))Toast(TEXT("Play your waiting trial before drawing a random skin."));
    else if(Tag==TEXT("profile"))
    {
        if(Screen==ENightScreen::Profile || HostingOnly || (Service && Service->Matched()))return;
        BeforeProfile=Screen;
        ProfilePage=0;
        Menu(ENightScreen::Profile);
        if(Service && Service->SignedIn())Service->Refresh();
    }
    else if(Tag==TEXT("room_prev") && Screen==ENightScreen::Room)RoomPage=FMath::Max(0,RoomPage-1);
    else if(Tag==TEXT("room_next") && Screen==ENightScreen::Room)++RoomPage;
    else if(Tag==TEXT("profile_prev") && Screen==ENightScreen::Profile)ProfilePage=FMath::Max(0,ProfilePage-1);
    else if(Tag==TEXT("profile_next") && Screen==ENightScreen::Profile)++ProfilePage;
    else if(Tag==TEXT("profile_history") && Screen==ENightScreen::Profile)
    {
        LockerTab=2;
        LockerPage=0;
        Menu(ENightScreen::Locker);
    }
    else if(Tag==TEXT("locker")){LockerTab=LockerPage=0;Menu(ENightScreen::Locker);}
    else if(Tag==TEXT("owned")){LockerTab=1;LockerPage=0;}
    else if(Tag==TEXT("available")){LockerTab=0;LockerPage=0;}
    else if(Tag==TEXT("records")){LockerTab=2;LockerPage=0;}
    else if(Tag==TEXT("locker_next"))++LockerPage;
    else if(Tag==TEXT("locker_prev"))LockerPage=FMath::Max(0,LockerPage-1);
    else if(Tag==TEXT("studio"))
    {
        if(!CanUseMotionLab())return;
        StudioKey=Book->Selected.IsEmpty()?TEXT("sol"):Book->Selected;
        StudioSource=0;
        TwoUp=Frozen=false;
        StudioTime=0;
        StudioRate=1;
        Dolly=1;
        Orbit=29;
        Tilt=6;
        Menu(ENightScreen::Studio);
        if(Service && Service->MayUseLab())Service->RefreshLab();
        if(NightTravelLab::Kind(*StudioClip)>=0)Invoke(TEXT("resetcam"));
    }
    else if(Tag==TEXT("lan"))
    {
        if(Service){Service->Panel=0;Service->Refresh();}
        Menu(State->InRoom()?ENightScreen::Room:ENightScreen::Network);
    }
    else if(Tag==TEXT("address"))Edit(ENightEdit::Address);
    else if(Tag==TEXT("join"))Connect(false);
    else if(Tag==TEXT("host"))Connect(true);
    else if(Tag==TEXT("practice"))
    {
        if(GetNetMode()!=NM_Standalone || Screen!=ENightScreen::Play || !ReadyToStart())return;
        Handshake();
        if(auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();Host && Requested==Book->Selected)
            Host->Start(this,true);
    }
    else if(Tag==TEXT("ready"))Ready();
    else if(Tag==TEXT("next"))Step(1);
    else if(Tag==TEXT("prev"))Step(-1);
    else if(Tag==TEXT("prompt"))Popup(ENightPopup::Prompt);
    else if(Tag==TEXT("text"))Edit(ENightEdit::Prompt);
    else if(Tag==TEXT("make"))Prompt();
    else if(Tag==TEXT("inspect3d") && Modal==ENightPopup::Production && Forge->SampleRig)
    {
        Forge->Studying=true;
        Forge->ResetView();
    }
    else if(Tag==TEXT("spin") && Forge->Studying)Forge->Orbiting=!Forge->Orbiting;
    else if(Tag==TEXT("resetfit") && Forge->Studying)Forge->ResetView();
    else if(Tag.StartsWith(TEXT("fit.")) && Forge->Studying)
        Forge->StudyStyle=FMath::Clamp(FCString::Atoi(*Tag.Mid(4)),0,2);
    else if(Tag==TEXT("working") && Forge->Busy())Popup(ENightPopup::Production);
    else if(Tag==TEXT("watchtake") && Modal==ENightPopup::Production && Forge->Take)
    {
        Forge->Screening=true;
        if(!Forge->Camera)Forge->Camera=2;
    }
    else if(Tag==TEXT("latest") && Forge->Screening)Forge->RefreshTake();
    else if(Tag==TEXT("previewspeed") && Forge->Screening)
        Forge->Playback=Forge->Playback>.8f?.5f:Forge->Playback>.4f?.25f:1.f;
    else if(Tag==TEXT("prevframe") && Forge->Screening)Forge->Seek(Forge->Frame()-1);
    else if(Tag==TEXT("nextframe") && Forge->Screening)Forge->Seek(Forge->Frame()+1);
    else if(Tag==TEXT("footage") && Modal==ENightPopup::Production && Forge->Take && Forge->Camera)
        Forge->TakePaused=!Forge->TakePaused;
    else if(Tag.StartsWith(TEXT("viewtake.")) && Modal==ENightPopup::Production)
        Forge->Camera=FMath::Clamp(FCString::Atoi(*Tag.Mid(9)),0,2);
    else if(Tag==TEXT("dismiss"))Forge->Dismiss(*Book);
    else if(Tag==TEXT("blend"))
    {
        if(Service && Service->SignedIn() && Service->LocalGame()){Service->DrawSkin();return;}
        const bool WasDraw=Book->Selected==Book->Assigned();
        if(Book->Draw())
        {
            if(!WasDraw)Toast(TEXT("Your draw   /   ")+Book->Title(Book->Selected));
            RosterChanged();
        }
        else Toast(TEXT("No skins in the Blender yet."));
    }
    else if(Tag.StartsWith(TEXT("wear.")))
    {
        const auto* Skin=Book->Find(Tag.Mid(5));
        if(Skin && Skin->Kept() && !Book->Committed() && !(Service && Service->Locked()))
        {
            Book->Select(Skin->Key);
            RosterChanged();
        }
    }
    else if(Tag==TEXT("catalog") && Screen==ENightScreen::Studio && CanUseMotionLab())
    {
        CatalogPage=0;
        Popup(ENightPopup::Catalog);
    }
    else if(Modal==ENightPopup::Catalog && Tag==TEXT("catnext"))
        CatalogPage=FMath::Min(CatalogPage+1,FMath::Max(0,LabCast().Num()-1)/CatalogSize);
    else if(Modal==ENightPopup::Catalog && Tag==TEXT("catprev"))
        CatalogPage=FMath::Max(0,CatalogPage-1);
    else if(Tag.StartsWith(TEXT("star.")) && Screen==ENightScreen::Studio && CanUseMotionLab())
    {
        if(!LabCast().Contains(Tag.Mid(5)))return;
        if(Modal==ENightPopup::Catalog)Popup(ENightPopup::None);
        StudioKey=Tag.Mid(5);
        StudioTime=0.f;
        PinnedJoint=NAME_None;
        if(!UWardrobe::HasPair(StudioKey)){TwoUp=false;StudioSource=0;}
    }
    else if(Tag==TEXT("resetcam"))
    {
        const int Trip=NightTravelLab::Kind(*StudioClip);
        Orbit=NightTravelLab::Pull(Trip)?104:Trip==NightTravelLab::Buggy?59:Trip>=0?68:26;
        Tilt=Trip==NightTravelLab::Buggy?17:Trip>=0?9:6;
        Dolly=1;
        StudioLens=0;
    }
    else if(Tag.StartsWith(TEXT("lens.")) && !TwoUp && Screen==ENightScreen::Studio)
    {
        StudioLens=FMath::Clamp(FCString::Atoi(*Tag.Mid(5)),0,3);
        if(StudioLens==2 && LabGlider && StudioClip==TEXT("glide") && !Zones){Orbit=144;Tilt=18;}
        Dolly=1;
    }
    else if(Tag==TEXT("fullstage"))FullStage=!FullStage;
    else if(Tag==TEXT("routine") && Screen==ENightScreen::Studio && StudioClip==TEXT("drive"))
    {
        StudioRoutine=(StudioRoutine+1)%8;
        StudioTime=0;
        Frozen=false;
    }
    else if(Tag==TEXT("surface") && Screen==ENightScreen::Studio && StudioClip==TEXT("swing"))
    {
        // Keep the selected frame and lens as the target changes.
        MalletTarget=(MalletTarget+1)%FNightDrive::MalletTargets;
    }
    else if(Tag==TEXT("canopy") && Screen==ENightScreen::Studio && StudioClip==TEXT("glide") && !Zones)
    {
        LabGlider=!LabGlider;
        StudioLens=0;
    }
    else if(Tag==TEXT("zones") && Screen==ENightScreen::Studio)
    {
        InspectGun=StudioGun;
        Zones=!Zones;
        Joints=false;
        PinnedJoint=NAME_None;
    }
    else if(Tag==TEXT("joints") && Screen==ENightScreen::Studio)
    {
        Joints=!Joints;
        PinnedJoint=NAME_None;
        Zones=false;
    }
    else if(Tag==TEXT("probe_prev"))InspectGun=(InspectGun+4)%5;
    else if(Tag==TEXT("probe_next"))InspectGun=(InspectGun+1)%5;
    else if(Tag==TEXT("pause"))
    {
        if(Frozen && Stage && Stage->Hero && Stage->Hero->Rig)
            if(const auto* Clip=Stage->Hero->Rig->Find(FName(*StudioClip)))
                if(!Clip->Loop && StudioTime>=Clip->Duration-.001f)StudioTime=0;
        Frozen=!Frozen;
    }
    else if(Tag==TEXT("restart")){StudioTime=0;Frozen=false;}
    else if(Tag==TEXT("rate"))StudioRate=StudioRate>=1.f?.25f:StudioRate==.25f?.5f:1.f;
    else if(Tag==TEXT("compare") && UWardrobe::HasPair(StudioKey)){TwoUp=!TwoUp;StudioSource=0;Dolly=1;StudioLens=0;}
    else if(Tag==TEXT("local") || Tag==TEXT("meshy")){TwoUp=false;StudioSource=Tag==TEXT("meshy")?2:1;}
    else if(Tag==TEXT("mallet") && Screen==ENightScreen::Studio)Invoke(TEXT("clip.swing"));
    else if(Tag.StartsWith(TEXT("fracture.")) && Screen==ENightScreen::Studio && StudioClip==TEXT("fracture"))
    {
        StudioTime=NightFracture::Marks[FMath::Clamp(FCString::Atoi(*Tag.Mid(9)),0,2)];
        Frozen=true;
        Zones=false;
    }
    else if(Tag.StartsWith(TEXT("strike.")) && Screen==ENightScreen::Studio)
    {
        StudioClip=TEXT("swing");
        StudioTime=FNightDrive::MalletMark(FCString::Atoi(*Tag.Mid(7)));
        StudioGroup=1;
        Frozen=true;
    }
    else if(Tag.StartsWith(TEXT("tripmark.")))
    {
        const int Trip=NightTravelLab::Kind(*StudioClip);
        if(Trip>=0)
        {
            StudioTime=NightTravelLab::Mark(Trip,FCString::Atoi(*Tag.Mid(9)));
            Frozen=true;
        }
    }
    else if(Tag==TEXT("skidtool"))
    {
        if(StudioClip==TEXT("slide"))StudioClip=TEXT("slide_hammer");
        else if(StudioClip!=TEXT("slide_hammer"))Invoke(TEXT("clip.slide_hammer"));
    }
    else if(Tag.StartsWith(TEXT("clip.")))
    {
        const int Prev=NightTravelLab::Kind(*StudioClip);
        StudioClip=Tag.Mid(5);
        if(StudioClip==TEXT("fracture")){Zones=Joints=false;StudioLens=0;Dolly=1.f;}
        StudioTime=0;
        Frozen=false;
        const int Trip=NightTravelLab::Kind(*StudioClip);
        if(Trip!=Prev && (Prev<0 || Trip<0 || NightTravelLab::Pull(Trip)!=NightTravelLab::Pull(Prev) ||
            Trip==NightTravelLab::Buggy || Prev==NightTravelLab::Buggy))Invoke(TEXT("resetcam"));
    }
    else if(Tag.StartsWith(TEXT("group."))){StudioGroup=FCString::Atoi(*Tag.Mid(6));StudioPage=0;}
    else if(Tag.StartsWith(TEXT("gun.")))SetGun(FCString::Atoi(*Tag.Mid(4)));
    else if(Tag.StartsWith(TEXT("finish.")) && Screen==ENightScreen::Studio && StudioGroup==1)
    {
        StudioTier=FMath::Clamp(FCString::Atoi(*Tag.Mid(7)),0,NightRules::MaxTier);
        // A visitor can sample a finish right after opening the Gear tab.
        if(Stage && Stage->Hero && Stage->Hero->PropId()<0 && StudioClip!=TEXT("drive"))SetGun(StudioGun);
    }
    else if(Tag==TEXT("moreclips"))StudioPage=1-StudioPage;
    else if(Tag==TEXT("front")){Orbit=0;Tilt=2;}
    else if(Tag==TEXT("side")){Orbit=90;Tilt=4;}
    else if(Tag==TEXT("rear")){Orbit=180;Tilt=6;}
}
