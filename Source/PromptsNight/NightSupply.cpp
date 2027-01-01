#include "NightSupply.h"
#include "NightOrchard.h"
#include "NightFruitArt.h"
#include "NightRules.h"
#include "NightFX.h"
#include "NightIsland.h"
#include "Wardrobe.h"
#include "ReefGeometry.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

using namespace Reef;

// Loot lies on snow, salt, sand and grass, in full sun and in deep shade. Ink
// carries its outline on pale ground and the glow carries it in the dark.
namespace SupplyArt
{
// From here a ring is some eight pixels wide in the sniper's scope and under two
// on foot.
constexpr float DrawRange=40000.f;

struct FCoat
{
    // Lacquer is the same ink with a polish on it, for edges that catch light.
    FPaint Ink,Cream,Glow,Shade,Lacquer;
    explicit FCoat(uint32 Hue):Ink(0x242244,.5,.1),Cream(0xfce6b9,.29,.62),
        Glow(Hue,.26,.18,.95),Shade(Hue,.26,.18,.5),Lacquer(0x242244,.34,.16){}
    // One hue, lit anywhere from Shade at 0 to Glow at 1.
    FPaint Glass(double Light) const
    {
        return FPaint(FMath::Lerp(Shade.Color,Glow.Color,float(FMath::Clamp(Light,0.,1.))),Glow.Rough,Glow.Metal);
    }
};

static FReefMesh Plinth(uint32 Hue)
{
    const FPaint Ink(0x242244,.5,.1);
    FReefMesh M;
    // The skirt reaches below the surface, so rough ground leaves no gap.
    M.Lathe(V::ZeroVector,-8,1.4,40.4,38.6,Ink,30);
    M.Lathe(V::ZeroVector,1.4,1.4,38.6,0,Ink,30);
    // A round tube shows its near and far sides from eye level. The strip that
    // lies on the plinth is left out.
    constexpr int Steps=30,Cross=6;
    const FPaint Neon(Hue,.32,.12,1.7);
    const int Tube=M.P.Num();
    for(int J=0;J<Steps;++J)
    for(int I=0;I<Cross;++I)
    {
        const double A=J*UE_DOUBLE_TWO_PI/Steps,B=I*UE_DOUBLE_TWO_PI/Cross;
        const V D(cos(A),sin(A),0),Out=D*cos(B)+V(0,0,sin(B));
        M.Vertex(D*30.5+Out*2.7+V(0,0,4.1),Out,Neon);
        if(I==4)continue;
        const int Here=Tube+J*Cross,Next=Tube+(J+1)%Steps*Cross,Over=(I+1)%Cross;
        M.Tri(Here+I,Next+Over,Next+I);
        M.Tri(Here+I,Here+Over,Next+Over);
    }
    for(int J=0;J<3;++J)
    {
        const double A=J*2.*PI/3.;
        M.Lathe(V::ZeroVector,1.8,1.8,37.4,35,FPaint(Hue,.21,.15,2.2),8,A,A+1.7);
    }
    return M;
}

// Enamel shows one side only. The normals say which one that is, so a triangle
// can never face away from its own light.
static void Sew(FReefMesh& M,int A,int B,int D)
{
    const V Area=(M.P[D]-M.P[A])^(M.P[B]-M.P[A]);
    // Points and hard creases collapse an edge. Leave out the sliver.
    if(Area.SizeSquared()<1e-6)return;
    if((Area|(M.N[A]+M.N[B]+M.N[D]))<0.)Swap(B,D);
    M.Tri(A,B,D);
}
static void Weave(FReefMesh& M,int A,int B,int D,int E)
{
    Sew(M,A,B,D);
    Sew(M,A,D,E);
}
// A flat polygon over a ring of vertices that is already there.
static void Close(FReefMesh& M,int First,int Step,int Count)
{
    for(int K=2;K<Count;++K)Sew(M,First,First+(K-1)*Step,First+K*Step);
}

// A box with every edge broken. A corner owns one vertex on each face it meets,
// as in a plain box, and that face lights it. The narrow strip between two of
// them then passes for a round edge.
static void Slab(FReefMesh& M,V At,V Half,double Edge,const FPaint& Dye)
{
    const int K=M.P.Num();
    for(int Corner=0;Corner<8;++Corner)
    for(int Axis=0;Axis<3;++Axis)
    {
        const V Sign((Corner&1)?1.:-1.,(Corner&2)?1.:-1.,(Corner&4)?1.:-1.);
        V Point=Sign*(Half-V(Edge)),Normal(0.);
        Point[Axis]=Sign[Axis]*Half[Axis];
        Normal[Axis]=Sign[Axis];
        M.Vertex(At+Point,Normal,Dye);
    }
    auto Id=[&](int Corner,int Axis){return K+3*Corner+Axis;};
    for(int Axis=0;Axis<3;++Axis)
    {
        const int Near=(Axis+1)%3,Far=(Axis+2)%3;
        const int Own=1<<Axis,U=1<<Near,W=1<<Far;
        for(int Side:{0,Own})Weave(M,Id(Side,Axis),Id(Side|U,Axis),Id(Side|U|W,Axis),Id(Side|W,Axis));
        for(int Side:{0,U,W,U|W})Weave(M,Id(Side,Near),Id(Side|Own,Near),Id(Side|Own,Far),Id(Side,Far));
    }
    for(int Corner=0;Corner<8;++Corner)Sew(M,Id(Corner,0),Id(Corner,1),Id(Corner,2));
}

// Three crossed arms cast as one. Their outer edges are broken like those of a
// slab, and a cove fills the corner where two of them meet, so a highlight runs
// on from arm to arm. Low and High are where the arms end.
static void Plus(FReefMesh& M,double Half,V Low,V High,double Edge,double Cove,const FPaint& Dye)
{
    const int K=M.P.Num();
    for(int Corner=0;Corner<8;++Corner)
    for(int Axis=0;Axis<3;++Axis)
    for(int J=0;J<5;++J)
    {
        // Each arm brings five points to a corner. Two lie along one of its
        // sides, two along the next, and the last is on its end.
        const V Sign((Corner&1)?1.:-1.,(Corner&2)?1.:-1.,(Corner&4)?1.:-1.);
        const double End=Sign[Axis]>0.?High[Axis]:-Low[Axis];
        const int Face=(Axis+1+J/2)%3;
        V Point(Half-Edge),Normal(0.);
        Point[Face]=Half;
        Point[Axis]=J==4?End:(J&1)?End-Edge:Half+Cove;
        Normal[Face]=Sign[Face];
        M.Vertex(Point*Sign,Normal,Dye);
    }
    auto Id=[&](int Corner,int Axis,int J){return K+15*Corner+5*Axis+J;};
    for(int Corner=0;Corner<8;++Corner)
    {
        // A strip that runs from this corner to the one across from it.
        auto Strip=[&](int Across,int A,int I,int B,int J)
        {
            if(!(Corner&Across))
                Weave(M,Id(Corner,A,I),Id(Corner,B,J),Id(Corner|Across,B,J),Id(Corner|Across,A,I));
        };
        for(int Axis=0;Axis<3;++Axis)
        {
            const int Near=(Axis+1)%3,Far=(Axis+2)%3,U=1<<Near,W=1<<Far;
            // Two sides of the arm, each with its edge towards the end.
            Strip(W,Axis,0,Axis,1);
            Strip(W,Axis,1,Axis,4);
            Strip(U,Axis,2,Axis,3);
            Strip(U,Axis,3,Axis,4);
            // The cove up to the next arm, and the long edge between the sides.
            Strip(W,Axis,0,Near,2);
            Weave(M,Id(Corner,Axis,0),Id(Corner,Axis,1),Id(Corner,Axis,3),Id(Corner,Axis,2));
            if(!(Corner&(U|W)))
                Weave(M,Id(Corner,Axis,4),Id(Corner|U,Axis,4),Id(Corner|U|W,Axis,4),Id(Corner|W,Axis,4));
            Sew(M,Id(Corner,Axis,1),Id(Corner,Axis,3),Id(Corner,Axis,4));
            // Three edges and three coves meet in a flat six-sided web. This is
            // one of the three tips around its middle.
            Sew(M,Id(Corner,Axis,0),Id(Corner,Axis,2),Id(Corner,Near,2));
        }
        Sew(M,Id(Corner,0,2),Id(Corner,1,2),Id(Corner,2,2));
    }
}

// Lit glass let into a flat frame. Its rim starts just under the surface with
// the corners cut, and rolls up to a face lit as though it bulged. Along and
// Across reach from the middle to the edges. Light gathers at the lower edge.
static void Pane(FReefMesh& M,const FCoat& Coat,V At,V Out,V Along,V Across)
{
    constexpr double Proud=.7,Sunk=.15,Rim=1.,Cut=.9;
    const double Long=Along.Size(),Wide=Across.Size(),Bulge=.2*FMath::Min(Long,Wide);
    const int K=M.P.Num();
    for(int J=0;J<4;++J)
    {
        const V X=Along*((J==1 || J==2?1.:-1.)/Long),Y=Across*((J>1?1.:-1.)/Wide);
        M.Vertex(At+Out*Proud+X*(Long-Rim)+Y*(Wide-Rim),(Out+X*(Bulge/Long)+Y*(Bulge/Wide)).GetSafeNormal(),
            Coat.Glass(1.-.3*FMath::Max(0.,X.Z+Y.Z)));
        M.Vertex(At-Out*Sunk+X*Long+Y*(Wide-Cut),(Out*.45+X).GetSafeNormal(),Coat.Shade);
        M.Vertex(At-Out*Sunk+X*(Long-Cut)+Y*Wide,(Out*.45+Y).GetSafeNormal(),Coat.Shade);
    }
    Weave(M,K,K+3,K+6,K+9);
    for(int J=0;J<4;++J)
    {
        const int Here=K+3*J,Next=K+3*((J+1)%4),Edge=J%2?1:2;
        Sew(M,Here,Here+1,Here+2);
        Weave(M,Here,Next,Next+Edge,Here+Edge);
    }
}

// One ring of a turned part. Lean tips its light from straight down at -1,
// through level, to straight up at 1, and on in towards the middle at 2.
struct FRing {double Z,Radius,Lean;FPaint Dye;};

// A turned part, from the foot up. A narrow band between a level ring and an
// upright one passes for a round edge. Repeat a ring with another lean or
// paint for a hard crease. If the last one looks straight up it gets a lid.
// One that is Flat keeps its sides, and only the corners between them are round.
static void Turned(FReefMesh& M,V At,int Sides,bool Flat,std::initializer_list<FRing> Rings,const FQuat& Q=FQuat::Identity)
{
    // A flat side owns a point near either end. The corner between two of them
    // stands Back just far enough for the outline to bend alike at all three.
    constexpr double Ease=.1;
    const double Bend=UE_DOUBLE_TWO_PI/Sides,Back=1.-2.*Ease*sin(Bend*.5)*sin(Bend/3.)/cos(Bend/6.);
    const int Count=Flat?Sides*3:Sides;
    auto Spoke=[&](double K)
    {
        const double A=UE_DOUBLE_TWO_PI*K/Sides;
        return V(cos(A),sin(A),0);
    };
    int Below=INDEX_NONE;
    for(const FRing& Ring:Rings)
    {
        const int First=M.P.Num();
        const double Up=1.-FMath::Abs(Ring.Lean-1.),Level=FMath::Sqrt(1.-Up*Up)*(Ring.Lean>1.?-1.:1.);
        for(int K=0;K<Count;++K)
        {
            V Corner=Spoke(K),Out=Corner;
            if(Flat)
            {
                const int Side=K/3,Part=K%3;
                Corner=Part==2?Spoke(Side+1)*Back:FMath::Lerp(Spoke(Side),Spoke(Side+1),Part?1.-Ease:Ease);
                Out=Spoke(Side+(Part+1)/3.);
            }
            M.Vertex(At+Q.RotateVector(Corner*Ring.Radius+V(0,0,Ring.Z)),Q.RotateVector(Out*Level+V(0,0,Up)),Ring.Dye);
        }
        for(int K=0;Below!=INDEX_NONE && K<Count;++K)
        {
            const int Next=(K+1)%Count;
            Weave(M,Below+K,Below+Next,First+Next,First+K);
        }
        Below=First;
    }
    if((Rings.end()-1)->Lean==1.)Close(M,Below,1,Count);
}

// The plus from the vitals panel. Three crossed arms keep that outline from
// every side while it turns, and from a roof or a glider above it.
static void Nectar(FReefMesh& M,const FCoat& Coat)
{
    Plus(M,8.5,V(-22.),V(22,22,18),1.5,2.,Coat.Lacquer);
    // One sheet serves both halves of an arm. Its middle runs on under the
    // coves, so the frame holds the glass on every side.
    auto Glaze=[&](V At,V Half)
    {
        // The panes start out of sight, so 2.8 of the frame shows.
        constexpr double Frame=2.6;
        for(int Axis=0;Axis<3;++Axis)
        for(double Side:{-1.,1.})
        {
            const int Near=(Axis+1)%3,Far=(Axis+2)%3;
            V Out(0.),Along(0.),Across(0.);
            Out[Axis]=Side;
            Along[Near]=Half[Near]-Frame;
            Across[Far]=Half[Far]-Frame;
            Pane(M,Coat,At+Out*Half[Axis],Out,Along,Across);
        }
    };
    Glaze(V::ZeroVector,V(22,8.5,8.5));
    Glaze(V::ZeroVector,V(8.5,22,8.5));
    Glaze(V(0,0,-2),V(8.5,8.5,20));
    // A gold collar with one turn of wire above it holds the stopper down.
    const FPaint &Gold=Coat.Cream,&Cap=Coat.Lacquer;
    Turned(M,V::ZeroVector,14,false,{{17.8,5.45,0.,Gold},{18.75,5.6,0.,Gold},{19.3,5.2,.6,Gold},
        {19.3,5.2,-.6,Gold},{19.85,5.6,0.,Gold},{20.5,5.1,.5,Gold}});
    Turned(M,V::ZeroVector,16,false,{{20.4,5.,-1.,Coat.Ink},{20.8,6.8,0.,Cap},{23.4,6.8,0.,Cap},{24.4,5.8,1.,Cap}});
}

// The shield from the vitals panel, alike on both faces, with ribs running
// down to one hinge like the lid of a chest. Its keel keeps it from thinning
// to a line as it turns.
static void Shell(FReefMesh& M,const FCoat& Coat)
{
    constexpr double Edge=4.6,Bevel=1.3,Seat=5.1;
    constexpr int Levels=9,Around=2*Levels-1;
    // Height, half width and keel, from the crest down to the point. The icon
    // has six corners down a flank. The rows at 18.4 and -4.2 round that off,
    // and the one at 9 rounds the shoulder of the glass.
    static constexpr double Rows[Levels][3]={{21,16,Seat},{18.4,18.9,7.8},{15,20.5,9.5},{9,20.5,10.9},{1,20.5,11.5},
        {-4.2,18.7,11},{-9,15.5,10},{-17,8,7.5},{-23.5,0,Seat}};
    // The rim runs down one flank and back up the other.
    auto Post=[&](int K)
    {
        const int J=(K+Around)%Around;
        return J<Levels?V(0,Rows[J][1],Rows[J][0]):V(0,-Rows[Around-1-J][1],Rows[Around-1-J][0]);
    };
    auto Facing=[&](int K)
    {
        const V Run=Post(K+1)-Post(K);
        return V(0,-Run.Z,Run.Y).GetSafeNormal();
    };
    auto Outward=[&](int K){return (Facing(K-1)+Facing(K)).GetSafeNormal();};
    // The same outline, drawn in by one distance all the way round.
    auto Inside=[&](int K,double By){return Post(K)-Outward(K)*(By/(Outward(K)|Facing(K)));};
    // One ring of the edge. Lean tips its light from straight out at 0 to the
    // front at 1 or the back at -1.
    auto Ring=[&](double By,double X,double Lean,const FPaint& Dye)
    {
        const int First=M.P.Num();
        for(int K=0;K<Around;++K)
            M.Vertex(Inside(K,By)+V(X,0,0),Outward(K)*FMath::Sqrt(1.-Lean*Lean)+V(Lean,0,0),Dye);
        return First;
    };
    auto Join=[&](int A,int B)
    {
        for(int K=0;K<Around;++K)Weave(M,A+K,B+K,B+(K+1)%Around,A+(K+1)%Around);
    };
    const int Back=Ring(0.,Bevel-Edge,-.25,Coat.Lacquer),Front=Ring(0.,Edge-Bevel,.25,Coat.Lacquer);
    Join(Back,Front);
    // The glass starts just under the top of the welt.
    V Bed[Levels];
    for(int J=0;J<Levels;++J)Bed[J]=Inside(J,3.2);
    // A pressed shell with three raised ribs. Each row is a single strip
    // so the lacquer can carry a highlight across the bottom of a flute.
    constexpr int Edges=17;
    static constexpr double Flute[Edges][2]={{-1,0},{-.9,.27},{-.72,.53},{-.61,.607},{-.49,.615},
        {-.36,.51},{-.30,.535},{-.115,1.11},{0,1.2},{.115,1.11},{.30,.535},{.36,.51},
        {.49,.615},{.61,.607},{.72,.53},{.9,.27},{1,0}};
    for(double S:{-1.,1.})
    {
        // The edge steps in and up. First a flat plate with its corner broken,
        // then a gilt welt that the glass rises out of.
        const int Plate=Ring(Bevel,S*Edge,S,Coat.Lacquer),Welt=Ring(2.1,S*(Edge-.1),S*.4,Coat.Cream);
        Join(S<0.?Back:Front,Plate);
        for(int J=0;J+1<Levels;++J)Weave(M,Plate+J,Plate+Around-1-J,Plate+Around-2-J,Plate+J+1);
        Join(Welt,Ring(3.4,S*(Edge+.7),S,Coat.Cream));
        // Half a turn about the upright makes the other face.
        auto Rib=[&](int J,int K)
        {
            const int Row=FMath::Clamp(J,0,Levels-1);
            return V(S*(Seat+(Rows[Row][2]-Seat)*Flute[K][1]),S*Bed[Row].Y*Flute[K][0],Bed[Row].Z);
        };
        const int Base=M.P.Num();
        for(int J=0;J<Levels-1;++J)
        for(int K=0;K<Edges;++K)
        {
            const V Down=Rib(J+1,K)-Rib(J-1,K);
            const V Wide=Rib(J,FMath::Min(K+1,Edges-1))-Rib(J,FMath::Max(K-1,0));
            const V Normal=(Down^Wide).GetSafeNormal();
            const double Finish=FMath::SmoothStep(-19.,-8.,Rows[J][0]);
            const double Shine=.52+Finish*(.33*S*Normal.Y+.17*(Flute[K][1]-.6));
            M.Vertex(Rib(J,K),Normal,Coat.Glass(Shine));
        }
        // The ribs merge behind the brass pin. One corner at the tip
        // prevents the highlight from splitting into separate wedges.
        const int Tip=M.P.Num();
        M.Vertex(Rib(Levels-1,0),V(S*.85,0.,-.53).GetSafeNormal(),Coat.Glass(.52));
        for(int J=0;J+1<Levels;++J)
        for(int K=0;K+1<Edges;++K)
        {
            const int A=Base+Edges*J+K;
            if(J==Levels-2)Sew(M,A,A+1,Tip);
            else Weave(M,A,A+1,A+Edges+1,A+Edges);
        }
        // The pin of the hinge, square to the ribs that meet under it.
        const FPaint& Gold=Coat.Cream;
        Turned(M,V(S*7.1,0,-16.2),10,false,{{-1.9,2.3,0.,Gold},{.35,2.3,0.,Gold},{.95,1.6,1.,Gold}},
            FQuat::FindBetweenNormals(V::UpVector,V(S*.85,0,-.53).GetSafeNormal()));
    }
    Slab(M,V(0,0,21.6),V(5.4,12,1.4),.9,Coat.Cream);
}

// Three tall cells standing apart in a tray. Turning, they part and close but
// never merge into one block. The tray is lit for a view from above, where the
// caps hide the cells.
static void Cells(FReefMesh& M,const FCoat& Coat)
{
    const FPaint &Ink=Coat.Ink,&Case=Coat.Lacquer,&Gold=Coat.Cream;
    // The wall flares up from its foot, rolls over a lip and drops to a sunk
    // floor. The lip hides some of that floor, so it is lit a little brighter.
    const FPaint Floor=Coat.Glass(.25);
    const int Foot=M.P.Num();
    Turned(M,V::ZeroVector,6,true,{{-20.5,20.9,-.6,Ink},{-15.,22.,0.,Case},{-13.5,20.9,1.,Case},{-14.9,19.6,1.5,Case},
        {-14.9,19.6,1.,Floor}});
    Close(M,Foot,1,18);
    Turned(M,V::ZeroVector,12,false,{{-15.,7.6,0.,Ink},{13.2,7.6,0.,Ink},{14.,6.8,1.,Case}});
    // Fourteen sides also keep the caps inside the outline of the tray.
    constexpr int Sides=14;
    for(int J=0;J<3;++J)
    {
        const double A=J*2.*PI/3.;
        const V Out(cos(A),sin(A),0),At=Out*15.;
        const int Tube=M.P.Num();
        Turned(M,At,Sides,false,{{-15.,5.2,0.,Coat.Glow},{14.8,5.2,0.,Coat.Glow}});
        // The glass dims as it turns away towards the dark column.
        for(int K=Tube;K<M.P.Num();++K)M.Colors[K]=Coat.Glass(.7+.6*(M.N[K]|Out)).Color;
        // Each cell stands in a collar that grows out of the lip at its corner.
        Turned(M,At,Sides,false,{{-15.,6.,0.,Case},{-12.6,5.1,.8,Case}});
        Turned(M,At,Sides,false,{{6.9,5.15,-.8,Case},{8.,5.7,0.,Case},{9.1,5.15,.8,Case}});
        Turned(M,At,Sides,false,{{14.5,5.,-1.,Ink},{14.95,6.2,0.,Case},{18.7,6.2,0.,Case},{19.5,5.4,1.,Case}});
        Turned(M,At,10,false,{{19.4,3.1,0.,Gold},{21.9,3.1,0.,Gold},{22.5,2.5,1.,Gold}});
    }
}

// Type, not quantity. Each bundle must read on silhouette from the side
// and above. Model the exposed rounds and clips in a single mesh per pile.
static void Cartridges(FReefMesh& M,const FCoat& Coat,int Family)
{
    const FPaint Brass(0xefaa43,.28,.58),Bright(0xffdf81,.22,.5),Copper(0xdb6136,.32,.44);
    const FPaint Nickel(0xd6ebff,.25,.47),Steel(0x496285,.28,.4);
    auto Band=[&](double X,double Y,double Z,double H,const FPaint& Stripe)
    {
        Slab(M,V(0,0,Z),V(X,Y,H),1.3,Coat.Lacquer);
        Slab(M,V(0,0,Z+.33),V(X+.45,Y+.45,H*.47),.86,Stripe);
    };
    switch(Family)
    {
    case NightRules::Pistol:
        // Four stubby round noses in a square speed loader.
        Band(14.,14.,-5.,5.3,FPaint(0x576aff,.34,.18,.42));
        for(int I:{-1,1})for(int J:{-1,1})
        {
            const int First=M.P.Num();
            Turned(M,V(I*6.6,J*6.6,0.),14,false,{
                {-15.,5.35,-1.,Bright},{-14.4,6.,0.,Brass},{-12.,6.,0.,Brass},{-11.4,5.,.68,Brass},
                {-10.7,5.9,0.,Brass},{3.8,5.9,0.,Brass},{4.6,5.7,.9,Bright},{4.6,5.1,1.,Bright},
                {4.6,5.1,0.,Copper},{8.,5.1,0.,Copper},{10.4,4.55,.36,Copper},
                {12.4,3.25,.67,Copper},{13.5,1.7,.95,Copper},{13.7,1.,1.,Copper}});
            Close(M,First,1,14);
        }
        break;
    case NightRules::SMG:
        // A wide double stack in a teal magazine with witness slots.
        Band(19.,10.5,-6.,9.5,FPaint(0x1dcfca,.36,.22,.35));
        for(int Side:{-1,1})
            for(double X:{-12.,-4.,4.,12.})
                Slab(M,V(X,Side*10.9,-6.),V(1.35,.6,3.2),.54,Coat.Ink);
        for(int I=0;I<4;++I)for(int J:{-1,1})
        {
            const V At((I-1.5)*8.8,J*4.45,J*1.7);
            Turned(M,At,12,false,{
                {1.,4.,0.,Nickel},{9.,4.,0.,Nickel},{9.6,3.75,.75,Nickel},
                {9.6,3.5,0.,Brass},{12.2,3.5,0.,Brass},{15.3,2.45,.52,Bright},{16.5,1.18,1.,Bright}});
        }
        break;
    case NightRules::Rifle:
        // Three shouldered rounds linked along the waist, centre one high.
        Band(18.6,6.65,-5.,5.1,FPaint(0x88bf3e,.41,.13,.22));
        for(int I:{-1,0,1})
        {
            const int First=M.P.Num();
            Turned(M,V(12.*I,0.,I?-2.:2.),14,false,{
                {-18.,4.8,-1.,Brass},{-17.6,5.54,0.,Bright},{-15.8,5.54,0.,Bright},{-15.,4.4,.5,Brass},
                {-14.,5.4,0.,Brass},{4.7,5.25,0.,Brass},{7.9,3.52,.5,Bright},{10.,3.52,0.,Brass},
                {10.5,2.98,.9,Bright},{10.5,2.98,0.,Copper},{14.,2.85,.1,Copper},
                {18.,1.76,.34,Copper},{21.2,.34,1.,Copper}});
            Close(M,First,1,14);
        }
        break;
    case NightRules::Shotgun:
        // Large scarlet hulls, bright bases and recessed folded crimps.
        for(int I=0;I<3;++I)
        {
            const double A=I*UE_DOUBLE_TWO_PI/3.;
            const V At(11.*cos(A),11.*sin(A),I?-.95:1.9);
            const FPaint Red(0xef2843,.4,.13),Fold(0x9e1731,.4,.1);
            const int First=M.P.Num();
            Turned(M,At,16,false,{
                {-16.,8.5,-1.,Brass},{-15.5,9.3,0.,Bright},{-13.6,9.3,0.,Brass},{-13.2,8.6,.8,Brass},
                {-7.1,8.6,0.,Brass},{-6.5,8.45,.8,Bright},{-6.5,8.3,0.,Red},{7.8,8.3,0.,Red},
                {7.8,8.3,0.,Coat.Cream},{10.,8.3,0.,Coat.Cream},{10.,8.3,0.,Red},
                {14.,8.3,0.,Red},{14.9,7.65,.81,Red},{14.9,6.7,1.,Red},{13.8,6.2,1.7,Fold},
                {13.8,6.2,1.,Fold}});
            Close(M,First,1,16);
            for(int J=0;J<4;++J)
            {
                const double B=J*UE_DOUBLE_PI/4.;
                M.Lathe(At,13.85,14.45,6.,1.,Red,2,B,B+.52);
                M.Lathe(At,13.85,14.45,6.,1.,Red,2,B+PI,B+PI+.52);
            }
        }
        break;
    case NightRules::Sniper:
        // Two tall black-tipped rounds. Leave the necks and tips clear
        // of the dark clip so the silhouette holds up over the grass.
        Band(15.,7.8,-9.,4.65,FPaint(0xbe80f8,.28,.28,.4));
        for(int I:{-1,1})
        {
            const int First=M.P.Num();
            Turned(M,V(I*7.,0.,0.),16,false,{
                {-25.,5.8,-1.,Nickel},{-24.,6.6,0.,Steel},{-21.8,6.6,0.,Nickel},{-21.,5.5,.75,Steel},
                {-19.9,6.35,0.,Brass},{4.,6.1,0.,Brass},{8.7,4.,.48,Bright},{11.3,4.,0.,Brass},
                {12.,3.55,.89,Bright},{12.,3.55,0.,Copper},{17.,3.45,.06,Copper},{20.3,3.,.2,Copper},
                {20.3,3.,.2,Coat.Lacquer},{24.,1.8,.4,Coat.Lacquer},{27.7,.28,1.,Coat.Lacquer}});
            Close(M,First,1,16);
        }
        break;
    default:Cells(M,Coat);break; // The universal chest refill.
    }
}

// The spawn search accepts slopes up to 32 degrees, where a level plinth
// buries one edge and floats the other by over 20 cm. Built floors stay level.
static FQuat Lie(const V& At)
{
    if(FMath::Abs(At.Z-3.-ANightIsland::Height(At.X,At.Y))>4.)return FQuat::Identity;
    return FQuat::FindBetweenNormals(V::UpVector,ANightIsland::Normal(At.X,At.Y));
}

// Weapons turn about the middle of the gun, not its grip.
static void Hover(USceneComponent& Item,int Kind,float T)
{
    const FRotator R(Kind<5?8:0,T*43.,0);
    static const double Center[]={8.,8.,16.,17.,23.,0.,0.,0.};
    const V Offset=R.Vector()*Center[FMath::Clamp(Kind,0,7)];
    Item.SetRelativeLocationAndRotation(V(0,0,50+5*sin(2.5*T))-Offset,R);
}

// Few of the island's pickups are ever on screen. The rest hold their pose.
// Close ones keep turning behind the camera, so neither a quick look back nor
// a shadow thrown ahead of the player catches them skipping.
static bool Resting(const UPrimitiveComponent& Item)
{
    if(Item.WasRecentlyRendered(.3f))return false;
    const auto* PC=Item.GetWorld()->GetFirstPlayerController();
    const auto* View=PC?PC->PlayerCameraManager.Get():nullptr;
    return View && V::DistSquared(View->GetCameraLocation(),Item.GetComponentLocation())>FMath::Square(3000.);
}
}

ANightSupply::ANightSupply()
{
    PrimaryActorTick.bCanEverTick=true;
    bReplicates=true;
    bAlwaysRelevant=true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(1.f);
    SetNetDormancy(DORM_Awake);
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    Load=CreateDefaultSubobject<USceneComponent>(TEXT("Parcel"));
    Load->SetupAttachment(RootComponent);
}
void ANightSupply::BeginPlay()
{
    Super::BeginPlay();
    Phase=GetActorLocation().X*.079+GetActorLocation().Y*.024;
    Assemble();
}
void ANightSupply::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ANightSupply,Kind);
    DOREPLIFETIME(ANightSupply,Cargo);
    DOREPLIFETIME(ANightSupply,Descent);
}
void ANightSupply::DropTo(FVector Destination)
{
    if(!HasAuthority())return;
    const float Now=NightRules::Now(GetWorld());
    const FVector From=Falling?Descent.At(Descent.Progress(Now)):Load->GetComponentLocation();
    Descent.Plan(From,Destination,Now,GetWorld()->GetGravityZ());
    SetActorLocation(Destination,false,nullptr,ETeleportType::TeleportPhysics);
    BeginFall();
    ForceNetUpdate();
}
void ANightSupply::TossFrom(FVector From,float Lift)
{
    if(!HasAuthority())return;
    const FVector Goal=GetActorLocation();
    const double Gravity=FMath::Max(100.,-double(GetWorld()->GetGravityZ()));
    Descent.From=From;
    Descent.To=Goal;
    Descent.Start=NightRules::Now(GetWorld());
    Descent.Launch=Lift;
    Descent.Toss=true;
    Descent.Duration=FMath::Max(.36f,float((Lift+FMath::Sqrt(FMath::Max(0.,Lift*double(Lift)+2.*Gravity*(From.Z-Goal.Z))))/Gravity));
    BeginFall();
    ForceNetUpdate();
}
void ANightSupply::DelayTossUntil(float Time)
{
    if(!HasAuthority() || !Descent.Toss || Time<=Descent.Start)return;
    Descent.Start=Time;
    BeginFall();
    ForceNetUpdate();
}
void ANightSupply::BeginFall()
{
    UpdateFall(NightRules::Now(GetWorld()));
}
void ANightSupply::UpdateFall(float Clock)
{
    const double T=Descent.Progress(Clock);
    Falling=T<1.;
    if(Falling)Load->SetWorldLocation(Descent.At(T));
    else Load->SetRelativeLocation(FVector::ZeroVector);
    // Reveal the loot as it clears the blast. Stands live on the floor,
    // so they don't fly through the air with the gun or medical kit.
    if(Beacon)Beacon->SetVisibility(!Falling || !Descent.Toss);
    if(Item)
    {
        const double Size=Kind==NightRules::Pistol?1.4:1.;
        Item->SetVisibility(!Descent.Toss || Clock>=Descent.Start);
        const double Rise=Descent.Toss?FMath::SmoothStep(.045,.56,T):1.;
        Item->SetRelativeScale3D(V(Size*FMath::Max(.005,Rise)));
    }
}
#if !UE_BUILD_SHIPPING
bool ANightSupply::CheckDescent()
{
    if(!Falling)return true;
    bool Good=true;
    const FVector From=Descent.From,To=Descent.To;
    double Z=From.Z;
    for(int Step=0;Step<=24;++Step)
    {
        const double T=Step/24.;
        UpdateFall(Descent.Start+float(Descent.Duration*T)+(Step==24?.001f:0.f));
        const FVector At=Load->GetComponentLocation();
        const double Altitude=FMath::Lerp(From.Z,To.Z,T*T)+Descent.Launch*Descent.Duration*T*(1.-T);
        Good&=Falling==(Step<24) && (Descent.Toss || At.Z<=Z+.1) && FMath::Abs(At.Z-Altitude)<.2 &&
            GetActorLocation().Equals(To,.1) && (!Beacon || Beacon->IsVisible()==(!Falling || !Descent.Toss));
        Z=At.Z;
    }
    return Good && Load->GetComponentLocation().Equals(GetActorLocation(),.1);
}
#endif

// Kind and Cargo can arrive separately. Only rebuild when the shape
// changes, never when someone takes part of a stack.
int ANightSupply::VisualModel() const
{
    return Kind==NightRules::Ammo?int(Cargo.AmmoFor):int(Cargo.Variant);
}

// Reuse the pickup art in the rig's fitted grip, without its plinth.
// Every plant is authored in a different frame, so normalize by bounds.
void ANightSupply::DressUtility(UProceduralMeshComponent* Prop,int Kind)
{
    FReefMesh Body;
    const SupplyArt::FCoat Coat(NightRules::Color(Kind));
    if(Kind==NightRules::Tonic)SupplyArt::Nectar(Body,Coat);
    else if(Kind==NightRules::Armor)SupplyArt::Shell(Body,Coat);
    else
    {
        const auto Fruit=FNightFruit::FromKind(Kind);
        NightFruitArt::Build(Body,Fruit.Region,Fruit.Part());
    }
    Prop->ClearAllMeshSections();
    if(Body.P.IsEmpty())return;
    const FBox Bounds(Body.P);
    const double Scale=13./FMath::Max(1.,Bounds.GetExtent().GetMax());
    for(V& Point:Body.P)Point=(Point-Bounds.GetCenter())*Scale+V(5,0,9);
    Body.Section(Prop,0,TEXT("Enamel"));
}

void ANightSupply::Assemble()
{
    if(!FApp::CanEverRender() || !GetWorld() || GetNetMode()==NM_DedicatedServer || (Kind==Built && Cargo.Tier==BuiltTier && VisualModel()==BuiltModel))return;
    if(auto* State=GetWorld()->GetGameState<ANightState>();State && !State->BuildThisFrame(false))return;
    Built=Kind;
    BuiltTier=Cargo.Tier;
    BuiltModel=VisualModel();
    const uint32 Hue=BuiltTier>0?NightRules::TierColor(BuiltTier):NightRules::Color(Kind);
    if(Item)Item->DestroyComponent();
    if(Beacon)Beacon->DestroyComponent();
    Beacon=SupplyArt::Plinth(Hue).Render(Load,TEXT("Enamel"),false);
    Beacon->SetRelativeRotation(SupplyArt::Lie(GetActorLocation()));
    if(Kind<=4)
    {
        Item=Make<UProceduralMeshComponent>(Load);
        Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        GetWorld()->GetSubsystem<UWardrobe>()->DressProp(Item,Kind,BuiltTier,BuiltModel);
        if(Kind==0)Item->SetRelativeScale3D(V(1.4));
    }
    else
    {
        FReefMesh Body;
        const SupplyArt::FCoat Coat(Hue);
        if(Kind==NightRules::Tonic)SupplyArt::Nectar(Body,Coat);
        if(Kind==NightRules::Armor)SupplyArt::Shell(Body,Coat);
        if(Kind==NightRules::Ammo)SupplyArt::Cartridges(Body,Coat,BuiltModel);
        if(FNightFruit::IsFruit(Kind))
        {
            const auto Fruit=FNightFruit::FromKind(Kind);
            NightFruitArt::Build(Body,Fruit.Region,Fruit.Part());
            // Plant meshes start at soil level. Centre the fruit on the floating plinth.
            const FBox Bounds(Body.P);
            const double Scale=24./FMath::Max(1.,Bounds.GetExtent().GetMax());
            for(V& Point:Body.P)Point=(Point-Bounds.GetCenter())*Scale;
        }
        Item=Body.Render(Load);
    }
    Beacon->SetCullDistance(SupplyArt::DrawRange);
    Item->SetCullDistance(SupplyArt::DrawRange);
    if(Descent.Toss)UpdateFall(NightRules::Now(GetWorld()));
    // Loot that appears out of view would otherwise wait on the ground.
    SupplyArt::Hover(*Item,Kind,GetWorld()->GetTimeSeconds()+Phase);
}
void ANightSupply::Tick(float Delta)
{
    Super::Tick(Delta);
    if(Falling)UpdateFall(NightRules::Now(GetWorld()));
    if((Kind!=Built || Cargo.Tier!=BuiltTier || VisualModel()!=BuiltModel) && FApp::CanEverRender())Assemble();
    if(!Item || SupplyArt::Resting(*Item))return;
    SupplyArt::Hover(*Item,Kind,GetWorld()->GetTimeSeconds()+Phase);
    if(!Falling && BuiltTier==NightRules::MaxTier && Kind>=0 && Kind<NightRules::Ammo)
        GetWorld()->GetSubsystem<UNightFX>()->Combat.Shine(*Item,GetWorld()->GetSubsystem<UWardrobe>()->Muzzle(Kind),true);
}
