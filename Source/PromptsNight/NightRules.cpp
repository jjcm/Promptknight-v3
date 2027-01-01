#include "NightRules.h"
#include "NightOrchard.h"
#include "NightTransit.h"
#include "NightLandscape.h"
#include "NightBoarding.h"
#include "NightWildwood.h"
#include "NightUnderstory.h"
#include "Async/Async.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "NightFighter.h"
#include "NightBook.h"
#include "Wardrobe.h"
#include "NightChecks.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

int FNightSlot::AfterPickup(int Incoming,int Model) const
{
    // A duplicate improves the better of the two guns, whichever was found first.
    const int Better=Matches(Model)?FMath::Max(int(Tier),Incoming)+1:Incoming;
    return FMath::Clamp(Better,0,NightRules::MaxTier);
}

void FNightGunfire::Hear(FVector Offset,float Time)
{
    const double Range=Offset.Size();
    if(Range<=NightRules::DistantShot || Range>NightRules::ShotRange || Offset.SizeSquared2D()<100.)return;
    const double Angle=Offset.Rotation().Yaw;
    Bursts.RemoveAll([Time](const FNightBearing& S){return Time-S.At>=NightRules::ShotLife;});
    const float Distance=float((Range-NightRules::DistantShot)/(NightRules::ShotRange-NightRules::DistantShot));
    const float Strength=1.f-.8f*FMath::Pow(Distance,.8f);
    // Merge repeated fire, also across north, so an SMG produces one pulse.
    for(auto& S:Bursts)
        if(FMath::Abs(FMath::FindDeltaAngleDegrees(S.Yaw,Angle))<18.)
        {
            S={Angle,Time,Strength};
            return;
        }
    if(Bursts.Num()==4)
    {
        int Weak=0;
        auto Weight=[Time](const FNightBearing& S){return S.Strength*(1.f-(Time-S.At)/NightRules::ShotLife);};
        for(int I=1;I<4;++I)if(Weight(Bursts[I])<Weight(Bursts[Weak]))Weak=I;
        if(Weight(Bursts[Weak])>Strength)return;
        Bursts.RemoveAtSwap(Weak,1,EAllowShrinking::No);
    }
    Bursts.Add(FNightBearing{Angle,Time,Strength});
}

int FNightRoundLine::MVP(TConstArrayView<FNightRoundLine> Rows)
{
    if(Rows.Num()<2)return INDEX_NONE;
    int Pick=0;
    for(int I=1;I<Rows.Num();++I)
    {
        const auto& A=Rows[I];
        const auto& B=Rows[Pick];
        if(A.Score()!=B.Score()){if(A.Score()>B.Score())Pick=I;continue;}
        if(A.Rescues()!=B.Rescues()){if(A.Rescues()>B.Rescues())Pick=I;continue;}
        if(A.Damage!=B.Damage){if(A.Damage>B.Damage)Pick=I;continue;}
        if(A.Name.Compare(B.Name,ESearchCase::CaseSensitive)<0)Pick=I;
    }
    return Pick;
}

namespace NightRules
{
FBallistics Flight(int Gun,int Model)
{
    // Rows match the five weapon families below. Each variant keeps its
    // trajectory through rarity upgrades so the player can learn its lead.
    static constexpr double Speeds[Ammo][Variants]={
        {342.,432.,306.},{438.,384.,504.},{780.,912.,702.},
        {390.,450.,360.},{984.,1110.,930.}
    };
    static constexpr double Limits[Ammo]={250.,225.,420.,115.,560.};
    const int Index=FMath::Clamp(Gun,0,Ammo-1);
    return {Speeds[Index][FMath::Clamp(Model,0,Variants-1)]*100.,Limits[Index]*100.};
}
const FNightGun& Gun(int Index,int Variant)
{
    // Keep family IDs stable for animation sockets, quick slots and kill feeds.
    // Each row has its own tradeoff before any rarity multipliers are applied.
    static const FNightGun Arms[][Variants]={
        {
            {TEXT("Saltpop"),TEXT("Pistol"),0xff7768,14,42,1,.203f,22.f,1.19f,1.24f,5300,1.02f,61.f,false,TEXT("Quick reload"),
                TEXT("Service pistol"),TEXT("Quick to reload. Tap steadily at midrange.")},
            {TEXT("Gavel"),TEXT("Pistol"),0xff7768,7,28,1,.344f,38.f,1.78f,.93f,7100,2.1f,54.f,false,TEXT("Heavy rounds"),
                TEXT("Heavy pistol"),TEXT("Hits hard and kicks high. Let the sights settle between shots.")},
            {TEXT("Kestrel"),TEXT("Pistol"),0xff7768,21,63,1,.13f,15.f,1.49f,1.89f,3600,.74f,63.f,true,TEXT("Full auto"),
                TEXT("Machine pistol"),TEXT("Hold to fire. Use short bursts up close to control the spread.")}
        },{
            {TEXT("Mako"),TEXT("SMG"),0x4ae2cb,28,64,1,.079f,13.4f,1.54f,2.34f,3370,.6f,59.f,true,TEXT("Quick reload"),
                TEXT("Compact SMG"),TEXT("Quick reloads leave less time exposed between magazines.")},
            {TEXT("Needle"),TEXT("SMG"),0x4ae2cb,36,72,1,.061f,10.8f,1.96f,3.18f,2610,.51f,62.f,true,TEXT("Rapid fire"),
                TEXT("Rapid-fire SMG"),TEXT("Fastest fire in its class. Get close to keep the burst on target.")},
            {TEXT("Reefcat"),TEXT("SMG"),0x4ae2cb,20,60,1,.101f,16.2f,1.64f,1.55f,4840,.79f,55.f,true,TEXT("Tight spread"),
                TEXT("Precision SMG"),TEXT("Tighter spread and longer reach reward careful bursts.")}
        },{
            {TEXT("Sunstreak"),TEXT("Rifle"),0xffb340,24,55,1,.125f,21.5f,1.61f,1.35f,7510,.94f,53.f,true,TEXT("Quick reload"),
                TEXT("Light assault rifle"),TEXT("Fire short bursts at midrange. Reloads faster than the other rifles.")},
            {TEXT("Horizon"),TEXT("Rifle"),0xffb340,12,36,1,.28f,35.f,1.76f,.72f,10500,1.32f,39.f,false,TEXT("Semi-auto"),
                TEXT("Marksman rifle"),TEXT("Tap for precise, hard hits. Aim down sights across open ground.")},
            {TEXT("Tempest"),TEXT("Rifle"),0xffb340,40,80,1,.108f,17.f,2.46f,1.91f,6210,.84f,58.f,true,TEXT("Extended mag"),
                TEXT("Support rifle"),TEXT("A large magazine sustains fire. Find cover for the long reload.")}
        },{
            {TEXT("Conch"),TEXT("Shotgun"),0xff72ac,6,18,12,.803f,11.5f,1.94f,4.95f,1050,3.1f,65.f,false,TEXT("Tight choke"),
                TEXT("Tight-choke shotgun"),TEXT("A tight pattern carries farther. Aim for the centre of the target.")},
            {TEXT("Breaker"),TEXT("Shotgun"),0xff72ac,2,14,16,.49f,10.5f,2.34f,5.86f,850,4.1f,68.f,false,TEXT("Double barrel"),
                TEXT("Double-barrel shotgun"),TEXT("Two heavy blasts. Switch guns if you can’t wait for a reload.")},
            {TEXT("Riptide"),TEXT("Shotgun"),0xff72ac,10,20,10,.395f,8.5f,2.82f,6.1f,800,2.f,69.f,true,TEXT("Full auto"),
                TEXT("Automatic shotgun"),TEXT("Hold to fire up close. Aim to tighten the pellet pattern.")}
        },{
            {TEXT("Nightglass"),TEXT("Sniper"),0xb398ff,4,13,1,1.197f,96.f,2.03f,1.45f,14300,3.7f,22.f,false,TEXT("Quick reload"),
                TEXT("Precision sniper"),TEXT("A tight scope and quick reload favour patient, accurate shots.")},
            {TEXT("Monolith"),TEXT("Sniper"),0xb398ff,1,8,1,1.45f,138.f,3.42f,.85f,18500,5.5f,17.f,false,TEXT("Single shot"),
                TEXT("Heavy sniper"),TEXT("One powerful shot per reload. Take cover after firing.")},
            {TEXT("Stargazer"),TEXT("Sniper"),0xb398ff,5,15,1,.65f,71.f,2.6f,2.65f,11200,2.4f,29.f,false,TEXT("Fast follow-up"),
                TEXT("Light sniper"),TEXT("Trade pinpoint accuracy for quick follow-up shots.")}
        }
    };
    static_assert(UE_ARRAY_COUNT(Arms)==Ammo);
    return Arms[FMath::Clamp(Index,Pistol,Sniper)][FMath::Clamp(Variant,0,Variants-1)];
}
const TCHAR* Rarity(int Tier)
{
    static const TCHAR* Names[]={TEXT("Common"),TEXT("Uncommon"),TEXT("Rare"),TEXT("Epic"),TEXT("Legendary")};
    static_assert(UE_ARRAY_COUNT(Names)==MaxTier+1);
    return Names[FMath::Clamp(Tier,0,MaxTier)];
}
uint32 TierColor(int Tier)
{
    constexpr uint32 Colors[]={0xd7e3ef,0x77ed96,0x67c6ff,0xcf96ff,0xffbd48};
    static_assert(UE_ARRAY_COUNT(Colors)==MaxTier+1);
    return Colors[FMath::Clamp(Tier,0,MaxTier)];
}
FString WeaponIcon(int Kind,int Tier,int Model)
{
    FString Icon=TEXT("gear")+FString::FromInt(Kind);
    if(Model==1)Icon+=TEXT("b");
    if(Model==2)Icon+=TEXT("c");
    if(Tier>0)Icon+=TEXT("_")+FString::FromInt(FMath::Min(Tier,MaxTier));
    return Icon;
}
// Each tier unlocks one part. The authoritative weapon, pickup preview, ADS
// reticle and upgrade cards all read the same description and effect.
FUpgrade Part(int Kind,int Tier,int Model)
{
    using P=EPart;
    static constexpr FUpgrade Kit[Ammo][MaxTier]={
        {{P::Reload,18,TEXT("Speed loader")},{P::Optic,25,TEXT("Red dot")},{P::Magazine,4,TEXT("Extended mag")},{P::Spread,30,TEXT("Match barrel")}},
        {{P::Magazine,8,TEXT("Drum mag")},{P::Spread,22,TEXT("Ported barrel")},{P::Optic,20,TEXT("Reflex sight")},{P::Reload,28,TEXT("Quick loader")}},
        {{P::Spread,18,TEXT("Barrel stabilizer")},{P::Optic,40,TEXT("Prism scope")},{P::Magazine,6,TEXT("Extended mag")},{P::Range,35,TEXT("Long barrel")}},
        {{P::Reload,20,TEXT("Speed gate")},{P::Spread,20,TEXT("Tight choke")},{P::Cycle,16,TEXT("Fast action")},{P::Range,40,TEXT("Heavy buckshot")}},
        {{P::Reload,18,TEXT("Quick breech")},{P::Finder,0,TEXT("Rangefinder")},{P::Range,25,TEXT("Match rounds")},{P::Optic,30,TEXT("Long scope")}}
    };
    if(Kind<0 || Kind>=Ammo || Tier<=0 || Tier>MaxTier)return {P::None,0,TEXT("")};
    auto Result=Kit[Kind][Tier-1];
    if(Result.Type==P::Magazine)
    {
        constexpr int Bonus[3][Variants]={{4,2,6},{8,10,6},{6,3,10}};
        if(Kind<3)Result.Amount=Bonus[Kind][FMath::Clamp(Model,0,Variants-1)];
    }
    return Result;
}
FString FUpgrade::Benefit() const
{
    switch(Type)
    {
        case EPart::Magazine:return FString::Printf(TEXT("+%d rounds per mag"),Amount);
        case EPart::Reload:return FString::Printf(TEXT("%d%% less reload time"),Amount);
        case EPart::Spread:return FString::Printf(TEXT("%d%% tighter spread"),Amount);
        case EPart::Range:return FString::Printf(TEXT("+%d%% full-damage range"),Amount);
        case EPart::Optic:return FString::Printf(TEXT("+%d%% zoom when aiming"),Amount);
        case EPart::Cycle:return FString::Printf(TEXT("%d%% less time between shots"),Amount);
        case EPart::Finder:return TEXT("Live distance in scope");
        default:return {};
    }
}
namespace
{
    struct FArmory
    {
        FNightGun Rows[Ammo][Variants][MaxTier+1];
        FArmory()
        {
            for(int Kind=0;Kind<Ammo;++Kind)for(int Model=0;Model<Variants;++Model)
            {
                auto& Chain=Rows[Kind][Model];
                Chain[0]=Gun(Kind,Model);
                for(int Level=1;Level<=MaxTier;++Level)
                {
                    auto& Stats=Chain[Level];
                    Stats=Chain[Level-1];
                    Stats.Damage=Chain[0].Damage*(1.f+DamageStep*.01f*Level);
                    const FUpgrade Upgrade=Part(Kind,Level,Model);
                    const float Rate=Upgrade.Amount*.01f;
                    switch(Upgrade.Type)
                    {
                        case EPart::Magazine:Stats.Magazine+=Upgrade.Amount;break;
                        case EPart::Reload:Stats.Reload*=1.f-Rate;break;
                        case EPart::Spread:Stats.Spread*=1.f-Rate;break;
                        case EPart::Range:Stats.Falloff*=1.f+Rate;break;
                        case EPart::Cycle:Stats.Interval*=1.f-Rate;break;
                        case EPart::Finder:Stats.Rangefinder=true;break;
                        case EPart::Optic:
                            // FOV is a full angle. Change projected scale by
                            // the advertised amount for every base lens.
                            Stats.Lens=FMath::RadiansToDegrees(2.f*FMath::Atan(FMath::Tan(
                                .5f*FMath::DegreesToRadians(Stats.Lens))/(1.f+Rate)));
                            Stats.Optic=true;
                            break;
                        default:break;
                    }
                }
            }
        }
    };
}
FNightGun RankedGun(int Index,int Tier,int Variant)
{
    static const FArmory Catalog;
    return Catalog.Rows[FMath::Clamp(Index,0,Ammo-1)][FMath::Clamp(Variant,0,Variants-1)][FMath::Clamp(Tier,0,MaxTier)];
}
const TCHAR* GunKey(int Index)
{
    static const TCHAR* Keys[]={TEXT("pistol"),TEXT("smg"),TEXT("rifle"),TEXT("shotgun"),TEXT("sniper")};
    return Keys[FMath::Clamp(Index,0,4)];
}
FString ItemName(int Type,int Variant)
{
    if(Type==Tonic)return TEXT("Nectar");
    if(Type==Armor)return TEXT("Shell shield");
    if(Type==Ammo)return TEXT("Ammo");
    if(FNightFruit::IsFruit(Type))return FNightFruit::FromKind(Type).Name();
    const auto& Arm=Gun(Type,Variant);
    return FString::Printf(TEXT("%s  ·  %s"),Arm.Name,Arm.Role);
}
uint32 Color(int Type)
{
    if(Type==FNightFruit::BounceKind)return 0xc179ff;
    if(FNightFruit::IsFruit(Type))return FNightFruit::FromKind(Type).Blue?0x55dfff:0x8dff63;
    switch(Type)
    {
    case Ammo:return 0xffd15a;
    case Tonic:return 0xaffc7b;
    case Armor:return 0x6ee3fc;
    default:return Gun(Type).Color;
    }
}
FString CastName(const FString& Key)
{
    return UNightBook::HouseTitle(Key);
}
FString ClassName(const FString& Key)
{
    for(const auto& Entry:UWardrobe::Samples())if(Key==Entry.Id)return Entry.Form;
    if(Key.StartsWith(TEXT("sol")))return TEXT("Knight");
    if(Key.StartsWith(TEXT("kiko")))return TEXT("School kid");
    if(Key.StartsWith(TEXT("dash")))return TEXT("Corgi");
    if(Key.StartsWith(TEXT("kite")))return TEXT("Manta ray");
    if(Key.StartsWith(TEXT("sumi")))return TEXT("Octopus");
    return TEXT("Custom");
}
FString Clock(float Seconds)
{
    int T=FMath::Max(0,FMath::CeilToInt(Seconds));
    return FString::Printf(TEXT("%d:%02d"),T/60,T%60);
}
float Now(const UWorld* World)
{
    const AGameStateBase* State=World?World->GetGameState():nullptr;
    return State?float(State->GetServerWorldTimeSeconds()):(World?World->GetTimeSeconds():0.f);
}
FString CleanIP(const FString& Address)
{
    FString IP=Address.TrimStartAndEnd();
    if(IP.Equals(TEXT("localhost"),ESearchCase::IgnoreCase))return TEXT("127.0.0.1");
    TArray<FString> Octets;
    if(IP.ParseIntoArray(Octets,TEXT("."),false)!=4)return {};
    for(FString& Part:Octets)
    {
        if(Part.IsEmpty() || Part.Len()>3)return {};
        for(TCHAR N:Part)if(N<'0'||N>'9')return {};
        int Value=FCString::Atoi(*Part);
        if(Value>255)return {};
        Part=FString::FromInt(Value);
    }
    if(Octets[0]==TEXT("0") || FCString::Atoi(*Octets[0])>=224)return {};
    return FString::Join(Octets,TEXT("."));
}

FNightCircle Tide(float Time,int32 Seed)
{
    // Waiting and moving windows are derived from server time. Every client can
    // draw the next safe area at the same time, even after joining mid-round.
    static constexpr float R[]={ChartLimit,134000,84600,44600,19900,7500,2070,0};
    static constexpr float Hold[]={86,62,49,35,23,16,8};
    static constexpr float Close[]={172,148,122,77,42,25,15};
    static constexpr float Heat[]={1.f,1.5f,2.5f,4.f,7.f,12.f,25.f};
    FNightCircle Zone;
    FRandomStream Stream(Seed);
    float Clock=FMath::Max(0.f,Time);
    FVector2D At(0,0);
    for(int I=0;I<7;++I)
    {
        const float Angle=Stream.FRandRange(-PI,PI);
        // From the rim, a runner covers both contraction and drift.
        // The first rim lies mostly out at sea. Inland, reserve extra
        // distance for switchbacks and streets as well as 15 s to react.
        // Keep the same reveal time, closure time and final damage.
        const float Shrink=R[I]-R[I+1];
        const float Detour=(I>=1 && I<=4)?.14f*Shrink:0.f;
        const float Far=(Hold[I]+Close[I]-15.f)*RunSpeed-Detour;
        const float Drift=FMath::Clamp(Far/Shrink-1.f,.30f,.72f);
        const float Offset=Shrink*Stream.FRandRange(.30f,Drift);
        FVector2D To=At+FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*Offset;
        if(To.Size()>96500.)To=To.GetSafeNormal()*96500.;
        if(I>=4 && ANightIsland::Height(To.X,To.Y)<165.)To=At;
        if(Clock<Hold[I]+Close[I] || I==6)
        {
            Zone.Stage=I+1;
            Zone.Damage=Heat[I];
            Zone.Moving=Clock>Hold[I];
            Zone.Left=FMath::Max(0.f,Hold[I]+(Zone.Moving?Close[I]:0)-Clock);
            Zone.UntilClosed=FMath::Max(0.f,Hold[I]+Close[I]-Clock);
            float T=FMath::Clamp((Clock-Hold[I])/Close[I],0.f,1.f);
            Zone.Progress=T;
            Zone.Radius=FMath::Lerp(R[I],R[I+1],T);
            Zone.NextRadius=R[I+1];
            Zone.Center=FMath::Lerp(At,To,double(T));
            Zone.Next=To;
            break;
        }
        Clock-=Hold[I]+Close[I];
        At=To;
    }
    return Zone;
}
}

ANightState::ANightState()
{
    PrimaryActorTick.bCanEverTick=true;
    SetNetUpdateFrequency(12);
    SetMinNetUpdateFrequency(4);
}
void ANightState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ANightState,Phase);
    DOREPLIFETIME(ANightState,Roster);
    DOREPLIFETIME(ANightState,Lineup);
    DOREPLIFETIME(ANightState,Feed);
    DOREPLIFETIME(ANightState,FinalShot);
    DOREPLIFETIME(ANightState,PublicPool);
    DOREPLIFETIME(ANightState,Match);
    DOREPLIFETIME(ANightState,Damage);
    DOREPLIFETIME(ANightState,Harvest);
    DOREPLIFETIME(ANightState,BirdEvents);
    DOREPLIFETIME(ANightState,Champion);
    DOREPLIFETIME(ANightState,ChampionName);
    DOREPLIFETIME(ANightState,ChampionSkin);
    DOREPLIFETIME(ANightState,HostAddress);
    DOREPLIFETIME(ANightState,Started);
    DOREPLIFETIME(ANightState,LaunchAt);
    DOREPLIFETIME(ANightState,BattleStart);
    DOREPLIFETIME(ANightState,Seed);
    DOREPLIFETIME(ANightState,DishSites);
    DOREPLIFETIME(ANightState,Guardians);
    DOREPLIFETIME(ANightState,RelicSignals);
    DOREPLIFETIME(ANightState,Field);
    DOREPLIFETIME(ANightState,Alive);
    DOREPLIFETIME(ANightState,Tempo);
}
void ANightState::StartBoardingClock()
{
    check(HasAuthority());
    // Stamp the same state update that opens the drop map. A slow island
    // build can leave the usual periodic timestamp several seconds old.
    UpdateServerTimeSeconds();
    LaunchAt=float(GetServerWorldTimeSeconds())+NightRules::BoardingSeconds(Practice);
}
void ANightState::OnRep_LaunchAt()
{
    if(HasAuthority())return;
    ClockSample=INDEX_NONE;
    NumServerWorldTimeSecondsDeltas=0;
    SumServerWorldTimeSecondsDelta=0.;
    if(LaunchAt<=0.f)return;
    // Discard the running average from island loading at the warmup barrier.
    const float Previous=UntilLaunch();
    const double Offset=ReplicatedWorldTimeSecondsDouble-GetWorld()->GetTimeSeconds();
    for(double& Sample:ClockOffset)Sample=Offset;
    ServerWorldTimeSecondsDelta=float(Offset);
    ClockSample=0;
    UE_LOG(LogTemp,Display,TEXT("Night drop clock %.3f ready (loading estimate %.3f)"),UntilLaunch(),Previous);
}
void ANightState::OnRep_ReplicatedWorldTimeSecondsDouble()
{
    if(ClockSample==INDEX_NONE)
    {
        Super::OnRep_ReplicatedWorldTimeSecondsDouble();
        return;
    }
    ClockOffset[ClockSample]=ReplicatedWorldTimeSecondsDouble-GetWorld()->GetTimeSeconds();
    ClockSample=(ClockSample+1)%3;
}
void ANightState::BeginPlay()
{
    Super::BeginPlay();
    if(NightChecks::Enabled() || FParse::Param(FCommandLine::Get(),TEXT("NightReview")))return;
    if(HasAuthority())Started=GetServerWorldTimeSeconds();
    const auto* Args=FCommandLine::Get();
    if(FParse::Param(Args,TEXT("NightFilm")) || FString(Args).Contains(TEXT("-NightExercise=survey")))return;
    Survey=MakeShared<FNightSurvey>();
    Survey->Pipeline=Async(EAsyncExecution::ThreadPool,[](){return FNightLandscape::Build();});
    if(FApp::CanEverRender())
    {
        // The new world shares the same island. A handle with no callbacks or
        // world-owned objects can keep its cooked art resident through travel.
        auto* Transit=UNightTransit::For(GetWorld());
        if(Transit && Transit->Environment && Transit->Environment->IsActive() && Transit->Environment->HasLoadCompleted())
        {
            Environment=Transit->Environment;
            UE_LOG(LogTemp,Display,TEXT("Night travel reused shared island assets"));
            return;
        }
        // Open the cooked geometry, foliage and effects alongside the survey.
        // Holding the handle keeps shared meshes and materials resident for
        // the match even if the lobby stays open across a collection.
        TArray<FSoftObjectPath> Paths;
        Paths.Emplace(TEXT("/Game/Sky.Sky"));
        auto Warm=[&](const TCHAR* Group,const FString& Name)
        {
            Paths.Emplace(FString::Printf(TEXT("/Game/%s/%s.%s"),Group,*Name,*Name));
        };
        for(auto Species:{TEXT("Butterbur"),TEXT("Caltha"),TEXT("Creel"),TEXT("Cyclamen"),TEXT("Driftwood"),TEXT("Fern"),
                         TEXT("Gneiss"),TEXT("Gravel"),TEXT("Hawser"),TEXT("Kingfisher"),TEXT("Piling"),TEXT("QuayCase"),
                         TEXT("Skerry"),TEXT("StonePine"),TEXT("Strata"),TEXT("Willowherb")})
            Warm(TEXT("Woodland"),FString(TEXT("SM_"))+Species);
        for(auto Key:{TEXT("Add"),TEXT("Breeze"),TEXT("Cast"),TEXT("Color"),TEXT("Contact"),TEXT("Cornea"),TEXT("Display"),
                     TEXT("Enamel"),TEXT("Exchange"),TEXT("Field"),TEXT("Fire"),TEXT("Fracture"),TEXT("Glass"),TEXT("Glow"),TEXT("Lacquer"),TEXT("Masonry"),
                     TEXT("Lagoon"),TEXT("Lawn"),TEXT("Scarp"),TEXT("Lid"),TEXT("Mist"),TEXT("Paving"),TEXT("Sky"),TEXT("Sunset"),TEXT("Tide"),
                     TEXT("Regalia"),TEXT("Ward"),TEXT("Wind"),TEXT("Zones")})
            Warm(TEXT("Reef"),FString(TEXT("M_"))+Key);
        for(int R=0;R<8;++R)
        {
            for(int J=0;J<ShoalArt::WildCount(R);++J)Warm(TEXT("Archipelago/Copse"),NightNature::Asset(NightNature::EFamily::Canopy,R,J));
            for(int J=0;J<ShoalArt::PatchCount(R);++J)Warm(TEXT("Archipelago/Copse"),NightNature::Asset(NightNature::EFamily::Groundcover,R,J));
            for(int J=0;J<2;++J)Warm(TEXT("Archipelago/Copse"),NightNature::Asset(NightNature::EFamily::Crag,R,J));
            for(int J=0;J<3;++J)Warm(TEXT("Archipelago/Copse"),NightNature::Asset(NightNature::EFamily::Shrub,R,J));
        }
        Environment=UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
        if(Transit)Transit->Environment=Environment;
    }
}
float FNightBoarding::Land(const ANightState& State)
{
    if(State.Island)return Building(State.Island->Progress());
    if(!State.Survey)return 0.f;
    const float Loaded=State.Environment?State.Environment->GetLoadProgress():1.f;
    return BeforeIsland(Loaded,State.Survey->Pipeline.IsReady());
}

void ANightState::Tick(float Delta)
{
    if(HasAuthority() && !Harvest.IsEmpty())
    {
        const float Stamp=NightRules::Now(GetWorld());
        Harvest.RemoveAllSwap([Stamp](const FNightHarvest& Crop){return Stamp>=Crop.Until;},EAllowShrinking::No);
    }
    Super::Tick(Delta);
    if(ClockSample!=INDEX_NONE && Delta>0.f)
    {
        // Match clocks drive remote cars, cooldowns and the storm. After
        // a hitch, an average over the entire game can be seconds behind.
        // Ease toward the recent median without ever reversing time.
        const double A=ClockOffset[0],B=ClockOffset[1],C=ClockOffset[2];
        const double Target=FMath::Clamp(C,FMath::Min(A,B),FMath::Max(A,B));
        const double Error=Target-ServerWorldTimeSecondsDelta;
        const double Rate=FMath::Lerp(1.8,10.,FMath::SmoothStep(.045,.21,FMath::Abs(Error)));
        const double Step=Error*(1.-FMath::Exp(-Rate*Delta));
        ServerWorldTimeSecondsDelta+=float(FMath::Clamp(Step,-.72*Delta,.72*Delta));
    }
    if(EventSurfaces)MountSurface();
    ShowHunts(Delta);
    if(Island)Island->Update(*this,Delta);
    else if(Survey && Survey->Pipeline.IsReady() && (!Environment || Environment->HasLoadCompleted()))Prepare(false);
    else if(OnIsland())Prepare();
#if !UE_BUILD_SHIPPING
    if(TestingRooms())ExerciseRooms();
#endif
}
// Creating the first glider and equipping every pickup in a single render
// frame can serialize a large Metal upload. Keep the initial wave small.
// Never delay pickups that are dropped during live play.
bool ANightState::BuildThisFrame(bool Character)
{
    if(Phase!=ENightPhase::Countdown || !FApp::CanEverRender())return true;
    if(StartedFrame!=GFrameCounter)
    {
        StartedFrame=GFrameCounter;
        CostumesThisFrame=StockThisFrame=0;
    }
    return Character?(++CostumesThisFrame<=2):(++StockThisFrame<=11);
}

ANightIsland* ANightState::Prepare(bool Blocking)
{
    if(!IsValid(Island))
    {
        if(Survey)
        {
            if(!Blocking && !Survey->Pipeline.IsReady())return nullptr;
            auto* Actor=GetWorld()->SpawnActorDeferred<ANightIsland>(ANightIsland::StaticClass(),FTransform::Identity);
            Actor->Draft=Survey->Pipeline.Get();
            Survey.Reset();
            Actor->FinishSpawning(FTransform::Identity);
            Island=Actor;
        }
        else Island=GetWorld()->SpawnActor<ANightIsland>();
    }
    if(Blocking)Island->Assemble(true);
    return Island;
}
FNightCircle ANightState::Circle() const
{
    if(Practice)
    {
        FNightCircle Zone;
        Zone.Next=Zone.Center=PracticeRain?PracticeShelter:FVector2D::ZeroVector;
        Zone.NextRadius=Zone.Radius=PracticeRain?4500.f:NightRules::MapWidth;
        return Zone;
    }
    auto Zone=NightRules::Tide(BattleSeconds(),Seed);
    if(Phase!=ENightPhase::Battle)Zone.Damage=0;
    return Zone;
}
FNightSeat* ANightState::FindSeat(const FString& User)
{
    return Roster.FindByPredicate([&](const auto& Seat){return Seat.User==User;});
}
int ANightState::ReadyCount() const
{
    int N=0;
    for(const auto& Seat:Roster)if(Seat.Ready)++N;
    return N;
}
ANightFighter* ANightState::ChampionPawn() const
{
    for(TActorIterator<ANightFighter> It(GetWorld());It;++It)if(It->Winner && It->User==Champion)return *It;
    return nullptr;
}
