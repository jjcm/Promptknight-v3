#include "NightExpressArt.h"

namespace NightExpressArt
{
namespace Brasswork
{
using Reef::V;
using Reef::FPaint;
using Reef::FReefMesh;
using V2=FVector2D;
using FRun=TArray<V,TInlineAllocator<48>>;
using FPoly=TArray<V2,TInlineAllocator<24>>;
constexpr double Tau=UE_DOUBLE_TWO_PI;

// The livery: opal teal and cherry enamel over ivory, bound in brushed brass.
const FPaint Opal(0x19b5a8,.27f,.3f),OpalDeep(0x0a6c78,.33f,.3f),OpalPale(0x6fdccb,.3f,.26f);
const FPaint Cherry(0xd81e44,.21f,.24f),Garnet(0x8c1335,.3f,.22f);
const FPaint Ivory(0xfff0d4,.4f,.06f),Cream(0xf1d9a8,.52f);
const FPaint Brass(0xeaae4c,.38f,.6f,.08f),Gilt(0xffd27a,.27f,.52f,.14f),Bronze(0xa9742f,.46f,.6f);
const FPaint Iron(0x3b3654,.48f,.5f),Soot(0x241f38,.8f),Steel(0xc1d5de,.3f,.45f);
const FPaint Teak(0xc98a52,.62f),Walnut(0x6d4038,.58f),Deal(0xdcae72,.66f);
const FPaint Velvet(0xb51d47,.82f),Plush(0x12867f,.8f);
const FPaint Lamp(0xffd98a,.16f,0.f,1.9f),Glare(0xfff2cf,.14f,0.f,3.2f);
const FPaint Ruby(0xff4436,.2f,0.f,1.7f),Ember(0xffa02e,.2f,0.f,1.3f);
const FPaint Glass(0x194768,.17f,.48f),Glint(0x5fa6c0,.17f,.5f);
const FPaint Plum(0x5d2b6a,.55f),Saffron(0xffb62e,.5f),Sky(0x3d8fe0,.45f),Leaf(0x2f916c,.6f),Coral(0xff6f59,.5f);

// A flat face that is turned to look along Out, whatever order its corners came in.
// That keeps mirrored parts one-sided without a second copy of their code.
static void Facet(FReefMesh& M,V A,V B,V D,V E,const FPaint& Coat,V Out)
{
    if((((B-A)^(D-A))|Out)<0.)M.Quad(A,E,D,B,Coat);
    else M.Quad(A,B,D,E,Coat);
}

static void Wedge(FReefMesh& M,V A,V B,V D,const FPaint& Coat,V Out)
{
    V Normal=((B-A)^(D-A)).GetSafeNormal();
    const bool Back=(Normal|Out)<0.;
    if(Back)Normal=-Normal;
    const int K=M.P.Num();
    M.Vertex(A,Normal,Coat);M.Vertex(B,Normal,Coat);M.Vertex(D,Normal,Coat);
    if(Back)M.Tri(K,K+1,K+2);
    else M.Tri(K,K+2,K+1);
}

// Aim carries +Z onto a heading, for lathes. Face carries +X onto a level
// heading and leaves +Z up, for anything that hangs on a wall.
static FQuat Aim(V Heading){return FQuat::FindBetweenNormals(V::UpVector,Heading.GetSafeNormal());}
static FQuat Face(V Heading){return FQuat::FindBetweenNormals(V::ForwardVector,Heading.GetSafeNormal());}

// A box with all twelve edges and eight corners chamfered. 44 triangles.
static void Cut(FReefMesh& M,V At,V Half,double Edge,const FPaint& Coat,const FQuat& Turn=FQuat::Identity)
{
    const double Bevel=FMath::Min(Edge,Half.GetMin()*.8);
    const V In=Half-V(Bevel);
    const auto Spot=[&](int I0,double A0,int I1,double A1,int I2,double A2)
    {
        V Local=V::ZeroVector;
        Local[I0]=A0;Local[I1]=A1;Local[I2]=A2;
        return At+Turn.RotateVector(Local);
    };
    for(int Axis=0;Axis<3;++Axis)
    {
        const int U=(Axis+1)%3,W=(Axis+2)%3;
        for(double S:{-1.,1.})
        {
            V Out=V::ZeroVector;
            Out[Axis]=S;
            Facet(M,Spot(Axis,S*Half[Axis],U,-In[U],W,-In[W]),Spot(Axis,S*Half[Axis],U,In[U],W,-In[W]),
                Spot(Axis,S*Half[Axis],U,In[U],W,In[W]),Spot(Axis,S*Half[Axis],U,-In[U],W,In[W]),Coat,Turn.RotateVector(Out));
            for(double T:{-1.,1.})
            {
                V Slope=Out;
                Slope[U]=T;
                Facet(M,Spot(Axis,S*Half[Axis],U,T*In[U],W,-In[W]),Spot(Axis,S*In[Axis],U,T*Half[U],W,-In[W]),
                    Spot(Axis,S*In[Axis],U,T*Half[U],W,In[W]),Spot(Axis,S*Half[Axis],U,T*In[U],W,In[W]),Coat,Turn.RotateVector(Slope));
            }
        }
    }
    for(double X:{-1.,1.})for(double Y:{-1.,1.})for(double Z:{-1.,1.})
        Wedge(M,Spot(0,X*Half.X,1,Y*In.Y,2,Z*In.Z),Spot(0,X*In.X,1,Y*Half.Y,2,Z*In.Z),
            Spot(0,X*In.X,1,Y*In.Y,2,Z*Half.Z),Coat,Turn.RotateVector(V(X,Y,Z)));
}

// The same between two opposite corners.
static void Block(FReefMesh& M,V Lo,V Hi,double Edge,const FPaint& Coat)
{
    Cut(M,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Edge,Coat);
}

// A plain box between two corners, for parts too small to show a bevel.
static void Slab(FReefMesh& M,V Lo,V Hi,const FPaint& Coat)
{
    M.Box((Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Coat);
}

// A round bar whose ends are both buried, so it has no caps.
static void Pipe(FReefMesh& M,V A,V B,double Radius,const FPaint& Coat,int Sides=8)
{
    const double Reach=(B-A).Size();
    if(Reach<.001)return;
    M.Lathe((A+B)*.5,-Reach*.5,Reach*.5,Radius,Radius,Coat,Sides,0.,Tau,Aim(B-A));
}

// Turned work. Each step runs from the one before it and wears its own coat.
// Trace the outside going along the axis and a hollow coming back.
struct FTurn{double Along,Radius;FPaint Coat;};
static void Spin(FReefMesh& M,V At,V Axis,std::initializer_list<FTurn> Shape,int Sides=12)
{
    const FQuat Turn=Aim(Axis);
    const FTurn* Last=nullptr;
    for(const FTurn& Next:Shape)
    {
        if(Last && (Last->Radius>0. || Next.Radius>0.))
            M.Lathe(At,Last->Along,Next.Along,Last->Radius,Next.Radius,Next.Coat,Sides,0.,Tau,Turn);
        Last=&Next;
    }
}

static void Stud(FReefMesh& M,V At,V Out,double Radius,const FPaint& Coat)
{
    Spin(M,At,Out,{{0.,Radius,Coat},{Radius*.55,Radius*.6,Coat},{Radius*.55,0.,Coat}},5);
}

static void Studs(FReefMesh& M,V From,V To,int Count,V Out,double Radius,const FPaint& Coat)
{
    for(int J=0;J<Count;++J)Stud(M,FMath::Lerp(From,To,Count>1?double(J)/(Count-1):.5),Out,Radius,Coat);
}

// A round bar through a run of points. Every ring halves the angle of its bend
// and carries the last ring's heading on, so the bar never twists.
static void Bar(FReefMesh& M,const FRun& Run,double Radius,const FPaint& Coat,int Sides=6,bool Caps=true,double Taper=1.)
{
    const int Count=Run.Num(),First=M.P.Num();
    if(Count<2)return;
    const auto Heading=[&](int J)
    {
        const V Behind=J>0?(Run[J]-Run[J-1]).GetSafeNormal():V::ZeroVector;
        const V Ahead=J+1<Count?(Run[J+1]-Run[J]).GetSafeNormal():V::ZeroVector;
        return (Behind+Ahead).GetSafeNormal();
    };
    const V Seed=FMath::Abs(Heading(0).Z)>.9?V(1,0,0):V(0,0,1);
    V Across=(Seed^Heading(0)).GetSafeNormal();
    for(int J=0;J<Count;++J)
    {
        const V Along=Heading(J);
        Across=(Across-Along*(Across|Along)).GetSafeNormal();
        const V Side=Across^Along;
        const double Wide=Radius*FMath::Lerp(1.,Taper,double(J)/(Count-1));
        for(int K=0;K<Sides;++K)
        {
            const double A=Tau*K/Sides;
            const V Out=Across*cos(A)+Side*sin(A);
            M.Vertex(Run[J]+Out*Wide,Out,Coat);
        }
    }
    for(int J=0;J+1<Count;++J)for(int K=0;K<Sides;++K)
    {
        const int Near=First+J*Sides,Far=Near+Sides,Next=(K+1)%Sides;
        M.Tri(Near+K,Far+Next,Far+K);
        M.Tri(Near+K,Near+Next,Far+Next);
    }
    for(int End=0;Caps && End<2;++End)
    {
        const int From=First+(End?(Count-1)*Sides:0),Cap=M.P.Num();
        const V Facing=End?Heading(Count-1):-Heading(0);
        for(int K=0;K<Sides;++K)
        {
            const V At=M.P[From+K];
            M.Vertex(At,Facing,Coat);
            if(K<2)continue;
            if(End)M.Tri(Cap,Cap+K-1,Cap+K);
            else M.Tri(Cap,Cap+K,Cap+K-1);
        }
    }
}

// A convex outline drawn on Right and Up and given thickness along Right^Up,
// from Near to Far. A plate that lies on something needs no near face.
static void Plate(FReefMesh& M,V Origin,V Right,V Up,const FPoly& Shape,double Near,double Far,const FPaint& Coat,const FPaint& Rim,bool Both=false)
{
    const V Thru=(Right^Up).GetSafeNormal();
    const int Count=Shape.Num();
    V2 Mid(0.,0.);
    for(const V2& Pt:Shape)Mid+=Pt;
    Mid/=double(Count);
    const auto Spot=[&](V2 Pt,double Deep){return Origin+Right*Pt.X+Up*Pt.Y+Thru*Deep;};
    for(int J=1;J+1<Count;++J)
    {
        Wedge(M,Spot(Shape[0],Far),Spot(Shape[J],Far),Spot(Shape[J+1],Far),Coat,Thru*(Far-Near));
        if(Both)Wedge(M,Spot(Shape[0],Near),Spot(Shape[J],Near),Spot(Shape[J+1],Near),Coat,Thru*(Near-Far));
    }
    for(int J=0;J<Count;++J)
    {
        const V2 A=Shape[J],B=Shape[(J+1)%Count],Away=(A+B)*.5-Mid;
        Facet(M,Spot(A,Near),Spot(B,Near),Spot(B,Far),Spot(A,Far),Rim,Right*Away.X+Up*Away.Y);
    }
}

// Where a mesh stood before a part was added, so the part can be mirrored.
struct FMark{int Point,Index;};
static FMark Here(const FReefMesh& M){return {M.P.Num(),M.I.Num()};}

// Adds the mirror image, across one axis, of everything since the mark.
static void Mirror(FReefMesh& M,FMark From,int Axis)
{
    const int Points=M.P.Num(),Ends=M.I.Num(),Shift=Points-From.Point;
    M.P.Reserve(Points+Shift);M.N.Reserve(Points+Shift);M.Colors.Reserve(Points+Shift);M.UV.Reserve(Points+Shift);
    for(int K=From.Point;K<Points;++K)
    {
        V At=M.P[K],Normal=M.N[K];
        const Reef::C Hue=M.Colors[K];
        const V2 Finish=M.UV[K];
        At[Axis]*=-1.;
        Normal[Axis]*=-1.;
        M.P.Add(At);M.N.Add(Normal);M.Colors.Add(Hue);M.UV.Add(Finish);
    }
    M.I.Reserve(Ends+Ends-From.Index);
    for(int J=From.Index;J+2<Ends;J+=3)
    {
        const int A=M.I[J],B=M.I[J+1],D=M.I[J+2];
        M.Tri(A+Shift,D+Shift,B+Shift);
    }
}

// The Last Lantern on a round garnet field, with or without its brass wings.
// The whole crest stands a tenth of Size proud of the face it is set on.
static void Crest(FReefMesh& M,V At,V Out,double Size,bool Wings)
{
    const V Up=FMath::Abs(Out.Z)>.7?V(1,0,0):V(0,0,1),Right=(Up^Out).GetSafeNormal();
    const double S=Size;
    Spin(M,At,Out,{{0.,S*1.08,Brass},{S*.05,S*1.08,Brass},{S*.09,S*.99,Gilt},{S*.045,S*.9,Gilt},{S*.045,0.,Garnet}},20);
    const auto Lay=[&](std::initializer_list<V2> Shape,double Lift,const FPaint& Coat)
    {
        FPoly Poly;
        for(const V2& Pt:Shape)Poly.Add(Pt*S);
        Plate(M,At,Right,Up,Poly,S*.04,S*Lift,Coat,Coat);
    };
    Lay({{-.26,-.4},{.26,-.4},{.2,-.31},{-.2,-.31}},.1,Brass);
    Lay({{-.2,-.31},{.2,-.31},{.29,.15},{-.29,.15}},.1,Bronze);
    Lay({{-.13,-.25},{.13,-.25},{.2,.09},{-.2,.09}},.125,Lamp);
    Lay({{-.36,.15},{.36,.15},{.1,.4},{-.1,.4}},.11,Gilt);
    Lay({{-.02,-.25},{.02,-.25},{.02,.09},{-.02,.09}},.14,Brass);
    M.Hoop(At+Up*(S*.55)+Out*(S*.07),S*.13,S*.03,Gilt,10,4,Aim(Out));
    if(!Wings)return;
    for(double Side:{-1.,1.})for(int K=0;K<3;++K)
        Lay({{Side*1.02,.3-.3*K},{Side*(2.75-.55*K),.62-.34*K},{Side*(2.45-.55*K),.3-.34*K},{Side*1.02,.02-.3*K}},.07,K?Brass:Gilt);
}

// A wall lamp: a stepped brass plate, a swan neck and a flared lantern. It
// reaches sixteen out from the wall at full size.
static void Sconce(FReefMesh& M,V At,V Out,double Size=1.)
{
    const FQuat Turn=Face(Out);
    const auto Spot=[&](double X,double Y,double Z){return At+Turn.RotateVector(V(X,Y,Z)*Size);};
    Cut(M,Spot(1.,0,0),V(1.,5.,11.)*Size,.6*Size,Brass,Turn);
    M.Box(Spot(2.3,0,0),V(.5,3.,8.)*Size,Gilt,Turn);
    Bar(M,{Spot(2.,0,-5.),Spot(6.,0,-8.5),Spot(10.,0,-7.),Spot(11.,0,-3.)},.9*Size,Brass,5,false);
    Spin(M,Spot(11.,0,-3.5),V::UpVector,{{0.,0.,Brass},{0.,2.4*Size,Brass},{1.6*Size,3.2*Size,Brass},
        {8.5*Size,4.6*Size,Lamp},{8.5*Size,5.4*Size,Brass},{9.6*Size,5.4*Size,Brass},{12.*Size,1.3*Size,Gilt},
        {13.6*Size,1.3*Size,Gilt},{13.6*Size,0.,Gilt}},6);
}

// A stepped ceiling light hanging sixteen below At.
static void Pendant(FReefMesh& M,V At,double Size=1.)
{
    const double S=Size;
    Spin(M,At,V(0,0,-1),{{0.,17.*S,Brass},{2.*S,17.*S,Brass},{3.5*S,13.5*S,Gilt},{3.5*S,12.*S,Gilt},{7.*S,12.*S,Lamp},
        {7.*S,8.6*S,Brass},{10.*S,8.6*S,Lamp},{10.*S,5.2*S,Brass},{12.5*S,5.2*S,Glare},{12.5*S,1.6*S,Brass},
        {15.*S,1.2*S,Brass},{16.*S,0.,Gilt}},12);
}

// A trunk or case standing on At. Two straps go round the short way with a
// buckle on each face, and a brass band marks the lid.
static void Trunk(FReefMesh& M,V At,V Half,const FPaint& Coat,const FPaint& Strap,bool Handle=true)
{
    const V Heart=At+V(0,0,Half.Z);
    const int Long=Half.X>=Half.Y?0:1,Short=1-Long;
    Cut(M,Heart,Half,FMath::Min(2.4,Half.GetMin()*.3),Coat);
    V Lid=Half+V(.35);
    Lid.Z=FMath::Max(.6,Half.Z*.04);
    M.Box(Heart+V(0,0,Half.Z*.42),Lid,Brass);
    for(double S:{-1.,1.})
    {
        V Band=Half+V(.5),Offset=V::ZeroVector,Clasp=V(1.6,1.6,2.4),Reach=V::ZeroVector;
        Band[Long]=FMath::Max(1.3,Half[Long]*.07);
        Offset[Long]=S*Half[Long]*.52;
        M.Box(Heart+Offset,Band,Strap);
        Clasp[Short]=.5;
        Reach[Short]=Half[Short]+.9;
        for(double T:{-1.,1.})M.Box(Heart+Offset+Reach*T+V(0,0,Half.Z*.42),Clasp,Gilt);
    }
    if(!Handle)return;
    V Grip=V::ZeroVector;
    Grip[Long]=FMath::Min(7.,Half[Long]*.4);
    const V Top=Heart+V(0,0,Half.Z);
    Bar(M,{Top-Grip,Top-Grip*.8+V(0,0,2.6),Top+Grip*.8+V(0,0,2.6),Top+Grip},.8,Strap,4,false);
}

// A slatted packing case between two corners, framed and bolted at its corners.
// Nothing rises above its lid, so a stack of them stays level to walk on.
static void Crate(FReefMesh& M,V Lo,V Hi,const FPaint& Coat,const FPaint& Frame)
{
    Block(M,Lo+V(1.2,1.2,0),Hi-V(1.2,1.2,0),1.2,Coat);
    for(double X:{Lo.X,Hi.X})for(double Y:{Lo.Y,Hi.Y})
    {
        const double SX=X==Lo.X?1.:-1.,SY=Y==Lo.Y?1.:-1.;
        Slab(M,V(X,Y,Lo.Z),V(X+SX*9.,Y+SY*9.,Hi.Z),Frame);
        Stud(M,V(X+SX*4.5,Y,Lo.Z+8.),V(0,-SY,0),1.5,Brass);
        Stud(M,V(X+SX*4.5,Y,Hi.Z-8.),V(0,-SY,0),1.5,Brass);
        Stud(M,V(X,Y+SY*4.5,Lo.Z+8.),V(-SX,0,0),1.5,Brass);
        Stud(M,V(X,Y+SY*4.5,Hi.Z-8.),V(-SX,0,0),1.5,Brass);
    }
    for(double Z:{Lo.Z,Hi.Z-9.})
    {
        Slab(M,V(Lo.X+9.,Lo.Y,Z),V(Hi.X-9.,Lo.Y+2.4,Z+9.),Frame);
        Slab(M,V(Lo.X+9.,Hi.Y-2.4,Z),V(Hi.X-9.,Hi.Y,Z+9.),Frame);
        Slab(M,V(Lo.X,Lo.Y+9.,Z),V(Lo.X+2.4,Hi.Y-9.,Z+9.),Frame);
        Slab(M,V(Hi.X-2.4,Lo.Y+9.,Z),V(Hi.X,Hi.Y-9.,Z+9.),Frame);
    }
}

// The deck plate without its top, which every car lays for itself.
static void Plinth(FReefMesh& M,const FPaint& Coat)
{
    Facet(M,V(-900,-230,76),V(900,-230,76),V(900,230,76),V(-900,230,76),Soot,V(0,0,-1));
    for(double S:{-1.,1.})
    {
        Facet(M,V(-900,S*230,76),V(900,S*230,76),V(900,S*230,93),V(-900,S*230,93),Coat,V(0,S,0));
        Facet(M,V(-900,S*230,93),V(900,S*230,93),V(900,S*230,100),V(-900,S*230,100),Brass,V(0,S,0));
        Facet(M,V(S*900,-230,76),V(S*900,230,76),V(S*900,230,93),V(S*900,-230,93),Coat,V(S,0,0));
        Facet(M,V(S*900,-230,93),V(S*900,230,93),V(S*900,230,100),V(S*900,-230,100),Brass,V(S,0,0));
    }
}

// Strips of deck laid side by side across the car, each from the last Y to its own.
struct FStrip{double To;FPaint Coat;};
static void Boards(FReefMesh& M,double X0,double X1,double From,std::initializer_list<FStrip> Strips)
{
    double Y=From;
    for(const FStrip& Strip:Strips)
    {
        Facet(M,V(X0,Y,100),V(X1,Y,100),V(X1,Strip.To,100),V(X0,Strip.To,100),Strip.Coat,V(0,0,1));
        Y=Strip.To;
    }
}

// Ribbed brass tread across both end platforms, X 820..900.
static void Treads(FReefMesh& M)
{
    for(double S:{-1.,1.})
    {
        Boards(M,S*820,S*900,-230,{{-200,Brass},{200,Bronze},{230,Brass}});
        for(int K=0;K<5;++K)Slab(M,V(S*(830.+K*14.),-196,100),V(S*(836.+K*14.),196,100.8),Brass);
    }
}

// The skirt under one flank. It hangs to Foot and lifts in an arch over each
// bogie, since the wheels stand taller than the frame is deep.
static void Valance(FReefMesh& M,double Side,const FPaint& Coat,double Foot,double Rise)
{
    FRun Hem;
    Hem.Add(V(-900,0,Foot+26.));
    Hem.Add(V(-866,0,Foot));
    for(double Centre:{-560.,560.})for(int J=0;J<=12;++J)
    {
        const double A=UE_DOUBLE_PI*J/12.;
        Hem.Add(V(Centre-176.*cos(A),0,Foot+Rise*sin(A)));
    }
    Hem.Add(V(866,0,Foot));
    Hem.Add(V(900,0,Foot+26.));
    const double In=Side*214.,Out=Side*227.;
    const V Away(0,Side,0);
    for(int J=0;J+1<Hem.Num();++J)
    {
        const V A=Hem[J],B=Hem[J+1];
        Facet(M,V(A.X,Out,A.Z),V(B.X,Out,B.Z),V(B.X,Out,76),V(A.X,Out,76),Coat,Away);
        Facet(M,V(A.X,In,A.Z),V(B.X,In,B.Z),V(B.X,In,76),V(A.X,In,76),Soot,-Away);
        Facet(M,V(A.X,In,A.Z),V(B.X,In,B.Z),V(B.X,Out,B.Z),V(A.X,Out,A.Z),Bronze,V(0,0,-1));
    }
    for(double End:{-900.,900.})
        Facet(M,V(End,In,Foot+26.),V(End,Out,Foot+26.),V(End,Out,76),V(End,In,76),Coat,V(End,0,0));
    FRun Bead;
    for(const V& Pt:Hem)Bead.Add(V(Pt.X,Side*228.,Pt.Z+2.4));
    Bar(M,Bead,1.9,Brass,5,false);
    Studs(M,V(-340,Out,64),V(340,Out,64),18,Away,1.7,Brass);
    for(double End:{-1.,1.})Studs(M,V(End*760,Out,64),V(End*850,Out,64),4,Away,1.7,Brass);
}

// What hangs between the bogies: a centre sill, crossbearers, two air
// reservoirs, two battery boxes and a pair of trussed rods on queen posts.
static void Belly(FReefMesh& M,const FPaint& Coat)
{
    Block(M,V(-372,-34,38),V(372,34,76),3.,Iron);
    for(int J=-2;J<=2;++J)Slab(M,V(J*172.-7.,-212,60),V(J*172.+7.,212,76),Soot);
    for(double S:{-1.,1.})
    {
        M.Drum(V(S*176,-120,50),20.,196.,Steel,14,Aim(V(1,0,0)));
        for(double X:{-70.,0.,70.})
            Spin(M,V(S*176+X,-120,50),V(1,0,0),{{-3.,20.,Brass},{-3.,21.4,Brass},{3.,21.4,Brass},{3.,20.,Brass}},14);
        Block(M,V(S*176-84.,84,28),V(S*176+84.,152,74),3.,Coat);
        for(int K=0;K<4;++K)Slab(M,V(S*176-70.,152,36.+K*9.),V(S*176+70.,154.5,40.+K*9.),Brass);
        Bar(M,{V(-364,S*80,74),V(-170,S*80,31),V(170,S*80,31),V(364,S*80,74)},2.6,Brass,6,false);
        for(double X:{-170.,170.})
            Spin(M,V(X,S*80,76),V(0,0,-1),{{0.,5.,Iron},{38.,3.2,Iron},{46.,5.,Brass},{49.,0.,Brass}},8);
    }
}

// Headstock, buffers, coupler, hoses and a pair of marker lamps at one end.
static void Drawgear(FReefMesh& M,double S,const FPaint& Coat,const FPaint& Marker)
{
    Block(M,V(S*850,-212,34),V(S*878,212,76),3.,Coat);
    Slab(M,V(S*878,-204,66),V(S*879.2,204,71),Brass);
    Cut(M,V(S*884,0,52),V(8,13,10),2.5,Iron);
    Cut(M,V(S*894,4,52),V(5,7,9),2.,Steel);
    for(double Y:{-1.,1.})
    {
        Spin(M,V(S*878,Y*112,54),V(S,0,0),{{0.,11.,Brass},{3.,11.,Brass},{3.,7.,Steel},{13.,7.,Steel},
            {13.,16.,Iron},{17.,16.,Iron},{19.,11.,Steel},{19.,0.,Steel}},14);
        Spin(M,V(S*878,Y*176,56),V(S,0,0),{{0.,9.,Brass},{4.,9.,Brass},{5.5,7.,Gilt},{4.,6.,Gilt},{4.,0.,Marker}},10);
        Bar(M,{V(S*878,Y*46,62),V(S*887,Y*46,60),V(S*893,Y*50,46),V(S*890,Y*54,33)},2.3,Soot,5);
        Studs(M,V(S*878,Y*30,42),V(S*878,Y*150,42),5,V(S,0,0),1.8,Brass);
    }
}

// One quarter of a saloon's sides, X 180..820 on the right, to be mirrored
// both ways. Bays are the open windows: sill 194, head 348, wall Y 212..228
// with its trim out to 230 and in to 200.
struct FBay{double X0,X1;};
static void Flank(FReefMesh& M,std::initializer_list<FBay> Bays,const FPaint& Drape)
{
    // Dado, with a place for the crest under the middle of the windows.
    Block(M,V(180,212,100),V(820,226,187),1.5,Opal);
    Block(M,V(180,226,100),V(820,230,113),1.,OpalDeep);
    Block(M,V(180,226,166),V(820,230,184),1.2,Cherry);
    Slab(M,V(180,226,159.5),V(820,227.3,162.5),Brass);
    Slab(M,V(180,226,116),V(820,227.3,119),Brass);
    for(double X:{196.,576.})
    {
        Block(M,V(X,225,124),V(X+228.,228,155),1.2,OpalDeep);
        Slab(M,V(X+8.,228,130),V(X+220.,228.7,149),OpalPale);
    }
    Block(M,V(180,208.5,100),V(820,212,187),1.,Cream);
    Slab(M,V(180,207,100),V(820,209,111),Walnut);

    // Frieze with a cherry letterboard, raked brass dashes and a cove of light.
    Block(M,V(180,212,352),V(820,228,420),1.5,Ivory);
    Slab(M,V(180,228,370),V(820,229,402),Cherry);
    Slab(M,V(180,228,407),V(820,229.6,410),Brass);
    Slab(M,V(180,228,361),V(820,229.6,364),Brass);
    for(int K=0;K<9;++K)
    {
        const double X=206.+68.*K;
        Plate(M,V(0,229,0),V(-1,0,0),V(0,0,1),{{-X,378.},{-X-44.,378.},{-X-56.,394.},{-X-12.,394.}},0.,1.,Gilt,Brass);
    }
    Slab(M,V(180,203,414),V(820,208,418),Lamp);
    Slab(M,V(180,208,410),V(820,212,420),Cream);

    double From=180.;
    const auto Pier=[&](double A,double B)
    {
        const double Mid=(A+B)*.5;
        Block(M,V(A,212,187),V(B,228,352),1.5,Ivory);
        Slab(M,V(Mid-2.,228,198),V(Mid+2.,230,344),Brass);
        if(B-A>40.)for(double T:{-1.,1.})Slab(M,V(Mid+T*14.-1.5,228,198),V(Mid+T*14.+1.5,229.4,344),Cherry);
        Sconce(M,V(Mid,212,292),V(0,-1,0));
    };
    for(const FBay& Bay:Bays)
    {
        Pier(From,Bay.X0);
        From=Bay.X1;
        Block(M,V(Bay.X0-5.,200,186),V(Bay.X1+5.,230,194),2.,Gilt);
        Slab(M,V(Bay.X0,211,348),V(Bay.X1,229,352),Brass);
        for(double D:{-1.,1.})
        {
            // Stepped head corners, and a gathered drape with a brass tie.
            const double X=D>0.?Bay.X0:Bay.X1;
            Block(M,V(X,213,334),V(X+D*30.,227,348),1.,Ivory);
            Block(M,V(X,213,320),V(X+D*14.,227,334),1.,Ivory);
            Slab(M,V(X+D*30.,214,344),V(X+D*38.,226,348),Brass);
            Cut(M,V(X+D*9.,206,271),V(7,3.4,76),2.6,Drape);
            Slab(M,V(X+D*1.,202,246),V(X+D*17.,210,250),Gilt);
        }
        const int Poles=FMath::Max(1,int((Bay.X1-Bay.X0)/230.+.5));
        for(int K=1;K<=Poles;++K)
        {
            const double X=FMath::Lerp(Bay.X0,Bay.X1,double(K)/(Poles+1));
            Pipe(M,V(X,220,193),V(X,220,349),2.4,Brass,8);
            for(double Z:{194.,268.,342.})Spin(M,V(X,220,Z),V::UpVector,{{0.,2.4,Gilt},{1.,4.2,Gilt},{5.,4.2,Gilt},{6.,2.4,Gilt}},8);
        }
    }
    Pier(From,820.);

    // Standing poles inside the door and the open end, floor to ceiling.
    for(double X:{185.,812.})
    {
        Pipe(M,V(X,196,100),V(X,196,420),2.7,Brass,8);
        Spin(M,V(X,196,100),V::UpVector,{{0.,7.,Bronze},{2.,7.,Bronze},{5.,2.7,Brass}},8);
        Spin(M,V(X,196,420),V(0,0,-1),{{0.,7.,Bronze},{2.,7.,Bronze},{5.,2.7,Brass}},8);
        Spin(M,V(X,196,228),V::UpVector,{{0.,2.7,Gilt},{1.5,4.4,Gilt},{22.,4.4,Garnet},{23.5,2.7,Gilt}},8);
    }
}

// The roof slab, its ceiling and both open ends. Everything on top is inlaid
// no more than 1.6 proud, so the roof stays a level floor.
static void Canopy(FReefMesh& M,const FPaint& Runner,const FPaint& Arrow)
{
    Block(M,V(-820,-230,420),V(820,230,450),4.,Ivory);
    Slab(M,V(-784,-96,450),V(784,96,450.8),Runner);
    for(int K=-3;K<=3;++K)for(double S:{-1.,1.})
        Plate(M,V(K*216.,0,450.8),V(1,0,0),V(0,1,0),{{34.,0.},{-12.,S*74.},{-38.,S*74.},{8.,0.}},0.,.6,Arrow,Arrow);
    for(double S:{-1.,1.})
    {
        Slab(M,V(-800,S*98,450),V(800,S*102,451.2),Brass);
        Slab(M,V(-800,S*212,450),V(800,S*216,451.2),Brass);
        for(int K=-3;K<=3;++K)Slab(M,V(K*228.-1.5,S*103,450),V(K*228.+1.5,S*211,451),Bronze);
        for(double X:{-570.,-114.,342.})
        {
            // A louvred ventilator let into the roof.
            Slab(M,V(X-58.,S*122,450),V(X+58.,S*194,450.5),Soot);
            for(int K=0;K<6;++K)Slab(M,V(X-50.+K*17.6,S*128,450.5),V(X-38.+K*17.6,S*188,451.6),Steel);
            Slab(M,V(X-62.,S*118,450),V(X+62.,S*122,451.4),Brass);
            Slab(M,V(X-62.,S*194,450),V(X+62.,S*198,451.4),Brass);
        }

        // Stepped pelmet and lamps over each open end, and a lit head over each door.
        Block(M,V(S*806,-210,404),V(S*820,210,420),1.5,Cherry);
        Block(M,V(S*808,-76,392),V(S*820,76,404),1.5,Cherry);
        Slab(M,V(S*805,-210,401),V(S*821,-76,404),Brass);
        Slab(M,V(S*805,76,401),V(S*821,210,404),Brass);
        Slab(M,V(S*807,-76,389),V(S*821,76,392),Brass);
        Block(M,V(-180,S*212,402),V(180,S*228,420),1.5,Ivory);
        Slab(M,V(-160,S*214,399.5),V(160,S*226,402),Lamp);
        Slab(M,V(-180,S*228,406),V(180,S*229.6,410),Brass);
    }
    for(int K=-4;K<=4;++K)
    {
        Slab(M,V(K*190.-5.,-208,413),V(K*190.+5.,208,420),Cream);
        Slab(M,V(K*190.-2.,-208,412),V(K*190.+2.,208,413),Brass);
        if(K%2==0)Pendant(M,V(K*190.,0,412));
    }
}

// Facing seats and a lamp-lit table under one window of the sleeper, all of it
// between Y 167 and the wall.
static void Booth(FReefMesh& M,double X0,double X1)
{
    const double Mid=(X0+X1)*.5;
    for(double F:{-1.,1.})
    {
        const double Back=F>0.?X0+3.:X1-3.;
        Block(M,V(Back,170,100),V(Back+F*12.,210,236),2.,Walnut);
        Block(M,V(Back+F*12.,173,152),V(Back+F*20.,208,230),3.,Velvet);
        Block(M,V(Back+F*12.,172,100),V(Back+F*56.,210,136),2.,Walnut);
        Block(M,V(Back+F*11.,168,136),V(Back+F*58.,210,150),3.5,Velvet);
        Bar(M,{V(Back+F*2.,171,235),V(Back+F*2.,167.5,247),V(Back+F*10.,167.5,247),V(Back+F*10.,171,235)},1.2,Brass,5,false);
        Studs(M,V(Back+F*17.,172,118),V(Back+F*52.,172,118),4,V(0,-1,0),1.5,Gilt);
        Slab(M,V(Back,169,226),V(Back+F*12.,170,232),Brass);
    }
    Plate(M,V(Mid,210,174),V(1,0,0),V(0,1,0),{{-34.,0.},{34.,0.},{34.,-22.},{22.,-37.},{-22.,-37.},{-34.,-22.}},0.,4.,Teak,Brass,true);
    Bar(M,{V(Mid,210,138),V(Mid,197,148),V(Mid,186,173)},1.7,Brass,5,false);
    Spin(M,V(Mid,196,178),V::UpVector,{{0.,0.,Brass},{0.,5.,Brass},{1.5,4.,Brass},{2.5,1.3,Brass},{10.,1.3,Brass},
        {10.,7.,Brass},{17.,4.,Lamp},{18.,1.,Gilt},{19.5,0.,Gilt}},8);
}

// A brass luggage rack over the windows of one quarter.
static void Rack(FReefMesh& M)
{
    for(double Y:{182.,192.,202.})Bar(M,{V(216,Y,357),V(784,Y,357)},.8,Brass,4);
    Bar(M,{V(216,172,357),V(784,172,357)},1.5,Brass,5);
    Bar(M,{V(216,172,366),V(784,172,366)},1.1,Gilt,5);
    for(double X:{218.,360.,500.,640.,782.})
        Bar(M,{V(X,211,342),V(X,198,345),V(X,178,353),V(X,172,358),V(X,172,366)},1.5,Brass,5);
}

// The lounge's quarter: a buttoned banquette, a side table with a globe lamp
// and a fluted console that carries bottles and a gramophone.
static void Parlour(FReefMesh& M)
{
    Block(M,V(236,172,100),V(548,210,134),2.,Walnut);
    Slab(M,V(238,171,104),V(546,172,108),Brass);
    for(int K=0;K<4;++K)
    {
        const double X=236.+78.*K;
        Block(M,V(X+1.,168,134),V(X+77.,210,151),4.,Plush);
        Block(M,V(X+1.,197,151),V(X+77.,210,186),3.5,K%2?Plush:Velvet);
        Stud(M,V(X+39.,197,170),V(0,-1,0),2.2,Gilt);
    }
    for(double X:{243.,541.})M.Rod(V(X,171,159),V(X,198,159),8.,Velvet,10);

    Spin(M,V(586,187,100),V::UpVector,{{0.,0.,Brass},{0.,12.,Brass},{2.,11.,Brass},{4.,2.4,Brass},{52.,2.4,Brass},
        {55.,15.,Bronze},{55.,18.,Brass},{58.,18.,Brass},{58.,0.,Teak}},12);
    Spin(M,V(586,187,158),V::UpVector,{{0.,4.5,Gilt},{4.,2.4,Gilt}},8);
    M.Globe(V(586,187,168),V(6.5,6.5,7.5),Lamp,10);

    Block(M,V(624,171,100),V(782,210,190),3.,OpalDeep);
    for(int K=0;K<7;++K)Slab(M,V(634.+K*22.,169.4,112),V(640.+K*22.,171,180),K%2?Cherry:Brass);
    Block(M,V(620,167,190),V(786,210,196),2.,Teak);
    Slab(M,V(620,166.4,191.5),V(786,167,194.5),Brass);
    Bar(M,{V(628,168,116),V(778,168,116)},1.6,Brass,6);
    const FPaint Tints[]={Leaf,Coral,Sky,Saffron};
    for(int K=0;K<4;++K)
        Spin(M,V(640.+K*13.,198,196),V::UpVector,{{0.,0.,Tints[K]},{0.,3.2,Tints[K]},{11.+K%2*3.,3.2,Tints[K]},
            {15.+K%2*3.,1.2,Tints[K]},{20.+K%2*3.,1.2,Tints[K]},{20.+K%2*3.,0.,Gilt}},6);
    Block(M,V(700,176,196),V(730,206,206),2.,Walnut);
    Spin(M,V(715,191,206),V::UpVector,{{0.,10.,Soot},{1.,10.,Soot},{1.,0.,Soot}},12);
    Spin(M,V(722,198,208),V(-.5,-.22,.84),{{0.,1.6,Brass},{12.,2.6,Brass},{22.,7.,Brass},{28.,14.,Gilt},
        {28.,12.6,Gilt},{21.,5.5,Bronze},{12.,1.6,Bronze}},12);
}

// Cars 1 and 3. The sleeper keeps two broad windows a side over its booths and
// the lounge one long window over a banquette, with the drumhead at its tail.
static void Saloon(FReefMesh& M,bool Tail)
{
    const FMark Quarter=Here(M);
    if(Tail)
    {
        Flank(M,{{214.,786.}},Plush);
        Parlour(M);
    }
    else
    {
        Flank(M,{{214.,470.},{530.,786.}},Velvet);
        Booth(M,214.,470.);
        Booth(M,530.,786.);
        Rack(M);
    }
    Mirror(M,Quarter,1);
    Mirror(M,Quarter,0);

    const FPaint Carpet=Tail?OpalDeep:Garnet,Trim=Tail?Cherry:Opal;
    Plinth(M,Trim);
    Treads(M);
    for(double S:{-1.,1.})
        Boards(M,S*180,S*820,-230,{{-160,Teak},{-152,Brass},{152,Carpet},{160,Brass},{230,Teak}});
    Boards(M,-180,180,-230,{{-204,Brass},{-160,Teak},{-152,Brass},{152,Carpet},{160,Brass},{204,Teak},{230,Brass}});
    for(int K=-3;K<=3;++K)
        Plate(M,V(K*216.,0,100),V(1,0,0),V(0,1,0),{{-42.,0.},{0.,27.},{42.,0.},{0.,-27.}},0.,.4,Cream,Cream);
    for(double S:{-1.,1.})
    {
        Slab(M,V(-812,S*118,100),V(812,S*121,100.4),Gilt);
        Valance(M,S,Tail?Garnet:OpalDeep,24.,44.);
        Drawgear(M,S,Garnet,Tail && S<0.?Ruby:Lamp);
        for(double X:{-500.,500.})Crest(M,V(X,S*226,140),V(0,S,0),22.,true);
        for(double End:{-1.,1.})
            Spin(M,V(End*820,S*220,300),V(End,0,0),{{0.,7.,Brass},{3.,7.,Brass},{4.2,5.6,Gilt},{3.,5.,Gilt},
                {3.,0.,Tail && End<0.?Ruby:Lamp}},10);
    }
    Belly(M,Tail?Garnet:OpalDeep);
    Canopy(M,Tail?Cherry:Opal,Tail?Gilt:Cherry);

    if(Tail)
    {
        // The drumhead hangs under the rear pelmet and looks back down the line.
        Spin(M,V(-806,0,364),V(-1,0,0),{{0.,0.,Garnet},{0.,31.,Garnet},{14.,31.,Brass},{14.,26.,Brass}},20);
        Crest(M,V(-820,0,364),V(-1,0,0),25.,true);
        return;
    }
    // Trunks and cases on the racks, no two alike.
    const FPaint Bags[]={Saffron,Sky,Plum,Coral,Leaf,Cherry,Cream,OpalPale};
    int Pick=0;
    for(double SX:{-1.,1.})for(double SY:{-1.,1.})for(int K=0;K<4;++K)
    {
        const double X=SX*(270.+K*142.+(K%2)*18.),Wide=24.+((Pick*7)%5)*5.,Tall=13.+((Pick*5)%4)*4.;
        Trunk(M,V(X,SY*190,358.5),V(Wide,15.,Tall),Bags[Pick%8],Pick%3?Walnut:Cream);
        ++Pick;
    }
}

// One lashed stack on the flat, 330 by 310 and 175 tall about X Centre, Y -35.
// Seven cases fill it exactly, so the top is level at Z 275. F turns it round.
static void Stack(FReefMesh& M,double Centre,double F)
{
    const auto Lo=[&](double A,double B,double Y,double Z){return V(FMath::Min(Centre+F*A,Centre+F*B),Y,Z);};
    const auto Hi=[&](double A,double B,double Y,double Z){return V(FMath::Max(Centre+F*A,Centre+F*B),Y,Z);};
    Crate(M,Lo(-165,5,-190,100),Hi(-165,5,-20,190),Deal,Teak);
    Crate(M,Lo(-165,5,-20,100),Hi(-165,5,120,190),Opal,OpalDeep);
    Trunk(M,V(Centre+F*85.,-125,100),V(78.5,63.5,45),Cherry,Cream,false);
    Trunk(M,V(Centre+F*85.,30,100),V(78.5,88.5,45),Saffron,Walnut,false);
    Trunk(M,V(Centre-F*105.,-35,190),V(58.5,153.5,42.5),Plum,Cream,false);
    Crate(M,Lo(-45,165,-190,190),Hi(-45,165,-40,275),Cream,Walnut);
    Trunk(M,V(Centre+F*60.,40,190),V(103.5,78.5,42.5),Sky,Walnut,false);
    Crest(M,V(Centre+F*60.,-190,232),V(0,-1,0),20.,false);

    // Brass bands over the top, bolted down to the deck on both sides.
    for(double Off:{-105.,60.})
    {
        const double X=Centre+F*Off;
        Slab(M,V(X-4.,-191,275),V(X+4.,121,275.8),Brass);
        Slab(M,V(X-4.,-191.8,104),V(X+4.,-191,275.8),Brass);
        Slab(M,V(X-4.,121,104),V(X+4.,121.8,275.8),Brass);
        for(double Y:{-198.,128.})
        {
            Cut(M,V(X,Y,102.5),V(9,7,2.5),.9,Iron);
            for(double T:{-1.,1.})Stud(M,V(X+T*5.,Y,105),V::UpVector,1.7,Gilt);
        }
    }
    // Angle irons up all four corners.
    for(double SX:{-1.,1.})for(double SY:{-1.,1.})
    {
        const V Edge(Centre+SX*165.,-35.+SY*155.,0);
        Slab(M,Edge+V(SX*.9,0,100),Edge+V(-SX*8.,SY*.9,275.6),Brass);
        Slab(M,Edge+V(0,SY*.9,100),Edge+V(SX*.9,-SY*8.,275.6),Brass);
        Studs(M,Edge+V(-SX*4.,SY*.9,116),Edge+V(-SX*4.,SY*.9,260),4,V(0,SY,0),1.6,Gilt);
        Studs(M,Edge+V(SX*.9,-SY*4.,116),Edge+V(SX*.9,-SY*4.,260),4,V(SX,0,0),1.6,Gilt);
    }
}

// Car 2: a planked flat with a fish-belly frame, stake pockets, a kerb no
// taller than six and a lantern on a stanchion at each corner.
static void Flat(FReefMesh& M)
{
    Plinth(M,Garnet);
    Treads(M);
    for(int K=0;K<20;++K)Boards(M,-820,820,-230.+K*23.,{{-207.+K*23.,K%3==1?Deal:Teak}});
    for(int K=-4;K<=4;++K)Studs(M,V(K*172.,-200,100),V(K*172.,200,100),9,V::UpVector,1.5,Bronze);
    for(double S:{-1.,1.})
    {
        Block(M,V(-900,S*219,100),V(900,S*230,106),1.5,Garnet);
        Slab(M,V(-900,S*222,106),V(900,S*227,106.8),Brass);
        Block(M,V(-900,S*214,56),V(900,S*227,76),2.,OpalDeep);
        for(int K=-6;K<=6;++K)
        {
            Block(M,V(K*138.-10.,S*226,56),V(K*138.+10.,S*230,76),1.,Brass);
            if(K<6)Studs(M,V(K*138.+34.,S*227,66),V(K*138.+104.,S*227,66),3,V(0,S,0),1.7,Gilt);
        }
        Plate(M,V(0,S*64,0),V(1,0,0),V(0,0,1),{{-400.,76.},{400.,76.},{240.,30.},{-240.,30.}},-5.,5.,Iron,Bronze,true);
        for(double X:{-160.,0.,160.})M.Hoop(V(X,S*64,52),12.,6.2,Brass,12,4,Aim(V(0,1,0)));
        Drawgear(M,S,Garnet,Lamp);
        for(double X:{-330.,-110.,110.,330.})
        {
            Slab(M,V(X-9.,S*196-3.,100),V(X+9.,S*196+3.,100.8),Iron);
            M.Hoop(V(X,S*196,101.4),7.,1.2,Steel,10,4);
        }
        for(double End:{-1.,1.})
            Spin(M,V(End*884,S*211,100),V::UpVector,{{0.,6.,Bronze},{3.,6.,Bronze},{6.,2.6,Brass},{136.,2.2,Brass},
                {138.,5.,Gilt},{140.,5.,Gilt},{140.,4.,Gilt},{156.,6.,Lamp},{156.,7.6,Brass},{158.,7.6,Brass},
                {165.,1.4,Gilt},{169.,1.4,Gilt},{169.,0.,Gilt}},8);
    }
    for(int K=0;K<3;++K)M.Hoop(V(-262,172,102.5+K*4.4),20.-K*1.5,2.5,Cream,14,5);
    Belly(M,Garnet);
    Stack(M,580.,1.);
    Stack(M,-580.,-1.);
}

// Car 0. A closed body in enamel bands with the front corners rounded, a
// wrapped windscreen, the Last Lantern for a head lamp and three brass
// feathers swept back along each flank. Nothing stands on the walkable roof:
// the fins ride the cornice outside Y 220 and the lantern cap is ahead of X 820.
static void Engine(FReefMesh& M)
{
    struct FBand{double Z0,Z1;FPaint Coat;};
    const FBand Bands[]={{100,118,Garnet},{118,236,Opal},{236,244,Brass},{244,270,Cherry},{270,278,Brass},
        {278,350,Opal},{350,356,Brass},{356,420,Ivory},{420,428,Brass},{428,446,Ivory}};
    const V Up=V::UpVector;
    for(const FBand& Band:Bands)
    {
        for(double S:{-1.,1.})
        {
            const double A0=S>0.?0.:-UE_DOUBLE_HALF_PI;
            Facet(M,V(-820,S*220,Band.Z0),V(756,S*220,Band.Z0),V(756,S*220,Band.Z1),V(-820,S*220,Band.Z1),Band.Coat,V(0,S,0));
            M.Lathe(V(756,S*156,0),Band.Z0,Band.Z1,64.,64.,Band.Coat,8,A0,A0+UE_DOUBLE_HALF_PI);
        }
        Facet(M,V(820,-156,Band.Z0),V(820,156,Band.Z0),V(820,156,Band.Z1),V(820,-156,Band.Z1),Band.Coat,V(1,0,0));
        Facet(M,V(-820,-220,Band.Z0),V(-820,220,Band.Z0),V(-820,220,Band.Z1),V(-820,-220,Band.Z1),Band.Coat,V(-1,0,0));
    }

    // Roof, chamfered four deep all round and level at 450.
    Facet(M,V(-816,-216,450),V(756,-216,450),V(756,216,450),V(-816,216,450),Ivory,Up);
    Facet(M,V(756,-156,450),V(816,-156,450),V(816,156,450),V(756,156,450),Ivory,Up);
    Facet(M,V(820,-156,446),V(820,156,446),V(816,156,450),V(816,-156,450),Ivory,V(1,0,1));
    Facet(M,V(-820,-220,446),V(-820,220,446),V(-816,216,450),V(-816,-216,450),Ivory,V(-1,0,1));
    Slab(M,V(-770,-120,450),V(600,120,450.8),Opal);
    Slab(M,V(-790,-4,450.8),V(700,4,451.8),Brass);
    for(int K=-3;K<=2;++K)Slab(M,V(K*240.-1.5,-212,450),V(K*240.+1.5,212,451),Bronze);
    for(double X:{-520.,-140.,240.})
    {
        // A flush fan under a brass ring and a twelve-armed guard.
        Spin(M,V(X,0,450.8),Up,{{0.,62.,Brass},{1.4,62.,Brass},{1.4,56.,Brass},{.3,56.,Soot},{.3,0.,Soot}},20);
        for(int K=0;K<6;++K)M.Box(V(X,0,451.7),V(55,2.6,.5),Steel,FQuat(Up,K*UE_DOUBLE_PI/6.));
        Spin(M,V(X,0,451.),Up,{{0.,10.,Brass},{1.6,10.,Brass},{1.6,0.,Gilt}},12);
    }
    for(double X:{640.,700.,760.})for(double S:{-1.,1.})
        Plate(M,V(X,0,450),V(1,0,0),V(0,1,0),{{34.,0.},{-12.,S*74.},{-38.,S*74.},{8.,0.}},0.,.8,Cherry,Cherry);

    // Windscreen: a dark band across the nose that follows both corners round.
    Slab(M,V(820,-152,362),V(821,152,414),Glass);
    Slab(M,V(820,-154,358),V(822,154,362),Brass);
    Slab(M,V(820,-154,414),V(822,154,418),Brass);
    for(double Y:{-152.,-76.,76.,152.})Slab(M,V(820,Y-2.5,358),V(822.5,Y+2.5,418),Brass);

    for(double S:{-1.,1.})
    {
        const double A0=S>0.?0.:-UE_DOUBLE_HALF_PI,A1=A0+UE_DOUBLE_HALF_PI;
        const V Away(0,S,0),Aft(-S,0,0);
        Facet(M,V(-820,S*220,446),V(756,S*220,446),V(756,S*216,450),V(-816,S*216,450),Ivory,V(0,S,1));
        M.Lathe(V(756,S*156,0),446,450,64.,60.,Ivory,8,A0,A1);
        M.Lathe(V(756,S*156,450),0,0,60.,0.,Ivory,8,A0,A1);
        M.Lathe(V(756,S*156,0),362,414,64.6,64.6,Glass,8,A0,A1);
        M.Lathe(V(756,S*156,0),358,362,65.6,65.6,Brass,8,A0,A1);
        M.Lathe(V(756,S*156,0),414,418,65.6,65.6,Brass,8,A0,A1);
        Slab(M,V(600,S*220,362),V(756,S*221,414),Glass);
        Slab(M,V(596,S*220,358),V(756,S*222,362),Brass);
        Slab(M,V(596,S*220,414),V(756,S*222,418),Brass);
        for(double X:{598.,678.})Slab(M,V(X-2.5,S*220,358),V(X+2.5,S*222.5,418),Brass);

        // Portholes down the ivory band.
        for(int K=0;K<8;++K)
        {
            const V At(480.-K*160.,S*220,388);
            M.Hoop(At+Away*.6,18.,2.6,Brass,14,4,Aim(Away));
            M.Lathe(At+Away*1.,0,0,17.,0.,Glass,14,0.,Tau,Aim(Away));
            Slab(M,At+V(-9,S*1.,6),At+V(5,S*1.5,9),Glint);
            for(int J=0;J<4;++J)Stud(M,At+V(23.*cos(J*UE_DOUBLE_HALF_PI+.785),S*.2,23.*sin(J*UE_DOUBLE_HALF_PI+.785)),Away,1.6,Gilt);
        }

        // Louvre banks between stepped pilasters, under a brass handrail.
        for(double X:{-600.,-300.,0.,300.})
        {
            Slab(M,V(X-80.,S*220,146),V(X+80.,S*220.8,214),Soot);
            for(int K=0;K<6;++K)M.Box(V(X,S*222.6,153.+K*11.),V(78,2.4,1.5),Brass,FQuat(V(1,0,0),S*.55));
            Slab(M,V(X-84.,S*220,142),V(X+84.,S*223,146),Brass);
            Slab(M,V(X-84.,S*220,214),V(X+84.,S*223,218),Brass);
            for(double T:{-1.,1.})Slab(M,V(X+T*80.,S*220,146),V(X+T*84.,S*223,214),Brass);
            Block(M,V(X+138.,S*219,118),V(X+162.,S*224,236),1.5,OpalDeep);
            Block(M,V(X+144.,S*223,126),V(X+156.,S*226.5,228),1.2,Cherry);
            Slab(M,V(X+148.5,S*226.5,132),V(X+151.5,S*227.5,222),Gilt);
        }
        Studs(M,V(-800,S*220,124),V(740,S*220,124),40,Away,1.8,Brass);
        Studs(M,V(-800,S*220,230),V(740,S*220,230),40,Away,1.8,Brass);
        Studs(M,V(-800,S*220,353),V(580,S*220,353),36,Away,1.6,Gilt);
        Bar(M,{V(-790,S*220,336),V(-784,S*226,340),V(360,S*226,340),V(366,S*220,336)},1.7,Brass,6,false);
        for(int K=0;K<9;++K)
            Spin(M,V(-760.+K*138.,S*220,340),Away,{{0.,3.4,Bronze},{1.5,3.4,Bronze},{2.5,1.5,Brass},{6.,1.5,Brass}},6);

        // The wing: three feathers from behind the crest, rising as they run aft.
        const auto Feather=[&](double Z0,double Z1,double X1,double Z2,double X2,double Z3,const FPaint& Coat)
        {
            Plate(M,V(0,S*220,0),Aft,Up,{{-S*690.,Z0},{-S*690.,Z1},{-S*X1,Z2},{-S*X2,Z3}},0.,2.6,Coat,Bronze);
        };
        Feather(262,282,-770,318,-705,296,Gilt);
        Feather(282,300,-560,352,-500,330,Brass);
        Feather(300,314,-300,360,-250,342,Gilt);
        Crest(M,V(690,S*220,290),Away,30.,false);

        // Cornice and raked fins along the roof edge, clear of the walkable top.
        Block(M,V(-820,S*218,438),V(752,S*229,450),2.,Brass);
        for(int K=0;K<5;++K)
        {
            const double X=600.-K*300.;
            Plate(M,V(0,S*221.5,0),Aft,Up,{{-S*X,450.},{-S*(X-70.),476.},{-S*(X-250.),464.},{-S*(X-215.),450.}},0.,6.,K%2?Cherry:Gilt,Brass,true);
        }

        // Stepped shoulders on the front ledge with a marker lamp in each.
        Block(M,V(820,S*50,100),V(870,S*150,148),3.,OpalDeep);
        Block(M,V(820,S*50,148),V(846,S*138,196),3.,Opal);
        Slab(M,V(820,S*50,196),V(834,S*126,200),Brass);
        Spin(M,V(870,S*104,124),V(1,0,0),{{0.,12.,Brass},{4.,12.,Brass},{6.,9.5,Gilt},{4.,8.5,Gilt},{4.,0.,Glare}},12);
        Plate(M,V(820,0,0),V(0,1,0),Up,{{S*34.,396.},{S*150.,436.},{S*140.,410.},{S*34.,372.}},1.,4.,Gilt,Bronze);
        Plate(M,V(820,0,0),V(0,1,0),Up,{{S*34.,380.},{S*128.,398.},{S*118.,376.},{S*34.,360.}},1.,3.4,Brass,Bronze);

        // Tail lamps and rungs up the back.
        Spin(M,V(-820,S*176,398),V(-1,0,0),{{0.,10.,Brass},{4.,10.,Brass},{5.5,8.,Gilt},{4.,7.,Gilt},{4.,0.,Ruby}},12);
        for(int K=0;K<8;++K)
        {
            const double Z=138.+K*40.;
            Bar(M,{V(-820,S*126,Z),V(-829,S*126,Z),V(-829,S*166,Z),V(-820,S*166,Z)},1.6,Brass,5,false);
        }
        Valance(M,S,Garnet,24.,44.);
    }

    // Stepped piers at both ends. The front one carries the head lamp, a lens
    // 54 across under a turned lantern cap that tops out at Z 466.
    Block(M,V(820,-50,100),V(862,50,300),4.,Cherry);
    Block(M,V(820,-38,300),V(848,38,352),3.,Cherry);
    Slab(M,V(862,-3,112),V(864,3,290),Brass);
    for(double Z:{160.,230.})Slab(M,V(820,-52,Z),V(863.5,52,Z+3.),Brass);
    Spin(M,V(820,0,392),V(1,0,0),{{0.,36.,Brass},{18.,36.,Brass},{24.,31.,Gilt},{19.,27.,Gilt},{19.,0.,Glare}},24);
    M.Hoop(V(839.6,0,392),15.,1.5,Brass,16,4,Aim(V(1,0,0)));
    for(int K=0;K<8;++K)
        Stud(M,V(840.6,33.5*cos(K*UE_DOUBLE_PI/4.),392.+33.5*sin(K*UE_DOUBLE_PI/4.)),V(1,0,0),1.8,Bronze);
    Spin(M,V(832,0,428),Up,{{0.,0.,Brass},{0.,24.,Brass},{4.,24.,Brass},{16.,8.,Gilt},{22.,8.,Gilt},{26.,3.,Brass},
        {34.,3.,Brass},{38.,0.,Gilt}},10);
    Block(M,V(-856,-60,100),V(-820,60,262),4.,Cherry);
    Block(M,V(-842,-46,262),V(-820,46,340),3.,Cherry);
    Slab(M,V(-858,-3,112),V(-856,3,252),Brass);
    Crest(M,V(-842,0,300),V(-1,0,0),24.,false);

    // The pilot: four raked blades about a brass prow, ten clear of the rails.
    Block(M,V(820,-210,30),V(842,210,76),3.,Garnet);
    for(int K=0;K<4;++K)
    {
        const double Tip=899.-K*8.,Z=10.+K*16.;
        for(double S:{-1.,1.})
            Plate(M,V::ZeroVector,V(1,0,0),V(0,1,0),{{Tip,0.},{Tip-62.,S*208.},{Tip-80.,S*208.},{Tip-18.,0.}},Z,Z+11.,K%2?Brass:Cherry,Bronze,true);
    }
    Plate(M,V::ZeroVector,V(1,0,0),Up,{{899.,8.},{899.,24.},{872.,76.},{858.,76.},{884.,8.}},-3.,3.,Brass,Gilt,true);

    // The deck shows as a ledge down both flanks and outside the rounded corners.
    Plinth(M,Garnet);
    Treads(M);
    Boards(M,-820,820,-230,{{230,Bronze}});
    Belly(M,Garnet);
    Drawgear(M,-1.,Garnet,Ruby);
}

// One wheel about the middle of its tread, the flange toward the middle of the
// car. A steel tyre on a dished cherry centre with eight gilt petals.
static void Wheel(FReefMesh& M,V At,double Out)
{
    const V Axis(0,Out,0);
    Spin(M,At,Axis,{{-11.5,0.,Iron},{-11.5,36.5,Iron},{-7.,36.5,Steel},{-5.,34.,Steel},{7.,33.2,Steel},{7.,29.,Steel},
        {4.5,27.,Cherry},{4.5,13.,Cherry},{8.,10.,Brass},{11.,10.,Brass},{12.5,6.,Gilt},{12.5,0.,Gilt}},20);
    for(int K=0;K<8;++K)
    {
        const FQuat Turn(V(0,1,0),K*UE_DOUBLE_PI/4.),Between(V(0,1,0),(K+.5)*UE_DOUBLE_PI/4.);
        M.Box(At+Axis*5.+Turn.RotateVector(V(19.5,0,0)),V(6.5,.9,2.3),Gilt,Turn);
        Stud(M,At+Axis*4.5+Between.RotateVector(V(23.5,0,0)),Axis,1.5,Brass);
    }
}
}

void Coach(Reef::FReefMesh& M,int Index)
{
    if(Index==0)Brasswork::Engine(M);
    else if(Index==2)Brasswork::Flat(M);
    else Brasswork::Saloon(M,Index==3);
}

void RunningGear(Reef::FReefMesh& M)
{
    using namespace Brasswork;
    const V Up=V::UpVector;
    for(double X:{-88.,88.})
    {
        const double Fore=X>0.?1.:-1.;
        for(double S:{-1.,1.})
        {
            const V Away(0,S,0);
            Wheel(M,V(X,S*138,34),S);

            // Axlebox between cherry horns, under a four-leaf spring.
            Cut(M,V(X,S*163,34),V(15,9,15),3.,Iron);
            Spin(M,V(X,S*172,34),Away,{{0.,10.,Brass},{2.5,10.,Brass},{4.,7.,Gilt},{4.,0.,Gilt}},12);
            for(int K=0;K<4;++K)
                Stud(M,V(X+11.*cos(K*UE_DOUBLE_HALF_PI+.785),S*172,34.+11.*sin(K*UE_DOUBLE_HALF_PI+.785)),Away,1.4,Bronze);
            for(int K=0;K<4;++K)
                Slab(M,V(X-44.+K*9.,S*157,49.+K*2.6),V(X+44.-K*9.,S*169,51.6+K*2.6),K%2?Steel:Iron);
            Slab(M,V(X-5.,S*156,48),V(X+5.,S*170,60.5),Brass);
            for(double T:{-1.,1.})Block(M,V(X+T*17.,S*156,22),V(X+T*23.,S*170,62),1.2,Cherry);

            // Brake block with its hanger, and a raked guard iron ahead of the tread.
            Cut(M,V(X+Fore*38.5,S*138,36),V(3,6,13),1.2,Bronze);
            Bar(M,{V(X+Fore*40.,S*138,47),V(X+Fore*45.,S*138,66)},1.6,Iron,5,false);
            Bar(M,{V(X+Fore*30.,S*160,62),V(X+Fore*52.,S*160,40),V(X+Fore*50.,S*146,9)},2.,Brass,5);
        }
        // Axle, gear case and a motor slung toward the pivot.
        Pipe(M,V(X,-128,34),V(X,128,34),7.,Steel,12);
        M.Drum(V(X,58,34),15.,12.,Iron,14,Aim(V(0,1,0)));
        M.Drum(V(X-Fore*30.,0,40),19.,98.,OpalDeep,14,Aim(V(0,1,0)));
        for(double Y:{-40.,40.})
            Spin(M,V(X-Fore*30.,Y,40),V(0,1,0),{{-2.5,19.,Brass},{-2.5,20.4,Brass},{2.5,20.4,Brass},{2.5,19.,Brass}},14);
        Pipe(M,V(X-Fore*36.,-158,66),V(X-Fore*36.,158,66),4.5,Iron,8);
    }
    for(double S:{-1.,1.})
    {
        // Swan-neck side frame: high over each axlebox, low under the bolster.
        for(double T:{-1.,1.})
        {
            Block(M,V(T*52.,S*157,61),V(T*140.,S*170,72),2.5,Cherry);
            Plate(M,V(0,S*163.5,0),V(1,0,0),Up,{{T*28.,24.},{T*44.,24.},{T*66.,63.},{T*50.,63.}},-6.5,6.5,Cherry,Cherry,true);
            Slab(M,V(T*58.,S*170,65),V(T*134.,S*171,68),Brass);
            Studs(M,V(T*62.,S*170,70),V(T*130.,S*170,70),5,V(0,S,0),1.4,Gilt);
            Spin(M,V(T*140.,S*163.5,66.5),V(T,0,0),{{0.,4.2,Brass},{2.,4.2,Brass},{2.,3.,Brass},{2.6,0.,Ember}},8);
        }
        Block(M,V(-34,S*156,24),V(34,S*171,36),2.5,Cherry);
        Slab(M,V(-30,S*171,28),V(30,S*172,32),Brass);
        for(double X:{-17.,17.})
        {
            FRun Coil;
            for(int J=0;J<=24;++J)
            {
                const double A=Tau*4.*J/24.;
                Coil.Add(V(X+7.*cos(A),S*163.5+7.*sin(A),36.+16.*J/24.));
            }
            Bar(M,Coil,1.5,Steel,4,false);
            Pipe(M,V(X,S*163.5,36),V(X,S*163.5,52),3.,Iron,6);
        }
        Cut(M,V(0,S*100,69),V(12,8,3),1.,Brass);
        Slab(M,V(-16,S*172,55),V(16,S*173,63),Brass);
    }
    // Bolster on its springs, and the pivot bowl that meets the car at Z 75.
    Block(M,V(-22,-172,52),V(22,172,66),3.,Iron);
    Spin(M,V(0,0,66),Up,{{0.,30.,Brass},{3.,30.,Brass},{5.,24.,Gilt},{9.,24.,Iron},{9.,0.,Iron}},16);
}

void Pylon(Reef::FReefMesh& M,double Height)
{
    using namespace Brasswork;
    // Drawn for piers of 440 and taller. A shorter one is built at 440.
    const V Up=V::UpVector;
    const double Top=FMath::Max(Height,440.),Neck=Top-300.,Foot=Neck+20.,Head=Top-40.;

    // Stepped eight-sided footing, a tapered shaft in two brass collars and a
    // flared capital that wears eight gilt points for a crown.
    Spin(M,V::ZeroVector,Up,{{0.,118.,Cream},{24.,118.,Cream},{32.,104.,Cream},{32.,92.,Cream},{52.,92.,Ivory},
        {60.,66.,Ivory},{68.,66.,Brass},{72.,60.,Brass},{Neck-40.,46.,Ivory},{Neck-40.,52.,Brass},{Neck-28.,52.,Brass},
        {Neck-24.,46.,Gilt},{Neck,46.,Ivory},{Neck+26.,58.,Cream},{Neck+26.,70.,Brass},{Neck+34.,70.,Brass},
        {Neck+40.,58.,Gilt},{Neck+40.,0.,Gilt}},8);
    for(int K=0;K<8;++K)
    {
        const double A=(K+.5)*UE_DOUBLE_PI/4.;
        Spin(M,V(63.*cos(A),63.*sin(A),Neck+36.),Up,{{0.,6.,Gilt},{20.,0.,Gilt}},4);
    }
    Block(M,V(-44,-44,Neck+36.),V(44,44,Top-28.),3.,Ivory);

    // Four arched haunches: 300 along the line under the girder and 235 across it.
    const auto Rib=[&](V Dir,double Reach)
    {
        const V Side=Dir^Up;
        const auto Curve=[&](int J)
        {
            const double A=UE_DOUBLE_HALF_PI*J/6.;
            return Dir*(40.+(Reach-40.)*(1.-cos(A)))+Up*(Foot+(Head-Foot)*sin(A));
        };
        for(int J=0;J<6;++J)
        {
            const V P0=Curve(J),P1=Curve(J+1);
            const V Q0=Dir*(P0|Dir)+Up*(Head+12.),Q1=Dir*(P1|Dir)+Up*(Head+12.);
            Facet(M,P0-Side*20.,P1-Side*20.,P1+Side*20.,P0+Side*20.,Cream,Dir-Up);
            Facet(M,P0+Side*20.,P1+Side*20.,Q1+Side*20.,Q0+Side*20.,Ivory,Side);
            Facet(M,P0-Side*20.,P1-Side*20.,Q1-Side*20.,Q0-Side*20.,Ivory,-Side);
        }
    };
    for(double S:{-1.,1.})
    {
        Rib(V(S,0,0),300.);
        Rib(V(0,S,0),235.);
        Slab(M,V(S*304,-22,Top-36.),V(S*306,22,Top-16.),Brass);
        Slab(M,V(S*70,-235,Top-9.),V(S*71.5,235,Top-3.),Brass);

        // A lantern hung under each end of the crosshead.
        Spin(M,V(0,S*205,Top-40.),V(0,0,-1),{{0.,2.,Brass},{10.,2.,Brass},{10.,7.,Brass},{12.,7.,Brass},{12.,5.5,Brass},
            {30.,8.,Lamp},{30.,9.5,Brass},{32.,9.5,Brass},{40.,0.,Gilt}},6);
    }
    Block(M,V(-304,-26,Top-40.),V(304,26,Top-12.),3.,Cream);
    Block(M,V(-26,-235,Top-40.),V(26,235,Top-12.),3.,Cream);
    Block(M,V(-70,-235,Top-12.),V(70,235,Top),2.5,Ivory);
}

#include "NightExpressFrost.inl"
}
