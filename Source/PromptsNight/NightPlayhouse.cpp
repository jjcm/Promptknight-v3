#include "NightPlayhouse.h"
#include <initializer_list>
#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// Plan, in local centimetres. The path and the wave gate are at +X.
//
//   X  949..981    two carved waves make the gate, open for |Y| < 205
//   X -160..930    the court, between two galleries at |Y| 520..860
//   X -800..-180   the stage, 95 high, with steps on both sides of its apron
//   X -1290..-830  backstage. A giant mask is the backdrop and its mouth the door
//
//   ground  backstage, and the mask maker's shop in the -Y gallery
//   370     fly loft behind the mask, joined to both balconies by side galleries
//
// One great wave breaks over the stage, from the rear wall to a beam between two masts.
// Smaller ones roof the balconies. On the ground, the ways in are the gate, the stage door
// at the back and a side door in each gallery. The ways up are the grand stair beside the
// gate and a flank stair on the +Y side, both from outside, and the one backstage.
//
// Every slab names the walls and posts that touch its underside, and falls with the last
// of them. Panels, collision, supports, sockets and walks never depend on whether this
// process can draw. Only art is skipped on a headless server.
namespace ShoalArt
{
namespace PlayhouseArt
{
using Reef::C;
using Reef::V;
using Reef::FPaint;
using FMesh=Reef::FReefMesh;
using EPart=ENightPart;

constexpr double Stage=95.;    // finished height of the stage
constexpr double Joist=350.;   // top of the ground floor walls, underside of the floors
constexpr double Loft=370.;    // finished height of the balconies and the loft
constexpr double Head=624.;    // top of the open lights upstairs

const FPaint Abyss(0x07493f,.5f),Malachite(0x0f7558,.42f),Jade(0x2ca37a,.44f),Mint(0x93d9b4,.5f);
const FPaint Spume(0xfff0d0,.62f),Vermilion(0xdb4630,.5f),Cinnabar(0xa42c2d,.56f),Plum(0x43213a,.68f);
const FPaint Honey(0xdb9a52,.76f),Oak(0xa25f3c,.8f),Paper(0xffe4b6,.74f),Soot(0x2b1a32,.8f);
const FPaint Gilt(0xf9c253,.32f,.5f,.12f),Amber(0xffa838,.5f,0.f,.9f);
const FPaint Sand(0xd8ad78,.9f),Verdigris(0x6fa488,.88f),Terracotta(0xbb5f48,.88f);

// Model the crest as round beads of sea foam. Even the smaller row can
// fill the screen from the adjoining roof. Cool the underside where a bead
// meets the jade and keep the warm ivory on the sunlit half. Buried is how many
// rows at the foot of a bead lie inside the timber. Those are left out.
static void FoamBead(Reef::FReefMesh& Mesh,V At,V Size,FQuat Turn,int Cuts,int Buried=0)
{
    const int Start=Mesh.P.Num();
    if(!Buried)Mesh.Globe(At,Size,Spume,Cuts,Turn);
    // The rows of a globe, from the first that shows up to the pole.
    else for(int Row=Buried,Lat=Cuts/2;Row<=Lat;++Row)for(int J=0;J<Cuts;++J)
    {
        const double A=J*UE_DOUBLE_TWO_PI/Cuts,Rise=UE_DOUBLE_PI*(double(Row)/Lat-.5);
        const V Out(cos(A)*cos(Rise),sin(A)*cos(Rise),sin(Rise));
        Mesh.Vertex(At+Turn.RotateVector(Size*Out),Turn.RotateVector((Out/Size).GetSafeNormal()),Spume);
        if(Row==Buried)continue;
        const int Below=Start+(Row-Buried-1)*Cuts,K0=Below+J,K1=Below+(J+1)%Cuts;
        Mesh.Tri(K0,K1+Cuts,K1);
        if(Row<Lat)Mesh.Tri(K0,K0+Cuts,K1+Cuts);
    }
    for(int I=Start;I<Mesh.P.Num();++I)
    {
        const double Up=Mesh.N[I].Z;
        const float Shade=.39f*float(1.-FMath::SmoothStep(-.9,.32,Up));
        Mesh.Colors[I]=FMath::Lerp(Spume.Color,Mint.Color,Shade);
        Mesh.UV[I].X=.44+.12*(1.-Up);
    }
}

// ---- Surfaces. All of these take world points. --------------------------------------

// One flat facet. Its corners go round in order, and Toward tells which face is out.
void Flat(FMesh& Mesh,V P0,V P1,V P2,V P3,const FPaint& Hue,V Toward)
{
    V Face=((P2-P0)^(P3-P1)).GetSafeNormal();
    const bool Turned=(Face|Toward)<0.;
    if(Turned)Face=-Face;
    const int K=Mesh.P.Num();
    for(const V& P:{P0,P1,P2,P3})Mesh.Vertex(P,Face,Hue);
    if(Turned){Mesh.Tri(K,K+1,K+2);Mesh.Tri(K,K+2,K+3);}
    else {Mesh.Tri(K,K+2,K+1);Mesh.Tri(K,K+3,K+2);}
}

// A smooth skin over rows of points, Across to a row.
void Skin(FMesh& Mesh,TConstArrayView<V> Grid,int Across,TConstArrayView<FPaint> Hues,V Toward)
{
    const int Rows=Grid.Num()/Across,First=Mesh.P.Num();
    TArray<V> Lift;
    Lift.Init(V::ZeroVector,Grid.Num());
    V Sum=V::ZeroVector;
    for(int R=0;R+1<Rows;++R)for(int J=0;J+1<Across;++J)
    {
        const int K=R*Across+J;
        const V Face=(Grid[K+Across+1]-Grid[K])^(Grid[K+Across]-Grid[K+1]);
        for(const int Corner:{K,K+1,K+Across,K+Across+1})Lift[Corner]+=Face;
        Sum+=Face;
    }
    const bool Turned=(Sum|Toward)<0.;
    for(int I=0;I<Grid.Num();++I)
        Mesh.Vertex(Grid[I],Lift[I].GetSafeNormal()*(Turned?-1.:1.),Hues[Hues.Num()>1?I:0]);
    for(int R=0;R+1<Rows;++R)for(int J=0;J+1<Across;++J)
    {
        const int P0=First+R*Across+J,P1=P0+1,P2=P0+Across+1,P3=P0+Across;
        if(Turned){Mesh.Tri(P0,P1,P2);Mesh.Tri(P0,P2,P3);}
        else {Mesh.Tri(P0,P2,P1);Mesh.Tri(P0,P3,P2);}
    }
}

// A fan in the XY plane of a rotation that swells to Rise in its middle. Its rim is lit as if
// it rolled over by Lean, so it reads as a cushion and costs no more than a flat one.
void Cushion(FMesh& Mesh,V Hub,const FQuat& Lie,double R,double Rise,double Lean,const FPaint& Hue,
             double From=0.,double To=UE_DOUBLE_TWO_PI,int Steps=8)
{
    const int First=Mesh.P.Num();
    const V Up=Lie.GetAxisZ();
    Mesh.Lathe(Hub,0,Rise,R,0,Hue,Steps,From,To,Lie);
    // A lathe lays its vertices in pairs, here the rim and then the middle.
    for(int K=First;K<Mesh.P.Num();K+=2)
    {
        Mesh.N[K]=(Up+(Mesh.P[K]-Hub)*(Lean/R)).GetSafeNormal();
        Mesh.N[K+1]=Up;
    }
}

// A painted or inlaid line that tapers. Out has a normal for each point, or one for all.
void Stroke(FMesh& Mesh,TConstArrayView<V> Line,TConstArrayView<V> Out,double Broad,double Fine,const FPaint& Hue)
{
    const int Count=Line.Num(),First=Mesh.P.Num();
    for(int I=0;I<Count;++I)
    {
        const V Face=Out[Out.Num()>1?I:0];
        const V Run=Line[FMath::Min(I+1,Count-1)]-Line[FMath::Max(I-1,0)];
        const V Side=(Face^Run).GetSafeNormal()*FMath::Lerp(Broad,Fine,double(I)/(Count-1));
        Mesh.Vertex(Line[I]+Side,Face,Hue);
        Mesh.Vertex(Line[I]-Side,Face,Hue);
        if(!I)continue;
        const int K=First+2*I-2;
        Mesh.Tri(K,K+3,K+1);
        Mesh.Tri(K,K+2,K+3);
    }
}

// A spiral in the XY plane of a rotation. It is the theatre's signature.
void Whorl(FMesh& Mesh,V At,const FQuat& Lie,double Rim,double Eye,double Start,double Sweep,double Broad,
           const FPaint& Hue,int Steps=16)
{
    TArray<V,TInlineAllocator<32>> Line;
    for(int I=0;I<=Steps;++I)
    {
        const double S=double(I)/Steps,A=Start+Sweep*S,R=FMath::Lerp(Rim,Eye,S);
        Line.Add(At+Lie.RotateVector(V(cos(A)*R,sin(A)*R,0)));
    }
    const V Out=Lie.GetAxisZ();
    Stroke(Mesh,Line,MakeArrayView(&Out,1),Broad,Broad*.3,Hue);
}

// ---- Carving -------------------------------------------------------------------------
// For the mask and the great wave, which are seen up close or against the sky. These pieces
// bring their own light, so it runs on over every facet and from one panel to the next.

/** A corner of a carving: where it is, which way it is lit, and its paint. */
struct FNotch
{
    V Spot,Out;
    FPaint Hue;
};
/** A row of a sheet: the first and the last of its columns that it has a corner in. */
struct FCourse
{
    int From,To;
};
/** A ring of a turned boss: how far it is from the middle, and how high. */
struct FRing
{
    double Reach,Rise;
    FPaint Hue;
};

// A smooth curve through marks that stand at rising stations.
double Fair(TConstArrayView<double> Stand,TConstArrayView<double> Mark,double X)
{
    const int Last=Stand.Num()-1;
    int K=0;
    while(K<Last-1 && Stand[K+1]<X)++K;
    const double Span=Stand[K+1]-Stand[K],T=FMath::Clamp((X-Stand[K])/Span,0.,1.);
    auto Slope=[&](int I)
    {
        const int P=FMath::Max(I-1,0),Q=FMath::Min(I+1,Last);
        return Span*(Mark[Q]-Mark[P])/(Stand[Q]-Stand[P]);
    };
    const double Rise=Mark[K+1]-Mark[K],In=Slope(K),Away=Slope(K+1);
    return Mark[K]+T*(In+T*(3.*Rise-2.*In-Away+T*(In+Away-2.*Rise)));
}
// A radius that swells from From, through Mid, to To with no kink on the way.
double Bulge(double S,double From,double Mid,double To)
{
    const double T=FMath::Abs(2.*S-1.);
    return FMath::Lerp(Mid,S<.5?From:To,T*T*(3.-2.*T));
}
// How broad a brush stroke is: it sets down in a round tip, thins to a third and ends in a point.
double Nib(double S)
{
    return (1.-.7*S)*FMath::Min3(1.,FMath::Sqrt(14.*S),6.*(1.-S));
}
// How far along a spiral one of its steps lies, from 0 to 1. The first ones are short, which
// rounds the tip and the widest turn. Close to the eye a longer one does not show.
double Pace(int Step,int Steps)
{
    return FMath::Pow(double(Step)/Steps,1.25);
}
// How broad a groove is, so many stations from the nearer of its ends. It draws out to a point
// over the last two.
double Taper(double Left)
{
    return sin(UE_DOUBLE_HALF_PI*FMath::Clamp(Left/2.2,0.,1.));
}

// A sheet of corners, laid row by row. Their light tells which side is seen. A row may stop
// short of the others at either end. Its last corner then stands for all that it lacks and the
// next row fans out from there, so a row of one corner is a point. Open leaves a cell out.
void Relief(FMesh& Mesh,TConstArrayView<FNotch> Grid,TConstArrayView<FCourse> Rows,
            bool (*Open)(int Row,int Cell)=nullptr)
{
    const int First=Mesh.P.Num();
    TArray<int> Start;
    Start.Reserve(Rows.Num());
    int Count=0,Last=0;
    for(const FCourse& Each:Rows)
    {
        Start.Add(Count-Each.From);
        Count+=Each.To-Each.From+1;
        Last=FMath::Max(Last,Each.To);
    }
    auto Corner=[&](int R,int J){return Start[R]+FMath::Clamp(J,Rows[R].From,Rows[R].To);};
    auto Facets=[&](auto Lay)
    {
        for(int R=0;R+1<Rows.Num();++R)for(int J=0;J<Last;++J)
        {
            if(Open && Open(R,J))continue;
            const int P0=Corner(R,J),P1=Corner(R,J+1),P2=Corner(R+1,J+1),P3=Corner(R+1,J);
            if(P0!=P1)Lay(P0,P2,P1);
            if(P3!=P2)Lay(P0,P3,P2);
        }
    };
    double Sense=0.;
    Facets([&](int K0,int K1,int K2)
    {
        const V& Spot=Grid[K0].Spot;
        Sense+=((Grid[K2].Spot-Spot)^(Grid[K1].Spot-Spot))|(Grid[K0].Out+Grid[K1].Out+Grid[K2].Out);
    });
    for(const FNotch& Each:Grid)Mesh.Vertex(Each.Spot,Each.Out,Each.Hue);
    Facets([&](int K0,int K1,int K2)
    {
        if(Sense<0.)Swap(K1,K2);
        Mesh.Tri(First+K0,First+K1,First+K2);
    });
}
// A sheet of which every row is Across corners long.
void Relief(FMesh& Mesh,TConstArrayView<FNotch> Grid,int Across,bool (*Open)(int Row,int Cell)=nullptr)
{
    TArray<FCourse> Rows;
    Rows.Init({0,Across-1},Grid.Num()/Across);
    Relief(Mesh,Grid,Rows,Open);
}

// A bracket, Deep thick along Out. Its head lies against the floor above and is not laid. Its
// foot has as many points, and is lit as the one curve that it was sawn to. Where that comes up
// to the head, the two sides end in a point.
void Carve(FMesh& Mesh,TConstArrayView<V> Top,TConstArrayView<V> Foot,V Out,double Deep,
           const FPaint& Face,const FPaint& Rim)
{
    const V Lift=Out*Deep;
    const int Last=Top.Num()-1;
    const V Down=Foot[Last/2]-Top[Last/2];
    TArray<FNotch> Sides[2],Under;
    TArray<FCourse> Courses;
    for(int I=0;I<=Last;++I)
    {
        V Away=((Foot[FMath::Min(I+1,Last)]-Foot[FMath::Max(I-1,0)])^Out).GetSafeNormal();
        if((Away|Down)<0.)Away=-Away;
        const bool Shut=Top[I].Equals(Foot[I],.1);
        for(const int Fore:{0,1})
        {
            const V Shift=Lift*Fore;
            Sides[Fore].Add({Top[I]+Shift,Fore?Out:-Out,Face});
            if(!Shut)Sides[Fore].Add({Foot[I]+Shift,Fore?Out:-Out,Face});
            Under.Add({Foot[I]+Shift,Away,Rim});
        }
        Courses.Add({0,Shut?0:1});
    }
    for(const TArray<FNotch>& Side:Sides)Relief(Mesh,Side,Courses);
    Relief(Mesh,Under,2);
    for(const int I:{0,Last})
        if(!Top[I].Equals(Foot[I],.1))
            Flat(Mesh,Top[I],Foot[I],Foot[I]+Lift,Top[I]+Lift,Rim,Top[I]-Top[I?I-1:1]);
}

// A sheet over the unit square, for a shape that has a formula. The light comes from that and
// not from the facets. Its middle faces Toward. A Rooted one springs from a point, which is the
// whole of its first row and is lit as the mean of what surrounds it.
template<class FForm> void Mould(FMesh& Mesh,int Rows,int Columns,FForm Form,const FPaint& Hue,V Toward,bool Rooted=false)
{
    auto Square=[&](double U,double W)
    {
        constexpr double Tiny=.004;
        U=FMath::Clamp(U,.02,.98);
        W=FMath::Clamp(W,.02,.98);
        return (Form(U+Tiny,W)-Form(U-Tiny,W))^(Form(U,W+Tiny)-Form(U,W-Tiny));
    };
    const double Sense=(Square(.5,.5)|Toward)<0.?-1.:1.;
    // Beside the root of a small form those steps are hairs, and what they span is shorter than
    // the engine's usual tolerance for a normal. It is still exact, so it is kept. Only a true
    // zero falls back on Toward, and no corner is ever left without a light.
    constexpr double Least=1.e-20;
    auto Lit=[&](double U,double W){return (Square(U,W)*Sense).GetSafeNormal(Least,Toward);};
    TArray<FNotch> Grid;
    TArray<FCourse> Courses;
    Grid.Reserve((Rows+1)*(Columns+1));
    if(Rooted)
    {
        V Mean=V::ZeroVector;
        for(int J=0;J<=Columns;++J)Mean+=Lit(0.,double(J)/Columns);
        Grid.Add({Form(0.,.5),Mean.GetSafeNormal(Least,Toward),Hue});
        Courses.Add({0,0});
    }
    for(int R=Rooted?1:0;R<=Rows;++R)
    {
        for(int J=0;J<=Columns;++J)
        {
            const double S=double(R)/Rows,T=double(J)/Columns;
            Grid.Add({Form(S,T),Lit(S,T),Hue});
        }
        Courses.Add({0,Columns});
    }
    Relief(Mesh,Grid,Courses);
}

// Pigment on the stage carvings. Shading should not dim the lamp channel.
static FPaint Tinted(FPaint Body,const FPaint& Dye,double Amount)
{
    Body.Color=FMath::Lerp(Body.Color,Dye.Color,float(FMath::Clamp(Amount,0.,1.)));
    return Body;
}
static FPaint Burnish(FPaint Hue,double Light)
{
    const float Glow=Hue.Color.A;
    Hue.Color*=float(Light);
    Hue.Color.A=Glow;
    return Hue;
}

// Some brush strokes come down to a point at either end. Omit the triangle
// that closes up there and follow the corner normals round every other one.
static void PaintedFace(FMesh& Mesh,int A,int D,int E)
{
    const V Cross=(Mesh.P[E]-Mesh.P[A])^(Mesh.P[D]-Mesh.P[A]);
    if(Cross.SizeSquared()<=1.e-8)return;
    if((Cross|(Mesh.N[A]+Mesh.N[D]+Mesh.N[E]))<0.)Swap(D,E);
    Mesh.Tri(A,D,E);
}

// A painted surface in world space, with a continuous normal taken from
// its silhouette. Round means the second coordinate runs all the way round.
template<class FShape,class FBrush>
static void Enamel(FMesh& Mesh,int Rows,int Files,FShape Where,FBrush Brush,V Toward,bool Round=false)
{
    auto Cross=[&](double U,double W)
    {
        constexpr double Hair=.0005;
        U=FMath::Clamp(U,.001,.999);
        if(!Round)W=FMath::Clamp(W,.001,.999);
        return (Where(U+Hair,W)-Where(U-Hair,W))^(Where(U,W+Hair)-Where(U,W-Hair));
    };
    const double Sign=(Cross(.5,.5)|Toward)<0.?-1.:1.;
    for(int I=0;I<=Rows;++I)for(int J=0;J<=Files;++J)
    {
        const double U=double(I)/Rows,W=double(J)/Files;
        const V Out=(Cross(U,W)*Sign).GetSafeNormal(1.e-20,Toward);
        Mesh.Vertex(Where(U,W),Out,Brush(U,W));
        if(!I || !J)continue;
        const int E=Mesh.P.Num()-1,A=E-Files-2;
        PaintedFace(Mesh,A,E,A+1);
        PaintedFace(Mesh,A,E-1,E);
    }
}

// A round limb that is closed at both ends. Girth gives its radius from 0 to 1 along the line,
// and the light leans with the swell.
template<class FGirth> void Limb(FMesh& Mesh,TConstArrayView<V> Line,FGirth Girth,int Sides,const FPaint& Hue)
{
    const int Last=Line.Num()-1,First=Mesh.P.Num();
    const V Ahead=(Line[1]-Line[0]).GetSafeNormal();
    V Side=FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector;
    for(int I=0;I<=Last;++I)
    {
        const int Prior=FMath::Max(I-1,0),Next=FMath::Min(I+1,Last);
        const V Span=Line[Next]-Line[Prior],Run=Span.GetSafeNormal();
        Side=(Side-Run*(Side|Run)).GetSafeNormal();
        const V Over=Run^Side,Lean=Run*((Girth(double(Next)/Last)-Girth(double(Prior)/Last))/Span.Size());
        const double R=Girth(double(I)/Last);
        for(int J=0;J<Sides;++J)
        {
            const double A=J*UE_DOUBLE_TWO_PI/Sides;
            const V Out=Side*cos(A)+Over*sin(A);
            Mesh.Vertex(Line[I]+Out*R,(Out-Lean).GetSafeNormal(),Hue);
            if(!I)continue;
            const int P0=First+(I-1)*Sides+J,P1=First+(I-1)*Sides+(J+1)%Sides;
            Mesh.Tri(P0,P1+Sides,P1);
            Mesh.Tri(P0,P0+Sides,P1+Sides);
        }
    }
    for(const bool Far:{false,true})
    {
        const V Out=(Far?Line[Last]-Line[Last-1]:Line[0]-Line[1]).GetSafeNormal();
        const int Pole=Mesh.P.Num(),Rim=First+(Far?Last*Sides:0);
        Mesh.Vertex(Line[Far?Last:0]+Out*(.6*Girth(Far?1.:0.)),Out,Hue);
        for(int J=0;J<Sides;++J)
        {
            const int P0=Rim+J,P1=Rim+(J+1)%Sides;
            Mesh.Tri(Pole,Far?P1:P0,Far?P0:P1);
        }
    }
}

// An inlaid line with a rounded back, lying on a surface. Out has the normal of that for each
// point, or one for all. Half is half the width of the line at each point, and where there is
// none left the line ends in a single corner. A Slight one leaves the roundness to the light,
// which will do for a narrow line.
void Inlay(FMesh& Mesh,TConstArrayView<V> Line,TConstArrayView<V> Out,TConstArrayView<double> Half,const FPaint& Hue,
           bool Slight=false)
{
    const int Count=Line.Num();
    TArray<FNotch> Grid;
    TArray<FCourse> Courses;
    Grid.Reserve(3*Count);
    Courses.Reserve(Count);
    for(int I=0;I<Count;++I)
    {
        const int Prior=FMath::Max(I-1,0),Next=FMath::Min(I+1,Count-1);
        const V Face=Out[Out.Num()>1?I:0],Span=Line[Next]-Line[Prior],Run=Span.GetSafeNormal();
        const V Side=(Face^Run).GetSafeNormal();
        // Its edges draw together towards a tip. The light turns with them and rolls over the end.
        const V Draw=Run*((Half[Prior]-Half[Next])/Span.Size());
        const bool Tip=Half[I]<.01;
        for(const int S:{-1,0,1})
        {
            if(Tip?(S!=0):(Slight && S==0))continue;
            Grid.Add({Line[I]+Side*(S*Half[I])+Face*(S?.3:.3+.4*Half[I]),
                      (Face+(Side*S+Draw)*(S || Tip?1.3:.4)).GetSafeNormal(),Hue});
        }
        Courses.Add({0,Tip?0:Slight?1:2});
    }
    Relief(Mesh,Grid,Courses);
}
// The theatre's spiral as an inlay, in the XY plane of a rotation. Its eye stands Dome higher
// than its rim.
void Scroll(FMesh& Mesh,V At,const FQuat& Lie,double Rim,double Eye,double Start,double Sweep,double Broad,
            double Dome,const FPaint& Hue,int Steps)
{
    TArray<V> Line;
    TArray<double> Half;
    for(int I=0;I<=Steps;++I)
    {
        const double S=Pace(I,Steps),A=Start+Sweep*S,R=FMath::Lerp(Rim,Eye,S);
        Line.Add(At+Lie.RotateVector(V(cos(A)*R,sin(A)*R,Dome*(1.-FMath::Square(R/Rim)))));
        Half.Add(Broad*Nib(S));
    }
    const V Out=Lie.GetAxisZ();
    Inlay(Mesh,Line,MakeArrayView(&Out,1),Half,Hue);
}
// A turned boss in the XY plane of a rotation, listed from its rim to its middle. Light bends
// over the rings, and one that is listed twice is a sharp edge.
void Boss(FMesh& Mesh,V At,const FQuat& Lie,std::initializer_list<FRing> Rings,int Sides)
{
    const FRing* Each=Rings.begin();
    const int Count=int(Rings.size());
    const V Up=Lie.GetAxisZ();
    auto Sharp=[Each](int J){return Each[J].Reach==Each[J+1].Reach && Each[J].Rise==Each[J+1].Rise;};
    int Below=0;
    for(int J=0;J<Count;++J)
    {
        const bool Joined=J>0 && !Sharp(J-1);
        const FRing& Here=Each[J];
        const FRing& Prior=Each[Joined?J-1:J];
        const FRing& After=Each[J+1<Count && !Sharp(J)?J+1:J];
        const double Climb=After.Rise-Prior.Rise,Inward=Prior.Reach-After.Reach;
        const bool Pole=Here.Reach<=0.;
        const int First=Mesh.P.Num();
        for(int K=0;K<(Pole?1:Sides);++K)
        {
            const double A=K*UE_DOUBLE_TWO_PI/Sides;
            const V Spoke=Lie.RotateVector(V(cos(A),sin(A),0));
            Mesh.Vertex(At+Spoke*Here.Reach+Up*Here.Rise,Pole?Up:(Spoke*Climb+Up*Inward).GetSafeNormal(),Here.Hue);
        }
        if(Joined)for(int K=0;K<Sides;++K)
        {
            const int Next=(K+1)%Sides;
            Mesh.Tri(Below+K,Pole?First:First+Next,Below+Next);
            if(!Pole)Mesh.Tri(Below+K,First+K,First+Next);
        }
        Below=First;
    }
}

// A tassel hanging from a small gilt cup. Foot is the low edge of the
// fringe in world space and the eye of the cup is four radii above it.
static void Tassel(FMesh& Mesh,V Foot,FQuat Lie,double R,const FPaint& Silk)
{
    auto Fringe=[&](double U,double W)
    {
        const double A=UE_DOUBLE_TWO_PI*W,Fold=cos(10.*A+.7*U);
        const double Wide=R*(.47+.54*FMath::Square(1.-U)+.074*(1.-.5*U)*Fold);
        const double Z=R*(2.65*U+.13*FMath::Square(1.-U)*(1.+Fold));
        return Foot+Lie.RotateVector(V(Wide*cos(A),Wide*sin(A),Z));
    };
    Enamel(Mesh,7,30,Fringe,[&](double U,double W)
    {
        const double Full=cos(10.*UE_DOUBLE_TWO_PI*W+.7*U);
        return Burnish(Silk,1.+.25*Full-.35*U*U);
    },-Lie.GetAxisX(),true);
    Enamel(Mesh,1,30,[&](double U,double W)
    {
        return FMath::Lerp(Foot+Lie.GetAxisZ()*(.4*R),Fringe(0.,W),U);
    },[&](double U,double){return Burnish(Silk,.28+.32*U);},-Lie.GetAxisZ(),true);
    Boss(Mesh,Foot,Lie,{{.43*R,2.43*R,Plum},{.63*R,2.5*R,Gilt},{.64*R,2.72*R,Gilt},
         {.45*R,2.86*R,Burnish(Gilt,.75)},{.34*R,3.02*R,Gilt},{.45*R,3.29*R,Jade},
         {.45*R,3.52*R,Malachite},{.28*R,3.77*R,Gilt},{0.,3.95*R,Gilt}},16);
}

// A smooth curve through hand placed marks, with some steps to each span.
template<int Count> TArray<FVector2D> Trace(const double (&Marks)[Count][2],int Steps,double Scale=1.)
{
    auto Mark=[&Marks,Scale](int I)
    {
        const int K=FMath::Clamp(I,0,Count-1);
        return FVector2D(Marks[K][0],Marks[K][1])*Scale;
    };
    TArray<FVector2D> Line;
    Line.Reserve((Count-1)*Steps+1);
    for(int K=0;K+1<Count;++K)for(int J=0;J<Steps;++J)
    {
        const double S=double(J)/Steps;
        const FVector2D P0=Mark(K-1),P1=Mark(K),P2=Mark(K+1),P3=Mark(K+2);
        Line.Add((P1*2.+(P2-P0)*S+(P0*2.-P1*5.+P2*4.-P3)*(S*S)+(P1*3.-P0-P2*3.+P3)*(S*S*S))*.5);
    }
    Line.Add(Mark(Count-1));
    return Line;
}

// ---- The breaking wave --------------------------------------------------------------

// Two curves that meet at the lip, root first and sampled at the same stations. Marks are
// (across, up). The great wave lies in XZ. Wing is -1 or 1 for an outline in YZ that is
// mirrored to that side. W runs along the wave.
struct FBreaker
{
    TArray<FVector2D> Crest,Belly;
    int Wing=0;
    double Stray=0.;   // how far the lip wanders in and out along its length
    double Lobe=30.;   // size of the foam
    V Base=V::ZeroVector;

    int Tip() const {return Crest.Num()-1;}
    V Aim(FVector2D P) const {return Wing?V(0,Wing*P.X,P.Y):V(P.X,0,P.Y);}
    V Long() const {return Wing?V(1,0,0):V(0,1,0);}
    // Out of the timber, square to one of the curves.
    FVector2D Normal(bool Top,int I) const
    {
        const TArray<FVector2D>& Line=Top?Crest:Belly;
        const FVector2D Run=Line[FMath::Min(I+1,Tip())]-Line[FMath::Max(I-1,0)];
        const int K=FMath::Min(I,Tip()-1);
        const FVector2D Through=Crest[K]-Belly[K];
        FVector2D Out(-Run.Y,Run.X);
        if(((Out|Through)<0.)==Top)Out=-Out;
        return Out.GetSafeNormal();
    }
    // Where the straying lip takes a point that lies S of the way from the root to it.
    FVector2D Drift(double S,double W) const
    {
        const double Lead=Crest[Tip()].X<Crest[0].X?-1.:1.;
        const double Reach=Stray*FMath::Pow(S,6.)*(.62*cos(W*.0349)+.38*cos(W*.0209+1.1));
        return FVector2D(Lead*Reach,-.35*Reach);
    }
    V At(bool Top,int I,double W,double Proud=0.) const
    {
        FVector2D P=(Top?Crest:Belly)[I]+Drift(double(I)/Tip(),W);
        if(Proud!=0.)P+=Normal(Top,I)*Proud;
        return Base+Aim(P)+Long()*W;
    }
    // The same way out in space, leaned along the wave by the straying lip.
    V Away(bool Top,int I,double W) const
    {
        const double S=double(I)/Tip();
        const FVector2D Out=Normal(Top,I);
        return (Aim(Out)-Long()*(Out|(Drift(S,W+.5)-Drift(S,W-.5)))).GetSafeNormal();
    }
    FVector2D Middle(int I) const {return (Crest[I]+Belly[I])*.5;}
};

// A wave is drawn from a finer copy of its curves, with this many steps to a station. Its
// colliders never see that copy.
constexpr int Grain=6;

/** One frame of such a wave: both curves at a point along them, and the way out of each. */
struct FRib
{
    FVector2D Top,Foot,TopOut,FootOut;
    double S;   // 0 at the root and 1 at the lip
};

// The frames from one station to another. Every station has one. Where either curve turns by
// more than 6.7 degrees on the way to the next, there are one or two between. Most is the
// greatest number of cuts from one station to the next.
TArray<FRib> Frames(const FBreaker& Fine,int From,int To,int Most=3)
{
    TArray<FRib> Ribs;
    auto Raise=[&](int I)
    {
        Ribs.Add({Fine.Crest[I],Fine.Belly[I],Fine.Normal(true,I),Fine.Normal(false,I),double(I)/Fine.Tip()});
    };
    Raise(From*Grain);
    for(int I=From*Grain;I<To*Grain;I+=Grain)
    {
        const double Straight=FMath::Min(Fine.Normal(true,I)|Fine.Normal(true,I+Grain),
                                         Fine.Normal(false,I)|Fine.Normal(false,I+Grain));
        const int Cuts=FMath::Min(Most,Straight>.9932?1:Straight>.9728?2:3);
        for(int J=1;J<=Cuts;++J)Raise(I+J*Grain/Cuts);
    }
    return Ribs;
}

// A stretch of collider along the middle of a wave, between two stations.
struct FKeel {int From,To; double Half;};
// A box in the plane of an outline: middle, then half sizes.
struct FBulk {double X,Z,HalfX,HalfZ;};

// The gate, which is also the pattern for the waves that slide about the stage.
constexpr double GateCrest[][2]={{575,0},{566,110},{545,215},{508,315},{452,405},{376,478},{286,520},{196,520},{120,480},{84,418}};
constexpr double GateBelly[][2]={{205,0},{216,95},{240,185},{262,262},{268,335},{248,396},{210,432},{166,444},{122,438},{84,418}};
// Its collider is a stack of level bands between the two outlines. None of them stands more
// than 11 cm proud of the timber.
constexpr FBulk GateBulk[]={{392.5,60,171.5,60},{396,167.5,150,47.5},{390.5,257.5,127.5,42.5},{376,331,110,31},
                            {356.5,383.5,99.5,21.5},{328,425,92,20},{248,462.5,130,17.5},{242.5,495,82.5,15}};

// ---- Marks on an upright face ---------------------------------------------------------

// The pose of a picture on a wall: X along it, Y up and Z out.
FQuat Facing(V Out)
{
    return FRotationMatrix::MakeFromXZ(V::UpVector^Out,Out).ToQuat();
}

// U runs level along the face, Z is height and everything stands Proud of it.
struct FFace
{
    FNightBuild& Kit;
    const int Id;
    const V Base,Out,Along;
    const FQuat Lie;   // X along the face, Y up and Z out of it
    FFace(FNightBuild& InKit,int InId,V InBase,V InOut)
        :Kit(InKit),Id(InId),Base(InBase),Out(InOut),Along(V::UpVector^InOut),
         Lie(FRotationMatrix::MakeFromXZ(Along,Out).ToQuat()){}

    V At(double U,double Z,double Proud=0.) const {return Base+Along*U+V(0,0,Z)+Out*Proud;}
    // A box lays its back last. That one lies on the face and is taken off again.
    void Board(double U,double Z,double HalfU,double HalfZ,double Proud,const FPaint& Hue) const
    {
        Kit.Box(Id,At(U,Z,Proud*.5),V(HalfU,HalfZ,Proud*.5),Hue,Lie);
        auto& Mesh=Kit.Art(Id);
        const int Kept=Mesh.P.Num()-4;
        Mesh.P.SetNum(Kept);
        Mesh.N.SetNum(Kept);
        Mesh.Colors.SetNum(Kept);
        Mesh.UV.SetNum(Kept);
        Mesh.I.SetNum(Mesh.I.Num()-6);
    }
    // Five points, each cut to a ridge.
    void Star(double U,double Z,double R,double Proud,const FPaint& Hue) const
    {
        auto& Mesh=Kit.Art(Id);
        auto Tip=[&](int K)
        {
            const double A=K*UE_DOUBLE_PI/5.,Reach=K%2?.45*R:R;
            return Kit.At(At(U+Reach*sin(A),Z+Reach*cos(A),Proud));
        };
        const V Hub=Kit.At(At(U,Z,Proud+.4*R)),Face=Kit.Heading.RotateVector(Out);
        for(int K=0;K<10;++K)
        {
            const V P0=Tip(K),P1=Tip(K+1);
            V Lean=((P0-Hub)^(P1-Hub)).GetSafeNormal();
            const bool Turned=(Lean|Face)<0.;
            if(Turned)Lean=-Lean;
            const int First=Mesh.P.Num();
            for(const V& P:{Hub,P0,P1})Mesh.Vertex(P,Lean,Hue);
            Mesh.Tri(First,Turned?First+1:First+2,Turned?First+2:First+1);
        }
    }
    void Fan(double U,double Z,double R,double Proud,const FPaint& Hue,double From=0.,double To=UE_DOUBLE_PI,int Steps=8) const
    {
        Kit.Art(Id).Lathe(Kit.At(At(U,Z,Proud)),0,0,R,0,Hue,Steps,From,To,Kit.Turn(Lie));
    }
    void Coin(double U,double Z,double R,double Proud,const FPaint& Hue,int Steps=12) const
    {
        Fan(U,Z,R,Proud,Hue,0.,UE_DOUBLE_TWO_PI,Steps);
    }
    // A coin that has been struck: domed, with a rim that catches the light.
    void Stud(double U,double Z,double R,double Proud,const FPaint& Hue,int Steps=8) const
    {
        Cushion(Kit.Art(Id),Kit.At(At(U,Z,Proud)),Kit.Turn(Lie),R,.3*R,.9,Hue,0.,UE_DOUBLE_TWO_PI,Steps);
    }
    // One scale of the sea: a rolled rim of foam, a glazed cushion in it and a bright heart. Each
    // layer clears the slope of the one below by half a centimetre. Smaller arcs get fewer steps.
    // The scales behind lie on the wall, and one in Front just clears them and swells more. A
    // large one of those stands at the street, where people see it from the side, so its rim is
    // closed down to the wall.
    void Scallop(double U,double Z,double R,bool Front,const FPaint& Glazed,const FPaint& Bright) const
    {
        const double Lift=Front?2.2:.4,Rise=Front?1.4:.3;
        const double Top=Lift+Rise,Sill=Lift+.15*Rise+.5,Core=FMath::Lerp(Sill,Top+.5,.435)+.5;
        const FQuat Pose=Kit.Turn(Lie);
        const int Fewer=R<36.?2:0;
        if(Front && R>=40.)
        {
            auto& Mesh=Kit.Art(Id);
            const int First=Mesh.P.Num();
            Mesh.Lathe(Kit.At(At(U,Z)),0,Lift,R,R,Spume,12,0,UE_DOUBLE_PI,Pose);
            // In pairs, at the wall and at the rim. It is shaded where it meets the wall, and its
            // light rolls over into that of the foam.
            for(int K=First;K<Mesh.P.Num();K+=2)
            {
                Mesh.Colors[K]=Spume.Color*.62f;
                Mesh.N[K+1]=(Mesh.N[K]+Pose.GetAxisZ()).GetSafeNormal();
            }
        }
        auto Layer=[&](double Reach,double Low,double High,double Lean,const FPaint& Hue,int Steps)
        {
            Cushion(Kit.Art(Id),Kit.At(At(U,Z,Low)),Pose,Reach,High-Low,Lean,Hue,0.,UE_DOUBLE_PI,Steps-Fewer);
        };
        Layer(R,Lift,Top,1.,Spume,12);
        Layer(R*.85,Sill,Top+.5,.65,Glazed,10);
        Layer(R*.48,Core,Top+1.,.5,Bright,8);
    }
    // The theatre's spiral, let into the face with a rounded back. Its eye stands Dome higher.
    void Curl(double U,double Z,double R,double Proud,double Broad,double Dome,const FPaint& Hue) const
    {
        Scroll(Kit.Art(Id),Kit.At(At(U,Z,Proud)),Kit.Turn(Lie),R,R*.16,0.,9.,Broad,Dome,Hue,32);
    }
    // A row of breaking scallops, fitted to the width. Every other one swells out in front.
    void Tide(double Half,double Z,double R,double Middle=0.) const
    {
        const int Count=FMath::Max(2,FMath::CeilToInt32((Half-R)/(.8*R))+1);
        for(int K=0;K<Count;++K)
        {
            const double U=Middle+FMath::Lerp(R-Half,Half-R,double(K)/(Count-1));
            if(K%2)Scallop(U,Z,R,true,Malachite,Mint);
            else Scallop(U,Z,R,false,Jade,Malachite);
        }
    }
};

/** A sheet that is set out corner by corner, in local coordinates from its Base. */
struct FDraft
{
    FNightBuild& Kit;
    const int Id;
    const V Base;
    TArray<FNotch> Grid;
    FDraft(FNightBuild& InKit,int InId,V InBase):Kit(InKit),Id(InId),Base(InBase){}

    void Put(V Spot,V Out,const FPaint& Hue)
    {
        Grid.Add({Kit.At(Base+Spot),Kit.Heading.RotateVector(Out.GetSafeNormal()),Hue});
    }
    // Lays all that has been set out in so many rows. The next sheet starts from nothing.
    void Lay(int Rows)
    {
        Relief(Kit.Art(Id),Grid,Grid.Num()/Rows);
        Grid.Reset();
    }
};

// Glaze pools at the root of a wave and thins towards the lip.
FPaint Wash(bool Top,double S,float Light)
{
    const C Ramp[]={Abyss.Color,Malachite.Color,Jade.Color,Mint.Color};
    const double U=FMath::Clamp(Top?S*2.6:.7+S*2.3,0.,2.999);
    const int K=int(U);
    return FPaint(FMath::Lerp(Ramp[K],Ramp[K+1],float(U-K))*Light,.42f);
}
// Alternate lanes are fluted.
FPaint Glaze(bool Top,double S,int Lane)
{
    return Wash(Top,S,Lane%2?.92f:1.06f);
}

// ---- The company ------------------------------------------------------------------------

/** What a mask feels. Smile lifts the corners of its mouth, Scowl draws its brows down to the
 *  nose and Squint closes its eyes. Below zero, the first two turn into their opposites. */
struct FMood
{
    double Smile,Scowl,Squint;
};

struct FTroupe
{
    FNightBuild B;
    const bool Ornate;

    // Panels that carry something built later. Index 0 is always the -Y side.
    int RearWall[3]={},StageDoor=0,SideWall[2]={},WingWall[2]={},EndWall[2]={},Mast[2]={};
    int Backdrop[2]={},Apron=0,Boards[2]={},FrontPost[2]={},BackPost[2]={};
    int LoftFloor[4]={},SideGallery[2]={},UpperRear[2]={},UpperSide[2]={};
    int Balcony[2][2]={},Roof[2][2]={},Counter=0;
    TArray<int> Street[2][2];   // ground floor walls below the outer wall of each bay
    int Fields=0;               // the paving of the path, which the tea garden is drawn on as well

    FTroupe(FNightLandscape& Site,V Origin,double Yaw)
        :B(Site,Origin,Yaw),Ornate(FApp::CanEverRender()){}

    int Wall(V Foot,double Half,double Tall,V Out,bool Tidal);
    int Casement(V Foot,double Half,V Out,double Crown,std::initializer_list<double> Posts);
    void Parapet(int Id,V Foot,double Half,V Out,double Tall,const FPaint& Hue);
    int Rail(V Foot,double Half,V Out,int Support,double Tall=97.);
    void Slab(int Id,V Low,V High,const FPaint& Body);
    void Banister(int Stair,V Start,double Yaw,double Run,double Rise,std::initializer_list<double> Edges);
    void Plinth(V Start,double Yaw,double Run,double Rise,double Width,bool Near,bool Far);
    void Pole(int Id,V From,V To,double R,const FPaint& Hue,int Sides);
    void Upright(int Id,V Foot,double Half,double Tall,double Thick,double Strap);
    void Journal(int Id,V Foot,V Out);
    void Crank(int Id,V Foot,V Throw);
    void Windlass(int Id,V Heart);
    void WaveMill(int Id,V Foot);
    void Pew(int Id,V Foot);
    void Lamp(int Id,V Hook,double Cord,double R,uint32 Hue=0xff7434);
    void Silk(int Id,V Hoist,V Fly,double Broad,const FPaint& Hue);
    void Visage(FMesh& Mesh,V Heart,const FQuat& Lie,double W,double H,double Gape,
                const FPaint& Face,const FPaint& Brow,const FPaint& Cheek,const FMood& Mood,double Sway=0.);
    void Comber(int Id,const FBreaker& Fine,double W0,double W1,int Lanes,int Carved);
    void Billow(int Id,const FBreaker& Fine,int From,int To,double W0,double W1,int Lanes,int Carved);
    void Core(int Id,const FBreaker& Wave,TConstArrayView<FKeel> Keels,double W0,double W1);
    void Cutout(int Id,const FBreaker& Fine,double Scale,double W0,double W1);

    void Court();
    void House();
    void Platform();
    void Upstairs();
    void Persona();
    void Proscenium(int Beam);
    void GreatWave();
    void Galleries();
    void Boxes();
    void Approaches();
    void Gate();
    void Scenery();
    void Workshop();
    void Garlands();
    void Terraces();
    void Routes();
};

// A boarded wall, 30 thick. Foot is the middle of its base and Out is its public side.
int FTroupe::Wall(V Foot,double Half,double Tall,V Out,bool Tidal)
{
    const int Id=B.Panel(EPart::Timber);
    const FFace Fore(B,Id,Foot+Out*15.,Out),Aft(B,Id,Foot-Out*15.,-Out);
    B.Solid(Id,Foot+V(0,0,Tall*.5),Fore.Along.GetAbs()*Half+Out.GetAbs()*15.+V(0,0,Tall*.5),Vermilion);
    if(!Ornate)return Id;
    for(const FFace* F:{&Fore,&Aft})
    {
        F->Board(0,Tall-10.,Half,10.,4.,Plum);
        F->Board(0,7.,Half,7.,4.4,Plum);
        for(const int S:{-1,1})F->Board(S*(Half-8.),Tall*.5,8.,Tall*.5,5.,Plum);
    }
    Aft.Board(0,Tall*.5-2.,Half-16.,Tall*.5-18.,1.5,Honey);
    if(Tidal)Fore.Tide(Half-17.,14.,FMath::Min(46.,Half-17.));
    return Id;
}

// An upper wall, sill to header, with open lights between its posts. Foot is at ground level.
int FTroupe::Casement(V Foot,double Half,V Out,double Crown,std::initializer_list<double> Posts)
{
    const int Id=B.Panel(EPart::Timber);
    const FFace Fore(B,Id,Foot+Out*15.,Out),Aft(B,Id,Foot-Out*15.,-Out);
    auto Bar=[&](double U,double Low,double High,double Wide,const FPaint& Hue)
    {
        B.Solid(Id,Foot+Fore.Along*U+V(0,0,(Low+High)*.5),
                Fore.Along.GetAbs()*Wide+Out.GetAbs()*15.+V(0,0,(High-Low)*.5),Hue);
    };
    Bar(0,Joist,Loft+100.,Half,Malachite);
    Bar(0,Head,Crown,Half,Cinnabar);
    for(const double U:Posts)Bar(U,Loft+100.,Head,9.,Plum);
    if(!Ornate)return Id;
    Fore.Tide(Half-6.,Joist+8.,38.);
    Fore.Board(0,Loft+93.,Half,7.,5.,Plum);
    Aft.Board(0,Loft+93.,Half,7.,5.,Plum);
    Aft.Board(0,Loft+43.,Half-4.,43.,1.5,Honey);
    return Id;
}

// Closed boards under a broad handrail, so that what looks like cover is cover.
void FTroupe::Parapet(int Id,V Foot,double Half,V Out,double Tall,const FPaint& Hue)
{
    const FFace Fore(B,Id,Foot+Out*6.,Out);
    const V Long=Fore.Along.GetAbs()*Half,Deep=Out.GetAbs();
    // One collider reaches the top of the handrail, which overhangs it by 3 on each side.
    B.Block(Id,Foot+V(0,0,Tall*.5),Long+Deep*6.+V(0,0,Tall*.5));
    B.Box(Id,Foot+V(0,0,Tall*.5-2.5),Long+Deep*6.+V(0,0,Tall*.5-2.5),Hue);
    B.Box(Id,Foot+V(0,0,Tall-2.5),Long+Deep*9.+V(0,0,2.5),Plum);
    if(!Ornate || Half<50.)return;
    Fore.Tide(Half-3.,Tall-88.,31.);
    Fore.Board(0,Tall-16.,Half-3.,2.4,1.6,Gilt);
}
int FTroupe::Rail(V Foot,double Half,V Out,int Support,double Tall)
{
    const int Id=B.Panel(EPart::Timber);
    B.RestOn(Id,Support);
    Parapet(Id,Foot,Half,Out,Tall,Malachite);
    return Id;
}

// A floor between two corners. The body and the boards on it fill the collider exactly.
void FTroupe::Slab(int Id,V Low,V High,const FPaint& Body)
{
    const V Mid=(Low+High)*.5,Half=(High-Low)*.5;
    B.Block(Id,Mid,Half);
    B.Box(Id,Mid-V(0,0,2),Half-V(0,0,2),Body);
    B.Box(Id,V(Mid.X,Mid.Y,High.Z-2.),V(Half.X,Half.Y,2),Honey);
    if(!Ornate)return;
    const bool Lengthwise=Half.X>Half.Y;
    const double Wide=Lengthwise?Half.Y:Half.X;
    const V Run=B.Heading.RotateVector(Lengthwise?V(Half.X-1.,0,0):V(0,Half.Y-1.,0));
    const V Step=Lengthwise?V(0,1,0):V(1,0,0),Seam=B.Heading.RotateVector(Step);
    const int Count=FMath::RoundToInt32(Wide/28.);
    for(int K=1;K<Count;++K)
    {
        const V P=B.At(V(Mid.X,Mid.Y,High.Z+.3)+Step*FMath::Lerp(-Wide,Wide,double(K)/Count));
        Flat(B.Art(Id),P-Run-Seam,P+Run-Seam,P+Run+Seam,P-Run+Seam,Oak,V::UpVector);
    }
}

// Closed rails up a flight. Edges are their offsets from the middle of the stair.
void FTroupe::Banister(int Stair,V Start,double Yaw,double Run,double Rise,std::initializer_list<double> Edges)
{
    const int Id=B.Panel(EPart::Timber);
    B.RestOn(Id,Stair);
    const FQuat Turn(V::UpVector,Yaw),Lean=Turn*FQuat(V::RightVector,-atan2(Rise,Run));
    const double Grade=Rise/Run,Long=FMath::Sqrt(Run*Run+Rise*Rise),Cos=Run/Long;
    for(const double W:Edges)
    {
        auto Mark=[&](double U,double Z){return Start+Turn.RotateVector(V(U,W,U*Grade+Z));};
        // From 3 below the treads to 91 above. A square end leans back over the stair, so
        // the lower one starts far enough up to stay behind its newel.
        const V Mid=Mark(Run*.5,0)+Lean.GetAxisX()*20.+Lean.GetAxisZ()*(44.*Cos);
        B.Solid(Id,Mid,V(Long*.5-30.,5.,47.*Cos),Malachite,Lean);
        B.Box(Id,Mid+Lean.GetAxisZ()*(47.*Cos+1.5),V(Long*.5-30.,8.,2.5),Vermilion,Lean);
        for(const double U:{6.,Run-8.})
        {
            B.Solid(Id,Mark(U,50.),V(8,6,54),Plum,Turn);
            if(!Ornate)continue;
            // A gilt pearl on a turned neck. People pass it at arm's length.
            Boss(B.Art(Id),B.At(Mark(U,103.8)),B.Turn(Turn),{{5.6,0,Gilt},{5.8,1.6,Gilt},{4.3,3.4,Gilt},{7.3,6,Gilt},{8.9,10.1,Gilt},
                 {8.5,13.5,Gilt},{6.6,16.8,Gilt},{3.9,18.9,Gilt},{0,19.8,Gilt}},14);
        }
    }
}

// The foundation of a flight that stands in the open. It is planted on the earth and the
// stair does not depend on it. Its colliders keep just inside the boards: a sloping core
// under the treads, then steps behind that which stop 5 cm short of the stair.
void FTroupe::Plinth(V Start,double Yaw,double Run,double Rise,double Width,bool Near,bool Far)
{
    const int Id=B.Panel(EPart::Masonry);
    const FQuat Turn(V::UpVector,Yaw),Lean=Turn*FQuat(V::RightVector,-atan2(Rise,Run));
    const double Grade=Rise/Run,Long=FMath::Sqrt(Run*Run+Rise*Rise),Half=Width*.5-5.;
    auto Mark=[&](double U,double W,double Z){return Start+Turn.RotateVector(V(U,W,Z));};
    B.Block(Id,Mark(.46*Run,0,.46*Rise)-Lean.GetAxisZ()*60.,V(.4*Long,Half,40.),Lean);
    constexpr double Cuts[]={.36,.59,.79,.89,.985};
    for(int K=0;K<4;++K)
    {
        const double Tall=Cuts[K]*Rise-27.;
        B.Block(Id,Mark((Cuts[K]+Cuts[K+1])*.5*Run,0,Tall*.5),V((Cuts[K+1]-Cuts[K])*.5*Run,Half,Tall*.5),Turn);
    }
    if(!Ornate)return;
    auto& Mesh=B.Art(Id);
    auto At=[&](double U,double W,double Z){return B.At(Mark(U,W,Z));};
    const double End=.985*Run,High=Grade*End-14.,Side=Half+1.;
    const FQuat Pose=B.Turn(Turn);
    for(const int S:{-1,1})
    {
        const double W=S*Side;
        Flat(Mesh,At(22,W,0),At(End,W,0),At(End,W,High),At(22,W,2),Cinnabar,Pose.GetAxisY()*S);
        if(S<0?!Near:!Far)continue;
        // Scallops pile up as the stair climbs.
        const FFace F(B,Id,Mark(0,W,0),Turn.GetAxisY()*S);
        const double Sense=F.Along|Turn.GetAxisX();
        for(int R=0;R<5;++R)for(int K=0;K<8;++K)
        {
            const double U=88.+62.*K+31.*(R%2),Z=4.+46.*R;
            if(U+44.>End || Grade*(U-31.)-24.<Z+31. || Grade*U-24.<Z+44.)continue;
            F.Scallop(U*Sense,Z,44.,K%2!=0,(K+R)%2?Malachite:Jade,(K+R)%2?Mint:Malachite);
        }
    }
    Flat(Mesh,At(End,-Side,0),At(End,Side,0),At(End,Side,High),At(End,-Side,High),Cinnabar,Pose.GetAxisX());
    Flat(Mesh,At(22,-Side,2),At(End,-Side,High),At(End,Side,High),At(22,Side,2),Oak,V::UpVector);
}

// A rod or a cord with both of its ends let into something, so it needs none of its own.
void FTroupe::Pole(int Id,V From,V To,double R,const FPaint& Hue,int Sides)
{
    const V Run=B.Heading.RotateVector(To-From);
    B.Art(Id).Lathe(B.At(From),0,Run.Size(),R,R,Hue,Sides,0,UE_DOUBLE_TWO_PI,
                    FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal()));
}

// Every lantern hangs by a cord from timber of its own panel. Hook is inside that timber.
void FTroupe::Lamp(int Id,V Hook,double Cord,double R,uint32 Hue)
{
    if(!Ornate)return;
    const V Heart=Hook-V(0,0,Cord+1.2*R);
    Pole(Id,Hook,Heart+V(0,0,1.15*R),1.5,Plum,5);
    B.WorldWick(Id,B.At(Heart),R,Hue,8);
}

// A streamer, pinned at the hoist and freer towards the fly.
void FTroupe::Silk(int Id,V Hoist,V Fly,double Broad,const FPaint& Hue)
{
    if(!Ornate)return;
    auto& Mesh=B.Ribbon(Id);
    const int First=Mesh.P.Num();
    constexpr int Rows=9;
    const V Span=Fly-Hoist,Side=(V::UpVector^Span).GetSafeNormal();
    TArray<V> Grid;
    for(int I=0;I<Rows;++I)
    {
        const double S=double(I)/(Rows-1),Half=Broad*(1.-.8*S*S);
        const V P=Hoist+Span*S+Side*(9.*S*sin(S*9.));
        Grid.Add(B.At(P+V(0,0,Half)));
        Grid.Add(B.At(P-V(0,0,Half)));
    }
    Skin(Mesh,Grid,2,MakeArrayView(&Hue,1),B.Heading.RotateVector(Side));
    for(int I=First;I<Mesh.P.Num();++I)Mesh.UV[I].X=1.9*((I-First)/2)/(Rows-1.);
}

// A pressed paper face with a jaw that hangs open on its hinges by Gape. W and H are half
// sizes. Lie has X to one side, Y up and Z out. The pair on the beam is seen up close from
// the balcony. On a cloth mesh, Sway is how far the mask swings.
void FTroupe::Visage(FMesh& Mesh,V Heart,const FQuat& Lie,double W,double H,double Gape,
                     const FPaint& Face,const FPaint& Brow,const FPaint& Cheek,const FMood& Mood,double Sway)
{
    if(!Ornate)return;
    const int First=Mesh.P.Num();
    const bool Grand=W>50.,Close=Grand && Sway<=0.;
    // A count for the sign, for one of the pair overhead and for a small one.
    auto Per=[&](int Near,int High,int Small){return Close?Near:Grand?High:Small;};
    const V Zero=B.At(Heart);
    const FQuat Pose=B.Turn(Lie);
    // From here on, X and the swell of the paper are in shares of W, and T is in shares of H. The
    // crown and the chin are round. They all but close, as the swell is divided by this width.
    auto Wide=[](double T){return FMath::Pow(1.-FMath::Pow(FMath::Abs(T)*.9998,T>0.?2.8:2.3),T>0.?.5:.62);};
    auto Mound=[](double X,double Y,double HalfX,double HalfY)
    {
        return FMath::Square(FMath::Max(0.,1.-FMath::Square(X/HalfX)-FMath::Square(Y/HalfY)));
    };
    // Broad cheeks and a chin on a dome that falls away over the crown and under the chin. It has
    // no hollows that a facet could bridge, so a mark that stands a little proud of the form stands
    // proud of the facets as well.
    auto Swell=[&](double X,double T)
    {
        const double U=FMath::Clamp(X/Wide(T),-1.,1.),Rest=1.-U*U,Past=FMath::Clamp((FMath::Abs(T)-.82)/.18,0.,1.);
        return FMath::Sqrt(1.-.8*Past*Past)*
            (.36*FMath::Sqrt(Rest)*(1.-.35*T*T)+Rest*(.05*Mound(FMath::Abs(X)-.5,T+.1,.62,.55)+.04*Mound(X,T+.8,.6,.5)));
    };
    // The finer modelling is all in the light: eyes that lie deep under the brows, a ridge that runs
    // up from the nose, full cheeks and a muzzle.
    auto Shape=[&](double X,double T)
    {
        const double Side=FMath::Abs(X);
        return Swell(X,T)-.07*Mound(Side-.42,T-.24,.32,.24)+.05*Mound(Side-.42,T-.54,.38,.18)+.05*Mound(Side-.56,T+.08,.3,.26)
            +.04*Mound(X,T+.3,.5,.15)+.05*Mound(X,T-.22,.15,.38);
    };
    // Proud is in centimetres. The jaw takes along whatever is on it.
    auto On=[&](double X,double T,double Proud,bool Jaw=false)
    {
        return Zero+Pose.RotateVector(V(X*W,T*H-(Jaw?Gape:0.),W*Swell(X,T)+Proud));
    };
    // The way out of the paper, or of something on it that climbs by LeanX and LeanY.
    auto Lit=[&](double X,double T,double LeanX=0.,double LeanY=0.)
    {
        constexpr double Tiny=.01;
        T=FMath::Clamp(T,-.97,.97);
        X=FMath::Clamp(X,-.96*Wide(T),.96*Wide(T));
        LeanX+=(Shape(X+Tiny,T)-Shape(X-Tiny,T))/(2.*Tiny);
        LeanY+=(Shape(X,T+Tiny)-Shape(X,T-Tiny))/(2.*Tiny)*W/H;
        return Pose.RotateVector(V(-LeanX,-LeanY,1).GetSafeNormal());
    };
    // The mouth is cut along the smile and closes again at the hinges.
    auto Cut=[&](double X)
    {
        const double S=FMath::Min(1.,FMath::Abs(X)/.55);
        return .1*Mood.Smile*(S*S-.3)*FMath::Clamp(2.5*(.95-FMath::Abs(X)),0.,1.);
    };

    const int Across=Per(14,24,8),Spans=Per(10,14,6),Sides=Per(6,8,4);
    auto Column=[&](double Level,int J){return Wide(Level)*sin(UE_DOUBLE_HALF_PI*(2.*J/Across-1.));};
    TArray<FNotch> Grid;
    TArray<FCourse> Courses;
    for(const bool Jaw:{false,true})
    {
        const int Rows=Jaw?Per(5,7,4):Per(12,18,9);
        const double Hinged=Jaw?-.4:-.32,Far=Jaw?-1.:1.;
        Grid.Reset();
        Courses.Reset();
        // On the sign the paper is turned in along the cut, which shows how thick it is. Where the
        // cut comes down to the rim there is nothing to turn in, and the fold ends in the hinge.
        if(Close)
        {
            FCourse Fold{Across,0};
            for(int J=0;J<=Across;++J)
            {
                const double X=Column(Hinged,J),T=Hinged+Cut(X),Deep=W*FMath::Min(.035,Swell(X,T));
                if(Deep<.1)continue;
                Fold={FMath::Min(Fold.From,J),J};
                Grid.Add({On(X,T,-Deep,Jaw),Pose.GetAxisY()*-Far,FPaint(Face.Color*.6f,Face.Rough)});
            }
            Courses.Add(Fold);
        }
        for(int R=0;R<=Rows;++R)
        {
            for(int J=0;J<=Across;++J)
            {
                // Rows crowd over the crown and under the chin and columns towards the rim, so that the
                // outline turns a little at a time. The last row turns the edge of the paper back.
                const double Share=FMath::Min(1.,double(R)/(Rows-1));
                const double Level=sin(FMath::Lerp(asin(Hinged),UE_DOUBLE_HALF_PI*Far,Share));
                const double X=Column(Level,J),T=Level+(1.-Share)*Cut(X);
                FPaint Ground=Face;
                if(Grand && !Close)
                {
                    const double Rouge=Mound(FMath::Abs(X)-.53,T+.09,.44,.32);
                    Ground=Burnish(Tinted(Face,Cheek,.21*Rouge),1.07-.27*X*X-.12*T*T);
                }
                if(R<Rows)Grid.Add({On(X,T,0,Jaw),Lit(X,T),Ground});
                else Grid.Add({Zero+Pose.RotateVector(V(X*W,1.01*Far*H-(Jaw?Gape:0.),0)),Pose.GetAxisY()*Far,Ground});
            }
            Courses.Add({0,Across});
        }
        Relief(Mesh,Grid,Courses);
        // A lip is rolled round the cut.
        TArray<V> Lip;
        for(int J=0;J<=Spans;++J)
        {
            const double X=1.16*(double(J)/Spans-.5);
            Lip.Add(On(X,(Jaw?-.41:-.31)+Cut(X),.012*W,Jaw));
        }
        Limb(Mesh,Lip,[W,Jaw](double S){return W*Bulge(S,.014,Jaw?.055:.042,.014);},Sides,Cheek);
    }
    // It is dark inside the mouth, from hinge to hinge, and a row of teeth hangs from the upper lip.
    const int Dark=Grand?6:4,Teeth=Grand?6:4,Cusps=Grand?2:1;
    Grid.Reset();
    for(const bool Jaw:{false,true})for(int J=0;J<=Dark;++J)
    {
        const double X=1.76*(double(J)/Dark-.5),T=(Jaw?-.46:-.26)+Cut(X);
        Grid.Add({Zero+Pose.RotateVector(V(X*W,T*H-(Jaw?Gape:0.),W*FMath::Max(.02,Swell(X,T)-.17))),Lit(X,T),Soot});
    }
    Relief(Mesh,Grid,Dark+1);
    for(int I=0;I<Teeth;++I)
    {
        const double Broad=.68/Teeth,Mid=Broad*(I+.5)-.34;
        Grid.Reset();
        for(const bool Edge:{false,true})for(int K=-Cusps;K<=Cusps;++K)
        {
            // S runs from one side of the tooth to the other. Its foot is a soft arc.
            const double S=double(K)/Cusps,X=Mid+.47*S*Broad,T=(Edge?-.39+.02*S*S*S*S:-.27)+Cut(X);
            Grid.Add({On(X,T,-(.015+.03*S*S)*W),Lit(X,T,-.7*S,Edge?.4:0.),Spume});
        }
        Relief(Mesh,Grid,2*Cusps+1);
    }

    // What lies on the paper stands this far off it.
    const double Clear=.5+.006*W;
    for(const int S:{-1,1})
    {
        // The eyes are half moons. A scowl slants them, and a squint pushes up the lower lid.
        auto Eye=[&](double A,double Size)
        {
            const double X=Size*cos(A),Y=Size*sin(A)*.24*W/H;
            return FVector2D(S*.42+.24*X,.19+Y*(Y>0.?1.-.35*Mood.Squint:.3-.55*Mood.Squint)+.05*Mood.Scowl*S*X);
        };
        auto Put=[&](const FVector2D& P,double Proud,double A,double Climb,const FPaint& Hue)
        {
            Grid.Add({On(P.X,P.Y,Proud),Lit(P.X,P.Y,Climb*cos(A),Climb*sin(A)),Hue});
        };
        // A dark bowl, lit as if it were hollow. Its two lids meet in the corners of the eye.
        const int Bowl=Per(10,14,6),Lash=Per(24,32,16);
        Grid.Reset();
        Courses.Reset();
        for(int I=0;I<=Bowl;++I)
        {
            const bool Meet=I==0 || I==Bowl;
            for(const int E:{-1,1})
            {
                if(Meet && E>0)continue;
                const double A=E*I*UE_DOUBLE_PI/Bowl;
                Put(Eye(A,1.),Clear,A,.8,Soot);
            }
            Courses.Add({0,Meet?0:1});
        }
        Relief(Mesh,Grid,Courses);
        // A lid that rolls in to the bowl and out to the paper.
        Grid.Reset();
        for(int R=0;R<3;++R)for(int I=0;I<=Lash;++I)
        {
            constexpr double Reach[]={.9,1.08,1.3},Climb[]={1.,0.,-.9};
            const double A=I*UE_DOUBLE_TWO_PI/Lash,Proud=R==0?Clear+.012*W:R==1?Clear+.035*W:-.3;
            Put(Eye(A,Reach[R]),Proud,A,Climb[R],Brow);
        }
        Relief(Mesh,Grid,Lash+1);
        // The pupil lies along the paper and not along the hollow, which is only light.
        Cushion(Mesh,On(S*.42,.19,Clear+.6),Pose*FQuat(V(0,1,0),S*.17),.09*W,.03*W,.9,Gilt,0.,UE_DOUBLE_PI,Per(10,8,8));
        // The curl on each cheek is let into the paper and follows it round. A small one is flat
        // and rounded by its light, which pays for twice the steps.
        TArray<V> Curl,Out;
        TArray<double> Half;
        const int Turns=Per(36,36,18);
        for(int I=0;I<=Turns;++I)
        {
            const double T=Pace(I,Turns),A=(S>0?0.:UE_DOUBLE_PI)-9.*S*T,R=FMath::Lerp(.2,.03,T);
            const double X=S*.56+R*cos(A),Y=-.09+R*sin(A)*W/H;
            Curl.Add(On(X,Y,Clear-.3));
            Out.Add(Lit(X,Y));
            Half.Add(.055*W*Nib(T));
        }
        Inlay(Mesh,Curl,Out,Half,Cheek,!Grand);
        TArray<V> Arch;
        for(int I=0;I<=Spans;++I)
        {
            const double T=double(I)/Spans;
            Arch.Add(On(S*FMath::Lerp(.1,.74,T),.42+.17*sin(2.87*T)+Mood.Scowl*(.11*T-.07),.015*W));
        }
        Limb(Mesh,Arch,[W](double T){return W*Bulge(T,.034,.08,.016);},Sides,Brow);
        // The pin that the jaw hangs from.
        const double Hinge=S*.9*Wide(-.33),Pin=.085*W;
        const FQuat Stud=FRotationMatrix::MakeFromZX(Lit(Hinge,-.33),Pose.GetAxisY()).ToQuat();
        Boss(Mesh,On(Hinge,-.33,0),Stud,{{Pin,-.4*Pin,Gilt},{.82*Pin,.45*Pin,Gilt},{0.,.75*Pin,Gilt}},Per(14,12,8));
    }
    // The nose runs down out of the brow and rounds off in a ball between its wings. Rows crowd
    // round the ball, which closes underneath in a point.
    static constexpr double Bridge[]={0,.1,.25,.42,.6,.8,1};
    static constexpr double Wing[]={0,.085,.125,.11,.075,.055,.03},Ball[]={0,.075,.15,.155,.11,.06,0};
    Mould(Mesh,Per(12,12,5),Per(12,12,6),[&](double U,double S)
    {
        const double Up=FMath::Pow(U,1.5),A=UE_DOUBLE_PI*S;
        return On(Fair(Bridge,Wing,Up)*cos(A),-.15+.46*Up,W*(Fair(Bridge,Ball,Up)*sin(A)-.012));
    },Cheek,Pose.GetAxisZ(),true);
    // A half moon with a gilt heart is the mark of the house. The paper is convex, so a mark on its
    // tangent never dips into it.
    const FQuat Raised=FRotationMatrix::MakeFromZX(Lit(0,.7),Pose.GetAxisX()).ToQuat();
    Cushion(Mesh,On(0,.7,Clear),Raised,.2*W,.025*W,.8,Brow,0.,UE_DOUBLE_PI,Per(14,10,8));
    Cushion(Mesh,On(0,.7,Clear+.026*W+.3),Raised,.1*W,.02*W,.8,Gilt,0.,UE_DOUBLE_PI,Per(10,8,6));
    if(Sway<=0.)return;
    for(int I=First;I<Mesh.P.Num();++I)Mesh.UV[I].X=Sway*(.2+(Zero.Z+H-Mesh.P[I].Z)/(2.*H));
}

// A smaller wave, whole from its root to its lip. Crest and belly are one skin that folds over
// at the lip and is lit from the curves, so two of them that meet read as one. Carved has a bit
// for each end of its length that is on show. The other is sawn timber, seen once a neighbour
// has gone. This only draws. Its colliders come from Core or Cutout.
void FTroupe::Comber(int Id,const FBreaker& Fine,double W0,double W1,int Lanes,int Carved)
{
    if(!Ornate)return;
    auto& Mesh=B.Art(Id);
    const TArray<FRib> Ribs=Frames(Fine,0,Fine.Tip()/Grain,2);
    const int Tip=Fine.Tip()/Grain;
    const double Long=W1-W0,Girth=(Fine.Crest[Fine.Tip()/2]-Fine.Belly[Fine.Tip()/2]).Size();
    const V Along=B.Heading.RotateVector(Fine.Long());
    auto On=[&](const FRib& Rib,bool Top,double W,double Sink=0.)
    {
        const FVector2D P=(Top?Rib.Top:Rib.Foot)-(Top?Rib.TopOut:Rib.FootOut)*Sink;
        return B.At(Fine.Base+Fine.Aim(P+Fine.Drift(Rib.S,W))+Fine.Long()*W);
    };
    auto Lit=[&](const FRib& Rib,bool Top,double W)
    {
        const FVector2D Out=Top?Rib.TopOut:Rib.FootOut;
        const double Lean=Out|(Fine.Drift(Rib.S,W+.5)-Fine.Drift(Rib.S,W-.5));
        return B.Heading.RotateVector((Fine.Aim(Out)-Fine.Long()*Lean).GetSafeNormal());
    };
    // An end that shows is rounded over. That begins above the sawn root, and there is less of
    // it on a thin board and near the lip.
    auto Ease=[&](const FRib& Rib)
    {
        return FMath::Min(1.,Rib.S*Tip)*FMath::Min3(4.5,.14*Long,.25*(Rib.Top-Rib.Foot).Size());
    };
    // Such an end is up to four metres broad. It is lit as if it swelled a little from the belly to
    // the crest, and the rounded edge takes the light on from there.
    auto Planed=[&](const FRib& Rib,bool Top,double W,V Out){return (Out+Lit(Rib,Top,W)*.2).GetSafeNormal();};

    const V Root=B.Heading.RotateVector(Fine.Aim(Fine.Middle(0)-Fine.Middle(Fine.Tip())));
    Flat(Mesh,On(Ribs[0],true,W0),On(Ribs[0],true,W1),On(Ribs[0],false,W1),On(Ribs[0],false,W0),Oak,Root);
    TArray<FNotch> Grid;
    TArray<FCourse> Courses;
    auto Course=[&](const FRib& Rib,bool Top,bool Fold)
    {
        // The rounded edges spring from a corner of the root and run out in one of the lip. There
        // they have no width, and the row has no corner for them.
        const double Edge=Ease(Rib);
        const bool Fore=(Carved&1) && Edge>0.,Aft=(Carved&2) && Edge>0.;
        if(Fore)Grid.Add({On(Rib,Top,W0,Edge),Planed(Rib,Top,W0,-Along),Glaze(Top,Rib.S,0)});
        for(int J=0;J<=Lanes;++J)
        {
            const double W=FMath::Lerp(W0+(Fore?Edge:0.),W1-(Aft?Edge:0.),double(J)/Lanes);
            const V Out=Fold?(Lit(Rib,true,W)+Lit(Rib,false,W)).GetSafeNormal():Lit(Rib,Top,W);
            Grid.Add({On(Rib,Top,W),Out,Glaze(Top,Rib.S,J)});
        }
        if(Aft)Grid.Add({On(Rib,Top,W1,Edge),Planed(Rib,Top,W1,Along),Glaze(Top,Rib.S,Lanes)});
        Courses.Add({Fore?0:1,Lanes+(Aft?2:1)});
    };
    // Up over the crest, round the lip and back along the belly.
    for(int I=0;I<Ribs.Num();++I)Course(Ribs[I],true,I+1==Ribs.Num());
    for(int I=Ribs.Num()-2;I>=0;--I)Course(Ribs[I],false,false);
    Relief(Mesh,Grid,Courses);

    // An inlay that follows the ribs from the first station to Last and tapers off at both.
    auto Groove=[&](double Last,bool Slight,auto Where,auto Square,const FPaint& Hue)
    {
        TArray<V> Line,Out;
        TArray<double> Half;
        for(const FRib& Rib:Ribs)
        {
            const double Station=Rib.S*Tip;
            if(Station<.999 || Station>Last+.001)continue;
            Line.Add(Where(Rib));
            Out.Add(Square(Rib));
            Half.Add(.045*Girth*(1.-.8*Rib.S)*Taper(FMath::Min(Station-1.,Last-Station)));
        }
        if(Line.Num()>1)Inlay(Mesh,Line,Out,Half,Hue,Slight);
    };
    // Grooves wander up the timber. They stop before the lip begins to stray. Those on the belly
    // hang close over a balcony, so they are cut in full.
    for(const bool Top:{true,false})for(int K=0;K<Lanes/2;++K)
    {
        auto Wander=[&](const FRib& Rib){return FMath::Lerp(W0,W1,(K+.5)/(Lanes/2))+.022*Long*sin(Rib.S*Tip*.6+K*2.);};
        Groove(Tip-4.,Top,[&](const FRib& Rib){return On(Rib,Top,Wander(Rib));},
               [&](const FRib& Rib){return Lit(Rib,Top,Wander(Rib));},Top?(K%2?Jade:Mint):(K%2?Spume:Mint));
    }
    // The two ends of its length. A carved one is darker towards the belly. Crest and belly meet at
    // the lip, so an end comes to a point there.
    const FPaint Shaded(FMath::Lerp(Malachite.Color,Abyss.Color,.7f),Malachite.Rough);
    for(const int End:{0,1})
    {
        const bool Shown=((Carved>>End)&1)!=0;
        const double W=End?W1:W0;
        const V Out=End?Along:-Along;
        auto Rim=[&](const FRib& Rib,bool Top){return On(Rib,Top,W,Shown?Ease(Rib):0.);};
        Grid.Reset();
        Courses.Reset();
        for(const FRib& Rib:Ribs)
        {
            const bool Meet=Rib.Top==Rib.Foot;
            for(const bool Top:{true,false})
                if(Top || !Meet)Grid.Add({Rim(Rib,Top),Shown?Planed(Rib,Top,W,Out):Out,!Shown?Oak:Top?Malachite:Shaded});
            Courses.Add({0,Meet?0:1});
        }
        Relief(Mesh,Grid,Courses);
        if(!Shown)continue;
        const FPaint* Tones[]={&Mint,&Spume,&Jade};
        for(int K=0;K<3;++K)
            Groove(Tip-2.-K,Lanes>1 || Long<28.,[&](const FRib& Rib){return FMath::Lerp(Rim(Rib,false),Rim(Rib,true),.22+.27*K);},
                   [&](const FRib&){return Out;},*Tones[K]);
        // The eye of the wave, where it turns over: a dark dish in a rolled rim.
        const int Eye=Grain*FMath::RoundToInt32(.7*Tip);
        const FVector2D Through=Fine.Crest[Eye]-Fine.Belly[Eye];
        const V Heart=B.At(Fine.Base+Fine.Aim(Fine.Middle(Eye))+Fine.Long()*W);
        const double R=.36*Through.Size(),Size=FMath::Min(1.,R/30.);
        const bool Large=R>25.;   // on the gate and the roofs, and not on the small waves of the stage
        const FQuat Lie=FRotationMatrix::MakeFromXZ(B.Heading.RotateVector(Fine.Aim(Through)),Out).ToQuat();
        Boss(Mesh,Heart,Lie,{{1.2*R,-.4,Malachite},{1.15*R,3.6*Size,Malachite},{1.06*R,2.1*Size,Malachite},
             {1.06*R,2.1*Size,Abyss},{0.,2.7*Size,Abyss}},Large?28:18);
        // Those of the gate hang over the way in and wind in more steps.
        Scroll(Mesh,Heart+Out*(2.2*Size),Lie,R,.12*R,0.,End?9.:-9.,.15*R,.6*Size,Spume,!Large?22:Lanes>1?32:40);
    }

    // Foam: large pearls on the lip, small ones behind it and a tendril by every other one.
    const double Lobe=Fine.Lobe;
    const int Count=FMath::Max(1,FMath::RoundToInt32(Long/(1.5*Lobe)));
    const double Step=Long/Count;
    const FVector2D Fall=(Fine.Crest.Last()-Fine.Crest.Last(Grain)).GetSafeNormal(),Under=Fine.Normal(false,Fine.Tip());
    auto Spray=[&](int Station,double W,double Proud=0.){return B.At(Fine.At(true,Station*Grain,W,Proud));};
    for(int K=0;K<Count;++K)
    {
        constexpr double Sizes[]={1.16,.84,1.,.76};
        const double W=W0+(K+.5)*Step,Next=W+.5*Step,R=Lobe*Sizes[K%4];
        FoamBead(Mesh,Spray(Tip,W)-V(0,0,.25*R),V(R,R,.9*R),B.Heading,R>30.?20:16);
        // The small ones sit in the timber. The last one hangs out over its end and is whole.
        const V Square=B.Heading.RotateVector(Fine.Away(true,(Tip-2)*Grain,Next));
        FoamBead(Mesh,Spray(Tip-2,Next,.1*R),V(.55*R),FQuat::FindBetweenNormals(V::UpVector,Square),14,K+1<Count?2:0);
        if(K%2==0)continue;
        TArray<V> Line;
        for(int I=0;I<=10;++I)
        {
            const double A=I*.448,Q=Lobe*(.85-.06*I);
            Line.Add(Spray(Tip,W-.5*Step)+B.Heading.RotateVector(Fine.Aim(Under*(.85*Lobe-Q*cos(A))+Fall*(Q*sin(A)))));
        }
        Limb(Mesh,Line,[Lobe](double S){return Lobe*Bulge(S,.24,.16,.05);},5,Spume);
    }
}

// The same for the great wave, drawn in full. Crest and belly are one skin that folds over at
// the lip. Its light and its paint come from the curves and not from the facets, so the joints
// between its panels never show. From and To are stations of the plan, as they are for Core.
void FTroupe::Billow(int Id,const FBreaker& Fine,int From,int To,double W0,double W1,int Lanes,int Carved)
{
    if(!Ornate)return;
    auto& Mesh=B.Art(Id);
    const TArray<FRib> Ribs=Frames(Fine,From,To);
    const int Tip=Fine.Tip()/Grain;
    const bool Lip=To==Tip;
    const double Long=W1-W0,Girth=(Fine.Crest[Fine.Tip()/2]-Fine.Belly[Fine.Tip()/2]).Size();
    const V Along=B.Heading.RotateVector(Fine.Long());
    // The light lanes of the glaze stand up a little and the dark ones are hollow.
    auto Lane=[&](double W){return cos(UE_DOUBLE_PI*Lanes*(W-W0)/Long);};
    constexpr int Cuts=4;
    const int Staves=Cuts*Lanes;
    auto Flute=[&](const FRib& Rib,double W){return 3.*(1.-FMath::Pow(Rib.S,3.))*Lane(W);};
    auto On=[&](const FRib& Rib,bool Top,double W,double Proud=0.)
    {
        const FVector2D P=(Top?Rib.Top:Rib.Foot)+(Top?Rib.TopOut:Rib.FootOut)*(Flute(Rib,W)+Proud);
        return B.At(Fine.Base+Fine.Aim(P+Fine.Drift(Rib.S,W))+Fine.Long()*W);
    };
    // Square to the curve, then leaned along the wave by the flutes and by the straying lip.
    auto Lit=[&](const FRib& Rib,bool Top,double W)
    {
        const FVector2D Out=Top?Rib.TopOut:Rib.FootOut;
        const double Lean=(Out|(Fine.Drift(Rib.S,W+.5)-Fine.Drift(Rib.S,W-.5)))+Flute(Rib,W+.5)-Flute(Rib,W-.5);
        return B.Heading.RotateVector((Fine.Aim(Out)-Fine.Long()*Lean).GetSafeNormal());
    };
    // An end that shows is rounded over, and by less where the lip thins out.
    auto Ease=[](const FRib& Rib){return FMath::Min(4.5,.25*(Rib.Top-Rib.Foot).Size());};
    auto Stave=[&](const FRib& Rib,int J)
    {
        return FMath::Lerp(W0+(Carved&1?Ease(Rib):0.),W1-(Carved&2?Ease(Rib):0.),double(J)/Staves);
    };

    TArray<FNotch> Grid;
    TArray<FCourse> Courses;
    auto Course=[&](const FRib& Rib,bool Top,bool Fold)
    {
        // Turn goes from 0 on the face of the wave to 1 on the end that Side points to.
        auto Put=[&](double W,double Sink,double Turn,double Side)
        {
            V Out=Lit(Rib,Top,W);
            if(Fold)Out=(Out+Lit(Rib,!Top,W)).GetSafeNormal();
            Grid.Add({On(Rib,Top,W,-Sink),FMath::Lerp(Out,Along*Side,Turn).GetSafeNormal(),
                      Wash(Top,Rib.S,float(.99+.07*Lane(W)))});
        };
        // The rounded edges run out in the corners of the lip, so that row has none for them.
        const double Edge=Ease(Rib);
        const bool Fore=(Carved&1) && Edge>0.,Aft=(Carved&2) && Edge>0.;
        if(Fore)
        {
            Put(W0,Edge,1.,-1.);
            Put(W0+.293*Edge,.293*Edge,.5,-1.);
        }
        for(int J=0;J<=Staves;++J)Put(Stave(Rib,J),0.,0.,0.);
        if(Aft)
        {
            Put(W1-.293*Edge,.293*Edge,.5,1.);
            Put(W1,Edge,1.,1.);
        }
        Courses.Add({Fore?0:2,Staves+(Aft?4:2)});
    };
    if(Lip)
    {
        // Up over the crest, round the lip and back along the belly.
        for(int I=0;I<Ribs.Num();++I)Course(Ribs[I],true,I+1==Ribs.Num());
        for(int I=Ribs.Num()-2;I>=0;--I)Course(Ribs[I],false,false);
        Relief(Mesh,Grid,Courses);
    }
    else for(const bool Top:{true,false})
    {
        Grid.Reset();
        Courses.Reset();
        for(const FRib& Rib:Ribs)Course(Rib,Top,false);
        Relief(Mesh,Grid,Courses);
    }

    // An inlay that follows the ribs from the first station to Last and tapers off at both.
    auto Groove=[&](double Last,auto Where,auto Square,const FPaint& Hue)
    {
        TArray<V> Line,Out;
        TArray<double> Half;
        for(const FRib& Rib:Ribs)
        {
            const double Station=Rib.S*Tip;
            if(Station<.999 || Station>Last+.001)continue;
            Line.Add(Where(Rib));
            Out.Add(Square(Rib));
            Half.Add(.045*Girth*(1.-.8*Rib.S)*Taper(FMath::Min(Station-1.,Last-Station)));
        }
        if(Line.Num()>1)Inlay(Mesh,Line,Out,Half,Hue);
    };
    // Grooves wander up the hollows. They stop before the lip begins to stray.
    for(const bool Top:{true,false})for(int K=0;K<Lanes/2;++K)
    {
        auto Wander=[&](const FRib& Rib){return FMath::Lerp(W0,W1,(K+.5)/(Lanes/2))+.022*Long*sin(Rib.S*Tip*.6+K*2.);};
        Groove(Tip-4.,[&](const FRib& Rib){return On(Rib,Top,Wander(Rib));},
               [&](const FRib& Rib){return Lit(Rib,Top,Wander(Rib));},Top?(K%2?Jade:Mint):(K%2?Spume:Mint));
    }

    // Sawn timber, where the root and the curl part. It is seen once one of them has gone.
    const FVector2D Way=Ribs.Last().Top+Ribs.Last().Foot-Ribs[0].Top-Ribs[0].Foot;
    for(const bool Upper:{false,true})
    {
        if(Upper && Lip)continue;
        const FRib& Rib=Upper?Ribs.Last():Ribs[0];
        const FVector2D Through=Rib.Top-Rib.Foot,Square(-Through.Y,Through.X);
        const V Out=B.Heading.RotateVector(Fine.Aim(Square.GetSafeNormal()))*(((Square|Way)>0.)==Upper?1.:-1.);
        TArray<FNotch> Face;
        for(int J=0;J<=Staves;++J)for(const bool Top:{true,false})Face.Add({On(Rib,Top,Stave(Rib,J)),Out,Oak});
        Relief(Mesh,Face,2);
    }
    // The two ends of its length, carved where they show and sawn where they do not. They come to a
    // point at the lip.
    for(const int End:{0,1})
    {
        const bool Shown=((Carved>>End)&1)!=0;
        const double W=End?W1:W0;
        const V Out=End?Along:-Along;
        auto Rim=[&](const FRib& Rib,bool Top){return On(Rib,Top,W,Shown?-Ease(Rib):0.);};
        Grid.Reset();
        Courses.Reset();
        for(const FRib& Rib:Ribs)
        {
            const bool Meet=Rib.Top==Rib.Foot;
            for(const bool Top:{true,false})
                if(Top || !Meet)Grid.Add({Rim(Rib,Top),Out,Shown?Malachite:Oak});
            Courses.Add({0,Meet?0:1});
        }
        Relief(Mesh,Grid,Courses);
        if(!Shown)continue;
        const FPaint* Tones[]={&Mint,&Spume,&Jade};
        for(int K=0;K<3;++K)
            Groove(Tip-2.-K,[&](const FRib& Rib){return FMath::Lerp(Rim(Rib,false),Rim(Rib,true),.22+.27*K);},
                   [&](const FRib&){return Out;},*Tones[K]);
        // The eye of the wave, where it turns over: a dark dish in a rolled rim.
        const int Eye=FMath::RoundToInt32(.7*Tip);
        if(Eye<From || Eye>To)continue;
        const FVector2D High=Fine.Crest[Eye*Grain],Low=Fine.Belly[Eye*Grain];
        const V Heart=B.At(Fine.Base+Fine.Aim((High+Low)*.5)+Fine.Long()*W);
        const double R=.36*(High-Low).Size();
        const FQuat Lie=FRotationMatrix::MakeFromXZ(B.Heading.RotateVector(Fine.Aim(High-Low)),Out).ToQuat();
        Boss(Mesh,Heart,Lie,{{1.22*R,-.5,Malachite},{1.22*R,2.6,Malachite},{1.18*R,4.8,Malachite},{1.13*R,4.8,Malachite},
             {1.09*R,2.5,Malachite},{1.09*R,2.5,Abyss},{.6*R,2.9,Abyss},{0.,3.3,Abyss}},40);
        Scroll(Mesh,Heart+Out*2.6,Lie,R,.12*R,0.,End?9.:-9.,.15*R,.7,Spume,48);
    }
    if(!Lip)return;

    // The foam is one continuous roll of beaten ivory. Its fullness and
    // lean depend on position across the whole stage, so even the two ends
    // of neighbouring breakable panels flow together.
    const double Lobe=Fine.Lobe;
    auto Froth=[&](double Y,double A,double Full)
    {
        const double Broad=.63+.1*cos(Y*.053)+.113*sin(.086*Y+1.3);
        const double Tall=.62+.13*sin(Y*.061)+.07*cos(.096*Y);
        const double R=Full*Lobe*(1.+.08*sin(3.*A+.026*Y));
        return B.At(Fine.At(true,Fine.Tip(),Y)+V(Broad*R*cos(A),0.,Tall*R*sin(A)-4.+5.*sin(.05*Y)));
    };
    auto FoamColor=[](double,double W)
    {
        const double Up=sin(UE_DOUBLE_TWO_PI*(W-.5));
        return Tinted(Spume,Mint,.52*(1.-FMath::SmoothStep(-1.,.15,Up)));
    };
    Enamel(Mesh,84,24,[&](double U,double W)
    {
        return Froth(FMath::Lerp(W0,W1,U),UE_DOUBLE_TWO_PI*(W-.5),1.);
    },FoamColor,B.Heading.GetAxisX(),true);
    for(int K:{0,1})
    {
        const V Out=K?Along:-Along;
        Enamel(Mesh,2,24,[&](double U,double W)
        {
            return Froth(K?W1:W0,UE_DOUBLE_TWO_PI*(W-.5),U)-Out*(4.*(1.-U*U));
        },FoamColor,Out,true);
    }

    // Raised spray comes in unequal clusters. The trailing bubbles climb
    // the face of the wave instead of forming a second line of equal beads.
    const double Hand=W1>0.?1.:-1.,Middle=.5*(W0+W1);
    static constexpr double Pearl[][3]={{.085,.93,-.1},{.248,.72,.14},{.434,1.17,-.17},{.685,.86,.08},{.892,1.05,-.14}};
    for(int J=0;J<UE_ARRAY_COUNT(Pearl);++J)
    {
        const double Y=Middle+Hand*(Pearl[J][0]-.5)*Long+6.*sin(.02*W0+2.2*J);
        const double R=Pearl[J][1]*Lobe*(1.+.103*cos(.03*Y));
        const V Heart=Fine.At(true,Fine.Tip(),Y)+V(5.*cos(.019*Y),0.,Pearl[J][2]*R);
        FoamBead(Mesh,B.At(Heart),V(.95*R,1.1*R,.92*R),B.Heading,32);
        if(J%2)continue;
        const V Lift(Hand*5.+.57*R,(J==4?-1.:1.)*Hand*.74*R,.55*R);
        FoamBead(Mesh,B.At(Heart+Lift),V(.42*R),B.Heading,20);
    }

    // The spiral on the mask reappears at roof scale. Use the fine curve
    // itself to lay the brush stroke over the break of the wave.
    auto Surface=[&](double Station,double Y,double High)
    {
        const double Index=Grain*Station;
        const int I=FMath::Clamp(int(Index),0,Fine.Tip()-1);
        return B.At(FMath::Lerp(Fine.At(true,I,Y,High),Fine.At(true,I+1,Y,High),Index-I));
    };
    auto CrestLine=[](double T)
    {
        if(T<0.)return FVector2D(650.*T,-65.+57.*T+47.*FMath::Square(sin(9.8*T)));
        const double A=10.*T,R=65.-57.*T;
        return FVector2D(R*sin(A),-R*cos(A));
    };
    Enamel(Mesh,96,12,[&](double U,double W)
    {
        const double T=1.31*U-.31;
        const FVector2D Run=(CrestLine(T+.0005)-CrestLine(T-.0005)).GetSafeNormal();
        const double Size=(14.-10.*T)*FMath::Sqrt(FMath::Clamp(14.*U,0.,1.))*FMath::Clamp(16.*(1.-U),0.,1.);
        const double A=UE_DOUBLE_PI*(W-.5);
        const FVector2D P=CrestLine(T)+FVector2D(-Run.Y,Run.X)*(Size*sin(A));
        return Surface(20.-P.Y/79.,Middle+Hand*(18.+P.X),1.7+Size*(.78*cos(A)-.28));
    },[](double U,double W)
    {
        const double Depth=FMath::Square(2.*W-1.);
        return Tinted(Spume,Jade,.62*Depth+.16*(1.-U));
    },B.Heading.GetAxisX());
    for(int J=0;J<4;++J)
    {
        const double Y=Middle+Hand*(105.+31.*J);
        const double R=(25.-5.*J)*(1.+.11*cos(.027*Y));
        const double Station=19.59+.19*J+.12*cos(.03*Y);
        FoamBead(Mesh,Surface(Station,Y,.25*R),V(R),B.Heading,24);
    }
}

// Oriented boxes along the heart of a wave. The curl is thick, so four or five are plenty.
void FTroupe::Core(int Id,const FBreaker& Wave,TConstArrayView<FKeel> Keels,double W0,double W1)
{
    for(const FKeel& K:Keels)
    {
        const FVector2D Run=Wave.Middle(K.To)-Wave.Middle(K.From);
        // Halfway between the chord and the curve that it cuts across.
        const FVector2D Heart=(Wave.Middle(K.From)+Wave.Middle(K.To))*.25+Wave.Middle((K.From+K.To)/2)*.5;
        B.Block(Id,Wave.Base+Wave.Aim(Heart)+Wave.Long()*((W0+W1)*.5),V(Run.Size()*.5+6.,(W1-W0)*.5,K.Half),
                FRotationMatrix::MakeFromXZ(Wave.Aim(Run),V::UpVector).ToQuat());
    }
}

// A wave sawn from board to the pattern of the gate, with foam along its back.
void FTroupe::Cutout(int Id,const FBreaker& Fine,double Scale,double W0,double W1)
{
    const double Mid=(W0+W1)*.5,Half=(W1-W0)*.5;
    Comber(Id,Fine,W0,W1,1,3);
    for(const FBulk& K:GateBulk)
        B.Block(Id,Fine.Base+Fine.Aim(FVector2D(K.X,K.Z)*Scale)+Fine.Long()*Mid,V(Half,K.HalfX*Scale,K.HalfZ*Scale));
    if(!Ornate)return;
    for(int I=6;I*Grain<Fine.Tip();I+=2)
    {
        // Each bead stands on the crest, a fifth of the way in. One that is narrower than its
        // board has the whole lower half inside it.
        const double R=Fine.Lobe*(I%4?.72:.95);
        const FQuat Perch=B.Turn(FRotationMatrix::MakeFromXZ(Fine.Long(),Fine.Away(true,I*Grain,Mid)).ToQuat());
        FoamBead(B.Art(Id),B.At(Fine.At(true,I*Grain,Mid,-.2*R)),V(R*.8,R,R),Perch,16,.8*R<Half-1.?4:1);
    }
}

// ---- The building, from the ground up -----------------------------------------------------

// Flat paint on the earth. A whirlpool fills the court and can be picked out from a glider.
// Its tones are soft and close in value, so that anyone standing on it reads first.
void FTroupe::Court()
{
    const int Pool=B.Paving(),Path=B.Paving();
    Fields=Path;
    if(!Ornate)return;
    auto& Mesh=B.Art(Pool);
    auto Ring=[&](double Outer,double Inner,const FPaint& Hue)
    {
        Mesh.Lathe(B.At(V(386,0,1.6)),0,0,Outer,Inner,Hue,56,0,UE_DOUBLE_TWO_PI);
    };
    Ring(498,470,Terracotta);
    Ring(470,92,Sand);
    Ring(92,78,Terracotta);
    Ring(78,0,Verdigris);
    for(int K=0;K<5;++K)
    {
        const double A=K*UE_DOUBLE_TWO_PI/5.;
        Whorl(Mesh,B.At(V(386,0,2.6)),B.Heading,430,104,A,3.6,38,Verdigris,24);
        Mesh.Lathe(B.At(V(386.+430.*cos(A),430.*sin(A),2.6)),0,0,38,0,Verdigris,24,0,UE_DOUBLE_TWO_PI);
    }
    for(int K=0;K<7;++K)
        B.Box(Path,V(965.+104.*K,K?(K%2?13.:-13.):0.,.9),V(48,K?146.-4.*(K%3):196.,1.1),K%3==1?Terracotta:Sand);
}

// Everything that stands on the earth behind the court and carries the floors above.
void FTroupe::House()
{
    const V Rear(-1,0,0);
    RearWall[0]=Wall(V(-1275,-555,0),305,Joist,Rear,true);
    RearWall[1]=Wall(V(-1275,65,0),315,Joist,Rear,true);
    RearWall[2]=Wall(V(-1275,720,0),140,Joist,Rear,true);
    StageDoor=Wall(V(-1275,480,255),100,95,Rear,false);
    for(const int Jamb:{RearWall[1],RearWall[2]})
    {
        B.RestOn(StageDoor,Jamb);
        if(!Ornate)continue;
        const double Y=Jamb==RearWall[1]?352.:608.;
        B.Rod(Jamb,V(-1284,Y,268),V(-1338,Y,268),3,Plum,5);
        Lamp(Jamb,V(-1333,Y,268),6,15);
    }
    for(int K=0;K<2;++K)
    {
        const double S=K?1.:-1.;
        SideWall[K]=Wall(V(-1030,S*845,0),230,Joist,V(0,S,0),true);
        WingWall[K]=Wall(V(-563,S*845,0),237,Joist,V(0,S,0),true);
        EndWall[K]=Wall(V(885,S*675,0),155,Joist,V(1,0,0),true);

        Mast[K]=B.Panel(EPart::Timber,340);
        B.Solid(Mast[K],V(-300,S*845,700),V(26,26,700),Cinnabar);
        B.Solid(Mast[K],V(-300,S*845,32),V(33,33,32),Plum);
        for(const double Z:{69.,336.,664.,1010.,1344.})B.Box(Mast[K],V(-300,S*845,Z),V(29,29,5),Gilt);

        FrontPost[K]=B.Panel(EPart::Timber,220);
        B.Solid(FrontPost[K],V(-318,S*498,175),V(18,18,175),Cinnabar);
        B.Box(FrontPost[K],V(-318,S*498,300),V(20,20,5),Gilt);
        BackPost[K]=B.Panel(EPart::Timber,200);
        B.Solid(BackPost[K],V(-1047,K?330:-380,175),V(13,13,175),Plum);

        // Half of the backdrop, with half of the jaw on it. The mouth between is 210 wide.
        Backdrop[K]=B.Panel(EPart::Timber,230);
        B.Solid(Backdrop[K],V(-815,S*292.5,175),V(15,187.5,175),Abyss);
        B.Solid(Backdrop[K],V(-785,S*133,142.5),V(15,27,47.5),Paper);
        B.Solid(Backdrop[K],V(-785,S*155,270),V(15,49,80),Paper);
        if(!Ornate)continue;
        const FFace Sea(B,Backdrop[K],V(-800,0,0),V(1,0,0)),Back(B,Backdrop[K],V(-830,S*292.5,0),Rear);
        Sea.Tide(120,Stage+68.,44,S*352);
        Sea.Tide(126,Stage+2.,60,S*352);
        if(K)
        {
            Sea.Coin(404,288,37,2.,Gilt,24);
            Sea.Coin(392,296,31,2.8,Abyss,24);
        }
        else for(const FVector2D& Spot:{FVector2D(-436,304),FVector2D(-404,262),FVector2D(-372,312),FVector2D(-448,240)})
            Sea.Star(Spot.X,Spot.Y,7.,.4,Gilt);
        Back.Board(0,175,184,168,1.5,Honey);
        for(const double Z:{60.,290.})Back.Board(0,Z,184,9,4.,Plum);
    }
}

// The stage, its three flights of steps and the way up behind it.
void FTroupe::Platform()
{
    Apron=B.Panel(EPart::Floor,280);
    Slab(Apron,V(-800,-160,0),V(-180,160,Stage),Malachite);
    Slab(Apron,V(-834,-105,0),V(-800,105,Stage),Malachite);
    for(int K=0;K<2;++K)
    {
        const double S=K?1.:-1.;
        Boards[K]=B.Panel(EPart::Floor,240);
        Slab(Boards[K],V(-800,K?160:-480,0),V(-300,K?480:-160,Stage),Malachite);
        // Each flight runs 4 cm on below the edge above it, to leave no crack at the lip.
        B.Stairs(V(-160,S*320,0),UE_DOUBLE_PI,144,Stage,320,Honey,Cinnabar);
        if(Ornate)Whorl(B.Art(Boards[K]),B.At(V(-540,S*320,Stage+1.1)),B.Heading,118,16,K?0.:UE_DOUBLE_PI,-9.*S,9,Verdigris,44);
    }
    B.Stairs(V(-974,0,0),0,144,Stage,210,Honey,Cinnabar);
    if(Ornate)
    {
        // The mask puts out its tongue: a carpet from the mouth, down over the front.
        auto& Mesh=B.Art(Apron);
        // A continuous weave over the floorboards and rolled nosing, down
        // to the scalloped tongue. The dark central fold runs all the way.
        auto Runner=[&](double U,double W)
        {
            const double S=2.*W-1.,Across=FMath::Min(1.,U/.7);
            const double Y=S*(64.+20.*Across),Wave=cos(4.*UE_DOUBLE_PI*S);
            const double Lift=1.6+.48*Wave-.38*FMath::Exp(-76.*S*S);
            if(U<=.7)return B.At(V(FMath::Lerp(-834.,-181.,Across),Y,Stage+Lift));
            if(U<=.8)
            {
                const double A=UE_DOUBLE_HALF_PI*(U-.7)/.1;
                return B.At(V(-181.+12.5*sin(A),Y,Stage+Lift-7.5*(1.-cos(A))));
            }
            const double Drop=5.*(U-.8),Length=15.+58.*FMath::Sqrt(FMath::Max(0.,1.-S*S));
            return B.At(V(-168.5+Drop*(1.6+1.45*Wave),Y,Stage+Lift-7.5-Drop*Length));
        };
        Enamel(Mesh,40,48,Runner,[](double U,double W)
        {
            const double S=FMath::Abs(2.*W-1.);
            const FPaint Red=Tinted(Vermilion,Cinnabar,.86*FMath::Exp(-128.*S*S));
            return Burnish(S>.89 && S<.96?Gilt:S>.97?Plum:Red,.94+.085*cos(4.*UE_DOUBLE_PI*S)-.12*U);
        },V::UpVector);
        TArray<V> Hem;
        for(int I=0;I<=48;++I)Hem.Add(Runner(1.,I/48.));
        Limb(Mesh,Hem,[](double){return 2.4;},8,Gilt);
        const FFace Front(B,Apron,V(-180,0,0),V(1,0,0));
        Front.Tide(156,4,40);
        for(double S:{-1.,1.})
        {
            Front.Star(S*123.,65.,14.,.8,Gilt);
            Front.Coin(S*101.,64.,3.,1.,Spume);
            Front.Coin(S*145.,64.,3.,1.,Spume);
        }
    }

    // The backstage stair climbs along the rear wall over a chest of costume drawers. The
    // chest stands on the earth and stops short of the stair, which has its own footing.
    const V Foot(-1160,-430,0);
    const int Climb=B.Stairs(Foot,UE_DOUBLE_HALF_PI,504,Loft,190,Honey,Cinnabar);
    Banister(Climb,Foot,UE_DOUBLE_HALF_PI,504,Loft,{-89.});
    const int Drawers=B.Panel(EPart::Timber);
    const FFace Doors(B,Drawers,V(-1080,0,0),V(1,0,0));
    constexpr double Bins[][3]={{-310,-200,56},{-200,-60,126},{-60,68,226}};
    for(const auto& Bin:Bins)
    {
        const double Mid=(Bin[0]+Bin[1])*.5,Half=(Bin[1]-Bin[0])*.5,Tall=Bin[2];
        B.Solid(Drawers,V(-1165,Mid,Tall*.5),V(85,Half,Tall*.5),Oak);
        for(int E=-1;Ornate && E<2;E+=2)
        {
            Doors.Board(Mid+E*Half*.48,Tall*.5,Half*.42,Tall*.5-8.,2.,E<0?Vermilion:Malachite);
            Doors.Stud(Mid+E*Half*.17,Tall*.5,4.,2.4,Gilt);
        }
    }
}

// The fly loft, the galleries beside the stage and the walls that carry the great wave.
// Slabs are let 10 cm into the walls that bear them.
void FTroupe::Upstairs()
{
    // Carry the opening past the foot of the stair. The short extension
    // gives a following camera the same headroom as the player on the rise.
    constexpr double Well=-506.;
    constexpr double Bays[][4]={{-1060,-812,-840,74},{-1060,-812,74,840},{-1270,-1060,70,840},{-1270,-1060,-840,Well}};
    for(int K=0;K<4;++K)
    {
        LoftFloor[K]=B.Panel(EPart::Floor);
        Slab(LoftFloor[K],V(Bays[K][0],Bays[K][2],Joist),V(Bays[K][1],Bays[K][3],Loft),Oak);
    }
    for(int K=0;K<2;++K)for(const int Below:{Backdrop[K],BackPost[K],SideWall[K]})B.RestOn(LoftFloor[K],Below);
    for(const int Below:{RearWall[1],RearWall[2],SideWall[1]})B.RestOn(LoftFloor[2],Below);
    for(const int Below:{RearWall[0],SideWall[0]})B.RestOn(LoftFloor[3],Below);

    for(int K=0;K<2;++K)
    {
        const double S=K?1.:-1.;
        SideGallery[K]=B.Panel(EPart::Floor);
        Slab(SideGallery[K],V(-812,K?480:-840,Joist),V(-300,K?840:-480,Loft),Oak);
        for(const int Below:{WingWall[K],FrontPost[K]})B.RestOn(SideGallery[K],Below);
        // The rail stops at X -500. From there to the front it is a hop down to the stage.
        Rail(V(-656,S*488,Loft),156,V(0,-S,0),SideGallery[K]);
        Rail(V(-821,S*351,Loft),129,V(1,0,0),LoftFloor[K]);
        Rail(V(-563,S*837,Joist),237,V(0,S,0),WingWall[K],117);

        UpperRear[K]=Casement(V(-1275,S*430,0),430,V(-1,0,0),680,{-421.,-140.,140.,421.});
        B.RestOn(UpperRear[K],RearWall[1]);
        B.RestOn(UpperRear[K],RearWall[K?2:0]);
        if(K)B.RestOn(UpperRear[K],StageDoor);
        // A tall post takes the wave where it has climbed away from the side wall.
        UpperSide[K]=Casement(V(-1030,S*845,0),230,V(0,S,0),664,{-221.,0.,221.});
        B.Solid(UpperSide[K],V(-815,S*845,774),V(10,15,110),Plum);
        B.RestOn(UpperSide[K],SideWall[K]);
    }
    // Round the stairwell.
    Rail(V(-1053,(Well+70.)*.5,Loft),(70.-Well)*.5,V(-1,0,0),LoftFloor[0]);
    Rail(V(-1160,Well-7.,Loft),100,V(0,1,0),LoftFloor[3]);
    // Backstage is under a solid floor, so it has a light of its own.
    Lamp(LoftFloor[1],V(-960,400,354),14,17);
}

// The backdrop is one giant paper face, a kindly spirit of the sea. Its eyes are openings
// in the loft wall and its mouth is the stage door.
void FTroupe::Persona()
{
    const int Id=B.Panel(EPart::Timber,240);
    for(const int Below:Backdrop)B.RestOn(Id,Below);
    // Boards behind the paper, just inside its outline. They leave each eye 94 by 54.
    auto Plank=[&](double Y,double Low,double High,double Wide)
    {
        B.Solid(Id,V(-802,Y,(Low+High)*.5),V(28,Wide,(High-Low)*.5),Oak);
    };
    Plank(0,Joist,480,220);
    Plank(0,480,534,38);
    for(const int S:{-1,1})Plank(S*181.,480,534,49);
    Plank(0,534,690,206);
    Plank(0,690,784,148);
    Plank(0,784,836,78);
    if(!Ornate)return;

    // Half of the outline by height, from the hinge up to where the crown rounds over.
    static constexpr double Level[]={350,392,436,480,507,534,585,640,695,745,790,826,850};
    static constexpr double Reach[]={222,232,238,240,240,239,234,224,207,182,146,102,58};
    constexpr double Crown=864.79;
    auto Width=[](double Z)
    {
        return Z<850.?Fair(Level,Reach,Z):FMath::Sqrt(FMath::Max(0.,14670.-FMath::Square(Z-743.67)));
    };
    // From 1 in its middle down to 0 at its edge.
    auto Mound=[](double Y,double Z,double HalfY,double HalfZ)
    {
        return FMath::Square(FMath::Max(0.,1.-FMath::Square(Y/HalfY)-FMath::Square(Z/HalfZ)));
    };
    // How far the paper swells out from the boards. The cheeks are full, the eyes lie in hollows
    // below their brows and the bridge of the nose runs up between them.
    auto Swell=[&](double Y,double Z)
    {
        const double U=Y/(1.02*FMath::Max(1.,Width(Z))),Side=FMath::Abs(Y);
        const double Dome=FMath::Sqrt(1.-FMath::Square(FMath::Clamp((Z-740.)/(Crown-740.),0.,1.)));
        return 4.+42.*FMath::Sqrt(FMath::Max(0.,1.-U*U))*(.35+.65*sin(UE_DOUBLE_PI*(Z-250.)/630.))*Dome
            +13.*Mound(Side-152.,Z-421.,91.,74.)-8.*Mound(Side-85.,Z-507.,87.,68.)
            +6.*Mound(Side-118.,Z-598.,118.,46.)+8.*Mound(Y,Z-500.,32.,92.)
            +3.*Mound(Y,Z-385.,108.,49.);
    };
    const FFace Face(B,Id,V(-774,0,0),V(1,0,0));   // U is Y
    auto On=[&](double Y,double Z,double Proud){return B.At(Face.At(Y,Z,Swell(Y,Z)+Proud));};
    // The way out of the paper, or of something on it that climbs by LeanY and LeanZ.
    auto Lit=[&](double Y,double Z,double LeanY=0.,double LeanZ=0.)
    {
        LeanY+=Swell(Y+.5,Z)-Swell(Y-.5,Z);
        LeanZ+=Swell(Y,Z+.5)-Swell(Y,Z-.5);
        return B.Heading.RotateVector((Face.Out-Face.Along*LeanY-V(0,0,LeanZ)).GetSafeNormal());
    };
    const V Ahead=B.Heading.GetAxisX();
    auto& Mesh=B.Art(Id);
    // Rows crowd towards the crown. Columns keep to the corners and the middle of an eye and then
    // crowd towards the rim. The last two on each side turn the edge back to the boards.
    static constexpr double Stand[]={350,352.4,362,378,396,416,438,460,480,507,534,552,574,600,630,662,694,724,752,777,799,818,
                                     834,847,856,861.6,864.2};
    constexpr int Rim=36,Half=Rim+2,Rows=2*(UE_ARRAY_COUNT(Stand)-1);
    TArray<FNotch> Grid;
    Grid.Reserve((Rows+1)*(2*Half+1));
    for(int R=0;R<=Rows;++R)
    {
        const double Z=R%2?.5*(Stand[R/2]+Stand[R/2+1]):Stand[R/2];
        const bool Foot=Z<351.;   // tucked in a little, to round the lower edge
        const double Wide=Width(Z),Fall=Width(Z-.25)-Width(Z+.25);
        for(int J=-Half;J<=Half;++J)
        {
            const int K=FMath::Abs(J),Near=FMath::Min(K,18);
            const double S=J<0?-1.:1.,Slot=Near<=6?38.*Near/6.:38.+94.*(Near-6)/12.;
            const double Inner=FMath::Min(Slot,Wide*Near/24.);
            if(K<=Rim)
            {
                const double Y=S*(K<=18?Inner:FMath::Lerp(Inner,Wide,sin(UE_DOUBLE_HALF_PI*(K-18)/(Rim-18))));
                // The paper has a warm ground, brushed rouge on the cheeks and cool
                // shadow in the hollows. The varnish thins along the returned edge.
                const double Side=FMath::Abs(Y),Edge=FMath::Pow(Side/Wide,7.);
                const double Blush=Mound(Side-155.,Z-420.,104.,84.),Socket=Mound(Side-86.,Z-515.,114.,93.);
                FPaint Hue=Tinted(Paper,Spume,.27+.26*Mound(Y,Z-664.,168.,212.));
                Hue=Tinted(Tinted(Hue,Vermilion,.31*Blush),Plum,.56*Socket);
                Hue=Tinted(Hue,Honey,.36*Edge+.28*Mound(Y,Z-370.,140.,50.));
                Grid.Add({On(Y,Z,Foot?-1.8:0.),Lit(Y,Z,0.,Foot?1.2:0.),Burnish(Hue,Foot?.66:1.03-.24*Edge)});
                continue;
            }
            const bool Back=K==Half;
            const V Away=(Face.Along*S+V(0,0,2.*Fall)).GetSafeNormal();
            Grid.Add({B.At(Face.At(S*Wide,Z,Back?-1.:.5*Swell(Wide,Z))+Away*(Back?.8:1.4)),
                      B.Heading.RotateVector((Away+Face.Out*(Back?0.:.5)).GetSafeNormal()),Back?Cinnabar:Honey});
        }
    }
    Relief(Mesh,Grid,2*Half+1,[](int Row,int Cell)
    {
        return Row>=16 && Row<20 && ((Cell>=Half-18 && Cell<Half-6) || (Cell>=Half+6 && Cell<Half+18));
    });
    // At the top of the crown both sides meet. One corner closes the paper there, and two behind
    // it carry the turned edge across.
    const int Peak=Mesh.P.Num(),Brim=Peak-2*Half-1;
    Mesh.Vertex(On(0,Crown,0),Lit(0,Crown),Paper);
    Mesh.Vertex(B.At(Face.At(0,Crown+1.4,.5*Swell(0,Crown))),(V::UpVector+Ahead*.5).GetSafeNormal(),Paper);
    Mesh.Vertex(B.At(Face.At(0,Crown+.8,-1.)),V::UpVector,Paper);
    auto Over=[&](int J){return Peak+FMath::Max(0,FMath::Abs(J-Half)-Rim);};
    for(int J=0;J<2*Half;++J)
    {
        const int Here=Over(J),Next=Over(J+1);
        PaintedFace(Mesh,Brim+J,Next,Brim+J+1);
        if(Here!=Next)PaintedFace(Mesh,Brim+J,Here,Next);
    }
    // Underneath, the paper is closed off in the dark.
    const V Plane=B.At(V(-774,0,0));
    TArray<FNotch> Sole;
    for(int J=1;J<2*Half;++J)
    {
        const V P=Grid[J].Spot;
        Sole.Add({P,-V::UpVector,Soot});
        Sole.Add({P-Ahead*((P-Plane)|Ahead),-V::UpVector,Soot});
    }
    Relief(Mesh,Sole,2);
    for(const int S:{-1,1})
    {
        // Keep the amber lights the full size of the old openings. A polar
        // superellipse spaces the cuts evenly across the long, almost straight
        // parts of the lid as well as through the round of each corner.
        constexpr int Orbit=88;
        auto Pupil=[](double A)
        {
            const double X=cos(A),Y=sin(A);
            const double R=1./FMath::Pow(FMath::Pow(X,6.)+FMath::Pow(Y,6.),1./6.);
            return FVector2D(46.3*R*X,26.3*R*Y);
        };
        Enamel(Mesh,10,Orbit,[&](double U,double W)
        {
            const double A=UE_DOUBLE_TWO_PI*W,X=cos(A),Y=sin(A);
            const double R=1./FMath::Max(FMath::Abs(X),FMath::Abs(Y));
            const FVector2D P=FMath::Lerp(FVector2D(46.5*R*X,26.5*R*Y),Pupil(A),FMath::Pow(U,18.));
            const double Across=S*(85.+P.X),Up=507.+P.Y;
            return B.At(Face.At(Across,Up,FMath::Lerp(-55.5,Swell(Across,Up)+1.7,U)));
        },[](double U,double W)
        {
            const double Hot=FMath::SmoothStep(0.,.4,U);
            return Burnish(Tinted(Gilt,Amber,.35+.65*Hot),.72+.29*Hot-.15*sin(UE_DOUBLE_TWO_PI*W));
        },B.Heading.RotateVector(Face.Along*S),true);

        // The first roll catches the light inside the opening. Its black
        // lacquer sweeps up at the temple and ends in a slim jade outline.
        Enamel(Mesh,16,Orbit,[&](double U,double W)
        {
            const double A=UE_DOUBLE_TWO_PI*W,X=cos(A),Y=sin(A),Wing=FMath::Max(0.,X);
            const FVector2D Hem((70.+7.*Wing)*X,48.*Y+7.*Wing*Wing*Wing);
            const FVector2D P=FMath::Lerp(Pupil(A),Hem,U);
            static constexpr double Course[]={0.,.09,.24,.48,.68,.82,.92,1.};
            static constexpr double High[]={1.7,5.2,7.1,7.6,6.1,4.2,3.1,-1.3};
            const double Rise=Fair(Course,High,U)+sin(UE_DOUBLE_PI*U)*Y*1.6;
            return On(S*(85.+P.X),507.+P.Y,Rise);
        },[](double U,double W)
        {
            const double Up=sin(UE_DOUBLE_TWO_PI*W);
            if(U<=.0625)return Burnish(Gilt,.82-.2*Up);
            if(U>=.875)return Burnish(Malachite,U>.95?.49:.85+.18*Up);
            return Burnish(Tinted(Soot,Plum,.46*(1.-Up)),.74+.39*sin(UE_DOUBLE_PI*U));
        },Ahead,true);

        // A wave in the brow. Each blade tapers to the paper at both ends,
        // with a stripe of mint along its back and warm gold underneath.
        auto Arch=[S](double U){return 569.+54.*sin(2.33*U)+S*2.4*U;};
        auto Breadth=[](double U)
        {
            const double Wave=FMath::Max(0.,sin(UE_DOUBLE_PI*U));
            return FMath::Sqrt(Wave)*(12.5+8.2*Wave);
        };
        Enamel(Mesh,44,16,[&](double U,double W)
        {
            const double R=Breadth(U),A=UE_DOUBLE_PI*(W-.5);
            return On(S*(20.+198.*U),Arch(U)+R*sin(A),R*(.96*cos(A)-.075));
        },[](double U,double W)
        {
            const double Light=.72+.35*sin(UE_DOUBLE_PI*U)+.19*W;
            if(W==.125)return Burnish(Gilt,Light);
            if(W<.25)return Burnish(Abyss,Light);
            if(W>.9)return Burnish(Malachite,Light*.68);
            return Burnish(Tinted(Malachite,W==.75?Mint:Jade,FMath::Square(W)),Light);
        },Ahead);
        static constexpr double Beads[][3]={{.28,6.2,1.5},{.405,10.,2.},{.55,13.,1.},{.677,7.8,2.7}};
        for(const auto& Pearl:Beads)
        {
            const double U=Pearl[0]+S*.013,R=Pearl[1];
            FoamBead(Mesh,On(S*(20.+198.*U),Arch(U)+Breadth(U)-Pearl[2],4.),V(R,R,R*.94),B.Heading,16);
        }

        // A tapered stroke of vermilion runs round each cheek. Its profile,
        // and the thin glint on the high side, follow the cheek's own swell.
        Enamel(Mesh,80,9,[&](double U,double W)
        {
            const double T=FMath::Pow(U,1.25),A=9.*T,R=43.-37.*T;
            const FVector2D Run(-37.*cos(A)-9.*R*sin(A),37.*sin(A)-9.*R*cos(A));
            const double Broad=8.2*Nib(T),Turn=UE_DOUBLE_PI*(W-.5);
            const FVector2D Shift=FVector2D(-Run.Y,Run.X).GetSafeNormal()*(Broad*sin(Turn));
            return On(S*(157.+R*cos(A)+Shift.X),425.-R*sin(A)+Shift.Y,Broad*(.71*cos(Turn)-.1));
        },[](double U,double W)
        {
            const FPaint Red=Tinted(Cinnabar,Vermilion,1.18*sin(UE_DOUBLE_PI*W));
            return Burnish(Tinted(Red,Honey,.22*FMath::Square(sin(UE_DOUBLE_TWO_PI*W))),.82+.32*(1.-U));
        },Ahead);

        // A rolled rosette at the hinge with a small round-headed pin.
        const FQuat Stud=FRotationMatrix::MakeFromZX(Lit(S*205.,371),V::UpVector).ToQuat();
        Boss(Mesh,On(S*205.,371,0),Stud,{{19.,-4.,Plum},{19.5,.7,Plum},{18.6,3.,Gilt},{17.,4.2,Gilt},
             {15.,3.,Gilt},{15.,3.,Abyss},{11.,2.2,Malachite},{10.,3.,Malachite},{10.,3.,Gilt},
             {9.8,7.,Burnish(Gilt,.84)},{7.,11.,Gilt},{3.,12.4,Gilt},{0.,12.6,Burnish(Gilt,1.18)}},28);
    }
    // From the loft it is plainly a stage flat, boards nailed to a frame.
    const FFace Rear(B,Id,V(-830,0,0),V(-1,0,0));
    Rear.Board(0,601,10,231,6,Plum);
    Rear.Board(0,440,216,9,5,Plum);
    Rear.Board(0,604,202,9,5,Plum);
    // The carpenter bound the two little windows with matching stiles.
    for(double S:{-1.,1.})
    {
        for(double Z:{473.,541.})Rear.Board(S*85.,Z,57.,5.8,3.6,Plum);
        for(double U:{31.,139.})
        {
            Rear.Board(S*U,507.,5.7,28.,3.,Honey);
            for(double Z:{473.,541.})Rear.Stud(S*U,Z,3.7,4.,Gilt,12);
        }
    }

    // Lift the corners of the grin and tuck velvet up behind the teeth. Its
    // lower edge stays on the head, clear of the door and its two jambs.
    auto Smile=[](double Y)
    {
        const double T=Y/123.;
        return 383.+17.*T*T-2.6*FMath::Exp(-66.*T*T)+1.8*FMath::Exp(-50.*FMath::Square(FMath::Abs(T)-.26));
    };
    Enamel(Mesh,6,44,[&](double U,double W)
    {
        const double Y=(2.*W-1.)*(104.+16.*U*U);
        return On(Y,FMath::Lerp(350.5,Smile(Y)+2.,U),1.4);
    },[](double U,double){return Tinted(Soot,Plum,.7*U);},Ahead);
    for(int I=0;I<6;++I)
    {
        const double Mid=I*31.-77.5,Away=FMath::Abs(Mid)/90.;
        // Each tooth is a rounded ivory block turned slightly to follow
        // the smile. The middle pair is a little wider and hangs lower.
        Enamel(Mesh,8,32,[&](double U,double W)
        {
            const double A=UE_DOUBLE_TWO_PI*W,X=cos(A),Y=sin(A);
            const double R=sin(UE_DOUBLE_HALF_PI*U)/FMath::Pow(FMath::Pow(X,6.)+FMath::Pow(Y,6.),1./6.);
            const double Across=Mid+(15.-1.5*Away)*X*R;
            const double Z=364.4+5.9*FMath::Square(Across/90.)+(13.5-Away)*Y*R;
            return On(Across,Z,.75+8.4*cos(UE_DOUBLE_HALF_PI*U));
        },[](double U,double W)
        {
            const double Up=sin(UE_DOUBLE_TWO_PI*W);
            return Burnish(Tinted(Spume,Honey,.3*U*U),1.07-.24*U*U+.06*Up);
        },Ahead,true);
    }
    Enamel(Mesh,56,16,[&](double U,double W)
    {
        const double Y=246.*U-123.,A=UE_DOUBLE_PI*(W-.5);
        const double Ends=FMath::Sqrt(FMath::Max(0.,sin(UE_DOUBLE_PI*U)));
        const double Full=Ends*(10.+2.6*FMath::Square(sin(UE_DOUBLE_TWO_PI*U)));
        return On(Y,Smile(Y)+Full*sin(A),Ends*(13.*cos(A)-1.1));
    },[](double U,double W)
    {
        const double Line=FMath::Exp(-145.*FMath::Square(W-.68));
        return Burnish(Tinted(Tinted(Cinnabar,Vermilion,1.6*W),Honey,.34*Line),.75+.36*sin(UE_DOUBLE_PI*U));
    },Ahead);

    // A round red drop, narrowing into the bridge. Both ends run to a
    // single point instead of intersecting the paper along a sawn edge.
    Enamel(Mesh,40,32,[&](double U,double W)
    {
        const double T=.5-.5*cos(UE_DOUBLE_PI*U),A=UE_DOUBLE_PI*(W-.5);
        const double Round=FMath::Max(0.,sin(UE_DOUBLE_PI*U)),Thin=FMath::SmoothStep(.25,.84,T);
        return On(Round*(36.-25.*Thin)*sin(A),408.+121.*T,Round*((43.-31.*Thin)*cos(A)-1.6));
    },[](double U,double W)
    {
        const double Glow=FMath::Exp(-60.*(FMath::Square(W-.41)+FMath::Square(U-.52)));
        const double Sun=FMath::Clamp(1.6*U+.26*sin(UE_DOUBLE_PI*W),0.,1.);
        return Burnish(Tinted(Tinted(Cinnabar,Vermilion,Sun),Gilt,.2*Glow),.68+.42*Sun+.12*Glow);
    },Ahead);

    // A five-ribbed shell fans out from behind the seal. The fillets are
    // chased in gold with a thin stripe of pale green between the flutes.
    for(int J=-2;J<=2;++J)
    {
        Enamel(Mesh,22,12,[&](double U,double W)
        {
            const double Full=FMath::Sqrt(FMath::Max(0.,sin(UE_DOUBLE_PI*U))),Turn=UE_DOUBLE_PI*(W-.5);
            const double A=.41*J+.19*Full*sin(Turn);
            const double R=FMath::Lerp(42.,126.-6.5*J*J,U);
            return On(R*sin(A),716.+R*cos(A),Full*(9.*cos(Turn)-1.));
        },[J](double U,double W)
        {
            const double Edge=FMath::Abs(2.*W-1.),Bright=.75+.35*U;
            const FPaint Hue=Edge>.95?Abyss:Edge>.78?Gilt:Tinted(J%2?Malachite:Jade,Mint,.4*(1.-Edge));
            return Burnish(Hue,Bright);
        },Ahead);
    }
    const FQuat Raised=FRotationMatrix::MakeFromZX(Lit(0.,716.),B.Heading.GetAxisY()).ToQuat();
    const V Seal=On(0,716,3.);
    Boss(Mesh,Seal,Raised,{{54.,-10.,Plum},{55.,-.2,Plum},{54.,2.,Plum},{54.,2.,Gilt},{53.6,5.,Gilt},
         {51.,7.4,Burnish(Gilt,1.2)},{49.,7.8,Gilt},{47.,6.2,Gilt},{46.,4.,Burnish(Gilt,.78)},
         {46.,4.,Abyss},{44.,4.6,Abyss},{42.,6.,Malachite},{40.,6.3,Jade},{38.,5.7,Malachite},
         {35.,5.4,Abyss},{22.,6.8,Abyss},{0.,7.6,Tinted(Abyss,Malachite,.35)}},64);
    Enamel(Mesh,88,8,[&](double U,double W)
    {
        const double T=FMath::Pow(U,1.25),A=10.*T,Turn=UE_DOUBLE_PI*(W-.5);
        const double R=FMath::Lerp(36.,4.,T),Wide=6.2*Nib(T);
        const double Radius=R+Wide*sin(Turn);
        return Seal+Raised.RotateVector(V(Radius*cos(A),Radius*sin(A),7.6-.0016*Radius*Radius+Wide*(.73*cos(Turn)-.09)));
    },[](double,double W){return Tinted(Spume,Mint,.26*(1.-W));},Raised.GetAxisZ());

    // The jaw belongs to the two halves of the backdrop, and frames the way through. It is just
    // wide enough to hide the boards that stop a shot behind it.
    for(int K=0;K<2;++K)
    {
        const double S=K?1.:-1.;
        static constexpr double Rise[]={95.6,125,160,190,225,290,349},Cheek[]={161.5,177,193.5,205.5,213.5,220.5,222.5};
        static constexpr double Hoist[]={95.6,108,122,138,155,173,192,212,234,258,284,310,332,344,347.8,349.2,349.4};
        const FFace Jaw(B,Backdrop[K],V(-770,0,0),V(1,0,0));
        auto Puff=[](double Y,double Z)
        {
            const double U=FMath::Clamp((Y-104.)/(Fair(Rise,Cheek,Z)-104.),0.,1.);
            return 2.+30.*FMath::Sqrt(1.-U*U)*(.6+.4*(Z-95.)/255.);
        };
        const V In=B.Heading.RotateVector(V(0,-S,0));
        TArray<FNotch> Chin,Inside;
        constexpr int Segments=18;
        for(int R=0;R<=29;++R)
        {
            // The last three rows roll the top edge back under the face and close it.
            const double Z=R>=26?Hoist[R-13]:R%2?.5*(Hoist[R/2]+Hoist[R/2+1]):Hoist[R/2];
            const double Sink=R<27?0.:R==27?.9:3.,Tilt=R<27?0.:R==27?.7:2.5;
            const bool Shut=R==29;
            const double Wide=Fair(Rise,Cheek,Z),Fall=Fair(Rise,Cheek,Z-.5)-Fair(Rise,Cheek,Z+.5);
            for(int J=0;J<=Segments;++J)
            {
                const double U=sin(UE_DOUBLE_HALF_PI*J/Segments);
                const double Y=FMath::Lerp(104.,Wide,U);
                const double LeanY=Puff(Y+.5,Z)-Puff(Y-.5,Z),LeanZ=Puff(Y,Z+.5)-Puff(Y,Z-.5)-Tilt;
                const V Out=Shut?V(0,0,1):Jaw.Out-Jaw.Along*(S*LeanY)-V(0,0,LeanZ);
                const FPaint Ground=Tinted(Paper,Honey,.46*FMath::Pow(U,6.)+.25*FMath::Exp(-(Y-104.)/16.));
                const double Light=.78+.24*sin(UE_DOUBLE_PI*(Z-78.)/302.);
                Chin.Add({B.At(Jaw.At(S*Y,Z,Shut?-1.:Puff(Y,Z)-Sink)),B.Heading.RotateVector(Out.GetSafeNormal()),Burnish(Ground,Light)});
            }
            const V Away=(Jaw.Along*S+V(0,0,Fall)).GetSafeNormal();
            for(const double Back:{-1.5,-29.})
                Chin.Add({B.At(Jaw.At(S*Wide,Z,Back)+Away*.8),B.Heading.RotateVector(Away),Paper});
            Inside.Add({B.At(Jaw.At(S*104.,Z,Shut?-1.:Puff(104.,Z)-Sink)),In,Cinnabar});
            Inside.Add({B.At(Jaw.At(S*104.,Z,-30)),In,Cinnabar});
        }
        auto& Side=B.Art(Backdrop[K]);
        Relief(Side,Chin,Segments+3);
        Relief(Side,Inside,2);
        // The turned corners climb out of the jambs. Split the roll at the
        // hinge so that either half of the jaw can fall away on its own.
        auto Lacquer=[](double,double W)
        {
            return W>.83 && W<.93?Gilt:Tinted(Cinnabar,Vermilion,sin(UE_DOUBLE_PI*W));
        };
        Enamel(Side,24,12,[&](double U,double W)
        {
            const double Z=FMath::Lerp(96.,346.,U),A=UE_DOUBLE_PI*(W-.5);
            const double Ends=FMath::Min(1.,15.*FMath::Min(U,1.-U));
            const double R=(8.+2.2*sin(UE_DOUBLE_PI*U))*FMath::Sqrt(Ends*(2.-Ends));
            const double Y=115.+R*sin(A);
            return B.At(Jaw.At(S*Y,Z,Puff(Y,Z)+R*(cos(A)-.12)));
        },Lacquer,Ahead);
        Enamel(Mesh,12,12,[&](double U,double W)
        {
            const double A=UE_DOUBLE_PI*(W-.5),R=8.*FMath::Sqrt(1.-U*U);
            const double Y=115.+6.*U*U+R*sin(A);
            return On(S*Y,350.7+49.*U,R*(cos(A)-.09)+1.4*U);
        },Lacquer,Ahead);
        // A short braided tie runs down from each hinge, outboard of the opening.
        TArray<V> Cord;
        const V Knot=B.At(Jaw.At(S*175.,259.,Puff(175.,259.)+12.));
        for(int J=0;J<=14;++J)
        {
            const double T=J/14.,Y=204.-29.*T*T,Z=346.-87.*T;
            Cord.Add(B.At(Jaw.At(S*Y,Z,Puff(Y,Z)+1.5+10.5*T)));
        }
        Limb(Side,Cord,[](double T){return 3.+.45*cos(UE_DOUBLE_PI*10.*T);},8,Gilt);
        Tassel(Side,Knot-V(0.,0.,55.),B.Turn(),14.,Vermilion);
    }
}

// A scalloped pelmet over the three clear spans of the beam. Leave a bay
// between falls for each swinging mask. The short tails gather against the
// masts above the gallery roofs, always clear of the audience's view.
void FTroupe::Proscenium(int Beam)
{
    if(!Ornate)return;
    auto& Mesh=B.Art(Beam);
    const V Ahead=B.Heading.GetAxisX();
    const FQuat Front=B.Turn(Facing(V(1,0,0)));
    auto Clasp=[&](double Y)
    {
        const V At=B.At(V(-264.,Y,1364.));
        Boss(Mesh,At,Front,{{23.,-18.,Plum},{24.,2.,Plum},{23.,5.2,Gilt},{20.,7.,Gilt},
             {17.,5.,Burnish(Gilt,.72)},{17.,5.,Abyss},{13.,6.,Malachite},{0.,9.,Jade}},22);
        Scroll(Mesh,At+Ahead*7.,Front,14.,1.6,0.,8.8,2.5,2.6,Spume,30);
    };
    auto Swag=[&](double Start,double End,double Depth)
    {
        auto Form=[&](double U,double W)
        {
            const double Bow=sin(UE_DOUBLE_PI*W),Rise=1.-U;
            const double Pleat=UE_DOUBLE_TWO_PI*(U*3.1+.1*sin(UE_DOUBLE_TWO_PI*W));
            const double Drape=Bow*(Depth+12.*sin(UE_DOUBLE_TWO_PI*W));
            const double Z=1374.-(24.+Drape)*Rise;
            const double X=FMath::Lerp(-275.+Bow*(17.+9.*cos(Pleat)+2.2*sin(2.*Pleat))+4.*sin(UE_DOUBLE_PI*U),
                                      -281.,FMath::SmoothStep(.8,1.,U));
            return B.At(V(X,FMath::Lerp(Start,End,W),Z));
        };
        Enamel(Mesh,20,32,Form,[](double U,double W)
        {
            const double Fold=cos(UE_DOUBLE_TWO_PI*(U*3.1+.1*sin(UE_DOUBLE_TWO_PI*W)));
            const double Open=.45+.55*sin(UE_DOUBLE_PI*W);
            const FPaint Velvet=Tinted(Cinnabar,Fold>0.?Vermilion:Plum,.59*FMath::Abs(Fold));
            return Burnish(U<.06?Gilt:Velvet,Open*(.93+.17*Fold));
        },Ahead);
        TArray<V> Cord;
        for(int J=0;J<=38;++J)Cord.Add(Form(0.,J/38.)+Ahead*1.4);
        Limb(Mesh,Cord,[](double){return 3.8;},8,Gilt);
        Clasp(Start);
        Clasp(End);
    };
    Swag(-235.,235.,116.);
    for(int K=0;K<2;++K)
    {
        const double S=K?1.:-1.;
        Swag(462.*S,837.*S,152.);
        auto& Tail=B.Art(Mast[K]);
        // The velvet folds diminish into the gold tie and open again
        // below it. The outboard edge returns into the timber.
        auto Fall=[&](double U,double W)
        {
            const double Pinch=FMath::Exp(-90.*FMath::Square(U-.25));
            const double Wide=77.+52.*U-55.*Pinch;
            const double Fold=cos(UE_DOUBLE_TWO_PI*(W*3.+.08*sin(6.*U)));
            const double Z=928.+436.*U+(42.*W+14.*Fold)*FMath::Square(1.-U);
            const double X=-268.+(1.-.72*Pinch)*(16.*sin(UE_DOUBLE_PI*W)+10.*Fold)-21.*W*W*W;
            return B.At(V(X,S*(852.-Wide*(1.-W)),Z));
        };
        Enamel(Tail,20,30,Fall,[](double U,double W)
        {
            const double Fold=cos(UE_DOUBLE_TWO_PI*(W*3.+.08*sin(6.*U)));
            const bool Cord=U==.25 || W<.04 || U<.04;
            return Burnish(Cord?Gilt:Tinted(Cinnabar,Fold>0.?Vermilion:Plum,.6*FMath::Abs(Fold)),.8+.26*Fold);
        },Ahead);
        const V Knot=Fall(.25,.18)+Ahead*4.;
        Boss(Tail,Knot,Front,{{16.,-12.,Plum},{17.,0.,Gilt},{14.,6.,Gilt},{11.,4.,Abyss},{8.,8.,Jade},{0.,11.,Jade}},20);
        Tassel(Tail,Knot-V(0.,0.,59.),B.Turn(),15.,Gilt);
    }
}

// One wave in four lengths, each sawn in two. The lower half stands on the walls at the
// back. The curl lies over the beam between the masts and needs only one of the two.
void FTroupe::GreatWave()
{
    static constexpr double Outer[][2]={{-1400,676},{-1290,708},{-1140,792},{-990,924},{-850,1096},{-715,1288},
                                        {-570,1464},{-400,1586},{-215,1620},{-50,1548},{48,1408},{62,1266}};
    static constexpr double Inner[][2]={{-1290,666},{-1150,688},{-1000,744},{-850,846},{-715,980},{-590,1136},
                                        {-470,1278},{-345,1380},{-215,1426},{-90,1406},{8,1340},{62,1266}};
    constexpr FKeel Rear[]={{0,4,24},{4,7,56},{7,10,80}};
    constexpr FKeel Fore[]={{10,13,92},{13,17,84},{17,20,54},{20,22,18}};
    FBreaker Wave;
    Wave.Crest=Trace(Outer,2);
    Wave.Belly=Trace(Inner,2);
    Wave.Stray=16.;
    Wave.Lobe=44.;
    // Only the eye gets the finer copy. The colliders keep to the stations above.
    FBreaker Fine=Wave;
    Fine.Crest=Trace(Outer,2*Grain);
    Fine.Belly=Trace(Inner,2*Grain);

    const int Beam=B.Panel(EPart::Timber,320);
    B.Solid(Beam,V(-300,0,1380),V(22,900,22),Cinnabar);
    for(const int Below:Mast)B.RestOn(Beam,Below);
    if(Ornate)
    {
        for(const double Y:{-640.,-180.,180.,640.})B.Box(Beam,V(-300,Y,1380),V(24,8,24),Gilt);
        Proscenium(Beam);
        // A pair of hinged masks, hung by cords. Their jaws work in the breeze. One laughs and
        // the other weeps, as in any theatre.
        for(const int S:{-1,1})
        {
            for(const int E:{-1,1})Pole(Beam,V(-290,S*345+E*58,1364),V(-266,S*345+E*58,1219),1.6,Plum,4);
            Visage(B.Ribbon(Beam),V(-268,S*345,1112),Facing(V(1,0,0)),96,128,16,S<0?Vermilion:Mint,S<0?Soot:Malachite,
                   S<0?Gilt:Vermilion,S<0?FMood{1.,.2,.6}:FMood{-1.,-1.,.3},.5);
        }
    }
    for(int K=0;K<4;++K)
    {
        const double W0=450.*K-900.,W1=W0+450.,Y=W0+225.;
        const int Carved=K==0?1:K==3?2:0;
        const int Root=B.Panel(EPart::Roof,220);
        Billow(Root,Fine,0,10,W0,W1,6,Carved);
        Core(Root,Wave,Rear,W0,W1);
        B.RestOn(Root,UpperRear[K/2]);
        if(Carved)B.RestOn(Root,UpperSide[K/3]);

        const int Curl=B.Panel(EPart::Roof,220);
        Billow(Curl,Fine,10,22,W0,W1,6,Carved);
        Core(Curl,Wave,Fore,W0,W1);
        B.RestOn(Curl,Beam);
        B.RestOn(Curl,Root);
        if(!Ornate)continue;
        const bool Tall=!Carved;
        const double Top=Tall?1940.:1850.;
        Pole(Curl,V(-215,Y,1606),V(-215,Y,Top),4.5,Plum,6);
        B.Art(Curl).Globe(B.At(V(-215,Y,Top+8.)),V(13.),Gilt,10);
        Silk(Curl,V(-219,Y,Top-28.),V(-489,Y+(K<2?-34.:34.),Top-74.),22,Tall?Vermilion:Gilt);
        if(Tall)Lamp(Curl,V(-560,Y,1184),150,34);
    }
}

// Two bays to a side. Each has an arcade below, a balcony, and a small wave for a roof.
void FTroupe::Galleries()
{
    auto Lintel=[&](V Foot,V Out,int One,int Two)
    {
        const int Id=Wall(Foot,100,95,Out,false);
        B.RestOn(Id,One);
        B.RestOn(Id,Two);
    };
    const V Left(0,-1,0),Right(0,1,0);
    Street[0][0]={Wall(V(-187,-845,0),87,Joist,Left,true),Wall(V(200,-845,0),100,Joist,Left,true)};
    Lintel(V(0,-845,255),Left,Street[0][0][0],Street[0][0][1]);
    Street[0][1]={Wall(V(600,-845,0),300,Joist,Left,true)};
    Street[1][0]={Wall(V(13,845,0),287,Joist,Right,true)};
    // Beyond the side door, the corner post is part of the end wall.
    B.Solid(EndWall[1],V(870,845,175),V(30,15,175),Plum);
    Street[1][1]={Wall(V(470,845,0),170,Joist,Right,true),EndWall[1]};
    Lintel(V(740,845,255),Right,Street[1][1][0],Street[1][1][1]);

    static constexpr double Outer[][2]={{935,638},{860,662},{770,710},{680,776},{595,846},{510,894},{425,890},{365,832},{362,762}};
    static constexpr double Inner[][2]={{870,638},{800,650},{710,674},{620,722},{540,780},{470,816},{410,812},{372,794},{362,762}};
    constexpr FKeel Keels[]={{0,4,15},{4,8,33},{8,12,37},{12,16,18}};
    FBreaker Wave;
    Wave.Crest=Trace(Outer,2);
    Wave.Belly=Trace(Inner,2);
    Wave.Stray=9.;
    Wave.Lobe=32.;
    FBreaker Fine=Wave;
    Fine.Crest=Trace(Outer,2*Grain);
    Fine.Belly=Trace(Inner,2*Grain);
    for(int K=0;K<2;++K)for(int J=0;J<2;++J)
    {
        const double S=K?1.:-1.,X=600.*J;
        const V Inward(0,-S,0);
        const int Arcade=B.Panel(EPart::Timber,200);
        for(const int E:{-1,1})
        {
            const double Post=X+E*150.;
            B.Solid(Arcade,V(Post,S*534,175),V(18,18,175),Cinnabar);
            if(!Ornate)continue;
            B.Box(Arcade,V(Post,S*534,12),V(21,21,12),Plum);
            B.Box(Arcade,V(Post,S*534,276),V(20.5,20.5,5),Gilt);
            for(const int F:{-1,1})
            {
                static constexpr double Curve[][2]={{18,280},{26,312},{44,334},{78,346}};
                TArray<V> Top,Foot;
                for(const FVector2D& P:Trace(Curve,2))
                {
                    Top.Add(B.At(V(Post+F*P.X,S*534-5.,350)));
                    Foot.Add(B.At(V(Post+F*P.X,S*534-5.,P.Y)));
                }
                Carve(B.Art(Arcade),Top,Foot,B.Heading.GetAxisY(),10,Malachite,Jade);
            }
        }
        if(K==0 && J==1)
        {
            // The mask maker's counter is open to the court.
            Counter=Arcade;
            B.Solid(Arcade,V(X,S*534,47),V(132,24,47),Cinnabar);
            B.Solid(Arcade,V(X,S*534,97),V(132,30,3),Honey);
            if(Ornate)FFace(B,Arcade,V(X,S*510,0),Inward).Tide(130,4,44);
        }
        else Parapet(Arcade,V(X,S*534,0),132,Inward,90,Malachite);

        Balcony[K][J]=B.Panel(EPart::Floor);
        Slab(Balcony[K][J],V(X-300.,K?520:-840,Joist),V(X+300.,K?840:-520,Loft),Oak);
        B.RestOn(Balcony[K][J],Arcade);
        for(const int Below:Street[K][J])B.RestOn(Balcony[K][J],Below);
        if(J)B.RestOn(Balcony[K][J],EndWall[K]);

        // Posts and parapets on the court side. The gap between them is the box seat's.
        const int Front=B.Panel(EPart::Timber);
        B.RestOn(Front,Balcony[K][J]);
        for(const int E:{-1,1})
        {
            B.Solid(Front,V(X+E*150.,S*534,580),V(13,13,210),Cinnabar);
            if(Ornate)B.Box(Front,V(X+E*150.,S*534,700),V(15.5,15.5,5),Gilt);
            Parapet(Front,V(X+E*231.5,S*528,Loft),68.5,Inward,97,Malachite);
        }

        int Shell=INDEX_NONE;
        if(K && J)
        {
            // A door from the flank stair takes the place of the first light.
            Shell=B.Panel(EPart::Timber);
            B.Solid(Shell,V(355,845,487),V(55,15,137),Malachite);
            B.Solid(Shell,V(750,845,410),V(150,15,60),Malachite);
            B.Solid(Shell,V(600,845,636),V(300,15,12),Cinnabar);
            for(const double Post:{609.,891.})B.Solid(Shell,V(Post,845,547),V(9,15,77),Plum);
            if(Ornate)
            {
                const FFace Fore(B,Shell,V(750,860,0),Right);
                Fore.Tide(144,Joist+8.,38);
                Fore.Board(0,Loft+93.,150,7,5,Plum);
                FFace(B,Shell,V(355,860,0),Right).Curl(0,520,36,0,7,0,Spume);
            }
        }
        else
        {
            const double Far=J?291.:278.;
            Shell=Casement(V(J?600:13,S*845,0),Far+9.,V(0,S,0),648,{-Far,0.,Far});
        }
        for(const int Below:Street[K][J])B.RestOn(Shell,Below);

        const double W0=X-300.,W1=J?930.:300.;
        Wave.Wing=Fine.Wing=K?1:-1;
        Roof[K][J]=B.Panel(EPart::Roof);
        Comber(Roof[K][J],Fine,W0,W1,8,J?2:1);
        Core(Roof[K][J],Wave,Keels,W0,W1);
        B.RestOn(Roof[K][J],Shell);
        B.RestOn(Roof[K][J],Front);
        Lamp(Roof[K][J],V(X-60.,S*690,692),10,15);
    }
    // The front ends. On the left, the grand stair comes up between two short rails.
    Rail(V(893,675,Loft),155,V(1,0,0),Balcony[1][1]);
    const int Stub=B.Panel(EPart::Timber);
    B.RestOn(Stub,Balcony[0][1]);
    Parapet(Stub,V(893,-554,Loft),34,V(1,0,0),97,Malachite);
    Parapet(Stub,V(893,-811,Loft),19,V(1,0,0),97,Malachite);
}

// A box seat on a carved corbel swells out over the court from the middle of each bay.
void FTroupe::Boxes()
{
    for(int K=0;K<2;++K)for(int J=0;J<2;++J)
    {
        const double S=K?1.:-1.,X=600.*J;
        const int Id=B.Panel(EPart::Floor);
        B.RestOn(Id,Balcony[K][J]);
        Slab(Id,V(X-132.,K?430:-520,Joist),V(X+132.,K?520:-430,Loft),Oak);
        Parapet(Id,V(X,S*437,Loft),132,V(0,-S,0),97,Vermilion);
        for(const int E:{-1,1})Parapet(Id,V(X+E*125.,S*482,Loft),38,V(E,0,0),97,Vermilion);
        // Two steps of collider, both inside the curve of the corbel.
        for(const FBulk& Wedge:{FBulk{503,332,17,18},FBulk{469,342.5,17,7.5}})
            B.Block(Id,V(X,S*Wedge.X,Wedge.Z),V(126,Wedge.HalfX,Wedge.HalfZ));
        if(!Ornate)continue;
        static constexpr double Shape[][2]={{518,286},{500,304},{474,322},{446,338},{430,350}};
        TArray<V> Top,Foot;
        for(const FVector2D& P:Trace(Shape,2))
        {
            Top.Add(B.At(V(X-128.,S*P.X,350)));
            Foot.Add(B.At(V(X-128.,S*P.X,P.Y)));
        }
        Carve(B.Art(Id),Top,Foot,B.Heading.GetAxisX(),256,Malachite,Jade);
        // A gilt medal with a rolled rim. It clears the scales behind it.
        const FFace Front(B,Id,V(X,S*431,Loft),V(0,-S,0));
        Boss(B.Art(Id),B.At(Front.At(0,58)),B.Turn(Front.Lie),{{22,-.2,Gilt},{21,4.6,Gilt},{18,4,Gilt},{0,5,Gilt}},24);
        Front.Curl(0,58,14.5,4.15,3.4,.9,Cinnabar);
        Lamp(Id,V(X,S*444,354),28,17);
    }
}

// Two outside stairs. The grand one climbs to the -Y balcony from beside the gate. The
// other comes up along the +Y wall, out of sight of the court, to a landing and a door.
void FTroupe::Approaches()
{
    const V Grand(1404,-690,0),Flank(-104,965,0);
    const int Broad=B.Stairs(Grand,UE_DOUBLE_PI,508,Loft,200,Honey,Cinnabar);
    Banister(Broad,Grand,UE_DOUBLE_PI,508,Loft,{-94.,94.});
    Plinth(Grand,UE_DOUBLE_PI,508,Loft,200,true,true);

    const int Climb=B.Stairs(Flank,0,508,Loft,190,Honey,Cinnabar);
    Banister(Climb,Flank,0,508,Loft,{89.});
    Plinth(Flank,0,508,Loft,190,false,true);

    const int Prop=B.Panel(EPart::Timber);
    B.Solid(Prop,V(586,1044,175),V(14,14,175),Cinnabar);
    const int Landing=B.Panel(EPart::Floor);
    Slab(Landing,V(400,840,Joist),V(604,1060,Loft),Oak);
    B.RestOn(Landing,Prop);
    B.RestOn(Landing,Street[1][1][0]);
    Parapet(Landing,V(504,1054,Loft),100,V(0,1,0),97,Malachite);
    Parapet(Landing,V(598,954,Loft),94,V(1,0,0),97,Malachite);
    Lamp(Landing,V(500,1040,354),12,17);
}

// Two waves lean together over the way in and stop 168 short of each other.
void FTroupe::Gate()
{
    FBreaker Wave;
    Wave.Crest=Trace(GateCrest,2*Grain);
    Wave.Belly=Trace(GateBelly,2*Grain);
    Wave.Lobe=30.;
    for(int K=0;K<2;++K)
    {
        const double S=K?1.:-1.;
        Wave.Wing=K?1:-1;
        const int Id=B.Panel(EPart::Timber,260);
        Cutout(Id,Wave,1.,949,981);
        if(!Ornate)continue;
        Lamp(Id,V(965,S*146,456),14,28);
        Pole(Id,V(965,S*300,512),V(965,S*300,700),4,Plum,6);
        B.Art(Id).Globe(B.At(V(965,S*300,707)),V(11.),Gilt,10);
        Silk(Id,V(962,S*300,678),V(792,S*318,646),17,Vermilion);
    }
}

// A lacquered board that carries one end of a machine. Foot is the middle of its base, Half is
// half its breadth along X and Thick half its depth along Y. It wears a gilt strap at the height
// of Strap, as the posts of the house do, but this one has a rounded back.
void FTroupe::Upright(int Id,V Foot,double Half,double Tall,double Thick,double Strap)
{
    if(!Ornate)return;
    constexpr double Ease=1.3;
    FDraft Draft(B,Id,Foot);
    // Its outline, from one foot over the round corners to the other, and which way it faces there.
    // The sides are flat, and the light turns on the eased edge between them.
    const double Edge[][4]={{Half,0,1,0},{Half,Tall-3.2,1,0},{Half-1.,Tall-1.,1,1},{Half-3.2,Tall,0,1},
                            {3.2-Half,Tall,0,1},{1.-Half,Tall-1.,-1,1},{-Half,Tall-3.2,-1,0},{-Half,0,-1,0}};
    auto Eased=[&](int I){return V(Edge[I][0],0,Edge[I][1])-V(Edge[I][2],0,Edge[I][3]).GetSafeNormal()*Ease;};
    for(const double Deep:{Thick,Thick-Ease,Ease-Thick,-Thick})for(int I=0;I<8;++I)
    {
        const bool Flush=FMath::Abs(Deep)==Thick;
        Draft.Put((Flush?Eased(I):V(Edge[I][0],0,Edge[I][1]))+V(0,Deep,0),Flush?V(0,Deep,0):V(Edge[I][2],0,Edge[I][3]),Cinnabar);
    }
    Draft.Lay(4);
    for(const double Deep:{Thick,-Thick})
    {
        for(int I=0;I<4;++I)for(const int J:{I,7-I})Draft.Put(Eased(J)+V(0,Deep,0),V(0,Deep,0),Cinnabar);
        Draft.Lay(4);
    }
    const double Bend[][4]={{Half,Thick-Ease,1,0},{Half-Ease,Thick,0,1},{Ease-Half,Thick,0,1},{-Half,Thick-Ease,-1,0},{-Half,Ease-Thick,-1,0},
                            {Ease-Half,-Thick,0,-1},{Half-Ease,-Thick,0,-1},{Half,Ease-Thick,1,0},{Half,Thick-Ease,1,0}};
    for(const double Up:{-2.6,0.,2.6})for(const auto& P:Bend)
    {
        const V Out(P[2],P[3],0);
        Draft.Put(V(P[0],P[1],Strap+Up)+Out*(Up==0.?1.:-.15),Out+V(0,0,.45*Up),Gilt);
    }
    Draft.Lay(3);
}

// The end of an axle in a turned gilt plate, on the outer face of what carries it.
void FTroupe::Journal(int Id,V Foot,V Out)
{
    if(!Ornate)return;
    Boss(B.Art(Id),B.At(Foot),B.Turn(Facing(Out)),{{9,-.1,Gilt},{8.5,1.4,Gilt},{4.6,2.2,Gilt},{4,4.2,Gilt},{0,5,Gilt}},12);
}

// A crank in the gilt iron of the house. Its axle comes out of the timber at Foot, along +Y, and
// Throw goes from the axle to the grip.
void FTroupe::Crank(int Id,V Foot,V Throw)
{
    if(!Ornate)return;
    auto& Mesh=B.Art(Id);
    const V Out(0,1,0),Hub=Foot+Out*10.6,Palm=B.At(Hub+Throw);
    const FQuat Lie=B.Turn(Facing(Out));
    // The axle runs in a turned plate with a little room all round it, and swells to a hub.
    Boss(Mesh,B.At(Foot),Lie,{{9,-.1,Gilt},{8.5,1.4,Gilt},{4.2,2.2,Gilt}},12);
    Boss(Mesh,B.At(Foot),Lie,{{3.3,0,Gilt},{3.3,6.8,Gilt},{5.2,7.6,Gilt},{5,14,Gilt},{0,15.4,Gilt}},8);
    // The arm was forged out thin and is left thick at both ends.
    TArray<V> Arm;
    for(int I=0;I<4;++I)Arm.Add(B.At(Hub+Throw*(.35*I)));
    Limb(Mesh,Arm,[](double S){return Bulge(S,3.4,2.3,3.2);},7,Gilt);
    // A rolled washer, and a grip that widens a little towards its round end. The mason gives grain
    // to a straight length of wood, so most of the grip is one.
    Boss(Mesh,Palm,Lie,{{2.7,1.4,Gilt},{3.9,2.8,Gilt},{2.8,4.1,Gilt}},8);
    Mesh.Lathe(Palm,4.1,11.6,2.8,3.2,Honey,8,0,UE_DOUBLE_TWO_PI,Lie);
    Boss(Mesh,Palm,Lie,{{3.2,11.6,Honey},{3,12.6,Honey},{2,13.4,Honey},{0,13.7,Honey}},8);
}

// What there is to see of the loft winch, round the middle of its drum. Two lacquered cheeks
// carry three oak rims on an axle along Y, and rope is wound on between them.
void FTroupe::Windlass(int Id,V Heart)
{
    if(!Ornate)return;
    for(const int E:{-1,1})Upright(Id,Heart+V(0,56.*E,-52),33,86,6,70);

    FDraft Draft(B,Id,Heart);
    // A ring round the axle: how far from it, how far along it, and by how many degrees its light
    // leans along it. The oak and the rope are both a little uneven in tone.
    auto Ring=[&](TConstArrayView<double> Angles,double Reach,double Along,double Lean,const FPaint& Hue)
    {
        const double Tilt=FMath::DegreesToRadians(Lean);
        for(const double Angle:Angles)
        {
            const double A=FMath::DegreesToRadians(Angle);
            const V Spoke(cos(A),0,sin(A));
            Draft.Put(Spoke*Reach+V(0,Along,0),Spoke*cos(Tilt)+V(0,sin(Tilt),0),
                      FPaint(Hue.Color*float(1.+.05*sin(3.*A+.9*Along)),Hue.Rough));
        }
    };
    // Nobody gets between the drum and the wall, and nobody looks at it from below. An angle of 0
    // looks into the loft and 90 looks straight up. They are close together as far as the back of
    // the drum and wide from there on, where the rope gives way to a plain backing.
    static constexpr double Whole[]={-90,-54,-36,-18,0,18,36,54,72,90,108,126,144,162,180,225,270};
    static constexpr double Seen[]={-90,-45,-22.5,0,22.5,45,67.5,90,112.5,135,157.5,180},Behind[]={180,225,270};
    const FPaint Rubbed(FMath::Lerp(Oak.Color,Honey.Color,.45f),.6f),Shade(Oak.Color*.55f,Oak.Rough);
    const FPaint Rope(Paper.Color,.8f),Cleft(FMath::Lerp(Paper.Color,Oak.Color,.55f)*.8f,.8f);
    for(const int S:{-1,0,1})
    {
        // The rims roll over and are rubbed on top. The outer two run in to the axle as a flat
        // cone, which ends inside the cheek.
        const double Y=42.*S;
        if(S<0)Ring(Whole,7,-50.3,-74,Shade);
        else Ring(Whole,21,Y-2.9,-90,Shade);
        Ring(Whole,26.1,Y-2.9,-62,Oak);
        Ring(Whole,27.1,Y,0,Rubbed);
        Ring(Whole,26.1,Y+2.9,62,Oak);
        if(S>0)Ring(Whole,7,50.3,74,Shade);
        else Ring(Whole,21,Y+2.9,90,Shade);
        Draft.Lay(5);
    }
    for(const int S:{-1,1})for(int K=0;K<6;++K)
    {
        // Six turns fill a bay from rim to rim. Each is lit as half a round, and they do not all
        // lie equally high.
        static constexpr double High[]={24.1,24.4,23.9,24.2,24.5,24};
        const double Y=21.*S-18.3+6.1*K;
        Ring(Seen,22.5,Y,-55,Cleft);
        Ring(Seen,High[(K+S+1)%6],Y+3.05,0,Rope);
        Ring(Seen,22.5,Y+6.1,55,Cleft);
        Draft.Lay(3);
    }
    for(const double Y:{-39.5,39.5})Ring(Behind,22.6,Y,0,Cleft);
    Draft.Lay(2);

    // One end of the axle is under a turned cap, and the crank is on the other.
    Journal(Id,Heart-V(0,62,0),V(0,-1,0));
    Crank(Id,Heart+V(0,62,0),V(22,0,24));
}

// What there is to see of the wave machine, round the middle of its foot. Two rollers lie along Y
// over a trough. Their axles run in a lacquered board at either end, and one of them has a crank.
void FTroupe::WaveMill(int Id,V Foot)
{
    if(!Ornate)return;
    auto& Mesh=B.Art(Id);
    for(const int E:{-1,1})Upright(Id,Foot+V(0,125.*E,0),40,88,5,76);

    // The trough goes from board to board. Its lips are eased, and it is hollow under the rollers
    // and darker the deeper it gets. A row is its outline from one side over to the other, with the
    // way that faces at each corner and how light it is there.
    static constexpr double Hull[][5]={{-40,0,-1,0,1},{-40,42.7,-1,0,1},{-38.7,44,0,1,1},{-35.6,44,.3,1,.95},{-33.4,41,.8,1,.62},
                                       {-21,35.6,.3,1,.42},{0,33.6,0,1,.34},{21,35.6,-.3,1,.42},{33.4,41,-.8,1,.62},
                                       {35.6,44,-.3,1,.95},{38.7,44,0,1,1},{40,42.7,1,0,1},{40,0,1,0,1}};
    FDraft Draft(B,Id,Foot);
    for(const int E:{-1,1})for(const auto& P:Hull)
        Draft.Put(V(P[0],121.3*E,P[1]),V(P[2],0,P[3]),FPaint(Abyss.Color*float(P[4]),Abyss.Rough));
    Draft.Lay(2);
    for(const int E:{-1,1})FFace(B,Id,Foot+V(40.*E,0,0),V(E,0,0)).Tide(128,3,34);

    const FPaint Rubbed(FMath::Lerp(Oak.Color,Honey.Color,.45f),.6f),Shade(Oak.Color*.55f,Oak.Rough);
    constexpr double Long=228.,Twist=15.;   // of a strand, in centimetres and in radians
    for(const int E:{-1,1})
    {
        const V Axis=Foot+V(17.*E,0,58);
        Pole(Id,Axis-V(0,122,0),Axis+V(0,122,0),6,Oak,10);
        for(const int End:{-1,1})
        {
            // The axle goes into the board through a gilt plate. A bead is turned on it just clear of
            // the plate, and the strands run out in that.
            const V Face=B.At(Axis+V(0,120.*End,0));
            const FQuat Lie=B.Turn(Facing(V(0,-End,0)));
            Boss(Mesh,Face,Lie,{{10.2,-.1,Gilt},{9.7,1.3,Gilt},{6.4,1.8,Gilt}},10);
            Boss(Mesh,Face,Lie,{{5.6,2,Shade},{8.6,3.2,Oak},{8.9,5.8,Rubbed},{5.6,8.6,Shade}},10);
        }
        Journal(Id,Axis-V(0,130,0),V(0,-1,0));
        if(E<0)Journal(Id,Axis+V(0,130,0),V(0,1,0));
        else Crank(Id,Axis+V(0,130,0),V(0,0,22));

        // A strand of water and one of foam wind about the axle, the other way round on the other
        // roller. What would lie inside the axle is left out, and the light comes from the curve and
        // not from the facets. Every step turns the sheet a little further about the strand. Its
        // columns are counted against that turn, so the facets fold along it. Counted the same way on
        // both rollers, they would cut notches into the strands of one.
        for(const int Phase:{0,1})
        {
            const FPaint& Hue=Phase?Spume:Jade;
            const double Mid=.5*Twist*E+Phase*UE_DOUBLE_PI;
            const int First=Mesh.P.Num();
            Mould(Mesh,28,5,[&](double U,double W)
            {
                const double Full=FMath::SmoothStep(0.,11.,Long*FMath::Min(U,1.-U));
                const double Reach=FMath::Lerp(4.4,9.,Full),Girth=FMath::Lerp(2.9,Bulge(U,5.,6.,5.),Full);
                const double A=Twist*E*U+Phase*UE_DOUBLE_PI,T=E*(1.-2.*W),Round=2.55*T*(.88+.12*FMath::Pow(T,4.));
                const V Spoke(cos(A),0,sin(A));
                const V Over=(V(-sin(A),0,cos(A))*Long-V(0,Twist*E*Reach,0)).GetSafeNormal();
                return B.At(Axis+V(0,Long*(U-.5),0)+Spoke*(Reach+Girth*cos(Round))+Over*(Girth*sin(Round)));
            },Hue,B.Heading.RotateVector(V(cos(Mid),0,sin(Mid))));
            // Down by the axle it stands in its own shade, and the foam turns cool there.
            static constexpr float Deep[]={.62f,.2f,0.f,0.f,.2f,.62f};
            for(int K=First;K<Mesh.P.Num();++K)
                Mesh.Colors[K]=FMath::Lerp(Hue.Color,(Phase?Mint:Abyss).Color,Deep[(K-First)%6]);
        }
    }
}

// What there is to see of a bench, round the middle of its foot. People sit on it looking along
// -X. Two lacquered ends carry it, with four slats and the three boards of a back between them.
void FTroupe::Pew(int Id,V Foot)
{
    if(!Ornate)return;
    auto& Mesh=B.Art(Id);
    constexpr double Span=104.5;   // from the middle to the inner side of an end
    FDraft Draft(B,Id,Foot);
    auto Red=[](double Light){return FPaint(Cinnabar.Color*float(Light),Cinnabar.Rough);};

    // The outline of an end, from its front foot over the nose, the arm and the head and down the
    // back: where it is, which way it faces, and a place behind the wood next to it where its
    // inner side is out of sight. The last two corners are flush with the back and have none.
    static constexpr double Outline[][6]={
        {-21.6,0,-1,0,-18,0},{-22,25,-1,-.08,-18,25},{-25.2,34.6,-.86,-.5,-18,36},{-28.2,42.6,-1,0,-22,41},
        {-26.9,46.3,-.62,.78,-22,43},{-23.4,47.2,0,1,-19.5,43},{3.5,47.2,-.08,1,5,42.6},{11.4,50.9,-.66,.75,17.5,43.5},
        {14,59,-.97,.24,18.6,60},{15.2,86.4,-1,.04,18.6,85},{16.7,90.6,-.78,.62,19,88},{20.4,92.6,0,1,20.4,89.6},
        {24.1,90.7,.75,.66,22,88},{25,86.6,1,0},{25,0,1,0}};
    constexpr int Corners=UE_ARRAY_COUNT(Outline),Inner=Corners-2;
    for(const int E:{-1,1})
    {
        const int First=Mesh.P.Num();
        const V Side(0,E,0);
        TArray<FCourse> Rows;
        for(int K=0;K<Corners;++K)
        {
            const auto& P=Outline[K];
            const bool Shown=K<Inner;
            const V Spot(P[0],0,P[1]),Out=V(P[2],0,P[3]).GetSafeNormal();
            if(Shown)Draft.Put(V(P[4],0,P[5])+Side*Span,-Side,Red(.5));
            Draft.Put(Spot+Side*Span,Shown?Out-Side:Out,Cinnabar);
            Draft.Put(Spot+Side*108.7,Out,Red(1.1));
            Draft.Put(Spot-Out*1.3+Side*110.,Side,Cinnabar);
            Rows.Add({Shown?0:1,3});
        }
        Relief(Mesh,Draft.Grid,Rows);
        Draft.Grid.Reset();
        // The outer side is flat and shares its corners with the eased edge round it. All of them
        // can be seen from the heel, so the whole of it fans out from there.
        auto Rim=[&](int K){return First+4*K+3-FMath::Max(0,K-Inner+1);};
        const int Heel=Rim(Corners-1);
        for(int K=0;K+2<Corners;++K)Mesh.Tri(Heel,Rim(E>0?K+1:K),Rim(E>0?K:K+1));
    }

    // A profile that runs from one end to the other: where it is, which way it faces and how light
    // it is there. Its corners are set out in pairs. The mason takes that for one piece of wood and
    // lays the grain along it.
    auto Lath=[&](const auto& Profile,const FPaint& Hue)
    {
        for(const auto& P:Profile)for(const int E:{-1,1})
            Draft.Put(V(P[0],Span*E,P[1]),V(P[2],0,P[3]),FPaint(Hue.Color*float(P[4]),Hue.Rough));
        Draft.Lay(int(UE_ARRAY_COUNT(Profile)));
    };
    // First the board under the front of the seat, then the slats. The foremost one has a rounded
    // nose, and there is a dark gap behind each of the first three.
    static constexpr double Seat[][5]={
        {-18.5,36.2,0,-1,.45},{-24.2,36.2,0,-1,.5},{-25,37.1,-.9,-.4,.8},{-25,41.3,-1,0,.8},{-23.6,41.9,-1,0,.3},
        {-26.3,42.4,-.6,-.8,.85},{-27.2,43.7,-1,0,1},{-26.3,45.3,-.7,.7,1.08},{-24,46,0,1,1},{-17.8,46,0,1,1},{-17,45.3,.8,.6,.95},
        {-16.3,43.4,0,1,.3},{-15.6,45,-.8,.6,.9},{-14.8,45.7,0,1,.95},{-7,45.5,0,1,.95},{-6.2,44.8,.8,.6,.9},
        {-5.5,43.2,0,1,.3},{-4.8,44.7,-.8,.6,.97},{-4,45.4,0,1,1.03},{3.8,45.4,0,1,1.03},{4.6,44.7,.8,.6,.97},
        {5.3,43.1,0,1,.3},{6,44.8,-.8,.6,.92},{6.8,45.5,0,1,.97},{16.4,45.8,0,1,.97}};
    Lath(Seat,Honey);
    // The back leans a little. Its uppermost board rolls over the top and down to the floor behind.
    static constexpr double Rest[][5]={
        {14.8,44,-1,.04,.6},{15.2,56.2,-1,.04,1},{16,57.2,-.5,.87,1.1},{17.3,57.9,-1,0,.3},{16.1,58.6,-.5,-.87,.9},
        {15.3,59.6,-1,.04,1},{15.7,70.2,-1,.04,1},{16.5,71.2,-.5,.87,1.1},{17.8,71.9,-1,0,.3},{16.6,72.6,-.5,-.87,.9},
        {15.8,73.6,-1,.04,1},{16.2,85,-1,.04,1},{16.9,88.4,-.92,.4,1.04},{18.4,90.5,-.62,.79,1.06},{20.4,91.3,-.08,1,1.06},
        {22.6,90.8,.52,.85,1.06},{24.2,88.9,.89,.45,1.04},{25,85.6,1,0,1},{25,0,1,0,.75}};
    Lath(Rest,Malachite);

    // The red front stands back under the seat, with one more support in the middle of it.
    for(const int E:{-1,1})for(const int Up:{0,1})Draft.Put(V(-19,Span*E,36.4*Up),V(-1,0,0),Red(Up?.5:.42));
    Draft.Lay(2);
    static constexpr double Stile[][4]={{-19,-6,0,-1},{-21,-6,0,-1},{-22,-4.9,-1,0},{-22,4.9,-1,0},{-21,6,0,1},{-19,6,0,1}};
    for(const auto& P:Stile)for(const int Up:{0,1})Draft.Put(V(P[0],P[1],36.4*Up),V(P[2],P[3],0),Red(Up?.8:.66));
    Draft.Lay(6);
}

// Loose furniture. All of it is solid, stands on something and goes when that goes.
void FTroupe::Scenery()
{
    // Three scenery waves on runners. They face both ways, and leave the way from the
    // mouth to the front clear. Shore is where the pattern's own axis falls.
    struct FFlat {double X,Shore; int Wing,Floor;};
    constexpr double Scale=.44;
    for(const FFlat& F:{FFlat{-430,165,1,1},FFlat{-600,-170,-1,0},FFlat{-660,468,-1,1}})
    {
        FBreaker Wave;
        Wave.Crest=Trace(GateCrest,2*Grain,Scale);
        Wave.Belly=Trace(GateBelly,2*Grain,Scale);
        Wave.Lobe=14.;
        Wave.Wing=F.Wing;
        Wave.Base=V(0,F.Shore,Stage);
        const int Id=B.Panel(EPart::Prop,130);
        B.RestOn(Id,Boards[F.Floor]);
        Cutout(Id,Wave,Scale,F.X-12.,F.X+12.);
        B.Solid(Id,V(F.X,F.Shore+F.Wing*Scale*390.,Stage+5.),V(24,Scale*175.,5),Plum);
    }

    // Benches face the stage, with an aisle down the middle and one at each end.
    for(const double X:{540.,740.})for(const int S:{-1,1})
    {
        const int Id=B.Panel(EPart::Prop,110);
        B.Block(Id,V(X-4.,S*310,18),V(18,106,18));
        B.Block(Id,V(X-5.,S*310,41),V(23,110,5));
        B.Block(Id,V(X+20.,S*310,46),V(5,110,46));
        Pew(Id,V(X,S*310,0));
        if(Ornate)FFace(B,Id,V(X+25.,S*310,0),V(1,0,0)).Tide(108,5,40);
    }

    // A wave machine. Twisted rollers turn in a trough to make the sea for the show.
    const int Mill=B.Panel(EPart::Prop,140);
    B.Block(Mill,V(100,320,22),V(40,130,22));
    B.Block(Mill,V(100,320,59),V(33,121,15));
    for(const int E:{-1,1})B.Block(Mill,V(100,320+E*125,44),V(40,5,44));
    WaveMill(Mill,V(100,320,0));

    // Backstage: puppets on a rail over their cupboard, and a trunk under the stair head.
    const int Rack=B.Panel(EPart::Prop,120);
    B.Solid(Rack,V(-1226,220,36),V(33,110,36),Cinnabar);
    B.Solid(Rack,V(-1250,220,146),V(9,110,74),Malachite);
    if(Ornate)
    {
        B.Rod(Rack,V(-1220,112,206),V(-1220,328,206),2.2,Gilt,6);
        for(const double Y:{120.,320.})B.Rod(Rack,V(-1246,Y,206),V(-1218,Y,206),2.2,Gilt,6);
        const FFace Doors(B,Rack,V(-1193,220,0),V(1,0,0));
        for(const int E:{-1,1})
        {
            Doors.Board(E*54.,38,48,26,2,Honey);
            Doors.Stud(E*14.,40,3.6,2.4,Gilt);
        }
        const FPaint* Scales[]={&Vermilion,&Gilt,&Jade};
        for(int I=0;I<3;++I)
        {
            // A wooden fish on two strings.
            const double Y=152.+68.*I,Z=152.-9.*(I%2);
            for(const int E:{-1,1})Pole(Rack,V(-1220,Y+E*12.,Z+8.),V(-1220,Y+E*12.,206),.6,Paper,4);
            auto& Mesh=B.Art(Rack);
            Mesh.Globe(B.At(V(-1220,Y,Z)),V(8,24,13),*Scales[I],10,B.Heading);
            Flat(Mesh,B.At(V(-1220,Y+20.,Z)),B.At(V(-1220,Y+37.,Z+14.)),B.At(V(-1220,Y+31.,Z)),B.At(V(-1220,Y+37.,Z-14.)),
                 *Scales[I],B.Heading.GetAxisX());
            Mesh.Globe(B.At(V(-1213,Y-13.,Z+4.)),V(2.6),Soot,6);
        }
    }
    const int Trunk=B.Panel(EPart::Prop);
    B.Solid(Trunk,V(-1170,-765,27),V(56,40,27),Cinnabar);
    B.Solid(Trunk,V(-1170,-765,61),V(59,43,7),Oak);
    if(Ornate)for(const int E:{-1,1})B.Box(Trunk,V(-1170+E*34,-765,34.5),V(5,44.5,34.6),Gilt);

    // The winch that would raise the masks stands at the quiet end of the loft.
    const int Winch=B.Panel(EPart::Prop,120);
    B.RestOn(Winch,LoftFloor[3]);
    for(const int E:{-1,1})B.Block(Winch,V(-1168,-610+E*56,Loft+43.),V(33,6,43));
    B.Block(Winch,V(-1168,-610,Loft+52.),V(24,50,24));
    Windlass(Winch,V(-1168,-610,Loft+52.));
}

// Where the masks are made. The wall, the counter and the front of the house show them off.
void FTroupe::Workshop()
{
    const int Bench=B.Panel(EPart::Prop,130);
    B.Solid(Bench,V(560,-797,42),V(90,30,42),Cinnabar);
    B.Solid(Bench,V(560,-795,87),V(95,34,3),Honey);
    const int Show=EndWall[1];
    B.Block(Show,V(910,675,205),V(10,60,92));
    if(!Ornate)return;
    Lamp(Balcony[0][1],V(600,-690,354),14,17);

    const FFace Doors(B,Bench,V(560,-767,0),V(0,1,0));
    for(const int E:{-1,1})Doors.Board(E*43.,43,38,33,2,E<0?Malachite:Jade);
    const FPaint* Pots[]={&Vermilion,&Gilt,&Malachite,&Spume};
    for(int I=0;I<4;++I)
    {
        // Turned from one block, and full to just below the rim.
        const V Foot(484+17*I,-808+7*(I%2),89.8);
        Boss(B.Art(Bench),B.At(Foot),B.Heading,{{5.2,0,Oak},{6.4,4.8,Oak},{6,11,Oak},{5.4,11.7,Oak},{5,10.7,Oak},
             {5,10.7,*Pots[I]},{0,11,*Pots[I]}},12);
    }
    // One lies on the bench, half painted.
    Visage(B.Art(Bench),V(604,-795,90),FRotationMatrix::MakeFromXZ(V(1,0,0),V(0,0,1)).ToQuat(),21,27,3,Paper,Malachite,Paper,
           {.2,0.,.2});

    // A sly one, a fierce one and a merry one on the wall.
    const int Back=Street[0][1][0];
    const FQuat Indoors=Facing(V(0,1,0));
    Visage(B.Art(Back),V(496,-828,206),Indoors,30,40,5,Jade,Soot,Gilt,{.6,.6,.8});
    Visage(B.Art(Back),V(588,-828,214),Indoors,30,40,5,Vermilion,Plum,Gilt,{-.7,1.,0.});
    Visage(B.Art(Back),V(680,-828,206),Indoors,30,40,5,Spume,Malachite,Vermilion,{1.,-.4,.3});

    // On the counter, two on stands.
    const FQuat Outward=Facing(V(0,1,0))*FQuat(V(1,0,0),-.25);
    for(const int E:{-1,1})
    {
        const V Foot(600+E*72,-540,100);
        Pole(Counter,Foot-V(0,0,.5),Foot+V(0,0,30),2.4,Plum,5);
        Visage(B.Art(Counter),Foot+V(0,3,24),Outward,16,21,3,E<0?Mint:Vermilion,E<0?Malachite:Soot,E<0?Vermilion:Gilt,
               E<0?FMood{-.6,-.8,.6}:FMood{.9,.3,.2});
    }

    // The sign of the house, as tall as a door, hangs at the front where the path comes in.
    for(const int E:{-1,1})B.Rod(Show,V(903,675+E*52,340),V(908,675+E*52,302),2,Plum,5);
    Visage(B.Art(Show),V(902,675,205),Facing(V(1,0,0)),88,118,14,Paper,Jade,Vermilion,{.8,-.3,.3});
}

// Lanterns cross the court from roof to roof. A cord comes down when either roof does.
void FTroupe::Garlands()
{
    for(int J=0;J<2;++J)
    {
        const int Line=B.Tether(Roof[0][J],Roof[1][J]);
        if(!Ornate)continue;
        auto Hang=[J](double S){return V(60+580*J,FMath::Lerp(-366.,366.,S),774.-264.*S*(1.-S));};
        TArray<V> Cord;
        for(int I=0;I<=10;++I)Cord.Add(B.At(Hang(I*.1)));
        Limb(B.Art(Line),Cord,[](double){return 1.6;},4,Plum);
        for(int I=1;I<4;++I)Lamp(Line,Hang(I*.25),2,I==2?27:21,I==2?0xff7434:0xffa53c);
    }
}

// ---- The tea garden ---------------------------------------------------------------------
// The theatre stands among terraces of tea. The rows bend with the hill round both flanks of the
// house, each on a bed of its own behind an edge of stone. A spring fills a stepped gully, and
// boards in its wall let the water into narrow channels between the beds. All of it is drawn on
// the paving of the path. It stops nobody and no shot, and it stays below the hip.

// Soil, old wood and moss have no sheen at all. Leaves are waxed, the new ones most.
const FPaint Loam(0x6f4030,.95f),Fallow(0xa5713f,.95f),Boughs(0x174d33,.95f),Leafage(0x3f9a4a,.54f),Newleaf(0xa9dc62,.5f);
const FPaint Fieldstone(0xbfae97,.9f),Slate(0x6a5a70,.9f),Mossed(0x6f9c3f,.95f),Bamboo(0xc9b45c,.5f);
const FPaint Brook(0x17505c,.09f,.2f,.08f),Shoal(0x2a98a0,.11f,.2f,.2f),Whitewater(0xe6fff2,.3f,0.f,.3f);

// Chance, from 0 to 1. Which names the thing and Key what is asked about it, and the answer never
// changes.
static double Fate(int Which,int Key)
{
    return FMath::Frac(sin(Which*12.9898+Key*78.233+1.7)*43758.5453);
}
static double Fate(int Which,int Key,double Least,double Most)
{
    return FMath::Lerp(Least,Most,Fate(Which,Key));
}

/** A line along the hill in even strides, with the way downhill from every point of it. */
struct FContour
{
    TArray<FVector2D> Spots,Down;
    double Stride=1.,Sense=1.;

    double Long() const {return Stride*(Spots.Num()-1);}
    // The stride that a station lies in, and how much of it is behind that.
    int Leg(double S,double& Share) const
    {
        const double Far=FMath::Clamp(S/Stride,0.,double(Spots.Num()-1));
        const int K=FMath::Min(int(Far),Spots.Num()-2);
        Share=Far-K;
        return K;
    }
    FVector2D Fall(double S) const
    {
        double T=0.;
        const int K=Leg(S,T);
        return FMath::Lerp(Down[K],Down[K+1],T).GetSafeNormal();
    }
    FVector2D Ahead(double S) const
    {
        const FVector2D Out=Fall(S);
        return FVector2D(Out.Y,-Out.X)*Sense;
    }
    // So far along it and so far downhill. It runs straight on beyond both of its ends.
    FVector2D At(double S,double W=0.) const
    {
        double T=0.;
        const int K=Leg(S,T);
        return FMath::Lerp(Spots[K],Spots[K+1],T)+Ahead(S)*(S-FMath::Clamp(S,0.,Long()))+Fall(S)*W;
    }
};
// The contour through a few marks. The hill falls away from the house, whichever way they run.
template<int Count> FContour Survey(const double (&Marks)[Count][2],double Stride=24.)
{
    const TArray<FVector2D> Line=Trace(Marks,10);
    double Total=0.;
    for(int I=1;I<Line.Num();++I)Total+=(Line[I]-Line[I-1]).Size();
    const int Legs=FMath::Max(2,FMath::RoundToInt32(Total/Stride));
    FContour Contour;
    Contour.Stride=Total/Legs;
    int K=1;
    double Past=0.;
    for(int J=0;J<=Legs;++J)
    {
        double Span=(Line[K]-Line[K-1]).Size();
        while(K+1<Line.Num() && Past+Span<Contour.Stride*J)
        {
            Past+=Span;
            ++K;
            Span=(Line[K]-Line[K-1]).Size();
        }
        Contour.Spots.Add(FMath::Lerp(Line[K-1],Line[K],FMath::Clamp((Contour.Stride*J-Past)/FMath::Max(Span,.001),0.,1.)));
    }
    for(int J=0;J<=Legs;++J)
    {
        const FVector2D Run=(Contour.Spots[FMath::Min(J+1,Legs)]-Contour.Spots[FMath::Max(J-1,0)]).GetSafeNormal();
        Contour.Down.Add(FVector2D(-Run.Y,Run.X));
    }
    if((Contour.Down[Legs/2]|Contour.Spots[Legs/2])<0.)
    {
        Contour.Sense=-1.;
        for(FVector2D& Each:Contour.Down)Each=-Each;
    }
    return Contour;
}

/** One row of tea: bushes that have grown together and are clipped to a low loaf. It still dips
 *  where two of them meet, and no two are of one size. A runs over it from the foot uphill, at 0,
 *  to the foot downhill at pi. Heights are above the ground. */
struct FHedgerow
{
    const FContour& Line;
    const int Which;
    const double Size;
    TArray<double> Seam,Grown;
    FHedgerow(const FContour& InLine,int InWhich,double InSize):Line(InLine),Which(InWhich),Size(InSize)
    {
        const int Count=FMath::Max(1,FMath::RoundToInt32(Line.Long()/76.));
        for(int K=0;K<=Count;++K)Seam.Add(Line.Long()*(K && K<Count?K+Fate(Which,K,-.24,.24):double(K))/Count);
        for(int K=0;K<Count;++K)Grown.Add(Fate(Which,K+100,.86,1.1));
    }
    // The bush at a station, and where in it that is. Its seams are at -1 and 1.
    int Bush(double S,double& T) const
    {
        int K=0;
        while(K+1<Grown.Num() && S>Seam[K+1])++K;
        T=FMath::Clamp(2.*(S-Seam[K])/(Seam[K+1]-Seam[K])-1.,-1.,1.);
        return K;
    }
    double Crease(double S) const
    {
        double T=0.;
        Bush(S,T);
        return FMath::Pow(FMath::Abs(T),7.);
    }
    V At(double S,double A) const
    {
        double T=0.;
        const int K=Bush(S,T),Next=FMath::Clamp(T<0.?K-1:K+1,0,Grown.Num()-1);
        const double Full=Size*FMath::Lerp(Grown[K],.86*FMath::Min(Grown[K],Grown[Next]),FMath::Square(T*T));
        // It rounds off over the last 34 cm at both ends.
        const double End=1.-FMath::Clamp(FMath::Min(S,Line.Long()-S)/34.,0.,1.),Shut=FMath::Sqrt(1.-End*End);
        const double Lump=Full*(1.+.034*sin(.19*S+2.3*A+Which)+.026*sin(.43*S-3.1*A+1.7*Which));
        const double Aside=cos(A),Up=FMath::Max(0.,sin(A)),Under=1.-Up;
        const double W=-FMath::Sign(Aside)*FMath::Pow(FMath::Abs(Aside),.62)*30.*Lump*Shut*(1.-.22*Under*Under*Under);
        return V(Line.At(S,W),7.+.11*W+33.*Lump*FMath::Lerp(.35,1.,Shut)*FMath::Pow(Up,.72)-3.*FMath::Pow(Under,8.));
    }
    V Out(double S,double A) const
    {
        const double S0=FMath::Clamp(S,3.,Line.Long()-3.),A0=FMath::Clamp(A,.12,UE_DOUBLE_PI-.12);
        const V Way=((At(S0+1.5,A0)-At(S0-1.5,A0))^(At(S0,A0+.06)-At(S0,A0-.06))).GetSafeNormal();
        return (Way|(At(S0,A0)-V(Line.At(S0),12.)))<0.?-Way:Way;
    }
};

/** A place on the edge of a bed and the way out from there. Fall is 1 on its downhill side and 0 on
 *  the other. */
struct FHem
{
    FVector2D Spot,Out;
    double Fall;
};

/** Draws the garden on one panel. Places are on the plan, in local centimetres, and heights are
 *  above the ground at that place. */
struct FTeaGarden
{
    FNightBuild& B;
    FMesh& Mesh;

    // A bed rounds its ends about a point this far inside the row, and its stones stand so far out.
    static constexpr double Cap=34.,Edge=45.;

    double Earth(const FVector2D& P) const
    {
        const V Here=B.At(V(P,0.));
        return FNightLandscape::Height(Here.X,Here.Y)-B.Origin.Z;
    }
    V On(const FVector2D& P,double Up) const {return V(P,Earth(P)+Up);}
    int Put(const V& Spot,const V& Out,const FPaint& Hue) const
    {
        Mesh.Vertex(B.At(Spot),B.Heading.RotateVector(Out.GetSafeNormal()),Hue);
        return Mesh.P.Num()-1;
    }
    // Joins all rows of corners from First on, Across to a row.
    void Lace(int First,int Across) const
    {
        const int Rows=(Mesh.P.Num()-First)/Across;
        for(int R=0;R+1<Rows;++R)for(int J=0;J+1<Across;++J)
        {
            const int K=First+R*Across+J;
            PaintedFace(Mesh,K,K+Across+1,K+1);
            PaintedFace(Mesh,K,K+Across,K+Across+1);
        }
    }
    // Closes a ring over a single corner.
    void Close(int Pole,int Ring,int Cells) const
    {
        for(int J=0;J<Cells;++J)PaintedFace(Mesh,Pole,Ring+J,Ring+J+1);
    }

    // A leaf of six facets round its midrib. Heel is where it grows, Way where it points and Sky
    // roughly where its upper side looks. Wide is half its breadth.
    void Leaf(const V& Heel,const V& Way,const V& Sky,double Long,double Wide,const FPaint& Low,const FPaint& Tip) const
    {
        // How far along it a corner lies, how far to the side and how high, which way the light
        // leans there, and the tone.
        static constexpr double Rim[][5]={{0.,0.,0.,0.,.72},{.3,-.92,.26,.42,.94},{.68,-.7,.22,.36,1.02},{1.,0.,-.4,0.,1.12},
            {.68,.7,.22,-.36,.92},{.3,.92,.26,-.42,.82}};
        const V Side=(Sky^Way).GetSafeNormal(),Up=Way^Side;
        auto Lay=[&](double Along,double Off,double Lift,double Lean,double Light)
        {
            return Put(Heel+Way*(Long*Along)+Side*(Wide*Off)+Up*(Wide*Lift+.1*Long*sin(UE_DOUBLE_PI*Along)),
                Up+Side*Lean-Way*(.3*cos(UE_DOUBLE_PI*Along)),Burnish(Tinted(Low,Tip,Along),Light));
        };
        const int Rib=Lay(.46,0.,0.,0.,1.1);
        for(const auto& Each:Rim)Lay(Each[0],Each[1],Each[2],Each[3],Each[4]);
        for(int K=0;K<6;++K)PaintedFace(Mesh,Rib,Rib+1+K,Rib+1+(K+1)%6);
    }
    // The flower of the tea bush: small, white, and mostly gold in the middle.
    void Bloom(const V& Spot,const V& Look,double R,double Turn) const
    {
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Look)*FQuat(V::UpVector,Turn);
        auto Star=[&](int Points,double Far,double Near,double Rise,double Lift,const FPaint& Rim,const FPaint& Heart)
        {
            const int Hub=Put(Spot+Look*Rise,Look,Heart);
            for(int K=0;K<=Points;++K)
            {
                const double A=(K%Points)*UE_DOUBLE_TWO_PI/Points;
                const V Spoke=Lie.RotateVector(V(cos(A),sin(A),0));
                Put(Spot+Spoke*(K%2?Near:Far)+Look*(Rise+(K%2?0.:Lift)),Look-Spoke*(K%2?-.3:.3),Burnish(Rim,K%2?.82:1.));
            }
            Close(Hub,Hub+1,Points);
        };
        Star(10,R,.55*R,0.,.3*R,Spume,Burnish(Spume,.8));
        Star(6,.36*R,.32*R,.3*R,-.1*R,Gilt,Amber);
    }

    // One stone, rounded by hand and by weather. Out is where its face looks. Half is half its
    // length, half its depth, and its height. A Backed one has earth behind it and no face down
    // there. A Dressed one is true in front, for a carving. Returns the middle of that face.
    V Stone(const FVector2D& Spot,const FVector2D& Out,const V& Half,int Which,bool Backed=true,bool Dressed=false) const
    {
        constexpr int Corners=8;
        static constexpr double Reach[]={1.,1.03,.8},Tilt[]={-.1,.3,1.2},Light[]={.62,.92,1.1};
        // A dressed one goes up straight for longer.
        const double Rise[]={0.,Dressed?.8:.6,Dressed?.97:.94};
        const double Turn=Dressed?0.:Fate(Which,1,-.12,.12),Slant=Dressed?0.:Fate(Which,2,-.1,.1);
        const FVector2D Face(Out.X*cos(Turn)-Out.Y*sin(Turn),Out.X*sin(Turn)+Out.Y*cos(Turn)),Side(-Face.Y,Face.X);
        const V Foot=On(Spot,0.);
        const bool Dark=Fate(Which,3)<.3,Green=!Dressed && Fate(Which,4)<.3;
        const FPaint Ore=Burnish(Tinted(Fieldstone,Slate,Dark?Fate(Which,5,.5,.95):Fate(Which,5,0.,.3)),Fate(Which,6,.86,1.1));
        const int First=Mesh.P.Num();
        for(int R=0;R<3;++R)for(int J=0;J<=Corners;++J)
        {
            const int K=J%Corners;
            const double A=(K+.5)*UE_DOUBLE_TWO_PI/Corners,X=sin(A),Y=cos(A),Rough=Reach[R]*(Dressed?1.:Fate(Which,10+K,.93,1.07));
            const double Far=FMath::Sign(X)*FMath::Pow(FMath::Abs(X),.6)*Half.X*Rough,Deep=FMath::Sign(Y)*FMath::Pow(FMath::Abs(Y),.6)*Half.Y*Rough;
            // It is stained where it comes out of the soil, and moss starts from the top.
            const FPaint Hue=R==0?Tinted(Ore,Loam,.35):Green?Tinted(Ore,Mossed,R==2?.75:.35+.3*X):Ore;
            Put(Foot+V(Side*Far+Face*Deep,R?Half.Z*(Rise[R]+Slant*X):-5.),V((Side*(X*Half.Y)+Face*(Y*Half.X)).GetSafeNormal(),Tilt[R]),
                Burnish(Hue,Light[R]));
        }
        const int Pole=Put(Foot+V(0,0,1.01*Half.Z),V(0,0,1),Burnish(Green?Tinted(Ore,Mossed,.85):Ore,1.14));
        for(int R=0;R<2;++R)for(int J=0;J<Corners;++J)
        {
            if(!R && Backed && cos((J+1)*UE_DOUBLE_TWO_PI/Corners)<-.5)continue;
            const int K=First+R*(Corners+1)+J,Next=K+Corners+1;
            PaintedFace(Mesh,K,Next+1,K+1);
            PaintedFace(Mesh,K,Next,Next+1);
        }
        Close(Pole,First+2*(Corners+1),Corners);
        return Foot+V(Face*(.954*1.02*Half.Y),.42*Half.Z);
    }
    // A boulder that grows out of the ground. Its foot is dark with wet, and moss has settled on its
    // head. Half is half its length, half its breadth, and its height.
    void Boulder(const FVector2D& Spot,const V& Half,double Turn,int Which) const
    {
        constexpr int Corners=13,Rows=5;
        static constexpr double Reach[]={1.02,1.05,.97,.76,.4},Rise[]={-.16,.26,.58,.84,.97},Tilt[]={-.15,.1,.5,1.3,3.},Light[]={.58,.84,.98,1.06,1.1};
        const FVector2D Along(cos(Turn),sin(Turn)),Side(-Along.Y,Along.X);
        const V Foot=On(Spot,0.);
        const FPaint Ore=Burnish(Tinted(Fieldstone,Slate,Fate(Which,1,.25,.7)),Fate(Which,2,.92,1.06));
        const int First=Mesh.P.Num();
        for(int R=0;R<Rows;++R)for(int J=0;J<=Corners;++J)
        {
            const int K=J%Corners;
            const double A=K*UE_DOUBLE_TWO_PI/Corners,X=cos(A),Y=sin(A),Chip=Fate(Which,10+20*R+K);
            const double Far=Reach[R]*(1.+.1*sin(2.*A+Which)+.07*sin(3.*A-1.7*Which))*(.95+.1*Chip);
            const double Up=Half.Z*(Rise[R]+(R && R+1<Rows?Fate(Which,120+20*R+K,-.06,.05):0.));
            const double Green=FMath::Clamp(.42*R-.9+.5*sin(A+Which)+.4*Chip,0.,.85);
            Put(Foot+V((Along*(X*Half.X)+Side*(Y*Half.Y))*Far,Up),V((Along*(X*Half.Y)+Side*(Y*Half.X)).GetSafeNormal(),Tilt[R]+.5*Chip-.25),
                Burnish(Tinted(Ore,R?Mossed:Loam,R?Green:.3),Light[R]*(.9+.16*Chip)));
        }
        Lace(First,Corners+1);
        Close(Put(Foot+V(0,0,Half.Z),V(0,0,1),Tinted(Ore,Mossed,.6)),First+(Rows-1)*(Corners+1),Corners);
    }
    // A stone that marks the head of a row, with the spiral of the house let into it.
    void Marker(const FVector2D& Spot,const FVector2D& Out,const V& Half,double Sweep,int Which) const
    {
        const V Face=Stone(Spot,Out,Half,Which,false,true);
        const double R=FMath::Min(.5*Half.X,.3*Half.Z);
        Scroll(Mesh,B.At(Face+V(Out*.3,.05*Half.Z)),B.Turn(Facing(V(Out,0.))),R,.17*R,0.,Sweep,.17*R,.5,Mint,24);
    }

    static double Girdle(const FContour& Line) {return 2.*(Line.Long()-2.*Cap)+UE_DOUBLE_TWO_PI*Edge;}
    // The way round a bed. U starts with its downhill side, and Far is measured from the row.
    static FHem Skirt(const FContour& Line,double U,double Far)
    {
        const double Straight=Line.Long()-2.*Cap,Half=Straight+UE_DOUBLE_PI*Edge;
        double Along=FMath::Fmod(U+2.*Half,2.*Half);
        const double Sense=Along<Half?1.:-1.;
        if(Along>=Half)Along-=Half;
        // First along the row, then round its end.
        const double S=Cap+(Sense>0.?FMath::Min(Along,Straight):Straight-FMath::Min(Along,Straight)),Turn=FMath::Max(0.,Along-Straight)/Edge;
        const FVector2D Out=(Line.Fall(S)*cos(Turn)+Line.Ahead(S)*sin(Turn))*Sense;
        return {Line.At(S)+Out*Far,Out,.5+.5*Sense*cos(Turn)};
    }
    // The soil of a terrace. It fills the edge downhill almost to the top, and runs out thin on the
    // ground uphill. A grown hedge hides the middle, which is left out. Young bushes leave it Open to
    // view.
    void Bed(const FContour& Line,int Which,double Tall,bool Open=false) const
    {
        static constexpr double Far[]={0.,16.,37.,54.};
        const double All=Girdle(Line);
        const int Steps=FMath::RoundToInt32(All/31.),First=Mesh.P.Num(),Inner=Open?0:1;
        for(int I=0;I<=Steps;++I)for(int R=Inner;R<4;++R)
        {
            const int K=I%Steps;
            FHem Hem=Skirt(Line,All*K/Steps,Far[R]);
            if(R==3)Hem.Spot+=Hem.Out*(Fate(Which,300+K,-2.,9.)*(1.-Hem.Fall));
            const double Up=R==0?.33*Tall+4.2:R==1?FMath::Lerp(6.5,.66*Tall,Hem.Fall):R==2?FMath::Lerp(2.8,.76*Tall,Hem.Fall):-3.;
            const FPaint Hue=R==0?Burnish(Loam,.94):R==1?Burnish(Loam,Open?.78:.66):
                R==2?Burnish(Tinted(Loam,Fallow,Fate(Which,360+K,0.,.6)),Fate(Which,420+K,.84,1.08)):Tinted(Loam,Mossed,Fate(Which,480+K,.1,.6));
            Put(On(Hem.Spot,Up),V(Hem.Out*(R<2?0.:R==2?.3*(1.-Hem.Fall):1.),R==3?.6:1.),Hue);
        }
        Lace(First,4-Inner);
    }
    // The stones that hold it. They stand along the downhill side and turn both corners, where they
    // are short and get lower as they go up. Round a Free one they run on for a little way uphill.
    // Any other has the wall of a channel or of the terrace above it there already.
    void Kerb(const FContour& Line,int Which,double Tall,bool Free) const
    {
        const double Straight=Line.Long()-2.*Cap,Bend=UE_DOUBLE_PI*Edge,Last=Straight+(Free?Bend+FMath::Min(88.,.5*Straight):.6*Bend);
        int K=0;
        for(double U=Straight-Last;U<Last-8.;++K)
        {
            const bool Curved=U<-4. ? U>-Bend-20. : U>Straight-14. && U<Straight+Bend;
            const double Span=FMath::Min(Curved?Fate(Which,540+K,21.,31.):Fate(Which,540+K,28.,57.),Last-U);
            const FHem Hem=Skirt(Line,U+.5*Span,Edge);
            const double High=Tall*FMath::Lerp(.5,1.,Hem.Fall)*Fate(Which,600+K,.84,1.2);
            Stone(Hem.Spot,Hem.Out,V(.5*Span-.2,Fate(Which,660+K,7.5,10.5),High),100*Which+K,Hem.Fall>.8);
            U+=Span;
        }
    }

    // The leaves of a row: a dark heart, a flank of old leaves that hang outward, and shoots of two
    // leaves and a bud along the crown. Fresh is the share of those that is still there. Between From
    // and To the row has just been picked.
    void Hedge(const FHedgerow& Row,double Fresh,double From,double To,bool Blooms) const
    {
        constexpr int Files=8;
        const FContour& Line=Row.Line;
        const double Long=Line.Long();
        auto Picked=[&](double S){return S>From && S<To;};
        TArray<double> Cuts={1.5,5.,12.,23.};
        const int Spans=FMath::Max(1,FMath::RoundToInt32((Long-46.)/21.));
        for(int K=1;K<=Spans;++K)Cuts.Add(23.+(Long-46.)*K/Spans);
        for(const double Left:{12.,5.,1.5})Cuts.Add(Long-Left);
        const int First=Mesh.P.Num();
        for(int R=0;R<Cuts.Num();++R)
        {
            const double S=Cuts[R],Crease=Row.Crease(S),Sap=Picked(S)?.06:.36*Fresh,Floor=Earth(Line.At(S));
            for(int J=0;J<=Files;++J)
            {
                const double A=UE_DOUBLE_PI*J/Files,Up=sin(A);
                const int Seed=1000*Row.Which+16*R+J;
                const FPaint Hue=Tinted(Tinted(Boughs,Leafage,.1+.6*Up),Newleaf,Sap*FMath::Pow(FMath::Max(0.,Up),5.));
                Put(Row.At(S,A)+V(0,0,Floor),Row.Out(S,A)+V(Fate(Seed,1,-.28,.28),Fate(Seed,2,-.28,.28),Fate(Seed,3,-.1,.25)),
                    Burnish(Hue,(.6+.42*Up)*(1.-.34*Crease)*Fate(Seed,4,.8,1.16)));
            }
        }
        Lace(First,Files+1);
        for(const bool Far:{false,true})
        {
            const double S=Far?Long:0.;
            const int Ring=First+(Far?(Cuts.Num()-1)*(Files+1):0);
            Close(Put(On(Line.At(S),13.),V(Line.Ahead(S)*(Far?1.:-1.),.2),Burnish(Boughs,.9)),Ring,Files);
        }

        const int Flank=FMath::RoundToInt32(.18*Long);
        for(int K=0;K<Flank;++K)
        {
            // Places that follow the golden section never line up and never crowd.
            const int Seed=1000*Row.Which+K;
            const double S=Long*(K+.5)/Flank,Share=FMath::Frac(.61803399*K+Fate(Row.Which,8)),A=UE_DOUBLE_PI*(Share<.5?.06+.6*Share:.34+.6*Share);
            const V Seat=Row.At(S,A)+V(0,0,Earth(Line.At(S))),Out=Row.Out(S,A);
            const V Way=(Out*.6+V(Line.Ahead(S)*Fate(Seed,11,-.75,.75),-Fate(Seed,12,.05,.7))).GetSafeNormal();
            const double Size=Fate(Seed,13,9.5,14.5);
            Leaf(Seat-Out*1.4,Way,Out+V(0,0,.6),Size,.27*Size,Burnish(Leafage,Fate(Seed,14,.5,.74)),
                Burnish(Tinted(Leafage,Newleaf,Fate(Seed,15,0.,.4)),Fate(Seed,16,.8,1.1)));
        }
        const int Tips=FMath::RoundToInt32(.055*Long);
        for(int K=0;K<Tips;++K)
        {
            const int Seed=1000*Row.Which+500+K;
            const double S=FMath::Lerp(14.,Long-14.,(K+Fate(Seed,21,.15,.85))/Tips),A=UE_DOUBLE_PI*Fate(Seed,22,.33,.67);
            const double Turn=UE_DOUBLE_TWO_PI*Fate(Seed,23);
            const V Seat=Row.At(S,A)+V(0,0,Earth(Line.At(S))),Out=Row.Out(S,A);
            if(Picked(S) || Fate(Seed,24)>Fresh)
            {
                // An old leaf lies flat where the shoot was nipped off.
                Leaf(Seat-Out*.4,V(cos(Turn),sin(Turn),.12).GetSafeNormal(),Out,Fate(Seed,25,8.,11.),2.7,Burnish(Leafage,.66),
                    Burnish(Leafage,Fate(Seed,26,.86,1.06)));
                continue;
            }
            for(int J=0;J<2;++J)
            {
                const double Angle=Turn+J*Fate(Seed,27,2.3,3.4);
                const V Spread(cos(Angle),sin(Angle),0.);
                Leaf(Seat-Out*1.2,(Spread*.74+V(0,0,Fate(Seed,28+J,.5,.85))).GetSafeNormal(),V(0,0,1)-Spread*.7,Fate(Seed,30+J,7.5,10.5),2.4,
                    Burnish(Tinted(Newleaf,Leafage,.45),.9),Newleaf);
            }
            const V Aside(cos(Turn+1.4),sin(Turn+1.4),0.);
            Leaf(Seat-Out,(V(0,0,1)+Aside*.22).GetSafeNormal(),Aside,6.4,.95,Newleaf,Burnish(Newleaf,1.16));
        }
        if(!Blooms)return;
        int K=0;
        for(double S=30.+Fate(Row.Which,40,0.,30.);S<Long-20.;++K)
        {
            const double A=UE_DOUBLE_PI*(K%2?.27:.73);
            const V Out=Row.Out(S,A);
            Bloom(Row.At(S,A)+V(0,0,Earth(Line.At(S)))+Out*.9,(Out+V(0,0,.35)).GetSafeNormal(),3.5,2.4*K);
            S+=Fate(Row.Which,41+K,38.,104.);
        }
    }
    // A bush in its second year, round and still open at the foot. Up is how high its bed is there.
    void Sapling(const FVector2D& Spot,double Up,double Size,int Which) const
    {
        constexpr int Files=8;
        static constexpr double Reach[]={9.,18.,17.,9.5},Rise[]={-1.,9.,17.5,23.5},Tilt[]={-.6,.05,.8,2.4},Light[]={.5,.7,.9,1.1};
        const V Foot=On(Spot,Up);
        const int First=Mesh.P.Num();
        for(int R=0;R<4;++R)for(int J=0;J<=Files;++J)
        {
            const int K=J%Files;
            const double A=K*UE_DOUBLE_TWO_PI/Files,Far=Size*Reach[R]*Fate(Which,10*R+K,.86,1.12);
            const V Spoke(cos(A),sin(A),0.);
            Put(Foot+Spoke*Far+V(0,0,Size*Rise[R]),Spoke+V(0,0,Tilt[R]),
                Burnish(Tinted(Boughs,Leafage,.2+.2*R),Light[R]*Fate(Which,50+10*R+K,.84,1.12)));
        }
        Lace(First,Files+1);
        Close(Put(Foot+V(0,0,25.*Size),V(0,0,1),Tinted(Boughs,Newleaf,.6)),First+3*(Files+1),Files);
        for(int K=0;K<11;++K)
        {
            // They climb round it, and the last ones stand on top.
            const double A=2.4*K+Fate(Which,90),Share=(K+.5)/11.,Far=Size*17.*FMath::Sqrt(1.-Share*Share);
            const V Spoke(cos(A),sin(A),0.);
            Leaf(Foot+Spoke*(.86*Far)+V(0,0,Size*(7.+17.*Share)),(Spoke*(1.05-Share)+V(0,0,-.3+1.2*Share)).GetSafeNormal(),V(0,0,1)-Spoke*(Share-.3),
                Size*Fate(Which,91+K,9.,12.5),2.8*Size,Burnish(Leafage,.62+.3*Share),Tinted(Leafage,Newleaf,.15+.8*Share));
        }
    }

    // Stones laid end to end beside a line, facing it. Tall gives their height at a station.
    template<class FTall> void Course(const FContour& Line,double From,double To,double Off,FTall Tall,int Which) const
    {
        // There is no stone as short as that.
        if(To-From<12.)return;
        int K=0;
        for(double S=From;S<To-1.;++K)
        {
            double Span=Fate(Which,20+K,25.,47.);
            if(To-S-Span<16.)Span=To-S;
            const double Mid=S+.5*Span;
            Stone(Line.At(Mid,Off),Line.Fall(Mid)*(Off<0.?1.:-1.),V(.5*Span-.2,Fate(Which,60+K,6.4,8.2),Tall(Mid)*Fate(Which,100+K,.92,1.16)),
                100*Which+K,false);
            S+=Span;
        }
    }
    // A run of water. X is the station of a row, Y its level and Z how white it is. It lies flat
    // from side to side, and only its light is ruffled.
    void Water(const FContour& Line,TConstArrayView<V> Rows,double Near,double Far,int Which) const
    {
        constexpr int Files=3;
        const int First=Mesh.P.Num(),Last=Rows.Num()-1;
        for(int R=0;R<=Last;++R)for(int J=0;J<=Files;++J)
        {
            const V& Row=Rows[R];
            const V& Prior=Rows[FMath::Max(R-1,0)];
            const V& Next=Rows[FMath::Min(R+1,Last)];
            const double Slope=(Next.Y-Prior.Y)/(Next.X-Prior.X);
            const bool Bank=J==0 || J==Files;
            const FPaint Still=Burnish(Tinted(Brook,Shoal,Bank?.7:Fate(Which+J,400+R,.1,.5)),Fate(Which+J,440+R,.88,1.14));
            Put(On(Line.At(Row.X,FMath::Lerp(Near,Far,double(J)/Files)),Row.Y),
                V(Line.Ahead(Row.X)*(Fate(Which+J,480+R,-.07,.07)-Slope)+Line.Fall(Row.X)*Fate(Which+J,520+R,-.05,.05),1.),
                Tinted(Still,Whitewater,Row.Z*(Bank?.7:1.)));
        }
        Lace(First,Files+1);
    }
    // A wrinkle where it runs over something. It bows downstream, which is where Down points.
    void Riffle(const FContour& Line,double S,double Level,double Half,double Down) const
    {
        const int First=Mesh.P.Num();
        for(const int Row:{0,1})for(int J=-2;J<=2;++J)
        {
            const double T=.5*J,Arch=1.07-T*T;
            Put(On(Line.At(S+Down*Arch*(3.4+1.6*Row),Half*T),Level+.3),V(Line.Ahead(S)*(Down*(Row?.35:-.35)),1.),Tinted(Shoal,Whitewater,.6*Arch));
        }
        Lace(First,5);
    }
    // A channel that lies along the foot of a terrace, so its wall uphill is there already. Only the
    // stretch that is Bare needs one of its own. Start and Finish are its levels.
    void Channel(const FContour& Line,double Start,double Finish,double BareFrom,double BareTo,int Which) const
    {
        const double Long=Line.Long();
        auto Level=[&](double S){return FMath::Lerp(Start,Finish,S/Long);};
        auto Tall=[&](double S){return Level(S)+5.2;};
        Course(Line,0.,Long,20.5,Tall,Which);
        Course(Line,BareFrom,BareTo,-20.5,Tall,Which+1);
        TArray<V> Rows;
        const int Steps=FMath::RoundToInt32(Long/26.);
        // At either end it dips into a pool, under a gate or behind a stone.
        Rows.Add(V(-3.,Start-1.8,.45));
        for(int K=0;K<=Steps;++K)Rows.Add(V(Long*K/Steps,Level(Long*K/Steps),0.));
        Rows.Add(V(Long+3.,Finish-1.8,.45));
        Water(Line,Rows,-21.,17.,Which);
        int K=0;
        for(double S=30.;S<Long-20.;++K)
        {
            Riffle(Line,S,Level(S),Fate(Which,200+K,7.,11.),Finish>Start?-1.:1.);
            S+=Fate(Which,240+K,34.,120.);
        }
    }
    // The gully, a stair of pools between two walls. Sills are where it drops, and Levels has one
    // more than those. Gates take water out on the uphill side of its line, each through a gap.
    void Cascade(const FContour& Line,TConstArrayView<double> Sills,TConstArrayView<double> Levels,TConstArrayView<FVector2D> Gaps,int Which) const
    {
        const double Long=Line.Long();
        auto Level=[&](double S)
        {
            int K=0;
            while(K<Sills.Num() && S>Sills[K])++K;
            return Levels[K];
        };
        auto Tall=[&](double S){return Level(S)+5.4;};
        // Earth is heaped against the back of the walls and rounds off at every opening. The first
        // stretch comes out of the mound round the spring.
        auto Bank=[&](double From,double To,double Side)
        {
            const int Steps=FMath::Max(2,FMath::RoundToInt32((To-From)/25.)),First=Mesh.P.Num();
            for(int K=0;K<=Steps;++K)for(int R=0;R<3;++R)
            {
                const double S=FMath::Lerp(From,To,double(K)/Steps),Up=Level(S),Off=R==0?23.:R==1?37.:51.+Fate(Which+int(Side),700+K,-4.,6.);
                const bool Near=K==0 && From>0.,Far=K==Steps;
                Put(On(Line.At(S,Side*Off),Near || Far || R==2?-3.:R==0?Up+3.4:.6*Up+1.),
                    V(Line.Fall(S)*(Side*(R==0?.15:.7))+Line.Ahead(S)*(Near?-.6:Far?.6:0.),1.),
                    Burnish(Tinted(Loam,Mossed,Fate(Which+int(Side),740+3*K+R,.15,.8)),R==0?1.:.86));
            }
            Lace(First,3);
        };
        Course(Line,3.,Long,20.5,Tall,Which);
        Bank(-6.,Long,1.);
        double From=3.;
        for(int K=0;K<=Gaps.Num();++K)
        {
            const double To=K<Gaps.Num()?Gaps[K].X:Long;
            Course(Line,From,To,-20.5,Tall,Which+1+K);
            if(To-From>40.)Bank(From+6.,To-(K<Gaps.Num()?6.:0.),-1.);
            if(K<Gaps.Num())From=Gaps[K].Y;
        }
        TArray<V> Rows;
        double Start=-9.;
        for(int K=0;K<=Sills.Num();++K)
        {
            const bool Foot=K==Sills.Num();
            const double End=Foot?Long+13.:Sills[K];
            const int Steps=FMath::Max(1,FMath::RoundToInt32((End-Start-10.)/23.));
            for(int J=0;J<=Steps;++J)
            {
                const double S=FMath::Lerp(Start+(K?7.:0.),End-3.,double(J)/Steps);
                Rows.Add(V(S,Levels[K],K && !J?.55:0.));
            }
            // Far enough down each pool to clear the gates.
            if(K && !Foot)Riffle(Line,FMath::Lerp(Start,End,Fate(Which,800+K,.68,.84)),Levels[K],Fate(Which,810+K,7.,11.),1.);
            if(Foot)
            {
                Rows.Add(V(End+3.,Levels[K]-2.,.45));
                break;
            }
            const double Drop=Levels[K]-Levels[K+1];
            Rows.Add(V(End,Levels[K]-.1*Drop,.3));
            Rows.Add(V(End+2.4,Levels[K]-.55*Drop,.7));
            Rows.Add(V(End+4.2,Levels[K+1]+.4,1.));
            Start=End;
            // A rock in the lip parts the stream, now on one side and now on the other.
            if(K)Stone(Line.At(End-5.,K%2?7.:-6.),Line.Ahead(End),V(5.6,4.4,Levels[K]+2.2),Which*100+90+K,false);
        }
        Water(Line,Rows,-16.,16.,Which+9);
    }
    // Rings where water lands. Spot lies on the surface.
    void Rings(const V& Spot,double Start,double Gap,int Count) const
    {
        constexpr int Files=16;
        for(int N=0;N<Count;++N)
        {
            const int First=Mesh.P.Num();
            for(const int Row:{-1,0,1})for(int J=0;J<=Files;++J)
            {
                const double A=(J%Files)*UE_DOUBLE_TWO_PI/Files,Far=Start+Gap*(N+.2*Row)+.06*Start*sin(3.*A+2.*N);
                const V Spoke(cos(A),sin(A),0.);
                Put(Spot+Spoke*Far+V(0,0,Row?-.15:.55-.12*N),V(0,0,1)+Spoke*(.5*Row),Row?Tinted(Brook,Shoal,.7):Tinted(Shoal,Whitewater,.7-.25*N));
            }
            Lace(First,Files+1);
        }
    }
    // A pool in a ring of stones. It is open towards Mouth, by Gap to either side of that.
    void Basin(const FVector2D& Hub,double R,double Level,double Mouth,double Gap,int Which) const
    {
        const double Round=UE_DOUBLE_TWO_PI-2.*Gap;
        const int Count=FMath::RoundToInt32(Round*(R+6.)/34.);
        for(int K=0;K<Count;++K)
        {
            const double A=Mouth+Gap+Round*(K+.5)/Count;
            const FVector2D Way(cos(A),sin(A));
            Stone(Hub+Way*(R+5.),Way,V(.5*Round/Count*(R+5.)+.6,Fate(Which,10+K,7.,9.4),Level+Fate(Which,30+K,3.6,8.)),100*Which+K,false);
        }
        constexpr int Files=20;
        static constexpr double Reach[]={1.,.64,.3};
        const int First=Mesh.P.Num();
        for(int I=0;I<3;++I)for(int J=0;J<=Files;++J)
        {
            const double A=(J%Files)*UE_DOUBLE_TWO_PI/Files;
            const FVector2D Way(cos(A),sin(A));
            Put(On(Hub+Way*(Reach[I]*(R+1.5)),Level),V(Way*(I==1?.05*sin(3.*A+Which):I==2?-.04*cos(2.*A):0.),1.),Tinted(Brook,Shoal,I==0?.75:I==1?.4:.12));
        }
        Lace(First,Files+1);
        Close(Put(On(Hub,Level),V(0,0,1),Burnish(Brook,.8)),First+2*(Files+1),Files);
    }
    // The hill, banked up against a pool that stands higher than the ground. It starts inside the
    // bank of the gully and rounds off at the other end.
    void Mound(const FVector2D& Hub,double R,double Level,double From,double To,int Which) const
    {
        static constexpr double Out[]={8.,18.,30.,41.},Rise[]={.86,.62,.28,0.},Lean[]={.2,.6,.8,.7};
        const int Steps=FMath::RoundToInt32((To-From)*(R+30.)/24.),First=Mesh.P.Num();
        for(int K=0;K<=Steps;++K)for(int J=0;J<4;++J)
        {
            const double A=FMath::Lerp(From,To,double(K)/Steps);
            const FVector2D Way(cos(A),sin(A));
            const double Up=J==3 || K==Steps?-3.:Level*Rise[J]*Fate(Which,300+4*K+J,.9,1.1);
            Put(On(Hub+Way*(R+Out[J]+(J==3?Fate(Which,420+K,-4.,6.):0.)),Up),V(Way*Lean[J],1.),
                Burnish(Tinted(Loam,Mossed,Fate(Which,480+4*K+J,.3,.95)),J?Fate(Which,600+4*K+J,.84,1.08):.8));
        }
        Lace(First,4);
    }
    // A thread of water from the end of a cane down to a pool, and the rings where it lands.
    void Spout(const FVector2D& Lip,const FVector2D& Way,double High,double Level) const
    {
        TArray<V> Line;
        for(int K=0;K<=5;++K)
        {
            const double T=.2*K;
            Line.Add(B.At(On(Lip+Way*(9.*T-1.),FMath::Lerp(High,Level-.6,T*T))));
        }
        Limb(Mesh,Line,[](double S){return 1.35-.6*S;},6,Tinted(Shoal,Whitewater,.55));
        Rings(On(Lip+Way*8.,Level),3.4,3.8,2);
    }

    // A sluice. Its board hangs between two posts and has been drawn up by a hand, so water slides
    // out of the gully at High and down to the channel at Low.
    void Sluice(const FVector2D& From,double High,const FVector2D& To,double Low,int Which) const
    {
        static constexpr double Share[]={-.35,0.,.3,.6,.92,1.3},Drop[]={0.,0.,.1,.6,.97,1.},Half[]={11.,10.,8.6,8.,9.6,12.5},
            White[]={0.,.1,.35,.6,.85,.15};
        const FVector2D Way=(To-From).GetSafeNormal(),Side(-Way.Y,Way.X);
        const double Long=(To-From).Size();
        const int First=Mesh.P.Num();
        for(int R=0;R<6;++R)for(const int J:{-1,0,1})
        {
            const int Prior=FMath::Max(R-1,0),Next=FMath::Min(R+1,5);
            const double Lean=(High-Low)*(Drop[Next]-Drop[Prior])/(Long*(Share[Next]-Share[Prior]));
            Put(On(FMath::Lerp(From,To,Share[R])+Side*(J*Half[R]),FMath::Lerp(High,Low,Drop[R])+.35),V(Way*Lean+Side*(.14*J),1.),
                Tinted(Tinted(Brook,Shoal,.6),Whitewater,White[R]*(J?.65:1.)));
        }
        Lace(First,3);
        const FQuat Pose=B.Turn(FQuat(V::UpVector,FMath::Atan2(Way.Y,Way.X)));
        const FVector2D Frame=From+Way*7.;
        for(const int S:{-1,1})
        {
            Stone(FMath::Lerp(From,To,.62)+Side*(S*16.4),Side*double(-S),V(.42*Long,5.8,FMath::Lerp(High,Low,.55)+4.6),Which*10+S,false);
            Mesh.Box(B.At(On(Frame+Side*(S*13.8),.5*High+7.)),V(2.,2.,.5*High+13.),Oak,Pose);
            const V Rod[]={B.At(On(Frame+Side*(S*6.),High+13.)),B.At(On(Frame+Side*(S*6.),High+21.))};
            Limb(Mesh,Rod,[](double){return .8;},5,Gilt);
        }
        Mesh.Box(B.At(On(Frame,High+8.4)),V(1.1,11.7,6.),Honey,Pose);
        Mesh.Box(B.At(On(Frame,High+21.4)),V(2.7,18.6,1.9),Cinnabar,Pose);
        Boss(Mesh,B.At(On(Frame,High+23.1)),B.Heading,{{2.6,0.,Burnish(Gilt,.7)},{2.8,1.,Gilt},{1.7,2.,Gilt},{0.,2.4,Burnish(Gilt,1.1)}},10);
    }
    // A stone front with a low arch, where a channel goes under a path. Out is where it looks.
    void Culvert(const FVector2D& Spot,const FVector2D& Out,double Level) const
    {
        const V Face(Out,0.);
        const FQuat Lie=B.Turn(Facing(Face));
        const V Mouth=On(Spot,Level-1.)+Face*7.5;
        Mesh.Box(B.At(On(Spot,5.4)),V(27.,11.6,7.),Fieldstone,Lie);
        Mesh.Box(B.At(On(Spot,18.8)+Face*.8),V(30.,1.9,9.6),Slate,Lie);
        // The dark goes on behind the arch, whose stones stand a little proud. Every other one is dark
        // as well.
        Mesh.Lathe(B.At(Mouth),0,0,10.4,0,FPaint(Burnish(Brook,.3).Color,.6f),12,0,UE_DOUBLE_PI,Lie);
        for(int K=0;K<7;++K)
        {
            const double From=K*UE_DOUBLE_PI/7.+.02,To=(K+1)*UE_DOUBLE_PI/7.-.02;
            const FPaint Hue=K%2?Tinted(Fieldstone,Slate,.7):Burnish(Fieldstone,1.08);
            Mesh.Lathe(B.At(Mouth+Face*1.4),0,0,12.4,8.,Hue,2,From,To,Lie);
            Mesh.Lathe(B.At(Mouth),-.6,1.4,12.4,12.4,Burnish(Hue,.8),2,From,To,Lie);
        }
    }

    // A cane of bamboo with its joints.
    void Cane(const V& From,const V& To,double R,int Joints,const FPaint& Hue=Bamboo) const
    {
        TArray<V> Line;
        for(int K=0;K<=4*Joints;++K)Line.Add(B.At(FMath::Lerp(From,To,K/(4.*Joints))));
        // Halfway along every length there is a ridge.
        Limb(Mesh,Line,[&](double S){return R*(FMath::Abs(FMath::Frac(S*Joints)-.5)<.06?1.22:.96);},7,Hue);
    }
    // A flag, let into the ground so that nobody trips.
    void Step(const FVector2D& Spot,double R,int Which) const
    {
        constexpr int Corners=9;
        const FPaint Hue=Burnish(Tinted(Fieldstone,Slate,Fate(Which,1,0.,.8)),Fate(Which,2,.92,1.08));
        const double Turn=Fate(Which,3,0.,UE_DOUBLE_TWO_PI);
        const V Foot=On(Spot,0.);
        auto Rim=[&](int K,double Grown,double Up)
        {
            const double A=Turn+(K%Corners)*UE_DOUBLE_TWO_PI/Corners;
            return Foot+V(cos(A),sin(A),0.)*(R*Fate(Which,10+K%Corners,.84,1.1)+Grown)+V(0,0,Up);
        };
        const int Hub=Put(Foot+V(0,0,2.4),V(0,0,1),Hue);
        for(int K=0;K<=Corners;++K)Put(Rim(K,0.,2.4),V(0,0,1),Hue);
        Close(Hub,Hub+1,Corners);
        const int First=Mesh.P.Num();
        for(const int Row:{0,1})for(int K=0;K<=Corners;++K)
            Put(Rim(K,2.4*Row,Row?-2.5:2.4),Rim(K,0.,0.)-Foot+V(0,0,.6*R),Burnish(Tinted(Hue,Mossed,.5*Row),Row?.7:.9));
        Lace(First,Corners+1);
    }
    // A mat of split rush, bound at both ends.
    void Mat(const FVector2D& Spot,double Yaw,double HalfX,double HalfY) const
    {
        constexpr int Files=16;
        const FVector2D Along(cos(Yaw),sin(Yaw)),Side(-Along.Y,Along.X);
        const int First=Mesh.P.Num();
        for(int R=0;R<4;++R)for(int J=0;J<=Files;++J)
        {
            const bool Low=R==0 || R==3 || J==0 || J==Files,Bound=J<2 || J>Files-2;
            const double X=J==0?-HalfX-.6:J==Files?HalfX+.6:HalfX*(2.*(J-1)/(Files-2)-1.),Y=R==0?-HalfY-.6:R==1?-HalfY:R==2?HalfY:HalfY+.6;
            Put(On(Spot+Along*X+Side*Y,Low?-.8:1.8),V(Side*(R==0?-1.:R==3?1.:0.)+Along*(J==0?-1.:J==Files?1.:J%2?-.24:.24),1.),
                Bound?FPaint(Cinnabar.Color,.94f):FPaint(Burnish(Bamboo,J%2?.76:.98).Color,.94f));
        }
        Lace(First,Files+1);
    }
    // A round tray of split bamboo with the morning's leaves spread out to wither.
    void Tray(const FVector2D& Spot,double R,int Which) const
    {
        constexpr int Files=16;
        const V Foot=On(Spot,1.4);
        Boss(Mesh,B.At(Foot),B.Heading,{{.94*R,0.,Burnish(Bamboo,.6)},{R,2.8,Burnish(Bamboo,.9)},{1.03*R,3.9,Burnish(Bamboo,1.16)},
            {.96*R,3.8,Bamboo},{.9*R,1.8,Burnish(Bamboo,.7)}},22);
        const int First=Mesh.P.Num();
        for(int I=0;I<3;++I)for(int J=0;J<=Files;++J)
        {
            const int K=J%Files;
            const double A=K*UE_DOUBLE_TWO_PI/Files,Far=R*(.92-.3*I)*(I?Fate(Which,10*I+K,.88,1.12):1.);
            const V Spoke(cos(A),sin(A),0.);
            Put(Foot+Spoke*Far+V(0,0,1.9+.95*I*Fate(Which,50+10*I+K,.6,1.4)),V(0,0,1)+Spoke*Fate(Which,90+10*I+K,-.3,.4),
                Burnish(Tinted(Boughs,Leafage,.35+.2*I),Fate(Which,130+10*I+K,.78,1.16)));
        }
        Lace(First,Files+1);
        Close(Put(Foot+V(0,0,4.),V(0,0,1),Tinted(Boughs,Leafage,.8)),First+2*(Files+1),Files);
        for(int K=0;K<16;++K)
        {
            const double A=2.4*K+Fate(Which,170),Far=R*.8*FMath::Sqrt((K+.5)/16.),Turn=UE_DOUBLE_TWO_PI*Fate(Which,171+K);
            Leaf(Foot+V(Far*cos(A),Far*sin(A),4.1-1.4*Far/R),V(cos(Turn),sin(Turn),.16).GetSafeNormal(),V(0,0,1),Fate(Which,190+K,5.5,8.),1.7,
                Burnish(Leafage,.8),Tinted(Leafage,K%3?Newleaf:Fallow,.6));
        }
    }
};

// Where all of it goes. Every row is a line of marks on the plan, and so is every channel. The way
// up to the side door, the flank stair and the foot of the grand stair stay open.
void FTroupe::Terraces()
{
    if(!Ornate)return;
    auto& Mesh=B.Art(Fields);
    const FTeaGarden Tea{B,Mesh};
    // A bed, its wall and its hedge. A Free one has open ground uphill. Between From and To its new
    // leaves are in the basket already.
    auto Plant=[&](const FContour& Line,int Which,double Vigour,double Fresh,double Tall,bool Free=false,bool Blooms=false,
                   double From=0.,double To=0.)
    {
        Tea.Bed(Line,Which,Tall);
        Tea.Kerb(Line,Which,Tall,Free);
        Tea.Hedge(FHedgerow(Line,Which,Vigour),Fresh,From,To,Blooms);
    };

    // West of the lane that leads to the side door. The lower rows reach further round the corner of
    // the house, and the lowest is only a remnant.
    static constexpr double WestA[][2]={{-150,-993},{-340,-978},{-560,-990},{-800,-972},{-1010,-984},{-1148,-960}};
    static constexpr double WestB[][2]={{-134,-1138},{-330,-1122},{-560,-1131},{-740,-1108},{-822,-1092}};
    static constexpr double WestC[][2]={{-116,-1252},{-330,-1240},{-560,-1243},{-780,-1212},{-950,-1146},{-1088,-1074}};
    static constexpr double WestD[][2]={{-128,-1398},{-330,-1384},{-560,-1380},{-740,-1336},{-862,-1282}};
    static constexpr double WestE[][2]={{-118,-1518},{-330,-1500},{-540,-1484},{-740,-1442},{-920,-1354},{-1075,-1247},
        {-1215,-1125},{-1330,-986},{-1404,-872}};
    static constexpr double WestF[][2]={{-124,-1652},{-290,-1636},{-432,-1604}};
    Plant(Survey(WestA),11,1.,.9,15.,true);
    Plant(Survey(WestB),12,.94,.55,14.,false,true);
    Plant(Survey(WestC),13,1.04,1.,16.);
    Plant(Survey(WestD),14,.97,.9,15.,false,false,0.,1.e4);
    Plant(Survey(WestE),15,1.06,.85,21.);
    Plant(Survey(WestF),16,.95,.7,22.);

    // East of it, as far as the gully.
    static constexpr double EastA[][2]={{112,-994},{300,-984},{470,-996},{636,-985}};
    static constexpr double EastB[][2]={{130,-1138},{330,-1126},{520,-1134},{676,-1116}};
    static constexpr double EastC[][2]={{116,-1254},{330,-1243},{520,-1247},{672,-1223}};
    static constexpr double EastD[][2]={{224,-1394},{370,-1386},{520,-1384},{692,-1352}};
    static constexpr double EastE[][2]={{118,-1520},{330,-1502},{520,-1490},{682,-1452}};
    static constexpr double EastF[][2]={{126,-1652},{310,-1633},{486,-1589}};
    Plant(Survey(EastA),21,.98,.7,14.,true);
    Plant(Survey(EastB),22,1.03,1.,15.);
    Plant(Survey(EastC),23,1.,.95,16.,false,false,-1.,215.);
    Plant(Survey(EastD),24,.95,.6,15.,false,true);
    Plant(Survey(EastE),25,1.05,.9,17.);
    Plant(Survey(EastF),26,.96,.8,22.);

    // Beyond the gully they swing round towards the grand stair.
    static constexpr double BendA[][2]={{850,-1092},{950,-1064},{1055,-990},{1126,-908}};
    static constexpr double BendB[][2]={{842,-1214},{985,-1174},{1110,-1090},{1220,-964},{1288,-866}};
    static constexpr double BendC[][2]={{848,-1354},{960,-1340},{1080,-1264},{1200,-1153},{1310,-1027},{1390,-914}};
    Plant(Survey(BendA),27,.96,.8,15.,true);
    Plant(Survey(BendB),28,1.02,1.,16.);
    Plant(Survey(BendC),29,1.04,.85,22.);

    // On the other side of the path, where they are the first thing that visitors see.
    static constexpr double FrontA[][2]={{1252,294},{1290,480},{1268,680},{1190,870},{1082,1038}};
    static constexpr double FrontB[][2]={{1404,290},{1437,470},{1416,700},{1324,924},{1196,1112}};
    static constexpr double FrontC[][2]={{1530,288},{1558,470},{1522,676},{1494,738}};
    Plant(Survey(FrontA),31,1.,1.,16.,true);
    Plant(Survey(FrontB),32,1.05,.8,17.);
    Plant(Survey(FrontC),33,.95,.95,22.,false,true);

    // Behind the flank stair lie the young ones, each by itself in the open soil. Some of them still
    // need a stake.
    auto Nurse=[&](const FContour& Line,int Which,double Tall)
    {
        Tea.Bed(Line,Which,Tall,true);
        if(Tall>10.)Tea.Kerb(Line,Which,Tall,false);
        const double Up=.33*Tall+3.6;
        int K=0;
        for(double S=20.;S<Line.Long()-14.;++K)
        {
            const FVector2D Spot=Line.At(S,Fate(Which,700+K,-5.,5.));
            Tea.Sapling(Spot,Up,Fate(Which,720+K,.72,1.06),100*Which+K);
            if(Fate(Which,740+K)<.42)
            {
                const FVector2D Beside=Spot+Line.Ahead(S)*(K%2?8.:-8.);
                Tea.Cane(Tea.On(Beside,Up-8.),Tea.On(Beside+Line.Fall(S)*Fate(Which,780+K,-3.,3.),Up+Fate(Which,800+K,29.,36.)),.8,1);
            }
            S+=Fate(Which,760+K,54.,74.);
        }
    };
    static constexpr double YoungA[][2]={{-470,986},{-640,972},{-820,990},{-1010,968},{-1130,984}};
    static constexpr double YoungB[][2]={{-462,1108},{-640,1094},{-840,1106},{-1024,1082}};
    static constexpr double YoungC[][2]={{-560,1228},{-720,1216},{-904,1196}};
    Nurse(Survey(YoungA),35,7.);
    Nurse(Survey(YoungB),36,7.);
    Nurse(Survey(YoungC),37,17.);

    // The water. A spring comes out between the rocks under the wall and fills the gully, which steps
    // down to a soak. Each of the first two channels leaves it by a sluice and runs west. The upper one
    // dips under the lane and waters the far side too, and the lower ends in a pool to fill a can from.
    static constexpr double Stair[][2]={{745,-1042},{768,-1120},{748,-1235},{776,-1350},{754,-1440}};
    static constexpr double Upper[][2]={{101,-1064},{300,-1054},{470,-1066},{640,-1056},{712,-1061}};
    static constexpr double Under[][2]={{-101,-1064},{-340,-1048},{-560,-1060},{-668,-1052}};
    static constexpr double Lower[][2]={{184,-1338},{330,-1313},{520,-1317},{664,-1293},{724,-1291}};
    const FContour Gully=Survey(Stair),First=Survey(Upper),Beyond=Survey(Under),Second=Survey(Lower);
    const FVector2D Spring(745.,-1000.);
    const double Sills[]={4.,92.,205.,318.,Gully.Long()-9.},Levels[]={21.7,19.,14.,9.,4.6,3.1};
    const FVector2D Gaps[]={FVector2D(6.,34.),FVector2D(241.,269.)};
    Tea.Basin(Spring,43.,21.5,-UE_DOUBLE_HALF_PI,.44,41);
    Tea.Mound(Spring,43.,21.5,.44-UE_DOUBLE_HALF_PI,3.29,41);
    Tea.Boulder(FVector2D(706.,-949.),V(25.,18.,31.),.65,71);
    Tea.Boulder(FVector2D(783.,-946.),V(28.,19.,37.),2.53,72);
    Tea.Boulder(FVector2D(745.,-936.),V(23.,16.5,44.),.1,73);
    Tea.Cane(Tea.On(FVector2D(746.,-938.),34.),Tea.On(FVector2D(746.,-969.),31.8),2.6,1);
    Tea.Spout(FVector2D(746.,-969.),FVector2D(0.,-1.),31.2,21.5);
    Tea.Cascade(Gully,Sills,Levels,Gaps,42);
    Tea.Basin(FVector2D(752.,-1478.),38.,2.8,UE_DOUBLE_HALF_PI,.44,45);

    Tea.Channel(First,4.7,5.6,First.Long()-104.,First.Long()-6.,51);
    Tea.Course(First,10.,44.,-20.5,[](double){return 10.;},53);
    Tea.Sluice(Gully.At(20.,-10.),19.,First.At(First.Long()-8.),5.6,66);
    Tea.Culvert(FVector2D(104.,-1063.),FVector2D(1.,0.),4.7);
    Tea.Culvert(FVector2D(-104.,-1063.),FVector2D(-1.,0.),4.5);
    Tea.Channel(Beyond,4.5,3.6,11.,79.,55);
    Tea.Stone(Beyond.At(Beyond.Long()+7.),Beyond.Ahead(Beyond.Long())*-1.,V(19.,6.5,10.),57,false);

    Tea.Channel(Second,3.8,5.4,Second.Long()-86.,Second.Long()-6.,58);
    Tea.Course(Second,2.,104.,-20.5,[](double){return 9.5;},60);
    Tea.Sluice(Gully.At(255.,-8.),9.,Second.At(Second.Long()-8.),5.4,67);
    Tea.Basin(FVector2D(161.6,-1354.8),28.,3.5,.6435,.55,46);

    // The third has a source of its own. Bamboo on crossed sticks brings it down to a trough, and it
    // comes out by the path.
    static constexpr double Along[][2]={{1324,292},{1360,482},{1337,697},{1254,903},{1131,1090}};
    const FContour Third=Survey(Along);
    const FVector2D Trough(1122.,1112.),Source(1030.,1242.),Lip(1114.,1124.),Way=(Lip-Source).GetSafeNormal(),Side(-Way.Y,Way.X);
    Tea.Channel(Third,4.,8.2,Third.Long()-66.,Third.Long()-4.,62);
    Tea.Course(Third,2.,36.,-20.5,[](double){return 9.4;},64);
    Tea.Basin(FVector2D(1327.6,264.),28.,3.7,1.7,.55,47);
    Tea.Basin(Trough,24.,8.5,-1.18,.5,48);
    Tea.Boulder(Source-Way*21.,V(24.,19.,43.),.6,74);
    Tea.Boulder(Source-Way*3.-Side*24.,V(19.,15.,27.),2.1,75);
    Tea.Cane(Tea.On(Source-Way*9.,35.6),Tea.On(Lip,30.6),2.6,4);
    Tea.Spout(Lip,Way,29.9,8.5);
    for(const double Share:{.36,.78})
    {
        // The pipe lies in the fork, clear of both sticks, and they are lashed where they cross.
        const FVector2D Fork=FMath::Lerp(Source,Lip,Share);
        const double High=FMath::Lerp(35.,30.6,Share);
        for(const int S:{-1,1})
            Tea.Cane(Tea.On(Fork-Side*(S*12.5)+Way*(S*1.3),-5.),Tea.On(Fork+Side*(S*7.3)+Way*(S*1.3),High+7.),1.3,2);
        Tea.Cane(Tea.On(Fork,High-11.4),Tea.On(Fork,High-8.),2.5,1,Cinnabar);
    }

    // The lane, for feet that know the way.
    double Next=-906.;
    for(int K=0;Next>-1720.;++K)
    {
        Tea.Step(FVector2D(Fate(801,K,-15.,15.),Next),Fate(801,30+K,25.,32.),810+K);
        Next-=Fate(801,60+K,62.,78.);
    }
    Tea.Marker(FVector2D(-92.,-1322.),FVector2D(.971,-.24),V(15.,9.,33.),8.6,76);
    Tea.Marker(FVector2D(104.,-1440.),FVector2D(-.971,-.24),V(14.,9.,30.),-8.6,77);
    Tea.Marker(FVector2D(1466.,240.),FVector2D(.451,-.892),V(16.,9.5,35.),8.6,78);

    // Masks that came out wrong in the shop keep the birds off the new leaves, with clappers for a
    // windy day.
    auto Scarer=[&](const FVector2D& Spot,const FVector2D& Look,const FPaint& Face,const FPaint& Brow,const FPaint& Cheek,const FMood& Mood)
    {
        const FVector2D Out=Look.GetSafeNormal(),Arm(-Out.Y,Out.X),Post=Spot-Out*1.5,Bar=Post-Out*2.3;
        Tea.Cane(Tea.On(Post,-8.),Tea.On(Post,48.),1.4,3);
        Tea.Cane(Tea.On(Bar-Arm*19.,44.4),Tea.On(Bar+Arm*19.,45.6),.95,2);
        Tea.Cane(Tea.On(Post-Out*1.1,43.),Tea.On(Post-Out*1.1,47.),2.8,1,Cinnabar);
        for(const int S:{-1,1})
        {
            const FVector2D Knot=Bar+Arm*(S*15.5);
            Pole(Fields,Tea.On(Knot,45.),Tea.On(Knot,40.5),.35,Plum,4);
            Tea.Cane(Tea.On(Knot,41.),Tea.On(Knot,S<0?27.:30.5),1.5,1);
        }
        Visage(Mesh,Tea.On(Spot,37.),Facing(V(Out,0.)),10.5,13.5,2.,Face,Brow,Cheek,Mood);
    };
    Scarer(FVector2D(1412.,232.),FVector2D(.94,-.34),Vermilion,Plum,Gilt,{-.7,1.,0.});
    Scarer(FVector2D(-122.,-1190.),FVector2D(.35,-.94),Spume,Soot,Vermilion,{.9,.2,.6});
    Scarer(FVector2D(1330.,-868.),FVector2D(.96,-.28),Mint,Malachite,Gilt,{-.5,-.7,.4});

    // The morning's leaves wither on a mat beside the gate, and the baskets wait where picking stopped.
    Tea.Mat(FVector2D(1120.,368.),1.35,62.,46.);
    Tea.Tray(FVector2D(1112.,331.),22.,81);
    Tea.Tray(FVector2D(1095.,390.),19.,82);
    Tea.Tray(FVector2D(1149.,386.),20.,83);

    // Whatever likes wet feet has found the water by itself. Up is how high the ground is there.
    struct FGuest
    {
        const TCHAR* Species;
        double X,Y,Up,Size;
    };
    static constexpr FGuest Guests[]={{TEXT("Creel"),98.,-1194.,0.,.9},{TEXT("Creel"),-90.,-1122.,0.,.82},{TEXT("Creel"),1060.,286.,0.,.94},
        {TEXT("Creel"),-394.,1040.,0.,.86},{TEXT("Fern"),688.,-928.,-3.,.8},{TEXT("Fern"),828.,-944.,-3.,.9},{TEXT("Caltha"),812.,-1006.,6.,.76},
        {TEXT("Caltha"),716.,-1520.,-3.,.88},{TEXT("Butterbur"),824.,-1458.,-3.,.82},{TEXT("Caltha"),126.,-1402.,-3.,.8},
        {TEXT("Fern"),-700.,-1046.,-3.,.7},{TEXT("Fern"),-896.,-1258.,-3.,.86},{TEXT("Willowherb"),530.,-1574.,-3.,.84},
        {TEXT("Willowherb"),-480.,-1588.,-3.,.9},{TEXT("Caltha"),1372.,244.,-3.,.72},{TEXT("Butterbur"),1284.,230.,-3.,.74},
        {TEXT("Caltha"),1162.,1130.,-3.,.8},{TEXT("Fern"),980.,1214.,-3.,.84},{TEXT("Willowherb"),1050.,1276.,-3.,.78}};
    for(const FGuest& Each:Guests)
        B.Site.Canopy.Add(Each.Species,B.At(Tea.On(FVector2D(Each.X,Each.Y),Each.Up)),.37*Each.X+.11*Each.Y,Each.Size);
}

// Five rooms. A chest needs a clear 110 by 120 and is opened from 136 in front of it. Every
// walk leaves at least 25 cm on each side of the capsule that will be sent along it. The
// closest is 27, on the ground beside the backstage stair.
void FTroupe::Routes()
{
    constexpr double Quarter=UE_DOUBLE_HALF_PI;
    // Backstage, by the stage door or through the +Y arcade.
    B.Chest(V(-930,750,0),-Quarter);
    B.Walk({V(-1600,480,0),V(-1040,480,0),V(-930,610,0)});
    B.Walk({V(1600,0,0),V(940,0,0),V(420,0,0),V(300,300,0),V(300,630,0),V(-800,630,0),V(-930,610,0)});

    // The fly loft. Over the stage, in at the mouth, and up the stair behind it.
    B.Chest(V(-1180,700,Loft),-Quarter,LoftFloor[2]);
    B.Walk({V(1600,0,0),V(940,0,0),V(420,0,0),V(60,-320,0),V(-160,-320,0),V(-304,-320,Stage),V(-380,-320,Stage),
            V(-440,-160,Stage),V(-640,0,Stage),V(-830,0,Stage),V(-974,0,0),V(-1000,0,0),V(-1000,-160,0),V(-950,-260,0),
            V(-950,-560,0),V(-1160,-560,0),V(-1160,-430,0),V(-1160,74,Loft),V(-1160,200,Loft),V(-1180,564,Loft)});

    // The -Y balcony, by the grand stair.
    B.Chest(V(60,-762,Loft),Quarter,Balcony[0][0]);
    B.Walk({V(1580,-640,0),V(1404,-690,0),V(896,-690,Loft),V(780,-680,Loft),V(300,-640,Loft),V(60,-626,Loft)});

    // The +Y balcony, by the flank stair, or from the other one behind the mask.
    B.Chest(V(0,762,Loft),-Quarter,Balcony[1][0]);
    B.Walk({V(-330,1180,0),V(-180,965,0),V(-104,965,0),V(404,965,Loft),V(505,965,Loft),V(505,680,Loft),V(200,630,Loft),V(0,626,Loft)});
    B.Walk({V(1580,-640,0),V(1404,-690,0),V(896,-690,Loft),V(780,-680,Loft),V(300,-640,Loft),V(60,-620,Loft),V(-200,-640,Loft),
            V(-820,-655,Loft),V(-930,-600,Loft),V(-930,600,Loft),V(-820,655,Loft),V(-200,640,Loft),V(0,626,Loft)});

    // The mask maker's shop, from the court or by the side door.
    B.Chest(V(800,-690,0),UE_DOUBLE_PI);
    B.Walk({V(1600,0,0),V(940,0,0),V(420,-60,0),V(300,-300,0),V(300,-680,0),V(664,-690,0)});
    B.Walk({V(0,-1300,0),V(0,-690,0),V(300,-680,0),V(664,-690,0)});
}
}

void Playhouse(FNightLandscape& Site,FVector Origin,double Yaw)
{
    PlayhouseArt::FTroupe Troupe(Site,Origin,Yaw);
    // Each part comes after whatever it rests on.
    Troupe.Court();
    Troupe.House();
    Troupe.Platform();
    Troupe.Upstairs();
    Troupe.Persona();
    Troupe.GreatWave();
    Troupe.Galleries();
    Troupe.Boxes();
    Troupe.Approaches();
    Troupe.Gate();
    Troupe.Scenery();
    Troupe.Workshop();
    Troupe.Garlands();
    Troupe.Terraces();
    Troupe.Routes();
}
}
