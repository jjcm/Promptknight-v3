#include "NightLandscape.h"
#include "NightStructure.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// The Firefly Inn. An old lantern boat was hauled up onto the roof of a swamp
// lodge, and the two have been one tavern ever since.
//
// Plan, in local centimetres. The path arrives from +X. The boat lies along Y
// with its stern at -Y and its bow at +Y.
//
//   ground   kitchen (-Y) and taproom (+Y) under the hull, open ground under the bow
//   360      cabin and side gallery (-Y), billiard terrace amidships, foredeck (+Y)
//   672      the lookout, open towards the terrace and roofed towards the stern
//
// Ways up: the gangway in front, the boat stair behind, and from the terrace a
// third flight to the lookout. All three are open to the sky.
//
// What carries what:
//   log walls, mast step, piles > deck > cabin walls > lookout > posts > roof
//   deck > hull sides, bulwarks, mast        piles > bow > stem > curl > great jar
//
// Panels, supports, sockets and walks are the same for all editions, and so is every
// collider below the roof. The boards of the roof follow its shape. None of it ever
// depends on whether this process can draw. Only ornament does.
namespace ShoalArt
{
namespace FireflyInnArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Circle=UE_DOUBLE_TWO_PI;
// Finished decks, the thickness of both, and the heads of the ground floor doors.
// The lowest plank of the hull is at the same height as those.
constexpr double DeckZ=360.,LookZ=672.,SlabZ=24.,HeadZ=262.;
// The boat: centreline, half width of the deck, transom, where the bow begins to
// close, and the stem. The mast stands on the line between four deck panels.
constexpr double KeelX=-80.,Breadth=400.,SternY=-760.,ShoulderY=560.,StemY=1200.,MastY=180.;

const Paint LogWood[]={Paint(0xb9794a,.76f),Paint(0xa7683f,.76f),Paint(0xc88b56,.76f)},LogEnd(0xefcd95,.82f);
// Where a log was sawn off. It is a hair warmer than LogEnd, which passes for lime. The mason takes
// this one for timber, and gives it the rings of a tree.
const Paint Sawn(0xefc994,.82f);
const Paint DeckWood[]={Paint(0xcf9d68,.74f),Paint(0xbd8b59,.74f),Paint(0xddb27b,.74f)};
const Paint PitchWood(0x4b3547,.7f),Umber(0x7d5140,.74f),Cream(0xf8e7c3,.7f),Hemp(0xefd6a2,.88f),Coal(0x382f45,.62f);
const Paint Brass(0xe9a744,.33f,.52f,.1f),BrassPale(0xffd98e,.28f,.46f,.2f),BrassOld(0x5fa98e,.52f,.3f,.05f);
const Paint MossDeep(0x4c8a40,.93f),MossMid(0x82b542,.93f),MossPale(0xbad95e,.93f,0.f,.05f);
const Paint JadeDeep(0x0f8064,.22f,.05f,.4f),JadeMid(0x34d79f,.2f,.05f,.85f),JadePale(0xbaffd9,.2f,.03f,1.15f);
const Paint Spark(0xf4ff8c,.3f,0.f,2.4f),Amber(0xffb550,.34f,.05f,.95f),Ember(0xff7731,.4f,.05f,1.35f);
const Paint Stone[]={Paint(0x9188aa,.9f),Paint(0xa99ebf,.9f),Paint(0x786e96,.9f)};
const Paint Coral(0xf4694d,.76f),Plaid(0xa93b58,.9f),Linen(0xfff3da,.86f);
// Paper of the small lights on a string.
const Paint Glowing[]={Paint(0xffb04a,.4f,0.f,1.5f),Paint(0x84ffc6,.4f,0.f,1.3f),Paint(0xff8460,.4f,0.f,1.35f)};

// The parts of the look that differ from one plot to the next.
struct FDress
{
    Paint Hull[3],Stripe,Wall,Batten,Roof[3],Cloth,Felt;
    uint32 Wick;
};
static const FDress& Dressing(int Which)
{
    static const FDress Set[]=
    {
        // Jade boat, cream stripe, mossy gable and a round jar.
        {{Paint(0x2f907a,.7f),Paint(0x277c6b,.7f),Paint(0x3ea58a,.7f)},Paint(0xfbeac4,.62f),Paint(0xf2dcae,.8f),Paint(0xd98a4e,.72f),
         {Paint(0x6f9f3e,.86f),Paint(0x86b548,.86f),Paint(0x5a883d,.86f)},Paint(0xf26a4e,.8f),Paint(0x2ba377,.95f),0xff8a35},
        // Heron blue, coral stripe, an upturned skiff for a roof and a tall bottle.
        {{Paint(0x2d71a0,.7f),Paint(0x27628d,.7f),Paint(0x3c89b5,.7f)},Paint(0xf77d5e,.62f),Paint(0xd5ebcf,.8f),Paint(0x4f9f97,.72f),
         {Paint(0xdb6c4b,.78f),Paint(0xc65a41,.78f),Paint(0xe88460,.78f)},Paint(0xf8bf48,.8f),Paint(0xc8455a,.95f),0xff9a3c},
        // Copper red, pale jade stripe, a hipped teal roof and a gourd.
        {{Paint(0xc4623f,.7f),Paint(0xb05437,.7f),Paint(0xd6784c,.7f)},Paint(0x9be8c4,.62f),Paint(0xfbe3c0,.8f),Paint(0x8a4a62,.72f),
         {Paint(0x24858b,.8f),Paint(0x2f9c9c,.8f),Paint(0x1d6d7a,.8f)},Paint(0xe5598b,.8f),Paint(0x3d6fb4,.95f),0xff7a4a}
    };
    return Set[Which];
}

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
// Index 0 is the -Y or the back side, and index 1 the +Y or the front side.
static double Way(int K){return K?1.:-1.;}
// The same number from 0 to 1 for the same K. For ornament only.
static double Grain(int K)
{
    const double Turned=sin(K*12.9898+4.1)*43758.5453;
    return Turned-FMath::FloorToDouble(Turned);
}
static Paint Mixed(const Paint& A,const Paint& B,double T)
{
    const float U=float(FMath::Clamp(T,0.,1.));
    return Paint(FMath::Lerp(A.Color,B.Color,U),FMath::Lerp(A.Rough,B.Rough,U),FMath::Lerp(A.Metal,B.Metal,U));
}
static Paint Tinted(Paint Tone,double Gain)
{
    const float G=float(Gain);
    Tone.Color=FLinearColor(Tone.Color.R*G,Tone.Color.G*G,Tone.Color.B*G,Tone.Color.A);
    return Tone;
}

// ---- Lines of the boat ----------------------------------------------------
// How far the bow has closed, from none at the shoulder to all of it at the stem.
static double Closing(double Y){return FMath::Clamp((Y-ShoulderY)/(StemY-ShoulderY),0.,1.);}
static double HalfAt(double Y)
{
    const double T=Closing(Y);
    return Breadth*FMath::Pow(1.-T*T,.9);
}
static double SoleAt(double Y)
{
    const double T=Closing(Y);
    return HeadZ+120.*T*T;
}
static double SheerAt(double Y)
{
    const double Aft=FMath::Clamp((-200.-Y)/560.,0.,1.);
    return DeckZ+62.+110.*FMath::Pow(Closing(Y),1.8)+26.*Aft*Aft;
}
// A point on the planking. Side is -1 at the back and 1 in front. W climbs from
// the flat sole at 0 to the top of the bulwark at 1, and the deck lies near .6.
static V HullAt(double Side,double Y,double W)
{
    const double Flare=1.03-.185*FMath::Pow(FMath::Max(0.,1.-W),2.2);
    return V(KeelX+Side*HalfAt(Y)*Flare,Y,FMath::Lerp(SoleAt(Y),SheerAt(Y),W));
}
// The stem runs on into the curled head of a fern, which holds the great jar over
// the foredeck. T goes from the foot of the stem to the heart of the curl.
static V CurlAt(double T)
{
    static constexpr double Line[][2]={{1128,350},{1196,446},{1246,574},{1281,722},{1291,872},{1262,1010},{1187,1106},{1088,1132},
        {1004,1086},{968,1000},{994,922},{1060,902},{1112,946},{1104,1004},{1064,1016}};
    constexpr int Last=UE_ARRAY_COUNT(Line)-1;
    const double S=FMath::Clamp(T,0.,1.)*Last;
    const int J=FMath::Min(Last-1,FMath::FloorToInt32(S));
    const double U=S-J;
    auto Bend=[&](int Axis)
    {
        const double P0=Line[FMath::Max(0,J-1)][Axis],P1=Line[J][Axis],P2=Line[J+1][Axis],P3=Line[FMath::Min(Last,J+2)][Axis];
        return .5*(2.*P1+(P2-P0)*U+(2.*P0-5.*P1+4.*P2-P3)*U*U+(3.*P1-P0-3.*P2+P3)*U*U*U);
    };
    return V(KeelX,Bend(0),Bend(1));
}
// The stem and the curl are two panels, joined here.
constexpr double Joint=.3;
static double CurlGirth(double T){return FMath::Lerp(37.,11.,FMath::Pow(FMath::Clamp(T,0.,1.),.8));}

// A point on a line of straight stretches from mark to mark. T goes from 0 at the first to 1 at
// the last. A Tube with as many cuts as there are stretches has a row at every mark.
static V Through(TConstArrayView<V> Marks,double T)
{
    const double S=FMath::Clamp(T,0.,1.)*(Marks.Num()-1);
    const int J=FMath::Min(Marks.Num()-2,FMath::FloorToInt32(S));
    return FMath::Lerp(Marks[J],Marks[J+1],S-J);
}

// The outline of the jar on the sign, radius and height, for each edition.
static constexpr double JarLine[3][8][2]=
{
    {{.66,0.},{.9,.04},{1.,.15},{1.,.47},{.93,.63},{.7,.76},{.6,.81},{.6,.86}},
    {{.7,0.},{.86,.03},{.92,.12},{.95,.38},{.86,.54},{.58,.68},{.5,.76},{.5,.86}},
    {{.6,0.},{.9,.07},{1.,.22},{.88,.39},{.62,.51},{.74,.64},{.7,.76},{.5,.86}}
};
// Its radius at any height, both as a share of the whole. Blown glass has no corners, so this
// is a smooth curve through the marks.
static double JarGirth(int Kind,double Rise)
{
    const auto& Line=JarLine[Kind];
    const double Z=FMath::Clamp(Rise,0.,Line[7][1]);
    int K=1;
    while(K<7 && Z>Line[K][1])++K;
    const double Span=Line[K][1]-Line[K-1][1],T=(Z-Line[K-1][1])/Span;
    auto Slope=[&](int J)
    {
        const int Under=FMath::Max(J-1,0),Over=FMath::Min(J+1,7);
        return Span*(Line[Over][0]-Line[Under][0])/(Line[Over][1]-Line[Under][1]);
    };
    const double Step=Line[K][0]-Line[K-1][0],In=Slope(K-1),Away=Slope(K);
    return Line[K-1][0]+T*(In+T*(3.*Step-2.*In-Away+T*(In+Away-2.*Step)));
}

// A face of the building. X points out of it, Y runs along it and Z is up.
struct FFace
{
    V Base;
    FQuat Turn;
    FFace(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    FFace(V In,FQuat Facing):Base(In),Turn(Facing){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
};
// One ring of a turned body: radius, height and paint. Lit tips its light up, or down below zero,
// so that a flat band can pass for a round one.
struct FRing
{
    double R,Z;
    Paint Tone;
    double Lit=0.;
};
// One corner in the section of a moulding: how far out and up it lies, and the way it is lit.
struct FEdge
{
    double Out,Up,LitOut,LitUp;
};
// The painted rail on top of the bulwark is crowned and rounded over on both sides. The board
// along the eaves is fuller on the side that sheds the rain. The rail that takes the knocks at the
// level of the deck is half round, and its back lies on the planks.
static constexpr FEdge Coping[]={{-10.4,-5.,-.5,-.87},{-12.,-2.2,-1.,0.},{-11.,2.8,-.85,.53},{-5.6,5.7,-.2,.98},
    {5.6,5.7,.2,.98},{11.,2.8,.85,.53},{12.,-2.2,1.,0.},{10.4,-5.,.5,-.87}};
static constexpr FEdge Fascia[]={{-4.6,-6.4,-.5,-.87},{-5.2,4.6,-.9,.44},{-.6,7.,0.,1.},{4.4,5.,.72,.7},{5.8,-.4,1.,-.1},{3.8,-6.4,.5,-.87}};
static constexpr FEdge Rubbing[]={{-6.,6.6,0.,1.},{1.2,7.5,.25,.97},{5.,4.8,.8,.6},{6.4,0.,1.,0.},{5.,-4.8,.8,-.6},{1.2,-7.5,.25,-.97},{-6.,-6.6,0.,-1.}};

// A smooth skin over rows of points in the world, Across to a row. It shows the side that looks
// along Toward. A row may draw together in a point.
static void Hide(Reef::FReefMesh& Mesh,TConstArrayView<V> Grid,int Across,const Paint& Tone,V Toward)
{
    const int Rows=Grid.Num()/Across,First=Mesh.P.Num(),Start=Mesh.I.Num();
    V Sum=V::ZeroVector;
    for(const V& At:Grid)Mesh.Vertex(At,V::ZeroVector,Tone);
    auto Sew=[&](int A,int B,int D)
    {
        const V Area=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        if(Area.SizeSquared()<1.e-4)return;
        for(const int K:{A,B,D})Mesh.N[K]+=Area;
        Sum+=Area;
        Mesh.Tri(A,B,D);
    };
    for(int J=1;J<Rows;++J)for(int K=1;K<Across;++K)
    {
        const int Here=First+J*Across+K,Below=Here-Across;
        Sew(Below-1,Here,Here-1);
        Sew(Below-1,Below,Here);
    }
    // The corners of a point share one light.
    const int Tip=Mesh.P.Num()-Across;
    if(Mesh.P[Tip].Equals(Mesh.P[Tip+1],.001))
    {
        V Whole=V::ZeroVector;
        for(int K=0;K<Across;++K)Whole+=Mesh.N[Tip+K];
        for(int K=0;K<Across;++K)Mesh.N[Tip+K]=Whole;
    }
    const bool Turned=(Sum|Toward)<0.;
    for(int K=First;K<Mesh.N.Num();++K)Mesh.N[K]=Mesh.N[K].GetSafeNormal()*(Turned?-1.:1.);
    if(Turned)for(int K=Start;K+2<Mesh.I.Num();K+=3)Swap(Mesh.I[K+1],Mesh.I[K+2]);
}

struct FInn
{
    FNightBuild Kit;
    // Whether this process can draw. No panel, collider, support, socket or walk reads it.
    const bool Ornate;
    // The edition. It chooses paint and ornament, and the shape of the roof with its colliders.
    const int Which;
    const FDress& Wear;

    FInn(FNightLandscape& Site,V Origin,double Yaw,int Edition)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Which((Edition%3+3)%3),Wear(Dressing(Which)){}

    // ---- Structure ------------------------------------------------------
    // Corners may arrive mirrored, so extents are always absolute.
    void Mass(int Id,V Lo,V Hi,const Paint& Tone)
    {
        Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Bulk(int Id,V Lo,V Hi)
    {
        Kit.Block(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs());
    }
    void Rest(int Id,std::initializer_list<int> Supports)
    {
        for(const int Under:Supports)Kit.RestOn(Id,Under);
    }
    // The body of a skin with four corners. It lies behind the side that looks along
    // (B-A)^(D-A). The bot chart takes a box's own Z for its height, so that axis
    // always stays within 45 degrees of upright.
    void Slat(int Id,V A,V B,V C,V D,double Thick)
    {
        const V Mid=(A+B+C+D)*.25,Along=((B-A)+(C-D))*.5,Climb=((D-A)+(C-B))*.5;
        const V Out=(Along^Climb).GetSafeNormal();
        const bool Level=FMath::Abs(Out.Z)>.70711;
        const V Raised=Level?Out:Climb;
        const FQuat Lie=FRotationMatrix::MakeFromZX(Raised.Z<0.?-Raised:Raised,Along).ToQuat();
        const double Long=Along.Size()*.5,Tall=Climb.Size()*.5,Half=Thick*.5;
        Kit.Block(Id,Mid-Out*Half,Level?V(Long,Tall,Half):V(Long,Half,Tall),Lie);
    }
    // The body of one straight length of something bent.
    void Chord(int Id,V From,V To,double Half)
    {
        const V Along=To-From;
        const bool Steep=FMath::Abs(Along.Z)>.70711*Along.Size();
        const FQuat Lie=(Steep?FRotationMatrix::MakeFromZX(Along.Z>0.?Along:-Along,V::ForwardVector)
                              :FRotationMatrix::MakeFromXZ(Along,V::UpVector)).ToQuat();
        const double Long=Along.Size()*.5;
        Kit.Block(Id,(From+To)*.5,Steep?V(Half,Half,Long):V(Long,Half,Half),Lie);
    }

    // ---- Ornament -------------------------------------------------------
    void Trim(int Id,V Lo,V Hi,const Paint& Tone)
    {
        if(Ornate)Kit.Box(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Trim(int Id,const FFace& F,V Lo,V Hi,const Paint& Tone,FQuat Lean=FQuat::Identity)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn*Lean);
    }
    void Pole(int Id,V From,V To,double R,const Paint& Tone,int Sides=6)
    {
        if(Ornate)Kit.Rod(Id,From,To,R,Tone,Sides);
    }
    void Ball(int Id,V At,V Size,const Paint& Tone,int Steps=8,FQuat Lean=FQuat::Identity)
    {
        if(Ornate)Kit.Art(Id).Globe(Kit.At(At),Size,Tone,Steps,Kit.Turn(Lean));
    }
    // Turns a lathe to face out of a wall. Angle zero lies along the wall.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}
    void Disc(int Id,const FFace& F,V At,double Lo,double Hi,double R0,double R1,const Paint& Tone,int Steps,double From=0.,double To=Circle)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(F.At(At)),Lo,Hi,R0,R1,Tone,Steps,From,To,Kit.Turn(F.Turn*Outward()));
    }
    void Ring(int Id,const FFace& F,V At,double R,double Gauge,const Paint& Tone,int Steps,int Cross,double From=0.,double To=Circle)
    {
        if(Ornate)Kit.Art(Id).Hoop(Kit.At(F.At(At)),R,Gauge,Tone,Steps,Cross,Kit.Turn(F.Turn*Outward()),From,To);
    }
    void Hoop(int Id,V At,double R,double Gauge,const Paint& Tone,int Steps,int Cross=5,FQuat Lean=FQuat::Identity)
    {
        if(Ornate)Kit.Art(Id).Hoop(Kit.At(At),R,Gauge,Tone,Steps,Cross,Kit.Turn(Lean));
    }
    // A flat leaf that looks along (B-A)^(D-A).
    void Leaf(int Id,V A,V B,V D,V E,const Paint& Tone)
    {
        if(Ornate)Kit.Art(Id).Quad(Kit.At(A),Kit.At(B),Kit.At(D),Kit.At(E),Tone);
    }
    // A pointed scrap that faces Out, whichever way round its corners come.
    void Spur(int Id,V A,V B,V Tip,V Out,const Paint& Tone)
    {
        if(!Ornate)return;
        V Normal=((B-A)^(Tip-A)).GetSafeNormal();
        if((Normal|Out)<0.)
        {
            Swap(A,B);
            Normal=-Normal;
        }
        auto& Mesh=Kit.Art(Id);
        const V Facing=Kit.Turn().RotateVector(Normal);
        const int First=Mesh.P.Num();
        Mesh.Vertex(Kit.At(A),Facing,Tone);
        Mesh.Vertex(Kit.At(B),Facing,Tone);
        Mesh.Vertex(Kit.At(Tip),Facing,Tone);
        Mesh.Tri(First,First+2,First+1);
    }
    // A pole with both ends let into something, so it needs none of its own.
    void Stay(int Id,V From,V To,double R,const Paint& Tone,int Sides=6)
    {
        if(!Ornate)return;
        const V Run=Kit.Turn().RotateVector(To-From);
        Kit.Art(Id).Lathe(Kit.At(From),0.,Run.Size(),R,R,Tone,Sides,0.,Circle,FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal()));
    }
    // A leaf or a wing with a body to it. Half is half its breadth at the root and where it is
    // fullest, which is Full of the way to the tip, and Bow is how far its middle is bent. Both
    // faces rise to a spine and meet in the outline. With Look it only has the face on that side.
    void Blade(int Id,V Root,V Tip,V Edge,FVector2D Half,double Full,V Bow,const Paint& Tone,V Look=V::ZeroVector)
    {
        if(!Ornate)return;
        const V Run=(Tip-Root).GetSafeNormal(),Across=(Edge-Run*(Edge|Run)).GetSafeNormal(),Face=Run^Across;
        const double Cuts[]={0.,Full,Full+.68*(1.-Full),1.},Broad[]={Half.X,Half.Y,.73*Half.Y,0.};
        for(const double S:{-1.,1.})
        {
            if((Look|Face)*S<0.)continue;
            TArray<V,TInlineAllocator<12>> Grid;
            for(int J=0;J<4;++J)for(int K=-1;K<=1;++K)
                Grid.Add(Kit.At(FMath::Lerp(Root,Tip,Cuts[J])+Bow*(4.*Cuts[J]*(1.-Cuts[J]))+Across*(K*Broad[J])+Face*(K?0.:S*.2*Broad[J])));
            Hide(Kit.Art(Id),Grid,3,Tone,Kit.Turn().RotateVector(Face*S));
        }
    }
    // A moulding: its section, listed clockwise as seen from the start, drawn along a line that
    // never stands on end. Out is to the right of the line, or to the left where Side is -1. Light
    // runs on round it and along it. Shut has a bit for each end that is closed.
    void Moulding(int Id,int Count,TConstArrayView<FEdge> Shape,bool Round,double Side,const Paint& Tone,TFunctionRef<V(double)> Path,int Shut)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn();
        const int Wide=Shape.Num(),First=Mesh.P.Num();
        const bool Right=Side>0.;
        auto Onward=[&](double U){return (Path(U+.004)-Path(U-.004)).GetSafeNormal();};
        for(int J=0;J<=Count;++J)
        {
            const double U=double(J)/Count;
            const V Here=Path(U),Ahead=Onward(U),Aside=(Ahead^V::UpVector).GetSafeNormal(),Rise=Aside^Ahead;
            for(const FEdge& Each:Shape)
                Mesh.Vertex(Kit.At(Here+Aside*(Side*Each.Out)+Rise*Each.Up),
                            Pose.RotateVector((Aside*(Side*Each.LitOut)+Rise*Each.LitUp).GetSafeNormal()),Tone);
            for(int K=0;J && K<(Round?Wide:Wide-1);++K)
            {
                const int This=First+J*Wide+K,Next=First+J*Wide+(K+1)%Wide,Prior=This-Wide,Beyond=Next-Wide;
                Mesh.Tri(Prior,Right?Next:Beyond,Right?Beyond:Next);
                Mesh.Tri(Prior,Right?This:Next,Right?Next:This);
            }
        }
        for(const int Far:{0,1})
        {
            if(!((Shut>>Far)&1))continue;
            const V Out=Pose.RotateVector(Onward(Far)*(Far?1.:-1.));
            const int Row=First+Far*Count*Wide,Cap=Mesh.P.Num();
            for(int K=0;K<Wide;++K)
            {
                const V Corner=Mesh.P[Row+K];
                Mesh.Vertex(Corner,Out,Tone);
            }
            const int Flip=Right==(Far==1)?1:0;
            for(int K=1;K+1<Wide;++K)Mesh.Tri(Cap,Cap+K+Flip,Cap+K+1-Flip);
        }
    }
    // A stuffed cushion between two corners, round at the sides and full on top.
    void Pad(int Id,V Lo,V Hi,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr int Around=12;
        const V Mid=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs();
        const double Tall=2.*Half.Z,Nook=FMath::Min(.3*FMath::Min(Half.X,Half.Y),1.6*Tall);
        const double Swell[]={-.3*Tall,.08*Tall,-.5*Tall},Level[]={-.5*Tall,0.,.42*Tall},Lean[]={-.5,.1,1.7};
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn();
        const int First=Mesh.P.Num();
        for(int J=0;J<3;++J)for(int K=0;K<Around;++K)
        {
            const int Corner=K/3;
            const V Out=Compass((Corner+.5*(K%3))*Circle*.25);
            const V Bend(((Corner==0 || Corner==3)?1.:-1.)*(Half.X-Nook),(Corner<2?1.:-1.)*(Half.Y-Nook),Level[J]);
            Mesh.Vertex(Kit.At(Mid+Bend+Out*(Nook+Swell[J])),Pose.RotateVector((Out+Lift(Lean[J])).GetSafeNormal()),Tone);
            if(!J)continue;
            const int Here=First+J*Around+K,Next=First+J*Around+(K+1)%Around;
            Mesh.Tri(Here-Around,Next,Next-Around);
            Mesh.Tri(Here-Around,Here,Next);
        }
        const int Top=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Mid+Lift(.62*Tall)),V::UpVector,Tone);
        for(int K=0;K<Around;++K)Mesh.Tri(Top-Around+K,Top,Top-Around+(K+1)%Around);
    }
    // A turned body whose shading runs on from ring to ring. A ring that is given
    // twice makes a hard edge, and one without a radius is the middle of a face.
    void Vase(int Id,V Foot,const FRing* Rings,int Rows,int Steps,FQuat Lean=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Foot);
        const FQuat Pose=Kit.Turn(Lean);
        const V Up=Pose.GetAxisZ();
        const int First=Mesh.P.Num(),Wide=Steps+1;
        auto Same=[&](int A,int B){return FMath::Abs(Rings[A].R-Rings[B].R)+FMath::Abs(Rings[A].Z-Rings[B].Z)<.01;};
        for(int J=0;J<Rows;++J)
        {
            const int Under=J>0 && !Same(J-1,J)?J-1:J,Over=J+1<Rows && !Same(J,J+1)?J+1:J;
            const double Rise=Rings[Over].Z-Rings[Under].Z,Close=Rings[Under].R-Rings[Over].R;
            const bool Middle=Rings[J].R<=0.;
            for(int K=0;K<=Steps;++K)
            {
                const V Out=Pose.RotateVector(Compass(K*Circle/Steps));
                const V Facing=Middle?Up*(J?1.:-1.):((Out*Rise+Up*Close).GetSafeNormal()+Up*Rings[J].Lit).GetSafeNormal();
                Mesh.Vertex(Base+Out*Rings[J].R+Up*Rings[J].Z,Facing,Rings[J].Tone);
                if(!J || !K || Same(J-1,J))continue;
                const int Here=First+J*Wide+K,Below=Here-Wide;
                if(Rings[J-1].R>0.)Mesh.Tri(Below-1,Here,Below);
                if(Rings[J].R>0.)Mesh.Tri(Below-1,Here-1,Here);
            }
        }
    }
    void Vase(int Id,V Foot,std::initializer_list<FRing> Rings,int Steps,FQuat Lean=FQuat::Identity)
    {
        Vase(Id,Foot,Rings.begin(),int(Rings.size()),Steps,Lean);
    }
    // A turned ball on top of a post, darkest where it is let in. Its foot goes into the post and is
    // not made.
    void Knob(int Id,V At,double R,const Paint& Tone,int Steps=10,FQuat Lean=FQuat::Identity)
    {
        Vase(Id,At,{{.44*R,-.9*R,Tinted(Tone,.62)},{.91*R,-.42*R,Tinted(Tone,.9)},{.97*R,.25*R,Tone},{.6*R,.8*R,Tone},{0.,R,Tone}},Steps,Lean);
    }
    // The domed head of a bolt, in a board that faces the street.
    void Stud(int Id,V At)
    {
        Vase(Id,At,{{5.2,-.3,Tinted(Brass,.66)},{4.2,2.2,Brass},{0.,3.4,BrassPale}},10,FQuat(V::RightVector,Circle*.25));
    }
    // One soft skin over a grid of points, lit as a whole. It looks along column x row, so columns
    // run anticlockwise round a body while rows climb it. A row drawn together into a point takes a
    // single corner.
    template<class FShape,class FCoat>
    void Soft(int Id,int Rows,int Cols,bool Round,const FShape& Shape,const FCoat& Coat)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Around=Round?Cols:Cols+1,First=Mesh.P.Num();
        TArray<FIntPoint,TInlineAllocator<16>> Lines;    // the first corner of a row, and its stride
        for(int J=0;J<=Rows;++J)
        {
            const V Heart=Shape(J,0);
            const bool Drawn=Heart.Equals(Shape(J,Around/2),.001) && Heart.Equals(Shape(J,Around-1),.001);
            Lines.Emplace(Mesh.P.Num(),Drawn?0:1);
            for(int K=0;K<(Drawn?1:Around);++K)Mesh.Vertex(Kit.At(Shape(J,K)),V::ZeroVector,Coat(J,K));
        }
        auto Place=[&](int J,int K){return Lines[J].X+Lines[J].Y*(K%Around);};
        // A corner leans with the faces around it, and the broad ones count for most.
        auto Cell=[&](int A,int B,int D)
        {
            if(A==B || B==D || D==A)return;
            const V Area=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
            for(const int K:{A,B,D})Mesh.N[K]+=Area;
            Mesh.Tri(A,B,D);
        };
        for(int J=0;J<Rows;++J)for(int K=0;K<Cols;++K)
        {
            const int A=Place(J,K),B=Place(J,K+1),D=Place(J+1,K+1),E=Place(J+1,K);
            Cell(A,D,B);
            Cell(A,E,D);
        }
        for(int K=First;K<Mesh.P.Num();++K)Mesh.N[K]=Mesh.N[K].GetSafeNormal(1.e-12,V::UpVector);
    }
    // Something that grew. Its rings run from the foot to the head as in a Vase, and furrows draw
    // its side in by a share of Deep. Each lobe between two of them is three steps wide.
    void Grown(int Id,V Foot,std::initializer_list<FRing> Rings,int Lobes,double Deep,double Spin=0.)
    {
        const FRing* Row=Rings.begin();
        Soft(Id,int(Rings.size())-1,3*Lobes,true,[&](int J,int K)
        {
            return Foot+Compass(Spin+K*Circle/(3.*Lobes))*(Row[J].R*(K%3?1.:1.-Deep))+Lift(Row[J].Z);
        },[&](int J,int K){return Tinted(Row[J].Tone,K%3?1.04:.78);});
    }
    // A round bar of changing girth along any line from 0 to 1. Shut has a bit for each end that
    // is rounded off.
    void Tube(int Id,int Count,int Sides,TFunctionRef<V(double)> Path,TFunctionRef<double(double)> Girth,TFunctionRef<Paint(double)> Coat,int Shut=0)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn();
        const int First=Mesh.P.Num();
        V Ahead=(Path(1./Count)-Path(0.)).GetSafeNormal();
        V Across=(Ahead^(FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
        for(int J=0;J<=Count;++J)
        {
            const double T=double(J)/Count,Near=FMath::Max(0.,T-.5/Count),Far=FMath::Min(1.,T+.5/Count);
            const V Reach=Path(Far)-Path(Near),Onward=Reach.GetSafeNormal(),Heart=Path(T);
            Across=FQuat::FindBetweenNormals(Ahead,Onward).RotateVector(Across);
            Ahead=Onward;
            const V Beside=Ahead^Across;
            const double R=Girth(T),Swell=(Girth(Far)-Girth(Near))/FMath::Max(1.,Reach.Size());
            const Paint Tone=Coat(T);
            for(int K=0;K<Sides;++K)
            {
                const double A=K*Circle/Sides;
                const V Out=Across*cos(A)+Beside*sin(A);
                Mesh.Vertex(Kit.At(Heart+Out*R),Pose.RotateVector((Out-Ahead*Swell).GetSafeNormal()),Tone);
                if(!J)continue;
                const int Prior=First+(J-1)*Sides,Next=(K+1)%Sides;
                Mesh.Tri(Prior+K,Prior+Sides+Next,Prior+Next);
                Mesh.Tri(Prior+K,Prior+Sides+K,Prior+Sides+Next);
            }
        }
        for(const int Far:{0,1})
        {
            if(!((Shut>>Far)&1))continue;
            const V Out=(Far?Path(1.)-Path(1.-.5/Count):Path(0.)-Path(.5/Count)).GetSafeNormal();
            const int Nub=Mesh.P.Num(),Rim=First+Far*Count*Sides;
            Mesh.Vertex(Kit.At(Path(Far)+Out*(.45*Girth(Far))),Pose.RotateVector(Out),Coat(Far));
            for(int K=0;K<Sides;++K)
            {
                const int Next=(K+1)%Sides;
                Mesh.Tri(Nub,Rim+(Far?Next:K),Rim+(Far?K:Next));
            }
        }
    }
    // Turns of rope or a band of brass around a post. Only the side that shows is made.
    void Lashing(int Id,V Foot,double R,double Gauge,int Turns,const Paint& Tone,int Steps=10)
    {
        if(!Ornate)return;
        TArray<FRing,TInlineAllocator<12>> Rings;
        Rings.Add(FRing{R,0.,Tone});
        for(int J=0;J<Turns;++J)
        {
            Rings.Add(FRing{R+Gauge*1.5,(2.*J+1.)*Gauge,Tone});
            Rings.Add(FRing{J+1<Turns?R+Gauge*.35:R,(2.*J+2.)*Gauge,Tone});
        }
        Vase(Id,Foot,Rings.GetData(),Rings.Num(),Steps);
    }
    // A cord with some slack in it.
    void Rope(int Id,V From,V To,double Sag,double R,const Paint& Tone,int Count=4,int Sides=4)
    {
        Tube(Id,Count,Sides,[&](double T){return FMath::Lerp(From,To,T)-Lift(4.*Sag*T*(1.-T));},
            [&](double){return R;},[&](double){return Tone;});
    }
    // A curved surface through Where(U,W). Cells keep their own corners, so colours
    // meet in a clean edge while the shading stays smooth. It faces the side from
    // which W runs to the left when U runs up. Roll leans the light at the foot of each
    // rank down and at its head a little up, as on a board whose edges have been rounded.
    void Sheet(int Id,int Ranks,int Lanes,TFunctionRef<V(double,double)> Where,TFunctionRef<Paint(int,int)> Tint,double Roll=0.)
    {
        if(!Ornate)return;
        constexpr double Hair=.002;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn();
        for(int Row=0;Row<Ranks;++Row)for(int Lane=0;Lane<Lanes;++Lane)
        {
            const double U[]={double(Row)/Ranks,(Row+1.)/Ranks},W[]={double(Lane)/Lanes,(Lane+1.)/Lanes};
            const Paint Coat=Tint(Row,Lane);
            const int First=Mesh.P.Num();
            for(int Corner=0;Corner<4;++Corner)
            {
                const double A=U[Corner/2],B=W[Corner==1 || Corner==2?1:0];
                const V Climb=Where(A+Hair,B)-Where(A-Hair,B),Across=Where(A,B+Hair)-Where(A,B-Hair);
                const V Lean=Climb.GetSafeNormal()*(Corner<2?-Roll:.35*Roll);
                Mesh.Vertex(Kit.At(Where(A,B)),Pose.RotateVector(((Across^Climb).GetSafeNormal()+Lean).GetSafeNormal()),Coat);
            }
            Mesh.Tri(First,First+2,First+1);
            Mesh.Tri(First,First+3,First+2);
        }
    }
    // Square timber bent along a line that never stands on end.
    void Rail(int Id,int Count,double Wide,double Deep,const Paint& Tone,TFunctionRef<V(double)> Path)
    {
        static constexpr double Edge[][2]={{-1.,1.},{1.,1.},{1.,-1.},{-1.,-1.}};
        for(int Face=0;Face<4;++Face)
            Sheet(Id,Count,1,[&](double U,double W)
            {
                const V Ahead=(Path(U+.004)-Path(U-.004)).GetSafeNormal();
                const V Aside=(Ahead^V::UpVector).GetSafeNormal();
                const double A=FMath::Lerp(Edge[Face][0],Edge[(Face+1)%4][0],W),B=FMath::Lerp(Edge[Face][1],Edge[(Face+1)%4][1],W);
                return Path(U)+Aside*(A*Wide)+(Aside^Ahead)*(B*Deep);
            },[&](int,int){return Tone;});
    }
    // A bracket sawn out of timber that grew bent. It is Half thick to either side of a plane that
    // Across leaves at a right angle, and its edges follow Back and Front from 0 to 1. Each face is
    // one piece, so the grain runs straight through it, the way a saw leaves it. The back edge is
    // only made where it is Open to view, and both ends have to be let into something.
    void Crook(int Id,int Count,V Across,double Half,TFunctionRef<V(double)> Back,TFunctionRef<V(double)> Front,const Paint& Tone,bool Open)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn();
        auto Sew=[&](int A,int B,int D)
        {
            const V Area=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
            const bool Turned=(Area|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))<0.;
            Mesh.Tri(A,Turned?D:B,Turned?B:D);
        };
        // Two faces, then the front edge and the back one.
        for(int Strip=0;Strip<(Open?4:3);++Strip)
        {
            const int First=Mesh.P.Num();
            for(int J=0;J<=Count;++J)
            {
                const double T=double(J)/Count;
                const V Near=Back(T),Far=Front(T);
                V A=Near,B=Far,Out=Across*(Strip?1.:-1.);
                if(Strip<2)
                {
                    A+=Out*Half;
                    B+=Out*Half;
                }
                else
                {
                    const auto& Line=Strip==2?Front:Back;
                    Out=((Line(T+.01)-Line(T-.01))^Across).GetSafeNormal();
                    if((Out|(Strip==2?Far-Near:Near-Far))<0.)Out=-Out;
                    A=Line(T)-Across*Half;
                    B=Line(T)+Across*Half;
                }
                const V Facing=Pose.RotateVector(Out);
                Mesh.Vertex(Kit.At(A),Facing,Tone);
                Mesh.Vertex(Kit.At(B),Facing,Tone);
                if(!J)continue;
                const int Here=First+2*J;
                Sew(Here-2,Here-1,Here+1);
                Sew(Here-2,Here+1,Here);
            }
        }
    }
    // The same as Mass and Bulk, for things that stand at an angle.
    void Mass(int Id,const FFace& F,V Lo,V Hi,const Paint& Tone)
    {
        Kit.Solid(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }
    void Bulk(int Id,const FFace& F,V Lo,V Hi)
    {
        Kit.Block(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),F.Turn);
    }

    // ---- Things of which there are many ---------------------------------
    // Moss creeping over an edge, with a ragged fringe below it. Out is the way
    // that the edge faces.
    void Moss(int Id,V From,V To,V Out,double Deep,int Count,int Seed)
    {
        if(!Ornate)return;
        const V Proud=Out*2.4;
        for(int J=0;J<Count;++J)
        {
            // Bare stretches keep it from looking like a frill.
            if(Grain(Seed+J*3)<.2)continue;
            const V A=FMath::Lerp(From,To,double(J)/Count),B=FMath::Lerp(From,To,(J+1.)/Count);
            const V Tip=FMath::Lerp(A,B,.3+.4*Grain(Seed+J*5))-Lift(Deep*(.4+.6*Grain(Seed+J*7)));
            const V Root=FMath::Lerp(A,B,.5)-Out*(8.+10.*Grain(Seed+J*11))+Lift(1.6);
            const Paint& Tone=J%3==0?MossPale:J%3==1?MossMid:MossDeep;
            Spur(Id,A+Proud,B+Proud,Tip+Proud,Out,Tone);
            Spur(Id,A+Proud,B+Proud,Root,V::UpVector,Tone);
        }
    }
    // Round logs along a wall, a course every 28 cm between Lo and Hi. Each of them shows on both
    // faces. Where two courses meet neither can be seen, so those strips are left out, and the wood
    // darkens towards them. Free has a bit for each end that runs on past a corner, where it is worn
    // a little round. An end that stays below its height in Hidden is always behind a frame of the
    // same panel, or another log, and is not made.
    void Logs(int Id,V From,V To,double Lo,double Hi,double Phase,int Free,FVector2D Hidden)
    {
        if(!Ornate)return;
        constexpr double Course=28.;
        constexpr int Around=12;
        // The corners of a log in degrees, from the middle of one face over the top to the middle of
        // the other and back below, and how light each of them is. The next course begins at 64.5.
        static constexpr double Corner[Around]={0.,32.25,64.5,90.,115.5,147.75,180.,212.25,244.5,270.,295.5,327.75};
        static constexpr double Light[Around]={1.06,1.,.6,.75,.6,1.,1.06,.9,.5,.5,.5,.9};
        const V Along=(To-From).GetSafeNormal(),Aside=V::UpVector^Along;
        const double Half=(To-From).Size()*.5;
        const FQuat Pose=Kit.Turn();
        auto& Mesh=Kit.Art(Id);
        auto Spoke=[&](int K)
        {
            const double A=Corner[K%Around]*Circle/360.;
            return Aside*cos(A)+Lift(sin(A));
        };
        for(int J=FMath::CeilToInt32((Lo-Phase)/Course);Phase+Course*J<Hi;++J)
        {
            // A course keeps its girth from one panel to the next.
            const double Rise=Phase+Course*J,Gauge=15.6+.5*Grain(J*7+3);
            const int Seed=J*5+int(Half),Odd=J%2;
            const Paint Bark=Tinted(LogWood[Seed%3],.9+.18*Grain(Seed));
            // Free ends overlap a little. Every other one stands out by a hair, so they never flicker.
            const V Ends[]={From+Lift(Rise)-Along*((Free&1)?.35*Odd:0.),To+Lift(Rise)+Along*((Free&2)?.35*Odd:0.)};
            // Only a deck lies on the highest course, so that one goes over the top in one piece.
            const bool Crest=Rise+Course>DeckZ-SlabZ;
            for(int Face=0;Face<(Crest?1:2);++Face)
            {
                const int First=Mesh.P.Num();
                for(int K=0;K<=(Crest?10:4);++K)
                {
                    const int Slot=(Face?4:10)+K;
                    const V Out=Spoke(Slot),Facing=Pose.RotateVector(Out);
                    const Paint Coat=Tinted(Bark,Light[Slot%Around]);
                    // Every other log starts at its far end, or the grain would repeat in each course.
                    for(const int End:{Odd,1-Odd})Mesh.Vertex(Kit.At(Ends[End]+Out*Gauge),Facing,Coat);
                    if(!K)continue;
                    const int Here=First+2*K-2;
                    Mesh.Tri(Here,Here+(Odd?2:3),Here+(Odd?3:2));
                    Mesh.Tri(Here,Here+(Odd?3:1),Here+(Odd?1:3));
                }
            }
            for(const int End:{0,1})
            {
                if(Rise+Gauge<Hidden[End])continue;
                const bool Worn=((Free>>End)&1)!=0;
                const V Out=Along*Way(End),Facing=Pose.RotateVector(Out);
                const int First=Mesh.P.Num();
                if(Worn)Mesh.Vertex(Kit.At(Ends[End]+Out*.7),Facing,Sawn);
                const int Rim=Mesh.P.Num();
                for(int K=0;K<Around;++K)
                {
                    // Neighbours cover the lowest corner, and the highest one of all but the last course.
                    if(K==9 || (K==3 && !Crest))continue;
                    const V Radius=Spoke(K);
                    Mesh.Vertex(Kit.At(Ends[End]+Radius*Gauge),Worn?Pose.RotateVector(Out*.97+Radius*.243):Facing,Tinted(Sawn,Worn?.78:.92));
                }
                const int Count=Mesh.P.Num()-Rim;
                for(int K=Worn?0:1;K<(Worn?Count:Count-1);++K)
                {
                    const int Here=Rim+K,Next=Rim+(K+1)%Count;
                    Mesh.Tri(First,End?Next:Here,End?Here:Next);
                }
            }
        }
    }
    // Deck planks that run along the boat over a dark slab, each cut once.
    void Boards(int Id,double X0,double X1,double Y0,double Y1,double Z,int Count,int Seed)
    {
        if(!Ornate)return;
        for(int J=0;J<Count;++J)
        {
            const double A=FMath::Lerp(X0,X1,double(J)/Count)+.8,B=FMath::Lerp(X0,X1,(J+1.)/Count)-.8;
            const double Ends[]={Y0,FMath::Lerp(Y0,Y1,.25+.5*Grain(Seed+J)),Y1};
            for(int K:{0,1})
                Leaf(Id,V(A,Ends[K]+.7,Z),V(B,Ends[K]+.7,Z),V(B,Ends[K+1]-.7,Z),V(A,Ends[K+1]-.7,Z),
                    Tinted(DeckWood[(J+K+Seed)%3],.93+.13*Grain(Seed+J*2+K)));
        }
    }
    // Beams across the underside of a slab.
    void Joists(int Id,double X0,double X1,double Under,std::initializer_list<double> Rows)
    {
        for(const double Y:Rows)Trim(Id,V(X0,Y-8.,Under-15.),V(X1,Y+8.,Under+1.),Umber);
    }
    // A rope balustrade along a floor or up a flight. The low board is solid and
    // stops a stray foot. What is above it leaves the view and the shot open.
    void Balustrade(int Id,V From,V To,int Bays)
    {
        const V Along=To-From,Mid=(From+To)*.5;
        const FQuat Lie=FRotationMatrix::MakeFromXZ(Along,V::UpVector).ToQuat();
        const V Up=Lie.GetAxisZ();
        const double Long=Along.Size()*.5;
        Kit.Block(Id,Mid+Up*25.,V(Long,5.5,32.),Lie);
        if(!Ornate)return;
        Kit.Box(Id,Mid+Up*5.,V(Long,4.6,5.),PitchWood,Lie);
        Kit.Box(Id,Mid+Up*27.,V(Long,3.2,18.),Wear.Hull[0],Lie);
        Kit.Box(Id,Mid+Up*47.,V(Long,5.4,3.2),Wear.Stripe,Lie);
        const FQuat Square(V::UpVector,atan2(Along.Y,Along.X));
        for(int J=0;J<=Bays;++J)
        {
            const V Foot=FMath::Lerp(From,To,double(J)/Bays);
            Kit.Box(Id,Foot+Lift(46.),V(5.8,5.8,52.),Umber,Square);
            Kit.Box(Id,Foot+Lift(99.),V(7.6,7.6,3.),Brass,Square);
            Knob(Id,Foot+Lift(107.),6.8,BrassPale);
            if(J==Bays)continue;
            const V Next=FMath::Lerp(From,To,(J+1.)/Bays);
            for(const double Z:{69.,92.})Rope(Id,Foot+Lift(Z),Next+Lift(Z),8.5,2.8,Hemp);
        }
    }
    // Hook is inside timber of the same panel, so no cord starts in mid-air. The
    // lantern ends 3.1 radii below its cord. It has the colours, the size and the light of
    // the one that every town shares. The paper is one skin from collar to collar, and a
    // gilt hoop lies over it at either shoulder. More than twelve Steps are for those that
    // hang where people pass, which also have a fuller curve.
    void Lantern(int Id,V Hook,double Cord,double R,int Steps=12)
    {
        if(!Ornate)return;
        const V Heart=Hook-Lift(Cord+1.23*R);
        const Reef::C Red=Reef::Dye(Wear.Wick,.62f);
        const Paint Paper(Red),Warm(FMath::Lerp(Red,Reef::Dye(0xffb840,1.f),.66f)),Pale(FMath::Lerp(Red,Reef::Dye(0xffce6a,1.f),.43f));
        const Paint Gold(0xfbd67d,.26f,.58f,1.f),Frame(0x552837,.44f,.49f);
        Stay(Id,Hook,Heart+Lift(1.21*R),1.6,Coal,4);
        if(Steps>12)Vase(Id,Heart,{{.6*R,-1.06*R,Paper},{.885*R,-.9*R,Paper},{.975*R,-.5*R,Mixed(Paper,Warm,.42)},{R,-.03*R,Warm},
            {.965*R,.45*R,Mixed(Warm,Pale,.55)},{.88*R,.84*R,Pale},{.6*R,1.06*R,Paper}},Steps);
        else Vase(Id,Heart,{{.6*R,-1.06*R,Paper},{.9*R,-.87*R,Paper},{R,-.05*R,Warm},{.885*R,.83*R,Pale},{.6*R,1.06*R,Paper}},Steps);
        // A hoop is a single band, lit as though it were round.
        Vase(Id,Heart,{{.905*R,-.905*R,Gold,-.5},{.945*R,-.815*R,Gold,.5}},Steps);
        Vase(Id,Heart,{{.93*R,.79*R,Gold,-.5},{.862*R,.885*R,Gold,.5}},Steps);
        Vase(Id,Heart,{{0.,-1.24*R,Frame},{.56*R,-1.21*R,Frame},{.64*R,-1.03*R,Frame}},10);
        Vase(Id,Heart,{{.64*R,1.03*R,Frame},{.56*R,1.21*R,Frame},{0.,1.24*R,Frame}},10);
        Vase(Id,Heart,{{0.,-1.86*R,Gold},{.13*R,-1.72*R,Gold},{.09*R,-1.22*R,Gold}},6);
        Kit.Kindle(Id,Kit.At(Heart),R,Wear.Wick);
    }
    // The sign of the house, fireflies in a jade jar with a brass lid. Each edition
    // blows a shape of its own. Foot is the middle of the base.
    void Jar(int Id,V Foot,double R,double Tall,int Steps,int Flies,bool Lit)
    {
        if(!Ornate)return;
        // The marks are enough for a small one, and five of them for those in a row on a shelf, which
        // are rounder for it. The great jar takes a ring for every tenth.
        const bool Shelved=R<7.;
        TArray<FRing,TInlineAllocator<16>> Glass;
        for(int K=0;K<8;++K)
        {
            if(Shelved && (K==1 || K==3 || K==6))continue;
            const double Under=JarLine[Which][FMath::Max(K-1,0)][1],Over=JarLine[Which][K][1];
            const int Cuts=R>40.?FMath::Max(1,FMath::CeilToInt32((Over-Under)*10.)):1;
            for(int J=1;J<=Cuts;++J)
            {
                const double Z=FMath::Lerp(Under,Over,double(J)/Cuts);
                Glass.Add(FRing{R*JarGirth(Which,Z),Tall*Z,Z<.42?Mixed(JadeDeep,JadeMid,Z/.42):Mixed(JadeMid,JadePale,(Z-.42)/.4)});
            }
        }
        Vase(Id,Foot,Glass.GetData(),Glass.Num(),Steps);
        // The great jar and the one on the sign hang over people's heads, so they have a floor.
        if(R>20.)Vase(Id,Foot,{{0.,Tall*.015,Mixed(JadeDeep,JadeMid,.5)},{R*JarLine[Which][0][0],0.,JadeDeep}},Steps);
        const double Neck=R*JarLine[Which][7][0];
        if(Shelved)Vase(Id,Foot,{{Neck*1.04,Tall*.845,Brass},{Neck*1.2,Tall*.87,Brass},{Neck*1.16,Tall*.95,BrassPale},{0.,Tall,Brass}},Steps);
        else Vase(Id,Foot,{{Neck*1.04,Tall*.84,Brass},{Neck*1.18,Tall*.87,Brass},{Neck*1.18,Tall*.87,BrassPale},{Neck*1.18,Tall*.94,BrassPale},
            {Neck*1.18,Tall*.94,Brass},{Neck*.92,Tall*.98,Brass},{0.,Tall*1.,Brass}},Steps);
        // The lights sit proud of the glass, since nothing shows through it.
        for(int J=0;J<Flies;++J)
        {
            const double Rise=.1+.62*Grain(J*3+7);
            const double Size=FMath::Clamp(R*.075,1.1,7.)*(.7+.6*Grain(J*5+1));
            Ball(Id,Foot+Compass(J*2.4)*(R*JarGirth(Which,Rise))+Lift(Tall*Rise),V(Size),Spark,R<20.?4:6);
        }
        if(Lit)Kit.Kindle(Id,Kit.At(Foot+Lift(Tall*.42)),R,0x6ff0b4);
    }
    // A brass firefly with a lit tail. It looks along X of its face.
    void Firefly(int Id,const FFace& F,double S)
    {
        if(!Ornate)return;
        const Paint Tail(0xe9ff72,.3f,0.f,1.5f);
        auto Spot=[&](double X,double Y,double Z){return F.At(V(X,Y,Z)*S);};
        // Its body is one casting from the tip of the tail to the head, waisted where they meet.
        Vase(Id,Spot(0,0,2),{{0.,-45.*S,Tail},{7.4*S,-41.*S,Tail},{12.2*S,-29.*S,Tail},{11.8*S,-16.*S,Tail},{9.6*S,-8.*S,Tail},
            {9.6*S,-8.*S,BrassOld},{12.6*S,2.*S,BrassOld},{11.4*S,12.*S,BrassOld},{7.6*S,17.*S,BrassOld},{7.6*S,17.*S,Coal},
            {9.4*S,22.*S,Coal},{7.2*S,28.*S,Coal},{0.,31.*S,Coal}},10,F.Turn*FQuat(V::RightVector,Circle*.25));
        for(const double E:{-1.,1.})
        {
            // Wing cases, and the wings under them. Both have an upper and a lower side.
            Blade(Id,Spot(13,E*5.,12),Spot(-40,E*24.,33),Spot(-26,E*30.,28)-Spot(-14,E*8.,18),FVector2D(4.,9.5)*S,.5,Lift(3.*S),Brass);
            Blade(Id,Spot(12,E*7.,13),Spot(-22,E*62.,47),Spot(-28,E*26.,26)-Spot(4,E*40.,40),FVector2D(4.,15.)*S,.6,Lift(4.*S),BrassPale);
            Pole(Id,Spot(27,E*4.,8),Spot(42,E*14.,23),1.2*S,Coal,4);
            for(const double X:{0.,12.})Pole(Id,Spot(X,E*8.,-4),Spot(X+4.,E*21.,-16),1.3*S,Coal,4);
        }
    }
    void Porthole(int Id,const FFace& F,V At,double R,const Paint& Glass)
    {
        if(!Ornate)return;
        // A turned rim, and in it a pane that is a little full. Neither has a back. The small ones
        // are in the hull, out of reach.
        Vase(Id,F.At(At),{{R+6.6,-.4,Brass},{R+5.6,4.2,Brass},{R+2.,6.6,Brass},{R-1.4,1.5,Brass},{R-1.4,1.5,Glass},{0.,2.1,Glass}},R<18.?14:16,F.Turn*Outward());
        Trim(Id,F,At+V(0,-1.5,-R),At+V(3.4,1.5,R),BrassPale);
        Trim(Id,F,At+V(0,-R,-1.5),At+V(3.1,R,1.5),BrassPale);
    }
    // A cask of sixteen staves under two hoops. Each stave is jointed below both, which leaves three
    // boards that are flat enough for the mason to grain them as timber. The light runs on along a
    // stave. Across it the light turns less than the round does, and one edge lies in shade, so each
    // stands apart from the next. Damp is how green its foot has turned, out of doors. A table top
    // hides the Head of some.
    void Barrel(int Id,V Foot,double R,double Tall,const Paint& Stave,double Damp,bool Head)
    {
        Bulk(Id,Foot-V(R*.86,R*.86,4.),Foot+V(R*.86,R*.86,Tall));
        if(!Ornate)return;
        constexpr int Staves=16;
        // How far out the wood lies. It bends at the joints and swells a little more between them.
        auto Girth=[R](double T)
        {
            const double Near=FMath::Min(T,1.-T);
            return R*(Near<.27?.82+.578*Near:.976+.104*(Near-.27));
        };
        // Height, slant, light and moss at the foot, the lower joint, the belly, the upper joint and
        // the top.
        static constexpr double Rows[][4]={{-.036,-.58,.84,1.},{.27,-.34,1.,0.},{.5,0.,1.07,0.},{.73,.34,1.,0.},{1.,.58,.9,0.}};
        // The boards of a stave. The lowest is laid from its joint down, because the mason goes by the
        // corner that comes first, and would not know wood under moss.
        static constexpr int Lengths[][3]={{1,0,-1},{1,2,3},{3,4,-1}};
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn();
        for(int J=0;J<Staves;++J)
        {
            const Paint Wood=Tinted(Stave,.92+.22*Grain(J*7+int(Foot.X)));
            for(const auto& Length:Lengths)for(int K=0;K<3 && Length[K]>=0;++K)
            {
                const auto& Row=Rows[Length[K]];
                const int Here=Mesh.P.Num();
                for(const int Far:{0,1})
                {
                    const V Out=Compass((J+Far)*Circle/Staves),Facing=Compass((J+(Far?.8:.2))*Circle/Staves)+Lift(Row[1]*R/Tall);
                    Mesh.Vertex(Kit.At(Foot+Out*Girth(Row[0])+Lift(Tall*Row[0])),Pose.RotateVector(Facing.GetSafeNormal()),
                        Mixed(Tinted(Wood,Row[2]*(Far?.82:1.)),MossDeep,Damp*Row[3]));
                }
                if(!K)continue;
                const bool Down=Length[K]<Length[K-1];
                Mesh.Tri(Here-2,Down?Here-1:Here+1,Down?Here+1:Here-1);
                Mesh.Tri(Here-2,Down?Here+1:Here,Down?Here:Here+1);
            }
        }
        // A hoop is a finger thick. It rolls over into the wood at both edges, and the upper one is
        // rubbed bright.
        for(const double T:{.17,.7})
            Vase(Id,Foot,{{Girth(T)-.3,Tall*T,Tinted(Brass,.6)},{Girth(T+.015)+1.1,Tall*(T+.015),Brass},
                {Girth(T+.125)+1.1,Tall*(T+.125),Mixed(Brass,BrassPale,.4)},{Girth(T+.14)-.3,Tall*(T+.14),Brass}},Staves);
        if(!Head)return;
        // The rim is worn round, cut pale on top and dark inside. The head is let in below it, and has
        // six boards. Each lies between two chords of the ring and reaches these places on it.
        Vase(Id,Foot,{{Girth(1.),Tall,Stave},{R*.8,Tall+.7,LogEnd},{R*.775,Tall+.7,LogEnd},{R*.765,Tall-4.2,Tinted(Stave,.5)}},Staves);
        static constexpr int Chords[][5]={{-2,-1,0,1,2},{-3,-2,2,3},{-4,-3,3,4},{-5,-4,4,5},{-6,-5,5,6},{6,7,8,9,10}};
        for(int K=0;K<6;++K)
        {
            const Paint Board=Tinted(Stave,.84+.24*Grain(K*5+int(Foot.Y)));
            const int First=Mesh.P.Num(),Corners=K%5?4:5;
            for(int J=0;J<Corners;++J)
                Mesh.Vertex(Kit.At(Foot+Compass(Chords[K][J]*Circle/Staves)*(R*.778)+Lift(Tall-4.)),V::UpVector,Board);
            for(int J=2;J<Corners;++J)Mesh.Tri(First,First+J,First+J-1);
        }
    }
    // The spout of a tap. It leaves Root along Out, and has turned straight down where it ends, Drop
    // below. Nobody can look up into its mouth, so that stays open.
    void Tap(int Id,V Root,V Out,double Reach,double Drop)
    {
        Tube(Id,5,7,[&](double T){return Root+Out*(Reach*T*(2.-T))-Lift(Drop*T*T);},[](double T){return 2.1+.7*FMath::Pow(T,6.);},
            [](double T){return Mixed(Brass,BrassPale,T);});
    }
    // A boat's fender made of old rope, hung from the rub rail where something could knock
    // against it.
    void Fender(int Id,V Hook,double R)
    {
        if(!Ornate)return;
        Stay(Id,Hook+V(Hook.X>KeelX?-6.:6.,0.,8.),Hook-Lift(2.*R),1.6,Coal,4);
        Vase(Id,Hook-Lift(R*4.6),{{0.,0.,Hemp},{R*.7,R*.3,Hemp},{R,R*1.,Hemp},{R*1.1,R*1.14,Umber},{R,R*1.28,Hemp},{R,R*1.8,Hemp},{R*1.1,R*1.94,Umber},
            {R,R*2.08,Hemp},{R*.6,R*2.7,Hemp},{0.,R*3.,Hemp}},9);
    }

    // ---- The side of the boat -------------------------------------------
    // Lapped planks from one strake to another, five in all. The deck meets the top
    // of the third. The body follows the same lines, the flare below the deck apart
    // from the bulwark above it. Ends has a bit for Y0 and one for Y1, where the rails and
    // the bulwark stop and their ends can be seen. Only ornament reads that.
    void Planking(int Id,double Side,double Y0,double Y1,int Low,int High,int Cuts,int Ends=0)
    {
        const double A=Side>0.?Y0:Y1,B=Side>0.?Y1:Y0;
        auto Body=[&](int From,int To)
        {
            if(From>=To)return;
            Slat(Id,HullAt(Side,A,From*.2),HullAt(Side,B,From*.2),HullAt(Side,B,To*.2),HullAt(Side,A,To*.2),11.);
        };
        Body(Low,FMath::Min(High,3));
        Body(FMath::Max(Low,3),High);
        if(!Ornate)return;
        const int Seed=int(Y0*.1)+(Side>0.?300:700);
        for(int K=Low;K<High;++K)
        {
            Sheet(Id,1,Cuts,[&](double U,double W){return HullAt(Side,FMath::Lerp(A,B,W),(K+U)*.2)+V(Side*4.2*(1.-U),0.,0.);},
                [&](int,int Lane)
                {
                    // Wet planks turn green and a few have been replaced.
                    const double Chance=Grain(Seed+K*13+Lane*5);
                    if(Chance>.93)return LogWood[2];
                    return Mixed(Wear.Hull[FMath::Abs(Seed+K+Lane*2)%3],MossDeep,K==0?.42:Chance<.16?.34:0.);
                },.26);
            Sheet(Id,1,Cuts,[&](double U,double W){return HullAt(Side,FMath::Lerp(A,B,W),K*.2)+V(Side*4.2*U,0.,0.);},
                [&](int,int){return Tinted(Wear.Hull[1],.55);});
        }
        auto Along=[&](double W,double Out,double Up)
        {
            return [Side,Y0,Y1,W,Out,Up](double T){return HullAt(Side,FMath::Lerp(Y0,Y1,T),W)+V(Side*Out,0.,Up);};
        };
        if(Low==0)Rail(Id,Cuts,7.,6.,PitchWood,Along(0.,-3.,-1.));
        // Where people step aboard, the painted rail ends level with the deck.
        const bool Gap=High==3 && Cuts==1;
        if(Low<=3 && High>=3)Moulding(Id,Cuts,Rubbing,false,Side,Wear.Stripe,Along(.6,4.,Gap?-7.:3.),Gap?3:Ends);
        if(High<5)return;
        // The inside of the bulwark and the rail on top.
        Sheet(Id,1,Cuts,[&](double U,double W)
        {
            return HullAt(Side,FMath::Lerp(B,A,W),.585+.415*U)-V(Side*15.,0.,0.);
        },[&](int,int Lane){return Tinted(Wear.Hull[2],.94+.1*Grain(Seed+Lane));});
        Moulding(Id,Cuts,Coping,true,Side,Wear.Stripe,Along(1.,-6.,2.),Ends);
        // Where the bulwark stops, a board closes the gap between its two skins.
        for(int K:{0,1})
        {
            if(!((Ends>>K)&1))continue;
            const double Y=K?Y1:Y0;
            const V Foot=HullAt(Side,Y,.585),Head=HullAt(Side,Y,.98),In(Side*-15.,0.,0.),Proud(Side*2.,0.,0.);
            const bool Turned=Side*Way(K)<0.;
            Leaf(Id,Turned?Foot+In:Foot+Proud,Turned?Foot+Proud:Foot+In,Turned?Head+Proud:Head+In,Turned?Head+In:Head+Proud,Tinted(Wear.Hull[1],.8));
        }
    }
    // Brass stanchions and a slack rope along the top of the bulwark.
    void Lifeline(int Id,double Side,double Y0,double Y1,int Bays)
    {
        if(!Ornate)return;
        auto Foot=[&](int J){return HullAt(Side,FMath::Lerp(Y0,Y1,double(J)/Bays),1.)-V(Side*6.,0.,0.);};
        for(int J=0;J<=Bays;++J)
        {
            Stay(Id,Foot(J),Foot(J)+Lift(48.),3.1,Brass,6);
            Knob(Id,Foot(J)+Lift(51.),6.4,BrassPale);
            if(J<Bays)Rope(Id,Foot(J)+Lift(43.),Foot(J+1)+Lift(43.),11.,3.4,Hemp);
        }
    }
    // Lit portholes in the second strake, each square to the planks around it.
    void Lights(int Id,double Side,std::initializer_list<double> Rows,double R)
    {
        if(!Ornate)return;
        for(const double Y:Rows)
        {
            // They lean with the flare, or the planks would cover their upper halves.
            const V Ahead=HullAt(Side,Y+4.,.3)-HullAt(Side,Y-4.,.3),Climb=HullAt(Side,Y,.36)-HullAt(Side,Y,.24);
            const V Out=(Ahead^Climb).GetSafeNormal()*Side;
            Porthole(Id,FFace(HullAt(Side,Y,.3)+Out*3.6,FRotationMatrix::MakeFromXZ(Out,Climb).ToQuat()),V(0.),R,Amber);
        }
    }
    // Panels that a later part stands on or decorates. FrontWall and SternWall start
    // at the stern, and RearWall runs from there to the bow. The floors come in
    // pairs, the back one first. BowDeck, Pile and Lookout are counted along +Y.
    int FrontWall[2]={},DoorHead=INDEX_NONE,BarWall[2]={},RearWall[4]={},BackHead=INDEX_NONE;
    int SternWall[2]={},BowWall[2]={},BowHead=INDEX_NONE,Partition[2]={},MastStep=INDEX_NONE,Pile[2]={};
    int SternDeck[2]={},Terrace[2]={},ForeDeck[2]={},BowDeck[2]={},Landing=INDEX_NONE;
    int CabinRear[2]={},CabinStern=INDEX_NONE,CabinFront=INDEX_NONE,CabinPost=INDEX_NONE,CabinFore=INDEX_NONE;
    int Lookout[2]={},FrontSide[3]={},RearSide[2]={},Transom=INDEX_NONE,BowSide[2][2]={};
    int Gangway=INDEX_NONE,BoatStair=INDEX_NONE,DeckStair=INDEX_NONE;
    int LookoutRail[4]={},RoofPost[2]={},Slope[2]={},Gable[2]={};
    int Mast=INDEX_NONE,Topmast=INDEX_NONE,Stem=INDEX_NONE,Curl=INDEX_NONE,GreatJar=INDEX_NONE;

    // ---- Ground floor ---------------------------------------------------
    // Log walls 28 cm thick, from 24 cm down up to the deck at 336. The ones along the
    // boat hold the corners and the ones across it run in between. Every window is a
    // real opening. A wall is twelve courses high, and openings start on a course.
    void Lodge()
    {
        constexpr double Top=DeckZ-SlabZ,Sunk=-24.,Sill=112.,Head=224.;
        // The last two say up to what height the ends at Y0 and Y1 are hidden. The posts of a door
        // cover them up to its head, and the frame of a window or the next log of the same panel
        // covers all of them.
        constexpr double Framed=1000.;
        auto Along=[&](int Id,bool Front,double Y0,double Y1,double Lo,double Hi,double Near=-100.,double Far=-100.)
        {
            Bulk(Id,V(Front?222.:-410.,Y0,Lo),V(Front?250.:-382.,Y1,Hi));
            // The logs cross at the corners and run on a little.
            const double X=Front?236.:-396.;
            const bool Aft=Y0<-719.,Fore=Y1>519.;
            Logs(Id,V(X,Aft?Y0-22.:Y0,0.),V(X,Fore?Y1+22.:Y1,0.),FMath::Max(Lo,0.),Hi,14.,(Aft?1:0)+(Fore?2:0),FVector2D(Near,Far));
        };
        auto Across=[&](int Id,double X0,double X1,double Y,double Near=-100.,double Far=-100.)
        {
            Bulk(Id,V(X0,Y-14.,Sunk),V(X1,Y+14.,Top));
            const bool Behind=X0<-381.,Front=X1>221.;
            Logs(Id,V(Behind?-432.:X0,Y,0.),V(Front?272.:X1,Y,0.),-1.,Top+1.,0.,(Behind?1:0)+(Front?2:0),FVector2D(Near,Far));
        };

        // Kitchen front, with a window beside the gangway.
        FrontWall[0]=Kit.Panel(Part::Timber,190);
        Along(FrontWall[0],true,-720,-430,Sunk,Sill);
        Along(FrontWall[0],true,-720,-650,Sill,Head,-100.,Framed);
        Along(FrontWall[0],true,-480,-430,Sill,Head,Framed);
        Along(FrontWall[0],true,-720,-430,Head,Top);
        FrontWall[1]=Kit.Panel(Part::Timber,190);
        Along(FrontWall[1],true,-430,-105,Sunk,Top,-100.,HeadZ);
        // Taproom front. The bar looks out through one long window.
        BarWall[0]=Kit.Panel(Part::Timber,190);
        Along(BarWall[0],true,105,170,Sunk,Top,HeadZ,Framed);
        Along(BarWall[0],true,170,305,Sunk,Sill,Framed);
        Along(BarWall[0],true,170,305,Head,Top,Framed);
        BarWall[1]=Kit.Panel(Part::Timber,190);
        Along(BarWall[1],true,440,520,Sunk,Top,Framed);
        Along(BarWall[1],true,305,440,Sunk,Sill,-100.,Framed);
        Along(BarWall[1],true,305,440,Head,Top,-100.,Framed);
        DoorHead=Kit.Panel(Part::Timber);
        Mass(DoorHead,V(220,-105,HeadZ),V(253,105,Top),Umber);
        Rest(DoorHead,{FrontWall[1],BarWall[0]});

        RearWall[0]=Kit.Panel(Part::Timber,190);
        Along(RearWall[0],false,-720,-560,Sunk,Top,-100.,HeadZ);
        RearWall[1]=Kit.Panel(Part::Timber,190);
        Along(RearWall[1],false,-360,-40,Sunk,Top,HeadZ);
        RearWall[2]=Kit.Panel(Part::Timber,190);
        Along(RearWall[2],false,-40,220,Sunk,Top);
        RearWall[3]=Kit.Panel(Part::Timber,190);
        Along(RearWall[3],false,220,520,Sunk,Sill);
        Along(RearWall[3],false,220,290,Sill,Head,-100.,Framed);
        Along(RearWall[3],false,430,520,Sill,Head,Framed);
        Along(RearWall[3],false,220,520,Head,Top);
        BackHead=Kit.Panel(Part::Timber);
        Mass(BackHead,V(-413,-560,HeadZ),V(-380,-360,Top),Umber);
        Rest(BackHead,{RearWall[0],RearWall[1]});

        SternWall[0]=Kit.Panel(Part::Timber,190);
        Across(SternWall[0],-382,-80,-706);
        SternWall[1]=Kit.Panel(Part::Timber,190);
        Across(SternWall[1],-80,222,-706);
        BowWall[0]=Kit.Panel(Part::Timber,190);
        Across(BowWall[0],-382,-180,506,-100.,HeadZ);
        BowWall[1]=Kit.Panel(Part::Timber,190);
        Across(BowWall[1],20,222,506,HeadZ);
        BowHead=Kit.Panel(Part::Timber);
        Mass(BowHead,V(-180,490,HeadZ),V(20,523,Top),Umber);
        Rest(BowHead,{BowWall[0],BowWall[1]});

        // Boards between the kitchen and the taproom, with a hatch and a wide way through.
        Partition[0]=Kit.Panel(Part::Timber);
        Mass(Partition[0],V(-382,-190,Sunk),V(-330,-164,Top),Wear.Wall);
        Mass(Partition[0],V(-130,-190,Sunk),V(-60,-164,Top),Wear.Wall);
        Mass(Partition[0],V(-330,-190,Sunk),V(-130,-164,104),Wear.Wall);
        Mass(Partition[0],V(-330,-190,226),V(-130,-164,Top),Wear.Wall);
        Partition[1]=Kit.Panel(Part::Timber);
        Mass(Partition[1],V(150,-190,Sunk),V(222,-164,Top),Wear.Wall);
        Mass(Partition[1],V(-60,-190,HeadZ),V(150,-164,Top),Wear.Wall);

        // The foot of the mast comes down through the taproom and carries four decks.
        MastStep=Kit.Panel(Part::Timber,280);
        Bulk(MastStep,V(KeelX-21.,MastY-21.,Sunk),V(KeelX+21.,MastY+21.,Top));
        // Two pairs of piles hold up the bow.
        for(int K:{0,1})
        {
            Pile[K]=Kit.Panel(Part::Timber,200);
            for(const double S:{-1.,1.})
            {
                const V Foot(KeelX+S*(K?125.:190.),K?960.:760.,0.);
                Bulk(Pile[K],Foot+V(-15,-15,Sunk),Foot+V(15,15,Top));
            }
        }
        if(!Ornate)return;

        const V Heel(KeelX,MastY,0.);
        Vase(MastStep,Heel,{{38.,-8.,Coal},{38.,16.,Coal},{29.,24.,Coal},{29.,24.,Umber},{23.,40.,Umber},{21.,190.,Umber},{23.,318.,Umber},
            {34.,Top,Umber}},16);
        Lashing(MastStep,Heel+Lift(98.),21.5,5.5,4,Hemp,16);
        Lashing(MastStep,Heel+Lift(208.),20.8,3.6,1,Brass,16);
        for(int J=0;J<4;++J)
        {
            // Hooks for coats and mugs.
            const V Out=Compass((J+.5)*Circle*.25);
            Pole(MastStep,Heel+Out*20.+Lift(214.),Heel+Out*33.+Lift(222.),1.8,BrassPale,5);
        }
        for(int K:{0,1})
        {
            const double Y=K?960.:760.,Wide=K?125.:190.,Sole=SoleAt(Y);
            for(const double S:{-1.,1.})
            {
                const V Foot(KeelX+S*Wide,Y,0.);
                Vase(Pile[K],Foot,{{23.,-8.,MossDeep},{21.,22.,MossDeep},{18.,48.,MossMid},{17.,48.,LogWood[1]},{16.,200.,LogWood[0]},
                    {19.,Sole,LogWood[0]}},14);
                Lashing(Pile[K],Foot+Lift(174.),15.8,3.8,2,Hemp,14);
                // The braces lean away from the way through.
                Stay(Pile[K],Foot+Lift(198.),V(Foot.X+S*52.,Y,Sole+6.),7.,LogWood[1],9);
                // A brass swan's neck climbs out of the pile, over the lantern and down to its hook,
                // and holds it clear of both.
                Tube(Pile[K],7,6,[&](double T)
                {
                    const double N=1.-T;
                    const FVector2D At=FVector2D(14.,146.)*(N*N*N)+FVector2D(17.,176.)*(3.*N*N*T)+FVector2D(36.,180.)*(3.*N*T*T)+FVector2D(32.,156.3)*(T*T*T);
                    return Foot+V(S*At.X,0.,At.Y);
                },[](double T){return 1.7+1.8*FMath::Cube(1.-T);},[](double T){return Mixed(Brass,BrassPale,T);},2);
                Lantern(Pile[K],Foot+V(S*32.,0.,156.),2.,14.,14);
            }
            Trim(Pile[K],V(KeelX-Wide-24.,Y-11.,Sole-13.),V(KeelX+Wide+24.,Y+11.,Sole+2.),Umber);
        }
    }

    // ---- Decks ----------------------------------------------------------
    // Slabs meet along the keel line and at the mast. Each has two or three walls
    // under it, so knocking one out opens a hole and never drops the whole boat.
    void Decks()
    {
        constexpr double Under=DeckZ-SlabZ;
        for(int K:{0,1})
        {
            const double Edge=KeelX+Way(K)*Breadth;
            SternDeck[K]=Kit.Panel(Part::Floor);
            Mass(SternDeck[K],V(KeelX,SternY,Under),V(Edge,-200,DeckZ),PitchWood);
            Terrace[K]=Kit.Panel(Part::Floor);
            Mass(Terrace[K],V(KeelX,-200,Under),V(Edge,MastY,DeckZ),PitchWood);
            ForeDeck[K]=Kit.Panel(Part::Floor);
            Mass(ForeDeck[K],V(KeelX,MastY,Under),V(Edge,ShoulderY,DeckZ),PitchWood);
        }
        Rest(SternDeck[0],{RearWall[0],RearWall[1],SternWall[0],Partition[0]});
        Rest(SternDeck[1],{FrontWall[0],FrontWall[1],SternWall[1],Partition[1]});
        Rest(Terrace[0],{RearWall[2],Partition[0],MastStep});
        Rest(Terrace[1],{FrontWall[1],BarWall[0],MastStep});
        Rest(ForeDeck[0],{RearWall[3],BowWall[0],MastStep});
        Rest(ForeDeck[1],{BarWall[1],BowWall[1],MastStep});

        // The foredeck narrows in short steps, always inside the planking. Its flat
        // bottom is solid too, so nobody can jump up through it.
        auto Taper=[&](int Id,double Y0,double Y1,int Parts)
        {
            for(int J=0;J<Parts;++J)
            {
                const double A=FMath::Lerp(Y0,Y1,double(J)/Parts),B=FMath::Lerp(Y0,Y1,(J+1.)/Parts),Half=HalfAt(B)+3.;
                Bulk(Id,V(KeelX-Half,A,Under),V(KeelX+Half,B,DeckZ));
            }
        };
        auto Bottom=[&](int Id,double Y0,double Y1)
        {
            const double Half=HalfAt(Y1)*.84;
            Slat(Id,V(KeelX-Half,Y0,SoleAt(Y0)),V(KeelX-Half,Y1,SoleAt(Y1)),V(KeelX+Half,Y1,SoleAt(Y1)),V(KeelX+Half,Y0,SoleAt(Y0)),9.);
        };
        BowDeck[0]=Kit.Panel(Part::Floor,210);
        Taper(BowDeck[0],ShoulderY,880,4);
        Bottom(BowDeck[0],521,720);
        Bottom(BowDeck[0],720,880);
        Rest(BowDeck[0],{Pile[0],ForeDeck[0],ForeDeck[1]});
        BowDeck[1]=Kit.Panel(Part::Floor,210);
        Taper(BowDeck[1],880,1040,2);
        Bottom(BowDeck[1],880,1040);
        Rest(BowDeck[1],{Pile[1],BowDeck[0]});
        if(!Ornate)return;

        for(int K:{0,1})
        {
            const double Edge=KeelX+Way(K)*Breadth,X0=FMath::Min(KeelX,Edge),X1=FMath::Max(KeelX,Edge);
            Boards(SternDeck[K],X0,X1,SternY,-200,DeckZ+.8,8,11+K);
            Boards(Terrace[K],X0,X1,-200,MastY,DeckZ+.8,8,31+K);
            Boards(ForeDeck[K],X0,X1,MastY,ShoulderY,DeckZ+.8,8,51+K);
            const double Inner=K?222.:-382.;
            Joists(SternDeck[K],KeelX,Inner,Under,{-610.,-490.,-370.,-250.});
            Joists(Terrace[K],KeelX,Inner,Under,{-70.,60.});
            Joists(ForeDeck[K],KeelX,Inner,Under,{290.,400.});
        }
        // Planks sprung to the curve of the bow, and the mossy bottom under them.
        for(int K:{0,1})
        {
            const double Y0=K?880.:ShoulderY,Y1=K?1044.:880.;
            Sheet(BowDeck[K],3,8,[&](double U,double W)
            {
                const double Y=FMath::Lerp(Y0,Y1,U);
                return V(KeelX+(W*2.-1.)*(HalfAt(Y)-2.),Y,DeckZ+.8);
            },[&](int Row,int Lane){return Tinted(DeckWood[(Lane+Row/2+K)%3],.93+.13*Grain(Lane*3+Row+K*40));});
            const double Near=K?880.:521.,Far=K?1186.:880.;
            Sheet(BowDeck[K],4,5,[&](double U,double W)
            {
                const double Y=FMath::Lerp(Near,Far,U);
                return V(KeelX+(1.-W*2.)*HalfAt(Y)*.845,Y,SoleAt(Y));
            },[&](int Row,int Lane){return Mixed(Wear.Hull[(Lane+K)%3],MossDeep,.25+.5*Grain(Row*7+Lane+K*20));});
        }
        // Lamps hang from the deck between the joists, off the lines people walk.
        for(const V& Spot:{V(-250,-310,0),V(-190,-550,0)})Lantern(SternDeck[0],Spot+Lift(Under+1.),9.,16.);
        Lantern(SternDeck[1],V(150,-550,Under+1.),9.,16.);
        Lantern(Terrace[0],V(-270,-5,Under+1.),9.,17.);
        Lantern(Terrace[1],V(150,-110,Under+1.),9.,16.);
        Lantern(ForeDeck[0],V(-300,400,Under+1.),16.,17.);
        Lantern(ForeDeck[1],V(120,345,Under+1.),9.,16.);
    }
    // ---- The boat -------------------------------------------------------
    // Planks are bolted to the edge of the deck behind them. Under the two gaps in the
    // bulwark they belong to the deck itself.
    void Hull()
    {
        FrontSide[0]=Kit.Panel(Part::Timber);
        Planking(FrontSide[0],1.,SternY,-435,0,5,2,3);
        Rest(FrontSide[0],{SternDeck[1]});
        FrontSide[1]=Kit.Panel(Part::Timber);
        Planking(FrontSide[1],1.,-205,MastY,0,5,2,1);
        Rest(FrontSide[1],{Terrace[1]});
        FrontSide[2]=Kit.Panel(Part::Timber);
        Planking(FrontSide[2],1.,MastY,ShoulderY,0,5,2);
        Rest(FrontSide[2],{ForeDeck[1]});
        RearSide[0]=Kit.Panel(Part::Timber);
        Planking(RearSide[0],-1.,SternY,-200,0,3,3,1);
        Rest(RearSide[0],{SternDeck[0]});
        RearSide[1]=Kit.Panel(Part::Timber);
        Planking(RearSide[1],-1.,-200,345,0,5,3,3);
        Rest(RearSide[1],{Terrace[0],ForeDeck[0]});
        Planking(SternDeck[1],1.,-435,-205,0,3,1);
        Planking(ForeDeck[0],-1.,345,535,0,3,1);
        for(int K:{0,1})
        {
            const double Side=Way(K);
            BowSide[K][0]=Kit.Panel(Part::Timber);
            Planking(BowSide[K][0],Side,K?ShoulderY:535.,720,0,5,3,K?0:1);
            Planking(BowSide[K][0],Side,720,880,0,5,3);
            Rest(BowSide[K][0],{BowDeck[0]});
            BowSide[K][1]=Kit.Panel(Part::Timber);
            Planking(BowSide[K][1],Side,880,1040,0,5,3);
            Planking(BowSide[K][1],Side,1040,1136,0,5,2);
            Planking(BowSide[K][1],Side,1136,1188,0,5,2);
            Rest(BowSide[K][1],{BowDeck[1]});
        }
        // The flat stern. Its upper part closes the side gallery.
        Transom=Kit.Panel(Part::Timber);
        Bulk(Transom,V(-440,-766,264),V(280,-750,312));
        Bulk(Transom,V(-472,-766,312),V(312,-750,DeckZ));
        Bulk(Transom,V(96,-766,DeckZ),V(312,-750,446));
        Rest(Transom,{SternDeck[0],SternDeck[1]});
        if(!Ornate)return;

        Lifeline(FrontSide[0],1.,-752,-449,3);
        Lifeline(FrontSide[1],1.,-191,170,3);
        Lifeline(FrontSide[2],1.,190,552,3);
        Lifeline(RearSide[1],-1.,-190,331,4);
        for(int K:{0,1})
        {
            Lifeline(BowSide[K][0],Way(K),K?572.:549.,870,3);
            Lifeline(BowSide[K][1],Way(K),892,1120,2);
        }
        Lights(FrontSide[0],1.,{-690.,-580.,-480.},15.);
        Lights(FrontSide[1],1.,{-150.,130.},15.);
        Lights(FrontSide[2],1.,{506.},15.);
        Lights(RearSide[0],-1.,{-680.,-280.},15.);
        Lights(RearSide[1],-1.,{-120.,40.},15.);
        for(int K:{0,1})
        {
            Lights(BowSide[K][0],Way(K),{650.,770.},16.);
            Lights(BowSide[K][1],Way(K),{920.},16.);
        }

        for(int K=0;K<5;++K)
        {
            const double W0=K*.2,W1=W0+.2;
            const V A=HullAt(-1.,SternY,W0),B=HullAt(1.,SternY,W0),D=HullAt(1.,SternY,W1),E=HullAt(-1.,SternY,W1);
            const V Aft(0.,K%2?-6.:-8.,0.);
            // Above the deck the cabin takes the place of all but the last stretch.
            const double Start=K>2?96.:-1000.;
            Leaf(Transom,V(FMath::Max(Start,A.X),A.Y,A.Z)+Aft,B+Aft,D+Aft,V(FMath::Max(Start,E.X),E.Y,E.Z)+Aft,Mixed(Wear.Hull[K%3],MossDeep,K?0.:.4));
        }
        const double Crown=SheerAt(SternY);
        Trim(Transom,V(-424,-774,256),V(264,-756,270),PitchWood);
        // The rub rail and the gunwale run on around the stern.
        Moulding(Transom,1,Rubbing,false,1.,Wear.Stripe,[](double T){return V(FMath::Lerp(-486.,326.,T),-767.6,361.);},3);
        Moulding(Transom,1,Coping,true,1.,Wear.Stripe,[&](double T){return V(FMath::Lerp(94.,337.,T),-760.,Crown+1.7);},3);
        Trim(Transom,V(96,-751,DeckZ),V(310,-748,Crown-2.),Wear.Hull[2]);
        const FFace Aft(V(0,-768,0),-Circle*.25);
        Porthole(Transom,Aft,V(0,-370,314),17,Amber);
        Porthole(Transom,Aft,V(0,206,314),17,Amber);
        // The pins of the rudder, which made way for the wheel.
        for(double Z:{284.,334.})Trim(Transom,V(-90,-783,Z),V(-70,-764,Z+8.),BrassOld);

        // Moss has the upper hand wherever water used to stand.
        auto Drape=[&](int Id,double Side,double Y0,double Y1,double W,int Parts,int Seed)
        {
            for(int J=0;J<Parts;++J)
            {
                const double A=FMath::Lerp(Y0,Y1,double(J)/Parts),B=FMath::Lerp(Y0,Y1,(J+1.)/Parts);
                const V From=HullAt(Side,A,W),To=HullAt(Side,B,W);
                const V Out=((To-From)^V::UpVector).GetSafeNormal()*Side;
                Moss(Id,From+Out*(W>.5?7.5:4.),To+Out*(W>.5?7.5:4.),Out,W>.5?34.:22.,7,Seed+J*17);
            }
        };
        Drape(FrontSide[0],1.,-740,-560,.62,1,3);
        Drape(FrontSide[1],1.,72,174,.62,1,19);
        Drape(FrontSide[2],1.,360,556,.62,1,37);
        Drape(RearSide[0],-1.,-640,-330,.62,2,53);
        Drape(RearSide[1],-1.,-180,60,.62,1,71);
        for(int K:{0,1})
        {
            Drape(BowSide[K][0],Way(K),600,860,.62,2,83+K*9);
            Drape(BowSide[K][0],Way(K),580,870,0.,2,113+K*9);
            Drape(BowSide[K][1],Way(K),884,1110,0.,2,131+K*9);
        }
        Fender(FrontSide[0],HullAt(1.,-630,.55)+V(12,0,0),13);
        Fender(FrontSide[2],HullAt(1.,543,.55)+V(12,0,0),13);
        Fender(BowSide[1][0],HullAt(1.,820,.55)+V(12,4,0),14);
        Fender(BowSide[0][0],HullAt(-1.,820,.55)+V(-12,4,0),14);
    }

    // ---- Cabin and lookout ----------------------------------------------
    // The cabin has a door to the gangway, a door to the terrace and a real window on
    // the side gallery. Its walls carry the lookout in two halves.
    void Cabin()
    {
        constexpr double Eave=LookZ-SlabZ,Lintel=DeckZ+260.;
        const Paint& Tone=Wear.Wall;
        for(int K:{0,1})
        {
            CabinRear[K]=Kit.Panel(Part::Timber);
            Mass(CabinRear[K],V(-480,K?-480.:-760.,DeckZ),V(-452,K?-200.:-480.,Eave),Tone);
            Rest(CabinRear[K],{SternDeck[0]});
        }
        CabinStern=Kit.Panel(Part::Timber);
        Mass(CabinStern,V(-452,-760,DeckZ),V(68,-732,Eave),Tone);
        Rest(CabinStern,{SternDeck[0],SternDeck[1]});
        CabinFront=Kit.Panel(Part::Timber);
        Mass(CabinFront,V(68,-760,DeckZ),V(96,-650,Eave),Tone);
        Mass(CabinFront,V(68,-510,DeckZ),V(96,-415,Eave),Tone);
        Mass(CabinFront,V(68,-650,DeckZ),V(96,-510,DeckZ+104.),Tone);
        Mass(CabinFront,V(68,-650,DeckZ+214.),V(96,-510,Eave),Tone);
        Rest(CabinFront,{SternDeck[1]});
        // The corner between the two doors, with the lintels of both.
        CabinPost=Kit.Panel(Part::Timber);
        Mass(CabinPost,V(68,-225,DeckZ),V(96,-200,Eave),Tone);
        Mass(CabinPost,V(-5,-228,DeckZ),V(68,-200,Eave),Tone);
        Mass(CabinPost,V(68,-415,Lintel),V(96,-225,Eave),Wear.Batten);
        Mass(CabinPost,V(-195,-228,Lintel),V(-5,-200,Eave),Wear.Batten);
        Rest(CabinPost,{SternDeck[1]});
        CabinFore=Kit.Panel(Part::Timber);
        Mass(CabinFore,V(-452,-228,DeckZ),V(-195,-200,Eave),Tone);
        Rest(CabinFore,{SternDeck[0]});

        for(int K:{0,1})
        {
            Lookout[K]=Kit.Panel(Part::Floor);
            Mass(Lookout[K],V(-480,K?-455.:-760.,Eave),V(96,K?-200.:-455.,LookZ),PitchWood);
        }
        Rest(Lookout[0],{CabinRear[0],CabinStern,CabinFront});
        Rest(Lookout[1],{CabinRear[1],CabinFore,CabinPost});
        for(int& Id:LookoutRail)Id=Kit.Panel(Part::Timber,120);
        Balustrade(LookoutRail[0],V(-262,-206,LookZ),V(90,-206,LookZ),3);
        Rest(LookoutRail[0],{Lookout[1]});
        Balustrade(LookoutRail[1],V(90,-206,LookZ),V(90,-754,LookZ),5);
        Rest(LookoutRail[1],{Lookout[0],Lookout[1]});
        Balustrade(LookoutRail[2],V(-474,-206,LookZ),V(-474,-754,LookZ),5);
        Rest(LookoutRail[2],{Lookout[0],Lookout[1]});
        Balustrade(LookoutRail[3],V(-474,-754,LookZ),V(90,-754,LookZ),5);
        Rest(LookoutRail[3],{Lookout[0]});
        if(!Ornate)return;

        for(int K:{0,1})
        {
            const double Y0=K?-455.:-760.,Y1=K?-200.:-455.;
            Boards(Lookout[K],-480,96,Y0,Y1,LookZ+.8,11,71+K*7);
            // A cream edge with brass bolts, and moss on the weather side.
            Trim(Lookout[K],V(-487,Y0,Eave-3.),V(-480,Y1,LookZ+1.2),Wear.Stripe);
            Trim(Lookout[K],V(96,Y0,Eave-3.),V(103,Y1,LookZ+1.2),Wear.Stripe);
            Moss(Lookout[K],V(-487,Y0+10.,Eave-2.),V(-487,Y1-10.,Eave-2.),V(-1,0,0),30,9,151+K*31);
            for(int J=0;J<4;++J)Stud(Lookout[K],V(103,FMath::Lerp(Y0,Y1,(J+.5)/4.),Eave+11.));
            for(double X:{-330.,-196.,-62.})Trim(Lookout[K],V(X-7.,FMath::Max(Y0,-732.),Eave-13.),V(X+7.,FMath::Min(Y1,-228.),Eave+1.),Umber);
        }
        Trim(Lookout[0],V(-487,-767,Eave-3.),V(103,-760,LookZ+1.2),Wear.Stripe);
        Trim(Lookout[1],V(-268,-200,Eave-3.),V(103,-193,LookZ+1.2),Wear.Stripe);
        Moss(Lookout[1],V(-250,-193,Eave-2.),V(90,-193,Eave-2.),V(0,1,0),26,11,211);
        Lantern(Lookout[0],V(-250,-560,Eave+1.),6.,15.);
        Lantern(Lookout[1],V(-10,-290,Eave+1.),6.,15.);
    }

    // ---- Flights --------------------------------------------------------
    // All three are straight, open to the sky and about 31 degrees steep. Each has a
    // level deck or landing two metres deep at its head.
    void Flights()
    {
        Gangway=Kit.Stairs(V(920,-320,0),Circle*.5,600,DeckZ,230,DeckWood[2],Umber);
        for(const double Y:{-421.,-219.})
        {
            Mass(Gangway,V(630,Y-10.,-24),V(650,Y+10.,146),LogWood[1]);
            Mass(Gangway,V(420,Y-10.,-24),V(440,Y+10.,272),LogWood[1]);
        }
        int GangwayRail[2]={};
        for(int K:{0,1})
        {
            const double Y=-320.+Way(K)*120.;
            GangwayRail[K]=Kit.Panel(Part::Timber,130);
            Balustrade(GangwayRail[K],V(906,Y,8.4),V(324,Y,357.6),5);
            Mass(GangwayRail[K],V(914,Y-11.,-24),V(936,Y+11.,122),Umber);
            Mass(GangwayRail[K],V(310,Y-11.,DeckZ-30.),V(332,Y+11.,DeckZ+112.),Umber);
            Rest(GangwayRail[K],{Gangway});
        }

        BoatStair=Kit.Stairs(V(-602,-260,0),Circle*.25,600,DeckZ,216,DeckWood[1],Umber);
        for(const double X:{-700.,-504.})Mass(BoatStair,V(X-10.,50,-24),V(X+10.,70,168),LogWood[1]);
        const int Props=Kit.Panel(Part::Timber,200);
        for(const double Y:{362.,524.})Bulk(Props,V(-713,Y-13.,-24),V(-687,Y+13.,DeckZ-SlabZ));
        Landing=Kit.Panel(Part::Floor);
        Mass(Landing,V(-716,340,DeckZ-SlabZ),V(-480,545,DeckZ),PitchWood);
        Rest(Landing,{Props,ForeDeck[0]});
        const int BoatRail=Kit.Panel(Part::Timber,130);
        Balustrade(BoatRail,V(-715,-246,8.4),V(-715,338,358.8),5);
        Balustrade(BoatRail,V(-489,-246,8.4),V(-489,40,180),2);
        Rest(BoatRail,{BoatStair});
        const int LandingRail=Kit.Panel(Part::Timber,130);
        Balustrade(LandingRail,V(-711,346,DeckZ),V(-711,540,DeckZ),2);
        Balustrade(LandingRail,V(-711,540,DeckZ),V(-492,540,DeckZ),2);
        Rest(LandingRail,{Landing});

        DeckStair=Kit.Stairs(V(-370,320,DeckZ),-Circle*.25,520,LookZ-DeckZ,186,DeckWood[0],Umber);
        Rest(DeckStair,{ForeDeck[0],Lookout[1]});
        // Rope lockers fill the wedge below it, where nobody could stand.
        for(int J=0;J<3;++J)Mass(DeckStair,V(-461,170.-60.*J,DeckZ),V(-280,230.-60.*J,DeckZ+30.+36.*J),Wear.Hull[J]);
        const int DeckRail=Kit.Panel(Part::Timber,130);
        Balustrade(DeckRail,V(-271,306,368.4),V(-271,-194,668.4),4);
        Balustrade(DeckRail,V(-469,215,423),V(-469,-194,668.4),3);
        Rest(DeckRail,{DeckStair});
        if(!Ornate)return;

        for(int K:{0,1})
        {
            const double Y=-320.+Way(K)*120.;
            for(double Z:{114.,126.})Trim(GangwayRail[K],V(911,Y-14.,Z-3.),V(939,Y+14.,Z+1.),Z<120.?Umber:Brass);
            Jar(GangwayRail[K],V(925,Y,127),17,50,16,5,true);
            Trim(GangwayRail[K],V(307,Y-14.,DeckZ+110.),V(335,Y+14.,DeckZ+116.),Brass);
            Knob(GangwayRail[K],V(321,Y,DeckZ+124.),10.,BrassPale,14);
        }
        for(double X:{640.,430.})Trim(Gangway,V(X-8.,-431,X>500.?96.:210.),V(X+8.,-209,X>500.?110.:224.),Umber);
        Moss(Gangway,V(900,-435.6,-2),V(330,-435.6,340),V(0,-1,0),24,14,241);
        Moss(BoatStair,V(-710.6,-230,6),V(-710.6,330,342),V(-1,0,0),24,14,263);
        Boards(Landing,-716,-480,340,545,DeckZ+.8,5,97);
        Trim(Landing,V(-722,338,DeckZ-27.),V(-716,551,DeckZ+1.2),Wear.Stripe);
        Trim(Landing,V(-722,545,DeckZ-27.),V(-480,551,DeckZ+1.2),Wear.Stripe);
        Moss(Landing,V(-700,551,DeckZ-26.),V(-490,551,DeckZ-26.),V(0,1,0),28,8,281);
        for(const double Y:{362.,524.})
        {
            Vase(Props,V(-700,Y,0),{{21.,-8.,MossDeep},{18.,26.,MossMid},{16.,26.,LogWood[1]},{14.5,200.,LogWood[0]},{17.,DeckZ-SlabZ,LogWood[0]}},9);
            Lashing(Props,V(-700,Y,204),14.2,3.6,2,Hemp,9);
        }
        Stay(Props,V(-700,362,140),V(-700,524,300),6.,LogWood[1],8);
        for(int J=0;J<3;++J)
        {
            const double Y=200.-60.*J,Z=DeckZ+15.+18.*J;
            Trim(DeckStair,V(-280,Y-26.,DeckZ+3.),V(-277.6,Y+26.,DeckZ+27.+36.*J),Tinted(Wear.Hull[J],1.18));
            // A turned pull on the door of each locker.
            Vase(DeckStair,V(-277.6,Y-17.,Z),{{1.7,-.4,Tinted(Brass,.6)},{1.3,1.8,Tinted(Brass,.8)},{3.1,3.2,Brass},{3.3,4.8,BrassPale},{0.,6.2,Brass}},8,FQuat(V::RightVector,Circle*.25));
        }
    }

    // ---- Roof of the lookout --------------------------------------------
    // Each edition has one of its own: a mossy gable swept up into horns, an upturned
    // skiff, or a hipped roof with a lantern on top. On its surface, Side is -1 towards
    // the stern and 1 towards the terrace, U runs from the back at -1 to the front at 1
    // and W climbs from the eave at 0 to the ridge at 1. Boards and body both follow it.
    static constexpr double RoofX=-192.,RoofY=-607.;
    V RoofAt(double Side,double U,double W) const
    {
        const double Far=FMath::Abs(U),Climb=FMath::Clamp(W,0.,1.),Tip=FMath::Square(FMath::Max(0.,Far-.6)/.4);
        if(Which==0)
            return V(RoofX+330.*U,RoofY+Side*205.*(1.-W),950.+222.*FMath::Pow(Climb,1.45)+46.*Tip*(.35+.65*Climb));
        if(Which==1)
        {
            // The skiff is pointed at the street end and has a flat transom behind.
            const double Broad=205.*(1.-(U>0.?.96:.5)*FMath::Pow(Far,3.5)),Bend=Climb*Circle*.25;
            return V(RoofX+U*(330.-46.*Climb),RoofY+Side*Broad*cos(Bend),948.+215.*sin(Bend)+40.*Tip*(1.-Climb));
        }
        return V(RoofX+U*(330.-150.*W),RoofY+Side*205.*(1.-W),950.+210.*FMath::Pow(Climb,1.2)+22.*Tip*(1.-Climb));
    }
    // Lapped courses over Where(S,T). S runs to the left for someone who looks at them
    // from outside and T climbs. Strakes keep one colour from end to end.
    void Shingles(int Id,int Courses,int Lanes,V Out,TFunctionRef<V(double,double)> Where,bool Strakes,int Seed)
    {
        for(int J=0;J<Courses;++J)
        {
            Sheet(Id,1,Lanes,[&](double U,double W){return Where(W,(J+U)/Courses)+Out*(1.-U);},
                [&](int,int Lane)
                {
                    const double Chance=Grain(Seed+J*13+Lane*7);
                    const int Pick=Strakes?(Chance>.88?J+1:J)%3:int(Chance*2.99);
                    return Tinted(Wear.Roof[Pick],.92+.15*Grain(Seed+J*5+Lane*3));
                });
            if(J)Sheet(Id,1,Lanes,[&](double U,double W){return Where(W,double(J)/Courses)+Out*U;},
                [&](int,int){return Tinted(Wear.Roof[2],.5);});
        }
    }
    void Roofing()
    {
        const double Span=Which==1?150.:189.;
        for(int K:{0,1})
        {
            const double X=K?56.:-440.;
            RoofPost[K]=Kit.Panel(Part::Timber,170);
            for(int S:{0,1})
            {
                const double Y=RoofY+Way(S)*127.5;
                Bulk(RoofPost[K],V(X-9.,Y-9.,LookZ),V(X+9.,Y+9.,936));
            }
            Mass(RoofPost[K],V(X-9.,RoofY-Span,934),V(X+9.,RoofY+Span,952),Umber);
            Rest(RoofPost[K],{Lookout[0]});
        }
        static constexpr double Cuts[]={-.93,-.36,.36,.93};
        for(int K:{0,1})
        {
            const double Side=Way(K);
            Slope[K]=Kit.Panel(Part::Roof);
            for(int J=0;J<3;++J)for(int Row:{0,1})
            {
                const double A=Cuts[J+K],B=Cuts[J+1-K],Low=.5*Row,High=Low+.5;
                Slat(Slope[K],RoofAt(Side,A,Low),RoofAt(Side,B,Low),RoofAt(Side,B,High),RoofAt(Side,A,High),12.);
            }
            Rest(Slope[K],{RoofPost[0],RoofPost[1]});
        }
        const int Top=Slope[1];
        Chord(Top,RoofAt(1.,-.8,1.)-Lift(8.),RoofAt(1.,.8,1.)-Lift(8.),6.);
        // Both ends. They are upright boards, or slopes as well on the hipped roof.
        const double Inset=Which==2?1.:.82;
        auto EndAt=[&](double E,double S,double T)
        {
            return FMath::Lerp(RoofAt(-1.,E*Inset,T),RoofAt(1.,E*Inset,T),E>0.?S:1.-S);
        };
        for(int K:{0,1})
        {
            const double E=Way(K);
            Gable[K]=Kit.Panel(Part::Roof,140);
            for(int Row:{0,1})
            {
                const double Low=Row?.5:.02,High=Row?.94:.5;
                Slat(Gable[K],EndAt(E,0.,Low),EndAt(E,1.,Low),EndAt(E,1.,High),EndAt(E,0.,High),10.);
            }
            Rest(Gable[K],{RoofPost[K]});
        }
        if(!Ornate)return;

        for(int K:{0,1})
        {
            const double X=K?56.:-440.;
            for(int S:{0,1})
            {
                const V Foot(X,RoofY+Way(S)*127.5,LookZ);
                Vase(RoofPost[K],Foot,{{13.,0.,Umber},{13.,12.,Umber},{9.5,18.,Wear.Batten},{8.5,220.,Wear.Batten},{13.,263.,Umber}},8);
                Lashing(RoofPost[K],Foot+Lift(188.),8.3,3.,2,Hemp,8);
                Stay(RoofPost[K],Foot+Lift(224.),Foot+V(0.,-Way(S)*46.,266.),4.6,Umber,6);
                Pole(RoofPost[K],Foot+Lift(276.),RoofAt(Way(S),(X-RoofX)/330.,.62)-Lift(10.),5.5,Umber,6);
            }
        }
        for(int K:{0,1})
        {
            const double Side=Way(K);
            const int Id=Slope[K];
            auto Skin=[&](double S,double T){return RoofAt(Side,Side*(1.-2.*S),T);};
            Shingles(Id,7,9,V(0.,Side*5.,4.),Skin,Which==1,K*200+11);
            // Lining and rafters inside, and the plate that lies on the tie beams.
            Sheet(Id,4,6,[&](double U,double W){return Skin(1.-W,U)-V(0.,Side*7.,8.);},
                [&](int Row,int){return Tinted(PitchWood,1.15+.12*(Row%2));});
            for(int J=0;J<5;++J)
            {
                const double U=-.84+.42*J;
                Tube(Id,4,5,[&](double T){return RoofAt(Side,U,T*.97)-V(0.,Side*9.,11.);},[](double){return 4.5;},[&](double){return Umber;},1);
            }
            const double Plate=RoofY+Side*127.5;
            Trim(Id,V(-472,Plate-7.,951),V(72,Plate+7.,965),Umber);
            Moulding(Id,10,Fascia,true,-Side,Wear.Stripe,[&](double T){return RoofAt(Side,T*2.-1.,0.)-Lift(5.);},3);
            Moss(Id,RoofAt(Side,-.72,0.)+V(0.,Side*6.,4.),RoofAt(Side,.62,0.)+V(0.,Side*6.,4.),V(0.,Side,0.),Which==0?26.:20.,Which==0?16:9,311+K*41);
        }
        for(int K:{0,1})
        {
            const double E=Way(K);
            const int Id=Gable[K];
            if(Which==2)
            {
                Shingles(Id,7,5,V(E*5.,0.,4.),[&](double S,double T){return EndAt(E,S,T*.985);},false,K*90+7);
                for(double Side:{-1.,1.})
                    Tube(Id,5,7,[&](double T){return RoofAt(Side,E,T)+Lift(3.);},[](double){return 6.5;},[&](double){return Wear.Stripe;},1);
                continue;
            }
            Sheet(Id,3,9,[&](double U,double W){return EndAt(E,W,.02+.965*U);},
                [&](int,int Lane){return Lane%2?Wear.Wall:Tinted(Wear.Wall,.86);});
            // The bow of the skiff hides its own bulkhead.
            if(Which==1 && K)continue;
            Porthole(Id,FFace(EndAt(E,.5,.4)+V(E*6.,0.,0.),K?0.:Circle*.5),V(0.),28.,JadePale);
            for(double Side:{-1.,1.})
                Tube(Id,7,7,[&](double T){return RoofAt(Side,E,T)+Lift(1.);},[](double){return 7.;},[&](double){return Wear.Stripe;},1);
        }

        const V Peak=RoofAt(1.,Which==2?0.:.45,1.);
        if(Which==0)
        {
            auto Horn=[&](double T){return RoofAt(1.,T*2.24-1.12,1.)+Lift(3.);};
            Tube(Top,18,8,Horn,[](double T){return 11.-5.5*FMath::Abs(2.*T-1.);},[&](double){return Wear.Batten;});
            for(double T:{0.,1.})Ball(Top,Horn(T),V(10),BrassPale,10);
        }
        else if(Which==1)
        {
            // Keel and stem, with a brass shoe where they meet.
            Tube(Top,8,8,[&](double T){return RoofAt(1.,T*2.-1.,1.)+Lift(4.);},[](double){return 8.5;},[&](double){return Wear.Stripe;},1);
            Tube(Top,10,8,[&](double T){return FMath::Lerp(RoofAt(-1.,1.,1.-T),RoofAt(1.,1.,1.-T),.5)+V(5.,0.,0.);},[](double T){return 8.5+3.*T;},
                [&](double){return Wear.Stripe;},2);
            Ball(Top,RoofAt(1.,1.,1.)+V(5,0,4),V(12),BrassPale,10);
        }
        else
        {
            Tube(Top,4,8,[&](double T){return RoofAt(1.,T*2.-1.,1.)+Lift(3.);},[](double){return 8.;},[&](double){return Wear.Stripe;},3);
            Vase(Top,Peak-Lift(18.),{{40.,0.,Umber},{40.,26.,Umber},{40.,26.,Wear.Stripe},{47.,26.,Wear.Stripe},{47.,34.,Wear.Stripe},{28.,34.,Wear.Stripe},
                {28.,34.,JadeMid},{28.,88.,JadePale},{28.,88.,Umber},{58.,86.,Umber},{58.,86.,Wear.Roof[0]},{30.,106.,Wear.Roof[1]},{11.,134.,Wear.Roof[2]},
                {8.,144.,Brass},{0.,150.,Brass}},12);
            for(int J=0;J<4;++J)
            {
                const V Out=Compass((J+.5)*Circle*.25)*31.;
                Stay(Top,Peak+Out+Lift(14.),Peak+Out+Lift(72.),2.8,Brass,5);
            }
            Kit.Kindle(Top,Kit.At(Peak+Lift(42.)),26.,0x6ff0b4);
        }
        // The brass firefly, which turns up on every one of these roofs.
        const V Perch=Peak+Lift(Which==2?160.:42.);
        Stay(Top,Peak+Lift(Which==2?126.:0.),Perch,2.6,Brass,6);
        Firefly(Top,FFace(Perch,0.),1.55);
        for(double U:{-.42,.42})Lantern(Top,RoofAt(1.,U,1.)-Lift(5.),42.,16.);
    }

    // ---- Rigging --------------------------------------------------------
    // Small lights on a cord between two parts of the building. The cord is cut as
    // soon as one of them breaks.
    void Festoon(int A,int B,V From,V To,double Sag,int Count)
    {
        const int Id=Kit.Tether(A,B);
        if(!Ornate)return;
        Rope(Id,From,To,Sag,2.,Coal,10,4);
        for(int J=0;J<Count;++J)
        {
            const double T=(J+.6)/(Count+.2);
            const V Hook=FMath::Lerp(From,To,T)-Lift(4.*Sag*T*(1.-T));
            const Paint& Paper=Glowing[(J+Which)%3];
            Vase(Id,Hook-Lift(44.),{{0.,.6,Paper},{6.,0.,Brass},{8.4,2.,Paper},{12.7,11.,Paper},{13.6,19.,Paper},{11.6,28.,Paper},{6.6,35.4,Paper},{4.5,36.2,Brass},{1.4,44.,Brass}},7);
            if(J%2==0)Kit.Kindle(Id,Kit.At(Hook-Lift(24.)),13.,Wear.Wick);
        }
    }
    // A streamer on the trade wind, which blows the same way all over the island.
    void Pennant(int Id,V Knot,double Long,double Half,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr int Parts=6;
        const V Wind=Kit.Heading.UnrotateVector(V(.912,.41,0.));
        auto Spot=[&](int J,double Edge)
        {
            const double T=double(J)/Parts;
            return Knot+Wind*(Long*T)+Lift(Edge*Half*(1.-.72*T)-.17*Long*T*T+8.*T*sin(6.*T));
        };
        auto& Mesh=Kit.Ribbon(Id);
        for(int J=0;J<Parts;++J)
        {
            const int First=Mesh.P.Num();
            Mesh.Quad(Kit.At(Spot(J,-1.)),Kit.At(Spot(J,1.)),Kit.At(Spot(J+1,1.)),Kit.At(Spot(J+1,-1.)),Tone);
            for(int K=0;K<4;++K)Mesh.UV[First+K].X=2.2*(K>1?J+1:J)/Parts;
        }
    }
    // The figurehead, a young fern that has not unrolled yet. It is dark at the stem and pale at
    // the heart, with a rib along its back, a fold inside the curl and a leaf at every step.
    void Crozier(int Id)
    {
        if(!Ornate)return;
        constexpr int Rows=28,Sides=10;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn();
        auto Onward=[](double T){return (CurlAt(T+.004)-CurlAt(T-.004)).GetSafeNormal();};
        for(int J=0;J<=Rows;++J)
        {
            // Rows crowd towards the heart, where it turns the fastest.
            const double S=double(J)/Rows,Along=S*(1.45-.45*S),T=FMath::Lerp(Joint,1.,Along),R=CurlGirth(T);
            const V Here=CurlAt(T),Ahead=Onward(T),Back(0.,Ahead.Z,-Ahead.Y);
            const Paint Flesh=Along<.45?Mixed(Umber,MossMid,Along/.45):Mixed(MossMid,MossPale,(Along-.45)/.55);
            const int Row=Mesh.P.Num();
            for(int K=0;K<Sides;++K)
            {
                // The first corner is the rib and the sixth is the fold.
                const double A=K*Circle/Sides,Full=K==0?1.17:K==Sides/2?.84:1.;
                const V Out=Back*cos(A)+V(-sin(A),0.,0.);
                // Beside the rib the skin dips a little before it rises.
                const V Lit=K==1?Back*.62+V(-.78,0.,0.):K==Sides-1?Back*.62+V(.78,0.,0.):Out;
                Mesh.Vertex(Kit.At(Here+Out*(R*Full)),Pose.RotateVector(Lit),K==0?Mixed(Flesh,MossPale,.55):K==Sides/2?Tinted(Flesh,.6):Flesh);
                if(!J)continue;
                const int Prior=Row-Sides,Next=(K+1)%Sides;
                Mesh.Tri(Prior+K,Row+Next,Prior+Next);
                Mesh.Tri(Prior+K,Row+K,Row+Next);
            }
        }
        Ball(Id,CurlAt(1.),V(14.5),MossPale,10);
        for(int J=0;J<11;++J)
        {
            const double T=.34+.032*J,R=CurlGirth(T);
            const V Here=CurlAt(T),Ahead=Onward(T),Back(0.,Ahead.Z,-Ahead.Y);
            for(const double Side:{-1.,1.})
            {
                const V Root=Here+Back*(R*.62)+V(Side*R*.55,0.,0.),Tip=Root+Back*29.+Ahead*20.+V(Side*19.,0.,0.);
                Blade(Id,Root,Tip,Ahead,FVector2D(9.,10.5),.34,Back*4.-Ahead*3.,J%2?MossPale:MossMid);
            }
        }
    }
    void Rigging()
    {
        Mast=Kit.Panel(Part::Timber,260);
        Bulk(Mast,V(KeelX-15.,MastY-15.,DeckZ),V(KeelX+15.,MastY+15.,1180));
        Rest(Mast,{Terrace[0],Terrace[1],ForeDeck[0],ForeDeck[1]});
        Topmast=Kit.Panel(Part::Timber,110);
        Bulk(Topmast,V(KeelX-7.,MastY-7.,1180),V(KeelX+7.,MastY+7.,1478));
        Rest(Topmast,{Mast});
        // A wide ring of lanterns around the mast is the crown of the terrace.
        const int Halo=Kit.Panel(Part::Prop,120);
        const V Hub(KeelX,MastY,985.);
        for(int J=0;J<8;++J)Chord(Halo,Hub+Compass(J*Circle*.125)*210.,Hub+Compass((J+1)*Circle*.125)*210.,5.);
        Rest(Halo,{Mast});

        // The last of the deck, one step up, is part of the stem.
        Stem=Kit.Panel(Part::Timber,220);
        const double Steps[]={1040.,1080.,1120.,1172.};
        for(int J=0;J<3;++J)
        {
            const double Half=HalfAt(Steps[J+1])+3.;
            Bulk(Stem,V(KeelX-Half,Steps[J],J<2?344.:372.),V(KeelX+Half,Steps[J+1],386));
        }
        for(int J=0;J<3;++J)Chord(Stem,CurlAt(Joint*J/3.),CurlAt(Joint*(J+1)/3.),24.);
        Rest(Stem,{BowDeck[1]});
        Curl=Kit.Panel(Part::Timber,150);
        for(int J=0;J<10;++J)
        {
            const double T0=FMath::Lerp(Joint,1.,J*.1),T1=FMath::Lerp(Joint,1.,(J+1)*.1);
            Chord(Curl,CurlAt(T0),CurlAt(T1),CurlGirth(T0)*.8);
        }
        Rest(Curl,{Stem});
        // The great jar hangs from the lowest point of the curl, clear of every head.
        GreatJar=Kit.Panel(Part::Glass,150);
        const V Foot(KeelX,1045.,640.);
        constexpr double Girth=88.,Tall=235.;
        Bulk(GreatJar,Foot+V(-62,-62,0),Foot+V(62,62,176));
        Bulk(GreatJar,Foot+V(-42,-42,176),Foot+V(42,42,Tall));
        Rest(GreatJar,{Curl});

        const V Truck(KeelX,MastY,1140.);
        Festoon(Mast,Curl,Truck+V(0,14,0),CurlAt(.5)+Lift(20.),130.,7);
        Festoon(Mast,Slope[1],Truck-V(0,14,0),RoofAt(1.,.34,1.),84.,5);
        const int Shroud=Kit.Tether(Mast,FrontSide[2]);
        if(!Ornate)return;

        const V Heel(KeelX,MastY,DeckZ);
        Vase(Mast,Heel,{{30.,0.,Umber},{30.,12.,Umber},{24.,18.,Brass},{24.,26.,Brass},{18.5,30.,LogWood[2]},{18.,150.,LogWood[2]},{18.,150.,Wear.Stripe},
            {17.6,196.,Wear.Stripe},{17.6,196.,LogWood[2]},{14.5,758.,LogWood[2]},{14.5,758.,Wear.Hull[2]},{14.,816.,Wear.Hull[2]},{19.,818.,Brass},
            {19.,830.,Brass},{8.,834.,Brass}},14);
        Lashing(Mast,Heel+Lift(92.),17.9,4.4,3,Hemp,14);
        Vase(Mast,Heel,{{19.,80.,Umber},{30.,80.,Umber},{31.4,83.5,Umber},{30.,87.,Umber},{19.,87.,Umber}},14);
        for(int J=0;J<6;++J)
        {
            const V Out=Compass(J*Circle/6.)*26.5;
            Pole(Mast,Heel+Out+Lift(70.),Heel+Out+Lift(101.),1.9,BrassPale,5);
        }
        Vase(Topmast,V(KeelX,MastY,1178),{{8.8,0.,Umber},{8.,20.,Umber},{5.,292.,Umber},{9.,294.,Brass},{9.,302.,Brass},{0.,308.,Brass}},8);
        Ball(Topmast,V(KeelX,MastY,1488),V(8),BrassPale,8);
        Pennant(Topmast,V(KeelX,MastY,1436),240,27,Wear.Cloth);
        Pennant(Topmast,V(KeelX,MastY,1368),128,16,Cream);

        Hoop(Halo,Hub,210,5.5,Brass,40,4);
        Hoop(Halo,Hub-Lift(10.),206,3.,Hemp,32,3);
        Vase(Halo,Hub+Lift(136.),{{14.,0.,Brass},{20.,4.,Brass},{20.,16.,Brass},{14.,20.,Brass}},14);
        for(int J=0;J<8;++J)
        {
            const V Out=Compass(J*Circle*.125);
            Stay(Halo,Hub+Out*210.,Hub+Out*17.+Lift(146.),1.8,Coal,4);
            Lantern(Halo,Hub+Compass((J+.5)*Circle*.125)*206.,9.,15.,10);
        }

        // Rope ladder from the mast to the rail in front.
        const V Head=Truck+V(13,0,-46);
        auto Eye=[&](int J){return HullAt(1.,212.+50.*J,1.)+V(-6.,0.,6.);};
        for(int J=0;J<3;++J)
        {
            Rope(Shroud,Head,Eye(J),0.,2.3,Hemp,1);
            Ball(Shroud,Eye(J)+Lift(7.),V(6),Umber,8);
        }
        for(int J=0;J<9;++J)
        {
            const double T=.24+.08*J;
            Stay(Shroud,FMath::Lerp(Head,Eye(0),T),FMath::Lerp(Head,Eye(2),T),1.5,Hemp,4);
        }

        Tube(Stem,10,12,[&](double T){return CurlAt(T*Joint);},[&](double T){return CurlGirth(T*Joint)+10.*FMath::Square(1.-T);},
            [&](double T){return Mixed(Wear.Hull[1],Umber,T);},1);
        Sheet(Stem,3,4,[&](double U,double W)
        {
            const double Y=FMath::Lerp(1040.,1180.,U);
            return V(KeelX+(W*2.-1.)*(HalfAt(Y)-3.),Y,386.8);
        },[&](int Row,int Lane){return Tinted(DeckWood[(Lane+Row)%3],.95+.12*Grain(Row*5+Lane));});
        Trim(Stem,V(KeelX-186.,1035,DeckZ),V(KeelX+186.,1041,387.6),Wear.Stripe);
        Crozier(Curl);
        Hoop(Curl,CurlAt(Joint),CurlGirth(Joint)+2.,5.4,Brass,20);

        Jar(GreatJar,Foot,Girth,Tall,24,14,true);
        Hoop(GreatJar,Foot+Lift(3.),Girth*.7,5.,Brass,28);
        for(int J=0;J<8;++J)
        {
            // Fishing net around the glass, as on a float.
            const double A=(J/2)*Circle*.25,Twist=J%2?1.1:-1.1;
            Tube(GreatJar,9,4,[&](double T)
            {
                const double Rise=.02+.83*T;
                return Foot+Compass(A+Twist*T)*(Girth*JarGirth(Which,Rise)+3.)+Lift(Tall*Rise);
            },[](double){return 2.4;},[&](double){return Hemp;},1);
        }
        Hoop(GreatJar,Foot+Lift(257.),22.,3.2,Brass,16,5,FQuat(V::ForwardVector,Circle*.25));
        // A few fireflies never went in.
        auto& Swarm=Kit.Ribbon(GreatJar);
        for(int J=0;J<14;++J)
        {
            const V Here=Foot+Compass(J*2.4)*(104.+76.*Grain(J*3+2))+Lift(260.*Grain(J*5+3)-6.);
            const int First=Swarm.P.Num();
            Swarm.Globe(Kit.At(Here),V(2.7),Spark,4);
            for(int K=First;K<Swarm.P.Num();++K)Swarm.UV[K].X=.7+.6*Grain(J+9);
        }
    }

    // ---- Around the boat ------------------------------------------------
    // The kitchen chimney climbs past the stern as the stack of a river boat.
    void Chimney()
    {
        const int Base=Kit.Panel(Part::Masonry);
        Bulk(Base,V(120,-880,-24),V(260,-740,210));
        Bulk(Base,V(150,-745,118),V(214,-690,196));
        int Pipe[2]={};
        for(int K:{0,1})
        {
            Pipe[K]=Kit.Panel(Part::Prop,K?110:140);
            Bulk(Pipe[K],V(164,-841,K?700.:206.),V(216,-789,K?1166.:700.));
            Rest(Pipe[K],{K?Pipe[0]:Base});
        }
        if(!Ornate)return;

        static constexpr double Course[][2]={{-24.,74.},{44.,70.},{98.,72.},{152.,68.}};
        for(int J=0;J<4;++J)
            Trim(Base,V(190.-Course[J][1],-810.-Course[J][1],Course[J][0]),V(190.+Course[J][1],-810.+Course[J][1],J<3?Course[J+1][0]:208.),Stone[J%3]);
        for(int J=0;J<14;++J)
        {
            // Single stones stand proud of the three sides that can be seen.
            const FFace F(V(190,-810,0),(J%3-2)*Circle*.25);
            const double Y=-42.+84.*Grain(J*3+1),Z=8.+40.*(J%5)+10.*Grain(J),Wide=13.+8.*Grain(J*7);
            Trim(Base,F,V(60,Y-Wide,Z),V(78,Y+Wide,Z+20.+8.*Grain(J*5)),Tinted(Stone[(J+1)%3],.9+.25*Grain(J*11)));
        }
        Trim(Base,V(112,-888,204),V(268,-732,220),Stone[1]);
        Trim(Base,V(146,-746,114),V(218,-689,200),Stone[2]);
        Moss(Base,V(268,-880,219),V(268,-740,219),V(1,0,0),30,7,401);
        Moss(Base,V(120,-888,219),V(260,-888,219),V(0,-1,0),30,7,419);

        const V Foot(190,-815,0);
        Vase(Pipe[0],Foot,{{42.,219.,BrassOld},{42.,232.,Brass},{31.,240.,Coal},{30.,520.,Coal},{30.,520.,Wear.Stripe},{30.,574.,Wear.Stripe},
            {30.,574.,Coal},{30.,694.,Coal},{35.,694.,Brass},{35.,704.,Brass},{29.,708.,Brass}},12);
        for(const double Z:{322.,438.})
        {
            Lashing(Pipe[0],Foot+Lift(Z-3.4),30.,3.4,1,Brass,12);
            Trim(Pipe[0],V(184,-790,Z-3.),V(196,-764,Z+3.),Brass);
        }
        // Its crown opens like a flower, with the glow of the fire inside.
        Vase(Pipe[1],Foot,{{30.,702.,Coal},{29.,950.,Coal},{29.,950.,Wear.Hull[2]},{29.,1010.,Wear.Hull[2]},{29.,1010.,Coal},{28.,1106.,Coal},
            {33.,1108.,Brass},{36.,1122.,Brass},{54.,1160.,Brass},{54.,1160.,BrassPale},{47.,1160.,BrassPale},{47.,1160.,Coal},{24.,1118.,Ember},{0.,1116.,Ember}},12);
        for(const double Z:{820.,1020.})Lashing(Pipe[1],Foot+Lift(Z-3.4),28.6,3.4,1,Brass,12);
        for(int J=0;J<12;++J)
        {
            // Every petal grows out of the lip and curls away from the fire. Both of its sides show.
            const V Out=Compass(J*Circle/12.);
            Blade(Pipe[1],Foot+Out*46.+Lift(1150.),Foot+Out*70.+Lift(1196.),Out^V::UpVector,FVector2D(10.,12.5),.45,Lift(2.5)-Out*3.,J%2?Brass:BrassPale);
        }
    }

    // The paddle wheel came off when the boat was hauled out, and stands on trestles.
    void Paddles()
    {
        const int Wheel=Kit.Panel(Part::Timber,230);
        const V Axle(KeelX,-962,226);
        constexpr double Rim=186.,Half=165.;
        static constexpr double Size[][2]={{70.,180.},{130.,130.},{180.,70.}};
        for(const auto& S:Size)Bulk(Wheel,Axle-V(Half,S[0],S[1]),Axle+V(Half,S[0],S[1]));
        for(const double X:{-182.,182.})for(int K:{0,1})
            Chord(Wheel,V(KeelX+X,Axle.Y+Way(K)*118.,-20.),V(KeelX+X,Axle.Y+Way(K)*8.,Axle.Z+8.),9.);
        if(!Ornate)return;

        Pole(Wheel,Axle-V(200,0,0),Axle+V(200,0,0),9.,Coal,8);
        const FQuat Aside(V::RightVector,Circle*.25);
        for(const double X:{-156.,0.,156.})
        {
            Hoop(Wheel,Axle+V(X,0,0),Rim-13.,6.,X==0.?Umber:Wear.Stripe,30,4,Aside);
            // The hubs at both sides are turned. The one between them can hardly be seen.
            if(X==0.)Pole(Wheel,Axle-V(8,0,0),Axle+V(8,0,0),27.,Brass,10);
            else Vase(Wheel,Axle+V(X,0,0),{{8.,-10.,Brass},{22.,-9.,Brass},{27.,-5.5,Brass},{27.,5.5,Brass},{22.,9.,Brass},{8.,10.,Brass}},16,Aside);
        }
        for(int J=0;J<10;++J)
        {
            const FFace F(Axle,FQuat(V::ForwardVector,J*Circle*.1+.12));
            const double Chance=Grain(J*3+2);
            Trim(Wheel,F,V(-Half,Rim-50.,-3.6),V(Half,Rim,3.6),Chance>.7?Wear.Hull[J%3]:Mixed(DeckWood[J%3],MossDeep,Chance<.3?.45:0.));
            for(const double X:{-156.,156.})Trim(Wheel,F,V(X-3.8,20.,-3.8),V(X+3.8,Rim-22.,3.8),Umber);
            // Moss grows on the boards that never turn under any more.
            const double Up=sin(J*Circle*.1+.12);
            if(Up>.25)Moss(Wheel,F.At(V(-150.,Rim-4.,0.)),F.At(V(150.,Rim-4.,0.)),F.Turn.GetAxisY(),20.+20.*Up,9,431+J*13);
        }
        for(const double X:{-182.,182.})
        {
            for(int K:{0,1})
                Pole(Wheel,V(KeelX+X,Axle.Y+Way(K)*118.,-12.),V(KeelX+X,Axle.Y-Way(K)*8.,Axle.Z+20.),9.,LogWood[1],7);
            Stay(Wheel,V(KeelX+X,Axle.Y-80.,74.),V(KeelX+X,Axle.Y+80.,74.),6.,LogWood[0],6);
            // Stays to the stern, where the shaft once came out.
            Pole(Wheel,Axle+V(X,0,4),V(KeelX+X,-768,300),6.,Umber,6);
            Vase(Wheel,Axle+V(X*.95,0,0),{{8.,0.,Brass},{15.,1.5,Brass},{15.,17.5,Brass},{12.,22.,Brass},{8.,23.7,Brass}},12,X>0.?Aside:Aside.Inverse());
        }
        Lantern(Wheel,V(KeelX-196.,Axle.Y,Axle.Z-6.),5.,15.);
    }

    // Shingles over the kitchen door, and striped cloth over the window of the bar.
    void Shades()
    {
        const int Canopy=Kit.Panel(Part::Roof,120);
        const V Eave[]={V(-640,-340,276),V(-640,-580,276)},Root[]={V(-466,-340,334),V(-466,-580,334)};
        Slat(Canopy,Eave[0],Eave[1],Root[1],Root[0],8.);
        Rest(Canopy,{RearSide[0]});
        const int Awning=Kit.Panel(Part::Prop,70);
        Slat(Awning,V(452,188,268),V(452,452,268),V(291,452,300),V(291,188,300),4.);
        Rest(Awning,{FrontSide[2]});
        if(!Ornate)return;

        auto Skin=[&](double S,double T){return FMath::Lerp(FMath::Lerp(Eave[0],Eave[1],S),FMath::Lerp(Root[0],Root[1],S),T);};
        Shingles(Canopy,5,6,V(-3,0,4),Skin,false,461);
        Sheet(Canopy,1,1,[&](double U,double W){return Skin(1.-W,U)-Lift(8.);},[&](int,int){return Umber;});
        Trim(Canopy,V(-647,-586,264),V(-637,-334,280),Wear.Stripe);
        Moss(Canopy,V(-647,-580,279),V(-647,-340,279),V(-1,0,0),20,9,467);
        for(const double Y:{-566.,-354.})
        {
            Pole(Canopy,V(-424,Y,265),V(-624,Y,274),5.,Umber,6);
            Stay(Canopy,V(-540,Y,268),V(-540,Y,304),4.,Umber,5);
        }
        Lantern(Canopy,V(-600,-566,272),2.,14.);

        // The cloth is fixed to the hull and to a brass bar on two arms.
        Stay(Awning,V(450,184,266),V(450,456,266),3.2,Brass,7);
        for(const double Y:{190.,450.})
        {
            Stay(Awning,V(266,Y,270),V(450,Y,266),2.6,Brass,6);
            const bool Low=Y<300.;
            Knob(Awning,V(450,Low?181.:459.,266),6.,BrassPale,10,FQuat(V::ForwardVector,Circle*(Low?.25:-.25)));
        }
        auto& Cloth=Kit.Ribbon(Awning);
        constexpr int Stripes=8;
        auto Fold=[&](double Y,double T)
        {
            // Beyond 1 it hangs down as a fringe.
            if(T>1.)return V(454,Y,268.-22.*(T-1.));
            return V(FMath::Lerp(291.,454.,T),Y,FMath::Lerp(301.,270.,T)-9.*sin(T*Circle*.5));
        };
        for(int J=0;J<Stripes;++J)
        {
            const double Y0=FMath::Lerp(188.,452.,double(J)/Stripes),Y1=FMath::Lerp(188.,452.,(J+1.)/Stripes);
            static constexpr double Row[]={0.,.5,1.,2.},Give[]={0.,.16,.02,.3};
            for(int K=0;K<3;++K)
            {
                const double Nip=K==2?4.:0.;
                const int First=Cloth.P.Num();
                Cloth.Quad(Kit.At(Fold(Y0+Nip,Row[K+1])),Kit.At(Fold(Y1-Nip,Row[K+1])),Kit.At(Fold(Y1,Row[K])),Kit.At(Fold(Y0,Row[K])),J%2?Linen:Wear.Cloth);
                for(int C=0;C<4;++C)Cloth.UV[First+C].X=Give[C<2?K+1:K];
                // The cloth sags in one curve, so light runs on over the seam in the middle.
                for(int C=0;K<2 && C<4;++C)
                    Cloth.N[First+C]=Kit.Turn().RotateVector(V(31.+4.5*Circle*cos(Row[C<2?K+1:K]*Circle*.5),0.,163.).GetSafeNormal());
            }
        }
    }

    // ---- Small things that are used again and again ---------------------
    // A flower for boxes and pots, which breaks with them. Its head nods the way that the stem
    // leans. A petal is dark at the heart, broad in the middle and round at its pale end, and its
    // edges droop, so it has a light and a dark half. Two folded leaves arch away from the foot.
    void Bloom(int Id,V Foot,double Tall,double R,const Paint& Tone,int Seed)
    {
        if(!Ornate)return;
        const double Bearing=Grain(Seed)*Circle;
        const V Ahead=Compass(Bearing),Beside=Compass(Bearing+Circle*.25),Head=Foot+Ahead*(Tall*.2)+Lift(Tall);
        Stay(Id,Foot,Head,.8,MossMid,3);
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn(),Nod=FQuat::FindBetweenNormals(V::UpVector,(V::UpVector+Ahead*.5).GetSafeNormal());
        auto Corner=[&](V At,V Look,const Paint& Coat){Mesh.Vertex(Kit.At(At),Pose.RotateVector(Look.GetSafeNormal()),Coat);};
        for(const double S:{-1.,1.})
        {
            // Root, both edges, the rib between them and the tip. Its upper side is towards the stem.
            const V Tip=Foot+Beside*(S*Tall*.42)+Lift(Tall*(.5+.2*S*Grain(Seed+1))),Run=(Tip-Foot).GetSafeNormal(),Top=(Ahead^Run)*S;
            const V Rib=FMath::Lerp(Foot,Tip,.45)+Top*(Tall*.1),Edge=Ahead*(S*Tall*.12),Fold=Top*(Tall*.04);
            const Paint& Leafy=S>0.?MossPale:MossMid;
            const int Root=Mesh.P.Num();
            Corner(Foot,Top-Run*.3,Tinted(Leafy,.5));
            Corner(Rib+Edge+Fold,Top-Ahead*(S*.5),Leafy);
            Corner(Rib-Edge+Fold,Top+Ahead*(S*.5),Leafy);
            Corner(Rib,Top,Tinted(Leafy,.78));
            Corner(Tip,Top+Run*.5,Leafy);
            Mesh.Tri(Root,Root+3,Root+1);
            Mesh.Tri(Root,Root+2,Root+3);
            Mesh.Tri(Root+1,Root+3,Root+4);
            Mesh.Tri(Root+3,Root+2,Root+4);
        }
        // The outline of a petal along, across and up from the heart, in shares of the radius. A
        // gap stays between neighbours, so they never cut into each other.
        static constexpr double Petal[][3]={{.6,-.4,.16},{.97,-.2,.35},{.97,.2,.35},{.6,.4,.16}};
        const Paint Pale=Mixed(Tone,Linen,.2);
        const int Heart=Mesh.P.Num();
        Corner(Head,Nod.GetAxisZ(),Tinted(Tone,.55));
        for(int J=0;J<5;++J)
        {
            const double A=Bearing+J*Circle*.2;
            const V Out=Compass(A),Side=Compass(A+Circle*.25);
            for(int K=0;K<4;++K)
            {
                const int Here=Mesh.P.Num();
                Corner(Head+Nod.RotateVector(Out*Petal[K][0]+Side*Petal[K][1]+Lift(Petal[K][2]))*R,
                    Nod.RotateVector(Side*(1.2*Petal[K][1])-Out*.25+Lift(1.)),K%3?Pale:Tone);
                if(K)Mesh.Tri(Heart,Here,Here-1);
            }
        }
        Vase(Id,Head,{{R*.3,R*.05,Tinted(BrassPale,.75)},{0.,R*.36,BrassPale}},6,Nod);
    }
    void Stool(int Id,V Foot,double Tall)
    {
        Bulk(Id,Foot-V(12,12,4),Foot+V(12,12,Tall));
        Vase(Id,Foot,{{14.,-2.,Umber},{12.,3.,Umber},{4.6,9.,Umber},{5.4,Tall-10.,Umber}},10);
        Vase(Id,Foot,{{5.,Tall-10.,Umber},{16.4,Tall-6.5,Umber},{16.4,Tall-6.5,Wear.Cloth},{17.4,Tall-3.,Wear.Cloth},{14.6,Tall+.2,Wear.Cloth},
            {0.,Tall+1.6,Wear.Cloth}},14);
    }
    // The top of a round table, with its upper edge planed over. Its underside starts at the leg,
    // where Neck is the radius and the height of that. The wood on top stays flat.
    void Tabletop(int Id,V Foot,FVector2D Neck,double R,double Lo,double Hi,const Paint& Rim,const Paint& Face)
    {
        Vase(Id,Foot,{{Neck.X,Neck.Y,Umber},{R,Lo,Umber},{R,Lo,Rim},{R,Hi-1.8,Rim},{R-1.7,Hi,Rim},{R-1.7,Hi,Face},{0.,Hi,Face}},20);
    }
    // A brass tankard with a turned foot and a rolled lip, full to the brim. Its handle points
    // wherever somebody put it down.
    void Mug(int Id,V Foot)
    {
        Vase(Id,Foot,{{4.5,0.,Tinted(Brass,.6)},{4.9,1.2,Tinted(Brass,.94)},{4.6,9.6,Brass},{4.9,10.6,BrassPale},{4.3,11.,BrassPale},
            {4.3,11.,Linen},{2.9,12.1,Linen},{0.,12.5,Linen}},10);
        const V Grip=Compass(Circle*Grain(int(Foot.X)+3*int(Foot.Y)));
        Tube(Id,5,4,[&](double T){return Foot+Grip*(4.1+3.8*sin(.5*Circle*T))+Lift(5.6+3.3*cos(.5*Circle*T));},
            [](double){return .9;},[](double){return Brass;});
    }
    // The cork begins where the glass ends.
    void Bottle(int Id,V Foot,double S,const Paint& Tone)
    {
        Vase(Id,Foot,{{3.8*S,0.,Tinted(Tone,.6)},{4.*S,10.6*S,Tone},{1.6*S,16.6*S,Tone},{1.5*S,19.8*S,Tone},{1.5*S,19.8*S,LogEnd},
            {1.6*S,22.4*S,LogEnd},{0.,23.*S,LogEnd}},7);
    }
    // A row of bottles and jars, no two neighbours alike.
    void Stock(int Id,V From,V To,int Count,int Seed)
    {
        if(!Ornate)return;
        const Paint Tones[]={JadeMid,Amber,Coral,BrassOld,Plaid};
        for(int J=0;J<Count;++J)
        {
            const V Foot=FMath::Lerp(From,To,(J+.5)/Count);
            const double Chance=Grain(Seed+J*3);
            if(Chance>.68)Jar(Id,Foot,6.2,17.,9,0,false);
            else Bottle(Id,Foot,.85+.4*Chance,Tones[(J+Seed)%5]);
        }
    }
    // A bowl of glazed clay with a turned foot and a rolled lip, and food heaped in it.
    void Dish(int Id,V Foot,double R,const Paint& Food)
    {
        Vase(Id,Foot,{{R*.47,0.,Tinted(Cream,.6)},{R*.53,R*.05,Tinted(Cream,.8)},{R*.8,R*.13,Tinted(Cream,.95)},{R*.96,R*.26,Cream},{R,R*.35,Cream},
            {R*.95,R*.37,LogEnd},{R*.85,R*.25,Tinted(LogEnd,.84)}},14);
        Grown(Id,Foot,{{R*.92,R*.235,Tinted(Food,.66)},{R*.66,R*.42,Tinted(Food,.92)},{R*.34,R*.53,Food},{0.,R*.56,Food}},4,.07,Foot.X);
    }
    // A sack of meal, tied at the neck and slumped on its foot. Half is how far it reaches to each
    // side, and it leans the way that Bearing looks.
    void Sack(int Id,V Foot,FVector2D Half,double Tall,double Bearing,const Paint& Cloth)
    {
        // A share of Half, a share of Tall, the depth of the folds and the light of each row.
        static constexpr double Rows[][4]={{.86,0.,0.,.66},{1.02,.15,0.,.92},{.97,.44,.02,1.},{.63,.73,.1,1.02},{.2,.87,.2,.62},{.37,1.04,.22,1.06}};
        const V Slump=Compass(Bearing)*(.12*Tall);
        Soft(Id,5,12,true,[&](int J,int K)
        {
            // Its plan is a little square, since it stands among others.
            auto Full=[](double S){return FMath::Sign(S)*FMath::Pow(FMath::Abs(S),.82);};
            const double A=K*Circle/12.,Reach=Rows[J][0]*(K%2?1.:1.-Rows[J][2]);
            return Foot+V(Half.X*Reach*Full(cos(A)),Half.Y*Reach*Full(sin(A)),Tall*Rows[J][1])+Slump*FMath::Square(Rows[J][1]);
        },[&](int J,int K){return Tinted(Cloth,Rows[J][3]*(K%2?1.:1.-1.2*Rows[J][2]));});
        Vase(Id,Foot+Slump*FMath::Square(.87)+Lift(.87*Tall),{{3.,-1.2,Umber},{4.1,0.,Umber},{3.,1.2,Umber}},8);
    }
    // A head of cabbage. Five loose leaves wrap its heart and peel away at the rim, and a pale rib
    // runs up each of them.
    void Cabbage(int Id,V Foot,double R)
    {
        // How far out the heart lies at any height, both as shares of R.
        auto Girth=[](double Z){return .92*FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(Z/.83-1.)));};
        Vase(Id,Foot,{{Girth(.1)*R,.1*R,Tinted(MossPale,.7)},{Girth(.42)*R,.42*R,Tinted(MossPale,.8)},{Girth(.83)*R,.83*R,Tinted(MossPale,.86)},
            {Girth(1.24)*R,1.24*R,MossPale},{Girth(1.56)*R,1.56*R,Tinted(MossPale,1.08)},{0.,1.66*R,Tinted(MossPale,1.08)}},10);
        for(int J=0;J<5;++J)Soft(Id,3,4,false,[&](int Row,int K)
        {
            // One edge of a leaf lies over its neighbour and the other is tucked in.
            const double T=Row/3.,U=.5*K-1.,Z=.06+1.2*T*(1.-.16*U*U);
            return Foot+Compass(.6+J*Circle*.2+.74*U)*(R*(Girth(Z)+.06+.04*U+.17*T*T*T))+Lift(R*Z);
        },[&](int Row,int K){return K==2?Tinted(MossPale,.82+.08*Row):Mixed(MossMid,MossPale,.08+.26*Row);});
    }
    // A brass ladle on the edge of the hood. Its bowl looks at the cook, and is Deep.
    void Ladle(int Id,V Hook,double Deep,const Paint& Tone)
    {
        const V Heart=Hook-Lift(33.);
        Vase(Id,Heart,{{0.,-Deep,Tinted(Tone,.7)},{3.5,-.74*Deep,Tinted(Tone,.9)},{5.1,-.1*Deep,Tone},{5.5,.8,BrassPale},{4.9,.7,Tone},
            {4.9,.7,Tinted(Tone,.7)},{2.8,-.5*Deep,Tinted(Tone,.5)},{0.,-.72*Deep,Tinted(Tone,.42)}},10,FQuat::FindBetweenNormals(V::UpVector,V(0.,.96,.28)));
        // The handle is let into its rim. The upper end is bent back over the brass of the hood.
        const V Marks[]={Heart+V(0.,-1.6,4.6),Heart+V(0.,-.2,12.),Heart+V(0.,.4,20.),Heart+V(0.,.4,28.),Heart+V(0.,-.4,34.4),Heart+V(0.,-4.6,35.2)};
        Tube(Id,5,4,[&](double T){return Through(Marks,T);},[](double T){return 1.3-.5*T;},[](double){return BrassPale;});
    }

    // ---- Street ---------------------------------------------------------
    // Two lamp posts with a string of lights between them mark the way in. The other
    // things stand well beside it.
    void Street()
    {
        int Post[2]={};
        for(int K:{0,1})
        {
            Post[K]=Kit.Panel(Part::Timber,130);
            const V Foot(1010.,Way(K)*150.,0.);
            Bulk(Post[K],Foot-V(9,9,24),Foot+V(9,9,346));
            if(!Ornate)continue;
            Vase(Post[K],Foot,{{24.,-6.,Stone[2]},{21.,14.,Stone[0]},{21.,14.,MossMid},{12.,20.,MossDeep},{10.5,24.,LogWood[1]},{8.5,346.,LogWood[1]},
                {8.5,346.,Brass},{14.,347.,Brass},{14.,353.,Brass},{0.,362.,Brass}},12);
            const double Side=Way(K);
            Pole(Post[K],Foot+V(0,-Side*8.,304),Foot+V(0,Side*46.,322),4.4,Umber,8);
            // A bent bracket carries the arm, and keeps clear of the lantern below it.
            Crook(Post[K],4,V(1,0,0),2.6,[&](double T){return Foot+V(0.,Side*(7.+6.*T+4.*T*T),268.+66.*T-23.*T*T);},
                [&](double T){return Foot+V(0.,Side*(6.+6.*T+16.*T*T),248.+90.*T-24.5*T*T);},Umber,true);
            Lantern(Post[K],Foot+V(0,Side*42.,320),4.,18.,14);
            Lashing(Post[K],Foot+Lift(114.),9.5,3.8,3,Hemp,12);
        }
        Festoon(Post[0],Post[1],V(1010,-150,340),V(1010,150,340),20.,5);

        // Tables made of old barrels, for those who drink outside.
        const V Spot[]={V(600,362,0),V(806,604,0)};
        for(int K:{0,1})
        {
            const int Table=Kit.Panel(Part::Prop,110);
            const V Foot=Spot[K];
            Barrel(Table,Foot,31.,84.,DeckWood[K+1],.5,false);
            for(int J=0;J<3;++J)Stool(Table,Foot+Compass(J*Circle/3.+.7+K)*72.,50.);
            if(!Ornate)continue;
            Tabletop(Table,Foot,FVector2D(24.,83.),44.,83.,89.,LogEnd,DeckWood[2]);
            Jar(Table,Foot+Lift(89.),8.5,25.,10,3,true);
            for(int J=0;J<3;++J)Mug(Table,Foot+Compass(J*2.2+K)*27.+Lift(89.));
        }

        // A leaky skiff that is now a flower bed.
        const int Skiff=Kit.Panel(Part::Timber,120);
        const FFace Bed(V(372,872,0),1.16);
        Bulk(Skiff,Bed,V(-84,-36,-6),V(84,36,44));
        Bulk(Skiff,Bed,V(-116,-17,4),V(116,17,48));
        // Crates of supplies behind the kitchen.
        const int Goods=Kit.Panel(Part::Timber,130);
        const V Box[][2]={{V(-716,-724,-6),V(-626,-640,78)},{V(-616,-734,-6),V(-540,-662,62)},{V(-708,-716,78),V(-646,-656,132)}};
        for(const auto& B:Box)Bulk(Goods,B[0],B[1]);
        Barrel(Goods,V(-574,-624,0),27,74,DeckWood[0],.5,true);
        if(!Ornate)return;

        auto Flank=[&](double Side,double U,double W)
        {
            const double Fill=1.-FMath::Pow(FMath::Abs(U),2.6);
            return Bed.At(V(126.*U*(.88+.12*W),Side*47.*FMath::Max(0.,Fill)*(.62+.38*W),-4.+W*(48.+15.*U*U)));
        };
        for(const double Side:{-1.,1.})
        {
            for(int K=0;K<3;++K)
                Sheet(Skiff,1,6,[&](double U,double W){return Flank(Side,Side*(1.-2.*W)*.985,(K+U)/3.)+Bed.Turn.RotateVector(V(0.,Side*2.6*(1.-U),0.));},
                    [&](int,int Lane){return Mixed(K==1?Wear.Stripe:Wear.Hull[(Lane+K)%3],MossDeep,K==0?.4:0.);});
            Rail(Skiff,8,4.,3.,Umber,[&](double T){return Flank(Side,(T*2.-1.)*.985,1.)+Lift(1.);});
        }
        Sheet(Skiff,8,1,[&](double U,double W){return FMath::Lerp(Flank(1.,(U*2.-1.)*.96,.8),Flank(-1.,(U*2.-1.)*.96,.8),W);},[&](int,int){return MossDeep;});
        for(int J=0;J<19;++J)
        {
            const double U=-.82+1.64*(J+.5)/19.,Broad=(1.-FMath::Pow(FMath::Abs(U),2.6))*34.;
            const Paint& Tone=J%4==0?Linen:J%4==1?Coral:J%4==2?Wear.Cloth:BrassPale;
            Bloom(Skiff,Bed.At(V(118.*U,Broad*(2.*Grain(J*7+3)-1.),34.)),24.+16.*Grain(J),9.+3.*Grain(J*3),Tone,J*5+3);
        }

        for(int J=0;J<3;++J)
        {
            const V Lo=Box[J][0],Hi=Box[J][1],Mid=(Lo+Hi)*.5;
            Trim(Goods,Lo+V(2.5,2.5,0),Hi-V(2.5,2.5,2.5),DeckWood[J]);
            for(const double Z:{Lo.Z+(J<2?6.:0.),Hi.Z-10.})Trim(Goods,V(Lo.X,Lo.Y,Z),V(Hi.X,Hi.Y,Z+10.),Umber);
            Trim(Goods,V(Mid.X-5.,Lo.Y-1.,Lo.Z+4.),V(Mid.X+5.,Hi.Y+1.,Hi.Z+.6),Umber);
        }
        // Green bottles in straw stick out of the smaller crate.
        for(int J=0;J<5;++J)Bottle(Goods,V(-604.+13.*J,-698.+14.*Grain(J+2),50),1.15,J%2?JadeMid:BrassOld);
    }

    // ---- Rooms ----------------------------------------------------------
    // Cooks work between the range, the table and the hatch. The strip along the back
    // stays empty, because a crate from the cabin above may come down there.
    void Kitchen()
    {
        const int Range=Kit.Panel(Part::Masonry,210);
        Bulk(Range,V(60,-692,-24),V(216,-600,94));
        Bulk(Range,V(66,-692,94),V(210,-676,200));
        Bulk(Range,V(66,-692,200),V(210,-612,262));
        const int Table=Kit.Panel(Part::Prop,120);
        Bulk(Table,V(-70,-590,-6),V(40,-492,86));
        const int Counter=Kit.Panel(Part::Timber,150);
        Bulk(Counter,V(-340,-250,-24),V(-110,-190,104));
        const int Keg=Kit.Panel(Part::Prop,100);
        Barrel(Keg,V(186,-232,0),31.,88.,DeckWood[1],0.,true);
        if(!Ornate)return;

        // The range: a stone hearth, an iron top, and a hood banded with brass.
        Trim(Range,V(62,-691,-12),V(214,-602,86),Stone[0]);
        for(int J=0;J<8;++J)
        {
            const double X=J%2?192.+6.*Grain(J):78.-6.*Grain(J),Z=4.+20.*(J/2);
            Trim(Range,V(X-13.,-606,Z),V(X+13.,-597,Z+15.),Stone[(J+1)%3]);
        }
        Trim(Range,V(57,-692,86),V(219,-596,94),Coal);
        Leaf(Range,V(100,-600.6,12),V(100,-600.6,62),V(176,-600.6,62),V(176,-600.6,12),Ember);
        for(const double X:{100.,176.})Trim(Range,V(X-4.,-604,8),V(X+4.,-596,66),Brass);
        Trim(Range,V(94,-604,62),V(182,-595,70),Brass);
        for(int J=0;J<4;++J)Pole(Range,V(106.+18.*J,-600,18.+3.*(J%2)),V(118.+18.*J,-597,30.+4.*(J%3)),4.5,Umber,5);
        Kit.Kindle(Range,Kit.At(V(138,-574,52)),20.,0xff7a2e);
        Trim(Range,V(68,-692,92),V(208,-677,200),Stone[2]);
        const V Mouth(138,-652,0);
        for(int J=0;J<2;++J)
            Trim(Range,Mouth+V(-72.+18.*J,-40.+3.*J,J?226.:200.),Mouth+V(72.-18.*J,40.-10.*J,J?262.:226.),J?BrassOld:Brass);
        Trim(Range,Mouth+V(-34,-38,260),Mouth+V(34,10,DeckZ-SlabZ+1.),BrassOld);
        Trim(Range,Mouth+V(-74,-41,197),Mouth+V(74,42,203),BrassPale);
        // A cauldron, and a pan of something green. Both have a rolled brass lip.
        Vase(Range,V(100,-642,94),{{14.6,0.,Tinted(Coal,.7)},{21.6,2.3,Tinted(Coal,.86)},{25.9,8.2,Coal},{27.2,16.6,Coal},{26.,25.,Coal},{23.2,32.4,Tinted(Coal,.8)},
            {23.2,32.4,Tinted(Brass,.7)},{25.7,33.9,Brass},{26.2,35.7,BrassPale},{24.9,37.2,BrassPale},{22.4,36.8,Brass},{20.8,32.,Tinted(Brass,.6)},
            {20.8,32.,Tinted(Amber,.75)},{0.,33.4,Amber}},20);
        Vase(Range,V(164,-630,94),{{13.4,0.,Tinted(Coal,.7)},{15.7,.7,Coal},{16.8,2.8,Coal},{17.,6.,Coal},{17.,6.,Brass},{17.8,6.9,BrassPale},{17.2,7.8,BrassPale},
            {16.,7.3,Brass},{15.4,5.2,Tinted(Brass,.6)},{15.4,5.2,Tinted(MossPale,.6)},{9.6,6.,MossPale},{0.,5.7,MossPale}},18);
        // Its handle climbs out of the side in brass, and ends in a wooden grip.
        const V Shank[]={V(178.4,-622.8,99.),V(184.6,-619.7,102.8),V(191.8,-616.1,104.6)},Grip[]={V(191.,-616.5,104.5),V(199.,-612.5,105.3),V(207.,-608.5,105.6)};
        Tube(Range,2,6,[&](double T){return Through(Shank,T);},[](double T){return 1.5-.2*T;},[](double){return Brass;});
        Tube(Range,2,6,[&](double T){return Through(Grip,T);},[](double T){return T>.2 && T<.8?2.3:1.8;},[](double){return Umber;},3);
        // Ladles and flat skimmers take turns along the hood.
        for(int J=0;J<4;++J)Ladle(Range,V(92.+30.*J,-608,202),J%2?2.2:4.6,J%2?Brass:BrassPale);

        // The work table, in the middle of everything.
        Trim(Table,V(-74,-594,78),V(44,-488,86),LogEnd);
        Trim(Table,V(-66,-586,22),V(36,-496,28),DeckWood[1]);
        for(const double X:{-64.,34.})for(const double Y:{-584.,-498.})Trim(Table,V(X-5.,Y-5.,-4),V(X+5.,Y+5.,79),Umber);
        Trim(Table,V(-22,-562,86),V(26,-528,89),Umber);
        // Three tomatoes on the board, each under a green star. Beside them are a cabbage and a squash.
        for(int J=0;J<3;++J)
        {
            const V Foot(-12.+13.*J,-548.+9.*(J%2),88.6);
            const Paint Ripe=Tinted(Coral,.92+.07*J);
            Grown(Table,Foot,{{3.2,0.,Tinted(Ripe,.66)},{6.2,2.9,Tinted(Ripe,.92)},{6.6,6.2,Ripe},{4.8,9.7,Tinted(Ripe,1.05)},{1.,9.3,Tinted(Ripe,.8)}},4,.08,J);
            Soft(Table,1,10,true,[&](int Row,int K)
            {
                return Foot+(Row?Lift(11.6):Compass(J+K*Circle*.1)*(K%2?1.1:3.8)+Lift(K%2?10.3:9.9));
            },[](int Row,int){return Row?MossPale:MossDeep;});
        }
        Cabbage(Table,V(-46,-566,85),13.);
        Grown(Table,V(-50,-536,85.6),{{5.2,0.,Tinted(Amber,.6)},{8.8,3.4,Tinted(Amber,.9)},{9.4,7.8,Amber},{7.6,12.2,Amber},{3.6,14.3,Amber},{1.3,13.2,Tinted(Amber,.7)}},5,.13);
        Vase(Table,V(-50,-536,98.4),{{1.7,0.,MossDeep},{1.1,2.4,MossMid},{1.6,4.2,MossPale},{0.,4.5,MossPale}},5);
        Dish(Table,V(14,-508,86),12.,Coral);
        Dish(Table,V(-24,-508,86),12.,MossPale);
        for(int J=0;J<3;++J)Sack(Table,V(-42.+29.*J,-541,27.6),FVector2D(14.,17.),31.,1.1+2.3*J,J%2?LogEnd:Linen);
        // Pans swing over it on a bar that hangs from the deck.
        const int Above=SternDeck[1];
        for(const double X:{-60.,30.})Stay(Above,V(X,-541,DeckZ-SlabZ+2.),V(X,-541,298),1.8,Brass,5);
        Vase(Above,V(-72,-541,298),{{0.,-1.4,Brass},{2.1,-.8,Brass},{2.9,.8,Brass},{2.9,113.2,Brass},{2.1,114.8,Brass},{0.,115.4,Brass}},8,FQuat(V::RightVector,Circle*.25));
        for(int J=0;J<5;++J)
        {
            const double X=-62.+23.*J,Size=9.+3.*Grain(J*5+2);
            // The bottom turns up into the side in one curve, and the lip is rolled. Inside they are
            // black, with a flat floor.
            Vase(Above,V(X,-538,277.-Size),{{0.,0.,Brass},{Size*.88,0.,Brass},{Size*1.07,1.6,Brass},{Size*1.14,4.4,Brass},{Size*1.17,5.2,BrassPale},{Size*1.11,5.7,BrassPale},
                {Size*1.11,5.7,Coal},{Size*1.02,2.8,Coal},{Size*.84,1.3,Tinted(Coal,.8)},{0.,1.1,Tinted(Coal,.8)}},14,FQuat(V::ForwardVector,Circle*.25));
            // An iron handle comes out of the side and ends in a hook over the bar.
            const V Marks[]={V(X,-541.6,277.85),V(X,-539.2,283.2),V(X,-537.2,290.),V(X,-536.9,297.),V(X,-539.4,302.1),V(X,-543.8,301.6),V(X,-545.3,297.6)};
            Tube(Above,6,4,[&](double T){return Through(Marks,T);},[](double T){return 1.3-.45*T;},[](double){return Coal;},2);
        }

        // Plates wait on the counter below the hatch.
        for(int J=0;J<6;++J)
            Trim(Counter,V(-338.+38.*J,-248,-6),V(-302.+38.*J,-192,98),Tinted(Wear.Wall,.8+.16*(J%2)));
        // The top runs on through the hatch as its sill.
        Trim(Counter,V(-346,-256,97),V(-104,-182,105),LogEnd);
        Trim(Counter,V(-329,-184,98),V(-131,-155,105.6),LogEnd);
        const Paint Meals[]={Coral,MossPale,Amber,Plaid};
        for(int J=0;J<4;++J)Dish(Counter,V(-316.+44.*J,-218.+10.*(J%2),105),13.,Meals[J]);
        // A bell for the cook, on a turned foot.
        Vase(Counter,V(-130,-206,105),{{7.8,0.,Tinted(Umber,.8)},{7.8,1.3,Umber},{6.2,2.1,Umber}},14);
        Vase(Counter,V(-130,-206,105),{{6.5,1.6,Tinted(BrassPale,.6)},{6.6,3.,BrassPale},{5.5,6.6,BrassPale},{2.4,8.6,BrassPale},{.9,9.4,Tinted(Brass,.6)},{1.7,10.4,BrassPale},
            {0.,11.2,BrassPale}},14);
        // Of a pile of plates only the top one shows more than its lip. They were not put down with care.
        const FRing Plate[]={{7.,0.,Tinted(Cream,.6)},{12.,3.2,Cream,.4},{11.6,4.1,Linen},{9.,3.2,Linen},{0.,2.6,Linen}};
        for(int J=0;J<4;++J)Vase(Counter,V(-130,-234,105.+4.*J)+Compass(2.4*J)*.7,Plate,J<3?3:5,16);
        Trim(Partition[0],V(-334,-216,232),V(-126,-188,237),Umber);
        Stock(Partition[0],V(-330,-203,237),V(-130,-203,237),11,503);
        for(const double X:{-322.,-138.})Stay(Partition[0],V(X,-213,234),V(X,-186,209),2.6,Brass,5);
        // The tap of the keg comes out of a turned plate, clear of the lower hoop. It has a wooden key.
        const V Outlet(186,-261,34);
        Vase(Keg,Outlet,{{4.5,0.,Brass},{4.3,2.6,BrassPale},{2.,3.8,Brass}},9,FQuat(V::ForwardVector,Circle*.25));
        Tap(Keg,Outlet,V(0,-1,0),13.,10.);
        Vase(Keg,Outlet-V(0,6.6,0),{{1.7,0.,Brass},{1.1,4.,Brass},{1.1,4.,Umber},{2.5,6.,Umber},{2.1,9.,Umber},{0.,9.8,Umber}},8);
        // Two strings of onions on the wall beside the back door, each on a peg of its own.
        for(int K:{0,1})
        {
            const double Y=-330.+34.*K;
            Pole(RearWall[1],V(-382,Y,212),V(-370,Y,214),1.5,Umber,5);
            Rope(RearWall[1],V(-373,Y,214),V(-373,Y,K?166.:153.),0.,1.,Hemp,1,3);
        }
        for(int J=0;J<7;++J)
        {
            // They are tied in by their necks, to one side of the string and the other in turn.
            const double Y=-330.+(J/4)*34.,Z=196.-13.*(J%4),Side=Way(J%2);
            const Paint& Peel=J<4?LogEnd:Plaid;
            Vase(RearWall[1],V(-374,Y+Side*1.6,Z),{{0.,-5.6,Tinted(Peel,.66)},{3.6,-4.8,Tinted(Peel,.84)},{5.9,-1.,Peel},{4.7,2.8,Peel},{1.7,5.,Tinted(Peel,1.06)},
                {.9,7.8,Tinted(Hemp,.8)}},8,FQuat(V::ForwardVector,Side*.3));
        }
    }

    // The bar serves the room on one side and the street through its long window.
    void Taproom()
    {
        const int Bar=Kit.Panel(Part::Timber,170);
        Bulk(Bar,V(150,170,-24),V(222,440,104));
        for(int J=0;J<3;++J)Stool(Bar,V(110,215.+90.*J,0),62.);
        const int Table=Kit.Panel(Part::Prop,110);
        const V Round(-300,400,0);
        Bulk(Table,Round-V(38,38,6),Round+V(38,38,78));
        Stool(Table,V(-306,470,0),48.);
        Stool(Table,V(-364,386,0),48.);
        if(!Ornate)return;

        for(int J=0;J<9;++J)Trim(Bar,V(151,170.+30.*J+.8,-6),V(158,200.+30.*J-.8,97),Wear.Hull[J%3]);
        Trim(Bar,V(158,170,-6),V(221,178,97),Umber);
        Trim(Bar,V(158,432,-6),V(221,440,97),Umber);
        Trim(Bar,V(147,166,12),V(152,444,20),Wear.Stripe);
        Trim(Bar,V(141,162,97),V(224,448,105),LogEnd);
        Pole(Bar,V(138,174,22),V(138,436,22),2.8,Brass,7);
        for(const double Y:{190.,305.,420.})Stay(Bar,V(138,Y,22),V(154,Y,26.6),2.2,Brass,5);
        // Three taps between two jars, on a pipe that is domed at both ends. Each has a turned foot,
        // and a wooden handle with a small paper light on it.
        Vase(Bar,V(196,268,134),{{0.,-2.6,Brass},{2.9,-1.9,Brass},{4.2,.4,Brass},{4.2,73.6,Brass},{2.9,75.9,Brass},{0.,76.6,Brass}},10,
            FQuat(V::ForwardVector,-Circle*.25));
        for(int J=0;J<3;++J)
        {
            const double Y=278.+27.*J;
            Vase(Bar,V(196,Y,104),{{5.2,0.,Brass},{4.9,2.4,BrassPale},{3.1,4.6,BrassPale},{2.9,29.,BrassPale}},8);
            Tap(Bar,V(194.5,Y,133.5),V(-1,0,0),11.5,11.);
            Vase(Bar,V(188,Y,136),{{1.9,-3.2,Umber},{1.3,1.4,Umber},{2.3,6.2,Umber},{2.3,6.2,Glowing[J]},{3.7,9.8,Glowing[J]},{3.1,14.4,Glowing[J]},
                {0.,17.,Glowing[J]}},8);
        }
        Jar(Bar,V(192,196,105),13.,38.,12,4,true);
        Jar(Bar,V(192,414,105),13.,38.,12,4,true);
        for(int J=0;J<4;++J)Mug(Bar,V(160.+7.*(J%2),224.+48.*J,105));
        for(int K:{0,1})
        {
            const double Y0=K?309.:176.,Y1=K?434.:301.;
            Trim(BarWall[K],V(194,Y0,240),V(224,Y1,245),Umber);
            Stock(BarWall[K],V(207,Y0,245),V(207,Y1,245),6,521+K*19);
        }

        Vase(Table,Round,{{27.,-3.,Umber},{23.,6.,Umber},{8.,14.,Umber},{8.,62.,Umber},{20.4,72.,Umber}},12);
        Tabletop(Table,Round,FVector2D(19.6,72.),46.,72.,78.,Wear.Stripe,DeckWood[2]);
        Jar(Table,Round+Lift(78.),9.,27.,10,3,true);
        Mug(Table,Round+V(-8,30,78));
        Mug(Table,Round+V(-31,-6,78));
        Dish(Table,Round+V(22,-18,78),11.,Amber);

        // A round of darts on the back wall.
        const FFace Wall(V(-380,152,168),0.);
        const double Rings[]={31.,25.,17.,9.,3.5};
        const Paint Bands[]={Umber,Cream,Wear.Cloth,Cream,MossDeep};
        for(int J=0;J<5;++J)Disc(RearWall[2],Wall,V(0),J?5.+J*.5:0.,5.+J*.5,J?Rings[J]:33.,J?0.:31.,Bands[J],J<2?16:12);
        Disc(RearWall[2],Wall,V(0),5.,5.,31.,0.,Umber,16);
        for(int J=0;J<3;++J)
        {
            const V Point(5,-9.+8.*J,6.-9.*(J%2));
            Pole(RearWall[2],Wall.At(Point),Wall.At(Point+V(15,2,2)),.9,Brass,4);
            Spur(RearWall[2],Wall.At(Point+V(14,-3,2)),Wall.At(Point+V(14,6,2)),Wall.At(Point+V(6,1.5,2)),V::UpVector,Coral);
        }
    }

    // The captain's cabin, with the gallery outside its window.
    void Quarters()
    {
        const int Bunk=Kit.Panel(Part::Prop,120);
        Bulk(Bunk,V(-20,-732,DeckZ),V(68,-520,DeckZ+46.));
        Rest(Bunk,{SternDeck[1]});
        const int Shelf=Kit.Panel(Part::Timber,110);
        Bulk(Shelf,V(-452,-600,DeckZ),V(-412,-400,DeckZ+186.));
        Rest(Shelf,{SternDeck[0]});
        const int Beds=Kit.Panel(Part::Prop,100);
        Bulk(Beds,V(112,-744,DeckZ),V(296,-698,DeckZ+44.));
        Rest(Beds,{SternDeck[1]});
        const int Table=Kit.Panel(Part::Prop,90);
        const V Round(214,-588,DeckZ);
        Bulk(Table,Round-V(28,28,0),Round+V(28,28,74));
        Stool(Table,Round+V(-8,-64,0),46.);
        Stool(Table,Round+V(14,64,0),46.);
        Rest(Table,{SternDeck[1]});
        if(!Ornate)return;

        const V Berth(24,-626,DeckZ);
        Trim(Bunk,Berth+V(-44,-106,0),Berth+V(44,106,30),Umber);
        Trim(Bunk,Berth+V(-47,-104,6),Berth+V(-43,104,26),Wear.Hull[2]);
        Trim(Bunk,Berth+V(-40,-102,30),Berth+V(42,102,43),Linen);
        Trim(Bunk,Berth+V(-45.5,-46,28),Berth+V(43,104,47),Plaid);
        for(int J=0;J<3;++J)Trim(Bunk,Berth+V(-46.2,-30.+48.*J,27),Berth+V(43.4,-18.+48.*J,47.8),Wear.Stripe);
        Ball(Bunk,Berth+V(0,-80,48),V(31,18,9),Cream,10);
        for(const double Y:{-106.,102.})Trim(Bunk,Berth+V(-46,Y,0),Berth+V(46,Y+4.,Y<0.?84.:58.),Umber);

        Trim(Shelf,V(-452,-600,DeckZ),V(-448,-400,DeckZ+184.),Wear.Batten);
        for(const double Y:{-600.,-405.})Trim(Shelf,V(-452,Y,DeckZ),V(-411,Y+5.,DeckZ+188.),Umber);
        for(int J=0;J<5;++J)Trim(Shelf,V(-450,-597,DeckZ+4.+44.*J),V(-413,-403,DeckZ+8.+44.*J),DeckWood[J%3]);
        const Paint Covers[]={Coral,BrassOld,Plaid,Wear.Hull[0],Cream,Wear.Cloth};
        for(int J=0;J<20;++J)
        {
            // Books lean on each other on two of the boards.
            const double Y=-588.+9.*(J%10),Z=DeckZ+(J<10?52.:140.);
            Trim(Shelf,V(-444,Y,Z),V(-424,Y+7.4,Z+21.+8.*Grain(J*3)),Covers[(J*5+J/7)%6]);
        }
        Stock(Shelf,V(-431,-590,DeckZ+96.),V(-431,-412,DeckZ+96.),9,547);
        Jar(Shelf,V(-431,-448,DeckZ+140.),12.,34.,12,4,true);
        Ball(Shelf,V(-431,-452,DeckZ+66.),V(14),Wear.Hull[2],10);
        Hoop(Shelf,V(-431,-452,DeckZ+66.),15.4,1.6,Brass,14,4,FQuat(V::ForwardVector,1.1));

        // A woven mat. It is part of the floor.
        Trim(SternDeck[0],V(-262,-448,DeckZ),V(-92,-286,DeckZ+2.),Wear.Stripe);
        Trim(SternDeck[0],V(-252,-438,DeckZ),V(-102,-296,DeckZ+2.8),Plaid);
        for(const double X:{-228.,-184.,-140.})Trim(SternDeck[0],V(X,-438,DeckZ),V(X+14.,-296,DeckZ+3.4),Wear.Cloth);

        Trim(Beds,V(110,-746,DeckZ),V(298,-696,DeckZ+42.),Wear.Hull[1]);
        Trim(Beds,V(107,-749,DeckZ+36.),V(301,-693,DeckZ+44.),Wear.Stripe);
        Trim(Beds,V(114,-742,DeckZ+40.),V(294,-700,DeckZ+44.8),MossDeep);
        for(int J=0;J<13;++J)
        {
            const Paint& Tone=J%3==0?Linen:J%3==1?Wear.Cloth:Coral;
            Bloom(Beds,V(122.+13.5*J,-721.+26.*(Grain(J*3)-.5),DeckZ+44.),25.+18.*Grain(J*7),10.,Tone,J*9+5);
        }
        Vase(Table,Round,{{20.,0.,Umber},{16.,4.,Umber},{5.,9.,Umber},{5.,61.,Umber}},12);
        Tabletop(Table,Round,FVector2D(4.4,59.9),35.,69.,74.,Wear.Cloth,LogEnd);
        Mug(Table,Round+V(12,17,74));
        Mug(Table,Round+V(4,-20,74));
        Jar(Table,Round+V(-9,2,74),8.,23.,10,3,true);
    }

    // ---- Open decks -----------------------------------------------------
    // A cue: a dark butt, a long taper and a small pale tip.
    void Cue(int Id,V Butt,V Tip,const Paint& Shaft,int Sides)
    {
        const double Long=(Tip-Butt).Size();
        Vase(Id,Butt,{{0.,0.,Umber},{1.8,.6,Umber},{1.6,Long*.27,Umber},{1.6,Long*.27,Shaft},{.8,Long*.985,Shaft},{.8,Long*.985,Linen},{0.,Long,Linen}},Sides,
            FQuat::FindBetweenNormals(V::UpVector,(Tip-Butt).GetSafeNormal()));
    }
    // One rail of the billiard table. Its inner edge is Off from the middle, and it runs for Half
    // to each side of that, or further along its outer edge where it meets the next. Pairs of
    // corners share their light, so the grain of the wood still follows it.
    void Planed(int Id,V Mid,double Off,double Half,double Angle,const Paint& Tone)
    {
        if(!Ornate)return;
        static constexpr FEdge Section[]={{0.,78.,-1.,0.},{0.,84.,-1.,0.},{1.2,85.,0.,1.},{8.6,85.,0.,1.},{11.,82.4,1.,0.},{11.,74.,1.,0.},{9.6,72.,.5,-.87}};
        auto& Mesh=Kit.Art(Id);
        const FQuat Turn(V::UpVector,Angle),Pose=Kit.Turn(Turn);
        const int First=Mesh.P.Num();
        for(int K=0;K<int(UE_ARRAY_COUNT(Section));++K)
        {
            const FEdge& Each=Section[K];
            const V Lit=Pose.RotateVector(V(Each.LitOut,0.,Each.LitUp));
            for(const double S:{-1.,1.})Mesh.Vertex(Kit.At(Mid+Turn.RotateVector(V(Off+Each.Out,S*(Half+Each.Out),Each.Up))),Lit,Tone);
            if(!K)continue;
            const int Below=First+2*K-2;
            Mesh.Tri(Below,Below+3,Below+2);
            Mesh.Tri(Below,Below+1,Below+3);
        }
    }
    void Billiards()
    {
        const int Table=Kit.Panel(Part::Timber,180);
        const V Mid(120,370,DeckZ);
        Bulk(Table,Mid-V(75,135,0),Mid+V(75,135,84));
        Rest(Table,{ForeDeck[1]});
        const int Lamp=Kit.Panel(Part::Prop,100);
        Bulk(Lamp,V(113,515,DeckZ),V(127,529,DeckZ+286.));
        Rest(Lamp,{ForeDeck[1]});
        const int Bench=Kit.Panel(Part::Prop,110);
        Bulk(Bench,V(244,-150,DeckZ),V(304,60,DeckZ+46.));
        Rest(Bench,{Terrace[1]});
        if(!Ornate)return;

        // Cushions, pockets and rails are where a player would look for them.
        Trim(Table,Mid+V(-72,-132,50),Mid+V(72,132,74),Umber);
        Trim(Table,Mid+V(-77,-137,58),Mid+V(77,137,66),Wear.Stripe);
        Trim(Table,Mid+V(-65,-125,72),Mid+V(65,125,79),Wear.Felt);
        for(const double S:{-1.,1.})
        {
            for(const double E:{-1.,1.})
                Trim(Table,Mid+V(S*59.,E<0.?-116.:9.,78),Mid+V(S*65.,E<0.?-9.:116.,83.5),Tinted(Wear.Felt,.8));
            Trim(Table,Mid+V(-56,S*119.,78),Mid+V(56,S*125.,83.5),Tinted(Wear.Felt,.8));
        }
        // The rails are planed round on the outside and mitred at the corners.
        for(int J=0;J<4;++J)Planed(Table,Mid,J%2?124.:64.,J%2?64.:124.,J*Circle*.25,Umber);
        for(int J=0;J<6;++J)
        {
            const V Pocket(J%2?66.:-66.,(J/2-1)*126.,0.);
            Vase(Table,Mid+Pocket,{{11.,80.,Brass},{10.9,85.,Brass},{9.4,86.9,BrassPale},{7.6,86.4,BrassPale},{7.6,86.4,Coal},{0.,85.4,Coal}},14);
            Vase(Table,Mid+V(Pocket.X*.86,Pocket.Y*.88,0.),{{8.,0.,Brass},{7.,5.,Brass},{5.,8.,Umber},{8.6,20.,Umber},{8.4,32.,Umber},{5.4,44.,Umber},{10.,52.,Umber}},8);
        }
        const Paint Balls[]={Linen,Coral,BrassPale,JadeMid,Plaid,Amber,Cream,Wear.Hull[0]};
        for(int J=0;J<8;++J)
        {
            // Six are still set up in a triangle. The first is on its way to them and
            // the last has rolled clear.
            const int Row=J<2?1:J<4?2:3,Place=J-1-Row*(Row-1)/2;
            const V At=J==0?V(-14,-62,84):J==7?V(38,4,84):V(11.*(Place-(Row-1)*.5)+1.2*Grain(J),58.+10.*Row,84.);
            Ball(Table,Mid+At,V(4.8),Balls[J],12);
        }
        // Somebody put a cue down, with its butt on the rail and its tip on the cloth.
        Cue(Table,Mid+V(28.,-133.,87.2),Mid+V(-28.,4.,79.9),LogEnd,8);

        // Three jade shades over the cloth, on an arm of driftwood.
        const V Post(120,522,DeckZ);
        Vase(Lamp,Post,{{13.,0.,Umber},{12.,8.,Umber},{7.5,14.,LogWood[1]},{6.5,286.,LogWood[1]},{9.,288.,Brass},{0.,297.,Brass}},8);
        Pole(Lamp,Post+Lift(272.),V(120,284,DeckZ+280.),4.6,LogWood[1],8);
        Stay(Lamp,Post+Lift(212.),V(120,436,DeckZ+276.),3.6,LogWood[1],6);
        for(int J=0;J<3;++J)
        {
            const V Hook(120,296.+74.*J,DeckZ+278.);
            Stay(Lamp,Hook,Hook-Lift(56.),1.4,Coal,4);
            // A bell with a rolled lip. Players look up into it, so it has a pale lining too.
            Vase(Lamp,Hook-Lift(82.),{{5.,23.5,JadePale},{18.6,11.4,JadePale},{24.,1.4,JadePale},{24.,1.4,JadeMid},{25.4,.2,JadeMid},{24.9,2.4,JadeMid},
                {20.2,12.4,JadeDeep},{12.4,20.4,JadeDeep},{6.2,25.,JadeDeep},{6.2,25.,Brass},{5.,31.,Brass},{0.,33.,Brass}},12);
            Ball(Lamp,Hook-Lift(77.),V(8.5),Glowing[0],10);
            Kit.Kindle(Lamp,Kit.At(Hook-Lift(88.)),16.,0xffc070);
        }
        // Spare cues lean in a rack on the bulwark.
        for(const double Z:{24.,48.})Trim(FrontSide[2],V(294,246,DeckZ+Z),V(319,304,DeckZ+Z+5.),Umber);
        for(int J=0;J<4;++J)Cue(FrontSide[2],V(299,254.+14.*J,DeckZ+3.),V(306,254.+14.*J,DeckZ+104.+6.*(J%2)),J%2?LogEnd:Coral,6);

        const V Seat(274,-45,DeckZ);
        Trim(Bench,Seat+V(-30,-105,34),Seat+V(30,105,42),DeckWood[2]);
        for(const double Y:{-98.,0.,98.})Trim(Bench,Seat+V(-26,Y-5.,0),Seat+V(28,Y+5.,35),Umber);
        for(int J=0;J<3;++J)Pad(Bench,Seat+V(-28,-102.+69.*J,42),Seat+V(26,-36.+69.*J,48),J%2?Linen:Wear.Cloth);
        for(int J=0;J<2;++J)Ball(Bench,Seat+V(16,-78.+156.*J,58),V(8,17,14),J?Wear.Stripe:Plaid,10);
    }
    // The helm still stands on what was once the wheelhouse roof.
    void Watch()
    {
        const int Helm=Kit.Panel(Part::Prop,130);
        const V Foot(0,-238,LookZ);
        Bulk(Helm,Foot-V(16,14,0),Foot+V(16,14,98));
        Bulk(Helm,Foot+V(-32,-32,62),Foot+V(32,-24,126));
        Rest(Helm,{Lookout[1]});
        int Seat[2]={};
        for(int K:{0,1})
        {
            Seat[K]=Kit.Panel(Part::Prop,100);
            const double X=K?46.:-430.;
            Bulk(Seat[K],V(X-26.,-714,LookZ),V(X+26.,-560,LookZ+46.));
            Rest(Seat[K],{Lookout[0]});
        }
        if(!Ornate)return;

        Vase(Helm,Foot,{{22.,0.,Umber},{21.,8.,Umber},{12.,16.,Umber},{11.,80.,Umber},{17.,88.,Brass},{17.,98.,Brass},{0.,104.,BrassPale}},10);
        const FFace Wheel(Foot+V(0,-28,94),-Circle*.25);
        Pole(Helm,Foot+V(0,-8,94),Foot+V(0,-34,94),4.6,Brass,10);
        Ring(Helm,Wheel,V(0),32.,3.2,Umber,24,5);
        Ring(Helm,Wheel,V(2,0,0),26.,1.4,Brass,24,3);
        for(int J=0;J<8;++J)
        {
            // Each spoke is turned from one piece, down to the grip outside the rim. The king
            // spoke is brass.
            const V Out=Wheel.Turn.RotateVector(V(0,cos(J*Circle*.125),sin(J*Circle*.125)));
            const Paint& Tone=J?Umber:Brass;
            Vase(Helm,Wheel.Base,{{2.1,3.8,Tone},{1.6,30.,Tone},{1.4,35.5,Tone},{2.5,40.5,Tone},{1.9,44.5,Tone},{0.,45.6,Tone}},5,
                FQuat::FindBetweenNormals(V::UpVector,Out));
        }
        // A spyglass on the corner post of the rail, pointed down the road.
        const V Eye(90,-206,LookZ+127.);
        Stay(LookoutRail[0],Eye-Lift(17.),Eye,2.4,Brass,6);
        const FQuat Look=FQuat::FindBetweenNormals(V::UpVector,V(.88,.44,-.16).GetSafeNormal());
        Vase(LookoutRail[0],Eye-Look.GetAxisZ()*26.,{{0.,.8,JadePale},{3.4,0.,Brass},{4.,2.,Brass},{4.,22.,Brass},{5.2,22.,BrassPale},{5.2,42.,BrassPale},{6.8,42.,Brass},{7.4,66.,Brass},
            {6.,66.,JadePale},{0.,66.8,JadePale}},12,Look);

        for(int K:{0,1})
        {
            const double X=K?46.:-430.;
            Trim(Seat[K],V(X-26.,-714,LookZ+32.),V(X+26.,-560,LookZ+40.),DeckWood[1]);
            for(const double Y:{-702.,-572.})Trim(Seat[K],V(X-22.,Y-5.,LookZ),V(X+22.,Y+5.,LookZ+33.),Umber);
            for(int J=0;J<2;++J)Pad(Seat[K],V(X-24.,-712.+77.*J,LookZ+40.),V(X+24.,-639.+77.*J,LookZ+47.),J==K?Wear.Cloth:Linen);
            Ball(Seat[K],V(X+(K?14.:-14.),-690,LookZ+56.),V(8,16,13),Plaid,10);
        }
    }

    // ---- Openings and signs ---------------------------------------------
    // Frame of an opening through a wall. F lies in the outer face of that wall.
    void Casing(int Id,const FFace& F,double Y0,double Y1,double Sill,double Head,double Deep)
    {
        Trim(Id,F,V(-Deep-7.,Y0-10.,Head-5.),V(8.,Y1+10.,Head+7.),Wear.Batten);
        Trim(Id,F,V(-Deep-10.,Y0-13.,Sill-6.),V(13.,Y1+13.,Sill+3.),Umber);
        for(const double Y:{Y0,Y1})Trim(Id,F,V(-Deep-6.,Y-5.5,Sill+3.),V(7.,Y+5.5,Head-5.),Wear.Batten);
    }
    void Shutters(int Id,const FFace& F,double Y0,double Y1,double Sill,double Head)
    {
        for(const double S:{-1.,1.})
        {
            const double Near=(S<0.?Y0:Y1)+S*13.,Far=Near+S*38.;
            Trim(Id,F,V(2,Near,Sill+2.),V(7,Far,Head-2.),Wear.Stripe);
            for(const double Z:{Sill+16.,Head-24.})Trim(Id,F,V(6,Near,Z),V(9.4,Far,Z+8.),Wear.Batten);
            Ring(Id,F,V(8,(Near+Far)*.5,(Sill+Head)*.5),9.,1.8,Brass,14,4);
        }
    }
    void Facade()
    {
        if(!Ornate)return;
        const FFace Front(V(250,0,0),0.),Back(V(-410,0,0),Circle*.5),Gallery(V(96,0,0),0.);
        constexpr double Lintel=DeckZ+260.;

        // The main door is under the middle of the boat, between two lanterns.
        Trim(FrontWall[1],V(213,-117,-6),V(260,-98,HeadZ+2.),Wear.Batten);
        Trim(BarWall[0],V(213,98,-6),V(260,117,HeadZ+2.),Wear.Batten);
        Trim(DoorHead,V(212,-119,HeadZ-2.),V(261,119,HeadZ+13.),Wear.Stripe);
        for(const double S:{-1.,1.})
        {
            const int Id=S<0.?FrontWall[1]:BarWall[0];
            for(const double Z:{34.,132.,230.})Stud(Id,V(260,S*107.5,Z));
            Lantern(FrontSide[1],V(285,S*142.,291),4.,16.,14);
        }
        // Over it is the sign of the house, a jar with wings on a round board.
        {
            const int Board=FrontSide[1];
            const V Climb=HullAt(1.,0.,.7)-HullAt(1.,0.,.4),Out=(V(0,1,0)^Climb).GetSafeNormal();
            const FFace Sign(HullAt(1.,0.,.55)+Out*12.5,FRotationMatrix::MakeFromXZ(Out,Climb).ToQuat());
            Disc(Board,Sign,V(0.),-12.,0.,60.,60.,Umber,28);
            Disc(Board,Sign,V(0.),0.,0.,60.,0.,PitchWood,28);
            Ring(Board,Sign,V(0.),60.,5.5,Brass,32,5);
            Ring(Board,Sign,V(.6,0,0),49.,1.8,JadeMid,28,3);
            Jar(Board,Sign.At(V(5,0,-38)),26.,76.,16,6,true);
            for(const double S:{-1.,1.})
            {
                // A pair of wings on each side of the jar, both turned to the street. The upper one
                // sweeps up and the lower one hangs.
                const V Upright=Sign.Turn.GetAxisZ();
                Blade(Board,Sign.At(V(6,S*18.,2)),Sign.At(V(9,S*105.,44)),Upright,FVector2D(7.,18.),.56,Upright*4.,BrassPale,Out);
                Blade(Board,Sign.At(V(5,S*18.,-4)),Sign.At(V(7,S*86.,-33)),Upright,FVector2D(6.,12.5),.52,Upright*3.,Brass,Out);
            }
        }

        // One long window with a ledge, where the bar serves the street.
        for(int K:{0,1})
        {
            const int Id=BarWall[K];
            const double Y0=K?305.:170.,Y1=K?440.:305.,A=K?Y0:Y0-10.,B=K?Y1+10.:Y1,Jamb=K?Y1:Y0;
            Trim(Id,Front,V(-35,A,219),V(8,B,231),Wear.Batten);
            Trim(Id,Front,V(-37,A,107),V(36,B,115),LogEnd);
            Trim(Id,Front,V(-34,Jamb-5.5,115),V(7,Jamb+5.5,219),Wear.Batten);
            Trim(Id,Front,V(-1,Y0+3.,6),V(5,Y1-3.,96),Wear.Hull[K]);
            Trim(Id,Front,V(0,Y0+3.,46),V(6.4,Y1-3.,56),Wear.Stripe);
            // Two solid brackets carry the ledge. Their backs are let into the wall.
            for(const double Y:{Y0+26.,Y1-26.})
                Crook(Id,4,V(0,1,0),3.2,[&](double T){return Front.At(V(3.-5.*T,Y,58.+49.4*T));},
                    [&](double T){return Front.At(V(4.6+26.4*T*T*T,Y,58.+49.4*T));},Umber,false);
            for(int J=0;J<2;++J)Mug(Id,Front.At(V(16.+9.*J,FMath::Lerp(Y0,Y1,.28+.42*J),115)));
        }
        // The kitchen window, with a box of flowers.
        const int Cookhouse=FrontWall[0];
        Casing(Cookhouse,Front,-650,-480,112,224,28);
        Shutters(Cookhouse,Front,-650,-480,112,224);
        Trim(Cookhouse,Front,V(9,-646,88),V(34,-484,107),Wear.Stripe);
        Trim(Cookhouse,Front,V(12,-643,104),V(31,-487,108),MossDeep);
        for(int J=0;J<10;++J)
            Bloom(Cookhouse,Front.At(V(21.5+8.*(Grain(J*3)-.5),-637.+16.*J,107)),17.+11.*Grain(J),8.,J%3==0?Linen:J%3==1?Coral:Wear.Cloth,J*7+61);
        // Along Y this face runs the other way round.
        Casing(RearWall[3],Back,-430,-290,112,224,28);
        Shutters(RearWall[3],Back,-430,-290,112,224);

        // Back door, bow door and the way between the two rooms.
        Trim(RearWall[0],V(-420,-572,-6),V(-373,-553,HeadZ+2.),Wear.Batten);
        Trim(RearWall[1],V(-420,-367,-6),V(-373,-348,HeadZ+2.),Wear.Batten);
        Trim(BackHead,V(-421,-574,HeadZ-2.),V(-372,-346,HeadZ+13.),Wear.Stripe);
        Trim(BowWall[0],V(-192,483,-6),V(-173,529,HeadZ),Wear.Batten);
        Trim(BowWall[1],V(13,483,-6),V(32,529,HeadZ),Wear.Batten);
        Trim(BowHead,V(-194,482,HeadZ-2.),V(34,519,HeadZ+13.),Wear.Stripe);
        Trim(Partition[0],V(-67,-195,-6),V(-53,-159,HeadZ+2.),Wear.Batten);
        Trim(Partition[1],V(143,-195,-6),V(157,-159,HeadZ+2.),Wear.Batten);
        Trim(Partition[1],V(-68,-196,HeadZ-2.),V(158,-158,HeadZ+11.),Umber);

        // Knees carry the hull where it hangs out over the walls. Each leaves its post low down, and
        // bends out until its arm runs into the lowest plank.
        auto Knee=[&](int Id,double Side,double Y)
        {
            const double Wall=Side>0.?250.:-410.;
            Trim(Id,V(Wall-Side*4.,Y-7.,-6),V(Wall+Side*6.,Y+7.,214),Umber);
            const V Plank=HullAt(Side,Y,.18);
            const double Reach=Side*(Plank.X-Wall);
            auto Bend=[&](double T,FVector2D Low,FVector2D Mid,FVector2D High)
            {
                const FVector2D At=Low*((1.-T)*(1.-T))+Mid*(2.*T*(1.-T))+High*(T*T);
                return V(Wall+Side*At.X,Y,At.Y);
            };
            Crook(Id,5,V(0,1,0),6.,[&](double T){return Bend(T,FVector2D(0.,150.),FVector2D(-2.,226.),FVector2D(Reach-14.,Plank.Z+4.));},
                [&](double T){return Bend(T,FVector2D(5.,130.),FVector2D(7.,243.),FVector2D(Reach,Plank.Z));},Umber,true);
        };
        Knee(FrontWall[1],1.,-402.);
        Knee(FrontWall[1],1.,-248.);
        Knee(BarWall[1],1.,486.);
        Knee(RearWall[0],-1.,-692.);
        Knee(RearWall[1],-1.,-312.);
        Knee(RearWall[1],-1.,-90.);
        Knee(RearWall[2],-1.,110.);

        // Doors and window of the cabin.
        Trim(CabinFront,V(63,-424,DeckZ),V(102,-409,Lintel),Wear.Batten);
        Trim(CabinPost,V(63,-231,DeckZ),V(102,-216,Lintel),Wear.Batten);
        Trim(CabinPost,V(62,-426,Lintel-1.),V(104,-214,Lintel+11.),Wear.Stripe);
        Trim(CabinFore,V(-204,-233,DeckZ),V(-189,-194,Lintel),Wear.Batten);
        Trim(CabinPost,V(-11,-233,DeckZ),V(4,-194,Lintel),Wear.Batten);
        Trim(CabinPost,V(-206,-234,Lintel-1.),V(6,-192,Lintel+11.),Wear.Stripe);
        Casing(CabinFront,Gallery,-650,-510,DeckZ+104.,DeckZ+214.,28);

        // Battens over a painted skirting, and a round light in every wall.
        constexpr double Eave=LookZ-SlabZ-2.;
        for(int K:{0,1})
        {
            const double Y0=K?-480.:-760.,Y1=K?-200.:-480.;
            Trim(CabinRear[K],V(-484,Y0,DeckZ),V(-479,Y1,DeckZ+62.),Wear.Hull[1]);
            Trim(CabinRear[K],V(-486,Y0,DeckZ+60.),V(-479,Y1,DeckZ+68.),Wear.Stripe);
            for(int J=0;J<5;++J)
            {
                const double Y=FMath::Lerp(Y0,Y1,(J+.5)/5.);
                if(J!=2)Trim(CabinRear[K],V(-485,Y-4.,DeckZ),V(-479,Y+4.,Eave),Wear.Batten);
            }
            Porthole(CabinRear[K],FFace(V(-481,(Y0+Y1)*.5,DeckZ+158.),Circle*.5),V(0.),20.,Amber);
            const double Corner=K?-200.:-760.;
            Trim(CabinRear[K],V(-488,Corner-8.,DeckZ),V(-472,Corner+8.,Eave),Umber);
            Trim(K?CabinPost:CabinFront,V(88,Corner-8.,DeckZ),V(104,Corner+8.,Eave),Umber);
        }
        Trim(CabinStern,V(-472,-764,DeckZ),V(88,-759,DeckZ+62.),Wear.Hull[1]);
        Trim(CabinStern,V(-472,-766,DeckZ+60.),V(88,-759,DeckZ+68.),Wear.Stripe);
        for(int J=0;J<9;++J)
            if(J!=2 && J!=6)Trim(CabinStern,V(-440.+62.*J,-765,DeckZ),V(-432.+62.*J,-759,Eave),Wear.Batten);
        for(const double X:{-312.,-64.})Porthole(CabinStern,FFace(V(X,-761,DeckZ+158.),-Circle*.25),V(0.),20.,Amber);
        for(const auto& Run:{FVector2D(-752.,-663.),FVector2D(-497.,-424.),FVector2D(-650.,-510.)})
            Trim(CabinFront,V(95,Run.X,DeckZ),V(100,Run.Y,DeckZ+62.),Wear.Hull[1]);
        for(const double Y:{-712.,-460.})Trim(CabinFront,V(95,Y-4.,DeckZ),V(101,Y+4.,Eave),Wear.Batten);
        Trim(CabinPost,V(4,-201,DeckZ),V(88,-196,DeckZ+62.),Wear.Hull[1]);
        Trim(CabinPost,V(4,-201,DeckZ+60.),V(88,-194,DeckZ+68.),Wear.Stripe);
        Porthole(CabinPost,FFace(V(46,-199,DeckZ+158.),Circle*.25),V(0.),20.,Amber);
        Trim(CabinFore,V(-244,-201,DeckZ),V(-236,-195,Eave),Wear.Batten);
    }

    // ---- Ground ---------------------------------------------------------
    // Instanced plants stand on the terrain only, never on a part that can break, and
    // keep off the ways in.
    void Planting()
    {
        if(!Ornate)return;
        // X, Y, scale, kind.
        static constexpr double Spots[][4]={{302,-704,1.1,0},{292,-566,.8,3},{520,-478,.9,1},{706,-482,1.,0},{836,-486,.8,3},{980,-476,.9,0},{940,-176,.75,2},
            {500,-316,.8,0},{300,-160,.65,3},{306,505,.9,0},{452,540,.85,1},{1012,226,.8,2},{1012,-226,.75,3},{214,668,1.1,0},{-352,716,1.2,0},{126,1018,.9,1},
            {-296,1006,1.,0},{258,1078,.8,3},{-470,850,1.1,0},{-196,1232,.8,2},{62,1256,.9,0},{-466,318,.9,0},{-458,112,.8,1},{-784,214,1.,0},{-792,-72,.8,3},
            {-786,486,1.1,0},{-452,-172,.8,0},{-466,-646,.9,0},{-318,-796,.95,0},{-352,-1064,.9,1},{306,-838,1.05,0},{330,-934,.8,2},{186,-1016,.95,0}};
        const FName Species[]={FName(TEXT("Fern")),FName(TEXT("Butterbur")),FName(TEXT("Caltha")),FName(TEXT("Cyclamen"))};
        for(const auto& P:Spots)Kit.Site.Canopy.Add(Species[int(P[3])],Kit.At(V(P[0],P[1],-3.)),P[0]*.7+P[1]*1.3,P[2]);
    }

    // ---- Loot and ways in -----------------------------------------------
    // Four rooms, four crates. Each crate comes with one way from the street, and the
    // last four walks are the other door or flight to each of them.
    void Sockets()
    {
        Kit.Chest(V(-330,40,0),0.);
        Kit.Walk({V(1650,0,0),V(700,0,0),V(236,0,0),V(60,0,0),V(-188,40,0)});
        Kit.Chest(V(150,-400,0),Circle*.5);
        Kit.Walk({V(-1300,-460,0),V(-600,-460,0),V(-396,-460,0),V(-240,-460,0),V(8,-400,0)});
        Kit.Chest(V(-300,-640,DeckZ),Circle*.25,SternDeck[0]);
        Kit.Walk({V(1650,0,0),V(1120,-320,0),V(920,-320,0),V(320,-320,DeckZ),V(204,-320,DeckZ),V(82,-320,DeckZ),V(-60,-320,DeckZ),V(-300,-498,DeckZ)});
        Kit.Chest(V(-160,-640,LookZ),Circle*.25,Lookout[0]);
        Kit.Walk({V(-1400,-420,0),V(-602,-420,0),V(-602,-260,0),V(-602,340,DeckZ),V(-602,440,DeckZ),V(-480,440,DeckZ),V(-370,440,DeckZ),
            V(-370,320,DeckZ),V(-370,-200,LookZ),V(-370,-330,LookZ),V(-160,-440,LookZ),V(-160,-498,LookZ)});

        // The taproom from under the bow, and the kitchen through the taproom.
        Kit.Walk({V(-80,1500,0),V(-80,506,0),V(-80,380,0),V(-210,250,0),V(-210,110,0),V(-188,40,0)});
        Kit.Walk({V(1650,0,0),V(700,0,0),V(236,0,0),V(60,-30,0),V(45,-177,0),V(45,-290,0),V(8,-400,0)});
        // The lookout up the gangway and across the terrace, and the cabin from behind.
        Kit.Walk({V(1650,0,0),V(1120,-320,0),V(920,-320,0),V(320,-320,DeckZ),V(200,-320,DeckZ),V(150,-120,DeckZ),V(-184,0,DeckZ),V(-184,330,DeckZ),
            V(-250,440,DeckZ),V(-370,440,DeckZ),V(-370,320,DeckZ),V(-370,-200,LookZ),V(-370,-330,LookZ),V(-160,-440,LookZ),V(-160,-498,LookZ)});
        Kit.Walk({V(-1400,-420,0),V(-602,-420,0),V(-602,-260,0),V(-602,340,DeckZ),V(-602,440,DeckZ),V(-480,440,DeckZ),V(-250,440,DeckZ),
            V(-184,330,DeckZ),V(-184,0,DeckZ),V(-100,-90,DeckZ),V(-100,-214,DeckZ),V(-100,-330,DeckZ),V(-300,-498,DeckZ)});
    }

    // What carries comes before what is carried.
    void Build()
    {
        Lodge();
        Decks();
        Hull();
        Cabin();
        Flights();
        Roofing();
        Rigging();
        Chimney();
        Paddles();
        Shades();
        Kitchen();
        Taproom();
        Quarters();
        Billiards();
        Watch();
        Street();
        Facade();
        Planting();
        Sockets();
    }
};
}

void FireflyInn(FNightLandscape& Site,FVector Origin,double Yaw,int Edition)
{
    FireflyInnArt::FInn(Site,Origin,Yaw,Edition).Build();
}
}
