#include "NightPaving.h"
#include "NightAtlas.h"
#include "ReefGeometry.h"
#include "Algo/BinarySearch.h"
#include "Async/ParallelFor.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace NightPaving
{
namespace
{
using V2=FVector2D;

struct FTown{double X,Y,Ring;};
struct FKnot{double X,Y;};
struct FLink{int Rank,First,Count,From,To;};

// The table is read three times, once for each kind of row.
constexpr FTown Towns[]={
#define NIGHT_PAVING_TOWN(X,Y,Ring) {X,Y,Ring},
#define NIGHT_PAVING_NODE(X,Y)
#define NIGHT_PAVING_LINK(Rank,First,Count,From,To)
#include "NightPaving.inl"
#undef NIGHT_PAVING_TOWN
#undef NIGHT_PAVING_NODE
#undef NIGHT_PAVING_LINK
};
constexpr FKnot Knots[]={
#define NIGHT_PAVING_TOWN(X,Y,Ring)
#define NIGHT_PAVING_NODE(X,Y) {X,Y},
#define NIGHT_PAVING_LINK(Rank,First,Count,From,To)
#include "NightPaving.inl"
#undef NIGHT_PAVING_TOWN
#undef NIGHT_PAVING_NODE
#undef NIGHT_PAVING_LINK
};
constexpr FLink Links[]={
#define NIGHT_PAVING_TOWN(X,Y,Ring)
#define NIGHT_PAVING_NODE(X,Y)
#define NIGHT_PAVING_LINK(Rank,First,Count,From,To) {Rank,First,Count,From,To},
#include "NightPaving.inl"
#undef NIGHT_PAVING_TOWN
#undef NIGHT_PAVING_NODE
#undef NIGHT_PAVING_LINK
};

// All in cm. Paving.ush reads the surface with the same Rim, Whole and bay of three paces.
constexpr double Rim=.5*Width;          // from the centreline to the edge of the asphalt
constexpr double Brim=45.;              // the mesh runs this far past the edge, which is cut ragged
constexpr double Pace=300.;             // between two cross-sections, give or take a few cm
constexpr int PerBay=3;                 // cross-sections to a bay: one dash and the gap after it
constexpr double Taper=200.;            // an end takes this long to reach full grip
constexpr double Whole=600.;            // and this long to look whole
constexpr double Apron=650.;            // bare ground past a market ring: its own lot, then 250 cm
constexpr double Abreast=2.*(Rim+Brim); // two paved roads closer than this would overlap
constexpr double Lift=2.;               // above the ground. Footprints and tyre marks stay under 1.8
constexpr double Meet=800.;             // how far the survey of junctions has to see

// A centreline, with the distance run to each of its points.
struct FTrack
{
    TArray<V2> Points;
    TArray<double> Mile;

    // The curve of roads() in Tools/Art/archipelago.py: through every node, sampled about every
    // two metres, with both end nodes counted twice. Those samples are the painted centreline.
    explicit FTrack(const FLink& Link)
    {
        const int Last=Link.Count-1;
        auto Node=[&](int Which)
        {
            const FKnot& Knot=Knots[Link.First+FMath::Clamp(Which,0,Last)];
            return V2(Knot.X,Knot.Y);
        };
        for(int J=0;J<Last;++J)
        {
            const V2 A=Node(J-1),B=Node(J),D=Node(J+1),E=Node(J+2);
            const int Cuts=int((D-B).Size()/2.)+2;
            for(int I=0;I<Cuts;++I)
            {
                const double T=double(I)/Cuts;
                Points.Add((B*2.+(D-A)*T+(A*2.-B*5.+D*4.-E)*(T*T)+(B*3.-A-D*3.+E)*(T*T*T))*50.);
            }
        }
        Points.Add(Node(Last)*100.);
        Mile.SetNumUninitialized(Points.Num());
        Mile[0]=0.;
        for(int K=1;K<Points.Num();++K)Mile[K]=Mile[K-1]+V2::Distance(Points[K-1],Points[K]);
    }
    double Length() const {return Mile.Last();}
    V2 At(double Run) const
    {
        const int K=FMath::Clamp(int(Algo::UpperBound(Mile,Run)),1,Mile.Num()-1);
        const double Span=Mile[K]-Mile[K-1];
        return FMath::Lerp(Points[K-1],Points[K],Span>0.?FMath::Clamp((Run-Mile[K-1])/Span,0.,1.):0.);
    }
    V2 Heading(double Run) const
    {
        return (At(FMath::Min(Run+.5*Pace,Length()))-At(FMath::Max(Run-.5*Pace,0.))).GetSafeNormal();
    }
};

// A straight piece of a centreline.
struct FSpan
{
    V2 A,B;
    float Head=0.f,Tail=0.f;    // cm of asphalt between each end and the closer end of its road
    int32 Road=0;
    // Squared distance to a point, and how far along the piece the closest spot lies.
    double Gap(V2 P,double& Along) const
    {
        const V2 D=B-A;
        Along=FMath::Clamp(((P-A)|D)/FMath::Max(D.SizeSquared(),1.e-9),0.,1.);
        return (P-A-D*Along).SizeSquared();
    }
};

// Pieces sorted into squares of ground. A square lists every piece that comes within Reach of
// it, so the one square under a point holds all that are that close.
struct FBins
{
    static constexpr double Pitch=1500.;
    static constexpr int Side=256;
    double Reach=0.;
    TArray<int32> First,Items;

    static int Slot(double A){return FMath::Clamp(FMath::FloorToInt32((A+NightReach::Half)/Pitch),0,Side-1);}

    // Two passes over the pieces. The first counts each square.
    void Sort(const TArray<FSpan>& Spans,double Within)
    {
        Reach=Within;
        First.Init(0,Side*Side+1);
        TArray<int32> Next;
        for(int Pass=0;Pass<2;++Pass)
        {
            for(int K=0;K<Spans.Num();++K)
            {
                const FSpan& Span=Spans[K];
                const int X0=Slot(FMath::Min(Span.A.X,Span.B.X)-Reach),X1=Slot(FMath::Max(Span.A.X,Span.B.X)+Reach);
                const int Y0=Slot(FMath::Min(Span.A.Y,Span.B.Y)-Reach),Y1=Slot(FMath::Max(Span.A.Y,Span.B.Y)+Reach);
                for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)
                {
                    if(Pass)Items[Next[X+Y*Side]++]=K;
                    else ++First[X+Y*Side+1];
                }
            }
            if(Pass)break;
            for(int K=0;K<Side*Side;++K)First[K+1]+=First[K];
            Items.SetNumUninitialized(First.Last());
            Next=First;
        }
    }
    // Calls Visit with every piece that may lie within Radius of P. A piece can come up twice.
    template<class TVisit> void Near(V2 P,double Radius,TVisit&& Visit) const
    {
        const double Wide=FMath::Max(0.,Radius-Reach);
        const int X0=Slot(P.X-Wide),X1=Slot(P.X+Wide),Y0=Slot(P.Y-Wide),Y1=Slot(P.Y+Wide);
        for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)
            for(int32 K=First[X+Y*Side];K<First[X+Y*Side+1];++K)Visit(Items[K]);
    }
};
static_assert(FBins::Pitch*FBins::Side==2.*NightReach::Half,"The squares cover the island exactly");

// One paved link. Seats stand on its centreline a stride apart, from one end of the asphalt to
// the other. Aside is the heading at a seat, turned a quarter from +X towards +Y.
struct FRoute
{
    int Link=0;
    int FirstSpan=0;
    double From=0.,Stride=Pace;
    TArray<V2> Seat,Aside;
};

struct FNetwork
{
    TArray<FTrack> Tracks;      // every link of the survey, paved or not
    TArray<FSpan> Lanes;        // all of their pieces, to find whatever joins or crosses a road
    FBins Junctions;
    TArray<FRoute> Routes;
    TArray<FSpan> Paved;        // the pieces that lie under asphalt
    FBins Index;
    double Laid=0.;

    FNetwork()
    {
        for(const FLink& Link:Links)Tracks.Emplace(Link);
        for(int K=0;K<Tracks.Num();++K)
        {
            const TArray<V2>& Line=Tracks[K].Points;
            for(int J=1;J<Line.Num();++J)Lanes.Add({Line[J-1],Line[J],0.f,0.f,K});
        }
        Junctions.Sort(Lanes,Meet);
        for(int K=0;K<Tracks.Num();++K)
        {
            const FLink& Link=Links[K];
            if(Link.Rank<=0 || Link.From<0 || Link.To<0)continue;
            const FTrack& Track=Tracks[K];
            // Asphalt stops short of the town at either end, which keeps its own square and
            // whatever stands on it. Where two paved roads leave a town side by side, each
            // begins once they are a full carriageway apart, so their ribbons never overlap.
            auto Free=[&](double Run)
            {
                const V2 P=Track.At(Run);
                for(int Town:{Link.From,Link.To})
                {
                    const FTown& Place=Towns[Town];
                    if(V2::DistSquared(P,V2(Place.X,Place.Y)*100.)<FMath::Square(Place.Ring*100.+Apron))return false;
                }
                bool Open=true;
                Junctions.Near(P,Abreast,[&](int32 Id)
                {
                    const FSpan& Other=Lanes[Id];
                    double Along;
                    if(Other.Road!=K && Links[Other.Road].Rank>0 && Other.Gap(P,Along)<Abreast*Abreast)Open=false;
                });
                return Open;
            };
            const int Count=FMath::FloorToInt32(Track.Length()/Pace),Mid=Count/2;
            if(Count<12 || !Free(Mid*Pace))continue;
            int Low=Mid,High=Mid;
            while(Low>0 && Free((Low-1)*Pace))--Low;
            while(High<Count && Free((High+1)*Pace))++High;
            // Each end settles between the last pace that is free and the first that is not.
            auto Settle=[&](double In,double Out)
            {
                for(int Pass=0;Pass<16;++Pass)
                {
                    const double Middle=.5*(In+Out);
                    (Free(Middle)?In:Out)=Middle;
                }
                return In;
            };
            const double Start=Low>0?Settle(Low*Pace,(Low-1)*Pace):0.;
            const double End=High<Count?Settle(High*Pace,(High+1)*Pace):High*Pace;
            const int Quads=FMath::RoundToInt32((End-Start)/Pace);
            if(Quads<10)continue;
            FRoute& Route=Routes.AddDefaulted_GetRef();
            Route.Link=K;
            Route.FirstSpan=Paved.Num();
            Route.From=Start;
            Route.Stride=(End-Start)/Quads;
            for(int J=0;J<=Quads;++J)
            {
                const double Run=Start+J*Route.Stride;
                const V2 Ahead=Track.Heading(Run);
                Route.Seat.Add(Track.At(Run));
                Route.Aside.Add(V2(-Ahead.Y,Ahead.X));
            }
            for(int J=0;J<Quads;++J)
            {
                const double Behind=FMath::Min(J,Quads-J)*Route.Stride,Beyond=FMath::Min(J+1,Quads-J-1)*Route.Stride;
                Paved.Add({Route.Seat[J],Route.Seat[J+1],float(Behind),float(Beyond),K});
            }
            Laid+=End-Start;
        }
        Index.Sort(Paved,Rim+.5*Shoulder+1.);
    }
};
const FNetwork& Network()
{
    static const FNetwork Net;
    return Net;
}

// How much of a wheel at P stands on asphalt.
double Grip(V2 P)
{
    if(FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y))>=NightReach::Half)return 0.;
    const FNetwork& Net=Network();
    const int Plot=FBins::Slot(P.X)+FBins::Slot(P.Y)*FBins::Side;
    double Least=FMath::Square(Rim+.5*Shoulder),Behind=0.;
    for(int32 K=Net.Index.First[Plot];K<Net.Index.First[Plot+1];++K)
    {
        const FSpan& Span=Net.Paved[Net.Index.Items[K]];
        double Along;
        const double Off=Span.Gap(P,Along);
        if(Off>=Least)continue;
        Least=Off;
        Behind=FMath::Lerp(double(Span.Head),double(Span.Tail),Along);
    }
    // Nothing close by leaves Behind at zero, and so does the very end of a road.
    if(Behind<=0.)return 0.;
    return (1.-FMath::SmoothStep(Rim-.5*Shoulder,Rim+.5*Shoulder,FMath::Sqrt(Least)))*FMath::SmoothStep(0.,Taper,Behind);
}

// Distance from P to the nearest link other than Own, as far as Limit.
double Apart(const FNetwork& Net,V2 P,int Own,double Limit)
{
    double Least=Limit*Limit;
    Net.Junctions.Near(P,Limit,[&](int32 Id)
    {
        const FSpan& Other=Net.Lanes[Id];
        double Along;
        if(Other.Road!=Own)Least=FMath::Min(Least,Other.Gap(P,Along));
    });
    return FMath::Sqrt(Least);
}
// The same from the line painted along one edge, counting only what lies out on that side of the
// road. A lane that ends on the centreline opens one edge and leaves the other alone.
double Beside(const FNetwork& Net,V2 Seat,V2 Out,int Own,double Limit)
{
    constexpr double Clear=150.;
    const V2 P=Seat+Out*(Rim-32.);
    double Least=Limit*Limit;
    Net.Junctions.Near(P,Limit,[&](int32 Id)
    {
        const FSpan& Other=Net.Lanes[Id];
        if(Other.Road==Own)return;
        const double NearA=(Other.A-Seat)|Out,NearB=(Other.B-Seat)|Out;
        if(FMath::Max(NearA,NearB)<Clear)return;
        FSpan Part=Other;
        if(NearA<Clear)Part.A=Other.A+(Other.B-Other.A)*((Clear-NearA)/(NearB-NearA));
        if(NearB<Clear)Part.B=Other.A+(Other.B-Other.A)*((Clear-NearA)/(NearB-NearA));
        double Along;
        Least=FMath::Min(Least,Part.Gap(P,Along));
    });
    return FMath::Sqrt(Least);
}

// Where a doorstep path walks onto a paved road: which road, how far along its asphalt, and
// whether from the side that Aside points to.
struct FMouth
{
    int Route;
    double Run,Hand;
};
TArray<FMouth> Doorsteps(const FNetwork& Net)
{
    // footpaths() in archipelago.py runs each path from a point in front of the door to the
    // survey sample closest to its elbow. Both follow from the lot. Only the bend between them
    // is drawn from a random stream, and so is whether a camp gets a path at all, which the
    // painted road field settles here: a path reads under 420 cm at its door, open ground over 600.
    TArray<FMouth> Mouths;
    for(const NightReach::FSite& Lot:NightReach::Lots())
    {
        const int Kind=Lot.Kind;
        if(Kind>=8 && Kind<18)continue;
        const bool Camp=Kind>=20 && Kind<28;
        const double Front=Kind==68?3200.:Kind>=40 && Kind<48?3100.:Kind>=50 && Kind<58?.84*Lot.Radius:Kind>=60 && Kind<68?1300.:
            Camp?650.:Kind>=30 && Kind<38?1680.:1010.;
        const V2 Face(FMath::Cos(Lot.Yaw),FMath::Sin(Lot.Yaw));
        // The hotel entrance is offset from the centreline stairs.
        const V2 Door=V2(Lot.Origin)+Face*Front+V2(-Face.Y,Face.X)*(Kind==68?780.:0.);
        const V2 Elbow=Door+Face*(Camp?500.:730.);
        int Road=INDEX_NONE,Spot=INDEX_NONE;
        double Least=MAX_dbl;
        for(int K=0;K<Net.Tracks.Num();++K)
        {
            const TArray<V2>& Line=Net.Tracks[K].Points;
            for(int J=0;J<Line.Num();++J)
            {
                const double Far=V2::DistSquared(Line[J],Elbow);
                if(Far<Least){Least=Far;Road=K;Spot=J;}
            }
        }
        if(Road==INDEX_NONE)continue;
        const V2 Foot=Net.Tracks[Road].Points[Spot],Walk=Foot-Door;
        if(Camp && (Walk.SizeSquared()>FMath::Square(7400.) || (Face|Walk)<0. || NightReach::Trail(Door)>500.f))continue;
        const int Paving=Net.Routes.IndexOfByPredicate([&](const FRoute& Each){return Each.Link==Road;});
        if(Paving==INDEX_NONE)continue;
        const FRoute& Route=Net.Routes[Paving];
        const int Last=Route.Seat.Num()-1;
        const double Run=Net.Tracks[Road].Mile[Spot]-Route.From;
        if(Run<Route.Stride || Run>(Last-1)*Route.Stride)continue;
        const V2 Aside=Route.Aside[FMath::Clamp(FMath::RoundToInt32(Run/Route.Stride),0,Last)];
        Mouths.Add({Paving,Run,(Walk|Aside)>0.?-1.:1.});
    }
    return Mouths;
}

// What the painted lines do at one cross-section.
struct FPost
{
    float Centre,Body,Edge[2];
};
// A corner of the ribbon: where it lies, and what the surface there has to know.
struct FCorner
{
    double X,Y;
    float Across,Along,Centre,Body,Edge;
};
FCorner Blend(const FCorner& A,const FCorner& B,double T)
{
    const float W=float(T);
    return {A.X+(B.X-A.X)*T,A.Y+(B.Y-A.Y)*T,A.Across+(B.Across-A.Across)*W,A.Along+(B.Along-A.Along)*W,
            A.Centre+(B.Centre-A.Centre)*W,A.Body+(B.Body-A.Body)*W,A.Edge+(B.Edge-A.Edge)*W};
}
// One triangle of the ribbon, the bay it belongs to and the dice of that bay.
struct FFacet
{
    FCorner Corner[3];
    int32 Bay;
    uint8 Dice[2];
};
// Keeps the part of a polygon where Side is not negative. It can gain one corner.
template<class TSide>
int Trim(const FCorner* From,int Count,FCorner* To,TSide Side)
{
    int Kept=0;
    for(int K=0;K<Count;++K)
    {
        const FCorner& A=From[K];
        const FCorner& B=From[K+1<Count?K+1:0];
        const double DA=Side(A),DB=Side(B);
        if(DA>=0.)To[Kept++]=A;
        if((DA<0.)!=(DB<0.))To[Kept++]=Blend(A,B,DA/(DA-DB));
    }
    return Kept;
}

// The light on the ground at a point, as the terrain tile there takes it: the corners of its
// triangle carry slopes measured across two cells, and the triangle blends the three.
FVector Slope(double X,double Y)
{
    constexpr double Cell=NightReach::Pitch;
    constexpr int Last=NightReach::Grid-1;
    const double U=FMath::Clamp((X+NightReach::Half)/Cell,0.,double(NightReach::Grid));
    const double W=FMath::Clamp((Y+NightReach::Half)/Cell,0.,double(NightReach::Grid));
    const int I=FMath::Min(int(U),Last),J=FMath::Min(int(W),Last);
    const double DX=U-I,DY=W-J;
    auto Node=[&](int Column,int Row)
    {
        const double PX=Column*Cell-NightReach::Half,PY=Row*Cell-NightReach::Half;
        return FVector(NightReach::Height(PX-Cell,PY)-NightReach::Height(PX+Cell,PY),
                       NightReach::Height(PX,PY-Cell)-NightReach::Height(PX,PY+Cell),2.*Cell).GetSafeNormal();
    };
    const FVector A=Node(I,J),B=DX>DY?Node(I+1,J):Node(I,J+1),D=Node(I+1,J+1);
    return (A+(B-A)*FMath::Abs(DX-DY)+(D-A)*FMath::Min(DX,DY)).GetSafeNormal();
}
}

double Stray(FVector2D P,double Limit)
{
    const FNetwork& Net=Network();
    double Least=Limit*Limit;
    Net.Index.Near(P,Limit,[&](int32 Id)
    {
        double Along;
        Least=FMath::Min(Least,Net.Paved[Id].Gap(P,Along));
    });
    return FMath::Sqrt(Least);
}

bool Guide(FVector2D Here,FVector2D Goal,double LookAhead,FVector2D& Point)
{
    const FNetwork& Net=Network();
    const V2 Toward=(Goal-Here).GetSafeNormal();
    if(Toward.IsNearlyZero())return false;
    constexpr double Catchment=2180.;
    int Best=INDEX_NONE;
    double Score=MAX_dbl,Fraction=0.,Sign=1.;
    Net.Index.Near(Here,Catchment,[&](int32 Id)
    {
        const auto& Leg=Net.Paved[Id];
        double Along;
        const double Gap=Leg.Gap(Here,Along);
        if(Gap>Catchment*Catchment || Gap>Score)return;
        const double Alignment=Toward|(Leg.B-Leg.A).GetSafeNormal();
        const double Merit=FMath::Abs(Alignment);
        if(Merit<FMath::Lerp(.61,.84,Gap/FMath::Square(Catchment)))return;
        const double Price=Gap+(1.-Merit)*FMath::Square(880.);
        if(Price>=Score)return;
        Best=Id;
        Score=Price;
        Sign=Alignment<0.?-1.:1.;
        Fraction=Along;
    });
    if(Best==INDEX_NONE)return false;
    const FRoute* Route=Net.Routes.FindByPredicate([&](const FRoute& It){return It.Link==Net.Paved[Best].Road;});
    if(!Route)return false;
    const double Running=(Best-Route->FirstSpan+Fraction)*Route->Stride;
    const double Distance=Running+LookAhead*Sign;
    if(Distance<0. || Distance>(Route->Seat.Num()-1)*Route->Stride)return false;
    const FTrack& Track=Net.Tracks[Route->Link];
    const auto Tangent=Track.Heading(Route->From+Distance)*Sign;
    Point=Track.At(Route->From+Distance)+V2(-Tangent.Y,Tangent.X)*58.;
    return (Toward|(Point-Here).GetSafeNormal())>.30;
}

TArray<FVector2D> CaravanLoop()
{
    // The eastern spoke has a wide verge and no building lots across
    // the road. Turn back before either market instead of cutting through
    // the centre of the square or snapping the wagon around at a node.
    const FNetwork& Net=Network();
    const auto* Road=Net.Routes.FindByPredicate([](const FRoute& It)
        {return Links[It.Link].From==0 && Links[It.Link].To==5;});
    TArray<V2> Loop;
    if(!Road)return Loop;
    const auto& Track=Net.Tracks[Road->Link];
    constexpr double TurnRadius=236.;
    const double Low=FMath::Max(5700.,Road->From+1260.);
    const double High=FMath::Min(Track.Length()-5700.,Road->From+Road->Stride*(Road->Seat.Num()-1)-1260.);
    if(High-Low<6000.)return Loop;
    const int Count=FMath::CeilToInt((High-Low)/Pace);
    constexpr int Steps=24;
    Loop.Reserve(2*(Count+Steps));
    // First run inward so that the caravan spends most of the opening
    // phases moving toward safety. Avoid a duplicate endpoint at the seam.
    for(double Sign:{-1.,1.})
    {
        const double Start=Sign<0.?High:Low,End=Sign<0.?Low:High;
        for(int I=0;I<=Count;++I)
        {
            const double Run=FMath::Lerp(Start,End,double(I)/Count);
            const V2 D=Track.Heading(Run)*Sign;
            const double Offset=FMath::Lerp(TurnRadius,88.,FMath::SmoothStep(0.,1850.,FMath::Min(Run-Low,High-Run)));
            Loop.Add(Track.At(Run)+V2(-D.Y,D.X)*Offset);
        }
        const V2 Pole=Track.At(End),D=Track.Heading(End)*Sign,Side(-D.Y,D.X);
        for(int I=1;I<Steps;++I)
        {
            const double A=UE_DOUBLE_PI*I/Steps;
            Loop.Add(Pole+(Side*FMath::Cos(A)+D*FMath::Sin(A))*TurnRadius);
        }
    }
    return Loop;
}

#if !UE_BUILD_SHIPPING
bool Audit()
{
    const FNetwork& Net=Network();
    int Coast=0,Spokes=0,Branches=0,Samples=0,Lost=0,Misses=0;
    for(const FRoute& Road:Net.Routes)
    {
        if(Links[Road.Link].Rank==2)++Coast;
        if(Links[Road.Link].Rank==1)++Spokes;
        for(int I=2;I<Road.Seat.Num()-2;I+=2)
        {
            const V2 P=Road.Seat[I];
            const V2 Side=Road.Aside[I];
            ++Samples;
            if(Grip(P)<.999 || Stray(P,550.)>1. || NightReach::Trail(P)>450.)++Lost;
            for(double Sign:{-1.,1.})
            {
                const V2 Step=Side*Sign;
                const double Near=Grip(P+Step*241.),Edge=Grip(P+Step*300.),Far=Grip(P+Step*365.);
                if(Near<.999 || Edge<.39 || Edge>.62 || Far>.001)++Misses;
            }
        }
    }
    for(int K=0;K<Net.Tracks.Num();++K)
        if(Links[K].Rank==0)
        {
            ++Branches;
            const FTrack& Track=Net.Tracks[K];
            int Free=0;
            for(double D=0.;D<Track.Length();D+=512.)if(Grip(Track.At(D))<.01)++Free;
            if(!Free)++Lost;
        }
    UE_LOG(LogTemp,Display,TEXT("Road survey %d circuit, %d spokes, %d dirt, %.3f km, %d asphalt samples, %d gaps, %d shoulder errors"),
           Coast,Spokes,Branches,Net.Laid*.00001,Samples,Lost,Misses);
    return Coast==8 && Spokes==6 && Branches==18 && Samples>1500 && Lost==0 && Misses==0;
}
#endif

void Lay(TArray<FSlab>& Slabs)
{
    const double Began=FPlatformTime::Seconds();
    const FNetwork& Net=Network();
    NightReach::Preload();
    const TArray<FMouth> Mouths=Doorsteps(Net);

    // A ribbon of two triangles between each pair of seats. The lines lift off the road
    // wherever something else arrives: at both ends, where another link joins or crosses, and
    // along one edge at every doorstep path. Nothing painted ever runs over dirt.
    TArray<FFacet> Facets;
    Facets.Reserve(2*Net.Paved.Num());
    int32 Bays=0;
    double Strayed=0.,Lowest=MAX_dbl;
    for(int R=0;R<Net.Routes.Num();++R)
    {
        const FRoute& Route=Net.Routes[R];
        const int Last=Route.Seat.Num()-1;
        TArray<FPost> Posts;
        Posts.SetNumUninitialized(Last+1);
        for(int J=0;J<=Last;++J)
        {
            const V2 Seat=Route.Seat[J];
            const double Run=J*Route.Stride,Behind=FMath::Min(J,Last-J)*Route.Stride;
            FPost& Post=Posts[J];
            Post.Body=float(FMath::Clamp(Behind/Whole,0.,1.));
            Post.Centre=float(FMath::SmoothStep(900.,1500.,Behind)*FMath::SmoothStep(350.,700.,Apart(Net,Seat,Route.Link,700.)));
            for(int Side=0;Side<2;++Side)
            {
                const double Hand=Side?-1.:1.;
                double Show=FMath::SmoothStep(700.,1300.,Behind)*
                    FMath::SmoothStep(330.,560.,Beside(Net,Seat,Route.Aside[J]*Hand,Route.Link,560.));
                for(const FMouth& Mouth:Mouths)
                    if(Mouth.Route==R && Mouth.Hand==Hand)Show*=FMath::SmoothStep(170.,330.,FMath::Abs(Run-Mouth.Run));
                Post.Edge[Side]=float(Show);
            }
            Strayed=FMath::Max(Strayed,double(NightReach::Trail(Seat)));
            Lowest=FMath::Min(Lowest,NightReach::Height(Seat.X,Seat.Y));
        }
        for(int J=0;J<Last;++J)
        {
            // Along counts in nominal paces, so every bay reads 0 to 900 whatever its stride.
            const int Step=J%PerBay;
            const int32 Bay=Bays+J/PerBay;
            uint32 Hash=(uint32(Route.Link+1)*73856093u)^(uint32(J/PerBay)*19349663u);
            Hash=(Hash^(Hash>>13))*0x5bd1e995u;
            Hash^=Hash>>15;
            auto Corner=[&](int At,int Side)->FCorner
            {
                const double Reach=(Side?-1.:1.)*(Rim+Brim);
                const V2 Place=Route.Seat[At]+Route.Aside[At]*Reach;
                return {Place.X,Place.Y,float(Reach),float((Step+At-J)*Pace),Posts[At].Centre,Posts[At].Body,Posts[At].Edge[Side]};
            };
            const FCorner A=Corner(J,0),B=Corner(J,1),D=Corner(J+1,1),E=Corner(J+1,0);
            Facets.Add({{A,B,D},Bay,{uint8(Hash),uint8(Hash>>8)}});
            Facets.Add({{A,D,E},Bay,{uint8(Hash),uint8(Hash>>8)}});
        }
        Bays+=(Last+PerBay-1)/PerBay;
    }
    checkf(Bays<65536,TEXT("Too many bays of road for one key"));

    // The ground is flat within each triangle of the terrain and folds along its edges. Cut to
    // those triangles, every piece of pavement is parallel to the ground under it, a constant
    // lift above. It cannot float over a hollow or sink into a crest, and it shares one depth
    // order with the terrain from any distance. Pieces go to the terrain tile they lie on.
    constexpr int Tile=128,Tiles=NightReach::Grid/Tile;
    constexpr double Cell=NightReach::Pitch;
    auto Column=[&](double A){return FMath::FloorToInt32((A+NightReach::Half)/Cell);};
    TArray<TArray<int32>> Buckets;
    Buckets.SetNum(Tiles*Tiles);
    for(int32 K=0;K<Facets.Num();++K)
    {
        const FCorner* C=Facets[K].Corner;
        const int X0=FMath::Clamp(Column(FMath::Min3(C[0].X,C[1].X,C[2].X))/Tile,0,Tiles-1);
        const int X1=FMath::Clamp(Column(FMath::Max3(C[0].X,C[1].X,C[2].X))/Tile,0,Tiles-1);
        const int Y0=FMath::Clamp(Column(FMath::Min3(C[0].Y,C[1].Y,C[2].Y))/Tile,0,Tiles-1);
        const int Y1=FMath::Clamp(Column(FMath::Max3(C[0].Y,C[1].Y,C[2].Y))/Tile,0,Tiles-1);
        for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)Buckets[X+Y*Tiles].Add(K);
    }
    TArray<FSlab> Cut;
    Cut.SetNum(Tiles*Tiles);
    ParallelFor(Cut.Num(),[&](int32 Index)
    {
        const TArray<int32>& Bucket=Buckets[Index];
        if(Bucket.IsEmpty())return;
        FSlab& Slab=Cut[Index];
        const int TX=Index%Tiles*Tile,TY=Index/Tiles*Tile;
        // Corners settle on a lattice of 1/32 cm, which a float holds exactly this far from the
        // origin. Two cuts that reach the same spot by different sums share one corner, as long as
        // they belong to the same bay. Across a bay the place is the same and the paint is not.
        TMap<uint64,int32> Seen;
        Seen.Reserve(8*Bucket.Num());
        auto Vertex=[&](const FCorner& Corner,double OX,double OY,const FFacet& Facet)
        {
            const int64 QX=FMath::RoundToInt64((OX+Corner.X*Cell)*32.),QY=FMath::RoundToInt64((OY+Corner.Y*Cell)*32.);
            const uint64 Key=uint64(QX+8388608)|(uint64(QY+8388608)<<24)|(uint64(Facet.Bay)<<48);
            if(const int32* Old=Seen.Find(Key))return *Old;
            const double X=QX/32.,Y=QY/32.;
            const FVector Up=Slope(X,Y);
            const int32 Fresh=Slab.P.Add(FVector(X,Y,NightReach::Height(X,Y)+Lift));
            Slab.N.Add(Up);
            Slab.Lane.Emplace(Corner.Across,Corner.Along);
            Slab.Gate.Emplace(Corner.Centre,Corner.Body);
            // The last is the shade that the terrain gives its own slopes.
            Slab.Tint.Emplace(Facet.Dice[0]/255.f,Facet.Dice[1]/255.f,Corner.Edge,float(FMath::Clamp(.969+.53*(Up.Z-.93),.68,1.)));
            Seen.Add(Key,Fresh);
            return Fresh;
        };
        for(int32 Id:Bucket)
        {
            const FFacet& Facet=Facets[Id];
            const FCorner* C=Facet.Corner;
            const bool Turned=(C[1].X-C[0].X)*(C[2].Y-C[0].Y)-(C[1].Y-C[0].Y)*(C[2].X-C[0].X)>0.;
            const int X0=FMath::Max(TX,Column(FMath::Min3(C[0].X,C[1].X,C[2].X))),X1=FMath::Min(TX+Tile-1,Column(FMath::Max3(C[0].X,C[1].X,C[2].X)));
            const int Y0=FMath::Max(TY,Column(FMath::Min3(C[0].Y,C[1].Y,C[2].Y))),Y1=FMath::Min(TY+Tile-1,Column(FMath::Max3(C[0].Y,C[1].Y,C[2].Y)));
            for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)
            {
                // In units of this cell. Collision and terrain split it from its low corner to its
                // high one, so the pavement is cut to the square and then along that diagonal.
                const double OX=X*Cell-NightReach::Half,OY=Y*Cell-NightReach::Half;
                FCorner Loop[2][16];
                for(int K=0;K<3;++K)
                {
                    Loop[0][K]=C[K];
                    Loop[0][K].X=(C[K].X-OX)/Cell;
                    Loop[0][K].Y=(C[K].Y-OY)/Cell;
                }
                int Count=Trim(Loop[0],3,Loop[1],[](const FCorner& Q){return Q.X;});
                Count=Trim(Loop[1],Count,Loop[0],[](const FCorner& Q){return 1.-Q.X;});
                Count=Trim(Loop[0],Count,Loop[1],[](const FCorner& Q){return Q.Y;});
                Count=Trim(Loop[1],Count,Loop[0],[](const FCorner& Q){return 1.-Q.Y;});
                if(Count<3)continue;
                for(int Fold=0;Fold<2;++Fold)
                {
                    FCorner Piece[16];
                    const int Sides=Fold?Trim(Loop[0],Count,Piece,[](const FCorner& Q){return Q.Y-Q.X;})
                                        :Trim(Loop[0],Count,Piece,[](const FCorner& Q){return Q.X-Q.Y;});
                    if(Sides<3)continue;
                    double Area=0.;
                    for(int K=2;K<Sides;++K)
                        Area+=(Piece[K-1].X-Piece[0].X)*(Piece[K].Y-Piece[0].Y)-(Piece[K-1].Y-Piece[0].Y)*(Piece[K].X-Piece[0].X);
                    // Less than a twentieth of a square centimetre is a sliver along a shared edge.
                    if(FMath::Abs(Area)*Cell*Cell<.1)continue;
                    int32 Ids[16];
                    for(int K=0;K<Sides;++K)Ids[K]=Vertex(Piece[K],OX,OY,Facet);
                    // Wound like the terrain, which is seen from above.
                    for(int K=2;K<Sides;++K)
                    {
                        const int32 A=Ids[0],B=Ids[Turned?K:K-1],D=Ids[Turned?K-1:K];
                        if(A==B || B==D || D==A)continue;
                        Slab.I.Add(A);
                        Slab.I.Add(B);
                        Slab.I.Add(D);
                    }
                }
            }
        }
    });

    int32 Corners=0,Triangles=0;
    Slabs.Reset();
    for(FSlab& Slab:Cut)
    {
        if(Slab.I.IsEmpty())continue;
        Corners+=Slab.P.Num();
        Triangles+=Slab.I.Num()/3;
        Slabs.Add(MoveTemp(Slab));
    }
    UE_LOG(LogTemp,Display,TEXT("Night paving. %d roads and %.2f km of asphalt in %d slabs, %d corners, %d triangles, %d doorsteps, %.1f ms. Lowest %.0f cm, painted road within %.0f cm"),
        Net.Routes.Num(),Net.Laid*1.e-5,Slabs.Num(),Corners,Triangles,Mouths.Num(),1000.*(FPlatformTime::Seconds()-Began),Lowest,Strayed);
    // The painted field is coarse, but it never reads this far from a road that it follows.
    if(Strayed>450.)UE_LOG(LogTemp,Warning,TEXT("NightPaving.inl does not follow the roads in Lantern.pni. Run Tools/Art/highway.py"));
}

UProceduralMeshComponent* FSlab::Render(USceneComponent* Root) const
{
    auto* Road=NewObject<UProceduralMeshComponent>(Root->GetOwner(),NAME_None,RF_Transient);
    Road->SetupAttachment(Root);
    Road->SetMobility(EComponentMobility::Static);
    Road->SetCanEverAffectNavigation(false);
    Road->SetGenerateOverlapEvents(false);
    Road->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Road->SetCastShadow(false);
    Road->bUseAsOccluder=false;
    Road->RegisterComponent();
    Road->CreateMeshSection_LinearColor(0,P,I,N,Lane,Gate,{},{},Tint,{},false,false);
    // Until Tools/Art/paving.py has been baked the roads are plain tar: no paint, and a straight edge.
    static bool Unbaked=false;
    UMaterialInterface* Coat=Unbaked?nullptr:Reef::Material(TEXT("Paving"));
    if(Coat)
    {
        Road->SetMaterial(0,Coat);
        return Road;
    }
    if(!Unbaked)UE_LOG(LogTemp,Warning,TEXT("M_Paving is missing, so paved roads are drawn as plain tar. Bake Tools/Art/paving.py"));
    Unbaked=true;
    if(UMaterialInterface* Plain=Reef::Material(TEXT("Color")))
        if(UMaterialInstanceDynamic* Tar=Road->CreateDynamicMaterialInstance(0,Plain))
        {
            Tar->SetVectorParameterValue(TEXT("Color"),FLinearColor(.075f,.072f,.105f));
            Tar->SetScalarParameterValue(TEXT("Roughness"),.9f);
            Tar->SetScalarParameterValue(TEXT("Glow"),.059f);
        }
    return Road;
}
}

namespace NightReach
{
float Paved(FVector2D P)
{
    return float(NightPaving::Grip(P));
}
}
