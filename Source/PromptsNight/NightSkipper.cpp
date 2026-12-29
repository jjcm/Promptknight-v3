#include "NightPilot.h"

#if !UE_BUILD_SHIPPING
#include "NightFighter.h"
#include "Performer.h"
#include "NightSupply.h"
#include "NightIsland.h"
#include "NightAtlas.h"
#include "NightChest.h"
#include "Engine/World.h"
#include "EngineUtils.h"

// Running straight to the centre can leave the camera parked for minutes.
// Once inside, explore a settlement or make a pass across open ground.
// Aim and fire still require normal line of sight and acquisition range.
FVector FNightOuting::Destination(ANightIsland& Land,const FNightCircle& Circle,FVector Here,float Now)
{
    const FVector Safe(Circle.Next,Here.Z);
    const double Within=Circle.NextRadius*.83;
    const FVector2D At(Here);
    if(Within<1010. || FVector2D::Distance(At,Circle.Next)>Within)
    {
        Walking=false;
        return Safe;
    }
    if(Walking && Circle.Stage==Stage && Now<LeaveAt && FVector::Dist2D(Camp,Here)>226.)
    {
        if(FVector::Dist2D(Here,Progress)>94.)
        {
            Progress=Here;
            LastStep=Now;
        }
        if(Now-LastStep<2.2f)return Camp;
    }
    Walking=true;
    Stage=Circle.Stage;
    Progress=Here;
    LastStep=Now;
    const auto& Sites=NightReach::Lots();
    int Index=INDEX_NONE;
    double Best=DBL_MAX;
    for(int I=0;I<Sites.Num();++I)
    {
        if(Visited.Contains(I))continue;
        const auto& Site=Sites[I];
        const FVector2D P(Site.Origin);
        if(FVector2D::Distance(P,Circle.Next)>Within-Site.Radius)continue;
        const double Range=FVector2D::Distance(P,At);
        if(Range<1320.)continue;
        const double Cost=Range*(Site.Kind<20?.72:1.);
        if(Cost<Best){Index=I;Best=Cost;}
    }
    FVector2D Goal=Circle.Next;
    if(Index!=INDEX_NONE)
    {
        const auto& Site=Sites[Index];
        Visited.Add(Index);
        Goal=FVector2D(Site.Origin)+FVector2D(FMath::Cos(Site.Yaw),FMath::Sin(Site.Yaw))*Site.Radius*.46;
    }
    else
    {
        // In the last circles, change lanes as the playable area moves.
        for(int Trial=0;Trial<6;++Trial)
        {
            const double A=2.39996322973*(++Step);
            Goal=Circle.Next+FVector2D(FMath::Cos(A),FMath::Sin(A))*Within*.68;
            if(FVector2D::Distance(Goal,At)>Within*.55)break;
        }
    }
    const auto CampGate=Land.Footpaths.Destination(Goal);
    Camp=FVector(CampGate,Here.Z);
    LeaveAt=Now+FMath::Clamp(4.f+float(FVector::Dist2D(Camp,Here))/278.f,9.f,132.f);
    UE_LOG(LogTemp,Display,TEXT("Night outing stage %d lot %d visited %d goal %.0f %.0f"),Stage,Index,Visited.Num(),CampGate.X,CampGate.Y);
    return Camp;
}

// This is an ordinary test controller. Choose a door while gliding rather
// than chasing loose guns, which do not exist at the start of a round.
// The chart and the building's own walks supply analog stick directions.
// Every chest and item still goes through the normal interaction button.
bool FNightOuting::Provision(ANightIsland& Land,ANightFighter& Hero,const FNightCircle& Zone,float Now,bool Seek)
{
    const FVector Feet=Hero.GetCharacterMovement()->GetActorFeetLocation();
    const bool Drop=Hero.Gliding;
    if(Now<NextTurn)return Routing;
    NextTurn=Now+.081f;
    Heading=FVector::ZeroVector;
    Pace=0;
    Routing=false;
    if(Now<AtLatch)return Routing=true;
    if(!Inside.Returning() && (!Seek || !Target.IsValid() || !Target->Closed() || Now>=TimeLimit))
    {
        if(Target.IsValid())Passed.Add(Target->Socket);
        Target.Reset();
        if(Inside.Target()!=INDEX_NONE && !Inside.Leave(Land,Feet))Inside.Clear();
    }
    if(Inside.Returning())
    {
        if(Inside.Step(Land,Feet,Heading))
        {
            Pace=Inside.Speed();
            return Routing=true;
        }
        Inside.Clear();
        Trip.Clear();
        NextPick=Now+.2f;
    }
    if(!Seek)return false;
    if(!Target.IsValid() && Now>=NextPick)
    {
        NextPick=Now+1.f;
        double Best=Drop?24000.:17600.;
        const auto& Chart=Land.Architecture;
        for(TActorIterator<ANightChest> It(Hero.GetWorld());It;++It)
        {
            auto* Chest=*It;
            if(!IsValid(Chest) || !Chest->Closed() || Passed.Contains(Chest->Socket) ||
                !Chart.Rooms.IsValidIndex(Chest->Socket))continue;
            const auto& Room=Chart.Rooms[Chest->Socket];
            const double Distance=FVector::Dist2D(Room.Foot,Feet);
            if(Distance>Best+2400. || !Zone.Contains(Room.Foot,520.))continue;
            const FVector Latch=Room.Foot+Room.Facing.GetAxisX()*136.;
            for(int Entrance:Chart.Entrances[Chest->Socket])
            {
                const FVector Door=Chart.Walks[Entrance][0];
                const double Cost=FVector::Dist2D(Door,Feet)+.96*FVector::Dist2D(Door,Latch)+
                    2.1*FMath::Abs(Door.Z-Latch.Z);
                if(Cost>=Best)continue;
                Target=Chest;
                Gate=Door;
                Best=Cost;
            }
        }
        if(Target.IsValid())
        {
            TimeLimit=Now+float(Best/300.)+(Drop?35.f:12.f);
            Trip.Clear();
            UE_LOG(LogTemp,Display,TEXT("Night provisions %.3f room %d gate %.0f %.0f"),Now,Target->Socket,Gate.X,Gate.Y);
        }
    }
    if(!Target.IsValid())return false;
    if(Drop)
    {
        if(FVector::Dist2D(Feet,Gate)>123.)Heading=(Gate-Feet).GetSafeNormal2D();
        Pace=1;
        return Routing=true;
    }
    if(!Hero.GetCharacterMovement()->IsMovingOnGround())return Routing=true;
    if(Inside.Target()!=INDEX_NONE || Inside.Pick(Land,Feet,Target->Socket))
    {
        if(Inside.Step(Land,Feet,Heading))
        {
            Pace=Inside.Speed();
            return Routing=true;
        }
        if(Inside.Arrived() && ANightChest::Nearby(Hero))return Routing=true;
    }
    TimeLimit=Now;
    return false;
}

/** Reproducible input driver for an unscripted round. Runs only in an
 *  explicitly requested test instance. Every action obeys the normal
 *  replicated controls, ammo, cooldowns and pickup checks. */
void ANightPilot::SailTrial(float Dt)
{
    auto* S=StateOfPlay();
    auto* F=Fighter();
    if(!S || !S->Island || !F || !Playing() || F->Gear.Num()!=5)return;
    static const bool Explore=FParse::Param(FCommandLine::Get(),TEXT("NightExplore"));
    static const bool Record=FParse::Param(FCommandLine::Get(),TEXT("NightRoundFilm")) ||
        FParse::Param(FCommandLine::Get(),TEXT("NightJourney"));
    const auto Circle=S->Circle();
    const FVector Here=F->GetActorLocation();
    const bool InDanger=!Circle.Contains(Here,707);
    const bool Drop=F->Gliding;
    const bool Battle=F->Armed();
    const float Now=Time();
    if(Record && FMath::FloorToInt(TestClock*4.f)!=Outing.LastSample)
    {
        Outing.LastSample=FMath::FloorToInt(TestClock*4.f);
        UE_LOG(LogTemp,Display,TEXT("Night journey %.5f %.0f %.0f %.0f %d %d %d %d %d %d %d %d %d %.0f %.0f %.0f %.0f %.0f %.0f"),
            TestClock,Here.X,Here.Y,Here.Z,F->Health,F->Shield,S->Alive,F->Takedowns,int(Drop),F->Gun,
            F->Gear.IsValidIndex(F->Gun)?F->Gear[F->Gun].Loaded:0,int(F->UsingTool()),Circle.Stage,
            Circle.Center.X,Circle.Center.Y,Circle.Radius,Circle.Next.X,Circle.Next.Y,Circle.NextRadius);
    }
    auto Clear=[&](FVector Spot)
    {
        const FCollisionQueryParams Test(SCENE_QUERY_STAT(Skipper),false,F);
        return !GetWorld()->LineTraceTestByChannel(F->AimOrigin(),Spot,ECC_Visibility,Test);
    };
    const bool Equipped=F->Gear.IsValidIndex(F->Gun) && F->Gear[F->Gun].Equipped;
    SelectIn-=Dt;
    if(SelectIn<=0)
    {
        SelectIn=.104f;
        if(Battle && Equipped)
        {
            double Score=9160.;
            ANightFighter* Choice=nullptr;
            for(TActorIterator<ANightFighter> It(GetWorld());It;++It)
            {
                auto* Rival=*It;
                if(!IsValid(Rival) || Rival==F || !Rival->Armed() || !Rival->Body->Rig)continue;
                double Distance=FVector::Dist(Here,Rival->GetActorLocation());
                double Value=Distance*(Rival==TestTarget.Get()?.69:1.);
                if(Value>Score || !Clear(Rival->Body->CenterMass()))continue;
                Score=Value;
                Choice=Rival;
            }
            TestTarget=Choice;
        }
        // A visible item can be behind a railing or on another floor.
        // Avoid spending the rest of a real-time profile at one pickup.
        if(Explore && Battle && !Drop && !TestTarget.IsValid() && !InDanger &&
           TestCache.IsValid() && F->HealAt<0 && F->ReloadAt<0)
        {
            if(Outing.PickupSince<0.f || FVector::DistSquared(Here,Outing.PickupStart)>FMath::Square(110.))
            {
                Outing.PickupStart=Here;
                Outing.PickupSince=Now;
            }
            else if(Now-Outing.PickupSince>2.6f)
            {
                Outing.Skipped.Add(TestCache);
                Outing.PickupSince=-1.f;
                Outing.Trip.Clear();
                UE_LOG(LogTemp,Display,TEXT("Night outing passed pickup after stall at %.0f %.0f"),Here.X,Here.Y);
            }
        }
        else Outing.PickupSince=-1.f;
        TestCache.Reset();
        double Score=Drop?3850.:2110.;
        if(!InDanger && !TestTarget.IsValid())
            for(TActorIterator<ANightSupply> It(GetWorld());It;++It)
            {
                ANightSupply* Item=*It;
                if(!IsValid(Item) || (Explore && Outing.Skipped.Contains(Item)))continue;
                const int K=Item->Kind;
                if(!Drop && !F->CanTake(*Item))continue;
                if(Drop && (K==0 || K>4))continue;
                if(K<5 && F->Gear[K].Equipped && F->Gear[K].Spare>20)continue;
                if(K==NightRules::Ammo || (K==NightRules::Tonic && F->Tonics>0))continue;
                FVector U=Item->GetActorLocation();
                double Distance=FVector::Dist2D(Here,U);
                const double Value=Distance*(K==2?.45:K==1?.69:K==6?.59:1.);
                if(Value>Score || Distance>(Drop?4410.:2440.) || !Clear(U+FVector(0,0,39)))continue;
                TestCache=Item;
                Score=Value;
            }
        if(!Drop)
        {
            auto* Chest=(Explore || !Equipped) && Battle?ANightChest::Nearby(*F):nullptr;
            if(Chest)
            {
                ServerAction(NightKeys::Take,0);
                if(!Chest->Closed())
                {
                    if(Record && !Outing.FirstOpened)
                    {
                        UE_LOG(LogTemp,Display,TEXT("Night marker %.5f FirstChest"),TestClock);
                        Outing.FirstOpened=true;
                    }
                    Outing.AtLatch=Now+1.16f;
                    UE_LOG(LogTemp,Display,TEXT("Night provisioned %.3f room %d"),Now,Chest->Socket);
                }
            }
            else if(auto* Item=F->ClosestSupply())
            {
                int K=Item->Kind;
                if(K>=5 || !F->Gear[K].Equipped || F->Gear[K].Spare<20)ServerAction(NightKeys::Take,0);
            }
            if(!TestTarget.IsValid() && !InDanger && F->HealAt<0 && Battle)
            {
                if(F->Health<72 && F->Tonics>0)ServerAction(NightKeys::Restore,0);
                else if(F->Gear[F->Gun].Loaded<F->WeaponStats().Magazine*.55f)ServerAction(NightKeys::Reload,0);
            }
            if(TestTarget.IsValid() && F->SwapAt<0 && F->HealAt<0)
            {
                double D=FVector::Dist(Here,TestTarget->GetActorLocation());
                int Best=F->Gun,BestValue=0;
                for(auto& G:F->Gear)if(G.Equipped && G.Loaded+G.Spare>0)
                {
                    int Utility=G.Type==2?89:G.Type==1?(D<3100?86:66):G.Type==4?(D>4200?99:41):
                             G.Type==3?(D<950?97:29):50;
                    if(G.Loaded==0 && G.Type!=F->Gun)Utility-=32;
                    if(Utility>BestValue){BestValue=Utility;Best=G.Type;}
                }
                if(Best!=F->Gun)SetGun(Best);
            }
        }
    }
    HeldKeys.Reset();
    const bool Alert=Battle && TestTarget.IsValid() && TestTarget->Armed();
    const FVector Safe(Circle.Next,Here.Z);
    const bool Follow=TestCache.IsValid() && !InDanger && !Alert;
    FVector Goal=Follow?TestCache->GetActorLocation():Safe;
    const bool Fetch=!Alert && !InDanger && Outing.Provision(*S->Island,*F,Circle,Now,!Equipped);
    if(Explore && Battle && !Drop && !Follow && !Alert && !InDanger && !Fetch)
        Goal=Outing.Destination(*S->Island,Circle,Here,Now);
    FVector Travel=(Goal-Here).GetSafeNormal2D();
    double Reach=FVector::Dist2D(Here,Goal);
    const int Side=FMath::Sin(Now*2.68)>0?1:-1;
    if(Fetch)
    {
        Travel=Outing.Heading;
        Reach=Travel.IsNearlyZero()?0.:400.;
    }
    else if(Alert && !InDanger)
    {
        FVector To=(TestTarget->GetActorLocation()-Here).GetSafeNormal2D();
        Travel=FVector(-To.Y,To.X,0)*Side;
        Reach=400.;
        Outing.Trip.Clear();
        if(!Drop)Travel=S->Island->Steering(Here-FVector(0,0,87),Travel,Side);
    }
    else if(!Drop)Travel=S->Island->Footpaths.Course(Outing.Trip,Here,Goal);
    else Outing.Trip.Clear();
    FRotator Aim=FVector(Travel.X,Travel.Y,0).Rotation();
    if(Travel.IsNearlyZero() || Reach<=(Drop?147.:Follow?56.:133.))Aim.Yaw=GetControlRotation().Yaw;
    Aim.Pitch=Drop?-28:-6;
    if(Alert)
    {
        const FVector Spot=TestTarget->Body->CenterMass();
        Aim=(Spot-F->AimOrigin()).Rotation();
        for(int I=0;I<3;++I)Aim=(Spot-F->CameraPoint(Aim,F->LocalZoom)).Rotation();
        HeldKeys.Add(EKeys::RightMouseButton);
    }
    FRotator Look=FMath::RInterpTo(GetControlRotation(),Aim,Dt,Alert?24.f:10.f);
    SetControlRotation(Look);
    if(Fetch)
    {
        if(!Travel.IsNearlyZero())
        {
            F->AddMovementInput(Travel,Outing.Pace);
            if(!Drop && Outing.Pace>.99f)HeldKeys.Add(EKeys::LeftShift);
        }
    }
    else if(!Travel.IsNearlyZero() && Reach>(Drop?147.:Follow?56.:133.))
    {
        FVector Local=FRotator(0,Look.Yaw,0).UnrotateVector(Travel);
        if(FMath::Abs(Local.X)>.38)HeldKeys.Add(Local.X>0?EKeys::W:EKeys::S);
        if(FMath::Abs(Local.Y)>.38)HeldKeys.Add(Local.Y>0?EKeys::D:EKeys::A);
        if(!Alert && !Drop)HeldKeys.Add(EKeys::LeftShift);

    }
    if(F->GetCharacterMovement()->IsFalling())F->StopJumping();
    if(!Fetch && Explore && Battle && !Drop && !Alert && !InDanger && Now>=Outing.NextSwing &&
       F->HealAt<0 && F->ReloadAt<0 && F->SwingPhase()<0.f)
    {
        Outing.NextSwing=Now+.113f;
        if(F->ToolTarget()!=INDEX_NONE)
        {
            ServerAction(NightKeys::Swing,0);
            Outing.NextSwing=Now+FNightSwing::Seconds;
        }
    }
    if(Alert && F->ReadyToFire() && Now-LastTrigger>.057f && (Aim.Vector()|Look.Vector())>.9996)
    {
        LastTrigger=Now;
        ServerAttack(true);
        ServerAttack(false);
    }
}
#endif
