#include "NightMode.h"
#include "NightFighter.h"
#include "NightSupply.h"
#include "NightIsland.h"
#include "NightBuggy.h"
#include "Engine/World.h"

#if !UE_BUILD_SHIPPING
namespace
{
    // The full-round test observes ordinary bot eliminations. Match
    // inventory against spawned actors without changing the loot roll.
    struct FDropAudit
    {
        int First=0,Tonics=0;
        TArray<FNightSlot> Before;

        FDropAudit(const ANightMode& Host,const ANightFighter& Fighter)
            : First(Host.Items.Num()),Tonics(Fighter.Tonics),Before(Fighter.Gear) {}

        void Inspect(const ANightMode& Host,const ANightFighter& Fighter) const
        {
            int Weapons=0,Rounds=0,Medicine=0;
            bool Valid=!Fighter.Tonics;
            for(const FNightSlot& Slot:Fighter.Gear)Valid&=!Slot.Equipped;
            for(int I=First;I<Host.Items.Num();++I)
            {
                auto* Item=Host.Items[I].Get();
                if(!IsValid(Item) || !Item->InFlight()){Valid=false;continue;}
                UE_LOG(LogTemp,Display,TEXT("Drop payload %d %s %d %d %d %d"),Fighter.Place,*Item->GetName(),
                       Item->Kind,int(Item->Cargo.Tier),int(Item->Cargo.Loaded),int(Item->Cargo.Reserve));
                if(Item->Kind==NightRules::Tonic){++Medicine;continue;}
                if(!Before.IsValidIndex(Item->Kind)){Valid=false;continue;}
                const auto& Source=Before[Item->Kind];
                const auto& After=Fighter.Gear[Item->Kind];
                Valid&=Source.Equipped && Source.Loaded==Item->Cargo.Loaded && Source.Spare==Item->Cargo.Reserve &&
                       Source.Tier==Item->Cargo.Tier && !After.Loaded && !After.Spare && !After.Tier;
                Rounds+=Item->Cargo.Rounds();
                ++Weapons;
            }
            int Expected=0;
            for(const FNightSlot& Slot:Before)if(Slot.Equipped)
            {
                ++Expected;
                int Copies=0;
                for(int I=First;I<Host.Items.Num();++I)
                    Copies+=IsValid(Host.Items[I]) && Host.Items[I]->Kind==Slot.Type;
                Valid&=Copies==1;
            }
            if(!Valid || Medicine!=Tonics || Weapons!=Expected)
            {
                UE_LOG(LogTemp,Error,TEXT("Drop discrepancy at place %d, guns %d/%d, medicine %d/%d"),
                       Fighter.Place,Weapons,Expected,Medicine,Tonics);
                FPlatformMisc::RequestExitWithStatus(false,29);
                return;
            }
            UE_LOG(LogTemp,Display,TEXT("Drop checked %d %d %d %d"),Fighter.Place,Weapons,Medicine,Rounds);
        }
    };
}
#endif

// Death happens on the authority. Each actor owns its actual weapon and
// rounds. Reserve landing sites first so another death in the same frame
// can see them even while the art is in flight.
void ANightMode::Scatter(ANightFighter& Player)
{
    // A departing player can still settle their score as a world closes.
    // There is no remaining match to receive pickups during teardown.
    if(!HasAuthority() || Player.Place<2 || !Match || Match->Practice || GetWorld()->bIsTearingDown)return;
    TArray<int,TInlineAllocator<8>> Drop;
    for(const FNightSlot& Slot:Player.Gear)
        if(Slot.Equipped && Player.Gear.IsValidIndex(Slot.Type))Drop.Add(Slot.Type);
    for(int I=0;I<Player.Tonics;++I)Drop.Add(NightRules::Tonic);
#if !UE_BUILD_SHIPPING
    TOptional<FDropAudit> Audit;
    if(FParse::Param(FCommandLine::Get(),TEXT("NightAuditLoot")))Audit.Emplace(*this,Player);
    if(Drop.IsEmpty() && Audit)Audit->Inspect(*this,Player);
#endif
    if(Drop.IsEmpty())return;
    UWorld* World=GetWorld();
    const FVector Up=FVector::UpVector;
    const FVector Centre=Player.GetActorLocation();
    FCollisionQueryParams Test(SCENE_QUERY_STAT(NightDrop),false,&Player);
    const FCollisionObjectQueryParams Ground(ECC_WorldStatic);
    auto Support=[&](FVector From,FHitResult& Below)
    {
        return World->LineTraceSingleByObjectType(Below,From,From-Up*52000.,Ground,Test)
            && !Below.bStartPenetrating;
    };
    FHitResult Floor;
    // For an airborne elimination check the *landing* floor. Aim for the
    // roof under the player, never the room below it or a car driving by.
    if(!Support(Centre,Floor) && !Support(Centre+Up*160.,Floor))
    {
        // Rescue a fall out of bounds at the terrain surface.
        const double Z=ANightIsland::Height(Centre.X,Centre.Y);
        Floor.ImpactPoint=FVector(Centre.X,Centre.Y,Z);
    }
    const FVector Foot=Floor.ImpactPoint;
    const FVector Hand=Foot+Up*FMath::Clamp(Centre.Z-Foot.Z,54.,95.);
    FVector Start=Centre-Up*26.;
    if(Start.Z<Foot.Z+9.)Start=Foot+Up*29.;
    // The prop itself floats about half a metre above the plinth.
    FHitResult Roof;
    const double Headroom=World->LineTraceSingleByChannel(Roof,Start+Up*52.,Start+Up*160.,ECC_Visibility,Test)?
        FMath::Max(0.,double(Roof.Distance)-24.):82.;
    const double Lift=FMath::Min(204.,FMath::Sqrt(2.*FMath::Abs(World->GetGravityZ())*Headroom));
    const double Offset=FMath::DegreesToRadians(Player.GetActorRotation().Yaw)+.29;
    const int Count=Drop.Num();
    TArray<FVector,TInlineAllocator<16>> Occupied;
    for(const ANightSupply* Existing:Items)
        if(IsValid(Existing) && FVector::DistSquared(Existing->GetActorLocation(),Foot)<FMath::Square(375.))
            Occupied.Add(Existing->GetActorLocation());
    for(int J=0;J<Count;++J)
    {
        const int Kind=Drop[J];
        const bool Gun=Player.Gear.IsValidIndex(Kind);
        const double Bearing=Offset+UE_DOUBLE_TWO_PI*J/Count;
        FVector Spot=Foot;
        double Best=-1.;
        // Prefer separated plinths in a ring. In a tight room take any
        // clear spot with line of sight rather than moving through a wall.
        const double Radius=Count<=2?78.:Count<=5?100.:134.;
        for(int I=0;I<73;++I)
        {
            const double A=Bearing+I*2.39996323;
            double R=I==72?0.:I==0?Radius:35.+146.*FMath::Sqrt(((I*19)%71)/71.);
            FVector Probe=Foot+FVector(R*FMath::Cos(A),R*FMath::Sin(A),92.+.62*R);
            FHitResult Hit;
            if(!World->LineTraceSingleByObjectType(Hit,Probe,Probe-Up*(208.+1.24*R),Ground,Test) ||
               Hit.bStartPenetrating || Hit.ImpactNormal.Z<.47 || Hit.ImpactPoint.Z<Foot.Z-113.)continue;
            FVector Anchor=Hit.ImpactPoint,Hover=Anchor+Up*53.;
            if(FVector::DistSquared(Hand,Hover)>FMath::Square(NightRules::CollectRadius-10.) ||
               World->OverlapBlockingTestByChannel(Hover,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(23.f),Test) ||
               World->LineTraceTestByChannel(Hand,Hover,ECC_Visibility,Test) ||
               World->LineTraceTestByChannel(Hand,Anchor+Up*12.,ECC_Visibility,Test))continue;
            double Gap=100.;
            for(const FVector& Other:Occupied)Gap=FMath::Min(Gap,FVector::Distance(Anchor,Other));
            double Score=Gap+4.*FMath::Cos(A-Bearing)-.024*FMath::Abs(R-Radius);
            if(Hit.ImpactNormal.Z<.67)Score-=12.;
            if(Score>Best){Best=Score;Spot=Anchor;}
            if(Score>=89.)break;
        }
        const auto* Cargo=Gun?&Player.Gear[Kind]:nullptr;
        if(ANightSupply* Loot=Supply(Spot,Kind,Cargo))
        {
            Loot->TossFrom(Start,float(Lift*(.86+.14*FMath::Cos(Bearing*2.))));
            Occupied.Add(Spot);
            if(Gun)
            {
                auto& Slot=Player.Gear[Kind];
                Slot.Equipped=false;
                Slot.Loaded=Slot.Spare=Slot.Tier=Slot.Variant=0;
            }
            else --Player.Tonics;
        }
    }
#if !UE_BUILD_SHIPPING
    if(Audit)Audit->Inspect(*this,Player);
#endif
    Player.ForceNetUpdate();
}
