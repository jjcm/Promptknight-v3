#include "NightMode.h"
#include "NightFighter.h"
#include "NightSupply.h"
#include "NightOrchard.h"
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
        int First=0,Tonics=0,Shells=0;
        TArray<FNightSlot> Before;
        TArray<int> Fruit;

        FDropAudit(const ANightMode& Host,const ANightFighter& Fighter)
            : First(Host.Items.Num()),Tonics(Fighter.Tonics),Shells(Fighter.Shells),Before(Fighter.Gear)
        {
            Before.Append(Fighter.OtherModels);
            for(int32 Token:Fighter.FruitBag)Fruit.Add(FNightFruit::FromToken(Token).Kind());
        }

        void Inspect(const ANightMode& Host,const ANightFighter& Fighter) const
        {
            int Weapons=0,Piles=0,Rounds=0,Medicine=0,Shields=0;
            bool Valid=!Fighter.Tonics && !Fighter.Shells && Fighter.FruitBag.IsEmpty() && Fighter.OtherModels.IsEmpty();
            auto Remaining=Fruit;
            for(const FNightSlot& Slot:Fighter.Gear)Valid&=!Slot.Equipped;
            for(int I=First;I<Host.Items.Num();++I)
            {
                auto* Item=Host.Items[I].Get();
                if(!IsValid(Item) || !Item->InFlight()){Valid=false;continue;}
                UE_LOG(LogTemp,Display,TEXT("Drop payload %d %s %d %d %d %d %d"),Fighter.Place,*Item->GetName(),
                       Item->Kind,int(Item->Cargo.Tier),int(Item->Cargo.Loaded),int(Item->Cargo.Reserve),int(Item->Cargo.AmmoFor));
                if(Item->Kind==NightRules::Tonic){++Medicine;continue;}
                if(Item->Kind==NightRules::Armor){++Shields;continue;}
                if(FNightFruit::IsFruit(Item->Kind))
                {
                    Valid&=Remaining.RemoveSingle(Item->Kind)==1;
                    continue;
                }
                if(Item->Kind==NightRules::Ammo)
                {
                    const int Family=Item->Cargo.AmmoFor;
                    Valid&=Fighter.Gear.IsValidIndex(Family) && Item->Cargo.Reserve>0 &&
                           Before[Family].Spare==Item->Cargo.Reserve && !Item->Cargo.Recovered();
                    Rounds+=Item->Cargo.Reserve;
                    ++Piles;
                    continue;
                }
                if(!Fighter.Gear.IsValidIndex(Item->Kind)){Valid=false;continue;}
                const auto* Found=Before.FindByPredicate([&](const FNightSlot& W)
                    {return W.Type==Item->Kind && W.Matches(Item->Cargo.Variant);});
                if(!Found){Valid=false;continue;}
                const auto& Source=*Found;
                const auto& After=Fighter.Gear[Item->Kind];
                Valid&=Source.Equipped && Source.Loaded==Item->Cargo.Loaded && !Item->Cargo.Reserve &&
                       Source.Variant==Item->Cargo.Variant &&
                       Source.Tier==Item->Cargo.Tier && !After.Loaded && !After.Spare && !After.Tier;
                Rounds+=Item->Cargo.Rounds();
                ++Weapons;
            }
            int Expected=0;
            for(const FNightSlot& Slot:Before)if(Slot.Equipped)
            {
                ++Expected;
                int Copies=0,Stacks=0;
                for(int I=First;I<Host.Items.Num();++I)if(IsValid(Host.Items[I]))
                {
                    Copies+=Host.Items[I]->Kind==Slot.Type && Host.Items[I]->Cargo.Variant==Slot.Variant;
                    Stacks+=Host.Items[I]->Kind==NightRules::Ammo && Host.Items[I]->Cargo.AmmoFor==Slot.Type;
                }
                Valid&=Copies==1 && Stacks==int(Before[Slot.Type].Spare>0);
            }
            if(!Valid || !Remaining.IsEmpty() || Medicine!=Tonics || Shields!=Shells || Weapons!=Expected)
            {
                UE_LOG(LogTemp,Error,TEXT("Drop discrepancy at place %d, guns %d/%d, medicine %d/%d"),
                       Fighter.Place,Weapons,Expected,Medicine,Tonics);
                FPlatformMisc::RequestExitWithStatus(false,29);
                return;
            }
            UE_LOG(LogTemp,Display,TEXT("Drop checked %d %d %d %d %d %d %d"),Fighter.Place,Weapons,Medicine,Rounds,Piles,Fruit.Num(),Shields);
        }
    };
}
#endif

// Reserve the destination once, before the toss replicates. Previously
// settled items never slide away from the crosshair during an E hold.
FVector ANightMode::SpreadLoot(FVector Floor,FVector Hand,const FCollisionQueryParams& Query) const
{
    constexpr double Spacing=110.;
    TArray<FVector,TInlineAllocator<12>> Nearby;
    for(const auto& Other:Items)
        if(IsValid(Other) && FVector::DistSquared(Other->GetActorLocation(),Floor)<FMath::Square(360.))
            Nearby.Add(Other->GetActorLocation());
    if(Nearby.IsEmpty())return Floor;
    auto Gap=[&](FVector At)
    {
        double Nearest=Spacing;
        for(const auto& Other:Nearby)
            Nearest=FMath::Min(Nearest,FVector::Dist(Other,At+FVector(0,0,3)));
        return Nearest;
    };
    FVector Best=Floor;
    double Score=Gap(Floor);
    if(Score>=Spacing)return Floor;
    const FVector Up=FVector::UpVector;
    const FVector Across=(Up^(Floor-Hand)).GetSafeNormal(SMALL_NUMBER,FVector::RightVector);
    const FCollisionObjectQueryParams Ground(ECC_WorldStatic);
    // Fan successive hand drops around the player. Rotating the
    // landing point keeps each model at a comfortable aiming distance.
    const double Lead=FVector::Dist2D(Hand,Floor);
    auto Try=[&](FVector Spot,double Cost)
    {
        FHitResult Below;
        if(!GetWorld()->LineTraceSingleByObjectType(Below,Spot+Up*59.,Spot-Up*62.,Ground,Query) ||
            !Below.IsValidBlockingHit() || Below.ImpactNormal.Z<.60)return false;
        const FVector At=Below.ImpactPoint,Hover=At+Up*53.;
        const double Value=Gap(At)-Cost;
        if(Value<=Score || FVector::DistSquared(Hand,Hover)>FMath::Square(NightRules::CollectRadius-9.) ||
            GetWorld()->SweepTestByChannel(Hand,Hover,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(18.f),Query) ||
            GetWorld()->LineTraceTestByChannel(Floor+Up*53.,Hover,ECC_Visibility,Query))return false;
        Score=Value;
        Best=At;
        return Value+Cost>=Spacing-.2;
    };
    if(Lead>=145.)
    {
        const double Step=FMath::RadiansToDegrees(2.*FMath::Asin((Spacing+2.)/(2.*Lead)));
        for(int I:{1,-1,2,-2})
            if(Try(Hand+(Floor-Hand).RotateAngleAxis(I*Step,Up),3.*FMath::Abs(I)))return Best;
    }
    // In a tight space, try the sides of the original landing point
    // and a shorter hop along the wall before accepting a small gap.
    for(double Radius:{Spacing,161.,72.})
    for(int I=0;I<12;++I)
    {
        const FVector Spot=Floor+Across.RotateAngleAxis(180.*(I%2)+30.*(I/2),Up)*Radius;
        if(Try(Spot,.08*Radius))return Best;
    }
    return Best;
}

// Death happens on the authority. Each actor owns its actual weapon and
// rounds. Reserve landing sites first so another death in the same frame
// can see them even while the art is in flight.
void ANightMode::Scatter(ANightFighter& Player)
{
    // A departing player can still settle their score as a world closes.
    // There is no remaining match to receive pickups during teardown.
    if(!HasAuthority() || Player.Place<2 || !Match || Match->Practice || GetWorld()->bIsTearingDown)return;
    // Keep each magazine in its gun. Loose reserves sit beside it, so a
    // teammate can take ammo independently without swapping or upgrading.
    struct FParcel { int Kind; FNightSlot Payload; int32 Token=0; };
    TArray<FParcel,TInlineAllocator<16>> Drop;
    for(const FNightSlot& Slot:Player.Gear)
    {
        if(!Player.Gear.IsValidIndex(Slot.Type))continue;
        if(!Slot.Equipped)
        {
            if(Slot.Spare>0)Drop.Add({NightRules::Ammo,Slot});
            continue;
        }
        Drop.Add({Slot.Type,Slot});
        Drop.Last().Payload.Spare=0;
        if(Slot.Spare>0)Drop.Add({NightRules::Ammo,Slot});
    }
    for(const auto& W:Player.OtherModels)Drop.Add({W.Type,W});
    for(int I=0;I<Player.Tonics;++I)Drop.Add({NightRules::Tonic,{}});
    for(int I=0;I<Player.Shells;++I)Drop.Add({NightRules::Armor,{}});
    for(int32 Token:Player.FruitBag)Drop.Add({FNightFruit::FromToken(Token).Kind(),{},Token});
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
    ANightSupply* PairedGun=nullptr;
    for(int J=0;J<Count;++J)
    {
        const int Kind=Drop[J].Kind;
        if(Kind==NightRules::Ammo && Drop[J].Payload.Equipped && !PairedGun)continue;
        const bool Gun=Player.Gear.IsValidIndex(Kind);
        const double Bearing=Offset+UE_DOUBLE_TWO_PI*J/Count;
        FVector Spot=Foot;
        double Best=-1.;
        // Prefer separated plinths in a ring. In a tight room take any
        // clear spot with line of sight rather than moving through a wall.
        const double Radius=Count<=2?78.:Count<=5?100.:Count<=8?134.:174.;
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
            double Gap=116.;
            for(const FVector& Other:Occupied)Gap=FMath::Min(Gap,FVector::Distance(Anchor,Other));
            double Score=Gap+4.*FMath::Cos(A-Bearing)-.024*FMath::Abs(R-Radius);
            if(Hit.ImpactNormal.Z<.67)Score-=12.;
            if(Score>Best){Best=Score;Spot=Anchor;}
            if(Score>=109.)break;
        }
        const auto* Cargo=Gun || Kind==NightRules::Ammo?&Drop[J].Payload:nullptr;
        if(Gun)PairedGun=nullptr;
        if(ANightSupply* Loot=Supply(Spot,Kind,Cargo))
        {
            Loot->TossFrom(Start,float(Lift*(.86+.14*FMath::Cos(Bearing*2.))));
            Occupied.Add(Spot);
            if(Gun)
            {
                PairedGun=Loot;
                if(const int Extra=Player.OtherModels.IndexOfByPredicate([&](const FNightSlot& W)
                    {return W.Type==Kind && W.Variant==Cargo->Variant;});Extra!=INDEX_NONE)
                {
                    Player.OtherModels.RemoveAtSwap(Extra);
                    continue;
                }
                auto& Slot=Player.Gear[Kind];
                Slot.Equipped=false;
                Slot.Loaded=Slot.Spare=Slot.Tier=Slot.Variant=0;
            }
            else if(Kind==NightRules::Ammo)Player.Gear[Cargo->Type].Spare=0;
            else if(Kind==NightRules::Tonic){--Player.Tonics;Player.SyncStacks();}
            else if(Kind==NightRules::Armor){--Player.Shells;Player.SyncStacks();}
            else if(FNightFruit::IsFruit(Kind)){Player.FruitBag.RemoveSingle(Drop[J].Token);Player.SyncStacks();}
        }
        else if(Kind==NightRules::Ammo && Cargo->Equipped && PairedGun)
        {
            // If the second spawn fails, the rounds must still exist once.
            PairedGun->Cargo.Reserve=Cargo->Spare;
            PairedGun->ForceNetUpdate();
        }
    }
#if !UE_BUILD_SHIPPING
    if(Audit)Audit->Inspect(*this,Player);
#endif
    Player.ForceNetUpdate();
}
