#include "NightScarps.h"
#include "NightRockFace.h"
#include "NightAtlas.h"
#include "NightIsland.h"
#include "Async/Async.h"
#include "Engine/World.h"
#include "Math/RotationMatrix.h"

namespace NightScarps
{
using namespace Reef;
using FP=FVector2D;
using Piece=TSharedPtr<FReefMesh,ESPMode::ThreadSafe>;
constexpr double Span=NightReach::Pitch*6.;
constexpr double Close=4780.,Far=14300.;
constexpr int Around=7;

using Artist=void(*)(FReefMesh&,const ShoalArt::FRockFace&);
static constexpr Artist Artists[8]={
    ShoalArt::TeaFace,ShoalArt::SnowFace,ShoalArt::BloomFace,ShoalArt::MapleFace,
    ShoalArt::DuneFace,nullptr,nullptr,ShoalArt::MarshFace};

// A heightfield can change its pitch sharply halfway across the rock.
// Warp a small cage toward the actual collision triangles along the face
// normal. Preserve the carved depth, the rooted backs and the silhouette.
// The same cage applies to both distances and all texture seams.
struct FCage
{
    static constexpr int Steps=6;
    V Origin,Across,Up,Out;
    double Offset[Steps+1][Steps+1];
    double DX,DY;
    FCage(V At,V Normal,const ShoalArt::FRockFace& Face)
    {
        Origin=At;
        Out=Normal;
        Across=(V::UpVector^Out).GetSafeNormal();
        Up=Out^Across;
        DX=Face.Width*1.13/Steps;
        DY=Face.Height*1.13/Steps;
        for(int Y=0;Y<=Steps;++Y)
            for(int X=0;X<=Steps;++X)
            {
                const V Foot=At+Across*(DX*(X-Steps/2))+Up*(DY*(Y-Steps/2));
                double Lo=-230.,Hi=230.;
                for(int I=0;I<9;++I)
                {
                    const double Mid=.5*(Lo+Hi);
                    const V Spot=Foot+Normal*Mid;
                    if(NightReach::Height(Spot.X,Spot.Y)>Spot.Z)Lo=Mid;
                    else Hi=Mid;
                }
                Offset[Y][X]=Lo;
            }
    }
    V Transform(V P,V& Normal)const
    {
        const double X=FMath::Clamp(P.X/DX+Steps/2,0.,double(Steps));
        const double Y=FMath::Clamp(P.Y/DY+Steps/2,0.,double(Steps));
        const int I=FMath::Min(int(X),Steps-1),J=FMath::Min(int(Y),Steps-1);
        const double A=Offset[J][I],B=Offset[J][I+1],D=Offset[J+1][I],E=Offset[J+1][I+1];
        const double Rise=FMath::BiLerp(A,B,D,E,X-I,Y-J);
        const double Sx=FMath::Lerp(B-A,E-D,Y-J)/DX;
        const double Sy=FMath::Lerp(D-A,E-B,X-I)/DY;
        // Inverse transpose of the local depth shear.
        Normal=(Across*(Normal.X-Sx*Normal.Z)+Up*(Normal.Y-Sy*Normal.Z)+Out*Normal.Z).GetSafeNormal();
        return Origin+Across*P.X+Up*P.Y+Out*(Rise+P.Z-7.);
    }
};

static void Place(FReefMesh& Result,FReefMesh& Stone,FP Pt,bool Distant,uint32 Seed)
{
    using namespace NightReach;
    const auto Z=Height(Pt.X,Pt.Y);
    if(Z<165.)return;
    const V N=ANightIsland::Normal(Pt.X,Pt.Y);
    if(N.Z>.681998 || N.Z<.05234 || Clearance(Pt)<700.f || Trail(Pt)>.14f)return;
    const auto Weather=Climate(Pt);
    const int Region=Weather.Region();
    const auto MakeFace=Artists[Region];
    if(!MakeFace)return;
    FRandomStream R(int32(Seed&0x7fffffffu));
    const V Up=V::UpVector-N*N.Z;
    const FP Hill=FP(Up.GetSafeNormal());
    auto Above=[&](double Dist)
    {
        const FP P=Pt+Hill*Dist;
        return Height(P.X,P.Y);
    };
    const double Lower=Above(-960.),Higher=Above(960.);
    const double Level=FMath::Clamp((Z-Lower)/FMath::Max(300.,Higher-Lower),0.,1.);
    const ShoalArt::FRockFace Face{R.FRandRange(650.,1000.),R.FRandRange(735.,1150.),
        .01*Z,FMath::RadiansToDegrees(FMath::Acos(N.Z)),Level,Seed,Distant};
    Stone.P.Reset();Stone.N.Reset();Stone.Colors.Reset();Stone.I.Reset();Stone.UV.Reset();Stone.Wraps.Reset();
    MakeFace(Stone,Face);
    if(Stone.P.IsEmpty())return;
    FCage Cage(V(Pt,Z),N,Face);
    const int Base=Result.P.Num();
    const double Ink=R.FRandRange(.89,1.09);
    for(int K=0;K<Stone.P.Num();++K)
    {
        V Normal=Stone.N[K];
        const V Surface=Cage.Transform(Stone.P[K],Normal);
        auto Tint=Stone.Colors[K];
        const double Shade=Ink*(.78+.22*FMath::SmoothStep(-6.,28.,Stone.P[K].Z));
        Tint.R*=Shade;Tint.G*=Shade;Tint.B*=Shade;
        Result.Vertex(Surface,Normal,FPaint(Tint,Stone.UV[K].X,Stone.UV[K].Y));
    }
    for(int Corner:Stone.I)Result.I.Add(Base+Corner);
}

static Piece Build(FIntPoint Tile,bool Distant)
{
    Piece Result=MakeShared<FReefMesh,ESPMode::ThreadSafe>();
    FReefMesh Stone;
    // The steeper a run gets, the more rock surface per square metre
    // of map. Follow the slope through that row instead of stretching a
    // single piece across a vertical wall.
    constexpr int Beds=4;
    constexpr double Step=Span/Beds;
    for(int Y=0;Y<Beds;++Y)for(int X=0;X<Beds;++X)
    {
        const int A=Tile.X*Beds+X,B=Tile.Y*Beds+Y;
        const uint32 Seed=(uint32(A)*1974536377u)^(uint32(B)*1597334677u)^39112673u;
        FRandomStream Noise(int32(Seed&0x7fffffffu));
        const FP Mid=FP(A+.5,B+.5)*Step;
        const V Normal=ANightIsland::Normal(Mid.X,Mid.Y);
        if(Normal.Z>.89)continue;
        const FP Run=FP(Normal).GetSafeNormal();
        const FP Across(-Run.Y,Run.X);
        const int Count=FMath::Clamp(FMath::RoundToInt(.75/Normal.Z),1,4);
        const double Drift=Noise.FRandRange(-.27,.27);
        for(int I=0;I<Count;++I)
        {
            const double Shift=(I+Noise.FRandRange(.28,.72))/Count-.5;
            const double Side=Drift+Noise.FRandRange(-.112,.112);
            const FP Site=Mid+(Across*Side+Run*Shift)*Step;
            Place(*Result,Stone,Site,Distant,Noise.GetUnsignedInt());
        }
    }
    return Result;
}

struct FCell
{
    TWeakObjectPtr<UProceduralMeshComponent> Mesh;
    bool Distant=false;
};
struct FJob
{
    FIntPoint Index;
    bool Distant;
    TFuture<Piece> Geometry;
};
}

// Keep variable-density detail out of the server and the always-loaded
// island. Jobs only own a position and an immutable view of the atlas.
struct FNightScarps
{
    using V=FVector;
    TMap<FIntPoint,NightScarps::FCell> Present;
    TArray<NightScarps::FJob> Active;
    TArray<TWeakObjectPtr<UProceduralMeshComponent>> Pool;
    V Previous=V(0.,0.,1.e9);
    bool Ready=false;

    void Place(ANightIsland& Island,FIntPoint Where,bool Distant,const NightScarps::Piece& Built)
    {
        auto& Cell=Present.FindOrAdd(Where);
        Cell.Distant=Distant;
        auto* Mesh=Cell.Mesh.Get();
        if(Built->P.IsEmpty())
        {
            if(Mesh)Mesh->ClearAllMeshSections();
            return;
        }
        while(!Mesh && Pool.Num())Mesh=Pool.Pop(EAllowShrinking::No).Get();
        if(!Mesh)
        {
            Mesh=Reef::Make<UProceduralMeshComponent>(Island.Landscape);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->SetGenerateOverlapEvents(false);
            Mesh->SetReceivesDecals(false);
            Mesh->bUseAsOccluder=false;
        }
        Mesh->SetCastShadow(!Distant);
        Built->Section(Mesh,0,TEXT("Enamel"));
        Cell.Mesh=Mesh;
    }

    void Step(ANightIsland& Island,V Eye,bool Stream)
    {
        using namespace NightScarps;
        if(Ready && Stream && V::DistSquared(Eye,Previous)<FMath::Square(190.))return;
        Previous=Eye;
        auto Distance=[&](FIntPoint K)
        {
            const FP P=FP(K.X+.5,K.Y+.5)*Span;
            return V::DistSquared(Eye,V(P,NightReach::Height(P.X,P.Y)));
        };
        for(auto It=Present.CreateIterator();It;++It)
        {
            if(Distance(It.Key())<FMath::Square(Far+Span))continue;
            if(auto* Old=It.Value().Mesh.Get())
            {
                Old->ClearAllMeshSections();
                Pool.Add(Old);
            }
            It.RemoveCurrent();
        }
        int Slots=Stream?2:512;
        for(int J=Active.Num()-1;J>=0 && Slots>0;--J)
        {
            auto& Task=Active[J];
            if(Stream && !Task.Geometry.IsReady())continue;
            const auto M=Task.Geometry.Get();
            if(Distance(Task.Index)<FMath::Square(Far+Span))
            {
                Place(Island,Task.Index,Task.Distant,M);
                if(!M->P.IsEmpty())--Slots;
            }
            Active.RemoveAtSwap(J,1,EAllowShrinking::No);
        }
        struct FNeed { FIntPoint Key; double Range; bool Distant; };
        TArray<FNeed,TInlineAllocator<232>> Needs;
        const FIntPoint Mid(FMath::FloorToInt(Eye.X/Span),FMath::FloorToInt(Eye.Y/Span));
        for(int Y=-Around;Y<=Around;++Y)for(int X=-Around;X<=Around;++X)
        {
            const FIntPoint Key=Mid+FIntPoint(X,Y);
            const double Dist=Distance(Key);
            if(Dist>Far*Far)continue;
            const auto* Old=Present.Find(Key);
            const double LOD=Close+(Old && !Old->Distant?900.:0.);
            const bool Distant=Dist>LOD*LOD;
            if(Old && (Old->Distant==Distant || !Old->Mesh.IsValid()))continue;
            if(Active.ContainsByPredicate([&](const FJob& Item){return Item.Index==Key;}))continue;
            Needs.Add({Key,Dist,Distant});
        }
        Ready=Active.IsEmpty() && Needs.IsEmpty();
        if(Needs.IsEmpty())return;
        Needs.Sort([](const FNeed& A,const FNeed& B){return A.Range<B.Range;});
        for(const auto& Need:Needs)
        {
            if(!Stream){Place(Island,Need.Key,Need.Distant,Build(Need.Key,Need.Distant));continue;}
            if(Active.Num()>=7)break;
            Active.Add(FJob{Need.Key,Need.Distant,Async(EAsyncExecution::ThreadPool,
                [Need](){return NightScarps::Build(Need.Key,Need.Distant);})});
        }
    }
};

void NightUpdateScarps(TSharedPtr<FNightScarps>& Faces,ANightIsland& Island,FVector Camera,bool Stream)
{
#if !UE_BUILD_SHIPPING
    static const bool Off=FParse::Param(FCommandLine::Get(),TEXT("NightPlainFaces"));
    if(Off)return;
#endif
    if(!Faces)Faces=MakeShared<FNightScarps>();
    Faces->Step(Island,Camera,Stream);
}

#if !UE_BUILD_SHIPPING
// Exercise every artist without relying on a particular terrain placement.
// The far and near builders must also be independent of the call order.
// Run with -NightCheck -NightConstruction -NightRockChecks.
bool NightCheckScarps()
{
    using namespace NightScarps;
    int Styles=0,Problems=0;
    for(int I=0;I<UE_ARRAY_COUNT(Artists);++I)
    {
        const auto Draw=Artists[I];
        if(!Draw)continue;
        ++Styles;
        int Triangles[2]={},Peaks[2]={},Tiny=0,Flipped=0;
        double Depth=0.;
        constexpr int Samples=128;
        const int Before=Problems;
        for(int J=0;J<Samples;++J)
        {
            const uint32 Seed=uint32(J)*2654435761u+uint32(I)*9179u;
            FRandomStream R(int32(Seed&0x7fffffffu));
            ShoalArt::FRockFace Face={R.FRandRange(650.,1000.),R.FRandRange(735.,1150.),
                                     R.FRandRange(2.,231.),R.FRandRange(47.,87.),J/double(Samples-1),Seed,false};
            FReefMesh Both[2];
            for(int Lod=0;Lod<2;++Lod)
            {
                Face.Far=Lod!=0;
                auto& M=Both[Lod];
                Draw(M,Face);
                const int Points=M.P.Num(),Count=M.I.Num()/3;
                if(!Points || !Count || M.I.Num()%3 || M.N.Num()!=Points ||
                   M.UV.Num()!=Points || M.Colors.Num()!=Points){++Problems;continue;}
                Triangles[Lod]+=Count;
                Peaks[Lod]=FMath::Max(Peaks[Lod],Count);
                for(int K=0;K<Points;++K)
                {
                    const auto Color=M.Colors[K];
                    const V Corner=M.P[K];
                    Depth=FMath::Max(Depth,Corner.Z);
                    if(Corner.ContainsNaN() || M.N[K].ContainsNaN() || M.N[K].SizeSquared()<.8 ||
                       M.UV[K].ContainsNaN() || !FMath::IsFinite(Color.R+Color.G+Color.B+Color.A) ||
                       FMath::Abs(Corner.X)>Face.Width || FMath::Abs(Corner.Y)>Face.Height ||
                       FMath::Abs(Corner.Z)>400.)++Problems;
                }
                for(int K=0;K<M.I.Num();K+=3)
                {
                    const int A=M.I[K],B=M.I[K+1],C=M.I[K+2];
                    if(!M.P.IsValidIndex(A) || !M.P.IsValidIndex(B) || !M.P.IsValidIndex(C))
                    {++Problems;continue;}
                    const V Cross=(M.P[C]-M.P[A])^(M.P[B]-M.P[A]);
                    if(Cross.SizeSquared()<.00001){++Tiny;continue;}
                    if((Cross|(M.N[A]+M.N[B]+M.N[C]))<-.01)++Flipped;
                }
            }
            Face.Far=false;
            FReefMesh Other;
            Draw(Other,Face);
            if(Both[0].P!=Other.P || Both[0].I!=Other.I || Both[0].N!=Other.N ||
               Both[0].UV!=Other.UV || Both[0].Colors!=Other.Colors)++Problems;
        }
        if(Triangles[1]>=Triangles[0] || Depth<=0.)++Problems;
        UE_LOG(LogTemp,Display,TEXT("Night scarp style %d samples %d near/far %d/%d peak %d/%d depth %.1f tiny %d reversed %d issues %d"),
               I,Samples,Triangles[0]/Samples,Triangles[1]/Samples,Peaks[0],Peaks[1],Depth,Tiny,Flipped,Problems-Before);
    }
    UE_LOG(LogTemp,Display,TEXT("Night scarps %d styles, %d issues"),Styles,Problems);
    return Styles==UE_ARRAY_COUNT(Artists) && Problems==0;
}
#endif
