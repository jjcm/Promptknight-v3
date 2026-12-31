// Optional full-island traversal under -NightRockChecks -NightRockIsland.
// Inspect both LODs of every streaming tile. Compare even the edges where
// the other side is using a different resolution from this one.
namespace NightScarps
{
static int SurveyIsland()
{
    constexpr int Across=NightReach::Grid/Side;
    static_assert(Across*Side==NightReach::Grid && Across%2==0);
    struct FEdge
    {
        TMap<FIntPoint,V> Shared;
        int NearCount=0,FarCount=0,Flipped=0,Invalid=0;
        double Reach=0.;
    };
    TArray<FEdge> Tiles;
    Tiles.SetNum(Across*Across);
    NightReach::Preload();
    ParallelFor(Across,[&](int Row)
    {
        for(int Col=0;Col<Across;++Col)
        {
            FEdge& Edge=Tiles[Row*Across+Col];
            const FIntPoint Key(Col-Across/2,Row-Across/2);
            for(bool Coarse:{false,true})
            {
                FSurvey Test;
                const auto Mesh=Build(Key,Coarse,&Test);
                (Coarse?Edge.FarCount:Edge.NearCount)=Mesh->I.Num()/3;
                Edge.Flipped+=Test.Inverted;
                Edge.Reach=FMath::Max(Edge.Reach,Test.Furthest);
                if(Test.Furthest>60.01 || Mesh->I.Num()%3)++Edge.Invalid;
                auto Finite=[](FLinearColor A)
                {
                    return FMath::IsFinite(A.R) && FMath::IsFinite(A.G) && FMath::IsFinite(A.B) && FMath::IsFinite(A.A);
                };
                for(int I=0;I<Mesh->P.Num();++I)
                    if(Mesh->P[I].ContainsNaN() || !Mesh->N[I].IsNormalized() || !Finite(Mesh->Colors[I]) ||
                       Mesh->UV[I].ContainsNaN())++Edge.Invalid;
                if(!Coarse)Edge.Shared=MoveTemp(Test.Rim);
                else
                {
                    if(Edge.Shared.Num()!=Test.Rim.Num())++Edge.Invalid;
                    for(const auto& Pair:Test.Rim)
                    {
                        const V* P=Edge.Shared.Find(Pair.Key);
                        if(!P || !P->Equals(Pair.Value,.001))++Edge.Invalid;
                    }
                }
            }
        }
    });
    int NearTotal=0,FarTotal=0,Touched=0,Folds=0,Pairs=0,Seams=0,Problems=0;
    double Reach=0.;
    for(int I=0;I<Tiles.Num();++I)
    {
        const FEdge& Edge=Tiles[I];
        NearTotal+=Edge.NearCount;
        FarTotal+=Edge.FarCount;
        Touched+=Edge.NearCount>0;
        Folds+=Edge.Flipped;
        Problems+=Edge.Invalid;
        Reach=FMath::Max(Reach,Edge.Reach);
        const int Faults=Seams;
        for(const auto& Pair:Edge.Shared)
        {
            auto Meet=[&](int Neighbor,FIntPoint Point)
            {
                const V* Other=Tiles[Neighbor].Shared.Find(Point);
                ++Pairs;
                if(!Other || !Other->Equals(Pair.Value,.001))++Seams;
            };
            if(Pair.Key.X==0 && I%Across)Meet(I-1,{Width,Pair.Key.Y});
            if(Pair.Key.X==Width && I%Across!=Across-1)Meet(I+1,{0,Pair.Key.Y});
            if(Pair.Key.Y==0 && I>=Across)Meet(I-Across,{Pair.Key.X,Width});
            if(Pair.Key.Y==Width && I+Across<Tiles.Num())Meet(I+Across,{Pair.Key.X,0});
        }
        if((Faults!=Seams || Edge.Flipped || Edge.Invalid) && Faults+Problems+Folds<20)
            UE_LOG(LogTemp,Display,TEXT("Rock tile %d %d seams %d folds %d invalid %d"),
                I%Across-Across/2,I/Across-Across/2,Seams-Faults,Edge.Flipped,Edge.Invalid);
    }
    UE_LOG(LogTemp,Display,TEXT("Island relief %d of %d tiles near %d far %d pairs %d seams %d inverted %d invalid %d reach %.2f cm"),
        Touched,Tiles.Num(),NearTotal,FarTotal,Pairs,Seams,Folds,Problems,Reach);
    return Seams+Folds+Problems+int(NearTotal<=FarTotal || Pairs==0);
}
}
