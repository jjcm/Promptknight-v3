#include "NightScarps.h"
#include "NightRockFace.h"
#include "NightBeds.h"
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
    ShoalArt::DuneFace,ShoalArt::GoldFace,ShoalArt::MirrorFace,ShoalArt::MarshFace};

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

// A narrow lip can turn inside out when the cage bends it around a
// ridge. Orient the finished triangle toward its three authored normals.
// Two-sided leaves have opposing normals on the two separate faces.
static void FaceOut(FReefMesh& Mesh,int Start)
{
    for(int I=Start;I<Mesh.I.Num();I+=3)
    {
        const int A=Mesh.I[I],B=Mesh.I[I+1],C=Mesh.I[I+2];
        const V Cross=(Mesh.P[C]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        if((Cross|(Mesh.N[A]+Mesh.N[B]+Mesh.N[C]))<0.)Mesh.I.Swap(I+1,I+2);
    }
}

struct FSurvey
{
    int Beds=0;
    int Faces[UE_ARRAY_COUNT(Artists)]={};
};

static void Place(FReefMesh& Result,FReefMesh& Stone,FP Pt,bool Distant,uint32 Seed,FSurvey* Survey)
{
    using namespace NightReach;
    const auto Z=Height(Pt.X,Pt.Y);
    if(Z<165.)return;
    const V N=ANightIsland::Normal(Pt.X,Pt.Y);
    // Both atlas queries return distances in cm. Keep all protrusions
    // away from the road edge and clear of authored entrances.
    if(N.Z>.681998 || N.Z<.05234 || Clearance(Pt)<700.f || Trail(Pt)<620.f)return;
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
    // Keep hand-built motifs at their authored scale, then stretch the cage
    // and sculpture together. A mass spans several terrain quads.
    const double Width=R.FRandRange(1.38,2.03),Size=R.FRandRange(1.4,2.07);
    const ShoalArt::FRockFace Face{R.FRandRange(650.,1000.),R.FRandRange(735.,1150.),
        .01*Z,FMath::RadiansToDegrees(FMath::Acos(N.Z)),Level,Seed,Distant};
    Stone.P.Reset();Stone.N.Reset();Stone.Colors.Reset();Stone.I.Reset();Stone.UV.Reset();Stone.Wraps.Reset();
    MakeFace(Stone,Face);
    if(Stone.P.IsEmpty())return;
    auto Block=Face;
    Block.Width*=Width;
    Block.Height*=Size;
    FCage Cage(V(Pt,Z),N,Block);
    const int Base=Result.P.Num();
    const double Ink=R.FRandRange(.83,1.04);
    for(int K=0;K<Stone.P.Num();++K)
    {
        const V Scale(Width,Size,1.13);
        V Normal=Stone.N[K]/Scale;
        const V Surface=Cage.Transform(Stone.P[K]*Scale,Normal);
        auto Tint=Stone.Colors[K];
        const double Shade=Ink*(.78+.22*FMath::SmoothStep(-6.,28.,Stone.P[K].Z));
        Tint.R*=Shade;Tint.G*=Shade;Tint.B*=Shade;
        Result.Vertex(Surface,Normal,FPaint(Tint,Stone.UV[K].X,Stone.UV[K].Y));
    }
    const int First=Result.I.Num();
    for(int Corner:Stone.I)Result.I.Add(Base+Corner);
    FaceOut(Result,First);
    if(Survey && Result.I.Num()>First)++Survey->Faces[Region];
}

// Split the actual terrain triangles at the exposed lip of each bed. Unlike
// stamping a fixed-size chunk at a grid point, a course can run around a corner
// for tens of metres. Sampling shared endpoints keeps it intact across tiles.
struct FCourse
{
    struct FNode
    {
        V Site,Out;
        C Color;
        double Band;
        static FNode Edge(const FNode& A,const FNode& B,double H)
        {
            const double F=(H-A.Band)/(B.Band-A.Band);
            return {FMath::Lerp(A.Site,B.Site,F),FMath::Lerp(A.Out,B.Out,F),
                    FMath::Lerp(A.Color,B.Color,float(F)),H};
        }
    };
    static int Cut(const FNode* In,int Count,FNode* Out,double Height,bool Below)
    {
        int Added=0;
        for(int J=0;J<Count;++J)
        {
            const FNode& A=In[J];
            const FNode& B=In[J+1==Count?0:J+1];
            const bool KeepA=Below?A.Band<=Height:A.Band>=Height;
            const bool KeepB=Below?B.Band<=Height:B.Band>=Height;
            if(KeepA)Out[Added++]=A;
            if(KeepA!=KeepB)Out[Added++]=FNode::Edge(A,B,Height);
        }
        return Added;
    }
    struct FSection {double Rise,Protrusion,Shade;};
    static void Draw(FReefMesh& M,const FNode* Tri,double Low,double High,double Choice,
                     const FSection& A,const FSection& B)
    {
        const double Start=FMath::Lerp(Low,High,A.Rise),End=FMath::Lerp(Low,High,B.Rise);
        FNode Temp[5],Clipped[6];
        const int Num=Cut(Temp,Cut(Tri,3,Temp,Start,false),Clipped,End,true);
        if(Num<3)return;
        V Corners[6];
        C Tones[6];
        for(int J=0;J<Num;++J)
        {
            const FNode& Node=Clipped[J];
            const double T=FMath::Clamp((Node.Band-Start)/(End-Start),0.,1.);
            Corners[J]=Node.Site+Node.Out*FMath::Lerp(A.Protrusion,B.Protrusion,T);
            Tones[J]=Node.Color*float(Choice*FMath::Lerp(A.Shade,B.Shade,T));
        }
        for(int J=2;J<Num;++J)
        {
            V N=(Corners[J-1]-Corners[0])^(Corners[J]-Corners[0]);
            if(N.SizeSquared()<.0001)continue;
            N.Normalize();
            const int Base=M.P.Num();
            for(int K:{0,J-1,J})M.Vertex(Corners[K],N,FPaint(Tones[K],.88f));
            M.Tri(Base,Base+2,Base+1);
        }
    }
    static void Triangle(FReefMesh& M,bool Distant,const FNode& A,const FNode& B,const FNode& D)
    {
        if(A.Out.IsNearlyZero() && B.Out.IsNearlyZero() && D.Out.IsNearlyZero())return;
        V Normal=(B.Site-A.Site)^(D.Site-A.Site);
        Normal.Normalize();
        if(Normal.Z>.792)return;
        const double Lo=FMath::Min3(A.Band,B.Band,D.Band),Hi=FMath::Max3(A.Band,B.Band,D.Band);
        const FNode Face[]={A,B,D};
        // The underside recedes. A warm, bevelled lip rolls onto a pale cap.
        // Identical outer boundaries at either LOD keep the transition quiet.
        static constexpr FSection Full[]={{0.,-.24,.49},{.28,.12,.54},{.39,.72,.71},
            {.70,.80,.90},{.84,1.,1.03},{.905,.88,1.20},{1.,-.21,.89}};
        static constexpr FSection Low[]={{0.,-.24,.49},{.39,.72,.71},{.84,1.,1.03},{1.,-.21,.89}};
        const FSection* Profile=Distant?Low:Full;
        const int Segments=Distant?UE_ARRAY_COUNT(Low)-1:UE_ARRAY_COUNT(Full)-1;
        constexpr double Interval=648.;
        for(int I=FMath::FloorToInt(Lo/Interval);I<=FMath::FloorToInt(Hi/Interval);++I)
        {
            const double Start=I*Interval+59.+49.*FMath::Cos(2.416*I);
            const double End=Start+345.+175.*FMath::Sin(1.71*I+.963);
            if(Start>Hi || End<Lo)continue;
            double Light=1.+.20*FMath::Sin(I*2.39+.23);
            for(int K=0;K<Segments;++K)
                Draw(M,Face,Start,End,Light,Profile[K],Profile[K+1]);
        }
    }
    static void Bank(FReefMesh& M,FIntPoint Tile,bool Distant)
    {
        using namespace NightReach;
        FNode Points[7][7];
        for(int Y=0;Y<=6;++Y)for(int X=0;X<=6;++X)
        {
            const FP P((Tile.X*6+X)*Pitch,(Tile.Y*6+Y)*Pitch);
            const double Z=Height(P.X,P.Y);
            const double X0=P.X-Pitch,X1=P.X+Pitch,Y0=P.Y-Pitch,Y1=P.Y+Pitch;
            const V N=V(Height(X0,P.Y)-Height(X1,P.Y),Height(P.X,Y0)-Height(P.X,Y1),2.*Pitch).GetSafeNormal();
            FNode& Point=Points[Y][X];
            Point.Site=V(P,Z);
            Point.Out=V::ZeroVector;
            Point.Color=C(0,0,0,0);
            // Dip and fold a bed along its entire contour. Erosion takes
            // bites out of the band at intervals longer than a single boulder.
            const double Axis=P.X*.00062+P.Y*.00094;
            Point.Band=Z+.052*P.X-.095*P.Y+181.*FMath::Sin(Axis)
                      +93.*FMath::Cos(.0021*P.X-.0012*P.Y+.00067*Z)+38.*FMath::Cos(.0031*P.X+.0047*P.Y+.0019*Z);
            if(Z<100.)continue;
            Point.Color=NightBeds::Stone(P);
            if(N.Z>=.81 || Clearance(P)<660.f || Trail(P)<598.f)continue;
            const double Crack=.57*FMath::Cos(.00161*P.X+.00112*P.Y+Point.Band*.00042)+.43*FMath::Sin(.0025*P.Y-.00177*P.X);
            const double Strength=FMath::SmoothStep(-.51,.48,Crack);
            // In seams let the hand-modelled outcrops project above the
            // softer stratum. Never cut a straight rim through their details.
            Point.Out=N*FMath::Lerp(1.5,25.,Strength)*(1.-FMath::SmoothStep(.59,.81,N.Z));
        }
        for(int Y=0;Y<6;++Y)for(int X=0;X<6;++X)
        {
            const FNode& A=Points[Y][X];
            const FNode& D=Points[Y+1][X+1];
            Triangle(M,Distant,A,Points[Y][X+1],D);
            Triangle(M,Distant,A,D,Points[Y+1][X]);
        }
    }
};

static Piece Build(FIntPoint Tile,bool Distant,FSurvey* Survey=nullptr)
{
    Piece Result=MakeShared<FReefMesh,ESPMode::ThreadSafe>();
    FReefMesh Stone;
    FCourse::Bank(*Result,Tile,Distant);
    if(Survey)Survey->Beds=Result->I.Num()/3;
    // The steeper a run gets, the more rock surface per square metre
    // of map. Follow the slope through that row instead of stretching a
    // single piece across a vertical wall.
    constexpr int Beds=3;
    constexpr double Step=Span/Beds;
    for(int Y=0;Y<Beds;++Y)for(int X=0;X<Beds;++X)
    {
        const int A=Tile.X*Beds+X,B=Tile.Y*Beds+Y;
        const uint32 Seed=(uint32(A)*1974536377u)^(uint32(B)*1597334677u)^39112673u;
        FRandomStream Noise(int32(Seed&0x7fffffffu));
        const FP Mid=FP(A+.5,B+.5)*Step;
        const V Normal=ANightIsland::Normal(Mid.X,Mid.Y);
        if(Normal.Z>.89)continue;
        // Continuous belts of rock and exposed weathered channels between
        // them. Individual pieces in one belt follow the rise of that face.
        const double Belt=.54*FMath::Sin(Mid.X*.00111+Mid.Y*.00067)+
                          .30*FMath::Cos(Mid.Y*.00171-Mid.X*.00074)+
                          .16*FMath::Cos((Mid.X-Mid.Y)*.00271);
        if(Belt<-.32+Noise.FRandRange(-.24,.24) && Normal.Z>.34)continue;
        const FP Run=FP(Normal).GetSafeNormal();
        const FP Across(-Run.Y,Run.X);
        const int Count=FMath::Clamp(FMath::RoundToInt(.70/Normal.Z),1,4);
        const double Drift=Noise.FRandRange(-.27,.27);
        for(int I=0;I<Count;++I)
        {
            const double Shift=(I+Noise.FRandRange(.28,.72))/Count-.5;
            const double Side=Drift+Noise.FRandRange(-.112,.112);
            const FP Site=Mid+(Across*Side+Run*Shift)*Step;
            Place(*Result,Stone,Site,Distant,Noise.GetUnsignedInt(),Survey);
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
        Built->Section(Mesh,0,TEXT("Scarp"));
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
    // Centre of each Stone view in Tools/Art/relief_reel.py. Exercise the
    // real slope, clearance, biome and road gates in addition to the raw art.
    const FP Survey[]={{37125,-16875},{-129375,99750},{-123750,-93750},{-48750,-139500},
                       {111750,-96375},{88875,25125},{107625,104625},{-86250,107250}};
    static_assert(UE_ARRAY_COUNT(Survey)==UE_ARRAY_COUNT(Artists));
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
        const FP P=Survey[I];
        const FIntPoint Cell(FMath::FloorToInt(P.X/Span),FMath::FloorToInt(P.Y/Span));
        // A complete bed alone mustn't mask an empty artwork pass.
        // Inspect the final, terrain-warped meshes too. Raw artist
        // geometry cannot catch a bad cage or a broken triangle cut.
        FSurvey Detail,Outline;
        const auto Near=Build(Cell,false,&Detail),FarView=Build(Cell,true,&Outline);
        auto Valid=[&](const FReefMesh& M)
        {
            if(M.I.IsEmpty() || M.I.Num()%3 || M.P.Num()!=M.N.Num() ||
               M.P.Num()!=M.UV.Num() || M.P.Num()!=M.Colors.Num())return false;
            for(int K=0;K<M.P.Num();++K)
            {
                const auto Color=M.Colors[K];
                if(M.P[K].ContainsNaN() || M.N[K].ContainsNaN() || M.UV[K].ContainsNaN() ||
                   !FMath::IsFinite(Color.R+Color.G+Color.B+Color.A) ||
                   !FMath::IsNearlyEqual(M.N[K].SizeSquared(),1.,.015))return false;
            }
            for(int K=0;K<M.I.Num();K+=3)
            {
                const int A=M.I[K],B=M.I[K+1],D=M.I[K+2];
                if(!M.P.IsValidIndex(A) || !M.P.IsValidIndex(B) || !M.P.IsValidIndex(D))return false;
                const V Face=(M.P[D]-M.P[A])^(M.P[B]-M.P[A]);
                if((Face|(M.N[A]+M.N[B]+M.N[D]))<-.01 || Face.SizeSquared()<1.e-10)return false;
            }
            return true;
        };
        UE_LOG(LogTemp,Display,TEXT("Night rock survey %d sculpts %d/%d beds %d/%d triangles %d/%d"),
            I,Detail.Faces[I],Outline.Faces[I],Detail.Beds,Outline.Beds,Near->I.Num()/3,FarView->I.Num()/3);
        if(NightReach::Climate(P).Region()!=I || Detail.Faces[I]==0 || Detail.Faces[I]!=Outline.Faces[I] ||
           Detail.Beds==0 || Outline.Beds==0 || !Valid(*Near) || !Valid(*FarView) || Near->I.Num()<=FarView->I.Num())
        {
            ++Problems;
            UE_LOG(LogTemp,Error,TEXT("Night face missing from survey %d, %d/%d indices"),I,Near->I.Num(),FarView->I.Num());
        }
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
                if(M.I.ContainsByPredicate([Points](int Index){return Index<0 || Index>=Points;}))
                {++Problems;continue;}
                FaceOut(M,0);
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
            if(Other.I.Num()%3 || Other.N.Num()!=Other.P.Num() ||
                Other.I.ContainsByPredicate([&](int Index){return !Other.P.IsValidIndex(Index);}))
            {++Problems;continue;}
            FaceOut(Other,0);
            if(Both[0].P!=Other.P || Both[0].I!=Other.I || Both[0].N!=Other.N ||
               Both[0].UV!=Other.UV || Both[0].Colors!=Other.Colors)++Problems;
        }
        if(Triangles[1]>=Triangles[0] || Depth<=0. || Tiny || Flipped || Peaks[0]>1500 || Peaks[1]>225)++Problems;
        UE_LOG(LogTemp,Display,TEXT("Night scarp style %d samples %d near/far %d/%d peak %d/%d depth %.1f tiny %d reversed %d issues %d"),
               I,Samples,Triangles[0]/Samples,Triangles[1]/Samples,Peaks[0],Peaks[1],Depth,Tiny,Flipped,Problems-Before);
    }
    UE_LOG(LogTemp,Display,TEXT("Night scarps %d styles, %d issues"),Styles,Problems);
    return Styles==UE_ARRAY_COUNT(Artists) && Problems==0;
}
#endif
