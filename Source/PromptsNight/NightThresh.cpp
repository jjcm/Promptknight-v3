#include "NightLandscape.h"
#include <initializer_list>
#include "Math/RandomStream.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// The flour mill and granary bakery of the Goldwind Downs.
//
// Plan, in local centimetres. The street is at +X. Facing the front, +Y is on the left.
//
//   X -100..500   the stone mill, Y -470..430. Its roof is the patio, open to the sky
//   X -760..-130  the honey farmhouse, Y -390..390. Bakehouse below, granary above
//   (380,850)     the silo, 370 round. A lookout wraps it, 185 wide
//   Y -700..-470  the street stair, from (740,-585) to a landing beside the patio
//
//   ground  mill room, bakehouse
//   312     patio and granary loft, joined by a door 230 wide under the flared gable
//   540     lookout, up a second open stair from the patio
//
// The ways in on the ground are the street arch, a loading door on the silo side, the yard
// door behind and the door between the two rooms. The shop window is a real opening.
//
// Every slab names the walls and posts that touch its underside, and falls with the last of
// them. Panels, colliders, supports, sockets and walks never depend on whether this process
// can draw. Only art is skipped on a headless host. All three editions have the same panels in
// the same order, and the same plan. They differ in their colours, their joinery and the cap of
// the silo, which is the one place where the colliders follow the edition.
namespace ShoalArt
{
// The hook. Shared code calls this once for each of the three plots.
void Thresh(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);

namespace ThreshArt
{
using Reef::V;
using Reef::FPaint;
using FMesh=Reef::FReefMesh;
using EPart=ENightPart;
using Q=FQuat;
using V2=FVector2D;

constexpr double Pi=UE_DOUBLE_PI,Tau=UE_DOUBLE_TWO_PI,Quarter=UE_DOUBLE_HALF_PI;
constexpr double Joist=290.;                // top of the ground floor walls
constexpr double Deck=312.;                 // finished height of the patio and the granary
constexpr double Perch=540.;                // finished height of the lookout
constexpr double Lintel=262.;               // head of every way through on the ground
constexpr double Apex=909.5,Steep=1.15;     // underside of the roof at the ridge, and its fall
constexpr double Kink=330.,Skirt=.49;       // where it flares, and its fall from there on
constexpr double Core=185.,Brim=370.;       // silo and lookout, from the axis to a flat
const V Silo(380,850,0);

// The underside of the roof above a place this far from the ridge.
double Under(double Y)
{
    const double Off=FMath::Abs(Y);
    return Off<Kink?Apex-Steep*Off:Apex-Steep*Kink-Skirt*(Off-Kink);
}

// ---- Three liveries -------------------------------------------------------------------

struct FDye
{
    uint32 Plaster,Shade,Stone,Pale,Dark,Beam,Trim,Board,Roof,RoofPale,RoofDeep,Mark;
    uint32 Leaf,Deep,Cloth,Stave,Band,Petal,Lamp;
};
constexpr FDye Dyes[3]=
{
    // Poppy tiles and teal joinery.
    {0xf8cf80,0xdf9b46,0xab9eac,0xd8cbc6,0x7c7089,0x54303c,0x8f4f3f,0xdd9748,0xd8462f,0xf0714a,0xa02b32,0xffe4b0,
     0x1f918c,0x135f69,0xe24a3b,0xf9e4b8,0x23938c,0xf45a4c,0xff7a3c},
    // Cornflower tiles and coral joinery.
    {0xffe19c,0xedb35a,0xc3b098,0xe6d6b8,0x8a7a80,0x43304c,0x7b5470,0xe0a052,0x3f70d2,0x6f9eec,0x2a4a9e,0xffedc0,
     0xf0674f,0xb23f42,0x3c78d8,0xf6eeda,0xee6a52,0x7fa9f6,0xffa03c},
    // Sage tiles and violet joinery.
    {0xf9b87e,0xdf8a4e,0x94a4b8,0xc2ced8,0x65718c,0x552a4c,0x8a4a62,0xd98c4c,0x2a9b87,0x5fc6a4,0x1a6a69,0xffd970,
     0x7f58bc,0x4f3080,0xf3b23e,0xffe8c4,0x7a53b4,0xff9ec2,0xff6b4a}
};

struct FPalette
{
    const FPaint Plaster,Shade,Stone,Pale,Dark,Beam,Trim,Board,Roof,RoofPale,RoofDeep,Mark;
    const FPaint Leaf,Deep,Cloth,Stave,Band,Petal;
    const uint32 Lamp;
    explicit FPalette(const FDye& D)
        :Plaster(D.Plaster,.84f),Shade(D.Shade,.84f),Stone(D.Stone,.9f),Pale(D.Pale,.88f),Dark(D.Dark,.92f)
        ,Beam(D.Beam,.72f),Trim(D.Trim,.74f),Board(D.Board,.78f)
        ,Roof(D.Roof,.6f),RoofPale(D.RoofPale,.58f),RoofDeep(D.RoofDeep,.66f),Mark(D.Mark,.62f)
        ,Leaf(D.Leaf,.56f),Deep(D.Deep,.6f),Cloth(D.Cloth,.86f),Stave(D.Stave,.74f),Band(D.Band,.5f)
        ,Petal(D.Petal,.7f),Lamp(D.Lamp){}
};

const FPaint Amber(0xffb74e,.34f,.1f,.78f),Ember(0xff6f24,.6f,0.f,2.f);
const FPaint Iron(0x3c3650,.42f,.56f),Gilt(0xf8bf4a,.32f,.5f,.14f),Soot(0x2b2136,.9f);
const FPaint Flour(0xfff4dd,.9f),Linen(0xeed9ac,.92f),Hemp(0xc9995a,.92f),Grain(0xf6b532,.82f);
const FPaint Crust(0xc8742f,.74f),Toast(0xe79c48,.74f),Glaze(0x8f4526,.6f);
const FPaint Green(0x5d9a4a,.84f),Olive(0x3f7a50,.86f);
const FPaint Honey(0xeeb765,.76f),Amberwood(0xdc9c4e,.78f);     // deck boards

// ---- Surfaces. These all take world points ---------------------------------------------

// Four corners, in order, of one flat face. Toward tells which side of it shows.
void Facet(FMesh& Mesh,V P0,V P1,V P2,V P3,const FPaint& Hue,V Toward)
{
    V Out=((P2-P0)^(P3-P1)).GetSafeNormal();
    const bool Turned=(Out|Toward)<0.;
    if(Turned)Out=-Out;
    const int K=Mesh.P.Num();
    for(const V& Spot:{P0,P1,P2,P3})Mesh.Vertex(Spot,Out,Hue);
    if(Turned){Mesh.Tri(K,K+1,K+2);Mesh.Tri(K,K+2,K+3);}
    else {Mesh.Tri(K,K+2,K+1);Mesh.Tri(K,K+3,K+2);}
}
void Shard(FMesh& Mesh,V P0,V P1,V P2,const FPaint& Hue,V Toward)
{
    V Out=((P1-P0)^(P2-P0)).GetSafeNormal();
    const bool Turned=(Out|Toward)<0.;
    if(Turned)Out=-Out;
    const int K=Mesh.P.Num();
    for(const V& Spot:{P0,P1,P2})Mesh.Vertex(Spot,Out,Hue);
    if(Turned)Mesh.Tri(K,K+1,K+2);
    else Mesh.Tri(K,K+2,K+1);
}

// A board cut to an outline that can be seen whole from its middle. Lift is its thickness. Crest
// raises the middle of each face, which cuts a star into ridged rays.
void Plate(FMesh& Mesh,TConstArrayView<V> Outline,V Lift,const FPaint& Hue,const FPaint& Edge,bool Both,double Crest=0.)
{
    const int Count=Outline.Num();
    V Middle=V::ZeroVector;
    for(const V& Spot:Outline)Middle+=Spot;
    Middle/=double(Count);
    const V Out=Lift.GetSafeNormal(),Peak=Out*Crest;
    for(int I=0;I<Count;++I)
    {
        const V From=Outline[I],To=Outline[(I+1)%Count];
        Shard(Mesh,Middle+Lift+Peak,From+Lift,To+Lift,Hue,Out);
        if(Both)Shard(Mesh,Middle-Peak,From,To,Hue,-Out);
        Facet(Mesh,From,To,To+Lift,From+Lift,Edge,(From+To)*.5-Middle);
    }
}
// A flat disc, or part of one, that looks out along its own axis.
void Fan(FMesh& Mesh,V Heart,double R,const FPaint& Hue,int Steps,double From,double To,Q Lie)
{
    const int First=Mesh.P.Num(),Rim=To-From>Tau-.01?Steps:Steps+1;
    const V Out=Lie.GetAxisZ();
    for(int J=0;J<Rim;++J)
    {
        const double A=FMath::Lerp(From,To,double(J)/Steps);
        Mesh.Vertex(Heart+Lie.RotateVector(V(cos(A),sin(A),0)*R),Out,Hue);
    }
    Mesh.Vertex(Heart,Out,Hue);
    for(int J=0;J<Steps;++J)Mesh.Tri(First+J,First+Rim,First+(J+1)%Rim);
}

// Eight facets. It serves for studs, finials, painted diamonds and salt.
void Gem(FMesh& Mesh,V Heart,V Half,const FPaint& Hue,Q Pose=Q::Identity)
{
    const V Long=Pose.GetAxisX()*Half.X,Wide=Pose.GetAxisY()*Half.Y,High=Pose.GetAxisZ()*Half.Z;
    for(int K=0;K<8;++K)
    {
        const V A=Long*(K&1?1.:-1.),B=Wide*(K&2?1.:-1.),D=High*(K&4?1.:-1.);
        Shard(Mesh,Heart+A,Heart+B,Heart+D,Hue,A+B+D);
    }
}

// The same paint in more or in less light, and one paint on its way to another.
FPaint Shaded(FPaint Hue,double Share)
{
    for(float* Each:{&Hue.Color.R,&Hue.Color.G,&Hue.Color.B})*Each*=float(Share);
    return Hue;
}
FPaint Blend(FPaint Hue,const FPaint& Other,double Share)
{
    Hue.Color=FMath::Lerp(Hue.Color,Other.Color,float(Share));
    return Hue;
}
// A number from 0 to 1 that belongs to a place. It takes nothing from the dice.
double Quirk(V Place,int Salt)
{
    return FMath::Frac(43758.5453*sin(.129898*Place.X+.78233*Place.Y+.37719*Place.Z+1.618*Salt));
}
// How many sides go round a ware that people see from as near as a hand reaches. A broad one takes
// more, so that the outline of any of them stays within 4 mm of a true circle.
int SidesFor(double R)
{
    return FMath::Max(10,2*FMath::RoundToInt32(2.1*FMath::Sqrt(R)));
}

// One ring of a turned piece: how far out from the axis, how far along it and its paint.
struct FRing
{
    double Out,Up;
    FPaint Hue;
};
// A turned piece in one skin. Rings listed upward face out, and rings listed downward line a bowl. The
// light runs on round it and from ring to ring, and only the same ring twice running leaves a sharp
// edge. A ring without a radius closes an end. Between two angles it is open at both sides.
void Spin(FMesh& Mesh,V Foot,std::initializer_list<FRing> Outline,int Sides,Q Lie=Q::Identity,double From=0.,double To=Tau)
{
    const FRing* Ring=Outline.begin();
    const int Count=int(Outline.size()),Round=To-From>Tau-.01?Sides:Sides+1;
    // Which way the outline faces from one ring to the next, out and up. A sharp edge has no say.
    auto Slant=[&](int I)
    {
        if(I<0 || I+1>=Count)return V2(0.,0.);
        return V2(Ring[I+1].Up-Ring[I].Up,Ring[I].Out-Ring[I+1].Out).GetSafeNormal();
    };
    int Below=0;
    for(int I=0;I<Count;++I)
    {
        const FRing& Here=Ring[I];
        const V2 Under=Slant(I-1),Face=(Under+Slant(I)).GetSafeNormal();
        const bool Tip=Here.Out<=0.,Open=I>0 && Ring[I-1].Out>0.;
        const int First=Mesh.P.Num();
        for(int J=0;J<(Tip?1:Round);++J)
        {
            const double A=FMath::Lerp(From,To,double(J)/Sides);
            const V Away(cos(A),sin(A),0);
            Mesh.Vertex(Foot+Lie.RotateVector(Away*Here.Out+V(0,0,Here.Up)),
                        Lie.RotateVector(Tip?V(0,0,Face.Y<0.?-1.:1.):Away*Face.X+V(0,0,Face.Y)),Here.Hue);
        }
        for(int J=0;!Under.IsZero() && J<Sides;++J)
        {
            const int Next=(J+1)%Round;
            if(Open)Mesh.Tri(Below+J,Tip?First:First+Next,Below+Next);
            if(!Tip)Mesh.Tri(Open?Below+J:Below,First+J,First+Next);
        }
        Below=First;
    }
}

// A round limb through some points. Girth gives its radius at each of them, and none at an end closes
// it there. The light follows the swelling. Hue gives the paint, by the point and the way it faces.
template<class FGirth,class FHue> void Rope(FMesh& Mesh,TConstArrayView<V> Line,int Sides,FGirth&& Girth,FHue&& Hue)
{
    const int Count=Line.Num();
    const V Start=(Line[1]-Line[0]).GetSafeNormal();
    V Across=FMath::Abs(Start.Z)<.9?V::UpVector:V::ForwardVector;
    int Below=0;
    bool Shut=false;
    for(int I=0;I<Count;++I)
    {
        const int Back=FMath::Max(I-1,0),Fore=FMath::Min(I+1,Count-1);
        const V Reach=Line[Fore]-Line[Back],Run=Reach.GetSafeNormal();
        const double R=Girth(I),Swell=(Girth(Fore)-Girth(Back))/FMath::Max(.1,Reach.Size());
        Across=(Across-Run*(Across|Run)).GetSafeNormal();
        const V Over=Run^Across;
        const bool Tip=R<=0.;
        const int First=Mesh.P.Num();
        for(int J=0;J<(Tip?1:Sides);++J)
        {
            const double A=J*Tau/Sides;
            const V Out=Across*cos(A)+Over*sin(A),Face=Tip?Run*(I?1.:-1.):(Out-Run*Swell).GetSafeNormal();
            Mesh.Vertex(Line[I]+Out*R,Face,Hue(I,Face));
        }
        for(int J=0;I && J<Sides;++J)
        {
            const int Next=(J+1)%Sides;
            if(!Shut)Mesh.Tri(Below+J,Tip?First:First+Next,Below+Next);
            if(!Tip)Mesh.Tri(Shut?Below:Below+J,First+J,First+Next);
        }
        Below=First;
        Shut=Tip;
    }
}
template<class FGirth> void Tube(FMesh& Mesh,TConstArrayView<V> Line,int Sides,const FPaint& Hue,FGirth&& Girth)
{
    Rope(Mesh,Line,Sides,Girth,[&Hue](int,const V&){return Hue;});
}

// Anything soft, in one skin: dough, sacking or straw. Shape gives its places ring by ring, from one
// end to the other, and Tint their paint. The light is shared all over it. Every edge that meets a
// place has the same say there, however short it is, or a long side would flatten the fold beside it.
// A ring drawn together in one place closes an end, and the same ring twice running leaves a sharp
// edge. One that is not Whole stays open down one side.
template<class FShape,class FTint> void Mould(FMesh& Mesh,int Rings,int Sides,bool Whole,FShape&& Shape,FTint&& Tint)
{
    const int Round=Whole?Sides:Sides+1;
    TArray<V,TInlineAllocator<112>> Net;
    for(int I=0;I<Rings;++I)for(int J=0;J<Round;++J)Net.Add(Shape(I,J));
    auto Node=[&](int I,int J){return Net[I*Round+J];};
    auto Drawn=[&](int I){return Node(I,0).Equals(Node(I,Round/2),.01);};
    int Below=0;
    for(int I=0;I<Rings;++I)
    {
        const bool Tip=Drawn(I),Shut=I>0 && Drawn(I-1);
        const bool Sewn=I>0 && !(Node(I,0).Equals(Node(I-1,0),.001) && Node(I,Round/2).Equals(Node(I-1,Round/2),.001));
        const int First=Mesh.P.Num();
        for(int J=0;J<(Tip?1:Round);++J)
        {
            const V Here=Node(I,J);
            V Face=V::ZeroVector;
            if(Tip)
            {
                const int Other=I?I-1:1;
                for(int K=0;K<Sides;++K)
                {
                    const V Near=Node(Other,K)-Here,Far=Node(Other,(K+1)%Round)-Here;
                    Face+=I?Near^Far:Far^Near;
                }
            }
            else
            {
                V Along=V::ZeroVector,Up=V::ZeroVector;
                if(Whole || J+1<Round)Along+=(Node(I,(J+1)%Round)-Here).GetSafeNormal();
                if(Whole || J)Along+=(Here-Node(I,(J+Round-1)%Round)).GetSafeNormal();
                if(I+1<Rings)Up+=(Node(I+1,J)-Here).GetSafeNormal();
                if(I)Up+=(Here-Node(I-1,J)).GetSafeNormal();
                Face=Along^Up;
            }
            Mesh.Vertex(Here,Face.GetSafeNormal(),Tint(I,J));
        }
        for(int J=0;Sewn && J<Sides;++J)
        {
            const int Next=(J+1)%Round;
            if(!Shut)Mesh.Tri(Below+J,Tip?First:First+Next,Below+Next);
            if(!Tip)Mesh.Tri(Shut?Below:Below+J,First+J,First+Next);
        }
        Below=First;
    }
}

// An ear of wheat in the round. It is stout from near its foot on, and its point nods the way of Nod.
// Every ring is set half a side round from the one below it, so the corners stand in rows like grains.
// Two of the four rows are lighter than the others. 16 triangles, or 24 for a Full one.
void Spike(FMesh& Mesh,V Foot,V Tip,V Nod,double Stout,const FPaint& Hue,bool Full=false)
{
    // How far along it a ring is, and how stout the ear is there.
    constexpr double Long[][2]={{0.,0.},{.17,.86},{.42,1.},{.69,.8},{1.,0.}},Short[][2]={{0.,0.},{.28,1.},{.64,.86},{1.,0.}};
    const double (*Ring)[2]=Full?Long:Short;
    const V Run=Tip-Foot,Way=Run.GetSafeNormal(),Lean=(Nod-Way*(Nod|Way)).GetSafeNormal(),Over=Way^Lean;
    Mould(Mesh,Full?5:4,4,true,[&](int I,int J)
    {
        const double Up=Ring[I][0],Out=Stout*Ring[I][1],A=(J-.5*I)*Quarter;
        return Foot+Run*Up+Lean*(.16*Run.Size()*Up*Up+Out*cos(A))+Over*(Out*sin(A));
    },[&](int I,int J){return Shaded(Hue,I?J%2?.84:1.06:.7);});
}

// A blade of leaf that arches from Foot to Tip, with a fold down its middle. Side is half its breadth.
// Lift is how high it arches, and it only has the face that looks that way. 4 triangles.
void Blade(FMesh& Mesh,V Foot,V Tip,V Side,V Lift,const FPaint& Hue,const FPaint& End)
{
    const V Run=(Tip-Foot).GetSafeNormal(),Crown=(Foot+Tip)*.5+Lift;
    if(((Run^Side)|Lift)<0.)Side=-Side;
    const V Out=(Run^Side).GetSafeNormal(),Aside=Side.GetSafeNormal()*.45;
    const int First=Mesh.P.Num();
    Mesh.Vertex(Foot,(Out-Run*.5).GetSafeNormal(),Shaded(Hue,.75));
    Mesh.Vertex(Crown,Out,Shaded(Hue,.85));
    Mesh.Vertex(Crown-Side+Lift*.25,(Out+Aside).GetSafeNormal(),Hue);
    Mesh.Vertex(Crown+Side+Lift*.25,(Out-Aside).GetSafeNormal(),Hue);
    Mesh.Vertex(Tip,(Out+Run*.6).GetSafeNormal(),End);
    Mesh.Tri(First,First+1,First+2);
    Mesh.Tri(First,First+3,First+1);
    Mesh.Tri(First+4,First+2,First+1);
    Mesh.Tri(First+4,First+1,First+3);
}

// A frame on the building. X is out of a wall, Y runs along it and Z is up.
struct FBay
{
    V Base;
    Q Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    FBay(V In,Q Pose):Base(In),Turn(Pose){}
    V At(V Spot) const {return Base+Turn.RotateVector(Spot);}
    FBay Set(V Spot,Q Pose=Q::Identity) const {return FBay(At(Spot),Turn*Pose);}
};

// A whorl of leaves or petals, in one sheet that looks up. Its hem runs from a cleft out to a lip and
// back, once for each of the Parts. A lip comes to a point, or is Broad and round like a petal. The light
// follows the way the sheet falls away from its heart, or is cupped round it. 2 triangles for every
// part, and 3 for a Broad one.
void Whorl(FMesh& Mesh,const FBay& W,int Parts,bool Broad,const FRing& Heart,const FRing& Cleft,const FRing& Lip)
{
    const int Span=Broad?3:2,Round=Parts*Span,First=Mesh.P.Num();
    for(int J=0;J<Round;++J)
    {
        const int Place=J%Span;
        const FRing& Here=Place?Lip:Cleft;
        const double A=(J/Span+(!Place?0.:!Broad?.5:Place==1?.28:.72))*Tau/Parts;
        const V Out(cos(A),sin(A),0);
        Mesh.Vertex(W.At(Out*Here.Out+V(0,0,Here.Up)),W.Turn.RotateVector((Out*(Heart.Up-Here.Up)+V(0,0,Here.Out)).GetSafeNormal()),Here.Hue);
    }
    Mesh.Vertex(W.At(V(0,0,Heart.Up)),W.Turn.GetAxisZ(),Heart.Hue);
    for(int J=0;J<Round;++J)Mesh.Tri(First+J,First+Round,First+(J+1)%Round);
}

// How a baker shaped a loaf: slashed on the slant, split along its crown, cut into a cross or a star, left to
// rise in a ribbed basket, or plaited.
enum class ELoaf : uint8 {Slashed,Split,Crossed,Ribbed,Plaited};

// ---- The builder ----------------------------------------------------------------------

// Panels that something else leans on. In a pair, [0] is the -Y side or the rear, and [1]
// the +Y side or the front. Where there are both, the side comes first.
struct FBones
{
    int Front[2]={},Arch=0,South[2]={},North=0,Party[3]={},Post=0,Rig=0;
    int Rear[2]={},Side[2][2]={},Stack[2]={};
    int Patio[2][2]={},Loft[3]={};
    int Low[2][2]={},Gable[2][2]={},Peak[2]={},Truss[2]={},Roof[2][2]={},Flare[2][2]={},Ridge=0,Lucam=0,Hood=0;
    int Base=0,Drum=0,Crown=0,Cap=0,Leg[4]={},Ring[4]={},Rail[4]={};
    int Ramp=0,Pier=0,Landing=0,Guard=0,Flight[2]={},Plinth=0,Parapet[2]={};
};

struct FMill
{
    FNightBuild Kit;
    const bool Ornate;
    const int Look;         // 0 poppy, 1 cornflower, 2 sage
    const FPalette Tone;
    FRandomStream Dice;     // ornament only
    FBones On;

    FMill(FNightLandscape& Site,V Origin,double Yaw,int Edition)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Look(Livery(Edition)),Tone(Dyes[Livery(Edition)])
        ,Dice(7919+104729*Livery(Edition)){}
    static int Livery(int Edition){return ((Edition%3)+3)%3;}

    void Stone();
    void Bakehouse();
    void Decks();
    void Granary();
    void Roofs();
    void Hoist();
    void Tower();
    void Lookout();
    void Flights();
    void Parapets();
    void Workshop();
    void Terrace();
    void Yard();
    void Signpost();
    void Garlands();
    void Routes();

    // ---- Structure. These run the same on every host ----

    int Part(EPart Type,std::initializer_list<int> Below={},int Strength=0)
    {
        const int Id=Kit.Panel(Type,Strength);
        for(const int Support:Below)Kit.RestOn(Id,Support);
        return Id;
    }
    // Any two opposite corners. Mass can be seen and Hull can't.
    void Mass(int Id,V From,V To,const FPaint& Hue){Kit.Solid(Id,(From+To)*.5,((To-From)*.5).GetAbs(),Hue);}
    void Hull(int Id,V From,V To){Kit.Block(Id,(From+To)*.5,((To-From)*.5).GetAbs());}
    // An upright octagon, made of four crossed boxes. Flat is from its axis to a face.
    void Octagon(int Id,V Foot,double Flat,double Tall)
    {
        for(int K=0;K<4;++K)
            Kit.Block(Id,Foot+V(0,0,Tall*.5),V(Flat,Flat*tan(Pi/8.),Tall*.5),Q(V::UpVector,K*Pi/4.));
    }
    // A floor. The boards finish level with its collider. Across lays them along Y.
    void Boards(int Id,V Low,V High,bool Across,const FPaint& One,const FPaint& Two)
    {
        Hull(Id,Low,High);
        Kit.Box(Id,(Low+High)*.5-V(0,0,2),(High-Low)*.5-V(0,0,2),Tone.Trim);
        if(!Ornate)return;
        const double Span=Across?High.X-Low.X:High.Y-Low.Y;
        const int Count=FMath::Max(2,FMath::RoundToInt32(Span/36.));
        for(int K=0;K<Count;++K)
        {
            V From(Low.X,Low.Y,High.Z-5.),To(High.X,High.Y,High.Z-(K%3==1?.7:0.));
            const double A=Span*K/Count+.6,B=Span*(K+1)/Count-.6;
            if(Across){From.X=Low.X+A;To.X=Low.X+B;}
            else {From.Y=Low.Y+A;To.Y=Low.Y+B;}
            Kit.Box(Id,(From+To)*.5,(To-From)*.5,(K*5+2)%7<3?Two:One);
        }
    }

    // ---- Ornament. All of it is skipped where nothing can be drawn ----

    double Roll(double Least,double Most){return Least+(Most-Least)*Dice.FRand();}
    FBay World(const FBay& F) const {return FBay(Kit.At(F.Base),Kit.Turn(F.Turn));}

    void Dress(int Id,const FBay& F,V From,V To,const FPaint& Hue)
    {
        if(Ornate)Kit.Box(Id,F.At((From+To)*.5),((To-From)*.5).GetAbs(),Hue,F.Turn);
    }
    // A strip of wood on a wall between two marks, each (along, up). In and Out are how far
    // its back and its front stand off the wall.
    void Lath(int Id,const FBay& F,V2 From,V2 To,double Broad,double In,double Out,const FPaint& Hue)
    {
        if(!Ornate)return;
        const V2 Run=To-From,Mid=(From+To)*.5;
        Kit.Box(Id,F.At(V((In+Out)*.5,Mid.X,Mid.Y)),V((Out-In)*.5,Run.Size()*.5,Broad*.5),Hue,
                F.Turn*Q(V::ForwardVector,atan2(Run.Y,Run.X)));
    }
    // A squared timber between any two points.
    void Spar(int Id,V From,V To,double Broad,double Deep,const FPaint& Hue)
    {
        if(!Ornate)return;
        const V Run=(To-From).GetSafeNormal();
        const V Sky=FMath::Abs(Run.Z)>.96?V::ForwardVector:V::UpVector;
        Kit.Box(Id,(From+To)*.5,V((To-From).Size()*.5,Broad*.5,Deep*.5),Hue,FRotationMatrix::MakeFromXZ(Run,Sky).ToQuat());
    }
    void Dowel(int Id,V From,V To,double R,const FPaint& Hue,int Sides=5)
    {
        if(Ornate)Kit.Rod(Id,From,To,R,Hue,Sides);
    }
    // The same without its ends, for a cord or a stay that runs from one thing into another.
    void Cord(int Id,V From,V To,double R,const FPaint& Hue,int Sides=4)
    {
        if(!Ornate)return;
        const V Ends[]={Kit.At(From),Kit.At(To)};
        Tube(Kit.Art(Id),Ends,Sides,Hue,[R](int){return R;});
    }
    // Turns a lathe to face out of a bay. Angle 0 runs along the wall and a quarter turn is up.
    Q Facing(const FBay& F) const {return Kit.Turn(F.Turn*Q(.5,.5,.5,.5));}
    void Disc(int Id,const FBay& F,V Spot,double R,const FPaint& Hue,int Steps=12,double From=0.,double To=Tau)
    {
        if(Ornate)Fan(Kit.Art(Id),Kit.At(F.At(Spot)),R,Hue,Steps,From,To,Facing(F));
    }
    // A turned boss, a little proud in the middle: a roller, a rosette or the heart of a flower.
    void Puck(int Id,const FBay& F,V Spot,double R,double Deep,const FPaint& Hue,int Steps=10)
    {
        if(Ornate)Spin(Kit.Art(Id),Kit.At(F.At(Spot)),{{R,0.,Hue},{R*.84,Deep*.82,Hue},{0.,Deep*1.06,Hue}},Steps,Facing(F));
    }
    // The end of a log in a stack, with dark bark round it.
    void Billet(int Id,const FBay& F,V Spot,double R,double Deep,const FPaint& Hue)
    {
        if(!Ornate)return;
        constexpr int Steps=9;
        Kit.Art(Id).Lathe(Kit.At(F.At(Spot)),0,Deep,R,R,Shaded(Hue,.45),Steps,0,Tau,Facing(F));
        Disc(Id,F,Spot+V(Deep,0,0),R,Hue,Steps);
    }
    // A round moulding that follows an arch. Its back lies in the wall, so it has none.
    void Arc(int Id,const FBay& F,V Spot,double R,double Gauge,const FPaint& Hue,int Steps=14,double From=0.,double To=Tau)
    {
        if(!Ornate)return;
        FMesh& Mesh=Kit.Art(Id);
        const V Heart=Kit.At(F.At(Spot));
        const Q Lie=Facing(F);
        const int First=Mesh.P.Num();
        for(int J=0;J<=Steps;++J)
        {
            const double A=FMath::Lerp(From,To,double(J)/Steps);
            const V Ray(cos(A),sin(A),0);
            for(int I=0;I<4;++I)
            {
                const double Round=(I-.5)*Quarter;
                const V Out=Lie.RotateVector(Ray*cos(Round)+V(0,0,sin(Round)));
                Mesh.Vertex(Heart+Lie.RotateVector(Ray*R)+Out*Gauge,Out,Hue);
                if(!J || !I)continue;
                const int Here=First+4*J+I;
                Mesh.Tri(Here-5,Here,Here-1);
                Mesh.Tri(Here-5,Here-4,Here);
            }
        }
    }
    // A cut-out on a bay. Marks are (along, up) from Heart, in units of Size.
    void Cutout(int Id,const FBay& F,V Heart,std::initializer_list<V2> Marks,double Size,double Deep,
                const FPaint& Hue,const FPaint& Edge,bool Both=false)
    {
        if(!Ornate)return;
        TArray<V,TInlineAllocator<16>> Outline;
        for(const V2& Mark:Marks)Outline.Add(Kit.At(F.At(Heart+V(0,Mark.X*Size,Mark.Y*Size))));
        Plate(Kit.Art(Id),Outline,Kit.Turn(F.Turn).GetAxisX()*Deep,Hue,Edge,Both);
    }
    // A figure of sheet metal, painted on both faces. The outline runs through its marks in easy
    // curves, and a mark given twice is a sharp corner. The faces are flat, so that figures can lie
    // over each other, but they catch the light as if they had been beaten out from behind.
    void Figure(int Id,const FBay& F,V Heart,std::initializer_list<V2> Marks,double Size,double Deep,const FPaint& Hue,const FPaint& Edge)
    {
        if(!Ornate)return;
        const V2* Mark=Marks.begin();
        const int Count=int(Marks.size());
        TArray<V2,TInlineAllocator<32>> Line;
        V2 Middle(0.,0.);
        double Area=0.;
        int Places=0;
        for(int K=0;K<Count;++K)
        {
            const V2 Near=Mark[K],Far=Mark[(K+1)%Count];
            Line.Add(Near);
            Area+=Near.X*Far.Y-Near.Y*Far.X;
            if(Near.Equals(Far,1e-6))continue;
            Middle+=Near;
            ++Places;
            Line.Add((Near+Far)*.5625-(Mark[(K+Count-1)%Count]+Mark[(K+2)%Count])*.0625);
        }
        Middle/=double(Places);

        // Always round the same way, whichever way the marks were listed.
        const int Round=Line.Num();
        auto Node=[&](int J)
        {
            const int Turn=(J+Round)%Round;
            return Line[Area<0.?Round-1-Turn:Turn];
        };
        const FBay W=World(F).Set(Heart);
        FMesh& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Mid=First+4*Round;
        const FPaint Rim=Shaded(Hue,.88);
        for(int K=0;K<Round;++K)
        {
            const V2 Here=Node(K),Run=(Here-Node(K-1)).GetSafeNormal()+(Node(K+1)-Here).GetSafeNormal();
            const V2 Away=V2(Run.Y,-Run.X).GetSafeNormal();
            const V Front=W.At(V(Deep,Here.X*Size,Here.Y*Size)),Back=W.At(V(0,Here.X*Size,Here.Y*Size));
            Mesh.Vertex(Front,W.Turn.RotateVector(V(1.,Away.X*.55,Away.Y*.55).GetSafeNormal()),Rim);
            Mesh.Vertex(Back,W.Turn.RotateVector(V(-1.,Away.X*.55,Away.Y*.55).GetSafeNormal()),Rim);
            Mesh.Vertex(Front,W.Turn.RotateVector(V(0,Away.X,Away.Y)),Edge);
            Mesh.Vertex(Back,W.Turn.RotateVector(V(0,Away.X,Away.Y)),Edge);
        }
        Mesh.Vertex(W.At(V(Deep,Middle.X*Size,Middle.Y*Size)),W.Turn.GetAxisX(),Hue);
        Mesh.Vertex(W.At(V(0,Middle.X*Size,Middle.Y*Size)),-W.Turn.GetAxisX(),Hue);
        for(int K=0;K<Round;++K)
        {
            if(Node(K).Equals(Node(K+1),1e-6))continue;
            const int Here=First+4*K,Next=First+4*((K+1)%Round);
            Mesh.Tri(Mid,Next,Here);
            Mesh.Tri(Mid+1,Here+1,Next+1);
            Mesh.Tri(Here+3,Next+2,Next+3);
            Mesh.Tri(Here+3,Here+2,Next+2);
        }
    }
    void Surround(int Id,const FBay& F,V2 Low,V2 High,double Broad,double In,double Out,const FPaint& Hue)
    {
        Dress(Id,F,V(In,Low.X-Broad,Low.Y-Broad),V(Out,High.X+Broad,Low.Y),Hue);
        Dress(Id,F,V(In,Low.X-Broad,High.Y),V(Out,High.X+Broad,High.Y+Broad),Hue);
        Dress(Id,F,V(In,Low.X-Broad,Low.Y),V(Out,Low.X,High.Y),Hue);
        Dress(Id,F,V(In,High.X,Low.Y),V(Out,High.X+Broad,High.Y),Hue);
    }
    // Sill, head rail and posts over plaster.
    void Timbering(int Id,const FBay& F,V2 Low,V2 High,int Bays,double Broad=15.)
    {
        Dress(Id,F,V(-1,Low.X,Low.Y),V(4.6,High.X,Low.Y+Broad),Tone.Beam);
        Dress(Id,F,V(-1,Low.X,High.Y-Broad),V(4.6,High.X,High.Y),Tone.Beam);
        for(int K=0;K<=Bays;++K)
        {
            const double Mid=FMath::Lerp(Low.X+Broad*.5,High.X-Broad*.5,double(K)/Bays);
            Dress(Id,F,V(-1,Mid-Broad*.5,Low.Y+Broad),V(4,Mid+Broad*.5,High.Y-Broad),Tone.Beam);
        }
    }
    // Stones that stand a little proud. Courses are level, and joints never run through two.
    void Ashlar(int Id,const FBay& F,V2 Low,V2 High,double Share)
    {
        if(!Ornate)return;
        constexpr double Course=48.;
        for(double Z=Low.Y;Z<High.Y-16.;Z+=Course)
        {
            const double Top=FMath::Min(Z+Course,High.Y);
            for(double Y=Low.X;Y<High.X-14.;)
            {
                double Next=FMath::Min(Y+Roll(50.,106.),High.X);
                if(High.X-Next<28.)Next=High.X;
                const double Pick=Dice.FRand(),Proud=Roll(1.6,4.2);
                if(Dice.FRand()<Share)
                    Dress(Id,F,V(-2,Y+1.8,Z+1.8),V(Proud,Next-1.8,Top-1.8),Pick<.42?Tone.Pale:Pick<.74?Tone.Stone:Tone.Dark);
                Y=Next;
            }
        }
    }
    // A boarded leaf, ledged and braced. Low and High are its corners, (along, up).
    void Door(int Id,const FBay& F,V2 Low,V2 High,double In,double Deep,const FPaint& Wood,const FPaint& Brace,int Count,bool Cross)
    {
        if(!Ornate)return;
        const double Step=(High.X-Low.X)/Count,Face=In+Deep,Bar=FMath::Min(12.,.13*(High.Y-Low.Y));
        for(int K=0;K<Count;++K)
            Dress(Id,F,V(In,Low.X+K*Step+.4,Low.Y),V(Face-(K%2?.9:0.),Low.X+(K+1)*Step-.4,High.Y),Wood);
        Dress(Id,F,V(Face-1.5,Low.X,Low.Y),V(Face+2.6,High.X,Low.Y+Bar),Brace);
        Dress(Id,F,V(Face-1.5,Low.X,High.Y-Bar),V(Face+2.6,High.X,High.Y),Brace);
        for(const bool Far:{false,true})
        {
            const double Edge=Far?High.X-Bar*.8:Low.X;
            Dress(Id,F,V(Face-1.5,Edge,Low.Y+Bar),V(Face+2.4,Edge+Bar*.8,High.Y-Bar),Brace);
        }
        const V2 Inset(Bar*.9,Bar);
        Lath(Id,F,Low+Inset,High-Inset,Bar*.85,Face-1.5,Face+2.,Brace);
        if(Cross)Lath(Id,F,V2(Low.X+Inset.X,High.Y-Inset.Y),V2(High.X-Inset.X,Low.Y+Inset.Y),Bar*.85,Face-1.5,Face+1.6,Brace);
    }
    // Leaves and blossom along a tray. They are seen from in front and from above, so they have no back.
    void Bed(int Id,const FBay& F,V Low,V High)
    {
        if(!Ornate)return;
        const FBay W=World(F);
        FMesh& Mesh=Kit.Art(Id);
        const int Count=FMath::Max(3,FMath::RoundToInt32((High.Y-Low.Y)/16.));
        for(int K=0;K<Count;++K)
        {
            const V Root(Roll(Low.X,High.X),FMath::Lerp(Low.Y,High.Y,(K+.5)/Count),Low.Z);
            const V Head=Root+V(Roll(0.,5.),0,Roll(14.,21.));
            // Five leaves arch out of the heart of a plant and hang down over the lip of the tray.
            const FPaint& Leafy=K%2?Green:Olive;
            Whorl(Mesh,W.Set(Root,Q(V::UpVector,1.3*K)),5,false,{0.,13.5,Shaded(Leafy,.72)},{6.4,9.2,Shaded(Leafy,.8)},{13.,1.5,Blend(Leafy,Grain,.16)});
            // The flower above them has four round petals, cupped about a heart of another colour. It looks
            // out from the wall, a little to one side or the other.
            const FPaint& Petal=K%3==1?Flour:K%3?Gilt:Tone.Petal;
            const FPaint& Eye=K%3==2?Glaze:Grain;
            Whorl(Mesh,W.Set(Head-V(0,0,1),Q(V::UpVector,.35*(K%3-1))*Q(V::RightVector,.85)*Q(V::UpVector,K)),4,true,
                  {0.,0.,Eye},{2.7,.5,Blend(Eye,Petal,.35)},{7.4,2.4,Petal});
        }
    }
    // Ripe wheat standing in a trough.
    void Stalks(int Id,V Low,V High,int Count,double Tall)
    {
        if(!Ornate)return;
        for(int K=0;K<Count;++K)
        {
            const double Across=(K%2?.3:.7)+Roll(-.12,.12),Along=(K+.5)/Count;
            const bool Lengthwise=High.X-Low.X>High.Y-Low.Y;
            const V Root(FMath::Lerp(Low.X,High.X,Lengthwise?Along:Across),FMath::Lerp(Low.Y,High.Y,Lengthwise?Across:Along),Low.Z);
            const V Head=Root+V(Roll(-9.,9.),Roll(-9.,9.),Tall*Roll(.8,1.));
            // The straw comes up straight and gives a little under the ear.
            const V Straw[]={Kit.At(Root),Kit.At(FMath::Lerp(Root,Head,.55)+V(Root.X-Head.X,Root.Y-Head.Y,0)*.16),Kit.At(Head)};
            Tube(Kit.Art(Id),Straw,3,Tone.Shade,[](int){return 1.1;});
            // The ear starts a little below the end of its straw.
            const V Reach=(Head-Root).GetSafeNormal()*13.,Heart=Head+V(0,0,6);
            Spike(Kit.Art(Id),Kit.At(Heart-Reach),Kit.At(Heart+Reach),Kit.Turn().RotateVector(V(cos(K*2.4),sin(K*2.4),0)),4.2,K%3?Grain:Gilt);
            // One leaf to a stalk. It has begun to turn yellow at the tip.
            const FPaint& Leafy=K%2?Green:Olive;
            const V Joint=FMath::Lerp(Root,Head,.4),Way(cos(K*1.3),sin(K*1.3),0);
            Blade(Kit.Art(Id),Kit.At(Joint),Kit.At(Joint+Way*15.),Kit.Turn().RotateVector(V(-Way.Y,Way.X,0)*2.8),V(0,0,6),Leafy,Blend(Leafy,Grain,.55));
        }
    }
    // Pennants on a line. It is cut when either end goes, and nothing can stand on it.
    void Bunting(int First,int Second,V From,V To,double Sag,int Count)
    {
        const int Id=Kit.Tether(First,Second);
        if(!Ornate)return;
        auto Hang=[&](double T){return Kit.At(FMath::Lerp(From,To,T)-V(0,0,4.*Sag*T*(1.-T)));};
        TArray<V,TInlineAllocator<16>> Line;
        for(int K=0;K<=12;++K)Line.Add(Hang(K/12.));
        Tube(Kit.Art(Id),Line,3,Hemp,[](int){return 1.2;});
        FMesh& Cloth=Kit.Ribbon(Id);
        const V Aside=((Hang(1.)-Hang(0.))^V::UpVector).GetSafeNormal();
        for(int K=0;K<Count;++K)
        {
            const double T=(K+.5)/Count,Half=.36/Count;
            const V Left=Hang(T-Half),Right=Hang(T+Half);
            const int Corner=Cloth.P.Num();
            const FPaint& Dye=K%4==0?Tone.Cloth:K%4==1?Flour:K%4==2?Tone.Leaf:Tone.Mark;
            Shard(Cloth,Left,Right,(Left+Right)*.5-V(0,0,24),Dye,Aside);
            Cloth.UV[Corner].X=Cloth.UV[Corner+1].X=0.;
            Cloth.UV[Corner+2].X=.4;
        }
    }
    // An amber light sits through the wall, so one set of joinery serves both sides of it.
    void Window(int Id,const FBay& F,V2 Low,V2 High,double Thick,bool Shutters,bool Tray)
    {
        if(!Ornate)return;
        const double Mid=(Low.X+High.X)*.5,Half=(High.X-Low.X)*.5,Bar=FMath::Lerp(Low.Y,High.Y,.6);
        Dress(Id,F,V(-Thick-1.2,Low.X,Low.Y),V(1.2,High.X,High.Y),Amber);
        for(const bool Inside:{false,true})
        {
            const double In=Inside?-Thick-5.:-1.,Out=Inside?1.-Thick:5.4;
            const double Thin=Inside?In+1.8:In,Fine=Inside?Out:Out-1.8;
            Surround(Id,F,Low,High,8.,In,Out,Tone.Beam);
            Dress(Id,F,V(Thin,Mid-1.9,Low.Y),V(Fine,Mid+1.9,High.Y),Tone.Beam);
            Dress(Id,F,V(Thin,Low.X,Bar-1.9),V(Fine,High.X,Bar+1.9),Tone.Beam);
        }
        Dress(Id,F,V(-1,Low.X-13.,Low.Y-14.),V(9,High.X+13.,Low.Y-7.),Tone.Trim);
        // A fanlight, a little gable or a straight hood.
        if(Look==0)
        {
            Disc(Id,F,V(1.4,Mid,High.Y+7.),Half,Amber,12,0.,Pi);
            Arc(Id,F,V(2,Mid,High.Y+7.),Half+3.,4.6,Tone.Beam,12,0.,Pi);
            for(const double A:{Pi*.3,Pi*.7})
                Lath(Id,F,V2(Mid,High.Y+7.),V2(Mid+Half*cos(A),High.Y+7.+Half*sin(A)),3.4,0.,4.,Tone.Beam);
        }
        else if(Look==1)
        {
            Cutout(Id,F,V(-1,Mid,High.Y+7.),{{-1.42,0},{1.42,0},{0,.86}},Half,8.,Tone.Leaf,Tone.Beam);
            Disc(Id,F,V(7.6,Mid,High.Y+7.+Half*.32),Half*.2,Gilt,8);
        }
        else
        {
            Dress(Id,F,V(-1,Low.X-15.,High.Y+7.),V(13,High.X+15.,High.Y+16.),Tone.Leaf);
            Lath(Id,F,V2(Low.X,Low.Y),V2(High.X,High.Y),2.4,0.,2.6,Tone.Beam);
            Lath(Id,F,V2(Low.X,High.Y),V2(High.X,Low.Y),2.4,0.,2.3,Tone.Beam);
        }
        if(Shutters)
            for(int S:{-1,1})
            {
                const double Near=Mid+S*(Half+10.),Far=Near+S*Half*.96;
                // On pins, so that they clear whatever stands proud of the wall behind them.
                Door(Id,F,V2(FMath::Min(Near,Far),Low.Y-5.),V2(FMath::Max(Near,Far),High.Y+5.),4.6,3.4,Tone.Leaf,Tone.Deep,3,false);
            }
        if(Tray)
        {
            Dress(Id,F,V(-1,Low.X-8.,Low.Y-34.),V(21,High.X+8.,Low.Y-14.),Tone.Board);
            Dress(Id,F,V(20,Low.X-10.,Low.Y-19.),V(23,High.X+10.,Low.Y-13.),Tone.Beam);
            Bed(Id,F,V(6,Low.X-6.,Low.Y-15.),V(17,High.X+6.,Low.Y-15.));
        }
    }
    // An ear of wheat in relief. It grows from Foot, and Lean is its angle from the level. Every grain
    // keeps its four corners, and swells a little towards the middle.
    void Ear(int Id,const FBay& F,V Foot,double Lean,double Tall,const FPaint& Hue)
    {
        if(!Ornate)return;
        FMesh& Mesh=Kit.Art(Id);
        const FBay W=World(F).Set(Foot,Q(V::ForwardVector,Lean));
        const V Out=W.Turn.GetAxisX();
        auto Mark=[&](double Up,double Aside){return W.At(V(0,Up*Tall,Aside*Tall));};
        Facet(Mesh,Mark(0,-.016),Mark(.6,-.012),Mark(.6,.012),Mark(0,.016),Hue,Out);
        // Corners go up the outer side of a grain and down the inner. That is the other way round on
        // the left of the stalk.
        auto Kernel=[&](std::initializer_list<V2> Corners,bool Left)
        {
            V2 Middle(0.,0.);
            for(const V2& Spot:Corners)Middle+=Spot*.25;
            const int First=Mesh.P.Num();
            for(const V2& Spot:Corners)
            {
                const V2 Away=(Spot-Middle).GetSafeNormal()*.6;
                Mesh.Vertex(Mark(Spot.X,Spot.Y),W.Turn.RotateVector(V(1.,Away.X,Away.Y).GetSafeNormal()),Hue);
            }
            Mesh.Vertex(W.At(V(.022,Middle.X,Middle.Y)*Tall),Out,Hue);
            for(int J=0;J<4;++J)
            {
                const int Next=(J+1)%4;
                Mesh.Tri(First+4,First+(Left?Next:J),First+(Left?J:Next));
            }
        };
        for(int K=0;K<4;++K)for(const double S:{-1.,1.})
        {
            const double A=.38+.13*K;
            Kernel({{A,S*.012},{A+.05,S*.095},{A+.2,S*.088},{A+.15,S*.014}},S<0.);
        }
        Kernel({{.86,0.},{.95,.042},{1.1,0.},{.95,-.042}},false);
    }
    // A cart wheel flat on a bay. Free gives it a back too.
    void Wheel(int Id,const FBay& F,V Spot,double R,double Deep,const FPaint& Tyre,const FPaint& Wood,bool Free=false)
    {
        if(!Ornate)return;
        // The bigger it is, the more corners it takes to look round.
        const int Steps=2*FMath::RoundToInt32((R+40.)/7.6);
        FMesh& Mesh=Kit.Art(Id);
        const V Heart=Kit.At(F.At(Spot));
        const Q Lie=Facing(F);
        // The tyre rolls over its rim in one skin and dips into the felloes, so that no light shows between
        // them. The felloes are cut square.
        Spin(Mesh,Heart,{{R,0.,Tyre},{R,Deep,Tyre},{R*.9,Deep*.85,Tyre}},Steps,Lie);
        Mesh.Lathe(Heart,Deep*.88,Deep*.88,R*.95,R*.78,Wood,Steps,0,Tau,Lie);
        Mesh.Lathe(Heart,Deep*.88,0,R*.78,R*.78,Wood,Steps,0,Tau,Lie);
        if(Free)Mesh.Lathe(Heart,0,0,R*.78,R,Wood,Steps,0,Tau,Lie);
        // Spokes are stouter at the nave than at the rim, and shaved round, so the light runs on over their
        // four corners. Their ends are out of sight in the wood, and so is the back of one on a wall.
        const int Spokes=Look==0?8:Look==1?6:10;
        for(int K=0;K<Spokes;++K)
        {
            const FBay Arm=World(F).Set(Spot+V(Deep*.44,0,0),Q(V::ForwardVector,(K+.5)*Tau/Spokes));
            const int First=Mesh.P.Num();
            for(const bool Outer:{false,true})for(int J=0;J<4;++J)
            {
                const double Stout=Outer?.042:.06,Fore=J==1 || J==2?1.:-1.,Aside=J>1?1.:-1.;
                Mesh.Vertex(Arm.At(V(Fore*5.*Deep*Stout,R*(Outer?.84:.1),Aside*R*Stout)),
                            Arm.Turn.RotateVector(V(Fore*R,0,Aside*5.*Deep).GetSafeNormal()),Outer?Wood:Shaded(Wood,.84));
            }
            for(int J=0;J<(Free?4:3);++J)
            {
                const int Next=(J+1)%4;
                Mesh.Tri(First+J,First+Next,First+4+Next);
                Mesh.Tri(First+J,First+4+Next,First+4+J);
            }
        }
        const double Proud=Deep*(Free?1.8:1.4);
        const V Nave=Kit.At(F.At(Spot-V(Free?Deep*.4:0.,0,0)));
        if(Free)
            Spin(Mesh,Nave,{{0.,0.,Tyre},{R*.15,Proud*.04,Tyre},{R*.2,Proud*.5,Tyre},{R*.15,Proud*.96,Tyre},{0.,Proud,Tyre}},Steps/2,Lie);
        else
            Spin(Mesh,Nave,{{R*.19,0.,Tyre},{R*.2,Proud*.5,Tyre},{R*.14,Proud*.96,Tyre},{0.,Proud,Tyre}},Steps/2,Lie);
    }
    // A full sack that stands on its base and is tied at the neck. It is one skin, broad along the seam
    // below, slumped above that, and gathered in pleats where it is tied. One that is Hung has a bottom.
    void Sack(int Id,V Foot,double R,double Tall,const FPaint& Hue,double Yaw=0.,bool Hung=false)
    {
        if(!Ornate)return;
        constexpr int Sides=10;
        // How far out, how far up, how oval it is there, how deep the pleats are, and how much light it keeps.
        constexpr double Rings[][5]={{0.,.01,0.,0.,.7},{.84,0.,.13,0.,.78},{1.01,.22,.07,0.,.94},{.96,.56,.03,0.,1.},
                                     {.55,.84,0.,.09,.94},{.23,.905,0.,.15,.72},{.45,1.05,0.,.13,1.},{0.,.95,0.,0.,.5}};
        FMesh& Mesh=Kit.Art(Id);
        const FBay W(Kit.At(Foot),Kit.Turn(Q(V::UpVector,Yaw)));
        const int Lowest=Hung?0:1;
        Mould(Mesh,8-Lowest,Sides,true,[&](int I,int J)
        {
            const double* Ring=Rings[I+Lowest];
            const double A=J*Tau/Sides,Pleat=J%2?-Ring[3]:Ring[3],Lump=Ring[2]>0.?.025*sin(3.*A+5.*Yaw):0.;
            const double Out=R*Ring[0]*(1.+Ring[2]*cos(2.*A)+Pleat+Lump);
            return W.At(V(Out*cos(A),Out*sin(A),Tall*(Ring[1]+(Ring[1]>1.?.15*Pleat:0.))));
        },[&](int I,int J)
        {
            // The folds are dark, and the mouth is darkest.
            const double* Ring=Rings[I+Lowest];
            return Ring[4]<.6?Shaded(Hemp,Ring[4]):Shaded(Hue,Ring[4]*(Ring[3]>0. && J%2?.84:1.));
        });
        Spin(Mesh,W.Base,{{.3*R,.878*Tall,Tone.Cloth},{.31*R,.935*Tall,Tone.Cloth}},8,W.Turn);
    }
    // A bound sheaf of wheat that stands on its cut ends. Every other rib of straw lies deeper and darker.
    void Sheaf(int Id,V Foot,double R,double Tall)
    {
        if(!Ornate)return;
        constexpr int Sides=12;
        // How far out, how far up, and how ripe it is there.
        constexpr double Rings[][3]={{1.04,-.04,0.},{.76,.16,.2},{.54,.36,.5},{.48,.47,.6},{.58,.59,.75},{.86,.75,1.},{.97,.84,1.},{.62,.905,.9},{0.,.92,.6}};
        FMesh& Mesh=Kit.Art(Id);
        Mould(Mesh,9,Sides,true,[&](int I,int J)
        {
            const double A=J*Tau/Sides,Out=R*Rings[I][0]*(J%2?.93:1.03);
            return Kit.At(Foot+V(Out*cos(A),Out*sin(A),Tall*Rings[I][1]));
        },[&](int I,int J){return Shaded(Blend(Tone.Shade,Grain,Rings[I][2]),J%2?.78:1.);});
        const FPaint Fold=Shaded(Tone.Cloth,.78);
        Spin(Mesh,Kit.At(Foot),{{.5*R,.405*Tall,Fold},{.61*R,.465*Tall,Tone.Cloth},{.5*R,.53*Tall,Fold}},Sides);
        // The cloth is knotted on the side of the street, and its two ends hang clear of the straw.
        const V Knot=Foot+V(.6*R,0,.468*Tall),Street=Kit.Turn().GetAxisX();
        Spin(Mesh,Kit.At(Knot),{{.18*R,-2.2,Fold},{.165*R,2.2,Tone.Cloth},{0.,4.,Tone.Cloth}},7,Kit.Turn(Q(V::RightVector,Quarter)));
        for(const double S:{-1.,1.})
            Facet(Mesh,Kit.At(Knot+V(1.4,S*.8,-1)),Kit.At(Knot+V(1.4,S*4.4,-1)),Kit.At(Knot+V(1.,S*.4*R,-.155*Tall)),
                  Kit.At(Knot+V(1.,S*.2*R,-.17*Tall)),S<0.?Fold:Tone.Cloth,Street);
        // The ears spread out over the head of it, and each of them nods outwards.
        for(int K=0;K<13;++K)
        {
            const double A=K*2.4,Out=K<9?.84:.32;
            const V Away(cos(A),sin(A),0),Way=V(.42*Out*cos(A),.42*Out*sin(A),1.).GetSafeNormal();
            const V Heart=Foot+V(R*Out*cos(A),R*Out*sin(A),.86*Tall)+Way*Roll(7.,13.);
            Spike(Mesh,Kit.At(Heart-Way*14.),Kit.At(Heart+Way*14.),Kit.Turn().RotateVector(Away),4.4,K%3?Grain:Gilt,true);
        }
    }
    // A sack on its side, or a pillow, sewn flat at both ends.
    void Bolster(int Id,V Heart,V Half,double Yaw,const FPaint& Hue)
    {
        if(!Ornate)return;
        // The place along it, how wide and how deep it is there, and how much light it keeps.
        constexpr double Rings[][4]={{-1.08,0.,0.,.7},{-1.06,.72,.1,.8},{-.72,.97,.86,.95},{0.,1.02,1.,1.},{.72,.97,.86,.95},{1.06,.72,.1,.8},{1.08,0.,0.,.7}};
        const FBay W(Kit.At(Heart),Kit.Turn(Q(V::UpVector,Yaw)));
        Mould(Kit.Art(Id),7,8,true,[&](int I,int J)
        {
            // It has settled a little on whatever lies below it.
            const double A=J*Tau/8.,Rise=Rings[I][2]*sin(A);
            return W.At(V(Half.X*Rings[I][0],Half.Y*Rings[I][1]*cos(A),Half.Z*Rise*(Rise<0.?.86:1.)));
        },[&](int I,int J){return Shaded(Hue,Rings[I][3]*(J>4?.84:1.));});
    }
    // A loaf on a shelf. The crust is one skin, pale near the foot and brown on top, and open below where it
    // lies. A cut has sprung apart in the oven. The crumb shows in it, and the crust on its far side has
    // risen into a ridge that is toasted dark.
    void Bread(int Id,V Foot,double Long,double Yaw,const FPaint& Hue,double Girth=.42,ELoaf Kind=ELoaf::Slashed)
    {
        if(!Ornate)return;
        constexpr int Cols=10;
        FMesh& Mesh=Kit.Art(Id);
        const FBay W(Kit.At(Foot),Kit.Turn(Q(V::UpVector,Yaw)));
        const double Wide=Long*Girth,High=1.49*Wide,Luck=Quirk(Foot,3);
        const FPaint Pale=Blend(Hue,Toast,.3),Brown=Blend(Hue,Glaze,.32),Dark=Blend(Hue,Glaze,.75),Crumb=Blend(Hue,Flour,.85);
        // Top is 1 where the oven was hottest. Bare is above 0 where the crumb shows, which is as dull as
        // flour, and below 0 along a ridge.
        auto Bake=[&](double Top,double Bare)
        {
            FPaint Each=Blend(Blend(Pale,Brown,Top),Bare>0.?Crumb:Dark,FMath::Abs(Bare));
            if(Bare>0.)Each.Rough=FMath::Lerp(Each.Rough,Flour.Rough,float(Bare));
            return Each;
        };
        // A long loaf has a column every 21 degrees, from one foot over the crown to the other. U runs along
        // it from -1 to 1. It is as full there as Full, and Proud lifts the crust or sinks it.
        auto Lap=[](double J){return Pi*(J*21.-15.)/180.;};
        auto Full=[](double U){return FMath::Sqrt(FMath::Max(0.,1.-FMath::Pow(FMath::Abs(U),2.8)));};
        auto Skin=[&](double U,double A,double Proud)
        {
            const double Body=Full(U),C=cos(A),S=sin(A);
            return W.At(V(Long*U,Wide*C*(Body*(S<-.2?.9:1.)+Proud),High*FMath::Pow(Body,.8)*(S+.2588)/1.2588+Wide*S*Proud));
        };
        auto Nose=[&](double U){return W.At(V(Long*U,0,.25*High));};
        // A slanting ring leans less and less toward either end, where it has to close.
        auto Slant=[&](double U){return Girth*Full(U)*(1.-FMath::Square(U*U));};
        // On a round loaf A runs around it, and E goes up from the foot to the crown.
        auto Dome=[&](double A,double E,double Proud)
        {
            const double C=cos(E),S=sin(E),Tuck=S<-.2?.9:1.;
            return W.At(V((Long*Tuck+Wide*Proud)*C*cos(A),Wide*(Tuck+Proud)*C*sin(A),High*(S+.2588)/1.2588+Wide*S*Proud));
        };

        switch(Kind)
        {
        case ELoaf::Slashed:
        {
            // Four rings to each of three cuts: where they lie at its ends and in the middle of it, how proud
            // they are and how bare. A fifth lies between two cuts, where the crust has swollen.
            constexpr int Rings=20;
            static constexpr double Cut[][4]={{-1.,-1.,.012,.3},{-.4,-.3,-.05,1.},{.2,.62,-.078,.8},{.8,.74,.095,-.6},{0.,0.,.03,-.1}};
            static constexpr double Open[]={0.,0.,.35,.9,1.,1.,1.,.9,.35,0.,0.},Ends[]={1.,.94,.79};
            const double Lean=(Luck<.5?-1.:1.)*(.42+.24*Quirk(Foot,4)),Half=.088+.018*Quirk(Foot,5);
            auto Row=[](int I)->const double*{return FMath::Min(I,Rings-1-I)<3?nullptr:Cut[(I-3)%5];};
            Mould(Mesh,Rings,Cols,false,[&](int I,int J)
            {
                const int End=FMath::Min(I,Rings-1-I);
                const double* Each=Row(I);
                double Place=(I<Rings/2?-1.:1.)*Ends[FMath::Min(End,2)],Proud=0.;
                if(!End)return Nose(Place);
                if(Each)
                {
                    const double Most=Open[J];
                    Place=((I-3)/5-1)*.42+((I-3)%5==4?.205:0.)+Half*FMath::Lerp(Each[0],Each[1],Most)*(.55+.45*Most);
                    Proud=Each[2]*Most;
                }
                const double A=Lap(J);
                return Skin(Place+Lean*Slant(Place)*cos(A),A,Proud);
            },[&](int I,int J)
            {
                const double* Each=Row(I);
                return Bake(I%(Rings-1)?FMath::Square(sin(Pi*J/Cols)):.6,Each?Each[3]*Open[J]:0.);
            });
            break;
        }
        case ELoaf::Split:
        {
            // One long cut, which wanders a little to either side. Its columns: how far round they are, how
            // proud and how bare. Toward the ends of the loaf they spread out again and it closes.
            static constexpr double Cut[][3]={{-15.,0.,0.},{6.,0.,0.},{27.,.01,0.},{46.,.025,-.1},{64.,.015,.3},{77.,-.06,1.},{95.,-.09,.8},
                                              {101.,.1,-.6},{130.,.03,-.1},{163.,0.,0.},{195.,0.,0.}};
            static constexpr double Marks[]={-1.,-.94,-.8,-.62,-.4,-.14,.14,.4,.62,.8,.94,1.},Open[]={0.,0.,.25,.8,1.,1.};
            constexpr int Rings=UE_ARRAY_COUNT(Marks);
            Mould(Mesh,Rings,Cols,false,[&](int I,int J)
            {
                const double U=Marks[I],Most=Open[FMath::Min(I,Rings-1-I)];
                if(I%(Rings-1)==0)return Nose(U);
                const double Stray=J>2 && J<9?.12*sin(3.4*U+6.*Luck):0.,Torn=J==7?1.+.25*sin(8.*U+9.*Luck):1.;
                return Skin(U,FMath::Lerp(Lap(J),Pi*Cut[J][0]/180.+Stray,Most),Cut[J][1]*Torn*Most);
            },[&](int I,int J)
            {
                return Bake(I%(Rings-1)?FMath::Square(sin(Pi*J/Cols)):.6,Cut[J][2]*Open[FMath::Min(I,Rings-1-I)]);
            });
            break;
        }
        case ELoaf::Plaited:
        {
            // Strands come in from either side by turns, and four rings go to each: the fold, a flank, the
            // back of it and the other flank. The one that is on top reaches over the middle of the loaf.
            constexpr int Rings=21,Mid=Cols/2;
            static constexpr double Strand[]={-.11,.015,.075,.015},Shown[]={0.,.6,1.,.6};
            const FPaint Fold=Shaded(Blend(Blend(Hue,Toast,.42),Flour,.12),.86);
            auto Phase=[](int I,int J){return (I+(J>Mid?2:0))%4;};
            Mould(Mesh,Rings,Cols,false,[&](int I,int J)
            {
                if(I%(Rings-1)==0)return Nose(I?1.:-1.);
                const bool Last=FMath::Min(I,Rings-1-I)==1;
                const int Step=Phase(I,J);
                const double Place=Last?(I==1?-.955:.955):(I-Rings/2)*.11;
                double A=Lap(J),Proud=0.;
                if(!Last && J==Mid)
                {
                    A+=Step==0?-.23:Step==2?.23:0.;
                    Proud=Step%2?-.035:.05;
                }
                else if(!Last && J%Cols)Proud=Strand[Step]*(J==1 || J==Mid-1 || J==Mid+1 || J==Cols-1?.8:1.);
                return Skin(Place-.5*Slant(Place)*FMath::Abs(cos(A)),A,Proud);
            },[&](int I,int J)
            {
                // Brushed with egg, so its backs shine.
                const int Step=Phase(I,J);
                const double Back=FMath::Min(I,Rings-1-I)<2?.6:J%Cols==0?.3:J==Mid?(Step%2?.3:.95):Shown[Step];
                FPaint Each=Blend(Fold,Brown,Back);
                Each.Rough=.46f;
                return Each;
            });
            break;
        }
        case ELoaf::Crossed:
        {
            // The cuts meet on the crown, and the crust between them curls up at its points. How far up each
            // ring is, how wide a cut is there, how much of it there is and how far the points have curled.
            static constexpr double Rows[][4]={{-15.,.25,0.,0.},{6.,.25,0.,0.},{26.,.18,.2,0.},{44.,.125,.8,.01},{60.,.155,1.,.02},{75.,.275,1.,.05},{90.,.25,1.,0.}};
            static constexpr double Heat[]={0.,.3,.65,.9,1.,1.,1.};
            const int Cuts=Girth>.82?5:4;
            Mould(Mesh,7,4*Cuts,true,[&](int I,int J)
            {
                if(I==6)return Dome(0.,Quarter,-.1);
                const double* Row=Rows[I];
                const int Side=J%4;
                const double Aside=Side==1?Row[1]:Side==2?.5:Side==3?1.-Row[1]:0.;
                return Dome((J/4+Aside+Luck)*Tau/Cuts,Pi*Row[0]/180.,Side==2?.025*Row[2]+Row[3]:Row[2]*(Side?.055:-.11));
            },[&](int I,int J){return Bake(Heat[I],Rows[I][2]*(J%4==0?1.:J%4==2?-.15:-.55));});
            break;
        }
        case ELoaf::Ribbed:
        {
            // The canes of the basket have left three ridges round it, and the flour has stayed on them. Four
            // rings go to each: the hollow, a flank, the ridge and the other flank.
            constexpr int Rings=15,Round=16;
            static constexpr double Rib[]={-.028,0.,.03,0.},Dust[]={0.,.2,.5,.2};
            Mould(Mesh,Rings,Round,true,[&](int I,int J)
            {
                const double Up=I<2?18.*I-15.:I<Rings-1?14.+5.6*(I-2):90.;
                return Dome(J*Tau/Round,Pi*Up/180.,I<2?0.:Rib[(I-2)%4]);
            },[&](int I,int J)
            {
                if(I<2)return Bake(.35*I,0.);
                const int Step=(I-2)%4;
                return Blend(Bake(1.,Step?0.:-.25),Flour,Dust[Step]*(1.+.3*sin(3.*J*Tau/Round+I+6.*Luck)));
            });
            break;
        }
        }
    }
    // A coopered wall on an upright axis, with its rings listed upward. Every stave is a board in a shade
    // of its own, flat enough for the engraver to take it for timber and give it its own grain. The same
    // ring twice running is a joint in all of them, which belongs under a hoop. The light runs on over
    // that and up a stave. Across a stave it turns less than the outline does, and one edge lies in
    // shade, so each stands apart from the next.
    void Cooper(int Id,V Foot,std::initializer_list<FRing> Outline,int Count)
    {
        if(!Ornate)return;
        FMesh& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Foot);
        const FRing* Ring=Outline.begin();
        const int Rows=int(Outline.size());
        // Which way the wall faces, out and up, over the nearest rise from here on.
        auto Slant=[&](int I,int Step)
        {
            for(;I>=0 && I+1<Rows;I+=Step)
                if(Ring[I+1].Up>Ring[I].Up)return V2(Ring[I+1].Up-Ring[I].Up,Ring[I].Out-Ring[I+1].Out).GetSafeNormal();
            return V2(0.,0.);
        };
        for(int K=0;K<Count;++K)
        {
            const double Own=.9+.2*Quirk(Foot,K);
            for(int I=0;I<Rows;++I)
            {
                const FRing& Here=Ring[I];
                const V2 Face=(Slant(I-1,-1)+Slant(I,1)).GetSafeNormal();
                const int First=Mesh.P.Num();
                for(const int Far:{0,1})
                {
                    const double A=(K+Far)*Tau/Count,Shown=(K+(Far?.8:.2))*Tau/Count;
                    Mesh.Vertex(Base+V(cos(A)*Here.Out,sin(A)*Here.Out,Here.Up),V(cos(Shown)*Face.X,sin(Shown)*Face.X,Face.Y),
                                Shaded(Here.Hue,Far?.8*Own:Own));
                }
                if(!I || Here.Up<=Ring[I-1].Up)continue;
                Mesh.Tri(First-2,First+1,First-1);
                Mesh.Tri(First-2,First,First+1);
            }
        }
    }
    // An iron hoop, driven on from above. Low and High are places on the wood at its two edges, out and
    // up. It lies close at the lower one, stands proud below the upper one and is rolled over into the
    // wood there, rubbed bright, so that nobody can look in behind it.
    void Strap(int Id,V Foot,V2 Low,V2 High,int Sides)
    {
        if(!Ornate)return;
        Spin(Kit.Art(Id),Kit.At(Foot),{{Low.X+.25,Low.Y,Shaded(Iron,.7)},{High.X+1.,High.Y-1.5,Iron},{High.X-.3,High.Y,Shaded(Iron,1.6)}},Sides);
    }
    // Sixteen staves under two hoops, with a boarded head let in below the rim.
    void Cask(int Id,V Foot,double R,double Tall,const FPaint& Wood)
    {
        if(!Ornate)return;
        constexpr int Count=16;
        FMesh& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Foot);
        // The staves bend a little at the belly, and more under either hoop, where they are jointed.
        const double Rim=.84*R,Low=.195*Tall,High=.805*Tall;
        Cooper(Id,Foot,{{Rim,0.,Shaded(Wood,.84)},{.97*R,Low,Wood},{.97*R,Low,Wood},{.997*R,.5*Tall,Shaded(Wood,1.04)},
                        {.97*R,High,Wood},{.97*R,High,Wood},{Rim+.2,Tall-.9,Shaded(Wood,.92)}},Count);
        Strap(Id,Foot,V2(.94*R,.15*Tall),V2(.974*R,.24*Tall),Count);
        Strap(Id,Foot,V2(.974*R,.76*Tall),V2(.94*R,.85*Tall),Count);
        // At the rim they show how thick they are. It is worn round outside and cut square within.
        Spin(Mesh,Base,{{Rim+.2,Tall-.9,Shaded(Wood,.92)},{Rim-.7,Tall,Shaded(Wood,1.08)},{Rim-2.,Tall,Wood},{Rim-2.4,Tall-3.2,Shaded(Wood,.5)}},Count);
        // Six boards make the head. Each lies between two chords of the ring, and these are the places
        // on the ring that it reaches.
        constexpr int Chords[][5]={{-2,-1,0,1,2},{-3,-2,2,3},{-4,-3,3,4},{-5,-4,4,5},{-6,-5,5,6},{6,7,8,9,10}};
        const int Twist=int(8.*Quirk(Foot,20));
        for(int B=0;B<6;++B)
        {
            const FPaint Board=Shaded(Tone.Trim,.86+.26*Quirk(Foot,21+B));
            const int First=Mesh.P.Num(),Corners=B%5?4:5;
            for(int J=0;J<Corners;++J)
            {
                const double A=(Chords[B][J]+Twist)*Tau/Count;
                Mesh.Vertex(Base+V(cos(A)*(Rim-1.6),sin(A)*(Rim-1.6),Tall-2.6),V::UpVector,Board);
            }
            for(int J=2;J<Corners;++J)Mesh.Tri(First,First+J,First+J-1);
        }
    }
    // Grain or meal that has been poured out. It lies on something, so it has no underside.
    void Heap(int Id,V Foot,V Half,const FPaint& Hue,int Sides=12)
    {
        if(!Ornate)return;
        constexpr double Rings[][2]={{1.,0.},{.86,.44},{.5,.86},{0.,1.}};
        Mould(Kit.Art(Id),4,Sides,true,[&](int I,int J)
        {
            const double A=J*Tau/Sides,Out=Rings[I][0]*(I%3?1.+.05*sin(3.*A+Foot.X):1.);
            return Kit.At(Foot+V(Half.X*Out*cos(A),Half.Y*Out*sin(A),Half.Z*Rings[I][1]));
        },[&](int I,int){return Shaded(Hue,.82+.18*Rings[I][1]);});
    }
    // A ware on a shelf, under a turned wooden lid with a peg to lift it by. A crock has a full belly and
    // draws in to a neck. A Tin is straight, with a bead round its foot. The lid of a crock stands out
    // over the neck, and has an underside there, so that no gap shows between the two.
    void Jar(int Id,V Foot,double R,double Tall,const FPaint& Clay,bool Tin)
    {
        if(!Ornate)return;
        FMesh& Mesh=Kit.Art(Id);
        const V Spot=Kit.At(Foot),Top=Spot+V(0,0,Tall);
        const int Sides=SidesFor(R);
        const double Lid=R*(Tin?.97:.86);
        const FPaint& Wood=Tone.Beam;
        if(Tin)Spin(Mesh,Spot,{{.9*R,0.,Shaded(Clay,.74)},{.96*R,.8,Shaded(Clay,.98)},{.92*R,1.8,Shaded(Clay,.92)},{.92*R,Tall,Clay}},Sides);
        else
        {
            Spin(Mesh,Spot,{{.78*R,0.,Shaded(Clay,.7)},{.97*R,.26*Tall,Shaded(Clay,.94)},{R,.5*Tall,Clay},{.9*R,.74*Tall,Shaded(Clay,1.05)},
                     {.67*R,.93*Tall,Shaded(Clay,.88)},{.74*R,Tall,Shaded(Clay,.94)}},Sides);
            Spin(Mesh,Top,{{.6*Lid,-.6,Shaded(Wood,.5)},{.95*Lid,-.6,Shaded(Wood,.7)}},Sides);
        }
        Spin(Mesh,Top,{{.95*Lid,-.6,Shaded(Wood,.8)},{Lid,.5,Shaded(Wood,1.25)},{.88*Lid,1.8,Shaded(Wood,1.1)},{.26*Lid,2.4,Shaded(Wood,.8)},
                 {.29*Lid,3.5,Shaded(Wood,1.25)},{0.,4.,Shaded(Wood,1.15)}},Sides);
    }
    // A gilded ball on a short neck. R is the ball's.
    void Knob(int Id,V Foot,double R)
    {
        if(Ornate)Spin(Kit.Art(Id),Kit.At(Foot),{{.5*R,0.,Gilt},{.97*R,.58*R,Gilt},{.97*R,1.24*R,Gilt},{.57*R,1.78*R,Gilt},{0.,1.96*R,Gilt}},10);
    }
    // A paper lantern with the island's usual proportions. Hook is a point on the part that carries it.
    // The paper is one skin, which glows from a deep hem through to a bright heart.
    void Lantern(int Id,V Hook,double Drop,double R)
    {
        if(!Ornate)return;
        const V Heart=Hook-V(0,0,Drop+1.2*R),Mid=Kit.At(Heart);
        const int Sides=R<14.?8:10;
        const FPaint Hem(Reef::Dye(Tone.Lamp,.62f)),Warm=Blend(Hem,FPaint(Reef::Dye(0xffb840)),.66),Pale=Blend(Hem,FPaint(Reef::Dye(0xffce6a)),.43);
        const FPaint Collar(0x552837,.44f,.49f),Gold(0xfbd67d,.26f,.58f,1.f);
        FMesh& Mesh=Kit.Art(Id);
        Cord(Id,Hook,Heart+V(0,0,1.25*R),1.5,Iron);
        Spin(Mesh,Mid,{{.54*R,-1.2*R,Hem},{.86*R,-.94*R,Blend(Hem,Warm,.45)},{R,-.36*R,Warm},{.985*R,.2*R,Blend(Warm,Pale,.5)},
                       {.87*R,.74*R,Blend(Pale,Hem,.5)},{.49*R,1.15*R,Hem}},Sides);
        // A gold hoop and a dark cap at either end, and a drop below.
        Spin(Mesh,Mid,{{.9*R,-.95*R,Gold},{.94*R,-.83*R,Gold}},Sides);
        Spin(Mesh,Mid,{{.88*R,.78*R,Gold},{.79*R,.9*R,Gold}},Sides);
        Spin(Mesh,Mid,{{0.,-1.32*R,Collar},{.57*R,-1.26*R,Collar},{.61*R,-1.1*R,Collar}},Sides);
        Spin(Mesh,Mid,{{.61*R,1.05*R,Collar},{.57*R,1.21*R,Collar},{0.,1.27*R,Collar}},Sides);
        Spin(Mesh,Mid,{{0.,-1.87*R,Gold},{.1*R,-1.82*R,Gold},{.125*R,-1.46*R,Gold},{.05*R,-1.28*R,Gold}},5);
        Kit.Kindle(Id,Mid,R,Tone.Lamp);
    }
    // An iron arm with a blunt tip, on a stay that swells out below it.
    void Bracket(int Id,const FBay& F,V Root,double Reach,double R)
    {
        if(Ornate)
        {
            auto Mark=[&](double Out,double Up){return Kit.At(F.At(Root+V(Out,0,Up)));};
            const V Arm[]={Mark(-1.,0.),Mark(Reach-1.,0.),Mark(Reach+1.2,0.)};
            const V Stay[]={Mark(-1.,-.6*Reach),Mark(.3*Reach,-.46*Reach),Mark(.56*Reach,-.25*Reach),Mark(.74*Reach,0.)};
            Rope(Kit.Art(Id),Arm,5,[](int I){return I<2?2.6:0.;},[](int,const V&){return Iron;});
            Tube(Kit.Art(Id),Stay,4,Iron,[](int){return 1.9;});
        }
        Lantern(Id,F.At(Root+V(Reach-3.,0,0)),6.,R);
    }
    // Striped cloth. Breeze reads its sway from UV.X, none at the wall and most at the hem. A stripe is
    // one length of it, which sinks a little between the battens, rolls over the lip and ends in a
    // round scallop.
    void Awning(int Id,const FBay& F,double From,double To,double High,double Low,double Reach)
    {
        if(!Ornate)return;
        constexpr int Stripes=7;
        constexpr double Sway[]={0.,.04,.08,.2},Lobe[][3]={{.14,6.2,.24},{.5,9.75,.28},{.86,6.2,.24}};
        FMesh& Cloth=Kit.Ribbon(Id);
        const FBay W=World(F);
        // From the wall to the hem, out and up.
        const V2 Fall[]={V2(1.,High),V2(Reach*.5,(High+Low)*.5),V2(Reach,Low),V2(Reach,Low-13.)};
        auto Lean=[&](int I)
        {
            if(I<0 || I>2)return V2(0.,0.);
            const V2 Run=(Fall[I+1]-Fall[I]).GetSafeNormal();
            return V2(-Run.Y,Run.X);
        };
        auto Sew=[&](V Spot,const V& Face,const FPaint& Stripe,double Give)
        {
            Cloth.Vertex(W.At(Spot),Face,Stripe);
            Cloth.UV.Last().X=Give;
        };
        for(int K=0;K<Stripes;++K)
        {
            const double A=FMath::Lerp(From,To,double(K)/Stripes),B=FMath::Lerp(From,To,double(K+1)/Stripes);
            const FPaint& Stripe=K%2?Flour:Tone.Cloth;
            const int First=Cloth.P.Num();
            for(int I=0;I<4;++I)
            {
                const V2 Out=(Lean(I-1)+Lean(I)).GetSafeNormal();
                for(const double Y:{A,B})
                {
                    const double Slack=I==1?5.*sin(Pi*(Y-From)/(To-From)):0.;
                    Sew(V(Fall[I].X,Y,Fall[I].Y-Slack),W.Turn.RotateVector(V(Out.X,0,Out.Y)),Stripe,Sway[I]);
                }
                if(!I)continue;
                const int Above=First+2*I-2;
                Cloth.Tri(Above,Above+1,Above+3);
                Cloth.Tri(Above,Above+3,Above+2);
            }
            for(const auto& Spot:Lobe)Sew(V(Reach,FMath::Lerp(A,B,Spot[0]),Low-13.-Spot[1]),W.Turn.GetAxisX(),Stripe,Spot[2]);
            Cloth.Tri(First+6,First+7,First+10);
            Cloth.Tri(First+6,First+10,First+9);
            Cloth.Tri(First+6,First+9,First+8);
        }
        for(const double Y:{From+3.,To-3.})
        {
            Cord(Id,F.At(V(0,Y,Low-34.)),F.At(V(Reach-2.,Y,Low-2.)),1.9,Iron);
            Cord(Id,F.At(V(0,Y,High-3.)),F.At(V(Reach-2.,Y,Low-2.)),1.9,Iron);
        }
        Dowel(Id,F.At(V(Reach-2.,From,Low-2.)),F.At(V(Reach-2.,To,Low-2.)),1.9,Iron,5);
    }
    void Vane(int Id,V Foot,double Tall,double Size,double Yaw,int Kind);

    // A star, a sun or a toothed wheel cut from a board. A Crest gives every ray a ridge.
    void Star(int Id,const FBay& F,V Heart,int Points,double Long,double Short,double Deep,const FPaint& Hue,const FPaint& Edge,
              bool Both=false,double Crest=0.)
    {
        if(!Ornate)return;
        TArray<V,TInlineAllocator<40>> Outline;
        for(int K=0;K<2*Points;++K)
        {
            const double A=Quarter+K*Pi/Points,R=K%2?Short:Long;
            Outline.Add(Kit.At(F.At(Heart+V(0,R*cos(A),R*sin(A)))));
        }
        Plate(Kit.Art(Id),Outline,Kit.Turn(F.Turn).GetAxisX()*Deep,Hue,Edge,Both,Crest);
    }
    // Lime wash keeps a room bright, and a player's outline clear.
    void Wash(int Id,const FBay& F,V2 Low,V2 High){Dress(Id,F,V(-1,Low.X,Low.Y),V(1.2,High.X,High.Y),Tone.Plaster);}
    // Long and short stones up a corner. SX and SY point out of the building.
    void Quoins(int Id,V2 Corner,double SX,double SY,double Low,double High)
    {
        const FBay Plan(V::ZeroVector,0.);
        const int Count=FMath::Max(1,FMath::RoundToInt32((High-Low)/48.));
        for(int K=0;K<Count;++K)
        {
            const double Z=FMath::Lerp(Low,High,double(K)/Count),Top=FMath::Lerp(Low,High,double(K+1)/Count)-2.;
            const double Long=K%2?26.:52.,Deep=K%2?52.:26.;
            Dress(Id,Plan,V(Corner.X-SX*Long,Corner.Y-SY*Deep,Z),V(Corner.X+SX*5.,Corner.Y+SY*5.,Top),K%2?Tone.Pale:Tone.Stone);
        }
    }

    // A closed balustrade, 92 high. The face of the bay is its outer side. What looks like
    // cover is cover, up to the top of the handrail.
    void Railing(int Id,const FBay& F,double From,double To,double Foot,double Thick,bool Carts=false)
    {
        constexpr double Tall=92.;
        Kit.Block(Id,F.At(V(-Thick*.5,(From+To)*.5,Foot+Tall*.5)),V(Thick*.5,(To-From)*.5,Tall*.5),F.Turn);
        if(!Ornate)return;
        Dress(Id,F,V(1.5-Thick,From,Foot),V(-1.5,To,Foot+Tall-6.),Tone.Leaf);
        Dress(Id,F,V(-2.5-Thick,From,Foot+Tall-7.),V(2.5,To,Foot+Tall),Tone.Beam);
        Dress(Id,F,V(-1.-Thick,From,Foot),V(1,To,Foot+10.),Tone.Beam);
        const int Count=FMath::Max(1,FMath::RoundToInt32((To-From)/(Carts?150.:98.)));
        const double Step=(To-From)/Count,Z=Foot+47.5;
        for(int K=0;K<=Count;++K)
        {
            const double U=FMath::Clamp(From+K*Step,From+5.5,To-5.5);
            Dress(Id,F,V(-1.6-Thick,U-5.5,Foot+10.),V(1.6,U+5.5,Foot+Tall-7.),Tone.Beam);
        }
        if(Step<44.)return;
        const FBay Reverse=F.Set(V(-Thick,0,0),Q(V::UpVector,Pi));
        const double Wide=FMath::Min(Step*.5-9.,42.);
        for(int K=0;K<Count;++K)for(const bool Rear:{false,true})
        {
            const FBay& Side=Rear?Reverse:F;
            const double U=(Rear?-1.:1.)*(From+(K+.5)*Step);
            if(Carts && !Rear)
            {
                Disc(Id,Side,V(-.4,U,Z),30.,K%2?Tone.Cloth:Tone.Band,16);
                Wheel(Id,Side,V(-1.5,U,Z),35.,6.,Tone.Beam,Tone.Mark);
            }
            else if(Look==0)
            {
                Lath(Id,Side,V2(U-Wide,Foot+13.),V2(U+Wide,Foot+82.),8.,-2.,.9,Tone.Mark);
                Lath(Id,Side,V2(U-Wide,Foot+82.),V2(U+Wide,Foot+13.),8.,-2.,.4,Tone.Mark);
                Puck(Id,Side,V(-1.5,U,Z),7.5,4.,Gilt,8);
            }
            else if(Look==1)
            {
                Cutout(Id,Side,V(-2,U,Z),{{-.82,0},{0,-1},{.82,0},{0,1}},34.,2.6,Tone.Mark,Tone.Deep);
                Cutout(Id,Side,V(-1,U,Z),{{-.4,0},{0,-.5},{.4,0},{0,.5}},34.,3.2,Tone.Band,Tone.Deep);
            }
            else
            {
                Disc(Id,Side,V(-1.1,U,Foot+11.),FMath::Min(Wide,36.),Tone.Mark,12,0.,Pi);
                Disc(Id,Side,V(-.5,U,Foot+11.),FMath::Min(Wide,36.)*.46,Gilt,8,0.,Pi);
                for(int J=0;J<5;++J)
                {
                    const double A=Pi*(J+1)/6.;
                    Lath(Id,Side,V2(U+40.*cos(A),Foot+11.+40.*sin(A)),V2(U+66.*cos(A)*(J==2?1.:.8),Foot+11.+66.*sin(A)),4.6,-2.,.4,Tone.Mark);
                }
            }
        }
    }
    // Eight flat faces between two levels of the silo. R0 and R1 are from its axis to a flat.
    // They face the way a lathe would: out if Z1 is the higher, and up if R1 is the smaller.
    void Staves(int Id,double Z0,double Z1,double R0,double R1,const FPaint& One,const FPaint& Two)
    {
        if(!Ornate)return;
        const double Reach=1./cos(Pi/8.);
        for(int K=0;K<8;++K)
        {
            const double Mid=K*Pi/4.;
            auto Mark=[&](double Side,double R,double Z)
            {
                const double A=Mid+Side*Pi/8.;
                return Kit.At(Silo+V(cos(A)*R*Reach,sin(A)*R*Reach,Z));
            };
            const V Toward=Kit.Turn().RotateVector(V(cos(Mid)*(Z1-Z0),sin(Mid)*(Z1-Z0),R0-R1));
            Facet(Kit.Art(Id),Mark(-1,R0,Z0),Mark(1,R0,Z0),Mark(1,R1,Z1),Mark(-1,R1,Z1),K%2?Two:One,Toward);
        }
    }
    // A hoop round the silo. Its upper edge is worn to a slope that catches the light.
    void Girdle(int Id,double Z,double High,double R,const FPaint& Hue)
    {
        constexpr double Worn=1.6;
        Staves(Id,Z,Z+High-Worn,R,R,Hue,Hue);
        Staves(Id,Z+High-Worn,Z+High,R,R-Worn,Hue,Hue);
        Staves(Id,Z+High,Z+High,R-Worn,Core-2.,Hue,Hue);
        Staves(Id,Z,Z,Core-2.,R,Hue,Hue);
    }
    // Eight leaning colliders just inside a tier of the silo's cap.
    void Tier(int Id,double Z0,double Z1,double R0,double R1)
    {
        const double Fall=atan2(Z1-Z0,R0-R1),Mid=(R0+R1)*.5;
        for(int K=0;K<8;++K)
        {
            const double A=K*Pi/4.;
            const FBay F=FBay(Silo+V(cos(A)*Mid,sin(A)*Mid,(Z0+Z1)*.5),A-Quarter).Set(V::ZeroVector,Q(V::ForwardVector,-Fall));
            Kit.Block(Id,F.At(V(0,0,-7)),V(Mid*tan(Pi/8.)+5.,V2(R0-R1,Z1-Z0).Size()*.5,7),F.Turn);
        }
    }

    // The colour of one tile. The pattern is bold enough to be read from the air.
    const FPaint& Glazed(int Row,int Col,int Cols)
    {
        const int Off=FMath::Abs(2*Col-Cols+1)/2;
        const bool Marked=Look==0?(Row+Off)%5==2:                       // chevrons
                          Look==1?(Row+Col)%6==3 || (Row-Col+60)%6==3:  // lozenges
                          Row%5==2 || (Row%5==3 && Col%2==0);           // battlements
        if(Marked)return Tone.Mark;
        const double Luck=Dice.FRand();
        return Luck<.2?Tone.RoofPale:Luck<.36?Tone.RoofDeep:Tone.Roof;
    }
    // One side of a ridge. X runs along it, Y down the slope and Z out of it.
    static FBay Pitch(double S,V Top,double Angle)
    {
        return FBay(Top,S>0.?0.:Pi).Set(V::ZeroVector,Q(V::ForwardVector,-Angle));
    }
    // Lapped tiles with clipped corners. Long is half the length, and Thick the slab below.
    void Tiles(int Id,const FBay& F,double Long,double Down,double Thick,int Rows,int Cols,int Shift=0)
    {
        if(!Ornate)return;
        FMesh& Mesh=Kit.Art(Id);
        const FBay W=World(F);
        const V Sky=W.Turn.GetAxisZ(),Fall=W.Turn.GetAxisY();
        const double Wide=2.*Long/Cols,Step=Down/Rows;
        for(int Row=0;Row<Rows;++Row)
        {
            const bool Odd=(Row+Shift)%2!=0;
            for(int Col=0;Col<Cols+(Odd?1:0);++Col)
            {
                const double U0=FMath::Max(-Long,-Long+(Col-(Odd?.5:0.))*Wide);
                const double U1=FMath::Min(Long,-Long+(Col+(Odd?.5:1.))*Wide);
                const double D0=Row*Step-(Row?3.:0.),D1=(Row+1)*Step+5.;
                const double Head=Thick+.6,Butt=Thick+Roll(6.2,7.6),Cut=FMath::Min(12.,(U1-U0)*.28);
                auto Mark=[&](double U,double D){return W.At(V(U,D,FMath::Lerp(Head,Butt,(D-D0)/(D1-D0))));};
                const V Rim[]={Mark(U0+.5,D0),Mark(U1-.5,D0),Mark(U1-.5,D1-Cut),Mark(U1-Cut,D1),Mark(U0+Cut,D1),Mark(U0+.5,D1-Cut)};
                const V Out=((Rim[1]-Rim[0])^(Rim[2]-Rim[0])).GetSafeNormal();
                const FPaint& Hue=Glazed(Row+Shift,Col,Cols);
                const int K=Mesh.P.Num();
                for(const V& Spot:Rim)Mesh.Vertex(Spot,Out,Hue);
                for(int I=1;I<5;++I)Mesh.Tri(K,K+I+1,K+I);
                for(int I=2;I<5;++I)Facet(Mesh,Rim[I],Rim[I+1],Rim[I+1]-Sky*6.,Rim[I]-Sky*6.,Hue,Fall);
            }
        }
    }
};

// A hand painted vane: a rod, an arrow and something that rides on it. Size is half its length.
// Kinds 0 to 2 are a cockerel, a hare and a goose. Kinds 3 to 5 are a sun, a star and a tulip.
void FMill::Vane(int Id,V Foot,double Tall,double Size,double Yaw,int Kind)
{
    if(!Ornate)return;
    const FBay F(Foot+V(0,0,Tall),Yaw);
    const V Pole[]={Kit.At(Foot),Kit.At(F.Base+V(0,0,Size*.16-2.)),Kit.At(F.Base+V(0,0,Size*.16))};
    Rope(Kit.Art(Id),Pole,6,[](int I){return I<2?2.8:0.;},[](int,const V&){return Iron;});
    Kit.Art(Id).Globe(Kit.At(Foot+V(0,0,Tall*.45)),V(Size*.12),Gilt,8);
    Dress(Id,F,V(-1.6,-Size*.9,-1.8),V(1.6,Size*.9,1.8),Iron);
    Cutout(Id,F,V(-2,Size*.9,0),{{0,-.15},{.34,0},{0,.15}},Size,4.,Gilt,Tone.Beam,true);
    Cutout(Id,F,V(-2,-Size*.9,0),{{0,0},{-.1,.16},{-.34,.16},{-.24,0},{-.34,-.16},{-.1,-.16}},Size,4.,Tone.Band,Tone.Beam,true);
    // Pieces overlap at different depths, so that no two faces share a plane.
    auto Piece=[&](double Deep,const FPaint& Hue,std::initializer_list<V2> Marks)
    {
        Figure(Id,F,V(-Deep*.5,0,Size*.36),Marks,Size,Deep,Hue,Tone.Beam);
    };
    if(Kind==0)
    {
        for(int K=0;K<4;++K)
        {
            // Each tail feather is a sickle with a point at both ends.
            const double A=1.75+K*.42,Long=.78-.06*K;
            const V2 Way(cos(A),sin(A)),Aside(-Way.Y,Way.X),Root(-.26,.16),Tip=Root+Way*Long;
            Piece(2.+K*.7,K%2?Tone.RoofPale:Tone.Band,{Root,Root,Root+Way*(Long*.55)+Aside*.15,Tip,Tip,Root+Way*(Long*.6)-Aside*.1});
        }
        Piece(5.,Tone.Mark,{{-.44,.26},{-.3,-.02},{.02,-.16},{.32,-.04},{.44,.24},{.2,.34},{-.12,.24}});
        Piece(6.,Tone.Mark,{{.16,.1},{.42,.1},{.6,.56},{.54,.74},{.36,.7},{.3,.42}});
        Piece(7.,Tone.Roof,{{-.24,.2},{-.24,.2},{-.02,-.04},{.26,.06},{.12,.22}});
        Piece(4.,Gilt,{{.55,.7},{.78,.6},{.78,.6},{.57,.54}});
        Piece(4.4,Tone.RoofDeep,{{.54,.54},{.62,.46},{.56,.34},{.48,.44}});
        for(int K=0;K<3;++K)
        {
            const double Y=.36+.1*K,Z=.76+(K==1?.06:0.);
            Piece(4.+K*.4,Tone.RoofDeep,{{Y-.08,Z},{Y,Z-.08},{Y+.08,Z},{Y,Z+.12}});
        }
        for(const double Y:{-.08,.12})Dress(Id,F,V(-1.2,(Y-.02)*Size,0),V(1.2,(Y+.02)*Size,Size*.26),Gilt);
    }
    else if(Kind==1)
    {
        Piece(3.,Tone.Trim,{{.02,.3},{.1,.34},{-.16,.84},{-.27,.76}});
        Piece(4.,Tone.Shade,{{.3,.12},{.44,.18},{.86,-.12},{.8,-.2}});
        Piece(5.,Tone.Mark,{{-.6,.16},{-.44,-.04},{0,-.06},{.4,.06},{.48,.28},{.1,.36},{-.34,.34}});
        Piece(6.,Tone.Shade,{{-.56,.22},{-.32,.04},{-.72,-.24},{-.92,-.2}});
        Piece(6.4,Tone.Mark,{{.34,.24},{.5,.14},{.76,.28},{.68,.44},{.44,.46}});
        Piece(3.6,Tone.Mark,{{.44,.42},{.54,.44},{.32,.94},{.2,.88}});
        Piece(3.4,Flour,{{-.7,.24},{-.6,.14},{-.5,.24},{-.6,.36}});
        Dress(Id,F,V(-1.2,-Size*.03,0),V(1.2,Size*.03,Size*.32),Gilt);
    }
    else if(Kind==2)
    {
        Piece(3.,Tone.Band,{{0,.1},{.3,.08},{.3,.68},{.12,.74}});
        Piece(4.,Tone.Leaf,{{-.44,.06},{-.3,-.06},{-.8,-.1},{-.78,.06}});
        Piece(5.,Tone.Mark,{{-.5,.04},{-.1,-.14},{.34,-.04},{.44,.1},{.1,.2}});
        Piece(4.4,Tone.Mark,{{.3,-.02},{.4,.12},{.84,.32},{.9,.22}});
        Piece(6.,Flour,{{.8,.2},{.96,.18},{1.02,.3},{.88,.38}});
        Piece(3.6,Gilt,{{.97,.32},{1.18,.2},{1.18,.2},{.96,.19}});
        Piece(7.,Flour,{{-.18,.1},{.22,.1},{-.1,.86},{-.36,.78}});
        Dress(Id,F,V(-1.2,-Size*.03,0),V(1.2,Size*.03,Size*.3),Gilt);
    }
    else if(Kind==3)
    {
        // The heart of either lies well clear of the ridges below it.
        Star(Id,F,V(-2,0,Size*.42),10,Size*.52,Size*.32,4.,Gilt,Tone.Beam,true,1.6);
        Star(Id,F,V(-3.4,0,Size*.42),8,Size*.27,Size*.25,6.8,Tone.RoofPale,Tone.Beam,true,1.2);
    }
    else if(Kind==4)
    {
        Star(Id,F,V(-2,0,Size*.44),5,Size*.56,Size*.24,4.,Tone.Mark,Tone.Beam,true,2.2);
        Star(Id,F,V(-3.8,0,Size*.44),5,Size*.26,Size*.12,7.6,Tone.Leaf,Tone.Beam,true,1.6);
    }
    else
    {
        // The petals run up to sharp points, with sharp clefts between them.
        Piece(4.,Tone.Leaf,{{0,-.34},{.3,-.02},{.36,.44},{.36,.44},{.16,.24},{.16,.24},{0,.54},{0,.54},{-.16,.24},{-.16,.24},{-.36,.44},{-.36,.44},{-.3,-.02}});
        Piece(6.6,Tone.Petal,{{0,-.2},{.13,.06},{0,.34},{0,.34},{-.13,.06}});
    }
}

// ---- The stone mill -------------------------------------------------------------------

void FMill::Stone()
{
    // One frame for each face. Along runs +Y on the street and hall faces, and -Y on the
    // inner and kitchen ones. It is +X on the two that look to -Y, and -X on the other two.
    const FBay Street(V(500,0,0),0.),Inner(V(470,0,0),Pi);
    const FBay South(V(0,-470,0),-Quarter),SouthIn(V(0,-440,0),Quarter);
    const FBay North(V(0,430,0),Quarter),NorthIn(V(0,400,0),-Quarter);
    const FBay Hall(V(-100,0,0),0.),Kitchen(V(-130,0,0),Pi);

    // The street front. Every wall is a root, so that a breach stays a local breach.
    const int Shop=Part(EPart::Masonry),Blind=Part(EPart::Masonry);
    On.Front[0]=Shop;
    On.Front[1]=Blind;
    Mass(Shop,V(470,-470,-24),V(500,-420,Joist),Tone.Stone);
    Mass(Shop,V(470,-420,-24),V(500,-250,100),Tone.Stone);
    Mass(Shop,V(470,-420,232),V(500,-250,Joist),Tone.Stone);
    Mass(Shop,V(470,-250,-24),V(500,-120,Joist),Tone.Stone);
    Mass(Blind,V(470,120,-24),V(500,430,Joist),Tone.Stone);
    const int Arch=On.Arch=Part(EPart::Masonry,{Shop,Blind});
    Mass(Arch,V(470,-120,Lintel),V(500,120,Joist),Tone.Stone);

    Dress(Shop,Street,V(-1,-470,-8),V(7,-122,38),Tone.Dark);
    Dress(Blind,Street,V(-1,122,-8),V(7,430,38),Tone.Dark);
    Quoins(Shop,V2(500,-470),1.,-1.,38.,286.);
    Quoins(Blind,V2(500,430),1.,1.,38.,286.);
    Ashlar(Shop,Street,V2(-416,40),V2(-250,90),.9);
    Ashlar(Blind,Street,V2(246,40),V2(376,88),.8);
    Ashlar(Blind,Street,V2(244,226),V2(286,284),1.);

    // A flat arch of nine stones over a sunrise, with a gilded ear on the key.
    if(Ornate)
    {
        const V2 Root(0,102);
        for(int K=-4;K<=4;++K)
        {
            const double A=K*.166;
            const V2 Mid=Root+V2(sin(A),cos(A))*(K?222.:228.);
            Kit.Box(Arch,Street.At(V(K?4.5:7.,Mid.X,Mid.Y)),V(K?6.:9.,K?17.4:19.,K?21.:30.),K%2?Tone.Dark:Tone.Pale,
                    Q(V::ForwardVector,-A));
        }
        TArray<V,TInlineAllocator<16>> Sunrise;
        for(int K=0;K<=8;++K)
        {
            const double A=(K-4)*.16;
            Sunrise.Add(Kit.At(Street.At(V(0,200.*sin(A),102.+200.*cos(A)))));
        }
        Plate(Kit.Art(Arch),Sunrise,Kit.Turn().GetAxisX()*2.4,Tone.Leaf,Tone.Deep,false);
        for(int K=-3;K<=3;++K)
        {
            const double A=K*.36;
            Lath(Arch,Street,V2(12.*sin(A),265.+5.*cos(A)),V2((70.-FMath::Abs(K)*2.+K*K*4.)*sin(A),265.+30.*cos(A)),5.,1.,4.4,Gilt);
        }
    }
    Ear(Arch,Street,V(16.6,0,303),Quarter,46.,Gilt);
    Dress(Arch,Street,V(-32,-120,Lintel-3.),V(4,120,Lintel+1.),Tone.Beam);
    for(const double S:{-1.,1.})
    {
        const int Id=S<0.?Shop:Blind;
        Dress(Id,Street,V(-33,S*119.,0),V(6,S*127.,Lintel),Tone.Beam);
        Door(Id,Street,V2(FMath::Min(S*128.,S*240.),6),V2(FMath::Max(S*128.,S*240.),254),1.,5.,Tone.Leaf,Tone.Deep,4,false);
        for(const double Z:{46.,206.})Dress(Id,Street,V(5,S*130.,Z),V(9.6,S*196.,Z+7.),Iron);
        Bracket(Id,Street,V(0,S*176.,280),46.,15.);
    }

    // The shop front: a shelf of bread under a striped awning.
    Surround(Shop,Street,V2(-420,100),V2(-250,232),9.,-1.,5.6,Tone.Beam);
    Surround(Shop,Inner,V2(250,100),V2(420,232),9.,-1.,4.4,Tone.Beam);
    Dress(Shop,Street,V(-31,-420.5,101),V(0,-418,232),Tone.Trim);
    Dress(Shop,Street,V(-31,-252,101),V(0,-249.5,232),Tone.Trim);
    Dress(Shop,Street,V(-31,-420,230),V(0,-250,232.5),Tone.Trim);
    Dress(Shop,Street,V(-32,-432,95),V(38,-238,101.4),Tone.Board);
    for(const double Y:{-412.,-258.})Spar(Shop,Street.At(V(2,Y,58)),Street.At(V(32,Y,95)),7.,7.,Tone.Beam);
    // The street sees these first, so no two of them are the same shape.
    constexpr ELoaf Show[]={ELoaf::Slashed,ELoaf::Split,ELoaf::Crossed,ELoaf::Plaited};
    for(int K=0;K<4;++K)
        Bread(Shop,Street.At(V(18.+3.*(K%2),-404.+K*46.,101.4)),18.,.9+.35*K,K%2?Toast:Crust,K==2?.8:.44,Show[K]);
    Awning(Shop,Street,-442.,-234.,284.,240.,98.);
    Window(Blind,Street,V2(292,112),V2(378,206),30.,true,true);

    // Inner faces. The lower courses stay bare, where sacks rub.
    Wash(Shop,Inner,V2(120,44),V2(241,286));
    Wash(Shop,Inner,V2(259,44),V2(411,90));
    Wash(Blind,Inner,V2(-283,44),V2(-122,286));
    Wash(Blind,Inner,V2(-400,44),V2(-387,286));

    // The -Y wall. Most of its outer face is behind the street stair.
    for(int K=0;K<2;++K)
    {
        const double From=K?190.:-100.,To=K?470.:190.;
        const int Id=On.South[K]=Part(EPart::Masonry);
        Mass(Id,V(From,-470,-24),V(To,-440,Joist),Tone.Stone);
        Wash(Id,SouthIn,V2(-To,44),V2(-FMath::Max(From,-99.),286));
        for(int J=0;J<2;++J)
            Dress(Id,SouthIn,V(0,-To+(K?0.:8.)+J*(To-From-22.),0),V(9,-To+(K?14.:22.)+J*(To-From-22.),288),Tone.Beam);
    }
    Dress(On.South[0],South,V(-1,-100,-8),V(7,0,38),Tone.Dark);
    Ashlar(On.South[0],South,V2(-74,40),V2(0,284),.7);
    // Shelves of jars and meal tins.
    for(int J=0;J<2;++J)
    {
        const double Z=128.+J*56.;
        Dress(On.South[1],SouthIn,V(0,-412,Z),V(21,-226,Z+5.),Tone.Board);
        for(const double U:{-398.,-240.})Dress(On.South[1],SouthIn,V(0,U-3.,Z-17.),V(15,U+3.,Z),Tone.Beam);
        for(int K=0;Ornate && K<6;++K)
        {
            // Two crocks to every tin.
            const double R=Roll(6.5,10.),Tall=Roll(16.,29.);
            const FPaint& Clay=(K+J)%3==0?Tone.Leaf:(K+J)%3==1?Tone.Pale:Tone.Shade;
            Jar(On.South[1],SouthIn.At(V(11,-394.+K*31.,Z+5.)),R,Tall,Clay,(K+J)%3==1);
        }
    }

    // The +Y wall has the loading door, 230 wide. Its leaf hangs open on an iron rail.
    const int Yardside=On.North=Part(EPart::Masonry);
    Mass(Yardside,V(150,400,-24),V(470,430,Joist),Tone.Stone);
    Mass(Yardside,V(-80,400,Lintel),V(150,430,Joist),Tone.Stone);
    Dress(Yardside,North,V(-1,-500,-8),V(7,-152,38),Tone.Dark);
    Ashlar(Yardside,North,V2(-446,40),V2(-296,104),.85);
    Ashlar(Yardside,North,V2(-320,110),V2(-296,284),.9);
    Ashlar(Yardside,North,V2(-446,110),V2(-428,284),.9);
    Window(Yardside,North,V2(-416,122),V2(-332,206),30.,false,false);
    Door(Yardside,North,V2(-286,8),V2(-160,256),5.,5.,Tone.Leaf,Tone.Deep,4,true);
    Dress(Yardside,North,V(4,-292,263),V(9,84,269),Iron);
    for(const double U:{-268.,-180.})
    {
        Dress(Yardside,North,V(9,U-4.,246),V(12.6,U+4.,272),Iron);
        Puck(Yardside,North,V(8,U,266),9.,6.,Iron,8);
    }
    Dress(Yardside,North,V(-33,-158,0),V(6,-149,Lintel),Tone.Beam);
    Dress(Yardside,North,V(-33,-150,Lintel-3.),V(4,80,Lintel+1.),Tone.Beam);
    Wash(Yardside,NorthIn,V2(159,44),V2(323,286));
    Wash(Yardside,NorthIn,V2(425,44),V2(470,286));

    // Between mill and bakehouse, with the inner door 230 wide.
    const int Niche=Part(EPart::Masonry),Middle=Part(EPart::Masonry),Corner=Part(EPart::Masonry);
    On.Party[0]=Niche;
    On.Party[1]=Middle;
    On.Party[2]=Corner;
    Mass(Niche,V(-130,-470,-24),V(-100,-330,Joist),Tone.Stone);
    Mass(Niche,V(-130,-330,Lintel),V(-100,-100,Joist),Tone.Stone);
    Mass(Middle,V(-130,-100,-24),V(-100,165,Joist),Tone.Stone);
    Mass(Corner,V(-130,165,-24),V(-100,430,Joist),Tone.Stone);
    Mass(Corner,V(-100,400,-24),V(-80,430,Joist),Tone.Stone);
    Quoins(Niche,V2(-130,-470),-1.,-1.,0.,286.);
    Quoins(Corner,V2(-130,430),-1.,1.,0.,286.);
    Wash(Niche,Hall,V2(-439,44),V2(-339,286));
    Wash(Middle,Hall,V2(-91,44),V2(165,286));
    Wash(Corner,Hall,V2(165,44),V2(399,286));
    Dress(Niche,Kitchen,V(-1,339,0),V(1.4,360,288),Tone.Plaster);
    Dress(Middle,Kitchen,V(-1,-165,0),V(1.4,91,288),Tone.Plaster);
    Dress(Corner,Kitchen,V(-1,-360,0),V(1.4,-165,288),Tone.Plaster);
    for(const bool Back:{false,true})
    {
        const FBay& F=Back?Kitchen:Hall;
        const double S=Back?-1.:1.;
        Dress(Niche,F,V(-16,S*-331.,0),V(6,S*-341.,Lintel+12.),Tone.Beam);
        Dress(Middle,F,V(-16,S*-99.,0),V(6,S*-89.,Lintel+12.),Tone.Beam);
        Dress(Niche,F,V(-16,S*-341.,Lintel-3.),V(8,S*-89.,Lintel+13.),Tone.Beam);
        Ear(Niche,F,V(9,S*-215.-24.,Lintel+5.),0.,46.,Gilt);
    }
    Wash(Niche,Hall,V2(-341,Lintel+13.),V2(-89,286));
    Dress(Niche,Kitchen,V(-1,89,Lintel+13.),V(1.4,341,288),Tone.Plaster);
    Dress(Corner,North,V(-33,79,0),V(6,88,Lintel),Tone.Beam);
    Bracket(Corner,North,V(0,108,276),40.,13.);

    // One post stands under the crossing of the four patio slabs.
    On.Post=Part(EPart::Timber);
    Mass(On.Post,V(178,-32,-24),V(202,-8,Joist),Tone.Beam);
    const FBay Plan(V::ZeroVector,0.);
    Dress(On.Post,Plan,V(169,-41,-6),V(211,1,24),Tone.Dark);
    Dress(On.Post,Plan,V(171,-39,276),V(209,-1,Joist-.5),Tone.Trim);
    for(const double S:{-1.,1.})
    {
        Spar(On.Post,V(190,-20.+S*8.,208),V(190,-20.+S*74.,284),11.,13.,Tone.Trim);
        Spar(On.Post,V(190.+S*8.,-20,208),V(190.+S*74.,-20,284),11.,13.,Tone.Trim);
    }
}

// ---- The bakehouse --------------------------------------------------------------------

void FMill::Bakehouse()
{
    const FBay Plan(V::ZeroVector,0.),Yardward(V(-760,0,0),Pi);     // along runs -Y
    const FPaint Lime=Tone.Plaster;

    // The rear wall, with the yard door 230 wide.
    const int Hearth=Part(EPart::Timber,{},190),Gate=Part(EPart::Timber,{},190);
    On.Rear[0]=Hearth;
    On.Rear[1]=Gate;
    Mass(Hearth,V(-760,-390,-24),V(-730,-60,Joist),Lime);
    Mass(Gate,V(-760,-60,-24),V(-730,100,Joist),Lime);
    Mass(Gate,V(-760,330,-24),V(-730,390,Joist),Lime);
    Mass(Gate,V(-760,100,Lintel),V(-730,330,Joist),Lime);
    Dress(Hearth,Yardward,V(-1,60,-8),V(7,396,46),Tone.Stone);
    Dress(Gate,Yardward,V(-1,-100,-8),V(7,60,46),Tone.Stone);
    Dress(Gate,Yardward,V(-1,-396,-8),V(7,-330,46),Tone.Stone);
    Timbering(Hearth,Yardward,V2(60,46),V2(390,288),3);
    Timbering(Gate,Yardward,V2(-390,46),V2(-330,288),1,13.);
    Dress(Gate,Yardward,V(-1,-100,46),V(4.6,60,59),Tone.Beam);
    Lath(Hearth,Yardward,V2(290,62),V2(371,272),12.,-1.,3.7,Tone.Beam);
    Lath(Hearth,Yardward,V2(160,62),V2(79,272),12.,-1.,3.7,Tone.Beam);
    Dress(Gate,Yardward,V(-33,-339,0),V(7,-329,Lintel+13.),Tone.Beam);
    Dress(Gate,Yardward,V(-33,-101,0),V(7,-91,Lintel+13.),Tone.Beam);
    Dress(Gate,Yardward,V(-33,-339,Lintel-3.),V(8,-91,Lintel+13.),Tone.Beam);
    // The yard door slides on a rail as well.
    Door(Gate,Yardward,V2(-86,8),V2(52,254),5.,5.,Tone.Leaf,Tone.Deep,5,true);
    Dress(Gate,Yardward,V(8,-326,277),V(12,56,283),Iron);
    for(const double U:{-66.,32.})
    {
        Dress(Gate,Yardward,V(10,U-4.,244),V(13.6,U+4.,284),Iron);
        Puck(Gate,Yardward,V(11,U,280),9.,5.,Iron,8);
    }

    // A tiled hood over the way in. Its lip is 265 off the ground.
    const FBay Hood=FBay(V(-756,215,300),Quarter).Set(V::ZeroVector,Q(V::ForwardVector,-.3));
    Kit.Solid(Gate,Hood.At(V(0,59,5)),V(146,59,5),Tone.RoofDeep,Hood.Turn);
    Tiles(Gate,Hood,146.,118.,10.,3,6);
    Dress(Gate,Hood,V(-148,112,-5),V(148,121,17),Tone.Trim);
    for(const double Y:{84.,346.})
    {
        Spar(Gate,V(-758,Y,198),V(-848,Y,268),10.,11.,Tone.Beam);
        Spar(Gate,V(-756,Y,292),V(-862,Y,260),9.,10.,Tone.Beam);
    }
    Lantern(Gate,V(-846,84,262),6.,13.);

    // The long sides. Each floor strip above ends on the same line as a wall below.
    for(int S=0;S<2;++S)
    {
        const double Sign=S?1.:-1.;
        const FBay Outside(V(0,Sign*390.,0),Sign*Quarter),Inside(V(0,Sign*360.,0),-Sign*Quarter);
        // The mark along the outer face of a place on X.
        auto Along=[Sign](double X){return -Sign*X;};
        for(int E=0;E<2;++E)
        {
            const double From=E?-480.:-730.,To=E?-130.:-480.,Edge=E?-480.:-760.;
            const int Id=On.Side[S][E]=Part(EPart::Timber,{},180);
            Mass(Id,V(From,Sign*360.,-24),V(To,Sign*390.,Joist),Lime);
            const double Least=FMath::Min(Along(Edge),Along(To)),Most=FMath::Max(Along(Edge),Along(To));
            Dress(Id,Outside,V(-1,Least,-8),V(7,Most,46),Tone.Stone);
            Timbering(Id,Outside,V2(Least,46),V2(Most,288),1);
            if(E)
                for(const double Aside:{-1.,1.})
                    Lath(Id,Outside,V2(Along(-305.+Aside*156.),60),V2(Along(-305.+Aside*98.),274),12.,-1.,3.7,Tone.Beam);
            const double Mid=Along(E?-305.:-612.);
            Window(Id,Outside,V2(Mid-40.,126),V2(Mid+40.,204),30.,true,true);
            for(const double X:{From+10.,To-10.})
                Dress(Id,Inside,V(-1,-Along(X)-8.,0),V(8,-Along(X)+8.,288),Tone.Beam);
            Dress(Id,Inside,V(-1,-FMath::Max(Along(From),Along(To)),0),V(3,-FMath::Min(Along(From),Along(To)),34),Tone.Trim);
        }
    }
    // Cooling racks over the way to the chest. They are shallow and stand clear of it.
    const FBay Rack(V(0,360,0),-Quarter);
    for(int J=0;J<2;++J)
    {
        const double Z=132.+J*50.;
        Dress(On.Side[1][0],Rack,V(0,-566,Z),V(23,-492,Z+4.),Tone.Board);
        for(const double U:{-560.,-498.})Dress(On.Side[1][0],Rack,V(0,U-2.5,Z-15.),V(17,U+2.5,Z),Tone.Beam);
        for(int K=0;K<2;++K)
            Bread(On.Side[1][0],Rack.At(V(12,-547.+K*36.,Z+4.)),16.,.25,K==J?Toast:Crust,.5,K==J?ELoaf::Split:ELoaf::Slashed);
    }

    // The flue stands clear of the back wall and goes up through the eaves.
    const int Flue=Part(EPart::Masonry,{},330),Chimney=Part(EPart::Masonry,{Flue},260);
    On.Stack[0]=Flue;
    On.Stack[1]=Chimney;
    Mass(Flue,V(-850,-250,-24),V(-759,-130,560),Tone.Stone);
    Mass(Chimney,V(-846,-246,560),V(-759,-134,1040),Tone.Stone);
    Dress(Flue,Plan,V(-862,-262,-8),V(-759,-118,120),Tone.Dark);
    Dress(Flue,Plan,V(-857,-257,120),V(-759,-123,136),Tone.Pale);
    for(const double S:{-1.,1.})
    {
        Quoins(Flue,V2(-850,-190.+S*60.),-1.,S,136.,552.);
        Quoins(Chimney,V2(-846,-190.+S*56.),-1.,S,568.,1032.);
    }
    Dress(Chimney,Plan,V(-856,-256,1036),V(-749,-124,1052),Tone.Dark);
    Dress(Chimney,Plan,V(-862,-262,1052),V(-743,-118,1070),Tone.Pale);
    if(Ornate)
        for(const double Y:{-222.,-158.})
            Spin(Kit.Art(Chimney),Kit.At(V(-803,Y,1070)),{{20.,0.,Tone.Roof},{14.,41.,Tone.Roof},{19.,46.,Tone.RoofDeep},
                 {18.,52.,Tone.RoofDeep},{0.,47.,Soot}},10);
}

// ---- Floors ---------------------------------------------------------------------------

void FMill::Decks()
{
    const FBay Plan(V::ZeroVector,0.),Street(V(500,0,0),0.),North(V(0,430,0),Quarter);

    // The patio lies on the mill. Its four slabs are laid like parquet.
    const int Below[2][2][4]=
    {
        {{On.South[0],On.Party[0],On.Party[1],On.Post},{On.South[1],On.Front[0],On.Arch,On.Post}},
        {{On.Party[1],On.Party[2],On.North,On.Post},{On.North,On.Front[1],On.Arch,On.Post}}
    };
    for(int S=0;S<2;++S)for(int E=0;E<2;++E)
    {
        const double X0=E?190.:-115.,X1=E?500.:190.,Y0=S?-20.:-470.,Y1=S?430.:-20.;
        const int Id=On.Patio[S][E]=Part(EPart::Floor,{},210);
        for(const int Support:Below[S][E])Kit.RestOn(Id,Support);
        Boards(Id,V(X0,Y0,Joist),V(X1,Y1,Deck),(S+E)%2==0,Honey,Amberwood);
        for(int K=0;K<3;++K)
        {
            const double Y=FMath::Lerp(S?-20.:-440.,S?400.:-20.,(K+.5)/3.);
            Dress(Id,Plan,V(E?203.:-99.,Y-8.,273),V(E?469.:177.,Y+8.,Joist+1.),Tone.Beam);
        }
        // A string course ties the slabs to the stone below. It stops at the arch.
        if(E)
        {
            const double Near=S?150.:-476.,Far=S?436.:-150.;
            Dress(Id,Street,V(-1,Near,287),V(5.6,Far,304),Tone.Pale);
            Dress(Id,Street,V(-1,Near,304),V(8.4,Far,314),Tone.Trim);
        }
        if(S)
        {
            Dress(Id,North,V(-1,E?-500.:-190.,287),V(5.6,E?-190.:100.,304),Tone.Pale);
            Dress(Id,North,V(-1,E?-508.:-190.,304),V(8.4,E?-190.:100.,314),Tone.Trim);
        }
    }
    // Lamps hang from a beam, over furniture, where nobody walks.
    Lantern(On.Patio[0][1],V(440,-370,275),8.,16.);
    Lantern(On.Patio[1][0],V(-50,190,275),8.,14.);

    // The granary floor, in three strips across the house. A chest stands well inside the first.
    On.Loft[0]=Part(EPart::Floor,{On.Rear[0],On.Rear[1],On.Side[0][0],On.Side[1][0]},200);
    On.Loft[1]=Part(EPart::Floor,{On.Side[0][1],On.Side[1][1]},200);
    On.Loft[2]=Part(EPart::Floor,{On.Side[0][1],On.Side[1][1],On.Party[0],On.Party[1],On.Party[2]},200);
    constexpr double Cut[]={-760.,-480.,-300.,-115.};
    for(int K=0;K<3;++K)
    {
        const int Id=On.Loft[K];
        Boards(Id,V(Cut[K],-390,Joist),V(Cut[K+1],390,Deck),true,Amberwood,Tone.Board);
        const int Beams=K?2:3;
        for(int J=0;J<Beams;++J)
        {
            const double X=FMath::Lerp(K?Cut[K]:-730.,K==2?-130.:Cut[K+1],(J+.5)/Beams);
            Dress(Id,Plan,V(X-8.,-360,271),V(X+8.,360,Joist+1.),Tone.Beam);
        }
        // The jetty: a painted band with a pale bead.
        const double End=K==2?-130.:Cut[K+1];
        for(const double S:{-1.,1.})
        {
            Dress(Id,Plan,V(Cut[K],S*389.,286),V(End,S*396.,316),Tone.Leaf);
            Dress(Id,Plan,V(Cut[K],S*395.,297),V(End,S*398.,304),Tone.Mark);
        }
        if(K)continue;
        Dress(Id,Plan,V(-766,-396,286),V(-759,396,316),Tone.Leaf);
        Dress(Id,Plan,V(-768,-398,297),V(-765,398,304),Tone.Mark);
    }
    Lantern(On.Loft[1],V(-435,-15,272),8.,16.);
}

// ---- The granary, under the flared gable ----------------------------------------------

void FMill::Granary()
{
    const FBay Fore(V(-100,0,0),0.),Aft(V(-760,0,0),Pi);
    const FBay ForeIn(V(-130,0,0),Pi),AftIn(V(-730,0,0),0.);

    // Low walls under the eaves. Their tops run up into the flare, so no light shows.
    for(int S=0;S<2;++S)
    {
        const double Sign=S?1.:-1.;
        const FBay Outside(V(0,Sign*390.,0),Sign*Quarter),Inside(V(0,Sign*360.,0),-Sign*Quarter);
        for(int E=0;E<2;++E)
        {
            const double From=E?-480.:-730.,To=E?-130.:-480.,Edge=E?-480.:-760.,End=E?-100.:-480.;
            const int Id=On.Low[S][E]=Part(EPart::Timber,{On.Side[S][E],On.Loft[E?2:0]});
            if(E)Kit.RestOn(Id,On.Loft[1]);
            Mass(Id,V(From,Sign*360.,Deck),V(To,Sign*390.,512),Tone.Plaster);
            const double Least=FMath::Min(-Sign*Edge,-Sign*End),Most=FMath::Max(-Sign*Edge,-Sign*End);
            Timbering(Id,Outside,V2(Least,317),V2(Most,496),1,13.);
            const double Mid=-Sign*(E?-305.:-620.);
            Window(Id,Outside,V2(Mid-32.,362),V2(Mid+32.,414),30.,false,false);
            for(const double Aside:{-1.,1.})
                Lath(Id,Outside,V2(Mid+Aside*52.,329),V2(Mid+Aside*96.,484),11.,-1.,3.6,Tone.Beam);
            Dress(Id,Inside,V(-1,FMath::Min(Sign*From,Sign*To),Deck),V(2.4,FMath::Max(Sign*From,Sign*To),350),Tone.Trim);
        }
    }

    // Both gables are cut to the line of the roof. Their colliders step up inside it, never
    // more than a hand from the boards, and the tops lie hidden in the thickness of the tiles.
    auto Cut=[&](int Id,double X,std::initializer_list<V2> Marks)
    {
        if(!Ornate)return;
        TArray<V,TInlineAllocator<8>> Outline;
        for(const V2& Mark:Marks)Outline.Add(Kit.At(V(X,Mark.X,Mark.Y)));
        Plate(Kit.Art(Id),Outline,Kit.Turn().GetAxisX()*30.,Tone.Plaster,Tone.Plaster,true);
    };
    for(int E=0;E<2;++E)
    {
        const double X=E?-130.:-760.,Jamb=E?115.:0.;
        for(int S=0;S<2;++S)
        {
            const double Sign=S?1.:-1.;
            const int Id=On.Gable[S][E]=Part(EPart::Timber,{E?On.Party[S?2:0]:On.Rear[S],On.Loft[E?2:0]});
            Hull(Id,V(X,Sign*Jamb,Deck),V(X+30.,Sign*278.,590));
            Hull(Id,V(X,Sign*278.,Deck),V(X+30.,Sign*306.,572));
            Hull(Id,V(X,Sign*306.,Deck),V(X+30.,Sign*334.,543));
            Hull(Id,V(X,Sign*334.,Deck),V(X+30.,Sign*390.,515));
            Cut(Id,X,{{Sign*Jamb,Deck},{Sign*390.,Deck},{Sign*390.,Under(390.)+13.},{Sign*Kink,Under(Kink)+13.},
                      {Sign*289.,590},{Sign*Jamb,590}});
        }
        const int Top=On.Peak[E]=Part(EPart::Timber,{On.Gable[0][E],On.Gable[1][E]});
        constexpr double Tread[]={250.,193.,137.,80.,28.};
        for(int K=0;K<5;++K)Hull(Top,V(X,-Tread[K],590.+65.*K),V(X+30.,Tread[K],FMath::Min(655.+65.*K,906.)));
        Cut(Top,X,{{-289,590},{289,590},{0,Apex+12.5}});
    }
    // Two of the halves stand on more than one wall.
    Kit.RestOn(On.Gable[1][1],On.Party[1]);
    Kit.RestOn(On.Gable[0][0],On.Rear[1]);

    // The front gable has a way through 230 wide, with cross-braced leaves run back on a rail.
    const int Head=On.Peak[1];
    Mass(Head,V(-130,-115,572),V(-100,115,590.5),Tone.Plaster);
    Dress(Head,Fore,V(-33,-128,570),V(7,128,588),Tone.Beam);
    Dress(Head,Fore,V(6,-252,591),V(11,252,597),Iron);
    Dress(Head,Fore,V(-1,-256,602),V(6,256,617),Tone.Beam);
    for(int S=0;S<2;++S)
    {
        const double Sign=S?1.:-1.;
        const int Id=On.Gable[S][1];
        auto Span=[Sign](double Near,double Far,double Low,double High,V2& Least,V2& Most)
        {
            Least=V2(FMath::Min(Sign*Near,Sign*Far),Low);
            Most=V2(FMath::Max(Sign*Near,Sign*Far),High);
        };
        V2 Least,Most;
        Span(130.,246.,318.,572.,Least,Most);
        Door(Id,Fore,Least,Most,6.,5.,Tone.Leaf,Tone.Deep,5,true);
        for(const double Y:{154.,222.})
        {
            Dress(Id,Fore,V(10.4,Sign*Y-4.,560),V(14,Sign*Y+4.,600),Iron);
            Puck(Id,Fore,V(10,Sign*Y,596),9.,5.,Iron,8);
        }
        Dress(Id,Fore,V(-33,Sign*113.5,Deck),V(7,Sign*127.,571),Tone.Beam);
        Dress(Id,Fore,V(-1,Sign*127.,Deck),V(5,Sign*391.,328),Tone.Beam);
        Dress(Id,Fore,V(-1,Sign*376.,328),V(5,Sign*391.,500),Tone.Beam);
        Dress(Id,Fore,V(-1,Sign*262.,328),V(4.6,Sign*276.,584),Tone.Beam);
        Lath(Id,Fore,V2(Sign*280.,334),V2(Sign*372.,486),12.,-1.,4.,Tone.Beam);
        Bracket(Id,Fore,V(0,Sign*318.,512),36.,12.);
        Dress(Id,ForeIn,V(-1,-Sign*115.,Deck),V(5,-Sign*128.,584),Tone.Beam);
        // Cart wheels hang either side of the hoist.
        Wheel(Head,Fore,V(4,Sign*141.,664),39.,8.,Tone.Beam,Look==1?Tone.Leaf:Tone.Mark);
        Disc(Head,Fore,V(1.5,Sign*141.,664),33.,S?Tone.Cloth:Tone.Band,16);
    }

    // The back gable has a great wheel for a window.
    const int Rose=On.Peak[0];
    Dress(Rose,Aft,V(-1,-266,588),V(6,266,604),Tone.Beam);
    Disc(Rose,Aft,V(1.6,0,694),66.,Amber,16);
    Disc(Rose,AftIn,V(1.6,0,694),62.,Amber,16);
    Wheel(Rose,Aft,V(0,0,694),74.,9.,Tone.Beam,Tone.Leaf);
    Arc(Rose,AftIn,V(2,0,694),64.,5.,Tone.Beam,28);
    for(int K=0;K<3;++K)
    {
        const double A=K*Pi/3.;
        Lath(Rose,AftIn,V2(-62.*cos(A),694.-62.*sin(A)),V2(62.*cos(A),694.+62.*sin(A)),4.,1.,4.+.4*K,Tone.Beam);
    }
    for(int S=0;S<2;++S)
    {
        const double Sign=S?1.:-1.;      // along runs -Y here
        const int Id=On.Gable[S][0];
        Dress(Id,Aft,V(-1,0,317),V(5,-Sign*391.,331),Tone.Beam);
        for(const double Y:{8.,124.,262.,383.})
            Dress(Id,Aft,V(-1,-Sign*(Y-7.),331),V(4.4,-Sign*(Y+7.),Y<270.?588.:500.),Tone.Beam);
        Lath(Id,Aft,V2(-Sign*20.,338),V2(-Sign*112.,580),12.,-1.,3.8,Tone.Beam);
        Lath(Id,Aft,V2(-Sign*372.,338),V2(-Sign*274.,520),12.,-1.,3.8,Tone.Beam);
        Window(Id,Aft,V2(-Sign*193.-36.,392),V2(-Sign*193.+36.,472),30.,false,true);
    }

    // Two trusses span the loft from wall to wall, well over head height.
    for(int E=0;E<2;++E)
    {
        const double X=E?-330.:-600.;
        const int Id=On.Truss[E]=Part(EPart::Timber,{On.Low[0][E],On.Low[1][E]});
        Mass(Id,V(X-9.,-226,640),V(X+9.,226,662),Tone.Beam);
        Spar(Id,V(X,0,660),V(X,0,Apex-8.),17.,17.,Tone.Beam);
        for(const double S:{-1.,1.})
        {
            Spar(Id,V(X,S*4.,Under(4.)-9.),V(X,S*328.,Under(328.)-9.),16.,18.,Tone.Beam);
            Spar(Id,V(X,S*322.,Under(322.)-9.),V(X,S*362.,Under(362.)-6.),16.,18.,Tone.Beam);
            Spar(Id,V(X,S*5.,672),V(X,S*122.,Under(122.)-14.),12.,13.,Tone.Trim);
        }
    }
    Lantern(On.Truss[1],V(-330,0,641),10.,17.);
}

// ---- Roofs ----------------------------------------------------------------------------

void FMill::Roofs()
{
    const FBay Plan(V::ZeroVector,0.);
    const double Slope=atan(Steep),Lift=atan(Skirt);
    const double Fall=Kink/cos(Slope),Sweep=200./cos(Lift);
    for(int S=0;S<2;++S)for(int E=0;E<2;++E)
    {
        const double Sign=S?1.:-1.;
        // Which way along the slab its open end is.
        const double Out=E?Sign:-Sign;

        // The steep part. Nobody can stand on it.
        const double X0=E?-405.:-830.,X1=E?0.:-405.,Long=(X1-X0)*.5;
        const FBay High=Pitch(Sign,V((X0+X1)*.5,0,Apex),Slope);
        const int Id=On.Roof[S][E]=Part(EPart::Roof,{On.Peak[E],On.Gable[S][E],On.Truss[E]});
        Kit.Solid(Id,High.At(V(0,Fall*.5,13)),V(Long,Fall*.5,13),Tone.RoofDeep,High.Turn);
        Dress(Id,High,V(-Long,3,-2.4),V(Long,Fall-1.,.6),Tone.Board);
        Tiles(Id,High,Long,Fall,26.,10,8);
        Dress(Id,High,V(Out*(Long-4.),-15,-8),V(Out*(Long+7.),Fall+4.,36),Tone.Leaf);
        Dress(Id,High,V(Out*(Long+5.),-6,24),V(Out*(Long+10.),Fall+5.,33),Tone.Mark);
        if(Ornate)
            for(int K=0;K<6;++K)
                Gem(Kit.Art(Id),Kit.At(High.At(V(Out*(Long+7.),70.+K*78.,8))),V(3.4,8,8),Gilt,Kit.Turn(High.Turn));

        // The flare. It throws rain clear of the walls, and can be walked on.
        const double Mid=E?-245.:-615.,Half=185.;
        const FBay Low=Pitch(Sign,V(Mid,Sign*Kink,Under(Kink)),Lift);
        const int Brow=On.Flare[S][E]=Part(EPart::Roof,{On.Low[S][E]});
        Kit.Solid(Brow,Low.At(V(0,Sweep*.5,9)),V(Half,Sweep*.5,9),Tone.RoofDeep,Low.Turn);
        Tiles(Brow,Low,Half,Sweep,18.,4,7,10);
        Dress(Brow,Low,V(Out*(Half-3.),-3,-7),V(Out*(Half+7.),Sweep+3.,28),Tone.Leaf);
        Dress(Brow,Low,V(Out*(Half+5.),-3,17),V(Out*(Half+10.),Sweep+4.,25),Tone.Mark);
        Dress(Brow,Low,V(-Half,Sweep-5.,-6),V(Half,Sweep+3.,17),Tone.Trim);
        for(int K=0;K<4;++K)
        {
            const double U=FMath::Lerp(-Half+20.,Half-20.,K/3.);
            Dress(Brow,Low,V(U-5.5,34,-11),V(U+5.5,Sweep-7.,1),Tone.Beam);
        }
        // A little wheel finishes each corner.
        const FBay Tip(Low.At(V(Out*(Half+7.),Sweep-4.,8)),E?0.:Pi);
        Wheel(Brow,Tip,V::ZeroVector,19.,5.,Gilt,Tone.Cloth);
    }

    // Round ridge tiles, alternately large and small.
    const int Spine=On.Ridge=Part(EPart::Roof,{On.Roof[0][0],On.Roof[1][0],On.Roof[0][1],On.Roof[1][1]});
    Hull(Spine,V(-838,-18,912),V(6,18,942));
    if(Ornate)
    {
        const Q Lie=Kit.Turn(FRotationMatrix::MakeFromZX(V::ForwardVector,V::UpVector).ToQuat());
        FMesh& Mesh=Kit.Art(Spine);
        constexpr int Count=11;
        for(int K=0;K<Count;++K)
        {
            const double R=K%2?31.:34.,A=FMath::Lerp(-840.,8.,double(K)/Count),B=FMath::Lerp(-840.,8.,double(K+1)/Count);
            const V Base=Kit.At(V(0,0,911));
            const FPaint& Hue=K%2?Tone.Roof:Tone.Mark;
            Mesh.Lathe(Base,A,B,R,R,Hue,10,-Quarter,Quarter,Lie);
            // The ends of a small one lie inside the large ones beside it, where nobody can see them.
            if(K%2)continue;
            Mesh.Lathe(Base,B,B,R,0,Hue,10,-Quarter,Quarter,Lie);
            Mesh.Lathe(Base,A,A,0,R,Hue,10,-Quarter,Quarter,Lie);
        }
    }

    // Something breathes on the ridge: a louvred vent, a bell turret or a dovecote.
    const int Vent=Part(EPart::Timber,{Spine});
    const V Seat(-500,0,926);
    Hull(Vent,Seat+V(-44,-44,-8),Seat+V(44,44,78));
    if(!Ornate)return;
    Dress(Vent,Plan,Seat+V(-48,-48,-46),Seat+V(48,48,8),Tone.Beam);     // down into the tiles
    if(Look==1)
    {
        FMesh& Mesh=Kit.Art(Vent);
        const V Foot=Kit.At(Seat);
        const Q Even=Kit.Turn(Q(V::UpVector,Pi/8.));
        for(int K=0;K<4;++K)
        {
            const double SX=K&1?1.:-1.,SY=K&2?1.:-1.;
            Dress(Vent,Plan,Seat+V(SX*32.-6.,SY*32.-6.,6),Seat+V(SX*32.+6.,SY*32.+6.,76),Tone.Mark);
        }
        // A bell with a flared lip and a dark mouth, under a round roof that sweeps up to its vane.
        Spin(Mesh,Foot,{{0.,38.,Soot},{20.,30.5,Soot},{20.,30.5,Gilt},{24.5,31.,Gilt},{17.5,41.,Gilt},{13.5,54.,Gilt},{9.,61.5,Gilt},{0.,64.,Gilt}},12,Even);
        Mesh.Lathe(Foot,60,78,2,2,Iron,5,0,Tau,Even);
        Spin(Mesh,Foot,{{0.,74.,Tone.Beam},{58.,74.,Tone.Beam},{58.,74.,Tone.Leaf},{60.,80.,Tone.Leaf},{60.,80.,Tone.RoofDeep},{51.,90.,Tone.Roof},
                        {35.,108.,Tone.Roof},{18.,127.,Tone.RoofPale},{7.,141.,Tone.RoofPale},{0.,145.,Tone.RoofPale}},14,Even);
    }
    else
    {
        Dress(Vent,Plan,Seat+V(-38,-38,6),Seat+V(38,38,76),Look?Tone.Mark:Tone.Board);
        for(int K=0;K<4;++K)
        {
            const FBay Face=FBay(Seat,K*Quarter).Set(V(38,0,0));
            for(const double S:{-1.,1.})Dress(Vent,Face,V(-5,S*38.-5.,6),V(4,S*38.+5.,77),Tone.Beam);
            if(Look==0)
                for(int J=0;J<4;++J)Dress(Vent,Face,V(-1,-32,14.+J*15.),V(3.4,32,23.+J*15.),J%2?Tone.Leaf:Tone.Deep);
            else
                for(int J=0;J<4;++J)
                {
                    const V Hole(.8,J%2?14.:-14.,J<2?25.:55.);
                    Disc(Vent,Face,Hole,7.5,Soot,8);
                    Dress(Vent,Face,V(0,Hole.Y-9.,Hole.Z-11.),V(9,Hole.Y+9.,Hole.Z-8.),Tone.Trim);
                }
        }
        // Four hipped faces and a finial.
        const V Crest=Kit.At(Seat+V(0,0,140));
        for(int K=0;K<4;++K)
        {
            const FBay Face(Seat,K*Quarter);
            const V Left=Kit.At(Face.At(V(56,-56,74))),Right=Kit.At(Face.At(V(56,56,74))),Out=Kit.Turn(Face.Turn).GetAxisX();
            Shard(Kit.Art(Vent),Left,Right,Crest,K%2?Tone.Roof:Tone.RoofPale,Out+V::UpVector);
            Shard(Kit.Art(Vent),Left,Right,Kit.At(Seat+V(0,0,74)),Tone.Beam,-V::UpVector);
        }
        if(Look==2)
            for(int K=0;K<3;++K)
            {
                // Pigeons, two on the ridge and one on the roof of their house.
                const V Feet=K==2?Seat+V(0,18,118):V(-400.+K*62.,0,945);
                const FBay Bird(Kit.At(Feet-V(0,0,2.6)),Kit.Turn(Q(V::UpVector,K*2.1+.4)));
                const FPaint& Down=K==1?Tone.Stone:Flour;
                // From the tail up through the breast and the neck to the beak: along, up, how wide and how deep.
                constexpr double Rings[][4]={{-22.,9.2,0.,0.},{-21.,9.,3.4,.8},{-10.,10.,4.8,4.2},{0.,9.4,6.8,7.},{8.,11.6,6.2,6.8},
                                             {11.,17.,3.6,3.8},{13.6,20.8,3.5,3.4},{17.,20.4,1.2,1.1},{21.,19.6,0.,0.}};
                Mould(Kit.Art(Vent),9,6,true,[&](int I,int J)
                {
                    const double A=(J+.5)*Tau/6.;
                    return Bird.At(V(Rings[I][0],Rings[I][2]*cos(A),Rings[I][1]+Rings[I][3]*sin(A)));
                },[&](int I,int){return I>6?Gilt:I<2?Shaded(Down,.6):I==5?Blend(Down,Tone.Leaf,.45):Down;});
            }
    }
    Vane(Vent,Seat+V(0,0,134),64.,30.,.9+Look*.7,3+(Look+1)%3);
}

// The cross-braced hoist. A boarded cabin hangs out of the gable, over the patio door.
void FMill::Hoist()
{
    const int Cabin=On.Lucam=Part(EPart::Timber,{On.Peak[1]},190);
    Hull(Cabin,V(-102,-80,650),V(95,80,824));
    Hull(Cabin,V(-102,-42,824),V(95,42,872));
    const double Slope=atan(Steep);
    if(Ornate)
        for(const bool Proud:{false,true})
        {
            const double X=Proud?-10.:-100.,Rise=Proud?46.:30.;
            TArray<V,TInlineAllocator<8>> Outline;
            for(const V2& Mark:{V2(-80,650),V2(80,650),V2(80,Under(80.)+Rise),V2(0,Apex+Rise),V2(-80,Under(80.)+Rise)})
                Outline.Add(Kit.At(V(X,Mark.X,Mark.Y)));
            Plate(Kit.Art(Cabin),Outline,Kit.Turn().GetAxisX()*(Proud?105.:90.),Tone.Board,Tone.Board,true);
        }

    // Hatch, wheel and corner posts on the front, and one great cross on each side.
    const FBay Face(V(95,0,0),0.);
    for(const double S:{-1.,1.})
    {
        Door(Cabin,Face,V2(S<0.?-64.:2.,668),V2(S<0.?-2.:64.,796),.4,4.,Tone.Leaf,Tone.Deep,3,true);
        Dress(Cabin,Face,V(-8,S*66.,646),V(5,S*82.,858),Tone.Beam);
        const FBay Flank(V(0,S*80.,0),S*Quarter);
        const double Far=-S*95.,Near=-S*2.,Rear=S*97.;
        Door(Cabin,Flank,V2(FMath::Min(Far,Near),652),V2(FMath::Max(Far,Near),852),.4,3.,Tone.Board,Tone.Beam,4,true);
        Door(Cabin,Flank,V2(FMath::Min(S*2.,Rear),652),V2(FMath::Max(S*2.,Rear),812),.4,3.,Tone.Board,Tone.Beam,4,true);
        Spar(Cabin,V(-98,S*66.,600),V(70,S*66.,652),12.,13.,Tone.Beam);
    }
    Dress(Cabin,Face,V(-8,-82,646),V(6,82,662),Tone.Beam);
    Dress(Cabin,Face,V(-8,-74,800),V(5,74,814),Tone.Beam);
    Wheel(Cabin,Face,V(1,0,858),36.,7.,Tone.Beam,Tone.Mark);
    Disc(Cabin,Face,V(1.2,0,858),31.,Tone.Cloth,16);

    // Beam, block and rope. The sack hangs clear of any head on the patio.
    Spar(Cabin,V(-96,0,641),V(134,0,641),15.,18.,Tone.Trim);
    const FBay Swing(V(116,0,626),-Quarter);
    // The wheel is grooved for its rope, and turns on a gilded pin.
    if(Ornate)
        Spin(Kit.Art(Cabin),Kit.At(Swing.Base),{{0.,-4.2,Iron},{13.,-3.6,Iron},{10.6,0.,Iron},{13.,3.6,Iron},{5.6,4.2,Iron},{5.6,4.2,Gilt},{0.,5.6,Gilt}},12,
             Facing(Swing));
    Cord(Cabin,V(116,11.4,628),V(116,2,616),1.7,Hemp);
    Cord(Cabin,V(116,-11.4,628),V(116,-2,616),1.7,Hemp);
    Sack(Cabin,V(116,0,572),17.,44.,Linen,.4,true);

    // It has a hood of its own, lapped over the main roof.
    const int Hood=On.Hood=Part(EPart::Roof,{Cabin},150);
    const double Fall=150./cos(Slope);
    for(const double S:{-1.,1.})
    {
        const FBay F=Pitch(S,V(48,0,Apex),Slope);
        Kit.Solid(Hood,F.At(V(0,Fall*.5,36)),V(82,Fall*.5,7),Tone.RoofDeep,F.Turn);
        Tiles(Hood,F,82.,Fall,43.,4,3);
        Dress(Hood,F,V(S*79.,-20,20),V(S*89.,Fall+5.,53),Tone.Leaf);
        Dress(Hood,F,V(S*87.,-10,41),V(S*92.,Fall+6.,50),Tone.Mark);
        for(const double D:{30.,Fall-14.})Dress(Hood,F,V(S*-40.,D-6.,18),V(S*80.,D+6.,30),Tone.Beam);
    }
    if(Ornate)
    {
        const Q Lie=Kit.Turn(FRotationMatrix::MakeFromZX(V::ForwardVector,V::UpVector).ToQuat());
        FMesh& Mesh=Kit.Art(Hood);
        const V Base=Kit.At(V(0,0,Apex+26.));
        Mesh.Lathe(Base,-38,136,36,36,Tone.Mark,10,-Quarter,Quarter,Lie);
        Mesh.Lathe(Base,136,136,36,0,Tone.Mark,10,-Quarter,Quarter,Lie);
        Mesh.Lathe(Base,-38,-38,0,36,Tone.Mark,10,-Quarter,Quarter,Lie);
    }
    Star(Hood,FBay(V(139,0,0),0.),V(0,0,Apex+18.),8,27.,17.,6.,Gilt,Tone.Beam,false,3.2);
    Vane(Hood,V(84,0,Apex+58.),78.,38.,-.5+Look*.8,3+Look);
}

// ---- The silo and its lookout ---------------------------------------------------------

void FMill::Tower()
{
    auto Flat=[](int K){return FBay(Silo,K*Pi/4.);};
    auto Edge=[](int K){return FBay(Silo,(K+.5)*Pi/4.);};
    const int Foot=On.Base=Part(EPart::Masonry,{},380);
    const int Drum=On.Drum=Part(EPart::Timber,{Foot},270);
    const int Crown=On.Crown=Part(EPart::Timber,{Drum},220);
    const int Cap=On.Cap=Part(EPart::Roof,{Crown},200);
    Octagon(Foot,Silo+V(0,0,-24),Core,324);
    Octagon(Drum,Silo+V(0,0,300),Core,320);
    Octagon(Crown,Silo+V(0,0,620),Core,240);

    // A stone foot, then staves between corner posts, bound with painted hoops.
    auto Clad=[&](int Id,double Low,double High)
    {
        Staves(Id,Low,High,Core,Core,Tone.Stave,Tone.Stave);
        for(int K=0;K<8;++K)
        {
            for(const double U:{-39.,-13.,13.,39.})Dress(Id,Flat(K),V(183,U-1.,Low),V(186.1,U+1.,High),Tone.Shade);
            Dress(Id,Edge(K),V(191,-7.5,Low),V(202.6,7.5,High),Tone.Beam);
        }
    };
    Staves(Foot,-24,34,193,191,Tone.Dark,Tone.Dark);
    Staves(Foot,34,34,191,185,Tone.Dark,Tone.Dark);
    Staves(Foot,34,150,187,187,Tone.Stone,Tone.Stone);
    for(int K=0;K<8;++K)
        if(K!=6)Ashlar(Foot,Flat(K).Set(V(187,0,0)),V2(-75,38),V2(75,148),.6);
    Girdle(Foot,150,14,193,Tone.Dark);
    Clad(Foot,164,300);
    Clad(Drum,300,620);
    Clad(Crown,620,852);
    Girdle(Foot,222,12,189.6,Tone.Band);
    Girdle(Drum,294,14,191,Tone.Trim);
    Girdle(Drum,386,12,189.6,Tone.Band);
    Girdle(Drum,462,12,189.6,Tone.Band);
    Staves(Drum,543,606,186.8,186.8,Tone.Leaf,Tone.Band);       // the dado behind the lookout
    Girdle(Drum,606,15,191,Tone.Trim);

    // Round-headed lights on four faces, and gilded wheat on the four between.
    for(int K=0;K<8;++K)
    {
        const FBay F=Flat(K).Set(V(Core,0,0));
        if(K%2)
        {
            Ear(Crown,F,V(3.2,0,646),Quarter,128.,Gilt);
            Ear(Crown,F,V(2.4,-13,650),Quarter+.34,104.,Tone.Band);
            Ear(Crown,F,V(2.4,13,650),Quarter-.34,104.,Tone.Band);
            Lath(Crown,F,V2(-22,690),V2(22,690),8.,0.,5.,Tone.Trim);
        }
        else
        {
            Dress(Crown,F,V(-1,-32,660),V(2,32,740),Amber);
            Disc(Crown,F,V(2.2,0,747),32.,Amber,12,0.,Pi);
            Surround(Crown,F,V2(-32,660),V2(32,740),8.,-1.,6.,Tone.Beam);
            Arc(Crown,F,V(2,0,747),35.5,4.6,Tone.Beam,12,0.,Pi);
            Dress(Crown,F,V(0,-2,660),V(4.4,2,780),Tone.Beam);
            Dress(Crown,F,V(0,-32,704),V(4.4,32,708),Tone.Beam);
            Dress(Crown,F,V(-1,-46,643),V(12,46,652),Tone.Trim);
        }
        for(const double U:{-46.,46.})
        {
            Dress(Crown,F,V(-1,U-6.,828),V(58,U+6.,850),Tone.Beam);
            Dress(Crown,F,V(-1,U-5.,806),V(30,U+5.,829),Tone.Beam);
        }
    }
    Girdle(Crown,796,10,190,Tone.Band);
    Staves(Crown,806,850,187,187,Tone.Leaf,Tone.Deep);

    // The door at the foot, and the chute that fills the wagon.
    const FBay Way=Flat(6).Set(V(187,0,0)),Spout=Flat(0);
    Door(Foot,Way,V2(-42,6),V2(42,176),1.,5.,Tone.Leaf,Tone.Deep,4,true);
    Disc(Foot,Way,V(4,0,176),42.,Tone.Deep,14,0.,Pi);
    Arc(Foot,Way,V(3,0,176),46.,5.5,Tone.Beam,14,0.,Pi);
    for(const double S:{-1.,1.})Dress(Foot,Way,V(-1,S*42.,0),V(8,S*52.,176),Tone.Beam);
    Dress(Drum,Spout,V(183,-31,316),V(192,31,378),Tone.Beam);
    Dress(Drum,Spout,V(191,-22,322),V(193.4,22,370),Soot);
    Spar(Drum,Spout.At(V(188,0,338)),Spout.At(V(270,0,196)),44.,4.,Tone.Trim);
    Spar(Drum,Spout.At(V(190,0,342)),Spout.At(V(274,0,197)),34.,7.,Grain);
    for(const double S:{-1.,1.})Spar(Drum,Spout.At(V(190,S*21.,346)),Spout.At(V(274,S*21.,203)),4.,20.,Tone.Beam);

    // Three caps: a witch's hat, a bell, and a lantern with a small roof of its own.
    struct FStep{double R,Z;};
    constexpr FStep Hat[]={{255,866},{205,905},{160,958},{118,1030},{78,1110},{40,1180},{14,1226}};
    constexpr FStep Bell[]={{255,866},{240,898},{214,944},{176,996},{124,1042},{70,1072},{34,1088},{18,1128},{11,1156}};
    constexpr FStep Skirting[]={{255,866},{196,900},{140,928},{100,944}};
    constexpr FStep Topknot[]={{134,1040},{94,1074},{56,1120},{16,1190}};
    Staves(Cap,850,850,Core-1.,252,Tone.Trim,Tone.Trim);
    Staves(Cap,850,866,252,255,Tone.Leaf,Tone.Leaf);
    auto Turned=[&](TConstArrayView<FStep> Line)
    {
        if(!Ornate)return;
        FMesh& Mesh=Kit.Art(Cap);
        const int Rows=Line.Num()-1;
        const double Spread=tan(Pi/8.);
        // Which way a row faces, out and up, and how it meets a neighbour. The light runs on over a gentle
        // bend, so that only the paint tells one row from the next. A real corner stays sharp.
        auto Lean=[&](int J){return V2(Line[J+1].Z-Line[J].Z,Line[J].R-Line[J+1].R).GetSafeNormal();};
        auto Meet=[&](int J,int Other)
        {
            const V2 Own=Lean(J);
            return Other<0 || Other>=Rows || (Own|Lean(Other))<.9?Own:(Own+Lean(Other)).GetSafeNormal();
        };
        for(int J=0;J<Rows;++J)
        {
            const FPaint& One=J==2?Tone.Mark:J%2?Tone.RoofPale:Tone.Roof;
            const FPaint& Two=J==2?Tone.RoofDeep:J%2?Tone.Roof:Tone.RoofPale;
            const V2 Ends[]={Meet(J,J-1),Meet(J,J+1)};
            for(int K=0;K<8;++K)
            {
                const FBay Side=World(Flat(K));
                const int First=Mesh.P.Num();
                for(const int Up:{0,1})for(const double S:{-1.,1.})
                {
                    const FStep& Step=Line[J+Up];
                    Mesh.Vertex(Side.At(V(Step.R,S*Step.R*Spread,Step.Z)),Side.Turn.RotateVector(V(Ends[Up].X,0,Ends[Up].Y)),K%2?Two:One);
                }
                Mesh.Tri(First,First+3,First+1);
                Mesh.Tri(First,First+2,First+3);
            }
        }
        for(int K=0;K<8;++K)
        {
            // A rib along every edge, with a blunt nose at the eave.
            auto Seam=[&](int J){return Kit.At(Edge(K).At(V(Line[J].R/cos(Pi/8.),0,Line[J].Z)));};
            TArray<V,TInlineAllocator<12>> Rib;
            Rib.Add(Seam(0)+(Seam(0)-Seam(1)).GetSafeNormal()*3.);
            for(int J=0;J<=Rows;++J)Rib.Add(Seam(J));
            Tube(Mesh,Rib,4,Tone.Trim,[&Rib](int I){return I?FMath::Lerp(5.6,2.4,double(I-1)/(Rib.Num()-2)):0.;});
        }
    };
    double Tip=1226.,Neck=14.;
    if(Look==0)
    {
        Tier(Cap,866,958,255,160);
        Tier(Cap,958,1110,160,78);
        Hull(Cap,Silo+V(-26,-26,1090),Silo+V(26,26,1190));
        Turned(Hat);
    }
    else if(Look==1)
    {
        Tip=1156.;
        Neck=11.;
        Tier(Cap,866,944,255,214);
        Tier(Cap,944,1042,214,124);
        Hull(Cap,Silo+V(-74,-74,1030),Silo+V(74,74,1070));
        Turned(Bell);
    }
    else
    {
        Tip=1190.;
        Neck=16.;
        Tier(Cap,866,944,255,100);
        Octagon(Cap,Silo+V(0,0,936),90,104);
        Tier(Cap,1040,1120,134,56);
        Hull(Cap,Silo+V(-28,-28,1104),Silo+V(28,28,1172));
        Turned(Skirting);
        Staves(Cap,940,1036,88,88,Amber,Amber);
        Staves(Cap,940,958,92,92,Tone.Leaf,Tone.Leaf);
        Staves(Cap,958,958,92,86,Tone.Leaf,Tone.Leaf);
        for(int K=0;K<8;++K)Dress(Cap,Edge(K),V(90,-6,940),V(100,6,1036),Tone.Beam);
        Staves(Cap,1034,1034,86,134,Tone.Trim,Tone.Trim);
        Staves(Cap,1034,1040,134,134,Tone.Leaf,Tone.Leaf);
        Turned(Topknot);
    }
    // A turned finial draws the ribs together, and closes the top round the foot of the vane.
    if(Ornate)
        Spin(Kit.Art(Cap),Kit.At(Silo+V(0,0,Tip)),{{Neck+1.5,-7.,Tone.Trim},{Neck+6.5,-2.,Tone.Trim},{Neck+4.,1.5,Tone.Trim},
             {Neck+4.,1.5,Gilt},{Neck*.8,9.,Gilt},{4.6,16.,Gilt},{2.6,25.,Gilt}},10);
    Vane(Cap,Silo+V(0,0,Tip-14.),122.,66.,.55+Look*.4,Look);
    for(int K=1;K<8;K+=2)Lantern(Cap,Flat(K).At(V(238,0,851)),7.,13.);
}

void FMill::Lookout()
{
    const double Spread=tan(Pi/8.);
    for(int L=0;L<4;++L)
    {
        // Each leg stands under the middle corner of its own quarter of the ring.
        const FBay Post(Silo,(4*L-1)*Pi/8.);
        const int Leg=On.Leg[L]=Part(EPart::Timber,{},200);
        Kit.Solid(Leg,Post.At(V(378,0,247)),V(13,13,271),Tone.Beam,Post.Turn);
        Dress(Leg,Post,V(356,-22,-8),V(400,22,32),Tone.Dark);
        Dress(Leg,Post,V(359,-19,32),V(397,19,44),Tone.Pale);
        Dress(Leg,Post,V(362,-16,488),V(394,16,505),Tone.Trim);
        for(const double S:{-1.,1.})Spar(Leg,Post.At(V(376,S*8.,398)),Post.At(V(358,S*92.,512)),12.,14.,Tone.Trim);
        Spar(Leg,Post.At(V(370,0,398)),Post.At(V(282,0,512)),12.,14.,Tone.Trim);
        Spar(Leg,Post.At(V(372,0,440)),Post.At(V(196,0,440)),12.,14.,Tone.Beam);

        const int Ring=On.Ring[L]=Part(EPart::Floor,{On.Drum,Leg},230);
        const int Rail=On.Rail[L]=Part(EPart::Timber,{Ring},120);
        for(int J=0;J<2;++J)
        {
            const int K=(2*L-1+J+8)%8;
            const FBay F(Silo,K*Pi/4.),Brink=F.Set(V(Brim,0,0));
            // Two boxes to a side keep the hidden overlap at a joint under 40 cm.
            const double Middle=(Core+Brim)*.5,Half=(Brim-Core)*.25;
            Kit.Block(Ring,F.At(V(Middle-Half,0,Perch-11.)),V(Half,Middle*Spread,11),F.Turn);
            Kit.Block(Ring,F.At(V(Middle+Half,0,Perch-11.)),V(Half,Brim*Spread,11),F.Turn);
            if(Ornate)
            {
                const FBay W=World(F);
                const V Sky=V::UpVector;
                constexpr int Count=6;
                for(int B=0;B<Count;++B)
                {
                    const double R0=FMath::Lerp(Core,Brim,double(B)/Count),R1=FMath::Lerp(Core,Brim,double(B+1)/Count);
                    const double Z=Perch-(B%2?.7:0.);
                    Facet(Kit.Art(Ring),W.At(V(R0,-R0*Spread,Z)),W.At(V(R1,-R1*Spread,Z)),W.At(V(R1,R1*Spread,Z)),
                          W.At(V(R0,R0*Spread,Z)),(B+K)%2?Honey:Amberwood,Sky);
                }
                const double Z=Perch-22.;
                Facet(Kit.Art(Ring),W.At(V(Core,-Core*Spread,Z)),W.At(V(Brim,-Brim*Spread,Z)),W.At(V(Brim,Brim*Spread,Z)),
                      W.At(V(Core,Core*Spread,Z)),Tone.Trim,-Sky);
            }
            Dress(Ring,F,V(Brim-4.,-152,Perch-29.),V(Brim+6.,152,Perch+1.4),Tone.Trim);
            Dress(Ring,F,V(Brim+5.,-153,Perch-19.),V(Brim+8.,153,Perch-11.),Tone.Mark);
            for(const double U:{-78.,0.,78.})Dress(Ring,F,V(U==0.?187.:204.,U-6.,Perch-36.),V(Brim-5.,U+6.,Perch-21.),Tone.Beam);
            for(const double S:{-1.,1.})
                Spar(Ring,F.At(V(187,S*42.,414)),F.At(V(308,S*42.,Perch-34.)),11.,13.,Tone.Trim);

            // The rail opens on the -Y side for the stair from the patio.
            if(K==6)
            {
                Railing(Rail,Brink,-153.2,-90.,Perch,14.);
                Railing(Rail,Brink,90.,153.2,Perch,14.);
            }
            else Railing(Rail,Brink,-153.2,153.2,Perch,14.);
            const FBay Newel(Silo,(K-.5)*Pi/4.);
            Dress(Rail,Newel,V(383,-8,Perch),V(401,8,Perch+101.),Tone.Beam);
            if(Ornate)Gem(Kit.Art(Rail),Kit.At(Newel.At(V(392,0,Perch+110.))),V(8,8,10),Gilt);
        }
    }
}

// ---- Two flights, both open to the sky ------------------------------------------------

void FMill::Flights()
{
    // From the street to the landing. Its base is masonry down into the ground.
    constexpr double Run=510.,Rise=312.;
    const Q Climb=Q(V::UpVector,Pi)*Q(V::RightVector,-atan2(Rise,Run));
    const V Middle(485,-585,Rise*.5);
    const double Long=V2(Run,Rise).Size();
    const int Ramp=On.Ramp=Part(EPart::Masonry,{},320);
    Kit.Solid(Ramp,Middle-Climb.GetAxisZ()*141.,V(Long*.5,112.5,126),Tone.Stone,Climb);
    const FBay Outer(V(0,-697.5,0),-Quarter),Inner(V(0,-472.5,0),Quarter),Street(V(500,0,0),0.);
    for(int K=0;K<5;++K)
    {
        // Courses stop short of the slope.
        const double Z=K*48.-6.,Reach=740.-(Z+74.)*Run/Rise;
        if(Reach>300.)Ashlar(Ramp,Outer,V2(236,Z),V2(Reach,Z+46.),.62);
        if(Reach>540.)Ashlar(Ramp,Inner,V2(-Reach,Z),V2(-508,Z+46.),.7);
    }

    // A worn millstone leans on it, where the slope is still taller than the stone.
    const FBay Rest=Outer.Set(V(12,500,43),Q(V::RightVector,-.2));
    Kit.Block(Ramp,Rest.At(V(6,0,0)),V(8,38,40),Rest.Turn);
    if(Ornate)
    {
        FMesh& Mesh=Kit.Art(Ramp);
        const V Heart=Kit.At(Rest.Base);
        const Q Lie=Facing(Rest);
        // Its edge has been knocked round on the road. The face laps over the eye by a hair.
        Mesh.Lathe(Heart,0,11.2,44,44,Tone.Pale,24,0,Tau,Lie);
        Mesh.Lathe(Heart,11.2,13,44,42,Tone.Pale,24,0,Tau,Lie);
        Mesh.Lathe(Heart,13,13,42,11.4,Tone.Pale,24,0,Tau,Lie);
        Mesh.Lathe(Heart,13,3,12,12,Tone.Dark,12,0,Tau,Lie);
        Mesh.Lathe(Heart,3,3,12,0,Tone.Dark,12,0,Tau,Lie);
        for(int K=0;K<6;++K)
        {
            const double A=K*Pi/3.+.3;
            Lath(Ramp,Rest,V2(15.*cos(A),15.*sin(A)),V2(41.*cos(A+.35),41.*sin(A+.35)),3.4,11.,14.,Tone.Stone);
        }
    }

    // The landing pier, with the bakehouse logs stacked in an alcove.
    const int Pier=On.Pier=Part(EPart::Masonry,{},320);
    Mass(Pier,V(0,-700,-24),V(230,-470,Joist),Tone.Stone);
    const FBay Side(V(0,-700,0),-Quarter),Behind(V::ZeroVector,Pi);
    Dress(Pier,Side,V(-1,-7,-8),V(7,230,38),Tone.Dark);
    Dress(Pier,Behind,V(-1,470,-8),V(7,700,38),Tone.Dark);
    Quoins(Pier,V2(0,-700),-1.,-1.,38.,286.);
    Ashlar(Pier,Behind,V2(474,40),V2(644,284),.55);
    Ashlar(Pier,Side,V2(58,198),V2(228,284),.6);
    Dress(Pier,Side,V(-1,72,38),V(1.4,188,122),Soot);
    Disc(Pier,Side,V(1.4,130,122),58.,Soot,14,0.,Pi);
    Arc(Pier,Side,V(1,130,122),64.,8.,Tone.Pale,14,0.,Pi);
    for(const double U:{60.,188.})Dress(Pier,Side,V(-1,U,38),V(8,U+12.,122),Tone.Pale);
    for(int J=0;J<4;++J)for(int K=0;K<5-J%2;++K)
        Billet(Pier,Side,V(1,83.+K*23.5+(J%2)*11.5,50.+J*21.),11.2,5.+(J+K)%3*2.,(J+2*K)%3?Tone.Board:Tone.Shade);

    const int Ascent=On.Flight[0]=Kit.Stairs(V(740,-585,0),Pi,Run,Rise,230.,Tone.Pale,Tone.Trim);
    Kit.RestOn(Ascent,Ramp);
    Kit.RestOn(Ascent,Pier);
    // One balustrade on the open side all the way up, and one beside the shop where the stair
    // stands clear of the mill. Both keep 101 from the middle of the flight.
    const int Banister=Part(EPart::Timber,{Ascent},130);
    const double Grade=Rise/Run;
    auto Slope=[&](double From,double To,double Y)
    {
        const double Mid=(From+To)*.5,Half=(To-From)*.5/cos(atan(Grade));
        const FBay F(V(Mid,Y,(740.-Mid)*Grade),Climb);
        Kit.Solid(Banister,F.At(V(0,0,33)),V(Half,7,43),Tone.Leaf,Climb);
        Dress(Banister,F,V(-Half,-9.5,71),V(Half,9.5,79),Tone.Beam);
        Dress(Banister,F,V(-Half,-8.5,-9),V(Half,8.5,6),Tone.Beam);
        const int Count=FMath::Max(2,FMath::RoundToInt32(Half*2./74.));
        for(int K=0;Ornate && K<Count;++K)
            Gem(Kit.Art(Banister),Kit.At(F.At(V(FMath::Lerp(-Half,Half,(K+.5)/Count),0,38))),V(13,9.4,17),K%2?Gilt:Tone.Mark,Kit.Turn(Climb));
    };
    // Square ends lean back over the stair, so each starts far enough up to meet its newel.
    Slope(212.,700.,-693.);
    Slope(508.,700.,-477.);
    for(const double Y:{-693.,-477.})
    {
        Mass(Banister,V(722,Y-9.,-6),V(742,Y+9.,112),Tone.Beam);
        Dress(Banister,Street,V(219,Y-12.,112),V(245,Y+12.,121),Tone.Trim);
        Knob(Banister,V(732,Y,120.6),13.);
    }

    const int Landing=On.Landing=Part(EPart::Floor,{Pier},210);
    Boards(Landing,V(0,-700,Joist),V(230,-470,Deck),true,Honey,Amberwood);
    Dress(Landing,Side,V(-1,-7,286),V(7,231,310),Tone.Trim);
    Dress(Landing,Behind,V(-1,470,286),V(7,700,310),Tone.Trim);
    const int Guard=On.Guard=Part(EPart::Timber,{Landing},120);
    Railing(Guard,Side,0.,230.,Deck,14.);
    Railing(Guard,Behind,470.,686.,Deck,14.);
    const FBay Turnout(V(7,-693,0),Pi*.25);
    Dress(Guard,Turnout,V(-8,-8,Deck),V(8,8,566),Tone.Beam);
    Dress(Guard,Turnout,V(-11,-11,566),V(11,11,574),Tone.Trim);
    Bracket(Guard,Turnout,V(7,0,552),42.,14.);

    // From the patio to the lookout. A cross-braced trestle carries it, planted on one slab.
    constexpr double Stretch=375.,Climbing=228.;
    const int Trestle=On.Plinth=Part(EPart::Timber,{On.Patio[1][1]},190);
    Hull(Trestle,V(292,200,Deck),V(468,280,348));
    Hull(Trestle,V(292,280,Deck),V(468,355,397));
    Hull(Trestle,V(292,355,Deck),V(468,430,443));
    if(Ornate)
    {
        const V Wedge[]={Kit.At(V(292,140,Deck)),Kit.At(V(292,430,Deck)),Kit.At(V(292,430,489))};
        Plate(Kit.Art(Trestle),Wedge,Kit.Turn().GetAxisX()*176.,Tone.Board,Tone.Board,true);
    }
    for(const bool West:{false,true})
    {
        const FBay F(V(West?292.:468.,0,0),West?Pi:0.);
        const double S=West?-1.:1.;
        Dress(Trestle,F,V(-1,S*146.,Deck),V(4,S*431.,325),Tone.Beam);
        Dress(Trestle,F,V(-1,S*417.,325),V(4,S*431.,480),Tone.Beam);
        Dress(Trestle,F,V(-1,S*287.,325),V(4,S*299.,402),Tone.Beam);
        Lath(Trestle,F,V2(S*302.,328),V2(S*415.,466),10.,-1.,3.6,Tone.Mark);
        Lath(Trestle,F,V2(S*302.,398),V2(S*415.,328),10.,-1.,3.2,Tone.Mark);
        Lath(Trestle,F,V2(S*190.,326),V2(S*285.,390),9.,-1.,3.2,Tone.Mark);
    }
    const int Upper=On.Flight[1]=Kit.Stairs(V(380,105,Deck),Quarter,Stretch,Climbing,180.,Honey,Tone.Trim);
    Kit.RestOn(Upper,Trestle);
    const int Handrail=Part(EPart::Timber,{Upper},120);
    const Q Lift=Q(V::UpVector,Quarter)*Q(V::RightVector,-atan2(Climbing,Stretch));
    for(const double S:{-1.,1.})
    {
        const FBay F(V(380.+S*85.,315,Deck+(315.-105.)*Climbing/Stretch),Lift);
        Kit.Solid(Handrail,F.At(V(0,0,33)),V(200,5,43),Tone.Leaf,Lift);
        Dress(Handrail,F,V(-200,-7.5,71),V(200,7.5,79),Tone.Beam);
        Dress(Handrail,F,V(-200,-6.5,-9),V(200,6.5,6),Tone.Beam);
        for(int K=0;Ornate && K<5;++K)
            Gem(Kit.Art(Handrail),Kit.At(F.At(V(-160.+K*80.,0,38))),V(13,7.6,17),K%2?Gilt:Tone.Mark,Kit.Turn(Lift));
        Mass(Handrail,V(380.+S*85.-7.,105,Deck),V(380.+S*85.+7.,121,Deck+112.),Tone.Beam);
        Knob(Handrail,V(380.+S*85.,113,Deck+111.6),10.);
    }
}

// Boarded parapets round the patio, with cart wheels on the street.
void FMill::Parapets()
{
    const FBay Street(V(500,0,0),0.),South(V(0,-470,0),-Quarter),North(V(0,430,0),Quarter);
    for(int S=0;S<2;++S)
    {
        const int Id=Part(EPart::Timber,{On.Patio[S][1]},130);
        Railing(Id,Street,S?-20.:-470.,S?430.:-20.,Deck,16.,true);
        // A slim lamp standard at each corner takes one end of the bunting.
        const double Y=S?422.:-462.;
        Mass(Id,V(485,Y-7.,Deck),V(499,Y+7.,618),Tone.Beam);
        Dress(Id,Street,V(-20,Y-12.,618),V(4,Y+12.,626),Tone.Trim);
        if(Ornate)Gem(Kit.Art(Id),Kit.At(V(492,Y,637)),V(8,8,12),Gilt);
        Bracket(Id,Street,V(-2,Y,604),40.,14.);
        On.Parapet[S]=Id;
        if(S)Railing(Id,North,-484.,-470.,Deck,16.);
    }
    const int East=Part(EPart::Timber,{On.Patio[0][1]},120),West=Part(EPart::Timber,{On.Patio[0][0]},120);
    Railing(East,South,220.,484.,Deck,16.);
    Railing(West,South,-100.,10.,Deck,16.);
    const int Yardside=Part(EPart::Timber,{On.Patio[1][0],On.Patio[1][1]},120);
    Railing(Yardside,North,-290.,100.,Deck,16.);
    // Short returns at the back, where the patio is wider than the house.
    const FBay Behind(V(-115,0,0),Pi);
    Railing(West,Behind,390.,470.,Deck,15.);
    Railing(Yardside,Behind,-430.,-390.,Deck,15.);
}

// ---- Furniture ------------------------------------------------------------------------

void FMill::Workshop()
{
    const FBay Plan(V::ZeroVector,0.);

    // The millstones. Their spindle runs up to the slab above and helps to carry it.
    const int Rig=On.Rig=Part(EPart::Masonry,{},260);
    Kit.RestOn(On.Patio[1][1],Rig);
    const V Hub(320,250,0);
    Octagon(Rig,Hub+V(0,0,-20),98,82);
    Octagon(Rig,Hub+V(0,0,62),84,36);
    Hull(Rig,Hub+V(-11,-11,98),Hub+V(11,11,Joist));
    Hull(Rig,Hub+V(-42,-42,132),Hub+V(42,42,202));
    if(Ornate)
    {
        FMesh& Mesh=Kit.Art(Rig);
        const V Base=Kit.At(Hub);
        // A coopered tub in two hoops. Fresh meal lies in the gap between that and the stone.
        constexpr int Round=32;
        auto Girth=[](double Z){return 104.-2.*(Z+8.)/68.9;};
        Cooper(Rig,Hub,{{104.,-8.,Shaded(Tone.Board,.84)},{102.,60.9,Tone.Board}},Round);
        for(const double Z:{10.,42.})Strap(Rig,Hub,V2(Girth(Z),Z),V2(Girth(Z+7.),Z+7.),Round);
        // Sixteen curved lengths of a darker wood cap its rim. They are worn down outside, and the light
        // rolls over that edge with them.
        Spin(Mesh,Base,{{102.,60.9,Tone.Trim},{99.6,62.,Tone.Trim}},Round);
        for(int K=0;K<Round;K+=2)
        {
            const FPaint Length=Shaded(Tone.Trim,.86+.26*Quirk(Hub,60+K));
            for(int J=0;J<3;++J)
            {
                const double A=(K+J)*Tau/Round;
                const V Away(cos(A),sin(A),0),Top=Base+V(0,0,62);
                const int Here=Mesh.P.Num();
                Mesh.Vertex(Top+Away*99.6,(Away*.36+V::UpVector).GetSafeNormal(),Length);
                Mesh.Vertex(Top+Away*92.2,V::UpVector,Length);
                if(!J)continue;
                Mesh.Tri(Here-1,Here,Here-2);
                Mesh.Tri(Here-1,Here+1,Here);
            }
        }
        Spin(Mesh,Base,{{92.2,62.,Tone.Trim},{91.,57.,Shaded(Tone.Trim,.6)}},Round);
        Spin(Mesh,Base,{{91.6,58.,Shaded(Flour,.86)},{82.6,60.8,Flour}},Round);
        // The runner stone is knocked round at its edge, and bound with a hoop of its own.
        Mesh.Lathe(Base,58,93.4,83,83,Tone.Pale,Round);
        Spin(Mesh,Base,{{83.,93.4,Tone.Pale},{80.4,97.2,Tone.Pale},{76.,98.,Tone.Stone},{0.,98.,Tone.Stone}},Round);
        Strap(Rig,Hub,V2(83.,74.),V2(83.,82.),Round);
        for(int K=0;K<8;++K)
        {
            const Q Turned(V::UpVector,K*Pi/4.+.2);
            Kit.Box(Rig,Hub+V(0,0,98)+Turned.RotateVector(V(50,9,0)),V(29,2.2,1.4),Tone.Dark,Turned*Q(V::UpVector,.24));
        }
        // The hopper, on four legs that stand in the rim.
        for(int K=0;K<4;++K)
        {
            const FBay F(Hub,K*Quarter);
            const V Out=Kit.Turn(F.Turn).GetAxisX();
            Facet(Mesh,Kit.At(F.At(V(15,-15,132))),Kit.At(F.At(V(15,15,132))),Kit.At(F.At(V(43,43,196))),Kit.At(F.At(V(43,-43,196))),
                  K%2?Tone.Leaf:Tone.Deep,Out);
            Dress(Rig,F,V(38,-46,194),V(46,46,203),Tone.Beam);
            Spar(Rig,F.At(V(66.9,66.9,55)),F.At(V(42,42,198)),8.,8.,Tone.Beam);
        }
        Kit.Box(Rig,Hub+V(0,0,131),V(17,17,3),Tone.Beam);
        Kit.Box(Rig,Hub+V(0,0,192),V(41,41,4),Grain);
        Heap(Rig,Hub+V(0,0,195.6),V(40,40,16.4),Grain);
        Kit.Rod(Rig,Hub+V(0,0,96),Hub+V(0,0,Joist),10.,Tone.Beam,12);
        // A wooden crown wheel under the beams, and the pinion that drives it.
        const FBay Lid(Hub+V(0,0,240),Q(V::RightVector,-Quarter));
        Star(Rig,Lid,V::ZeroVector,14,70.,59.,9.,Tone.Trim,Tone.Beam,true);
        Star(Rig,Lid,V(-3,0,0),14,40.,40.,15.,Tone.Mark,Tone.Beam,true);
        const FBay Pinion(Hub+V(70,0,246),0.);
        Star(Rig,Pinion,V::ZeroVector,8,25.,17.,12.,Tone.Leaf,Tone.Beam,true);
        Kit.Rod(Rig,Hub+V(70,0,246),V(470,250,246),6.,Tone.Beam,6);
    }
    // Meal runs down a spout into a waiting sack. It is on the side that faces the arch, so
    // that the way in from the loading door stays wide.
    Hull(Rig,V(298,90,0),V(342,134,58));
    Sack(Rig,V(320,112,0),24.,54.,Linen,.3);
    Spar(Rig,V(318,152,68),V(320,118,56),17.,6.,Tone.Trim);

    // The shop counter fills the wall under the window.
    const int Counter=Part(EPart::Prop,{},130);
    Mass(Counter,V(420,-425,-6),V(470,-245,94),Tone.Board);
    Hull(Counter,V(414,-430,94),V(470,-240,100));
    Dress(Counter,Plan,V(414,-430,94),V(470,-240,100),Tone.Beam);
    const FBay Till(V(420,0,0),Pi);
    for(int K=0;K<3;++K)
        Door(Counter,Till,V2(248.+K*59.,10),V2(304.+K*59.,88),0.,2.4,Tone.Leaf,Tone.Deep,2,false);
    Bread(Counter,V(444,-404,100),17.,1.2,Toast);
    Bread(Counter,V(440,-372,100),15.,.7,Crust,.8,ELoaf::Ribbed);
    Bread(Counter,V(446,-338,100),18.,1.6,Glaze,.42,ELoaf::Plaited);
    // Brass scales, with grain in one pan and an iron weight in the other. The pillar is turned in one
    // piece with its foot. The beam thins from the pivot out to the two knobs that the pans hang from.
    if(Ornate)
    {
        FMesh& Mesh=Kit.Art(Counter);
        const FPaint Bright=Shaded(Gilt,1.12),Dull=Shaded(Gilt,.72);
        Spin(Mesh,Kit.At(V(442,-286,100)),{{7.4,0.,Dull},{7.6,1.1,Gilt},{6.,2.4,Bright},{2.5,3.8,Dull},{1.9,7.,Gilt},{2.7,17.,Gilt},{1.7,32.,Gilt},
                 {2.5,35.,Bright},{2.5,40.6,Gilt},{0.,43.,Bright}},10);
        Spin(Mesh,Kit.At(V(442,-286,138)),{{0.,-27.6,Bright},{1.5,-26.,Gilt},{.9,-24.,Dull},{1.9,0.,Gilt},{.9,24.,Dull},{1.5,26.,Gilt},{0.,27.6,Bright}},8,
             Kit.Turn(Q(V::ForwardVector,-Quarter)));
        for(const double Y:{-311.,-261.})
        {
            // Both pans are beaten out of sheet, with a rolled lip, and are lined as far as they show.
            const V Pan=Kit.At(V(442,Y,114));
            const int Sides=SidesFor(13.);
            if(Y<-300.)
            {
                Spin(Mesh,Pan,{{0.,0.,Dull},{8.,1.2,Gilt},{12.2,4.6,Gilt},{13.2,6.2,Bright},{12.5,6.4,Bright},{11.6,4.9,Gilt}},Sides);
                Spin(Mesh,Pan,{{12.,5.,Shaded(Grain,.84)},{8.6,7.2,Grain},{4.4,8.7,Grain},{0.,9.2,Grain}},Sides);
            }
            else
            {
                Spin(Mesh,Pan,{{0.,0.,Dull},{8.,1.2,Gilt},{12.2,4.6,Gilt},{13.2,6.2,Bright},{12.5,6.4,Bright},{11.6,4.9,Gilt},{7.4,1.9,Gilt},{0.,.9,Dull}},Sides);
                Spin(Mesh,Pan,{{3.9,1.2,Shaded(Iron,.8)},{4.5,2.4,Iron},{4.5,7.8,Iron},{3.7,8.8,Shaded(Iron,1.4)},{1.5,9.3,Iron},{1.1,10.1,Shaded(Iron,.8)},
                         {1.8,11.3,Iron},{0.,12.4,Shaded(Iron,1.4)}},SidesFor(4.5));
            }
            for(const double S:{-1.,1.})Cord(Counter,V(442,Y,138),V(442,Y+S*12.4,119.6),.8,Hemp,3);
        }
    }

    // Sacks for the road, inside the loading door.
    const int Load=Part(EPart::Prop);
    Hull(Load,V(-98,96,0),V(-8,250,62));
    Hull(Load,V(-88,118,62),V(-20,228,90));
    for(int I=0;I<2;++I)for(int J=0;J<3;++J)
        Sack(Load,V(-73.+I*41.,122.+J*51.,0),25.+(I+J)%2*1.5,60.,(I+J)%3==1?Tone.Mark:Linen,I*1.7+J);
    for(int J=0;J<2;++J)Bolster(Load,V(-54,146.+J*54.,76),V(33,23,15),.2+J*.3,J?Linen:Tone.Shade);

    // The oven. Its flue joins the stack outside.
    const int Oven=Part(EPart::Masonry,{},320);
    Mass(Oven,V(-731,-310,-20),V(-575,-72,84),Tone.Stone);
    Hull(Oven,V(-731,-290,84),V(-583,-90,146));
    Hull(Oven,V(-731,-246,146),V(-590,-134,182));
    Hull(Oven,V(-731,-232,182),V(-668,-148,Joist));
    Dress(Oven,Plan,V(-731,-312,76),V(-569,-72,87),Tone.Dark);
    Dress(Oven,Plan,V(-731,-232,170),V(-668,-148,Joist),Tone.Shade);
    Dress(Oven,Plan,V(-731,-238,196),V(-662,-142,206),Tone.Roof);
    const FBay Mouth(V(-583,-190,0),0.);
    if(Ornate)
    {
        // The dome is one skin of plaster that rolls over to the front, and the mouth is a real opening
        // as deep as an arm. Soot lines it, and at the back the heat glows through.
        const Q Lie=Kit.Turn(FRotationMatrix::MakeFromZX(V::ForwardVector,V::UpVector).ToQuat());
        FMesh& Mesh=Kit.Art(Oven);
        Spin(Mesh,Kit.At(V(0,-190,86)),{{100.,-731.,Tone.Shade},{100.,-594.,Tone.Shade},{100.,-594.,Tone.Shade},{97.,-586.5,Tone.Plaster},
                 {91.,-583.,Tone.Plaster},{54.,-583.,Tone.Plaster},{54.,-583.,Soot},{47.,-628.,Soot},{47.,-628.,Soot},
                 {30.,-628.,Blend(Soot,Ember,.5)},{0.,-628.,Blend(Soot,Ember,.95)}},16,Lie,-Quarter,Quarter);
        for(int K=0;K<9;++K)
        {
            // A ring of tiles round the mouth.
            const double A=Pi*(K+.5)/9.;
            Kit.Box(Oven,Mouth.At(V(3,59.*cos(A),90.+59.*sin(A))),V(5,9.6,8),K%2?Tone.Roof:Tone.Mark,Q(V::ForwardVector,A-Quarter));
        }
        Heap(Oven,Mouth.At(V(-22,0,86.8)),V(17,38,5.6),FPaint(0xd84012,.87f,0.f,.69f),14);
        if(Ornate)
        {
            // Two charred billets frame the hot heart of the oven.
            auto& Bed=Kit.Art(Oven);
            for(int S:{-1,1})
            {
                const V A=Kit.At(Mouth.At(V(-37,S*8.,92.)));
                const V B=Kit.At(Mouth.At(V(-7,S*29.,91.)));
                const V Tip=(B-A).GetSafeNormal();
                Bed.Rod(A,B,5.7,FPaint(0x462129,.9f),10);
                Bed.Rod(B,B+Tip*.44,5.44,FPaint(0xb3351a,.89f,0.f,.64f),10);
                Bed.Rod(A+V::UpVector*5.5,B+V::UpVector*5.5,.45,FPaint(0xff671f,.84f,0.f,1.45f),5);
            }
            Kit.Coals(Oven,Kit.At(Mouth.At(V(-22,0,92.))),16.,true);
        }
        Kit.Ignite(Oven,Kit.At(Mouth.At(V(-18,0,87))),26.,58.,27.,Kit.At(Mouth.At(V(16,0,122))));
    }
    Dress(Oven,Mouth,V(-1,-68,82),V(21,68,91),Tone.Dark);
    Ear(Oven,Mouth,V(1.8,-20,164),0.,38.,Gilt);
    const FBay Store(V(-575,-190,0),0.);
    Dress(Oven,Store,V(-1,-58,4),V(1.4,58,62),Soot);
    for(int J=0;J<2;++J)for(int K=0;K<4;++K)
        Billet(Oven,Store,V(1,-39.+K*25.+J*4.,17.+J*22.),11.,5.+(J+K)%2*3.,(J+K)%3?Tone.Board:Tone.Shade);
    // A peel leans on the corner.
    Dowel(Oven,V(-560,-84,2),V(-580,-80,168),1.9,Tone.Trim);
    Spar(Oven,V(-580.6,-80,166),V(-585,-79,212),20.,2.4,Tone.Board);

    // The kneading table, a closed trough with a floured top. There are 225 cm from it to the
    // door between the rooms, which is as much as the bots' chart asks of a way through.
    const int Table=Part(EPart::Prop,{},130);
    Mass(Table,V(-477,-82,-6),V(-363,52,80),Tone.Board);
    Hull(Table,V(-485,-90,80),V(-355,60,88));
    Dress(Table,Plan,V(-485,-90,80),V(-355,60,88),Tone.Trim);
    for(const bool Rear:{false,true})
    {
        const FBay F(V(Rear?-477.:-363.,-15,0),Rear?Pi:0.);
        for(const double S:{-1.,1.})
            Door(Table,F,V2(S<0.?-63.:3.,8),V2(S<0.?-3.:63.,74),0.,2.4,Tone.Leaf,Tone.Deep,3,false);
    }
    Dress(Table,Plan,V(-472,-76,87),V(-406,40,88.6),Flour);
    if(Ornate)
    {
        FMesh& Mesh=Kit.Art(Table);
        for(int K=0;K<5;++K)
        {
            // Dough left to prove. It has slumped a little on the board, and no two lumps are quite round
            // or lie the same way.
            constexpr int Sides=14;
            constexpr double Rings[][3]={{9.8,0.,.7},{11.4,3.4,.94},{9.6,8.6,1.},{5.4,12.2,1.03},{0.,13.4,1.04}};
            const FPaint& Dough=K%2?Flour:Linen;
            const V Spot=Kit.At(V(-458.+K%3*29.,-58.+K/3*30.+K%3*4.,88.2));
            Mould(Mesh,5,Sides,true,[&](int I,int J)
            {
                const double A=J*Tau/Sides,Out=Rings[I][0]*(1.+.05*sin(2.*A+1.9*K)+.025*sin(3.*A+4.1*K));
                return Spot+V(Out*cos(A),Out*sin(A),Rings[I][1]*(1.+.07*sin(2.3*K)));
            },[&](int I,int){return Shaded(Dough,Rings[I][2]);});
        }
        // A bowl of flour, with a hollow in the middle for the yeast. It stands on a low foot, and its rim is
        // as thick as a finger.
        const V Bowl=Kit.At(V(-381,32,88));
        const FPaint& Ware=Tone.Band;
        const int Round=SidesFor(22.);
        Spin(Mesh,Bowl,{{10.5,0.,Shaded(Ware,.6)},{10.8,1.4,Shaded(Ware,.86)},{14.8,3.2,Shaded(Ware,.96)},{19.2,8.2,Ware},{21.5,13.6,Ware},{22.2,16.8,Shaded(Ware,1.06)},
                 {21.8,18.3,Shaded(Ware,1.18)},{20.8,18.4,Shaded(Ware,1.12)},{19.6,15.,Shaded(Ware,.64)}},Round);
        Spin(Mesh,Bowl,{{20.2,14.6,Shaded(Flour,.86)},{13.8,17.4,Flour},{8.,17.5,Flour},{3.6,15.4,Shaded(Flour,.9)},{0.,14.2,Shaded(Flour,.8)}},Round);
        // The rolling pin. The barrel is turned from one piece of wood, with a dark handle at each end. The ends
        // of the barrel run out level before they meet the middle of it, so the light goes on over the joint.
        const V Butt(-469,12.5,93),Reach(60,19,0);
        const V Pin=Kit.At(Butt);
        const Q Lie=Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Reach.GetSafeNormal()));
        const FPaint& Handle=Tone.Beam;
        const FPaint Edge=Shaded(Toast,1.08),Joint=Shaded(Toast,.84),Worn=Shaded(Handle,1.2),Dark=Shaded(Handle,.84);
        Spin(Mesh,Pin,{{0.,0.,Worn},{1.7,.7,Worn},{2.1,2.8,Handle},{1.4,11.6,Dark},{1.4,11.6,Joint},{4.,11.8,Toast},{4.6,13.,Edge},{4.6,14.,Toast}},12,Lie);
        Mesh.Lathe(Pin,14.,48.9,4.6,4.6,Toast,12,0,Tau,Lie);
        Spin(Mesh,Pin,{{4.6,48.9,Toast},{4.6,49.9,Edge},{4.,51.1,Toast},{1.4,51.3,Joint},{1.4,51.3,Dark},{2.1,60.1,Handle},{1.7,62.2,Worn},{0.,62.9,Worn}},12,Lie);
    }
    Bread(Table,V(-378,-64,88),18.,.3,Crust);
    Bread(Table,V(-377,-34,88),17.,-.2,Toast,.42,ELoaf::Split);

    // Three meal bins along the wall, the middle one open.
    const int Bins=Part(EPart::Prop,{},130);
    Mass(Bins,V(-560,-361,-6),V(-300,-294,84),Tone.Board);
    const FBay Front(V(0,-294,0),Quarter);
    for(int K=0;K<3;++K)
    {
        const double U=343.+K*87.;
        Surround(Bins,Front,V2(U-34.,10),V2(U+34.,72),7.,-1.,3.,Tone.Beam);
        Dress(Bins,Front,V(-1,U-34.,10),V(1.2,U+34.,72),K==1?Tone.Leaf:Tone.Deep);
        Ear(Bins,Front,V(2.2,U,13),Quarter,50.,Gilt);
        if(K==1)
        {
            Heap(Bins,V(-U,-328,83.6),V(36,29,13.4),Flour);
            // Its lid stands open against the wall.
            Dress(Bins,Front.Set(V(-60,U,84),Q(V::RightVector,-.09)),V(-2,-37,-1),V(2,37,58),Tone.Trim);
        }
        else Spar(Bins,V(-U,-360,89),V(-U,-290,85.5),78.,5.,Tone.Trim);
    }
}

void FMill::Terrace()
{
    const FBay Plan(V::ZeroVector,0.);

    // Grain sacks under the overhang, either side of the way in to the loft.
    for(int S=0;S<2;++S)
    {
        const double Sign=S?1.:-1.;
        const int Id=Part(EPart::Prop,{On.Patio[S][0]});
        Hull(Id,V(-90,Sign*174.,Deck),V(4,Sign*336.,Deck+62.));
        Hull(Id,V(-80,Sign*196.,Deck+62.),V(-8,Sign*314.,Deck+90.));
        for(int I=0;I<2;++I)for(int J=0;J<3;++J)
            Sack(Id,V(-64.+I*42.,Sign*(201.+J*54.),Deck),26.+(I+J)%2*1.4,61.,(I+2*J)%4==1?Tone.Mark:(I+J)%3==2?Tone.Shade:Linen,I+J*1.4);
        for(int J=0;J<2;++J)Bolster(Id,V(-44,Sign*(226.+J*58.),Deck+76.),V(34,24,15),.15+J*.4,J?Tone.Mark:Linen);
    }

    // The long table, its benches and a parasol. This is where the bakery eats.
    const int Table=Part(EPart::Prop,{On.Patio[0][1]},120);
    Mass(Table,V(303,-422,Deck+71.),V(397,-198,Deck+79.),Tone.Board);
    for(const double Y:{-398.,-222.})
    {
        Hull(Table,V(318,Y-6.,Deck),V(382,Y+6.,Deck+71.));
        Dress(Table,Plan,V(322,Y-5.,Deck),V(378,Y+5.,Deck+8.),Tone.Beam);
        Dress(Table,Plan,V(318,Y-5.,Deck+62.),V(382,Y+5.,Deck+71.),Tone.Beam);
        Spar(Table,V(326,Y,Deck+6.),V(374,Y,Deck+64.),10.,9.,Tone.Beam);
        Spar(Table,V(374,Y,Deck+6.),V(326,Y,Deck+64.),9.,9.,Tone.Beam);
    }
    Dress(Table,Plan,V(346,-392,Deck+30.),V(354,-228,Deck+38.),Tone.Beam);
    Dress(Table,Plan,V(322,-423,Deck+78.4),V(378,-197,Deck+79.6),Tone.Cloth);
    Dress(Table,Plan,V(330,-424,Deck+78.8),V(370,-196,Deck+80.2),Flour);
    for(const double X:{256.,418.})
    {
        Mass(Table,V(X,-412,Deck+36.),V(X+29.,-208,Deck+43.),Tone.Trim);
        for(const double Y:{-390.,-236.})Dress(Table,Plan,V(X+4.,Y-5.,Deck),V(X+25.,Y+5.,Deck+36.),Tone.Beam);
    }
    Bread(Table,V(346,-392,Deck+80.),19.,1.4,Toast);
    Bread(Table,V(362,-350,Deck+80.),15.,.5,Crust,.85,ELoaf::Crossed);
    Bread(Table,V(338,-244,Deck+80.),20.,1.9,Glaze,.42,ELoaf::Plaited);
    if(Ornate)
    {
        FMesh& Mesh=Kit.Art(Table);
        // A jug with a full belly and a thick lip, which is drawn out into a spout across from the handle. For
        // every ring, how far out and how far up it is, how much light it keeps, and how far the spout
        // stands out from it.
        constexpr int Sides=16;
        constexpr double Jug[][4]={{7.6,0.,.62,0.},{8.4,1.3,.86,0.},{10.7,6.,.97,0.},{10.9,10.8,1.,0.},{8.8,18.,1.03,0.},{6.3,23.2,.92,.2},{6.8,26.2,1.,1.5},
                                   {7.4,27.4,1.16,2.6},{6.7,27.6,1.1,2.5},{5.5,24.2,.42,.6},{0.,20.,0.,0.}};
        Mould(Mesh,11,Sides,true,[&](int I,int J)
        {
            const double A=J*Tau/Sides,Spout=Jug[I][3]*FMath::Pow(FMath::Max(0.,-sin(A)),6.),Out=Jug[I][0]+Spout;
            return Kit.At(V(364.+Out*cos(A),-274.+Out*sin(A),Deck+80.+Jug[I][1]+.25*Spout));
        },[&](int I,int){return I>9?FPaint(Soot):Shaded(Tone.Leaf,Jug[I][2]);});
        // The handle is one bent roll of clay, stoutest where it joins the belly and the neck.
        auto Grip=[&](double Out,double Up){return Kit.At(V(364,-274.+Out,Deck+80.+Up));};
        const V Handle[]={Grip(9.4,8.4),Grip(13.6,10.),Grip(16.2,14.2),Grip(16.2,19.4),Grip(13.6,23.4),Grip(9.6,25.2),Grip(6.2,25.)};
        Tube(Mesh,Handle,7,Tone.Leaf,[](int I){return 1.35+.06*FMath::Square(I-3.);});
        // A cheese in its rind, which is worn round at both edges. It stands clear of the pole of the parasol.
        const FPaint Rind(0xe0983a,.6f);
        Spin(Mesh,Kit.At(V(338,-288,Deck+80.)),{{15.8,0.,Shaded(Rind,.72)},{17.3,1.9,Shaded(Rind,.94)},{17.5,6.2,Rind},{16.7,9.,Shaded(Rind,1.08)},{15.4,10.,Shaded(Rind,1.12)},
                 {15.4,10.,Grain},{0.,10.3,Grain}},SidesFor(17.5));
        // Eight gores, striped, on a pole through the table. Each is one sheet of cloth from the hem to
        // the crown. It is domed over the ribs, a little slack between them, and turned down at the rim.
        const V Mid(350,-310,0);
        Kit.Rod(Table,Mid+V(0,0,Deck),Mid+V(0,0,662),3.4,Tone.Beam,8);
        for(int K=0;K<8;++K)
        {
            // How far out, how high at a rib, and how much lower halfway to the next.
            constexpr double Rings[][3]={{128.,575.,4.},{126.,588.,-1.},{126.,588.,-1.},{88.,614.5,1.5},{46.,635.5,1.},{0.,652.,0.}};
            const FPaint& Gore=K%2?Flour:Tone.Cloth;
            Mould(Mesh,6,2,false,[&](int I,int J)
            {
                const double A=(K+.5*J)*Pi/4.+.2,R=Rings[I][0]*(J==1?.94:1.);
                return Kit.At(Mid+V(R*cos(A),R*sin(A),Rings[I][1]-(J==1?Rings[I][2]:0.)));
            },[&](int I,int){return I<2?Shaded(Gore,.9):Gore;});
            const V Way(cos(K*Pi/4.+.2),sin(K*Pi/4.+.2),0);
            const V Rib[]={Kit.At(Mid+V(0,0,647)),Kit.At(Mid+Way*64.+V(0,0,624)),Kit.At(Mid+Way*124.5+V(0,0,585.8))};
            Tube(Mesh,Rib,3,Tone.Beam,[](int){return 1.4;});
        }
        Knob(Table,Mid+V(0,0,651),6.6);
    }

    // A handcart brought up for the morning round.
    const int Cart=Part(EPart::Prop,{On.Patio[1][0]},100);
    Mass(Cart,V(64,276,Deck+28.),V(180,344,Deck+38.),Tone.Trim);
    Hull(Cart,V(64,276,Deck+38.),V(180,344,Deck+76.));
    for(const double Y:{276.,344.})Dress(Cart,Plan,V(62,Y-3.,Deck+36.),V(182,Y+3.,Deck+60.),Tone.Leaf);
    for(const double X:{64.,180.})Dress(Cart,Plan,V(X-3.,276,Deck+36.),V(X+3.,344,Deck+60.),Tone.Leaf);
    for(const double Y:{268.,352.})
    {
        const double S=Y<300.?-1.:1.;
        Hull(Cart,V(90,Y-5.,Deck),V(154,Y+5.,Deck+68.));
        Wheel(Cart,FBay(V(122,Y-S*4.,Deck+36.),S*Quarter),V::ZeroVector,36.,8.,Tone.Beam,Tone.Mark,true);
        Spar(Cart,V(68,Y-S*14.,Deck+34.),V(18,Y-S*12.,Deck+46.),6.,6.,Tone.Beam);
    }
    Dowel(Cart,V(122,266,Deck+36.),V(122,354,Deck+36.),3.4,Iron);
    Dress(Cart,Plan,V(74,306,Deck),V(82,314,Deck+30.),Tone.Beam);
    Sack(Cart,V(96,310,Deck+38.),22.,44.,Linen,.6);
    Bolster(Cart,V(146,296,Deck+52.),V(26,17,14),1.3,Tone.Mark);
    for(int K=0;K<3;++K)Bread(Cart,V(134.+K*15.,328,Deck+38.),17.,1.2+.2*K,K%2?Crust:Toast);

    // Wheat in a trough against the street, and a water butt in the corner.
    const int Trough=Part(EPart::Prop,{On.Patio[0][1]});
    Mass(Trough,V(446,-164,Deck),V(482,-34,Deck+38.),Tone.Board);
    Dress(Trough,Plan,V(443,-167,Deck+31.),V(483,-31,Deck+40.),Tone.Beam);
    Dress(Trough,Plan,V(449,-161,Deck+38.),V(479,-37,Deck+40.6),Tone.Dark);
    Stalks(Trough,V(450,-160,Deck+40.),V(478,-38,Deck+40.),16,66.);
    const int Butt=Part(EPart::Prop,{On.Patio[0][0]});
    Hull(Butt,V(-88,-444,Deck),V(-34,-390,Deck+82.));
    Cask(Butt,V(-61,-417,Deck),30.,82.,Tone.Board);
    const int Tub=Part(EPart::Prop,{On.Patio[1][1]});
    Hull(Tub,V(226,364,Deck),V(276,412,Deck+40.));
    if(Ornate)
    {
        // A clay pot with a thick round lip, filled almost to the top. The soil is heaped a little in the middle.
        const V Clay=Kit.At(V(251,388,Deck));
        const int Sides=SidesFor(29.);
        Spin(Kit.Art(Tub),Clay,{{19.5,0.,Shaded(Tone.Roof,.68)},{24.2,16.,Tone.Roof},{26.4,28.,Shaded(Tone.Roof,1.04)},{26.8,32.8,Shaded(Tone.Roof,.9)},
             {26.8,32.8,Shaded(Tone.RoofDeep,.84)},{29.3,34.,Tone.RoofDeep},{29.9,37.2,Shaded(Tone.RoofDeep,1.08)},{28.9,40.5,Shaded(Tone.RoofDeep,1.18)},
             {27.1,40.9,Shaded(Tone.RoofDeep,1.1)},{26.1,38.6,Shaded(Tone.RoofDeep,.5)}},Sides);
        Spin(Kit.Art(Tub),Clay,{{26.4,39.2,Shaded(Tone.Dark,.76)},{14.,40.5,Tone.Dark},{0.,40.9,Tone.Dark}},Sides);
        // Sunflowers look towards the street. Their stalks bend under the weight.
        for(int K=0;K<3;++K)
        {
            const V Root(251,388.+(K-1)*13.,Deck+40.),Head=Root+V(12,(K-1)*16.,K==1?84.:58.);
            const V Stalk[]={Kit.At(Root),Kit.At(FMath::Lerp(Root,Head,.55)-V(3,(K-1)*3.,0)),Kit.At(Head)};
            Tube(Kit.Art(Tub),Stalk,5,Green,[](int){return 1.8;});
            const V Joint=FMath::Lerp(Root,Head,.5);
            for(const double S:{-1.,1.})
                Blade(Kit.Art(Tub),Kit.At(Joint),Kit.At(Joint+V(2,S*16.,-2)),Kit.Turn().GetAxisX()*5.6,V(0,0,5),Olive,Green);
            const FBay Look2(Head,Q(V::RightVector,-.3));
            Star(Tub,Look2,V(-1,0,0),9,19.,12.,3.,Gilt,Grain,true,2.2);
            Puck(Tub,Look2,V(2,0,0),8.,3.,Glaze,10);
        }
    }

    // In the granary, two long bins of grain fill the low eaves.
    for(const double S:{-1.,1.})
    {
        const int Bin=Part(EPart::Prop,{On.Loft[1],On.Loft[2]},130);
        Mass(Bin,V(-466,S*294.,Deck),V(-196,S*361.,Deck+74.),Tone.Board);
        const FBay F(V(0,S*294.,0),-S*Quarter);
        const double Near=FMath::Min(S*-466.,S*-196.),Far=FMath::Max(S*-466.,S*-196.);
        Dress(Bin,F,V(-7,Near-3.,Deck+68.),V(4,Far+3.,Deck+78.),Tone.Beam);
        for(int K=0;K<3;++K)
        {
            const double A=FMath::Lerp(Near,Far,K/3.),B=FMath::Lerp(Near,Far,(K+1)/3.);
            Lath(Bin,F,V2(A+9.,Deck+6.),V2(B-9.,Deck+64.),8.,-1.,2.8,Tone.Mark);
            Lath(Bin,F,V2(A+9.,Deck+64.),V2(B-9.,Deck+6.),8.,-1.,2.3,Tone.Mark);
            Dress(Bin,F,V(-1,A-4.,Deck),V(4,A+5.,Deck+68.),Tone.Beam);
        }
        Dress(Bin,F,V(-1,Far-5.,Deck),V(4,Far+4.,Deck+68.),Tone.Beam);
        Heap(Bin,V(-331,S*328.,Deck+73.6),V(131,32,17.4),Grain,14);
        Spar(Bin,V(-270,S*318.,Deck+86.),V(-236,S*304.,Deck+118.),5.,5.,Tone.Trim);
    }
    // The granary keeper has a cot and a crate of lamps at the back.
    const int Cot=Part(EPart::Prop,{On.Loft[0]},110);
    Mass(Cot,V(-722,214,Deck),V(-540,300,Deck+34.),Tone.Trim);
    if(Ornate)
    {
        // A quilt that hangs over the sides, with soft edges all the way round.
        constexpr double Along[]={-718.,-715.,-704.,-552.,-539.,-536.},Fold[]={0.,.8,1.,1.,.8,0.};
        constexpr double Across[]={1.,.98,.86,0.,-.86,-.98,-1.},Rise[]={0.,.72,1.,1.06,1.,.72,0.};
        Mould(Kit.Art(Cot),6,6,false,[&](int I,int J)
        {
            return Kit.At(V(Along[I],257.+47.*Across[J],Deck+30.+16.*FMath::Min(Fold[I],Rise[J])));
        },[&](int I,int J){return Shaded(Tone.Cloth,.76+.24*FMath::Min(Fold[I],Rise[J]));});
    }
    Bolster(Cot,V(-697,257,Deck+51.),V(37,22,7.5),Quarter,Flour);
    Dress(Cot,Plan,V(-728,208,Deck),V(-720,306,Deck+78.),Tone.Leaf);
    const int Crate=Part(EPart::Prop,{On.Loft[0]});
    Mass(Crate,V(-722,-292,Deck),V(-650,-214,Deck+60.),Tone.Board);
    const FBay Slats(V(-650,-253,0),0.);
    Door(Crate,Slats,V2(-38,Deck+2.),V2(38,Deck+59.),0.,2.4,Tone.Board,Tone.Beam,4,true);
    Bolster(Crate,V(-686,-253,Deck+72.),V(32,24,13),.4,Linen);
}

// ---- Outdoors -------------------------------------------------------------------------

void FMill::Yard()
{
    const FBay Plan(V::ZeroVector,0.);

    // The grain wagon waits under the chute.
    const int Wagon=Part(EPart::Timber,{},150);
    const V Wain(690,850,0);
    Hull(Wagon,Wain+V(-92,-82,54),Wain+V(92,82,138));
    Dress(Wagon,Plan,Wain+V(-90,-72,52),Wain+V(90,72,61),Tone.Board);
    Dress(Wagon,Plan,Wain+V(-84,-9,37),Wain+V(84,9,53),Tone.Beam);
    for(const double S:{-1.,1.})
    {
        // The sides lean out.
        const FBay Flank=FBay(Wain+V(0,S*70.,60),S*Quarter).Set(V::ZeroVector,Q(V::RightVector,.2));
        Dress(Wagon,Flank,V(-2,-90,0),V(2,90,72),Tone.Leaf);
        Dress(Wagon,Flank,V(-3,-94,70),V(5,94,80),Tone.Beam);
        for(const double U:{-86.,0.,86.})Dress(Wagon,Flank,V(1,U-4.,-4),V(5.4,U+4.,71),Tone.Beam);
        for(const double U:{-43.,43.})Star(Wagon,Flank,V(1.8,U,36),8,24.,13.,1.8,Tone.Mark,Tone.Deep,false,2.4);
        const FBay End(Wain+V(S*88.,0,60),S>0.?0.:Pi);
        Dress(Wagon,End,V(-3,-76,0),V(1,76,58),Tone.Leaf);
        Dress(Wagon,End,V(-5,-83,56),V(4,83,65),Tone.Beam);
        for(const double U:{-50.,50.})Dress(Wagon,End,V(0,U-4.,-4),V(4,U+4.,57),Tone.Beam);
        Dowel(Wagon,Wain+V(S*52.,-90,43),Wain+V(S*52.,90,43),5.,Tone.Beam,6);
        for(const double X:{-52.,52.})
        {
            Hull(Wagon,Wain+V(X-34.,S*83.,-4),Wain+V(X+34.,S*95.,84));
            Wheel(Wagon,FBay(Wain+V(X,S*85.,43),S*Quarter),V::ZeroVector,44.,9.,Tone.Beam,Tone.Mark,true);
        }
    }
    Heap(Wagon,Wain+V(-4,0,112),V(80,76,38),Grain,16);
    Sack(Wagon,Wain+V(60,-34,110),19.,44.,Linen,.5);
    Sack(Wagon,Wain+V(58,18,106),20.,46.,Tone.Mark,1.9);
    Dowel(Wagon,Wain+V(-44,36,122),Wain+V(-74,62,206),1.9,Tone.Trim);
    Spar(Wagon,Wain+V(84,0,46),Wain+V(194,0,8),9.,10.,Tone.Beam);
    Dowel(Wagon,Wain+V(188,-26,9),Wain+V(188,26,9),3.4,Iron);

    // Grain pours only while there is a silo to give it and a wagon to take it.
    const int Stream=Kit.Tether(On.Drum,Wagon);
    if(Ornate)
    {
        // It runs off the chute, thins as it falls and spreads where it lands.
        FMesh& Mesh=Kit.Art(Stream);
        const V Fall[]={Kit.At(V(648,850,202)),Kit.At(V(656,850,189)),Kit.At(V(662,850,167)),Kit.At(V(666,850,143))};
        constexpr double Stout[]={8.4,9.6,7.8,11.};
        Rope(Mesh,Fall,8,[&](int I){return Stout[I];},[](int I,const V&){return Shaded(Grain,I==3?.88:1.);});
        Spin(Mesh,Kit.At(V(667,850,141)),{{29.,0.,Shaded(Grain,.86)},{18.,8.,Grain},{9.,14.8,Grain}},12);
    }

    // Barrels by the foot of the silo, and a wheel that waits for a wagon of its own.
    const int Casks=Part(EPart::Prop,{},110);
    const FBay Nook=FBay(Silo,-Pi*.25).Set(V(193,0,0));
    for(int K=0;K<2;++K)
    {
        const V Foot=K?V(88,-14,0):V(34,-46,0);
        const double R=K?24.:30.,Tall=K?60.:82.;
        Kit.Block(Casks,Nook.At(Foot+V(0,0,Tall*.5)),V(R*.9,R*.9,Tall*.5),Nook.Turn);
        Cask(Casks,Nook.At(Foot),R,Tall,K?Tone.Trim:Tone.Board);
    }
    const FBay Leaning=Nook.Set(V(8.5,46,47),Q(V::RightVector,-.22));
    Kit.Block(Casks,Leaning.At(V(4,0,0)),V(6,41,43),Leaning.Turn);
    Wheel(Casks,Leaning,V::ZeroVector,48.,8.,Tone.Beam,Tone.Cloth,true);

    // A sheaf stands at either side of the street arch, clear of the way in.
    for(const double S:{-1.,1.})
    {
        const int Id=Part(EPart::Prop);
        Hull(Id,V(529,S*167.,-4),V(573,S*211.,100));
        Sheaf(Id,V(551,S*189.,0),27.,108.);
    }

    // Hay behind, by the yard door.
    const int Hay=Part(EPart::Prop,{},120);
    auto Bale=[&](V Foot,double Turned)
    {
        const FBay F(Foot,Turned);
        Kit.Block(Hay,F.At(V(0,0,23)),V(52,25,23),F.Turn);
        if(!Ornate)return;
        // Pressed straw with its corners rubbed round, and two cords that follow them.
        constexpr double Corner[][2]={{1.,-.72},{1.,.72},{.8,1.},{-.8,1.},{-1.,.72},{-1.,-.72},{-.8,-1.},{.8,-1.}};
        constexpr double Rings[][2]={{-52.,0.},{-52.,.88},{-46.,1.},{46.,1.},{52.,.88},{52.,0.}};
        const FBay W=World(F);
        Mould(Kit.Art(Hay),6,8,true,[&](int I,int J)
        {
            return W.At(V(Rings[I][0],25.*Rings[I][1]*Corner[J][0],23.+23.*Rings[I][1]*Corner[J][1]));
        },[&](int I,int J){return I==2 || I==3?Shaded(Grain,J%2?.94:1.04):Blend(Grain,Hemp,I%5?.25:.55);});
        for(const double X:{-27.,27.})
            Mould(Kit.Art(Hay),2,8,true,[&](int I,int J)
            {
                return W.At(V(X+4.4*I-2.2,25.7*Corner[J][0],23.+23.7*Corner[J][1]));
            },[&](int,int){return Tone.Trim;});
    };
    Bale(V(-893,424,0),.07);
    Bale(V(-896,480,0),-.05);
    Bale(V(-889,452,46),.55);

    // A trough of wheat and flowers between the windows on the other side.
    const int Garden=Part(EPart::Prop);
    Mass(Garden,V(-518,-450,-8),V(-400,-404,36),Tone.Board);
    Dress(Garden,Plan,V(-522,-454,29),V(-396,-400,38),Tone.Beam);
    Dress(Garden,Plan,V(-514,-446,36),V(-404,-408,39),Tone.Dark);
    Stalks(Garden,V(-512,-430,38),V(-406,-410,38),11,78.);
    Bed(Garden,FBay(V(-459,-438,0),-Quarter),V(-6,-50,38),V(6,50,38));
}

// The baker's sign has a post of its own, so that it can be read from along the street: a
// pretzel, a crescent roll or a wreath of wheat. People can walk under it.
void FMill::Signpost()
{
    const FBay Plan(V::ZeroVector,0.);
    const V Root(690,452,0);
    const int Post=Part(EPart::Timber,{},150);
    Mass(Post,Root+V(-8,-8,-24),Root+V(8,8,388),Tone.Beam);
    if(!Ornate)return;
    Dress(Post,Plan,Root+V(-17,-17,-6),Root+V(17,17,20),Tone.Dark);
    Dress(Post,Plan,Root+V(-13,-13,20),Root+V(13,13,29),Tone.Pale);
    Dress(Post,Plan,Root+V(-11,-11,388),Root+V(11,11,396),Tone.Trim);
    Spar(Post,Root+V(0,6,368),Root+V(0,-128,368),10.,12.,Tone.Beam);
    Spar(Post,Root+V(0,-6,312),Root+V(0,-58,364),8.,9.,Tone.Trim);
    Gem(Kit.Art(Post),Kit.At(Root+V(0,-131,368)),V(7,9,9),Gilt,Kit.Turn());
    Vane(Post,Root+V(0,0,394),40.,22.,1.1-Look*.6,3+(Look+2)%3);

    const FBay Sign(Root+V(0,-70,304),0.);
    const FBay W=World(Sign);
    FMesh& Mesh=Kit.Art(Post);
    // Two rods hold it. They reach a little further down into the roll, which has round shoulders.
    for(const double U:{-26.,26.})Dowel(Post,Sign.At(V(0,U,Look==1?22.:30.)),Sign.At(V(0,U,63)),1.6,Iron,5);
    TArray<V,TInlineAllocator<40>> Line;
    if(Look==0)
    {
        // One length of dough with its ends crossed. Only half of it is written down, from an
        // end to the thick of the loop: along, up, out, and how stout it is there.
        constexpr double Size=44.;
        constexpr double Dough[][4]={{.46,-.58,.12,.09},{.24,-.22,.1,.1},{0.,.1,.11,.11},{-.26,.48,.03,.13},{-.62,.74,0.,.14},
                                     {-.95,.48,0.,.15},{-1.,.02,0.,.16},{-.76,-.46,0.,.18},{-.36,-.76,0.,.2},{0.,-.84,0.,.21}};
        auto Mark=[&](int I)
        {
            const int K=I>9?18-I:I;
            const double Hand=I>9?-1.:1.;
            return V(Hand*Dough[K][2],Hand*Dough[K][0],Dough[K][1])*Size;
        };
        // One more point beyond each end rounds it off.
        Line.Add(W.At(Mark(0)+(Mark(0)-Mark(1)).GetSafeNormal()*3.4));
        for(int I=0;I<=36;++I)
        {
            // Every second point is halfway along a smooth curve through its neighbours.
            const int A=I/2;
            const V Spot=I%2?(Mark(A)+Mark(A+1))*.5625-(Mark(FMath::Max(A-1,0))+Mark(FMath::Min(A+2,18)))*.0625:Mark(A);
            Line.Add(W.At(Spot));
        }
        Line.Add(W.At(Mark(18)+(Mark(18)-Mark(17)).GetSafeNormal()*3.4));
        auto Stout=[&](int I){return Dough[I>9?18-I:I][3];};
        const V Front=W.Turn.GetAxisX(),Low=-W.Turn.GetAxisZ();
        Rope(Mesh,Line,8,[&](int I){return I%38?.5*Size*(Stout((I-1)/2)+Stout(I/2)):0.;},[&](int I,const V& Face)
        {
            // Both faces are baked dark. The thick of it has torn open underneath, and is pale there.
            const double Torn=FMath::Square(FMath::Max(0.,Face|Low))*FMath::Max(0.,1.-FMath::Abs(I-19)/6.);
            return Blend(Blend(Toast,Glaze,.12+.5*FMath::Square(Face|Front)),Flour,.85*Torn);
        });
        // Salt along the thick of it, on both faces.
        for(int K=0;K<5;++K)
            for(const double S:{-1.,1.})
                Gem(Mesh,Line[17+K]+W.Turn.RotateVector(V(S*8.4,0,K%2?2.2:-2.2)),V(2.2,2.8,2.8),Flour,W.Turn);
    }
    else if(Look==1)
    {
        // Each turn of the dough laps over the one before it, up to the thick one in the middle. This is
        // half of the roll: how far along it, how much of its girth it keeps there, and how dark it is.
        constexpr double Dough[][3]={{0.,0.,.5},{.045,1.,.5},{.12,.86,.06},{.12,1.1,.58},{.19,1.06,.36},{.26,.88,.06},{.26,1.1,.58},{.33,1.05,.36},
                                     {.405,.9,.06},{.405,1.07,.58},{.5,1.04,.36}};
        auto Half=[](int I){return I>10?20-I:I;};
        for(int I=0;I<=20;++I)
        {
            const double S=Dough[Half(I)][0],A=FMath::Lerp(-.4,Pi+.4,I>10?1.-S:S);
            Line.Add(W.At(V(0,31.*cos(A),31.*sin(A)-10.)));
        }
        Rope(Mesh,Line,8,[&](int I)
        {
            const double* Turn=Dough[Half(I)];
            return Turn[1]*(.6+17.4*FMath::Pow(sin(Pi*Turn[0]),.7));
        },[&](int I,const V&){return Blend(Toast,Glaze,Dough[Half(I)][2]);});
    }
    else
    {
        Mesh.Hoop(W.Base,34.,3.,Tone.Shade,16,4,Facing(Sign));
        constexpr int Count=16;
        for(int K=0;K<Count;++K)
        {
            const double A=(K+.5)*Tau/Count;
            const V Away(0,cos(A),sin(A));
            for(const double S:{-1.,1.})
            {
                // The ears follow each other round the ring, one row splayed out from it and one row in.
                const V Heart=Away*(34.+S*6.)+V(S*2.,0,0),Reach=V(0,-sin(A-S*.5),cos(A-S*.5))*12.;
                Spike(Mesh,W.At(Heart-Reach),W.At(Heart+Reach),W.Turn.RotateVector(Away*S),4.8,K%2?Grain:Gilt);
            }
        }
        // A bow under it: two loops, two tails and the knot that holds them.
        for(const double S:{-1.,1.})
        {
            // How far out along the loop, how high it stands there and how thick it is.
            constexpr double Loop[][3]={{0.,0.,0.},{6.,3.4,2.6},{15.,6.8,4.},{22.,5.,3.2},{25.,0.,0.}};
            const V Way(0,S*cos(.35),sin(.35)),Over=V::ForwardVector^Way,Knot(0,0,-41);
            Mould(Mesh,5,6,true,[&](int I,int J)
            {
                const double A=J*Tau/6.;
                return W.At(Knot+Way*Loop[I][0]+Over*(Loop[I][1]*cos(A))+V(Loop[I][2]*sin(A),0,0));
            },[&](int I,int){return Shaded(Tone.Cloth,I%4?1.:.7);});
            Facet(Mesh,W.At(V(.6*S,S*.6,-42)),W.At(V(.6*S,S*4.6,-42)),W.At(V(.6*S,S*12.,-60)),W.At(V(.6*S,S*5.6,-61)),Tone.Cloth,W.Turn.GetAxisX());
        }
        Gem(Mesh,W.At(V(0,0,-41)),V(4.6,4.2,4.6),Shaded(Tone.Cloth,.85),W.Turn);
    }
}

// Pennants from lamp to lamp along the street, and from the hood of the hoist to the silo and
// the head of the stair. They hang clear of anyone on the decks below.
void FMill::Garlands()
{
    Bunting(On.Parapet[0],On.Parapet[1],V(492,-455,613),V(492,415,613),20.,21);
    Bunting(On.Hood,On.Cap,V(132,179,754),V(275,597,858),12.,11);
    Bunting(On.Hood,On.Guard,V(132,-179,754),V(9,-690,572),20.,14);
}

// ---- Loot, and a way to walk to each piece of it --------------------------------------

void FMill::Routes()
{
    // The mill room, straight in from the street, and the bakehouse from the yard behind.
    Kit.Chest(V(100,-385,0),Quarter);
    Kit.Walk({V(1620,0,0),V(500,0,0),V(380,0,0),V(200,-120,0),V(100,-245,0)});
    Kit.Chest(V(-205,275,0),Pi);
    Kit.Walk({V(-1400,215,0),V(-745,215,0),V(-560,215,0),V(-345,275,0)});

    // The granary, by the street stair, across the patio and under the hoist.
    Kit.Chest(V(-640,0,Deck),0.,On.Loft[0]);
    Kit.Walk({V(1620,0,0),V(1010,-420,0),V(860,-585,0),V(740,-585,0),V(230,-585,Deck),V(115,-585,Deck),V(115,-470,Deck),
              V(115,-200,Deck),V(10,0,Deck),V(-115,0,Deck),V(-500,0,Deck)});

    // The lookout. This leaves the walk above at a place that they share, so that it is
    // possible to change from one to the other without going back to the ground.
    Kit.Chest(V(380,1112,Perch),0.,On.Ring[1]);
    Kit.Walk({V(1620,0,0),V(1010,-420,0),V(860,-585,0),V(740,-585,0),V(230,-585,Deck),V(115,-585,Deck),V(115,-470,Deck),
              V(115,-200,Deck),V(250,-60,Deck),V(380,20,Deck),V(380,105,Deck),V(380,480,Perch),V(380,540,Perch),
              V(498.6,563.6,Perch),V(666.4,731.4,Perch),V(666.4,968.6,Perch),V(520,1112,Perch)});
}
}

void Thresh(FNightLandscape& Site,FVector Origin,double Yaw,int Edition)
{
    ThreshArt::FMill Mill(Site,Origin,Yaw,Edition);
    Mill.Stone();
    Mill.Bakehouse();
    Mill.Decks();
    Mill.Granary();
    Mill.Roofs();
    Mill.Hoist();
    Mill.Tower();
    Mill.Lookout();
    Mill.Flights();
    Mill.Parapets();
    Mill.Workshop();
    Mill.Terrace();
    Mill.Yard();
    Mill.Signpost();
    Mill.Garlands();
    Mill.Routes();
}
}
