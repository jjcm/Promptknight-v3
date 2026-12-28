#include "NightChecks.h"
#if !UE_BUILD_SHIPPING
#include "NightAnimator.h"
#include "NightComposition.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Async/ParallelFor.h"

namespace NightChecks::Celebration
{
static FString Check(const FNightRig& Rig,int Shard,int Shards)
{
    // Include the full, non-looping gesture, the ease back to idle, and a
    // complete camera arc. Each point is driven by its actual vertex weights.
    constexpr double Hz=60.;
    const double Aspects[]={4./3.,1.6,16./9.,21./9.};
    constexpr int N=UE_ARRAY_COUNT(Aspects);
    FNightDrive D;
    FNightGround Stage;
    Stage.UsePlatform();
    D.Ground=&Stage;
    FNightAnimator Player;
    Player.Reset(Rig);
    FNightShape Surface;
    TArray<FTransform> Pose;
    FNightFrame Frame;
    FString CSV;
    for(int Tick=-28;Tick<1092;++Tick)
    {
        D.Win=Tick<0?-1.f:float(Tick/Hz);
        Player.Evaluate(Rig,D,1.f/Hz,Frame);
        if(Tick<0 || Tick%3 || (Tick/3)%Shards!=Shard)continue;
        const double Age=Tick/Hz;
        Pose.Reset();
        for(int J=0;J<Rig.Rest.Num();++J)
        {
            const int Parent=Rig.Parents[J];
            FTransform Local(FQuat(Frame.Rotations[J]),FVector(Parent<0?Frame.Root:Rig.Rest[J]-Rig.Rest[Parent]));
            Pose.Add(Parent<0?Local:Local*Pose[Parent]);
        }
        Surface.Update(Rig.Surface,Pose);
        const double Half=FMath::Tan(.5*FMath::DegreesToRadians(FNightVictory::Lens))/(16./9.);
        const auto View=FNightComposition(Rig,Age,16./9.).Angle.Quaternion();
        FVector Eyes[N];
        FBox2D Bounds[N];
        for(int I=0;I<N;++I)
        {
            Eyes[I]=View.UnrotateVector(FNightComposition(Rig,Age,Aspects[I]).Eye);
            Bounds[I]=FBox2D(ForceInit);
        }
        double Low=1.e5,High=-1.e5,Near=1.e6;
        const int Count=Rig.Surface.Vertices.Num();
        for(int K=0;K<Count;++K)
        {
            const FVector W=Surface.Vertex(K,Rig.Surface,Rig.Rest);
            Low=FMath::Min(Low,W.Z);
            High=FMath::Max(High,W.Z);
            const FVector A=View.UnrotateVector(W);
            for(int I=0;I<N;++I)
            {
                const FVector P=A-Eyes[I];
                const double Size=.5/(Half*FMath::Max(.1,P.X));
                Bounds[I]+=FVector2D(.5+P.Y*(Size/Aspects[I]),.5-P.Z*Size);
                Near=FMath::Min(Near,P.X);
            }
        }
        for(int I=0;I<N;++I)
        {
            const auto& B=Bounds[I];
            // The results UI is letterboxed around its 1600 x 900 design.
            const double Edge=.5-(.5-579./1600.)*FMath::Min(1.,16./9./Aspects[I]);
            CSV.Appendf(TEXT("%s,%.4f,%.4f,%.5f,%.6f,%.6f,%.6f,%.6f,%.4f,%.4f,%.3f,%d"),
                *Rig.Id,Age,Aspects[I],Rig.Victory.Duration,B.Min.X-Edge,1.-B.Max.X,
                B.Min.Y,1.-B.Max.Y,Low,High,Near,Count);
            CSV+=LINE_TERMINATOR;
        }
    }
    return CSV;
}
}

bool NightChecks::Victory(UWorld* World,const TArray<FString>& Keys,const FString& Report)
{
    FString Table=TEXT("actor,at,ratio,gesture,card,right,top,bottom,low,high,near,vertices");
    Table+=LINE_TERMINATOR;
    auto* Wardrobe=World->GetSubsystem<UWardrobe>();
    for(auto& Key:Keys)
    {
        auto Rig=Wardrobe->Load(Key);
        if(!Rig)return false;
        constexpr int Tasks=8;
        FString Blocks[Tasks];
        ParallelFor(Tasks,[&](int Task){Blocks[Task]=Celebration::Check(*Rig,Task,Tasks);});
        for(auto& B:Blocks)Table+=B;
        UE_LOG(LogTemp,Display,TEXT("Night victory %s"),*Key);
    }
    return FFileHelper::SaveStringToFile(Table,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
                                         FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
#endif
