#include "NightPilot.h"
#if !UE_BUILD_SHIPPING
#include "NightBook.h"
#include "NightAtlas.h"
#include "InputKeyEventArgs.h"
#include "NightBuggy.h"
#include "NightChest.h"
#include "NightHUD.h"
#include "NightDestinations.h"
#include "NightFighter.h"
#include "Performer.h"
#include "NightMode.h"
#include "NightRules.h"
#include "NightSound.h"
#include "NightRadio.h"
#include "NightSupply.h"
#include "ProceduralMeshComponent.h"
#include "NightIsland.h"
#include "NightTraversal.h"
#include "Engine/World.h"

bool NightCheckWildlife(ANightMode& Mode,ANightFighter& Shooter);
bool NightFinaleTest(ANightMode& Mode,ANightFighter& Shooter);
void NightFieldTrips(ANightPilot& Pilot,ANightFighter& Hero,TFunctionRef<void(const TCHAR*)> Capture);
void NightOrchardChecks(ANightPilot& Pilot,ANightMode& Mode,ANightFighter& Hero,TFunctionRef<void(const TCHAR*)> Capture);
void NightArsenalChecks(ANightPilot& Pilot,ANightMode& Mode,ANightFighter& Hero,TFunctionRef<void(const TCHAR*)> Capture);

// Drive the authoritative path on real actors. Move the shared clock
// between transitions to avoid testing frame-rate dependent timeouts.
static bool CheckGroupAid(ANightFighter& Local)
{
    UWorld* World=Local.GetWorld();
    FActorSpawnParameters Args;
    Args.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Spawn=[&](int Index,FVector Delta)
    {
        auto* Pawn=World->SpawnActor<ANightFighter>(Local.GetActorLocation()+FVector(0.,0.,3500.)+Delta,
                                                   FRotator::ZeroRotator,Args);
        const FString Label=FString::Printf(TEXT("Medic%d"),Index);
        Pawn->Enter(Label,Label,TEXT("sol"),true,331+Index);
        Pawn->Gliding=false;
        Pawn->BotSquad=Index==4?9:8;
        return Pawn;
    };
    auto* Patient=Spawn(0,FVector::ZeroVector);
    auto* One=Spawn(1,FVector(155.,0.,0.));
    auto* Two=Spawn(2,FVector(-155.,0.,0.));
    auto* Three=Spawn(3,FVector(0.,155.,0.));
    auto* Enemy=Spawn(4,FVector(0.,-155.,0.));
    Patient->Downed=true;
    auto Near=[](float X,float Y){return FMath::IsNearlyEqual(X,Y,.005f);};
    auto Left=[&](){return Patient->RescueDue-Patient->Now();};
    if(Enemy->Revive(Patient) || !One->Revive(Patient) || !Near(Left(),5.f) ||
       One->Revive(Patient) || !Two->Revive(Patient) || !Near(Left(),2.5f))return false;
    Patient->RescueDue-=.75f;
    if(!Near(Patient->ReviveProgress(),.30f))return false;
    const float Before=Patient->ReviveProgress();
    if(!Three->Revive(Patient) || !Near(Left(),3.5f/3.f) || !Near(Patient->ReviveProgress(),Before))return false;
    One->StopRevive();
    if(Patient->Rescuer!=Two || !Near(Left(),1.75f) || !Near(Patient->ReviveProgress(),Before))return false;
    Three->SetActorLocation(Three->GetActorLocation()+FVector(0.,900.,0.));
    Patient->CheckRevive();
    if(Three->Helping || !Two->Helping || !Near(Left(),3.5f))return false;
    Two->StopRevive();
    if(Patient->RescueCount || Patient->Rescuer || Patient->ReviveProgress()!=0.f)return false;
    if(!One->Revive(Patient))return false;
    Patient->RescueDue-=1.5f;
    if(!Two->Revive(Patient) || !Near(Left(),1.75f) || !Near(Patient->ReviveProgress(),.3f))return false;
    Patient->RescueDue-=1.7f;
    Patient->CheckRevive();
    if(!Patient->Downed)return false;
    Patient->RescueDue-=.06f;
    Patient->CheckRevive();
    Patient->CheckRevive();
    if(!Patient->Standing() || Patient->Health!=ANightFighter::ReviveHealth ||
       Patient->Rescuer || Patient->RescueCount || One->Helping || Two->Helping ||
       One->Performance.Revives!=1 || Two->Performance.Revives!=0)return false;
    Patient->Downed=true;
    if(!One->Revive(Patient) || !Two->Revive(Patient))return false;
    Patient->Finish(10,TEXT("test"));
    if(One->Helping || Two->Helping || Patient->RescueCount || One->Raising || Two->Raising)return false;
    UE_LOG(LogTemp,Display,TEXT("Night shared aid passed. 5 / 2.5 / 1.667 seconds, handoff, cancellation, range, one credit, death"));
    return true;
}

void ANightPilot::TestPractice(TFunctionRef<void(const TCHAR*)> Capture)
{
    if(TestStep<0)return;
    auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
    auto* State=StateOfPlay();
    auto* Hero=Fighter();
    auto Fail=[&](const TCHAR* Why)
    {
        UE_LOG(LogTemp,Error,TEXT("Night practice failed step %d. %s"),TestStep,Why);
        TestStep=-1;
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    if(!Mode || !State || !Book || !Book->Temporary || GetNetMode()!=NM_Standalone)
        return Fail(TEXT("Temporary local session required"));
    if(!Greeted || TestClock<NextPhoto || TestClock<1.45f)return;
    if(TestStep==0)
    {
        FString Wanted;
        if(FParse::Value(FCommandLine::Get(),TEXT("NightSkin="),Wanted))Book->Select(Wanted);
        if(!ReadyToStart())return;
        ReviewKey=Book->Selected;
        Capture(TEXT("Lobby"));
        TestStep=1;
        NextPhoto=TestClock+.42f;
        return;
    }
    if(TestStep==1)
    {
        Invoke(TEXT("practice"));
        if(!State->Practice || State->Field!=1)return Fail(TEXT("Lobby could not start a tour"));
        ++TestStep;
        return;
    }
    if(TestStep==2 && (FParse::Param(FCommandLine::Get(),TEXT("NightRoads")) ||
                       FParse::Param(FCommandLine::Get(),TEXT("NightRange"))))
    {
        if(State->Phase!=ENightPhase::Countdown && Hero && Hero->Armed() && !Hero->Gliding && State->Elapsed()>.76f)
            NightFieldTrips(*this,*Hero,Capture);
        return;
    }
    if(TestStep==2 && FParse::Param(FCommandLine::Get(),TEXT("NightAudioProof")))
    {
        if(State->Phase!=ENightPhase::Countdown && Hero && Hero->Armed() && !Hero->Gliding && State->Elapsed()>.76f)
            GetWorld()->GetSubsystem<UNightSound>()->AudioProof(*Hero);
        return;
    }
    if(TestStep==2 && FParse::Param(FCommandLine::Get(),TEXT("NightHarvest")))
    {
        if(Hero && Hero->Armed() && State->Elapsed()>.76f)NightOrchardChecks(*this,*Mode,*Hero,Capture);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightLastShot")))
    {
        static int FirstDrop=INDEX_NONE;
        if(TestStep==2)
        {
            if(!Hero || !Hero->Armed() || State->Elapsed()<2.25f)return;
            FirstDrop=Mode->Items.Num();
            if(!NightFinaleTest(*Mode,*Hero))return Fail(TEXT("winning projectile"));
            Position=1;
            FieldSize=State->Field;
            Eliminations=Hero->Takedowns;
            Menu(ENightScreen::Result);
            ++TestStep;
            return;
        }
        const float Since=NightRules::Now(GetWorld())-State->Started;
        const float Slow=State->FinalShot.SlowSeconds();
        if(Since<Slow+.61f && !ShowingBurst())return Fail(TEXT("result obscured replay"));
        if(!Hero || Mode->Fighters.Num()!=2 || !IsValid(Mode->Fighters[1]))return Fail(TEXT("replay actors"));
        auto* Lost=Mode->Fighters[1].Get();
        if((Since<Slow-.1f && Lost->IsHidden()) || (Since>Slow+.23f && !Lost->IsHidden()))
            return Fail(TEXT("replay target timing"));
        if(FApp::CanEverRender() && ((Since<Slow-.05f && !Lost->PendingImpact.IsSet()) ||
            (Since>Slow+.23f && Lost->PendingImpact.IsSet())))return Fail(TEXT("impact timing"));
        if(!Mode->Items.IsValidIndex(FirstDrop))return Fail(TEXT("final rival left no loot"));
        for(int I=FirstDrop;I<Mode->Items.Num();++I)
        {
            const ANightSupply* Drop=Mode->Items[I];
            if(!IsValid(Drop))return Fail(TEXT("missing final drop"));
            if(Since<Slow-.05f && (!Drop->InFlight() || (Drop->Item && Drop->Item->IsVisible()) ||
                (Drop->Beacon && Drop->Beacon->IsVisible())))return Fail(TEXT("loot visible before impact"));
            if(Since>Slow+1.5f && (Drop->InFlight() || (FApp::CanEverRender() &&
                (!Drop->Item || !Drop->Item->IsVisible() || !Drop->Beacon || !Drop->Beacon->IsVisible()))))
                return Fail(TEXT("loot missing after impact"));
        }
        if(TestStep==3 && Since>Slow*.25f){Capture(TEXT("Flight"));++TestStep;}
        if(TestStep==4 && Since>Slow*.81f){Capture(TEXT("Approach"));++TestStep;}
        if(TestStep==5 && Since>Slow+.075f){Capture(TEXT("Contact"));++TestStep;}
        if(TestStep==6 && Since>Slow+.29f){Capture(TEXT("Shock"));++TestStep;}
        if(TestStep==7 && Since>Slow+2.2f){Capture(TEXT("Medal"));++TestStep;}
        if(TestStep==8 && Since>Slow+2.8f)
        {
            if(ShowingBurst() || Hero->CelebrationTime()<=0.f)return Fail(TEXT("podium handoff"));
            UE_LOG(LogTemp,Display,TEXT("Night final shot passed. Flight %.5f s slow %.3f s, %d timed drops"),State->FinalShot.Flight,Slow,Mode->Items.Num()-FirstDrop);
            TestStep=-1;
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if(TestStep==2 && FParse::Param(FCommandLine::Get(),TEXT("NightSharedAid")))
    {
        if(!Hero || !Hero->Armed() || State->Elapsed()<1.25f)return;
        if(!CheckGroupAid(*Hero))return Fail(TEXT("shared squad revive"));
        TestStep=-1;
        FPlatformMisc::RequestExit(false);
        return;
    }
    if(TestStep==2 && FParse::Param(FCommandLine::Get(),TEXT("NightWildlife")))
    {
        if(State->Phase!=ENightPhase::Battle || !Hero || !Hero->Armed() || State->Elapsed()<1.25f)return;
        if(!NightCheckWildlife(*Mode,*Hero))return Fail(TEXT("wildlife contact, death or score"));
        TestStep=-1;
        FPlatformMisc::RequestExit(false);
        return;
    }
    if(TestStep==2 && FParse::Param(FCommandLine::Get(),TEXT("NightArsenal")))
    {
        if(State->Phase!=ENightPhase::Countdown && Hero && Hero->Armed() && !Hero->Gliding && State->Elapsed()>.76f)
            NightArsenalChecks(*this,*Mode,*Hero,Capture);
        return;
    }
    if(TestStep==2 && FParse::Param(FCommandLine::Get(),TEXT("NightPassRun"))){TestPassRun();return;}
    if(TestStep==2 && FParse::Param(FCommandLine::Get(),TEXT("NightSnowRun"))){TestSnowRun();return;}
    static const bool RoofTest=FParse::Param(FCommandLine::Get(),TEXT("NightPracticeJump"));
    if(TestStep<=29)
    {
        if(!State->Practice || State->Field!=1 || Book->Committed() || !MatchTicket.IsEmpty() || Book->Games ||
           Book->Wins() || !Book->Pool().IsEmpty() || Book->Selected!=ReviewKey)
            return Fail(TEXT("Practice reserved or spent a skin"));
        if(State->Phase==ENightPhase::Countdown)return;
        if(!Hero || !Hero->Alive() || !Hero->Armed() || Mode->Fighters.Num()!=1 || State->Alive!=1 ||
            Mode->Chests.Num()==0 || Mode->Motors.Num()==0 || (!RoofTest && Mode->Items.Num()!=0))
            return Fail(TEXT("Wrong population, starting loadout or loot"));
        if(!Hero->Ride && State->Elapsed()<.56f)return;
        if(Hero->Gliding || !Hero->Body || Hero->Body->GliderVisible())return Fail(TEXT("Glider still deployed after travel"));
    }
    auto Tap=[&](FKey Key)
    {
        FInputKeyEventArgs Args{};
        Args.Key=Key;
        Args.Event=IE_Pressed;
        Args.AmountDepressed=1.f;
        InputKey(Args);
        Args.Event=IE_Released;
        Args.AmountDepressed=0.f;
        InputKey(Args);
    };
    auto Map=[&](){if(!InputMap)Tap(EKeys::M);};
    const float Wait=FApp::CanEverRender()?.67f:.25f;
    NextPhoto=TestClock+Wait;
    if(TestStep==2 && RoofTest)
    {
        // Use both map actions. Keep every opened chest, earlier drop and
        // damaged roof in the very same practice world for the next run.
        static int Step=0,Lap=0,Count=0,Cars=0,Prize=0;
        static double Start=0.;
        static FVector2D Last;
        static const FNightPavilion* Roof=nullptr;
        const auto& Plan=State->Island->Architecture;
        static TWeakObjectPtr<ANightChest> Box;
        const FString Label=FString::Printf(TEXT("Jump%d"),Lap);
        auto* Car=Mode->CourseCar.Get();
        if(Step==0)
        {
            if(!Lap)Cars=Mode->Motors.Num();
            Map();
            if(!InputMap)return Fail(TEXT("Jump map"));
            Capture(*(Label+TEXT("Map")));
        }
        else if(Step==1)
        {
            if(Lap%2 && FApp::CanEverRender())
            {
                auto* HUD=Cast<ANightHUD>(GetHUD());
                const auto* Button=HUD?HUD->Buttons.FindByPredicate([](const FNightBox& B){return B.Name==TEXT("roof_jump");}):nullptr;
                if(!Button)return Fail(TEXT("Missing jump button"));
                MovePointer((Button->Lo+Button->Hi)*.5);
                PointerPress();
                Pointer(false);
            }
            else if(Lap%2)Invoke(TEXT("roof_jump"));
            else Tap(EKeys::J);
            if(InputMap || !Mode->CourseCar.IsValid() || !HasMark || (Lap && Mark.Equals(Last,1.)) ||
               Mode->Motors.Num()!=Cars+1)return Fail(TEXT("Roof jump selection or duplicate car"));
            Last=Mark;
        }
        else if(Step==2)
        {
            if(!Car || Car->Seats()!=1 || ANightBuggy::Nearby(*Hero)!=Car)return Fail(TEXT("Buggy door"));
            Roof=Plan.Pavilions.FindByPredicate([&](const auto& Loft){return FVector2D::Distance(Loft.Toe,Last)<1200.;});
            if(!Roof)return Fail(TEXT("Jump marker"));
            const FVector2D Line=(Last-Roof->Toe).GetSafeNormal();
            const double Turns=FMath::RadiansToDegrees(FMath::Atan2((-Roof->Out)^Line,(-Roof->Out)|Line));
            UE_LOG(LogTemp,Display,TEXT("Night practice line %d run=%.1f turn=%.1f"),Lap,
                (Roof->Toe-FVector2D(Car->GetActorLocation()))|Line,Turns);
            Box.Reset();
            for(ANightChest* Chest:Mode->Chests)
                if(IsValid(Chest) && Chest->Closed() && Chest->Footing==Roof->Deck)
                    Box=Chest;
            if(!Box.IsValid() && !Lap)return Fail(TEXT("No chest on first jump"));
            Count=Mode->Items.Num();
            Capture(*(Label+TEXT("Start")));
        }
        else if(Step==3)
        {
            Tap(EKeys::E);
            if(!Car || Hero->Ride!=Car || Car->Driver!=Hero)return Fail(TEXT("Cannot board jump buggy"));
        }
        else if(Step==4)
        {
            HeldKeys.Add(EKeys::W);
            HeldKeys.Add(EKeys::LeftShift);
            Start=TestClock;
            NextPhoto=TestClock+.35f;
        }
        else if(Step==5)
        {
            if(!Car || Hero->Ride!=Car || TestClock-Start>5.)return Fail(TEXT("Did not leave roof"));
            const auto Along=(FVector2D(Car->GetActorLocation())-Last)|FVector2D(Car->GetActorForwardVector());
            NextPhoto=TestClock;
            if(!Car->Airborne() || Along<620.)return;
            if(Car->Speed()<900.f || Car->HP!=Car->MaxHP || (Box.IsValid() && Box->Closed()))
                return Fail(TEXT("Collision in jump"));
            if(!Plan.IsLive(Roof->Deck))return Fail(TEXT("Jump lost its deck"));
            for(int Id:Roof->Members)if(Plan.IsLive(Id))return Fail(TEXT("Jump missed roof"));
            if(Box.IsValid())++Prize;
            UE_LOG(LogTemp,Display,TEXT("Night practice jump %d mark %.0f %.0f speed %.0f chest %d"),
                Lap,Last.X,Last.Y,Car->Speed(),int(Box.IsValid()));
            Capture(*(Label+TEXT("Flight")));
        }
        else if(Step==6)
        {
            if(!Car || Hero->Ride!=Car || TestClock-Start>9.)return Fail(TEXT("Jump landing"));
            NextPhoto=TestClock;
            if(Car->Airborne())return;
            if(Mode->Items.Num()!=Count+(Box.IsValid()?2:0))return Fail(TEXT("Jump drops"));
            UE_LOG(LogTemp,Display,TEXT("Night practice landing %d hp=%d"),Lap,Car->HP);
            if(Car->HP!=Car->MaxHP)return Fail(TEXT("Damaged jump landing"));
            HeldKeys.Remove(EKeys::W);
            HeldKeys.Remove(EKeys::LeftShift);
            HeldKeys.Add(EKeys::SpaceBar);
            NextPhoto=TestClock+1.64f;
        }
        else
        {
            HeldKeys.Remove(EKeys::SpaceBar);
            Tap(EKeys::E);
            if(Hero->Ride)return Fail(TEXT("Jump exit"));
            int Laps=3;
            FParse::Value(FCommandLine::Get(),TEXT("NightPracticeLaps="),Laps);
            if(++Lap<Laps){Step=0;return;}
            UE_LOG(LogTemp,Display,TEXT("Night practice jumps passed %d launched, %d chests, %d items"),Lap,Prize,Mode->Items.Num());
            Invoke(TEXT("back"));
            Invoke(TEXT("leave"));
            TestStep=29;
            return;
        }
        ++Step;
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightHonk")))
    {
        FString Cue;
        int Expected=INDEX_NONE;
        if(FParse::Value(FCommandLine::Get(),TEXT("NightRadioCue="),Cue))
        {
            for(int I=0;I<NightRadio::Count;++I)
                if(Cue==NightRadio::Songs[I])Expected=I;
            if(Expected==INDEX_NONE)return Fail(TEXT("unknown radio cue"));
        }
        const bool Listen=Expected!=INDEX_NONE || FParse::Param(FCommandLine::Get(),TEXT("NightRadioListen"));
        auto Click=[&](bool Press)
        {
            FInputKeyEventArgs Args{};
            Args.Key=EKeys::LeftMouseButton;
            Args.Event=Press?IE_Pressed:IE_Released;
            Args.AmountDepressed=Press?1.f:0.f;
            InputKey(Args);
        };
        auto* Car=Hero?Hero->Ride.Get():nullptr;
        if(TestStep==2)
        {
            Hero->EquipRangePistol();
            Map();
            Invoke(TEXT("visit_runner"));
            if(InputMap)return Fail(TEXT("runner visit"));
            NextPhoto=TestClock+.87f;
        }
        else if(TestStep==3)
        {
            if(Expected!=INDEX_NONE)
            {
                // Wait for the requested opening song on the normal station clock.
                // This exercises the real driver controls without forcing a playback override.
                const uint32 Start=uint32(NightRules::Now(GetWorld()));
                if((uint32(State->Seed)+Start)%NightRadio::Count!=uint32(Expected))
                {
                    NextPhoto=TestClock+.05f;
                    return;
                }
            }
            Tap(EKeys::E);
            if(!Hero->Ride || Hero->Ride->Driver!=Hero || Hero->Ride->Seats()!=2)return Fail(TEXT("driver seat"));
            Car=Hero->Ride.Get();
            Tap(EKeys::R);
            if(!Car->RadioOn())return Fail(TEXT("driver radio input"));
            Capture(TEXT("SlopRadio"));
            Tap(EKeys::LeftMouseButton);
            FieldControls(.016f);
            Car->SendFrame();
            if(Car->Motor.Keys!=ANightBuggy::Horn)return Fail(TEXT("driver tap missing from network frame"));
            NextPhoto=TestClock+(Expected!=INDEX_NONE?17.f:Listen?14.f:.55f);
        }
        else if(TestStep==4)
        {
            if(!Car || (Car->Motor.Keys&ANightBuggy::Horn) || Hero->Performance.Shots)
                return Fail(TEXT("tap release or unintended driver attack"));
            if(Listen)
            {
                auto* Sound=GetWorld()->GetSubsystem<UNightSound>();
                if(!Sound || !Sound->PlayingRadio(Expected))return Fail(TEXT("car radio did not play expected cue"));
                if(Expected!=INDEX_NONE)
                {
                    UE_LOG(LogTemp,Display,TEXT("Night radio verified %s"),*Cue);
                    Sound->FinishBounce();
                }
            }
            Click(true);
            NextPhoto=TestClock+.72f;
        }
        else if(TestStep==5)
        {
            if(!Car || !(Car->Motor.Keys&ANightBuggy::Horn) || Hero->Performance.Shots)
                return Fail(TEXT("sustained horn"));
            if(FParse::Param(FCommandLine::Get(),TEXT("DeterministicAudio")) && Car->DriveMix.HornLevel<.5f)
                return Fail(TEXT("engine mix missing horn"));
            Blur();
            FieldControls(.016f);
            if(Car->Pedals&ANightBuggy::Horn)return Fail(TEXT("stuck horn on blur"));
            Click(true);
            FieldControls(.016f);
            if(!Car->Leave() || Car->RadioOn())return Fail(TEXT("driver exit and radio cutoff"));
            if(Car->Pedals&ANightBuggy::Horn)return Fail(TEXT("stuck horn on exit"));
            NextPhoto=TestClock+.61f;
        }
        else if(TestStep==6)
        {
            Car=ANightBuggy::Nearby(*Hero);
            if(!Car || !Car->Board(*Hero))return Fail(TEXT("reboard"));
            FieldControls(.016f);
            if(Car->Pedals&ANightBuggy::Horn)return Fail(TEXT("held horn transferred to new seat"));
            Click(false);
            if(!Car->Leave())return Fail(TEXT("second exit"));
            NextPhoto=TestClock+.62f;
        }
        else if(TestStep==7)
        {
            Car=ANightBuggy::Nearby(*Hero);
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Driver=GetWorld()->SpawnActor<ANightFighter>(Hero->GetActorLocation(),FRotator::ZeroRotator,Params);
            if(!Car || !Driver)return Fail(TEXT("passenger setup"));
            Driver->Enter(TEXT("driver"),TEXT("Pilot"),TEXT("sol"),true,52);
            Driver->Gliding=false;
            Driver->Travel()->SetMovementMode(MOVE_Walking);
            if(!Car->Board(*Driver) || !Car->Board(*Hero) || !Hero->Passenger())return Fail(TEXT("passenger seat"));
            NextPhoto=TestClock+.6f;
        }
        else if(TestStep==8)
        {
            Click(true);
            NextPhoto=TestClock+.28f;
        }
        else if(TestStep==9)
        {
            Click(false);
            if(!Car || !Hero->Passenger() || Hero->Performance.Shots<=0 || (Car->Pedals&ANightBuggy::Horn))
                return Fail(TEXT("passenger must fire instead"));
            Hero->Gear[Hero->Gun].Spare=18;
            Tap(EKeys::R);
            if(Hero->ReloadAt<=0.f || Car->RadioOn())return Fail(TEXT("passenger R must reload"));
            UE_LOG(LogTemp,Display,TEXT("Night radio passed. Driver input, exit, passenger reload."));
            UE_LOG(LogTemp,Display,TEXT("Night horn passed. Tap, hold, frame, blur, seat, passenger attack."));
            TestStep=-1;
            FPlatformMisc::RequestExit(false);
            return;
        }
        ++TestStep;
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightGearKeys")))
    {
        // Exercise real input down/up, the authoritative heal and the result
        // card together, without touching an account or a saved locker.
        switch(TestStep)
        {
            case 2:
                Hero->EquipRangePistol();
                Hero->Health=21;
                Hero->Tonics=2;
                Hero->SyncStacks();
                Tap(EKeys::F);
                if(!Hero->Mallet || Hero->HealAt>0)return Fail(TEXT("F must equip the hammer"));
                break;
            case 3:
                Capture(TEXT("HammerKey"));
                break;
            case 4:
                Tap(EKeys::F);
                if(Hero->Mallet || Hero->Tonics!=2)return Fail(TEXT("F must return to the pistol"));
                Tap(EKeys::G);
                if(Hero->HealAt<=0 || Hero->Mallet)return Fail(TEXT("G must use nectar"));
                break;
            case 5:
                if(Hero->HealAt>0)return;
                if(Hero->Health!=76 || Hero->Tonics!=1)return Fail(TEXT("One dose on G"));
                Tap(EKeys::H);
                if(Hero->HealAt<=0)return Fail(TEXT("H remains a healing shortcut"));
                break;
            case 6:
                if(Hero->HealAt>0)return;
                if(Hero->Health!=100 || Hero->Tonics!=0)return Fail(TEXT("One dose on H"));
                Tap(EKeys::F1);
                break;
            case 7:
                Capture(TEXT("Bindings"));
                break;
            case 8:
                Tap(EKeys::Escape);
                if(Modal==ENightPopup::Pause)Tap(EKeys::Escape);
                if(Modal!=ENightPopup::None)return Fail(TEXT("Close Controls"));
                TestStep=40;
                return;
            case 40:case 42:case 44:case 46:
            {
                Position=TestStep==44?35:1;
                FieldSize=100;
                Eliminations=5;
                const FString TicketId=FString::Printf(TEXT("score%d"),TestStep);
                if(!Book->Reserve(TicketId,ReviewKey,FieldSize) ||
                   !Book->Resolve(TicketId,Position,FieldSize,Eliminations))return Fail(TEXT("Result tally"));
                ReportRows.SetNum(1);
                ReportRows[0].Damage=663;
                Reason=TEXT("Fizz");
                ResultTime=Time()-1.f;
                Menu(ENightScreen::Result);
                break;
            }
            case 41:Capture(TEXT("FirstWin"));break;
            case 43:Capture(TEXT("CleanRecord"));break;
            case 45:Capture(TEXT("SkinRecord"));break;
            case 47:Capture(TEXT("CrestAndRecord"));break;
            default:
                UE_LOG(LogTemp,Display,TEXT("Night gear keys F G H and four skin records passed"));
                FPlatformMisc::RequestExit(false);
                return;
        }
        ++TestStep;
        return;
    }
    if(TestStep==2)
    {
        Capture(TEXT("Start"));
        if(Hero->Travel()->IsFalling())return Fail(TEXT("Arrival is above the ground"));
    }
    else if(TestStep==3)
    {
        Map();
        Capture(TEXT("Map"));
    }
    else if(TestStep>=4 && TestStep<12)
    {
        const int I=TestStep-4;
        if(I && SavedTake!=I)
        {
            const auto& Where=NightDestinations::Districts()[ANightIsland::Places().Num()+I-1];
            if(InputMap || Hero->Travel()->IsFalling() ||
               FVector2D::Distance(Where.At,FVector2D(Hero->GetActorLocation()))>Where.Flatten+3100.)
                return Fail(TEXT("Bad fort arrival"));
            Capture(*FString::Printf(TEXT("Fort%d"),I-1));
            SavedTake=I;
            return;
        }
        Map();
        static const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight};
        if(!InputMap)return Fail(TEXT("M did not open map"));
        Tap(Keys[I]);
        if(InputMap)return Fail(TEXT("Could not reach a fort"));
    }
    else if(TestStep==12)
    {
        // The district list can continue beyond the fort shortcuts.
        const auto* Last=NightReach::Lots().FindByPredicate([](const auto& Lot){return Lot.Kind==40+NightDestinations::FortCount-1;});
        if(!Last || FVector::Dist2D(Last->Origin,Hero->GetActorLocation())>Last->Radius+3100. || Hero->Travel()->IsFalling())
            return Fail(TEXT("Last fort arrival"));
        Capture(TEXT("Fort7"));
    }
    else if(TestStep==13)
    {
        Map();
        Invoke(TEXT("rain"));
        NextPhoto=TestClock+2.1f;
    }
    else if(TestStep==14)
    {
        if(!State->PracticeRain || State->Circle().Contains(Hero->GetActorLocation()) || Hero->Health!=100)
            return Fail(TEXT("Training rain or health"));
        Capture(TEXT("Rain"));
    }
    else if(TestStep==15)
    {
        Map();
        Invoke(TEXT("rain"));
        if(State->PracticeRain || !State->Circle().Contains(Hero->GetActorLocation()))return Fail(TEXT("Rain toggle"));
        Map();
        Mark=ANightIsland::Places()[0].At;
        HasMark=true;
        Capture(TEXT("Waypoint"));
    }
    else if(TestStep==16)
    {
        Invoke(TEXT("visit_mark"));
        if(HasMark || InputMap || FVector2D(Hero->GetActorLocation()).Size()>4100.)return Fail(TEXT("Waypoint ignored"));
    }
    else if(TestStep==17)
    {
        if(Hero->Travel()->IsFalling())return Fail(TEXT("Waypoint above the ground"));
        Capture(TEXT("Plaza"));
        SavedTake=0;
    }
    else if(TestStep==18)
    {
        Map();
        Invoke(SavedTake==0?TEXT("visit_car"):SavedTake==1?TEXT("visit_runner"):TEXT("visit_rover"));
        if(InputMap)return Fail(TEXT("No accessible vehicle"));
    }
    else if(TestStep==19)
    {
        const auto* Near=ANightBuggy::Nearby(*Hero);
        if(!Near || Near->Seats()!=(1<<SavedTake))return Fail(TEXT("Wrong layout or outside boarding range"));
        Capture(SavedTake==0?TEXT("Garage"):SavedTake==1?TEXT("Runner"):TEXT("Rover"));
    }
    else if(TestStep==20)
    {
        Tap(EKeys::E);
        if(!Hero->Ride || Hero->Ride->Seats()!=(1<<SavedTake))return Fail(TEXT("Cannot board requested model"));
        NextPhoto=TestClock+1.3f;
    }
    else if(TestStep==21)
    {
        Capture(SavedTake==0?TEXT("Driver"):SavedTake==1?TEXT("DriveRunner"):TEXT("DriveRover"));
        if(Mode->Visit(this,4) || Mode->Visit(this,NightDestinations::Rover))
            return Fail(TEXT("Vehicle bypassed restrictions"));
    }
    else if(TestStep==22)
    {
        Tap(EKeys::E);
        if(Hero->Ride)return Fail(TEXT("Could not get out"));
        if(++SavedTake<3){TestStep=18;return;}
        Map();
        Tap(EKeys::Nine);
        if(InputMap || !Mode->CourseCar.IsValid())return Fail(TEXT("Pass key did not create a training buggy"));
    }
    else if(TestStep==23)
    {
        const auto* Car=Mode->CourseCar.Get();
        if(!Car || ANightBuggy::Nearby(*Hero)!=Car || !HasMark ||
            FVector2D::Distance(Mark,FVector2D(NightDestinations::SnowCrest))>1. ||
            FVector::Dist2D(Car->GetActorLocation(),NightDestinations::SnowFoot)>5.)
            return Fail(TEXT("Bad buggy arrival on pass"));
        Capture(TEXT("PassFoot"));
        Tap(EKeys::E);
        if(Hero->Ride!=Car)return Fail(TEXT("Cannot board pass buggy"));
        NextPhoto=TestClock+1.2f;
    }
    else if(TestStep==24)
    {
        Capture(TEXT("PassDriver"));
        if(Mode->Visit(this,NightDestinations::SnowSlide))return Fail(TEXT("Cannot warp a driver to the summit"));
        Tap(EKeys::E);
        if(Hero->Ride)return Fail(TEXT("Could not leave the training buggy"));
        Map();
        Tap(EKeys::Zero);
    }
    else if(TestStep==25)
    {
        if(InputMap || Mode->CourseCar.IsValid() || !HasMark || Hero->Travel()->IsFalling() ||
           FVector2D::Distance(Mark,FVector2D(NightDestinations::SnowFoot))>1. ||
           FVector::Dist2D(Hero->GetActorLocation(),NightDestinations::SnowCrest)>18.)
            return Fail(TEXT("Bad pass summit arrival"));
        Capture(TEXT("PassCrest"));
        Map();
        Invoke(TEXT("pass_up"));
    }
    else if(TestStep==26)
    {
        const auto Last=Mode->CourseCar;
        if(!Last.IsValid() || ANightBuggy::Nearby(*Hero)!=Last.Get())return Fail(TEXT("Pass button did not place car"));
        const int Count=Mode->Motors.Num();
        Map();
        Invoke(TEXT("pass_up"));
        if(InputMap || Last.IsValid() || !Mode->CourseCar.IsValid() || Mode->Motors.Num()!=Count)
            return Fail(TEXT("Repeated pass start left another car"));
    }
    else if(TestStep==27)
    {
        if(!Mode->CourseCar.IsValid() || ANightBuggy::Nearby(*Hero)!=Mode->CourseCar.Get())
            return Fail(TEXT("Replacement car is inaccessible"));
        Map();
        Invoke(TEXT("pass_down"));
        SavedTake=ScorePhoto=0;
    }
    else if(TestStep==28)
    {
        if(SavedTake==0 && ScorePhoto==0 && (InputMap || Mode->CourseCar.IsValid() || Hero->Travel()->IsFalling() ||
           FVector::Dist2D(Hero->GetActorLocation(),NightDestinations::SnowCrest)>18.))
            return Fail(TEXT("Pass slide button did not reach crest"));
        if(FParse::Param(FCommandLine::Get(),TEXT("NightWallRun")) && SavedTake<4)
        {
            auto* Car=Mode->CourseCar.Get();
            auto& Site=*State->Island;
            const FString Prefix=FString::Printf(TEXT("Wall%d"),SavedTake);
            if(ScorePhoto>1 && (!Car || Car->Seats()!=4 || Car->PracticeSkins.Num()!=3 ||
                Car->PracticeSkins.Contains(Hero->Skin) || Car->PracticePanel==INDEX_NONE))
                return Fail(TEXT("Wrong training crew"));
            if(ScorePhoto==0)
            {
                Map();
                if(!InputMap)return Fail(TEXT("Wall run map"));
                const auto* Available=NightDestinations::NextWall(Site);
                if(!Available || Available->Number!=SavedTake+1)return Fail(TEXT("Incorrect wall order"));
                Capture(*(Prefix+TEXT("Map")));
                ++ScorePhoto;
                return;
            }
            if(ScorePhoto==1)
            {
                if(!InputMap)return Fail(TEXT("Wall run map closed"));
                const TWeakObjectPtr<ANightBuggy> Old=Mode->CourseCar;
                if(SavedTake%2)Invoke(TEXT("wall_run"));else Tap(EKeys::B);
                if(InputMap || Old.IsValid() || !Mode->CourseCar.IsValid() || !HasMark)
                    return Fail(TEXT("No available wall run"));
                NextPhoto=TestClock+1.25f;
            }
            else if(ScorePhoto==2)
            {
                if(Hero->Ride || Car->HasDriver() || Car->Aboard()!=3 || Car->FreeSeat()!=0 ||
                   !Site.Architecture.IsLive(Car->PracticePanel) || ANightBuggy::Nearby(*Hero)!=Car)
                    return Fail(TEXT("Driver cannot reach the crew"));
                if(FApp::CanEverRender() && Car->PracticeCrew.Num()!=3)
                    return Fail(TEXT("Incomplete practice passengers"));
                Capture(*(Prefix+TEXT("Board")));
            }
            else if(ScorePhoto==3)
            {
                Tap(EKeys::E);
                if(Hero->Ride!=Car || Car->Driver!=Hero || Car->Aboard()!=4 || Car->FreeSeat()!=INDEX_NONE)
                    return Fail(TEXT("Wrong driver or crew count"));
                NextPhoto=TestClock+1.3f;
            }
            else if(ScorePhoto==4)
            {
                Capture(*(Prefix+TEXT("Seated")));
                HeldKeys.Add(EKeys::W);
                NextPhoto=TestClock+2.15f;
            }
            else if(ScorePhoto==5)
            {
                if(Hero->Ride!=Car || !Site.Architecture.IsLive(Car->PracticePanel) || Car->Speed()<1700.f)
                    return Fail(TEXT("No run up to wall"));
                Capture(*(Prefix+TEXT("Approach")));
                NextPhoto=TestClock+.80f;
            }
            else if(ScorePhoto==6)
            {
                Capture(*(Prefix+TEXT("Strike")));
                NextPhoto=TestClock+1.05f;
            }
            else if(ScorePhoto==7)
            {
                HeldKeys.Remove(EKeys::W);
                HeldKeys.Add(EKeys::SpaceBar);
                if(Hero->Ride!=Car || Car->Driver!=Hero || Car->HP<=0 || Car->HP==Car->MaxHP ||
                   Car->Aboard()!=4 || Site.Architecture.IsLive(Car->PracticePanel))
                    return Fail(TEXT("Missed wall or lost a seat"));
                const double Metres=FVector2D::Distance(Mark,FVector2D(Car->GetActorLocation()))*.01;
                UE_LOG(LogTemp,Display,TEXT("Night wall run %d broke panel %d, %.2f m from mark, %d hull %d aboard"),
                    SavedTake,Car->PracticePanel,Metres,Car->HP,Car->Aboard());
                if(FApp::CanEverRender())
                {
                    for(int I=0;I<3;++I)
                    {
                        const auto* Model=Car->PracticeCrew[I].Get();
                        const FTransform Seat=Car->SeatAt(I+1);
                        if(!IsValid(Model) || !Model->Rig || Model->Skeleton().IsEmpty() ||
                           Model->bHiddenInGame || Model->PropId()!=-1 ||
                           FVector::Dist(Seat.TransformPosition(FVector(0,0,-88)),Model->GetComponentLocation())>.05)
                            return Fail(TEXT("Passenger moved off the seat"));
                    }
                }
                Capture(*(Prefix+TEXT("Result")));
                NextPhoto=TestClock+.95f;
            }
            else
            {
                HeldKeys.Remove(EKeys::SpaceBar);
                Tap(EKeys::E);
                if(Hero->Ride || Car->HasDriver() || Car->Aboard()!=3 || Car->FreeSeat()!=0)
                    return Fail(TEXT("Practice passenger took the wheel"));
                if(++SavedTake==4)
                {
                    if(NightDestinations::NextWall(Site) || Mode->Visit(this,NightDestinations::WallRun))
                        return Fail(TEXT("A broken wall returned"));
                    Map();
                    Invoke(TEXT("pass_down"));
                    if(Mode->CourseCar.IsValid())return Fail(TEXT("Practice Rover survived reset"));
                }
                ScorePhoto=0;
                return;
            }
            ++ScorePhoto;
            return;
        }
        Invoke(TEXT("back"));
        Invoke(TEXT("leave"));
        Capture(TEXT("Leave"));
    }
    else if(TestStep==29)
    {
        Invoke(TEXT("quitround"));
        if(InBattle() || State->Practice)return Fail(TEXT("Still on island"));
    }
    else if(TestStep==30)
    {
        const auto* Unused=Book->Find(ReviewKey);
        if(!Unused || Unused->Right!=ENightRight::Trial || !Book->Results.IsEmpty() || Book->Committed() ||
           !Book->Pool().IsEmpty() || Book->Games || Book->Wins() || !Mode->Fighters.IsEmpty() ||
           !Mode->Chests.IsEmpty() || !Mode->Motors.IsEmpty() || !Mode->Items.IsEmpty())
            return Fail(TEXT("Practice leaked into the locker or next game"));
        Capture(TEXT("Home"));
        UE_LOG(LogTemp,Display,TEXT("Night practice returned with %s still a trial and no results."),*ReviewKey);
    }
    else if(TestStep==31)
    {
        Ready();
        if(State->Practice || State->Field!=NightRules::SoloSize)return Fail(TEXT("Regular match unavailable"));
    }
    else if(TestStep==32)
    {
        if(State->Phase==ENightPhase::Countdown){NextPhoto=TestClock+.15f;return;}
        // Guardians can join the actor list before the first drop tick.
        // Require the full player field regardless of boss spawn timing.
        int Players=0;
        for(ANightFighter* F:Mode->Fighters)
        {
            if(!IsValid(F))return Fail(TEXT("Invalid fighter at drop"));
            if(!F->Guardian)++Players;
            else if(!State->Guardians.Contains(F))return Fail(TEXT("Unregistered guardian at drop"));
        }
        if(!Hero || !Book->Committed() || State->Alive<2 || State->Practice || Players!=NightRules::SoloSize)
            return Fail(TEXT("Trial not committed on the next actual drop"));
        UE_LOG(LogTemp,Display,TEXT("Night rematch contestants %d guardians %d"),Players,Mode->Fighters.Num()-Players);
        NextPhoto=TestClock+.68f;
    }
    else if(TestStep==33)
    {
        Capture(TEXT("RealDrop"));
    }
    else if(TestStep==34)
    {
        Invoke(TEXT("quitround"));
    }
    else
    {
        if(Book->Results.Num()!=1 || Book->Games!=1 || Book->Wins()!=0 || Book->Committed() ||
            !Book->Pool().Contains(ReviewKey))return Fail(TEXT("Incorrect settlement on real departure"));
        const TCHAR* Coverage=RoofTest?TEXT("Roof jumps"):TEXT("Eight forts, storm, marked travel, 1/2/4 seat travel and boarding, Snowcap Pass keys and buttons");
        UE_LOG(LogTemp,Display,TEXT("Night practice passed. %s, untouched trial, regular %d-player rematch and one forfeiture."),Coverage,NightRules::SoloSize);
        TestStep=-1;
        FPlatformMisc::RequestExit(false);
        return;
    }
    ++TestStep;
}
#endif
