#include "NightPilot.h"
#if !UE_BUILD_SHIPPING
#include "NightFighter.h"
#include "NightWind.h"
#include "NightFrames.h"
#include "Wardrobe.h"
#include "NightBounce.h"
#include "NightBasins.h"
#include "EngineUtils.h"
#include "NightSound.h"
#include "NightBuggy.h"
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

    // Mix all five supply effects, then two different rifles and a pistol.
    // The actual loadout must follow key presses even within one draw time.
    void Hotbar(ANightPilot& Pilot,ANightFighter& Hero,int Frame,TFunctionRef<void(const TCHAR*)> Capture)
    {
        using namespace NightRules;
        auto Choose=[&](FKey Key,int Row)
        {
            Tap(Pilot,Key);
            return Pilot.InventoryOpen() && Pilot.BagPreview(Hero)==Row && Hero.ActiveRow()==Row;
        };
        if(Frame==0)
        {
            for(auto& S:Hero.Gear)S.Equipped=false;
            Hero.Mallet=true;
            Hero.Health=55;Hero.Shield=40;
            Hero.Tonics=Hero.Shells=2;
            Hero.FruitBag={16,34,53,FNightFruit::BounceFlag+64,FNightFruit::BounceFlag+80,FNightFruit::BounceFlag+96};
            Hero.SyncStacks();
            Tap(Pilot,EKeys::Five);
        }
        if(Frame==18)Capture(TEXT("Supplies"));
        if(Frame==21)
        {
            Input(Pilot,EKeys::Tab,IE_Pressed);
            if(!Choose(EKeys::One,0) || !Choose(EKeys::Three,2) || !Choose(EKeys::Four,3) ||
               !Choose(EKeys::Five,4) || !Choose(EKeys::Two,1) || Hero.HeldStack!=Hero.BounceStack ||
               Hero.Tonics!=2 || Hero.Shells!=2 || Hero.FruitBag.Num()!=6 || Hero.HealAt>=0 ||
               Hero.Health!=55 || Hero.Shield!=40 || Hero.Performance.Shots)return Fail(TEXT("numbered supply selection"));
        }
        if(Frame==30)Capture(TEXT("TabBerries"));
        if(Frame==33)
        {
            Input(Pilot,EKeys::Tab,IE_Released);
            if(!Pilot.Playing() || Hero.ActiveRow()!=1)return Fail(TEXT("Tab release lost utility"));
        }
        if(Frame==45)Capture(TEXT("Equipped"));
        if(Frame==50)
        {
            Hero.SelectTool(true);
            Hero.Shells=Hero.Tonics=0;
            Hero.FruitBag.RemoveSingle(53);
            Hero.SyncStacks();
            auto& RifleSlot=Hero.Gear[Rifle];
            RifleSlot.Equipped=true;RifleSlot.Position=0;RifleSlot.Variant=0;
            auto& Sidearm=Hero.Gear[Pistol];
            Sidearm.Equipped=true;Sidearm.Position=2;
            auto& Other=Hero.OtherModels.Add_GetRef(RifleSlot);
            Other.Position=4;Other.Variant=1;Other.Spare=0;
            Other.Loaded=Hero.Profile(Other).Magazine;
            Input(Pilot,EKeys::Tab,IE_Pressed);
            if(!Choose(EKeys::One,0) || Hero.Gun!=Rifle || Hero.ReadyToFire())return Fail(TEXT("first draw"));
        }
        if(Frame==53 && (!Choose(EKeys::Three,2) || Hero.Gun!=Pistol || Hero.ReadyToFire()))
            return Fail(TEXT("second key during draw"));
        if(Frame==56 && (!Choose(EKeys::One,0) || !Choose(EKeys::Five,4) || Hero.Gear[Rifle].Variant!=1))
            return Fail(TEXT("same-class draw"));
        if(Frame==61)Capture(TEXT("TabRifle"));
        if(Frame==63)Input(Pilot,EKeys::Tab,IE_Released);
        if(Frame==67 && (Hero.ActiveRow()!=4 || Hero.ReadyToFire() || !Pilot.Playing()))
            return Fail(TEXT("last key or draw time"));
        if(Frame==80)
        {
            if(!Hero.ReadyToFire() || Hero.ActiveRow()!=4)return Fail(TEXT("final gun"));
            Capture(TEXT("Mixed"));
        }
        if(Frame==85)
        {
            Input(Pilot,EKeys::Tab,IE_Pressed);
            if(!Choose(EKeys::Two,1))return Fail(TEXT("mixed stack"));
            Tap(Pilot,EKeys::Right);
            if(!Choose(EKeys::Three,2) || Hero.HeldStack!=Hero.BounceStack || !Choose(EKeys::Four,3))
                return Fail(TEXT("moved slot"));
            Input(Pilot,EKeys::Tab,IE_Released);
            if(!Pilot.Playing() || Hero.Health!=55 || Hero.ActiveRow()!=3)return Fail(TEXT("held after Tab"));
            Tap(Pilot,EKeys::LeftMouseButton);
            if(Hero.Health!=80 || Hero.FruitToken(Hero.HealthStack,0)!=34 ||
               Hero.StackSize(Hero.BounceStack)!=3 || Hero.Performance.Shots)return Fail(TEXT("click after Tab"));
        }
        if(Frame==96)Capture(TEXT("NextFruit"));
        if(Frame==100)
        {
            // Put every weapon outside its original class position. Include
            // an empty magazine so zero rounds cannot hide the ammo type.
            Hero.FruitBag.Reset();
            Hero.SyncStacks();
            Hero.OtherModels.Reset();
            for(auto& Slot:Hero.Gear)
            {
                Slot.Equipped=true;
                Slot.Position=(Slot.Type+2)%Ammo;
                Slot.Tier=FMath::Min(Slot.Type,MaxTier);
                Slot.Loaded=Slot.Type==Pistol?0:RankedGun(Slot.Type,Slot.Tier,Slot.Variant).Magazine;
            }
        }
        if(Frame==112)Capture(TEXT("AmmoKinds"));
        if(Frame==113)Input(Pilot,EKeys::Tab,IE_Pressed);
        if(Frame==114)Capture(TEXT("TabAmmoKinds"));
        if(Frame==116)
        {
            Tap(Pilot,EKeys::Left);
            if(Hero.AtKey(3)!=&Hero.Gear[Rifle] || Hero.AtKey(4)!=&Hero.Gear[SMG] || Hero.ActiveRow()!=3)
                return Fail(TEXT("weapon reorder"));
        }
        if(Frame==118)Capture(TEXT("TabAmmoMoved"));
        if(Frame==120)Input(Pilot,EKeys::Tab,IE_Released);
        if(Frame==125)Capture(TEXT("AmmoMoved"));
        // Compare each shuffled weapon in hand with its row under Tab. Move
        // the inspection cursor independently, without drawing another gun.
        constexpr int Start=130,Stride=25,End=Start+Ammo*Stride;
        if(Frame>=Start && Frame<End)
        {
            const int Row=(Frame-Start)/Stride,Tick=(Frame-Start)%Stride;
            if(Tick==0)Pilot.SetGun(Row);
            if(Tick==19)Input(Pilot,EKeys::Tab,IE_Pressed);
            if(Tick==18 || Tick==20)
            {
                const auto* Slot=Hero.AtKey(Row);
                const bool Bag=Tick==20;
                if(!Slot || Hero.ActiveRow()!=Row || Pilot.InventoryOpen()!=Bag ||
                   (Bag && Pilot.BagPreview(Hero)!=Row))return Fail(TEXT("tier selection"));
                Capture(*FString::Printf(TEXT("%sTier%d"),Bag?TEXT("Tab"):TEXT(""),Slot->Tier));
            }
            if(Tick==21 && Row==0)
            {
                Tap(Pilot,EKeys::Down);
                Tap(Pilot,EKeys::I);
                if(Hero.ActiveRow()!=Row || Pilot.BagPreview(Hero)!=1 || !Pilot.BagDetails)
                    return Fail(TEXT("inspection changed equipped weapon"));
            }
            if(Tick==22 && Row==0)Capture(TEXT("TabCompare"));
            if(Tick==23)Input(Pilot,EKeys::Tab,IE_Released);
        }
        if(Frame==End)
        {
            // Several inputs in one simulation frame must finish on the last
            // row, even when the gun we started drawing is still holstered.
            Tap(Pilot,EKeys::Two);
            Tap(Pilot,EKeys::Four);
            if(Hero.ActiveRow()!=3 || Hero.SwapAt<0 || Hero.ReadyToFire())return Fail(TEXT("field number interrupt"));
            Tap(Pilot,EKeys::MouseScrollDown);
            Tap(Pilot,EKeys::MouseScrollDown);
            if(Hero.ActiveRow()!=0)return Fail(TEXT("rapid wheel wrap"));
            Tap(Pilot,EKeys::MouseScrollUp);
            Tap(Pilot,EKeys::Q);
            if(Hero.ActiveRow()!=0 || Hero.ReadyToFire())return Fail(TEXT("wheel reverse and Q"));
            Tap(Pilot,EKeys::F);
            if(Hero.SwapAt>=0 || Hero.ReadyToFire())return Fail(TEXT("hammer interrupt"));
        }
        if(Frame==End+5)
        {
            if(!Hero.Mallet)return Fail(TEXT("hammer selection"));
            Capture(TEXT("Hammer"));
        }
        if(Frame==End+6)Tap(Pilot,EKeys::F1);
        if(Frame==End+8)Capture(TEXT("Controls"));
        if(Frame==End+10)
        {
            UE_LOG(LogTemp,Display,TEXT("Hotbar passed field numbers, wheel, Q, hammer interrupts, five supplies, rapid gun draws, reorder, Tab release, click, five ammo types and rarity selection in both views"));
            FPlatformMisc::RequestExit(false);
        }
    }

    // Use the same keyboard, mouse, gravity and collision as normal play.
    // No movement or launch state is set after the initial staging.
    void Traverse(ANightPilot& Pilot,ANightFighter& Hero,int Frame,
        TFunctionRef<void(const TCHAR*)> Capture)
    {
        static FVector Start;
        static const bool Wind=FParse::Param(FCommandLine::Get(),TEXT("NightWindLaunch"));
        static double Peak=0,Expected=0;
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
            if(Wind)
            {
                float X=128100,Y=36625;
                FParse::Value(FCommandLine::Get(),TEXT("NightFieldX="),X);
                FParse::Value(FCommandLine::Get(),TEXT("NightFieldY="),Y);
                Hero.SetActorLocation(ANightIsland::At(X,Y,101),false,nullptr,ETeleportType::TeleportPhysics);
                Move->StopMovementImmediately();
                Move->SetMovementMode(MOVE_Walking);
                // A crosswind never adds lateral drift. A full headwind
                // should leave a protected vertical jump with zero carry.
                if(NightWind::Rush(NightRules::RunSpeed)!=0. || NightWind::Rush(NightRules::SprintSpeed)<=0. ||
                   NightWind::Rush(2700.)!=1. || NightWind::Rush(3400.)!=1.)return Fail(TEXT("speed trail bounds"));
                const NightWind::FGust Strong{FVector2D(1.,0.),1.};
                if(Strong.Carry(-FVector::ForwardVector)!=0. || Strong.Carry(FVector::RightVector)!=1. ||
                   Strong.Carry(FVector::ZeroVector)!=1. || Strong.Carry(FVector::ForwardVector)>1.70 ||
                   Strong.Carry(FVector::ForwardVector)<1.5)return Fail(TEXT("wind bounds"));
            }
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
        if(Wind && Launched && Frame==Click(Launched-1)+Cue(5))
        {
            const auto Gust=NightWind::At(*Hero.GetWorld(),FVector2D(Here));
            const auto Heading=NightWind::Steering(Hero);
            const double Ratio=Gust.Carry(Heading);
            Expected=Ratio*FMath::Clamp(Move->Velocity.Size2D()+250.,1820.,2120.);
            UE_LOG(LogTemp,Display,TEXT("Field boost %.0f %.0f flow %.3f align %.3f carry %.3f speed %.0f"),
                Here.X,Here.Y,Gust.Strength,Gust.Along|FVector2D(Heading),Ratio,Expected);
        }
        if(Wind && Launched && Frame==Click(Launched-1)+Cue(7))
        {
            UE_LOG(LogTemp,Display,TEXT("Field velocity horizontal %.1f lift %.1f"),Move->Velocity.Size2D(),Move->Velocity.Z);
            if(FMath::Abs(Move->Velocity.Size2D()-Expected)>120. || FMath::Abs(Move->Velocity.Z-1510.)>170.)
                return Fail(TEXT("wind impulse"));
        }
        if(Launched && Frame==Click(Launched-1)+Cue(8))
        {
            if(!Hero.CableJump || Move->Velocity.Z<900. || Move->Velocity.Size2D()>(Wind?3590.:2250.))return Fail(TEXT("chain impulse"));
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
                Hero.HoldingSupply() || Hero.ActiveRow()!=NightRules::Rifle || (!Wind && Travel<20.*Count))return Fail(TEXT("chain landing"));
            UE_LOG(LogTemp,Display,TEXT("Utility traversal passed"));
            Landed=Frame;
            if(!Film)FPlatformMisc::RequestExit(false);
        }
        if(Frame>Cue(390))return Fail(TEXT("no landing"));
    }
}

// Two real pilots. Only travel and the initial loadout are staged. The guest
// uses normal input, the listen server independently observes HP, flight and loot.
void NightWaterCrew(ANightPilot& Pilot,ANightFighter& Hero,ANightMode* Host,double& FinishAt,TFunctionRef<void(const TCHAR*)> Capture)
{
    using namespace NightRules;
    static double Start=FPlatformTime::Seconds(),Since=Start;
    const double NowSec=FPlatformTime::Seconds(),Age=NowSec-Since;
    static int Step=0;
    auto Advance=[&](){++Step;Since=NowSec;};
    if(NowSec-Start>30.)
    {
        UE_LOG(LogTemp,Error,TEXT("Water crew stalled step=%d health=%d shield=%d pos=%s"),Step,Hero.Health,Hero.Shield,*Hero.GetActorLocation().ToString());
        return Fail(TEXT("water crew timeout"));
    }
    const FVector Origin=ANightIsland::At(7521,264,100);
    static TWeakObjectPtr<ANightChest> Chest;
    if(Host)
    {
        ANightFighter* Guest=nullptr;
        for(ANightPilot* P:Host->Pilots)if(P!=&Pilot)Guest=P->Fighter();
        if(!Guest)return;
        if(!Step)
        {
            for(auto& Box:Host->Chests)if(IsValid(Box.Get()) && Box->Sunken())
            {
                if(Chest.IsValid())return Fail(TEXT("multiple caches"));
                Chest=Box.Get();
            }
            if(!Chest.IsValid() || !Chest->Closed())return Fail(TEXT("choose a seed with a sunken chest"));
            for(auto* Player:{&Hero,Guest})
            {
                Player->Gliding=false;
                Player->GetCharacterMovement()->StopMovementImmediately();
                Player->GetCharacterMovement()->GravityScale=1.31;
                Player->SetActorLocation(Player==Guest?Origin:ANightIsland::At(8421,434,100),false,nullptr,ETeleportType::TeleportPhysics);
                Player->Health=Player->Shield=Player==Guest?100:35;
            }
            for(auto& Gun:Guest->Gear)Gun.Equipped=false;
            Guest->Mallet=true;
            Guest->Tonics=Guest->Shells=1;
            Guest->FruitBag={16,33,FNightFruit::BounceFlag+48};
            Guest->StackRows.Reset();
            Guest->SyncStacks();
            UE_LOG(LogTemp,Display,TEXT("Water crew ready lake=%d alive=%d"),ANightChest::LakeFor(Host->Match->Seed),Host->Match->Alive);
            Advance();
            return;
        }
        if(Step<=4)
        {
            const int Hp[]={35,60,75,75,75},ArmorPoints[]={35,35,35,50,75};
            if(Hero.Health==Hp[Step-1] && Hero.Shield==ArmorPoints[Step-1])return;
            if(Hero.Health!=Hp[Step] || Hero.Shield!=ArmorPoints[Step])return Fail(TEXT("wrong splash"));
            UE_LOG(LogTemp,Display,TEXT("Water crew impact %d hp=%d shield=%d"),Step,Hero.Health,Hero.Shield);
            Advance();
            return;
        }
        if(Step==5)
        {
            if(Hero.CableJump && Hero.GetVelocity().Z>100.)Advance();
            return;
        }
        if(Step==6)
        {
            if(Hero.CableJump || !Hero.GetCharacterMovement()->IsMovingOnGround())return;
            if(Hero.Health!=75 || Hero.Shield!=75 || Guest->Health!=100 || Guest->Shield!=100 ||
               Guest->Tonics || Guest->Shells || Guest->FruitBag.Num() || Guest->Performance.Shots)
                return Fail(TEXT("landing or stock"));
            UE_LOG(LogTemp,Display,TEXT("Water crew landed hp=75 shield=75 stock=0 shots=0"));
            auto* Box=Chest.Get();
            const FVector Spot=Box->GetActorLocation()+FVector(0,0,94);
            Guest->SetActorLocation(Spot+Box->GetActorForwardVector()*156.,false,nullptr,ETeleportType::TeleportPhysics);
            Hero.SetActorLocation(Spot+Box->GetActorRightVector()*172.,false,nullptr,ETeleportType::TeleportPhysics);
            Advance();
            return;
        }
        if(Step==7)
        {
            if(Chest->Closed())return;
            if(Guest->Performance.Chests!=1 || Chest->Open(&Hero))return Fail(TEXT("duplicate open"));
            Advance();
        }
        if(Step==8)
        {
            bool Gun=false;
            for(const auto& Slot:Guest->Gear)if(Slot.Equipped && Slot.Tier==2)Gun=true;
            if(!Gun)return;
            UE_LOG(LogTemp,Display,TEXT("Water crew collected rare gun opens=1"));
            UE_LOG(LogTemp,Display,TEXT("Water crew passed host"));
            FinishAt=NowSec+4.;
        }
        return;
    }

    if(!Step)
    {
        if(FVector::Dist(Hero.GetActorLocation(),Origin)>90. || Hero.FruitBag.Num()!=3 || !Hero.Shells || !Hero.Tonics)return;
        const auto* Cmd=FCommandLine::Get();
        if(FParse::Param(Cmd,TEXT("NightPipe")))
        {
            FString Tag;
            if(!FApp::CanEverRender() || !FParse::Param(Cmd,TEXT("RenderOffscreen")) ||
               !FParse::Value(Cmd,TEXT("NightOut="),Tag) || !UWardrobe::IsKey(Tag) ||
               !NightFrames::Start(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Plates")/Tag)))
                return Fail(TEXT("offscreen water capture"));
        }
        UE_LOG(LogTemp,Display,TEXT("Water crew ready guest"));
        Advance();
        return;
    }
    static int Frame=0;
    if(FApp::CanEverRender())
    {
        UE_LOG(LogTemp,Display,TEXT("Water film %04d %.5f"),Frame,NowSec-Start);
        Capture(*FString::Printf(TEXT("pair%04d"),Frame++));
    }
    if(Step<=15)
    {
        const int Stacks[]={Hero.NectarStack,Hero.HealthStack,Hero.ShieldStack,Hero.ShellStack,Hero.BounceStack};
        const int I=(Step-1)/3,Stack=Stacks[I];
        // Sweep a small fan around the teammate. Only the last throw
        // should move them, so it comes after all four healing checks.
        const FRotator Looks[]={{-4.,0.,0.},{-5.5,4.,0.},{-3.,-5.,0.},{-6.,7.,0.},{-4.,2.,0.}};
        Pilot.SetControlRotation(Looks[I]);
        const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five};
        switch((Step-1)%3)
        {
        case 0:
            if(Age<(I==0?1.3:.35))return;
            if(Hero.StackSize(Stack)!=1 || !Hero.StackRows.IsValidIndex(Stack) ||
               Hero.StackRows[Stack]<0 || Hero.StackRows[Stack]>=5)return Fail(TEXT("guest pack"));
            Tap(Pilot,Keys[Hero.StackRows[Stack]]);
            Advance();
            return;
        case 1:
            if(Age<.36 || Hero.HeldStack!=Stack)return;
            Input(Pilot,EKeys::RightMouseButton,IE_Pressed);
            Advance();
            return;
        default:
            if(Age<.8)return;
            TArray<FVector> Path;
            if(!ANightBounce::Preview(Hero,Pilot.GetControlRotation(),Path))return Fail(TEXT("missing preview"));
            UE_LOG(LogTemp,Display,TEXT("Water crew cast %d %s"),I+1,*Path.Last().ToString());
            Tap(Pilot,EKeys::LeftMouseButton);
            Input(Pilot,EKeys::RightMouseButton,IE_Released);
            Advance();
            return;
        }
    }
    if(Step==16)
    {
        auto* Box=FNightUse(Hero).Chest;
        if(!Box || !Box->Sunken())return;
        Chest=Box;
        Pilot.SetControlRotation(FRotator(-24.,Box->GetActorRotation().Yaw+180.,0.));
        Advance();
        return;
    }
    if(Step==17 && Age>1.55)
    {
        if(FNightUse(Hero).Chest!=Chest.Get())return Fail(TEXT("chest prompt"));
        Tap(Pilot,EKeys::E);
        Advance();
        return;
    }
    if(Step==18 && Age>1.2 && Chest.IsValid() && !Chest->Closed())
    {
        int Guns=0,Extra=0;
        for(TActorIterator<ANightSupply> It(Hero.GetWorld());It;++It)
        {
            if(FVector::Dist(It->GetActorLocation(),Hero.GetActorLocation())>CollectRadius)continue;
            if(It->Kind<Ammo && It->Cargo.Tier==2)++Guns;
            if(It->Kind>=Ammo)++Extra;
        }
        if(!Guns || !Extra)return;
        if(Guns!=1 || Extra!=1)return Fail(TEXT("unexpected loot"));
        const auto* Choice=FNightUse(Hero).Item;
        if(!Choice || Choice->Kind>=Ammo)return Fail(TEXT("ambiguous cache prompt"));
        UE_LOG(LogTemp,Display,TEXT("Water crew opened rare=1 extra=1 prompt=%d"),Choice->Kind);
        Tap(Pilot,EKeys::E);
        Advance();
        return;
    }
    if(Step==19 && Age>.75)
    {
        if(const auto* Extra=FNightUse(Hero).Item;Extra && Extra->Kind>=Ammo)Tap(Pilot,EKeys::E);
        Advance();
        return;
    }
    if(Step==20 && Age>1.)
    {
        for(const auto& Slot:Hero.Gear)if(Slot.Equipped && Slot.Tier==2)
        {
            NightFrames::Finish();
            UE_LOG(LogTemp,Display,TEXT("Water crew passed guest"));
            FPlatformMisc::RequestExit(false);
            Advance();
            return;
        }
    }
}

// Run real guest input through the server, from the first inventory
// selection through the ground shell and third airborne activation.
void NightGuestChain(ANightPilot& Pilot,ANightFighter& Hero,float Age,TFunctionRef<void(const TCHAR*)> Capture)
{
    static int Step=-1;
    static float Since=0;
    if(Age<1.8f)return;
    const float Elapsed=Age-Since;
    switch(Step)
    {
        case -1:
            if(Hero.Shield!=50 || Hero.SupplyAt(4)!=-3 || !FNightUse(Hero).Item)return;
            if(Hero.ActiveRow()!=2 || !Hero.AtKey(0) || Hero.ModelAt(1)!=INDEX_NONE)
                return Fail(TEXT("guest loadout"));
            Input(Pilot,EKeys::Tab,IE_Pressed);
            Tap(Pilot,EKeys::Five);
            Tap(Pilot,EKeys::Three);
            Tap(Pilot,EKeys::One); // replace the rifle draw before it has finished
            Tap(Pilot,EKeys::Two); // empty slots leave the selection alone
            if(!Pilot.InventoryOpen() || Pilot.BagPreview(Hero)!=0)return Fail(TEXT("guest Tab gun selection"));
            Input(Pilot,EKeys::Tab,IE_Released);
            break;
        case 0:
            // Wait for the authoritative selection and the end of the draw.
            if(Elapsed>4.f)return Fail(TEXT("guest did not receive pistol"));
            if(Hero.ActiveRow()!=0 || Hero.SwapAt>=0)return;
            if(Hero.Gun!=NightRules::Pistol || Hero.SupplyAt(4)!=-3 || !Pilot.Playing())
                return Fail(TEXT("guest draw or supply count"));
            UE_LOG(LogTemp,Display,TEXT("Hunt crew guest Tab equipped pistol"));
            Tap(Pilot,EKeys::E);
            break;
        case 1:
            // Select and click on the first frame the item reaches the guest.
            if(Hero.Shells!=1)return;
            UE_LOG(LogTemp,Display,TEXT("Hunt crew shell received seconds=%.3f"),Elapsed);
            if(Hero.Shield!=50 || Hero.StackAt(3)!=Hero.ShellStack)return Fail(TEXT("guest shell auto-used"));
            Input(Pilot,EKeys::Tab,IE_Pressed);
            Tap(Pilot,EKeys::Four);
            if(!Pilot.InventoryOpen() || Pilot.BagPreview(Hero)!=3)return Fail(TEXT("guest Tab shell selection"));
            Input(Pilot,EKeys::Tab,IE_Released);
            Tap(Pilot,EKeys::LeftMouseButton);
            break;
        case 2:
            if(Hero.Shield!=100 || Hero.Shells!=0 || Elapsed<.65f)return;
            UE_LOG(LogTemp,Display,TEXT("Hunt crew guest shell clicked"));
            Input(Pilot,EKeys::Tab,IE_Pressed);
            Tap(Pilot,EKeys::Five);
            if(!Pilot.InventoryOpen() || Pilot.BagPreview(Hero)!=4)return Fail(TEXT("guest Tab berry selection"));
            Input(Pilot,EKeys::Tab,IE_Released);
            UE_LOG(LogTemp,Display,TEXT("Hunt crew guest Tab selected shell and berries"));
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
    if(FParse::Param(FCommandLine::Get(),TEXT("NightLakeChest")))
    {
        if(Frame<0)return;
        static TWeakObjectPtr<ANightChest> Box;
        static int Seeds[NightBrooks::RunCount];
        if(Frame==0)
        {
            int Count[NightBrooks::RunCount]{};
            for(int Seed=1;Seed<=10000;++Seed)
            {
                const int Lake=ANightChest::LakeFor(Seed);
                if(Lake==INDEX_NONE)continue;
                if(!Count[Lake]++)Seeds[Lake]=Seed;
            }
            for(int K=0;K<NightBrooks::RunCount;++K)
            {
                UE_LOG(LogTemp,Display,TEXT("Utility lake %d selected %d of 10000, example %d"),K,Count[K],Seeds[K]);
                if(Count[K]<500 || Count[K]>750)return Fail(TEXT("lake distribution"));
            }
            for(auto& Chest:Mode.Chests)if(IsValid(Chest.Get()) && Chest->Sunken())Chest->Destroy();
        }
        const int K=Frame/116,T=Frame%116;
        if(K>=NightBrooks::RunCount)return;
        if(T==0)
        {
            Box=ANightChest::PlaceSunken(Mode,Seeds[K]);
            if(!Box.IsValid() || !Box->Sunken() || !Box->Closed())return Fail(TEXT("sunken placement"));
            const FVector At=Box->GetActorLocation()+Box->GetActorForwardVector()*156.;
            Hero.SetActorLocation(At+FVector(0,0,94),false,nullptr,ETeleportType::TeleportPhysics);
            Hero.GetCharacterMovement()->StopMovementImmediately();
            Pilot.SetControlRotation(FRotator(-24.,Box->GetActorRotation().Yaw+180.,0.));
        }
        if(T==35)Capture(*FString::Printf(TEXT("Lake%d"),K));
        if(T==41)
        {
            if(!Box->CanReach(Hero) || FNightUse(Hero).Chest!=Box.Get())return Fail(TEXT("chest reach"));
            const int Was=Mode.Items.Num();
            Tap(Pilot,EKeys::E);
            if(Box->Closed() || Box->Open(&Hero) || Mode.Items.Num()!=Was+2)return Fail(TEXT("chest release"));
            for(int J=0;J<2;++J)
            {
                const auto* Pick=Mode.Items[Was+J].Get();
                if(!IsValid(Pick) || (!J && (Pick->Kind>=Ammo || Pick->Cargo.Tier!=2)) ||
                    (J && Pick->Kind<Ammo) || Pick->GetActorLocation().Z+30.<NightBrooks::Lakes[K].Level ||
                    FVector::Dist(Pick->GetActorLocation(),Hero.GetActorLocation())>CollectRadius)return Fail(TEXT("floating loot"));
            }
        }
        if(T==78)Capture(*FString::Printf(TEXT("Treasure%d"),K));
        // The last lake can offer a duplicate model. Use the same
        // explicit hold as a player, then require actual collection.
        static TWeakObjectPtr<ANightSupply> Chosen;
        if(T==81)
        {
            Chosen=FNightUse(Hero).Item;
            if(!Chosen.IsValid())return Fail(TEXT("no reachable prize"));
            const bool Hold=Hero.NeedsHold(*Chosen.Get());
            UE_LOG(LogTemp,Display,TEXT("Utility lake pickup %d hold=%d kind=%d"),K,int(Hold),Chosen->Kind);
            Input(Pilot,EKeys::E,IE_Pressed);
            if(Hold && !Chosen.IsValid())return Fail(TEXT("instant upgrade"));
        }
        if(T==105)
        {
            Input(Pilot,EKeys::E,IE_Released);
            if(Chosen.IsValid())return Fail(TEXT("pickup refused"));
        }
        if(T==110 && K==NightBrooks::RunCount-1)
        {
            UE_LOG(LogTemp,Display,TEXT("Utility lake chests passed"));
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightSupplyArc")))
    {
        if(Frame<0)return;
        // Three guns, a pair and a single. Reverse the rows before the
        // pickup so neither capacity nor selection depends on display order.
        const int Stacks[]={Hero.NectarStack,Hero.ShellStack,Hero.HealthStack,Hero.ShieldStack,Hero.BounceStack};
        const int Kinds[]={Tonic,Armor,FNightFruit::FirstKind,FNightFruit::FirstKind+1,FNightFruit::BounceKind};
        const FVector Start=ANightIsland::At(7521,264,100);
        static TWeakObjectPtr<ANightFighter> Near,Far;
        if(Frame==0)
        {
            Hero.SetActorLocation(Start,false,nullptr,ETeleportType::TeleportPhysics);
            Hero.GetCharacterMovement()->StopMovementImmediately();
            for(int I=0;I<2;++I)
            {
                auto* Target=Hero.GetWorld()->SpawnActor<ANightFighter>(Start+FVector(0,I?880.:265.,0),FRotator::ZeroRotator);
                if(!Target)return Fail(TEXT("splash target"));
                Target->Enter(I?TEXT("distant"):TEXT("near"),TEXT("Witness"),TEXT("sol"),true,50+I);
                Target->Guardian=-1;
                Target->Gliding=false;
                Target->GetCharacterMovement()->StopMovementImmediately();
                Mode.Fighters.Add(Target);
                (I?Far:Near)=Target;
            }
        }
        if(Frame<12)return;
        if(Frame<16)
        {
            const int N=Frame-12,S=Stacks[N];
            for(auto& Slot:Hero.Gear){Slot.Equipped=Slot.Type<3;Slot.Position=Slot.Type;}
            Hero.StackRows.Reset();
            Hero.Tonics=N==0?3:0;Hero.Shells=N==1?3:0;
            Hero.FruitBag.Reset();
            if(N>=2)for(int I=1;I<=3;++I)Hero.FruitBag.Add(16*I+N-2);
            Hero.SyncStacks();
            Hero.SwapRows(3,4,Hero.ModelAt(3),Hero.ModelAt(4));
            auto* Item=Mode.TestParcel(Start+FVector(75,0,-97),Kinds[N]);
            if(!Item || Hero.StackAt(3)!=S || Hero.StackAt(4)!=S+1 || Hero.StackSize(S)!=2 ||
                Hero.StackSize(S+1)!=1 || !Hero.CanTake(*Item))return Fail(TEXT("partial pair refused"));
            Hero.Pickup(Item);
            if(Hero.StackSize(S)!=2 || Hero.StackSize(S+1)!=2 ||
                Hero.StackAt(3)!=S || Hero.StackAt(4)!=S+1)return Fail(TEXT("top-up moved or lost a stack"));
            auto* Overflow=Mode.TestParcel(Start+FVector(75,0,-97),Kinds[N]);
            if(!Overflow || Hero.CanTake(*Overflow))return Fail(TEXT("overfilled full stacks"));
            Overflow->Destroy();
            UE_LOG(LogTemp,Display,TEXT("Utility top-up kind=%d five slots 2+1 -> 2+2"),Kinds[N]);
            return;
        }
        const int N=(Frame-16)/42,T=(Frame-16)%42;
        if(N>=5)return;
        const bool Blue=N%2!=0;
        static FVector Expected;
        if(T==0)
        {
            for(auto& Slot:Hero.Gear)Slot.Equipped=Slot.Type==Rifle;
            Hero.StackRows.Reset();
            Hero.Tonics=N==0;Hero.Shells=N==1;
            Hero.FruitBag.Reset();
            if(N>=2)Hero.FruitBag.Add(N==4?FNightFruit::BounceFlag+64:16+N-2);
            Hero.SyncStacks();
            Hero.Health=Hero.Shield=N==0?100:60;
            Near->Health=Near->Shield=Far->Health=Far->Shield=60;
            Tap(Pilot,EKeys::Five);
            Pilot.SetControlRotation(FRotator(1,0,0));
        }
        if(T==7)Input(Pilot,EKeys::RightMouseButton,IE_Pressed);
        const TCHAR* Names[]={TEXT("Nectar"),TEXT("Shell"),TEXT("Fruit"),TEXT("Shield"),TEXT("Bounce")};
        if(T==12)Capture(*FString::Printf(TEXT("Aim%s"),Names[N]));
        if(T==14)Pilot.SetControlRotation(FRotator(-36,0,0));
        if(T==16)Capture(*FString::Printf(TEXT("Arc%s"),Names[N]));
        if(T==20)
        {
            TArray<FVector> Path;
            if(Hero.HeldStack!=Stacks[N] || !ANightBounce::Preview(Hero,Pilot.GetControlRotation(),Path))
                return Fail(TEXT("no arc"));
            Expected=Path.Last();
            Tap(Pilot,EKeys::LeftMouseButton);
            Input(Pilot,EKeys::RightMouseButton,IE_Released);
            if(Hero.HoldingSupply() || Hero.HealAt>=0 || Hero.Performance.Shots)return Fail(TEXT("release"));
        }
        if(T==22 && (Near->Health!=60 || Near->Shield!=60 || Hero.GetVelocity().Z>200))
            return Fail(TEXT("effect during wind-up"));
        if(T==23)Capture(*FString::Printf(TEXT("Cast%s"),Names[N]));
        if(T==33)
        {
            double Error=1.e6;
            for(TActorIterator<ANightBounce> It(Hero.GetWorld());It;++It)
                if(It->GetOwner()==&Hero)Error=FMath::Min(Error,(Expected-It->GetActorLocation()).Size());
            UE_LOG(LogTemp,Display,TEXT("Utility arc kind=%d miss=%.2fcm self=%d/%d near=%d/%d far=%d/%d"),
                Kinds[N],Error,Hero.Health,Hero.Shield,Near->Health,Near->Shield,Far->Health,Far->Shield);
            if(Error>3. || Far->Health!=60 || Far->Shield!=60 || Far->GetVelocity().Z>200)return Fail(TEXT("arc or reach"));
            const int Gain=N<2?25:N<4?15:0;
            if(Near->Health!=60+(Blue?0:Gain) || Near->Shield!=60+(Blue?Gain:0) ||
                Hero.Health!=(N==0?100:Near->Health) || Hero.Shield!=(N==0?100:Near->Shield) ||
                (N==4 && (Hero.GetVelocity().Z<200 || Near->GetVelocity().Z<200)))return Fail(TEXT("splash effect"));
            Capture(*FString::Printf(TEXT("Impact%s"),Names[N]));
        }
        if(N==4 && T==40)
        {
            UE_LOG(LogTemp,Display,TEXT("Utility arcs passed"));
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    // Rendered sights exercise, fixed 30 Hz. Use real movement, one weapon
    // report and a driven vehicle. A single pass keeps all four shots on the
    // same island, with no substitutions for the live footing or tree bins.
    if(FParse::Param(FCommandLine::Get(),TEXT("NightSeasons")))
    {
        constexpr int Span=142;
        const int Scene=Frame/Span,Tick=Frame%Span;
        static FVector Perch;
        auto* Feet=Hero.GetCharacterMovement();
        auto* Land=Mode.Match->Island.Get();
        if(!Land || !Feet)return Fail(TEXT("no scenery"));
        const FVector Snow=ANightIsland::At(-76140,57436);
        const FVector Sand=ANightIsland::At(73520,-56160);
        const FVector Place=Scene<=1?Snow:Scene==2?ANightIsland::At(-107064,-56316):Sand;
        const FRotator Face(0,Scene==3?-38.:-41.,0);
        if(Tick==0)
        {
            Hero.SetActorLocationAndRotation(Place+FVector(0,0,99),Face,false,nullptr,ETeleportType::TeleportPhysics);
            Feet->StopMovementImmediately();
            Feet->SetMovementMode(MOVE_Walking);
            Hero.ReloadAt=Hero.SwapAt=-20.f;
            if(Scene==2)
            {
                double Best=DBL_MAX;
                for(const auto& Shape:Land->Obstacles)
                {
                    if(!Land->Architecture.IsLive(Shape.Panel))continue;
                    const auto& Part=Land->Architecture.Panels[Shape.Panel];
                    if(Part.Type!=ENightPart::Timber || !Part.Wild)continue;
                    const double D=FVector::Dist(Place,Shape.Center);
                    if(D<Best){Best=D;Perch=Shape.Center+FVector(0,0,Shape.Extent.Z+290.);}
                }
                if(Best>2400.)return Fail(TEXT("no nearby tree"));
            }
            if(Scene==3)
            {
                FActorSpawnParameters Spawn;
                Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                auto* Car=Hero.GetWorld()->SpawnActor<ANightBuggy>(Place+FVector(0,0,2),Face,Spawn);
                if(!Car)return Fail(TEXT("no car"));
                Car->SetLayout(2);
                Hero.SetActorLocation(Place+Face.RotateVector(FVector(0,-190,90)),false,nullptr,ETeleportType::TeleportPhysics);
                if(!Car->Board(Hero))return Fail(TEXT("boarding"));
            }
        }
        FRotator Lens=Face;
        if(Scene==0)Lens.Pitch=-9.;
        if(Scene==1)Lens.Pitch=-48.;
        if(Scene==2)
        {
            Lens=(Perch-Place).Rotation();
            Lens.Pitch+=16.*FMath::SmoothStep(47.,115.,double(Tick));
        }
        if(Scene==3)Lens.Pitch=-29.;
        Pilot.SetControlRotation(Lens);
        if(Scene==1 || Scene==3)
        {
            if(Tick==23)Input(Pilot,EKeys::W,IE_Pressed);
            if(Tick==114)Input(Pilot,EKeys::W,IE_Released);
        }
        if(Scene==2 && Tick==47)Hero.Fire();
        if(Scene==3 && FParse::Param(FCommandLine::Get(),TEXT("NightRadioGate")) &&
           FParse::Param(FCommandLine::Get(),TEXT("DeterministicAudio")) &&
           !FString(FCommandLine::Get()).Contains(TEXT("NightBounce=")))
        {
            auto* Mix=Hero.GetWorld()->GetSubsystem<UNightSound>();
            if(!Mix || !Hero.Ride)return Fail(TEXT("missing radio"));
            if((Tick==41 || Tick==86) && !Hero.Ride->ToggleRadio(Hero,Hero.DriveTicket))
                return Fail(TEXT("radio toggle"));
            if(Tick==27 || Tick==72 || Tick==113)
            {
                const bool Radio=Tick==72;
                if(Mix->PlayingRadio()!=Radio || Mix->PlayingScore()==Radio)
                    return Fail(TEXT("score / radio handoff"));
                UE_LOG(LogTemp,Display,TEXT("Seasons radio %d score %d"),int(Radio),int(!Radio));
            }
        }
        if(Tick==133)
        {
            const double Meters=FVector::Dist2D(Place,Hero.GetActorLocation())*.01;
            UE_LOG(LogTemp,Display,TEXT("Seasons scene %d travel %.2f since shot %.2f"),Scene,Meters,Hero.Now()-Hero.LastShot);
            if((Scene==1 || Scene==3) && Meters<4.)return Fail(TEXT("no tracks"));
            if(Scene==2 && Hero.Now()-Hero.LastShot>3.5f)return Fail(TEXT("no shot"));
        }
        if(Tick>=27 && Tick<135)Capture(*FString::Printf(TEXT("f%06d"),Scene*108+Tick-27));
        if(Frame==4*Span-1)
        {
            UE_LOG(LogTemp,Display,TEXT("Seasons passed"));
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightHotbar")))
        return Hotbar(Pilot,Hero,Frame,Capture);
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
    if(Frame==104)Press(EKeys::I);
    if(Frame==106)Capture(TEXT("ShellDetails"));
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
