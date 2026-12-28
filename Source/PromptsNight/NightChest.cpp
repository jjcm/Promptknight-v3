#include "NightChest.h"
#include "NightChestArt.h"
#include "NightRules.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightSupply.h"
#include "NightPilot.h"
#include "NightSound.h"
#include "Components/BoxComponent.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "Engine/World.h"

ANightChest::ANightChest()
{
    bReplicates=true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(2.f);
    SetNetCullDistanceSquared(FMath::Square(31500.f));
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Foot")));
    Load=CreateDefaultSubobject<USceneComponent>(TEXT("Basket"));
    Load->SetupAttachment(RootComponent);
    Case=CreateDefaultSubobject<UBoxComponent>(TEXT("Shell"));
    Case->SetupAttachment(Load);
    Case->SetRelativeLocation(FVector(0,0,34));
    Case->SetBoxExtent(FVector(43,51,34));
    Case->SetCollisionObjectType(ECC_WorldDynamic);
    Case->SetCollisionResponseToAllChannels(ECR_Block);
    Case->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Case->SetGenerateOverlapEvents(false);
    Case->SetCanEverAffectNavigation(false);
}
void ANightChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ANightChest,Opened);
    DOREPLIFETIME(ANightChest,Descent);
}
TArray<int> ANightChest::Choose(TConstArrayView<FNightChestSocket> Rooms,int Seed)
{
    // Roll each room independently, before making any mandatory awards.
    // The reserve stream picks one room uniformly in each empty building.
    // Nothing depends on the order that clients finish streaming the art.
    FRandomStream Draw(Seed^0x47534c54),Reserve(Seed^0x1d63a74b);
    TArray<int> Sockets;
    Sockets.Reserve(Rooms.Num());
    // The first socket of each house is its stable index. Different
    // floors can be authored in any order. -1 means the building has
    // a winner already. Otherwise count the rooms that missed.
    TArray<int,TInlineAllocator<1024>> Missing;
    Missing.Init(0,Rooms.Num());
    TBitArray<TInlineAllocator<32>> Rolled(false,Rooms.Num());
    for(int I=0;I<Rooms.Num();++I)
    {
        const int House=Rooms[I].Building;
        const bool Won=Draw.FRand()<.5f;
        Rolled[I]=Won;
        if(House==INDEX_NONE)continue;
        check(House>=0 && House<=I && Rooms[House].Building==House);
        if(Won)Missing[House]=-1;
        else if(Missing[House]>=0)++Missing[House];
    }
    // In an empty house choose the one-based ordinal among its sockets,
    // then count down as those sockets are visited. Emit in room order.
    for(int I=0;I<Rooms.Num();++I)
    {
        const int House=Rooms[I].Building;
        if(House==I && Missing[I]>0)Missing[I]=Reserve.RandRange(1,Missing[I]);
        if(Rolled[I] || (House!=INDEX_NONE && Missing[House]>0 && --Missing[House]==0))Sockets.Add(I);
    }
    // Keep a small development arena with no buildings playable too.
    if(Sockets.IsEmpty() && !Rooms.IsEmpty())Sockets.Add(Reserve.RandHelper(Rooms.Num()));
    return Sockets;
}
ANightChest* ANightChest::SpawnRoom(ANightIsland& Land,int Id,int Seed)
{
    const auto& Rooms=Land.Architecture.Rooms;
    if(!Land.HasAuthority() || !Rooms.IsValidIndex(Id))return nullptr;
    const auto& Spot=Rooms[Id];
    const FTransform At(Spot.Facing,Spot.Foot+FVector(0,0,1));
    auto* Chest=Land.GetWorld()->SpawnActorDeferred<ANightChest>(ANightChest::StaticClass(),At,
                    nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Chest)return nullptr;
    Chest->Socket=Id;
    Chest->Footing=Spot.Floor;
    Chest->Salt=Seed^int(uint32(Id+731)*0x619bdc7du);
    Chest->FinishSpawning(At);
    return Chest;
}
void ANightChest::Place(ANightMode& Host,ANightIsland& Land,int Seed)
{
    const auto& Rooms=Land.Architecture.Rooms;
    for(int Id:Choose(Rooms,Seed))
        if(auto* Chest=SpawnRoom(Land,Id,Seed))Host.Chests.Add(Chest);
    UE_LOG(LogTemp,Display,TEXT("Night stocked %d of %d rooms"),Host.Chests.Num(),Rooms.Num());
}
bool ANightChest::CanReach(const ANightFighter& Fighter) const
{
    if(!Closed() || Falling || !Fighter.Alive() || Fighter.Gliding || Fighter.Staged)return false;
    const FVector Latch=GetActorLocation()+FVector(0,0,53);
    const FVector From=Fighter.GetActorLocation();
    if(FVector::DistSquared(Latch,From)>FMath::Square(224.))return false;
    FCollisionQueryParams Test(SCENE_QUERY_STAT(ChestReach),false,this);
    Test.AddIgnoredActor(&Fighter);
    return !GetWorld()->LineTraceTestByChannel(From,Latch,ECC_Visibility,Test);
}
ANightChest* ANightChest::Nearby(const ANightFighter& Fighter)
{
    ANightChest* Best=nullptr;
    double Near=DBL_MAX;
    for(TActorIterator<ANightChest> It(Fighter.GetWorld());It;++It)
    {
        if(!IsValid(*It) || !It->CanReach(Fighter))continue;
        double D=FVector::DistSquared(It->GetActorLocation(),Fighter.GetActorLocation());
        if(D<Near){Best=*It;Near=D;}
    }
    return Best;
}
void ANightChest::Refresh()
{
    if(Closed())return;
    Case->SetRelativeLocation(FVector(0,0,19));
    Case->SetBoxExtent(FVector(43,51,19));
    SetActorTickEnabled(true);
    if(!Played && NightRules::Now(GetWorld())-Opened<.83f)
    {
        GetWorld()->GetSubsystem<UNightSound>()->At(nullptr,TEXT("Coffer"),GetActorLocation(),.71f,.998f);
        Played=true;
    }
}
bool ANightChest::Open(ANightFighter* Fighter)
{
    if(!HasAuthority() || !IsValid(Fighter) || !CanReach(*Fighter))return false;
    auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Host || !Host->Match || !Host->Match->OnIsland() || Host->Match->Phase==ENightPhase::Results)return false;
    // Reserve before spawning the first drop. A second player interacting in
    // the same server tick can neither reopen nor duplicate the contents.
    Opened=NightRules::Now(GetWorld());
#if !UE_BUILD_SHIPPING
    ++Fighter->RoomOpens;
#endif
    Refresh();
    ForceNetUpdate();
    // Opening lowers the lid by 30 cm. A neighbouring loft may have
    // already spilled items onto it. Keep those on the moving surface.
    for(auto& Parcel:Host->Items)
    {
        if(!IsValid(Parcel))continue;
        const FVector Spot=Parcel->GetActorLocation();
        const FVector Local=GetActorTransform().InverseTransformPosition(Spot);
        if(FMath::Abs(Local.Z-71.)>4. || FMath::Abs(Local.X)>43.1 || FMath::Abs(Local.Y)>51.1)continue;
        Parcel->DropTo(Spot-FVector(0,0,30));
    }
    FRandomStream Dice(Salt);
    int Prizes[]={Dice.RandRange(NightRules::Pistol,NightRules::Sniper),Dice.RandRange(NightRules::Ammo,NightRules::Armor)};
    FVector Base=GetActorLocation();
    FCollisionQueryParams Filter(SCENE_QUERY_STAT(Spill),false,this);
    Filter.AddIgnoredActor(Fighter);
    const FVector Up(0,0,69);
    const auto Parcel=FCollisionShape::MakeSphere(19.f);
    const auto Ground=FCollisionObjectQueryParams(ECC_WorldStatic);
    const FVector Hand=Fighter->GetActorLocation();
    FVector FirstDrop=Base;
    for(int J=0;J<2;++J)
    {
        // Check the actual hover volume. A ray across the top of a closed
        // chest can pass cleanly while the item itself lands inside it.
        // Prefer an open patch of floor the player can reach immediately.
        const double Side=J?1.:-1.;
        const FVector Along=GetActorForwardVector(),Across=GetActorRightVector()*Side;
        FVector Target=Base+Along*15.+Across*31.+FVector(0,0,49);
        for(FVector2D Choice:{FVector2D(104,56),FVector2D(94,12),FVector2D(50,86),
            FVector2D(-14,96),FVector2D(-81,69),FVector2D(-105,23),FVector2D(100,-47)})
        {
            const FVector Spot=Base+Along*Choice.X+Across*Choice.Y;
            FHitResult Below;
            if(GetWorld()->LineTraceTestByChannel(Base+Up,Spot+Up,ECC_Visibility,Filter) ||
               !GetWorld()->LineTraceSingleByObjectType(Below,Spot+Up,Spot-Up*1.8,Ground,Filter) ||
               Below.ImpactNormal.Z<.67 || (J && FVector::DistSquared(Below.ImpactPoint,FirstDrop)<3600.))continue;
            const FVector Hover=Below.ImpactPoint+FVector(0,0,53);
            if(FVector::DistSquared(Hand,Hover)>FMath::Square(NightRules::CollectRadius) ||
               GetWorld()->OverlapBlockingTestByChannel(Hover,FQuat::Identity,ECC_Visibility,Parcel,Filter) ||
               GetWorld()->LineTraceTestByChannel(Hand,Hover,ECC_Visibility,Filter))continue;
            Target=Below.ImpactPoint;
            break;
        }
        if(!J)FirstDrop=Target;
        Host->Supply(Target,Prizes[J],nullptr,J==0?Dice.RandRange(0,NightRules::Variants-1):0);
    }
    if(Fighter->Pilot)Fighter->Pilot->ClientNotice(TEXT("Chest opened"));
    return true;
}
void ANightChest::PinLanding()
{
    if(Falling)Load->SetRelativeLocation(FVector::ZeroVector,false,nullptr,ETeleportType::TeleportPhysics);
}
void ANightChest::Settle(ANightIsland& Land)
{
    if(!HasAuthority() || Footing==INDEX_NONE || Land.Architecture.IsLive(Footing))return;
    const FVector Old=GetActorLocation();
    FHitResult Floor;
    if(GetWorld()->LineTraceSingleByObjectType(Floor,Old+FVector(0,0,4),Old-FVector(0,0,40000),
        FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(LostLoft),false,this)))
    {
        // The room below may contain a stair landing, a narrow doorway or
        // another chest. Keep authored walking lines open for a full capsule.
        // Gather nearby segments once, before testing alternate landing spots.
        const FVector Center=Floor.ImpactPoint;
        const FQuat Facing=GetActorQuat();
        const double Half=Closed()?34.:19.;
        const auto Bounds=FCollisionShape::MakeBox(FVector(44,52,Half-1.));
        FCollisionQueryParams Ignore(SCENE_QUERY_STAT(SpillOver),false,this);
        const FCollisionObjectQueryParams Terrain(ECC_WorldStatic);
        using FSpan=TPair<FVector,FVector>;
        TArray<FSpan,TInlineAllocator<32>> Walk;
        for(const auto& Path:Land.Architecture.Walks)
        {
            for(int I=1;I<Path.Num();++I)
            {
                const FVector A=Path[I-1],B=Path[I];
                if(FMath::Max(A.Z,B.Z)<Center.Z-240. || FMath::Min(A.Z,B.Z)>Center.Z+110.
                    || FMath::Min(A.X,B.X)>Center.X+400. || FMath::Max(A.X,B.X)<Center.X-400.
                    || FMath::Min(A.Y,B.Y)>Center.Y+400. || FMath::Max(A.Y,B.Y)<Center.Y-400.)continue;
                Walk.Emplace(Facing.UnrotateVector(A-Center),Facing.UnrotateVector(B-Center));
            }
        }
        auto ClearPassage=[&](FVector Spot)
        {
            const FVector D=Facing.UnrotateVector(Spot-Center);
            // Project the way into the case's frame and expand by the
            // radius of a fighter. Also guard the low end of descending stairs.
            const FBox Lane(D-FVector(84,92,176),D+FVector(84,92,2.*Half+2));
            for(const auto& Segment:Walk)
                if(FMath::LineBoxIntersection(Lane,Segment.Key,Segment.Value,Segment.Value-Segment.Key))return false;
            return true;
        };
        auto Supported=[&](FVector Spot)
        {
            for(double X:{-33.,33.})for(double Y:{-39.,39.})
            {
                FHitResult Contact;
                const FVector Corner=Spot+Facing.RotateVector(FVector(X,Y,0));
                if(!GetWorld()->LineTraceSingleByObjectType(Contact,Corner+FVector(0,0,6),Corner-FVector(0,0,12),Terrain,Ignore)
                   || Contact.ImpactNormal.Z<.78)return false;
            }
            return true;
        };
        FVector Drop=Center;
        int Surface=Land.Breakable(Floor);
        int Best=-1;
        auto Offer=[&](const FHitResult& Below)
        {
            const FVector Spot=Below.ImpactPoint;
            if(Below.ImpactNormal.Z<.8 || GetWorld()->OverlapBlockingTestByChannel(
                Spot+FVector(0,0,Half+2),Facing,ECC_Pawn,Bounds,Ignore))return;
            const int Rank=(ClearPassage(Spot)?2:0)+(Supported(Spot)?1:0);
            if(Rank<=Best)return;
            Drop=Spot;
            Surface=Land.Breakable(Below);
            Best=Rank;
        };
        Offer(Floor);
        // Prefer the closest sound landing on this side of the room.
        const FVector Up(0,0,78);
        for(int I=0;Best<3 && I<60;++I)
        {
            const double Angle=(I*5%12)*UE_DOUBLE_PI/6.+(I/12)*UE_DOUBLE_PI/12.;
            const FVector Edge=Center+Facing.RotateVector(FVector(cos(Angle),sin(Angle),0.)*(60.+I/12*50.));
            if(GetWorld()->LineTraceTestByObjectType(Center+Up,Edge+Up,Terrain,Ignore))continue;
            FHitResult Below;
            if(GetWorld()->LineTraceSingleByObjectType(Below,Edge+FVector(0,0,23),Edge-FVector(0,0,37),Terrain,Ignore))
                Offer(Below);
        }
        Footing=Surface;
        const FVector Destination=Drop+FVector(0,0,1);
        const float Now=NightRules::Now(GetWorld());
        const FVector From=Falling?Descent.At(Descent.Progress(Now)):FootPosition();
        Falling=Descent.Plan(From,Destination,Now,GetWorld()->GetGravityZ());
        SetActorLocation(Destination,false,nullptr,ETeleportType::TeleportPhysics);
        ForceNetUpdate();
    }
}
FVector ANightChest::FootPosition() const
{
    return Load->GetComponentLocation();
}

void ANightChest::BeginFall()
{
    if(Descent.Start<0.f || Descent.Duration<=0.f)
    {
        Falling=false;
        Load->SetRelativeLocation(FVector::ZeroVector);
        return;
    }
    Falling=true;
    SetActorTickEnabled(true);
    UpdateFall(NightRules::Now(GetWorld()),false);
}

void ANightChest::UpdateFall(float Clock,bool Sound)
{
    if(!Falling)return;
    const double T=FMath::Max(0.,double(Clock)-Descent.Start)/Descent.Duration;
    if(T<1.)
    {
        Load->SetWorldLocation(Descent.At(T),false,nullptr,ETeleportType::TeleportPhysics);
        return;
    }
    Falling=false;
    Load->SetRelativeLocation(FVector::ZeroVector,false,nullptr,ETeleportType::TeleportPhysics);
    if(Sound && T<1.24 && FApp::CanEverRender() && GetNetMode()!=NM_DedicatedServer)
        if(auto* Mix=GetWorld()->GetSubsystem<UNightSound>())Mix->At(nullptr,TEXT("Land"),GetActorLocation(),.68f,.78f);
}

#if !UE_BUILD_SHIPPING
bool ANightChest::CheckDescent()
{
    // The whole demolition suite runs on a single engine tick. Drive the
    // production clock explicitly and inspect collision as well as art.
    if(!Falling)return true;
    bool Good=true;
    const FVector Base=Descent.From,Goal=Descent.To;
    double Z=Base.Z;
    for(int Sample=0;Sample<=24;++Sample)
    {
        const double T=Sample/24.;
        UpdateFall(Descent.Start+float(Descent.Duration*T)+(Sample==24?.001f:0.f),false);
        const FVector At=FootPosition();
        const double Height=FMath::Lerp(Base.Z,Goal.Z,T*T);
        Good&=(Falling==(Sample<24)) && At.Z<=Z+.1 && FMath::Abs(At.Z-Height)<.2 &&
            (At+FVector(0,0,Closed()?34.:19.)).Equals(Case->GetComponentLocation(),.1);
        Z=At.Z;
    }
    return Good && FootPosition().Equals(GetActorLocation(),.1);
}
#endif

void ANightChest::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if(Falling)UpdateFall(NightRules::Now(GetWorld()),true);
    if(!FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)
    {
        if(!Falling)SetActorTickEnabled(false);
        return;
    }
    auto* State=GetWorld()->GetGameState<ANightState>();
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!State || !PC || !State->OnIsland())return;
    auto* Watch=PC->GetViewTarget();
    if(!Watch || FVector::DistSquared(Watch->GetActorLocation(),GetActorLocation())>FMath::Square(18200.))return;
    if(!Display)
    {
        Display=MakeShared<ShoalArt::FChestArt>();
        Display->Begin(Load);
    }
    const float T=NightRules::Now(GetWorld());
    const float Age=Closed()?-1.f:FMath::Max(0.f,T-Opened);
    Display->Pose(Age,T);
    if(Age>2.1f && !Falling)SetActorTickEnabled(false);
}
