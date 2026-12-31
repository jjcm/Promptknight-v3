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
        auto PressDrop=[&](FKey Chosen)
        {
            FInputKeyEventArgs Args{};
            Args.Key=Chosen;
            Args.Event=IE_Pressed;
            Args.AmountDepressed=1.f;
            Pilot.InputKey(Args);
            Args.Event=IE_Released;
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
            TSet<FString> Types,Roles;
            for(int I=0;I<Ammo;++I)for(int J=0;J<Variants;++J)
            {
                const auto& Base=NightRules::Gun(I,J);
                Types.Add(Base.Name);
                if(!Base.Role || !*Base.Role || !Base.Tip || !*Base.Tip ||
                   !ItemName(I,J).Contains(Base.Role))return Fail(TEXT("missing pickup description"));
                Roles.Add(Base.Role);
                if(!Base.Trait || Base.Magazine<1 || Base.Supply<Base.Magazine)return Fail(TEXT("invalid model"));
                for(int Level=0;Level<=MaxTier;++Level)
                {
                    const auto StatsAt=RankedGun(I,Level,J);
                    if(!Level)continue;
                    const auto Before=RankedGun(I,Level-1,J);
                    const auto Mod=NightRules::Part(I,Level,J);
                    const auto Close=[](float A,float B){return FMath::IsNearlyEqual(A,B,.0002f);};
                    const float Pct=Mod.Amount*.01f;
                    const int Changes=(StatsAt.Magazine!=Before.Magazine)+(StatsAt.Interval!=Before.Interval)+
                        (StatsAt.Spread!=Before.Spread)+(StatsAt.Reload!=Before.Reload)+
                        (StatsAt.Lens!=Before.Lens)+(StatsAt.Falloff!=Before.Falloff)+
                        (StatsAt.Rangefinder!=Before.Rangefinder);
                    if(Changes!=1 || !*Mod.Name || Mod.Benefit().IsEmpty() || StatsAt.Damage<=Before.Damage ||
                       StatsAt.Supply!=Base.Supply || StatsAt.Pellets!=Base.Pellets ||
                       StatsAt.Magazine<Before.Magazine || StatsAt.Reload>Before.Reload ||
                       StatsAt.Spread>Before.Spread || StatsAt.Interval>Before.Interval ||
                       StatsAt.Falloff<Before.Falloff || StatsAt.Lens>Before.Lens)
                        return Fail(TEXT("model tier drift"));
                    switch(Mod.Type)
                    {
                        case EPart::Magazine:if(StatsAt.Magazine!=Before.Magazine+Mod.Amount)return Fail(TEXT("mag size"));break;
                        case EPart::Spread:if(!Close(StatsAt.Spread,Before.Spread*(1-Pct)))return Fail(TEXT("spread"));break;
                        case EPart::Cycle:if(!Close(StatsAt.Interval,Before.Interval*(1-Pct)))return Fail(TEXT("fire rate"));break;
                        case EPart::Reload:if(!Close(StatsAt.Reload,Before.Reload*(1-Pct)))return Fail(TEXT("reload"));break;
                        case EPart::Range:if(!Close(StatsAt.Falloff/Before.Falloff,1+Pct))return Fail(TEXT("falloff"));break;
                        case EPart::Optic:
                            if(!StatsAt.Optic || !Close(FMath::Tan(FMath::DegreesToRadians(Before.Lens*.5f))/
                                FMath::Tan(FMath::DegreesToRadians(StatsAt.Lens*.5f)),1+Pct))
                                return Fail(TEXT("actual optical magnification"));
                            break;
                        case EPart::Finder:if(!StatsAt.Rangefinder)return Fail(TEXT("rangefinder"));break;
                        default:return Fail(TEXT("description without a part"));
                    }
                }
            }
            if(Roles.Num()!=Ammo*Variants)return Fail(TEXT("duplicate weapon roles"));
            if(Types.Num()!=Ammo*Variants)return Fail(TEXT("duplicate names"));
            constexpr int CountPerShell[]={12,16,10};
            constexpr float FullShell[]={138.f,168.f,85.f};
            static_assert(UE_ARRAY_COUNT(CountPerShell)==Variants && UE_ARRAY_COUNT(FullShell)==Variants);
            for(int J=0;J<Variants;++J)for(int Rank=0;Rank<=MaxTier;++Rank)
            {
                const auto& W=RankedGun(Shotgun,Rank,J);
                const float First=W.Impact(1.f,500.f);
                if(W.Pellets!=CountPerShell[J] ||
                   !FMath::IsNearlyEqual(First*W.Pellets,FullShell[J]*(1.f+.08f*Rank),.001f) ||
                   W.Impact(1.f,W.Falloff)!=First ||
                   !FMath::IsNearlyEqual(W.Impact(1.f,W.Falloff*2.f),First*.54f,.0001f) ||
                   !FMath::IsNearlyEqual(W.Impact(1.f,W.Falloff*3.f),First*.08f,.0001f) ||
                   !FMath::IsNearlyEqual(W.Impact(1.f,8000.f,true),First*.08f*.79f,.0001f))
                    return Fail(TEXT("shell energy"));
                float Prior=First;
                for(int Cm=500;Cm<=6000;Cm+=25)
                {
                    const float Value=W.Impact(1.f,float(Cm));
                    if(Value>Prior || Value<0.f)return Fail(TEXT("pellet distance curve"));
                    Prior=Value;
                }
                if(!Rank)UE_LOG(LogTemp,Display,TEXT("Shell %s x%d at 5/15/30m before spread %.2f %.2f %.2f"),
                    W.Name,W.Pellets,First*W.Pellets,W.Impact(1.f,1500.f)*W.Pellets,W.Impact(1.f,3000.f)*W.Pellets);
            }
            if(RankedGun(Sniper,MaxTier,1).Magazine!=1 || RankedGun(Sniper,MaxTier,2).Magazine!=5 ||
               RankedGun(Shotgun,MaxTier,1).Magazine!=2)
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
            // A hitch can advance the world clock past the draw time
            // before the fighter has processed the end of its swap.
            if(Age<.57 || (Age<1.25 && Hero.SwapPhase()>=0))return;
            if(Hero.Gun!=Kind || Hero.UsingTool() || !Hero.ReadyToFire())return Fail(TEXT("draw"));
            if(FApp::CanEverRender() && (Hero.Body->PropId()!=Kind || Hero.Body->PropModel()!=Model))
                return Fail(TEXT("displayed weapon model"));
            if(Kind==Shotgun)
            {
                // Exercise the same cone used by projectile launch and the HUD.
                TGuardValue<uint8> RestoreTier(Slot.Tier,Slot.Tier);
                TGuardValue<bool> RestoreAim(Hero.IsAiming,Hero.IsAiming);
                TGuardValue<bool> RestoreBot(Hero.Bot,Hero.Bot);
                for(int Level=0;Level<=MaxTier;++Level)
                {
                    Slot.Tier=Level;
                    const float Spread=RankedGun(Shotgun,Level,Model).Spread;
                    Hero.Bot=false;
                    Hero.IsAiming=false;
                    if(!FMath::IsNearlyEqual(Hero.FiringCone(),Spread,.0001f))return Fail(TEXT("shotgun hip spread"));
                    Hero.IsAiming=true;
                    const float FloorRatio=Model==2?.65f:.71f;
                    if(!FMath::IsNearlyEqual(Hero.FiringCone(),Spread*FloorRatio,.0001f))return Fail(TEXT("shotgun ADS spread"));
                    Hero.Bot=true;
                    if(!FMath::IsNearlyEqual(Hero.FiringCone(),5.5f,.0001f))return Fail(TEXT("shotgun bot spread"));
                }
            }
            if(Kind==Rifle && Model==0)Capture(TEXT("Rifle"));
            Hero.Trigger(true);
            Hero.Trigger(false);
            ++Shots;
            if(Slot.Loaded!=Stats.Magazine-1)return Fail(TEXT("firing"));
            To(4);
            break;
        case 4:
            if(Age<.22)return;
            Pilot.Upgrades.Reset();
            Spawn(Kind,Model,66.);
            To(5);
            break;
        case 5:
            if(Age<.35)return;
            if(Loot || Slot.Tier!=1 || Slot.Loaded!=RankedGun(Kind,1,Model).Magazine-1 ||
               Slot.Spare+Slot.Loaded!=Stats.Supply*2+Stats.Magazine-1 ||
               Pilot.Upgrades.Num()!=1 || Pilot.Upgrades[0].From!=0 || Pilot.Upgrades[0].Tier!=1 ||
               Pilot.Upgrades[0].Kind!=Kind || Pilot.Upgrades[0].Model!=Model || Pilot.Upgrades[0].Found)
                return Fail(TEXT("automatic rarity"));
            if(Pilot.ToastEnd>Pilot.Time() && Pilot.Message==TEXT("+  ")+ItemName(Kind,Model))
                return Fail(TEXT("duplicate pickup notification"));
            if(!Model)Capture(*(FString(TEXT("Part"))+Stats.Class));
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
            if(Loot || Slot.Tier!=2 || !Slot.Matches(Model) || Slot.Spare!=Stats.Supply || Slot.Loaded!=RankedGun(Kind,2,Model).Magazine ||
                Mode.Items.Num()!=1)return Fail(TEXT("held exchange"));
            {
                const auto& Drop=Mode.Items[0]->Cargo;
                if(Drop.Tier!=Old.Tier || Drop.Variant!=Old.Variant || Drop.Loaded!=Old.Loaded || Drop.Reserve!=Old.Spare)
                    return Fail(TEXT("lost or cloned ammunition"));
            }
            Clear();
            // Repeat all controller and automatic pickup checks for each model.
            Slot.Tier=0;
            Slot.Loaded=Stats.Magazine;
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
            Kind=Rifle;
            Model=0;
            To(20);
            break;
        case 20:
            if(Age<.35f)return;
            // Empty salvage can grant the tier but cannot conjure a round.
            Pilot.Upgrades.Reset();
            Slot.Type=Kind;
            Slot.Variant=uint8(Model);
            Slot.Equipped=true;
            Slot.Loaded=5;
            Slot.Spare=7;
            Slot.Tier=0;
            Hero.Cycle(Kind);
            Spawn(Kind,Model,66.,2);
            Target->Cargo.Loaded=Target->Cargo.Reserve=0;
            To(21);
            break;
        case 21:
            if(Age<.73f)return;
            if(Loot || Slot.Tier!=3 || Slot.Loaded!=5 || Slot.Spare!=7 || Hero.WeaponStats().Magazine!=30 ||
               Pilot.Upgrades.Num()!=1 || Pilot.Upgrades[0].From!=0 || Pilot.Upgrades[0].Tier!=3 ||
               Pilot.Upgrades[0].Found)return Fail(TEXT("empty salvage or missed tier skip"));
            Capture(TEXT("ThreeParts"));
            Hero.SetControls(true,false,false,false);
            To(22);
            break;
        case 22:
            if(Age<.65f)return;
            if(Hero.LocalZoom<.85f || !Hero.WeaponStats().Optic)return Fail(TEXT("ADS"));
            Capture(TEXT("Prism"));
            To(29);
            break;
        case 29:
            if(Age<.20f)return;
            Hero.SetControls(false,false,false,false);
            Spawn(Kind,Model,66.);
            To(23);
            break;
        case 23:
            if(Age<.63f)return;
            if(Loot || Slot.Tier!=MaxTier || Pilot.Upgrades.Num()!=1 ||
               Pilot.Upgrades[0].From!=0 || Pilot.Upgrades[0].Tier!=4 ||
               Slot.Loaded!=5 || Slot.Spare!=7+Stats.Supply)return Fail(TEXT("merged upgrade"));
            Capture(TEXT("AllParts"));
            Hero.Reload();
            To(24);
            break;
        case 24:
            if(Age<Hero.WeaponStats().Reload+.28f)return;
            if(Slot.Loaded!=30 || Slot.Spare!=7+Stats.Supply-25)return Fail(TEXT("extended reload"));
            Kind=Sniper;
            Model=1;
            To(25);
            break;
        case 25:
            if(Age<.2f)return;
            Pilot.Upgrades.Reset();
            Slot=FNightSlot{};
            Slot.Type=Kind;
            Spawn(Kind,Model,66.,MaxTier);
            To(26);
            break;
        case 26:
            if(Age<.27f)return;
            if(!Loot)return Fail(TEXT("fresh legendary auto-collected"));
            Hero.Pickup(Loot);
            To(27);
            break;
        case 27:
            if(Age<.6f)return;
            if(Loot || Hero.Gun!=Sniper || Slot.Loaded!=1 || Pilot.Upgrades.Num()!=1 ||
               !Pilot.Upgrades[0].Found || !Hero.WeaponStats().Rangefinder)
                return Fail(TEXT("fresh legendary"));
            Hero.SetControls(true,false,false,false);
            To(28);
            break;
        case 28:
            if(Age<.72f)return;
            if(Hero.LocalZoom<.85f)return Fail(TEXT("ranging"));
            Capture(TEXT("Finder"));
            To(17);
            break;
        case 17:
            if(Age<.32)return;
            Hero.SetControls(false,false,false,false);
            Clear();
            Kind=Rifle;
            Model=Hero.Gear[Rifle].Variant;
            Hero.Cycle(Kind);
            To(40);
            break;
        case 40:
            if(Age<.8f)return;
            if(Hero.Gun!=Kind || !Slot.Equipped || Hero.UsingTool())return Fail(TEXT("setup ammo drop"));
            Slot.Spare=11;
            Slot.Loaded=5;
            Old=Slot;
            PressDrop(EKeys::X);
            if(Mode.Items.Num()!=1 || Slot.Loaded!=5 || Slot.Spare || !Slot.Equipped || Hero.Mallet)
                return Fail(TEXT("reserve conservation"));
            Target=Mode.Items.Last();
            To(41);
            break;
        case 41:
            if(Age<.75f)return;
            if(!Loot || Loot->InFlight() || Loot->Kind!=NightRules::Ammo || Loot->Cargo.AmmoFor!=Kind ||
                Loot->Cargo.Reserve!=11 || !Hero.CanTake(*Loot))return Fail(TEXT("no shared ammo"));
            Capture(TEXT("AmmoParcel"));
            Loot->SetActorLocation(Floor+FVector(22,0,3));
            To(47);
            break;
        case 47:
            if(Age<.75f)return;
            if(!Loot || Slot.Spare)return Fail(TEXT("shared ammo snapped back into own inventory"));
            Slot.Equipped=false;
            if(Hero.CanTake(*Loot))return Fail(TEXT("unmatched ammo family"));
            Slot.Equipped=true;
            Slot.Spare=Stats.Supply*4-3;
            Hero.Pickup(Loot);
            if(!Target.IsValid() || Slot.Spare!=Stats.Supply*4 || Loot->Cargo.Reserve!=8 || Hero.CanTake(*Loot))
                return Fail(TEXT("partial refill"));
            Slot.Spare=3;
            To(42);
            break;
        case 42:
            if(Age<.36f)return;
            Hero.Pickup(Loot);
            if(Target.IsValid() || Slot.Spare!=Old.Spare || Slot.Loaded!=Old.Loaded)
                return Fail(TEXT("ammo pickup conservation"));
            To(43);
            break;
        case 43:
            if(Age<.45f)return;
            PressDrop(EKeys::Z);
            if(Mode.Items.Num()!=1 || Slot.Equipped || Slot.Spare || Slot.Loaded || Hero.Gun==Kind || Hero.Mallet)
                return Fail(TEXT("drop and auto-select"));
            Target=Mode.Items.Last();
            To(44);
            break;
        case 44:
            if(Age<.85f)return;
            if(!Loot || Loot->Kind!=Kind || Loot->Cargo.Variant!=Old.Variant || Loot->Cargo.Tier!=Old.Tier ||
               Loot->Cargo.Loaded!=Old.Loaded || Loot->Cargo.Reserve!=Old.Spare)
                return Fail(TEXT("dropped gun metadata"));
            Hero.DropHeld(Kind+Model*NightRules::Ammo,false);
            if(Mode.Items.Num()!=1)return Fail(TEXT("replayed stale drop"));
            Hero.Pickup(Loot);
            if(!Slot.Equipped || Slot.Spare!=Old.Spare || Slot.Loaded!=Old.Loaded || Slot.Tier!=Old.Tier)
                return Fail(TEXT("recovered firearm"));
            To(45);
            break;
        case 45:
            if(Age<.8f)return;
            for(auto& Other:Hero.Gear)if(Other.Type!=Kind)Other.Equipped=false;
            PressDrop(EKeys::Z);
            PressDrop(EKeys::Z);
            PressDrop(EKeys::X);
            if(!Hero.Mallet || Mode.Items.Num()!=1 || Slot.Equipped)return Fail(TEXT("hammer fallback"));
            UE_LOG(LogTemp,Display,TEXT("Weapon sharing passed: rifle, matching reserve, partial transfer, stale input, last gun."));
            Clear();
            Hero.Tonics=2;
            Spawn(Tonic,0,162.);
            To(50);
            break;
        case 50:
            if(Age<.45f)return;
            if(!Loot || Hero.Tonics!=2)return Fail(TEXT("nectar pulled in from too far"));
            Loot->SetActorLocation(Floor+FVector(25,0,3));
            To(51);
            break;
        case 51:
            if(Age<.45f)return;
            if(Loot || Hero.Tonics!=3)return Fail(TEXT("nectar was not picked up"));
            Spawn(Tonic,0,20.);
            To(52);
            break;
        case 52:
            if(Age<.45f)return;
            if(!Loot || Hero.Tonics!=3)return Fail(TEXT("nectar consumed beyond capacity"));
            Clear();
            UE_LOG(LogTemp,Display,TEXT("Nectar walkover passed: distance, automatic pickup, full inventory."));
            Spawn(Ammo,0,26.);
            To(53);
            break;
        case 53:
            if(Age<.3f)return;
            if(!Loot)return Fail(TEXT("auto refill without a gun"));
            Slot=Old;
            Slot.Spare=1;
            Loot->SetActorLocation(Floor+FVector(157,0,3));
            To(54);
            break;
        case 54:
            if(Age<.34f)return;
            if(!Loot || Slot.Spare!=1)return Fail(TEXT("long-distance auto ammo"));
            Loot->SetActorLocation(Floor+FVector(18,0,3));
            Spawn(Ammo,0,31.);
            Target->Cargo.AmmoFor=Kind;
            Target->Cargo.Reserve=14;
            To(55);
            break;
        case 55:
            if(Age<.34f)return;
            if(Mode.Items.Num() || Slot.Spare!=Stats.Supply+15 || Slot.Loaded!=Old.Loaded)
                return Fail(TEXT("mixed ammo walkover"));
            Slot.Spare=4*Stats.Supply-3;
            Spawn(Ammo,0,22.);
            Target->Cargo.AmmoFor=Kind;
            Target->Cargo.Reserve=14;
            To(56);
            break;
        case 56:
            if(Age<.42f)return;
            if(!Loot || Slot.Spare!=4*Stats.Supply || Loot->Cargo.Reserve!=11 || Slot.Loaded!=Old.Loaded)
                return Fail(TEXT("walkover reserve cap or remainder"));
            Loot->Cargo.AmmoFor=Shotgun;
            Slot.Spare=0;
            To(57);
            break;
        case 57:
            if(Age<.33f)return;
            if(!Loot || Loot->Cargo.Reserve!=11 || Slot.Spare)
                return Fail(TEXT("walkover wrong family"));
            Clear();
            UE_LOG(LogTemp,Display,TEXT("Ammo walkover passed: distance, chest, dropped stacks, family, capacity, handoff and magazine."));
            UE_LOG(LogTemp,Display,TEXT("Arsenal passed %d models, 75 ranks, 60 perks, merged notifications, optics, empty salvage, extended reload, 15 auto upgrades, 10 held swaps, taps, release, wall, loaded and spare conservation. %.2fs"),Shots,Clock-Started);
            To(30);
            break;
        case 30:
            if(Age<.44f)return;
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
