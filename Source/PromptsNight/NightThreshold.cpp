#include "NightLandscape.h"
#include "NightCourt.h"
#include "Misc/App.h"

// The eight keeps have the broadest clearances on the island. Bring the
// edge of each biome up to the masonry, leaving the worn entrances open.
// Every substantial piece of cover has one HP group. Small tufts, litter
// and the stones set into paths are part of the ground.
namespace NightThreshold
{
namespace
{
using V=FVector;
using XY=FVector2D;
using Ink=Reef::FPaint;
using Mesh=Reef::FReefMesh;
constexpr double Tau=UE_DOUBLE_TWO_PI;
struct FColours {uint32 Dark,Stone,Pale,Herb,Tip,Bloom,Trim;};
constexpr FColours Colours[]={
    {0x423733,0x847e6b,0xe7d7ac,0x367134,0x99c547,0xffe9b2,0xc34a35},
    {0x293453,0x67779b,0xecfaff,0x27707f,0x89cfd8,0xff5656,0x45759b},
    {0x413049,0xa78484,0xf2d1b5,0x216452,0x80c694,0xff73a0,0xd69553},
    {0x4e2426,0xa16852,0xefd494,0x843830,0xf07121,0xffbd3a,0x087a80},
    {0x693326,0xc7714b,0xffda93,0x59723c,0x94ba54,0xff7455,0x277eac},
    {0x5a4235,0xa7906e,0xece0bd,0x9f8b29,0xe7c541,0xffefe0,0xc64b39},
    {0x533580,0x8177aa,0xc0eff7,0x3c8fae,0x70eaec,0xffb9ec,0xd39e43},
    {0x392c50,0x776386,0xc8a2b1,0x296074,0x8b93dc,0x44fdd4,0xbc6388}
};
inline V Up(double Z){return V(0,0,Z);}
inline V Radial(double Angle){return V(cos(Angle),sin(Angle),0);}
inline FQuat Turn(double Angle){return FQuat(V::UpVector,Angle);}
inline Ink Tint(uint32 Hex,double Scale)
{
    auto C=Reef::Dye(Hex,0.f);
    return Ink(C*float(Scale),.86f);
}

// ---- Builders. All of these take world points. ------------------------------------------
//
// The finish of a paint is more than its look. A footstep reads it, with the colour, from the
// first corner of the triangle under the sole, and the engraver from the first corner of a
// whole shape. So a shade never touches the finish. On the verge, where the colour tells one
// ground from another, that corner also keeps the plain paint.

inline Ink Shade(Ink Paint,double Light)
{
    const float Glow=Paint.Color.A;
    Paint.Color*=float(Light);
    Paint.Color.A=Glow;
    return Paint;
}
// Leans towards another colour. The finish and the glow stay.
inline Ink Wash(Ink Paint,const Ink& Toward,double T)
{
    const float Glow=Paint.Color.A;
    Paint.Color=FMath::Lerp(Paint.Color,Toward.Color,float(FMath::Clamp(T,0.,1.)));
    Paint.Color.A=Glow;
    return Paint;
}
// A number from 0 to 1 that belongs to a place. Shapes vary by this, so that neither of the
// two streams draws one number more than it always did.
inline double Chance(V P,int K)
{
    return FMath::Frac(FMath::Abs(sin(P.X*.01731+P.Y*.02377+K*12.9898+4.1414))*43758.5453);
}

// Lights all corners from First on, and the triangles from Start on, as one soft body.
inline void Soften(Mesh& M,int First,int Start)
{
    for(int K=First;K<M.P.Num();++K)M.N[K]=V::ZeroVector;
    for(int T=Start;T<M.I.Num();T+=3)
    {
        const int A=M.I[T],B=M.I[T+1],D=M.I[T+2];
        const V Face=(M.P[D]-M.P[A])^(M.P[B]-M.P[A]);
        for(int Corner:{A,B,D})M.N[Corner]+=Face;
    }
    for(int K=First;K<M.P.Num();++K)M.N[K]=M.N[K].GetSafeNormal(1.e-12,V::UpVector);
}
// One soft skin over a grid. Form gives a corner by row and column, and Tone its paint. It looks
// along column x row: columns run anticlockwise round a body and rows climb it. A row drawn
// together into a point takes a single corner.
template<class TForm,class TTone>
void Mould(Mesh& M,int Rows,int Cols,bool Closed,TForm Form,TTone Tone)
{
    const int Ring=Closed?Cols:Cols+1,Half=Ring/2,First=M.P.Num(),Start=M.I.Num();
    TArray<FIntPoint,TInlineAllocator<32>> Lines;    // first corner of a row, and its stride
    for(int J=0;J<=Rows;++J)
    {
        const V Heart=Form(J,Half);
        const bool Point=Heart.Equals(Form(J,0),.001) && Heart.Equals(Form(J,Ring-1),.001);
        Lines.Emplace(M.P.Num(),Point?0:1);
        if(Point)M.Vertex(Heart,V::ZeroVector,Tone(J,Half));
        else for(int K=0;K<Ring;++K)M.Vertex(Form(J,K),V::ZeroVector,Tone(J,K));
    }
    auto Corner=[&](int J,int K){return Lines[J].X+Lines[J].Y*(K%Ring);};
    auto Face=[&](int A,int B,int D){if(A!=B && B!=D && D!=A)M.Tri(A,B,D);};
    for(int J=0;J<Rows;++J)for(int K=0;K<Cols;++K)
    {
        const int A=Corner(J,K),B=Corner(J,K+1),D=Corner(J+1,K+1),E=Corner(J+1,K);
        Face(A,D,B);
        Face(A,E,D);
    }
    Soften(M,First,Start);
}

/** One ring of a turned form: radius, height up the axis and paint. The same ring written
 *  twice is a seam, where the colour and the light may break. */
struct FRing
{
    double R,Z;
    Ink Paint;
};
/** The plan of a turned form. Dent presses in every second step, which makes petals and lobes.
 *  Square is 2 for a circle and climbs towards a box. Slim narrows it along Y. */
struct FPlan
{
    int Steps=16;
    double Dent=0.,Square=2.,Slim=1.;
};
inline void Spin(Mesh& M,V Foot,const FQuat& Pose,const FPlan& Plan,std::initializer_list<FRing> Rings)
{
    TArray<XY,TInlineAllocator<40>> Rim;
    for(int K=0;K<Plan.Steps;++K)
    {
        const double A=K*Tau/Plan.Steps,X=cos(A),Y=sin(A);
        const double Reach=Plan.Square==2.?1.:pow(pow(FMath::Abs(X),Plan.Square)+pow(FMath::Abs(Y),Plan.Square),-1./Plan.Square);
        Rim.Add(XY(X,Y*Plan.Slim)*(Reach*(K%2?1.-Plan.Dent:1.)));
    }
    const FRing* Cut=Rings.begin();
    const int Count=int(Rings.size());
    for(int Low=0;Low+1<Count;)
    {
        // Each run between two seams is a skin of its own.
        int High=Low+1;
        while(High+1<Count && (Cut[High].R!=Cut[High+1].R || Cut[High].Z!=Cut[High+1].Z))++High;
        Mould(M,High-Low,Plan.Steps,true,[&](int J,int K)
        {
            const FRing& Here=Cut[Low+J];
            return Foot+Pose.RotateVector(V(Rim[K].X*Here.R,Rim[K].Y*Here.R,Here.Z));
        },[&](int J,int){return Cut[Low+J].Paint;});
        Low=High+1;
    }
}

/** A corner of a cut face, and how brightly it is painted. */
struct FNook
{
    V P;
    double Light=1.;
};
// One cut face of a stone, corners anticlockwise from outside. It keeps its edges. The light
// only leans a few degrees away from the heart of the stone, so that a face rolls a little
// instead of lying dead, and it still counts as flat to the engraver.
inline void Facet(Mesh& M,std::initializer_list<FNook> Loop,const Ink& Paint,V Heart,double Rub=.2)
{
    const FNook* At=Loop.begin();
    const int First=M.P.Num(),Count=int(Loop.size());
    V Out=V::ZeroVector;
    for(int J=1;J+1<Count;++J)Out+=(At[J].P-At[0].P)^(At[J+1].P-At[0].P);
    Out=Out.GetSafeNormal(1.e-12,V::UpVector);
    for(int J=0;J<Count;++J)
    {
        const V Away=(At[J].P-Heart).GetSafeNormal();
        M.Vertex(At[J].P,(Out+(Away-Out*(Away|Out))*Rub).GetSafeNormal(),Shade(Paint,At[J].Light));
    }
    for(int J=1;J+1<Count;++J)M.Tri(First,First+J+1,First+J);
}
// A squared block with its arrises and corners struck off by Bevel. Foot is the middle of its base
// and Taper draws in the top. Every side stays flat and every edge stays crisp, for the
// strips between the sides are cut faces too. Buried leaves out what looks towards -X.
inline void Hewn(Mesh& M,V Foot,const FQuat& Pose,V Half,double Bevel,const Ink& Paint,double Taper=0.,bool Buried=false)
{
    const V Heart=Foot+Pose.RotateVector(V(0.,0.,Half.Z));
    const Ink Edge=Shade(Paint,1.18);
    // A corner of the side that looks along one axis, drawn in along the other two.
    auto On=[&](V Way,int Side)
    {
        V Local=Way*Half;
        for(int Axis=0;Axis<3;++Axis)if(Axis!=Side)Local[Axis]-=Way[Axis]*Bevel;
        const double Draw=1.-Taper*(.5+.5*Local.Z/Half.Z);
        return FNook{Heart+Pose.RotateVector(V(Local.X*Draw,Local.Y*Draw,Local.Z)),Way.Z<0.?.8:1.};
    };
    for(int Side=0;Side<3;++Side)for(double S:{-1.,1.})
    {
        const int Next=(Side+1)%3,Last=(Side+2)%3;
        const bool Hidden=Buried && Side==0 && S<0.;
        auto Way=[&](double A,double B)
        {
            V Corner=V::ZeroVector;
            Corner[Side]=S;
            Corner[Next]=A;
            Corner[Last]=B;
            return Corner;
        };
        if(!Hidden)Facet(M,{On(Way(-S,-1.),Side),On(Way(S,-1.),Side),On(Way(S,1.),Side),On(Way(-S,1.),Side)},Paint,Heart,.1);
        // The arrises between this side and the next. Each of the twelve comes up once.
        for(double E:{-1.,1.})
        {
            if(Hidden || (Buried && Next==0 && E<0.))continue;
            const V Low=Way(E,-1.),High=Way(E,1.);
            if(S*E>0.)Facet(M,{On(Low,Side),On(Low,Next),On(High,Next),On(High,Side)},Edge,Heart,.1);
            else Facet(M,{On(Low,Next),On(Low,Side),On(High,Side),On(High,Next)},Edge,Heart,.1);
        }
    }
    for(int K=0;K<8;++K)
    {
        const V Way(K&1?1.:-1.,K&2?1.:-1.,K&4?1.:-1.);
        if(Buried && Way.X<0.)continue;
        if(Way.X*Way.Y*Way.Z>0.)Facet(M,{On(Way,0),On(Way,1),On(Way,2)},Edge,Heart,.1);
        else Facet(M,{On(Way,0),On(Way,2),On(Way,1)},Edge,Heart,.1);
    }
}
// A sawn post with its four arrises planed off. Half is half its thickness, and both of its ends
// have to be out of sight. The engraver lays a grain on painted timber only if a face has another
// one square to it, with two corners in common. Without the arrises that is the cap, so the cap
// comes in the middle of the four sides. The planed strips end a hair above it and stay smooth.
inline void Planed(Mesh& M,V Foot,const FQuat& Pose,double Half,double Bevel,double Tall,const Ink& Paint)
{
    const V Heart=Foot+Pose.RotateVector(Up(.5*Tall));
    // Two corners to a side, anticlockwise.
    auto On=[&](int K,double Z)
    {
        return Foot+Pose.RotateVector(Turn(K%8/2*Tau*.25).RotateVector(V(Half,(K%2?1.:-1.)*(Half-Bevel),Z)));
    };
    auto Strip=[&](int K,double Top,double Light)
    {
        Facet(M,{{On(K,0.),.84*Light},{On(K+1,0.),.84*Light},{On(K+1,Top),Light},{On(K,Top),Light}},Paint,Heart,.1);
    };
    Strip(0,Tall,1.);
    Strip(2,Tall,1.);
    Facet(M,{{On(0,Tall)},{On(1,Tall)},{On(2,Tall)},{On(3,Tall)},{On(4,Tall)},{On(5,Tall)},{On(6,Tall)},{On(7,Tall)}},Paint,Heart,.1);
    Strip(4,Tall,1.);
    Strip(6,Tall,1.);
    for(int K=1;K<8;K+=2)Strip(K,Tall+.2,1.2);
}
// A small piece of stone such as a finger, sawn Half to either side of one outline that runs
// anticlockwise about Z of Pose. Every face keeps its edges. The last corner is out of sight, so no
// side runs to it or away from it. The sawn faces are dark, since most of them look at the next piece.
inline void Sawn(Mesh& M,V Foot,const FQuat& Pose,double Half,const Ink& Paint,std::initializer_list<XY> Outline)
{
    const XY* Line=Outline.begin();
    const int Last=int(Outline.size())-1;
    auto On=[&](int K,double Side){return Foot+Pose.RotateVector(V(Line[K].X,Line[K].Y,Side*Half));};
    const V Heart=(On(0,0.)+On(Last,0.))*.5;
    for(int K=0;K+1<Last;++K)
    {
        const double Light=1.16-.12*FMath::Abs(K-1);
        Facet(M,{{On(K,-1.),Light},{On(K+1,-1.),Light},{On(K+1,1.),Light},{On(K,1.),Light}},Paint,Heart,.1);
    }
    for(double Side:{-1.,1.})
    {
        const int First=M.P.Num();
        for(int K=0;K<=Last;++K)M.Vertex(On(Side>0.?K:Last-K,Side),Pose.GetAxisZ()*Side,Shade(Paint,.56));
        for(int K=1;K<Last;++K)M.Tri(First,First+K+1,First+K);
    }
}
// A point on the smooth way through a few knots, so many spans from the first.
inline V Through(TConstArrayView<V> Knots,double Spans)
{
    const int Last=Knots.Num()-1,K=FMath::Clamp(int(Spans),0,Last-1);
    const double U=Spans-K;
    const V A=Knots[FMath::Max(K-1,0)],B=Knots[K],D=Knots[K+1],E=Knots[FMath::Min(K+2,Last)];
    return B+((D-A)+((A*2.-B*5.+D*4.-E)+((B-D)*3.+E-A)*U)*U)*(.5*U);
}
// A round stem on a smooth way through some knots, with so many cuts to a span. The ring is
// carried along without twisting. Shut closes the far end on a point.
inline void Stem(Mesh& M,TConstArrayView<V> Knots,double R0,double R1,const Ink& Low,const Ink& High,int Sides,int Cuts,bool Shut=true)
{
    const int Last=(Knots.Num()-1)*Cuts;
    TArray<V,TInlineAllocator<40>> Spine,Run,Side;
    for(int J=0;J<=Last;++J)Spine.Add(Through(Knots,double(J)/Cuts));
    for(int J=0;J<=Last;++J)
    {
        Run.Add((Spine[FMath::Min(J+1,Last)]-Spine[FMath::Max(J-1,0)]).GetSafeNormal());
        const V Arm=J?Side[J-1]-Run[J]*(Side[J-1]|Run[J]):Run[J]^(FMath::Abs(Run[J].Z)<.9?V::UpVector:V::ForwardVector);
        Side.Add(Arm.GetSafeNormal());
    }
    auto Out=[&](int J,int K)
    {
        const double A=K*Tau/Sides;
        return Side[J]*cos(A)+(Run[J]^Side[J])*sin(A);
    };
    Mould(M,Shut?Last+1:Last,Sides,true,[&](int J,int K)
    {
        if(J>Last)return Spine[Last]+Run[Last]*R1;
        return Spine[J]+Out(J,K)*FMath::Lerp(R0,R1,double(J)/Last);
    },[&](int J,int K)
    {
        const int At=FMath::Min(J,Last);
        return Shade(Wash(Low,High,double(At)/Last),.94+.14*Out(At,K).Z);
    });
}
// A skin with a grain, such as a log, a stave or a round of straw. It runs straight from end 0 to
// end 1 and both corners of a pair share one normal. That is how the engraver knows a round
// timber and lays its grain along it. Form gives a corner by end and step, and Tone its paint.
// Steps run anticlockwise about the way from one end to the other.
template<class TForm,class TTone>
void Staves(Mesh& M,int Steps,bool Closed,TForm Form,TTone Tone)
{
    const int First=M.P.Num();
    for(int K=0;K<=Steps;++K)
    {
        const int Here=Closed?K%Steps:K,Next=Closed?(K+1)%Steps:FMath::Min(K+1,Steps),Last=Closed?(K+Steps-1)%Steps:FMath::Max(K-1,0);
        const V Out=((Form(0,Next)-Form(0,Last))^(Form(1,Here)-Form(0,Here))).GetSafeNormal();
        for(int End:{0,1})M.Vertex(Form(End,Here),Out,Tone(End,Here,Out));
        if(!K)continue;
        const int A=First+2*K-2;
        M.Tri(A,A+3,A+2);
        M.Tri(A,A+1,A+3);
    }
}
// The wall of a cask, with its axis along Z of Pose. Cuts are its radius and its height, from the
// foot up. Every stave is made of flat boards between them, which the engraver grains as timber,
// so all cuts but the first and the last belong under a hoop. The light runs on along a stave.
// Across it the light turns less than the round does. With a shade of its own and one dark edge
// as well, each stands apart from the next. Coat gives the paint at a height.
template<class TCoat>
void Cooper(Mesh& M,V Foot,const FQuat& Pose,int Count,TConstArrayView<XY> Cuts,TCoat Coat)
{
    const int Last=Cuts.Num()-1;
    for(int K=0;K<Count;++K)
    {
        const double Own=.9+.2*Chance(Foot,70+K);
        for(int J=0;J<Last;++J)
        {
            const int First=M.P.Num();
            for(int Row:{J,J+1})
            {
                // The way the stave runs here, which is halfway between the two boards at a joint.
                const XY Run=(Cuts[FMath::Min(Row+1,Last)]-Cuts[Row]).GetSafeNormal()+(Cuts[Row]-Cuts[FMath::Max(Row-1,0)]).GetSafeNormal();
                for(int Edge:{0,1})
                {
                    const V Out=Radial((K+(Edge?.8:.2))*Tau/Count)*Run.Y-Up(Run.X);
                    M.Vertex(Foot+Pose.RotateVector(Radial((K+Edge)*Tau/Count)*Cuts[Row].X+Up(Cuts[Row].Y)),
                             Pose.RotateVector(Out.GetSafeNormal()),Shade(Coat(Cuts[Row].Y),Edge?.8*Own:Own));
                }
            }
            M.Tri(First,First+3,First+1);
            M.Tri(First,First+2,First+3);
        }
    }
}
// A leaf or a petal on a bent spine: a heel, some ribs of three corners and a tip, in four
// triangles to a rib. Span reaches to its left edge and Rib lifts its middle. Full is 0
// for a leaf, broadest near the heel, and 1 for a petal, broadest near the tip.
//
// The triangles at the heel begin with the low paint and all others with the high one.
inline void Blade(Mesh& M,V Heel,V Bend,V Tip,V Span,V Rib,const Ink& Low,const Ink& High,int Ribs=2,double Full=0.)
{
    const int First=M.P.Num(),Start=M.I.Num(),End=First+1+3*Ribs;
    const V Lead=Bend*2.-(Heel+Tip)*.5;    // so that the curve passes through Bend half way
    const double Near=FMath::Lerp(.6,1.1,Full),Far=FMath::Lerp(.75,.45,Full),Peak=Near/(Near+Far);
    const double Most=pow(Peak,Near)*pow(1.-Peak,Far);
    M.Vertex(Heel,V::ZeroVector,Low);
    for(int J=0;J<Ribs;++J)
    {
        const double T=(J+1.25)/(Ribs+1.),Wide=pow(T,Near)*pow(1.-T,Far)/Most;
        const V Spine=Heel*((1.-T)*(1.-T))+Lead*(2.*T*(1.-T))+Tip*(T*T);
        const Ink Paint=J?High:Wash(Low,High,.4);
        M.Vertex(Spine+Span*Wide,V::ZeroVector,Shade(Paint,.92));
        M.Vertex(Spine+Rib*Wide,V::ZeroVector,J?High:Shade(Paint,1.1));
        M.Vertex(Spine-Span*Wide,V::ZeroVector,Shade(Paint,1.05));
    }
    M.Vertex(Tip,V::ZeroVector,High);
    M.Tri(First,First+1,First+2);
    M.Tri(First,First+2,First+3);
    for(int J=1;J<Ribs;++J)
    {
        const int L=First+3*J-2,B=L+3;
        M.Tri(B+1,L,B);
        M.Tri(B+1,L+1,L);
        M.Tri(B+1,L+2,L+1);
        M.Tri(B+1,B+2,L+2);
    }
    M.Tri(End,End-2,End-3);
    M.Tri(End,End-1,End-2);
    Soften(M,First,Start);
}

struct FVerge
{
    FNightLandscape& Land;
    const NightReach::FSite& Lot;
    const int Region;
    const FColours& C;
    FNightBuild Kit;
    FRandomStream Plan,Growth;
    int Ground;
    TArray<V> Seats;
    TArray<int> Near;
    TArray<TPair<V,V>> Starts;
    bool Painting=FApp::CanEverRender();

    FVerge(FNightLandscape& World,const NightReach::FSite& Plot)
        :Land(World),Lot(Plot),Region(Plot.Kind-40),C(Colours[Region]),Kit(World,Plot.Origin,Plot.Yaw),
         Plan(12137+5761*Region),Growth(54241+71*Region),Ground(Kit.Paving())
    {
        for(int K=0;K<Land.Obstacles.Num();++K)
            if(V::DistSquared2D(Land.Obstacles[K].Center,Lot.Origin)<FMath::Square(5100.))Near.Add(K);
        for(const auto& Walk:Land.Architecture.Walks)
        {
            if(Walk.IsEmpty() || V::DistSquared2D(Walk.Last(),Lot.Origin)>FMath::Square(4300.))continue;
            for(int I=1;I<Walk.Num();++I)
                if(FMath::Min(Walk[I].Z,Walk[I-1].Z)<Lot.Origin.Z+140.)Starts.Emplace(Walk[I-1],Walk[I]);
        }
    }

    V Floor(V Local) const
    {
        const V P=Kit.At(Local);
        return V(P.X,P.Y,NightReach::Height(P.X,P.Y));
    }

    bool Room(V P,double R) const
    {
        for(const auto& Line:Starts)
            if(FMath::PointDistToSegment(P,Line.Key,Line.Value)<R+112.)return false;
        for(int Id:Near)
        {
            const auto& B=Land.Obstacles[Id];
            const V D=B.Rotation.UnrotateVector(P+Up(90.)-B.Center).GetAbs()-B.Extent;
            if(D.Z<115. && D.X<R+90. && D.Y<R+90.)return false;
        }
        for(const auto& Socket:Land.Architecture.Rooms)
            if(V::DistSquared(P,Socket.Foot)<FMath::Square(R+410.))return false;
        for(V Other:Seats)
            if(V::DistSquared2D(P,Other)<FMath::Square(625.))return false;
        return true;
    }

    // ---- The verge. ---------------------------------------------------------------------
    //
    // All of this is one panel that lies on the terrain, and it is walked on. Each footstep
    // looks through every triangle of it, and past 60000 it gives up and hears plain soil. So
    // each piece keeps to a fixed count, whatever its shape: 8 for a leaf, 164 for a flower,
    // 40 for a boulder, 12 for a sett and 24 for a pebble.

    // Bent leaves, layered in a whirl at the heel of a clump. Each is dark at its root and
    // catches a wash of light towards the tip.
    void Rosette(Mesh& M,V Base,double Height,int Count,bool Bloom=false)
    {
        const double Phase=Growth.FRand()*Tau;
        for(int I=0;I<Count;++I)
        {
            const double A=Phase+I*2.39996;
            const double L=Growth.FRandRange(.59f,1.15f)*Height;
            const double Rise=Growth.FRandRange(.35f,1.02f);
            const V D=Radial(A),Span=Radial(A+Tau*.25)*L*(Region==5?.047:Region==2?.19:.12);
            const V Mid=Base+D*(L*.31)+Up(L*Rise*.74);
            // No two of them swing out quite straight.
            const V End=Base+D*(L*(1.33-.74*Rise))+Up(L*(Rise-.16))+Span*(1.9*Chance(Base,I)-.95);
            const Ink Lower=Tint(C.Herb,Growth.FRandRange(.69f,1.2f));
            const Ink Upper=Tint(I%3?C.Tip:C.Herb,Growth.FRandRange(.71f,1.23f));
            Blade(M,Base,Mid,End,Span,Up(L*.085),Lower,Upper);
        }
        if(Bloom)Flower(M,Base,Height,Phase);
    }
    // A stalk with two leaves and a double whorl of petals. Every wood grows its own: an open
    // cup, a star with narrow rays, or a lit bell that nods.
    void Flower(Mesh& M,V Base,double Height,double Phase)
    {
        const V Lean=Radial(Phase),Aside=Radial(Phase+Tau*.25);
        const double R=FMath::Clamp(Height*.116,2.7,7.),Sway=Chance(Base,31)-.5;
        const bool Bell=Region==7,Star=Region==3;
        V Stalk[6];
        for(int J=0;J<6;++J)
        {
            const double U=J/5.;
            Stalk[J]=Base+Up(Height*1.14*U)+Lean*(Height*.19*U*U)+Aside*(Height*.16*Sway*sin(Tau*.5*U));
        }
        const V Top=Stalk[5];
        Stem(M,Stalk,.95,.62,C.Herb,C.Herb,3,1,false);
        for(int K=0;K<2;++K)
        {
            const V Seat=Stalk[1+K],Out=Radial(Phase+1.2+K*2.7);
            Blade(M,Seat,Seat+Out*(Height*.15)+Up(Height*.12),Seat+Out*(Height*.33)+Up(Height*.05),
                  (V::UpVector^Out)*(Height*.055),Up(Height*.022),Tint(C.Herb,.9),Tint(C.Tip,1.));
        }

        const V Face=(Bell?Lean*.9-Up(.55):Up(1.)+Lean*.4).GetSafeNormal();
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Face);
        const Ink Petal(C.Bloom,.55f,0,Bell?.48f:0.f);
        for(int Whorl=0;Whorl<2;++Whorl)for(int K=0;K<5;++K)
        {
            const V Out=Pose.RotateVector(Radial((K+.5*Whorl)*Tau/5.)),Wide=Face^Out;
            const double Long=R*(Whorl?.62:1.)*(.92+.16*Chance(Base,40+K+5*Whorl));
            const double Cup=Whorl?.32:0.;
            const V Heel=Top+Out*(.12*R);
            const V Bend=Top+Out*(Long*(Bell?.95:1.12))+Face*(Long*(Bell?1.05:.42+Cup));
            const V Tip=Top+Out*(Long*(Bell?1.3:Star?2.5:2.1))+Face*(Long*(Bell?2.25:Star?.18+Cup:.38+1.6*Cup));
            Blade(M,Heel,Bend,Tip,Wide*(Long*(Star?.46:.74)),Face*(Long*-.12),Shade(Petal,Whorl?.86:.7),
                  Wash(Petal,Ink(C.Pale),Whorl?.38:.2),Whorl?2:3,Star?.45:1.);
        }
        const Ink Pollen(0xffbd36);
        Mould(M,2,6,true,[&](int J,int K)
        {
            constexpr double Girth[]={.44,.34,0.},Rise[]={0.,.36,.52};
            return Top+Pose.RotateVector(Radial(K*Tau/6.)*Girth[J]+Up(Rise[J]))*R;
        },[&](int J,int){return Shade(Pollen,J?1.05:.72);});
    }

    // Cleft local rock, including a snow or salt crust on the upper face. It breaks along one
    // grain, which draws it out and tips its crown, so a slab, a wedge and a stump all come
    // from the same few cuts.
    void Boulder(Mesh& M,V Base,double Span,double Height,double Yaw)
    {
        constexpr int Count=8;
        V Low[Count],High[Count],Shoulder[Count];
        const V Grain=Radial(Tau*Chance(Base,1));
        const double Slim=.74+.26*Chance(Base,2),Tip=.34*(Chance(Base,3)-.5);
        auto Cleave=[&](V Arm)
        {
            const V Long=Grain*(Arm|Grain);
            return Long/FMath::Sqrt(Slim)+(Arm-Long)*Slim;
        };
        const V Center=Base+Cleave(Radial(Yaw)*(.23*Span))+Up(Height),Heart=Base+Up(Height*.3);
        const bool Cap=Region==1 || Region==6;
        for(int I=0;I<Count;++I)
        {
            const double A=Yaw+Tau*(I+.62*(Chance(Base,10+I)-.5))/Count;
            const V R=Cleave(Radial(A)*Span*Growth.FRandRange(.77f,1.14f));
            const double Tilt=Tip*(R|Grain)/Span;
            Low[I]=Base+R*1.03-Up(Height*.25+2.);
            Shoulder[I]=Base+R*.94+Up(Height*(Growth.FRandRange(.35f,.67f)+.6*Tilt));
            High[I]=Center+R*.47-Up(Height*(Growth.FRandRange(.02f,.15f)-.7*Tilt));
        }
        for(int I=0;I<Count;++I)
        {
            // Every side starts at its brightest corner and darkens into the ground.
            const int J=(I+1)%Count;
            Facet(M,{{Shoulder[J]},{Shoulder[I]},{Low[I],.68},{Low[J],.68}},Tint(C.Stone,Growth.FRandRange(.62f,.99f)),Heart,.22);
            Facet(M,{{High[J]},{High[I],1.05},{Shoulder[I],.9},{Shoulder[J],.9}},Tint(Cap?C.Pale:C.Stone,Growth.FRandRange(.85f,1.23f)),Heart,.22);
            Facet(M,{{Center},{High[I],1.06},{High[J],1.06}},Tint(Cap?C.Pale:C.Stone,Growth.FRandRange(.99f,1.24f)),Heart,.22);
        }
    }
    // A hewn slab let into the ground. Two of its corners are square and give it the size it was
    // cut to, and the other two have been knocked in. The middle is worn a little hollow.
    void Sett(Mesh& M,V At,const FQuat& R,double Long,double Wide,double Top,double Deep,const Ink& Paint)
    {
        const double Fore=Chance(At,1)<.5?-1.:1.,Side=Chance(At,2)<.5?-1.:1.;
        const V Rim[]={V(-Long,-Wide,Top),V(Long,-Wide,Top-.5*Chance(At,3)),
                       V(Long*(1.-.09*Chance(At,4)),Wide,Top-.3),V(-Long*(1.-.17*Chance(At,5)),Wide*(1.-.22*Chance(At,6)),Top-.8*Chance(At,7))};
        // Mirrored one way, the corners have to be walked backwards.
        auto On=[&](int K,double Drop)
        {
            const V P=Rim[Fore*Side<0.?3-K%4:K%4];
            const double Batter=Drop>0.?1.4:0.;
            return At+R.RotateVector(V(Fore*(P.X+FMath::Sign(P.X)*Batter),Side*(P.Y+FMath::Sign(P.Y)*Batter),P.Z-Drop));
        };
        const V Middle=At+Up(Top-.7);
        const int First=M.P.Num();
        M.Vertex(Middle,V::UpVector,Paint);
        for(int K=0;K<4;++K)
            M.Vertex(On(K,0.),(V::UpVector+(On(K,0.)-Middle).GetSafeNormal2D()*.12).GetSafeNormal(),Shade(Paint,1.07));
        for(int K=0;K<4;++K)M.Tri(First,First+1+(K+1)%4,First+1+K);
        for(int K=0;K<4;++K)
            Facet(M,{{On(K+1,0.)},{On(K,0.)},{On(K,Top+Deep),.66},{On(K+1,Top+Deep),.66}},Paint,Middle,.1);
    }
    // A water-worn pebble with an uneven rim.
    void Pebble(Mesh& M,V At,double R,double Yaw,const Ink& Paint)
    {
        const FQuat Q=Turn(Yaw);
        Mould(M,2,8,true,[&](int J,int K)
        {
            const V Arm=Radial(K*Tau/8.)*(R*(1.-.2*Chance(At,K))*(J==0?1.:J==1?.72:0.));
            return At+Q.RotateVector(V(Arm.X,Arm.Y*.61,J==0?-1.1:J==1?.98:1.36));
        },[&](int J,int){return J==2?Shade(Paint,1.1):Paint;});
    }

    // ---- The eight markers. X looks out from the keep and H stretches the tall ones. ------

    /** One ring of a lotus. Reach, Z and Light are those of the middle of a petal. Cleft is how deep
     *  the crease beside it is cut, as a share of the reach, and Arch how much higher that lies. */
    struct FPetal {double Reach,Z,Cleft,Arch,Light;};
    // Eight broad petals round a stem, as one soft skin. Each has a round outline and turns down on
    // either side into a narrow crease, which is darker.
    void Lotus(Mesh& M,V Foot,const FQuat& R,const Ink& Paint,std::initializer_list<FPetal> Rings)
    {
        constexpr int Each=6;
        // From the crease before a petal, across it and most of the way to the next one.
        constexpr double Way[]={-.5,-.37,-.19,0.,.19,.37},Dip[]={1.,.31,.07,0.,.07,.31};
        const FPetal* Cut=Rings.begin();
        Mould(M,int(Rings.size())-1,8*Each,true,[&](int J,int K)
        {
            const double Sink=Dip[K%Each];
            const V Arm=Radial((K/Each+Way[K%Each])*Tau/8.)*(Cut[J].Reach*(1.-Cut[J].Cleft*Sink));
            return Foot+R.RotateVector(Arm+Up(Cut[J].Z+Cut[J].Arch*Sink));
        },[&](int J,int K){return Shade(Paint,Cut[J].Light*(1.-.32*Dip[K%Each]));});
    }
    // A carved stone lantern beside a terrace. It stands on one lotus and holds up another. Four
    // painted posts frame the flame, under a roof of eight sides that sweeps out and up to its corners.
    void Lantern(Mesh& M,V P,const FQuat& R,double H)
    {
        const V X=R.GetAxisX(),Y=R.GetAxisY(),Shelf=P+Up(94*H),Roof=Shelf+Up(57*H);
        const Ink Stone(C.Stone,.9f),Dark(C.Dark),Tile(0x286460),Gold(0xeab456,.29f,.48f),Flame(0xffcd76,.52f,0.f,2.f);
        Hewn(M,P-Up(3),R,V(42,42,8),2.8,Stone);
        Hewn(M,P+Up(13),R,V(35,35,5.5),2.2,Stone);
        // The innermost ring of either lotus is hidden in the shaft, so neither shows an open edge.
        Lotus(M,P,R,Stone,{{31.6,23.4,.14,0.,.6},{34.4,26.4,.13,1.6,1.06},{31.2,32.,.11,.6,1.08},{22.4,38.2,.07,0.,.92},{14.9,45.,0.,0.,.7}});
        Spin(M,P,R,{20},
            {{15.6,41,Shade(Dark,.8)},{14.6,60*H,Dark},
             {14.6,60*H,Shade(Stone,.66)},{17.4,61.7*H,Shade(Stone,.96)},{18.2,65.2*H,Shade(Stone,1.1)},{17.2,68.8*H,Shade(Stone,1.04)},{14.2,70.5*H,Shade(Stone,.72)},
             {14.2,70.5*H,Shade(Dark,1.15)},{13.4,88*H,Dark},{14,94*H,Shade(Dark,.7)}});
        Lotus(M,Shelf,R,Stone,{{13.,-13.2,0.,0.,.6},{22.,-10.6,.04,0.,.74},{30.2,-6.6,.08,-.4,.9},{35.2,-1.6,.11,-1.,1.04},{36.5,1.2,.12,-1.4,1.14},{32.2,3.3,.1,0.,.86}});
        Hewn(M,Shelf+Up(2),R,V(34,34,3.5),1.7,Stone);

        // The posts run up into the roof, which lies on a plate from each to the next. The plates and
        // the rails are plain boxes, and the engraver lays a grain on all of it.
        for(double I:{-1.,1.})
        {
            for(double J:{-1.,1.})Planed(M,Shelf+X*(22*I)+Y*(22*J)+Up(5*H),R,4.,.9,52*H+3.,C.Trim);
            M.Box(Shelf+X*(22*I)+Up(17*H),V(1.5,19,1.8),C.Trim,R);
            M.Box(Shelf+Y*(22*I)+Up(17*H),V(19,1.5,1.8),C.Trim,R);
            M.Box(Shelf+X*(22*I)+Up(57*H-.6),V(2.2,19,2.4),C.Trim,R);
            M.Box(Shelf+Y*(22*I)+Up(57*H-.6),V(19,2.2,2.4),C.Trim,R);
        }
        // The flame rises off the shelf, however tall the lantern is. Three soft tongues wind round
        // it, up to a tip that leans a little.
        Mould(M,8,16,true,[&](int J,int K)
        {
            constexpr double Girth[]={9.6,13.8,16.4,16.4,14.2,10.6,6.4,2.8,0.},Rise[]={0.,-15.,-8.,-1.,5.6,12.,18.,22.8,26.4};
            const double A=K*Tau/16.,Wave=1.+.06*cos(3.*A-.55*J);
            return Shelf+Up(29*H)+R.RotateVector(Radial(A)*(Girth[J]*Wave)+V(.034*J*J,0.,J?Rise[J]:8.-29.*H));
        },[&](int J,int){return J<3?Wash(Flame,0xff7a2e,.6-.2*J):Shade(Flame,1.+.06*(J-3));});

        // T runs from one hip of the roof to the next, from -1 to 1. The eave bows in a little between
        // the two and climbs towards both of them in one curve.
        auto Eave=[&](int Flank,double T,double Reach,double Rise)
        {
            const double Side=Flank*Tau/8.,Round=FMath::Clamp((.5-Reach)/.3,0.,1.);
            const V Arm=Radial(Side)*(.97-.032*(1.-T*T))+Radial(Side+Tau*.25)*(.402*T);
            return Roof+R.RotateVector(FMath::Lerp(Arm,Arm.GetSafeNormal(),Round)*(54.*Reach)+Up(Rise));
        };
        // A closed ceiling and the board along its edge.
        constexpr int Few=5;
        Mould(M,4,8*Few,true,[&](int J,int K)
        {
            constexpr double Reach[]={0.,.42,.93,.98,.98},Rise[]={3.4,1.8,-3.,-1.6,1.6},Kick[]={0.,0.,4.6,5.,5.};
            const double T=2.*(K%Few)/Few-1.;
            return Eave(K/Few,T,Reach[J],Rise[J]+Kick[J]*T*T);
        },[&](int J,int)
        {
            constexpr double Light[]={.5,.62,.84,1.4,.8};
            return Shade(Dark,Light[J]);
        });
        // The glaze turns over that board in a thick round lip, which catches the light. As on the
        // keep, a round tile covers every hip and three more run up each side. They are pale where they
        // end at the eave. Each of the four takes three steps: its crest, its far foot and the near
        // foot of the next.
        constexpr int Each=12,Cols=8*Each;
        const int Glazed=M.P.Num();
        Mould(M,6,Cols,true,[&](int J,int K)
        {
            constexpr double Reach[]={.968,1.012,1.,.88,.66,.42,.15},Rise[]={.9,1.9,3.6,5.4,9.6,16.6,27.4};
            constexpr double Kick[]={5.,5.1,5.2,3.9,2.3,1.,0.},Roll[]={0.,.6,1.2,1.4,1.4,1.1,0.};
            constexpr double Way[]={-1.,-.88,-.62,-.5,-.38,-.12,0.,.12,.38,.5,.62,.88};
            const double T=Way[K%Each];
            return Eave(K/Each,T,Reach[J],Rise[J]+Kick[J]*T*T+(K%3?0.:Roll[J]*(K%Each?.9:1.)));
        },[&](int J,int K)
        {
            constexpr double Light[]={.6,1.18,1.36,1.14,1.02,.92,.72};
            const bool Crest=K%3==0;
            return Shade(Crest && (J==1 || J==2)?Wash(Tile,C.Pale,.3):Tile,Light[J]*FMath::Lerp(1.,!Crest?.86:K%Each?1.22:1.3,J<3?.35:1.));
        });
        // Both feet of a tile are lit as if they leaned away from it. So the light turns over every
        // tile, and comes back up out of the trough beside it.
        for(int J=1;J<6;++J)for(int K=0;K<Cols;++K)
        {
            if(K%3==0)continue;
            V& Look=M.N[Glazed+J*Cols+K];
            Look=(Look+R.RotateVector(Radial((K/Each+2)*Tau/8.))*(K%3==1?.6:-.6)).GetSafeNormal();
        }
        // The hip tiles are closed with gilt faces.
        for(int K=0;K<8;++K)
        {
            const V Look=R.RotateVector((Radial((K-.5)*Tau/8.)+Up(.2)).GetSafeNormal());
            Spin(M,Eave(K,-1.,1.,7.2),FQuat::FindBetweenNormals(V::UpVector,Look),{8},{{2.9,-.8,Shade(Gold,.6)},{2.7,1.3,Gold},{0,2.3,Shade(Gold,1.16)}});
        }
        Spin(M,Roof,R,{16},
            {{7.8,25,Shade(Gold,.62)},{9.4,27.4,Gold},{9.2,29.2,Shade(Gold,1.14)},{6.4,30.9,Shade(Gold,.9)},{3.6,31.8,Shade(Gold,.6)},
             {3.6,31.8,Shade(Gold,.6)},{6.5,33.7,Shade(Gold,.84)},{7.5,36.2,Gold},{6.8,38.9,Shade(Gold,1.06)},{4.5,41.5,Shade(Gold,1.12)},
             {2.1,43.5,Shade(Gold,1.15)},{.9,45,Shade(Gold,1.18)},{0,46.6,Shade(Gold,1.2)}});
    }

    // A sawn log with ridged bark. The cut ends are flat and round, so the engraver gives them
    // the rings of a tree. Every second corner is a ridge. They have to be low, or the furrows
    // between them would reach the chord and leave a log with half as many sides.
    void Log(Mesh& M,V From,V To,double Radius,const Ink& Bark)
    {
        constexpr int Sides=20;
        const V Way=(To-From).GetSafeNormal();
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Way);
        const Ink Cut(0xd59765),Core(0xb76a4a);
        double Girth[Sides];
        for(int K=0;K<Sides;++K)Girth[K]=Radius*((K%2?1.015:.995)+.03*Chance(From,K));
        auto On=[&](V End,int K,double Share){return End+Pose.RotateVector(Radial(K*Tau/Sides)*(Girth[K%Sides]*Share));};
        // The seam lies in the deepest crack.
        Staves(M,Sides,true,[&](int End,int K){return End?On(To,K,.95):On(From,K,1.);},
               [&](int,int K,V Out){return Shade(Bark,(K==0?.62:K%2?1.12:.8)*(.88+.16*Out.Z));});
        for(const bool Far:{false,true})
        {
            const V End=Far?To:From,Out=Far?Way:-Way;
            const double Full=Far?.95:1.;
            Mould(M,1,Sides,true,[&](int J,int K){return On(End,Far?K:Sides-K,J?.86*Full:Full)+Out*(J?.9:0.);},
                  [&](int J,int){return Shade(Bark,J?.7:1.15);});
            // The wood runs on a little under the lip of the bark.
            Mould(M,1,Sides,true,[&](int J,int K){return On(End,Far?K:Sides-K,J?0.:.9*Full)+Out*.5;},
                  [&](int J,int){return J?Shade(Core,.84):Cut;});
        }
    }
    // The split ends, bark and snowy ledge all leave with the log stack.
    void Logs(Mesh& M,V P,const FQuat& R)
    {
        const V X=R.GetAxisX(),Y=R.GetAxisY();
        V Bed[6];
        int Count=0;
        for(int Row=0;Row<3;++Row)for(int I=0;I<3-Row;++I)
        {
            const V Base=P+X*((I-1.+Row*.5)*33)+Up(16.+Row*29.)+Y*Growth.FRandRange(-7.f,7.f);
            Log(M,Base-Y*86,Base+Y*86,17.5,Tint((Row+I)%2?0x764032:0x532d37,1.1));
            Bed[Count++]=Base;
        }
        // Snow lies over a log as one soft blanket, from one angle to another off the upright. It
        // ends a little short of both of the cut ends.
        const Ink Snow(C.Pale);
        auto Blanket=[&](V Heart,double From,double To,double Deep,int Cols)
        {
            constexpr int Rows=10;
            auto Swell=[&](int J,int K)
            {
                const double Hem=FMath::Sqrt(FMath::Max(0.,sin(Tau*.5*K/Cols))),End=FMath::Min(1.,FMath::Min(J,Rows-J)*.45);
                return Hem*sin(Tau*.25*End)*(.72+.5*Chance(Heart,J));
            };
            Mould(M,Rows,Cols,false,[&](int J,int K)
            {
                const double A=FMath::Lerp(From,To,double(K)/Cols),Out=16.4+Deep*Swell(J,K);
                return Heart+X*(sin(A)*Out)+Y*FMath::Lerp(-84.,84.,double(J)/Rows)+Up(cos(A)*Out);
            },[&](int J,int K){return Shade(Snow,FMath::Lerp(.84,1.02,FMath::Min(1.,Swell(J,K))));});
        };
        // The one on top, and the outer sides of the two below it.
        Blanket(Bed[5],-1.36,1.36,12.,6);
        Blanket(Bed[4],.3,1.5,7.,4);
        Blanket(Bed[3],-1.5,-.3,7.,4);
        const Ink Paint(C.Trim);
        for(double Side:{-1.,1.})
        {
            const V Stake=P+Y*(Side*54)+X*51;
            M.Box(Stake+Up(27),V(5,6,29),Paint,R);
            const V Tip=Stake+Up(65),Rim[]={Stake+X*5-Y*6+Up(56),Stake+X*5+Y*6+Up(56),Stake-X*5+Y*6+Up(56),Stake-X*5-Y*6+Up(56)};
            for(int K=0;K<4;++K)Facet(M,{{Tip,1.15},{Rim[K]},{Rim[(K+1)%4]}},Paint,Stake+Up(30));
        }
    }

    // A sentinel of the rain temple, squared off like the gate behind it. It crouches on two steps
    // and holds a rain disc before its belly. Moss has settled on its head for a hat, and a creeper
    // hangs from the brim past one cheek. All that a mason cut keeps its edges. Only the lips, the
    // tusks, the eyes and what grows are soft.
    void Sentinel(Mesh& M,V P,const FQuat& R,double A,double H)
    {
        const V X=R.GetAxisX(),Y=R.GetAxisY();
        const FQuat Forth(.5,.5,.5,.5);    // lays the axis of a turned form along X
        const Ink Stone(C.Stone,.88f),Dark(C.Dark,.88f),Pale(C.Pale,.88f),Moss(C.Herb),Sprig(C.Tip);
        const Ink Flesh=Wash(Ink(0xb28472,.88f),Stone,.35),Jade(0x62f9ad,.42f),Lit(0x62f9ad,.42f,0.f,.52f);
        auto At=[&](double Out,double Across,double Z){return P+X*Out+Y*Across+Up(Z);};

        // Two steps, the trunk, the jaw and the head.
        Hewn(M,At(0,0,-4),R,V(57,55,9),3.2,Dark);
        Hewn(M,At(0,0,12),R,V(51,49,8),2.4,Shade(Dark,1.15));
        Hewn(M,At(0,0,26),R,V(45,42,44*H-13),3,Stone,.07);
        Hewn(M,At(6,0,65*H),R,V(40,34,8.5*H),2.6,Shade(Flesh,.88),-.075);
        Hewn(M,At(0,0,80*H),R,V(50,50,30.5*H),4,Flesh);
        Spin(M,At(44,0,46*H),R*Forth,{18},
            {{15.4,-3,Shade(Stone,.64)},{14.8,3,Shade(Stone,1.1)},{12.4,4.2,Shade(Stone,1.16)},{10.8,1.4,Shade(Stone,.6)},
             {10.8,1.4,Shade(Dark,.7)},{7.4,1.2,Dark},
             {7.4,1.2,Shade(Jade,.3)},{5.4,5.2,Shade(Jade,.62)},{0,6.8,Shade(Jade,.9)}});

        // The front of the head is painted the way the light would leave it: dark round the eyes and
        // beside the nose, over the lips and under the hat. So the face still shows from across the
        // lawn with the sun behind it. The paint lies on one flat face, so the stone keeps its grain.
        const double Gaze=116*H,Chin=80*H+4.,Crown=141*H-4.;
        const double High[]={Chin,.5*(Chin+Gaze-18.),Gaze-18.,Gaze-11.5,Gaze,Gaze+11.5,Crown};
        constexpr double Broad[]={-46.,-39.,-31.,-22.,-13.,-7.,0.,7.,13.,22.,31.,39.,46.};
        Mould(M,6,12,false,[&](int J,int K){return At(50.25,Broad[K],High[J]);},[&](int J,int K)
        {
            // From 1 where two things touch down to 0 at so much away.
            auto Shut=[](double Gap,double Reach){return 1.-FMath::SmoothStep(0.,Reach,Gap);};
            const double Wide=FMath::Abs(Broad[K]),Oval=pow(pow(FMath::Abs(Wide-22.)/15.,3.)+pow(FMath::Abs(High[J]-Gaze)/11.1,3.),1./3.);
            const double Mouth=XY(FMath::Max(0.,Wide-26.),FMath::Max(0.,High[J]-81*H-10.)).Size();
            const double Beside=J%6?.24*Shut(Wide-7.,8.):0.;
            return Shade(Flesh,1.1*(1.-.42*Shut(Oval-1.,.6))*(1.-.26*Shut(Mouth,9.))*(1.-.3*Shut(146*H-14.-High[J],14.))*(1.-Beside));
        });

        // The nose is a wedge, broad at its wings and lost between the brows.
        struct FCut {double Z,Wide,Deep;};
        constexpr FCut Cuts[]={{-14.5,8.2,10.4},{-9.,8.8,12.8},{4.,5.,7.},{24.,3.2,.3}};
        const V Bridge=At(40,0,105*H);
        V Nose[4][6];
        for(int J=0;J<4;++J)for(int K=0;K<6;++K)
        {
            constexpr double Flank[]={-1.15,-1.,-.58,.58,1.,1.15},Rise[]={0.,.68,1.,1.,.68,0.};
            Nose[J][K]=At(49.5+Cuts[J].Deep*Rise[K],Cuts[J].Wide*Flank[K],105*H+Cuts[J].Z);
        }
        for(int J=0;J<3;++J)for(int K=0;K<5;++K)
        {
            const double Light=K==2?1.1:K%2?.97:.8;
            Facet(M,{{Nose[J][K],Light},{Nose[J][K+1],Light},{Nose[J+1][K+1],Light},{Nose[J+1][K],Light}},Pale,Bridge,.15);
        }
        Facet(M,{{Nose[0][5]},{Nose[0][4]},{Nose[0][3]},{Nose[0][2]},{Nose[0][1]},{Nose[0][0]}},Shade(Pale,.5),Bridge,.1);

        // Full lips round a dark slot.
        Facet(M,{{At(50.4,-23,76*H)},{At(50.4,23,76*H)},{At(50.4,23,86*H)},{At(50.4,-23,86*H)}},Shade(Dark,.45),At(0,0,81*H),.1);
        Mould(M,4,20,true,[&](int J,int K)
        {
            constexpr double Grow[]={5.2,4.6,1.6,-.7,-1.2},Rise[]={-5.,3.2,5.6,3.4,-.6};
            const double U=cos(K*Tau/20.),W=sin(K*Tau/20.);
            return At(50.+Rise[J],FMath::Sign(U)*FMath::Sqrt(FMath::Abs(U))*(21.+Grow[J]),
                      81*H+FMath::Sign(W)*FMath::Sqrt(FMath::Abs(W))*(5.2+Grow[J]));
        },[&](int J,int K)
        {
            constexpr double Light[]={.62,1.,1.16,.86,.45};
            return Shade(Flesh,Light[J]*(K>10?1.05:.95));
        });

        for(double Side:{-1.,1.})
        {
            // A nostril with a raised wing, on the slope beside the tip of the nose.
            const int Wing=Side>0.?3:1;
            const V Seat=(Nose[0][Wing]+Nose[0][Wing+1]+Nose[1][Wing]+Nose[1][Wing+1])*.25;
            const V Look=((Nose[0][Wing+1]-Nose[0][Wing])^(Nose[1][Wing]-Nose[0][Wing])).GetSafeNormal();
            Spin(M,Seat,FQuat::FindBetweenNormals(V::UpVector,Look),{8},
                {{3.1,-.6,Shade(Pale,.55)},{2.7,1.,Shade(Pale,1.04)},{1.7,.5,Shade(Pale,.5)},{1.7,.5,Shade(Dark,.7)},{0,.3,Shade(Dark,.4)}});
            // A tusk that leans out over the upper lip, and a cheek at the corner of the mouth.
            Spin(M,At(53.8,Side*12.5,81*H-5.8),R*FQuat(V::RightVector,.26)*FQuat(V::ForwardVector,-.1*Side),{8},
                {{3.1,0,Shade(Pale,.7)},{2.8,4.4,Pale},{1.7,9,Shade(Pale,1.08)},{0,12.2,Shade(Pale,1.15)}});
            Hewn(M,At(47,Side*38.3,84*H),R,V(7.4,8.9,8.6*H),2.2,Shade(Flesh,1.08),.06,true);

            // An arm reaches round to the rain disc, and four fingers close over its rim.
            Hewn(M,At(40,Side*37,36*H),R,V(8,7,13*H),2,Shade(Stone,1.05),.1);
            Hewn(M,At(43.5,Side*27,36*H),R*FQuat(V::ForwardVector,-.16*Side),V(6,15,5.4),1.8,Stone,0.,true);
            const FQuat Palm=R*FQuat(V::ForwardVector,Side>0.?UE_DOUBLE_PI-.16:.16);
            for(int K=0;K<4;++K)
                Sawn(M,At(47,Side*13.1,36*H+7.7)+Palm.GetAxisZ()*(2.75*K-4.125),Palm,1.2,Shade(Stone,1.1),
                     {XY(2.2,-2.4),XY(4.3,1.4),XY(3.8,4.2),XY(1.2,5.8),XY(-1.9,5.8),XY(-1.9,-2.4)});
            // Three blunt toes stand on the upper step.
            for(int K=0;K<3;++K)
                Sawn(M,At(40,Side*(17.4+7.6*K),28),R*Forth.Inverse(),3.5,Shade(Stone,1.02),
                     {XY(7.4,0),XY(6.8,6.5),XY(3.6,9.4),XY(-1.6,9.8),XY(-1.6,0)});

            // The ear is a square stone with a ripple in it.
            const FQuat Aside=R*Turn(Side*Tau*.25);
            Hewn(M,At(-5,Side*47,94*H),Aside,V(6.5,14,13*H),2.4,Stone,.08,true);
            Spin(M,At(-5,Side*53.4,107.5*H),Aside*Forth,{14},
                {{9.6,-.6,Shade(Stone,.62)},{8.8,2.2,Shade(Stone,1.14)},{6.6,1,Shade(Stone,.62)},
                 {6.6,1,Shade(Dark,.7)},{4,.7,Dark},
                 {4,.7,Shade(Jade,.3)},{2.6,2.9,Shade(Jade,.62)},{0,3.6,Shade(Jade,.9)}});

            // The eye is a drop of jade on a dark pool, under a heavy lid. The brow throws a soft
            // shade across its upper half.
            const V Eye=At(50,Side*22,Gaze);
            const int First=M.P.Num();
            Spin(M,Eye,R*Forth,{20,0.,3.,.74},
                {{15,-3,Shade(Flesh,.64)},{14.4,2.4,Shade(Flesh,1.04)},{12.6,3.8,Shade(Flesh,1.16)},{11,1.8,Shade(Flesh,.62)},
                 {11,1.8,Shade(Dark,.8)},{7,.5,Shade(Dark,.5)}});
            Spin(M,Eye,R*Forth,{16},
                {{7.6,.2,Shade(Lit,.4)},{7,3.4,Shade(Lit,.92)},{5.2,4.7,Shade(Lit,1.05)},{3.9,3.7,Shade(Lit,.48)},
                 {3.9,3.7,Shade(Lit,.7)},{2.6,6.4,Shade(Lit,1.05)},{0,7.4,Wash(Lit,Pale,.45)}});
            for(int K=First;K<M.P.Num();++K)
                M.Colors[K]=Shade(Ink(M.Colors[K]),1.06-.34*FMath::SmoothStep(-4.,11.,(M.P[K]-Eye).Z)).Color;
            const FQuat Slant=R*FQuat(V::ForwardVector,-.19*Side);
            Hewn(M,Eye+Slant.RotateVector(V(0,Side,8.6)),Slant,V(9,20,4.8),2.2,Shade(Stone,1.06),.16,true);
        }

        // The hat is one soft cushion. Its hem hangs in tongues, cut short over the brow.
        const double Brim=146*H;
        constexpr int Locks=42;
        Mould(M,5,Locks,true,[&](int J,int K)
        {
            constexpr double Reach[]={.82,1.,1.045,.97,.7,0.},Rise[]={-8.,-9.,-1.5,5.6,8.,8.4};
            const bool Parting=K%3==0;
            const double U=cos(K*Tau/Locks),W=sin(K*Tau/Locks),Square=pow(pow(FMath::Abs(U),5.)+pow(FMath::Abs(W),5.),-.2);
            const double Full=59.*Square*Reach[J]*(Parting && (J==1 || J==2)?.975:1.);
            const double Tongue=J==1 && !Parting?(4.+11.*Chance(P,50+K/3))*(K%3==1?1.:.8)*(1.-.62*FMath::Max(0.,U)):0.;
            return At(U*Full,W*Full,Brim+Rise[J]-Tongue);
        },[&](int J,int K)
        {
            constexpr double Lean[]={0.,.42,.14,.05,0.,0.},Light[]={.45,1.,1.05,1.12,1.,.92};
            return K%3?Shade(Wash(Moss,Sprig,Lean[J]),Light[J]):Shade(Moss,Light[J]*(J==1 || J==2?.74:1.));
        });
        for(int I=0;I<4;++I)Rosette(M,P+Radial(A+I*1.7)*32+Up(149*H),34,6,I%2!=0);

        // One stem from end to end, with a leaf to either side in turn. It runs along the brim,
        // turns down over the corner and curls up again at its tip.
        const V Creeper[]={At(-34,-34,Brim+5),At(-12,-45,Brim+9.4),At(18,-43,Brim+9.6),At(45,-47,Brim+8.4),At(62,-46,Brim-3),
                           At(62,-47,Brim-26),At(57,-43,Brim-49),At(62,-38,Brim-68),At(71,-41,Brim-73),At(73,-47,Brim-65)};
        Stem(M,Creeper,2.7,1.1,Shade(Moss,1.15),Wash(Moss,Sprig,.5),5,2);
        for(int K=0;K<10;++K)
        {
            const double S=.7+.82*K,Long=(15.-.45*K)*(.85+.3*Chance(P,70+K));
            const V Seat=Through(Creeper,S),Run=(Through(Creeper,S+.1)-Through(Creeper,S-.1)).GetSafeNormal();
            const V Away=(Seat-At(0,0,60*H)).GetSafeNormal();
            const V Way=((Run^Away).GetSafeNormal()*(K%2?1.:-1.)+Run*.55+Away*.35).GetSafeNormal();
            const V Flat=(Away-Way*(Away|Way)).GetSafeNormal();
            Blade(M,Seat,Seat+Way*(Long*.5)+Flat*(Long*.2),Seat+Way*Long-Flat*(Long*.04),(Flat^Way)*(Long*.3),Flat*(Long*.07),
                  Shade(Moss,.9),K%3?Wash(Moss,Sprig,.4):Sprig,3);
        }
    }

    // An apple with five soft lobes, a twig and sometimes a leaf.
    void Apple(Mesh& M,V Heart,const FQuat& Pose,double Size,const Ink& Skin,bool Leafy)
    {
        const Ink Blush=Wash(Skin,0xf6b34d,.42),Twig(0x5a3524),Leaf(0x5f9a45,.5f);
        Spin(M,Heart,Pose,{10,.05},
            {{.62*Size,-.78*Size,Shade(Skin,.5)},{Size,-.04*Size,Skin},{.88*Size,.5*Size,Shade(Blush,1.05)},
             {.46*Size,.84*Size,Blush},{0,.58*Size,Shade(Twig,.9)}});
        const V Rise=Pose.GetAxisZ(),Pit=Heart+Rise*(.56*Size),Stalk[]={Pit,Pit+Pose.RotateVector(V(.12*Size,0,.55*Size))};
        Stem(M,Stalk,.8,.6,Twig,Twig,3,1);
        if(!Leafy)return;
        const V Way=Pose.RotateVector(Radial(1.1));
        Blade(M,Pit+Rise*(.2*Size),Pit+Way*(.6*Size)+Rise*(.75*Size),Pit+Way*(1.2*Size)+Rise*(.5*Size),
              (Rise^Way)*(.36*Size),Rise*(.06*Size),Shade(Leaf,.7),Leaf);
    }
    // Two barrels, one of them heaped with apples. They swell in one curve from the foot to the
    // rim, and their staves are only jointed under a hoop.
    void Barrels(Mesh& M,V P,const FQuat& R)
    {
        constexpr int Steps=22;
        const XY Bend[]={XY(34.6,-5.),XY(40.,17.),XY(42.4,48.),XY(40.,79.),XY(35.2,99.)};
        const Ink Oak(0x8f5234,.7f),Fresh(0xad643a,.7f),Iron(0x42354b,.38f,.74f),Lid(0xd49b66);
        auto Bulge=[&](double Z)
        {
            int J=0;
            while(J<3 && Z>Bend[J+1].Y)++J;
            return FMath::Lerp(Bend[J].X,Bend[J+1].X,(Z-Bend[J].Y)/(Bend[J+1].Y-Bend[J].Y));
        };
        for(double Side:{-1.,1.})
        {
            const V Base=P+R.GetAxisY()*(Side*43.6);
            const bool Full=Side>0.;
            // The wood darkens towards the ground.
            Cooper(M,Base,R,Steps,Bend,[&](double Z){return Shade(Wash(Oak,Fresh,Z*.01),Z<0.?.8:1.05);});
            for(double Z:{17.,48.,79.})Spin(M,Base,R,{Steps},
                {{Bulge(Z-4.2)-.6,Z-4.2,Shade(Iron,.6)},{Bulge(Z-3.)+1.3,Z-3.,Iron},
                 {Bulge(Z+3.)+1.3,Z+3.,Shade(Iron,1.3)},{Bulge(Z+4.2)-.6,Z+4.2,Shade(Iron,.8)}});

            // The head is let in below the rim.
            Spin(M,Base,R,{Steps},{{35.2,99,Shade(Fresh,.95)},{34.8,101.4,Shade(Lid,1.12)},{32.4,101.4,Lid},{31.8,95,Shade(Fresh,.42)}});
            Mould(M,1,Steps,true,[&](int J,int K){return Base+R.RotateVector(Radial(K*Tau/Steps)*(J?0.:31.9))+Up(95.2);},
                  [&](int J,int){return Full?Shade(Oak,.35):Shade(Lid,J?1.:.8);});
            if(!Full)
            {
                Hewn(M,Base+Up(94.6),R,V(4.5,29,1.7),.7,Shade(Fresh,1.15));
                continue;
            }
            for(int K=0;K<10;++K)
            {
                // Six round the rim, three in the hollow between them and one on top.
                const int Tier=K<6?0:K<9?1:2;
                const double Turned=Tier?K*Tau/3.+.5:K*Tau/6.,Reach=Tier==0?21.:Tier==1?9.6:0.;
                const V Heart=Base+R.RotateVector(Radial(Turned)*Reach)+Up(Tier==0?99.:Tier==1?108.:117.5);
                const FQuat Pose=R*Turn(K*2.4)*FQuat(V::ForwardVector,.15+.4*Chance(P,20+K));
                Apple(M,Heart,Pose,8.9*(.92+.16*Chance(P,K)),Ink(K==9?0xf6b34d:K%3?0xeb6e26:0xe33415,.45f),K%3==1 || K==9);
            }
        }
    }

    // A clay water jar, glazed over the shoulder in the colour of the screens overhead. The glaze ran
    // a little before it set. It is glossy and ends below the neck. The lip, where a foot
    // could find it, keeps the dry finish of the clay.
    void Jar(Mesh& M,V P,const FQuat& R,double H)
    {
        constexpr int Steps=28;
        const V Y=R.GetAxisY();
        const Ink Clay(C.Stone),Warm(0xd98452),Collar(0xdb7b54),Cream(C.Pale),Glaze(C.Trim,.34f),Pitch(C.Dark);
        Spin(M,P,R,{Steps},
            {{25,-3,Shade(Clay,.55)},{27.2,2*H,Shade(Clay,.8)},{27,6*H,Shade(Clay,.62)},{34.4,16*H,Shade(Clay,.86)},{42.6,30*H,Clay},
             {46,45*H,Wash(Clay,Warm,.55)},{45.6,60*H,Shade(Warm,1.06)},{43.4,73*H,Warm},{41.4,81*H,Shade(Warm,.74)},
             {41.4,81*H,Shade(Glaze,.72)},{39.2,88*H,Glaze},{34.6,97*H,Shade(Glaze,1.14)},{28.2,105.5*H,Shade(Glaze,1.2)},{21.2,112.5*H,Shade(Glaze,.8)}});
        // The neck draws in and opens again in one sweep, and the lip is rolled over. People look
        // down on that, so it is as round as the belly. The neck begins inside the shoulder.
        Spin(M,P,R,{Steps},
            {{22.1,111.4*H,Shade(Collar,.62)},{19.9,115.6*H,Shade(Collar,.94)},{19.6,118.8*H,Collar},{21.2,122.6*H,Shade(Collar,.98)},
             {24.3,125.5*H,Shade(Collar,.84)},
             {24.3,125.5*H,Shade(Cream,.72)},{26.2,126.7*H,Shade(Cream,.96)},{26.5,128.4*H,Shade(Cream,1.05)},{25,129.9*H,Shade(Cream,1.09)},
             {22.6,130.1*H,Shade(Cream,1.02)},{20.6,128*H,Shade(Cream,.7)},
             {20.6,128*H,Shade(Pitch,1.1)},{18.4,118*H,Shade(Pitch,.55)},{0,113*H,Shade(Pitch,.3)}});

        // The zigzag of the larger jars in the ksar, brushed on in cream where the wall runs straight
        // from one ring to the next. No stroke is quite like the last.
        Mould(M,1,Steps,true,[&](int J,int K)
        {
            const double Z=53.5+(K%2?3.4:-3.4)+(J?2.3:-2.3)+.9*(Chance(P,90+K+J*Steps)-.5),Wall=46.-.4*(Z-45.)/15.;
            return P+R.RotateVector(Radial(K*Tau/Steps)*(Wall+.22)+Up(Z*H));
        },[&](int J,int K){return Shade(Cream,(J?1.03:.92)*(K%2?1.02:.96));});

        // Seven runs of glaze from under the lowest cord.
        Mould(M,2,Steps,true,[&](int J,int K)
        {
            constexpr double Share[]={0.,.66,1.,.6};
            const double Fall=1.5+Share[K%4]*(3.+10.*Chance(P,K/4)),Z=J==2?79.:76.5-(J?.45:1.)*Fall;
            const double Wall=Z>73.?43.4-.25*(Z-73.):45.6-.169*(Z-60.);
            return P+R.RotateVector(Radial(K*Tau/Steps)*(Wall+(J==0?-.2:J==1?.5+.07*Fall:.25))+Up(Z*H));
        },[&](int J,int){return Shade(Glaze,J==0?.7:J==1?1.12:.8);});

        // Raised cords. Each lies on the slope of the wall, so its two hems differ.
        struct FCord {double Low,Crest,High,Z;};
        for(const FCord& Cord:{FCord{42.,44.,40.9,79.},FCord{40.4,42.3,39.,85.},FCord{36.8,38.3,34.5,94.}})
            Spin(M,P,R,{Steps},{{Cord.Low,(Cord.Z-2.2)*H,Shade(Cream,.7)},{Cord.Crest,Cord.Z*H,Shade(Cream,1.06)},{Cord.High,(Cord.Z+2.2)*H,Shade(Cream,.84)}});
        for(double Side:{-1.,1.})
        {
            auto On=[&](double Out,double Z){return P+Y*(Side*Out)+Up(Z*H);};
            const V Loop[]={On(25.,105.),On(39.,109.5),On(49.5,102.),On(49.,89.),On(39.5,80.)};
            Stem(M,Loop,4.2,3.5,Shade(Clay,1.1),Shade(Clay,.85),8,2,false);
        }
    }

    // Two bales of straw, each drawn in by two turns of twine. The straw lies along Y, so every
    // lobe is a skin with a grain and the engraver thatches it. The light runs on from there
    // into the creases and round both ends.
    void Bales(Mesh& M,V P,const FQuat& R)
    {
        constexpr int Cols=16;
        const V X=R.GetAxisX(),Y=R.GetAxisY();
        const Ink Twine(0x885130);
        for(int I=0;I<2;++I)
        {
            const V Base=P+Y*(I?48.:-48.);
            double Flake[8];
            for(double& Each:Flake)Each=Growth.FRandRange(.77f,1.12f);
            // Out of the ground behind, over the top and down the front, on a square with soft corners.
            auto On=[&](double Along,double Inset,int K)
            {
                const double B=(K-3)*Tau/20.,U=cos(B),W=sin(B),Deep=Inset+1.8*Chance(Base,K);
                return Base-X*(FMath::Sign(U)*pow(FMath::Abs(U),.4)*(62.-Deep))+Y*Along+
                    Up(K%Cols?48.+FMath::Sign(W)*pow(FMath::Abs(W),.4)*(54.-Deep):-6.);
            };
            auto Out=[&](int K){return ((On(0.,0.,FMath::Min(K+1,Cols))-On(0.,0.,FMath::Max(K-1,0)))^Y).GetSafeNormal();};
            // The flakes of a bale differ a little, and all of it darkens towards the ground.
            auto Straw=[&](int K,double Light)
            {
                const double High=FMath::Clamp((On(0.,0.,K)-Base).Z,0.,101.);
                return Tint(0xe8aa4c,Flake[FMath::Min(int(High/12.8),7)]*Light*(.8+.003*High));
            };
            for(const XY& Lobe:{XY(-42.,-30.),XY(-22.,22.),XY(30.,42.)})
                Staves(M,Cols,false,[&](int End,int K){return On(End?Lobe.Y:Lobe.X,0.,K);},[&](int,int K,V){return Straw(K,1.);});
            // Three rows, each with its place along Y and its inset.
            auto Fold=[&](const XY& Low,const XY& Middle,const XY& High)
            {
                const XY Row[]={Low,Middle,High};
                const int First=M.P.Num();
                Mould(M,2,Cols,false,[&](int J,int K){return On(Row[J].X,Row[J].Y,K);},[&](int J,int K){return Straw(K,1.-.055*Row[J].Y);});
                for(int J=0;J<3;++J)for(int K=0;K<=Cols && Row[J].Y<=0.;++K)M.N[First+J*(Cols+1)+K]=Out(K);
            };
            Fold(XY(-47.,5.6),XY(-45.6,1.8),XY(-42.,0.));
            Fold(XY(42.,0.),XY(45.6,1.8),XY(47.,5.6));
            for(double S:{-1.,1.})
            {
                Mould(M,1,Cols+1,true,[&](int J,int K){return J?Base+Y*(S*47.)+Up(48.):On(S*47.,5.6,S>0.?K:Cols-K);},
                      [&](int J,int K){return J?Tint(0xe8aa4c,1.05):Straw(S>0.?K:Cols-K,.72);});

                Fold(XY(S*26.-4.,0.),XY(S*26.,4.4),XY(S*26.+4.,0.));
                Mould(M,2,Cols,false,[&](int J,int K){return On(S*26.+2.3*(J-1),J==1?.3:2.6,K);},
                      [&](int J,int K){return Shade(Twine,(J==1?1.2:.7)*(K%2?1.:.84));});
                // A bow where the top turns down.
                const V Knot=On(S*26.,-.4,10),Lift=Out(10),Fall=Y^Lift;
                for(double E:{-1.,1.})
                {
                    const V Way=(Y*E-Fall*.35).GetSafeNormal(),Tail=(Fall+Y*(.4*E)).GetSafeNormal();
                    Blade(M,Knot,Knot+Way*4.4+Lift*3.2,Knot+Way*8.6+Lift*1.,(Lift^Way)*2.2,Lift*1.4,Shade(Twine,.7),Shade(Twine,1.35),2,1.);
                    Blade(M,Knot,Knot+Tail*6.+Lift*1.8,Knot+Tail*(11.+E)-Lift*1.5,(Lift^Tail)*1.1,Lift*.5,Shade(Twine,.8),Shade(Twine,1.2),1);
                }
            }
            // Stray stalks. None of them lies quite along the others.
            for(int K=0;K<14;++K)
            {
                const int Col=2+int(12.9*Chance(Base,60+K));
                const V Seat=On(FMath::Lerp(-44.,44.,Chance(Base,80+K)),.5,Col),Lift=Out(Col);
                const V Way=(Y*(K%2?1.:-1.)+Lift*.5+X*(Chance(Base,100+K)-.5)).GetSafeNormal();
                const double Long=9.+9.*Chance(Base,120+K);
                Blade(M,Seat,Seat+Way*(Long*.5)+Lift*(Long*.08),Seat+Way*Long-Lift*(Long*.1),(Lift^Way).GetSafeNormal()*.6,Lift*.25,
                      Tint(0xe8aa4c,.8),Tint(0xe8aa4c,1.2),1);
            }
            Rosette(M,Base+Up(100),26,7);
        }
    }

    // A crystal of six sides, no two of them alike. Its tip leans off the middle and its arrises
    // are struck off to catch the light. The colour pales from root to tip across all of them.
    void Crystal(Mesh& M,V Foot,const FQuat& Pose,double Radius,double Long,double Peak,const Ink& Low,const Ink& High)
    {
        constexpr int Sides=6;
        const Ink Shaft(FLinearColor(1.f,1.f,1.f,.15f*.25f),.14f,.26f),Point(FLinearColor(1.f,1.f,1.f,.33f*.25f),.15f,.1f);
        const int First=M.P.Num();
        const V Axis=Pose.GetAxisZ(),Heart=Foot+Axis*(.5*Long);
        const V Tip=Foot+Pose.RotateVector(Radial(Tau*Chance(Foot,30))*(.24*Radius)+Up(Long));
        V Root[Sides],Neck[Sides];
        for(int K=0;K<Sides;++K)
        {
            const V Arm=Radial((K+.4*(Chance(Foot,K)-.5))*Tau/Sides)*(Radius*(.9+.2*Chance(Foot,10+K)));
            Root[K]=Foot+Pose.RotateVector(Arm*.8);
            Neck[K]=Foot+Pose.RotateVector(Arm+Up(Long-Peak*(.76+.48*Chance(Foot,20+K))));
        }
        // A corner, moved a little along the side that lies before or behind it.
        auto Beside=[&](const V* Ring,int K,int Way){return FMath::Lerp(Ring[K%Sides],Ring[(K+Way)%Sides],.085);};
        for(int K=0;K<Sides;++K)
        {
            constexpr int Back=Sides-1;
            const V A=Beside(Root,K,1),B=Beside(Root,K+1,Back),D=Beside(Neck,K+1,Back),E=Beside(Neck,K,1);
            const double Light=.78+.34*Chance(Foot,40+K);
            Facet(M,{{A,Light*.6},{B,Light*.6},{D,Light},{E,Light*1.08}},Shaft,Heart,.12);
            Facet(M,{{E,Light},{D,Light*.94},{Tip,Light*1.12}},Point,Heart,.12);
            // The arris at the near end of this side, and the ridge that it runs up into.
            const V Under=Beside(Root,K,Back),Over=Beside(Neck,K,Back);
            Facet(M,{{Under,.8},{A,.8},{E,1.3},{Over,1.3}},Shaft,Heart,.12);
            Facet(M,{{Over,1.2},{E,1.2},{Tip,1.2}},Point,Heart,.12);
        }
        for(int K=First;K<M.P.Num();++K)
        {
            const double Rise=FMath::Clamp(((M.P[K]-Foot)|Axis)/Long,0.,1.);
            const FLinearColor Coat=M.Colors[K];
            M.Colors[K]=FMath::Lerp(Low.Color,High.Color,float(Rise*Rise))*Coat.R;
            M.Colors[K].A=Coat.A;
        }
    }
    // One great crystal and three lesser ones out of a split rock, with young points between them.
    void Crystals(Mesh& M,V P,const FQuat& R,double A,double H)
    {
        const Ink Violet(0x996bec),Rose(0xe0abfa),Teal(0x6fcfdf),Rime(0xaffffc);
        Boulder(M,P,61,42,A);
        for(int I=0;I<4;++I)
        {
            const V Base=P+Radial(A+.57+I*Tau/3)*(I?36.:0.);
            const FQuat Rake=R*Turn(I*Tau/3)*FQuat(V::RightVector,I?.38:.1);
            Crystal(M,Base+Rake.GetAxisZ()*8.,Rake,I?16.:27.,H*(I?78.+17*I:181.)-8.,37.,I%2?Teal:Violet,I%2?Rime:Rose);
        }
        for(int I=0;I<6;++I)
        {
            const double Bearing=A+1.617+(I/2)*Tau/3+(I%2?.3:-.27),Long=27.+17.*Chance(P,50+I);
            const FQuat Rake=Turn(Bearing)*FQuat(V::RightVector,.4+.4*Chance(P,60+I));
            Crystal(M,P+Radial(Bearing)*(I%2?39.:31.)+Up(12),Rake,.2*Long,Long,.45*Long,I%3?Violet:Teal,I%3?Rose:Rime);
        }
    }

    // Mossy remnants of a timber pier, whipped with rope. Lit mushrooms sprout on the stumps.
    void Stumps(Mesh& M,V P,const FQuat& R)
    {
        constexpr int Steps=18;    // two to a plank
        const Ink Timber(C.Dark),Cut(0x8b6068),Rope(0xba936a),Moss(C.Herb),Sprig(C.Tip),Pale(C.Pale);
        for(int I=0;I<3;++I)
        {
            const V Base=P+R.GetAxisY()*((I-1)*70);
            const double Z=I==1?91.:72.+18.*I;
            auto Ring=[&](double Angle,double Reach,double Rise){return Base+R.RotateVector(Radial(Angle)*Reach+Up(Rise));};
            auto On=[&](double Reach,double Rise,int K)
            {
                return Ring(K*Tau/Steps,Reach*((K%2?1.03:.95)+.07*(Chance(Base,K%Steps)-.5)),Rise);
            };
            Staves(M,Steps,true,[&](int End,int K){return End?On(31.,Z,K):On(35.,-8.,K);},
                   [&](int End,int K,V){return Shade(Timber,(K%2?1.6:.72)*(End?1.1:.8));});
            Mould(M,1,Steps,true,[&](int J,int K){return J?On(27.5,Z+1.8,K):On(31.,Z,K);},
                  [&](int J,int K){return Shade(Timber,J?.8:K%2?2.:1.25);});
            Mould(M,1,Steps,true,[&](int J,int K){return J?Base+Up(Z+1.2):On(27.8,Z+1.2,K);},[&](int J,int){return J?Shade(Cut,.7):Cut;});

            // Four turns of rope. The skin climbs one turn on its way round, so that it closes on
            // itself. Both ends are tucked in, and a tail hangs from the lower one.
            const double Seam=2.1+1.9*I;
            Mould(M,8,Steps,false,[&](int J,int K)
            {
                const bool Tucked=J==0 || J==8 || (J==1 && K==0) || (J==7 && K==Steps);
                return Ring(Seam+K*Tau/Steps,Tucked?30.5:J%2?36.6:33.8,Z-24.+2.*J+4.*K/Steps);
            },[&](int J,int K){return Shade(Rope,(J%2?1.12:.52)*((J/2+K)%2?1.:.83));});
            const V Tail[]={Ring(Seam+.24,35.,Z-21.),Ring(Seam+.14,37.4,Z-28.),Ring(Seam+.2,36.6,Z-37.),Ring(Seam+.07,38.2,Z-46.)};
            Stem(M,Tail,2.1,1.8,Shade(Rope,.8),Rope,5,2);

            // A cushion of moss. Here and there it has crept over the edge.
            Mould(M,3,14,true,[&](int J,int K)
            {
                constexpr double Reach[]={25.,23.5,13.,0.},Rise[]={1.,3.8,5.6,6.2};
                const double Over=FMath::Clamp(3.*Chance(Base,30+K/2)-1.7,0.,1.),Uneven=.92+.16*Chance(Base,50+K);
                return Ring(K*Tau/14.,Reach[J]*Uneven+(J==0?9.5:J==1?9.:0.)*Over,Z+Rise[J]-(J==0?6.:J==1?.6:0.)*Over);
            },[&](int J,int K){return Shade(Wash(Moss,Sprig,J==0?.3:J==1?.16:.04),J==0?.8:J==1?1.12:K%2?1.:.94);});

            for(int K=0;K<2;++K)
            {
                const Ink Lit(K?C.Bloom:C.Trim,.43f,.08f,.6f);
                const double Size=14.*(.88+.24*Chance(Base,70+K));
                const V Lean=R.RotateVector(Radial(Tau*Chance(Base,80+K))),Foot=Base+R.GetAxisY()*(K*21-9)+Up(Z+2.);
                const V Tip=Foot+Up(15.+11.*K)+R.GetAxisX()*4.,Stalk[]={Foot,FMath::Lerp(Foot,Tip,.5)+Lean*2.4,Tip};
                Stem(M,Stalk,4.4,2.8,Shade(Pale,.7),Pale,7,2,false);
                // Gills below, a pale lip and a round crown.
                Spin(M,Tip,FQuat::FindBetweenNormals(V::UpVector,(Up(1.)-Lean*.22).GetSafeNormal()),{14},
                    {{.24*Size,-.16*Size,Shade(Lit,.45)},{.84*Size,-.26*Size,Shade(Lit,.75)},{Size,-.04*Size,Wash(Lit,Pale,.45)},
                     {.9*Size,.28*Size,Lit},{.54*Size,.56*Size,Shade(Lit,.92)},{0,.68*Size,Shade(Lit,.8)}});
            }
        }
    }

    // A short piece of local cover. A marker never straddles a gate, a
    // landing or a route to loot. Scale, position and health are independent
    // of whether a peer built the geometry.
    void Marker(V P,double A,bool Beacon)
    {
        const int Form=Region;
        const bool Stone=Form==0 || Form==2 || Form==6;
        const auto Kind=Stone?ENightPart::Masonry:Form==4?ENightPart::Prop:ENightPart::Timber;
        const int Id=Kit.Panel(Kind,Stone?240:Form==4?108:166);
        const double H=Beacon?1.15:1.;
        const V Half=Form==0?V(38,38,91*H):Form==1?V(51,86,54):Form==2?V(52,50,77*H):
            Form==3?V(42,88,55):Form==4?V(46,48,62*H):Form==5?V(59,94,52):Form==6?V(42,41,84*H):V(37,99,51);
        const FNightBuild& Reference=Kit;
        Kit.Block(Id,Reference.Heading.UnrotateVector(P+Up(Half.Z)-Kit.Origin),Half,Turn(A-Lot.Yaw));
        if(!Painting)return;
        auto& M=Kit.Art(Id);
        const FQuat R=Turn(A);
        if(Form==0)
        {
            Lantern(M,P,R,H);
            Kit.Kindle(Id,P+Up(94*H)+Up(31*H),184.,0xffb241);
        }
        else if(Form==1)Logs(M,P,R);
        else if(Form==2)Sentinel(M,P,R,A,H);
        else if(Form==3)Barrels(M,P,R);
        else if(Form==4)Jar(M,P,R,H);
        else if(Form==5)Bales(M,P,R);
        else if(Form==6)Crystals(M,P,R,A,H);
        else Stumps(M,P,R);
    }

    void Drift(V Local,double Size,double A,bool Rich)
    {
        auto& M=Kit.Art(Ground);
        const int Count=Rich?24:12;
        for(int I=0;I<Count;++I)
        {
            const V Rad=Radial(A);
            const double U=Growth.FRandRange(-1.f,1.f),W=Growth.FRandRange(-.45f,.45f);
            const V Seed=Local+(Rad*U+(V::UpVector^Rad)*W)*Size;
            const V At=Floor(Seed);
            if(At.Z<27. || NightCourt::Wear(Lot.Kind,Seed.X*.01,Seed.Y*.01)>.42)continue;
            const double Power=Growth.FRandRange(.55f,1.35f)*(1.08-.34*FMath::Abs(U));
            const bool Lush=Region==0 || Region==2 || Region==3 || Region==7;
            const bool Shale=Region==1 || Region==4 || Region==6;
            const double Roll=Growth.FRand();
            if(Roll<.12 || (Shale && Roll<.44))
            {
                const double Radius=Growth.FRandRange(8.f,36.f)*Power;
                Boulder(M,At,Radius,Radius*Growth.FRandRange(.45f,.77f),A+W);
            }
            else if(Roll<.68)
            {
                if(Region==1 && Growth.FRand()<.47f)continue;
                const bool Blossom=Lush && Growth.FRand()<.39f;
                Rosette(M,At-Up(2),Power*Growth.FRandRange(15.f,39.f),Region==5?11:6,Blossom);
            }
            else
            {
                const FName Key=Shale?FName("Skerry"):Lush && Roll>.87?FName(Region==7?"Toadstool":"Fern"):
                    FName(Region==0 || Region==2?"Moss":"Tussock");
                const double Factor=Shale?.17:Region==7?.9:1.2;
                Land.Canopy.Graft(Key,At-Up(Shale?5:2),A+I*2.3999,Factor*Power,.95);
            }
        }
    }

    void Approach()
    {
        // Two broken lines of sett stones. A few are still paired while
        // others are half buried or missing, yielding to the verge.
        auto& M=Kit.Art(Ground);
        for(int Sign:{-1,1})
        {
            double X=2240.+Growth.FRandRange(0.f,108.f);
            while(X<3590.)
            {
                const double A=Growth.FRandRange(-.2f,.2f);
                const double Long=Growth.FRandRange(28.f,71.f),Wide=Growth.FRandRange(12.f,24.f);
                const double Y=Sign*(335.+59.*sin(Region*.611+X*.005))+Growth.FRandRange(-12.f,14.f);
                const V At=Floor(V(X,Y,0));
                if(Growth.FRand()>.26)
                {
                    const FQuat R=Kit.Turn(Turn(A));
                    Sett(M,At,R,Long,Wide,4.,8.,Tint(C.Stone,Growth.FRandRange(1.06f,1.42f)));
                    if(Growth.FRand()<.46f)
                        Sett(M,At+R.GetAxisY()*(Sign*(Wide+18.)),R,Long*.58,14.,3.,5.,C.Stone);
                }
                X+=Long*2+Growth.FRandRange(10.f,62.f);
            }
        }
        for(int I=0;I<154;++I)
        {
            const V P(Growth.FRandRange(2200.f,3660.f),Growth.FRandRange(-450.f,450.f),0.);
            if(FMath::Abs(P.Y)<239. && I%3)continue;
            const double R=Growth.FRandRange(2.f,9.f);
            Pebble(M,Floor(P)+Up(.2),R,I*.73,Tint(I%4?C.Stone:C.Tip,Growth.FRandRange(.88f,1.21f)));
        }
    }

    void Lay()
    {
        // Make a distinct silhouette by each gate without turning all eight
        // into mirror images. Leave a clear central lane for a passing buggy.
        const int Desired=Region==6?8:Region==4?6:7;
        for(int I=0;I<Desired;++I)
        {
            bool Placed=false;
            for(int Try=0;Try<15 && !Placed;++Try)
            {
                const bool Gate=I<2;
                const double A=Gate?(I==0?1.:-1.)*Plan.FRandRange(.235f,.418f):
                    ((I-2+Plan.FRandRange(.44f,.94f))*Tau/(Desired-2)+Region*.371);
                const double Reach=Plan.FRandRange(2480.f,3320.f);
                const V Local=Radial(A)*Reach;
                const V P=Floor(Local);
                if(FMath::Abs(P.Z-Lot.Origin.Z)>6. || NightCourt::Wear(Lot.Kind,Local.X*.01,Local.Y*.01)>.18 ||
                   NightReach::Trail(XY(P))<384.f || !Room(P,128.))continue;
                Seats.Add(P);
                const double Heading=Lot.Yaw+A+Plan.FRandRange(-.32f,.32f);
                Marker(P,Heading,Gate);
                if(Painting)Drift(Local,327.,A+1.42,true);
                Placed=true;
            }
        }
        if(!Painting)return;
        Approach();
        // Cluster at an oblique angle, following the wind around the walls
        // and feathering into the ordinary scatter outside the reservation.
        for(int I=0;I<71;++I)
        {
            const double A=Growth.FRand()*Tau;
            const double Radius=Growth.FRandRange(2240.f,4030.f);
            const V Local=Radial(A)*Radius;
            if(NightCourt::Wear(Lot.Kind,Local.X*.01,Local.Y*.01)>.33 ||
               NightReach::Trail(XY(Kit.At(Local)))<338.f)continue;
            const double Span=Growth.FRandRange(122.f,382.f);
            const bool Thriving=sin(A*4.5+Region)>-.25;
            Drift(Local,Span,A+Growth.FRandRange(.99f,1.74f),Thriving);
        }
    }
};
}

void Dress(FNightLandscape& Site,const NightReach::FSite& Lot)
{
    FVerge Apron(Site,Lot);
    Apron.Lay();
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp,Display,TEXT("Gate %d cover %d planting %d triangles"),
        Lot.Kind,Apron.Seats.Num(),Apron.Kit.Art(Apron.Ground).I.Num()/3);
#endif
}
}
