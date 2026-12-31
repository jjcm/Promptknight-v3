#include "NightDestinations.h"
#include "NightAtlas.h"
#include "NightRules.h"

const NightDestinations::FWallRun* NightDestinations::NextWall(const ANightIsland& Land,int* Panel)
{
    static const FWallRun Runs[]={
        {{-66410.26,65078.36},-67.12729,1},
        {{114652.16,23341.13},34.35549,2},
        {{69934.74,-3756.55},-132.03336,3},
        {{2395.42,-11233.57},124.12324,4}
    };
    for(const FWallRun& Run:Runs)
    {
        const FVector2D Mark=Run.Mark();
        // Keep destroyed boxes in the nearest search. Otherwise a beam
        // behind a broken wall could become the next run's target.
        int Best=INDEX_NONE;
        double Near=80.*80.;
        for(const auto& Box:Land.Obstacles)
        {
            if(Box.Panel==INDEX_NONE)continue;
            const double Distance=FVector2D::DistSquared(FVector2D(Box.Center),Mark);
            if(Distance>=Near)continue;
            const auto& Target=Land.Architecture.Panels[Box.Panel];
            if(Target.Type!=ENightPart::Timber || Target.Paving || Target.Wild || Target.Bedrock)continue;
            Best=Box.Panel;
            Near=Distance;
        }
        if(!Land.Architecture.IsLive(Best))continue;
        if(Panel)*Panel=Best;
        return &Run;
    }
    if(Panel)*Panel=INDEX_NONE;
    return nullptr;
}

namespace NightDestinations
{
    const TCHAR* Name(int Kind,int Edition)
    {
        static const TCHAR* Forts[]={
            TEXT("Emberhall"),TEXT("Frosthorn"),TEXT("Rainspire"),TEXT("Coppergate"),
            TEXT("Miraj"),TEXT("Barley Abbey"),TEXT("Opalguard"),TEXT("Bayou Fort")};
        static const TCHAR* Heights[]={
            TEXT("Ribbon Gorge"),TEXT("Icebell Falls"),TEXT("Petal Warden"),TEXT("Maple Quarry"),
            TEXT("Wrung Arch"),TEXT("Leviathan"),TEXT("Prism Pier"),TEXT("Drowned Coil")};
        static const TCHAR* Outliers[]={
            TEXT("Tea Crag"),TEXT("Bent Horn"),TEXT("Warden's Hand"),TEXT("Ochre Bluff"),
            TEXT("Breaker"),TEXT("Listening Stone"),TEXT("Salt Geode"),TEXT("Hatchling Pool")};
        static const TCHAR* Shops[]={
            TEXT("Tea Kettle"),TEXT("Chalet Club"),TEXT("Frond House"),TEXT("Bonbon"),
            TEXT("Cobalt Pottery"),TEXT("Thresh Bakery"),TEXT("Cutglass"),TEXT("Firefly Inn")};
        if(Kind>=40 && Kind<48)return Forts[Kind-40];
        if(Kind>=50 && Kind<58)return Edition?Outliers[Kind-50]:Heights[Kind-50];
        if(Kind>=60 && Kind<68)return Shops[Kind-60];
        if(Kind==68)return TEXT("Grand Sunspire");
        return nullptr;
    }

    const TArray<FNightPlace>& Districts()
    {
        static const auto Places=[]()
        {
            auto Destinations=ANightIsland::Places();
            // Group in biome order regardless of the order of plots in the file.
            for(int Kind=40;Kind<48;++Kind)
                for(const auto& Lot:NightReach::Lots())
                    if(Lot.Kind==Kind)Destinations.Add({FVector2D(Lot.Origin),Lot.Radius,float(Lot.Origin.Z),Name(Kind,0)});
            for(const auto& Lot:NightReach::Lots())
                if(Lot.Kind==68)Destinations.Add({FVector2D(Lot.Origin),Lot.Radius,float(Lot.Origin.Z),Name(68,0)});
            return Destinations;
        }();
        return Places;
    }

    constexpr int LotBase=1024;

    FString LootArea(FVector Here)
    {
        int Label=INDEX_NONE;
        FString Area=At(Here,&Label);
        // Three branches share each shop sign. Allow separate rows by lot.
        if(Label>=LotBase && NightReach::Lots()[Label-LotBase].Kind>=60 &&
           NightReach::Lots()[Label-LotBase].Kind<68)
            Area+=FString::Printf(TEXT(" %d"),Label-LotBase);
        return Area;
    }

    // Use the same local names in the magnifying glass and under the
    // compass. The wider biome titles still describe the space between.
    FString At(FVector Here,int* Label)
    {
        const int Previous=Label?*Label:INDEX_NONE;
        const auto& Lots=NightReach::Lots();
        for(int I=0;I<Lots.Num();++I)
        {
            const auto& Lot=Lots[I];
            const int Kind=Lot.Kind;
            if(Kind<40 || Kind>68)continue;
            const double Fringe=Kind<48?4400.:Kind<58?2000.:890.;
            const double Reach=Lot.Radius+Fringe+(Previous==I+LotBase?400.:0.);
            if(FVector::DistSquared2D(Here,Lot.Origin)>=Reach*Reach)continue;
            if(const TCHAR* Title=Name(Kind,Lot.Edition))
            {
                if(Label)*Label=LotBase+I;
                return Title;
            }
        }
        return ANightIsland::NameAt(Here,Label);
    }

    static TArray<int> DrawSites(int32 Seed,int Fanout)
    {
        const int Towns=ANightIsland::Places().Num();
        const int Count=Districts().Num();
        check(Towns>=5 && Count>=Towns);
        FRandomStream Routes(Seed^0x5721799a);
        // The first five include two or three landmark districts (the
        // eight citadels and the Sunspire) at their share of the total.
        const float Expected=5.f*(Count-Towns)/Count;
        const int Forts=FMath::Min(Count-Towns,FMath::FloorToInt(Expected+Routes.FRand()));
        TArray<int> Draw,Result;
        for(int I=0;I<Count;++I)Draw.Add(I);
        auto Choose=[&](int Start,int End,int Need)
        {
            for(int I=Start;I<Start+Need;++I)
            {
                Draw.Swap(I,Routes.RandRange(I,End-1));
                Result.Add(Draw[I]);
            }
        };
        Choose(0,Towns,5-Forts);
        Choose(Towns,Count,Forts);
        for(int I=0;I<4;++I)Result.Swap(I,Routes.RandRange(I,4));
        // Continue the stream after the leading five are fixed. A second
        // stream seeded by XOR with the same match ID biased seat 11.
        if(Fanout>5)
        {
            Draw.RemoveAll([&](int Site){return Result.Contains(Site);});
            const int Extra=FMath::Min(Fanout-5,Draw.Num());
            for(int I=0;I<Extra;++I)
            {
                Draw.Swap(I,Routes.RandRange(I,Draw.Num()-1));
                Result.Add(Draw[I]);
            }
        }
        return Result;
    }

    TArray<int> Flights(int32 Seed)
    {
        int Fanout=Districts().Num();
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))
            FParse::Value(FCommandLine::Get(),TEXT("NightFans="),Fanout);
#endif
        return DrawSites(Seed,Fanout);
    }

    TArray<FVector2D> Landings(int32 Seed,TConstArrayView<FNightChestSocket> Rooms,
                               TConstArrayView<int> Stocked)
    {
        const auto& Towns=Districts();
        TArray<FVector2D> Centers;
        Centers.Reserve(NightRules::FieldSize);
        for(int Index:Flights(Seed))Centers.Add(Towns[Index].At);
#if !UE_BUILD_SHIPPING
        // Preserve the focused warm-start/performance tests.
        if(Centers.Num()!=Towns.Num())return Centers;
#endif
        struct FCandidate {FVector2D At; double Gap,Weight;};
        TArray<FCandidate> Sites;
        Sites.Reserve(Stocked.Num());
        FRandomStream Routes(Seed^0x358a6bdf);
        // Favor quieter houses, camps and remote stores. A compound with
        // twenty stocked rooms should not attract twenty arrival lanes.
        for(int Index:Stocked)
        {
            if(!Rooms.IsValidIndex(Index))continue;
            const FVector2D Spot(Rooms[Index].Foot);
            if(!NightRules::CanMark(Spot) || Spot.SizeSquared()>FMath::Square(double(NightRules::Arena)))continue;
            double Gap=MAX_dbl;
            for(const auto& Town:Centers)Gap=FMath::Min(Gap,FVector2D::DistSquared(Spot,Town));
            if(Gap<FMath::Square(11500.) || ANightIsland::Height(Spot.X,Spot.Y)<=55.)continue;
            Sites.Add({Spot,Gap,Routes.FRandRange(.52f,1.f)});
        }
        // Update each nearest distance only for the newly added center.
        // A separate match-seeded draw varies which satellite gets a lane.
        while(Centers.Num()<NightRules::FieldSize && !Sites.IsEmpty())
        {
            double Best=0.;
            int Pick=INDEX_NONE;
            for(int I=0;I<Sites.Num();++I)
            {
                const auto& Candidate=Sites[I];
                const double Score=Candidate.Gap*Candidate.Weight;
                if(Candidate.Gap>=FMath::Square(11500.) && Score>Best){Best=Score;Pick=I;}
            }
            if(Pick==INDEX_NONE)break;
            const FVector2D Site=Sites[Pick].At;
            Sites.RemoveAtSwap(Pick,1,EAllowShrinking::No);
            Centers.Add(Site);
            for(auto& Other:Sites)Other.Gap=FMath::Min(Other.Gap,FVector2D::DistSquared(Site,Other.At));
        }
        // Shuffle after selection, giving people and bots the same chance
        // at a major town. No extra map icons, loot or network payload.
        for(int I=Centers.Num()-1;I>0;--I)Centers.Swap(I,Routes.RandRange(0,I));
        return Centers;
    }

#if !UE_BUILD_SHIPPING
    bool Survey()
    {
        const auto& All=Districts();
        const int Towns=ANightIsland::Places().Num();
        if(All.Num()!=19 || Towns!=10)return false;
        int Names=0;
        for(const auto& Lot:NightReach::Lots())
            if(const TCHAR* Expect=Name(Lot.Kind,Lot.Edition))
            {
                int Stamp=-1;
                if(At(Lot.Origin)!=Expect || At(Lot.Origin,&Stamp)!=Expect ||
                   At(Lot.Origin,&Stamp)!=Expect || Stamp<1024)return false;
                ++Names;
            }
        if(Names!=49)return false;
        for(const auto& Town:All)
            if(At(FVector(Town.At,0.))!=Town.Name)return false;
        constexpr int Trials=16384;
        TArray<int> Open,First,Seats;
        Seats.Init(0,All.Num()*NightRules::HumanSlots);
        Open.Init(0,All.Num());
        First.Init(0,All.Num());
        double Nearest=1.e7;
        int Three=0;
        for(int K=0;K<Trials;++K)
        {
            const auto Picks=Flights(K);
            if(Picks.Num()!=All.Num() || Picks!=Flights(K))return false;
            for(int Seat=0;Seat<NightRules::HumanSlots;++Seat)
                ++Seats[Seat*All.Num()+Picks[Seat%Picks.Num()]];
            const auto Lead=DrawSites(K,5);
            int Count=0;
            for(int I=0;I<Picks.Num();++I)
            {
                if(!All.IsValidIndex(Picks[I]))return false;
                ++Open[Picks[I]];
                if(I==0)++First[Picks[I]];
                if(I<Lead.Num())
                {
                    if(Lead[I]!=Picks[I])return false;
                    Count+=Picks[I]>=Towns;
                }
                for(int J=0;J<I;++J)
                {
                    if(Picks[J]==Picks[I])return false;
                    Nearest=FMath::Min(Nearest,(All[Picks[J]].At-All[Picks[I]].At).Size());
                }
            }
            if(Count!=2 && Count!=3)return false;
            if(Count==3)++Three;
        }
        FString Report=TEXT("id,place,fort,x,y,z,first,flights\n");
        for(int J=0;J<All.Num();++J)
        {
            const auto& A=All[J];
            Report.Appendf(TEXT("%d,%s,%d,%.2f,%.2f,%.2f,%d,%d\n"),J,A.Name,int(J>=Towns),A.At.X,A.At.Y,A.Floor,First[J],Open[J]);
            const float Target=float(Trials)/All.Num();
            for(int Seat=0;Seat<NightRules::HumanSlots;++Seat)
            {
                const int Frequency=Seats[Seat*All.Num()+J];
                if(Frequency<.75f*Target || Frequency>1.25f*Target)
                {
                    UE_LOG(LogTemp,Error,TEXT("Night flights seat %d reached %s %d times, expected about %.1f"),Seat+1,A.Name,Frequency,Target);
                    return false;
                }
            }
            if(First[J]<.75f*Target || First[J]>1.25f*Target || Open[J]!=Trials)
            {
                UE_LOG(LogTemp,Error,TEXT("Night uneven takeoff %s, first %d, any %d"),A.Name,First[J],Open[J]);
                return false;
            }
        }
        FString Tag=TEXT("Flights");
        FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Tag);
        if(!FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/(Tag+TEXT("-flights.csv")))))return false;
        UE_LOG(LogTemp,Display,TEXT("Night flights. %d seeds, %d districts, %d with three leading forts, %d place names, %.2f m minimum separation"),Trials,All.Num(),Three,Names,.01*Nearest);
        const double TargetThree=Trials*(5.*(All.Num()-Towns)/All.Num()-2.);
        return Nearest>=29000. && FMath::Abs(Three-TargetThree)<.04*Trials;
    }
#endif
}
