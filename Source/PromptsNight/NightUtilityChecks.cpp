#include "NightPilot.h"
#if !UE_BUILD_SHIPPING
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightMode.h"
#include "NightOrchard.h"
#include "NightUse.h"
#include "InputKeyEventArgs.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    void Input(ANightPilot& Pilot,FKey Key,EInputEvent Event)
    {
        FInputKeyEventArgs Args{};
        Args.Key=Key;Args.Event=Event;
        Args.AmountDepressed=Event==IE_Released?0.f:1.f;
        Pilot.InputKey(Args);
    }
    void Tap(ANightPilot& Pilot,FKey Key)
    {
        Input(Pilot,Key,IE_Pressed);
        Input(Pilot,Key,IE_Released);
    }
    void Fail(const TCHAR* Why)
    {
        UE_LOG(LogTemp,Error,TEXT("Utility failed %s"),Why);
        FPlatformMisc::RequestExitWithStatus(false,22);
    }

    // Use the same keyboard, mouse, gravity and collision as normal play.
    // No movement or launch state is set after the initial staging.
    void Traverse(ANightPilot& Pilot,ANightFighter& Hero,int Frame,
        TFunctionRef<void(const TCHAR*)> Capture)
    {
        static FVector Start;
        static double Peak=0;
        static int Launched=0;
        static bool Protected=false;
        auto* Move=Hero.GetCharacterMovement();
        float Bearing=0;
        FParse::Value(FCommandLine::Get(),TEXT("NightBearing="),Bearing);
        int Interval=46;
        FParse::Value(FCommandLine::Get(),TEXT("NightInterval="),Interval);
        int Count=FNightFruit::Bunch;
        FParse::Value(FCommandLine::Get(),TEXT("NightBoosts="),Count);
        if(!FApp::UseFixedTimeStep() || Count<1 || Count>FNightFruit::Bunch || Interval<10 || Interval>90)
            return Fail(TEXT("use -NightFly, 1-3 boosts and 10-90 ticks between clicks"));
        // Nominal cues are at 30 Hz. Scale each to the actual engine tick
        // so a higher rate tests the same inputs and elapsed time.
        const double Rate=1./(FApp::GetFixedDeltaTime()*30.);
        auto Cue=[&](int Tick){return FMath::RoundToInt(Tick*Rate);};
        auto Click=[&](int Index){return Cue(26+Interval*Index);};
        const auto Look=FRotator(-77,Bearing,0);
        static const bool Film=FParse::Param(FCommandLine::Get(),TEXT("NightChainFilm"));
        static int Landed=INDEX_NONE;
        if(Film)
        {
            double Nearest=1000.;
            for(int I=0;I<Count;++I)Nearest=FMath::Min(Nearest,FMath::Abs(Frame-Click(I))/Rate);
            const double Tilt=FMath::Lerp(-77.,-18.,FMath::SmoothStep(1.,10.,Nearest));
            Pilot.SetControlRotation(FRotator(Tilt,Bearing,0));
            Capture(*FString::Printf(TEXT("chain%04d"),Frame));
            if(Landed!=INDEX_NONE)
            {
                if(Frame>=Landed+Cue(25))FPlatformMisc::RequestExit(false);
                return;
            }
        }
        if(Frame==0)
        {
            for(int I=1;I<=Count;++I)Hero.FruitBag.Add(FNightFruit::BounceFlag+I*16);
            Hero.SyncStacks();
            if(!Film)Pilot.SetControlRotation(Look);
            Tap(Pilot,EKeys::Five);
            Input(Pilot,EKeys::W,IE_Pressed);
            Input(Pilot,EKeys::LeftShift,IE_Pressed);
        }
        if(Frame==Cue(20))
        {
            if(!Move->IsMovingOnGround() || Hero.HeldStack!=Hero.BounceStack)return Fail(TEXT("run-up"));
            Start=Hero.GetActorLocation();
            Input(Pilot,EKeys::SpaceBar,IE_Pressed);
        }
        if(Frame==Cue(24))Input(Pilot,EKeys::SpaceBar,IE_Released);
        if(Frame<Cue(24))return;
        const auto Here=Hero.GetActorLocation();
        const double Travel=FVector::Dist2D(Here,Start)*.01;
        const double Height=(Here.Z-Start.Z)*.01;
        Peak=FMath::Max(Height,Peak);
        if(Launched<Count && Frame==Click(Launched))
        {
            if(!Move->IsFalling() || (Launched && !Hero.CableJump))return Fail(TEXT("landed before chain"));
            Pilot.SetControlRotation(Look);
            Tap(Pilot,EKeys::LeftMouseButton);
            ++Launched;
            UE_LOG(LogTemp,Display,TEXT("Utility chain click=%d distance=%.2f height=%.2f velocity=%.1f remaining=%d"),
                Launched,Travel,Height,Move->Velocity.Z,Hero.FruitBag.Num());
            if(Hero.FruitBag.Num()!=Count-Launched || (Launched<Count && Hero.HeldStack!=Hero.BounceStack))
                return Fail(TEXT("chain receipt"));
        }
        if(Launched && Frame==Click(Launched-1)+Cue(4))
        {
            if(!Hero.CableJump || Move->Velocity.Z<900. || Move->Velocity.Size2D()>2250.)return Fail(TEXT("chain impulse"));
            Protected=true;
            if(!Film)
            {
                Pilot.SetControlRotation(FRotator(-20,Bearing,0));
                Capture(*FString::Printf(TEXT("Boost%d"),Launched));
            }
        }
        if(Protected && Move->IsMovingOnGround())
        {
            UE_LOG(LogTemp,Display,TEXT("Utility landing frame=%d clicks=%d travel=%.2f peak=%.2f hp=%d shield=%d"),
                Frame,Launched,Travel,Peak,Hero.Health,Hero.Shield);
            if(Hero.CableJump || Hero.Health!=100 || Hero.Shield!=100 || Launched!=Count ||
                Hero.HoldingSupply() || Hero.ActiveRow()!=NightRules::Rifle || Travel<20.*Count)return Fail(TEXT("chain landing"));
            UE_LOG(LogTemp,Display,TEXT("Utility traversal passed"));
            Landed=Frame;
            if(!Film)FPlatformMisc::RequestExit(false);
        }
        if(Frame>Cue(390))return Fail(TEXT("no landing"));
    }
}

// Extend the network boss fight with actual owner input, starting with a
// ground shell and ending with the third airborne activation.
void NightGuestChain(ANightPilot& Pilot,ANightFighter& Hero,float Age,TFunctionRef<void(const TCHAR*)> Capture)
{
    static int Step=0;
    static float Since=0;
    if(Age<1.8f)return;
    const float Elapsed=Age-Since;
    switch(Step)
    {
        case 0:
            if(Hero.Shield!=50 || Hero.SupplyAt(4)!=-3 || !FNightUse(Hero).Item)return;
            Tap(Pilot,EKeys::E);
            break;
        case 1:
            // Select and click on the first frame the item reaches the guest.
            if(Hero.Shells!=1)return;
            UE_LOG(LogTemp,Display,TEXT("Hunt crew shell received seconds=%.3f"),Elapsed);
            if(Hero.Shield!=50 || Hero.StackAt(3)!=Hero.ShellStack)return Fail(TEXT("guest shell auto-used"));
            Tap(Pilot,EKeys::Four);
            Tap(Pilot,EKeys::LeftMouseButton);
            break;
        case 2:
            if(Hero.Shield!=100 || Hero.Shells!=0 || Elapsed<.65f)return;
            UE_LOG(LogTemp,Display,TEXT("Hunt crew guest shell clicked"));
            Tap(Pilot,EKeys::Five);
            Input(Pilot,EKeys::W,IE_Pressed);
            Input(Pilot,EKeys::SpaceBar,IE_Pressed);
            break;
        case 3:
            if(Elapsed<.17f)return;
            Input(Pilot,EKeys::SpaceBar,IE_Released);
            if(!Hero.GetCharacterMovement()->IsFalling())return Fail(TEXT("guest jump"));
            Tap(Pilot,EKeys::LeftMouseButton);
            UE_LOG(LogTemp,Display,TEXT("Hunt crew guest threw"));
            break;
        case 4:
        case 5:
            if(Elapsed<1.5f)return;
            if(!Hero.CableJump || !Hero.GetCharacterMovement()->IsFalling() || Hero.FruitBag.Num()!=6-Step)
                return Fail(TEXT("guest chain interrupted"));
            Tap(Pilot,EKeys::LeftMouseButton);
            UE_LOG(LogTemp,Display,TEXT("Hunt crew guest chained %d"),Step-2);
            if(Step==5)Capture(TEXT("Chained"));
            break;
        case 6:
            if(Elapsed<.5f)return;
            Input(Pilot,EKeys::W,IE_Released);
            break;
        default:return;
    }
    Since=Age;
    ++Step;
}

void NightUtilityChecks(ANightPilot& Pilot,ANightFighter& Hero,ANightMode& Mode,int Frame,
    TFunctionRef<void(const TCHAR*)> Capture)
{
    using namespace NightRules;
    if(Frame==0)
    {
        for(auto& S:Hero.Gear)S.Equipped=S.Type==Rifle;
        Hero.Gun=Rifle;
        Hero.Health=Hero.Shield=100;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightChain")))
        return Traverse(Pilot,Hero,Frame,Capture);

    static TWeakObjectPtr<ANightSupply> Loot;
    static FVector Floor;
    auto Press=[&](FKey K){Tap(Pilot,K);};
    auto Spawn=[&](int Kind){Loot=Mode.TestParcel(Floor+FVector(75,0,3),Kind);};
    auto* Move=Hero.GetCharacterMovement();
    if(Frame==0)
    {
        Floor=ANightIsland::At(7521,264,0);
        // Find a genuine chest roll, then isolate its parcel on level ground.
        for(auto& Entry:Mode.Chests)
        {
            auto* Box=Entry.Get();
            if(!IsValid(Box) || !Box->Closed() || Box->Socket<0)continue;
            Hero.SetActorLocation(Box->GetActorLocation()+Box->GetActorForwardVector()*115.+FVector(0,0,88.),false,nullptr,ETeleportType::TeleportPhysics);
            if(!Box->CanReach(Hero) || !Box->Open(&Hero))continue;
            auto* Parcel=Mode.Items.Last().Get();
            if(Parcel && Parcel->Kind==Armor){Loot=Parcel;break;}
        }
        if(!Loot.IsValid())return Fail(TEXT("missing chest shield"));
        Hero.SetActorLocation(Floor+FVector(0,0,100),false,nullptr,ETeleportType::TeleportPhysics);
        Move->StopMovementImmediately();
        Pilot.SetControlRotation(FRotator(-14,0,0));
    }
    if(Frame==48)
    {
        if(!Loot.IsValid() || Loot->InFlight())return Fail(TEXT("in flight"));
        Loot->SetActorLocation(Floor+FVector(80,0,3));
    }
    if(Frame==54)Capture(TEXT("PickShell"));
    if(Frame==60)
    {
        if(FNightUse(Hero).Item!=Loot.Get())return Fail(TEXT("shell prompt"));
        Press(EKeys::B);
        if(!Loot.IsValid() || Hero.Shells)return Fail(TEXT("wasted at full shield"));
        Press(EKeys::E);
        if(Loot.IsValid() || Hero.Shield!=100 || Hero.Shells!=1 || Hero.StackAt(4)!=Hero.ShellStack)
            return Fail(TEXT("pack chest shield"));
        Hero.Shield=30;
        Spawn(Armor);
    }
    if(Frame==66)Capture(TEXT("PickOrUse"));
    if(Frame==70)
    {
        Press(EKeys::E);
        if(Hero.Shells!=2 || Hero.Shield!=30 || Hero.QuickToken()!=Hero.ShellToken)return Fail(TEXT("second shell"));
        Press(EKeys::MouseScrollDown);
        if(Hero.HeldStack!=Hero.ShellStack || Hero.Shells!=2)return Fail(TEXT("wheel select"));
    }
    if(Frame==87)Capture(TEXT("ShellHand"));
    if(Frame==91)
    {
        Input(Pilot,EKeys::Tab,IE_Pressed);
        Press(EKeys::Left);
        if(Hero.ActiveRow()!=3 || Hero.StackAt(3)!=Hero.ShellStack)return Fail(TEXT("follow move"));
    }
    if(Frame==102)Capture(TEXT("ShellBag"));
    if(Frame==110)
    {
        Input(Pilot,EKeys::Tab,IE_Released);
        Input(Pilot,EKeys::LeftMouseButton,IE_Pressed);
        Input(Pilot,EKeys::LeftMouseButton,IE_Repeat);
        if(Hero.Shells!=1 || Hero.Shield!=80 || Hero.ActiveRow()!=3)return Fail(TEXT("apply"));
    }
    if(Frame==126)
    {
        Input(Pilot,EKeys::LeftMouseButton,IE_Released);
        if(Hero.Shells!=1 || Hero.Shield!=80 || Hero.Performance.Shots)return Fail(TEXT("held click"));
        Press(EKeys::Z);
        if(Hero.Shells || Hero.HoldingSupply() || Hero.Gun!=Rifle || Mode.Items.Last()->Kind!=Armor)
            return Fail(TEXT("drop active shell"));
        Loot=Mode.Items.Last().Get();
    }
    if(Frame==159)
    {
        if(!Loot.IsValid() || FNightUse(Hero).Item!=Loot.Get())return Fail(TEXT("dropped shell reach"));
        Press(EKeys::B);
        if(Hero.Shells || Hero.Shield!=100 || Loot.IsValid())return Fail(TEXT("direct shell"));
        Spawn(FNightFruit::FirstKind);
        Hero.Health=20;
    }
    if(Frame==170)Capture(TEXT("PickFruit"));
    if(Frame==175)
    {
        Press(EKeys::E);
        if(Loot.IsValid() || Hero.Health!=20 || Hero.FruitBag.Num()!=1)return Fail(TEXT("pack loose fruit"));
        Press(EKeys::Q);
        if(Hero.ActiveRow()!=4 || Hero.Health!=20)return Fail(TEXT("Q select"));
        Press(EKeys::LeftMouseButton);
        if(Hero.Health!=45 || Hero.HoldingSupply())return Fail(TEXT("immediate fruit click"));
        Spawn(Tonic);
    }
    if(Frame==204)
    {
        Press(EKeys::E);
        Press(EKeys::Five);
        if(Hero.Tonics!=1 || Hero.HealAt>=0 || Hero.HeldStack!=Hero.NectarStack)return Fail(TEXT("hold Nectar"));
        Press(EKeys::LeftMouseButton);
        if(Hero.HealAt<0)return Fail(TEXT("drink Nectar"));
    }
    if(Frame==278)
    {
        if(Hero.Tonics || Hero.Health!=100 || Hero.HoldingSupply())return Fail(TEXT("finish Nectar"));
        for(auto& S:Hero.Gear)S.Equipped=true;
        Hero.Health=39;Hero.Shield=38;
        Spawn(Armor);
    }
    if(Frame==290)Capture(TEXT("FullBag"));
    if(Frame==294)
    {
        Press(EKeys::E);
        if(!Loot.IsValid() || Hero.Shells || Hero.Shield!=38)return Fail(TEXT("sixth slot"));
        Press(EKeys::B);
        if(Hero.Shield!=88 || Loot.IsValid())return Fail(TEXT("direct with full bag"));
        Spawn(Tonic);
    }
    if(Frame==312)
    {
        Press(EKeys::B);
        if(!Loot.IsValid() || Hero.Tonics || Hero.Health!=39 || Hero.HealAt<0)return Fail(TEXT("direct Nectar timing"));
    }
    if(Frame==384)
    {
        if(Hero.Health!=94 || Loot.IsValid() || Hero.Tonics || Hero.Performance.Shots)return Fail(TEXT("direct Nectar"));
        Spawn(Tonic);
    }
    if(Frame==399)
    {
        Press(EKeys::B);
        if(!Loot.IsValid() || Hero.HealAt<0)return Fail(TEXT("begin interrupted Nectar"));
        Hero.SetActorLocation(Floor+FVector(-370,0,92),false,nullptr,ETeleportType::TeleportPhysics);
    }
    if(Frame==470)
    {
        if(!Loot.IsValid() || Hero.HealAt>=0 || Hero.Health!=94 || Hero.Tonics)return Fail(TEXT("walk away from Nectar"));
        Hero.SetActorLocation(Floor+FVector(0,0,92),false,nullptr,ETeleportType::TeleportPhysics);
        Move->StopMovementImmediately();
    }
    if(Frame==480)
    {
        // Another player can take the bottle while the first player
        // drinks from it. Only one of them may get the item or the heal.
        Press(EKeys::B);
        if(!Loot.IsValid() || Hero.HealAt<0)return Fail(TEXT("begin contested Nectar"));
        const FVector Spot=Floor+FVector(160,0,92);
        auto* Other=Hero.GetWorld()->SpawnActor<ANightFighter>(Spot,FRotator::ZeroRotator);
        if(!Other)return Fail(TEXT("contested spawn"));
        Other->Enter(TEXT("collector"),TEXT("Collector"),TEXT("sol"),false,51);
        Other->SetActorLocation(Spot,false,nullptr,ETeleportType::TeleportPhysics);
        Other->Gliding=false;
        Other->Pickup(Loot.Get());
        if(Other->Tonics!=1 || Loot.IsValid())return Fail(TEXT("competing E"));
        Other->Destroy();
    }
    if(Frame==550)
    {
        if(Hero.HealAt>=0 || Hero.Health!=94 || Hero.Tonics)return Fail(TEXT("duplicate ground heal"));
        for(auto& S:Hero.Gear)S.Equipped=false;
        Hero.Mallet=true;
        Hero.Health=100;Hero.Shield=45;Hero.Shells=2;
        Hero.SyncStacks();
        Press(EKeys::G);
        if(Hero.Shells!=1 || Hero.Shield!=95)return Fail(TEXT("quick shell"));
    }
    if(Frame==565)
    {
        Press(EKeys::Five);
        Press(EKeys::LeftMouseButton);
        if(Hero.Shells || Hero.Shield!=100 || !Hero.Mallet || Hero.HoldingSupply())return Fail(TEXT("hammer fallback"));
    }
    if(Frame==580)
    {
        // Force a full five-slot death, including both fruit effects, a
        // complete bush and two shells. Ordinary bots may eat theirs first.
        for(auto& S:Hero.Gear)S.Equipped=S.Type==Rifle;
        Hero.Mallet=false;
        Hero.Shells=2;
        Hero.FruitBag={16,34,49,FNightFruit::BounceFlag+64,FNightFruit::BounceFlag+80,FNightFruit::BounceFlag+96};
        Hero.SyncStacks();
        if(Hero.FreeKey()!=INDEX_NONE)return Fail(TEXT("mixed pack capacity"));
        Hero.SelectSupply(Hero.BounceStack);
        if(!Hero.HoldingSupply())return Fail(TEXT("active at death"));
        const int Start=Mode.Items.Num();
        Mode.Death(&Hero,nullptr,10);
        int Shells=0,Berries=0,Fruit=0;
        for(int I=Start;I<Mode.Items.Num();++I)
        {
            const int Kind=Mode.Items[I]->Kind;
            if(Kind==Armor)++Shells;
            else if(Kind==FNightFruit::BounceKind)++Berries;
            else if(FNightFruit::IsFruit(Kind))++Fruit;
        }
        if(Shells!=2 || Berries!=3 || Fruit!=3 || Hero.Shells || !Hero.FruitBag.IsEmpty() || Hero.HoldingSupply())
            return Fail(TEXT("supply scatter"));
        UE_LOG(LogTemp,Display,TEXT("Utility controls passed chest, B, E, clicks, reorder, drop, wheel, Q, timed, interrupted and contested Nectar, quick shell, hammer fallback, mixed death drops"));
        FPlatformMisc::RequestExit(false);
    }
}
#endif
