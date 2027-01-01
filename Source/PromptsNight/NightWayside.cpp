#include "NightLandscape.h"
#include "NightMountainLines.h"
#include "NightAtlas.h"
#include "NightBrooks.h"
#include "Misc/App.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"

// Between the towns the island belongs to whoever is passing through. These
// are the places they stop at: camps that are still warm or long asleep, a
// harvest with somebody on watch, a job put down for a minute. Every one is a
// small place with one story, and none of them has a name on the chart.
//
// Panels, boxes, supports, sockets and walks are laid by the same calls on
// every peer. They depend on the land, the obstacles and FScene::Dice, and on
// nothing else. Paint draws from FScene::Whim, and only behind a Painting guard.
namespace NightWayside
{
namespace WaysideArt
{
using V=FVector;
using V2=FVector2D;
using Q=FQuat;
using Tint=FLinearColor;
using Coat=Reef::FPaint;
using FMesh=Reef::FReefMesh;
using EPart=ENightPart;

constexpr double Lap=UE_DOUBLE_TWO_PI,Quarter=UE_DOUBLE_HALF_PI;
constexpr uint32 Cream=0xffefd2,Brass=0xf0b04a,Soot=0x2b2137,Straw=0xe8bf62,Hemp=0xcda673,Tin=0xaebcc6,Snowy=0xf4f9ff;

// ---- Colour. Alpha is light in these materials, so a dye starts with none.

static Tint Hue(uint32 Hex){return Reef::Dye(Hex,0.f);}
static Tint Blend(Tint A,Tint B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
static Tint Dim(Tint A,double K){return Tint(float(A.R*K),float(A.G*K),float(A.B*K),A.A);}
static Coat Tone(Tint Base,float Rough=.7f,float Metal=0.f,float Glow=0.f)
{
    Base.A=Glow*.25f;
    return Coat(Base,Rough,Metal);
}
static Coat Mix(uint32 A,uint32 B,double T,float Rough=.7f,float Glow=0.f)
{
    return Tone(Blend(Hue(A),Hue(B),T),Rough,0.f,Glow);
}
// Cloth on the wind reads its roughness as sway: 0 where it is tied, 1 where it
// is loose. Light goes straight to alpha.
static Coat Loose(Tint Base,double Sway,double Light=0.)
{
    Base.A=float(Light);
    return Coat(Base,float(Sway));
}

// Two dyes for a cloth and one for its edge.
struct FDyes {uint32 Main,Band,Edge;};
struct FStyle
{
    uint32 Wood,Stone,Linen,Trim,Hero[3],Leaf,Dry;
    // They change places from one camp to the next.
    FDyes Set(int Turn) const {return {Hero[Turn%3],Linen,Hero[(Turn+1)%3]};}
};
// Every land lends its timber and stone. The heroes are chosen against its
// ground, so that a tent can be picked out from the far side of a field.
constexpr FStyle Styles[]={
    {0x9a6a3e,0x8f9a86,0xfff0d0,0xf0b04a,{0xf0643c,0x2c4f9c,0xd8364a},0x2f8f4a,0xb9863a},
    {0x7a5244,0x7f8cab,0xfdf6ec,0xf2b84a,{0xff7a2a,0xc92f47,0x2b5fa8},0x3f7f72,0xc79a5c},
    {0xa9744a,0x8b93a0,0xfff4ea,0xf4c257,{0xf77fa5,0x3565bd,0x2fa08f},0x58a83e,0xd9b56a},
    {0x6f3d30,0x7a6a78,0xfbe9c6,0xf4b63c,{0x1f8288,0x5a2d58,0xd9402f},0x5c8a35,0xd98a32},
    {0x9c5f38,0xd09a6c,0xfff0d4,0xf7c14e,{0x12a3a3,0x3b3f96,0xe0484a},0x3f9a5a,0xe6b866},
    {0x94683f,0xa9a08e,0xfdf6e6,0xf2a93a,{0x2f86d6,0xe8503a,0x1f8f87},0x7d9a35,0xf0c14e},
    {0x86707a,0xb4cdd2,0xfffaf0,0xf8c65a,{0xff6e58,0x21457f,0xf39c3c},0x2f9f8d,0xd8b98a},
    {0x5d4560,0x5f5f7c,0xf8e6c4,0x56e0c0,{0xf2a53a,0x8a4fd0,0x23a99b},0x3e9a80,0xc7a063}};

// ---- Shapes.

// The edge of a rounded plan at one bearing. Square is 2 for an ellipse and
// climbs towards a well worn box.
static V2 Rim(double A,double X,double Y,double Square)
{
    if(X<=0. || Y<=0.)return V2::ZeroVector;
    const double U=cos(A),W=sin(A);
    const double R=pow(pow(FMath::Abs(U)/X,Square)+pow(FMath::Abs(W)/Y,Square),-1./Square);
    return V2(U*R,W*R);
}

// A brush with a frame of its own.
struct FPen
{
    FMesh& Mesh;
    V Foot;
    Q Pose;
    V At(V P) const {return Foot+Pose.RotateVector(P);}
    FPen Set(V P,Q Twist=Q::Identity) const {return {Mesh,At(P),Pose*Twist};}
    void Box(V Mid,V Half,Coat Paint,Q Twist=Q::Identity) const {Mesh.Box(At(Mid),Half,Paint,Pose*Twist);}
    void Rod(V From,V To,double Radius,Coat Paint,int Sides=5) const {Mesh.Rod(At(From),At(To),Radius,Paint,Sides);}
    // Sides is even, and at least four.
    void Ball(V Mid,V Half,Coat Paint,int Sides=6,Q Twist=Q::Identity) const {Mesh.Globe(At(Mid),Half,Paint,Sides,Pose*Twist);}
    // Lies flat in the pen's own plane until it is twisted.
    void Ring(V Mid,double Radius,double Gauge,Coat Paint,Q Twist=Q::Identity,int Steps=12,int Sides=4,double From=0.,double To=Lap) const
    {
        Mesh.Hoop(At(Mid),Radius,Gauge,Paint,Steps,Sides,Pose*Twist,From,To);
    }
};

// Soft shares colour between neighbours. Inlaid keeps soft light but gives each
// cell a hard edge, for patchwork. Cut also flattens each cell to one facet.
enum class ELook : uint8 {Soft,Inlaid,Cut};
struct FCell {int A,B,D,E;};    // two corners below, then the two above them

// Stretches a grid over a shape. The side on show is I ^ J, so I runs
// anticlockwise round a body while J climbs it. Dye is asked for a corner and
// for the cell it is being painted into.
template<class FShape,class FDye>
static void Skin(const FPen& Pen,int Wide,int Tall,bool Loop,const FShape& Shape,const FDye& Dye,ELook Look=ELook::Soft)
{
    FMesh& M=Pen.Mesh;
    const int Ring=Loop?Wide:Wide+1;
    TArray<V> Spots,Out;
    Spots.Reserve(Ring*(Tall+1));
    for(int J=0;J<=Tall;++J)for(int I=0;I<Ring;++I)Spots.Add(Pen.At(Shape(I,J)));
    Out.Init(V::ZeroVector,Spots.Num());
    auto Facing=[&Spots](int A,int B,int D){return (Spots[D]-Spots[A])^(Spots[B]-Spots[A]);};
    auto Corners=[Ring](int Col,int Row)->FCell
    {
        const int Base=Row*Ring,Next=(Col+1)%Ring;
        return {Base+Col,Base+Next,Base+Ring+Col,Base+Ring+Next};
    };
    if(Look!=ELook::Cut)
    {
        for(int J=0;J<Tall;++J)for(int I=0;I<Wide;++I)
        {
            const FCell K=Corners(I,J);
            const V Lower=Facing(K.A,K.D,K.B),Upper=Facing(K.B,K.D,K.E);
            for(int Id:{K.A,K.D,K.B})Out[Id]+=Lower;
            for(int Id:{K.B,K.D,K.E})Out[Id]+=Upper;
        }
        // A row drawn together into one point takes one light.
        for(int J:{0,Tall})
        {
            if(!Spots[J*Ring].Equals(Spots[J*Ring+Ring/2],.001))continue;
            V Sum=V::ZeroVector;
            for(int I=0;I<Ring;++I)Sum+=Out[J*Ring+I];
            for(int I=0;I<Ring;++I)Out[J*Ring+I]=Sum;
        }
    }
    const int First=M.P.Num();
    if(Look==ELook::Soft)
        for(int J=0;J<=Tall;++J)for(int I=0;I<Ring;++I)
            M.Vertex(Spots[J*Ring+I],Out[J*Ring+I].GetSafeNormal(1.e-20,V::UpVector),Dye(I,J,I,J));
    for(int J=0;J<Tall;++J)for(int I=0;I<Wide;++I)
    {
        const FCell K=Corners(I,J);
        const V Low=Facing(K.A,K.D,K.B),High=Facing(K.B,K.D,K.E);
        const bool HasLow=Low.SizeSquared()>1.e-9,HasHigh=High.SizeSquared()>1.e-9;
        if(!HasLow && !HasHigh)continue;
        FCell Id{First+K.A,First+K.B,First+K.D,First+K.E};
        if(Look!=ELook::Soft)
        {
            const int Base=M.P.Num();
            const V Flat=(Low+High).GetSafeNormal(1.e-20,V::UpVector);
            auto Put=[&](int From,int AtI,int AtJ)
            {
                M.Vertex(Spots[From],Look==ELook::Cut?Flat:Out[From].GetSafeNormal(1.e-20,V::UpVector),Dye(AtI,AtJ,I,J));
            };
            Put(K.A,I,J);
            Put(K.B,I+1,J);
            Put(K.D,I,J+1);
            Put(K.E,I+1,J+1);
            Id={Base,Base+1,Base+2,Base+3};
        }
        if(HasLow)M.Tri(Id.A,Id.D,Id.B);
        if(HasHigh)M.Tri(Id.B,Id.D,Id.E);
    }
}

// One ring of a loft: how high, how wide across X and Y, and what colour. Wave
// is how far its folds stand out, as a share of its width. Slip and Nod are how
// far its middle has wandered along Y and X.
struct FHoop
{
    double Z,X,Y;
    Coat Paint;
    double Wave,Slip,Nod;
    FHoop(double Up,double Round,Coat Finish):Z(Up),X(Round),Y(Round),Paint(Finish),Wave(0.),Slip(0.),Nod(0.){}
    FHoop(double Up,double Wide,double Long,Coat Finish,double Fold=0.,double Aside=0.,double Fore=0.)
        :Z(Up),X(Wide),Y(Long),Paint(Finish),Wave(Fold),Slip(Aside),Nod(Fore){}
};

// A loft, lowest hoop first. The same hoop written twice is a seam, where the
// colour and the light may break. Any point of its side can be asked for by
// bearing and height, so that buttons and patches always lie true.
struct FForm
{
    TArray<FHoop,TInlineAllocator<16>> Hoops;
    double Square;
    int Folds;
    FForm(std::initializer_list<FHoop> Stack,double Corner=2.,int Pleats=0):Hoops(Stack),Square(Corner),Folds(Pleats){}

    V Point(int K,double A) const
    {
        const FHoop& H=Hoops[K];
        const V2 P=Rim(A,H.X,H.Y,Square)*(1.+H.Wave*cos(Folds*A));
        return V(P.X+H.Nod,P.Y+H.Slip,H.Z);
    }
    V operator()(double A,double Z) const
    {
        int K=0;
        while(K+2<Hoops.Num() && Hoops[K+1].Z<=Z)++K;
        const double Low=Hoops[K].Z,High=Hoops[K+1].Z;
        return FMath::Lerp(Point(K,A),Point(K+1,A),High>Low?(Z-Low)/(High-Low):0.);
    }
    bool Seam(int K) const
    {
        const FHoop& Low=Hoops[K];
        const FHoop& High=Hoops[K+1];
        return Low.Z==High.Z && Low.X==High.X && Low.Y==High.Y;
    }
    void Draw(const FPen& Pen,int Sides,ELook Look=ELook::Soft) const
    {
        for(int Start=0;Start+1<Hoops.Num();)
        {
            int Stop=Start+1;
            while(Stop+1<Hoops.Num() && !Seam(Stop))++Stop;
            Skin(Pen,Sides,Stop-Start,true,[&](int I,int J){return Point(Start+J,Lap*I/Sides);},
                [&](int,int J,int,int){return Hoops[Start+J].Paint;},Look);
            Start=Stop+1;
        }
    }
};

// A smooth way through a few knots, run from 0 to 1.
struct FWay
{
    TArray<V,TInlineAllocator<8>> Knots;
    FWay(std::initializer_list<V> Through):Knots(Through){}
    V operator()(double T) const
    {
        const int Last=Knots.Num()-1;
        const double S=FMath::Clamp(T,0.,1.)*Last;
        const int K=FMath::Min(int(S),Last-1);
        const double U=S-K;
        const V A=Knots[FMath::Max(K-1,0)],B=Knots[K],D=Knots[K+1],E=Knots[FMath::Min(K+2,Last)];
        return B+((D-A)+((A*2.-B*5.+D*4.-E)+((B-D)*3.+E-A)*U)*U)*(.5*U);
    }
};
// A limb along a path, closed wherever its girth runs out. Flat squashes it
// towards the plane that Face looks out of, which makes a strap or a paddle.
template<class FPath,class FGirth,class FDye>
static void Limb(const FPen& Pen,int Steps,int Sides,const FPath& Path,const FGirth& Girth,const FDye& Dye,V Face=V::UpVector,double Flat=1.)
{
    TArray<V,TInlineAllocator<32>> Spine,Side;
    for(int J=0;J<=Steps;++J)Spine.Add(Path(double(J)/Steps));
    auto Along=[&](int At){return (Spine[FMath::Min(At+1,Steps)]-Spine[FMath::Max(At-1,0)]).GetSafeNormal();};
    for(int J=0;J<=Steps;++J)
    {
        const V Way=Along(J);
        V Arm=J?Side[J-1]-Way*(Side[J-1]|Way):Face^Way;
        if(Arm.SizeSquared()<1.e-6)Arm=V(Face.Y,Face.Z,Face.X)^Way;
        Side.Add(Arm.GetSafeNormal());
    }
    Skin(Pen,Sides,Steps,true,[&](int I,int J)
    {
        const double A=Lap*I/Sides,R=Girth(double(J)/Steps);
        return Spine[J]+Side[J]*(R*cos(A))+(Along(J)^Side[J])*(R*Flat*sin(A));
    },[&](int,int J,int,int){return Dye(double(J)/Steps);});
}
static void Cord(const FPen& Pen,const FWay& Path,double Radius,Coat Paint,int Steps=5,int Sides=3)
{
    Limb(Pen,Steps,Sides,Path,[Radius](double){return Radius;},[&](double){return Paint;});
}

// A small flat chip that looks along Out: an eye, a flower or a patch. Every
// second corner is drawn in to Waist, so ten make five petals.
static void Chip(const FPen& Pen,V Mid,V Out,double Wide,double High,int Corners,Coat Paint,double Waist=1.,double Spin=0.)
{
    FMesh& M=Pen.Mesh;
    const V Face=Out.GetSafeNormal(),Up=(V::UpVector-Face*Face.Z).GetSafeNormal(1.e-6,V::ForwardVector),Side=Up^Face;
    const V Light=Pen.Pose.RotateVector(Face);
    const int Core=M.P.Num();
    M.Vertex(Pen.At(Mid+Face*.6),Light,Paint);
    for(int K=0;K<Corners;++K)
    {
        const double A=Spin+Lap*K/Corners,R=K%2?Waist:1.;
        M.Vertex(Pen.At(Mid+Side*(Wide*R*cos(A))+Up*(High*R*sin(A))),Light,Paint);
    }
    for(int K=0;K<Corners;++K)M.Tri(Core,Core+1+(K+1)%Corners,Core+1+K);
}
// One pennon, tied along A to B with its point at Tip.
static void Pennon(const FPen& Pen,V A,V B,V Tip,Coat Root,Coat End)
{
    FMesh& M=Pen.Mesh;
    const int K=M.P.Num();
    const V Light=Pen.Pose.RotateVector(((Tip-A)^(B-A)).GetSafeNormal());
    M.Vertex(Pen.At(A),Light,Root);
    M.Vertex(Pen.At(B),Light,Root);
    M.Vertex(Pen.At(Tip),Light,End);
    M.Tri(K,K+1,K+2);
}
// A board with its upper edges planed, which is what catches the sun. Nobody
// sees the underside, so it has none.
static void Plank(const FPen& Pen,V Mid,V Half,Coat Paint,Q Twist=Q::Identity)
{
    const double Bevel=FMath::Min3(Half.X,Half.Y,Half.Z)*.6;
    const Coat Worn(Dim(Paint.Color,1.25),Paint.Rough,Paint.Metal);
    Skin(Pen.Set(Mid,Twist),4,3,true,[&](int I,int J)
    {
        if(J==3)return V(0.,0.,Half.Z);
        const double In=J==2?Bevel:0.,SideX=I==0 || I==3?1.:-1.,SideY=I<2?1.:-1.;
        return V(SideX*(Half.X-In),SideY*(Half.Y-In),J==0?-Half.Z:J==1?Half.Z-Bevel:Half.Z);
    },[&](int,int,int,int Row){return Row==1?Worn:Paint;},ELook::Cut);
}

// How a cloth is woven, cell by cell.
enum class EWeave : uint8 {Plain,Bands,Checks,Border,Star,Patch};
static Tint Woven(EWeave Weave,const FDyes& D,int Col,int Row,int Wide,int Tall)
{
    const bool Hem=Col==0 || Row==0 || Col==Wide-1 || Row==Tall-1;
    switch(Weave)
    {
    case EWeave::Bands:return Hue(Col%2?D.Band:D.Main);
    case EWeave::Checks:return Hue(Hem?D.Edge:(Col+Row)%2?D.Band:D.Main);
    case EWeave::Border:return Hue(Hem?D.Edge:Col==1 || Row==1 || Col==Wide-2 || Row==Tall-2?D.Band:D.Main);
    case EWeave::Star:return Hue(Hem?D.Edge:(FMath::Abs(2*Col-Wide+1)+FMath::Abs(2*Row-Tall+1))%6<2?D.Band:D.Main);
    case EWeave::Patch:
        {
            const int Scrap=(Col*7+Row*11+Col*Row*3)%7;
            return Scrap<3?Hue(D.Main):Scrap<5?Blend(Hue(D.Main),Hue(D.Band),.42):Scrap==5?Hue(D.Edge):Hue(D.Band);
        }
    default:return Hue(Hem?D.Band:D.Main);
    }
}

// Whether clear air separates two boxes along one of their axes.
static bool Apart(const FNightBlock& A,const FNightBlock& B)
{
    const V X[]={A.Rotation.GetAxisX(),A.Rotation.GetAxisY(),A.Rotation.GetAxisZ()};
    const V Y[]={B.Rotation.GetAxisX(),B.Rotation.GetAxisY(),B.Rotation.GetAxisZ()};
    const V Between=B.Center-A.Center;
    auto Splits=[&](V Axis)
    {
        if(!Axis.Normalize(1.e-6))return false;
        double Air=FMath::Abs(Between|Axis);
        for(int K=0;K<3;++K)Air-=FMath::Abs(X[K]|Axis)*A.Extent[K]+FMath::Abs(Y[K]|Axis)*B.Extent[K];
        return Air>0.;
    };
    for(int N=0;N<3;++N)
    {
        if(Splits(X[N]) || Splits(Y[N]))return true;
        for(int M=0;M<3;++M)if(Splits(X[N]^Y[M]))return true;
    }
    return false;
}

// ---- The place itself. Local +X looks towards the closest path.

struct FSpot
{
    V P;            // on the ground, in the scene's own frame
    double Yaw;
    double Deck=-1.e9;      // the boards it stands on, where those are not the land
};

struct FScene
{
    FNightBuild& Kit;
    const FStyle& Ink;
    const int Land,Round;
    const double Hand,Reach;        // which way round it is laid out, and its radius
    const bool Painting;
    const Tint Soil,Silt;           // the painted ground, and the same soil trodden down
    const V Wind;                   // the sea wind, seen from this heading
    FRandomStream Dice,Whim;        // one for what is solid, one for paint
    const int FirstBlock,Carpet;    // Carpet is the paving under all that lies flat on the land
    TArray<int,TInlineAllocator<16>> Parts;
    TArray<FSpot,TInlineAllocator<8>> Offers;

    FScene(FNightBuild& Build,int Region,int Edition,double Radius,int Seed,Tint Earth)
        :Kit(Build),Ink(Styles[Region]),Land(Region),Round(Edition),Hand(Seed%2?-1.:1.),Reach(Radius),
         Painting(FApp::CanEverRender()),Soil(Earth.R,Earth.G,Earth.B,0.f),Silt(Dim(Blend(Soil,Hue(0x4f4060),.2),.8)),
         Wind(Build.Heading.UnrotateVector(V(.912,.41,0.))),Dice(Seed*7919+31),Whim(Seed*6151+7),
         FirstBlock(Build.Site.Obstacles.Num()),Carpet(Build.Paving()){}

    double Roll(double Low,double High) const {return Low+(High-Low)*double(Dice.FRand());}
    double Toss(double Low,double High) const {return Low+(High-Low)*double(Whim.FRand());}

    double Ground(double X,double Y) const
    {
        const V P=Kit.At(V(X,Y,0.));
        return NightReach::Height(P.X,P.Y)-Kit.Origin.Z;
    }
    // A place on the plan. Half of the scenes are laid out left-handed.
    FSpot Spot(double X,double Y,double Yaw=0.) const {return {V(X,Y*Hand,Ground(X,Y*Hand)),Yaw*Hand};}
    // A place given from another one, in that one's own frame.
    FSpot By(const FSpot& At,double X,double Y,double Yaw=0.) const
    {
        V P=Out(At,V(X,Y*Hand,0.));
        P.Z=Ground(P.X,P.Y);
        return {P,At.Yaw+Yaw*Hand};
    }
    // A place on the boards of something that was built, Up above its own spot.
    FSpot Aboard(const FSpot& At,double X,double Y,double Up,double Yaw=0.) const
    {
        const V P=Out(At,V(X,Y*Hand,Up));
        return {P,At.Yaw+Yaw*Hand,P.Z};
    }
    static V Out(const FSpot& At,V P){return At.P+Q(V::UpVector,At.Yaw).RotateVector(P);}
    // How far the land has risen at an offset from a spot.
    double Rise(const FSpot& At,double X,double Y) const
    {
        const V P=Out(At,V(X,Y,0.));
        return FMath::Max(Ground(P.X,P.Y),At.Deck)-At.P.Z;
    }

    // ---- What is solid.

    int Part(EPart Type,int Strength,int Under=INDEX_NONE)
    {
        const int Id=Kit.Panel(Type,Strength);
        if(Under!=INDEX_NONE)Kit.RestOn(Id,Under);
        Parts.Add(Id);
        return Id;
    }
    int Tie(int First,int Second)
    {
        const int Id=Kit.Tether(First,Second);
        Parts.Add(Id);
        return Id;
    }
    // A box that stands in the ground, up to Top above its spot. It is sunk below
    // the lowest of its corners, so no slope can show daylight under it.
    void Dig(int Id,const FSpot& At,double X,double Y,double HalfX,double HalfY,double Top) const
    {
        double Low=Rise(At,X,Y);
        for(int K=0;K<4;++K)Low=FMath::Min(Low,Rise(At,X+(K&1?HalfX:-HalfX),Y+(K&2?HalfY:-HalfY)));
        Low-=18.;
        Kit.Block(Id,Out(At,V(X,Y,(Low+Top)*.5)),V(HalfX,HalfY,(Top-Low)*.5),Q(V::UpVector,At.Yaw));
    }
    // A box anywhere in the frame of a spot.
    void Hold(int Id,const FSpot& At,V Mid,V Half,Q Twist=Q::Identity) const
    {
        Kit.Block(Id,Out(At,Mid),Half,Q(V::UpVector,At.Yaw)*Twist);
    }

    // ---- What is painted.

    FPen Pen(int Id,const FSpot& At) const {return {Kit.Art(Id),Kit.At(At.P),Kit.Turn(Q(V::UpVector,At.Yaw))};}
    FPen Air(int Id,const FSpot& At) const {return {Kit.Ribbon(Id),Kit.At(At.P),Kit.Turn(Q(V::UpVector,At.Yaw))};}
    // The whole scene as one sheet, for ropes and for anything else between two parts.
    FPen Plan(int Id) const {return {Kit.Art(Id),Kit.Origin,Kit.Turn()};}
    FPen Sky(int Id) const {return {Kit.Ribbon(Id),Kit.Origin,Kit.Turn()};}
    // Something small put down on the plan. It has no body, and stays while the
    // ground does.
    FPen Put(double X,double Y,double Yaw=0.,double Up=0.) const {return Pen(Carpet,Spot(X,Y,Yaw)).Set(V(0,0,Up));}

    // A sheet that lies on the land. Where is a place on the plan, and Up is how
    // far it stands clear of the ground there.
    template<class FWhere,class FUp,class FDye>
    void Lay(int Wide,int Tall,bool Loop,const FWhere& Where,const FUp& Up,const FDye& Dye,ELook Look=ELook::Soft) const
    {
        Skin(Plan(Carpet),Wide,Tall,Loop,[&](int I,int J)
        {
            const V2 P=Where(I,J);
            return V(P.X,P.Y,Ground(P.X,P.Y)+Up(I,J));
        },Dye,Look);
    }
    // Ground that has been walked on. Its edge runs out under the lawn.
    void Trodden(double X,double Y,double RadiusX,double RadiusY,double Worn=.8) const
    {
        Lay(22,3,true,[&](int I,int J)
        {
            constexpr double Far[]={1.,.76,.42,0.};
            const double A=Lap*I/22.,R=Far[J]*(1.+.1*sin(2.*A+X*.03)+.07*sin(5.*A+Y*.05));
            return V2(X+RadiusX*R*cos(A),Y*Hand+RadiusY*R*sin(A));
        },[](int,int J){return J==0?-5.:J==1?1.6:2.6;},
        [&](int,int J,int,int){return Tone(Blend(Soil,Silt,J*Worn/3.),.95f);});
    }
    // Soil, snow, sand or leaves, drifted against something heavy.
    void Bank(const FSpot& At,double X,double Y,double RadiusX,double RadiusY,double High,double Skirt,Tint Dust) const
    {
        const Q Turned(V::UpVector,At.Yaw);
        const V Mid=Out(At,V(X,Y,0.));
        Lay(20,3,true,[&](int I,int J)
        {
            const double A=Lap*I/20.,Far=J==0?Skirt*(.82+.18*sin(3.*A+X)):J==1?Skirt*.38:J==2?1.:-16.;
            const V2 E=Rim(A,RadiusX+Far,RadiusY+Far,2.6);
            const V P=Mid+Turned.RotateVector(V(E.X,E.Y,0.));
            return V2(P.X,P.Y);
        },[&](int I,int J){return J==0?-5.:High*(J==1?.42:1.)*(.82+.18*sin(Lap*I/10.+Y));},
        [&](int,int J,int,int){return Tone(J?Blend(Dust,Dim(Dust,1.1),J*.4):Soil,.95f);});
    }
    // A woven mat or a carpet, with one corner turned up by the wind.
    void Rug(const FSpot& At,double HalfX,double HalfY,EWeave Weave,const FDyes& D,int Wide=8,int Tall=6,double Curl=9.) const
    {
        const Q Turned(V::UpVector,At.Yaw);
        Lay(Wide,Tall,false,[&](int I,int J)
        {
            const double U=2.*I/Wide-1.,W=2.*J/Tall-1.;
            const V P=At.P+Turned.RotateVector(V(HalfX*U+2.*sin(9.*W),HalfY*W+2.*sin(7.*U),0.));
            return V2(P.X,P.Y);
        },[&](int I,int J)
        {
            const double Corner=FMath::Max(0.,double(I)/Wide+double(J)/Tall-1.5);
            return 3.4+Curl*4.*Corner*Corner;
        },[&](int,int,int Col,int Row){return Tone(Woven(Weave,D,Col,Row,Wide,Tall),.9f);},ELook::Inlaid);
    }
    // Petals, leaves, shells or wisps of straw. Five corners or more.
    void Litter(int Count,double X,double Y,double Radius,uint32 First,uint32 Second,double Size,int Corners=6,double Waist=1.) const
    {
        const FPen Flat=Plan(Carpet);
        for(int K=0;K<Count;++K)
        {
            const double A=Toss(0.,Lap),R=Radius*FMath::Sqrt(Toss(.03,1.)),Big=Size*Toss(.7,1.25);
            const double PX=X+R*cos(A),PY=Y*Hand+R*sin(A);
            Chip(Flat,V(PX,PY,Ground(PX,PY)+3.2),V(Toss(-.25,.25),Toss(-.25,.25),1.),Big,Big*.72,Corners,Mix(First,Second,Toss(0.,1.),.85f),Waist,A*3.);
        }
    }
    // Somebody's steps, left and right in turn.
    void Prints(const FSpot& From,const FSpot& To,int Count) const
    {
        const FPen Flat=Plan(Carpet);
        const V Way=(To.P-From.P).GetSafeNormal2D(),Aside(-Way.Y,Way.X,0.);
        const Coat Press=Tone(Dim(Silt,.82),.95f);
        for(int K=0;K<Count;++K)
        {
            const V P=FMath::Lerp(From.P,To.P,(K+.5)/Count)+Aside*(K%2?10.:-10.);
            const FPen Sole=Flat.Set(V(P.X,P.Y,Ground(P.X,P.Y)+2.4),Q(V::UpVector,atan2(Way.Y,Way.X)));
            Chip(Sole,V(4,0,0),V::UpVector,5.,9.,7,Press);
            Chip(Sole,V(-9,0,0),V::UpVector,4.4,4.6,6,Press);
        }
    }
    // A tail of cloth on the sea wind.
    void Streamer(int Id,V Root,double Length,double Width,uint32 Near,uint32 Far,double Droop=.35,double Veer=0.) const
    {
        const V Flow=Wind*cos(Veer)+(V::UpVector^Wind)*sin(Veer),Aside=V::UpVector^Flow;
        Skin(Sky(Id),1,8,false,[&](int I,int J)
        {
            const double T=J/8.,Curl=.4+1.3*T*sin(5.2*T+Veer);
            const V Wide=V::UpVector*cos(Curl)+Aside*sin(Curl);
            return Root+Flow*(Length*T)+V::UpVector*(5.*T*sin(7.*T)-Droop*Length*T*T)+Wide*((I-.5)*Width*(1.-.35*T));
        },[&](int,int J,int,int){return Loose(Blend(Hue(Near),Hue(Far),J/8.),.02+.085*J);});
    }
    // Where a slack line hangs, from 0 at one end to 1 at the other.
    static V Slung(V From,V To,double Sag,double T){return FMath::Lerp(From,To,T)-V(0,0,4.*Sag*T*(1.-T));}
    // A line between two posts, with pennons or small lamps along it. It can also
    // be left bare, for something else to hang on.
    void Bunting(int Id,V From,V To,double Sag,int Count,const FDyes& D,bool Lamps) const
    {
        const FPen Line=Plan(Id);
        Limb(Line,8,3,[&](double T){return Slung(From,To,Sag,T);},[](double){return 1.3;},[](double){return Coat(Hemp,.9f);});
        const V Run=(To-From).GetSafeNormal2D();
        for(int K=0;K<Count;++K)
        {
            const V P=Slung(From,To,Sag,(K+.6)/(Count+.2));
            const uint32 Dye=K%3==0?D.Main:K%3==1?D.Band:D.Edge;
            if(Lamps)
            {
                Line.Rod(P,P-V(0,0,7),.8,Coat(Soot,.6f),3);
                Line.Ball(P-V(0,0,13),V(6.5,6.5,8.),Tone(Blend(Hue(Dye),Hue(0xffd27a),.5),.5f,0.f,.75f),6);
            }
            else Pennon(Sky(Id),P-Run*9.,P+Run*9.,P-V(0,0,25)+Wind*5.,Loose(Hue(Dye),.05),Loose(Dim(Hue(Dye),1.12),.5));
        }
    }

    // Beds the finished scene in its field. Light falls away towards the ground,
    // and the lowest hand of every part takes the colour and grain of the soil.
    void Settle() const
    {
        for(const int Each:Parts)
        {
            FMesh& M=Kit.Art(Each);
            for(int K=0;K<M.P.Num();++K)
            {
                const float Glow=M.Colors[K].A;
                if(Glow>.04f)continue;
                const double Above=M.P[K].Z-NightReach::Height(M.P[K].X,M.P[K].Y);
                const double Day=.8+.22*FMath::SmoothStep(0.,150.,Above),Grime=.66*FMath::Square(1.-FMath::Clamp(Above/19.,0.,1.));
                M.Colors[K]=Blend(Dim(M.Colors[K],Day),Silt,Grime);
                M.Colors[K].A=Glow;
                M.UV[K].X=FMath::Lerp(M.UV[K].X,.92,Grime);
                M.UV[K].Y*=1.-Grime;
            }
        }
    }

    // ---- The chest. A scene offers a few places in order of preference.

    void Offer(double X,double Y,double Yaw){Offers.Add(Spot(X,Y,Yaw));}

    // Whether anything built here is in the way of a body, or hangs over its head.
    // A lane under an awning would count as indoors.
    bool Barred(V Foot,double Pad) const
    {
        const V P=Kit.At(Foot),Head=P+V(0,0,150);
        for(int K=FirstBlock;K<Kit.Site.Obstacles.Num();++K)
        {
            const FNightBlock& B=Kit.Site.Obstacles[K];
            if(B.Stops(P,float(Pad)) || B.Stops(Head,float(Pad)))return true;
        }
        return false;
    }
    bool Free(const FNightBlock& Room) const
    {
        for(int K=FirstBlock;K<Kit.Site.Obstacles.Num();++K)if(!Apart(Room,Kit.Site.Obstacles[K]))return false;
        return true;
    }
    // Keep the paving and supports planted in soil. A chest, its mat and
    // the path to its lid sit on the walkable surface, including snow.
    double WalkingHeight(double X,double Y) const
    {
        const V P=Kit.At(V(X,Y,0.));
        return ANightIsland::Height(P.X,P.Y)-Kit.Origin.Z;
    }
    // Try one place. It has to be flat enough to stand a case on, with nothing in
    // the case's own space or before its lid, and a straight way in from beyond
    // the scene. A socket is only laid once all of that holds.
    bool Fit(const FSpot& At,double Along,double Aside,double Turn)
    {
        const Q Face(V::UpVector,At.Yaw+Turn);
        const V Front=Face.GetAxisX(),Beside=Face.GetAxisY();
        V Foot=At.P+Front*Along+Beside*Aside;
        Foot.Z=WalkingHeight(Foot.X,Foot.Y);
        double Low=Foot.Z,High=Foot.Z;
        for(int K=0;K<25;++K)
        {
            const V P=Foot+Front*((K%5-2)*25.)+Beside*((K/5-2)*29.);
            const double Z=WalkingHeight(P.X,P.Y);
            Low=FMath::Min(Low,Z);
            High=FMath::Max(High,Z);
        }
        if(High-Foot.Z>6.4 || Foot.Z-Low>9.)return false;
        // The case may be as much as 5 cm off the ground, or 5 cm into it.
        Foot.Z+=FMath::Max(0.,High-Foot.Z-3.2);
        V Stand=Foot+Front*136.;
        Stand.Z=WalkingHeight(Stand.X,Stand.Y);
        if(FMath::Abs(Stand.Z-Foot.Z)>16. || Stand.Size2D()>Reach-40. || Barred(Stand,100.))return false;
        const FNightBlock Case{Kit.At(Foot+V(0,0,46)),V(48,56,44),Kit.Turn(Face)};
        const FNightBlock Lane{Kit.At(Foot+Front*96.+V(0,0,96)),V(50,44,86),Kit.Turn(Face)};
        if(!Free(Case) || !Free(Lane))return false;
        const double Ahead=atan2(Front.Y,Front.X);
        for(int K=0;K<17;++K)
        {
            // Straight on first, then further and further to either side.
            const double A=Ahead+(K+1)/2*(K%2?.16:-.16);
            const V Way(cos(A),sin(A),0.);
            TArray<V> Feet;
            bool Open=true;
            V P=Stand;
            for(int N=0;Open;++N)
            {
                P.Z=WalkingHeight(P.X,P.Y);
                const bool Beyond=P.Size2D()>Reach+66.;
                if(N%4==0 || Beyond)Feet.Add(P);
                if(Beyond)break;
                Open=!Barred(P,86.) && !Case.Stops(Kit.At(P),60.f);
                P+=Way*22.;
            }
            if(!Open || Feet.Num()<2)continue;
            TArray<V> Walk;
            for(int N=Feet.Num()-1;N>=0;--N)Walk.Add(Feet[N]);
            Kit.Chest(Foot,At.Yaw+Turn);
            Kit.Walk(MoveTemp(Walk));
            if(Painting)Cushion(Foot,At.Yaw+Turn);
            return true;
        }
        return false;
    }
    bool Stock()
    {
        for(const FSpot& At:Offers)
            for(const double Turn:{0.,.32,-.32})
                for(const double Aside:{0.,32.,-32.})
                    for(const double Along:{0.,34.,-34.})
                        if(Fit(At,Along,Aside,Turn))return true;
        return false;
    }
    // A low bed for the case, in the way of each land. It levels the last few
    // centimetres of a slope, and it is all that shows when there is no case.
    void Cushion(V Foot,double Yaw) const
    {
        constexpr uint32 Beds[][2]={{0xd9b56a,0x8f7a3c},{0x4f8374,0x2f5f5c},{0xf3b6c6,0xfff4ea},{0xb06a3c,0x7d4530},
            {0xd8524a,0xf7c14e},{0xf0c860,0xc9973a},{0xe9f7f6,0xb9dfe2},{0x7b6a86,0x4c6b6a}};
        const Q Turned(V::UpVector,Yaw);
        constexpr int Wide=8,Tall=9;
        Skin(Plan(Carpet),Wide,Tall,false,[&](int I,int J)
        {
            const bool Hem=I==0 || J==0 || I==Wide || J==Tall;
            const double U=2.*I/Wide-1.,W=2.*J/Tall-1.;
            const V P=Foot+Turned.RotateVector(V(58.*U+1.5*sin(5.*W),68.*W+1.5*sin(4.*U),0.));
            const double Z=WalkingHeight(P.X,P.Y);
            return V(P.X,P.Y,Hem?Z-3.:FMath::Max(Z+1.8,Foot.Z-.4));
        },[&](int,int,int Col,int Row)
        {
            const double Weft=(Col+Row)%2?0.:Land==1 || Land==5?.5:1.;
            return Tone(Dim(Blend(Hue(Beds[Land][0]),Hue(Beds[Land][1]),Weft),.94+.03*((Col*5+Row*3)%4)),.92f);
        },ELook::Inlaid);
    }
};

// ---- Small things. None of these has a body of its own.

// Flat blades in a spray: straw at a cuff, leaves on a root, reeds by a hull.
static void Spray(const FScene& S,const FPen& Pen,V Root,V Way,int Count,double Length,double Open,double Half,Coat Low,Coat High)
{
    FMesh& M=Pen.Mesh;
    const V Axis=Way.GetSafeNormal();
    const V Side=((FMath::Abs(Axis.Z)<.9?V::UpVector:V::ForwardVector)^Axis).GetSafeNormal(),Other=Axis^Side;
    const Coat Mid(Blend(Low.Color,High.Color,.5),Low.Rough);
    for(int K=0;K<Count;++K)
    {
        const double A=Lap*(K+S.Toss(0.,.7))/Count,Wide=Open*S.Toss(.55,1.1),Long=Length*S.Toss(.72,1.08);
        const V Away=Side*cos(A)+Other*sin(A),Dir=(Axis+Away*Wide).GetSafeNormal(),Flat=(Dir^Away).GetSafeNormal()*Half;
        const V Knee=Root+Dir*(Long*.55),Tip=Root+Dir*Long+Away*(Wide*Long*.2)-V(0,0,Wide*Long*.2);
        const V Light=Pen.Pose.RotateVector(((Dir^Flat).GetSafeNormal()+V::UpVector*.5).GetSafeNormal());
        const int First=M.P.Num();
        M.Vertex(Pen.At(Root-Flat*.5),Light,Low);
        M.Vertex(Pen.At(Root+Flat*.5),Light,Low);
        M.Vertex(Pen.At(Knee-Flat),Light,Mid);
        M.Vertex(Pen.At(Knee+Flat),Light,Mid);
        M.Vertex(Pen.At(Tip),Light,High);
        M.Tri(First,First+1,First+3);
        M.Tri(First,First+3,First+2);
        M.Tri(First+2,First+3,First+4);
    }
}
// Loose straw at a cuff or a hem. Where Spray lays one blade this lays three thin
// stalks, for the same three numbers and the same three triangles. The middle one
// shows its other side, so that a bunch is not bald from any way round.
static void Wisps(const FScene& S,const FPen& Pen,V Root,V Way,int Count,double Length,double Open,double Half,Coat Low,Coat High)
{
    FMesh& M=Pen.Mesh;
    const V Axis=Way.GetSafeNormal();
    const V Side=((FMath::Abs(Axis.Z)<.9?V::UpVector:V::ForwardVector)^Axis).GetSafeNormal(),Other=Axis^Side;
    for(int K=0;K<Count;++K)
    {
        const double A=Lap*(K+S.Toss(0.,.7))/Count,Wide=Open*S.Toss(.55,1.1),Long=Length*S.Toss(.72,1.08);
        for(int N=0;N<3;++N)
        {
            const bool Middle=N==1;
            const double Turn=A+Lap*(N-1)/(3.*Count),Lie=Wide*(Middle?1.:.6),Far=Long*(Middle?1.:.86-.07*((K+N)%3));
            const V Away=Side*cos(Turn)+Other*sin(Turn),Dir=(Axis+Away*Lie).GetSafeNormal();
            const V Flat=(Dir^Away).GetSafeNormal()*(Half*(Middle?.5:-.5)),Foot=Root+Away*(1.5*Half);
            const V Light=Pen.Pose.RotateVector(((Dir^Flat).GetSafeNormal()+V::UpVector*.35).GetSafeNormal());
            const Coat Pale(Dim(High.Color,N==2?.88:1.),High.Rough);
            const int First=M.P.Num();
            M.Vertex(Pen.At(Foot-Flat),Light,Low);
            M.Vertex(Pen.At(Foot+Flat),Light,Low);
            M.Vertex(Pen.At(Foot+Dir*Far+Away*(Lie*Far*.2)-V(0,0,Lie*Far*.2)),Light,Pale);
            M.Tri(First,First+1,First+2);
        }
    }
}
// The rind of anything that grows round: where it lies, and how the light falls on
// it. A is the bearing. Rise goes in degrees from the foot, through 0 at the belly,
// to 90 at the stalk. Ribs are full lobes, which meet in creases and dive together
// into the crown.
struct FRind
{
    double R,Tall,Groove,Low;       // Low is how far the foot lies under the belly
    int Ribs;
    FRind(double Radius,double Height,int Lobes,double Cut=.12,double Foot=-46.)
        :R(Radius),Tall(Height),Groove(Cut),Low(Swell(sin(FMath::DegreesToRadians(Foot)))),Ribs(Lobes){}

    static double Swell(double X){return FMath::Sign(X)*pow(FMath::Abs(X),.85);}
    // 1 in a crease, and 0 along the back of a lobe.
    double Crease(double A) const {return 1.-FMath::Abs(sin(.5*Ribs*A));}
    V Spot(double A,double Rise) const
    {
        const double B=FMath::DegreesToRadians(Rise),Out=Swell(FMath::Max(0.,cos(B))),Up=Swell(sin(B)),Top=FMath::Max(0.,Up);
        const double In=Groove*Crease(A),Far=R*Out*(1.03-In);
        const double Dive=.1*FMath::Square(FMath::Max(0.,1.-2.*Out))+.45*In*FMath::Min(1.,3.*Out);
        return V(Far*cos(A),Far*sin(A),Tall*(.97*(Up-Low)/(1.-Low)-Dive*Top*Top));
    }
    // The light a hair to one side of a bearing, since a crease has one on either
    // side. It lies a little deeper than the rind does, which rounds the lobes off.
    V Light(double A,double Rise,double Side=0.) const
    {
        constexpr double E=.01;
        FRind Deep=*this;
        Deep.Groove*=1.35;
        const double B=A+Side*E;
        return ((Deep.Spot(B+E,Rise)-Deep.Spot(B-E,Rise))^(Deep.Spot(B,Rise+.5)-Deep.Spot(B,Rise-.5))).GetSafeNormal(1.e-20,V::UpVector);
    }
};
// Its paint. The creases are darker, the underside keeps a share of the second dye,
// and some of the stalk's green runs down from the crown.
static Coat Peel(const FRind& Rind,double A,double Rise,uint32 Light,uint32 Dark,uint32 Stalk,double Pale)
{
    const double Deep=Rind.Crease(A),High=Rind.Spot(A,Rise).Z/Rind.Tall;
    const Tint Base=Blend(Hue(Light),Hue(Dark),1.25*Deep-.1+Pale*FMath::Square(FMath::Max(0.,1.-2.*High)));
    const Tint Green=Blend(Base,Hue(Stalk),.55*Deep*FMath::SmoothStep(.72,.95,High));
    return Tone(Dim(Green,(.8+.28*High)*(1.-.15*Deep)),.45f);
}
// Draws a rind. The columns run once round, from one crease to the same one again.
// Node answers with the bearing and the rise of a corner, and the last of the rows
// is drawn together at the stalk. Gone leaves a cell out. Every vertex is laid
// before any triangle, or the engraver would take a rib for a loose panel.
template<class FNode,class FGone,class FDye>
static void Husk(const FPen& Pen,const FRind& Rind,int Wide,int Rows,const FNode& Node,const FGone& Gone,const FDye& Dye)
{
    FMesh& M=Pen.Mesh;
    const int First=M.P.Num();
    TArray<int,TInlineAllocator<48>> Left,Right;
    int Ring=0;
    for(int I=0;I<Wide;++I)
    {
        Left.Add(Ring);
        Right.Add(++Ring);
        if(Rind.Crease(Node(I+1,0).X)>.999)++Ring;
    }
    auto Put=[&](int I,int J,double Side)
    {
        const V2 At=Node(I,J);
        M.Vertex(Pen.At(Rind.Spot(At.X,At.Y)),Pen.Pose.RotateVector(Rind.Light(At.X,At.Y,Side)),Dye(At.X,At.Y));
    };
    for(int J=0;J<Rows;++J)for(int I=0;I<Wide;++I)
    {
        if(I==0 || Right[I-1]!=Left[I])Put(I,J,1.);
        Put(I+1,J,I+1==Wide || Right[I]!=Left[I+1]?-1.:0.);
    }
    const int Crown=M.P.Num();
    M.Vertex(Pen.At(Rind.Spot(0.,90.)),Pen.Pose.RotateVector(V::UpVector),Dye(0.,90.));
    for(int J=0;J<Rows;++J)for(int I=0;I<Wide;++I)
    {
        if(Gone(I,J))continue;
        const int A=First+J*Ring+Left[I],B=First+J*Ring+Right[I];
        if(J==Rows-1)M.Tri(A,Crown,B);
        else
        {
            M.Tri(A,A+Ring,B);
            M.Tri(B,A+Ring,B+Ring);
        }
    }
}
// The stalk, flared where it grips the crown. It was cut, so its end is closed and
// paler than the rest.
static void Stem(const FPen& Pen,double R,double Tall,uint32 Dye,int Steps=3,int Sides=5)
{
    const FWay Way{V(0,0,Tall*.8),V(R*.04,0,Tall*1.04),V(R*.2,R*.06,Tall*1.2)};
    auto Reach=[Steps](double T){return FMath::Min(1.,T*Steps/(Steps-1.));};
    Limb(Pen,Steps,Sides,[&](double T){return Way(Reach(T));},[&](double T){return T<1.?R*(.1+.12*FMath::Square(1.-Reach(T))):0.;},
        [&](double T){return Tone(T<1.?Dim(Hue(Dye),.72+.4*Reach(T)):Blend(Hue(Dye),Hue(0xecd9a6),.6),.9f);});
}
// A pumpkin, a melon or a turnip, standing on the pen. Light is for its lobes and
// Dark for the creases. Something smooth has next to no Groove. Pale is how much of
// the second dye it keeps underneath. One that is Bedded in a heap has no underside.
static void Gourd(const FPen& Pen,double R,double Tall,int Ribs,uint32 Light,uint32 Dark,uint32 Stalk,double Groove=.12,double Pale=.35,bool Bedded=false)
{
    // The big ones get a row more, because their outline can be read from the path.
    static constexpr double Full[]={-46.,-16.,14.,42.,68.},Small[]={-46.,-6.,34.,64.},Half[]={-8.,32.,62.};
    const int Rows=Bedded?3:R<20.?4:5,Wide=Ribs*(Groove<.05 && R<16.?2:3);
    const double* Rises=Bedded?Half:R<20.?Small:Full;
    const FRind Rind(R,Tall,Ribs,Groove,Rises[0]);
    Husk(Pen,Rind,Wide,Rows,[Wide,Rises](int I,int J){return V2(Lap*I/Wide,Rises[J]);},[](int,int){return false;},
        [&](double A,double Rise){return Peel(Rind,A,Rise,Light,Dark,Stalk,Pale);});
    Stem(Pen,R,Tall,Stalk);
}
// The king's own head, 27 across the belly and 41 high. His eyes and his grin are
// cut right through the rind, and there is still a light burning inside.
static void Jack(const FPen& Pen,uint32 Light,uint32 Dark,uint32 Stalk)
{
    constexpr int Wide=24,Rows=8;
    const FRind Rind(27.,41.,8,.12,-66.),Core(21.5,35.,8,0.,-66.);
    // Where the columns stand. The two lobes in front are cut finer, for his face.
    static constexpr double Turns[Wide+1]={-45.,-37.,-28.,-18.,-8.,0.,8.,18.,28.,37.,45.,60.,75.,90.,112.5,135.,157.5,180.,202.5,225.,247.5,270.,285.,300.,315.};
    // How high the rows run, from his nose out past the corner of his mouth: the foot,
    // the chin, the lower lip, the teeth, the upper lip, under the eyes, over the eyes
    // and the crown.
    static constexpr double Rises[Rows][6]={{-66.,-66.,-66.,-66.,-66.,-66.},{-53.,-53.,-50.,-43.,-32.,-50.},{-38.,-37.,-33.,-24.,-7.,-34.},{-28.,-27.5,-23.,-16.5,-5.5,-18.},
        {-16.,-15.5,-13.,-9.,-4.,-2.},{6.,4.,8.,8.5,5.,14.},{34.,32.,33.5,33.5,32.,34.},{60.,60.,60.,60.,60.,60.}};
    static constexpr double Peaks[]={0.,19.5,21.,24.,25.5};     // the upper corners of an eye draw together
    auto Node=[](int I,int J)
    {
        const int Out=FMath::Min(FMath::Abs(I-5),5);
        const double Turn=J==6 && Out<5?(I<5?-Peaks[Out]:Peaks[Out]):Turns[I];
        return V2(FMath::DegreesToRadians(Turn),Rises[J][Out]);
    };
    // Cells count outwards from the middle. Two teeth hang from the upper lip, and a
    // broad one stands between them on the lower.
    auto Gone=[](int I,int J)
    {
        const int Out=I<5?4-I:I-5;
        return Out<4 && ((J==2 || J==5)?Out>0:(J==3 && Out!=2));
    };
    Husk(Pen,Rind,Wide,Rows,Node,Gone,[&](double A,double Rise){return Peel(Rind,A,Rise,Light,Dark,Stalk,.35);});
    Stem(Pen,27.,41.,Stalk);
    // The hollow inside, brightest over the candle.
    auto Deep=[&](int I,int J){const V2 At=Node(I,J);return Core.Spot(At.X,At.Y)+V(0,0,2.8);};
    auto Fire=[&](int I,int J)
    {
        const V2 At=Node(I,J);
        const double Heat=FMath::Clamp(1.1-1.1*FMath::Abs(At.X)-.012*FMath::Abs(At.Y+18.),0.,1.);
        return Tone(Blend(Hue(0xff9a30),Hue(0xffdf8c),Heat),.5f,0.f,float(.6+.35*Heat));
    };
    Skin(Pen,8,2,false,[&](int I,int J){return Deep(I+1,J+2);},[&](int I,int J,int,int){return Fire(I+1,J+2);});
    for(int Eye:{1,6})Skin(Pen,3,1,false,[&](int I,int J){return Deep(I+Eye,J+5);},[&](int I,int J,int,int){return Fire(I+Eye,J+5);});
    // The cut edge of the rind, all the way round every hole.
    const Coat Flesh=Tone(Blend(Hue(Light),Hue(0xffe2a0),.6),.6f,0.f,.2f),Warm=Tone(Hue(0xffc860),.6f,0.f,.5f);
    for(int J:{2,3,5})for(int I=1;I<9;++I)
    {
        if(!Gone(I,J))continue;
        // The corners of the cell in turn, each with the cell across the side it begins.
        const int Walk[4][4]={{I,J,I,J-1},{I+1,J,I+1,J},{I+1,J+1,I,J+1},{I,J+1,I-1,J}};
        for(int K=0;K<4;++K)
        {
            const int* From=Walk[K];
            const int* To=Walk[(K+1)%4];
            if(Gone(From[2],From[3]))continue;
            Skin(Pen,1,1,false,[&](int X,int Y)
            {
                const int* Corner=X?From:To;
                const V2 At=Node(Corner[0],Corner[1]);
                return Y?Rind.Spot(At.X,At.Y):Deep(Corner[0],Corner[1]);
            },[&](int,int Y,int,int){return Y?Flesh:Warm;});
        }
    }
}
// One small round fruit. Its two rings are out of step, which makes it rounder than
// its eight sides. Tip is how high its Eye stands, and a low one makes a dimple. It
// always lies on something, so it is open underneath.
static void Fruit(const FPen& Pen,V Mid,double R,Coat Paint,uint32 Eye,double Tip)
{
    constexpr int Sides=8;
    FMesh& M=Pen.Mesh;
    const int First=M.P.Num(),High=First+Sides;
    auto Put=[&](double A,double B)
    {
        const V D(cos(A)*cos(B),sin(A)*cos(B),sin(B));
        M.Vertex(Pen.At(Mid+D*R),Pen.Pose.RotateVector(D),Paint);
    };
    for(int K=0;K<Sides;++K)Put(Lap*K/Sides,-.44);
    for(int K=0;K<Sides;++K)Put(Lap*(K+.5)/Sides,.54);
    M.Vertex(Pen.At(Mid+V(0,0,R*Tip)),Pen.Pose.RotateVector(V::UpVector),Tone(Blend(Paint.Color,Hue(Eye),.6),Paint.Rough));
    for(int K=0;K<Sides;++K)
    {
        const int Next=(K+1)%Sides;
        M.Tri(First+K,High+K,First+Next);
        M.Tri(High+K,High+Next,First+Next);
        M.Tri(High+K,High+Sides,High+Next);
    }
}
// A small toadstool, up to a hand or so across the cap. It is sown by the row and heaped in
// baskets, so it stays simple. Anything that can be stood on is a Toadseat.
static void Toadstool(const FPen& Pen,double R,double Tall,uint32 Crown,uint32 Edge,uint32 Stem,float Glow=0.f)
{
    const Coat Stalk=Tone(Hue(Stem),.8f),Gill=Tone(Blend(Hue(Stem),Hue(0x9dffe0),Glow>0.f?.6:0.),.6f,0.f,Glow),Skin0(Crown,.4f),Skin1(Edge,.4f);
    FForm({{-6.,R*.34,Stalk},{Tall*.5,R*.2,Stalk},{Tall*.9,R*.26,Stalk}}).Draw(Pen,7);
    FForm({{Tall*.92,R*.2,Gill},{Tall*.84,R*.97,Gill},{Tall*.84,R*.97,Skin1},{Tall*.94,R,Skin1},{Tall*.94+R*.38,R*.72,Skin0},{Tall*.94+R*.6,0,Skin0}}).Draw(Pen,10);
}
static void Pebble(const FScene& S,const FPen& Pen,V Mid,double Size,uint32 Dye)
{
    Pen.Ball(Mid,V(Size,Size*S.Toss(.8,1.25),Size*S.Toss(.6,.85)),Tone(Blend(Hue(Dye),Hue(Cream),S.Toss(0.,.35)),.85f),6,Q(V::UpVector,S.Toss(0.,3.)));
}
// Stands on the pen with its spout along +X. One that hangs over a fire is twice the
// size of one at a picnic, so the number of its sides goes by its radius.
static void Kettle(const FPen& Pen,double R,Coat Body,Coat Trim)
{
    const int Sides=2*FMath::RoundToInt32(2.1*FMath::Sqrt(R));
    const Coat Low(Dim(Body.Color,.7),Body.Rough,Body.Metal),Inside(Dim(Body.Color,.16),.8f);
    FForm({{0,R*.68,Low},{R*.13,R*.9,Body},{R*.36,R,Body},{R*.6,R*.97,Body},{R*.85,R*.8,Body},{R*1.03,R*.46,Body},
        {R*1.03,R*.46,Trim},{R*1.09,R*.45,Trim},{R*1.2,0,Trim}}).Draw(Pen,Sides);
    FForm({{R*1.16,R*.06,Trim},{R*1.27,R*.14,Trim},{R*1.38,R*.1,Trim},{R*1.43,0,Trim}}).Draw(Pen,6);
    // The spout is closed by its own dark mouth, which is turned out a little.
    const FWay Neck{V(R*.8,0,R*.4),V(R*1.25,0,R*.62),V(R*1.5,0,R*1.08)};
    Limb(Pen,4,6,[&](double T){return Neck(T/.75);},[R](double T){return R*(T<.1?.2:T<.3?.155:T<.6?.113:T<.9?.122:0.);},
        [&](double T){return T<.9?Body:Inside;});
    // The bail comes down into an eye on either shoulder.
    Pen.Ring(V(0,0,R*.98),R*.8,R*.06,Trim,Q(V::ForwardVector,Quarter),9,4,-.2,UE_DOUBLE_PI+.2);
    for(double Side:{-1.,1.})
        FForm({{-R*.04,R*.11,Trim},{R*.07,R*.085,Trim},{R*.1,0,Trim}}).Draw(Pen.Set(V(Side*R*.815,0,R*.8),Q(V::RightVector,Side*.95)),6);
}
static void Cup(const FPen& Pen,V Foot,double R,uint32 Dye)
{
    FForm({{0,R*.6,Coat(Dye,.3f)},{R*.7,R,Coat(Dye,.3f)},{R*1.3,R*1.04,Coat(Dye,.3f)},{R*1.3,R*.86,Coat(Cream,.3f)},{R*.9,0,Coat(0x9a6a34,.2f)}}).Draw(Pen.Set(Foot),7);
}
// A paper lantern hung by its top. Dark caps, and a waist of light that dies away
// towards both of them. The flame shows at its foot, which hangs over your head.
static void Lantern(const FScene& S,int Id,const FPen& Pen,V Top,double R,uint32 Dye,float Glow=.75f,bool Pool=true)
{
    const Coat Paper=Tone(Hue(Dye),.6f,0.f,Glow),Hot=Tone(Blend(Hue(Dye),Hue(0xfff0c8),.55),.6f,0.f,Glow*1.2f),Lid(0x3a2a3a,.5f);
    const Coat Dusk=Tone(Dim(Hue(Dye),.8),.6f,0.f,Glow*.7f),Flame=Tone(Hue(0xfff0c8),.95f,0.f,Glow*1.1f);
    FForm({{-2.3*R,0,Flame},{-2.3*R,R*.36,Flame},{-2.3*R,R*.36,Lid},{-2.12*R,R*.52,Lid},{-2.12*R,R*.52,Dusk},{-1.76*R,R*.88,Paper},{-1.2*R,R,Hot},{-.64*R,R*.88,Paper},{-.28*R,R*.47,Dusk},
        {-.28*R,R*.47,Lid},{0,R*.3,Lid},{0,0,Lid}}).Draw(Pen.Set(Top),12);
    if(Pool)S.Kit.Kindle(Id,Pen.At(Top-V(0,0,1.2*R)),R*1.3,Dye);
}

// ---- Small creatures. Each is one skin over a few ribs, looking along +X, with
// its eyes and feet laid on afterwards.

// A rib across the spine. Lean is how steeply the spine climbs there. Up and Down
// reach to the back and to the belly, and Lift draws both flanks up a little.
struct FRib {double X,Z,Lean,Wide,Up,Down,Lift=0.;};
static V Flank(const FRib& R,double A)
{
    A+=R.Lift*cos(A);
    const double Tall=sin(A)*(sin(A)>0.?R.Up:R.Down);
    return V(R.X-sin(R.Lean)*Tall,R.Wide*cos(A),R.Z+cos(R.Lean)*Tall);
}
// Skin in patches of colour. The light is soft all over, and each patch keeps a
// clean edge. Patch is asked for a cell and answers below four. Dye is asked for a
// corner of a patch. Every vertex is laid before any triangle, row by row, or the
// engraver would take a patch for a loose panel and give it a grain.
template<class FShape,class FPatch,class FDye>
static void Pelt(const FPen& Pen,int Wide,int Tall,bool Loop,const FShape& Shape,const FPatch& Patch,const FDye& Dye)
{
    constexpr int Most=4;
    FMesh& M=Pen.Mesh;
    const int Ring=Loop?Wide:Wide+1,Count=Ring*(Tall+1);
    TArray<V,TInlineAllocator<128>> Spots,Light;
    TArray<int,TInlineAllocator<512>> Ids;
    for(int J=0;J<=Tall;++J)for(int I=0;I<Ring;++I)Spots.Add(Pen.At(Shape(I,J)));
    Light.Init(V::ZeroVector,Count);
    Ids.Init(INDEX_NONE,Count*Most);
    auto Each=[&](auto&& Work)
    {
        for(int J=0;J<Tall;++J)for(int I=0;I<Wide;++I)
        {
            const int A=J*Ring+I,B=J*Ring+(I+1)%Ring;
            for(const FIntVector& K:{FIntVector(A,A+Ring,B),FIntVector(B,A+Ring,B+Ring)})
            {
                const V Area=(Spots[K.Z]-Spots[K.X])^(Spots[K.Y]-Spots[K.X]);
                if(Area.SizeSquared()>1.e-9)Work(K,Area,Patch(I,J));
            }
        }
    };
    Each([&](const FIntVector& Face,const V& Area,int Which)
    {
        for(int Spot:{Face.X,Face.Y,Face.Z})
        {
            Light[Spot]+=Area;
            Ids[Spot*Most+Which]=0;
        }
    });
    // A row drawn together into one point takes one light.
    for(int J:{0,Tall})
    {
        if(!Spots[J*Ring].Equals(Spots[J*Ring+Ring/2],.001))continue;
        V Sum=V::ZeroVector;
        for(int I=0;I<Ring;++I)Sum+=Light[J*Ring+I];
        for(int I=0;I<Ring;++I)Light[J*Ring+I]=Sum;
    }
    for(int Spot=0;Spot<Count;++Spot)for(int Which=0;Which<Most;++Which)
    {
        int& Id=Ids[Spot*Most+Which];
        if(Id==INDEX_NONE)continue;
        Id=M.P.Num();
        M.Vertex(Spots[Spot],Light[Spot].GetSafeNormal(1.e-20,V::UpVector),Dye(Spot%Ring,Spot/Ring,Which));
    }
    Each([&](const FIntVector& Face,const V&,int Which)
    {
        M.Tri(Ids[Face.X*Most+Which],Ids[Face.Y*Most+Which],Ids[Face.Z*Most+Which]);
    });
}
// A small dome that looks along Out: an eye, the light in it or a nose.
static void Pip(const FPen& Pen,V Mid,V Out,double Wide,double High,double Proud,Coat Paint,int Sides=8)
{
    FMesh& M=Pen.Mesh;
    const V Face=Out.GetSafeNormal(),Up=(V::UpVector-Face*Face.Z).GetSafeNormal(1.e-6,V::ForwardVector),Side=Up^Face;
    const int Core=M.P.Num();
    M.Vertex(Pen.At(Mid+Face*Proud),Pen.Pose.RotateVector(Face),Paint);
    for(int K=0;K<Sides;++K)
    {
        const double A=Lap*(K+.5)/Sides;
        const V Rim=Side*cos(A)+Up*sin(A);
        M.Vertex(Pen.At(Mid+Side*(Wide*cos(A))+Up*(High*sin(A))),Pen.Pose.RotateVector((Rim+Face*.6).GetSafeNormal()),Paint);
    }
    for(int K=0;K<Sides;++K)M.Tri(Core,Core+1+(K+1)%Sides,Core+1+K);
}
// A line drawn on a face, thin at both ends: a smile, or an eye that is shut.
// Heart is a point inside the head.
static void Stroke(const FPen& Pen,TConstArrayView<V> Way,V Heart,double Half,Coat Paint)
{
    FMesh& M=Pen.Mesh;
    const int First=M.P.Num(),Last=Way.Num()-1;
    for(int K=0;K<=Last;++K)
    {
        const V Out=(Way[K]-Heart).GetSafeNormal(),Along=Way[FMath::Min(K+1,Last)]-Way[FMath::Max(K-1,0)];
        const V Rise=(Out^Along).GetSafeNormal();
        for(double Edge:{-1.,1.})
            M.Vertex(Pen.At(Way[K]+Out*.12+Rise*(K%Last?Edge*Half:0.)),Pen.Pose.RotateVector((Out+Rise*(Edge*.7)).GetSafeNormal()),Paint);
        const int Low=First+2*K;
        if(K>1)M.Tri(Low-2,Low-1,Low);
        if(K>0 && K<Last)M.Tri(Low,Low-1,Low+1);
    }
}
// A foot spread on the ground, its toes and the webs between them in turn round a
// low crown. It is written for the side of +Y and mirrored for the other.
static void Toes(const FPen& Pen,double Side,double Size,V Crown,std::initializer_list<V> Rim,Coat Paint)
{
    FMesh& M=Pen.Mesh;
    const int Core=M.P.Num(),Count=int(Rim.size());
    auto Put=[&](V P,V Out)
    {
        M.Vertex(Pen.At(V(P.X,P.Y*Side,P.Z)*Size),Pen.Pose.RotateVector(V(Out.X,Out.Y*Side,Out.Z).GetSafeNormal()),Paint);
    };
    Put(Crown,V::UpVector);
    for(const V& P:Rim)Put(P,(P-Crown).GetSafeNormal2D()+V(0,0,.8));
    for(int K=0;K<Count;++K)
    {
        const int Here=Core+1+K,Next=Core+1+(K+1)%Count;
        M.Tri(Core,Side>0.?Next:Here,Side>0.?Here:Next);
    }
}
// The spark in an eye. It carries just enough light to stay clear of the soil.
static Coat Spark(){return Tone(Hue(0xffffff),.2f,0.f,.25f);}
// One curl of a fleece: a low dome, pale on top and darker where it meets the next.
static void Tuft(const FPen& Pen,V Mid,V Out,double Wide,double Proud,Coat Crown,Coat Fold,double Spin=0.)
{
    constexpr int Sides=7;
    FMesh& M=Pen.Mesh;
    const V Face=Out.GetSafeNormal(),Up=(V::UpVector-Face*Face.Z).GetSafeNormal(1.e-6,V::ForwardVector),Side=Up^Face;
    const int Core=M.P.Num();
    M.Vertex(Pen.At(Mid+Face*Proud),Pen.Pose.RotateVector(Face),Crown);
    for(int K=0;K<Sides;++K)
    {
        const double A=Spin+Lap*K/Sides;
        const V Away=Side*cos(A)+Up*sin(A);
        M.Vertex(Pen.At(Mid+Away*Wide),Pen.Pose.RotateVector((Away+Face*.7).GetSafeNormal()),Fold);
    }
    for(int K=0;K<Sides;++K)M.Tri(Core,Core+1+(K+1)%Sides,Core+1+K);
}
// A flower in relief, two triangles to a petal. They cup forward round a low heart,
// and each of them turns to a light of its own.
static void Bloom(const FPen& Pen,V Mid,V Out,double Size,int Petals,Coat Heart,Coat Edge,double Spin=0.)
{
    FMesh& M=Pen.Mesh;
    const V Face=Out.GetSafeNormal(),Up=(V::UpVector-Face*Face.Z).GetSafeNormal(1.e-6,V::ForwardVector),Side=Up^Face;
    const Coat Between(Blend(Heart.Color,Edge.Color,.45),Edge.Rough);
    const int Core=M.P.Num(),Count=Petals*2;
    M.Vertex(Pen.At(Mid),Pen.Pose.RotateVector(Face),Heart);
    for(int K=0;K<Count;++K)
    {
        const double A=Spin+Lap*K/Count;
        const bool Tip=K%2==0;
        const V Away=Side*cos(A)+Up*sin(A);
        M.Vertex(Pen.At(Mid+Away*(Size*(Tip?1.:.5))+Face*(Size*(Tip?.3:.05))),Pen.Pose.RotateVector((Face-Away*(Tip?.5:-.1)).GetSafeNormal()),Tip?Edge:Between);
    }
    for(int K=0;K<Count;++K)M.Tri(Core,Core+1+(K+1)%Count,Core+1+K);
}
// A dark round eye with a spark in it. At is a place on the skin. The eye is pressed
// in a little, so its rim does not stand clear of a coarse one.
static void Bead(const FPen& Pen,V At,V Out,double Wide,double High,double Proud,Coat Paint)
{
    const V Face=Out.GetSafeNormal(),Up=(V::UpVector-Face*Face.Z).GetSafeNormal(1.e-6,V::ForwardVector);
    const double Sunk=.3*Wide;
    Pip(Pen,At-Face*Sunk,Face,Wide,High,Proud+Sunk,Paint);
    Pip(Pen,At+Face*(.7*Proud-.3*Sunk+.05)+Up*(.3*High),Face,.24*Wide,.24*Wide,.12*Wide,Spark(),5);
}
// A line of yarn sewn on a face, sunk to half its depth and thin at both ends. Where
// Stroke lies flat, this one also covers the turns of a coarse skin.
template<class FPath>
static void Yarn(const FPen& Pen,const FPath& Path,double Radius,Coat Paint)
{
    Limb(Pen,5,3,Path,[Radius](double T){return Radius*FMath::Sqrt(FMath::Max(0.,sin(UE_DOUBLE_PI*T)));},[&](double){return Paint;});
}
// Basketwork round a Heart. Every cell is one turn of a flat straw, and they take
// turns to run round and to climb. Each is lit as if it were full across its own
// run, which makes it pass over the one beside it.
template<class FShape,class FDye>
static void Plait(const FPen& Pen,int Wide,int Tall,V Heart,const FShape& Shape,const FDye& Dye)
{
    FMesh& M=Pen.Mesh;
    for(int J=0;J<Tall;++J)for(int I=0;I<Wide;++I)
    {
        const V At[]={Shape(I,J),Shape(I+1,J),Shape(I,J+1),Shape(I+1,J+1)};
        const bool Level=(I+J)%2>0;
        const V Across=(Level?(At[2]-At[0])+(At[3]-At[1]):(At[1]-At[0])+(At[3]-At[2])).GetSafeNormal();
        const int First=M.P.Num();
        for(int K=0;K<4;++K)
        {
            const bool Beyond=Level?K>1:K%2>0;
            M.Vertex(Pen.At(At[K]),Pen.Pose.RotateVector(((At[K]-Heart).GetSafeNormal()+Across*(Beyond?.55:-.55)).GetSafeNormal()),Dye(I,J));
        }
        if(!At[0].Equals(At[1],.001))M.Tri(First,First+2,First+1);
        if(!At[2].Equals(At[3],.001))M.Tri(First+1,First+2,First+3);
    }
}
// Snow that was rolled into a ball and patted. D is a direction, and the answer is
// where the snow ends that way. If it is Faced it has cheeks, and hollows over them.
static V Packed(V Half,double Turn,bool Faced,V D)
{
    auto Swell=[&D](V Way,double Tight){return FMath::Exp(Tight*((D|Way)-1.));};
    double Full=1.+.022*sin(4.*D.X+3.*D.Y+Turn)+.02*sin(5.*D.Z-3.*D.X+2.*Turn);
    if(Faced)for(double Side:{-1.,1.})Full+=.075*Swell(V(.78,Side*.56,-.28),10.)-.045*Swell(V(.885,Side*.375,.276),16.);
    return D*Half*Full;
}
static void Snowball(const FPen& Pen,V Mid,V Half,double Turn,bool Faced=false)
{
    static constexpr double Climb[]={-90.,-50.,-20.,10.,38.,64.,90.};
    Skin(Pen,12,6,true,[&](int I,int J)
    {
        const double A=Lap*(I+.5)/12.,B=FMath::DegreesToRadians(Climb[J]);
        return Mid+Packed(Half,Turn,Faced,V(cos(A)*cos(B),sin(A)*cos(B),sin(B)));
    },[](int,int J,int,int){return Tone(Blend(Hue(0xc6dbf0),Hue(Snowy),.2+.3*J),.85f);});     // blue in its own shade
}
// Two coals, a carrot and a row of small coals for a smile, on a Faced ball. Reach is
// how far the carrot stands out from the middle.
static void Snowface(const FPen& Pen,V Mid,V Half,double Turn,double Size,double Reach)
{
    const Coat Coal(Soot,.3f);
    auto Way=[](double A,double B){return V(cos(A)*cos(B),sin(A)*cos(B),sin(B));};
    for(double Side:{-1.,1.})
    {
        const V D=Way(Side*.372,.288);
        Bead(Pen,Mid+Packed(Half,Turn,true,D),D/Half,3.5*Size,3.7*Size,2.4*Size,Coal);
    }
    for(int K=-2;K<=2;++K)
    {
        const V D=Way(.217*K,-.44+.055*K*K),Out=(D/Half).GetSafeNormal();
        Pip(Pen,Mid+Packed(Half,Turn,true,D)-Out*(.9*Size),Out+V(0,.2*sin(9.*K),.2*cos(7.*K)),1.9*Size,1.8*Size,(K%2?2.7:2.4)*Size,Coal,6);
    }
    // The carrot has a bend in it, and rings.
    static constexpr double Girth[]={4.4,4.,2.6,0.},Shade[]={1.,.84,1.,.9};
    const FWay Root{Mid+V(.7*Half.X,0,-Size),Mid+V(.5*(Half.X+Reach),.5*Size,-.2*Size),Mid+V(Reach,1.8*Size,-2.8*Size)};
    Limb(Pen,3,7,Root,[Size](double T){return Girth[FMath::RoundToInt32(3.*T)]*Size;},
        [](double T){return Tone(Dim(Blend(Hue(0xff8a2a),Hue(0xe8602a),T),Shade[FMath::RoundToInt32(3.*T)]),.7f);});
}

// A small round bird on two legs, looking along +X. One from the Sea has a hooked
// bill and ink on the ends of its wings.
static void Bird(const FPen& Pen,double Size,uint32 Back,uint32 Breast,uint32 Beak,double Nod=0.,bool Sea=false)
{
    const FPen P=Pen.Set(V::ZeroVector,Q(V::RightVector,Nod-.25));
    const Tint Plume=Hue(Back);
    const Coat Horn(Beak,.5f);
    // Rump to crown. The breast runs on up the throat, as far as the beak.
    static constexpr FRib Ribs[]={{-11.2,9.8,0.,0.,0.,0.},{-9.2,9.7,.15,3.6,2.9,3.2},{-5.6,9.9,.12,6.2,5.7,5.9},{-1.2,10.1,.16,7.1,6.9,7.2},
        {3.2,10.3,.42,7.1,6.5,7.3},{5.6,11.6,.85,6.6,5.6,6.4},{7.,14.2,1.3,5.4,4.8,4.6},{7.8,17.2,1.55,5.3,5.1,5.4},
        {8.,20.3,1.6,4.8,4.7,4.9},{8.,22.7,1.6,2.8,2.7,2.8},{8.,23.5,1.6,0.,0.,0.}};
    Pelt(P,10,10,true,[Size](int I,int J){return Flank(Ribs[J],Lap*(I-.5)/10.)*Size;},[](int I,int J){return I>5 && J>0 && J<7?1:0;},
        [&](int I,int,int Which){return Tone(Dim(Which?Hue(Breast):Plume,.93+.09*sin(Lap*(I-.5)/10.)),.85f);});
    static constexpr FRib Fan[]={{-19.4,6.5,.33,0.,0.,0.},{-18.5,6.8,.33,3.5,.4,.35},{-13.6,8.5,.33,2.5,.8,.7},{-8.,10.3,.33,2.3,1.4,1.2}};
    Skin(P,6,3,true,[Size](int I,int J){return Flank(Fan[J],Lap*(I-.5)/6.)*Size;},[&](int,int J,int,int){return Tone(Dim(Plume,.6+.1*J),.85f);});
    Limb(P,2,6,FWay{V(12.,0,17.9)*Size,V(15.9,0,Sea?18.1:17.8)*Size,V(19.1,0,Sea?15.9:16.8)*Size},
        [Size](double T){return (T<.4?2.3:T<.9?1.5:0.)*Size;},[&](double){return Horn;},V::UpVector,.8);
    // A folded wing, from its tip to the shoulder and from the lower edge up. The
    // long feathers lap over the tail. The upper edge is tucked in at the back, and
    // the lower one stands clear of the flank.
    static constexpr double Wing[6][3][3]={{{-16.6,1.8,8.},{-16.6,1.8,8.},{-16.6,1.8,8.}},{{-12.4,3.,7.6},{-12.6,3.3,9.2},{-12.2,1.2,10.2}},
        {{-7.6,5.,7.1},{-7.8,5.6,10.2},{-7.9,2.2,13.}},{{-3.,6.75,7.2},{-3.2,7.45,10.9},{-3.6,4.2,14.6}},
        {{1.6,7.3,7.8},{1.4,7.75,11.4},{.4,4.4,14.9}},{{5.,6.2,9.6},{5.4,6.,11.6},{4.,5.3,13.4}}};
    const Tint Quills[]={Sea?Blend(Plume,Hue(Soot),.75):Dim(Plume,.58),Dim(Plume,.92),Blend(Plume,Hue(Cream),.45),Dim(Plume,.74)};
    for(double Side:{-1.,1.})
    {
        Pelt(P,2,5,false,[Size,Side](int I,int J)
        {
            const double* At=Wing[J][Side>0.?I:2-I];
            return V(At[0],Side*At[1],At[2])*Size;
        },[Side](int I,int J)
        {
            const bool Low=(Side>0.)==(I==0);
            return J<2?0:J==2?(Low?3:1):J==3 && Low?2:1;
        },[&](int,int,int Which){return Tone(Quills[Which],.85f);});
        const V Look(.6,Side*.78,.1);
        Pip(P,V(10.85,Side*3.72,19.4)*Size,Look,1.25*Size,1.35*Size,.95*Size,Coat(Soot,.2f));
        Pip(P,V(11.3,Side*4.3,20.)*Size,Look,.4*Size,.4*Size,.15*Size,Spark(),5);
        Cord(Pen,FWay{V(1.5,Side*2.5,.5)*Size,V(-.6,Side*2.5,2.8)*Size,V(1.,Side*2.4,5.6)*Size},.7*Size,Horn,2);
        Toes(Pen,Side,Size,V(1.4,2.5,.9),{V(4.6,.9,.15),V(2.7,2.2,.3),V(5.2,2.5,.15),V(2.7,2.8,.3),V(4.6,4.1,.15),V(-.9,2.5,.15)},Horn);
    }
}
// A cat, asleep in the one warm place. It is curled with its back to +Y, and the
// tail comes round the other side towards the chin.
static void Cat(const FPen& Pen,uint32 Fur,uint32 Sock)
{
    const Coat Back(Fur,.9f),Toe(Sock,.9f);
    const Tint Rose=Blend(Hue(Sock),Hue(0xd8606a),.6);
    // Haunch and shoulder stand out of the curl, with a hollow between them. Soft
    // bars run down the back.
    Skin(Pen,14,6,true,[](int I,int J)
    {
        constexpr double Climb[]={-.95,-.35,.15,.6,1.,1.32,Quarter};
        const double A=Lap*I/14.;
        const V D(cos(Climb[J])*cos(A),cos(Climb[J])*sin(A),sin(Climb[J]));
        auto Swell=[&D](V Way,double Tight){return FMath::Exp(Tight*((D|Way)-1.));};
        const double Full=1.+.17*Swell(V(-.7,-.49,.52),9.)+.08*Swell(V(.87,.13,.48),9.)-.1*Swell(V(.18,-.92,.34),12.);
        return V(20.*D.X,15.*D.Y,10.*D.Z)*Full+V(0,0,8);
    },[&](int I,int J,int,int)
    {
        const bool Bar=I%2 && I>2 && I<8 && J>1 && J<6;
        return Tone(Dim(Hue(Fur),(J<2?.84:1.)*(Bar?.8:1.)),.9f);
    });
    // Nape to nose. The muzzle and the chin are the colour of the socks.
    const FPen Head=Pen.Set(V(0,9,0));
    static constexpr FRib Skull[]={{5.,9.6,-.08,4.6,4.4,4.4},{10.4,9.7,-.1,7.3,6.5,6.3},{14.2,9.5,-.12,7.7,6.7,6.6},{17.7,8.9,-.22,6.5,5.3,5.6},
        {20.1,8.1,-.36,4.5,3.1,4.2},{21.9,7.5,-.45,3.,1.9,2.9},{22.8,7.3,-.45,0.,0.,0.}};
    Pelt(Head,10,6,true,[](int I,int J){return Flank(Skull[J],Lap*(I-.5)/10.);},
        [](int I,int J){return (J>3 && (I>4 || I==0)) || (J==3 && I>5)?1:0;},[&](int I,int J,int Which)
        {
            const double Day=.94+.08*sin(Lap*(I-.5)/10.);
            return Tone(Dim(Hue(Which?Sock:Fur),I==3 && J>1 && J<5?Day*.8:Day),.9f);
        });
    Pip(Head,V(22.6,0,8.55),V(.95,0,.35),1.05,.8,.4,Tone(Rose,.5f),6);
    // The mouth bends where the facets of the muzzle do, so none of it sinks in.
    const Coat Line=Tone(Blend(Hue(Fur),Hue(Soot),.8),.95f);
    const V Smile[]={V(22.,-1.77,6.92),V(21.99,-.74,6.5),V(22.41,0,6.87),V(21.99,.74,6.5),V(22.,1.77,6.92)};
    Stroke(Head,Smile,V(13,0,9.5),.24,Line);
    for(double Side:{-1.,1.})
    {
        // An ear is a shell of fur round a hollow, both counted the same way round.
        const V Tip(12.2,Side*6.,20.6),Outer(13.4,Side*7.1,11.),Inner(13.8,Side*2.2,14.4);
        const V Shell[]={Outer,V(11.4,Side*6.9,11.4),V(10.7,Side*3.6,14.),Inner},Hollow[]={Inner,V(12.7,Side*4.7,13.7),Outer};
        Skin(Head,3,1,false,[&](int I,int J){return J?Tip:Shell[Side>0.?I:3-I];},[&](int,int,int,int){return Back;});
        Skin(Head,2,1,false,[&](int I,int J){return J?Tip:Hollow[Side>0.?I:2-I];},[&](int,int,int,int){return Tone(Blend(Hue(Fur),Rose,.6),.9f);});
        const V Lid[]={V(20.25,Side*3.15,11.2),V(19.95,Side*4.,10.65),V(19.3,Side*4.95,10.45),V(18.5,Side*5.75,10.95)};
        Stroke(Head,Lid,V(13,0,9.5),.32,Line);
    }
    // Tail and paw both start well inside the curl, and end on a short last step
    // that rounds them off.
    Limb(Pen,8,6,[](double T)
    {
        const double W=FMath::Min(1.,1.108*T),A=2.5+3.35*W,Out=.55+.45*FMath::SmoothStep(0.,.3,W);
        return V(21.*Out*cos(A),17.*Out*sin(A),4.2-.5*W);
    },[](double T){return T<1.?4.3-1.5*T:0.;},[&](double T){return T>.8?Toe:Back;});
    const FWay Arm{V(3.5,9.5,3.6),V(14.5,13.2,3.1),V(21.8,12.4,2.8)};
    Limb(Pen,3,6,[&](double T){return Arm(FMath::Min(1.,1.4*T));},[](double T){return T<1.?3.1-.3*T:0.;},[&](double T){return T>.5?Toe:Back;});
}
// A bed on the ground with its quilt turned down. The pillow is at -X.
static void Bedding(const FPen& Pen,uint32 Quilt,uint32 Turnover,uint32 Linen)
{
    const Coat Sheet(Linen,.92f),Cover(Quilt,.92f),Hem(Turnover,.92f);
    FForm({{-6,80,34,Sheet},{6,83,36,Sheet},{11,77,32,Sheet},{12,0,0,Sheet}},3.4).Draw(Pen,14);
    FForm({{0,58,39,Cover},{12,58,38,Cover},{17,52,31,Cover},{18,0,0,Cover}},3.4).Draw(Pen.Set(V(25,0,0)),14);
    FForm({{4,10,39.5,Hem},{17,9,37,Hem},{19,0,0,Hem}},4.).Draw(Pen.Set(V(-36,0,0)),12);
    Pen.Ball(V(-61,0,16),V(13,24,6.5),Sheet,8);
}
// A block with every corner planed: a bale, a cushion, a tea chest. Dye is asked
// for a cell, by its place round the block and up it.
template<class FDye>
static void Chunk(const FPen& Pen,V Mid,V Half,double Plane,const FDye& Dye,ELook Look=ELook::Cut,Q Twist=Q::Identity)
{
    Skin(Pen.Set(Mid,Twist),8,5,true,[&](int I,int J)
    {
        constexpr double SideX[]={1.,1.,1.,-1.,-1.,-1.,-1.,1.},SideY[]={-1.,1.,1.,1.,1.,-1.,-1.,-1.};
        if(J==5)return V(0.,0.,Half.Z);
        const double In=J==0 || J==4?Plane:0.,Up=J==0?-Half.Z:J==1?Plane-Half.Z:J==2?0.:J==3?Half.Z-Plane:Half.Z;
        const bool Broad=I%4<2;
        return V(SideX[I]*(Half.X-In-(Broad?0.:Plane)),SideY[I]*(Half.Y-In-(Broad?Plane:0.)),Up);
    },[&](int,int,int Col,int Row){return Dye(Col,Row);},Look);
}

enum class EFill : uint8 {Tea,Apple,Gourd,Nut,Salt,Cap,Wood,Wool,Root,Lemon,Leaf};
// A heap of the harvest, level with the pen and about R across.
static void Heap(const FScene& S,const FPen& Pen,double R,EFill What)
{
    auto Mound=[&](uint32 Low,uint32 High,double Tall)
    {
        FForm({{-R*.14,R,Coat(Low,.9f)},{Tall*.45,R*.74,R*.74,Mix(Low,High,.5,.9f),.05},{Tall*.88,R*.32,R*.32,Mix(Low,High,.85,.9f),.05},{Tall,0,Coat(High,.9f)}},2.,5).Draw(Pen,12);
    };
    auto Rounds=[&](double Size,uint32 Ripe,uint32 Green,uint32 Bed,uint32 Eye,double Tip)
    {
        Mound(Bed,Bed,R*.3);
        for(int K=0;K<8;++K)
        {
            const double A=2.4*K+S.Toss(-.2,.2),Far=K<6?R*.64:R*.2,Big=Size*S.Toss(.86,1.1);
            const Coat Paint=Mix(Ripe,Green,S.Toss(0.,1.)*S.Toss(0.,1.),.35f);
            Fruit(Pen,V(Far*cos(A),Far*sin(A),K<6?Big*.7:Big*1.7),Big,Paint,Eye,Tip);
        }
    };
    switch(What)
    {
    case EFill::Tea:
        Mound(0x2c6f38,0x9fce4e,R*.62);
        Spray(S,Pen,V(0,0,R*.25),V::UpVector,9,R*.75,1.15,R*.13,Coat(0x2f7f3c,.8f),Coat(0xc4e06a,.8f));
        break;
    case EFill::Apple:Rounds(R*.34,0xd8342f,0xf2b33a,0x8a5a34,0x5a3a1e,.82);break;
    case EFill::Nut:Rounds(R*.25,0x6b3324,0xa86238,0x4a2a22,0xd8a878,1.06);break;
    case EFill::Lemon:Rounds(R*.32,0xf9d43e,0xf0a52c,0x7a8f3a,0xf3c02a,1.14);break;
    case EFill::Wool:Rounds(R*.42,0xfff6e8,0xe9dccb,0xe9dccb,0xffffff,.96);break;
    case EFill::Salt:Mound(0xd3eef0,0xffffff,R*.85);break;
    case EFill::Gourd:
        for(int K=0;K<3;++K)
        {
            const double A=Lap*K/3.+.5;
            Gourd(Pen.Set(V(R*.44*cos(A),R*.44*sin(A),-R*.12),Q(V::UpVector,A)),R*S.Toss(.42,.52),R*.66,6,K==1?0xf3d27a:0xf08428,K==1?0xd9a63e:0xcf5a1e,0x66803a,.12,.35,true);
        }
        break;
    case EFill::Cap:
        for(int K=0;K<5;++K)
        {
            const double A=Lap*K/5.;
            Toadstool(Pen.Set(V(R*.5*cos(A),R*.5*sin(A),-R*.2),Q(V(sin(A),-cos(A),0.),-.35)),R*S.Toss(.3,.42),R*.7,K%2?0xd6503f:0xc98a4a,0xf6d9a8,0xfff0dc);
        }
        break;
    case EFill::Wood:
        for(int K=0;K<7;++K)
        {
            const double A=2.4*K,Far=R*(K?.55:0.);
            const V Low(Far*cos(A),Far*sin(A),-R*.3);
            Pen.Rod(Low,Low+V(R*.12*cos(A),R*.12*sin(A),R*S.Toss(.9,1.4)),R*.15,Mix(S.Ink.Wood,0xe0ad74,S.Toss(0.,.6),.9f),5);
        }
        break;
    case EFill::Root:
        Rounds(R*.27,0xe2447a,0xffd9e2,0x5a4038,0x7fae4a,.96);
        Spray(S,Pen,V(0,0,R*.4),V::UpVector,8,R*.95,.8,R*.1,Coat(0x3c8a3e,.8f),Coat(0xa9d85e,.8f));
        break;
    case EFill::Leaf:
        Mound(0xa33a26,0xe88a30,R*.7);
        for(int K=0;K<14;++K)
        {
            const double A=2.4*K,Far=.95*FMath::Sqrt((K+.5)/14.);
            Chip(Pen,V(R*Far*cos(A),R*Far*sin(A),R*.72*(1.-Far*Far)+1.5),V(.6*Far*cos(A),.6*Far*sin(A),1.),R*.21,R*.18,10,Mix(0xd8432a,0xf7c04a,S.Toss(0.,1.),.85f),.5,A);
        }
        break;
    }
}

// The meal and the lanterns elsewhere in camp use this same ornament
// stream. Advance it by the fourteen draws formerly used for flame tips.
static void Flames(const FScene& S,int Id,const FSpot& At,double Up,double Size)
{
    for(int K=0;K<14;++K)S.Toss(0.,1.);
    const V Bed=S.Pen(Id,At).At(V(0,0,Up));
    S.Kit.Ignite(Id,Bed,30.*Size,81.*Size,20.*Size,Bed+V::UpVector*(48.*Size));
}

// ---- Camp furniture. Each call is one panel, with its own boxes and strength.

enum class ECook : uint8 {None,Crane,Sticks,Pan};
// Nine stones round a fire. It is either burning, or asleep under its ash with
// the last of the heat in the ends of the logs.
static int Hearth(FScene& S,const FSpot& At,bool Awake,ECook Cook=ECook::None)
{
    const int Id=S.Part(EPart::Masonry,150);
    S.Dig(Id,At,0,0,34,34,18);
    if(Cook==ECook::Crane)S.Hold(Id,At,V(0,0,62),V(17,17,17));
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    for(int K=0;K<9;++K)
    {
        const double A=Lap*(K+S.Toss(-.18,.18))/9.,X=41.*cos(A),Y=41.*sin(A);
        Pebble(S,Pen,V(X,Y,S.Rise(At,X,Y)+4.),S.Toss(10.5,14.5),S.Ink.Stone);
    }
    FForm({{-8,34,Coat(0x4c4350,.95f)},{5,30,Coat(0x5c5360,.95f)},{9,13,Coat(0x8d8792,.95f)},{9,0,Coat(0xa6a0aa,.95f)}}).Draw(Pen,10);
    const Coat Bark=Mix(S.Ink.Wood,Soot,.35,.9f),Char(0x2a2030,.95f);
    for(int K=0;K<4;++K)
    {
        const double A=Lap*K/4.+.4;
        const V Way(cos(A),sin(A),0.);
        if(Awake)Pen.Rod(Way*32.+V(0,0,6),Way*-5.+V(0,0,31),4.8,Bark,6);
        else
        {
            const V Tip=Way*(8.+3.*K)+V(0,0,12);
            Pen.Rod(Way*40.+V(0,0,8),Tip,5.,K%2?Char:Bark,6);
            Pen.Ball(Tip,V(5.4,5.4,4.8),Tone(Hue(0xff5a1e),.9f,0.f,.4f),6);
        }
    }
    if(Awake)Flames(S,Id,At,8.,1.);
    if(Cook==ECook::Crane)
    {
        const V Apex(0,0,134);
        for(int K=0;K<3;++K)
        {
            const double A=Lap*K/3.+.55,X=60.*cos(A),Y=60.*sin(A);
            Pen.Rod(V(X,Y,S.Rise(At,X,Y)-8.),V(X*-.14,Y*-.14,151.),2.7,Mix(S.Ink.Wood,Cream,.25),5);
        }
        Cord(Pen,FWay{Apex,V(0,0,74)},1.1,Coat(Soot,.5f,.4f),1);
        Kettle(Pen.Set(V(0,0,46),Q(V::UpVector,S.Toss(-.9,.9))),17.5,Coat(S.Ink.Hero[(S.Round+1)%3],.3f),Coat(Brass,.35f,.5f));
    }
    else if(Cook==ECook::Sticks)
    {
        // Supper on sticks, leaned in over the heat.
        for(int K=0;K<3;++K)
        {
            const double A=.9+1.3*K;
            const V Way(cos(A),sin(A),0.),Low=Way*52.+V(0,0,S.Rise(At,52.*Way.X,52.*Way.Y)-6.),Tip=Way*12.+V(0,0,50);
            Cord(Pen,FWay{Low,Tip},1.1,Coat(0xe0bd85,.8f),1);
            constexpr uint32 Bites[]={0xf2a5b4,0xfff3dc,0xa9c86a};
            for(int N=0;N<3;++N)Pen.Ball(FMath::Lerp(Tip,Low,.04+.13*N),V(5.),Coat(Bites[N],.6f),6);
        }
    }
    else if(Cook==ECook::Pan)
    {
        FForm({{0,15,Coat(Soot,.5f,.4f)},{2,19,Coat(Soot,.5f,.4f)},{7,21,Coat(Soot,.5f,.4f)},{7,19,Coat(0x4b3f4c,.6f)},{3,0,Coat(0x4b3f4c,.6f)}}).Draw(Pen.Set(V(12,0,24)),12);
        Pen.Rod(V(30,0,30),V(82,9,41),2.,Mix(S.Ink.Wood,Cream,.2),5);
        Heap(S,Pen.Set(V(12,0,29)),13.,EFill::Nut);
    }
    return Id;
}

// A seat cut from one trunk, lying along its own Y. A throw keeps the damp off.
static int Log(FScene& S,const FSpot& At,double Half,double R,int Throw=-1)
{
    const int Id=S.Part(EPart::Timber,110);
    S.Dig(Id,At,0,0,R*.82,Half,R*1.72);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const double Tilt=atan2(S.Rise(At,0,Half)-S.Rise(At,0,-Half),2.*Half);
    const Tint Bark=Hue(S.Ink.Wood),Pith=Hue(0xf0cf9a);
    const Coat Rough0=Tone(Dim(Bark,.72),.95f),Rough1=Tone(Dim(Bark,1.12),.95f),Ring0=Tone(Pith),Ring1=Tone(Dim(Pith,.8));
    FForm({{-Half,0,Ring0},{-Half,R*.5,Ring1},{-Half,R*.93,Ring0},{-Half,R*.93,Rough0},{-Half*.5,R*1.03,Rough1},{Half*.2,R*.97,Rough0},
        {Half,R,Rough1},{Half,R,Ring0},{Half,R*.5,Ring1},{Half,0,Ring0}}).Draw(Pen.Set(V(0,0,R*.84),Q(V::ForwardVector,Tilt-Quarter)),10);
    const double Knot=Half*S.Toss(.3,.6);
    Pen.Rod(V(-R*.3,Knot,R*1.2),V(-R*1.1,Knot+6.,R*2.1),R*.22,Rough0,5);
    if(Throw<0)return Id;
    const FDyes D=S.Ink.Set(Throw);
    Skin(Pen,8,4,false,[&](int I,int J)
    {
        const double A=2.1*(I/4.-1.),Y=-Half*.35+(J-2)*13.;
        return V((R+1.8)*sin(A),Y+2.*sin(3.*A),R*.84+(R+1.8)*cos(A)+Tilt*Y);
    },[&](int,int,int Col,int Row){return Tone(Woven(EWeave::Checks,D,Col,Row,8,4),.92f);},ELook::Inlaid);
    return Id;
}
// A round of trunk on end: a stool, a table or a chopping block.
static int Stump(FScene& S,const FSpot& At,double R,double Tall)
{
    const int Id=S.Part(EPart::Timber,110);
    S.Dig(Id,At,0,0,R*.84,R*.84,Tall);
    if(!S.Painting)return Id;
    const Tint Bark=Hue(S.Ink.Wood),Pith=Hue(0xf0cf9a);
    FForm({{-14,R*1.36,R*1.36,Tone(Dim(Bark,.7),.95f),.1},{5,R*1.12,R*1.12,Tone(Bark,.95f),.07},{Tall-3.,R*.98,R*.98,Tone(Dim(Bark,1.12),.95f),.03},{Tall,R*.93,Tone(Dim(Bark,1.12),.95f)},
        {Tall,R*.93,Tone(Pith)},{Tall+.4,R*.55,Tone(Dim(Pith,.82))},{Tall+.6,0,Tone(Pith)}},2.,5).Draw(S.Pen(Id,At),15);
    return Id;
}
// Somebody's whole house, strapped to one frame.
static int Pack(FScene& S,const FSpot& At,int Turn)
{
    const int Id=S.Part(EPart::Prop,90);
    S.Dig(Id,At,0,0,20,25,74);
    if(!S.Painting)return Id;
    const FDyes D=S.Ink.Set(Turn);
    const FPen Pen=S.Pen(Id,At).Set(V::ZeroVector,Q(V::RightVector,-.1));
    const Coat Hide(0x7a4a34,.6f),Main(D.Main,.85f),Lid=Tone(Dim(Hue(D.Main),.78),.85f);
    FForm({{-8,16,22,Lid},{5,20,25,Main},{34,19,24,Main},{52,16,21,Main},{56,0,0,Main}},3.4).Draw(Pen,12);
    FForm({{40,20.6,25.4,Lid},{54,18,23,Lid},{61,8,12,Lid},{62,0,0,Lid}},3.4).Draw(Pen,12);
    Chunk(Pen,V(20,0,20),V(6,14,11),3.,[&](int,int Row){return Coat(Row==3 || Row==4?D.Edge:D.Band,.85f);});
    for(double Side:{-1.,1.})
    {
        Pen.Ball(V(2,Side*25.,19),V(9,6,13),Coat(D.Edge,.85f),6);
        Pen.Box(V(20.4,Side*9.,44),V(1.2,1.8,11),Hide);
        Pen.Box(V(21.6,Side*9.,37),V(1,2.6,2.6),Coat(Brass,.35f,.5f));
    }
    // The bedroll rides on top, with its spiral showing at both ends.
    const Coat Roll(D.Band,.9f),End=Tone(Dim(Hue(D.Edge),.9),.9f);
    FForm({{-29,0,End},{-29,5,Roll},{-29,9.4,End},{-29,9.4,Roll},{-10,10,Roll},{-10,10,Hide},{-7,10.2,Hide},{-7,10.2,Roll},{7,10.2,Roll},{7,10.2,Hide},{10,10,Hide},{10,10,Roll},
        {29,9.4,Roll},{29,9.4,End},{29,5,Roll},{29,0,End}}).Draw(Pen.Set(V(-2,0,70),Q(V::ForwardVector,-Quarter)),9);
    Cup(Pen,V(9,31,30),4.6,Tin);
    return Id;
}
// An open slatted crate. It can be stacked: Under is what it stands on, and Up
// is how high that is.
static int Crate(FScene& S,const FSpot& At,V Half,uint32 Dye,EFill What,int Under=INDEX_NONE,double Up=0.)
{
    const int Id=S.Part(EPart::Timber,110,Under);
    const double Tall=Half.Z*2.;
    if(Under==INDEX_NONE)S.Dig(Id,At,0,0,Half.X,Half.Y,Tall);
    else S.Hold(Id,At,V(0,0,Up+Half.Z),Half);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At).Set(V(0,0,Up));
    const Coat Slat(Dye,.8f),Post=Tone(Dim(Hue(Dye),.7),.85f);
    const double Sunk=Under==INDEX_NONE?9.:0.;
    for(int K=0;K<4;++K)
        Pen.Box(V((K&1?1.:-1.)*(Half.X-3.),(K&2?1.:-1.)*(Half.Y-3.),(Tall-Sunk)*.5),V(3.4,3.4,(Tall+Sunk)*.5),Post);
    for(double Level:{.22,.76})for(double Side:{-1.,1.})
    {
        Pen.Box(V(Side*(Half.X-1.),0,Tall*Level),V(1.6,Half.Y-5.,Tall*.2),Slat);
        Pen.Box(V(0,Side*(Half.Y-1.),Tall*Level),V(Half.X-5.,1.6,Tall*.2),Slat);
    }
    Pen.Box(V(0,0,Tall*.43),V(Half.X-4.,Half.Y-4.,Tall*.42),Coat(Soot,.95f));
    Heap(S,Pen.Set(V(0,0,Tall*.88)),FMath::Min(Half.X,Half.Y)*.88,What);
    return Id;
}
// Lights the cells of an inlaid skin as strands of cane. Each looks full across its own width, so
// that it seems to pass over the next. Climbs says which of them run up the skin, the others go
// round it, and Full is how round they look. Below zero they look hollow, like cloth that is
// stretched between two seams.
template<class FClimbs>
static void Fibre(FMesh& M,int First,int Wide,const FClimbs& Climbs,double Full)
{
    for(int K=First;K<M.P.Num();K+=4)
    {
        const int Cell=(K-First)/4;
        const bool Up=Climbs(Cell%Wide,Cell/Wide);
        const V Round=M.P[K+1]-M.P[K]+M.P[K+3]-M.P[K+2],Rise=M.P[K+2]-M.P[K]+M.P[K+3]-M.P[K+1];
        const V Length=Up?Rise:Round,Width=Up?Round:Rise;
        const V Lean=(Width-Length*((Width|Length)/Length.SizeSquared())).GetSafeNormal()*Full;
        for(int N=0;N<4;++N)M.N[K+N]=(M.N[K+N]+Lean*((Up?N%2:N/2)?1.:-1.)).GetSafeNormal();
    }
}
// A woven basket. Over and under, with one bright band, and a plait for a rim. A handle is one
// cane. It comes down outside the plait, turns back on itself and is lashed there.
static int Basket(FScene& S,const FSpot& At,double R,double Tall,EFill What,bool Handle=false)
{
    const int Id=S.Part(EPart::Prop,85);
    S.Dig(Id,At,0,0,R*.82,R*.82,Tall);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    FMesh& M=Pen.Mesh;
    const Tint Cane=Hue(S.Ink.Dry),Shade=Dim(Cane,.68),Gay=Hue(S.Ink.Hero[S.Round%3]);
    // Cane has a skin with a shine to it. The light strands climb and the dark ones go round.
    constexpr int Strands=14;
    int First=M.P.Num();
    Skin(Pen,Strands,5,true,[&](int I,int J)
    {
        constexpr double Wide[]={.74,.92,1.,.98,.9,.96};
        const double A=Lap*I/Strands;
        return V(R*Wide[J]*cos(A),R*Wide[J]*sin(A),J?Tall*J/5.:-10.);
    },[&](int,int,int Col,int Row){return (Col+Row)%2?Tone(Cane,.56f):Tone(Row==3?Gay:Shade,.64f);},ELook::Inlaid);
    Fibre(M,First,Strands,[](int Col,int Row){return (Col+Row)%2>0;},.36);

    // The plait has one length for each strand of the wall. It leans forward up to the crest and
    // back again beyond it, and goes on down inside until it is under the edge of the goods, so
    // nobody can look past them. These are how far out it is, how high, and which way it looks.
    const double Wall=R*.96,Sill=4.+.125*R,Far[]={Wall+2.4,Wall+.1,R*.8},High[]={Tall-2.2,Tall+2.6,Tall-Sill};
    constexpr double Out[]={.95,.1,-.92},Up[]={-.31,.995,.39};
    First=M.P.Num();
    for(int Row=0;Row<2;++Row)for(int I=0;I<Strands;++I)
    {
        const int K=M.P.Num();
        for(int N=0;N<4;++N)
        {
            const int J=Row+N/2;
            const double A=Lap*(I+N%2+J%2)/Strands;
            const V Way(cos(A),sin(A),0.);
            M.Vertex(Pen.At(Way*Far[J]+V(0,0,High[J])),Pen.Pose.RotateVector(Way*Out[J]+V(0,0,Up[J])),
                Tone(Dim(Cane,(I%2?1.16:.86)*(J==2?.45:1.)),.56f));
        }
        // Each is folded along the shorter way across it, which keeps the rim round.
        if(Row==0)
        {
            M.Tri(K,K+2,K+1);
            M.Tri(K+1,K+2,K+3);
        }
        else
        {
            M.Tri(K,K+2,K+3);
            M.Tri(K,K+3,K+1);
        }
    }
    Fibre(M,First,Strands,[](int,int){return true;},.5);
    // Goods that come without a bed of their own have the dark of the basket under them.
    if(What==EFill::Cap || What==EFill::Wood || What==EFill::Gourd)
        Chip(Pen,V(0,0,Tall-Sill+.5),V::UpVector,R*.88,R*.88,8,Tone(Dim(Cane,.26),.9f));

    if(Handle)
    {
        // Half of the cane, from its end up to the middle: how far out and how high, each as a
        // share of R and some centimetres more, and how far it lies to one side.
        static constexpr double Bow[][5]={{.96,2.6,0,-4.5,-3.4},{.96,2.6,0,-8.5,-1.8},{.96,2.6,0,-6.5,0},{.945,0,.4,0,0},{.755,0,.745,0,0},{.42,0,.965,0,0},{0,0,1.025,0,0}};
        Limb(Pen,12,4,[&](double T)
        {
            const int K=FMath::RoundToInt32(T*12.);
            const auto& P=Bow[FMath::Min(K,12-K)];
            const double Half=K<6?-1.:1.;
            return V(Half*P[4],Half*(P[0]*R+P[1]),Tall+P[2]*R+P[3]);
        },[](double){return 2.1;},[&](double){return Tone(Dim(Cane,.8),.56f);});
        // Two turns of cane bind it to the plait, and its end is hidden under them. They are
        // wide below, where it lies there and back, and close in on the one cane above.
        for(double Side:{-1.,1.})
        {
            First=M.P.Num();
            Skin(Pen.Set(V(0,Side*Wall,Tall-5.6)),3,2,false,[Side](int I,int J)
            {
                const double Along[]={2.75,1.7,-4.6+1.45*J,-6.8+2.03*J};
                return V(Side*Along[I],Side*(I%3?5.-.42*J:.3-.45*J),2.1*J);
            },[&](int,int,int,int){return Tone(Dim(Cane,1.16),.56f);},ELook::Inlaid);
            Fibre(M,First,3,[](int,int){return false;},.55);
        }
    }
    Heap(S,Pen.Set(V(0,0,Tall-3.)),R*.86,What);
    return Id;
}
// A tall jar. The glaze stops short of the foot and the slip runs from the neck.
static int Jar(FScene& S,const FSpot& At,double R,double Tall,uint32 Glaze,uint32 Slip)
{
    const int Id=S.Part(EPart::Masonry,120);
    S.Dig(Id,At,0,0,R*.8,R*.8,Tall);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Clay(0xb8683f,.8f),Glass(Glaze,.2f,.05f),Milk(Slip,.25f),Dark(Soot,.9f);
    const FForm Body({{-8,R*.54,Clay},{Tall*.05,R*.62,Clay},{Tall*.32,R*.96,Clay},{Tall*.32,R*.96,Glass},{Tall*.54,R,Glass},{Tall*.72,R*.78,Glass},{Tall*.72,R*.78,Milk},
        {Tall*.84,R*.46,Milk},{Tall*.9,R*.4,Milk},{Tall*.97,R*.54,Milk},{Tall,R*.52,Milk},{Tall,R*.52,Dark},{Tall-5.,R*.3,Dark},{Tall-8.,0,Dark}});
    Body.Draw(Pen,13);
    for(int K=0;K<6;++K)
    {
        const double A=Lap*(K+S.Toss(-.2,.2))/6.,Down=S.Toss(.05,.15);
        Chip(Pen,Body(A,Tall*(.72-Down*.5)),V(cos(A),sin(A),.3),R*.16,Tall*Down,8,Milk);
    }
    for(double Side:{-1.,1.})Pen.Ring(V(0,Side*R*.62,Tall*.8),R*.2,R*.06,Milk,Q(V::RightVector,Quarter),8,4);
    return Id;
}
static int Barrel(FScene& S,const FSpot& At,double R,double Tall,uint32 Dye,int Under=INDEX_NONE,double Up=0.)
{
    const int Id=S.Part(EPart::Timber,130,Under);
    if(Under==INDEX_NONE)S.Dig(Id,At,0,0,R*.84,R*.84,Tall);
    else S.Hold(Id,At,V(0,0,Up+Tall*.5),V(R*.84,R*.84,Tall*.5));
    if(!S.Painting)return Id;
    const double Foot=Under==INDEX_NONE?-9.:0.;
    const Coat Stave(Dye,.7f),Bright=Tone(Dim(Hue(Dye),1.18),.7f),Iron(0x5b5566,.45f,.5f),Top=Tone(Blend(Hue(Dye),Hue(Cream),.4),.75f);
    const Coat Worn(Dim(Iron.Color,1.35),.36f,.5f),Dull(Dim(Iron.Color,.55),.6f,.4f),Shade=Tone(Dim(Top.Color,.8),.75f);
    const FPen Pen=S.Pen(Id,At).Set(V(0,0,Up));
    constexpr int Sides=16;
    // The staves run on behind the hoops, and their ends stand proud of the head.
    FForm({{Foot,R*.82,Stave},{Tall*.18,R*.925,Stave},{Tall*.5,R,Bright},{Tall*.82,R*.925,Stave},{Tall-1.2,R*.845,Stave},{Tall,R*.81,Bright},
        {Tall,R*.81,Top},{Tall-3.,R*.76,Shade},{Tall-3.,0,Top}}).Draw(Pen,Sides);
    // Both edges of a hoop roll over into the wood. It is rubbed bright where it is widest.
    FForm({{Tall*.135,R*.885,Dull},{Tall*.15,R*.935,Iron},{Tall*.21,R*.952,Worn},{Tall*.225,R*.92,Dull}}).Draw(Pen,Sides);
    FForm({{Tall*.775,R*.92,Dull},{Tall*.79,R*.952,Worn},{Tall*.85,R*.93,Iron},{Tall*.865,R*.885,Dull}}).Draw(Pen,Sides);
    return Id;
}
// Two sacks tied at the neck, and one that has been opened to show the goods.
static int Sacks(FScene& S,const FSpot& At,uint32 Dye,EFill What)
{
    const int Id=S.Part(EPart::Prop,100);
    S.Dig(Id,At,0,0,26,46,40);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Cloth(Dye,.92f),Seam=Tone(Dim(Hue(Dye),.8),.92f),Tie(S.Ink.Hero[(S.Round+2)%3],.8f);
    for(int K=0;K<2;++K)
        FForm({{-8,20,18,Seam,.03},{6,25,22,Cloth,.03},{24,23,20,Cloth,.04},{37,12,11,Cloth,.08},{41,6.4,6.4,Cloth,.1},{41,6.8,6.8,Tie},{44,6.8,6.8,Tie},{44,6.4,6.4,Cloth,.1},{53,12,11,Seam,.16}},2.5,7)
            .Draw(Pen.Set(V(-4.+6.*K,-26.+25.*K,S.Rise(At,-4.+6.*K,-26.+25.*K)),Q(V::ForwardVector,K?-.07:.12)*Q(V::UpVector,1.3*K)),14);
    const FPen Open=Pen.Set(V(8,27,S.Rise(At,8,27)));
    FForm({{-8,18,18,Seam},{5,22,22,Cloth,.03},{24,21,21,Cloth,.04},{31,21,21,Seam,.08},{30,17,17,Seam,.08}},2.4,7).Draw(Open,14);
    Heap(S,Open.Set(V(0,0,28)),16.,What);
    return Id;
}
// A plank on two rounds of trunk. A seat at 44 cm, or a table at any height.
static int Bench(FScene& S,const FSpot& At,double Deep,double Half,double Tall,uint32 Dye)
{
    const int Id=S.Part(EPart::Timber,110);
    S.Dig(Id,At,0,0,Deep,Half,Tall);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    for(double Side:{-1.,1.})
        FForm({{-14,Deep*.72,Mix(S.Ink.Wood,Soot,.3,.95f)},{Tall-7.,Deep*.62,Mix(S.Ink.Wood,Soot,.1,.95f)}}).Draw(Pen.Set(V(0,Side*Half*.66,0)),9);
    for(int K=0;K<2;++K)Plank(Pen,V(Deep*(K-.5),S.Toss(-3.,3.),Tall-3.),V(Deep*.48,Half,3.4),Tone(Dim(Hue(Dye),1.-.1*K),.75f),Q(V::UpVector,S.Toss(-.012,.012)));
    return Id;
}
// How a hub ends: under the cap of its axle, between two arms that hold it, or
// around the hole that an axle has left.
enum class EHub : uint8 {Capped,Held,Empty};
// A spoked wheel in the pen's own XZ plane. An iron tyre, round in section, grips
// a slim wooden rim, and turned spokes run from there to an iron hub. Outer is the
// side of Y that the hub ends on, and Gauge is half the depth of the rim.
static void Wheel(const FPen& Pen,double R,Coat Tyre,Coat Spoke,EHub End,double Outer=1.,double Gauge=0.,int Spokes=8,double Spin=.2)
{
    const double G=Gauge>0.?Gauge:R*.1,Half=R*.2,Nave=.8*G+.08*R;
    const Coat Worn(Dim(Tyre.Color,1.35),Tyre.Rough*.8f,Tyre.Metal),Deep(Dim(Tyre.Color,.62),Tyre.Rough,Tyre.Metal);
    const Coat Shade(Dim(Spoke.Color,.7),Spoke.Rough,Spoke.Metal);
    // As many sides as keep the tread within two millimetres of a true circle.
    const int Sides=4*FMath::RoundToInt32(1.2*FMath::Sqrt(R+G)),Turned=FMath::Max(8,Sides/3);
    const FPen Axle=Pen.Set(V::ZeroVector,Q(V::ForwardVector,Outer<0.?Quarter:-Quarter));
    // Over the outside in iron, then back along the inside in wood. The wood flares
    // out to end just under the iron, so the edge between them is one crisp line and
    // no daylight shows through it.
    FForm({{-.74*G,R-.5*G,Deep},{-.92*G,R+.05*G,Tyre},{-.72*G,R+.7*G,Worn},{0.,R+G,Tyre},
        {.72*G,R+.7*G,Worn},{.92*G,R+.05*G,Tyre},{.74*G,R-.5*G,Deep}}).Draw(Axle,Sides);
    FForm({{.78*G,R-.36*G,Shade},{.6*G,R-.72*G,Spoke},{0.,R-G,Spoke},{-.6*G,R-.72*G,Spoke},{-.78*G,R-.36*G,Shade}}).Draw(Axle,Sides);
    // Both ends of a spoke are let into what they carry, so neither is closed.
    for(int K=0;K<Spokes;++K)
    {
        const double A=Lap*K/Spokes+Spin;
        const V Way(cos(A),0.,sin(A));
        Limb(Pen,2,6,[&](double T){return Way*FMath::Lerp(.5*Nave,R-.3*G,T);},[G](double T){return G*(T<.25?.6:T<.75?.46:.5);},
            [&](double T){return T<.25 || T>.75?Shade:Spoke;},V::RightVector,1.1);
    }
    FForm({{-Half,.48*Nave,Deep},{-Half,.8*Nave,Deep},{-.82*Half,.96*Nave,Tyre},{-.55*Half,.82*Nave,Deep},{-.22*Half,Nave,Tyre},
        {.22*Half,Nave,Tyre},{.55*Half,.82*Nave,Deep},{.82*Half,.96*Nave,Worn},{Half,.8*Nave,Tyre},{Half,.48*Nave,Deep}}).Draw(Axle,Turned);
    if(End==EHub::Capped)
        FForm({{Half,.48*Nave,Tyre},{1.16*Half,.4*Nave,Worn},{1.24*Half,0.,Worn}}).Draw(Axle,Turned);
    if(End==EHub::Empty)
    {
        const Coat Bore(Soot,.9f);
        FForm({{Half,.48*Nave,Bore},{.5*Half,.46*Nave,Bore},{.5*Half,0.,Bore}}).Draw(Axle,Turned);
    }
}
// The iron eye that one end of an axle turns in, and that closes the arm it sits
// on. The pen's Z runs out along the axle.
static void Bearing(const FPen& Pen,double R,double From,double To,Coat Iron)
{
    const Coat Worn(Dim(Iron.Color,1.35),Iron.Rough*.8f,Iron.Metal);
    FForm({{From,.84*R,Iron},{From+.2*(To-From),R,Iron},{To-.25*(To-From),R,Iron},{To,.7*R,Worn},{To+.1*R,0.,Worn}}).Draw(Pen,8);
}
// One wheel, two handles and a load. It is parked with its nose along +X.
static int Barrow(FScene& S,const FSpot& At,uint32 Dye,EFill What)
{
    const int Id=S.Part(EPart::Timber,120);
    S.Dig(Id,At,2,0,42,28,60);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Body(Dye,.6f),Dark=Tone(Dim(Hue(Dye),.6),.75f),Wood=Mix(S.Ink.Wood,Cream,.15,.8f),Iron(0x5b5566,.45f,.5f);
    FForm({{25,25,18,Dark},{56,43,29,Body},{56,43,29,Wood},{59,43,29,Wood},{59,40,26,Dark},{50,34,22,Dark},{50,0,0,Dark}},5.).Draw(Pen,16);
    const Coat Grip(S.Ink.Hero[(S.Round+1)%3],.7f);
    Wheel(Pen.Set(V(54,0,16)),15.,Iron,Wood,EHub::Held,1.,2.8,6,.3);
    for(double Side:{-1.,1.})
    {
        Cord(Pen,FWay{V(56,Side*6.,16),V(20,Side*17.,25),V(-40,Side*22.,36),V(-88,Side*24.,56)},2.7,Wood,6,5);
        Bearing(Pen.Set(V(54,0,16),Q(V::ForwardVector,Side<0.?Quarter:-Quarter)),3.9,3.1,9.,Iron);
        Pen.Rod(V(-24,Side*20.,34),V(-31,Side*23.,S.Rise(At,-31.,Side*23.)-8.),2.6,Wood,5);
        // A grip turned to fill the hand, and round at the end.
        Limb(Pen,4,8,FWay{V(-88,Side*24.,56),V(-74,Side*23.5,51)},[](double T){return T<.1?0.:T<.4?3.2:T<.6?3.5:T<.9?3.3:2.9;},[&](double){return Grip;});
    }
    Heap(S,Pen.Set(V(0,0,52)),29.,What);
    return Id;
}
// A tied bale. The caller stacks them, and gives each its own box.
static void Bale(const FScene& S,const FPen& Pen,V Mid,V Half,double Yaw=0.)
{
    const Q Twist(V::UpVector,Yaw);
    const Tint Gold=Hue(S.Ink.Dry),Pale=Hue(0xffe6a4);
    Chunk(Pen,Mid,Half,4.5,[&](int Col,int Row){return Tone(Blend(Dim(Gold,.82),Pale,.12+.15*((Col*5+Row*3)%5)),.95f);},ELook::Cut,Twist);
    for(double Side:{-1.,1.})
        Pen.Box(Mid+Twist.RotateVector(V(0,Side*Half.Y*.44,0)),V(Half.X+.9,1.3,Half.Z+.9),Coat(S.Ink.Hero[S.Round%3],.8f),Twist);
}

// ---- Shelter. Every tent is open at the front, and can be shot through there.

// An A-frame with its door towards +X. The fly goes over a ridge pole that bends a
// little under it, and sags between its pegs. The flaps are tied back and somebody's
// bed shows inside. Aboard something, it is tied to the boards and has no guys.
static int Ridge(FScene& S,const FSpot& At,double L,double W,double H,const FDyes& D,EWeave Weave,bool Lit,int Under=INDEX_NONE)
{
    const int Id=S.Part(EPart::Prop,140,Under);
    const double Slant=FMath::Sqrt(W*W+H*H),Half=Slant*.5+12.;
    for(double Side:{-1.,1.})
    {
        const V Fall=V(0,Side*W,-H)/Slant;
        S.Hold(Id,At,V(0,0,H)+Fall*Half,V(L,3.5,Half),Q::FindBetweenNormals(V::UpVector,-Fall));
    }
    S.Dig(Id,At,5.-L,0,5,W*.5,H*.58);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.12,.8f),Twine(Hemp,.9f);
    const float Warm=Lit?.3f:0.f;

    // Everything below goes by U, the way along the ridge from -1 at the back to 1 at the
    // door. The pole runs straight from knot to knot, and the cloth has a corner over every
    // one of its knots, so neither of them can cut into the other. Wrap is how far from the
    // heart of the pole the cloth goes round it.
    constexpr double Wrap=3.9;
    auto Sag=[](double U){const double A=FMath::Abs(U);return 4.5*(A<.5?1.-.5*A:1.5*(1.-A));};
    auto Heart=[&](double U){return H+1.-Sag(U);};
    auto Slack=[](double U){return .35+.65*(1.-U*U);};
    // The angle at which the cloth leaves the pole. It is a tangent, so there is no fold.
    auto Lean=[&](double U){return atan2(W-Wrap-31.4*Slack(U),H);};
    // One side of the fly, along the ridge and then down from it.
    auto Slope=[&](double Side,double U,double T)
    {
        const double X=U*L;
        return V(X*(1.+.06*T),Side*(FMath::Lerp(Wrap*cos(Lean(U)),W,T)-10.*Slack(U)*sin(UE_DOUBLE_PI*T)),
            FMath::Lerp(Heart(U)+Wrap*sin(Lean(U)),S.Rise(At,X,Side*W)+3.,T));
    };
    // Both halves are sewn under one strip of stronger cloth that goes over the pole. Its
    // edges are rolled in and end right on the first row of the fly, a little unevenly, and
    // years of sun have bleached it along the top.
    Skin(Pen,8,7,false,[&](int I,int J)
    {
        const double U=I/4.-1.,Side=J<4?-1.:1.,Off=Lean(U);
        const int Step=J<4?J:7-J;
        if(Step<2)
        {
            const V Seam=FMath::Lerp(Slope(Side,U,0.),Slope(Side,U,.25),.2+.025*sin(5.*U+2.*Side));
            return Seam+V(0.,Side*cos(Off),sin(Off))*(Step?.8:-.1);
        }
        const double A=UE_DOUBLE_PI-Off-(UE_DOUBLE_PI-2.*Off)*(J-2)/3.;
        return V(U*L,(Wrap+.5)*cos(A),Heart(U)+(Wrap+.5)*sin(A));
    },[&](int I,int J,int,int)
    {
        constexpr double Day[]={.55,.9,1.02,1.1};
        const int Step=J<4?J:7-J;
        return Tone(Dim(Blend(Hue(D.Edge),Hue(Cream),Step==3?.22:0.),Day[Step]*(1.+.04*sin(2.7*I))),.85f);
    });
    for(double Side:{-1.,1.})
    {
        // The free edges are turned under. That gives the cloth a thickness, and an edge that
        // takes a light of its own. The hem is one more cell all round the pattern.
        const V Down=V(0,Side*W,-H)/Slant,Inside=V(0,-Side*H,-W)/Slant;
        Skin(Pen,10,5,false,[&](int I,int J)
        {
            const bool End=I==0 || I==10,Foot=J==5;
            V P=Slope(Side,FMath::Clamp((I-5)/4.,-1.,1.),FMath::Min(J/4.,1.));
            if(End)P.X+=I?.9:-.9;
            if(Foot)P+=Down*.9;
            if(End || Foot)P+=Inside*1.3;
            return P;
        },[&](int,int J,int Col,int Row)
        {
            if(Col==0 || Col==9 || Row==4)return Tone(Dim(Hue(D.Edge),.78),.85f);
            return Tone(Dim(Row==3?Hue(D.Edge):Woven(Weave,D,Col-1,Row,8,4),1.06-.05*J),.85f,0.f,Warm*(Row==1 || Row==2?1.f:.4f));
        },ELook::Inlaid);
        // A flap of the door, folded on itself and tied back at the waist. It is sewn to the
        // front edge at the very corners that the fly has there.
        Skin(Pen,3,5,false,[&](int I,int J)
        {
            constexpr double Fall[]={0.,.25,.4,.5,.75,1.},Fold[]={2.,12.,9.,14.,26.,33.};
            const double F=Fold[J]*FMath::Min(I,2)*.5;
            const V Sewn=J==2?FMath::Lerp(Slope(Side,1.,.25),Slope(Side,1.,.5),.6):Slope(Side,1.,Fall[J]);
            return Sewn+V(F*.75,Side*F*.65,I==1 && J?3.:0.)+(I==3?V(-1.1,Side*.6,0.):V::ZeroVector);
        },[&](int I,int,int,int){return Tone(Dim(Hue(D.Edge),I==1?1.12:I==3?.62:.92),.85f);});
        // The front poles cross under the ridge, one before the other, and stand clear of the
        // cloth all the way down.
        const double Front=L+(Side<0.?9.4:3.6),Peg0=Side*W*1.04;
        Pen.Rod(V(Front,Peg0,S.Rise(At,L+3.,Side*W)-12.),V(Front,Peg0*-29./H,H+17.),3.,Wood,6);
        if(Under!=INDEX_NONE)continue;
        const V Head(L+5.,0,H+2.),Peg(L+58.,Side*(W+36.),S.Rise(At,L+58.,Side*(W+36.)));
        Cord(Pen,FWay{Head,(Head+Peg)*.5-V(0,0,6),Peg+V(0,0,5)},1.,Twine,4);
        Pen.Rod(Peg-V(0,0,8),Peg+V(5,Side*4.,9),1.9,Wood,4);
    }
    // The back is sewn to the fly corner by corner, and hangs in a little. Its upper edge
    // passes below the pole, which leaves the tent between this and the strip above.
    Skin(Pen,4,4,false,[&](int I,int J)
    {
        const double T=1.-J/4.,Across=I/4.;
        const bool Between=I%4>0;
        if(J==4 && Between)
        {
            // From where one side leaves the pole, round below it to where the other does.
            const double Off=Lean(-1.),A=UE_DOUBLE_PI-Off+(UE_DOUBLE_PI+2.*Off)*Across;
            return V(-L,Wrap*cos(A),Heart(-1.)+Wrap*sin(A));
        }
        V P=FMath::Lerp(Slope(-1.,-1.,T),Slope(1.,-1.,T),Across);
        if(Between)P.X+=4.*sin(UE_DOUBLE_PI*Across)*sin(UE_DOUBLE_PI*T);
        if(Between && J==0)P.Z=S.Rise(At,P.X,P.Y)+2.;
        return P;
    },[&](int I,int,int,int){return Tone(Dim(Hue(D.Main),.72+.06*I),.85f,0.f,Warm*.6f);});
    // The ridge pole, sawn off at both ends, and the lashing that holds the front poles.
    const Coat Sawn=Tone(Blend(Wood.Color,Hue(0xf0cf9a),.6),.85f),Dark=Tone(Dim(Twine.Color,.6),.9f);
    const double Rear=Sag(1.+12./L),Fore=Sag(1.+16./L);
    FForm({{-L-12.,0.,0.,Sawn,0.,0.,Rear},{-L-12.,3.1,3.1,Sawn,0.,0.,Rear},{-L-12.,3.1,3.1,Wood,0.,0.,Rear},{-.5*L,3.4,3.4,Wood,0.,0.,Sag(.5)},{0.,3.4,3.4,Wood,0.,0.,Sag(0.)},
        {.5*L,3.4,3.4,Wood,0.,0.,Sag(.5)},{L+16.,3.,3.,Wood,0.,0.,Fore},{L+16.,3.,3.,Sawn,0.,0.,Fore},{L+16.,0.,0.,Sawn,0.,0.,Fore}})
        .Draw(Pen.Set(V(0,0,H+1.),Q(V::RightVector,Quarter)),8);
    FForm({{-3.6,6.2,6.8,Dark},{-2.,7.4,8.,Twine},{0.,6.7,7.3,Dark},{2.,7.4,8.,Twine},{3.6,6.2,6.8,Dark}}).Draw(Pen.Set(V(L+6.5,0,H-12.),Q(V::ForwardVector,Quarter)),10);
    Skin(Pen,2,4,false,[&](int I,int J)
    {
        const double X=L*(J*.47-.96),Y=W*.9*(I-1);
        return V(X,Y,S.Rise(At,X,Y)+2.8);
    },[&](int,int J,int,int){return Tone(Dim(Hue(D.Edge),.42+.06*J),.95f);});
    Bedding(Pen.Set(V(-L*.08,-W*.34,S.Rise(At,0,-W*.34)+4.)),D.Band,D.Edge,S.Ink.Linen);
    if(Lit)
    {
        Cord(Pen,FWay{V(L*.3,0,Heart(.3)),V(L*.3,0,H-13.)},.7,Twine,1);
        Lantern(S,Id,Pen,V(L*.3,0,H-13.),8.5,0xffb85a,.9f);
    }
    return Id;
}

// A sheet pegged down at the back and held up in front on two poles.
static int Leanto(FScene& S,const FSpot& At,double Deep,double Wide,double H,const FDyes& D,EWeave Weave)
{
    const int Id=S.Part(EPart::Prop,130);
    const double Angle=atan2(H,2.*Deep),Long=FMath::Sqrt(H*H+4.*Deep*Deep);
    for(double Side:{-1.,1.})S.Dig(Id,At,Deep,Side*Wide,4,4,H);
    S.Hold(Id,At,V(-9.*cos(Angle),0,H*.5-9.*sin(Angle)),V(Long*.5+9.,Wide,3.5),Q(V::RightVector,-Angle));
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.12,.8f);
    auto Sheet=[&](double U,double T)           // across, and forward from the pegs
    {
        const double Y=U*Wide*1.05,Slack=1.-U*U;
        return V(FMath::Lerp(-Deep,Deep+5.,T),Y,FMath::Lerp(S.Rise(At,-Deep,Y)+2.,H+3.,T)-15.*sin(UE_DOUBLE_PI*T)-11.*Slack*T*T);
    };
    Skin(Pen,8,6,false,[&](int I,int J){return Sheet(I/4.-1.,J/6.);},[&](int,int J,int Col,int Row)
    {
        return Tone(Dim(Woven(Weave,D,Col,Row,8,6),.9+.03*J),.85f);
    },ELook::Inlaid);
    // Only the scalloped edge is loose enough to move.
    Skin(S.Air(Id,At),16,1,false,[&](int I,int J){return Sheet(I/8.-1.,1.)+V(2.*J,0,J?(I%2?-21.:-11.):0.);},
        [&](int I,int J,int,int){return Loose(Hue(I/2%2?D.Edge:D.Band),.3*J);});
    for(double Side:{-1.,1.})
    {
        const V Head(Deep,Side*Wide,H+6.),Peg(Deep+56.,Side*(Wide+40.),S.Rise(At,Deep+56.,Side*(Wide+40.)));
        Pen.Rod(V(Deep,Side*Wide,S.Rise(At,Deep,Side*Wide)-14.),V(Deep,Side*Wide,H+13.),3.5,Wood,6);
        Pen.Ball(V(Deep,Side*Wide,H+15.),V(5.),Coat(S.Ink.Trim,.4f,.2f),6);
        Cord(Pen,FWay{Head,(Head+Peg)*.5-V(0,0,6),Peg+V(0,0,5)},1.,Coat(Hemp,.9f),4);
        Pen.Rod(Peg-V(0,0,8),Peg+V(5,Side*4.,9),1.9,Wood,4);
    }
    return Id;
}

enum class EShell : uint8 {Bell,Dome,Tipi};
// A round tent. Two sides, a back and a crown are solid, and the door towards +X
// is a real gap that narrows to nothing two thirds of the way up.
static int Pavilion(FScene& S,const FSpot& At,EShell Shell,double R,double H,const FDyes& D,EWeave Weave,bool Lit)
{
    const int Id=S.Part(EPart::Prop,160);
    const double Wall=H*(Shell==EShell::Tipi?.4:.46),Crown=R*(Shell==EShell::Dome?.58:Shell==EShell::Tipi?.34:.4);
    for(double Side:{-1.,1.})S.Dig(Id,At,-R*.08,Side*R*(Shell==EShell::Tipi?.62:.7),R*.52,6,Wall);
    S.Dig(Id,At,-R*.68,0,6,R*.58,Wall);
    S.Hold(Id,At,V(-R*.04,0,H*.55),V(Crown,Crown,H*.13));
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    FMesh& M=Pen.Mesh;
    const bool Bell=Shell==EShell::Bell,Dome=Shell==EShell::Dome;
    const Coat Wood=Mix(S.Ink.Wood,Cream,.12,.8f),Sawn=Tone(Blend(Wood.Color,Hue(0xf0cf9a),.6),.85f);
    const Coat Twine(Hemp,.9f),Cleft=Tone(Dim(Twine.Color,.6),.9f);
    // As matt as this, cloth is left alone by the engraver. With any more shine the darker dyes
    // would pass for timber and be given a grain.
    constexpr float Canvas=.95f;
    const Coat Bound=Tone(Dim(Hue(D.Edge),.8),Canvas,0.f,Lit?.1f:0.f);

    // The cloth is stretched from rib to rib, and every bay between two of them is pulled a
    // little hollow. A dome has its two hoops there, a tipi its poles, and a bell the ropes that
    // it is held by. The first bay begins at the door and the last one ends there, which makes
    // one more of them than there are ribs.
    static constexpr double Spokes[]={1.05,2.1,3.15,4.2,5.25},Hoops[]={.75,2.4,.75+UE_DOUBLE_PI,2.4+UE_DOUBLE_PI};
    const TConstArrayView<double> Ribs=Dome?TConstArrayView<double>(Hoops):TConstArrayView<double>(Spokes);
    const int Last=Ribs.Num(),Widths=Dome?4:3;
    // How far out it is at a share of the way up. The wall of a bell stays back under the eave,
    // and the top of a tipi is drawn in by a rope.
    auto Girth=[&](double T)
    {
        if(Dome)return R*cos(Quarter*T);
        if(Bell)return R*(T<.3?1.-T/7.5:.95*pow(1.-(T-.3)/.7,1.2)+.02);
        return R*(1.-.95*T-.35*FMath::Max(0.,T-.81));
    };
    auto Point=[&](double A,double T,double Far)
    {
        return V(Far*cos(A),Far*sin(A),FMath::Lerp(S.Rise(At,R*cos(A),R*sin(A))-1.,H,Dome?sin(Quarter*T):T));
    };
    // Half of the door, as an angle. Its edge is bound with a roll that is Hem thick each way,
    // and lies all on the far side of the gap.
    constexpr double Hem=2.6;
    auto Gap=[](double T){return .52*FMath::Max(0.,1.-T/.7);};
    // One bay, across and up. It stops short of its ribs to leave room for a tape.
    auto Cloth=[&](int Bay,double U,double T)
    {
        const bool Front=Bay==0 || Bay==Last;
        const double Far=Girth(T),Door=Gap(T)+(T<.7?Hem/Far:0.);
        const double From=Bay?Ribs[Bay-1]:Door,To=Bay<Last?Ribs[Bay]:Lap-Door;
        const double Tape=Dome?0.:FMath::Min(.1,2.2/(Far*(To-From)));
        const double Across=FMath::Lerp(Bay?Tape:0.,Bay<Last?1.-Tape:1.,U);
        const double Hollow=(Front?.022:.055)*sin(UE_DOUBLE_PI*(.12+.88*T))*4.*Across*(1.-Across);
        return Point(FMath::Lerp(From,To,Across),T,Far*(1.-Hollow));
    };
    // Every width of cloth has a dye of its own in every row. The rows along the ground and over
    // the eave are edging, and the pattern starts again above the door.
    auto Dyed=[&](int Col,int Row)
    {
        const int Step=Row<5?Row:Row-5;
        const Tint Base=Row==0 || Row==2?Hue(D.Edge):Weave==EWeave::Bands?Hue(Col%2?D.Band:D.Main):Woven(Weave,D,Col+1,Step+1,20,20);
        return Tone(Dim(Base,.94+.03*((Col*3+Step)%4)),Canvas,0.f,Lit?(Row?.3f:.1f):0.f);
    };
    // Sews one tier of it together, all the way round. A roof has a lip, which is turned down in
    // front of the wall and comes before its first row.
    auto Sew=[&](TConstArrayView<double> Rows,int Lip)
    {
        auto Corner=[&](int Bay,double U,int J)
        {
            V P=Cloth(Bay,U,Rows[J]);
            if(Lip && J==0)P+=V(V2(P).GetSafeNormal()*.8,-5.5);
            return P;
        };
        for(int Bay=0;Bay<=Last;++Bay)
        {
            const int Count=Bay && Bay<Last?Widths:2,Start=Bay?2+Widths*(Bay-1):0;
            int First=M.P.Num();
            Skin(Pen,Count,Rows.Num()-1,false,[&](int I,int J){return Corner(Bay,double(I)/Count,J);},
                [&](int,int,int Col,int Row){return Lip && Row==0?Bound:Dyed(Start+Col,Lip+Row);},ELook::Inlaid);
            // Its seams are tight, and the cloth gives a little between them.
            Fibre(M,First,Count,[](int,int){return true;},-.1);
            if(Dome || Bay==Last)continue;
            // A tape over the rib, lit as round as if there were a cord in it.
            First=M.P.Num();
            Skin(Pen,1,Rows.Num()-1,false,[&](int I,int J){return Corner(Bay+I,I?0.:1.,J);},[&](int,int,int,int){return Bound;},ELook::Inlaid);
            Fibre(M,First,1,[](int,int){return true;},.5);
        }
    };
    static constexpr double Skirt[]={0.,.15,.299},Roof[]={.3,.3,.43,.56,.7,.8,.91};
    static constexpr double Vault[]={0.,.14,.28,.42,.56,.7,.8,.9,1.},Cone[]={0.,.14,.28,.42,.56,.7,.81,.94};
    if(Bell)
    {
        Sew(Skirt,0);
        Sew(Roof,1);
    }
    else if(Dome)Sew(Vault,0);
    else Sew(Cone,0);

    for(double Side:{-1.,1.})
    {
        // The roll that binds the door goes along the edge of the cloth. Above the door it lies
        // beside the other one and runs out into the seam.
        auto Edge=[&](int J)
        {
            static constexpr double Climb[][7]={{0.,.14,.28,.42,.56,.7,.78},{0.,.15,.3,.43,.56,.7,.78}};
            const double T=Climb[Bell?1:0][J],Far=Girth(T);
            return Point(Side*(Gap(T)+(J<6?Hem:1.)/Far),T,Far+1.);
        };
        Limb(Pen,6,5,[&](double T)
        {
            const int J=FMath::RoundToInt32(6.*T);
            return Edge(J)-V(0,0,J?0.:7.);
        },[&](double T){return T<1.?Hem:0.;},[&](double){return Tone(Dim(Hue(D.Edge),1.08),Canvas);});
        // A flap is folded back from it, with its own edge turned in, and tied at the waist.
        Skin(Pen,3,5,false,[&](int I,int J)
        {
            constexpr double Fold[]={36.,27.,9.,20.,11.,2.};
            const int K=Side>0.?I:3-I;
            const double Out=.5*FMath::Min(K,2)*Fold[J],Full=K==1?.15*Fold[J]:0.;
            V P=Edge(J)+V(.8*Out-.5*Full-(K==3?2.4:0.),Side*(.5*Out+.8*Full),K==1 && J?3.:0.);
            if(J==0)P.Z=S.Rise(At,P.X,P.Y)+1.;
            return P;
        },[&](int I,int,int,int)
        {
            constexpr double Day[]={.86,1.12,1.,.6};
            return Tone(Dim(Hue(D.Edge),Day[Side>0.?I:3-I]),Canvas);
        });
        Skin(Pen.Set(Edge(2)+V(2.6,Side*1.6,0.),Q(V::UpVector,Side*.56)),7,1,true,[](int I,int J)
        {
            const double A=Lap*I/7.;
            return V(6.6*cos(A),3.7*sin(A),J?1.9:-1.9);
        },[&](int,int,int,int){return Twine;});
    }
    Bedding(Pen.Set(V(-R*.2,-R*.26,S.Rise(At,-R*.2,-R*.26)+4.),Q(V::UpVector,.1)),D.Main,D.Band,S.Ink.Linen);
    if(Lit)
    {
        const V Hook(-R*.05,R*.12,H*.6);
        Cord(Pen,FWay{Hook,V(Hook.X,Hook.Y,H*(Dome?.985:.88))},.7,Twine,1);
        Lantern(S,Id,Pen,Hook,9.5,0xffb85a,.9f);
    }

    // A pole with its grain along it. The end at B is sawn off and the other is out of sight.
    auto Stick=[&](V A,V B,double Foot,double Head,int Sides)
    {
        const double Long=(B-A).Size();
        const Q Turn=Pen.Pose*Q::FindBetweenNormals(V::UpVector,(B-A)/Long);
        M.Lathe(Pen.At(A),0.,Long,Foot,Head,Wood,Sides,0.,Lap,Turn);
        M.Lathe(Pen.At(A),Long,Long,Head,0.,Sawn,Sides,0.,Lap,Turn);
    };
    if(Shell==EShell::Tipi)
    {
        // Two turns of rope close the cloth round the poles, and the end of it stands up above
        // them in a ruff.
        const FPen Neck=Pen.Set(V(0,0,H*.94));
        FForm({{2.,8.4,Tone(Dim(Hue(D.Edge),.6),Canvas)},{12.,12.4,12.4,Tone(Dim(Hue(D.Edge),1.06),Canvas),.1}},2.,5).Draw(Neck,10);
        FForm({{-4.4,8.4,Cleft},{-2.3,11.,Twine},{0.,9.7,Cleft},{2.3,10.8,Twine},{4.4,8.,Cleft}}).Draw(Neck,8);
        for(int K=0;K<6;++K)
        {
            const double A=1.05*K;
            Stick(V(R*.1*cos(A),R*.1*sin(A),H*.88),V(-R*.26*cos(A),-R*.26*sin(A),H*1.17+S.Toss(-9.,9.)),3.,2.4,7);
        }
    }
    else if(Dome)
    {
        // The hoops stand in the ground. One goes over the other, and they are tied where they cross.
        for(int K=0;K<2;++K)
            Limb(Pen,12,4,[&](double T)
            {
                const double Way=2.*T-1.,Up=1.-FMath::Abs(Way);
                return Point(Ribs[Way<0.?K:K+2],Up,Girth(Up))*1.012+V(0,0,Up>0.?4.6*K*pow(Up,6.):-9.);
            },[](double){return 2.4;},[&](double){return Wood;});
        Pen.Ball(V(0,0,H*1.012+2.3),V(6,6,5),Twine,6);
    }
    else
    {
        // The pole comes out through a cap with its lower edge rolled under.
        M.Lathe(Pen.At(V(0,0,-6)),0.,H+26.,3.3,3.,Wood,7,0.,Lap,Pen.Pose);
        Pen.Ball(V(0,0,H+23.),V(6,6,7.5),Coat(S.Ink.Trim,.35f,.35f),8);
        Skin(Pen,10,3,true,[&](int I,int J)
        {
            constexpr double Share[]={.878,.885,.93,1.},Clear[]={.2,2.2,1.6,3.8};
            return Point(Lap*I/10.,Share[J],(J<3?Girth(Share[J]):0.)+Clear[J])+V(0,0,J==3?2.:0.);
        },[&](int,int J,int,int)
        {
            constexpr double Day[]={.5,1.1,1.,.75};
            return Tone(Dim(Hue(D.Edge),Day[J]),Canvas);
        });
        for(const double A:Ribs)
        {
            const double X=R*1.42*cos(A),Y=R*1.42*sin(A);
            const V Peg(X,Y,S.Rise(At,X,Y));
            Cord(Pen,FWay{Point(A,.3,Girth(.3)+.5),Peg+V(0,0,5)},1.,Twine,1);
            Stick(Peg-V(0,0,8),Peg+V(4.*cos(A),4.*sin(A),9),1.9,1.6,4);
        }
    }
    return Id;
}

// Painted paper on eight ribs, hung from the pen by its middle.
static void Canopy(const FScene& S,const FPen& Pen,double R,const FDyes& D)
{
    const Coat Cane=Mix(S.Ink.Wood,0xf2d79a,.5,.6f);
    auto Paper=[R](double A,double U){return V(R*U*cos(A),R*U*sin(A),-R*(.1*U+.26*U*U));};
    Skin(Pen,16,4,true,[&](int I,int J)
    {
        constexpr double Out[]={1.,.84,.48,.2,0.};
        return Paper(Lap*I/16.,Out[J])-V(0,0,J<2 && I%2?4.:0.);
    },[&](int,int,int Col,int Row)
    {
        const Tint Ink=Row==0?Hue(D.Edge):Row==1?Hue(Col%2?D.Main:D.Band):Row==2?Blend(Hue(D.Main),Hue(D.Band),Col%2?.12:0.):Hue(D.Edge);
        return Tone(Ink,.75f,0.f,.05f);
    },ELook::Inlaid);
    for(int K=0;K<8;++K)Cord(Pen,FWay{V(0,0,-R*.42),Paper(Lap*K/8.,.62)-V(0,0,2)},1.3,Cane,1);
    Pen.Ball(V(0,0,12),V(5,5,7),Coat(S.Ink.Trim,.35f,.35f),6);
}
// A parasol on a bamboo pole, stuck in the ground. Lean tips it towards +X.
static int Parasol(FScene& S,const FSpot& At,double R,double H,double Lean,const FDyes& D)
{
    const int Id=S.Part(EPart::Timber,120);
    const Q Tip(V::RightVector,Lean);
    const V Top=Tip.RotateVector(V(0,0,H));
    S.Dig(Id,At,Top.X*.4,0,6.+FMath::Abs(Top.X)*.4,6,H*.86);
    S.Hold(Id,At,Top-Tip.RotateVector(V(0,0,R*.17)),V(R*.7,R*.7,R*.14),Tip);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    Pen.Rod(Tip.RotateVector(V(0,0,-22)),Top+Tip.RotateVector(V(0,0,10)),3.7,Mix(S.Ink.Wood,0xf2d79a,.5,.6f),6);
    Canopy(S,Pen.Set(Top,Tip),R,D);
    return Id;
}

// ---- The watch. A scarecrow is two boxes: the figure, and the bar of its arms.

enum class EHead : uint8 {Sack,Pumpkin,Pail,Snow,Wicker,Cap,Buoy,Moon};
enum class EHat : uint8 {Bare,Picker,Felt,Crown,Kerchief,Sou,Top};
struct FGuise
{
    EHead Head;
    EHat Hat;
    uint32 Gown,Lining,Scarf,Brim;
    double Shoulder,Arm,Droop,Nod;      // how high, how wide, and how far it has slipped
};
// A ball of plaited straw, asleep on its feet.
static void Strawman(const FPen& Face,Coat Dry,Coat Pale,Coat Dark)
{
    const V Half(22,23,21),Heart(0,0,-2);
    Plait(Face,16,7,Heart,[&](int I,int J)
    {
        const double A=Lap*I/16.,B=UE_DOUBLE_PI*(J/7.-.5);
        return Heart+V(cos(A)*cos(B),sin(A)*cos(B),sin(B))*Half;
    },[&](int I,int J)
    {
        const Coat& Reed=(I+J)%2?Pale:Dry;
        return Coat(Dim(Reed.Color,.92+.04*((I*5+J*3)%4)),Reed.Rough);
    });
    auto On=[&](double Y,double Z){return V(Half.X*FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(Y/Half.Y)-FMath::Square((Z-Heart.Z)/Half.Z))),Y,Z);};
    for(double Side:{-1.,1.})
    {
        Yarn(Face,[&](double T){const double A=UE_DOUBLE_PI*(T-.5);return On(Side*8.5+4.2*sin(A),3.-4.2*cos(A));},1.2,Dark);
        const V Cheek=On(Side*11.5,-6.),Out=(Cheek-Heart)/(Half*Half);
        Pip(Face,Cheek-Out.GetSafeNormal()*.7,Out,3.8,3.,1.7,Coat(0xf08a72,.95f),6);
    }
}
// A toadstool. Its cap is wide enough to stand under, so it has gills to look up at.
static void Fungus(const FPen& Face,uint32 Red,Coat Dark)
{
    const Tint Flesh=Hue(0xfff0dc),Gleam=Hue(0x9dffe0);
    static constexpr double Up[]={1.6,5.2,14.,24.5,33.,38.6},Far[]={45.,47.2,45.,36.4,22.5,0.};
    static constexpr double Rise[]={-28.,-15.,-2.,9.},Girth[]={13.,17.2,16.6,14.};
    // It grew a little out of true, and more so towards the rim.
    auto Warp=[](double A,double R,double Z)
    {
        const double Edge=FMath::Square(R/48.),Wide=R*(1.+.022*Edge*sin(3.*A+.7));
        return V(Wide*cos(A),Wide*sin(A),Z+1.4*Edge*sin(2.*A+.4));
    };
    auto Cheek=[](int I,int J){return J==1 && (I==1 || I==11);};
    Skin(Face,12,3,true,[&](int I,int J)
    {
        const double A=Lap*I/12.,R=Girth[J]+(Cheek(I,J)?1.3:0.);
        return V(R*cos(A),R*sin(A),Rise[J]);
    },[&](int I,int J,int,int){return Tone(Dim(Blend(Flesh,Hue(0xf08a72),Cheek(I,J)?.26:0.),J==3?.72:J==0?.86:1.),.8f);});
    Skin(Face,20,1,true,[&](int I,int J){return J?Warp(Lap*I/20.,Far[0],Up[0]):Warp(Lap*I/20.,13.,8.6);},[&](int,int J,int Col,int)
    {
        const double Day=J?1.:.8;
        return Col%2?Tone(Dim(Gleam,Day),.6f,0.f,.46f):Tone(Dim(Blend(Gleam,Hue(0x2f8f86),.55),Day),.6f,0.f,.24f);
    },ELook::Inlaid);
    Skin(Face,20,5,true,[&](int I,int J){return Warp(Lap*I/20.,Far[J],Up[J]);},[&](int,int J,int,int){return Tone(Dim(Hue(Red),.72+.09*J),.35f);});
    // Warts, each lying on the slope where it grew.
    for(int K=0;K<7;++K)
    {
        const bool High=K%2>0;
        const double A=Lap*K/7.+.2,Size=High?5.:5.7;
        const V Out=High?V(.52*cos(A),.52*sin(A),.854):V(.774*cos(A),.774*sin(A),.633);
        Pip(Face,Warp(A,High?26.:38.,High?30.9:22.6)-Out*1.2,Out,Size,.92*Size,3.7,Coat(0xfff0dc,.8f));
    }
    for(double Side:{-1.,1.})Bead(Face,V(15.4,Side*6.2,-7),V(1,Side*.4,0),2.7,3.5,2.,Dark);
}
// A harbour float in four bands of paint, which has been in the water for years.
static void Floater(const FPen& Face,Coat Dark)
{
    static constexpr double Up[]={-29.,-21.5,-13.5,0.,13.5,24.,31.},Far[]={6.,14.8,21.2,24.5,21.2,12.,0.};
    Pelt(Face,15,6,true,[](int I,int J){const double A=Lap*I/15.;return V(Far[J]*cos(A),Far[J]*sin(A),Up[J]);},[](int,int J){return J==2 || J>3?1:0;},[](int,int J,int Which)
    {
        return Tone(Dim(Blend(Hue(Which?0xfff6e6:0xe8483a),Hue(0x7c9a80),J<3?.3-.1*J:0.),.9+.03*J),.35f);
    });
    for(double Side:{-1.,1.})Bead(Face,V(22.1,Side*8.4,3),V(1,Side*.38,.08),3.4,4.,2.2,Dark);
}
// The moon, with his mind on something else. The skin closes on the tip of his nose.
static void Fullmoon(const FPen& Face,Coat Dark)
{
    // How far the face stands out of the disc: nose, brows, sockets, cheeks, chin and
    // the hollow under the lip.
    auto Swell=[](double Y,double Z,double AtY,double AtZ,double Wide,double Tall)
    {
        return FMath::Exp(-FMath::Square((FMath::Abs(Y)-AtY)/Wide)-FMath::Square((Z-AtZ)/Tall));
    };
    auto Relief=[&](double Y,double Z)
    {
        const double Ridge=Z>-2.5?FMath::Clamp((8.-Z)/10.5,0.,1.):FMath::Exp(-FMath::Square((Z+2.5)/1.8));
        return 5.2*Ridge*FMath::Exp(-FMath::Square(Y/2.7))+1.5*Swell(Y,Z,7.,10.5,5.,3.)-1.9*Swell(Y,Z,8.8,4.2,4.2,3.4)
            +2.*Swell(Y,Z,10.5,-5.5,5.,4.6)+2.2*Swell(Y,Z,0.,-17.,6.5,3.6)-1.2*Swell(Y,Z,0.,-10.5,7.,2.2);
    };
    auto Front=[&](double Y,double Z){return V(9.*FMath::Sqrt(FMath::Max(0.,1.-(Y*Y+Z*Z)/640.))+Relief(Y,Z),Y,Z);};
    static constexpr double Far[]={0.,24.2,24.7,20.5,14.5,8.5,3.6,0.},Low[]={0.,0.,0.,-.4,-1.1,-1.9,-2.4,-2.5};
    auto Spot=[&](int I,int J)
    {
        const double A=Lap*(I+.5)/18.,Y=Far[J]*cos(A),Z=Low[J]+Far[J]*sin(A);
        return J>2?Front(Y,Z):V(J==0?-9.:J==1?-2.6:2.4,Y,Z);
    };
    Skin(Face,18,7,true,Spot,[&](int I,int J,int,int)
    {
        const V At=Spot(I,J);
        const double Rise=J>2?FMath::Clamp(Relief(At.Y,At.Z),-2.,2.5):-.6;
        const Tint Base=Rise<0.?Blend(Hue(0xffe2a0),Hue(0xeeaa58),-.42*Rise):Blend(Hue(0xffe2a0),Hue(0xfff4d0),.3*Rise);
        return Tone(Blend(Base,Hue(0xff9f7a),J>2?.24*Swell(At.Y,At.Z,10.5,-5.5,5.,4.6):0.),.5f,0.f,float(.42+.045*Rise));
    });
    for(double Side:{-1.,1.})
        Yarn(Face,[&](double T){const double A=UE_DOUBLE_PI*(T-.5);return Front(Side*9.+4.6*sin(A),4.-4.6*cos(A));},1.2,Dark);
    Yarn(Face,[&](double T){const double A=2.5*(T-.5);return Front(5.*sin(A),-6.-5.*cos(A));},1.1,Dark);
}
// Whatever the neighbours could spare. It looks along +X.
static int Scarecrow(FScene& S,const FSpot& At,const FGuise& G)
{
    const double Z=G.Shoulder;
    const int Id=S.Part(EPart::Timber,140);
    S.Dig(Id,At,0,0,11,17,Z+40.);
    S.Hold(Id,At,V(0,0,Z-4.),V(7,G.Arm,7.+FMath::Abs(G.Droop)*.4));
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Cloth(G.Gown,.88f),Edge(G.Lining,.88f),Belt=Tone(Dim(Hue(G.Lining),.55),.6f),Stick=Mix(S.Ink.Wood,Cream,.12,.85f);
    const Coat Dry(0xc99638,.95f),Pale(0xffe08c,.95f),Dark(Soot,.3f),Lit=Tone(Hue(0xffc35a),.5f,0.f,.8f);
    Pen.Rod(V(0,0,-16),V(0,0,Z+8.),4.6,Mix(S.Ink.Wood,Soot,.15),6);
    Pen.Rod(V(0,-G.Arm*1.04,Z-4.-G.Droop),V(0,G.Arm*1.04,Z-4.+G.Droop),3.5,Stick,6);
    for(int K=0;K<5;++K)
    {
        const double A=Lap*K/5.+.3,X=17.*cos(A),Y=17.*sin(A);
        Pebble(S,Pen,V(X,Y,S.Rise(At,X,Y)+3.),S.Toss(8.,13.),S.Ink.Stone);
    }
    const FForm Gown({{Z*.36,33,39,Edge,.1},{Z*.42,32,38,Edge,.1},{Z*.42,32,38,Cloth,.1},{Z*.6,21,27,Cloth,.06},{Z*.6,21,27,Belt,.06},{Z*.64,20,26,Belt,.05},
        {Z*.64,20,26,Cloth,.05},{Z*.88,19,31,Cloth,.02},{Z-1.,13,25,Cloth},{Z+5.,0,0,Cloth}},2.2,8);
    // Hem, skirt, belt and bodice. Every second column of the cloth lies in a pleat,
    // and takes its shade.
    for(int Start:{0,2,4,6})Skin(Pen,16,Start<6?1:3,true,[&](int I,int J){return Gown.Point(Start+J,Lap*I/16.);},[&](int I,int J,int,int)
    {
        const FHoop& Hoop=Gown.Hoops[Start+J];
        return Coat(Dim(Hoop.Paint.Color,I%2?1.-2.2*Hoop.Wave:1.+.4*Hoop.Wave),Hoop.Paint.Rough);
    });
    Wisps(S,Pen,V(0,0,Z*.42),V(0,0,-1),9,36.,.75,2.,Dry,Pale);
    for(int K=0;K<3;++K)Pip(Pen,Gown(0.,Z*(.69+.08*K))+V(.3,0,0),V(1,0,0),2.4,2.4,1.7,Coat(Brass,.3f,.5f),6);
    for(double Side:{-1.,1.})
    {
        // The sleeve fills towards the wrist, where it is gathered into a cuff, and the
        // cuff is dark inside.
        const FWay Arm{V(0,Side*13.,Z-3.),V(0,Side*G.Arm*.5,Z-8.+Side*G.Droop*.5),V(3,Side*G.Arm*.88,Z-11.+Side*G.Droop)};
        static constexpr double Along[]={0.,.36,.7,.9,1.,.92},Girth[]={10.,11.6,13.6,12.8,15.4,0.};
        Pelt(Pen,10,5,true,[&](int I,int J)
        {
            const double A=Lap*I/10.,R=Girth[J]*(1.+(J>1?.05:.02)*(I%2?-1.:1.)),Rise=R*sin(A);
            return Arm(Along[J])+V(-Side*R*cos(A),0.,Rise<0.?1.12*Rise:Rise);
        },[](int,int J){return J<3?0:J-2;},[&](int I,int,int Which)
        {
            return Which==2?Tone(Dim(Hue(G.Lining),.3),.95f):Tone(Dim(Hue(Which?G.Lining:G.Gown),I%2?.86:1.02),.88f);
        });
        Wisps(S,Pen,V(2,Side*G.Arm*.86,Z-9.+Side*G.Droop),V(.1,Side,-.35),7,29.,.5,1.9,Dry,Pale);
        // A patch, sewn on a little askew and lying the way the cloth hangs.
        const double Low=Z*(Side>0.?.5:.76);
        Skin(Pen,2,2,false,[&](int I,int J)
        {
            const double A=Side*.6+.23*(I-1)+.04*(J-1);
            return Gown(A,Low+6.*(J-1)+1.4*(I-1))+V(cos(A),sin(A),0.)*.9;
        },[&](int I,int J,int,int){return Tone(Dim(Hue(Side>0.?G.Scarf:G.Lining),I==1 && J==1?1.12:.84),.95f);});
    }
    // The scarf is wound on, so its folds climb round the neck.
    Skin(Pen,12,3,true,[&](int I,int J)
    {
        constexpr double Far[]={12.5,20.,19.4,9.5},Up[]={-1.5,3.4,9.,11.8};
        const double A=Lap*I/12.,R=Far[J]*(1.+.06*sin(3.*A+2.2*J));
        return V(1.+R*cos(A),R*sin(A),Z+Up[J]+(J%3?1.2*sin(2.*A+J):0.));
    },[&](int I,int J,int,int){return Tone(Dim(Hue(G.Scarf),1.08-.15*((I+J)%3)),.88f);});
    S.Streamer(Id,FScene::Out(At,V(4,11,Z+5.)),70.,14.,G.Scarf,G.Lining);

    const FPen Face=Pen.Set(V(3,0,Z+32.),Q(V::ForwardVector,G.Nod));
    const Q Forward(V::RightVector,Quarter);    // turns a ring to look along +X
    double Top=15.;
    switch(G.Head)
    {
    case EHead::Sack:
        {
            const Coat Burlap(0xe0bd84,.95f),Fold(0xb98f58,.95f);
            const FForm Bag({{-28,6,Fold},{-20,16,Burlap},{-4,22,Burlap},{10,20,Burlap},{19,10,Burlap},{21,0,Burlap}});
            Bag.Draw(Face,14);
            // His face is sewn on, and follows the sack round.
            V Smile[7];
            for(int K=0;K<7;++K)Smile[K]=Bag(.135*(K-3),-13.2+.56*(K-3)*(K-3));
            Stroke(Face,Smile,V(0,0,-6),.85,Dark);
            for(double Side:{-1.,1.})
            {
                Pip(Face,Bag(Side*.4,5.),V(1,Side*.42,0),3.4,3.4,2.2,Dark);
                Pip(Face,Bag(Side*.6,-4.),V(1,Side*.68,0),4.2,3.2,.8,Coat(0xf08a72,.95f));
            }
            break;
        }
    case EHead::Pumpkin:
        Jack(Face.Set(V(0,0,-22)),0xf07a22,0xd95a1c,0x5c7a35);
        Top=17.;
        break;
    case EHead::Pail:
        {
            const Coat Zinc(Tin,.3f,.6f),Rim0(0x7d8c9a,.35f,.6f);
            FForm({{-22,21,Rim0},{-19,21.6,Rim0},{-19,20.6,Zinc},{15,16,Zinc},{15,16,Rim0},{16,0,Rim0}}).Draw(Face,14);
            for(double Side:{-1.,1.})Pip(Face,V(15.7,Side*7.7,2),V(1,Side*.45,.1),3.7,4.5,2.2,Lit);
            Face.Ring(V(2,0,-18),21.,1.1,Rim0,Forward,9,3,-1.5,1.5);
            break;
        }
    case EHead::Snow:
        Snowball(Face,V(0,0,-1),V(23,24,21),2.,true);
        Snowface(Face,V(0,0,-1),V(23,24,21),2.,1.,41.);
        break;
    case EHead::Wicker:
        Strawman(Face,Dry,Pale,Dark);
        break;
    case EHead::Cap:
        Fungus(Face,G.Brim,Dark);
        break;
    case EHead::Buoy:
        Floater(Face,Dark);
        Top=20.;
        break;
    case EHead::Moon:
        Fullmoon(Face,Dark);
        Top=22.;
        break;
    }
    const FPen Hat=Face.Set(V(-2,0,Top),Q(V::RightVector,-.13));
    // A brim hangs over your head, so it is lined. The lining is in its own shade.
    const Coat Brim(G.Brim,.85f),Ribbon(G.Scarf,.8f),Lining=Tone(Dim(Hue(G.Brim),.5),.95f),Under=Tone(Dim(Dry.Color,.5),.95f);
    switch(G.Hat)
    {
    case EHat::Picker:
        {
            // Straw, frayed along its rim. The strands run from the crown to the edge.
            const FForm Plaited({{-2,8,Under},{-4,43,43,Under,.02},{-4,43,43,Dry,.02},{-1,45,45,Pale,.03},{9,29,Dry},{19,11,Pale},{25,0,Dry}},2.,8);
            for(int Start:{0,2})Skin(Hat,16,Start?4:1,true,[&](int I,int J){return Plaited.Point(Start+J,Lap*I/16.);},[&](int I,int J,int,int)
            {
                const Coat& Reed=Plaited.Hoops[Start+J].Paint;
                return Coat(Dim(Reed.Color,I%2?.86:1.04),Reed.Rough);
            });
            Hat.Ring(V(0,0,8.4),30.5,1.8,Brim,Q::Identity,16,4);
            break;
        }
    case EHat::Felt:
        FForm({{-2,5.5,5.5,Lining},{-4,37,34,Lining},{-4,37,34,Brim},{-1,38,35,Brim},{2,18,18,Brim},{2,18,18,Ribbon},{9,17,17,Ribbon},{9,17,17,Brim},{24,11,11,Brim,0.,-3.,-1.},
            {36,6,6,Brim,0.,-10.,-3.},{42,0,0,Brim,0.,-19.,-4.}}).Draw(Hat,14);
        break;
    case EHat::Crown:
        for(int K=0;K<9;++K)
        {
            const double A=Lap*K/9.;
            const V Away(cos(A),sin(A),.5);
            const Tint Petal=Blend(Hue(G.Brim),Hue(Cream),K%3*.4);
            Bloom(Hat,V(20.*cos(A),21.*sin(A),-3.+2.*(K%2)),Away,7.6,5,Tone(Dim(Petal,.6),.7f),Tone(Petal,.7f),A);
            Pip(Hat,V(20.3*cos(A),21.3*sin(A),-2.8+2.*(K%2)),Away,2.1,2.1,1.5,Coat(Brass,.5f),6);
            Spray(S,Hat,V(18.*cos(A+.35),19.*sin(A+.35),-3),Away,2,12.,.5,2.6,Coat(0x3f8a3e,.8f),Coat(0xa9d85e,.8f));
        }
        break;
    case EHat::Kerchief:
        FForm({{-13,24,25,Brim},{0,24.5,25.5,Brim},{0,24.5,25.5,Ribbon},{3,24,25,Ribbon},{3,24,25,Brim},{11,15,16,Brim},{14,0,0,Brim}}).Draw(Hat,12);
        Hat.Ball(V(-25,0,-8),V(5,6,5),Brim,6);
        for(double Side:{-1.,1.})Pennon(Hat,V(-26,Side*3.,-6),V(-26,Side*3.,-13),V(-38,Side*15.,-24),Brim,Ribbon);
        break;
    case EHat::Sou:
        FForm({{-10,33,29,Brim,0.,0.,-9.},{-3,27,26,Brim,0.,0.,-2.},{0,23,23,Brim},{11,19,19,Brim},{17,9,9,Brim},{19,0,0,Brim}}).Draw(Hat,14);
        break;
    case EHat::Top:
        {
            // The brim rolls up at both sides. The crown has been sat on, once.
            const FPen Silk=Hat.Set(V::ZeroVector,Q(V::ForwardVector,.14));
            auto Rolled=[](int I,double Far,double Up,double Roll){const double A=Lap*I/16.;return V(Far*cos(A),Far*sin(A),Up-Roll*cos(2.*A));};
            Skin(Silk,16,1,true,[&](int I,int J){return J?Rolled(I,31.,-2.,2.2):Rolled(I,12.,-2.6,0.);},[&](int,int,int,int){return Lining;});
            Skin(Silk,16,2,true,[&](int I,int J){return J==0?Rolled(I,31.,-2.,2.2):J==1?Rolled(I,32.2,.2,2.4):Rolled(I,18.6,1.4,.3);},[&](int,int,int,int){return Brim;});
            FForm({{.6,19,Ribbon},{8,19,Ribbon},{8,19,Brim},{31.4,22,Brim},{33,20.4,Brim},{31.6,0,Brim}}).Draw(Silk,16);
            break;
        }
    default:break;
    }
    return Id;
}

// ---- Growing things. They are drawn on the carpet, and nobody trips on a leaf.

enum class ECrop : uint8 {Kale,Pumpkin,Melon,Wheat,Turnip,Berry,Caps,Samphire,Iris};
static void Plant(const FScene& S,const FPen& Pen,ECrop Crop,double Size)
{
    const Coat Low=Tone(Dim(Hue(S.Ink.Leaf),.7),.85f),High=Tone(Blend(Hue(S.Ink.Leaf),Hue(0xdcee92),.45),.85f);
    switch(Crop)
    {
    case ECrop::Kale:
        Spray(S,Pen,V(0,0,2),V::UpVector,8,31.*Size,1.3,9.*Size,Low,High);
        Fruit(Pen,V(0,0,9.5)*Size,10.*Size,High,0xeaf5b0,.86);
        break;
    case ECrop::Pumpkin:
        Gourd(Pen,22.*Size,31.*Size,6,0xf28428,0xd4601e,0x66803a);
        Spray(S,Pen,V(-10,8,2)*Size,V(-.5,.4,1),4,30.*Size,1.1,9.*Size,Low,High);
        break;
    case ECrop::Melon:
        Gourd(Pen,19.*Size,33.*Size,6,0x2f8a4c,0x9fd06a,0x8a9a4a,.02);      // striped, but smooth
        Spray(S,Pen,V(9,9,2)*Size,V(.4,.5,.8),4,27.*Size,1.1,7.*Size,Low,High);
        break;
    case ECrop::Wheat:
        Spray(S,Pen,V(0,0,-3),V::UpVector,6,84.*Size,.2,1.5*Size,Coat(0xb98a34,.9f),Coat(0xf0c65a,.9f));
        for(int K=0;K<4;++K)
        {
            const double A=1.7*K+.4;
            Spray(S,Pen,V(11.*cos(A),11.*sin(A),62.)*Size,V(.3*cos(A),.3*sin(A),1.),2,26.*Size,.2,4.*Size,Coat(0xe0a93c,.9f),Coat(0xffe293,.9f));
        }
        break;
    case ECrop::Turnip:
        Gourd(Pen.Set(V(0,0,-8)*Size),13.*Size,22.*Size,5,0xf0559a,0xffe3ee,0x5f9a48,.03,3.4);      // pale where it was in the ground
        Spray(S,Pen,V(0,0,12)*Size,V::UpVector,6,32.*Size,.65,6.*Size,Low,High);
        break;
    case ECrop::Berry:
        Spray(S,Pen,V(0,0,1),V::UpVector,8,22.*Size,1.25,8.*Size,Low,High);
        for(int K=0;K<4;++K)Pen.Ball(V(17.*cos(1.6*K),17.*sin(1.6*K),6.)*Size,V(4.4,4.4,5.4)*Size,Coat(K%3?0xe8323f:0xffc2a8,.35f),6);
        break;
    case ECrop::Caps:
        for(int K=0;K<3;++K)
            Toadstool(Pen.Set(V(K*11.*cos(2.4*K),K*11.*sin(2.4*K),0.)*Size),(15.-3.*K)*Size,(30.-7.*K)*Size,K==1?0x3fd3c0:0x9a5fe0,0xe9d6ff,0xf6ecff,.4f);
        break;
    case ECrop::Samphire:
        Spray(S,Pen,V(0,0,-2),V::UpVector,9,27.*Size,.55,2.6*Size,Coat(0x2f9f7d,.6f),Coat(0xff8a78,.6f));
        break;
    case ECrop::Iris:
        Spray(S,Pen,V(0,0,-2),V::UpVector,6,52.*Size,.32,3.2*Size,Low,High);
        Chip(Pen,V(0,0,56)*Size,V(.7,0,1),12.*Size,12.*Size,6,Coat(0x7a5fe0,.7f),.4);
        Pen.Ball(V(0,0,57)*Size,V(3.)*Size,Coat(Brass,.6f),4);
        break;
    }
}
// Low ridges across the view, with a plant at every step. A row wanders a little,
// and there are gaps where somebody has already been.
static void Harvest(const FScene& S,const FSpot& At,int Rows,double Pitch,double Half,ECrop Crop,double Step,double Size,double Picked=.16)
{
    const Q Turned(V::UpVector,At.Yaw);
    for(int K=0;K<Rows;++K)
    {
        const double Row=(K-(Rows-1)*.5)*Pitch,Phase=S.Toss(0.,Lap),Long=Half*S.Toss(.82,1.);
        auto Line=[&](double Aside,double Y){return At.P+Turned.RotateVector(V(Row+Aside+11.*sin(Y*.012+Phase),Y,0.));};
        const int Cells=FMath::Max(3,int(Long/38.));
        S.Lay(4,Cells,false,[&](int I,int J)
        {
            const V P=Line((I-2)*(J==0 || J==Cells?7.:15.),Long*(2.*J/Cells-1.));
            return V2(P.X,P.Y);
        },[&](int I,int J){return J==0 || J==Cells || I==0 || I==4?-3.:I==2?11.:6.;},
        [&](int I,int,int,int){return Tone(I==2?Dim(S.Silt,1.12):I%2?S.Silt:S.Soil,.95f);});
        for(double Y=Step*.5-Long;Y<Long;Y+=Step*S.Toss(.86,1.14))
        {
            if(S.Toss(0.,1.)<Picked)continue;
            V P=Line(0.,Y);
            P.Z=S.Ground(P.X,P.Y)+8.;
            Plant(S,S.Plan(S.Carpet).Set(P,Q(V::UpVector,S.Toss(0.,Lap))),Crop,Size*S.Toss(.8,1.16));
        }
    }
}

// ---- Tools and comforts. A tool is drawn along its handle, from the grip at
// the pen to the working end. The pen decides whether it leans or is planted.

static Q Cant(double Fore,double Aside=0.){return Q(V::RightVector,Fore)*Q(V::ForwardVector,-Aside);}
// For something driven into the ground: its grip is at Up, and it points down.
static FPen Planted(const FPen& Pen,double Up,double Fore=.1,double Aside=.06)
{
    return Pen.Set(V(0,0,Up),Q(V::ForwardVector,UE_DOUBLE_PI)*Cant(Fore,Aside));
}

enum class ETool : uint8 {Axe,Spade,Rake,Oar,Broom,Crook,Net};
static void Tool(const FScene& S,const FPen& Pen,ETool What,double Long)
{
    const Coat Haft=Mix(S.Ink.Wood,0xf0cf9a,.45,.7f),Steel(Tin,.3f,.6f),Gay(S.Ink.Hero[(S.Round+1)%3],.6f),Pale(Cream,.6f);
    const FPen End=Pen.Set(V(0,0,Long));
    if(What!=ETool::Crook)Pen.Rod(V::ZeroVector,V(0,0,Long),1.9,Haft,5);
    switch(What)
    {
    case ETool::Axe:
        FForm({{-5,3.6,2.4,Gay},{4,3.4,2.,Gay},{4,3.4,2.,Steel},{14,9,.3,Steel},{14,0,0,Steel}},3.).Draw(Pen.Set(V(0,0,Long-6.),Q(V::RightVector,Quarter)),8);
        break;
    case ETool::Spade:
        Pen.Rod(V(0,-6,1),V(0,6,1),1.7,Gay,5);
        FForm({{-6,2.4,2.4,Steel},{2,1.4,9,Steel},{19,1.1,9.6,Steel},{28,.3,2,Steel}},3.4).Draw(End,8);
        break;
    case ETool::Rake:
        Pen.Box(V(0,0,Long),V(1.5,20,1.7),Gay);
        for(int K=-3;K<=3;++K)Cord(Pen,FWay{V(1,K*6.,Long),V(9,K*6.2,Long-2.)},.8,Haft,1);
        break;
    case ETool::Oar:
        FForm({{-8,2.2,2.2,Haft},{4,1.7,7,Haft},{4,1.7,7,Gay},{16,1.5,8.6,Gay},{16,1.5,8.6,Pale},{24,1.4,9,Pale},{24,1.4,9,Gay},{40,1,7,Gay},{45,0,0,Gay}},3.).Draw(End,8);
        break;
    case ETool::Broom:
        Spray(S,Pen,V(0,0,Long-3.),V::UpVector,13,38.,.34,2.6,Coat(0xb98a34,.95f),Coat(0xf0c65a,.95f));
        Pen.Ball(V(0,0,Long),V(4,4,5),Gay,6);
        break;
    case ETool::Crook:
        Limb(Pen,13,5,FWay{V(0,0,0),V(0,0,Long*.5),V(0,0,Long),V(7,0,Long+14.),V(19,0,Long+9.),V(19,0,Long-4.),V(13,0,Long-7.)},
            [](double){return 2.1;},[&](double T){return T>.24 && T<.36?Gay:Haft;});
        break;
    case ETool::Net:
        {
            const Coat Veil(S.Ink.Linen,.9f);
            const FPen Hoop=Pen.Set(V(0,0,Long+14.),Q(V::RightVector,Quarter));
            Hoop.Ring(V::ZeroVector,14.,1.1,Haft,Q::Identity,12,3);
            FForm({{0,14,Veil},{13,11,Veil},{29,5,Veil},{34,0,Veil}}).Draw(Hoop,10);
            break;
        }
    }
}
// An axe left standing in the top of a block, with its handle out behind it.
static void Hewn(const FScene& S,const FPen& Pen,double Top,double Yaw)
{
    constexpr double Long=56.;
    const FPen Grip=Pen.Set(V::ZeroVector,Q(V::UpVector,Yaw)).Set(V(8.-Long*sin(1.),0,Top+7.+Long*cos(1.)),Q(V::ForwardVector,UE_DOUBLE_PI)*Cant(1.)*Q(V::UpVector,UE_DOUBLE_PI));
    Tool(S,Grip,ETool::Axe,Long);
}
// Boots, toes along +X, where somebody stepped out of them.
static void Boots(const FPen& Pen,uint32 Dye,uint32 Cuff)
{
    const Coat Hide(Dye,.55f),Sole=Tone(Dim(Hue(Dye),.45),.8f),Top(Cuff,.85f);
    for(double Side:{-1.,1.})
        FForm({{0,12.5,5.6,Sole,0.,0.,4.},{3,12.5,5.6,Sole,0.,0.,4.},{3,12,5.3,Hide,0.,0.,4.},{9,9.5,5,Hide,0.,0.,2.},{15,6,5,Hide},{26,6.4,5.4,Hide},{26,7,6,Top},{31,7.2,6.2,Top},{31,5.4,4.6,Top},{24,0,0,Sole}},2.6)
            .Draw(Pen.Set(V(Side*2.,Side*8.5,0),Q(V::UpVector,Side*.12)),10);
}
static void Sunhat(const FPen& Pen,uint32 Band)
{
    const Coat Dry(0xc99638,.95f),Pale(0xffe08c,.95f);
    FForm({{0,41,Dry},{3,43,Pale},{12,28,Dry},{21,11,Pale},{27,0,Dry}}).Draw(Pen,15);
    Pen.Ring(V(0,0,12.4),28.6,1.7,Coat(Band,.85f),Q::Identity,15,4);
}
// A lute on its end, face towards +X.
static void Lute(const FPen& Pen,uint32 Dye)
{
    const Coat Belly(Dye,.3f),Back=Tone(Dim(Hue(Dye),.5),.35f),Neck(0x5a3a30,.5f),Gut(Cream,.4f);
    FForm({{0,3,6,Back},{4,6,14,Back},{14,7,17,Back},{27,6.4,13,Back},{37,6.4,12.6,Back},{45,5,8,Back},{47,0,0,Back}},4.).Draw(Pen,12);
    Chip(Pen,V(6.9,0,14),V(1,0,0),14.6,12.6,12,Belly);
    Chip(Pen,V(6.9,0,34),V(1,0,0),10.6,11,12,Belly);
    Chip(Pen,V(7.5,0,24),V(1,0,0),4.2,4.2,8,Coat(Soot,.6f));
    Pen.Box(V(3.4,0,66),V(1.6,2.6,23),Neck);
    Pen.Box(V(2,0,93),V(1.5,4.6,6.4),Neck,Cant(-.25));
    for(int K=-1;K<=1;++K)Pen.Box(V(8.4,K*1.3,47),V(.2,.25,36),Gut);
}
static void Books(const FScene& S,const FPen& Pen,int Count)
{
    double Up=0.;
    for(int K=0;K<Count;++K)
    {
        const double Thick=S.Toss(1.8,3.2);
        const FPen Tome=Pen.Set(V(S.Toss(-1.5,1.5),0,Up+Thick),Q(V::UpVector,S.Toss(-.5,.5)));
        Tome.Box(V::ZeroVector,V(9,12.5,Thick),Coat(S.Ink.Hero[(K+S.Round)%3],.6f));
        Tome.Box(V(1,0,0),V(8.6,12.7,Thick*.68),Coat(Cream,.9f));
        Up+=Thick*2.;
    }
}
static void Pouffe(const FPen& Pen,double R,uint32 Dye,uint32 Trim)
{
    const Coat Cloth(Dye,.9f),Piping(Trim,.8f);
    FForm({{-3,R*.82,Cloth},{R*.2,R,Cloth},{R*.2,R*1.03,Piping},{R*.28,R*1.03,Piping},{R*.28,R,Cloth},{R*.46,R*.8,Cloth},{R*.5,R*.2,Cloth},{R*.44,0,Piping}},3.2).Draw(Pen,14);
}
// Lunch for three. Nobody has touched the cake.
static void Spread(const FScene& S,const FPen& Pen,uint32 Glaze)
{
    const Coat Plate(0xf6efe4,.25f),Icing(0xfff4ec,.5f),Jam(0xe0506a,.4f),Pot(Glaze,.3f),Milk(Cream,.3f);
    Kettle(Pen.Set(V(-16,-20,0),Q(V::UpVector,.7)),9.5,Pot,Coat(Brass,.35f,.5f));
    Cup(Pen,V(8,-28,0),4.6,S.Ink.Hero[0]);
    Cup(Pen,V(27,-14,0),4.6,S.Ink.Hero[1]);
    Cup(Pen,V(-34,6,0),4.6,S.Ink.Hero[2]);
    const FPen Cake=Pen.Set(V(11,14,0)),Bowl=Pen.Set(V(-17,27,0));
    FForm({{0,9,Plate},{1.8,15.5,Plate},{1.3,0,Plate}}).Draw(Cake,13);
    FForm({{1.2,10.6,Icing},{6,10.6,Icing},{6,10.9,Jam},{7.8,10.9,Jam},{7.8,10.6,Icing},{12.4,10.2,Icing},{13.6,8,Icing},{13.8,0,Icing}}).Draw(Cake,13);
    for(int K=0;K<5;++K)Cake.Ball(V(6.4*cos(Lap*K/5.),6.4*sin(Lap*K/5.),14.8),V(2.),Jam,6);
    FForm({{0,5,Pot},{6,12,Pot},{6,11,Milk},{3,0,Milk}}).Draw(Bowl,11);
    Heap(S,Bowl.Set(V(0,0,5)),9.5,EFill::Lemon);
}
// A fish hung up by its tail, nose down and with its back towards +Y. One that has been
// Laid on its side shows the flank that looks along -X, and the other is left bare.
static void Fish(const FPen& Pen,double Long,uint32 Back,uint32 Belly,bool Laid=false)
{
    // It is shaped like the other creatures, looking along +X, but in lengths of the whole
    // fish. The body bends a little, and the tail stays where it hangs.
    const FPen P=Pen.Set(V::ZeroVector,Q(V::UpVector,Quarter)*Q(V::RightVector,Quarter));
    auto On=[Long](V At){return V(At.X,At.Y+.067-.2222*FMath::Square(At.X-.55),At.Z)*Long;};
    auto Scaly=[](Tint Dye){return Tone(Dye,.3f,.25f);};
    const Tint Dark=Hue(Back),Pale=Hue(Belly);
    const Coat Root=Scaly(Dim(Dark,.8)),Web=Scaly(Blend(Dark,Hue(Cream),.24)),Line=Scaly(Dim(Dark,.4));
    // Tail to nose, with a ridge along the back and a keel below. The dark of the back
    // comes down to the middle of the flank, and narrows to a cap in front of the gills.
    static constexpr FRib Ribs[]={{.12,0.,0.,.004,.042,.042},{.29,0.,0.,.034,.078,.08},{.48,0.,0.,.062,.131,.134},{.67,0.,0.,.076,.155,.158},
        {.83,-.002,0.,.066,.126,.126},{.945,-.005,0.,.036,.063,.063},{1.,-.008,0.,0.,0.,0.}};
    Pelt(P,8,6,true,[&](int I,int J){return On(Flank(Ribs[J],Lap*I/8.));},[](int I,int J)
    {
        const bool Cap=J>3,Upper=Cap?I==1 || I==2:I<4;
        return Upper?0:1;
    },[&](int I,int J,int Which)
    {
        const double Up=sin(Lap*I/8.);
        return Scaly(Which?Blend(Pale,Hue(Cream),-.4*Up):Dim(Dark,(1.04-.2*Up)*(J%2?.93:1.05)));
    });
    // Every fin is a single web, from its root to its edge.
    auto Fin=[&](int Wide,const auto& Edge)
    {
        Skin(P,Wide,1,false,[&](int I,int J){return On(Edge[J][I]);},[&](int,int J,int,int){return J?Web:Root;});
    };
    const V Tail[2][5]={{V(.135,0,.036),V(.135,0,.018),V(.135,0,0),V(.135,0,-.018),V(.135,0,-.036)},
        {V(0,0,.135),V(.03,.008,.068),V(.05,0,0),V(.03,-.008,-.068),V(0,0,-.135)}};
    const V Crest[2][4]={{V(.7,0,.142),V(.58,0,.134),V(.46,0,.115),V(.35,0,.084)},{V(.7,0,.142),V(.55,.006,.2),V(.42,-.004,.172),V(.29,0,.108)}};
    const V Keel[2][2]={{V(.33,0,-.08),V(.45,0,-.118)},{V(.27,0,-.122),V(.4,0,-.148)}};
    Fin(4,Tail);
    Fin(3,Crest);
    Fin(1,Keel);
    // The mouth runs right round the snout. It keeps to the facets, so none of it sinks in.
    const V Smile[]={On(V(.905,-.0445,-.012)),On(V(.945,-.0322,-.021)),On(V(1.,0,-.008)),On(V(.945,.0322,-.021)),On(V(.905,.0445,-.012))};
    Stroke(P,Smile,On(V(.85,0,0)),.0075*Long,Line);
    for(double Side:{-1.,1.})
    {
        if(Laid && Side<0.)continue;
        const V Paddle[]={V(.665,Side*.09,-.012),V(.625,Side*.1,-.05),V(.68,Side*.086,-.085)};
        Skin(P,2,1,false,[&](int I,int J){return On(J?Paddle[Side>0.?I:2-I]:V(.765,Side*.06,-.03));},[&](int,int J,int,int){return J?Web:Root;});
        const V Gill[]={On(V(.83,Side*.0467,.087)),On(V(.79,Side*.0685,-.0015)),On(V(.83,Side*.0467,-.091))};
        Stroke(P,Gill,On(V(.8,0,0)),.011*Long,Line);
        Bead(P,On(V(.872,Side*.048,.03)),V(.25+.14*Side,Side*.95,.2),.031*Long,.032*Long,.018*Long,Coat(Soot,.25f));
    }
}
// A moth with its wings open. Out is where its back faces, and its head points as near to the
// sky as that allows. One that has settled only ever shows its back. One that is Aloft can be
// seen from behind, so its wings have an underside. 90 triangles, or 142 in the air.
static void Moth(const FPen& Pen,V At,V Out,double Size,uint32 Dye,bool Aloft=false)
{
    const V Face=Out.GetSafeNormal(),Up=(V::UpVector-Face*Face.Z).GetSafeNormal(1.e-6,V::ForwardVector);
    // No two of them sit quite straight.
    const double Lean=.3*sin(31.*Size);
    const V Rise=Up*cos(Lean)+(Up^Face)*sin(Lean),Aside=Rise^Face;
    // A place on it: how far out along a wing, how far towards the head and how far off the back.
    auto On=[&](double Far,double High,double Proud){return At+(Aside*Far+Rise*High+Face*Proud)*Size;};
    // A wing arches up from the shoulder and comes down again at its edge. In the air it is
    // held higher.
    auto Arch=[Aloft](double Far){return .05+(Aloft?.46*Far-.16*Far*Far:.42*Far-.4*Far*Far);};
    // From the shoulder outwards, and from the front edge of a wing to the back.
    static constexpr double Fore[4][3][2]={{{.06,.3},{.06,.15},{.06,0.}},{{.42,.665},{.47,.4},{.5,.12}},{{.8,.84},{.83,.56},{.82,.27}},{{1.03,.8},{1.02,.64},{.95,.46}}};
    static constexpr double Hind[3][5][2]={{{.05,-.1},{.05,-.1},{.05,-.1},{.05,-.1},{.05,-.1}},{{.34,.1},{.41,-.05},{.4,-.22},{.3,-.34},{.13,-.36}},
        {{.64,.22},{.77,-.08},{.74,-.37},{.55,-.59},{.25,-.63}}};
    // Dark at the shoulder, the full dye across the middle and pale at the edge, with a
    // chequered hem behind. Every change is a clean line. The sheen is silk, and none of these
    // finishes is one that the engraver would take for wood, stone or plaster.
    const Tint Hide=Hue(Dye);
    auto Wash=[&](double Far,bool Crest,int Which)
    {
        if(Which==2)return Tone(Blend(Hide,Hue(Cream),.75-.45*Far),.55f,0.f,.12f);
        return Tone(Dim(Hide,Which==0?.42+.5*Far:Which==1?(Crest?1.12:1.)*(.62+.5*Far):.4),.55f);
    };
    const Coat Dark(Soot,.5f),Vein=Tone(Blend(Hide,Hue(Cream),.75),.38f);
    for(double Look:{1.,-1.})for(double Side:{-1.,1.})
    {
        if(Look<0. && !Aloft)continue;
        const V Heart=At-Face*(8.*Look*Size);
        // Turned about, the same columns show the other face.
        const bool Turned=Side*Look<0.;
        Pelt(Pen,2,3,false,[&](int I,int J)
        {
            const double* P=Fore[J][Turned?2-I:I];
            return On(Side*P[0],P[1],Arch(P[0])+(I==1?.03:0.));
        },[](int,int J){return J;},[&](int I,int J,int Which){return Wash(J/3.,I==1,Which);});
        Pelt(Pen,4,2,false,[&](int I,int J)
        {
            const double* P=Hind[J][Turned?4-I:I];
            return On(Side*P[0],P[1],Arch(P[0])-.035);
        },[Turned](int I,int J){return !J?1:(Turned?3-I:I)%2?3:2;},[&](int I,int J,int Which){return Wash(J/2.,I==2,Which);});
        // Feathered feelers, and a fine pale vein that stiffens the front edge.
        const V Feeler[]={On(Side*.03,.4,.1),On(Side*.17,.63,.15),On(Side*.35,.73,.11)};
        Stroke(Pen,Feeler,Heart,.03*Size,Dark);
        if(Look<0.)continue;
        auto Front=[&](int J){return On(Side*Fore[J][0][0],Fore[J][0][1],Arch(Fore[J][0][0]));};
        const V Edge[]={Front(0),Front(1),Front(2),Front(3)};
        Stroke(Pen,Edge,Heart,.02*Size,Vein);
    }
    // Plump and furry, from a striped tail over a pale collar to a dark face.
    static constexpr double Back[][3]={{-.5,.04,0.},{-.24,.07,.098},{.05,.09,.13},{.28,.09,.112},{.44,.07,0.}};
    const Coat Fur[]={Tone(Dim(Hide,.55),.95f),Tone(Blend(Hide,Hue(Cream),.45),.95f),Tone(Dim(Hide,.5),.95f),Tone(Blend(Hide,Hue(Cream),.6),.95f),Coat(Soot,.95f)};
    auto Hoop=[](double T){return FMath::RoundToInt32(4.*T);};
    Limb(Pen,4,5,[&](double T){return On(0.,Back[Hoop(T)][0],Back[Hoop(T)][1]);},[&](double T){return Back[Hoop(T)][2]*Size;},[&](double T){return Fur[Hoop(T)];},Face);
}
// A bumblebee on the wing, looking along +X. It hangs a little by the tail, and no two of them
// hover at quite the same tilt. 70 triangles.
static void Bee(const FPen& Pen,V At)
{
    const FPen P=Pen.Set(At,Cant(-.22+.16*sin(.7*Pen.Foot.X+Pen.Foot.Y)));
    const Tint Gold=Hue(0xf7c23a),Dark=Hue(Soot),Glass=Hue(0xeaf6ff);
    // Sting to face, in bands with clean edges.
    static constexpr FRib Ribs[]={{-3.,-.35,.2,0.,0.,0.},{-2.1,-.2,.2,1.35,1.3,1.25},{-.9,0.,.12,2.,1.95,1.85},{.5,.15,0.,1.95,2.,1.75},
        {1.75,.05,-.15,1.3,1.3,1.25},{2.75,-.2,-.2,0.,0.,0.}};
    Pelt(P,6,5,true,[](int I,int J){return Flank(Ribs[J],Lap*(I-.5)/6.);},[](int,int J){return J%2;},[&](int I,int,int Which)
    {
        return Tone(Dim(Which?Gold:Dark,.95+.12*sin(Lap*(I-.5)/6.)),.95f);
    });
    // From the shoulder to the tip, and from the back edge of a wing to the front.
    static constexpr double Wing[4][3][3]={{{.4,.7,1.55},{.4,.7,1.55},{.4,.7,1.55}},{{-.5,1.7,2.35},{.2,1.8,2.9},{.95,1.7,2.7}},
        {{-.9,2.8,3.05},{-.05,3.1,3.6},{.75,2.9,3.45}},{{-.3,3.7,3.55},{-.3,3.7,3.55},{-.3,3.7,3.55}}};
    const Coat Clear=Tone(Glass,.38f),Smoky=Tone(Blend(Glass,Dark,.3),.38f),Leg=Tone(Dark,.5f);
    for(double Side:{-1.,1.})
    {
        const bool Right=Side>0.;
        Skin(P,2,3,false,[Side,Right](int I,int J)
        {
            const double* W=Wing[J][Right?I:2-I];
            return V(W[0],Side*W[1],W[2]);
        },[&](int I,int J,int,int){return J==0 || I==(Right?2:0)?Smoky:Clear;});
        // A small hind wing, a feeler and one leg that trails.
        auto Spike=[&](V A,V B,V Tip,Coat Root,Coat End){Pennon(P,Right?A:B,Right?B:A,Tip,Root,End);};
        Spike(V(-.1,Side*.8,1.5),V(-.9,Side*.9,1.35),V(-1.5,Side*2.5,2.45),Smoky,Clear);
        Spike(V(2.15,Side*.3,.55),V(2.3,Side*.62,.25),V(3.9,Side*1.35,1.5),Leg,Leg);
        Spike(V(-.35,Side*1.15,-1.),V(-.95,Side*1.2,-1.05),V(-1.5,Side*1.6,-2.9),Leg,Leg);
    }
}
// A lamb asleep with its legs folded under it, looking along +X.
static void Lamb(const FPen& Pen,double Size)
{
    const Coat Fleece(0xfff4e4,.95f),Curl(0xe4d2bb,.95f);
    const Tint Muzzle=Hue(0x54424f);
    const V Heart(-1,0,13.5),Half(24,16,14);
    Pen.Ball(Heart*Size,Half*(.95*Size),Curl,8);
    // The curls lie like the seeds of a sunflower, from its back down to the quilt.
    for(int K=0;K<20;++K)
    {
        const double Up=1.-.061*(K+.5),Far=FMath::Sqrt(1.-Up*Up),A=2.4*K+.6;
        const V D(Far*cos(A),Far*sin(A),Up);
        Tuft(Pen,(Heart+D*Half*.96)*Size,D/Half,(7.4+.7*sin(5.*K))*Size,3.6*Size,Fleece,Curl,K);
    }
    Tuft(Pen,V(-23.6,1,9.5)*Size,V(-1,.1,-.35),4.2*Size,4.6*Size,Fleece,Curl);
    // Nape to nose. The head has turned a little, and the chin is on the forelegs.
    const FPen Head=Pen.Set(V(18,4,14.2)*Size,Q(V::UpVector,.18)*Q(V::RightVector,.27));
    static constexpr FRib Skull[]={{0.,0.,0.,6.2,6.2,6.},{5.,.4,0.,7.,6.9,6.2},{10.,.2,0.,6.,5.6,5.6},{14.5,-.5,0.,4.3,3.9,4.6},{17.6,-1.1,0.,3.7,2.9,3.5},{19.6,-1.6,0.,0.,0.,0.}};
    Skin(Head,8,5,true,[Size](int I,int J){return Flank(Skull[J],Lap*(I-.5)/8.)*Size;},[&](int I,int J,int,int)
    {
        return Tone(Dim(Blend(Muzzle,Hue(Soot),J>3?.35:0.),1.02+.18*sin(Lap*(I-.5)/8.)),.8f);
    });
    Tuft(Head,V(3.4,0,6.4)*Size,V(.2,0,1),4.9*Size,3.2*Size,Fleece,Curl);
    Tuft(Head,V(8.2,0,5.)*Size,V(.55,0,1),3.9*Size,2.2*Size,Fleece,Curl,.4);
    Pip(Head,V(18.65,0,.15)*Size,V(.86,0,.5),1.5*Size,1.1*Size,.5*Size,Tone(Blend(Muzzle,Hue(0xd08a94),.55),.5f),6);
    // The mouth bends where the facets of the muzzle do, so none of it sinks in.
    const Coat Line=Tone(Blend(Muzzle,Hue(Cream),.5),.8f);
    const V Smile[]={V(18.1,-2.56,-2.23)*Size,V(18.5,-.78,-3.1)*Size,V(19,0,-2.42)*Size,V(18.5,.78,-3.1)*Size,V(18.1,2.56,-2.23)*Size};
    Stroke(Head,Smile,V(8,0,0)*Size,.32*Size,Line);
    for(double Side:{-1.,1.})
    {
        Tuft(Head,V(3,Side*4.7,4.6)*Size,V(0,Side*.8,1),4.6*Size,2.8*Size,Fleece,Curl,Side);
        const V Lid[]={V(12.4,Side*4.41,2.17)*Size,V(11,Side*5.21,2)*Size,V(9.4,Side*5.67,2.38)*Size,V(8,Side*5.43,3.52)*Size};
        Stroke(Head,Lid,V(8,0,0)*Size,.42*Size,Line);
        // The ears are paddles that hang at the tip.
        Limb(Head,3,5,FWay{V(5.5,Side*4.8,3)*Size,V(5.2,Side*10.4,3.2)*Size,V(6.4,Side*14.6,-1.4)*Size},[Size](double T){return (T<.2?1.7:T<.5?3.1:T<.9?2.5:0.)*Size;},
            [&](double T){return Tone(Dim(Muzzle,T<.5?.84:1.12),.8f);},V(.5,0,1),.45);
        const FWay Shin{V(5,2.5+Side*5.5,7)*Size,V(21,3.+Side*8.6,4)*Size,V(31,3.5+Side*5.,3.2)*Size};
        Limb(Pen,3,5,[&](double T){return Shin(FMath::Min(1.,1.5*T));},[Size](double T){return T<1.?(3.2-.8*T)*Size:0.;},[&](double T){return Tone(Dim(Muzzle,T<.5?1.05:.7),.8f);});
    }
}
// A paper pinwheel on a stick, facing +X.
static void Pinwheel(const FPen& Pen,double Tall,double R,uint32 First,uint32 Second,double Turn)
{
    Pen.Rod(V(0,0,-10),V(0,0,Tall),1.3,Coat(Cream,.7f),4);
    const V Hub(4,0,Tall-2.);
    for(int K=0;K<6;++K)
    {
        const double A=Lap*K/6.+Turn;
        const V Arm(0,cos(A),sin(A)),Aside(0,-sin(A),cos(A));
        const Coat Paper(K%2?First:Second,.6f);
        Pennon(Pen,Hub,Hub+Arm*R,Hub+Arm*(R*.55)+Aside*(R*.55)+V(5,0,0),Paper,Paper);
    }
    Pen.Ball(Hub+V(3,0,0),V(2.4),Coat(Brass,.4f,.4f),4);
}
// What the land itself has dropped here since yesterday.
static void Strew(const FScene& S,double X,double Y,double Radius,int Count)
{
    switch(S.Land)
    {
    case 0:S.Litter(Count,X,Y,Radius,0x3f8f42,0xb9d95c,6.5,6,.62);break;
    case 1:S.Litter(Count/2,X,Y,Radius,0xffffff,0xdfeaf6,9.,7);break;
    case 2:S.Litter(Count*3/2,X,Y,Radius,0xf79bbb,0xffe3ec,4.6,6,.55);break;
    case 3:S.Litter(Count*3/2,X,Y,Radius,0xd8432a,0xf5b03a,8.5,10,.48);break;
    case 4:S.Litter(Count/2,X,Y,Radius,0xf3d9a8,0xc98a55,5.5,5);break;
    case 5:S.Litter(Count,X,Y,Radius,0xf4d169,0xcf9c35,8.,6,.2);break;
    case 6:S.Litter(Count,X,Y,Radius,0xfff2e6,0xffb3a3,5.,8,.8);break;
    default:S.Litter(Count,X,Y,Radius,0x8f7ad0,0x4f9f95,6.,6,.6);break;
    }
}

// A groove in the ground, where a wheel or a board has come in.
static void Track(const FScene& S,const FSpot& From,const FSpot& To,double Half,double Bow)
{
    const V Way=(To.P-From.P).GetSafeNormal2D(),Aside(Way.Y,-Way.X,0.);
    S.Lay(2,12,false,[&](int I,int J)
    {
        const double T=J/12.;
        const V P=FMath::Lerp(From.P,To.P,T)+Aside*((I-1)*Half+Bow*S.Hand*sin(UE_DOUBLE_PI*T));
        return V2(P.X,P.Y);
    },[](int I,int J){return J==0 || J==12?-1.:I==1?1.6:3.2;},[&](int I,int,int,int){return Tone(Dim(S.Silt,I==1?.84:1.04),.95f);});
}

// ---- Bigger things that more than one place has a use for.

// One clipped row, rounded like a loaf, with the bright new leaf along its top.
static int Hedge(FScene& S,const FSpot& At,double Half,double R,double Tall)
{
    const int Id=S.Part(EPart::Prop,100);
    S.Dig(Id,At,0,0,R*.8,Half*.95,Tall*.9);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Tint Old=Dim(Hue(S.Ink.Leaf),.55),New=Blend(Hue(S.Ink.Leaf),Hue(0xcde86c),.62);
    const int Cells=FMath::Max(6,int(Half/13.));
    const double Phase=S.Toss(0.,Lap);
    auto Loaf=[&](int I,int J)
    {
        const double A=UE_DOUBLE_PI*(1.-I/8.),T=2.*J/Cells-1.;
        const bool Last=J==0 || J==Cells;
        const double X=(R+2.6*sin(2.3*I+1.7*J+Phase))*(Last?.6:1.)*cos(A)+5.*sin(T*3.+Phase),Y=Half*T;
        const double Up=Last?0.:(Tall+5.+2.4*sin(1.9*I+2.9*J))*pow(FMath::Max(0.,sin(A)),.55);
        return V(X,Y,S.Rise(At,X,Y)-5.+Up);
    };
    Skin(Pen,8,Cells,false,Loaf,[&](int,int,int Col,int Row)
    {
        const double High=sin(UE_DOUBLE_PI*(Col+.5)/8.);
        return Tone(Blend(Old,New,High*High*.72+.07*((Col*5+Row*3)%4)),.85f);
    },ELook::Cut);
    for(int K=1;K<Cells;++K)Spray(S,Pen,Loaf(3+K%3,K)-V(0,0,3),V::UpVector,4,12.,.8,2.6,Tone(New,.8f),Coat(0xe6f59a,.8f));
    return Id;
}
// A pole with a ball on top, bedded in stones. Lines and flags hang from these.
static int Pole(FScene& S,const FSpot& At,double Tall,uint32 Band)
{
    const int Id=S.Part(EPart::Timber,110);
    S.Dig(Id,At,0,0,5,5,Tall);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.2,.8f),Stripe(Band,.6f);
    FForm({{-16,5,Wood},{Tall*.62,4,Wood},{Tall*.62,4.2,Stripe},{Tall*.7,4.1,Stripe},{Tall*.7,3.9,Wood},{Tall,3.4,Wood}}).Draw(Pen,7);
    Pen.Ball(V(0,0,Tall+4.),V(6.),Coat(S.Ink.Trim,.35f,.35f),6);
    for(int K=0;K<4;++K)
    {
        const double A=Lap*K/4.+.5,X=12.*cos(A),Y=12.*sin(A);
        Pebble(S,Pen,V(X,Y,S.Rise(At,X,Y)+2.),S.Toss(6.,10.),S.Ink.Stone);
    }
    return Id;
}
// A line from one part to another. It is cut when either of them goes.
static int Strand(FScene& S,int First,V From,int Second,V To,double Sag,int Count,const FDyes& D,bool Lamps)
{
    const int Id=S.Tie(First,Second);
    if(S.Painting)S.Bunting(Id,From,To,Sag,Count,D,Lamps);
    return Id;
}
// A bent pole with one lantern on it, hung out towards +X.
static int Lamp(FScene& S,const FSpot& At,double Tall,uint32 Dye,bool Lit)
{
    const int Id=S.Part(EPart::Timber,110);
    S.Dig(Id,At,0,0,5.5,5.5,Tall);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Soot,.12,.85f);
    Limb(Pen,9,6,FWay{V(0,0,-14),V(-2,0,Tall*.5),V(2,0,Tall*.92),V(20,0,Tall+9.),V(37,0,Tall+1.)},[](double T){return 4.6-2.2*T;},[&](double){return Wood;});
    for(int K=0;K<4;++K)
    {
        const double A=Lap*K/4.+.2,X=13.*cos(A),Y=13.*sin(A);
        Pebble(S,Pen,V(X,Y,S.Rise(At,X,Y)+2.),S.Toss(6.,11.),S.Ink.Stone);
    }
    Pen.Rod(V(36,0,Tall+2.),V(36,0,Tall-9.),.8,Coat(Soot,.6f),3);
    Lantern(S,Id,Pen,V(36,0,Tall-8.),11.,Dye,Lit?.85f:0.f,Lit);
    return Id;
}

// A hammock slung along its own Y, with somebody's blanket half out of it.
static int Hammock(FScene& S,const FSpot& At,double Span,const FDyes& D,EWeave Weave)
{
    const int Id=S.Part(EPart::Timber,130);
    for(double Side:{-1.,1.})S.Dig(Id,At,0,Side*Span,6,6,170);
    S.Hold(Id,At,V(0,0,56),V(27,Span-44.,9));
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Bark=Mix(S.Ink.Wood,Soot,.1,.9f),Pith(0xf0cf9a,.8f),Line(Hemp,.9f),Wool(D.Edge,.93f),Stripe(D.Band,.93f);
    const double Long=Span-34.;
    auto Cloth=[&](double U,double W)       // along the line, and across it
    {
        const double Slack=FMath::Max(0.,1.-U*U);
        return V(W*(13.+25.*FMath::Sqrt(Slack)),U*Long,50.+66.*U*U+17.*W*W*(.35+.65*Slack));
    };
    Skin(Pen,6,10,false,[&](int I,int J){return Cloth(J/5.-1.,I/3.-1.);},[&](int,int,int Col,int Row)
    {
        return Tone(Woven(Weave,D,Row,Col,10,6),.9f);
    },ELook::Inlaid);
    for(double Side:{-1.,1.})
    {
        const double Foot=S.Rise(At,0,Side*Span);
        FForm({{Foot-16.,7,Bark},{Foot+6.,6.4,Bark},{160,5.2,Bark},{176,5,Bark},{176,5,Pith},{176,0,Pith}}).Draw(Pen.Set(V(0,Side*Span,0)),8);
        const V Knot(0,Side*(Span-4.),152);
        for(int K=0;K<4;++K)Cord(Pen,FWay{Cloth(Side,K/1.5-1.),Knot},.8,Line,1);
        Pen.Ring(V(0,Side*Span,152),6.4,1.8,Line,Q::Identity,8,3);
    }
    Skin(Pen,5,4,false,[&](int I,int J)
    {
        const double T=I/5.,Y=(J-2)*17.-Long*.12+6.*T*sin(J*2.);
        const V Hem=Cloth(Y/Long,1.);
        return I<3?Cloth(Y/Long,T*1.66)+V(0,0,2.6):V(Hem.X+5.,Y,Hem.Z-(I-2.6)*17.);
    },[&](int,int,int,int Row){return Row%2?Wool:Stripe;},ELook::Inlaid);
    Pen.Ball(Cloth(-.72,0.)+V(0,0,8),V(13,17,6),Coat(S.Ink.Linen,.92f),8);
    return Id;
}

// A handcart with its shafts towards +X. Heel sinks its +Y side, which is the
// one that has lost its wheel.
static int Cart(FScene& S,const FSpot& At,uint32 Dye,EFill What,double Heel=0.)
{
    const int Id=S.Part(EPart::Timber,170);
    const Q Turned(V::ForwardVector,-Heel);
    S.Dig(Id,At,0,0,22,46,40);
    S.Hold(Id,At,V(0,0,66),V(66,43,20),Turned);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At),Bed=Pen.Set(V(0,0,46),Turned);
    const Coat Body(Dye,.6f),Dark=Tone(Dim(Hue(Dye),.62),.7f),Wood=Mix(S.Ink.Wood,Cream,.15,.8f),Iron(0x5b5566,.45f,.5f);
    Plank(Bed,V(0,0,2),V(66,42,3.5),Wood);
    for(double Side:{-1.,1.})
    {
        for(int K=0;K<2;++K)Plank(Bed,V(0,Side*43.,14.+14.*K),V(67,2.4,5.8),K?Body:Dark);
        for(int K=-1;K<=1;++K)Bed.Box(V(K*50.,Side*46.,17),V(2.6,1.8,21),Wood);
        Plank(Bed,V(Side*66.,0,20),V(2.4,42,11),Body);
        Cord(Bed,FWay{V(-60,Side*33.,-4),V(70,Side*33.,-4),V(128,Side*28.,-9),V(158,Side*27.,-16)},3.,Wood,6,5);
        for(const V& Tip:{V(-60,Side*33.,-4),V(158,Side*27.,-16)})Bed.Ball(Tip,V(3.2),Wood,6);
        if(Heel==0.)Wheel(Pen.Set(V(0,Side*54.,S.Rise(At,0,Side*54.)+39.)),40.,Iron,Wood,EHub::Capped,Side);
        else if(Side<0.)Wheel(Bed.Set(V(0,-54,-6)),40.,Iron,Wood,EHub::Capped,Side);
        else for(int K=0;K<3;++K)Pebble(S,Pen,V(6.-7.*K,50.-5.*K,S.Rise(At,0,50)+5.+8.*K),15.-2.*K,S.Ink.Stone);
    }
    // The axle is a painted beam. The iron arm at its +Y end has a collar for a hub
    // to run against, and is bare wherever the wheel has gone.
    const FPen Axle=Bed.Set(V(0,0,-6),Q(V::ForwardVector,-Quarter));
    const Coat Rubbed(Dim(Iron.Color,1.35),.36f,.5f);
    FForm({{-50,3.2,Dark},{43,3.2,Dark}}).Draw(Axle,8);
    FForm({{43,3.1,Iron},{43.6,4.4,Iron},{45.2,4.4,Rubbed},{45.9,2.95,Iron},{59.6,2.55,Rubbed},{61,0,Rubbed}}).Draw(Axle,8);
    Pen.Rod(V(68,0,42),V(80,0,S.Rise(At,80,0)-8.),2.6,Wood,5);
    Heap(S,Bed.Set(V(-30,0,24)),34.,What);
    Heap(S,Bed.Set(V(29,2,22)),32.,What);
    return Id;
}
// Three shelves of something on its way to being something else.
static int Rack(FScene& S,const FSpot& At,double Half,uint32 Low,uint32 Mid,uint32 High)
{
    const int Id=S.Part(EPart::Timber,130);
    S.Dig(Id,At,0,0,28,Half,158);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Cane=Mix(S.Ink.Wood,0xf2d79a,.4,.7f),Wicker(S.Ink.Dry,.85f),Hem=Tone(Dim(Hue(S.Ink.Dry),.7),.85f);
    for(int K=0;K<4;++K)
    {
        const double X=K&1?25.:-25.,Y=K&2?Half:-Half;
        Pen.Rod(V(X,Y,S.Rise(At,X,Y)-14.),V(X*.7,Y*.97,168),2.8,Cane,5);
    }
    Pen.Rod(V(-24,-Half,12),V(-19,Half*.97,150),1.8,Cane,4);
    const uint32 Stage[]={Low,Mid,High};
    const double R=FMath::Min(Half*.46,36.);
    for(int K=0;K<3;++K)
    {
        const FPen Shelf=Pen.Set(V(0,0,40.+48.*K),Q(V::RightVector,.16));
        const Tint Goods=Hue(Stage[K]);
        for(double Side:{-1.,1.})
        {
            Shelf.Rod(V(Side*21.,-Half-4.,-3),V(Side*21.,Half+4.,-3),2.,Cane,5);
            const FPen Tray=Shelf.Set(V(0,Side*Half*.5,0),Q(V::UpVector,K+Side));
            FForm({{0,R*.9,Wicker},{4,R,Hem},{5.5,R,Hem},{5,R*.92,Wicker},{2.5,0,Wicker}}).Draw(Tray,18);
            FForm({{2,R*.86,R*.86,Tone(Dim(Goods,.72),.9f),.04},{5.5,R*.6,R*.6,Tone(Goods,.9f),.08},{8,R*.22,R*.22,Tone(Dim(Goods,1.2),.9f),.1},{8.6,0,Tone(Dim(Goods,1.2),.9f)}},2.,6).Draw(Tray,12);
        }
    }
    return Id;
}
// Split logs between two stakes, ends out.
static int Woodpile(FScene& S,const FSpot& At,double Half,int Rows)
{
    const int Id=S.Part(EPart::Timber,170);
    S.Dig(Id,At,0,0,24,Half,Rows*17.4+8.);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Tint Bark=Hue(S.Ink.Wood),Pith=Hue(0xf0cf9a);
    const double Slope=(S.Rise(At,0,Half)-S.Rise(At,0,-Half))/(2.*Half);
    for(int N=0;N<Rows;++N)
    {
        const int Count=int(Half/10.)-N%2;
        for(int K=0;K<Count;++K)
        {
            const double Y=(K-(Count-1)*.5)*19.6,R=S.Toss(8.6,10.2),Out=S.Toss(-2.,2.);
            const Coat Rind=Tone(Dim(Bark,S.Toss(.7,1.15)),.95f),Heart=Tone(Dim(Pith,S.Toss(.82,1.05)),.8f);
            FForm({{-24,0,Heart},{-24,R,Heart},{-24,R,Rind},{24,R,Rind},{24,R,Heart},{24,0,Heart}}).Draw(Pen.Set(V(Out,Y,9.+17.4*N+Slope*Y),Q(V::RightVector,Quarter)),7);
        }
    }
    for(double Side:{-1.,1.})Pen.Rod(V(0,Side*(Half+4.),S.Rise(At,0,Side*Half)-16.),V(0,Side*(Half+7.),Rows*17.4+18.),3.4,Tone(Dim(Bark,.9),.9f),6);
    return Id;
}
// A round table on four pegs. Low enough, it is for people who sit on the ground.
static int Table(FScene& S,const FSpot& At,double R,double Tall,uint32 Dye)
{
    const int Id=S.Part(EPart::Timber,110);
    S.Dig(Id,At,0,0,R*.78,R*.78,Tall);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Top(Dye,.4f),Line=Tone(Blend(Hue(Dye),Hue(Cream),.6),.4f),Leg=Mix(S.Ink.Wood,Soot,.2,.8f);
    for(int K=0;K<4;++K)
    {
        const double A=Lap*K/4.+.4,X=R*.72*cos(A),Y=R*.72*sin(A);
        Pen.Rod(V(X,Y,S.Rise(At,X,Y)-8.),V(X*.9,Y*.9,Tall-4.),3.,Leg,5);
    }
    FForm({{Tall-6.,R*.92,Leg},{Tall-4.,R,Top},{Tall-1.,R,Top},{Tall,R*.96,Top},{Tall,R*.96,Line},{Tall+.3,R*.84,Line},{Tall+.3,R*.84,Top},{Tall+.4,0,Top}}).Draw(Pen,18);
    return Id;
}
// A hand sledge with its runners curled up at the +X end. Load is how high it
// has been stacked.
static int Sled(FScene& S,const FSpot& At,double Half,double Load,uint32 Dye)
{
    const int Id=S.Part(EPart::Timber,140);
    S.Dig(Id,At,0,0,Half,30,Load);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Runner(Dye,.5f),Wood=Mix(S.Ink.Wood,0xf0cf9a,.4,.75f);
    for(double Side:{-1.,1.})
    {
        const double Y=Side*27.,Low=S.Rise(At,0,Y)+2.;
        Limb(Pen,13,5,FWay{V(-Half-10.,Y,Low),V(0,Y,Low),V(Half,Y,Low+1.),V(Half+26.,Y,Low+17.),V(Half+25.,Y,Low+38.),V(Half+10.,Y,Low+38.)},[](double){return 2.9;},[&](double){return Runner;});
        for(int K=-1;K<=1;++K)Pen.Rod(V(K*Half*.7,Y,Low),V(K*Half*.7,Y*.9,27),2.2,Wood,5);
    }
    for(int K=0;K<6;++K)Plank(Pen,V(Half*(K/2.5-1.)*.94,0,29),V(Half*.16,33,2.6),Tone(Dim(Wood.Color,1.-.07*(K%3)),.75f));
    return Id;
}
// A copper bowl of fire on three legs, or of what is left of one.
static int Brazier(FScene& S,const FSpot& At,bool Awake)
{
    const int Id=S.Part(EPart::Masonry,140);
    S.Dig(Id,At,0,0,25,25,58);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Copper(0xd8743c,.35f,.55f),Dark(0x5a3038,.6f,.3f),Coal=Tone(Hue(0xff5a1e),.9f,0.f,Awake?.6f:.34f);
    for(int K=0;K<3;++K)
    {
        const double A=Lap*K/3.+.3;
        const V Way(cos(A),sin(A),0.);
        Limb(Pen,5,5,FWay{Way*40.+V(0,0,S.Rise(At,40.*Way.X,40.*Way.Y)-3.),Way*24.+V(0,0,20),Way*28.+V(0,0,42)},[](double T){return 3.4-T;},[&](double){return Dark;});
    }
    FForm({{24,9,Copper},{34,25,Copper},{48,33,Copper},{54,35,Copper},{54,35,Dark},{56,35,Dark},{56,31,Dark},{48,26,Dark},{47,0,Dark}}).Draw(Pen,15);
    for(int K=0;K<7;++K)
    {
        const double A=2.4*K,Far=K?17.:0.;
        Pen.Ball(V(Far*cos(A),Far*sin(A),50),V(7.,8.,5.),K%3?Coal:Dark,6);
    }
    if(Awake)Flames(S,Id,At,50.,.82);
    return Id;
}
// Packed snow, cut into blocks and laid along Y. The top course has gaps in it,
// to throw from.
static int Rampart(FScene& S,const FSpot& At,double Half,double Tall)
{
    const int Id=S.Part(EPart::Masonry,150);
    S.Dig(Id,At,0,0,15,Half,Tall);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const int Count=FMath::Max(3,int(Half/14.));
    const double Wide=Half*2./Count,Course=Tall/2.6;
    for(int N=0;N<3;++N)for(int K=0;K<Count;++K)
    {
        if(N==2 && K%2)continue;
        // The lowest course is taller than it looks, and is bedded in the slope.
        const double Y=(K-(Count-1)*.5+(N==1?.18:0.))*Wide,Up=S.Rise(At,0,Y)*(N==0?1.:.6)+Course*(N==0?.3:N+.5);
        Chunk(Pen,V(S.Toss(-1.6,1.6),Y,Up),V(16.-N,Wide*.49,Course*(N==0?.7:.51)),3.,[&](int Col,int Row)
        {
            return Tone(Blend(Hue(0xc6dbf0),Hue(0xffffff),Row>=3?1.:.35+.1*((Col+K)%4)),.85f);
        },ELook::Cut,Q(V::UpVector,S.Toss(-.05,.05)));
    }
    return Id;
}

// ======== The tales. Each one lays its solids first, in the same order for all,
// then offers a few places for a chest, and only then picks up a brush. The path
// is towards +X. The +Y side is mostly kept open, as the way in to the chest.
//
// Round is 0 for the first telling and 1 for the second, which is somewhere far
// away, laid out the other way round, and at another hour.

// ---- Tea Terraces.

// The pickers have set their baskets down at the end of a row, and lunch is out.
static void PickersLunch(FScene& S)
{
    const double Big=S.Roll(.95,1.06);
    Parasol(S,S.Spot(-100,-75,.35),148.*Big,232.*Big,.16,S.Ink.Set(S.Round+1));
    Basket(S,S.Spot(-172,-196),32.,72.,EFill::Tea);
    Basket(S,S.Spot(-92,-222),26.,54.,EFill::Tea,true);
    Hedge(S,S.Spot(-262,20,.07),150.*Big,36.,60.);
    Hedge(S,S.Spot(165,-205,-.06),92.,33.,54.);
    S.Offer(-128,158,.5);
    S.Offer(-40,215,0.);
    if(!S.Painting)return;
    const FDyes D=S.Ink.Set(S.Round);
    S.Trodden(15,-15,200,165,.7);
    S.Rug(S.Spot(10,-20,.15),106,84,S.Round?EWeave::Star:EWeave::Checks,D);
    Spread(S,S.Put(4,-22,.4,4.),S.Ink.Hero[(S.Round+2)%3]);
    Pouffe(S.Put(86,22,.3,4.),23.,D.Edge,S.Ink.Trim);
    Pouffe(S.Put(80,-72,-.5,4.),22.,D.Main,S.Ink.Linen);
    Pouffe(S.Put(-66,34,2.4,4.),24.,S.Ink.Linen,D.Edge);
    Sunhat(S.Put(-44,-82,.8,8.),D.Main);
    Sunhat(S.Put(124,-22,.2,2.),D.Edge);
    Strew(S,0,-10,300,24);
}

// Somebody has the road to themselves, and the water on. By the second telling
// the fire is down and the light is in the tent.
static void KettleCamp(FScene& S)
{
    const FSpot Tent=S.Spot(-142,-40,S.Roll(-.06,.14)),Fire=S.Spot(88,-34);
    const FDyes D=S.Ink.Set(S.Round);
    const bool Night=S.Round>0;
    if(Night)Pavilion(S,Tent,EShell::Bell,140.,208.,D,EWeave::Bands,true);
    else Ridge(S,Tent,112.,88.,152.,D,EWeave::Bands,false);
    Hearth(S,Fire,!Night,ECook::Crane);
    Log(S,S.Spot(94,-158,1.45),64.,16.,S.Round+1);
    Pack(S,S.Spot(-22,-172,-.9),S.Round+2);
    Crate(S,S.Spot(180,36,.25),V(24,31,18),S.Ink.Wood,EFill::Tea);
    S.Offer(-118,178,.4);
    S.Offer(-10,214,0.);
    if(!S.Painting)return;
    S.Trodden(40,-50,215,150);
    Boots(S.Put(Night?24.:0.,-86,.3),S.Ink.Hero[(S.Round+2)%3],Cream);
    Lute(S.Put(124,-131,1.45).Set(V::ZeroVector,Cant(-.24)),0xe09a4a);
    Cup(S.Put(52,-92),V::ZeroVector,5.,S.Ink.Hero[0]);
    Cup(S.Put(140,-66),V::ZeroVector,5.,S.Ink.Hero[1]);
    Strew(S,20,-20,310,20);
}

// He has been given a yoke to carry, so he may as well be useful.
static void TeaWatch(FScene& S)
{
    const FSpot Post=S.Spot(-55,-25,S.Roll(-.12,.2));
    const double Slip=S.Roll(3.,9.);
    const FGuise G{S.Round?EHead::Sack:EHead::Wicker,EHat::Picker,S.Ink.Hero[S.Round?2:1],S.Ink.Linen,S.Ink.Hero[0],S.Ink.Hero[2],150.,80.,Slip,.1};
    const int Id=Scarecrow(S,Post,G);
    Hedge(S,S.Spot(-205,-60,.08),165.,36.,62.);
    Hedge(S,S.Spot(-20,-242,.03),70.,34.,56.);
    Hedge(S,S.Spot(118,-132,.08),104.,34.,54.);
    Basket(S,S.Spot(52,30),27.,50.,EFill::Tea,true);
    S.Offer(-92,190,.25);
    S.Offer(20,216,0.);
    if(!S.Painting)return;
    const FPen Pen=S.Pen(Id,Post);
    const Coat Cane(S.Ink.Dry,.85f),Gay(S.Ink.Hero[0],.8f),Line(Hemp,.9f);
    for(double Side:{-1.,1.})
    {
        const V Hook(4,Side*74.,G.Shoulder-6.+Side*Slip);
        const FPen Pail=Pen.Set(Hook-V(0,0,66));
        for(int K=0;K<3;++K)Cord(Pen,FWay{Hook,Hook+V(15.*cos(Lap*K/3.),15.*sin(Lap*K/3.),-48.)},.7,Line,1);
        FForm({{0,11,Cane},{14,16,Cane},{14,16.4,Gay},{18,16.6,Gay}}).Draw(Pail,11);
        Heap(S,Pail.Set(V(0,0,16)),14.5,EFill::Tea);
    }
    Bird(Pen.Set(V(2,-46,G.Shoulder+4.-Slip*.55),Q(V::UpVector,.5)),.9,0x2c4f9c,0xf7a34a,0xf2c14e);
    Bird(S.Put(74,-40,2.2),.85,0x2c4f9c,0xf7a34a,0xf2c14e,.5);
    S.Trodden(20,-20,215,150,.6);
    S.Prints(S.Spot(60,70),S.Spot(330,120),9);
    Strew(S,0,-20,300,26);
}

// Green on the top shelf, black on the bottom, and a day and a half in between.
static void LeafRacks(FScene& S)
{
    const FSpot Fire=S.Spot(92,-40),Seat=S.Spot(30,42);
    Rack(S,S.Spot(-150,-34,S.Roll(.02,.2)),94.,0x4a3634,0x7d8a3a,0x93cf4c);
    Rack(S,S.Spot(-34,-196,1.25),78.,0x5a3a30,0x93cf4c,0xb7dc6a);
    Hearth(S,Fire,S.Round==0,ECook::Pan);
    const int Stool=Stump(S,Seat,19.,40.);
    Sacks(S,S.Spot(140,-170,-.6),S.Ink.Linen,EFill::Tea);
    S.Offer(-70,204,.15);
    S.Offer(30,216,0.);
    if(!S.Painting)return;
    const FDyes D=S.Ink.Set(S.Round);
    S.Trodden(10,-50,220,170,.9);
    S.Rug(S.Spot(-52,-52,.1),62,74,EWeave::Border,D,6,7);
    Tool(S,S.Put(-88,72,.2).Set(V::ZeroVector,Cant(-.22)),ETool::Broom,104.);
    Sunhat(S.Pen(Stool,Seat).Set(V(0,0,41),Cant(.05,.05)),D.Edge);
    Cup(S.Put(58,-102),V::ZeroVector,5.,D.Main);
    Strew(S,-10,-50,230,40);
}

// The gong is meant to keep the birds off the leaf. The watchman is meant to
// be awake.
static int Gong(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Timber,140);
    S.Dig(Id,At,0,0,9,50,166);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Red(S.Ink.Hero[(S.Round+2)%3],.45f),Bronze(0xe6a848,.25f,.7f),Worn(0xb47630,.3f,.7f),Line(S.Ink.Trim,.8f);
    for(double Side:{-1.,1.})
    {
        const double Foot=S.Rise(At,0,Side*47.);
        Pen.Rod(V(0,Side*47.,Foot-16.),V(0,Side*42.,160),4.4,Red,7);
        Pen.Box(V(0,Side*47.,Foot+3.),V(17,5,5),Red);
        Cord(Pen,FWay{V(0,Side*14.,134),V(0,Side*19.,163)},1.1,Line,1);
    }
    Limb(Pen,8,6,FWay{V(0,-66,170),V(0,-34,161),V(0,34,161),V(0,66,170)},[](double T){return 5.4-1.6*sin(UE_DOUBLE_PI*T);},[&](double){return Red;},V::UpVector,.7);
    FForm({{-3.5,0,Worn},{-3.5,30,Worn},{0,34,Worn},{3.5,31,Worn},{3.5,31,Bronze},{3.5,12,Bronze},{7,8,Worn},{7.5,0,Bronze}}).Draw(Pen.Set(V(0,0,104),Q(V::RightVector,Quarter)),18);
    Pen.Rod(V(8,-45,146),V(10,-46,92),1.5,Coat(0xf0cf9a,.8f),5);
    Pen.Ball(V(10,-46,90),V(5.5,5.5,7),Coat(S.Ink.Linen,.9f),6);
    return Id;
}
static void WatchmansNap(FScene& S)
{
    const FSpot Seat=S.Spot(-6,-78);
    Hammock(S,S.Spot(-108,-52,S.Roll(-.1,.1)),148.,S.Ink.Set(S.Round),S.Round?EWeave::Star:EWeave::Bands);
    Gong(S,S.Spot(66,-212,.5));
    Hearth(S,S.Spot(82,-28),false,ECook::Crane);
    const int Stool=Stump(S,Seat,18.,36.);
    Pack(S,S.Spot(-212,-120,.5),2);
    S.Offer(-10,188,.35);
    S.Offer(70,212,0.);
    if(!S.Painting)return;
    S.Trodden(10,-40,190,150,.8);
    Books(S,S.Pen(Stool,Seat).Set(V(0,0,37)),2);
    Boots(S.Put(-62,-20,.4),0x7a4a34,S.Ink.Hero[1]);
    Sunhat(S.Put(-70,46,.2,3.),S.Ink.Hero[2]);
    Bird(S.Put(148,-120,2.4),.9,0x2c4f9c,0xf7a34a,0xf2c14e,.45);
    Bird(S.Put(168,-92,3.4),.85,0x2c4f9c,0xf7a34a,0xf2c14e);
    Strew(S,0,-40,290,22);
}

// A wheel came off on the last bend. The driver has walked on to find another.
static void BrokenCart(FScene& S)
{
    const FSpot Wreck=S.Spot(-55,-52,S.Roll(.2,.42)),Pile=S.Spot(-196,-128,-.2),Jack=S.Spot(104,-52);
    Cart(S,Wreck,S.Ink.Hero[S.Round],EFill::Tea,.2);
    const int Low=Crate(S,Pile,V(30,35,21),S.Ink.Wood,EFill::Tea);
    Crate(S,Pile,V(24,28,17),S.Ink.Hero[(S.Round+2)%3],EFill::Tea,Low,42.);
    Crate(S,S.Spot(52,-196,.5),V(25,30,19),S.Ink.Wood,EFill::Tea);
    const int Block=Stump(S,Jack,19.,34.);
    S.Offer(-80,178,.3);
    S.Offer(60,212,0.);
    if(!S.Painting)return;
    const Coat Iron(0x5b5566,.45f,.5f),Wood=Mix(S.Ink.Wood,Cream,.15,.8f);
    S.Trodden(20,-50,215,160,.9);
    Wheel(S.Put(124,34,.4,6.).Set(V::ZeroVector,Q(V::ForwardVector,Quarter)*Cant(0.,.05)),40.,Iron,Wood,EHub::Empty);
    Hewn(S,S.Pen(Block,Jack),34.,.6);
    for(int K=0;K<3;++K)Heap(S,S.Put(4.+34.*K,-124.-13.*K,K,1.),19.-3.*K,EFill::Tea);
    S.Prints(S.Spot(140,86),S.Spot(350,66),8);
    Sunhat(S.Put(18,60,.2,3.),S.Ink.Hero[1]);
    Strew(S,0,-40,290,30);
}

// ---- Snowcap Ridge.

// Skis, stood up in the snow so that they can be found again in the morning.
static int Skis(FScene& S,const FSpot& At,int Pairs)
{
    const int Id=S.Part(EPart::Prop,90);
    S.Dig(Id,At,0,0,8,Pairs*17.,150);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    for(int K=0;K<Pairs*2;++K)
    {
        const double Y=(K-Pairs+.5)*16.+(K%2?-2.5:2.5),Lie=S.Toss(-5.,5.),Tall=S.Toss(150.,166.);
        const Coat Main(S.Ink.Hero[(K/2+S.Round)%3],.35f),Band(S.Ink.Linen,.4f),Tip(S.Ink.Trim,.35f);
        Limb(Pen,12,6,FWay{V(0,Y,S.Rise(At,0,Y)-14.),V(0,Y+Lie*.5,Tall*.5),V(1,Y+Lie,Tall),V(13,Y+Lie*1.1,Tall+20.)},
            [](double T){return T>.93?4.8*FMath::Sqrt(FMath::Max(0.,(1.-T)/.07)):4.8;},[&](double T){return T>.9?Tip:T>.42 && T<.55?Band:Main;},V::ForwardVector,.24);
    }
    for(double Side:{-1.,1.})
    {
        const double Y=Side*(Pairs*16.+9.),Foot=S.Rise(At,4,Y);
        Pen.Rod(V(4,Y,Foot-10.),V(2,Y-Side*3.,118),1.4,Coat(Tin,.35f,.6f),5);
        Pen.Rod(V(2,Y-Side*2.8,104),V(2,Y-Side*3.1,122),2.4,Coat(Soot,.7f),5);
        Pen.Ring(V(4,Y,Foot+9.),6.5,.9,Coat(Soot,.7f),Q::Identity,8,3);
    }
    return Id;
}
// First night on the ridge. The wall is up, so the wind can say what it likes.
static void BaseCamp(FScene& S)
{
    const bool Night=S.Round>0;
    const FSpot Tent=S.Spot(-142,-36,S.Roll(-.08,.12));
    const double R=138.,H=Night?252.:158.;
    const int Shell=Pavilion(S,Tent,Night?EShell::Tipi:EShell::Dome,R,H,S.Ink.Set(S.Round),Night?EWeave::Border:EWeave::Bands,Night);
    Hearth(S,S.Spot(94,-44),!Night,ECook::Crane);
    Rampart(S,S.Spot(-128,-238,Quarter+S.Roll(-.12,.02)),98.,48.);
    Skis(S,S.Spot(40,-222,.2),2);
    Pack(S,S.Spot(26,-148,-.6),S.Round+1);
    S.Offer(-122,184,.35);
    S.Offer(-10,216,0.);
    if(!S.Painting)return;
    const Tint Snow=Hue(Snowy);
    const V Peak=FScene::Out(Tent,V(0,0,H));
    S.Plan(Shell).Rod(Peak-V(0,0,8),Peak+V(0,0,44),1.6,Coat(Tin,.35f,.6f),5);
    S.Streamer(Shell,Peak+V(0,0,32),92,19,S.Ink.Hero[(S.Round+1)%3],S.Ink.Trim,.2);
    S.Bank(Tent,0,0,R-3.,R-3.,15,44,Snow);
    S.Bank(S.Spot(-124,-262,Quarter),0,0,14,92,30,52,Snow);
    S.Trodden(60,-50,175,140,.65);
    Boots(S.Put(24,-86,.4),S.Ink.Hero[1],S.Ink.Linen);
    Tool(S,Planted(S.Put(-10,62,.4),88.),ETool::Spade,72.);
    S.Prints(S.Spot(140,20),S.Spot(370,70),10);
    Strew(S,0,-20,330,22);
}

static int Snowman(FScene& S,const FSpot& At,double Size,uint32 Scarf,uint32 Hat)
{
    const int Id=S.Part(EPart::Prop,120);
    S.Dig(Id,At,0,0,34.*Size,34.*Size,160.*Size);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Coal(Soot,.3f),Twig=Mix(S.Ink.Wood,Soot,.25,.9f);
    const V Chest(2,1,91),Girth(33,34,31),Skull(24,25,23);
    Snowball(Pen,V(0,0,34)*Size,V(45,47,42)*Size,.6);
    Snowball(Pen,Chest*Size,Girth*Size,3.1);
    const FPen Head=Pen.Set(V(3,0,137)*Size,Cant(S.Toss(-.05,.12),S.Toss(-.14,.14)));
    Snowball(Head,V::ZeroVector,Skull*Size,2.,true);
    Snowface(Head,V::ZeroVector,Skull*Size,2.,Size,46.*Size);
    for(double Side:{-1.,1.})
    {
        // Twigs, thinner towards the end where they were snapped off the tree.
        const V Elbow(6,Side*56.,108),Hand0(12,Side*80.,130);
        Limb(Pen,4,4,FWay{V(0,Side*28.,98)*Size,Elbow*Size,Hand0*Size},[Size](double T){return T<1.?(2.4-1.5*T)*Size:0.;},[&](double){return Twig;});
        Limb(Pen,1,3,FWay{Elbow*Size,V(14,Side*70.,106)*Size},[Size](double T){return T<.5?1.5*Size:0.;},[&](double){return Twig;});
    }
    for(int K=0;K<3;++K)
    {
        const V D=V(cos(.42*(K-1)),0.,sin(.42*(K-1))),Out=(D/Girth).GetSafeNormal();
        Pip(Pen,(Chest+Packed(Girth,3.1,false,D)-Out*1.3)*Size,Out,2.8*Size,2.6*Size,3.4*Size,Coal,7);
    }
    // The scarf goes round twice, and its folds climb.
    Skin(Pen,13,3,true,[&](int I,int J)
    {
        constexpr double Far[]={20.,28.6,28.,19.},Up[]={108.5,111.8,118.2,121.4};
        const double A=Lap*I/13.,R=Far[J]*(1.+.05*sin(3.*A+2.2*J));
        return V(3.+R*cos(A),R*sin(A),Up[J]+(J%3?1.1*sin(2.*A+J):0.))*Size;
    },[&](int I,int J,int,int){return Tone(Dim(Hue(Scarf),1.08-.15*((I+J)%3)),.9f);});
    S.Streamer(Id,FScene::Out(At,V(6,18,114)*Size),62.*Size,14.*Size,Scarf,S.Ink.Linen);
    const Coat Felt(Hat,.8f),Band(Scarf,.8f);
    const FPen Topper=Head.Set(V(-3,0,18)*Size,Cant(-.12));
    Skin(Topper,14,2,true,[](int I,int J)
    {
        constexpr double Far[]={28.8,30.2,18.2},Up[]={.2,2.,3.2},Roll[]={1.9,2.1,.2};
        const double A=Lap*I/14.;
        return V(Far[J]*cos(A),Far[J]*sin(A),Up[J]-Roll[J]*cos(2.*A));
    },[&](int,int,int,int){return Felt;});
    FForm({{2.4,18.6,Band},{9,18.2,Band},{9,18.2,Felt},{28.6,20,Felt},{30.2,18.4,Felt},{29,0,Felt}}).Draw(Topper,14);
    return Id;
}
// Two sentries, one wall and enough snowballs for a week. Nobody has attacked.
static void SnowSentries(FScene& S)
{
    Snowman(S,S.Spot(-72,-66,S.Roll(0.,.25)),1.06,S.Ink.Hero[S.Round],0x3b3150);
    Snowman(S,S.Spot(26,-182,-.15),.68,S.Ink.Hero[(S.Round+2)%3],S.Ink.Hero[1]);
    Rampart(S,S.Spot(138,-108,-.3),66.,48.);
    Rampart(S,S.Spot(146,30,.28),56.,48.);
    Sled(S,S.Spot(-196,-150,.7),56.,34.,S.Ink.Hero[(S.Round+1)%3]);
    S.Offer(-96,172,.3);
    S.Offer(-20,216,0.);
    if(!S.Painting)return;
    const Coat Ball0(Snowy,.85f),Ball1(0xdbe9f7,.85f);
    S.Trodden(40,-60,150,150,.45);
    for(int N=0;N<3;++N)for(int K=0;K<(3-N)*(3-N);++K)
        S.Put(84.+15.*(K%(3-N)-(2-N)*.5),-34.+15.*(K/(3-N)-(2-N)*.5),0.,6.5+12.*N).Ball(V::ZeroVector,V(8.),K%2?Ball0:Ball1,6);
    S.Put(-40,40,0.,3.).Ball(V(0,0,6),V(24,22,15),Ball0,10);    // one that was going to be a dog
    S.Prints(S.Spot(-60,24),S.Spot(90,-10),6);
    S.Bank(S.Spot(-90,-60),0,0,38,42,10,40,Hue(Snowy));
    Strew(S,0,-40,320,26);
}

// It came down all night. There is a light in there, and somebody snoring.
static void SnowedIn(FScene& S)
{
    const FSpot Tent=S.Spot(-118,-34,S.Roll(-.1,.1));
    const double L=110.,W=88.,H=142.;
    const int Shelter=Ridge(S,Tent,L,W,H,S.Ink.Set(S.Round),S.Round?EWeave::Checks:EWeave::Plain,true);
    Hearth(S,S.Spot(98,-40),false);
    Log(S,S.Spot(104,-158,1.3),58.,16.);
    Skis(S,S.Spot(-6,-206,.4),1);
    S.Offer(-94,184,.4);
    S.Offer(20,214,0.);
    if(!S.Painting)return;
    const Tint Snow=Hue(Snowy),Shade=Hue(0xc9def2);
    const FPen Pen=S.Pen(Shelter,Tent);
    // One blanket over the ridge, from halfway down one side to halfway down the other. At
    // both ends its last column turns in to the cloth, which shows how thick it lies.
    Skin(Pen,12,8,false,[&](int I,int J)
    {
        constexpr double Down[]={0.,.16,.34,.48,.52},Thick[]={12.,12.,11.,6.,-2.};
        const int Cell=FMath::Clamp(I-1,0,10),K=FMath::Abs(J-4);
        const bool Lip=I==0 || I==12;
        const double Side=J<4?-1.:1.,U=Cell/5.-1.,Deep=Lip?-1.5:Thick[K];
        const double T=Down[K]+(K>2?.05*sin(4.1*(J<4?10-Cell:Cell)+Side):0.);
        return V(U*(Lip?L+.4:L+3.),K?Side*(W*T-6.*sin(UE_DOUBLE_PI*T)+.5*Deep):0.,FMath::Lerp(H-5.*(1.-U*U),0.,T)+(K?.8*Deep:Lip?3.5:9.5));
    },[&](int I,int J,int,int){return Tone(Dim(Blend(Snow,Shade,FMath::Abs(J-4)*.2),I==0 || I==12?.9:1.),.85f);});
    for(double Side:{-1.,1.})S.Bank(Tent,-14,Side*(W+12.),L*.8,8,46,62,Snow);
    S.Bank(Tent,-L-16.,0,8,W*.7,54,58,Snow);
    S.Trodden(80,-50,130,110,.5);
    Tool(S,Planted(S.Put(56,58,.3),90.),ETool::Spade,74.);
    Boots(S.Put(16,-92,.5,-4.),S.Ink.Hero[(S.Round+2)%3],S.Ink.Linen);
    Cup(S.Put(66,-92),V::ZeroVector,5.,S.Ink.Hero[1]);
    S.Prints(S.Spot(340,-10),S.Spot(150,10),9);
    Strew(S,0,-20,330,24);
}

// Round timber, laid along X in a heap.
static void Timbers(const FScene& S,const FPen& Pen,double Half,int Base)
{
    const Tint Bark=Hue(S.Ink.Wood),Pith=Hue(0xf0cf9a);
    for(int N=0;N<Base;++N)for(int K=0;K<Base-N;++K)
    {
        const double R=S.Toss(9.,10.4),Long=Half*S.Toss(.9,1.04),Out=S.Toss(-5.,5.);
        const Coat Rind=Tone(Dim(Bark,S.Toss(.7,1.12)),.95f),Heart=Tone(Dim(Pith,S.Toss(.85,1.05)),.8f);
        FForm({{-Long,0,Heart},{-Long,R,Heart},{-Long,R,Rind},{Long,R,Rind},{Long,R,Heart},{Long,0,Heart}})
            .Draw(Pen.Set(V(Out,(K-(Base-N-1)*.5)*20.,10.+17.4*N),Q(V::RightVector,Quarter)),8);
    }
}
// It hangs from the pen by its cuff.
static void Mitten(const FPen& Pen,uint32 Dye,uint32 Cuff)
{
    const Coat Wool(Dye,.93f),Rib(Cuff,.93f);
    FForm({{-29,0,Wool},{-27,2.4,5.,Wool},{-17,3.3,7.,Wool},{-9,3.,5.6,Wool},{-9,3.4,6.2,Rib},{-1,3.4,6.2,Rib},{-1,0,0,Rib}}).Draw(Pen,9);
    Pen.Ball(V(0,7.6,-14),V(2.6,3.,5.6),Wool,6);
}
// The sledge is loaded and the mittens are nearly dry.
static void WoodcuttersHalt(FScene& S)
{
    const FSpot Load=S.Spot(-122,-66,S.Roll(.15,.4)),Chop=S.Spot(36,34),First=S.Spot(-60,-246),Last=S.Spot(150,-222);
    const int Sledge=Sled(S,Load,84.,82.,S.Ink.Hero[1]);
    const int Block=Stump(S,Chop,25.,42.);
    Hearth(S,S.Spot(88,-112),S.Round==0,ECook::Crane);
    const int A=Pole(S,First,184.,S.Ink.Hero[0]),B=Pole(S,Last,176.,S.Ink.Hero[2]);
    const V From=FScene::Out(First,V(0,0,178)),To=FScene::Out(Last,V(0,0,170));
    const int Line=Strand(S,A,From,B,To,15.,0,S.Ink.Set(0),false);
    S.Offer(-96,182,.3);
    S.Offer(0,216,0.);
    if(!S.Painting)return;
    const FPen Wood=S.Pen(Sledge,Load),Rope=S.Plan(Line);
    Timbers(S,Wood.Set(V(-4,0,31)),84.,3);
    for(double X:{-46.,42.})Skin(Wood,8,1,false,[&](int I,int J)
    {
        const double T=I/4.-1.;
        return V(X+5.*(J-.5),-33.*T,33.+56.*FMath::Max(0.,1.-FMath::Square(T)*1.05));
    },[&](int,int,int,int){return Coat(S.Ink.Hero[2],.7f);});
    const V Way=(To-From).GetSafeNormal2D();
    for(int K=0;K<6;++K)
        Mitten(Rope.Set(FScene::Slung(From,To,15.,.13+.15*K),Q(V::UpVector,atan2(Way.Y,Way.X)-Quarter+S.Toss(-.4,.4))),S.Ink.Hero[(K/2)%3],K<4?S.Ink.Linen:S.Ink.Trim);
    Hewn(S,S.Pen(Block,Chop),42.,-.5);
    S.Trodden(30,-50,205,160,.6);
    Timbers(S,S.Put(98,34,.9),25.,2);
    S.Litter(16,40,30,70,0xf0cf9a,0xd9a86a,6.,5);
    S.Bank(Load,-20,-46,60,8,20,34,Hue(Snowy));
    S.Prints(S.Spot(20,84),S.Spot(-60,40),4);
    Strew(S,0,-30,320,18);
}

// Water frozen in a pail, tipped out again and given a candle.
static int Icelamp(FScene& S,const FSpot& At,double R,double Tall,uint32 Berry,bool Pool)
{
    const int Id=S.Part(EPart::Glass,95);
    S.Dig(Id,At,0,0,R*.82,R*.82,Tall);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Ice=Tone(Hue(0xbfe9ff),.15f,0.f,.22f),Warm=Tone(Hue(0xffd9a0),.2f,0.f,.5f),Rime(0xf6fcff,.3f),Wick=Tone(Hue(0xffd070),.5f,0.f,1.1f);
    FForm({{-6,R*.9,Ice},{Tall*.18,R*.94,Warm},{Tall*.5,R*.98,Warm},{Tall*.9,R*1.02,Ice},{Tall,R,Rime},{Tall,R*.76,Rime},{Tall*.5,R*.7,Warm},{Tall*.34,0,Wick}}).Draw(Pen,12);
    Pen.Rod(V(0,0,Tall*.34),V(0,0,Tall*.72),3.4,Coat(Cream,.6f),6);
    Pen.Ball(V(0,0,Tall*.72+7.),V(3.2,3.2,8.),Wick,6);
    for(int K=0;K<7;++K)
    {
        const double A=2.4*K+.3;
        Chip(Pen,V(R*cos(A),R*sin(A),Tall*S.Toss(.25,.8)),V(cos(A),sin(A),0),3.2,K%2?3.2:7.,8,Coat(K%2?Berry:0x3f7f72,.4f),K%2?1.:.7,A);
    }
    if(Pool)S.Kit.Kindle(Id,Pen.At(V(0,0,Tall+4.)),18.,0xffc27a);
    return Id;
}
// Blocks sawn out of the lake, and the saw that did it.
static int Icestack(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Glass,150);
    S.Dig(Id,At,0,0,33,70,52);
    S.Hold(Id,At,V(-2,-30,77),V(30,32,25),Q(V::UpVector,.12));
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    auto Cube=[&](V Mid,V Half,double Yaw)
    {
        Chunk(Pen,Mid,Half,4.5,[&](int Col,int Row)
        {
            return Tone(Blend(Hue(0x7cc6ea),Hue(0xeafaff),Row==4?.95:Row==3?.8:.16+.12*(Col*3%5)),.12f,0.f,.06f);
        },ELook::Cut,Q(V::UpVector,Yaw));
    };
    Cube(V(0,-36,18),V(33,33,34),.03);
    Cube(V(1,36,18),V(33,33,34),-.04);
    Cube(V(-2,-30,77),V(30,32,25),.12);
    Pen.Box(V(39,24,46),V(.6,7,48),Coat(Tin,.3f,.6f),Cant(-.13,.1));
    Pen.Rod(V(33,19,94),V(33,39,94),2.,Mix(S.Ink.Wood,Cream,.2),5);
    return Id;
}
// They cut ice by day. At dusk they fill the spare pails, and put these out for
// whoever is still on the road.
static void IceLanterns(FScene& S)
{
    const FSpot Load=S.Spot(-28,-196,1.1);
    const double Big=S.Roll(.92,1.1);
    Icestack(S,S.Spot(-148,-46,.25));
    Icelamp(S,S.Spot(122,-104),21.,34.*Big,S.Ink.Hero[1],false);
    Icelamp(S,S.Spot(76,-34),26.*Big,54.,S.Ink.Hero[1],true);
    Icelamp(S,S.Spot(128,38),19.,30.,S.Ink.Hero[0],false);
    const int Sledge=Sled(S,Load,58.,78.,S.Ink.Hero[S.Round]);
    S.Offer(-118,186,.35);
    S.Offer(-20,216,0.);
    if(!S.Painting)return;
    Chunk(S.Pen(Sledge,Load),V(0,0,56),V(42,27,24),4.5,[&](int Col,int Row)
    {
        return Tone(Blend(Hue(0x7cc6ea),Hue(0xeafaff),Row>=3?.9:.2+.12*(Col*3%5)),.12f,0.f,.06f);
    });
    S.Trodden(40,-50,200,160,.45);
    for(int K=0;K<9;++K)
    {
        const double A=2.4*K,Far=26.+11.*K,X=80.+Far*cos(A)*.8,Y=-40.+Far*sin(A);
        Pebble(S,S.Put(X,Y,0.,3.),V::ZeroVector,S.Toss(5.,9.),0xcfeeff);
    }
    Tool(S,Planted(S.Put(-70,46,.3),86.),ETool::Spade,70.);
    Boots(S.Put(-92,46,.5),S.Ink.Hero[2],S.Ink.Linen);
    S.Prints(S.Spot(330,-40),S.Spot(170,-30),7);
    Strew(S,0,-30,320,20);
}

// A box of black earth under glass. What grows in it has not heard about winter.
static int Coldframe(FScene& S,const FSpot& At,double Half,ECrop Crop)
{
    const int Id=S.Part(EPart::Glass,110);
    S.Dig(Id,At,0,0,36,Half,34);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,0xf0cf9a,.3,.8f),Rail(S.Ink.Hero[(S.Round+1)%3],.6f),Pane=Tone(Hue(0xd8f3ff),.1f,0.f,.08f);
    Plank(Pen,V(36,0,3),V(2.4,Half,17),Wood);
    Plank(Pen,V(-36,0,15),V(2.4,Half,29),Wood);
    for(double Side:{-1.,1.})
    {
        Pen.Box(V(0,Side*Half,3),V(36,2.2,17),Wood);
        Pen.Box(V(-14,Side*Half,24),V(22,2.,9),Wood,Q(V::RightVector,.32));
    }
    Pen.Box(V(0,0,2),V(34,Half-2.,13),Coat(0x4a342e,.95f));
    for(int K=0;K<4;++K)
    {
        const double Y=(K/1.5-1.)*Half;
        Pen.Rod(V(-38,Y,46),V(38,Y,21),1.9,Rail,5);
        if(K==3)break;
        if(K!=1)Pen.Box(V(0,Y+Half/3.,33.6),V(38,Half/3.-2.,.5),Pane,Q(V::RightVector,.32));
        for(double X:{-17.,14.})Plant(S,Pen.Set(V(X,Y+Half/3.+S.Toss(-4.,4.),15)),Crop,.5);
    }
    for(double X:{-38.,0.,38.})Pen.Rod(V(X,-Half,33.5-X*.33),V(X,Half,33.5-X*.33),1.9,Rail,5);
    return Id;
}
// Somebody has to keep an eye on the kale. The bucket has no eyes, but the
// birds do not know that.
static void WinterKale(FScene& S)
{
    const FSpot Post=S.Spot(-66,-40,S.Roll(-.15,.2));
    const double Slip=S.Roll(-8.,-3.);
    const FGuise G{S.Round?EHead::Snow:EHead::Pail,S.Round?EHat::Felt:EHat::Kerchief,S.Ink.Hero[S.Round?0:1],S.Ink.Linen,S.Ink.Hero[2],S.Ink.Hero[S.Round?2:0],152.,82.,Slip,-.1};
    const int Id=Scarecrow(S,Post,G);
    Coldframe(S,S.Spot(96,-150,S.Roll(-.1,.1)),58.,ECrop::Turnip);
    Coldframe(S,S.Spot(-172,-168,.1),58.,ECrop::Kale);
    Basket(S,S.Spot(36,48),26.,42.,EFill::Root,true);
    S.Offer(-96,184,.3);
    S.Offer(0,216,0.);
    if(!S.Painting)return;
    Harvest(S,S.Spot(74,8,.06),3,66.,84.,ECrop::Kale,52.,.95);
    const FPen Pen=S.Pen(Id,Post);
    Bird(Pen.Set(V(4,50,G.Shoulder+4.+Slip*.6),Q(V::UpVector,-.4)),1.,0x2b5fa8,0xffb04a,0xf2c14e);
    Bird(S.Put(44,-84,1.),.9,0xc92f47,0xfff0dc,0xf2c14e,.5);
    Tool(S,Planted(S.Put(-140,50,.4),88.),ETool::Spade,72.);
    S.Bank(S.Spot(-172,-168,.1),0,0,36,58,14,34,Hue(Snowy));
    S.Bank(S.Spot(-66,-40),0,0,12,14,12,42,Hue(Snowy));
    S.Prints(S.Spot(70,64),S.Spot(340,90),10);
    Strew(S,0,-30,320,22);
}

// ---- Blossom Wood.

// Shoes off, please. The petals come down faster than anybody can sweep them.
static void PetalPicnic(FScene& S)
{
    const FSpot Board=S.Spot(16,-34,S.Roll(-.2,.2));
    const FDyes D=S.Ink.Set(S.Round);
    const int Top=Table(S,Board,50.,30.,S.Round?0x8f3f52:0x3b4f8a);
    Parasol(S,S.Spot(-112,-104,.5),150.,240.,.18,{S.Ink.Hero[0],S.Ink.Linen,S.Ink.Hero[1]});
    Basket(S,S.Spot(34,-206,.4),27.,44.,EFill::Apple,true);
    Lamp(S,S.Spot(-204,44,.2),206.,0xffb86a,S.Round>0);
    S.Offer(-90,188,.3);
    S.Offer(30,218,0.);
    if(!S.Painting)return;
    S.Trodden(16,-34,215,180,.6);
    S.Rug(S.Spot(16,-34,.06),132,112,EWeave::Border,D,10,8);
    Spread(S,S.Pen(Top,Board).Set(V(0,0,30.4)),S.Ink.Hero[(S.Round+2)%3]);
    for(int K=0;K<4;++K)
    {
        const double A=Lap*K/4.+.5;
        Pouffe(S.Put(16.+88.*cos(A),-34.+82.*sin(A),A,4.),21.,S.Ink.Hero[K%3],K%2?S.Ink.Trim:S.Ink.Linen);
    }
    Boots(S.Put(172,-20,2.9),0x3565bd,S.Ink.Linen);
    Boots(S.Put(176,-58,3.4),0xd9a45a,S.Ink.Hero[0]);
    Strew(S,0,-30,320,64);
}

// The sea is done and so is the sun. The corner is still only canvas.
static int Easel(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Timber,110);
    S.Dig(Id,At,-8,0,15,46,152);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At),Canvas=Pen.Set(V(8,0,66),Cant(-.12));
    const Coat Wood=Mix(S.Ink.Wood,0xf0cf9a,.35,.75f);
    for(double Side:{-1.,1.})Pen.Rod(V(16,Side*46.,S.Rise(At,16,Side*46.)-10.),V(-8,Side*9.,178),2.3,Wood,5);
    Pen.Rod(V(-64,0,S.Rise(At,-64,0)-10.),V(-9,0,170),2.3,Wood,5);
    Pen.Box(V(9,0,63),V(6,56,2.2),Wood);
    Canvas.Box(V(-2,0,39),V(1.8,53,39),Coat(0xf2e4c8,.9f));
    Skin(Canvas,20,14,false,[](int I,int J){return V(.6,(I/10.-1.)*51.,2.+74.*J/14.);},[&](int,int,int Col,int Row)
    {
        const double U=(Col+.5)/20.,W=(Row+.5)/14.;
        if(U+.85*W<.44+.07*sin(Col*2.1+Row))return Coat(0xfbf0da,.95f);
        const double Sun=FMath::Sqrt(FMath::Square((U-.62)*1.38)+FMath::Square(W-.6));
        const double Hill=.4+.2*FMath::Exp(-FMath::Square((U-.93)/.12));
        if(W<Hill && U>.7)return Tone(Dim(Hue(0x33306e),1.+.12*((Col+Row)%2)),.5f);
        if(W<.4)return Tone(FMath::Abs(U-.62)<.05+.12*(.4-W) && Row%2==0?Hue(0xffc98a):Blend(Hue(0x1f5f9c),Hue(0x46b3c4),W*2.+.12*((Col*3+Row)%3)),.35f);
        if(Sun<.17)return Coat(Sun<.1?0xfff3c0:0xffd070,.5f);
        return Tone(Blend(Hue(0xff8fa0),Hue(0x6d63c8),(W-.4)*1.5+.06*((Col+Row*2)%3)),.5f);
    },ELook::Inlaid);
    return Id;
}
static void Painter(FScene& S)
{
    const FSpot Frame=S.Spot(-78,-34,S.Roll(-.05,.25)),Seat=S.Spot(20,-10),Bag=S.Spot(-60,-206,-.3);
    Easel(S,Frame);
    const int Stool=Stump(S,Seat,18.,42.);
    Parasol(S,S.Spot(-164,-122,.4),136.,238.,.14,S.Ink.Set(S.Round+1));
    Crate(S,S.Spot(12,-112,.3),V(22,29,17),S.Ink.Hero[(S.Round+2)%3],EFill::Wood);
    const int Kit0=Pack(S,Bag,S.Round);
    S.Offer(-92,184,.3);
    S.Offer(40,214,0.);
    if(!S.Painting)return;
    constexpr uint32 Daubs[]={0xf77fa5,0xffd070,0x2f86b6,0x33306e,0x58a83e,0xfff4ea};
    S.Trodden(0,-50,170,150,.7);
    const FPen Palette=S.Pen(Stool,Seat).Set(V(0,0,43.4),Q(V::UpVector,.6));
    FForm({{0,18,13,Coat(0xc98a50,.4f)},{1.6,18,13,Coat(0xd9a064,.35f)},{1.6,0,0,Coat(0xd9a064,.35f)}},2.3).Draw(Palette,14);
    for(int K=0;K<6;++K)
    {
        const double A=.5+.85*K;
        Palette.Ball(V(12.*cos(A),8.4*sin(A),1.6),V(3.,2.6,1.5),Coat(Daubs[K],.25f),6);
        const FPen Pot=S.Put(-18.+15.*(K%3)-6.*(K/3),-74.+13.*(K/3),K);
        FForm({{-2,5,Coat(Cream,.3f)},{8,5.4,Coat(Cream,.3f)},{8,5.6,Coat(Daubs[K],.25f)},{9,5.2,Coat(Daubs[K],.25f)},{8.6,0,Coat(Daubs[K],.25f)}}).Draw(Pot,8);
    }
    // Two that are finished, leaning on the pack to dry.
    const FPen Dry=S.Pen(Kit0,Bag);
    for(int K=0;K<2;++K)
    {
        const FPen Sheet=Dry.Set(V(36.+8.*K,-6.+22.*K,2),Cant(-.26));
        Sheet.Box(V(0,0,28.-4.*K),V(1.4,34,28.-4.*K),Coat(0xf2e4c8,.9f));
        Sheet.Box(V(1.6,0,28.-4.*K),V(.3,31,25.-4.*K),Coat(K?0x58a83e:0x46b3c4,.5f));
        Sheet.Ball(V(1.6,K?10.:-12.,34.-6.*K),V(.8,9,9),Coat(K?0xf77fa5:0xffd070,.5f),8);
    }
    Cup(S.Put(52,-50),V::ZeroVector,5.,S.Ink.Hero[1]);
    Strew(S,0,-30,300,54);
}

// There was going to be a party. Everything is ready, and the lights are on.
static void GarlandTent(FScene& S)
{
    const FSpot Tent=S.Spot(-138,-30,S.Roll(-.08,.1)),First=S.Spot(110,-190),Last=S.Spot(162,46);
    const double H=S.Round?226.:214.;
    const FDyes D=S.Ink.Set(S.Round);
    const int Shell=Pavilion(S,Tent,EShell::Bell,150.,H,D,S.Round?EWeave::Star:EWeave::Bands,true);
    const int A=Pole(S,First,204.,S.Ink.Hero[1]),B=Pole(S,Last,196.,S.Ink.Hero[2]);
    const V Peak=FScene::Out(Tent,V(0,0,H+12.));
    Strand(S,Shell,Peak,A,FScene::Out(First,V(0,0,200)),26.,6,D,true);
    Strand(S,Shell,Peak,B,FScene::Out(Last,V(0,0,192)),26.,6,D,true);
    Bench(S,S.Spot(62,-142,1.3),17.,66.,42.,S.Ink.Hero[(S.Round+1)%3]);
    S.Offer(-114,196,.35);
    S.Offer(-10,220,.1);
    if(!S.Painting)return;
    S.Trodden(50,-40,190,150,.65);
    S.Rug(S.Spot(76,-32,.1),84,66,EWeave::Star,S.Ink.Set(S.Round+1),9,7);
    Pouffe(S.Put(44,-58,.3,4.),23.,D.Main,S.Ink.Trim);
    Pouffe(S.Put(48,6,-.4,4.),24.,D.Edge,S.Ink.Linen);
    Pouffe(S.Put(112,-22,.9,4.),21.,S.Ink.Linen,D.Main);
    Lute(S.Put(38,-124,1.3).Set(V::ZeroVector,Cant(-.22)),0xd9853f);
    Books(S,S.Put(86,-60,.4,4.),2);
    // The door has a wreath over it.
    const FPen Pen=S.Pen(Shell,Tent);
    for(int K=0;K<9;++K)
    {
        // Up one side of the gap and down the other, on the slope of the roof.
        const double W=K/4.-1.,T=.72-.4*FMath::Abs(W),Turn=FMath::Sign(W)*(.04+.52*FMath::Max(0.,1.-T/.7));
        const double Far=150.*(.95*pow(1.-FMath::Max(0.,T-.3)/.7,1.2)+.02)+4.;
        Chip(Pen,V(Far*cos(Turn),Far*sin(Turn),H*T),V(cos(Turn),sin(Turn),.5),9.,9.,10,Coat(K%3?S.Ink.Hero[0]:S.Ink.Linen,.7f),.5,K);
    }
    Strew(S,0,-30,340,60);
}

// The village band is coming at eight. She has started without it.
static void Dancer(FScene& S)
{
    const FSpot Post=S.Spot(-62,-34,S.Roll(-.2,.3)),Seat=S.Spot(-26,-196);
    const FGuise G{S.Round?EHead::Sack:EHead::Wicker,EHat::Crown,S.Ink.Hero[S.Round?2:0],S.Ink.Linen,S.Ink.Hero[1],S.Ink.Hero[S.Round?0:2],156.,84.,S.Roll(17.,24.),.17};
    const int Id=Scarecrow(S,Post,G);
    const int Stool=Stump(S,Seat,20.,40.);
    Crate(S,S.Spot(118,-156,.4),V(25,31,19),S.Ink.Hero[1],EFill::Root);
    Basket(S,S.Spot(-172,-130),28.,46.,EFill::Root,true);
    S.Offer(-96,184,.3);
    S.Offer(10,216,0.);
    if(!S.Painting)return;
    Harvest(S,S.Spot(70,-2,-.08),3,68.,104.,ECrop::Turnip,46.,1.);
    for(double Side:{-1.,1.})for(int K=0;K<2;++K)
        S.Streamer(Id,FScene::Out(Post,V(4,Side*G.Arm,G.Shoulder-6.+Side*G.Droop)),118.-24.*K,11.,S.Ink.Hero[K?1:0],K?S.Ink.Trim:S.Ink.Linen,.3+.12*K,.35-.5*K);
    // A drum, and a lute with nobody to play it.
    const FPen Pen=S.Pen(Stool,Seat).Set(V(0,0,40));
    const Coat Shell(S.Ink.Hero[1],.4f),Skin0(Cream,.8f),Cord0(S.Ink.Trim,.5f);
    FForm({{0,15,Cord0},{2,16.5,Cord0},{2,16,Shell},{18,16,Shell},{18,16.5,Cord0},{20.4,16,Cord0},{20.4,15.4,Skin0},{21,0,Skin0}}).Draw(Pen,14);
    for(double Side:{-1.,1.})Pen.Rod(V(-9,Side*7.,22),V(15,Side*3.,23),.9,Coat(0xf0cf9a,.7f),5);
    Lute(S.Pen(Stool,Seat).Set(V(27,8,0),Cant(-.2)),0xe0975a);
    Bird(S.Put(20,-84,1.3),.85,0xf77fa5,0xfff4ea,0xf2c14e,.4);
    Bird(S.Put(146,-60,2.6),.85,0x3565bd,0xffd9a0,0xf2c14e);
    Strew(S,0,-20,310,50);
}

// Page forty-one, face down. The cat had the other half of the hammock.
static void PetalHammock(FScene& S)
{
    const FSpot Rest=S.Spot(-92,-48,S.Roll(-.14,.14)),Seat=S.Spot(-2,-96);
    const int Bed=Hammock(S,Rest,150.,S.Ink.Set(S.Round),S.Round?EWeave::Checks:EWeave::Star);
    const int Stool=Stump(S,Seat,20.,38.);
    Lamp(S,S.Spot(46,-206,.7),200.,0xffc07a,true);
    Pack(S,S.Spot(-196,-140,.4),S.Round+1);
    S.Offer(4,190,.35);
    S.Offer(80,214,0.);
    if(!S.Painting)return;
    S.Trodden(10,-50,170,150,.6);
    S.Rug(S.Spot(40,-24,.2),70,54,EWeave::Border,S.Ink.Set(S.Round+1),7,5);
    Cat(S.Pen(Bed,Rest).Set(V(2,-14,53),Q(V::UpVector,.9)),S.Round?0x4a4458:0xe8964a,Cream);
    Books(S,S.Pen(Stool,Seat).Set(V(0,0,39)),3);
    const FPen Open=S.Put(34,-30,.5,5.);
    for(double Side:{-1.,1.})Open.Box(V(0,Side*7.6,3),V(10,7.8,.8),Coat(S.Ink.Hero[1],.6f),Cant(0.,Side*.34));
    Cup(S.Put(66,-2),V(0,0,4),5.,S.Ink.Hero[0]);
    Boots(S.Put(-38,34,.5),0x7a4a34,S.Ink.Hero[0]);
    Strew(S,0,-30,310,60);
}

// One hive. The bees sort themselves out by the colour of the door.
static int Hive(FScene& S,const FSpot& At,uint32 Dye,uint32 Door,bool Skep)
{
    const int Id=S.Part(EPart::Prop,110);
    S.Dig(Id,At,0,0,25,27,Skep?90.:104.);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.2,.8f),Gold(Straw,.9f),Shade=Tone(Dim(Hue(Straw),.66),.9f),Pale(Cream,.6f);
    for(int K=0;K<4;++K)
    {
        const double X=K&1?20.:-20.,Y=K&2?22.:-22.;
        Pen.Rod(V(X*1.1,Y*1.1,S.Rise(At,X,Y)-10.),V(X,Y,32),2.6,Wood,5);
    }
    Plank(Pen,V(5,0,34),V(32,30,3),Wood);
    if(Skep)
    {
        Skin(Pen.Set(V(0,0,37)),14,9,true,[](int I,int J)
        {
            const double A=Lap*I/14.,B=Quarter*J/9.,R=J==9?0.:27.*cos(B)+1.4*(J%2);
            return V(R*cos(A),R*sin(A),56.*sin(B));
        },[&](int,int,int,int Row){return Row%2?Gold:Shade;},ELook::Inlaid);
        Pen.Ball(V(0,0,94),V(3.6),Coat(Door,.6f),6);
    }
    else
    {
        for(int K=0;K<3;++K)
        {
            const Tint Side=Dim(Hue(K==1?S.Ink.Linen:Dye),1.-.06*K);
            Chunk(Pen,V(0,0,46.5+18.*K),V(24.-K,26.-K,9.2),1.8,[&](int Col,int Row){return Row==1 || Row==2?Tone(Dim(Side,1.-.02*Col),.6f):Pale;});
        }
        FForm({{91,30,32,Coat(Door,.55f)},{95,30,32,Coat(Door,.55f)},{95,30,32,Tone(Dim(Hue(Door),1.18),.5f)},{107,5,30,Tone(Dim(Hue(Door),1.18),.5f)},{107,0,0,Tone(Dim(Hue(Door),1.18),.5f)}},7.).Draw(Pen,8);
    }
    Chip(Pen,V(Skep?28.:25.6,0,42.5),V(1,0,.1),8.,3.6,8,Coat(Soot,.8f));
    Pen.Box(V(36,0,37.6),V(7,10,.8),Coat(Door,.6f));
    for(int K=0;K<4;++K)Bee(Pen.Set(V(S.Toss(30.,66.),S.Toss(-34.,34.),S.Toss(44.,112.)),Q(V::UpVector,S.Toss(0.,Lap))),V::ZeroVector);
    return Id;
}
// Three households, and the woman who does their books.
static void Beekeeper(FScene& S)
{
    const bool Skep=S.Round>0;
    const FSpot Shelf=S.Spot(24,-196,1.35),Seat=S.Spot(38,-60);
    Hive(S,S.Spot(-150,-150,.25),S.Ink.Hero[0],S.Ink.Hero[1],Skep);
    Hive(S,S.Spot(-172,-52,S.Roll(-.06,.12)),0xffe08a,S.Ink.Hero[2],Skep);
    Hive(S,S.Spot(-148,46,-.18),0x9fd8e0,S.Ink.Hero[0],Skep);
    const int Top=Bench(S,Shelf,20.,62.,58.,S.Ink.Hero[(S.Round+2)%3]);
    const int Stool=Stump(S,Seat,19.,40.);
    S.Offer(-40,190,.4);
    S.Offer(40,214,0.);
    if(!S.Painting)return;
    S.Trodden(-10,-60,190,170,.65);
    const FPen Row=S.Pen(Top,Shelf).Set(V(0,0,58));
    const Coat Honey=Tone(Hue(0xf0a02a),.12f,0.f,.3f),Dark=Tone(Hue(0xb8641a),.12f,0.f,.2f);
    for(int K=0;K<6;++K)
    {
        const Coat Fill=K%3==1?Dark:Honey,Lid(S.Ink.Hero[K%3],.85f);
        FForm({{0,6,Fill},{2,7,Fill},{11,7,Fill},{13,5.4,Fill},{13,8,Lid},{15,6.6,Lid},{17,5.6,Lid},{17.4,0,Lid}}).Draw(Row.Set(V(K%2?5.:-5.,-46.+17.*K,0)),9);
    }
    // Her hat, veil down, and the smoker beside it.
    const FPen Pen=S.Pen(Stool,Seat).Set(V(0,0,41));
    Sunhat(Pen.Set(V(0,0,8)),S.Ink.Hero[1]);
    const Coat Zinc(Tin,.3f,.6f),Hide(0x9a4a34,.7f);
    const FPen Smoker=S.Put(70,-92,.8);
    FForm({{0,8,Zinc},{16,8,Zinc},{24,4.4,Zinc},{31,2.4,Zinc},{31,0,Zinc}}).Draw(Smoker,10);
    Smoker.Box(V(-12,0,10),V(3.4,7,9),Hide,Cant(-.12));
    // Rows of something for them to work on.
    Harvest(S,S.Spot(128,-28,.05),2,58.,92.,ECrop::Iris,34.,.8,.1);
    for(int K=0;K<4;++K)Bee(S.Put(S.Toss(70.,160.),S.Toss(-90.,60.),S.Toss(0.,Lap),S.Toss(44.,86.)),V::ZeroVector);
    Strew(S,0,-30,310,48);
}

// ---- Maple Vale.

// A pumpkin that was left to grow until somebody could move in.
static int Lodge(FScene& S,const FSpot& At,bool Lit)
{
    const int Id=S.Part(EPart::Prop,170);
    S.Dig(Id,At,0,0,58,58,96);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At),Shell=Pen.Set(V(0,0,-8));
    const Coat Frame(0x5a3a30,.8f),Pane=Tone(Hue(0xffd27a),.4f,0.f,Lit?.95f:.18f),Bright=Tone(Hue(0xffe9b0),.4f,0.f,Lit?1.1f:.2f);
    const Coat Iron(0x5b5566,.5f,.4f),Flue(Soot,.95f);
    const FRind Rind(78.,116.,10,.11,-50.);
    static constexpr double Rises[]={-50.,-28.,-8.,12.,32.,50.,70.};
    Husk(Shell,Rind,30,7,[](int I,int J){return V2(Lap*I/30.,Rises[J]);},[](int,int){return false;},
        [&](double A,double Rise){return Peel(Rind,A,Rise,0xf28a2c,0xcf5a1e,0x5c7a35,.35);});
    Stem(Shell,78.,116.,0x5c7a35,4,7);
    // The door nests between two lobes. A deep round frame holds it clear of both, and
    // its boards stand upright.
    const Q Outward(V::RightVector,Quarter);    // turns a loft to look along +X
    const FPen Door=Pen.Set(V(82,0,33),Q(V::RightVector,.08));
    FForm({{-20,30,27,Frame},{-.5,30.4,27.4,Frame},{1.8,28.4,25.4,Frame},{1,25,22,Frame},{-5,24.4,21.4,Frame}}).Draw(Door.Set(V::ZeroVector,Outward),16);
    Skin(Door,5,1,false,[](int I,int J)
    {
        const double U=.4*I-1.;
        return V(-3.4,25.4*U,(J?28.6:-28.6)*FMath::Sqrt(FMath::Max(0.,1.-U*U)));
    },[&](int,int J,int Col,int){return Tone(Dim(Hue(S.Ink.Hero[0]),(Col%2?1.05:.9)*(J?1.05:.9)),.5f);},ELook::Inlaid);
    FForm({{-1,9.4,Frame},{1.6,7.4,Frame},{1.6,7.4,Pane},{2.4,0,Bright}}).Draw(Door.Set(V(-3.4,0,10),Outward),10);
    Pip(Door,V(-3.3,13,-5),V(1,0,0),2.5,2.5,2.2,Coat(Brass,.3f,.6f));
    for(double Side:{-1.,1.})
    {
        // A window sits on the back of a lobe, where the rind is at its fullest.
        const double A=Side*.3*UE_DOUBLE_PI;
        const FPen Port=Shell.Set(Rind.Spot(A,14.),Q(V::UpVector,A)*Q(V::RightVector,Quarter-.12));
        FForm({{-8,14.6,Frame},{1,14.2,Frame},{2,11.4,Frame},{2,11.4,Pane},{3,0,Bright}}).Draw(Port,12);
        Cord(Port,FWay{V(-12.4,0,3.1),V(12.4,0,3.1)},1.1,Frame,1,4);
    }
    // The stovepipe, with a collar and a mouth full of soot.
    auto Pipe=[](double Up,double Round,double Lean,Coat Paint){return FHoop(Up,Round,Round,Paint,0.,Lean,Lean);};
    FForm({Pipe(88.,6.6,-22.,Iron),Pipe(133.,6.2,-24.,Iron),Pipe(133.,6.2,-24.,Iron),Pipe(132.6,9.2,-24.,Iron),Pipe(132.6,9.2,-24.,Iron),Pipe(137.4,9.3,-24.,Iron),
        Pipe(138.8,7.8,-24.,Iron),Pipe(138.8,7.8,-24.,Flue),Pipe(131.,0.,-24.,Flue)}).Draw(Pen,9);
    Plank(Pen,V(78,0,S.Rise(At,78,0)+2.),V(11,22,5),Mix(S.Ink.Wood,Cream,.2,.85f));
    if(Lit)S.Kit.Kindle(Id,Pen.At(V(86,0,50)),17.,0xffb050);
    return Id;
}
// All this is his. He would like you to know that he has counted it.
static void PumpkinKing(FScene& S)
{
    const FSpot Post=S.Spot(-24,-20,S.Roll(-.1,.25));
    const FGuise G{EHead::Pumpkin,S.Round?EHat::Crown:EHat::Top,S.Ink.Hero[1],S.Ink.Hero[2],S.Ink.Trim,S.Round?0xd98a32u:0x3b2a44u,158.,82.,S.Roll(2.,8.),-.06};
    Scarecrow(S,Post,G);
    Lodge(S,S.Spot(-186,-96,.42),S.Round>0);
    Barrow(S,S.Spot(74,-178,.7),S.Ink.Hero[0],EFill::Gourd);
    Basket(S,S.Spot(-196,46),27.,44.,EFill::Apple,true);
    S.Offer(-92,196,.35);
    S.Offer(20,218,0.);
    if(!S.Painting)return;
    Harvest(S,S.Spot(92,4,.06),3,70.,104.,ECrop::Pumpkin,68.,1.,.2);
    for(int K=0;K<4;++K)Plant(S,S.Put(-88.+16.*K,-196.+18.*(K%2),K,-2.),ECrop::Pumpkin,.62+.14*K);
    S.Prints(S.Spot(-96,-60),S.Spot(20,46),6);
    Bird(S.Put(-60,92,-.4),1.05,0x3b2f45,0x5a4a60,0xe0a040,.45);
    Bird(S.Put(-24,112,-1.6),1.,0x3b2f45,0x5a4a60,0xe0a040);
    Strew(S,0,-20,330,56);
}

// Apples in at the top, quiet afternoons out at the bottom.
static int Press(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Timber,180);
    S.Dig(Id,At,0,0,38,42,104);
    S.Dig(Id,At,0,0,8,60,172);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Oak=Mix(S.Ink.Wood,Cream,.1,.8f),Pale=Mix(S.Ink.Wood,0xf0cf9a,.5,.75f),Iron(0x5b5566,.4f,.6f),Paint0(S.Ink.Hero[0],.55f);
    const Coat Juice=Tone(Hue(0xf0a02a),.1f,0.f,.12f);
    for(double Side:{-1.,1.})
    {
        Pen.Box(V(0,Side*54.,(S.Rise(At,0,Side*54.)-16.+168.)*.5),V(7,6,(168.-S.Rise(At,0,Side*54.)+16.)*.5),Oak);
        Pen.Box(V(0,Side*54.,8),V(34,7,7),Oak);
        Pen.Rod(V(28,Side*54.,12),V(4,Side*54.,58),2.6,Oak,5);
    }
    Plank(Pen,V(0,0,162),V(10,68,10),Paint0);
    FForm({{34,36,Oak},{46,42,Oak},{53,43,Oak},{53,39,Pale},{49,36,Juice},{49,0,Juice}}).Draw(Pen,16);
    Skin(Pen,18,3,true,[](int I,int J)
    {
        const double A=Lap*I/18.,R=J==1?31.5:30.;
        return V(R*cos(A),R*sin(A),50.+18.*J);
    },[&](int,int,int Col,int Row){return Col%2?Pale:Row==1?Iron:Oak;},ELook::Inlaid);
    Heap(S,Pen.Set(V(0,0,97)),25.,EFill::Apple);
    Pen.Rod(V(0,0,108),V(0,0,114),20.,Oak,12);
    Pen.Rod(V(0,0,112),V(0,0,200),4.4,Iron,8);
    for(int K=0;K<6;++K)Pen.Ring(V(0,0,118.+13.*K),4.9,.9,Iron,Q(V::ForwardVector,.16),8,3);
    Pen.Rod(V(-46,-14,196),V(46,14,196),2.7,Pale,6);
    for(double Side:{-1.,1.})Pen.Ball(V(Side*46.,Side*14.,196),V(4.6),Paint0,6);
    Pen.Box(V(46,0,44),V(12,5,2),Pale,Q(V::RightVector,.2));
    Limb(Pen,5,5,FWay{V(56,0,42),V(62,0,34),V(64,0,14)},[](double T){return 2.3-.8*T;},[&](double){return Juice;});
    FForm({{-4,13,Pale},{20,16,Pale},{20,16.4,Iron},{23,16.6,Iron},{23,14.6,Oak},{14,13.8,Juice},{14,0,Juice}}).Draw(Pen.Set(V(65,0,S.Rise(At,65,0))),13);
    return Id;
}
static void CiderPress(FScene& S)
{
    const FSpot Works=S.Spot(-84,-34,S.Roll(-.05,.2)),Cellar=S.Spot(-190,-156),Pile=S.Spot(48,-186,.35);
    Press(S,Works);
    Barrel(S,S.Spot(-196,-72),29.,76.,S.Ink.Wood);
    Barrel(S,Cellar,27.,70.,S.Ink.Hero[S.Round]);
    const int Low=Crate(S,Pile,V(27,34,20),S.Ink.Wood,EFill::Apple);
    Crate(S,Pile,V(23,28,17),S.Ink.Hero[(S.Round+1)%3],EFill::Apple,Low,40.);
    Stump(S,S.Spot(98,-46),20.,40.);
    S.Offer(-96,190,.35);
    S.Offer(20,216,0.);
    if(!S.Painting)return;
    S.Trodden(0,-60,205,160,.95);
    for(int K=0;K<3;++K)Cup(S.Put(112.-20.*K,8.-9.*K,K),V::ZeroVector,5.4,S.Ink.Hero[K]);
    for(int K=0;K<9;++K)
    {
        const FPen Fallen=S.Put(8.+S.Toss(-70.,60.),-108.+S.Toss(-34.,30.),0.,3.);
        const Coat Red=Mix(0xd8342f,0xf2b33a,S.Toss(0.,1.),.35f);
        Fruit(Fallen,V::ZeroVector,4.8,Red,0x5a3a1e,.82);
    }
    Tool(S,S.Put(-160,-70).Set(V::ZeroVector,Cant(-.2)),ETool::Broom,100.);
    Boots(S.Put(-24,42,.7),0x7a4a34,S.Ink.Hero[0]);
    Bird(S.Put(26,-120,1.9),.9,0xc2452f,0xf7d9a0,0xe0a040,.5);
    Strew(S,0,-30,320,50);
}

// Raked up all morning, and slept in all afternoon.
static int Leafpile(FScene& S,const FSpot& At,double R,double Tall)
{
    const int Id=S.Part(EPart::Prop,110);
    S.Dig(Id,At,0,0,R*.66,R*.76,Tall*.74);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    auto Hill=[&](double A,double T)
    {
        const double Far=R*(1.-T)*(1.+.08*sin(3.*A)+.05*sin(7.*A+4.*T)),X=Far*.92*cos(A),Y=Far*1.06*sin(A);
        return V(X,Y,FMath::Lerp(S.Rise(At,X,Y)-5.,Tall,1.-FMath::Square(1.-T))+3.*sin(5.*A+9.*T)*T*(1.-T)*4.);
    };
    Skin(Pen,20,6,true,[&](int I,int J){return Hill(Lap*I/20.,J/6.);},[&](int,int,int Col,int Row)
    {
        constexpr uint32 Fall[]={0xb8382a,0xe06a2a,0xf0a03a,0xc9482a,0xe88a30};
        return Tone(Dim(Hue(Fall[(Col*3+Row*7+Col*Row)%5]),.8+.05*Row),.9f);
    },ELook::Cut);
    for(int K=0;K<34;++K)
    {
        const double A=2.4*K,T=.06+.88*FMath::Square((K+.5)/34.);
        Chip(Pen,Hill(A,T)+V(0,0,2.5),V(.6*cos(A),.6*sin(A),1.),9.5,8.5,10,Mix(0xd8432a,0xf7c04a,S.Toss(0.,1.),.85f),.48,A*2.);
    }
    return Id;
}
static void LeafHeap(FScene& S)
{
    const FSpot Bed=S.Spot(-92,-50,S.Roll(.05,.4)),Seat=S.Spot(56,-154);
    const double R=S.Roll(104.,118.),Tall=64.;
    const int Pile=Leafpile(S,Bed,R,Tall);
    Barrow(S,S.Spot(-20,-226,1.1),S.Ink.Hero[S.Round],EFill::Leaf);
    const int Block=Stump(S,Seat,21.,42.);
    Basket(S,S.Spot(110,-62),25.,40.,EFill::Nut,true);
    S.Offer(-76,196,.35);
    S.Offer(20,216,0.);
    if(!S.Painting)return;
    const FPen Pen=S.Pen(Pile,Bed);
    // Two boots, toes up. The rest of him is in there somewhere.
    Boots(Pen.Set(V(R*.92,14,S.Rise(Bed,R*.92,14)+9.),Q(V::RightVector,-Quarter+.15)),0x7a4a34,S.Ink.Hero[0]);
    Sunhat(Pen.Set(V(-8,-22,Tall-6.),Cant(.12,-.2)),S.Ink.Hero[2]);
    Cat(Pen.Set(V(18,30,Tall-14.),Q(V::UpVector,.7)*Cant(.12,.2)),S.Round?0xf2e4d0:0x5a4a58,S.Round?0xe8964a:Cream);
    Tool(S,S.Pen(Block,Seat).Set(V(-24,-6,0),Q(V::UpVector,.2)*Cant(.17)),ETool::Rake,132.);
    S.Trodden(60,-30,150,140,.5);
    Cup(S.Pen(Block,Seat),V(4,5,43),5.,S.Ink.Hero[1]);
    Strew(S,-10,-30,330,84);
}

// Chestnuts, a blanket, and a sheet between you and whatever the sky is planning.
static void ChestnutFire(FScene& S)
{
    const bool Late=S.Round>0;
    const FSpot Roof=S.Spot(-150,-36,S.Roll(-.06,.12)),Fire=S.Spot(66,-36);
    Leanto(S,Roof,78.,112.,158.,S.Ink.Set(S.Round),Late?EWeave::Checks:EWeave::Border);
    Hearth(S,Fire,!Late,Late?ECook::None:ECook::Pan);
    Log(S,S.Spot(66,-160,1.45),64.,17.,S.Round);
    Sacks(S,S.Spot(-28,-184,-.4),S.Ink.Linen,EFill::Nut);
    Pack(S,S.Spot(-96,-128,.2),S.Round+2);
    S.Offer(-96,196,.3);
    S.Offer(10,216,0.);
    if(!S.Painting)return;
    S.Trodden(30,-50,190,150,.8);
    Bedding(S.Put(-128,-2,Quarter+.06,4.),S.Ink.Hero[(S.Round+1)%3],S.Ink.Trim,S.Ink.Linen);
    if(Late)Cat(S.Put(-124,26,.8,20.),0xe8964a,Cream);
    Boots(S.Put(-44,24,.3),0x7a4a34,S.Ink.Hero[2]);
    for(int K=0;K<11;++K)
    {
        const FPen Fallen=S.Put(92.+S.Toss(-20.,34.),20.+S.Toss(-26.,26.),0.,2.);
        const Coat Husked=Mix(0x6b3324,0xa86238,S.Toss(0.,1.),.35f);
        Fruit(Fallen,V::ZeroVector,3.5,Husked,0xd8a878,1.02);
    }
    Lute(S.Put(104,-134,1.45).Set(V::ZeroVector,Cant(-.24)),0xc9753a);
    Strew(S,0,-20,330,64);
}

// Enough wood for the winter, says the woodcutter, who said so last year.
static void WoodcuttersTipi(FScene& S)
{
    const bool Night=S.Round>0;
    const FSpot Tent=S.Spot(-140,-26,S.Roll(-.08,.12)),Chop=S.Spot(118,40);
    Pavilion(S,Tent,EShell::Tipi,138.,262.,S.Ink.Set(S.Round),Night?EWeave::Checks:EWeave::Border,Night);
    Woodpile(S,S.Spot(-38,-222,Quarter-.12),92.,4);
    Hearth(S,S.Spot(78,-74),!Night,ECook::Crane);
    const int Block=Stump(S,Chop,25.,40.);
    Basket(S,S.Spot(148,-178),28.,42.,EFill::Wood);
    S.Offer(-116,190,.35);
    S.Offer(-10,218,0.);
    if(!S.Painting)return;
    S.Trodden(50,-40,200,155,.8);
    Hewn(S,S.Pen(Block,Chop),40.,2.4);
    S.Litter(18,118,40,62,0xf0cf9a,0xd9a86a,6.,5);
    for(int K=0;K<5;++K)
    {
        const double A=1.3*K;
        S.Put(118.+44.*cos(A),6.+22.*sin(A),A).Rod(V(-15,0,4),V(15,0,5),5.6,Mix(S.Ink.Wood,0xf0cf9a,.35+.4*(K%2),.9f),5);
    }
    Boots(S.Put(6,-78,.4),0x7a4a34,S.Ink.Hero[1]);
    Strew(S,0,-20,340,56);
}

// Take what you need and leave what you can. Nobody has ever been caught not
// paying, because nobody has ever looked.
static int Stall(FScene& S,const FSpot& At,const FDyes& D)
{
    const int Counter=S.Part(EPart::Timber,160);
    S.Dig(Counter,At,0,0,27,96,86);
    for(double Side:{-1.,1.})S.Dig(Counter,At,-34,Side*98.,5,5,212);
    const int Awning=S.Part(EPart::Prop,110,Counter);
    const Q Pitch(V::RightVector,.24);
    S.Hold(Awning,At,V(6,0,204),V(64,112,4),Pitch);
    if(!S.Painting)return Counter;
    const FPen Pen=S.Pen(Counter,At),Roof=S.Pen(Awning,At).Set(V(6,0,204),Pitch);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.15,.8f);
    for(int K=0;K<7;++K)
        Plank(Pen,V(24,-81.+27.*K,38.),V(2.6,12.8,46.),Tone(Dim(Hue(K%2?D.Main:S.Ink.Linen),.96),.7f));
    for(double Side:{-1.,1.})
    {
        Plank(Pen,V(0,Side*93.,38),V(25,2.6,46),Coat(D.Edge,.7f));
        Pen.Rod(V(-34,Side*98.,S.Rise(At,-34,Side*98.)-14.),V(-34,Side*98.,214),3.8,Wood,6);
        Pen.Rod(V(-34,Side*98.,150),V(50,Side*104.,194),2.4,Wood,5);
    }
    Plank(Pen,V(1,0,84),V(32,101,3.4),Wood);
    // The awning sags between its poles. Only its scallops move.
    auto Sheet=[](double U,double W){return V(64.*U,113.*W,3.-9.*(1.-W*W)*(.4+.6*(1.-U*U)));};
    Skin(Roof,4,12,false,[&](int I,int J){return Sheet(I/2.-1.,J/6.-1.);},[&](int,int,int Col,int Row)
    {
        return Tone(Dim(Hue(Row%2?D.Band:D.Main),.94+.04*Col),.85f);
    },ELook::Inlaid);
    const FPen Edge{S.Kit.Ribbon(Awning),Roof.Foot,Roof.Pose};
    Skin(Edge,24,1,false,[&](int I,int J){return Sheet(1.,I/12.-1.)+V(J?3.:0.,0,J?(I%2?-22.:-12.):0.);},[&](int I,int J,int,int)
    {
        return Loose(Hue(I/2%2?D.Band:D.Main),.28*J);
    });
    // Today: gourds, apples and two sorts of preserve.
    const FPen Goods=Pen.Set(V(0,0,87.6));
    Gourd(Goods.Set(V(2,-72,0)),17.,23.,7,0xf08428,0xcf5a1e,0x66803a);
    Gourd(Goods.Set(V(-8,-42,0),Q(V::UpVector,1.)),12.,20.,6,0xf3d27a,0xd9a63e,0x66803a);
    Gourd(Goods.Set(V(14,-46,0),Q(V::UpVector,2.)),9.,11.,6,0x7fa84a,0xe9e0a8,0x66803a);
    const Coat Cane(S.Ink.Dry,.85f),Glass(Tin,.15f,.2f),Coin(Brass,.25f,.7f);
    FForm({{0,14,Cane},{9,19,Cane},{9,19.6,Wood},{11,19.6,Wood},{10,17,Cane}}).Draw(Goods.Set(V(1,-8,0)),12);
    Heap(S,Goods.Set(V(1,-8,8)),17.,EFill::Apple);
    for(int K=0;K<4;++K)
    {
        const Coat Jam=Tone(Hue(K%2?0xb8242f:0xf0a02a),.12f,0.f,.16f),Lid(S.Ink.Hero[K%3],.85f);
        FForm({{0,6,Jam},{2,7,Jam},{12,7,Jam},{14,5.4,Jam},{14,8,Lid},{17,5.8,Lid},{17.4,0,Lid}}).Draw(Goods.Set(V(K%2?12.:-6.,22.+9.*K,0)),9);
    }
    FForm({{0,8,Glass},{14,9,Glass},{20,6,Glass},{20,6.6,Coat(D.Edge,.5f)},{23,6.4,Coat(D.Edge,.5f)},{23,0,Coat(D.Edge,.5f)}}).Draw(Goods.Set(V(8,76,0)),10);
    for(int K=0;K<5;++K)Goods.Set(V(25.-3.*K,64.+4.*K,.8+.4*(K%2))).Rod(V::ZeroVector,V(0,0,1.2),3.,Coin,8);
    // The sign is a picture, for those who cannot read.
    const FPen Sign=Pen.Set(V(28,0,44),Cant(-.04));
    Sign.Box(V::ZeroVector,V(1.4,30,21),Mix(S.Ink.Wood,0xf0cf9a,.55,.8f));
    Chip(Sign,V(1.6,0,-3),V(1,0,0),17.,13.5,22,Coat(0xf08428,.6f));
    Chip(Sign,V(2,0,-3),V(1,0,0),6.,13.5,16,Coat(0xd9651e,.6f));
    Sign.Box(V(2,2,13),V(.8,2,4),Coat(0x66803a,.7f),Cant(0.,.3));
    return Counter;
}
static void HonestyStall(FScene& S)
{
    Stall(S,S.Spot(-96,-46,S.Roll(-.06,.14)),S.Ink.Set(S.Round?0:2));
    const FSpot Pile=S.Spot(76,-172,.4);
    Crate(S,Pile,V(28,35,20),S.Ink.Wood,EFill::Gourd);
    Basket(S,S.Spot(16,-212),30.,48.,EFill::Apple);
    Barrow(S,S.Spot(144,-66,2.6),S.Ink.Hero[(S.Round+1)%3],EFill::Gourd);
    S.Offer(-100,194,.3);
    S.Offer(20,216,0.);
    if(!S.Painting)return;
    S.Trodden(10,-50,205,160,.9);
    for(int K=0;K<5;++K)
    {
        const double Size=S.Toss(.55,1.05);
        Gourd(S.Put(-14.+20.*K,28.+13.*(K%2)-6.*K,K*1.3,-3.),24.*Size,34.*Size,7,K%3==1?0xf3d27a:0xf28428,K%3==1?0xd9a63e:0xd4601e,0x66803a);
    }
    S.Prints(S.Spot(330,20),S.Spot(30,-20),10);
    Bird(S.Put(74,-112,1.),.95,0xc2452f,0xf7d9a0,0xe0a040,.5);
    Strew(S,0,-30,330,52);
}

// ---- Saffron Dunes.

// Four poles and a sail between them, higher at the front. The sail stays up
// while the poles do.
static int Shade(FScene& S,const FSpot& At,double X,double Y,double H,const FDyes& D,EWeave Weave)
{
    const int Frame=S.Part(EPart::Timber,160);
    const double Fall=H*.16;
    for(int K=0;K<4;++K)S.Dig(Frame,At,K&1?X:-X,K&2?Y:-Y,5,5,K&1?H:H-Fall);
    const int Cloth=S.Part(EPart::Prop,110,Frame);
    S.Hold(Cloth,At,V(0,0,H-Fall*.5-9.),V(X+12.,Y+12.,4),Q(V::RightVector,-atan2(Fall,2.*X)));
    if(!S.Painting)return Frame;
    const FPen Pen=S.Pen(Frame,At),Sail=S.Pen(Cloth,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.15,.8f),Gay(D.Edge,.85f);
    auto Sheet=[&](double U,double W)
    {
        const double SlackX=1.-U*U,SlackY=1.-W*W;
        return V(U*(X+20.-15.*SlackY),W*(Y+20.-15.*SlackX),H-Fall*.5+Fall*.58*U-20.*SlackX*SlackY-6.*(SlackX+SlackY));
    };
    Skin(Sail,10,8,false,[&](int I,int J){return Sheet(I/5.-1.,J/4.-1.);},[&](int,int,int Col,int Row)
    {
        return Tone(Dim(Woven(Weave,D,Col,Row,10,8),.94+.03*((Col+Row*3)%4)),.85f);
    },ELook::Inlaid);
    const FPen Fringe{S.Kit.Ribbon(Cloth),Sail.Foot,Sail.Pose};
    Skin(Fringe,20,1,false,[&](int I,int J){return Sheet(1.,I/10.-1.)+V(J?2.:0.,0,J?(I%2?-20.:-9.):0.);},[&](int I,int J,int,int)
    {
        return Loose(Hue(I/2%2?D.Band:D.Edge),.3*J);
    });
    for(int K=0;K<4;++K)
    {
        const double SideX=K&1?1.:-1.,SideY=K&2?1.:-1.,Top=K&1?H:H-Fall;
        const V Head(SideX*X,SideY*Y,Top+3.),Peg(SideX*(X+58.),SideY*(Y+38.),S.Rise(At,SideX*(X+58.),SideY*(Y+38.)));
        Pen.Rod(V(SideX*X,SideY*Y,S.Rise(At,SideX*X,SideY*Y)-16.),Head+V(0,0,9),3.7,Wood,6);
        Pen.Ball(Head+V(0,0,11),V(5.),Coat(S.Ink.Trim,.35f,.35f),6);
        Cord(Pen,FWay{Head,(Head+Peg)*.5-V(0,0,6),Peg+V(0,0,5)},1.,Coat(Hemp,.9f),4);
        Pen.Rod(Peg-V(0,0,8),Peg+V(SideX*4.,SideY*3.,9),1.9,Wood,4);
        Spray(S,Sail,Sheet(SideX,SideY)-V(0,0,3),V(0,0,-1),6,19.,.2,1.4,Gay,Gay);
    }
    return Frame;
}
// A camel saddle on its trestle, with the good blanket still on it.
static int Saddle(FScene& S,const FSpot& At,const FDyes& D)
{
    const int Id=S.Part(EPart::Prop,100);
    S.Dig(Id,At,0,0,33,25,64);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.1,.8f),Hide(0x8a4a34,.55f),Gay(D.Edge,.85f);
    for(double Side:{-1.,1.})
    {
        for(double X:{-27.,27.})Pen.Rod(V(X*1.12,Side*23.,S.Rise(At,X,Side*23.)-8.),V(X,0,50),2.6,Wood,5);
        Limb(Pen,8,6,FWay{V(Side*20.,-17,52),V(Side*23.,-10,72),V(Side*24.,0,79),V(Side*23.,10,72),V(Side*20.,17,52)},[](double){return 3.6;},[&](double){return Hide;});
    }
    Skin(Pen,10,6,false,[](int I,int J)
    {
        const double T=I/5.-1.;
        return V((J/3.-1.)*33.,-28.*sin(1.45*T),58.-38.*pow(FMath::Abs(T),1.9)+1.6*sin(J*2.1+3.*T));
    },[&](int,int,int Col,int Row){return Tone(Woven(EWeave::Star,D,Row,Col,6,10),.92f);},ELook::Inlaid);
    Chunk(Pen,V(0,0,62),V(16,14,5),3.,[&](int,int){return Hide;});
    for(double Side:{-1.,1.})for(int K=-1;K<=1;++K)Spray(S,Pen,V(K*24.,Side*28.,21),V(0,Side*.2,-1),5,13.,.22,1.2,Gay,Gay);
    return Id;
}
// They will move on when it is cooler. They have been saying so since Tuesday.
static void CaravanShade(FScene& S)
{
    const FDyes D=S.Ink.Set(S.Round);
    const FSpot Roof=S.Spot(-112,-40,S.Roll(-.08,.12));
    Shade(S,Roof,84.,112.,206.,D,S.Round?EWeave::Star:EWeave::Bands);
    Jar(S,S.Spot(64,-168),23.,66.,S.Ink.Hero[0],S.Ink.Linen);
    Jar(S,S.Spot(110,-140),16.,44.,S.Ink.Hero[(S.Round+1)%3],S.Ink.Trim);
    Saddle(S,S.Spot(112,-20,.5),S.Ink.Set(S.Round+1));
    S.Offer(-30,196,.35);
    S.Offer(50,216,0.);
    if(!S.Painting)return;
    S.Trodden(0,-50,215,165,.55);
    S.Rug(S.Spot(-122,-52,.04),74,96,EWeave::Star,S.Ink.Set(S.Round+1),8,10);
    S.Rug(S.Spot(-34,-20,.22),62,48,EWeave::Border,S.Ink.Set(S.Round+2),8,6,14.);
    Spread(S,S.Put(-104,-46,.2,4.6),S.Ink.Hero[1]);
    Pouffe(S.Put(-150,-100,.3,4.),25.,S.Ink.Hero[2],S.Ink.Trim);
    Pouffe(S.Put(-156,8,.6,4.),25.,S.Ink.Hero[0],S.Ink.Linen);
    Pouffe(S.Put(-62,-108,.2,4.),23.,S.Ink.Trim,S.Ink.Hero[1]);
    Lute(S.Put(-89,8,0.,9.5).Set(V::ZeroVector,Cant(-1.48)),0xe0a04a);      // its neck is on the cushion
    Boots(S.Put(6,-44,2.8),0xb8683f,S.Ink.Hero[2]);
    S.Prints(S.Spot(70,30),S.Spot(340,60),9);
    Strew(S,0,-20,320,24);
}

// The spout came up in a sandstorm. Nobody has found the bottom yet.
static int Teapot(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Masonry,240);
    S.Dig(Id,At,0,0,64,64,52);
    S.Hold(Id,At,V(98,0,60),V(12,12,60),Cant(.55));
    S.Dig(Id,At,-116,0,14,8,66);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Gold(0xf0b04a,.28f,.55f),Glaze(S.Ink.Hero[0],.2f,.1f),Milk(S.Ink.Linen,.3f),Gem=Tone(Hue(S.Ink.Hero[2]),.12f,0.f,.12f);
    const FForm Body({{-26,92,Glaze},{4,88,Glaze},{4,88,Gold},{12,85,Gold},{12,85,Milk},{26,77,Milk},{26,77,Gold},{31,73,Gold},{31,73,Glaze},{45,52,Glaze},{45,52,Gold},{53,47,Gold},{53,43,Gold},
        {56,41,Glaze},{66,26,Glaze},{70,13,Gold},{74,8,Gold}});
    Body.Draw(Pen,22);
    Pen.Ball(V(0,0,84),V(11,11,12),Gold,10);
    for(int K=0;K<9;++K)
    {
        const double A=Lap*(K+.5)/9.;
        const V Out(cos(A),sin(A),.7);
        Chip(Pen,Body(A,19.)+Out,Out,7.,9.,4,Gem,1.,0.);
    }
    Limb(Pen,12,10,FWay{V(58,0,-8),V(84,0,28),V(108,0,74),V(120,0,108),V(146,0,124)},[](double T){return 21.-10.*T;},[&](double T){return T>.9?Gold:T>.3 && T<.4?Gold:Glaze;});
    Limb(Pen,12,8,FWay{V(-66,0,8),V(-88,0,56),V(-114,0,62),V(-130,0,34),V(-122,0,-20)},[](double){return 9.;},[&](double T){return T>.42 && T<.58?Milk:Gold;});
    return Id;
}
// A sieve on legs. What it has caught so far would fit in a cup.
static int Sieve(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Timber,110);
    S.Dig(Id,At,0,0,27,40,72);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At),Tray=Pen.Set(V(0,0,70),Cant(.2));
    const Coat Wood=Mix(S.Ink.Wood,Cream,.2,.8f),Net(Tin,.4f,.4f);
    for(int K=0;K<4;++K)
    {
        const double X=K&1?22.:-22.,Y=K&2?36.:-36.;
        Pen.Rod(V(X*1.3,Y,S.Rise(At,X*1.3,Y)-10.),V(X,Y,70.-X*.2),2.5,Wood,5);
    }
    for(double Side:{-1.,1.})
    {
        Plank(Tray,V(Side*29.,0,3),V(2.2,43,7),Wood);
        Plank(Tray,V(0,Side*42.,3),V(29,2.2,7),Wood);
    }
    for(int K=-3;K<=3;++K)Tray.Rod(V(-28,K*11.,0),V(28,K*11.,0),.7,Net,3);
    for(int K=-1;K<=1;++K)Tray.Rod(V(K*13.,-41,0),V(K*13.,41,0),.7,Net,3);
    Tray.Ball(V(10,12,3),V(4,4,3),Coat(Brass,.25f,.7f),6);
    Tray.Ball(V(-6,-17,3),V(6,3,3),Coat(S.Ink.Hero[0],.2f),6);
    const FPen Sand=Pen.Set(V(0,0,S.Rise(At,0,0)-4.));
    FForm({{0,46,Tone(S.Soil,.95f)},{12,26,Tone(Dim(S.Soil,1.1),.95f)},{22,7,Tone(Dim(S.Soil,1.16),.95f)},{23,0,Tone(Dim(S.Soil,1.16),.95f)}}).Draw(Sand,12);
    return Id;
}
static void TreasureDig(FScene& S)
{
    const FSpot Pot=S.Spot(-96,-56,S.Roll(.3,.62));
    Teapot(S,Pot);
    Sieve(S,S.Spot(94,-166,.5));
    Barrow(S,S.Spot(104,-34,2.5),S.Ink.Hero[(S.Round+1)%3],EFill::Salt);
    Parasol(S,S.Spot(-22,-226,.5),118.,214.,.16,S.Ink.Set(S.Round));
    S.Offer(-96,196,.35);
    S.Offer(10,218,0.);
    if(!S.Painting)return;
    const Coat Twine(S.Ink.Linen,.9f),Stake=Mix(S.Ink.Wood,Cream,.3,.8f);
    S.Trodden(-20,-60,215,160,.75);
    S.Bank(Pot,-10,-20,60,72,15,64,Dim(S.Soil,1.08));
    S.Bank(S.Spot(-216,-172),0,0,12,16,46,66,Dim(S.Soil,1.1));
    S.Bank(S.Spot(-236,-32),0,0,10,14,34,56,Dim(S.Soil,1.06));
    // A string square round the find, by the book.
    V Last=V::ZeroVector;
    const FPen Plan=S.Plan(S.Carpet);
    for(int K=0;K<=4;++K)
    {
        const V Foot=S.Spot(K==1 || K==2?42.:-236.,K==2 || K==3?84.:-150.).P;
        if(K<4)Plan.Rod(Foot-V(0,0,8),Foot+V(0,0,24),2.,Stake,5);
        if(K)Cord(Plan,FWay{Last,(Last+Foot+V(0,0,20))*.5-V(0,0,3),Foot+V(0,0,20)},.8,Twine,5);
        Last=Foot+V(0,0,20);
    }
    Tool(S,Planted(S.Put(16,-88,.5),92.),ETool::Spade,76.);
    Tool(S,Planted(S.Put(34,-62,1.4),88.,.16),ETool::Spade,74.);
    Books(S,S.Put(20,-190,.4),2);
    Sunhat(S.Put(48,-206,.2,2.),S.Ink.Hero[1]);
    Strew(S,0,-30,320,26);
}

// It is his melon patch, and his shade.
static void MelonWatch(FScene& S)
{
    const FSpot Post=S.Spot(-66,-36,S.Roll(-.12,.24));
    const FGuise G{S.Round?EHead::Pail:EHead::Sack,S.Round?EHat::Picker:EHat::Kerchief,S.Ink.Hero[S.Round?0:1],S.Ink.Linen,S.Ink.Hero[2],S.Ink.Hero[S.Round?1:0],152.,82.,S.Roll(3.,8.),.09};
    const int Id=Scarecrow(S,Post,G);
    // His left hand holds a parasol. Its canopy is close enough to hang on his arm.
    const V Top(6,-70,G.Shoulder+64.);
    S.Hold(Id,Post,Top-V(0,0,12),V(40,40,8),Cant(.08,-.12));
    Jar(S,S.Spot(-190,-120),23.,68.,S.Ink.Hero[0],S.Ink.Linen);
    Crate(S,S.Spot(112,-166,.5),V(28,35,20),S.Ink.Wood,EFill::Gourd);
    Basket(S,S.Spot(-184,34),26.,42.,EFill::Lemon,true);
    S.Offer(-90,192,.35);
    S.Offer(10,216,0.);
    if(!S.Painting)return;
    const FPen Pen=S.Pen(Id,Post);
    Pen.Rod(V(6,-70,G.Shoulder-30.),Top+V(0,0,6),2.,Mix(S.Ink.Wood,0xf2d79a,.5,.6f),6);
    Canopy(S,Pen.Set(Top,Cant(.08,-.12)),60.,S.Ink.Set(S.Round+1));
    Harvest(S,S.Spot(72,2,.05),3,70.,106.,ECrop::Melon,64.,1.05,.2);
    Bird(S.Put(24,-120,1.),1.05,0xe8b05a,0xfff0d4,0xe0604a,.45);
    Bird(S.Put(52,-138,2.2),.9,0xe8b05a,0xfff0d4,0xe0604a);
    S.Prints(S.Spot(-40,70),S.Spot(330,130),10);
    Strew(S,0,-20,310,24);
}

// The stars are very good here, so they put some on the tent.
static void BrazierCamp(FScene& S)
{
    const bool Night=S.Round>0;
    const FSpot Tent=S.Spot(-144,-34,S.Roll(-.08,.12)),Fire=S.Spot(92,-44);
    Pavilion(S,Tent,EShell::Bell,148.,Night?224.:238.,S.Ink.Set(S.Round+1),EWeave::Star,Night);
    Brazier(S,Fire,!Night);
    Saddle(S,S.Spot(22,-190,1.2),S.Ink.Set(S.Round));
    Jar(S,S.Spot(-42,-206),21.,60.,S.Ink.Hero[0],S.Ink.Linen);
    S.Offer(-120,196,.35);
    S.Offer(-10,220,.05);
    if(!S.Painting)return;
    S.Trodden(60,-50,190,150,.55);
    S.Rug(S.Spot(74,-128,.16),78,44,EWeave::Border,S.Ink.Set(S.Round),9,5);
    S.Rug(S.Spot(34,24,-.2),56,42,EWeave::Star,S.Ink.Set(S.Round+2),7,6,16.);
    Pouffe(S.Put(48,-130,.3,4.),24.,S.Ink.Hero[1],S.Ink.Trim);
    Pouffe(S.Put(110,-126,.1,4.),24.,S.Ink.Hero[2],S.Ink.Linen);
    Pouffe(S.Put(36,22,.5,4.),23.,S.Ink.Trim,S.Ink.Hero[0]);
    Kettle(S.Put(138,-22,2.2),13.,Coat(Brass,.25f,.6f),Coat(S.Ink.Hero[2],.4f));
    for(int K=0;K<3;++K)Cup(S.Put(134.+9.*K,-72.+13.*K,K),V::ZeroVector,4.4,S.Ink.Hero[K]);
    Boots(S.Put(10,-72,.4),0xb8683f,S.Ink.Hero[2]);
    Strew(S,0,-20,330,24);
}

// Boards, stood in the sand to cool.
static int Boards(FScene& S,const FSpot& At,int Count)
{
    const int Id=S.Part(EPart::Prop,100);
    S.Dig(Id,At,0,0,9,Count*19.,132);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    for(int K=0;K<Count;++K)
    {
        const double Y=(K-(Count-1)*.5)*38.,Lie=S.Toss(-9.,9.),Tall=S.Toss(138.,158.);
        const Coat Main(S.Ink.Hero[(K+S.Round)%3],.3f),Band(K%2?S.Ink.Trim:S.Ink.Linen,.3f),Nose(S.Ink.Hero[(K+S.Round+1)%3],.3f);
        Limb(Pen,16,8,FWay{V(2,Y,S.Rise(At,0,Y)-22.),V(0,Y+Lie*.4,Tall*.45),V(-2,Y+Lie*.9,Tall*.92),V(-13,Y+Lie,Tall+8.)},
            [](double T){return T>.86?15.*FMath::Sqrt(FMath::Max(0.,1.-FMath::Square((T-.86)/.14))):15.-2.*sin(UE_DOUBLE_PI*T);},
            [&,K](double T){return T>.84?Nose:(K%2?T>.5 && T<.6:(T>.36 && T<.42) || (T>.66 && T<.72))?Band:Main;},V::ForwardVector,.13);
        for(double Up:{.36,.62})Pen.Ball(V(3,Y+Lie*Up,Tall*Up),V(3.4,8,4),Coat(Soot,.7f),6);
    }
    return Id;
}
// First one down the big dune gets the last lemon.
static void SandBoards(FScene& S)
{
    const FSpot Rack0=S.Spot(-132,-24,S.Roll(-.05,.2)),Goal=S.Spot(148,-196);
    Boards(S,Rack0,4);
    Parasol(S,S.Spot(-60,-184,.7),146.,228.,.2,S.Ink.Set(S.Round));
    Crate(S,S.Spot(78,-146,.4),V(24,32,18),S.Ink.Hero[(S.Round+1)%3],EFill::Lemon);
    const int Post=Pole(S,Goal,206.,S.Ink.Hero[2]);
    Barrel(S,S.Spot(-196,-140),25.,62.,S.Ink.Hero[S.Round]);
    S.Offer(-88,194,.35);
    S.Offer(20,216,0.);
    if(!S.Painting)return;
    S.Streamer(Post,FScene::Out(Goal,V(0,0,188)),130,26,S.Ink.Hero[0],S.Ink.Trim,.2);
    S.Trodden(10,-40,200,160,.5);
    for(int K=0;K<2;++K)
    {
        const FDyes D=S.Ink.Set(K+S.Round);
        S.Rug(S.Spot(-18.+16.*K,-86.+76.*K,.12+.1*K),72,29,EWeave::Bands,D,9,3,5.);
        Pouffe(S.Put(-72.+16.*K,-92.+76.*K,.1,4.),17.,D.Edge,S.Ink.Linen);
    }
    // One left where it was jumped off, and the track it came in on.
    Limb(S.Put(92,34,.35,5.),14,8,FWay{V(-70,0,0),V(0,0,-1),V(58,0,1),V(76,0,12)},[](double T){return 15.*FMath::Sqrt(FMath::Max(0.,1.-pow(2.*T-1.,8.)));},
        [&](double T){return Coat(T>.4 && T<.6?S.Ink.Linen:S.Ink.Hero[2],.3f);},V::UpVector,.13);
    Track(S,S.Spot(158,52),S.Spot(372,112),12.,9.);
    Boots(S.Put(52,-104,2.),S.Ink.Hero[1],S.Ink.Linen);
    for(int K=0;K<3;++K)
    {
        const FPen Flag=S.Put(214.+42.*K,-112.+34.*K,K);
        Flag.Rod(V(0,0,-10),V(0,0,62),1.4,Coat(Cream,.7f),4);
        Pennon(Flag,V(0,0,61),V(0,0,42),V(26,4,50),Coat(S.Ink.Hero[K],.7f),Coat(S.Ink.Hero[K],.7f));
    }
    Strew(S,0,-20,320,22);
}

// A yoke across a forked post, with a jar at either end.
static int Yoke(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Timber,120);
    S.Dig(Id,At,0,0,7,7,130);
    S.Hold(Id,At,V(0,0,88),V(15,78,34));
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.1,.8f),Line(Hemp,.9f),Clay(0xb8683f,.8f),Glaze(S.Ink.Hero[0],.2f,.05f),Milk(S.Ink.Linen,.3f),Pool(0x2aa0b0,.05f);
    Pen.Rod(V(0,0,-18),V(0,0,120),4.6,Wood,7);
    for(double Side:{-1.,1.})
    {
        Pen.Rod(V(0,0,116),V(Side*11.,0,136),3.2,Wood,5);
        const FPen Pot=Pen.Set(V(0,Side*66.,56));
        FForm({{0,8,Clay},{10,15,Clay},{10,15,Glaze},{24,17,Glaze},{36,11,Glaze},{36,11,Milk},{42,7.4,Milk},{47,9.6,Milk},{47,8,Milk},{42,6,Pool},{42,0,Pool}}).Draw(Pot,12);
        for(int K=0;K<3;++K)Cord(Pot,FWay{V(12.*cos(Lap*K/3.),12.*sin(Lap*K/3.),36),V(0,0,72)},.8,Line,1);
    }
    Limb(Pen,10,6,FWay{V(0,-78,122),V(0,-40,129),V(0,0,131),V(0,40,129),V(0,78,122)},[](double T){return 2.4+2.2*sin(UE_DOUBLE_PI*T);},[&](double){return Wood;});
    return Id;
}
// Eleven kilometres from the well. She always stops at the tenth.
static void WaterBearer(FScene& S)
{
    const FSpot Roof=S.Spot(-150,-44,S.Roll(-.06,.12)),Post=S.Spot(64,-150,.5);
    Leanto(S,Roof,74.,104.,152.,S.Ink.Set(S.Round),S.Round?EWeave::Star:EWeave::Bands);
    Yoke(S,Post);
    Hearth(S,S.Spot(78,-22),false);
    Jar(S,S.Spot(-46,-184),24.,72.,S.Ink.Hero[0],S.Ink.Linen);
    Basket(S,S.Spot(-14,-224),22.,36.,EFill::Lemon);
    S.Offer(-96,190,.35);
    S.Offer(10,216,0.);
    if(!S.Painting)return;
    S.Trodden(10,-50,195,150,.6);
    S.Rug(S.Spot(-140,-40,.04),58,88,EWeave::Star,S.Ink.Set(S.Round+1),7,9);
    Pouffe(S.Put(-152,-108,.2,4.),26.,S.Ink.Hero[1],S.Ink.Trim);
    Pouffe(S.Put(-150,14,.4,4.),21.,S.Ink.Linen,S.Ink.Hero[2]);
    Sunhat(S.Put(-104,20,.2,4.),S.Ink.Hero[2]);
    Boots(S.Put(-52,-22,.3),0xb8683f,S.Ink.Hero[1]);
    Kettle(S.Put(126,8,.6),12.,Coat(S.Ink.Hero[2],.3f),Coat(Brass,.35f,.5f));
    S.Prints(S.Spot(350,-60),S.Spot(110,-110),10);
    // Every so often a step was a little too quick.
    for(int K=0;K<7;++K)Chip(S.Put(130.+31.*K,-104.+6.*K+S.Toss(-16.,16.)),V(0,0,2.2),V::UpVector,S.Toss(4.,8.),S.Toss(5.,9.),9,Coat(0x9a6a48,.35f));
    Strew(S,0,-30,320,22);
}

// ---- Goldwind Downs.

// Four panes of silk on two spars, in the pen's YZ plane. It faces +X.
static void Kite(const FPen& Pen,double Size,uint32 First,uint32 Second,double Sway)
{
    const V Mid(0,0,0),Top(0,0,Size*.62),Foot(0,0,-Size);
    for(double Side:{-1.,1.})
    {
        const V Wing(0,Side*Size*.6,Size*.06);
        const Tint A=Hue(Side>0.?First:Second),B=Hue(Side>0.?Second:First);
        Pennon(Pen,Mid,Top,Wing,Loose(A,Sway,.02),Loose(Dim(A,1.12),Sway,.02));
        Pennon(Pen,Foot,Mid,Wing,Loose(B,Sway,.02),Loose(Dim(B,1.12),Sway,.02));
    }
}
// A winch for a kite that no one could hold by hand. The kite is up there.
static int Windlass(FScene& S,const FSpot& At,const FDyes& D)
{
    const int Id=S.Part(EPart::Timber,130);
    S.Dig(Id,At,0,0,20,31,66);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.15,.8f),Paint0(D.Main,.55f),Line(S.Ink.Linen,.9f);
    const Coat Cheek(Dim(Paint0.Color,.72),.55f),Lip(Dim(Paint0.Color,1.2),.5f);
    for(double Side:{-1.,1.})
    {
        for(double X:{-1.,1.})Pen.Rod(V(X*25.,Side*26.,S.Rise(At,X*25.,Side*26.)-10.),V(0,Side*25.,62),2.8,Wood,5);
        // A turned cheek with a rolled edge. It is open where the rope and the axle hide it.
        FForm({{17,8.5,Cheek},{17,15.4,Paint0},{17.7,17,Lip},{19.3,17,Lip},{20,15.4,Paint0},{20,2.2,Cheek}})
            .Draw(Pen.Set(V(0,0,56),Q(V::ForwardVector,Side<0.?Quarter:-Quarter)),24);
    }
    Pen.Rod(V(0,-40,56),V(0,36,56),2.6,Wood,6);
    Pen.Rod(V(0,-17,56),V(0,17,56),9.,Line,10);
    for(int K=-3;K<=3;++K)Pen.Ring(V(0,K*4.4,56),9.2,1.5,Coat(K%2?S.Ink.Linen:Hemp,.9f),Q(V::ForwardVector,Quarter+.1),10,3);
    Pen.Rod(V(0,-38,56),V(12,-39,38),1.8,Coat(Tin,.35f,.6f),5);
    Pen.Rod(V(12,-39,38),V(12,-52,38),2.4,Paint0,6);
    // The line, the kite and its tail, out along the sea wind.
    const V Root=FScene::Out(At,V(0,0,65)),Far=Root+S.Wind*330.+V(0,0,410);
    Limb(S.Plan(Id),9,3,FWay{Root,Root+S.Wind*150.+V(0,0,150),Far},[](double){return .9;},[&](double){return Line;});
    const FPen Up=S.Sky(Id).Set(Far,Q(V::UpVector,atan2(S.Wind.Y,S.Wind.X))*Cant(.5));
    Kite(Up,104.,D.Main,S.Ink.Trim,.42);
    const V Tail=Far+Q(V::UpVector,atan2(S.Wind.Y,S.Wind.X)).RotateVector(Cant(.5).RotateVector(V(0,0,-104)));
    S.Streamer(Id,Tail,250,13,D.Edge,S.Ink.Trim,.5);
    S.Streamer(Id,Tail,180,9,S.Ink.Linen,D.Main,.7,.25);
    return Id;
}
static void KiteCamp(FScene& S)
{
    const bool Night=S.Round>0;
    const FSpot Tent=S.Spot(-146,-46,S.Roll(-.08,.12)),Bag=S.Spot(26,-190,.6);
    const FDyes D=S.Ink.Set(S.Round);
    if(Night)Pavilion(S,Tent,EShell::Dome,134.,152.,S.Ink.Set(1),EWeave::Bands,true);
    else Ridge(S,Tent,108.,86.,148.,S.Ink.Set(1),EWeave::Border,false);
    Windlass(S,S.Spot(104,-24,.3),D);
    Log(S,S.Spot(92,-164,1.4),60.,16.,S.Round+2);
    const int Kit0=Pack(S,Bag,S.Round);
    S.Offer(-112,186,.35);
    S.Offer(-10,216,0.);
    if(!S.Painting)return;
    S.Trodden(40,-50,200,150,.55);
    // The one that would not fly, and the one that is being mended.
    Kite(S.Air(Kit0,Bag).Set(V(33,2,56),Cant(-.2)),58.,S.Ink.Hero[2],S.Ink.Trim,0.);
    const FPen Flat=S.Put(20,34,.4,5.).Set(V::ZeroVector,Q(V::RightVector,-Quarter));
    for(double Side:{-1.,1.})
    {
        Pennon(Flat,V(0,0,0),V(0,0,34),V(0,Side*33.,4),Coat(S.Ink.Hero[1],.8f),Coat(S.Ink.Hero[1],.8f));
        if(Side>0.)Pennon(Flat,V(0,0,-54),V(0,0,0),V(0,33,4),Coat(S.Ink.Linen,.8f),Coat(S.Ink.Linen,.8f));
    }
    Flat.Rod(V(1,0,-56),V(1,0,36),1.1,Coat(0xf0cf9a,.7f),4);
    Flat.Rod(V(1,-34,4),V(1,34,4),1.1,Coat(0xf0cf9a,.7f),4);
    Boots(S.Put(Night?16.:-10.,-90,.3),0x7a4a34,S.Ink.Hero[0]);
    Cup(S.Put(66,-98),V::ZeroVector,5.,S.Ink.Hero[2]);
    Strew(S,0,-30,320,30);
}

static int Haybale(FScene& S,const FSpot& At,V Half,int Under=INDEX_NONE,double Up=0.)
{
    const int Id=S.Part(EPart::Prop,130,Under);
    const double Sunk=Under==INDEX_NONE?5.:0.;
    if(Under==INDEX_NONE)S.Dig(Id,At,0,0,Half.X,Half.Y,Half.Z*2.);
    else S.Hold(Id,At,V(0,0,Up+Half.Z),Half);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    Bale(S,Pen,V(0,0,Up+Half.Z-Sunk),Half+V(0,0,Sunk));
    Spray(S,Pen,V(Half.X*.8,Half.Y*.5,Up+Half.Z*2.),V(.4,.2,1),6,15.,.8,.9,Coat(0xd9a63c,.95f),Coat(0xffe293,.95f));
    return Id;
}
// The more the wind blows, the more he seems to enjoy it.
static void PinwheelWatch(FScene& S)
{
    const FSpot Post=S.Spot(-60,-36,S.Roll(-.12,.24));
    const FGuise G{S.Round?EHead::Wicker:EHead::Sack,EHat::Felt,S.Ink.Hero[S.Round?2:0],S.Ink.Trim,S.Ink.Hero[1],S.Ink.Hero[S.Round?0:2],154.,84.,S.Roll(-9.,-4.),.08};
    const int Id=Scarecrow(S,Post,G);
    Haybale(S,S.Spot(96,-190,.5),V(29,48,26));
    Haybale(S,S.Spot(-196,30,.2),V(29,48,26));
    Basket(S,S.Spot(28,-216),24.,38.,EFill::Apple,true);
    S.Offer(-104,204,.3);
    S.Offer(20,218,0.);
    if(!S.Painting)return;
    const FPen Pen=S.Pen(Id,Post);
    for(double Side:{-1.,1.})
        Pinwheel(Pen.Set(V(12,Side*(G.Arm+2.),G.Shoulder-22.+Side*G.Droop),Cant(.1,Side*.22)),64.,29.,S.Ink.Hero[Side>0.?1:0],S.Ink.Linen,Side);
    // The wheat stands behind him. What is in front has been cut.
    Harvest(S,S.Spot(-176,-118,.05),3,44.,98.,ECrop::Wheat,25.,1.05,.06);
    for(int K=0;K<5;++K)
    {
        const FPen Stick=S.Put(26.+34.*K,-92.+66.*sin(1.9*K),.3*K-.5);
        Pinwheel(Stick,44.+16.*(K*2%3),18.+3.*(K%3),S.Ink.Hero[K%3],K%2?S.Ink.Trim:S.Ink.Linen,.7*K);
    }
    for(int K=0;K<26;++K)
    {
        const double Row=30.+42.*(K%4),Y=-70.+26.*(K/4)+S.Toss(-8.,8.);
        Spray(S,S.Put(Row,Y,K),V(0,0,-2),V::UpVector,3,11.,.3,1.2,Coat(0xb98a34,.95f),Coat(0xe8c460,.95f));
    }
    Tool(S,S.Put(-156,64,.3).Set(V::ZeroVector,Cant(-.24)),ETool::Rake,128.);
    Bird(S.Put(60,-56,1.7),.9,0x2f86d6,0xfff0d0,0xf2a93a,.5);
    Strew(S,0,-20,310,60);
}

// Fort Haystack. Password: haystack.
static void HayFort(FScene& S)
{
    const double Skew=S.Roll(-.07,.07);
    const V Half(28,50,26);
    const FSpot Left=S.Spot(-150,-104,.05+Skew),Right=S.Spot(-154,4,Skew-.06);
    const int A=Haybale(S,Left,Half),B=Haybale(S,Right,Half);
    Haybale(S,S.Spot(-66,-176,Quarter+Skew),Half);
    Haybale(S,S.Spot(50,-158,Quarter-.34),V(28,46,26));
    // The top one spans the other two, and stands on whichever is left.
    const FSpot Over=S.Spot(-150,-50,Skew);
    const double Sill=(Left.P.Z+Right.P.Z)*.5+50.5-Over.P.Z;
    const int Upper=Haybale(S,Over,V(27,49,24),A,Sill);
    S.Kit.RestOn(Upper,B);
    Barrel(S,S.Spot(118,-60),24.,58.,S.Ink.Hero[S.Round]);
    S.Offer(-74,192,.35);
    S.Offer(20,216,0.);
    if(!S.Painting)return;
    const FPen Pen=S.Pen(Upper,Over).Set(V(0,0,Sill+48.));
    const Coat Wood(0xe8c58a,.75f),Paint0(S.Ink.Hero[0],.6f),Pale(Cream,.7f);
    Pen.Rod(V(-6,-10,-20),V(-6,-10,112),2.2,Wood,5);
    S.Streamer(Upper,FScene::Out(Over,V(-6,-10,Sill+146.)),84,30,S.Ink.Hero[1],S.Ink.Trim,.18);
    S.Trodden(-10,-60,170,130,.7);
    S.Rug(S.Spot(-56,-58,.1),60,64,EWeave::Patch,S.Ink.Set(S.Round),7,7);
    // The armoury: one sword, one shield and a crown.
    const FPen Sword=Planted(S.Put(18,-92,.8),76.,.12);
    Sword.Rod(V::ZeroVector,V(0,0,14),2.,Paint0,6);
    Sword.Box(V(0,0,16),V(2,11,1.8),Paint0);
    FForm({{17,1.2,4.6,Wood},{74,1.,4.2,Wood},{84,.4,0.,Wood}},3.).Draw(Sword,8);
    const FPen Shield=S.Put(66,-114,Quarter-.34).Set(V::ZeroVector,Cant(-.3));
    FForm({{0,0,Paint0},{0,25,Paint0},{4,24,Paint0},{4,24,Pale},{5.4,17,Pale},{5.4,17,Paint0},{9,5,Paint0},{10,0,Pale}}).Draw(Shield.Set(V(0,0,25),Q(V::RightVector,Quarter)),14);
    const FPen Crown=S.Put(-48,-44,.5,5.);
    Skin(Crown,14,1,true,[](int I,int J)
    {
        const double A=Lap*I/14.,R=J?11.6:10.4;
        return V(R*cos(A),R*sin(A),J?(I%2?15.:7.):0.);
    },[&](int,int,int,int){return Coat(Brass,.4f,.4f);},ELook::Inlaid);
    for(int K=0;K<4;++K)Pebble(S,S.Put(-86.+12.*K,-22.+9.*(K%2),K,4.),V::ZeroVector,5.,0xb98a5a);
    Cup(S.Put(-30,-76),V(0,0,4),5.,S.Ink.Hero[2]);
    Strew(S,-10,-40,320,90);
}

// A woven car, big enough for two and a hamper.
static int Gondola(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Timber,150);
    S.Dig(Id,At,0,0,43,43,92);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Tint Cane=Hue(S.Ink.Dry);
    const Coat Hide(0x8a4a34,.55f),Steel(Tin,.3f,.6f),Line(S.Ink.Linen,.9f),Dark(Soot,.95f);
    Skin(Pen,20,7,true,[](int I,int J)
    {
        const V2 P=Rim(Lap*I/20.,46.+.7*J,46.+.7*J,5.);
        return V(P.X,P.Y,J?13.*J:-10.);
    },[&](int,int,int Col,int Row){return Tone(Dim(Cane,(Col+Row)%2?1.05:.7),.85f);},ELook::Inlaid);
    FForm({{88,48,48,Hide},{92,53,53,Hide},{97,52,52,Hide},{98,46,46,Hide},{92,44,44,Hide},{70,43,43,Dark},{70,0,0,Dark}},5.).Draw(Pen,20);
    for(int K=0;K<4;++K)
    {
        const double X=K&1?38.:-38.,Y=K&2?38.:-38.;
        Pen.Rod(V(X,Y,90),V(X*.62,Y*.62,186),2.1,Steel,6);
        Cord(Pen,FWay{V(X*1.24,Y*1.24,88),V(X*1.38,Y*1.38,70)},.9,Line,1);
        Pen.Ball(V(X*1.4,Y*1.4,56),V(9,9,14),Coat(K%3?S.Ink.Hero[S.Round]:S.Ink.Linen,.9f),8);
    }
    Pen.Ring(V(0,0,186),33.,2.2,Steel,Q::Identity,14,5);
    FForm({{168,6,Steel},{180,9,Steel},{180,9,Coat(Brass,.3f,.6f)},{194,12,Coat(Brass,.3f,.6f)},{194,9,Dark},{188,0,Dark}}).Draw(Pen,9);
    for(double Side:{-1.,1.})Pen.Rod(V(0,Side*32.,186),V(0,Side*5.,176),1.6,Steel,5);
    return Id;
}
// They came down a little early. It is a very good field for it, all the same.
static void BalloonPicnic(FScene& S)
{
    const FSpot Car=S.Spot(20,-82,S.Roll(-.2,.2));
    Gondola(S,Car);
    Basket(S,S.Spot(122,-24),25.,42.,EFill::Apple,true);
    Crate(S,S.Spot(112,-178,.4),V(24,30,18),S.Ink.Hero[(S.Round+2)%3],EFill::Lemon);
    Log(S,S.Spot(190,-104,.2),48.,15.,S.Round);
    S.Offer(-40,204,.35);
    S.Offer(60,222,0.);
    if(!S.Painting)return;
    const FDyes D=S.Ink.Set(S.Round);
    S.Trodden(110,-70,130,140,.5);
    // The envelope, let down over the grass behind. It is all folds and no weight.
    auto Silk=[&](int I,int J)
    {
        const double T=J/14.,W=I/9.-1.,Wide=20.+142.*pow(FMath::Max(0.,sin(UE_DOUBLE_PI*pow(T,.72))),.8)*(J==14?0.:1.);
        return V2(-14.-318.*T+12.*W*sin(6.*T),S.Hand*(-88.+48.*T*T+W*Wide+7.*sin(9.*T+2.*W)));
    };
    S.Lay(18,14,false,[&](int I,int J){return S.Hand>0.?Silk(I,J):Silk(18-I,J);},[&](int I,int J)
    {
        const double Rim0=FMath::Min(1.,FMath::Min(I,18-I)/2.)*FMath::Min(1.,FMath::Min(J,14-J)/1.5);
        return 1.5+Rim0*(9.+9.*sin(1.7*I+.9*sin(J*1.1))+7.*sin(1.3*J+.8*I));
    },[&](int,int,int Col,int Row)
    {
        const Tint Gore=Row==8 || Row==5?Hue(D.Edge):Row>5 && Row<8?Hue((Col+Row)%2?S.Ink.Trim:D.Band):Hue(Col/2%3==0?D.Main:Col/2%3==1?D.Band:S.Ink.Trim);
        return Tone(Dim(Gore,.92+.05*((Col*3+Row)%4)),.6f);
    },ELook::Inlaid);
    S.Rug(S.Spot(118,-94,.16),52,46,EWeave::Checks,S.Ink.Set(S.Round+1),7,6);
    Spread(S,S.Put(114,-96,.5,4.),S.Ink.Hero[2]);
    const FPen Plan=S.Plan(S.Carpet);
    for(int K=0;K<3;++K)
    {
        const V Peg=S.Spot(K==0?-46.:K==1?96.:88.,K==0?26.:K==1?28.:-228.).P,Eye=FScene::Out(Car,V(K==0?-50.:50.,(K==2?-50.:50.)*S.Hand,84));
        Plan.Rod(Peg-V(0,0,10),Peg+V(0,0,11),2.2,Coat(0x9a6a3e,.8f),5);
        Cord(Plan,FWay{Eye,(Eye+Peg)*.5-V(0,0,8),Peg+V(0,0,7)},1.2,Coat(Hemp,.9f),5);
    }
    Strew(S,40,-40,320,34);
}

// A pole with a sock on it, which knows more about tomorrow than anybody.
static int Mast(FScene& S,const FSpot& At,double Tall)
{
    const int Id=S.Part(EPart::Timber,140);
    S.Dig(Id,At,0,0,6,6,Tall);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat White(S.Ink.Linen,.5f),Red(S.Ink.Hero[1],.5f),Steel(Tin,.3f,.6f),Gold(Brass,.3f,.6f);
    for(int K=0;K<6;++K)
        Pen.Rod(V(0,0,K?Tall*K/6.:-20.),V(0,0,Tall*(K+1.)/6.),5.2-.4*K,K%2?Red:White,8);
    for(int K=0;K<4;++K)Pebble(S,Pen,V(14.*cos(1.5*K),14.*sin(1.5*K),S.Rise(At,14.*cos(1.5*K),14.*sin(1.5*K))+2.),S.Toss(8.,12.),S.Ink.Stone);
    // Three cups on a spindle, and a cockerel over them.
    Pen.Rod(V(0,0,Tall),V(0,0,Tall+38.),1.5,Steel,5);
    for(int K=0;K<3;++K)
    {
        const double A=Lap*K/3.+.4;
        const V End(21.*cos(A),21.*sin(A),Tall+13.);
        Pen.Rod(V(0,0,Tall+13.),End,1.,Steel,4);
        Pen.Ball(End,V(4.6),Red,6);
    }
    const FPen Cock=S.Plan(Id).Set(FScene::Out(At,V(0,0,Tall+38.)),Q(V::UpVector,atan2(-S.Wind.Y,-S.Wind.X)));
    Cock.Rod(V(-22,0,2),V(26,0,2),1.2,Gold,4);
    Cock.Ball(V(0,0,14),V(12,2.,8),Gold,8);
    Cock.Ball(V(10,0,24),V(5,1.8,6),Gold,6);
    Pennon(Cock,V(-8,0,10),V(-6,0,20),V(-24,0,33),Gold,Gold);
    Pennon(Cock,V(14,0,26),V(13,0,21),V(21,0,22),Red,Red);
    Pennon(Cock,V(6,0,29),V(13,0,29),V(10,0,37),Red,Red);
    // The sock hangs from a hoop and fills on the sea wind.
    const V Neck=FScene::Out(At,V(0,0,Tall-20.))+S.Wind*12.,Aside=V::UpVector^S.Wind;
    Skin(S.Sky(Id),10,7,true,[&](int I,int J)
    {
        const double T=J/7.,A=Lap*I/10.,R=FMath::Lerp(20.,9.,T);
        return Neck+S.Wind*(150.*T)+V(0,0,-26.*T*T)+Aside*(R*cos(A)+4.*T*sin(5.*T))+V::UpVector*(R*sin(A));
    },[&](int,int J,int,int Row){return Loose(Hue(Row%2?S.Ink.Linen:S.Ink.Hero[1]),.04+.08*J,.02);},ELook::Inlaid);
    return Id;
}
// A white box on legs with slats for walls. The door is open, so that the
// weather can be read.
static int Louvre(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Timber,110);
    S.Dig(Id,At,0,0,21,26,136);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat White(0xfffaf0,.6f),Shade=Tone(Dim(Hue(0xfffaf0),.74),.7f),Dark(0x4a4658,.8f),Glass=Tone(Hue(0xe8483a),.2f,0.f,.2f);
    for(int K=0;K<4;++K)
    {
        const double X=K&1?18.:-18.,Y=K&2?22.:-22.;
        Pen.Rod(V(X*1.2,Y*1.2,S.Rise(At,X*1.2,Y*1.2)-10.),V(X,Y,84),2.5,White,5);
    }
    Pen.Box(V(-3,0,108),V(17,23,24),Dark);
    for(double Side:{-1.,1.})
    {
        Pen.Box(V(0,Side*24.,108),V(20,1.4,25),Shade);
        for(int K=0;K<6;++K)Pen.Box(V(0,Side*25.6,87.+8.4*K),V(20,2.2,2.6),White,Cant(0.,Side*-.5));
        Pen.Rod(V(14.6,Side*8.,92),V(14.6,Side*8.,124),1.6,White,5);
        Pen.Rod(V(16.2,Side*8.,93),V(16.2,Side*8.,Side>0.?116.:106.),1.,Glass,4);
    }
    Plank(Pen,V(0,0,83),V(23,28,2.4),White);
    Plank(Pen,V(1,0,136),V(28,33,3),Coat(S.Ink.Hero[0],.55f),Cant(.1));
    const FPen Door=Pen.Set(V(20,-25,108),Q(V::UpVector,-.7));
    for(int K=0;K<6;++K)Door.Box(V(1,-23,-21.+8.4*K),V(2.2,22,2.6),White,Q(V::RightVector,.5));
    return Id;
}
// Wind: some. Rain: later. Biscuits: none, please bring biscuits.
static void WindStation(FScene& S)
{
    const FSpot Post=S.Spot(-150,-96),Desk=S.Spot(-34,-150,S.Roll(.9,1.2)),Seat=S.Spot(-4,-74);
    const double Tall=S.Roll(318.,346.);
    Mast(S,Post,Tall);
    Louvre(S,S.Spot(-132,30,S.Roll(-.1,.2)));
    const int Top=Bench(S,Desk,25.,66.,72.,S.Ink.Hero[(S.Round+2)%3]);
    Stump(S,Seat,18.,42.);
    Lamp(S,S.Spot(70,-206,.6),196.,0xffc070,S.Round>0);
    S.Offer(-48,196,.35);
    S.Offer(40,218,0.);
    if(!S.Painting)return;
    const FPen Board=S.Pen(Top,Desk).Set(V(0,0,72.6));
    const Coat Paper(0xfbf0d8,.95f),Sea(0x7fc3d0,.9f),Land(0xa9c06a,.9f);
    S.Trodden(-20,-60,205,165,.6);
    Board.Box(V(1,-4,.5),V(20,33,.5),Paper,Q(V::UpVector,.06));
    Chip(Board,V(2,-6,1.4),V::UpVector,25.,15.,18,Sea);
    Chip(Board,V(3,-4,1.9),V::UpVector,15.,9.,14,Land,.8);
    for(int K=0;K<4;++K)Pebble(S,Board,V(K&1?17.:-15.,K&2?25.:-33.,2.4),3.6,S.Ink.Stone);
    Books(S,Board.Set(V(-4,47,0),Q(V::UpVector,.2)),2);
    Cup(Board,V(12,42,0),4.8,S.Ink.Hero[1]);
    const FPen Glass0=Board.Set(V(-13,20,4),Q(V::UpVector,1.1)*Q(V::RightVector,Quarter));
    FForm({{0,3.4,Coat(Soot,.4f)},{12,3.4,Coat(Soot,.4f)},{12,3.8,Coat(Brass,.3f,.6f)},{26,4.2,Coat(Brass,.3f,.6f)},{26,0,Coat(0x9fd8e0,.1f)}}).Draw(Glass0,8);
    Harvest(S,S.Spot(118,-40,.04),2,46.,96.,ECrop::Wheat,30.,.7,.3);
    S.Prints(S.Spot(40,20),S.Spot(330,50),9);
    Strew(S,-20,-30,310,34);
}

// The shepherd has given up the bed. The lamb had got there first.
static void ShepherdsRest(FScene& S)
{
    const FSpot Roof=S.Spot(-150,-40,S.Roll(-.06,.12)),First=S.Spot(-56,-232),Last=S.Spot(126,-196);
    Leanto(S,Roof,76.,108.,154.,S.Ink.Set(S.Round),EWeave::Patch);
    Hearth(S,S.Spot(74,-22),false,S.Round?ECook::Crane:ECook::None);
    Log(S,S.Spot(78,-122,1.5),52.,16.,S.Round+1);
    const int A=Pole(S,First,176.,S.Ink.Hero[0]),B=Pole(S,Last,170.,S.Ink.Hero[1]);
    const V From=FScene::Out(First,V(0,0,170)),To=FScene::Out(Last,V(0,0,164));
    const int Line=Strand(S,A,From,B,To,17.,0,S.Ink.Set(0),false);
    S.Offer(-98,192,.35);
    S.Offer(10,216,0.);
    if(!S.Painting)return;
    // Three fleeces on the line, washed and nearly dry.
    const FPen Rope=S.Plan(Line);
    const V Way=(To-From).GetSafeNormal2D();
    const Coat Fleece(0xfff4e4,.95f),Curl(0xe6d6c0,.95f);
    for(int K=0;K<3;++K)
        FForm({{-62.+6.*K,0,Curl},{-58.+6.*K,2.6,12,Curl,.14},{-40,4.4,23,Fleece,.1},{-18,4.8,25,Fleece,.08},{-4,4.,21,Fleece,.05},{3,2.6,19,Curl},{4,0,0,Curl}},2.2,7)
            .Draw(Rope.Set(FScene::Slung(From,To,17.,.22+.28*K),Q(V::UpVector,atan2(Way.Y,Way.X)-Quarter+S.Toss(-.12,.12))),16);
    S.Trodden(20,-40,195,145,.7);
    Bedding(S.Put(-128,-4,Quarter+.05,4.),S.Ink.Hero[S.Round],S.Ink.Trim,S.Ink.Linen);
    Lamb(S.Put(-126,2,Quarter+.3,20.),.92);
    Tool(S,S.Put(8,58,.5,-9.).Set(V::ZeroVector,Cant(.09,.06)),ETool::Crook,146.);
    Boots(S.Put(-40,16,.4),0x7a4a34,S.Ink.Hero[2]);
    Sunhat(S.Put(28,-96,.3,2.),S.Ink.Hero[1]);
    Strew(S,0,-20,320,36);
}

// ---- Mirror Flats.

// Raked into a heap while it was still wet. The sun has done the rest.
static int Saltcone(FScene& S,const FSpot& At,double R,double Tall)
{
    const int Id=S.Part(EPart::Masonry,120);
    S.Dig(Id,At,0,0,R*.6,R*.6,Tall*.6);
    if(!S.Painting)return Id;
    const double Phase=S.Toss(0.,Lap);
    Skin(S.Pen(Id,At),16,6,true,[&](int I,int J)
    {
        const double A=Lap*I/16.,T=J/6.,Far=R*(1.-T)*(1.+.06*sin(3.*A+Phase)+.03*sin(8.*A+5.*T)),X=Far*cos(A),Y=Far*sin(A);
        return V(X,Y,FMath::Lerp(S.Rise(At,X,Y)-5.,Tall,pow(T,.86)));
    },[&](int,int,int Col,int Row)
    {
        return Tone(Blend(Hue(0x9fd3de),Hue(0xffffff),.3+.13*Row+.07*((Col*5+Row*3)%4)),.4f,0.f,.04f);
    },ELook::Cut);
    return Id;
}
// The lines a rake leaves. They are not quite as straight as he says.
static void Combed(const FScene& S,double X,double Y,double Half,int Count,double Gap,double Bow)
{
    for(int K=0;K<Count;++K)
    {
        const double Row=Y+(K-(Count-1)*.5)*Gap,Long=Half*S.Toss(.78,1.);
        S.Lay(2,8,false,[&](int I,int J)
        {
            const double T=J/4.-1.;
            return V2(X+Long*T,(Row+Bow*T*T+2.*sin(7.*T+K))*S.Hand+(1-I)*5.);
        },[](int I,int J){return I==1 && J>0 && J<8?3.4:-2.;},[&](int I,int,int,int){return Tone(I==1?Hue(0xf6feff):S.Soil,.5f);});
    }
}
static void Gull(const FPen& Pen,double Size,double Nod=0.){Bird(Pen,Size,0xcfdbe8,0xffffff,0xf7a03a,Nod,true);}
// Raked before breakfast. The tide is due at four, and will want one of them back.
static void SaltRaker(FScene& S)
{
    const double Big=S.Roll(.92,1.08);
    const FSpot Great=S.Spot(-122,-36),Small=S.Spot(-62,-188),Seat=S.Spot(106,-30);
    const int First=Saltcone(S,Great,84.*Big,98.*Big),Second=Saltcone(S,Small,66.,76.);
    Saltcone(S,S.Spot(-224,-164),58.*Big,64.*Big);
    Barrow(S,S.Spot(66,-150,S.Roll(.7,1.1)),S.Ink.Hero[S.Round],EFill::Salt);
    const int Stool=Stump(S,Seat,20.,42.);
    if(S.Round)Lamp(S,S.Spot(0,-240,.9),198.,0xffc27a,true);
    else Parasol(S,S.Spot(168,-104,2.7),118.,212.,.16,S.Ink.Set(2));
    S.Offer(-96,196,.35);
    S.Offer(14,218,0.);
    if(!S.Painting)return;
    Combed(S,-30,52,250,6,32.,26.);
    Combed(S,70,-88,150,4,30.,-18.);
    const Tint Board=Blend(Hue(S.Ink.Wood),Hue(0xf0cf9a),.4);
    for(int K=0;K<6;++K)
        Plank(S.Put(20.+58.*K,66.+9.*sin(1.7*K),.08*sin(2.3*K)),V(0,0,2.4),V(27,13,2.6),Tone(Dim(Board,S.Toss(.82,1.06)),.85f));
    Tool(S,S.Pen(First,Great).Set(V(40,30,10),Cant(-.05,.07)),ETool::Rake,152.);
    Tool(S,Planted(S.Pen(Second,Small).Set(V(16,12,0)),104.),ETool::Spade,72.);
    Sunhat(S.Pen(Stool,Seat).Set(V(0,0,43),Cant(.05,.05)),S.Ink.Hero[1]);
    Boots(S.Put(70,-66,.5),0xf8c65a,S.Ink.Linen);
    Cup(S.Put(136,-2),V::ZeroVector,5.,S.Ink.Hero[0]);
    Gull(S.Pen(First,Great).Set(V(0,0,98.*Big-7.),Q(V::UpVector,.5)),1.05);
    Gull(S.Put(24,-60,2.2),.95,.5);
    Strew(S,0,-30,320,26);
}

// A brass eye on three legs, looking at something that only she can see.
static int Telescope(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Timber,150);
    const Q Aim(V::RightVector,-.52);
    S.Dig(Id,At,0,0,24,24,98);
    S.Hold(Id,At,V(8,0,134),V(74,11,11),Aim);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At),Tube=Pen.Set(V(8,0,134),Aim*Q(V::RightVector,Quarter));
    const Coat Wood=Mix(S.Ink.Wood,0xf0cf9a,.3,.7f),Gold(Brass,.25f,.7f),Navy(S.Ink.Hero[1],.3f),Dark(Soot,.5f),Lens=Tone(Hue(0x9fd8ff),.05f,0.f,.3f),Fleck(S.Ink.Trim,.4f,.3f);
    for(int K=0;K<3;++K)
    {
        const double A=Lap*K/3.+1.05,X=cos(A),Y=sin(A);
        Pen.Rod(V(48.*X,48.*Y,S.Rise(At,48.*X,48.*Y)-9.),V(5.*X,5.*Y,116),3.1,Wood,6);
        Pen.Rod(V(28.*X,28.*Y,52),V(0,0,58),1.2,Gold,4);
    }
    FForm({{104,9,Gold},{114,9,Gold},{124,6,Gold},{132,6,Gold}}).Draw(Pen,10);
    const FForm Barrel0({{-76,0,Dark},{-76,3.2,Dark},{-70,3.8,Gold},{-58,3.8,Gold},{-58,7,Gold},{-54,7.4,Gold},{-54,7,Navy},{4,7.6,Navy},{4,8.6,Gold},{9,8.6,Gold},{9,8.2,Navy},{58,9.6,Navy},
        {58,11.2,Gold},{70,11.8,Gold},{70,9.8,Dark},{66,9.6,Lens},{66,0,Lens}});
    Barrel0.Draw(Tube,14);
    Tube.Rod(V(-11.5,0,-44),V(-12.5,0,-8),1.7,Gold,6);
    for(int K=0;K<14;++K)
    {
        const double A=2.4*K,Z=K%2?-46.+7.*(K/2):14.+6.4*(K/2);
        Chip(Tube,Barrel0(A,Z)+V(cos(A),sin(A),0.)*.3,V(cos(A),sin(A),0.),1.9,2.6,8,Fleck,.36,A);
    }
    return Id;
}
// The one place on the island with two of every star.
static void Stargazer(FScene& S)
{
    const FSpot Eye=S.Spot(-78,-44,S.Roll(-2.3,-1.9)),Seat=S.Spot(-22,54),Desk=S.Spot(30,-190);
    Telescope(S,Eye);
    const int Stool=Stump(S,Seat,17.,42.);
    const int Top=Table(S,Desk,35.,38.,S.Ink.Hero[S.Round?2:0]);
    Lamp(S,S.Spot(126,-196,.5),192.,0xff9a5a,S.Round==0);
    Pack(S,S.Spot(-176,-148,.5),S.Round+1);
    S.Offer(-84,206,.35);
    S.Offer(30,218,0.);
    if(!S.Painting)return;
    constexpr uint32 Midnight=0x22347a;
    S.Rug(S.Spot(58,-96,.16),98,50,EWeave::Star,{Midnight,S.Ink.Trim,S.Ink.Linen},11,7);
    Pouffe(S.Put(-20,-112,.2,4.),21.,S.Ink.Hero[2],S.Ink.Linen);
    Pouffe(S.Put(-12,-66,-.1,4.),20.,S.Ink.Hero[0],S.Ink.Trim);
    const FPen Sheet=S.Pen(Top,Desk).Set(V(0,0,38.6),Q(V::UpVector,.3));
    const Coat Gold=Tone(Hue(0xffe6a0),.5f,0.f,.3f),Thread(0xdff2ff,.6f),Stone=Tone(Hue(0xe6f8ff),.3f,0.f,.5f);
    Sheet.Box(V(0,0,.4),V(20,26,.4),Coat(Midnight,.9f));
    for(int K=0;K<12;++K)Chip(Sheet,V(16.*sin(2.4*K),21.*cos(3.1*K+.6),.6),V::UpVector,1.5+.6*(K%3),1.5+.6*(K%3),8,Gold,.36,K);
    Cup(Sheet,V(-3,30,0),4.8,S.Ink.Hero[1]);
    Books(S,S.Pen(Stool,Seat).Set(V(0,0,43)),2);
    // The Plough, copied out underfoot in white stones and thread.
    constexpr double Plough[][2]={{0.,0.},{36.,10.},{66.,4.},{98.,16.},{104.,48.},{150.,54.},{156.,14.}};
    const FPen Plan=S.Plan(S.Carpet);
    V Last=V::ZeroVector;
    for(int K=0;K<=7;++K)
    {
        const int Star=K<7?K:3;
        const V Foot=S.Spot(120.+Plough[Star][0],-6.+Plough[Star][1]).P+V(0,0,3);
        if(K)Plan.Rod(Last,Foot,.8,Thread,3);
        if(K<7)
        {
            Plan.Ball(Foot,V(4.6,4.6,3.2),Stone,6);
            Chip(Plan,Foot+V(0,0,2.8),V::UpVector,9.,9.,8,Stone,.34,.3*K);
        }
        Last=Foot;
    }
    Boots(S.Put(148,-120,2.8),0x7a5a6a,S.Ink.Hero[2]);
    Strew(S,0,-30,310,22);
}

// A lobster out for a walk, looking along +X. Its shell is one skin from flank to flank over
// the back, and is open below, where nobody can look. 409 triangles.
static void Lobster(const FPen& Pen,uint32 Dye)
{
    auto Shell=[Dye](double Day,double Pale=0.){return Tone(Dim(Blend(Hue(Dye),Hue(Cream),Pale),Day),.35f);};
    // Tail to beak. Four plates and the back of the head each lap over the front of the one
    // behind, which is dark where it goes in under them.
    static constexpr FRib Ribs[]={{-21.4,2.2,0.,0.,0.,0.},{-21.,2.,0.,2.5,1.5,1.3},{-17.6,2.2,0.,2.3,1.6,1.4},{-17.9,2.2,0.,3.1,2.2,1.5},{-14.1,2.4,0.,2.8,2.1,1.5},
        {-14.4,2.4,0.,3.6,2.7,1.6},{-10.4,2.6,0.,3.2,2.5,1.6},{-10.7,2.6,0.,4.,3.1,1.7},{-6.6,2.8,0.,3.6,2.9,1.7},{-7.,2.8,0.,4.5,3.7,1.9},
        {-2.,2.9,0.,4.9,4.1,2.},{3.5,3.,0.,4.4,3.7,1.9},{8.2,3.4,.1,2.7,2.5,1.5},{12.8,5.2,0.,0.,0.,0.}};
    Skin(Pen,6,13,false,[](int I,int J){return Flank(Ribs[J],-.45+(UE_DOUBLE_PI+.9)*I/6.);},[&](int I,int J,int,int)
    {
        const bool Under=J>0 && J<9 && J%2==0;
        return Shell((Under?.6:1.)*(I==3?1.1:1.),I%6?0.:.3);
    });
    // Five paddles to the tail. Each of them ends in a round lobe.
    Skin(Pen,15,1,false,[](int I,int J)
    {
        if(!J)return V(-19.6,0,2.5);
        const double A=FMath::DegreesToRadians(-80.+160.*I/15.),R=I%3?6.8-.9*FMath::Abs(A):3.6;
        return V(-20.6-R*cos(A),1.15*R*sin(A),I%3?1.8:.7);
    },[&](int I,int J,int,int){return Shell(!J?.8:I%3?1.06:.6,J && I%3?.12:0.);});
    for(double Side:{-1.,1.})
    {
        // An arm, a broad claw with a thumb inside it, and a gap to pinch with.
        auto Tip=[&](double T){return Shell(1.06-.36*T*T);};
        Limb(Pen,2,4,FWay{V(6.5,Side*3.2,3.4),V(10.6,Side*8.4,4.4),V(14.6,Side*7.9,4.8)},[](double T){return 1.1+.5*T;},[&](double T){return Shell(.8+.2*T);});
        Limb(Pen,4,6,FWay{V(13.4,Side*7.8,4.8),V(17.6,Side*8.6,5.2),V(22.,Side*7.7,5.2),V(25.4,Side*5.2,4.8)},[](double T)
        {
            constexpr double Girth[]={1.2,3.2,3.3,2.1,0.};
            return Girth[FMath::RoundToInt32(4.*T)];
        },Tip,V::UpVector,.6);
        Limb(Pen,2,4,FWay{V(18.2,Side*5.7,5.4),V(21.8,Side*3.6,5.6),V(24.6,Side*2.6,5.)},[](double T){return T<.4?1.6:T<.9?1.15:0.;},Tip);
        // Three legs in step with the ones across from them, knees up.
        for(int K=0;K<3;++K)
        {
            const double X=3.-4.*K,Stride=(K+(Side>0.?1:0))%2?1.7:-1.7;
            Limb(Pen,2,3,FWay{V(X,Side*3.4,3.2),V(X+.5*Stride,Side*8.2,5.4),V(X+Stride,Side*11.6,.1)},[](double T){return T<.9?.75-.35*T:0.;},[&](double T){return Shell(1.-.3*T);});
        }
        Limb(Pen,3,3,FWay{V(9.5,Side*1.5,5.),V(18,Side*5.,12.5),V(30,Side*12.,10.5)},[](double T){return .42*(1.-T);},[&](double){return Shell(.8);});
        Bead(Pen,V(8.7,Side*2.05,4.9),V(.45,Side*.75,.5),1.3,1.3,1.1,Coat(Soot,.25f));
    }
}
// A pot for lobsters, and one lobster, who knows the way out.
static int Creel(FScene& S,const FSpot& At,uint32 Dye)
{
    const int Id=S.Part(EPart::Prop,85);
    S.Dig(Id,At,0,0,21,34,28);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Cane=Mix(S.Ink.Wood,0xf0cf9a,.5,.85f),Twine(Dye,.9f);
    Plank(Pen,V(0,0,2),V(23,36,3.4),Cane);
    for(int K=-1;K<=1;++K)Pen.Ring(V(0,K*31.,5),21.,1.7,Cane,Q(V::ForwardVector,Quarter),9,4,0.,UE_DOUBLE_PI);
    for(int K=0;K<7;++K)
    {
        const double A=UE_DOUBLE_PI*K/6.;
        Pen.Rod(V(21.*cos(A),-34,5.+21.*sin(A)),V(21.*cos(A),34,5.+21.*sin(A)),1.2,K%2?Twine:Cane,4);
    }
    Pen.Ball(V(0,0,8),V(15,28,12),Coat(0x4a4258,.95f),8);
    for(int K=0;K<2;++K)Pen.Ring(V(0,7,28.+2.6*K),9.-K,1.5,Coat(Hemp,.9f),Q::Identity,10,4);
    Pen.Ball(V(2,-16,30),V(6.5),Twine,8);
    // It is walking, and in no hurry.
    Lobster(Pen.Set(V(46,8,S.Rise(At,46,8)),Q(V::UpVector,.4)),0xe0402f);
    return Id;
}
// A net on the line to dry, with its corks along the foot. It is mostly holes.
static void Netting(const FPen& Pen,V From,V To,double Sag,double Drop,uint32 Twine,uint32 Cork)
{
    constexpr int Wide=9;
    const Coat Thread(Twine,.9f);
    auto Weft=[&](double U,double T)
    {
        const double In=FMath::Clamp(U,0.,1.);
        return FScene::Slung(From,To,Sag,In)-V(0,0,T*Drop*(.72+.28*cos(5.*In)));
    };
    for(int K=-1;K<Wide;++K)for(int Lean:{0,2})
        Limb(Pen,3,3,[&](double T){return Weft((K+Lean+(2.-2.*Lean)*T)/Wide,T);},[](double){return .75;},[&](double){return Thread;});
    Limb(Pen,9,3,[&](double T){return Weft(T,1.);},[](double){return 1.1;},[&](double){return Thread;});
    for(int K=0;K<=Wide;++K)Pen.Ball(Weft(double(K)/Wide,1.),V(3.4,3.4,2.6),Coat(Cork,.6f),6);
}
// The gulls have tried everybody on this coast, and they like him best.
static void ScareGull(FScene& S)
{
    const FSpot Post=S.Spot(-64,-32,S.Roll(-.12,.22)),First=S.Spot(-168,-206),Last=S.Spot(22,-240),Catch=S.Spot(118,-154,.5);
    const FGuise G{S.Round?EHead::Pail:EHead::Buoy,EHat::Sou,S.Round?S.Ink.Hero[0]:0xf7c23au,S.Ink.Hero[1],S.Round?S.Ink.Hero[2]:S.Ink.Hero[0],S.Round?S.Ink.Hero[1]:0xe8a92au,154.,92.,S.Roll(4.,9.),.08};
    const int Id=Scarecrow(S,Post,G);
    const int A=Pole(S,First,188.,S.Ink.Hero[0]),B=Pole(S,Last,182.,S.Ink.Hero[1]);
    const V From=FScene::Out(First,V(0,0,180)),To=FScene::Out(Last,V(0,0,174));
    const int Line=Strand(S,A,From,B,To,14.,0,S.Ink.Set(0),false);
    Creel(S,S.Spot(-186,22,.2),S.Ink.Hero[S.Round+1]);
    const int Box=Crate(S,Catch,V(26,34,18),S.Ink.Hero[(S.Round+1)%3],EFill::Salt);
    S.Offer(-90,196,.35);
    S.Offer(14,216,0.);
    if(!S.Painting)return;
    Netting(S.Plan(Line),From,To,14.,96.,0x3f8f9a,S.Ink.Hero[0]);
    const FPen Pen=S.Pen(Id,Post);
    // He has been given oars, in case it comes to that.
    for(double Side:{-1.,1.})
        Tool(S,Pen.Set(V(7,Side*32.,G.Shoulder-5.+Side*G.Droop*.35),Q(V::ForwardVector,G.Droop/G.Arm-Side*Quarter)),ETool::Oar,56.);
    Gull(Pen.Set(V(0,0,G.Shoulder+70.),Q(V::UpVector,.4)),1.);
    Gull(Pen.Set(V(2,58,G.Shoulder+8.+G.Droop*.6),Q(V::UpVector,-.5)),.95);
    Gull(Pen.Set(V(2,-62,G.Shoulder+8.-G.Droop*.65),Q(V::UpVector,.8)),.9,.4);
    Gull(S.Put(34,-112,1.1),1.,.5);
    Gull(S.Put(70,-126,2.5),.9);
    // They lie across the heap, and each is pressed a little way into the salt.
    const FPen Ice=S.Pen(Box,Catch);
    for(int K=0;K<4;++K)
    {
        const double Y=-21.+13.*K;
        Fish(Ice.Set(V(15,Y,49.9-.038*Y*Y),Q(V::UpVector,S.Toss(-.25,.25))*Q(V::RightVector,Quarter)),31.,0x3f7fb0,0xffc9b8,true);
    }
    Fish(S.Put(54,-104,.9,.8).Set(V::ZeroVector,Q(V::RightVector,Quarter)),26.,0x3f7fb0,0xffc9b8,true);
    Harvest(S,S.Spot(80,10,.05),3,62.,104.,ECrop::Samphire,30.,1.05,.12);
    S.Prints(S.Spot(70,96),S.Spot(340,60),9);
    Strew(S,0,-30,320,28);
}

// A bell of glass on a wooden ring, with something tender asleep in it.
static int Cloche(FScene& S,const FSpot& At,double R,double Tall,ECrop Crop,double Size,bool Lit=false)
{
    const int Id=S.Part(EPart::Glass,95);
    S.Dig(Id,At,0,0,R*.82,R*.82,Tall*.92);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Rib(S.Ink.Trim,.3f,.55f),Pane=Tone(Hue(0xd9f6ff),.06f,0.f,Lit?.3f:.1f),Wood=Mix(S.Ink.Wood,0xf0cf9a,.35,.7f),Earth(0x4e3a48,.95f);
    auto Bell=[&](double A,double T)
    {
        const double B=Quarter*T,Far=R*pow(FMath::Max(0.,cos(B)),.7);
        return V(Far*cos(A),Far*sin(A),9.+(Tall-9.)*sin(B));
    };
    FForm({{-9,R*1.05,Wood},{6,R*1.08,Wood},{10,R*1.03,Wood},{10,R*.93,Wood},{9,R*.9,Earth},{12,0,Earth}}).Draw(Pen,18);
    for(int K=0;K<8;++K)
    {
        Limb(Pen,7,4,[&](double T){return Bell(Lap*K/8.,T);},[](double){return 1.4;},[&](double){return Rib;});
        // Every other pane is off, to let it breathe.
        if(K%2)Skin(Pen,2,6,false,[&](int I,int J){return Bell(Lap*(K+.04+.46*I)/8.,J/6.);},[&](int,int,int,int){return Pane;});
    }
    Pen.Ring(V(0,0,9.+(Tall-9.)*sin(Quarter*.36)),R*pow(cos(Quarter*.36),.7),1.4,Rib,Q::Identity,16,4);
    Pen.Ball(V(0,0,Tall+4.),V(5,5,6),Rib,8);
    Plant(S,Pen.Set(V(0,0,11)),Crop,Size);
    if(R>40.)for(int K=0;K<3;++K)
    {
        const double A=Lap*K/3.+.5;
        Plant(S,Pen.Set(V(R*.52*cos(A),R*.52*sin(A),10),Q(V::UpVector,A)),Crop,Size*.62);
    }
    if(Lit)S.Kit.Kindle(Id,Pen.At(V(0,0,Tall*.45)),17.,0xb39cff);
    return Id;
}
static void Wateringcan(const FPen& Pen,uint32 Dye)
{
    const Coat Zinc(Dye,.35f,.3f),Dark(Soot,.6f);
    FForm({{0,10,Zinc},{1,11,Zinc},{18,10,Zinc},{22,6.4,Zinc},{22,5,Dark},{21,0,Dark}}).Draw(Pen,11);
    Limb(Pen,4,5,FWay{V(9,0,5),V(18,0,13),V(28,0,24)},[](double T){return 2.4-.8*T;},[&](double){return Zinc;});
    Chip(Pen,V(29,0,25.4),V(1,0,.9),5.4,5.4,9,Coat(Brass,.3f,.6f));
    Pen.Ring(V(-8,0,13),9.,1.1,Zinc,Q(V::ForwardVector,Quarter),9,4,Quarter,Quarter*3.);
}
// Under glass it is still last July. She comes over to visit it.
static void CrystalCloches(FScene& S)
{
    const bool Night=S.Round>0;
    const double Big=S.Roll(.94,1.08);
    const FSpot Seat=S.Spot(60,2);
    Cloche(S,S.Spot(-118,-42),58.*Big,112.*Big,Night?ECrop::Caps:ECrop::Iris,Night?1.5:1.65,Night);
    Cloche(S,S.Spot(-26,-164),45.,84.,Night?ECrop::Iris:ECrop::Melon,1.15);
    Cloche(S,S.Spot(-200,-162),38.*Big,70.*Big,ECrop::Berry,1.15);
    Cloche(S,S.Spot(94,-132),33.,58.,Night?ECrop::Kale:ECrop::Pumpkin,.95);
    const int Stool=Stump(S,Seat,21.,40.);
    S.Offer(-96,196,.35);
    S.Offer(10,218,0.);
    if(!S.Painting)return;
    const Coat Stick=Mix(S.Ink.Wood,0xf0cf9a,.6,.8f),Label(S.Ink.Linen,.8f);
    S.Trodden(0,-60,200,160,.55);
    Wateringcan(S.Pen(Stool,Seat).Set(V(0,0,41),Q(V::UpVector,-.7)),S.Ink.Hero[S.Round]);
    // Every bell has a label, and every label has a drawing.
    for(int K=0;K<4;++K)
    {
        const FPen Tag=S.Put(K==0?-34.:K==1?34.:K==2?-146.:140.,K==0?-20.:K==1?-138.:K==2?-134.:-110.,.12*K);
        Tag.Rod(V(0,0,-9),V(0,0,27),1.1,Stick,4);
        Tag.Box(V(1,0,30),V(.8,9,6.5),Label,Cant(-.2));
        Chip(Tag,V(2,0,30.4),V(1,0,.2),4.6,4.6,K%2?8:10,Coat(S.Ink.Hero[K%3],.7f),.5,K);
    }
    Harvest(S,S.Spot(128,-14,.04),2,54.,84.,ECrop::Samphire,28.,.9,.1);
    Sunhat(S.Put(22,52,.3,3.),S.Ink.Hero[2]);
    Boots(S.Put(-20,40,.6),S.Ink.Hero[1],S.Ink.Linen);
    if(!Night)Moth(S.Put(-60,-20,0.,104.),V::ZeroVector,V(.7,.3,.6),9.,0xf39c3c,true);
    S.Prints(S.Spot(340,60),S.Spot(90,40),9);
    Strew(S,0,-30,310,24);
}

// Three wheels, one sail and no brake.
static int Yacht(FScene& S,const FSpot& At,const FDyes& D)
{
    const int Id=S.Part(EPart::Timber,170);
    S.Dig(Id,At,4,0,102,22,46);
    S.Dig(Id,At,16,0,5,5,322);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Body(D.Main,.3f),Stripe(D.Band,.3f),Oak=Mix(S.Ink.Wood,0xf0cf9a,.5,.5f),Iron(0x5b5566,.45f,.5f),Spoke(D.Edge,.5f),Dark(Soot,.8f),Rope(Hemp,.9f);
    FForm({{-98,0,0,Body},{-98,8,13,Body},{-92,11,17,Body},{-92,11,17,Stripe},{-82,12.4,19,Stripe},{-82,12.4,19,Body},{-20,14,22,Body},{50,12,17,Body},{50,12,17,Stripe},{58,11.6,16,Stripe},
        {58,11.6,16,Body},{104,6,7,Body,0.,0.,-5.},{116,0,0,Body,0.,0.,-7.}},2.6).Draw(Pen.Set(V(0,0,34),Q(V::RightVector,Quarter)),14);
    Chip(Pen,V(-42,0,47.4),V::UpVector,13.5,27.,16,Dark);
    Pen.Ball(V(-50,0,48),V(12,12,4),Coat(D.Edge,.9f),8);
    Plank(Pen,V(-72,0,55),V(2.4,14,11),Oak,Cant(-.25));
    Limb(Pen,6,6,FWay{V(-62,-64,25),V(-62,-20,34),V(-62,20,34),V(-62,64,25)},[](double){return 3.4;},[&](double){return Oak;});
    for(double Side:{-1.,1.})
    {
        Wheel(Pen.Set(V(-62,Side*66.,S.Rise(At,-62,Side*66.)+26.)),24.,Iron,Spoke,EHub::Capped,Side);
        Pen.Rod(V(108,Side*4.6,S.Rise(At,108,0)+19.),V(97,Side*4.6,42),1.8,Oak,5);
        Bearing(Pen.Set(V(108,0,S.Rise(At,108,0)+19.),Q(V::ForwardVector,Side<0.?Quarter:-Quarter)),2.7,3.5,7.,Iron);
        Cord(Pen,FWay{V(16,0,314),V(-62,Side*60.,28)},.8,Rope,1);
    }
    Wheel(Pen.Set(V(108,0,S.Rise(At,108,0)+19.)),17.,Iron,Spoke,EHub::Held);
    Cord(Pen,FWay{V(16,0,316),V(110,0,44)},.8,Rope,1);
    Pen.Rod(V(16,0,40),V(16,0,324),3.4,Oak,7);
    Pen.Rod(V(16,0,88),V(-112,0,93),2.3,Oak,6);
    Pen.Ball(V(16,0,327),V(5),Coat(S.Ink.Trim,.35f,.35f),6);
    Cord(Pen,FWay{V(-104,0,92),V(-86,0,70),V(-60,3,50)},.9,Rope,4);
    // The sail is full, whatever the rest of it is doing.
    Skin(S.Air(Id,At),6,9,false,[&](int I,int J)
    {
        const double U=I/6.,T=J/9.,Long=118.*pow(1.-T,.85)+5.;
        return V(13.-Long*U,20.*sin(UE_DOUBLE_PI*U)*sin(UE_DOUBLE_PI*(.16+.8*T)),94.+5.*U+216.*T);
    },[&](int I,int J,int Col,int Row)
    {
        const bool Crest=Row>=3 && Row<=4 && Col>=1 && Col<=3;
        return Loose(Hue(Crest?S.Ink.Trim:Row%3==1?D.Main:Row==8?D.Edge:D.Band),.02+.045*I*(1.-J/9.));
    },ELook::Inlaid);
    return Id;
}
// It stopped a metre short. The wind had dropped, and so had his face.
static void LandYacht(FScene& S)
{
    const FDyes D=S.Ink.Set(S.Round);
    const FSpot Racer=S.Spot(-72,-42,S.Roll(.02,.16)),First=S.Spot(134,-214),Last=S.Spot(190,44),Prize=S.Spot(62,-164);
    Yacht(S,Racer,D);
    const int A=Pole(S,First,206.,S.Ink.Hero[1]),B=Pole(S,Last,200.,S.Ink.Hero[2]);
    const V From=FScene::Out(First,V(0,0,200)),To=FScene::Out(Last,V(0,0,194));
    Strand(S,A,From,B,To,17.,12,S.Ink.Set(S.Round+1),false);
    const int Plinth=Stump(S,Prize,20.,48.);
    Crate(S,S.Spot(-34,-214,.3),V(24,31,18),S.Ink.Hero[(S.Round+2)%3],EFill::Lemon);
    S.Offer(-90,196,.35);
    S.Offer(20,220,0.);
    if(!S.Painting)return;
    const V Way=(Last.P-First.P).GetSafeNormal2D(),Aside(Way.Y,-Way.X,0.);
    S.Lay(2,14,false,[&](int I,int J)
    {
        const V P=FMath::Lerp(First.P,Last.P,.05+.9*J/14.)+Aside*(15.*(I-1));
        return V2(P.X,P.Y);
    },[](int,int){return 2.8;},[&](int,int,int Col,int Row){return Coat((Col+Row)%2?0x2b2f52:0xfffaf0,.9f);},ELook::Inlaid);
    for(double Side:{-1.,1.})Track(S,S.By(Racer,-90,Side*66.),S.By(Racer,-300,Side*66.),6.,7.);
    Track(S,S.By(Racer,92,0),S.By(Racer,-290,0),5.,7.);
    // The cup is a cup.
    Cup(S.Pen(Plinth,Prize),V(0,0,48.4),12.,Brass);
    Boots(S.Put(24,18,.3),0x7a5a6a,S.Ink.Hero[0]);
    Sunhat(S.Put(6,-116,.2,3.),S.Ink.Hero[1]);
    S.Prints(S.Spot(30,34),S.Spot(150,-10),5);
    Gull(S.Put(104,-92,2.7),.95);
    Strew(S,0,-30,320,24);
}

// The neck, the head and the bill of a flamingo in one skin. Neck is the way up from
// the breast. The skull looks along Pitch, which is how steeply that climbs. The bill
// breaks downwards half way, and is black from there on. Whole takes every rib of it.
static void Crook(const FPen& Pen,const FWay& Neck,V Head,double Pitch,double Size,uint32 Dye,int Sides,bool Whole)
{
    // Stops along the neck, closest together where it turns over the breast.
    static constexpr double Fine[]={0.,.14,.247,.317,.387,.5,.65,.817,1.},Few[]={0.,.28,.48,.73,1.};
    // How far ahead of the middle of the skull, and how far over it. Then the half width
    // there, and the reach up and down.
    static constexpr double Bones[7][5]={{-1.6,.2,3.9,3.5,4.8},{2.4,.3,4.2,3.8,4.2},{5.8,-.3,2.9,2.5,3.1},{9.4,-.7,2.3,2.3,2.5},{12.4,-1.7,1.9,2.1,1.9},{15.2,-4.1,1.2,1.2,1.2},{16.8,-7.,0.,0.,0.}};
    const V Ahead(cos(Pitch),0,sin(Pitch)),Over(-sin(Pitch),0,cos(Pitch));
    const int Bends=Whole?8:4;
    TArray<FRib,TInlineAllocator<16>> Ribs;
    TArray<int,TInlineAllocator<16>> Kinds;     // what lies between each rib and the next: skin, horn or the black tip
    for(int J=0;J<=Bends;++J)
    {
        const double T=Whole?Fine[J]:Few[J],R=Size*(3.1+2.3*pow(1.-T,1.5)+2.*FMath::Square(FMath::Max(0.,1.-4.*T)));
        const V At=Neck(T);
        Ribs.Add(FRib{At.X,At.Z,0.,R,R,R});
        Kinds.Add(0);
    }
    for(int J=0;J<7;++J)
    {
        if(!Whole && (J==0 || J==3 || J==5))continue;
        const double* Bone=Bones[J];
        const V At=Head+(Ahead*Bone[0]+Over*Bone[1])*Size;
        Ribs.Add(FRib{At.X,At.Z,0.,Bone[2]*Size,Bone[3]*Size,Bone[4]*Size});
        Kinds.Add(J<2?0:J<4?1:2);
    }
    const int Last=Ribs.Num()-1,Cheek=Last-(Whole?4:2);
    for(int J=0;J<=Last;++J)
    {
        const FRib& From=Ribs[FMath::Max(J-1,0)];
        const FRib& To=Ribs[FMath::Min(J+1,Last)];
        Ribs[J].Lean=atan2(To.Z-From.Z,To.X-From.X);
    }
    const Tint Rose=Hue(Dye);
    Pelt(Pen,Sides,Last,true,[&](int I,int J){return Flank(Ribs[J],Quarter+Lap*I/Sides);},[&](int,int J){return Kinds[J];},[&](int I,int J,int Which)
    {
        if(Which)return Which==1?Tone(Blend(Hue(Cream),Rose,.18),.4f):Coat(Soot,.35f);
        const double Day=.95+.08*sin(Quarter+Lap*I/Sides);
        return Tone(Blend(Dim(Rose,Day),Hue(Cream),J==Cheek?.5:J==Cheek-1?.18:0.),.7f);
    });
    for(double Side:{-1.,1.})
        Pip(Pen,Head+(Ahead*2.3+Over*1.5+V(0,Side*3.55,0))*Size,Over*.24+V(0,Side,0),1.3*Size,1.3*Size,Size,Coat(Soot,.3f),Whole?6:5);
}
// A wooden flamingo. Bow is how far down it is looking for its supper.
static void Flamingo(const FPen& Pen,double Size,double Bow,uint32 Dye)
{
    const Tint Rose=Hue(Dye),Deep=Dim(Rose,.74);
    auto Knot=[&](V Up,V Down){return FMath::Lerp(Up,Down,Bow)*Size;};
    // Tail to breast. The body is one egg, and the neck grows out of the front of it.
    static constexpr FRib Hull[]={{-36.,84.6,.28,0.,0.,0.},{-29.,87.,.28,4.6,2.6,2.2},{-18.,88.6,.24,9.2,8.2,8.2},{-4.,89.,.2,12.2,12.4,12.6},{9.,91.,.28,11.,10.8,12.},{17.,94.,.5,6.4,6.6,7.6},{20.,96.,.6,0.,0.,0.}};
    Skin(Pen,10,6,true,[Size](int I,int J){return Flank(Hull[J],Lap*(I-.5)/10.)*Size;},[&](int I,int J,int,int)
    {
        return Tone(Dim(Blend(Deep,Rose,J/3.),.93+.11*sin(Lap*(I-.5)/10.)),.7f);
    });
    Crook(Pen,FWay{Knot(V(12,0,94),V(13,0,91)),Knot(V(28,0,103),V(31,0,95)),Knot(V(19,0,122),V(40,0,70)),Knot(V(26,0,141),V(39,0,40))},
        Knot(V(31,0,142),V(42,0,33)),Quarter-FMath::Lerp(2.2,2.8,Bow),Size,Dye,7,true);
    // A folded wing, from its tip to the shoulder and from the lower edge up. The long
    // black feathers show at the back, then a deep row, and the short ones lap over both.
    static constexpr double Wing[6][4][3]={{{-35.,2.2,86.},{-35.,2.2,86.},{-35.,2.2,86.},{-35.,2.2,86.}},{{-27.,4.8,83.6},{-28.5,6.4,87.},{-27.5,5.,90.2},{-26.,1.8,90.8}},
        {{-17.,9.,82.8},{-19.5,11.2,88.},{-18.,8.6,93.6},{-16.5,3.,96.2}},{{-6.5,12.2,82.4},{-9.,13.8,88.6},{-7.,10.8,95.8},{-5.5,4.2,99.4}},
        {{4.,11.8,85.},{2.,13.3,91.},{3.,10.6,97.4},{4.,4.4,99.6}},{{10.5,9.,88.4},{11.5,9.,92.4},{11.,8.1,96.8},{10.,4.5,98.8}}};
    const Tint Quills[]={Blend(Deep,Hue(Soot),.74),Deep,Dim(Rose,1.03)};
    for(double Side:{-1.,1.})
        Pelt(Pen,3,5,false,[Size,Side](int I,int J)
        {
            const double* At=Wing[J][Side>0.?I:3-I];
            return V(At[0],Side*At[1],At[2])*Size;
        },[Side](int I,int J)
        {
            const int Up=Side>0.?I:2-I;
            return J==0 || (J==1 && Up==0)?0:J+Up<4?1:2;
        },[&](int,int J,int Which){return Tone(Dim(Quills[Which],J%2?1.05:.94),.7f);});
    // One leg to stand on, and one to spare. How far out, how high, and how thick.
    static constexpr double Stand[][3]={{1.,81.5,3.},{1.,66.,1.9},{.3,45.,1.35},{-.3,40.,2.3},{.3,35.,1.35},{1.,-10.,1.2}},Spare[][3]={{3.,82.,3.},{9.,67.,1.6},{13.,58.5,2.1},{2.,55.2,1.1},{-7.,53.,0.}};
    const Tint Shin=Blend(Rose,Hue(Cream),.4);
    Limb(Pen,5,4,[&](double T){const double* At=Stand[FMath::RoundToInt32(5.*T)];return T<1.?V(At[0],3,At[1])*Size:V(At[0],3,At[1]);},
        [Size](double T){return Stand[FMath::RoundToInt32(5.*T)][2]*Size;},[&](double T){return Tone(FMath::RoundToInt32(5.*T)==3?Deep:Shin,.6f);});
    Limb(Pen,4,4,[Size](double T){const double* At=Spare[FMath::RoundToInt32(4.*T)];return V(At[0],-3.8,At[1])*Size;},
        [Size](double T){return Spare[FMath::RoundToInt32(4.*T)][2]*Size;},[&](double T){return Tone(FMath::RoundToInt32(4.*T)==2?Deep:Shin,.6f);});
}
// Two leaves of reed with a slot to look through. It is a real slot.
static int Blind(FScene& S,const FSpot& At,double Half)
{
    constexpr double Fold=.32;
    const int Id=S.Part(EPart::Timber,110);
    const FSpot Leaves[]={S.By(At,-Half*sin(Fold),-Half*cos(Fold),-Fold),S.By(At,-Half*sin(Fold),Half*cos(Fold),Fold)};
    for(const FSpot& Leaf:Leaves)
    {
        S.Dig(Id,Leaf,0,0,4,Half,96);
        S.Hold(Id,Leaf,V(0,0,135),V(4,Half,17));
    }
    if(!S.Painting)return Id;
    const Coat Cane=Mix(S.Ink.Wood,0xf0cf9a,.35,.85f),Twine(S.Ink.Hero[1],.85f);
    for(const FSpot& Leaf:Leaves)
    {
        const FPen Pen=S.Pen(Id,Leaf);
        auto Stalk=[&](int,int,int Col,int Row){return Tone(Dim(Blend(Hue(S.Ink.Dry),Hue(0x8fb79a),.5*(Col%3)),.78+.09*((Col*5+Row)%4)),.9f);};
        Skin(Pen,20,2,false,[&](int I,int J)
        {
            const double Y=Half*(I/10.-1.);
            return V(1.4*sin(2.2*I),Y,J==0?S.Rise(Leaf,0,Y)-8.:J==1?48.:93.+2.5*sin(3.7*I));
        },Stalk,ELook::Inlaid);
        Skin(Pen,20,1,false,[&](int I,int J){return V(1.4*sin(2.2*I),Half*(I/10.-1.),J?151.+8.*sin(5.1*I):119.+2.*sin(4.3*I));},Stalk,ELook::Inlaid);
        for(double Side:{-1.,1.})
        {
            Pen.Rod(V(-3,Side*(Half-3.),S.Rise(Leaf,0,Side*Half)-14.),V(-3,Side*(Half-3.),157),3.,Cane,6);
            for(double Up:{20.,88.,124.,144.})Pen.Rod(V(Side*3.,-Half+2.,Up),V(Side*3.,Half-2.,Up),1.5,Up==88.?Twine:Cane,4);
        }
    }
    return Id;
}
// Rule one of watching flamingos is to look like a flamingo.
static void FlamingoHide(FScene& S)
{
    const FSpot Wall=S.Spot(-66,-40,S.Roll(-.06,.12)),Seat=S.Spot(-140,-28);
    const FSpot Flock[]={S.Spot(68,-72,2.6),S.Spot(132,-6,-2.3),S.Spot(146,-140,1.9)};
    const int Screen=Blind(S,Wall,62.);
    const int Decoys=S.Part(EPart::Prop,95);
    for(const FSpot& Each:Flock)S.Dig(Decoys,Each,0,0,10,9,90);
    const int Stool=Stump(S,Seat,19.,40.);
    Pack(S,S.Spot(-196,-120,.4),S.Round);
    Crate(S,S.Spot(-20,-206,.3),V(24,30,18),S.Ink.Hero[1],EFill::Lemon);
    S.Offer(-108,198,.35);
    S.Offer(14,216,0.);
    if(!S.Painting)return;
    for(int K=0;K<3;++K)Flamingo(S.Pen(Decoys,Flock[K]),1.1-.09*K,K==1?1.:K==2?.0:.12,K==1?0xffa79a:0xff7f86);
    // One of them is not made of wood. It would rather you did not say which.
    Flamingo(S.Put(88,64,-1.2),1.,S.Round?1.:0.,0xff9a94);
    const FPen Pen=S.Pen(Screen,Wall);
    const Coat Dark(Soot,.4f),Gold(Brass,.3f,.6f);
    FForm({{-24,3.4,Dark},{-6,3.6,Dark},{-6,4.2,Gold},{14,4.8,Gold},{14,0,Coat(0x9fd8e0,.1f)}}).Draw(Pen.Set(V(0,4,101),Q(V::RightVector,Quarter)),9);
    for(int K=0;K<4;++K)
    {
        const double Y=-58.+37.*K;
        Spray(S,Pen,V(-1.-.33*FMath::Abs(Y),Y,146),V(.1,0,1),4,24.,.5,2.2,Coat(0xff7f86,.8f),Coat(0xffd2c8,.8f));
    }
    // The hat has a neck and a face of its own.
    const FPen Hat=S.Pen(Stool,Seat).Set(V(0,0,41),Q(V::UpVector,.5));
    Sunhat(Hat,0xff7f86);
    Crook(Hat,FWay{V(6,0,18),V(17,0,27),V(9,0,42),V(19,0,50)},V(23,0,50.6),Quarter-2.2,.82,0xff8f92,6,false);
    S.Trodden(-120,-40,110,110,.6);
    Books(S,S.Put(-132,28,.4),2);
    Cup(S.Put(-104,32),V::ZeroVector,5.,S.Ink.Hero[0]);
    Harvest(S,S.Spot(196,-66,.05),2,58.,92.,ECrop::Samphire,30.,1.,.2);
    S.Litter(12,90,-60,120,0xff7f86,0xffd2c8,7.,6,.4);
    Strew(S,20,-40,320,22);
}

// ---- Moonlit Marsh.

// Reeds, with a bulrush or two in the middle of them.
static void Reeds(const FScene& S,const FPen& Pen,double Tall)
{
    Spray(S,Pen,V(0,0,-5),V::UpVector,8,Tall,.2,2.3,Coat(0x2c6a60,.85f),Coat(0xa4dca0,.85f));
    for(int K=0;K<2;++K)
    {
        const V Tip(S.Toss(-9.,9.)+6.*K,S.Toss(-9.,9.),Tall*S.Toss(.82,1.05));
        Cord(Pen,FWay{V(K*5.,0,-5),Tip},.8,Coat(0x5f8a5a,.85f),1);
        Pen.Ball(Tip,V(2.6,2.6,8.5),Coat(0x6b4034,.9f),6);
    }
}
// Fireflies. They are cloth as far as the wind is concerned.
static void Sparks(const FScene& S,double X,double Y,double Radius,int Count)
{
    const FPen Air=S.Sky(S.Carpet);
    for(int K=0;K<Count;++K)
    {
        const double A=S.Toss(0.,Lap),Far=Radius*S.Toss(.25,1.);
        Air.Ball(S.Spot(X+Far*cos(A),Y+Far*sin(A)).P+V(0,0,S.Toss(34.,150.)),V(1.8),Loose(Hue(K%3?0xd8ff8a:0x9dffe0),.8,.8),4);
    }
}
// A frog sitting up with its knees out, looking along +X.
static void Frog(const FPen& Pen,double Size,uint32 Dye,bool Hat)
{
    const Coat Skin0(Dye,.35f),Pale=Tone(Blend(Hue(Dye),Hue(0xfff6d0),.7),.4f),Dark(Soot,.2f),Eye(0xffd86a,.2f);
    // Rump to snout. The pale throat meets the skin along the mouth, which the
    // Lift of the last few ribs turns up into a smile.
    static constexpr FRib Ribs[]={{-9.6,4.,.45,0.,0.,0.},{-8.,4.5,.45,4.7,3.1,3.3},{-4.2,5.9,.38,7.3,4.9,5.},{.6,7.6,.28,7.9,5.2,5.6},
        {5.2,9.,.12,7.7,4.6,5.2,.42},{8.9,9.2,-.06,6.9,3.7,4.4,.16},{11.5,8.9,-.2,4.9,2.5,3.1,-.06},{12.9,7.7,-.3,0.,0.,0.}};
    static constexpr FRib Haunch[]={{-9.4,2.9,.2,0.,0.,0.},{-7.6,3.7,.25,2.2,2.9,2.7},{-3.4,4.5,.2,3.1,4.1,3.9},{1.2,4.9,.05,2.5,3.2,3.2},{4.4,4.5,-.2,0.,0.,0.}};
    auto Body=[Size](int I,int J){return Flank(Ribs[J],Lap*(I-.5)/10.)*Size;};
    Pelt(Pen,10,7,true,Body,[](int I,int J){return I>5 && J>0?1:0;},[&](int I,int J,int Which)
    {
        // A few soft blotches down the back.
        const double Mark=(I*3+J*5)%7<2?.78:1.;
        return Which?Pale:Tone(Dim(Hue(Dye),Mark*(.95+.08*sin(Lap*(I-.5)/10.))),.35f);
    });
    const V Grin[]={Body(0,4),Body(0,5),Body(0,6),Body(0,7),Body(6,6),Body(6,5),Body(6,4)};
    Stroke(Pen,Grin,V(4,0,9)*Size,.34*Size,Tone(Dim(Hue(Dye),.32),.4f));
    for(double Side:{-1.,1.})
    {
        // A lid with the eye let into its outer side, and a pupil that lies flat.
        const V Look(.62,Side*.74,.26),Orb(6.48,Side*4.57,12.95);
        FForm({{-1.2*Size,3.1*Size,Skin0},{1.6*Size,2.8*Size,Skin0},{3.6*Size,0.,Skin0}})
            .Draw(Pen.Set(V(6.4,Side*4.4,12.6)*Size,Q::FindBetweenNormals(V::UpVector,V(.2,Side*.42,.885).GetSafeNormal())),8);
        Pip(Pen,(Orb+Look*2.5)*Size,Look,1.85*Size,1.75*Size,.85*Size,Eye);
        Pip(Pen,(Orb+Look*3.12)*Size,Look,1.2*Size,.6*Size,.35*Size,Dark,6);
        Pip(Pen,(Orb+Look*3.15+V(0,0,.8))*Size,Look,.42*Size,.42*Size,.2*Size,Spark(),5);
        // Folded hind legs with the knees out, and a hand on either side of the chin.
        Skin(Pen.Set(V(0,Side*7.7,0)*Size,Q(V::UpVector,Side*.16)),8,4,true,[Size](int I,int J){return Flank(Haunch[J],Lap*(I-.5)/8.)*Size;},
            [&](int I,int,int,int){return Tone(Dim(Hue(Dye),.94+.08*sin(Lap*(I-.5)/8.)),.35f);});
        Toes(Pen,Side,Size,V(.6,10.4,2.),{V(7.4,8.7,.3),V(4.9,9.9,.5),V(8.2,10.9,.3),V(4.8,11.2,.5),V(6.6,12.6,.3),V(-.6,11.8,.2),V(-3.6,10.4,.2),V(-.6,9.,.2)},Skin0);
        Limb(Pen,2,5,FWay{V(5.2,Side*5.4,6.8)*Size,V(8.2,Side*7.7,4.2)*Size,V(8.9,Side*6.9,1.)*Size},
            [Size](double T){return (1.7-.5*T)*Size;},[&](double){return Skin0;});
        Toes(Pen,Side,Size,V(9.,6.9,1.4),{V(11.7,5.2,.25),V(10.6,6.5,.4),V(12.6,7.2,.25),V(10.5,7.6,.4),V(11.2,9.,.25),V(7.9,6.9,.3)},Skin0);
    }
    if(!Hat)return;
    const Coat Felt(0x4a2f78,.85f),Band(Brass,.4f,.4f);
    FForm({{0,8.5*Size,Felt},{1.*Size,8.8*Size,Felt},{1.4*Size,4.8*Size,Felt},{1.4*Size,4.9*Size,Band},{3.*Size,4.5*Size,Band},{3.*Size,4.4*Size,Felt},{9.*Size,2.2*Size,2.2*Size,Felt,0.,0.,-1.},{15.*Size,0,0,Felt,0.,0.,-4.}})
        .Draw(Pen.Set(V(5,0,15.6)*Size,Cant(-.12,.1)),10);
}

// Keel up on two trestles, laid across the view. Near is the side of it that
// faces the path.
static int Punt(FScene& S,const FSpot& At,double Half,const FDyes& D,bool Lit)
{
    const int Id=S.Part(EPart::Timber,180);
    for(double Side:{-1.,1.})S.Dig(Id,At,Side*Half*.62,0,6,37,88);
    S.Hold(Id,At,V(0,0,105),V(Half*.94,41,17));
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.15,.85f),Keel(D.Edge,.5f),Zinc(Tin,.35f,.5f),Dark(Soot,.7f);
    const double Near=-S.Hand;
    auto Hull=[Half](double U,double A)     // along it, and over from one gunwale to the other
    {
        const double Beam=3.+42.*FMath::Sqrt(FMath::Max(0.,1.-pow(FMath::Abs(U),3.2)));
        return V(Half*U,Beam*cos(A),90.-10.*U*U+(33.-8.*U*U)*pow(FMath::Max(0.,sin(A)),.62));
    };
    Skin(Pen,10,14,false,[&](int I,int J){return Hull(J/7.-1.,UE_DOUBLE_PI*I/10.);},[&](int,int,int Col,int Row)
    {
        const int Strake=FMath::Min(Col,9-Col);
        return Tone(Dim(Hue(Strake==0?D.Band:Strake==3 && Row%5==2?S.Ink.Dry:D.Main),.86+.05*((Strake*3+Row/3)%4)),.55f);
    },ELook::Inlaid);
    Limb(Pen,10,4,[&](double T){return Hull(1.92*T-.96,Quarter)+V(0,0,1.6);},[](double){return 3.;},[&](double){return Keel;});
    for(int K=0;K<2;++K)
    {
        const V On=Hull(-.3+.62*K,Quarter+Near*-.8);
        Chip(Pen,On+V(0,Near*.6,.6),V(0,Near*.8,1),14.-3.*K,9.,4,Zinc,1.,.78);
        for(int N=0;N<4;++N)Pen.Ball(On+V((N&1?7.:-7.)*(1.-.2*K),Near*(1.+(N&2?2.6:-2.6)),1.6-(N&2?3.:-3.)),V(1.),Dark,4);
    }
    for(double Side:{-1.,1.})
    {
        const double X=Side*Half*.62;
        for(double Foot:{-1.,1.})Pen.Rod(V(X,Foot*40.,S.Rise(At,X,Foot*40.)-9.),V(X,Foot*-20.,96),3.2,Wood,6);
        Pen.Rod(V(X,-37,90),V(X,37,90),3.,Wood,6);
    }
    Pen.Rod(V(Half*.26,Near*43.,92),V(Half*.26,Near*43.,85),.8,Dark,3);
    Lantern(S,Id,Pen,V(Half*.26,Near*43.,86),9.5,0xffc070,Lit?.9f:0.f,Lit);
    return Id;
}
// The roof leaks, but it used to do that the other way up.
static void OverturnedPunt(FScene& S)
{
    const bool Awake=S.Round>0;
    const FSpot Roof=S.Spot(-114,-48,Quarter+S.Roll(-.14,.14)),Fire=S.Spot(76,-42);
    const int Boat=Punt(S,Roof,152.,S.Ink.Set(S.Round?0:2),!Awake);
    Hearth(S,Fire,Awake,ECook::Pan);
    Log(S,S.Spot(80,-164,1.4),58.,16.,S.Round);
    Creel(S,S.Spot(168,-84,.5),S.Ink.Hero[2]);
    Basket(S,S.Spot(-10,-240),25.,40.,EFill::Cap,true);
    S.Offer(-84,208,.35);
    S.Offer(20,220,0.);
    if(!S.Painting)return;
    const double Near=-S.Hand;
    const FPen Pen=S.Pen(Boat,Roof);
    S.Trodden(30,-50,190,150,.75);
    Bedding(Pen.Set(V(-2,0,S.Rise(Roof,-2,0)+4.)),S.Ink.Hero[1],S.Ink.Trim,S.Ink.Linen);
    Tool(S,Pen.Set(V(100,Near*68.,S.Rise(Roof,100,Near*68.)),Cant(0.,Near*-.25)),ETool::Oar,112.);
    for(int K=0;K<4;++K)Fish(Pen.Set(V(-92.+17.*K,Near*44.,87.),Q(V::UpVector,Quarter+S.Toss(-.3,.3))),29.+4.*(K%3),K%2?0x3f6f9a:0x5a4f8a,0xf6c9a8);
    Boots(S.Put(-26,-96,.3),0x5a4048,S.Ink.Hero[0]);
    Cup(S.Put(118,-104),V::ZeroVector,5.,S.Ink.Hero[1]);
    for(int K=0;K<7;++K)Reeds(S,S.Put(-216.+9.*sin(2.*K),-196.+52.*K,K),S.Toss(88.,124.));
    Frog(S.Put(40,34,.8),1.,0x7fc25a,false);
    Sparks(S,-20,-20,260,9);
    Strew(S,0,-30,320,26);
}

// A bed sheet with a lamp in front of it. They come from all over the marsh.
static int Lightsheet(FScene& S,const FSpot& At,double Half)
{
    const int Id=S.Part(EPart::Timber,120);
    for(double Side:{-1.,1.})S.Dig(Id,At,0,Side*Half,5,5,186);
    S.Hold(Id,At,V(0,0,117),V(4,Half-4.,55));
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.15,.85f),Line(Hemp,.9f);
    for(double Side:{-1.,1.})
    {
        const double Y=Side*(Half+34.);
        Pen.Rod(V(0,Side*Half,S.Rise(At,0,Side*Half)-16.),V(0,Side*Half,186),4.,Wood,6);
        Pen.Ball(V(0,Side*Half,190),V(5.5),Coat(S.Ink.Trim,.4f,.3f),6);
        for(double X:{-52.,52.})Cord(Pen,FWay{V(0,Side*Half,180),V(X,Y,S.Rise(At,X,Y)-2.)},.9,Line,1);
    }
    Pen.Rod(V(0,-Half-9.,175),V(0,Half+9.,175),2.2,Wood,5);
    auto Glare=[](double U,double T){return FMath::Exp(-1.7*U*U-3.2*FMath::Square(T-.7));};
    Skin(Pen,12,8,false,[&](int I,int J)
    {
        const double U=I/6.-1.,T=J/8.;
        return V(3.*sin(5.*U+T)*(1.-T),U*(Half-7.),62.+112.*T-(J==8 && I%3?3.:0.));
    },[&](int I,int J,int,int)
    {
        const double Near=Glare(I/6.-1.,J/8.);
        return Tone(Blend(Hue(0xd9c4cf),Hue(0xfff3d2),Near),.9f,0.f,float(.5*Near));
    });
    constexpr uint32 Wings[]={0xf2a53a,0x8a4fd0,0x23a99b,0xf8e6c4,0xe85a8a};
    for(int K=0;K<15;++K)
        Moth(Pen,V(4.+.4*K,S.Toss(18.-Half,Half-18.),S.Toss(76.,162.)),V(1,0,0),S.Toss(5.5,12.),Wings[K%5]);
    Pen.Rod(V(0,0,175),V(36,0,184),1.7,Wood,5);
    Pen.Rod(V(36,0,185),V(36,0,176),.8,Coat(Soot,.6f),3);
    Lantern(S,Id,Pen,V(36,0,177),12.,0xffdc8e,1.f);
    return Id;
}
// Forty-one kinds so far. The forty-second is on the hat.
static void MothSheet(FScene& S)
{
    const FSpot Wall=S.Spot(-118,-38,S.Roll(-.06,.14)),Seat=S.Spot(64,-26),Bag=S.Spot(-10,-204,-.4);
    Lightsheet(S,Wall,96.);
    const int Stool=Stump(S,Seat,20.,42.);
    Log(S,S.Spot(92,-136,1.15),54.,16.,S.Round);
    const int Kit0=Pack(S,Bag,S.Round+1);
    Crate(S,S.Spot(-190,-184,.2),V(25,32,18),S.Ink.Hero[0],EFill::Leaf);
    S.Offer(-88,198,.35);
    S.Offer(20,218,0.);
    if(!S.Painting)return;
    S.Trodden(10,-50,195,155,.6);
    S.Rug(S.Spot(-18,-30,.1),52,66,EWeave::Star,S.Ink.Set(1),6,7);
    // The book is open at a page with three wings on it.
    const FPen Desk=S.Pen(Stool,Seat).Set(V(0,0,43),Q(V::UpVector,.5));
    for(double Side:{-1.,1.})Desk.Box(V(0,Side*7.8,1.6),V(10,8,.9),Coat(0xfbf0d8,.95f),Cant(0.,Side*.14));
    Chip(Desk,V(0,-7,3.2),V(0,.1,1),4.6,3.6,6,Coat(0x8a4fd0,.9f),.45,.3);
    Chip(Desk,V(1,8,3.2),V(0,-.1,1),4.2,3.4,6,Coat(0xf2a53a,.9f),.45,1.2);
    Tool(S,S.Pen(Kit0,Bag).Set(V(28,16,-3),Cant(-.12,.1)),ETool::Net,138.);
    const FPen Brim=S.Put(6,6,.4,5.);
    Sunhat(Brim,S.Ink.Hero[2]);
    // It has settled, and lies along the slope of the crown.
    Moth(Brim,V(12,8,19.5),V(.44,.29,1.),9.,0xe85a8a);
    for(int K=0;K<5;++K)
    {
        const double Turn=1.3*K;
        Moth(S.Put(-64.+22.*K,-60.+38.*sin(2.1*K),0.,S.Toss(112.,186.)),V::ZeroVector,V(cos(Turn),sin(Turn),.5),S.Toss(6.,10.),K%2?0xf8e6c4:0xf2a53a,true);
    }
    Cup(S.Put(52,-84),V::ZeroVector,5.,S.Ink.Hero[1]);
    for(int K=0;K<4;++K)Reeds(S,S.Put(-214.,-112.+58.*K,K),S.Toss(84.,112.));
    Strew(S,0,-30,310,24);
}

// A toadstool of the sort that can be sat on. It has been asked. The small ones make do
// with a cone, but this one is met face to face, so it has a thick cap that rolls in at
// the rim, gills to look up at and a foot that grips the ground.
static int Toadseat(FScene& S,const FSpot& At,double R,double Tall,uint32 Crown,uint32 Edge)
{
    const int Id=S.Part(EPart::Prop,110);
    S.Dig(Id,At,0,0,R*.76,R*.76,Tall*.94+R*.46);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Tint Flesh=Hue(0xe6d8ee),Gleam=Blend(Flesh,Hue(0x9dffe0),.6);
    // As many sides as keep a facet of the rim near a hand's breadth.
    const int Sides=2*FMath::RoundToInt32(1.9*FMath::Sqrt(R));
    // It grew a little out of true, and more so towards the rim.
    auto Warp=[R](double A,double Far,double Up)
    {
        const double Out=FMath::Square(Far/R),Wide=Far*(1.+.018*Out*sin(3.*A+.1*R));
        return V(Wide*cos(A),Wide*sin(A),Up+.02*R*Out*sin(2.*A+.4));
    };
    // The top of the cap by bearing, and by the climb from the rim to the crown.
    auto Dome=[&](double A,double B){return Warp(A,R*cos(B),Tall*.94+.57*R*pow(sin(B),.9));};

    FForm({{-8.,R*.375,R*.375,Tone(Dim(Flesh,.84),.8f),.07},{Tall*.08,R*.32,R*.32,Tone(Dim(Flesh,.92),.8f),.05},{Tall*.28,R*.235,R*.235,Tone(Flesh,.8f),.02},
        {Tall*.58,R*.205,Tone(Flesh,.8f)},{Tall*.94,R*.265,Tone(Dim(Flesh,.8),.8f)}},2.,5).Draw(Pen,15);
    // The gills run from inside the stalk to inside the lip, so both of their ends are out of
    // sight. Every other line hangs lower than its neighbours, and is the brighter one.
    Skin(Pen,2*Sides,1,true,[&](int I,int J)
    {
        return Warp(.5*Lap*I/Sides,R*(J?.93:.2),Tall*(J?.868:.925)+R*(I%2?.022:-.02));
    },[&](int I,int J,int,int)
    {
        if(I%2)return Tone(Dim(Blend(Gleam,Hue(0x2f8f86),.5),J?.9:.7),.6f,0.f,.2f);
        return Tone(Dim(Gleam,J?1.05:.8),.6f,0.f,.38f);
    });
    // One skin, from the gills round the lip and over the shoulder to the crown.
    Skin(Pen,Sides,8,true,[&](int I,int J)
    {
        constexpr double Lip[][2]={{.892,.9},{.935,.84},{.981,.869},{1.,.94}},Climb[]={.24,.52,.82,1.14,Quarter};
        const double A=Lap*I/Sides;
        return J<4?Warp(A,R*Lip[J][0],Tall*Lip[J][1]):Dome(A,Climb[J-4]);
    },[&](int,int J,int,int)
    {
        constexpr double Ripe[]={0.,0.,0.,0.,.16,.55,1.,1.,1.},Day[]={.62,.74,.92,1.,1.,1.,1.,1.04,1.06};
        return Tone(Dim(Blend(Hue(Edge),Hue(Crown),Ripe[J]),Day[J]),.4f);
    });
    // Warts, each lying on the slope where it grew.
    for(int K=0;K<8;++K)
    {
        const double A=2.4*K,B=K<5?.738:1.245,Size=R*.12*S.Toss(.75,1.2);
        const V Out=((Dome(A+.01,B)-Dome(A-.01,B))^(Dome(A,B+.01)-Dome(A,B-.01))).GetSafeNormal();
        Pip(Pen,Dome(A,B)-Out*(.18*Size),Out,Size,.9*Size,.62*Size,Coat(Cream,.5f));
    }
    return Id;
}
// He grew the hat himself.
static void MushroomWard(FScene& S)
{
    const FSpot Post=S.Spot(-64,-34,S.Roll(-.12,.24));
    const FGuise G{S.Round?EHead::Moon:EHead::Cap,S.Round?EHat::Felt:EHat::Bare,S.Ink.Hero[S.Round?1:2],S.Ink.Linen,S.Ink.Hero[0],S.Round?S.Ink.Hero[2]:0xe0484au,150.,82.,S.Roll(3.,8.),.09};
    const int Id=Scarecrow(S,Post,G);
    const double Big=S.Roll(.9,1.1);
    Toadseat(S,S.Spot(74,-184),37.,34.,S.Ink.Hero[1],0xe0c4ff);
    Toadseat(S,S.Spot(-190,-138),52.*Big,74.*Big,S.Round?0x2f9fb0:0xd8404a,S.Ink.Linen);
    Basket(S,S.Spot(-186,26),27.,44.,EFill::Cap,true);
    S.Offer(-92,192,.35);
    S.Offer(14,216,0.);
    if(!S.Painting)return;
    Harvest(S,S.Spot(78,2,.06),3,66.,102.,ECrop::Caps,38.,1.1,.14);
    const FPen Pen=S.Pen(Id,Post);
    Lantern(S,Id,Pen,V(10,-74,G.Shoulder-14.-G.Droop*.9),9.5,S.Round?0xffc070:0x7dffd0,.85f);
    Bird(Pen.Set(V(2,56,G.Shoulder+7.+G.Droop*.6),Q(V::UpVector,-.4)),1.05,0x4a3f78,0x9d8fd0,0xf2c14e);
    Frog(S.Put(42,-104,.7),1.1,0x7fc25a,false);
    Moth(S.Put(-20,-74,0.,120.),V::ZeroVector,V(.8,-.3,.5),8.,0xf2a53a,true);
    S.Prints(S.Spot(330,110),S.Spot(-10,84),10);
    Sparks(S,20,-20,230,8);
    Strew(S,0,-20,310,28);
}

// A bed sheet, a broom handle and two buttons. That is all it is. Probably.
static int Ghost(FScene& S,const FSpot& At,double Tall)
{
    const int Id=S.Part(EPart::Prop,90);
    S.Dig(Id,At,0,0,12,17,Tall-4.);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At),Sheet=S.Air(Id,At);
    const Coat Wood=Mix(S.Ink.Wood,Cream,.2,.85f),Dark(0x2a1f45,.6f),Lit=Tone(Hue(0x9dffe0),.4f,0.f,.9f);
    auto Hung=[](double Sway){return Loose(Blend(Hue(0xf6f2ff),Hue(0xc9c2f0),Sway*2.2),Sway,.03);};
    Pen.Rod(V(0,0,-16),V(0,0,Tall-6.),3.2,Wood,6);
    Pen.Rod(V(0,-50,Tall*.71),V(0,50,Tall*.73),2.3,Wood,5);
    FForm({{Tall*.1,40,50,Hung(.36),.17},{Tall*.28,32,42,Hung(.24),.13},{Tall*.54,23,33,Hung(.1),.08},{Tall*.74,17,25,Hung(.03),.03},{Tall*.83,14,16,Hung(0.)},{Tall*.93,13.4,14.4,Hung(0.)},
        {Tall*.99,8,9,Hung(0.)},{Tall+2.,0,0,Hung(0.)}},2.,7).Draw(Sheet,21);
    for(double Side:{-1.,1.})
    {
        Limb(Sheet,6,7,FWay{V(0,Side*12.,Tall*.75),V(3,Side*36.,Tall*.76),V(9,Side*56.,Tall*.69),V(12,Side*62.,Tall*.6)},[](double T){return T>.98?0.:9.+4.*T;},[&](double T){return Hung(.02+.2*T);});
        Pen.Ball(V(13.4,Side*5.8,Tall*.905),V(2.4,3.4,4.8),Dark,8);
        Pen.Ball(V(15.2,Side*5.6,Tall*.908),V(1.1,1.4,2.),Lit,6);
    }
    Pen.Ball(V(14.6,0,Tall*.855),V(1.8,2.8,3.6),Dark,8);
    return Id;
}
// So far in the story, the ghost was only a sheet. Nobody has told the sheet.
static void GhostCircle(FScene& S)
{
    const bool Late=S.Round>0;
    const FSpot Fire=S.Spot(58,-46),Seat=S.Spot(150,-112);
    const double Sly=S.Roll(-.14,.14);
    // By the second telling it has come round to the other side of the fire.
    Ghost(S,Late?S.Spot(48,-226,1.45+Sly):S.Spot(-142,-52,Sly),S.Roll(172.,186.));
    Hearth(S,Fire,!Late,ECook::Sticks);
    Log(S,S.Spot(54,-160,1.5),62.,17.,S.Round);
    Log(S,S.Spot(-58,-46,.04),62.,17.,S.Round+1);
    const int Stool=Stump(S,Seat,20.,40.);
    Pack(S,S.Spot(-158,-190,.4),S.Round+2);
    S.Offer(-92,194,.35);
    S.Offer(14,216,0.);
    if(!S.Painting)return;
    S.Trodden(40,-60,185,160,.8);
    S.Rug(S.Spot(-10,34,.12),44,36,EWeave::Patch,S.Ink.Set(S.Round),6,5);
    Lute(S.Put(-26,-84,.05).Set(V::ZeroVector,Cant(-.3)),0xd98a4a);
    Cup(S.Pen(Stool,Seat),V(3,2,41),5.,S.Ink.Hero[2]);
    Cup(S.Put(8,-104),V::ZeroVector,5.,S.Ink.Hero[1]);
    // Somebody left in a hurry, and in one boot.
    Boots(S.Put(6,10,.3),0x5a4048,S.Ink.Hero[0]);
    S.Prints(S.Spot(80,24),S.Spot(350,110),7);
    for(int K=0;K<5;++K)Reeds(S,S.Put(-226.+8.*K,-120.+44.*K,K),S.Toss(84.,118.));
    Sparks(S,-20,-30,250,7);
    Strew(S,0,-30,320,26);
}

// A bubble, darker round its foot. Every ring is half a step on from the last, which
// makes it rounder than its eight sides. One that is Afloat has no underside.
static void Bubble(const FPen& Pen,V Mid,double R,Coat Paint,bool Afloat)
{
    static constexpr double Dome[]={-.3,.55,Quarter},Ball[]={-Quarter,-.46,.46,Quarter};
    const double* Climb=Afloat?Dome:Ball;
    Skin(Pen,8,Afloat?2:3,true,[&](int I,int J)
    {
        const double A=Lap*(I+.5*J)/8.,B=Climb[J];
        return Mid+V(cos(A)*cos(B),sin(A)*cos(B),sin(B))*R;
    },[&](int,int J,int,int){return Coat(Dim(Paint.Color,J?1.06:.72),Paint.Rough);});
}
// It is soup on Tuesdays.
static int Cauldron(FScene& S,const FSpot& At)
{
    const int Id=S.Part(EPart::Masonry,190);
    S.Dig(Id,At,0,0,41,41,86);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Coat Iron(0x3a3350,.45f,.5f),Lip(0x5f5578,.4f,.5f),Brew=Tone(Hue(0x5fe08a),.15f,0.f,.6f),Froth=Tone(Hue(0xbaffc4),.2f,0.f,.8f),Coal=Tone(Hue(0xff5a1e),.9f,0.f,.5f);
    const Coat Sooty(Dim(Iron.Color,.62),.8f,.3f),Worn(Dim(Lip.Color,1.4),.3f,.5f);
    constexpr int Sides=28;
    // One casting, black from the fire below. The lip is a roll, rubbed bright on top.
    FForm({{14,14,Sooty},{18.5,31,Sooty},{30,43,Iron},{42,48.6,Iron},{55,50,Iron},{68.5,46.4,Iron},{76.6,41.6,Iron},
        {76.6,41.6,Lip},{81.2,46.8,Lip},{85.4,47,Worn},{87.4,44.4,Worn},{86,41.2,Lip},{80,38.8,Iron}}).Draw(Pen,Sides);
    // It was last stirred to the right, and the froth still trails round in two arms.
    Skin(Pen,Sides,3,true,[&](int I,int J)
    {
        constexpr double Far[]={38.9,29.,15.,0.},Up[]={80.,80.7,81.1,80.7};
        const double A=Lap*I/Sides;
        return V(Far[J]*cos(A),Far[J]*sin(A),Up[J]);
    },[&](int I,int J,int,int)
    {
        const double Arm=.5+.5*cos(2.*Lap*I/Sides-1.3*J);
        return J==0?Froth:Coat(Blend(Brew.Color,Froth.Color,J==3?.2:.75*Arm*Arm),.15f);
    });
    for(int K=0;K<4;++K)
    {
        const double A=Lap*K/4.+.4,X=36.*cos(A),Y=36.*sin(A);
        Pebble(S,Pen,V(X,Y,S.Rise(At,X,Y)+8.),S.Toss(13.,16.),S.Ink.Stone);
        Pen.Rod(V(58.*cos(A+.8),58.*sin(A+.8),5),V(10.*cos(A+.8),10.*sin(A+.8),11),4.6,Mix(S.Ink.Wood,Soot,.4,.9f),6);
        Pen.Ball(V(19.*cos(A+.8),19.*sin(A+.8),8),V(9,9,5),Coal,6);
    }
    // Each handle is a ring through a cast lug, and lies against the belly. The ring is
    // open where the lug covers it.
    for(double Side:{-1.,1.})
    {
        FForm({{0,4.4,Iron},{3.4,3.5,Iron},{6.,3.,Lip},{7.2,0,Lip}}).Draw(Pen.Set(V(0,Side*43.8,67.8),Q(V::ForwardVector,Side*(.35-Quarter))),7);
        Pen.Ring(V(0,Side*49.4,60),9.,1.7,Lip,Q(V::ForwardVector,Quarter+Side*.2),12,5,Quarter+.24,Quarter+Lap-.24);
    }
    for(int K=0;K<11;++K)
    {
        const double A=2.4*K,Far=K<8?33.*FMath::Sqrt((K+.5)/8.):S.Toss(0.,20.),Up=K<8?81.:102.+22.*(K-8);
        Bubble(Pen,V(Far*cos(A),Far*sin(A),Up),K<8?S.Toss(3.,6.5):S.Toss(2.,3.6),K%3?Froth:Brew,K<8);
    }
    Pen.Rod(V(14,-8,78),V(40,-30,134),2.1,Mix(S.Ink.Wood,0xf0cf9a,.4,.7f),6);
    S.Kit.Kindle(Id,Pen.At(V(0,0,106)),24.,0x86ffb0);
    return Id;
}
// Stir left for sleep and right for frogs. The page after that is missing.
static void BrewCamp(FScene& S)
{
    const FSpot Shelf=S.Spot(-158,-44,S.Roll(-.04,.16)),Post=S.Spot(-6,-234),Seat=S.Spot(104,-92);
    const int Trays=Rack(S,Shelf,86.,0xc98a4a,0x5f8f5a,0x9a5fe0);
    Cauldron(S,S.Spot(20,-46));
    const int Hook=Pole(S,Post,186.,S.Ink.Hero[1]);
    const V From=FScene::Out(Shelf,V(0,-83.*S.Hand,166)),To=FScene::Out(Post,V(0,0,180));
    const int Line=Strand(S,Trays,From,Hook,To,20.,0,S.Ink.Set(0),false);
    const int Stool=Stump(S,Seat,21.,42.);
    Basket(S,S.Spot(-108,-178),25.,40.,EFill::Root,true);
    S.Offer(-92,196,.35);
    S.Offer(20,218,0.);
    if(!S.Painting)return;
    S.Trodden(10,-60,200,160,.75);
    // Tuesday, hung up to dry.
    const FPen Rope=S.Plan(Line);
    for(int K=0;K<7;++K)
    {
        const V Peg=FScene::Slung(From,To,20.,.12+.125*K);
        if(K%2)Spray(S,Rope,Peg,V(0,0,-1),7,30.,.32,2.6,Coat(0x2f6f58,.85f),Coat(0xa6cf7a,.85f));
        else Toadstool(Rope.Set(Peg,Q(V::ForwardVector,UE_DOUBLE_PI)),9.+K%3,16.,K%4?0xc98a4a:0xd8404a,0xf6d9a8,0xfff0dc);
    }
    const FPen Desk=S.Pen(Stool,Seat).Set(V(0,0,43),Q(V::UpVector,2.4));
    for(double Side:{-1.,1.})Desk.Box(V(0,Side*8.6,1.8),V(12,8.8,1.4),Coat(0xfbf0d8,.95f),Cant(0.,Side*.16));
    Chip(Desk,V(1,8,4),V(0,-.1,1),4.4,4.4,8,Coat(0x5fae5a,.9f),.7);
    Tool(S,S.Put(-108,34,.1).Set(V::ZeroVector,Cant(-.2)),ETool::Broom,112.);
    // Three who stirred right. One of them had come about the job.
    Frog(S.Put(84,-34,.4),1.05,0x7fc25a,false);
    Frog(S.Put(112,-22,-.2),1.2,0x5fae6a,true);
    Frog(S.Put(136,-46,.7),.95,0xa4cf5a,false);
    Toadstool(S.Put(-60,-216),15.,22.,0x9a5fe0,0xe9d6ff,0xf6ecff,.4f);
    Toadstool(S.Put(-36,-200),10.,14.,0x3fd3c0,0xd6fff4,0xf6ecff,.4f);
    Sunhat(S.Put(60,24,.4,3.),S.Ink.Hero[1]);
    Sparks(S,0,-30,250,7);
    Strew(S,0,-30,320,26);
}

// Eight logs, ten boards and a great deal of confidence.
static int Raft(FScene& S,const FSpot& At,double HalfX,double HalfY,double Top)
{
    const int Id=S.Part(EPart::Timber,200);
    S.Dig(Id,At,0,0,HalfX,HalfY,Top);
    if(!S.Painting)return Id;
    const FPen Pen=S.Pen(Id,At);
    const Tint Bark=Hue(S.Ink.Wood),Pith=Hue(0xf0cf9a),Sawn=Blend(Pith,Hue(0xe0ad74),.45);
    const double R=HalfY/8.,Axis=Top-7.-R;
    Pen.Box(V(0,0,2),V(HalfX-5.,HalfY-5.,18),Coat(0x3a2f48,.95f));
    // Each end is a flat cut inside a worn edge of bark. The cut is a face of its own,
    // and just warm enough for the engraver to know it as timber and print its rings.
    // The turn puts its first corner on top, clear of the soil that Settle rubs in.
    const Q Lying=Q(V::RightVector,Quarter)*Q(V::UpVector,UE_DOUBLE_PI);
    for(int K=0;K<8;++K)
    {
        const double Long=HalfX*S.Toss(1.,1.05),Mid=S.Toss(-3.,3.);
        const Coat Rind=Tone(Dim(Bark,S.Toss(.78,1.1)),.95f),Heart=Tone(Dim(Sawn,S.Toss(.8,1.)),.85f);
        const Coat Ring0=Tone(Dim(Heart.Color,.88),.85f),Edge=Tone(Blend(Heart.Color,Rind.Color,.65),.9f);
        FForm Trunk({{-Long,0,Heart},{-Long,R*.8,Ring0},{-Long,R*.8,Edge},{1.6-Long,R*.95,Rind},{Long-1.6,R*.95,Rind},{Long,R*.8,Edge},{Long,R*.8,Ring0},{Long,0,Heart}});
        // Only the two outside show their whole length, so only those swell and narrow.
        if(K%7==0)
        {
            Trunk.Hoops.Insert(FHoop(.35*Long,R*.96,Rind),4);
            Trunk.Hoops.Insert(FHoop(-.4*Long,R*1.02,Rind),4);
        }
        Trunk.Draw(Pen.Set(V(Mid,(K-3.5)*R*2.,Axis),Lying),12);
    }
    for(int K=0;K<10;++K)
        Plank(Pen,V(HalfX*(K/4.5-1.)*.88,S.Toss(-3.,3.),Top-3.),V(HalfX*.084,HalfY*.97,3.4),Tone(Dim(Blend(Bark,Pith,.42),S.Toss(.84,1.06)),.8f),Q(V::UpVector,S.Toss(-.012,.012)));
    // The lashing is drawn where it can be seen: where it dips between two logs, and in
    // a double turn round the flank of the outer ones. The boards cover all the rest.
    const Coat Rope(Hemp,.9f);
    const double Wound=R*.95+1.2;
    for(double End:{-1.,1.})
    {
        for(int K=1;K<8;++K)
            Limb(Pen,4,3,[&](double T)
            {
                const double Aside=(2.*T-1.)*.66*R,Off=R-FMath::Abs(Aside);
                return V(End*HalfX*.95,(K-4)*R*2.+Aside,Axis+FMath::Sqrt(Wound*Wound-Off*Off));
            },[](double){return 1.5;},[&](double){return Rope;});
        for(int N=0;N<4;++N)
        {
            const double From=N&1?.35:3.33;
            Pen.Ring(V(End*(HalfX*.95-(N&2?3.1:0.)),(N&1?7.:-7.)*R,Axis),R*1.01,1.5,Rope,Q(V::RightVector,Quarter),6,3,From,From+2.6);
        }
    }
    return Id;
}
// It floats, in theory. In practice the marsh has gone down a little.
static void RaftHouse(FScene& S)
{
    const bool Night=S.Round>0;
    const FSpot Deck=S.Spot(-94,-54,S.Roll(-.12,.16)),Post=S.Spot(92,-198,.6);
    const double Top=36.;
    const int Base=Raft(S,Deck,122.,90.,Top);
    Ridge(S,S.Aboard(Deck,-30,0,Top),78.,64.,124.,S.Ink.Set(S.Round),EWeave::Patch,Night,Base);
    Crate(S,S.Aboard(Deck,92,-58,Top,.2),V(20,25,15),S.Ink.Hero[(S.Round+1)%3],EFill::Cap,Base);
    Lamp(S,Post,202.,0x86f0d4,!Night);
    Barrel(S,S.Spot(-206,-206),26.,62.,S.Ink.Hero[(S.Round+2)%3]);
    Creel(S,S.Spot(120,-70,.4),S.Ink.Hero[1]);
    S.Offer(-96,198,.35);
    S.Offer(14,218,0.);
    if(!S.Painting)return;
    const FPen Pen=S.Pen(Base,Deck),Plan=S.Plan(S.Carpet);
    // Made fast, although there is nowhere for it to go.
    const V Cleat=FScene::Out(Deck,V(118,-70.*S.Hand,32)),Knot=Post.P+V(0,0,46);
    V Slack=(Cleat+Knot)*.5;
    Slack.Z=S.Ground(Slack.X,Slack.Y)+4.;
    Cord(Plan,FWay{Cleat,Slack,Knot},1.5,Coat(Hemp,.9f),9,4);
    Plan.Ring(Knot,7.,1.7,Coat(Hemp,.9f),Q::Identity,9,3);
    Tool(S,Pen.Set(V(-112,79.*S.Hand,Top+2.),Q(V::RightVector,Quarter)),ETool::Oar,176.);
    Boots(Pen.Set(V(72,14.*S.Hand,Top)),0x5a4048,S.Ink.Hero[0]);
    Kettle(Pen.Set(V(98,18.*S.Hand,Top),Q(V::UpVector,.6)),10.,Coat(S.Ink.Hero[2],.3f),Coat(Brass,.35f,.5f));
    Tool(S,S.Put(64,30,.3,-9.).Set(V::ZeroVector,Cant(.08,.06)),ETool::Net,134.);
    // The tide line, with what grew in it.
    for(int K=0;K<11;++K)
    {
        const double A=Lap*K/11.+.2,X=-94.+(172.+14.*sin(3.*A))*cos(A),Y=-54.+(142.+10.*cos(5.*A))*sin(A);
        if(K%3)Reeds(S,S.Put(X,Y,A),S.Toss(76.,122.));
        const FPen Pad=S.Put(X+S.Toss(-22.,22.),Y+S.Toss(18.,36.),A,3.);
        Chip(Pad,V::ZeroVector,V(.08,0,1),13.,12.,11,Coat(0x3e9a80,.6f),.94);
        if(K%4==1)Chip(Pad,V(2,1,3),V(.1,.1,1),7.5,7.5,10,Coat(K%8==1?0xffb3d0:0xfff1c9,.7f),.5);
    }
    Frog(S.Put(66,-120,2.6),1.05,0x7fc25a,false);
    Sparks(S,-20,-30,260,8);
    Strew(S,20,-30,320,24);
}

// ======== Where they go.

// Stray is how far from a path a tale would like to be told. A stall keeps to the
// verge, and an astronomer does not. Twice means that it is told again, far away.
struct FTale
{
    const TCHAR* Name;
    void (*Tell)(FScene&);
    double Reach,Stray;
    bool Twice;
    bool Camp=false;
};
constexpr int Lands=8,PerLand=6;
constexpr FTale Tales[Lands*PerLand]={
    {TEXT("The kettle camp"),&KettleCamp,380.,1100.,true,true},
    {TEXT("The tea watch"),&TeaWatch,380.,2200.,true},
    {TEXT("The pickers' lunch"),&PickersLunch,380.,1000.,false},
    {TEXT("The watchman's nap"),&WatchmansNap,390.,2600.,true},
    {TEXT("The leaf racks"),&LeafRacks,380.,1600.,true},
    {TEXT("The broken cart"),&BrokenCart,380.,900.,false},

    {TEXT("The base camp"),&BaseCamp,410.,4200.,true,true},
    {TEXT("The snow sentries"),&SnowSentries,390.,1000.,true},
    {TEXT("The winter kale"),&WinterKale,380.,2000.,true},
    {TEXT("The ice lanterns"),&IceLanterns,380.,950.,true},
    {TEXT("The snowed-in tent"),&SnowedIn,380.,3600.,false,true},
    {TEXT("The woodcutters' halt"),&WoodcuttersHalt,380.,1500.,false},

    {TEXT("The garland tent"),&GarlandTent,410.,1200.,true,true},
    {TEXT("The dancer"),&Dancer,380.,1800.,true},
    {TEXT("The painter"),&Painter,380.,1800.,true},
    {TEXT("The beekeeper"),&Beekeeper,380.,2400.,true},
    {TEXT("The petal picnic"),&PetalPicnic,380.,1000.,false},
    {TEXT("The petal hammock"),&PetalHammock,380.,3200.,false},

    {TEXT("The pumpkin king"),&PumpkinKing,390.,1900.,true},
    {TEXT("The woodcutter's tipi"),&WoodcuttersTipi,400.,4200.,true,true},
    {TEXT("The leaf heap"),&LeafHeap,380.,1700.,true},
    {TEXT("The chestnut fire"),&ChestnutFire,380.,2800.,true},
    {TEXT("The honesty stall"),&HonestyStall,380.,900.,false},
    {TEXT("The cider press"),&CiderPress,380.,1300.,false},

    {TEXT("The caravan shade"),&CaravanShade,410.,1400.,true},
    {TEXT("The melon watch"),&MelonWatch,380.,1800.,true},
    {TEXT("The brazier camp"),&BrazierCamp,410.,2600.,true,true},
    {TEXT("The sand boards"),&SandBoards,400.,3600.,true},
    {TEXT("The treasure dig"),&TreasureDig,400.,4800.,false},
    {TEXT("The water bearer"),&WaterBearer,380.,1000.,false},

    {TEXT("The kite camp"),&KiteCamp,420.,2400.,true,true},
    {TEXT("The pinwheel watch"),&PinwheelWatch,390.,1700.,true},
    {TEXT("The hay fort"),&HayFort,390.,1900.,true},
    {TEXT("The shepherd's rest"),&ShepherdsRest,390.,2800.,true},
    {TEXT("The balloon picnic"),&BalloonPicnic,430.,3400.,false},
    {TEXT("The wind station"),&WindStation,380.,4200.,false},

    {TEXT("The gull watch"),&ScareGull,390.,1700.,true},
    {TEXT("The salt raker"),&SaltRaker,390.,1600.,true},
    {TEXT("The stargazer"),&Stargazer,390.,4600.,true},
    {TEXT("The crystal cloches"),&CrystalCloches,380.,2000.,true},
    {TEXT("The land yacht"),&LandYacht,430.,2600.,false},
    {TEXT("The flamingo hide"),&FlamingoHide,390.,3800.,false},

    {TEXT("The raft house"),&RaftHouse,420.,3000.,true,true},
    {TEXT("The mushroom ward"),&MushroomWard,380.,1500.,true},
    {TEXT("The ghost circle"),&GhostCircle,400.,1900.,true},
    {TEXT("The overturned punt"),&OverturnedPunt,400.,2200.,true},
    {TEXT("The moth sheet"),&MothSheet,380.,2400.,false},
    {TEXT("The brew camp"),&BrewCamp,390.,3400.,false,true}};

// The whole of what this file may add. The last tales are dropped before either
// is passed, and the largest single one is well inside the margin.
constexpr int MostPanels=550,MostBlocks=700,Margin=14;

// One piece of open ground, measured once.
struct FSeat
{
    V2 P=V2::ZeroVector;
    int Land=0;
    double Trail=0.,Clear=0.;       // to the middle of a path, and to a reserved lot
    double Room=0.,Quiet=0.;        // to any solid, and to anything built
    double Relief=0.,Grass=0.,Weight=0.;
    double Lone=1.e9;               // to the closest tale told so far
    bool Dead=false;
};

struct FScout
{
    static constexpr double Bin=2000.,Step=1300.,Edge=178000.,Least=380.,Most=430.;
    static constexpr int Bins=192;
    // A stroll is looked for in paces, up to 120 m each way.
    static constexpr double Pace=150.;
    static constexpr int Span=80,Row=2*Span+1;
    const FNightLandscape& Island;
    TArray<int> First,Items;
    TArray<FSeat> Seats;
    explicit FScout(const FNightLandscape& Site):Island(Site)
    {
        Sort();
        Walk();
    }

    static int Slot(double A){return FMath::Clamp(int((A+NightReach::Half)/Bin),0,Bins-1);}
    // Two passes over the obstacles. The first counts each bin.
    void Sort()
    {
        First.Init(0,Bins*Bins+1);
        TArray<int> Next;
        for(int Pass:{0,1})
        {
            for(int I=0;I<Island.Obstacles.Num();++I)
            {
                const FNightBlock& B=Island.Obstacles[I];
                const double R=B.Extent.Size();
                const int X0=Slot(B.Center.X-R),X1=Slot(B.Center.X+R),Y0=Slot(B.Center.Y-R),Y1=Slot(B.Center.Y+R);
                for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)
                {
                    if(Pass)Items[Next[X+Y*Bins]++]=I;
                    else ++First[X+Y*Bins+1];
                }
            }
            if(Pass)break;
            for(int I=0;I<Bins*Bins;++I)First[I+1]+=First[I];
            Items.SetNumUninitialized(First.Last());
            Next=First;
        }
    }
    // Free ground to the closest solid, up to a limit. Measuring along the line
    // between them never overstates it. Built leaves out the trees and the stones.
    double Gap(V2 P,double Limit,bool Built) const
    {
        const int X0=Slot(P.X-Limit),X1=Slot(P.X+Limit),Y0=Slot(P.Y-Limit),Y1=Slot(P.Y+Limit);
        for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)
            for(int K=First[X+Y*Bins];K<First[X+Y*Bins+1];++K)
            {
                const FNightBlock& B=Island.Obstacles[Items[K]];
                if(Built && B.Panel!=INDEX_NONE && Island.Architecture.Panels[B.Panel].Wild)continue;
                const V Away(P-V2(B.Center),0.);
                const double Length=Away.Size();
                if(Length-B.Extent.Size()>=Limit)continue;
                const V Facing=B.Rotation.UnrotateVector(Away.GetSafeNormal()).GetAbs();
                Limit=FMath::Min(Limit,Length-(Facing|B.Extent));
            }
        return Limit;
    }
    // Points away from the closest path. It is short where two are equally close.
    static V2 Grade(V2 P)
    {
        constexpr double E=NightReach::Pitch;
        return V2(NightReach::Trail(P+V2(E,0))-NightReach::Trail(P-V2(E,0)),
                  NightReach::Trail(P+V2(0,E))-NightReach::Trail(P-V2(0,E)))/(2.*E);
    }
    // How thick the grass will stand here. The meadow is sown much later, around
    // the camera, and knows nothing of us. So a camp looks for a natural clearing.
    static double Meadow(V2 P,double Lush)
    {
        auto Dapple=[](V2 At,double Period){return double(FMath::PerlinNoise2D(V2(36.9,12.23)+At/Period));};
        const double Lean=.52*sin(P.X*.00031+1.6*sin(P.Y*.00021))+.43;
        const V2 Bow=P+V2(-sin(Lean),cos(Lean))*(248.*Dapple(P,876.));
        const double Drift=Dapple(Bow,1250.)+.65*Dapple(Bow,482.)+.3*Dapple(Bow,194.);
        const double Swathe=FMath::SmoothStep(-.45,.32,Drift),Pocket=FMath::SmoothStep(-.31,.44,Dapple(Bow+V2(832.,-91.),152.));
        return Lush*(.11+.78*Swathe+.36*Pocket);
    }
    // The cheapest questions come first. Most of the island is somebody's already,
    // or is a slope, a wood or the sea.
    void Walk()
    {
        constexpr double Volume[]={.87,.39,.96,.99,.26,1.06,.4,.8};
        const TArray<FNightPlace>& Towns=FNightLandscape::Places();
        FRandomStream Drift(0x5717ca5e);
        for(double Y=-Edge;Y<=Edge;Y+=Step)for(double X=-Edge;X<=Edge;X+=Step)
        {
            const double East=X+Step*.7*Drift.FRand(),South=Y+Step*.7*Drift.FRand();
            FSeat Seat;
            Seat.P=V2(East,South);
            const double Floor=NightReach::Height(East,South);
            if(Floor<110.)continue;
            Seat.Trail=NightReach::Trail(Seat.P);
            Seat.Clear=NightReach::Clearance(Seat.P);
            if(Seat.Trail<480.+Least || Seat.Clear<700.+Least)continue;
            // A town keeps its gardens to itself.
            if(Towns.ContainsByPredicate([&](const FNightPlace& Town){return V2::DistSquared(Town.At,Seat.P)<FMath::Square(Town.Flatten+3500.+Most);}))continue;
            double Low=Floor,Wet=Floor,High=Floor;
            for(int K=0;K<36;++K)
            {
                const double A=Lap*(K%12)/12.+.26*(K/12),Far=K<12?330.:K<24?170.:520.;
                const double Z=NightReach::Height(East+Far*cos(A),South+Far*sin(A));
                Wet=FMath::Min(Wet,Z);
                if(K>=24)continue;
                Low=FMath::Min(Low,Z);
                High=FMath::Max(High,Z);
            }
            Seat.Relief=High-Low;
            if(Wet<80. || Seat.Relief>124.)continue;
            const NightReach::FClimate Air=NightReach::Climate(Seat.P);
            Seat.Land=Air.Region();
            Seat.Weight=Air.Weight[Seat.Land];
            if(Seat.Weight<.6)continue;
            Seat.Room=Gap(Seat.P,200.+Most,false);
            if(Seat.Room<200.+Least)continue;
            Seat.Quiet=Gap(Seat.P,700.+Most,true);
            if(Seat.Quiet<700.+Least)continue;
            double Lush=0.;
            for(int K=0;K<8;++K)Lush+=Volume[K]*Air.Weight[K];
            for(int K=0;K<13;++K)
            {
                const double A=2.4*K,Far=250.*FMath::Sqrt(K/12.);
                Seat.Grass+=Meadow(Seat.P+V2(cos(A),sin(A))*Far,Lush)/13.;
            }
            Seats.Add(Seat);
        }
    }

    // The best ground left for one tale. Apart is how far it keeps from every other
    // one, and Level is how uneven a floor it will put up with. Neither of them, nor
    // anything else here, ever eases what is owed to a path, a lot or a neighbour.
    int Choose(const FTale& Tale,int Land,V2 Twin,double Apart,double Level) const
    {
        int Best=INDEX_NONE;
        double Peak=-BIG_NUMBER;
        for(int K=0;K<Seats.Num();++K)
        {
            const FSeat& Seat=Seats[K];
            if(Seat.Dead || Seat.Land!=Land || Seat.Relief>Level || Seat.Lone<Apart)continue;
            if(Seat.Trail<480.+Tale.Reach || Seat.Clear<700.+Tale.Reach || Seat.Room<200.+Tale.Reach || Seat.Quiet<700.+Tale.Reach)continue;
            if(V2::DistSquared(Seat.P,Twin)<FMath::Square(Apart*2.6))continue;
            const double Score=1.4*Seat.Weight+.5*FMath::Min(1.,Seat.Lone/30000.)-1.1*FMath::Abs(FMath::Loge(Seat.Trail/Tale.Stray))
                -1.8*Seat.Grass-Seat.Relief/70.;
            if(Score<=Peak)continue;
            if(NightBrooks::BankDistance(Seat.P,Tale.Reach,true)<Tale.Reach)continue;
            Peak=Score;
            Best=K;
        }
        return Best;
    }
    // Whether a scene would stand in somebody's way in, or on loose provisions.
    bool Trespass(V2 P,double Reach) const
    {
        if(Island.Architecture.InRunUp(P,Reach))return true;
        for(const V& Cache:Island.Caches)if(V2::DistSquared(P,V2(Cache))<FMath::Square(Reach+300.))return true;
        for(const FNightChestSocket& Case:Island.Architecture.Rooms)if(V2::DistSquared(P,V2(Case.Foot))<FMath::Square(Reach+400.))return true;
        for(const TArray<V>& Route:Island.Architecture.Walks)for(int K=1;K<Route.Num();++K)
        {
            const V2 From(Route[K-1]),Run=V2(Route[K])-From,Off=P-From;
            const double T=FMath::Clamp((Off|Run)/FMath::Max(1.,Run.SizeSquared()),0.,1.);
            if((Off-Run*T).SizeSquared()<FMath::Square(Reach+250.))return true;
        }
        return false;
    }
    // Dry ground, and no steeper than a bot will take without a second thought.
    static bool Firm(V2 At)
    {
        constexpr double E=40.,Steep=.62;
        const double DX=NightReach::Height(At.X+E,At.Y)-NightReach::Height(At.X-E,At.Y);
        const double DY=NightReach::Height(At.X,At.Y+E)-NightReach::Height(At.X,At.Y-E);
        return NightReach::Height(At.X,At.Y)>60. && DX*DX+DY*DY<FMath::Square(2.*E*Steep);
    }
    // Whether anybody can stroll here from a path. Trail is measured as the crow
    // flies, and a ledge can hang right over a path that never climbs to it. Ground
    // like that is small and soon walked all over. Ground that is still going on at
    // the end of the search is the island itself.
    bool Reached(V2 P)
    {
        TBitArray<> Felt(false,Row*Row);
        TArray<FIntPoint> Queue;
        Queue.Add(FIntPoint(Span,Span));
        Felt[Span+Span*Row]=true;
        for(int K=0;K<Queue.Num();++K)
        {
            const FIntPoint Here=Queue[K];
            const V2 From=P+V2(Here.X-Span,Here.Y-Span)*Pace;
            if(NightReach::Trail(From)<340.f)return true;
            for(const FIntPoint& Way:{FIntPoint(1,0),FIntPoint(0,1),FIntPoint(-1,0),FIntPoint(0,-1)})
            {
                const FIntPoint Next=Here+Way;
                if(Next.X<0 || Next.Y<0 || Next.X>=Row || Next.Y>=Row)return true;
                if(Felt[Next.X+Next.Y*Row])continue;
                const V2 To=From+V2(Way.X,Way.Y)*Pace;
                if(!Firm(To) || !Firm((From+To)*.5))continue;
                Felt[Next.X+Next.Y*Row]=true;
                Queue.Add(Next);
            }
        }
        // Nobody can walk to any of this, so none of it has to be asked again.
        for(FSeat& Seat:Seats)
        {
            const V2 Off=(Seat.P-P)/Pace;
            const int X=FMath::RoundToInt32(Off.X)+Span,Y=FMath::RoundToInt32(Off.Y)+Span;
            if(X>=0 && Y>=0 && X<Row && Y<Row && Felt[X+Y*Row])Seat.Dead=true;
        }
        return false;
    }
    int Find(const FTale& Tale,int Land,V2 Twin)
    {
        constexpr double Terms[][2]={{26000.,62.},{21000.,62.},{21000.,90.},{17000.,62.},{17000.,90.},{13000.,90.},{13000.,122.},{9500.,122.},{6500.,122.}};
        for(const auto& Term:Terms)for(;;)
        {
            const int Id=Choose(Tale,Land,Twin,Term[0],Term[1]);
            if(Id==INDEX_NONE)break;
            if(!Trespass(Seats[Id].P,Tale.Reach) && Reached(Seats[Id].P))return Id;
            Seats[Id].Dead=true;
        }
        return INDEX_NONE;
    }
    void Take(V2 P)
    {
        for(FSeat& Seat:Seats)Seat.Lone=FMath::Min(Seat.Lone,V2::Distance(Seat.P,P));
    }
};

struct FClearing
{
    V2 P;
    double Radius;
};
// Shrubs are only paint. They are planted before us, on rendering peers alone, so
// they cannot be asked for room. The few that stand inside a scene are lifted out.
static void Weed(FNightLandscape& Site,const TArray<FClearing>& Told)
{
    for(FNightEcology::FGroup& Group:Site.Ecology.Groups)
    {
        if(!Group.Panels.IsEmpty())continue;    // trees and stones, which are solid
        Group.Points.RemoveAll([&](const FTransform& Bush)
        {
            const V2 Foot(Bush.GetLocation());
            return Told.ContainsByPredicate([&](const FClearing& Each){return V2::DistSquared(Each.P,Foot)<FMath::Square(Each.Radius);});
        });
    }
}

#include "NightTrailSupplies.inl"

static void TellAll(FNightLandscape& Site)
{
    const double Began=FPlatformTime::Seconds();
    FNightArchitecture& Works=Site.Architecture;
    const int OldPanels=Works.Panels.Num(),OldBlocks=Site.Obstacles.Num(),OldRooms=Works.Rooms.Num(),OldLamps=Works.Lamps.Num();
    FScout Scout(Site);
    const double Scouted=FPlatformTime::Seconds();
    TArray<FClearing> Told;
    V2 Twins[Lands*PerLand];
    for(V2& Twin:Twins)Twin=V2(1.e7,1.e7);
    int Unplaced=0;
    // Every land takes its turn, and nothing is told again before all of it has been
    // told once. So whatever has to be dropped is a second telling, and never two
    // from the same land in a row.
    for(int Round=0;Round<2;++Round)for(int K=0;K<PerLand;++K)for(int Land=0;Land<Lands;++Land)
    {
        const int Index=Land*PerLand+K;
        const FTale& Tale=Tales[Index];
        if(Round && !Tale.Twice)continue;
        if(Works.Panels.Num()-OldPanels>MostPanels-Margin || Site.Obstacles.Num()-OldBlocks>MostBlocks-Margin){++Unplaced;continue;}
        const int Found=Scout.Find(Tale,Land,Twins[Index]);
        if(Found==INDEX_NONE)
        {
            ++Unplaced;
            UE_LOG(LogTemp,Display,TEXT("Wayside. %s%s found no ground in %s."),Tale.Name,Round?TEXT(" again"):TEXT(""),NightReach::Region(Land));
            continue;
        }
        const V2 P=Scout.Seats[Found].P;
        Scout.Take(P);
        Twins[Index]=P;
        // Odd seeds are laid out left-handed, and a second telling always is the
        // other way round from the first.
        const int Seed=2*(Index+Lands*PerLand*Round)+((Index+Index/3+Round)&1);
        FRandomStream Turn(Seed*4201+11);
        const double Any=Turn.FRand(),Skew=Turn.FRandRange(-.3f,.3f);
        const V2 Away=FScout::Grade(P);
        const double Yaw=Away.SizeSquared()>.04?atan2(-Away.Y,-Away.X)+Skew:Lap*Any;
        FNightBuild Kit(Site,FNightLandscape::At(P.X,P.Y),Yaw);
        FScene Scene(Kit,Land,Round,Tale.Reach,Seed,NightReach::Climate(P).Paint);
        Tale.Tell(Scene);
        const bool Stocked=Scene.Stock();
        if(Stocked)
        {
            Works.Rooms.Last().Wayside=true;
            if(Tale.Camp)Works.Rooms.Last().Building=Works.Rooms.Num()-1;
        }
        if(Scene.Painting)Scene.Settle();
        Told.Add({P,Tale.Reach-15.});
        // The review camera stands on the path's side, a little to the open one.
        V Eye=Kit.At(V(Tale.Reach+560.,250.*Scene.Hand,0.));
        Eye.Z=NightReach::Height(Eye.X,Eye.Y)+235.;
        const V Look=Kit.Origin+V(0,0,75)-Eye;
        UE_LOG(LogTemp,Display,TEXT("Wayside. %s%s in %s, %s. Camera %.0f, %.0f, %.0f yaw %.0f pitch %.0f."),Tale.Name,Round?TEXT(" again"):TEXT(""),
            NightReach::Region(Land),Stocked?TEXT("with a socket"):TEXT("no socket"),Eye.X,Eye.Y,Eye.Z,
            FMath::RadiansToDegrees(atan2(Look.Y,Look.X)),FMath::RadiansToDegrees(atan2(Look.Z,Look.Size2D())));
    }
    if(FApp::CanEverRender())Weed(Site,Told);
    int64 Triangles=0;
    int Silks=0;
    for(int K=OldPanels;K<Works.Panels.Num();++K)
    {
        const FNightPanel& Part=Works.Panels[K];
        Triangles+=Part.Paint->I.Num()/3;
        if(!Part.Cloth)continue;
        Triangles+=Part.Cloth->I.Num()/3;
        ++Silks;
    }
    const double Done=FPlatformTime::Seconds();
    UE_LOG(LogTemp,Display,TEXT("Wayside. %d scenes, %d sockets, %d panels, %d boxes, %d silks, %d lamps, %lld triangles. %d not placed. %d seats scouted in %.0f ms, laid in %.0f ms."),
        Told.Num(),Works.Rooms.Num()-OldRooms,Works.Panels.Num()-OldPanels,Site.Obstacles.Num()-OldBlocks,Silks,Works.Lamps.Num()-OldLamps,Triangles,
        Unplaced,Scout.Seats.Num(),1000.*(Scouted-Began),1000.*(Done-Scouted));
    const int EndScenes=Works.Rooms.Num();
    Provisions(Site,Scout);
    // Give solitary landmarks the same single-site reserve as a camp.
    // Assess the finished layout so a nearby beach cache counts as backup.
    for(int I=OldRooms;I<EndScenes;++I)
    {
        auto& Spot=Works.Rooms[I];
        if(!Works.Rooms.ContainsByPredicate([&](const FNightChestSocket& Other)
        {
            return &Spot!=&Other && V::DistSquared2D(Spot.Foot,Other.Foot)<=FMath::Square(7500.) &&
                FMath::Abs(Spot.Foot.Z-Other.Foot.Z)<1800.;
        }))Spot.Building=I;
    }
}
}

// Small scenes in the open country between the towns, eighty of them if the land
// has the room. Call it once everything else that is solid has been placed.
void Place(FNightLandscape& Site)
{
    WaysideArt::TellAll(Site);
}
}
