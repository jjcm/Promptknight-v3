#include "NightChecks.h"
#if !UE_BUILD_SHIPPING
#include "NightAtlas.h"
#include "NightIsland.h"
#include "NightMode.h"
#include "NightRules.h"
#include "NightSupply.h"
#include "Performer.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

// -NightCheck -NightTrails -NightPathAudit -NightOut=<key>
// Breaks every gate, work and sign along the paths with the game's own blow.
// It looks for what an intact island cannot show: parts that hang in the air,
// bodies that stay behind, and loot that lies on nothing. A headless run knows
// only the solid boxes. A rendered run also checks which panels are drawn.
namespace NightChecks::PathAudit
{
using V=FVector;
using V2=FVector2D;
// All in cm. The banks of a gate stand 620 from the middle of the path, closer
// than any solid on a beach. Parts of one piece begin within 1410 of the part
// before, and the next piece begins beyond 2270. Worked out by hand, the widest
// gap between a part and its support is about 32, from a kettle to its arm.
constexpr double Roadside=690.,Apart=1900.,Cord=45.,Nowhere=9999.;
// The plan asks for 24 works and 46 signs. With far fewer, the audit has lost
// the trails and must not pass.
constexpr int Fewest=40;

struct FPiece
{
    TArray<int> Panels;
    V At=V::ZeroVector;
    double Widest=0.;
    int Boxes=0,Roots=0,Issues=0;
};

// Height of a box's lowest corner above the land. It is negative if dug in.
static double Lift(const FNightBlock& B)
{
    double Least=Nowhere;
    for(int K=0;K<8;++K)
    {
        const V P=B.Center+B.Rotation.RotateVector(B.Extent*V((K&1)?1.:-1.,(K&2)?1.:-1.,(K&4)?1.:-1.));
        Least=FMath::Min(Least,P.Z-ANightIsland::Height(P.X,P.Y));
    }
    return Least;
}

// Free space between two boxes along their separating axes. From corner to
// corner this can be less than the true distance, but it is never more.
static double Gap(const FNightBlock& A,const FNightBlock& B)
{
    const V X[]={A.Rotation.GetAxisX(),A.Rotation.GetAxisY(),A.Rotation.GetAxisZ()};
    const V Y[]={B.Rotation.GetAxisX(),B.Rotation.GetAxisY(),B.Rotation.GetAxisZ()};
    const V Between=B.Center-A.Center;
    double Most=0.;
    auto Try=[&](V Axis)
    {
        if(!Axis.Normalize(1.e-6))return;
        double Room=FMath::Abs(Between|Axis);
        for(int K=0;K<3;++K)Room-=FMath::Abs(X[K]|Axis)*A.Extent[K]+FMath::Abs(Y[K]|Axis)*B.Extent[K];
        Most=FMath::Max(Most,Room);
    };
    Try(Between);
    for(int I=0;I<3;++I)
    {
        Try(X[I]);
        Try(Y[I]);
        for(int J=0;J<3;++J)Try(X[I]^Y[J]);
    }
    return Most;
}

// Walk from a support to every box of a panel, always to the nearest one next,
// and return the longest step. A panel without a support starts in the ground.
static double Bridge(const ANightIsland& Land,int Id,int Support)
{
    const auto& Own=Land.Architecture.Panels[Id].Boxes;
    TArray<double> Near;
    for(int Box:Own)
    {
        const FNightBlock& B=Land.Obstacles[Box];
        double Least=Nowhere;
        if(Support==INDEX_NONE)
        {
            if(Lift(B)<=1.)Least=0.;
        }
        else for(int Base:Land.Architecture.Panels[Support].Boxes)Least=FMath::Min(Least,Gap(B,Land.Obstacles[Base]));
        Near.Add(Least);
    }
    double Longest=0.;
    for(int Step=0;Step<Own.Num();++Step)
    {
        int Next=INDEX_NONE;
        for(int K=0;K<Near.Num();++K)
            if(Near[K]>=0. && (Next==INDEX_NONE || Near[K]<Near[Next]))Next=K;
        Longest=FMath::Max(Longest,Near[Next]);
        Near[Next]=-1.;
        for(int K=0;K<Near.Num();++K)
            if(Near[K]>0.)Near[K]=FMath::Min(Near[K],Gap(Land.Obstacles[Own[Next]],Land.Obstacles[Own[K]]));
    }
    return Longest;
}

// The middle of a box's highest face, and the way that face looks.
static V Crown(const FNightBlock& B,V& Out)
{
    const V Axes[]={B.Rotation.GetAxisX(),B.Rotation.GetAxisY(),B.Rotation.GetAxisZ()};
    int Up=0;
    for(int K=1;K<3;++K)
        if(FMath::Abs(Axes[K].Z)*B.Extent[K]>FMath::Abs(Axes[Up].Z)*B.Extent[Up])Up=K;
    Out=Axes[Up]*(Axes[Up].Z<0.?-1.:1.);
    return B.Center+Out*B.Extent[Up];
}

static bool Run(UWorld* World,const FString& Report)
{
    auto* Mode=World->GetAuthGameMode<ANightMode>();
    auto* State=World->GetGameState<ANightState>();
    if(!Mode || !State)return false;
    State->Phase=ENightPhase::Battle;
    State->Match=TEXT("PathAudit");
    State->Seed=4259;
    auto* Land=State->Prepare();
    if(!Land || !Land->Ready())return false;
    const double Began=FPlatformTime::Seconds();
    const auto& A=Land->Architecture;
    const auto& Blocks=Land->Obstacles;

    // Trails are laid after all plants and beaches, gates first. A cord has no
    // box of its own and belongs to the piece that was just built.
    TArray<FPiece> Pieces;
    V Last=V::ZeroVector;
    const int Planted=A.Panels.FindLastByPredicate([](const FNightPanel& Plant){return Plant.Wild;});
    for(int Id=Planted+1;Planted!=INDEX_NONE && Id<A.Panels.Num();++Id)
    {
        const FNightPanel& P=A.Panels[Id];
        if(P.Paving)continue;
        if(Pieces.IsEmpty() && !P.Boxes.ContainsByPredicate([&](int Box)
            {return NightReach::Trail(V2(Blocks[Box].Center))<Roadside;}))continue;
        if(P.Boxes.Num())
        {
            const V Here=Blocks[P.Boxes[0]].Center;
            if(Pieces.IsEmpty() || V::Dist2D(Here,Last)>Apart)Pieces.AddDefaulted_GetRef().At=Here;
            Last=Here;
        }
        Pieces.Last().Panels.Add(Id);
        Pieces.Last().Boxes+=P.Boxes.Num();
    }
    if(Pieces.Num()<Fewest)
    {
        UE_LOG(LogTemp,Warning,TEXT("Path audit found only %d pieces along the paths."),Pieces.Num());
        return false;
    }

    int Issues=0,Blows=0,Probes=0,Supplies=0;
    auto Fault=[&](FPiece& Piece,int Id,const FString& What)
    {
        ++Piece.Issues;
        if(++Issues>40)return;
        const auto& Own=A.Panels[Id].Boxes;
        const V Spot=Own.Num()?Blocks[Own[0]].Center:Piece.At;
        UE_LOG(LogTemp,Warning,TEXT("Path audit. Piece %d, panel %d at %.0f, %.0f, %.0f %s."),
            int(&Piece-Pieces.GetData())+1,Id,Spot.X,Spot.Y,Spot.Z,*What);
    };

    const FCollisionQueryParams Query(SCENE_QUERY_STAT(NightPathAudit),false);
    const FCollisionObjectQueryParams Fixed(ECC_WorldStatic);
    const FCollisionShape Body=FCollisionShape::MakeCapsule(38,88);
    TSet<int> Struck;
    TArray<TPair<int,ANightSupply*>> Loot;
    // What still stands must have a support, a body and its paint. What fell
    // must have lost them all.
    auto Inspect=[&](FPiece& Piece)
    {
        for(int Id:Piece.Panels)
        {
            const FNightPanel& P=A.Panels[Id];
            const bool Live=A.IsLive(Id),Held=!Struck.Contains(Id) && A.Standing(Id);
            if(Live!=Held)Fault(Piece,Id,Live?TEXT("stands without a support"):TEXT("fell while its support stands"));
            auto* Model=P.Model.Get();
            if(Model && (Model->IsMeshSectionVisible(P.Section)!=Live ||
                (P.ClothSection!=INDEX_NONE && Model->IsMeshSectionVisible(P.ClothSection)!=Live)))
                Fault(Piece,Id,Live?TEXT("is solid but not drawn"):TEXT("is still drawn after it fell"));
            int Wrong=0;
            for(int Box:P.Boxes)
            {
                // Shoot through the highest face. Another live panel may cover
                // it. A face level with the land would only find the ground.
                const FNightBlock& B=Blocks[Box];
                V Out=V::UpVector;
                const V Top=Crown(B,Out);
                bool Right=B.Gone!=Live;
                if(FMath::Abs(Top.Z-ANightIsland::Height(Top.X,Top.Y))>8.)
                {
                    FHitResult Hit;
                    const bool Solid=World->LineTraceSingleByChannel(Hit,Top+Out*3.,Top-Out*3.,ECC_Pawn,Query);
                    const bool Known=Solid && Land->Breakable(Hit)!=INDEX_NONE;
                    if(Live?!Known:Solid!=Known)Right=false;
                    ++Probes;
                }
                if(!Right)++Wrong;
            }
            if(Wrong)Fault(Piece,Id,FString::Printf(TEXT("%s %d of its boxes"),Live?TEXT("has no body for"):TEXT("fell but left a body for"),Wrong));
        }
        for(const auto& Drop:Loot)
        {
            const V Spot=Drop.Value->GetActorLocation();
            FHitResult Floor;
            if(!World->LineTraceSingleByObjectType(Floor,Spot+V(0,0,5),Spot-V(0,0,10),Fixed,Query))
                Fault(Piece,Drop.Key,TEXT("left its loot hanging in the air"));
        }
    };

    for(FPiece& Piece:Pieces)
    {
        for(int Id:Piece.Panels)
        {
            // Supports are alternatives, so each one has to carry it all. A
            // part that was never given a support counts as a root.
            const FNightPanel& P=A.Panels[Id];
            if(P.Supports.IsEmpty())
            {
                const double Step=Bridge(*Land,Id,INDEX_NONE);
                Piece.Widest=FMath::Max(Piece.Widest,Step);
                ++Piece.Roots;
                if(Step>Cord)Fault(Piece,Id,TEXT("has no support, and the ground does not carry all of it"));
            }
            for(int Support:P.Supports)
            {
                if(!Piece.Panels.Contains(Support)){Fault(Piece,Id,TEXT("rests on another piece"));continue;}
                const double Step=Bridge(*Land,Id,Support);
                Piece.Widest=FMath::Max(Piece.Widest,Step);
                if(Step>Cord)Fault(Piece,Id,FString::Printf(TEXT("is %.0f cm away from its support"),Step));
            }
            // Loot can lie wherever a fighter can stand. One each will do.
            for(int Box:P.Boxes)
            {
                const V Middle=Blocks[Box].Center;
                FHitResult Hit;
                if(!World->LineTraceSingleByObjectType(Hit,Middle+V(0,0,1500),Middle,Fixed,Query) ||
                    Hit.ImpactNormal.Z<.7 || Land->Breakable(Hit)!=Id)continue;
                if(auto* Item=Mode->TestParcel(Hit.ImpactPoint,NightRules::Ammo)){Loot.Emplace(Id,Item);++Supplies;}
                break;
            }
        }
        Inspect(Piece);
        for(int Id:Piece.Panels)
        {
            const FNightPanel& P=A.Panels[Id];
            if(P.Supports.Num() || P.Boxes.IsEmpty())continue;
            const FNightBlock& B=Blocks[P.Boxes[0]];
            Struck.Add(Id);
            ++Blows;
            if(!Land->Strike(Id,P.Strength,B.Center,B.Rotation.GetAxisX()))Fault(Piece,Id,TEXT("cannot be broken"));
            Inspect(Piece);
        }
        // With all roots gone, a fighter can walk where the piece stood.
        for(int Id:Piece.Panels)
        {
            if(A.IsLive(Id))Fault(Piece,Id,TEXT("outlives the roots of its piece"));
            else if(A.Panels[Id].Boxes.ContainsByPredicate([&](int Box)
            {
                const FNightBlock& B=Blocks[Box];
                return Lift(B)<178. && World->OverlapBlockingTestByChannel(ANightIsland::At(B.Center.X,B.Center.Y,108.),
                    FQuat::Identity,ECC_Pawn,Body,Query);
            }))Fault(Piece,Id,TEXT("still leaves no room to walk"));
        }
        for(const auto& Drop:Loot)
        {
            Mode->Items.RemoveSingleSwap(Drop.Value);
            Drop.Value->Destroy();
        }
        Loot.Reset();
    }

    // Nothing else may fall along with the trails. A rematch mends them all.
    int Fallen=0,Parts=0,Boxes=0;
    double Widest=0.;
    for(const FNightPanel& P:A.Panels)if(P.Remaining<=0)++Fallen;
    for(const FPiece& Piece:Pieces)Parts+=Piece.Panels.Num();
    if(Fallen!=Parts || !Supplies)
    {
        ++Issues;
        UE_LOG(LogTemp,Warning,TEXT("Path audit. %d panels fell on the island, and the trails have %d. %d supplies lay on them."),Fallen,Parts,Supplies);
    }
    Land->Restore();
    State->Damage.Clear();
    Struck.Reset();
    FString CSV=TEXT("piece,region,x,y,z,panels,boxes,roots,widest_gap_cm,issues\n");
    for(FPiece& Piece:Pieces)
    {
        Inspect(Piece);
        for(int Id:Piece.Panels)
            if(A.Panels[Id].Remaining!=A.Panels[Id].Strength)Fault(Piece,Id,TEXT("is not whole again after a rematch"));
        Boxes+=Piece.Boxes;
        Widest=FMath::Max(Widest,Piece.Widest);
        CSV+=FString::Printf(TEXT("%d,%s,%.0f,%.0f,%.0f,%d,%d,%d,%.1f,%d\n"),int(&Piece-Pieces.GetData())+1,
            NightReach::Region(NightReach::Climate(V2(Piece.At)).Region()),Piece.At.X,Piece.At.Y,Piece.At.Z,
            Piece.Panels.Num(),Piece.Boxes,Piece.Roots,Piece.Widest,Piece.Issues);
    }
    // Compare the pieces, panels and boxes with the totals that LayTrails logs.
    UE_LOG(LogTemp,Display,TEXT("Night path audit. %d pieces, %d panels, %d boxes. %d blows, %d probes, %d supplies. Widest gap %.1f cm. %d issues in %.0f ms."),
        Pieces.Num(),A.Panels.Num()-Pieces[0].Panels[0],Boxes,Blows,Probes,Supplies,Widest,Issues,1000.*(FPlatformTime::Seconds()-Began));
    return FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && !Issues;
}
}

bool NightChecks::Trails(UWorld* World,const TArray<FString>& Keys,const FString& Report)
{
    if(!UWardrobe::IsKey(Report))return false;
    if(FParse::Param(FCommandLine::Get(),TEXT("NightPathAudit")))return PathAudit::Run(World,Report);
    AActor* Stage=World->SpawnActor<AActor>();
    auto* Player=NewObject<UPerformer>(Stage);
    Stage->SetRootComponent(Player);
    Player->RegisterComponent();
    Player->SetWorldLocationAndRotation(FVector(-491.8,893.4,451.5),FRotator(0.,55.6,0.));
    FString CSV=TEXT("skin,clip,poses,marks,samples,max_joint_cm,max_muzzle_cm\n");
    bool Good=true;
    int Total=0;
    for(const auto& Key:Keys)
    {
        if(!Player->Dress(Key))return false;
        auto& Rig=*Player->Rig;
        TArray<FName> Clips;
        Rig.Tracks.GetKeys(Clips);
        Clips.Sort(FNameLexicalLess());
        Clips.Add(TEXT("drive"));
        TArray<TArray<FVector>> History;
        History.SetNum(Rig.Names.Num()+1);
        for(FName Clip:Clips)
        {
            const auto* Take=Rig.Find(Clip);
            const bool Test=Clip=="drive";
            const float Cycle=Test?12.f:Take->Duration;
            double MaxJoint=0,MaxMuzzle=0;
            int Samples=0,Markers=0;
            auto Queue=[&](float Time)
            {
                if(Test)Player->Rehearse(3,Time);
                else Player->Pose(Clip,Time/Cycle);
            };
            // Deliberately go through a late pose, a loop seam or a partial
            // take near zero, then back to a new subframe. Read every joint
            // in the skeletal mesh and the muzzle after direct playback.
            for(float Percent:{.70187f,.00913f,.45743f})
            {
                const float Now=Percent*Cycle;
                Queue(Now);
                Markers=Rig.Names.Num()+(Player->PropId()>=0);
                for(int I=0;I<Markers;++I)
                {
                    int K=I==Rig.Names.Num()?-2:I;
                    if(!Player->JointTrail(K,Clip,Now,Cycle,History[I]))return false;
                    if(History[I].IsEmpty() || History[I].Num()>21 ||
                        (I && History[I].Num()!=History[0].Num()))return false;
                }
                for(int J=0;J<History[0].Num();++J)
                {
                    const float Past=Now-J/60.f;
                    if(Past<0 && (!Take || !Take->Loop))return false;
                    Queue(Past);
                    const FTransform Xform=Player->GetComponentTransform();
                    for(int I=0;I<Markers;++I)
                    {
                        const bool Tip=I==Rig.Names.Num();
                        const FVector At=Tip?Player->Muzzle():Player->Center(Rig.Names[I]);
                        const double Dist=(At-Xform.TransformPosition(History[I][J])).Size();
                        if(!FMath::IsFinite(Dist))return false;
                        if(Tip)MaxMuzzle=FMath::Max(MaxMuzzle,Dist);
                        else MaxJoint=FMath::Max(MaxJoint,Dist);
                        ++Samples;
                    }
                }
            }
            Total+=Samples;
            CSV+=FString::Printf(TEXT("%s,%s,3,%d,%d,%.7f,%.7f\n"),
                *Key,*Clip.ToString(),Markers,Samples,MaxJoint,MaxMuzzle);
            Good&=MaxJoint<.015 && MaxMuzzle<.015;
        }
    }
    Stage->Destroy();
    UE_LOG(LogTemp,Display,TEXT("Night trails %d checks, result %d"),Total,int(Good));
    return FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Good;
}
#endif
