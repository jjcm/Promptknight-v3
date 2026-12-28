#include "NightFighter.h"
#include "Performer.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightAtlas.h"
#include "NightRules.h"
#include "NightSupply.h"
#include "NightChest.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "UObject/ObjectKey.h"

namespace NightBots
{
    // Close enough to call an errand done.
    constexpr double Arrival=280.;

    // Make the choice once per low-health spell. Rolling on every hit or
    // planning tick would make almost every wounded bot eventually run.
    struct FRecovery
    {
        static constexpr int Low=40;
        bool Rolled=false;
        float Until=-1.f,Replan=-1.f,Wait=-1.f,LastHit=-1.f;
        FVector FireFrom=FVector::ZeroVector,Hide=FVector::ZeroVector;
        TWeakObjectPtr<ANightSupply> Medicine;

        bool Decide(int HP,float T,FRandomStream& Dice)
        {
            if(HP>Low){*this=FRecovery();return false;}
            if(!Rolled)
            {
                Rolled=true;
                if(Dice.FRand()<.5f)Until=T+8.5f;
            }
            return T<Until;
        }
    };

    // What a rival keeps in mind from one plan to the next, besides the trip
    // it is on. Only the host has these, and they go when the pawn does.
    struct FNotes
    {
        // Rooms and loot it couldn't get to, and when to think of them again.
        FRecovery Escape;
        TMap<int,float> Shut;
        TMap<FObjectKey,float> Spurned;
        // Lots it has been to or set out for.
        TArray<int> Calls;
        // Where it is bound when nothing better turns up, and for how long.
        // Stage is what the storm was at when it chose, and a refuge is somewhere
        // to run to from it.
        FVector Errand=FVector::ZeroVector;
        float ErrandUntil=0;
        int Stage=0;
        bool Refuge=false;
        // Loot indoors that a trip is for.
        TWeakObjectPtr<ANightSupply> Fetch;
        TWeakObjectPtr<ANightChest> FirstChest;
        FVector ArrivalDoor=FVector::ZeroVector;
        float AtEntrance=-1.f;
        // Where and when it last made headway, and how often it has jumped since.
        FVector Rest=FVector::ZeroVector;
        float RestAt=0;
        int Hops=0;
        // When to look for a door again.
        float DoorsAfter=0;
        // Where to strike whatever is in the way, and how long to take aim.
        FVector Blow=FVector::ZeroVector;
        float AimUntil=0;

        bool Shuns(int Socket,float T) const
        {
            const float* Again=Shut.Find(Socket);
            return Again && T<*Again;
        }
        bool Spurns(const ANightSupply* Item,float T) const
        {
            const float* Again=Spurned.Find(FObjectKey(Item));
            return Again && T<*Again;
        }
        void Spurn(const ANightSupply* Item,float Until)
        {
            if(Item)Spurned.Add(FObjectKey(Item),Until);
        }
        void Mark(FVector Spot,float T)
        {
            Rest=Spot;
            RestAt=T;
            Hops=0;
        }
        void Head(FVector Spot,FVector Here,float T,int Storm,bool Safe)
        {
            Errand=Spot;
            ErrandUntil=T+10.f+float(FVector::Dist2D(Spot,Here)/(NightRules::RunSpeed*.6));
            Stage=Storm;
            Refuge=Safe;
            Mark(Here,T);
        }
    };
    static bool Clear(ANightFighter* Who,FVector Start,FVector End,AActor* Other=nullptr)
    {
        FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(RivalVision),false,Who);
        return !Who->GetWorld()->LineTraceSingleByChannel(Hit,Start,End,ECC_Visibility,Q) ||
               (Other && Hit.GetActor()==Other);
    }
    static FVector MoveTo(FVector Start,FVector Goal)
    {
        return (Goal-Start).GetSafeNormal2D();
    }

    // Seconds to spare at a spot before setting out for the next circle, at a
    // pace that allows for bends and exits. It can be a kilometre away on this
    // island. Inside it there is no hurry.
    static double Leisure(const FNightCircle& Zone,FVector Spot,float Tempo)
    {
        const double Outside=(FVector2D(Spot)-Zone.Next).Size()-Zone.NextRadius;
        if(Outside<=0.)return 3600.;
        return Zone.UntilClosed/FMath::Max(.05f,Tempo)-Outside/(NightRules::DistancePace*.76)-7.;
    }
    // Seconds until the storm can get to a spot. The gap to its edge is a concave
    // function of time, so taking an even pace is on the safe side.
    static double Respite(const FNightCircle& Zone,FVector Spot,float Tempo)
    {
        const double Outside=(FVector2D(Spot)-Zone.Next).Size()-Zone.NextRadius;
        if(Outside<=0.)return 3600.;
        const double Gap=FMath::Max(0.,Zone.Radius-(FVector2D(Spot)-Zone.Center).Size());
        const double Still=Zone.Moving?0.:Zone.Left;
        return (Still+(Zone.UntilClosed-Still)*Gap/(Gap+Outside))/FMath::Max(.05f,Tempo);
    }
    // Whether a visit to a spot leaves time to get away from the storm.
    static bool Timely(const FNightCircle& Zone,FVector Spot,double Seconds,float Tempo)
    {
        return Zone.Contains(Spot,520.f) && FMath::Min(Leisure(Zone,Spot,Tempo),Respite(Zone,Spot,Tempo))>Seconds;
    }
    // Whether a chest could still hold something worth a detour.
    static bool Keen(const ANightFighter& Who)
    {
        int Arms=0;
        for(const FNightSlot& Slot:Who.Gear)
            if(Slot.Equipped && Slot.Type!=NightRules::Pistol && Slot.Loaded+Slot.Spare>0)++Arms;
        return Arms<2 || Who.Shield<80 || Who.Tonics<1;
    }
    // The same range and line of sight that a pickup asks for.
    static bool AtHand(ANightFighter* Who,const ANightSupply* Item)
    {
        const FVector Spot=Item->GetActorLocation()+FVector(0,0,50);
        return FVector::Dist(Who->GetActorLocation(),Spot)<NightRules::CollectRadius-6 && Clear(Who,Who->GetActorLocation(),Spot);
    }
    // Whether the chart leads to within arm's length of a spot.
    static bool Charted(const ANightIsland& Land,FVector Spot)
    {
        const FVector2D Plan(Spot);
        return Spot.Z-ANightIsland::Height(Spot.X,Spot.Y)<70. &&
            FVector2D::DistSquared(Land.Footpaths.Destination(Plan),Plan)<FMath::Square(165.);
    }
    // The room at the end of a walk that comes within reach of some loot.
    static int RoomPast(const FNightArchitecture& Houses,FVector Loot)
    {
        const TArray<FVector>* Way=nullptr;
        double Least=FMath::Square(190.);
        for(const TArray<FVector>& Walk:Houses.Walks)
            for(int I=1;I<Walk.Num();++I)
            {
                const double Gap=FMath::PointDistToSegmentSquared(Loot,Walk[I-1],Walk[I]);
                if(Gap<Least){Least=Gap;Way=&Walk;}
            }
        if(!Way)return INDEX_NONE;
        int Room=INDEX_NONE;
        Least=DBL_MAX;
        for(int I=0;I<Houses.Rooms.Num();++I)
        {
            const FNightChestSocket& Socket=Houses.Rooms[I];
            const double Gap=FVector::DistSquared(Socket.Foot+Socket.Facing.GetAxisX()*136.,Way->Last());
            if(Gap<Least){Least=Gap;Room=I;}
        }
        return Room;
    }
    // Lean on the scenery ahead with a slightly slimmer body, from above a step
    // to the crown. That finds low rails and crates too. Rise lifts it, as a
    // jump would.
    static bool Blocked(const ANightFighter& Who,FVector Way,double Span,double Rise,FHitResult& Contact)
    {
        const FVector From=Who.GetActorLocation()+FVector(0,0,22.+Rise);
        const float Half=Who.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()-22.f;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(RivalLean),false,&Who);
        return Who.GetWorld()->SweepSingleByObjectType(Contact,From,From+Way*Span,FQuat::Identity,
            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeCapsule(30.f,Half),Query);
    }
    // A step in a fight upstairs, where Steering would go by the ground below.
    // Keep off the walls, and don't back over an edge.
    static FVector Footwork(const ANightFighter& Who,FVector Feet,FVector Wish,double Side)
    {
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(RivalFooting),false,&Who);
        for(const double Turn:{0.,45.,-45.,90.,-90.,180.})
        {
            const FVector Way=Wish.RotateAngleAxis(Side*Turn,FVector::UpVector);
            FHitResult Contact;
            if(Blocked(Who,Way,75.,0.,Contact))continue;
            const FVector Spot=Feet+Way*95.;
            if(Who.GetWorld()->LineTraceTestByObjectType(Spot+FVector(0,0,50),Spot-FVector(0,0,70),
                FCollisionObjectQueryParams(ECC_WorldStatic),Query))return Way;
        }
        return FVector::ZeroVector;
    }

    // A refuge from the storm, on the near side of the next circle and well
    // inside it. Rivals come ashore all along it and don't meet in the middle.
    static FVector Landfall(const ANightIsland& Land,const FNightCircle& Zone,FVector Here,FRandomStream& Dice)
    {
        const FVector2D Out=FVector2D(Here)-Zone.Next;
        const double Turn=Dice.FRandRange(-17.f,17.f);
        const double Depth=FMath::Min(Out.Size()*.6,Zone.NextRadius*double(Dice.FRandRange(.5f,.8f)));
        const FVector2D Shore=Land.Footpaths.Destination(Zone.Next+Out.GetSafeNormal().GetRotated(Turn)*Depth);
        if(FVector2D::Distance(Shore,Zone.Next)>=Zone.NextRadius)return FVector(Zone.Next,0);
        return ANightIsland::At(Shore.X,Shore.Y);
    }
    // Anywhere in the next circle.
    static FVector Ramble(const ANightIsland& Land,const FNightCircle& Zone,FRandomStream& Dice)
    {
        const double A=Dice.FRandRange(-PI,PI);
        const double R=FMath::Max(32.f,Zone.NextRadius)*Dice.FRandRange(.07f,.83f);
        return Land.SafeAt(Zone.Next+FVector2D(cos(A),sin(A))*R,57,Dice);
    }
    static double NearestPlayer(FVector Point,TConstArrayView<FVector> Players)
    {
        double Closest=DBL_MAX;
        for(const FVector& Player:Players)
            Closest=FMath::Min(Closest,FVector::DistSquared2D(Point,Player));
        return Closest;
    }
    // A map decision, not a target. Roll two independent headings, find a
    // plausible stop on each, then keep the one nearer any living player.
    // Neither the human nor the discarded stop goes into the bot's memory.
    static FVector NextErrand(FNotes& Notes,const ANightIsland& Land,const FNightCircle& Zone,FVector Here,
                              FVector Ahead,FRandomStream& Dice,TConstArrayView<FVector> Players)
    {
        const auto& Lots=NightReach::Lots();
        const double Within=FMath::Max(0.,Zone.NextRadius*.9-600.);
        const bool Aloft=Here.Z-ANightIsland::Height(Here.X,Here.Y)>1500.;
        const bool Compare=!Players.IsEmpty() && !Aloft;
        struct FStop
        {
            int Lot=INDEX_NONE;
            FVector At=FVector::ZeroVector;
        };
        auto Roll=[&](int Skip)
        {
            FStop Pick;
            FVector2D Bearing(Ahead);
            if(Compare)
            {
                const double A=Dice.FRandRange(-PI,PI);
                Bearing=FVector2D(cos(A),sin(A));
            }
            double Least=DBL_MAX;
            for(int I=0;I<Lots.Num();++I)
            {
                const FVector2D Yard(Lots[I].Origin);
                if(I==Skip || FVector2D::Distance(Yard,Zone.Next)>Within || Notes.Calls.Contains(I))continue;
                const FVector2D Way=Yard-FVector2D(Here);
                const double Range=Way.Size();
                if(!Aloft && Range<Lots[I].Radius+400.)
                {
                    Notes.Calls.Add(I);
                    continue;
                }
                // Prefer nearby towns and halls to lone houses and camps.
                const int Kind=Lots[I].Kind;
                const double Draw=Kind<8?1.:Kind>=20 && Kind<28?1.6:.8;
                const double Align=Way.GetSafeNormal()|Bearing;
                const double Score=Range*Draw*Dice.FRandRange(.7f,1.45f)*(1.15-(Compare?.72:.35)*Align);
                if(Score<Least){Least=Score;Pick.Lot=I;}
            }
            if(Pick.Lot==INDEX_NONE)Pick.At=Ramble(Land,Zone,Dice);
            else
            {
                const auto& Lot=Lots[Pick.Lot];
                const FVector2D Front=FVector2D(Lot.Origin)+FVector2D(cos(Lot.Yaw),sin(Lot.Yaw))*(Lot.Radius*.8);
                const FVector2D Gate=Land.Footpaths.Destination(Front);
                Pick.At=ANightIsland::At(Gate.X,Gate.Y);
            }
            return Pick;
        };
        FStop Choice=Roll(INDEX_NONE);
        if(Compare)
        {
            const FStop Other=Roll(Choice.Lot);
            if(NearestPlayer(Other.At,Players)<NearestPlayer(Choice.At,Players))Choice=Other;
        }
        if(Choice.Lot!=INDEX_NONE)Notes.Calls.Add(Choice.Lot);
        return Choice.At;
    }
    // Evaluate against the last shot/visible enemy, never a live through-
    // wall track. Moving pawns and loot are not reliable cover.
    static bool Sheltered(const ANightFighter& Who,FVector FireFrom,FVector Feet)
    {
        const FCollisionQueryParams Q(SCENE_QUERY_STAT(RivalCover),false,&Who);
        const FCollisionObjectQueryParams Fixed(ECC_WorldStatic);
        for(const double Height:{92.,148.})
            if(!Who.GetWorld()->LineTraceTestByObjectType(FireFrom,Feet+FVector(0,0,Height),Fixed,Q))return false;
        return true;
    }
    static FVector FindCover(ANightFighter& Who,ANightMode& Host,ANightIsland& Land,const FNightCircle& Zone,
                             FRecovery& Escape,FVector Feet)
    {
        const FVector Away=MoveTo(Escape.FireFrom,Feet);
        const float Tempo=Host.Match->Tempo;
        const double Gap=FVector::Dist2D(Feet,Escape.FireFrom);
        Escape.Medicine.Reset();
        // Reachable healing drops are worth a short detour. The regular
        // pickup and use actions still check range, line of sight and stock.
        if(!Who.Tonics)
        {
            double Cost=DBL_MAX;
            for(ANightSupply* Drop:Host.Items)
            {
                if(!IsValid(Drop) || Drop->Kind!=NightRules::Tonic || Drop->InFlight() || !Who.CanTake(*Drop))continue;
                const FVector At=Drop->GetActorLocation();
                const double Length=FVector::Dist2D(Feet,At);
                if(Length>1470. || FMath::Abs(At.Z-Feet.Z)>210. || !Timely(Zone,At,Length/350.+3.,Tempo) ||
                   FVector::Dist2D(Escape.FireFrom,At)<Gap-185. ||
                   !Clear(&Who,Who.AimOrigin(),At+FVector(0,0,50)))continue;
                const double Price=Length+(Sheltered(Who,Escape.FireFrom,At)?0.:720.);
                if(Price<Cost){Cost=Price;Escape.Medicine=Drop;}
            }
            if(auto* Drop=Escape.Medicine.Get())return Drop->GetActorLocation();
        }
        // Sample the island's traversable ground on both sides of the
        // escape route. A real sight break beats open ground at any range.
        const double Side=(Who.GetActorRightVector()|Away)<0.?-1.:1.;
        double Least=DBL_MAX;
        FVector Choice=Feet;
        for(const double Span:{455.,965.,1540.})
        {
            for(const double Turn:{25.,-25.,60.,-60.,96.,-96.,123.,-123.,0.})
            {
                const FVector Travel=Away.RotateAngleAxis(Turn*Side,FVector::UpVector);
                const FVector2D P=Land.Footpaths.Destination(FVector2D(Feet+Travel*Span));
                const FVector Foot=ANightIsland::At(P.X,P.Y);
                const double Distance=FVector::Dist2D(Foot,Feet);
                if(Distance<185. || Distance>1820. || Foot.Z<34. ||
                    FMath::Abs(Foot.Z-Feet.Z)>.68*Distance+55. || !Timely(Zone,Foot,Distance/370.+3.,Tempo))continue;
                const double Gain=FVector::Dist2D(Foot,Escape.FireFrom)-Gap;
                const bool Hidden=Sheltered(Who,Escape.FireFrom,Foot);
                if(!Hidden && Gain<.25*Distance)continue;
                const double Score=Hidden?Distance-.29*Gain:4500.-Gain+FMath::Abs(FMath::Abs(Turn)-42.)*5.;
                if(Score<Least){Least=Score;Choice=Foot;}
            }
            if(Least<2100.)break;
        }
        return Choice;
    }
    static bool Recover(ANightFighter& Who,ANightMode& Host,ANightIsland& Land,const FNightCircle& Zone,
                        FRecovery& Escape,ANightFighter* Seen,float T,bool Balked,FVector& Goal)
    {
        const FVector Feet=Who.GetCharacterMovement()->GetActorFeetLocation();
        ANightFighter* Source=T-Who.HitAt<1.f?Who.Threat.Get():nullptr;
        if(Escape.LastHit!=Who.HitAt || Escape.FireFrom.IsZero())
        {
            const ANightFighter* Enemy=Source?Source:Seen;
            if(!Enemy)return false;
            Escape.FireFrom=Enemy->AimOrigin();
            Escape.LastHit=Who.HitAt;
            Escape.Replan=Escape.Wait=-1.f;
        }
        if(Seen)Escape.FireFrom=Seen->AimOrigin();
        if(auto* Drop=Escape.Medicine.Get();Drop && AtHand(&Who,Drop))
        {
            Who.Pickup(Drop);
            Escape.Medicine.Reset();
            Escape.Replan=-1.f;
        }
        if(!Seen && Sheltered(Who,Escape.FireFrom,Feet))
        {
            if(Escape.Wait<0)Escape.Wait=T;
            if(Who.Tonics>0)
            {
                Goal=Feet;
                if(T-Who.HitAt>.38f)Who.Heal();
                return true;
            }
            // With no Nectar, duck out of the exchange, look for a drop,
            // then return to ordinary chest scavenging.
            if(T-Escape.Wait>1.35f && !Escape.Medicine.IsValid()){Escape.Until=-1.f;return false;}
            if(!Escape.Medicine.IsValid() && Escape.Replan>0){Goal=Feet;return true;}
        }
        else Escape.Wait=-1.f;
        if(T>=Escape.Replan || Balked || FVector::DistSquared2D(Feet,Escape.Hide)<FMath::Square(105.) ||
            !Timely(Zone,Escape.Hide,3.,Host.Match->Tempo))
        {
            Escape.Hide=FindCover(Who,Host,Land,Zone,Escape,Feet);
            Escape.Replan=T+2.85f;
        }
        Goal=Escape.Hide;
        return true;
    }
}

// Only look for a nearby chest. A room's actual floor and built approach
// govern the trip. The agent gets no reach or visibility exceptions.
NightBots::FNotes& ANightFighter::RecallPlans()
{
    if(!BotNotes)BotNotes=MakeShared<NightBots::FNotes>();
    return *BotNotes;
}

void ANightFighter::ChooseRoom(ANightMode& Host,ANightIsland& Land,const FNightCircle& Zone,bool Evacuate)
{
    using namespace NightBots;
    FNotes& Notes=RecallPlans();
    const FVector Feet=GetCharacterMovement()->GetActorFeetLocation();
    const float T=Now();
    if(RoomTrip.Target()!=INDEX_NONE)
    {
        const bool Stocked=Seek.IsValid() && Seek->Closed();
        const bool Fetching=Notes.Fetch.IsValid() && Usable(Notes.Fetch->Kind);
        if(!RoomTrip.Returning() && (Evacuate || T>NextRoom || !(Stocked || Fetching)))
        {
            if(T<TakeUntil && !Evacuate)return;
            // Whatever it leaves behind can wait. Without this, two rooms that
            // are both out of reach would take turns for the whole match.
            if(Stocked)Notes.Shut.Add(Seek->Socket,T+60.f);
            if(Fetching)Notes.Spurn(Notes.Fetch.Get(),T+60.f);
            AvoidRoom=RoomTrip.Target();
            RoomTrip.Leave(Land,Feet);
            Notes.Fetch.Reset();
            Seek.Reset();
            DoorWait=0;
            NextRoom=T+1.4f;
        }
        return;
    }
    // Without a trip, Seek is a chest that it can walk up to outdoors.
    if(Evacuate)Seek.Reset();
    if(Evacuate || Seek.IsValid() || T<NextRoom || Gliding || !GetCharacterMovement()->IsMovingOnGround())return;
    NextRoom=T+Strategy.FRandRange(.58f,1.1f);
    auto Range=[&](FVector Spot){return FVector::Dist2D(Feet,Spot)+FMath::Abs(Spot.Z-Feet.Z)*.71;};
    // Allow for the doors and stairs, there and back.
    auto InTime=[&](FVector Spot)
    {
        return Timely(Zone,Spot,Range(Spot)*2.6/(NightRules::RunSpeed*.76)+6.,Host.Match->Tempo);
    };
    if(const ANightSupply* Loot=Notes.Fetch.Get())
    {
        const FVector Spot=Loot->GetActorLocation();
        const int Room=InTime(Spot)?RoomPast(Land.Architecture,Spot):INDEX_NONE;
        if(Room==INDEX_NONE || !RoomTrip.Pick(Land,Feet,Room))
        {
            Notes.Spurn(Loot,T+60.f);
            Notes.Fetch.Reset();
            return;
        }
        // A chest at the end of the same walk is worth having too.
        for(ANightChest* Item:Host.Chests)
            if(IsValid(Item) && Item->Closed() && Item->Socket==Room)Seek=Item;
    }
    else
    {
        double Least=Gear.IsValidIndex(Gun) && !Gear[Gun].Equipped?5650.:Keen(*this)?3620.:1400.;
        ANightChest* Prize=nullptr;
        for(ANightChest* Item:Host.Chests)
        {
            if(!IsValid(Item) || !Item->Closed() || Item->Socket==AvoidRoom || Notes.Shuns(Item->Socket,T))continue;
            const FVector Location=Item->GetActorLocation();
            const double Distance=Range(Location);
            // Once at the planned door, finish that approach instead of
            // cutting across a wall to the next glider's nearest chest.
            const bool Planned=Notes.FirstChest.Get()==Item && !Gear[Gun].Equipped;
            if((Distance<Least || (Planned && Distance<5650.)) && InTime(Location))
            {
                Least=Distance;
                Prize=Item;
                if(Planned)break;
            }
        }
        if(!Prize)return;
        // No walk leads to a chest that came down with its floor. It may lie
        // where the chart goes, and then it is there for the taking.
        const auto& Houses=Land.Architecture;
        const int Floor=Houses.Rooms.IsValidIndex(Prize->Socket)?Houses.Rooms[Prize->Socket].Floor:INDEX_NONE;
        const bool Fell=Floor!=INDEX_NONE && !Houses.IsLive(Floor);
        if(Fell?!Charted(Land,Prize->GetActorLocation()):!RoomTrip.Pick(Land,Feet,Prize->Socket))
        {
            Notes.Shut.Add(Prize->Socket,T+60.f);
            return;
        }
#if !UE_BUILD_SHIPPING
        if(!Gear[Gun].Equipped && FParse::Param(FCommandLine::Get(),TEXT("NightLandingTrace")))
            UE_LOG(LogTemp,Display,TEXT("Night entry %s %d %.3f"),*User,Prize->Socket,T);
#endif
        Seek=Prize;
        if(Fell)
        {
            GoalAge=0;
            return;
        }
    }
#if !UE_BUILD_SHIPPING
    ++RoomAttempts;
#endif
    NextRoom=T+29.f;
    DoorWait=0.f;
    Trail.Clear();
    DoorHeading=FVector::ZeroVector;
}

void ANightFighter::FollowRoom(ANightIsland& Land,float Dt)
{
    using namespace NightBots;
    DoorWait-=Dt;
    if(DoorWait<=0.f)
    {
        DoorWait=.085f;
        FNotes& Notes=RecallPlans();
        const float T=Now();
        const FVector Feet=GetCharacterMovement()->GetActorFeetLocation();
        const int Room=RoomTrip.Target();
        const bool Inbound=!RoomTrip.Returning();
        if(Seek.IsValid() && Seek->Open(this))TakeUntil=T+.78f;
        if(auto* Loot=Notes.Fetch.Get();Loot && AtHand(this,Loot))Pickup(Loot);
        // Stand beside the latch long enough to collect both drops with the
        // same range and cooldown as a human. If one is out of reach from
        // here, go on up to the chest for it. Don't stop on the way out.
        const bool Taking=Inbound && T<TakeUntil;
        auto* Item=Taking?ClosestSupply(380.f):nullptr;
        const bool Stand=Taking && (!Item || AtHand(this,Item));
        if(Item)Pickup(Item);
        if(Stand)DoorHeading=FVector::ZeroVector;
        else if(!RoomTrip.Step(Land,Feet,DoorHeading) && !Taking)
        {
            if(Inbound)
            {
                // Either it is done here, or there was nothing it could reach.
                if(Room!=INDEX_NONE)Notes.Shut.Add(Room,T+60.f);
                Notes.Spurn(Notes.Fetch.Get(),T+60.f);
            }
            Notes.Fetch.Reset();
            Seek.Reset();
            // Go out by a door. Once outside, the chart can do the rest.
            if(!Inbound || !RoomTrip.Leave(Land,Feet))
            {
                RoomTrip.Clear();
                NextRoom=T+1.f;
                InsideRoute=false;
                PlanIn=0;
            }
        }
    }
    Direction=DoorHeading;
    Effort=RoomTrip.Speed();
    // Every frame, or the next plan would have it sprint into a corner.
    SetControls(false,Effort>.99f && !Direction.IsNearlyZero() && HealAt<0,false,false);
}

void ANightFighter::Investigate(FVector PlaceOfInterest,float Duration,bool Incoming)
{
    if(!HasAuthority() || !Bot || !Standing() || Gliding || !Armed())return;
    const float T=Now();
    if(Incoming && FlinchUntil>T-.35f)return;
    const FVector Here=GetActorLocation();
    const FVector Toward=(PlaceOfInterest-Here).GetSafeNormal2D();
    if(Toward.IsNearlyZero())return;
    if(Incoming)
    {
        // A near miss gives the direction of travel, never the identity,
        // range, height, or current location of a hidden attacker.
        const FVector Bearing=Toward.RotateAngleAxis(Strategy.FRandRange(-15.f,15.f),FVector::UpVector);
        AlertAt=Here+Bearing*Strategy.FRandRange(1670.f,3240.f);
        FlinchUntil=T+Strategy.FRandRange(.38f,.77f);
        StrafeBias=Strategy.FRand()>.5f?1.f:-1.f;
    }
    else
    {
        if(AlertUntil>T || Quarry.IsValid())return;
        AlertAt=PlaceOfInterest-Toward.RotateAngleAxis(Strategy.FRandRange(-62.f,62.f),FVector::UpVector)*Strategy.FRandRange(412.f,915.f);
    }
    AlertAt.Z=ANightIsland::Height(AlertAt.X,AlertAt.Y)+82.;
    AlertUntil=T+Duration;
    PlanIn=0;
}

void ANightFighter::PilotBot(float Dt)
{
    using namespace NightBots;
    auto* Server=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Server || !Server->Match || !Server->Match->Island || !Gear.IsValidIndex(Gun))return;
    auto* Match=Server->Match.Get();
    auto* Island=Match->Island.Get();
    const float T=Now();
    const FVector Here=GetActorLocation();
    FVector Origin=AimOrigin();
    auto* Movement=GetCharacterMovement();
    FNotes& Notes=RecallPlans();
    GoalAge+=Dt;
    StrafeFor-=Dt;
    PlanIn-=Dt;
    if(PlanIn<=0)
    {
        const float Interval=Strategy.FRandRange(.137f,.275f);
        PlanIn=Interval;
        float Moved=FVector::Dist2D(LastSpot,Here);
        if(Direction.SizeSquared2D()>.09 && Moved<11 && !Gliding && !Movement->IsFalling())Stuck+=Interval;
        else Stuck=FMath::Max(0.f,Stuck-Interval*.75f);
        LastSpot=Here;
        // On the way somewhere it has to cover ground. If it can't, or if the
        // chart has brought it as far as it goes, it must think of something
        // else. A house route and a fight keep their own count.
        if(!Travelling || FVector::Dist2D(Here,Notes.Rest)>160.)Notes.Mark(Here,T);
        bool Balked=Wedge==INDEX_NONE && T-Notes.RestAt>(Direction.IsNearlyZero()?1.2f:4.5f);
        const auto Circle=Match->Circle();
        // Leave early enough to run the full route.
        const double Spare=Leisure(Circle,Here,Match->Tempo);
        const bool Danger=Spare<0. || !Circle.Contains(Here,375) || Here.Z<119;
        bool Late=Circle.Stage>=5;
        ANightFighter* Best=nullptr;
        const bool NeedGun=!Gear[Gun].Equipped;
        // Close fights still call for the hammer. Don't chase a gunfight
        // across an open valley before finding the first firearm.
        const bool HeadedIn=NeedGun && Notes.FirstChest.IsValid() && !Late && T-HitAt>3.f;
        double BestValue=NeedGun && !Late?(HeadedIn?252.:535.):Late?7330.:5900.;
        if(Armed())
        {
            for(ANightFighter* Other:Server->Fighters)
            {
                if(Other==this || !IsValid(Other) || !Other->Alive() || Other->Gliding)continue;
                double D=FVector::Dist(Other->GetActorLocation(),Here);
                double Factor=Other==Threat.Get() && T-HitAt<4?.56:(Other==Quarry.Get()?.79:1.);
                double Value=D*Factor;
                if(Value>=BestValue)continue;
                if(D>1350 && Factor>.99 && FVector::DotProduct(GetActorForwardVector(),MoveTo(Here,Other->GetActorLocation()))<-.44)continue;
                if(!Clear(this,Origin,Other->Body->CenterMass(),Other))continue;
                BestValue=Value;
                Best=Other;
            }
        }
        if(Health>FRecovery::Low && Notes.Escape.Rolled)Notes.Escape=FRecovery();
        if(Danger)Notes.Escape.Until=-1.f;
        const bool Retreat=!Danger && Armed() && Health<=FRecovery::Low &&
            (Best || (Threat.IsValid() && T-HitAt<1.f) || Notes.Escape.Rolled) &&
            Notes.Escape.Decide(Health,T,Strategy) && Recover(*this,*Server,*Island,Circle,Notes.Escape,Best,T,Balked,Goal);
        if(Retreat)Best=nullptr;
        if(Best!=Quarry.Get())
        {
            Quarry=Best;
            ReactAt=T+Strategy.FRandRange(.28f,.91f);
            StrafeFor=0;
            Effort=0;
        }
        FVector Wish=FVector::ZeroVector;
        if(Retreat)
        {
            Effort=1.f;
            Wish=MoveTo(Here,Goal);
            Memory=FVector::ZeroVector;
            Holding=false;
            Wedge=INDEX_NONE;
            Scavenge.Reset();
            Notes.Fetch.Reset();
        }
        else if(Best)
        {
            Memory=Best->GetActorLocation();
            const double D=FVector::Dist2D(Here,Memory);
            if(StrafeFor<=0)
            {
                StrafeFor=Strategy.FRandRange(.58f,2.3f);
                StrafeBias=(Strategy.FRand()>.5?1:-1)*Strategy.FRandRange(.37f,1.f);
                Effort=Strategy.FRandRange(.45f,1.f);
                int Wanted=-1;
                int Priority=-10000;
                for(auto& Slot:Gear)
                {
                    if(!Slot.Equipped || Slot.Loaded+Slot.Spare==0)continue;
                    int Score=Slot.Type==NightRules::Rifle?53:
                              Slot.Type==NightRules::Sniper?(D>3160?68:24):
                              Slot.Type==NightRules::Shotgun?(D<1150?67:12):
                              Slot.Type==NightRules::SMG?(D<2250?60:34):29;
                    if(Slot.Type==Gun)Score+=4;
                    if(Score>Priority){Wanted=Slot.Type;Priority=Score;}
                }
                OutOfRounds=Wanted<0;
                if(Wanted>=0 && (Wanted!=Gun || Mallet))Cycle(Wanted);
            }
            FVector Toward=MoveTo(Here,Memory);
            FVector Strafe(-Toward.Y,Toward.X,0);
            const float Ideal=Gun==NightRules::Shotgun?800:Gun==NightRules::Sniper?3810:Gun==NightRules::Rifle?2220:1390;
            float Press=FMath::Clamp(float((D-Ideal)/700.),-.84f,1.f);
            Wish=(Toward*Press+Strafe*StrafeBias).GetSafeNormal2D();
            if(OutOfRounds)
            {
                Wish=D>104.?Toward:FVector::ZeroVector;
                Effort=1;
            }
            GoalAge=0;
            Scavenge.Reset();
            // The chest will still be there when this is over.
            if(RoomTrip.Target()!=INDEX_NONE)NextRoom=FMath::Max(NextRoom,T+12.f);
        }
        else
        {
            // Along a house route it only takes what comes to hand.
            const bool Touring=RoomTrip.Target()!=INDEX_NONE;
            ANightSupply* Pick=nullptr;
            double Most=Gliding?2760.:Touring?double(NightRules::CollectRadius):1890.;
            if(!Danger && !Late)
            {
                for(ANightSupply* Supply:Server->Items)
                {
                    if(!IsValid(Supply) || Supply->InFlight() || !(Gliding?Supply->Kind>=0 && Supply->Kind<5:CanTake(*Supply)))continue;
                    FVector Location=Supply->GetActorLocation();
                    double D=FVector::Dist2D(Location,Here);
                    if(!Gliding && FMath::Abs(Here.Z-Location.Z-85)>274)continue;
                    double Factor=1.;
                    int K=Supply->Kind;
                    if(K<5 && !Gear[K].Equipped)Factor=.68;
                    if(K==NightRules::Armor && Shield<40)Factor=.59;
                    if(K==NightRules::Tonic && Health<=FRecovery::Low && !Tonics)Factor=.32;
                    if(Supply==Scavenge.Get())Factor*=.83;
                    if(D*Factor>=Most)continue;
                    // Never into the surf or the storm. It would only have to
                    // turn back, see the same thing again and start over.
                    if(!Gliding && (Location.Z<34. || Notes.Spurns(Supply,T) ||
                        !Timely(Circle,Location,D/292.+1.,Match->Tempo)))continue;
                    if(!Gliding && !Clear(this,Origin,Location+FVector(0,0,55)))continue;
                    Most=D*Factor;
                    Pick=Supply;
                }
            }
            if(Pick && !Gliding && AtHand(this,Pick))
            {
                Pickup(Pick);
                Pick=nullptr;
            }
            else if(Touring)Pick=nullptr;
            else if(Pick && !Gliding && Pick==Scavenge.Get() && (Balked || GoalAge>12.f))
            {
                // In plain view, but not from anywhere that it can stand.
                Notes.Spurn(Pick,T+45.f);
                Notes.Mark(Here,T);
                Balked=false;
                Pick=nullptr;
            }
            // The clock starts on landing.
            if(Pick && (Gliding || Pick!=Scavenge.Get()))
            {
                GoalAge=0;
                Memory=FVector::ZeroVector;
            }
            Scavenge=Pick;
            if(!Touring)Notes.Fetch.Reset();
            if(!NeedGun || (Notes.FirstChest.IsValid() && (!Notes.FirstChest->Closed() ||
                Notes.Shuns(Notes.FirstChest->Socket,T))))Notes.FirstChest.Reset();
            if(NeedGun && !Pick && !Touring && !Notes.FirstChest.IsValid() && !Late && !Danger)
            {
                // Compare approaches as well as loot. Other gliders give
                // away where they're heading. A less crowded entrance is
                // worth a short detour, but nobody reserves a chest.
                const auto& A=Island->Architecture;
                struct FLanding {FVector Door; int Room,House;};
                TArray<FLanding,TInlineAllocator<NightRules::FieldSize>> Nearby;
                for(const ANightFighter* Peer:Server->Fighters)
                {
                    if(!IsValid(Peer) || Peer==this || !Peer->Alive() || !Peer->BotNotes)continue;
                    const auto& Plan=*Peer->BotNotes;
                    const auto* Intent=Plan.FirstChest.Get();
                    if(!Intent || !Intent->Closed() || !A.Rooms.IsValidIndex(Intent->Socket) ||
                       FVector::DistSquared2D(Plan.ArrivalDoor,Here)>FMath::Square(32100.))continue;
                    Nearby.Add({Plan.ArrivalDoor,Intent->Socket,A.Rooms[Intent->Socket].Building});
                }
                const double Range=Gliding?27600.:14400.;
                double Least=MAX_dbl;
                for(ANightChest* Candidate:Server->Chests)
                {
                    if(!IsValid(Candidate) || !Candidate->Closed() || Notes.Shuns(Candidate->Socket,T) ||
                       !A.Rooms.IsValidIndex(Candidate->Socket))continue;
                    const FVector GoalSpot=Candidate->GetActorLocation();
                    const double D=FVector::Dist2D(GoalSpot,Here);
                    if(D>=Range || D>=Least || !Timely(Circle,GoalSpot,D/(Gliding?1100.:365.)+4.,Match->Tempo))continue;
                    const auto& Spot=A.Rooms[Candidate->Socket];
                    const FVector Latch=Spot.Foot+Spot.Facing.GetAxisX()*136.;
                    for(int Entrance:A.Entrances[Candidate->Socket])
                    {
                        const FVector Door=A.Walks[Entrance][0];
                        double Traffic=0.;
                        for(const auto& Other:Nearby)
                        {
                            const double Near=1.-FMath::SmoothStep(510.,3380.,FVector::Dist2D(Door,Other.Door));
                            const bool Shared=Spot.Building!=INDEX_NONE && Spot.Building==Other.House;
                            Traffic+=Near*7910.+(Shared?2840.:0.)+(Other.Room==Candidate->Socket?9300.:0.);
                        }
                        const double Path=FVector::Dist2D(Door,Latch)+FMath::Abs(Door.Z-Latch.Z)*1.4;
                        const double Cost=D+.61*Path+(Gliding?1.:.63)*Traffic;
                        if(Cost>=Least)continue;
                        Least=Cost;
                        Notes.FirstChest=Candidate;
                        Notes.ArrivalDoor=Door;
                        Notes.AtEntrance=-1.f;
                    }
                }
#if !UE_BUILD_SHIPPING
                if(Gliding && Notes.FirstChest.IsValid() && FParse::Param(FCommandLine::Get(),TEXT("NightLandingTrace")))
                {
                    const int Index=Notes.FirstChest->Socket;
                    UE_LOG(LogTemp,Display,TEXT("Night approach %s %d %d %.0f %.0f %.0f"),*User,Index,
                        A.Rooms[Index].Building,Notes.ArrivalDoor.X,Notes.ArrivalDoor.Y,Least);
                }
#endif
            }
            if(Pick)
            {
                const FVector Loot=Pick->GetActorLocation();
                Goal=Loot;
                // The chart stops at the door. A house route goes on from there.
                if(!Gliding && !Charted(*Island,Loot))Notes.Fetch=Pick;
            }
            else if(NeedGun && Notes.FirstChest.IsValid() && !Touring && !Seek.IsValid())
            {
                Goal=Notes.ArrivalDoor;
                // The first room query runs below on this same planning tick.
                // Its cooldown starts at world time zero. Using it as an arrival
                // timer made every accurate landing discard its intended chest.
                if(Gliding || FVector::DistSquared2D(Goal,Here)>=FMath::Square(150.))Notes.AtEntrance=-1.f;
                else if(Notes.AtEntrance<0.f)Notes.AtEntrance=T;
                if(!Gliding && (Notes.AtEntrance<0.f?Balked:T-Notes.AtEntrance>3.f))
                {
                    Notes.Shut.Add(Notes.FirstChest->Socket,T+24.f);
                    Notes.FirstChest.Reset();
                    Balked=false;
                }
            }
            else if(Seek.IsValid() && !Touring)
            {
                // A chest that came down with its floor.
                Goal=Seek->GetActorLocation();
                if(Seek->Open(this))Seek.Reset();
                else if(!Seek->Closed() || Balked || GoalAge>12.f)
                {
                    Notes.Shut.Add(Seek->Socket,T+60.f);
                    Notes.Mark(Here,T);
                    Balked=false;
                    Seek.Reset();
                }
            }
            else if(!Touring && (!Danger || Gliding))
            {
                // Follow up on a rival that slipped away, but not for long, and
                // not back towards the storm.
                const double Back=FVector::Dist2D(Memory,Here);
                if(!Memory.IsZero() && (Balked || GoalAge>5.9f || Back<Arrival || !Timely(Circle,Memory,Back/292.+1.,Match->Tempo)))
                {
                    Memory=FVector::ZeroVector;
                    Notes.Mark(Here,T);
                    Balked=false;
                }
                // The next circle can leave out what was well inside the last.
                const bool Lost=Notes.Stage!=Circle.Stage &&
                    FVector2D::Distance(FVector2D(Notes.Errand),Circle.Next)>Circle.NextRadius;
                const bool There=!Gliding && FVector::Dist2D(Notes.Errand,Here)<Arrival;
                if(Memory.IsZero() && (Notes.Errand.IsZero() || Balked || Lost || There || T>Notes.ErrandUntil))
                {
                    // See it through, however far it is. A new idea every few
                    // seconds would only have it run in circles.
                    TArray<FVector,TInlineAllocator<NightRules::HumanSlots>> Players;
                    if(!Gliding)for(const ANightFighter* Other:Server->Fighters)
                        if(IsValid(Other) && !Other->Bot && Other->Alive() && !Other->Gliding)
                            Players.Add(Other->GetActorLocation());
                    const FVector Next=NextErrand(Notes,*Island,Circle,Here,GetActorForwardVector(),Strategy,Players);
                    Notes.Head(Next,Here,T,Circle.Stage,false);
                    Balked=false;
                }
                Goal=Memory.IsZero()?Notes.Errand:Memory;
            }
            Wish=MoveTo(Here,Goal);
            Effort=1;
            if(Health<63 && T-HitAt>1.3f && !Danger)Heal();
            if(!Gliding && !Danger && !IsAiming && Gear[Gun].Loaded<WeaponStats().Magazine*.41 && HealAt<0)Reload();
        }
        if(Danger && !Gliding)
        {
            if(Balked || !Notes.Refuge || Notes.Stage!=Circle.Stage || FVector::Dist2D(Notes.Errand,Here)<Arrival)
                Notes.Head(Landfall(*Island,Circle,Here,Strategy),Here,T,Circle.Stage,true);
            Goal=Notes.Errand;
            Effort=1;
        }
        if(!Best && !Retreat && !Danger && !Gliding && T<AlertUntil && !InsideRoute &&
           Circle.Contains(AlertAt,300) && (T<FlinchUntil || !NeedGun))
        {
            Goal=AlertAt;
            Wish=MoveTo(Here,Goal);
            Effort=1;
        }
        bool FocusTarget=Best!=nullptr && !OutOfRounds && !Danger && ReloadAt<0 && BestValue>1200;
        SetControls(FocusTarget,(!Best || Danger) && HealAt<0,false,false);
        // Someone in sight is no reason to stay indoors when the storm comes.
        const bool OnTheMove=!Gliding && (!Best || Danger);
        if(OnTheMove && !Retreat)
        {
            // Stairs and doors take a while. Be out of them in good time.
            const bool Imminent=Danger || Late || FMath::Min(Spare,Respite(Circle,Here,Match->Tempo))<8.;
            // Finish taking loose items in arm's reach before entering a building.
            if(RoomTrip.Target()!=INDEX_NONE || Notes.Fetch.IsValid() || !Scavenge.IsValid() ||
                FVector::Dist2D(Scavenge->GetActorLocation(),Here)>545.)
                ChooseRoom(*Server,*Island,Circle,Imminent);
        }
        InsideRoute=OnTheMove && !Retreat && RoomTrip.Target()!=INDEX_NONE;
        if(InsideRoute)Stuck=0;
        // A broad route can still run into a low sill, trunk or fence, and a
        // fight can end up on the wrong side of a wall. See what is there.
        if(OnTheMove && !Retreat && !InsideRoute && Armed() && Stuck>.56f && Wedge==INDEX_NONE &&
            Movement->IsMovingOnGround() && HealAt<0 && !Direction.IsNearlyZero())
        {
            FHitResult Contact,Over;
            const FVector Ahead=FVector::VectorPlaneProject(Direction,Movement->CurrentFloor.HitResult.ImpactNormal).GetSafeNormal();
            const bool Fresh=T>Notes.DoorsAfter;
            if(Fresh)Notes.DoorsAfter=T+8.f;
            if(Fresh && RoomTrip.Leave(*Island,Movement->GetActorFeetLocation()))
            {
                // It is indoors, off the chart. A door is better than a hole
                // in the wall. Forget any loot that it saw through a window.
                Notes.Spurn(Scavenge.Get(),T+45.f);
                Scavenge.Reset();
                DoorWait=0.f;
                InsideRoute=true;
                Stuck=0.f;
            }
            else if(Blocked(*this,Ahead,60.,0.,Contact) && !Contact.bStartPenetrating)
            {
                const int Panel=Island->Breakable(Contact);
                if(Notes.Hops<2 && !Blocked(*this,Ahead,115.,56.,Over))
                {
                    // Low enough to vault.
                    ++Notes.Hops;
                    Stuck=0.f;
                    Jump();
                }
                else if(Panel!=INDEX_NONE)
                {
                    Wedge=Panel;
                    Notes.Blow=Contact.ImpactPoint-Contact.ImpactNormal*3.;
                    Notes.AimUntil=T+1.1f;
                    BreakUntil=T+3.26f;
                    Stuck=0.f;
                    Trail.Clear();
                }
            }
        }
        if(Stuck>.42f && Movement->IsMovingOnGround())
        {
            Trail.Clear();
            if(Stuck>.8f)Jump();
            StrafeBias=-StrafeBias;
            if(Stuck>1.29f)Stuck=0;
        }
        else if(!Movement->IsMovingOnGround())StopJumping();
        Travelling=OnTheMove && !InsideRoute && (!Retreat || !Wish.IsNearlyZero());
        if(!Travelling)Trail.Clear();
        if(OnTheMove || Gliding || Wish.IsNearlyZero())Direction=Wish;
        else
        {
            const FVector Foot=Movement->GetActorFeetLocation();
            const bool Upstairs=Movement->IsMovingOnGround() && Foot.Z-ANightIsland::Height(Foot.X,Foot.Y)>60.;
            const float Side=StrafeBias<0?-1.f:1.f;
            Direction=Upstairs?Footwork(*this,Foot,Wish,Side):Island->Steering(Foot,Wish,Side);
        }
    }
    if(Wedge!=INDEX_NONE)
    {
        // Turn to face the spot, and keep the heading during the wind-up.
        // A swing must pass the same server aim and panel test as a human's.
        // Re-plan when a teammate or the first impact opens the way. No
        // persistence through a firefight.
        if(Travelling && T<BreakUntil && Armed() && Island->Architecture.IsLive(Wedge))
        {
            BotLook=FMath::RInterpTo(BotLook,(Notes.Blow-Origin).Rotation(),Dt,9.f);
            SetActorRotation(FRotator(0,BotLook.Yaw,0));
            const int Found=ToolTarget();
            // If something else is in front of it, take that instead.
            if(T>Notes.AimUntil)Wedge=Found;
            if(Wedge!=INDEX_NONE)
            {
                Holding=false;
                Direction=FVector::ZeroVector;
                SetControls(false,false,false,false);
                Notes.RestAt+=Dt;
                if(Found==Wedge)
                {
                    Notes.AimUntil=T+.5f;
                    Swing();
                }
                return;
            }
        }
        Wedge=INDEX_NONE;
        Stuck=0.f;
        PlanIn=0.f;
        Trail.Clear();
    }
    if(InsideRoute)FollowRoom(*Island,Dt);
    else if(Travelling)Direction=Island->Footpaths.Course(Trail,Here,Goal);
    if(Gliding)
    {
        // Steering alone takes several seconds to coast to a stop. Brake
        // against the remaining airspeed every frame, even between plans.
        // Look at the landing site rather than back along the braking input.
        const double Power=Movement->AirControl*Movement->GetMaxAcceleration();
        const double Gap=FMath::Max(0.,FVector::Dist2D(Here,Goal)-32.);
        const FVector Target=MoveTo(Here,Goal)*FMath::Min(1520.,FMath::Sqrt(1.55*Power*Gap));
        const FVector Drift(GetVelocity().X,GetVelocity().Y,0.);
        const FVector Brake=Target-Drift;
        if(!Brake.IsNearlyZero(1.f))
            AddMovementInput(Brake.GetSafeNormal(),float(FMath::Min(1.,Brake.Size()/FMath::Max(1.,Power*Dt))),true);
    }
    else if(T<FlinchUntil && !InsideRoute && Notes.Escape.Until<=T &&
            Match->Circle().Contains(Here,470))
    {
        const FVector Toward=(AlertAt-Here).GetSafeNormal2D();
        AddMovementInput(FVector(-Toward.Y,Toward.X,0),StrafeBias,true);
    }
    else if(!Direction.IsNearlyZero())AddMovementInput(Direction,Effort,true);
    const bool Targeting=Quarry.IsValid() && Quarry->Alive();
    FRotator Face=Direction.IsNearlyZero()?BotLook:Direction.Rotation();
    if(!Targeting && T<AlertUntil && !InsideRoute && !Gliding)Face=(AlertAt-Origin).Rotation();
    // Look at the latch while the lid comes up.
    if(InsideRoute && T<TakeUntil && Seek.IsValid())
        Face=(Seek->GetActorLocation()+FVector(0,0,45)-Origin).Rotation();
    if(Targeting)
    {
        // Wait before acquiring a moving target. Aim offset drifts smoothly
        // over a burst so an opponent can evade by changing direction.
        FVector Spot=Quarry->Body->CenterMass();
        double D=FVector::Dist(Here,Spot);
        double Angle=RoamSeed%361;
        float Mild=.78f+(RoamSeed%37)*.021f;
        auto Offset=FVector(sin(T*2.41+Angle),cos(T*3.31+Angle),.68*sin(T*3.7-Angle));
        const auto Path=NightRules::Flight(Gun,Gear.IsValidIndex(Gun)?Gear[Gun].Variant:0);
        const double Travel=FMath::Min(D/Path.Speed,.55);
        const double Anticipation=.68+.19*sin(T*.67+Angle);
        Spot+=Offset*Mild*(D*.025+13.)+Quarry->GetVelocity()*Travel*Anticipation;
        Spot.Z+=.45*Path.Gravity*Travel*Travel;
        Face=(Spot-Origin).Rotation();
    }
    BotLook=FMath::RInterpTo(BotLook,Face,Dt,Targeting?8.5f:5.3f);
    SetActorRotation(FRotator(0,BotLook.Yaw,0));
    bool Line=Targeting && T>ReactAt && FMath::Abs(FMath::FindDeltaAngleDegrees(BotLook.Yaw,Face.Yaw))<11.;
    if(!Line || HealAt>=0 || (Targeting && Effort<.59 && StrafeFor<.36))
    {
        Holding=false;
        return;
    }
    // A cornered rival is still dangerous with an empty loadout.
    if(Targeting && FVector::DistSquared(Origin,Quarry->Body->CenterMass())<FMath::Square(171.) &&
       (OutOfRounds || Gear[Gun].Loaded==0 || (RoamSeed&3)==0))
    {
        Holding=false;
        Swing();
        return;
    }
    if(ReadyToFire())
    {
        Fire();
        // Slower follow-up shots and short breathers between automatic bursts.
        if(!WeaponStats().Repeating)
            NextShot+=Strategy.FRandRange(.076f,.35f);
        else if(Shots%6==0)NextShot+=Strategy.FRandRange(.19f,.52f);
    }
}

#include "NightRivalChecks.inl"
