#include <initializer_list>
#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// A tea roaster beside the road, in three editions. Plan in local centimetres, with the road
// at +X. Every edition has this plan, these sockets and the same colliders below the roof.
//
//   Z 0    X -590..230, Y -490..165   roasting hall, with the kiln on its -Y wall
//          X -590..230, Y  195..490   leaf store, with a hatch to the porch
//          X  260..460                porch, open under the terrace
//   Z 330  X -590..-190, Y -490..210  tasting room, below the great roof and the teapot
//          the rest of X -620..460, Y -520..520 is an open terrace round the drying racks
//
// On the ground the ways in are the front door, the hatch, the rear door and a side door in
// the store. Two broad flights climb under the open sky, one from the road and one along the
// +Y flank to a landing.
//
// Every slab names the walls and posts that touch its underside, and falls with the last of
// them. Panels, colliders, supports, sockets and walks never depend on whether this process
// can draw. Only ornament is skipped on a headless host.
namespace ShoalArt
{
void Kettle(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);

namespace KettleArt
{
using V=FVector;
using Paint=Reef::FPaint;
using FMesh=Reef::FReefMesh;
using Part=ENightPart;

constexpr double DeckZ=330.;    // finished height of the terrace and the tasting room
constexpr double JoistZ=306.;   // top of the ground walls, underside of the deck
constexpr double DoorZ=262.;    // clear height of the doors below
constexpr double ArchZ=592.;    // the same for the doors above
constexpr double PlateZ=676.;   // top of the upper walls
constexpr double EaveZ=628.;    // lip of the great roof, away from its corners
constexpr double Tau=UE_DOUBLE_TWO_PI,Quarter=UE_DOUBLE_HALF_PI;

struct FLivery
{
    uint32 Frame,Board,Clay,Tile,Glaze,Copper,Cloth,Trim,Lamp;
    double Rise,Kick;           // of the great roof: at the ridge, and extra at its corners
};
constexpr FLivery Liveries[3]=
{
    {0x71392a,0xb97342,0xf8e5bd,0x23242f,0x41445a,0xe0803f,0xd8452f,0xf6b94f,0xff7434,280.,66.},
    {0x4c2b3b,0xa7663f,0xfad9a8,0x1b2938,0x355069,0xe08a5c,0x1f8088,0xf7c765,0xffa02e,304.,88.},
    {0x69472b,0xca8c4b,0xfdeed6,0x1f2b28,0x3d574e,0xd0733a,0x7b3f74,0xb5c94f,0xff5f4a,262.,78.}
};

const Paint Reed(0xf0cf8a,.86f),Rush(0xb97f3e,.9f),Stone(0x7b7189,.9f),Slate(0x5a516c,.88f);
const Paint Brick(0xb4553a,.86f),Soot(0x2b2230,.84f),Cream(0xfff1d2,.76f),Vapour(0xfff4e2,.7f,0.f,.45f);
const Paint PaperLit(0xffd590,.62f,0.f,.72f),Ember(0xff8a34,.5f,0.f,1.6f),Porcelain(0xe9f0ea,.3f);
// Leaf as it is picked, steamed, dried and roasted.
const Paint Leaves[4]={Paint(0x8fbe42,.92f),Paint(0x4a9358,.92f),Paint(0xc08d36,.92f),Paint(0x733d27,.92f)};

// Repeatable scatter from 0 to 1. Only ornament uses it.
double Stray(int K)
{
    return FMath::Frac(FMath::Abs(sin(K*12.9898+4.1414))*43758.5453);
}

// The same paint, lighter or darker. Alpha is its glow, so that stays.
Paint Shade(Paint Hue,double Much)
{
    const float K=float(Much);
    Hue.Color.R*=K;
    Hue.Color.G*=K;
    Hue.Color.B*=K;
    return Hue;
}

// ---- Surfaces. All of these take world points. ---------------------------------------

// One flat facet. Its corners go round in order, and Toward tells which face is out.
void Facet(FMesh& Mesh,V P0,V P1,V P2,V P3,const Paint& Hue,V Toward)
{
    V Face=((P2-P0)^(P3-P1)).GetSafeNormal();
    const bool Back=(Face|Toward)<0.;
    if(Back)Face=-Face;
    const int K=Mesh.P.Num();
    for(const V& P:{P0,P1,P2,P3})Mesh.Vertex(P,Face,Hue);
    if(Back){Mesh.Tri(K,K+1,K+2);Mesh.Tri(K,K+2,K+3);}
    else {Mesh.Tri(K,K+2,K+1);Mesh.Tri(K,K+3,K+2);}
}

// A smooth open sheet over rows of points, Across to a row. Hues has a paint for each point,
// or one for all of them.
void Sheet(FMesh& Mesh,TConstArrayView<V> Grid,int Across,TConstArrayView<Paint> Hues,V Toward)
{
    const int Rows=Grid.Num()/Across,First=Mesh.P.Num();
    TArray<V> Lean;
    Lean.Init(V::ZeroVector,Grid.Num());
    V Sum=V::ZeroVector;
    for(int R=0;R+1<Rows;++R)for(int J=0;J+1<Across;++J)
    {
        const int K=R*Across+J;
        const V Face=(Grid[K+Across+1]-Grid[K])^(Grid[K+Across]-Grid[K+1]);
        for(const int Corner:{K,K+1,K+Across,K+Across+1})Lean[Corner]+=Face;
        Sum+=Face;
    }
    const bool Back=(Sum|Toward)<0.;
    for(int I=0;I<Grid.Num();++I)
        Mesh.Vertex(Grid[I],Lean[I].GetSafeNormal()*(Back?-1.:1.),Hues[Hues.Num()>1?I:0]);
    for(int R=0;R+1<Rows;++R)for(int J=0;J+1<Across;++J)
    {
        const int P0=First+R*Across+J,P1=P0+1,P2=P0+Across+1,P3=P0+Across;
        if(Back){Mesh.Tri(P0,P1,P2);Mesh.Tri(P0,P2,P3);}
        else {Mesh.Tri(P0,P2,P1);Mesh.Tri(P0,P3,P2);}
    }
}
// The same for a skin that closes on itself. Each row goes once round, anticlockwise to anyone the
// rows run towards, and has one paint.
void Sleeve(FMesh& Mesh,TConstArrayView<V> Grid,int Around,TConstArrayView<Paint> Hues)
{
    const int Rows=Grid.Num()/Around,First=Mesh.P.Num();
    TArray<V> Lean;
    Lean.Init(V::ZeroVector,Grid.Num());
    for(int R=0;R+1<Rows;++R)for(int J=0;J<Around;++J)
    {
        const int P0=R*Around+J,P1=R*Around+(J+1)%Around,P2=P1+Around,P3=P0+Around;
        const V Face=(Grid[P2]-Grid[P0])^(Grid[P3]-Grid[P1]);
        for(const int Corner:{P0,P1,P2,P3})Lean[Corner]+=Face;
    }
    for(int I=0;I<Grid.Num();++I)Mesh.Vertex(Grid[I],Lean[I].GetSafeNormal(),Hues[I/Around]);
    for(int R=0;R+1<Rows;++R)for(int J=0;J<Around;++J)
    {
        const int P0=First+R*Around+J,P1=First+R*Around+(J+1)%Around,P2=P1+Around,P3=P0+Around;
        Mesh.Tri(P0,P2,P1);
        Mesh.Tri(P0,P3,P2);
    }
}

// Squared timber or tile bent along a line, which is the middle of its underside. Wide is
// half its width and Tall its whole height, each at the start and at the end.
void Bent(FMesh& Mesh,TConstArrayView<V> Line,V Over,double Wide0,double Wide1,double Tall0,double Tall1,const Paint& Hue)
{
    const int Count=Line.Num();
    TArray<V> Ring;
    Ring.Reserve(4*Count);
    for(int I=0;I<Count;++I)
    {
        const V Run=(Line[FMath::Min(I+1,Count-1)]-Line[FMath::Max(I-1,0)]).GetSafeNormal();
        const V Side=(Over^Run).GetSafeNormal(),Rise=Run^Side;
        const double S=double(I)/(Count-1);
        const V Wide=Side*FMath::Lerp(Wide0,Wide1,S),Tall=Rise*FMath::Lerp(Tall0,Tall1,S);
        Ring.Add(Line[I]-Wide);
        Ring.Add(Line[I]+Wide);
        Ring.Add(Line[I]+Wide+Tall);
        Ring.Add(Line[I]-Wide+Tall);
    }
    for(int I=0;I+1<Count;++I)
    {
        const V Mid=(Ring[4*I]+Ring[4*I+2])*.5;
        for(int J=0;J<4;++J)
        {
            const int A=4*I+J,B=4*I+(J+1)%4;
            Facet(Mesh,Ring[A],Ring[B],Ring[B+4],Ring[A+4],Hue,(Ring[A]+Ring[B])*.5-Mid);
        }
    }
    const int Last=4*(Count-1);
    Facet(Mesh,Ring[0],Ring[1],Ring[2],Ring[3],Hue,Line[0]-Line[1]);
    Facet(Mesh,Ring[Last],Ring[Last+1],Ring[Last+2],Ring[Last+3],Hue,Line[Count-1]-Line[Count-2]);
}

// An easy curve through some marks, in so many steps from each to the next.
using FLine=TArray<V,TInlineAllocator<32>>;
FLine Eased(TConstArrayView<V> Marks,int Steps)
{
    FLine Line;
    const int Last=Marks.Num()-1;
    for(int I=0;I<Last;++I)
    {
        const V P0=Marks[FMath::Max(I-1,0)],P1=Marks[I],P2=Marks[I+1],P3=Marks[FMath::Min(I+2,Last)];
        for(int K=0;K<Steps;++K)
        {
            const double T=double(K)/Steps;
            Line.Add(P1+(P2-P0+(P0*2.-P1*5.+P2*4.-P3+((P1-P2)*3.+P3-P0)*T)*T)*(.5*T));
        }
    }
    Line.Add(Marks[Last]);
    return Line;
}
// A round limb through some points. Its radius goes from Root through Mid to Tip, and the light
// follows the swelling. Shut rounds off the far end, where nothing else covers it.
void Limb(FMesh& Mesh,TConstArrayView<V> Line,double Root,double Mid,double Tip,int Sides,const Paint& Hue,bool Shut=false)
{
    const int Count=Line.Num(),First=Mesh.P.Num();
    const V Ahead=(Line[1]-Line[0]).GetSafeNormal();
    V Over=FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector;
    auto Girth=[&](int I)
    {
        const double S=double(I)/(Count-1);
        return S<.5?FMath::Lerp(Root,Mid,2.*S):FMath::Lerp(Mid,Tip,2.*S-1.);
    };
    for(int I=0;I<Count;++I)
    {
        const int Back=FMath::Max(I-1,0),Fore=FMath::Min(I+1,Count-1);
        const V Reach=Line[Fore]-Line[Back],Run=Reach.GetSafeNormal();
        Over=(Over-Run*(Over|Run)).GetSafeNormal();
        const V Side=Run^Over;
        const double R=Girth(I),Swell=(Girth(Fore)-Girth(Back))/FMath::Max(.1,Reach.Size());
        for(int J=0;J<Sides;++J)
        {
            const double A=J*Tau/Sides;
            const V Out=Over*cos(A)+Side*sin(A);
            Mesh.Vertex(Line[I]+Out*R,(Out-Run*Swell).GetSafeNormal(),Hue);
            if(!I)continue;
            const int P0=First+(I-1)*Sides+J,P1=First+(I-1)*Sides+(J+1)%Sides;
            Mesh.Tri(P0,P1+Sides,P1);
            Mesh.Tri(P0,P0+Sides,P1+Sides);
        }
    }
    if(!Shut)return;
    const V Way=(Line[Count-1]-Line[Count-2]).GetSafeNormal();
    const int Rim=First+(Count-1)*Sides,Peak=Mesh.P.Num();
    Mesh.Vertex(Line[Count-1]+Way*Tip,Way,Hue);
    for(int J=0;J<Sides;++J)Mesh.Tri(Rim+J,Peak,Rim+(J+1)%Sides);
}

// Which way an outline faces from one ring to the next, out from the axis and up along it.
FVector2D Facing(const FVector2D* Ring,int Count,int I)
{
    if(I<0 || I+1>=Count)return FVector2D(0.,0.);
    return FVector2D(Ring[I+1].Y-Ring[I].Y,Ring[I].X-Ring[I+1].X).GetSafeNormal();
}
// Rings of (radius, height) about an axis. List them upward for an outer surface and downward
// for the inside of a bowl. It is all one skin: the light runs on over a gentle bend, and only
// a sharp one stays keen. Sharp is the cosine where that begins, and with -2 nothing does, as on
// a glazed pot. A ring without a radius is a single point.
void Turned(FMesh& Mesh,V Foot,std::initializer_list<FVector2D> Rings,const Paint& Hue,int Sides,const FQuat& Lie,double Sharp=.6)
{
    const FVector2D* Ring=Rings.begin();
    const int Count=int(Rings.size());
    auto Lay=[&](const FVector2D& Spot,const FVector2D& Face)
    {
        const int First=Mesh.P.Num();
        const bool Point=Spot.X<=0.;
        for(int J=0;J<(Point?1:Sides);++J)
        {
            const double A=J*Tau/Sides;
            const V Out(cos(A),sin(A),0);
            Mesh.Vertex(Foot+Lie.RotateVector(Out*Spot.X+V(0,0,Spot.Y)),
                        Lie.RotateVector(Point?V(0,0,Face.Y<0.?-1.:1.):Out*Face.X+V(0,0,Face.Y)),Hue);
        }
        return First;
    };
    int Below=0;
    for(int I=0;I<Count;++I)
    {
        const FVector2D Under=Facing(Ring,Count,I-1),Over=Facing(Ring,Count,I);
        const bool Keen=I>0 && I+1<Count && (Under|Over)<Sharp;
        const int Here=Lay(Ring[I],Keen?Under:(Under+Over).GetSafeNormal());
        for(int J=0;I && J<Sides;++J)
        {
            const int Next=(J+1)%Sides;
            const bool Open=Ring[I-1].X>0.,Point=Ring[I].X<=0.;
            if(Open)Mesh.Tri(Below+J,Point?Here:Here+Next,Below+Next);
            if(!Point)Mesh.Tri(Open?Below+J:Below,Here+J,Here+Next);
        }
        Below=Keen?Lay(Ring[I],Over):Here;
    }
}

// An even number of sides, about as many as keep a facet a hand wide whatever the hoop measures.
int Facets(double R)
{
    return 2*FMath::RoundToInt32(1.55*FMath::Sqrt(R));
}
// The same rings woven from two strands. Sides has to be even. Each strand has corners of its
// own, so the paint stays crisp. The dark one runs round and the light one climbs, and each is
// lit as if it were full across its width, so that it seems to pass over the next.
void Woven(FMesh& Mesh,V Foot,std::initializer_list<FVector2D> Rings,const Paint& Light,const Paint& Dark,int Sides,const FQuat& Lie)
{
    constexpr double Full=.3;
    const FVector2D* Ring=Rings.begin();
    const int Count=int(Rings.size());
    for(int I=0;I+1<Count;++I)for(int J=0;J<Sides;++J)
    {
        const int K=Mesh.P.Num();
        const bool Level=(I+J)%2>0;
        for(const int Along:{0,1})for(const int Up:{0,1})
        {
            const double A=Tau*(J+Along)/Sides;
            const V Out(cos(A),sin(A),0),Round(-sin(A),cos(A),0);
            const FVector2D& Spot=Ring[I+Up];
            const FVector2D Face=(Facing(Ring,Count,I+Up-1)+Facing(Ring,Count,I+Up)).GetSafeNormal();
            const V Look=Out*Face.X+V(0,0,Face.Y),Climb=V(0,0,Face.X)-Out*Face.Y;
            const V Swell=Level?Climb*(Up?Full:-Full):Round*(Along?Full:-Full);
            Mesh.Vertex(Foot+Lie.RotateVector(Out*Spot.X+V(0,0,Spot.Y)),Lie.RotateVector((Look+Swell).GetSafeNormal()),Level?Dark:Light);
        }
        Mesh.Tri(K,K+3,K+2);
        Mesh.Tri(K,K+1,K+3);
    }
}
// A rim of split bamboo that rolls over an edge, bound with cane. Heart is the middle of it, out
// from the axis and up along it, and Gauge is half its thickness. It is open below, where the
// wall it closes and the leaf inside meet it. Every other length is a turn of cane, wound on
// a slant and lit as round.
void Bound(FMesh& Mesh,V Foot,FVector2D Heart,double Gauge,const Paint& Bare,const Paint& Cane,int Sides,const FQuat& Lie)
{
    // From the outside over the crest to the inside: how far out, how far up, and the way it looks.
    static constexpr double Bend[3][4]={{.95,-.8,.97,-.24},{.1,.95,.2,.98},{-.95,-.35,-.92,.39}};
    for(int J=0;J<Sides;++J)
    {
        const int K=Mesh.P.Num();
        const bool Wound=J%2>0;
        for(int I=0;I<3;++I)for(const int Along:{0,1})
        {
            const double A=Tau*(J+Along+.4*(I-1))/Sides;
            const V Out(cos(A),sin(A),0),Round(-sin(A),cos(A),0);
            const V Look=Out*Bend[I][2]+V(0,0,Bend[I][3])+Round*(Wound?(Along?.5:-.5):0.);
            Mesh.Vertex(Foot+Lie.RotateVector(Out*(Heart.X+Gauge*Bend[I][0])+V(0,0,Heart.Y+Gauge*Bend[I][1])),
                        Lie.RotateVector(Look.GetSafeNormal()),Wound?Cane:Bare);
        }
        for(const int I:{0,2})
        {
            Mesh.Tri(K+I,K+I+3,K+I+1);
            Mesh.Tri(K+I,K+I+2,K+I+3);
        }
    }
}

// The outline of a beaten pot, as rings again, with an extra one eased in between each two.
using FOutline=TArray<FVector2D,TInlineAllocator<16>>;
FOutline Swept(std::initializer_list<FVector2D> Rings)
{
    const FVector2D* Ring=Rings.begin();
    const int Marks=int(Rings.size());
    FOutline Row;
    for(int R=0;R<2*Marks-1;++R)
    {
        const FVector2D Near=Ring[R/2],Far=Ring[(R+1)/2];
        const FVector2D Bow=R%2?Near+Far-Ring[FMath::Max(R/2-1,0)]-Ring[FMath::Min(R/2+2,Marks-1)]:FVector2D(0.,0.);
        Row.Add((Near+Far)*.5+Bow*.0625);
    }
    return Row;
}
// How far out the wall of that pot is at a height.
double WallAt(const FOutline& Row,double Z)
{
    int R=1;
    while(R+1<Row.Num() && Row[R].Y<Z)++R;
    return FMath::Lerp(Row[R-1].X,Row[R].X,(Z-Row[R-1].Y)/(Row[R].Y-Row[R-1].Y));
}
// Flutes press that many ribs into it. This is the share of the radius that they leave at an angle.
double Pressed(double A,int Flutes)
{
    return Flutes?1.-.035*(1.+cos(A*Flutes)):1.;
}
// Beaten metal, in one round skin. The planishing hammer has left its marks in even rows, every one
// set between two of the row below. A last ring without a radius closes it.
void Beaten(FMesh& Mesh,V Foot,const FOutline& Row,int Sides,int Flutes,const Paint& Hue,const Paint& Fleck,const FQuat& Lie)
{
    const int Rows=Row.Num(),First=Mesh.P.Num();
    for(int R=0;R<Rows;++R)
    {
        const FVector2D Run=(Row[FMath::Min(R+1,Rows-1)]-Row[FMath::Max(R-1,0)]).GetSafeNormal();
        const bool Peak=Row[R].X<=0.;
        for(int J=0;J<(Peak?1:Sides);++J)
        {
            const double A=J*Tau/Sides,Press=Pressed(A,Flutes),Slant=Flutes?.035*Flutes*sin(A*Flutes)/Press:0.;
            const V Out(cos(A),sin(A),0),Round(-sin(A),cos(A),0);
            const V Face=Peak?V(0,0,1):((Out-Round*Slant)*Run.Y-V(0,0,Run.X)).GetSafeNormal();
            Mesh.Vertex(Foot+Lie.RotateVector(Out*(Row[R].X*Press)+V(0,0,Row[R].Y)),Lie.RotateVector(Face),(R+J)%2 && !Peak?Fleck:Hue);
        }
        if(!R)continue;
        const int Here=First+R*Sides,Below=Here-Sides;
        for(int J=0;J<Sides;++J)
        {
            const int Next=(J+1)%Sides;
            Mesh.Tri(Below+J,Peak?Here:Here+Next,Below+Next);
            if(!Peak)Mesh.Tri(Below+J,Here+J,Here+Next);
        }
    }
}
// A flat disc, or part of one, that looks out along its own axis.
void Plate(FMesh& Mesh,V Mid,double R,const Paint& Hue,int Steps,double Sweep,const FQuat& Lie)
{
    const bool Whole=Sweep>Tau-.01;
    const int First=Mesh.P.Num(),Rim=Whole?Steps:Steps+1;
    for(int J=0;J<Rim;++J)
        Mesh.Vertex(Mid+Lie.RotateVector(V(cos(Sweep*J/Steps),sin(Sweep*J/Steps),0)*R),Lie.GetAxisZ(),Hue);
    Mesh.Vertex(Mid,Lie.GetAxisZ(),Hue);
    for(int J=0;J<Steps;++J)Mesh.Tri(First+J,First+Rim,First+(J+1)%Rim);
}
// The end of something rolled up. Its middle is a flat disc, which the engraver can still print,
// and the edge rolls over from that to the full radius, Deep below it.
void Lid(FMesh& Mesh,V Mid,double R,double Deep,const Paint& Hue,int Sides,const FQuat& Lie)
{
    const double Flat=.95*R;
    Plate(Mesh,Mid,Flat,Hue,Sides,Tau,Lie);
    const int First=Mesh.P.Num();
    for(int J=0;J<Sides;++J)
    {
        const double A=J*Tau/Sides;
        const V Out(cos(A),sin(A),0);
        Mesh.Vertex(Mid+Lie.RotateVector(Out*R-V(0,0,Deep)),Lie.RotateVector(Out*.8+V(0,0,.6)),Hue);
        Mesh.Vertex(Mid+Lie.RotateVector(Out*Flat),Lie.GetAxisZ(),Hue);
    }
    for(int J=0;J<Sides;++J)
    {
        const int Here=First+2*J,Next=First+2*((J+1)%Sides);
        Mesh.Tri(Here,Next+1,Next);
        Mesh.Tri(Here,Here+1,Next+1);
    }
}
// Loose leaf in a round bed. It was raked by hand, so five soft furrows curl in from an uneven
// edge to the top. It always lies on something and has no underside.
void Heap(FMesh& Mesh,V Foot,double R,double Tall,int Sides,const Paint& Hue,const FQuat& Lie)
{
    static constexpr double Rows[]={0.,.3,.64};    // shares of the way in from the edge
    constexpr int Count=int(UE_ARRAY_COUNT(Rows));
    constexpr double E=.02;
    auto Furrow=[](double A,double S){return sin(5.*A+3.2*S);};
    auto Spot=[&](double A,double S)
    {
        const double Crest=Furrow(A,S),In=1.-S;
        return V(cos(A),sin(A),0)*(R*In*(1.+.03*Crest))+V(0,0,Tall*(S*(1.+In)+.36*S*In*Crest));
    };
    const int First=Mesh.P.Num();
    for(int I=0;I<Count;++I)for(int J=0;J<Sides;++J)
    {
        const double A=J*Tau/Sides,S=Rows[I];
        const V Face=(Spot(A+E,S)-Spot(A-E,S))^(Spot(A,S+E)-Spot(A,S-E));
        Mesh.Vertex(Foot+Lie.RotateVector(Spot(A,S)),Lie.RotateVector(Face.GetSafeNormal()),Shade(Hue,.94+.14*Furrow(A,S)));
    }
    const int Peak=Mesh.P.Num();
    Mesh.Vertex(Foot+Lie.RotateVector(V(0,0,Tall)),Lie.GetAxisZ(),Hue);
    for(int I=0;I<Count;++I)for(int J=0;J<Sides;++J)
    {
        const int Next=(J+1)%Sides,Below=First+I*Sides,Here=Below+Sides;
        if(I+1==Count)Mesh.Tri(Below+J,Peak,Below+Next);
        else
        {
            Mesh.Tri(Below+J,Here+Next,Below+Next);
            Mesh.Tri(Below+J,Here+J,Here+Next);
        }
    }
}

// Two leaves and a bud, the mark of the house. Right and Rise reach its rim, and it faces
// Right x Rise.
void Sprig(FMesh& Mesh,V Mid,V Right,V Rise,const Paint& Light,const Paint& Dark)
{
    const V Out=(Right^Rise).GetSafeNormal();
    auto Mark=[&](double X,double Y,double Proud){return Mid+Right*X+Rise*Y+Out*Proud;};
    Facet(Mesh,Mark(-.1,-.95,.3),Mark(.02,-.95,.3),Mark(.05,-.2,.3),Mark(-.05,-.2,.3),Dark,Out);
    // Root, tip and half width, as shares of the rim.
    static constexpr double Blades[3][5]={{0,-.3,.86,.2,.25},{0,-.3,-.86,.36,.25},{0,-.34,.04,.95,.17}};
    for(int K=0;K<3;++K)
    {
        const double* B=Blades[K];
        const V Root=Mark(B[0],B[1],.7+.3*K),Tip=Mark(B[2],B[3],.7+.3*K);
        const V Wide=(Out^(Tip-Root)).GetSafeNormal()*(Rise.Size()*B[4]);
        for(const double Side:{1.,-1.})
            Facet(Mesh,Root,FMath::Lerp(Root,Tip,.28)+Wide*(.9*Side),FMath::Lerp(Root,Tip,.66)+Wide*(.8*Side),Tip,
                  Side>0.?Light:Dark,Out);
    }
}

// ---- Frames of reference, in local space ------------------------------------------------

// An upright face. U runs level along it, Z is height and everything stands Proud of it.
struct FFace
{
    V Base,Out,Along;
    FQuat Lie;    // X along the face, Y up and Z out of it
    FFace(V InBase,V InOut)
        :Base(InBase),Out(InOut),Along(V::UpVector^InOut),Lie(FRotationMatrix::MakeFromXZ(Along,Out).ToQuat()){}
    V At(double U,double Z,double Proud=0.) const {return Base+Along*U+V(0,0,Z)+Out*Proud;}
};

// The great roof, hipped at both ends and swept like a sail. Side 0 faces +X, 1 faces +Y, 2
// faces -X and 3 faces -Y. S runs along an eave from -1 to 1 and T climbs from the eave at 0
// to the ridge at 1. Neighbouring sides agree about the line where they meet.
struct FCanopy
{
    static constexpr double HalfX=345.,HalfY=495.,Crest=185.,Wing=24.;
    V Heart;             // middle of the plan, at the height of the eaves
    double Rise,Kick;

    // Half the length of a course.
    double Girth(int Side,double T) const {return Side%2?HalfX*(1.-T):FMath::Lerp(HalfY,Crest,T);}
    V Bare(int Side,double S,double T) const
    {
        const double Low=1.-T,Edge=FMath::Abs(S),Cube=Edge*Edge*Edge;
        const double Flare=Wing*Cube*Edge*Low*Low*Low,Level=S*(Girth(Side,T)+Flare);
        const double Reach=(Side%2?FMath::Lerp(HalfY,Crest,T):HalfX*Low)+Flare;
        const double Z=Rise*T*(.62+.38*T)+Kick*Cube*Low*Low;
        switch(Side)
        {
        case 0:return Heart+V(Reach,Level,Z);
        case 1:return Heart+V(-Level,Reach,Z);
        case 2:return Heart+V(-Reach,-Level,Z);
        default:return Heart+V(Level,-Reach,Z);
        }
    }
    V Normal(int Side,double S,double T) const
    {
        const double U=FMath::Clamp(T,0.,.96);
        return ((Bare(Side,S+.01,U)-Bare(Side,S-.01,U))^(Bare(Side,S,U+.01)-Bare(Side,S,U-.01))).GetSafeNormal();
    }
    V On(int Side,double S,double T,double Lift) const {return Bare(Side,S,T)+Normal(Side,S,T)*Lift;}
};

struct FLight {double From,To,Sill,Head;};    // an opening: along its wall, then up

// How a skirt of tile ends: in line with the next, free and curled, or mitred at a corner.
enum class EEnd:uint8 {Joined,Free,Corner};

// ---- The roaster ------------------------------------------------------------------------

struct FRoaster
{
    FNightBuild Kit;
    const int Cut;        // 0 to 2. It picks paint and ornament, never the plan
    const bool Ornate;    // whether this process can draw
    const FLivery& Vat;
    const Paint Frame,Board,Clay,Tile,Glaze,Copper,Bright,Cloth,Trim;
    const FCanopy Roof;

    // Panels that carry something built later. Front is +X, Port is -Y and Star is +Y.
    int WallFront[3]={},WallRear[3]={},WallPort[2]={},WallStar[2]={},WallMid[2]={};
    int PostMid=0,PostPorch[4]={};
    int SlabLoft[2]={},SlabStore=0,SlabYard[3]={},SlabFore[3]={},SlabLanding=0;
    int TopFront[3]={},TopRear[2]={},TopPort=0,TopStar[3]={};
    int RoofSlope[4]={},RoofHip[2]={},RoofRidge=0,Mast[4]={};

    FRoaster(FNightLandscape& Site,V Origin,double Yaw,int Edition)
        :Kit(Site,Origin,Yaw),Cut((Edition%3+3)%3),Ornate(FApp::CanEverRender()),Vat(Liveries[Cut]),
         Frame(Vat.Frame,.76f),Board(Vat.Board,.8f),Clay(Vat.Clay,.88f),Tile(Vat.Tile,.3f,.08f),Glaze(Vat.Glaze,.25f,.1f),
         Copper(Vat.Copper,.27f,.56f,.06f),Bright(Shade(Copper,1.3)),Cloth(Vat.Cloth,.72f),Trim(Vat.Trim,.5f,.1f,.08f),
         Roof{V(-390,-140,EaveZ),Vat.Rise,Vat.Kick}{}

    // ---- Shapes, in local space --------------------------------------------------------

    static V Up(double Z){return V(0,0,Z);}
    // A direction of the plan, in the world.
    V Sense(V Way) const {return Kit.Heading.RotateVector(Way);}

    // Corner to corner, as collider and paint together, or as paint alone.
    void Mass(int Id,V Lo,V Hi,const Paint& Hue){Kit.Solid(Id,(Lo+Hi)*.5,(Hi-Lo)*.5,Hue);}
    void Dress(int Id,V Lo,V Hi,const Paint& Hue){Kit.Box(Id,(Lo+Hi)*.5,(Hi-Lo)*.5,Hue);}
    // Squared timber between two points. Wide is half its level side, Deep half the other.
    void Beam(int Id,V P,V Q,double Wide,double Deep,const Paint& Hue)
    {
        Kit.Box(Id,(P+Q)*.5,V((Q-P).Size()*.5,Wide,Deep),Hue,FRotationMatrix::MakeFromXZ(Q-P,V::UpVector).ToQuat());
    }
    void Flat(int Id,V P0,V P1,V P2,V P3,const Paint& Hue,V Toward)
    {
        Facet(Kit.Art(Id),Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Hue,Sense(Toward));
    }
    void Spin(int Id,V Foot,std::initializer_list<FVector2D> Rings,const Paint& Hue,int Sides,FQuat Lie=FQuat::Identity,double Sharp=.6)
    {
        Turned(Kit.Art(Id),Kit.At(Foot),Rings,Hue,Sides,Kit.Turn(Lie),Sharp);
    }
    void Ball(int Id,V Mid,V Size,const Paint& Hue,int Steps=8)
    {
        Kit.Art(Id).Globe(Kit.At(Mid),Size,Hue,Steps,Kit.Turn());
    }
    // The collider under a sloping patch, given its lower edge and then its upper one. Its
    // outer face passes through the patch.
    void Ply(int Id,V Low0,V Low1,V High0,V High1,double Deep)
    {
        const V Climb=(High0+High1-Low0-Low1)*.5,Level=(Low1+High1-Low0-High0)*.5;
        const FQuat Lie=FRotationMatrix::MakeFromXY(Climb,Level).ToQuat();
        V Sky=Lie.GetAxisZ();
        if(Sky.Z<0.)Sky=-Sky;
        const V Mid=(Low0+Low1+High0+High1)*.25;
        Kit.Block(Id,Mid-Sky*Deep,V(Climb.Size()*.5,FMath::Abs(Level|Lie.GetAxisY())*.5,Deep),Lie);
    }

    // On a face: a disc or part of one, a board, and a batten at any slant.
    void Disc(int Id,const FFace& F,double U,double Z,double R,double Proud,const Paint& Hue,int Steps=14,double Sweep=Tau)
    {
        Plate(Kit.Art(Id),Kit.At(F.At(U,Z,Proud)),R,Hue,Steps,Sweep,Kit.Turn(F.Lie));
    }
    void Plank(int Id,const FFace& F,double U,double Z,double HalfU,double HalfZ,double Proud,const Paint& Hue)
    {
        Kit.Box(Id,F.At(U,Z,Proud*.5),V(HalfU,HalfZ,Proud*.5),Hue,F.Lie);
    }
    void Batten(int Id,const FFace& F,double U0,double Z0,double U1,double Z1,double Half,double Proud,const Paint& Hue)
    {
        const V P=F.At(U0,Z0,Proud*.5),Q=F.At(U1,Z1,Proud*.5);
        Kit.Box(Id,(P+Q)*.5,V((Q-P).Size()*.5,Half,Proud*.5),Hue,FRotationMatrix::MakeFromXZ(Q-P,F.Out).ToQuat());
    }
    // The house mark on a copper boss.
    void Badge(int Id,const FFace& F,double U,double Z,double R,const Paint& Ground)
    {
        Spin(Id,F.At(U,Z),{{R*1.16,0},{R*1.16,3.4},{R,4.4},{0,4.4}},Copper,18,F.Lie);
        Disc(Id,F,U,Z,R*.98,4.9,Ground,18);
        Sprig(Kit.Art(Id),Kit.At(F.At(U,Z-.06*R,5.2)),Sense(F.Along)*(.84*R),Up(.84*R),Leaves[0],Leaves[1]);
    }

    // A paper lantern on a cord. The end of its tassel is Cord and 3.1 radii below the hook.
    void Lamp(int Id,V Hook,double Cord,double R)
    {
        if(!Ornate)return;
        const V Heart=Hook-Up(Cord+1.2*R);
        const V Cords[]={Kit.At(Hook),Kit.At(Heart+Up(1.15*R))};
        Limb(Kit.Art(Id),Cords,1.5,1.5,1.5,4,Soot);
        Kit.WorldWick(Id,Kit.At(Heart),R,Vat.Lamp,8);
    }
    // Split cloth on a rod, over a door or a hatch. It stops nobody.
    void Curtain(int Id,const FFace& F,double From,double To,double Z,double Drop,int Strips)
    {
        if(!Ornate)return;
        Kit.Rod(Id,F.At(From-8.,Z),F.At(To+8.,Z),2.4,Frame,6);
        FMesh& Silk=Kit.Ribbon(Id);
        const int First=Silk.P.Num();
        const double Wide=(To-From)/Strips;
        for(int J=0;J<Strips;++J)
        {
            const double Left=From+J*Wide+1.2,Right=Left+Wide-2.4,Hem=Drop*(J%2?.84:1.);
            const Paint& Dye=J%2?Cream:Cloth;
            TArray<V,TInlineAllocator<12>> Grid;
            for(int R=0;R<4;++R)for(int E=0;E<3;++E)
                Grid.Add(Kit.At(F.At(FMath::Lerp(Left,Right,E*.5),Z-Hem*R/3.,E==1?double(R):0.)));
            Sheet(Silk,Grid,3,MakeArrayView(&Dye,1),Sense(F.Out));
            const double Size=FMath::Min(Wide,Hem)*.27;
            Sprig(Silk,Kit.At(F.At((Left+Right)*.5,Z-Hem*.55,3.4)),Sense(F.Along)*Size,Up(Size),
                  J%2?Leaves[1]:Cream,J%2?Leaves[0]:Trim);
        }
        // Cloth is pinned at the rod and freer towards its hem.
        const double Pin=Kit.At(F.At(0,Z)).Z;
        for(int K=First;K<Silk.P.Num();++K)Silk.UV[K].X=.34*FMath::Max(0.,Pin-Silk.P[K].Z)/Drop;
    }

    // ---- Harvest goods. These only draw, and their panels bring the colliders. ----------

    // An upright basket under a bound rim, with a sash close round its belly. The leaf in it was
    // heaped by hand, and starts out of sight below the bamboo.
    void Basket(int Id,V Foot,double R,double H,int Stage)
    {
        if(!Ornate)return;
        FMesh& Mesh=Kit.Art(Id);
        const int Sides=Facets(R);
        const double Gauge=.06*R;
        Woven(Mesh,Kit.At(Foot),{{R*.74,0},{R*.95,H*.34},{R,H*.68},{R*.93,H}},Reed,Rush,Sides,Kit.Turn());
        Bound(Mesh,Kit.At(Foot),FVector2D(R*.955,H),Gauge,Rush,Shade(Rush,1.35),Sides,Kit.Turn());
        Spin(Id,Foot,{{R*.965+.7,H*.44},{R*.984+.7,H*.57}},Cloth,Sides);
        Heap(Mesh,Kit.At(Foot+Up(H-.3*Gauge)),R*.95,R*.36+.3*Gauge,15,Leaves[Stage%4],Kit.Turn());
    }
    // Rolled baskets lie on their sides like logs, tied twice. Open tells which ends show their
    // coil, 1 for the one behind and 2 for the one that Axis points to. An end that stands against
    // a wall has a plain lid, for the day when the wall is gone.
    void Roll(int Id,V Mid,V Axis,double R,double Half,int Open=3)
    {
        if(!Ornate)return;
        FMesh& Mesh=Kit.Art(Id);
        const int Sides=R<25.?12:14;
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Axis);
        Woven(Mesh,Kit.At(Mid),{{R,-Half},{R,-Half/3.},{R,Half/3.},{R,Half}},Reed,Rush,Sides,Kit.Turn(Lie));
        for(const double S:{-1.,1.})
        {
            Spin(Id,Mid,{{R+.7,Half*(.6*S-.07)},{R+.7,Half*(.6*S+.07)}},Cloth,Sides,Lie);
            const FQuat Face=FQuat::FindBetweenNormals(V::UpVector,Axis*S);
            const V End=Mid+Axis*(S*Half);
            if(!(Open&(S<0.?1:2)))
            {
                Plate(Mesh,Kit.At(End),R,Rush,Sides,Tau,Kit.Turn(Face));
                continue;
            }
            // The outermost turn rounds off the edge, and the coil winds in from there.
            Lid(Mesh,Kit.At(End+Axis*(1.5*S)),R,1.5,Rush,Sides,Kit.Turn(Face));
            TArray<V,TInlineAllocator<16>> Coil;
            for(int I=0;I<=12;++I)
                Coil.Add(Kit.At(End+Face.RotateVector(V(cos(.95*I),sin(.95*I),0)*(R*(.92-.07*I))+Up(1.7))));
            Limb(Mesh,Coil,.075*R,.075*R,.05*R,3,Reed);
        }
    }
    // A round tray of leaf. It can hang on a wall when Lie turns its axis outward.
    void Tray(int Id,V Foot,double R,int Stage,FQuat Lie=FQuat::Identity)
    {
        if(!Ornate)return;
        // The rim is nearly all there is to see of a tray, so it is rounder than that of a basket.
        const int Sides=Facets(R)+4;
        // A low wall under a bound rim, which comes down on the inside as far as the leaf.
        Spin(Id,Foot,{{R*.9,0},{R*.955,4.9}},Reed,Sides,Lie);
        Bound(Kit.Art(Id),Kit.At(Foot),FVector2D(R*.955,5.2),R*.04,Reed,Shade(Reed,.74),Sides,Kit.Turn(Lie));
        Spin(Id,Foot,{{R*.945,4.6},{R*.545,7.8},{0,8.7}},Leaves[Stage%4],14,Lie);
    }
    // A stoppered jar in the colours of the house. One that stands alone is worth more sides than
    // those on the shelf.
    void Jar(int Id,V Foot,double R,double H,const Paint& Hue,int Sides=14)
    {
        if(!Ornate)return;
        Spin(Id,Foot,{{R*.7,0},{R*.95,H*.18},{R,H*.42},{R*.87,H*.68},{R*.54,H*.86}},Hue,Sides);
        // The stopper comes down over the shoulder, which leaves a dark line below it. The light runs
        // over its edge, so that it looks like a button.
        Spin(Id,Foot,{{R*.64,H*.835},{R*.63,H*.95},{0,H}},Copper,Sides,FQuat::Identity,-2.);
    }

    // ---- Walls and posts -----------------------------------------------------------------

    // Clay darkens towards its foot. This works on all that was painted since First.
    void Blush(int Id,int First,double Low,double High)
    {
        FMesh& Mesh=Kit.Art(Id);
        for(int K=First;K<Mesh.P.Num();++K)
        {
            const double T=FMath::Clamp((Mesh.P[K].Z-Kit.Origin.Z-Low)/(High-Low),0.,1.);
            Mesh.Colors[K]=Shade(Paint(Mesh.Colors[K]),FMath::Lerp(.78,1.04,T)).Color;
        }
    }
    // A frame of squared timber filled with clay, 30 thick, between two corners. Openings go
    // in order along it in plain local X or Y, whichever way the wall runs. The timber stands
    // 4 proud on both faces, and each member at its own depth.
    int Infill(V Lo,V Hi,int Strength,std::initializer_list<FLight> Lights={})
    {
        const int Id=Kit.Panel(Part::Masonry,Strength);
        const bool Long=Hi.X-Lo.X>Hi.Y-Lo.Y;
        const double From=Long?Lo.X:Lo.Y,To=Long?Hi.X:Hi.Y,Axis=(Long?Lo.Y+Hi.Y:Lo.X+Hi.X)*.5;
        auto Fill=[&](double U0,double U1,double Z0,double Z1,double Deep,const Paint& Hue,bool Firm)
        {
            if(U1-U0<1. || Z1-Z0<1.)return;
            const double U=(U0+U1)*.5,Z=(Z0+Z1)*.5,Half=(U1-U0)*.5,Tall=(Z1-Z0)*.5;
            const V Mid=Long?V(U,Axis,Z):V(Axis,U,Z),Size=Long?V(Half,Deep,Tall):V(Deep,Half,Tall);
            if(Firm)Kit.Block(Id,Mid,Size);
            if(Ornate)Kit.Box(Id,Mid,Size,Hue);
        };
        double Cursor=From;
        for(const FLight& L:Lights)
        {
            Fill(Cursor,L.From,Lo.Z,Hi.Z,15,Clay,true);
            Fill(L.From,L.To,Lo.Z,L.Sill,15,Clay,true);
            Fill(L.From,L.To,L.Head,Hi.Z,15,Clay,true);
            Cursor=L.To;
        }
        Fill(Cursor,To,Lo.Z,Hi.Z,15,Clay,true);
        if(!Ornate)return Id;

        const bool Earth=Lo.Z<0.;
        const double Sole=Earth?32.:Lo.Z,Top=Hi.Z;
        Blush(Id,0,Earth?0.:Lo.Z,Top);
        if(Earth)Fill(From,To,-10.,Sole,21.,Stone,false);
        Fill(From,To,Sole,Sole+13.,18.4,Frame,false);
        Fill(From,To,Top-19.,Top,19.6,Frame,false);
        Fill(From,From+16.,Sole,Top,19.,Frame,false);
        Fill(To-16.,To,Sole,Top,19.,Frame,false);

        auto Brace=[&](double UA,double ZA,double UB,double ZB)
        {
            const V P=Long?V(UA,Axis,ZA):V(Axis,UA,ZA),Q=Long?V(UB,Axis,ZB):V(Axis,UB,ZB);
            Kit.Box(Id,(P+Q)*.5,V((Q-P).Size()*.5,17.2,5.),Frame,
                    FRotationMatrix::MakeFromXY(Q-P,Long?V::RightVector:V::ForwardVector).ToQuat());
        };
        // Each edition braces its walls in its own way.
        auto Bay=[&](double A0,double A1)
        {
            if(A1-A0<50.)return;
            const int Count=FMath::Max(1,FMath::RoundToInt32((A1-A0)/112.));
            const double Step=(A1-A0)/Count,Waist=FMath::Lerp(Sole,Top,Cut==1?.38:.5),Crown=Top-12.;
            Fill(A0,A1,Waist-6.,Waist+6.,18.,Frame,false);
            for(int K=0;K<Count;++K)
            {
                const double Left=A0+K*Step,Right=Left+Step;
                if(K)Fill(Left-6.5,Left+6.5,Sole,Top,18.7,Frame,false);
                const double Near=K%2?Right:Left,Far=K%2?Left:Right;
                if(Cut==0)Brace(Near,Waist,Far,Crown);
                if(Cut==1)
                {
                    Brace(Near,Sole+8.,Far,Waist);
                    Brace(Far,Sole+8.,Near,Waist);
                }
                if(Cut==2)
                {
                    const double Reach=FMath::Min(.38*Step,46.);
                    Brace(Near,Sole+8.,Far,Waist);
                    Brace(Left,Crown-Reach,Left+Reach,Crown);
                    Brace(Right,Crown-Reach,Right-Reach,Crown);
                }
            }
        };
        double Edge=From+16.;
        for(const FLight& L:Lights)
        {
            Bay(Edge,L.From-12.);
            Edge=L.To+12.;
            Fill(L.From-12.,L.From,L.Sill-10.,L.Head+12.,20.4,Frame,false);
            Fill(L.To,L.To+12.,L.Sill-10.,L.Head+12.,20.4,Frame,false);
            Fill(L.From-18.,L.To+18.,L.Sill-10.,L.Sill,23.,Frame,false);
            Fill(L.From-18.,L.To+18.,L.Head,L.Head+12.,22.,Frame,false);
        }
        Bay(Edge,To-16.);
        return Id;
    }
    // The beam over a door. It rests on both of its jambs and needs only one of them.
    int Lintel(V Lo,V Hi,int First,int Second)
    {
        const int Id=Kit.Panel(Part::Timber,150);
        Kit.RestOn(Id,First);
        Kit.RestOn(Id,Second);
        Kit.Block(Id,(Lo+Hi)*.5,(Hi-Lo)*.5);
        if(!Ornate)return Id;
        const bool Long=Hi.X-Lo.X>Hi.Y-Lo.Y;
        const V Way=Long?V(1,0,0):V(0,1,0),Rest=V(1,1,1)-Way,Proud=Long?V(0,5.4,0):V(5.4,0,0);
        Dress(Id,Lo-Proud,Hi+Proud,Frame);
        for(const double S:{.16,.84})
            Kit.Box(Id,FMath::Lerp(Lo,Hi,S)*Way+(Lo+Hi)*.5*Rest,Way*5.+(Hi-Lo)*.5*Rest+Proud*1.12+Up(.8),Copper);
        return Id;
    }
    // A squared post on a stone foot, with a copper collar.
    int Post(V Foot,double Half,double Tall,int Strength)
    {
        const int Id=Kit.Panel(Part::Timber,Strength);
        Mass(Id,Foot+V(-Half,-Half,-24),Foot+V(Half,Half,Tall),Frame);
        if(!Ornate)return Id;
        Dress(Id,Foot+V(-Half-6.,-Half-6.,-10),Foot+V(Half+6.,Half+6.,24),Stone);
        for(const double Z:{40.,Tall-70.})
            Dress(Id,Foot+V(-Half-2.,-Half-2.,Z),Foot+V(Half+2.,Half+2.,Z+7.),Copper);
        return Id;
    }
    // A knee brace, from the side of a post up to what it carries.
    void Knee(int Id,V Crown,V Way,double Reach)
    {
        Beam(Id,Crown-Up(Reach),Crown+Way*Reach,5.5,6.,Frame);
    }

    // Lit paper on a fret, in the middle of an opening. It breaks long before its wall does.
    void Pane(int Host,V Mid,V Out,double Half,double Tall)
    {
        const int Id=Kit.Panel(Part::Glass);
        Kit.RestOn(Id,Host);
        const FFace F(Mid,Out);
        const V Wide=F.Along.GetAbs()*Half,Deep=Out.GetAbs();
        Kit.Block(Id,Mid,Wide+Deep*4.+Up(Tall));
        if(!Ornate)return;
        Kit.Box(Id,Mid,Wide+Deep*1.4+Up(Tall),PaperLit);
        // The fret goes right through the paper, for both of its sides.
        auto Strip=[&](double U0,double Z0,double U1,double Z1)
        {
            const V P=F.At(U0,Z0),Q=F.At(U1,Z1);
            Kit.Box(Id,(P+Q)*.5,V((Q-P).Size()*.5,1.8,3.4),Frame,FRotationMatrix::MakeFromXZ(Q-P,Out).ToQuat());
        };
        if(Cut==0)
        {
            for(const double S:{-.5,0.,.5})Strip(S*Half,-Tall,S*Half,Tall);
            for(const double S:{-.36,.36})Strip(-Half,S*Tall,Half,S*Tall);
        }
        if(Cut==1)
        {
            for(const double S:{-1.,1.})for(const double E:{-1.,1.})Strip(S*Half,0,0,E*Tall);
            Strip(0,-Tall,0,Tall);
            Strip(-Half,0,Half,0);
        }
        if(Cut==2)
        {
            const double R=.62*FMath::Min(Half,Tall);
            Kit.Art(Id).Hoop(Kit.At(Mid),R,3.,Frame,20,4,Kit.Turn(F.Lie));
            for(const double S:{-1.,1.})
            {
                Strip(S*R,0,S*Half,0);
                Strip(0,S*R,0,S*Tall);
                Strip(-.7*R,.7*S*R,-Half,S*Tall);
                Strip(.7*R,.7*S*R,Half,S*Tall);
            }
        }
    }
    // A shutter hinged over an opening and propped out on two sticks, above everyone's head.
    void Shutter(int Id,const FFace& F,double U0,double U1,double Z,double Tall)
    {
        if(!Ornate)return;
        const double Half=(U1-U0)*.5;
        const V Fall=F.Out*.93-Up(.3676),Hinge=F.At((U0+U1)*.5,Z,5.),Mid=Hinge+Fall*(Tall*.5);
        const FQuat Lie=FRotationMatrix::MakeFromXY(F.Along,Fall).ToQuat();
        Kit.Box(Id,Mid,V(Half,Tall*.5,1.4),Cut==1?Cloth:Reed,Lie);
        for(const double S:{-.5,0.,.5})Kit.Box(Id,Mid+F.Along*(S*Half),V(2.2,Tall*.5,2.2),Frame,Lie);
        for(const double S:{-1.,1.})
        {
            Kit.Box(Id,Mid+F.Along*(S*(Half-4.)),V(4.5,Tall*.5+1.,2.6),Frame,Lie);
            Kit.Box(Id,Mid+Fall*(S*(Tall*.5-4.)),V(Half+1.,4.5,2.9),Frame,Lie);
            const V Aside=F.Along*(S*(Half-6.));
            Kit.Rod(Id,F.At((U0+U1)*.5,Z-.55*Tall,3.)+Aside,Hinge+Fall*(.8*Tall)+Aside,1.6,Frame,5);
        }
    }
    // A square cap of tile or copper, swept up to a point.
    void Hat(int Id,V Foot,double Half,double Tall,const Paint& Hue)
    {
        const double In=.42*Half;
        for(int J=0;J<4;++J)
        {
            const FQuat Swing(V::UpVector,J*Quarter);
            auto On=[&](double Out,double Side,double Z){return Foot+Swing.RotateVector(V(Out,Side,Z));};
            const V Away=Swing.RotateVector(V(1,0,0));
            Flat(Id,On(Half,-Half,0),On(Half,Half,0),On(Half,Half,4),On(Half,-Half,4),Shade(Hue,1.4),Away);
            Flat(Id,On(Half,-Half,4),On(Half,Half,4),On(In,In,.42*Tall),On(In,-In,.42*Tall),Hue,Away+Up(1));
            Flat(Id,On(In,-In,.42*Tall),On(In,In,.42*Tall),On(0,.1,Tall),On(0,-.1,Tall),Hue,Away+Up(1));
        }
        Flat(Id,Foot+V(-Half,-Half,0),Foot+V(Half,-Half,0),Foot+V(Half,Half,0),Foot+V(-Half,Half,0),Soot,-V::UpVector);
    }

    // ---- From the ground up ---------------------------------------------------------------

    void Ground()
    {
        constexpr double Low=-24.;
        const V Fore(1,0,0),Aside(0,1,0);
        WallFront[0]=Infill(V(230,-520,Low),V(260,-115,JoistZ),250,{{-425,-215,104,240}});
        WallFront[1]=Infill(V(230,115,Low),V(260,195,JoistZ),230);
        WallFront[2]=Infill(V(230,195,Low),V(260,520,JoistZ),230,{{230,490,88,244}});
        WallRear[0]=Infill(V(-620,-520,Low),V(-590,-290,JoistZ),250);
        WallRear[1]=Infill(V(-620,-90,Low),V(-590,180,JoistZ),250);
        WallRear[2]=Infill(V(-620,180,Low),V(-590,520,JoistZ),250,{{285,425,120,236}});
        WallPort[0]=Infill(V(-590,-520,Low),V(-200,-490,JoistZ),250,{{-470,-330,120,236}});
        WallPort[1]=Infill(V(-200,-520,Low),V(230,-490,JoistZ),250);
        WallStar[0]=Infill(V(-590,490,Low),V(-40,520,JoistZ),250);
        WallStar[1]=Infill(V(160,490,Low),V(230,520,JoistZ),230);
        WallMid[0]=Infill(V(-590,165,Low),V(-330,195,JoistZ),210);
        WallMid[1]=Infill(V(-130,165,Low),V(230,195,JoistZ),210);
        // The hatch has a broad sill, to trade over or to vault.
        Mass(WallFront[2],V(214,226,88),V(290,494,96),Board);
        Pane(WallRear[2],V(-605,355,178),-Fore,70,58);
        Pane(WallPort[0],V(-400,-505,178),-Aside,70,58);

        const int Gate=Lintel(V(230,-115,DoorZ),V(260,115,JoistZ),WallFront[0],WallFront[1]);
        const int Postern=Lintel(V(-620,-290,DoorZ),V(-590,-90,JoistZ),WallRear[0],WallRear[1]);
        const int Flank=Lintel(V(-40,490,DoorZ),V(160,520,JoistZ),WallStar[0],WallStar[1]);
        const int Inner=Lintel(V(-330,165,DoorZ),V(-130,195,JoistZ),WallMid[0],WallMid[1]);
        PostMid=Post(V(-160,-150,0),16,JoistZ,240);
        constexpr double Rows[]={-500,-150,150,500};
        for(int K=0;K<4;++K)PostPorch[K]=Post(V(440,Rows[K],0),14,JoistZ,210);
        if(!Ornate)return;

        // Heavy posts cover the four corners, where two walls meet.
        const int Hosts[]={WallRear[0],WallRear[2],WallFront[0],WallFront[2]};
        for(int K=0;K<4;++K)
        {
            const V Foot(K<2?-605.:245.,K%2?505.:-505.,0);
            Dress(Hosts[K],Foot+V(-22,-22,30),Foot+V(22,22,JoistZ),Frame);
            Dress(Hosts[K],Foot+V(-26,-26,-10),Foot+V(26,26,38),Slate);
            Dress(Hosts[K],Foot+V(-24,-24,250),Foot+V(24,24,258),Copper);
        }
        for(const double S:{-1.,1.})
        {
            Knee(PostMid,V(-160+16*S,-150,JoistZ-4.),V(S,0,0),50);
            Knee(PostMid,V(-160,-150+16*S,JoistZ-4.),V(0,S,0),50);
        }
        for(int K=0;K<4;++K)for(const double S:{-1.,1.})
            if((K>0 || S>0.) && (K<3 || S<0.))Knee(PostPorch[K],V(440,Rows[K]+14.*S,JoistZ-4.),V(0,S,0),48);

        Badge(Gate,FFace(V(265.6,0,0),Fore),0,284,18,Cream);
        Curtain(Gate,FFace(V(269,0,0),Fore),-106,106,DoorZ-3.,48,6);
        Curtain(Postern,FFace(V(-629,-190,0),-Fore),-92,92,DoorZ-3.,44,5);
        Curtain(Flank,FFace(V(60,529,0),Aside),-92,92,DoorZ-3.,44,5);
        Curtain(Inner,FFace(V(-230,156,0),-Aside),-92,92,DoorZ-3.,38,4);
        Curtain(WallFront[2],FFace(V(284,360,0),Fore),-124,124,240,40,7);
        for(const double S:{-1.,1.})Beam(WallFront[2],V(262,360+126*S,240),V(287,360+126*S,240),3,3,Frame);
        Shutter(WallFront[0],FFace(V(260,0,0),Fore),-425,-215,253,62);

        // Trays hang ready on the walls, and the house signs its back as well.
        const FQuat North=FQuat::FindBetweenNormals(V::UpVector,-Aside);
        constexpr double Pegs[4][3]={{-72,176,36},{18,214,27},{92,166,38},{176,212,30}};
        for(int K=0;K<4;++K)Tray(WallMid[1],V(Pegs[K][0],160,Pegs[K][1]),Pegs[K][2],K,North);
        Badge(WallRear[1],FFace(V(-624.5,45,0),-Fore),0,214,38,Cream);
        Badge(WallStar[0],FFace(V(-250,524.5,0),Aside),0,214,34,Cream);
    }

    // A floor tile, 24 thick, on all that holds up its edges.
    int Slab(double X0,double X1,double Y0,double Y1,std::initializer_list<int> Below)
    {
        const int Id=Kit.Panel(Part::Floor);
        for(const int Root:Below)Kit.RestOn(Id,Root);
        Kit.Block(Id,V((X0+X1)*.5,(Y0+Y1)*.5,DeckZ-12.),V((X1-X0)*.5,(Y1-Y0)*.5,12));
        if(!Ornate)return Id;
        Dress(Id,V(X0,Y0,JoistZ),V(X1,Y1,DeckZ-3.),Frame);
        const int Count=FMath::RoundToInt32((Y1-Y0)/29.),Joists=FMath::Max(1,FMath::RoundToInt32((X1-X0)/98.));
        const double Wide=(Y1-Y0)/Count;
        for(int K=0;K<Count;++K)
            Dress(Id,V(X0,Y0+K*Wide+.8,DeckZ-3.4),V(X1,Y0+(K+1)*Wide-.8,DeckZ),Shade(Board,.86+.28*Stray(31*Id+K)));
        for(int K=0;K<Joists;++K)
        {
            const double X=FMath::Lerp(X0,X1,(K+.5)/Joists);
            Dress(Id,V(X-6.,Y0,JoistZ-14.),V(X+6.,Y1,JoistZ+2.),Frame);
        }
        return Id;
    }
    void Deck()
    {
        SlabLoft[0]=Slab(-620,-160,-520,-150,{WallPort[0],WallRear[0],PostMid});
        SlabLoft[1]=Slab(-620,-160,-150,180,{WallRear[1],WallMid[0],PostMid});
        SlabStore=Slab(-620,-160,180,520,{WallRear[2],WallStar[0],WallMid[0]});
        SlabYard[0]=Slab(-160,245,-520,-150,{WallPort[1],WallFront[0],PostMid});
        SlabYard[1]=Slab(-160,245,-150,180,{WallFront[0],WallFront[1],WallMid[1],PostMid});
        SlabYard[2]=Slab(-160,245,180,520,{WallFront[2],WallStar[0],WallStar[1],WallMid[1]});
        SlabFore[0]=Slab(245,460,-520,-150,{WallFront[0],PostPorch[0],PostPorch[1]});
        SlabFore[1]=Slab(245,460,-150,150,{WallFront[0],WallFront[1],PostPorch[1],PostPorch[2]});
        SlabFore[2]=Slab(245,460,150,520,{WallFront[1],WallFront[2],PostPorch[2],PostPorch[3]});

        // Two stilts and the store's wall carry the landing on the flank.
        const int Stilts=Kit.Panel(Part::Timber,190);
        for(const double X:{-345.,-155.})Mass(Stilts,V(X-12.,718,-24),V(X+12.,742,JoistZ),Frame);
        SlabLanding=Slab(-360,-140,520,745,{Stilts,WallStar[0]});
        if(!Ornate)return;

        for(const double X:{-345.,-155.})Dress(Stilts,V(X-18.,712,-10),V(X+18.,748,24),Stone);
        Beam(Stilts,V(-333,730,96),V(-167,730,236),6,6,Frame);
        Beam(Stilts,V(-333,730,236),V(-167,730,96),5.4,6,Frame);
        Dress(SlabLanding,V(-360,518,284),V(-140,534,JoistZ),Frame);
        for(const int Id:SlabFore)
        {
            const double Y0=Id==SlabFore[0]?-520.:Id==SlabFore[1]?-150.:150.,Y1=Id==SlabFore[0]?-150.:Id==SlabFore[1]?150.:520.;
            Dress(Id,V(427,Y0,JoistZ-18.),V(453,Y1,JoistZ+2.),Frame);
        }
        // Lanterns hang between the joists, and end 255 or more above the floor.
        const double Hook=JoistZ+2.;
        for(const double Y:{-250.,-40.,342.})Lamp(SlabYard[Y<-150.?0:Y<180.?1:2],V(43,Y,Hook),2,16);
        Lamp(SlabLoft[0],V(-436,-300,Hook),2,16);
        Lamp(SlabLoft[1],V(-436,-20,Hook),2,16);
        Lamp(SlabStore,V(-344,352,Hook),2,16);
        for(const double S:{-1.,1.})Lamp(SlabFore[1],V(350,92*S,Hook),4,15);
        Lamp(SlabFore[0],V(350,-330,Hook),4,15);
        Lamp(SlabFore[2],V(350,330,Hook),4,15);

        // The house mark is laid into the boards at the head of the front flight.
        const V Seal(352,-380,DeckZ+.4);
        Spin(SlabFore[0],Seal,{{80,0},{70,0}},Trim,36);
        Spin(SlabFore[0],Seal,{{70,0},{0,0}},Shade(Board,1.25),36);
        Sprig(Kit.Art(SlabFore[0]),Kit.At(Seal+V(5,0,0)),Sense(V(0,58,0)),Sense(V(-58,0,0)),Leaves[0],Leaves[1]);
        // Rush mats, bound in the cloth of the house, cover the tasting room.
        for(int K=0;K<6;++K)for(const double X:{-585.,-388.})
        {
            const int Id=SlabLoft[K/3];
            const double Y0=(K<3?-484.:-147.)+(K%3)*109.,Y1=Y0+106.;
            Dress(Id,V(X,Y0,DeckZ-1.),V(X+193.,Y1,DeckZ+.7),Shade(Reed,.92+.12*Stray(7*K+int(X))));
            for(const double Y:{Y0,Y1-7.})Dress(Id,V(X,Y,DeckZ-1.),V(X+193.,Y+7.,DeckZ+1.1),Cloth);
        }
    }

    // ---- Two flights under the open sky -----------------------------------------------------

    static constexpr double Going=540.;    // level run of both flights, a grade of .611

    // What fills the rails and banisters, between their timbers.
    const Paint& Screen() const {return Cut==1?Cloth:Clay;}

    // A closed rail up one side of a flight, Beside its middle. The foot of the panel leans
    // back over the stair, so it starts far enough up to stay behind the newel.
    void Banister(int Flight,V Start,double Yaw,double Beside,bool Crowned)
    {
        const int Id=Kit.Panel(Part::Timber,130);
        Kit.RestOn(Id,Flight);
        const double Grade=DeckZ/Going,Long=FMath::Sqrt(Going*Going+DeckZ*DeckZ),Cos=Going/Long;
        const FQuat Swing(V::UpVector,Yaw),Lean=Swing*FQuat(V::RightVector,-atan2(DeckZ,Going));
        auto Mark=[&](double U,double Z){return Start+Swing.RotateVector(V(U,Beside,U*Grade+Z));};
        const V Sky=Lean.GetAxisZ(),Mid=Mark(Going*.5,0)+Lean.GetAxisX()*20.+Sky*(43.*Cos);
        const double Half=Long*.5-30.,Deep=46.*Cos;
        Kit.Block(Id,Mid,V(Half,4.5,Deep),Lean);
        Kit.Solid(Id,Mark(5.,47.),V(9,8,57),Frame,Swing);
        if(Crowned)Kit.Solid(Id,Mark(Going-8.,47.),V(9,8,57),Frame,Swing);
        if(!Ornate)return;

        Kit.Box(Id,Mid,V(Half,3.,Deep-2.),Screen(),Lean);
        Kit.Box(Id,Mid+Sky*(Deep-3.),V(Half+4.,8.,3.5),Frame,Lean);
        Kit.Box(Id,Mid-Sky*(Deep-5.),V(Half,6.,5.5),Frame,Lean);
        constexpr int Bays=5;
        for(int K=0;K<=Bays;++K)
        {
            const double U=FMath::Lerp(64.,Going-26.,double(K)/Bays);
            Kit.Box(Id,Mark(U,44.),V(4.5,5.6,42),Frame,Swing);
            if(K==Bays)continue;
            const double Next=U+(Going-90.)*.5/Bays;
            for(const double S:{-1.,1.})
            {
                const V Out=Swing.GetAxisY()*S;
                const FFace F(Mark(Next,45.)+Out*3.,Out);
                Disc(Id,F,0,0,16,.9,Frame,14);
                Disc(Id,F,0,0,12.5,1.6,Cut==1?Trim:Copper,14);
            }
        }
        Hat(Id,Mark(5.,104.),11,15,Copper);
        if(Crowned)Hat(Id,Mark(Going-8.,104.),11,15,Copper);
    }
    // River stones packed under the foot of a flight. They stand on the earth, where the
    // headroom runs out, and carry nothing.
    void Pier(V Start,double Yaw,double Half)
    {
        const int Id=Kit.Panel(Part::Masonry,220);
        const FQuat Swing(V::UpVector,Yaw);
        const double Grade=DeckZ/Going;
        auto Mark=[&](double U,double W,double Z){return Start+Swing.RotateVector(V(U,W,Z));};
        constexpr double Cuts[]={292,214,144,74};
        for(int K=0;K<3;++K)
        {
            const double Tall=Cuts[K+1]*Grade-24.;
            Kit.Block(Id,Mark((Cuts[K]+Cuts[K+1])*.5,0,Tall*.5-10.),V((Cuts[K]-Cuts[K+1])*.5,Half,Tall*.5+10.),Swing);
        }
        if(!Ornate)return;
        const double High=292.*Grade-22.,Low=50.*Grade-22.,Face=Half+1.;
        for(const double S:{-1.,1.})
        {
            const V Out=Swing.GetAxisY()*S;
            Flat(Id,Mark(50,S*Face,-4),Mark(292,S*Face,-4),Mark(292,S*Face,High),Mark(50,S*Face,Low),Slate,Out);
            for(int K=0;K<18;++K)
            {
                const int Row=K/7;
                const double U=88.+34.*(K%7)+15.*(Row%2),Z=15.+30.*Row;
                if(U>276. || Z+15.>U*Grade-24.)continue;
                const double Fat=.8+.35*Stray(K+int(S));
                Kit.Box(Id,Mark(U,S*Face,Z),V(15.*Fat,2.6+Fat,12.*Fat),Shade(Stone,.86+.3*Stray(3*K+5)),Swing);
            }
        }
        Flat(Id,Mark(292,-Face,-4),Mark(292,Face,-4),Mark(292,Face,High),Mark(292,-Face,High),Slate,Swing.GetAxisX());
    }
    void Flights()
    {
        const V Road(1000,-380,0),Flank(-900,630,0);
        const int Climb=Kit.Stairs(Road,UE_DOUBLE_PI,Going,DeckZ,210,Board,Frame);
        const int Ascent=Kit.Stairs(Flank,0,Going,DeckZ,200,Board,Frame);
        // Each stands on two legs of its own where it is high enough to pass beneath.
        for(const double S:{-1.,1.})
        {
            Mass(Climb,V(590,-380+85*S-11.,-24),V(612,-380+85*S+11.,220),Frame);
            Mass(Ascent,V(-512,630+84*S-11.,-24),V(-490,630+84*S+11.,220),Frame);
        }
        // The masts on the terrace are the upper newels of the front flight.
        for(const double S:{-1.,1.})
        {
            Banister(Climb,Road,UE_DOUBLE_PI,110*S,false);
            Banister(Ascent,Flank,0,105*S,true);
        }
        Pier(Road,UE_DOUBLE_PI,84);
        Pier(Flank,0,82);
    }

    // ---- The rim of the terrace ---------------------------------------------------------------

    static constexpr double MastZ=700.;

    // Cover to crouch behind, 92 high and 12 thick, from A to B on a deck. It is as closed as
    // it looks. Out is square to it, on either side.
    void Parapet(int Id,V A,V B,V Out)
    {
        const V Mid=(A+B)*.5,Way=(B-A).GetSafeNormal(),Thick=Out.GetAbs();
        const double Half=(B-A).Size()*.5;
        const V Long=Way.GetAbs()*Half;
        Kit.Block(Id,Mid+Up(46),Long+Thick*6.+Up(46));
        if(!Ornate)return;
        Kit.Box(Id,Mid+Up(44),Long+Thick*3.2+Up(38),Screen());
        Kit.Box(Id,Mid+Up(88),Long+Thick*8.5+Up(4),Frame);
        Kit.Box(Id,Mid+Up(7),Long+Thick*6.+Up(7),Frame);
        const int Count=FMath::Max(1,FMath::RoundToInt32(2.*Half/104.));
        const double Pitch=2.*Half/Count;
        for(int K=0;K<=Count;++K)
            Kit.Box(Id,Mid+Way*FMath::Lerp(-Half+5.5,Half-5.5,double(K)/Count)+Up(45),Way.GetAbs()*5.5+Thick*7.2+Up(45),Frame);
        for(int K=0;K<Count;++K)for(const double S:{-1.,1.})
        {
            const FFace F(Mid+Way*((K+.5)*Pitch-Half)+Out*(3.2*S),Out*S);
            if(Cut==0)
            {
                Disc(Id,F,0,49,21,.9,Frame,16);
                Disc(Id,F,0,49,17,1.6,Copper,16);
            }
            if(Cut==1)for(const double E:{-1.,1.})Batten(Id,F,-.36*E*Pitch,22,.36*E*Pitch,76,3.4,1.6+.5*E,Trim);
            if(Cut==2)Sprig(Kit.Art(Id),Kit.At(F.At(0,47,.7)),Sense(F.Along)*25.,Up(25.),Leaves[0],Leaves[1]);
        }
    }
    void Rail(V A,V B,V Out,int Below)
    {
        const int Id=Kit.Panel(Part::Timber,130);
        Kit.RestOn(Id,Below);
        Parapet(Id,A,B,Out);
    }
    // A mast for the lanterns, under a little hat of its own.
    int Pole(double X,double Y,int Below)
    {
        const int Id=Kit.Panel(Part::Timber,170);
        Kit.RestOn(Id,Below);
        Mass(Id,V(X-14.,Y-14.,DeckZ),V(X+14.,Y+14.,MastZ),Frame);
        if(!Ornate)return Id;
        for(const double Z:{DeckZ-1.,DeckZ+100.,MastZ-46.})Dress(Id,V(X-16.5,Y-16.5,Z),V(X+16.5,Y+16.5,Z+8.),Copper);
        Hat(Id,V(X,Y,MastZ-2.),35,34,Glaze);
        Ball(Id,V(X,Y,MastZ+34.),V(8,8,11),Bright);
        return Id;
    }
    void Rim()
    {
        const V Fore(1,0,0),Aside(0,1,0);
        Mast[0]=Pole(454,-268,SlabFore[0]);
        Mast[1]=Pole(454,-492,SlabFore[0]);
        Mast[2]=Pole(434,494,SlabFore[2]);
        Mast[3]=Pole(-132,500,SlabYard[2]);
        Rail(V(454,-254,DeckZ),V(454,-150,DeckZ),Fore,SlabFore[0]);
        Rail(V(454,-150,DeckZ),V(454,150,DeckZ),Fore,SlabFore[1]);
        Rail(V(454,150,DeckZ),V(454,520,DeckZ),Fore,SlabFore[2]);
        Rail(V(-160,-514,DeckZ),V(245,-514,DeckZ),Aside,SlabYard[0]);
        Rail(V(245,-514,DeckZ),V(460,-514,DeckZ),Aside,SlabFore[0]);
        Rail(V(245,514,DeckZ),V(448,514,DeckZ),Aside,SlabFore[2]);
        Rail(V(-118,514,DeckZ),V(245,514,DeckZ),Aside,SlabYard[2]);
        Rail(V(-608,514,DeckZ),V(-360,514,DeckZ),Aside,SlabStore);
        Rail(V(-614,240,DeckZ),V(-614,520,DeckZ),Fore,SlabStore);
        const int Corner=Kit.Panel(Part::Timber,130);
        Kit.RestOn(Corner,SlabLanding);
        Parapet(Corner,V(-360,739,DeckZ),V(-140,739,DeckZ),Aside);
        Parapet(Corner,V(-146,520,DeckZ),V(-146,733,DeckZ),Fore);
    }

    // ---- The tasting room ----------------------------------------------------------------------

    void Bear(int Id,std::initializer_list<int> Below){for(const int Root:Below)Kit.RestOn(Id,Root);}
    void Tasting()
    {
        const V Fore(1,0,0),Aside(0,1,0);
        TopFront[0]=Infill(V(-190,-520,DeckZ),V(-160,-250,PlateZ),170,{{-455,-315,428,572}});
        TopFront[1]=Infill(V(-190,-30,DeckZ),V(-160,240,PlateZ),170,{{35,175,428,572}});
        TopRear[0]=Infill(V(-620,-520,DeckZ),V(-590,-140,PlateZ),170,{{-400,-260,428,572}});
        TopRear[1]=Infill(V(-620,-140,DeckZ),V(-590,240,PlateZ),170,{{-20,120,428,572}});
        TopPort=Infill(V(-590,-520,DeckZ),V(-190,-490,PlateZ),170,{{-460,-320,428,572}});
        TopStar[0]=Infill(V(-590,210,DeckZ),V(-490,240,PlateZ),150);
        TopStar[1]=Infill(V(-290,210,DeckZ),V(-190,240,PlateZ),150);
        // The outer walls stand on the ones below as well as on the deck.
        Bear(TopFront[0],{SlabLoft[0]});
        Bear(TopFront[1],{SlabLoft[1],SlabStore});
        Bear(TopRear[0],{WallRear[0],SlabLoft[0]});
        Bear(TopRear[1],{WallRear[1],SlabLoft[1]});
        Bear(TopPort,{WallPort[0],SlabLoft[0]});
        Bear(TopStar[0],{SlabStore});
        Bear(TopStar[1],{SlabStore});
        TopFront[2]=Lintel(V(-190,-250,ArchZ),V(-160,-30,PlateZ),TopFront[0],TopFront[1]);
        TopStar[2]=Lintel(V(-490,210,ArchZ),V(-290,240,PlateZ),TopStar[0],TopStar[1]);
        // Paper closes the lights at the back. Those over the terrace stand open.
        Pane(TopRear[0],V(-605,-330,500),-Fore,70,72);
        Pane(TopRear[1],V(-605,50,500),-Fore,70,72);
        Pane(TopPort,V(-390,-505,500),-Aside,70,72);

        const int Truss=Kit.Panel(Part::Timber,150);
        Bear(Truss,{TopFront[0],TopFront[1],TopRear[0],TopRear[1]});
        for(const double Y:{-262.,-18.})Mass(Truss,V(-594,Y-8.,646),V(-186,Y+8.,666),Frame);
        if(!Ornate)return;

        for(const double Y:{-262.,-18.})
        {
            Beam(Truss,V(-390,Y,660),V(-390,Y,EaveZ+Vat.Rise-22.),7,7,Frame);
            for(const double S:{-1.,1.})Beam(Truss,V(-390,Y,684),V(-390+104*S,Y,EaveZ+.6*Vat.Rise-34.),5,5,Frame);
            Dress(Truss,V(-400,Y-10.,644),V(-380,Y+10.,690),Copper);
            Lamp(Truss,V(-390,Y,650),4,19);
        }
        // Plates carry the feet of the rafters.
        Dress(TopFront[0],V(-197,-527,PlateZ-3.),V(-153,-250,686),Frame);
        Dress(TopFront[2],V(-197,-250,PlateZ-3.),V(-153,-30,686),Frame);
        Dress(TopFront[1],V(-197,-30,PlateZ-3.),V(-153,247,686),Frame);
        Dress(TopRear[0],V(-627,-527,PlateZ-3.),V(-583,-140,686),Frame);
        Dress(TopRear[1],V(-627,-140,PlateZ-3.),V(-583,247,686),Frame);
        Dress(TopPort,V(-583,-526,PlateZ-3.),V(-197,-484,690),Frame);
        Dress(TopStar[2],V(-583,204,PlateZ-3.),V(-197,246,690),Frame);
        const int Hosts[]={TopRear[0],TopRear[1],TopFront[0],TopFront[1]};
        for(int K=0;K<4;++K)
        {
            const V Foot(K<2?-605.:-175.,K%2?225.:-505.,0);
            Dress(Hosts[K],Foot+V(-21.5,-21.5,DeckZ),Foot+V(21.5,21.5,PlateZ+4.),Frame);
            for(const double Z:{DeckZ+30.,PlateZ-60.})Dress(Hosts[K],Foot+V(-23.5,-23.5,Z),Foot+V(23.5,23.5,Z+8.),Copper);
        }

        Badge(TopFront[2],FFace(V(-154.4,-140,0),Fore),0,634,29,Cream);
        Curtain(TopFront[2],FFace(V(-150,-140,0),Fore),-102,102,ArchZ-3.,50,5);
        Curtain(TopStar[2],FFace(V(-390,250,0),Aside),-92,92,ArchZ-3.,44,4);
        const FFace Road(V(-160,0,0),Fore);
        for(int K=0;K<2;++K)
        {
            const double Y0=K?35.:-455.,Y1=Y0+140.;
            Shutter(TopFront[K],Road,Y0,Y1,587,84);
            // A trough of young tea under each open light.
            Dress(TopFront[K],V(-158,Y0+4.,400),V(-134,Y1-4.,421),Cloth);
            Dress(TopFront[K],V(-158,Y0+2.,419),V(-132,Y1-2.,424),Frame);
            for(int J=0;J<5;++J)
            {
                const double Fat=12.+4.*Stray(J+9*K);
                Ball(TopFront[K],V(-145,Y0+16.+27.*J,424),V(10,Fat,Fat),Shade(Leaves[J%2],1.05),8);
            }
        }
    }

    // ---- Black tile ------------------------------------------------------------------------------

    // Overlapping courses on any surface. At(S,T,Lift) gives its points, with T climbing from the
    // lip, and Marks are the places along it to sample. Away is downhill, on the level.
    template<class FShape> void Courses(int Id,const FShape& At,TConstArrayView<double> Marks,int Count,V Away)
    {
        TArray<V> Skin,Lip;
        TArray<Paint> Hues;
        for(int C=0;C<Count;++C)
        {
            const double T0=double(C)/Count,T1=(C+1.)/Count;
            Skin.Reset();
            Lip.Reset();
            Hues.Reset();
            for(int J=0;J<Marks.Num();++J)
            {
                const V Edge=Kit.At(At(Marks[J],T0,4.6));
                Skin.Add(Edge);
                Lip.Add(Edge);
                Hues.Add(Shade(Tile,1.35+.6*Stray(17*C+J)));
            }
            for(const double S:Marks)
            {
                Skin.Add(Kit.At(At(S,T1,.8)));
                Lip.Add(Kit.At(At(S,T0,-1.)));
                Hues.Add(Shade(Tile,.75));
            }
            Sheet(Kit.Art(Id),Skin,Marks.Num(),Hues,Sense(Away+Up(1)));
            Sheet(Kit.Art(Id),Lip,Marks.Num(),MakeArrayView(&Glaze,1),Sense(Away));
        }
    }
    // One row of round cover tiles, up a surface from its lip, with a copper eye at the foot.
    struct FStation {V Spot,Over,Side;};    // a point, its normal and the way along the course
    void Cover(int Id,TConstArrayView<FStation> Row,double R,int Sides=8)
    {
        TArray<V,TInlineAllocator<48>> Grid;
        for(const FStation& S:Row)for(int J=0;J<5;++J)
        {
            const double A=J*UE_DOUBLE_PI*.25;
            Grid.Add(Kit.At(S.Spot+S.Side*(R*cos(A))+S.Over*(R*sin(A))));
        }
        Sheet(Kit.Art(Id),Grid,5,MakeArrayView(&Glaze,1),Sense(Row[0].Over));
        const V Down=(Row[0].Spot-Row[1].Spot).GetSafeNormal(),Foot=Row[0].Spot+Row[0].Over*1.5;
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Down);
        Spin(Id,Foot+Down*.6,{{1.2*R,0},{0,0}},Glaze,Sides,Lie);
        Spin(Id,Foot+Down*1.4,{{.7*R,0},{0,0}},Copper,Sides,Lie);
    }

    // Part of one side of the great roof, with everything that is fixed under it.
    void Tiled(int Id,int Side,double From,double To)
    {
        // Colliders lie in bands up the slope. The swept corners of the lower ones are apart.
        constexpr double Bands[]={0,.25,.5,.75,1};
        for(int K=0;K<4;++K)
        {
            TArray<double,TInlineAllocator<4>> Cuts;
            Cuts.Add(From);
            if(K<2 && From<-.7)Cuts.Add(-.62);
            if(K<2 && To>.7)Cuts.Add(.62);
            Cuts.Add(To);
            for(int J=0;J+1<Cuts.Num();++J)
                Ply(Id,Roof.On(Side,Cuts[J],Bands[K],4.),Roof.On(Side,Cuts[J+1],Bands[K],4.),
                    Roof.On(Side,Cuts[J],Bands[K+1],4.),Roof.On(Side,Cuts[J+1],Bands[K+1],4.),7.);
        }
        if(!Ornate)return;

        TArray<double,TInlineAllocator<16>> Marks;
        constexpr double Spread[]={0,.24,.46,.63,.76,.87,.94,1};
        if(From<-.5)for(int J=7;J>0;--J)Marks.Add(-Spread[J]);
        Marks.Add(0.);
        if(To>.5)for(int J=1;J<8;++J)Marks.Add(Spread[J]);
        const V Lean=Roof.Normal(Side,0,0),Away=V(Lean.X,Lean.Y,0).GetSafeNormal();
        Courses(Id,[&](double S,double T,double Lift){return Roof.On(Side,S,T,Lift);},Marks,9,Away);

        // Rows keep a fixed distance from the middle of the side, and stop where it is hipped.
        const double Girth=Roof.Girth(Side,0);
        auto Crown=[&](double Off)
        {
            return Side%2?1.-Off/FCanopy::HalfX:FMath::Min(1.,(FCanopy::HalfY-Off)/(FCanopy::HalfY-FCanopy::Crest));
        };
        for(const double E:{-1.,1.})
        {
            if(FMath::Abs(E<0.?From:To)<.5)continue;
            for(double Off=16.5;Off<Girth-6.;Off+=33.)
            {
                const double Top=.985*Crown(Off);
                const int Count=FMath::Max(1,FMath::CeilToInt32(6.*Top));
                TArray<FStation,TInlineAllocator<8>> Row;
                for(int I=0;I<=Count;++I)
                {
                    const double T=Top*I/Count,S=E*Off/Roof.Girth(Side,T);
                    Row.Add({Roof.On(Side,S,T,2.5),Roof.Normal(Side,S,T),
                             (Roof.Bare(Side,S+.01,T)-Roof.Bare(Side,S-.01,T)).GetSafeNormal()});
                }
                Cover(Id,Row,6.6);
            }
            for(double Off=41.;Off<Girth-30.;Off+=82.)
            {
                const double Top=.97*Crown(Off);
                TArray<V,TInlineAllocator<4>> Line;
                for(int I=0;I<4;++I)
                {
                    const double T=Top*I/3.;
                    Line.Add(Kit.At(Roof.On(Side,E*Off/Roof.Girth(Side,T),T,-25.)));
                }
                Bent(Kit.Art(Id),Line,Sense(Roof.Normal(Side,0,.4)),4.5,4.5,12,12,Frame);
            }
        }

        // Boards line the slope, and a copper thread picks out the sweep of its eave.
        TArray<V> Lining;
        TArray<V,TInlineAllocator<16>> Fascia,Thread;
        for(const double T:{.01,.3,.6,.985})for(const double S:Marks)Lining.Add(Kit.At(Roof.On(Side,S,T,-13.)));
        Sheet(Kit.Art(Id),Lining,Marks.Num(),MakeArrayView(&Board,1),-V::UpVector);
        for(const double S:Marks)
        {
            const V Eave=Kit.At(Roof.Bare(Side,S,.012));
            Fascia.Add(Eave-Up(17));
            Thread.Add(Eave-Up(21));
        }
        Bent(Kit.Art(Id),Fascia,V::UpVector,5,5,16,16,Frame);
        Bent(Kit.Art(Id),Thread,V::UpVector,6.6,6.6,5,5,Copper);
    }
    // The ends of the ridge. Way points out along it.
    void Finial(V End,V Way)
    {
        FMesh& Mesh=Kit.Art(RoofRidge);
        auto Mark=[&](double Out,double Rise){return Kit.At(End+Way*Out+Up(Rise));};
        if(Cut==0)
        {
            const V Horn[]={Mark(-16,-8),Mark(10,-3),Mark(33,10),Mark(47,33),Mark(47,61),Mark(35,80)};
            Limb(Mesh,Eased(Horn,2),14,11,3,8,Glaze);
            Ball(RoofRidge,End+Way*34.+Up(82),V(8),Bright);
        }
        if(Cut==1)
        {
            const V Tail[]={Mark(-16,-6),Mark(8,2),Mark(22,22),Mark(20,52),Mark(6,76)};
            const V Fin[]={Mark(-10,-10),Mark(24,-4),Mark(48,12),Mark(62,40),Mark(60,66)};
            Limb(Mesh,Eased(Tail,2),13,10,2.5,8,Glaze,true);
            Limb(Mesh,Eased(Fin,2),13,10,2.5,8,Glaze,true);
            Ball(RoofRidge,End+Way*26.+Up(20),V(9),Bright);
        }
        if(Cut==2)
        {
            TArray<V,TInlineAllocator<24>> Scroll;
            Scroll.Add(Mark(-16,-8));
            for(int I=0;I<=16;++I)
            {
                const double A=.46*I,Q=30.*(1.-.052*I);
                Scroll.Add(Mark(12.+Q*sin(A),24.-Q*cos(A)));
            }
            Limb(Mesh,Scroll,11,8,3,7,Glaze);
            Ball(RoofRidge,End+Way*12.+Up(24),V(7),Bright);
        }
    }
    void GreatRoof()
    {
        // Each half of the long slopes stands on the wall below it, and each hip on its end wall.
        // S runs +Y at the front and -Y at the back.
        for(int& Id:RoofSlope)Id=Kit.Panel(Part::Roof,180);
        for(int& Id:RoofHip)Id=Kit.Panel(Part::Roof,180);
        Bear(RoofSlope[0],{TopFront[0],TopFront[2]});
        Bear(RoofSlope[1],{TopFront[1],TopFront[2]});
        Bear(RoofSlope[2],{TopRear[0]});
        Bear(RoofSlope[3],{TopRear[1]});
        Bear(RoofHip[0],{TopPort});
        Bear(RoofHip[1],{TopStar[0],TopStar[1]});
        Tiled(RoofSlope[0],0,-1,0);
        Tiled(RoofSlope[1],0,0,1);
        Tiled(RoofSlope[2],2,0,1);
        Tiled(RoofSlope[3],2,-1,0);
        Tiled(RoofHip[0],3,-1,1);
        Tiled(RoofHip[1],1,-1,1);

        RoofRidge=Kit.Panel(Part::Roof,170);
        for(const int Below:RoofSlope)Kit.RestOn(RoofRidge,Below);
        const double Top=EaveZ+Vat.Rise;
        Kit.Block(RoofRidge,V(-390,-140,Top+12.),V(20,212,16));
        if(!Ornate)return;

        for(int K=0;K<2;++K)for(const double S:{-1.,1.})
        {
            // The hips are capped as far as the corners, and then turn up into the sky.
            const int Id=RoofHip[K],Side=K?1:3;
            TArray<V,TInlineAllocator<16>> Line;
            for(int I=0;I<=8;++I)Line.Add(Roof.Bare(Side,S,1.-I/8.)+Up(4));
            const V Tip=Line[8],Out=V(Tip.X-Line[7].X,Tip.Y-Line[7].Y,0).GetSafeNormal();
            Line.Add(Tip+Out*17.+Up(10));
            Line.Add(Tip+Out*28.+Up(29));
            Line.Add(Tip+Out*31.+Up(52));
            for(V& P:Line)P=Kit.At(P);
            Bent(Kit.Art(Id),Line,V::UpVector,11,4.5,18,8,Glaze);
            Ball(Id,Tip+Out*29.+Up(56),V(8),Bright);

            // A bell under every corner, with a cloth tail to ring it.
            const V Hook=Roof.Bare(Side,S,.02)-Up(16);
            Kit.Rod(Id,Hook,Hook-Up(16),1.2,Soot,4);
            Spin(Id,Hook-Up(36),{{11,0},{8.5,7},{7,17},{0,22}},Bright,9);
            FMesh& Silk=Kit.Ribbon(Id);
            const int First=Silk.P.Num();
            for(int J=0;J<3;++J)
            {
                const V High=Hook-Up(34.+17.*J),Low=High-Up(17),Wide=Out*(5.+J);
                Silk.Quad(Kit.At(Low-Wide),Kit.At(Low+Wide),Kit.At(High+Wide),Kit.At(High-Wide),J%2?Cream:Cloth);
                for(int I=0;I<4;++I)Silk.UV[First+4*J+I].X=.16*(I<2?J+1:J);
            }
        }

        // The ridge is stacked in three and dips a little in the middle.
        TArray<V,TInlineAllocator<12>> Base,Body,Cap;
        for(int I=0;I<=8;++I)
        {
            const double S=I/4.-1.;
            const V P=Kit.At(V(-390,-140+212*S,Top-5.+8.*S*S));
            Base.Add(P-Up(32));    // it reaches down to the slopes on both sides
            Body.Add(P+Up(17));
            Cap.Add(P+Up(32));
        }
        Bent(Kit.Art(RoofRidge),Base,V::UpVector,20,20,49,49,Glaze);
        Bent(Kit.Art(RoofRidge),Body,V::UpVector,14,14,13,13,Shade(Tile,1.4));
        Limb(Kit.Art(RoofRidge),Cap,9,8,9,8,Glaze);
        for(const double S:{-1.,1.})
        {
            for(int K=0;K<9;++K)
            {
                const double Y=-168.+42.*K;
                Disc(RoofRidge,FFace(V(-390+20.6*S,-140+Y,0),V(S,0,0)),0,Top+3.+8.*FMath::Square(Y/212.),6,.4,Copper,9);
            }
            Finial(V(-390,-140+212*S,Top+22.),V(0,S,0));
            Lamp(RoofSlope[S<0.?0:1],V(-84,-140+118*S,EaveZ+10.),6,15);
        }
    }

    // ---- The copper teapot --------------------------------------------------------------------------

    // Steam from the spout. It is two ribbons of cloth, held at the mouth and loose above it.
    void Steam(int Id,V Mouth,V Way)
    {
        FMesh& Silk=Kit.Ribbon(Id);
        for(const double S:{-1.,1.})
        {
            constexpr int Rows=14;
            const int First=Silk.P.Num();
            const V Plane=S<0.?V(1,0,0):V(.64,.768,0);
            const double Tall=S<0.?168.:122.,Phase=S<0.?0.:2.5;
            auto Path=[&](double T)
            {
                return Mouth+Way*(30.*sin(4.8*T+Phase)*T/(T+.2)+30.*T)+Up(Tall*T);
            };
            TArray<V,TInlineAllocator<32>> Grid;
            for(int I=0;I<=Rows;++I)
            {
                const double T=double(I)/Rows;
                const V Run=Path(T+.02)-Path(T-.02),Wide=(Run^Plane).GetSafeNormal()*(3.+13.*sin(UE_DOUBLE_PI*FMath::Pow(T,.8)));
                Grid.Add(Kit.At(Path(T)-Wide));
                Grid.Add(Kit.At(Path(T)+Wide));
            }
            Sheet(Silk,Grid,2,MakeArrayView(&Vapour,1),Sense(Plane));
            for(int K=First;K<Silk.P.Num();++K)Silk.UV[K].X=1.3*((K-First)/2)/Rows;
        }
    }
    // What lifts the pot clear of the ridge: a cradle over a brazier, a lit upper storey with a
    // roof of its own, or a ring on four bent legs over open flame.
    void Perch(int Id,V Foot,double Top)
    {
        const V Axis(Foot.X,Foot.Y,0);
        FMesh& Mesh=Kit.Art(Id);
        if(Cut==1)
        {
            Dress(Id,Axis+V(-54,-54,Top-72.),Axis+V(54,54,Top+16.),Frame);
            Dress(Id,Axis+V(-44,-44,Top+10.),Axis+V(44,44,Top+120.),PaperLit);
            constexpr double In[]={1,.62,.3},Marks[]={-1,-.8,-.5,0,.5,.8,1};
            for(int J=0;J<4;++J)
            {
                const FQuat Swing(V::UpVector,J*Quarter);
                auto On=[&](double Out,double Side,double Z){return Axis+Swing.RotateVector(V(Out,Side,Z));};
                const V Away=Swing.RotateVector(V(1,0,0));
                Kit.Box(Id,On(45,45,Top+64.),V(6,6,58),Frame,Swing);
                for(const double Side:{-15.,15.})Kit.Box(Id,On(45,Side,Top+64.),V(1.8,1.8,56),Frame,Swing);
                for(const double Z:{Top+20.,Top+56.,Top+92.})Kit.Box(Id,On(45,0,Z),V(2.6,44,2.4),Frame,Swing);
                // Four little slopes, swept like the great roof below them.
                TArray<V,TInlineAllocator<24>> Slope,Lining;
                for(const double Far:In)for(const double S:Marks)
                {
                    const double Low=(Far-.3)/.7,Curl=24.*FMath::Abs(S*S*S)*Low*Low;
                    const V P=On(104.*Far,104.*Far*S,Foot.Z-18.-46.*Low*(1.4-.4*Low)+Curl);
                    Slope.Add(Kit.At(P));
                    Lining.Add(Kit.At(P-Up(6)));
                }
                Sheet(Mesh,Slope,7,MakeArrayView(&Tile,1),Sense(Away+Up(1)));
                Sheet(Mesh,Lining,7,MakeArrayView(&Frame,1),-V::UpVector);
                TArray<V,TInlineAllocator<8>> Eave,Rib;
                for(const double S:Marks)
                    Eave.Add(Kit.At(On(104,104.*S,Foot.Z-70.+24.*FMath::Abs(S*S*S))));
                Bent(Mesh,Eave,V::UpVector,4,4,8,8,Copper);
                for(const double Far:{.3,.55,.8,1.,1.12})
                {
                    const double Low=(Far-.3)/.7;
                    Rib.Add(Kit.At(On(104.*Far,104.*Far,Foot.Z-16.-46.*Low*(1.4-.4*Low)+24.*Low*Low*(Far>1.?1.5:1.))));
                }
                Bent(Mesh,Rib,V::UpVector,6,3.5,10,6,Glaze);
            }
            Dress(Id,Axis+V(-37,-37,Foot.Z-22.),Axis+V(37,37,Foot.Z-3.),Frame);
            Spin(Id,Foot,{{46,-7},{58,1},{0,1}},Bright,20);
            Kit.Kindle(Id,Kit.At(Axis+V(70,0,Top+50.)),24,Vat.Lamp);
            return;
        }
        // The roof falls away from the ridge, so the legs have some way to go.
        const double Slope=EaveZ+.757*Vat.Rise-5.;
        for(const double SX:{-1.,1.})for(const double SY:{-1.,1.})
        {
            if(Cut==0)
            {
                Beam(Id,Axis+V(62*SX,54*SY,Slope),Axis+V(45*SX,45*SY,Foot.Z-9.),6.5,6.5,Frame);
                continue;
            }
            const V Leg[]={Kit.At(Axis+V(62*SX,50*SY,Slope)),Kit.At(Axis+V(82*SX,64*SY,Slope+44.)),
                           Kit.At(Axis+V(74*SX,60*SY,Top+26.)),Kit.At(Axis+V(46*SX,42*SY,Foot.Z-4.))};
            Limb(Mesh,Eased(Leg,2),6.5,8,6.5,8,Copper);
        }
        Spin(Id,Axis+Up(Top+30.),{{14,0},{40,6},{46,17},{42,17}},Copper,16);
        Spin(Id,Axis+Up(Top+30.),{{42,15},{0,15}},Paint(0xb93416,.78f,0.f,.74f),20);
        Kit.Coals(Id,Kit.At(Axis+Up(Top+45.)),41.);
        Kit.Ignite(Id,Kit.At(Axis+Up(Top+42.)),48.,47.,24,Kit.At(Axis+V(60,0,Top+56.)));
        if(Cut==0)
        {
            for(const double S:{-1.,1.})
            {
                Beam(Id,Axis+V(-58,46*S,Foot.Z-9.),Axis+V(58,46*S,Foot.Z-9.),6,7,Frame);
                Beam(Id,Axis+V(46*S,-58,Foot.Z-9.5),Axis+V(46*S,58,Foot.Z-9.5),6,6.5,Frame);
            }
            Spin(Id,Foot,{{52,-6},{66,2},{0,2}},Bright,22);
            return;
        }
        Mesh.Hoop(Kit.At(Foot-Up(3)),62,6.5,Bright,26,7,Kit.Turn());
    }
    void Emblem()
    {
        // Leave room between the coal bed and the underside of the pot.
        // The middle kettle stands over lit paper instead of a fire.
        constexpr double Seats[]={112,152,121},Sizes[]={1.,.9,1.04},Turns[]={Quarter,-Quarter,Quarter-.35};
        const double Top=EaveZ+Vat.Rise,S=Sizes[Cut];
        const V Foot(-390,-140,Top+Seats[Cut]);
        const FQuat Lie(V::UpVector,Turns[Cut]);    // its spout runs out along local +X
        const int Stand=Kit.Panel(Part::Timber,170);
        Kit.RestOn(Stand,RoofRidge);
        Kit.Block(Stand,V(Foot.X,Foot.Y,(Top+24.+Foot.Z)*.5),V(54,54,(Foot.Z-Top-24.)*.5));
        const int Pot=Kit.Panel(Part::Prop,170);
        Kit.RestOn(Pot,Stand);
        Kit.Block(Pot,Foot+Up(62.*S),V(88,58,62)*S,Lie);
        Kit.Block(Pot,Foot+Up(62.*S),V(58,88,62)*S,Lie);
        if(!Ornate)return;

        Perch(Stand,Foot,Top);
        FMesh& Mesh=Kit.Art(Pot);
        const FQuat Pose=Kit.Turn(Lie);
        const V Heart=Kit.At(Foot);
        const Paint Fleck=Shade(Copper,.84);
        auto On=[&](double X,double Z){return Heart+Pose.RotateVector(V(X,0,Z)*S);};
        double Belly=108.,Waist=60.,Brim=128.;
        V Mouth=Heart;
        FOutline Body;
        int Round=30,Flutes=0;
        // The far end of a spout rolls over into a lip and goes down into a dark throat. Each row gives
        // the way on from the mouth and the radius, both as shares of the tip, and then the light.
        static constexpr double Lip[][3]={{-.5,1.,.8},{-.24,1.16,1.1},{-.04,1.34,1.3},{.18,1.38,1.34},{.34,1.28,1.3},{.38,1.1,1.2},
            {.28,.95,.7},{-.02,.86,.26},{-.8,.76,.1}};
        // A spout is one skin from end to end. Its root spreads over the wall of the pot and lies just
        // inside it, so they meet without a gap or a hard corner. All of it is worked out in the frame
        // of the pot, where the spout leaves along X.
        auto Pour=[&](TConstArrayView<V> Marks,double Root,double Mid,double Tip)
        {
            constexpr int Sides=16;
            FLine Line=Eased(Marks,3);
            Mouth=Line.Last();
            for(V& P:Line)P=Pose.UnrotateVector(P-Heart);
            const int Last=Line.Num()-1;
            auto Girth=[&](double I)
            {
                const double T=2.*I/Last;
                return T<1.?FMath::Lerp(Root,Mid,T):FMath::Lerp(Mid,Tip,T-1.);
            };
            auto Reach=[&](double Z,double A){return WallAt(Body,Z)*Pressed(A,Flutes);};
            auto Ring=[&](int I,double A)
            {
                const V Run=(Line[FMath::Min(I+1,Last)]-Line[FMath::Max(I-1,0)]).GetSafeNormal();
                return Line[I]+(V(-Run.Z,0,Run.X)*cos(A)-V(0,sin(A),0))*Girth(I);
            };
            // The middle of it leaves the wall at the height of Seat. Free is the first row that is
            // outside all the way round.
            int Free=1;
            while(Line[Free].X<Reach(Line[Free].Z,0.))++Free;
            const double Past=Line[Free].X-Reach(Line[Free].Z,0.),Short=Reach(Line[Free-1].Z,0.)-Line[Free-1].X;
            const double Back=Past/(Past+Short),Seat=FMath::Lerp(Line[Free].Z,Line[Free-1].Z,Back),Wide=Girth(Free-Back);
            auto Clear=[&](int I)
            {
                for(int K=0;K<Sides;++K)
                {
                    const V P=Ring(I,K*Tau/Sides);
                    if(P.Size2D()<Reach(P.Z,atan2(P.Y,P.X))+2.)return false;
                }
                return true;
            };
            while(Free+2<Last && !Clear(Free))++Free;
            // A place on the wall, by the angle round the root and the distance from the middle of it.
            auto Place=[&](double A,double R,double Proud)
            {
                const double Aside=-R*sin(A),Z=Seat+R*cos(A);
                double Turn=0.;
                for(int I=0;I<3;++I)Turn=asin(Aside/Reach(Z,Turn));
                const double Out=Reach(Z,Turn)+Proud;
                return V(Out*cos(Turn),Out*sin(Turn),Z);
            };
            TArray<V> Grid;
            TArray<Paint> Hues;
            auto Lay=[&](auto Spot,double Light)
            {
                for(int K=0;K<Sides;++K)Grid.Add(Heart+Pose.RotateVector(Spot(K*Tau/Sides)));
                Hues.Add(Shade(Copper,Light));
            };
            for(const double T:{0.,.22,.5,.76})Lay([&](double A)
            {
                // It sets off along the wall and arrives along the spout.
                const V Near=Place(A,Wide,0.),Far=Ring(Free,A);
                const V Ease=Far-(Ring(Free+1,A)-Ring(Free-1,A)).GetSafeNormal()*(V::Dist(Near,Far)/3.);
                const double U=1.-T;
                return Place(A,1.3*Wide,-1.5)*(U*U*U)+Near*(3.*U*U*T)+Ease*(3.*U*T*T)+Far*(T*T*T);
            },.86+.14*T);
            for(int I=Free;I<Last;++I)Lay([&](double A){return Ring(I,A);},1.);
            const V Along=(Line[Last]-Line[Last-1]).GetSafeNormal(),Over(-Along.Z,0,Along.X);
            for(const auto& Bend:Lip)
                Lay([&](double A){return Line[Last]+(Along*Bend[0]+(Over*cos(A)-V(0,sin(A),0))*Bend[1])*Tip;},Bend[2]);
            Sleeve(Mesh,Grid,Sides,Hues);
            const V Aim=Pose.RotateVector(Along);
            Plate(Mesh,Mouth-Aim*(.76*Tip),.8*Tip,Shade(Copper,.08),12,Tau,FQuat::FindBetweenNormals(V::UpVector,Aim));
        };
        // A lid closes with a rolled edge that lies on the shoulder all the way round. R and Z are the
        // middle of the roll and G is half its thickness, before the pot is brought to size.
        auto Rolled=[&](double R,double Z,double G)
        {
            Turned(Mesh,Heart,{{(R-.57*G)*S,(Z-.82*G)*S},{(R+.57*G)*S,(Z-.82*G)*S},{(R+.98*G)*S,(Z+.17*G)*S},
                {(R+.34*G)*S,(Z+.94*G)*S},{(R-.64*G)*S,(Z+.77*G)*S}},Bright,24,Pose,-2.);
        };
        if(Cut==0)
        {
            // Round and broad, with a hoop over the lid to lift it by.
            Body=Swept({{46,0},{80,9},{102,32},{108,60},{101,90},{80,114},{50,128}});
            Beaten(Mesh,Heart,Body,Round,Flutes,Copper,Fleck,Pose);
            Rolled(56.2,127.2,3.4);
            Beaten(Mesh,Heart,Swept({{55.2,129.2},{51.4,138.6},{31,151},{0,157}}),24,0,Bright,Copper,Pose);
            const V Spout[]={On(86,42),On(122,52),On(147,82),On(162,116),On(186,136)};
            Pour(Spout,28,17,11);
            TArray<V,TInlineAllocator<16>> Hoop,Grip;
            for(int I=0;I<=14;++I)
            {
                // Both ends run on down into the shoulder.
                const double A=FMath::Lerp(-.14,UE_DOUBLE_PI+.14,I/14.);
                Hoop.Add(On(78.*cos(A),110.+126.*sin(A)));
                if(I>3 && I<11)Grip.Add(Hoop.Last());
            }
            Limb(Mesh,Hoop,6.5,6.5,6.5,8,Bright);
            Limb(Mesh,Grip,6.4,11,6.4,10,Rush);
        }
        if(Cut==1)
        {
            // Tall and pear shaped, with a long neck and an ear behind.
            Belly=104.*S;Waist=46.*S;Brim=152.*S;
            Body=Swept({{52*S,0},{88*S,13*S},{104*S,42*S},{98*S,78*S},{78*S,110*S},{57*S,136*S},{47*S,152*S}});
            Beaten(Mesh,Heart,Body,Round,Flutes,Copper,Fleck,Pose);
            Rolled(51.2,150.4,3.6);
            Beaten(Mesh,Heart,Swept({{50.8*S,152*S},{44.6*S,163.6*S},{21*S,174*S},{0,177*S}}),24,0,Bright,Copper,Pose);
            const V Spout[]={On(88,36),On(128,38),On(151,68),On(150,112),On(158,146),On(180,166)};
            Pour(Spout,24,13,9);
            const V Ear[]={On(-82,96),On(-124,120),On(-160,104),On(-168,68),On(-146,36),On(-94,24)};
            Limb(Mesh,Eased(Ear,3),9,8,9,8,Bright);
        }
        if(Cut==2)
        {
            // Pressed into ribs like a melon, under a square timber handle.
            Belly=115.*S;Waist=56.*S;Brim=120.*S;Round=40;Flutes=10;
            Body=Swept({{62*S,0},{97*S,9*S},{115*S,38*S},{115*S,76*S},{97*S,104*S},{61*S,120*S}});
            Beaten(Mesh,Heart,Body,Round,Flutes,Copper,Fleck,Pose);
            Rolled(64.4,118.9,3.8);
            Beaten(Mesh,Heart,Swept({{63.4*S,121*S},{56*S,131.8*S},{27*S,142*S},{0,144*S}}),24,0,Bright,Copper,Pose);
            const V Spout[]={On(94,46),On(134,62),On(160,94),On(186,122)};
            Pour(Spout,32,21,14);
            for(const double E:{-1.,1.})
            {
                const V Arm[]={On(82*E,96),On(92*E,140),On(90*E,186),On(66*E,206)};
                Limb(Mesh,Eased(Arm,3),8,6.5,6.5,8,Bright);
                // Half of the grip, from its middle out.
                const V Grip[]={On(0,210),On(40*E,208.8),On(80*E,206)};
                Limb(Mesh,Grip,11,9.8,8,8,Frame,true);
            }
        }
        // The knob is an egg that sits in the top of the lid.
        const double Fat=12.*S,Tall=(Cut==2?17.:13.)*S;
        Turned(Mesh,Heart+Up(Brim+(Cut==2?34.:36.)*S),{{.34*Fat,-.94*Tall},{.82*Fat,-.57*Tall},{Fat,0},{.82*Fat,.57*Tall},{.42*Fat,.91*Tall},{0,Tall}},
            Trim,14,Pose,-2.);
        // A half round strap lies close about the widest part, and follows the ribs if there are any.
        const double Girt=WallAt(Body,Waist);
        Beaten(Mesh,Heart,{{Girt-1.2,Waist-4.5},{Girt+3.3,Waist-3.1},{Girt+4.5,Waist},{Girt+3.3,Waist+3.1},{Girt-1.2,Waist+4.5}},
            Round,Flutes,Bright,Bright,Pose);
        // The house mark, on both of the sides that the road and the hills see.
        for(const double E:{-1.,1.})
        {
            const V Side=Lie.GetAxisY()*E;
            const FFace F(Foot+Side*Belly,Side);
            Spin(Pot,F.At(0,Waist),{{38,-20},{38,4}},Copper,18,F.Lie);
            Badge(Pot,FFace(Foot+Side*(Belly+3.),Side),0,Waist,33,Cream);
        }
        const V Way=Lie.GetAxisX();
        Steam(Pot,Foot+Lie.RotateVector(Pose.UnrotateVector(Mouth-Heart))+Way*4.,Way);
    }

    // ---- The lower eaves -----------------------------------------------------------------------------

    // A skirt of tile below the edge of the deck, from A to B at its root. Out leads away from
    // the house. Its lowest edge clears 262. S runs from A to B and T climbs from lip to root.
    void Skirt(V A,V B,V Out,EEnd First,EEnd Last,std::initializer_list<int> Below)
    {
        const int Id=Kit.Panel(Part::Roof,120);
        Bear(Id,Below);
        constexpr double Reach=96.,Drop=36.;
        const double Long=(B-A).Size();
        const V Way=(B-A)/Long;
        // At a corner the skirt runs on to a mitre, and free ends and corners both curl.
        auto Low=[&](double T){return First==EEnd::Corner?-Reach*(1.-T):0.;};
        auto High=[&](double T){return Long+(Last==EEnd::Corner?Reach*(1.-T):0.);};
        auto Bare=[&](double S,double T,double Curl)
        {
            const double Far=1.-T,D=FMath::Lerp(Low(T),High(T),S);
            double Lift=0.;
            if(First!=EEnd::Joined)Lift+=FMath::Cube(FMath::Max(0.,1.-(D-Low(T))/170.));
            if(Last!=EEnd::Joined)Lift+=FMath::Cube(FMath::Max(0.,1.-(High(T)-D)/170.));
            return A+Way*D+Out*(Reach*Far)+Up(Curl*Lift*Far*Far-Drop*Far*(1.5-.5*Far));
        };
        Ply(Id,Bare(0,0,0)+Up(3),Bare(1,0,0)+Up(3),Bare(0,1,0)+Up(3),Bare(1,1,0)+Up(3),6.);
        if(!Ornate)return;

        auto Over=[&](double S,double T)
        {
            const V Face=((Bare(S+.01,T,46)-Bare(S-.01,T,46))^(Bare(S,T+.01,46)-Bare(S,T-.01,46))).GetSafeNormal();
            return Face.Z<0.?-Face:Face;
        };
        auto On=[&](double S,double T,double Lift){return Bare(S,T,46)+Over(S,T)*Lift;};
        constexpr double Marks[]={0,.05,.12,.21,.33,.5,.67,.79,.88,.95,1};
        Courses(Id,On,Marks,3,Out);
        const int Rows=FMath::Max(2,FMath::RoundToInt32(Long/32.)),Extra=3;
        const double Pitch=Long/Rows;
        for(int K=-Extra;K<Rows+Extra;++K)
        {
            // A row beyond the root is cut short by the mitre.
            const double D=(K+.5)*Pitch,Past=FMath::Max(0.,FMath::Max(-D,D-Long));
            if((K<0 && First!=EEnd::Corner) || (K>=Rows && Last!=EEnd::Corner) || Past>.86*Reach)continue;
            const double Top=.985*(1.-Past/Reach);
            const int Count=FMath::Max(1,FMath::CeilToInt32(3.*Top));
            TArray<FStation,TInlineAllocator<4>> Row;
            for(int I=0;I<=Count;++I)
            {
                const double T=Top*I/Count,S=(D-Low(T))/(High(T)-Low(T));
                Row.Add({On(S,T,2.5),Over(S,T),Way});
            }
            Cover(Id,Row,6.2,10);
        }
        TArray<V,TInlineAllocator<12>> Fascia,Thread;
        TArray<V,TInlineAllocator<36>> Soffit;
        for(const double S:Marks)
        {
            const V Lip=Kit.At(Bare(S,.02,46));
            Fascia.Add(Lip-Up(14));
            Thread.Add(Lip-Up(17));
        }
        for(const double T:{.02,.5,1.})for(const double S:Marks)Soffit.Add(Kit.At(On(S,T,-7)));
        Bent(Kit.Art(Id),Fascia,V::UpVector,4,4,13,13,Frame);
        Bent(Kit.Art(Id),Thread,V::UpVector,5.4,5.4,4.5,4.5,Copper);
        Sheet(Kit.Art(Id),Soffit,int(UE_ARRAY_COUNT(Marks)),MakeArrayView(&Board,1),-V::UpVector);
        const int Arms=FMath::Max(2,FMath::RoundToInt32(Long/140.));
        for(int K=0;K<Arms;++K)
        {
            const V Root=A+Way*((K+.5)*Long/Arms);
            Beam(Id,Root-Up(17),Root+Out*86.-Up(40),4.5,5.5,Frame);
        }
        // A verge closes each free end. A corner needs only one, and the skirt that ends there has it.
        auto Verge=[&](double S,V Lead)
        {
            TArray<V,TInlineAllocator<8>> Line;
            for(int I=0;I<=4;++I)Line.Add(Kit.At(Bare(S,1.-I/4.,46)+Up(2)));
            const V Tip=Bare(S,0,46)+Up(2);
            Line.Add(Kit.At(Tip+Lead*12.+Up(9)));
            Line.Add(Kit.At(Tip+Lead*18.+Up(25)));
            Bent(Kit.Art(Id),Line,V::UpVector,7.5,3.5,13,6,Glaze);
            Ball(Id,Tip+Lead*17.+Up(28),V(5.5),Bright);
        };
        if(First==EEnd::Free)Verge(0,Out);
        if(Last==EEnd::Free)Verge(1,Out);
        if(Last==EEnd::Corner)Verge(1,(Out+Way).GetSafeNormal());
    }
    void Skirts()
    {
        const V Fore(1,0,0),Aside(0,1,0);
        constexpr double Root=320.;
        // Neither flight has one over it, and the chimney comes up through a gap in the -Y side.
        Skirt(V(460,-250,Root),V(460,150,Root),Fore,EEnd::Free,EEnd::Joined,{SlabFore[1],SlabFore[0]});
        Skirt(V(460,150,Root),V(460,520,Root),Fore,EEnd::Joined,EEnd::Corner,{SlabFore[2]});
        Skirt(V(460,520,Root),V(160,520,Root),Aside,EEnd::Corner,EEnd::Joined,{SlabFore[2],SlabYard[2]});
        Skirt(V(160,520,Root),V(-118,520,Root),Aside,EEnd::Joined,EEnd::Free,{SlabYard[2]});
        Skirt(V(460,-520,Root),V(176,-520,Root),-Aside,EEnd::Free,EEnd::Free,{SlabFore[0],SlabYard[0]});
        Skirt(V(16,-520,Root),V(-200,-520,Root),-Aside,EEnd::Free,EEnd::Joined,{SlabYard[0],WallPort[1]});
        Skirt(V(-200,-520,Root),V(-620,-520,Root),-Aside,EEnd::Joined,EEnd::Corner,{SlabLoft[0],WallPort[0]});
        Skirt(V(-620,-520,Root),V(-620,-90,Root),-Fore,EEnd::Corner,EEnd::Joined,{SlabLoft[0],WallRear[0]});
        Skirt(V(-620,-90,Root),V(-620,490,Root),-Fore,EEnd::Joined,EEnd::Free,{SlabStore,WallRear[1],WallRear[2]});
    }

    // ---- Fire --------------------------------------------------------------------------------------------

    void Fire()
    {
        const V Fore(1,0,0),Aside(0,1,0);
        const int Kiln=Kit.Panel(Part::Masonry,280);
        Kit.Block(Kiln,V(70,-412.5,41),V(110,77.5,51));
        Kit.Block(Kiln,V(70,-442,248),V(62,46,50));    // the hood
        // The chimney stands outside, against the wall, and its upper half needs the lower.
        const int Flue=Kit.Panel(Part::Masonry,270),Stack=Kit.Panel(Part::Masonry,200);
        Kit.RestOn(Stack,Flue);
        Mass(Flue,V(36,-640,-24),V(156,-522,420),Clay);
        Mass(Stack,V(44,-632,420),V(148,-530,850),Clay);
        Kit.Block(Stack,V(96,-581,882),V(42,42,32));
        if(!Ornate)return;

        for(const int Id:{Flue,Stack})Blush(Id,0,-10,900);
        Dress(Kiln,V(-40,-490,-10),V(180,-335,86),Brick);
        Dress(Kiln,V(-46,-490,83),V(186,-329,92),Stone);
        Dress(Kiln,V(-46,-489,-10),V(186,-331,9),Slate);
        const FFace Front(V(70,-335,0),Aside);
        for(int K=0;K<22;++K)
        {
            const double U=-98.+19.*(K%11)+9.*(K/11),Z=K<11?70.:16.+48.*Stray(K);
            if(K>=11 && FMath::Abs(FMath::Abs(U)-55.)<42.)continue;
            Plank(Kiln,Front,U,Z,8.6,5,1.2,Shade(Brick,.72+.6*Stray(K+40)));
        }
        for(const double S:{-1.,1.})
        {
            // A fire below and a copper pan above, with leaf in it.
            const double U=55.*S;
            Disc(Kiln,Front,U,32,28,1.8,Soot,12,UE_DOUBLE_PI);
            Plank(Kiln,Front,U,21,28,11,1.8,Soot);
            const Paint Char(0x5c241b,.83f,0.f,.13f);
            Disc(Kiln,Front,U,30,20,2.5,Char,20,UE_DOUBLE_PI);
            Plank(Kiln,Front,U,21.5,20,8.5,2.5,Char);
            Kit.Ignite(Kiln,Kit.At(Front.At(U,12,8.)),19.,43.,12.);
            // One roll of stone goes up one jamb, over the arch and down to the plinth again.
            FLine Arch;
            Arch.Add(Kit.At(Front.At(U-30.,8,1)));
            for(int J=0;J<=12;++J)
            {
                const double A=UE_DOUBLE_PI*(1.-J/12.);
                Arch.Add(Kit.At(Front.At(U+30.*cos(A),32.+30.*sin(A),1)));
            }
            Arch.Add(Kit.At(Front.At(U+30.,8,1)));
            Limb(Kit.Art(Kiln),Arch,5,5,5,5,Stone);
            // The pan is a broad bowl with its lip rolled over, dull at the foot and polished on
            // top. It ends a little way in under the leaf, which hides the floor.
            const V Pan(70+55*S,-410,92);
            const int Seat=Kit.Art(Kiln).P.Num();
            Spin(Kiln,Pan,{{30,-1},{40.5,5.8},{46.8,12.8}},Copper,28);
            Spin(Kiln,Pan,{{45.7,11.7},{47.5,11.6},{48.7,12.7},{48.6,14.3},{47.3,15.3},{45.7,14.9},{34.5,4.4}},Bright,28);
            Blush(Kiln,Seat,91,107);
            Heap(Kit.Art(Kiln),Kit.At(Pan+Up(6.7)),38.4,9.5,20,Leaves[S<0.?1:3],Kit.Turn());
            // Its handle is a turned grip in a copper socket, and the socket closes over the lip.
            // The grip stays a lathe of its own, which is what the engraver lays wood grain on.
            const V Root=Pan+V(0,44,12);
            const FQuat Aim=FQuat::FindBetweenNormals(V::UpVector,V(0,28,5).GetSafeNormal());
            Spin(Kiln,Root,{{0,-.8},{2.9,1},{3.1,3},{2.9,10.2},{3.5,11},{2.2,12.2}},Copper,8,Aim);
            Kit.Art(Kiln).Lathe(Kit.At(Root),12,26.8,2.3,2.9,Frame,10,0,Tau,Kit.Turn(Aim));
            Spin(Kiln,Root,{{2.9,26.8},{2.3,28.1},{0,28.7}},Frame,10,Aim);
        }
        Kit.Kindle(Kiln,Kit.At(V(70,-306,44)),24,0xff7a2c);
        const V Rim[]={V(-8,-490,202),V(-8,-364,202),V(148,-364,202),V(148,-490,202)};
        const V Neck[]={V(34,-490,JoistZ),V(34,-428,JoistZ),V(106,-428,JoistZ),V(106,-490,JoistZ)};
        const V Ways[]={V(-1,0,.4),V(0,1,.4),V(1,0,.4)};
        for(int K=0;K<3;++K)Flat(Kiln,Rim[K],Rim[K+1],Neck[K+1],Neck[K],K==1?Copper:Shade(Copper,.8),Ways[K]);
        Dress(Kiln,V(-11,-490,194),V(151,-361,204),Bright);

        // Stone foot, timber corners, copper straps and the house mark above the terrace.
        Dress(Flue,V(28,-648,-10),V(164,-516,92),Stone);
        Dress(Flue,V(24,-652,84),V(168,-514,96),Slate);
        for(const double SX:{-1.,1.})for(const double SY:{-1.,1.})
        {
            Dress(Flue,V(96+58*SX-7.,-581+57*SY-7.,96),V(96+58*SX+7.,-581+57*SY+7.,424),Frame);
            Dress(Stack,V(96+50*SX-6.5,-581+49*SY-6.5,424),V(96+50*SX+6.5,-581+49*SY+6.5,850),Frame);
        }
        Dress(Flue,V(29,-647,232),V(163,-515,242),Copper);
        Dress(Flue,V(26,-650,410),V(166,-512,426),Frame);
        for(const double Z:{524.,694.})Dress(Stack,V(38.5,-637.5,Z),V(153.5,-524.5,Z+9.),Copper);
        Dress(Stack,V(34,-642,838),V(158,-520,852),Frame);
        Badge(Stack,FFace(V(148.4,-581,0),Fore),0,612,31,Cream);
        Dress(Stack,V(62,-615,846),V(130,-547,860),Ember);
        const V Crown(96,-581,0);
        if(Cut==2)
        {
            const V Cowl[]={Kit.At(Crown+Up(848)),Kit.At(Crown+Up(896)),Kit.At(Crown+V(10,0,930)),
                            Kit.At(Crown+V(38,0,950)),Kit.At(Crown+V(70,0,948))};
            Limb(Kit.Art(Stack),Eased(Cowl,2),44,38,36,16,Copper);
            const FQuat Ahead=FQuat::FindBetweenNormals(V::UpVector,Fore);
            Kit.Art(Stack).Hoop(Kit.At(Crown+V(70,0,948)),36,4.5,Bright,18,6,Kit.Turn(Ahead));
            Spin(Stack,Crown+V(62,0,948),{{35,0},{0,0}},Soot,16,Ahead);
            return;
        }
        for(const double SX:{-1.,1.})for(const double SY:{-1.,1.})
            Dress(Stack,Crown+V(34*SX-6.,34*SY-6.,850),Crown+V(34*SX+6.,34*SY+6.,894),Frame);
        Hat(Stack,Crown+Up(890),Cut==1?82:78,Cut==1?34:58,Glaze);
        if(Cut==1)
        {
            Dress(Stack,Crown+V(-24,-24,908),Crown+V(24,24,936),PaperLit);
            Hat(Stack,Crown+Up(934),54,46,Glaze);
        }
        Ball(Stack,Crown+Up(Cut==1?982:950),V(9,9,12),Bright);
    }

    // ---- Harvest and furniture ---------------------------------------------------------------------------

    // Trays of leaf on the terrace, close enough to stop a shot. The top tier leans to the sun
    // and the road, so its colours can be told apart from a glider.
    void Rack(double X0,double X1,double Y0,double Y1,double Tall,int Tiers,int Stage,std::initializer_list<int> Below)
    {
        const int Id=Kit.Panel(Part::Prop,110);
        Bear(Id,Below);
        const double Mid=(X0+X1)*.5,Half=(X1-X0)*.5;
        Kit.Block(Id,V(Mid,(Y0+Y1)*.5,DeckZ+Tall*.5),V(Half,(Y1-Y0)*.5,Tall*.5));
        if(!Ornate)return;
        const int Count=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/74.));
        const double Pitch=(Y1-Y0)/Count;
        for(int K=0;K<=Count;++K)
        {
            const double Y=FMath::Clamp(Y0+K*Pitch,Y0+4.,Y1-4.);
            Dress(Id,V(X0,Y-4.,DeckZ),V(X0+8.,Y+4.,DeckZ+Tall+4.),Frame);
            Dress(Id,V(X1-8.,Y-4.,DeckZ),V(X1,Y+4.,DeckZ+Tall-12.),Frame);
        }
        for(int T=0;T<Tiers;++T)
        {
            const bool Upper=T==Tiers-1;
            const FQuat Lean(V::RightVector,Upper?.2:0.);
            const double Z=DeckZ+FMath::Lerp(24.,Tall-9.,double(T)/(Tiers-1));
            for(const double S:{-1.,1.})
                Kit.Box(Id,V(Mid,(Y0+Y1)*.5,Z)+Lean.RotateVector(V(S*(Half-2.5),0,-5)),V(2.8,(Y1-Y0)*.5,3.4),Frame,Lean);
            for(int K=0;K<Count;++K)
            {
                const V Spot(Mid,Y0+(K+.5)*Pitch,Z);
                const Paint& Leaf=Leaves[(Stage+K+T)%4];
                Kit.Box(Id,Spot,V(Half-1.,Pitch*.5-5.,3),Reed,Lean);
                Kit.Box(Id,Spot+Lean.GetAxisZ()*3.,V(Half-5.,Pitch*.5-9.,1.6),Leaf,Lean);
                // Rake marks.
                for(int J=-1;Upper && J<2;++J)
                    Kit.Box(Id,Spot+Lean.RotateVector(V(0,J*.23*Pitch,4.8)),V(Half-8.,.07*Pitch,1.3),Shade(Leaf,1.3),Lean);
            }
        }
    }
    // A closed counter between two corners. Below is the slab it stands on, if any.
    int Counter(V Lo,V Hi,int Below=INDEX_NONE)
    {
        const int Id=Kit.Panel(Part::Prop,110);
        if(Below!=INDEX_NONE)Kit.RestOn(Id,Below);
        Kit.Block(Id,(Lo+Hi)*.5,(Hi-Lo)*.5);
        if(!Ornate)return Id;
        Dress(Id,Lo+V(4,4,0),Hi-V(4,4,5),Board);
        Dress(Id,V(Lo.X,Lo.Y,Hi.Z-7.),Hi,Frame);
        Dress(Id,Lo+V(1.5,1.5,0),V(Hi.X-1.5,Hi.Y-1.5,FMath::Max(Lo.Z,0.)+8.),Frame);
        for(const double X:{Lo.X+6.,Hi.X-6.})for(const double Y:{Lo.Y+6.,Hi.Y-6.})
            Dress(Id,V(X-4.5,Y-4.5,Lo.Z),V(X+4.5,Y+4.5,Hi.Z-3.),Frame);
        return Id;
    }
    // A bound tea chest, marked on the side that Yaw turns it to.
    void Crate(int Id,V Foot,V Half,double Yaw,const Paint& Hue)
    {
        const FQuat Swing(V::UpVector,Yaw);
        const V Mid=Foot+Up(Half.Z),Away=Swing.GetAxisX();
        Kit.Block(Id,Mid,Half,Swing);
        if(!Ornate)return;
        Kit.Box(Id,Mid,Half-V(2,2,2),Hue,Swing);
        for(const double S:{-1.,1.})for(const double E:{-1.,1.})
        {
            Kit.Box(Id,Mid+Swing.RotateVector(V(S*(Half.X-3.),E*(Half.Y-3.),0)),V(3.2,3.2,Half.Z-.4),Frame,Swing);
            Kit.Box(Id,Mid+Swing.RotateVector(V(S*(Half.X-3.),0,E*(Half.Z-3.))),V(3.4,Half.Y,3.),Frame,Swing);
            Kit.Box(Id,Mid+Swing.RotateVector(V(0,S*(Half.Y-3.),E*(Half.Z-3.))),V(Half.X,3.4,3.),Frame,Swing);
        }
        const FFace F(Mid+Away*(Half.X-1.9),Away);
        const double R=.62*FMath::Min(Half.Y,Half.Z);
        Disc(Id,F,0,0,R,.6,Cream,16);
        Sprig(Kit.Art(Id),Kit.At(F.At(0,-.05*R,.9)),Sense(F.Along)*(.84*R),Up(.84*R),Leaves[0],Leaves[1]);
    }
    // Clipped tea, in a row of soft lumps with young growth on top.
    void Hedge(int Id,V From,V To,int Lumps,V Size)
    {
        if(!Ornate)return;
        for(int K=0;K<Lumps;++K)
        {
            const V Heart=FMath::Lerp(From,To,(K+.5)/Lumps)+Up(5.*Stray(K+3));
            Ball(Id,Heart,Size,Shade(Leaves[1],.86+.2*Stray(K)),10);
            Ball(Id,Heart+Up(.3*Size.Z),Size*V(.84,.84,.8),Shade(Leaves[0],.92+.16*Stray(K+9)),10);
        }
    }

    void Furnish()
    {
        const V Fore(1,0,0),Aside(0,1,0);
        // The roasting hall: a sorting table in front of the kiln, and chests packed for the road.
        const int Table=Counter(V(-30,-235,-8),V(130,-150,80));
        Tray(Table,V(6,-192,80),35,0);
        Tray(Table,V(92,-194,80),35,2);
        Jar(Table,V(49,-168,80),8,21,Cloth,18);
        Jar(Table,V(50,-216,80),7,17,Porcelain,18);
        const int Chests=Kit.Panel(Part::Prop,120);
        Crate(Chests,V(-255,-450,-6),V(37,42,39),Quarter,Board);
        Crate(Chests,V(-250,-452,72),V(27,31,24),Quarter+.17,Cloth);

        // The leaf store: shelves of jars, a stack of rolled baskets and some still to be sorted.
        const int Shelf=Kit.Panel(Part::Prop,130);
        Kit.Block(Shelf,V(50,227.5,104),V(150,30.5,112));
        const int Rolls=Kit.Panel(Part::Prop,110);
        Kit.Block(Rolls,V(-275,457.5,28),V(155,32.5,34));
        Kit.Block(Rolls,V(-275,457.5,87),V(124,32.5,26));
        const int Picked=Kit.Panel(Part::Prop,85);
        Kit.Block(Picked,V(173,434,27),V(33,51,33));

        // The tasting room: a low table with cushions, drawers under the window and a few baskets.
        const int Low=Counter(V(-575,-30,DeckZ),V(-487,130,DeckZ+44.),SlabLoft[1]);
        const int Drawers=Counter(V(-255,60,DeckZ),V(-190,205,DeckZ+92.),SlabLoft[1]);
        Kit.RestOn(Drawers,SlabStore);
        const int Samples=Kit.Panel(Part::Prop,85);
        Kit.RestOn(Samples,SlabLoft[0]);
        Kit.Block(Samples,V(-548,-430,DeckZ+30.),V(40,50,30));

        // The terrace: racks, baskets on their way in, more rolls and a trough of clipped tea.
        Rack(59,131,-175,55,148,3,0,{SlabYard[1],SlabYard[0]});
        Rack(59,131,85,300,116,3,1,{SlabYard[1],SlabYard[2]});
        Rack(249,321,-75,175,98,2,2,{SlabFore[1],SlabFore[2]});
        const int Harvest=Kit.Panel(Part::Prop,85);
        Kit.RestOn(Harvest,SlabFore[0]);
        Kit.Block(Harvest,V(379,-211,DeckZ+29.),V(49,39,29));
        const int Stock=Kit.Panel(Part::Prop,110);
        Kit.RestOn(Stock,SlabStore);
        Kit.Block(Stock,V(-535,370,DeckZ+28.),V(53,58,28));
        Kit.Block(Stock,V(-535,370,DeckZ+81.),V(53,29,25));
        const int Trough=Kit.Panel(Part::Prop,110);
        Kit.RestOn(Trough,SlabYard[0]);
        Kit.Block(Trough,V(0,-480,DeckZ+43.),V(120,25,43));
        if(!Ornate)return;

        Dress(Shelf,V(-100,197,-6),V(200,203,214),Board);
        for(const double X:{-96.,2.,98.,196.})Dress(Shelf,V(X-4.,198,-6),V(X+4.,258,216),Frame);
        for(const double Z:{8.,64.,116.,168.,213.})Dress(Shelf,V(-99,199,Z-3.),V(199,256,Z+3.),Frame);
        const Paint* Glazes[]={&Cloth,&Cream,&Trim,&Porcelain};
        for(int K=0;K<18;++K)
        {
            const int Row=K/6;
            Jar(Shelf,V(-74+49.*(K%6)+(K%2?3.:-3.),230,67.+52.*Row),12.+3.*Stray(K),33.+6.*Stray(K+7),*Glazes[(K+Row)%4]);
        }
        for(int K=0;K<3;++K)Roll(Shelf,V(-47+97.*K,229,33),Aside,21,26,2);

        for(int K=0;K<5;++K)Roll(Rolls,V(-399+62.*K,457.5,30),Aside,30.5,31,1);
        for(int K=0;K<4;++K)Roll(Rolls,V(-368+62.*K,457.5,83),Aside,30.5,31,1);
        Basket(Picked,V(170,410,0),27,60,0);
        Basket(Picked,V(180,460,0),23,48,2);

        // A pot, four cups and three cushions.
        const V Set(-531,50,DeckZ+44.);
        Beaten(Kit.Art(Low),Kit.At(Set),Swept({{9,0},{18,5},{21,14},{15,24},{7,28},{0,30}}),16,0,Copper,Shade(Copper,.84),Kit.Turn());
        Ball(Low,Set+Up(31),V(4,4,5),Trim,10);
        const V Spout[]={Kit.At(Set+V(17,0,10)),Kit.At(Set+V(27,0,15)),Kit.At(Set+V(34,0,26))};
        Limb(Kit.Art(Low),Eased(Spout,3),5,4,2.6,8,Copper);
        Tray(Low,Set+V(2,-54,0),19,3);
        for(int K=0;K<4;++K)
        {
            const V Cup=Set+V(K%2?26.:-22.,K<2?-28.:32.,0);
            // The wall turns over at the lip and goes down inside to the tea.
            Spin(Low,Cup,{{3.2,0},{5.4,3.2},{6.8,9},{6.3,9.3},{5.7,7.2}},Porcelain,12);
            Spin(Low,Cup,{{5.8,7.6},{0,7.6}},Leaves[2],12);
        }
        for(int K=0;K<3;++K)
            Spin(Low,V(-458,-4+54.*K,DeckZ),{{20,0},{24.6,2.2},{25,6},{20,10.2},{0,11.4}},K==1?Trim:Cloth,16);

        // Six drawers on the carcass, which stands 4 back from the edge of its top.
        const FFace Fronts(V(-251.2,132.5,DeckZ),-Fore);
        for(int K=0;K<6;++K)
        {
            const double U=(K%3-1)*42.,Z=K<3?28.:63.;
            Plank(Drawers,Fronts,U,Z,18.5,14.5,3.4,K%2?Reed:Clay);
            Spin(Drawers,Fronts.At(U,Z,3.2),{{3.4,0},{3.4,2.6},{0,3.4}},Bright,8,Fronts.Lie);
        }
        Jar(Drawers,V(-222,86,DeckZ+92.),13,34,Cloth,18);
        Jar(Drawers,V(-222,120,DeckZ+92.),10,25,Porcelain,18);
        Tray(Drawers,V(-222,170,DeckZ+92.),25,1);
        Basket(Samples,V(-560,-453,DeckZ),26,56,3);
        Basket(Samples,V(-533,-405,DeckZ),23,48,1);

        Basket(Harvest,V(356,-222,DeckZ),26,58,0);
        Basket(Harvest,V(403,-225,DeckZ),22,48,1);
        Basket(Harvest,V(384,-190,DeckZ),18,40,2);
        for(const double S:{-1.,1.})Roll(Stock,V(-535,370+29.5*S,DeckZ+29.),Fore,29,52);
        Roll(Stock,V(-535,370,DeckZ+79.),Fore,29,52);
        Dress(Trough,V(-120,-505,DeckZ),V(120,-455,DeckZ+42.),Cloth);
        Dress(Trough,V(-122,-506,DeckZ+36.),V(122,-453,DeckZ+44.),Frame);
        for(const double X:{-117.,0.,117.})Dress(Trough,V(X-5.,-506.5,DeckZ),V(X+5.,-452.5,DeckZ+43.),Frame);
        Hedge(Trough,V(-116,-480,DeckZ+56.),V(116,-480,DeckZ+56.),5,V(29,24,24));
    }

    // ---- Beside the road ------------------------------------------------------------------------------------

    void Street()
    {
        const V Fore(1,0,0),Aside(0,1,0);
        const int Cart=Kit.Panel(Part::Prop,120);
        Kit.Block(Cart,V(720,360,50),V(80,46,18));
        Kit.Block(Cart,V(720,360,92),V(70,40,24));
        Kit.Block(Cart,V(702,360,16),V(26,57,22));    // its wheels, on the earth
        const int Sign=Kit.Panel(Part::Timber,150);
        Kit.Block(Sign,V(860,240,153),V(12,12,177));
        const int Bank=Kit.Panel(Part::Masonry,160);
        Kit.Block(Bank,V(550,330,17),V(29,140,25));
        Kit.Block(Bank,V(550,330,66),V(24,134,26));
        const int Urns=Kit.Panel(Part::Masonry,120);
        Kit.Block(Urns,V(222,-590,38),V(29,29,46));
        Kit.Block(Urns,V(292,-600,32),V(25,25,40));
        if(!Ornate)return;

        // A handcart, loaded with baskets for the next town.
        Dress(Cart,V(640,316,40),V(800,404,49),Frame);
        for(const double S:{-1.,1.})
        {
            Dress(Cart,V(640,360+43*S-3.,46),V(800,360+43*S+3.,68),Board);
            Dress(Cart,V(720+79*S-3.,318,46),V(720+79*S+3.,402,62),Board);
            Beam(Cart,V(792,360+34*S,46),V(876,360+34*S,62),3.6,3.6,Frame);
            Beam(Cart,V(790,360+34*S,44),V(796,360+34*S,-4),3.2,3.2,Frame);
            const V Hub(702,360+54*S,38);
            const FQuat Axle=FQuat::FindBetweenNormals(V::UpVector,Aside);
            Kit.Art(Cart).Hoop(Kit.At(Hub),35,4.5,Frame,20,5,Kit.Turn(Axle));
            Kit.Art(Cart).Hoop(Kit.At(Hub),39,1.6,Copper,20,4,Kit.Turn(Axle));
            Spin(Cart,Hub,{{0,-6},{8,-6},{8,6},{0,6}},Copper,10,Axle);
            for(int K=0;K<4;++K)
            {
                const double A=K*UE_DOUBLE_PI/4.;
                const V Spoke(33.*cos(A),0,33.*sin(A));
                Kit.Rod(Cart,Hub-Spoke,Hub+Spoke,2.1,Trim,5);
            }
            Roll(Cart,V(686,360+23.5*S,72),Fore,23,38);
        }
        Kit.Rod(Cart,V(702,302,38),V(702,418,38),4,Frame,6);
        Kit.Rod(Cart,V(874,322,61.6),V(874,398,61.6),2.8,Frame,6);
        Roll(Cart,V(686,360,112),Fore,23,38);
        Basket(Cart,V(759,338,49),24,52,0);
        Basket(Cart,V(762,384,49),20,44,2);

        // A copper pot over the path tells travellers what is for sale.
        Dress(Sign,V(848,228,-24),V(872,252,330),Frame);
        Dress(Sign,V(840,220,-10),V(880,260,28),Stone);
        for(const double Z:{34.,218.,292.})Dress(Sign,V(845.5,225.5,Z),V(874.5,254.5,Z+7.),Copper);
        Hat(Sign,V(860,240,328),34,32,Glaze);
        Beam(Sign,V(860,246,316),V(860,112,316),5.5,6.5,Frame);
        Beam(Sign,V(860,230,258),V(860,196,310),4,5,Frame);
        const V Heart(860,164,256);
        const double R=27.;
        const FQuat Ahead=FQuat::FindBetweenNormals(V::UpVector,Fore);
        for(const double S:{-1.,1.})Kit.Rod(Sign,Heart+V(0,.45*R*S,.86*R),V(860,164+.45*R*S,312),1.5,Soot,4);
        // A flat pot with a round edge. Its two faces are flush with the marks on them.
        Spin(Sign,Heart-Fore*5.,{{0,0},{.8*R,0},{.93*R,1.4},{R,5},{.93*R,8.6},{.8*R,10},{0,10}},Copper,22,Ahead);
        Ball(Sign,Heart+Up(.97*R),V(5,.52*R,.2*R),Bright,10);
        Ball(Sign,Heart+Up(1.26*R),V(4.5,5,6),Trim,8);
        const V Snout[]={Kit.At(Heart+V(0,-.8*R,-.15*R)),Kit.At(Heart+V(0,-1.25*R,.05*R)),Kit.At(Heart+V(0,-1.6*R,.7*R))};
        Limb(Kit.Art(Sign),Eased(Snout,3),8,5.5,3.6,9,Copper,true);
        const V Ear[]={Kit.At(Heart+V(0,.8*R,.5*R)),Kit.At(Heart+V(0,1.35*R,.62*R)),Kit.At(Heart+V(0,1.55*R,.1*R)),
                       Kit.At(Heart+V(0,1.3*R,-.42*R)),Kit.At(Heart+V(0,.82*R,-.46*R))};
        Limb(Kit.Art(Sign),Eased(Ear,3),3,3,3,7,Bright);
        for(const double S:{-1.,1.})
        {
            const FFace F(Heart+Fore*(5.*S),Fore*S);
            Disc(Sign,F,0,0,.72*R,.5,Cream,18);
            Sprig(Kit.Art(Sign),Kit.At(F.At(0,-1,.8)),Sense(F.Along)*(.6*R),Up(.6*R),Leaves[0],Leaves[1]);
        }
        Lamp(Sign,V(860,117,312),6,14);
        // A tall banner on the other side of the post, laced to it and to a rod at each end.
        FMesh& Silk=Kit.Ribbon(Sign);
        constexpr int Rows=6;
        for(const double Z:{136.,302.})Kit.Rod(Sign,V(860,248,Z),V(860,300,Z),2,Frame,5);
        TArray<V,TInlineAllocator<24>> Cloths;
        for(int I=0;I<=Rows;++I)for(int J=0;J<3;++J)
            Cloths.Add(Kit.At(V(860+(J==1?3.:0.)*sin(I*1.3),256+21.*J,136.+166.*I/Rows)));
        const int First=Silk.P.Num();
        Sheet(Silk,Cloths,3,MakeArrayView(&Cloth,1),Sense(Fore));
        for(const double S:{-1.,1.})
            Sprig(Silk,Kit.At(V(860+3.4*S,277,226)),Sense(Aside*(16.*S)),Up(24),Cream,Trim);
        // The mark moves with the cloth that it is printed on.
        for(int K=First;K<Silk.P.Num();++K)
        {
            const V Spot=Kit.Heading.UnrotateVector(Silk.P[K]-Kit.Origin);
            Silk.UV[K].X=.006*FMath::Max(0.,Spot.Y-256.)*sin(UE_DOUBLE_PI*(Spot.Z-136.)/166.);
        }

        // Clipped tea in a stone bank marks the front of the porch.
        Dress(Bank,V(521,190,-10),V(579,470,36),Stone);
        Dress(Bank,V(518,187,32),V(582,473,42),Slate);
        Hedge(Bank,V(550,196,58),V(550,464,58),6,V(27,28,28));
        for(int K=0;K<2;++K)
        {
            // An urn thrown in one piece, up to the neck, over a thick round lip and down inside
            // as far as the leaf. The copper band lies close round its shoulder.
            const V Foot=K?V(292,-600,0):V(222,-590,0);
            const double Fat=K?28.:33.,Tall=K?72.:84.;
            Turned(Kit.Art(Urns),Kit.At(Foot),{{.62*Fat,-4},{.9*Fat,.17*Tall},{Fat,.37*Tall},{.93*Fat,.63*Tall},{.6*Fat,.895*Tall},{.735*Fat,.968*Tall},
                {.735*Fat,.995*Tall},{.69*Fat,1.008*Tall},{.585*Fat,.92*Tall}},K?Cloth:Glaze,20,Kit.Turn(),-2.);
            Spin(Urns,Foot,{{.992*Fat+.7,.4*Tall},{.965*Fat+.7,.5*Tall}},Copper,20);
            Heap(Kit.Art(Urns),Kit.At(Foot+Up(.935*Tall)),.64*Fat,.05*Tall,15,K?Leaves[3]:Leaves[0],Kit.Turn());
        }
    }

    // Lanterns on a cord between two things that stand. It falls when either of them does.
    void Garland(int First,int Second,V From,V To,double Sag,int Count)
    {
        const int Id=Kit.Tether(First,Second);
        if(!Ornate)return;
        auto Hang=[&](double T){return FMath::Lerp(From,To,T)-Up(4.*Sag*T*(1.-T));};
        const int Links=2*(Count+1);
        FLine Cord;
        for(int K=0;K<=Links;++K)Cord.Add(Kit.At(Hang(double(K)/Links)));
        Limb(Kit.Art(Id),Cord,1.6,1.6,1.6,4,Soot);
        for(int K=0;K<Links;++K)
        {
            if(K%2)continue;
            // Slips of cloth dry between the lanterns.
            const V Pin=Hang((K+1.)/Links),Wide=(To-From).GetSafeNormal2D()*7.;
            FMesh& Silk=Kit.Ribbon(Id);
            const int Slip=Silk.P.Num();
            Silk.Quad(Kit.At(Pin-Wide-Up(25)),Kit.At(Pin+Wide-Up(25)),Kit.At(Pin+Wide),Kit.At(Pin-Wide),K%4?Trim:Cloth);
            Silk.UV[Slip].X=Silk.UV[Slip+1].X=.3;
            Silk.UV[Slip+2].X=Silk.UV[Slip+3].X=0.;
        }
        for(int K=1;K<=Count;++K)Lamp(Id,Hang(double(K)/(Count+1)),3,K%2?14.:11.5);
    }
    void Garlands()
    {
        constexpr double Tie=688.;
        const V Fore(454,-268,Tie),Corner(434,494,Tie),Flank(-132,500,Tie);
        Garland(Mast[0],Mast[2],Fore,Corner,34,7);
        Garland(Mast[2],Mast[3],Corner,Flank,28,5);
        Garland(Mast[0],RoofSlope[0],Fore,Roof.Bare(0,-.35,.01)-Up(8),20,4);
        Garland(Mast[2],RoofSlope[1],Corner,Roof.Bare(0,.55,.01)-Up(8),18,6);
    }

    // ---- Loot, and the ways to it -------------------------------------------------------------------------------

    // A chest needs a clear 110 by 120 and is opened from 140 in front of it. Every walk leaves
    // 58 on both sides of its line, which is a fighter's radius and 20 to spare.
    void Routes()
    {
        // The roasting hall, straight in from the road.
        Kit.Chest(V(-510,60,0),0.);
        Kit.Walk({V(1620,0,0),V(245,0,0),V(-370,60,0)});
        // The leaf store, by its side door.
        Kit.Chest(V(-510,342,0),0.);
        Kit.Walk({V(60,1250,0),V(60,505,0),V(60,342,0),V(-370,342,0)});
        // The tasting room, up the front flight and across the terrace.
        Kit.Chest(V(-400,-420,DeckZ),Quarter,SlabLoft[0]);
        Kit.Walk({V(1620,0,0),V(1130,-380,0),V(1000,-380,0),V(460,-380,DeckZ),V(20,-380,DeckZ),V(-45,-140,DeckZ),
                  V(-175,-140,DeckZ),V(-400,-140,DeckZ),V(-400,-280,DeckZ)});
        // The terrace itself, up the flank and round behind the racks.
        Kit.Chest(V(355,370,DeckZ),UE_DOUBLE_PI,SlabFore[2]);
        Kit.Walk({V(-1300,630,0),V(-900,630,0),V(-360,630,DeckZ),V(-250,630,DeckZ),V(-250,405,DeckZ),V(215,370,DeckZ)});
    }

    // Anything that is rested on has to be built first.
    void Raise()
    {
        Ground();
        Deck();
        Flights();
        Rim();
        Tasting();
        GreatRoof();
        Emblem();
        Skirts();
        Fire();
        Furnish();
        Street();
        Garlands();
        Routes();
    }
};
}

void Kettle(FNightLandscape& Site,FVector Origin,double Yaw,int Edition)
{
    KettleArt::FRoaster(Site,Origin,Yaw,Edition).Raise();
}
}
