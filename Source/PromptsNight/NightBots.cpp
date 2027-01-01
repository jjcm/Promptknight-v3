#include "NightFighter.h"
#include "NightHunt.h"
#include "NightProfiling.h"
#include "Performer.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightAtlas.h"
#include "NightRules.h"
#include "NightSupply.h"
#include "NightChest.h"
#include "NightBuggy.h"
#include "NightBotProfile.h"
#include "NightBotDrive.h"
#include "NightBotVisits.h"
#include "NightMountainLines.h"
#include "NightWeather.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "UObject/ObjectKey.h"

namespace NightBots
{
#include "NightBotBypass.inl"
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
        ERole Style=ERole::Hunter;
        const FProfile& Profile() const {return Profiles[int(Style)];}
        // Hearing and squad reports store uncertain points. Only an actual
        // line of sight may supply a fighter as a target.
        float ListenAfter=0,HeardAt=-100,HotUntil=0,HoldUntil=0,SurpriseUntil=0,Startled=-100;
        float NextSky=0,Horizon=1,Audibility=1;
        void Weather(const FNightSky& Sky,bool Storm)
        {
            // Use the same cloud front, light level and storm as nearby
            // players. Poor conditions affect acquisition at long range.
            Horizon=FMath::Max(.54f,1.f-.31f*Sky.Mist-.09f*(1.f-Sky.Daylight)-(Storm?.15f:0.f));
            Audibility=FMath::Max(.58f,1.f-.13f*Sky.Cloud()-.11f*Sky.Thunder-(Storm?.18f:0.f));
        }
        float PostedAt=-100,SharedAt=-100;
        FVector Heard=FVector::ZeroVector,Sighting=FVector::ZeroVector;
        TWeakObjectPtr<ANightFighter> Voice;
        float HideUntil=0,CrouchUntil=0,NextSlide=0,ReachUntil=0,NextClimb=0;
        float NextPerch=0,NextJuke=0,PostUntil=0;
        FVector Lookout=FVector::ZeroVector,HideLook=FVector::ZeroVector;
        bool Perching=false,Assisting=false,Posted=false;
        // The same doorway and stair model serves downed bots upstairs.
        TWeakObjectPtr<ANightFighter> Patient;
        FNightHouseRoute RescueRoute;
        float RouteAfter=0;
        float AimBias=1.f,Leading=.78f;
        FRandomStream Temper;
        FBotTrip Trip;
        FVisit Detour;
        FBypass Bypass;
#if !UE_BUILD_SHIPPING
        uint64 Observed=0;
        FVector StillAt=FVector::ZeroVector;
        float StillSince=-1.f,NextReport=0;
#endif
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
        float AimUntil=0,NextGap=0;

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
    static bool Clear(ANightFighter* Who,FVector Start,FVector End,ANightFighter* Other=nullptr)
    {
        FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(RivalVision),false,Who);
        if(Who->Ride)Q.AddIgnoredActor(Who->Ride.Get());
        return !Who->GetWorld()->LineTraceSingleByChannel(Hit,Start,End,ECC_Visibility,Q) ||
               (Other && (Hit.GetActor()==Other || (Other->Ride && Hit.GetActor()==Other->Ride)));
    }
    static float SemiAutoPause(int Kind,int Variant,FRandomStream& Dice)
    {
        // Fire already charged the weapon interval. Shorten only the extra
        // hesitation for Gavel and Horizon, keeping one draw per shot.
        const bool Quick=Variant==1 && (Kind==NightRules::Pistol || Kind==NightRules::Rifle);
        const float Pause=Dice.FRandRange(.076f,.35f);
        return Quick ? Pause*.5f : Pause;
    }
    static FVector LeadVelocity(const ANightFighter& Other)
    {
        // Seated movement is disabled. Approximate the visible car's motion
        // from its heading and speed, leaving slip and sudden turns unpredicted.
        if(IsValid(Other.Ride))return Other.Ride->GetActorForwardVector()*Other.Ride->Speed();
        return Other.GetVelocity();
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

#include "NightBotSenses.inl"
}

// Only look for a nearby chest. A room's actual floor and built approach
// govern the trip. The agent gets no reach or visibility exceptions.
NightBots::FNotes& ANightFighter::RecallPlans()
{
    if(!BotNotes)
    {
        BotNotes=MakeShared<NightBots::FNotes>();
        BotNotes->Style=NightBots::Role(RoamSeed);
        BotNotes->Temper.Initialize(int32(HashCombine(uint32(RoamSeed),0x15bc12dau)));
    }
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
            if(T<FMath::Max(TakeUntil,Notes.HideUntil) && !Evacuate)return;
            Notes.HideUntil=0;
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
        double Least=Gear.IsValidIndex(Gun) && !Gear[Gun].Equipped?5650.:
            Notes.Profile().Scavenge*((Keen(*this) || Notes.Style==ERole::Collector)?3620.:1400.);
        ANightChest* Prize=nullptr;
        for(ANightChest* Item:Host.Chests)
        {
            if(!IsValid(Item) || !Item->Closed() || Item->Socket==AvoidRoom || Notes.Shuns(Item->Socket,T))continue;
            const FVector Location=Item->GetActorLocation();
            const double Distance=Range(Location)*(Item->IsLegendary() && Notes.Style==ERole::Collector?.69:1.);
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
        if(Seek.IsValid() && Seek->Open(this))
        {
            TakeUntil=T+.78f;
            if(Notes.Style==ERole::Rat && Land.Architecture.Rooms.IsValidIndex(Room) &&
               Land.Architecture.Rooms[Room].Building!=INDEX_NONE)
            {
                // Set up an ambush facing the doorway of the room we
                // actually reached. A missing floor or new threat ends it.
                const auto& A=Land.Architecture;
                const auto& Entries=A.Entrances[Room];
                if(!Entries.IsEmpty() && !A.Walks[Entries[0]].IsEmpty())
                {
                    const auto& Walk=A.Walks[Entries[0]];
                    Notes.HideLook=Walk[FMath::Max(Walk.Num()-3,0)]+FVector(0,0,75.);
                    Notes.HideUntil=T+Notes.Temper.FRandRange(4.4f,9.7f);
                }
            }
        }
        if(auto* Loot=Notes.Fetch.Get();Loot && AtHand(this,Loot))Pickup(Loot);
        // Stand beside the latch long enough to collect both drops with the
        // same range and cooldown as a human. If one is out of reach from
        // here, go on up to the chest for it. Don't stop on the way out.
        const bool Taking=Inbound && T<TakeUntil;
        auto* Item=Taking?ClosestSupply(380.f):nullptr;
        const bool Waiting=Inbound && T<Notes.HideUntil && GetCharacterMovement()->IsMovingOnGround() && !Quarry.IsValid();
        const bool Stand=(Taking && (!Item || AtHand(this,Item))) || Waiting;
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
    const bool Wait=RecallPlans().HideUntil>Now() && Direction.IsNearlyZero();
    SetControls(false,!Wait && Effort>.99f && !Direction.IsNearlyZero() && HealAt<0,Wait,Wait);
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
    NIGHT_TIMED_SCOPE(Bot);
    using namespace NightBots;
    if(!Alive() || Raising)return;
    auto* Server=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Server || !Server->Match || !Server->Match->Island || !Gear.IsValidIndex(Gun))return;
    auto* Match=Server->Match.Get();
    auto* Island=Match->Island.Get();
    const float T=Now();
    const FVector Here=GetActorLocation();
    FVector Origin=AimOrigin();
    auto* Movement=GetCharacterMovement();
    FNotes& Notes=RecallPlans();
    const auto Style=Notes.Style;
    const auto& Profile=Notes.Profile();
    auto& Temper=Notes.Temper;
#if !UE_BUILD_SHIPPING
    // One anonymous event per bot and milestone. No polling network clients,
    // collecting usernames or touching any of the simulated random streams.
    static const bool Observe=FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightBotStudy"));
    if(Observe && PlanIn<=Dt && Bot && GetNetMode()==NM_Standalone)
    {
        // A census can show someone stuck at a corner, but cannot tell
        // a blocked path from a deliberate wait. Keep this optional and
        // entirely outside the behaviour and random streams.
        static const bool Inspect=FParse::Param(FCommandLine::Get(),TEXT("NightBotBlock"));
        if(Inspect)
        {
            if(!Notes.Observed)UE_LOG(LogTemp,Display,TEXT("Night rival index %d %d"),
                Server->Fighters.IndexOfByKey(this),RoamSeed);
            if(Notes.StillSince<0.f || FVector::DistSquared2D(Notes.StillAt,Here)>FMath::Square(97.) ||
               FMath::Abs(Here.Z-Notes.StillAt.Z)>155. ||
               Gliding || Downed || Ride || Quarry.IsValid() || T-HitAt<1.f)
            {
                Notes.StillSince=T;
                Notes.StillAt=Here;
            }
            else if(T-Notes.StillSince>1.6f && T>=Notes.NextReport)
            {
                Notes.NextReport=T+2.f;
                FHitResult Contact;
                const auto* Buggy=Notes.Trip.Candidate.Get();
                const FVector Car=Buggy?Buggy->GetActorLocation():FVector::ZeroVector;
                const bool Block=!Direction.IsNearlyZero() && Blocked(*this,Direction,105.,0.,Contact);
                UE_LOG(LogTemp,Display,TEXT("Night rival stop %d %d %.1f %.1f at %.0f %.0f %.0f goal %.0f %.0f %.0f dir %.2f %.2f effort %.2f sprint %d room %d exit %d seek %d indoor %d travel %d item %d car %d visit %d wedge %d guard %d post %d hide %.1f rest %.1f push %.1f obstacle %s panel %d legs %d wait %d motor %.0f %.0f %.0f"),
                    Server->Fighters.IndexOfByKey(this),RoamSeed,T,T-Notes.StillSince,Here.X,Here.Y,Here.Z,
                    Goal.X,Goal.Y,Goal.Z,Direction.X,Direction.Y,Effort,int(Sprinting),RoomTrip.Target(),
                    int(RoomTrip.Returning()),Seek.IsValid()?Seek->Socket:INDEX_NONE,int(InsideRoute),int(Travelling),
                    int(Scavenge.IsValid()),int(Notes.Trip.Approaching()),int(Notes.Detour.Local),Wedge,int(IsGuard()),
                    int(Notes.Perching && Notes.Posted),Notes.HideUntil-T,T-Notes.RestAt,T-Notes.Bypass.ProgressAt,
                    Block && Contact.GetActor()?*Contact.GetActor()->GetClass()->GetName():TEXT("-"),
                    Block?Island->Breakable(Contact):INDEX_NONE,Notes.Detour.VisitStep(),int(Notes.Detour.Wait),Car.X,Car.Y,Car.Z);
            }
        }
        auto Record=[&](uint32 Index,const TCHAR* Action,bool Seen)
        {
            const uint64 Bit=uint64(1)<<Index;
            if(Seen && !(Notes.Observed&Bit))
            {
                Notes.Observed|=Bit;
                UE_LOG(LogTemp,Display,TEXT("Night rival study %d %s %s %.2f"),RoamSeed,Profile.Name,Action,T);
            }
        };
        Record(0,TEXT("active"),true);
        Record(1,TEXT("heard"),Notes.HeardAt>0);
        Record(2,TEXT("spotted"),Notes.PostedAt>0);
        Record(3,TEXT("fired"),Performance.Shots>0);
        Record(4,TEXT("crouch"),bIsCrouched && !Downed && SlideProgress()<0.f);
        Record(5,TEXT("slide"),SlideProgress()>=0.f);
        Record(6,TEXT("mantle"),PullProgress()>=0.f);
        Record(7,TEXT("route"),RoomAttempts>0);
        Record(8,TEXT("open"),RoomOpens>0);
        Record(9,TEXT("looted"),RoomItems>0);
        Record(10,TEXT("armed"),Gear[Gun].Equipped);
        Record(11,TEXT("ambush"),InsideRoute && Notes.HideUntil>T);
        Record(12,TEXT("lookout"),Notes.Posted && Notes.Perching);
        Record(13,TEXT("ambushed"),Notes.SurpriseUntil>T);
        Record(14,TEXT("retreat"),Notes.Escape.Until>T);
        Record(15,TEXT("healing"),HealAt>=0);
        Record(16,TEXT("rendezvous"),Notes.Trip.Attempts>0);
        Record(17,TEXT("drove"),Ride && !Passenger());
        Record(18,TEXT("passenger"),Passenger());
        Record(19,TEXT("boost"),Notes.Trip.Boosts>0);
        Record(20,TEXT("ramApproach"),Notes.Trip.Rams>0);
        Record(21,TEXT("dismounted"),Notes.Trip.Exits>0);
        Record(22,TEXT("guard"),IsGuard());
        Record(23,TEXT("downed"),Downed);
        Record(24,TEXT("called"),Notes.SharedAt>0);
        Record(25,TEXT("rescue"),Notes.Assisting);
        Record(26,TEXT("revived"),Performance.Revives>0);
        Record(27,TEXT("duel"),Notes.HotUntil>T);
        Record(28,TEXT("breach"),Wedge!=INDEX_NONE);
        Record(29,TEXT("passengerFire"),Passenger() && T-LastShot<.3f && LastShot>0.f);
        Record(30,TEXT("contest"),Notes.Detour.Contested);
        Record(31,TEXT("eventOpen"),Notes.Detour.Opened);
        Record(32,TEXT("zipline"),Notes.Detour.CableRide);
        Record(33,TEXT("boardedTrain"),Notes.Detour.OnTrain);
        Record(34,TEXT("bypass"),Notes.Bypass.Attempts>0);
        Record(35,TEXT("reroute"),Notes.Bypass.Reroutes>0);
        const bool FollowingSound=T<AlertUntil && T-Notes.HeardAt<2.f && T>=FlinchUntil && !Quarry.IsValid();
        Record(36,TEXT("pursuit"),Style==ERole::Hunter && FollowingSound &&
            FVector::DistSquared2D(AlertAt,Notes.Heard)<FMath::Square(80.));
        Record(37,TEXT("avoided"),Style==ERole::Coward && FollowingSound &&
            ((AlertAt-Here).GetSafeNormal2D()|MoveTo(Here,Notes.Heard))<-.2);
        Record(38,TEXT("opening"),Style==ERole::Opportunist && T<Notes.HoldUntil);
        Record(39,TEXT("stocked"),Performance.Chests>=3);
        Record(40,TEXT("rareGun"),Gear[Gun].Equipped && Gear[Gun].Tier>=2);
    }
#endif
    if(Zipline())
    {
        Holding=IsAiming=false;
        PlanIn=0;
        Trail.Clear();
        return;
    }
    if(IsValid(Ride))
    {
        Holding=false;
        if(!Armed())
        {
            if(Ride->Driver==this)Ride->SetPedals(ANightBuggy::Brake);
            return;
        }
        const auto Zone=Match->Circle();
        PlanIn-=Dt;
        if(PlanIn<=0.f)
        {
            PlanIn=.19f;
            const auto View=Scan(*this,*Server,Notes,T,false,Zone.Stage>=5,false);
            if(Quarry.Get()!=View.Enemy)
            {
                Quarry=View.Enemy;
                ReactAt=T+Temper.FRandRange(.44f,1.07f)*Profile.Reaction;
            }
            if(Passenger() && View.Enemy)
            {
                int Most=MIN_int32,Choice=Gun;
                for(const auto& Slot:Gear)
                {
                    const int Merit=WeaponPreference(Style,Slot,View.Range,Gun);
                    if(Merit>Most){Most=Merit;Choice=Slot.Type;}
                }
                if(Gun!=Choice)Cycle(Choice);
            }
        }
        auto* Enemy=Quarry.Get();
        if(Enemy && (!Enemy->Alive() || SameSide(*Enemy,*Match) || Enemy->Ride==Ride))Enemy=nullptr;
        Notes.Trip.Update(*this,*Server,Style,Zone,Enemy,T);
        if(!Ride)
        {
            PlanIn=Stuck=GoalAge=0;
            Notes.Mark(GetActorLocation(),T);
            Trail.Clear();
            Direction=Memory=FVector::ZeroVector;
            return;
        }
        if(!Passenger())return;
        IsAiming=Enemy!=nullptr;
        if(Enemy)
        {
            const FVector Aim=Enemy->Body->CenterMass();
            const double TravelTime=FMath::Min(.41,FVector::Dist(Aim,Origin)/NightRules::Flight(Gun,Gear[Gun].Variant).Speed);
            const FRotator Desired=(Aim+LeadVelocity(*Enemy)*TravelTime*.72-Origin).Rotation();
            BotLook=FMath::RInterpTo(BotLook,Desired,Dt,6.2f);
            if(T>=ReactAt && ReadyToFire() && (BotLook.Vector()|Desired.Vector())>.992 &&
               Clear(this,Origin,Aim,Enemy))
            {
                Fire();
                if(!WeaponStats().Repeating || Shots%4==0)NextShot+=Temper.FRandRange(.17f,.38f);
            }
        }
        else BotLook=FMath::RInterpTo(BotLook,FRotator(0,Ride->GetActorRotation().Yaw,0),Dt,3.1f);
        return;
    }
    if(Downed)
    {
        if(Notes.Detour.Busy())Notes.Detour.Cancel(T);
        Quarry.Reset();
        Holding=false;
        PlanIn-=Dt;
        if(PlanIn<=0.f)
        {
            PlanIn=.34f;
            double Near=MAX_dbl;
            Direction=FVector::ZeroVector;
            for(const ANightFighter* Mate:Server->Fighters)
            {
                if(!IsValid(Mate) || !Mate->Standing() || !SameSide(*Mate,*Match))continue;
                const double D=FVector::DistSquared(Here,Mate->GetActorLocation());
                if(D>=Near)continue;
                Near=D;
                Goal=Mate->GetActorLocation();
                Direction=D>FMath::Square(152.)?MoveTo(Here,Goal):FVector::ZeroVector;
            }
        }
        // Crawl toward help using ordinary downed movement.
        if(!Direction.IsNearlyZero())AddMovementInput(Direction,1.f,true);
        return;
    }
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
        const bool NeedGun=!Gear[Gun].Equipped;
        // Close fights still call for the hammer. Don't chase a gunfight
        // across an open valley before finding the first firearm.
        const bool HeadedIn=NeedGun && Notes.FirstChest.IsValid() && !Late && T-HitAt>3.f;
        const auto Seen=Armed()?Scan(*this,*Server,Notes,T,NeedGun,Late,HeadedIn):FScan{};
        ANightFighter* Best=Seen.Enemy;
        const double BestValue=Seen.Range;
        if(Health>FRecovery::Low && Notes.Escape.Rolled)Notes.Escape=FRecovery();
        if(Danger)Notes.Escape.Until=-1.f;
        const bool Retreat=!Danger && Armed() && Health<=FRecovery::Low &&
            (Best || (Threat.IsValid() && T-HitAt<1.f) || Notes.Escape.Rolled) &&
            Notes.Escape.Decide(Health,T,Strategy) && Recover(*this,*Server,*Island,Circle,Notes.Escape,Best,T,Balked,Goal);
        const bool Covering=Seen.Casualty && Best && BestValue<1240.;
        const bool Rescue=Seen.Casualty && !Covering && !Retreat && !Danger && !IsGuard() &&
            Medic(*this,*Server,*Seen.Casualty) && Timely(Circle,Seen.Casualty->GetActorLocation(),2.,Match->Tempo);
        // A street route can run out of tiles before the goal. Zero
        // steering there still counts as a failed attempt. Stop the clock
        // for intentional waits, especially at a chest or on a lookout.
        const bool Pushing=(Travelling || InsideRoute) && !Gliding && !Best && !Rescue && !Retreat &&
            !IsGuard() && !Notes.Detour.Local && Wedge==INDEX_NONE && Notes.HideUntil<T &&
            HealAt<0 && TakeUntil<T && !(Notes.Perching && Notes.Posted);
        if(Notes.Bypass.Stranded(Here,T,Pushing))
        {
            // A vehicle may have blocked a gate, or a floor may have been
            // destroyed between the outbound and return legs. Drop a
            // failing destination and take the next available approach.
#if !UE_BUILD_SHIPPING
            if(Observe)UE_LOG(LogTemp,Display,TEXT("Night rival reroute %d %.1f at %.0f %.0f room %d car %d item %d"),
                RoamSeed,T,Here.X,Here.Y,RoomTrip.Target(),int(Notes.Trip.Approaching()),int(Scavenge.IsValid()));
#endif
            if(Seek.IsValid())Notes.Shut.Add(Seek->Socket,T+56.f);
            if(Notes.FirstChest.IsValid())Notes.Shut.Add(Notes.FirstChest->Socket,T+31.f);
            Notes.Spurn(Scavenge.Get(),T+32.f);
            Notes.Spurn(Notes.Fetch.Get(),T+32.f);
            Notes.FirstChest.Reset();
            Seek.Reset();
            Scavenge.Reset();
            Notes.Fetch.Reset();
            if(Notes.Trip.Approaching())Notes.Trip.Cancel(T,true);
            if(Notes.Detour.Busy())Notes.Detour.Cancel(T);
            if(!RoomTrip.Leave(*Island,Movement->GetActorFeetLocation()))RoomTrip.Clear();
            NextRoom=T+1.75f;
            DoorWait=0;
            GoalAge=0;
            AlertUntil=-20.f;
            Notes.Perching=false;
            Trail.Clear();
            Balked=true;
        }
        if(Retreat || Rescue)Best=nullptr;
        if(!Rescue && Notes.Assisting)
        {
            Notes.Patient.Reset();
            Notes.RescueRoute.Clear();
            Trail.Clear();
            Stuck=0.f;
        }
        Notes.Assisting=Rescue;
        if(Best || Danger || Rescue || Retreat)
        {
            Notes.HideUntil=0;
            Notes.Perching=false;
            Notes.Posted=false;
        }
        // One startle check per exchange. A scared reaction delays the next
        // burst and produces a sideways scramble, never a movement buff.
        if(T-HitAt<.42f && HitAt>Notes.Startled+4.3f && Threat.IsValid())
        {
            Notes.Startled=HitAt;
            if(Temper.FRand()<Profile.Panic)Notes.SurpriseUntil=T+Temper.FRandRange(.58f,1.15f);
        }
        if(Best!=Quarry.Get())
        {
            Quarry=Best;
            ReactAt=T+Strategy.FRandRange(.28f,.91f)*Profile.Reaction;
            Notes.AimBias=Temper.FRandRange(.86f,1.26f)*Profile.Error;
            Notes.Leading=Temper.FRandRange(.51f,.90f);
            StrafeFor=0;
            Effort=0;
        }
        ReactAt=FMath::Max(ReactAt,Notes.SurpriseUntil);
        FVector Wish=FVector::ZeroVector;
        bool Hold=false,March=false;
        if(Rescue)
        {
            ANightFighter* Mate=Seen.Casualty;
            if(Notes.Patient.Get()!=Mate)
            {
                Notes.Patient=Mate;
                Notes.RouteAfter=0;
                Notes.RescueRoute.Clear();
                RoomTrip.Clear();
                Seek.Reset();
                Notes.Fetch.Reset();
                Scavenge.Reset();
                Wedge=INDEX_NONE;
                Holding=false;
                Trail.Clear();
            }
            Goal=Mate->GetActorLocation();
            Wish=MoveTo(Here,Goal);
            Effort=1.f;
            if(FVector::DistSquared(Here,Goal)<=FMath::Square(225.))
            {
                if(auto* Patient=ReviveTarget();Patient && Revive(Patient))
                {
                    Notes.Assisting=false;
                    Notes.Patient.Reset();
                    Notes.RescueRoute.Clear();
                    Trail.Clear();
                    PlanIn=0;
                    SetControls(false,false,false,false);
                    return;
                }
            }
            const auto Feet=Movement->GetActorFeetLocation();
            if(T>=Notes.RouteAfter && Notes.RescueRoute.Target()==INDEX_NONE && !Clear(this,Origin,Mate->AimOrigin(),Mate))
            {
                Notes.RouteAfter=T+1.9f;
                int Room=Mate->RoomTrip.Target();
                if(Room==INDEX_NONE && FMath::Abs(Goal.Z-Feet.Z)>175.)Room=RoomPast(Island->Architecture,Goal);
                if(Room!=INDEX_NONE)Notes.RescueRoute.Pick(*Island,Feet,Room);
                else Notes.RescueRoute.Leave(*Island,Feet);
            }
        }
        else if(Retreat)
        {
            Effort=1.f;
            Wish=MoveTo(Here,Goal);
            Hold=Wish.IsNearlyZero() && Notes.Escape.Wait>=0.f;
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
                    const int Score=WeaponPreference(Style,Slot,D,Gun);
                    if(Score>Priority){Wanted=Slot.Type;Priority=Score;}
                }
                OutOfRounds=Wanted<0;
                if(Wanted>=0 && (Wanted!=Gun || Mallet))Cycle(Wanted);
            }
            FVector Toward=MoveTo(Here,Memory);
            FVector Strafe(-Toward.Y,Toward.X,0);
            const float Ideal=Gun==NightRules::Shotgun?800:Gun==NightRules::Sniper?3810:Gun==NightRules::Rifle?2220:1390;
            float Press=FMath::Clamp(float((D-Ideal*Profile.Standoff)/700.),-.84f,1.f);
            if(Style==ERole::Opportunist && Notes.HotUntil>T && !Late)
                Press=T<Notes.HoldUntil?-.26f:1.f;
            if(T<Notes.SurpriseUntil)Press=-.78f;
            Wish=(Toward*Press+Strafe*StrafeBias).GetSafeNormal2D();
            if(IsGuard() && !Danger)
            {
                const double Leash=FVector::Dist2D(GuardSpot,Here);
                if(Leash>1170.)Wish=MoveTo(Here,GuardSpot);
                else if(Leash>750.)Wish=(Wish*.51+MoveTo(Here,GuardSpot)).GetSafeNormal2D();
            }
            if(!OutOfRounds && T>=Notes.NextJuke && BestValue>1030. && !Danger && T>Notes.SurpriseUntil)
            {
                Notes.NextJuke=T+Temper.FRandRange(2.1f,4.8f);
                if(Temper.FRand()<(Style==ERole::Sniper?.84f:.34f))
                    Notes.CrouchUntil=T+Temper.FRandRange(.61f,1.54f);
            }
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
        else if(IsGuard() && !Danger)
        {
            // Keep pace with a moving caravan and reserve the first response
            // to the opponents actually seen from this post.
            Goal=GuardSpot;
            Wish=MoveTo(Here,Goal);
            const double Gap=FVector::Dist2D(Here,Goal);
            Hold=!Gliding && Gap<65.;
            March=Gap<690.;
            Effort=Gap<175.?.72f:1.f;
            if(!Gliding && Gear[Gun].Loaded<WeaponStats().Magazine*.45)Reload();
        }
        else
        {
            // Along a house route it only takes what comes to hand.
            const bool Touring=RoomTrip.Target()!=INDEX_NONE;
            ANightSupply* Pick=nullptr;
            double Most=Gliding?2760.:Touring?double(NightRules::CollectRadius):1890.*Profile.Scavenge;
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
                    if(K>=0 && K<5 && Style==ERole::Collector)
                    {
                        if(Gear[K].Matches(Supply->Cargo.Variant) && Gear[K].Tier<NightRules::MaxTier)Factor*=.71;
                        if(Supply->Cargo.Tier>=3)Factor*=.64;
                    }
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
                    FVector Next=NextErrand(Notes,*Island,Circle,Here,GetActorForwardVector(),Strategy,Players);
                    if(!Gliding && !NeedGun && !Late && Style==ERole::Coward && Circle.NextRadius>7000.f)
                    {
                        // Stay on the safer side of the next ring, offset
                        // from the direct line followed by the main group.
                        const FVector2D Bearing=(FVector2D(Here)-Circle.Next).GetSafeNormal();
                        const FVector2D Edge=Island->Footpaths.Destination(Circle.Next+
                            Bearing.GetRotated(Temper.FRandRange(-31.f,31.f))*Circle.NextRadius*.81);
                        const FVector Safe=ANightIsland::At(Edge.X,Edge.Y);
                        if(Circle.Contains(Safe,910.f) && Safe.Z>77.)Next=Safe;
                    }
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
        const bool Free=!Best && !Retreat && !Rescue && !Danger && !Gliding && !IsGuard();
        if(Free && BotSquad && !NeedGun && !InsideRoute)
        {
            // A teammate can call out a last seen position. Turn toward
            // that report and enter on different sides, without copying
            // their target or aiming through intervening scenery.
            for(const auto& Mate:Server->Fighters)
            {
                if(!IsValid(Mate) || Mate==this || !SameSide(*Mate,*Match) || !Mate->Standing() ||
                   !Mate->BotNotes || T<FlinchUntil || FVector::DistSquared2D(Here,Mate->GetActorLocation())>
                   FMath::Square(16000.))continue;
                const auto& Report=*Mate->BotNotes;
                if(T-Report.PostedAt>2.5f || Notes.SharedAt+1.f>Report.PostedAt)continue;
                const auto Toward=MoveTo(Here,Report.Sighting);
                AlertAt=Report.Sighting+FVector(-Toward.Y,Toward.X,0.)*((Traits(RoamSeed)&256)?750.:-750.);
                AlertUntil=T+3.47f;
                Notes.SharedAt=Report.PostedAt;
            }
        }
        if(Free && T<AlertUntil && !InsideRoute &&
           Circle.Contains(AlertAt,300) && (T<FlinchUntil || !NeedGun))
        {
            Goal=AlertAt;
            Wish=MoveTo(Here,Goal);
            Effort=1;
            Hold=Style==ERole::Opportunist && T<Notes.HoldUntil;
        }
        else if(Free && !NeedGun && !InsideRoute && !Scavenge.IsValid() && !Seek.IsValid() && Memory.IsZero())
        {
            auto* Lead=Seen.Lead;
            if(Lead && Lead!=this && !Lead->Gliding && FVector::DistSquared2D(Lead->GetActorLocation(),Here)>FMath::Square(1760.))
            {
                const FVector Flank=Lead->GetActorRightVector()*((Traits(RoamSeed)&256)?635.:-635.);
                const FVector At=Lead->GetActorLocation()+Flank-Lead->GetActorForwardVector()*415.;
                if(Timely(Circle,At,4.,Match->Tempo))
                {
                    Goal=At;
                    Wish=MoveTo(Here,Goal);
                    Effort=1.f;
                }
            }
            else if(Perch(Notes,*Island,Circle,Movement->GetActorFeetLocation(),Wish,T,Match->Tempo,Balked,Goal))
            {
                Wish=MoveTo(Here,Goal);
                Hold=FVector::DistSquared2D(Here,Goal)<FMath::Square(150.);
                Notes.Posted=Hold;
            }
        }
        // Public signals are optional detours. Finish the current room or
        // firefight first, yield to squad requests and the closing storm.
        bool Visiting=false;
        if(Free && !NeedGun && !Late && !Seek.IsValid() && Memory.IsZero() &&
           RoomTrip.Target()==INDEX_NONE && Wedge==INDEX_NONE && HealAt<0 &&
           (Notes.Detour.Busy() || (!Scavenge.IsValid() && !Notes.Trip.Approaching() && T>=AlertUntil)))
        {
            Visiting=Notes.Detour.Route(*this,*Server,Style,Temper,Circle,T,Balked,Goal);
            if(Zipline()){PlanIn=0;Holding=false;return;}
            if(Visiting)
            {
                Effort=1.f;
                Hold=Notes.Detour.Wait;
                Wish=MoveTo(Here,Goal);
                Notes.Perching=Notes.Posted=false;
                if(Notes.Detour.Local)
                {
                    PlanIn=.075f;
                    March=true;
                    Effort=.83f;
                }
                if(Notes.Detour.GatheringUntil>T)
                {
                    TakeUntil=Notes.Detour.GatheringUntil;
                    if(auto* Item=ClosestSupply(380.f))Pickup(Item);
                }
            }
        }
        else if(Notes.Detour.Busy())Notes.Detour.Cancel(T);
        bool Boarding=false;
        if(!Visiting && !Best && !Retreat && !Rescue && !IsGuard() && !Hold && !Gliding && !Late &&
           !NeedGun && RoomTrip.Target()==INDEX_NONE && !Seek.IsValid() && !Scavenge.IsValid() &&
           Wedge==INDEX_NONE && HealAt<0 && T>FlinchUntil)
        {
            Boarding=Notes.Trip.Approach(*this,*Server,Circle,Style,Goal,T,Balked,Danger);
            if(Boarding)
            {
                Wish=MoveTo(Here,Goal);
                Effort=1;
                Notes.Perching=Notes.Posted=false;
            }
        }
        else if(Notes.Trip.Approaching())Notes.Trip.Cancel(T);
#if !UE_BUILD_SHIPPING
        if(auto Order=RelayOrder.Pin();Order && !Best && !Rescue && !Danger && !Retreat &&
            !Gliding && !Boarding && !NeedGun && HealAt<0 && Order->Claim<0)
        {
            Goal=Order->Defeat>=0?Order->Drop:Order->Home;
            Wish=MoveTo(Here,Goal);
            Effort=1.f;
            Hold=false;
            if(Notes.Trip.Approaching())Notes.Trip.Cancel(T);
        }
#endif
        if(Hold){Wish=FVector::ZeroVector;Effort=0;Stuck=0.f;}
        bool FocusTarget=Best!=nullptr && !OutOfRounds && !Danger && ReloadAt<0 && BestValue>1200;
        const bool Cautious=(Hold && !IsGuard()) || (Best && !Danger && T<Notes.CrouchUntil);
        const bool SlideNow=Movement->IsMovingOnGround() && !InsideRoute && !Cautious && !Gliding && !Notes.Detour.Local &&
            !IsGuard() && !Rescue && !Boarding && T>=Notes.NextSlide && Movement->Velocity.SizeSquared2D()>
            FMath::Square(377.) && (Movement->Velocity.GetSafeNormal2D()|Wish)>.78 &&
            (T<FlinchUntil || Retreat || T<Notes.SurpriseUntil ||
             ((Movement->Velocity.GetSafeNormal2D()|Movement->CurrentFloor.HitResult.ImpactNormal)>.13 &&
              FVector::DistSquared2D(Here,Goal)>FMath::Square(1250.)) ||
             ((Style==ERole::Hunter || Style==ERole::Daredevil) && !Best && Temper.FRand()<.025f));
        if(SlideNow)Notes.NextSlide=T+Temper.FRandRange(4.1f,9.1f);
        SetControls(FocusTarget,!Cautious && (!Best || Danger) && HealAt<0 && !March && !Hold,
            Cautious,Cautious || SlideNow);
        // Someone in sight is no reason to stay indoors when the storm comes.
        const bool OnTheMove=!Gliding && (!Best || Danger);
        const bool Tour=OnTheMove && !Retreat && !Rescue && !Boarding && !Visiting && !Hold && !IsGuard();
        if(Tour)
        {
            // Stairs and doors take a while. Be out of them in good time.
            const bool Imminent=Danger || Late || FMath::Min(Spare,Respite(Circle,Here,Match->Tempo))<8.;
            // Finish taking loose items in arm's reach before entering a building.
            if(RoomTrip.Target()!=INDEX_NONE || Notes.Fetch.IsValid() || !Scavenge.IsValid() ||
                FVector::Dist2D(Scavenge->GetActorLocation(),Here)>545.)
                ChooseRoom(*Server,*Island,Circle,Imminent);
        }
        InsideRoute=Tour && RoomTrip.Target()!=INDEX_NONE;
        if(InsideRoute)Stuck=0;
        if(!Gliding && !Best && (InsideRoute || Stuck>.15f || Notes.Assisting) && !Direction.IsNearlyZero() &&
            OpenPassage(*this,Direction))Stuck=0.f;
        // On a clear run, start a vault before colliding with a rail. One
        // short centre ray per planning tick. Only a candidate wall needs a
        // second query or the regular player movement's full ledge checks.
        if(Tour && !InsideRoute && T>=Notes.NextClimb && Movement->IsMovingOnGround() &&
           !SlideNow && !Cautious && !bIsCrouched && HealAt<0 && ReloadAt<0 && Travel()->Motion.Lockout<=0 &&
           Movement->Velocity.SizeSquared2D()>FMath::Square(360.) &&
           FVector::DistSquared2D(Here,Goal)>FMath::Square(590.))
        {
            const FVector Way=Movement->Velocity.GetSafeNormal2D();
            FHitResult Wall;
            const FVector Start=Movement->GetActorFeetLocation()+FVector(0,0,73.);
            const auto Filter=FCollisionQueryParams(SCENE_QUERY_STAT(RivalRail),false,this);
            if(GetWorld()->LineTraceSingleByObjectType(Wall,Start,Start+Way*205.,
               FCollisionObjectQueryParams(ECC_WorldStatic),Filter) && !Wall.bStartPenetrating &&
               (Wall.ImpactNormal|Way)<-.55 && !Movement->IsWalkable(Wall))
            {
                const FVector Top=Start+FVector(0,0,245.);
                if(!GetWorld()->LineTraceTestByChannel(Top,Top+Way*(Wall.Distance+40.),ECC_Pawn,Filter))
                {
                    Notes.ReachUntil=T+.62f;
                    Notes.NextClimb=T+1.55f;
                    Jump();
                }
            }
        }
        const auto FacePanel=[&](int Panel,const FHitResult& Contact)
        {
            Wedge=Panel;
            Notes.Blow=Contact.ImpactPoint-Contact.ImpactNormal*3.;
            Notes.AimUntil=T+1.1f;
            BreakUntil=T+3.26f;
            Stuck=0.f;
            Trail.Clear();
        };
        // A broad route can still run into a low sill, trunk or fence, and a
        // fight can end up on the wrong side of a wall. See what is there.
        if(Tour && !InsideRoute && Armed() && Stuck>.56f && Wedge==INDEX_NONE &&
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
                else if(T>=Notes.NextClimb && !Blocked(*this,Ahead,103.,278.,Over))
                {
                    // Press the same reach input a player holds. The
                    // movement component must find a real lip and landing.
                    Notes.ReachUntil=T+.66f;
                    Notes.NextClimb=T+2.8f;
                    Stuck=0;
                    Jump();
                }
                else if(Panel!=INDEX_NONE)FacePanel(Panel,Contact);
            }
        }
        // Sidestepping in a narrow alley can reset Stuck every time a
        // pawn brushes the opposite wall. Once ordinary steering, doors
        // and vaults have failed, look for a breakable side of the gap.
        // No ground panels or remote targets. The swing still needs a hit.
        if(Pushing && Tour && !InsideRoute && Armed() && Wedge==INDEX_NONE &&
           Movement->IsMovingOnGround() && T>=Notes.NextGap && Notes.Bypass.ProgressAt>=0 &&
           T-Notes.Bypass.ProgressAt>4.f && (Stuck>.1f || Notes.Bypass.Moving(T)) &&
           FVector::DistSquared2D(Here,Goal)>FMath::Square(230.))
        {
            Notes.NextGap=T+1.f;
            const FVector Forward=MoveTo(Here,Goal);
            for(double Angle:{0.,-55.,55.,-111.,111.,180.})
            {
                FHitResult Contact;
                const auto Facing=Forward.RotateAngleAxis(Angle,FVector::UpVector);
                if(!Blocked(*this,Facing,89.,0.,Contact) || Contact.bStartPenetrating ||
                   FMath::Abs(Contact.ImpactNormal.Z)>.42)continue;
                const int Panel=Island->Breakable(Contact);
                if(Panel==INDEX_NONE)continue;
                FacePanel(Panel,Contact);
                break;
            }
        }
        const bool CanDivert=OnTheMove && !Hold && !InsideRoute && !Notes.Detour.Local && !Retreat &&
            !Notes.Assisting && Wedge==INDEX_NONE && HealAt<0 && FVector::DistSquared2D(Here,Goal)>FMath::Square(220.);
        if(!CanDivert)Notes.Bypass.Stop();
        else if(Notes.Bypass.Step(*this,Direction,Goal,T))
        {
            Trail.Clear();
            Stuck=0;
            Notes.Mark(Here,T);
        }
        if(Stuck>.42f && Movement->IsMovingOnGround())
        {
            Trail.Clear();
            if(Stuck>.8f && !Notes.Detour.Local)Jump();
            StrafeBias=-StrafeBias;
            if(Stuck>1.29f)Stuck=0;
        }
        else if(!Movement->IsMovingOnGround())StopJumping();
        Travelling=OnTheMove && !Hold && !InsideRoute && !Notes.Detour.Local && (!Retreat || !Wish.IsNearlyZero());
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
    if(Notes.Trip.Approaching() && Notes.Trip.Enter(*this,*Server,T))
    {
        PlanIn=0.f;
        Direction=Memory=FVector::ZeroVector;
        AlertUntil=FlinchUntil=-20.f;
        Trail.Clear();
        return;
    }
    Travel()->Reach=T<Notes.ReachUntil && !InsideRoute && !Gliding && !Quarry.IsValid();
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
    if(Notes.Assisting && Notes.RescueRoute.Target()!=INDEX_NONE)
    {
        if(!Notes.RescueRoute.Step(*Island,Movement->GetActorFeetLocation(),Direction))
        {
            Notes.RescueRoute.Clear();
            PlanIn=0;
        }
        else
        {
            Effort=Notes.RescueRoute.Speed();
            SetControls(false,Effort>.99f,false,false);
        }
    }
    else if(InsideRoute)FollowRoom(*Island,Dt);
    else if(Travelling && Notes.Bypass.Moving(T))Direction=MoveTo(Here,Notes.Bypass.Around);
    else if(Travelling)
    {
        Direction=Island->Footpaths.Course(Trail,Here,Goal);
        // A door on a bank can be just outside the last navigable tile.
        // Walk the final few steps using normal collision and reach tests.
        if(Direction.IsNearlyZero() && Notes.Trip.Approaching() &&
           FVector::DistSquared2D(Here,Goal)<FMath::Square(375.))Direction=MoveTo(Here,Goal);
    }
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
    const bool Targeting=Quarry.IsValid() && Quarry->Alive() && !SameSide(*Quarry.Get(),*Match);
    FRotator Face=Direction.IsNearlyZero()?BotLook:Direction.Rotation();
    if(!Targeting && T<AlertUntil && !InsideRoute && !Gliding && !Notes.Assisting && !IsGuard())
        Face=(AlertAt-Origin).Rotation();
    if(!Targeting && Notes.Posted && Notes.Perching && Direction.IsNearlyZero())
        Face=FRotator(-5.,(Notes.Errand-Here).Rotation().Yaw+62.*FMath::Sin(T*.83f),0.);
    if(!Targeting && InsideRoute && T<Notes.HideUntil)Face=(Notes.HideLook-Origin).Rotation();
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
        const double Anticipation=Notes.Leading+.15*sin(T*.67+Angle);
        Spot+=Offset*Notes.AimBias*Mild*(D*.025+13.)+LeadVelocity(*Quarry.Get())*Travel*Anticipation;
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
       (OutOfRounds || Gear[Gun].Loaded==0 || ((Traits(RoamSeed)>>10)&3)==0))
    {
        Holding=false;
        Swing();
        return;
    }
    if(ReadyToFire() && Clear(this,Origin,Quarry->Body->CenterMass(),Quarry.Get()))
    {
        Fire();
        // Slower follow-up shots and short breathers between automatic bursts.
        if(!WeaponStats().Repeating)
            NextShot+=SemiAutoPause(Gun,Gear[Gun].Variant,Strategy);
        else if(Shots%6==0)NextShot+=Strategy.FRandRange(.19f,.52f);
    }
}

#include "NightRivalChecks.inl"
