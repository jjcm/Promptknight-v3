#include "NightHunt.h"
#include "NightFighter.h"

FNightGun ANightFighter::Profile(const FNightSlot& Slot) const
{
    auto G=NightRules::RankedGun(Slot.Type,Slot.Tier,Slot.Variant);
    switch(Slot.Signature)
    {
        case 1:G.Name=TEXT("Longleaf");G.Interval=.56f;G.Damage=56;G.Magazine=7;G.Tip=TEXT("Quick follow-up shots from a seven-round box.");break;
        case 2:G.Name=TEXT("Spur");G.Interval=.048f;G.Damage=12;G.Reload=1.2f;G.Tip=TEXT("High cadence with a fast reload.");break;
        case 3:G.Name=TEXT("Gatehouse");G.Pellets=12;G.Damage=11;G.Interval=1.25f;G.Spread*=.76f;G.Tip=TEXT("Tight twelve-pellet load. Slow action.");break;
        case 4:G.Name=TEXT("Broadside");G.Role=TEXT("Rocket launcher");G.Damage=88;G.Magazine=1;G.Reload=2.4f;G.Spread=.12f;G.Tip=TEXT("One rocket. Blast reaches 4.4 metres.");break;
        case 6:G.Name=TEXT("Sideband");G.Spread*=.64f;G.Reload=1.05f;G.Tip=TEXT("A tight pattern and short reload for tower defense.");break;
        case 7:G.Name=TEXT("Downlink");G.Kick*=.6f;G.Interval=.14f;G.Tip=TEXT("Low recoil for sustained fire across open ground.");break;
        case 5:G.Name=TEXT("Zenith");G.Spread*=.4f;G.Kick*=.5f;G.Interval=.145f;G.Tip=TEXT("Precision rifle with low recoil.");break;
    }
    return G;
}

#include "NightAtlas.h"
#include "NightIsland.h"
#include "NightBounce.h"
#include "NightPilot.h"
#include "NightMode.h"
#include "Performer.h"
#include "Wardrobe.h"
#include "NightSurface.h"
#include "ReefGeometry.h"
#include "Components/BoxComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "NightHunt.inl"
#include "NightGuardianReward.inl"

// Keep the display off the defeated pawn. It is hidden on death, and the
// owning player's pawn can also disappear while they're spectating.
struct FNightPrizeDisplay
{
    TWeakObjectPtr<ANightFighter> Boss;
    TWeakObjectPtr<UProceduralMeshComponent> Foot,Medal,Weapon;
    FVector Grip;

    void Build(ANightIsland& Land,ANightFighter& Guardian)
    {
        Boss=&Guardian;
        const FVector Center=Guardian.GetActorLocation();
        FVector Ground=Center-FVector(0,0,Guardian.GetSimpleCollisionHalfHeight());
        FHitResult Hit;
        if(Land.GetWorld()->LineTraceSingleByChannel(Hit,Center,Center-FVector(0,0,600),
            ECC_WorldStatic,FCollisionQueryParams(SCENE_QUERY_STAT(PrizeFloor),false,&Guardian)))
            Ground=Hit.ImpactPoint;
        Reef::FReefMesh Plinth,Seal;
        NightGuardianReward::Base(Plinth);
        NightGuardianReward::Medal(Seal,Guardian.Guardian);
        Foot=Plinth.Render(Land.GetRootComponent());
        Foot->SetWorldLocation(Ground);
        Medal=Seal.Render(Foot.Get());
        Weapon=Reef::Make<UProceduralMeshComponent>(Foot.Get());
        Weapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const FNightSlot& Item=Guardian.Gear[Guardian.Gun];
        Land.GetWorld()->GetSubsystem<UWardrobe>()->DressProp(Weapon.Get(),Guardian.Gun,Item.Tier,Item.Variant);
        const auto Bounds=Weapon->CalcBounds(FTransform::Identity);
        const double Scale=FMath::Clamp(48./FMath::Max(Bounds.BoxExtent.X,1.),.82,1.72);
        Weapon->SetRelativeScale3D(FVector(Scale));
        Grip=Bounds.Origin*Scale;
    }

    void Show(FVector Eye,float Time)
    {
        const float Yaw=(Eye-Foot->GetComponentLocation()).Rotation().Yaw;
        const double Lift=FMath::Sin(Time*2.8)*3.;
        const FRotator Front(0,Yaw,0);
        Medal->SetRelativeLocationAndRotation(FVector(0,0,66+Lift),Front);
        const FRotator Side(8,Yaw+90,0);
        Weapon->SetRelativeLocationAndRotation(FVector(0,0,124+Lift)-Side.RotateVector(Grip),Side);
    }

    void Clear()
    {
        if(Weapon.IsValid())Weapon->DestroyComponent();
        if(Medal.IsValid())Medal->DestroyComponent();
        if(Foot.IsValid())Foot->DestroyComponent();
    }
};

static void DisplayPrizes(ANightState& State,ANightIsland* Land,APlayerController* PC)
{
    FVector Eye;
    FRotator Look;
    if(PC)PC->GetPlayerViewPoint(Eye,Look);
    auto& Displays=State.PrizeDisplays;
    for(int I=Displays.Num()-1;I>=0;--I)
    {
        auto& Prize=*Displays[I];
        const auto* B=Prize.Boss.Get();
        if(!Land || !PC || !B || !Prize.Foot.IsValid() || !Prize.Weapon.IsValid() || !Prize.Medal.IsValid() ||
           B->Alive() || B->PrizeTaken || !State.Guardians.Contains(B) || Prize.Foot->GetOwner()!=Land ||
           FVector::DistSquared(Eye,B->GetActorLocation())>FMath::Square(11200.))
        {
            Prize.Clear();
            Displays.RemoveAtSwap(I);
        }
    }
    if(!Land || !PC)return;
    for(ANightFighter* B:State.Guardians)
    {
        if(!IsValid(B) || B->Alive() || B->PrizeTaken || B->Guardian<1 || B->Guardian>7 ||
           !B->Gear.IsValidIndex(B->Gun) || FVector::DistSquared(Eye,B->GetActorLocation())>FMath::Square(10000.) ||
           Displays.ContainsByPredicate([B](const auto& Node){return Node->Boss.Get()==B;}))continue;
        auto Item=MakeShared<FNightPrizeDisplay>();
        Item->Build(*Land,*B);
        Displays.Add(Item);
    }
    for(auto& Item:Displays)Item->Show(Eye,State.GetServerWorldTimeSeconds());
}

// This data is per match. Only activated guardians and public chart markers
// cross the network. The next two dish selections stay on the server.
void ANightMode::AdvanceHunts(float Dt)
{
    if(!Match || !Match->Island || Match->Practice || !Match->Island->Ready())return;
#if !UE_BUILD_SHIPPING
    // Legacy fixtures supply their own actors and exercise clocks.
    static const bool Fixture=FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightBossRound"));
    if(Fixture && GetNetMode()==NM_Standalone)return;
#endif
    if(!Encounters)
    {
        if(Match->Phase!=ENightPhase::Drop)return;
        Encounters=MakeShared<FNightHunt>();
        TArray<FVector> Pool;
        for(int I=0;I<8;++I)
        {
            auto At=HuntSite(GetWorld(),I,100+I,true);
            if(At.IsZero()){UE_LOG(LogTemp,Warning,TEXT("Missing relay site %d"),I);return;}
            Pool.Add(At);
        }
        const auto Draw=DrawHunt(Match->Seed,Pool);
        Match->DishSites=Pool;
        for(int I=0;I<5;++I)
        {
            const int Id=I<3?Draw[I]:I+3;
            const auto& Post=HuntPost(Id);
            const int Region=I<3?Post.Region:Draw[I];
            const auto At=I<3?HuntSite(GetWorld(),Region,Id,false):Pool[Region];
            if(At.IsZero())continue;
            auto H=MakeShared<FNightHunt>();
            H->Id=Id;H->Name=Post.Name;H->Charm=Post.Charm;H->Kind=Post.Kind;
            H->Region=NightReach::Region(Region);
            H->Power=Post.Life;
            H->Home=At+FVector(0,0,100);
            Encounters->Sites.Add(H);
        }
        Match->ForceNetUpdate();
    }
    const bool Battle=Match->Phase==ENightPhase::Battle;
    for(auto& Post:Encounters->Sites)
    {
        auto& H=*Post;
        if(!H.Activated)
        {
            if(H.Stealth() && (!Battle || Match->Circle().Stage<=1))continue;
            if(!SpawnGuardian(*this,H))continue;
            auto* B=H.Boss.Get();
            H.Activated=true;
            B->PostHome=H.Home;
            B->PostRegion=NightReach::Climate(FVector2D(H.Home)).Region();
            B->GetCharacterMovement()->StopMovementImmediately();
            B->GetCharacterMovement()->GravityScale=1.31f;
            Match->Guardians.Add(B);
            Match->ForceNetUpdate();
        }
        Descend(H,*this,Dt);
        if(Battle)FieldTrial(H,*this,Dt);
    }
    if(!Battle)return;
    Encounters->Age+=Dt;
    const bool Send=Encounters->Age>=Encounters->Reveal;
    if(Send)
    {
        Encounters->Reveal=Encounters->Age+10;
        Match->RelicSignals.Reset();
    }
    for(ANightFighter* F:Fighters)
    {
        if(!IsValid(F) || !F->Standing() || F->Relic<=0 || F->Relic>=6)continue;
        const auto Here=F->GetActorLocation();
        if(Send)Match->RelicSignals.Add(Here.GridSnap(6000.));
        if(F->Relic!=1)continue;
        if(!F->OwlContacts.IsEmpty() && F->Hunt && Encounters->Age>=F->Hunt->Pulse)F->OwlContacts.Reset();
        if(F->GetVelocity().Size()>4 || FVector::Dist(Here,F->OwlAnchor)>5)
        {
            F->OwlAnchor=Here;
            F->OwlStill=0;
        }
        else F->OwlStill+=Dt;
        if(F->OwlStill<15.f)continue;
        F->OwlStill=0;
        F->OwlContacts.Reset();
        if(!F->Hunt)F->Hunt=MakeShared<FNightHunt>();
        F->Hunt->Pulse=Encounters->Age+3;
        for(ANightFighter* Other:Fighters)
            if(IsValid(Other) && Other->Standing() && !Other->Guardian && !F->SameSide(*Other,*Match) &&
                Other->GetVelocity().Size2D()>40 && FVector::Dist(Here,Other->GetActorLocation())<10000)
                F->OwlContacts.Add(Other->GetActorLocation().GridSnap(100.));
        F->ForceNetUpdate();
    }
}

int ANightFighter::NearbyPrize() const
{
    const auto* State=GetWorld()->GetGameState<ANightState>();
    if(!State || State->Phase!=ENightPhase::Battle || !Standing())return 0;
    for(ANightFighter* B:State->Guardians)
    {
        if(!IsValid(B) || B->Guardian<=0 || B->Alive() || B->PrizeTaken)continue;
        if(FVector::Dist(GetActorLocation(),B->GetActorLocation())<230 &&
            !GetWorld()->LineTraceTestByChannel(AimOrigin(),B->GetActorLocation(),ECC_Visibility,
                FCollisionQueryParams(NAME_None,false,this)))return B->Guardian;
    }
    return 0;
}

bool ANightFighter::ReceivePrize(ANightFighter& Boss)
{
    if(!CanHandleInventory() || Boss.Guardian<=0 || NearbyPrize()!=Boss.Guardian ||
        Boss.PrizeTaken || !Boss.Gear.IsValidIndex(Boss.Gun))return false;
    const int K=Boss.Gun;
    auto& Bag=Gear[K];
    const auto& Reward=Boss.Gear[K];
    auto* MatchSlot=const_cast<FNightSlot*>(FindWeapon(K,Reward.Variant));
    const int Key=MatchSlot?MatchSlot->Key():FreeKey();
    if(Key==INDEX_NONE)
    {
        if(Pilot)Pilot->ClientPickup(TEXT("Free a slot for the signature weapon"),false);
        return false;
    }
    auto& Dest=MatchSlot?*MatchSlot:Bag.Equipped?OtherModels.AddDefaulted_GetRef():Bag;
    const int Reserve=Bag.Spare;
    Dest=Reward;
    Dest.Position=Key;
    Dest.Spare=0;
    const auto Stats=Profile(Dest);
    Dest.Loaded=Stats.Magazine;
    Bag.Spare=Reserve;
    Bag.Spare+=FMath::Min(Stats.Supply,AmmoRoom(K,false));
    Boss.PrizeTaken=true;
    Boss.ForceNetUpdate();
    Relic=Boss.Guardian;
    OwlContacts.Reset();OwlStill=0;
    CycleKey(Key);
    if(Pilot)Pilot->ClientPickup(FString(Stats.Name)+TEXT("  +  ")+HuntPost(Relic).Charm,false);
    ForceNetUpdate();
    return true;
}

void ANightState::ShowHunts(float Dt)
{
    const bool Render=FApp::CanEverRender() && GetNetMode()!=NM_DedicatedServer;
    if(Render && (!PrizeDisplays.IsEmpty() || !Guardians.IsEmpty()))
        DisplayPrizes(*this,Island && Island->Ready() && OnIsland()?Island.Get():nullptr,GetWorld()->GetFirstPlayerController());
    if(!Island || !Island->Ready() || DishSites.IsEmpty())return;
    if(DishIsland.Get()!=Island.Get())
    {
        DishIsland=Island;
        for(int I=0;I<DishSites.Num();++I)RelayDish(*Island,DishSites[I],I%2==0);
    }
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* F=PC?Cast<ANightFighter>(PC->GetPawn()):nullptr;
    if(!F || !PC->IsLocalController())return;
    if(!F->Hunt)F->Hunt=MakeShared<FNightHunt>();
    auto& View=*F->Hunt;
    View.Age+=Dt;
    View.Focus.Reset();
    View.Carrier.Reset();
    double Range=6500.;
    for(ANightFighter* B:Guardians)
    {
        if(!IsValid(B) || B->Guardian<1 || B->Guardian>7 || !B->Gear.IsValidIndex(B->Gun))continue;
        auto* Prior=View.Sites.FindByPredicate([B](const auto& H){return H->Boss.Get()==B;});
        auto Site=Prior?*Prior:MakeShared<FNightHunt>();
        auto& H=*Site;
        if(!Prior)
        {
            View.Sites.Add(Site);
            H.Id=B->Guardian;H.Boss=B;H.Activated=true;
            const auto& Post=HuntPost(H.Id);
            H.Name=Post.Name;H.Charm=Post.Charm;H.Power=Post.Life;
        }
        H.Home=B->PostHome;
        H.Region=NightReach::Region(B->PostRegion);
        H.Prize=B->Profile(B->Gear[B->Gun]).Name;
        H.Drop=B->GetActorLocation();
        H.Claim=B->PrizeTaken?0:-1;
        if(!HasAuthority())
        {
            B->Body->SetRelativeScale3D(FVector(1.25));
            if(B->Arriving && !H.Exhaust.IsValid())TrailJets(H,B);
            if(!B->Arriving && H.Exhaust.IsValid())
            {
                H.Exhaust->DestroyComponent();H.Exhaust.Reset();
                LandingRing(H,B);
            }
            AnimateRing(H,Dt);
        }
        const double D=FVector::Dist2D(F->GetActorLocation(),H.Drop);
        if(!B->PrizeTaken && D<Range){Range=D;View.Focus=Site;}
        if(F->Relic==H.Id)
        {
            View.Carrier=Site;
            H.Echoes=F->OwlContacts;
            H.Pulse=View.Age+1;
            H.Reveal=View.Age+10.-FMath::Fmod(double(GetServerWorldTimeSeconds()-BattleStart),10.);
            H.Still=F->GetVelocity().Size()>4?0:FMath::Fmod(H.Still+Dt,15.f);
        }
    }
    if(!View.Focus)View.Focus=View.Carrier;
}
