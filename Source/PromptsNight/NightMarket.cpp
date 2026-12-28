#include "NightMarket.h"
#include "NightStructure.h"
#include "NightLandscape.h"

using namespace Reef;
namespace ShoalArt
{
namespace MarketArt
{
static FQuat Swivel(double A){return FQuat(V::UpVector,A);}
static V Step(double A){return V(cos(A),sin(A),0);}
static V Z(double Value){return V(0,0,Value);}
constexpr double Tau=UE_DOUBLE_TWO_PI;
constexpr uint32 Lacquer[]={0xff7152,0x26b39b,0xfb576b,0x6982e7,0xf7ac3f,0x51b9cc,0xd864ae,0xbd3539};
constexpr uint32 Roofs[]={0xc44945,0x176579,0xb63857,0x4c4484,0xc96835,0x3a7a90,0x8c397a,0xaf3449};
const FPaint Honey(0xffb653,.36,.51,.14),Rail(0x5d303c,.78),Post(0x3f2741,.74),Pale(0xffe8bb,.84);
const FPaint Brick(0x9d5341,.83),Slate(0x5d516c,.83),Glass(0xffb148,.31,.22,.69);
// Where the festival cords are made fast. One function strings them and others draw
// what they are tied to: the masts on the shops, the ring beam of the Lamplighter
// and the lower collar of the Great Steamer.
static double StringHeight(int District){return District==3?771.:689.;}
constexpr double BeamTie=613.,CollarTie=765.;
}

// Eight guilds, one per district. Raise() builds the panels of a shop and decides
// what holds each of them up. Everything else hangs art on the panel that carries
// it, so paint, lamps and wares leave together with the collider they were fixed
// to. Roof skins lie on the slab that feet land on, shopfronts stay within a
// forearm of the wall, and between knee and head height a roof is open framing.
// Nothing may look like cover it doesn't provide.
namespace GuildArt
{
using namespace MarketArt;
enum EGuild {Lanternwrights,Pilots,KoiKeepers,Cooks,Dyers,Kitewrights,Glassblowers,Moonwatchers};

static FPaint Tone(FPaint Paint,float K)
{
    Paint.Color=FLinearColor(Paint.Color.R*K,Paint.Color.G*K,Paint.Color.B*K,Paint.Color.A);
    return Paint;
}
static FPaint Blend(FPaint A,const FPaint& B,float T)
{
    A.Color=FMath::Lerp(A.Color,B.Color,T);
    return A;
}
// How many sides a round piece gets for its radius. The flats fall short of the round by about a
// quarter of a centimetre whatever its size, so a cup stays cheap and a barrel stays round.
static int Corners(double R){return FMath::Clamp(2*FMath::CeilToInt32(2.1*FMath::Sqrt(R)),8,28);}

// One place on the outline of a turned piece: how far up its axle, how far out from it
// and its paint. The same place twice running leaves a sharp edge there.
struct FTurn
{
    double Up,Out;
    FPaint Paint;
};

// One place along a bent piece, and how thick it is there.
struct FKnot
{
    V At;
    double R;
};

// Joinery in a building's own space. +X looks out of the wall being worked on,
// +Y runs along it. One bench cuts lacquered timber, another cuts silk.
struct FBench
{
    FReefMesh& M;
    V Base;
    FQuat Turn;

    int Mark() const {return M.P.Num();}
    V At(V P) const {return Base+Turn.RotateVector(P);}
    FQuat Toward(V Normal) const {return Turn*FQuat::FindBetweenNormals(V::UpVector,Normal);}
    FBench Facing(double A,V Move=V::ZeroVector) const {return {M,At(Move),Turn*Swivel(A)};}
    void Vertex(V P,V Normal,const FPaint& Paint) const {M.Vertex(At(P),Turn.RotateVector(Normal),Paint);}
    // A face looks the way its first corner does. Where a strip closes to a point half of it
    // has no area. That half is left out, and the other one says where the face looks.
    void Quad(V A,V B,V D,V E,const FPaint& Paint) const
    {
        const int K=Mark();
        V Normal=((B-A)^(D-A)).GetSafeNormal();
        if(Normal.IsZero())Normal=((D-A)^(E-A)).GetSafeNormal();
        for(const V& Corner:{A,B,D,E})Vertex(Corner,Normal,Paint);
        if(!A.Equals(B,.001) && !B.Equals(D,.001))M.Tri(K,K+2,K+1);
        if(!D.Equals(E,.001) && !E.Equals(A,.001))M.Tri(K,K+3,K+2);
    }
    // The first edge takes one colour and the far edge another. Most of the
    // painted shading on these buildings is this gradient.
    void Quad(V A,V B,V D,V E,const FPaint& Near,const FPaint& Far) const
    {
        const int K=Mark();
        Quad(A,B,D,E,Near);
        M.Colors[K+2]=M.Colors[K+3]=Far.Color;
    }
    // Hide masks the faces buried in other work. 1 +X, 2 -X, 4 +Y, 8 -Y, 16 +Z, 32 -Z.
    void Box(V P,V H,const FPaint& Paint,int Hide=0,FQuat Tilt=FQuat::Identity) const
    {
        const FQuat R=Turn*Tilt;
        const V O=At(P);
        const V Axes[]={R.GetAxisX()*H.X,R.GetAxisY()*H.Y,R.GetAxisZ()*H.Z};
        for(int I=0;I<3;++I)
        {
            const V A=Axes[I],B=Axes[(I+1)%3],D=Axes[(I+2)%3];
            if(!(Hide&(1<<(2*I))))M.Quad(O+A-B-D,O+A+B-D,O+A+B+D,O+A-B+D,Paint);
            if(!(Hide&(2<<(2*I))))M.Quad(O-A+B-D,O-A-B-D,O-A-B+D,O-A+B+D,Paint);
        }
    }
    // Tubes are open, since both ends are let into something else.
    void Rod(V A,V B,double R,const FPaint& Paint,int N=6,double Taper=1.) const
    {
        const V D=B-A;
        const double L=D.Size();
        if(L>.01)M.Lathe(At(A),0,L,R,R*Taper,Paint,N,0,Tau,Toward(D/L));
    }
    void Turned(V P,double Lo,double Hi,double R0,double R1,const FPaint& Paint,int N=8) const
    {
        M.Lathe(At(P),Lo,Hi,R0,R1,Paint,N,0,Tau,Turn);
    }
    // Part of a disc on a wall is measured from straight down, towards +Y.
    void Disc(V P,V Normal,double R,const FPaint& Paint,int N=12,double From=0,double To=Tau) const
    {
        M.Lathe(At(P),0,0,R,0,Paint,N,From,To,Toward(Normal));
    }
    void Coin(V P,V Normal,double R,double H,const FPaint& Paint,int N=12) const
    {
        M.Lathe(At(P),0,H,R,R,Paint,N,0,Tau,Toward(Normal));
        Disc(P+Normal*H,Normal,R,Paint,N);
    }
    void Hoop(V P,V Normal,double R,double Gauge,const FPaint& Paint,int N=16,int Cross=4,
              double From=0,double To=Tau) const
    {
        M.Hoop(At(P),R,Gauge,Paint,N,Cross,Toward(Normal),From,To);
    }
    void Globe(V P,V Size,const FPaint& Paint,int N=8) const {M.Globe(At(P),Size,Paint,N,Turn);}
    // A turned piece in one skin, built up from its foot. Light and paint run on from ring
    // to ring as well as round the axle, except over an edge that is given twice. Yarn, rope
    // and pleated paper are fluted: every other side lies in by the share Flute and takes the
    // tone Dim, and Lay winds them round the axle, in radians to a centimetre. From and To cut
    // a part out of the round, for a piece that stands half inside something else.
    void Spun(V P,V Axle,int N,std::initializer_list<FTurn> Outline,double Flute=0.,double Lay=0.,float Dim=1.f) const
    {
        Spin(P,Axle,N,Outline.begin(),int(Outline.size()),Flute,Lay,Dim);
    }
    void Spin(V P,V Axle,int N,const FTurn* Ring,int Count,double Flute,double Lay,float Dim,double From=0.,double To=Tau) const
    {
        const bool Whole=To-From>Tau-.01;
        const FQuat Pose=Toward(Axle);
        const V Foot=At(P),Up=Pose.GetAxisZ();
        // Which way the outline looks between two rings, out and up. A sharp edge has no
        // length, so it has no say.
        auto Look=[&](int J)
        {
            if(J<0 || J+1>=Count)return FVector2D(0.,0.);
            return FVector2D(Ring[J+1].Up-Ring[J].Up,Ring[J].Out-Ring[J+1].Out).GetSafeNormal();
        };
        int Near=0;
        for(int J=0;J<Count;++J)
        {
            const FVector2D Under=Look(J-1),Lean=(Under+Look(J)).GetSafeNormal();
            const bool Point=Ring[J].Out<=0.,Open=J>0 && Ring[J-1].Out>0.,Sewn=J>0 && !Under.IsZero();
            const int Far=Mark();
            for(int I=0;I<(Point?1:Whole?N:N+1);++I)
            {
                const bool Deep=Flute>0. && I%2;
                const V D=Pose.RotateVector(Step(From+I*(To-From)/N+Lay*Ring[J].Up));
                M.Vertex(Foot+D*(Deep?Ring[J].Out*(1.-Flute):Ring[J].Out)+Up*Ring[J].Up,
                    Point?Up*(Lean.Y<0.?-1.:1.):D*Lean.X+Up*Lean.Y,Deep?Tone(Ring[J].Paint,Dim):Ring[J].Paint);
            }
            for(int I=0;Sewn && I<N;++I)
            {
                const int Next=Whole?(I+1)%N:I+1;
                if(Open)M.Tri(Near+I,Point?Far:Far+Next,Near+Next);
                if(!Point)M.Tri(Open?Near+I:Near,Far+I,Far+Next);
            }
            Near=Far;
        }
    }
    void Spun(V P,int N,std::initializer_list<FTurn> Outline) const {Spun(P,V::UpVector,N,Outline);}
    // The front of a ring that is let into a wall, which would hide the rest of it. It starts
    // Sunk behind P, stands a Gauge proud of it and is a Gauge wide on either side of R.
    void Halo(V P,V Normal,double R,double Gauge,double Sunk,const FPaint& Paint,int N,double From=0.,double To=Tau) const
    {
        const FPaint Under=Tone(Paint,.66f);
        const FTurn Roll[]={{-Sunk,R+Gauge,Under},{.88*Gauge,R+.52*Gauge,Paint},{.88*Gauge,R-.52*Gauge,Paint},{-Sunk,R-Gauge,Under}};
        Spin(P,Normal,N,Roll,UE_ARRAY_COUNT(Roll),0.,0.,1.f,From,To);
    }
    // A bent piece in one skin. Line gives each knot in turn, and the light follows both
    // the bend and every swelling. A last knot without thickness closes it in a point.
    template<class FLine>
    void Tube(int Steps,int N,FLine Line,const FPaint& Root,const FPaint& Tip) const
    {
        V Ahead=(Line(1).At-Line(0).At).GetSafeNormal();
        V Across=(Ahead^(FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
        int Near=0;
        for(int J=0;J<=Steps;++J)
        {
            const FKnot Here=Line(J),Back=Line(FMath::Max(J-1,0)),Fore=Line(FMath::Min(J+1,Steps));
            const V Reach=Fore.At-Back.At,Onward=Reach.GetSafeNormal();
            Across=FQuat::FindBetweenNormals(Ahead,Onward).RotateVector(Across);
            Ahead=Onward;
            const V Beside=Ahead^Across;
            const double Swell=(Fore.R-Back.R)/FMath::Max(.01,Reach.Size());
            const bool Point=J>0 && Here.R<=0.;
            const int Far=Mark();
            for(int I=0;I<N;++I)
            {
                const int Next=(I+1)%N;
                if(J)
                {
                    M.Tri(Near+I,Point?Far:Far+Next,Near+Next);
                    if(!Point)M.Tri(Near+I,Far+I,Far+Next);
                }
                if(Point && I)continue;
                const V Out=Across*cos(I*Tau/N)+Beside*sin(I*Tau/N);
                Vertex(Here.At+Out*Here.R,Point?Ahead:(Out-Ahead*Swell).GetSafeNormal(),Blend(Root,Tip,J/float(Steps)));
            }
            Near=Far;
        }
    }
    // A curved skin with shared normals, for paper, canvas and hide. Shape answers with a
    // place for each share of the way along (A) and up (T). As with a strip, its front is
    // where A runs to the right. A side that is drawn in to one point closes in a clean fan.
    template<class FShape,class FShade>
    void Sheet(int Cols,int Rows,FShape Shape,FShade Shade) const
    {
        constexpr double Pinch=.004;
        const int K=Mark(),Row=Cols+1;
        const bool Loop=(Shape(0.,.5)-Shape(1.,.5)).IsNearlyZero(.01);
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Cols;++I)
        {
            // The light is taken from just inside the hem, where the skin still has a width.
            // One that closes on itself has no hem there, and is lit across the join.
            const double A=I/double(Cols),T=J/double(Rows);
            const bool Join=Loop && (I==0 || I==Cols);
            const double U=Join?0.:FMath::Clamp(A,Pinch,1.-Pinch),W=FMath::Clamp(T,Pinch,1.-Pinch);
            const V Along=(Shape(U+Pinch,W)-Shape(Join?1.-Pinch:U-Pinch,W)).GetSafeNormal(1.e-14);
            const V Up=(Shape(U,W+Pinch)-Shape(U,W-Pinch)).GetSafeNormal(1.e-14);
            Vertex(Shape(A,T),(Along^Up).GetSafeNormal(),Shade(A,T));
        }
        auto Apart=[&](int One,int Two){return !M.P[One].Equals(M.P[Two],.001);};
        for(int J=0;J<Rows;++J)for(int I=0;I<Cols;++I)
        {
            const int Q=K+J*Row+I,R=Q+Row;
            if(Apart(Q,Q+1) && Apart(Q+1,R+1))M.Tri(Q,R+1,Q+1);
            if(Apart(Q,R) && Apart(R,R+1))M.Tri(Q,R,R+1);
        }
    }
    template<class FLow,class FHigh>
    void Strip(int N,FLow Low,FHigh High,const FPaint& Near,const FPaint& Far) const
    {
        for(int I=0;I<N;++I)
        {
            const double A=I/double(N),B=(I+1.)/N;
            Quad(Low(A),Low(B),High(B),High(A),Near,Far);
        }
    }
    // The same between two curves that bend, in one skin. A strip is for sawn edges.
    template<class FLow,class FHigh>
    void Band(int N,FLow Low,FHigh High,const FPaint& Near,const FPaint& Far) const
    {
        Sheet(N,1,[&](double A,double T){return FMath::Lerp(Low(A),High(A),T);},[&](double,double T){return T>.5?Far:Near;});
    }
    // A line carved in relief along Path. It is round on its back and drawn out at both ends.
    // Half is its width to either side where it is broadest, and Rise how far it stands out.
    template<class FPath>
    void Stroke(int Cuts,FPath Path,double Half,double Rise,const FPaint& Root,const FPaint& Tip) const
    {
        Sheet(2,Cuts,[&](double A,double T)
        {
            const double Side=2.*A-1.,W=FMath::Clamp(T,.01,.99),Full=FMath::Pow(FMath::Max(0.,sin(UE_DOUBLE_PI*T)),.6);
            const V Across=((Path(W+.01)-Path(W-.01))^V::ForwardVector).GetSafeNormal();
            return Path(T)+Across*(Side*Half*Full)+V(Rise*Full*(1.-Side*Side),0,0);
        },[&](double,double T){return Blend(Root,Tip,float(T));});
    }
    // A counter or a shelf on a wall, H about its middle P. The front edge is rounded over and
    // takes the grain along it. Nobody sees the back.
    void Ledge(V P,V H,const FPaint& Paint) const
    {
        constexpr int Cuts=4;
        const double Back=P.X-H.X,Nose=P.X+H.X-H.Z,Y0=P.Y-H.Y,Y1=P.Y+H.Y,Low=P.Z-H.Z,High=P.Z+H.Z;
        auto Edge=[&](double T,double Y){return V(Nose+H.Z*cos(UE_DOUBLE_PI*(T-.5)),Y,P.Z+H.Z*sin(UE_DOUBLE_PI*(T-.5)));};
        Quad(V(Nose,Y0,High),V(Nose,Y1,High),V(Back,Y1,High),V(Back,Y0,High),Paint);
        Quad(V(Back,Y0,Low),V(Back,Y1,Low),V(Nose,Y1,Low),V(Nose,Y0,Low),Tone(Paint,.8f));
        Sheet(1,Cuts,[&](double A,double T){return Edge(T,FMath::Lerp(Y0,Y1,A));},[&](double,double T){return Tone(Paint,float(.8+.3*T));});
        for(int End:{0,1})
        {
            const double Y=End?Y1:Y0;
            const V Out(0,End?1.:-1.,0);
            const int K=Mark();
            Vertex(V(Back,Y,Low),Out,Paint);
            for(int J=0;J<=Cuts;++J)Vertex(Edge(J/double(Cuts),Y),Out,Paint);
            Vertex(V(Back,Y,High),Out,Paint);
            for(int J=1;J<Cuts+2;++J)M.Tri(K,End?K+J:K+J+1,End?K+J+1:K+J);
        }
    }
    // Squared timber steamed to a curve. Its four edges are crisp and each face takes one
    // light from end to end. Level is the way across it that never turns.
    template<class FPath>
    void Bent(int N,FPath Path,V Level,double Wide,double Deep,const FPaint& Paint) const
    {
        auto Edge=[&](double T,double S,double Q)
        {
            const double W=FMath::Clamp(T,.01,.99);
            const V Ahead=(Path(W+.01)-Path(W-.01)).GetSafeNormal();
            return Path(T)+Level*(S*Wide)+(Ahead^Level)*(Q*Deep);
        };
        for(double S:{-1.,1.})
        {
            Band(N,[&](double T){return Edge(T,S,S);},[&](double T){return Edge(T,S,-S);},Paint,Paint);
            Band(N,[&](double T){return Edge(T,-S,S);},[&](double T){return Edge(T,S,S);},Paint,Paint);
            const double End=.5+.5*S;
            Quad(Edge(End,-S,-1.),Edge(End,S,-1.),Edge(End,S,1.),Edge(End,-S,1.),Paint);
        }
    }
    // Breeze reads UV.X as the share of each gust that a vertex takes. A
    // signed weight rocks a beam about its pivot. Only silk may be stirred.
    template<class FGust>
    void Stir(int From,FGust Gust) const
    {
        for(int I=From;I<M.P.Num();++I)M.UV[I].X=Gust(Turn.UnrotateVector(M.P[I]-Base));
    }
};

// A fair curve through a few places, from the first of them (0) to the last (1).
static V Spline(const V* Way,int Count,double T)
{
    const double Along=FMath::Clamp(T,0.,1.)*(Count-1);
    const int I=FMath::Min(Count-2,int(Along));
    const V Leave=I?(Way[I+1]-Way[I-1])*.5:Way[1]-Way[0];
    const V Arrive=I+2<Count?(Way[I+2]-Way[I])*.5:Way[I+1]-Way[I];
    return FMath::CubicInterp(Way[I],Leave,Way[I+1],Arrive,Along-I);
}

// The same for a breadth that was measured at a few places, however unevenly.
static double Fair(TConstArrayView<double> Place,TConstArrayView<double> Breadth,double T)
{
    const int Last=Place.Num()-1;
    int I=0;
    while(I+1<Last && T>Place[I+1])++I;
    auto Slope=[&](int K)
    {
        const int Back=FMath::Max(K-1,0),Fore=FMath::Min(K+1,Last);
        return (Breadth[Fore]-Breadth[Back])/(Place[Fore]-Place[Back]);
    };
    const double Gap=Place[I+1]-Place[I];
    return FMath::CubicInterp(Breadth[I],Slope(I)*Gap,Breadth[I+1],Slope(I+1)*Gap,FMath::Clamp((T-Place[I])/Gap,0.,1.));
}

// Measurements shared by the colliders in Raise() and the art.
struct FHall
{
    int District,Unit;
    double Width,Depth,Top;     // outer faces of the walls
    double Gap,Bay;             // half the doorway, half a front bay
    double Reach,End,Fall;      // eave, verge and the pitch between them
    double Deck;                // the ridge of the slab that feet land on
    double Skin(double X) const {return Deck-FMath::Abs(X)*Fall;}
    double Lean() const {return atan(Fall);}                // the same pitch as an angle
    double Eaves() const {return Top+20.;}                  // walls run on past the loft to the rafters
    double Sash() const {return FMath::Min(86.,Bay-34.);}   // half a street window
    double Counter() const {return District==Cooks?98.:78.;}    // top of the workbench
    V Quay() const {return V(-11,Width+87,0);}              // where a crate waits outside
    // One hall in each town carries the landmark roof.
    bool Hero() const {return Unit==0;}
    // Four numbers to a town, one for each house. Forms are chosen by this, so
    // no two doors on a square belong to the same business.
    int Trade() const {return 4*(District&7)+(Unit&3);}
    // Clear height of the gable, from its sill to the purlin under the ridge.
    double Attic() const {return Deck-Top-67.;}
    // Half the width, half the height and the middle of a street window. The
    // first hall is square built, the next stands tall and the third lies low.
    V Light() const
    {
        const double Room=Bay-34.;
        switch(Unit&3)
        {
        case 1:return V(FMath::Min(60.,Room),76.,160.);
        case 2:return V(FMath::Min(98.,Room),48.,166.);
        case 3:return V(FMath::Min(74.,Room),62.,150.);
        default:return V(Sash(),66.,152.);
        }
    }
};

struct FLook
{
    FPaint Tile,Timber,Trim,Plaster,Skirt,Cloth;
    explicit FLook(const FHall& H):Tile(0u,.55f),Timber(0u,.78f),Trim(0u,.58f),Plaster(0u,.94f),Skirt(0u,.8f),Cloth(0u,.8f)
    {
        // One timber runs through a town. The first hall wears the colours of its
        // guild. Each house after it owns a roof and a wall of a neighbouring hue,
        // so a player can learn the square by colour and never lose the district.
        struct FKiln {uint32 Tile,Trim,Plaster,Skirt,Cloth;};
        static constexpr uint32 Frames[]={0x5a2b35,0x2f3157,0x76343a,0x43272f,0x865649,0x4b3a4e,0x3c3a63,0x2c2748};
        static constexpr FKiln Kilns[][4]={
            {{0xcf4730,0xf08a3c,0xf8dfb4,0x6d3b42,0xe8503a},{0x8f3350,0xf4b04a,0xf2bd8f,0x5b2f45,0xf2a03c},
             {0xdb7a2e,0x2f8f7c,0xf6e6ba,0x2f5f55,0x2f9a84},{0xb8434f,0xf0765a,0xf1d3c2,0x7a3550,0xd8456e}},
            {{0x36489a,0xe9574b,0xf4ead6,0x3a4a78,0xd9433f},{0x3d6f9c,0xf4ead6,0xc8604f,0x74303e,0x2f62c4},
             {0x2f4f86,0xf2b84b,0x6d9fa0,0x2f5563,0xf2b84b},{0x3d6f9c,0xf4ead6,0xc8604f,0x74303e,0x2f62c4}},
            {{0x1f9986,0xf0654a,0xfbe6c2,0x2f5f63,0x2fb09a},{0x23877c,0xf0654a,0xf6cdb8,0x2f5f63,0xf27d92},
             {0x2d6f95,0xf0a24a,0xe4ecd0,0x2a5570,0x4fb58a},{0x23877c,0xf0654a,0xf6cdb8,0x2f5f63,0xf27d92}},
            {{0xd5672a,0xf4b13e,0xffcf9c,0x1f7c80,0xe5532f},{0x1c8a8c,0xf4b13e,0xffdcae,0x2a5f72,0x147478},
             {0xf0b030,0xe8573a,0xffd9a6,0x9a3f34,0xe59a22},{0x8a3f72,0xf4b13e,0xfbd0b0,0x5d3560,0x9c3f74}},
            {{0xe5b382,0x2fb8b0,0xfff0d6,0x37969c,0xf0567f},{0xd79a86,0x3f74c8,0xf2b795,0x2f5a9c,0xf6a02f},
             {0xe8c48e,0xd8527c,0xf5d592,0x96405f,0x2fb8b0},{0xd79a86,0x3f74c8,0xf2b795,0x2f5a9c,0xf6a02f}},
            {{0x3f97b8,0xf2c566,0xf7ead0,0x35627e,0xe93845},{0x2b8d86,0xf2c566,0xf3dfc4,0x2c5f62,0xf0843c},
             {0xd8503f,0xf2c566,0xf8efdc,0x8a3340,0x2f7ea5},{0x2b8d86,0xf2c566,0xf3dfc4,0x2c5f62,0xf0843c}},
            {{0x79cfc4,0x5fe3d6,0xd6f3e3,0x4a5c8c,0x7a7df0},{0x9d95ea,0x8fe6de,0xe2def6,0x4f4a90,0x5fc7d8},
             {0xf0a39a,0x64d6ca,0xf8e4da,0x7b5a8c,0xf08f96},{0x9d95ea,0x8fe6de,0xe2def6,0x4f4a90,0x5fc7d8}},
            {{0x4d3f98,0xf5cd78,0xeadff0,0x4c3f74,0x7d5fd0},{0x35508f,0xf5cd78,0xa9b0e2,0x3b3f7c,0x6fb0dc},
             {0x4d3f98,0xf5cd78,0xeadff0,0x4c3f74,0x7d5fd0},{0x35508f,0xf5cd78,0xa9b0e2,0x3b3f7c,0x6fb0dc}}};
        const FKiln& K=Kilns[H.District&7][H.Unit&3];
        Tile.Color=Dye(K.Tile,0);
        Timber.Color=Dye(Frames[H.District&7],0);
        Trim.Color=Dye(K.Trim,0);
        Plaster.Color=Dye(K.Plaster,0);
        Skirt.Color=Dye(K.Skirt,0);
        Cloth.Color=Dye(K.Cloth,0);
    }
};

// A board sawn to a convex outline and set proud of a wall or an eave. The
// outline runs along Y and up, S centimetres to the unit, about P. A sign that
// stands clear of the wall is Through, which finishes its back as well. A Soft one is
// carved instead: every corner is taken off that many times, and its edge is rolled.
static void Sawn(const FBench& Face,V P,double S,std::initializer_list<FVector2D> Outline,double Thick,
                 const FPaint& Paint,bool Through=true,int Soft=0)
{
    TArray<FVector2D,TInlineAllocator<48>> Edge(Outline);
    for(int Pass=0;Pass<Soft;++Pass)
    {
        TArray<FVector2D,TInlineAllocator<48>> Cut;
        for(int I=0;I<Edge.Num();++I)for(double T:{.25,.75})Cut.Add(FMath::Lerp(Edge[I],Edge[(I+1)%Edge.Num()],T));
        Edge=Cut;
    }
    const int N=Edge.Num();
    double Area=0.;
    for(int I=0;I<N;++I)Area+=Edge[I]^Edge[(I+1)%N];
    auto On=[&](int I,double X)
    {
        const FVector2D& Q=Edge[Area<0.?N-1-I%N:I%N];
        return P+V(X,Q.X*S,Q.Y*S);
    };
    // Which way the edge looks between one corner and the next.
    auto Look=[&](int I){const V Way=(On(I+1,0.)-On(I,0.)).GetSafeNormal();return V(0,Way.Z,-Way.Y);};
    const int Front=Face.Mark();
    if(Soft>0)
    {
        const double Roll=FMath::Min(.45*Thick,3.);
        V Heart=V::ZeroVector;
        for(int I=0;I<N;++I)
        {
            const V Out=(Look(I+N-1)+Look(I)).GetSafeNormal(),Foot=On(I,0.);
            Face.Vertex(Foot,Out,Tone(Paint,.6f));
            Face.Vertex(Foot+V(Thick-Roll,0,0),(Out+V(.35,0,0)).GetSafeNormal(),Tone(Paint,.82f));
            Face.Vertex(Foot+V(Thick,0,0)-Out*Roll,(Out+V(1.6,0,0)).GetSafeNormal(),Paint);
            const int A=Front+3*I,B=Front+3*((I+1)%N);
            for(int J:{0,1})
            {
                Face.M.Tri(A+J,B+J+1,B+J);
                Face.M.Tri(A+J,A+J+1,B+J+1);
            }
            Face.M.Tri(Front+3*N,B+2,A+2);
            Heart+=Foot/N;
        }
        Face.Vertex(Heart+V(Thick,0,0),V::ForwardVector,Tone(Paint,1.06f));
    }
    else
    {
        for(int I=0;I<N;++I)Face.Vertex(On(I,Thick),V::ForwardVector,Paint);
        for(int I=2;I<N;++I)Face.M.Tri(Front,Front+I,Front+I-1);
        for(int I=0;I<N;++I)
        {
            const int K=Face.Mark();
            Face.Quad(On(I,0.),On(I+1,0.),On(I+1,Thick),On(I,Thick),Tone(Paint,.62f));
            // Where the saw followed a curve the light does too. Real corners stay sharp.
            const V Here=Look(I),Back=Look(I+N-1),Fore=Look(I+1);
            if((Here|Back)>.8)Face.M.N[K]=Face.M.N[K+3]=Face.Turn.RotateVector((Here+Back).GetSafeNormal());
            if((Here|Fore)>.8)Face.M.N[K+1]=Face.M.N[K+2]=Face.Turn.RotateVector((Here+Fore).GetSafeNormal());
        }
    }
    if(!Through)return;
    const int Back=Face.Mark();
    for(int I=0;I<N;++I)Face.Vertex(On(I,0.),V::BackwardVector,Tone(Paint,.8f));
    for(int I=2;I<N;++I)Face.M.Tri(Back,Back+I-1,Back+I);
}

// The form of a leaf, which is also a petal, a wing, a fin and a flame. It lies in the plane
// of the wall with a fold raised along its spine. The outline is one fair swell and widest at
// Waist. Full rounds off its ends below 1, and above 1 it draws them out to points. Bow swings
// the spine aside by that share of its length. A Thick one is carved out of a board.
struct FBlade
{
    V Root,Tip;
    double Half,Rise,Waist,Thick,Full,Bow;

    double Swell(double T) const
    {
        const double Share=FMath::Pow(FMath::Clamp(T,0.,1.),FMath::Loge(.5)/FMath::Loge(Waist));
        return FMath::Pow(FMath::Max(0.,sin(UE_DOUBLE_PI*Share)),Full);
    }
    // T runs from the root to the tip, and S across from one edge (-1) to the other (1).
    V At(double T,double S) const
    {
        const double Broad=Swell(T);
        const V Level=V::ForwardVector^(Tip-Root);
        return FMath::Lerp(Root,Tip,T)+Level*(4.*Bow*T*(1.-T))+Level.GetSafeNormal()*(S*Half*Broad)+
            V(Thick+Rise*Broad*(1.-FMath::Abs(S)),0,0);
    }
};

// The two halves take a colour each, and the fold between them is the one hard line. Carved
// wood is rolled over at the rim and dark along its edge, so a petal stands clear of the one
// behind it. Cuts crowd towards the ends, where the outline turns fastest.
static void Leaf(const FBench& Face,const FBlade& Blade,const FPaint& One,const FPaint& Two,int Cuts)
{
    const bool Carved=Blade.Thick>0.;
    for(double Side:{-1.,1.})
    {
        const FPaint& Coat=Side<0.?One:Two;
        // From the fold (0) out to the rim, and on round it to the back (1) if there is one.
        auto Out=[&](double A){return Side<0.?A:1.-A;};
        Face.Sheet(Carved?2:1,Cuts,[&](double A,double T)
        {
            const double Along=T-.12*sin(Tau*T),Far=Out(A);
            if(!Carved)return Blade.At(Along,Side*Far);
            const V Rim=Blade.At(Along,Side*.93*FMath::Min(1.,2.*Far)),Back=Blade.At(Along,Side)-V(Blade.Thick,0,0);
            return FMath::Lerp(Rim,Back,FMath::Max(0.,2.*Far-1.));
        },[&](double A,double T)
        {
            return Tone(Coat,float((Carved && Out(A)>.75?.56:1.)*FMath::Lerp(.84,1.,FMath::Min(1.,2.5*T))));
        });
    }
}
static void Leaf(const FBench& Face,V Root,V Tip,double Half,double Rise,const FPaint& One,const FPaint& Two,
                 double Waist=.45,int Cuts=4,double Thick=0.,double Full=.85,double Bow=0.)
{
    Leaf(Face,FBlade{Root,Tip,Half,Rise,Waist,Thick,Full,Bow},One,Two,Cuts);
}

// Cloth or paper held along its upper edge, with the corners in the order of a quad. From
// nothing at that edge it fills out to Full in the middle of the hem.
static void Swathe(const FBench& Face,V A,V B,V D,V E,V Full,int Cols,int Rows,const FPaint& Hem,const FPaint& Head)
{
    Face.Sheet(Cols,Rows,[&](double U,double T)
    {
        const double Slack=1.-T;
        return FMath::Lerp(FMath::Lerp(A,B,U),FMath::Lerp(E,D,U),T)+Full*(Slack*(1.5-.5*Slack)*sin(UE_DOUBLE_PI*U));
    },[&](double,double T){return Blend(Hem,Head,float(T));});
}

// A bolt of cloth, wound on a hollow stick. It lies along Axle from P, and the end that
// shows is Long away. The loose edge laps over the rest at Lap, which is measured round the
// axle as in FBench::Disc. The finish is rougher than any mason would use and the end is
// dished, so UNightFacade never takes a yellow one for thatch.
static void Bolt(const FBench& Face,V P,V Axle,double Long,double R,const FPaint& Dyed,double Lap,int N=11)
{
    constexpr double Core=.3;
    const FPaint Weave(Dyed.Color,.95f);
    const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Axle);
    auto On=[&](double A,double Out,double Along){return P+Pose.RotateVector(Step(Lap+A*Tau)*(R*Out))+Axle*Along;};
    // How far out the cloth lies, from where it goes under the lap (0) to the loose edge (1).
    auto Wound=[](double A){return .86+.14*A;};
    Face.Sheet(N,1,[&](double A,double T){return On(A,Wound(A),Long*T);},
        [&](double A,double){return Tone(Weave,float(.5+.5*FMath::Min(1.,9.*A)+.14*FMath::Pow(A,6.)));});
    Face.Quad(On(0.,Wound(0.),0.),On(0.,Wound(0.),Long),On(1.,Wound(1.),Long),On(1.,Wound(1.),0.),Tone(Weave,.7f));
    // The end is drawn in towards the stick, and one long shadow winds down to it.
    const double Mouth=Long-.2*R;
    Face.Sheet(N,1,[&](double A,double T){return On(A,FMath::Lerp(Wound(A),Core,T),FMath::Lerp(Long,Mouth,T));},
        [&](double A,double T){return Tone(Weave,float((.62+.46*A)*(1.-.34*T)));});
    Face.Sheet(N,1,[&](double A,double T){return On(A,Core*(1.-T),Mouth-.7*R*T);},
        [&](double,double T){return Tone(Pale,float(.8-.68*T));});
}

// A fruit about P, R across the shoulder, with four sepals and its stalk along Axle. The
// skin is drawn in to the stalk, so the light rolls over the shoulder before it goes out.
// Only a Whole one has a heel. In a bowl nobody can see it.
static void Fruit(const FBench& Face,V P,V Axle,double R,const FPaint& Skin,int N,bool Whole)
{
    const FPaint Heel=Tone(Skin,.55f),Flush=Tone(Skin,1.14f),Pit=Tone(Skin,.45f),Sepal(0x4c9650,.7f);
    if(Whole)Face.Spun(P,Axle,N,{{-.8*R,0.,Heel},{-.9*R,.4*R,Heel},{-.6*R,.8*R,Tone(Skin,.8f)},{-.12*R,.993*R,Skin},{.38*R,.925*R,Flush},
        {.74*R,.67*R,Flush},{.87*R,.34*R,Skin},{.74*R,0.,Pit}});
    else Face.Spun(P,Axle,N,{{-.8*R,.6*R,Heel},{-.1*R,.995*R,Skin},{.5*R,.866*R,Flush},{.86*R,.42*R,Skin},{.74*R,0.,Pit}});
    const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Axle);
    Face.Sheet(8,1,[&](double A,double T)
    {
        const double Tip=FMath::Abs(cos(4.*UE_DOUBLE_PI*A));
        return P+Pose.RotateVector(Step(A*Tau)*(R*(1.-T)*FMath::Lerp(.17,.6,Tip))+Z(R*FMath::Lerp(FMath::Lerp(.9,.82,Tip),1.06,T)));
    },[&](double,double T){return Tone(Sepal,float(1.12-.5*T));});
}

// An open flower, R across, looking along Axle. Its five petals are joined at the throat
// and part towards the rim, where each of them turns back a little.
static void Blossom(const FBench& Face,V P,V Axle,double R,const FPaint& Petal,const FPaint& Eye)
{
    const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Axle);
    Face.Sheet(15,1,[&](double A,double T)
    {
        const double Lobe=FMath::Abs(sin(5.*UE_DOUBLE_PI*A));
        return P+Pose.RotateVector(Step(A*Tau)*(R*FMath::Lerp(.58+.48*Lobe,.28,T))+Z(R*(.36-.08*Lobe)*(1.-T)));
    },[&](double,double T){return Tone(Petal,float(1.06-.4*T));});
    Face.Spun(P,Axle,5,{{-.04*R,.36*R,Tone(Eye,.7f)},{.14*R,0.,Eye}});
}

// A fish on its side. Its nose is at the origin of the bench and it points along +X, with
// its back towards +Y. One skin runs from inside the lips, over the gill cover and out to the
// fork of the tail, and the fins are let into that. On a slab only the flank that is up is
// finished, and on one that hangs it is Both. All of it takes the finish of the back, which on
// silk is its share of the wind.
static void Herring(const FBench& Face,double Long,const FPaint& Back,const FPaint& Belly,bool Both=false)
{
    // From the throat to the tail, in lengths of the fish: how far back a cut lies, half its depth, half
    // its breadth and its light. The gill cover ends between the two cuts that lie close together.
    static constexpr double Cuts[][4]={{-.045,0.,0.,.25},{-.012,.022,.015,.42},{0.,.034,.022,1.1},{-.018,.05,.034,.82},{-.06,.078,.056,1.},{-.115,.112,.082,1.},
        {-.175,.142,.104,1.03},{-.215,.158,.118,1.12},{-.223,.15,.106,.56},{-.3,.178,.127,.94},{-.42,.186,.13,1.},{-.54,.16,.108,1.},{-.65,.115,.074,1.},
        {-.74,.074,.044,.96},{-.8,.056,.028,.86},{-.85,.075,.014,.8},{-.92,.14,.007,.9},{-1.,.2,0.,1.06}};
    constexpr int Rows=UE_ARRAY_COUNT(Cuts)-1,Cols=16,Root=15;     // the tail begins at the Root
    // A runs round the body from the back (0) by the belly (.5), and T from the throat (0) to the tail (1).
    auto Skin=[&](double A,double T)
    {
        const int J=FMath::Clamp(int(T*Rows),0,Rows-1);
        auto Read=[&](int K){return FMath::Lerp(Cuts[J][K],Cuts[J+1][K],T*Rows-J);};
        const double X=Read(0),Side=cos(A*Tau),Fork=.11*(1.-FMath::Pow(FMath::Abs(Side),1.5))*FMath::SmoothStep(.84,1.,-X);
        // It is fuller in the belly than along the back.
        const double Full=Side<0.?1.+.09*sin(UE_DOUBLE_PI*FMath::Clamp(-(X+.1)/.55,0.,1.)):1.;
        return V(X+Fork,Side*Full*Read(1),-sin(A*Tau)*Read(2))*Long;
    };
    // Every second ray of a fin is a dark web, which stops a little short of the hem.
    auto Web=[](double A,int Rays){return FMath::RoundToInt32(A*Rays)%2!=0;};
    Face.Sheet(Cols,Rows,Skin,[&](double A,double T)
    {
        // Pale below, but not on the tail.
        const int Row=FMath::RoundToInt32(T*Rows);
        const double Low=Row<Root?FMath::Clamp(.5-.75*cos(A*Tau),0.,1.):0.,Ray=Row>=Root && Web(A,Cols)?.8:1.;
        return Tone(Blend(Back,Belly,float(Low)),float(Cuts[Row][3]*Ray));
    });

    // The fin on its back stands highest near the front and trails away. The one under the tail
    // is short. Both are swept back, and droop a little towards the slab.
    auto Fin=[&](int Rays,double Edge,double From,double To,double Tall,double Sweep)
    {
        Face.Sheet(Rays,2,[&](double A,double T)
        {
            const double Way=FMath::Clamp(Edge>0.?1.-A:A,0.,1.),Rise=Tall*FMath::Pow(sin(UE_DOUBLE_PI*(.06+.9*FMath::Pow(Way,.55))),.8)*(Web(A,Rays)?.9:1.);
            return Skin(Edge>0.?0.:.5,FMath::Lerp(From,To,Way)/Rows)+V(-Sweep*T*(.4+.6*Way),Edge*(Rise*T-.012),-.022*T*T)*Long;
        },[&](double A,double T){return Tone(Back,float((Web(A,Rays)?.8:1.06)*(.7+.36*T)));});
    };
    Fin(8,1.,8.9,11.7,.078,.075);
    Fin(4,-1.,11.6,12.9,.05,.05);

    const FPaint White(Dye(0xfff0d0,Back.Color.A),Back.Rough,Back.Metal),Ink(Dye(0x2a2238,0.f),Back.Rough,Back.Metal);
    for(double Flank:{1.,-1.})
    {
        if(Flank<0. && !Both)break;
        // A place on this flank, so far down from the back to the belly.
        auto On=[&](double Down,double Row){return Skin(Flank>0.?1.-Down:Down,Row/Rows);};
        // The breast fin fans out from behind the gill and stands off the body. The one on the
        // belly is a narrow blade.
        const V Seat=On(.3,8.3),Hip=On(.44,9.6);
        Face.Sheet(6,3,[&](double A,double T)
        {
            const double Side=Flank*(2.*A-1.),Reach=.17*T*(1.-.18*Side*Side)*(Web(A,6)?.93:1.),Far=FMath::Max(0.,T);
            return Seat+V(-Reach,Side*(.012+.05*FMath::Pow(Far,.8))-.035*T,Flank*(.072*FMath::Pow(Far,.6)-.004))*Long;
        },[&](double A,double T){return Tone(Back,float((Web(A,6)?.8:1.06)*(.72+.38*T)));});
        Face.Sheet(2,3,[&](double A,double T)
        {
            const double Side=Flank*(2.*A-1.);
            return Hip+V(-.095*T,Side*(.008+.02*sin(UE_DOUBLE_PI*(.12+.8*T)))-.045*T,Flank*.012*T)*Long;
        },[&](double A,double T){return Tone(Back,float((A>.4 && A<.6?1.08:.86)*(.74+.3*T)));});
        Face.Spun(On(.2,4.45),V(.4,.2,Flank).GetSafeNormal(),10,{{-.012*Long,.031*Long,Tone(Back,.5f)},{.004*Long,.029*Long,Tone(White,.72f)},{.01*Long,.02*Long,White},
            {.01*Long,.02*Long,Ink},{.017*Long,0.,Ink}});
    }
}

// The panels of one shop. The first index of a pair is 0 on the square and 1
// behind, the second is 0 at -Y and 1 at +Y.
struct FCarcass
{
    int Ground=INDEX_NONE,Ridge=INDEX_NONE,Crown=INDEX_NONE,Awning=INDEX_NONE,Stand=INDEX_NONE,Crate=INDEX_NONE;
    int Bay[2][2]{},Head[2]{},Gable[2]{},Loft[2]{},Roof[2][2]{};
};

// One side of the roof seen from the ridge, +X down to the eave. It comes apart
// at the middle, so work laid across Y=0 is cut in two.
struct FSlope
{
    FBench Half[2];
    const FBench& Over(double Y) const {return Half[Y<-.5?0:1];}
    template<class FCut>
    void Split(double Y0,double Y1,FCut Cut) const
    {
        if(Y0<-.01)Cut(Half[0],Y0,FMath::Min(Y1,0.));
        if(Y1>.01)Cut(Half[1],FMath::Max(Y0,0.),Y1);
    }
};

// Hands out the right bench for a panel. The meshes behind them are on the heap,
// so a bench stays good while more panels are added.
struct FShop
{
    FNightBuild& Kit;
    const FHall& H;
    const FLook& L;
    const FCarcass& F;
    FBench Wood(int Id) const {return {Kit.Art(Id),Kit.Origin,Kit.Heading};}
    FBench Silk(int Id) const {return {Kit.Ribbon(Id),Kit.Origin,Kit.Heading};}
    // At the back the bench is turned round, which swaps its left and right.
    FSlope Slope(int Rear) const
    {
        const double A=Rear*UE_DOUBLE_PI;
        return {{Wood(F.Roof[Rear][Rear]).Facing(A),Wood(F.Roof[Rear][1-Rear]).Facing(A)}};
    }
    FSlope Drape(int Rear) const
    {
        const double A=Rear*UE_DOUBLE_PI;
        return {{Silk(F.Roof[Rear][Rear]).Facing(A),Silk(F.Roof[Rear][1-Rear]).Facing(A)}};
    }
};

// Roofing. All of it is laid on one slope, ridge at X=0, within a few
// centimetres of FHall::Skin.

// A cover from ridge to eave. Wide and low it is the half-round of a barrel
// tile, narrow it is a seam, a lashing or a glazing bar.
static void Rib(const FSlope& Roof,const FHall& H,double Y,double Half,double Rise,int Rows,const FPaint& Paint)
{
    const FBench& Slope=Roof.Over(Y);
    static constexpr double Side[]={-1.,-.58,.58,1.},Lift[]={0.,1.,1.,0.},Lean[]={-.87,-.34,.34,.87};
    const V Up=V(H.Fall,0,1).GetSafeNormal();
    const double Run=(H.Reach+12.)/Rows;
    for(int Row=0;Row<Rows;++Row)
    {
        const int K=Slope.Mark();
        V Mouth[4];
        for(int J=0;J<4;++J)
        {
            for(int Far:{0,1})
            {
                const double X=Run*(Row+1-Far),Size=Far?.84:1.;
                const V P(X,Y+Side[J]*Half*Size,H.Skin(X)-1.5+Lift[J]*Rise*Size);
                if(!Far)Mouth[J]=P;
                Slope.Vertex(P,V(0,Lean[J],0)+Up*FMath::Sqrt(1.-Lean[J]*Lean[J]),Tone(Paint,Far?.7f:1.1f));
            }
            if(J)
            {
                const int A=K+2*J-2;
                Slope.M.Tri(A,A+3,A+2);
                Slope.M.Tri(A,A+1,A+3);
            }
        }
        Slope.Quad(Mouth[0],Mouth[3],Mouth[2],Mouth[1],Tone(Paint,.55f));
    }
}

// Lapped courses. Each tile is shaded by the lap above it and lifts at the
// lip. Glaze picks a colour from the row, the lane and the tile's position.
template<class FGlaze>
static void Courses(const FSlope& Roof,const FHall& H,int Rows,int Lanes,double Stagger,double Ragged,
                    FRandomStream& Kiln,FGlaze Glaze)
{
    const double Run=(H.Reach+9.)/Rows;
    for(int Row=0;Row<Rows;++Row)
    {
        const double Shift=Row%2?Stagger:0.;
        const int Count=Shift>0.?Lanes+1:Lanes;
        for(int J=0;J<Count;++J)
        {
            const double Y0=H.End*(2.*FMath::Max(0.,J-Shift)/Lanes-1.);
            const double Y1=H.End*(2.*FMath::Min(double(Lanes),J+1.-Shift)/Lanes-1.);
            const double X0=FMath::Max(0.,Run*Row-Ragged-3.);
            const double X1=Run*(Row+1)+Ragged*Kiln.FRandRange(-1.f,1.f);
            const double Hi=H.Skin(X0)-1.5,Lo=H.Skin(X1)+3.;
            const FPaint Paint=Tone(Glaze(Row,J,Run*(Row+.5),.5*(Y0+Y1)),Kiln.FRandRange(.94f,1.06f));
            Roof.Split(Y0,Y1,[&](const FBench& Slope,double Left,double Right)
            {
                Slope.Quad(V(X1,Left,Lo),V(X1,Right,Lo),V(X0,Right,Hi),V(X0,Left,Hi),Tone(Paint,1.06f),Tone(Paint,.66f));
                Slope.Quad(V(X1,Left,Lo-5.5),V(X1,Right,Lo-5.5),V(X1,Right,Lo),V(X1,Left,Lo),Tone(Paint,.52f));
            });
        }
    }
}

// Scale tiles, round or cut to a point. Faces lean apart a little so that a
// low sun picks each one out. The last row gets an edge to be seen from below.
// Shoulders reach just past .5, where the next row starts, or the slab shows through.
template<class FGlaze>
static void Scales(const FSlope& Roof,const FHall& H,int Rows,int Lanes,bool Pointed,FRandomStream& Kiln,FGlaze Glaze)
{
    // Once round from the head, in shares of the run and the width. A round lip is half a circle.
    static constexpr double Arch[][2]={{-.5,.5},{-.5,-.5},{.53,-.5},{.815,-.433},{1.024,-.25},{1.1,0.},{1.024,.25},{.815,.433},{.53,.5}};
    static constexpr double Lozenge[][2]={{-.5,.5},{-.5,-.5},{.53,-.5},{1.1,0.},{.53,.5}};
    const double (*Cut)[2]=Pointed?Lozenge:Arch;
    const int Sides=Pointed?UE_ARRAY_COUNT(Lozenge):UE_ARRAY_COUNT(Arch),Tip=Sides/2+1;
    const double Run=(H.Reach+11.)/(Rows+.1),Wide=2.*H.End/Lanes;
    const V Up=V(H.Fall,0,1).GetSafeNormal();
    for(int Row=0;Row<Rows;++Row)
    for(int J=0;J<Lanes+Row%2;++J)
    {
        const double Y=(J+(Row%2?0.:.5))*Wide-H.End;
        const FPaint Paint=Tone(Glaze(Row,J,Run*(Row+.5),Y),Kiln.FRandRange(.94f,1.06f));
        // The middle of the roof and both verges only ever run down the spine of a tile. So
        // each half of it lies wholly on this part or off it.
        for(int Part:{0,1})
        {
            const double Mid=Part?.5*H.End:-.5*H.End;
            const bool Left=FMath::Abs(Y-.25*Wide-Mid)<.5*H.End,Right=FMath::Abs(Y+.25*Wide-Mid)<.5*H.End;
            if(!Left && !Right)continue;
            const FBench& Slope=Roof.Half[Part];
            const int K=Slope.Mark();
            V Edge[UE_ARRAY_COUNT(Arch)];
            for(int I=0;I<Sides;++I)
            {
                // Of a missing half only the head and the shoulder are kept, drawn in to the spine.
                const double U=Cut[I][0],Far=Cut[I][1],T=(U+.5)/1.6,X=FMath::Max(0.,Run*(Row+U));
                const bool Gone=Far<0.?!Left:Far>0. && !Right;
                if(Gone && I>2 && I<Sides-1)continue;
                const double W=Gone?0.:Far;
                Edge[I]=V(X,Y+W*Wide,H.Skin(X)+5.5*T-2.);
                Slope.Vertex(Edge[I],(Up+V(0,.34*W,0)).GetSafeNormal(),Tone(Paint,float(.56+.58*T)));
            }
            // The fan starts from the corner of the head that is not on the spine. From one that
            // is, the rest of the spine would be folded into faces without an area.
            const int Count=Slope.Mark()-K,Root=Right?0:1;
            for(int I=1;I+1<Count;++I)Slope.M.Tri(K+Root,K+(Root+I+1)%Count,K+(Root+I)%Count);
            if(Row<Rows-1)continue;
            // The edge runs from shoulder to shoulder, or stops at the tip of half a tile. Light
            // rolls round a circle, and a point is two flat cuts.
            const int From=Left?2:Tip,To=Right?Sides-1:Tip;
            auto Lip=[&](double A)
            {
                const double Along=FMath::Lerp(double(From),double(To),A);
                const int I=FMath::Min(To-1,int(Along));
                return FMath::Lerp(Edge[I],Edge[I+1],Along-I);
            };
            auto Under=[&](double A){return Lip(A)-Z(8);};
            const FPaint Shade=Tone(Paint,.5f);
            if(Pointed)Slope.Strip(To-From,Under,Lip,Shade,Shade);
            else Slope.Band(To-From,Under,Lip,Shade,Shade);
        }
    }
}

// Marquetry laid flush on the roof. The convex outline is drawn in plan and
// trimmed to each quarter it reaches into, so a picture breaks where the roof does.
// A corner on a cut belongs to both sides and is kept once on either. So whatever comes to
// a point in the middle of the roof is one clean fan from there in every quarter.
static void Inlay(const FShop& Shop,std::initializer_list<FVector2D> Plan,double Rise,const FPaint& Paint)
{
    const FHall& H=Shop.H;
    TArray<FVector2D,TInlineAllocator<10>> Outline(Plan);
    // A corner that misses a cut by millimetres is laid on it, or it would leave a splinter
    // in the next quarter.
    for(FVector2D& Corner:Outline)for(int Axis:{0,1})if(FMath::Abs(Corner[Axis])<.5)Corner[Axis]=0.;
    const bool Flip=((Outline[1]-Outline[0])^(Outline[2]-Outline[0]))<0.;
    for(int Rear:{0,1})for(int Far:{0,1})
    {
        const double Sign[]={Rear?-1.:1.,Far?1.:-1.};
        TArray<FVector2D,TInlineAllocator<10>> Cut(Outline),Next;
        for(int Axis:{0,1})
        {
            Next.Reset();
            for(int I=0;I<Cut.Num();++I)
            {
                // Only an edge that passes right through the cut gets a new corner there.
                const FVector2D Last=Cut[(I+Cut.Num()-1)%Cut.Num()],P=Cut[I];
                const double A=Last[Axis]*Sign[Axis],B=P[Axis]*Sign[Axis];
                if(A*B<0.)Next.Add(FMath::Lerp(Last,P,A/(A-B)));
                if(B>=0.)Next.Add(P);
            }
            Cut=Next;
        }
        if(Cut.Num()<3)continue;
        const FBench Wood=Shop.Wood(Shop.F.Roof[Rear][Far]);
        const V Up=V(Sign[0]*H.Fall,0,1).GetSafeNormal();
        const int K=Wood.Mark();
        for(int I=0;I<Cut.Num();++I)
        {
            Wood.Vertex(V(Cut[I].X,Cut[I].Y,H.Skin(Cut[I].X)+Rise),Up,Paint);
            if(I>1)Wood.M.Tri(K,Flip?K+I-1:K+I,Flip?K+I:K+I-1);
        }
    }
}

// A compass rose for the gliders overhead. It is true, world +X is the HUD's north.
static void Rose(const FShop& Shop)
{
    const FHall& H=Shop.H;
    const V North=Shop.Kit.Heading.UnrotateVector(V::ForwardVector);
    const double Zero=atan2(North.Y,North.X),R=.9*FMath::Min(H.Reach,H.End);
    auto On=[&](double Turns,double Radius)
    {
        const double A=Zero+Turns*Tau;
        return FVector2D(cos(A)*Radius,sin(A)*Radius);
    };
    for(int J=0;J<32;++J)
    {
        const double A=J/32.,B=(J+1)/32.;
        Inlay(Shop,{On(A,.68*R),On(A,.74*R),On(B,.74*R),On(B,.68*R)},5.,Honey);
    }
    for(int Minor:{1,0})for(int J=0;J<4;++J)
    {
        const bool Lead=J==0 && !Minor;
        const double A=J*.25+Minor*.125,Rise=Minor?5.8:6.8,Turn=Minor?.0625:.125;
        const double Tip=R*(Minor?.6:Lead?1.:.86),Waist=R*(Minor?.15:.2);
        const FPaint Bright=Lead?Shop.L.Trim:Pale;
        Inlay(Shop,{FVector2D::ZeroVector,On(A,Tip),On(A+Turn,Waist)},Rise,Bright);
        Inlay(Shop,{FVector2D::ZeroVector,On(A-Turn,Waist),On(A,Tip)},Rise,Tone(Bright,.6f));
    }
}

// The Lantern Ship, as local pilots draw it. Hull along the eave, a masthead star at the ridge.
static void Stars(const FShop& Shop)
{
    static constexpr double Chart[][3]={{.8,-.66,15},{.9,-.22,11},{.88,.26,11},{.72,.7,16},{.46,-.44,12},{.15,.05,20},{.44,.46,12}};
    static constexpr int Lines[][2]={{0,1},{1,2},{2,3},{0,4},{4,5},{5,6},{6,3}};
    const FPaint Gold(0xffdf96,.34f,.3f,.8f),Thread(0xb9a5e8,.6f);
    for(double Side:{1.,-1.})
    {
        auto Spot=[&](int I){return FVector2D(Chart[I][0]*Shop.H.Reach,Chart[I][1]*Shop.H.End)*Side;};
        for(const auto& Line:Lines)
        {
            const FVector2D A=Spot(Line[0]),B=Spot(Line[1]),Across=(B-A).GetRotated(90.).GetSafeNormal()*1.4;
            Inlay(Shop,{A-Across,B-Across,B+Across,A+Across},5.,Thread);
        }
        for(int I=0;I<UE_ARRAY_COUNT(Chart);++I)
        {
            const FVector2D C0=Spot(I),X(Chart[I][2],0.),Y(0.,Chart[I][2]);
            Inlay(Shop,{C0+X,C0+Y*.27,C0-X,C0-Y*.27},5.8,Gold);
            Inlay(Shop,{C0+X*.27,C0+Y,C0-X*.27,C0-Y},5.8,Gold);
        }
    }
}

static constexpr uint32 Vats[]={0xf0567f,0x2a72cf,0xf6a02f,0x18a999,0x8f55cf,0xe8493f};

// Snow held between the standing seams, where every lane has let go at its own
// height. On the great hall only the verges keep theirs, so the rose stays clear.
static void Snow(const FSlope& Slope,const FHall& H,FRandomStream& Kiln)
{
    const FPaint Drift(0xe6eefb,.88f),Crust=Tone(Drift,.7f);
    const double Lane=H.End/7.,Lip=H.Reach+9.,Clear=H.Hero()?.9*FMath::Min(H.Reach,H.End):0.;
    for(int J=0;J<14;++J)
    {
        const double Y0=Lane*(J-7),Y1=Y0+Lane,Slip=Kiln.FRand();
        if(FMath::Min(FMath::Abs(Y0),FMath::Abs(Y1))<Clear)continue;
        const double Brink=H.Reach*(.5+.13*sin(.9*J+2.1*H.Unit)+.16*Slip),Swell=Brink+26.;
        // One soft pillow to a lane. It rolls over the eave, lies full between the seams
        // and thins out to nothing where it slid from.
        const V Fall[]={V(Lip-1.,0,-7.),V(Lip+2.,0,-.5),V(Lip-1.,0,7.),V(Lip-14.,0,9.2),V(.5*(Lip+Swell),0,8.4),V(Swell,0,6.6),V(Brink,0,-1.)};
        Slope.Over(.5*(Y0+Y1)).Sheet(4,8,[&](double U,double T)
        {
            const V Edge=Spline(Fall,7,T);
            const double Full=1.-FMath::Pow(2.*U-1.,6.);
            return V(Edge.X,FMath::Lerp(Y0,Y1,U),H.Skin(Edge.X)+(Edge.Z>0.?Edge.Z*Full:Edge.Z));
        },[&](double U,double T){return Blend(Drift,Crust,float(.8*FMath::Max(FMath::Pow(2.*U-1.,6.),4.*FMath::Square(T-.45))));});
    }
}

// Every guild has one way of roofing and each of its houses a pattern of its own.
// These are read from a glider long before a sign or a window is.
static void RoofSkin(const FShop& Shop,FRandomStream& Kiln)
{
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const FPaint Cream(0xffefd2,.56f);
    for(int Rear:{0,1})
    {
        const FSlope Slope=Shop.Slope(Rear);
        switch(H.District)
        {
        case Lanternwrights:
        {
            // Barrel tile. A gilt disc closes every cover along the eave. The great
            // hall is one colour. The others are banded, bordered and pinstriped.
            constexpr int Lanes=14;
            const FPaint Second=Blend(L.Tile,L.Trim,.8f);
            Courses(Slope,H,5,Lanes,0.,0.,Kiln,[&](int,int,double,double){return Tone(L.Tile,.78f);});
            for(int J=1;J<Lanes;++J)
            {
                const double Y=H.End*(2.*J/Lanes-1.);
                const int Out=FMath::Abs(J-Lanes/2);
                const bool Lined=H.Unit==1?Out==3 || Out==4:H.Unit==2?Out>4:H.Unit==3 && Out%2==1;
                Rib(Slope,H,Y,18.5,9.,5,Lined?Second:L.Tile);
                Slope.Over(Y).Spun(V(H.Reach+12.7,Y,H.Skin(H.Reach+12.)+2.5),V::ForwardVector,10,{{0.,10.5,Tone(Honey,.84f)},{2.4,0.,Honey}});
            }
            break;
        }
        case Pilots:
            // Painted sheet with standing seams, quiet enough to carry the rose.
            Courses(Slope,H,3,7,.5,0.,Kiln,[&](int,int,double,double){return L.Tile;});
            for(int J=1;J<14;++J)Rib(Slope,H,H.End*(J/7.-1.),2.8,5.5,1,Tone(L.Tile,1.22f));
            Snow(Slope,H,Kiln);
            break;
        case KoiKeepers:
            // The great hall wears the markings of the oldest fish in the pond. One
            // of its neighbours is jade over a cream belly, the other blue over red.
            Scales(Slope,H,7,17,false,Kiln,[&](int Row,int J,double X,double Y)->FPaint
            {
                if(!H.Hero())
                {
                    const FPaint Belly=H.Unit==2?Blend(FPaint(0xdf4f2c,.5f),FPaint(0xf6a04c),.3f*((J+Row)%3)):Cream;
                    const FPaint Back=(J*5+Row*3)%11==0?Blend(L.Tile,Cream,.4f):L.Tile;
                    return Blend(Back,Belly,Row<4?0.f:.3f*(Row-3));
                }
                if(cos(.031*Y+2.)*cos(.027*X+.3)>.84)return FPaint(0x2c3560,.5f);
                if(sin(.0105*Y+1.1)+.8*cos(.0131*X-.0062*Y+.4)>.38)return Blend(FPaint(0xdf4229,.5f),FPaint(0xf6923f),.09f*Row);
                return Cream;
            });
            break;
        case Cooks:
            // Market canvas over battens, laced down at every seam. No two cooks
            // bought the same bolt: awning stripe, sailcloth, gingham, bordered plum.
            Courses(Slope,H,3,9,0.,0.,Kiln,[&](int Row,int J,double,double)->FPaint
            {
                switch(H.Unit&3)
                {
                case 1:return J%3==1?Pale:L.Tile;
                case 2:return J%2==0 && Row%2==0?L.Tile:J%2==0 || Row%2==0?Blend(L.Tile,Pale,.55f):Pale;
                case 3:return J==4?Pale:J%8==0 || Row==2?L.Cloth:L.Tile;
                default:return J%2?Pale:J%4==0?L.Tile:L.Cloth;
                }
            });
            for(int J=1;J<9;++J)Rib(Slope,H,H.End*(2.*J/9.-1.),2.6,4.5,1,Brick);
            break;
        case Dyers:
            // Bleached shakes, with lengths of ombre laid out to dry.
            Courses(Slope,H,6,13,.5,6.5,Kiln,[&](int Row,int J,double,double)->FPaint
            {
                return (J*7+Row*4)%9==0?Blend(L.Tile,L.Trim,.3f):Blend(L.Tile,Pale,.06f*Row);
            });
            for(int J:{-1,1})
            {
                // The second house ties its cloth in bands. The third runs one dye into the next.
                const double Y=J*.56*H.End,X=H.Reach+15.;
                const int Vat=2*H.Unit+(J>0)+3*Rear,Cuts=H.Unit==1?6:1;
                const FPaint Wet(Vats[Vat%6],.8f),Dry=H.Unit==2?FPaint(Vats[(Vat+2)%6],.8f):Blend(Wet,Pale,.8f);
                for(int I=0;I<Cuts;++I)
                {
                    const double A=FMath::Lerp(8.,X,I/double(Cuts)),B=FMath::Lerp(8.,X,(I+1.)/Cuts);
                    const FPaint Low=I%2?Pale:Wet,High=Cuts>1?Low:Dry;
                    Slope.Over(Y).Quad(V(B,Y-39,H.Skin(B)+7.5),V(B,Y+39,H.Skin(B)+7.5),V(A,Y+39,H.Skin(A)+7.5),V(A,Y-39,H.Skin(A)+7.5),Low,High);
                }
            }
            break;
        case Kitewrights:
            // Clinker strakes, as if a hull had been turned over to make the hall.
            Courses(Slope,H,7,3,.4,0.,Kiln,[&](int Row,int,double,double)->FPaint
            {
                switch(H.Unit&3)
                {
                case 1:return Row<2?Pale:Row==2?L.Cloth:L.Tile;
                case 2:return Row%2?L.Tile:Blend(L.Tile,Pale,.8f);
                default:return Row==6?L.Cloth:Row%3==2?Pale:L.Tile;
                }
            });
            break;
        case Glassblowers:
            if(H.Hero())
            {
                // Cast glass in leaded bars, banded like a wave on the turn.
                static constexpr uint32 Melt[]={0x2fd6cf,0x54b4f2,0x8d86f0,0x9ff2dc};
                Courses(Slope,H,5,10,0.,0.,Kiln,[&](int Row,int J,double,double)
                {
                    return FPaint(Melt[int(Row+2.6+1.5*sin(1.26*J))&3],.2f,.16f,Row%2?.44f:.32f);
                });
                for(int J=0;J<=10;++J)Rib(Slope,H,(H.End-4.)*(J/5.-1.),3.6,7.,1,L.Timber);
                break;
            }
            // Salt glaze, flecked on one house and veined in chevrons on the other.
            Scales(Slope,H,6,14,true,Kiln,[&](int Row,int J,double,double)->FPaint
            {
                const bool Vein=H.Unit==2?(Row+FMath::Abs(J-7))%4==0:(J*3+Row*2)%7==0;
                return Vein?FPaint(0x86ecdc,.3f,.14f,.1f):Blend(L.Tile,Pale,.08f+.06f*Row);
            });
            break;
        default:
            Scales(Slope,H,6,14,true,Kiln,[&](int Row,int,double,double)
            {
                return Blend(L.Tile,FPaint(0x2b2a66),.5f-.1f*Row);
            });
        }
    }
    if(H.District==Pilots && H.Hero())Rose(Shop);
    if(H.District==Moonwatchers)Stars(Shop);
}

// A paper lantern on a cord from P. Every eave has some, so it stays far below the cost
// of FPort::Wick.
static void Paper(const FBench& Silk,V P,double R,uint32 Hue,double Tall,float Glow)
{
    const FPaint Frame(0x4a2a38,0.f),Tassel(0xffc766,0.f,0.f,.5f);
    const FPaint Rim(Dye(Hue,Glow)),Heart(FMath::Lerp(Rim.Color,Dye(0xffc24e,1.4f*Glow),.6f));
    const double Half=R*Tall;
    const V O=P-Z(1.24*Half+.4*R);
    Silk.Rod(O+Z(1.2*Half),P,.9,Frame,3);
    // One skin of paper between two hoops. The candle stands low, so the colour cools
    // towards the top. It hangs above heads, so it gets by with fewer sides than a thing on a shelf.
    Silk.Spun(O,Corners(.65*R),{{-1.16*Half,0.,Heart},{-1.16*Half,.42*R,Heart},{-1.16*Half,.42*R,Frame},{-.98*Half,.56*R,Frame},
        {-.98*Half,.56*R,Blend(Rim,Heart,.4f)},{-.7*Half,.81*R,Blend(Rim,Heart,.8f)},{-.26*Half,.985*R,Heart},
        {.26*Half,.985*R,Blend(Rim,Heart,.8f)},{.7*Half,.81*R,Blend(Rim,Heart,.3f)},{.98*Half,.56*R,Rim},
        {.98*Half,.56*R,Frame},{1.18*Half,.42*R,Frame},{1.24*Half,0.,Frame}});
    Silk.Spun(O,5,{{-1.75*Half,.17*R,Tassel},{-1.36*Half,.13*R,Tassel},{-1.16*Half,.05*R,Tassel}});
}

// Half of a diamond kite, in one sheet from the keel out to the tip of the spar. The paper
// is slack in between, and a shade darker where it folds along the keel.
static void KiteHalf(const FBench& Face,V Foot,V Head,V Keel,V Spar,double Slack,const FPaint& Leaf0,int Cuts)
{
    const bool Left=Spar.Y<Keel.Y;
    auto Edge=[&](const V& Bow,double T){return T<.5?FMath::Lerp(Foot,Bow,2.*T):FMath::Lerp(Bow,Head,2.*T-1.);};
    Face.Sheet(Cuts,2*Cuts,[&](double U,double T)
    {
        const double Out=Left?1.-U:U;
        return FMath::Lerp(Edge(Keel,T),Edge(Spar,T),Out)-V(Slack*sin(UE_DOUBLE_PI*Out)*sin(UE_DOUBLE_PI*T),0,0);
    },[&](double U,double){return Tone(Leaf0,float(.8+.28*(Left?1.-U:U)));});
}

// A sparrow kite on a bowed spar, trailing paper. Head is where the wing starts.
static void Kite(const FBench& Silk,V Head,double R,const FPaint& Wing)
{
    const V Foot=Head-Z(2.3*R),Keel=Head+V(.3*R,0,-.8*R);
    for(double E:{-1.,1.})KiteHalf(Silk,Foot,Head,Keel,Head+V(-.1*R,1.15*E*R,-.7*R),.14*R,E<0.?Wing:Pale,R>30.?3:2);
    // The tail is one strip of three papers, and turns a little as it falls.
    for(int J=0;J<3;++J)Silk.Sheet(1,2,[&](double U,double T)
    {
        const double Fall=(J+1.-T)/3.,Twist=.9*sin(5.2*Fall);
        return Foot+V(sin(Twist),cos(Twist),0)*((U-.5)*(.3-.08*Fall)*R)+V(.12*R*sin(4.*Fall),.18*R*(1.-cos(3.*UE_DOUBLE_PI*Fall)),-1.86*R*Fall);
    },[&](double,double T){return Tone(J%2?Pale:Wing,float(.86+.2*T));});
}

// Whatever each guild would hang from a hook. It swings from P. Under a ceiling
// it hangs still and is cut on the timber bench, which saves the room a draw.
static void Hang(const FBench& Silk,const FHall& H,V P,double R,int K,bool Still=false)
{
    static constexpr uint32 Papers[][2]={{0xff5a36,0xffa53c},{0xffc25c,0xff6250},{0xff6c4c,0x86dcc0},{0xff4a2e,0xffb33c},
                                        {0,0},{0,0},{0,0},{0xae92ff,0xffd47c}};
    const FPaint Line(0x3a2534,0.f);
    const int From=Silk.Mark();
    switch(H.District)
    {
    case Dyers:
    {
        // A skein, wrung and knotted, with the colour still running down it. The hanks wind
        // round each other from one end to the other.
        const FPaint Yarn(Vats[K%6],0.f),Dry=Blend(Yarn,Pale,.55f);
        Silk.Rod(P-Z(R),P,1.1,Line,3);
        Silk.Spun(P,V::UpVector,8,{{-3.26*R,0.,Tone(Yarn,.8f)},{-3.17*R,.36*R,Tone(Yarn,.8f)},{-2.9*R,.6*R,Yarn},{-2.2*R,.48*R,Yarn},
            {-1.7*R,.31*R,Blend(Yarn,Pale,.2f)},{-1.7*R,.36*R,Line},{-1.52*R,.36*R,Line},{-1.52*R,.32*R,Dry},
            {-1.36*R,.5*R,Dry},{-1.08*R,.31*R,Dry},{-.98*R,0.,Dry}},.2,.9/R,.68f);
        break;
    }
    case Kitewrights:
        Silk.Rod(P-Z(.5*R),P,.9,Line,3);
        Kite(Silk,P-Z(.5*R),R,FPaint(K%2?0xe93845:0x2f7ea5,0.f));
        break;
    case Glassblowers:
    {
        // A fishing float in its rope collar, sealed on top where it left the pipe. The glass
        // is thick at either end, and darker for it.
        static constexpr uint32 Melt[]={0x5fe9dc,0x6fb4ff,0xb694ff};
        const V O=P-Z(1.9*R);
        const FPaint Blown(Melt[K%3],0.f,0.f,.95f),Deep=Tone(Blown,.5f),Cord=Tone(Pale,.62f);
        Silk.Rod(O+Z(R),P,1.1,Line,3);
        Silk.Spun(O,Corners(.65*R),{{-R,0.,Deep},{-.85*R,.53*R,Tone(Blown,.78f)},{-.46*R,.89*R,Blown},{-.1*R,.995*R,Blown},
            {-.1*R,.995*R,Cord},{0.,1.1*R,Pale},{.1*R,.995*R,Cord},{.1*R,.995*R,Blown},{.5*R,.866*R,Blown},
            {.86*R,.51*R,Tone(Blown,1.15f)},{.98*R,.2*R,Blown},{.98*R,.2*R,Deep},{1.08*R,0.,Deep}});
        break;
    }
    default:
        Paper(Silk,P,R,Papers[H.District%8][K%2],H.District==Pilots?1.25:K%3==1?1.32:1.04,.42f);
    }
    // On timber the same channel is roughness.
    if(Still)Silk.Stir(From,[](V){return .6;});
    else Silk.Stir(From,[&](V Q){return .004*FMath::Max(0.,P.Z-Q.Z);});
}

// How far a verge board hangs below the slab, from ridge (0) to eave (1). Read
// from the side, this outline is what tells one district's gables from another's.
static double VergeDrop(int District,double T)
{
    switch(District)
    {
    case Lanternwrights:return 6.+40.*pow(1.-T,3.)+16.*pow(T,5.);
    case Pilots:return 5.;
    case KoiKeepers:return 6.+17.*FMath::Abs(sin(4.*UE_DOUBLE_PI*T));
    case Cooks:return 8.+9.*FMath::Abs(1.-FMath::Fmod(12.*T,2.));
    case Dyers:return 3.;
    case Kitewrights:return 5.+30.*T*T;
    case Glassblowers:return 6.+15.*FMath::Abs(cos(3.*UE_DOUBLE_PI*T));
    default:return 5.+36.*sin(UE_DOUBLE_PI*T);
    }
}

// Height of the ridge over the slab, from the mast (0) to its tip (1). It stays
// below the knee except for the last forearm at each end.
static double RidgeLift(int District,double T)
{
    switch(District)
    {
    case Lanternwrights:return 15.+34.*pow(T,7.);
    case KoiKeepers:return 9.;
    case Kitewrights:return 15.+62.*pow(FMath::Max(0.,(T-.7)/.3),1.8);
    case Moonwatchers:return 13.+22.*pow(T,4.);
    default:return 11.;
    }
}

static void RoofEdges(const FShop& Shop)
{
    constexpr double Slab=39.;
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const FPaint Soffit=Tone(Blend(L.Timber,FPaint(0xb4704f),.55f),.8f);
    const double Lip=H.Reach+4.,Wall=H.Depth-4.,Foot=H.Skin(Lip),Out=H.Reach-14.,Mid=.5*(Out+12.);
    const FQuat Pitch(V::RightVector,H.Lean());
    for(int Rear:{0,1})
    {
        const FSlope Roof=Shop.Slope(Rear);
        for(int E:{-1,1})
        {
            const FBench& Slope=Roof.Over(E);
            const double In=E*(H.Width-2.),Y0=E<0?-H.End:0.,Y1=E<0?0.:H.End;
            // The underside is what a player on the street sees most of.
            Slope.Quad(V(Lip,Y0,Foot-31),V(Lip,Y1,Foot-31),V(Lip,Y1,Foot-1),V(Lip,Y0,Foot-1),L.Timber,L.Trim);
            Slope.Quad(V(Wall,Y0,H.Skin(Wall)-Slab),V(Wall,Y1,H.Skin(Wall)-Slab),V(Lip,Y1,Foot-31),V(Lip,Y0,Foot-31),
                       Tone(Soffit,.6f),Soffit);
            // Boarding above the loft and a sawn edge at the middle only show once
            // a ceiling or the next panel is gone. The rafters run up to the ridge.
            const double Near=FMath::Min(0.,In),Far=FMath::Max(0.,In);
            Slope.Quad(V(0,Near,H.Deck-Slab),V(0,Far,H.Deck-Slab),V(Wall,Far,H.Skin(Wall)-Slab),V(Wall,Near,H.Skin(Wall)-Slab),
                       Tone(Soffit,.5f),Tone(Soffit,.6f));
            Slope.Quad(V(Lip,0,Foot-31),V(0,0,H.Deck-Slab),V(0,0,H.Deck-3),V(Lip,0,Foot-3),Tone(Soffit,1.25f));
            for(int J=E<0?-5:0;J<=(E<0?-1:5);++J)
                Slope.Box(V(Mid,.183*J*H.End,H.Skin(Mid)-Slab-5.),V(.5*(Out-12.)*FMath::Sqrt(1.+H.Fall*H.Fall),4.5,6.5),L.Timber,2|16,Pitch);
            // Verge boards, their capping roll and the soffit behind. One is cut from the
            // ridge down and the other from the eave up, so that both of them look outwards.
            const double Face=E*(H.End+6.),Back=E*(H.End-3.),Run=H.Reach+15.;
            auto Cut=[&](double T){return E<0?T:1.-T;};
            auto High=[&](double T){const double X=Run*Cut(T);return V(X,Face,H.Skin(X)+8.);};
            auto Low=[&](double T){const double X=Run*Cut(T);return V(X,Face,H.Skin(X)-24.-VergeDrop(H.District,Cut(T)));};
            auto Heel=[&](double T){const double X=Run*Cut(T);return V(X,Back,H.Skin(X)-24.-VergeDrop(H.District,Cut(T)));};
            // Two guilds saw it straight and the cooks to points. The rest cut a curve.
            const int N=H.District==Pilots || H.District==Dyers?1:H.District==Cooks?12:24;
            Slope.Band(N,Low,High,Tone(L.Trim,.72f),L.Trim);
            if(N>12)Slope.Band(N,Heel,Low,L.Timber,L.Timber);
            else Slope.Strip(N,Heel,Low,L.Timber,L.Timber);
            Slope.Rod(V(0,E*(H.End+1.),H.Skin(0)+6.),V(Run,E*(H.End+1.),H.Skin(Run)+6.),8.5,L.Timber,8);
            Slope.Spun(V(Run,E*(H.End+1.),H.Skin(Run)+6.),V::ForwardVector,8,{{0.,8.6,Tone(Honey,.84f)},{2.2,0.,Honey}});
            Slope.Quad(V(Lip,In,Foot-Slab+8),V(Lip,Back,Foot-Slab+8),V(0,Back,H.Deck-Slab),V(0,In,H.Deck-Slab),Soffit,Tone(Soffit,.6f));
        }
    }
}

// How far the ridge runs on past the slab at either end.
static double Overhang(int District)
{
    return District==Kitewrights?46.:District==Dyers?36.:District==Lanternwrights?26.:15.;
}

// The ridge is a beam in its own right, gable to gable. It still spans when the
// roof on either side has gone, and falls only with everything below it.
static void RidgeBeam(const FShop& Shop)
{
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const FBench Wood=Shop.Wood(Shop.F.Ridge);
    Wood.Box(V(0,0,H.Deck-25.),V(10,H.End-4.,13.5),L.Timber,16);
    // Three guilds set something else where the gilt ball would go, see RidgeEnds().
    const bool Gilt=H.District!=Kitewrights && H.District!=Glassblowers && (H.District!=KoiKeepers || H.Hero());
    const double Far=H.End+Overhang(H.District);
    // Where the beam turns up, it does so in one sweep. The cuts crowd towards the ends,
    // since everything between is straight.
    const int N=H.District==Lanternwrights || H.District==Kitewrights || H.District==Moonwatchers?28:2;
    auto Out=[](double T){const double U=2.*T-1.;return U<0.?-FMath::Pow(-U,.35):FMath::Pow(U,.35);};
    auto Rise=[&](double T){return H.Deck+RidgeLift(H.District,FMath::Abs(Out(T)));};
    for(int S:{-1,1})
    {
        auto Foot=[&](double T){return V(S*13.,Far*Out(T),H.Deck-12.);};
        auto Crest=[&](double T){return V(S*7.5,Far*Out(T),Rise(T));};
        // Seen from behind, the beam runs the other way.
        if(S>0)Wood.Band(N,Foot,Crest,L.Timber,Tone(L.Timber,1.3f));
        else Wood.Band(N,Crest,Foot,Tone(L.Timber,1.3f),L.Timber);
        const double Tip=H.Deck+RidgeLift(H.District,1.);
        Wood.Quad(V(S*13.,S*Far,H.Deck-12),V(S*-13.,S*Far,H.Deck-12),V(S*-7.5,S*Far,Tip),V(S*7.5,S*Far,Tip),L.Trim);
        // Beaten round and drawn up to a point, like the bulbs it was copied from.
        if(Gilt)Wood.Spun(V(0,S*(Far-9.),Tip),10,{{-5.,5.4,Tone(Honey,.7f)},{2.8,9.6,Honey},{8.4,11.6,Honey},
            {14.,9.2,Honey},{18.6,4.4,Honey},{23.5,2.1,Honey},{31.,0.,Honey}});
    }
    Wood.Band(N,[&](double T){return V(7.5,Far*Out(T),Rise(T));},[&](double T){return V(-7.5,Far*Out(T),Rise(T));},Honey,Honey);
    // The strings of lights are carried by a mast through this collar.
    Wood.Spun(V(0,0,H.Deck),12,{{-4.,24.5,Tone(L.Timber,.8f)},{3.,22.6,L.Timber},{12.,16.4,L.Timber},{23.,13.4,Tone(L.Timber,1.2f)},
        {23.,15.2,Honey},{26.,16.4,Honey},{29.,15.2,Honey},{30.5,0.,Honey}});
}

// The loose edges. Everything along an eave moves, and hangs above a raised hand.
static void EaveTrim(const FShop& Shop)
{
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const double X=H.Reach+6.,Foot=H.Skin(X)-29.;
    const bool Plain=H.District==Lanternwrights || H.District==KoiKeepers;
    for(int Rear=0;Rear<2 && !Plain;++Rear)
    {
        const FSlope Beams=Shop.Slope(Rear),Loose=Shop.Drape(Rear);
        for(int Part:{0,1})
        {
            const FBench& Beam=Beams.Half[Part];
            const FBench& Trim=Loose.Half[Part];
            const double E=Part?1.:-1.;
            const int From=Trim.Mark();
            double Pin=Foot,Rate=.011;
            switch(H.District)
            {
            case Pilots:
            {
                // A brass gutter, emptied by a chain of cups at either end.
                const FPaint Brass(0xe9b45a,0.f,0.f,.12f);
                Beam.Rod(V(X+5,0,Foot+12),V(X+5,E*H.End,Foot+12),7.5,Honey,8);
                for(int J=0;J<6;++J)Trim.Spun(V(X+5,E*(H.End-34.),Foot-14.*J),Corners(5.3),{{-11.,1.4,Tone(Brass,.7f)},{-6.,4.3,Brass},{3.,5.3,Brass},
                    {3.,5.3,Tone(Brass,.6f)},{-1.,0.,Tone(Brass,.4f)}});
                Rate=.004;
                break;
            }
            case Cooks:
                for(int J=9*Part;J<9*Part+9;++J)
                {
                    const double A=H.End*(J/9.-1.),B=A+H.End/9.;
                    const FPaint Canvas=J/2%2?Pale:L.Cloth;
                    // Scalloped, and a little full, so each lobe stands off the one beside it.
                    auto Lobe=[&](double T)
                    {
                        const double Full=FMath::Max(0.,sin(UE_DOUBLE_PI*T));
                        return V(X+1.5*Full,FMath::Lerp(A,B,T),Foot-9.-17.*FMath::Pow(Full,.6));
                    };
                    Trim.Band(6,Lobe,[&](double T){return V(X,FMath::Lerp(A,B,T),Foot+3.);},Tone(Canvas,.82f),Canvas);
                }
                break;
            case Dyers:
            {
                // The end of the drying cloth, still heavy with colour. It leaves the roof flat
                // and gathers into a fold on either side as it falls.
                const double Y=E*.56*H.End,Lip=H.Reach+15.;
                const FPaint Wet(Vats[(2*H.Unit+Part+3*Rear)%6]);
                Pin=H.Skin(Lip)+7.5;
                Rate=.0065;
                Trim.Sheet(4,4,[&](double U,double T)
                {
                    const double Down=1.-T;
                    return V(Lip+9.*sin(2.2*Down)+4.5*Down*sin(Tau*U),Y+FMath::Lerp(-39.,39.,U)*(1.-.1*Down),Pin-78.*Down);
                },[&](double,double T){return Tone(Wet,float(.78+.22*T));});
                break;
            }
            case Kitewrights:
                for(int J=7*Part;J<7+8*Part;++J)
                {
                    // Cut from the same paper as the kites. The point curls out over the street.
                    const double Y=H.End*(J/7.-1.)*.93;
                    const FPaint& Leftover=J%3==1?Pale:J%3?L.Trim:L.Cloth;
                    Trim.Sheet(2,2,[&](double U,double T)
                    {
                        const double Side=2.*U-1.,Down=1.-T;
                        return V(X+4.5*Down*Down+7.*T*Down*(1.-Side*Side),Y+Side*FMath::Lerp(2.,17.,T),Foot+2.-33.*Down);
                    },[&](double,double T){return Tone(Leftover,float(.8+.24*T));});
                }
                break;
            default:
            {
                // Drawn glass drops, or the gold plumbs of an old star clock.
                const bool Blown=H.District==Glassblowers;
                const int Half=Blown?6:3;
                for(int J=Half*Part;J<Half+(Half+1)*Part;++J)
                {
                    const double Y=.93*H.End*(J/double(Half)-1.),Long=J%2?25.:17.;
                    const FPaint Drop=Blown?FPaint(J%3?0x7df3e4:0xb79cff,0.f,0.f,.9f):FPaint(0xffd27a,0.f,0.f,.55f);
                    Trim.Spun(V(X,Y,Foot),Corners(5.2),{{-Long,0.,Drop},{-.86*Long,3.8,Drop},{-.64*Long,5.2,Drop},{-.3*Long,2.8,Tone(Drop,.86f)},
                        {6.,.6,Tone(Drop,.7f)}});
                }
                Rate=.008;
            }
            }
            Trim.Stir(From,[&](V P){return Rate*FMath::Max(0.,Pin-P.Z);});
        }
    }
    // Brackets at the two corners that face the square carry the guild's own sign.
    for(int Far:{0,1})
    {
        const int Id=Shop.F.Roof[0][Far],E=Far?1:-1;
        const FBench Wood=Shop.Wood(Id);
        const V Hook(H.Reach+30.,E*(H.End+15.),H.Skin(H.Reach)-9.);
        Wood.Rod(V(H.Reach-26.,E*(H.End-20.),H.Skin(H.Reach)-31.),Hook,7.,L.Timber,8,.6);
        Wood.Globe(Hook,V(7.),Honey,10);
        Hang(Shop.Silk(Id),H,Hook-Z(5),22.,Far);
    }
}

// Wall panels, each darkening towards its upper edge. One row is plaster in the
// shade of an eave, many rows are clapboard.
static void Boards(const FBench& Face,double X,double Y0,double Y1,double Z0,double Z1,int Rows,const FPaint& Paint)
{
    for(int J=0;J<Rows;++J)
    {
        const double A=FMath::Lerp(Z0,Z1,J/double(Rows)),B=FMath::Lerp(Z0,Z1,(J+1.)/Rows);
        Face.Quad(V(X,Y0,A),V(X,Y1,A),V(X,Y1,B),V(X,Y0,B),Tone(Paint,1.03f),Tone(Paint,.8f));
    }
}

// A lath laid against a wall between two points. The back and ends are never seen.
static void Lath(const FBench& Face,V A,V B,double Half,double Thick,const FPaint& Paint)
{
    const V Wide=(V::ForwardVector^(B-A)).GetSafeNormal()*Half,Out(Thick,0,0);
    Face.Quad(A+Wide+Out,A-Wide+Out,B-Wide+Out,B+Wide+Out,Paint);
    Face.Quad(A+Wide,A+Wide+Out,B+Wide+Out,B+Wide,Tone(Paint,.8f));
    Face.Quad(A-Wide+Out,A-Wide,B-Wide,B-Wide+Out,Tone(Paint,.62f));
}

// Plaster, shaded by height above the floor so that stretches which meet read as
// one plane. The pilots' halls are clad in lapped boards instead.
static void Daub(const FBench& Face,const FHall& H,const FLook& L,double X,double Y0,double Y1,double Lo,double Hi)
{
    const bool Clad=H.District==Pilots;
    const double Lap=Clad?19.:Hi;
    auto Shade=[&](double Up,double K){return Tone(L.Plaster,float(K*FMath::Lerp(1.06,.78,Up/H.Top)));};
    double A=Lo;
    while(A<Hi-.5)
    {
        const double B=FMath::Min(Hi,Lap*(FMath::FloorToDouble(A/Lap+.01)+1.));
        Face.Quad(V(X,Y0,A),V(X,Y1,A),V(X,Y1,B),V(X,Y0,B),Shade(A,1.),Shade(B,Clad?.8:1.));
        A=B;
    }
}

// The foot of a wall. Every hall stands on the same slate plinth. Above it the
// dado is faced with whatever that workshop has most of, a tone off its ground.
static void Skirting(const FBench& Face,const FHall& H,const FLook& L,double X,double Y0,double Y1)
{
    constexpr double Lo=12.,Hi=62.;
    const V Out=V::ForwardVector;
    const double Mid=.5*(Y0+Y1),Half=.5*(Y1-Y0);
    const int Pairs=FMath::Max(2,int(Half/27.));
    const double Pair=2.*Half/Pairs;
    // A to B counts in pairs from the left. Inlaid work is lifted off the board behind.
    auto Cell=[&](double Lift,double A,double B,double Down,double Up,const FPaint& Near,const FPaint& Far)
    {
        Face.Quad(V(X+Lift,Y0+A*Pair,Down),V(X+Lift,Y0+B*Pair,Down),V(X+Lift,Y0+B*Pair,Up),V(X+Lift,Y0+A*Pair,Up),Near,Far);
    };
    Face.Box(V(X+1.8,Mid,-4),V(5.8,Half,16),Slate,2|4|8|32);
    Face.Box(V(X+2,Mid,Hi+3),V(5.4,Half,4.5),L.Trim,2|4|8);
    if(H.District==Pilots){Boards(Face,X+3,Y0,Y1,Lo,Hi,3,L.Skirt);return;}
    if(H.District==Dyers)
    {
        // Years of dye, climbing out of the ground.
        const FPaint Wet(Vats[(2*H.Unit)%6],.9f);
        Cell(3.,0.,Pairs,Lo,Hi,Tone(Wet,.8f),Blend(Wet,L.Plaster,.75f));
        return;
    }
    Cell(3.,0.,Pairs,Lo,Hi,Tone(L.Skirt,.72f),L.Skirt);
    if(H.District==Glassblowers)
    {
        auto Bed=[&](double T){return V(X+4,FMath::Lerp(Y0,Y1,T),Lo);};
        auto Swell=[&](double T){return V(X+4,FMath::Lerp(Y0,Y1,T),Lo+25.+9.*sin(UE_DOUBLE_PI*Pairs*T));};
        Face.Band(8*Pairs,Bed,Swell,Blend(L.Skirt,L.Tile,.25f),Blend(L.Skirt,L.Tile,.7f));
        return;
    }
    for(int J=0;J<Pairs;++J)
    {
        const V P(X+4,Y0+(J+.5)*Pair,Hi);
        switch(H.District)
        {
        case Lanternwrights:
            Cell(4.,J+.25,J+.75,Lo,Hi,Tone(L.Skirt,.95f),Tone(L.Skirt,1.3f));
            break;
        case KoiKeepers:
            // Rings spreading over a pond.
            Face.Disc(P,Out,.49*Pair,Blend(L.Skirt,L.Tile,.6f),16,-.25*Tau,.25*Tau);
            Face.Disc(P+Out*.6,Out,.29*Pair,L.Skirt,12,-.25*Tau,.25*Tau);
            break;
        case Cooks:
            // Glazed tile, easy to wipe down.
            Cell(4.,J,J+.5,Lo,Lo+25.,Blend(L.Skirt,Pale,.3f),Blend(L.Skirt,Pale,.38f));
            Cell(4.,J+.5,J+1.,Lo+25.,Hi,Blend(L.Skirt,Pale,.38f),Blend(L.Skirt,Pale,.46f));
            break;
        case Kitewrights:
            // Bunting offcuts.
            Face.Quad(P-V(0,.5*Pair,Hi-Lo),P+V(0,.5*Pair,Lo-Hi),P,P,J%2?Blend(L.Skirt,L.Cloth,.5f):Blend(L.Skirt,Pale,.4f));
            break;
        default:
            Face.Disc(P-Z(.5*(Hi-Lo)),Out,8.,Honey,4);
        }
    }
}

static bool RoundWindows(const FHall& H){return H.District==Pilots || H.District==KoiKeepers;}

// A bowl off the wheel, filled so that nothing shows through it. It is drawn up from a narrow
// foot in one full belly, and the wall is rolled in at the lip. A flat fill is broth or dye, a
// deep one leaves it empty, and at Level 0 there is none, for a bowl with another one standing
// in it. One in a window is let into the pane, and only drawn as far as Open to either side.
static void Bowl(const FBench& Face,V P,double R,double Tall,const FPaint& Glaze,const FPaint& Fill,double Level=.84,int N=12,double Open=.5*Tau)
{
    const FTurn Wall[]={{0.,.42*R,Tone(Glaze,.55f)},{.17*Tall,.68*R,Tone(Glaze,.76f)},{.46*Tall,.89*R,Tone(Glaze,.94f)},{.9*Tall,R,Tone(Glaze,1.08f)},
        {Tall,.94*R,Tone(Glaze,1.2f)},{Tall,.94*R,Tone(Fill,.6f)},{Level*Tall,0.,Fill}};
    const int Rings=int(UE_ARRAY_COUNT(Wall))-(Level>0.?0:2);
    Face.Spin(P,V::UpVector,N,Wall,Rings,0.,0.,1.f,-Open,Open);
}

// A bay from the dado to the plate, with a hole left for its opening. Panels
// lap by a centimetre so that no light shows through the joints.
static void Walling(const FBench& Face,const FHall& H,const FLook& L,V C,double W,double T,double Y0,double Y1)
{
    const double Lo=62.,Hi=H.Top-20.;
    if(RoundWindows(H))
    {
        Daub(Face,H,L,C.X,Y0,Y1,Lo,Hi);
        return;
    }
    Daub(Face,H,L,C.X,Y0,C.Y-W,Lo,Hi);
    Daub(Face,H,L,C.X,C.Y+W,Y1,Lo,Hi);
    Daub(Face,H,L,C.X,C.Y-W-1.,C.Y+W+1.,Lo,C.Z-T);
    Daub(Face,H,L,C.X,C.Y-W-1.,C.Y+W+1.,C.Z+T,Hi);
}

// Each guild has one signature opening, used on the street and on the gable.
// C is the middle of the hole Walling() leaves, or of plain wall if the window is
// round. Collision is the solid wall, so a recess is never deeper than a palm.
static void Opening(const FBench& Face,const FHall& H,const FLook& L,V C,double W,double T,int K)
{
    const FPaint Lit(0xffb450,.4f,.1f,.42f),Dusk(0x3a2c44,.7f);
    auto In=[&](double X,double Y,double Up){return C+V(X,Y*W,Up*T);};
    auto Pane=[&](double X,const FPaint& Low,const FPaint& High)
    {
        Face.Quad(In(X,-1,-1),In(X,1,-1),In(X,1,1),In(X,-1,1),Low,High);
    };
    constexpr double Back=-13.;
    if(!RoundWindows(H))
    {
        for(int S:{-1,1})
        {
            Face.Quad(In(Back,S,-1),In(0,S,-1),In(0,S,1),In(Back,S,1),Tone(L.Timber,.75f));
            Face.Quad(In(Back,-1,S),In(0,-1,S),In(0,1,S),In(Back,1,S),Tone(L.Timber,S<0?1.1f:.5f));
            Lath(Face,In(0,S,-1)-Z(5),In(0,S,1)+Z(5),5.5,5.,L.Trim);
            Lath(Face,In(0,-1,S)-V(0,5,0),In(0,1,S)+V(0,5,0),5.,6.5,L.Trim);
        }
    }
    switch(H.District)
    {
    case Lanternwrights:
        Pane(Back,Tone(Lit,1.1f),Tone(Lit,.72f));
        for(double Y:{-.5,0.,.5})Lath(Face,In(-6,Y,-1),In(-6,Y,1),Y==0.?3.4:2.,5.,L.Timber);
        for(double Up:{-.36,.62})Lath(Face,In(-6,-1,Up),In(-6,1,Up),2.6,6.,L.Timber);
        break;
    case Pilots:
    {
        // Ports in brass rims, a pair on the street and one large one on the gable.
        const bool Single=W<T*1.05;
        const double R=Single?.7*W:.41*W;
        for(double Y:{-.5,.5})
        {
            const V O=Single?C:In(0,Y,.12);
            Face.Spun(O,V::ForwardVector,24,{{0.,R+3.4,Tone(L.Timber,.8f)},{4.4,R+3.4,L.Timber}});
            // Glass is thickest in the middle, where the lamp behind it burns through.
            Face.Spun(O+V(4.6,0,0),V::ForwardVector,24,{{0.,R-1.,Tone(Lit,.7f)},{1.8,0.,Tone(Lit,1.16f)}});
            Face.Halo(O+V(5,0,0),V::ForwardVector,R,4.6,1.2,Honey,24);
            const V Arm(0,.68*R,.68*R),Cross(0,-.68*R,.68*R);
            Lath(Face,O-Arm+V(5,0,0),O+Arm+V(5,0,0),1.9,3.,L.Timber);
            Lath(Face,O-Cross+V(5,0,0),O+Cross+V(5,0,0),1.9,3.,L.Timber);
            if(Single)break;
        }
        break;
    }
    case KoiKeepers:
    {
        // A moon window behind three canes and one leaning branch.
        const double R=.96*FMath::Min(W,T);
        Face.Spun(C,V::ForwardVector,32,{{0.,R+4.2,Tone(L.Timber,.8f)},{5.4,R+4.2,L.Timber}});
        Face.Spun(C+V(5.6,0,0),V::ForwardVector,32,{{0.,R-3.,Tone(Lit,.72f)},{.4,0.,Tone(Lit,1.14f)}});
        Face.Halo(C+V(6,0,0),V::ForwardVector,R,5.2,1.2,L.Trim,32);
        auto Cane=[&](double Y0,double Y1,double Gauge)
        {
            const double Z0=FMath::Sqrt(1.-Y0*Y0),Z1=FMath::Sqrt(1.-Y1*Y1);
            Face.Rod(C+V(8,Y0*R,-Z0*R),C+V(8,Y1*R,Z1*R),Gauge,Brick,7);
        };
        const double Hand=K%2?-1.:1.;
        for(double Y:{-.46,-.24,.52})Cane(Hand*Y,Hand*Y,2.3);
        Cane(Hand*.82,Hand*-.3,3.2);
        break;
    }
    case Cooks:
    {
        // A serving hatch with its shutter propped open and bowls on the rail.
        Pane(Back,FPaint(0xff9a48,.5f,0.f,.3f),FPaint(0x8a3a2c,.7f));
        Lath(Face,In(Back,-1,.1),In(Back,1,.1),2.4,11.,L.Timber);
        // In the narrowest window they are a size smaller, or they would run into each other.
        const double Size=FMath::Min(10.5,.175*W);
        for(int J=-2;J<=2;++J)
        {
            // Every other one has a second bowl in it, and then nobody sees what it holds.
            const V O=In(-6,.36*J,.1)+Z(2.5);
            const bool Two=J%2==0;
            Bowl(Face,O,Size,11.,(J+K)%2?L.Skirt:L.Trim,FPaint(0x6b3a2a,.6f),Two?0.:.84,8,2.34);
            if(Two)Bowl(Face,O+Z(9.),Size-.5,11.,Pale,FPaint(0xc77a3c,.5f),.84,8,2.38);
        }
        const double Reach=.62*T;
        for(int J=0;J<6;++J)
        {
            const double A=W*(J/3.-1.),B=W*((J+1)/3.-1.);
            Face.Quad(C+V(.62*Reach,A,T-.55*Reach),C+V(.62*Reach,B,T-.55*Reach),C+V(4,B,T+4.),C+V(4,A,T+4.),J%2?Pale:L.Cloth);
        }
        for(int S:{-1,1})Face.Rod(In(2,S*.92,.1),C+V(.6*Reach,S*.92*W,T-.55*Reach),1.7,L.Timber,4);
        break;
    }
    case Dyers:
    {
        // An arched niche where this week's colours hang.
        Pane(Back,L.Plaster,Tone(L.Skirt,.8f));
        // The arch stops a hair short of the frame. If they met, the plaster over the crown
        // would have no height there and nothing to face the light with.
        auto Arc=[&](double A){return In(.5,-cos(UE_DOUBLE_PI*A),.45+.54*sin(UE_DOUBLE_PI*A));};
        auto Crown=[&](double A){return In(.5,-cos(UE_DOUBLE_PI*A),1.);};
        Face.Band(16,Arc,Crown,L.Plaster,Tone(L.Plaster,.86f));
        Lath(Face,In(Back,-1,.38),In(Back,1,.38),1.6,7.,L.Timber);
        for(int J=-2;J<=2;++J)
        {
            // Thrown over the rail to dry. The hem is the wettest part, and the widest.
            const FPaint Swatch(Vats[(J+K+8)%6],.8f),Dry=Blend(Swatch,Pale,.45f);
            const double Lane=.37*J,Hem=(J%2?-.62:-.42)*T,Bar=.38*T;
            const V Fall[]={V(-3.,0,Hem),V(-6.,0,FMath::Lerp(Hem,Bar,.4)),V(-5.,0,FMath::Lerp(Hem,Bar,.8)),V(-4.6,0,Bar+2.2),V(-9.4,0,Bar+3.2)};
            Face.Sheet(2,4,[&](double A,double Up)
            {
                const double Side=2.*A-1.,Slack=1.-Up;
                return C+Spline(Fall,5,Up)+V(2.4*Slack*(1.-Side*Side),(Lane+.15*Side*(1.+.12*Slack))*W,0);
            },[&](double,double Up){return Blend(Swatch,Dry,float(Up));});
        }
        break;
    }
    case Kitewrights:
        // Sailcloth stretched over a kite frame.
        Pane(Back,Tone(Lit,.95f),Blend(Lit,Pale,.35f));
        for(int S:{-1,1})
        {
            Lath(Face,In(-7,-1,-S),In(-7,1,S),2.4,6.,L.Timber);
            Lath(Face,In(-6,S*.56,0),In(-6,0,.8),2.2,7.,L.Cloth);
            Lath(Face,In(-6,0,-.8),In(-6,S*.56,0),2.2,7.,L.Cloth);
        }
        break;
    case Glassblowers:
    {
        // Leaded waves. Every seam is one curve shared by the panes on both sides.
        static constexpr uint32 Melt[]={0x3f63d8,0x2fb9d6,0x74ecd2,0xfff0b8,0xffb45e};
        auto Seam=[&](int Row,double A)
        {
            const double Flat=Row/2.5-1.;
            return In(-8,2.*A-1.,Row%5==0?Flat:Flat+.13*sin(7.*A+1.9*Row+K));
        };
        for(int Row=0;Row<5;++Row)
        {
            const FPaint Pour(Melt[Row],.22f,.1f,.5f);
            Face.Band(12,[&](double A){return Seam(Row,A);},[&](double A){return Seam(Row+1,A);},Pour,Tone(Pour,.72f));
            if(Row)Face.Band(12,[&](double A){return Seam(Row,A)+V(1.2,0,-1.7);},[&](double A){return Seam(Row,A)+V(1.2,0,1.7);},Dusk,Dusk);
        }
        break;
    }
    default:
    {
        // The hall keeps the phases. Each opening is a few nights further on.
        const FPaint Night(0x2c2a63,.5f),Moon(0xffe3a0,.4f,.1f,.95f);
        const double R=.62*FMath::Min(W,T),Phase=.55*((K*3)%5-2);
        Pane(Back,Tone(Night,1.5f),Night);
        Face.Disc(In(-10,0,.08),V::ForwardVector,R,Moon,26);
        if((K*3)%5!=2)Face.Disc(In(-9,0,.08)+V(0,Phase*R,.12*R),V::ForwardVector,.94*R,Night,26);
        // The ring is over the shadow that crosses the moon, and its sides run back to the pane.
        Face.Halo(In(-7,0,.08),V::ForwardVector,R+7.,2.2,6.2,Honey,30);
        for(int J=0;J<4;++J)
            Face.Disc(In(-10,.42*(J%2?1.7:-1.9)+.12*J,J<2?-.78:.86),V::ForwardVector,2.6,Moon,4);
    }
    }
}

// A painted plaque with the guild's sign in relief. It has to read as one shape
// from across the square, so there is one icon and no lettering. Each is carved full in the
// middle and dies into the ground at its edge, so that it takes one soft light.
static void Emblem(const FBench& Face,const FHall& H,const FLook& L,V C,double R)
{
    const V Out=V::ForwardVector;
    const FPaint Ground=Tone(L.Timber,.8f),Bright(0xffe7b2,.55f,.05f,.16f);
    auto On=[&](double Y,double Up,double X=3.4){return C+V(X,Y*R,Up*R);};
    // A slice of timber in a rolled gilt rim, let into whatever it is fixed to.
    const double Roll=.075*R+.6;
    const int Sides=R<26.?24:28;
    Face.Disc(C+Out*3.5,Out,R-.5*Roll,Ground,Sides);
    Face.Spun(C,Out,Sides,{{-1.2,R+.2*Roll,Tone(Ground,.7f)},{3.5,R+Roll,Tone(Honey,.72f)},{3.5+.88*Roll,R+.45*Roll,Honey},{3.5+.88*Roll,R-.45*Roll,Honey},
        {3.3,R-Roll,Tone(Honey,.62f)}});
    // Something round, split down the middle and laid on the ground. Wide and Tall give its
    // outline from the foot (0) to the head (1), and Deep is how full it is for its width.
    auto Split=[&](int Cols,int Rows,double Deep,auto Wide,auto Tall,auto Coat)
    {
        Face.Sheet(Cols,Rows,[&](double U,double T)
        {
            const double A=UE_DOUBLE_PI*(U-.5),Far=Wide(T);
            return On(Far*sin(A),Tall(T))+Out*(Deep*R*Far*cos(A));
        },[&](double,double T){return Coat(T);});
    };
    switch(H.District)
    {
    case Lanternwrights:
    {
        // Paper between two caps, hottest just below the middle, and a tassel.
        const FPaint Lit(0xff7440,.5f,0.f,.4f);
        Split(8,5,.4,[](double T){return .5*FMath::Sqrt(1.-.7*FMath::Square(2.*T-1.));},[](double T){return .94*T-.47;},
            [&](double T){return Tone(Lit,float(1.18-.45*FMath::Square(2.*T-.86)));});
        for(double S:{-1.,1.})Split(6,1,.6,[&](double T){return .265-.065*S*(2.*T-1.);},[&](double T){return .515*S+.065*(2.*T-1.);},[&](double){return Bright;});
        Face.Stroke(3,[&](double T){return On(0,-.87+.33*T);},.07*R,.08*R,Honey,Honey);
        break;
    }
    case Pilots:
        for(int J=0;J<4;++J)
        {
            // Each point of the rose is cut to a ridge, bright on one side of it.
            const double A=.5*UE_DOUBLE_PI*J,B=A+.25*UE_DOUBLE_PI;
            const V Heart=On(0,0,4.+.14*R),Tip=On(.86*sin(A),.86*cos(A)),Near=On(.2*sin(B),.2*cos(B)),Far=On(.2*sin(B-.5*UE_DOUBLE_PI),.2*cos(B-.5*UE_DOUBLE_PI));
            const FPaint& Point=J==0?L.Trim:Bright;
            Face.Quad(Heart,Near,Tip,Tip,Tone(Point,.72f));
            Face.Quad(Heart,Tip,Far,Far,Point);
        }
        break;
    case KoiKeepers:
    {
        // One fish, mid leap, curled around the middle of the plaque.
        auto Curl=[&](double A,double Wide){const double T=2.6*A-.5;return On((.46+Wide)*cos(T),(.46+Wide)*sin(T)-.08);};
        // The flank is carved full, so the paint turns with it.
        Face.Sheet(10,2,[&](double A,double T)
        {
            const double Girth=.24*FMath::Pow(sin(UE_DOUBLE_PI*(.16+.8*A)),.8);
            return Curl(A,Girth*(1.-2.*T))+Out*(.42*R*Girth*sin(UE_DOUBLE_PI*T));
        },[&](double,double T){return Blend(Bright,L.Trim,float(T));});
        // The two lobes of the tail curl away from each other.
        const V Root=Curl(.97,0.)+Out*.4,Fork[]={V(0,-.6*R,-.05*R),V(0,-.2*R,-.44*R)};
        for(int J:{0,1})Leaf(Face,Root-Fork[J]*.06,Root+Fork[J],.1*R,.04*R,L.Trim,Tone(L.Trim,.76f),.64,4,0.,.75,J?.1:-.1);
        const FPaint Ink(0x2a2238,.4f);
        Face.Spun(Curl(.11,.05)+Out*(.06*R),Out,8,{{0.,.05*R,Ink},{.025*R,0.,Ink}});
        break;
    }
    case Cooks:
        // A bowl that swells towards the viewer under a rolled lip, and three curls of steam.
        Face.Sheet(10,2,[&](double A,double T)
        {
            const double Deep=sin(UE_DOUBLE_PI*A);
            return On(-.58*cos(UE_DOUBLE_PI*A),-.08-.52*Deep*(1.-T))+Out*(.13*R*Deep*sin(UE_DOUBLE_PI*T));
        },[&](double,double T){return Blend(L.Trim,Bright,float(T));});
        Face.Stroke(5,[&](double T){return On(1.32*T-.66,-.07);},.055*R,.09*R,Bright,Bright);
        for(int J=-1;J<=1;++J)Face.Stroke(6,[&](double T){return On(.28*J+.05+.075*sin(5.6*T-.9),.04+.6*T);},.055*R,.055*R,Bright,Bright);
        break;
    case Dyers:
        Face.Spun(On(0,0),Out,18,{{0.,.36*R,Tone(Honey,.72f)},{.13*R,.2*R,Honey},{.17*R,0.,Honey}});
        for(int J=0;J<10;++J)
        {
            const double A=.2*UE_DOUBLE_PI*J;
            const FPaint Vat(Vats[J%6]);
            Face.Stroke(3,[&](double T){const double Far=.43+.42*T;return On(Far*sin(A),Far*cos(A));},.09*R,.08*R,Vat,Vat);
        }
        break;
    case Kitewrights:
        // A kite on its keel, and a tail that is dyed from end to end.
        for(double E:{-1.,1.})KiteHalf(Face,On(0,-.42,3.9),On(0,.76,3.9),On(0,.16,4.+.16*R),On(.5*E,.16,3.9),.04*R,E<0.?L.Cloth:Bright,2);
        Face.Stroke(6,[&](double T){return On(.13*sin(Tau*T),-.38-.48*T);},.06*R,.06*R,Bright,L.Cloth);
        break;
    case Glassblowers:
    {
        // A flask, thick at the foot, with its neck drawn up and turned out at the lip.
        const FPaint Blown(0x5fe9dc,.2f,.2f,.7f);
        Split(8,6,.42,[](double T){return .5*sin(2.88*T);},[](double T){return -.12-.5*cos(2.88*T);},[&](double T){return Tone(Blown,float(.62+.5*FMath::Min(1.,1.6*T)));});
        Split(6,3,.7,[](double T){return .135+.075*FMath::Pow(T,5.);},[](double T){return .34+.44*T;},[&](double T){return Tone(Bright,float(.8+.24*T));});
        break;
    }
    default:
    {
        // A young moon and one star. Both edges of the moon are arcs, and they meet at the horns.
        const FPaint Glow(0xffe3a0,.4f,.1f,.6f);
        Face.Sheet(2,16,[&](double U,double T)
        {
            const double A=1.4926+4.2547*T,B=1.9541+3.3318*T,Full=.13*R*sin(UE_DOUBLE_PI*U)*FMath::Sqrt(FMath::Max(0.,sin(UE_DOUBLE_PI*T)));
            return FMath::Lerp(On(.27+.58*cos(B),.14+.58*sin(B)),On(.68*cos(A),.68*sin(A)),U)+Out*Full;
        },[&](double U,double){return Tone(Glow,float(.8+.26*U));});
        Face.Spun(On(.3,.12),Out,4,{{0.,.13*R,Tone(Bright,.78f)},{.07*R,0.,Bright}});
    }
    }
}

// Something each guild would sell or use, standing at P. Kept under a forearm
// tall so that a counter of it never hides more than the wall behind already does.
static void Ware(const FBench& Face,const FHall& H,const FLook& L,V P,double S,int K)
{
    static constexpr uint32 Melt[]={0x54dfd2,0x6aa9ff,0xab8cf5,0xffc46a};
    switch(H.District)
    {
    case Lanternwrights:
    {
        // Paper shells, some still plain, stretched over hoops of cane. The paper is full between
        // two hoops and creased at each, so every length turns through the light by itself. Foot,
        // lid and knob are turned.
        static constexpr double Drawn[]={.46,.7,.765,.7,.46},Full[]={.63,.8,.8,.63};
        const FPaint Low=K%3?L.Trim:Tone(Pale,.86f),High=K%3?L.Cloth:Pale,Lid=Tone(L.Timber,1.3f);
        const int N=Corners(.8*S);
        TArray<FTurn,TInlineAllocator<12>> Shell;
        for(int J=0;J<4;++J)for(int Part=0;Part<3;++Part)
        {
            const double Up=.1+.1825*(2*J+Part);
            Shell.Add({Up*S,(Part==1?Full[J]:Drawn[J+Part/2])*S,Tone(Blend(Low,High,float((Up-.1)/1.46)),Part==1?1.04f:Part?.82f:.64f)});
        }
        Face.Spin(P,V::UpVector,N,Shell.GetData(),Shell.Num(),0.,0.,1.f);
        Face.Spun(P,N,{{0.,.43*S,Tone(Lid,.6f)},{.11*S,.5*S,Lid},{.13*S,.44*S,Lid}});
        Face.Spun(P,N,{{1.53*S,.44*S,Tone(Lid,.55f)},{1.57*S,.56*S,Tone(Lid,.9f)},{1.64*S,.5*S,Tone(Lid,1.12f)},{1.68*S,0.,Lid}});
        Face.Spun(P,8,{{1.65*S,.1*S,Tone(Lid,.7f)},{1.76*S,.15*S,Lid},{1.84*S,0.,Tone(Lid,1.2f)}});
        break;
    }
    case Pilots:
    {
        // Ship's bells, and line in coils.
        if(K%2)
        {
            Face.Spun(P,Corners(.8*S),{{0.,.8*S,Tone(Honey,.7f)},{.12*S,.7*S,Honey},{.5*S,.48*S,Honey},{.9*S,.41*S,Honey},
                {1.12*S,.24*S,Honey},{1.2*S,.09*S,Tone(Honey,.8f)},{1.32*S,.12*S,Honey},{1.4*S,0.,Honey}});
            break;
        }
        // Two turns about a hollow. The strands slant the way rope is laid, and one tie holds it.
        const FPaint Hemp(0xd9b98a,.9f),Nip=Tone(Hemp,.5f),Whip(L.Trim.Color,.9f);
        Face.Spun(P,V::UpVector,16,{{.02*S,.72*S,Nip},{.25*S,.9*S,Hemp},{.46*S,.71*S,Nip},{.67*S,.83*S,Hemp},{.91*S,.6*S,Tone(Hemp,1.08f)},
            {.68*S,.36*S,Tone(Hemp,.7f)},{.02*S,.42*S,Tone(Hemp,.35f)}},.05,1.3/S,.82f);
        const V Way=Step(K%4?.6:-.6)*S;
        const FKnot Tie[]={{P+Way*.36+Z(.06*S),.065*S},{P+Way*.3+Z(.66*S),.065*S},{P+Way*.6+Z(.99*S),.065*S},{P+Way*.9+Z(.7*S),.065*S},
            {P+Way*.97+Z(.26*S),.065*S},{P+Way*.8+Z(.02*S),.065*S}};
        Face.Tube(5,4,[&](int J){return Tie[J];},Whip,Whip);
        break;
    }
    case KoiKeepers:
    {
        // A pot thrown round, with its lid on, a drawn spout and a cane handle.
        const FPaint Glaze=K%2?L.Tile:L.Plaster;
        Face.Spun(P,Corners(.74*S),{{0.,.4*S,Tone(Glaze,.66f)},{.2*S,.64*S,Tone(Glaze,.88f)},{.52*S,.74*S,Glaze},{.84*S,.6*S,Glaze},
            {1.03*S,.32*S,Tone(Glaze,1.1f)},{1.03*S,.34*S,L.Trim},{1.15*S,.2*S,L.Trim},{1.2*S,.08*S,L.Trim},{1.28*S,.12*S,L.Trim},
            {1.35*S,0.,L.Trim}});
        const FKnot Spout[]={{P+V(0,.58*S,.42*S),.17*S},{P+V(0,.86*S,.56*S),.12*S},{P+V(0,1.03*S,.8*S),.09*S},
            {P+V(0,1.17*S,.97*S),.08*S},{P+V(0,1.18*S,.99*S),0.}};
        Face.Tube(4,6,[&](int J){return Spout[J];},Glaze,Tone(Glaze,.7f));
        Face.Hoop(P+V(0,-.6*S,.58*S),V::ForwardVector,.28*S,.055*S+.2,L.Timber,7,5,UE_DOUBLE_PI,Tau);
        break;
    }
    case Cooks:
        Bowl(Face,P,.82*S,.85*S,K%2?L.Skirt:FPaint(0xa9583a,.5f,.3f),FPaint(0x7c4a30,.8f),.84,Corners(.82*S));
        for(int J=0;J<3;++J)
        {
            // Three to a bowl. They touch without running into one another, and every stalk
            // leans its own way.
            const double A=2.1*J+K,Nod=A+.8*J;
            Fruit(Face,P+V(.36*S*cos(A),.36*S*sin(A),1.01*S),V(.34*cos(Nod),.34*sin(Nod),.94).GetSafeNormal(),.31*S,
                J==K%3?FPaint(L.Trim.Color,.45f):FPaint(0xd8402f,.45f),9,false);
        }
        break;
    case Dyers:
        // Bolts of new cloth, two and one. Their loose edges are left where they can be felt.
        for(int J=0;J<3;++J)
            Bolt(Face,P+V(-.7*S,(J==2?0.:J?.52:-.52)*S,(J==2?1.28:.48)*S),V::ForwardVector,1.4*S,.48*S,FPaint(Vats[(K*2+J)%6]),
                UE_DOUBLE_PI+(J==2?-.5:J?-.9:.9));
        break;
    case Kitewrights:
        // A paper pinwheel stuck in a jar.
        Face.Spun(P,Corners(.45*S),{{0.,.36*S,Tone(L.Skirt,.7f)},{.14*S,.45*S,L.Skirt},{.44*S,.45*S,L.Skirt},{.62*S,.34*S,L.Skirt},{.7*S,.38*S,Tone(L.Skirt,1.2f)},
            {.7*S,.38*S,Tone(L.Skirt,.5f)},{.6*S,0.,Tone(L.Skirt,.3f)}});
        Face.Rod(P+Z(.5*S),P+Z(1.95*S),.05*S+.3,L.Timber,4);
        for(int J=0;J<4;++J)
        {
            // Each vane is flat along one edge and curls over to the hub along the other.
            const double A=.5*UE_DOUBLE_PI*J+.4*K;
            const FPaint& Vane=J%2?Pale:L.Cloth;
            auto Arm=[&](double T,double R,double X){return V(X,R*S*cos(T),R*S*sin(T));};
            const V Hub=P+V(.12*S,0,1.95*S);
            Swathe(Face,Hub+Arm(A,.8,0.),Hub+Arm(A+.7,.72,.2*S),Hub+Arm(A+.8,.2,.12*S),Hub,Arm(A+.35,.13,.12*S),2,2,Vane,Tone(Vane,.6f));
        }
        Face.Spun(P+V(.17*S,0,1.95*S),V::ForwardVector,5,{{0.,.11*S,Tone(Honey,.7f)},{.12*S,0.,Honey}});
        break;
    case Glassblowers:
    {
        // Blown into one of four moulds, and each mould has a colour: a flask, a round belly, a
        // gourd and a tall square shoulder. Every row is how far up it is, how far out and how
        // light. The glass gathers at the foot and the lip, and is dark there. The lip is rolled
        // over a mouth that one can look into, or a glass ball closes it.
        static constexpr double Moulds[4][12][3]={
            {{0.,.43,.6},{.1,.5,.66},{.3,.525,.86},{.78,.53,1.},{1.04,.48,1.1},{1.22,.35,1.1},{1.38,.2,1.},{1.52,.155,.92},{1.75,.15,.8},{1.83,.225,.66},{1.9,.18,.72},{1.72,0.,.2}},
            {{0.,.34,.6},{.09,.44,.66},{.34,.57,.9},{.66,.59,1.04},{.94,.48,1.12},{1.13,.3,1.1},{1.3,.18,1.},{1.48,.145,.92},{1.75,.15,.8},{1.83,.22,.66},{1.9,.17,.72},{1.72,0.,.2}},
            {{0.,.42,.6},{.1,.5,.66},{.34,.535,.95},{.62,.43,1.},{.82,.29,.84},{1.04,.36,1.04},{1.24,.35,1.12},{1.46,.17,.95},{1.75,.15,.8},{1.83,.22,.66},{1.9,.17,.72},{1.72,0.,.2}},
            {{0.,.38,.6},{.08,.45,.66},{.3,.46,.88},{1.16,.45,1.04},{1.28,.39,1.14},{1.37,.24,1.06},{1.5,.155,.92},{1.6,.145,.86},{1.75,.15,.8},{1.83,.21,.66},{1.9,.165,.72},{1.72,0.,.2}}};
        const FPaint Bottle(Melt[K%4],.16f,.2f,.55f);
        TArray<FTurn,TInlineAllocator<12>> Blown;
        for(const auto& Row:Moulds[K%4])Blown.Add({Row[0]*S,Row[1]*S,Tone(Bottle,float(Row[2]))});
        Face.Spin(P,V::UpVector,Corners(.55*S),Blown.GetData(),Blown.Num(),0.,0.,1.f);
        if(K%2)Face.Spun(P,8,{{1.84*S,.14*S,Tone(Bottle,.62f)},{1.93*S,.2*S,Bottle},{2.04*S,.17*S,Tone(Bottle,1.2f)},{2.11*S,0.,Tone(Bottle,1.2f)}});
        break;
    }
    default:
    {
        // Sand glass in a brass frame.
        const FPaint Sand(0xffd98f,.3f,.1f,.4f),Clear(0xc9b8ff,.3f,.1f,.3f);
        const int Plate=Corners(.6*S);
        Face.Spun(P,Plate,{{0.,.59*S,Tone(Honey,.66f)},{.12*S,.6*S,Honey},{.15*S,0.,Tone(Honey,.8f)}});
        Face.Spun(P,Corners(.49*S),{{.12*S,.4*S,Tone(Sand,.8f)},{.42*S,.49*S,Sand},{.74*S,.28*S,Sand},{.95*S,.08*S,Blend(Sand,Clear,.5f)},{1.16*S,.28*S,Clear},
            {1.48*S,.49*S,Clear},{1.76*S,.4*S,Tone(Clear,.8f)}});
        // The upper plate is as often seen from below. The light rolls over the edge of both.
        Face.Spun(P,Plate,{{1.76*S,.36*S,Tone(Honey,.6f)},{1.76*S,.59*S,Tone(Honey,.6f)},{1.76*S,.59*S,Honey},{1.88*S,.6*S,Honey},{1.92*S,0.,Tone(Honey,1.1f)}});
    }
    }
}

// An open umbrella on ribs. P is the middle of its rim. The paper hangs a little slack
// from rib to rib, so each gore turns its own way to the light and the edge is scalloped.
// It is lined, for it is mostly seen from below. The fringe catches the breeze.
static void Umbrella(const FBench& Wood,const FBench& Silk,V P,double R,double Rise,int Gores,const FPaint& One,const FPaint& Two)
{
    const int From=Silk.Mark(),Rows=R<80.?3:4;
    const double Wide=Tau/Gores,Slack=1.7*(1.-cos(.5*Wide));
    for(int J=0;J<Gores;++J)
    {
        const FPaint& Canvas=J%2?One:Two;
        auto Gore=[&](double U,double T)
        {
            const double Out=FMath::Max(0.,1.-T);
            return P+Step((J+U)*Wide)*(R*Out*(1.-Slack*sin(UE_DOUBLE_PI*U)))+Z(Rise*(1.-FMath::Pow(Out,1.48)));
        };
        Wood.Sheet(2,Rows,Gore,[&](double,double T){return Tone(Canvas,float(.88+.24*T));});
        Wood.Sheet(2,2,[&](double U,double T){return Gore(1.-U,T)-Z(1.4);},[&](double,double T){return Tone(Canvas,float(.66-.24*T));});
        Silk.Band(2,[&](double U){return Gore(U,0.)-Z(13);},[&](double U){return Gore(U,0.);},Tone(Canvas,.8f),Canvas);
        Wood.Rod(P+Z(.5*Rise),P+Step(J*Wide)*(.96*R)-Z(1.6),1.5,Brick,3);
    }
    Wood.Spun(P+Z(Rise-3.),8,{{0.,6.2,Tone(Honey,.75f)},{5.,7.4,Honey},{10.,4.8,Honey},{13.,1.7,Honey},{19.,0.,Honey}});
    Silk.Stir(From,[&](V Q){return .02*FMath::Max(0.,P.Z-Q.Z);});
}

// The gilt collar on a mast where the strings of lights are made fast. It is waisted, so
// that the cord sits in it.
static void Cleat(const FBench& Face,V P,double R,double Half)
{
    const FPaint Under=Tone(Honey,.66f);
    Face.Spun(P,14,{{-Half,.36*R,Under},{-Half,.9*R,Under},{-.56*Half,1.04*R,Honey},{0.,.86*R,Honey},{.56*Half,1.04*R,Honey},
        {Half,.9*R,Honey},{Half,.36*R,Honey}});
}

// Raw crystal, cut in flat faces from the root to its point. The colour deepens towards
// the root and runs on over the shoulder.
static void Crystal(const FBench& Face,V Foot,V Neck,double R,const FPaint& Ice,int Sides=6)
{
    const V Tip=Neck+(Neck-Foot)*.3;
    const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,(Neck-Foot).GetSafeNormal());
    const FPaint Root=Tone(Ice,.6f),Point=Tone(Ice,1.3f);
    for(int J=0;J<Sides;++J)
    {
        const V A=Pose.RotateVector(Step(J*Tau/Sides)),B=Pose.RotateVector(Step((J+1)*Tau/Sides));
        Face.Quad(Foot+A*(.84*R),Foot+B*(.84*R),Neck+B*R,Neck+A*R,Root,Ice);
        Face.Quad(Neck+A*R,Neck+B*R,Tip,Tip,Ice,Point);
    }
}

// What stands on the two ends of the ridge and at the corners of the eaves. This is
// the outline of a house against the sky, so each guild draws its own. It starts
// past the last tile that can be walked on, stays too slender to hide anyone, and
// leaves with the ridge or the quarter of roof that it is pinned to.
static void RidgeEnds(const FShop& Shop)
{
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const FBench Wood=Shop.Wood(Shop.F.Ridge);
    const FPaint Cane(0xc79a58,.7f),Copper(0xc7703f,.42f,.5f);
    if(H.District==Lanternwrights)for(int Rear:{0,1})
    {
        // Flying eaves. The roll that caps each verge runs on past the corner and lifts.
        const FSlope Roof=Shop.Slope(Rear);
        for(double E:{-1.,1.})
        {
            auto Horn=[&](double T)
            {
                const double X=H.Reach-64.+122.*T;
                return V(X,E*(H.End+1.+9.*T*T),H.Skin(X)+6.+60.*T*T*T);
            };
            Roof.Over(E).Tube(6,8,[&](int J){const double T=J/6.;return FKnot{Horn(T),9.-6.6*T};},L.Timber,Tone(L.Timber,1.3f));
            // A gilt ferrule carries the same curve on to its point.
            const FKnot Ferrule[]={{Horn(.94),3.5},{Horn(1.),3.4},{Horn(1.)+V(8,0,9.2),2.1},{Horn(1.)+V(15,0,19),0.}};
            Roof.Over(E).Tube(3,8,[&](int J){return Ferrule[J];},Tone(Honey,.8f),Honey);
        }
    }
    for(int S:{-1,1})
    {
        // +X points out of the gable and the origin is the end of the beam.
        const FBench Face=Wood.Facing(S*.5*UE_DOUBLE_PI,V(0,S*(H.End+Overhang(H.District)),H.Deck));
        switch(H.District)
        {
        case Lanternwrights:break;
        case Pilots:
            // Two oars, crossed and lashed.
            for(double E:{-1.,1.})
            {
                const V Grip(5.+2.5*E,-58.*E,-68.),Loom(Grip.X,36.*E,30.),Blade(Grip.X,70.*E,66.);
                Face.Rod(Grip,Loom,3.2,Cane,7);
                // The blade is shouldered where it leaves the loom and round at the end,
                // with its last hand's breadth dipped in the colour of the house.
                const V Wide=(V::ForwardVector^(Blade-Loom)).GetSafeNormal();
                auto Edge=[&](double T,double Side,double Up)
                {
                    const double Half=9.2*FMath::Sqrt(FMath::Max(0.,T<.8?FMath::Lerp(.12,1.,FMath::Min(1.,T/.4)):1.-FMath::Square((T-.8)/.2)));
                    return FMath::Lerp(Loom,Blade,T)+Wide*(Side*Half)+V(Up,0,0);
                };
                for(int Dip:{0,1})
                {
                    const double T0=Dip?.6:0.,T1=Dip?1.:.6;
                    const FPaint& Coat=Dip?L.Cloth:Pale;
                    const int Cuts=Dip?6:3;
                    Face.Band(Cuts,[&](double T){return Edge(FMath::Lerp(T0,T1,T),-1.,4.);},[&](double T){return Edge(FMath::Lerp(T0,T1,T),1.,4.);},Coat,Coat);
                    for(double Side:{-1.,1.})Face.Band(Cuts,[&](double T){return Edge(FMath::Lerp(T0,T1,T),Side,Side<0.?0.:4.);},
                        [&](double T){return Edge(FMath::Lerp(T0,T1,T),Side,Side<0.?4.:0.);},Tone(Coat,.7f),Tone(Coat,.7f));
                }
            }
            Face.Box(V(5,0,-7),V(8,8,6),Pale,2);
            break;
        case KoiKeepers:
        {
            // The tail of a carp that went over the falls and into the roof. The great
            // hall is the whole fish already.
            if(H.Hero())break;
            constexpr double Bend=40.,Curl=2.7;
            auto Back=[&](double T,double Side,double X)
            {
                const double R=Bend+Side*(13.-8.*T);
                return V(X,S*(H.End-20.+R*sin(Curl*T)),H.Deck+7.+Bend-R*cos(Curl*T));
            };
            // Round in the body, with coloured flanks that pale towards the back and belly. It
            // swells out of the ridge and draws in again to the root of the fin.
            Wood.Sheet(8,8,[&](double U,double T)
            {
                const double Fat=FMath::Sqrt(FMath::Clamp(8.*T,0.,1.)*FMath::Clamp(8.*(1.-T),0.,1.));
                return Back(T,Fat*cos(U*Tau),-S*6.*Fat*sin(U*Tau));
            },[&](double U,double T)
            {
                return Tone(Blend(L.Trim,Pale,float(FMath::Pow(FMath::Abs(cos(U*Tau)),2.5))),float(.8+.2*T));
            });
            // The fin has two faces, for the street in front and the one behind.
            const FBench Away=Wood.Facing(UE_DOUBLE_PI);
            const V Root=Back(.93,0.,0.),Behind(-Root.X,-Root.Y,Root.Z);
            for(double Edge:{-1.,1.})
            {
                // The two lobes curl away from each other.
                const double A=Curl+.6*Edge,Bow=.12*Edge*S;
                const V Fin(0,S*46.*cos(A),46.*sin(A));
                Leaf(Wood,Root,Root+Fin,10.,4.,Pale,L.Trim,.6,6,0.,.8,-Bow);
                Leaf(Away,Behind,Behind+V(0,-Fin.Y,Fin.Z),10.,4.,Pale,L.Trim,.6,6,0.,.8,Bow);
            }
            break;
        }
        case Cooks:
            // Whatever the house cooks with, crossed where the smoke comes out.
            for(double E:{-1.,1.})
            {
                const V Low(5.+2.5*E,-46.*E,-64.),High(Low.X,46.*E,66.),Along=(High-Low).GetSafeNormal();
                Face.Rod(Low,High,3.4,L.Timber,7,1.35);
                switch(H.Unit&3)
                {
                case 1:
                    for(int J=0;J<3;++J)Face.Globe(High-Along*(21.*J),V(6,11,11),J==1?Pale:J?L.Cloth:L.Trim,10);
                    break;
                case 2:Lath(Face,High,High+Along*32.,11.,4.,Honey);break;
                case 3:Face.Globe(High+Along*9.,V(8,15,15),Copper,12);break;
                default:Face.Spun(High-Along*30.,Along,8,{{0.,5.,Tone(Honey,.8f)},{4.,5.8,Honey},{44.,6.2,Honey},{50.,4.8,Honey},{53.,0.,Honey}});
                }
            }
            break;
        case Dyers:
            // Canes for the first skeins of the season.
            for(double E:{-1.,1.})
            {
                const V Low(4.+2.5*E,-48.*E,-56.),High(Low.X,58.*E,62.);
                Face.Rod(Low,High,3.8,Cane,7,.8);
                Hang(Face,H,High-Z(3),13.,2*H.Unit+(E>0.)+(S>0)+1,true);
            }
            break;
        case Kitewrights:
            // The prow spreads a pair of wooden wings. Each feather lies on the longer one
            // behind it, and they all sweep up towards their tips.
            for(double E:{-1.,1.})for(int J=0;J<3;++J)
            {
                const FPaint& Feather=J%2?Pale:L.Cloth;
                const double X=-12.+3.*J;
                Leaf(Face,V(X,6.*E,30.-11.*J),V(X,E*(88.-21.*J),64.-25.*J),9.5,2.6,Feather,Tone(Feather,.78f),.6,5,2.4,.8,-.08*E);
            }
            break;
        case Glassblowers:
            // Raw crystal, grown where another guild would have set its ball.
            for(int J=0;J<3;++J)
            {
                const double Lean=J==0?0.:J==1?-1.:1.,Tall=(H.Hero()?1.2:1.)*(J==0?58.:J==1?38.:28.),R=J?6.5:8.5;
                const V Foot(-10.,8.*Lean,2.),Neck=Foot+V(2.,9.*Lean+1.,Tall);
                Crystal(Face,Foot,Neck,R,FPaint(J==1?0xb9a6ff:0x8ff3e6,.2f,.14f,.5f));
            }
            break;
        default:
        {
            // A new moon on its back, cradling the gilt ball. Both arcs meet at the horns.
            const FPaint Gold(0xffdc8c,.4f,.3f,.35f),Shade=Tone(Gold,.68f);
            auto Outer=[&](double T,double X){const double A=2.*(2.*T-1.);return V(X,38.*sin(A),54.-38.*cos(A));};
            auto Inner=[&](double T,double X){const double A=1.68*(2.*T-1.);return V(X,34.76*sin(A),66.-34.76*cos(A));};
            // Rounded in the cheek, and thinned with the width so that the horns are sharp.
            Face.Sheet(8,16,[&](double U,double T)
            {
                const double Across=.5-.5*cos(U*Tau),Horn=FMath::Clamp(T,.002,.998);
                const double Deep=5.6*FMath::Pow(sin(UE_DOUBLE_PI*Horn),.6)*sin(U*Tau);
                return FMath::Lerp(Outer(Horn,2.5-Deep),Inner(Horn,2.5-Deep),Across);
            },[&](double U,double){return Blend(Gold,Shade,float(.5-.5*cos(U*Tau)));});
        }
        }
    }
}

// What rises over the ridge. The first hall in a district carries its landmark
// and the others practise the same trade more quietly. Solid masses start above
// head height. Below that are poles, ribs and cords that can't hide a player.
// Rigging() gives the same shapes their colliders.
static void Crown(const FShop& Shop)
{
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const FBench Wood=Shop.Wood(Shop.F.Crown),Silk=Shop.Silk(Shop.F.Crown);
    const double A=H.Deck,Hand=H.Unit%2?-1.:1.;
    switch(H.District)
    {
    case Lanternwrights:
        if(H.Hero())
        {
            // The great lantern, papered from the top down and not yet finished. The mast is its spindle.
            auto Bulge=[](double T){return 36.+76.*sin(UE_DOUBLE_PI*(.16+.68*T));};
            auto Up=[&](double T){return A+16.+285.*T;};
            for(int J=0;J<8;++J)
            {
                const V D=Step(J*Tau/8.+.2);
                Wood.Tube(8,5,[&](int K){return FKnot{D*Bulge(K/8.)+Z(Up(K/8.)),3.};},L.Timber,L.Timber);
            }
            for(double T:{0.,.3,.6})Wood.Hoop(V(0,0,Up(T)),V::UpVector,Bulge(T),3.2,Honey,28,4);
            // One skin of paper. It reddens towards the cap, away from the light.
            const FPaint Warm(0xffc65a,.7f,0.f,.85f),Deep(0xff5f38,.7f,0.f,.85f);
            Wood.Sheet(28,5,[&](double U,double T){const double Rise=.6+.4*T;return Step(U*Tau)*(Bulge(Rise)-1.)+Z(Up(Rise));},
                [&](double,double T){return Blend(Warm,Deep,float(.95*T));});
            // The cap sweeps down to its brim like the roofs below it, and has a soffit.
            const FPaint Under=Tone(L.Timber,.5f);
            Wood.Spun(V(0,0,Up(1.)),20,{{-5.,66.,Under},{-5.,97.,Under},{-5.,97.,L.Timber},{-1.5,98.,Tone(L.Timber,1.3f)},
                {6.,78.,L.Timber},{15.,53.,L.Timber},{24.,31.,L.Timber},{30.,20.,L.Timber},{30.,20.,Tone(Honey,.8f)},{35.,23.,Honey},
                {43.,18.5,Honey},{51.,8.6,Honey},{57.,4.,Honey},{66.,0.,Honey}});
            const int Tails=Silk.Mark();
            const double Pin=Up(1.)-5.;
            for(int J=0;J<4;++J)
            {
                // Each tail waves in and out as it falls, and narrows a little.
                const V D=Step(J*Tau/4.+.2)*94.,Edge=Step(J*Tau/4.+.2+.25*Tau)*8.;
                const FPaint& Ribbon=J%2?Pale:L.Cloth;
                auto Trail=[&](double T,double Side){return D*(1.+.055*T*sin(4.6*T+2.*J))+Edge*(Side*(1.-.25*T))+Z(Pin-124.*T);};
                Silk.Band(6,[&](double T){return Trail(T,1.);},[&](double T){return Trail(T,-1.);},Tone(Ribbon,.86f),Ribbon);
            }
            Silk.Stir(Tails,[&](V P){return .006*(Pin-P.Z);});
        }
        else
        {
            // One cane over every roof, for the glue, the wax or the leaf to dry on. It
            // is hung with candles, tea trays or umbrellas, whichever the house makes.
            const double Y=.66*H.End,Bar=A+288.;
            const FPaint Cane(0xc79a58,.7f);
            for(int S:{-1,1})
            {
                Wood.Rod(V(0,S*Y,A),V(0,S*Y,Bar+12),5.,L.Timber,8,.7);
                for(double X:{-46.,46.})Wood.Rod(V(X,S*Y,H.Skin(X)),V(0,S*Y,A+92),2.8,L.Timber,5);
            }
            Wood.Rod(V(0,-Y-34,Bar),V(0,Y+34,Bar),4.2,Cane,8);
            const int Hung=Silk.Mark();
            if(H.Unit==1)for(int J=0;J<12;++J)
            {
                // Dipped, so each one is thickest near the foot and ends in a round drip.
                const V Wick(0,Y*((J+.5)/6.-1.)*.94,Bar);
                const double Long=J%2?56.:70.;
                const FPaint& Wax=J%4==1?L.Cloth:Pale;
                Silk.Rod(Wick-Z(14),Wick,.9,Pale,3);
                Silk.Spun(Wick-Z(14.+Long),8,{{-3.,0.,Tone(Wax,.8f)},{-.6,4.2,Tone(Wax,.86f)},{5.,6.3,Wax},{.55*Long,5.,Wax},{Long-2.5,3.1,Wax},{Long,0.,Wax}});
            }
            else if(H.Unit==2)for(int J:{-3,-1,1,3})
            {
                // An even number, since the gilt ball of the festival mast comes up in the middle.
                const V Tray(0,.27*J*Y,Bar-50.);
                Silk.Rod(Tray+Z(40),Tray+Z(50),1.2,Pale,3);
                const FPaint& Tea=J*J>1?L.Cloth:Pale;
                Silk.Disc(Tray,V::ForwardVector,40.,Cane,24);
                Silk.Hoop(Tray,V::ForwardVector,40.,3.,L.Timber,24,4);
                for(double S:{-1.,1.})Silk.Spun(Tray+V(S,0,0),V(S,0,0),16,{{0.,28.,Tone(Tea,.74f)},{2.6,17.,Tea},{3.6,0.,Tea}});
            }
            else for(int J:{-1,0,1})
                Umbrella(Wood,Silk,V(0,.6*J*Y,Bar-34.),50.,24.,8,J?L.Cloth:Pale,J?Pale:L.Trim);
            // The umbrellas have already been given a breeze for their fringe.
            if(H.Unit<3)Silk.Stir(Hung,[&](V P){return .0042*FMath::Max(0.,Bar-P.Z);});
        }
        break;
    case Pilots:
        if(H.Hero())
        {
            // A signal mast. No festival pole stands here, so its cleat takes the strings of lights.
            const double Yard=A+334.;
            Wood.Rod(V(0,0,A),V(0,0,A+470),9.,Rail,10,.5);
            Cleat(Wood,V(0,0,StringHeight(H.District)),14.,8.);
            Wood.Rod(V(0,-152,Yard),V(0,152,Yard),4.6,L.Timber,8);
            Wood.Spun(V(0,0,A+194),18,{{-4.,11.,Tone(L.Timber,.7f)},{2.,18.,Tone(L.Timber,.8f)},{8.,37.,L.Timber},{12.,48.,L.Timber},{14.,48.,Tone(L.Timber,1.3f)}});
            Wood.Disc(V(0,0,A+208),V::UpVector,48.,Brick,18);
            Wood.Hoop(V(0,0,A+254),V::UpVector,53.,2.4,Honey,24,4);
            for(int J=0;J<6;++J)Wood.Rod(Step(J*Tau/6.)*47.+Z(A+208),Step(J*Tau/6.)*53.+Z(A+254),1.8,L.Timber,5);
            static constexpr uint32 Code[][2]={{0xffe9bd,0xe9574b},{0x2f62c4,0xffe9bd},{0xf7b733,0x2f3157}};
            for(int S:{-1,1})
            {
                const V Truck(0,S*146.,Yard),Belay(0,S*212.,A+9);
                Wood.Rod(Truck,Belay,.9,Pale,3);
                for(int J=0;J<3;++J)
                {
                    const V Hoist=FMath::Lerp(Truck,Belay,.04+.16*J),Fly(0,S*(52.-6.*J),-3.);
                    const int Flag=Silk.Mark();
                    // Both halves ride one wave, which grows towards the fly.
                    auto Seam=[&](double T,double Down){return Hoist+Fly*T+V(4.2*T*sin(5.4*T+1.7*J+S),0,-Down);};
                    for(int Half:{0,1})
                    {
                        const FPaint Bunt(Code[J][S>0?Half:1-Half]);
                        Silk.Band(4,[&](double T){return Seam(T,19.*Half+19.);},[&](double T){return Seam(T,19.*Half);},Tone(Bunt,.92f),Bunt);
                    }
                    Silk.Stir(Flag,[&](V P){return .012*FMath::Abs(P.Y-Hoist.Y);});
                }
            }
            const int Vane=Silk.Mark();
            const double Z0=A+479.;
            Silk.Rod(V(0,-42,Z0),V(0,42,Z0),1.7,FPaint(0xf2bb5c,0.f,0.f,.3f),3);
            Silk.Quad(V(0,34,Z0-10),V(0,60,Z0),V(0,34,Z0+10),V(0,34,Z0+10),L.Trim);
            Silk.Quad(V(0,-62,Z0-14),V(0,-34,Z0-5),V(0,-34,Z0+5),V(0,-62,Z0+14),L.Trim);
            Silk.Stir(Vane,[](V P){return .006*P.Y;});
        }
        else
        {
            // Semaphore. The two arms rock against each other on one pin.
            const double Y=Hand*.62*H.End;
            Wood.Rod(V(0,Y,A),V(0,Y,A+276),7.,Rail,10,.7);
            Wood.Globe(V(0,Y,A+280),V(9.),Honey,10);
            if(H.Unit==2)
            {
                // The other house flies the storm signals, a cone for wind and a ball for snow.
                const double Yard=A+262.;
                Wood.Rod(V(0,Y-66,Yard),V(0,Y+66,Yard),3.2,L.Timber,8);
                for(double S:{-1.,1.})
                {
                    const V Hook(0,Y+58.*S,Yard);
                    const int Signal=Silk.Mark();
                    Silk.Rod(Hook-Z(14),Hook,.9,Pale,3);
                    if(S<0.)Silk.Spun(Hook,14,{{-50.,0.,Tone(L.Trim,.6f)},{-50.,19.,Tone(L.Trim,.6f)},{-50.,19.,L.Trim},{-14.,1.5,L.Trim}});
                    else Silk.Globe(Hook-Z(31),V(17.),FPaint(0xe9574b),14);
                    Silk.Stir(Signal,[&](V P){return .007*FMath::Max(0.,Hook.Z-P.Z);});
                }
                break;
            }
            for(int S:{-1,1})
            {
                const V Pivot(S*8.,Y,A+240.),Along(0,.83,S*.55),Edge(0,-S*.55*8.5,.83*8.5);
                const int Arm=Silk.Mark();
                Silk.Quad(Pivot-Along*26.-Edge,Pivot+Along*62.-Edge,Pivot+Along*62.+Edge,Pivot-Along*26.+Edge,Pale);
                Silk.Quad(Pivot+Along*62.-Edge*1.2,Pivot+Along*96.-Edge*1.5,Pivot+Along*96.+Edge*1.5,Pivot+Along*62.+Edge*1.2,L.Cloth);
                Silk.Stir(Arm,[&](V P){return .0045*((P-Pivot)|Along);});
            }
        }
        break;
    case KoiKeepers:
        if(H.Hero())
        {
            // The ridge is a fish's back. Silk fins on cane rays, never quite still.
            auto Height=[](double T){return 7.+34.*FMath::Pow(FMath::Max(0.,sin(UE_DOUBLE_PI*FMath::Pow(T,.72))),.7);};
            auto Root=[&](double T){return V(0,H.End*(1.56*T-.78),A+8.);};
            auto Tip=[&](double T){return Root(T)+V(0,.42*Height(T),Height(T));};
            const FPaint Milk(0xfff0d0);
            int Fin=Silk.Mark();
            Silk.Band(28,Root,Tip,L.Trim,Milk);
            for(int J=0;J<=14;J+=2)Silk.Rod(Root(J/14.),Tip(J/14.)+Z(2),1.5,Honey,4);
            Silk.Stir(Fin,[&](V P){return .009*FMath::Max(0.,P.Z-A-8.);});
            const double Stern=H.End+16.;
            Fin=Silk.Mark();
            for(double S:{-1.,1.})
            {
                auto Heel=[&](double U){return V(0,Stern,A-14.+S*(20.-17.*U));};
                auto Sweep=[&](double U){return V(S*22.*U,Stern+164.-92.*U,A-14.+S*(128.-104.*U));};
                Silk.Band(10,Heel,Sweep,L.Trim,Milk);
                for(double U:{0.,.34,.67})Silk.Rod(Heel(U),Sweep(U),2.2,Honey,4,.4);
            }
            Silk.Stir(Fin,[&](V P){return .0052*FMath::Max(0.,P.Y-Stern);});
            // The other gable has the face. Gold eyes on the verge, two barbels.
            const V Bow(0,-1,0);
            for(double S:{-1.,1.})
            {
                const FBench Verge=Shop.Wood(Shop.F.Roof[S>0.?0:1][0]);
                const double X=S*.36*H.Reach;
                const V Eye(X,-H.End-7.,H.Skin(X)-20.);
                // One bulging lens of three enamels, each a step above the last.
                const FPaint Pupil(0x2a2238,.2f);
                Verge.Spun(Eye,Bow,24,{{0.,28.4,Tone(Milk,.7f)},{3.,28.,Milk},{5.4,21.6,Milk},{6.4,21.6,Tone(Honey,.8f)},{8.4,13.4,Honey},
                    {9.,13.4,Pupil},{10.4,0.,Pupil}});
                Verge.Disc(Eye+Bow*10.6+V(4,0,5),Bow,3.6,Pale,10);
                // Rooted in the same board as the eye, so both go with that quarter of the roof.
                const FBench Whisker=Shop.Silk(Shop.F.Roof[S>0.?0:1][0]);
                const int Barbel=Whisker.Mark();
                auto Curl=[&](double T){return V(S*(26.+62.*T),-H.End-9.-58.*sin(1.7*T),A-44.-34.*T+46.*T*T*T);};
                Whisker.Tube(8,6,[&](int J){return FKnot{Curl(J/8.),J<8?3.6-.34*J:0.};},L.Trim,L.Trim);
                Whisker.Stir(Barbel,[&](V P){return .008*(FMath::Abs(P.X)-26.);});
            }
        }
        else
        {
            // A tea umbrella for whoever minds the pond, red over jade and cream over blue.
            const V O(0,Hand*.6*H.End,A);
            const bool Red=H.Unit==1;
            Wood.Rod(O,O+Z(262),4.2,L.Timber,8);
            Umbrella(Wood,Silk,O+Z(206),148.,54.,12,FPaint(Red?0xd4392f:0xf6e3be,.7f),FPaint(Red?0xe2523a:0xf3b45e,.7f));
        }
        break;
    case Cooks:
        // Stove pipes, ranked like an organ on the great kitchen.
        for(int S:{-1,1})
        {
            if(!H.Hero() && S*Hand<0.)continue;
            for(int J=0;J<(H.Hero()?4:2);++J)
            {
                const V O(0,S*(70.+78.*J),A);
                const double Tall=(H.Hero()?272.:208.)-46.*J+(S>0?16.:0.);
                const FPaint Copper(J%2?0x74464a:0xc7703f,.42f,.5f);
                const FPaint Soot(0x1d161b,.9f),Bright=Tone(Copper,1.25f),Dull=Tone(Copper,.75f);
                Wood.Spun(O,12,{{-6.,23.,Tone(L.Timber,.8f)},{-1.,21.6,L.Timber},{7.,14.6,L.Timber},{18.,11.8,Tone(L.Timber,1.2f)},{18.,9.6,L.Timber}});
                Wood.Hoop(O+Z(.6*Tall),V::UpVector,11.2,2.,Honey,12,4);
                if(J%2)
                {
                    // Beaten round the bend in one length, and flared at the mouth.
                    const FKnot Bend[]={{O,10.5},{O+Z(.6*Tall),10.5},{O+Z(Tall-4.),10.5},{O+V(2.6,0,Tall+6.),10.5},{O+V(9.4,0,Tall+13.2),10.5},
                        {O+V(19,0,Tall+16.),10.5},{O+V(33,0,Tall+16.),11.2},{O+V(41,0,Tall+16.),13.},{O+V(46,0,Tall+16.),15.6}};
                    Wood.Tube(8,12,[&](int K){return Bend[K];},Dull,Bright);
                    Wood.Disc(O+V(38,0,Tall+16.),V::ForwardVector,12.,Soot,12);
                    continue;
                }
                // Open under a hat that keeps the rain off the soup.
                Wood.Spun(O,12,{{0.,10.5,Dull},{.6*Tall,10.5,Copper},{Tall-3.,10.5,Copper},{Tall-1.4,11.9,Bright},{Tall,11.4,Bright},{Tall,9.6,Soot},{Tall-9.,0.,Soot}});
                Wood.Spun(O+Z(Tall),16,{{16.,0.,Tone(Copper,.4f)},{11.,26.,Tone(Copper,.5f)},{11.,26.,Bright},{13.,26.2,Bright},{19.,15.,Copper},
                    {25.5,6.,Copper},{30.,0.,Bright}});
                for(double Y:{-8.,8.})Wood.Rod(O+V(0,Y,Tall-2),O+V(0,1.6*Y,Tall+13),1.2,L.Timber,4);
            }
        }
        break;
    case Dyers:
        if(H.Hero())
        {
            // A drying tower. Seven lengths of new colour turn over the whole beach.
            const double Y=.56*H.End,Rail0=A+426.;
            for(double X:{-64.,64.})
            {
                for(double S:{-1.,1.})
                {
                    Wood.Rod(V(X,S*Y,H.Skin(X)),V(X,S*Y,Rail0+26),4.6,FPaint(0xb98556,.8f),8,.7);
                    Wood.Rod(V(X,S*Y,A+186),V(X,S*(Y-74.),Rail0),2.4,L.Timber,5);
                }
                Wood.Rod(V(X,-Y-30,Rail0),V(X,Y+30,Rail0),3.8,FPaint(0xb98556,.8f),8);
            }
            // The lower ties pass through the ridge, which is what carries the tower.
            for(double S:{-1.,1.})
            {
                const double Sill=H.Skin(64.)+14.;
                Wood.Rod(V(-84,S*Y,Rail0+8),V(84,S*Y,Rail0+8),3.4,L.Timber,8);
                Wood.Rod(V(-64,S*Y,Sill),V(64,S*Y,Sill),3.4,L.Timber,8);
            }
            const int Cloths=Silk.Mark();
            for(int J=-3;J<=3;++J)
            {
                const double X=J%2?64.:-64.,Mid=J*Y*.27,Long=216.-15.*FMath::Abs(J);
                const FPaint Wet(Vats[(J+9)%6]);
                // The dye runs down as the cloth dries, and the cloth fills between its edges.
                Silk.Sheet(2,6,[&](double U,double W)
                {
                    const double T=1.-W;
                    return V(X+7.*sin(3.*T+J)+5.*T*sin(UE_DOUBLE_PI*U),Mid+FMath::Lerp(-24.,24.,U),Rail0-Long*T);
                },[&](double,double W){return Blend(Pale,Wet,float(FMath::Min(1.,.05+1.2*(1.-W))));});
            }
            Silk.Stir(Cloths,[&](V P){return .0038*FMath::Max(0.,Rail0-P.Z);});
        }
        else
        {
            const FPaint Canvas(Vats[(2*H.Unit)%6],.75f);
            Wood.Rod(V(0,0,A),V(0,0,A+262),6.5,Pale,10);
            Umbrella(Wood,Silk,V(0,0,A+206),172.,58.,14,Pale,Canvas);
        }
        break;
    case Kitewrights:
    {
        // Everything here streams the way the mill is facing.
        const V Wind=Silk.Turn.UnrotateVector(Step(2.51));
        const FPaint Red(0xe93845),Blue(0x2f7ea5),Saffron(0xf7b542);
        if(H.Hero())
        {
            // The kite post. Strings of lights are tied off below the reel.
            const V Reel(0,0,A+214.);
            Wood.Rod(V(0,0,A),Reel,8.5,Rail,10,.8);
            Cleat(Wood,V(0,0,StringHeight(H.District)),13.,7.);
            Wood.Rod(Reel-V(0,30,0),Reel+V(0,30,0),11.,Brick,12);
            // Cheeks with a rolled edge, finished on the side that faces the line as well.
            for(double S:{-1.,1.})Wood.Spun(Reel+V(0,S*24.,0),V(0,S,0),18,{{0.,10.,Tone(Honey,.6f)},{0.,20.5,Tone(Honey,.8f)},{2.5,22.4,Honey},
                {5.,20.5,Honey},{5.6,0.,Honey}});
            const V Across(-Wind.Y,Wind.X,0);
            const FPaint* const Wings[]={&Red,&Blue,&Saffron};
            for(int J=0;J<3;++J)
            {
                const V Head=Reel+Wind*(150.+95.*J)+Across*(150.*(J-1))+Z(330.+(J==1?170.:20.*J));
                const double R=62.-7.*J;
                int Line=Silk.Mark();
                const V Tied=Head+V(.3*R,0,-.8*R);
                Silk.Rod(Reel,Tied,.8,Pale,3);
                Silk.Stir(Line,[&](V P){return .85*(P-Reel).Size()/(Tied-Reel).Size();});
                Line=Silk.Mark();
                Kite(Silk,Head,R,*Wings[J]);
                Silk.Stir(Line,[&](V P){return .85+.0045*FMath::Max(0.,Tied.Z-P.Z);});
            }
        }
        else
        {
            const V Pole(0,Hand*.64*H.End,A);
            Wood.Rod(Pole,Pole+Z(252),4.6,L.Timber,8);
            Wood.Globe(Pole+Z(256),V(8.),Honey,10);
            const FBench Sock=Silk.Facing(atan2(Wind.Y,Wind.X),Pole+Z(236));
            const int Cloth=Sock.Mark();
            if(H.Unit==2)
            {
                // A centipede kite, one paper dish for each year that the house has flown it.
                auto Spine=[](int J){return V(12.+25.*J,0.,9.*sin(.8*J)-2.4*J);};
                const FPaint* const Dishes[]={&Red,&Pale,&Saffron,&Blue};
                for(int J=0;J<9;++J)
                {
                    const V O=Spine(J);
                    const double R=J?20.-J:26.;
                    Sock.Spun(O,V::ForwardVector,16,{{0.,R,Tone(*Dishes[J&3],.8f)},{.14*R,.55*R,*Dishes[J&3]},{.19*R,0.,*Dishes[J&3]}});
                    for(double S:{-1.,1.})Sock.Quad(O+V(0,S*R,-3),O+V(-6,S*(R+26.),-8),O+V(-6,S*(R+26.),-5),O+V(0,S*R,3),Honey);
                    if(J)Sock.Rod(Spine(J-1),O,.9,Pale,3);
                }
            }
            else
            {
                Sock.Hoop(V(9,0,0),V::ForwardVector,27.,1.8,Honey,18,4);
                // Five rings of cloth on one drooping sleeve. They meet at a seam, not at a corner.
                for(int J=0;J<5;++J)Sock.Sheet(12,2,[&](double U,double T)
                {
                    const double Along=J+T,Round=(27.-3.6*Along)*(1.+.012*Along*sin(3.*U*Tau+Along));
                    return V(9.+33.*Along,Round*cos(U*Tau),Round*sin(U*Tau)-2.6*Along*Along);
                },[&](double,double){return J%2?Pale:Red;});
            }
            Sock.Stir(Cloth,[](V P){return .0046*FMath::Max(0.,P.X-9.);});
        }
        break;
    }
    case Glassblowers:
        if(H.Hero())
        {
            // The great float, blown for the festival and set in a brass cradle over the mast.
            const double Heart=A+268.;
            Wood.Globe(V(0,0,Heart),V(60.),FPaint(0x5fe9dc,.14f,.2f,.62f),30);
            Wood.Hoop(V(0,0,A+20),V::UpVector,38.,4.,L.Timber,24,4);
            for(double Up:{-34.,0.,34.})
                Wood.Hoop(V(0,0,Heart+Up),V::UpVector,FMath::Sqrt(62.*62.-Up*Up),Up==0.?3.6:2.2,Honey,30,4);
            for(int J=0;J<6;++J)
            {
                // Each arm is one forged bow, sprung in at the waist and out round the glass.
                const V D=Step(J*Tau/6.);
                const V Path[]={D*40.+Z(H.Skin(40.*FMath::Abs(D.X))-4.),D*24.+Z(A+118),D*46.+Z(Heart-46),D*66.+Z(Heart),D*74.+Z(Heart+34)};
                Wood.Tube(12,6,[&](int K){return FKnot{Spline(Path,5,K/12.),K<12?3.8-.14*K:0.};},Tone(Honey,.7f),Honey);
            }
        }
        else for(int J:{-2,-1,1,2})
        {
            if(H.Unit==2)
            {
                // Pairs of raw crystal, bedded in the ridge no higher than a knee.
                for(double S:{-1.,1.})
                {
                    const double Tall=J%2?30.:21.;
                    const V Foot(0,J*.36*H.End+7.*S,A+6.),Neck=Foot+V(0,(S>0.?.42:.2)*S*Tall,S>0.?.7*Tall:Tall);
                    Crystal(Wood,Foot,Neck,8.2,FPaint(S>0.?0xffb3c4:0x9ff2e4,.18f,.16f,.45f));
                }
                continue;
            }
            // Net floats, cupped along the ridge.
            const double R=J%2?19.:14.;
            const V O(0,J*.36*H.End,A+R+9.);
            Wood.Globe(O,V(R),FPaint(J==1?0xb694ff:J%2?0x5fe9dc:0x6fb4ff,.14f,.2f,.5f),16);
            Wood.Hoop(O-Z(.35*R),V::UpVector,.96*R,2.,L.Timber,16,4);
        }
        break;
    default:
        if(H.Hero())
        {
            // A young moon standing on the ridge, with the mast's gold globe for a star.
            const V O(0,0,A+166.);
            constexpr double Tilt=.62,R=142.,Inner=121.,Shift=23.;
            const FPaint Gold(0xffdc8c,.4f,.3f,.42f),Shade=Tone(Gold,.7f);
            // The two circles cross at the horns, so each arc is measured from there.
            auto Rim=[&](double T,double X){const double B=Tilt+.386+(Tau-.772)*T;return O+V(X,R*cos(B),R*sin(B));};
            auto Hollow=[&](double T,double X)
            {
                const double B=Tilt+.457+(Tau-.914)*T;
                return O+V(X,Shift*cos(Tilt)+Inner*cos(B),Shift*sin(Tilt)+Inner*sin(B));
            };
            // Full in the cheek and thin at the horns, with a single light across it.
            Wood.Sheet(10,44,[&](double U,double T)
            {
                const double Horn=FMath::Clamp(T,.001,.999);
                const double Deep=7.4*FMath::Sqrt(sin(UE_DOUBLE_PI*Horn))*sin(U*Tau);
                return FMath::Lerp(Rim(Horn,-Deep),Hollow(Horn,-Deep),.5-.5*cos(U*Tau));
            },[&](double U,double){return Blend(Gold,Shade,float(.5-.5*cos(U*Tau)));});
            for(double S:{-1.,1.})Wood.Rod(V(0,S*96.,A+4),V(0,S*70.,A+46),4.,L.Timber,8);
            for(int J=0;J<3;++J)
            {
                const int Star=Silk.Mark();
                const V Hook=Hollow(.03+.04*J,0.),Eye=Hook-Z(J==1?66.:40.-5.*J);
                const FPaint Lit(0xffe6a8,0.f,0.f,.9f);
                const double Ray=16.-3.*J;
                Silk.Rod(Eye,Hook,.7,Pale,3);
                Silk.Quad(Eye-V(0,Ray,0),Eye-Z(.3*Ray),Eye+V(0,Ray,0),Eye+Z(.3*Ray),Lit);
                Silk.Quad(Eye-Z(Ray),Eye+V(0,.3*Ray,0),Eye+Z(Ray),Eye-V(0,.3*Ray,0),Lit);
                Silk.Stir(Star,[&](V P){return .006*FMath::Max(0.,Hook.Z-P.Z);});
            }
        }
        else for(int J:{-3,-2,-1,1,2,3})
        {
            // A month along the ridge, new moon to new moon. The mast's gold globe is the full one.
            const V O(0,J*.25*H.End,A+58.);
            const FPaint Bright(0xffe3a0,.4f,.1f,.6f),Dark=Tone(L.Tile,.8f);
            Wood.Rod(O-Z(52),O-Z(17),2.4,Honey,6);
            Wood.Hoop(O,V::ForwardVector,19.,2.4,Honey,22,4);
            for(double S:{-1.,1.})
            {
                Wood.Disc(O+V(S*1.2,0,0),V(S,0,0),18.,FMath::Abs(J)==3?Dark:Bright,22);
                if(FMath::Abs(J)==2)Wood.Disc(O+V(S*2.,(J>0?-6.:6.),0),V(S,0,0),13.,Dark,18);
            }
        }
    }
}

// An awning is fifteen lanes wide. T runs along the wall from -1 to 1, and the
// result is how much of the full reach a guild gives that part of it.
static double AwningCut(int District,double T,int Lane)
{
    switch(District)
    {
    case Pilots:return .64+.36*T*T;                                        // a jib, hollow in the leech
    case KoiKeepers:return FMath::Sqrt(1.-.62*T*T);                        // a hand fan
    case Dyers:return Lane%2?.84:1.;                                       // separate lengths
    case Glassblowers:return .8+.2*FMath::Abs(cos(2.5*UE_DOUBLE_PI*T));    // petals
    case Moonwatchers:return .54+.46*T*T;                                  // a crescent
    default:return 1.;
    }
}

// The street canopy. Every one has the reach and head clearance of a market
// awning. The cut of the front edge and the dyeing are the guild's own.
static void Canopy(const FShop& Shop)
{
    static constexpr uint32 Melt[]={0x54dfd2,0x6aa9ff,0xab8cf5,0xb9f5e4};
    constexpr int Lanes=15,Folds=3;
    constexpr double Out=221.,Drop=45.;
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const FBench Wood=Shop.Wood(Shop.F.Awning),Silk=Shop.Silk(Shop.F.Awning);
    const double Half=.89*H.Width,High=H.Top-3.;
    auto On=[&](double T,double S,int Lane)
    {
        const double Reach=S*AwningCut(H.District,T,Lane);
        return V(H.Depth+2.+Out*Reach,Half*T,High-Drop*Reach-6.*sin(UE_DOUBLE_PI*S));
    };
    // Three guilds piece their cloth in folds of different colours. The rest is dyed in the
    // length and shades from the wall to the hem without a break.
    const bool Pieced=H.District==Pilots || H.District==Kitewrights || H.District==Glassblowers;
    const bool Curved=H.District==Lanternwrights || H.District==Cooks || H.District==KoiKeepers;
    for(int J=0;J<Lanes;++J)
    {
        const double A=2.*J/Lanes-1.,B=2.*(J+1)/Lanes-1.;
        // The great hall has an even stripe, the third house a wide one.
        const FPaint& Stripe=(H.Unit==2?J%3==1:J%2==1)?Pale:L.Cloth;
        auto Tint=[&](int Fold,double S)->FPaint
        {
            switch(H.District)
            {
            case Pilots:return Fold==Folds-1?L.Cloth:Pale;
            case KoiKeepers:return J%2?L.Cloth:Blend(L.Cloth,Pale,.35f);
            case Cooks:return J%4==2?L.Trim:Stripe;
            case Dyers:return Blend(Pale,FPaint(Vats[J%6]),float(.2+.8*S));
            case Kitewrights:return Fold%2?Pale:L.Cloth;
            case Glassblowers:return FPaint(Melt[(J+Fold)%4],0.f,0.f,.22f);
            case Moonwatchers:return Blend(L.Tile,L.Cloth,float(.2+.7*S));
            default:return Stripe;
            }
        };
        // Each lane fills a little between its seams.
        auto Cloth=[&](double U,double S){return On(FMath::Lerp(A,B,U),S,J)+Z(2.8*sin(UE_DOUBLE_PI*U)*sin(.5*UE_DOUBLE_PI*S));};
        for(int I=0;I<(Pieced?Folds:1);++I)
        {
            const double S0=Pieced?I/double(Folds):0.,S1=Pieced?(I+1.)/Folds:1.;
            const int K=Silk.Mark(),Rows=Pieced?2:5;
            Silk.Sheet(2,Rows,[&](double U,double T){return Cloth(U,FMath::Lerp(S1,S0,T));},[&](double,double T)
            {
                const double S=FMath::Lerp(S1,S0,T);
                return Tone(Tint(I,S),float(.78+.22*S));
            });
            for(int Q=K;Q<Silk.Mark();++Q)Silk.M.UV[Q].X=.13*sin(UE_DOUBLE_PI*FMath::Lerp(S1,S0,((Q-K)/3)/double(Rows)));
        }
        // A short fringe, still half a metre over the tallest hat. Its lower edge takes the
        // wind and its upper edge is sewn down.
        const FPaint Hem=H.District==Moonwatchers?Honey:Tone(Tint(Folds-1,1.),.92f);
        auto Fringe=[&](double U)
        {
            if(H.District==Moonwatchers)return 10.;
            return Curved?8.+11.*FMath::Pow(FMath::Max(0.,sin(UE_DOUBLE_PI*U)),.6):19.;
        };
        const int K=Silk.Mark(),Cuts=Curved?6:2;
        Silk.Band(Cuts,[&](double U){return Cloth(U,1.)-Z(Fringe(U));},[&](double U){return Cloth(U,1.);},Tone(Hem,.84f),Hem);
        for(int Q=K;Q<Silk.Mark();++Q)Silk.M.UV[Q].X=Q-K>Cuts?0.:.0158*Fringe((Q-K)/double(Cuts));
    }
    // Cantilevered from the plate and the corner posts, so there is nothing to walk into below.
    for(double T:{-.96,-.5,0.,.5,.96})
        Wood.Rod(V(H.Depth,Half*T,High-5.),On(T,1.,0)-Z(3.5),3.4,L.Timber,6);
    if(H.District!=Dyers)for(int J=0;J<10;++J)
        Wood.Rod(On(.2*J-1.,1.,0)-Z(3),On(.2*J-.8,1.,0)-Z(3),3.4,J%2?L.Trim:L.Timber,6);
    else Wood.Rod(On(-1.,1.,0)-Z(3),On(1.,1.,0)-Z(3),3.8,FPaint(0xc79a58,.7f),8);
    for(double S:{-1.,1.})
    {
        Wood.Rod(V(H.Depth+4.,S*(H.Width-12.),High-114.),On(S*.94,.9,0)-Z(6),5.4,Brick,8);
        Hang(Silk,H,On(S*.7,.94,0)-Z(5),14.,S>0.);
    }
}

// A ship's wheel, flat to a wall. O is the middle of its rim. The eight spokes are
// turned, and each has a grip outside the rim.
static void Helm(const FBench& Face,V O,double R,const FPaint& Rim,const FPaint& Wood)
{
    const V Out=V::ForwardVector;
    const double S=R/45.;
    const FPaint Grip=Tone(Wood,1.3f);
    Face.Hoop(O,Out,R,4.6*S,Rim,32,6);
    for(int J=0;J<8;++J)
    {
        const V Spoke(0,cos(.125*Tau*J),sin(.125*Tau*J));
        Face.Spun(O-Out*S+Spoke*(3.*S),Spoke,7,{{0.,2.5*S,Wood},{16.*S,3.6*S,Wood},{31.*S,2.5*S,Wood},{41.*S,2.6*S,Wood},{45.*S,2.*S,Wood},
            {48.5*S,3.3*S,Grip},{54.*S,2.8*S,Grip},{57.*S,0.,Wood}});
    }
    Face.Spun(O-Out*(6.*S),Out,18,{{0.,11.*S,Tone(Honey,.6f)},{8.*S,11.4*S,Honey},{10.6*S,10.*S,Honey},{11.4*S,5.6*S,Honey},{14.4*S,4.6*S,Honey},{15.6*S,0.,Honey}});
}

// The working wall opposite the loot. The bench looks into the room from the
// middle of the wall. Everything here is fixed to the wall and leaves with it. The
// guild's own craft is shown in the great hall. The second house on a square keeps a
// wall of drawers and the third a hanging, so a player knows which door this was.
static void TradeWall(const FBench& Side,const FHall& H,const FLook& L)
{
    const V In=V::ForwardVector;
    const FPaint Lit(0xffb765,.5f,0.f,.4f);
    if(H.Unit==1)
    {
        Side.Quad(V(2.5,-113,100),V(2.5,113,100),V(2.5,113,211),V(2.5,-113,211),Tone(L.Timber,.95f),Tone(L.Timber,.6f));
        for(int Row=0;Row<4;++Row)for(int J=0;J<7;++J)
        {
            const double Y=31.5*(J-3),Up=115.+27.*Row;
            const FPaint Drawer=(J*3+Row*5)%7==0?L.Trim:(J+Row)%2?L.Skirt:Blend(L.Skirt,Pale,.28f);
            Side.Quad(V(5,Y-14,Up-11.5),V(5,Y+14,Up-11.5),V(5,Y+14,Up+11.5),V(5,Y-14,Up+11.5),Drawer,Tone(Drawer,.78f));
            Side.Spun(V(5.2,Y,Up),In,8,{{-.4,2.5,Tone(Honey,.6f)},{1.5,3.4,Honey},{3.1,0.,Tone(Honey,1.15f)}});
        }
        for(double Up:{100.,211.})Lath(Side,V(1,-115,Up),V(1,115,Up),3.,6.,L.Trim);
        Side.Box(V(11,0,215),V(11,115,2.4),Brick,2);
        for(int J:{-1,0,1})Ware(Side,H,L,V(12,72*J,217.4),13.,J+2);
        return;
    }
    if(H.Unit==2)
    {
        // Rougher than lime, like the bolts, or UNightFacade would plaster it.
        const FPaint Weave(Blend(Pale,L.Cloth,.14f).Color,.95f);
        // It hangs in one soft fold to each point of its hem. A cut lies halfway up either side
        // of every fold, where the light on it changes most, and all cuts are in one plane.
        constexpr double Pleat=25.3;
        auto Fall=[](double Up){return 1.4*(214.-Up)/116.;};
        auto Hung=[&](double X,double Y,double Up){return V(X+Fall(Up)*(1.+sin(Tau*Y/Pleat)),Y,Up);};
        auto Drape=[&](double X,int Points,double Low,double High,int Rows,const FPaint& Dyed)
        {
            const double Half=.5*Points*Pleat;
            Side.Sheet(2*Points,Rows,[&](double U,double T){return Hung(X,FMath::Lerp(-Half,Half,U),FMath::Lerp(Low,High,T));},
                [&](double,double T){return Tone(Dyed,float(1.04-.24*(FMath::Lerp(Low,High,T)-98.)/116.));});
        };
        // The pole has a turned knob at either end.
        Side.Spun(V(6,-91,215),V::RightVector,10,{{0.,0.,Honey},{.8,3.8,Honey},{4.4,5.2,Honey},{8.,3.6,Tone(Honey,.8f)},{8.,3.6,L.Timber},
            {174.,3.6,L.Timber},{174.,3.6,Tone(Honey,.8f)},{177.6,5.2,Honey},{181.2,3.8,Honey},{182.,0.,Honey}});
        Drape(3.6,6,98.,214.,2,L.Cloth);
        Drape(4.4,5,110.,214.,2,Weave);
        for(double Up:{116.,206.})Drape(4.9,5,Up-2.2,Up+2.2,1,L.Trim);
        for(int J=0;J<6;++J)
        {
            // The points of the hem are cut from the same folds.
            const V Tip=Hung(3.6,Pleat*(J-2.5),86.),Left=Hung(3.6,Pleat*(J-3),98.),Right=Hung(3.6,Pleat*(J-2),98.);
            Side.Quad(Tip,Right,Left,Left,J%2?L.Trim:L.Cloth);
        }
        Emblem(Side,H,L,V(5.2,0,161),36.);
        for(int S:{-1,1})
        {
            Side.Ledge(V(13,S*104,138),V(13,15,2.4),Brick);
            Ware(Side,H,L,V(13,S*104,140.4),15.,S+2);
        }
        return;
    }
    switch(H.District)
    {
    case Lanternwrights:
        // Painted papers pinned over a light table.
        for(int J=-1;J<=1;++J)for(int I:{0,1})
        {
            const V O(5,58.*J,112.+62.*I);
            const FPaint Sheet=Blend(Lit,L.Cloth,.24f*((J+I+2)%3));
            Side.Quad(O+V(0,-24,-26),O+V(0,24,-26),O+V(0,24,26),O+V(0,-24,26),Sheet,Tone(Sheet,.7f));
            Lath(Side,O+V(-1,-29,28),O+V(-1,29,28),2.6,5.,L.Timber);
        }
        break;
    case Pilots:
        // The chart of the shoals, and the wheel of a boat that found them.
        Side.Quad(V(3,-112,92),V(3,112,92),V(3,112,212),V(3,-112,212),Blend(Pale,L.Tile,.12f),Pale);
        Helm(Side,V(18,0,152),45.,Brick,L.Timber);
        break;
    case KoiKeepers:
        // A hanging scroll with the tea things either side.
        Side.Quad(V(4,-36,96),V(4,36,96),V(4,36,214),V(4,-36,214),Pale,L.Plaster);
        for(double Up:{96.,214.})Side.Spun(V(5,-45,Up),V::RightVector,10,{{0.,0.,L.Trim},{.7,3.6,L.Trim},{4.,4.8,L.Trim},{6.6,3.4,L.Trim},
            {6.6,3.4,L.Timber},{83.4,3.4,L.Timber},{83.4,3.4,L.Trim},{86.,4.8,L.Trim},{89.3,3.6,L.Trim},{90.,0.,L.Trim}});
        Emblem(Side,H,L,V(5,0,162),28.);
        for(int S:{-1,1})
        {
            Side.Ledge(V(15,S*88,118),V(15,36,2.6),Brick);
            for(int J:{-1,1})Ware(Side,H,L,V(16,S*88+J*17,121),13.,J+S+2);
        }
        break;
    case Cooks:
    {
        // A tiled hood for the range below, with copper hung within reach.
        const double Roof=H.Top-2.;
        const V Rim[]={V(0,-72,152),V(36,-72,152),V(36,72,152),V(0,72,152)};
        const V Neck[]={V(0,-30,Roof),V(12,-30,Roof),V(12,30,Roof),V(0,30,Roof)};
        for(int J=0;J<3;++J)Side.Quad(Rim[J],Rim[J+1],Neck[J+1],Neck[J],Tone(L.Skirt,J==1?1.f:.8f),Tone(L.Skirt,.55f));
        // The brass rim is at the height of a face, so its front is a full round.
        Side.Ledge(V(17,0,150),V(20,75,4),Honey);
        for(int S:{-1,1})
        {
            Lath(Side,V(1,S*78,206),V(1,S*128,206),2.4,5.,L.Timber);
            for(int J:{0,1})
            {
                // Hung by the handle, so that the room sees into the pan.
                const double Y=S*(89.+27.*J),R=10.+3.*J;
                const FPaint Pan(0xc7703f,.34f,.6f);
                Side.Spun(V(3,Y,164),In,18,{{0.,.8*R,Tone(Pan,.6f)},{5.,R,Pan},{5.8,1.05*R,Tone(Pan,1.3f)},{5.6,.95*R,Tone(Pan,1.2f)},{2.2,.78*R,Tone(Pan,.7f)},
                    {1.6,0.,Tone(Pan,.9f)}});
                Lath(Side,V(4,Y,174),V(4,Y,204),1.5,3.,L.Timber);
            }
        }
        break;
    }
    case Dyers:
        // Bolts racked by colour in a pyramid.
        for(int Row=0;Row<3;++Row)for(int J=0;J<4-Row;++J)
        {
            const V O(2,29.*(J-.5*(3-Row)),114.+25.*Row);
            Bolt(Side,O,In,28.4,14.,FPaint(Vats[(J+2*Row)%6]),UE_DOUBLE_PI+.6*(J-1)+.4*Row,15);
        }
        Side.Ledge(V(15,0,97),V(16,68,2.6),Brick);
        break;
    case Kitewrights:
        // Three finished kites, flat to the wall.
        for(int J=-1;J<=1;++J)
        {
            const double R=J?30.:42.;
            const V O(6,74.*J,J?166.:158.);
            const FPaint Wing(J?0x2f7ea5:0xe93845);
            for(double E:{-1.,1.})KiteHalf(Side,O-Z(1.2*R),O+Z(R),O+In*8.,O+V(0,E*R,.2*R),4.,E<0.?Wing:Pale,3);
            Lath(Side,O-Z(1.2*R),O+Z(R),1.4,9.,L.Timber);
        }
        break;
    case Glassblowers:
        // Finished glass on two shelves, lit from behind.
        Side.Quad(V(2,-104,98),V(2,104,98),V(2,104,208),V(2,-104,208),FPaint(0x86f2e6,.6f,0.f,.34f),FPaint(0x5d6fd6,.6f,0.f,.2f));
        for(int Row:{0,1})
        {
            Side.Ledge(V(14,0,108+52*Row),V(14,108,2.4),L.Timber);
            for(int J=0;J<4-Row;++J)Ware(Side,H,L,V(15,52.*(J-.5*(3-Row)),110.4+52*Row),17.-3.*(J%2),J+Row);
        }
        break;
    default:
        // The star clock. Two brass rings and the planets due tonight.
        Side.Spun(V(3,0,156),In,36,{{0.,64.,Tone(L.Tile,.5f)},{.3,0.,Tone(L.Tile,.95f)}});
        for(double R:{60.,36.})Side.Halo(V(5,0,156),In,R,2.4,2.2,Honey,36);
        Side.Globe(V(7,0,156),V(6,13,13),Lit,16);
        for(int J=0;J<4;++J)
        {
            const double A=1.3+2.1*J,R=J%2?60.:36.;
            Side.Globe(V(8,R*cos(A),156+R*sin(A)),V(7.),J%2?L.Cloth:L.Trim,10);
        }
    }
}

// The mouth of an oven, in the plane of the wall it is cut through. Its jambs lean in a little
// and carry a round arch.
struct FMouth
{
    static constexpr int Cuts=14;
    static constexpr double Splay=1.12;     // how much wider it is at the sill than under the arch
    double Half,Low,Spring,Crown;

    // Round the edge, from the foot of one jamb (0) over the crown to the foot of the other (1).
    // Grow is how far outside the edge that is.
    V At(double A,double Grow,double X) const
    {
        const double Way=FMath::Clamp(A,0.,1.)*Cuts,Turn=UE_DOUBLE_PI*FMath::Clamp((Way-1.)/(Cuts-2),0.,1.);
        const double Down=FMath::Max3(0.,1.-Way,Way-(Cuts-1.)),Rise=Crown-Spring;
        const V Out=V(0,-cos(Turn)*Rise,sin(Turn)*Half).GetSafeNormal();
        return V(X,-cos(Turn)*Half*FMath::Lerp(1.,Splay,Down),FMath::Lerp(Spring,Low,Down)+Rise*sin(Turn))+Out*Grow;
    }
};

// A moulding bent round such a mouth, from its inner edge to its outer one. Each place on its
// section gives the way out from the opening (Y) and out of the wall (Z).
static void Surround(const FBench& Face,const FMouth& Mouth,std::initializer_list<V> Section,const FPaint& Paint)
{
    const int Rows=int(Section.size())-1;
    Face.Sheet(FMouth::Cuts,Rows,[&](double A,double T)
    {
        const V Q=Spline(Section.begin(),Rows+1,T);
        return Mouth.At(A,Q.Y,Q.Z);
    },[&](double,double T){return Tone(Paint,float(.62+.5*sin(UE_DOUBLE_PI*T)));});
}

// The fire in such a mouth, from its Back to the Front of the wall. The back glows hottest low
// down, embers are banked up against it, and two rows of coals lie on them with a few short
// flames between. A deep one has a lining, black in front and as red behind as the back is.
static void Embers(const FBench& Face,const FMouth& Mouth,double Back,double Front,int Coals,int Licks,float Heat)
{
    const FPaint Hot(0xff7a2c,.6f,0.f,1.1f*Heat),Dim(0xc23a20,.6f,0.f,.3f*Heat),Quick(0xffc25c,.5f,0.f,.3f+1.1f*Heat),Crust(0x2b1a1e,.95f);
    const double Tall=Mouth.Crown-Mouth.Low,Deep=Front-Back;
    auto Rear=[&](double A,double T)
    {
        const V Edge=Mouth.At(A,0.,Back);
        return V(Back,Edge.Y,FMath::Lerp(Mouth.Low,Edge.Z,T));
    };
    auto Glow=[&](double A,double T){return Blend(Hot,Dim,float((Rear(A,T).Z-Mouth.Low)/Tall));};
    Face.Sheet(FMouth::Cuts,1,Rear,Glow);
    if(Deep>6.)Face.Sheet(FMouth::Cuts,1,[&](double A,double T){return Mouth.At(A,0.,FMath::Lerp(Back,Front,T));},
        [&](double A,double T){return Blend(Tone(Glow(A,1.),.8f),Crust,float(.9*T));});
    // The bank rises from the sill (0) to the back (1), and is flat where it meets the jambs.
    auto Bank=[&](double A,double T)
    {
        const double Side=2.*A-1.,Full=1.-Side*Side*Side*Side;
        return V(Back+.75*Deep*(1.-T),Side*FMouth::Splay*Mouth.Half,Mouth.Low+.3+.12*Tall*Full*sin(UE_DOUBLE_HALF_PI*T));
    };
    Face.Sheet(8,2,Bank,[&](double A,double T){return Blend(Dim,Blend(Hot,Quick,float(.5+.5*sin(19.*A+5.*T))),float(.2+.8*T));});
    for(int J=0;J<Coals;++J)
    {
        // Light gets out from under every one of them, and one in three has burnt through.
        const double Own=sin(5.1*J+1.3),R=.13*Mouth.Half*(1.+.2*Own);
        const V Seat=Bank(.5+.93*((J+.5)/Coals-.5),J%2?.62:.26)+Z(.3*R);
        const FPaint Top=J%3==1?Blend(Hot,Dim,.6f):Crust;
        Face.Spun(Seat,V(.3*Own,.4*cos(3.7*J),1.).GetSafeNormal(),6,{{-.5*R,.7*R,Quick},{.1*R,R,Blend(Hot,Top,.5f)},{.55*R,.66*R,Top},{.78*R,0.,Top}});
    }
    for(int J=0;J<Licks;++J)
    {
        // The tallest stand in the middle, and each flicks over its own way. A flame is broad low
        // down and drawn out to a point, and cools towards that and towards both edges.
        const double Side=(2.*J+1.)/Licks-1.,Short=J%2?.76:1.,High=Tall*(.62-.24*Side*Side)*Short,Broad=.15*Mouth.Half*Short;
        const V Foot=Bank(.5+.36*Side,J%2?.7:.45);
        Face.Sheet(2,6,[&](double A,double T)
        {
            const double Across=2.*A-1.,Full=FMath::Pow(FMath::Max(0.,sin(UE_DOUBLE_PI*FMath::Pow(T,.55))),1.1);
            return Foot+V(.5*Broad*Full*(1.-Across*Across),.17*High*T*sin(3.6*T+1.9*J)+Across*Broad*Full,High*T);
        },[&](double A,double T){return Blend(Quick,Hot,float(FMath::Max(T,.7*FMath::Abs(2.*A-1.))));});
    }
}

// A cook's range or a glassblower's furnace, without the slab on top. The mouth is cut out of
// its front board, is as deep as a palm and has a brass moulding bent round it.
static void Furnace(const FBench& Side,const FLook& L,double Up)
{
    constexpr double Front=41.,Back=28.;
    const double Lintel=Up-24.;
    const FMouth Mouth{30.,20.,FMath::Lerp(20.,Lintel,.42),Lintel};
    const FPaint Coat=Tone(L.Skirt,.85f);
    const int K=Side.Mark(),Foot=4,Key=Foot+FMouth::Cuts/2,Last=Foot+FMouth::Cuts;
    for(const V& Corner:{V(Front,-63,-2),V(Front,63,-2),V(Front,63,Up-6),V(Front,-63,Up-6)})Side.Vertex(Corner,V::ForwardVector,Coat);
    // Years of smoke have gone up the face of it.
    for(int J=0;J<=FMouth::Cuts;++J)
        Side.Vertex(Mouth.At(J/double(FMouth::Cuts),0.,Front),V::ForwardVector,Tone(Coat,J%FMouth::Cuts?.55f:.85f));
    auto Fan=[&](int A,int B,int D){Side.M.Tri(K+A,K+D,K+B);};
    Fan(0,1,Last);
    Fan(0,Last,Foot);
    Fan(0,Foot,3);
    for(int J=Foot;J<Last;++J)Fan(J<Key?3:2,J,J+1);
    Fan(3,Key,2);
    Fan(2,Last,1);
    Side.Box(V(21,0,.5*Up-4),V(20,63,.5*Up-2),Coat,1|16|32);
    Embers(Side,Mouth,Back,Front,9,5,1.f);
    Side.Ledge(V(37.4,0,18.4),V(6.6,41,2),Slate);
    // The inner edge of the brass laps over the lining, so no dark line shows between them.
    Surround(Side,Mouth,{V(0,-.6,37.),V(0,-.1,42.2),V(0,2.7,43.2),V(0,4.9,42.3),V(0,5.9,40.)},Honey);
}

// The guild's own workplace below that display. It is waist high and solid to the
// counter, and as the only loose furniture it breaks long before a wall does.
static void Workbench(const FBench& Side,const FHall& H,const FLook& L)
{
    const double Up=H.Counter();
    const bool Hearth=H.District==Cooks || H.District==Glassblowers;
    if(Hearth)Furnace(Side,L,Up);
    else Side.Box(V(21,0,.5*Up-4),V(20,63,.5*Up-2),Tone(L.Timber,1.25f),32);
    Side.Ledge(V(22,0,Up-3),V(22,66,3),Hearth?Slate:Brick);
    if(!Hearth)for(int J:{-1,0,1})
    {
        Side.Quad(V(41.5,40*J-17,12),V(41.5,40*J+17,12),V(41.5,40*J+17,Up-14),V(41.5,40*J-17,Up-14),Tone(L.Skirt,.8f),L.Skirt);
        Side.Spun(V(41.5,40*J,Up-26),V::ForwardVector,9,{{0.,2.6,Tone(Honey,.6f)},{1.5,3.6,Honey},{3.2,0.,Honey}});
    }
    if(H.District==Dyers)
    {
        // A full vat, with two lengths left dripping over its edge. The bolt rack
        // hangs too low for anything to stand here.
        const FPaint Wet(Vats[(2*H.Unit)%6],.25f),Damp=Blend(Wet,Pale,.4f);
        Side.Quad(V(6,-56,Up+.4),V(38,-56,Up+.4),V(38,56,Up+.4),V(6,56,Up+.4),Wet,Tone(Wet,.8f));
        for(int J:{-1,1})
        {
            // It rolls over the edge, then hangs with a slight sway in it.
            const double Y=36*J;
            const V Over[]={V(46.4,0,Up-38),V(45.2,0,Up-20),V(45.6,0,Up-4),V(42.6,0,Up+1),V(33,0,Up+.9)};
            Side.Sheet(1,8,[&](double U,double T){return Spline(Over,5,T)+V(0,Y+FMath::Lerp(-9.,9.,U),0);},
                [&](double,double T){return Blend(Wet,Damp,float(FMath::Min(1.,1.4*T)));});
        }
        return;
    }
    for(int J:{-1,0,1})Ware(Side,H,L,V(J?20:15,42*J,Up),J?13.:11.,J+H.Unit+2);
}

// Flowers for a window box. The box is nailed to the wall, so these are too.
static void Posy(const FBench& Face,V P,double S,int K)
{
    const FPaint Green(K%2?0x2c7a50:0x4c9650,.92f),Petal(K%2?0xf2668b:0xffc24a,.8f,0.f,.05f),Eye(K%2?0xffe08a:0xb8502f,.8f,0.f,.05f);
    // A dark heart, and leaves that fan out of it. The outer ones lie over the edge of the box.
    Face.Globe(P,V(.6*S,1.05*S,.6*S),Tone(Green,.45f),6);
    for(int J=0;J<7;++J)
    {
        // Three cuts are enough for a blade the length of a hand. It droops more the farther out it leans.
        const double A=.5*(J-3),Long=(J%2?1.5:1.3)*S;
        Leaf(Face,P+V(.2*S,.35*S*sin(A),.1*S),P+V((J%2?.55:.8)*S,Long*sin(A),.85*Long*cos(A)),.3*S,.2*S,Green,Tone(Green,.7f),
            .55,3,0.,.8,.16*sin(A));
    }
    for(int J=0;J<3;++J)
    {
        const double A=2.1*J+K;
        const V Up=V(.45+.3*cos(A),.75*sin(A),.9).GetSafeNormal(),Bloom=P+Up*V(.95,1.4,1.05)*S;
        Face.Rod(P,Bloom,.03*S,Green,3);
        Blossom(Face,Bloom,Up,.46*S,Petal,Eye);
    }
}

// A case waiting for the boat, with its mooring line coiled on the lid. The case
// fills its collider from the ground to the lid.
static void Cargo(const FBench& Wood,const FHall& H,const FLook& L)
{
    Wood.Box(V(0,0,39),V(65,50,41),L.Skirt,32);
    Wood.Box(V(0,0,6),V(68,53,6),L.Timber,32);
    Wood.Box(V(0,0,81),V(69,54,5),L.Timber);
    for(int J:{-1,1})Wood.Box(V(41*J,0,44),V(6,52.5,32),L.Trim,16|32);
    // It is one line. From an end tucked in at the top it winds down three times about the
    // hollow, each turn a little outside the last, and runs out over the lid.
    const FPaint Hemp(0xd9b98a,.9f);
    constexpr int Round=16,Knots=3*Round+5;
    Wood.Tube(Knots,5,[&](int J)
    {
        const double Way=(J<Knots?J:J-.5)/double(Round),Loose=FMath::Max(0.,Way-2.95),A=Tau*(Way-.25);
        // The last turn has come down to the lid, so it has to lie beside the one before it.
        const double Out=(J?26.:22.)+2.6*Way+3.2*FMath::Max(0.,Way-1.5)+130.*Loose*Loose,Up=J?FMath::Max(89.7,103.-6.2*Way):99.;
        return FKnot{V(-14.+Out*cos(A),4.+Out*sin(A),Up),J==0?1.5:J<Knots?3.8:0.};
    },Tone(Hemp,1.08f),Tone(Hemp,.86f));
    Emblem(Wood,H,L,V(65.5,0,44),22.);
}

// The lane between the doors. Everything a player could touch is flat to a wall
// or underfoot, or is the one solid workbench. The timberwork springs overhead
// from 2.5 metres up, and each half of it is one piece with its half of the loft.
static void Arcade(const FShop& Shop)
{
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const double X0=H.Depth-30.,X1=H.Depth-.5,Y0=H.Width-28.,Beam=H.Top-31.;
    const FPaint Shade=Tone(L.Plaster,.8f),Boarding=Tone(Blend(L.Timber,Brick,.5f),.8f);
    const FBench Ground=Shop.Wood(Shop.F.Ground);
    for(int J=0;J<11;++J)
    {
        static constexpr uint32 Plank[]={0xbc7454,0xaa6349,0xb56c4e};
        const double A=Y0*(2.*J/11.-1.),B=Y0*(2.*(J+1)/11.-1.);
        Ground.Quad(V(H.Depth,A,1.1),V(H.Depth,B,1.1),V(-H.Depth,B,1.1),V(-H.Depth,A,1.1),FPaint(Plank[J*2%3],.74f));
    }
    const double Mat=.74*H.Depth;
    Ground.Quad(V(Mat,-84,1.7),V(Mat,84,1.7),V(-Mat,84,1.7),V(-Mat,-84,1.7),Tone(L.Cloth,.62f));
    for(int S:{-1,1})Ground.Quad(V(Mat,S*76-3,2.1),V(Mat,S*76+3,2.1),V(-Mat,S*76+3,2.1),V(-Mat,S*76-3,2.1),Honey);
    // One wheel in the middle of the runner, or bars, lozenges, or a string of beads.
    auto Woven=[&](double X,double Long,double Wide,double Up,const FPaint& Wool)
    {
        Ground.Quad(V(X+Long,0,Up),V(X,Wide,Up),V(X-Long,0,Up),V(X,-Wide,Up),Wool);
    };
    const FPaint Ground0=Tone(L.Tile,.8f);
    switch(H.Unit&3)
    {
    case 1:
        for(int J=-3;J<=3;++J)
        {
            const double Bar=.29*J*Mat,Half=J%2?6.:14.;
            Ground.Quad(V(Bar+Half,-70,2.1),V(Bar+Half,70,2.1),V(Bar-Half,70,2.1),V(Bar-Half,-70,2.1),J%2?Honey:Ground0);
        }
        break;
    case 2:
        for(int J:{-1,0,1})
        {
            Woven(.62*J*Mat,.3*Mat,66.,2.1,Honey);
            Woven(.62*J*Mat,.23*Mat,50.,2.5,Ground0);
        }
        break;
    case 3:
        for(int J=-2;J<=2;++J)
        {
            Ground.Disc(V(.4*J*Mat,0,2.1),V::UpVector,J%2?20.:36.,Honey,J%2?18:26);
            Ground.Disc(V(.4*J*Mat,0,2.5),V::UpVector,J%2?13.:30.,Ground0,J%2?18:26);
        }
        break;
    default:
        Ground.Disc(V(0,0,2.1),V::UpVector,46.,Honey,32);
        Ground.Disc(V(0,0,2.5),V::UpVector,41.,Ground0,32);
    }

    // Three arches a side. Their depth gives way before the head room does.
    const double Rise=FMath::Clamp(Beam-254.,8.,46.);
    for(int Far:{0,1})
    {
        const int S=Far?1:-1;
        const double Y=S*(H.Gap+9.);
        const FBench Loft=Shop.Wood(Shop.F.Loft[Far]);
        Loft.Box(V(0,.5*S*Y0,H.Top+9),V(X0,.5*Y0,10),Boarding);
        for(int J=-2;J<=2;++J)Loft.Box(V(.42*J*X0,.5*S*Y0,H.Top-8),V(5,.5*Y0,7.5),L.Timber,16|(Far?4:8));
        // Oiled paper glows between the joists, so the lane through a house can be made
        // out from the far side of the square.
        const FPaint Paper0(H.District==Glassblowers?0xb4f2e4:H.District==Moonwatchers?0xd8c8ff:0xffcb82,.7f,0.f,.34f);
        for(int J=-2;J<2;++J)
        {
            const double A=.42*J*X0+7.,B=.42*(J+1)*X0-7.,In=S*8.,Out=S*(H.Gap-2.);
            Loft.Quad(V(A,In,H.Top-2.4),V(B,In,H.Top-2.4),V(B,Out,H.Top-2.4),V(A,Out,H.Top-2.4),Paper0,Tone(Paper0,.72f));
        }
        Loft.Box(V(0,Y,H.Top-16),V(X0,6.5,15),L.Timber,16);
        for(int J=-1;J<=1;++J)
        {
            auto Arch=[&](double T){return V(X0*(2./3.*(J+T)-1./3.),Y,Beam-Rise*FMath::Pow(FMath::Abs(2.*T-1.),2.4));};
            auto Flat=[&](double T){return V(X0*(2./3.*(J+T)-1./3.),Y,Beam+1.);};
            // Both rows face the lane that runs between them.
            if(Far)Loft.Band(16,Arch,Flat,L.Trim,Tone(L.Trim,.7f));
            else Loft.Band(16,Flat,Arch,Tone(L.Trim,.7f),L.Trim);
        }
        for(int J:{-1,1})Loft.Spun(V(J*X0/3.,Y,Beam-Rise),12,{{-13.,0.,Honey},{-11.,2.8,Honey},{-7.,4.4,Honey},{-4.,2.7,Tone(Honey,.8f)},
            {-2.,5.4,Honey},{1.,8.4,Honey},{4.,8.8,Honey}});
        Hang(Loft,H,V(0,S*(H.Gap+H.Bay),H.Top-2.),17.,Far,true);
        if(Far)
        {
            // A carved boss receives the foot of the mast where it comes through the ceiling.
            const double Boss=FMath::Min(H.Top-14.,322.),Deep=H.Top-Boss;
            Loft.Spun(V(0,0,Boss),18,{{-2.4,0.,Honey},{-1.4,8.,Honey},{0.,12.6,Tone(Honey,.8f)},{0.,14.6,Tone(Brick,.8f)},{.2*Deep,17.6,Brick},
                {.55*Deep,21.,Brick},{.84*Deep,29.,Brick},{Deep,33.,Tone(Brick,.8f)}});
        }

        // The wall runs on past the loft and into the corners, for the day either has gone.
        const FBench Side=Shop.Wood(Shop.F.Gable[Far]).Facing(-S*.5*UE_DOUBLE_PI,V(0,S*Y0,0));
        Boards(Side,.5,-X1,X1,0.,90.,1,L.Skirt);
        Boards(Side,.5,-X1,X1,90.,H.Eaves(),1,Shade);
        Side.Box(V(3,0,92),V(3.4,X0,4.2),L.Trim,2|4|8);
        if(!Far)
        {
            TradeWall(Side,H,L);
            Workbench(Shop.Wood(Shop.F.Stand).Facing(-S*.5*UE_DOUBLE_PI,V(0,S*Y0,0)),H,L);
            continue;
        }
        // Shelves over the loot side stay shallow, so a pickup always reads against plain wall.
        for(int Row:{0,1})
        {
            const double Up=132.+50.*Row,Long=108.-26.*Row;
            Side.Ledge(V(12,0,Up),V(12,Long,2.4),Brick);
            for(int J=-1;J<=1;++J)Ware(Side,H,L,V(13,.62*Long*J,Up+2.4),12.,J+3*Row+1);
        }
    }
}

// The board over a door, from its middle (0) to either end (1). It adds height
// to the lintel and never dips into the doorway.
static double Brow(int District,double T)
{
    switch(District)
    {
    case Lanternwrights:return 16.+11.*T*T*T;
    case KoiKeepers:return 14.+13.*FMath::Sqrt(FMath::Max(0.,1.-T*T));
    case Dyers:return 15.+9.*FMath::Abs(cos(2.5*UE_DOUBLE_PI*T));
    case Kitewrights:return 14.+14.*(1.-T);
    case Glassblowers:return 19.+6.*cos(3.*UE_DOUBLE_PI*T);
    case Moonwatchers:return 28.-14.*FMath::Sqrt(FMath::Max(0.,1.-T*T));
    default:return 20.;
    }
}

// What a guild builds its corners from. The post behind only closes the end of a wall.
// This is the timber, cane, clay or salt around it, and a house is met on foot at its
// corners, so it is where one district first feels different from the next. P is the
// foot of the post and E the side of the house it stands on. At body height nothing
// here is more than a palm proud of the post.
static void CornerPost(const FBench& Face,const FHall& H,const FLook& L,V P,int E)
{
    // The two outer faces stand Proud of the post. The other two stay in the walls.
    auto Edge=[&](int J,double Proud,double Up)
    {
        const double Far=17.+Proud;
        return P+V(J%3?-16.:Far,E*(J<2?Far:-16.),Up);
    };
    auto Sleeve=[&](double Z0,double Z1,double Foot,double Head,const FPaint& Low,const FPaint& High)
    {
        for(int J=0;J<4;++J)
        {
            const int A=E>0?J:(J+1)&3,B=E>0?(J+1)&3:J;
            Face.Quad(Edge(A,Foot,Z0),Edge(B,Foot,Z0),Edge(B,Head,Z1),Edge(A,Head,Z1),Low,High);
        }
    };
    // The same for anything worked by hand. It runs from wall to wall round the one corner
    // that shows. Swell and Coat are asked for each share of the height, and Round is how
    // far the corner may be worn. It never wears down to the post.
    auto Wrap=[&](int Rows,double Z0,double Z1,double Round,auto Swell,auto Coat)
    {
        Face.Sheet(6,Rows,[&](double U,double T)
        {
            const double Way=E>0?U:1.-U,Far=17.+Swell(T),Worn=FMath::Min(Round,3.2*Swell(T));
            const double Bend=FMath::Clamp(1.5*Way-.25,0.,1.)*.25*Tau;
            V Q(Far-Worn*(1.-cos(Bend)),Far-Worn*(1.-sin(Bend)),FMath::Lerp(Z0,Z1,T));
            if(Way<1./6.)Q.Y=FMath::Lerp(-16.,Q.Y,6.*Way);
            if(Way>5./6.)Q.X=FMath::Lerp(Q.X,-16.,6.*Way-5.);
            return P+V(Q.X,E*Q.Y,Q.Z);
        },[&](double,double T){return Coat(T);});
    };
    switch(H.District)
    {
    case Lanternwrights:
        // A stone shoe, and three blocks that spread to take the eave.
        Sleeve(-8.,17.,8.,6.,Tone(Slate,.8f),Slate);
        Sleeve(17.,23.,6.,0.,Slate,Tone(Slate,1.3f));
        Sleeve(H.Top-78.,H.Top-64.,1.,8.,Tone(L.Trim,.7f),L.Trim);
        Sleeve(H.Top-64.,H.Top-58.,8.,8.,Honey,Honey);
        Sleeve(H.Top-58.,H.Top-32.,8.,18.,Tone(L.Timber,1.1f),Tone(L.Timber,1.5f));
        break;
    case Pilots:
    {
        // Rope, where anyone but a boatbuilder would have used iron. Three turns to a lashing.
        const FPaint Rope(0xe0c497,.92f);
        auto Turns=[](double T){return FMath::Abs(sin(3.*UE_DOUBLE_PI*T));};
        for(double Up:{76.,.47*H.Top,H.Top-66.})
            Wrap(9,Up,Up+16.,2.6,[&](double T){return 1.+2.8*FMath::Sqrt(Turns(T));},[&](double T){return Tone(Rope,float(.5+.54*Turns(T)));});
        break;
    }
    case KoiKeepers:
        // Three canes, cut from the grove behind the pond.
        for(int J=0;J<3;++J)
        {
            const V Foot=P+V(J==2?4.:21.5,E*(J==1?4.:21.5),0.);
            const FPaint Culm(J?0xa9b866:0xc6c578,.5f);
            // One culm from the ground to the eave, a little thinner and duller as it climbs.
            const double Girth=J?5.6:6.8;
            Face.Tube(2,9,[&](int K){return FKnot{Foot+Z(K==0?-8.:K==1?.5*H.Top:H.Top-22.),Girth*(1.-.06*K)};},Culm,Tone(Culm,.8f));
            for(double Up:{.27,.55})Face.Spun(Foot+Z(Up*H.Top),9,{{-2.2,.96*Girth,L.Timber},{0.,1.18*Girth,L.Timber},{2.2,.94*Girth,L.Timber}});
        }
        break;
    case Cooks:
        // Glazed tile as high as a hip, for hosing down after the last sitting.
        for(int J=0;J<4;++J)
        {
            const FPaint Tile0=J%2?L.Trim:Blend(L.Skirt,Pale,.3f);
            Sleeve(12.+24.*J,36.+24.*J,2.6,2.6,Tone(Tile0,.86f),Tile0);
        }
        Sleeve(108.,113.,4.2,.4,Honey,Honey);
        break;
    case Dyers:
    {
        // Rammed earth, thick at the foot, with the ends of the floor beams left showing.
        const FPaint Clay=Tone(L.Plaster,.94f),Damp=Tone(Blend(Clay,L.Skirt,.35f),.8f),Shade=Tone(Clay,.8f);
        Wrap(6,-16.,H.Top-46.,10.,[](double T){return 1.5+15.5*FMath::Pow(1.-T,1.8);},[&](double T)
        {
            return T<.5?Blend(Damp,Clay,float(2.*T)):Blend(Clay,Shade,float(2.*T-1.));
        });
        for(int J:{0,1})
        {
            const V Way=J?V(0.,E,0.):V::ForwardVector,Root=P+Way*17.+Z(H.Top-66.);
            Face.Rod(Root,Root+Way*16.2,6.4,L.Timber,10);
            // The end is worn round and shows its heart.
            Face.Spun(Root+Way*16.2,Way,10,{{0.,6.4,Tone(L.Timber,1.2f)},{1.1,5.2,Tone(L.Timber,1.6f)},{1.4,0.,Tone(L.Timber,1.25f)}});
        }
        break;
    }
    case Kitewrights:
        // Painted like the mooring masts, so that a pilot can find the door.
        for(int J=0;J<7;++J)
        {
            const double Rise=(H.Top-112.)/7.;
            const FPaint& Band=J%2?Pale:L.Cloth;
            Sleeve(66.+Rise*J,66.+Rise*(J+1),.8,.8,Band,Tone(Band,.88f));
        }
        break;
    case Glassblowers:
        // Salt, cut like a gem because it could be.
        for(int J=0;J<5;++J)
        {
            const double Rise=(H.Top-54.)/5.;
            const FPaint Salt=Blend(FPaint(0xe6f6f4,.34f,.04f,.04f),L.Tile,J%2?.3f:.06f);
            Sleeve(8.+Rise*J,8.+Rise*(J+.5),1.,6.5,Tone(Salt,.76f),Salt);
            Sleeve(8.+Rise*(J+.5),8.+Rise*(J+1),6.5,1.,Salt,Tone(Salt,.84f));
        }
        break;
    default:
    {
        // Grown more than built: a root below, and a cap that opens under the eave.
        const FPaint Gill=Tone(L.Trim,.5f);
        Wrap(5,-12.,92.,8.,[](double T){return .3+12.7*FMath::Pow(1.-T,2.5);},[&](double T){return Tone(L.Timber,float(.76+.24*T));});
        Wrap(6,H.Top-126.,H.Top-46.,14.,[](double T){return .3+18.7*FMath::Pow(T,2.8);},[&](double T)
        {
            return T<.6?Blend(L.Timber,Gill,float(T/.6)):Blend(Gill,L.Trim,float((T-.6)/.4));
        });
        Wrap(2,H.Top-46.,H.Top-36.,14.,[](double T){return 19.+1.6*sin(UE_DOUBLE_PI*T)-3.*T;},[&](double T){return Tone(L.Skirt,float(1.+.4*T));});
    }
    }
}

// The knees that hold an eave off its wall, from the post (0) to the tip (1). The
// answer is how far one hangs below the soffit there, and it is the guild's own line.
// They spring from 60 cm under the plate, which is over the tallest hat.
static double KneeDrop(int District,double T)
{
    const double U=1.-T;
    switch(District)
    {
    case Lanternwrights:return 9.+68.*U*U;                                  // a swept bracket
    case KoiKeepers:return 9.+56.*U+9.*sin(3.*UE_DOUBLE_PI*T);              // a wave
    case Cooks:return 9.+60.*FMath::Sqrt(FMath::Max(0.,1.-T*T));            // a ladle
    case Kitewrights:return 7.+72.*U*U*U;                                   // a fin
    case Glassblowers:return 10.+58.*U*(.6+.4*FMath::Abs(cos(2.5*UE_DOUBLE_PI*T)));   // drips
    case Moonwatchers:return 9.+64.*FMath::Pow(U,.55);                      // a gill
    default:return 9.+68.*U;                                                // a boat knee
    }
}

static void Knee(const FBench& Face,const FHall& H,const FLook& L,double Y)
{
    constexpr double Thick=4.5;
    auto Rest=[&](double T,double Side)
    {
        const double X=H.Depth+7.+56.*T;
        return V(X,Y+Side,H.Skin(X)-41.);
    };
    auto Sole=[&](double T,double Side){return Rest(T,Side)-Z(KneeDrop(H.District,T));};
    // Straight timber needs one cut. A sawn curve is faired, and lit as the curve it is.
    const int Cuts=H.District==Pilots || H.District==Dyers?1:10;
    const FPaint Upper=Tone(L.Timber,1.2f);
    Face.Band(Cuts,[&](double T){return Sole(T,-Thick);},[&](double T){return Rest(T,-Thick);},L.Trim,Upper);
    Face.Band(Cuts,[&](double T){return Rest(T,Thick);},[&](double T){return Sole(T,Thick);},Upper,L.Trim);
    Face.Band(Cuts,[&](double T){return Sole(T,Thick);},[&](double T){return Sole(T,-Thick);},L.Timber,L.Timber);
    Face.Quad(Sole(1.,-Thick),Sole(1.,Thick),Rest(1.,Thick),Rest(1.,-Thick),L.Trim);
}

// A bay beside a door, inside and out. Seen from outside, E is the side of the
// door it stands on. Its two posts belong to it, so the wall next to it can go and
// still leave a closed end. Counters are kept to a forearm deep.
static void Frontage(const FShop& Shop,int Rear,int Far,bool Cafe)
{
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const FBench Wood=Shop.Wood(Shop.F.Bay[Rear][Far]);
    const FBench Face=Wood.Facing(Rear*UE_DOUBLE_PI),Room=Wood.Facing((Rear+1)*UE_DOUBLE_PI);
    const int E=Far==Rear?-1:1,Unit=H.Unit&3;
    const V Light=H.Light();
    const double W=Light.X,T=Light.Y,Mid=Light.Z;
    const double X=H.Depth,Eaves=H.Eaves(),Y=E*(H.Gap+H.Bay),Half=H.Bay-9.;
    const V Bay(X,Y,Mid);
    Skirting(Face,H,L,X,Y-Half,Y+Half);
    Walling(Face,H,L,Bay,W,T,Y-Half,Y+Half);
    Opening(Face,H,L,Bay,W,T,H.Unit+(E>0)+2*Rear);
    // The jamb ends where the collider does, and runs up to carry the plate.
    const V Corner(X-9,E*(H.Width-9),0),Jamb(X-12.7,E*(H.Gap+9),.5*H.Top+5);
    Face.Box(Corner+Z(.5*H.Top+3),V(17,17,.5*H.Top+21),L.Timber,32);
    if(H.District!=Lanternwrights && H.District!=Moonwatchers)Face.Box(Corner+Z(H.Top-38),V(18.8,18.8,2.6),Honey);
    CornerPost(Face,H,L,Corner,E);
    Face.Box(Jamb,V(20.7,9,.5*H.Top+19),L.Timber,32);
    Lath(Face,V(X+8,Jamb.Y,12),V(X+8,Jamb.Y,246),3.4,2.2,L.Trim);
    // Where a canopy leaves the wall there is no room for knees, and no need of them.
    if(Rear || !Cafe)for(double Post0:{Corner.Y,Jamb.Y})Knee(Face,H,L,Post0);
    // The plate closes the gap between the wall and the soffit.
    const double Rest=.5*(H.Width-9.-H.Gap);
    Face.Box(V(X+1.6,E*(H.Gap+Rest),H.Top+1),V(6,Rest,22),L.Timber,2|4|8);
    Lath(Face,V(X+7.6,E>0?H.Gap:26.-H.Width,H.Top-14),V(X+7.6,E>0?H.Width-26.:-H.Gap,H.Top-14),2.4,2.,Honey);
    Face.Quad(V(X-30,Y-H.Bay,Eaves),V(X,Y-H.Bay,Eaves),V(X,Y+H.Bay,Eaves),V(X-30,Y+H.Bay,Eaves),L.Timber);
    // A row of small lights runs under the plate wherever the wall is tall enough. The
    // canopies start above it, so it goes on glowing in their shade.
    const double High=H.Top-32.,Low=FMath::Max(Mid+T+18.,High-50.);
    if(High-Low>24.)
    {
        const FPaint Lamp=H.District==Glassblowers?FPaint(0x8ff0e2,.35f,.05f,.4f):H.District==Moonwatchers?FPaint(0xd2c0ff,.4f,.05f,.36f):FPaint(0xffb450,.4f,.05f,.42f);
        const int Lights=4+Unit;
        Face.Quad(V(X+1.4,Y-W,Low),V(X+1.4,Y+W,Low),V(X+1.4,Y+W,High),V(X+1.4,Y-W,High),Lamp,Tone(Lamp,.66f));
        for(int J=0;J<=Lights;++J)
        {
            const double At=Y+W*(2.*J/Lights-1.);
            Lath(Face,V(X+1,At,Low),V(X+1,At,High),2.4,4.,L.Timber);
        }
        for(double Up:{Low,High})Lath(Face,V(X+1,Y-W-3.,Up),V(X+1,Y+W+3.,Up),3.2,5.2,L.Trim);
    }
    // The tall windows of the second house can be closed against the weather.
    const double Spare=FMath::Min(H.Bay-32.-W,38.);
    if(Unit==1 && Spare>18. && !RoundWindows(H))for(int S:{-1,1})
    {
        const double Slat=.5*Spare,At=Y+S*(W+6.5+Slat);
        Face.Box(V(X+3,At,Mid),V(3,Slat,T+4.),L.Skirt,2);
        for(double Up:{-.62,.62})Lath(Face,V(X+6,At-Slat,Mid+Up*T),V(X+6,At+Slat,Mid+Up*T),3.2,2.6,L.Trim);
        Lath(Face,V(X+6,At-S*(Slat-3.),Mid-.62*T),V(X+6,At+S*(Slat-3.),Mid+.62*T),2.8,2.,L.Trim);
    }
    if(Rear)
    {
        // Nothing is sold at the back. Two houses keep flowers there, one puts the day's
        // work out to dry, and one has let a vine have the wall.
        const double Sill=Mid-T-12.;
        if(Unit==2)
        {
            Face.Ledge(V(X+11,Y,Sill),V(11,W,2.6),L.Trim);
            for(int J:{-1,0,1})Ware(Face,H,L,V(X+12,Y+.6*J*W,Sill+2.6),12.,J+E+3);
        }
        else if(Unit==3)
        {
            const FPaint Bark(0x6b4636,.9f);
            const V Path[]={V(X+7,Y+E*(H.Bay-36.),16),V(X+7,Y+E*(H.Bay-33.),Mid),V(X+9,Y+E*.62*W,Mid+T+12.),V(X+9,Y-E*.94*W,Mid+T+17.)};
            Face.Tube(9,7,[&](int K){return FKnot{Spline(Path,4,K/9.),K<9?4.2-.34*K:0.};},Tone(Bark,.8f),Bark);
            for(int J=0;J<12;++J)
            {
                const V Node=Spline(Path,4,.15+.07*J)+V(3,0,0);
                const double A=2.4*J+E;
                const FPaint& Bloom=J%2?L.Cloth:Pale;
                if(J%3==2)Blossom(Face,Node+V(4.,5.*sin(A),5.*cos(A)),V(.85,.3*sin(A),.3).GetSafeNormal(),8.4,Bloom,Honey);
                else Leaf(Face,Node,Node+V(3.,17.*sin(A),17.*cos(A)),7.,3.,FPaint(0x3d8a4c,.85f),FPaint(0x63a852,.85f),.4,4,0.,.7,.1);
            }
        }
        else
        {
            Face.Box(V(X+10,Y,Sill),V(10,.82*W,8),L.Skirt,2);
            for(int J:{-1,0,1})Posy(Face,V(X+10.5,Y+.52*J*W,Sill+8.),12.,J+H.Unit+2);
        }
    }
    else
    {
        // Trade faces the square.
        Face.Ledge(V(X+13,Y,79),V(15,W+9,3.2),L.Timber);
        for(int J:{-1,1})Face.Box(V(X+10,Y+J*(W-10),69),V(10,3,7),L.Trim,2|16);
        for(int J=0;J<4;++J)Ware(Face,H,L,V(X+15,Y+W*(.5*J-.75),82.4),14.-2.*(J%2),J+H.Unit+(E>0));
        if(!Cafe)for(int J:{-1,1})
            Hang(Shop.Silk(Shop.F.Roof[0][Far]),H,V(X+42,Y+.55*J*W,H.Skin(X+42)-39.),13.5,(J>0)+(E>0));
    }

    // From the room the bay is on the other hand.
    const FPaint Glow(0xffb450,.5f,0.f,.36f);
    const double Back=30.5-X,In=-Y,Inner=In+9.5*E,Run=H.Bay-18.5;
    Boards(Room,Back,Inner-Run,Inner+Run,0.,90.,1,L.Skirt);
    Boards(Room,Back,Inner-Run,Inner+Run,90.,Eaves,1,Tone(L.Plaster,.8f));
    Room.Box(V(Back+2.5,Inner,92),V(3.4,Run,4.2),L.Trim,2|4|8);
    if(RoundWindows(H))
    {
        Room.Coin(V(Back,In,Mid+4),V::ForwardVector,.72*T+6.,3.,L.Timber,28);
        Room.Spun(V(Back+3.6,In,Mid+4),V::ForwardVector,28,{{0.,.72*T,Tone(Glow,.7f)},{.5,0.,Tone(Glow,1.12f)}});
        return;
    }
    // The panes are in step with the window outside, but always clear the dado.
    const double Pane=.8*W,Bed=FMath::Max(102.,Mid-.78*T),Lid=Mid+.78*T;
    Room.Quad(V(Back+1,In-Pane,Bed),V(Back+1,In+Pane,Bed),V(Back+1,In+Pane,Lid),V(Back+1,In-Pane,Lid),Glow,Tone(Glow,.75f));
    for(int J:{-1,0,1})Lath(Room,V(Back,In+J*Pane,Bed-2.),V(Back,In+J*Pane,Lid+2.),J?3.6:2.,4.,L.Timber);
    for(double Up:{Bed,Lid})Lath(Room,V(Back,In-Pane,Up),V(Back,In+Pane,Up),3.6,4.4,L.Timber);
}

// A paper pinwheel. The corner of each vane that is folded in to the hub leaves a
// shorter, darker edge. Between that and the straight one the paper stands off the wall.
static void Pinwheel(const FBench& Face,V O,double R,double Start,const FPaint& One,const FPaint& Two)
{
    auto Arm=[&](double A,double Share,double X){return V(X,Share*R*sin(A),Share*R*cos(A));};
    for(int J=0;J<6;++J)
    {
        const double A=Start+J*Tau/6.;
        const FPaint& Vane=J%2?Two:One;
        Swathe(Face,O+Arm(A+.5,.7,6.),O+Arm(A,1.,0.),O,O+Arm(A+.95,.42,2.),Arm(A+.25,.05,.07*R),3,2,Vane,Tone(Vane,.6f));
    }
    Face.Spun(O+V(4,0,0),V::ForwardVector,10,{{0.,.12*R,Tone(Honey,.7f)},{2.2,.14*R,Honey},{4.6,0.,Honey}});
}

// The trade of the house, sawn out of board as wide as its door and set up on the
// eave over the road. There is no lettering, so each is one plain shape that has to
// hold up from eighty metres. Two beams carry it out from the door head, under the
// rafters, and it comes down with that. Whatever would move in the wind does.
static void Sign(const FShop& Shop)
{
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const int Id=Shop.F.Head[1];
    const FBench Face=Shop.Wood(Id).Facing(UE_DOUBLE_PI);
    // Asking for silk gives the panel a second draw, so only a sign that moves does.
    auto Loose=[&]{return Shop.Silk(Id).Facing(UE_DOUBLE_PI);};
    const V Out=V::ForwardVector,O(H.Reach+20.,0,H.Top+18.);
    const FPaint Ink(0x2f2236,.7f),Coral(0xf0604a,.55f),Gold(0xf7b542,.42f,.2f,.1f),Cane(0xc79a58,.7f);
    // Along the board, up from its middle and out towards the road. Every shape stands
    // on the rail at -39 and stops near 52, which is shin high to anyone on the roof.
    auto On=[&](double Y,double Up,double X=0.){return O+V(X,Y,Up);};
    for(double S:{-1.,1.})
        Face.Box(V(.5*(H.Depth+O.X),S*74.,H.Top-27.),V(.5*(O.X-H.Depth),4.5,5.5),L.Timber,1|2);
    Face.Box(V(O.X+3.,0,H.Top-26.),V(6,126,5),L.Timber);
    // A row of waves along the foot of the seagoing ones.
    auto Sea=[&]
    {
        for(int J=-4;J<=4;++J)
            Face.Disc(On(25.*J,-38.,J&1?15.:16.),Out,15.,J&1?Tone(L.Tile,1.5f):Pale,14,.25*Tau,.75*Tau);
    };
    // A boss, an eye or a button. It is domed, and a shade darker at the rim.
    auto Stud=[&](V P,double R,double Rise,const FPaint& Paint,int N)
    {
        Face.Spun(P,Out,N,{{0.,R,Tone(Paint,.78f)},{.72*Rise,.62*R,Paint},{Rise,0.,Tone(Paint,1.1f)}});
    };
    switch(H.Trade())
    {
    case 0:
        // Fans. Every leaf is creased down the middle, and one half of it turns from the light.
        for(int J=0;J<9;++J)for(int Half:{0,1})
        {
            const double A=UE_DOUBLE_PI+.3*(J-4.5)+.15*Half;
            const FPaint Leaf0=Tone(J%2?Pale:L.Cloth,Half?.86f:1.f);
            // Up on the crease (1) or down where two leaves meet (0).
            auto Rib=[&](double Turn,double Far,int Crest){return On(Far*sin(Turn),-36.-Far*cos(Turn),Crest?1.4+.054*Far:1.4);};
            const V Edge[]={Rib(A,88.,Half),Rib(A+.15,88.,1-Half)},Back[]={On(88.*sin(A),-36.-88.*cos(A)),On(88.*sin(A+.15),-36.-88.*cos(A+.15))};
            Face.Quad(Edge[0],Edge[1],Rib(A+.15,30.,1-Half),Rib(A,30.,Half),Leaf0,Tone(Leaf0,.8f));
            Face.Quad(Back[0],Back[1],Edge[1],Edge[0],Tone(Leaf0,.7f));
        }
        Face.Disc(On(0,-36.,6.8),Out,36.,L.Timber,22,UE_DOUBLE_PI-1.35,UE_DOUBLE_PI+1.35);
        Face.Hoop(On(0,-36.,4.),Out,88.,2.8,Gold,30,4,UE_DOUBLE_PI-1.35,UE_DOUBLE_PI+1.35);
        Stud(On(0,-36.,6.),9.6,5.,Honey,14);
        break;
    case 1:
    {
        // Candles.
        const FBench Silk=Loose();
        for(int J:{-1,0,1})
        {
            const double Y=46.*J,Head=J==0?24.:J<0?-4.:8.;
            Face.Spun(On(Y,0.,10.),16,{{-37.,13.4,Tone(L.Cloth,.7f)},{-29.,13.,L.Cloth},{-18.,13.,L.Cloth},{-18.,13.,Tone(Pale,.86f)},{Head-9.,13.,Pale},
                {Head-1.6,12.6,Pale},{Head,10.8,Tone(Pale,1.08f)},{Head,10.8,Gold},{Head-1.6,0.,Gold}});
            const int Flame=Silk.Mark();
            Leaf(Silk,On(Y,Head-1.4,10.),On(Y,Head+28.,10.),8.,4.,FPaint(0xffd568,0.f,0.f,1.2f),FPaint(0xff8a34,0.f,0.f,1.2f),.35,5);
            Silk.Stir(Flame,[&](V P){return .012*FMath::Max(0.,P.Z-O.Z-Head);});
        }
        Face.Box(On(0,-37.,10.),V(15,70,2.5),Honey);
        break;
    }
    case 2:
    {
        // Tea.
        Face.Globe(On(0,-7.,10.),V(15,46,31),L.Cloth,18);
        Face.Globe(On(0,23.,10.),V(10,22,8),Pale,14);
        Face.Globe(On(0,33.,10.),V(5.),Honey,10);
        Stud(On(0,-7.,23.8),14.,2.2,Pale,20);
        Stud(On(0,-7.,25.6),6.4,1.8,Gold,14);
        const FKnot Spout[]={{On(34.,-14.,10.),10.6},{On(49.,-3.,10.),8.4},{On(62.,11.,10.),6.4},{On(74.,19.5,10.),5.2},{On(85.,22.4,10.),4.9},{On(86.,22.6,10.),0.}};
        Face.Tube(5,10,[&](int J){return Spout[J];},L.Cloth,Tone(L.Cloth,1.1f));
        Face.Hoop(On(-36.,-5.,10.),Out,21.,4.,L.Timber,18,6,UE_DOUBLE_PI,Tau);
        const FBench Silk=Loose();
        const int Steam=Silk.Mark();
        Leaf(Silk,On(88.,23.,10.),On(92.,50.,10.),6.,2.,Pale,Tone(Pale,.86f),.6,5,0.,.85,.14);
        Silk.Stir(Steam,[&](V P){return .018*FMath::Max(0.,P.Z-O.Z-24.);});
        break;
    }
    case 3:
    {
        // Umbrellas. The paper swells towards the road and hangs a little slack from rib to rib.
        // T runs from the back of the rim (0), round its edge and up to the middle (1).
        const FBench Silk=Loose();
        const int Fringe=Silk.Mark();
        auto Dome=[&](double Turn,double T,double Slack)
        {
            const double Out0=FMath::Min(1.,(1.-T)/.75),Far=64.*Out0*(1.-.03*Slack);
            return On(Far*sin(Turn),-14.-Far*cos(Turn),(4.6*FMath::Min(1.,4.*T)+13.4*(1.-Out0*Out0))*(1.-.1*Slack*Out0));
        };
        for(int J=0;J<6;++J)
        {
            const double A=UE_DOUBLE_HALF_PI+J*UE_DOUBLE_PI/6.,Y=64.*(1.-J/3.),Next=Y-64./3.;
            const FPaint& Gore=J%2?Pale:L.Cloth;
            Face.Sheet(3,4,[&](double U,double T){return Dome(A+U*UE_DOUBLE_PI/6.,T,sin(UE_DOUBLE_PI*U));},
                [&](double,double T){return Tone(Gore,T<.1?.7f:float(.86+.2*T));});
            if(J)Face.Stroke(4,[&](double T){return Dome(A,.25+.72*T,0.)-Out*.3;},1.7,1.9,L.Timber,L.Timber);
            Silk.Band(6,[&](double T){return On(FMath::Lerp(Next,Y,T),-17.-9.*FMath::Pow(FMath::Max(0.,sin(UE_DOUBLE_PI*T)),.6),2.);},
                        [&](double T){return On(FMath::Lerp(Next,Y,T),-14.,2.);},Tone(Gore,.8f),Gore);
        }
        Silk.Stir(Fringe,[&](V P){return .02*FMath::Max(0.,O.Z-14.-P.Z);});
        Lath(Face,On(0,-38.),On(0,-14.),3.,6.,L.Timber);
        Lath(Face,On(0,49.),On(0,58.),2.6,5.,Honey);
        break;
    }
    case 4:
        // Everything for boats.
        Face.Hoop(On(0,40.,8.),Out,10.,3.4,Gold,18,5);
        Lath(Face,On(0,31.,3.),On(0,-34.,3.),5.5,9.,Pale);
        Lath(Face,On(-38.,18.,3.),On(38.,18.,3.),5.,11.,Coral);
        Face.Hoop(On(0,8.,8.),Out,43.,6.,Pale,22,6,-1.15,1.15);
        // Each palm is thick enough to take in the end of the arm behind it.
        for(double S:{-1.,1.})Leaf(Face,On(48.*S,-24.,8.),On(46.*S,14.,8.),14.,5.,Pale,Tone(Pale,.8f),.3,6,5.,1.);
        Sea();
        break;
    case 5:
    {
        // Charts and tide tables, under the oldest pilot in these waters.
        Sawn(Face,On(6.,-4.),1.,{{-74.,6.},{-46.,-21.},{0.,-31.},{49.,-27.},{77.,-7.},{79.,13.},{62.,30.},{20.,33.},{-31.,25.}},9.,Pale,true,2);
        Sawn(Face,On(7.4,-5.4,9.),.93,{{-44.,-20.},{0.,-30.},{48.,-26.},{72.,-8.},{10.,-9.}},.8,Tone(L.Cloth,1.3f),false,2);
        // The tail comes out of the back flush with it, and the flukes curl off the end.
        Leaf(Face,On(-50.,1.,2.),On(-97.,29.,2.),12.,3.,Pale,Tone(Pale,.84f),.3,5,4.);
        for(double S:{-1.,1.})Leaf(Face,On(-92.,24.,3.),On(-102.+20.*S,50.-4.*S,3.),9.,3.,Pale,Tone(Pale,.84f),.55,5,4.,.8,.12*S);
        Stud(On(60.,2.,9.),5.2,2.,Ink,12);
        const FBench Silk=Loose();
        const int Spout=Silk.Mark();
        for(double S:{-1.,1.})Leaf(Silk,On(38.,26.,5.),On(38.+17.*S,52.,5.),6.,3.,FPaint(0xbfe6ff,0.f,0.f,.2f),Pale,.7,5,0.,.7,.12*S);
        Silk.Stir(Spout,[&](V P){return .015*FMath::Max(0.,P.Z-O.Z-26.);});
        Sea();
        break;
    }
    case 6:
        // Mittens.
        for(double S:{-1.,1.})
        {
            const double Y=44.*S;
            Sawn(Face,On(Y,0),1.,{{-20.,-30.},{20.,-30.},{27.,4.},{22.,29.},{7.,42.},{-7.,42.},{-22.,29.},{-27.,4.}},9.,L.Cloth,true,2);
            Leaf(Face,On(Y-15.*S,-16.,1.),On(Y-41.*S,17.,1.),9.,3.,L.Cloth,Tone(L.Cloth,.8f),.6,6,5.,.5);
            Sawn(Face,On(Y,-32.,-3.),1.,{{-25.,-6.5},{25.,-6.5},{25.,6.5},{-25.,6.5}},16.,Pale,true,2);
            for(int J=0;J<3;++J)
            {
                const V Ray(0,15.*sin(J*Tau/6.),15.*cos(J*Tau/6.));
                Lath(Face,On(Y,8.,9.)-Ray,On(Y,8.,9.)+Ray,2.,1.2+.3*J,Pale);
            }
        }
        break;
    case 8:
        // Tea in the garden, where the lotus is. Its petals lean out as it opens, so that each
        // one lies clear over the pair behind it. They all start from behind the leaf.
        for(int J:{-4,4,-3,3,-2,2,-1,1,0})
        {
            const int Rank=4-FMath::Abs(J);
            const double A=.36*J,Long=62.+7.*Rank;
            const FPaint Petal=Blend(FPaint(0xf2667f,.6f),Pale,.17f*Rank);
            Leaf(Face,On(6.*sin(A),-36.,1.5*Rank),On(Long*sin(A),-36.+Long*cos(A),4.5*Rank),17.,3.,Petal,Tone(Petal,.8f),.62,6,3.,.8);
        }
        Sawn(Face,On(0,0,10.),1.,{{-92.,-38.},{92.,-38.},{90.,-33.},{72.,-28.},{-72.,-28.},{-90.,-33.}},5.,FPaint(0x3f9460,.6f),true,1);
        break;
    case 9:
    {
        // Slow food: a turtle, forever on its way out of the pond.
        const FPaint Hide(0x8fc06a,.6f),Horn=Tone(L.Tile,1.1f);
        constexpr double Span=52.,Crown=7.;
        // The shell is one dome from a thick rim to its middle, and the plates lie along it.
        Face.Sheet(20,4,[&](double A,double T)
        {
            const double Turn=(.25+.5*A)*Tau,Far=FMath::Min(1.,(1.-T)/.75);
            return On(-6.+Span*Far*sin(Turn),-26.-Span*Far*cos(Turn),6.*FMath::Min(1.,4.*T)+Crown*(1.-Far*Far));
        },[&](double,double T){return Tone(Horn,T<.1?.7f:float(.88+.2*T));});
        for(int J:{-1,0,1})
        {
            const V Off(0,27.*J,J?16.:30.);
            const double Far=Off.Size()/Span;
            Face.Spun(On(-6.+Off.Y,-26.+Off.Z,5.4+Crown*(1.-Far*Far)),(Out+Off*(2.*Crown/(Span*Span))).GetSafeNormal(),6,
                {{0.,13.,Tone(Gold,.78f)},{2.1,8.1,Gold},{2.8,0.,Tone(Gold,1.1f)}});
        }
        Lath(Face,On(-62.,-27.,2.),On(50.,-27.,2.),4.5,12.,Pale);
        const FKnot Neck[]={{On(34.,-26.,5.),8.6},{On(51.,-21.,5.),8.2},{On(64.,-13.,5.),8.},{On(74.,-7.,6.),7.}};
        Face.Tube(3,10,[&](int J){return Neck[J];},Tone(Hide,.8f),Hide);
        Face.Globe(On(72.,-8.,6.),V(9,16,12),Hide,14);
        Stud(On(78.,-5.,13.8),3.2,1.4,Ink,10);
        const FBench Silk=Loose();
        const int Fins=Silk.Mark();
        for(double S:{-1.,1.})Leaf(Silk,On(-6.+26.*S,-27.,11.),On(-6.+62.*S,-38.,11.),9.,4.,FPaint(0x8fc06a),FPaint(0x6da352),.6,6,0.,.6,.1*S);
        Silk.Stir(Fins,[&](V P){return .006*FMath::Max(0.,FMath::Abs(P.Y+6.)-26.);});
        break;
    }
    case 10:
    {
        // Flower water. The dragonfly never settles.
        const FPaint Shell(0x2b5f9c,.35f,.3f);
        // The tail swells at each of its joints, and a bead is let into every one.
        const FPaint Joint=Tone(Shell,.62f);
        Face.Spun(On(0,-38.,5.),V::UpVector,10,{{-1.,0.,Joint},{2.,2.8,Joint},{10.,4.2,Shell},{16.,3.2,Joint},{22.,4.8,Shell},{28.,3.7,Joint},{34.,5.4,Shell},
            {41.,4.5,Joint},{50.,6.6,Shell}});
        Face.Globe(On(0,20.,6.),V(9,10,14),Shell,14);
        for(double S:{-1.,1.})Face.Globe(On(7.*S,37.,8.),V(7.),Gold,12);
        for(int J=0;J<3;++J)Stud(On(0,-28.+12.*J,8.5+.6*J),5.4+J,3.2,J%2?Pale:Gold,12);
        const FBench Silk=Loose();
        const int Wings=Silk.Mark();
        for(double S:{-1.,1.})
        {
            // Long wings with round ends. They leave from inside the thorax.
            Leaf(Silk,On(3.*S,24.,6.),On(106.*S,42.,6.),13.,3.,FPaint(0xe4fff6,0.f,0.f,.25f),FPaint(0x9be8dc,0.f,0.f,.2f),.66,8,0.,.5,.05*S);
            Leaf(Silk,On(3.*S,16.,5.),On(96.*S,-8.,5.),15.,3.,FPaint(0xb9f0e4,0.f,0.f,.2f),FPaint(0x7fd6cf,0.f,0.f,.15f),.62,8,0.,.5,-.05*S);
        }
        Silk.Stir(Wings,[&](V P){return .0042*FMath::Max(0.,FMath::Abs(P.Y)-5.);});
        break;
    }
    case 12:
    {
        // Noodles.
        Face.Disc(On(-24.,6.,3.),Out,30.,Gold,20,.25*Tau,.75*Tau);
        Face.Disc(On(26.,6.,4.),Out,20.,Pale,18,.25*Tau,.75*Tau);
        Face.Disc(On(26.,8.,5.),Out,10.,FPaint(0xffa22e,.5f),14,.25*Tau,.75*Tau);
        for(double S:{0.,1.})Lath(Face,On(-10.+14.*S,8.,2.),On(-88.+16.*S,46.,2.),2.6,4.,Coral);
        // The bowl is half of one, set on a board of the same outline. Turn goes round it.
        Sawn(Face,On(0,0),1.,{{-66.,8.},{-64.4,-2.},{-59.,-13.},{-50.,-23.},{-39.,-31.5},{-26.,-38.},{26.,-38.},{39.,-31.5},{50.,-23.},{59.,-13.},
            {64.4,-2.},{66.,8.}},2.,Tone(L.Skirt,.8f));
        auto Round=[&](double Turn,double Far,double Up){return On(Far*sin(Turn),Up,1.8+.3*Far*cos(Turn));};
        auto Belly=[&](double Turn,double Up)
        {
            static constexpr double Rise[]={-38.,-31.5,-23.,-13.,-2.,8.},Wide[]={26.,39.,50.,59.,64.4,66.};
            return Round(Turn,Fair(Rise,Wide,Up),Up);
        };
        Face.Sheet(12,5,[&](double U,double T){return Belly(UE_DOUBLE_PI*(U-.5),46.*T-38.);},[&](double,double T){return Tone(L.Skirt,float(.84+.34*T));});
        // A rolled lip, and the broth inside it for whoever looks down from the roof.
        Face.Sheet(12,3,[&](double U,double T)
        {
            static constexpr double Place[]={0.,1./3.,2./3.,1.},Far[]={65.4,70.,70.4,66.4},Up[]={2.,3.4,11.,12.6};
            return Round(UE_DOUBLE_PI*(U-.5),Fair(Place,Far,T),Fair(Place,Up,T));
        },[&](double,double T){return Tone(Pale,float(.78+.32*T));});
        Face.Sheet(12,1,[&](double U,double T){const V Brim=Round(UE_DOUBLE_PI*(U-.5),66.6,11.6);return V(FMath::Lerp(Brim.X,O.X+1.8,T),Brim.Y,Brim.Z);},
            [&](double,double){return Tone(Gold,.7f);});
        for(int J:{-1,0,1})
        {
            // The mark of the house lies against the swell of the bowl.
            const double Turn=.533*J;
            Face.Disc(Belly(Turn,-13.)+Out*.7,V(cos(Turn),.3*sin(Turn),-.206).GetSafeNormal(),8.5,J?Coral:Gold,4);
        }
        const FBench Silk=Loose();
        for(int J:{-1,0,1})
        {
            const double Y=26.*J+10.,Rise=J?24.:34.;
            const int Steam=Silk.Mark();
            auto Curl=[&](double T,double Edge){return On(Y+6.*sin(5.*T+J)+Edge*(1.-.7*T),30.+Rise*T,4.);};
            Silk.Band(9,[&](double T){return Curl(T,4.);},[&](double T){return Curl(T,-4.);},Tone(Pale,.86f),Pale);
            Silk.Stir(Steam,[&](V P){return .014*FMath::Max(0.,P.Z-O.Z-30.);});
        }
        break;
    }
    case 13:
        // Something grilled, whole, on a stick.
        for(double S:{-1.,1.})Lath(Face,On(94.*S,-38.),On(94.*S,6.),4.,6.,L.Timber);
        Lath(Face,On(-118.,2.,2.),On(118.,2.,2.),2.8,3.,Cane);
        Sawn(Face,On(0,0,2.),1.,{{-60.,2.},{-29.,-21.},{10.,-28.},{51.,-19.},{80.,2.},{51.,23.},{10.,31.},{-29.,24.}},9.,Coral,true,2);
        Leaf(Face,On(42.,-11.,11.5),On(-40.,-1.,11.5),10.,1.,FPaint(0xffc27a,.6f),FPaint(0xffc27a,.6f),.4,6);
        for(double S:{-1.,1.})Leaf(Face,On(-44.,2.,3.),On(-84.,2.+30.*S,3.),12.,4.,Coral,Tone(Coral,.75f),.6,5,4.,.8,.1*S);
        for(int J=0;J<3;++J)Lath(Face,On(-18.+20.*J,20.,10.6),On(-9.+20.*J,3.,10.6),2.6,1.4,Ink);
        Stud(On(54.,6.,10.6),6.6,1.6,Pale,14);
        Stud(On(55.,6.,11.8),3.3,1.2,Ink,10);
        break;
    case 14:
    {
        // Breakfast at any hour, in a pan with a rolled rim.
        const FPaint Iron(0x5a4650,.4f,.3f);
        Face.Spun(On(-24.,6.),Out,32,{{0.,40.5,Tone(Ink,.8f)},{8.,44.,Ink},{11.6,45.6,Tone(Ink,1.6f)},{12.4,44.4,Tone(Ink,1.6f)},{11.4,42.6,Iron},
            {9.6,38.,Tone(Iron,.8f)},{9.6,0.,Iron}});
        Sawn(Face,On(-24.,6.,9.6),1.,{{-31.,-6.},{-13.,-30.},{16.,-27.},{34.,-9.},{29.,18.},{7.,32.},{-22.,23.}},2.4,FPaint(0xfff6e2,.5f),false,2);
        Face.Globe(On(-22.,6.,12.),V(7,12,12),FPaint(0xffa22e,.35f,0.f,.15f),16);
        Lath(Face,On(18.,6.,2.),On(112.,18.,2.),6.,8.,Ink);
        Lath(Face,On(70.,12.6,2.),On(114.,18.3,2.),7.5,9.,Coral);
        break;
    }
    case 15:
    {
        // Melon by the slice. The rind rolls over into the white, and the flesh swells towards
        // the middle. Each cut is a radius and how far it stands out from the wall.
        const FPaint Rind(0x3f8f4e,.5f),White(0xe8f3c8,.6f),Flesh(0xf0493f,.5f);
        auto Slice=[&](std::initializer_list<FVector2D> Cuts,const FPaint& Low,const FPaint& High)
        {
            const FVector2D* Cut=Cuts.begin();
            const int Rows=int(Cuts.size())-1;
            Face.Sheet(24,Rows,[&](double U,double T)
            {
                const int Row=FMath::Min(Rows-1,int(Rows*T));
                const FVector2D Here=FMath::Lerp(Cut[Row],Cut[Row+1],Rows*T-Row);
                const double Turn=(.5*U-.25)*Tau+.16;
                return On(Here.X*sin(Turn),20.-Here.X*cos(Turn),Here.Y);
            },[&](double,double T){return Blend(Low,High,float(T));});
        };
        Slice({{58.,0.},{58.,7.},{56.,10.},{51.,10.8}},Tone(Rind,.6f),Rind);
        Slice({{51.,10.8},{45.,11.3}},White,White);
        Slice({{45.,11.3},{26.,12.8},{0.,13.4}},Flesh,Tone(Flesh,1.06f));
        for(int J=0;J<6;++J)
        {
            const double A=.16+.44*(J-2.5),R=J%2?33.:20.;
            const V Pip=On(R*sin(A),20.-R*cos(A),J%2?12.5:13.1);
            Leaf(Face,Pip,Pip+V(0,8.*sin(A),-8.*cos(A)),2.8,1.,Ink,Ink,.6,3);
        }
        break;
    }
    case 16:
    {
        // Thread, and the needle for it.
        for(double Up:{-33.,41.})Face.Box(On(-46.,Up,14.),V(13,36,5),Cane);
        for(int J=0;J<5;++J)
        {
            // Wound tight, and squeezed where one colour meets the next.
            const FPaint Yarn(Vats[J],.7f);
            Face.Spun(On(-46.,-28.+12.8*J,14.),16,{{0.,18.4,Tone(Yarn,.62f)},{2.2,20.4,Yarn},{6.4,21.2,Yarn},{10.6,20.4,Yarn},{12.8,18.4,Tone(Yarn,.62f)}});
        }
        const FPaint Steel(0xe9edf2,.3f,.6f);
        Face.Spun(On(11.,-39.,7.6),V(0,86,81).GetSafeNormal(),8,{{0.,0.,Steel},{16.,1.9,Steel},{64.,2.9,Steel},{116.,2.8,Steel}});
        Face.Hoop(On(102.,46.,7.),Out,6.,1.8,Steel,16,4);
        const FBench Silk=Loose();
        const int Thread=Silk.Mark();
        auto Slack=[&](double T,double Edge){return On(-28.+130.*T,12.+34.*T-52.*T*(1.-T)*(1.+.6*sin(9.*T))+Edge,11.);};
        Silk.Band(20,[&](double T){return Slack(T,-1.8);},[&](double T){return Slack(T,1.8);},FPaint(Vats[0]),FPaint(Vats[0]));
        Silk.Stir(Thread,[&](V P){const double T=FMath::Clamp((P.Y+28.)/130.,0.,1.);return 2.*T*(1.-T);});
        break;
    }
    case 17:
        // Pearl buttons. The ribs of the shell are round at the lip, and the middle one lies
        // over its neighbours.
        for(int J:{-3,3,-2,2,-1,1,0})
        {
            const int Rank=3-FMath::Abs(J);
            const double A=.38*J,Long=88.-4.*FMath::Abs(J);
            const FPaint Rib0=J&1?Pale:FPaint(0xf0718f,.55f);
            Leaf(Face,On(0,-34.,1.2*Rank),On(Long*sin(A),-34.+Long*cos(A),4.6*Rank),17.,3.2,Rib0,Tone(Rib0,.78f),.78,6,3.,.6);
        }
        Sawn(Face,On(0,0,8.),1.,{{-30.,-38.},{30.,-38.},{17.,-20.},{-17.,-20.}},5.,FPaint(0xf0718f,.55f));
        Face.Globe(On(0,-24.,18.),V(10.),FPaint(0xfffaf0,.15f,.1f,.35f),16);
        break;
    case 18:
    {
        // Hats. The crown is a dome of felt, and the ribbon goes round it.
        auto Swell=[](double Far){return 6.+13.5*FMath::Pow(FMath::Max(0.,1.-Far*Far),.75);};
        Face.Sheet(16,4,[&](double U,double T)
        {
            const double Turn=(.25+.5*U)*Tau,Far=FMath::Min(1.,(1.-T)/.75);
            return On(46.*Far*sin(Turn),-22.-46.*Far*cos(Turn),T<.25?24.*T:Swell(Far));
        },[&](double,double T){return Tone(L.Trim,T<.1?.7f:float(.88+.24*T));});
        Sawn(Face,On(0,-25.,3.),1.,{{110.,0.},{86.,8.4},{32.,13.},{-32.,13.},{-86.,8.4},{-110.,0.},{-86.,-8.4},{-32.,-13.},{32.,-13.},{86.,-8.4}},9.,L.Trim,true,2);
        Face.Sheet(12,1,[&](double U,double T)
        {
            const double Up=9.+12.*T,Y=(2.*U-1.)*.985*FMath::Sqrt(46.*46.-Up*Up);
            return On(Y,Up-22.,Swell(FMath::Sqrt(Y*Y+Up*Up)/46.)+1.1);
        },[&](double,double T){return Tone(Pale,float(.86+.18*T));});
        const FBench Silk=Loose();
        const int Bow=Silk.Mark();
        for(int J:{0,1})Silk.Quad(On(96.,-26.+14.*J,13.),On(100.,-14.+14.*J,13.),On(44.,-2.,8.4),On(44.,-11.,8.4),J?Pale:Tone(Pale,.86f));
        Silk.Stir(Bow,[&](V P){return .008*FMath::Max(0.,P.Y-44.);});
        break;
    }
    case 20:
    {
        // Gliders, rocking on the pin that holds them.
        Lath(Face,On(-4.,-38.,2.),On(-4.,8.,2.),3.2,5.,L.Timber);
        const FBench Silk=Loose();
        const int Dart=Silk.Mark();
        const V Nose=On(112.,14.,10.),Fold=On(-62.,8.,10.);
        Silk.Quad(Nose,On(-100.,50.,8.),Fold,Fold,Pale);
        Silk.Quad(Nose,Fold,On(-46.,-24.,12.),On(-46.,-24.,12.),Tone(Pale,.7f));
        Silk.Quad(Nose,Fold,On(-108.,-14.,18.),On(-108.,-14.,18.),L.Cloth);
        Silk.Stir(Dart,[&](V P){return .0026*(P.Y+4.);});
        break;
    }
    case 21:
        // Pinwheels.
        for(int J:{-1,0,1})
        {
            const double R=J?29.:46.;
            const V Hub=On(80.*J,J?-4.:5.,8.);
            Lath(Face,On(80.*J,-38.,3.),Hub-V(3,0,0),2.6,3.,L.Timber);
            Pinwheel(Face,Hub,R,.4*J,L.Cloth,Pale);
        }
        break;
    case 22:
    {
        // Letters, by swallow.
        const FPaint Blue(0x2a3f7c,.5f),Dark=Tone(Blue,.7f);
        Lath(Face,On(4.,-38.,1.),On(4.,2.,1.),3.,4.,L.Timber);
        // Full in the breast, with the red of the throat laid along the same fold.
        const FBlade Body{On(-38.,-4.,4.),On(60.,12.,4.),13.,6.,.62,6.,.75,.04};
        Leaf(Face,Body,Blue,Pale,8);
        Face.Sheet(2,4,[&](double A,double T)
        {
            const double Wide=.66*FMath::Pow(sin(UE_DOUBLE_PI*(.1+.86*T)),.6);
            return Body.At(FMath::Lerp(.66,.985,T),(1.-2.*A)*Wide)+Out;
        },[&](double,double){return Coral;});
        // The wings come out from under the shoulder and bend back like a scythe.
        const FBench Silk=Loose();
        int Feathers=Silk.Mark();
        Leaf(Silk,On(22.,7.,9.),On(-66.,52.,9.),13.,4.,Blue,Dark,.34,8,0.,.9,-.12);
        Leaf(Silk,On(22.,3.,10.),On(-58.,-38.,10.),13.,4.,Dark,Blue,.34,8,0.,.9,.12);
        Silk.Stir(Feathers,[&](V P){return .0075*FMath::Abs(P.Z-O.Z-5.);});
        Feathers=Silk.Mark();
        for(double S:{-1.,1.})Leaf(Silk,On(-30.,-3.,8.),On(-112.,-6.+20.*S,8.),6.,2.,Blue,Dark,.3,7,0.,1.1,.08*S);
        Silk.Stir(Feathers,[&](V P){return .0035*FMath::Max(0.,-32.-P.Y);});
        break;
    }
    case 24:
        // Bottles on a dark shelf, each with a light of its own.
        Sawn(Face,On(0,0),1.,{{-108.,-36.},{108.,-36.},{108.,6.},{68.,42.},{-68.,42.},{-108.,6.}},3.,Ink);
        Face.Box(On(0,-37.,19.),V(19,100,2.5),Cane);
        for(int J=0;J<4;++J)Ware(Face,H,L,On(-76.+50.*J,-34.5,20.),J==1?34.:J==2?30.:23.,J);
        break;
    case 25:
        // Crystal, as it comes out of the ground.
        for(int J:{-2,2,-1,1,0})
        {
            const double A=.42*J,Long=J==0?66.:J&1?54.:44.,R=J==0?13.:10.;
            const V Foot=On(9.*J,-36.,12.),Neck=Foot+V(0,Long*sin(A),Long*cos(A));
            Crystal(Face,Foot,Neck,R,FPaint(J==0?0xfff0c8:J&1?0x74ecd2:0xf59ac0,.2f,.14f,.45f));
        }
        Sawn(Face,On(0,0,16.),1.,{{-72.,-38.},{72.,-38.},{42.,-20.},{-42.,-20.}},6.,Ink);
        break;
    case 26:
    {
        // Mother of pearl. One whorl winds in to the eye, and every turn is laid over the
        // edge of the turn outside it. The flame marks fade towards the middle.
        constexpr double Turns=26.;
        const V Eye=On(-4.,16.,2.);
        const FPaint Flame(0xc9533f,.5f),Blush(0xffd9c8,.6f);
        Face.Sheet(60,3,[&](double U,double T)
        {
            const double J=Turns*U,A=.5*J-1.2,R=60.*exp(-.11*J),Out0=R*FMath::Lerp(1.,.2516,T);
            return Eye+V(.4*J+5.03*T+.12*R*sin(UE_DOUBLE_PI*T),Out0*cos(A),Out0*sin(A));
        },[&](double U,double T)
        {
            const double Mark0=FMath::Pow(.5+.5*cos(Tau*(Turns*U-.5)/3.),4.)*(1.-.85*T)*(1.-.5*U);
            return Tone(Blend(Blend(Pale,Blush,float(U)),Flame,float(Mark0)),float(1.-.22*T));
        });
        Stud(Eye+Out*9.6,3.8,6.2,Blush,10);
        const FBench Silk=Loose();
        const int Arms=Silk.Mark();
        for(int J=0;J<5;++J)
            Leaf(Silk,On(8.-2.*J,-34.+8.*J,6.+J),On(-78.+7.*J*(J-3),-38.+13.*J,6.+J),5.,2.,FPaint(0xf0a39a),FPaint(0xd9707a),.3,6,0.,1.,J%2?.1:-.1);
        Silk.Stir(Arms,[&](V P){return .005*FMath::Max(0.,2.-P.Y);});
        Stud(On(4.,-14.,12.6),6.2,1.6,Pale,14);
        Stud(On(3.,-14.,13.8),3.1,1.2,Ink,10);
        break;
    }
    case 28:
        // Spectacles and star charts. An owl.
        for(double S:{-1.,1.})
        {
            Leaf(Face,On(32.*S,26.,1.),On(60.*S,-30.,1.),15.,4.,L.Trim,Tone(L.Trim,.7f),.4,6,4.,.9,.1*S);
            Leaf(Face,On(24.*S,28.,2.),On(33.*S,56.,2.),9.,4.,L.Trim,Tone(L.Trim,.8f),.25,4,3.,1.,.06*S);
        }
        Sawn(Face,On(0,0),1.,{{-26.,-40.},{26.,-40.},{41.,-12.},{39.,21.},{24.,40.},{-24.,40.},{-39.,21.},{-41.,-12.}},9.,Pale,true,2);
        for(int Row=0;Row<2;++Row)for(int J=0;J<=2+Row;++J)
            Face.Disc(On(16.4*(J-.5*(2+Row)),-11.-13.*(1-Row),9.8+.5*Row),Out,9.5,Row?L.Cloth:L.Trim,12,-.25*Tau,.25*Tau);
        for(double S:{-1.,1.})
        {
            const FPaint Lens(0xffd76e,.3f,.1f,.9f);
            Face.Spun(On(16.*S,18.,8.),Out,22,{{0.,14.2,Tone(L.Timber,.7f)},{2.,15.2,L.Timber},{3.4,13.6,Tone(L.Timber,1.4f)},{3.2,12.2,L.Timber},
                {3.2,12.2,Tone(Lens,.7f)},{4.6,6.,Lens},{5.,0.,Lens}});
            Stud(On(15.*S,18.,12.8),5.5,1.6,Ink,14);
        }
        Leaf(Face,On(0,14.,8.6),On(0,-3.,8.6),5.,5.,Gold,Tone(Gold,.7f),.3,5,3.4,.9);
        break;
    case 29:
    {
        // Lamps, and the moth that comes to every one of them.
        const FPaint Dust(0xffe9b8,0.f,0.f,.3f),Dusk(0xb7a2f0,0.f,0.f,.2f);
        const FBench Silk=Loose();
        const int Wings=Silk.Mark();
        for(double S:{-1.,1.})
        {
            // The broad pair lies clear over the lower one, and both leave from inside the body.
            const FBlade Fore{On(4.*S,10.,9.),On(110.*S,46.,9.),27.,5.,.66,0.,.62,.06*S};
            Leaf(Silk,On(4.*S,4.,5.),On(76.*S,-36.,5.),20.,4.,Dusk,Tone(Dusk,.75f),.62,7,0.,.55,-.06*S);
            Leaf(Silk,Fore,Dust,Tone(Dust,.8f),8);
            // An eye is painted on the wing, so it takes the fold and the sway of it.
            auto Spot=[&](double R,double Lift,const FPaint& Stain)
            {
                constexpr double Along=.63;
                const double Long=(Fore.Tip-Fore.Root).Size(),Wide=Fore.Half*Fore.Swell(Along);
                Silk.Sheet(16,1,[&](double U,double T)
                {
                    const double Turn=U*Tau,Reach=R*(1.-T);
                    return Fore.At(Along+Reach*cos(Turn)/Long,Reach*sin(Turn)/Wide)+Out*Lift;
                },[&](double,double){return Stain;});
            };
            Spot(11.,.7,FPaint(0x3a2c6a));
            Spot(6.,1.4,FPaint(0xffc24a,0.f,0.f,1.f));
        }
        Silk.Stir(Wings,[&](V P){return .004*FMath::Max(0.,FMath::Abs(P.Y)-5.);});
        Face.Spun(On(0,-38.,8.),12,{{-1.,0.,Tone(L.Timber,.8f)},{2.,4.2,Tone(L.Timber,.8f)},{22.,6.4,L.Timber},{44.,8.2,L.Timber},{54.,7.2,Tone(L.Timber,1.3f)},{58.,4.,L.Timber}});
        Face.Globe(On(0,24.,9.),V(9,10,9),Honey,12);
        for(double S:{-1.,1.})
        {
            const V Feeler[]={On(4.*S,30.,9.),On(8.*S,44.,10.),On(24.*S,54.,9.)};
            Face.Tube(6,5,[&](int J){return FKnot{Spline(Feeler,3,J/6.),J<6?1.9-.18*J:0.};},Honey,Honey);
        }
        break;
    }
    default:break;
    }
}

// The wall over a door, with the guild's brow and sign. It spans from jamb to jamb
// and never dips into the doorway, which is exactly the gap between the bays.
static void Doorhead(const FShop& Shop,int Rear)
{
    constexpr double Head=246.;
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const FBench Wood=Shop.Wood(Shop.F.Head[Rear]);
    const FBench Face=Wood.Facing(Rear*UE_DOUBLE_PI),Room=Wood.Facing((Rear+1)*UE_DOUBLE_PI);
    const double X=H.Depth,Side=H.Gap+10.,Long=H.Gap+24.,Eaves=H.Eaves();
    const FPaint Shade=Tone(L.Plaster,.8f);
    Daub(Face,H,L,X,-Side,Side,Head+8.,H.Top-20.);
    Boards(Room,30.9-X,-Side,Side,Head+8.,Eaves,1,Shade);
    for(int S:{-1,1})
        Face.Quad(V(X-15+15*S,S*Side,Head+8),V(X-15-15*S,S*Side,Head+8),V(X-15-15*S,S*Side,Eaves),V(X-15+15*S,S*Side,Eaves),Shade);
    Face.Quad(V(X-30,-H.Gap,Eaves),V(X,-H.Gap,Eaves),V(X,H.Gap,Eaves),V(X-30,H.Gap,Eaves),L.Timber);
    Face.Box(V(X-12.4,0,Head+8),V(21.6,Long,8),L.Timber);
    auto Low=[&](double A){return V(X+9.8,Long*(2.*A-1.),Head+2.);};
    auto High=[&](double A){const double U=2.*A-1.;return V(X+9.8,Long*U,Head+Brow(H.District,FMath::Abs(U)));};
    auto Heel=[&](double A){return High(A)-V(9.8,0,0);};
    // Two are straight and one is cut to a peak. The curves are faired, and thirty cuts
    // put one in every notch of the dyers' scallops.
    const int Cuts=H.District==Pilots || H.District==Cooks?1:H.District==Kitewrights?2:30;
    if(Cuts>2)
    {
        Face.Band(Cuts,Low,High,L.Trim,Tone(L.Trim,1.15f));
        Face.Band(Cuts,High,Heel,L.Trim,Tone(L.Trim,.7f));
    }
    else
    {
        Face.Strip(Cuts,Low,High,L.Trim,Tone(L.Trim,1.15f));
        Face.Strip(Cuts,High,Heel,L.Trim,Tone(L.Trim,.7f));
    }
    Face.Box(V(X+1.6,0,H.Top+1),V(6,H.Gap,22),L.Timber,2);
    Lath(Face,V(X+7.6,-H.Gap,H.Top-14),V(X+7.6,H.Gap,H.Top-14),2.4,2.,Honey);
    // The guild's plaque faces the square. The road gets the trade of the house.
    const double R=FMath::Clamp(.5*(H.Top-262.),16.,30.);
    if(Rear)Sign(Shop);
    else Emblem(Face,H,L,V(X+11,0,H.Top-16.-R),R);
    // The threshold is only laid on the ground.
    Shop.Wood(Shop.F.Ground).Facing(Rear*UE_DOUBLE_PI).Box(V(X-6,0,.6),V(28,H.Gap,2),Slate,4|8|32);
}

// The triangle under the rake is the largest blank face a house turns to the lane.
// Each guild fills it with work of its own, lit from behind where that makes sense,
// and no two houses on a square compose it alike. The verge shelters all of it.
static void Attic(const FBench& Face,const FHall& H,const FLook& L,int Far)
{
    const V Out=V::ForwardVector;
    const FPaint Lit(0xffb450,.45f,.05f,.55f),Copper(0xc7703f,.4f,.5f),Night(0x2a285c,.6f),Moon(0xffe3a0,.4f,.1f,.95f);
    const int Unit=H.Unit&3;
    const double Room=H.Attic();
    // Y runs along the gable and Up from the sill. Room is the clear height in the middle.
    auto On=[&](double Y,double Up,double X=2.5){return V(H.Width+X,Y,H.Top+8.+Up);};
    auto Round=[&](double A,double R,double Up=0.,double X=2.5){return On(R*sin(A),Up+R*cos(A),X);};
    // A rail follows either rake, for the houses that hang things up here.
    auto Rake=[&](double Y){return Room-6.-H.Fall*FMath::Abs(Y);};
    auto Rails=[&](double Wide)
    {
        for(double E:{-1.,1.})Lath(Face,On(0.,Rake(0.)),On(E*Wide,Rake(Wide)),3.,9.,L.Timber);
    };
    // A skein of yarn, with a twist in it.
    auto Swag=[&](double Y,double Long,double R,const FPaint& Paint)
    {
        Face.Spun(On(Y,Rake(Y),12.),V::UpVector,8,{{-Long,0.,Tone(Paint,.6f)},{-.9*Long,.6*R,Tone(Paint,.74f)},{-.62*Long,R,Paint},{-.3*Long,.7*R,Paint},
            {0.,.24*R,Tone(Paint,.84f)}},.2,2.4/Long,.7f);
    };
    // The larder, plaited in fours. Bulb is how long each one is for its breadth, and every
    // tier sits over the gaps in the tier below.
    auto Plait=[&](double Y,double Long,double R,double Bulb,const FPaint& Paint)
    {
        const int Tiers=FMath::Clamp(int(Long/(Bulb*R)+.5),2,6);
        const double Rise=.94*Long/Tiers;
        const FPaint Nip=Tone(Paint,.4f);
        TArray<FTurn,TInlineAllocator<14>> Rings;
        Rings.Add({-Long,0.,Nip});
        for(int J=0;J<Tiers;++J)
        {
            Rings.Add({(J+.45)*Rise-Long,J?R:.84*R,Paint});
            Rings.Add({(J+1.)*Rise-Long,.45*R,Nip});
        }
        Rings.Add({0.,.1*R,Tone(Pale,.7f)});
        Face.Spin(On(Y,Rake(Y),12.),V::UpVector,8,Rings.GetData(),Rings.Num(),.28,.25*UE_DOUBLE_PI/Rise,.62f);
    };
    switch(H.District)
    {
    case Lanternwrights:
    {
        // Paper lanterns as wide as a cart, half let into the boards.
        struct FBulb {double Y,Wide,Tall;};
        static constexpr FBulb Sets[][3]={{{0.,76.,.4}},{{0.,36.,.38},{-84.,27.,.25},{84.,27.,.25}},{{0.,116.,.3}},{{-52.,40.,.34},{52.,40.,.34}}};
        for(const FBulb& Bulb:Sets[Unit])
        {
            if(Bulb.Wide<=0.)continue;
            const double Tall=Bulb.Tall*Room,Deep=FMath::Min(Bulb.Wide,42.),Mid=Tall+9.;
            // Half of a shell, from wall to wall round the front of it.
            auto Shell=[&](double U,double R,double Up)
            {
                const double A=UE_DOUBLE_PI*(U-.5);
                return On(Bulb.Y+Bulb.Wide*R*sin(A),Up,1.5+Deep*R*cos(A));
            };
            const bool Large=Bulb.Wide>45.;
            const int Cols=Large?16:12;
            Face.Sheet(Cols,Large?8:6,[&](double U,double T){return Shell(U,FMath::Sqrt(1.-.7*FMath::Square(2.*T-1.)),Mid+Tall*(2.*T-1.));},[&](double U,double T)
            {
                // The ribs draw the paper in, and the light falls off towards the hoops.
                const double Rib0=.93-.07*cos(UE_DOUBLE_PI*Cols*U);
                return Tone(Blend(Lit,L.Cloth,float(.62*FMath::Pow(FMath::Abs(2.*T-1.),1.6))),float(Rib0));
            });
            for(double E:{-1.,1.})Face.Sheet(12,4,[&](double U,double T)
            {
                // A turned cap: across the under side, up the rounded edge, and back over the top.
                const double Reach=.6*FMath::Min(1.,4.*FMath::Min(T,1.-T))+.03*sin(UE_DOUBLE_PI*T);
                return Shell(U,Reach,Mid+E*(Tall+3.)+FMath::Clamp(16.*T-8.,-4.,4.));
            },[&](double,double T){return Tone(L.Timber,float(.7+.6*T));});
        }
        break;
    }
    case Pilots:
        if(Unit==1)
        {
            // Loading doors, braced in white, with a lamp left on behind them.
            const double Half=48.,Tall=.72*Room;
            Face.Quad(On(-Half,0.),On(Half,0.),On(Half,Tall),On(-Half,Tall),L.Skirt,Tone(L.Skirt,1.25f));
            for(double E:{-1.,1.})
            {
                Lath(Face,On(5.*E,2.),On((Half-4.)*E,Tall-2.),3.2,3.,Pale);
                Lath(Face,On((Half-4.)*E,2.),On(5.*E,Tall-2.),3.2,2.2,Pale);
                Lath(Face,On(Half*E,-4.),On(Half*E,Tall+4.),4.,5.,Pale);
            }
            for(double Up:{0.,Tall})Lath(Face,On(-Half,Up),On(Half,Up),4.,5.6,Pale);
            Lath(Face,On(0.,3.),On(0.,Tall-3.),1.8,1.2,Lit);
            break;
        }
        if(Unit==2)
        {
            // The wheel of the boat that this house was built from.
            const double R=.36*Room;
            const V O=On(0.,.49*Room);
            Face.Spun(O,Out,28,{{0.,.96*R,Tone(Lit,.7f)},{.6,0.,Tone(Lit,1.1f)}});
            Helm(Face,O+Out*7.,R,L.Timber,L.Trim);
            break;
        }
        Opening(Face,H,L,On(0.,.48*Room),.6*Room,.6*Room,Far);
        break;
    case KoiKeepers:
        if(Unit==1)
        {
            // A lotus, open to the lane.
            Face.Disc(On(0.,0.),Out,.5*Room,Lit,24,.25*Tau,.75*Tau);
            for(int J:{-3,3,-2,2,-1,1,0})
            {
                const int Rank=3-FMath::Abs(J);
                const FPaint Petal=Blend(L.Cloth,Pale,.16f*Rank);
                Leaf(Face,Round(.4*J,.1*Room,0.,3.+1.5*Rank),Round(.4*J,(.66+.07*Rank)*Room,0.,3.+6.*Rank),.17*Room,3.6,Petal,Tone(Petal,.8f),
                    .6,6,3.,.8);
            }
            break;
        }
        if(Unit==2)
        {
            // Waves piling up to the ridge, each with a lamp behind it.
            for(int Row=3;Row>=0;--Row)for(int J=0;J<=3-Row;++J)
            {
                const V O=On((J-.5*(3-Row))*.56*Room,.19*Room*Row,9.-2.*Row);
                for(int Ring=0;Ring<3;++Ring)
                    Face.Disc(O+Out*(.6*Ring),Out,(.3-.09*Ring)*Room,Ring==0?L.Tile:Ring==1?Pale:Lit,18-2*Ring,.25*Tau,.75*Tau);
            }
            break;
        }
        // Ripples across a pond, from the sill to the rake.
        Face.Disc(On(0.,1.),Out,.86*Room,Lit,34,.25*Tau,.75*Tau);
        for(double S:{1.,.7,.4})
            Face.Halo(On(0.,1.,5.),Out,.86*Room*S,S==1.?5.:3.,4.2,S==1.?L.Trim:L.Timber,S==1.?34:24,.25*Tau,.75*Tau);
        for(int J=-2;J<=2;++J)
            Lath(Face,Round(.46*J,.34*Room,1.,4.),Round(.46*J,.86*Room,1.,4.),2.4,4.,L.Timber);
        break;
    case Cooks:
    {
        if(Unit==0)
        {
            // This kitchen never closes, and its heat leaves through the louvres.
            const double Tall=.8*Room;
            Face.Quad(On(-118.,0.),On(118.,0.),On(52.,Tall),On(-52.,Tall),FPaint(0xff8a34,.6f,0.f,.8f),FPaint(0xc23a20,.6f,0.f,.4f));
            for(int J=0;J<=6;++J)
            {
                const double Half=FMath::Lerp(124.,58.,J/6.),Up=Tall*J/6.;
                Lath(Face,On(-Half,Up),On(Half,Up),3.8,7.,J%6?L.Timber:L.Trim);
            }
            for(double E:{-1.,1.})Lath(Face,On(121.*E,-3.),On(55.*E,Tall+3.),4.,8.,L.Trim);
            break;
        }
        if(Unit==2)
        {
            // The three pans that are only for weddings.
            for(int J:{-1,0,1})
            {
                const double R=(J?.25:.36)*Room;
                const V O=On(84.*J,R+8.,3.);
                const FPaint Rim=Tone(Copper,1.4f);
                Face.Spun(O,Out,30,{{0.,.9*R,Tone(Copper,.6f)},{6.,R,Copper},{7.6,1.03*R,Rim},{7.8,.97*R,Rim},{4.6,.84*R,Tone(Copper,.45f)},{4.,0.,Tone(Copper,.7f)}});
                Lath(Face,O+V(4.,0.,R-2.),O+V(4.,0.,1.4*R),4.,5.,L.Timber);
            }
            break;
        }
        // Peppers, garlic and corn, or onions, squash and beans. The longest strings
        // hang in the middle, so that all of them end on one line.
        static constexpr uint32 Larder[][3]={{0xd8402f,0xf4e3bd,0xf0a02e},{0xf0a02e,0xb0507e,0x7fa23c}};
        static constexpr double Bulbs[][3]={{2.6,1.7,3.4},{1.7,2.1,3.4}};
        const double Gap=.95*Room/4.;
        Rails(4.4*Gap);
        for(int J=-4;J<=4;++J)
        {
            const int Kind=FMath::Abs(J)%3;
            Plait(Gap*J,Rake(Gap*J)-10.-5.*(J&1),.36*Gap,Bulbs[Unit/2][Kind],FPaint(Larder[Unit/2][Kind],.6f));
        }
        break;
    }
    case Dyers:
    {
        // The loft stands open to the wind, and this week's work is hung in it.
        const double Wide=.56*H.Depth,Gap=.27*Wide,Eave=Rake(Wide)+7.;
        Sawn(Face,On(0.,0.,1.8),1.,{{-Wide,0.},{Wide,0.},{Wide,Eave},{0.,Room-1.},{-Wide,Eave}},1.,FPaint(0x3a2433,.9f),false);
        Rails(Wide);
        for(double E:{-1.,1.})Lath(Face,On(E*Wide,-3.),On(E*Wide,Eave),4.,6.,L.Trim);
        for(int J=-3;J<=3;++J)
        {
            const double Y=Gap*J,Pin=Rake(Y);
            const FPaint Wet(Vats[(J+3+H.Unit+2*Far)%6],.82f);
            if(Unit==1)Swag(Y,.62*Pin,.24*Gap,Wet);
            else if(Unit==0)
            {
                // Pegged at both corners along the rake, so that the wet hem hangs level.
                const double Hem=J&1?10.:4.,Half=.4*Gap;
                Swathe(Face,On(Y-Half,Hem,9.),On(Y+Half,Hem,9.),On(Y+Half,Rake(Y+Half),9.),On(Y-Half,Rake(Y-Half),9.),V(5.5,0,0),2,4,
                    Wet,Blend(Wet,Pale,.65f));
            }
            else if(J<3)
            {
                // Looped from peg to peg, each length sagging under its own water.
                auto Line=[&](double T){return FMath::Lerp(Pin,Rake(Y+Gap),T)-.7*Room*T*(1.-T);};
                Face.Band(12,[&](double T){return On(Y+Gap*T,Line(T)-9.-.6*Room*T*(1.-T),9.);},[&](double T){return On(Y+Gap*T,Line(T),9.);},Wet,Blend(Wet,Pale,.5f));
            }
        }
        break;
    }
    case Kitewrights:
        if(Unit==1)
        {
            // Three pinwheels, cut from offcuts of the same sail.
            for(int J:{-1,0,1})
            {
                const double R=(J?.27:.42)*Room;
                Pinwheel(Face,On(82.*J,R+6.,5.),R,.3*J+.4*Far,L.Cloth,Pale);
            }
            break;
        }
        if(Unit==2)
        {
            // A sail set like a sunrise.
            const FPaint* const Panels[]={&L.Cloth,&Pale,&L.Trim};
            for(int J=0;J<9;++J)
            {
                const double A=.32*(J-4);
                const FPaint& Panel=*Panels[J%3];
                Face.Quad(Round(A-.16,.9*Room),Round(A-.16,.2*Room),Round(A+.16,.2*Room),Round(A+.16,.9*Room),Tone(Panel,.75f),Panel);
                if(J)Lath(Face,Round(A-.16,.2*Room),Round(A-.16,.92*Room),2.2,5.,L.Timber);
            }
            Face.Disc(On(0.,0.,4.),Out,.2*Room,Lit,22,.25*Tau,.75*Tau);
            break;
        }
        // The first kite that the guild ever flew, nailed up for luck.
        for(double E:{-1.,1.})
        {
            // Quartered in two colours. All four papers are slack along the spar they share.
            const V Nose=On(0.,.97*Room),Foot=On(0.,2.),Keel=On(0.,.6*Room,16.),Wing=On(104.*E,.58*Room),Slack(-5.,0,0);
            const FPaint& High=E>0.?L.Cloth:Pale;
            const FPaint& Low=E>0.?Pale:L.Cloth;
            Swathe(Face,E>0.?Keel:Wing,E>0.?Wing:Keel,Nose,Nose,Slack,3,3,High,Tone(High,.84f));
            Swathe(Face,E>0.?Wing:Keel,E>0.?Keel:Wing,Foot,Foot,Slack,3,3,Low,Tone(Low,.84f));
            for(const V& End:{Nose,Foot})Lath(Face,End,Wing,2.4,4.,L.Timber);
        }
        break;
    case Glassblowers:
    {
        static constexpr uint32 Melt[]={0xffb45e,0xfff0b8,0x74ecd2,0x2fb9d6,0x5a72e6};
        if(Unit==1)
        {
            // Three lancets, warm at the foot and cold at the tip.
            for(int J:{-1,0,1})
            {
                const double Half=J?20.:24.,Tall=(J?.56:.86)*Room,Y=64.*J;
                Sawn(Face,On(Y,-2.),1.,{{-Half-5.,0.},{Half+5.,0.},{Half+5.,.72*Tall},{0.,Tall+8.},{-Half-5.,.72*Tall}},5.,L.Timber,false);
                for(int I=0;I<3;++I)
                {
                    const double Lo=.24*Tall*I,Hi=.24*Tall*(I+1)-2.;
                    Face.Quad(On(Y-Half,Lo,8.6),On(Y+Half,Lo,8.6),On(Y+Half,Hi,8.6),On(Y-Half,Hi,8.6),
                              FPaint(Melt[I],.25f,.1f,.55f),FPaint(Melt[I+1],.25f,.1f,.55f));
                }
                const V Tip=On(Y,Tall,8.6);
                Face.Quad(On(Y-Half,.72*Tall,8.6),On(Y+Half,.72*Tall,8.6),Tip,Tip,FPaint(Melt[4],.25f,.1f,.55f));
            }
            break;
        }
        if(Unit==2)
        {
            // A rose of eight petals, each blown in one breath.
            const double R=.42*Room;
            Face.Disc(On(0.,.48*Room)+Out*4.,Out,R-2.,L.Timber,30);
            for(int J=0;J<8;++J)
            {
                const double A=J*Tau/8.;
                const FPaint Pour(Melt[J%2?3:J%4?2:0],.25f,.1f,.55f);
                Leaf(Face,Round(A,.14*R,.48*Room,7.5),Round(A,.94*R,.48*Room,7.5),.31*R,4.,Pour,Tone(Pour,.75f),.62,6,0.,.6);
            }
            Face.Halo(On(0.,.48*Room,7.),Out,R,3.6,6.4,L.Trim,30);
            Face.Spun(On(0.,.48*Room,7.),Out,14,{{0.,.15*R,Tone(Honey,.6f)},{4.6,.17*R,Honey},{7.4,.1*R,Honey},{8.2,0.,Honey}});
            break;
        }
        // The great hall has a sun coming up over a glass sea.
        for(int J=0;J<10;++J)for(int Ring=0;Ring<3;++Ring)
        {
            const double A=.1*UE_DOUBLE_PI*(J-5),B=A+.1*UE_DOUBLE_PI,R0=(.08+.28*Ring)*Room,R1=R0+.27*Room;
            const FPaint Pour(Melt[Ring+(J+Ring)%2],.25f,.1f,.55f);
            Face.Quad(Round(A,R0),Round(B,R0),Round(B,R1),Round(A,R1),Pour,Tone(Pour,.72f));
        }
        for(int J=1;J<10;++J)
            Lath(Face,Round(.1*UE_DOUBLE_PI*(J-5),.08*Room),Round(.1*UE_DOUBLE_PI*(J-5),.91*Room),1.6,3.,L.Timber);
        Face.Halo(On(0.,0.,4.),Out,.91*Room,4.,3.2,L.Trim,30,.25*Tau,.75*Tau);
        break;
    }
    default:
    {
        if(Unit)
        {
            // Five nights of one moon, rising and setting.
            Face.Disc(On(0.,0.),Out,.88*Room,Night,32,.25*Tau,.75*Tau);
            Face.Halo(On(0.,0.,4.),Out,.88*Room,3.6,3.2,Honey,32,.25*Tau,.75*Tau);
            for(int J=-2;J<=2;++J)
            {
                const double Size=(J?.13:.18)*Room,Bite=(J&1?1.25:.6)*Size;
                const V Phase=Round(.52*J,.6*Room,0.,4.);
                Face.Disc(Phase,Out,Size,Moon,24);
                if(J)Face.Disc(Phase+V(1.2,J>0?Bite:-Bite,0.),Out,.98*Size,Night,24);
            }
            break;
        }
        // A sickle moon, and the star it is chasing.
        const double R=.4*Room;
        const V O=On(0.,.48*Room),Star=O+V(5.,.24*R,.15*R);
        Face.Disc(O,Out,R+6.,Night,36);
        Face.Disc(O+Out,Out,R,Moon,36);
        Face.Disc(O+V(2.2,.17*R,.105*R),Out,.8*R,Night,36);
        Face.Halo(O+Out*2.,Out,R+6.,3.2,3.8,Honey,36);
        for(const V& Ray:{V(0.,.34*R,0.),V(0.,0.,.34*R)})Leaf(Face,Star-Ray,Star+Ray,.09*R,2.,Moon,Moon,.5,6,0.,1.7);
    }
    }
}

// The short sides have no counter, so the timbering tells the guilds apart. The
// facing runs on behind the corner posts, which go with the fronts.
static void Gable(const FShop& Shop,int Far)
{
    // The window on the lane follows the one on the street: square, tall, or long and
    // low. A moon window keeps its shape and changes its size.
    static constexpr double Cuts[][2]={{74.,74.},{54.,84.},{112.,50.},{92.,62.}},Moons[]={74.,60.,86.,74.};
    constexpr int Planks=14;
    const FHall& H=Shop.H;
    const FLook& L=Shop.L;
    const FBench Face=Shop.Wood(Shop.F.Gable[Far]).Facing((Far-.5)*UE_DOUBLE_PI);
    const int Unit=H.Unit&3;
    const bool Full=H.District==KoiKeepers;
    const double W=Full?Moons[Unit]:Cuts[Unit][0],T=Full?W:Cuts[Unit][1];
    const double X=H.Width,Y=H.Depth-.5,Stud=.57*H.Depth,Plate=H.Top-20.,Eaves=H.Eaves();
    const V Mid(X,0,.5*H.Top+14.);
    Skirting(Face,H,L,X,-Y,Y);
    Walling(Face,H,L,Mid,W,T,-Y,Y);
    Opening(Face,H,L,Mid,W,T,H.Unit+1+2*Far);
    // Ends, top and the back of the attic only show once something beside them is gone.
    const FPaint Core=Tone(L.Plaster,.7f);
    const V Peak(X-15,0,H.Deck-41);
    Face.Quad(V(X-28,-Y,Eaves),V(X,-Y,Eaves),V(X,Y,Eaves),V(X-28,Y,Eaves),L.Timber);
    Face.Quad(V(X-15,Y,Eaves),V(X-15,-Y,Eaves),Peak,Peak,Tone(L.Skirt,.62f));
    for(int E:{-1,1})
    {
        Face.Quad(V(X-14+14*E,E*Y,-12),V(X-14-14*E,E*Y,-12),V(X-14-14*E,E*Y,Eaves),V(X-14+14*E,E*Y,Eaves),Core);
        Face.Quad(V(X-15,E*Y,Eaves),V(X+1,E*Y,Eaves),Peak+V(16,0,0),Peak,L.Timber);
        // Out from the middle of the wall, and up from the floor.
        auto On=[&](double Along,double Up,double Lift=0.){return V(X+Lift,E*Along,Up);};
        const double Post0=Stud+6.5,Post1=H.Depth-26.,Panel=.5*(Post0+Post1),Span=Post1-Post0;
        constexpr double Sole=70.;
        Lath(Face,On(Stud,68),On(Stud,Plate),6.5,6.,L.Timber);
        switch(H.District)
        {
        case Lanternwrights:
        case Cooks:
        {
            // Rails on the first house, then a brace, a painted lozenge and a ladder.
            const V Ring[]={On(Post1,.5*(Sole+Plate)),On(Panel,Plate),On(Post0,.5*(Sole+Plate)),On(Panel,Sole)};
            if(Unit==1)
            {
                Lath(Face,On(Post0,Sole),Ring[0],3.4,4.5,L.Timber);
                Lath(Face,Ring[0],On(Post0,Plate),3.4,4.5,L.Timber);
            }
            else if(Unit==2)
            {
                const V Lift(1.6,0,0);
                Face.Quad(Ring[3]+Lift,Ring[0]+Lift,Ring[1]+Lift,Ring[2]+Lift,L.Trim,Tone(L.Trim,.76f));
                for(int J=0;J<4;++J)Lath(Face,Ring[J],Ring[(J+1)%4],3.2,4.5,L.Timber);
            }
            else if(Unit==3)for(int J=1;J<5;++J)
            {
                const double Up=FMath::Lerp(Sole,Plate,.2*J);
                Lath(Face,On(Post0,Up),On(Post1,Up),3.4,4.5,L.Timber);
            }
            else for(double Up:{Mid.Z-.5*T,Mid.Z+.5*T})Lath(Face,On(W+5.,Up),On(Post1,Up),3.4,4.5,L.Timber);
            break;
        }
        case Pilots:
            if(Unit==2)
            {
                // A pair of skis on either side, waiting for the pass to close.
                for(double S:{-1.,1.})
                {
                    const double Along=Panel+11.*S,Tip=Mid.Z+78.;
                    Lath(Face,On(Along,Sole+3.,2.),On(Along-2.*S,Tip,2.),4.6,3.,S>0.?L.Cloth:L.Trim);
                    Lath(Face,On(Along-2.*S,Tip-1.,2.),On(Along+1.*S,Tip+16.,9.),4.,3.,Pale);
                }
                Lath(Face,On(Panel-26.,Mid.Z+30.,4.),On(Panel+26.,Mid.Z+30.,4.),3.,4.,L.Timber);
                break;
            }
            if(E<0)break;
            if(Unit==1)
            {
                // Net floats on a peg.
                for(int J=0;J<3;++J)
                {
                    const V Peg=On(Panel,Mid.Z+52.,8.),Ball=On(Panel+15.*(J-1),Mid.Z+(J==1?-22.:4.),11.);
                    Face.Rod(Ball,Peg,1.2,Pale,4);
                    Face.Globe(Ball,V(9.,12.,14.),J==1?L.Trim:FPaint(J?0xf2a24a:0x5fb7b0,.5f),14);
                }
                Face.Spun(On(Panel,Mid.Z+52.,1.),V::ForwardVector,12,{{0.,4.4,Tone(Honey,.6f)},{5.6,3.6,Honey},{7.6,6.2,Honey},{10.,5.4,Honey},{10.8,0.,Honey}});
                break;
            }
            // A ring buoy, quartered in two colours.
            for(int J=0;J<8;++J)
                Face.Hoop(On(Panel,Mid.Z,7.),V::ForwardVector,.3*Span,6.5,J%2?Pale:L.Cloth,4,8,J*Tau/8.,(J+1)*Tau/8.);
            break;
        case KoiKeepers:
            // Bamboo trained up the wall, or a branch of whatever flowers first.
            for(int J=0;J<3;++J)
            {
                const bool Bloom=Unit==1;
                const double Foot=Panel+(Bloom?4.:.3*Span)*(J-1),Head=Panel+.34*Span*(J-1),Top0=Plate-14.-26.*((J+Far)%3);
                const V A=On(Foot,Sole,5.),B=On(Head,Top0,5.);
                // A cane grows straight. A branch has a bend in it, and flowers all along that.
                const V Crook(0,Bloom?(J%2?-9.:7.)*E:0.,0);
                auto Stem=[&](double T){return FMath::Lerp(A,B,T)+Crook*sin(UE_DOUBLE_PI*T);};
                if(Bloom)Face.Tube(5,6,[&](int M){return FKnot{Stem(M/5.),M<5?3.6-.46*M:0.};},Tone(L.Timber,.8f),L.Timber);
                else Face.Rod(A,B,3.,FPaint(J==1?0x8fb45c:0x6a9a50,.6f),8,.75);
                for(int I=0;I<4;++I)
                {
                    const V Node=Stem(.4+.18*I)+V(3.,0,0);
                    const double Hand=(I+J)%2?1.:-1.;
                    const FPaint& Petal=I%2?L.Cloth:Pale;
                    if(Bloom)
                    {
                        const V Bud=Node+V(2.,6.*Hand,2.);
                        Face.Rod(Node-V(3.,0,0),Bud,.9,L.Timber,3);
                        Blossom(Face,Bud,V(.8,.3*Hand,.5).GetSafeNormal(),8.,Petal,Honey);
                    }
                    else Leaf(Face,Node,Node+V(4.,19.*Hand,I%2?9.:-8.),4.4,2.,FPaint(0x3f8a50,.8f),FPaint(0x5da552,.8f),.35,4,0.,1.,.1*Hand);
                }
            }
            break;
        case Dyers:
            // Test pieces, pegged out in the order they left the vat.
            Lath(Face,On(Post0,Mid.Z+58.),On(Post1,Mid.Z+58.),1.8,5.,L.Timber);
            for(int J:{-1,0,1})
            {
                const FPaint Wet(Vats[(J+H.Unit+(E>0?1:4))%6],.85f);
                const double Peg=Panel+J*.3*(Post1-Post0),Half=E*.12*(Post1-Post0),Hem=Mid.Z-24.-16.*J,Line=Mid.Z+57.;
                Swathe(Face,On(Peg-Half,Hem,3.),On(Peg+Half,Hem,3.),On(Peg+Half,Line,3.),On(Peg-Half,Line,3.),V(3.6,0,0),2,3,Wet,Blend(Wet,Pale,.45f));
            }
            break;
        case Kitewrights:
            // Crossed spars, spars that climb together, or spars that meet like a wake.
            if(Unit)for(int J=0;J<3;++J)
            {
                const double Up=FMath::Lerp(Sole,Plate,.06+.28*J),Rise=.26*(Plate-Sole);
                Lath(Face,On(Post0,Unit==1?Up:Up+Rise),On(Unit==1?Post1:Panel,Unit==1?Up+Rise:Up),3.4,4.5,J==1?L.Trim:L.Timber);
                if(Unit!=1)Lath(Face,On(Panel,Up),On(Post1,Up+Rise),3.4,4.5,J==1?L.Trim:L.Timber);
            }
            else
            {
                Lath(Face,On(Post0,72),On(Post1,Plate),3.6,4.5,L.Timber);
                Lath(Face,On(Post1,72),On(Post0,Plate),3.6,3.8,L.Timber);
            }
            break;
        case Glassblowers:
        {
            // Cast blocks let the furnace light through. Each house has its own mould.
            static constexpr uint32 Melt[]={0x3f8fe0,0x37c9d8,0x7deed2,0xc3b2ff};
            static constexpr int Mould[]={4,6,0,4};
            for(int J=0;J<4;++J)
            {
                const V O=On(Panel,Mid.Z+43.*(J-1.5),-1.);
                const FPaint Pour(Melt[J],.2f,.12f,.4f);
                // The third is spun, and has the eye in it that the rod left.
                if(Mould[Unit])Face.Coin(O,V::ForwardVector,20.,4.,Pour,Mould[Unit]);
                else Face.Spun(O,V::ForwardVector,26,{{0.,20.,Tone(Pour,.6f)},{3.6,19.4,Tone(Pour,.8f)},{5.,17.,Pour},{4.,8.,Tone(Pour,.86f)},{6.6,3.4,Pour},{7.4,0.,Tone(Pour,1.2f)}});
            }
            break;
        }
        case Moonwatchers:
            if(Unit)for(int J=0;J<3;++J)
            {
                // The last sliver of an old moon, the dark night, the first of a new one.
                const V O=On(Panel,Mid.Z+52.*(J-1),1.5);
                Face.Coin(O,V::ForwardVector,20.,3.,Honey,28);
                Face.Disc(O+V(3.6,5.*(J-1),0),V::ForwardVector,14.5,FPaint(0x2c2a63,.5f),24);
            }
            else for(double Ray:{-.3,0.,.3})Lath(Face,On(Post0,Mid.Z+Ray*Post0),On(Post1,Mid.Z+Ray*Post1),2.8,4.5,L.Timber);
            break;
        default:break;
        }
    }
    // Attic boards run up behind the soffit. The purlins carry the verge.
    Face.Box(V(X+2,0,H.Top-7),V(6.5,Y,13),L.Timber,2|4|8);
    for(int J=0;J<Planks;++J)
    {
        const double A=H.Depth*(2.*J/Planks-1.),B=H.Depth*(2.*(J+1)/Planks-1.);
        const FPaint Plank=Tone(L.Skirt,J%2?.92f:1.12f);
        Face.Quad(V(X+1,A,H.Top+4),V(X+1,B,H.Top+4),V(X+1,B,H.Skin(B)-31),V(X+1,A,H.Skin(A)-31),Plank,Tone(Plank,.62f));
    }
    for(double A:{-.6,0.,.6})
        Face.Box(V(X+29,A*H.Depth,H.Skin(A*H.Depth)-48),V(32,6.5,8.5),L.Timber,2|16);
    Attic(Face,H,L,Far);
    if(Unit!=1 || !Far)return;

    // The second house on every square takes its deliveries from above. The middle
    // purlin runs on past the verge, and a tray of goods turns under it in the breeze,
    // higher than anyone in the lane can reach.
    const V Eye(X+126.,0,H.Deck-60.),Tray(Eye.X,0,H.Top+30.);
    Face.Box(V(X+98.,0,H.Deck-48.),V(37.,5.5,7.5),L.Timber,2);
    // A pulley, with a groove for the line and a cheek on either side.
    const FPaint Cheek=Tone(Honey,.8f);
    Face.Spun(Eye-V(0,4,0),V::RightVector,18,{{0.,0.,Cheek},{0.,8.8,Cheek},{1.3,10.4,Honey},{2.6,9.4,Honey},{4.,7.6,Tone(Honey,.6f)},{5.4,9.4,Honey},
        {6.7,10.4,Honey},{8.,8.8,Cheek},{8.,0.,Cheek}});
    const FBench Silk=Shop.Silk(Shop.F.Gable[Far]).Facing((Far-.5)*UE_DOUBLE_PI);
    const int From=Silk.Mark();
    Silk.Rod(Tray+Z(40),Eye,1.4,Pale,3);
    for(int J=0;J<4;++J)
    {
        const V Side=Step(.25*Tau*J+.25*UE_DOUBLE_PI)*25.;
        Silk.Rod(Tray+Side,Tray+Z(40),1.,Pale,3);
    }
    Silk.Box(Tray,V(18,18,2.5),L.Timber);
    for(int J:{0,1})Ware(Silk,H,L,Tray+V(0,J?9.:-9.,2.5),11.,J+H.District);
    // Ware() is cut for the timber bench, so its share of the wind is set here as well.
    Silk.Stir(From,[&](V P){return .0036*FMath::Max(0.,Eye.Z-P.Z);});
}

// The solid part of whatever Crown() stands on the ridge, at the same sizes. Posts
// that take the strings of lights, and ornaments a palm high, stay in the ridge's
// own panel. Anything else can be shot off without it.
static void Rigging(FNightBuild& Kit,const FHall& H,FCarcass& F)
{
    const double A=H.Deck,Hand=H.Unit%2?-1.:1.;
    auto Own=[&](int Health,ENightPart Type=ENightPart::Timber)
    {
        F.Crown=Kit.Panel(Type,Health);
        Kit.RestOn(F.Crown,F.Ridge);
    };
    auto Pole=[&](double X,double Y,double Half,double Up)
    {
        const double Root=H.Skin(X)-10.;
        Kit.Block(F.Crown,V(X,Y,.5*(Root+Up)),V(Half,Half,.5*(Up-Root)));
    };
    auto Parasol=[&](double Y,double R,double Rise)
    {
        Pole(0.,Y,6.,A+206.);
        Kit.Block(F.Crown,V(0,Y,A+206.+.45*Rise),V(.7*R,.7*R,.4*Rise));
    };
    F.Crown=F.Ridge;
    switch(H.District)
    {
    case Lanternwrights:
        if(H.Hero())
        {
            // Only the papered top. The bare ribs below it are open.
            Own(130);
            Kit.Block(F.Crown,V(0,0,A+259.),V(78,78,72));
            break;
        }
        Own(90);
        for(double S:{-.66,.66})Pole(0.,S*H.End,6.,A+300.);
        Kit.Block(F.Crown,V(0,0,A+288.),V(5,.66*H.End+34.,5));
        break;
    case Pilots:
        if(H.Hero())
        {
            Pole(0.,0.,8.,A+470.);
            Kit.Block(F.Crown,V(0,0,A+200.5),V(40,40,7.5));
            Kit.Block(F.Crown,V(0,0,A+334.),V(5,152,5));
            break;
        }
        Own(90);
        Pole(0.,Hand*.62*H.End,7.,A+276.);
        break;
    case KoiKeepers:
        if(H.Hero())break;
        Own(70);
        Parasol(Hand*.6*H.End,148.,54.);
        break;
    case Cooks:
        Own(H.Hero()?150:100);
        for(int S:{-1,1})
        {
            if(!H.Hero() && S*Hand<0.)continue;
            for(int J=0;J<(H.Hero()?4:2);++J)
                Pole(0.,S*(70.+78.*J),11.,A+(H.Hero()?272.:208.)-46.*J+(S>0?16.:0.));
        }
        break;
    case Dyers:
        if(H.Hero())
        {
            Own(120);
            for(double X:{-64.,64.})for(double S:{-.56,.56})Pole(X,S*H.End,5.,A+452.);
            break;
        }
        Own(70);
        Parasol(0.,172.,58.);
        break;
    case Kitewrights:
        if(H.Hero())
        {
            Pole(0.,0.,9.,A+214.);
            Kit.Block(F.Crown,V(0,0,A+214.),V(16,29,16));
            break;
        }
        Own(70);
        Pole(0.,Hand*.64*H.End,5.,A+252.);
        break;
    case Glassblowers:
        if(!H.Hero())break;
        Own(95,ENightPart::Glass);
        Kit.Block(F.Crown,V(0,0,A+268.),V(46,46,50));
        break;
    default:
        if(!H.Hero())break;
        // The broad side of the crescent in five chords. Its horns are too fine to hide behind.
        Own(150);
        for(int J=-2;J<=2;++J)
        {
            const double Off=.62*J,B=.62+UE_DOUBLE_PI+Off,Fat=10.5+11.5*cos(Off),R=142.-Fat;
            Kit.Block(F.Crown,V(0,R*cos(B),A+166.+R*sin(B)),V(7,Fat,38),FQuat(V::ForwardVector,B));
        }
    }
}

// Everything that stops a body or a bullet, and what holds it up. Bays, gables and
// the things that stand on the floor are roots. The rest is carried as it would be
// in a real frame, and stays up on any one of its supports:
//   door head   the bays on either side
//   half loft   the bays at its two ends, its gable
//   roof        its bay, its gable (a quarter each)
//   ridge       the gables, the rafters leaning on it from each quarter
//   rigging     the ridge, as are the strings of lights
//   awning      the head and the bays it is bolted to
// So a wall can be opened without the house coming down, while a player who takes
// out one gable and the two bays beside it drops that whole half.
static FCarcass Raise(FNightBuild& Kit,const FHall& H,bool Cafe)
{
    using EPart=ENightPart;
    constexpr double Foot=-84.,Head=246.,Street[]={1.,-1.},Side[]={-1.,1.};
    const double Eaves=H.Eaves(),Lean=H.Lean(),Cos=cos(Lean),Thick=18./Cos;
    FCarcass F;
    F.Ground=Kit.Paving();
    for(int Rear:{0,1})for(int Far:{0,1})
    {
        const int Id=F.Bay[Rear][Far]=Kit.Panel(EPart::Timber);
        // The shopfront owns its corner post. Keep both outward faces a
        // centimetre proud of the gable, avoiding coplanar trace hits.
        Kit.Block(Id,V(Street[Rear]*(H.Depth-15.),Side[Far]*(H.Gap+H.Bay+.5),.5*(Eaves+Foot)),V(15,H.Bay+.5,.5*(Eaves-Foot)));
    }
    for(int Far:{0,1})
    {
        // Plaster on stone, or a boarded frame in the two districts that build like boatyards.
        const bool Framed=H.District==Pilots || H.District==Kitewrights;
        const int Id=F.Gable[Far]=Kit.Panel(Framed?EPart::Timber:EPart::Masonry,Framed?210:0);
        Kit.Block(Id,V(0,Side[Far]*(H.Width-14.),.5*(Eaves+Foot)),V(H.Depth-1.,14,.5*(Eaves-Foot)));
        // The attic is a triangle up to the underside of the roof. A block half its
        // height and a raker under either slope fill it without coming through the tiles.
        const double Peak=H.Deck-2.*Thick,Tall=Peak-Eaves,Run=Tall/H.Fall,Deep=.5*Tall*Cos,Y=Side[Far]*(H.Width-7.);
        Kit.Block(Id,V(0,Y,Eaves+.25*Tall),V(.5*Run,8,.25*Tall));
        for(double S:{-1.,1.})
            Kit.Block(Id,V(S*.5*(Run-Deep*sin(Lean)),Y,Peak-.5*Tall-.5*Deep*Cos),V(.5*Run/Cos,8,.5*Deep),FQuat(V::RightVector,S*Lean));
    }
    for(int Rear:{0,1})
    {
        const int Id=F.Head[Rear]=Kit.Panel(EPart::Timber);
        Kit.Block(Id,V(Street[Rear]*(H.Depth-15.),0,.5*(Eaves+Head)),V(15,H.Gap,.5*(Eaves-Head)));
        for(int Far:{0,1})Kit.RestOn(Id,F.Bay[Rear][Far]);
    }
    for(int Far:{0,1})
    {
        const int Id=F.Loft[Far]=Kit.Panel(EPart::Floor);
        const double Half=.5*(H.Width-28.);
        Kit.Block(Id,V(0,Side[Far]*Half,H.Top+9.),V(H.Depth-30.,Half,10));
        for(int Rear:{0,1})Kit.RestOn(Id,F.Bay[Rear][Far]);
        Kit.RestOn(Id,F.Gable[Far]);
    }
    for(int Rear:{0,1})for(int Far:{0,1})
    {
        const int Id=F.Roof[Rear][Far]=Kit.Panel(EPart::Roof);
        Kit.Block(Id,V(Street[Rear]*.5*H.Reach,Side[Far]*.5*H.End,H.Skin(.5*H.Reach)-Thick),
                  V(.5*H.Reach/Cos,.5*H.End,18),FQuat(V::RightVector,Street[Rear]*Lean));
        Kit.RestOn(Id,F.Bay[Rear][Far]);
        Kit.RestOn(Id,F.Gable[Far]);
    }
    F.Ridge=Kit.Panel(EPart::Timber,200);
    Kit.Block(F.Ridge,V(0,0,H.Deck-14.),V(11,H.End,25));
    for(int Far:{0,1})
    {
        Kit.RestOn(F.Ridge,F.Gable[Far]);
        for(int Rear:{0,1})Kit.RestOn(F.Ridge,F.Roof[Rear][Far]);
    }
    Rigging(Kit,H,F);
    if(Cafe)
    {
        // Cloth on a light frame, 240 cm clear at its lowest. It will take a landing
        // and little else. A block covers its lanes at their average reach, so only a
        // front edge that sweeps from end to end needs more than one.
        const bool Swept=H.District==Pilots || H.District==KoiKeepers || H.District==Moonwatchers;
        const int Parts=Swept?5:1,Lanes=15/Parts;
        F.Awning=Kit.Panel(EPart::Timber,70);
        for(int J=0;J<Parts;++J)
        {
            double Cut=0.;
            for(int I=Lanes*J;I<Lanes*(J+1);++I)Cut+=AwningCut(H.District,(2.*I+1.)/15.-1.,I)/Lanes;
            Kit.Block(F.Awning,V(H.Depth+2.+110.5*Cut,.89*H.Width*((2.*J+1.)/Parts-1.),H.Top-7.-22.5*Cut),
                      V(113.*Cut,.89*H.Width/Parts,3),FQuat(V::RightVector,atan(45./221.)));
        }
        Kit.RestOn(F.Awning,F.Head[0]);
        for(int Far:{0,1})Kit.RestOn(F.Awning,F.Bay[0][Far]);
    }
    // Loose pieces reach a little into the ground, for a floor that isn't quite level.
    F.Stand=Kit.Panel(EPart::Prop,110);
    Kit.Block(F.Stand,V(0,50.-H.Width,.5*H.Counter()-5.),V(66,22,.5*H.Counter()+5.));
    if(H.District%2==0)
    {
        F.Crate=Kit.Panel(EPart::Prop);
        Kit.Block(F.Crate,H.Quay()+Z(41),V(69,54,45),Swivel(.16));
    }
    return F;
}
}  // GuildArt

void FMarket::Shop(V Base,double Yaw,double Width,double Depth,double Top,int Tint,bool Cafe,int District)
{
    using namespace GuildArt;
    constexpr double Gap=111.,Slope=.429;
    const double Bay=(Width-Gap)*.5,Reach=Depth+77,Rise=Reach*tan(Slope),End=Width+64;
    const FHall Hall{District,(Tint-District+8)%8,Width,Depth,Top,Gap,Bay,Reach,End,tan(Slope),Top+Rise+7.+18./cos(Slope)};
    FNightBuild Kit(Island,Base,Yaw);

    // Panels, supports, sockets and routes come first. They are all that a server
    // needs, and every machine must number them alike.
    const FCarcass Frame=Raise(Kit,Hall,Cafe);
    // The ridge is the middle of the roof, where a festival mast comes through.
    RoofPanels.Add(Frame.Ridge);
    const V Loot(5,Width*.47,0);
    Island.Passages.Add({Base,Kit.Heading.GetAxisX(),Kit.At(Loot),Depth+113.});
    Island.Caches.Add(Kit.At(Loot));
    Island.Caches.Add(Kit.At(V(-Depth-142,0,0)));
    // The chest has the front corner across the lane from the loot. It backs on to
    // the gable, clear of the workbench, and leaves the lane its full width. The way
    // to it starts close to the door, because some towns have a tower in front.
    const V Chest(Depth-104.,94.-Width,0);
    Kit.Chest(Chest,UE_DOUBLE_HALF_PI);
    Kit.Walk({V(Depth+80.,0,0),V(Depth,0,0),V(Chest.X,0,0),Chest+V(0,136,0)});
    // Decorate() sizes solid crystals from this stream, so every shop must go on
    // taking as many draws as it did when each roof tile had its own.
    for(int Draw=District%2?258:251;Draw>0;--Draw)(void)Rng.FRand();
    if(!FApp::CanEverRender())return;

    const FLook Look(Hall);
    const FShop Art{Kit,Hall,Look,Frame};
    FRandomStream Kiln(6151+97*District+13*Hall.Unit);
    RoofSkin(Art,Kiln);
    RoofEdges(Art);
    RidgeBeam(Art);
    RidgeEnds(Art);
    EaveTrim(Art);
    Crown(Art);
    for(int Rear:{0,1})
    {
        for(int Far:{0,1})Frontage(Art,Rear,Far,Cafe);
        Doorhead(Art,Rear);
    }
    for(int Far:{0,1})Gable(Art,Far);
    Arcade(Art);
    if(Cafe)Canopy(Art);
    if(Frame.Crate!=INDEX_NONE)Cargo(Art.Wood(Frame.Crate).Facing(.16,Hall.Quay()),Hall,Look);

    // Baskets and a strip of planting stand on the ground outside, and stay when a wall
    // goes. The strip is what grows wild in the country around, so nobody has to water
    // ferns in the snow. Crystals and toadstools are measured in centimetres, the rest
    // against their own full size.
    struct FVerge {const char* One;const char* Two;double Small0,Tall0,Small1,Tall1,Sink;};
    static constexpr FVerge Verges[]={
        {"Fern","Butterbur",.77,1.32,.77,1.32,5.},{"Tussock","Skerry",1.1,1.7,.14,.23,3.},
        {"Cyclamen","Fern",.8,1.3,.7,1.2,4.},{"Tussock","Plantain",1.1,1.6,.9,1.4,1.},
        {"Skerry","Tussock",.14,.24,.9,1.4,3.},{"Tussock","Plantain",1.4,2.,.9,1.3,1.},
        {"Shard","Skerry",22.,44.,.12,.2,3.},{"Toadstool","Moss",16.,32.,.8,1.2,1.}};
    const FVerge& Verge=Verges[District&7];
    for(int S:{-1,1})
    {
        if(!Cafe)Garden.Add("Creel",Kit.At(V(Depth+30,(Width-34)*S,0)),Yaw+.41*S,.91);
        if(S>0 && Frame.Crate!=INDEX_NONE)continue;
        for(int J=-3;J<=3;++J)
        {
            const double X=J*(Depth*.233);
            V P=Kit.At(V(X-11,S*(Width+87)+9*sin(X),0));
            P.Z=Island.Height(P.X,P.Y)-Verge.Sink;
            const double Vigour=Kiln.FRand();
            if(J%2)Garden.Add(Verge.Two,P,Yaw+J*1.44,FMath::Lerp(Verge.Small1,Verge.Tall1,Vigour));
            else Garden.Add(Verge.One,P,Yaw+J*1.44,FMath::Lerp(Verge.Small0,Verge.Tall0,Vigour));
        }
    }
}

void FMarket::Finish(USceneComponent* Parent)
{
    if(Carpentry.P.Num())Carpentry.Render(Parent,TEXT("Lacquer"));
}

}

namespace ShoalArt
{
void FMarket::Span(V P,V Q,double Sag,int Count,bool Flags,int Cable)
{
    using namespace MarketArt;
    FNightBuild Rig(Island,V::ZeroVector,0.);
    auto& Line=Cable==INDEX_NONE?Carpentry:Rig.Art(Cable);
    V Along=(Q-P).GetSafeNormal();
    auto Point=[&](double T){return FMath::Lerp(P,Q,T)-Z(T*(1.-T)*4.*Sag);};
    // The cord is one length from end to end. Every lamp and flag keeps its own knot.
    const GuildArt::FBench Loom{Line,V::ZeroVector,FQuat::Identity};
    Loom.Tube(2*Count,5,[&](int K){return GuildArt::FKnot{Point(.5*K/Count),Flags?1.65:2.24};},Post,Post);
    for(int J=0;J<Count;++J)
    {
        auto L=Point(J/double(Count)),R=Point((J+1.)/Count);
        if(!Flags)
        {
            V Center=(L+R)*.5;
            Loom.Rod(Center,Center-Z(27),1.85,Rail,5);
            double Size=J%3==0?23.:17.;
            const uint32 DyeLamp=J%2==0?0xec5240:0xff9f3b;
            if(Cable==INDEX_NONE)Port.Wick(Center-Z(46),Size,DyeLamp,9);
            else Rig.WorldWick(Cable,Center-Z(46),Size,DyeLamp,9);
        }
        else
        {
            // Sewn along the cord itself and cut to a blunt point. The cloth fills towards the
            // side it leans to, and takes the wind more and more down to the hem.
            constexpr int Cols=4,Rows=3;
            V Center=(L+R)*.5;
            V Draft(8.,7.,-54.-6*sin(J*11.3));
            auto DyeFlag=FPaint(Lacquer[(5*J+7)%8]);
            auto& Cloth=Cable==INDEX_NONE?Port.Ribbon:Rig.Ribbon(Cable);
            const int K=Cloth.P.Num();
            const double Seam=(R-L).Size()-16.,Inset=8./(Seam+16.);
            V Lee=(Along^V::UpVector).GetSafeNormal();
            if((Lee|Draft)<0.)Lee*=-1.;
            GuildArt::FBench{Cloth,V::ZeroVector,FQuat::Identity}.Sheet(Cols,Rows,[&](double U,double T)
            {
                const double Fall=1.-T,Wide=FMath::Lerp(Seam,16.,Fall);
                const V Sewn=Point((J+FMath::Lerp(Inset,1.-Inset,U))/Count),Hem=Center+Draft+Along*(16.*U-8.);
                return FMath::Lerp(Sewn,Hem,Fall)+Lee*(.12*Wide*sin(UE_DOUBLE_PI*U)*sin(2.2*Fall)+2.5*Fall*sin(5.*U+2.*J));
            },[&](double,double T){return GuildArt::Tone(DyeFlag,float(1.06-.26*T));});
            for(int M=K;M<Cloth.P.Num();++M)Cloth.UV[M].X=.65*FMath::Pow(1.-((M-K)/(Cols+1))/double(Rows),1.4);
        }
    }
}

}

namespace ShoalArt
{

void FMarket::Decorate(int District,V Square,double Spread,int N,double Angle)
{
    using namespace MarketArt;
    using GuildArt::FBench;
    using GuildArt::FKnot;
    using GuildArt::Tone;
    using GuildArt::Blend;
    using GuildArt::Spline;
    const FPaint Mint(0x32dfb2,.42,.16,.45);
    const FPaint Coral(0xe93845),Teal(0x136a74);
    // One bench stands in the open and works in the island's own space, about Foot. The
    // other works within a panel, in the space of its building.
    auto Outside=[](FReefMesh& Mesh,V Foot=V::ZeroVector){return FBench{Mesh,Foot,FQuat::Identity};};
    auto Within=[](FNightBuild& Set,int Id){return FBench{Set.Art(Id),Set.Origin,Set.Heading};};
    // A gilt band round a shaft of radius Bore, rounded so that it catches one light.
    auto Collar=[](const FBench& Face,V P,V Axle,double Bore,double R,double Half,const FPaint& Gilt,int Sides)
    {
        const FPaint Under=Tone(Gilt,.66f);
        Face.Spun(P,Axle,Sides,{{-Half,Bore,Under},{-Half,R-.18*Half,Under},{-.6*Half,R+.12*Half,Gilt},{.6*Half,R+.12*Half,Gilt},
            {Half,R-.18*Half,Tone(Gilt,1.15f)},{Half,Bore,Gilt}});
    };
    // Roof posts belong to their shops. Every individual strand, its
    // painted lamp fittings and its cloth disappear with either anchor.
    {
        FNightBuild Rig(Island,V::ZeroVector,0.);
        const double Radius=Spread*.69;
        const double High=StringHeight(District);
        auto Tip=[&](int I){return Square+Step(Angle+Tau*I/N)*Radius+Z(High);};
        for(int I=0;I<N && RoofPanels.Num()==N;++I)
        {
            const V A=Tip(I);
            const int Roof=RoofPanels[I];
            // The great halls of Beacon Hill and Windward tie the strings to a mast of
            // their own, see Crown(). There the pole stops short, out of sight inside it.
            const bool Own=(District==1 || District==5) && I==0;
            Rig.Rod(Roof,A-Z(High-362),A+Z(Own?600.-High:37.),6.9,Post,12);
            if(!Own)Rig.Art(Roof).Globe(A+Z(37),V(14),Honey,14);
            int J=(I+1)%N;
            if(N>2 && !Own)
                Span(A,Tip(J),121.,11,(I+District)%2 && District!=3,Rig.Tether(Roof,RoofPanels[J]));
            if((District==3 || District==0) && N==4 && I<2)
            {
                // A crossing hangs in two halves from the landmark between the shops: from
                // the bosses of the Lamplighter, or a collar on the flue of the Great
                // Steamer. Lights and bunting stay clear of the tiles and of both towers.
                const int Cord=Rig.Tether(Roof,RoofPanels[I+2]);
                const double Knot=District?21.:101.,Bight=Radius-Knot;
                for(int End:{I,I+2})
                {
                    const V Mast=Tip(End),Out=Step(Angle+Tau*End/N),Eye=Square+Out*Knot+Z(District?CollarTie:BeamTie);
                    Span(Mast,Eye,.06*Bight,7,false,Cord);
                    Span(Mast-Z(44),Eye,.08*Bight,12,true,Cord);
                    // Behind its boss the cord runs on to the flue, which outlasts the paper.
                    if(!District)Rig.Rod(Cord,Eye,Square+Out*34.+Z(BeamTie),2.24,Post,5);
                }
            }
            if(District==7 && I==0)
                Span(A,Tip(J),107.,13,false,Rig.Tether(Roof,RoofPanels[J]));
        }
        RoofPanels.Reset();
    }
    auto Dais=[&](double R,double H)
    {
        Carpentry.Drum(Square+Z(H*.23),R,H*.49,Slate,12);
        Carpentry.Drum(Square+Z(H*.64),R*.87,H*.37,Rail,12);
        Carpentry.Drum(Square+Z(H*.965),R*.96,H*.25,Post,12);
        Carpentry.Hoop(Square+Z(H*.466),R,2.3,Honey,12,5);
        Island.Block(Square+Z(H*.5),V(.811*R,.811*R,H*.55));
    };
    if(District==0)
    {
        // The Lamplighter. Two storeys of lit paper under a peacock glaze, and
        // the tide serpent that climbed them to light the pearl on the finial.
        // Even faces look along the cords, which tie off below the upper eave.
        // The neck rises across an odd face, where the sky is open.
        const double Heading=Angle-PI*.25;
        const FPaint Shade(0x2b1c36,.82),Timber(0x7b3936,.7),Glaze(0x2079a0,.4,.12);
        const FPaint Basalt(0x463b56,.87),Bronze(0xa0603a,.4,.5);
        FRandomStream Kiln(60611);
        auto Corner=[&](int K,double R,double H){return Square+Step(Angle+(K-.5)*PI*.25)*R+Z(H);};
        auto Band=[&](FReefMesh& Work,int K0,int K1,double H0,double R0,double H1,double R1,FPaint Paint)
        {
            for(int K=K0;K<K1;K++)
                Work.Quad(Corner(K,R0,H0),Corner(K+1,R0,H0),Corner(K+1,R1,H1),Corner(K,R1,H1),Paint);
        };
        // Cloth with shared vertices. In Breeze, UV.X is the amount of sway.
        auto Sheet=[](FReefMesh& Cloth,int Cols,int Steps,auto Place,auto Look)
        {
            for(int J=0;J<=Steps;J++)
            for(int I=0;I<=Cols;I++)
            {
                const double U=double(I)/Cols,W=double(J)/Steps;
                const V Across=Place(U+.01,W)-Place(U-.01,W),Down=Place(U,W+.01)-Place(U,W-.01);
                const int K=Cloth.P.Num(),Prior=K-Cols-1;
                Cloth.Vertex(Place(U,W),(Across^Down).GetSafeNormal(),Look(U,W));
                if(!I || !J)continue;
                Cloth.Tri(Prior-1,K,Prior);
                Cloth.Tri(Prior-1,K-1,K);
            }
        };

        // Stone and bronze are the only permanent parts. This lamp burned here
        // before the paper went up, and its flue still holds the festival cords.
        // Four crossed boxes make a true octagon, so cover matches stone.
        for(int K=0;K<4;K++)
            Island.Block(Square+Z(80),V(140,58,88),Swivel(Angle+K*PI*.25));
        Island.Block(Square+Z(310),V(41,41,142),Swivel(Angle));
        Island.Block(Square+Z(617),V(27,27,165),Swivel(Angle));
        auto Stone=[&](double H0,double R0,double H1,double R1,FPaint Paint){Band(Carpentry,0,8,H0,R0,H1,R1,Paint);};
        Stone(-9,152,20,148,Slate);Stone(20,148,20,135,Slate);
        Stone(20,135,132,135,Basalt);Stone(132,135,146,151,Slate);
        Stone(146,151,151,153,Honey);Stone(151,153,168,151,Slate);Stone(168,151,168,40,Slate);
        const FBench Forge=Outside(Carpentry,Square);
        const FPaint Tarnish=Tone(Bronze,.7f),Sheen=Tone(Bronze,1.2f);
        Forge.Spun(V::ZeroVector,20,{{168.,61.,Tarnish},{172.,60.,Tarnish},{178.,53.5,Bronze},{185.,49.,Bronze},{188.,48.,Sheen},{188.,43.,Bronze}});
        Forge.Turned(V::ZeroVector,188,452,43,43,FPaint(0xffb85a,.3,.1,1.7),20);
        for(double H:{274.,363.})Collar(Forge,Z(H),V::UpVector,42.8,47.,4.,Bronze,20);
        for(int K=0;K<6;K++)
        {
            const V Bar=Square+Step(Angle+K*Tau/6.)*46.;
            Carpentry.Rod(Bar+Z(184),Bar+Z(456),3,Bronze,6);
        }
        // Hood, flue and cap are one piece of bronze.
        Forge.Spun(V::ZeroVector,20,{{452.,42.8,Tarnish},{452.,51.,Tarnish},{454.,52.4,Sheen},{462.,48.,Bronze},{474.,37.,Bronze},{488.,31.,Bronze},
            {500.,30.,Bronze},{766.,30.,Bronze},{769.,33.,Sheen},{773.,33.,Bronze},{778.,20.,Bronze},{781.,0.,Bronze}});
        for(double H:{BeamTie,671.,736.})Collar(Forge,Z(H),V::UpVector,29.8,36.,5.5,Honey,20);
        for(int K=0;K<8;K++)
        {
            const double Bearing=Angle+K*PI*.25;
            const FQuat Q=Swivel(Bearing);
            auto On=[&](double X,double Y,double H){return Square+Q.RotateVector(V(X,Y,H));};
            Carpentry.Box(On(125,0,72),V(2,43,41),Honey,Q);
            Carpentry.Box(On(126.5,0,72),V(2.6,39,37),Glaze,Q);
            if(K%2==0)
            {
                // A fish crosses the moon, opposite each of the shop doors.
                const FBench Panel{Carpentry,Square,Q};
                const FPaint Moonlight(0xffc25a,.4,.1,1.15);
                Panel.Spun(V(127,0,72),V::ForwardVector,34,{{0.,29.4,Tone(Honey,.6f)},{4.4,30.4,Honey},{6.2,28.6,Honey},{6.2,25.4,Tone(Honey,.7f)},
                    {6.2,25.4,Tone(Moonlight,.72f)},{7.6,0.,Moonlight}});
                GuildArt::Sawn(Panel,V(134.8,0,72),1.,{{-17.,0.},{-7.,-7.},{4.,-9.6},{14.,-5.},{17.,1.},{11.,7.6},{0.,10.6},{-9.,6.6}},1.,Shade,false,1);
                GuildArt::Sawn(Panel,V(134.8,0,72),1.,{{-11.,0.},{-23.,-9.},{-18.6,0.},{-14.,2.4}},1.,Shade,false);
                GuildArt::Sawn(Panel,V(134.8,0,72),1.,{{-11.,0.},{-14.,-2.4},{-18.6,0.},{-24.,10.}},1.,Shade,false);
            }
            else
            {
                // Two leaves and a bud, for the tea terraces all around.
                const FPaint Young(0xcfe08a,.5,0,.1),Deep(0x6fbf7e,.5,0,.05);
                Carpentry.Quad(On(129.7,-1.3,42),On(129.7,1.3,42),On(129.7,1.3,78),On(129.7,-1.3,78),Pale);
                Carpentry.Quad(On(129.7,0,78),On(129.7,4.6,88),On(129.7,0,103),On(129.7,-4.6,88),Young);
                for(int S:{-1,1})for(double Side:{-1.,1.})
                {
                    // Each half swells from the midrib to a fair edge, and is lit from it.
                    auto Leaf=[&](double Along,double Wide){return On(129.7,S*(1.5+31.5*Along-.6*Wide),60.+24.*Along+.8*Wide);};
                    auto Rib=[&](double T){return Leaf(T,0.);};
                    auto Brim=[&](double T){return Leaf(T,Side*9.2*FMath::Pow(FMath::Max(0.,sin(PI*FMath::Pow(T,.86))),.75));};
                    const FPaint& Blade=Side>0.?Young:Deep;
                    const FBench Panel=Outside(Carpentry);
                    if(S*Side>0.)Panel.Band(8,Rib,Brim,Tone(Blade,.78f),Blade);
                    else Panel.Band(8,Brim,Rib,Blade,Tone(Blade,.78f));
                }
            }
            // Paper wishes pinned to the cornice, free to lift in the wind.
            for(int J=-1;J<=1;J++)
            {
                static constexpr uint32 Wish[]={0xffe8bb,0xff6a4f,0xffc14d};
                const int First=Port.Ribbon.P.Num();
                const double Y=J*31.+5.*sin(K*2.4+J),Drop=37.+9.*sin(K*5.1+J*2.3);
                Port.Ribbon.Quad(On(143,Y-5,148),On(143,Y+5,148),On(144,Y+5,148-Drop),On(144,Y-5,148-Drop),
                    FPaint(Wish[(K+J+1)%3],1.,0,.12));
                Port.Ribbon.UV[First].X=Port.Ribbon.UV[First+1].X=0;
            }
        }

        // Everything else breaks, and every load runs down to the ground. Each
        // quarter of the paper wall is rooted on two posts of its own outside the
        // stone, and carries a quarter of the lower roof. The upper storey and the
        // coil last while any wall stands. The cap needs the upper storey, the
        // pearl needs the cap, and the neck lies across the two roofs beneath it.
        FNightBuild Kit(Island,V::ZeroVector,0.);
        int Paper[4],Eaves[4];
        for(int& Id:Paper)Id=Kit.Panel(ENightPart::Timber,240);
        for(int& Id:Eaves)Id=Kit.Panel(ENightPart::Roof);
        const int Upper=Kit.Panel(ENightPart::Timber,300),Cap=Kit.Panel(ENightPart::Roof,240),Pearl=Kit.Panel(ENightPart::Glass);
        const int Coil=Kit.Panel(ENightPart::Prop,200),Neck=Kit.Panel(ENightPart::Prop,200);
        for(int K=0;K<4;K++)
        {
            Kit.RestOn(Eaves[K],Paper[K]);
            Kit.RestOn(Upper,Paper[K]);
            Kit.RestOn(Coil,Paper[K]);
        }
        Kit.RestOn(Cap,Upper);
        Kit.RestOn(Pearl,Cap);
        Kit.RestOn(Neck,Eaves[2]);
        Kit.RestOn(Neck,Eaves[3]);

        static constexpr double Rise[]={193,240,297,348,388},Belly[]={109,115,117,114,108};
        static constexpr uint32 Dusk[]={0xff6f31,0xff9338,0xffb04a,0xffc86c,0xffa748};
        for(int K=0;K<8;K++)
        {
            const int Id=Paper[K/2];
            FReefMesh& Wall=Kit.Art(Id);
            const double Bearing=Angle+K*PI*.25,End=Bearing+(K%2?1.:-1.)*PI*.125;
            const FQuat Q=Swivel(Bearing),Mitre=Swivel(Bearing-PI*.125);
            auto Ring=[&](double H0,double R0,double H1,double R1,FPaint Paint){Band(Wall,K,K+1,H0,R0,H1,R1,Paint);};
            Kit.Block(Id,Square+Q.RotateVector(V(99,0,332)),V(9,44,148),Q);
            Kit.Block(Id,Corner(K,160.5,87),V(8,8,97),Mitre);
            // The post takes an outrigger over the stone, and the sill lies on it.
            Wall.Box(Corner(K,160.5,81),V(8,8,91),Timber,Mitre);
            Wall.Box(Corner(K,160.5,3),V(11,11,10),Rail,Mitre);
            Wall.Box(Corner(K,137,177.5),V(39,7,6.5),Timber,Mitre);
            Wall.Box(Corner(K,177,177.5),V(1.6,5,4.5),Honey,Mitre);
            // A dark reveal keeps the paper visually clear of the stone.
            Ring(168,102,184,102,Shade);Ring(184,102,184,121,Timber);
            Ring(184,121,193,122,Timber);Ring(193,122,193,104,Honey);
            for(int J=0;J<4;J++)
            {
                const int First=Wall.P.Num();
                Ring(Rise[J],Belly[J],Rise[J+1],Belly[J+1],FPaint(Dusk[J],.55,0,1.1));
                Wall.Colors[First+2]=Wall.Colors[First+3]=Dye(Dusk[J+1],.275);
                if(J)Ring(Rise[J]-1.5,Belly[J]+1.4,Rise[J]+1.5,Belly[J]+1.4,Timber);
            }
            // Behind the roof, plain boards run on up to carry the next floor.
            Ring(388,108,388,118,Rail);Ring(388,118,398,121,Rail);
            Ring(398,121,398,104,Rail);Ring(398,104,480,104,Rail);
            // A jamb closes the cut edge, for when the next quarter has gone.
            Wall.Box(Square+Step(End)*101.-Step(End+PI*.5)*(K%2?3.2:-3.2)+Z(291),V(7,3,105),Timber,Swivel(End));
            // The ribs at the corners are steamed to the swell of the paper.
            const V Bent[]={Corner(K,113,188),Corner(K,120,297),Corner(K,112,392)};
            Outside(Wall).Tube(6,8,[&](int M){return FKnot{Spline(Bent,3,M/6.),4.6};},Timber,Timber);
            Wall.Box(Corner(K,128,377),V(17,7,5),Rail,Mitre);
            Wall.Box(Corner(K,143,387),V(32,6,5),Timber,Mitre);
            for(int J:{-1,1})
                Wall.Box(Square+Q.RotateVector(V(105,J*15,368)),V(2,1.8,20),Timber,Q);
            // Cut-paper swell. A long back runs up to each steep crest.
            for(int Layer=0;Layer<2;Layer++)
            {
                constexpr double Brink=.87;
                const int Waves=2+Layer;
                const double Board=Layer?119.5:117.,Low=Layer?200.:210.,Tall=Layer?23.:34.;
                const FPaint Swell=Layer?FPaint(0x10466b,.6):Glaze;
                auto Cut=[&](double S,double H){return FMath::Lerp(Corner(K,Board,H),Corner(K+1,Board,H),S);};
                // T crowds its cuts under the crest, where the edge turns over.
                auto Along=[&](double T){return T<.7?Brink*T/.7:FMath::Lerp(Brink,1.,(T-.7)/.3);};
                auto Lip=[&](double T){return T<.7?FMath::Pow(T/.7,2.1):1.-.94*FMath::Pow((T-.7)/.3,.6);};
                for(int J=0;J<Waves;J++)Outside(Wall).Band(10,[&](double T){return Cut((J+Along(T))/Waves,193);},
                    [&](double T){return Cut((J+Along(T))/Waves,Low+Tall*Lip(T));},Tone(Swell,.72f),Swell);
            }
        }

        // Glazed courses with thick lower lips, lifted at all eight corners.
        // Owner names the panel that each face belongs to.
        auto Roof=[&](auto Owner,double Eave,double Peak,double Rim,double Throat,double Wall,int Lanes)
        {
            constexpr int Courses=5;
            auto Slope=[&](int K,double S,double T)
            {
                const double Edge=2.*S-1.,R=FMath::Lerp(Throat,Rim,T)*(1.-.03*T*(1.-Edge*Edge));
                const double H=Eave+(Peak-Eave)*pow(1.-T,1.6)+25.*pow(FMath::Abs(Edge),3.)*T*T*T;
                return FMath::Lerp(Corner(K,R,H),Corner(K+1,R,H),S);
            };
            for(int K=0;K<8;K++)
            {
                FReefMesh& Work=Kit.Art(Owner(K));
                for(int Row=0;Row<Courses;Row++)
                for(int Lane=0;Lane<Lanes+Row%2;Lane++)
                {
                    const double Shift=.5*(Row%2),T0=double(Row)/Courses,T1=(Row+1.)/Courses;
                    const double S0=FMath::Max(0.,(Lane-Shift)/Lanes),S1=FMath::Min(1.,(Lane+1.-Shift)/Lanes);
                    const V L=Slope(K,S0,T1)+Z(4.5),R=Slope(K,S1,T1)+Z(4.5);
                    FPaint Tile=Glaze;
                    Tile.Color*=Kiln.FRandRange(.8f,1.17f);
                    Tile.Color.A=0;
                    Work.Quad(L,R,Slope(K,S1,T0),Slope(K,S0,T0),Tile);
                    Work.Quad(L-Z(5.5),R-Z(5.5),R,L,Tile);
                }
                for(int Lane=0;Lane<Lanes;Lane++)
                {
                    const double S0=double(Lane)/Lanes,S1=(Lane+1.)/Lanes;
                    const V L=Slope(K,S0,1.),R=Slope(K,S1,1.);
                    const V Inner=Corner(K,Wall,Eave-4),Next=Corner(K+1,Wall,Eave-4);
                    Work.Quad(L-Z(6),R-Z(6),R,L,Honey);
                    Work.Quad(L-Z(16),R-Z(16),R-Z(6),L-Z(6),Rail);
                    // The underside holds a little of the lantern's own light.
                    Work.Quad(FMath::Lerp(Inner,Next,S0),FMath::Lerp(Inner,Next,S1),R-Z(16),L-Z(16),
                        FPaint(0xb5562f,.7,0,.34));
                }
                static constexpr double Stop[]={0,.34,.7,1.};
                // The hip roll sweeps down the corner in one length and flicks up past it.
                const V Tip=Slope(K,0,1.)+Z(9),Flick=Step(Angle+(K-.5)*PI*.25);
                const FKnot Curl[]={{Tip+Flick*7.+Z(6),5.6},{Tip+Flick*13.+Z(13.4),4.2},{Tip+Flick*18.+Z(22),0.}};
                Outside(Work).Tube(10,8,[&](int M){return M<8?FKnot{Slope(K,0,M/7.)+Z(9),6.2}:Curl[M-8];},Tone(Honey,.8f),Honey);
                // Board up the cut end of a section, for when its neighbour falls.
                for(int E:{0,1})
                {
                    if(Owner((K+7+E*2)%8)==Owner(K))continue;
                    const V Foot=Corner(K+E,Wall,Eave-4),Lip=Slope(K,E,1.)-Z(16);
                    for(int J=0;J<3;J++)
                        Work.Quad(Slope(K,E,Stop[J]),Slope(K,E,Stop[J+1]),
                            FMath::Lerp(Foot,Lip,Stop[J+1]),FMath::Lerp(Foot,Lip,Stop[J]),Rail);
                }
            }
        };
        Roof([&](int K){return Eaves[K/2];},394,488,206,100,118,5);
        Roof([&](int){return Cap;},664,788,166,34,97,4);

        // The upper storey is threaded on the lamp's flue. It has a floor and a
        // wall plate, so it stays whole to the eye when either roof has gone.
        const FPaint Dawn(0xffc25c,.55,0,1.15);
        auto Storey=[&](double H0,double R0,double H1,double R1,FPaint Paint){Band(Kit.Art(Upper),0,8,H0,R0,H1,R1,Paint);};
        Storey(478,34,478,108,Shade);Storey(478,108,494,101,Timber);
        Storey(494,101,499,101,Honey);Storey(499,101,499,96,Honey);
        Storey(499,96,606,97,Dawn);Storey(551,98.5,554,98.5,Timber);
        Storey(606,97,606,103,Rail);Storey(606,103,620,103,Rail);Storey(620,103,620,96,Honey);
        Storey(620,96,651,96,Dawn);Storey(651,96,660,98.5,Rail);Storey(660,98.5,660,84,Rail);
        for(int K=0;K<8;K++)
        {
            const FQuat Q=Swivel(Angle+K*PI*.25);
            const V Out=Q.GetAxisX();
            if(K<4)Kit.Block(Upper,Square+Z(570),V(93,38,92),Q);
            // Walkable planes on each roof. Nobody can drop inside the glaze.
            Kit.Block(Eaves[K/2],Square+Out*152.+Z(409),V(52,66,9),Q*FQuat(V::RightVector,.58));
            Kit.Block(Cap,Square+Out*85.+Z(700),V(85,62,9),Q*FQuat(V::RightVector,.66));
            Kit.Art(Upper).Rod(Corner(K,100,490),Corner(K,100,658),4.4,Timber,8);
            // Bosses where the bunting and its cord reach the ring beam.
            if(K%2==0)Outside(Kit.Art(Upper)).Spun(Square+Out*93.+Z(BeamTie),Out,18,{{0.,11.,Tone(Honey,.6f)},{4.,12.4,Honey},{7.,11.,Honey},
                {8.6,6.4,Honey},{9.,0.,Honey}});
        }

        FReefMesh& Finial=Kit.Art(Cap);
        Kit.Block(Cap,Square+Z(842),V(20,20,54),Swivel(Angle));
        const FBench Turner=Outside(Finial,Square);
        Turner.Spun(V::ZeroVector,24,{{781.,42.,Tone(Honey,.7f)},{784.,43.,Honey},{790.,38.,Honey},{797.,31.6,Honey},{800.,29.4,Honey},{800.4,20.,Tone(Honey,.8f)},
            {800.4,20.,Tone(Timber,.8f)},{806.,15.4,Timber},{814.,12.6,Timber},{819.,12.2,Tone(Timber,1.2f)}});
        Finial.Globe(Square+Z(822),V(15),Honey,16);
        for(int K=0;K<5;K++)
        {
            // Coral claws cradle the pearl from below, and hook in over its waist.
            const V Out=Step(Angle+K*Tau*.2);
            const V Claw[]={Out*7.+Z(824),Out*19.+Z(841),Out*28.+Z(868),Out*31.+Z(892),Out*26.6+Z(910)};
            Turner.Tube(10,7,[&](int M){return FKnot{Spline(Claw,5,M/10.),M<10?4.2-.26*M:0.};},Tone(Coral,.7f),Coral);
        }
        const V Moon=Square+Z(918);
        FReefMesh& Orb=Kit.Art(Pearl);
        Kit.Block(Pearl,Moon,V(23));
        Orb.Globe(Moon,V(27),FPaint(0xfff0c4,.35,0,3.),26);
        Orb.Hoop(Moon,28,2.1,Honey,32,5,FQuat(V::ForwardVector,.5));
        Outside(Orb,Moon).Spun(Z(24.5),14,{{0.,9.4,Tone(Honey,.7f)},{2.4,8.6,Honey},{5.,5.2,Honey},{6.4,3.6,Honey},{8.,4.4,Honey},{9.6,0.,Honey}});
        for(int K=0;K<8;K++)
        {
            // Two corners stay bare where the serpent swings around the eave.
            if(K==4 || K==5)continue;
            // Each streamer hangs broadside, so it reads from the street.
            const int Id=Eaves[K/2];
            const V Hook=Corner(K,206,403),Out=Step(Angle+(K-.5)*PI*.25),Side=Step(Angle+(K+1.5)*PI*.25);
            Kit.Art(Id).Rod(Hook,Hook-Z(17),1.3,Rail,4);
            Outside(Kit.Art(Id),Hook).Spun(V::ZeroVector,12,{{-31.,10.6,Tone(Honey,.7f)},{-29.,9.8,Honey},{-24.,6.6,Honey},{-19.,4.4,Honey},{-16.4,0.,Honey}});
            Sheet(Kit.Ribbon(Id),1,9,[&](double U,double W)
            {
                return Hook+Out*(5.*sin(W*4.))+Side*((U-.5)*(17.-7.*W))-Z(29.+74.*W);
            },[&](double,double W)
            {
                return FPaint(Dye(K%2?0xffe8bb:0xff6a4f,.05),1.5*W*W);
            });
        }

        // Bearing from the neck in degrees, reach and height. It arches over one
        // upswept corner of the eave, then its belly rests on the hip at -69 and
        // on the glaze at -38, both within a few centimetres. The last entry only
        // steers the closing tangent, toward the pearl on the centre line.
        const V Climb[]={V(-446,186,286),V(-410,157,254),V(-370,148,241),V(-328,147,244),V(-286,147,254),
            V(-246,148,268),V(-207,153,288),V(-172,178,318),V(-148,208,362),V(-127,214,434),V(-102,188,476),
            V(-69,161,464),V(-38,156,443),V(-15,170,530),V(-2,187,618),V(2,192,712),V(2,190,802),
            V(1,176,864),V(0,146,888),V(0,108,878)};
        constexpr int Legs=UE_ARRAY_COUNT(Climb)-2;
        auto Spine=[&](double W)
        {
            const double X=FMath::Clamp(W,0.,1.)*Legs;
            const int K=FMath::Min(int(X),Legs-1);
            const V Enter=(Climb[K+1]-Climb[FMath::Max(K-1,0)])*.5,Leave=(Climb[K+2]-Climb[K])*.5;
            const V P=FMath::CubicInterp(Climb[K],Enter,Climb[K+1],Leave,X-K);
            return Square+Step(Heading+FMath::DegreesToRadians(P.X))*P.Y+Z(P.Z);
        };
        // The back faces up and away from the tower for the entire climb.
        auto Skin=[&](double W,double Round,double Out)
        {
            const V P=Spine(W),Dir=(Spine(W+.004)-Spine(W-.004)).GetSafeNormal();
            const V Lean=(P-Square).GetSafeNormal2D()*.85+Z(.75);
            const V Back=(Lean-Dir*(Lean|Dir)).GetSafeNormal();
            return P+(Back*cos(Round)+(Dir^Back)*sin(Round))*Out;
        };
        auto Girth=[](double W)
        {
            return 2.5+22.*pow(FMath::Clamp(W/.3,0.,1.),.6)*(1.-.26*FMath::SmoothStep(.76,1.,W));
        };
        // Still where it rests on the tower. Only the tail and neck are loose.
        auto Sway=[](double W)
        {
            return .95*FMath::SmoothStep(.76,1.,W)+.45*(1.-FMath::SmoothStep(0.,.11,W));
        };
        // A paper puppet in two lengths, like those carried at a festival. The coil
        // grips the walls. The neck drapes over the lower eave and lies across the
        // glaze before it rises. Boxes follow the spine for shots and cameras.
        constexpr double Joint=11./27.;
        auto Puppet=[&](int Part,double Rear,double Fore,int Steps,int Spans)
        {
            FReefMesh& Cloth=Kit.Ribbon(Part);
            auto Along=[&](double W){return FMath::Lerp(Rear,Fore,W);};
            // The fin takes four cuts to a spine. The body is easier in its curve.
            Sheet(Cloth,14,Steps*3/4,[&](double U,double W){return Skin(Along(W),U*Tau,Girth(Along(W)));},[&](double U,double W)
            {
                const double Rib=pow(.5+.5*cos(Along(W)*Tau*18.),5.),Under=.5-.5*cos(U*Tau);
                const C Tone=FMath::Lerp(Dye(0xfff1d2,.12),Dye(0xff9468,.2),float(.72*Under*Under));
                return FPaint(FMath::Lerp(Tone,Dye(0xffb54a,.16),float(.7*Rib)),Sway(Along(W)));
            });
            Sheet(Cloth,1,Steps,[&](double U,double W)
            {
                const double T=Along(W),Ray=(17.+21.*FMath::SmoothStep(0.,.2,T))*(.8+.2*cos(T*Tau*27.));
                return Skin(T-.008*U,0,Girth(T)-3.+U*Ray);
            },[&](double U,double W)
            {
                return FPaint(FMath::Lerp(Dye(0xc51f3b,.1),Dye(0xff7b45,.24),float(U)),Sway(Along(W))+.6*U);
            });
            for(int J=0;J<Spans;J++)
            {
                const double Here=Along((J+.5)/Spans),Thick=FMath::Max(8.,.82*Girth(Here));
                const V P=Spine(Along(double(J)/Spans)),Run=Spine(Along((J+1.)/Spans))-P;
                Kit.Block(Part,FMath::Lerp(P+Run*.5,Spine(Here),.6),V(Run.Size()*.5+3.,Thick,Thick),
                    FRotationMatrix::MakeFromXZ(Run,V::UpVector).ToQuat());
            }
        };
        Puppet(Coil,0,Joint,44,7);
        Puppet(Neck,Joint,1,64,9);
        const V Seam=Spine(Joint),Onward=(Spine(Joint+.004)-Spine(Joint-.004)).GetSafeNormal();
        for(int S:{-1,1})
        {
            // Paired gilt rings at the joint. Each length is closed behind its own.
            const FQuat Cut=FQuat::FindBetweenNormals(V::UpVector,Onward*(-S));
            FReefMesh& Work=Kit.Art(S<0?Coil:Neck);
            Work.Hoop(Spine(Joint+S*.0026),25.5,3,Honey,26,5,Cut);
            Work.Lathe(Seam,0,0,24.5,0,Coral,22,0,Tau,Cut);
        }
        const V Stern=Spine(0),Wake=(Stern-Spine(.02)).GetSafeNormal(),Beam=(Stern-Square).GetSafeNormal2D();
        for(int S:{-1,1})
            Sheet(Kit.Ribbon(Coil),2,10,[&](double U,double W)
            {
                const V Blade=(Wake+Z(.55*S)).GetSafeNormal();
                const double Wide=(U-.5)*34.*sin(PI*FMath::Clamp(.12+.84*W,0.,.97));
                return Stern+Blade*(86.*W)+(Beam^Blade)*Wide+Beam*(13.*W*W);
            },[&](double,double W)
            {
                return FPaint(FMath::Lerp(Dye(0xc51f3b,.1),Dye(0xff9a4a,.26),float(W)),.45+1.1*W);
            });
        // A gilt clasp steadies the neck against the upper eave.
        const V Grip=Spine(.808);
        Kit.Art(Neck).Hoop(Grip,22.5,3.4,Honey,26,6,FQuat::FindBetweenNormals(V::UpVector,(Spine(.816)-Spine(.8)).GetSafeNormal()));
        Kit.Art(Neck).Rod(Grip-Step(Heading)*21.,Square+Step(Heading)*146.+Z(662),4.2,Honey,8);

        const V Crown=Spine(1);
        const FQuat Gaze=Swivel(Heading+PI)*FQuat(V::RightVector,.12);
        auto Head=[&](double X,double Y,double H){return Crown+Gaze.RotateVector(V(X,Y,H));};
        Kit.Block(Neck,Head(30,0,-2),V(50,27,27),Gaze);
        FReefMesh& Mane=Kit.Ribbon(Neck);
        const FPaint Mask(0xfff1d2,.95,0,.48),Lips(0xff7a52,.95,0,.5),Throat(0x9c2440,.95);
        Mane.Globe(Head(22,0,2),V(41,27,29),Mask,22,Gaze);
        // The muzzle is one funnel of paper, rolled out at the lips.
        FBench{Mane,Crown,Gaze}.Spun(V(0,0,-5),V::ForwardVector,20,{{38.,22.6,Mask},{52.,18.4,Mask},{66.,13.4,Mask},{78.,11.,Mask},{79.,11.,Lips},
            {88.,12.,Lips},{94.,14.8,Lips},{96.4,14.6,Lips},{96.4,12.6,Lips},{95.,11.4,Throat},{88.,0.,Tone(Throat,.5f)}});
        for(int S:{-1,1})
        {
            const V Glance=Gaze.RotateVector(V(.22,S,.16).GetSafeNormal()),Eye=Head(38,S*21.5,8);
            const FPaint Iris(0xffb84a,.95,0,.5);
            Outside(Mane,Eye).Spun(V::ZeroVector,Glance,22,{{-5.,15.,Tone(Iris,.6f)},{1.6,15.8,Iris},{4.6,14.4,Iris},{5.2,10.,Tone(Iris,.8f)}});
            Mane.Globe(Eye+Glance*3.5,V(11),FPaint(0x1b1430,.95),16);
            Mane.Globe(Eye+Glance*11.5+Z(4.5),V(3.4),FPaint(0xfff6dc,.95,0,1.2),8);
            // Gill fan and one long whisker on either side.
            Sheet(Mane,18,2,[&](double U,double W)
            {
                const double Fan=(U-.5)*1.9,R=8.+W*(52.+7.*cos(U*Tau*3.));
                return Head(2.-.72*R*cos(Fan),S*(17.+.6*R*cos(Fan)),R*sin(Fan)-3.);
            },[&](double,double W)
            {
                return FPaint(FMath::Lerp(Dye(0xc51f3b,.1),Dye(0xff8a4a,.26),float(W)),.95+.7*W);
            });
            Sheet(Mane,1,12,[&](double U,double W)
            {
                return Head(82.-58.*W*W,S*(9.+34.*W),-11.-W*(66.-24.*W)+(U-.5)*(5.-3.*W));
            },[&](double,double W)
            {
                return FPaint(Dye(0xffb54a,.16),.95+1.3*W);
            });
        }
        for(int J=-2;J<=2;J++)
            Sheet(Mane,1,16,[&](double U,double W)
            {
                const double Spoon=FMath::SmoothStep(.7,.92,W)*(1.-FMath::SmoothStep(.94,1.05,W));
                const double Wide=(U-.5)*(17.-9.*W+11.*Spoon),Fold=.7+J*.4;
                return Head(10.-5.*FMath::Abs(J)-W*(22.+88.*W),J*(7.+23.*W)+Wide*cos(Fold),
                    26.+W*(136.-72.*W)*(1.-.13*FMath::Abs(J))+Wide*sin(Fold));
            },[&](double,double W)
            {
                return FPaint(FMath::Lerp(Dye(0xd3263f,.12),Dye(0xffb04a,.3),float(W)),.95+2.1*W*W);
            });
        // The lure reaches out like a lamplighter's pole, with a flame at the tip.
        // It bobs above the pearl, which stays still in its claws on the finial.
        const V Brow=Head(18,0,29),Flame=Moon+Step(Heading)*9.+Z(62),Bow=(Brow+Flame)*.5+Z(104);
        auto Lure=[&](double W){return FMath::Lerp(FMath::Lerp(Brow,Bow,W),FMath::Lerp(Bow,Flame,W),W);};
        const int First=Mane.P.Num();
        const FPaint Whip(0xffb54a,.95,0,.35);
        Outside(Mane).Tube(14,7,[&](int M){return FKnot{Lure(M/14.),2.9-.065*M};},Whip,Whip);
        // The share of the wind falls towards the tip, to hold it to its flame.
        for(int K=First;K<Mane.P.Num();K++)Mane.UV[K].X=.95-.36*((K-First)/7)/14.;
        Mane.Globe(Flame-Z(5),V(6.5,6.5,9),FPaint(0xffe9a8,.6,0,3.2),14);
    }
    if(District==2)
    {
        // A lacquered bridge crosses a mirror pool, under a gate tiled like
        // the back of a carp. The gate is two halves. Each hangs on its own
        // pillar with a mast of windsocks above, so felling a pillar drops
        // its beam, tiles and fish and leaves the other half standing.
        const double Face=Angle+.5;
        const bool Draw=FApp::CanEverRender();
        FNightBuild Kit(Island,Island.At(Square.X,Square.Y),Face);
        const FQuat Upright=Kit.Turn(FQuat(V::RightVector,PI*.5));
        const FPaint Cinnabar(0xe0443a,.4,.07,.08),Granite(0x8f8794,.9),Lichen(0x6a9474,.9);
        auto At=[&](V P){return Kit.At(P);};
        // Squared timber along a curve, level across its width.
        auto Timber=[&](int Id,auto Curve,V Across,double Rise,int Count,FPaint Paint)
        {
            // Crisp along its four edges, with one light from end to end. Hand tells which
            // way the curve was drawn, so that every face looks out.
            const FBench Wood=Within(Kit,Id);
            const V Up=Z(Rise);
            const double Hand=(((Curve(.51)-Curve(.49))^Across)|Up)<0.?-1.:1.;
            for(double K:{-1.,1.})
            {
                const double Q=K*Hand;
                Wood.Band(Count,[&](double T){return Curve(T)-Across*Q+Up*K;},[&](double T){return Curve(T)+Across*Q+Up*K;},Paint,Paint);
                Wood.Band(Count,[&](double T){return Curve(T)+Across*K+Up*Q;},[&](double T){return Curve(T)+Across*K-Up*Q;},Paint,Paint);
            }
            for(double T:{0.,1.})
            {
                const V P=Curve(T),Wide=Across*(T>.5?Hand:-Hand);
                Wood.Quad(P-Wide-Up,P+Wide-Up,P+Wide+Up,P-Wide+Up,Paint);
            }
        };
        // The breeze material reads the first texture coordinate as reach.
        auto Cloth=[&](int Id,V P0,V P1,V P2,V P3,FPaint Paint,double Front,double Rear)
        {
            auto& Sail=Kit.Ribbon(Id);
            const int First=Sail.P.Num();
            Sail.Quad(P0,P1,P2,P3,Paint);
            for(int M=0;M<4;++M)Sail.UV[First+M].X=M==1 || M==2?Rear:Front;
            return First;
        };

        // Water, coping and planks are flush paving without bodies. They
        // outlast the gate and never narrow the lane through it.
        const int Pool=Kit.Paving();
        auto& Paved=Kit.Art(Pool);
        // Half a centimetre of water, deepening towards the middle.
        auto Film=[&](double Outer,double Inner,uint32 Rim,uint32 Core)
        {
            const int First=Paved.P.Num();
            Paved.Lathe(At(Z(.5)),0,0,Outer,Inner,FPaint(Rim,.07,.16,.12),48);
            for(int J=First+1;J<Paved.P.Num();J+=2)Paved.Colors[J]=Dye(Core,.03);
        };
        Film(322,205,0x35b8a2,0x14808a);
        Film(205,0,0x14808a,0x0b4f6c);
        for(int J=0;J<24;++J)
        {
            FPaint Stone(J%3?0x8d8290:0xa3979c,.87);
            Stone.Color*=1.f+.08f*float(sin(J*4.1));
            Paved.Lathe(At(Z(.9)),0,0,352.+5.*sin(J*2.3),318,Stone,2,Tau*(J+.04)/24.,Tau*(J+.96)/24.);
        }
        auto Margin=[](double X){return 148.+30.*pow(FMath::Abs(X)/356.,3.);};
        for(int J=0;J<32;++J)
        {
            const double X0=-356.+J*22.25,X1=X0+21.2;
            FPaint Plank(J%3?0x9c5a45:0xad6a50,.74);
            Plank.Color*=1.f+.07f*float(sin(J*2.7));
            Paved.Quad(At(V(X0,-Margin(X0),1.4)),At(V(X1,-Margin(X1),1.4)),
                       At(V(X1,Margin(X1),1.4)),At(V(X0,Margin(X0),1.4)),Plank);
        }
        for(int S:{-1,1})
            Timber(Pool,[&](double T)
            {
                const double X=FMath::Lerp(-356.,356.,T);
                return V(X,S*(Margin(X)+5.),1.2);
            },V(0,5,0),.7,8,Cinnabar);

        // Painted koi drift through the film of water and slip back under.
        constexpr double School[][4]={{40,264,.25,84},{116,236,-.55,60},{-30,-268,2.9,86},
                                      {66,-246,.4,60},{-236,178,.2,56},{-62,180,3.3,52}};
        constexpr double Stations[]={0,.16,.42,.7,.86,1},Breadth[]={.04,.12,.145,.07,.03,.13};
        for(int J=0;J<UE_ARRAY_COUNT(School);++J)
        {
            const auto& Fish=School[J];
            const FQuat Heading=Kit.Turn(Swivel(Fish[2]));
            auto Spot=[&](double T,double Q)
            {
                return At(V(Fish[0],Fish[1],1.2))+Heading.RotateVector(V(.5-T,Q*GuildArt::Fair(Stations,Breadth,T)+.07*sin(5.2*T),0)*Fish[3]);
            };
            // Every patch of colour takes four cuts, so the fish swells and narrows in one line.
            for(int K=0;K<20;++K)
            {
                const double T0=FMath::Lerp(Stations[K/4],Stations[K/4+1],(K%4)/4.),T1=FMath::Lerp(Stations[K/4],Stations[K/4+1],(K%4+1)/4.);
                Cloth(Pool,Spot(T0,1),Spot(T1,1),Spot(T1,-1),Spot(T0,-1),
                      FPaint((K/4+J)%2?0xff5a2c:J==3?0xffc14a:0xfff0d6,.6,0,.14),.07+.03*T0,.07+.03*T1);
            }
        }
        // Blossom from the wood gathers where the breeze pushes it.
        for(int J=0;J<44;++J)
        {
            const double Share=(J+.5)/44.,A=PI+(J%2?-1.:1.)*(.64+.95*Share*Share);
            const double R=315.-88.*Share*FMath::Frac(J*.618);
            const V Drift=At(V(cos(A)*R,sin(A)*R,1.3)),Long=Step(J*2.4)*4.6,Wide=Step(J*2.4+PI*.5)*3.1;
            Cloth(Pool,Drift-Long,Drift-Wide,Drift+Long,Drift+Wide,FPaint(J%3?0xffb8cf:0xff8fb0,.6,0,.12),.04,.07);
        }
        constexpr double Lilies[][3]={{162,240,21},{130,272,16},{196,230,13},{92,290,12},{-84,-286,14},{60,-292,12}};
        for(int J=0;J<UE_ARRAY_COUNT(Lilies);++J)
        {
            const auto& Pad=Lilies[J];
            const FBench Float=Outside(Paved,At(V(Pad[0],Pad[1],1.1)));
            const FPaint Green(J%2?0x4da35f:0x35875b,.55);
            // Each is split to the stalk and veined from there, with its rim turned up off the water.
            Float.Sheet(24,2,[&](double U,double T)
            {
                const double Far=T<.5?1.-.32*T:1.68*(1.-T),Lift=T<.5?FMath::Lerp(1.7+.6*sin(17.*U+J),.1,2.*T):.4*T-.1;
                return Step(J*1.7+5.7*U)*(Pad[2]*Far)+Z(Lift);
            },[&](double U,double T){return Tone(Green,float(FMath::Lerp(.86,1.16,T)+.09*cos(12.*Tau*U)));});
            if(J%4)continue;
            // Eight petals lie open on the pad, and five more still stand about the heart.
            const FPaint Petal(0xffa3c4,.6,0,.34);
            for(int K=0;K<13;++K)
            {
                const bool Young=K>7;
                const FQuat Way=Swivel(Young?Tau*(K-8)/5.+.3:Tau*K/8.);
                const V Rib[]={Young?V(1.8,0,2.):V(2.4,0,1.6),Young?V(5.8,0,6.6):V(8.6,0,3.6),Young?V(8.,0,14.):V(14.6,0,9.6)};
                Float.Sheet(2,4,[&](double U,double T)
                {
                    // The edges are drawn up and in, so that every petal is a spoon.
                    const double Side=1.-2.*U,Wide=(Young?3.6:4.5)*FMath::Pow(FMath::Max(0.,sin(UE_DOUBLE_PI*FMath::Pow(T,.8))),.75);
                    return Way.RotateVector(Spline(Rib,3,T)+V(-.12*Side*Side,Side,.24*Side*Side)*Wide);
                },[&](double,double T){return Tone(Petal,float((Young?1.08:.98)-.16*T));});
            }
            Float.Spun(Z(1.),8,{{0.,3.2,Tone(Honey,.7f)},{4.,4.2,Honey},{6.8,2.6,Honey},{7.6,0.,Tone(Honey,1.2f)}});
        }

        auto Crown=[](double X){return 36.+54.*(1.-FMath::Square(X/198.));};
        // The timbers lift towards their outer ends.
        auto Lift=[](double Y){return 26.*pow(FMath::Abs(Y)/328.,2.6);};
        auto Level=[&](double H,double End)
        {
            return [=](double T){return V(0,End*T,H+Lift(End*T));};
        };
        // X runs from the ridge to either eave.
        auto Slope=[&](double X,double Y)
        {
            const double U=FMath::Min(1.,FMath::Abs(X));
            return V(X*130.,Y,475.+96.*pow(1.-U,1.55)+Lift(Y));
        };
        auto Course=[&](double X,double H,double End)
        {
            return [=](double T){return Slope(X,End*T)+Z(H);};
        };

        // A fixed ring holds a sleeve of overlapping cloth scales. Its reach
        // grows from the mouth to the tail, so the whole fish swims. The firm
        // front of the body is solid, to be shot down or landed on.
        auto Carp=[&](int Id,double Y,double H,double Scale,uint32 Hue,int Rows,int Sides)
        {
            const V Head(-88.*Scale-10.,Y,H);
            Kit.Block(Id,Head+V(-207,0,14)*Scale,V(190,80,84)*Scale);
            if(!Draw)return;
            const V Mouth=At(Head),Eyelet=At(V(0,Y,H+24.*Scale));
            const FPaint Back(Hue,.6,0,.17),Belly(0xfff0cc,.6,0,.17);
            auto& Frame=Kit.Art(Id);
            auto& Silk=Kit.Ribbon(Id);
            auto Sway=[&](double T){return 2.2*Scale*T*T;};
            auto Place=[&](double T,V Offset)
            {
                return At(Head+(V(-690.*T,0,28.*sin(3.3*T)-58.*T*T)+Offset)*Scale);
            };
            auto Skin=[&](double T,double A,double Swell)
            {
                const double Girth=(FMath::Lerp(82.,33.,pow(T,1.25))+44.*sin(PI*pow(T,.62)))*Swell;
                return Place(T,V(0,cos(A)*Girth*.96,sin(A)*Girth*1.04));
            };
            for(int J=0;J<Rows;++J)for(int K=0;K<Sides;++K)
            {
                const double T0=J/double(Rows),T1=FMath::Min(1.,(J+1.2)/Rows);
                const double A0=Tau*(K+.5*(J%2))/Sides,A1=A0+Tau/Sides,Mid=(A0+A1)*.5;
                const bool Light=sin(Mid)<-.4 || J==2 ||
                    (J>2 && cos(2.*Mid+9.*T0)+sin(3.*Mid-11.*T0)>.9);
                const int First=Cloth(Id,Skin(T0,A0,1.),Skin(T1,A0,1.05),Skin(T1,A1,1.05),Skin(T0,A1,1.),
                                      Light?Belly:Back,Sway(T0),Sway(T1));
                for(int M=0;M<4;++M)
                {
                    const double A=M<2?A0:A1;
                    Silk.N[First+M]=Kit.Heading.RotateVector(V(.15,cos(A),sin(A))).GetSafeNormal();
                    if(M==0 || M==3)Silk.Colors[First+M]*=.64f;
                }
            }
            Frame.Hoop(Mouth,83.*Scale,7.*Scale,Honey,2*Rows+4,6,Upright);
            for(int J=0;J<3;++J)
            {
                const double A=Tau*J/3.+.52;
                Frame.Rod(Mouth+Kit.Heading.RotateVector(V(0,cos(A),sin(A)))*83.*Scale,Eyelet,1.7,Post,5);
            }
            for(double A:{.44,PI-.44})
            {
                const V Out=Kit.Heading.RotateVector(V(0,cos(A),sin(A))),Eye=Skin(.085,A,1.01);
                Outside(Frame,Eye).Spun(V::ZeroVector,Out,24,{{-8.*Scale,28.*Scale,Tone(Pale,.66f)},{1.*Scale,30.*Scale,Pale},{4.4*Scale,28.*Scale,Pale},
                    {5.6*Scale,19.6*Scale,Pale},{5.6*Scale,19.6*Scale,Post},{8.*Scale,12.*Scale,Post},{9.*Scale,0.,Tone(Post,1.4f)}});
                Frame.Globe(Eye+Out*8.*Scale+Z(7.*Scale),V(5.*Scale),Pale,8);
            }
            for(int J=0;J<12;++J)
            {
                const double T0=.23+.035*J,T1=T0+.035;
                auto Crest=[&](double T)
                {
                    return Skin(T,PI*.5,1.)+Z((14.+64.*sin(PI*(T-.17)/.53))*Scale)-Kit.Heading.GetAxisX()*52.*Scale;
                };
                Cloth(Id,Skin(T0,PI*.5,.99),Skin(T1,PI*.5,.99),Crest(T1),Crest(T0),J/2%2?Belly:Back,Sway(T0),Sway(T1));
            }
            for(int S:{-1,1})for(int J=0;J<8;++J)
            {
                const double T0=.27+.0225*J,T1=T0+.0225,A=S>0?-.3:PI+.3;
                auto Pectoral=[&](double T)
                {
                    return Skin(T,A,1.)+Kit.Heading.RotateVector(V(-96,S*(112.-260.*(T-.27)),-58))*Scale;
                };
                Cloth(Id,Skin(T0,A,.98),Pectoral(T0),Pectoral(T1),Skin(T1,A,.98),J/2%2?Belly:Back,Sway(T0+.02),.75*Scale);
            }
            for(int Lobe:{-1,1})for(int J=0;J<5;++J)for(int K=0;K<4;++K)
            {
                auto Fin=[&](double U,double T)
                {
                    return Place(1.,V(-(168.+74.*U)*T,Lobe*16.*T*U,Lobe*(33.*U+(20.+104.*U)*T*T)));
                };
                auto Flow=[&](double T){return Sway(1.)+1.5*Scale*T*T;};
                const double U0=J*.2,U1=U0+.2,T0=K*.25,T1=T0+.25;
                Cloth(Id,Fin(U0,T0),Fin(U0,T1),Fin(U1,T1),Fin(U1,T0),J%2?Belly:Back,Flow(T0),Flow(T1));
            }
        };

        // Six groups to a half. The beam and the mast stand on the pillar,
        // the roof lies on the beam, and both parapets rest on the ground.
        for(int S:{-1,1})
        {
            const V Foot=At(V(0,S*206,0));
            const int Pillar=Kit.Panel(ENightPart::Timber,420);
            auto& Column=Kit.Art(Pillar);
            Column.Lathe(Foot,0,476,28,23,Cinnabar,26);
            Column.Lathe(Foot,476,476,23,0,Post,26);
            Column.Lathe(Foot,0,110,35,31.2,Post,26);
            const FBench Joiner=Outside(Column,Foot);
            Joiner.Spun(V::ZeroVector,26,{{107.,30.6,Tone(Honey,.66f)},{108.4,32.4,Honey},{111.4,32.4,Honey},{113.4,30.4,Honey},{114.,26.,Tone(Honey,.8f)}});
            for(double H:{20.,326.,404.})Collar(Joiner,Z(H),V::UpVector,H<99.?33.:23.,H<99.?36.5:28.,4.,Honey,26);
            for(int J=0;J<3;++J)
                Column.Lathe(Foot+Z(.75),0,0,56+J*20,53.4+J*20.5,FPaint(0x6fd8bd,.14,.1,.1),44);
            Kit.Rod(Pillar,V(-20,S*206,336),V(-56,S*206,336),3.,Post,6);
            Kit.Rod(Pillar,V(-48,S*206,318),V(-48,S*206,336),1.6,Post,5);
            Kit.WorldWick(Pillar,At(V(-48,S*206,292)),23,0xf54333);
            Kit.Block(Pillar,V(0,S*206,226),V(24,24,250));

            for(int End:{-1,1})
            {
                // A parapet sweeps down from the pillar like a drum bridge and
                // stops inside the pool, so every shop door keeps its approach.
                const int Wing=Kit.Panel(ENightPart::Timber);
                auto& Wall=Kit.Art(Wing);
                auto Arc=[&](double T,double Share)
                {
                    const double X=FMath::Lerp(24.,190.,T);
                    return V(End*X,S*206.,Crown(X)*Share);
                };
                for(double Y:{-5.,5.})
                {
                    auto Sill=[&](double T){return V(Arc(T,1.).X,S*206.+Y,0);};
                    auto Cope=[&](double T){return Arc(T,1.)+V(0,Y,0);};
                    const FPaint Damp=Tone(Cinnabar,.8f);
                    if(End*Y<0.)Within(Kit,Wing).Band(12,Sill,Cope,Damp,Cinnabar);
                    else Within(Kit,Wing).Band(12,Cope,Sill,Cinnabar,Damp);
                }
                Timber(Wing,[&](double T){return Arc(T,1.)+Z(3);},V(0,9,0),4.,12,Rail);
                Timber(Wing,[&](double T){return Arc(T,.7);},V(0,6.5,0),1.7,12,Honey);
                Kit.Box(Wing,V(End*107.,S*206.,6),V(83,8,7),Post);
                for(double X:{28.5,66.,130.})
                    Kit.Box(Wing,V(End*X,S*206.,Crown(X)*.5),V(4.5,7.5,Crown(X)*.5),Rail);
                const V Bollard=At(V(End*201.,S*206.,0));
                // Post, gilt collar and flame-shaped finial, turned from one trunk.
                Outside(Wall,Bollard).Spun(V::ZeroVector,18,{{0.,13.6,Tone(Cinnabar,.6f)},{5.,12.8,Cinnabar},{75.4,12.2,Cinnabar},{75.4,13.6,Tone(Honey,.7f)},
                    {77.4,14.8,Honey},{82.,14.8,Honey},{83.8,13.4,Honey},{84.6,8.6,Tone(Honey,.8f)},{88.,10.2,Honey},{94.,11.8,Honey},{100.,11.,Honey},
                    {106.,7.,Honey},{111.,4.,Honey},{122.,0.,Honey}});
                // One raked slab stays within 5 cm of the sloping cap.
                Kit.Block(Wing,V(End*93.,S*206.,28.5),V(86.5,9,50),FQuat(V::RightVector,End*.2865));
                Kit.Block(Wing,V(End*201.,S*206.,51),V(11.5,11.5,55));
            }

            const int Beam=Kit.Panel(ENightPart::Timber,220);
            Kit.RestOn(Beam,Pillar);
            Kit.Solid(Beam,V(0,S*133,352),V(11,133,13),Cinnabar);
            Kit.Box(Beam,V(0,S*268,352),V(13.5,6,15.5),Honey);
            Timber(Beam,Level(430,S*322),V(30,0,0),17,10,Cinnabar);
            Kit.Block(Beam,V(0,S*161,440),V(32,161,26));
            // The middle block is halved, so the joint closes without a gap.
            Kit.Box(Beam,V(0,S*6.5,455),V(22,6.5,9),Rail);
            for(int J=1;J<=3;++J)Kit.Box(Beam,V(0,S*J*88,455+Lift(J*88)),V(22,13,9),J%2?Honey:Rail);
            Kit.Rod(Beam,V(0,S*318,392),V(0,S*318,446),2.4,Post,5);
            Kit.WorldWick(Beam,At(V(0,S*318,350)),36,0xff6238);
            auto& Frieze=Kit.Art(Beam);
            for(int J=0;J<3;++J)
            {
                // Carved waves, with glass chimes below on paper tails.
                const double Y=S*(31.+61.*J);
                Frieze.Hoop(At(V(0,Y,365)),29,3.4,Honey,20,6,Upright,PI*.5,PI*1.5);
                Frieze.Hoop(At(V(0,Y,365)),15,2.4,Mint,14,5,Upright,PI*.5,PI*1.5);
                const V Bell(0,Y,316-6*J);
                const FPaint Shell(0x9deadf,.12,.1,.3);
                Kit.Rod(Beam,V(0,Y,341),Bell+Z(14),1.1,Post,5);
                Within(Kit,Beam).Spun(Bell,16,{{1.4,10.4,Tone(Shell,.45f)},{-1.2,12.2,Tone(Shell,.7f)},{0.,13.4,Shell},{5.,12.8,Shell},{10.,11.2,Shell},
                    {14.,7.4,Shell},{16.4,2.8,Shell},{17.4,0.,Shell}});
                Cloth(Beam,At(Bell+V(0,-6,-2)),At(Bell+V(0,-6,-44)),At(Bell+V(0,6,-44)),At(Bell+V(0,6,-2)),
                      FPaint(Lacquer[J+(S>0?3:0)],.7,0,.16),0.,.5);
            }

            const int Roof=Kit.Panel(ENightPart::Roof);
            Kit.RestOn(Roof,Beam);
            Timber(Roof,Level(469,S*332),V(120,0,0),4,10,Post);
            Timber(Roof,Course(0,7,S*334),V(13,0,0),11,10,Rail);
            Timber(Roof,Course(0,20,S*334),V(6,0,0),3,10,Honey);
            // The soffit lies on the beam. It rolls up towards the outer end
            // with the timbers, and so does the slab under each slope.
            const FQuat Roll(V::ForwardVector,S*.065);
            Kit.Block(Roof,V(0,S*166,474),V(120,166,6),Roll);
            auto& Tiles=Kit.Art(Roof);
            for(int Slant:{-1,1})
            {
                Kit.Block(Roof,V(Slant*65,S*163,511),V(81,164,9),Roll*FQuat(V::RightVector,Slant*.636));
                Timber(Roof,Course(Slant,0,S*334),V(6,0,0),6,10,Cinnabar);
                Timber(Roof,[&](double T){return Slope(Slant*T,S*333.)+Z(6);},V(0,6,0),7,8,Rail);
                // Boards close both gables, including the joint between halves.
                for(double Y:{S*1.,S*331.})for(int K=0;K<4;++K)
                {
                    const V P=Slope(Slant*K*.25,Y),Q=Slope(Slant*(K+1)*.25,Y);
                    const double Sill=471.+Lift(Y);
                    Tiles.Quad(At(V(P.X,Y,Sill)),At(V(Q.X,Y,Sill)),At(Q),At(P),Post);
                }
                if(!Draw)continue;
                const double Near=S<0?-330.:0.,Far=Near+330.;
                for(int Row=0;Row<5;++Row)for(int K=0;K<11+Row%2;++K)
                {
                    // Each glazed scale laps the next course, light at the lip
                    // and dark where it tucks under.
                    const double Tip=Near+30.*(K+(Row%2?0.:.5)),U=Row*.2;
                    const double Y0=FMath::Max(Near,Tip-14.6),Y1=FMath::Min(Far,Tip+14.6);
                    const V Rim[]={Slope(Slant*U,Y0)+Z(1),Slope(Slant*U,Y1)+Z(1),Slope(Slant*(U+.15),Y1)+Z(5),
                                   Slope(Slant*(U+.25),Tip)+Z(6.5),Slope(Slant*(U+.15),Y0)+Z(5)};
                    const V Out=Kit.Heading.RotateVector((Rim[1]-Rim[0])^(Rim[3]-Rim[0])).GetSafeNormal()*-Slant;
                    FPaint Glaze(0x2b9c86,.27,.14,.06);
                    Glaze.Color*=1.f+.17f*float(sin(K*5.3+Row*2.1+S*1.9+Slant));
                    const int First=Tiles.P.Num(),Flip=Slant>0?1:0;
                    for(int J=0;J<5;++J)
                        Tiles.Vertex(At(Rim[J]),Out,J<2?FPaint(0x0d4a56,.27,.14,.04):Glaze);
                    for(int J=0;J<3;++J)Tiles.Tri(First,First+J+2-Flip,First+J+1+Flip);
                }
            }
            for(int Lobe:{0,1})
            {
                // Gilded tail flukes finish the ridge.
                auto Fluke=[&](double T,double Q,double X)
                {
                    const V Path=Lobe?V(0,S*(10.*T-26.*T*T),94.*T):V(0,S*(66.*T+8.*T*T),26.*T+44.*T*T);
                    const V Broad=Lobe?V(0,S*.97,.24):V(0,-S*.55,.83);
                    return At(Slope(0,S*326.)+Z(16)+Path+Broad*(Q*15.*sin(PI*(.2+.74*T)))+V(X*6.*(1.-.8*T),0,0));
                };
                const FPaint Hollow=Tone(Honey,.76f);
                for(double Q:{-1.,1.})for(double X:{-1.,1.})
                {
                    // Four faces, each from a thin edge up to the keel on its own side.
                    auto Hem=[&](double T){return Fluke(T,Q,0);};
                    auto Keel=[&](double T){return Fluke(T,0,X);};
                    if(S*Q*X*(Lobe?1.:-1.)>0.)Outside(Tiles).Band(9,Hem,Keel,Hollow,Honey);
                    else Outside(Tiles).Band(9,Keel,Hem,Honey,Hollow);
                }
            }

            const double Peak=S<0?1446.:968.;
            const int Mast=Kit.Panel(ENightPart::Timber);
            Kit.RestOn(Mast,Pillar);
            auto& Rig=Kit.Art(Mast);
            Kit.Rod(Mast,V(0,S*206,470),V(0,S*206,Peak),6.5,Post,12);
            Rig.Globe(Foot+Z(Peak),V(15),Honey,16);
            Kit.Block(Mast,V(0,S*206,(470.+Peak)*.5),V(6,6,(Peak-470.)*.5));
            if(S>0)
            {
                Carp(Mast,206,852,.72,0xffb02e,12,12);
                continue;
            }
            Carp(Mast,-206,1236,1.08,0xff4b35,16,16);
            Carp(Mast,-206,932,.66,0x318cc9,12,12);
            if(!Draw)continue;
            // A golden wind wheel and seven streamers top the tall mast.
            const V Wheel=Foot+Z(Peak);
            Rig.Hoop(Wheel,31,3,Honey,30,5,Upright);
            for(int J=0;J<3;++J)
            {
                const V Spoke=Kit.Heading.RotateVector(V(0,cos(J*PI/3.),sin(J*PI/3.)))*31.;
                Rig.Rod(Wheel-Spoke,Wheel+Spoke,1.8,Honey,5);
            }
            Rig.Hoop(At(V(-30,-206,1398)),20,3,Honey,22,5,Upright);
            Kit.Rod(Mast,V(0,-206,1398),V(-30,-206,1418),2,Post,5);
            for(int J=0;J<7;++J)
            {
                auto Tape=[&](double T,double Q)
                {
                    const double A=Tau*J/7.;
                    return At(V(-30.-420.*T,-206.+20.*cos(A),1398.+20.*sin(A)-46.*T*T+Q*7.5));
                };
                for(int K=0;K<8;++K)
                {
                    const double T0=K*.125,T1=T0+.125;
                    Cloth(Mast,Tape(T0,-1),Tape(T1,-1),Tape(T1,1),Tape(T0,1),
                          FPaint(Lacquer[J],.6,0,.2),2.6*T0*T0,2.6*T1*T1);
                }
            }
        }

        // A stone lantern greets the road. Its cover is slim at the shaft and
        // broad at the light, like the carving.
        const int Shrine=Kit.Panel(ENightPart::Masonry);
        const V Lamp(-146,-264,0);
        const FPaint Flame(0xffb650,.3,.1,1.9),Worn=Tone(Granite,.74f),Moss=Tone(Lichen,.7f);
        const FBench Chisel=Within(Kit,Shrine);
        // Six dressed faces to a course, each cut flat.
        auto Carve=[&](double Lo,double Hi,double R0,double R1,const FPaint& Low,const FPaint& High)
        {
            for(int K=0;K<6;++K)
            {
                const V A=Step(Tau*K/6.),B=Step(Tau*(K+1)/6.);
                Chisel.Quad(Lamp+A*R0+Z(Lo),Lamp+B*R0+Z(Lo),Lamp+B*R1+Z(Hi),Lamp+A*R1+Z(Hi),Low,High);
            }
        };
        Carve(0,17,38,35,Worn,Granite);
        Carve(17,20,35,32,Granite,Tone(Granite,1.15f));
        Carve(20,20,32,0,Granite,Granite);
        // The shaft was turned, and spreads at both ends to meet the stones it joins.
        Chisel.Spun(Lamp,18,{{19.,20.,Worn},{23.,18.6,Granite},{30.,15.2,Granite},{52.,13.2,Granite},{74.,12.8,Granite},{89.,14.4,Granite},{97.,19.,Worn}});
        Carve(96,107,17,32,Worn,Granite);
        Carve(107,110,32,33,Granite,Tone(Granite,1.15f));
        Carve(110,110,33,0,Granite,Granite);
        Carve(110,150,18,18,Flame,Tone(Flame,.8f));
        for(int K=0;K<6;++K)
        {
            // The roof lies easy at the eave, climbs to the knob and lifts at its six corners.
            auto Side=[&](double U){return FMath::Lerp(Step(Tau*K/6.),Step(Tau*(K+1)/6.),U);};
            auto Hip=[&](double U,double T)
            {
                const double Kick=7.*FMath::Pow(FMath::Abs(2.*U-1.),3.)*FMath::Square(1.-T);
                return Lamp+Side(U)*FMath::Lerp(44.,8.,T)+Z(154.+32.*FMath::Pow(T,1.6)+Kick);
            };
            auto Lip=[&](double U){return Hip(U,0.)-Z(5.);};
            Chisel.Sheet(6,5,Hip,[&](double,double T){return Blend(Lichen,Moss,float(T));});
            Chisel.Band(6,Lip,[&](double U){return Hip(U,0.);},Worn,Lichen);
            Chisel.Band(6,[&](double U){return Lamp+Side(U)*16.+Z(150);},Lip,Worn,Granite);
        }
        Chisel.Spun(Lamp,16,{{183.,9.6,Worn},{187.,10.6,Granite},{189.6,7.4,Worn},{194.,10.,Granite},{200.,10.4,Granite},{205.,7.,Granite},{209.,3.2,Granite},{214.,0.,Granite}});
        for(int J=0;J<6;++J)
        {
            const V Corner=V(-146,-264,109)+Step(Tau*J/6.)*21.;
            Kit.Rod(Shrine,Corner,Corner+Z(42),3.2,Granite,5);
        }
        Kit.Block(Shrine,V(-146,-264,46),V(15,15,50));
        Kit.Block(Shrine,V(-146,-264,143),V(31,31,47));

        // Opposite, a pruned cloud pine grips a mossy rock as one group.
        const int Pine=Kit.Panel(ENightPart::Timber,230);
        const FBench Growth=Within(Kit,Pine);
        // The rock is broken in flat faces. Eight corners go round each of its three ledges, and
        // Rim walks along a ledge from one corner to the next.
        auto Crag=[&](int Row,int K)
        {
            constexpr double Bulk[]={1.02,1.08,.86},Tier[]={-3.2,13.6,31.2};
            const double A=Tau*(K%8)/8.+.3*Row,R=Bulk[Row]*(1.+.11*sin(2.9*(K%8)+1.7*Row));
            return V(-146.+47.*R*cos(A),264.+31.*R*sin(A),Tier[Row]);
        };
        auto Rim=[&](int Row,double U)
        {
            const int K=FMath::Min(7,int(8.*U));
            return FMath::Lerp(Crag(Row,K),Crag(Row,K+1),8.*U-K);
        };
        const V Middle(-146,264,0);
        auto Away=[&](V Spot){return (Spot-Middle).GetSafeNormal2D();};
        for(int Row=0;Row<2;++Row)for(int K=0;K<8;++K)Growth.Quad(Crag(Row,K),Crag(Row,K+1),Crag(Row+1,K+1),Crag(Row+1,K),Granite);
        // Moss has crept over the top of it in one soft skin, which hangs lower between the corners.
        Growth.Sheet(16,3,[&](double U,double T)
        {
            const V Ledge=Rim(2,U),Heart=Middle+Z(Ledge.Z),Hem=FMath::Lerp(Ledge,Rim(1,U),.16-.1*cos(8.*Tau*U));
            const V Drape[]={Hem+Away(Hem)*1.5,FMath::Lerp(Heart,Ledge,.93)+Z(4.6),FMath::Lerp(Heart,Ledge,.5)+Z(12.4),Middle+Z(45.)};
            return Spline(Drape,4,T);
        },[&](double,double T){return Tone(Lichen,float(.66+.44*FMath::Min(1.,2.*T)));});

        const V Trunk[]={V(-146,264,30),V(-152,256,108),V(-134,242,182),V(-150,222,252),V(-157,215,271)};
        const FPaint Bark(0x6d4038,.88),Furrow=Tone(Bark,.72f);
        // It spreads where it stands, and runs on up into the highest pad.
        Growth.Tube(14,10,[&](int M){const double T=M/14.;return FKnot{Spline(Trunk,5,T),14.-8.6*T+6.*FMath::Pow(1.-T,11.)};},Furrow,Bark);
        for(int K:{0,2,5,7})
        {
            // A root comes out over the moss and grips the stone down one of its corners.
            const V Top=Crag(2,K),Low=Crag(1,K),Side=Away(Top);
            const V Grip[]={Middle+Side*7.+Z(53.),FMath::Lerp(Middle+Z(64.),Top,.6),Top+Side*.8+Z(3.6),
                FMath::Lerp(Top,Low,.55)+Side*1.6,FMath::Lerp(Top,Low,.96)+Side*.5};
            Growth.Tube(6,5,[&](int M){return FKnot{Spline(Grip,5,M/6.),M<6?6.6-.86*M:0.};},Bark,Furrow);
        }
        // Each pad is one skin drawn over a heap of clumps: a broad bed, seven tufts round the
        // edge and three crowns on top. A ray from the middle finds the farthest of them, and
        // where two are nearly as far the hollow between them is filled in.
        auto Cloud=[&](V Limb,V P,double R)
        {
            if(!Draw)return;
            struct FClump {V At,Size;FLinearColor Dyed;};
            const FLinearColor Deep=Dye(0x17594a),Full=Dye(0x3f9a5c),Fresh=Dye(0x6db85f);
            const FQuat Way=Swivel(R);
            TArray<FClump,TInlineAllocator<11>> Clumps;
            Clumps.Add({V(0,0,-.02),V(.86,.8,.26),Deep});
            for(int J=0;J<7;++J)Clumps.Add({V(.64,.59,0)*Step(Tau*J/7.)+Z(.04*sin(2.6*J)),V(.35,.33,.2),FMath::Lerp(Deep,Full,.55f)});
            for(int J=0;J<3;++J)Clumps.Add({Step(Tau*J/3.)*.4+Z(.16),V(.5,.5,.31),J?Full:Fresh});
            // The heap seen along one ray: how far it reaches, and the paint there.
            constexpr double Sharp=9.;
            auto Heap=[&](double U,double T,FLinearColor& Paint)
            {
                // Rows crowd towards the edge and the top. Few are spent on the shade beneath.
                const double Rise=UE_DOUBLE_PI*(FMath::Pow(T,.72)-.5);
                const V Ray(cos(Rise)*cos(Tau*U),.92*cos(Rise)*sin(Tau*U),.3*sin(Rise));
                double Sum=0.;
                Paint=FLinearColor(0.f,0.f,0.f,0.f);
                for(const FClump& Clump:Clumps)
                {
                    const V Reach=Ray/Clump.Size,Off=Clump.At/Clump.Size;
                    const double A=Reach|Reach,B=Reach|Off,Room=B*B-A*((Off|Off)-1.);
                    if(Room<=0.)continue;
                    const double Share=FMath::Pow(FMath::Max(0.,(B+FMath::Sqrt(Room))/A),Sharp);
                    Sum+=Share;
                    Paint+=Clump.Dyed*float(Share);
                }
                Paint*=float((.86+.26*FMath::SmoothStep(-.4,.7,sin(Rise))+.05*sin(5.*Tau*U+17.*T))*(Rise<-.2?.62:1.)/Sum);
                Paint.A=0.f;
                return Way.RotateVector(Ray)*(R*FMath::Pow(Sum,1./Sharp));
            };
            FLinearColor Leafy;
            Growth.Sheet(R>50.?28:21,7,[&](double U,double T){return P+Heap(U,T,Leafy);},
                [&](double U,double T){Heap(U,T,Leafy);return FPaint(Leafy,.9);});
            // The trunk itself runs up into the highest pad. A limb swells where it leaves the
            // trunk, dips, and forks under what it carries.
            const double Long=(P-Limb).Size();
            if(Long<30.)return;
            const V Bend[]={Limb,FMath::Lerp(Limb,P,.55)-Z(.1*Long),P};
            Growth.Tube(6,7,[&](int M){return FKnot{Spline(Bend,3,M/6.),M?6.6-.6*M:8.4};},Furrow,Bark);
            for(double S:{-1.,1.})
            {
                const V Fork=Spline(Bend,3,.42),End=P+Way.RotateVector(Step(1.9*S)*(.52*R))-Z(.08*R);
                Growth.Tube(3,5,[&](int M){return FKnot{FMath::Lerp(Fork,End,M/3.)-Z(M%3?.05*R:0.),2.9-.5*M};},Furrow,Bark);
            }
        };
        Cloud(Trunk[3],V(-158,214,274),62);
        Cloud(Trunk[2],V(-92,246,214),44);
        Cloud(Trunk[1],V(-208,238,198),48);
        Cloud(Trunk[2],V(-124,292,188),35);
        Kit.Block(Pine,V(-146,264,18),V(42,27,22));
        Kit.Block(Pine,V(-143,250,110),V(17,20,80));

        // A bamboo spout fills a stone basin across the bridge.
        const int Basin=Kit.Panel(ENightPart::Masonry);
        auto& Trough=Kit.Art(Basin);
        const V Bowl=At(V(150,-262,0)),Stake=At(V(180,-284,0));
        const FPaint Rind(0xa79fa8,.9),Cane(0xaeb868,.55);
        Trough.Lathe(Bowl,-2,12,28,33,Rind,24);
        Trough.Lathe(Bowl,12,37,33,31.6,Rind,24);
        const FBench Potter=Outside(Trough,Bowl);
        const FPaint Wet=Tone(Rind,.62f);
        // A lip worn round by a great many hands, and the wet wall inside it.
        Potter.Spun(V::ZeroVector,24,{{37.,31.6,Rind},{39.4,30.4,Rind},{40.4,28.,Tone(Rind,1.12f)},{39.8,25.2,Rind},{37.,23.4,Wet},{33.,22.8,Wet}});
        Trough.Lathe(Bowl,34,34,23.2,0,FPaint(0x2fa79b,.07,.16,.12),24);
        Kit.Rod(Basin,V(180,-284,-2),V(180,-284,106),5,Cane,12);
        Kit.Rod(Basin,V(187,-289,94),V(158,-268,82),3.7,Cane,10);
        for(double H:{34.,70.,102.})Outside(Trough,Stake).Spun(Z(H),12,{{-2.2,4.9,Tone(Cane,.7f)},{0.,6.3,Cane},{2.2,4.9,Tone(Cane,.8f)}});
        const V Fall[]={V(157.6,-267.6,81),V(152.4,-263.8,62),V(150,-262,33)};
        const FPaint Stream(0xc9f3ea,.08,.1,.3);
        Within(Kit,Basin).Tube(6,7,[&](int M){return FKnot{Spline(Fall,3,M/6.),2.3-.16*M};},Stream,Tone(Stream,1.15f));
        Kit.Block(Basin,V(150,-262,18),V(28,28,22));
        Kit.Block(Basin,V(180,-284,52),V(5,5,56));

        // Low plants grow in the ground itself and never block a player.
        Garden.Add("Fern",At(V(-196,-236,-3)),Face+1.1,.8);
        Garden.Add("Fern",At(V(-86,274,-3)),Face-.6,.72);
        Garden.Add("Cyclamen",At(V(104,-276,-2)),Face+2.1,1.1);
        Garden.Add("Cyclamen",At(V(196,-246,-2)),Face-1.4,.9);
    }
    if(District==3)
    {
        // The Great Steamer. A compass rose of dyed sailcloth shades the food
        // and craft counter, and its crow's nest is a basket of moon buns.
        // Long points stand on poles between the shops. Short points lie on
        // spars toward the doors, clear below the bunting that crosses them.
        // Cream and teal lead, since the maple woods outside are all copper.
        const FPaint Shade(0x2b1c36,.82),Timber(0x7b3936,.7),Bamboo(0xdca458,.62),Cane(0x9c5c33,.7);
        const FPaint Copper(0xc4703f,.36,.5),Dawn(0xffc25c,.55,0,1.15);
        const double Quarter=PI*.25;
        auto Corner=[&](int K,double R,double H){return Square+Step(Angle+(K-.5)*Quarter)*R+Z(H);};
        // Cloth with shared vertices. In Breeze, UV.X is the amount of sway.
        auto Sheet=[](FReefMesh& Cloth,int Cols,int Steps,auto Place,auto Look)
        {
            for(int J=0;J<=Steps;J++)
            for(int I=0;I<=Cols;I++)
            {
                const double U=double(I)/Cols,W=double(J)/Steps;
                const V Across=Place(U+.01,W)-Place(U-.01,W),Down=Place(U,W+.01)-Place(U,W-.01);
                const int K=Cloth.P.Num(),Prior=K-Cols-1;
                Cloth.Vertex(Place(U,W),(Across^Down).GetSafeNormal(),Look(U,W));
                if(!I || !J)continue;
                Cloth.Tri(Prior-1,K,Prior);
                Cloth.Tri(Prior-1,K-1,K);
            }
        };

        // The brick stove and its copper flue are the only permanent parts. The
        // flue is also the mast, so cords and shrouds make fast to its collars.
        for(int K=0;K<2;K++)
            Island.Block(Square+Z(56),V(64,40,64),Swivel(Angle+K*PI*.5));
        Island.Block(Square+Z(137),V(38,38,17),Swivel(Angle));
        Island.Block(Square+Z(508),V(20,20,354),Swivel(Angle));
        const FBench Forge=Outside(Carpentry,Square);
        Carpentry.Lathe(Square,-8,121,70,61.2,Brick,32);
        // Its crown is one dome of brick, bound at the shoulder.
        Forge.Spun(V::ZeroVector,32,{{121.,61.2,Brick},{128.,58.4,Brick},{136.,50.,Brick},{143.,37.,Brick},{149.,23.4,Tone(Brick,.8f)},{153.,15.4,Tone(Brick,.7f)}});
        Collar(Forge,Z(121.6),V::UpVector,60.4,64.,3.,Post,32);
        for(int K=1;K<8;K+=2)
        {
            // Four mouths glow over the goods. The brick bends away from them on either side, so
            // each stands in an iron frame that is let into it.
            const double Way=Angle+K*Quarter;
            const FBench Oven{Carpentry,Square+Step(Way)*62.,Swivel(Way)};
            const GuildArt::FMouth Mouth{13.,101.,106.,114.5};
            GuildArt::Embers(Oven,Mouth,1.2,4.2,5,3,1.9f);
            Oven.Ledge(V(1,0,99.1),V(5,19.4,2.3),Post);
            GuildArt::Surround(Oven,Mouth,{V(0,-.5,-1.),V(0,-.1,3.4),V(0,1.8,4.2),V(0,3.2,3.2),V(0,3.8,-4.)},Post);
        }
        Carpentry.Lathe(Square,150,652,16,15,Copper,20);
        // A lit clerestory separates the two tiers of sail.
        const FPaint Under=Tone(Honey,.6f);
        Forge.Spun(V::ZeroVector,28,{{549.,15.,Under},{544.,38.,Under},{545.4,41.,Honey},{548.,40.,Honey},{548.,38.6,Tone(Dawn,.8f)},{600.,38.4,Dawn},{650.,37.,Tone(Dawn,.86f)}});
        Forge.Spun(V::ZeroVector,28,{{650.,36.,Under},{648.6,42.,Under},{650.,43.8,Honey},{652.4,43.,Honey},{656.,34.,Honey},{661.,22.6,Honey},{667.,15.6,Honey},{668.,14.,Honey}});
        for(double H:{551.,585.,619.})Collar(Forge,Z(H),V::UpVector,38.,40.4,2.2,Timber,28);
        for(int J=0;J<5;J++)
            Carpentry.Lathe(Square,648+J*43,691+J*43,15-J*.3,14.7-J*.3,J%2?Pale:Coral,20);
        Forge.Spun(V::ZeroVector,20,{{861.,13.4,Under},{862.,16.,Honey},{865.,16.6,Honey},{868.6,13.4,Honey},{872.,7.4,Honey},{876.,3.2,Honey},{884.,0.,Honey}});
        for(double H:{CollarTie,830.})Collar(Forge,Z(H),V::UpVector,13.6,21.,5.5,Honey,22);

        // Everything else breaks, and every load runs down to the ground. Four
        // counters and four poles are the roots. A pole holds up its long sail,
        // and a short sail rests a corner on each long ridge beside it. The
        // basket is steadied by the poles' shrouds, and falls with the last one.
        FNightBuild Kit(Island,V::ZeroVector,0.);
        int Stall[4],Pole[4],Long[4],Short[4];
        for(int& Id:Stall)Id=Kit.Panel(ENightPart::Timber,220);
        for(int& Id:Pole)Id=Kit.Panel(ENightPart::Timber,200);
        for(int& Id:Long)Id=Kit.Panel(ENightPart::Roof);
        for(int& Id:Short)Id=Kit.Panel(ENightPart::Roof,130);
        const int Basket=Kit.Panel(ENightPart::Timber,340),Lid=Kit.Panel(ENightPart::Roof);
        for(int K=0;K<4;K++)
        {
            Kit.RestOn(Long[K],Pole[K]);
            Kit.RestOn(Short[K],Long[K]);
            Kit.RestOn(Short[K],Long[(K+3)%4]);
            Kit.RestOn(Basket,Pole[K]);
        }
        Kit.RestOn(Lid,Basket);

        // A chart-maker's star. Every point folds along a taut ridge into one
        // pale half and one dyed half, and bellies a little between its ropes.
        struct FSail
        {
            const int* Panels;
            double Turn,Inner,Reach,Waist,Ridge,RidgeRise,Vale,ValeRise;
            uint32 Light,Dark;
            int Cols,Steps,Tabs;
        };
        const FSail Sails[]={
            {Long,Quarter,30,350,205,332,228,352,196,0xffe9c4,0x127f86,5,11,6},
            {Short,0,26,285,128,468,182,548,92,0xffc24a,0xee4b3a,4,9,5}};
        for(const FSail& Sail:Sails)
        for(int K=0;K<4;K++)
        {
            const int Id=Sail.Panels[K];
            FReefMesh& Canvas=Kit.Ribbon(Id);
            const double Bearing=Angle+Sail.Turn+K*PI*.5;
            for(int S:{-1,1})
            {
                auto Cloth=[&](double U,double W)
                {
                    const double Up=FMath::Max(0.,1.-W);
                    const V Ridge=Step(Bearing)*FMath::Lerp(Sail.Inner,Sail.Reach,W)+Z(Sail.Ridge+Sail.RidgeRise*pow(Up,1.5));
                    const V Vale=Step(Bearing+S*Quarter)*FMath::Lerp(Sail.Inner,Sail.Waist,W)+Z(Sail.Vale+Sail.ValeRise*pow(Up,1.35));
                    return Square+FMath::Lerp(Ridge,Vale,U)-Z(9.*sin(PI*U)*W);
                };
                auto Loose=[](double U,double W){return .34*sin(PI*FMath::Clamp(U,0.,1.))*W;};
                const C Main=Dye(S>0?Sail.Light:Sail.Dark,.055),Trim=Dye(S>0?Sail.Dark:Sail.Light,.055);
                Sheet(Canvas,Sail.Cols,Sail.Steps,Cloth,[&](double U,double W){return FPaint(Main,Loose(U,W));});
                // One counterchanged stripe is the only print on the cloth.
                Sheet(Canvas,Sail.Cols,1,[&](double U,double W){return Cloth(U,.74+.09*W)+Z(1.7);},
                    [&](double U,double W){return FPaint(Trim,Loose(U,.74+.09*W));});
                for(int J=0;J<Sail.Tabs;J++)
                {
                    const double U0=double(J)/Sail.Tabs,U1=(J+1.)/Sail.Tabs;
                    const V L=Cloth(U0,1),R=Cloth(U1,1),Taper=(R-L)*.24;
                    const int First=Canvas.P.Num();
                    Canvas.Quad(L,R,R-Taper-Z(21),L+Taper-Z(21),FPaint(J%2?Main:Trim,.62));
                    Canvas.UV[First].X=Loose(U0,1);
                    Canvas.UV[First+1].X=Loose(U1,1);
                }
                if(Sail.Panels==Long)
                {
                    // Two boards lie in the plane of each half, along its ridge and
                    // its fold. They follow the cloth within a hand's width, so a
                    // glider settles and a shot stops where the canvas appears.
                    const V High=Cloth(0,.3),Clew=Cloth(1,1);
                    const V Face=(((Cloth(0,.85)-High)^(Clew-High))*S).GetSafeNormal();
                    auto Board=[&](V From,V To,double Half)
                    {
                        const V Side=Face^(To-From).GetSafeNormal();
                        Kit.Block(Id,(From+To)*.5+Side*Half-Face*16.,V((To-From).Size()*.5,FMath::Abs(Half),8),
                            FRotationMatrix::MakeFromXZ(To-From,Face).ToQuat());
                    };
                    Board(High,Cloth(0,.85),23.*S);
                    Board(Cloth(1,.3),Clew,-40.*S);
                }
                if(S>0)Outside(Kit.Art(Id)).Tube(Sail.Steps,6,[&](int M){return FKnot{Cloth(0,M/double(Sail.Steps))+Z(2),2.8};},Honey,Honey);
            }
        }
        for(int K=0;K<4;K++)
        {
            const double Door=Angle+K*PI*.5,Bearing=Door+Quarter;
            const FQuat Q=Swivel(Door);
            const V Out=Step(Bearing),Foot=Square+Out*318.,Spar=Square+Step(Door)*288.+Z(464);
            Kit.Block(Pole[K],Foot+Z(164),V(11,11,172),Swivel(Bearing));
            Kit.Block(Short[K],Square+Q.RotateVector(V(150,0,526)),V(125,45,9),Q*FQuat(V::RightVector,.5));

            // Each pole has a stone foot, a lamp and a shroud up to the flue.
            FReefMesh& Stave=Kit.Art(Pole[K]);
            const FBench Shaft=Outside(Stave,Foot);
            Shaft.Spun(V::ZeroVector,20,{{-9.,22.4,Tone(Slate,.7f)},{4.,21.8,Slate},{21.,20.6,Slate},{26.,18.4,Tone(Slate,1.2f)},{29.,12.,Tone(Slate,1.1f)},{29.4,8.,Slate}});
            for(int J=0;J<5;J++)
                Stave.Lathe(Foot,28+J*65,93+J*65,9.4-J*.5,8.9-J*.5,J%2?Pale:Coral,14);
            Collar(Shaft,Z(303),V::UpVector,6.6,13.,4.,Honey,18);
            Stave.Globe(Foot+Z(361),V(13),Honey,14);
            Stave.Rod(Foot+Z(357),Square+Out*20.+Z(834),2.1,Post,4);
            Stave.Rod(Foot+Z(288),Foot-Out*39.+Z(296),3.2,Post,5);
            // These hang just above the crowd, so they get the full number of sides.
            Kit.WorldWick(Pole[K],Foot-Out*36.+Z(274),15.,0xff5c39);
            Garden.Add("Creel",Foot+Step(Bearing-.9)*47.,Bearing,.95);
            Garden.Add("Hawser",Foot+Step(Bearing+1.2)*51.,Bearing,.88);

            // Guys pull the long sail's folds taut. A turned strut on its ridge
            // meets the two short sails above, which rest a corner each on it.
            FReefMesh& Rig=Kit.Art(Long[K]);
            Rig.Rod(Foot+Z(350),Square+Out*349.+Z(333),2.2,Post,4);
            for(int S:{-1,1})
                Rig.Rod(Foot+Z(303),Square+Step(Bearing+S*Quarter)*204.+Z(351),1.6,Post,4);
            Rig.Rod(Square+Out*127.+Z(464),Square+Out*127.+Z(549),2.8,Timber,8);
            Rig.Globe(Square+Out*127.+Z(553),V(6),Honey,10);
            // A quarter of the drying rail is slung from the same ridge, in the
            // warm air under the cloth and above the follow camera's usual range.
            Rig.Hoop(Square+Z(366),92,3.2,Honey,14,6,Swivel(Bearing),-.76,.76);
            for(int S:{-1,1})
                Rig.Rod(Square+Out*92.+Z(495),Square+Step(Bearing+S*.5)*92.+Z(368),1.9,Post,4);
            FReefMesh& Catch=Kit.Ribbon(Long[K]);
            for(int J=-1;J<=1;J++)
            {
                const double Turn=Bearing+J*PI/6.;
                const V Hook=Square+Step(Turn)*92.+Z(363),Side=Step(Turn+PI*.5);
                const int First=Catch.P.Num();
                Catch.Quad(Hook-Side*.9,Hook+Side*.9,Hook+Side*.9-Z(17),Hook-Side*.9-Z(17),FPaint(0x3f2741,.34));
                Catch.UV[First].X=Catch.UV[First+1].X=0;
                if(J<0)
                {
                    const FPaint Pan(0xe07a3e,.34,0,.22);
                    Outside(Catch,Hook-Z(34)).Spun(V::ZeroVector,Step(Turn),20,{{-3.,0.,Tone(Pan,.66f)},{-3.,13.,Tone(Pan,.66f)},{-1.8,15.2,Pan},{3.8,18.2,Pan},
                        {4.6,17.6,Tone(Pan,1.3f)},{-.4,14.4,Tone(Pan,.76f)},{-1.6,0.,Pan}});
                }
                else if(!J)for(int I=0;I<5;I++)
                {
                    // Chillies, full at the shoulder and hooked at the tip.
                    static constexpr double Plump[]={2.,4.5,4.,2.4,0.};
                    const FPaint Hot(I%2?0xff5a35:0xd92c35,.34,0,.14);
                    const double Way=I%2?1.:-1.;
                    Outside(Catch,Hook+Side*(5.*Way)-Z(17+I*6)).Tube(4,6,[&](int M){return FKnot{Side*(-.42*Way*M*M)-Z(4.4*M),Plump[M]};},Tone(Hot,.7f),Hot);
                }
                else
                {
                    // Smoked whole, and hung by the nose with one flank to the street.
                    const FPaint Kipper(0xffcf72,.34,0,.3);
                    GuildArt::Herring(FBench{Catch,Hook-Z(16),FRotationMatrix::MakeFromXY(V::UpVector,-Side).ToQuat()},43.,Tone(Kipper,.8f),Tone(Kipper,1.2f),true);
                }
            }

            Kit.Art(Short[K]).Rod(Square+Step(Door)*13.+Z(546),Spar,5.4,Timber,10);
            Kit.Art(Short[K]).Globe(Spar,V(9),Honey,12);
            for(int J:{0,1})
            {
                // Tails hang from all eight points and lean in one shared wind.
                const V Root=J?Spar-Z(6):Square+Out*349.+Z(330),Side=Step((J?Door:Bearing)+PI*.5);
                Sheet(Kit.Ribbon(J?Short[K]:Long[K]),1,10,[&](double U,double W)
                {
                    return Root+V(15,13,0)*(W*W)+Side*((U-.5)*(18.-8.*W)+4.*sin(W*5.))-Z(80.*W);
                },[&](double,double W)
                {
                    return FPaint(Dye(J?0xff6a4f:0xffc14d,.07),1.5*W*W);
                });
            }
        }

        // The counter keeps its edge clear. Goods stay low and near the stove, and
        // each quarter takes its own with it when it breaks. The inner box covers
        // them, so shots stop where they appear to and no camera sinks into fruit.
        for(int K=0;K<8;K++)
        {
            static constexpr uint32 Noren[]={0xee4b3a,0xffe9c4,0x127f86,0xffc24a};
            const int Id=Stall[K/2],End=K+K%2;
            FReefMesh& Wood=Kit.Art(Id);
            FReefMesh& Cloth=Kit.Ribbon(Id);
            const FQuat Q=Swivel(Angle+K*Quarter);
            auto On=[&](double X,double Y,double H){return Square+Q.RotateVector(V(X,Y,H));};
            auto Ring=[&](double H0,double R0,double H1,double R1,FPaint Paint)
            {
                Wood.Quad(Corner(K,R0,H0),Corner(K+1,R0,H0),Corner(K+1,R1,H1),Corner(K,R1,H1),Paint);
            };
            Kit.Block(Id,On(112,0,45),V(14,52,53),Q);
            Kit.Block(Id,On(91,0,60),V(21,37,68),Q);
            Ring(-8,117,14,117,Shade);Ring(14,117,14,125,Shade);Ring(14,125,86,126,Timber);
            Ring(86,126,86,134,Rail);Ring(97,133.4,97,64,Bamboo);
            // The edge that everybody leans on is rolled over, from the foot of it (0) to the top.
            Outside(Wood).Sheet(1,3,[&](double U,double T)
            {
                const double Roll=(UE_DOUBLE_PI*T-UE_DOUBLE_HALF_PI)*.97,R=132.6+5.2*cos(Roll),H=91.5+5.5*sin(Roll);
                return FMath::Lerp(Corner(K,R,H),Corner(K+1,R,H),U);
            },[&](double,double T){return Tone(Cane,float(.72+.42*T));});
            // Boards close the cut end. Each is a reach, a low and a high edge.
            for(const V& Cheek:{V(117,-8,14),V(125,14,86),V(134,86,97)})
                Wood.Quad(Corner(End,64,Cheek.Y),Corner(End,Cheek.X,Cheek.Y),
                    Corner(End,Cheek.X,Cheek.Z),Corner(End,64,Cheek.Z),Timber);
            const FBench Counter{Wood,Square,Q},Front{Cloth,Square,Q};
            for(int S:{-1,1})
            {
                // Half a noren. It hangs flat behind its crest and curls forward down either
                // side. Up is measured from the ground, and the rail shades the top of it.
                const FPaint Main(Dye(Noren[K%4],.03));
                auto Fold=[&](double Y,double Up)
                {
                    const double Drop=(88.-Up)/41.,Side=(Y-S*25.)/22.;
                    return V(123.5+2.*Drop+1.2*sin(PI*Drop)+2.4*Drop*FMath::Abs(Side*Side*Side),Y,Up);
                };
                Front.Sheet(5,3,[&](double U,double T){return Fold(S*25.+44.*(U-.5),47.+41.*T);},[&](double,double T)
                {
                    FPaint Weave=Tone(Main,float(1.08-.34*T));
                    Weave.Rough=float(.4*(1.-T));
                    return Weave;
                });
                // A maple leaf for a crest, cut in one piece. It lies on the cloth behind it and
                // sways exactly as that does.
                const int First=Cloth.P.Num();
                const FPaint Crest(Dye(Noren[(K+1)%4],.03));
                const V Heart(0,S*25.,64.),Proud(.9,0,0);
                auto Cut=[&](int M)
                {
                    // Five lobes, each with a point between two shoulders and a notch after it.
                    static constexpr double Bend[]={-.25,0.,.25,.45},Reach[]={.6,1.,.6,0.};
                    const int Lobe=M%20/4-2,Part=M%4;
                    const double A=PI*.5+.9*Lobe+Bend[Part],R=Part==3?4.6:(13.-1.1*Lobe*Lobe)*Reach[Part];
                    return Heart+V(0,R*cos(A),R*sin(A));
                };
                Front.Sheet(20,1,[&](double U,double T)
                {
                    const int M=FMath::Min(19,int(20.*U));
                    const V Spot=FMath::Lerp(FMath::Lerp(Cut(M),Cut(M+1),20.*U-M),Heart,T);
                    return Fold(Spot.Y,Spot.Z)+Proud;
                },[&](double,double T){return Tone(Crest,float(1.-.22*T));});
                Front.Quad(Fold(S*25.-.8,53.)+Proud,Fold(S*25.+.8,53.)+Proud,Fold(S*25.+.8,61.6)+Proud,Fold(S*25.-.8,61.6)+Proud,Crest);
                for(int I=First;I<Cloth.P.Num();I++)
                    Cloth.UV[I].X=.4*(Square.Z+88.-Cloth.P[I].Z)/41.;
            }
            if(K==0)
            {
                // Catch of the day, on crushed ice that is heaped a little and slumps at the edges.
                const FPaint Ice(0xbfeef0,.24,.05,.12);
                Counter.Sheet(8,6,[&](double U,double T)
                {
                    const double Y=2.*U-1.,X=1.-2.*T,Bed=(1.-FMath::Pow(Y,6.))*(1.-FMath::Pow(X,6.));
                    return V(97.+24.*X,34.*Y,97.+Bed*(8.2+1.3*sin(9.*U+2.)*sin(11.*T)));
                },[&](double U,double T){return Tone(Ice,float(1.1-.35*FMath::Max(FMath::Pow(2.*U-1.,4.),FMath::Pow(2.*T-1.,4.))));});
                for(int J=-1;J<=1;J++)
                {
                    const FPaint Scale(J?0x3aa7b8:0xff7059,.3,.25);
                    GuildArt::Herring(FBench{Wood,On(117.,J*22.,110.),Q*Swivel(.07*J)*FQuat(V::RightVector,-.12)},43.,Scale,Blend(Scale,Pale,.7f));
                }
            }
            if(K==1)for(int J=-1;J<=1;J++)
            {
                // Spice, heaped high in dark bowls.
                static constexpr uint32 Heap[]={0xf2552c,0xffb52d,0x3f9e5b};
                const FBench Pile=Outside(Wood,On(98,J*29,97));
                const FPaint Spice(Heap[J+1],.95);
                GuildArt::Bowl(Pile,V::ZeroVector,14.5,12.,Post,Tone(Post,.7f),.84,16);
                Pile.Spun(V::ZeroVector,16,{{10.6,13.,Tone(Spice,.6f)},{14.6,11.,Spice},{21.,5.8,Spice},{26.6,1.9,Spice},{28.6,0.,Tone(Spice,1.2f)}});
            }
            if(K==2)for(int J=0;J<5;J++)
            {
                // Persimmons, four and one, resting on each other.
                const V Ripe(J==4?98.:J%2?86.:110.,J==4?0.:J<2?-12.5:12.5,J==4?125.3:108.),Stalk(.3*cos(1.3*J),.3*sin(1.3*J),.95);
                GuildArt::Fruit(Counter,Ripe,Stalk.GetSafeNormal(),12.2,FPaint(J%2?0xffa62b:0xff7b2e,.55),14,true);
            }
            if(K==3)for(int J=-1;J<=1;J++)
            {
                // Potter's jars, each under a different glaze.
                static constexpr uint32 Glaze[]={0x2f58a6,0x25a089,0xd9583f};
                const V Jar=On(98,J*29,97);
                const FPaint Dip(Glaze[J+1],.28,.1);
                const double Tall=J?1.:1.12;
                const FPaint Dark=Tone(Dip,.6f),Biscuit=Tone(Pale,.86f);
                Outside(Wood,Jar).Spun(V::ZeroVector,18,{{0.,7.,Dark},{2.*Tall,8.2,Dark},{9.*Tall,12.2,Dip},{15.*Tall,13.2,Dip},{20.5*Tall,11.6,Dip},{25.*Tall,7.4,Dip},
                    {28.*Tall,5.2,Dip},{28.*Tall,5.2,Biscuit},{31.*Tall,5.4,Pale},{34.4*Tall,7.8,Pale},{35.2*Tall,7.4,Pale},{33.*Tall,4.6,Dark},{31.*Tall,0.,Dark}});
            }
            if(K==4)for(int J=0;J<4;J++)
            {
                // Little steamers for the street, two high.
                const V Tray=On(102,J<2?-20.:20.,103.+J%2*12.5);
                const FPaint& Slat=J%2?Cane:Bamboo;
                const FPaint Seam=Tone(Slat,.6f);
                Outside(Wood,Tray).Spun(V::ZeroVector,22,{{-6.2,17.6,Seam},{-5.,18.4,Slat},{-2.8,18.4,Slat},{-2.2,17.4,Seam},{2.2,17.4,Seam},{2.8,18.4,Slat},
                    {5.2,18.4,Slat},{6.2,17.4,Tone(Slat,1.2f)},{5.6,15.6,Slat},{4.4,0.,Seam}});
                if(J%2==0)continue;
                // The bun on top is pleated, and twisted shut with a dab of red.
                const FPaint Dough(0xfff3dc,.8,0,.2);
                Outside(Wood,Tray).Spun(Z(5.4),V::UpVector,16,{{0.,11.6,Tone(Dough,.8f)},{3.4,12.2,Dough},{7.,9.4,Dough},{9.,5.4,Dough},
                    {9.6,2.8,Tone(Dough,.9f)},{11.4,1.9,Dough},{12.,0.,Coral}},.08,.13,.86f);
            }
            if(K==5)for(int J=0;J<5;J++)
            {
                // Bolts of dyed cloth, three below and two above.
                static constexpr uint32 Cloths[]={0xee4b3a,0xffc24a,0x127f86,0xffe9c4,0x6f4fa3};
                static constexpr double Laps[]={.8,0.,-.8,.5,-.4};
                const double Y=(J<3?J-1.:J-3.5)*20.,H=J<3?107.:123.5;
                GuildArt::Bolt(Counter,V(76.,Y,H),V::ForwardVector,43.,9.6,FPaint(Cloths[J]),PI+Laps[J],16);
            }
            if(K==6)for(int J=-1;J<=1;J++)
            {
                // Two striped melons and a ribbed one, each with a curl of its vine.
                constexpr double Size=12.6;
                const FPaint Rind(J?0x3f8f4e:0xf0c33c,.5),Vine(0x5f7f3a,.8);
                const V Melon(98.+J*J*4.,J*26.,109.8),Nose=V(.92,.16*J,.3).GetSafeNormal(),Tip=Melon+Nose*(1.3*Size);
                Counter.Spun(Melon,Nose,18,{{-1.14*Size,0.,Rind},{-1.135*Size,.326*Size,Rind},{-.85*Size,.707*Size,Rind},{-.31*Size,.966*Size,Rind},
                    {.31*Size,.966*Size,Rind},{.85*Size,.707*Size,Rind},{1.135*Size,.326*Size,Rind},{1.06*Size,0.,Tone(Rind,.6f)}},J?.025:.08,0.,J?.42f:.74f);
                const V Curl[]={Melon+Nose*(1.02*Size),Tip+Z(1.5),Tip+V(1.,3.,4.5),Tip+V(0,6.,5.)};
                Counter.Tube(3,5,[&](int M){return FKnot{Curl[M],M<3?1.3-.25*M:0.};},Vine,Vine);
            }
            if(K==7)for(int J=-1;J<=1;J++)
            {
                // Blown glass floats, still in their harbour rope. Two lengths cross under a knot,
                // and the seal where each float left the pipe shows between them.
                const V Float(98.,J*26.,109.7);
                const FPaint Blown(J?0x4fd3c6:0x6fa8f0,.16,.12,.5),Deep=Tone(Blown,.5f);
                Counter.Spun(Float,V(.8,.25*J,.55).GetSafeNormal(),18,{{-12.5,0.,Deep},{-10.8,6.25,Tone(Blown,.8f)},{-6.25,10.8,Blown},{0.,12.5,Blown},
                    {6.25,10.8,Blown},{10.8,6.25,Tone(Blown,1.15f)},{12.2,2.7,Blown},{12.2,2.7,Deep},{13.3,2.3,Deep},{13.7,0.,Deep}});
                for(double Way:{.8,2.37})Counter.Hoop(Float,Step(Way+.3*J),12.8,1.2,Cane,20,3);
                Counter.Globe(Float+Z(13.),V(2.4,2.4,1.9),Cane,6);
            }
        }

        // The nest. Two woven tiers rest on struts set between the cords.
        FReefMesh& Nest=Kit.Art(Basket);
        for(int K=0;K<2;K++)
            Kit.Block(Basket,Square+Z(921),V(95,55,64),Swivel(Angle+K*PI*.5));
        for(int K=0;K<8;K++)
        {
            const V Out=Step(Angle+(K+.5)*Quarter);
            Nest.Rod(Square+Out*14.+Z(792),Square+Out*88.+Z(857),4.4,Cane,8);
        }
        Nest.Drum(Square+Z(860),101,8,Cane,44);
        const FBench Weave=Outside(Nest,Square);
        for(int Tier=0;Tier<2;Tier++)
        {
            const double Low=864+Tier*61;
            Nest.Lathe(Square,Low,Low+58,102,102,Bamboo,44);
            // Split cane binds each edge, round on the outside and flat on top.
            for(double H:{Low,Low+48.})Weave.Spun(Z(H),44,{{-.6,101.,Tone(Cane,.6f)},{0.,106.,Tone(Cane,.7f)},{2.4,107.8,Cane},{7.6,107.8,Cane},{10.,106.,Tone(Cane,1.3f)},
                {10.,106.,Bamboo},{10.,97.,Bamboo}});
            for(int J=0;J<14;J++)
            {
                const double Bearing=Angle+(J+.5*Tier)*Tau/14.;
                Nest.Box(Square+Step(Bearing)*103.+Z(Low+29),V(1.8,5,19),Cane,Swivel(Bearing));
            }
        }
        Nest.Lathe(Square,952,983,97,97,Cane,44);
        Nest.Lathe(Square,953,953,97,0,FPaint(0xfff0cf,.9,0,.2),44);
        for(int K=0;K<6;K++)
        {
            const V Bun=Square+(K?Step(Angle+K*Tau*.2)*60.:V(0))+Z(K?969:977);
            const FPaint Dough(0xfff1d6,.8,0,.62);
            // Pinched shut at the top, with a dab of red on the twist.
            Nest.Globe(Bun,V(31,31,25),Dough,22);
            Outside(Nest,Bun).Spun(V::ZeroVector,14,{{22.4,13.,Dough},{24.,10.,Tone(Dough,.86f)},{26.4,7.6,Dough},{29.4,5.4,Dough},{31.4,0.,Dough}});
            Nest.Globe(Bun+Z(31),V(4,4,3),Coral,10);
        }
        // The lid is thrown back like a clam, away from the low sun, so light
        // falls into the basket and onto the warm bamboo behind the buns.
        const double Hinge=Angle-PI*.75,Open=1.76;
        const FQuat Lean=Swivel(Hinge)*FQuat(V::RightVector,Open);
        const V Dome=Square+Step(Hinge)*(104.-104.*cos(Open))+Z(985.+104.*sin(Open)),Face=Lean.GetAxisZ();
        FReefMesh& Hood=Kit.Art(Lid);
        Kit.Block(Lid,Dome+Face*8.,V(88,88,9),Lean);
        // Woven in one shallow dome, bound at the rim and again round the crown. The
        // lining is what the town sees of it, thrown back as it is.
        const FBench Weaver{Hood,Dome,Lean};
        const FPaint Lining=Tone(Bamboo,.7f),Bound=Tone(Cane,.72f);
        Weaver.Spun(V::ZeroVector,44,{{15.,0.,Lining},{13.,40.,Lining},{7.,82.,Lining},{-.4,101.,Tone(Lining,.84f)},{-4.,104.,Bound},{-4.6,106.6,Bound},
            {-2.4,108.6,Cane},{5.,108.6,Cane},{7.4,106.6,Cane},{8.2,103.,Tone(Cane,1.2f)},{8.2,103.,Bamboo},{12.6,90.,Bamboo},{16.6,75.4,Bamboo},{16.6,75.4,Cane},
            {19.6,74.,Cane},{21.4,68.4,Tone(Cane,1.2f)},{21.4,68.4,Bamboo},{24.6,45.,Bamboo},{26.4,20.,Bamboo},{27.,0.,Bamboo}});
        Weaver.Spun(Z(25.4),18,{{0.,10.6,Bound},{2.6,13.2,Cane},{9.6,13.8,Cane},{12.8,11.6,Cane},{14.,0.,Tone(Cane,1.2f)}});
        for(int S:{-1,1})
        {
            const V Edge=Step(Hinge+PI*.5)*(S*46.);
            Hood.Rod(Square+Step(Hinge)*99.+Edge+Z(866),Dome+Face*28.+Edge+Z(8),3.6,Cane,8);
        }
        // Paper steam climbs in slow curls and never hides the horizon.
        const V Along=Step(Hinge+PI*.5),Depth=Step(Hinge);
        for(int J=-1;J<=1;J++)
            Sheet(Kit.Ribbon(Basket),1,20,[&](double U,double W)
            {
                const double Curl=5.4*W+J*1.9,Wide=(U-.5)*(24.-17.*W);
                return Square+Along*(J*37.+(9.+27.*W)*sin(Curl)+Wide*cos(Curl*.6))+
                    Depth*(Wide*sin(Curl*.6)-14.)+Z(992.+(J?178.:246.)*W);
            },[&](double,double W)
            {
                return FPaint(FMath::Lerp(Dye(0xffe2b0,.14),Dye(0xfff8ea,.1),float(W)),2.1*W*W);
            });
    }
    if(District==4)
    {
        // A sun built from retired dune boards stands over a stone bar. It is
        // broadside to players coming from the middle of the island, with the
        // real sunset just off its shoulder, and the sailcloth between its
        // rays flickers in the breeze.
        constexpr double Dusk=-.680678,Facing=Dusk+.42;
        const V Court=Island.At(Square.X,Square.Y),Hub=Court+Z(660);
        FNightBuild Kit(Island,Court,Facing);
        const FQuat Upright=Kit.Turn(FQuat(V::RightVector,PI*.5));
        const FPaint Teak(0xa8674a,.68),Cream(0xfff0cf,.36,.03,.22),Terracotta(0xc66c48,.86);
        const FPaint Sandstone(0xecd2a4,.9),Lagoon(0x1fa79c,.34,.06,.12);
        // A point on the sun's face, R from its hub at angle A, Q to one side.
        auto Ray=[](double A,double R,double Q,double Out)
        {
            return V(Out,cos(A)*R-sin(A)*Q,660.+sin(A)*R+cos(A)*Q);
        };
        // The breeze material reads the first texture coordinate as reach.
        auto Cloth=[](FReefMesh& Sail,V P0,V P1,V P2,V P3,FPaint Paint,double Front,double Rear)
        {
            const int First=Sail.P.Num();
            Sail.Quad(P0,P1,P2,P3,Paint);
            for(int M=0;M<4;++M)Sail.UV[First+M].X=M==1 || M==2?Rear:Front;
        };

        // The same sun is inlaid across the plaza in cool tile, flush with the
        // paving, so the town reads against its dunes from the air.
        auto& Paved=Kit.Art(Kit.Paving());
        auto Inlay=[&](double H,double Outer,double Inner,FPaint Paint)
        {
            Paved.Lathe(Court+Z(H),0,0,Outer,Inner,Paint,48);
        };
        auto Ground=[&](double A,double R,double Q)
        {
            return Court+Step(A)*R+Step(A+PI*.5)*Q+Z(.8);
        };
        Inlay(.4,338,80,FPaint(0x3aa39b,.46,.04));
        Inlay(.8,352,336,Sandstone);
        Inlay(.8,150,140,Terracotta);
        for(int J=0;J<16;++J)
        {
            const double A=Dusk+J*Tau/16.;
            if(J%2==0)
            {
                // Two tones give each straight ray a folded spine.
                for(int S:{-1,1})
                    Paved.Quad(Ground(A,156,0),Ground(A,162,S*19.),Ground(A,240,S*11.),Ground(A,328,0),
                               FPaint(S>0?0xe29a3e:0xf4bd58,.6));
                continue;
            }
            auto Wave=[&](double T,double Q)
            {
                return Ground(A,158.+138.*T,14.*sin(Tau*1.1*T)+Q*(13.-11.5*T));
            };
            const FPaint Glass0(0xc4ecdd,.5);
            Outside(Paved).Band(14,[&](double T){return Wave(T,-1);},[&](double T){return Wave(T,1);},Glass0,Glass0);
        }

        // The bar is one block of sandstone and the only permanent piece here.
        // It is the plinth of the landmark, and still gives low cover in the
        // open plaza after the sun has come down.
        const FBench Mason=Outside(Carpentry,Court);
        const FPaint Marble(0xf6e6c8,.7),Beneath=Tone(Marble,.6f),Gilt=Tone(Honey,.8f);
        Carpentry.Lathe(Court,0,99,70,82,Sandstone,40);
        Mason.Spun(V::ZeroVector,40,{{-2.,86.,Tone(Slate,.7f)},{5.,85.,Slate},{8.4,83.4,Slate},{10.4,79.,Tone(Slate,1.2f)},{10.6,69.,Slate}});
        // Two belts of glaze, each with an eased edge.
        Mason.Spun(V::ZeroVector,40,{{17.,71.,Tone(Teal,.6f)},{18.,73.2,Teal},{19.6,74.2,Teal},{36.6,76.2,Teal},{38.,75.6,Tone(Teal,1.3f)},{39.,73.6,Teal}});
        Mason.Spun(V::ZeroVector,40,{{44.,74.4,Tone(Coral,.6f)},{45.,76.6,Coral},{46.2,77.3,Coral},{50.,77.8,Coral},{51.2,77.2,Tone(Coral,1.2f)},{52.,75.4,Coral}});
        // The counter is rolled over at the edge and let into a band of brass.
        Mason.Spun(V::ZeroVector,56,{{99.4,80.,Beneath},{98.8,97.,Beneath},{99.6,99.6,Marble},{100.6,100.6,Gilt},{101.8,101.6,Honey},{106.2,101.6,Honey},
            {107.4,100.6,Gilt},{108.4,99.6,Marble},{109.2,97.4,Marble},{109.4,93.,Marble},{109.4,0.,Marble}});
        // Four crossed slabs make an octagon within 4 cm of the counter's edge.
        for(int J=0;J<4;++J)Island.Block(Court+Z(53),V(96,40,57),Swivel(Angle+J*PI*.25));
        for(int J=0;J<3;++J)
        {
            const double A=Angle+Tau*J/3.+.5;
            const V Coconut=Court+Step(A)*77.+Z(117),Pick=Coconut+Step(A+2.1)*4.5;
            const FPaint Husk(0x74452f,.85),Shade(Lacquer[J*2],.7);
            Carpentry.Globe(Coconut,V(9.5,9.5,9),Husk,16);
            Outside(Carpentry,Coconut).Spun(V::ZeroVector,14,{{5.,7.6,Tone(Husk,.8f)},{6.6,7.2,Cream},{9.,6.5,Cream},{9.4,5.6,Cream},{7.8,4.4,Tone(Cream,.7f)},{7.4,0.,Tone(Cream,.85f)}});
            Carpentry.Rod(Coconut+Z(8),Coconut+Step(A)*7.+Z(24),.9,Coral,6);
            Carpentry.Rod(Pick+Z(8),Pick+Z(25),.5,Teak,4);
            Outside(Carpentry,Pick).Spun(V::ZeroVector,14,{{18.8,11.,Tone(Shade,.76f)},{22.,6.6,Shade},{24.8,2.2,Shade},{26.4,0.,Tone(Shade,1.2f)}});
        }

        // The mast stands through the bar and holds the glass. The crown hangs
        // on it in thirds, so the sun can be shot apart a third at a time or
        // felled whole at the mast. Its lowest tips clear the paving by 340 cm.
        const int Core=Kit.Panel(ENightPart::Timber,480);
        auto& Spar=Kit.Art(Core);
        Spar.Lathe(Court,108,566,18,12,Teak,20);
        for(double H:{128.,318.,452.})Collar(Outside(Spar,Court),Z(H),V::UpVector,18.9-.0131*H,20.7-.013*H,5.,Honey,20);
        Kit.Block(Core,V(0,0,281),V(13,13,285));
        // The corners of the lens slab fall behind rays, and its sides meet them.
        Kit.Block(Core,V(0,0,660),V(20,97,97));
        Kit.Rod(Core,V(0,-52,292),V(0,52,292),3.4,Teak,10);
        const FPaint Amber(0xffa526,.15,.1,1.25),Flare(0xffd264,.15,.1,1.9),Foam(0xfff2d0,.3,.05,1.1);
        for(int S:{-1,1})
        {
            Kit.Rod(Core,V(0,46*S,270),V(0,46*S,292),1.4,Post,5);
            Kit.WorldWick(Core,Kit.At(V(0,46*S,250)),19,0xff7a35);
            Kit.Rod(Core,V(-12,0,424),Ray(-PI*.5+S*PI/6.,206,0,-12),5,Teak,10);
            // A blown glass lens carries one breaking wave, on both faces. It is a single
            // swell of glass in a brass rim, and burns up evenly towards the middle.
            const FBench Lens{Spar,Hub,Kit.Turn(FQuat(V::RightVector,S*PI*.5))};
            const FPaint Ember=Tone(Amber,.7f),Brass=Tone(Honey,.7f);
            Lens.Spun(V::ZeroVector,56,{{0.,109.,Brass},{8.,108.6,Honey},{12.,106.,Honey},{14.6,101.,Honey},{15.6,94.,Honey},{15.,88.6,Honey},{13.4,86.6,Brass},
                {13.4,86.6,Ember},{18.6,76.,Amber},{24.1,62.,Amber},{29.,46.,Amber},{32.8,28.,Blend(Amber,Flare,.5f)},{34.6,12.,Flare},{35.,0.,Flare}});
            auto Swirl=[&](double T,double Q)
            {
                const double R=76.-66.*T+Q*(6.5-4.*T);
                return Kit.At(Ray(S*(Tau*2.1*T+.6),R,0,S*(17.5+21.*(1.-FMath::Square(R/86.)))));
            };
            Outside(Spar).Band(52,[&](double T){return Swirl(T,1);},[&](double T){return Swirl(T,-1);},Foam,Foam);
        }

        // Tail block, stripe and nose. Thickness closes to a rail each side.
        constexpr double Along[]={0,.1,.34,.62,.84,1},Breadth[]={15,24,30,27,17,2},Foil[]={4,6,6.5,6,4.5,1.5};
        constexpr double Reach[]={104,206,256,308},Hem[]={5,24,15,2},Flicker[]={0,0,.35,1};
        for(int G=0;G<3;++G)
        {
            // Four rays and their arc of the brass halo. Each ray is solid
            // along its board, and shots pass through the gaps between.
            const int Rays=Kit.Panel(ENightPart::Timber);
            Kit.RestOn(Rays,Core);
            auto& Boards=Kit.Art(Rays);
            auto& Sail=Kit.Ribbon(Rays);
            const double Start=Tau/12.+G*Tau/3.;
            Boards.Hoop(Kit.At(V(-10,0,660)),206,4.5,Honey,26,6,Upright,Start+Tau*.25,Start+Tau*.25+Tau/3.);
            for(int J=0;J<4;++J)
            {
                const double Gap=Start+J*Tau/12.,A=Gap+Tau/24.;
                const FQuat Lean(V::ForwardVector,A-PI*.5);
                const FPaint Resin(J%2?0xffae2b:0xff6f3a,.28,.05,.3),Sunlit(0xffe2a0,.6,0,.42);
                // Shaped by hand: one fair outline from tail to nose, full down the middle
                // and rolled at the rails. Only the resin changes from block to stripe.
                static constexpr double Dip[]={0,.1,.62,.84,1};
                static constexpr int Rows[]={1,5,2,4};
                for(int K=0;K<4;++K)for(double Out:{-1.,1.})
                {
                    const FPaint& Coat=K==0?Cream:K==2?Lagoon:Resin;
                    Within(Kit,Rays).Sheet(4,Rows[K],[&](double U,double T)
                    {
                        const double Far=FMath::Lerp(Dip[K],Dip[K+1],T),Q=Out*(1.-2.*U);
                        return Ray(A,98.+230.*Far,Q*GuildArt::Fair(Along,Breadth,Far),Out*GuildArt::Fair(Along,Foil,Far)*FMath::Pow(FMath::Max(0.,1.-Q*Q),.7));
                    },[&](double,double){return Coat;});
                }
                Kit.Box(Rays,Ray(A,212,0,0),V(7.2,1.2,104),Teak,Lean);
                Kit.Block(Rays,Ray(A,204,0,0),V(6,25,106),Lean);
                // The mast climbs through the lowest gap, which has no sail.
                if(G==2 && J==0)continue;
                auto Tack=[&](double R,double Q){return Kit.At(Ray(Gap,R,Q*GuildArt::Fair(Reach,Hem,R),0));};
                auto Give=[&](double R){return FMath::Max(0.,GuildArt::Fair(Reach,Flicker,R));};
                for(int K=0;K<9;++K)
                {
                    const double R0=FMath::Lerp(Reach[0],Reach[3],K/9.),R1=FMath::Lerp(Reach[0],Reach[3],(K+1)/9.);
                    Cloth(Sail,Tack(R0,-1),Tack(R1,-1),Tack(R1,1),Tack(R0,1),Sunlit,Give(R0),Give(R1));
                }
            }
        }

        // Three parasols ring the plaza. Each shares a group with its potted
        // agave, and the lounger beside it is a group of its own.
        for(int J=0;J<3;++J)
        {
            const double T=Angle+Tau*(J+.5)/3.;
            FNightBuild Nook(Island,Court+Step(T)*337.,T);
            const V Pole=Nook.Origin,Pot=Nook.At(V(42,34,0));
            const FPaint Stripe(Lacquer[J+1],.7,0,.13),Linen(0xffedc8,.76,0,.12);
            const int Shade=Nook.Panel(ENightPart::Timber);
            auto& Parasol=Nook.Art(Shade);
            auto& Fringe=Nook.Ribbon(Shade);
            const FBench Rack=Outside(Parasol,Pole);
            Rack.Turned(V::ZeroVector,0,326,8.6,8.2,Teak,16);
            Rack.Spun(V::ZeroVector,22,{{-1.,28.4,Tone(Slate,.7f)},{4.,27.6,Slate},{9.4,26.,Slate},{12.4,22.,Tone(Slate,1.2f)},{13.,8.,Slate}});
            Collar(Rack,Z(232),V::UpVector,8.,12.,4.5,Honey,18);
            // Each gore is one skin from the rim to the crown, a little slack between its ribs.
            const double Slack=1.6*(1.-cos(Tau/24.));
            for(int K=0;K<12;++K)
            {
                const double Start=Tau*K/12.;
                const FPaint& Canvas=K%2?Linen:Stripe;
                auto Gore=[&](double U,double W)
                {
                    const double Rim=1.-W;
                    return Step(Start+U*Tau/12.)*(181.*Rim*(1.-Slack*sin(PI*U)))+Z(316.-47.*Rim*Rim);
                };
                Rack.Sheet(2,5,Gore,[&](double,double W){return Tone(Canvas,float(.84+.22*W));});
                // A loose scalloped hem moves with the wind. It is sewn down along the top.
                const int First=Fringe.P.Num();
                Outside(Fringe,Pole).Band(10,[&](double U){return Gore(U,-.016)-Z(9.+13.*FMath::Pow(FMath::Abs(sin(Tau*U)),.6));},
                    [&](double U){return Gore(U,0.);},Tone(Canvas,.84f),Canvas);
                for(int M=First;M<Fringe.P.Num();++M)Fringe.UV[M].X=M-First>10?0.:.3;
                if(K%2)Parasol.Rod(Pole+Z(232),Pole+Step(Start)*112.+Z(294),1.9,Teak,6);
            }
            Rack.Spun(V::ZeroVector,24,{{314.,56.,Tone(Stripe,.7f)},{317.,54.,Stripe},{322.,37.,Stripe},{328.,20.,Stripe},{333.,10.,Stripe},{338.,6.,Tone(Stripe,1.2f)}});
            Parasol.Globe(Pole+Z(341),V(10,10,14),Honey,16);
            // Two steps of slab follow the canvas, so a landing looks right.
            Nook.Block(Shade,V(0,0,147),V(11,11,169));
            for(int K:{0,1})Nook.Block(Shade,V(0,0,277),V(134,134,12),Swivel(K*PI*.25));
            Nook.Block(Shade,V(0,0,298),V(80,80,13));

            const FPaint Soil(0x6b4a35,.95);
            Outside(Parasol,Pot).Spun(V::ZeroVector,22,{{-2.,13.4,Tone(Lagoon,.6f)},{2.,14.8,Lagoon},{16.,18.2,Lagoon},{31.,20.4,Lagoon},{31.,22.,Tone(Terracotta,.7f)},
                {32.4,23.4,Terracotta},{36.6,23.4,Terracotta},{38.4,21.8,Tone(Terracotta,1.2f)},{37.8,18.6,Terracotta},{35.,17.4,Tone(Soil,.7f)},{35.6,0.,Soil}});
            for(int K=0;K<11;++K)
            {
                // Folded leaves stand up at the heart and lie low outside.
                const double A=K*2.4+J,Bow=1.2-.08*K,Size=47.-1.3*K;
                auto Leaf=[&](double U,double Q)
                {
                    const double Wide=3.4+7.2*U-10.2*U*U;
                    return Pot+Step(A)*(3.+Size*U*cos(Bow))+Step(A+PI*.5)*(Q*Wide)+
                           Z(35.+Size*(U*sin(Bow)-.16*U*U)+.45*Wide*FMath::Abs(Q));
                };
                // The fold is the one hard line. Each blade beside it bends without a break.
                for(double Q:{-1.,1.})
                {
                    const FPaint Flesh(Q>0?0x7fb59b:0x5c947f,.7);
                    auto Fold=[&](double U){return Leaf(U,0);};
                    auto Rim=[&](double U){return Leaf(U,Q);};
                    if(Q>0)Outside(Parasol).Band(6,Fold,Rim,Tone(Flesh,.74f),Flesh);
                    else Outside(Parasol).Band(6,Rim,Fold,Flesh,Tone(Flesh,.74f));
                }
            }
            Nook.Block(Shade,V(42,34,16),V(17,17,20));

            // The lounger faces the sun across the plaza. Players step straight
            // over the seat, and its cover follows the cushions.
            const int Bed=Nook.Panel(ENightPart::Prop);
            for(int S:{-1,1})
            {
                Nook.Box(Bed,V(0,-62+S*28,24),V(92,3,4),Teak);
                for(int End:{-1,1})Nook.Box(Bed,V(End*72,-62+S*28,10),V(4,3,10),Teak);
            }
            Nook.Box(Bed,V(-28,-62,31),V(64,27,5),Linen);
            Nook.Box(Bed,V(61,-62,44),V(28,27,5),Linen,FQuat(V::RightVector,-.42));
            Nook.Box(Bed,V(-58,-62,36.4),V(14,27.6,1.2),Stripe);
            Within(Nook,Bed).Spun(V(79,-87,58),V::RightVector,16,{{0.,0.,Tone(Coral,.7f)},{.8,4.2,Tone(Coral,.8f)},{3.6,6.5,Coral},{46.4,6.5,Coral},
                {49.2,4.2,Tone(Coral,.8f)},{50.,0.,Tone(Coral,.7f)}});
            Nook.Block(Bed,V(0,-62,16),V(93,31,20));
            Nook.Block(Bed,V(65,-62,47),V(25,31,12));

            // Towels lie flat. A road passes beside the first parasol, so it
            // goes without.
            if(J==0)continue;
            for(int K=-2;K<=2;++K)
            {
                const double X=K*35.;
                Paved.Quad(Nook.At(V(X-17.5,62,1.2)),Nook.At(V(X+17.5,62,1.2)),
                           Nook.At(V(X+17.5,136,1.2)),Nook.At(V(X-17.5,136,1.2)),K%2?Linen:Stripe);
            }
        }
    }

    if(District==5)
    {
        // The Sailmaker's Mill: violet stone, a chalk-white sail loft and a retired
        // skiff for a cap, cool and pale against the gold hills. Local +X faces the
        // wind. The front door climbs straight to the loft, the other two share the
        // store below it, and each looks down one of the town's three open lanes.
        const double A=-.63;
        const FQuat Wind=Swivel(A);
        const V Tower=Square+Step(A)*18.,Motor=Tower+Step(A)*244.+Z(787.);
        FNightBuild B(Island,Tower,A);
        using Kind=ENightPart;
        constexpr double Deck=264.,Eaves=524.,Crown=634.;
        const FPaint Lime(0xf1e6d6,.86),Pine(0xc99470,.78),Oak(0x80483f,.72),Duck(0xf3f1e2,.74);
        // Outer wall line, two points to a corner. The front face stops 16 cm short
        // of the sails. Three corners are cut back to a post, which keeps every lane
        // round the mill three metres wide; the fourth holds the front door.
        const V Plan[]={V(190,162,0),V(130,222,0),V(-178,222,0),V(-238,162,0),
                        V(-238,-162,0),V(-178,-222,0),V(130,-222,0),V(190,-162,0)};
        // The same eight points on an octagon measured to its flats. Cant pushes the
        // diagonal faces out, from 1 for a regular octagon to 1.41 for a square.
        auto Corner=[](int K,double Cant)
        {
            const double Y=sqrt(2.)*Cant-1.;
            return Swivel((K/2)*Tau/4.).RotateVector(K%2?V(Y,1,0):V(1,Y,0));
        };
        auto Raise=[&](Kind Type,V Center,V Half,FPaint Paint)
        {
            const int Id=B.Panel(Type);
            B.Solid(Id,Center,Half,Paint);
            return Id;
        };
        auto Canted=[&](int Id,int K,double Mid,double Tall,double Thick,FPaint Paint)
        {
            const double Yaw=(K+.5)*Tau/4.;
            B.Solid(Id,(Plan[2*K]+Plan[2*K+1])*.5-Step(Yaw)*Thick+Z(Mid),V(Thick,42.4,Tall),Paint,Swivel(Yaw));
        };

        // Both storeys share one plan, so each wall of the loft stands on its twin
        // and goes down with it. Openings are 176 to 185 wide, 240 clear or more.
        enum EWall {Left,Rear,Pier,Flank,Front};
        int Wall[2][5];
        for(int J=0;J<2;++J)
        {
            const Kind Type=J?Kind::Timber:Kind::Masonry;
            const FPaint Paint=J?Pine:Lime;
            const double Mid=J?394.:114.,Tall=J?130.:150.;
            Wall[J][Left]=Raise(Type,V(6,-210,Mid),V(184,12,Tall),Paint);
            Wall[J][Rear]=Raise(Type,V(-226,-101,Mid),V(12,61,Tall),Paint);
            Canted(Wall[J][Rear],2,Mid,Tall,12.,Paint);
            Wall[J][Pier]=B.Panel(Type);
            Canted(Wall[J][Pier],1,Mid,Tall,16.,Paint);
            Wall[J][Flank]=Raise(Type,V(80,210,Mid),V(50,12,Tall),Paint);
            Canted(Wall[J][Flank],0,Mid,Tall,12.,Paint);
            Wall[J][Front]=Raise(Type,V(178,70,Mid),V(12,92,Tall),Paint);
            if(J)for(int K=0;K<5;++K)B.RestOn(Wall[1][K],Wall[0][K]);
        }
        // The loft front carries on over the door, so the left wall bears it too.
        B.Solid(Wall[1][Front],V(178,-110,398),V(12,88,126),Pine);
        B.RestOn(Wall[1][Front],Wall[0][Left]);

        // The stair climbs 264 in 344 along the left wall under an open well, from
        // the front door to a landing 72 deep.
        const int Stair=B.Stairs(V(202,-110,0),PI,344.,Deck,176.,Pine,Teal);
        const int Landing=Raise(Kind::Floor,V(-178,-110,254),V(36,88,10),Oak);
        const int Loft=Raise(Kind::Floor,V(-24,88,254),V(190,110,10),Oak);
        B.Solid(Loft,V(-226,58,254),V(12,98,10),Coral);
        B.Solid(Loft,V(-71,210,254),V(101,12,10),Coral);
        // The reefing stage hangs over the back door, on knees fixed to either jamb.
        const int Stage=Raise(Kind::Floor,V(-288,33,254),V(50,117,10),Oak);
        for(int K:{Left,Rear})B.RestOn(Landing,Wall[0][K]);
        for(int K:{Rear,Pier,Flank,Front})B.RestOn(Loft,Wall[0][K]);
        for(int K:{Rear,Pier})B.RestOn(Stage,Wall[0][K]);

        // A bell skirt gathers the walls in to the neck. Each quarter is one flat and
        // the corner to its right, borne by the walls beneath it. The skiff sits on
        // the neck and holds the windshaft, so the wheel goes when she does.
        constexpr int Bearers[4][2]={{Front,Flank},{Flank,Pier},{Pier,Rear},{Rear,Left}};
        const int Neck=B.Panel(Kind::Timber,260),Cap=B.Panel(Kind::Roof,300);
        int Skirt[4];
        for(int K=0;K<4;++K)
        {
            Skirt[K]=B.Panel(Kind::Roof);
            B.RestOn(Neck,Skirt[K]);
            for(int Bearer:Bearers[K])B.RestOn(Skirt[K],Wall[1][Bearer]);
            for(int Face=2*K;Face<2*K+2;++Face)
            {
                const int Last=(Face+7)%8;
                const V Foot=(Plan[Last]+Plan[Face])*.5+Z(Eaves),Head=(Corner(Last,1.1)+Corner(Face,1.1))*63.+Z(Crown);
                const FQuat Lean=FQuat::FindBetweenNormals(V::UpVector,(Head-Foot).GetSafeNormal())*Swivel(Face*Tau/8.);
                B.Block(Skirt[K],(Foot+Head)*.5-Lean.GetAxisX()*8.,V(8,Face%2?42.:114.,.5*(Head-Foot).Size()),Lean);
            }
        }
        B.Solid(Skirt[1],V(-71,210,514),V(101,12,10),Coral);
        B.Solid(Skirt[2],V(-226,58,514),V(12,98,10),Coral);
        B.Block(Neck,V(0,0,720),V(110,110,86));
        B.Block(Cap,V(0,0,860),V(132,100,50));
        B.Block(Cap,V(-312,0,792),V(50,5,90));
        B.RestOn(Cap,Neck);
        Island.BladePanel=Cap;

        // Weather cloths: laced canvas at waist height round the stair well, in the
        // window and along the stage. Both short ends of the stage are left open.
        auto Dodger=[&](int Floor,V P,V Q)
        {
            const int Id=B.Panel(Kind::Prop);
            const V Along=Q-P,Mid=(P+Q)*.5;
            const double Half=.5*Along.Size();
            const FQuat Run=Swivel(atan2(Along.Y,Along.X));
            B.RestOn(Id,Floor);
            B.Block(Id,Mid+Z(45.),V(Half,4.,45.),Run);
            if(!FApp::CanEverRender())return;
            // Two lengths of canvas between three stanchions, on a foot board and under a rail that
            // is round to the hand. The wind has filled them both the same way.
            B.Box(Id,Mid+Z(4.),V(Half,4.,4.),Oak,Run);
            const double Long=2.*Half+2.,Yaw=atan2(Along.Y,Along.X)-Tau/4.;
            const FBench Fence=Within(B,Id).Facing(Yaw,Mid);
            for(int Post0:{-1,0,1})Fence.Spun(V(0,.96*Post0*Half,0),7,{{8.,4.2,Tone(Oak,.75f)},{12.,3.1,Oak},{83.,2.9,Tone(Oak,1.1f)}});
            Fence.Spun(V(0,-.5*Long,86.4),V::RightVector,9,{{0.,0.,Teal},{.9,3.4,Teal},{3.,4.7,Teal},{6.,5.,Teal},{Long-6.,5.,Teal},{Long-3.,4.7,Teal},
                {Long-.9,3.4,Teal},{Long,0.,Teal}});
            for(int Back:{0,1})for(int Bay:{-1,1})for(int K=0;K<3;++K)
            {
                // A dyed panel is let into the middle of each length.
                static constexpr double Seam[]={0.,.29,.71,1.};
                const FBench Sail=Within(B,Id).Facing(Yaw+Back*PI,Mid);
                Sail.Sheet(K==1?2:1,3,[&](double U,double T)
                {
                    const double Way=FMath::Lerp(Seam[K],Seam[K+1],U),Full=2.2*sin(PI*Way)*sin(PI*T);
                    return V(.6+(Back?-Full:Full),(.48*Bay+.94*(Way-.5))*Half,8.+74.*T);
                },[&](double,double T){return Tone(K==1?Coral:Duck,float(.84+.18*T));});
            }
        };
        Dodger(Loft,V(-104,-17,Deck),V(166,-17,Deck));
        Dodger(Loft,V(-164,210,Deck),V(28,210,Deck));
        Dodger(Stage,V(-333,-80,Deck),V(-333,146,Deck));

        // One chest on each floor, backed into the solid corner and facing the room.
        B.Chest(V(94,88,0),PI);
        B.Chest(V(94,88,Deck),PI,Loft);
        B.Walk({V(-430,50,0),V(-226,50,0),V(-130,88,0),V(-46,88,0)});
        B.Walk({V(-62,400,0),V(-62,210,0),V(-50,88,0)});
        B.Walk({V(330,-110,0),V(202,-110,0),V(-142,-110,Deck),V(-166,-110,Deck),
                V(-166,88,Deck),V(-46,88,Deck)});

        if(FApp::CanEverRender())
        {
            const FPaint Chalk(0xe9f2ee,.8),Rope(0xd8b17c,.8),Bronze(0xd9963f,.3,.74,.08);
            // One colour per cell over smooth normals. U cross W faces out.
            auto Sheet=[](FReefMesh& M,int Rows,int Cols,auto&& Point,auto&& Coat)
            {
                constexpr double Tiny=.002;
                for(int J=0;J<Rows;++J)for(int K=0;K<Cols;++K)
                {
                    const int First=M.P.Num();
                    const FPaint Paint=Coat(J,K);
                    for(int I=0;I<4;++I)
                    {
                        const double U=double(J+(I==1 || I==2))/Rows,W=double(K+(I>1))/Cols;
                        const V Rise=Point(U+Tiny,W)-Point(U-Tiny,W),Run=Point(U,W+Tiny)-Point(U,W-Tiny);
                        M.Vertex(Point(U,W),(Rise^Run).GetSafeNormal(1.e-12),Paint);
                    }
                    M.Tri(First,First+2,First+1);M.Tri(First,First+3,First+2);
                }
            };
            // Squared timber. Yaw keeps its faces plumb with whatever it frames.
            auto Beam=[&](int Id,V P,V Q,double Wide,double Deep,FPaint Paint,double Yaw)
            {
                const V Reach=Q-P;
                B.Box(Id,(P+Q)*.5,V(Wide,Deep,.5*Reach.Size()),Paint,
                    FQuat::FindBetweenNormals(V::UpVector,Reach.GetSafeNormal())*Swivel(Yaw));
            };
            // Breeze reads its sway from UV.X: none at the knot, all at the free end.
            auto Loosen=[](FReefMesh& Cloth,int First,V Knot,V Pull,double Give)
            {
                for(int K=First;K<Cloth.P.Num();++K)
                    Cloth.UV[K].X=Give*FMath::Clamp(((Cloth.P[K]-Knot)|Pull)/Pull.SizeSquared(),0.,1.);
            };
            // The wall line at height H, pushed Out with mitred corners. Above the
            // eaves it sweeps in to the neck, just inside the skirt's four colliders.
            auto Ring=[&](int K,double H,double Out=0.)
            {
                const int I=K&7;
                const double Open=H<Eaves?1.:pow(FMath::Max(0.,Crown-H)/(Crown-Eaves),1.5);
                return FMath::Lerp(Corner(I,1.1)*126.,Plan[I],Open)+(Step(I*Tau/8.)+Step((I+1)*Tau/8.))*(.5858*Out)+Z(H);
            };
            // One lapped board. Its lower edge stands proud and throws a line of shade.
            auto Board=[&](int Id,V P,V Q,V Above,V Start,int Row)
            {
                const V Out=((Q-P)^(Start-P)).GetSafeNormal();
                FPaint Paint=Chalk;
                Paint.Color*=Row%2?.9f:1.f;
                B.Art(Id).Quad(B.At(P+Out*4.),B.At(Q+Out*4.),B.At(Above+Out),B.At(Start+Out),Paint);
                B.Art(Id).Quad(B.At(P),B.At(Q),B.At(Q+Out*4.),B.At(P+Out*4.),Paint);
            };
            auto Clad=[&](int Id,V P,V Q,double Lo)
            {
                for(int Row=0;Row<6;++Row)
                {
                    const V Low=Z(FMath::Lerp(Lo,Eaves,Row/6.)),High=Z(FMath::Lerp(Lo,Eaves,(Row+1)/6.));
                    Board(Id,P+Low,Q+Low,Q+High,P+High,Row);
                }
            };
            // Four courses of ashlar in half bond, then a coral belt at loft level.
            auto Ashlar=[&](int Id,V P,V Q,int Count)
            {
                const V Along=(Q-P)/Count,Out=(Along^V::UpVector).GetSafeNormal();
                const FQuat Run=Swivel(atan2(Along.Y,Along.X));
                for(int Row=0;Row<4;++Row)for(int J=0;J<Count+Row%2;++J)
                {
                    const double From=FMath::Max(0.,J-.5*(Row%2)),To=FMath::Min(double(Count),J+1.-.5*(Row%2));
                    FPaint Stone=Slate;
                    Stone.Color*=float(1.14+.17*sin(2.7*J+4.1*Row+Count));
                    B.Box(Id,P+Along*((From+To)*.5)+Out*2.+Z(30.5+61.*Row),
                        V(.5*(To-From)*Along.Size()-1.,4.,29.6),Stone,Run);
                }
            };
            auto Belt=[&](int Id,V P,V Q)
            {
                const V Along=Q-P,Out=(Along^V::UpVector).GetSafeNormal();
                B.Box(Id,(P+Q)*.5+Out*3.+Z(256.),V(.5*Along.Size()+3.,5.,11.),Coral,Swivel(atan2(Along.Y,Along.X)));
            };
            // A ship's bow is folded round each cut corner, from the ground up to the
            // neck. Its stem juts out like a beak at the eaves, far above any head.
            auto Bow=[&](int Id,int K,double Lo,double Hi,int Rows)
            {
                const double Yaw=(K+.5)*Tau/4.;
                auto Stem=[&](double H)
                {
                    const double Kick=FMath::Max(0.,1.-FMath::Abs(H-Eaves)/130.);
                    return (Ring(2*K,H)+Ring(2*K+1,H))*.5+Step(Yaw)*(10.+22.*Kick*Kick);
                };
                for(int Row=0;Row<Rows;++Row)
                {
                    const double H0=FMath::Lerp(Lo,Hi,double(Row)/Rows),H1=FMath::Lerp(Lo,Hi,(Row+1.)/Rows);
                    B.Art(Id).Quad(B.At(Ring(2*K,H0,1.)),B.At(Stem(H0)),B.At(Stem(H1)),B.At(Ring(2*K,H1,1.)),Teal);
                    B.Art(Id).Quad(B.At(Stem(H0)),B.At(Ring(2*K+1,H0,1.)),B.At(Ring(2*K+1,H1,1.)),B.At(Stem(H1)),Teal);
                    Beam(Id,Stem(H0),Stem(H1),4.,4.,Coral,Yaw);
                }
            };
            // A round lattice light. Frame, rim and lens are turned as one, and the lens is thickest
            // in the middle, where the lamp burns through. The same one faces into the room behind it.
            auto Porthole=[&](int Id,V Eye,double Yaw)
            {
                const FBench Frame=Within(B,Id).Facing(Yaw,Eye);
                Frame.Spun(V::ZeroVector,V::ForwardVector,26,{{-5.,46.,Tone(Post,.7f)},{3.4,46.,Post},{5.2,44.4,Tone(Post,1.3f)},{5.2,44.4,Tone(Coral,.6f)},
                    {8.2,44.2,Coral},{9.8,41.6,Tone(Coral,1.12f)},{8.6,38.8,Coral},{5.4,37.6,Tone(Coral,.55f)},{5.4,37.6,Tone(Glass,.66f)},
                    {7.2,21.,Glass},{7.8,0.,Tone(Glass,1.2f)}});
                for(double Bar:{-14.,14.})
                {
                    Frame.Rod(V(7.2,Bar,-38),V(7.2,Bar,38),2.1,Rail,6);
                    Frame.Rod(V(7.2,-38,Bar),V(7.2,38,Bar),2.1,Rail,6);
                }
            };
            // One lantern to a door, above heads and beside the opening. It hangs from a swan neck
            // that is forged out of one bar and let into a plate on the stone.
            auto Lamp=[&](int Id,V Peg,double Yaw)
            {
                const FBench Iron=Within(B,Id).Facing(Yaw,Peg);
                const V Swan[]={V(4,0,-11),V(8.5,0,-1.5),V(14,0,3.2),V(19.4,0,1.6),V(21,0,-4)};
                Iron.Tube(7,5,[&](int K){return FKnot{Spline(Swan,5,K/7.),2.5-.1*K};},Post,Tone(Post,1.25f));
                Iron.Spun(V(5,0,-8),V::ForwardVector,10,{{0.,6.2,Tone(Post,.7f)},{2.4,5.8,Post},{3.6,3.8,Tone(Post,1.25f)},{3.8,0.,Post}});
                B.WorldWick(Id,B.At(Peg+Step(Yaw)*21.-Z(18.5)),13.,0xff6238);
            };
            // Eight-sided courses for the neck, measured to the flats like Corner.
            auto Course=[&](double Lo,double Hi,double R0,double R1,FPaint Paint,double C0=1.21,double C1=1.21)
            {
                for(int K=0;K<8;++K)
                {
                    const int Last=(K+7)%8;
                    B.Art(Neck).Quad(B.At(Corner(Last,C0)*R0+Z(Lo)),B.At(Corner(K,C0)*R0+Z(Lo)),
                        B.At(Corner(K,C1)*R1+Z(Hi)),B.At(Corner(Last,C1)*R1+Z(Hi)),Paint);
                }
            };

            // Flat paving is all of the mill that a fight cannot move.
            auto Flag=[&](double X,double Y,double Long,double Broad)
            {
                Carpentry.Box(B.At(V(X,Y,-4)),V(Long,Broad,5.5),FPaint(0x83769a,.86),Wind);
            };
            Flag(-24,0,214,222);Flag(222,-110,32,96);Flag(-290,50,52,104);Flag(-62,256,104,34);

            Ashlar(Wall[0][Left],V(-178,-222,0),V(190,-222,0),4);
            Ashlar(Wall[0][Rear],V(-238,-40,0),V(-238,-162,0),1);
            Ashlar(Wall[0][Flank],V(130,222,0),V(30,222,0),1);
            Ashlar(Wall[0][Front],V(190,-22,0),V(190,162,0),2);
            Belt(Wall[0][Left],V(-178,-222,0),V(190,-222,0));
            Belt(Wall[0][Rear],V(-238,-40,0),V(-238,-162,0));
            Belt(Wall[0][Flank],V(130,222,0),V(30,222,0));
            Belt(Wall[0][Front],V(190,-22,0),V(190,162,0));
            Belt(Loft,V(30,222,0),V(-172,222,0));
            Clad(Wall[1][Left],V(-178,-222,0),V(190,-222,0),266.);
            Clad(Wall[1][Rear],V(-238,-40,0),V(-238,-162,0),266.);
            Clad(Wall[1][Flank],V(130,222,0),V(30,222,0),266.);
            Clad(Wall[1][Front],V(190,-222,0),V(190,162,0),272.);
            constexpr int Bows[]={Flank,Pier,Rear};
            for(int K=0;K<3;++K)
            {
                Bow(Wall[0][Bows[K]],K,0.,245.,1);
                Belt(Wall[0][Bows[K]],Plan[2*K],Plan[2*K+1]);
                Bow(Wall[1][Bows[K]],K,267.,Eaves,3);
            }
            // Painted posts stand at every opening, upstairs and down.
            for(int J=0;J<2;++J)
            {
                const double Mid=J?384.:122.,Tall=J?120.:122.;
                B.Box(Wall[J][Rear],V(-226,-41,Mid),V(17,5,Tall),Teal);
                B.Box(Wall[J][Flank],V(31,210,Mid),V(5,17,Tall),Teal);
            }
            B.Box(Wall[0][Front],V(180,-23,122),V(17,5,122),Teal);
            B.Box(Wall[0][Left],V(193,-210,122),V(5,15,122),Teal);
            B.Box(Wall[1][Left],V(190,-222,395),V(7,7,129),Teal);
            Lamp(Wall[0][Front],V(190,-4,236),0.);
            Lamp(Wall[0][Rear],V(-238,-58,236),Tau/2.);
            Lamp(Wall[0][Flank],V(46,222,236),Tau/4.);
            // The loft's two lights show on both faces. The front one glows behind the
            // turning sails outside and over the chest within.
            Porthole(Wall[0][Left],V(-80,-225,150),-Tau/4.);
            Porthole(Wall[1][Left],V(10,-223,400),-Tau/4.);
            Porthole(Wall[1][Left],V(10,-197,400),Tau/4.);
            Porthole(Wall[1][Front],V(189.5,88,400),0.);
            Porthole(Wall[1][Front],V(167,88,400),Tau/2.);

            // Striped canvas hoods the front door, well below the lowest sail. Like the hood of a
            // hatch it is bent over battens. It sags a little between them, rolls down over a rail
            // in front and ends in a scalloped hem. All of it hangs from the loft wall.
            {
                constexpr int Gores=5;
                constexpr double Edge=-198.,Breadth=176.;
                const FBench Hood=Within(B,Wall[1][Front]);
                const V Arch[]={V(240,0,274.5),V(238.4,0,286),V(229,0,297),V(211,0,304.5),V(191,0,307)};
                // By its share of the breadth, how far up it is from the hem (0) to the wall (1),
                // and how deep it lies under the back of the arch.
                auto Over=[&](double Share,double T,double Drop)
                {
                    const V Ahead=(Spline(Arch,5,T+.01)-Spline(Arch,5,T-.01)).GetSafeNormal();
                    return Spline(Arch,5,T)+V(-Ahead.Z*Drop,Edge+Breadth*Share,Ahead.X*Drop);
                };
                for(int J=0;J<Gores;++J)
                {
                    const FPaint& Gore=J%2?Duck:Coral;
                    auto Cloth=[&](double U,double T,double Drop)
                    {
                        return Over((J+U)/Gores,T,Drop+2.6*sin(PI*U)*sin(PI*(.12+.88*T)));
                    };
                    Hood.Sheet(4,6,[&](double U,double T){return Cloth(U,T,0.);},
                        [&](double U,double T){return Tone(Gore,float(.9+.14*T-.12*FMath::Pow(FMath::Abs(2.*U-1.),3.)));});
                    // Whoever comes through the door sees the shaded side of it.
                    Hood.Sheet(2,4,[&](double U,double T){return Cloth(1.-U,T,1.5);},[&](double,double T){return Tone(Gore,float(.66-.16*T));});
                    auto Lobe=[&](double U){return Cloth(U,0.,.4)-Z(3.+8.*FMath::Pow(FMath::Max(0.,sin(PI*U)),.6));};
                    auto Fold=[&](double U){return Cloth(U,.03,.4);};
                    const V Lee(-.8,0,0);
                    Hood.Band(6,Lobe,Fold,Tone(Gore,.8f),Tone(Gore,.94f));
                    Hood.Band(6,[&](double U){return Lobe(1.-U)+Lee;},[&](double U){return Fold(1.-U)+Lee;},Tone(Gore,.5f),Tone(Gore,.6f));
                }
                // The frame: a squared bow and an arm at either end, a batten under every seam and
                // the rail with its turned ends. A board covers the nails along the wall.
                for(double S:{0.,1.})
                {
                    const V In(0,2.4-4.8*S,0);
                    Hood.Bent(6,[&](double T){return Over(S,T,4.6)+In;},V::RightVector,2.4,2.8,Teal);
                    Hood.Rod(V(236,Edge+Breadth*S,273.6)+In,V(190,Edge+Breadth*S,277.)+In,1.7,Teal,6);
                }
                for(int J=1;J<Gores;++J)
                    Hood.Tube(4,5,[&](int K){return FKnot{Over(J/double(Gores),.04+.24*K,3.3),1.6};},Oak,Tone(Oak,.8f));
                Hood.Spun(V(236.2,Edge-1.,274.),V::RightVector,9,{{0.,0.,Oak},{.7,2.1,Oak},{2.2,2.8,Tone(Oak,1.2f)},{4.2,2.2,Oak},{Breadth-2.2,2.2,Oak},
                    {Breadth-.2,2.8,Tone(Oak,1.2f)},{Breadth+1.3,2.1,Oak},{Breadth+2.,0.,Oak}});
                Hood.Box(V(193.5,Edge+.5*Breadth,309),V(3.5,.5*Breadth+2.,4.5),Teal,2);
            }
            // Ship's knees carry the stage, one on each jamb of the back door.
            for(double Y:{-79.,145.})
            {
                auto Knee=[&](double T){return V(-240.-88.*(1.-cos(T*Tau/4.)),Y,140.+100.*sin(T*Tau/4.));};
                Within(B,Stage).Bent(9,Knee,V::RightVector,5.,6.,Teal);
            }
            B.Box(Stage,V(-341,33,254),V(4,120,12),Coral);
            for(double Y:{-87.,153.})B.Box(Stage,V(-290,Y,254),V(48,3,12),Coral);

            // The skirt: lapped boards on the flats and a bow at each corner, over a
            // coral drip board. The inner lining is what the loft sees overhead.
            for(int Face=0;Face<8;++Face)
            {
                const int Id=Skirt[Face/2];
                FReefMesh& M=B.Art(Id);
                M.Quad(B.At(Ring(Face-1,511.,9.)),B.At(Ring(Face,511.,9.)),B.At(Ring(Face,531.,3.)),B.At(Ring(Face-1,531.,3.)),Coral);
                M.Quad(B.At(Ring(Face-1,511.)),B.At(Ring(Face,511.)),B.At(Ring(Face,511.,9.)),B.At(Ring(Face-1,511.,9.)),Coral);
                for(int Row=0;Row<2;++Row)
                {
                    const double Lo=Eaves+55.*Row,Hi=Lo+55.;
                    M.Quad(B.At(Ring(Face,Lo,-14.)),B.At(Ring(Face-1,Lo,-14.)),B.At(Ring(Face-1,Hi,-14.)),B.At(Ring(Face,Hi,-14.)),Pine);
                }
                if(Face%2)
                {
                    Bow(Id,Face/2,Eaves,Crown,5);
                    continue;
                }
                for(int Row=0;Row<5;++Row)
                {
                    const double Lo=Eaves+22.*Row,Hi=Lo+22.;
                    Board(Id,Ring(Face-1,Lo),Ring(Face,Lo),Ring(Face,Hi),Ring(Face-1,Hi),Row);
                }
            }
            // The front corner below stays square, so a block closes the difference.
            B.Box(Skirt[3],V(160,-192,527),V(34,34,4),Coral);

            // The neck is a lit lantern room between the skirt and the skiff.
            Course(628.,628.,118.,131.,Rail,1.1,1.1);
            Course(628.,640.,131.,131.,Coral,1.1,1.1);
            Course(640.,640.,131.,122.,Coral,1.1,1.1);
            Course(640.,684.,122.,107.,Chalk,1.1);
            Course(684.,694.,109.,109.,Post);
            Course(694.,694.,109.,101.,Post);
            Course(694.,784.,101.,101.,Glass);
            for(double H:{720.,751.})Course(H,H+5.,104.,104.,Rail);
            Course(784.,812.,106.,110.,Rail);
            for(int K=0;K<8;++K)
                Beam(Neck,Corner(K,1.21)*105.+Z(684.),Corner(K,1.21)*105.+Z(804.),5.5,5.5,Post,(K+.5)*Tau/8.);
            for(int K=0;K<4;++K)for(int J=-1;J<=1;++J)
                B.Box(Neck,Step(K*Tau/4.)*103.5+Step((K+1)*Tau/4.)*(37.*J)+Z(739.),V(2.5,3.,46.),Rail,Swivel(K*Tau/4.));

            // The store: bolts of canvas on shelves over the chest, hawsers beside it
            // and furled sails pushed under the stair, where nobody has room to stand.
            for(int J=0;J<2;++J)
            {
                B.Box(Wall[0][Front],V(152,88,148.+44.*J),V(14,70,2.5),Oak);
                for(int K=0;K<6;++K)
                {
                    GuildArt::Bolt(Within(B,Wall[0][Front]),V(165.,33.+22.*K,160.+44.*J),V::BackwardVector,26.,9.6,
                        FPaint((J+K)%3==0?0xe2574c:(J+K)%3==1?0xf3f1e2:0x2a8fa0),.6-.4*(K%4),12);
                }
            }
            // The hawser is one length. It hangs in three turns from a pin, held by two ties, and its
            // whipped end falls loose in front of them. The bench looks into the room.
            {
                constexpr int Turns=35,Steps=Turns+6;
                const FBench Hung=Within(B,Wall[0][Flank]).Facing(-Tau/4.,V(84,198,0));
                Hung.Spun(V(-1,0,177.4),V::ForwardVector,9,{{0.,4.6,Tone(Post,.7f)},{13.,3.4,Post},{15.,4.6,Post},{17.4,4.4,Tone(Post,1.3f)},{19.,0.,Post}});
                // Way counts turns from the top, where the rope lies on the pin. Its own weight
                // draws each one long, and the last hangs a little outside the others.
                auto Coil=[](double Way)
                {
                    const double Slack=FMath::Max(0.,Way-1.75),Bearing=Tau*Way;
                    return V(3.4+5.2*FMath::Min(Way,2.1),(17.+4.6*Slack)*sin(Bearing)*(1.-.2*cos(Bearing)),184.4-(26.+2.8*Slack)*(1.-cos(Bearing)));
                };
                const V Loose[]={V(15.8,-2,185),V(17.8,4.5,181),V(18.8,8.4,168),V(18.8,9.8,150),V(20.4,8.4,132),V(19.6,9.2,119)};
                Hung.Tube(Steps,5,[&](int K){return FKnot{K>Turns?Loose[K-Turns-1]:Coil(K/12.),3.1};},Tone(Rope,.86f),Rope);
                Hung.Spun(Loose[5],(Loose[5]-Loose[4]).GetSafeNormal(),7,{{-5.,3.2,Tone(Coral,.7f)},{-4.,3.7,Coral},{0.,3.7,Coral},{1.,3.1,Tone(Rope,1.1f)},
                    {5.,3.7,Rope},{6.,0.,Tone(Rope,.6f)}});
                for(double Way:{1.32,1.68})
                {
                    const double Bearing=Tau*Way;
                    const V Heart=Coil(Way),Radial(0,sin(Bearing),cos(Bearing));
                    Hung.Tube(6,4,[&](int K)
                    {
                        const double Round=(35.*K-105.)*Tau/360.;
                        return FKnot{V(8.85+9.9*cos(Round),Heart.Y,Heart.Z)+Radial*(1.4+7.2*sin(Round)),1.15};
                    },Coral,Coral);
                }
            }
            // Each sail is rolled up like the bolts above, and lashed twice.
            for(int J=0;J<3;++J)
            {
                const V Furled(92.+13.*J,-186,J==1?35.:13.);
                const FBench Stowed=Within(B,Stair);
                GuildArt::Bolt(Stowed,Furled,V::RightVector,156.,12.5,Duck,PI+.7*(J-1),14);
                for(double Lash:{30.,126.})
                    Stowed.Spun(Furled+V(0,Lash,0),V::RightVector,12,{{-2.4,10.6,Tone(Rope,.7f)},{0.,13.6,Rope},{2.4,10.6,Tone(Rope,.8f)}});
            }
            B.Rod(Loft,V(118,168,226),V(118,168,244),1.6,Post,5);
            B.WorldWick(Loft,B.At(V(118,168,210)),13.,0xff9a44);
            // A jib lies on the loft's cutting floor. Overhead, the sail hoist and one
            // big lantern hang from the underside of the neck.
            auto Laid=[&](double Hem,double H,FPaint Paint)
            {
                B.Art(Loft).Quad(B.At(V(-150.-Hem,24.-Hem,H)),B.At(V(-138.+Hem,24.-Hem,H)),
                    B.At(V(30.+2.*Hem,170.+Hem,H)),B.At(V(-150.-Hem,170.+Hem,H)),Paint);
            };
            Laid(5.,Deck+.4,Coral);Laid(0.,Deck+.8,Duck);
            B.Art(Neck).Drum(B.At(V(0,0,635)),136,8,Oak,8,B.Turn(Swivel(Tau/16.)));
            B.Rod(Neck,V(0,0,576),V(0,0,634),4.,Bronze,10);
            B.Art(Neck).Hoop(B.At(V(0,0,612)),58,5,Bronze,36,6,B.Turn());
            for(int J=0;J<2;++J)B.Box(Neck,V(0,0,612),V(56,3.5,3.5),Oak,Swivel(J*Tau/4.));
            B.WorldWick(Neck,B.At(V(0,0,548)),24.,0xff8a3c);
            // Dyed canvas dries down the lee side, clear of the wheel.
            FReefMesh& Drying=B.Ribbon(Wall[1][Left]);
            for(int J=0;J<2;++J)
            {
                const double Peg=J?122.:-118.,Drop=J?132.:168.;
                const int First=Drying.P.Num();
                Sheet(Drying,5,6,[&](double U,double W)
                {
                    return B.At(V(Peg+(2.*W-1.)*(44.-3.*U),-236.-6.*sin(4.*U+J),502.-Drop*U-9.*U*cos(Tau*W)));
                },[&](int Row,int){return FPaint(Row==3?0xfff0cf:J?0x2a93a6:0xf0563f,.7);});
                Loosen(Drying,First,B.At(V(Peg,-236,502)),Z(-Drop),1.);
            }

            // The upturned hull. U runs stern to bow and Q from gunwale to keel; her
            // flat bottom meets the top of the collider.
            FReefMesh& Skiff=B.Art(Cap);
            auto Hull=[](double U,double Q,double Side)
            {
                const double L=FMath::Abs(U),Roll=Q*PI*.5,Low=806.-36.*L*L*L,High=910.-90.*pow(L,6.);
                const double Half=150.*pow(FMath::Max(0.,1.-pow(L,2.6)),.62);
                return V(182.*U,Side*Half*pow(FMath::Max(0.,cos(Roll)),.72),
                         Low+(High-Low)*pow(FMath::Max(0.,sin(Roll)),.6));
            };
            // Stations crowd towards bow and stern, where her lines turn quickly.
            auto Station=[](double W){const double X=2.*W-1.;return .998*X*(1.45-.45*X*X);};
            for(double Side:{-1.,1.})
            {
                for(int K=0;K<7;++K)
                {
                    FPaint Strake=K==0?Pale:K==1?Coral:Teal;
                    if(K>1)Strake.Color*=K%2?.86f:1.2f;
                    const double Lap=K?.12:0.;
                    Sheet(Skiff,1,18,[&](double U,double W)
                    {
                        return B.At(Hull(Side*Station(W),(K-Lap+(1.+Lap)*U)/7.,Side)+V(0,Side,1)*(2.4*U));
                    },[&](int,int){return Strake;});
                }
                // A rope fender hides the raw edge of the planking.
                Sheet(Skiff,18,5,[&](double U,double W)
                {
                    auto Gunwale=[&](double T){return Hull(Station(T),0.,Side);};
                    const V Ahead=(Gunwale(U+.01)-Gunwale(U-.01)).GetSafeNormal();
                    return B.At(Gunwale(U)+(Z(cos(W*Tau))+(V::UpVector^Ahead)*sin(W*Tau))*5.5);
                },[&](int,int){return Rope;});
                // Painted eyes keep watch from either side of the hub.
                const V Gaze=((Hull(.72,.4,Side)-Hull(.72,.36,Side))^(Hull(.74,.38,Side)-Hull(.7,.38,Side)))*Side;
                const FQuat Look=B.Turn(FQuat::FindBetweenNormals(V::UpVector,Gaze.GetSafeNormal()));
                const V Glance=Look.GetAxisZ(),Eye=B.At(Hull(.72,.38,Side)),Pupil=Eye+Glance*5.+Step(A)*4.;
                Outside(Skiff,Eye).Spun(V::ZeroVector,Glance,28,{{-6.,22.6,Tone(Pale,.62f)},{1.6,24.4,Pale},{4.,23.,Pale},{5.4,15.,Pale},{5.8,0.,Pale}});
                Outside(Skiff,Pupil).Spun(V::ZeroVector,Glance,22,{{-.6,13.2,Tone(Post,.6f)},{1.6,12.2,Post},{2.9,6.4,Post},{3.3,0.,Tone(Post,1.4f)}});
                Skiff.Globe(Pupil+Glance*3.+Z(4.),V(4),Pale,10);
                B.WorldWick(Cap,B.At(V(0,126.*Side,791)),14.,0xff6238,8);
            }
            Sheet(Skiff,2,18,[&](double U,double W)
            {
                return B.At(FMath::Lerp(Hull(Station(W),0.,-1.),Hull(Station(W),0.,1.),U)+Z(4.));
            },[&](int,int){return FPaint(0x9a5540,.72,0,.12);});
            const V Spine[]={V(181,0,764),V(180,0,812),V(170,0,850),V(149,0,885),V(108,0,910),V(-258,0,911)};
            // Her stem is one bent timber as far as the keel, which runs straight.
            Within(B,Cap).Bent(12,[&](double T){return Spline(Spine,5,T);},V::RightVector,6.5,6.,Rail);
            Beam(Cap,Spine[4],Spine[5],6.,6.5,Rail,0.);
            Skiff.Quad(B.At(V(-104,0,908)),B.At(V(-148,0,878)),B.At(V(-182,0,816)),B.At(V(-182,0,908)),Rail);
            const FQuat Axle=FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector);
            for(double End:{-1.,1.})Within(B,Cap).Spun(V(184.*End,0,787),V(End,0,0),28,{{-7.,24.4,Tone(Bronze,.66f)},{4.,25.4,Bronze},{6.8,23.6,Bronze},
                {7.6,16.4,Tone(Bronze,.8f)},{10.6,14.6,Bronze},{11.6,10.,Bronze},{11.6,0.,Bronze}});
            // Her rudder, cut as a forked fish tail, is the vane.
            auto Fin=[](double U,double W)
            {
                const double Y=2.*W-1.;
                return V(-258.-(58.+56.*pow(FMath::Abs(Y),1.4))*U,0,792.+Y*(46.+80.*pow(FMath::Max(0.,U),1.15)));
            };
            Beam(Cap,V(-258,0,664),V(-258,0,917),5.,5.,Rail,0.);
            Sheet(Skiff,4,16,[&](double U,double W){return B.At(Fin(U,W));},
                [&](int Row,int){return Row==0?Bronze:Row==3?Pale:Coral;});
            for(double Ray:{.04,.27,.5,.73,.96})Beam(Cap,Fin(0.,Ray),Fin(.97,Ray),2.2,3.,Bronze,0.);
            const V Truck=B.At(Fin(1.,1.));
            FReefMesh& Pennant=B.Ribbon(Cap);
            const int Tail=Pennant.P.Num();
            Sheet(Pennant,7,1,[&](double U,double W)
            {
                return Truck-Step(A)*(150.*U)+Step(A+PI*.5)*(16.*sin(5.*U)*U)+Z((W-.5)*(22.-15.*U)-46.*U*U);
            },[&](int Row,int){return Row%3==2?Honey:Coral;});
            Loosen(Pennant,Tail,Truck,Step(A)*-150.,2.2);

            // The wheel turns about X. Lacquer lays its brushwork in world space, so
            // moving parts stay smooth or the grain would crawl. Nothing reaches past
            // 455 cm: the square's lantern and flag cords cross this plane at 480.
            // White sails with a teal hem hold their edge against the gold hills.
            const FPaint Canvas(0xf5f4e8,.42,0,.1),Stripe(0xf04a3c,.42,0,.1),Hem(0x1b7f8d,.44);
            const FPaint Spar(0x74343f,.42),Cord(0xe3c08b,.45),Buoy(0xffb648,.22,.1,1.5);
            FReefMesh Blade;
            for(int J=0;J<8;++J)
            {
                const FQuat Turn(V::ForwardVector,J*Tau/8.);
                auto Local=[&](double X,double Y,double H){return Turn.RotateVector(V(X,Y,H));};
                Blade.Lathe(V(0),24,441,9.,4.6,Spar,12,0,Tau,Turn);
                Blade.Globe(Local(0,0,441),V(14),Buoy,16);
                // Each jib trails its spar and its clew falls back from the wind, which
                // is what drives the wheel this way round. The coral panel steps out
                // by one on every sail, so together they draw a turning spiral.
                Sheet(Blade,8,8,[&](double U,double W)
                {
                    const double Q=U<.75?1.24*U:.93+.28*(U-.75),Full=FMath::Max(0.,sin(PI*Q));
                    const V Leech=FMath::Lerp(V(0,5,431),V(-36,165,376),Q)-V(0,3.5,14)*Full;
                    const V Cloth=FMath::Lerp(V(0,5,92),Leech,.05+.95*W);
                    return Turn.RotateVector(Cloth-V(19.*Full*sin(PI*(.12+.76*W)),11.*Q*Q*sin(PI*W),0));
                },[&](int Row,int Col){return Row>5?Hem:Col==J?Stripe:Canvas;});
                Blade.Rod(Local(-36,165,376),Local(0,306,306),1.8,Cord,4);
                Blade.Rod(V(106,0,0),Local(0,0,300),1.7,Cord,4);
            }
            // A toothed brake wheel, the hub and a barber-striped bowsprit.
            Blade.Rod(V(-60,0,0),V(-18,0,0),15,Spar,20);
            Outside(Blade).Spun(V::ZeroVector,V::ForwardVector,32,{{-22.,14.,Tone(Bronze,.66f)},{-22.,30.,Tone(Bronze,.7f)},{-18.,33.4,Bronze},{16.,33.4,Bronze},{20.,31.,Bronze},
                {23.,24.,Bronze},{24.4,14.,Bronze}});
            Blade.Drum(V(-47,0,0),82,11,Stripe,48,Axle);
            Blade.Lathe(V(-41,0,0),0,0,72,60,Canvas,48,0,Tau,Axle);
            for(int K=0;K<16;++K)
            {
                const FQuat Turn(V::ForwardVector,K*Tau/16.);
                Blade.Box(Turn.RotateVector(V(-47,0,87)),V(5,6.5,8),Bronze,Turn);
            }
            Sheet(Blade,10,16,[&](double U,double W)
            {
                const double Roll=-W*Tau;
                return V(18.+94.*U,0,0)+V(0,cos(Roll),sin(Roll))*(15.-10.*U);
            },[&](int Row,int Col){return (Row+Col/2)%4<2?Stripe:Canvas;});
            Blade.Globe(V(115,0,0),V(9),Bronze,14);
            // The same shaft runs out through the stern to the skiff's old screw.
            Blade.Rod(V(-404,0,0),V(-466,0,0),8,Spar,14);
            Blade.Globe(V(-460,0,0),V(16,12,12),Bronze,16);
            for(int K=0;K<4;++K)
            {
                const FQuat Turn(V::ForwardVector,K*Tau/4.);
                Sheet(Blade,6,6,[&](double U,double W)
                {
                    const double Chord=(2.*W-1.)*(7.+17.*sin(PI*(.1+.8*U))),Pitch=1.05-.5*U;
                    return Turn.RotateVector(V(-456.+Chord*sin(Pitch),Chord*cos(Pitch),9.+47.*U));
                },[&](int,int){return Bronze;});
            }
            Island.Blades=MoveTemp(Blade);
            Island.Rotor=FTransform(Wind,Motor);
        }
    }
    if(District==6)
    {
        // The Great Saltglass. Halite has grown under one edge of its frame,
        // so the glass leans while the salt inside still lies level.
        // Permanent: the stone foot, the seat sunk into its salt, the glass.
        // Breakable: the posts with their bells, the lid they carry, the salt.
        FNightBuild Kit(Island,V::ZeroVector,0.);
        const double Drift=Angle+3.3;
        constexpr double Slip=.1405;
        const FQuat Lean=FQuat::FindBetweenNormals(V::UpVector,(V::UpVector+Step(Drift)*Slip).GetSafeNormal());
        auto On=[&](V Spot){return Square+Z(42)+Lean.RotateVector(Spot);};
        // The seat below the glass and the lid above it are turned alike.
        auto Board=[&](FReefMesh& Mesh,double High)
        {
            Mesh.Drum(On(Z(High)),205,40,Rail,52,Lean);
            const FBench Hem=Outside(Mesh,On(Z(High)));
            const V Axle=Lean.GetAxisZ();
            Collar(Hem,V::ZeroVector,Axle,204.,208.5,6.5,Coral,52);
            for(int S:{-1,1})Collar(Hem,Axle*(17.*S),Axle,204.,208.,2.5,Honey,52);
        };
        // Three crossed boxes follow a turned outline to within a hand. They
        // belong to a panel, or stay fixed when there is none.
        auto Solid=[&](int Id,double High,double Wide,double Half)
        {
            const V Core=On(Z(High)),Size(.92*Wide,.531*Wide,Half);
            for(int K=0;K<3;++K)
            {
                const FQuat Facing=Lean*Swivel(Angle+K*Tau/6.);
                if(Id==INDEX_NONE)Island.Block(Core,Size,Facing);
                else Kit.Block(Id,Core,Size,Facing);
            }
        };
        Carpentry.Drum(Square+Z(9),218,26,Slate,52);
        Carpentry.Lathe(Square,20,66,198,118,FPaint(0xf2b9ab,.42,.04,.08),44);
        for(int K=0;K<3;++K)
            Island.Block(Square+Z(9),V(200,116,13),Swivel(Angle+K*Tau/6.));
        Board(Carpentry,20);
        Solid(INDEX_NONE,20,205,20);

        // The foot stands in a film of brine with a dry white shore. It is flush
        // paving without collision, smooth enough to mirror the glass.
        const double Rise=FMath::Max(0.,Island.Height(Square.X,Square.Y)-Square.Z)+.8;
        auto Film=[&](double Near,double Far,FPaint Inner,FPaint Outer)
        {
            constexpr int Sides=60;
            const int First=Carpentry.P.Num();
            for(int J=0;J<=Sides;++J)
            {
                const double A=J*Tau/Sides,Shore=86.+22.*sin(3.*A+.6)+12.*sin(5.*A);
                Carpentry.Vertex(Square+Step(A)*(205.+Far*Shore)+Z(Rise),V::UpVector,Outer);
                Carpentry.Vertex(Square+Step(A)*(205.+Near*Shore)+Z(Rise),V::UpVector,Inner);
                if(!J)continue;
                const int K=First+2*J;
                Carpentry.Tri(K-2,K-1,K);
                Carpentry.Tri(K-1,K+1,K);
            }
        };
        Film(0,1,FPaint(0x4fb6ca,.05,.35),FPaint(0xc6eef0,.07,.35));
        Film(1,1.2,FPaint(0xfffaf2,.8),FPaint(0xdfeff4,.9));

        // Radius of the blown profile, measured along the leaning axis.
        constexpr double Waist=514.,Reach=470.;
        auto Girth=[&](double High)
        {
            return 26.+150.*pow(sin(PI*.79*pow(FMath::Abs(High-Waist)/Reach,.93)),1.6);
        };
        // At level zero an edge is square to the frame, at one to the horizon.
        auto Settle=[&](double A,double High,double Level)
        {
            double Rest=High;
            for(int I=0;I<4;++I)Rest=High+Level*(Girth(Rest)*cos(A-Drift)*Slip+4.*sin(3.*A));
            return Rest;
        };
        // Normals come from the whole profile, so a change of colour never
        // puts a crease in the glass.
        auto Blow=[&](double Low,double L0,double High,double L1,int Rows,FPaint From,FPaint To)
        {
            constexpr int Sides=48;
            const int First=Carpentry.P.Num();
            for(int J=0;J<=Sides;++J)
            {
                const double A=J*Tau/Sides,H0=Settle(A,Low,L0),H1=Settle(A,High,L1);
                for(int I=0;I<=Rows;++I)
                {
                    const double T=double(I)/Rows,H=FMath::Lerp(H0,H1,T);
                    const V Normal=Step(A)-Z(.5*(Girth(H+1.)-Girth(H-1.)));
                    FPaint Coat=From;
                    Coat.Color=FMath::Lerp(From.Color,To.Color,float(T));
                    Carpentry.Vertex(On(Step(A)*Girth(H)+Z(H)),Lean.RotateVector(Normal.GetSafeNormal()),Coat);
                    if(!I || !J)continue;
                    const int K=First+J*(Rows+1)+I,Prior=K-Rows-1;
                    Carpentry.Tri(Prior-1,K,K-1);
                    Carpentry.Tri(Prior-1,Prior,K);
                }
            }
        };
        const FPaint Foam(0xfff6e6,.1,0,.6);
        Blow(38,0,218,1,7,FPaint(0xff7a55,.1,.06,.34),FPaint(0xffd3b6,.1,.06,.4));
        Blow(218,1,228,1,1,Foam,Foam);
        Blow(228,1,502,0,10,FPaint(0x62ddcf,.07,.2,.3),FPaint(0x177f96,.07,.2,.08));
        Blow(526,0,753,1,10,FPaint(0xffa13c,.1,.06,.9),FPaint(0xffcdb5,.1,.06,.36));
        Blow(753,1,763,1,1,Foam,Foam);
        Blow(763,1,986,0,9,FPaint(0x5adccf,.07,.2,.28),FPaint(0x17789a,.07,.2,.07));

        // Trailed threads and window glints are ribbons fitted to the glass.
        auto Thread=[&](double A0,double A1,double H0,double H1,double Wide,FPaint Coat)
        {
            constexpr int Count=22;
            auto Edge=[&](double T,double S)
            {
                const double H=FMath::Lerp(H0,H1,T);
                const double A=FMath::Lerp(A0,A1,T)+S*Wide*sin(PI*(.06+.88*T))/Girth(H);
                return On(Step(A)*(Girth(H)+1.8)+Z(H));
            };
            // Drawn on in one pull, so it bends with the glass and shines along its length.
            Outside(Carpentry).Sheet(2,Count,[&](double U,double T){return Edge(T,2.*U-1.);},[&](double,double){return Coat;});
        };
        for(int K=0;K<4;++K)
        {
            const double A=Angle+K*Tau/4.;
            Thread(A,A+1.9,Waist+30,Waist+205,7,FPaint(0xffefc2,.2,.1,.7));
            Thread(A-1.4,A+.5,Waist-245,Waist-30,7,FPaint(0xcffff4,.1,.1,.34));
        }
        for(int K=0;K<3;++K)
        {
            const double A=Angle+Tau/6.+K*Tau/3.+.42;
            Thread(A,A,312,452,8,FPaint(0xe6fffb,.07,.1,.45));
            Thread(A,A,812,946,10,FPaint(0xe6fffb,.07,.1,.45));
        }

        // Rope binds the waist and brass seats the bulbs. A stopper closes the
        // neck, and only shows once the lid is lost.
        for(double High:{496.,514.,532.})Carpentry.Hoop(On(Z(High)),33,9,FPaint(0xf0d9aa,.9),28,8,Lean);
        for(double High:{478.,550.})Collar(Outside(Carpentry,On(Z(High))),V::ZeroVector,Lean.GetAxisZ(),24.,50.,4.,Honey,36);
        for(double High:{44.,980.})Carpentry.Hoop(On(Z(High)),97,7,Honey,48,6,Lean);
        Carpentry.Lathe(On(Z(983)),0,0,95.5,0,Honey,36,0,Tau,Lean);
        // Height, radius and half height of each course of the glass.
        static constexpr double Bulk[][3]={{66,106,26},{132,148,40},{247,172,75},{372,122,50},
            {506,48,84},{640,108,50},{800,168,110},{947,120,37}};
        for(const auto& Course:Bulk)Solid(INDEX_NONE,Course[0],Course[1],Course[2]);

        // Panels 0 to 2. Each post runs down past the seat into the ground, so
        // it stands without the glass. It carries a wind bell on a bracket. The
        // bell is still and its paper tail moves: UV.X is the breeze's reach.
        static constexpr uint32 Melt[]={0xffb54a,0xff7f98,0x6de6d6};
        int Posts[3];
        for(int K=0;K<3;++K)
        {
            const int Id=Posts[K]=Kit.Panel(ENightPart::Timber,260);
            const V Arm=Step(Angle+K*Tau/3.),Across=Step(Angle+K*Tau/3.+.5*PI)*12.,Side=Arm*189.;
            auto& Wood=Kit.Art(Id);
            Wood.Rod(On(Side-Z(76)),On(Side+Z(988)),9.5,Post,16);
            Wood.Globe(On(Side+Z(Waist)),V(17,17,58),Coral,18,Lean);
            for(double High:{58.,446.,582.,966.})Collar(Outside(Wood,On(Side+Z(High))),V::ZeroVector,Lean.GetAxisZ(),9.,16.,5.,Honey,20);
            // The first stands under the lifted edge, where its shoe can be seen.
            if(!K)Collar(Outside(Wood,On(Side-Z(38))),V::ZeroVector,Lean.GetAxisZ(),9.,17.,7.,Honey,20);
            Kit.Block(Id,On(Side+Z(456)),V(11,11,532),Lean);

            const V Hook=On(Arm*254.+Z(938)),Bell=Hook-Z(26);
            Wood.Rod(On(Side+Z(938)),On(Arm*259.+Z(938)),4.5,Honey,12);
            Wood.Rod(On(Side+Z(880)),On(Arm*236.+Z(936)),3.2,Honey,10);
            Wood.Rod(Hook,Bell,1.6,Post,5);
            // One breath of glass, flared at the mouth and drawn in at the crown.
            const FPaint Pour(Melt[K],.08,.15,.4),Deep=Tone(Pour,.66f);
            Outside(Wood,Bell).Spun(V::ZeroVector,28,{{-52.,35.,Deep},{-49.4,33.,Tone(Pour,.84f)},{-44.,31.4,Pour},{-35.,31.2,Pour},{-26.,30.2,Pour},{-17.,26.8,Pour},
                {-9.4,21.,Pour},{-3.6,13.4,Pour},{0.,5.,Tone(Pour,1.2f)}});
            Wood.Globe(Bell,V(7),Honey,14);
            Wood.Hoop(Bell-Z(52),35,2.2,Honey,30,6);
            Kit.Block(Id,Bell-Z(26),V(31,31,28));
            auto& Tail=Kit.Ribbon(Id);
            auto Hang=[&](double Top,double Drop,double Wide,FPaint Coat)
            {
                const V Lip=Bell-Z(Top),Hem=Lip-Z(Drop),Out=Across*Wide;
                Tail.Quad(Lip-Out,Lip+Out,Hem+Out,Hem-Out,Coat);
            };
            Hang(30,56,.08,Post);
            for(int I=0;I<4;++I)Hang(84+26*I,26,1.,I==3?Coral:Pale);
            for(int I=0;I<Tail.P.Num();++I)
                Tail.UV[I].X=1.05*FMath::Square((Bell.Z-30.-Tail.P[I].Z)/158.);
        }

        // Panel 3. The posts clamp the lid down on the glass. One is enough to
        // hold it, and it slides off the lean when the last one goes.
        const int Lid=Kit.Panel(ENightPart::Floor,300);
        for(int Id:Posts)Kit.RestOn(Lid,Id);
        auto& Deck=Kit.Art(Lid);
        Board(Deck,1004);
        Solid(Lid,1004,205,20);
        // A compass rose for anyone arriving by air. Its coral ray is true north.
        const V Crown=Lean.GetAxisZ();
        Deck.Lathe(On(Z(1024.4)),0,0,190,0,Pale,52,0,Tau,Lean);
        Deck.Lathe(On(Z(1024.8)),0,0,198,186,Honey,52,0,Tau,Lean);
        auto Ray=[&](double A,double Long,double High,FPaint Lit,FPaint Dim)
        {
            const V Mid=On(Z(High)),Tip=On(Step(A)*Long+Z(High));
            for(int S:{-1,1})
            {
                const V Hip=On(Step(A+S*PI*.25)*36.+Z(High));
                const FPaint Coat=S>0?Lit:Dim;
                const int K=Deck.P.Num();
                Deck.Vertex(Mid,Crown,Coat);
                Deck.Vertex(S>0?Hip:Tip,Crown,Coat);
                Deck.Vertex(S>0?Tip:Hip,Crown,Coat);
                Deck.Tri(K,K+1,K+2);
            }
        };
        for(int K=1;K<8;K+=2)Ray(K*Tau/8.,126,1025.2,FPaint(0xc58a3c),FPaint(0x8a5a2a));
        for(int K=0;K<8;K+=2)Ray(K*Tau/8.,178,1025.8,K?Teal:Coral,FPaint(K?0x0b434e:0x9c1f3a));
        // A gilt sun and a long comet pennant finish it.
        const FBench Turner{Deck,Square+Z(42),Lean};
        Turner.Spun(V::ZeroVector,28,{{1024.,31.6,Tone(Honey,.66f)},{1027.,32.,Honey},{1033.,28.6,Honey},{1038.,20.,Honey},{1042.,12.,Honey},{1048.,7.6,Honey},{1053.,6.,Tone(Honey,.8f)}});
        Deck.Rod(On(Z(1030)),On(Z(1150)),6,Honey,14);
        Deck.Globe(On(Z(1082)),V(31),FPaint(0xffbd4f,.25,.35,.7),26,Lean);
        Deck.Hoop(On(Z(1082)),48,3.6,Honey,40,6,Lean*FQuat(V::RightVector,1.1));
        Kit.Block(Lid,On(Z(1086)),V(24,24,62),Lean);
        auto& Pennant=Kit.Ribbon(Lid);
        const V Mast=On(Z(1148)),Wind=Step(.86),Lull=Step(.86+.5*PI);
        auto Sail=[&](double T,double E)
        {
            return Mast+Wind*(310.*T)+Lull*(16.*sin(5.4*T))-Crown*(E*46.*(1.-.7*T))-Z(56.*T*T);
        };
        for(int K=0;K<2;++K)
        {
            constexpr int Cuts=16;
            const int First=Pennant.P.Num();
            Outside(Pennant).Sheet(Cuts,1,[&](double U,double T){return Sail(U,.5*(K+T));},[&](double,double){return K?Pale:Coral;});
            for(int M=First;M<Pennant.P.Num();++M)Pennant.UV[M].X=2.5*((M-First)%(Cuts+1))/Cuts;
        }

        // Panels 4 to 8. Stepped salt makes a climb of cover in five heaps, and
        // each heap breaks as one. All sit on the ground but the third, which is
        // stacked on the first and comes down with it.
        struct FGrain { double Bearing,Out,High,Half,Turn,Tip; int Heap,Tint; };
        static constexpr FGrain Salt[]={
            {-.32,176,65,58,-.35,.16,0,0},
            {.16,168,26,45,.25,.05,1,1},{.42,186,44,44,.6,-.14,1,0},{.2,188,114,30,-.1,.3,1,2},
            {-.2,182,152,38,.5,-.18,2,1},{-.12,176,206,22,.2,.24,2,2},
            {-1.15,196,44,40,.35,.15,3,0},{-.92,212,26,26,-.5,-.1,3,2},{-1.1,188,100,22,.9,.28,3,1},
            {2.45,200,31,33,.3,-.16,4,1},{2.22,218,19,18,-.4,.2,4,0}};
        static constexpr int Grit[]={420,340,200,300,220};
        int Heaps[UE_ARRAY_COUNT(Grit)];
        for(int K=0;K<UE_ARRAY_COUNT(Grit);++K)Heaps[K]=Kit.Panel(ENightPart::Glass,Grit[K]);
        Kit.RestOn(Heaps[2],Heaps[0]);
        // Rose salt, the blue ice of the flats and sea green.
        static constexpr uint32 Crystal[][3]={{0xef9c92,0xffcfc2,0xfff3e4},
            {0x86b6ea,0xc2ddfb,0xf4fbff},{0x55c2bd,0x9deade,0xeafff7}};
        for(const auto& Grain:Salt)
        {
            const int Id=Heaps[Grain.Heap];
            const V Core=Square+Step(Angle+Grain.Bearing)*Grain.Out+Z(Grain.High);
            const FQuat Set=Swivel(Angle+Grain.Bearing+Grain.Turn)*FQuat(V::RightVector,Grain.Tip);
            Kit.Block(Id,Core,V(Grain.Half*1.05),Set);
            for(int Tier=0;Tier<3;++Tier)for(int Face=0;Face<(Tier?3:1);++Face)
            {
                V Size(Grain.Half*(1.-.29*Tier));
                if(Tier)Size[Face]=Grain.Half*(1.+.055*Tier);
                Kit.Box(Id,Core,Size,FPaint(Crystal[Grain.Tint][Tier],.3,.05,float(.06+.1*Tier)),Set);
            }
        }
    }
    if(District==7)
    {
        // The Tide Moon. A pearl crescent stands between the gables. The
        // festival cord threads its hollow, and a small brass sun swings from
        // the upper horn. Permanent: the crescent and the pier it is pinned to.
        // Breakable: the stone landings round the pier, and the hoisted sun.
        // Stand maps X along the blade and Y out of its face.
        FNightBuild Kit(Island,V::ZeroVector,0.);
        const double Look=Angle+.44;
        const FQuat Stand=Swivel(Look-.5*PI);
        auto On=[&](double Along,double High,double Out=0.)
        {
            return Square+Stand.RotateVector(V(Along,Out,High));
        };
        // Two circles cut the crescent. Its mouth clears the cord, both eaves
        // and the cafe awning.
        constexpr double Rim=455.,Bite=368.,Shift=130.,Mouth=2.76;
        const double Gape=acos((Rim*Rim+Shift*Shift-Bite*Bite)/(2.*Rim*Shift))+.1;
        auto Turn=[&](double T){return FMath::Lerp(Mouth+Gape,Mouth+Tau-Gape,T);};
        auto Limb=[&](double A)
        {
            const double Lag=A-Mouth;
            return Shift*cos(Lag)+sqrt(Bite*Bite-FMath::Square(Shift*sin(Lag)));
        };
        auto Deep=[&](double A){return 5.+41.*pow((Rim-Limb(A))/217.,.8);};
        // T runs from the lower horn to the upper, Q from the inner limb over
        // a ridge to the rim. S from 1 to -1 wraps an edge from front to back.
        auto Moon=[&](double T,double Q,double S)
        {
            const double A=Turn(T),Far=FMath::Lerp(Limb(A),Rim,Q),Half=Deep(A);
            const double Bevel=Q<.4?FMath::Lerp(3.+.34*Half,Half,Q/.4):FMath::Lerp(Half,3.+.3*Half,(Q-.4)/.6);
            return On(Far*cos(A)-55.,Far*sin(A)+690.,S*Bevel);
        };
        auto Band=[&](double Q0,double Q1,double S0,double S1,FPaint From,FPaint To)
        {
            constexpr int Count=64;
            const int First=Carpentry.P.Num();
            for(int J=0;J<=Count;++J)
            {
                const double T=double(J)/Count;
                const V A=Moon(T,Q0,S0),B=Moon(T,Q1,S1);
                auto Shade=[&](double Q,double S)
                {
                    return ((Moon(T+.001,Q,S)-Moon(T-.001,Q,S))^(B-A)).GetSafeNormal();
                };
                FPaint Coat=From;
                Coat.Color=FMath::Lerp(From.Color,To.Color,float(T));
                Carpentry.Vertex(A,Shade(Q0,S0),Coat);
                Carpentry.Vertex(B,Shade(Q1,S1),Coat);
                if(!J)continue;
                const int K=First+2*J;
                Carpentry.Tri(K-2,K-1,K);
                Carpentry.Tri(K-1,K+1,K);
            }
        };
        const FPaint Dusk(0xaeb0ea,.2,.18,.1),Pearl(0xfff0d9,.2,.18,.13);
        const FPaint Mist(0xd6cdfb,.2,.1,.18),Milk(0xfffae6,.2,.1,.3);
        Band(0,.4,1,1,Mist,Milk);
        Band(.4,.93,1,1,Dusk,Pearl);
        Band(.93,1,1,1,Honey,Honey);
        Band(1,1,1,-1,Honey,Honey);
        Band(1,.93,-1,-1,Honey,Honey);
        Band(.93,.4,-1,-1,Dusk,Pearl);
        Band(.4,0,-1,-1,Mist,Milk);
        Band(0,0,-1,1,FPaint(0xffba68,.3,.1,.7),FPaint(0xffe6b0,.3,.1,1.));
        // An engraved scale follows the inner limb on both faces.
        for(int J=3;J<=27;++J)for(int S:{-1,1})
            Carpentry.Rod(Moon(J/30.,.06,S),Moon(J/30.,J%3?.17:.31,S),J%3?1.7:2.5,Honey,4);
        // Enamel seas in gold cells: place along the arc, place across, radius.
        static constexpr double Seas[][3]={{.5,.67,41},{.37,.665,27},{.632,.66,31},{.745,.655,19}};
        for(const auto& Sea:Seas)for(int S:{-1,1})
        {
            const V Mid=Moon(Sea[0],Sea[1],S);
            const V Out=((Moon(Sea[0]+.01,Sea[1],S)-Mid)^(Moon(Sea[0],Sea[1]+.02,S)-Mid)).GetSafeNormal()*S;
            const FQuat Flat=FQuat::FindBetweenNormals(V::UpVector,Out);
            Carpentry.Lathe(Mid+Out*1.4,0,0,Sea[2],0,FPaint(0xa79fd6,.24,.2,.06),36,0,Tau,Flat);
            Carpentry.Hoop(Mid+Out*1.5,Sea[2],2.6,Honey,36,6,Flat);
        }
        // Brass caps close the horns.
        V Hook=V::ZeroVector;
        for(int End:{0,1})
        {
            const V Root=Moon(End,.5,0),Course=(Root-Moon(End?.99:.01,.5,0)).GetSafeNormal();
            Outside(Carpentry,Root).Spun(V::ZeroVector,Course,24,{{-9.,14.,Tone(Honey,.66f)},{-3.,14.4,Honey},{8.,13.,Honey},{20.,9.8,Honey},{33.,6.2,Honey},{46.,4.,Honey}});
            Collar(Outside(Carpentry,Root),Course*2.,Course,12.,16.5,3.4,Coral,24);
            Carpentry.Globe(Root+Course*48.,V(7.5),Honey,16);
            if(End)Hook=Root+Course*48.-Z(6);
        }
        // The pier is founded in the ground and needs none of the landings. Its
        // saddle and chock take the weight, and pinned cheeks hold it upright.
        Carpentry.Drum(On(28,-1),96,6,Slate,44);
        // It is waisted like a bollard, and bound twice with a rounded gilt band.
        const FBench Pier=Outside(Carpentry,On(28,0));
        Pier.Spun(V::ZeroVector,44,{{-6.,82.,Tone(Teal,.6f)},{8.,79.6,Tone(Teal,.8f)},{40.,74.8,Teal},{100.,68.4,Teal},{160.,61.6,Teal},{196.,58.,Tone(Teal,1.2f)},{210.,57.,Teal}});
        Collar(Pier,Z(100),V::UpVector,67.,77.,5.,Honey,44);
        Collar(Pier,Z(208),V::UpVector,56.,64.,5.,Honey,44);
        Carpentry.Box(On(28,226),V(86,33,15),Rail,Stand);
        Carpentry.Box(On(84,247),V(28,30,12),Rail,Stand*FQuat(V::RightVector,-.3));
        for(int S:{-1,1})
        {
            const FQuat Pin=FQuat::FindBetweenNormals(V::UpVector,Stand.GetAxisY()*S);
            Carpentry.Box(On(28,252,S*37),V(40,11,46),Post,Stand);
            Carpentry.Drum(On(28,290,S*37),54,22,Post,40,Pin);
            Carpentry.Hoop(On(28,290,S*48),45,3.6,Honey,40,6,Pin);
            Outside(Carpentry,On(28,290,S*45)).Spun(V::ZeroVector,Stand.GetAxisY()*S,24,{{0.,14.6,Tone(Honey,.66f)},{5.,15.6,Honey},{7.6,13.6,Honey},{8.6,8.,Honey},{9.4,0.,Honey}});
        }
        for(int K=0;K<3;++K)
            Island.Block(On(28,104),V(66,38,109),Stand*Swivel(K*Tau/6.));
        Island.Block(On(28,226),V(86,33,15),Stand);
        Island.Block(On(28,290),V(48,46,51),Stand);
        // Nine boxes follow the blade. Quarter turns keep the local vertical of
        // each within 45 degrees of the world's, as the bot chart expects.
        for(int J=0;J<9;++J)
        {
            const double A=Turn((J+.5)/9.),Low=Limb(A),High=.985*Rim,Far=.5*(Low+High);
            const int Quarter=int(FMath::RoundToDouble(A/(.5*PI)));
            V Half(.255*High,.74*Deep(A),.5*(High-Low));
            if(Quarter%2==0)Swap(Half.X,Half.Z);
            Island.Block(On(Far*cos(A)-55.,Far*sin(A)+690.),Half,Stand*FQuat(V::RightVector,Quarter*.5*PI-A));
        }

        // Panels 0 to 2. Round courses of stone, each resting on the one below
        // and set off centre so that its tread is a crescent. Rises of 32 can be
        // walked. The boxes share the axes of the shops, which keeps the lane to
        // each door as wide as it was.
        static constexpr double Fit[][2]={{.925,.42},{.74,.72},{.42,.925}};
        static constexpr int Weight[]={340,300,260};
        int Landing[3];
        for(int K=0;K<3;++K)
        {
            const int Id=Landing[K]=Kit.Panel(ENightPart::Masonry,Weight[K]);
            if(K)Kit.RestOn(Id,Landing[K-1]);
            const V Core=On(14*K,32*K);
            const double Size=132.-24.*K;
            auto& Stone=Kit.Art(Id);
            Stone.Drum(Core+Z(11.5),Size-4.,27,K==1?Teal:Slate,48);
            Stone.Drum(Core+Z(28.5),Size,7,FPaint(0xe8d6b4,.8),48);
            for(const auto& Side:Fit)
                Kit.Block(Id,Core+Z(15),V(Side[0]*Size,Side[1]*Size,17),Swivel(Angle));
        }

        // Panel 3. The sun is hoisted on a halyard that runs through an eye
        // behind the horn and is made fast to a bitt on the lowest landing. Break
        // the bitt, the sun or that landing and it comes down.
        const int Halyard=Kit.Panel(ENightPart::Glass,110);
        Kit.RestOn(Halyard,Landing[0]);
        const FPaint Rope(0xf0d9aa,.9);
        const V Bitt=On(-106,32,-52),Grip=Stand.GetAxisY()*17.,Eye=Moon(.97,.5,-1.25);
        auto& Tackle=Kit.Art(Halyard);
        Outside(Tackle,Bitt).Spun(V::ZeroVector,18,{{-2.,7.8,Tone(Post,.7f)},{5.,7.,Post},{49.,6.6,Post},{52.,8.,Post},{55.6,7.8,Post},{58.,5.,Tone(Post,1.3f)},{58.8,0.,Post}});
        Tackle.Rod(Bitt+Z(44)-Grip,Bitt+Z(44)+Grip,3.6,Honey,12);
        for(double Turn0:{26.4,31.6,36.8})Tackle.Hoop(Bitt+Z(Turn0),7.6,2.7,Rope,18,6);
        Tackle.Rod(Bitt+Z(44),Eye,1.8,Rope,5);
        Tackle.Globe(Eye,V(5.5),Honey,10);
        Tackle.Rod(Eye,Hook,1.8,Rope,5);
        // Square to the landing, its box takes nothing from the lane to the door.
        Kit.Block(Halyard,Bitt+Z(28),V(9,9,30),Swivel(Angle));
        // The sun itself belongs to the wind mesh. UV.X is the reach of the
        // breeze: nothing at the hook, and low enough below to keep rings round.
        auto& Silk=Kit.Ribbon(Halyard);
        const V Sun=Hook-Z(344);
        const FPaint Wire(0xd99a3e,.5,0,.18);
        Silk.Rod(Hook,Sun+Z(68),1.8,Post,5);
        Silk.Rod(Sun+Z(68),Sun-Z(68),2.6,Wire,8);
        Silk.Globe(Sun,V(42),FPaint(0xffc45c,.5,0,1.2),30);
        Silk.Hoop(Sun,68,3.4,Wire,36,5,Stand*FQuat(V::ForwardVector,PI*.5));
        Silk.Hoop(Sun,60,3,Mint,32,5,FQuat(V::RightVector,.41));
        for(int K=0;K<Silk.P.Num();++K)Silk.UV[K].X=(Hook.Z-Silk.P[K].Z)/600.;
        Kit.Block(Halyard,Sun,V(46,46,46),Stand);

        // A still tide pool mirrors the crescent. It runs in under the stones to
        // the foot of the pier, so it closes there if they are broken. Pale flush
        // inlays tell the phases: full toward the road, a gap for the new moon.
        // Nothing here glows, so it is never taken for loot. No collision.
        const double Rise=FMath::Max(0.,Island.Height(Square.X,Square.Y)-Square.Z);
        const FPaint Still(0x1f2d59,.06,.35),Bone(0xcfc3a6,.86);
        Carpentry.Lathe(Square,Rise+.6,Rise+.6,236,66,Still,56);
        for(int J=1;J<8;++J)
        {
            const double A=Angle+.5*PI+(J-4)*Tau/8.;
            const V Spot=Square+Step(A)*190.+Z(Rise);
            Carpentry.Lathe(Spot,1.,1.,25,0,Bone,32);
            if(J!=4)Carpentry.Lathe(Spot+Step(A+.5*PI)*(J<4?12.*J:12.*J-96.),1.4,1.4,25.5,0,Still,32);
        }
    }
}
}
