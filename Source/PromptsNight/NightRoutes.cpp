#include "NightChecks.h"
#include "NightAtlas.h"
#include "NightChest.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightFighter.h"
#include "NightHouseRoute.h"
#include "NightRules.h"
#include "NightSupply.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

#if !UE_BUILD_SHIPPING
// Where do chests turn up, and can they be reached? Runs on the finished island with
// -NightRoutes -NightChestsAudit. Every layout comes from ANightChest::Choose, and Place
// builds a sample of real rooms. Independent counts by building and floor check the
// half-chance plus empty-building award used in the match.
namespace NightChecks::ChestAudit
{
using V=FVector;

// Chance doesn't explain a figure this many standard deviations out. Each of several
// hundred tallies has two of them, so a fair draw fails on about one island in a thousand.
constexpr double Sure=5.;
// Layouts to set out with real chests.
constexpr int Rounds=4;

// Rooms that belong together, and what the sample put in them. Spot is the first of them.
struct FTally
{
    FString Scope,Name,Area;
    V Spot=V::ZeroVector;
    int Rooms=0,Upstairs=0,Frail=0;
    int Now=0,Fewest=MAX_int32,Most=0,Bare=0;
    int64 Stocked=0;
    double Squares=0.,Strays=0.,Skew=0.,Spread=1.;
    double Expected=0.,Variance=0.,Fourth=0.;
    bool Guaranteed=false;
};

// The sample covers the same 31 bits as FMath::Rand does on a Mac. Every step can be
// undone, so no seed comes up twice, and each machine audits the same ones in order.
static int SeedAt(int I)
{
    constexpr uint32 Bits=MAX_int32;
    uint32 H=(uint32(I+1)*0x9e3779b1u)&Bits;
    H=((H^(H>>15))*0x85ebca77u)&Bits;
    H=((H^(H>>13))*0xc2b2ae3du)&Bits;
    return int(H^(H>>16));
}

// The panels that a walk treads on, found from above as a foot would.
static void Treads(UWorld* World,const ANightIsland& Land,const TArray<V>& Walk,TArray<int>& Out)
{
    const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
    for(int J=1;J<Walk.Num();++J)
    {
        const int Count=FMath::Max(1,int(FMath::CeilToInt(V::Distance(Walk[J-1],Walk[J])/40.)));
        for(int K=0;K<=Count;++K)
        {
            const V P=FMath::Lerp(Walk[J-1],Walk[J],double(K)/Count);
            FHitResult Hit;
            if(!World->LineTraceSingleByObjectType(Hit,P+V(0,0,45),P-V(0,0,45),Solid))continue;
            const int Id=Land.Breakable(Hit);
            if(Id!=INDEX_NONE)Out.AddUnique(Id);
        }
    }
}

// Open each room once with all its neighbours stocked. Then take out
// every raised floor in isolation. Keep the live movement, interaction,
// and inventory rules throughout, including the second open in one tick.
static bool Fall(UWorld* World,ANightMode& Mode,ANightIsland& Land,ANightFighter& Auditor,const TArray<TArray<int>>& Ways)
{
    auto* State=World->GetGameState<ANightState>();
    if(!State || Mode.Items.Num() || Mode.Chests.Num())return false;
    Mode.Match=State;
    State->Match=TEXT("ChestFall");
    const auto& A=Land.Architecture;
    const V Stand(0,0,Auditor.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.);
    const auto Body=Auditor.GetCapsuleComponent()->GetCollisionShape();
    const FCollisionObjectQueryParams Terrain(ECC_WorldStatic);
    FCollisionQueryParams Ignore(SCENE_QUERY_STAT(FallRoom),false,&Auditor);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int Tests=0,Issues=0,Drops=0,Shifted=0,Opened=0,Taken=0,Routes=0;
    const auto InitialGear=Auditor.Gear;
    uint32 SeenItems=0;
    if(InitialGear.ContainsByPredicate([](const auto& Slot){return Slot.Equipped || Slot.Loaded || Slot.Spare;}))
        return false;
    FString Report=TEXT("room,slab,sequence,x,y,z,fall_cm,shift_cm,blocks_walk,reachable,opened,items_taken,ok\n");
    auto Stock=[&](int Id)
    {
        auto* Chest=ANightChest::SpawnRoom(Land,Id,6151);
        if(!Chest)return false;
        if(Mode.Chests.IsValidIndex(Id))Mode.Chests[Id]=Chest;
        else Mode.Chests.Add(Chest);
        return true;
    };
    for(int Id=0;Id<A.Rooms.Num();++Id)if(!Stock(Id))return false;
    auto Approach=[&](V Point,auto Accept)
    {
        if(Accept(Auditor.GetActorLocation()))return true;
        for(int K=0;K<64;++K)
        {
            const double Angle=(K*7%16)*UE_DOUBLE_PI/8.;
            const V G=Point+V(cos(Angle),sin(Angle),0)*(106.+K/16*36.);
            FHitResult Base;
            if(!World->LineTraceSingleByObjectType(Base,G+V(0,0,62),G-V(0,0,147),Terrain,Ignore)
                || Base.ImpactNormal.Z<.8)continue;
            const V Spot=Base.ImpactPoint+Stand;
            if(World->OverlapBlockingTestByChannel(Spot,FQuat::Identity,ECC_Pawn,Body,Ignore))continue;
            Auditor.SetActorLocation(Spot,false,nullptr,ETeleportType::TeleportPhysics);
            if(Accept(Spot))return true;
        }
        return false;
    };
    // Exercise both orders. An opened chest leaves loose supplies which
    // can land on a different patch from the case itself.
    for(int Sequence:{0,1,2})for(int Id=0;Id<A.Rooms.Num();++Id)
    {
        const bool Break=Sequence!=0;
        const auto& Room=A.Rooms[Id];
        const int Slab=Room.Floor;
        if(Break && Slab==INDEX_NONE)continue;
        Auditor.Gear=InitialGear;
        auto* Chest=Mode.Chests[Id].Get();
        bool Ready=false,Got=false;
        auto Open=[&](bool Fallen)
        {
            const V Latch=Chest->GetActorLocation();
            if(!Fallen && Ways[Id].Num())
                Auditor.SetActorLocation(A.Walks[Ways[Id][0]].Last()+Stand,false,nullptr,ETeleportType::TeleportPhysics);
            auto Reach=[&](V){return Chest->CanReach(Auditor) && ANightChest::Nearby(Auditor)==Chest;};
            Ready=Fallen?Approach(Latch,Reach):Reach(Latch);
            Got=Ready && Chest->Open(&Auditor) && !Chest->Open(&Auditor) && Mode.Items.Num()==2;
            if(Got)++Opened;
        };
        if(Sequence==2)Open(false);
        Auditor.SetActorLocation(V(0,0,20000),false,nullptr,ETeleportType::TeleportPhysics);
        if(Break)
        {
            if(!Land.Strike(Slab,A.Panels[Slab].Strength,Room.Foot,V::UpVector))return false;
            ++Drops;
            int Moving=0;
            for(const auto& Box:Mode.Chests)
            {
                if(!Box->InFlight())continue;
                ++Moving;
                if(Box->CanReach(Auditor) || !Box->CheckDescent())++Issues;
            }
            if(!Moving && Room.Foot.Z-Chest->GetActorLocation().Z>20.)++Issues;
        }
        const V At=Chest->GetActorLocation();
        const double Down=Room.Foot.Z+1.-At.Z,Side=V::Dist2D(Room.Foot,At);
        if(Side>1.)++Shifted;
        bool Blocked=false;
        // Test the capsule against the moved chest itself, with the actual
        // collision shape and orientation rather than a clearance estimate.
        if(Break)for(const auto& Line:A.Walks)
        {
            if(Blocked)break;
            for(int J=1;J<Line.Num();++J)
            {
                if(FMath::PointDistToSegment(At,Line[J-1],Line[J])>226.)continue;
                ++Routes;
                FHitResult Hit;
                if(Chest->Case->SweepComponent(Hit,Line[J-1]+Stand,Line[J]+Stand,FQuat::Identity,Body,false))
                {Blocked=true;break;}
            }
        }
        if(Sequence!=2)Open(Break);
        bool Grounded=true;
        for(auto& Loot:Mode.Items)
        {
            if(!Loot->CheckDescent())++Issues;
            const V Spot=Loot->GetActorLocation();
            if(!World->LineTraceTestByChannel(Spot+V(0,0,5),Spot-V(0,0,63),ECC_Visibility,Ignore))Grounded=false;
        }
        int Count=0;
        // The case must supply a weapon and a utility item to an empty loadout.
        if(Got && (Mode.Items[0]->Kind<NightRules::Pistol || Mode.Items[0]->Kind>NightRules::Sniper ||
                   Mode.Items[1]->Kind<NightRules::Ammo || Mode.Items[1]->Kind>NightRules::Armor))++Issues;
        while(Got && Count<2)
        {
            auto Touch=[&](V){return Auditor.ClosestSupply(NightRules::CollectRadius)!=nullptr;};
            if(!Mode.Items.Num() || !Approach(Mode.Items[0]->GetActorLocation(),Touch))break;
            auto* Item=Auditor.ClosestSupply(NightRules::CollectRadius);
            // One new player per pickup so the action cooldown is respected
            // without advancing the clock in this synchronous fixture.
            auto* Guest=World->SpawnActor<ANightFighter>(Auditor.GetActorLocation(),FRotator::ZeroRotator,Params);
            if(!Guest)return false;
            Guest->Enter(TEXT("guest"),TEXT("Guest"),TEXT("sol"),false,91);
            Guest->Gliding=false;
            // Carry the same player's inventory across those two ticks. Ammo
            // only becomes useful after the first firearm has been collected.
            Guest->Gear=Auditor.Gear;
            const int Kind=Item->Kind;
            Guest->Pickup(Item);
            Auditor.Gear=Guest->Gear;
            Guest->Destroy();
            if(IsValid(Item))break;
            if(Kind>=0 && Kind<=NightRules::Armor)SeenItems|=1u<<Kind;
            ++Count;
            ++Taken;
        }
        const bool OK=(!Break || Down>1.) && !Blocked && Got && Grounded && Count==2;
        ++Tests;
        Report+=FString::Printf(TEXT("%d,%d,%d,%.0f,%.0f,%.0f,%.1f,%.1f,%d,%d,%d,%d,%d\n"),
            Id,Slab,Sequence,At.X,At.Y,At.Z,Down,Side,Blocked,Ready,Got,Count,OK);
        if(!OK && ++Issues<=24)
            UE_LOG(LogTemp,Warning,TEXT("Chest fall. Room %d floor %d order %d grounded %d dropped %.1f cm, shifted %.1f cm. Blocked %d reached %d opened %d taken %d"),
                Id,Slab,Sequence,Grounded,Down,Side,Blocked,Ready,Got,Count);
        for(auto& Loot:Mode.Items)if(IsValid(Loot))Loot->Destroy();
        Mode.Items.Reset();
        if(Break)
        {
            State->Damage.Clear();
            Land.Restore();
        }
        // A break can take several chests with it. Restore every affected
        // room, including neighbours on the same floor and storeys above.
        for(int K=0;K<Mode.Chests.Num();++K)
        {
            ANightChest* Box=Mode.Chests[K].Get();
            if(K==Id || Box->Footing!=A.Rooms[K].Floor)
            {
                Box->Destroy();
                if(!Stock(K))return false;
            }
        }
    }
    for(auto& Box:Mode.Chests)Box->Destroy();
    Mode.Chests.Reset();
    UE_LOG(LogTemp,Display,TEXT("Chest item coverage %02x"),SeenItems);
    if(A.Rooms.Num()>=128 && SeenItems!=((1u<<(NightRules::Armor+1))-1))++Issues;
    UE_LOG(LogTemp,Display,TEXT("Chest fall. %d trials, %d drops, %d sideways moves, %d route probes, %d opened, %d items taken, %d issues"),
        Tests,Drops,Shifted,Routes,Opened,Taken,Issues);
    return FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/TEXT("ChestFall.csv")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && !Issues;
}

static bool Run(UWorld* World,ANightMode& Mode,ANightIsland& Land)
{
    const double Began=FPlatformTime::Seconds();
    FNightArchitecture& A=Land.Architecture;
    const auto& Lots=NightReach::Lots();
    const int N=A.Rooms.Num();
    if(!Land.Ready() || N<2 || FParse::Param(FCommandLine::Get(),TEXT("NightLoft")))
    {
        UE_LOG(LogTemp,Error,TEXT("Chest audit needs the whole island. This one has %d rooms"),N);
        return false;
    }
    int Seeds=16384;
    FParse::Value(FCommandLine::Get(),TEXT("NightSeeds="),Seeds);
    Seeds=FMath::Clamp(Seeds,256,65536);
    // A stricter threshold for outdoor areas may be requested separately.
    float Limit=100.f;
    FParse::Value(FCommandLine::Get(),TEXT("NightBare="),Limit);
    int Faults=0;
    auto Fault=[&Faults](const FString& Where,const TCHAR* What)
    {
        if(++Faults<=24)UE_LOG(LogTemp,Error,TEXT("Chest audit fault. %s %s"),*Where,What);
    };
    auto Tag=[](const TCHAR* Kind,int I){return FString::Printf(TEXT("%s %d"),Kind,I);};

    // The rule of the construction check. A walk leads to the chest whose latch is closest
    // to its end.
    TArray<TArray<int>> Ways;
    Ways.SetNum(N);
    for(int I=0;I<A.Walks.Num();++I)
    {
        if(A.Walks[I].Num()<2)continue;
        int Nearest=0;
        double Least=DBL_MAX;
        for(int R=0;R<N;++R)
        {
            const double D=V::DistSquared(A.Rooms[R].Foot+A.Rooms[R].Facing.GetAxisX()*136.,A.Walks[I].Last());
            if(D<Least){Least=D;Nearest=R;}
        }
        Ways[Nearest].Add(I);
    }

    // For each room upstairs, take away every panel on the way there in turn and ask the
    // route planner again. Only the plan changes, never the scene, and whatever fell is put
    // back at once. If the chest's own floor falls then the chest comes down with it, so
    // that doesn't count.
    int Upstairs=0,Cut=0;
    TArray<bool> Frail;
    Frail.Init(false,N);
    for(int I=0;I<N;++I)
    {
        if(Ways[I].IsEmpty()){Fault(Tag(TEXT("Room"),I),TEXT("has no walk"));continue;}
        const int Slab=A.Rooms[I].Floor;
        if(Slab==INDEX_NONE)continue;
        ++Upstairs;
        const FVector2D Street=Land.Footpaths.Destination(FVector2D(A.Walks[Ways[I][0]][0]));
        const V Start=ANightIsland::At(Street.X,Street.Y);
        if(!FNightHouseRoute().Pick(Land,Start,I))
        {
            Fault(Tag(TEXT("Room"),I),TEXT("can't be reached from the street"));
            continue;
        }
        TArray<int> Under,Fallen;
        for(const int Way:Ways[I])Treads(World,Land,A.Walks[Way],Under);
        for(const int Id:Under)
        {
            A.Strike(Id,A.Panels[Id].Remaining,Fallen);
            Frail[I]=A.IsLive(Slab) && !FNightHouseRoute().Pick(Land,Start,I);
            for(const int Down:Fallen)A.Panels[Down].Remaining=A.Panels[Down].Strength;
            if(Frail[I]){++Cut;break;}
        }
    }

    FString Locations=TEXT("room,lot,kind,building,floor,area,x,y,z,yaw,support,cut,paths,guaranteed,wing\n");
    FString Stocked=TEXT("round,seed,room\n");
    FString Approaches=TEXT("room,path,step,x,y,z\n");
    TArray<FTally> Tallies;
    TMap<FString,int> Known;
    TArray<TArray<int,TInlineAllocator<8>>> Member;
    Member.SetNum(N);
    auto Join=[&](int Socket,const TCHAR* Scope,const FString& Name,const FString& Within)
    {
        int& Slot=Known.FindOrAdd(FString(Scope)+TEXT(" ")+Name);
        if(!Slot)
        {
            FTally& Fresh=Tallies.AddDefaulted_GetRef();
            Fresh.Scope=Scope;
            Fresh.Name=Name;
            Fresh.Area=Within;
            Fresh.Spot=A.Rooms[Socket].Foot;
            Slot=Tallies.Num();
        }
        FTally& T=Tallies[Slot-1];
        ++T.Rooms;
        if(A.Rooms[Socket].Floor!=INDEX_NONE)++T.Upstairs;
        if(Frail[Socket])++T.Frail;
        Member[Socket].Add(Slot-1);
    };
    for(int I=0;I<N;++I)
    {
        const FNightChestSocket& Room=A.Rooms[I];
        // Lots never overlap. This is the one whose rim the chest is furthest inside.
        int Lot=0;
        double Rim=DBL_MAX;
        for(int K=0;K<Lots.Num();++K)
        {
            const double D=V::Dist2D(Room.Foot,Lots[K].Origin)-Lots[K].Radius;
            if(D<Rim){Rim=D;Lot=K;}
        }
        if(Room.Wayside)
        {
            if(Rim<300. || Room.Floor!=INDEX_NONE || Ways[I].IsEmpty())
                Fault(Tag(TEXT("Wayside"),I),TEXT("has no clear approach outside the lots"));
        }
        else if(Rim>0.)Fault(Tag(TEXT("Room"),I),TEXT("is outside every lot"));
        // The shops around a plaza share its lot. Tell them apart by their doors, which have
        // the same numbers in Routes.csv.
        const int Shop=Land.Passages.IndexOfByPredicate([&Room](const FNightPassage& Door)
        {
            return V::DistSquared2D(Door.Center,Room.Foot)<FMath::Square(500.);
        });
        const double Rise=Room.Foot.Z-ANightIsland::Height(Room.Foot.X,Room.Foot.Y);
        const int Storey=Room.Floor==INDEX_NONE?0:FMath::Max(1,int(FMath::RoundToInt(Rise/350.)));
        const FString Area=ANightIsland::NameAt(Room.Wayside?Room.Foot:Lots[Lot].Origin),Level=Tag(TEXT("Floor"),Storey);
        Join(I,TEXT("island"),TEXT("All rooms"),TEXT(""));
        Join(I,TEXT("floor"),Level,TEXT(""));
        Join(I,TEXT("area"),Area,Area);
        Join(I,TEXT("area floor"),Area+TEXT(" ")+Level,Area);
        const FString Building=Room.Wayside?FString::Printf(TEXT("W%04d"),I):Shop==INDEX_NONE?FString::Printf(TEXT("L%04d"),Lot):FString::Printf(TEXT("S%02d"),Shop);
        const FString Wing=Room.Wing.IsNone()?FString():Room.Wing.ToString();
        const FString Unit=Wing.IsEmpty()?Building:Building+TEXT(".")+Wing;
        Join(I,TEXT("building"),Unit,Area);
        const int Kind=Room.Wayside?INDEX_NONE:Lots[Lot].Kind;
        const bool Built=Kind>=0 && (Kind<20 || (Kind>=30 && Kind<50) || Kind>=60);
        if(Room.Wayside?(Room.Building!=INDEX_NONE && Room.Building!=I):Built!=(Room.Building!=INDEX_NONE))Fault(Building,TEXT("has the wrong chest rule"));
        Locations+=FString::Printf(TEXT("%d,%d,%d,%s,%d,%s,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%d,%s\n"),
            I,Room.Wayside?INDEX_NONE:Lot,Room.Wayside?INDEX_NONE:Lots[Lot].Kind,*Building,Storey,*Area,Room.Foot.X,Room.Foot.Y,Room.Foot.Z,Room.Facing.Rotator().Yaw,
            Room.Floor,int(Frail[I]),Ways[I].Num(),int(Room.Building!=INDEX_NONE),*Wing);
        for(int Path:Ways[I])
        {
            int Step=0;
            for(const V& Foot:A.Walks[Path])
                Approaches+=FString::Printf(TEXT("%d,%d,%d,%.3f,%.3f,%.3f\n"),I,Path,Step++,Foot.X,Foot.Y,Foot.Z);
        }
        Join(I,TEXT("room"),FString::FromInt(I),Area);
        if(Frail[I])Join(I,TEXT("access"),TEXT("Cut off by one panel"),TEXT(""));
    }
    for(const FNightPlace& Place:ANightIsland::Places())
        if(!Known.Contains(FString(TEXT("area "))+Place.Name))Fault(Place.Name,TEXT("has no rooms"));

    // One independent coin per room. In a building of n rooms the empty
    // result (probability 2^-n) is remapped to a uniform single award.
    // For a subset of k rooms this moves mass k/n * 2^-n from count 0 to
    // count 1. Derive its expected count, variance and fourth moment. This
    // tests both per-floor fairness and the expected within-house correlation.
    TArray<double> Odds;
    Odds.Init(.5,N);
    double Drift=0.,Play=0.,Baseline=0.,Prior=0.;
    int Pinned=0,Houses=0,Optional=0;
    TArray<TArray<int>> Members;
    Members.SetNum(N);
    for(int I=0;I<N;++I)
    {
        const int Key=A.Rooms[I].Building;
        if(Key==INDEX_NONE)Members[I].Add(I);
        else if(Key<0 || Key>I || A.Rooms[Key].Building!=Key)
        {
            Fault(Tag(TEXT("Room"),I),TEXT("has an invalid building anchor"));
            return false;
        }
        else Members[Key].Add(I);
    }
    for(int First=0;First<N;++First)
    {
        const auto& Family=Members[First];
        if(Family.IsEmpty())continue;
        const bool Required=A.Rooms[First].Building!=INDEX_NONE;
        if(Required)++Houses;
        else ++Optional;
        const int Count=Family.Num();
        const double Extra=Required?FMath::Pow(.5,double(Count))/Count:0.;
        const double Chance=.5+Extra;
        const double Cov=.25-Chance*Chance;
        if(Chance==1.)++Pinned;
        Baseline+=Count*Chance*Chance;
        Play+=Count*FMath::Square(Chance*(1.-Chance))+Count*(Count-1)*Cov*Cov;
        TMap<int,int> Groups;
        for(int I:Family)
        {
            Odds[I]=Chance;
            for(int Part:Member[I])++Groups.FindOrAdd(Part);
        }
        for(const auto& Group:Groups)
        {
            FTally& T=Tallies[Group.Key];
            const int K=Group.Value;
            const double Mean=K*Chance;
            double Variance=0.,Fourth=0.;
            double Weight=FMath::Pow(.5,double(K));
            for(int Q=0;Q<=K;++Q)
            {
                const double Probability=Weight+(Q==1?1.:Q==0?-1.:0.)*K*Extra;
                const double Deviation=FMath::Square(Q-Mean);
                Variance+=Probability*Deviation;
                Fourth+=Probability*Deviation*Deviation;
                Weight*=double(K-Q)/(Q+1);
            }
            T.Expected+=Mean;
            T.Fourth+=Fourth+6.*Variance*T.Variance;
            T.Variance+=Variance;
            if(T.Scope==TEXT("building"))
            {
                if(Required && (K!=Count || T.Rooms!=K))Fault(T.Name,TEXT("does not match the independently mapped building"));
                T.Guaranteed=Required;
            }
        }
    }
    Play*=Seeds-1;
    UE_LOG(LogTemp,Display,TEXT("Chest guarantees. %d reserve groups, %d single rooms, %d optional outdoor locations."),Houses,Pinned,Optional);
    TArray<uint8> Stock,Before;
    Stock.Init(0,N);
    TSet<uint64> Seen;
    uint64 Digest=0xcbf29ce484222325ull;
    int64 Changed=0;
    int Last=0;
    for(int J=0;J<Seeds;++J)
    {
        const int Seed=SeedAt(J);
        const TArray<int> Layout=ANightChest::Choose(A.Rooms,Seed);
        const int Count=Layout.Num();
        bool Sound=Count>0 && Count<N && Layout==ANightChest::Choose(A.Rooms,Seed);
        uint64 Print=0xcbf29ce484222325ull;
        int Kept=0;
        double Current=0.;
        Swap(Stock,Before);
        Stock.Init(0,N);
        for(const int Id:Layout)
        {
            if(!Stock.IsValidIndex(Id) || Stock[Id]){Sound=false;continue;}
            Stock[Id]=1;
            Current+=Odds[Id];
            if(J<64)Stocked+=FString::Printf(TEXT("%d,%d,%d\n"),J,Seed,Id);
            Kept+=Before[Id];
            Print=(Print^uint64(Id))*0x100000001b3ull;
            for(const int At:Member[Id])++Tallies[At].Now;
        }
        if(!Sound)Fault(Tag(TEXT("Seed"),Seed),TEXT("drew a layout that is empty, full, invalid or not repeatable"));
        bool Twice=false;
        Seen.Add(Print,&Twice);
        if(Twice)Fault(Tag(TEXT("Seed"),Seed),TEXT("drew the same layout as another seed"));
        Digest=(Digest^Print)*0x100000001b3ull;

        if(J)
        {
            // How many rooms two unrelated layouts have in common, and how far that strays.
            Changed+=Count+Last-2*Kept;
            Drift+=Kept-Current-Prior+Baseline;
        }
        Last=Count;
        Prior=Current;
        for(FTally& T:Tallies)
        {
            T.Fewest=FMath::Min(T.Fewest,T.Now);
            T.Most=FMath::Max(T.Most,T.Now);
            if(!T.Now)++T.Bare;
            T.Stocked+=T.Now;
            T.Squares+=double(T.Now)*T.Now;
            T.Strays+=FMath::Square(T.Now-T.Expected);
            T.Now=0;
        }
    }

    // Test variation against the distribution of the award policy above.
    double Uneven=0.,Bare=0.;
    int Buildings=0;
    const FTally *Steepest=&Tallies[0],*Widest=&Tallies[0];
    FString CSV=TEXT("scope,name,area,rooms,upstairs,cut_by_one_panel,fewest,average,most,deviation,bare_percent,stocked_percent,skew,spread,x,y,z\n");
    for(FTally& T:Tallies)
    {
        const double Average=double(T.Stocked)/Seeds;
        const double Deviation=FMath::Sqrt(FMath::Max(0.,T.Squares/Seeds-Average*Average));
        const double Luck=Seeds*T.Variance;
        if(Luck>1.e-10)
        {
            T.Skew=(double(T.Stocked)-Seeds*T.Expected)/FMath::Sqrt(Luck);
            T.Spread=T.Strays/Luck;
            const double Delta=FMath::Sqrt(FMath::Max(0.,T.Fourth/FMath::Square(T.Variance)-1.)/Seeds);
            if(FMath::Abs(T.Skew)>=Sure)Fault(T.Scope+TEXT(" ")+T.Name,TEXT("has biased awards"));
            if(FMath::Abs(T.Spread-1.)>Sure*Delta+1.e-6)
                Fault(T.Scope+TEXT(" ")+T.Name,TEXT("has the wrong variance"));
        }
        else if(T.Fewest!=T.Expected || T.Most!=T.Expected)
            Fault(T.Name,TEXT("has variable awards on a mandatory single slot"));
        if(FMath::Abs(T.Skew)>FMath::Abs(Steepest->Skew))Steepest=&T;
        if(FMath::Abs(T.Spread-1.)>FMath::Abs(Widest->Spread-1.))Widest=&T;
        CSV.Appendf(TEXT("%s,%s,%s,%d,%d,%d,%d,%.3f,%d,%.3f,%.3f,%.3f,%.2f,%.3f,%.0f,%.0f,%.0f\n"),*T.Scope,*T.Name,*T.Area,
            T.Rooms,T.Upstairs,T.Frail,T.Fewest,Average,T.Most,Deviation,100.*T.Bare/Seeds,100.*Average/T.Rooms,
            T.Skew,T.Spread,T.Spot.X,T.Spot.Y,T.Spot.Z);
        if(T.Scope==TEXT("area") && 100.*T.Bare/Seeds>Limit)Fault(T.Name,TEXT("goes without a chest too often"));
        if(T.Guaranteed && T.Bare>0)Fault(T.Name,TEXT("had no chest in at least one match"));
        if(T.Scope==TEXT("room"))Uneven+=T.Skew*T.Skew/FMath::Max(1,N-Pinned);
        else if(T.Scope==TEXT("building")){if(T.Guaranteed){++Buildings;Bare+=double(T.Bare)/Seeds;}}
        else if(T.Scope!=TEXT("area floor"))
            UE_LOG(LogTemp,Display,TEXT("Chest audit %s. %s: %d rooms, %d upstairs. %d to %d stocked, %.1f on average, give or take %.1f. None in %.2f%% of matches"),
                *T.Scope,*T.Name,T.Rooms,T.Upstairs,T.Fewest,T.Most,Average,Deviation,100.*T.Bare/Seeds);
    }
    if(Buildings!=Houses)Fault(TEXT("Chest guarantees"),TEXT("disagree with the authored building count"));
    if(FMath::Abs(Uneven-1.)>=Sure*FMath::Sqrt(2./FMath::Max(1,N-Pinned-1)))Fault(TEXT("The sample"),TEXT("favours some rooms over others"));
    const double Echo=Play>0.?Drift/FMath::Sqrt(Play):0.;
    if(FMath::Abs(Echo)>=Sure)Fault(TEXT("Each layout"),TEXT("takes after the one before it"));

    // Now the real thing. Place has to put every chest of a layout in its own room, and a
    // fighter at the end of any walk there has to be offered that chest and no other.
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Fighter=World->SpawnActor<ANightFighter>(V(0,0,20000),FRotator::ZeroRotator,Spawn);
    if(!Fighter)return false;
    Fighter->Enter(TEXT("auditor"),TEXT("Auditor"),TEXT("sol"),false,128);
    Fighter->Gliding=false;
    Fighter->GetCharacterMovement()->StopMovementImmediately();
    const V Stand(0,0,Fighter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.);
    int Placed=0;
    for(int J=0;J<Rounds;++J)
    {
        const TArray<int> Layout=ANightChest::Choose(A.Rooms,SeedAt(J));
        ANightChest::Place(Mode,Land,SeedAt(J));
        if(Mode.Chests.Num()!=Layout.Num())Fault(Tag(TEXT("Seed"),SeedAt(J)),TEXT("didn't place every chest"));
        for(int K=0;K<FMath::Min(Layout.Num(),Mode.Chests.Num());++K)
        {
            const ANightChest* Chest=Mode.Chests[K].Get();
            const int Id=Layout[K];
            const FNightChestSocket& Room=A.Rooms[Id];
            if(!Chest || Chest->Socket!=Id || Chest->Footing!=Room.Floor || !Chest->Closed()
                || V::DistSquared(Chest->GetActorLocation(),Room.Foot)>9.
                || (Chest->GetActorForwardVector()|Room.Facing.GetAxisX())<.999)
            {
                Fault(Tag(TEXT("Room"),Id),TEXT("got its chest in the wrong place"));
                continue;
            }
            ++Placed;
            for(const int Way:Ways[Id])
            {
                Fighter->SetActorLocation(A.Walks[Way].Last()+Stand,false,nullptr,ETeleportType::TeleportPhysics);
                if(!Chest->CanReach(*Fighter) || ANightChest::Nearby(*Fighter)!=Chest)
                    Fault(Tag(TEXT("Room"),Id),TEXT("has a chest that can't be opened from its walk"));
            }
        }
        for(ANightChest* Chest:Mode.Chests)if(IsValid(Chest))Chest->Destroy();
        Mode.Chests.Reset();
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightChestFall")) && !Fall(World,Mode,Land,*Fighter,Ways))
        Fault(TEXT("Settling"),TEXT("couldn't clear every collapsed floor and recover the contents"));
    Fighter->Destroy();

    const auto Save=[&](const FString& Text,const TCHAR* Name)
    {
        return FFileHelper::SaveStringToFile(Text,*(FPaths::ProjectSavedDir()/Name),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    };
    const bool Wrote=Save(CSV,TEXT("ChestAudit.csv")) && Save(Locations,TEXT("ChestRooms.csv")) &&
        Save(Stocked,TEXT("ChestStock.csv")) && Save(Approaches,TEXT("ChestPaths.csv"));
    UE_LOG(LogTemp,Display,TEXT("Chest audit draw. %d seeds, digest %016llx on island %08x. %.1f%% of rooms change from one match to the next"),
        Seeds,Digest,NightReach::IslandStamp(),100.*double(Changed)/(double(N)*(Seeds-1)));
    UE_LOG(LogTemp,Display,TEXT("Chest audit chance. Skew %.2f at most, for %s %s. Spread %.3f, for %s %s. All rooms %.3f, echo %.2f"),
        Steepest->Skew,*Steepest->Scope,*Steepest->Name,Widest->Spread,*Widest->Scope,*Widest->Name,Uneven,Echo);
    UE_LOG(LogTemp,Display,TEXT("Chest audit. %d rooms in %d reserve groups, %.1f of them bare in a match. %d upstairs, %d cut off by one panel. %d chests placed in %d rounds. %d faults in %.0f ms"),
        N,Buildings,Bare,Upstairs,Cut,Placed,Rounds,Faults,1000.*(FPlatformTime::Seconds()-Began));
    return Wrote && !Faults;
}
}
#endif

namespace NightChecks
{
bool Routes(UWorld* World)
{
#if UE_BUILD_SHIPPING
    return false;
#else
    using V=FVector;
    auto* Mode=World->GetAuthGameMode<ANightMode>();
    auto* State=World->GetGameState<ANightState>();
    if(!State || !Mode)return false;
    State->Phase=ENightPhase::Battle;
    auto* Land=State->Prepare();
    if(FParse::Param(FCommandLine::Get(),TEXT("NightChestsAudit")))return Land && ChestAudit::Run(World,*Mode,*Land);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int Runs=0,Failed=0,Taken=0;
    FString CSV=TEXT("kind,index,direction,weapon,clear,taken,exit,x,y,z\n");
    auto Try=[&](int Index,V Item,const FNightPassage* Door,double Sign)
    {
        int Kind=1+(Runs++%4);
        const double Step=Land->Height(Item.X,Item.Y);
        V Foot=Door?Door->Center-Door->Forward*Door->Half*Sign:Item;
        V Pass=Door?Door->Center:Item;
        V Exit=Door?Door->Center+Door->Forward*Door->Half*Sign:Item;
        auto Lift=[&](V P){return Land->At(P.X,P.Y,96.);};
        V Start=Lift(Foot);
        auto* F=World->SpawnActor<ANightFighter>(Start,FRotator::ZeroRotator,Params);
        if(!F){++Failed;return;}
        F->Enter(TEXT("pilot"),TEXT("Test"),TEXT("sol"),false,128);
        F->Gliding=false;
        F->GetCharacterMovement()->StopMovementImmediately();
        const auto* Cap=F->GetCapsuleComponent();
        FCollisionShape Volume=FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius(),Cap->GetScaledCapsuleHalfHeight());
        FCollisionQueryParams Filter(SCENE_QUERY_STAT(NightRoutes),false,F);
        bool Clear=!World->OverlapBlockingTestByChannel(Start,FQuat::Identity,ECC_Pawn,Volume,Filter);
        FHitResult Block;
        auto Travel=[&](V A,V B)
        {
            for(int J=1;J<=24;J++)
            {
                V Point=Lift(FMath::Lerp(A,B,J/24.));
                F->SetActorLocation(Point,true,&Block);
                if(!F->GetActorLocation().Equals(Point,.5))return false;
            }
            return true;
        };
        if(Door)Clear=Clear && Travel(Foot,Pass) && Travel(Pass,Item);
        const bool Above=FMath::Abs(Step-Item.Z)<15.;
        auto* Loot=Mode->TestParcel(Item,Kind);
        auto* Closest=F->ClosestSupply();
        bool Picked=false;
        if(Closest && Loot==Closest)
        {
            F->Pickup(Loot);
            Picked=F->Gear[Kind].Equipped && F->Gear[Kind].Loaded>0 && !IsValid(Loot);
        }
        if(IsValid(Loot)){Mode->Items.RemoveSingleSwap(Loot);Loot->Destroy();}
        bool Left=!Door || (Travel(Item,Pass) && Travel(Pass,Exit));
        if(Picked)++Taken;
        FString Line=FString::Printf(TEXT("%s,%d,%.0f,%d,%d,%d,%d,%.1f,%.1f,%.1f"),
            Door?TEXT("shop"):TEXT("cache"),Index,Sign,Kind,int(Clear&&Above),int(Picked),int(Left),Item.X,Item.Y,Item.Z);
        CSV+=Line+LINE_TERMINATOR;
        if(!Clear || !Picked || !Left || !Above)
        {
            ++Failed;
            UE_LOG(LogTemp,Display,TEXT("Route blocked %s ground %.1f entry %.0f %.0f at %.0f %.0f"),*Line,Step,Start.X,Start.Y,
                    F->GetActorLocation().X,F->GetActorLocation().Y);
        }
        F->Destroy();
    };
    int I=0;
    for(const auto& House:Land->Passages)
    {
        Try(I,House.Item,&House,1);Try(I,House.Item,&House,-1);
        I++;
    }
    for(int J=0;J<Land->Caches.Num();J++)Try(J,Land->Caches[J],nullptr,0);
    bool Wrote=FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/TEXT("Routes.csv")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("Route tests. %d runs, %d collected, %d failed. %d doors, %d fixed caches."),Runs,Taken,Failed,
               2*Land->Passages.Num(),Land->Caches.Num());
    return Wrote && Runs>120 && Failed==0;
#endif
}
}
