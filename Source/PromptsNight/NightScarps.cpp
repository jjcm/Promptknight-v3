#include "NightScarps.h"
#include "NightRockFace.h"
#include "NightScarpKit.inl"
#include "NightScarpFlora.inl"
#include "NightMountainLines.h"
#include "NightBeds.h"
#include "NightAtlas.h"
#include "NightIsland.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Engine/World.h"

namespace NightScarps
{
using namespace Reef;
using FP=FVector2D;
using Piece=TSharedPtr<FReefMesh,ESPMode::ThreadSafe>;
constexpr int Side=8;
constexpr double Cell=NightReach::Pitch,Span=Cell*Side;
constexpr double Close=5450.,Far=26600.;
constexpr int Around=9;
static_assert(Around*Span>=Far);

using namespace ShoalArt;
using Artist=FCarving(*)(const FRockFace&);
static constexpr Artist Artists[]={
    TeaFace,SnowFace,BloomFace,MapleFace,DuneFace,GoldFace,MirrorFace,MarshFace};

static constexpr FSculptor Sculptors[]={
    TeaSculpt,SnowSculpt,BloomSculpt,MapleSculpt,DuneSculpt,GoldSculpt,MirrorSculpt,MarshSculpt};
static_assert(UE_ARRAY_COUNT(Sculptors)==UE_ARRAY_COUNT(Artists));

// Lead, when given, receives the seams of the region that rules this spot.
static FCarving Carve(V At,V Normal,double Crown,const NightReach::FClimate& Climate,
                      const FNest* Nests=nullptr,int NestCount=0,FSculpt* Lead=nullptr,int LeadRegion=-1)
{
    static_assert(UE_ARRAY_COUNT(Artists)==UE_ARRAY_COUNT(Climate.Weight));
    FCarving Rock{0.,C(0,0,0,0)};
    double Total=0.;
    for(int I=0;I<UE_ARRAY_COUNT(Artists);++I)
    {
        const double W=FMath::Max(0.,double(Climate.Weight[I])-.003);
        if(W<=0.)continue;
        const FRockFace Face{At*.01,Normal,Crown,NightBeds::Pigment(I)};
        FSculpt Local;
        FSculpt& Into=(Lead && I==LeadRegion)?*Lead:Local;
        Into.Nests=Nests; Into.NestCount=NestCount;
        Sculptors[I](Face,Into);
        const FCarving Sample=ShoalArt::Kit::Finish(Face,Into);
        Rock.Pigment+=Sample.Pigment*float(W);
        Rock.Depth+=Sample.Depth*W;
        Total+=W;
    }
    Rock.Pigment*=float(.89/Total);
    Rock.Pigment.A=0;
    Rock.Depth=Stone::Unit(Rock.Depth/Total);
    return Rock;
}

#include "NightScarpInlay.inl"
#include "NightScarpGrowth.inl"

// Start on the exact two collision triangles of every atlas square. Refining
// an edge is a function only of its endpoints. Every shared tile boundary
// uses the same metric at both LODs, including the two ends of a diagonal.
// A steep 20 m step needs many more samples than a 3.75 m grass incline.
constexpr int Units=128,Width=Side*Units;
struct FSite
{
    FIntPoint Grid;
    V At;
    V Normal;
    double Crown,Lip;

    bool Border() const
    {
        return Grid.X==0 || Grid.Y==0 || Grid.X==Width || Grid.Y==Width;
    }

    static FSite Mid(const FSite& A,const FSite& B)
    {
        return {(A.Grid+B.Grid)/2,(A.At+B.At)*.5,(A.Normal+B.Normal)*.5,(A.Crown+B.Crown)*.5,(A.Lip+B.Lip)*.5};
    }
};

#if !UE_BUILD_SHIPPING
struct FSurvey
{
    TMap<FIntPoint,V> Rim;
    int Inverted=0;
    double Furthest=0.;
};
#endif

struct FCut
{
    FReefMesh& Mesh;
    bool Distant;
    TMap<FIntPoint,int> Index;
    TArray<V> Normals,Roots;
    TBitArray<> Border;
    TArray<float> Weight;
    TArray<FNest> Nests;
    FInlaySource Inlay;
#if !UE_BUILD_SHIPPING
    FSurvey* Survey=nullptr;
#endif

    FCut(FReefMesh& In,bool FarView):Mesh(In),Distant(FarView){}

    int Vertex(const FSite& P)
    {
        if(const int* Found=Index.Find(P.Grid))return *Found;
        const int K=Mesh.P.Num();
        Index.Add(P.Grid,K);
        const V N=P.Normal.GetSafeNormal();
        // Let the continuous ground material carry the grass/stone seam.
        // Start the projecting rock below that seam, even on a tall rib.
        const double Rock=1.-Stone::Ease(.42,.66,N.Z);
        const auto Climate=NightReach::Climate(FP(P.At));
        FSculpt Lead;
        const int Region=Climate.Region();
        const double Fade=Stone::Ease(.3,.85,Rock)*Stone::Ease(.5,.8,double(Climate.Weight[Region]));
        Lead.bSeams=Fade>0.;
        Lead.bFine=!Distant;
        const FCarving Shape=Carve(P.At,N,P.Crown,Climate,Nests.GetData(),Nests.Num(),&Lead,Region);
        Inlay.Region.Add(uint8(Region));
        Inlay.Fade.Add(float(Fade));
        Inlay.Seams.Append(Lead.Seams,SeamSlots);
        if(Lead.bSeams)for(int S=0;S<SeamSlots;++S)if(Lead.Seams[S].Open>.01f)Inlay.Used|=1u<<S;
        // Tuck the hem under the lawn instead of drawing an open border.
        // Horizontal treads and ledge tops stay at the physical height.
        const V Out=P.At+N*((9.+51.*Shape.Depth)*Rock-19.*(1.-Rock));
        const double Exposed=Stone::Ease(.52,1.,Rock);
        const C Tint=Stone::Mix(NightBeds::Stone(Climate)*.89f,Shape.Pigment,Exposed);
        Mesh.Vertex(Out,N,FPaint(Tint,.84f+.10f*float(P.Lip),NightBeds::Band(Climate)));
        Roots.Add(P.At);
        Border.Add(P.Border());
        Normals.Add(V::ZeroVector);
        Weight.Add(P.Border()?0.f:float(.91*Exposed));
#if !UE_BUILD_SHIPPING
        if(Survey)
        {
            // Ends entirely below the lawn can be omitted independently.
            if(P.Border() && Out.Z>P.At.Z)Survey->Rim.Add(P.Grid,Out);
            Survey->Furthest=FMath::Max(Survey->Furthest,V::Dist(Out,P.At));
        }
#endif
        return K;
    }

    double Ratio(const FSite& A,const FSite& B) const
    {
        const FIntPoint D=A.Grid-B.Grid;
        if((D.X&1) || (D.Y&1))return 0.;
        // Ease the sampling pitch over two cells on either side of a
        // tile edge. A sudden change right at the boundary creates long
        // slivers wherever a near triangle meets a coarse shared edge.
        const FIntPoint Mid=A.Grid+B.Grid;
        const int Inside=FMath::Min(FMath::Min(Mid.X,Mid.Y),2*Width-FMath::Max(Mid.X,Mid.Y));
        const double Blend=FMath::Min(1.,double(Inside)/(4*Units));
        const V Run=A.At-B.At;
        const double Limit=FMath::Lerp(108.,Distant?159.:71.,Blend);
        return (Run.SizeSquared2D()+.51*Run.Z*Run.Z)/(Limit*Limit);
    }

    void Triangle(const FSite& A,const FSite& B,const FSite& D)
    {
        // Normal.Z is interpolated before normalization. This conservative
        // test can reject an entire branch, even on a tile with one steep edge.
        if(A.Normal.Z>=.79 && B.Normal.Z>=.79 && D.Normal.Z>=.79)return;
        const double AB=Ratio(A,B),BD=Ratio(B,D),DA=Ratio(D,A);
        if(AB>1. || BD>1. || DA>1.)
        {
            if(AB>=BD && AB>=DA)Divide(A,B,D);
            else if(BD>=DA)Divide(B,D,A);
            else Divide(D,A,B);
            return;
        }
        const int I=Vertex(A),J=Vertex(B),K=Vertex(D);
        Mesh.Tri(I,J,K);
    }

    void Divide(const FSite& A,const FSite& B,const FSite& D)
    {
        const auto Half=FSite::Mid(A,B);
        Triangle(A,Half,D);
        Triangle(Half,B,D);
    }

    // At the inside of a deep crease, high relief on one side can fold
    // a skinny triangle over the other. Smooth only that displacement.
    // The shared border has fixed positions in both detail levels.
    void Unfold()
    {
        for(int Pass=0;Pass<6;++Pass)
        {
            bool Clear=true;
            for(int I=0;I<Mesh.I.Num();I+=3)
            {
                const int A=Mesh.I[I],B=Mesh.I[I+1],D=Mesh.I[I+2];
                const V Flat=(Roots[D]-Roots[A])^(Roots[B]-Roots[A]);
                const V Raised=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
                if((Flat|Raised)>.19*Flat.SizeSquared())continue;
                Clear=false;
                V Mean=V::ZeroVector;
                int Count=0;
                for(int K:{A,B,D})if(Border[K])
                {
                    Mean+=Mesh.P[K]-Roots[K];
                    ++Count;
                }
                if(Count)Mean/=Count;
                else Mean=((Mesh.P[A]-Roots[A])+(Mesh.P[B]-Roots[B])+(Mesh.P[D]-Roots[D]))/3.;
                for(int K:{A,B,D})if(!Border[K])
                    Mesh.P[K]=FMath::Lerp(Mesh.P[K],Roots[K]+Mean,.83);
            }
            if(Clear)return;
        }
        // Sharp relief in a tight crease can outlast the smoothing above.
        // Draw such stragglers back toward the surface they came from.
        for(int Pass=0;Pass<12;++Pass)
        {
            bool Clear=true;
            for(int I=0;I<Mesh.I.Num();I+=3)
            {
                const int A=Mesh.I[I],B=Mesh.I[I+1],D=Mesh.I[I+2];
                const V Flat=(Roots[D]-Roots[A])^(Roots[B]-Roots[A]);
                const V Lifted=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
                if((Flat|Lifted)>.05*Flat.SizeSquared())continue;
                Clear=false;
                V Mean=V::ZeroVector;
                int Held=0;
                for(int K:{A,B,D})if(Border[K]){Mean+=Mesh.P[K]-Roots[K];++Held;}
                if(Held)Mean/=Held;
                else if(Pass<6)Mean=((Mesh.P[A]-Roots[A])+(Mesh.P[B]-Roots[B])+(Mesh.P[D]-Roots[D]))/3.;
                for(int K:{A,B,D})if(!Border[K])Mesh.P[K]=Roots[K]+Mean;
            }
            if(Clear)return;
        }
    }

    void Polish()
    {
        Unfold();
        for(int I=0;I<Mesh.I.Num();I+=3)
        {
            const int A=Mesh.I[I],B=Mesh.I[I+1],D=Mesh.I[I+2];
            const V Normal=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
            Normals[A]+=Normal;
            Normals[B]+=Normal;
            Normals[D]+=Normal;
#if !UE_BUILD_SHIPPING
            if(Survey && (Normal|((Roots[D]-Roots[A])^(Roots[B]-Roots[A])))<=0.)
            {
                if(Survey->Inverted==0)UE_LOG(LogTemp,Display,TEXT("Cliff fold %d%d%d %s %s %s displacement %s %s %s"),
                    int(Border[A]),int(Border[B]),int(Border[D]),*Roots[A].ToString(),*Roots[B].ToString(),*Roots[D].ToString(),
                    *(Mesh.P[A]-Roots[A]).ToString(),*(Mesh.P[B]-Roots[B]).ToString(),*(Mesh.P[D]-Roots[D]).ToString());
                ++Survey->Inverted;
            }
#endif
        }
        for(int I=0;I<Mesh.N.Num();++I)
        {
            const V N=Mesh.N[I],Shape=Normals[I].GetSafeNormal();
            if((N|Shape)>.05)
                Mesh.N[I]=(N+(Shape-N)*Weight[I]).GetSafeNormal();
        }
    }
};

// Shrubs grown on a tile travel beside its rock when Leaves is given, so
// they can take a finish of their own; otherwise they share the one mesh.
static Piece Build(FIntPoint Tile,bool Distant
#if !UE_BUILD_SHIPPING
                  ,FSurvey* Survey=nullptr
#endif
                  ,FReefMesh* Leaves=nullptr
)
{
    Piece M=MakeShared<FReefMesh,ESPMode::ThreadSafe>();
    FCut Cut(*M,Distant);
#if !UE_BUILD_SHIPPING
    Cut.Survey=Survey;
#endif
    const double Left=Tile.X*Span,Top=Tile.Y*Span;
    constexpr int Pitch=Side+3;
    double H[Pitch*Pitch];
    for(int Y=0;Y<Pitch;++Y)for(int X=0;X<Pitch;++X)
        H[X+Y*Pitch]=NightReach::Height(Left+Cell*(X-1),Top+Cell*(Y-1));
    constexpr int Row=Side+1;
    FSite Sites[Row*Row];
    for(int Y=0;Y<Row;++Y)for(int X=0;X<Row;++X)
    {
        const int K=X+1+(Y+1)*Pitch;
        const double Z=H[K];
        const V N=V(H[K-1]-H[K+1],H[K-Pitch]-H[K+Pitch],2.*Cell).GetSafeNormal();
        const double Bow=FMath::Clamp((4.*Z-H[K-1]-H[K+1]-H[K-Pitch]-H[K+Pitch])/(Cell*2.),-1.,1.);
        Sites[X+Y*Row]={{X*Units,Y*Units},{Left+Cell*X,Top+Cell*Y,Z},N,Bow,NightBeds::Shelf(H+K,Pitch)};
    }
    bool bSteep=false;
    for(const FSite& S:Sites)if(S.Normal.Z<.79){bSteep=true;break;}
    if(bSteep)GatherNests(Tile,Cut.Nests);
    for(int Y=0;Y<Side;++Y)for(int X=0;X<Side;++X)
    {
        const FSite* P=Sites+X+Y*Row;
        if(NightReach::AcrossGrade(NightReach::Grid/2+Tile.X*Side+X,NightReach::Grid/2+Tile.Y*Side+Y))
        {
            Cut.Triangle(P[0],P[Row],P[1]);
            Cut.Triangle(P[1],P[Row],P[Row+1]);
        }
        else
        {
            Cut.Triangle(P[0],P[Row+1],P[1]);
            Cut.Triangle(P[0],P[Row],P[Row+1]);
        }
    }
    Cut.Polish();
    // Seams and shrubs ride on the finished rock; the rock itself, its
    // borders and its reach are settled before either is added.
    if(!M->I.IsEmpty())LayInlay(*M,Cut.Roots,Cut.Inlay,Distant);
    if(!M->I.IsEmpty() && !Cut.Nests.IsEmpty())
    {
        TArray<FSeat> Seats;
        SeatNests(Tile,Cut.Nests,Seats);
        if(!Seats.IsEmpty())
        {
            LayPerches(*M,Seats,Distant);
            GrowNests(Leaves?*Leaves:*M,Seats,Distant);
        }
    }
    return M;
}

static Piece BuildGrown(FIntPoint Tile,bool Distant,FReefMesh& Leaves)
{
#if !UE_BUILD_SHIPPING
    return Build(Tile,Distant,nullptr,&Leaves);
#else
    return Build(Tile,Distant,&Leaves);
#endif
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
    Piece Leaves;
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

    void Place(ANightIsland& Island,FIntPoint Where,bool Distant,const NightScarps::Piece& Built,const NightScarps::Piece& Leaves)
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
        if(Leaves.IsValid() && !Leaves->I.IsEmpty())Leaves->Section(Mesh,1,TEXT("Enamel"));
        else if(Mesh->GetNumSections()>1)Mesh->ClearMeshSection(1);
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
                Place(Island,Task.Index,Task.Distant,M,Task.Leaves);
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
            if(Stream && Active.Num()>=7)break;
            Piece Leaves=MakeShared<FReefMesh,ESPMode::ThreadSafe>();
            if(!Stream)
            {
                const Piece Made=BuildGrown(Need.Key,Need.Distant,*Leaves);
                Place(Island,Need.Key,Need.Distant,Made,Leaves);
                continue;
            }
            Active.Add(FJob{Need.Key,Need.Distant,Async(EAsyncExecution::ThreadPool,
                [Need,Leaves](){return NightScarps::BuildGrown(Need.Key,Need.Distant,*Leaves);}),Leaves});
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
#include "NightCliffAudit.inl"
bool NightCheckScarps()
{
    using namespace NightScarps;
    static const FP Views[]={{-260,110},{-250,445},{-1100,-735},{-58,-983},
                             {637,-675},{906,249},{410,662},{-314,1058}};
    static_assert(UE_ARRAY_COUNT(Views)==UE_ARRAY_COUNT(Artists));
    auto Finite=[](FLinearColor Ink)
    {
        return FMath::IsFinite(Ink.R) && FMath::IsFinite(Ink.G) && FMath::IsFinite(Ink.B) && FMath::IsFinite(Ink.A);
    };
    int Problems=0;
    for(int I=0;I<UE_ARRAY_COUNT(Views);++I)
    {
        double Low=1.,High=0.;
        for(int J=0;J<1024;++J)
        {
            const V N=V(FMath::Cos(J*.07),FMath::Sin(J*.07),.07+.59*J/1023.).GetSafeNormal();
            const FRockFace Site={V(Views[I]+FP(J%37-18,J/37-13),18.+.183*J),
                                 N,FMath::Sin(J*.31),NightBeds::Pigment(I)};
            const auto Front=Artists[I](Site),Again=Artists[I](Site);
            if(Front.Depth!=Again.Depth || Front.Pigment!=Again.Pigment ||
               Front.Depth<0. || Front.Depth>1. || !Finite(Front.Pigment))++Problems;
            Low=FMath::Min(Low,Front.Depth);
            High=FMath::Max(High,Front.Depth);
        }
        const FIntPoint Key(FMath::FloorToInt(Views[I].X*100./Span),FMath::FloorToInt(Views[I].Y*100./Span));
        FSurvey First,Second;
        const Piece NearView=Build(Key,false,&First),Distant=Build(Key,true,&Second);
        int Seams=0;
        for(const auto& Entry:First.Rim)
        {
            if(auto* Other=Second.Rim.Find(Entry.Key);Other && !Entry.Value.Equals(*Other,.0001))++Seams;
        }
        for(const auto& M:{NearView,Distant})
        {
            if(M->P.IsEmpty() || M->P.Num()!=M->N.Num() || M->I.Num()%3)++Problems;
            for(int J=0;J<M->P.Num();++J)
                if(M->P[J].ContainsNaN() || M->N[J].ContainsNaN() ||
                   !Finite(M->Colors[J]) || !M->N[J].IsNormalized())++Problems;
            for(int J=0;J<M->I.Num();J+=3)
            {
                const V A=M->P[M->I[J]],B=M->P[M->I[J+1]],D=M->P[M->I[J+2]];
                if(((D-A)^(B-A)).SizeSquared()<1.e-8)++Problems;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Night rock survey %d range %.2f-%.2f near %d far %d seams %d inverted %d/%d reach %.1f"),
            I,Low,High,NearView->I.Num()/3,Distant->I.Num()/3,Seams,First.Inverted,Second.Inverted,First.Furthest);
        if(First.Furthest>60.01 || High-Low<.18 || Seams || First.Inverted || Second.Inverted ||
           NearView->I.Num()<=Distant->I.Num())++Problems;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightRockIsland")))Problems+=SurveyIsland();
    UE_LOG(LogTemp,Display,TEXT("Night cliff coverage failures %d"),Problems);
    return Problems==0;
}
#endif
