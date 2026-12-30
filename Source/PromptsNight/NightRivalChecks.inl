#if !UE_BUILD_SHIPPING
#include "Components/BoxComponent.h"
#include "NightBotCrew.h"
#include "NightPaving.h"
#include "NightEvents.h"

// Run with -NightSandbox -NightExercise=sights -NightRivals -NightFly
// -NightHz=30. The regular sights fixture isolates the host and one rival.
bool ANightFighter::CheckRival(ANightFighter& Shooter,int Frame)
{
    using namespace NightBots;
    auto Fail=[](const TCHAR* Reason)
    {
        UE_LOG(LogTemp,Error,TEXT("Night rivals failed: %s"),Reason);
        FPlatformMisc::RequestExitWithStatus(false,7);
        return true;
    };
#include "NightBotChecks.inl"
    if(Frame==0)
    {
        FRandomStream Actual(317),Expected(317);
        int QuickModels=0;
        for(int Kind=0;Kind<NightRules::Ammo;++Kind)
        for(int Variant=0;Variant<NightRules::Variants;++Variant)
        {
            const auto& Weapon=NightRules::Gun(Kind,Variant);
            if(Weapon.Repeating)continue;
            const FString Model=Weapon.Name;
            const bool Quick=Model==TEXT("Gavel") || Model==TEXT("Horizon");
            QuickModels+=int(Quick);
            const float Wait=Quick?Expected.FRandRange(.038f,.175f):Expected.FRandRange(.076f,.35f);
            if(!FMath::IsNearlyEqual(SemiAutoPause(Kind,Variant,Actual),Wait) ||
               Actual.GetCurrentSeed()!=Expected.GetCurrentSeed())
                return Fail(TEXT("semi-auto follow-up timing or draw count"));
        }
        if(QuickModels!=2)return Fail(TEXT("expected semi-auto Gavel and Horizon"));

        FRandomStream Coin(64);
        int Fled=0;
        for(int I=0;I<10000;++I)
        {
            FRecovery State;
            if(State.Decide(41,0.f,Coin))return Fail(TEXT("premature retreat"));
            const bool Run=State.Decide(40,.1f,Coin);
            const auto Seed=Coin.GetCurrentSeed();
            for(int J=1;J<25;++J)
                if(State.Decide(40-J,J*.2f,Coin)!=Run || Coin.GetCurrentSeed()!=Seed)
                    return Fail(TEXT("reroll while wounded"));
            if(State.Decide(25,10.f,Coin) || State.Decide(80,11.f,Coin) ||
               State.Rolled || Coin.GetCurrentSeed()!=Seed)return Fail(TEXT("timeout or reset"));
            State.Decide(27,12.f,Coin);
            if(!State.Rolled || Seed==Coin.GetCurrentSeed())return Fail(TEXT("second encounter"));
            Fled+=Run;
        }
        UE_LOG(LogTemp,Display,TEXT("Night rivals: %d/10000 retreat rolls, no repeat draws on 240000 plans."),Fled);
        if(Fled<4800 || Fled>5200)return Fail(TEXT("recovery odds"));

        const auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
        const auto& Land=*Host->Match->Island;
        const auto Zone=Host->Match->Circle();
        FRandomStream Draw(791);
        int Moves=0,Closer=0,Further=0;
        double Old=0.,New=0.;
        for(int I=0;I<2048;++I)
        {
            const FVector Here=Ramble(Land,Zone,Draw);
            const FVector Player=Ramble(Land,Zone,Draw);
            const FVector Forward=FVector::ForwardVector.RotateAngleAxis(Draw.FRandRange(-180.f,180.f),FVector::UpVector);
            FNotes A,B;
            FRandomStream Baseline(Draw.GetUnsignedInt());
            FRandomStream Biased=Baseline;
            const FVector Plain=NextErrand(A,Land,Zone,Here,Forward,Baseline,{});
            const FVector Near=NextErrand(B,Land,Zone,Here,Forward,Biased,MakeArrayView(&Player,1));
            if(Near.ContainsNaN() || B.Calls.Num()>A.Calls.Num()+1)return Fail(TEXT("invalid stop"));
            const double D=FVector::Dist2D(Player,Near);
            const double Start=FVector::Dist2D(Player,Here);
            Old+=FVector::Dist2D(Player,Plain);
            New+=D;
            ++Moves;
            Closer+=D<Start;
            Further+=D>Start;
        }
        UE_LOG(LogTemp,Display,TEXT("Night rivals: %d trips, %d closer, %d further; average remaining distance %.1f -> %.1f m"),
            Moves,Closer,Further,.01*Old/Moves,.01*New/Moves);
        if(New>=Old || Closer<=Further || Further<100)return Fail(TEXT("direction bias"));
        const auto Anchor=Shooter.GetActorLocation();
        auto* Screen=GetWorld()->SpawnActor<AActor>();
        auto* Wall=NewObject<UBoxComponent>(Screen);
        Screen->SetRootComponent(Wall);
        Wall->SetMobility(EComponentMobility::Static);
        Wall->SetBoxExtent(FVector(32,940,500));
        Wall->SetWorldLocation(Anchor+FVector(-840,1040,50));
        Wall->SetCollisionProfileName(TEXT("BlockAll"));
        Wall->SetGenerateOverlapEvents(false);
        Wall->RegisterComponent();
        Bot=Staged=Gliding=false;
        SetActorHiddenInGame(false);
        SetActorEnableCollision(true);
        SetActorTickEnabled(true);
        SetActorLocationAndRotation(ANightIsland::At(Anchor.X-1480,Anchor.Y,98.),FRotator::ZeroRotator,false,
            nullptr,ETeleportType::TeleportPhysics);
        GetCharacterMovement()->StopMovementImmediately();
        GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        Health=100;
        Tonics=1;
        Shield=0;
        Skin=TEXT("sumi");
        if(!Body->Dress(Skin))return Fail(TEXT("costume"));
    }
    if(Frame==15)
    {
        if(!Clear(this,AimOrigin(),Shooter.AimOrigin(),&Shooter))return Fail(TEXT("fixture already sheltered"));
        BotNotes.Reset();
        Bot=true;
        for(int Seed=1;Seed<100;++Seed)
        {
            Strategy.Initialize(Seed);
            auto Preview=Strategy;
            Preview.FRand();
            if(Preview.FRand()<.5f)break;
        }
        Hurt(68,&Shooter,NightRules::Rifle,GetActorLocation(),FVector::ZeroVector,false);
    }
    if(Frame>=17 && Frame%15==2)
    {
        const FVector Delta=GetActorLocation()-Shooter.GetActorLocation();
        UE_LOG(LogTemp,Display,TEXT("Night rivals frame %d, %.0f %.0f hp %d, nectar %d, healing %.2f, retreat %d"),
            Frame,Delta.X,Delta.Y,Health,Tonics,HealPhase(),int(RecallPlans().Escape.Until>Now()));
    }
    if(Frame>15 && HealAt>=0 && !Sheltered(*this,Shooter.AimOrigin(),GetCharacterMovement()->GetActorFeetLocation()))
        return Fail(TEXT("drank in line of sight"));
    if(Frame>15 && Health==87)
    {
        if(Tonics!=0 || HealAt>=0 || Frame<80)return Fail(TEXT("healing cost or timer"));
        UE_LOG(LogTemp,Display,TEXT("Night rivals passed: struck at 100, broke sight, drank one Nectar at 32, recovered to 87."));
        return true;
    }
    if(Frame>330)return Fail(TEXT("cover and healing timeout"));
    return false;
}
#endif
