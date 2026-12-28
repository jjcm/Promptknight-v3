#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// A jungle botanist's pavilion on the street side of Blossom Wood.
//
// +X looks down the approach. A specimen hall fills the middle of the plan and
// a fern house with a pointed glass vault runs along its -Y side. The +Y side
// belongs to one straight line of stairs, open to the sky from end to end. The
// first flight climbs from the street to a wide patio on the roof of the hall.
// The second goes on to a timber deck under a small crescent canopy.
//
//   0 cm    hall, fern house, three doors and a passage behind the stair
//   340 cm  open patio, with a shaded loggia below the deck
//   680 cm  observation deck
//
// Editions change slats, glazing, planting, crests and dyes. Panels, bodies,
// supports, sockets and walks come out the same in all three.
namespace ShoalArt
{
namespace FrondArt
{
using V=FVector;
using Q=FQuat;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI,Quarter=UE_DOUBLE_HALF_PI;
// Finished floors, and the underside of the patio.
constexpr double PatioZ=340.,DeckZ=680.,Soffit=316.;
// The fern house. Its vault is two arcs that lean together over the aisle.
constexpr double Aisle=-464.,Eaves=262.,ArcReach=447.6,ArcInset=219.6,ArcEnd=1.0577;
// Four flat plates stop a body on either side of the ridge. The glass and its
// ribs are only drawn, and bend this many times more over each of them.
constexpr int Facets=4,Bends=3;

const Paint JadeDeep(0x1d6b5e,.56f),Jade(0x2f9a80,.5f),JadePale(0x86cfae,.5f),Mint(0xc4ecd2,.52f);
const Paint Plaster(0xf5e6c8,.86f),Cream(0xfff2d4,.78f);
const Paint Honey(0xd28e4d,.66f),Umber(0x6b3b39,.7f),Board(0xe8c086,.74f),Plank(0xcf9b60,.76f);
const Paint Gilt(0xf3b94f,.34f,.5f,.08f);
const Paint AquaDeep(0x2c9a98,.2f,.08f,.16f),Aqua(0x74d3c4,.2f,.08f,.24f),AquaPale(0xc9f5e4,.2f,.05f,.3f);
const Paint Soil(0x5a3a35,.92f),Clay(0xdb7b4c,.76f);
const Paint Bottle(0x1f7048,.6f),Verdant(0x35a35c,.58f),Sprout(0x93d561,.58f),Bark(0x8a4a58,.7f);
const Paint Pollen(0xffd25e,.5f,0.f,.4f);

static V Lift(double Z){return V(0.,0.,Z);}
static V Around(double Angle,double Reach=1.,double Z=0.){return V(Reach*cos(Angle),Reach*sin(Angle),Z);}
static Paint Mixed(const Paint& A,const Paint& B,double T)
{
    const float U=float(FMath::Clamp(T,0.,1.));
    return Paint(FMath::Lerp(A.Color,B.Color,U),FMath::Lerp(A.Rough,B.Rough,U),FMath::Lerp(A.Metal,B.Metal,U));
}
// Darker or lighter, with the same glow.
static Paint Dim(const Paint& Tone,double Gain)
{
    const float K=float(Gain);
    return Paint(FLinearColor(Tone.Color.R*K,Tone.Color.G*K,Tone.Color.B*K,Tone.Color.A),Tone.Rough,Tone.Metal);
}
static Q Toward(V Run,V Up=V::UpVector){return FRotationMatrix::MakeFromXZ(Run,Up).ToQuat();}
// A smooth line through a few knots.
static TArray<V> Curve(const TArray<V>& Knots,int Steps)
{
    TArray<V> Line;
    const int Last=Knots.Num()-1;
    Line.Reserve(Last*Steps+1);
    for(int J=0;J<Last;++J)
    {
        const V A=Knots[FMath::Max(0,J-1)],B=Knots[J],D=Knots[J+1],E=Knots[FMath::Min(Last,J+2)];
        for(int K=0;K<Steps;++K)
        {
            const double T=double(K)/Steps;
            Line.Add(B+(D-A)*(.5*T)+(A*2.-B*5.+D*4.-E)*(.5*T*T)+(B*3.-A-D*3.+E)*(.5*T*T*T));
        }
    }
    Line.Add(Knots[Last]);
    return Line;
}
static double VaultHalf(double T){return ArcReach*cos(T)-ArcInset;}
static double VaultZ(double T){return Eaves+ArcReach*sin(T);}
// Half the width of the fern house at any height.
static double HalfAt(double Z)
{
    const double Rise=FMath::Clamp((Z-Eaves)/ArcReach,0.,1.);
    return FMath::Max(0.,ArcReach*FMath::Sqrt(1.-Rise*Rise)-ArcInset);
}
// Fill between two rows of corners that run counter-clockwise as seen from
// above. They need not have as many steps as each other, so each can be as
// fine as its size asks. The strip looks up when High lies inside Low, out
// when it lies above, and down when it lies outside.
static void Zip(Reef::FReefMesh& Mesh,int Low,int LowSteps,int High,int HighSteps)
{
    for(int I=0,J=0;I<LowSteps || J<HighSteps;)
    {
        const bool Upper=I==LowSteps || (J<HighSteps && (J+1)*LowSteps<=(I+1)*HighSteps);
        Mesh.Tri(Low+I,High+J,Upper?High+J+1:Low+I+1);
        ++(Upper?J:I);
    }
}
// The faces of a closed skin of rings between the corner First and another at
// the far pole. All of its corners are in the mesh already.
static void Stitch(Reef::FReefMesh& Mesh,int First,int Rings,int Sides)
{
    const int Pole=First+1+Rings*Sides;
    for(int K=0;K<Sides;++K)
    {
        const int Next=(K+1)%Sides;
        Mesh.Tri(First,First+1+K,First+1+Next);
        for(int J=1;J<Rings;++J)
        {
            const int High=First+1+J*Sides,Low=High-Sides;
            Mesh.Tri(Low+K,High+Next,Low+Next);
            Mesh.Tri(Low+K,High+K,High+Next);
        }
        Mesh.Tri(Pole-Sides+K,Pole,Pole-Sides+Next);
    }
}

// One face of the building. X points out of it, Y runs along it and Z is up.
struct FBay
{
    V Base;
    Q Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
    V Way(V Local) const {return Turn.RotateVector(Local);}
};
// An opening through a wall. None if it has no width.
struct FGap
{
    double From=0.,To=0.,Sill=0.,Head=0.;
    bool Open() const {return To>From;}
};
// One corner of a sheet: where it is, the way that it is lit, and its paint.
struct FKnot
{
    V Spot,Out;
    Paint Tone;
};
// One ring of a turned piece, measured from its axis and from its foot.
struct FRim
{
    double Reach,Rise;
    Paint Tone;
};
// The band between two closed rings. The corners of the plainer one are shared out
// over the finer one, and a ring with a single corner is a point.
static void Splice(Reef::FReefMesh& Mesh,int Low,int Below,int High,int Above)
{
    const int Most=FMath::Max(Below,Above);
    auto Corner=[Most](int First,int Count,int Step){return First+Step*Count/Most%Count;};
    for(int K=0;K<Most;++K)
    {
        const int A=Corner(Low,Below,K),B=Corner(Low,Below,K+1),D=Corner(High,Above,K+1),E=Corner(High,Above,K);
        if(A!=B)Mesh.Tri(A,D,B);
        if(D!=E)Mesh.Tri(A,E,D);
    }
}
// One corner of a thrown ring: how far out and how high it lies, how the light leans
// there (out, up, and on around the piece) and its paint.
struct FClay
{
    double Reach,Rise,Out,Up;
    Paint Tone;
    double Side=0.;
};
// A potter's wheel with one piece on it, thrown ring by ring from the foot up. Light
// follows the line that the potter drew and not the facets. So a ring may have more
// corners than its neighbour, where people see its outline, and they may ride up and
// down along the wall. A ring that is laid again without being joined changes the
// paint there, but not the light.
struct FWheel
{
    const FNightBuild& Kit;
    Reef::FReefMesh& Mesh;
    const V Foot;
    const double Phase;
    int Last=INDEX_NONE,Had=0;

    FWheel(FNightBuild& Site,int Id,V At,double Turn):Kit(Site),Mesh(Site.Art(Id)),Foot(At),Phase(Turn){}

    // The recipe is given the number of each corner.
    template<class TRecipe>
    void Ring(int Corners,bool Joined,TRecipe Recipe)
    {
        const int First=Mesh.P.Num();
        for(int K=0;K<Corners;++K)
        {
            const FClay Each=Recipe(K);
            const double Angle=Phase+K*2.*Pi/Corners;
            const V Ray=Around(Angle);
            Mesh.Vertex(Kit.At(Foot+Ray*Each.Reach+Lift(Each.Rise)),
                Kit.Heading.RotateVector((Ray*Each.Out+Around(Angle+Quarter,Each.Side,Each.Up)).GetSafeNormal()),Each.Tone);
        }
        if(Joined && Last>=0)Splice(Mesh,Last,Had,First,Corners);
        Last=First;
        Had=Corners;
    }
    // The same all the way round.
    void Ring(int Corners,const FClay& Each,bool Joined=true)
    {
        Ring(Corners,Joined,[&Each](int){return Each;});
    }
    // The same, but gathered into petals. The finest ring of them has Full corners, four
    // to a petal: a crease, one side, the crown and the other side. Those of a plainer ring
    // skip the sides.
    void Gather(int Corners,int Full,const FClay& Crown)
    {
        // How far it falls back, its shade, and how the light leans on around.
        static constexpr double Petal[][3]={{.055,.84,0.},{.014,.97,-.3},{0.,1.,0.},{.014,.97,.3}};
        Ring(Corners,true,[&](int K)
        {
            const double* Fold=Petal[K*Full/Corners%4];
            return FClay{Crown.Reach*(1.-Fold[0]),Crown.Rise,Crown.Out,Crown.Up,Dim(Crown.Tone,Fold[1]),Fold[2]*Crown.Out};
        });
    }
};
// How a stem ends: open, where something else hides it, drawn out to a point, or
// rounded off.
enum class ETail : uint8 {Open,Point,Round};
// How the upper face of a bent timber is laid: like the others, as planks across
// it, or not at all, where it lies against another timber.
enum class EUpper : uint8 {Plain,Planked,Hidden};

struct FDyes
{
    Paint Canopy,CanopyDeep,CanopyPale;   // the crescent and the parasol
    Paint Petal,PetalDeep,PetalPale;      // vines, always from red to pink
    Paint Shutter,ShutterDark;            // louvres and the wood behind them
    Paint Accent;                         // tiles, cushions and pots
};
static FDyes Mixture(int Look)
{
    switch(Look)
    {
    case 1:
        return {Paint(0x1fae9f,.62f),Paint(0x0f7277,.66f),Paint(0x9be8cf,.6f),
                Paint(0xf4489d,.55f,0.f,.12f),Paint(0xc4297f,.55f,0.f,.08f),Paint(0xffa9d5,.55f,0.f,.12f),
                Paint(0xf7d9a2,.7f),Paint(0x7a4358,.78f),Paint(0xff7f62,.6f)};
    case 2:
        return {Paint(0xf7a835,.62f),Paint(0xd4662f,.66f),Paint(0xffdf8e,.6f),
                Paint(0xff5a5f,.55f,0.f,.12f),Paint(0xd42e48,.55f,0.f,.08f),Paint(0xffb3a6,.55f,0.f,.12f),
                Paint(0xd3efc9,.7f),Paint(0x2f6f6b,.78f),Paint(0x29a7a4,.6f)};
    default:
        return {Paint(0xf0506f,.62f),Paint(0xb52d5b,.66f),Paint(0xffb0ad,.6f),
                Paint(0xff4d7e,.55f,0.f,.12f),Paint(0xd32a58,.55f,0.f,.08f),Paint(0xffa3bf,.55f,0.f,.12f),
                Paint(0xfbe9c2,.7f),Paint(0x9a5a3e,.78f),Paint(0xf5b445,.6f)};
    }
}

struct FPavilion
{
    FNightBuild Kit;
    const int Look;
    // Ornament only. No panel, body, support, socket or walk reads this.
    const bool Ornate;
    const FDyes Tint;

    // Panels that carry something built later. Pairs list the +Y one first,
    // or else the one nearer the street.
    int Street[3]={},Flank[2]={},Back[2]={},Party[2]={},Pier[2]={},Porch[2]={};
    int Dado[2]={},Glazing[2]={},Sill=0,Jamb[2]={},Lintel=0,Vault[4]={};
    // Quarters of the patio: front +Y, front -Y, rear +Y, rear -Y.
    int Patio[4]={},Flight=0,Post[3]={},Screen[3]={},Stilt[2]={},Deck[3]={};
    int Mast=0,Stay[2]={},Horn[2]={};

    FPavilion(FNightLandscape& Site,V Origin,double Yaw,int Edition)
        :Kit(Site,Origin,Yaw),Look((Edition%3+3)%3),Ornate(FApp::CanEverRender()),Tint(Mixture(Look)){}

    // Walls of the plan. Every bay plane is an outer face.
    static FBay Front(){return FBay(V(180.,0.,0.),0.);}
    static FBay Left(){return FBay(V(0.,620.,0.),Quarter);}
    static FBay Rear(){return FBay(V(-640.,0.,0.),Pi);}
    static FBay Glade(){return FBay(V(0.,-692.,0.),-Quarter);}
    static FBay Hall(){return FBay(V(0.,-204.,0.),Quarter);}

    // ---------------------------------------------------------------------
    // Structure. Everything in this group runs on every machine.

    int Make(Part Kind,std::initializer_list<int> Under,int Strength=0)
    {
        const int Id=Kit.Panel(Kind,Strength);
        for(int Support:Under)Kit.RestOn(Id,Support);
        return Id;
    }
    // Corners may arrive in any order.
    void Mass(int Id,V Lo,V Hi,const Paint& Tone)
    {
        Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Core(int Id,V Lo,V Hi)
    {
        Kit.Block(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs());
    }
    void Stone(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        Kit.Solid(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }
    // One plate behind a pitched surface. A to B is its low edge and E to D
    // the high one. The surface looks along (B-A)^(D-A). The bot chart wants
    // the upright axis of a body within 45 degrees of vertical, so a steep
    // plate stands on its low edge and a shallow one lies on its back.
    void Plate(int Id,V A,V B,V D,V E,double Deep)
    {
        const V Across=(B-A+D-E)*.5,Climb=(E-A+D-B)*.5,Out=(Across^Climb).GetSafeNormal();
        const V Middle=(A+B+D+E)*.25-Out*(Deep*.5);
        const double Long=Across.Size()*.5,Tall=Climb.Size()*.5;
        if(FMath::Abs(Out.Z)<.70711)Kit.Block(Id,Middle,V(Long,Deep*.5,Tall),Toward(Across,Climb));
        else Kit.Block(Id,Middle,V(Long,Tall,Deep*.5),Toward(Across,Out));
    }

    // ---------------------------------------------------------------------
    // Ornament. None of this does anything on a headless host.

    void Trim(int Id,V Lo,V Hi,const Paint& Tone)
    {
        if(Ornate)Kit.Box(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Dress(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }
    void Bar(int Id,V From,V To,double Radius,const Paint& Tone,int Sides=6)
    {
        if(Ornate)Kit.Rod(Id,From,To,Radius,Tone,Sides);
    }
    void Beam(int Id,V From,V To,double Wide,double Deep,const Paint& Tone,V Up=V::UpVector)
    {
        if(Ornate)Kit.Box(Id,(From+To)*.5,V(V::Distance(From,To)*.5,Wide,Deep),Tone,Toward(To-From,Up));
    }
    // A thin bar with both ends out of sight, for a quarter of the cost.
    void Wire(int Id,V From,V To,double Radius,const Paint& Tone,int Sides=5)
    {
        Stem(Id,{From,To},Radius,Radius,Tone,Sides);
    }
    // A strip fixed to a wall: its front and its two long edges. The back lies
    // on the wall and the ends run into the next strip.
    void Batten(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        if(!Ornate)return;
        auto Spot=[&](bool Out,bool Right,bool Top){return F.At(V(Out?Hi.X:Lo.X,Right?Hi.Y:Lo.Y,Top?Hi.Z:Lo.Z));};
        Face(Id,Spot(true,false,false),Spot(true,true,false),Spot(true,true,true),Spot(true,false,true),Tone,Tone);
        if(Hi.Z-Lo.Z>Hi.Y-Lo.Y)
        {
            Face(Id,Spot(true,true,false),Spot(false,true,false),Spot(false,true,true),Spot(true,true,true),Tone,Tone);
            Face(Id,Spot(false,false,false),Spot(true,false,false),Spot(true,false,true),Spot(false,false,true),Tone,Tone);
        }
        else
        {
            Face(Id,Spot(true,false,true),Spot(true,true,true),Spot(false,true,true),Spot(false,false,true),Tone,Tone);
            Face(Id,Spot(false,false,false),Spot(false,true,false),Spot(true,true,false),Spot(true,false,false),Tone,Tone);
        }
    }
    // A flat pane fading from edge AB to edge DE. It looks along (B-A)^(D-A).
    void Face(int Id,V A,V B,V D,V E,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Corner[]={Kit.At(A),Kit.At(B),Kit.At(D),Kit.At(E)};
        const V Normal=((Corner[1]-Corner[0])^(Corner[2]-Corner[0])).GetSafeNormal();
        const int K=Mesh.P.Num();
        for(int J=0;J<4;++J)Mesh.Vertex(Corner[J],Normal,J<2?Low:High);
        Mesh.Tri(K,K+2,K+1);
        Mesh.Tri(K,K+3,K+2);
    }
    // The same, turned to look along Out, so mirrored halves share a recipe.
    void Sheet(int Id,V A,V B,V D,V E,V Out,const Paint& Low,const Paint& High)
    {
        if((((B-A)^(D-A))|Out)<0.)
        {
            Swap(A,B);
            Swap(D,E);
        }
        Face(Id,A,B,D,E,Low,High);
    }
    // A half-round lath on a board. Its face passes through Foot and Head, Broad
    // is half its width and both edges fall back by Root to meet the board.
    void Lath(int Id,V Foot,V Head,V Broad,V Out,double Root,const Paint& Tone)
    {
        if(!Ornate)return;
        if(((Broad^(Head-Foot))|Out)<0.)Broad=-Broad;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const V Aside=Broad.GetSafeNormal();
        // How far across, how much of the root, how the light leans, its depth.
        static constexpr double Lines[][4]={{-1.,1.,-1.6,.76},{-.64,0.,-.4,1.},{.64,0.,.4,1.03},{1.,1.,1.6,.84}};
        for(const auto& Line:Lines)for(const V& End:{Foot,Head})
            Mesh.Vertex(Kit.At(End+Broad*Line[0]-Out*(Root*Line[1])),Kit.Heading.RotateVector((Out+Aside*Line[2]).GetSafeNormal()),Dim(Tone,Line[3]));
        for(int A=First;A<First+6;A+=2)
        {
            Mesh.Tri(A,A+3,A+2);
            Mesh.Tri(A,A+1,A+3);
        }
    }
    // One facet. Low paints the edge AB and High the point D.
    void Chip(int Id,V A,V B,V D,V Out,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        if((((B-A)^(D-A))|Out)<0.)Swap(A,B);
        auto& Mesh=Kit.Art(Id);
        const V Normal=Kit.Heading.RotateVector(((B-A)^(D-A)).GetSafeNormal());
        const int K=Mesh.P.Num();
        Mesh.Vertex(Kit.At(A),Normal,Low);
        Mesh.Vertex(Kit.At(B),Normal,Low);
        Mesh.Vertex(Kit.At(D),Normal,High);
        Mesh.Tri(K,K+2,K+1);
    }
    void Flag(int Id,double X0,double X1,double Y0,double Y1,double Z,const Paint& Tone)
    {
        Sheet(Id,V(X0,Y0,Z),V(X1,Y0,Z),V(X1,Y1,Z),V(X0,Y1,Z),V::UpVector,Tone,Tone);
    }
    // A turned surface with one paint at each rim.
    void Turned(int Id,V Heart,Q Pose,double Lo,double Hi,double R0,double R1,const Paint& Low,const Paint& High,
        int Steps,double From=0.,double To=2.*Pi)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Middle=Kit.At(Heart);
        const Q World=Kit.Turn(Pose);
        const V Up=World.GetAxisZ();
        const int First=Mesh.P.Num();
        for(int J=0;J<=Steps;++J)
        {
            const V Spoke=World.RotateVector(Around(FMath::Lerp(From,To,double(J)/Steps)));
            const V Normal=(Spoke*(Hi-Lo)+Up*(R0-R1)).GetSafeNormal();
            Mesh.Vertex(Middle+Spoke*R0+Up*Lo,Normal,Low);
            Mesh.Vertex(Middle+Spoke*R1+Up*Hi,Normal,High);
            if(!J)continue;
            const int K=First+(J-1)*2;
            if(R0>0.)Mesh.Tri(K,K+3,K+2);
            if(R1>0.)Mesh.Tri(K,K+1,K+3);
        }
    }
    void Upright(int Id,V Foot,double Lo,double Hi,double R0,double R1,const Paint& Tone,int Steps)
    {
        Turned(Id,Foot,Q::Identity,Lo,Hi,R0,R1,Tone,Tone,Steps);
    }
    // A turned piece with a curved outline, listed from its foot to its head.
    // The rings share their corners, so light bends over a belly or a lip. A
    // ring that is listed twice is a hard edge. With a flute there is one lobe to
    // every three sides. The spoke between two lobes falls back by that share
    // and lies in a little shade, and light rolls down into it from both.
    void Spun(int Id,V Foot,Q Pose,std::initializer_list<FRim> Outline,int Sides,double Flute=0.)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FRim* Rims=Outline.begin();
        const int Count=int(Outline.size());
        const V Base=Kit.At(Foot);
        const Q World=Kit.Turn(Pose);
        const V Up=World.GetAxisZ();
        auto Broken=[Rims](int J){return Rims[J].Reach==Rims[J+1].Reach && Rims[J].Rise==Rims[J+1].Rise;};
        int Below=0;
        for(int J=0;J<Count;++J)
        {
            // The outline bends on through a ring, unless it ends or breaks there.
            const bool Joined=J>0 && !Broken(J-1);
            const FRim& Here=Rims[J];
            const FRim& Prior=Rims[Joined?J-1:J];
            const FRim& After=Rims[J+1<Count && !Broken(J)?J+1:J];
            const double Upward=After.Rise-Prior.Rise,Inward=Prior.Reach-After.Reach;
            const bool Pole=Here.Reach<=0.;
            const int First=Mesh.P.Num();
            for(int K=0;K<(Pole?1:Sides);++K)
            {
                const double Fold=K%3?0.:Flute,Angle=K*2.*Pi/Sides;
                const V Spoke=World.RotateVector(Around(Angle));
                V Out=(Pole?Up*FMath::Sign(Inward):Spoke*Upward+Up*Inward).GetSafeNormal();
                if(Flute>0. && !Pole && K%3)Out+=World.RotateVector(Around(Angle+Quarter,(K%3==1?-3.:3.)*Flute));
                Mesh.Vertex(Base+Spoke*(Here.Reach*(1.-Fold))+Up*Here.Rise,Out.GetSafeNormal(),Dim(Here.Tone,1.-3.*Fold));
            }
            if(Joined)
            {
                const bool Shut=Prior.Reach<=0.;
                for(int K=0;K<Sides;++K)
                {
                    const int Next=(K+1)%Sides;
                    if(!Shut)Mesh.Tri(Below+K,Pole?First:First+Next,Below+Next);
                    if(!Pole)Mesh.Tri(Shut?Below:Below+K,First+K,First+Next);
                }
            }
            Below=First;
        }
    }
    // A thick coin with a soft rim. It shows its edge and its front.
    void Boss(int Id,V Heart,V Out,double Radius,double Proud,const Paint& Tone,int Steps)
    {
        Spun(Id,Heart,Q::FindBetweenNormals(V::UpVector,Out),{{Radius,0.,Dim(Tone,.82)},{Radius*.99,Proud*.5,Tone},
            {Radius*.95,Proud*.9,Tone},{Radius*.88,Proud,Tone},{0.,Proud,Tone}},Steps);
    }
    // Either pole is a single corner. It looks like the globe of the kit and
    // takes a third fewer.
    void Ball(int Id,V Heart,V Size,const Paint& Tone,int Steps,Q Pose=Q::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Middle=Kit.At(Heart);
        const Q World=Kit.Turn(Pose);
        const int Rows=Steps/2,First=Mesh.P.Num();
        auto Put=[&](double Angle,double Rise)
        {
            const V Way=Around(Angle,cos(Rise),sin(Rise));
            Mesh.Vertex(Middle+World.RotateVector(Size*Way),World.RotateVector((Way/Size).GetSafeNormal()),Tone);
        };
        Put(0.,-Quarter);
        for(int J=1;J<Rows;++J)for(int K=0;K<Steps;++K)Put(K*2.*Pi/Steps,Pi*(double(J)/Rows-.5));
        Put(0.,Quarter);
        Stitch(Mesh,First,Rows-1,Steps);
    }
    // A stuffed cushion, thin along its smallest side and squared off across
    // the others. The seam round its edge lies in a little shade.
    void Pillow(int Id,V Heart,V Size,const Paint& Cloth)
    {
        if(!Ornate)return;
        constexpr int Steps=12;
        auto& Mesh=Kit.Art(Id);
        const int Thin=Size.X<=Size.Y && Size.X<=Size.Z?0:Size.Y<=Size.Z?1:2,First=Mesh.P.Num();
        auto Put=[&](double Angle,double Reach,double Rise,double Light)
        {
            // Three corners round off each quarter, and the sides stay flat.
            const double C=cos(Angle),S=sin(Angle);
            const double Full=Reach*FMath::Pow(FMath::Pow(FMath::Abs(C),3.)+FMath::Pow(FMath::Abs(S),3.),-1./3.);
            V Way;
            Way[Thin]=Rise;
            Way[(Thin+1)%3]=C*Full;
            Way[(Thin+2)%3]=S*Full;
            const V Out=(Way/Size).GetSafeNormal();
            Mesh.Vertex(Kit.At(Heart+Way*Size),Kit.Heading.RotateVector(Out),Dim(Cloth,Light+.08*Out.Z));
        };
        static constexpr double Rows[][3]={{.72,-.74,1.},{1.,0.,.78},{.72,.74,1.}};
        Put(0.,0.,-1.,1.04);
        for(const auto& Row:Rows)for(int K=0;K<Steps;++K)Put((K+.5)*2.*Pi/Steps,Row[0],Row[1],Row[2]);
        Put(0.,0.,1.,1.04);
        Stitch(Mesh,First,3,Steps);
    }
    // An upholstered pad between two corners. Its edges are soft and its top is
    // a little fuller in the middle. Being one skin, it takes no grain.
    void Pad(int Id,V Lo,V Hi,const Paint& Cloth)
    {
        if(!Ornate)return;
        constexpr int Steps=12;
        constexpr double Corner=7.;
        auto& Mesh=Kit.Art(Id);
        const V Heart((Lo.X+Hi.X)*.5,(Lo.Y+Hi.Y)*.5,Lo.Z),Half=(Hi-Lo)*.5;
        // How far in from the sides, how high, how the light leans and its strength.
        static constexpr double Rows[][4]={{1.8,0.,-.7,.72},{0.,.42,.1,.94},{1.4,.9,1.2,1.06},{12.,1.08,8.,1.02}};
        int Below=INDEX_NONE;
        for(const auto& Row:Rows)
        {
            const int First=Mesh.P.Num();
            for(int K=0;K<Steps;++K)
            {
                // Three corners at each quarter, from one side round to the next.
                const int Side=K/3;
                const V Out=Around((Side+.5*(K%3))*Quarter);
                const double Sx=Side==0 || Side==3?1.:-1.,Sy=Side<2?1.:-1.,Curl=FMath::Max(1.,Corner-Row[0]);
                const V Spot(Sx*(Half.X-Row[0]-Curl),Sy*(Half.Y-Row[0]-Curl),Row[1]*2.*Half.Z);
                Mesh.Vertex(Kit.At(Heart+Spot+Out*Curl),Kit.Heading.RotateVector((Out+Lift(Row[2])).GetSafeNormal()),Dim(Cloth,Row[3]));
            }
            for(int K=0;Below>=0 && K<Steps;++K)
            {
                const int Next=(K+1)%Steps;
                Mesh.Tri(Below+K,First+Next,Below+Next);
                Mesh.Tri(Below+K,First+K,First+Next);
            }
            Below=First;
        }
        const int Crown=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Heart+Lift(2.2*Half.Z)),V::UpVector,Cloth);
        for(int K=0;K<Steps;++K)Mesh.Tri(Below+K,Crown,Below+(K+1)%Steps);
    }
    void Ring(int Id,V Heart,V Out,double Radius,double Gauge,const Paint& Tone,int Steps,double From=0.,double To=2.*Pi)
    {
        if(Ornate)Kit.Art(Id).Hoop(Kit.At(Heart),Radius,Gauge,Tone,Steps,6,
            Kit.Turn(Q::FindBetweenNormals(V::UpVector,Out)),From,To);
    }
    // A bent timber of constant section with eased edges. The path lies in the
    // plane square to Side, and its upper face looks along Run^Side. When it is
    // planked, that face is a strip of its own and takes boards laid across it.
    // When it is hidden, the lower edges are rounded like those of a moulding.
    void Bow(int Id,const TArray<V>& Path,V Side,double Under,double Over,double Wide,const Paint& Tone,EUpper Upper=EUpper::Plain)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Last=Path.Num()-1;
        const V Edge=Kit.Heading.RotateVector(Side);
        // Eight corners go round the section, two at every edge. The four faces
        // stay flat, and light turns on the narrow strips between them. Slender
        // bars are too fine for such strips. Their edges stay crisp, both corners
        // of one lie in the same place, and each face is lit as if it were a little
        // round. The list starts within a strip. Were it to start on a face, the
        // engraver would take the timber for a lathe and lay courses around it.
        const double Slim=FMath::Min(2.*Wide,Under+Over),Ease=Slim>10.?FMath::Min(2.,.22*Slim):0.;
        const double High=Upper==EUpper::Hidden?0.:Ease,Low=Upper==EUpper::Hidden?.36*Slim:Ease;
        const double Along[]={-Wide,High-Wide,Wide-High,Wide,Wide,Wide-Low,Low-Wide,-Wide};
        const double Rise[]={Over-High,Over,Over,Over-High,Low-Under,-Under,-Under,Low-Under};
        auto Crisp=[High,Low](int K){return (K<4?High:Low)<=0.;};
        for(int J=0;J<=Last;++J)
        {
            const V Run=Kit.Heading.RotateVector((Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal());
            const V Top=Run^Edge,Middle=Kit.At(Path[J]);
            const V Out[]={-Edge,Top,Top,Edge,Edge,-Top,-Top,-Edge},Near[]={Top,-Edge,Edge,Top,-Top,Edge,-Edge,-Top};
            for(int K=0;K<8;++K)
            {
                Mesh.Vertex(Middle+Edge*Along[K]+Top*Rise[K],Crisp(K)?(Out[K]+Near[K]*.28).GetSafeNormal():Out[K],Tone);
                // Even ones are the strips, and the first of the odd ones is the top.
                if(!J || (K==1 && Upper!=EUpper::Plain) || (K%2==0 && Crisp(K)))continue;
                const int A=First+(J-1)*8+K,B=First+(J-1)*8+(K+1)%8;
                Mesh.Tri(A,B,A+8);
                Mesh.Tri(B+8,A+8,B);
            }
        }
        if(Upper==EUpper::Planked)
        {
            const int Strip=Mesh.P.Num();
            for(int J=0;J<=Last;++J)
            {
                for(int K:{1,2})
                {
                    const V Corner=Mesh.P[First+J*8+K],Out=Mesh.N[First+J*8+K];
                    Mesh.Vertex(Corner,Out,Tone);
                }
                if(!J)continue;
                const int A=Strip+J*2-2;
                Mesh.Tri(A,A+1,A+2);
                Mesh.Tri(A+3,A+2,A+1);
            }
        }
        for(int End:{0,Last})
        {
            // The section is listed as it is seen from the foot of the path. A crisp
            // edge has a single corner here, so a slender bar ends in a plain square.
            const int Cap=Mesh.P.Num(),Flip=End?0:1;
            const V Out=Kit.Heading.RotateVector((End?Path[Last]-Path[Last-1]:Path[0]-Path[1]).GetSafeNormal());
            for(int K=0;K<8;++K)
            {
                if(K%2 && Crisp(K))continue;
                const V Corner=Mesh.P[First+End*8+K];
                Mesh.Vertex(Corner,Out,Tone);
            }
            for(int K=Cap+1;K+1<Mesh.P.Num();++K)Mesh.Tri(Cap,K+Flip,K+1-Flip);
        }
    }
    // A round stem along any path. Its ring is carried along without twisting.
    void Stem(int Id,const TArray<V>& Path,double R0,double R1,const Paint& Tone,int Sides=5,ETail Tail=ETail::Open)
    {
        Stem(Id,Path,R0,R1,Tone,Tone,Sides,Tail);
    }
    // The same, washed from one paint at its foot to another at its tip.
    void Stem(int Id,const TArray<V>& Path,double R0,double R1,const Paint& Low,const Paint& High,int Sides,ETail Tail=ETail::Open)
    {
        if(!Ornate || Path.Num()<2)return;
        auto& Mesh=Kit.Art(Id);
        // A point takes the place of the last ring.
        const int First=Mesh.P.Num(),Last=Path.Num()-1,Rings=Tail==ETail::Point?Last:Last+1;
        V Side=V::ZeroVector;
        for(int J=0;J<Rings;++J)
        {
            const V Run=(Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal();
            if(J)Side=(Side-Run*(Side|Run)).GetSafeNormal();
            else Side=(Run^(FMath::Abs(Run.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
            const V Over=Run^Side;
            const double Girth=FMath::Lerp(R0,R1,double(J)/Last);
            const Paint Tone=Mixed(Low,High,double(J)/Last);
            for(int K=0;K<Sides;++K)
            {
                const double Angle=K*2.*Pi/Sides;
                const V Out=Side*cos(Angle)+Over*sin(Angle);
                Mesh.Vertex(Kit.At(Path[J]+Out*Girth),Kit.Heading.RotateVector(Out),Tone);
                if(!J)continue;
                const int A=First+(J-1)*Sides+K,B=First+(J-1)*Sides+(K+1)%Sides;
                Mesh.Tri(A,A+Sides,B);
                Mesh.Tri(B+Sides,B,A+Sides);
            }
        }
        if(Tail==ETail::Open)return;
        // One corner closes it. A round end stands out by a little over half its girth.
        const V Onward=(Path[Last]-Path[Last-1]).GetSafeNormal();
        const int Tip=Mesh.P.Num(),Rim=Tip-Sides;
        Mesh.Vertex(Kit.At(Path[Last]+Onward*(Tail==ETail::Round?.6*R1:0.)),Kit.Heading.RotateVector(Onward),High);
        for(int K=0;K<Sides;++K)Mesh.Tri(Rim+K,Tip,Rim+(K+1)%Sides);
    }

    // A smooth sheet over the unit square, U along its rows and W across them.
    // It looks along dU^dW. One whose rows draw together to a Point at the end has
    // a single corner there, and a fan runs out to it from the row before.
    template<class TForm,class TTone>
    void Skin(Reef::FReefMesh& Mesh,int Rows,int Cols,TForm Form,TTone Tone,bool Point=false)
    {
        constexpr double Tiny=.004;
        const int First=Mesh.P.Num();
        auto Put=[&](double U,double W)
        {
            const double U0=FMath::Clamp(U,.02,.98),W0=FMath::Clamp(W,.02,.98);
            const V Rise=Form(U0+Tiny,W0)-Form(U0-Tiny,W0),Run=Form(U0,W0+Tiny)-Form(U0,W0-Tiny);
            Mesh.Vertex(Kit.At(Form(U,W)),Kit.Heading.RotateVector((Rise^Run).GetSafeNormal()),Tone(U,W));
        };
        for(int J=0;J<=(Point?Rows-1:Rows);++J)for(int K=0;K<=Cols;++K)
        {
            Put(double(J)/Rows,double(K)/Cols);
            if(!J || !K)continue;
            const int Here=First+J*(Cols+1)+K,Below=Here-Cols-1;
            Mesh.Tri(Below-1,Here,Here-1);
            Mesh.Tri(Below-1,Below,Here);
        }
        if(!Point)return;
        const int Tip=Mesh.P.Num();
        Put(1.,.5);
        for(int K=Tip-Cols;K<Tip;++K)Mesh.Tri(K-1,K,Tip);
    }
    // The same for a recipe that lights its own corners. It looks along
    // dRow^dCol, or the other way if it is turned over, so that mirrored halves
    // can share a recipe.
    template<class TKnot>
    void Weave(Reef::FReefMesh& Mesh,int Rows,int Cols,bool Over,TKnot Knot)
    {
        if(!Ornate)return;
        const int First=Mesh.P.Num();
        for(int J=0;J<=Rows;++J)for(int K=0;K<=Cols;++K)
        {
            const FKnot Each=Knot(J,K);
            Mesh.Vertex(Kit.At(Each.Spot),Kit.Heading.RotateVector(Each.Out.GetSafeNormal()),Each.Tone);
            if(!J || !K)continue;
            const int Here=First+J*(Cols+1)+K,Below=Here-Cols-1;
            Mesh.Tri(Below-1,Over?Here-1:Here,Over?Here:Here-1);
            Mesh.Tri(Below-1,Over?Here:Below,Over?Below:Here);
        }
    }

    // ---------------------------------------------------------------------
    // Things that grow.

    // A leaf that swells below its middle and closes to a point. Both halves
    // share the midrib, so light rolls from the shaded one to the bright one.
    // Flat is the side that sees the sky. The back bends toward it by Arch and
    // both edges fold up by Fold, each as a share of the width.
    void Leaf(int Id,V From,V Tip,V Flat,double Wide,const Paint& Tone,double Arch=.16,double Fold=.3)
    {
        if(!Ornate)return;
        if(Wide>=16.)
        {
            Broadleaf(Id,From,Tip,Flat,Wide,Tone,Arch,Fold);
            return;
        }
        auto& Mesh=Kit.Art(Id);
        const V Run=Tip-From,Ahead=Run.GetSafeNormal(),Across=(Run^Flat).GetSafeNormal(),Sky=Across^Ahead;
        const double Bend=5.*Arch*Wide/FMath::Max(1.,Run.Size());
        // There are over a thousand small ones. Two ribs will do for those.
        const int Rows=Wide<7.?3:Wide<14.?4:7,First=Mesh.P.Num(),Last=First+Rows*3-2;
        auto Put=[&](double Way,double Side,double Broad,double Light)
        {
            Mesh.Vertex(Kit.At(From+Run*Way+Across*(Side*Broad*Wide)+Sky*(Wide*(Arch*sin(Pi*Way)+Fold*Broad*FMath::Abs(Side)))),
                Kit.Heading.RotateVector((Sky-Ahead*(Bend*cos(Pi*Way))-Across*(1.67*Fold*Side)).GetSafeNormal()),Dim(Tone,Light));
        };
        Put(0.,0.,0.,.76);
        for(int J=1;J<Rows;++J)
        {
            // Full shoulders cover more than a kite would, so they stay a tenth in.
            const double T=double(J)/Rows,U=T*(.86+.14*T),Half=.9*sin(Pi*FMath::Pow(U,.8));
            Put(U,1.,Half,1.+.12*U);
            Put(U,0.,Half,.92+.12*U);
            Put(U,-1.,Half,.84+.14*U);
            const int A=First+J*3-2,B=A-3;
            if(J==1)
            {
                Mesh.Tri(First,A+1,A);
                Mesh.Tri(First,A+2,A+1);
                continue;
            }
            Mesh.Tri(B,B+1,A+1);
            Mesh.Tri(B,A+1,A);
            Mesh.Tri(B+1,B+2,A+2);
            Mesh.Tri(B+1,A+2,A+1);
        }
        Put(1.,0.,0.,1.1);
        Mesh.Tri(Last-3,Last-2,Last);
        Mesh.Tri(Last-2,Last-1,Last);
    }
    // The same for the few that are as broad as a plate and hang close to the
    // eye: a parasol, a crest or a finial. Either half swells between a pale
    // midrib and its hem, and veins sweep forward across it.
    void Broadleaf(int Id,V From,V Tip,V Flat,double Wide,const Paint& Tone,double Arch,double Fold)
    {
        // From hem to hem: how far across, how much of the fold it has climbed,
        // how steep the fold is there and the depth of the tone.
        struct FStrand{double Side,Rise,Steep,Light;};
        static constexpr FStrand Strands[]={{1.,1.,.6,1.04},{.54,.72,1.5,1.},{0.,0.,0.,1.2},{-.54,.72,-1.5,.88},{-1.,1.,-.6,.84}};
        constexpr int Rows=10,Cols=UE_ARRAY_COUNT(Strands);
        auto& Mesh=Kit.Art(Id);
        const V Run=Tip-From,Ahead=Run.GetSafeNormal(),Across=(Run^Flat).GetSafeNormal(),Sky=Across^Ahead;
        const double Bend=Pi*Arch*Wide/FMath::Max(1.,Run.Size());
        const int First=Mesh.P.Num(),Last=First+1+(Rows-1)*Cols;
        auto Put=[&](double Way,double Broad,const FStrand& Each,double Light)
        {
            const double Sweep=.05*FMath::Abs(Each.Side)*sin(Pi*Way);
            Mesh.Vertex(Kit.At(From+Run*(Way+Sweep)+Across*(Each.Side*Broad*Wide)+Sky*(Wide*(Arch*sin(Pi*Way)+Fold*Broad*Each.Rise))),
                Kit.Heading.RotateVector((Sky-Ahead*(Bend*cos(Pi*Way))-Across*(Fold*Each.Steep)).GetSafeNormal()),Dim(Tone,Light));
        };
        Put(0.,0.,Strands[2],.8);
        for(int J=1;J<Rows;++J)
        {
            // The outline of the smaller ones, cut more finely.
            const double T=double(J)/Rows,U=T*(.86+.14*T),Half=.9*sin(Pi*FMath::Pow(U,.8));
            const int A=First+1+(J-1)*Cols,B=A-Cols;
            for(int K=0;K<Cols;++K)
            {
                // Every other row is a vein, and the skin between them is fresher.
                const double Vein=K==1 || K==3?(J%2?.07:-.07):0.;
                Put(U,Half,Strands[K],Strands[K].Light*(.9+.14*U)+Vein);
                if(!K)continue;
                if(J==1)
                {
                    Mesh.Tri(First,A+K,A+K-1);
                    continue;
                }
                Mesh.Tri(B+K-1,B+K,A+K);
                Mesh.Tri(B+K-1,A+K,A+K-1);
            }
        }
        Put(1.,0.,Strands[2],1.16);
        for(int K=1;K<Cols;++K)Mesh.Tri(Last-Cols+K-1,Last-Cols+K,Last);
    }
    // Five petals, each with one edge under its neighbour, like oleander. The
    // twist makes every petal shade apart, and the cup rounds off each of them.
    void Blossom(int Id,V Where,V Out,double Size,const Paint& Tone,double Spin)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const Q Pose=Q::FindBetweenNormals(V::UpVector,Out)*Q(V::UpVector,Spin);
        if(Size>=18.)
        {
            // The few large ones have full petals with a rounded tip. Steps lie
            // closer together where the outline turns.
            const int Fine=Size>32.?6:5;
            auto Ease=[](double U){return U*(1.6-.6*U);};
            for(int K=0;K<5;++K)
            {
                const double Axis=K*Pi*.4,Edge=K%2?1.:1.07;
                Skin(Mesh,Fine,4,[&](double U,double W)
                {
                    // Rows bow forward more and more. The last of them lies along the
                    // round of the tip, where both its ends fall short of its middle.
                    const double T=Ease(U),Side=2.*W-1.,Short=.085*T*T*T*T;
                    const double Half=.36*FMath::Pow(FMath::Max(0.,sin(Pi*(.06+.94*FMath::Pow(T*(1.-Short),1.25)))),.6);
                    const double Cup=.05+.42*T-.28*T*T+.1*Side*Side*sin(Pi*T);
                    return Where+Pose.RotateVector((Around(Axis,.08+.92*T*(1.-Short*Side*Side))+Around(Axis+Quarter,Side*Half,Cup))*Size);
                },[&](double U,double W)
                {
                    const double T=Ease(U);
                    return Dim(Tone,Edge*(.62+.56*T-.12*T*T+.06*FMath::Abs(2.*W-1.)));
                });
            }
            Spun(Id,Where,Pose,{{.25*Size,.06*Size,Dim(Pollen,.66)},{.24*Size,.17*Size,Pollen},{.15*Size,.29*Size,Pollen},{0.,.34*Size,Pollen}},10);
            return;
        }
        // There are hundreds of small ones. All five petals hang on one heart and
        // on the notches between them. Lean tips the light out along the spoke
        // and Roll tips it on around the flower.
        const int Heart=Mesh.P.Num();
        auto Put=[&](double Angle,double Reach,double Rise,double Lean,double Roll,const Paint& Dyed)
        {
            Mesh.Vertex(Kit.At(Where+Pose.RotateVector(Around(Angle,Reach,Rise)*Size)),
                Kit.Heading.RotateVector(Pose.RotateVector((V::UpVector+Around(Angle,Lean)+Around(Angle+Quarter,Roll)).GetSafeNormal())),Dyed);
        };
        Put(0.,0.,.04,0.,0.,Dim(Tone,.7));
        for(int K=0;K<5;++K)
        {
            const double Axis=K*Pi*.4,Edge=K%2?1.:1.07;
            Put(Axis-Pi*.2,.32,.1,-.4,0.,Dim(Tone,.74));
            Put(Axis-.46,.75,.15,-.12,.02,Dim(Tone,.92*Edge));
            Put(Axis-.19,.99,.22,.14,-.2,Dim(Tone,1.04*Edge));
            Put(Axis+.2,.97,.31,.14,-.42,Dim(Tone,1.06*Edge));
            Put(Axis+.47,.73,.36,-.12,-.6,Dim(Tone,.98*Edge));
        }
        for(int K=0;K<25;++K)Mesh.Tri(Heart,Heart+1+(K+1)%25,Heart+1+K);
        const int Eye=Mesh.P.Num();
        Put(0.,0.,.36,0.,0.,Pollen);
        for(int K=0;K<5;++K)Put(K*Pi*.4,.21,.13,1.6,0.,Dim(Pollen,.84));
        for(int K=0;K<5;++K)Mesh.Tri(Eye,Eye+1+(K+1)%5,Eye+1+K);
    }
    // The green cup that a large flower sits in, wherever its back can be seen. Its
    // petals start a little above the end of the stalk, and this closes the gap.
    void Calyx(int Id,V Where,V Out,double Size)
    {
        Spun(Id,Where,Q::FindBetweenNormals(V::UpVector,Out),{{0.,-.09*Size,Verdant},{.1*Size,-.045*Size,Dim(Verdant,.84)},
            {.17*Size,.07*Size,Sprout}},8);
    }
    const Paint& Bloom(int K) const {return K%5==2?Tint.PetalPale:K%3==1?Tint.PetalDeep:Tint.Petal;}
    // A cushion of blossom and leaf that swells out of a pot, a wall or a rail.
    void Posy(int Id,V Heart,V Out,double Spread,int Count,int Key)
    {
        if(!Ornate)return;
        FRandomStream Dice(Key*977+Look*131+29);
        const Q Pose=Q::FindBetweenNormals(V::UpVector,Out);
        for(int K=0;K<Count;++K)
        {
            const double Angle=K*2.4+Key,U=FMath::Sqrt((K+.5)/Count);
            const V Away=Pose.RotateVector(Around(Angle));
            const V Seat=Heart+Away*(Spread*U)+Out*(Spread*.55*(1.-U*U));
            Blossom(Id,Seat,(Out+Away*(.8*U)).GetSafeNormal(),Dice.FRandRange(8.5f,12.5f),Bloom(K+Key),Angle);
            const V Tip=Heart+Away*(Spread*(U+.5))+Out*(Spread*.2);
            Leaf(Id,Heart+Away*(Spread*U*.6),Tip,Out,Spread*.2,K%3==0?Bottle:K%3==1?Verdant:Sprout);
        }
    }
    // A clipped head of boxwood, deep in its own shade and fresh toward the sky.
    void Topiary(int Id,V Heart,double Radius)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mesh.Globe(Kit.At(Heart),V(Radius,Radius,Radius*.93),Bottle,16,Kit.Turn());
        for(int K=First;K<Mesh.P.Num();++K)
        {
            // Tufts stand out all over it, but not at the poles, where the
            // corners of many triangles meet.
            const V Out=Mesh.N[K];
            const double Tuft=sin((K-First)*2.4)*cos((K-First)*.7)*(1.-Out.Z*Out.Z);
            Mesh.P[K]+=Out*(.9*Tuft);
            Mesh.Colors[K]=Mixed(Dim(Bottle,.62),Verdant,.42+.44*Out.Z+.16*Tuft).Color;
        }
    }
    // Leaves on alternate sides, and a blossom at every few knots. Facing tells
    // which way is out of the wall or the post at each knot. The stem greens
    // toward its tip and runs out there, and the last leaf grows on from it. It
    // takes a few more bends if the path is a tight one.
    template<class TFacing>
    void Creep(int Id,const TArray<V>& Path,TFacing Facing,double Girth,double Size,int Every,int Key,int Fine=1)
    {
        if(!Ornate || Path.Num()<3)return;
        FRandomStream Dice(Key*613+Look*71+11);
        Stem(Id,Curve(Path,Fine),Girth,Girth*.5,Bark,Mixed(Bark,Verdant,.6),5,ETail::Point);
        const int Last=Path.Num()-1;
        for(int K=1;K<=Last;++K)
        {
            const V Away=Facing(K),Run=(Path[FMath::Min(K+1,Last)]-Path[K-1]).GetSafeNormal();
            const V Across=(Run^Away).GetSafeNormal()*(K%2?1.:-1.),Seat=Path[K]+Away*(K<Last?Girth*.8:0.);
            const double Long=Size*Dice.FRandRange(1.25f,1.8f);
            Leaf(Id,Seat,Seat+(Across+Run*.6+Away*.3)*Long,Away,Size*.52,K%3==0?Bottle:K%3==1?Verdant:Sprout);
            if(K%Every==0)
                Blossom(Id,Seat+Away*(Size*.3)-Across*(Size*.45),(Away-Across*.35).GetSafeNormal(),
                    Size*Dice.FRandRange(.85f,1.15f),Bloom(K/Every+Key),K*1.9);
        }
    }
    void Vine(int Id,const TArray<V>& Path,V Away,double Girth,double Size,int Every,int Key)
    {
        Creep(Id,Path,[Away](int){return Away;},Girth,Size,Every,Key);
    }
    // The same, winding up a post.
    void Climber(int Id,V Foot,double Radius,double Z0,double Z1,double Turns,int Key)
    {
        if(!Ornate)return;
        const int Count=FMath::Max(8,FMath::RoundToInt32((Z1-Z0)/15.));
        auto Bearing=[=](int K){return Key*1.3+Turns*2.*Pi*K/Count;};
        TArray<V> Path;
        for(int K=0;K<=Count;++K)
            Path.Add(Foot+Around(Bearing(K),Radius,FMath::Lerp(Z0,Z1,double(K)/Count)));
        Creep(Id,Path,[&](int K){return Around(Bearing(K));},2.6,10.,3,Key,2);
    }
    // Every frond is a bent rib with slender leaflets that shorten to the tip.
    void Fern(int Id,V Foot,double Reach,double Rise,int Fronds,int Key,const Paint& Low,const Paint& High,
        double From=0.,double To=2.*Pi)
    {
        if(!Ornate)return;
        const int Steps=Reach<36.?7:9;
        FRandomStream Dice(Key*419+7);
        auto& Mesh=Kit.Art(Id);
        for(int K=0;K<Fronds;++K)
        {
            const V Out=Around(FMath::Lerp(From,To,(K+Dice.FRandRange(.2f,.8f))/Fronds)),Side=V::UpVector^Out;
            const double Long=Reach*Dice.FRandRange(.82f,1.06f),Tall=Rise*Dice.FRandRange(.8f,1.1f);
            // None of them grows quite straight.
            const double Sway=Long*.1*sin(K*2.4+Key);
            auto Rib=[&](double T){return Foot+Out*(Long*T)+Side*(Sway*T*T)+Lift(Tall*(2.3*T-1.75*T*T));};
            const int First=Mesh.P.Num();
            for(int J=0;J<=Steps;++J)
            {
                const double T=double(J)/Steps,Wide=Long*.27*sin(Pi*(.2+.75*T));
                const V Sky=((Out*Long+Side*(2.*Sway*T)+Lift(Tall*(2.3-3.5*T)))^Side).GetSafeNormal();
                Mesh.Vertex(Kit.At(Rib(T)),Kit.Heading.RotateVector(Sky),Mixed(Low,High,T*.7));
                if(J==Steps)break;
                // A pair of leaflets, left then right. Both meet the next point
                // of the rib, which is three vertices on from this one.
                const Paint Blade=Mixed(Low,High,.74+.26*T);
                for(double S:{-1.,1.})
                    Mesh.Vertex(Kit.At(Rib((J+1.)/Steps)+Side*(S*Wide)+Out*(Wide*.35)-Lift(Wide*.28)),
                        Kit.Heading.RotateVector((Sky+Side*(S*.42)).GetSafeNormal()),Blade);
                const int A=First+J*3;
                Mesh.Tri(A,A+3,A+1);
                Mesh.Tri(A,A+2,A+3);
            }
        }
    }
    // Thrown on a wheel, with a turned foot, a soft belly and a rolled lip as thick as
    // the clay. No two came off it quite alike. A glaze ends in a line above the foot
    // and leaves the clay bare there. The plain ones darken toward the foot, where they
    // drink. A Fine one leads its row: its glaze runs down in pointed leaves, or its lip
    // is pinched into petals if it has none. An Empty one is open down to the dark.
    void Pot(int Id,V Foot,double Radius,double Tall,const Paint& Tone,bool Fine=false,bool Empty=false)
    {
        if(!Ornate)return;
        // Some sixty of them stand about, so each has the corners that its size and its
        // place ask for. The lip has twice as many, because people look down on it.
        const bool Small=Radius<10.,Glazed=Tone.Rough<.74f,Pinched=Fine && !Glazed;
        const int Sides=Radius<14.5?12:Radius<20.?(Fine?16:14):20,Round=Small?Sides:2*Sides;
        const double Hand=sin(Foot.X*.7+Foot.Y*1.3+Foot.Z*.4);
        // Glaze shines and bare clay does not. Hands have worn the lip smooth on both.
        Paint Coat=Tone;
        if(Glazed)Coat.Rough*=.72f;
        Paint Worn=Dim(Coat,1.14);
        Worn.Rough=FMath::Min(Worn.Rough,Glazed?.32f:.55f);
        const Paint Bare=Glazed?Clay:Dim(Tone,.84);
        // The wall, by shares of the girth and the height. A glazed pot is the rounder one.
        const double Belly=(Glazed?.885:.865)+.018*Hand,Flare=(Belly-.73)/.34,Swell=((.93-Belly)/.29-Flare)/.63;
        auto Girth=[&](double T){return .73+(T-.16)*(Flare+Swell*(T-.5));};
        auto On=[&](double T,const Paint& Wash)
        {
            return FClay{Girth(T)*Radius,T*Tall,Tall,-(Flare+Swell*(2.*T-.66))*Radius,Wash};
        };

        // The foot ring reaches a little way into its shelf, so no light gets under it. A
        // pot that is sunk into the ground wears its ring that much higher.
        FWheel Wheel(Kit,Id,Foot,.37*Foot.X+.21*Foot.Y);
        const double Heel=.3+.07*Radius,Sunk=FMath::Max(0.,-Foot.Z),Neck=(Sunk+1.3*Heel)/Tall;
        Wheel.Ring(Sides,{.68*Radius,Sunk-1.,1.,-.15,Dim(Bare,.56)});
        if(Fine)
        {
            Wheel.Ring(Sides,{.705*Radius,Sunk+.4*Heel,1.,.05,Dim(Bare,.95)});
            Wheel.Ring(Sides,{.69*Radius,Sunk+.88*Heel,.6,.8,Dim(Bare,1.1)});
        }
        else if(!Small)Wheel.Ring(Sides,{.7*Radius,Sunk+.6*Heel,.85,.5,Dim(Bare,1.06)});
        if(!Small)Wheel.Ring(Sides,{.645*Radius,Neck*Tall,.8,-.6,Dim(Bare,.68)});
        if(Fine)Wheel.Ring(Sides,On(Neck+.012,Dim(Bare,.92)));

        // Four corners go to a leaf: its tip, one side, the notch and the next side.
        static constexpr double Leaves[]={0.,.36,1.,.36};
        const double Line=FMath::Max(.16+.03*Hand,Neck+.035),Tip=FMath::Max(.128,Neck+.03);
        for(int Over=0;Over<(Glazed?2:1);++Over)
        {
            const Paint Wash=Over?Dim(Coat,.88):Bare;
            if(Fine && Glazed)Wheel.Ring(2*Sides,!Over,[&](int K){return On(FMath::Lerp(Tip,.34,Leaves[K%4]),Wash);});
            else Wheel.Ring(Sides,!Over,[&](int K){return On(Line+(Glazed?.014*sin(K*4.*Pi/Sides+9.*Hand):0.),Wash);});
        }
        Wheel.Ring(Sides,On(.5,Coat));
        if(Radius>18.)
        {
            // The largest have a cordon thrown round the shoulder.
            Wheel.Ring(Sides,On(.625,Dim(Coat,.9)));
            Wheel.Ring(Sides,{(Girth(.655)+.03)*Radius,.655*Tall,.97,.24,Worn});
            Wheel.Ring(Sides,On(.685,Dim(Coat,.88)));
        }
        Wheel.Ring(Sides,On(.775,Dim(Coat,.8)));

        auto Roll=[&](int Corners,double Reach,double Rise,double Out,double Up,const Paint& Wash)
        {
            const FClay Each{Reach*Radius,Rise*Tall,Out,Up,Wash};
            if(Pinched)Wheel.Gather(Corners,Round,Each);
            else Wheel.Ring(Corners,Each);
        };
        if(!Small)Roll(Sides,1.045,.828,.75,-.66,Dim(Coat,.84));
        if(Fine)
        {
            Roll(Round,1.087,.862,.98,-.18,Coat);
            Roll(Round,1.078,.945,.9,.44,Worn);
        }
        else Roll(Round,1.09,.905,.95,.3,Dim(Coat,1.06));
        Roll(Round,1.01,1.,.12,.99,Worn);
        Roll(Fine?Round:Sides,.928,Small?.945:.962,-.74,.67,Dim(Coat,Small?.72:1.));
        if(!Small)Roll(Sides,.9,.85,-.97,.25,Dim(Coat,.5));
        if(Empty)
        {
            Wheel.Ring(Sides,{.8*Radius,.42*Tall,-.97,.25,Dim(Clay,.24)});
            Wheel.Ring(1,{0.,.4*Tall,0.,1.,Dim(Clay,.14)});
            return;
        }
        // The soil is heaped round the plant and falls away to the wall.
        Wheel.Ring(Sides,{(Small?.94:.915)*Radius,(Small?.925:.872)*Tall,.28,.96,Dim(Soil,.62)},false);
        Wheel.Ring(1,{0.,.95*Tall,0.,1.,Dim(Soil,1.15)});
    }
    // A greenstone urn, cut in one with its foot. A dozen petals are carved round the
    // bowl and stand a little proud of it. The colours part at crisp lines, but light
    // rolls on over them, up to a gilt lip.
    void Vase(int Id,V Foot)
    {
        if(!Ornate)return;
        constexpr int Sides=24,Round=2*Sides;
        FWheel Wheel(Kit,Id,Foot,0.);
        // How far out, how high, how the light leans, and its strength. A slab with a
        // worn edge, a bead, and a hollow that runs up into the waist.
        static constexpr double Plinth[][5]={{31.,-8.,1.,0.,.72},{31.,3.,1.,.1,1.},{29.8,4.8,.6,.8,1.26},{27.2,5.5,.35,.94,.94},
            {28.2,8.,1.,.1,1.06},{25.4,10.9,.55,.84,1.2},{20.6,12.7,.66,.75,.84},{18.5,14.2,.85,.53,.8}};
        for(const auto& Row:Plinth)Wheel.Ring(Sides,{Row[0],Row[1],Row[2],Row[3],Dim(JadeDeep,Row[4])});
        Wheel.Ring(Sides,{18.5,14.2,.85,.53,Dim(Jade,.8)},false);
        Wheel.Ring(Sides,{16.5,18.8,1.,-.05,Dim(Jade,.9)});
        Wheel.Gather(Round,Round,{18.9,28.,1.,-.42,Dim(Jade,.94)});
        Wheel.Gather(Round,Round,{26.6,40.,1.,-.62,Jade});
        Wheel.Gather(Round,Round,{33.6,51.,1.,-.44,Dim(Jade,1.06)});

        // The bowl behind the petals, and how fast it opens there.
        auto Girth=[](double Z){return 26.+(Z-40.)*(.6154-.01361*(Z-53.));};
        auto Open=[](double Z){return .6154-.01361*(2.*Z-93.);};
        // Each petal ends in a point. Its edge is a ledge that catches the light, and
        // between two of them the chisel went deeper.
        static constexpr double Tips[]={53.5,58.8,61.6,58.8},Proud[]={-.7,.75,.95,.75},Lean[]={0.,-.3,0.,.3};
        const Paint Edge=Mixed(Jade,JadePale,.6);
        Wheel.Ring(Round,true,[&](int K)
        {
            const int J=K%4;
            return FClay{Girth(Tips[J])+Proud[J],Tips[J],1.,.12,J?Edge:Dim(Jade,.7),Lean[J]};
        });
        auto Behind=[&](int K,double Out,double Up,const Paint& Tone)
        {
            const double Z=Tips[K%4]+1.1;
            return FClay{Girth(Z),Z,Out,Up,Tone};
        };
        Wheel.Ring(Round,true,[&](int K){return K%4?Behind(K,.86,.5,Edge):Behind(K,.7,-.7,Dim(Jade,.66));});
        Wheel.Ring(Round,false,[&](int K){return Behind(K,1.,-Open(Tips[K%4]+1.1),Dim(Jade,.84));});
        Wheel.Ring(Round,{37.4,66.,1.,-.06,Dim(Jade,1.02)});
        Wheel.Ring(Round,{37.4,66.,1.,-.06,JadePale},false);
        Wheel.Ring(Sides,{36.4,75.,.93,.36,JadePale});
        Wheel.Ring(Sides,{31.2,83.,.7,.7,Dim(JadePale,.8)});

        // The lip rolls over from its shaded underside to the soil within.
        Wheel.Ring(Sides,{30.8,82.2,.7,-.7,Dim(Gilt,.6)},false);
        Wheel.Ring(Round,{36.3,84.1,.72,-.69,Dim(Gilt,.86)});
        Wheel.Ring(Round,{38.2,87.6,1.,.02,Gilt});
        Wheel.Ring(Round,{37.4,90.5,.72,.7,Gilt});
        Wheel.Ring(Round,{35.4,91.8,.05,1.,Dim(Gilt,1.1)});
        Wheel.Ring(Round,{33.5,90.5,-.8,.6,Dim(Gilt,.92)});
        Wheel.Ring(Sides,{32.6,85.,-.98,.2,Dim(Gilt,.42)});
        Wheel.Ring(Sides,{33.2,86.2,.25,.97,Dim(Soil,.62)},false);
        Wheel.Ring(1,{0.,89.4,0.,1.,Dim(Soil,1.2)});
    }
    // One of four young plants. Foot is the soil it grows from.
    void Seedling(int Id,V Foot,double Size,int Key)
    {
        if(!Ornate)return;
        switch(Key%4)
        {
        case 0:
            Fern(Id,Foot,Size,Size*.9,6,Key,Bottle,Sprout);
            break;
        case 1:
        {
            const V Head=Foot+Around(Key*1.7,Size*.22,Size*1.15);
            Stem(Id,Curve({Foot,Foot+Lift(Size*.6),Head},3),1.5,1.,Bottle,Verdant,5,ETail::Round);
            for(int K=0;K<3;++K)Leaf(Id,Foot,Foot+Around(K*2.1+Key,Size*.62,Size*.42),V::UpVector,Size*.17,Verdant);
            Blossom(Id,Head,(V(.35,0.,.7)+Around(Key*1.7,.3)).GetSafeNormal(),Size*.42,Bloom(Key),Key*.7);
            break;
        }
        case 2:
            for(int K=0;K<7;++K)
                Leaf(Id,Foot,Foot+Around(K*2.4+Key,Size*(.75-.05*K),Size*(.2+.11*K)),V::UpVector,Size*.16,Mixed(Jade,Mint,K/7.));
            break;
        default:
            for(int K=0;K<4;++K)
            {
                const V Tip=Foot+Around(K*1.6+Key,Size*.5,Size*(.7+.12*K));
                Stem(Id,Curve({Foot,Foot+Lift(Size*.4),Tip-Lift(Size*.12)},2),1.2,.9,Bottle,Verdant,4,ETail::Point);
                Leaf(Id,Tip-Around(K*1.6+Key,Size*.28),Tip+Around(K*1.6+Key,Size*.4,-Size*.1),V::UpVector,Size*.27,K%2?Sprout:Verdant);
            }
        }
    }

    // ---------------------------------------------------------------------
    // Joinery and collections.

    // Coloured water in blown glass, a sprig against it and a cork. Jars on a
    // shelf are left open toward the boards behind them, where nobody can look,
    // and what that saves goes into a rounder front.
    void Jar(int Id,V Foot,double Radius,double Tall,V Out,int Key,bool Shelved=false)
    {
        if(!Ornate)return;
        const Paint Liquid[]={Paint(0x6fd6c4,.18f,.04f,.3f),Paint(0xffa6b4,.18f,.04f,.3f),Paint(0xffcf73,.18f,.04f,.34f),
                              Paint(0xb8dc74,.18f,.04f,.28f),Paint(0xb7a3ec,.18f,.04f,.3f)};
        const Paint& Water=Liquid[Key%5];
        // How wide, how high, how the light leans and its strength. Three rows hold
        // the water. Six more are clear glass, from its surface to a rolled lip.
        static constexpr double Rows[][4]={{.84,0.,-.9,.46},{1.,.06,-.12,.66},{1.,.67,0.,1.08},
            {1.,.67,0.,1.},{.94,.785,.42,1.04},{.74,.868,1.5,1.1},{.62,.892,.2,.84},{.72,.917,.05,1.08},{.6,.955,1.6,1.16}};
        const int Cols=Shelved?9:12;
        const double Sweep=(Shelved?1.5:2.)*Pi,Facing=FMath::Atan2(Out.Y,Out.X);
        auto Blow=[&](int From,int Last,const Paint& Stuff)
        {
            Weave(Kit.Art(Id),Last-From,Cols,false,[&](int Row,int Col)
            {
                const auto& Each=Rows[From+Row];
                const double Side=2.*Col/Cols-1.;
                const V Spoke=Around(Facing-.5*Sweep*Side);
                return FKnot{Foot+Spoke*(Each[0]*Radius)+Lift(Each[1]*Tall),Spoke+Lift(Each[2]),
                    Dim(Stuff,Each[3]*(1.04-.16*Side*Side))};
            });
        };
        Blow(0,2,Water);
        Blow(3,8,Mixed(Water,AquaPale,.7));
        Spun(Id,Foot,Q::Identity,{{.62*Radius,.93*Tall,Dim(Plank,.82)},{.6*Radius,.995*Tall,Board},{0.,1.01*Tall,Board}},8);
        // The sprig bends round the glass with it.
        const V Glass=Foot+Out*(Radius+.4);
        Leaf(Id,Glass+Lift(Tall*.12),Glass+Lift(Tall*.62),Out,Radius*.42,Key%3?Bottle:Tint.PetalDeep,.06,-.2);
    }
    // A lantern fruit on its stalk: a paper husk, lit from inside, that hangs
    // to a point from four sepals. It ends Cord+2.6*Radius below the hook.
    // Never give one to a glass panel, because those hide their lamps.
    void Lantern(int Id,V Hook,double Cord,double Radius)
    {
        if(!Ornate)return;
        const double High=Cord+1.1*Radius;
        const V Middle=Hook-Lift(High);
        const Paint Husk(Look==1?0xffb042:Look==2?0xff8a3c:0xff6a50,.5f,0.f,2.4f),Lit(0xffcf74,.5f,0.f,3.8f);
        const Paint Warm=Mixed(Husk,Lit,.6);
        // Six lobes of paper swell between creases that are a little darker, and
        // the husk is drawn out to a point.
        Spun(Id,Middle,Q::Identity,{{0.,-1.5*Radius,Husk},{.13*Radius,-1.3*Radius,Husk},{.49*Radius,-.93*Radius,Mixed(Husk,Warm,.5)},
            {.78*Radius,-.56*Radius,Warm},{.95*Radius,-.22*Radius,Lit},{Radius,.08*Radius,Lit},{.95*Radius,.35*Radius,Mixed(Lit,Husk,.5)},
            {.76*Radius,.64*Radius,Husk},{.43*Radius,.87*Radius,Husk},{.16*Radius,.97*Radius,Husk}},18,.07);
        // A green cup holds the husk. The stalk that grows out of it turns to wood
        // on its way up, and a gilt cup ties it to the timber.
        Spun(Id,Middle,Q::Identity,{{.31*Radius,.87*Radius,Bottle},{.27*Radius,.98*Radius,Verdant},{1.7,1.05*Radius,Verdant},
            {1.4,High-2.3,Umber},{1.4,High-2.3,Gilt},{2.8,High-1.3,Gilt},{3.,High+.4,Gilt}},6);
        for(int K=0;K<4;++K)
        {
            // Sepals arch clear of the shoulder of the husk.
            const V Out=Around(K*Quarter+.4);
            Leaf(Id,Middle+Lift(1.08*Radius),Middle+Out*(1.06*Radius)+Lift(.42*Radius),(Out+V::UpVector).GetSafeNormal(),.3*Radius,
                K%2?Sprout:Verdant,.55);
        }
        Kit.Kindle(Id,Kit.At(Middle),Radius,0xffa04a);
    }
    // A low four-sided stud.
    void Stud(int Id,const FBay& F,double Y,double Z,double Wide,double Tall,double Proud,const Paint& Low,const Paint& High)
    {
        const V Rim[]={F.At(V(Proud,Y+Wide,Z)),F.At(V(Proud,Y,Z+Tall)),F.At(V(Proud,Y-Wide,Z)),F.At(V(Proud,Y,Z-Tall))};
        for(int K=0;K<4;++K)
            Chip(Id,Rim[K],Rim[(K+1)%4],F.At(V(Proud+Wide*.5,Y,Z)),F.Way(V::ForwardVector),Low,High);
    }
    // Louvres in a timber frame. Each edition lays its slats another way:
    // straight across, in chevrons, or as upright fins behind a leaf.
    void Louvre(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,double Proud=2.)
    {
        if(!Ornate)return;
        auto Spot=[&](double Out,double Y,double Z){return F.At(V(Proud+Out,Y,Z));};
        const double Wide=Y1-Y0,Tall=Z1-Z0,Middle=(Y0+Y1)*.5;
        const V Out=F.Way(V::ForwardVector);
        const Paint& Slat=Tint.Shutter;
        const Paint Lip=Dim(Slat,1.08),Root=Dim(Slat,.7);
        Face(Id,Spot(.6,Y0,Z0),Spot(.6,Y1,Z0),Spot(.6,Y1,Z1),Spot(.6,Y0,Z1),Tint.ShutterDark,Tint.ShutterDark);
        if(Look==1)
        {
            const double Peak=FMath::Min(30.,Wide*.24);
            const int Count=FMath::Max(1,FMath::FloorToInt32((Tall-Peak)/15.));
            const double Step=(Tall-Peak)/Count;
            for(int K=0;K<Count;++K)
            {
                const double Z=Z0+K*Step;
                Face(Id,Spot(7.5,Y0,Z+1.5),Spot(7.5,Middle,Z+Peak+1.5),Spot(1.,Middle,Z+Peak+Step-1.),Spot(1.,Y0,Z+Step-1.),Lip,Root);
                Face(Id,Spot(7.5,Middle,Z+Peak+1.5),Spot(7.5,Y1,Z+1.5),Spot(1.,Y1,Z+Step-1.),Spot(1.,Middle,Z+Peak+Step-1.),Lip,Root);
            }
            Chip(Id,Spot(5.,Y0,Z0),Spot(5.,Y1,Z0),Spot(5.,Middle,Z0+Peak),Out,Tint.Accent,Tint.Accent);
            for(double Y:{Y0,Y1})Chip(Id,Spot(5.,Y,Z1-Peak),Spot(5.,Middle,Z1),Spot(5.,Y,Z1),Out,Tint.Accent,Tint.Accent);
        }
        else if(Look==2)
        {
            const int Count=FMath::Max(2,FMath::RoundToInt32(Wide/15.));
            const double Step=Wide/Count;
            for(int K=0;K<Count;++K)
            {
                const double Y=Y0+K*Step;
                Face(Id,Spot(1.,Y,Z0),Spot(7.5,Y+Step-2.,Z0),Spot(7.5,Y+Step-2.,Z1),Spot(1.,Y,Z1),K%2?Slat:Root,Lip);
            }
            const double Size=FMath::Min(Wide,Tall)*.3;
            Leaf(Id,Spot(8.5,Middle,(Z0+Z1)*.5-Size),Spot(8.5,Middle,(Z0+Z1)*.5+Size),Out,Size*.55,Tint.Accent);
        }
        else
        {
            const int Count=FMath::Max(2,FMath::RoundToInt32(Tall/15.));
            const double Step=Tall/Count;
            for(int K=0;K<Count;++K)
            {
                const double Z=Z0+K*Step;
                Face(Id,Spot(7.5,Y0,Z+1.5),Spot(7.5,Y1,Z+1.5),Spot(1.,Y1,Z+Step-1.),Spot(1.,Y0,Z+Step-1.),Lip,Root);
            }
        }
        for(double Y:{Y0,Y1})Batten(Id,F,V(Proud-1.,Y-3.5,Z0-4.),V(Proud+9.,Y+3.5,Z1+4.),Honey);
        for(double Z:{Z0,Z1})Batten(Id,F,V(Proud-1.,Y0+3.,Z-3.5),V(Proud+8.4,Y1-3.,Z+3.5),Honey);
    }
    // Leaves carved in relief, standing in a row between Lo and Hi. The spine is
    // a crisp cut of the chisel. Either half rounds off from there to its edge.
    void Carving(int Id,const FBay& F,double From,double To,double Lo,double Hi,double Proud)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Count=FMath::Max(1,FMath::RoundToInt32((To-From)/56.));
        const double Step=(To-From)/Count,Tall=Hi-Lo,Wide=FMath::Min(Tall*.3,Step*.3);
        const V Out=F.Way(V::ForwardVector),Along=F.Way(V::RightVector);
        for(int K=0;K<Count;++K)for(double S:{-1.,1.})
        {
            const double Middle=From+(K+.5)*Step;
            // Lean tips the light away from the spine and Skyward tips it up.
            auto Put=[&](double Side,double Rise,double Relief,double Lean,double Skyward,const Paint& Tone)
            {
                Mesh.Vertex(Kit.At(F.At(V(Proud+Relief,Middle+S*Side,Lo+Rise*Tall))),
                    Kit.Heading.RotateVector((Out+Along*(S*Lean)+Lift(Skyward)).GetSafeNormal()),Tone);
            };
            // The same corners run the other way around on the mirrored half.
            auto Cut=[&](int A,int B,int D){Mesh.Tri(A,S>0.?D:B,S>0.?B:D);};
            const int Half=Mesh.P.Num();
            Put(0.,0.,.5,.3,-.4,Jade);
            Put(.62*Wide,.15,.5,.7,-.2,Jade);
            Put(Wide,.4,.5,.8,0.,Jade);
            Put(.64*Wide,.7,.5,.7,.2,Mixed(Jade,JadePale,.25));
            Put(0.,.17,3.8,.2,-.2,JadePale);
            Put(0.,.42,5.,.2,0.,Mixed(JadePale,Mint,.55));
            Put(0.,.71,3.9,.2,.2,Mint);
            Put(0.,1.,.5,.3,.45,Mixed(Jade,JadePale,.6));
            Cut(Half,Half+1,Half+4);
            Cut(Half+1,Half+2,Half+5);
            Cut(Half+1,Half+5,Half+4);
            Cut(Half+2,Half+3,Half+6);
            Cut(Half+2,Half+6,Half+5);
            Cut(Half+3,Half+7,Half+6);
            // A lesser leaf curls out from behind the foot of the large one.
            const int Curl=Mesh.P.Num();
            Put(.335*Step,.27,3.2,0.,0.,JadePale);
            Put(4.,0.,.35,-.1,-.35,Jade);
            Put(.27*Step,.03,.35,.25,-.55,Jade);
            Put(.42*Step,.2,.35,.65,-.1,Jade);
            Put(.45*Step,.66,.35,.3,.5,Mixed(Jade,JadePale,.5));
            Put(.33*Step,.42,.35,-.5,.25,Jade);
            for(int J=0;J<5;++J)Cut(Curl,Curl+1+J,Curl+1+(J+1)%5);
        }
    }
    // The frame of an opening. It laps 1 cm into the gap, so that no trim ever
    // shares a plane with the wall.
    void Casing(int Id,const FBay& F,const FGap& Gap)
    {
        Dress(Id,F,V(-38,Gap.From-12.,Gap.Sill-8.),V(16,Gap.To+12.,Gap.Sill+1.),Umber);
        Dress(Id,F,V(-36,Gap.From-10.,Gap.Head-1.),V(8,Gap.To+10.,Gap.Head+10.),Honey);
        for(double S:{-1.,1.})
        {
            const double Y=S<0.?Gap.From:Gap.To;
            Dress(Id,F,V(-35,Y-S,Gap.Sill+1.),V(7,Y+S*9.,Gap.Head-1.),Honey);
        }
    }
    // A louvred shutter, propped out over its window on two stays.
    void Awning(int Id,const FBay& F,const FGap& Gap)
    {
        if(!Ornate)return;
        const V Top(9.,0.,Gap.Head+8.),Low(66.,0.,Gap.Head-34.);
        auto Spot=[&](double Y,double T,double Out=0.){return F.At(FMath::Lerp(Top,Low,T)+V(0.,Y,0.)+V(.6,0.,.8)*Out);};
        const V Sky=F.Way(V(.6,0.,.8));
        const double Y0=Gap.From-4.,Y1=Gap.To+4.;
        for(double Y:{Y0,Y1})
        {
            Beam(Id,Spot(Y,0.),Spot(Y,1.),4.,2.6,Honey,Sky);
            Wire(Id,F.At(V(4.,Y,Gap.Sill+40.)),Spot(Y,.94),1.6,Gilt);
        }
        for(double T:{.03,.97})Beam(Id,Spot(Y0+4.,T),Spot(Y1-4.,T),4.,2.4,Honey,Sky);
        constexpr int Slats=5;
        for(int K=0;K<Slats;++K)
        {
            const double T0=.08+.84*K/Slats,T1=T0+.84/Slats;
            Sheet(Id,Spot(Y0+3.,T1,3.),Spot(Y1-3.,T1,3.),Spot(Y1-3.,T0,-1.5),Spot(Y0+3.,T0,-1.5),Sky,
                K%2?Tint.Shutter:Tint.PetalPale,Dim(Tint.Shutter,.76));
        }
    }
    // A planted box on a wall. Z is its rim.
    void Trough(int Id,const FBay& F,double Y0,double Y1,double Z,int Key)
    {
        if(!Ornate)return;
        Dress(Id,F,V(-1,Y0,Z-24.),V(26,Y1,Z),Tint.Accent);
        Dress(Id,F,V(-1,Y0-3.,Z-4.),V(29,Y1+3.,Z+2.),Umber);
        const int Count=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/46.));
        for(int K=0;K<Count;++K)
            Posy(Id,F.At(V(20.,FMath::Lerp(Y0,Y1,(K+.5)/Count),Z+3.)),F.Way(V(.5,0.,.866)),20.,4,Key+K*3);
    }
    // Every other plank of a floor. They run along X.
    void Boards(int Id,double X0,double X1,double Y0,double Y1,double Z,int Count)
    {
        for(int K=0;K<Count;K+=2)
            Flag(Id,X0,X1,FMath::Lerp(Y0,Y1,double(K)/Count)+.6,FMath::Lerp(Y0,Y1,(K+1.)/Count)-.6,Z+.5,Board);
    }

    // ---------------------------------------------------------------------
    // The building, from the ground up.

    // One ground-floor wall, 32 cm thick behind its bay plane. A plaster core
    // stands on a carved greenstone foot and carries two bands of timber.
    void Wall(int Id,const FBay& F,double From,double To,FGap Gap=FGap())
    {
        if(Gap.Open())
        {
            Stone(Id,F,V(-32,From,-20),V(0,To,Gap.Sill),Plaster);
            Stone(Id,F,V(-32,From,Gap.Head),V(0,To,Soffit),Plaster);
            Stone(Id,F,V(-32,From,Gap.Sill),V(0,Gap.From,Gap.Head),Plaster);
            Stone(Id,F,V(-32,Gap.To,Gap.Sill),V(0,To,Gap.Head),Plaster);
            Casing(Id,F,Gap);
        }
        else Stone(Id,F,V(-32,From,-20),V(0,To,Soffit),Plaster);
        Dress(Id,F,V(-2,From,-28),V(9,To,66),JadeDeep);
        Dress(Id,F,V(-2,From,66),V(13,To,75),JadePale);
        Carving(Id,F,From+4.,To-4.,10.,60.,9.);
        Dress(Id,F,V(-2,From,268),V(8,To,286),Umber);
        Dress(Id,F,V(-2,From,286),V(5,To,Soffit-1.),Honey);
        const int Pins=FMath::Max(1,FMath::RoundToInt32((To-From)/64.));
        for(int K=0;K<Pins;++K)Stud(Id,F,FMath::Lerp(From,To,(K+.5)/Pins),277.,6.,6.,8.,Gilt,Gilt);
        // Skirting and a picture rail on the inner face.
        Dress(Id,F,V(-36,From,-20),V(-30,To,14),Umber);
        Dress(Id,F,V(-35,From,252),V(-30,To,260),Honey);
    }
    void Fields(int Id,const FBay& F,double From,double To,int Count)
    {
        const double Step=(To-From)/Count;
        for(int K=0;K<Count;++K)Louvre(Id,F,From+K*Step+8.,From+(K+1)*Step-8.,92.,250.);
    }
    // A frame round a doorway. Each jamb belongs to its own wall, so it goes
    // when that wall does.
    void Doorway(int Low,int High,int Head,const FBay& F,double From,double To,double Top)
    {
        Dress(Low,F,V(-37,From-11.,-8),V(15,From+1.,Top-1.),Honey);
        Dress(High,F,V(-37,To-1.,-8),V(15,To+11.,Top-1.),Honey);
        Dress(Low,F,V(-38,From-13.,-8),V(17,From+1.5,24),Jade);
        Dress(High,F,V(-38,To-1.5,-8),V(17,To+13.,24),Jade);
        Dress(Head,F,V(-38,From-13.,Top-1.),V(17,To+13.,Top+12.),Umber);
        Dress(Head,F,V(-2,From-4.,Top+12.),V(12,To+4.,Top+16.),Gilt);
        Carving(Head,F,From,To,Top+18.,Soffit-5.,2.);
    }
    // Greenstone and timber wrapped round an outer corner of the hall.
    void Quoin(int Id,V Corner,double Ox,double Oy)
    {
        const V Inner=Corner-V(Ox*30.,Oy*30.,0.);
        Trim(Id,Inner-Lift(28.),Corner+V(Ox*16.,Oy*16.,82.),Jade);
        Trim(Id,Inner+Lift(82.),Corner+V(Ox*11.,Oy*11.,Soffit-1.),Honey);
        Trim(Id,Inner+Lift(266.),Corner+V(Ox*14.,Oy*14.,288.),Gilt);
    }
    // A free-standing post with four knees under the floor that it carries.
    void Column(int Id,V Foot,double Half,double Lo,double Hi,const Paint& Tone)
    {
        Mass(Id,Foot+V(-Half,-Half,Lo),Foot+V(Half,Half,Hi),Tone);
        if(!Ornate)return;
        const double Floor=FMath::Max(Lo,0.);
        Trim(Id,Foot+V(-Half-5.,-Half-5.,Lo),Foot+V(Half+5.,Half+5.,Floor+34.),Jade);
        Trim(Id,Foot+V(-Half-7.,-Half-7.,Floor+34.),Foot+V(Half+7.,Half+7.,Floor+39.),JadePale);
        Trim(Id,Foot+V(-Half-3.,-Half-3.,Hi-74.),Foot+V(Half+3.,Half+3.,Hi-66.),Gilt);
        for(int K=0;K<4;++K)
        {
            const V Out=Around(K*Quarter);
            Beam(Id,Foot+Out*(Half-2.)+Lift(Hi-62.),Foot+Out*(Half+44.)+Lift(Hi-6.),5.,5.,Umber);
        }
    }

    void Ground()
    {
        const FBay F=Front(),L=Left(),R=Rear(),H=Hall();
        const FGap Window{175.,325.,112.,238.},Side{-50.,110.,112.,238.},Sunset{-490.,-330.,112.,238.},Forest{-10.,130.,112.,238.};

        // The street. The door is 230 cm wide on the axis of the approach.
        Street[0]=Make(Part::Masonry,{});
        Wall(Street[0],F,115.,372.,Window);
        Street[1]=Make(Part::Masonry,{});
        Wall(Street[1],F,372.,620.);
        Street[2]=Make(Part::Masonry,{});
        Wall(Street[2],F,-236.,-115.);
        const int Door=Make(Part::Timber,{Street[0],Street[2]});
        Stone(Door,F,V(-32,-115,262),V(0,115,Soffit),Plaster);
        Doorway(Street[2],Street[0],Door,F,-115.,115.,262.);
        // Louvred leaves stand folded back on both sides of the door.
        Louvre(Street[0],F,130.,159.,16.,246.,13.5);
        Louvre(Street[2],F,-159.,-130.,16.,246.,13.5);
        Awning(Street[0],F,Window);
        Trough(Street[0],F,172.,328.,100.,3);
        Fields(Street[1],F,384.,592.,3);
        Quoin(Street[1],V(180,620,0),1.,1.);

        // The garden side, under the upper flight.
        Flank[0]=Make(Part::Masonry,{});
        Wall(Flank[0],L,-148.,200.,Side);
        Flank[1]=Make(Part::Masonry,{});
        Wall(Flank[1],L,420.,640.);
        const int Wicket=Make(Part::Timber,{Flank[0],Flank[1]});
        Stone(Wicket,L,V(-32,200,262),V(0,420,Soffit),Plaster);
        Doorway(Flank[0],Flank[1],Wicket,L,200.,420.,262.);
        Awning(Flank[0],L,Side);
        Trough(Flank[0],L,-53.,113.,100.,8);
        Louvre(Flank[0],L,-136.,-70.,92.,250.);
        Louvre(Flank[0],L,146.,184.,16.,246.,13.5);
        Louvre(Flank[1],L,436.,474.,16.,246.,13.5);
        Fields(Flank[1],L,488.,604.,1);
        Quoin(Flank[1],V(-640,620,0),-1.,1.);

        // The jungle side, with two windows that face the sunset.
        Back[0]=Make(Part::Timber,{});
        Wall(Back[0],R,-588.,-212.,Sunset);
        Back[1]=Make(Part::Timber,{});
        Wall(Back[1],R,-212.,236.,Forest);
        Awning(Back[0],R,Sunset);
        Awning(Back[1],R,Forest);
        Trough(Back[1],R,-13.,133.,100.,12);
        Fields(Back[0],R,-314.,-216.,1);
        Fields(Back[1],R,-204.,-28.,2);
        Fields(Back[1],R,146.,226.,1);

        // A timber partition stands between the hall and the fern house.
        Party[0]=Make(Part::Timber,{});
        Partition(Party[0],H,-148.,90.);
        Party[1]=Make(Part::Timber,{});
        Partition(Party[1],H,330.,608.);
        const int Arch=Make(Part::Timber,{Party[0],Party[1]});
        Stone(Arch,H,V(-32,90,262),V(0,330,Soffit),Plaster);
        Doorway(Party[0],Party[1],Arch,H,90.,330.,262.);

        // Two piers carry the joints of the patio, and two posts its porch.
        for(int K=0;K<2;++K)
        {
            Pier[K]=Make(Part::Timber,{});
            Column(Pier[K],V(-176.,K?68.:356.,0.),17.,-20.,Soffit,Honey);
        }
        for(int K=0;K<2;++K)
        {
            const V Foot(300.,K?-152.:152.,0.);
            Porch[K]=Make(Part::Timber,{});
            Column(Porch[K],Foot,12.,-20.,Soffit,Honey);
            Climber(Porch[K],Foot,19.,40.,296.,K?-1.75:1.75,21+K);
        }
        if(!Ornate)return;
        // Vines frame the porch and climb the corners that the sun reaches.
        Vine(Street[2],Curve({F.At(V(18,-206,2)),F.At(V(19,-202,90)),F.At(V(18,-194,190)),F.At(V(19,-166,268)),
            F.At(V(20,-108,292)),F.At(V(19,-46,298))},4),V::ForwardVector,2.8,12.,3,31);
        Vine(Street[0],Curve({F.At(V(18,350,2)),F.At(V(19,354,110)),F.At(V(18,348,218)),F.At(V(19,306,288)),
            F.At(V(20,214,300)),F.At(V(19,132,292)),F.At(V(20,58,299))},4),V::ForwardVector,2.8,12.,3,32);
        Vine(Street[1],Curve({F.At(V(18,598,2)),F.At(V(20,590,110)),F.At(V(18,560,220)),F.At(V(20,480,292)),F.At(V(18,400,276))},5),
            V::ForwardVector,3.,13.,3,33);
        Vine(Flank[0],Curve({L.At(V(18,-122,2)),L.At(V(20,-112,120)),L.At(V(18,-96,244)),L.At(V(20,-20,292)),L.At(V(18,84,280)),L.At(V(20,166,296))},5),
            L.Way(V::ForwardVector),3.,13.,3,34);
        Vine(Back[0],Curve({R.At(V(18,-560,2)),R.At(V(20,-548,140)),R.At(V(18,-520,258)),R.At(V(20,-420,294)),R.At(V(18,-300,276))},5),
            R.Way(V::ForwardVector),3.,13.,3,35);
        Lantern(Wicket,L.At(V(26,310,Soffit-2.)),4.,13.);
        // Its arm leaves the wall through a collar and ends in a bud.
        const V Heel=L.At(V(-2,310,Soffit-6.)),Arm=L.At(V(30,310,Soffit-2.))-Heel;
        Spun(Wicket,Heel,Q::FindBetweenNormals(V::UpVector,Arm.GetSafeNormal()),{{4.6,1.,Dim(Gilt,.78)},{4.8,3.6,Gilt},{3.4,5.2,Gilt},
            {2.2,7.4,Gilt},{2.,30.4,Gilt},{3.3,31.8,Gilt},{3.5,33.4,Gilt},{2.4,35.2,Gilt},{0.,36.,Gilt}},10);
    }
    // Plaster panels between timber studs, over a low greenstone foot.
    void Partition(int Id,const FBay& F,double From,double To)
    {
        Stone(Id,F,V(-32,From,-20),V(0,To,Soffit),Plaster);
        if(!Ornate)return;
        for(double S:{0.,1.})
        {
            const double Face0=S>0.?-37.:-2.,Face1=S>0.?-30.:5.;
            Dress(Id,F,V(Face0,From,-20),V(Face1,To,42),Jade);
            Dress(Id,F,V(Face0,From,42),V(Face1,To,48),JadePale);
            Dress(Id,F,V(Face0,From,250),V(Face1,To,260),Honey);
        }
        const int Count=FMath::Max(2,FMath::RoundToInt32((To-From)/76.));
        for(int K=0;K<=Count;++K)
        {
            const double Y=FMath::Lerp(From+5.,To-5.,double(K)/Count);
            Dress(Id,F,V(-36,Y-5.,48),V(4,Y+5.,250),Umber);
        }
    }

    void Body(int Id,const FBay& F,V Lo,V Hi)
    {
        Kit.Block(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),F.Turn);
    }
    // One side of the vault's outline at any X, from a foot up to the crown.
    static TArray<V> Arc(double X,double S,double Foot,int Steps)
    {
        TArray<V> Path;
        if(Foot<Eaves-1.)Path.Add(V(X,Aisle+S*VaultHalf(0.),Foot));
        for(int K=0;K<=Steps;++K)
        {
            const double T=ArcEnd*K/Steps;
            Path.Add(V(X,Aisle+S*VaultHalf(T),VaultZ(T)));
        }
        return Path;
    }
    // The bodies of a glazed gable, in four or five steps under the arch. S is
    // zero for the whole width, or picks one half.
    void Gable(int Id,double X,double S,double Foot)
    {
        constexpr double Rows[][3]={{262.,379.,222.},{379.,488.,192.},{488.,581.,134.},{581.,645.,56.}};
        for(const auto& Row:Rows)
        {
            const double Lo=FMath::Max(Row[0],Foot);
            Core(Id,V(X-9.,S>0.?Aisle:Aisle-Row[2],Lo),V(X+9.,S<0.?Aisle:Aisle+Row[2],Row[1]));
        }
        if(Foot<Eaves)Core(Id,V(X-9.,S>0.?Aisle:Aisle-222.,Foot),V(X+9.,S<0.?Aisle:Aisle+222.,Eaves));
    }
    // One half of the window that gives the pavilion its face. A whole leaf
    // fills the pointed arch, veined in gilt, on a paler ground.
    void GreatLeaf(int Id,double S)
    {
        if(!Ornate)return;
        constexpr int Bands=9,Cuts=6;
        // Rows of glass in each band. The margin turns fastest at the foot.
        constexpr int Rows[Bands]={5,3,2,2,2,2,2,2,1};
        constexpr double Plane=165.;
        const Paint Heart=Look==0?Paint(0xd3f58c,.2f,.05f,.34f):Look==1?Paint(0xa9f5d6,.2f,.05f,.34f):Paint(0xfbf08c,.2f,.05f,.36f);
        const Paint Rim=Look==0?Paint(0x2b9d5a,.2f,.08f,.26f):Look==1?Paint(0x1a9a9c,.2f,.08f,.26f):Paint(0x5fb044,.2f,.08f,.26f);
        const Paint Dawn=Mixed(AquaPale,Tint.PetalPale,.35),Blush=Mixed(AquaPale,Tint.PetalPale,.85);
        auto Low=[](double T){return 118.+520.*T;};
        auto High=[&](double T){return Low(T)+190.*FMath::Sqrt(FMath::Max(0.,T*(1.-T)));};
        auto Edge=[](double Z)
        {
            const double Open=1.-FMath::Clamp((Z-100.)/230.,0.,1.);
            return FMath::Max(3.,(HalfAt(Z)-16.)*(1.-Open*Open));
        };
        // T climbs the midrib and U runs out along a vein.
        auto Spot=[&](double T,double U)
        {
            const double Z0=Low(T),Z1=High(T);
            return V(Plane,Aisle+S*U*Edge(Z1),FMath::Lerp(Z0,Z1,FMath::Pow(U,1.35)));
        };
        // The glass swells a little between two veins, so light turns over every
        // pane. Swell runs from the lower vein to the upper as -1 to 1. It has
        // the same tone at both, and the whole leaf fades from rib to margin in
        // one wash, so nothing jumps where two panes meet under the gilt.
        auto Blown=[&](double T,double U,double Swell)
        {
            const double Inside=FMath::Clamp(U,.03,.97);
            const V Outward=(Spot(T,Inside+.03)-Spot(T,Inside-.03)).GetSafeNormal(),Above=(V::ForwardVector^Outward)*S;
            return FKnot{Spot(T,U),V::ForwardVector+Outward*(.52*U-.2)+Above*(.36*Swell),
                Dim(Mixed(Heart,Rim,.04+.92*U),1.05-.17*Swell*Swell)};
        };
        auto& Mesh=Kit.Art(Id);
        TArray<V> Margin;
        for(int K=0;K<Bands;++K)
        {
            // Even steps of this angle are close to even steps along the margin.
            const double Lower=FMath::Asin(FMath::Sqrt(double(K)/Bands)),Upper=FMath::Asin(FMath::Sqrt(double(K+1)/Bands));
            auto Share=[&](int Row){return FMath::Square(sin(FMath::Lerp(Lower,Upper,double(Row)/Rows[K])));};
            Weave(Mesh,Rows[K],Cuts,S>0.,[&](int Row,int Col){return Blown(Share(Row),double(Col)/Cuts,2.*Row/Rows[K]-1.);});
            for(int J=0;J<Rows[K];++J)Margin.Add(Spot(Share(J),1.));
            if(!K)continue;
            TArray<V> Rib;
            for(int J=0;J<=Cuts;++J)Rib.Add(Spot(Share(0),double(J)/Cuts));
            Stem(Id,Rib,3.2,1.7,Gilt,5);
        }
        Margin.Add(Spot(1.,1.));
        // The ground runs from the margin of the leaf out to the arch, and lies
        // in the shade of the timber there.
        Weave(Mesh,Margin.Num()-1,1,S>0.,[&](int Row,int Col)
        {
            const V& Hem=Margin[Row];
            const Paint Wash=Mixed(Dawn,Blush,(Hem.Z-118.)/600.);
            return FKnot{Col?V(Plane,Aisle+S*(HalfAt(Hem.Z)-3.),Hem.Z):Hem,V::ForwardVector,Dim(Wash,Col?.86:1.02)};
        });
        // The gilt margin springs from the foot of the midrib.
        TArray<V> Hoop{V(Plane,Aisle+S*2.4,118.)};
        Hoop.Append(Margin);
        Stem(Id,Hoop,3.4,2.6,Gilt,6);
        // Each half carries its own side of the midrib.
        Stem(Id,{V(Plane,Aisle+S*2.5,106.),V(Plane,Aisle+S*2.2,380.),V(Plane,Aisle+S*1.2,646.)},5.5,2.4,Gilt,8);
    }
    // A fan of glass over the garden door of the fern house.
    void PalmFan(int Id)
    {
        if(!Ornate)return;
        constexpr int Blades=9;
        // The lower edge is let into the beam that it stands on.
        constexpr double Plane=-625.,Seat=283.;
        const V Root(Plane,Aisle,Seat);
        auto Rim=[&](double T)
        {
            // From one springing over the crown to the other.
            const double S=T<.5?-1.:1.,Turn=ArcEnd*(1.-FMath::Abs(2.*T-1.));
            return V(Plane,Aisle+S*FMath::Max(0.,VaultHalf(Turn)-4.),FMath::Max(Seat,VaultZ(Turn)-3.));
        };
        for(int K=0;K<Blades;++K)
        {
            const Paint& Deep=K%3==1?Tint.PetalPale:AquaDeep;
            const V Across=(Rim((K+1.)/Blades)-Rim(double(K)/Blades)).GetSafeNormal();
            // Every blade is fluted. It rounds off toward the wires beside it.
            Weave(Kit.Art(Id),3,4,false,[&](int Row,int Col)
            {
                // Even the longest blade starts under the hub.
                constexpr double Reach[]={.12,.35,.58,1.};
                const double U=Reach[Row],Side=.5*Col-1.;
                const Paint Wash=U<.58?Mixed(Deep,Aqua,(U-.16)/.42):Mixed(Aqua,AquaPale,(U-.58)/.42);
                return FKnot{FMath::Lerp(Root,Rim((K+.25*Col)/Blades),U),Across*(.34*Side)-V::ForwardVector,Dim(Wash,1.05-.15*Side*Side)};
            });
            if(K)Wire(Id,Root,Rim(double(K)/Blades),2.6,Honey);
        }
        const Q Pose=Q::FindBetweenNormals(V::UpVector,-V::ForwardVector);
        Spun(Id,Root,Pose,{{47.,0.,Dim(Gilt,.8)},{46.,5.,Gilt},{42.,9.2,Gilt},{35.,10.,Gilt},{30.,8.,Dim(Gilt,.76)}},24);
        Spun(Id,Root,Pose,{{31.,7.6,Tint.PetalDeep},{20.,9.8,Tint.Petal},{0.,11.,Tint.PetalPale}},24);
    }

    void Fernery()
    {
        const FBay F=Front(),G=Glade(),R=Rear();
        // The outer wall. Glass stands on greenstone and carries the vault.
        for(int K=0;K<2;++K)
        {
            const double From=K?-640.:-230.,To=K?-230.:180.;
            Dado[K]=Make(Part::Masonry,{});
            Stone(Dado[K],G,V(-32,From,-20),V(0,To,104),Jade);
            Dress(Dado[K],G,V(-2,From,-28),V(8,To,16),JadeDeep);
            Dress(Dado[K],G,V(-36,From,100),V(8,To,110),JadePale);
            Carving(Dado[K],G,From+6.,To-6.,24.,92.,.5);
            Glazing[K]=Make(Part::Glass,{Dado[K]});
            Body(Glazing[K],G,V(-22,From,104),V(-10,To,Eaves));
            const int Panes=5;
            for(int J=0;J<Panes;++J)
            {
                const double Y0=FMath::Lerp(From,To,double(J)/Panes),Y1=FMath::Lerp(From,To,(J+1.)/Panes);
                const Paint& Base=(J+K+Look)%4==1?Tint.PetalPale:AquaDeep;
                // One pane from sill to eaves, a little fuller in its middle.
                Weave(Kit.Art(Glazing[K]),2,1,true,[&](int Row,int Col)
                {
                    const double Rise=Row==0?104.:Row==1?196.:Eaves;
                    return FKnot{G.At(V(-12.,Col?Y1:Y0,Rise)),G.Way(V(1.,.18*Col-.09,.1*Row-.1)),Row==0?Base:Row==1?Aqua:AquaPale};
                });
                Dress(Glazing[K],G,V(-24,Y0-3.5,108),V(-4,Y0+3.5,Eaves),Honey);
            }
            Dress(Glazing[K],G,V(-24,To-4.,108),V(-4,To,Eaves),Honey);
            Dress(Glazing[K],G,V(-19,From,192),V(-7,To,198),Honey);
            Dress(Glazing[K],G,V(-34,From,Eaves-8.),V(7,To,Eaves+6.),Umber);
            Dress(Glazing[K],G,V(7,From,Eaves-5.),V(10,To,Eaves+1.),Gilt);
        }
        // Greenstone corners, and a pilaster where the two fronts meet.
        for(int K=0;K<2;++K)
        {
            const double X=K?-640.:180.,Ox=K?-1.:1.;
            Trim(Dado[K],V(X-Ox*32.,-660,-28),V(X+Ox*14.,-706,120),JadeDeep);
            Trim(Dado[K],V(X-Ox*32.,-660,120),V(X+Ox*17.,-709,128),JadePale);
            Trim(Glazing[K],V(X-Ox*32.,-662,128),V(X+Ox*9.,-701,Eaves+4.),Honey);
        }
        Dress(Street[2],F,V(-2,-250,-28),V(17,-226,82),Jade);
        Dress(Street[2],F,V(-2,-248,82),V(13,-228,Soffit-1.),Honey);

        Sill=Make(Part::Masonry,{});
        Stone(Sill,F,V(-32,-660,-20),V(0,-236,112),Jade);
        Dress(Sill,F,V(-2,-660,-28),V(10,-250,16),JadeDeep);
        Dress(Sill,F,V(-36,-660,106),V(12,-250,118),JadePale);
        Carving(Sill,F,-650.,-256.,24.,98.,.5);
        for(double S:{-1.,1.})
        {
            const int Leaflet=Make(Part::Glass,{Sill});
            Gable(Leaflet,165.,S,112.);
            GreatLeaf(Leaflet,S);
            // The arch is timber and stays up when the glass is gone. It bends as
            // finely as the verge of the vault in front of it.
            Bow(Sill,Arc(164.,S,112.,Facets*4),V(S,0.,0.),6.,14.,20.,Honey,EUpper::Planked);
            // A gilt moulding lies along the inside of the timber.
            Bow(Sill,Arc(166.,S,112.,Facets*4),V(S,0.,0.),11.,-5.,16.,Gilt,EUpper::Hidden);
        }

        // Rear gable, with a second way in from the jungle.
        for(int K=0;K<2;++K)
        {
            const double From=K?553.:236.,To=K?660.:343.;
            Jamb[K]=Make(Part::Timber,{});
            Stone(Jamb[K],R,V(-32,From,-20),V(0,To,Eaves),Plaster);
            Dress(Jamb[K],R,V(-2,From,-28),V(9,To,66),JadeDeep);
            Dress(Jamb[K],R,V(-2,From,66),V(13,To,75),JadePale);
            Dress(Jamb[K],R,V(-36,From,-20),V(-30,To,20),Jade);
            Carving(Jamb[K],R,From+6.,To-6.,10.,60.,9.);
            Louvre(Jamb[K],R,From+20.,To-20.,92.,240.);
            const double Side=K?553.:343.,S=K?1.:-1.;
            Dress(Jamb[K],R,V(-37,Side-S,-8),V(16,Side+S*11.,256),Honey);
        }
        // One beam lies across both jambs from wall to wall. The glass stands on
        // it alone, and it is 2 cm proud of the plaster on either face.
        Lintel=Make(Part::Timber,{Jamb[0],Jamb[1]});
        Stone(Lintel,R,V(-34,236,Eaves),V(2,690,284),Umber);
        Dress(Lintel,R,V(-37,326,256),V(14,570,266),Honey);
        Dress(Lintel,R,V(0,238,272),V(5,688,277),Gilt);
        const int Palm=Make(Part::Glass,{Lintel});
        Gable(Palm,-624.,0.,284.);
        PalmFan(Palm);
        for(double S:{-1.,1.})Bow(Lintel,Arc(-624.,S,Eaves,Facets*4),V(S,0.,0.),6.,14.,20.,Honey,EUpper::Planked);

        // Four quarters of the vault. The outer two stand on the glazing and
        // the inner two on the partition of the hall.
        for(int K=0;K<4;++K)
        {
            const bool Behind=K%2>0,Inner=K>1;
            Vault[K]=Make(Part::Glass,{Inner?Party[Behind?1:0]:Glazing[Behind?1:0]});
            Shell(Vault[K],Behind?-665.:-230.,Behind?-230.:205.,Inner?1.:-1.,K);
        }
        const int Ridge=Make(Part::Timber,{Vault[0],Vault[1],Vault[2],Vault[3]});
        Mass(Ridge,V(-668,Aisle-7.,644),V(212,Aisle+7.,664),Umber);
        Crest(Ridge);
        Lantern(Ridge,V(-90,Aisle,644),176.,17.);
        Lantern(Ridge,V(-440,Aisle,644),190.,17.);
        if(!Ornate)return;
        // A vine from each corner runs up the front arch, one farther than the
        // other.
        for(double S:{-1.,1.})
        {
            TArray<V> Path=Curve({V(200,Aisle+S*233.,2),V(203,Aisle+S*237.,86),V(201,Aisle+S*233.,172),V(205,Aisle+S*231.,240)},4);
            const int Reach=S>0.?17:12;
            for(int K=0;K<=Reach;++K)
            {
                const double T=ArcEnd*K/20.;
                Path.Add(V(208.+3.*sin(K*1.9),Aisle+S*(VaultHalf(T)+3.*cos(K*2.3)),VaultZ(T)+4.));
            }
            Vine(Vault[S>0.?2:0],Path,V(.8,S*.5,.33).GetSafeNormal(),3.,13.,2,S>0.?41:42);
        }
    }
    // Glass between timber ribs. S is the side of the aisle that it covers. The
    // glass follows the true arc, less than 4 cm outside the flat plates.
    void Shell(int Id,double X0,double X1,double S,int Key)
    {
        constexpr int Bays=5;
        V Course[Facets+1];
        for(int J=0;J<=Facets;++J)
        {
            const double T=ArcEnd*J/Facets;
            Course[J]=V(0.,Aisle+S*VaultHalf(T),VaultZ(T));
        }
        const V A(S>0.?X1:X0,0.,0.),B(S>0.?X0:X1,0.,0.);
        for(int J=0;J<Facets;++J)Plate(Id,A+Course[J],B+Course[J],B+Course[J+1],A+Course[J+1],8.);
        if(!Ornate)return;
        for(int J=0;J<Facets;++J)
        {
            for(int K=0;K<Bays;++K)
            {
                const bool Rosy=(K*3+J*5+Key*2+Look)%7==0;
                // One wash runs from the eaves to the ridge. Every pane is a
                // little fuller in its middle and darker along its bars.
                Weave(Kit.Art(Id),Bends,1,S<0.,[&](int Row,int Col)
                {
                    const double U=double(Row)/Bends,T=(J+U)/Facets,Turn=ArcEnd*T;
                    const Paint Wash=T<.5?Mixed(AquaDeep,Aqua,2.*T):Mixed(Aqua,AquaPale,1.7*T-.85);
                    return FKnot{V(FMath::Lerp(X0,X1,double(K+Col)/Bays),Aisle+S*VaultHalf(Turn),VaultZ(Turn)),
                        V(.18*Col-.09,S*cos(Turn),sin(Turn)),
                        Dim(Rosy?Mixed(Wash,Tint.PetalPale,.66+.3*T):Wash,.93+.4*U*(1.-U))};
                });
            }
            if(!J)continue;
            // Square to the arc and away from the aisle.
            const double Pitch=ArcEnd*J/Facets;
            Beam(Id,V(X0+2.,0.,0.)+Course[J],V(X1-2.,0.,0.)+Course[J],3.4,4.4,Honey,V(0.,S*cos(Pitch),sin(Pitch)));
        }
        for(int K=0;K<=Bays;++K)
        {
            // The verge shows against the sky and has to be the smoother one.
            const bool Verge=(K==Bays && X1>0.) || (!K && X0<-600.);
            const double X=FMath::Lerp(X0+5.,X1-5.,double(K)/Bays);
            Bow(Id,Arc(X,S,Eaves,Verge?Facets*4:Facets*Bends),V(S,0.,0.),Verge?10.:7.,Verge?10.:4.5,Verge?8.:4.,Verge?Tint.Accent:Umber);
        }
    }
    // The ridge changes with the edition: hearts, seed heads or croziers.
    void Crest(int Id)
    {
        if(!Ornate)return;
        const V Way=V::ForwardVector,Side=V::RightVector;
        Beam(Id,V(-668,Aisle,667),V(212,Aisle,667),9.5,3.,Gilt);
        constexpr int Count=10;
        for(int K=0;K<Count;++K)
        {
            const V Foot(FMath::Lerp(-630.,164.,K/(Count-1.)),Aisle,668.);
            if(Look==0)
            {
                Leaf(Id,Foot,Foot+Lift(52.),Side,17.,K%2?Verdant:Tint.Accent,0.);
                for(double S:{-1.,1.})Leaf(Id,Foot,Foot+Way*(S*30.)+Lift(24.),Side,8.,Bottle);
            }
            else if(Look==1)
            {
                // A swollen seed head that closes to a gilt beak.
                const Paint& Husk=K%2?Tint.Accent:Tint.Canopy;
                Wire(Id,Foot,Foot+Lift(34.),2.4,Honey);
                Spun(Id,Foot,Q::Identity,{{2.6,26.,Dim(Husk,.7)},{8.2,32.,Dim(Husk,.9)},{11.,42.,Husk},{8.4,51.,Dim(Husk,1.1)},{4.2,55.5,Husk},
                    {4.2,55.5,Gilt},{2.7,62.,Gilt},{0.,74.,Gilt}},12);
            }
            else Crozier(Id,Foot,Way*(K%2?1.:-1.),46.,3.4,K%2?Verdant:Tint.Accent);
        }
        // A taller finial leans out over the great leaf.
        const V Beak(212.,Aisle,650.);
        Leaf(Id,Beak,Beak+V(26,0,92),Side,24.,Tint.Petal,0.);
        for(double S:{-1.,1.})Leaf(Id,Beak,Beak+V(30,S*34.,46),V(.5,S*-.2,.8).GetSafeNormal(),14.,S>0.?Verdant:Sprout,.3);
        Boss(Id,Beak+V(-1,0,0),Way,20.,6.,Gilt,20);
    }
    // A young fern, still rolled up. Way is the side that it curls toward.
    void Crozier(int Id,V Foot,V Way,double Tall,double Girth,const Paint& Tone)
    {
        if(!Ornate)return;
        const double R=Tall*.3;
        const V Eye=Foot+Lift(Tall)+Way*(R*.8);
        // The stalk runs on into the coil without a kink.
        TArray<V> Path=Curve({Foot,Foot-Way*(Tall*.08)+Lift(Tall*.45),Eye-Way*R},3);
        // It bends in short steps where the coil is wide, and in longer ones as it
        // tightens. The gilt bead hides its tip.
        const int Coil=Tall>80.?26:16;
        for(int K=1;K<=Coil;++K)
        {
            const double T=(1.-FMath::Pow(1.-.8968*K/Coil,2./3.))/.78,Angle=Pi*(1.-T*2.55),Reach=R*(1.-.78*T);
            Path.Add(Eye+Way*(Reach*cos(Angle))+Lift(Reach*sin(Angle)));
        }
        // The stout ones crown the mast, and six sides would show on them.
        Stem(Id,Path,Girth,Girth*.45,Dim(Tone,.8),Dim(Tone,1.12),Girth>6.?10:Girth>4.?8:6,ETail::Point);
        Ball(Id,Path.Last(),V(Girth*1.5),Gilt,Girth>4.?12:8);
    }

    // Outer edges of the patio and of the deck above it.
    static FBay Brow(){return FBay(V(320.,0.,0.),0.);}
    static FBay Prow(){return FBay(V(-160.,0.,0.),0.);}
    static FBay Port(){return FBay(V(0.,648.,0.),Quarter);}
    static FBay Stern(){return FBay(V(-680.,0.,0.),Pi);}
    static FBay Vale(){return FBay(V(0.,-236.,0.),-Quarter);}

    // The edge of a floor: a beam, a gilt line and a valance of small leaves.
    void Fascia(int Id,const FBay& F,double From,double To,double Top)
    {
        if(!Ornate)return;
        Dress(Id,F,V(-2,From,Top-28.),V(5,To,Top+1.5),Umber);
        Dress(Id,F,V(4,From,Top-14.),V(7.5,To,Top-8.),Gilt);
        const int Count=FMath::Max(1,FMath::RoundToInt32((To-From)/26.));
        const V Out=F.Way(V::ForwardVector);
        for(int K=0;K<Count;++K)
        {
            const double Y=FMath::Lerp(From,To,(K+.5)/Count),Drop=K%2?21.:28.;
            Leaf(Id,F.At(V(3.,Y,Top-26.)),F.At(V(3.,Y,Top-26.-Drop)),Out,11.,K%2?Tint.Accent:Jade);
        }
    }
    // A breastwork 95 cm high. A crouched fighter is hidden behind it and a
    // standing one shoots over it. It lies inside its bay plane.
    void Parapet(int Id,const FBay& F,double From,double To,double Base)
    {
        Stone(Id,F,V(-24,From,Base),V(0,To,Base+95.),Plaster);
        if(!Ornate)return;
        Dress(Id,F,V(-26,From,Base),V(3,To,Base+15.),Jade);
        Dress(Id,F,V(-29,From-1.,Base+89.),V(5,To+1.,Base+98.),Umber);
        Dress(Id,F,V(-26,From,Base+84.),V(3,To,Base+88.),Gilt);
        const int Count=FMath::Max(1,FMath::RoundToInt32((To-From)/96.));
        const double Step=(To-From)/Count;
        for(int K=0;K<Count;++K)
        {
            const double Y0=From+K*Step+9.,Y1=Y0+Step-18.;
            Louvre(Id,F,Y0,Y1,Base+23.,Base+77.,.5);
            // The inner face has one painted panel in each bay.
            Face(Id,F.At(V(-24.8,Y1,Base+22.)),F.At(V(-24.8,Y0,Base+22.)),F.At(V(-24.8,Y0,Base+78.)),F.At(V(-24.8,Y1,Base+78.)),
                Tint.ShutterDark,Tint.Shutter);
        }
    }
    // A flower as broad as a shield, set on a wall. The petals and what grows
    // around them belong to the edition.
    void Emblem(int Id,const FBay& F,double Y,double Z,double Size)
    {
        if(!Ornate)return;
        const V Out=F.Way(V::ForwardVector),Heart=F.At(V(3.,Y,Z));
        auto Spoke=[&](double Angle,double Reach,double Rise=0.){return F.At(V(3.+Rise,Y+Reach*cos(Angle),Z+Reach*sin(Angle)));};
        Boss(Id,Heart,Out,Size,5.,JadeDeep,32);
        Ring(Id,Heart+Out*4.,Out,Size,4.,Gilt,36);
        const int Leaves=Look==1?12:8;
        for(int K=0;K<Leaves;++K)
        {
            const double Angle=K*2.*Pi/Leaves+.2;
            Leaf(Id,Spoke(Angle,Size*.3,6.),Spoke(Angle,Size*(Look==2?1.3:1.16),7.),Out,Size*.17,K%2?Verdant:Sprout);
        }
        if(Look==2)
        {
            for(double S:{-1.,1.})
                Crozier(Id,F.At(V(9.,Y+S*Size*.16,Z-Size*.62)),F.Way(V(0.,-S,0.)),Size*.98,3.6,Tint.Petal);
            return;
        }
        // In a double flower the inner petals clear the edges of the outer ones.
        if(Look==1)Blossom(Id,Heart+Out*7.,Out,Size*.86,Tint.PetalPale,.63);
        Blossom(Id,Heart+Out*(Look==1?14.:10.),Out,Size*(Look==1?.6:.84),Tint.Petal,Quarter);
    }
    // Painted risers under the treads that the kit lays.
    void Risers(int Id,V Start,double Run,double Rise,double Half)
    {
        if(!Ornate)return;
        constexpr int Count=20;
        const double Go=Run/Count,Up=Rise/Count;
        for(int K=0;K<Count;++K)
        {
            const double X=Start.X-K*Go+1.,Z=Start.Z+K*Up;
            auto Spot=[&](double Y,double High){return V(X,Start.Y+Y,Z+High);};
            Face(Id,Spot(-Half,2.5),Spot(Half,2.5),Spot(Half,Up-3.),Spot(-Half,Up-3.),K%2?Tint.Accent:Jade,K%2?Tint.Accent:JadePale);
            for(double Y:{-.66,0.,.66})
            {
                const V Tile(.6,Y*Half,0.);
                Face(Id,Spot(-9.,Up*.5)+Tile,Spot(0.,3.4)+Tile,Spot(9.,Up*.5)+Tile,Spot(0.,Up-3.8)+Tile,Cream,Tint.PetalPale);
            }
        }
    }

    void Terrace()
    {
        // Four slabs meet over the piers. Losing one leaves the rest up.
        Patio[0]=Make(Part::Floor,{Street[0],Street[1],Flank[0],Pier[0]});
        Patio[1]=Make(Part::Floor,{Street[0],Street[2],Party[0],Pier[1],Porch[0],Porch[1]});
        Patio[2]=Make(Part::Floor,{Flank[1],Back[0],Pier[0]});
        Patio[3]=Make(Part::Floor,{Back[1],Party[1],Pier[1]});
        for(int K=0;K<4;++K)
        {
            const double X0=K<2?-176.:-680.,X1=K<2?320.:-176.,Y0=K%2?-236.:212.,Y1=K%2?212.:648.;
            const int Id=Patio[K];
            Mass(Id,V(X0,Y0,Soffit),V(X1,Y1,PatioZ),Plank);
            if(!Ornate)continue;
            Boards(Id,X0,X1,Y0,Y1,PatioZ,16);
            // Joists show in the ceiling of the hall.
            const double Low=K%2?-204.:212.,High=K%2?212.:588.;
            for(int J=0;J<4;++J)
            {
                const double X=FMath::Lerp(FMath::Max(X0,-608.),FMath::Min(X1,148.),(J+.5)/4.);
                Trim(Id,V(X-5.,Low,Soffit-16.),V(X+5.,High,Soffit+1.),Umber);
            }
            // A border of greenstone tiles around the whole patio.
            const double Rim=K<2?Y0+(K%2?24.:0.):Y0;
            if(K<2)Flag(Id,262.,296.,Rim,K%2?Y1:400.,PatioZ+1.,JadePale);
            if(K==1)Flag(Id,-150.,262.,-212.,-180.,PatioZ+1.,JadePale);
            if(K==1)Flag(Id,-150.,-120.,-180.,212.,PatioZ+1.,JadePale);
            if(K==0)Flag(Id,-150.,-120.,212.,372.,PatioZ+1.,JadePale);
        }
        Fascia(Patio[0],Brow(),212.,372.,PatioZ);
        Fascia(Patio[1],Brow(),-236.,212.,PatioZ);
        Fascia(Patio[0],Port(),-320.,176.,PatioZ);
        Fascia(Patio[2],Port(),176.,680.,PatioZ);
        Fascia(Patio[2],Stern(),-648.,-212.,PatioZ);
        Fascia(Patio[3],Stern(),-212.,236.,PatioZ);
        // Two beams carry the porch from the wall to its posts.
        for(double S:{-1.,1.})Trim(Patio[1],V(178,S*152.-7.,Soffit-20.),V(318,S*152.+7.,Soffit+1.),Umber);
        for(double S:{-1.,1.})Lantern(Patio[1],V(246,S*84.,Soffit),5.,15.);
        Lantern(Patio[1],V(-40,24,Soffit),4.,17.);
        Lantern(Patio[2],V(-440,356,Soffit),4.,17.);
        // An inlaid flower in the open half of the patio reads from the air.
        if(Ornate)
        {
            const V Rose(60,-16,PatioZ+1.5);
            const int Id=Patio[1];
            Turned(Id,Rose,Q::Identity,0.,0.,158.,138.,Jade,Jade,44);
            Turned(Id,Rose,Q::Identity,0.,0.,138.,0.,Cream,Cream,44);
            const int Petals=Look==1?8:Look==2?6:5;
            auto& Mesh=Kit.Art(Id);
            for(int K=0;K<Petals;++K)
            {
                // Laid flat, but cut round and washed from the heart outward. T runs
                // out along a petal, and Side across it from edge to edge.
                const double Axis=K*2.*Pi/Petals,Broad=96.*sin(1.7/Petals);
                auto Place=[&](double T,int Side)
                {
                    const double Half=Broad*FMath::Pow(FMath::Max(0.,sin(Pi*FMath::Pow(.04+.96*T,1.7))),.7);
                    return FKnot{Rose+Lift(.8)+Around(Axis,132.*T)+Around(Axis+Quarter,Half*Side),V::UpVector,
                        Dim(Mixed(Tint.PetalDeep,Tint.Petal,1.3*T),Side?1.:1.08)};
                };
                static constexpr double Rows[]={0.,.25,.467,.65,.8,.9},Round[]={.955,.985,1.,.985,.955};
                Weave(Mesh,5,2,false,[&](int Row,int Col){return Place(Rows[Row],Col-1);});
                // A fan from the middle of the last row fills the round of the tip.
                const int Rim=Mesh.P.Num()-3;
                for(int J=0;J<5;++J)
                {
                    const FKnot Each=Place(Round[J],J<2?-1:J>2?1:0);
                    Mesh.Vertex(Kit.At(Each.Spot),Kit.Heading.RotateVector(Each.Out),Each.Tone);
                    Mesh.Tri(Rim+1,Rim+3+J,J?Rim+2+J:Rim);
                }
                Mesh.Tri(Rim+1,Rim+2,Rim+7);
            }
        }

        // The first flight, from the street to the patio.
        const V Kerb(880,510,0),Turnout(110,510,PatioZ);
        const int Lower=Kit.Stairs(Kerb,Pi,560.,340.,220.,Board,Umber);
        Risers(Lower,Kerb,560.,340.,92.);
        for(int K=0;K<2;++K)Cheek(K);
        // The second goes on from the landing to the deck.
        Flight=Kit.Stairs(Turnout,Pi,560.,340.,220.,Board,Umber);
        Kit.RestOn(Flight,Patio[0]);
        Kit.RestOn(Flight,Patio[2]);
        Risers(Flight,Turnout,560.,340.,92.);
        for(double Y:{386.,634.})Banister(Make(Part::Timber,{Flight}),Y);
        Trellis();

        // Parapets. The way in from the first flight stays open.
        const int BrowNear=Make(Part::Timber,{Patio[0],Patio[1]});
        Parapet(BrowNear,Brow(),68.,400.,PatioZ);
        const int BrowFar=Make(Part::Timber,{Patio[1]});
        Parapet(BrowFar,Brow(),-236.,68.,PatioZ);
        const int Side=Make(Part::Timber,{Patio[1]});
        Parapet(Side,Vale(),-176.,296.,PatioZ);
        const int Landing=Make(Part::Timber,{Patio[0]});
        Parapet(Landing,Port(),-320.,-110.,PatioZ);
        if(!Ornate)return;
        const FBay F=Brow();
        Emblem(BrowFar,F,0.,PatioZ+48.,46.);
        Trough(BrowFar,F,-222.,-66.,PatioZ+72.,51);
        Trough(BrowNear,F,84.,350.,PatioZ+72.,57);
        // Vines spill from both boxes, over the porch and past the valance.
        constexpr double Falls[][3]={{-206.,150.,-9.},{-148.,104.,8.},{-88.,82.,-7.},{104.,88.,9.},{196.,124.,-8.},{262.,96.,8.},{332.,176.,-9.}};
        for(int K=0;K<7;++K)
        {
            const double Y=Falls[K][0],Drop=Falls[K][1],Sway=Falls[K][2];
            Vine(Y<68.?BrowFar:BrowNear,Curve({F.At(V(20.,Y,PatioZ+74.)),F.At(V(33.,Y+Sway,PatioZ+56.)),F.At(V(31.,Y-Sway*.4,PatioZ+74.-Drop*.55)),
                F.At(V(25.,Y+Sway*.8,PatioZ+74.-Drop))},3),V(.94,0.,.34),2.2,11.,2,60+K);
        }
        Vine(Landing,Curve({Port().At(V(8,-300,PatioZ-20.)),Port().At(V(12,-268,PatioZ+40.)),Port().At(V(9,-220,PatioZ+96.)),
            Port().At(V(12,-160,PatioZ+82.)),Port().At(V(9,-116,PatioZ+101.))},4),Port().Way(V::ForwardVector),2.6,11.,3,71);
    }
    // A stepped wall beside the first flight, planted on every level.
    void Cheek(int K)
    {
        constexpr double Tops[]={435.,347.,276.,206.,135.};
        const double Y0=K?620.:372.,Y1=Y0+28.,Middle=Y0+14.;
        const int Id=Make(Part::Masonry,{});
        // Both outer faces look away from the stair.
        const FBay F=K?FBay(V(0.,648.,0.),Quarter):FBay(V(0.,372.,0.),-Quarter);
        for(int J=0;J<5;++J)
        {
            const double X0=320.+116.*J,X1=X0+116.,Top=Tops[J];
            Mass(Id,V(X0,Y0,-20.),V(X1,Y1,Top),Jade);
            if(!Ornate)continue;
            Trim(Id,V(X0-(J?0.:0.5),Y0-4.,Top-9.),V(X1+4.,Y1+4.,Top+1.5),JadePale);
            Trim(Id,V(X0,Y0-3.,-28.),V(X1+(J==4?4.:0.),Y1+3.,14.),JadeDeep);
            const double A=K?-X1+8.:X0+8.,B=K?-X0-8.:X1-8.;
            Carving(Id,F,A,B,Top-88.,Top-18.,.5);
            const V Seat(X0+64.,Middle,Top+1.);
            if(J==4)continue;
            // They stand at the elbow of whoever climbs, so all of them are fine ones.
            Pot(Id,Seat,15.,22.,J%2?Tint.Accent:Clay,true);
            if((J+K)%2)Fern(Id,Seat+Lift(20.),44.,40.,8,90+J+K*7,Bottle,Sprout);
            else Posy(Id,Seat+Lift(24.),V::UpVector,21.,6,90+J+K*7);
        }
        if(!Ornate)return;
        // A lamp on a bent stalk at the foot of the flight.
        const V Foot(846.,Middle,136.);
        Spun(Id,Foot,Q::Identity,{{12.5,0.,Dim(Gilt,.8)},{12.5,3.,Gilt},{9.4,6.4,Gilt},{5.6,11.5,Gilt},{4.2,16.,Gilt}},14);
        Stem(Id,Curve({Foot,Foot+Lift(66.),Foot+V(6,0,106),Foot+V(26,0,122),Foot+V(40,0,112)},5),3.6,2.4,Umber,8,ETail::Point);
        // A gilt bead closes its tip, and the lantern hangs from that.
        Ball(Id,Foot+V(40,0,112),V(3.4),Gilt,8);
        Lantern(Id,Foot+V(40,0,112),2.,14.);
        Vine(Id,Curve({V(772.,K?654.:366.,2.),V(740.,K?656.:364.,90.),V(690.,K?655.:365.,170.),V(620.,K?656.:364.,232.),
            V(540.,K?655.:365.,262.),V(470.,K?656.:364.,330.)},4),V(0.,K?1.:-1.,0.),2.8,12.,3,81+K);
    }
    // A solid rail up one side of the second flight, between two newels. It
    // tops out 99 cm above the slope that fighters walk on.
    void Banister(int Id,double Y)
    {
        const V Low(95.,Y,PatioZ+9.1),High(-450.,Y,DeckZ);
        const Q Pose=Toward(High-Low);
        const V Up=Pose.GetAxisZ(),Middle=(Low+High)*.5;
        const double Half=V::Distance(Low,High)*.5;
        Kit.Solid(Id,Middle+Up*39.,V(Half,14.,43.),Plaster,Pose);
        Mass(Id,V(106.,Y-12.,PatioZ),V(130.,Y+12.,PatioZ+112.),Honey);
        Mass(Id,V(-462.,Y-12.,DeckZ-24.),V(-438.,Y+12.,DeckZ+112.),Honey);
        if(!Ornate)return;
        Beam(Id,Low+Up*80.,High+Up*80.,18.,4.6,Umber);
        Beam(Id,Low+Up*72.,High+Up*72.,15.5,1.8,Gilt);
        Beam(Id,Low+Up*4.,High+Up*4.,16.,7.5,Jade);
        constexpr int Bays=6;
        for(int K=0;K<Bays;++K)
        {
            // Slats lean with the flight on both faces.
            const V A=FMath::Lerp(Low,High,(K+.1)/Bays),B=FMath::Lerp(Low,High,(K+.9)/Bays);
            for(double S:{-1.,1.})
            {
                const V Out(0.,S,0.),Face0=Out*14.6;
                for(int J=0;J<3;++J)
                {
                    const double H=17.+J*18.;
                    Sheet(Id,A+Up*H+Out*18.,B+Up*H+Out*18.,B+Up*(H+16.)+Face0,A+Up*(H+16.)+Face0,Out,Tint.Shutter,Dim(Tint.Shutter,.72));
                }
            }
        }
        for(const V& Cap:{V(118.,Y,PatioZ+112.),V(-450.,Y,DeckZ+112.)})
        {
            Trim(Id,Cap+V(-15,-15,-1),Cap+V(15,15,5),Umber);
            // A turned bud on a short neck, about to open. Four sepals part round it.
            const Paint& Bud=Tint.Accent;
            Spun(Id,Cap,Q::Identity,{{9.4,4.6,Dim(Bud,.68)},{6.8,7.2,Dim(Bud,.84)},{9.8,11.4,Bud},{11.2,16.6,Bud},{9.6,22.,Dim(Bud,1.05)},
                {5.2,26.4,Dim(Bud,1.1)},{0.,28.4,Dim(Bud,1.14)}},14);
            for(int K=0;K<4;++K)
            {
                const double Angle=K*Quarter+.78;
                Leaf(Id,Cap+Around(Angle,6.2,7.),Cap+Around(Angle,17.,17.5),V::UpVector,7.,Verdant);
            }
        }
    }
    // A flowering screen steps up the outer side of the second flight and
    // closes the patio below it.
    void Trellis()
    {
        const int Id=Make(Part::Timber,{Patio[0],Patio[2]});
        constexpr double Steps[][3]={{-450.,-290.,565.},{-290.,-130.,468.},{-130.,30.,375.}};
        const FBay F=Port();
        for(const auto& Row:Steps)
        {
            Mass(Id,V(Row[0],624.,PatioZ),V(Row[1],644.,Row[2]),Bottle);
            if(!Ornate)continue;
            const double Lo=-Row[1],Hi=-Row[0],Tall=Row[2]-PatioZ;
            Dress(Id,F,V(-28,Lo,Row[2]-5.),V(0,Hi,Row[2]+4.),Honey);
            Dress(Id,F,V(-28,Lo,PatioZ),V(0,Hi,PatioZ+10.),Jade);
            for(double Y:{Lo+4.,Hi-4.})Dress(Id,F,V(-27,Y-4.,PatioZ),V(-1,Y+4.,Row[2]),Honey);
            // Crossed laths on both faces.
            const double Run=FMath::Min(Hi-Lo-16.,Tall-12.);
            const int Count=FMath::Max(1,FMath::RoundToInt32((Hi-Lo)/(Tall>150.?80.:Tall>80.?56.:42.)));
            for(int K=0;K<Count;++K)
            {
                const double Y=FMath::Lerp(Lo,Hi,(K+.5)/Count),Half=FMath::Min((Hi-Lo)*.5/Count-3.,Run*.5+30.);
                // Measured from the middle of the board, which is 20 cm thick.
                // One lath of a pair is prouder, so they never share a plane.
                for(double S:{-1.,1.})
                {
                    const V Foot(-14.,Y-S*Half,PatioZ+10.),Head(-14.,Y+S*Half,Row[2]-5.);
                    const V Broad=(V::ForwardVector^(Head-Foot)).GetSafeNormal()*3.6;
                    for(double Side:{-1.,1.})
                    {
                        const double Reach=11.6+S*.7;
                        const V Proud(Side*Reach,0.,0.);
                        Lath(Id,F.At(Foot+Proud),F.At(Head+Proud),F.Way(Broad),F.Way(V(Side,0.,0.)),Reach-9.8,Tint.Shutter);
                    }
                }
            }
        }
        if(!Ornate)return;
        for(int K=0;K<4;++K)
        {
            const double Y=150.+K*90.,Tip=K<2?460.:556.;
            Vine(Id,Curve({F.At(V(3,Y-30.,PatioZ-24.)),F.At(V(6,Y+8.,PatioZ+34.)),F.At(V(4,Y-14.,FMath::Lerp(PatioZ,Tip,.55))),
                F.At(V(7,Y+16.,Tip-14.)),F.At(V(-8,Y+46.,Tip+9.))},4),F.Way(V(.94,0.,.34)),2.6,13.,2,101+K);
        }
    }

    // Louvred screens round the shaded half of the patio. They carry the deck
    // together with three posts and a pair of stilts.
    void Loggia()
    {
        const V Feet[]={V(-172.,360.,0.),V(-172.,68.,0.),V(-172.,-222.,0.)};
        for(int K=0;K<3;++K)
        {
            Post[K]=Make(Part::Timber,{Patio[K?1:0],Patio[K?3:2]});
            Column(Post[K],Feet[K],12.,PatioZ,DeckZ-24.,Honey);
            Climber(Post[K],Feet[K],19.,PatioZ+40.,DeckZ-40.,K==1?-1.5:1.5,111+K);
        }
        // Behind, with a long opening toward the jungle.
        const FBay S(V(-676.,0.,0.),Pi);
        for(int K=0;K<2;++K)
        {
            const double From=K?-68.:-372.,To=K?236.:-68.;
            Screen[K]=K?Make(Part::Timber,{Patio[3]}):Make(Part::Timber,{Patio[2],Patio[3]});
            const int Id=Screen[K];
            Stone(Id,S,V(-24,From,PatioZ),V(0,To,PatioZ+95.),Plaster);
            Stone(Id,S,V(-24,From,PatioZ+240.),V(0,To,DeckZ-24.),Plaster);
            for(double Y:{From+8.,To-8.})Stone(Id,S,V(-24,Y-8.,PatioZ+95.),V(0,Y+8.,PatioZ+240.),Honey);
            if(!Ornate)continue;
            Dress(Id,S,V(-27,From,PatioZ+90.),V(4,To,PatioZ+98.),Umber);
            Dress(Id,S,V(-27,From,PatioZ+235.),V(4,To,PatioZ+242.),Umber);
            Dress(Id,S,V(-26,From,PatioZ),V(3,To,PatioZ+15.),Jade);
            const double Step=(To-From)/3.;
            for(int J=0;J<3;++J)
            {
                Louvre(Id,S,From+J*Step+9.,From+(J+1)*Step-9.,PatioZ+23.,PatioZ+79.,.5);
                Louvre(Id,S,From+J*Step+9.,From+(J+1)*Step-9.,PatioZ+252.,DeckZ-34.,.5);
            }
            // Slats hang in the top of the opening and leave a clear view.
            for(int J=0;J<2;++J)
            {
                const double Z=PatioZ+226.-J*15.;
                Beam(Id,S.At(V(-12,From+16.,Z)),S.At(V(-12,To-16.,Z)),7.,1.6,Tint.Shutter,S.Way(V(.5,0.,.866)));
            }
        }
        // Beside the vault, closed from floor to deck.
        const FBay W=Vale();
        Screen[2]=Make(Part::Timber,{Patio[3]});
        Stone(Screen[2],W,V(-24,-660,PatioZ),V(0,-176,DeckZ-24.),Plaster);
        if(Ornate)
        {
            constexpr int Bays=5;
            for(int K=0;K<Bays;++K)
            {
                const double Y0=FMath::Lerp(-652.,-184.,double(K)/Bays),Y1=FMath::Lerp(-652.,-184.,(K+1.)/Bays);
                Louvre(Screen[2],W,Y0+8.,Y1-8.,PatioZ+150.,DeckZ-38.,.5);
                Dress(Screen[2],W,V(-29,Y0-4.,PatioZ),V(-22,Y0+4.,DeckZ-24.),Umber);
                Face(Screen[2],W.At(V(-24.8,Y1-6.,PatioZ+170.)),W.At(V(-24.8,Y0+6.,PatioZ+170.)),
                    W.At(V(-24.8,Y0+6.,DeckZ-40.)),W.At(V(-24.8,Y1-6.,DeckZ-40.)),Tint.ShutterDark,Tint.Shutter);
            }
            Dress(Screen[2],W,V(-28,-660,PatioZ),V(-22,-176,PatioZ+15.),Jade);
        }
        // The stilts under the head of the stair. One carries a short rail.
        for(int K=0;K<2;++K)
        {
            Stilt[K]=Make(Part::Timber,{Patio[2]});
            Column(Stilt[K],V(K?-664.:-462.,636.,0.),12.,PatioZ,DeckZ-24.,Honey);
        }
        Parapet(Stilt[0],Port(),474.,652.,PatioZ);
    }

    // The deck and its rails, all of it out in the open but for the canopy.
    void Lookout()
    {
        Deck[0]=Make(Part::Floor,{Post[0],Post[1],Screen[0]});
        Deck[1]=Make(Part::Floor,{Post[1],Post[2],Screen[1],Screen[2]});
        Deck[2]=Make(Part::Floor,{Stilt[0],Stilt[1]});
        for(int K=0;K<3;++K)
        {
            const double X1=K==2?-450.:-160.,Y0=K==0?68.:K==1?-236.:372.,Y1=K==0?372.:K==1?68.:648.;
            const int Id=Deck[K];
            Mass(Id,V(-680.,Y0,DeckZ-24.),V(X1,Y1,DeckZ),Plank);
            if(!Ornate)continue;
            Boards(Id,-680.,X1,Y0,Y1,DeckZ,FMath::RoundToInt32((Y1-Y0)/25.));
            for(int J=0;J<4;++J)
            {
                const double X=FMath::Lerp(-652.,X1-12.,(J+.5)/4.);
                Trim(Id,V(X-5.,Y0+2.,DeckZ-38.),V(X+5.,Y1-2.,DeckZ-23.),Umber);
            }
        }
        Fascia(Deck[0],Prow(),68.,372.,DeckZ);
        Fascia(Deck[1],Prow(),-236.,68.,DeckZ);
        Fascia(Deck[0],Stern(),-372.,-68.,DeckZ);
        Fascia(Deck[1],Stern(),-68.,236.,DeckZ);
        Fascia(Deck[2],Stern(),-648.,-372.,DeckZ);
        Fascia(Deck[2],Port(),450.,680.,DeckZ);
        Fascia(Deck[1],Vale(),-680.,-160.,DeckZ);
        Lantern(Deck[0],V(-420,236,DeckZ-24.),4.,16.);
        Lantern(Deck[1],V(-372,-84,DeckZ-24.),4.,16.);

        // Each floor owns the rails that stand on it.
        const FBay Ledge(V(0.,372.,0.),Quarter);
        const int RailA=Make(Part::Timber,{Deck[0]});
        Parapet(RailA,Prow(),68.,372.,DeckZ);
        Parapet(RailA,Ledge,184.,450.,DeckZ);
        const int RailB=Make(Part::Timber,{Deck[1]});
        Parapet(RailB,Prow(),-236.,68.,DeckZ);
        Parapet(RailB,Vale(),-656.,-184.,DeckZ);
        const int RailC=Make(Part::Timber,{Deck[0]});
        Parapet(RailC,Stern(),-372.,-68.,DeckZ);
        const int RailD=Make(Part::Timber,{Deck[1]});
        Parapet(RailD,Stern(),-68.,236.,DeckZ);
        const int RailE=Make(Part::Timber,{Deck[2]});
        Parapet(RailE,Stern(),-648.,-372.,DeckZ);
        Parapet(RailE,Port(),450.,656.,DeckZ);
        if(Ornate)
        {
            const FBay F=Prow();
            Trough(RailA,F,92.,350.,DeckZ+72.,121);
            Trough(RailB,F,-214.,44.,DeckZ+72.,127);
            constexpr double Falls[][3]={{-198.,118.,8.},{-120.,86.,-7.},{-36.,132.,9.},{40.,84.,-6.},{112.,104.,8.},{198.,138.,-9.},{286.,92.,7.},{342.,122.,-8.}};
            for(int K=0;K<8;++K)
            {
                const double Y=Falls[K][0],Drop=Falls[K][1],Sway=Falls[K][2];
                Vine(Y<68.?RailB:RailA,Curve({F.At(V(20.,Y,DeckZ+74.)),F.At(V(33.,Y+Sway,DeckZ+56.)),F.At(V(31.,Y-Sway*.4,DeckZ+74.-Drop*.55)),
                    F.At(V(25.,Y+Sway*.8,DeckZ+74.-Drop))},3),V(.94,0.,.34),2.2,11.,2,130+K);
            }
        }
        Canopy();
    }

    // The roof is a crescent, open toward the street. Angle runs from the
    // middle of its back to a horn and U from the inner edge to the outer.
    static double Lune(double Angle){return FMath::Pow(FMath::Max(0.,cos(Angle*.833333333)),.75);}
    static V Crescent(double S,double Angle,double U,double Flare=0.)
    {
        const double Wide=Lune(Angle),Inner=312.-178.*Wide,Reach=FMath::Lerp(Inner,312.+Flare,U);
        const double Z=FMath::Lerp(962.+88.*Wide,958.+10.*Wide,U)+16.*Wide*sin(Pi*FMath::Clamp(U,0.,1.));
        return V(-375.-Reach*cos(Angle),68.+S*Reach*sin(Angle),Z);
    }
    void Canopy()
    {
        constexpr double Horns=UE_DOUBLE_PI*.6;
        Mast=Make(Part::Timber,{Deck[0],Deck[1]});
        const V Heel(-650.,68.,0.);
        Column(Mast,Heel,11.,DeckZ,980.,Honey);
        Core(Mast,Heel+V(-6,-6,980),Heel+V(6,6,1150));
        for(int K=0;K<2;++K)
        {
            Stay[K]=Make(Part::Timber,{Deck[K]});
            const V Foot(-436.,K?-200.:336.,0.);
            Column(Stay[K],Foot,9.,DeckZ,976.,Honey);
            Climber(Stay[K],Foot,15.,DeckZ+40.,956.,K?-2.:2.,141+K);
            if(!Ornate)continue;
            // The roof slopes and the head of the post is flat. A rib over it
            // follows the slope and closes the gap. Its outer end shows from the street.
            TArray<V> Rib;
            for(int J=0;J<=4;++J)Rib.Add(Crescent(K?-1.:1.,1.347,J/4.)-Lift(14.));
            Stem(Stay[K],Rib,6.5,5.,Honey,8,ETail::Round);
            Ball(Stay[K],Rib[0],V(7.5),Gilt,12);
        }
        for(int K=0;K<2;++K)
        {
            const double S=K?-1.:1.;
            Horn[K]=Make(Part::Roof,{Mast,Stay[K]});
            constexpr double Cuts[]={0.,.6283,1.2566,1.78};
            for(int J=0;J<3;++J)
            {
                // From right to left as seen from outside, whichever horn it is.
                const double Near=Cuts[S>0.?J+1:J],Far=Cuts[S>0.?J:J+1];
                Plate(Horn[K],Crescent(S,Near,1.),Crescent(S,Far,1.),Crescent(S,Far,0.),Crescent(S,Near,0.),10.);
            }
            Sail(Horn[K],S,Horns);
        }
        // Strings of paper leaves run from the mast to the tip of each horn.
        // They part as soon as either end goes.
        for(int K=0;K<2;++K)
        {
            const int Id=Kit.Tether(Mast,Horn[K]);
            Bunting(Id,Heel+Lift(1140.),Crescent(K?-1.:1.,Horns*.985,.5)+Lift(4.),K);
        }
        Lantern(Horn[0],Crescent(1.,.16,.16)-Lift(8.),3.,15.);
        Lantern(Horn[1],Crescent(-1.,.95,.3)-Lift(8.),3.,13.);
        Lantern(Horn[0],Crescent(1.,.95,.3)-Lift(8.),3.,13.);
        Finial(Mast,Heel);
    }
    // The skin of one horn: broad petals, pointed shells or notched leaves.
    void Sail(int Id,double S,double Horns)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        constexpr int Lobes=6,Cols=6;
        // A notched leaf needs a row right at its point, at three quarters.
        const int Rows=Look==2?48:36;
        auto Lobe=[](double U){const double T=U*Lobes;return T-FMath::FloorToDouble(FMath::Min(T,Lobes-1.e-6));};
        auto Flare=[&](double U)
        {
            const double T=FMath::Clamp(Lobe(U),0.,1.),Tip=1.-.6*U;
            if(Look==1)return 30.*Tip*(1.-FMath::Abs(2.*T-1.));
            if(Look==2)return 26.*Tip*(T<.75?T/.75:(1.-T)*4.);
            return 22.*Tip*FMath::Sqrt(FMath::Max(0.,sin(Pi*T)));
        };
        // Above, every lobe is blown up a little between its seams. The rims
        // and the lining stay where the gilt and the ribs meet them.
        auto Puff=[&](double U,double Out)
        {
            return 5.*sin(Pi*FMath::Clamp(Lobe(U),0.,1.))*sin(Pi*FMath::Clamp(Out,0.,1.));
        };
        // W crosses from one rim to the other in the sense that looks up.
        auto Tone=[&](double U,double Out)
        {
            const double T=FMath::Clamp(Lobe(U),0.,1.),Middle=1.-FMath::Abs(2.*T-1.);
            const Paint Skin0=Mixed(Tint.CanopyDeep,Tint.Canopy,.35+.9*Middle);
            return Out>.9?Mixed(Skin0,Tint.CanopyPale,.75):Mixed(Skin0,Tint.CanopyPale,.3*Middle*Out);
        };
        for(int Under=0;Under<2;++Under)
        {
            const bool Mirror=(S>0.)==(Under>0);
            Skin(Mesh,Rows,Cols,
                [&](double U,double W)
                {
                    const double Out=Mirror?1.-W:W,Along=FMath::Clamp(U,0.,1.);
                    return Crescent(S,U*Horns,Out,Flare(Along))+Lift(Under?-9.:Puff(Along,Out));
                },
                [&](double U,double W)
                {
                    const Paint Painted=Tone(U,Mirror?1.-W:W);
                    return Under?Mixed(Painted,Cream,.45):Painted;
                },true);
        }
        // Gilt edges, and ribs that show from the deck.
        TArray<V> Inner,Outer;
        for(int K=0;K<=Rows;++K)
        {
            const double U=double(K)/Rows;
            Inner.Add(Crescent(S,U*Horns,0.)-Lift(4.));
            Outer.Add(Crescent(S,U*Horns,1.,Flare(U))-Lift(4.));
        }
        Stem(Id,Inner,6.5,4.,Gilt,6);
        Stem(Id,Outer,5.,3.6,Gilt,6);
        // Both edges run together at the tip of the horn, and a gilt bud closes them
        // there together with the cloth and its lining.
        const V Tip=Crescent(S,Horns,.5);
        Spun(Id,Tip-Lift(4.),Q::FindBetweenNormals(V::UpVector,(Tip-Crescent(S,Horns*.97,.5)).GetSafeNormal()),
            {{4.2,-6.5,Dim(Gilt,.78)},{7.,-1.5,Gilt},{5.2,5.,Gilt},{0.,10.5,Gilt}},8);
        for(int K=S>0.?0:1;K<=Lobes;++K)
        {
            const double Angle=Horns*FMath::Min(.97,double(K)/Lobes);
            TArray<V> Rib;
            for(int J=0;J<=5;++J)Rib.Add(Crescent(S,Angle,J/5.)-Lift(13.));
            Stem(Id,Rib,5.,3.4,Umber,6,ETail::Round);
            Ball(Id,Rib[0],V(6.),Gilt,10);
        }
        // Blossom gathers where the vines reach the roof.
        for(double U:{.5,.72,.93})
            Posy(Id,Crescent(S,U*Horns,.55)+Lift(3.+Puff(U,.55)),V(0.,S*.2,1.).GetSafeNormal(),26.-10.*U,6,150+int(U*20.));
    }
    // Paper leaves on a cord. It is drawn tight, because it has to pass over
    // the back of the crescent with 22 cm of paper below it. The cloth takes its
    // share of each gust from UV.X, which stays at zero along the cord.
    void Bunting(int Id,V High,V Low,int Key)
    {
        if(!Ornate)return;
        constexpr int Parts=10;
        auto Cord=[&](double T){return FMath::Lerp(High,Low,T)-Lift(8.*sin(Pi*T));};
        TArray<V> Line;
        for(int K=0;K<=Parts;++K)Line.Add(Cord(double(K)/Parts));
        // It turns down at its lower end and is made fast in the cloth of the horn.
        Line.Add(Low-Lift(5.));
        Stem(Id,Line,1.2,1.2,Umber,4);
        auto& Cloth=Kit.Ribbon(Id);
        const V Along=(Low-High).GetSafeNormal2D();
        // The last part is bare, where the cord comes down onto the horn.
        for(int K=0;K<Parts-1;++K)
        {
            const V Knot=Cord((K+.5)/Parts),Half=Along*8.;
            const Paint& Tone=(K+Key)%3==0?Tint.Petal:(K+Key)%3==1?Tint.PetalPale:Tint.Accent;
            const int First=Cloth.P.Num();
            // Four rows of two corners. The paper curls a little from side to side.
            Weave(Cloth,3,1,true,[&](int Row,int Col)
            {
                constexpr double Fall[]={0.,8.,15.,22.},Broad[]={1.,1.04,.74,.06};
                const double Side=2.*Col-1.;
                return FKnot{Knot+Half*(Side*Broad[Row])-Lift(Fall[Row]),(V::UpVector^Along)+Along*(.35*Side),Dim(Tone,1.06-.05*Row)};
            });
            for(int J=0;J<8;++J)Cloth.UV[First+J].X=J<2?0.:J<4?.06:J<6?.16:.3;
        }
    }
    // What crowns the mast is the quickest way to tell the three apart.
    void Finial(int Id,V Heel)
    {
        if(!Ornate)return;
        const V Top=Heel+Lift(1150.);
        // The first of them is a flower, and the pole runs on into its cup.
        Bar(Id,Heel+Lift(970.),Top+Lift(Look?0.:5.),6.,Umber,12);
        // Two turned collars, closed against the pole above and below.
        for(double Z:{1012.,1124.})
            Spun(Id,Heel+Lift(Z),Q::Identity,{{5.6,-1.6,Dim(Gilt,.68)},{9.2,.8,Gilt},{9.9,4.5,Gilt},{9.2,8.2,Gilt},{5.6,10.6,Dim(Gilt,.9)}},14);
        if(Look==0)
        {
            const V Out=V(.8,0.,.6);
            for(int K=0;K<6;++K)Leaf(Id,Top-Lift(6.),Top+Around(K*Pi/3.+.3,52.,-10.),V::UpVector,16.,K%2?Verdant:Bottle,.5);
            Calyx(Id,Top+Lift(10.),Out,66.);
            Blossom(Id,Top+Lift(10.),Out,66.,Tint.Petal,.3);
            Blossom(Id,Top+Lift(10.)+Out*14.,Out,38.,Tint.PetalPale,.93);
            Stem(Id,Curve({Top+Lift(12.)+Out*8.,Top+Lift(16.)+Out*34.,Top+Lift(30.)+Out*52.},4),3.4,2.6,Pollen,8);
            Ball(Id,Top+Lift(30.)+Out*52.,V(4.2),Pollen,10);
        }
        else if(Look==1)
        {
            const Paint Lit(0xffd58a,.4f,0.f,1.2f);
            const V Heart=Top+Lift(40.);
            Ball(Id,Heart,V(25.,25.,32.),Lit,18);
            for(int K=0;K<6;++K)
            {
                TArray<V> Rib;
                for(int J=0;J<=10;++J)
                {
                    const double Angle=Pi*(J/10.-.5);
                    Rib.Add(Heart+Around(K*Pi/3.,27.*cos(Angle)+1.5,35.*sin(Angle)));
                }
                Stem(Id,Rib,2.6,2.6,Gilt,5);
                Leaf(Id,Heart-Lift(33.),Heart+Around(K*Pi/3.+.52,40.,-22.),V::UpVector,11.,Tint.Canopy,.3);
            }
            // A cap that gathers the ribs and draws out to a point.
            Spun(Id,Heart,Q::Identity,{{7.4,31.,Dim(Gilt,.7)},{8.6,34.6,Gilt},{6.4,39.,Gilt},{3.,47.,Gilt},{0.,62.,Gilt}},14);
            Kit.Kindle(Id,Kit.At(Heart),25.,0xffb45a);
        }
        else
        {
            Crozier(Id,Top-Lift(8.),V::ForwardVector,112.,7.5,Tint.Accent);
            for(double S:{-1.,1.})Crozier(Id,Top-Lift(14.),V(0.,S,0.),58.,4.6,S>0.?Verdant:Sprout);
        }
    }

    // ---------------------------------------------------------------------
    // Furniture. The floor under both raised chests stays clear of it.

    // Jars on open shelves over a row of drawers. The bay plane is the front.
    void Shelves(int Id,const FBay& F,double Y0,double Y1,double Deep,double Base,double Top,int Tiers,int Key)
    {
        Body(Id,F,V(-Deep,Y0,Base>0.?Base:-10.),V(0,Y1,Top));
        if(!Ornate)return;
        const double Plinth=Base+46.,Step=(Top-6.-Plinth)/Tiers,Wide=Y1-Y0;
        Dress(Id,F,V(-Deep,Y0,Base-6.),V(-2,Y1,Plinth),Umber);
        Dress(Id,F,V(-Deep,Y0,Plinth),V(4.-Deep,Y1,Top),Dim(Umber,1.25));
        Dress(Id,F,V(-Deep-1.,Y0-4.,Top-5.),V(4,Y1+4.,Top+1.),Honey);
        for(double Y:{Y0,Y1-5.})Dress(Id,F,V(-Deep,Y,Plinth),V(0,Y+5.,Top-5.),Honey);
        const int Drawers=FMath::Max(1,FMath::RoundToInt32(Wide/48.));
        for(int K=0;K<Drawers;++K)
        {
            const double A=FMath::Lerp(Y0,Y1,double(K)/Drawers)+3.,B=FMath::Lerp(Y0,Y1,(K+1.)/Drawers)-3.;
            Face(Id,F.At(V(-1.2,A,Base+7.)),F.At(V(-1.2,B,Base+7.)),F.At(V(-1.2,B,Plinth-5.)),F.At(V(-1.2,A,Plinth-5.)),
                Dim(Tint.Shutter,.84),Tint.Shutter);
            Stud(Id,F,(A+B)*.5,Base+26.,3.4,3.4,-1.,Gilt,Gilt);
        }
        const int Places=FMath::Max(1,FMath::FloorToInt32((Wide-12.)/28.));
        const V Out=F.Way(V::ForwardVector);
        for(int J=0;J<Tiers;++J)
        {
            const double Z=Plinth+J*Step;
            Dress(Id,F,V(-Deep,Y0+4.,Z-4.),V(1.5,Y1-4.,Z),Honey);
            for(int K=0;K<Places;++K)
            {
                const int Pick=Key+K*3+J*5;
                const V Foot=F.At(V(-Deep*.42-(Pick%3)*3.,Y0+6.+(Wide-12.)*(K+.5)/Places,Z));
                if(Pick%6==4)
                {
                    Pot(Id,Foot,9.,13.,Pick%4?Clay:Tint.Accent);
                    Seedling(Id,Foot+Lift(12.),FMath::Min(20.,Step*.42),Pick);
                }
                else Jar(Id,Foot,8.+(Pick%4)*.9,FMath::Min(Step-9.,25.+(Pick*7%5)*3.),Out,Pick,true);
            }
        }
    }
    // A greenstone bed with a mounded top. The planting is up to the caller.
    void Bed(int Id,V Lo,V Hi)
    {
        Core(Id,V(Lo.X,Lo.Y,-20.),Hi);
        if(!Ornate)return;
        constexpr double Lip=11.;
        for(double S:{0.,1.})
        {
            const double X=S>0.?Hi.X-Lip:Lo.X,Y=S>0.?Hi.Y-Lip:Lo.Y;
            Trim(Id,V(X,Lo.Y,-20.),V(X+Lip,Hi.Y,Hi.Z-3.),Jade);
            Trim(Id,V(Lo.X+Lip,Y,-20.),V(Hi.X-Lip,Y+Lip,Hi.Z-3.),Jade);
            Trim(Id,V(X-2.,Lo.Y-2.,Hi.Z-6.),V(X+Lip+2.,Hi.Y+2.,Hi.Z),JadePale);
            Trim(Id,V(Lo.X+Lip+2.,Y-2.,Hi.Z-6.),V(Hi.X-Lip-2.,Y+Lip+2.,Hi.Z),JadePale);
        }
        Flag(Id,Lo.X+Lip,Hi.X-Lip,Lo.Y+Lip,Hi.Y-Lip,Hi.Z-7.,Soil);
        for(double S:{-1.,1.})
        {
            const FBay F(V(0.,S>0.?Hi.Y:Lo.Y,0.),S*Quarter);
            Carving(Id,F,S>0.?-Hi.X+8.:Lo.X+8.,S>0.?-Lo.X-8.:Hi.X-8.,4.,Hi.Z-10.,.4);
        }
    }

    void Study()
    {
        // Specimens stand along the partition and beside the sunset windows.
        const int Cabinet=Make(Part::Prop,{});
        Shelves(Cabinet,FBay(V(0.,-150.,0.),Quarter),-130.,60.,50.,0.,214.,3,1);
        const int Archive=Make(Part::Prop,{});
        Shelves(Archive,FBay(V(-548.,0.,0.),0.),60.,210.,56.,0.,208.,3,9);

        // A desk in the light of the street window.
        const int Desk=Make(Part::Prop,{});
        Core(Desk,V(92,170,-10),V(145,340,78));
        // The sorting table, with one prize under a cage of gilt.
        const int Table=Make(Part::Prop,{});
        Core(Table,V(-470,-150,-10),V(-380,40,84));
        // A planted case on a stone plinth.
        const int Case=Make(Part::Prop,{},120);
        Mass(Case,V(-584,464,-10),V(-496,536,56),Jade);
        Core(Case,V(-582,466,56),V(-498,534,132));
        if(!Ornate)return;

        Trim(Desk,V(88,166,71),V(147,344,79),Honey);
        Trim(Desk,V(90,168,66),V(146,342,71),Umber);
        for(double Y:{172.,294.})
        {
            Trim(Desk,V(94,Y,-6),V(144,Y+44.,67),Umber);
            for(int K=0;K<3;++K)Trim(Desk,V(91.5,Y+5.,6.+K*20.),V(95,Y+39.,22.+K*20.),Tint.Shutter);
        }
        // An open herbarium: two pages, each with a pressed leaf.
        for(double S:{-1.,1.})
        {
            const V Spine(114,232,81),Edge(114,232+S*30.,85);
            Sheet(Desk,Spine-V(17,0,0),Spine+V(17,0,0),Edge+V(17,0,0),Edge-V(17,0,0),V::UpVector,Dim(Cream,.86),Cream);
            Leaf(Desk,V(124,232+S*16.,84.5),V(102,232+S*16.,84.5),V::UpVector,5.5,S>0.?Verdant:Tint.PetalDeep);
        }
        // A brass microscope.
        const V Stage(116,300,79);
        Boss(Desk,Stage,V::UpVector,13.,4.,Gilt,18);
        Stem(Desk,Curve({Stage+V(9,0,2),Stage+V(15,0,20),Stage+V(8,0,38)},4),3.2,2.6,Umber,8);
        Bar(Desk,Stage+V(-3,0,14),Stage+V(9,0,46),4.,Gilt,12);
        Bar(Desk,Stage+V(8,0,43.5),Stage+V(12,0,54),5.2,Umber,12);
        for(int K=0;K<4;++K)Jar(Desk,V(133,186+K*13.,79),5.,14.+K%2*5.,-V::ForwardVector,K+2);

        Trim(Table,V(-475,-155,77),V(-375,45,85),Honey);
        Trim(Table,V(-464,-144,18),V(-386,34,23),Honey);
        for(double X:{-464.,-392.})for(double Y:{-144.,28.})Trim(Table,V(X,Y,-8),V(X+8.,Y+8.,78),Umber);
        const V Prize(-425,-20,85);
        Upright(Table,Prize,0.,5.,33.,31.,Umber,26);
        Upright(Table,Prize,5.,5.,31.,0.,Mint,26);
        for(int K=0;K<6;++K)
            Stem(Table,Curve({Prize+Around(K*Pi/3.,30.,4.),Prize+Around(K*Pi/3.,30.,32.),Prize+Around(K*Pi/3.,18.,56.),Prize+Lift(67.)},4),
                1.6,1.4,Gilt,5,ETail::Point);
        Ball(Table,Prize+Lift(67.),V(4.5),Gilt,10);
        Stem(Table,Curve({Prize+Lift(5.),Prize+V(2,0,22),Prize+V(0,0,34)},3),1.8,1.4,Bottle,Verdant,5);
        for(int K=0;K<3;++K)Leaf(Table,Prize+Lift(7.),Prize+Around(K*2.1,20.,17.),V::UpVector,6.,Sprout);
        Blossom(Table,Prize+Lift(34.),V(.5,.2,.84).GetSafeNormal(),19.,Tint.Petal,.4);
        // Seed trays in rows of colour, and bundles under the table.
        for(int K=0;K<8;++K)
        {
            const double X=-464.+(K%2)*42.,Y=-142.+(K/2)*21.;
            Trim(Table,V(X,Y,85),V(X+38.,Y+17.,88),Umber);
            Flag(Table,X+2.,X+36.,Y+2.,Y+15.,88.6,K%4==0?Tint.PetalPale:K%4==1?Pollen:K%4==2?Mint:Tint.Accent);
        }
        for(int K=0;K<4;++K)
            Bar(Table,V(-456.+K*20.,-120,31),V(-456.+K*20.,14,31),7.5,K%2?Cream:Tint.Shutter,10);

        // Gilt framing only, so that the ferns inside can be seen.
        Trim(Case,V(-588,460,54),V(-492,540,60),JadePale);
        Flag(Case,-580.,-500.,468.,532.,61.,Soil);
        // Each end is a single rod, bent over the ridge, so all of its corners are shut.
        for(double X:{-581.,-499.})
            Stem(Case,{V(X,467,58),V(X,467,108),V(X,500,134),V(X,533,108),V(X,533,58)},2.2,2.2,Gilt,5);
        for(double Y:{467.,533.})Wire(Case,V(-581,Y,108),V(-499,Y,108),2.2,Gilt);
        Bar(Case,V(-584,500,134),V(-496,500,134),2.6,Gilt,5);
        for(int K=0;K<3;++K)Fern(Case,V(-564.+K*24.,492.+(K%2)*16.,61),24.,34.-K*4.,6,170+K,Bottle,Sprout);
        Blossom(Case,V(-540,512,92),V(-.3,.2,.93).GetSafeNormal(),11.,Tint.Petal,1.);
        Stem(Case,{V(-538,508,61),V(-539,510,78),V(-540,512,91)},1.2,1.,Verdant,4);
    }

    void Beds()
    {
        const V Corner[][2]={{V(-590,-656,0),V(-250,-560,46)},{V(-220,-656,0),V(110,-560,46)},{V(-600,-340,0),V(-360,-240,46)}};
        int Soils[3]={};
        for(int K=0;K<3;++K)
        {
            Soils[K]=Make(Part::Prop,{},130);
            Bed(Soils[K],Corner[K][0],Corner[K][1]);
        }
        // One tree fern has grown up into the vault.
        const V Trunk(-420,-592,40);
        const int Elder=Make(Part::Prop,{Soils[0]},120);
        Core(Elder,Trunk+V(-12,-12,-4),Trunk+V(12,12,326));
        // Staging for the orchids, in two broad steps.
        const int Staging=Make(Part::Prop,{});
        Mass(Staging,V(-60,-302,-10),V(140,-270,54),Honey);
        Mass(Staging,V(-60,-270,-10),V(140,-240,102),Honey);
        if(!Ornate)return;

        for(int K=0;K<3;++K)
        {
            const V Lo=Corner[K][0],Hi=Corner[K][1];
            const int Count=K==2?4:6;
            for(int J=0;J<Count;++J)
            {
                const V Foot(FMath::Lerp(Lo.X,Hi.X,(J+.5)/Count),(Lo.Y+Hi.Y)*.5+(J%2?16.:-14.),39.);
                if((J+K)%3==1)Posy(Soils[K],Foot+Lift(8.),V::UpVector,24.,6,180+J+K*7);
                else Fern(Soils[K],Foot,50.,46.+(J%3)*9.,9,180+J+K*7,J%2?Bottle:Verdant,Sprout);
            }
            // Croziers push up between them.
            for(int J=0;J<3;++J)
                Crozier(Soils[K],V(FMath::Lerp(Lo.X,Hi.X,(J+1.)/4.),(Lo.Y+Hi.Y)*.5+(J%2?-24.:22.),38.),J%2?V::ForwardVector:-V::ForwardVector,
                    40.+J*7.,2.6,J%2?Sprout:Tint.Accent);
        }
        // Its trunk is one skin, planted a little under the soil. Every year has left a
        // rim of old leaf bases, one long and one short, and the next grows out of it.
        constexpr int Years=8,Sides=12;
        auto Grown=[&](double Age){return Trunk+V(3.*sin(Age*.9),2.*cos(Age*.8),Age*41.);};
        auto& Mesh=Kit.Art(Elder);
        Weave(Mesh,2*Years-1,Sides,true,[&](int Row,int Col)
        {
            const bool Rim=Row%2>0,Proud=(Row/2+Col)%2>0;
            const double Age=Row/2+(Rim?(Proud?.88:.78):Row?0.:-.1),Angle=Col*2.*Pi/Sides;
            const double Reach=(15.-.625*Age)*(Rim?(Proud?1.1:1.01):Row?.93:1.2);
            return FKnot{Grown(Age)+Around(Angle,Reach),Around(Angle)+Lift(Rim?.5:-.35),Dim(Umber,Rim?(Proud?1.5:1.2):.7)};
        });
        // It closes over the last rim, under the crown.
        const int Top=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Grown(Years)),V::UpVector,Dim(Umber,.9));
        for(int K=Top-Sides;K<Top;++K)Mesh.Tri(K-1,Top,K);
        // Long fronds hang over the path and short ones clear the glass.
        const V Head=Grown(Years)-Lift(4.);
        Fern(Elder,Head,132.,66.,10,191,Bottle,Sprout,-.3,Pi+.3);
        Fern(Elder,Head,60.,50.,5,192,Verdant,Sprout,Pi+.45,2.*Pi-.45);
        for(int K=0;K<3;++K)Crozier(Elder,Head,Around(K*2.1+.4),44.,3.4,Sprout);

        for(int Row=0;Row<2;++Row)
        {
            const double Y=Row?-255.:-286.,Z=Row?102.:54.;
            Trim(Staging,V(-64,Y-18.,Z-6.),V(144,Y+16.,Z+1.),Umber);
            for(int K=0;K<6;++K)
            {
                const V Foot(-42.+K*32.5,Y,Z+1.);
                // The bright ones lead each step, and the others keep quiet between them.
                Pot(Staging,Foot,11.,17.,(K+Row)%3==0?Tint.Accent:(K+Row)%3==1?Clay:JadePale,(K+Row)%3==0);
                Seedling(Staging,Foot+Lift(16.),28.,K*3+Row*2+1);
            }
        }
        for(int K=0;K<4;++K)Trim(Staging,V(-52.+K*50.,-304,6),V(-10.+K*50.,-301,44),Tint.Shutter);
    }

    // Tea in the sun, shelves in the shade.
    void Lounge()
    {
        const V Tea(60,-16,PatioZ);
        const int Table=Make(Part::Prop,{Patio[1]});
        Core(Table,Tea+V(-30,-30,0),Tea+V(30,30,72));
        V Seats[3];
        for(int K=0;K<3;++K)
        {
            Seats[K]=Tea+Around(K*2.*Pi/3.+.5,92.);
            Core(Table,Seats[K]+V(-15,-15,0),Seats[K]+V(15,15,42));
        }
        const int Shade=Make(Part::Prop,{Table});
        Core(Shade,Tea+V(-5,-5,72),Tea+V(5,5,316));
        const int Rack=Make(Part::Prop,{Patio[1]});
        Mass(Rack,V(205,-150,PatioZ),V(248,60,PatioZ+34.),Honey);
        Mass(Rack,V(248,-150,PatioZ),V(292,60,PatioZ+72.),Honey);
        const int Daybed=Make(Part::Prop,{Patio[3]});
        Mass(Daybed,V(-312,-118,PatioZ),V(-222,26,PatioZ+38.),Umber);
        // Two runs of jars. One steps down under the slope of the stair.
        const int Gallery=Make(Part::Prop,{Patio[3]});
        Shelves(Gallery,FBay(V(0.,-166.,0.),Quarter),220.,480.,44.,PatioZ,PatioZ+206.,3,21);
        const int Nook=Make(Part::Prop,{Patio[2]});
        const FBay Under(V(0.,420.,0.),-Quarter);
        Shelves(Nook,Under,-400.,-292.,50.,PatioZ,PatioZ+196.,3,33);
        Shelves(Nook,Under,-288.,-182.,50.,PatioZ,PatioZ+122.,1,41);
        if(!Ornate)return;

        Spun(Table,Tea,Q::Identity,{{26.5,0.,Dim(Jade,.8)},{26.,3.4,Jade},{21.,6.4,Jade},{8.,9.,JadePale}},20);
        Upright(Table,Tea,6.,68.,7.,6.,Umber,12);
        Upright(Table,Tea,67.,73.,44.,45.,Honey,32);
        Spun(Table,Tea,Q::Identity,{{45.,73.,Cream},{0.,73.,Cream}},32);
        Turned(Table,Tea,Q::Identity,73.6,73.6,41.,36.,Tint.Accent,Tint.Accent,32);
        // A round pot with its lid and a cane bail, and a cup for every seat.
        const V Brew=Tea+V(16,6,73),Lip=Tea+V(35,10,88),Pour=V(19,4,0).GetSafeNormal();
        // It stands on a foot ring. The lid laps over the mouth and leaves a dark seam.
        Spun(Table,Brew,Q::Identity,{{5.6,-.4,Dim(Tint.Petal,.6)},{6.1,.4,Dim(Tint.Petal,.94)},{5.7,1.1,Dim(Tint.Petal,.66)},{8.7,2.8,Dim(Tint.Petal,.88)},
            {10.4,5.4,Tint.Petal},{10.7,8.,Tint.Petal},{9.9,11.,Tint.Petal},{9.,12.7,Dim(Tint.Petal,1.06)},{8.4,13.1,Dim(Tint.Petal,.6)}},18);
        Spun(Table,Brew,Q::Identity,{{8.1,12.9,Dim(Tint.PetalPale,.6)},{8.8,13.3,Tint.PetalPale},{8.7,13.9,Dim(Tint.PetalPale,1.08)},{7.8,14.9,Tint.PetalPale},
            {5.6,16.3,Tint.PetalPale},{2.2,17.1,Dim(Tint.PetalPale,.9)},{1.6,17.7,Dim(Tint.PetalPale,.76)},{2.5,18.7,Tint.PetalPale},{2.,19.6,Dim(Tint.PetalPale,1.08)},
            {0.,20.,Dim(Tint.PetalPale,1.08)}},18);
        Stem(Table,Curve({Tea+V(25,7.8,78),Tea+V(32,9,83),Lip},3),2.4,1.3,Tint.Petal,7);
        // The mouth of the spout, dark inside. Without it the tube would be open.
        Spun(Table,Lip,Q::FindBetweenNormals(V::UpVector,V(3,1,5).GetSafeNormal()),{{1.3,-.1,Dim(Tint.Petal,.6)},{0.,-.3,Soil}},7);
        // The bail springs from both shoulders, over the lid, and clears the pole.
        Stem(Table,Curve({Brew+Pour*9.+Lift(12.2),Brew+Pour*10.4+Lift(17.6),Brew+Lift(28.),Brew-Pour*10.4+Lift(17.6),Brew-Pour*9.+Lift(12.2)},3),
            1.,1.,Honey,6);
        for(int K=0;K<3;++K)
        {
            const V Cup=Tea+Around(K*2.*Pi/3.+.9,29.,73.);
            // A foot ring, a rounded lip as thick as the wall, and the tea, which shines.
            const Paint Drink(Clay.Color,.27f);
            Spun(Table,Cup,Q::Identity,{{2.9,-.4,Dim(Mint,.6)},{3.2,.4,Dim(Mint,.92)},{2.8,.9,Dim(Mint,.68)},{4.5,2.2,Dim(Mint,.9)},{5.2,4.4,Mint},
                {5.5,6.5,Mint},{5.45,6.95,Dim(Mint,1.08)},{5.05,6.75,Mint},{4.7,5.5,Dim(Mint,.7)}},14);
            Spun(Table,Cup,Q::Identity,{{4.9,5.6,Dim(Drink,.8)},{0.,5.6,Drink}},14);
            Upright(Table,Seats[K],0.,36.,15.,12.,Honey,14);
            Spun(Table,Seats[K],Q::Identity,{{16.5,35.,Dim(Tint.Accent,.78)},{19.4,37.2,Tint.Accent},{19.6,40.8,Tint.Accent},{17.8,44.,Tint.Accent},
                {17.8,44.,Tint.PetalPale},{10.,45.6,Tint.PetalPale},{0.,46.,Tint.PetalPale}},16);
        }
        Parasol(Shade,Tea);
        for(int Row=0;Row<2;++Row)
        {
            const double X=Row?270.:226.,Z=PatioZ+(Row?72.:34.);
            Trim(Rack,V(X-24.,-154,Z-5.),V(X+24.,64,Z+1.),Umber);
            for(int K=0;K<6;++K)
            {
                const V Foot(X,-130.+K*34.,Z+1.);
                Pot(Rack,Foot,12.,18.,(K+Row*2)%3==0?Clay:(K+Row*2)%3==1?Tint.Accent:JadePale,(K+Row*2)%3==1);
                Seedling(Rack,Foot+Lift(17.),30.,K*5+Row*3);
            }
        }
        // Three deep cushions and a rolled blanket.
        for(int K=0;K<3;++K)
        {
            Pad(Daybed,V(-310,-116.+K*47.,PatioZ+37.),V(-224,-71.+K*47.,PatioZ+48.),K==1?Tint.PetalPale:Tint.Accent);
            Pillow(Daybed,V(-296,-94.+K*47.,PatioZ+58.),V(9.,18.,15.),K==1?Tint.Petal:Cream);
        }
        // Each end shows the turns of the blanket, and a tape keeps it rolled.
        const V Roll(-236,-88,PatioZ+55.);
        const Q Sideways=Q::FindBetweenNormals(V::UpVector,V::RightVector);
        const Paint Fold=Dim(Tint.PetalDeep,.7);
        Spun(Daybed,Roll,Sideways,{{0.,-23.2,Fold},{2.6,-23.8,Tint.PetalPale},{4.9,-23.8,Fold},{7.1,-22.8,Tint.Petal},{7.6,-20.6,Tint.Petal},
            {7.6,20.6,Tint.Petal},{7.1,22.8,Tint.Petal},{4.9,23.8,Fold},{2.6,23.8,Tint.PetalPale},{0.,23.2,Fold}},12);
        Spun(Daybed,Roll,Sideways,{{7.3,-2.4,Dim(Cream,.8)},{8.3,0.,Cream},{7.3,2.4,Dim(Cream,.8)}},12);
        for(double Y:{-119.,24.})Trim(Daybed,V(-314,Y-3.,PatioZ),V(-220,Y+4.,PatioZ+60.),Honey);
    }
    // Shade for the tea table: petals, a lily pad or a ring of broad leaves.
    // People sit and walk below it, so it is finished on the underside as well.
    void Parasol(int Id,V Foot)
    {
        if(!Ornate)return;
        const V Hub=Foot+Lift(334.);
        Upright(Id,Foot,70.,334.,4.7,4.3,Honey,14);
        // The runner that holds the struts, closed against the pole at both ends.
        Spun(Id,Foot,Q::Identity,{{4.4,278.6,Dim(Gilt,.68)},{7.8,281.4,Gilt},{8.4,285.4,Gilt},{7.6,289.2,Gilt},{4.4,291.6,Dim(Gilt,.88)}},14);
        // Each strut bows out a little on its way up to the cloth.
        auto Strut=[&](const V& Out,const V& Head)
        {
            const V Heel=Foot+Out*6.4+Lift(285.4);
            Stem(Id,{Heel,(Heel+Head)*.5+Out*2.6-Lift(2.6),Head},1.6,1.3,Umber,5);
        };
        if(Look==2)
        {
            for(int K=0;K<11;++K)
            {
                // Each arches out over a drooping tip and sheds rain to both sides.
                const V Out=Around(K*2.*Pi/11.),From=Hub+Lift(K%2?6.:0.),Tip=Hub+Out*118.-Lift(44.);
                Leaf(Id,From,Tip,(V::UpVector+Out*.3).GetSafeNormal(),29.,K%3==0?Tint.Canopy:K%3==1?Verdant:Sprout,.42,-.17);
                // The strut ends under the middle of the rib, where the leaf is highest.
                const V Side=V::UpVector^Out;
                Strut(Out,(From+Tip)*.5+((Tip-From).GetSafeNormal()^Side)*11.);
            }
        }
        else
        {
            // Sixty-four cuts go round the rim. The seams between lobes always fall
            // on one of them. The pad has a notch, as the real ones do.
            constexpr int Cuts=64;
            constexpr double Notch=.24;
            const int Lobes=Look==1?4:8;
            const double Slack=Look==1?5.:15.;
            auto Bearing=[&](int K)
            {
                if(Look!=1)return 2.*Pi*K/Cuts;
                if(K<14)return FMath::Lerp(Notch,Quarter,K/14.);
                if(K>50)return FMath::Lerp(3.*Quarter,2.*Pi-Notch,(K-50)/14.);
                return Quarter+Pi*(K-14)/36.;
            };
            auto Fullness=[&](double Angle){return FMath::Abs(sin(Angle*Lobes*.5));};
            // Below is how far under the upper skin a point lies.
            auto Form=[&](double U,double Angle,double Below)
            {
                const double Lobe=Fullness(Angle),Drop=Look==1?16.*U*U+4.*Lobe*U:47.*U*U-7.*Lobe*U;
                return Hub+Around(Angle,(104.+Slack*Lobe)*U)-Lift(Drop+Below);
            };
            // One skin from the hub over a rolled rim and back along the lining. Only
            // the rim needs every cut. Step is how many of them each row passes over.
            // The lining bends at the same places as the cloth and the ribs.
            struct FCourse{double U;int Step;double Below,Over,Out;};
            static constexpr FCourse Courses[]={{.05,4,0.,1.,0.},{.34,2,0.,1.,0.},{.63,2,0.,1.,0.},{.87,1,0.,1.,0.},{1.,1,0.,1.,.55},
                {1.012,1,1.8,-.35,1.},{.97,1,3.4,-1.,.3},{.63,2,2.8,-1.,0.},{.34,2,2.7,-1.,0.},{.05,4,2.6,-1.,0.}};
            auto& Mesh=Kit.Art(Id);
            int Prior=INDEX_NONE,Had=0;
            for(const FCourse& Row:Courses)
            {
                const int First=Mesh.P.Num(),Steps=Cuts/Row.Step;
                for(int K=0;K<=Steps;++K)
                {
                    // Both skins meet along the edges of the notch.
                    const int Cut=K*Row.Step;
                    const double Angle=Bearing(Cut),Lobe=Fullness(Angle),Close=Look==1?FMath::Min(1.,FMath::Min(Cut,Cuts-Cut)/4.):1.;
                    const double Inside=FMath::Clamp(Row.U,.05,.98);
                    const V Rise=Form(Inside+.01,Angle,0.)-Form(Inside-.01,Angle,0.),Run=Form(Inside,Angle+.01,0.)-Form(Inside,Angle-.01,0.);
                    const Paint Base=Mixed(Tint.CanopyDeep,Tint.Canopy,.3+.9*Lobe);
                    const Paint Dyed=Mixed(Base,Tint.CanopyPale,Row.U>.9?.8:.4*Row.U*Lobe);
                    Mesh.Vertex(Kit.At(Form(Row.U,Angle,Row.Below*Close)),
                        Kit.Heading.RotateVector(((Rise^Run).GetSafeNormal()*Row.Over+Around(Angle)*Row.Out).GetSafeNormal()),
                        Row.Over>0.?Dyed:Dim(Mixed(Dyed,Cream,.45),Row.U>1.?.9:.96));
                }
                if(Prior>=0)Zip(Mesh,First,Steps,Prior,Had);
                Prior=First;
                Had=Steps;
            }
            for(int K=0;K<8;++K)
            {
                // A rib under every seam, or the veins of the pad. Its tip ends
                // between the two skins.
                const double Angle=Bearing(Look==1?8*K+4:8*K);
                Stem(Id,{Form(.07,Angle,3.8),Form(.34,Angle,3.9),Form(.63,Angle,3.9),Form(.93,Angle,2.4)},1.7,.9,Umber,4);
                Strut(Around(Angle),Form(.58,Angle,4.2));
            }
        }
        Spun(Id,Hub,Q::Identity,{{3.6,-6.,Dim(Gilt,.7)},{8.6,-2.6,Gilt},{9.4,3.,Gilt},{7.2,9.4,Gilt},{3.4,13.6,Gilt},{0.,17.,Gilt}},12);
    }

    void Instruments()
    {
        // A field glass looks out over the approach.
        const V Mark(-238,-150,DeckZ);
        const int Scope=Make(Part::Prop,{Deck[1]});
        Core(Scope,Mark+V(-15,-15,0),Mark+V(15,15,122));
        const int Bench=Make(Part::Prop,{Deck[0]});
        Mass(Bench,V(-252,136,DeckZ),V(-204,304,DeckZ+36.),Umber);
        if(!Ornate)return;
        const V Pivot=Mark+Lift(112.);
        for(int K=0;K<3;++K)
        {
            // Tapered timber in a gilt shoe. The leg is a plain pair of rings, so
            // the engraver still lays the grain along it.
            const V Toe=Mark+Around(K*2.*Pi/3.+.4,27.),Leg=Pivot-Lift(6.)-Toe;
            const Q Lean=Q::FindBetweenNormals(V::UpVector,Leg.GetSafeNormal());
            Turned(Scope,Toe,Lean,0.,Leg.Size(),2.1,3.,Umber,Umber,8);
            Spun(Scope,Toe,Lean,{{1.4,-.4,Dim(Gilt,.7)},{2.7,1.,Gilt},{2.9,5.8,Gilt},{2.2,7.4,Gilt}},8);
            Wire(Scope,Mark+Around(K*2.*Pi/3.+.4,14.,54.),Mark+Around((K+1)*2.*Pi/3.+.4,14.,54.),1.4,Gilt);
        }
        // The head of the tripod, and a knuckle that the tube tilts on.
        Spun(Scope,Pivot,Q::Identity,{{4.8,-11.4,Dim(Gilt,.7)},{7.2,-8.8,Gilt},{7.4,-5.,Gilt},{4.6,-1.8,Gilt},{4.,2.6,Dim(Gilt,.86)}},14);
        const V Aim=V(.97,.1,-.16).GetSafeNormal(),Tube=Pivot+Lift(7.);
        const Q Sight=Q::FindBetweenNormals(V::UpVector,Aim);
        // Turned from a cupped eyepiece to the glass at the far end.
        Spun(Scope,Tube,Sight,{{0.,-39.,Soil},{2.8,-40.,Umber},{4.4,-39.2,Umber},{4.2,-35.4,Dim(Umber,1.2)},{3.6,-33.4,Dim(Umber,.8)}},12);
        Spun(Scope,Tube,Sight,{{4.2,-34.6,Dim(Gilt,.74)},{5.8,-33.2,Gilt},{5.3,-31.2,Gilt},{5.4,7.,Gilt}},14);
        Turned(Scope,Tube,Sight,8.,44.,7.3,7.5,Umber,Umber,16);
        Spun(Scope,Tube,Sight,{{5.2,5.2,Dim(Gilt,.72)},{8.2,6.2,Gilt},{8.7,8.4,Gilt},{8.2,10.4,Gilt},{7.2,11.2,Dim(Gilt,.8)}},14);
        Spun(Scope,Tube,Sight,{{7.4,42.2,Dim(Gilt,.76)},{8.4,43.2,Gilt},{8.8,45.2,Gilt},{8.6,47.4,Gilt},{7.8,48.,Dim(Gilt,1.1)},{7.,46.4,Dim(Gilt,.6)},
            {7.,46.4,AquaDeep},{4.,47.2,Aqua},{0.,47.5,AquaPale}},14);
        for(int K=0;K<2;++K)
            Pad(Bench,V(-250,140.+K*82.,DeckZ+35.),V(-206,218.+K*82.,DeckZ+45.),K?Tint.PetalPale:Tint.Accent);
        // The day's sketches, pinned to a board. The free end of the sheet curls.
        Trim(Bench,V(-234,158,DeckZ+45.),V(-210,190,DeckZ+47.),Honey);
        Weave(Kit.Art(Bench),1,3,false,[&](int Row,int Col)
        {
            constexpr double Along[]={160.,183.,187.,189.5},Rise[]={0.,.1,.9,2.7},Tip[]={0.,-.05,-.4,-.8};
            return FKnot{V(Row?-212.:-232.,Along[Col],DeckZ+47.6+Rise[Col]),V(0.,Tip[Col],1.),Dim(Cream,Col==3?1.04:1.)};
        });
        Leaf(Bench,V(-229,166,DeckZ+48.2),V(-216,183,DeckZ+48.2),V::UpVector,4.6,Verdant);
        for(double Y:{136.,298.})Trim(Bench,V(-254,Y-2.,DeckZ),V(-202,Y+8.,DeckZ+42.),Honey);
    }

    // Everything that stands on the open ground round the house. The terrain
    // itself stays bare.
    void Garden()
    {
        // The two street beds leave 420 cm between them for the approach.
        const V Plot[][2]={{V(500,210,0),V(800,330,42)},{V(430,-330,0),V(800,-210,42)}};
        int Border[2]={};
        for(int K=0;K<2;++K)
        {
            Border[K]=Make(Part::Prop,{},130);
            Bed(Border[K],Plot[K][0],Plot[K][1]);
        }
        const int Urn=Make(Part::Prop,{},130);
        Core(Urn,V(388,-552,-10),V(452,-488,92));
        const FBay Lane(V(860.,-560.,0.),.35);
        const int Cart=Make(Part::Prop,{});
        Body(Cart,Lane,V(-72,-40,4),V(72,40,104));
        const int Frames=Make(Part::Prop,{});
        Core(Frames,V(-130,720,-10),V(190,830,54));
        const int Stock=Make(Part::Prop,{});
        Core(Stock,V(440,412,-10),V(570,608,58));
        // Two cisterns step up to the patio in three hops of 114 cm or less.
        const int Low=Make(Part::Masonry,{});
        Mass(Low,V(-910,430,-20),V(-800,560,114),Jade);
        const int High=Make(Part::Masonry,{});
        Mass(High,V(-800,430,-20),V(-690,560,227),Jade);
        const int Crate=Make(Part::Prop,{});
        Mass(Crate,V(-790,-20,-10),V(-690,110,84),Honey);
        const int Tub=Make(Part::Prop,{});
        Core(Tub,V(212,-214,-10),V(256,-170,52));
        if(!Ornate)return;

        for(int K=0;K<2;++K)
        {
            const V Lo=Plot[K][0],Hi=Plot[K][1];
            const double Middle=(Lo.Y+Hi.Y)*.5;
            for(int J=0;J<7;++J)
            {
                const V Foot(FMath::Lerp(Lo.X+8.,Hi.X-8.,(J+.5)/7.),Middle+(J%2?24.:-22.),36.);
                if(J%3==1)Fern(Border[K],Foot,52.,56.,9,200+J+K*9,Bottle,Sprout);
                else Posy(Border[K],Foot+Lift(9.),V::UpVector,27.,6,200+J+K*9);
            }
            // Two clipped standards of blossom mark each bed from the street.
            for(double T:{.24,.78})
            {
                const V Foot(FMath::Lerp(Lo.X,Hi.X,T),Middle,34.),Ball0=Foot+Lift(122.);
                Stem(Border[K],Curve({Foot,Foot+V(3,2,50),Foot+V(-1,1,100)},3),4.2,3.2,Bark,8);
                Topiary(Border[K],Ball0,27.);
                Posy(Border[K],Ball0+Lift(17.),V::UpVector,25.,6,220+K);
                for(int J=0;J<3;++J)
                {
                    const V Out=Around(J*2.*Pi/3.+T*4.);
                    Posy(Border[K],Ball0+Out*18.,Out,22.,4,224+J+K*3);
                }
            }
        }

        // A greenstone urn below the great leaf.
        const V Base(420,-520,0);
        Vase(Urn,Base);
        for(int K=0;K<7;++K)
            Leaf(Urn,Base+Lift(86.),Base+Around(K*2.*Pi/7.,58.,122.+(K%2)*20.),(V::UpVector-Around(K*2.*Pi/7.,.6)).GetSafeNormal(),15.,
                K%2?Verdant:Bottle,.55);
        for(int K=0;K<3;++K)
        {
            const V Tip=Base+Around(K*2.1+.4,20.,150.+K*17.),Gaze=(V(.75,0.,.5)+Around(K*2.1+.4,.3)).GetSafeNormal();
            const double Size=K?22.:29.;
            Stem(Urn,Curve({Base+Lift(86.),Base+Around(K*2.1+.4,5.,122.),Tip},3),2.6,1.8,Bottle,Verdant,6);
            Calyx(Urn,Tip,Gaze,Size);
            Blossom(Urn,Tip,Gaze,Size,Bloom(K*2),K*1.1);
        }

        // A barrow of cut flowers on its way to market.
        Dress(Cart,Lane,V(-66,-36,44),V(58,36,52),Honey);
        for(double S:{-1.,1.})
        {
            Dress(Cart,Lane,V(-66,S*36.,50),V(58,S*32.,72),Tint.Accent);
            Dress(Cart,Lane,V(S>0.?54.:-66.,-36,50),V(S>0.?58.:-62.,36,72),Tint.Accent);
            Beam(Cart,Lane.At(V(-60,S*31.,48)),Lane.At(V(-112,S*27.,62)),2.4,2.4,Umber);
            Dress(Cart,Lane,V(-50,S*31.-2.,-4),V(-45,S*31.+2.,46),Umber);
            const V Hub=Lane.At(V(24,S*41.,31)),Axle=Lane.Way(V(0.,S,0.));
            Ring(Cart,Hub,Axle,28.,3.2,Umber,28);
            for(int K=0;K<4;++K)
            {
                const V Spoke=Lane.Way(V(cos(K*Pi*.25),0.,sin(K*Pi*.25)))*27.;
                Wire(Cart,Hub-Spoke,Hub+Spoke,1.8,Honey);
            }
            Boss(Cart,Hub-Axle*2.,Axle,7.,7.,Gilt,14);
        }
        for(int K=0;K<6;++K)
        {
            const V Foot=Lane.At(V(-46.+(K%3)*44.,K<3?-17.:17.,53.));
            Pot(Cart,Foot,14.,24.,K%2?Clay:Tint.Shutter);
            if(K%3==1)Fern(Cart,Foot+Lift(22.),40.,42.,8,240+K,Verdant,Sprout);
            else Posy(Cart,Foot+Lift(28.),V::UpVector,20.,6,240+K);
        }

        // Cold frames. One light is propped open over its seedlings.
        Trim(Frames,V(-130,720,-16),V(190,726,34),Jade);
        Trim(Frames,V(-130,824,-16),V(190,830,50),Jade);
        for(double X:{-130.,184.})Trim(Frames,V(X,726,-16),V(X+6.,824,38),Jade);
        Flag(Frames,-124.,184.,726.,824.,20.,Soil);
        for(int K=0;K<4;++K)
        {
            const double X0=-126.+K*78.,X1=X0+76.,Prop=K==1?44.:0.;
            const V A(X0,722,36.+Prop),B(X1,722,36.+Prop),D(X1,828,52),E(X0,828,52);
            if(K!=1)Sheet(Frames,A,B,D,E,V::UpVector,Aqua,AquaPale);
            Beam(Frames,A,B,2.2,2.2,Honey);
            Beam(Frames,D,E,2.2,2.2,Honey);
            Beam(Frames,A,E,2.2,2.2,Honey);
            Beam(Frames,B,D,2.2,2.2,Honey);
        }
        for(double X:{-42.,22.})Wire(Frames,V(X,726,32),V(X,723,79),1.6,Gilt);
        for(int K=0;K<4;++K)Seedling(Frames,V(-34.+(K%2)*42.,750.+(K/2)*44.,20),24.,K+5);

        // Spare pots under the flight, seen from the passage behind it.
        for(int K=0;K<9;++K)
        {
            const double Size=1.-.09*(K%4);
            const V Foot(462.+(K%3)*41.,440.+(K/3)*68.,-2.);
            // The full-sized ones lead. All are empty but those with a plant or a pot in them.
            Pot(Stock,Foot,19.*Size,40.*Size,K%3==0?Clay:K%3==1?Tint.Accent:JadePale,K%4==0,K%4%3==0);
            if(K%4==1)Pot(Stock,Foot+Lift(30.*Size),17.*Size,34.*Size,Clay,false,true);
            if(K%4==2)Seedling(Stock,Foot+Lift(38.*Size),30.,K+2);
        }

        // Stone tanks with timber lids, fed by a cane pipe from the eaves.
        for(int K=0;K<2;++K)
        {
            const int Id=K?High:Low;
            const double X0=K?-800.:-910.,X1=X0+110.,Top=K?227.:114.;
            Trim(Id,V(X0-4.,426,Top-9.),V(X1+(K?4.:0.),564,Top+.6),Honey);
            for(int J=0;J<4;J+=2)Flag(Id,X0+J*27.5,X0+(J+1)*27.5,428.,562.,Top+1.,Board);
            Trim(Id,V(X0-5.,425,-26),V(X1+(K?5.:0.),565,12),JadeDeep);
            for(double S:{-1.,1.})
            {
                const FBay F(V(0.,S>0.?560.:430.,0.),S*Quarter);
                Carving(Id,F,S>0.?-X1+6.:X0+6.,S>0.?-X0-6.:X1-6.,Top-88.,Top-20.,.5);
                Dress(Id,F,V(-1,S>0.?-X1:X0,Top-98.),V(3,S>0.?-X0:X1,Top-93.),JadePale);
            }
        }
        Carving(Low,FBay(V(-910.,0.,0.),Pi),-554.,-436.,26.,94.,.5);
        Stem(High,Curve({V(-642,540,300),V(-700,536,284),V(-736,533,266),V(-745,532,246),V(-745,532,229)},4),5.5,4.7,Sprout,8);
        Bar(High,V(-745,532,225),V(-745,532,244),2.,Gilt,8);
        Vine(High,Curve({V(-770,566,2),V(-752,568,90),V(-776,567,170),V(-736,566,222),V(-696,562,236)},4),V::RightVector,2.8,12.,3,251);

        // Collecting cases, packed with moss.
        for(int K=0;K<2;++K)
        {
            const double Y0=-20.+K*66.;
            Trim(Crate,V(-794,Y0,-14),V(-686,Y0+64.,6),Umber);
            Trim(Crate,V(-794,Y0,60),V(-686,Y0+64.,68),Umber);
            for(double X:{-794.,-694.})Trim(Crate,V(X,Y0+26.,2),V(X+8.,Y0+38.,86),Tint.Accent);
            Fern(Crate,V(-740.,Y0+32.,82),36.,34.,7,260+K,Verdant,Sprout);
        }
        const V Stand(234,-192,-4);
        Pot(Tub,Stand,24.,56.,Tint.Accent,true);
        Fern(Tub,Stand+Lift(52.),56.,64.,11,271,Bottle,Sprout);
        for(int K=0;K<3;++K)
            Crozier(Tub,Stand+Around(K*2.1,6.,50.),Around(K*2.1+.6),58.+K*9.,3.2,K==1?Tint.Accent:Sprout);

        // The island's own instanced plants close the gaps. They have no
        // bodies and stay off every route.
        const double Wild[][2]={{262.,-742.},{70.,-764.},{-150.,-776.},{-420.,-770.},{-640.,-764.},{-742.,-640.},{-740.,-236.},{-716.,330.},
            {-712.,652.},{-560.,722.},{240.,706.},{410.,708.},{610.,704.},{800.,706.},{944.,664.},{938.,332.},{872.,262.},{874.,-262.},
            {392.,-398.},{540.,-424.},{690.,-410.},{560.,-590.},{-880.,-120.},{-866.,180.}};
        for(int K=0;K<UE_ARRAY_COUNT(Wild);++K)
        {
            const V Spot(Wild[K][0],Wild[K][1],-3.);
            Kit.Site.Canopy.Add(FName(K%3==1?TEXT("Butterbur"):TEXT("Fern")),Kit.At(Spot),K*2.4,.84+.13*(K%4));
            Kit.Site.Canopy.Add(FName(K%2?TEXT("Cyclamen"):TEXT("Caltha")),Kit.At(Spot+Around(K*1.7,36.)),K*1.3,.66+.1*(K%3));
        }
    }

    // Four rooms, four sockets. The hall and the fern house each prove their
    // second door as well.
    void Routes()
    {
        // The hall, straight in from the street, and from the garden side.
        Kit.Chest(V(20,486,0),-Quarter);
        Kit.Walk({V(1620,0,0),V(240,0,0),V(60,0,0),V(20,130,0),V(20,346,0)});
        Kit.Walk({V(-310,1300,0),V(-310,700,0),V(-310,480,0),V(-310,212,0),V(-70,212,0),V(20,346,0)});
        // The fern house, from the jungle, and through the hall.
        Kit.Chest(V(60,-448,0),Pi);
        Kit.Walk({V(-1560,-448,0),V(-624,-448,0),V(-80,-448,0)});
        Kit.Walk({V(1620,0,0),V(240,0,0),V(60,-10,0),V(-210,-60,0),V(-210,-330,0),V(-210,-448,0),V(-80,-448,0)});
        // The patio, up the first flight and in under the deck.
        Kit.Chest(V(-560,300,PatioZ),0.,Patio[2]);
        Kit.Walk({V(1560,510,0),V(880,510,0),V(320,510,PatioZ),V(215,510,PatioZ),V(215,300,PatioZ),V(40,214,PatioZ),
                  V(-172,214,PatioZ),V(-420,300,PatioZ)});
        // The deck, up both flights.
        Kit.Chest(V(-580,-70,DeckZ),0.,Deck[1]);
        Kit.Walk({V(1560,510,0),V(880,510,0),V(320,510,PatioZ),V(110,510,PatioZ),V(-450,510,DeckZ),V(-553,510,DeckZ),
                  V(-553,330,DeckZ),V(-440,150,DeckZ),V(-440,-70,DeckZ)});
    }

    // From the ground up, so that every support exists before its load.
    void Raise()
    {
        Ground();
        Fernery();
        Terrace();
        Loggia();
        Lookout();
        Study();
        Beds();
        Lounge();
        Instruments();
        Garden();
        Routes();
    }
};
}

void Frond(FNightLandscape& Site,FVector Origin,double Yaw,int Edition)
{
    FrondArt::FPavilion(Site,Origin,Yaw,Edition).Raise();
}
}
