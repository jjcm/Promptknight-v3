#include "NightPilot.h"
#if !UE_BUILD_SHIPPING
#include "NightFighter.h"
#include "NightMode.h"
#include "NightRules.h"
#include "NightSound.h"
#include "NightSupply.h"
#include "NightUse.h"
#include "Engine/World.h"
#include "InputKeyEventArgs.h"
#include "Components/BoxComponent.h"
#include "Performer.h"

using namespace NightRules;
namespace
{
struct FArsenalCourse
{
    int Step=0,Kind=0,Model=0,Shots=0;
    float Since=-1,Started=-1;
    TWeakObjectPtr<ANightSupply> Target;
    TWeakObjectPtr<UBoxComponent> Cover;
    FNightSlot Old;
    FVector Floor;

    void Run(ANightPilot& Pilot,ANightMode& Mode,ANightFighter& Hero,TFunctionRef<void(const TCHAR*)> Capture)
    {
        if(Step<0)return;
        const float Clock=Pilot.Time();
        const float Age=Clock-Since;
        auto To=[&](int N){Since=Clock;Step=N;};
        auto Fail=[&](const TCHAR* Problem)
        {
            UE_LOG(LogTemp,Error,TEXT("Arsenal failed step %d gun %d/%d age %.3f: %s"),Step,Kind,Model,Age,Problem);
            To(-1);
            FPlatformMisc::RequestExitWithStatus(false,1);
        };
        auto Key=[&](bool Press)
        {
            FInputKeyEventArgs Args{};
            Args.Key=EKeys::E;
            Args.Event=Press?IE_Pressed:IE_Released;
            Args.AmountDepressed=Press?1.f:0.f;
            Pilot.InputKey(Args);
        };
        auto Spawn=[&](int Family,int Variant,double X,int Rank=0)
        {
            auto* Loot=Mode.TestParcel(Floor+FVector(X,0,0),Family);
            check(Loot);
            Loot->Cargo.Variant=Variant;
            Loot->Cargo.Tier=Rank;
            Loot->Assemble();
            Target=Loot;
        };
        auto Clear=[&]()
        {
            for(ANightSupply* Loot:Mode.Items)if(IsValid(Loot))Loot->Destroy();
            Mode.Items.Reset();
        };
        auto* Loot=Target.Get();
        auto& Slot=Hero.Gear[Kind];
        const auto& Stats=NightRules::Gun(Kind,Model);
        if(Step && Age>6.)return Fail(TEXT("timeout"));
        switch(Step)
        {
        case 0:
        {
            Started=Clock;
            Floor=Hero.GetActorLocation()-FVector(0,0,88);
            Pilot.SetControlRotation(FRotator(-16.,0.,0.));
            TSet<FString> Types;
            for(int I=0;I<Ammo;++I)for(int J=0;J<Variants;++J)
            {
                const auto& Base=NightRules::Gun(I,J);
                Types.Add(Base.Name);
                if(!Base.Trait || Base.Magazine<1 || Base.Supply<Base.Magazine)return Fail(TEXT("invalid model"));
                for(int Level=0;Level<=MaxTier;++Level)
                {
                    const auto StatsAt=RankedGun(I,Level,J);
                    if(StatsAt.Magazine!=Base.Magazine || StatsAt.Interval!=Base.Interval ||
                       StatsAt.Damage<Base.Damage || StatsAt.Reload>Base.Reload ||
                       (Level && (StatsAt.Spread>=Base.Spread || StatsAt.Damage<=Base.Damage)))
                        return Fail(TEXT("model tier drift"));
                }
            }
            if(Types.Num()!=Ammo*Variants)return Fail(TEXT("duplicate names"));
            if(NightRules::Gun(Sniper,1).Magazine!=1 || NightRules::Gun(Sniper,2).Magazine!=5)
                return Fail(TEXT("sniper capacity"));
            To(1);
            break;
        }
        case 1:
            Spawn(Kind,Model,64.);
            To(2);
            break;
        case 2:
            if(Age<.24)return;
            if(!Loot || Slot.Equipped || FNightUse(Hero).Item!=Loot)return Fail(TEXT("new model needs E"));
            Key(true);
            Key(false);
            if(Target.IsValid() || !Slot.Matches(Model) || Slot.Loaded!=Stats.Magazine || Slot.Spare!=Stats.Supply)
                return Fail(TEXT("first weapon"));
            To(3);
            break;
        case 3:
            if(Age<.57)return;
            if(Hero.Gun!=Kind || Hero.UsingTool() || !Hero.ReadyToFire())return Fail(TEXT("draw"));
            if(FApp::CanEverRender() && (Hero.Body->PropId()!=Kind || Hero.Body->PropModel()!=Model))
                return Fail(TEXT("displayed weapon model"));
            if(Kind==Rifle && Model==0)Capture(TEXT("Rifle"));
            Hero.Trigger(true);
            Hero.Trigger(false);
            ++Shots;
            if(Slot.Loaded!=Stats.Magazine-1)return Fail(TEXT("firing"));
            To(4);
            break;
        case 4:
            if(Age<.22)return;
            Spawn(Kind,Model,66.);
            To(5);
            break;
        case 5:
            if(Age<.35)return;
            if(Loot || Slot.Tier!=1 || Slot.Spare!=Stats.Supply*2)return Fail(TEXT("automatic rarity"));
            if(Model==2)
            {
                if(Kind==Sniper)
                {
                    To(15);
                    return;
                }
                ++Kind;
                Model=0;
                To(1);
                return;
            }
            Old=Slot;
            ++Model;
            Spawn(Kind,Model,113.,2);
            To(6);
            break;
        case 6:
            if(Age<.24)return;
            if(!Loot || !Hero.DifferentModel(*Loot) || !Hero.CanTake(*Loot))return Fail(TEXT("replacement"));
            Hero.Pickup(Loot);
            Key(true);
            Key(false);
            To(7);
            break;
        case 7:
            if(Age<TradeSeconds+.06f)return;
            if(!Loot || Slot.Variant!=Old.Variant || Slot.Tier!=Old.Tier)return Fail(TEXT("tap or direct replacement"));
            Key(true);
            To(8);
            break;
        case 8:
            if(Age<.26)return;
            if(!Loot || Pilot.TradeProgress(Loot)<.15f || Slot.Variant==Model)return Fail(TEXT("short hold"));
            if(Kind==Sniper || Kind==Rifle)Capture(*FString::Printf(TEXT("Hold%d%d"),Kind,Model));
            if(Kind==Pistol && Model==1)
            {
                Key(false);
                To(9);
            }
            else To(12);
            break;
        case 9:
            if(Age<.7)return;
            if(!Loot || Slot.Variant==Model)return Fail(TEXT("release cancel"));
            Key(true);
            To(10);
            break;
        case 10:
            if(Age<.1f)return;
            {
                auto* Wall=NewObject<UBoxComponent>(&Mode);
                Wall->SetBoxExtent(FVector(5.,85.,150.));
                Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                Wall->SetCollisionResponseToAllChannels(ECR_Ignore);
                Wall->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
                Wall->SetWorldLocation(Floor+FVector(68.,0.,95.));
                // Use the game mode as the owner to leave the wall in the
                // pickup trace, which ignores the fighter's components.
                Wall->RegisterComponent();
                Cover=Wall;
            }
            To(11);
            break;
        case 11:
            if(Age<.75)return;
            Key(false);
            if(!Loot || Slot.Variant==Model || Hero.ClosestSupply())return Fail(TEXT("through cover"));
            if(auto* Wall=Cover.Get())Wall->DestroyComponent();
            Key(true);
            To(12);
            break;
        case 12:
            if(Age<TradeSeconds+.18f)return;
            Key(false);
            if(Loot || Slot.Tier!=2 || !Slot.Matches(Model) || Slot.Spare!=Stats.Supply || Slot.Loaded!=Stats.Magazine ||
                Mode.Items.Num()!=1)return Fail(TEXT("held exchange"));
            {
                const auto& Drop=Mode.Items[0]->Cargo;
                if(Drop.Tier!=Old.Tier || Drop.Variant!=Old.Variant || Drop.Loaded!=Old.Loaded || Drop.Reserve!=Old.Spare)
                    return Fail(TEXT("lost or cloned ammunition"));
            }
            Clear();
            // Repeat all controller and automatic pickup checks for each model.
            Slot.Tier=0;
            To(3);
            break;
        case 15:
            if(Age<.45)return;
            Clear();
            Spawn(Rifle,Hero.Gear[Rifle].Variant,65.);
            Hero.Gear[Rifle].Tier=MaxTier;
            Hero.Gear[Rifle].Spare=NightRules::Gun(Rifle,2).Supply*4;
            To(16);
            break;
        case 16:
            if(Age<.45)return;
            if(!Loot || Hero.CanTake(*Loot))return Fail(TEXT("full legendary consumed"));
            Loot->Cargo.Variant=0;
            if(!Hero.CanTake(*Loot))return Fail(TEXT("full legendary cannot swap"));
            Clear();
            To(17);
            break;
        case 17:
            if(Age<.18)return;
            UE_LOG(LogTemp,Display,TEXT("Arsenal passed %d models, 75 ranks, 15 auto upgrades, 10 held swaps, taps, release, wall, loaded and spare conservation. %.2fs"),Shots,Clock-Started);
            To(-1);
            FPlatformMisc::RequestExit(false);
            break;
        }
    }
};
}

void NightArsenalChecks(ANightPilot& Pilot,ANightMode& Mode,ANightFighter& Hero,TFunctionRef<void(const TCHAR*)> Capture)
{
    static FArsenalCourse Course;
    Course.Run(Pilot,Mode,Hero,Capture);
}
#endif
