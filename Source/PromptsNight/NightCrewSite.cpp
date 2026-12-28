#include "NightRules.h"

#if !UE_BUILD_SHIPPING
#include "NightChest.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightFighter.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"

// Development only. Run on a real listen server with multiple player
// processes, exercising normal replication. No control RPCs or bypass of
// relevancy. Players glide near the same occupied upper room for this test.
bool ANightState::TestingRooms() const
{
    static const bool Requested=FParse::Param(FCommandLine::Get(),TEXT("NightCrewSite")) &&
        FString(FCommandLine::Get()).Contains(TEXT("-NightExercise="));
    return Requested && GetNetMode()!=NM_Standalone;
}

int ANightState::SelectLoft(const ANightIsland& Land) const
{
    const auto& Rooms=Land.Architecture.Rooms;
    int Selected=INDEX_NONE;
    for(int I:ANightChest::Choose(Rooms,Seed))
    {
        const auto& Room=Rooms[I];
        if(Room.Floor==INDEX_NONE)continue;
        if(Selected==INDEX_NONE || Room.Foot.SizeSquared2D()<Rooms[Selected].Foot.SizeSquared2D())Selected=I;
    }
    return Selected;
}

// High-change stress. Add -NightRubble to every peer of a room walk. When the
// walk is over the host chips 6144 panels in one tick, rests, then breaks a
// third of them, all through the strike that bullets and the hammer end in.
// Each peer works out the result from its own level and the round's seed and
// compares it with the island it plays on, so nothing here depends on how the
// damage travels. It has to finish in the drop, while nobody else can fire.
// Every peer owes one PASS line per round. A missing line is a failure.
namespace NightRubble
{
    constexpr int Quota=5000,Share=1000;           // panels changed in all, and of either kind
    constexpr int Salvo=6144,Fresh=512,Volley=384; // chips at once, breaks without a chip, later blows per tick
    constexpr int Samples=64;                      // bodies of either kind put to physics
    constexpr double Lead=1.,Rest=2.5,Dwell=1.,Grace=2.,Pulse=.1;
    enum class EStage : uint8 {Clean,Burst,Ruin,Hold,Done};
    struct FBlow {int Panel,Amount;};
    struct FAudit
    {
        int Wear=0,Gone=0,Art=0,Body=0,First=INDEX_NONE; // disagreements, and one panel to look at
        int Partial=0,Broken=0,Views=0,Bodies=0,Wild=0;         // what there was to see
        uint32 Digest=0;
        void Miss(int& Kind,int Id)
        {
            ++Kind;
            if(First==INDEX_NONE)First=Id;
        }
        bool Good() const {return Wear+Gone+Art+Body==0;}
    };
    struct FTrial
    {
        FString Ticket;         // the match on trial
        const TCHAR* Role=TEXT("");
        EStage Stage=EStage::Done;
        TArray<int> Goals[3];   // health of every panel when whole, chipped and ruined
        TArray<FBlow> Blows[2]; // the salvo, then the rest
        FAudit Last;
        uint32 Stamp=0,Level=0;
        int Seed=0,Round=0,Before=0,Cursor=0,Refused=0;
        bool Planned=false,Seen=false;
        double Due=0.,Next=0.,Since=0.,Late=0.,Spent=0.;
    };

    bool Requested()
    {
        static const bool On=FParse::Param(FCommandLine::Get(),TEXT("NightRubble"));
        return On;
    }

    const TCHAR* Label(EStage Stage)
    {
        static const TCHAR* const Labels[]={TEXT("clean"),TEXT("burst"),TEXT("ruin"),TEXT("hold"),TEXT("done")};
        return Labels[int(Stage)];
    }

    // Every panel and every box, down to the art where this peer draws any.
    FAudit Compare(const ANightIsland& Land,const TArray<int>& Goal)
    {
        FAudit A;
        const auto& Panels=Land.Architecture.Panels;
        for(int Id=0;Id<Panels.Num();++Id)
        {
            const auto& P=Panels[Id];
            const bool Down=Goal[Id]==0;
            if(P.Remaining!=Goal[Id])A.Miss(A.Wear,Id);
            if(P.Remaining<P.Strength)
            {
                ++(P.Remaining?A.Partial:A.Broken);
                if(P.Wild)++A.Wild;
            }
            A.Digest=FCrc::MemCrc32(&P.Remaining,sizeof(P.Remaining),A.Digest);
            if(auto* Model=P.Model.Get())
            {
                ++A.Views;
                if(Model->IsMeshSectionVisible(P.Section)==Down ||
                   (P.ClothSection!=INDEX_NONE && Model->IsMeshSectionVisible(P.ClothSection)==Down))A.Miss(A.Art,Id);
            }
            else if(auto* Grove=P.Group.Get())
            {
                // A felled trunk keeps its instance at next to no size.
                FTransform At;
                ++A.Views;
                if(!Grove->GetInstanceTransform(P.Instance,At,false) || (At.GetScale3D().X<.01)!=Down)A.Miss(A.Art,Id);
            }
        }
        for(const auto& B:Land.Obstacles)
            if(B.Gone!=(Goal.IsValidIndex(B.Panel) && Goal[B.Panel]==0))A.Miss(A.Gone,B.Panel);
        return A;
    }

    // Flags can agree while a body does not, so ask what would stop a player
    // at the middle of some struck boxes. A hole is no evidence when the
    // ground or another box may fill it.
    void Probe(const ANightIsland& Land,const TArray<int>& Goal,const TArray<FBlow>& Struck,FAudit& A)
    {
        for(int I=0;I<Land.Obstacles.Num();++I)
        {
            const int Panel=Land.Obstacles[I].Panel;
            const bool Solid=!Goal.IsValidIndex(Panel) || Goal[Panel]>0;
            ++A.Bodies;
            if(!Land.CheckBody(I,Solid))A.Miss(A.Body,Panel);
        }
        UWorld* World=Land.GetWorld();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RubbleBody),false);
        for(TActorIterator<ANightChest> It(World);It;++It)Query.AddIgnoredActor(*It);
        for(TActorIterator<ANightFighter> It(World);It;++It)Query.AddIgnoredActor(*It);
        int Left[2]={Samples,Samples};
        for(const FBlow& Blow:Struck)
        {
            const bool Down=Goal[Blow.Panel]==0;
            if(!Left[int(Down)])continue;
            const FVector Spot=Land.Obstacles[Land.Architecture.Panels[Blow.Panel].Boxes[0]].Center;
            if((FMath::Abs(Spot.Z-ANightIsland::Height(Spot.X,Spot.Y))<60. ||
                Land.Obstacles.ContainsByPredicate([&](const FNightBlock& O)
                {
                    return O.Panel!=Blow.Panel && !O.Gone && (O.Rotation.UnrotateVector(Spot-O.Center).GetAbs()-O.Extent).GetMax()<5.;
                })))continue;
            --Left[int(Down)];
            ++A.Bodies;
            const bool Stops=World->OverlapBlockingTestByChannel(Spot,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(2.f),Query);
            if(Stops==Down)A.Miss(A.Body,Blow.Panel);
        }
    }

    // Rehearse the walk and both sets of blows on a bare copy of the plan,
    // under the collapse rule of the game. Panels already down by then are
    // left out, so the host should never have a strike refused.
    const TCHAR* Prepare(FTrial& T,const ANightState& State,const ANightIsland& Land)
    {
        const auto& Plan=Land.Architecture;
        if(State.TrialWall==INDEX_NONE || !Plan.Rooms.IsValidIndex(State.TrialSocket))return TEXT("walk");
        const int Wall=State.TrialWall,Floor=Plan.Rooms[State.TrialSocket].Floor;
        FNightArchitecture Copy;
        Copy.Panels.SetNum(Plan.Panels.Num());
        TArray<int> Deck,Changes;
        T.Level=0;
        for(int Id=0;Id<Plan.Panels.Num();++Id)
        {
            const auto& P=Plan.Panels[Id];
            auto& Q=Copy.Panels[Id];
            Q.Strength=Q.Remaining=P.Strength;
            Q.NeedsBoth=P.NeedsBoth;
            Q.Supports=P.Supports;
            Q.Dependents=P.Dependents;
            const int Key[]={P.Strength,P.Boxes.Num(),P.Supports.Num(),int(P.Type)};
            T.Level=FCrc::MemCrc32(Key,sizeof(Key),T.Level);
            if(!P.Boxes.IsEmpty())Deck.Add(Id);
        }
        auto Record=[&](TArray<int>& Goal)
        {
            Goal.Reset(Copy.Panels.Num());
            for(const auto& P:Copy.Panels)Goal.Add(P.Remaining);
        };
        // The same four strikes as ExerciseRooms.
        for(int Amount:{27,Plan.Panels[Floor].Strength})
        {
            Copy.Strike(Wall,90,Changes);
            if(Floor!=Wall)Copy.Strike(Floor,Amount,Changes);
        }
        Deck.RemoveAll([&](int Id){return Copy.Panels[Id].Remaining<2;});
        FRandomStream Draw(T.Seed^0x2f6b1c53);
        for(int I=Deck.Num()-1;I>0;--I)Deck.Swap(I,Draw.RandHelper(I+1));
        for(auto& List:T.Blows)List.Reset();
        const int Chips=FMath::Min(Salvo,Deck.Num()*7/8);
        for(int I=0;I<Chips;++I)
        {
            const int Id=Deck[I],Amount=1+Draw.RandHelper(Copy.Panels[Id].Remaining-1);
            T.Blows[0].Add({Id,Amount});
            Copy.Strike(Id,Amount,Changes);
        }
        Record(T.Goals[1]);
        // A third falls, a third is chipped again, a third keeps its first
        // mark. The panels behind those go from whole to gone in one blow.
        for(int I=0;I<FMath::Min(Deck.Num(),Chips+Fresh);++I)
        {
            const int Id=Deck[I],Health=Copy.Panels[Id].Remaining;
            const bool Fell=I>=Chips || I%3==0;
            if(Health==0 || (!Fell && (I%3==2 || Health==1)))continue;
            const int Amount=Fell?Health:1+Draw.RandHelper(Health-1);
            T.Blows[1].Add({Id,Amount});
            Copy.Strike(Id,Amount,Changes);
        }
        Record(T.Goals[2]);
        // A small island must not pass for a stress test.
        T.Last=FAudit();
        for(const auto& P:Copy.Panels)
            if(P.Remaining<P.Strength)++(P.Remaining?T.Last.Partial:T.Last.Broken);
        const bool Enough=T.Last.Partial+T.Last.Broken>=Quota && T.Last.Partial>=Share && T.Last.Broken>=Share;
        return Enough?nullptr:TEXT("short");
    }

    void Close(FTrial& T,const TCHAR* Fault)
    {
        const FAudit& A=T.Last;
        if(Fault)
        {
            UE_LOG(LogTemp,Error,TEXT("Night rubble FAIL stamp=%u round=%d role=%s reason=%s stage=%s wear=%d gone=%d art=%d body=%d first=%d changed=%d partial=%d broken=%d refused=%d level=%08x digest=%08x"),
                T.Stamp,T.Round,T.Role,Fault,Label(T.Stage),A.Wear,A.Gone,A.Art,A.Body,A.First,
                A.Partial+A.Broken,A.Partial,A.Broken,T.Refused,T.Level,A.Digest);
        }
        else
        {
            UE_LOG(LogTemp,Display,TEXT("Night rubble PASS stamp=%u round=%d role=%s seed=%d changed=%d partial=%d broken=%d panels=%d views=%d bodies=%d burst=%d level=%08x digest=%08x wild=%d structures=%d"),
                T.Stamp,T.Round,T.Role,T.Seed,A.Partial+A.Broken,A.Partial,A.Broken,T.Goals[2].Num(),
                A.Views,A.Bodies,int(T.Seen),T.Level,A.Digest,A.Wild,A.Partial+A.Broken-A.Wild);
        }
        T.Before=Fault?0:A.Partial+A.Broken;
        T.Stage=EStage::Done;
    }

    void Step(ANightState& State)
    {
        static TMap<TWeakObjectPtr<const ANightState>,FTrial> Trials;
        FTrial& T=Trials.FindOrAdd(&State);
        const double Time=FPlatformTime::Seconds();
        const bool Host=State.HasAuthority();
        const bool Fight=State.Phase==ENightPhase::Battle;
        // Boarding can still be called off until the fly-in clock is set.
        const bool Flight=State.Phase==ENightPhase::Drop || (State.Phase==ENightPhase::Countdown && State.LaunchAt>0.f);
        const bool Same=T.Ticket==State.Match;
        if(T.Stage!=EStage::Done && (!Same || !(Flight || Fight)))Close(T,TEXT("ended"));
        auto* Land=State.Island.Get();
        if(!Land || !Land->Ready())return;
        if(!Same && Flight && !State.Match.IsEmpty())
        {
            T.Ticket=State.Match;
            T.Role=Host?TEXT("host"):TEXT("guest");
            T.Stage=EStage::Clean;
            T.Last=FAudit();
            T.Stamp=State.RoundStamp();
            T.Seed=State.Seed;
            ++T.Round;
            T.Cursor=T.Refused=0;
            T.Planned=T.Seen=false;
            T.Due=T.Next=T.Since=T.Late=T.Spent=0.;
            T.Goals[0].Reset(Land->Architecture.Panels.Num());
            for(const auto& P:Land->Architecture.Panels)T.Goals[0].Add(P.Strength);
        }
        if(T.Stage==EStage::Done)return;
        // Stray shots count from here on. Allow a slow guest a moment, no more.
        if(Fight && T.Late==0.)T.Late=Time+Grace;
        if(Fight && Time>T.Late)
        {
            Close(T,(Host && State.TrialReport<4)?TEXT("walk"):TEXT("late"));
            return;
        }
        if(T.Stage==EStage::Clean && State.TrialRoom==State.Match && State.TrialReport>1)
        {
            // The walk has struck its wall and this round never looked whole.
            Close(T,TEXT("dirty"));
            return;
        }
        if(T.Stage==EStage::Burst && !T.Planned)
        {
            // The walk picks its room and wall in the first tick of the drop.
            if(State.TrialRoom!=State.Match)return;
            if(const TCHAR* Fault=Prepare(T,State,*Land)){Close(T,Fault);return;}
            T.Planned=true;
        }
        if(Host && (T.Stage==EStage::Burst || T.Stage==EStage::Ruin))
        {
            const bool Opening=T.Stage==EStage::Burst;
            if(Opening && T.Due==0. && State.TrialReport==4)T.Due=Time+Lead;
            if(Fight || T.Due==0. || Time<T.Due)return;
            // Chips are cheap and must land together. A break also moves
            // bodies, paths, chests and loot, so those take several ticks.
            const auto& List=T.Blows[Opening?0:1];
            const int End=FMath::Min(List.Num(),T.Cursor+(Opening?Salvo:Volley));
            for(;T.Cursor<End;++T.Cursor)
            {
                const FBlow& Blow=List[T.Cursor];
                const FVector Spot=Land->Obstacles[Land->Architecture.Panels[Blow.Panel].Boxes[0]].Center;
                if(!Land->Strike(Blow.Panel,Blow.Amount,Spot,FVector::UpVector))++T.Refused;
            }
            T.Spent+=FPlatformTime::Seconds()-Time;
            if(T.Cursor<List.Num())return;
            UE_LOG(LogTemp,Display,TEXT("Night rubble blows stamp=%u round=%d stage=%s count=%d refused=%d ms=%.1f"),
                T.Stamp,T.Round,Label(T.Stage),List.Num(),T.Refused,T.Spent*1000.);
            T.Next=T.Spent=0.;
        }
        if(Time<T.Next)return;
        T.Next=Time+Pulse;
        T.Last=Compare(*Land,T.Goals[FMath::Min(int(T.Stage),2)]);
        if(!Host && T.Stage==EStage::Burst && !T.Last.Good())
        {
            // A guest may receive the chips and the breaks together. Go by
            // the end result then, and report whichever is nearer.
            const FAudit Final=Compare(*Land,T.Goals[2]);
            if(Final.Wear<T.Last.Wear)T.Last=Final;
            if(Final.Good())T.Stage=EStage::Ruin;
        }
        switch(T.Stage)
        {
        case EStage::Clean:
            // In a rematch these are still the blows of the round before, so
            // the bodies it broke have to be back too.
            if(T.Last.Good())Probe(*Land,T.Goals[0],T.Blows[1],T.Last);
            if(!T.Last.Good())return;
            UE_LOG(LogTemp,Display,TEXT("Night rubble clean stamp=%u round=%d role=%s seed=%d panels=%d views=%d bodies=%d after=%d"),
                T.Stamp,T.Round,T.Role,T.Seed,T.Goals[0].Num(),T.Last.Views,T.Last.Bodies,T.Before);
            T.Stage=EStage::Burst;
            return;
        case EStage::Burst:
        case EStage::Ruin:
            if(!T.Last.Good() || T.Refused)
            {
                // The host has delivered every blow, so for it this is final.
                if(Host)Close(T,TEXT("strike"));
                return;
            }
            UE_LOG(LogTemp,Display,TEXT("Night rubble check stamp=%u round=%d role=%s stage=%s changed=%d partial=%d broken=%d digest=%08x"),
                T.Stamp,T.Round,T.Role,Label(T.Stage),T.Last.Partial+T.Last.Broken,T.Last.Partial,T.Last.Broken,T.Last.Digest);
            if(T.Stage==EStage::Burst)
            {
                T.Seen=true;
                T.Cursor=0;
                T.Due=Time+Rest;
                T.Stage=EStage::Ruin;
            }
            else
            {
                T.Since=Time;
                T.Stage=EStage::Hold;
            }
            return;
        case EStage::Hold:
        {
            const TCHAR* Fault=nullptr;
            if(!T.Last.Good())Fault=Fight?TEXT("late"):TEXT("drift");
            else if(Time-T.Since<Dwell)return;
            else
            {
                Probe(*Land,T.Goals[2],T.Blows[1],T.Last);
                if(!T.Last.Good())Fault=TEXT("solid");
            }
            Close(T,Fault);
            return;
        }
        default:
            return;
        }
    }
}

void ANightState::ExerciseRooms()
{
    if(NightRubble::Requested())NightRubble::Step(*this);
    if(!Island || !Island->Ready() || (Phase!=ENightPhase::Drop && Phase!=ENightPhase::Battle))return;
    auto& Land=*Island;
    auto& Plan=Land.Architecture;
    if(TrialRoom!=Match)
    {
        TrialRoom=Match;
        TrialSocket=SelectLoft(Land);
        TrialChest.Reset();
        TrialStep=0;
        TrialTick=0.;
        TrialReport=0;
        // The same wall must be intact for every game, even when a
        // different upstairs chest was chosen for the next drop.
        TrialWall=Plan.Panels.IndexOfByPredicate([](const FNightPanel& P)
        {
            return P.Type==ENightPart::Timber && P.Strength==160 && !P.Boxes.IsEmpty();
        });
        UE_LOG(LogTemp,Display,TEXT("Night site start stamp=%u pick=%d wall=%d panels=%d rooms=%d"),
            RoundStamp(),TrialSocket,TrialWall,Plan.Panels.Num(),Plan.Rooms.Num());
    }
    if(TrialReport==4 || TrialWall==INDEX_NONE || !Plan.Rooms.IsValidIndex(TrialSocket))return;
    const auto& Room=Plan.Rooms[TrialSocket];
    const int Floor=Room.Floor;
    const auto& Slab=Plan.Panels[Floor];
    const auto& Wall=Plan.Panels[TrialWall];
    const FVector Latch=Room.Foot+FVector(0,0,1);
    if(!TrialChest.IsValid())
        for(TActorIterator<ANightChest> It(GetWorld());It;++It)
            if(It->GetActorLocation().Equals(Latch,3.) && It->Closed()){TrialChest=*It;break;}
    auto* Box=TrialChest.Get();
    if(!Box)return;
    const double Now=FPlatformTime::Seconds();
    if(HasAuthority() && TrialStep<3 && TrialReport==TrialStep+1 && Now>=TrialTick)
    {
        if(TrialStep==1)
        {
            // Place a bot at a validated walking endpoint for one tick,
            // attempt a double open, then restore its exact flight transform.
            auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
            if(!Host || Host->Fighters.IsEmpty())return;
            auto* Guest=Host->Fighters.Last().Get();
            if(!IsValid(Guest) || Guest->Pilot || !Guest->Alive())return;
            FVector Stand=Room.Foot+Room.Facing.GetAxisX()*136.;
            double Best=FMath::Square(110.);
            for(const auto& Route:Plan.Walks)if(!Route.IsEmpty())
            {
                const double D=FVector::DistSquared(Room.Foot+Room.Facing.GetAxisX()*136.,Route.Last());
                if(D<Best){Stand=Route.Last();Best=D;}
            }
            const bool Flying=Guest->Gliding;
            const auto Saved=Guest->GetActorTransform();
            Guest->Gliding=false;
            Guest->SetActorLocation(Stand+FVector(0,0,90),false,nullptr,ETeleportType::TeleportPhysics);
            const int Before=Host->Items.Num();
            const bool First=Box->Open(Guest);
            const bool Second=Box->Open(Guest);
            const int Spawned=Host->Items.Num()-Before;
            Guest->SetActorTransform(Saved,false,nullptr,ETeleportType::TeleportPhysics);
            Guest->Gliding=Flying;
            UE_LOG(LogTemp,Display,TEXT("Night site loot stamp=%u first=%d second=%d drops=%d"),
                RoundStamp(),int(First),int(Second),Spawned);
        }
        else
        {
            Land.Strike(TrialWall,90,Land.Obstacles[Wall.Boxes[0]].Center,FVector::UpVector);
            if(Floor!=TrialWall)Land.Strike(Floor,TrialStep==0?27:Slab.Strength,Latch,FVector::UpVector);
        }
        ++TrialStep;
    }
    const bool Gone=TrialReport==3;
    const int Expected=Gone?0:(TrialReport?70:160);
    const int FloorHP=Gone?0:Slab.Strength-(TrialReport?(Floor==TrialWall?90:27):0);
    if(Wall.Remaining!=Expected || Slab.Remaining!=FloorHP || Box->Closed()!=(TrialReport<2))return;
    const double Drop=Latch.Z-Box->GetActorLocation().Z;
    if(Gone?Drop<64.:FMath::Abs(Drop)>4.)return;
    for(const auto* P:{&Wall,&Slab})
    {
        for(int Shape:P->Boxes)if(Land.Obstacles[Shape].Gone!=Gone)return;
        if(auto* Model=P->Model.Get())
        {
            if(Model->IsMeshSectionVisible(P->Section)==Gone)return;
            if(P->ClothSection!=INDEX_NONE && Model->IsMeshSectionVisible(P->ClothSection)==Gone)return;
        }
    }
    // Physical support is tested on the local instance, independently of
    // the replicated HP log and the panel visibility flag.
    FHitResult Hit;
    const bool Blocking=GetWorld()->LineTraceSingleByObjectType(Hit,Latch+FVector(0,0,9),
        Latch-FVector(0,0,14),FCollisionObjectQueryParams(ECC_WorldStatic),
        FCollisionQueryParams(SCENE_QUERY_STAT(VerifyRoom),false,Box));
    const bool Supported=Blocking && Land.Breakable(Hit)==Floor;
    if(Gone?Blocking:!Supported)return;
    if(TrialReport>0)
        for(int Id:{TrialWall,Floor})
            if(!Damage.Items.ContainsByPredicate([&](const FNightWear& W)
                {return W.Round==RoundStamp() && W.Panel()==Id && W.Health()==Plan.Panels[Id].Remaining;}))return;
    UE_LOG(LogTemp,Display,TEXT("Night site check stamp=%u phase=%d socket=%d wall=%d floor=%d closed=%d solid=%d drop=%.1f"),
        RoundStamp(),TrialReport,TrialSocket,Wall.Remaining,Slab.Remaining,int(Box->Closed()),int(Supported),Drop);
    TrialTick=Now+(TrialReport==0?2.4:1.6);
    ++TrialReport;
}
#endif
