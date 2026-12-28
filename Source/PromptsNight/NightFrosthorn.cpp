#include "NightStructure.h"
#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// Plan, in local centimetres. The road arrives from +X and runs between two
// gate towers, under a drawbridge, into an open court.
//
//   X  1810..1110   twin towers       guardroom, winch room and lookout
//   X  1110..-850   +Y stone wing     vault, postern passage, armoury, terrace
//                   -Y timber wing    arcade, pay cabin, covered gallery
//   X  -850..-1950  counting hall     nave open to the roof, aisles, galleries
//
//      0   road, court and every ground floor room
//    360   terrace, gallery, drawbridge, winch rooms and hall galleries
//    720   lookouts, high bridge, hall terraces and the long front balcony
//
// Eight broad flights join the three levels. Two rise from the court, one up
// the open +Y side, one up the back of the hall and one inside it. The other
// three climb between the upper floors. Walls carry floors and floors carry the
// next walls, so a breach stays local.
//
// Panels, collision, supports, sockets and walks never depend on whether this
// process can draw. Only ornament is skipped on a headless server.
namespace ShoalArt
{
void Frosthorn(FNightLandscape& Site,FVector Origin,double Yaw);

namespace FrosthornArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI;
// Finished floors, the depth of a floor, the run of a flight, and one pitch for
// every roof. At 50 degrees nobody can stand on them.
constexpr double LowZ=360.,HighZ=720.,FloorDeep=24.,FlightRun=570.,RoofPitch=Pi*5./18.;

const Paint Glacier[]={Paint(0x8fb6cf,.84f),Paint(0x7aa3c2,.86f),Paint(0xa9cbdd,.82f),Paint(0x6a94b6,.88f)};
const Paint Rime(0xd6e8f4,.8f),Joint(0x4f7596,.92f),Footing(0x3f5f80,.92f),Quoin(0xbcd8e6,.8f);
const Paint PineDark(0x3f2d3a,.82f),PineMid(0x634450,.8f),PineLight(0x8a5d55,.78f),Honey(0xc98a52,.76f);
const Paint Shingle[]={Paint(0x523847,.8f),Paint(0x674756,.78f),Paint(0x43303f,.84f)};
const Paint Snow(0xf6faff,.92f),SnowBlue(0xb7cdef,.9f),Ice(0xa5e6ff,.14f,.05f,.34f);
const Paint Amber(0xffb748,.32f,.06f,.86f),Ember(0xff7a2c,.5f,0.f,1.5f),Flame(0xffc65c,.5f,0.f,2.5f);
const Paint Bronze(0xe0a04c,.36f,.5f,.1f),Copper(0xc9764a,.38f,.48f,.04f),Iron(0x3a4058,.46f,.5f);
const Paint Bone(0xf4ead6,.5f),BoneShade(0x8fb0c8,.6f),Limewash(0xffe2b4,.9f,0.f,.08f),LimeShade(0xc99a7c,.9f);
const Paint Crimson(0xc62f49,.7f),Cobalt(0x2f50bd,.7f),Gold(0xf6bd4e,.7f),Linen(0xf3e4c8,.8f),Leather(0x9a5a40,.8f);

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
// Index 0 of a pair is the -Y side and index 1 the +Y side.
static double Way(int K){return K?1.:-1.;}
static Paint Mix(Paint A,const Paint& B,double T)
{
    A.Color=FMath::Lerp(A.Color,B.Color,float(T));
    return A;
}
// Old glass is nearly as smooth as ice, whatever it is dyed with.
static Paint Polished(Paint Tone)
{
    Tone.Rough=.16f;
    Tone.Metal=.1f;
    return Tone;
}
// Where a stone runs back into the wall. It is dark along its foot and rimed on top.
static Paint Edged(const Paint& Tone,bool Upper)
{
    return Upper?Mix(Tone,Snow,.45):Mix(Tone,Joint,.4);
}

// A place to work. X comes out of the surface, Y runs along it and Z goes up.
struct FBay
{
    V Base;
    FQuat Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    FBay(V In,FQuat Facing):Base(In),Turn(Facing){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
    V Out() const {return Turn.GetAxisX();}
    // The other side of the same wall, facing into the room.
    FBay Behind(double Deep) const {return FBay(At(V(-Deep,0,0)),Turn*FQuat(V::UpVector,Pi));}
};
// A roof seen square on, from the middle of its eave. Z runs up the slope.
static FBay Slope(V Eave,double Angle,double Pitch=RoofPitch)
{
    return FBay(Eave,FQuat(V::UpVector,Angle)*FQuat(V::RightVector,Pitch-Pi*.5));
}
// Two building coordinates along a face that is square to the plan, turned
// into that face's own Y and put in order.
static void Locate(const FBay& F,double& A,double& B)
{
    const V D=F.Turn.GetAxisY();
    auto Local=[&](double Mark){return (Mark-F.Base.X)*D.X+(Mark-F.Base.Y)*D.Y;};
    A=Local(A);
    B=Local(B);
    if(A>B)Swap(A,B);
}
// An opening in a wall. With its sill at the foot it is a doorway.
struct FGap {double Y0,Y1,Sill,Head;};
// Ashlar, upright boards, or the lined and lime-washed side of a warm room.
enum class ESkin : uint8 { Bare, Stone, Pine, Room };
// How snow lies on the line it follows: rolled over an edge, heaped on open ground, or
// blown against a wall.
enum class ESnow : uint8 { Roll, Mound, Bank };
// One place on the outline of a turned piece: how far up its axle, how far out from it
// and its paint. The same place twice running leaves a sharp edge there. Sides is how many
// points go round it, where that is not the same as for the rest of the piece.
struct FTurn
{
    double Up,Out;
    Paint Tone;
    int Sides=0;
};
// One place along a horn, a hook or a flame, and how thick it is there.
struct FKnot
{
    V At;
    double R;
};
// One corner of a pane of glass, and the light behind it there.
struct FCorner
{
    V At;
    Paint Tone;
};
static V Bezier(V A,V B,V D,V E,double T)
{
    const double U=1.-T;
    return A*(U*U*U)+B*(3.*U*U*T)+D*(3.*U*T*T)+E*(T*T*T);
}
// A number from 0 to 1 that belongs to a place. It takes nothing from the stream, so
// every stone that is laid later stays where it was.
static double Stray(V P,int Salt)
{
    return FMath::Frac(43758.5453*sin(.129898*P.X+.78233*P.Y+.37719*P.Z+1.618*Salt));
}

struct FFrosthorn
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads these.
    const bool Ornate;
    FRandomStream Frost;
    // The hall's galleries put the snow and ice within arm's reach.
    bool InHall=false;
    // Every joist laid so far, for a lantern to find out what it hangs from.
    TArray<FBox> Timbers;

    FFrosthorn(FNightLandscape& Site,V Origin,double Yaw)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Frost(90417){}

    // ---- Structure ------------------------------------------------------
    int Panel(Part Type,std::initializer_list<int> Below={},int Strength=0)
    {
        const int Id=Kit.Panel(Type,Strength);
        for(int Support:Below)Kit.RestOn(Id,Support);
        return Id;
    }
    // Corners may arrive mirrored, so extents are always absolute.
    void Mass(int Id,V Lo,V Hi,const Paint& Tone)
    {
        Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Mass(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        Kit.Solid(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }
    // Collision behind art that has a truer shape than a box.
    void Bulk(int Id,const FBay& F,V Lo,V Hi)
    {
        Kit.Block(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),F.Turn);
    }
    // A wall from its outer face inwards, with one opening. Slivers are left out.
    void Pierced(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,double Deep,FGap G,const Paint& Tone)
    {
        auto Piece=[&](double From,double To,double Low,double High)
        {
            if(To-From>1. && High-Low>1.)Mass(Id,F,V(-Deep,From,Low),V(0,To,High),Tone);
        };
        Piece(Y0,G.Y0,Z0,Z1);
        Piece(G.Y1,Y1,Z0,Z1);
        Piece(G.Y0,G.Y1,Z0,G.Sill);
        Piece(G.Y0,G.Y1,G.Head,Z1);
    }

    // ---- Ornament -------------------------------------------------------
    void Dress(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone,FQuat Lean=FQuat::Identity)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn*Lean);
    }
    // A squared timber between two points. Tall is measured along Up.
    void Spar(int Id,V From,V To,double Wide,double Tall,const Paint& Tone,V Up=V::UpVector)
    {
        if(!Ornate)return;
        const V Run=To-From;
        Kit.Box(Id,(From+To)*.5,V(Run.Size()*.5,Wide,Tall),Tone,FRotationMatrix::MakeFromXZ(Run,Up).ToQuat());
    }
    void Rod(int Id,V From,V To,double R,const Paint& Tone,int Sides=5)
    {
        if(Ornate)Kit.Rod(Id,From,To,R,Tone,Sides);
    }
    void Turned(int Id,V Foot,double Lo,double Hi,double R0,double R1,const Paint& Tone,int Steps,V Axle=V::UpVector)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(Foot),Lo,Hi,R0,R1,Tone,Steps,0.,2.*Pi,
            Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Axle)));
    }
    void Ball(int Id,V Heart,V Size,const Paint& Tone,int Steps=8)
    {
        if(Ornate)Kit.Art(Id).Globe(Kit.At(Heart),Size,Tone,Steps,Kit.Turn());
    }
    // A flat cut that faces Out, whichever way round its corners are listed.
    void Face(int Id,V P0,V P1,V P2,V P3,V Out,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num();
        const bool Front=(((P1-P0)^(P2-P0))|Out)>=0.;
        if(Front)Mesh.Quad(Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Low);
        else Mesh.Quad(Kit.At(P1),Kit.At(P0),Kit.At(P3),Kit.At(P2),Low);
        // The first two corners are the lower ones either way.
        Mesh.Colors[K+2]=Mesh.Colors[K+3]=High.Color;
    }
    void Shard(int Id,V P0,V P1,V P2,V Out,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        V Normal=((P1-P0)^(P2-P0)).GetSafeNormal();
        const bool Front=(Normal|Out)>=0.;
        if(!Front)Normal=-Normal;
        const int K=Mesh.P.Num();
        for(const V& Corner:{P0,P1,P2})Mesh.Vertex(Kit.At(Corner),Kit.Turn().RotateVector(Normal),Tone);
        if(Front)Mesh.Tri(K,K+2,K+1);
        else Mesh.Tri(K,K+1,K+2);
    }
    void Lozenge(int Id,const FBay& F,V Heart,double Wide,double High,const Paint& Tone)
    {
        Face(Id,F.At(Heart-Lift(High)),F.At(Heart+V(0,Wide,0)),F.At(Heart+Lift(High)),F.At(Heart-V(0,Wide,0)),F.Out(),Tone,Tone);
    }
    // One upright pane of old glass, corner by corner. It was blown a little round and sits a
    // little out of true, so it holds a small reflection of its own, even in a window where
    // all the panes share one plane.
    void Glaze(int Id,V Out,std::initializer_list<FCorner> Rim)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FCorner* Corner=Rim.begin();
        const int First=Mesh.P.Num(),Count=int(Rim.size());
        V Eye=V::ZeroVector;
        double Reach=1.;
        for(const FCorner& Here:Rim)Eye+=Here.At/Count;
        for(const FCorner& Here:Rim)Reach=FMath::Max(Reach,V::Dist(Here.At,Eye));
        const V Along=(Corner[1].At-Corner[0].At).GetSafeNormal();
        const bool Front=((Along^(Corner[2].At-Corner[0].At))|Out)>=0.;
        const V Middle=Out+Along*(.1*(Stray(Eye,8)-.5))+Lift(.1*(Stray(Eye,9)-.5));
        for(const FCorner& Here:Rim)
            Mesh.Vertex(Kit.At(Here.At),Kit.Turn().RotateVector((Middle+(Here.At-Eye)*(.28/Reach)).GetSafeNormal()),Polished(Here.Tone));
        for(int K=2;K<Count;++K)Mesh.Tri(First,First+(Front?K:K-1),First+(Front?K-1:K));
    }
    // The frost star of the house, cut like a jewel. A ridge runs down each of its six
    // rays, with a pale side and a dim one. Out is level. Waist is how far out the
    // hollows lie, as a share of the reach, and Both gives it a back as well.
    void Flake(int Id,V Heart,V Out,double Reach,double Proud,const Paint& Pale,const Paint& Dim,double Waist=.3,bool Both=false)
    {
        const V Aside=V::UpVector^Out;
        auto Rim=[&](int K)
        {
            const double A=K*Pi/6.;
            return Heart+(V::UpVector*cos(A)+Aside*sin(A))*(K%2?Waist*Reach:Reach);
        };
        for(double S:{1.,-1.})
        {
            if(S<0. && !Both)break;
            for(int K=0;K<12;++K)Shard(Id,Heart+Out*(S*Proud),Rim(K),Rim(K+1),Out*S,K%2?Pale:Dim);
        }
    }

    // A turned piece in one skin, built up from its foot. The light runs on round the
    // axle and along the outline too, except over an edge that is meant to be sharp. A wide
    // ring may take more points than the narrow ones above and below it.
    void Spun(int Id,V Foot,V Axle,int Sides,std::initializer_list<FTurn> Outline)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Axle));
        const V Base=Kit.At(Foot),Up=Pose.GetAxisZ();
        const FTurn* Step=Outline.begin();
        const int Count=int(Outline.size());
        // Which way the outline faces from one step to the next, out and up. A sharp edge
        // has no length, so it has no say.
        auto Facing=[&](int J)
        {
            if(J<0 || J+1>=Count)return FVector2D(0.,0.);
            return FVector2D(Step[J+1].Up-Step[J].Up,Step[J].Out-Step[J+1].Out).GetSafeNormal();
        };
        // How many points there are at a step. A closed tip is a single one.
        auto Round=[&](int J){return Step[J].Out<=0.?1:Step[J].Sides?Step[J].Sides:Sides;};
        int Near=0;
        for(int J=0;J<Count;++J)
        {
            const FTurn& Here=Step[J];
            const FVector2D Under=Facing(J-1),Lean=(Under+Facing(J)).GetSafeNormal();
            const bool Point=Here.Out<=0.,Sewn=J>0 && !Under.IsZero();
            const int Far=Mesh.P.Num(),Upper=Round(J),Lower=Sewn?Round(J-1):0,Most=FMath::Max(Lower,Upper);
            for(int K=0;K<Upper;++K)
            {
                const V D=Pose.RotateVector(Compass(K*2.*Pi/Upper));
                Mesh.Vertex(Base+D*Here.Out+Up*Here.Up,Point?Up*(Lean.Y<0.?-1.:1.):D*Lean.X+Up*Lean.Y,Here.Tone);
            }
            if(Lower>1 && Upper>1 && Lower!=Upper)
            {
                // Every stretch of either ring goes to the nearest point of the other, so two
                // that differ are sewn together without a crack.
                for(int A=0,B=0;A<Lower || B<Upper;)
                {
                    const bool Low=B==Upper || (A<Lower && (2*A+1)*Upper<(2*B+1)*Lower);
                    if(Low)Mesh.Tri(Near+A,Far+B%Upper,Near+(A+1)%Lower);
                    else Mesh.Tri(Near+A%Lower,Far+B,Far+(B+1)%Upper);
                    ++(Low?A:B);
                }
            }
            else for(int K=0;Sewn && K<Most;++K)
            {
                const int Next=(K+1)%Most;
                const bool Open=Step[J-1].Out>0.;
                if(Open)Mesh.Tri(Near+K,Point?Far:Far+Next,Near+Next);
                if(!Point)Mesh.Tri(Open?Near+K:Near,Far+K,Far+Next);
            }
            Near=Far;
        }
    }
    // A horn, a hook or a flame in one skin from root to tip. The light follows every
    // swelling as well as the curve. A last knot without thickness closes it in a point.
    // Flute is a share of the thickness, for three shallow hollows that wind along it.
    void Tube(int Id,TConstArrayView<FKnot> Line,int Sides,TFunctionRef<Paint(int,const V&)> Coat,double Flute=0.)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn();
        const int Last=Line.Num()-1;
        V Ahead=(Line[1].At-Line[0].At).GetSafeNormal();
        V Across=(Ahead^(FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
        int Near=0;
        for(int J=0;J<=Last;++J)
        {
            const FKnot& Here=Line[J];
            const FKnot& Back=Line[FMath::Max(J-1,0)];
            const FKnot& Fore=Line[FMath::Min(J+1,Last)];
            const V Reach=Fore.At-Back.At,Onward=Reach.GetSafeNormal();
            Across=FQuat::FindBetweenNormals(Ahead,Onward).RotateVector(Across);
            Ahead=Onward;
            const V Beside=Ahead^Across;
            const double Swell=(Fore.R-Back.R)/FMath::Max(.1,Reach.Size());
            const bool Point=Here.R<=0.;
            const int Far=Mesh.P.Num();
            for(int K=0;K<Sides;++K)
            {
                const int Next=(K+1)%Sides;
                if(J)
                {
                    Mesh.Tri(Near+K,Point?Far:Far+Next,Near+Next);
                    if(!Point)Mesh.Tri(Near+K,Far+K,Far+Next);
                }
                if(Point && K)continue;
                const double A=K*2.*Pi/Sides,Wind=3.*A+2.6*J/Last;
                const V Out=Across*cos(A)+Beside*sin(A),Round=Beside*cos(A)-Across*sin(A);
                const V Normal=Point?Ahead:(Out-Ahead*Swell+Round*(3.*Flute*sin(Wind))).GetSafeNormal();
                Mesh.Vertex(Kit.At(Here.At+Out*(Here.R*(1.+Flute*cos(Wind)))),World.RotateVector(Normal),Coat(J,Point?Ahead:Out));
            }
            Near=Far;
        }
    }

    // A soft surface with shared normals. Toward leaves the front of its middle. Every
    // edge that meets a point has the same say in where it faces, however short it is,
    // or a long slope would flatten the roll beside it.
    template<class FShape,class FShade>
    void Sheet(Reef::FReefMesh& Mesh,int Rows,int Cols,V Toward,FShape&& Shape,FShade&& Shade)
    {
        const int First=Mesh.P.Num(),Row=Cols+1;
        TArray<V,TInlineAllocator<96>> Grid;
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Cols;++I)Grid.Add(Kit.At(Shape(J,I)));
        auto Node=[&](int J,int I){return Grid[J*Row+I];};
        auto Normal=[&](int J,int I)
        {
            V Down=V::ZeroVector,Along=V::ZeroVector;
            for(int S:{-1,0})
            {
                if(J+S>=0 && J+S<Rows)Down+=(Node(J+S+1,I)-Node(J+S,I)).GetSafeNormal();
                if(I+S>=0 && I+S<Cols)Along+=(Node(J,I+S+1)-Node(J,I+S)).GetSafeNormal();
            }
            return (Down^Along).GetSafeNormal();
        };
        const bool Flip=(Normal(Rows/2,Cols/2)|Kit.Turn().RotateVector(Toward))<0.;
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Cols;++I)
        {
            Mesh.Vertex(Node(J,I),Normal(J,I)*(Flip?-1.:1.),Shade(J,I));
            if(J==Rows || I==Cols)continue;
            const int A=First+J*Row+I,B=A+Row,D=B+1,E=A+1;
            if(Flip){Mesh.Tri(A,B,D);Mesh.Tri(A,D,E);}
            else{Mesh.Tri(A,D,B);Mesh.Tri(A,E,D);}
        }
    }

    // Wind-packed snow along an edge. It runs out in a round nose at both ends, and a
    // short one does with fewer rows. A bank falls away along (To-From)^Up, from
    // whatever stands behind its line.
    void Drift(int Id,V From,V To,double Wide,double High,ESnow Lie=ESnow::Roll)
    {
        if(!Ornate)return;
        double Swell[6];
        for(double& S:Swell)S=High*Frost.FRandRange(.8f,1.22f);
        if(InHall && Lie==ESnow::Roll)
        {
            const V Run=To-From,Side=(Run^V::UpVector).GetSafeNormal();
            const double Length=Run.Size(),End=FMath::Min(.4*Length,2.1*Wide+3.);
            const int Rows=FMath::Clamp(FMath::RoundToInt32(Length/16.)+6,10,40);
            const double Phase=Stray(From,2)*2.*Pi;
            Sheet(Kit.Art(Id),Rows,12,V::UpVector,[&](int J,int I)
            {
                const double T=.5-.5*cos(Pi*J/Rows),A=2.36*(I-6.)/6.;
                const double D=FMath::Max(0.,1.-FMath::Min(T,1.-T)*Length/End);
                const double U=.1+.9*sqrt(1.-D*D),P=T*4.999;
                const double Thick=FMath::Lerp(Swell[int(P)],Swell[int(P)+1],.5-.5*cos(Pi*(P-int(P))));
                const double Wind=sin(Phase+.036*T*Length),W=Wide*(.22+.78*U);
                return From+Run*T+Side*(W*(sin(A)*(.96+.09*Wind)+.12*Wind*cos(A)))+
                    Lift(Thick*(U*(.34+.69*cos(A)+.07*Wind*sin(2.*A))-.25*(1.-U)));
            },[&](int J,int I)
            {
                const double Shade=.66*FMath::Square((I-6.)/6.)+.16*FMath::Square(cos(Pi*J/Rows));
                return Mix(Snow,SnowBlue,Shade);
            });
            return;
        }
        // From one side to the other, as shares of the width and of the height. A roll
        // hangs over the edge a little and draws in again below it.
        static constexpr double Share[3][7][2]={
            {{-.7,-.14},{-1.,.42},{-.5,.96},{.44,1.},{1.,.48},{.72,-.14},{0.,0.}},
            {{-1.1,-.12},{-.66,.28},{-.3,.84},{.06,1.},{.4,.76},{.74,.24},{1.14,-.12}},
            {{-.74,.86},{-.3,1.},{.16,.7},{.64,.24},{1.2,-.12},{0.,0.},{0.,0.}}};
        const auto& Section=Share[int(Lie)];
        const int Cols=Lie==ESnow::Roll?5:Lie==ESnow::Mound?6:4;
        const double Long=(To-From).Size(),Nose=FMath::Min(.36*Long,1.5*Wide+4.);
        double At[8],Full[8];
        int Rows=0;
        auto Row=[&](double Along,double Body)
        {
            At[Rows]=Along/Long;
            Full[Rows++]=Body;
        };
        Row(0.,0.);
        Row(.3*Nose,.68);
        if(Long<130.)Row(.5*Long,1.);
        else
        {
            Row(Nose,.97);
            if(Long>300.)for(double T:{.37,.65})Row(T*Long,1.);
            Row(Long-Nose,.97);
        }
        Row(Long-.3*Nose,.68);
        Row(Long,0.);
        auto Tall=[&](double T)
        {
            const double Leg=FMath::Clamp(3.*T,0.,2.999);
            const int N=int(Leg);
            return FMath::Lerp(Swell[N+1],Swell[N+2],Leg-N);
        };
        const V Aside=((To-From)^V::UpVector).GetSafeNormal();
        Sheet(Kit.Art(Id),Rows-1,Cols,V::UpVector,[&](int J,int I)
        {
            const double Body=Full[J];
            // At the ends the snow lies flat. Unroll the overhang into
            // a single straight edge there, or its first and last facets
            // fold back onto their neighbours and cancel both tangents.
            const double Edge=Lie==ESnow::Roll && (J==0 || J==Rows-1)
                ?FMath::Lerp(Section[0][0],Section[Cols][0],double(I)/Cols):Section[I][0];
            return FMath::Lerp(From,To,At[J])+Aside*(Edge*Wide*(.42+.58*Body))+Lift(Tall(At[J])*(Section[I][1]*Body-.13*(1.-Body)));
        },[&](int,int I){return I && I<Cols?Snow:SnowBlue;});
    }
    // A pillow of snow on a flat top, with round corners. It is broadest a little way up
    // and draws in again below, where it holds on.
    void Cushion(int Id,const FBay& F,V Lo,V Hi)
    {
        if(!Ornate)return;
        constexpr int Sides=12;
        const V Mid=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs();
        const double Tall=2.*Half.Z*Frost.FRandRange(.86f,1.18f),Low=Mid.Z-Half.Z,Short=FMath::Min(Half.X,Half.Y);
        const double In[]={FMath::Min(5.,.3*Short),0.,.36*Short};
        constexpr double Up[]={-.14,.4,.9},Tilt[]={-.7,.16,.95},Blue[]={1.,.4,0.};
        auto& Mesh=Kit.Art(Id);
        const FQuat Lie=Kit.Turn(F.Turn);
        const int First=Mesh.P.Num();
        for(int Ring=0;Ring<3;++Ring)
        {
            const double Bend=FMath::Max(.2*Short,.62*Short-In[Ring]);
            const Paint Tone=Mix(Snow,SnowBlue,Blue[Ring]);
            for(int K=0;K<Sides;++K)
            {
                // Three points to a corner, and the sides run straight between them.
                const int Corner=K/3;
                const V D=Compass((2*Corner+K%3)*Pi*.25);
                const double X=(Corner==0 || Corner==3?1.:-1.)*(Half.X-In[Ring]-Bend),Y=(Corner<2?1.:-1.)*(Half.Y-In[Ring]-Bend);
                Mesh.Vertex(Kit.At(F.At(V(Mid.X+X,Mid.Y+Y,Low+Up[Ring]*Tall)+D*Bend)),
                    Lie.RotateVector(D*cos(Tilt[Ring])+Lift(sin(Tilt[Ring]))),Tone);
                if(!Ring)continue;
                const int Far=First+Ring*Sides,Near=Far-Sides,Next=(K+1)%Sides;
                Mesh.Tri(Near+K,Far+Next,Near+Next);
                Mesh.Tri(Near+K,Far+K,Far+Next);
            }
        }
        // A long one has a crown with two ends, and the rim goes to the nearer of them.
        const bool Broad=Half.Y>Half.X;
        const double Run=.7*(FMath::Max(Half.X,Half.Y)-Short);
        const int Top=Mesh.P.Num(),Rim=Top-Sides,Ends=Run>1.?2:1;
        for(int J=0;J<Ends;++J)
        {
            const double Off=Ends>1?(J?Run:-Run):0.;
            Mesh.Vertex(Kit.At(F.At(V(Mid.X+(Broad?0.:Off),Mid.Y+(Broad?Off:0.),Low+Tall))),V::UpVector,Snow);
        }
        auto Crown=[&](int K)
        {
            const int Corner=K/3;
            return Top+(Ends>1 && (Broad?Corner<2:Corner==0 || Corner==3)?1:0);
        };
        for(int K=0;K<Sides;++K)
        {
            const int Next=(K+1)%Sides,Here=Crown(K),There=Crown(Next);
            Mesh.Tri(Rim+K,There,Rim+Next);
            if(Here!=There)Mesh.Tri(Rim+K,Here,There);
        }
    }
    // A thin patch of snow on a floor. Its rim fades into whatever is Under it, and goes
    // in an easy curve through nine tongues.
    void Powder(int Id,V Heart,double Long,double Broad,const Paint& Under)
    {
        if(!Ornate)return;
        constexpr int Tongues=9;
        double Reach[Tongues];
        for(double& R:Reach)R=Frost.FRandRange(.8f,1.2f);
        auto Spot=[&](double A,double R,double Z){return Kit.At(Heart+Compass(A)*V(Long,Broad,0)*R+Lift(Z));};
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num(),Inner=K+1,Outer=Inner+Tongues;
        Mesh.Vertex(Kit.At(Heart+Lift(2.4)),V::UpVector,Snow);
        for(int J=0;J<Tongues;++J)Mesh.Vertex(Spot(J*2.*Pi/Tongues,.62*Reach[J],2.),V::UpVector,Snow);
        for(int J=0;J<2*Tongues;++J)
        {
            const int N=J/2,After=(N+1)%Tongues;
            const double R=J%2?.5625*(Reach[N]+Reach[After])-.0625*(Reach[(N+Tongues-1)%Tongues]+Reach[(N+2)%Tongues]):Reach[N];
            Mesh.Vertex(Spot(J*Pi/Tongues,R,1.),V::UpVector,Under);
        }
        for(int J=0;J<Tongues;++J)
        {
            const int Next=(J+1)%Tongues,Rim=Outer+2*J;
            Mesh.Tri(K,Inner+Next,Inner+J);
            Mesh.Tri(Inner+J,Rim+1,Rim);
            Mesh.Tri(Inner+J,Inner+Next,Rim+1);
            Mesh.Tri(Inner+Next,Outer+2*Next,Rim+1);
        }
    }
    // One icicle under Root, white where it leaves the snow. A long one is waisted where
    // the water ran down it, and hangs a little out of true.
    void Icicle(int Id,V Root,double Long)
    {
        if(!Ornate)return;
        if(InHall)
        {
            // A clear core under a rime collar. Flutes catch narrow white
            // reflections and darken to glacier blue on the reverse.
            const double A=2.*Pi*Stray(Root,1),Radius=2.2+.075*Long;
            const V Lean=Compass(A)*(.045*Long),Bright=Compass(A+.6);
            const double Waist=.43+.09*sin(A);
            const double Along[]={-2.8,-1.,.07*Long,.19*Long,Waist*Long,.59*Long,.82*Long,.94*Long,Long};
            const double Fat[]={.12,.91,1.05,.81,.48,.46,.2,.13,0.};
            FKnot Line[9];
            for(int J=0;J<9;++J)
                Line[J]={Root-Lift(Along[J])+Lean*FMath::Square(Along[J]/Long),Radius*Fat[J]};
            const Paint Blue(0x599acb,.16f,.09f,.16f);
            Tube(Id,Line,Long>30.?10:8,[&](int J,const V& Side)
            {
                const double Shine=FMath::Square(.5+.5*(Bright|Side));
                const Paint Clear=Mix(Blue,Ice,.23+.77*Shine);
                return Mix(Clear,Snow,J<3?.72:J==7?.55:.46*FMath::Square(Shine));
            },.065);
            return;
        }
        constexpr int Sides=5;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn();
        const double R=2.2+.075*Long,Bearing=2.*Pi*Stray(Root,1);
        const V Sway=Compass(Bearing)*(.05*Long);
        const bool Waisted=Long>24.;
        const int Tip=Mesh.P.Num(),Rings=Waisted?2:1;
        Mesh.Vertex(Kit.At(Root+Sway-Lift(Long)),V::DownVector,Ice);
        for(int J=0;J<Rings;++J)
        {
            // The lower ring first, if there are two, and then the root.
            const bool Low=Waisted && !J;
            const int Far=Tip+1+J*Sides;
            for(int K=0;K<Sides;++K)
            {
                const V D=Compass(Bearing+K*2.*Pi/Sides);
                Mesh.Vertex(Kit.At(Root+(Low?Sway*.4-Lift(.44*Long):Lift(2.))+D*(Low?.55*R:R)),
                    World.RotateVector((D-Lift(1.1*R/Long)).GetSafeNormal()),Low?Ice:Mix(Ice,Snow,.45));
                const int Next=(K+1)%Sides;
                Mesh.Tri(J?Far-Sides+K:Tip,Far+K,Far+Next);
                if(J)Mesh.Tri(Far-Sides+K,Far+Next,Far-Sides+Next);
            }
        }
    }
    void Icicles(int Id,V From,V To,int Count,double Longest)
    {
        if(!Ornate)return;
        for(int K=0;K<Count;++K)
        {
            const double Long=Longest*(.26+.74*FMath::Square(Frost.FRand()));
            const V Root=FMath::Lerp(From,To,(K+Frost.FRandRange(.15f,.85f))/double(Count));
            Icicle(Id,Root,Long);
        }
    }

    // A dressed block with soft edges. Eight shared corners and five faces.
    void Pillow(int Id,const FBay& F,double Deep,double Y0,double Y1,double Z0,double Z1,double Proud,double Arris,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num();
        const FQuat Lie=Kit.Turn(F.Turn);
        for(int Ring:{0,1})for(int J=0;J<4;++J)
        {
            const double S=J==1 || J==2?1.:-1.,T=J>1?1.:-1.,In=Ring?Arris:0.;
            const V Spot(Deep+(Ring?Proud:0.),(S>0.?Y1:Y0)-S*In,(T>0.?Z1:Z0)-T*In);
            const V Normal=Ring?V(1.,S*.26,T*.26):V(.4,S*.7,T*.7);
            Mesh.Vertex(Kit.At(F.At(Spot)),Lie.RotateVector(Normal.GetSafeNormal()),Tone);
        }
        for(int J=0;J<4;++J)
        {
            const int Next=(J+1)%4;
            Mesh.Tri(K+J,K+4+Next,K+Next);
            Mesh.Tri(K+J,K+4+J,K+4+Next);
        }
        Mesh.Tri(K+4,K+6,K+5);
        Mesh.Tri(K+4,K+7,K+6);
    }
    // Hand-cut courses. The higher a stone sits, the more rime it has caught.
    void Courses(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,double Tall=48.)
    {
        if(!Ornate || Y1-Y0<16. || Z1-Z0<14.)return;
        const int Rows=FMath::Max(1,FMath::RoundToInt32((Z1-Z0)/Tall));
        const double High=(Z1-Z0)/Rows;
        for(int J=0;J<Rows;++J)
        {
            const double Low=Z0+J*High;
            for(double Edge=Y0;Edge<Y1-1.;)
            {
                const bool Half=Edge<=Y0 && J%2;
                double Next=Edge+Tall*Frost.FRandRange(1.3f,2.3f)*(Half?.55:1.);
                if(Y1-Next<Tall*.75)Next=Y1;
                const Paint& Cut=Glacier[Frost.RandHelper(4)];
                const double Caught=Frost.FRand()<.1f?.85:.5*Frost.FRand()*(J+1.)/Rows;
                Pillow(Id,F,0.,Edge+1.2,Next-1.2,Low+1.1,Low+High-1.1,Frost.FRandRange(1.8f,4.6f),3.2,Mix(Cut,Rime,Caught));
                Edge=Next;
            }
        }
    }
    void Planks(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,const Paint& One,const Paint& Two,double Broad=32.)
    {
        if(!Ornate || Y1-Y0<6.)return;
        const int Count=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/Broad));
        const double Step=(Y1-Y0)/Count;
        for(int K=0;K<Count;++K)
            Pillow(Id,F,0.,Y0+K*Step+.8,Y0+(K+1)*Step-.8,Z0,Z1,1.7,2.2,Mix(One,Two,Frost.FRand()));
    }
    // Every other board is a shade lighter. The rest of the floor shows between.
    void Boards(int Id,double X0,double X1,double Y0,double Y1,double Z,bool Lengthwise,const Paint& Tone)
    {
        if(!Ornate)return;
        const double A=Lengthwise?Y0:X0,B=Lengthwise?Y1:X1;
        const int Count=FMath::Max(2,FMath::RoundToInt32((B-A)/44.));
        for(int K=0;K<Count;K+=2)
        {
            const double Near=FMath::Lerp(A,B,double(K)/Count),Far=FMath::Lerp(A,B,(K+1.)/Count);
            const Paint Worn=Mix(Tone,PineLight,.5*Frost.FRand());
            if(Lengthwise)Face(Id,V(X0,Near,Z+.7),V(X1,Near,Z+.7),V(X1,Far,Z+.7),V(X0,Far,Z+.7),V::UpVector,Worn,Worn);
            else Face(Id,V(Near,Y0,Z+.7),V(Far,Y0,Z+.7),V(Far,Y1,Z+.7),V(Near,Y1,Z+.7),V::UpVector,Worn,Worn);
        }
    }
    // The room side of a wall. Smoked boards below, lime wash above, warmest
    // near the floor where the fires are.
    void Lining(int Id,const FBay& F,double Y0,double Y1,double Base,double Top)
    {
        if(!Ornate || Y1-Y0<6.)return;
        Planks(Id,F,Y0,Y1,Base,Base+94.,PineDark,PineMid,36.);
        Dress(Id,F,V(-1,Y0,Base+93.),V(6,Y1,Base+102.),Honey);
        Face(Id,F.At(V(.9,Y0,Base+102.)),F.At(V(.9,Y1,Base+102.)),F.At(V(.9,Y1,Top-24.)),F.At(V(.9,Y0,Top-24.)),F.Out(),Limewash,LimeShade);
        Dress(Id,F,V(-1,Y0,Top-24.),V(7,Y1,Top-.5),PineDark);
    }
    // One stone cut round a corner. Main and Side face out of the two walls that meet
    // there, and Broad and Deep are how far it runs back along each of them. It is lit like
    // the other stones, and its arris is worn by a different amount at either end.
    void Coign(int Id,V Corner,V Main,V Side,double Broad,double Deep,double Low,double High,double Proud,double Arris,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn();
        const int First=Mesh.P.Num();
        // Three points on the walls and four out on the stone, below and then above.
        for(double T:{-1.,1.})
        {
            const double Edge=T<0.?Low:High,Level=Edge-T*Arris;
            const double Worn=Proud-1.3-3.4*FMath::Square(Stray(Corner+Lift(Edge),5));
            const Paint Rim=Edged(Tone,T>0.);
            const V Rise=V::UpVector*T;
            auto Lay=[&](V Spot,double Height,V Lean,const Paint& Dyed)
            {
                Mesh.Vertex(Kit.At(Spot+Lift(Height)),World.RotateVector(Lean.GetSafeNormal()),Dyed);
            };
            Lay(Corner-Side*Broad,Edge,Main*.4-Side*.7+Rise*.7,Rim);
            Lay(Corner,Edge,(Main+Side)*.45+Rise*.77,Rim);
            Lay(Corner-Main*Deep,Edge,Side*.4-Main*.7+Rise*.7,Rim);
            Lay(Corner+Main*Proud-Side*(Broad-Arris),Level,Main-Side*.26+Rise*.26,Tone);
            Lay(Corner+Main*Proud+Side*Worn,Level,Main+Side*.3+Rise*.2,Tone);
            Lay(Corner+Side*Proud+Main*Worn,Level,Side+Main*.3+Rise*.2,Tone);
            Lay(Corner+Side*Proud-Main*(Deep-Arris),Level,Side-Main*.26+Rise*.26,Tone);
        }
        // The two faces with the arris between them, the slopes above and below, both ends.
        constexpr int Cuts[][3]={{3,4,11},{3,11,10},{4,5,12},{4,12,11},{5,6,13},{5,13,12},{10,11,8},{10,8,7},{11,12,8},{12,13,9},
            {12,9,8},{0,1,4},{0,4,3},{1,5,4},{1,2,6},{1,6,5},{0,3,10},{0,10,7},{6,2,9},{6,9,13}};
        const bool Front=((Main^Side)|V::UpVector)>0.;
        for(const auto& Cut:Cuts)Mesh.Tri(First+Cut[0],First+Cut[Front?2:1],First+Cut[Front?1:2]);
    }
    // Long and short stones up a corner, level with the courses beside them. They sit on the
    // wall whose end makes the corner, so they stand and fall with that panel. Its end is
    // 40 cm of Bare block, where a common stone fills up beside every short arm.
    void Coigns(int Id,V Corner,V Main,V Side,double Base,double Top,bool Bare=true)
    {
        if(!Ornate)return;
        constexpr double End=39.2;
        const FBay F(Corner,atan2(Side.Y,Side.X));
        const double Inward=(F.Turn.GetAxisY()|Main)>0.?-1.:1.;
        const int Rows=FMath::Max(2,FMath::RoundToInt32((Top-Base)/48.));
        const double Pitch=(Top-Base)/Rows;
        for(int K=0;K<Rows;++K)
        {
            const bool Long=K%2==0;
            const double Low=Base+K*Pitch+1.1,High=Base+(K+1)*Pitch-1.1;
            const V Place=Corner+Lift(Low);
            const double Deep=Long?22.+4.*Stray(Place,2):End;
            // The lowest are the heaviest. From the fourth up they stay under 7 cm, clear of
            // the banners that hang beside some corners.
            Coign(Id,Corner,Main,Side,(Long?48.:29.)+6.*Stray(Place,1),Deep,Low,High,
                7.2-1.6*K/Rows+.4*(Stray(Place,3)-.5),2.8,Mix(Long?Rime:Quoin,Glacier[2],.35*Stray(Place,4)));
            if(!Bare || !Long)continue;
            const double Near=Inward*(Deep+1.4),Far=Inward*End;
            const Paint& Common=Glacier[FMath::Min(3,int(4.*Stray(Place,6)))];
            Pillow(Id,F,0.,FMath::Min(Near,Far),FMath::Max(Near,Far),Low,High,2.+2.4*Stray(Place,7),3.,Mix(Common,Rime,.3*Stray(Place,8)));
        }
    }
    // One row of dressed stones between two building coordinates, each about Length long.
    // Their sizes and shades belong to the place and take nothing from the stream.
    void Laid(int Id,const FBay& F,double A,double B,double Low,double High,double Proud,double Arris,double Length,const Paint& One,const Paint& Two)
    {
        if(!Ornate)return;
        Locate(F,A,B);
        auto& Mesh=Kit.Art(Id);
        const int Count=FMath::Max(1,FMath::RoundToInt32((B-A)/Length));
        const double Step=(B-A)/Count;
        double Near=A;
        for(int K=1;K<=Count;++K)
        {
            const V Place=F.At(V(0,A+K*Step,Low));
            const double Far=K<Count?A+Step*(K+.3*(Stray(Place,1)-.5)):B;
            const Paint Tone=Mix(One,Two,.6*Stray(Place,2));
            const int First=Mesh.P.Num();
            Pillow(Id,F,0.,Near+.6,Far-.6,Low,High,Proud,Arris,Tone);
            // The four points on the wall come first, and the upper two of them last.
            for(int N=0;N<4;++N)Mesh.Colors[First+N]=Edged(Tone,N>1).Color;
            Near=Far;
        }
    }
    // A pine doorcase on both skins of a wall, with a pair of horns bound together over the
    // outer one. The street doors at the gate are seen from close by, so theirs are Grand,
    // with more rings of growth and leather between two bronze beads. Nothing hangs below
    // the head of the opening.
    void Doorcase(int Id,const FBay& F,double Mid,double Half,double Base,double Head,double Deep,bool Grand=false)
    {
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            Dress(Id,F,V(-Deep-6.,Mid+S*(Half-1.),Base),V(8,Mid+S*(Half+15.),Head+3.),PineMid);
            Dress(Id,F,V(8,Mid+S*(Half+2.),Base+30.),V(10,Mid+S*(Half+10.),Head-16.),Honey);
            // A horn is open at the root, so both roots end inside the binding.
            Tusk(Id,4.8,1.,Grand?11:8,Grand?7:5,[&](double T)
            {
                return F.At(Bezier(V(13.4,Mid+S*2.,Head+20.),V(15,Mid+S*36.,Head+21.),V(15,Mid+S*62.,Head+30.),V(13,Mid+S*67.,Head+62.),T));
            });
        }
        const V Bound=F.At(V(13.5,Mid,Head+20.1)),Along=F.Turn.GetAxisY();
        if(Grand)Spun(Id,Bound,Along,8,{{-10.,4.,Bronze},{-9.2,6.,Bronze},{-7.,6.3,Bronze},{-6.,5.7,Bronze},{-6.,5.7,Leather},
            {6.,5.7,Leather},{6.,5.7,Bronze},{7.,6.3,Bronze},{9.2,6.,Bronze},{10.,4.,Bronze}});
        else Spun(Id,Bound,Along,6,{{-9.,4.2,Bronze},{0.,6.8,Bronze},{9.,4.2,Bronze}});
        Dress(Id,F,V(-Deep-9.,Mid-Half-24.,Head+2.),V(12,Mid+Half+24.,Head+26.),PineDark);
        Lozenge(Id,F,V(12.8,Mid,Head+14.),18,9,Bronze);
        Drift(Id,F.At(V(4,Mid-Half-20.,Head+26.)),F.At(V(4,Mid+Half+20.,Head+26.)),10,9);
    }
    // An amber light under a peaked head. The stones of some walls stand as much as 4.6 cm out,
    // so the glass lies clear of them. Outdoors its sill has caught snow.
    void Window(int Id,const FBay& F,double Mid,double Sill,double Half,double Tall,bool Outdoors)
    {
        if(!Ornate)return;
        constexpr double Bed=5.2,Up[]={0.,.34,.72,1.};
        const double Spring=Sill+Tall,Peak=Spring+Half*.92;
        auto Spot=[&](double Proud,double Along,double Rise){return F.At(V(Proud,Mid+Along,Rise));};
        // Six panes, each a little warmer or clearer than the next. The light is deep at the foot
        // and along the casing. The upper two reach into the peak.
        for(int J=0;J<3;++J)for(double S:{-1.,1.})
        {
            const double Low=Sill+Tall*Up[J],High=Sill+Tall*Up[J+1],Own=.24*(Stray(Spot(Bed,S*Half,Low),7)-.5);
            auto Light=[&](double T,double Aside)
            {
                Paint Tone=Mix(Ember,Amber,FMath::Clamp(T-.25*Aside+Own,0.,1.));
                Tone.Color.A*=float(1.16-.36*Aside);
                return Tone;
            };
            Glaze(Id,F.Out(),{{Spot(Bed,0,Low),Light(Up[J],0.)},{Spot(Bed,S*Half,Low),Light(Up[J],1.)},
                {Spot(Bed,S*Half,High),Light(Up[J+1],1.)},{Spot(Bed,0,J<2?High:Peak),Light(Up[J+1],0.)}});
        }
        // Glazing bars with planed edges. Their backs are in the glass, so they have none.
        auto Bar=[&](V From,V To,double Proud)
        {
            constexpr double Edge[]={-2.5,-1.5,1.5,2.5};
            const V Out=F.Out(),Aside=((To-From)^Out).GetSafeNormal();
            auto Rim=[&](V End,int I){return End+Aside*Edge[I]+Out*(I%3?Proud:-.4);};
            for(int I=0;I<3;++I)Face(Id,Rim(From,I),Rim(To,I),Rim(To,I+1),Rim(From,I+1),Aside*(I-1.)+Out,PineDark,PineDark);
        };
        Bar(Spot(Bed,0,Sill),Spot(Bed,0,Peak),2.8);
        for(int J:{1,2})Bar(Spot(Bed,-Half,Sill+Tall*Up[J]),Spot(Bed,Half,Sill+Tall*Up[J]),2.3);
        for(double S:{-1.,1.})
        {
            Dress(Id,F,V(-1,Mid+S*Half,Sill),V(Bed+5.,Mid+S*(Half+9.),Spring+3.),PineDark);
            Spar(Id,Spot(5.6,S*(Half+10.),Spring-4.),Spot(5.6,-S*3.,Peak+8.),5.,5.6,PineDark,F.Out());
        }
        Dress(Id,F,V(-1,Mid-Half-15.,Sill-11.),V(16,Mid+Half+15.,Sill),PineMid);
        if(!Outdoors)return;
        Drift(Id,F.At(V(9,Mid-Half-12.,Sill)),F.At(V(9,Mid+Half+12.,Sill)),8,9);
        Icicles(Id,F.At(V(14,Mid-Half-10.,Sill-11.)),F.At(V(14,Mid+Half+10.,Sill-11.)),3,20);
    }
    // A round iron bar with both of its ends out of sight, so it has no caps.
    void Strut(int Id,V From,V To,double R,int Sides)
    {
        const FKnot Line[]={{From,R},{To,R}};
        Tube(Id,Line,Sides,[](int,const V&){return Iron;});
    }
    // An iron lantern with amber glass, which glows deepest at its foot. It reaches 1.3 R below
    // its heart. The hood draws in to a neck that ends Neck above the heart, inside whatever
    // the lantern hangs from.
    void Lantern(int Id,V Heart,double R,double Neck)
    {
        if(!Ornate)return;
        // The brim, the waist and the lip of the cup are its outline, so they are the roundest.
        // Eight points will do for whatever is close to the axle.
        const int Span=R>16.?4:3,Glazed=4*Span,Broad=R>16.?24:20;
        Kit.Kindle(Id,Kit.At(Heart),R,0xff9238);
        // The iron parts the glass into eight panes, four over four. Each was blown rounder than
        // the whole, so it holds a reflection of its own. The flame stands behind the waist, and
        // from there the light deepens towards the iron on every side.
        constexpr double Up[]={-1.,-.08,1.},Glass[]={.58,.85,.9},Tilt[]={-.52,-.08,-.3,.2};
        auto Dyed=[](double Warm,double Glow)
        {
            Paint Tone=Polished(Mix(Ember,Amber,Warm));
            Tone.Color.A=float(.25*Glow);
            return Tone;
        };
        const Paint Clear[]={Dyed(.1,1.15),Dyed(1.2,1.55),Dyed(.6,.85)};
        const Paint Deep[]={Dyed(0.,.55),Dyed(.35,.85),Dyed(.15,.42)};
        auto& Mesh=Kit.Art(Id);
        for(int Tier=0;Tier<2;++Tier)for(int K=0;K<4;++K)for(int J=0;J<2;++J)for(int I=0;I<=Span;++I)
        {
            const int N=Mesh.P.Num(),Row=Tier+J;
            const double Middle=(K+.5)*Pi*.5,Off=(double(I)/Span-.5)*Pi*.5;
            Mesh.Vertex(Kit.At(Heart+(Compass(Middle+Off)*Glass[Row]+Lift(Up[Row]))*R),
                Kit.Turn().RotateVector((Compass(Middle+1.25*Off)+Lift(Tilt[2*Tier+J])).GetSafeNormal()),I%Span?Clear[Row]:Deep[Row]);
            if(!J || !I)continue;
            Mesh.Tri(N-Span-2,N,N-Span-1);
            Mesh.Tri(N-Span-2,N-1,N);
        }
        // Four round bars are let into the glass. They stand in the cup, end under the hood, and
        // a hoop holds them at the waist.
        for(int K=0;K<4;++K)
        {
            const V D=Compass(K*Pi*.5),Side=Compass((K+1)*Pi*.5);
            for(int J=0;J<3;++J)for(int I=-1;I<2;++I)
            {
                const int N=Mesh.P.Num();
                const double Out=(J?Glass[J]:.595)+(I?-.02:.07),Rise=J?Up[J]:-.95;
                Mesh.Vertex(Kit.At(Heart+(D*Out+Side*(.07*I)+Lift(Rise))*R),
                    Kit.Turn().RotateVector(D*(I?.5:1.)+Side*(.866*I)),Iron);
                if(!J || I<0)continue;
                Mesh.Tri(N-4,N,N-3);
                Mesh.Tri(N-4,N-1,N);
            }
        }
        // Handling has rubbed the proud edges bright, and the flame warms the iron beside it.
        const Paint Rubbed=Mix(Iron,Rime,.06),Heated=Mix(Iron,Ember,.12);
        Spun(Id,Heart,V::UpVector,Glazed,{{-.11*R,.82*R,Iron},{0.,.945*R,Rubbed,Broad},{.11*R,.84*R,Iron}});
        // The hood flares over the glass from a rolled brim. The cup has a rolled lip as well, and
        // that closes on the glass, so nobody can look down inside.
        Spun(Id,Heart,V::UpVector,8,{{.97*R,.78*R,Heated},{.945*R,1.17*R,Iron,Broad},{1.01*R,1.2*R,Rubbed,Broad},{1.2*R,.66*R,Iron,Glazed},
            {1.4*R,.3*R,Iron},{Neck,1.1,Iron}});
        Spun(Id,Heart,V::UpVector,8,{{-1.3*R,0.,Iron},{-1.19*R,.36*R,Iron},{-.94*R,.72*R,Rubbed,Broad},{-.9*R,.57*R,Heated,Glazed}});
    }
    // A lantern under a floor or a beam. It ends 2.9 R below its cord, which is an iron rod held
    // by a square nut in a plate. A hook that lies inside a joist is out of sight. There the neck
    // goes straight into a strap, bent up round both sides of the timber.
    void Lamp(int Id,V Hook,double Cord,double R)
    {
        if(!Ornate)return;
        const V Heart=Hook-Lift(Cord+1.6*R);
        // This bay faces down. Its Y is that of the plan and its Z runs along X.
        const FBay Down(Hook,FQuat(V::RightVector,Pi*.5));
        if(const FBox* Joist=Timbers.FindByPredicate([&](const FBox& Beam){return Beam.IsInside(Hook);}))
        {
            const V Lo=Joist->Min-Hook,Hi=Joist->Max-Hook;
            const bool AlongY=Hi.X-Lo.X<Hi.Y-Lo.Y;
            Pillow(Id,Down,-Lo.Z-3.5,AlongY?-3.4:Lo.Y-.9,AlongY?3.4:Hi.Y+.9,AlongY?Lo.X-.9:-3.4,AlongY?Hi.X+.9:3.4,4.7,1.,Iron);
            Lantern(Id,Heart,R,Joist->Min.Z-Heart.Z);
            return;
        }
        Pillow(Id,Down,-.3,-5.8,5.8,-5.8,5.8,1.7,1.4,Iron);
        Pillow(Id,Down,1.2,-2.5,2.5,-2.5,2.5,1.6,.7,Iron);
        Strut(Id,Hook,Heart+Lift(1.6*R),1.4,6);
        Lantern(Id,Heart,R,1.8*R);
    }
    // A lantern on a bent iron arm. The arm is one bar. It stands in a shoe on a nailed plate,
    // under a strap, and climbs close to the wall so that it is clear of the brim. Then it bows
    // out over the hood, dips where the lantern hangs from a bronze ring and curls up at its tip.
    void Sconce(int Id,const FBay& F,double Along,double Up,double R)
    {
        if(!Ornate)return;
        const double Far=1.9*R;
        auto Spot=[&](double Out,double Rise){return F.At(V(Out,Along,Up+Rise));};
        // How far out, as a share of the way to the hook, then how far up and how thick. The knots
        // lie closest in the bow and in the curl, so that both look round.
        constexpr double Bend[][3]={{.225,-23.,2.4},{.225,-1.3,2.2},{.261,1.7,2.15},{.362,3.9,2.1},{.502,4.9,2.05},{.647,4.3,2.},{1.,1.8,1.9},
            {1.162,2.5,1.7},{1.255,4.2,1.55},{1.284,6.6,1.4},{1.246,8.75,1.25},{1.167,9.95,1.1},{1.083,10.,.85},{1.024,9.2,0.}};
        constexpr int Knots=UE_ARRAY_COUNT(Bend);
        FKnot Arm[Knots];
        for(int J=0;J<Knots;++J)Arm[J]={Spot(Bend[J][0]*Far,Bend[J][1]),Bend[J][2]};
        const Paint Rubbed=Mix(Iron,Rime,.06);
        Tube(Id,Arm,6,[&](int J,const V&){return J>7?Rubbed:Iron;});
        // The plate goes right back to the wall between the stones, and stands out from the
        // proudest of them. After it come the shoe, the strap and four nails.
        Pillow(Id,F,-.5,Along-6.2,Along+6.2,Up-30.,Up-8.,6.1,1.9,Iron);
        Pillow(Id,F,5.,Along-3.5,Along+3.5,Up-25.6,Up-20.4,3.4,1.2,Iron);
        Pillow(Id,F,5.,Along-3.3,Along+3.3,Up-16.6,Up-13.,3.,1.,Iron);
        for(double Y:{-3.3,3.3})for(double Z:{-27.1,-11.4})Spun(Id,F.At(V(5.5,Along+Y,Up+Z)),F.Out(),5,{{0.,.95,Iron},{1.,0.,Rubbed}});
        Spun(Id,Spot(Far-1.4,1.8),F.Out(),8,{{0.,1.6,Bronze},{1.4,3.2,Bronze},{2.8,1.6,Bronze}});
        Lantern(Id,Spot(Far,0.)-Lift(2.+1.6*R),R,2.+1.6*R);
    }

    // Hanging cloth. In the wind material the first UV channel is sway, so it
    // is nothing at the batten and grows towards the tails.
    void Banner(int Id,const FBay& F,double Mid,double Top,double Half,double Drop,const Paint& Cloth,const Paint& Hem)
    {
        if(!Ornate)return;
        constexpr int Folds=8;
        // The hems have points of their own beside the cloth, for the change of dye.
        constexpr double Lanes[]={-1.,-.8,-.8,0.,.8,.8,1.};
        constexpr int Cols=UE_ARRAY_COUNT(Lanes);
        Dress(Id,F,V(-2,Mid-Half-8.,Top-3.),V(16,Mid+Half+8.,Top+4.),Bronze);
        auto& Silk=Kit.Ribbon(Id);
        const FQuat World=Kit.Turn();
        auto Spot=[&](double T,double Lane,double Proud)
        {
            const double Fall=Drop*T*(1.-.2*T*(1.-FMath::Abs(Lane)));
            return F.At(V(11.+Proud+5.*T*sin(4.6*T+1.3*Lane),Mid+Lane*Half*(1.-.1*T),Top-Fall));
        };
        // Taken from the curve of the cloth itself, so the light crosses the seams.
        auto Facing=[&](double T,double Lane)
        {
            constexpr double Bit=.01;
            const V Fall=Spot(T+Bit,Lane,0.)-Spot(T-Bit,Lane,0.),Along=Spot(T,Lane+Bit,0.)-Spot(T,Lane-Bit,0.);
            return World.RotateVector((Fall^Along).GetSafeNormal());
        };
        auto Sewn=[&](Paint Dyed,double T,double Lane,double Proud,double Side)
        {
            Dyed.Rough=float(.75*T*T);
            Dyed.Metal=0.f;
            Silk.Vertex(Kit.At(Spot(T,Lane,Proud)),Facing(T,Lane)*Side,Dyed);
        };
        const int First=Silk.P.Num();
        for(int J=0;J<=Folds;++J)for(int I=0;I<Cols;++I)
        {
            const double T=double(J)/Folds;
            Paint Dyed=I<2 || I>4?Hem:Cloth;
            // A shade darker under the batten.
            Dyed.Color*=float(FMath::Lerp(.8,1.,FMath::Min(1.,4.*T)));
            Sewn(Dyed,T,Lanes[I],0.,1.);
            if(!J || !I || Lanes[I]==Lanes[I-1])continue;
            const int D=First+J*Cols+I,B=D-Cols;
            Silk.Tri(D-1,B,D);
            Silk.Tri(D-1,B-1,B);
        }
        // The six-armed frost star of the house, sewn to both faces.
        const double Reach=Half*.62;
        for(double Side:{-1.,1.})
        {
            const int Eye=Silk.P.Num();
            Sewn(Linen,.36,0.,1.4*Side,Side);
            for(int K=0;K<12;++K)
            {
                // Tips and hollows take turns round the eye.
                const double A=K*Pi/6.+Pi*.5,R=K%2?.3*Reach:Reach;
                Sewn(Linen,.36-R*sin(A)/Drop,R*cos(A)/Half,1.4*Side,Side);
                const int Here=Eye+1+K,Next=Eye+1+(K+1)%12;
                Silk.Tri(Eye,Side>0.?Next:Here,Side>0.?Here:Next);
            }
        }
    }
    // A long swallow-tailed streamer in bars of two colours. Every flag on the island
    // flies downwind.
    void Streamer(int Id,V Hoist,double Reach,double Broad,const Paint& One,const Paint& Two)
    {
        if(!Ornate)return;
        constexpr int Bars=7;
        auto& Silk=Kit.Ribbon(Id);
        const V Wind=Kit.Heading.UnrotateVector(V(.912,.41,0.)),Aside(-Wind.Y,Wind.X,0.);
        auto Spot=[&](double T,double Lane)
        {
            // The middle of the free end is cut back between the two tails.
            const double U=T-.1*T*T*T*T*(1.-FMath::Abs(Lane));
            return Hoist+Wind*(Reach*U)+Aside*(.12*Reach*sin(5.2*U)*U)+Lift(Lane*Broad*(1.-.72*U)-.26*Reach*U*U);
        };
        for(int N=0;N<Bars;++N)for(int J=0;J<3;++J)for(int I=0;I<3;++I)
        {
            constexpr double Bit=.01;
            const double T=(N+.5*J)/Bars,Lane=I-1.;
            const V Along=Spot(T+Bit,Lane)-Spot(T-Bit,Lane),Rise=Spot(T,Lane+Bit)-Spot(T,Lane-Bit);
            Paint Dyed=N%3==2?Two:One;
            Dyed.Rough=float(1.7*T);
            Dyed.Metal=0.f;
            const int D=Silk.P.Num();
            Silk.Vertex(Kit.At(Spot(T,Lane)),Kit.Turn().RotateVector((Along^Rise).GetSafeNormal()),Dyed);
            if(!J || !I)continue;
            Silk.Tri(D-4,D,D-1);
            Silk.Tri(D-4,D-3,D);
        }
    }

    // A curved horn. Growth rings crowd round its root and wear away towards a smooth
    // point, and frost pales whatever is turned up. Curve maps 0 to 1 onto its centre
    // line.
    void Tusk(int Id,double R0,double R1,int Rows,int Sides,TFunctionRef<V(double)> Curve,double Flute=0.)
    {
        if(!Ornate)return;
        // Three rows to a ring: its crest, and a slope on either side of the hollow.
        constexpr double Worn=.6;
        const int Ribbed=FMath::Max(0,(Rows-5)/3)*3;
        auto Place=[&](int J)
        {
            if(J<Ribbed)return Worn*FMath::Pow(double(J)/Ribbed,1.15);
            const double Start=Ribbed?Worn:0.;
            return Start+(1.-Start)*(J-Ribbed)/(Rows-Ribbed);
        };
        auto Ring=[&](int J){return J<Ribbed?1.-Place(J)/Worn:0.;};
        TArray<FKnot,TInlineAllocator<32>> Line;
        for(int J=0;J<=Rows;++J)
        {
            const double T=Place(J);
            Line.Add({Curve(T),J==Rows?0.:FMath::Lerp(R0,R1,T)*(1.+Ring(J)*(J%3?-.035:.05))});
        }
        Tube(Id,Line,Sides,[&](int J,const V& Out)
        {
            const double T=Place(J);
            Paint Tone=Mix(BoneShade,Bone,FMath::Min(1.,1.6*T));
            if(J%3)Tone.Color*=float(1.-.24*Ring(J));
            return Mix(Tone,Rime,.3*(1.-T)*FMath::Max(0.,Out.Z));
        },Flute);
    }
    // Snow that has settled along the top of a horn, between two places on its curve. With
    // a Salt its swells belong to the place and take nothing from the stream.
    void Mantle(int Id,double From,double To,double R0,double R1,double Thick,TFunctionRef<V(double)> Curve,int Salt=0)
    {
        if(!Ornate)return;
        double Swell[6];
        for(int N=0;N<6;++N)Swell[N]=Thick*(Salt?.8+.42*Stray(Curve(From),Salt+N):double(Frost.FRandRange(.8f,1.22f)));
        if(InHall)
        {
            Sheet(Kit.Art(Id),30,16,V::UpVector,[&](int J,int I)
            {
                const double U=J/30.,T=FMath::Lerp(From,To,U),W=.5-.5*cos(10.*Pi*U);
                const V Ahead=(Curve(T+.003)-Curve(T-.003)).GetSafeNormal();
                const V Up=(V::UpVector-Ahead*Ahead.Z).GetSafeNormal();
                const int N=FMath::Min(4,J/6);
                const double Body=sqrt(sin(Pi*U)),Wind=sin(8.*U+Stray(Curve(From),11));
                const double A=(I/8.-1.)*(.58+.57*Body+.12*Wind)+.1*Wind;
                const double D=FMath::Lerp(Swell[N],Swell[N+1],W);
                const double Above=D*(Body*(.45+.95*cos(Pi*(I-8.)/12.))-.43);
                return Curve(T)+(Up*cos(A)+(Ahead^Up)*sin(A))*(FMath::Lerp(R0,R1,T)+Above);
            },[](int J,int I)
            {
                return Mix(Snow,SnowBlue,.62*FMath::Square((I-8.)/8.)+.2*FMath::Square((J-15.)/15.));
            });
            return;
        }
        constexpr double Full[]={0.,.68,.97,1.,.92,.64,0.},Turn[]={-1.,-.64,0.,.64,1.},Deep[]={-.2,.7,1.,.7,-.2};
        Sheet(Kit.Art(Id),6,4,V::UpVector,[&](int J,int I)
        {
            const double T=FMath::Lerp(From,To,J/6.),A=Turn[I]*(.5+.5*Full[J]);
            const V Ahead=(Curve(T+.01)-Curve(T-.01)).GetSafeNormal(),Up=(V::UpVector-Ahead*Ahead.Z).GetSafeNormal();
            const double Body=Deep[I]*Full[J]-.25*(1.-Full[J]);
            return Curve(T)+(Up*cos(A)+(Ahead^Up)*sin(A))*(FMath::Lerp(R0,R1,T)+Swell[FMath::Min(J,5)]*Body);
        },[](int,int I){return I%4?Snow:SnowBlue;});
    }
    // Open links of bent rod, every other one turned on edge. With eight bends a link has
    // round ends. Six will do for one that is only seen from afar.
    void Chain(int Id,V From,V To,double Pitch,int Bends=6)
    {
        if(!Ornate)return;
        const int Cross=Bends>=12?6:3;
        const int Count=FMath::Max(2,FMath::RoundToInt32((To-From).Size()/Pitch));
        const V Step=(To-From)/Count,Along=Step.GetSafeNormal();
        const V Flat=(Along^(FMath::Abs(Along.Z)<.98?V::UpVector:V::ForwardVector)).GetSafeNormal(),Edge=Flat^Along;
        // The ends of a link lie inside its neighbours, as far as the rod is thick.
        const double Gauge=.09*Pitch,Wide=.2*Pitch,Stretch=.5*Step.Size()+Gauge-Wide;
        auto& Mesh=Kit.Art(Id);
        for(int N=0;N<Count;++N)
        {
            const V Heart=From+Step*(N+.5),Aside=N%2?Edge:Flat,Face=Along^Aside;
            const int First=Mesh.P.Num();
            for(int B=0;B<Bends;++B)
            {
                const double A=(B+(Bends>6?.5:0.))*2.*Pi/Bends;
                const V D=Along*cos(A)+Aside*sin(A),Core=Heart+Along*(cos(A)>0.?Stretch:-Stretch)+D*Wide;
                for(int K=0;K<Cross;++K)
                {
                    const V Out=D*cos(K*2.*Pi/Cross)+Face*sin(K*2.*Pi/Cross);
                    Mesh.Vertex(Kit.At(Core+Out*Gauge),Kit.Turn().RotateVector(Out),Iron);
                    const int Here=First+B*Cross,There=First+(B+1)%Bends*Cross,Next=(K+1)%Cross;
                    Mesh.Tri(Here+K,There+Next,There+K);
                    Mesh.Tri(Here+K,Here+Next,There+Next);
                }
            }
        }
    }

    // ---- Breastworks ----------------------------------------------------
    // Pine boarding between two points on a deck. It hides a crouched body and
    // a standing player aims across it.
    void Rail(int Id,V From,V To,bool Snowy=true,double Tall=92.)
    {
        const V Run=To-From;
        const double Half=Run.Size2D()*.5;
        const FBay F((From+To)*.5,atan2(Run.Y,Run.X)-Pi*.5);
        Mass(Id,F,V(-6,-Half,0),V(6,Half,Tall),PineMid);
        if(!Ornate)return;
        Dress(Id,F,V(-9,-Half,Tall-8.),V(9,Half,Tall+2.),PineDark);
        Dress(Id,F,V(-8,-Half,0),V(8,Half,11),PineDark);
        const int Bays=FMath::Max(1,FMath::RoundToInt32(Half/58.));
        const double Pitch=Half/Bays;
        for(double S:{-1.,1.})
        {
            const FBay Side(F.At(V(S*6.,0,0)),F.Turn*FQuat(V::UpVector,S>0.?0.:Pi));
            for(int K=0;K<Bays;++K)
            {
                // A crossed brace in each bay, with a bronze stud where they meet.
                const double Y=(2*K+1)*Pitch-Half;
                for(double D:{-1.,1.})
                    Spar(Id,Side.At(V(1.2,Y-Pitch+5.,46.-D*34.)),Side.At(V(1.2,Y+Pitch-5.,46.+D*34.)),4.6,1.6,Honey,Side.Out());
                Lozenge(Id,Side,V(3.4,Y,46),9,9,Bronze);
            }
        }
        if(Snowy)Drift(Id,F.At(V(0,-Half+2.,Tall+2.)),F.At(V(0,Half-2.,Tall+2.)),10,12);
    }
    // A sill and broad merlons with firing gaps. Stone on the terrace, smoked
    // boards on the towers. The bay lies on the deck, along the middle line.
    void Battlement(int Id,const FBay& F,double Half,int Count,double Broad,bool Stone)
    {
        constexpr double Sill=58.,Top=140.;
        const double Deep=Stone?14.:9.;
        const Paint& Tone=Stone?Joint:PineMid;
        Mass(Id,F,V(-Deep,-Half,0),V(Deep,Half,Sill),Tone);
        for(int K=0;K<Count;++K)
        {
            const double Y=Half*((2.*K+1.)/Count-1.),Reach=Broad*.5;
            Mass(Id,F,V(-Deep,Y-Reach,Sill),V(Deep,Y+Reach,Top),Tone);
            Cushion(Id,F,V(-Deep-6.,Y-Reach-6.,Top),V(Deep+6.,Y+Reach+6.,Top+22.));
        }
        if(!Ornate)return;
        const FBay Front(F.At(V(Deep,0,0)),F.Turn),Back=Front.Behind(2.*Deep);
        for(const FBay* Skin:{&Front,&Back})
        {
            if(Stone)Courses(Id,*Skin,-Half,Half,1,Sill-1.,29);
            else Planks(Id,*Skin,-Half,Half,8,Sill-6.,PineDark,PineMid,26);
            for(int K=0;K<Count;++K)
            {
                const double Y=(Skin==&Front?1.:-1.)*Half*((2.*K+1.)/Count-1.),Reach=Broad*.5;
                if(Stone)Courses(Id,*Skin,Y-Reach+1.,Y+Reach-1.,Sill+1.,Top-1.,40);
                else
                {
                    Planks(Id,*Skin,Y-Reach,Y+Reach,Sill,Top-7.,PineDark,PineLight,24);
                    Dress(Id,*Skin,V(-1,Y-Reach-3.,Top-9.),V(5,Y+Reach+3.,Top),Honey);
                }
                Lozenge(Id,*Skin,V(Stone?5.4:3.,Y,100),11,16,Stone?Bronze:Gold);
            }
        }
        // Snow lies in the gaps. Beside a merlon its nose is out of sight in the boards or
        // stones, so it meets them at its full height.
        for(int K=0;K<=Count;++K)
        {
            const double From=K?Half*((2.*K-1.)/Count-1.)+Broad*.5:-Half,To=K<Count?Half*((2.*K+1.)/Count-1.)-Broad*.5:Half;
            if(To-From>16.)Drift(Id,F.At(V(0,From+(K?-9.:1.),Sill)),F.At(V(0,To+(K<Count?9.:-1.),Sill)),Deep+2.,11);
        }
    }

    // ---- Walls and floors -----------------------------------------------
    // The plan itself, for ornament placed in building coordinates.
    const FBay Plan{V::ZeroVector,0.};

    // One skin of a wall, laid around its opening.
    void Clad(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,FGap G,ESkin Skin)
    {
        if(!Ornate || Skin==ESkin::Bare)return;
        auto Piece=[&](double From,double To,double Low,double High)
        {
            if(To-From<10. || High-Low<10.)return;
            if(Skin==ESkin::Stone)Courses(Id,F,From,To,Low,High);
            else if(Skin==ESkin::Pine || High-Low<200.)Planks(Id,F,From,To,Low,High,PineDark,PineMid);
            else Lining(Id,F,From,To,Low,High);
        };
        Piece(Y0,G.Y0,Z0,Z1);
        Piece(G.Y1,Y1,Z0,Z1);
        Piece(G.Y0,G.Y1,Z0,G.Sill);
        Piece(G.Y0,G.Y1,G.Head,Z1);
    }
    // A wall on the face F between two building coordinates. Its blocks and
    // both skins are one group. An opening with no height means a solid wall.
    int Wall(Part Type,const FBay& F,double From,double To,double Z0,double Z1,double Deep,
        ESkin Front,ESkin Back,FGap G={},std::initializer_list<int> Below={})
    {
        const int Id=Panel(Type,Below);
        Locate(F,From,To);
        if(G.Head>G.Sill)Locate(F,G.Y0,G.Y1);
        else G.Y0=G.Y1=To;
        Pierced(Id,F,From,To,Z0,Z1,Deep,G,Type==Part::Timber?PineDark:Joint);
        const double Base=FMath::Max(Z0,0.);
        Clad(Id,F,From,To,Base,Z1,G,Front);
        Clad(Id,F.Behind(Deep),-To,-From,Base,Z1,FGap{-G.Y1,-G.Y0,G.Sill,G.Head},Back);
        return Id;
    }
    // A dark footing at the foot of a wall, with snow blown against it.
    void Plinth(int Id,const FBay& F,double A,double B)
    {
        if(!Ornate)return;
        Locate(F,A,B);
        Dress(Id,F,V(-2,A,-8),V(11,B,28),Footing);
        Dress(Id,F,V(-2,A,28),V(7,B,35),Quoin);
        Drift(Id,F.At(V(22,A+4.,-4)),F.At(V(22,B-4.,-4)),30,34,ESnow::Bank);
    }
    // The same footing where no snow hides it, laid stone by stone.
    void Footings(int Id,const FBay& F,double A,double B)
    {
        Laid(Id,F,A,B,-8.,30.5,12.,2.4,70.,Footing,Joint);
        Laid(Id,F,A,B,27.5,36.6,8.,1.8,50.,Quoin,Glacier[2]);
    }
    // And where it turns a corner. This stands a little prouder than a Plinth and covers
    // the ends of one.
    void Footstone(int Id,V Corner,V Main,V Side)
    {
        Coign(Id,Corner,Main,Side,74.,39.4,-8.,31.,12.6,2.6,Footing);
        Coign(Id,Corner,Main,Side,58.,39.4,27.5,37.4,9.4,1.8,Quoin);
    }
    // The dressing of a real firing window, with shutters folded back.
    void Casement(int Id,const FBay& F,double A,double B,double Sill,double Head,double Deep)
    {
        if(!Ornate)return;
        Locate(F,A,B);
        const double Mid=(A+B)*.5,Half=(B-A)*.5;
        for(double S:{-1.,1.})
        {
            Dress(Id,F,V(-Deep-4.,Mid+S*(Half-3.),Sill-2.),V(8,Mid+S*(Half+10.),Head+3.),PineDark);
            const double Near=Mid+S*(Half+13.),Far=Near+S*Half*.86;
            Dress(Id,F,V(1,Near,Sill+1.),V(6,Far,Head-2.),PineLight);
            for(double T:{.18,.82})
            {
                const double Up=FMath::Lerp(Sill,Head,T);
                Dress(Id,F,V(6,Near+S*3.,Up-5.),V(9,Far-S*3.,Up+5.),PineDark);
            }
            Lozenge(Id,F,V(9.4,(Near+Far)*.5,(Sill+Head)*.5),11,17,Gold);
        }
        Dress(Id,F,V(-Deep-6.,Mid-Half-13.,Head),V(11,Mid+Half+13.,Head+14.),PineMid);
        Dress(Id,F,V(-Deep-9.,Mid-Half-15.,Sill-10.),V(17,Mid+Half+15.,Sill),PineMid);
        Drift(Id,F.At(V(3,Mid-Half-11.,Head+14.)),F.At(V(3,Mid+Half+11.,Head+14.)),8,9);
        Drift(Id,F.At(V(9,Mid-Half-12.,Sill)),F.At(V(9,Mid+Half+12.,Sill)),8,9);
        Icicles(Id,F.At(V(15,Mid-Half-12.,Sill-10.)),F.At(V(15,Mid+Half+12.,Sill-10.)),5,26);
    }
    // Stepped brackets under an overhang, each with a carved nose.
    void Corbels(int Id,const FBay& F,double A,double B,double Under,double Reach,int Count)
    {
        if(!Ornate)return;
        Locate(F,A,B);
        for(int K=0;K<Count;++K)
        {
            const double Y=FMath::Lerp(A,B,(K+.5)/Count);
            Dress(Id,F,V(-2,Y-10.,Under-26.),V(Reach,Y+10.,Under),PineDark);
            Dress(Id,F,V(-2,Y-8.,Under-56.),V(Reach*.58,Y+8.,Under-26.),PineMid);
            Dress(Id,F,V(-2,Y-6.,Under-82.),V(Reach*.26,Y+6.,Under-56.),PineDark);
            Lozenge(Id,F,V(Reach+.7,Y,Under-13.),6,9,Honey);
        }
    }
    // The open edge of a floor. A cut board with icicles under it.
    void Fringe(int Id,V From,V To,V Out,double Longest=34.)
    {
        if(!Ornate)return;
        const double Half=(To-From).Size()*.5;
        const FBay F((From+To)*.5,atan2(Out.Y,Out.X));
        Dress(Id,F,V(-3,-Half,-FloorDeep-9.),V(5,Half,-1),PineDark);
        Dress(Id,F,V(5,-Half,-9),V(8,Half,-1),PineLight);
        const int Teeth=FMath::Max(2,FMath::RoundToInt32(Half/28.));
        const double R=Half/Teeth;
        for(int K=0;K<Teeth;++K)
        {
            const double Y=Half*((2.*K+1.)/Teeth-1.);
            Shard(Id,F.At(V(4.6,Y-R+2.,-FloorDeep-9.)),F.At(V(4.6,Y+R-2.,-FloorDeep-9.)),F.At(V(4.6,Y,-FloorDeep-24.)),Out,K%2?PineMid:PineDark);
        }
        Icicles(Id,F.At(V(1,-Half+8.,-FloorDeep-8.)),F.At(V(1,Half-8.,-FloorDeep-8.)),FMath::Max(3,FMath::RoundToInt32(Half/30.)),Longest);
    }
    // A stone band marks a floor on the outside of a wall and gathers snow. Where it is Cut
    // into stones of its own, only the snow and the icicles are left to do here.
    void Band(int Id,const FBay& F,double A,double B,double Top,bool Cut=false)
    {
        if(!Ornate)return;
        Locate(F,A,B);
        if(!Cut)Dress(Id,F,V(-2,A,Top-30.),V(10,B,Top+7.),Quoin);
        Drift(Id,F.At(V(5,A+4.,Top+7.)),F.At(V(5,B-4.,Top+7.)),9,13);
        Icicles(Id,F.At(V(8,A+8.,Top-30.)),F.At(V(8,B-8.,Top-30.)),FMath::Max(2,FMath::RoundToInt32((B-A)/46.)),30);
    }
    // Posts, rails and crossed braces over boards, as this house builds them.
    void Framing(int Id,const FBay& F,double A,double B,double Low,double High)
    {
        if(!Ornate)return;
        Locate(F,A,B);
        const int Bays=FMath::Max(1,FMath::RoundToInt32((B-A)/190.));
        const double Pitch=(B-A)/Bays,Mid=(Low+High)*.5;
        for(int K=0;K<=Bays;++K)
        {
            const double Y=FMath::Clamp(A+K*Pitch,A+9.,B-9.);
            Dress(Id,F,V(-1,Y-9.,Low),V(6,Y+9.,High),PineDark);
            if(K==Bays)break;
            for(double D:{-1.,1.})
                Spar(Id,F.At(V(2,A+K*Pitch+18.,Mid-D*(Mid-Low-18.))),F.At(V(2,A+(K+1)*Pitch-18.,Mid+D*(Mid-Low-18.))),6.5,2.4,PineLight,F.Out());
            Lozenge(Id,F,V(5,A+(K+.5)*Pitch,Mid),13,13,Bronze);
        }
        for(double Z:{Low+8.,High-8.})Dress(Id,F,V(-1,A,Z-8.),V(7,B,Z+8.),PineDark);
    }
    // Beams under a floor. They run across X or across Y.
    void Joists(int Id,double X0,double X1,double Y0,double Y1,double Under,bool AcrossX)
    {
        if(!Ornate)return;
        const double A=AcrossX?X0:Y0,B=AcrossX?X1:Y1;
        const int Count=FMath::Max(2,FMath::RoundToInt32((B-A)/118.));
        for(int K=0;K<Count;++K)
        {
            const double T=FMath::Lerp(A,B,(K+.5)/Count);
            const V Lo=AcrossX?V(T-7.,Y0+4.,Under-15.):V(X0+4.,T-7.,Under-15.);
            const V Hi=AcrossX?V(T+7.,Y1-4.,Under+2.):V(X1-4.,T+7.,Under+2.);
            Dress(Id,Plan,Lo,Hi,PineDark);
            Timbers.Emplace(Lo,Hi);
        }
    }
    // A boarded floor between two corners, on its own joists.
    int Deck(double X0,double X1,double Y0,double Y1,double Top,bool Lengthwise,std::initializer_list<int> Below={})
    {
        if(X0>X1)Swap(X0,X1);
        if(Y0>Y1)Swap(Y0,Y1);
        const int Id=Panel(Part::Floor,Below);
        Mass(Id,V(X0,Y0,Top-FloorDeep),V(X1,Y1,Top),PineMid);
        Boards(Id,X0+2.,X1-2.,Y0+2.,Y1-2.,Top,Lengthwise,PineMid);
        Joists(Id,X0,X1,Y0,Y1,Top-FloorDeep,Lengthwise);
        return Id;
    }
    // Stone flags for the terrace, which carries two flights and a parapet.
    int Flagstones(double X0,double X1,double Y0,double Y1,std::initializer_list<int> Below)
    {
        const int Id=Panel(Part::Floor,Below);
        Mass(Id,V(X0,Y0,LowZ-FloorDeep),V(X1,Y1,LowZ),Joint);
        Joists(Id,X0,X1,Y0+40.,Y1-40.,LowZ-FloorDeep,true);
        if(!Ornate)return Id;
        const int Rows=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/78.));
        for(int J=0;J<Rows;++J)
        {
            const double Near=FMath::Lerp(Y0,Y1,double(J)/Rows)+1.5,Far=FMath::Lerp(Y0,Y1,(J+1.)/Rows)-1.5;
            for(double Edge=X0;Edge<X1-1.;)
            {
                double Next=Edge+Frost.FRandRange(70.f,128.f);
                if(X1-Next<52.)Next=X1;
                const Paint Worn=Mix(Glacier[Frost.RandHelper(4)],Rime,.45*Frost.FRand());
                Face(Id,V(Edge+1.5,Near,LowZ+.8),V(Next-1.5,Near,LowZ+.8),V(Next-1.5,Far,LowZ+.8),V(Edge+1.5,Far,LowZ+.8),V::UpVector,Worn,Worn);
                Edge=Next;
            }
        }
        return Id;
    }
    // A squared pine post with a carved capital. Each bit of Arms is a knee
    // brace towards +X, +Y, -X or -Y.
    int Post(double X,double Y,double Foot,double Head,std::initializer_list<int> Below,int Arms,double Half=13.)
    {
        const int Id=Panel(Part::Timber,Below);
        Mass(Id,V(X-Half,Y-Half,Foot),V(X+Half,Y+Half,Head),PineDark);
        if(!Ornate)return Id;
        const double Base=FMath::Max(Foot,0.),Mid=(Base+Head)*.5;
        auto Collar=[&](double Low,double High,double Reach,const Paint& Tone)
        {
            Dress(Id,Plan,V(X-Reach,Y-Reach,Low),V(X+Reach,Y+Reach,High),Tone);
        };
        Collar(Base,Base+18.,Half+5.,PineMid);
        Collar(Head-27.,Head-17.,Half+4.,Honey);
        Collar(Head-17.,Head-1.,Half+8.,PineMid);
        for(int K=0;K<4;++K)
        {
            const FBay Side(V(X,Y,0)+Compass(K*Pi*.5)*Half,K*Pi*.5);
            Lozenge(Id,Side,V(.8,0,Mid),5,24,Bronze);
            if(Arms&(1<<K))Spar(Id,Side.At(V(-3,0,Head-72.)),Side.At(V(56,0,Head-6.)),6,6,PineMid);
        }
        return Id;
    }

    // ---- Roofs ----------------------------------------------------------
    // Snow on a slope. It is thickest just behind its lower lip, which hangs in round
    // tongues, and thins towards the timbers on either side. The lip takes three rows
    // with many points. The slope above needs few, and they are sewn to the lip point
    // by point, so no crack can open between them.
    void Blanket(int Id,const FBay& F,double Long,double Wide,double Narrow,double Low,double Thick)
    {
        if(!Ornate)return;
        const int Cols=FMath::Clamp(FMath::RoundToInt32(Wide/34.),4,14);
        double Lip[15];
        for(int I=0;I<=Cols;++I)
            Lip[I]=Low+FMath::Min(46.,.16*Long)*(I%2?-.5:.5)*Frost.FRandRange(.5f,1.3f);
        if(InHall)
        {
            // Undercut the lower edge into the shingles. The drift rounds
            // over this lip and falls away into long wind-scoured channels.
            constexpr int Rows=34,Roll=6,Finest=7;
            constexpr double Drop[]={.33,.04,-.16,-.19,.02,.42,1.05};
            constexpr double Curl[]={-.1,.19,.48,.76,.99,1.16,1.22};
            const int Width=Cols*Finest;
            const double Phase=2.*Pi*Stray(F.Base,2);
            auto Channel=[&](int J,int I)
            {
                const double U=double(I)/Width,T=FMath::Max(0.,(J-double(Roll))/(Rows-Roll));
                return sin(Phase+9.*U+5.*T+sin(7.*T+3.*U))+.48*sin(2.*Phase-20.*U+11.*T);
            };
            Sheet(Kit.Art(Id),Rows,Width,F.Out(),[&](int J,int I)
            {
                const double Y=Wide*(2.*I/Width-1.),T=FMath::Max(0.,(J-double(Roll))/(Rows-Roll));
                const int N=FMath::Min(I/Finest,Cols-1);
                const double A=(double(I)/Finest-N)*.5*Pi;
                const double End=Low-9.+.78*(FMath::Lerp(Lip[N],Lip[N+1],N%2?1.-cos(A):sin(A))-Low)
                    +4.*sin(.062*Y+Phase)+2.5*sin(.106*Y-Phase);
                const double Rim=FMath::Min(1.,(Wide-FMath::Abs(Y))/28.);
                const double LipHeight=J<=Roll?Curl[J]:1.22-.35*T-.43*FMath::Pow(T,5.);
                const double Wave=Channel(J,I)*.11*(1.-T)*FMath::Min(1.,J/6.);
                const double Proud=Thick*(LipHeight+Wave)*(.11+.89*sin(Rim*Pi*.5));
                // Both pitches finish on the exact centreline, underneath
                // the ridge drift, even at the ends beside the barge boards.
                const double Ridge=FMath::Abs(F.Base.Y)/cos(RoofPitch)+Proud*tan(RoofPitch);
                const double Rise=FMath::Lerp(End+Thick*Drop[FMath::Min(J,Roll)],Ridge,T);
                return F.At(V(Proud,Y,Rise));
            },[&](int J,int I)
            {
                const double Shadow=J<5?.82-.15*J:.11-.065*Channel(J,I);
                const double Cool=.22*FMath::Max(0.,1.-FMath::Min(I,Width-I)/4.);
                return Mix(Snow,SnowBlue,FMath::Min(1.,Cool+Shadow));
            });
            return;
        }
        constexpr int Fine=3,Dense=3;
        const int Last=Cols*Fine,Rows=Long<260.?Dense+2:Dense+3;
        const double Swing=2.*Pi*Stray(F.Base,2);
        auto Spot=[&](int J,int I)
        {
            constexpr double Drop[]={.24,-.04,.9},Curl[]={.04,.62,1.16};
            constexpr double Up[2][3]={{.44,1.,1.},{.3,.64,1.}},Body[2][3]={{1.08,.85,.85},{1.14,1.,.85}};
            const int Off=FMath::Min(I,Last-I),Deep=Rows-Dense-2;
            double Rise,Full;
            if(J<Dense)
            {
                // From a hollow down to a tongue and up again. The tongue is round and
                // the hollow pinched.
                const int N=FMath::Min(I/Fine,Cols-1);
                const double U=.5*Pi*(double(I)/Fine-N);
                Rise=FMath::Lerp(Lip[N],Lip[N+1],N%2?1.-cos(U):sin(U))+Drop[J]*Thick;
                Full=Curl[J];
            }
            else
            {
                // The wind has left long, soft swells on the open slope.
                Rise=FMath::Lerp(Low,Long,Up[Deep][J-Dense]);
                Full=Body[Deep][J-Dense]+(J+1<Rows?.15*sin(.2*I+2.4*J+Swing):0.);
            }
            // Only the edge that is tucked in goes below the faces of the shingles.
            const double Rim=Off>2?1.:Off==2?.94:Off==1?.72:.12,Proud=(Full*Thick+(J?2.4:0.))*Rim;
            return F.At(V(Proud,(2.*I/Last-1.)*FMath::Lerp(Wide,Narrow,Rise/Long),Rise));
        };
        auto Facing=[&](int J,int I)
        {
            V Climb=V::ZeroVector,Along=V::ZeroVector;
            for(int S:{-1,0})
            {
                if(J+S>=0 && J+S+1<Rows)Climb+=(Spot(J+S+1,I)-Spot(J+S,I)).GetSafeNormal();
                if(I+S>=0 && I+S<Last)Along+=(Spot(J,I+S+1)-Spot(J,I+S)).GetSafeNormal();
            }
            return Kit.Turn().RotateVector((Along^Climb).GetSafeNormal());
        };
        // The few columns that go on up the slope are all columns of the lip as well.
        TArray<int,TInlineAllocator<12>> Keys={0,1};
        for(int I=6;I<Last-2;I+=6)Keys.Add(I);
        Keys.Add(Last-1);
        Keys.Add(Last);
        auto& Mesh=Kit.Art(Id);
        const int Many=Last+1,Few=Keys.Num(),Upper=Mesh.P.Num()+Dense*Many,Seam=Upper-Many;
        constexpr double Blue[]={1.,.35,0.};
        for(int J=0;J<Dense;++J)for(int I=0;I<Many;++I)
        {
            const int D=Mesh.P.Num();
            Mesh.Vertex(Kit.At(Spot(J,I)),Facing(J,I),Mix(Snow,SnowBlue,Blue[J]));
            if(!J || !I)continue;
            Mesh.Tri(D-Many-1,D,D-Many);
            Mesh.Tri(D-Many-1,D-1,D);
        }
        for(int J=Dense;J<Rows;++J)for(int N=0;N<Few;++N)
        {
            const int D=Mesh.P.Num();
            Mesh.Vertex(Kit.At(Spot(J,Keys[N])),Facing(J,Keys[N]),Mix(Snow,SnowBlue,.2*Stray(F.Base,Keys[N]+40*J)));
            if(J==Dense || !N)continue;
            Mesh.Tri(D-Few-1,D,D-Few);
            Mesh.Tri(D-Few-1,D-1,D);
        }
        // Each stretch of the lip goes to the nearer end of the longer stretch above it.
        for(int N=1;N<Few;++N)
        {
            const int A=Keys[N-1],B=Keys[N],Mid=(A+B)/2;
            for(int I=A;I<B;++I)Mesh.Tri(Seam+I,Upper+(I<Mid?N-1:N),Seam+I+1);
            Mesh.Tri(Seam+Mid,Upper+N-1,Upper+N);
        }
    }
    // One pitch of a snowed-up roof in its slope frame. It runs Long up the
    // slope and narrows from Wide to Narrow, both half widths. Shingles show
    // over the Bare share at the foot, below the lip of the snow.
    void Roofing(int Id,const FBay& F,double Long,double Wide,double Narrow,double Deep,double Bare,double Thick)
    {
        if(!Ornate)return;
        constexpr double Lap=46.;
        auto Reach=[&](double Up){return FMath::Lerp(Wide,Narrow,Up/Long);};
        auto Spot=[&](double Proud,double Side,double Up){return F.At(V(Proud,Side*Reach(Up),Up));};
        const V Sky=F.Out(),Uphill=F.Turn.GetAxisZ(),Beside=F.Turn.GetAxisY();
        Face(Id,Spot(0,-1,0),Spot(0,1,0),Spot(0,1,Long),Spot(0,-1,Long),Sky,Shingle[0],Shingle[2]);
        Face(Id,Spot(-Deep,-1,0),Spot(-Deep,1,0),Spot(-Deep,1,Long),Spot(-Deep,-1,Long),-Sky,PineLight,PineDark);
        Face(Id,Spot(-Deep,-1,0),Spot(-Deep,1,0),Spot(0,1,0),Spot(0,-1,0),-Uphill,PineDark,PineMid);
        for(double S:{-1.,1.})
            Face(Id,Spot(-Deep,S,0),Spot(0,S,0),Spot(0,S,Long),Spot(-Deep,S,Long),Beside*S,PineMid,PineMid);
        const int Rows=FMath::Max(1,FMath::CeilToInt32(Bare*Long/Lap));
        for(int J=0;J<Rows;++J)
        {
            const double Half=Reach((J+.5)*Lap)-1.;
            const int Count=FMath::Max(2,FMath::RoundToInt32(Half/25.));
            const double Step=2.*Half/Count;
            for(int K=0;K<Count;++K)
            {
                const double Y=K*Step-Half;
                Pillow(Id,F,1.,Y+.8,Y+Step-.8,J*Lap-Frost.FRandRange(0.f,7.f),(J+1)*Lap+4.,4.2,3.6,Shingle[Frost.RandHelper(3)]);
            }
        }
        Blanket(Id,F,Long,Wide,Narrow,Bare*Long,Thick);
    }
    // The gutter board of a roof, with its icicles.
    void Eave(int Id,const FBay& F,double Half,double Deep,double Longest)
    {
        if(!Ornate)return;
        Dress(Id,F,V(-Deep-3.,-Half,-7),V(8,Half,3),PineMid);
        Icicles(Id,F.At(V(-Deep,-Half+12.,-6)),F.At(V(-Deep,Half-12.,-6)),FMath::RoundToInt32(Half/19.),Longest);
    }
    // A squared roll up one side of a roof.
    void Hip(int Id,const FBay& F,double Long,double Wide,double Narrow,double Side,double Gauge)
    {
        Spar(Id,F.At(V(5,Side*Wide,-8)),F.At(V(5,Side*Narrow,Long)),Gauge,Gauge,PineMid,F.Out());
    }

    // ---- Flights --------------------------------------------------------
    // A broad stair up one storey. Its first four metres are closed below, so
    // it is cover from the side, and people walk under its head. Plus and Minus
    // put a solid board on the +Y and -Y edges, which guards the climb.
    int Flight(V Foot,double Angle,double Width,bool Stone,bool Plus,bool Minus,bool Filled,std::initializer_list<int> Below={})
    {
        const int Id=Kit.Stairs(Foot,Angle,FlightRun,LowZ,Width,Stone?Quoin:PineLight,Stone?Joint:PineDark);
        for(int Support:Below)Kit.RestOn(Id,Support);
        const double Climb=atan2(LowZ,FlightRun),Long=FMath::Sqrt(FlightRun*FlightRun+LowZ*LowZ),Near=Width*.5,Tight=Near-7.;
        // On an upper floor nothing may reach down through the slab, so the
        // sloping block starts further along.
        const bool Raised=Foot.Z>1.;
        const double Root=Raised?0.:-24.,Heel=Raised?128.:0.,Last=Filled?FlightRun:400.;
        const Paint& Core=Stone?Joint:PineDark;
        const FBay Level(Foot,Angle),F(Foot,FQuat(V::UpVector,Angle)*FQuat(V::RightVector,-Climb));
        if(Filled)Mass(Id,F,V(0,-Tight,-270),V(Long,Tight,-17),Core);
        else
        {
            Mass(Id,F,V(Heel,-Tight,-104),V(407,Tight,-17),Core);
            Mass(Id,Level,V(205,-Tight,Root),V(Last,Tight,106),Core);
            const FBay End(Level.At(V(Last,0,0)),Angle);
            Dress(Id,End,V(-8,-Tight,0),V(0,Tight,228),Core);
            Clad(Id,End,-Tight,Tight,0.,226.,FGap{Tight,Tight,0.,0.},Stone?ESkin::Stone:ESkin::Pine);
        }
        for(double S:{-1.,1.})
        {
            // The side of the stair in courses or boards, cut to the climb.
            const FBay Flat(Level.At(V(0,S*Tight,0)),Angle+S*Pi*.5);
            Shard(Id,Flat.At(V(.4,-S*36.,0)),Flat.At(V(.4,-S*Last,0)),Flat.At(V(.4,-S*Last,Last*LowZ/FlightRun-22.)),Flat.Out(),Core);
            for(int J=0;Ornate && J<(Filled?7:5);++J)
            {
                const double Low=J*48.,High=Low+48.,Start=(High+22.)*FlightRun/LowZ;
                if(Last-Start<20.)break;
                // The wall runs along the climb on one side and against it on the other.
                const double A=S>0.?-Last:Start,B=S>0.?-Start:Last;
                if(Stone)Courses(Id,Flat,A,B,Low,High);
                else Planks(Id,Flat,A,B,Low,High,PineDark,PineMid,58.);
            }
            if(S>0.?!Plus:!Minus)continue;
            const double A=S*Near,B=S*(Near+10.),Mid=(A+B)*.5;
            Mass(Id,F,V(0,A,-14),V(Long,B,80),PineMid);
            if(!Ornate)continue;
            // The newel stands within the reach of the sloping board.
            Dress(Id,Level,V(-36,Mid-S*10.,Root),V(-14,Mid+S*10.,106),PineDark);
            Dress(Id,F,V(-2,A-S*3.,78),V(Long,B+S*3.,88),PineDark);
            Drift(Id,F.At(V(26,Mid,88)),F.At(V(Long-10.,Mid,88)),10,11);
            Spun(Id,Level.At(V(-25,Mid,106)),V::UpVector,10,{{0.,7.5,Bronze},{3.,7.,Bronze},{5.,5.8,Bronze},{9.,11.4,Bronze},{14.,13.,Bronze},{21.,9.6,Bronze},{27.,0.,Bronze}});
            Dress(Id,Level,V(-39,Mid-S*13.,98),V(-11,Mid+S*13.,107),Honey);
            for(double Side:{-1.,1.})
            {
                const FBay Skin(F.At(V(0,Side>0.?FMath::Max(A,B):FMath::Min(A,B),0)),F.Turn*FQuat(V::UpVector,Side*Pi*.5));
                for(int K=0;K<6;++K)
                {
                    // One slanted brace a bay, and a stud on every other post.
                    const double Low=K*Long/6.+4.,High=(K+1)*Long/6.-4.;
                    Spar(Id,Skin.At(V(1.2,-Side*Low,8)),Skin.At(V(1.2,-Side*High,72)),4.6,1.6,Honey,Skin.Out());
                    if(K%2)Lozenge(Id,Skin,V(3.4,-Side*(Low+High)*.5,40),9,9,Bronze);
                }
            }
        }
        return Id;
    }

    // ---- Gate towers ----------------------------------------------------
    int GateWall[2][6]={},GateFloor[2][2]={},WinchWall[2][6]={},Lookout[2][2]={};

    // One storey in six pieces. 0 faces the road, 1 the open flank, 2 and 3
    // stand beside the street door, 4 and 5 beside the door into the wing.
    void TowerStorey(int K,bool Upper)
    {
        const double S=Way(K),Base=Upper?LowZ:0.,Foot=Upper?LowZ:-40.,Top=Base+LowZ-FloorDeep,Head=Base+250.;
        const FBay East(V(1810,S*830.,0),0.),Flank(V(1460,S*1180.,0),S*Pi*.5);
        const FBay Street(V(1460,S*480.,0),-S*Pi*.5),West(V(1110,S*830.,0),Pi);
        auto& Piece=Upper?WinchWall[K]:GateWall[K];
        auto Build=[&](int J,const FBay& F,double A,double B,FGap G=FGap{})
        {
            const int Id=Piece[J]=Wall(Part::Masonry,F,A,B,Foot,Top,40.,ESkin::Stone,ESkin::Room,G);
            if(!Upper)return;
            Kit.RestOn(Id,GateWall[K][J]);
            if(J!=0 && J!=3)Kit.RestOn(Id,GateFloor[K][0]);
            if(J==0 || J==1 || J==3)Kit.RestOn(Id,GateFloor[K][1]);
        };
        const double Sill=Base+100.,Arch=Upper?Base+240.:Sill;
        Build(0,East,S*480.,S*1180.,FGap{S*760.,S*900.,Sill,Arch});
        Build(1,Flank,1150.,1770.,FGap{1390.,1530.,Sill,Arch});
        Build(2,Street,1150.,1360.);
        Build(3,Street,1360.,1770.,FGap{1360.,1560.,Foot,Head});
        Build(4,West,S*480.,S*1000.,FGap{S*800.,S*1000.,Foot,Head});
        Build(5,West,S*1000.,S*1180.);
        if(!Ornate)return;
        // The walls to the road and to the court run through to every corner.
        Coigns(Piece[0],V(1810,S*480.,0),East.Out(),Street.Out(),Base,Top);
        Coigns(Piece[0],V(1810,S*1180.,0),East.Out(),Flank.Out(),Base,Top);
        Coigns(Piece[4],V(1110,S*480.,0),West.Out(),Street.Out(),Base,Top);
        Coigns(Piece[5],V(1110,S*1180.,0),West.Out(),Flank.Out(),Base,Top);
        Doorcase(Piece[3],Street,0.,100.,Base,Head,40.,true);
        Doorcase(Piece[4],West,-S*70.,100.,Base,Head,40.);
        for(double T:{-1.,1.})
        {
            Sconce(Piece[T*S>0.?3:2],Street,T*152.,Base+216.,11.);
            Sconce(Piece[T*S>0.?4:5],West,-S*70.+T*152.,Base+216.,11.);
        }
        if(Upper)
        {
            Casement(Piece[0],East,S*760.,S*900.,Sill,Arch,40.);
            Casement(Piece[1],Flank,1390.,1530.,Sill,Arch,40.);
            Corbels(Piece[0],East,S*490.,S*1170.,Top,44.,5);
            Corbels(Piece[1],Flank,1120.,1800.,Top,44.,5);
            Corbels(Piece[3],Street,1590.,1800.,Top,44.,2);
            Corbels(Piece[4],West,S*490.,S*790.,Top,44.,2);
            Corbels(Piece[5],West,S*1010.,S*1170.,Top,44.,1);
            for(double T:{-1.,1.})
            {
                Banner(Piece[0],East,T*210.,Base+296.,36.,228.,T>0.?Crimson:Cobalt,Gold);
                Banner(Piece[1],Flank,T*200.,Base+296.,34.,210.,T>0.?Cobalt:Crimson,Gold);
            }
            return;
        }
        Plinth(Piece[0],East,S*480.,S*1180.);
        Plinth(Piece[1],Flank,1110.,1810.);
        // The street and the corner of the court are swept clear. Each footing ends with its
        // own wall, and the stone round a corner goes with the wall that makes it.
        Footings(Piece[2],Street,1150.,1342.);
        Footings(Piece[3],Street,1578.,1770.);
        Footings(Piece[4],West,S*554.,S*700.);
        Footstone(Piece[0],V(1810,S*480.,0),East.Out(),Street.Out());
        Footstone(Piece[0],V(1810,S*1180.,0),East.Out(),Flank.Out());
        Footstone(Piece[4],V(1110,S*480.,0),West.Out(),Street.Out());
        for(double T:{-1.,1.})
        {
            Window(Piece[0],East,T*150.,150.,40.,92.,true);
            Window(Piece[0],East.Behind(40.),T*150.,150.,40.,92.,false);
        }
        Window(Piece[1],Flank,0.,150.,44.,92.,true);
        Window(Piece[1],Flank.Behind(40.),0.,150.,44.,92.,false);
        // The house sign between the two road windows, a star in a ring of two horns. Leather
        // and bronze bind their roots, and snow lies in the crook on either side.
        const V Sign=East.At(V(4,0,232));
        auto Horn=[&](double T,double U)
        {
            const double A=Pi*(.5+1.02*U);
            return Sign+V(4.+6.*U,T*58.*cos(A-Pi),-58.*sin(A)*(1.+.2*U)+14.);
        };
        for(double T:{-1.,1.})
        {
            auto Arc=[&](double U){return Horn(T,U);};
            Tusk(Piece[0],9.,1.6,17,8,Arc);
            Mantle(Piece[0],.05,.23,9.,1.6,5.,Arc,T>0.?11:17);
        }
        Spun(Piece[0],Horn(1.,0.),V::RightVector,10,{{-8.,8.,Bronze},{-7.2,10.8,Bronze},{-5.2,11.2,Bronze},{-4.2,10.4,Bronze},{-4.2,10.4,Leather},
            {4.2,10.4,Leather},{4.2,10.4,Bronze},{5.2,11.2,Bronze},{7.2,10.8,Bronze},{8.,8.,Bronze}});
        // Melt water has run round to the lowest part of the ring and frozen there. Each of
        // these is a side, a place on that horn and a length, and the towers mirror them.
        for(const V& Drip:{V(1,.14,19),V(-1,.1,13),V(1,.23,10)})
        {
            const V Root=Horn(S*Drip.X,Drip.Y)-Lift(FMath::Lerp(9.,1.6,Drip.Y)-2.);
            Icicle(Piece[0],Root,Drip.Z*(.8+.5*Stray(Root,3)));
        }
        Flake(Piece[0],Sign+V(1.5,0,8),V::ForwardVector,36.,6.,Mix(Ice,Snow,.4),Ice);
    }
    // Each floor is two slabs, so one breach never drops the whole room.
    void TowerFloor(int K,bool Upper)
    {
        const double S=Way(K),Top=Upper?HighZ:LowZ;
        const double Back=Upper?1060.:1110.,Front=Upper?1860.:1810.,In=Upper?430.:480.,Out=Upper?1230.:1180.;
        const int* Under=Upper?WinchWall[K]:GateWall[K];
        for(int J=0;J<2;++J)
        {
            const double X0=J?1460.:Back,X1=J?Front:1460.;
            const int Id=Deck(X0,X1,S*In,S*Out,Top,false);
            (Upper?Lookout:GateFloor)[K][J]=Id;
            for(int N=0;N<6;++N)if(N==1 || (N==0 || N==3)==(J==1))Kit.RestOn(Id,Under[N]);
            if(!Ornate)continue;
            const V Side(0,S,0);
            if(Upper)
            {
                Fringe(Id,V(X0,S*Out,Top),V(X1,S*Out,Top),Side,44.);
                Fringe(Id,V(J?X0:1310.,S*In,Top),V(X1,S*In,Top),-Side,40.);
                if(J)Fringe(Id,V(X1,S*In,Top),V(X1,S*Out,Top),V::ForwardVector,48.);
                else Fringe(Id,V(X0,S*In,Top),V(X0,S*(K?990.:Out),Top),V::BackwardVector,40.);
                Powder(Id,V(J?1770.:1150.,S*(J?1130.:560.),Top),46.,58.,PineMid);
                Powder(Id,V(J?1660.:1330.,S*(J?520.:1150.),Top),74.,36.,PineMid);
                continue;
            }
            const FBay Flank(V(0,S*1180.,0),S*Pi*.5),Street(V(0,S*480.,0),-S*Pi*.5),Gable(V(J?1810.:1110.,0,0),J?0.:Pi);
            Band(Id,Flank,J?1460.:1100.,J?1820.:1460.,Top,true);
            Band(Id,Street,J?1594.:1100.,J?1820.:1326.,Top,true);
            Band(Id,Gable,S*470.,S*(J?1190.:698.),Top,true);
            // The stones of the band. One turns each corner where the slab reaches it from
            // both sides, and the straight runs begin where that one ends.
            const double Low=Top-30.,High=Top+7.;
            auto Run=[&](const FBay& F,double A,double B){Laid(Id,F,A,B,Low,High,10.,1.5,84.,Quoin,Glacier[2]);};
            auto Bend=[&](const FBay& F){Coign(Id,V(Gable.Base.X,F.Base.Y,0),Gable.Out(),F.Out(),60.,44.,Low,High,10.,1.5,Quoin);};
            Run(Flank,J?1460.:1110.,J?1766.:1460.);
            Run(Street,J?1594.:1154.,J?1766.:1326.);
            Run(Gable,S*540.,S*(J?1120.:698.));
            Bend(Street);
            if(J)Bend(Flank);
        }
    }
    // Waist-high sills with taller boards to stand behind. Each of the four
    // sides leaves gaps for the bridge and for the flight from the terrace.
    void Parapets(int K)
    {
        const double S=Way(K);
        const int Rear=Lookout[K][0],Fore=Lookout[K][1];
        Battlement(Panel(Part::Timber,{Fore}),FBay(V(1850,S*830.,HighZ),0.),390.,4,122.,false);
        Battlement(Panel(Part::Timber,{Rear,Fore}),FBay(V(1460,S*1220.,HighZ),S*Pi*.5),376.,4,118.,false);
        Battlement(Panel(Part::Timber,{Rear,Fore}),FBay(V(1575,S*440.,HighZ),-S*Pi*.5),263.,3,106.,false);
        if(K)Battlement(Panel(Part::Timber,{Rear}),FBay(V(1070,718,HighZ),Pi),270.,3,108.,false);
        else Battlement(Panel(Part::Timber,{Rear}),FBay(V(1070,-830,HighZ),Pi),390.,4,122.,false);
    }
    // Four posts, four skirts and a spire in three flared tiers.
    void TowerRoof(int K)
    {
        const V Crown(1460,Way(K)*830.,0);
        int Mast[4],Skirt[4];
        for(int J=0;J<4;++J)
        {
            const bool Fore=J==0 || J==3,Plus=J<2;
            Mast[J]=Post(Crown.X+(Fore?370.:-370.),Crown.Y+(Plus?370.:-370.),HighZ,1034.,{Lookout[K][Fore?1:0]},(Fore?4:1)|(Plus?8:2));
        }
        for(int J=0;J<4;++J)
        {
            const double A=J*Pi*.5;
            const FBay F=Slope(Crown+Compass(A)*440.+Lift(1000.),A),Beam(Crown+Compass(A)*370.,A);
            const int Id=Skirt[J]=Panel(Part::Roof,{Mast[(J+3)%4],Mast[J]});
            for(int N=0;N<3;++N)
            {
                const double Half=395.-90.*N;
                Bulk(Id,F,V(-24,-Half,N*140.),V(0,Half,(N+1)*140.));
            }
            Dress(Id,Beam,V(-11,-383,990),V(11,383,1026),PineDark);
            Roofing(Id,F,420.,440.,170.,24.,.34,17.);
            Eave(Id,F,440.,24.,46.);
            Hip(Id,F,420.,440.,170.,1.,10.);
            // Rafters on the warm side of the boards.
            for(double T:{-.6,-.2,.2,.6})Spar(Id,F.At(V(-29,T*430.,8)),F.At(V(-29,T*168.,416)),7,6,PineDark,F.Out());
            for(double T:{-1.,1.})Lozenge(Id,Beam,V(11.8,T*190.,1008),34,10,Honey);
        }
        const int Id=Panel(Part::Roof,{Skirt[0],Skirt[1],Skirt[2],Skirt[3]});
        Bulk(Id,Plan,Crown+V(-128,-128,1322),Crown+V(128,128,1440));
        Bulk(Id,Plan,Crown+V(-82,-82,1440),Crown+V(82,82,1580));
        Bulk(Id,Plan,Crown+V(-38,-38,1580),Crown+V(38,38,1740));
        if(!Ornate)return;
        constexpr double Foot[]={1314.,1474.,1618.},Peak[]={1504.,1646.,1802.},Broad[]={188.,124.,76.},Slim[]={92.,50.,2.};
        for(int N=0;N<3;++N)for(int J=0;J<4;++J)
        {
            const double A=J*Pi*.5,In=Broad[N]-Slim[N],Up=Peak[N]-Foot[N],Long=FMath::Sqrt(In*In+Up*Up);
            const FBay F=Slope(Crown+Compass(A)*Broad[N]+Lift(Foot[N]),A,atan2(Up,In));
            Roofing(Id,F,Long,Broad[N],Slim[N],10.,.36,11.-2.*N);
            Eave(Id,F,Broad[N],10.,24.);
            Hip(Id,F,Long,Broad[N],Slim[N],1.,6.5-N);
        }
        // A boarded ceiling, the lookout lamp and the flag of the house.
        const V Ceiling=Crown+Lift(1318.);
        Face(Id,Ceiling+V(-172,-172,0),Ceiling+V(172,-172,0),Ceiling+V(172,172,0),Ceiling+V(-172,172,0),V::DownVector,PineMid,PineLight);
        for(double T:{-86.,86.})Dress(Id,Plan,Ceiling+V(T-8.,-176,-18),Ceiling+V(T+8.,176,-1),PineDark);
        Lamp(Id,Ceiling,190.,25.);
        Spun(Id,Crown+Lift(1788.),V::UpVector,8,{{0.,6.,Bronze},{5.,4.6,Bronze},{10.,8.4,Bronze},{18.,12.4,Bronze},{26.,9.,Bronze},{32.,4.,Bronze},{92.,1.5,Bronze},{95.,0.,Bronze}});
        Streamer(Id,Crown+Lift(1866.),185.,21.,K?Crimson:Cobalt,Gold);
    }
    void Towers()
    {
        for(int K=0;K<2;++K)
        {
            TowerStorey(K,false);
            TowerFloor(K,false);
            TowerStorey(K,true);
            TowerFloor(K,true);
            Parapets(K);
            TowerRoof(K);
        }
    }
    // Two crossings over the street. Each half hangs from its own tower, so
    // either can be dropped without the other.
    void Bridges()
    {
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            // The drawbridge, let down between the winch rooms.
            const int Leaf=Deck(1330.,1590.,S*1.,S*480.,LowZ,false,{GateWall[K][2],GateWall[K][3],WinchWall[K][2],WinchWall[K][3]});
            Rail(Leaf,V(1336,S*2.,LowZ),V(1336,S*474.,LowZ));
            Rail(Leaf,V(1584,S*2.,LowZ),V(1584,S*474.,LowZ));
            for(double X:{1330.,1590.})
            {
                const V Out(X>1460.?1.:-1.,0,0);
                Fringe(Leaf,V(X,S*2.,LowZ),V(X,S*470.,LowZ),Out,30.);
                Chain(Leaf,V(X-Out.X*3.,S*476.,LowZ+282.),V(X-Out.X*3.,S*96.,LowZ+98.),19.,8);
                // It comes out of the wall through an iron eye, a little low because the
                // chain already falls as it leaves.
                Spun(Leaf,V(X-Out.X*3.,S*482.,LowZ+279.),V(0,-S,0),12,{{0.,18.,Iron},{5.,18.,Iron},{5.,18.,Iron},{8.,13.4,Iron},{17.,12.6,Iron},
                    {20.,11.2,Iron},{19.,9.6,Iron},{8.,8.4,Footing}});
                Dress(Leaf,Plan,V(X-Out.X*3.-7.,S*88.,LowZ+88.),V(X-Out.X*3.+7.,S*104.,LowZ+104.),Iron);
            }
            // Iron straps across the boards, and a lamp for the street under the middle one.
            for(double Y:{70.,240.,410.})Dress(Leaf,Plan,V(1344,S*(Y-6.),LowZ-1.),V(1576,S*(Y+6.),LowZ+1.4),Iron);
            Lamp(Leaf,V(1460,S*240.,LowZ-FloorDeep),21.,13.);
            const FBay Road(V(1595,0,0),0.);
            for(double Y:{128.,342.})Banner(Leaf,Road,S*Y,LowZ-32.,34.,92.,Y>200.?Cobalt:Crimson,Gold);

            // The high bridge between the lookouts.
            const int Span=Deck(1060.,1310.,S*1.,S*430.,HighZ,false,{Lookout[K][0],WinchWall[K][2]});
            Rail(Span,V(1066,S*2.,HighZ),V(1066,S*428.,HighZ));
            Rail(Span,V(1304,S*2.,HighZ),V(1304,S*428.,HighZ));
            for(double X:{1060.,1310.})
            {
                Fringe(Span,V(X,S*2.,HighZ),V(X,S*428.,HighZ),V(X>1200.?1.:-1.,0,0),40.);
                const double Inner=X>1200.?X-24.:X+66.;
                Spar(Span,V(Inner,S*486.,HighZ-150.),V(Inner,S*286.,HighZ-FloorDeep-4.),8,9,PineDark);
            }
            Banner(Span,FBay(V(1316,0,0),0.),S*214.,HighZ-34.,64.,196.,K?Crimson:Cobalt,Gold);
            Powder(Span,V(1250,S*130.,HighZ),40.,70.,PineMid);
        }
    }

    // ---- Wings ----------------------------------------------------------
    int CourtWall[5]={},FieldWall[5]={},CrossWall[2]={},Terrace[5]={};
    int BackWall[4]={},ArcadePost[3]={},Cabin[2]={},Gallery[5]={};

    // A timber landing over the court, at the head of a flight.
    void Perch(int K,double X0,std::initializer_list<int> Below)
    {
        const double S=Way(K),X1=X0+220.;
        const int Leg=Post(X0+18.,S*498.,-40.,LowZ-FloorDeep,{},K?3:9);
        const int Id=Deck(X0,X1,S*480.,S*700.,LowZ,true,Below);
        Kit.RestOn(Id,Leg);
        Fringe(Id,V(X0,S*480.,LowZ),V(X1,S*480.,LowZ),V(0,-S,0));
        Fringe(Id,V(X0,S*480.,LowZ),V(X0,S*698.,LowZ),V::BackwardVector);
        const int Guard=Panel(Part::Timber,{Id});
        Rail(Guard,V(X0+6.,S*492.,LowZ),V(X0+6.,S*698.,LowZ));
        Rail(Guard,V(X0,S*486.,LowZ),V(X1,S*486.,LowZ));
    }
    // A solid stone landing against an outer wall. Its -X and +Y faces show.
    // The other two meet the wall and the flight.
    int Pier(double X0,double X1,double Y0,double Y1)
    {
        const int Id=Panel(Part::Masonry);
        Mass(Id,V(X0,Y0,-40),V(X1,Y1,LowZ),Joint);
        if(!Ornate)return Id;
        const FBay West(V(X0,0,0),Pi),North(V(0,Y1,0),Pi*.5);
        Courses(Id,West,-Y1,-Y0,0.,LowZ-4.);
        Courses(Id,North,-X1,-X0,0.,LowZ-4.);
        Coigns(Id,V(X0,Y1,0),West.Out(),North.Out(),0.,LowZ-2.,false);
        Plinth(Id,West,Y0,Y1);
        Plinth(Id,North,X0,X1);
        for(int N=0;N<4;++N)
        {
            const double A=FMath::Lerp(X0,X1,N%2*.5)+1.5,B=FMath::Lerp(X0,X1,(N%2+1)*.5)-1.5;
            const double Near=FMath::Lerp(Y0,Y1,N/2*.5)+1.5,Far=FMath::Lerp(Y0,Y1,(N/2+1)*.5)-1.5;
            Face(Id,V(A,Near,LowZ+.8),V(B,Near,LowZ+.8),V(B,Far,LowZ+.8),V(A,Far,LowZ+.8),V::UpVector,Glacier[N],Glacier[N]);
        }
        return Id;
    }

    // Stone, on the +Y side of the court. A vault, a passage right through and
    // the armoury, with a flagged terrace over all three.
    void NorthWing()
    {
        constexpr double Under=LowZ-FloorDeep;
        constexpr double Cut[]={-850.,-500.,-150.,190.,650.,1110.};
        const FBay Court(V(0,700,0),-Pi*.5),Field(V(0,1400,0),Pi*.5),West(V(-850,0,0),Pi),East(V(1110,0,0),0.);
        const FBay Vault(V(-110,0,0),0.),Armoury(V(150,0,0),Pi);
        const FGap None{},Arch{-80.,120.,-40.,250.},Entry{700.,900.,-40.,250.},Inner{950.,1150.,-40.,250.};
        auto Raise=[&](const FBay& F,double A,double B,ESkin Inside,const FGap& G)
        {
            return Wall(Part::Masonry,F,A,B,-40.,Under,40.,ESkin::Stone,Inside,G);
        };
        CourtWall[0]=Raise(Court,-850.,-500.,ESkin::Stone,None);
        CourtWall[1]=Raise(Court,-500.,-150.,ESkin::Stone,None);
        CourtWall[2]=Raise(Court,-150.,190.,ESkin::Stone,Arch);
        CourtWall[3]=Raise(Court,190.,700.,ESkin::Room,None);
        CourtWall[4]=Raise(Court,700.,1110.,ESkin::Room,Entry);
        FieldWall[0]=Raise(Field,-850.,-500.,ESkin::Stone,None);
        FieldWall[1]=Raise(Field,-500.,-150.,ESkin::Stone,None);
        FieldWall[2]=Raise(Field,-150.,190.,ESkin::Stone,Arch);
        FieldWall[3]=Raise(Field,190.,650.,ESkin::Room,None);
        FieldWall[4]=Raise(Field,650.,1110.,ESkin::Room,None);
        CrossWall[0]=Raise(Vault,740.,1360.,ESkin::Stone,Inner);
        CrossWall[1]=Raise(Armoury,740.,1360.,ESkin::Room,Inner);
        const int Rear=Raise(West,1040.,1360.,ESkin::Stone,None),Fore=Raise(East,1180.,1360.,ESkin::Room,None);
        for(int J=0;J<5;++J)Terrace[J]=Flagstones(Cut[J],Cut[J+1],700.,1400.,{CourtWall[J],FieldWall[J]});
        Kit.RestOn(Terrace[0],Rear);
        Kit.RestOn(Terrace[1],CrossWall[0]);
        Kit.RestOn(Terrace[2],CrossWall[0]);
        Kit.RestOn(Terrace[2],CrossWall[1]);
        Kit.RestOn(Terrace[3],CrossWall[1]);
        Kit.RestOn(Terrace[4],Fore);

        // The parapet opens for the landing over the court, for the one on the
        // open side, and for the balcony of the hall.
        auto Guard=[&](double A,double B,bool Outer,int Count,double Broad,std::initializer_list<int> Below)
        {
            Battlement(Panel(Part::Masonry,Below),FBay(V((A+B)*.5,Outer?1386.:714.,LowZ),Outer?Pi*.5:-Pi*.5),(B-A)*.5,Count,Broad,true);
        };
        Guard(-600.,-190.,false,2,126.,{Terrace[0],Terrace[1]});
        Guard(30.,560.,false,3,112.,{Terrace[2],Terrace[3]});
        Guard(560.,1110.,false,3,116.,{Terrace[3],Terrace[4]});
        Guard(-850.,-380.,true,3,96.,{Terrace[0],Terrace[1]});
        Guard(-380.,180.,true,3,116.,{Terrace[1],Terrace[2]});
        Guard(380.,745.,true,2,110.,{Terrace[3],Terrace[4]});
        Guard(745.,1110.,true,2,110.,{Terrace[4]});
        Battlement(Panel(Part::Masonry,{Terrace[0]}),FBay(V(-836,1206,LowZ),Pi),166.,2,96.,true);
        Battlement(Panel(Part::Masonry,{Terrace[4]}),FBay(V(1096,1276,LowZ),0.),96.,1,110.,true);

        // From the court, from the open side, and on to the two high floors.
        Perch(1,-190.,{CourtWall[2],Terrace[2]});
        Flight(V(600,590,0),Pi,220.,true,true,false,false);
        const int Stand=Pier(170.,390.,1400.,1610.);
        const int Fence=Panel(Part::Timber,{Stand});
        Rail(Fence,V(176,1402,LowZ),V(176,1598,LowZ));
        Rail(Fence,V(170,1604,LowZ),V(390,1604,LowZ));
        Flight(V(960,1505,0),Pi,210.,true,false,true,true);
        Flight(V(490,1100,LowZ),0.,210.,false,true,true,false,{Terrace[3],Terrace[4],Lookout[1][0]});
        // Its outer board stands just inside the parapet and hides those stones.
        Flight(V(-30,1262,LowZ),Pi,200.,false,true,true,false,{Terrace[0],Terrace[1],Terrace[2]});
        if(!Ornate)return;

        for(int J=0;J<2;++J)
        {
            const double X=J?-325.:-725.;
            Plinth(CourtWall[J],Court,Cut[J],Cut[J+1]);
            Plinth(FieldWall[J],Field,Cut[J],Cut[J+1]);
            Window(CourtWall[J],Court,X,150.,42.,92.,true);
            Window(CourtWall[J],Court.Behind(40.),-X,150.,42.,92.,false);
            Window(FieldWall[J],Field,-X-50.,150.,42.,92.,true);
            Window(FieldWall[J],Field.Behind(40.),X+50.,150.,42.,92.,false);
        }
        Plinth(CourtWall[4],Court,918.,1108.);
        Plinth(FieldWall[4],Field,972.,1110.);
        Plinth(Rear,West,1040.,1400.);
        Plinth(Fore,East,1180.,1400.);
        Doorcase(CourtWall[2],Court,20.,100.,0.,250.,40.);
        Doorcase(FieldWall[2],Field,-20.,100.,0.,250.,40.);
        Doorcase(CourtWall[4],Court,800.,100.,0.,250.,40.);
        Doorcase(CrossWall[0],Vault,1050.,100.,0.,250.,40.);
        Doorcase(CrossWall[1],Armoury,-1050.,100.,0.,250.,40.);
        Sconce(CourtWall[2],Court,-132.,216.,11.);
        Sconce(CourtWall[3],Court,648.,216.,11.);
        Sconce(CourtWall[4],Court,952.,216.,11.);
        Sconce(FieldWall[2],Field,132.,216.,11.);
        Sconce(Stand,FBay(V(170,1505,0),Pi),0.,216.,11.);
        Window(FieldWall[4],Field,-1034.,150.,34.,92.,true);
        Window(FieldWall[4],Field.Behind(40.),1034.,150.,34.,92.,false);
        // Colours of the house on both long faces.
        for(double X:{-548.,-448.,-204.})Banner(CourtWall[X<-500.?0:1],Court,X,318.,27.,166.,X<-500.?Cobalt:Crimson,Gold);
        for(double X:{-800.,-548.,-182.})Banner(FieldWall[X<-500.?0:1],Field,-X,318.,27.,166.,X<-600.?Crimson:Cobalt,Gold);
        // Long and short stones up the two free corners.
        Coigns(FieldWall[0],V(-850,1400,0),Field.Out(),West.Out(),0.,Under);
        Coigns(FieldWall[4],V(1110,1400,0),Field.Out(),East.Out(),0.,Under);
        // A snowy band all round, left out where another floor joins on.
        constexpr double CourtFrom[]={-598.,-500.,32.,190.,650.},CourtTo[]={-500.,-192.,190.,650.,1108.};
        constexpr double FieldFrom[]={-858.,-500.,-150.,392.,650.},FieldTo[]={-500.,-150.,168.,650.,1118.};
        for(int J=0;J<5;++J)
        {
            Band(Terrace[J],Court,CourtFrom[J],CourtTo[J],LowZ);
            Band(Terrace[J],Field,FieldFrom[J],FieldTo[J],LowZ);
        }
        Band(Terrace[0],West,1044.,1408.,LowZ);
        Band(Terrace[4],East,1184.,1408.,LowZ);
        // The vault door stands folded back on its hinges, iron with a bronze wheel.
        const FBay Strong(Vault.Behind(40.).At(V(0,-1255,0)),Pi);
        Dress(CrossWall[0],Strong,V(2,-92,5),V(13,92,238),Iron);
        for(double Z:{38.,121.,204.})Dress(CrossWall[0],Strong,V(13,-92,Z-7.),V(16,92,Z+7.),Bronze);
        Spun(CrossWall[0],Strong.At(V(16,0,121)),Strong.Out(),16,{{0.,16.,Bronze},{3.,15.4,Bronze},{6.6,10.,Bronze},{8.,0.,Bronze}});
        for(int N=0;N<4;++N)
        {
            const V Spoke(0,cos(N*Pi*.25)*38.,sin(N*Pi*.25)*38.);
            Rod(CrossWall[0],Strong.At(V(21,0,121)-Spoke),Strong.At(V(21,0,121)+Spoke),2.2,Bronze,5);
        }
        Kit.Art(CrossWall[0]).Hoop(Kit.At(Strong.At(V(21,0,121))),30.,2.6,Bronze,24,5,Kit.Turn(Strong.Turn*FQuat(V::RightVector,Pi*.5)));
        Lamp(Terrace[0],V(-690,890,Under),16.,13.);
        Lamp(Terrace[1],V(-330,1050,Under),16.,13.);
        Lamp(Terrace[2],V(20,1050,Under),16.,12.);
        Lamp(Terrace[3],V(430,990,Under),16.,14.);
        Lamp(Terrace[4],V(850,1070,Under),16.,14.);
        Powder(Terrace[0],V(-745,1300,LowZ),54.,46.,Glacier[0]);
        Powder(Terrace[1],V(-330,770,LowZ),96.,30.,Glacier[1]);
        Powder(Terrace[2],V(60,1330,LowZ),88.,34.,Glacier[2]);
        Powder(Terrace[3],V(330,775,LowZ),70.,34.,Glacier[0]);
        Powder(Terrace[4],V(990,1310,LowZ),66.,44.,Glacier[1]);
        for(double X:{-470.,-20.,330.,960.})
            Powder(Terrace[X<-150.?1:X<190.?2:X<650.?3:4],V(X,1000.+.12*X,LowZ),58.,40.,Glacier[3]);
    }

    // Smoked pine, on the -Y side. An open arcade and a pay cabin below, and a
    // broad gallery above with a covered end.
    void SouthWing()
    {
        constexpr double Under=LowZ-FloorDeep;
        constexpr double From[]={-850.,-340.,280.,620.},To[]={-560.,60.,620.,1110.},Stand[]={-640.,-180.,250.};
        constexpr double Cut[]={-850.,-470.,-90.,270.,640.,1110.};
        const FBay Moor(V(0,-1250,0),-Pi*.5),Court(V(0,-700,0),Pi*.5),Door(V(620,0,0),Pi);
        for(int J=0;J<4;++J)
        {
            const int Id=BackWall[J]=Wall(Part::Timber,Moor,From[J],To[J],-40.,Under,40.,ESkin::Pine,J==3?ESkin::Room:ESkin::Pine);
            Plinth(Id,Moor,From[J],To[J]);
            // The cabin keeps the middle of its wall clear for a window.
            Framing(Id,Moor,From[J],J==3?796.:To[J],34.,Under-8.);
            if(J==3)Framing(Id,Moor,934.,To[J],34.,Under-8.);
            else Framing(Id,Moor.Behind(40.),From[J],To[J],4.,Under-18.);
        }
        for(int J=0;J<3;++J)ArcadePost[J]=Post(Stand[J],-720.,-40.,Under,{},5);
        Cabin[0]=Wall(Part::Timber,Door,-1210.,-740.,-40.,Under,30.,ESkin::Pine,ESkin::Room,FGap{-1070.,-870.,-40.,250.});
        Cabin[1]=Wall(Part::Timber,Court,620.,1110.,-40.,Under,40.,ESkin::Pine,ESkin::Room,FGap{820.,1010.,100.,230.});
        // The back wall turns in to meet the corner of the tower.
        Mass(BackWall[3],V(1092,-1210,-40),V(1110,-1180,Under),PineDark);
        Planks(BackWall[3],FBay(V(1110,0,0),0.),-1250.,-1180.,0.,Under-2.,PineDark,PineMid);
        const int Rests[5][3]={{BackWall[0],ArcadePost[0],ArcadePost[0]},{BackWall[1],ArcadePost[1],ArcadePost[1]},
            {BackWall[1],ArcadePost[2],ArcadePost[2]},{BackWall[2],Cabin[0],Cabin[0]},{BackWall[3],Cabin[0],Cabin[1]}};
        for(int J=0;J<5;++J)Gallery[J]=Deck(Cut[J],Cut[J+1],-1250.,-700.,LowZ,true,{Rests[J][0],Rests[J][1],Rests[J][2]});

        // One gap in the inner rail meets the landing. One in the outer rail
        // meets the log stack, for anyone who would rather jump.
        auto Guard=[&](double A,double B,double Y,std::initializer_list<int> Below)
        {
            const int Id=Panel(Part::Timber,Below);
            Rail(Id,V(A,Y,LowZ),V(B,Y,LowZ));
            return Id;
        };
        Guard(-600.,-40.,-706.,{Gallery[0],Gallery[1]});
        Guard(180.,640.,-706.,{Gallery[2],Gallery[3]});
        Guard(640.,1108.,-706.,{Gallery[4]});
        const int Turn=Guard(-850.,-380.,-1244.,{Gallery[0],Gallery[1]});
        Rail(Turn,V(-844,-1238,LowZ),V(-844,-1046,LowZ));
        Guard(-380.,90.,-1244.,{Gallery[1],Gallery[2]});
        Guard(90.,380.,-1244.,{Gallery[2],Gallery[3]});
        const int Corner=Guard(600.,1110.,-1244.,{Gallery[3],Gallery[4]});
        Rail(Corner,V(1104,-1238,LowZ),V(1104,-1184,LowZ));

        Perch(0,-40.,{Gallery[2]});
        // Open towards the arcade, so there is a quick way off it.
        Flight(V(750,-590,0),Pi,220.,true,false,true,false);
        Flight(V(-30,-1132,LowZ),Pi,200.,false,true,true,false,{Gallery[0],Gallery[1],Gallery[2]});
        Loggia();
        if(!Ornate)return;

        for(int J=0;J<5;++J)
        {
            Fringe(Gallery[J],V(Cut[J],-1250,LowZ),V(Cut[J+1],-1250,LowZ),V::LeftVector);
            // The inner edge is left plain where the landing and the balcony join.
            constexpr double Near[]={-598.,-470.,184.,270.,640.},Far[]={-470.,-90.,270.,640.,1106.};
            Fringe(Gallery[J],V(Near[J],-700,LowZ),V(Far[J],-700,LowZ),V::RightVector,44.);
        }
        Fringe(Gallery[2],V(-90,-700,LowZ),V(-42,-700,LowZ),V::RightVector);
        Fringe(Gallery[0],V(-850,-1246,LowZ),V(-850,-1044,LowZ),V::BackwardVector);
        Framing(Cabin[1],Court,620.,716.,4.,Under-10.);
        Framing(Cabin[0],Door,-1210.,-1088.,4.,Under-10.);
        Doorcase(Cabin[0],Door,970.,100.,0.,250.,30.);
        Casement(Cabin[1],Court,820.,1010.,100.,230.,40.);
        Window(BackWall[3],Moor,865.,150.,46.,92.,true);
        Window(BackWall[3],Moor.Behind(40.),-865.,150.,46.,92.,false);
        Sconce(Cabin[1],Court,-782.,250.,11.);
        for(double X:{-705.,-140.,700.,1030.})
            Banner(BackWall[X<-560.?0:X<60.?1:3],Moor,X,316.,30.,178.,X<0.?Cobalt:Crimson,Gold);
        // The sign of the pay cabin, three coins on a dark board.
        Dress(Cabin[1],Court,V(4,-1000,262),V(13,-830,312),PineDark);
        for(double Y:{-958.,-915.,-872.})Spun(Cabin[1],Court.At(V(12,Y,287)),Court.Out(),20,{{0.,17.,Gold},{5.,17.,Gold},{5.,17.,Gold},{5.,0.,Gold}});
        Lamp(Gallery[0],V(-660,-900,Under),16.,12.);
        Lamp(Gallery[1],V(-280,-985,Under),16.,13.);
        Lamp(Gallery[3],V(450,-985,Under),16.,13.);
        Lamp(Gallery[4],V(880,-1000,Under),16.,14.);
        Powder(Gallery[0],V(-745,-790,LowZ),62.,40.,PineMid);
        Powder(Gallery[2],V(110,-1150,LowZ),44.,60.,PineMid);
        Powder(Gallery[4],V(985,-1150,LowZ),70.,52.,PineMid);
    }
    // A steep snow roof over the sunny end of the gallery, open on all sides.
    void Loggia()
    {
        constexpr double Middle=520.,Half=340.,Ridge=-975.,Out=315.,Low=610.,Long=490.;
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const int Rear=Post(230.,Ridge+S*253.,LowZ,640.,{Gallery[2]},5),Fore=Post(810.,Ridge+S*253.,LowZ,640.,{Gallery[4]},5);
            const FBay F=Slope(V(Middle,Ridge+S*Out,Low),S*Pi*.5);
            const int Id=Panel(Part::Roof,{Rear,Fore});
            Bulk(Id,F,V(-18,-Half,0),V(0,Half,Long));
            Roofing(Id,F,Long,Half,Half,18.,.28,18.);
            Eave(Id,F,Half,18.,52.);
            for(double T:{-1.,1.})Hip(Id,F,Long,Half,Half,T,9.);
            Dress(Id,Plan,V(Middle-Half+20.,Ridge+S*243.,622),V(Middle+Half-20.,Ridge+S*263.,652),PineDark);
            for(double X:{230.,520.,810.})
            {
                Spar(Id,V(X,Ridge+S*272.,621),V(X,Ridge+S*6.,938),7,7,PineDark);
                if(!K)
                {
                    // Tie beam, king post and a hanging lamp in the middle.
                    Dress(Id,Plan,V(X-7.,Ridge-256.,630),V(X+7.,Ridge+256.,648),PineMid);
                    Dress(Id,Plan,V(X-7.,Ridge-7.,648),V(X+7.,Ridge+7.,950),PineMid);
                }
            }
            if(K)continue;
            Drift(Id,V(Middle-Half,Ridge,986),V(Middle+Half,Ridge,986),26,24);
            Lamp(Id,V(Middle,Ridge,630),10.,13.);
            // Horns cross over both gables.
            for(double X:{Middle-Half-6.,Middle+Half+6.})for(double T:{-1.,1.})
                Tusk(Id,6.4,1.2,8,6,[&](double U)
                {
                    return Bezier(V(X+T*2.,Ridge-T*34.,940),V(X+T*2.,Ridge+T*6.,984),V(X+T*2.,Ridge+T*44.,1000),V(X+T*2.,Ridge+T*46.,1056),U);
                });
        }
    }

    // ---- Counting hall --------------------------------------------------
    // Where the long walls, their floors and the aisle roofs are cut.
    static constexpr double HallCut[]={-1950.,-1580.,-1215.,-850.};
    int HallFront[2][2]={},HallSide[2][3]={},HallRear[4]={},Pillar[2][2]={},Loft[2][3]={},RearLoft[2]={};
    int HighFront[2][2]={},HighSide[2][3]={},HighRear[4]={},Leads[2][3]={},Clerestory[2][3]={},NaveRoof[2][3]={};
    int Lintel=0,Rose=0,Truss[2]={},Shoulder[2]={},RearGable[2]={},Porch[3]={},Brow[4]={};

    // A boarded wall with one lit window between its braces.
    void Lit(int Id,const FBay& F,double A,double B,double Low,double High,double Sill,double Half,double Tall)
    {
        if(!Ornate)return;
        double Mid=(A+B)*.5,Same=Mid;
        Framing(Id,F,FMath::Min(A,B),Mid-Half-26.,Low,High);
        Framing(Id,F,Mid+Half+26.,FMath::Max(A,B),Low,High);
        Locate(F,Mid,Same);
        Window(Id,F,Mid,Sill,Half,Tall,true);
        Window(Id,F.Behind(40.),-Mid,Sill,Half,Tall,false);
    }
    // The high window shows the star of the house. The low one, just above
    // the door, bears the balance of the guild. Both are seen from the galleries.
    void Roundel(int Id,const FBay& F,double Height,bool Great)
    {
        const V Center=F.At(V(0,0,Height)),Out=F.Out(),Across=F.Turn.GetAxisY(),Up=V::UpVector;
        const double R=Great?170.:94.;
        auto Ray=[&](double A){return Across*sin(A)+Up*cos(A);};
        auto Point=[&](double A,double D,double Proud){return Center+Ray(A)*D+Out*Proud;};
        const Paint Shade(0x704049,.39f,.48f),Light=Mix(Bronze,Gold,.65);
        const Paint Deep(0x263c79,.18f,.06f,.26f),Sea(0x368fc2,.19f,.1f,.54f),Blue(0x3ad3ec,.16f,.1f,.66f);

        // A stepped rim grips the muntins. The six lancets run from a bright
        // heart through clear blue into an indigo border under the gold leaf.
        Spun(Id,Center,Out,Great?96:72,{{-.5,R+16.,Iron},{6.,R+16.,Shade},{10.,R+14.,Bronze},{11.,R+12.,Light},
            {9.,R+10.,Bronze},{8.,R+9.,Shade},{9.,R+5.,Iron},{12.,R+4.,Bronze},{12.8,R+2.,Light},{11.,R,Bronze},{1.,R-1.,Shade}});
        constexpr int Steps=72;
        for(int K=0;K<Steps;++K)
        {
            auto Pane=[&](int N,int J)
            {
                const double A=N*2.*Pi/Steps,U=FMath::Square(sin(A*3.));
                const double Reach[]={0.,.24,.42+.36*U,.94,1.02};
                const Paint Tint[]={Amber,Mix(Sea,Blue,U),Mix(Deep,Ice,U*.72),Mix(Deep,Sea,.18+.15*U),Deep};
                return FCorner{Point(A,R*Reach[J],6.),Tint[J]};
            };
            Glaze(Id,Out,{Pane(K,0),Pane(K,1),Pane(K+1,1)});
            for(int J=1;J<4;++J)Glaze(Id,Out,{Pane(K,J),Pane(K,J+1),Pane(K+1,J+1),Pane(K+1,J)});
        }
        for(int N=0;N<12;++N)
        {
            const double A=N*Pi/6.;
            const V Seat=Point(A,R+7.,7.);
            Spun(Id,Seat,Out,12,{{0.,5.8,Shade},{4.,5.6,Bronze},{6.,4.4,Light},{7.,2.6,Amber},{7.4,0.,Gold}});
        }
        if(!Great)
        {
            // The two chains make an open triangle over each scale. The bowls
            // are hollow above a burnished keel.
            auto At=[&](double Y,double Z,double D=10.){return Center+Across*Y+Up*Z+Out*D;};
            Spun(Id,At(0,-68.),Up,16,{{0.,0.,Shade},{1.,16.,Bronze},{5.,16.,Light},{8.,10.,Bronze},
                {12.,6.,Copper},{21.,3.,Light},{82.,4.,Bronze},{104.,3.,Light},{120.,0.,Gold}});
            for(double S:{-1.,1.})
            {
                const V End=At(S*53.,28.);
                const FKnot Beam[]={{At(0,20.),5.},{At(S*18.,27.),3.8},{At(S*40.,26.),3.2},{End,3.},{At(S*60.,34.),0.}};
                Tube(Id,Beam,10,[&](int,const V& D){return Mix(Bronze,Light,.5+.5*D.Z);});
                for(double T:{-1.,1.})Rod(Id,End,At(S*53.+T*22.,-20.),1.35,Light,8);
                Sheet(Kit.Art(Id),6,16,Out,[&](int J,int I)
                {
                    const double T=(I-8.)/8.,U=J/6.,Depth=(1.-T*T)*sin(U*Pi*.78);
                    return At(S*53.+23.*T,-19.-U*(2.+14.*(1.-T*T)),5.+11.*Depth);
                },[&](int J,int){return J<2?Light:Mix(Bronze,Shade,J/7.);});
                Rod(Id,At(S*53.-23.,-19.,6.5),At(S*53.+23.,-19.,6.5),2.8,Bronze,10);
            }
            Spun(Id,At(0,22.,11.),Out,16,{{0.,10.,Shade},{4.,9.,Light},{6.,7.,Bronze},{9.,5.,Amber},{10.,0.,Flame}});
            return;
        }

        // A bevel on each side of the crystal catches the light independently.
        // Its darker backing runs right down into the blue glass.
        const Paint White=Mix(Ice,Snow,.72),Pale=Mix(Ice,Blue,.22);
        auto Blade=[&](V Foot,V Tip,double Broad,double Narrow,double Peak)
        {
            const V Side=((Tip-Foot)^Out).GetSafeNormal();
            for(double S:{-1.,1.})
            {
                const V A=Foot+Side*(Broad*S),B=Tip+Side*(Narrow*S);
                const V C=Foot+Side*(.82*Broad*S)+Out*3.8,D=Tip+Side*(.82*Narrow*S)+Out*3.8;
                Face(Id,A,B,D,C,Out+Side*S,Sea,Pale);
                Face(Id,C,D,Tip+Out*Peak,Foot+Out*Peak,Out,S>0.?White:Pale,S>0.?Bone:White);
            }
            const V Left=Tip-Side*(.82*Narrow)+Out*3.8,Right=Tip+Side*(.82*Narrow)+Out*3.8;
            Face(Id,Tip-Side*Narrow,Tip+Side*Narrow,Right,Left,Tip-Foot,Sea,Pale);
            Shard(Id,Left,Right,Tip+Out*Peak,Tip-Foot,Pale);
        };
        for(int K=0;K<6;++K)
        {
            const double A=K*Pi/3.;
            const V D=Ray(A);
            Blade(Point(A,18.,5.4),Point(A,171.,5.4),14.5,4.,13.);
            for(double S:{-1.,1.})for(int J=0;J<2;++J)
            {
                const V Heel=Point(A,J?117.:72.,5.55);
                Blade(Heel,Heel+Ray(A+S*1.08)*(J?42.:58.),J?6.:8.,1.4,J?7.5:10.);
            }
            // Amber darts in the spaces between the arms.
            const V A0=Point(A+Pi/6.,52.,5.8),A1=Point(A+Pi/6.,150.,5.8),Mid=Point(A+Pi/6.,106.,14.);
            const V L=Point(A+.37,104.,5.8),H=Point(A+Pi/3.-.37,104.,5.8);
            Shard(Id,L,A0,Mid,Out,Bronze);
            Shard(Id,A0,H,Mid,Out,Ember);
            Shard(Id,L,A1,Mid,Out,Amber);
            Shard(Id,A1,H,Mid,Out,Gold);
            Spun(Id,Center+D*166.+Out*8.,Out,16,{{0.,10.,Shade},{6.,9.,Bronze},{9.,6.,Light},{11.,0.,Ice}});
        }
        Spun(Id,Center,Out,48,{{4.,35.,Iron},{15.,36.,Shade},{20.,34.,Bronze},{22.,31.,Light},{20.,28.,Bronze},
            {18.,26.,Shade},{21.,24.,Bronze},{23.,22.,Light},{23.,22.,Ember},{29.,17.,Amber,12},{33.,8.,Flame},{34.,0.,Limewash}});
    }
    // Amber panes in dark leading, lit on both faces.
    void Panes(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,int Across,int Up)
    {
        if(!Ornate)return;
        const FBay Inside=F.Behind(16.);
        for(int J=0;J<Up;++J)for(int I=0;I<Across;++I)
        {
            const double A=FMath::Lerp(Y0,Y1,double(I)/Across),B=FMath::Lerp(Y0,Y1,(I+1.)/Across);
            const double Low=FMath::Lerp(Z0,Z1,double(J)/Up),High=FMath::Lerp(Z0,Z1,(J+1.)/Up);
            const Paint Warm=Mix(Amber,Ember,.7*Frost.FRand()),Pale=Mix(Amber,Limewash,.35*Frost.FRand());
            // Small corner lights cut from the same pane. Cool edges gather
            // against the outside jambs and leave the middle full of lamplight.
            const double Y=(A+B)*.5,Z=(Low+High)*.5;
            const Paint Border=Mix(Ember,Cobalt,I==0 || I==Across-1?.75:.28);
            for(const FBay* Skin:{&F,&Inside})
            {
                auto At=[&](double Along,double Rise){return Skin->At(V(0,Skin==&F?Along:-Along,Rise));};
                const V L=At(A,Z),U=At(Y,High),H=At(B,Z),D=At(Y,Low);
                const V Out=Skin->Out();
                Glaze(Id,Out,{{D,Warm},{H,Amber},{U,Pale},{L,Amber}});
                for(double S:{-1.,1.})
                {
                    const V Edge=S<0.?L:H;
                    Glaze(Id,Out,{{D,Border},{At(S<0.?A:B,Low),Border},{Edge,Warm}});
                    Glaze(Id,Out,{{U,Pale},{At(S<0.?A:B,High),Border},{Edge,Border}});
                    for(V Tip:{U,D})Spar(Id,Tip,Edge,.95,.85,Iron,Out);
                }
            }
        }
        for(int I=0;I<=Across;++I)
        {
            const double Y=FMath::Lerp(Y0,Y1,double(I)/Across);
            Dress(Id,F,V(-20,Y-3.,Z0),V(4,Y+3.,Z1),PineDark);
        }
        for(int J=0;J<=Up;++J)
        {
            const double Z=FMath::Lerp(Z0,Z1,double(J)/Up);
            Dress(Id,F,V(-19,Y0,Z-3.),V(3,Y1,Z+3.),PineDark);
        }
        if(Id==Rose)
        {
            Roundel(Id,F,(Z0+Z1)*.5,false);
            Roundel(Id,Inside,(Z0+Z1)*.5,false);
        }
    }
    // A wax candle, softened at the rim, and its flame. One on a table is rounder than those
    // on a wheel under the roof.
    void Candle(int Id,V Foot,double Tall,double R,int Sides=6)
    {
        Spun(Id,Foot,V::UpVector,Sides,{{0.,R,Bone},{.86*Tall,.92*R,Bone},{Tall,.6*R,Bone},{Tall-1.,0.,Honey}});
        Spun(Id,Foot+Lift(Tall),V::UpVector,Sides>6?7:5,{{0.,.24*R,Ember},{.9*R,.78*R,Flame},{1.8*R,.5*R,Flame},{3.2*R,0.,Flame}});
    }
    // A hammered socket, hot pool of wax and a flame that bends with the draft.
    void Taper(int Id,V Base)
    {
        const V Up=V::UpVector,Lean=Compass(6.*Stray(Base,4));
        Spun(Id,Base,Up,16,{{-.6,0.,Iron},{-.3,6.,Iron},{.8,8.,Copper},{2.,8.,Bronze},{3.4,6.6,Copper},
            {5.4,10.6,Bronze},{6.7,11.,Gold},{6.8,9.6,Bronze},{5.,6.,Copper},{4.7,0.,Iron}});
        const Paint Wax=Mix(Bone,Amber,.22);
        Spun(Id,Base,Up,14,{{4.,5.,Honey},{8.,4.9,Wax},{19.,4.7,Bone},{21.6,4.4,Bone},
            {22.,3.7,Linen},{20.8,3.1,Wax},{20.,0.,Amber}});
        for(double S:{-1.,1.})
        {
            const V Edge=Base+Lean*(4.35*S);
            const FKnot Drop[]={{Edge+Lift(21.),.42},{Edge+Lift(19.),1.15},
                {Edge+Lift(15.+S*2.),.88},{Edge+Lift(14.+S*2.),0.}};
            Tube(Id,Drop,6,[&](int,const V&){return Wax;});
        }
        const FKnot Light[]={{Base+Lift(19.8),.8},{Base+Lift(22.),2.1},{Base+Lift(25.),3.65},
            {Base+Lift(28.),3.3},{Base+Lift(31.)+Lean,1.8},{Base+Lift(35.)+Lean*1.5,.82},{Base+Lift(38.)+Lean*3.,0.}};
        Tube(Id,Light,10,[](int J,const V&){return J<2?Ember:J==6?Amber:Flame;});
    }
    // An iron wheel of candles on one long rod. Its spokes meet in a hub, and a knuckle on the
    // rod gathers the stays.
    void Wheel(int Id,V Hook,double Drop,double R)
    {
        if(!Ornate)return;
        const V Heart=Hook-Lift(Drop),Up=V::UpVector;
        Strut(Id,Hook,Heart+Lift(48),2.2,10);
        Spun(Id,Heart,Up,72,{{-6.,R-4.,Iron},{-7.,R+3.,Bronze},{-6.,R+6.,Gold},{-3.,R+6.,Bronze},
            {-3.,R+6.,Iron},{4.,R+6.,Iron},{4.,R+6.,Bronze},{6.,R+6.,Gold},{7.,R+4.,Bronze},
            {6.,R-4.,Copper},{4.,R-5.,Iron},{-6.,R-4.,Iron}});
        for(int K=0;K<6;++K)
        {
            const double A=K*Pi/3.;
            const V Rim=Heart+Compass(A)*R,Mid=Heart+Compass(A+Pi/6.)*R;
            Strut(Id,Rim,Heart+Lift(48),1.6,8);
            Strut(Id,Rim,Heart,2.6,8);
            Taper(Id,Rim+Lift(6.));
            // A bowed arm between each pair of lights, pinned through the
            // rim by a gold rivet, with a hanging drop of old blue glass.
            for(double S:{-1.,1.})
            {
                const V D=Compass(A+Pi/6.+S*Pi/6.);
                FKnot Bow[13];
                for(int N=0;N<=12;++N)
                {
                    const double T=N/12.;
                    Bow[N]={Bezier(Heart+D*R*.28,Heart+D*R*.69-Lift(22.),Mid-Lift(18.),Mid,T),1.9+.8*T};
                }
                Tube(Id,Bow,8,[](int J,const V&){return J<10?Iron:Bronze;});
            }
            Spun(Id,Mid,Compass(A+Pi/6.),12,{{4.,5.,Copper},{7.,5.,Bronze},{9.,3.,Gold},{9.8,0.,Bronze}});
            Spun(Id,Mid,Up,10,{{-35.,0.,Ice},{-23.,4.4,Ice},{-18.,5.7,Cobalt},{-14.,4.,Footing},
                {-14.,4.,Bronze},{-12.,5.,Gold},{-9.,3.4,Bronze},{-4.,2.,Iron}});
        }
        Spun(Id,Heart,Up,24,{{-32.,0.,Ice},{-21.,6.,Ice},{-15.,8.,Cobalt},{-12.,7.,Bronze},
            {-10.,8.,Gold},{-7.,7.,Copper},{-5.,10.,Iron},{5.,10.,Iron},{7.,8.,Bronze},{8.,0.,Bronze}});
        Spun(Id,Heart,Up,16,{{39.,0.,Iron},{43.,5.,Copper},{45.,6.,Bronze},{50.,6.,Gold},{54.,3.,Iron},{55.,1.8,Iron}});
        Kit.Kindle(Id,Kit.At(Heart+Lift(16)),24.,0xffa046);
    }

    // Relief shared by the posts and the front of the clerk's desk.
    void Inlay(int Id,const FBay& F,double Y,double Z,double R,const Paint& Tone)
    {
        const double H=R*1.52;
        const V Top=F.At(V(5.4,Y,Z));
        const Paint Edge=Mix(Tone,PineMid,.4);
        auto Corner=[&](int N,double Proud,double Scale)
        {
            const double A=N*Pi*.5;
            return F.At(V(Proud,Y+sin(A)*R*Scale,Z+cos(A)*H*Scale));
        };
        for(int K=0;K<4;++K)
        {
            const V A=Corner(K,2.9,.91),B=Corner(K+1,2.9,.91);
            Face(Id,Corner(K,-1.,1.),Corner(K+1,-1.,1.),B,A,F.Out(),PineMid,Edge);
            Shard(Id,A,B,Top,F.Out(),K<2?Tone:Edge);
        }
        Spun(Id,Top,F.Out(),8,{{-2.,3.2,Iron},{0.,3.2,Bronze},{1.,2.1,Gold},{1.4,0.,Bronze}});
    }
    // Stone below. Doors on three sides lead in, and a timber flight climbs to
    // galleries that look down on the counting floor.
    void HallGround()
    {
        constexpr double Under=LowZ-FloorDeep;
        const FBay Front(V(-850,0,0),0.),Rear(V(-1950,0,0),Pi);
        auto Raise=[&](const FBay& F,double A,double B,FGap G=FGap{})
        {
            return Wall(Part::Masonry,F,A,B,-40.,Under,40.,ESkin::Stone,ESkin::Room,G);
        };
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const FBay Flank(V(0,S*1040.,0),S*Pi*.5);
            HallFront[K][0]=Raise(Front,S*110.,S*500.);
            HallFront[K][1]=Raise(Front,S*500.,S*1000.,FGap{S*770.,S*970.,-40.,250.});
            for(int J=0;J<3;++J)HallSide[K][J]=Raise(Flank,HallCut[J],HallCut[J+1]);
            for(int J=0;J<2;++J)Pillar[K][J]=Post(J?-1230.:-1600.,S*580.,-40.,HighZ-FloorDeep,{},5|(K?2:8),20.);
        }
        HallRear[0]=Raise(Rear,-1000.,-500.);
        HallRear[1]=Raise(Rear,-500.,0.);
        HallRear[2]=Raise(Rear,0.,500.);
        HallRear[3]=Raise(Rear,500.,1000.,FGap{500.,700.,-40.,250.});
        Lintel=Panel(Part::Timber,{HallFront[0][0],HallFront[1][0]});
        Mass(Lintel,V(-890,-110,260),V(-850,110,Under),PineDark);
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const int Hold[3][2]={{Pillar[K][0],HallRear[K?3:0]},{Pillar[K][0],Pillar[K][1]},{Pillar[K][1],HallFront[K][1]}};
            for(int J=0;J<3;++J)
                Loft[K][J]=Deck(HallCut[J],HallCut[J+1],S*560.,S*1040.,LowZ,true,{HallSide[K][J],Hold[J][0],Hold[J][1]});
            const int Leg=Post(-1652.,S*190.,-40.,Under,{},10);
            RearLoft[K]=Deck(-1950.,-1630.,0.,S*560.,LowZ,false,{HallRear[K?2:1],HallRear[K?3:0],Leg});
            const int Inner=Panel(Part::Timber,{Loft[K][0],Loft[K][1]});
            Rail(Inner,V(-1630,S*566.,LowZ),V(-1232,S*566.,LowZ),false);
            const int Outer=Panel(Part::Timber,{Loft[K][1],Loft[K][2]});
            Rail(Outer,V(-1228,S*566.,LowZ),V(-892,S*566.,LowZ),false);
        }
        Rail(Panel(Part::Timber,{RearLoft[0],RearLoft[1]}),V(-1636,-560,LowZ),V(-1636,325,LowZ),false);
        Flight(V(-1060,430,0),Pi,200.,false,true,true,false);

        // The back way in, straight up to the galleries.
        Flight(V(-2060,-700,0),Pi*.5,210.,true,true,false,true);
        const int Stand=Pier(-2165.,-1950.,-130.,130.);
        const int Fence=Panel(Part::Timber,{Stand});
        Rail(Fence,V(-2159,-128,LowZ),V(-2159,118,LowZ));
        Rail(Fence,V(-2165,124,LowZ),V(-1952,124,LowZ));
        if(!Ornate)return;

        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const FBay Flank(V(0,S*1040.,0),S*Pi*.5);
            for(int J=0;J<3;++J)
            {
                const double Along=-S*(HallCut[J]+HallCut[J+1])*.5;
                Plinth(HallSide[K][J],Flank,HallCut[J],HallCut[J+1]);
                Window(HallSide[K][J],Flank,Along,150.,46.,96.,true);
                Window(HallSide[K][J],Flank.Behind(40.),-Along,150.,46.,96.,false);
                for(double T:{-1.,1.})Banner(HallSide[K][J],Flank,Along+T*122.,318.,27.,170.,T>0.?Crimson:Cobalt,Gold);
                Band(Loft[K][J],Flank,HallCut[J],HallCut[J+1],LowZ);
                Dress(Loft[K][J],Plan,V(HallCut[J],S*555.,LowZ-38.),V(HallCut[J+1],S*561.,LowZ-1.),PineDark);
                Dress(Loft[K][J],Plan,V(HallCut[J],S*552.,LowZ-13.),V(HallCut[J+1],S*556.,LowZ-1.),Honey);
                Lamp(Loft[K][J],V((HallCut[J]+HallCut[J+1])*.5,S*700.,Under),16.,13.);
            }
            Plinth(HallFront[K][0],Front,S*126.,S*500.);
            Window(HallFront[K][0],Front,S*322.,150.,46.,96.,true);
            Window(HallFront[K][0],Front.Behind(40.),-S*322.,150.,46.,96.,false);
            Sconce(HallFront[K][0],Front,S*176.,222.,12.);
            Sconce(HallFront[K][0],Front.Behind(40.),-S*176.,222.,12.);
            Doorcase(HallFront[K][1],Front,S*870.,100.,0.,250.,40.);
            Coigns(HallSide[K][0],V(-1950,S*1040.,0),Flank.Out(),Rear.Out(),0.,Under);
            Coigns(HallSide[K][2],V(-850,S*1040.,0),Flank.Out(),Front.Out(),0.,Under);
            // Iron-shod feet and a painted ring on the great pillars.
            for(int J=0;J<2;++J)
            {
                const V Core(J?-1230.:-1600.,S*580.,0);
                Dress(Pillar[K][J],Plan,Core+V(-27,-27,20),Core+V(27,27,44),Iron);
                Dress(Pillar[K][J],Plan,Core+V(-24,-24,Under-46.),Core+V(24,24,Under-30.),Crimson);
                for(int N=0;N<4;++N)
                {
                    const FBay Side(Core+Compass(N*Pi*.5)*20.6,N*Pi*.5);
                    const int Id=Pillar[K][J];
                    for(double D:{-1.,1.})
                    {
                        const double Y=D*15.;
                        for(double Rise:{54.,396.})Pillow(Id,Side,-1.,Y-2.,Y+2.,Rise,Rise+213.,2.4,1.,PineLight);
                        Spun(Id,Side.At(V(6.,Y,32.)),Side.Out(),10,{{0.,4.,Iron},{1.4,4.,Bronze},{2.6,3.,Gold},{3.,0.,Bronze}});
                    }
                    for(double Z:{120.,170.,220.,520.,570.})Inlay(Id,Side,0.,Z,11.,Z==170. || Z==570.?Bone:Honey);
                }
            }
        }
        Doorcase(Lintel,Front,0.,110.,0.,260.,40.);
        Doorcase(HallRear[3],Rear,-600.,100.,0.,250.,40.);
        Plinth(HallRear[0],Rear,-1036.,-714.);
        Plinth(HallRear[2],Rear,136.,486.);
        Plinth(HallRear[3],Rear,716.,1036.);
        constexpr double Glow[]={-790.,270.,860.};
        for(int N=0;N<3;++N)
        {
            const int Id=HallRear[N?N+1:0];
            Window(Id,Rear,-Glow[N],150.,44.,92.,true);
            Window(Id,Rear.Behind(40.),Glow[N],150.,44.,92.,false);
        }
        Sconce(HallRear[2],Rear,-448.,216.,11.);
        Sconce(HallRear[3],Rear,-752.,216.,11.);
        Sconce(Stand,FBay(V(-2165,0,0),Pi),0.,216.,11.);
        Band(Loft[0][0],Rear,-1048.,-560.,LowZ);
        Band(RearLoft[0],Rear,-560.,-136.,LowZ);
        Band(RearLoft[1],Rear,136.,560.,LowZ);
        Band(Loft[1][0],Rear,560.,1048.,LowZ);
        for(int K=0;K<2;++K)
        {
            Dress(RearLoft[K],Plan,V(-1631,0,LowZ-38.),V(-1625,Way(K)*560.,LowZ-1.),PineDark);
            Lamp(RearLoft[K],V(-1790,Way(K)*260.,Under),16.,13.);
        }
    }

    // Smoked pine above, with terraces over both aisles and a tall nave
    // between them. The clerestory has a firing window on either side.
    void HallUpper()
    {
        constexpr double Floor=LowZ-FloorDeep,Under=HighZ-FloorDeep;
        const FBay Front(V(-850,0,0),0.),Rear(V(-1950,0,0),Pi);
        auto Raise=[&](const FBay& F,double A,double B,double Foot,double Top,FGap G,std::initializer_list<int> Below)
        {
            return Wall(Part::Timber,F,A,B,Foot,Top,40.,ESkin::Pine,ESkin::Room,G,Below);
        };
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const FBay Flank(V(0,S*1040.,0),S*Pi*.5);
            HighFront[K][0]=Raise(Front,S*130.,S*560.,Floor,Under,FGap{},{HallFront[K][0]});
            HighFront[K][1]=Raise(Front,S*560.,S*1000.,LowZ,Under,FGap{S*770.,S*970.,LowZ,610.},{HallFront[K][1],Loft[K][2]});
            for(int J=0;J<3;++J)
                HighSide[K][J]=Raise(Flank,HallCut[J],HallCut[J+1],LowZ,Under,J==1?FGap{-1467.,-1327.,460.,600.}:FGap{},{HallSide[K][J],Loft[K][J]});
        }
        HighRear[0]=Raise(Rear,-1000.,-500.,LowZ,Under,FGap{},{HallRear[0],Loft[0][0]});
        HighRear[1]=Raise(Rear,-500.,100.,LowZ,Under,FGap{-100.,100.,LowZ,610.},{HallRear[1],RearLoft[0]});
        HighRear[2]=Raise(Rear,100.,500.,LowZ,Under,FGap{},{HallRear[2],RearLoft[1]});
        HighRear[3]=Raise(Rear,500.,1000.,LowZ,Under,FGap{},{HallRear[3],Loft[1][0]});
        Rose=Panel(Part::Glass,{Lintel,HallFront[0][0],HallFront[1][0]});
        Bulk(Rose,Front,V(-28,-130,Floor),V(-12,130,Under));
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const FBay Side(V(0,S*580.,0),S*Pi*.5);
            const int Hold[3][2]={{Pillar[K][0],HighRear[K?3:0]},{Pillar[K][0],Pillar[K][1]},{Pillar[K][1],HighFront[K][1]}};
            for(int J=0;J<3;++J)
            {
                Leads[K][J]=Deck(J?HallCut[J]:-1990.,HallCut[J+1],S*540.,S*1080.,HighZ,true,{HighSide[K][J],Hold[J][0],Hold[J][1]});
                Clerestory[K][J]=Raise(Side,HallCut[J],HallCut[J+1],HighZ,1010.,J==1?FGap{-1480.,-1310.,820.,950.}:FGap{},{Leads[K][J]});
                // Boards to stand behind on the +Y terrace, a plain rail on the other.
                const double A=J?HallCut[J]:-1990.,B=HallCut[J+1];
                const int Guard=Panel(Part::Timber,{Leads[K][J]});
                if(K)Battlement(Guard,FBay(V((A+B)*.5,1070,HighZ),Pi*.5),(B-A)*.5,2,124.,false);
                else Rail(Guard,V(A,-1074,HighZ),V(B,-1074,HighZ));
                if(!J)Rail(Guard,V(-1984,S*586.,HighZ),V(-1984,S*1062.,HighZ));
            }
        }
        for(int N=0;N<2;++N)
        {
            const double X=N?-1230.:-1600.;
            Truss[N]=Panel(Part::Timber,{Clerestory[0][N],Clerestory[1][N]});
            Mass(Truss[N],V(X-13.,-560,985),V(X+13.,560,1017),PineDark);
        }
        if(!Ornate)return;

        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const FBay Flank(V(0,S*1040.,0),S*Pi*.5),Side(V(0,S*580.,0),S*Pi*.5);
            Lit(HighFront[K][0],Front,S*130.,S*560.,372.,Under-4.,452.,62.,104.);
            Framing(HighFront[K][1],Front,S*560.,S*742.,372.,Under-4.);
            Doorcase(HighFront[K][1],Front,S*870.,100.,LowZ,610.,40.);
            Sconce(HighFront[K][1],Front,S*716.,LowZ+218.,11.);
            for(int J=0;J<3;++J)
            {
                const double A=HallCut[J],B=HallCut[J+1],X0=J?A:-1990.;
                Corbels(HighSide[K][J],Flank,A,B,Under,36.,3);
                Fringe(Leads[K][J],V(X0,S*1080.,HighZ),V(B,S*1080.,HighZ),V(0,S,0),46.);
                Dress(Leads[K][J],Plan,V(A,S*534.,HighZ-40.),V(B,S*541.,HighZ+6.),PineDark);
                Powder(Leads[K][J],V(FMath::Lerp(A,B,J%2?.3:.72),S*(J%2?985.:640.),HighZ),92.,34.,PineMid);
                if(J==1)
                {
                    Casement(HighSide[K][J],Flank,-1467.,-1327.,460.,600.,40.);
                    Casement(Clerestory[K][J],Side,-1480.,-1310.,820.,950.,40.);
                    continue;
                }
                Lit(HighSide[K][J],Flank,A,B,372.,Under-4.,452.,50.,100.);
                Lit(Clerestory[K][J],Side,A,B,HighZ+4.,1002.,826.,44.,80.);
            }
            Fringe(Leads[K][0],V(-1990,S*540.,HighZ),V(-1990,S*1080.,HighZ),V::BackwardVector,40.);
        }
        Lit(HighRear[0],Rear,-1000.,-500.,372.,Under-4.,452.,50.,100.);
        Lit(HighRear[2],Rear,140.,500.,372.,Under-4.,452.,50.,100.);
        Lit(HighRear[3],Rear,500.,1000.,372.,Under-4.,452.,50.,100.);
        Framing(HighRear[1],Rear,-500.,-128.,372.,Under-4.);
        Doorcase(HighRear[1],Rear,0.,100.,LowZ,610.,40.);
        Sconce(HighRear[1],Rear,154.,LowZ+218.,11.);
        Panes(Rose,FBay(V(-862,0,0),0.),-130.,130.,Floor+4.,Under-4.,4,5);
        // Two open trusses with king posts, carved bosses and hanging light.
        for(int N=0;N<2;++N)
        {
            const int Id=Truss[N];
            const double X=N?-1230.:-1600.;
            Dress(Id,Plan,V(X-11.,-11,1017),V(X+11.,11,1690),PineDark);
            Dress(Id,Plan,V(X-9.,-318,1296),V(X+9.,318,1318),PineMid);
            for(double S:{-1.,1.})
            {
                Spar(Id,V(X,S*546.,1012),V(X,S*4.,1658),9,11,PineDark);
                Spar(Id,V(X,S*14.,1040),V(X,S*250.,1296),7,8,PineMid);
                Lamp(Id,V(X,S*236.,985),170.,19.);
                for(double T:{120.,360.,500.})Lozenge(Id,FBay(V(X+13.,0,0),0.),V(.8,S*T,1001),26,10,Honey);
            }
            for(double Hand:{-1.,1.})
                Tusk(Id,8.,1.4,9,6,[&](double T)
                {
                    return V(X+16.,Hand*(8.+96.*sin(2.2*T)),1008.-14.*T+92.*T*T);
                });
            // The wheel hangs well clear of the truss, so an iron arm on the king post carries it.
            const V Hook(N?-1040.:-1790.,0,1640);
            Rod(Id,V(X,0,1640),Hook+V(N?6.:-6.,0,0),3.,Iron,6);
            Strut(Id,V(X,0,1556),V(FMath::Lerp(X,Hook.X,.62),0,1640),2.2,5);
            Wheel(Id,Hook,N?1010.:900.,N?112.:96.);
        }
    }

    // Upright boards on half a gable, cut to the roof. The front one leaves a
    // peaked opening for its glass.
    void GableBoards(int Id,const FBay& F,double S,bool Glazed)
    {
        if(!Ornate)return;
        constexpr double Broad=580./16.,Rise=1.19175;
        for(int K=0;K<16;++K)
        {
            const double Near=K*Broad,Far=Near+Broad;
            const double Low=Glazed && Far<232.?1467.8-Rise*Near:HighZ,High=1699.-Rise*Far;
            Pillow(Id,F,0.,FMath::Min(S*Near,S*Far)+.8,FMath::Max(S*Near,S*Far)-.8,Low,High,1.7,2.2,Mix(PineDark,PineMid,Frost.FRand()));
        }
        for(double Z:{1006.,1190.})
        {
            // Two carved rails tie the boards together.
            const double Inner=Glazed?236.:0.,Reach=(1690.-Z)/Rise;
            if(Reach-Inner>30.)Dress(Id,F,V(0,S*Inner,Z-9.),V(6,S*Reach,Z+9.),PineDark);
        }
    }
    void Gables()
    {
        constexpr double Under=HighZ-FloorDeep;
        const FBay Front(V(-850,0,0),0.),Rear(V(-1950,0,0),Pi);
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const int Id=Shoulder[K]=Panel(Part::Timber,{HighFront[K][0],HighFront[K][1],Leads[K][2]});
            Mass(Id,Front,V(-40,S*230.,Under),V(0,S*580.,1010),PineDark);
            Mass(Id,Front,V(-40,S*230.,1010),V(0,S*384.,1194),PineDark);
            Mass(Id,Slope(V(-870,S*580.,1010),S*Pi*.5),V(-150,-20,0),V(0,20,902),PineDark);
            GableBoards(Id,Front,S,true);
            GableBoards(Id,Front.Behind(40.),-S,true);
            // The peaked frame of the great window.
            Dress(Id,Front,V(-44,S*226.,790),V(10,S*246.,1200),PineDark);
            Spar(Id,V(-865,S*238.,1190),V(-865,S*2.,1471),11,27,PineDark,V::ForwardVector);
            Spar(Id,V(-838,S*246.,1186),V(-838,S*2.,1477),5,3,Honey,V::ForwardVector);
            Window(Id,Front,S*408.,792.,48.,120.,true);
            Window(Id,Front.Behind(40.),-S*408.,792.,48.,120.,false);
        }
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const int Id=RearGable[K]=Panel(Part::Timber,{HighRear[K?3:0],HighRear[K?2:1],Leads[K][0]});
            Mass(Id,Rear,V(-40,0,Under),V(0,-S*580.,1010),PineDark);
            Mass(Id,Rear,V(-40,0,1010),V(0,-S*384.,1194),PineDark);
            Mass(Id,Rear,V(-40,0,1194),V(0,-S*200.,1400),PineDark);
            Mass(Id,Slope(V(-1930,S*580.,1010),S*Pi*.5),V(-150,-20,0),V(0,20,902),PineDark);
            GableBoards(Id,Rear,-S,false);
            GableBoards(Id,Rear.Behind(40.),S,false);
            Window(Id,Rear,-S*150.,1030.,46.,108.,true);
            Window(Id,Rear.Behind(40.),S*150.,1030.,46.,108.,false);
        }
        const int Apron=Panel(Part::Timber,{HighFront[0][0],HighFront[1][0],Rose});
        Mass(Apron,Front,V(-40,-230,Under),V(0,230,790),PineDark);
        Planks(Apron,Front,-230.,230.,HighZ,786.,PineDark,PineMid);
        Planks(Apron,Front.Behind(40.),-230.,230.,Under,786.,PineDark,PineMid);
        Dress(Apron,Front,V(-46,-236,780),V(14,236,794),Honey);
        const int Id=Panel(Part::Glass,{Apron,Shoulder[0],Shoulder[1]},150);
        Bulk(Id,Front,V(-28,-230,790),V(-12,230,1194));
        Bulk(Id,Front,V(-28,-150,1194),V(-12,150,1289));
        Bulk(Id,Front,V(-28,-70,1289),V(-12,70,1384));
        if(!Ornate)return;
        // The amber window over the court, and the frost star set in it.
        const FBay Pane(V(-862,0,0),0.),Inside=Pane.Behind(16.);
        Panes(Id,Pane,-230.,230.,794.,1194.,6,5);
        for(double S:{-1.,1.})for(const FBay* Skin:{&Pane,&Inside})
        {
            const double T=Skin==&Pane?S:-S;
            const V Rib=Skin->At(V(0,T*115.,1194)),Top=Skin->At(V(0,T*115.,1331));
            Glaze(Id,Skin->Out(),{{Skin->At(V(0,0,1194)),Amber},{Rib,Amber},{Top,Limewash},{Skin->At(V(0,0,1468)),Limewash}});
            Glaze(Id,Skin->Out(),{{Rib,Amber},{Skin->At(V(0,T*230.,1194)),Amber},{Top,Amber}});
        }
        for(double Y:{-115.,0.,115.})Dress(Id,Pane,V(-19,Y-3.,1194),V(4,Y+3.,1466.-1.19175*FMath::Abs(Y)),PineDark);
        Roundel(Id,Pane,1092.,true);
        Roundel(Id,Inside,1092.,true);
        Kit.Kindle(Id,Kit.At(V(-838,0,1010)),40.,0xffa046);
    }

    // The great horns wear their growth rings close together at the base.
    // They dwindle into long streaks of polished ivory towards the tips.
    void GreatHorn(int Id,double S,TFunctionRef<V(double)> Curve)
    {
        constexpr int Rows=104,Flutes=32;
        FKnot Line[Rows+1];
        auto Place=[](int J)
        {
            return J<72?.61*FMath::Pow(J/72.,1.19):.61+.39*(J-72.)/32.;
        };
        const Paint Root(0x455878,.48f,.08f),Tip(0xffdb9d,.33f,.1f),Verdigris(0x2b5562,.42f,.42f);
        for(int J=0;J<=Rows;++J)
        {
            const double T=Place(J),Rim=FMath::Max(0.,1.-T/.61);
            const double Lifted=.05*cos(J*Pi/3.)+.014*cos(2.*J*Pi/3.);
            Line[J]={Curve(T),J==Rows?0.:FMath::Lerp(58.,3.,T)*(1.+Rim*Lifted)};
        }
        Tube(Id,Line,Flutes,[&](int J,const V& D)
        {
            const double T=Place(J),Worn=FMath::Max(0.,1.-T/.61);
            const double Fleck=sin(15.*D.X+8.*D.Z+3.*T)*sin(7.*D.Z-10.*T);
            Paint Tone=Mix(BoneShade,Bone,FMath::Min(1.,T*1.55));
            Tone=Mix(Tone,Root,Worn*(.3-.19*cos(J*Pi/3.)+.08*Fleck));
            Tone=Mix(Tone,Tip,.54*FMath::Pow(T,5.));
            return Mix(Tone,Rime,(.09+.08*Fleck)*(D.Z+1.));
        },.028);

        // A wooden bolster takes the weight against the gable. The first
        // ferrule closes the sawn end and the others clasp the live curve.
        Spun(Id,V(-857,S*499.,1010),V::ForwardVector,40,{{0.,75.,PineDark},{13.,78.,PineMid},
            {17.,74.,Honey},{18.,69.,PineDark},{42.,61.,PineMid},{49.,54.,PineDark},{51.,0.,PineMid}});
        const V Start=(Curve(.002)-Curve(0.)).GetSafeNormal();
        Spun(Id,Curve(0.),Start,40,{{-12.,0.,PineDark},{-10.,52.,PineMid},{-10.,57.,Verdigris},
            {-7.,63.,Bronze},{-3.,65.,Gold},{5.,64.,Bronze},{9.,59.,Copper},{10.,52.,Iron}});
        for(double T:{.11,.17,.3})
        {
            const V Core=Curve(T),Axis=(Curve(T+.002)-Curve(T-.002)).GetSafeNormal();
            const double R=FMath::Lerp(58.,3.,T),W=T>.2?10.:15.;
            const Paint Edge=Mix(Bronze,Gold,.6);
            Spun(Id,Core,Axis,40,{{-W,R-6.,Iron},{-W,R+5.,Bronze},{1.-W,R+8.,Edge},{4.-W,R+8.,Bronze},
                {6.-W,R+5.,Copper},{6.-W,R+5.,Verdigris},{W-6.,R+5.,Verdigris},{W-6.,R+5.,Copper},
                {W-4.,R+7.,Bronze},{W-1.,R+7.,Edge},{W,R+4.,Bronze},{W,R-6.,Iron}});
            const V Side=(Axis^V::UpVector).GetSafeNormal(),Above=Side^Axis;
            const int Count=T>.2?8:12;
            for(int N=0;N<Count;++N)
            {
                const double A=(N+(T<.15?.5:0.))*2.*Pi/Count;
                const V D=Side*cos(A)+Above*sin(A);
                Spun(Id,Core+D*(R+2.),D,10,{{0.,4.,Copper},{3.6,4.,Bronze},{5.2,2.8,Edge},{5.8,0.,Gold}});
            }
        }
    }
    // Two carved vines run through the studs on a gable's verge.
    void BargeBoard(int Id,const FBay& F)
    {
        for(double S:{-1.,1.})
        {
            FKnot Vine[97];
            for(int N=0;N<=96;++N)
            {
                const double A=Pi*N/12.;
                const double Proud=N==0 || N==96?-5.:1.+S*1.8*sin(A);
                Vine[N]={F.At(V(Proud,S*19.*cos(A),9.+122.*N/12.)),2.7};
            }
            Tube(Id,Vine,8,[&](int,const V& D){return Mix(PineLight,Honey,.5+.5*(D|F.Out()));});
        }
        for(int N=0;N<8;++N)
        {
            const double Z=70.+N*122.;
            const V Center=F.At(V(5.,0,Z));
            for(double S:{-1.,1.})
            {
                const V Side=F.At(V(-1.,S*16.,Z));
                Shard(Id,F.At(V(-1.,0,Z-33.)),Side,Center,F.Out(),N%2?PineLight:Copper);
                Shard(Id,F.At(V(-1.,0,Z+33.)),Side,Center,F.Out(),N%2?Honey:Bronze);
            }
            Spun(Id,Center,F.Out(),12,{{-3.,6.,Iron},{.6,5.5,Bronze},{2.,4.,Gold},{3.,0.,Bronze}});
        }
    }
    // The long snow roof in six pieces, each on its own stretch of wall, and
    // the two horns that name the place.
    void HallRoof()
    {
        constexpr double Edge[]={-2000.,-1580.,-1215.,-790.},Long=1023.,Deep=36.;
        for(int K=0;K<2;++K)for(int J=0;J<3;++J)
        {
            const double S=Way(K),Mid=(Edge[J]+Edge[J+1])*.5,Half=(Edge[J+1]-Edge[J])*.5;
            const FBay F=Slope(V(Mid,S*657.6,973.5),S*Pi*.5);
            const int Id=NaveRoof[K][J]=Panel(Part::Roof,{Clerestory[K][J],J==0?RearGable[K]:J==1?Truss[1]:Shoulder[K]});
            if(J==0)Kit.RestOn(Id,Truss[0]);
            Bulk(Id,F,V(-Deep,-Half,0),V(0,Half,Long));
            if(!Ornate)continue;
            Roofing(Id,F,Long,Half,Half,Deep,.25,25.);
            Eave(Id,F,Half,Deep,66.);
            Hip(Id,F,Long,Half,Half,S,10.);
            for(double T:{-.75,-.25,.25,.75})Spar(Id,F.At(V(-Deep-7.,T*Half,30)),F.At(V(-Deep-7.,T*Half,Long-24.)),7,8,PineDark,F.Out());
            for(double Z:{340.,670.})Dress(Id,F,V(-Deep-24.,-Half,Z-9.),V(-Deep-8.,Half,Z+9.),PineMid);
            if(!K)Drift(Id,V(Edge[J],0,1750),V(Edge[J+1],0,1750),36,32);
            if(J==1)continue;
            // Heavy barge boards with bronze studs close both ends.
            const double End=(J?-S:S)*Half;
            if(J)Hip(Id,F,Long,Half,Half,-S,10.);
            Dress(Id,F,V(-Deep-20.,End-6.,-14),V(9,End+6.,Long),PineDark);
            const FBay Verge(F.At(V(-20,End+(End>0.?6.5:-6.5),0)),F.Turn*FQuat(V::UpVector,End>0.?Pi*.5:-Pi*.5));
            BargeBoard(Id,Verge);
            // Crossed horns on the peak.
            const double X=J?-786.:-2004.;
            Tusk(Id,13.,1.8,32,16,[&](double T)
            {
                return V(X+(J?20.:-20.)*T,S*(-26.+112.*sin(1.5*T)),1716.+44.*T+118.*T*T);
            });
        }
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            auto Curve=[&](double T)
            {
                const double U=1.-T;
                return V(-800,S*500.,1010)*(U*U*U)+V(-715,S*900.,1000)*(3.*U*U*T)+V(-735,S*1010.,1520)*(3.*U*T*T)+V(-780,S*720.,1880)*(T*T*T);
            };
            const int Id=Panel(Part::Timber,{Shoulder[K],NaveRoof[K][2]},210);
            constexpr double Cut[]={.06,.36,.68,.97},Girth[]={44.,34.,18.};
            for(int N=0;N<3;++N)
            {
                const V A=Curve(Cut[N]),Reach=Curve(Cut[N+1])-A;
                Bulk(Id,FBay(A,FRotationMatrix::MakeFromXZ(Reach,V::ForwardVector).ToQuat()),V(0,-Girth[N],-Girth[N]),V(Reach.Size(),Girth[N],Girth[N]));
            }
            if(!Ornate)continue;
            GreatHorn(Id,S,Curve);
            Spar(Id,V(-868,S*452.,972),V(-774,S*584.,1006),17,17,PineDark);
            Mantle(Id,.185,.37,58.,3.,15.,Curve);
            for(int N=0;N<9;++N)
            {
                // Melt water runs round to the underside, so that is where they hang.
                const double Hang=50.*(.26+.74*FMath::Square(Frost.FRand()));
                const double T=FMath::Lerp(.14,.44,(N+Frost.FRandRange(.15f,.85f))/9.);
                const V Tangent=(Curve(T+.01)-Curve(T-.01)).GetSafeNormal(),Under=(Tangent*Tangent.Z-V::UpVector).GetSafeNormal();
                Icicle(Id,Curve(T)+Under*(FMath::Lerp(58.,3.,T)-5.),Hang);
            }
        }
    }

    // Two long balconies across the front, one over the other. The upper one
    // joins both terraces, both wings and both flights from below.
    void Balconies()
    {
        constexpr double Foot=LowZ-FloorDeep,Under=HighZ-FloorDeep;
        int Stand[2];
        for(int K=0;K<2;++K)Stand[K]=Post(-615.,Way(K)*240.,-40.,Foot,{},14);
        Porch[0]=Deck(-850.,-600.,-700.,-235.,LowZ,false,{HallFront[0][0],HallFront[0][1],Stand[0]});
        Porch[1]=Deck(-850.,-600.,-235.,235.,LowZ,false,{HallFront[0][0],HallFront[1][0],Lintel,Stand[0],Stand[1]});
        Porch[2]=Deck(-850.,-600.,235.,700.,LowZ,false,{HallFront[1][0],HallFront[1][1],Stand[1]});
        constexpr double Step[]={-698.,-240.,240.,698.};
        for(int J=0;J<3;++J)
        {
            Rail(Panel(Part::Timber,{Porch[J]}),V(-606,Step[J],LowZ),V(-606,Step[J+1],LowZ));
            Fringe(Porch[J],V(-600,Step[J],LowZ),V(-600,Step[J+1],LowZ),V::ForwardVector,42.);
        }
        constexpr double Row[]={-1010.,-640.,-240.,240.,640.,1140.},Cut[]={-1250.,-580.,0.,580.,1385.};
        const int Sole[]={Gallery[0],Porch[0],Porch[0],Porch[2],Porch[2],Terrace[0]};
        int Leg[6];
        for(int N=0;N<6;++N)Leg[N]=Post(-615.,Row[N],LowZ,Under,{Sole[N]},10);
        const int Hold[4][3]={{Leg[0],Leg[1],HighFront[0][1]},{Leg[2],Leg[2],HighFront[0][0]},{Leg[3],Leg[3],HighFront[1][0]},{Leg[4],Leg[5],HighFront[1][1]}};
        // The ends are left open for the two flights from below.
        constexpr double From[]={-1027.,-580.,0.,580.},To[]={-580.,0.,580.,1157.};
        for(int J=0;J<4;++J)
        {
            Brow[J]=Deck(-850.,-600.,Cut[J],Cut[J+1],HighZ,false,{Hold[J][0],Hold[J][1],Hold[J][2]});
            Rail(Panel(Part::Timber,{Brow[J]}),V(-606,From[J],HighZ),V(-606,To[J],HighZ));
            Fringe(Brow[J],V(-600,From[J],HighZ),V(-600,To[J],HighZ),V::ForwardVector,50.);
        }
        const int South=Panel(Part::Timber,{Brow[0]});
        Rail(South,V(-850,-1244,HighZ),V(-600,-1244,HighZ));
        Rail(South,V(-844,-1238,HighZ),V(-844,-1082,HighZ));
        const int North=Panel(Part::Timber,{Brow[3]});
        Rail(North,V(-850,1379,HighZ),V(-600,1379,HighZ));
        Rail(North,V(-844,1082,HighZ),V(-844,1373,HighZ));
        if(!Ornate)return;
        Fringe(Brow[0],V(-850,-1250,HighZ),V(-600,-1250,HighZ),V::LeftVector,40.);
        Fringe(Brow[3],V(-850,1385,HighZ),V(-600,1385,HighZ),V::RightVector,40.);
        Fringe(Brow[0],V(-850,-1250,HighZ),V(-850,-1084,HighZ),V::BackwardVector,40.);
        Fringe(Brow[3],V(-850,1084,HighZ),V(-850,1385,HighZ),V::BackwardVector,40.);
        const FBay Hang(V(-592,0,0),0.);
        for(double S:{-1.,1.})
        {
            // Colours hang between the posts, over the heads of anyone below.
            Banner(Brow[S>0.?2:1],Hang,S*440.,HighZ-36.,58.,158.,S>0.?Crimson:Cobalt,Gold);
            Banner(Brow[S>0.?2:1],Hang,S*122.,HighZ-36.,40.,132.,S>0.?Cobalt:Crimson,Gold);
            Banner(Brow[S>0.?3:0],Hang,S*830.,HighZ-36.,50.,104.,S>0.?Cobalt:Crimson,Gold);
            Lamp(Brow[S>0.?2:1],V(-725,S*330.,Under),16.,13.);
            Lamp(Porch[S>0.?2:0],V(-725,S*520.,Foot),16.,13.);
            Powder(Porch[S>0.?2:0],V(-655,S*470.,LowZ),34.,84.,PineMid);
            Powder(Brow[S>0.?3:0],V(-660,S*900.,HighZ),40.,96.,PineMid);
            Powder(Brow[S>0.?2:1],V(-650,S*250.,HighZ),34.,110.,PineMid);
        }
        Lamp(Porch[1],V(-725,0,Foot),14.,15.);
    }

    // Tongues of flame over a bed of embers, the tallest in the middle. Each swells
    // above its root and leans as it draws out to a point.
    void Fire(int Id,V Bed,double R,double Tall,int Tongues,double Glow)
    {
        if(!Ornate)return;
        Spun(Id,Bed,V::UpVector,InHall?36:12,{{-4.,R,Ember},{4.,.8*R,Ember},{7.,.48*R,Flame},{8.5,0.,Flame}});
        for(int N=0;N<Tongues;++N)
        {
            const double A=N*2.39996,Share=double(N)/Tongues,Off=N?R*(.2+.5*Share):0.;
            const double High=Tall*(N?.78-.42*Share+Frost.FRandRange(-.06f,.1f):1.);
            const V Root=Bed+Compass(A)*Off+Lift(5.),Bend=Compass(A+1.3)*(Tall*.08);
            if(InHall)
            {
                FKnot Tongue[17];
                for(int J=0;J<=16;++J)
                {
                    const double T=J/16.,Curl=sin(4.3*T+Share)*T;
                    const double Body=(.75+1.65*sin(2.75*T))*FMath::Pow(1.-T,1.28);
                    Tongue[J]={Root+Bend*(sin(3.*T)+Curl)+Compass(A)*(12.*T*T)+Lift(T*High),R*(N?.13:.2)*Body};
                }
                Tube(Id,Tongue,14,[&](int J,const V& D)
                {
                    const double Core=FMath::Clamp(.14+J*.095+.16*(D|Compass(A)),0.,1.);
                    return Mix(Ember,Flame,Core);
                },.084);
                continue;
            }
            constexpr double Up[]={0.,.16,.36,.6,.82,1.},Full[]={.72,1.3,1.1,.66,.27,0.};
            FKnot Line[6];
            for(int J=0;J<6;++J)Line[J]={Root+Bend*sin(3.*Up[J])+Lift(High*Up[J]),R*(N?.13:.2)*Full[J]};
            Tube(Id,Line,6,[&](int J,const V&){return Mix(Ember,Flame,FMath::Min(1.,1.6*Up[J]));});
        }
        Kit.Kindle(Id,Kit.At(Bed+Lift(Tall*.5)),Glow,0xff8a34);
    }
    // A smoke hood assembled from twelve overlapping sheets of beaten copper.
    // Each has its own heat colour, from the glow inside the rolled lip to
    // cool green weathering round the collar. Seams run under the three straps.
    void Copperwork(int Id,V Heart)
    {
        const V Up=V::UpVector;
        const Paint Soot=Mix(PineDark,Copper,.18),Lit=Mix(Mix(PineDark,Copper,.6),Ember,.22);
        const Paint Green(0x477273,.43f,.43f),Firelight(0xf7954f,.37f,.46f,.32f);
        constexpr int Around=96,Rows=24;
        auto Radius=[](double Z)
        {
            const double U=(474.-Z)/221.;
            return 34.+104.*U+12.*U*U*U;
        };
        Spun(Id,Heart,Up,Around,{{474.,0.,Soot},{466.,31.,Soot},{410.,60.,Soot},{330.,100.,Soot},
            {277.,124.,Lit},{247.,142.,Lit},{239.,145.,Copper},{236.,149.,Firelight},{236.,153.,Bronze},
            {238.,156.,Gold},{242.,157.,Bronze},{247.,156.,Bronze},{250.,153.,Copper},{253.,150.,Copper}});
        Sheet(Kit.Art(Id),Rows,Around,V::BackwardVector,[&](int J,int I)
        {
            const double Z=253.+221.*J/Rows,A=2.*Pi*I/Around;
            const double Hammer=.34*sin(8.*A+1.6*J)*sin(19.*A-.86*J)*sin(Pi*J/Rows);
            return Heart+Lift(Z)+Compass(A)*(Radius(Z)+Hammer);
        },[&](int J,int I)
        {
            const double T=J/double(Rows),A=2.*Pi*I/Around;
            const double Patina=FMath::Square(cos(6.*A))*(.16+.13*sin(7.*A+T*4.))+.35*T*T;
            Paint Tone=Mix(Copper,Firelight,.6*(1.-T));
            Tone=Mix(Tone,Green,Patina);
            Tone.Color*=float(.83+.14*sin(A*11.+T)+.08*cos(A*24.+J*1.72));
            return Tone;
        });
        for(int N=0;N<12;++N)
        {
            const V D=Compass(N*Pi/6.);
            FKnot Seam[17];
            for(int K=0;K<=16;++K)
            {
                const double Z=251.+216.*K/16.;
                Seam[K]={Heart+D*Radius(Z)+Lift(Z),2.1-.6*K/16.};
            }
            Tube(Id,Seam,8,[&](int,const V& Side){return Mix(Bronze,Copper,.6-.4*(D|Side));});
            const V Faceward=Compass((N+.5)*Pi/6.);
            const V Boss=Heart+Faceward*Radius(335.)+Lift(335.),Axis=(Faceward+Lift(.535)).GetSafeNormal();
            const V Side=Up^Faceward,High=Axis^Side;
            Spun(Id,Boss,Axis,24,{{-5.,17.,Soot},{1.,17.,Copper},{3.,16.,Bronze},{4.,14.,Gold},
                {3.,13.,Bronze},{3.,13.,Green},{3.,0.,Green}});
            auto Ray=[&](int K)
            {
                const double A=K*Pi/6.,R=K%2?4.5:12.3;
                return Boss+Axis*2.9+(Side*sin(A)+High*cos(A))*R;
            };
            for(int K=0;K<12;++K)Shard(Id,Ray(K),Ray(K+1),Boss+Axis*8.,Axis,K%2?Bronze:Gold);
            for(double Z:{272.,400.})
                Spun(Id,Heart+Faceward*Radius(Z)+Lift(Z),Axis,10,{{-2.,4.,Soot},{1.5,4.4,Bronze},{3.,3.,Gold},{4.,0.,Bronze}});
        }
        for(double Z:{299.,371.})
        {
            const double R=Radius(Z);
            Spun(Id,Heart,Up,72,{{Z-6.,R+1.,Iron},{Z-5.,R+6.,Copper},{Z-3.,R+7.,Bronze},
                {Z+3.,R+4.,Gold},{Z+5.,R+2.,Bronze},{Z+6.,R-6.,Copper}});
        }
        Spun(Id,Heart,Up,48,{{462.,37.,Copper},{466.,43.,Bronze},{472.,41.,Gold},{476.,31.,Bronze}});
        Turned(Id,Heart,470.,1700.,32.,32.,Copper,36);
        for(double Z:{538.,828.,1118.,1408.})
            Spun(Id,Heart,Up,32,{{Z-11.,31.,Iron},{Z-8.,35.,Copper},{Z-6.,36.,Bronze},{Z+6.,36.,Bronze},{Z+8.,35.,Copper},{Z+11.,31.,Iron}});
    }
    // An open fire in the middle of the floor, under a hanging copper hood.
    void Hearth()
    {
        const V Heart(-1330,0,0);
        const int Id=Panel(Part::Masonry);
        Mass(Id,Heart+V(-110,-110,-40),Heart+V(110,110,50),Joint);
        const int Hood=Panel(Part::Prop,{Truss[0],Truss[1]},150);
        Bulk(Hood,Plan,Heart+V(-108,-108,250),Heart+V(108,108,330));
        Bulk(Hood,Plan,Heart+V(-66,-66,330),Heart+V(66,66,470));
        Bulk(Hood,Plan,Heart+V(-28,-28,470),Heart+V(28,28,1000));
        if(!Ornate)return;
        for(int N=0;N<4;++N)
        {
            const FBay Side(Heart+Compass(N*Pi*.5)*110.,N*Pi*.5);
            Courses(Id,Side,-110.,110.,0.,40.,20.);
            Dress(Id,Side,V(-22,-114,40),V(5,114,54),Quoin);
        }
        for(int N=0;N<6;++N)
        {
            const V Lean=Compass(N*Pi/3.+.3),Side=V::UpVector^Lean;
            const V A=Heart+Lean*81.+Lift(57.),B=Heart-Lean*12.+Lift(105.);
            // Blackened logs with red fissures. The end grain faces the aisle.
            const V Axis=(B-A).GetSafeNormal();
            const Paint Charcoal(0x34233b,.88f),Heat=Mix(Leather,Ember,.44);
            Spun(Id,A,Axis,12,{{-1.,0.,Heat},{-.45,6.,Leather},{0.,8.,PineMid},{3.,10.,Charcoal},
                {21.,11.,Charcoal},{24.,9.,Heat},{26.,10.,Charcoal},{47.,9.,PineDark},{56.,11.,Heat},
                {59.,9.,Charcoal},{93.,7.,Charcoal},{104.,0.,Ember}});
            for(double S:{-1.,1.})Rod(Id,A+Axis*9.+Side*(S*9.),A+Axis*49.+Side*(S*8.),1.5,Heat,6);
        }
        Fire(Id,Heart+Lift(52.),86.,122.,9,46.);
        Copperwork(Hood,Heart);
        const V Up=V::UpVector;
        for(double S:{-1.,1.})for(double T:{-1.,1.})
            Chain(Hood,Heart+V(S*61.,T*61.,372.),V(S>0.?-1230.:-1600.,T*150.,990.),28.,12);
        // The flue comes out through the ridge under a snowy cowl.
        Spun(Hood,Heart,Up,40,{{1698.,31.,Copper},{1700.,40.,Copper},{1794.,36.,Copper},{1799.,39.,Bronze},
            {1805.,39.,Bronze},{1808.,35.,Copper},{1807.,30.,Iron},{1790.,28.,PineDark},{1789.,0.,PineDark}});
        Spun(Hood,Heart,Up,40,{{1828.,0.,Iron},{1828.,58.,Copper},{1820.,64.,Copper},{1823.,68.,Bronze},
            {1829.,66.,Bronze},{1842.,44.,Copper},{1857.,20.,Copper},{1870.,0.,Copper}});
        Spun(Hood,Heart,Up,40,{{1837.,45.,SnowBlue},{1840.,51.,SnowBlue},{1845.,52.,Snow},{1851.,50.,Snow},
            {1858.,43.,Snow},{1868.,27.,Snow},{1874.,17.,Snow},{1878.,0.,Snow}});
        for(int N=0;N<4;++N)Rod(Hood,Heart+Compass(N*Pi*.5)*34.+Lift(1800.),Heart+Compass(N*Pi*.5)*34.+Lift(1840.),3.,Iron,8);
    }

    // ---- Furnishing -----------------------------------------------------
    // One piece of furniture, on a floor slab or straight on the ground.
    int Prop(int Floor=INDEX_NONE,int Strength=0)
    {
        return Floor==INDEX_NONE?Panel(Part::Prop,{},Strength):Panel(Part::Prop,{Floor},Strength);
    }
    // The last coin in each stack shows the frost star of the mint.
    void Coins(int Id,V Foot,double R,double High,const Paint& Metal)
    {
        const int Count=FMath::Max(2,FMath::RoundToInt32(High/2.4));
        const double Thick=High/Count;
        const Paint Dim=Mix(Metal,PineDark,.58),Shine=Mix(Metal,Bone,.21);
        for(int J=0;J<Count;++J)
        {
            const V Base=Foot+Lift(J*Thick);
            Spun(Id,Base,V::UpVector,16,{{0.,.9*R,Dim},{.24*Thick,R,Metal},{.82*Thick,R,Shine},{Thick,.9*R,Metal}});
        }
        const V Top=Foot+Lift(High);
        Spun(Id,Top,V::UpVector,16,{{0.,.9*R,Metal},{.12,.78*R,Shine},{0.,.7*R,Dim},{0.,0.,Metal}});
        auto Star=[&](int K){return Top+Compass(K*Pi/6.)*(K%2?.24*R:.63*R)-Lift(.02);};
        for(int K=0;K<12;++K)Shard(Id,Star(K),Star(K+1),Top+Lift(.5),V::UpVector,K%2?Shine:Metal);
    }
    // An open daybook. Each leaf bends up from the gutter, then turns
    // down at the gilt edge. The ink follows that same curve.
    void Daybook(int Id,const FBay& F)
    {
        Dress(Id,F,V(-18,-24,0),V(18,24,2.8),Leather);
        Dress(Id,F,V(-18.4,-2.4,.4),V(18.4,2.4,2.95),PineMid);
        for(double S:{-1.,1.})
        {
            for(double T:{-1.,1.})Dress(Id,F,V(T*14.,S*20.,1.8),V(T*18.3,S*24.3,3.),Bronze);
            auto Page=[&](double X,double T,double Z=0.)
            {
                const double Arch=4.4+2.4*T+2.2*sin(Pi*T)+.32*S*sin(2.*Pi*T);
                return F.At(V(X,S*22.4*T,Arch+Z));
            };
            auto Tint=[&](double T){return Mix(Linen,Honey,.09+.33*FMath::Pow(1.-T,8.));};
            Sheet(Kit.Art(Id),2,16,V::UpVector,[&](int J,int I){return Page((J-1.)*16.6,I/16.);},
                [&](int,int I){return Tint(I/16.);});
            for(int K=0;K<16;++K)for(double T:{-1.,1.})
            {
                const double A=K/16.,B=(K+1.)/16.,X=T*16.6;
                Face(Id,F.At(V(X,S*22.4*A,2.7)),F.At(V(X,S*22.4*B,2.7)),Page(X,B),Page(X,A),F.Out()*T,Honey,Linen);
            }
            for(int J=0;J<4;++J)
            {
                const double Z=2.8+J,Y=S*22.4;
                Face(Id,F.At(V(-16.6,Y,Z)),F.At(V(16.6,Y,Z)),F.At(V(16.6,Y,Z+1.)),F.At(V(-16.6,Y,Z+1.)),
                    F.Turn.GetAxisY()*S,LimeShade,Linen);
            }
            auto Stroke=[&](double X,double Wide,double A,double B,const Paint& Ink)
            {
                const int Steps=FMath::Max(1,FMath::CeilToInt32((B-A)*16.));
                for(int J=0;J<Steps;++J)
                {
                    const double L=FMath::Lerp(A,B,J/double(Steps)),H=FMath::Lerp(A,B,(J+1.)/Steps);
                    Face(Id,Page(X-Wide,L,.12),Page(X+Wide,L,.12),Page(X+Wide,H,.12),Page(X-Wide,H,.12),V::UpVector,Ink,Ink);
                }
            };
            Stroke(-13.,.65,.18,.64,Crimson);
            Stroke(-1.5,11.5,.69,.7,Crimson);
            for(int J=0;J<7;++J)
            {
                const double X=3.*J-10.,End=.43+.18*FMath::Abs(Stray(F.Base,J));
                Stroke(X,.32,.13,.23,PineDark);
                Stroke(X,.37,.27,End,PineDark);
                Stroke(X,.42,.76,.91,J%3?PineDark:Crimson);
            }
            Stroke(10.8,.3,.12,.9,Crimson);
            Stroke(12.4,.5,.68,.88,PineDark);
        }
        // The tail of a silk marker runs out from under the spine.
        Sheet(Kit.Art(Id),10,2,V::UpVector,[&](int J,int I)
        {
            const double T=J/10.;
            return F.At(V(16.+T*14.,I-1.+T*T*3.,-.045+3.5*FMath::Square(1.-T*T)));
        },[](int,int I){return I==1?Crimson:Mix(Crimson,Leather,.4);});
    }
    // Coin stacks, a candle and an open ledger, as if someone just stepped out.
    // The long way of the table is the X of its bay.
    void Clutter(int Id,const FBay& F,double Long,double Broad,double Top,bool Counting=false)
    {
        if(!Ornate)return;
        const int Stacks=FMath::RoundToInt32(Long/9.);
        for(int K=0;K<Stacks;++K)
        {
            const V Foot=F.At(V(Long*Frost.FRandRange(-.92f,.3f),Broad*Frost.FRandRange(-.8f,.8f),Top));
            const double High=Frost.FRandRange(4.f,21.f);
            const Paint& Tone=K%4?Gold:Bronze;
            if(Counting)
            {
                // Each clerk has a separate half of the tray. Preserve the
                // original draws for the loose piles and for the buildings beyond.
                const int Across=(Stacks+1)/2;
                const double X=94.*((K%Across)/(Across-1.)-.5)+.63*sin(Foot.X);
                const double Y=-22.+13.*(K/Across)+.62*sin(Foot.Y);
                Coins(Id,F.At(V(X,Y,Top+1.6)),5.32,High,K%4?Mix(Bronze,Gold,.78):Copper);
                continue;
            }
            Spun(Id,Foot,V::UpVector,12,{{0.,5.4,Mix(Tone,PineDark,.35)},{High,5.4,Tone},{High,5.4,Tone},{High,0.,Tone}});
        }
        if(Counting)
        {
            Daybook(Id,FBay(F.At(V(Long*.64,0,Top)),F.Turn*FQuat(V::UpVector,Pi*.5)));
            Taper(Id,F.At(V(Long*.93,Broad*.55,Top)));
            return;
        }
        const V Book(Long*.62,0,Top);
        Dress(Id,F,Book+V(-16,-24,0),Book+V(16,24,3),Leather);
        for(double S:{-1.,1.})Dress(Id,F,Book+V(-14,S,3),Book+V(14,S*22.,5.6),Linen);
        Candle(Id,F.At(V(Long*.93,Broad*.55,Top)),17.,4.4,10);
    }
    void Table(int Floor,const FBay& F,double Long,double Broad)
    {
        const int Id=Prop(Floor);
        Bulk(Id,F,V(-Long,-Broad,-6),V(Long,Broad,80));
        if(!Ornate)return;
        for(int K=0;K<3;++K)
            Dress(Id,F,V(-Long,-Broad+K*Broad/1.5+.8,73),V(Long,-Broad+(K+1)*Broad/1.5-.8,80),K%2?Honey:PineLight);
        for(double S:{-1.,1.})
        {
            for(double T:{-1.,1.})Spar(Id,F.At(V(S*(Long-18.),-T*(Broad-6.),0)),F.At(V(S*(Long-18.),T*(Broad-8.),74)),4,5,PineDark,F.Out());
            Dress(Id,F,V(S*(Long-12.),-Broad+5.,66),V(S*(Long-24.),Broad-5.,73),PineMid);
        }
        Dress(Id,F,V(-Long+18.,-4,32),V(Long-18.,4,40),PineMid);
        Clutter(Id,F,Long-10.,Broad-8.,80.);
    }
    // A hooped barrel. Several may share one panel.
    void Barrel(int Id,V Foot,double R,double Tall,bool Snowy)
    {
        Kit.Block(Id,Foot+Lift(Tall*.5-4.),V(R*.88,R*.88,Tall*.5+4.));
        if(!Ornate)return;
        constexpr int Sides=16;
        const V Up=V::UpVector;
        // Both ends flare out to a straight belly. This is how far out the staves are at a height.
        const double Bend=.3*Tall,Flare=.155*R/Bend;
        auto Girth=[&](double Rise){return .84*R+Flare*FMath::Min(Bend,FMath::Min(Rise,Tall-Rise));};
        // A stave is three flat boards end to end. The engraver takes each for timber and gives
        // it a grain of its own, and a hoop hides either joint. Along the stave the light runs
        // on. Across it the light turns less than the outline does, and one edge lies in shade,
        // so each stave stands apart from the next.
        const double Place[]={0.,Bend,Tall-Bend,Tall-.9};
        constexpr double Lean[]={-1.2,-.5,.5,1.2},Worn[]={0.,.8,.8,.15};
        auto& Mesh=Kit.Art(Id);
        for(int K=0;K<Sides;++K)for(int J=0;J<3;++J)
        {
            const double Own=.9+.2*Stray(Foot,K);
            const int N=Mesh.P.Num();
            for(int I=0;I<4;++I)
            {
                // Round the board from a corner at its foot.
                const int Row=J+I/2;
                const bool Far=I==1 || I==2;
                const double Angle=(K+(Far?1.:0.))*2.*Pi/Sides,Shown=(K+(Far?.8:.2))*2.*Pi/Sides;
                Paint Tone=Mix(PineMid,PineLight,Worn[Row]);
                Tone.Color*=float(Far?Own:.8*Own);
                Mesh.Vertex(Kit.At(Foot+Compass(Angle)*Girth(Place[Row])+Lift(Place[Row])),
                    Kit.Turn().RotateVector((Compass(Shown)+Lift(Lean[Row]*Flare)).GetSafeNormal()),Tone);
            }
            Mesh.Tri(N,N+2,N+1);
            Mesh.Tri(N,N+3,N+2);
        }
        // Iron straps, rolled over at both edges and rubbed bright along the upper one. They
        // bite into the staves, so no light gets in behind them.
        const Paint Rubbed=Mix(Iron,Rime,.06);
        for(double T:{.08,.3,.7,.92})
        {
            const double Z=T*Tall;
            Spun(Id,Foot,Up,Sides,{{Z-2.5,Girth(Z-2.5)-.4,Iron},{Z-1.9,Girth(Z-1.9)+.9,Iron},{Z+1.9,Girth(Z+1.9)+.9,Rubbed},{Z+2.5,Girth(Z+2.5)-.4,Iron}});
        }
        if(Snowy)
        {
            // The snow hides the rim and the head.
            Spun(Id,Foot,Up,Sides,{{Tall-2.,.85*R,SnowBlue},{Tall+4.,.95*R,Snow},{Tall+9.,.74*R,Snow},{Tall+12.,.34*R,Snow},{Tall+12.6,0.,Snow}});
            return;
        }
        // The staves are worn round at the rim and cut square inside it.
        Spun(Id,Foot,Up,Sides,{{Place[3],Girth(Place[3]),PineMid},{Tall,.815*R,PineLight},{Tall,.775*R,PineLight},{Tall-3.4,.76*R,PineDark}});
        // Six boards make the head. Each lies between two chords of the ring, and these are the
        // points it takes there.
        static constexpr int Chords[][5]={{-2,-1,0,1,2},{-3,-2,2,3},{-4,-3,3,4},{-5,-4,4,5},{-6,-5,5,6},{6,7,8,9,10}};
        const int Twist=int(8.*Stray(Foot,20));
        for(int B=0;B<6;++B)
        {
            Paint Tone=Honey;
            Tone.Color*=float(.84+.28*Stray(Foot,21+B));
            const int N=Mesh.P.Num(),Count=B%5?4:5;
            for(int I=0;I<Count;++I)
                Mesh.Vertex(Kit.At(Foot+Compass((Chords[B][I]+Twist)*2.*Pi/Sides)*(.78*R)+Lift(Tall-3.)),Up,Tone);
            for(int I=2;I<Count;++I)Mesh.Tri(N,N+I,N+I-1);
        }
    }
    // A filled sack that is tied at the neck. Half is how broad its belly is along X and Y of
    // its pose, and its mouth is Tall from its foot. Every neck flops its own way. A Small one
    // has fewer folds, and its string is only painted on.
    void Sack(int Id,V Foot,const FQuat& Pose,FVector2D Half,double Tall,Paint Cloth,bool Small=false)
    {
        if(!Ornate)return;
        // Rougher than any paint, which is how the engraver tells cloth from boards.
        Cloth.Rough=.95f;
        // How far up each ring is, how far out, how deep its pleats go and how light it is.
        static constexpr double Rings[][4]={{0.,.72,0.,.7},{.17,.98,0.,.88},{.42,1.,.015,1.},{.69,.76,.05,1.04},{.85,.2,.1,.75},{1.,.46,.2,1.1}};
        const int Sides=Small?10:12,Rows=int(UE_ARRAY_COUNT(Rings))-(Small?1:0);
        auto Ring=[Small](int J)->const double*{return Rings[Small && J?J+1:J];};
        const V Lean=Compass(2.*Pi*Stray(Foot,1))*(.14*Tall);
        const double Mean=.5*(Half.X+Half.Y);
        // An oval belly, a round neck and pleats that go in and out by turns.
        auto Spot=[&](int J,int K)
        {
            const double* At=Ring(J);
            const double A=K*2.*Pi/Sides,Full=At[1]*(K%2?1.+At[2]:1.-At[2]),Round=At[0]*At[0]*At[0];
            return V(FMath::Lerp(Half.X,Mean,Round)*Full*cos(A),FMath::Lerp(Half.Y,Mean,Round)*Full*sin(A),Tall*At[0])+Lean*Round;
        };
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn(Pose);
        const V Base=Kit.At(Foot);
        const int First=Mesh.P.Num();
        for(int J=0;J<Rows;++J)for(int K=0;K<Sides;++K)
        {
            const V Rise=Spot(FMath::Min(J+1,Rows-1),K)-Spot(FMath::Max(J-1,0),K);
            Paint Tone=Small && J==Rows-2?Leather:Cloth;
            Tone.Color*=float(Ring(J)[3]*(K%2?1.:1.-1.4*Ring(J)[2]));
            Mesh.Vertex(Base+World.RotateVector(Spot(J,K)),World.RotateVector(((Spot(J,K+1)-Spot(J,K-1))^Rise).GetSafeNormal()),Tone);
            if(!J)continue;
            const int Far=First+J*Sides,Near=Far-Sides,Next=(K+1)%Sides;
            Mesh.Tri(Near+K,Far+Next,Near+Next);
            Mesh.Tri(Near+K,Far+K,Far+Next);
        }
        if(Small)return;
        // A leather string round the neck, and the dark inside of the mouth. One that lies on
        // its side shows the seam at its foot as well.
        const V Axle=Pose.GetAxisZ();
        Spun(Id,Foot+Pose.RotateVector(Lean*.614+Lift(.85*Tall)),Axle,8,{{-1.6,.2*Mean,Leather},{0.,.2*Mean+1.4,Leather},{1.6,.2*Mean,Leather}});
        auto Close=[&](int J,double Deep,double Side,double Light)
        {
            Paint Tone=Cloth;
            Tone.Color*=float(Light);
            const V Out=World.RotateVector(V::UpVector*Side);
            const int Eye=Mesh.P.Num();
            Mesh.Vertex(Base+World.RotateVector(Lean*Ring(J)[0]+Lift(Tall*Ring(J)[0]+Deep)),Out,Tone);
            for(int K=0;K<Sides;++K)
            {
                const int Here=Eye+1+K,Next=Eye+1+(K+1)%Sides;
                Mesh.Vertex(Base+World.RotateVector(Spot(J,K)),Out,Tone);
                Mesh.Tri(Eye,Side>0.?Next:Here,Side>0.?Here:Next);
            }
        };
        Close(Rows-1,-.1*Tall,1.,.3);
        if(Axle.Z<.9)Close(0,-.03*Tall,-1.,.7);
    }
    // A framed and braced crate with its foot at the bay.
    void Crate(int Id,const FBay& F,double Half,double Tall,bool Snowy)
    {
        Mass(Id,F,V(-Half,-Half,-6),V(Half,Half,Tall),PineMid);
        if(!Ornate)return;
        for(double X:{-1.,1.})for(double Y:{-1.,1.})
            Dress(Id,F,V(X*(Half+2.4),Y*(Half+2.4),0),V(X*(Half-10.),Y*(Half-10.),Tall+1.),PineDark);
        for(int N=0;N<4;++N)
        {
            const FBay Side(F.At(Compass(N*Pi*.5)*Half),F.Turn*FQuat(V::UpVector,N*Pi*.5));
            Spar(Id,Side.At(V(1,12.-Half,12)),Side.At(V(1,Half-12.,Tall-12.)),5,2,Honey,Side.Out());
            for(double Z:{6.,Tall-6.})Dress(Id,Side,V(-1,-Half,Z-6.),V(2.8,Half,Z+6.),PineLight);
        }
        if(Snowy)Cushion(Id,F,V(-Half-4.,-Half-4.,Tall),V(Half+4.,Half+4.,Tall+15.));
    }
    // Ledgers and money bags. The bay stands at the wall and faces the room.
    void Shelf(int Floor,const FBay& F,double Half,double Tall,int Rows)
    {
        const int Id=Prop(Floor,100);
        Bulk(Id,F,V(0,-Half,-6),V(46,Half,Tall));
        if(!Ornate)return;
        const Paint* const Covers[]={&Crimson,&Cobalt,&Leather,&Leather,&Linen,&Gold};
        const double Step=Tall/Rows;
        Dress(Id,F,V(0,-Half,0),V(4,Half,Tall),PineDark);
        for(double S:{-1.,1.})Dress(Id,F,V(0,S*Half,0),V(47,S*(Half-6.),Tall+4.),PineMid);
        for(int J=0;J<=Rows;++J)Dress(Id,F,V(1,6.-Half,J*Step-3.),V(46,Half-6.,J*Step+3.),PineLight);
        for(int J=0;J<Rows;++J)for(double Y=9.-Half;Y<Half-38.;)
        {
            const double Low=J*Step+3.;
            if(Frost.FRand()<.17f)
            {
                Sack(Id,F.At(V(25,Y+14.,Low)),F.Turn,FVector2D(13.6,12.6),27.,Mix(Linen,Leather,.3),true);
                Y+=30.;
                continue;
            }
            const double Broad=Frost.FRandRange(6.f,12.f);
            Dress(Id,F,V(9,Y,Low),V(Frost.FRandRange(34.f,42.f),Y+Broad-.8,Low+(Step-6.)*Frost.FRandRange(.62f,.9f)),*Covers[Frost.RandHelper(6)]);
            Y+=Broad;
        }
    }
    void Strongbox(int Id,const FBay& F,double Half,double Deep,double Tall)
    {
        Mass(Id,F,V(0,-Half,-6),V(Deep,Half,Tall),PineMid);
        if(!Ornate)return;
        Dress(Id,F,V(-2,-Half-2.,Tall-18.),V(Deep+2.,Half+2.,Tall+1.),PineDark);
        for(double T:{-.7,0.,.7})Dress(Id,F,V(-1,T*Half-5.,0),V(Deep+3.4,T*Half+5.,Tall+2.4),Iron);
        Dress(Id,F,V(Deep+3.,-9,Tall-36.),V(Deep+7.,9,Tall-12.),Bronze);
        Lozenge(Id,F,V(Deep+7.4,0,Tall-24.),3,6,Iron);
    }
    // Two bunks, one over the other, with a blanket thrown back on each.
    void Bunk(const FBay& F)
    {
        const int Id=Prop();
        Bulk(Id,F,V(0,-110,-6),V(76,110,142));
        if(!Ornate)return;
        for(double S:{-1.,1.})for(double X:{4.,72.})Dress(Id,F,V(X-4.,S*110.,0),V(X+4.,S*102.,X<10.?186.:156.),PineDark);
        for(double Z:{34.,112.})
        {
            Dress(Id,F,V(2,-104,Z-8.),V(74,104,Z),PineMid);
            Dress(Id,F,V(70,-104,Z-9.),V(76,104,Z+11.),PineLight);
            Dress(Id,F,V(5,-100,Z),V(70,100,Z+9.),Linen);
            Dress(Id,F,V(4,-42,Z+7.),V(71,101,Z+14.),Z<60.?Cobalt:Crimson);
            // A pillow, full in the middle and drawn in between its corners.
            Sheet(Kit.Art(Id),4,6,V::UpVector,[&](int J,int I)
            {
                const double A=.5*J-1.,B=I/3.-1.,Full=(1.-A*A*A*A)*(1.-B*B*B*B);
                return F.At(V(38.+24.*A*(.91+.09*B*B),-80.+17.*B*(.88+.12*A*A),Z+8.+13.5*Full));
            },[](int J,int I){return J%4 && I%6?Linen:Mix(Linen,BoneShade,.45);});
        }
    }
    int Brazier(V Foot,int Floor=INDEX_NONE)
    {
        const int Id=Prop(Floor);
        Kit.Block(Id,Foot+Lift(42.),V(25,25,48));
        if(!Ornate)return Id;
        // Three forged legs, each with its distance from the middle, its height and its
        // thickness. They hang from inside the rim, draw in to a bronze ring that binds them
        // and run out again into curled toes.
        constexpr double Bend[][3]={{34.2,85.5,2.2},{32.4,75.,2.6},{23.,55.,3.},{15.8,36.5,2.8},{17.4,24.,2.8},{23.4,12.,3.},
            {30.4,3.4,3.},{35.2,2.6,2.6},{38.2,5.8,2.},{37.4,9.6,1.5},{34.4,10.2,0.}};
        constexpr int Knots=UE_ARRAY_COUNT(Bend);
        for(int N=0;N<3;++N)
        {
            const V Ray=Compass((N+1./3.)*2.*Pi/3.);
            FKnot Leg[Knots];
            for(int J=0;J<Knots;++J)Leg[J]={Foot+Ray*Bend[J][0]+Lift(Bend[J][1]),Bend[J][2]};
            Tube(Id,Leg,5,[](int J,const V&){return Mix(Iron,Bronze,FMath::Clamp(.3*(J-6),0.,1.));});
        }
        Spun(Id,Foot,V::UpVector,12,{{33.6,17.4,Bronze},{34.3,20.,Bronze},{38.7,20.,Bronze},{39.4,17.4,Bronze},{33.6,17.4,Bronze}});
        // One bowl, round underneath, with a rolled bronze rim that turns back inside.
        Spun(Id,Foot,V::UpVector,18,{{56.,0.,Iron},{57.5,11.,Iron},{66.,24.,Iron},{83.,33.,Iron},{83.,33.,Bronze},{84.,36.4,Bronze},{89.,37.,Bronze},{92.,34.,Bronze},{88.,31.,Bronze},{80.,29.,Iron}});
        // The embers glow through six lozenges, clear of the legs. Each lies flat on the middle
        // of one of the eighteen sides, which lean out between 66 and 83 cm.
        for(int N=0;N<6;++N)
        {
            const double A=(N+1./6.)*Pi/3.;
            const V Ray=Compass(A),Beside=Compass(A+Pi*.5)*4.2,Out=(Ray*17.-Lift(9.)).GetSafeNormal();
            auto Spot=[&](double Up){return Foot+Ray*((24.+(Up-66.)*9./17.)*cos(Pi/18.))+Lift(Up)+Out*.5;};
            Face(Id,Spot(69.),Spot(74.5)+Beside,Spot(80.),Spot(74.5)-Beside,Out,Ember,Mix(Ember,Flame,.4));
        }
        Fire(Id,Foot+Lift(86.),32.,64.,6,22.);
        return Id;
    }
    // The gear that lifts the drawbridge. Its chain runs along the ceiling to
    // the wall above the street door.
    void Windlass(int K)
    {
        const double S=Way(K);
        const FBay F(V(1280,S*1090.,LowZ),0.);
        const int Id=Prop(GateFloor[K][0],150);
        Bulk(Id,F,V(-90,-42,-6),V(90,42,104));
        if(!Ornate)return;
        const V Axle=V::ForwardVector;
        for(double T:{-1.,1.})
        {
            for(double Y:{-36.,36.})Spar(Id,F.At(V(T*78.,Y,4)),F.At(V(T*78.,Y*.12,102)),6,7,PineDark,V::ForwardVector);
            Dress(Id,F,V(T*70.,-42,0),V(T*88.,42,11),PineMid);
            // Turned handles in an iron hub, and a cheek that keeps the chain on the drum.
            Spun(Id,F.At(V(T*88.,0,74)),Axle*T,10,{{0.,9.5,Iron},{7.,9.5,Iron},{7.,9.5,Iron},{10.,6.,Iron},{11.5,0.,Iron}});
            for(int N=0;N<4;++N)
            {
                const double A=N*Pi*.5+.4;
                Spun(Id,F.At(V(T*92.,0,74)),V(0,cos(A),sin(A)),6,{{6.,2.3,Honey},{23.,2.3,Honey},{26.,3.7,Honey},{34.,3.3,Honey},{38.,0.,Honey}});
            }
            Spun(Id,F.At(V(T*59.,0,74)),Axle*T,16,{{0.,20.,Iron},{0.,31.,Iron},{0.,31.,Iron},{3.,32.,Iron},{5.,31.,Iron},{5.,31.,Iron},{6.,7.,Iron}});
        }
        Rod(Id,F.At(V(-97,0,74)),F.At(V(97,0,74)),6,Iron,8);
        Rod(Id,F.At(V(-62,0,74)),F.At(V(62,0,74)),22,PineLight,16);
        Ratchet(Id,F.At(V(66,0,74)),Axle,21.,4.,14,Bronze);
        // The chain lies round the drum in one long coil, climbs to a sheave under the
        // ceiling and runs along to the wall.
        constexpr int Turns=6,Cuts=10;
        TArray<FKnot,TInlineAllocator<Turns*Cuts+1>> Coil;
        for(int J=0;J<=Turns*Cuts;++J)
        {
            const double A=J*2.*Pi/Cuts;
            Coil.Add({F.At(V(-53.+106.*J/(Turns*Cuts),cos(A)*24.6,74.+sin(A)*24.6)),3.4});
        }
        Tube(Id,Coil,4,[](int,const V&){return Iron;});
        const V Block=F.At(V(40,0,306));
        Chain(Id,F.At(V(40,S*25.,76)),Block+V(0,S*12.,0),17.);
        Spun(Id,Block,Axle,14,{{-7.,0.,Bronze},{-7.,13.4,Bronze},{-7.,13.4,Bronze},{-5.,15.,Bronze},{0.,11.4,Bronze},{5.,15.,Bronze},{7.,13.4,Bronze},{7.,13.4,Bronze},{7.,0.,Bronze}});
        for(double T:{-1.,1.})Dress(Id,F,V(40.+T*7.6,-2.6,301),V(40.+T*10.,2.6,336),Iron);
        Chain(Id,Block+Lift(11.),V(1345,S*524.,LowZ+300.),17.);
    }
    // A flat gear with raked teeth, for a pawl to catch. Out points out of its face.
    void Ratchet(int Id,V Heart,V Out,double R,double Deep,int Teeth,const Paint& Tone)
    {
        if(!Ornate)return;
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Out);
        // Two points to a tooth. The first stands out, the next lies at its foot.
        auto Rim=[&](int K,double Rise){return Heart+Pose.RotateVector(Compass((K+K%2*.92)*Pi/Teeth)*(K%2?.8*R:R))+Out*Rise;};
        auto& Mesh=Kit.Art(Id);
        const V Shown=Kit.Turn().RotateVector(Out);
        const int Eye=Mesh.P.Num(),Points=2*Teeth;
        Mesh.Vertex(Kit.At(Heart+Out*Deep),Shown,Tone);
        for(int K=0;K<Points;++K)
        {
            Mesh.Vertex(Kit.At(Rim(K,Deep)),Shown,Tone);
            Mesh.Tri(Eye,Eye+1+(K+1)%Points,Eye+1+K);
        }
        for(int K=0;K<Points;++K)Mesh.Quad(Kit.At(Rim(K,0.)),Kit.At(Rim(K+1,0.)),Kit.At(Rim(K+1,Deep)),Kit.At(Rim(K,Deep)),Tone);
    }
    // A two-edged axe hung upright on a wall, seen from the front. Its cheeks are forged thin
    // towards the edge, and the edge itself is ground bright.
    void Axe(int Id,const FBay& F,double Y)
    {
        if(!Ornate)return;
        Rod(Id,F.At(V(9,Y,68)),F.At(V(9,Y,240)),2.4,PineLight,7);
        const V Foot=F.At(V(9,Y,0));
        const Paint Steel=Mix(Iron,Rime,.85);
        Spun(Id,Foot,V::UpVector,8,{{196.,2.5,Iron},{198.6,4.,Iron},{221.4,4.,Iron},{224.,2.5,Iron}});
        Spun(Id,Foot,V::UpVector,8,{{236.,2.4,Steel},{238.4,3.6,Steel},{242.,2.9,Steel},{255.,0.,Steel}});
        // Five places along the edge, how far out and how high.
        static constexpr double Edge[][2]={{19.4,183.},{24.,194.},{25.2,208.},{24.6,222.},{21.8,235.}};
        for(double S:{-1.,1.})
        {
            // From the socket at 0 to the edge at 1. The outline sweeps up and down late, which
            // leaves a hollow above and below the socket.
            auto Blade=[&](double T,int I)
            {
                return F.At(V(9.+2.4*FMath::Pow(1.-T,.7),Y+S*FMath::Lerp(3.,Edge[I][0],T),FMath::Lerp(200.+5.*I,Edge[I][1],FMath::Pow(T,1.4))));
            };
            Sheet(Kit.Art(Id),2,4,F.Out(),[&](int J,int I){return Blade(.4*J,I);},[](int J,int){return Mix(Iron,Rime,.14*J);});
            Sheet(Kit.Art(Id),1,4,F.Out(),[&](int J,int I){return Blade(J?1.:.8,I);},[&](int J,int){return J?Steel:Mix(Iron,Rime,.55);});
        }
    }
    // A bench with shields and axes hung on the wall above it.
    void Racks(const FBay& F,double Half)
    {
        const int Id=Prop(INDEX_NONE,110);
        Bulk(Id,F,V(0,-Half,-6),V(54,Half,64));
        if(!Ornate)return;
        Dress(Id,F,V(-1,-Half,57),V(56,Half,64),Honey);
        Dress(Id,F,V(6,12.-Half,20),V(46,Half-12.,27),PineMid);
        for(double T:{-1.,0.,1.})Dress(Id,F,V(4,T*(Half-14.)-6.,0),V(50,T*(Half-14.)+6.,57),PineDark);
        for(double Z:{112.,212.})Dress(Id,F,V(0,-Half,Z-5.),V(5,Half,Z+5.),PineDark);
        const int Count=FMath::Max(3,FMath::RoundToInt32(Half/27.));
        for(int K=0;K<Count;++K)
        {
            const double Y=Half*((2.*K+1.)/Count-1.);
            if(K%2)
            {
                const V Boss=F.At(V(5,Y,162));
                const Paint& Field=K%4==1?Crimson:Cobalt;
                // Domed boards in an iron rim, with a bronze boss in the middle.
                Spun(Id,Boss,F.Out(),18,{{0.,0.,PineDark},{0.,26.,PineDark},{0.,26.,Iron},{3.,26.4,Iron},{4.6,24.6,Iron},{4.4,22.,Iron},
                    {4.4,22.,Field},{6.6,13.,Field},{7.4,6.5,Field},{7.4,6.5,Bronze},{9.6,6.,Bronze},{12.4,3.6,Bronze},{13.2,0.,Bronze}});
                for(double T:{0.,1.,2.,3.})
                {
                    // Four bone darts lie round the boss.
                    const V Dart(0,sin(T*Pi*.5),cos(T*Pi*.5)),Side(0,Dart.Z,-Dart.Y);
                    auto Spot=[&](double Out,double Along,double Off){return F.At(V(5+Out,Y,162)+Dart*Along+Side*Off);};
                    Shard(Id,Spot(7.9,7.,-4.),Spot(6.,20.,0.),Spot(9.2,8.,0.),F.Out(),Bone);
                    Shard(Id,Spot(7.9,7.,4.),Spot(6.,20.,0.),Spot(9.2,8.,0.),F.Out(),BoneShade);
                }
                continue;
            }
            Axe(Id,F,Y);
        }
        Clutter(Id,FBay(F.At(V(28,0,0)),F.Turn*FQuat(V::UpVector,Pi*.5)),Half*.6,18.,64.);
    }
    void Anvil(V Foot)
    {
        const int Id=Prop(INDEX_NONE,130);
        Kit.Block(Id,Foot+Lift(39.),V(32,30,45));
        if(!Ornate)return;
        const FBay F(Foot,.5);
        // The block tapers, and both of its hoops follow it.
        Turned(Id,Foot,0.,46.,32.,28.,PineMid,18);
        Turned(Id,Foot,46.,46.,28.,0.,Honey,18);
        for(double Z:{10.,37.})
        {
            const double Girth=32.-Z*4./46.;
            Spun(Id,Foot,V::UpVector,18,{{Z-3.2,Girth-.1,Iron},{Z,Girth+1.3,Iron},{Z+3.2,Girth-.7,Iron}});
        }
        Dress(Id,F,V(-18,-12,46),V(18,12,54),Iron);
        Dress(Id,F,V(-11,-7,54),V(11,7,68),Iron);
        Dress(Id,F,V(-24,-11,68),V(18,11,84),Iron);
        const FKnot Beak[]={{F.At(V(16,0,76)),8.2},{F.At(V(24,0,76.6)),7.4},{F.At(V(31,0,78)),5.4},{F.At(V(37,0,80)),2.8},{F.At(V(40.5,0,81.5)),0.}};
        Tube(Id,Beak,10,[](int,const V&){return Iron;});
        Dress(Id,F,V(-30,-2.4,84),V(14,2.4,86.4),Ember);
    }
    // Filled sacks heaped two deep against a wall.
    void Sacks(const FBay& F,double Half,double Tall)
    {
        const int Id=Prop();
        Bulk(Id,F,V(0,-Half,-6),V(60,Half,Tall));
        if(!Ornate)return;
        const int Count=FMath::RoundToInt32(Half/21.);
        for(int J=0;J<2;++J)for(int K=0;K<Count-J;++K)
        {
            const double Y=Half*((2.*K+1.+J)/Count-1.)+Frost.FRandRange(-3.f,3.f);
            const V Foot=F.At(V(J?25.:31.,Y,Tall*(J?.41:0.)));
            Sack(Id,Foot,F.Turn,FVector2D(J?24.:30.,1.04*Half/Count),.62*Tall+7.,Mix(Linen,Leather,.15+.4*Frost.FRand()));
        }
    }
    // Split logs, end on, between two stakes.
    void Firewood(const FBay& F,double Half,double Tall)
    {
        const int Id=Prop(INDEX_NONE,100);
        Bulk(Id,F,V(0,-Half,-6),V(56,Half,Tall));
        if(!Ornate)return;
        const int Rows=FMath::RoundToInt32(Tall/24.),Count=FMath::RoundToInt32(Half/12.5);
        for(int J=0;J<Rows;++J)for(int K=0;K<Count-J%2;++K)
        {
            // The bark, and the pale cut that faces the room. The other end is at the wall.
            const V Butt=F.At(V(2,Half*((2.*K+1.+J%2)/Count-1.),(J+.5)*Tall/Rows));
            const double Long=Frost.FRandRange(48.f,56.f);
            const Paint& Bark=(J+K)%3?PineMid:PineLight;
            Turned(Id,Butt,0.,Long,12.2,12.2,Bark,10,F.Out());
            Turned(Id,Butt,Long,Long,12.2,0.,Mix(Bark,Honey,.5),10,F.Out());
        }
        for(double S:{-1.,1.})Dress(Id,F,V(20,S*Half,0),V(32,S*(Half+7.),Tall+12.),PineDark);
    }
    // Bars from the vault, three layers of two rows.
    void Ingots(const FBay& F,double Half)
    {
        const int Id=Prop(INDEX_NONE,140);
        Bulk(Id,F,V(0,-Half,-6),V(76,Half,84));
        if(!Ornate)return;
        Dress(Id,F,V(0,-Half,0),V(76,Half,9),PineDark);
        const int Count=FMath::RoundToInt32(Half/17.);
        for(int J=0;J<3;++J)for(int N=0;N<2;++N)for(int K=0;K<Count;++K)
        {
            const double Y=Half*((2.*K+1.)/Count-1.),Low=9.+J*25.,X=2.+N*37.;
            Dress(Id,F,V(X+J,Y-15.,Low),V(X+35.-J,Y+15.,Low+23.5),(K+N+J)%5==0?Rime:J==1?Bronze:Gold);
        }
    }

    void Furnish()
    {
        // Guardrooms, winch rooms and lookouts.
        Bunk(FBay(V(1652,1138,0),-Pi*.5));
        Brazier(V(1690,600,0));
        Table(INDEX_NONE,FBay(V(1480,-1085,0),0.),90.,38.);
        const int Kegs=Prop();
        Barrel(Kegs,V(1722,-572,0),26.,84.,false);
        Barrel(Kegs,V(1662,-566,0),25.,76.,false);
        for(int K=0;K<2;++K)
        {
            Windlass(K);
            const int Stores=Prop(Lookout[K][1]);
            Crate(Stores,FBay(V(1552,Way(K)*1132.,HighZ),0.),43.,82.,false);
            Barrel(Stores,V(1628,Way(K)*1140.,HighZ),25.,84.,false);
        }

        // The vault and the armoury.
        Ingots(FBay(V(-450,1356,0),-Pi*.5),136.);
        Shelf(INDEX_NONE,FBay(V(-330,743,0),Pi*.5),130.,124.,3);
        Racks(FBay(V(430,743,0),Pi*.5),160.);
        Racks(FBay(V(842,1357,0),-Pi*.5),84.);
        Anvil(V(850,1172,0));

        // The arcade, the pay cabin and the covered gallery.
        Sacks(FBay(V(-160,-1207,0),Pi*.5),126.,74.);
        const int Casks=Prop();
        Barrel(Casks,V(-692,-1172,0),29.,92.,false);
        Barrel(Casks,V(-630,-1174,0),27.,82.,false);
        Firewood(FBay(V(450,-1207,0),Pi*.5),128.,120.);
        const FBay Pay(V(915,-770,0),0.);
        const int Desk=Prop();
        Bulk(Desk,Pay,V(-116,-26,-6),V(116,27,96));
        if(Ornate)
        {
            Dress(Desk,Pay,V(-114,-22,0),V(114,24,88),PineMid);
            Dress(Desk,Pay,V(-118,-28,88),V(118,28,96),Honey);
            for(double T:{-.66,0.,.66})Dress(Desk,Pay,V(T*114.-30.,-25,14),V(T*114.+30.,-21,78),PineLight);
            Clutter(Desk,Pay,108.,20.,96.);
        }
        Shelf(INDEX_NONE,FBay(V(1026,-1207,0),Pi*.5),64.,206.,4);
        Table(Gallery[3],FBay(V(455,-1045,LowZ),0.),96.,38.);

        // The stone terrace. Cover on either side of the way to the flights.
        const int Load=Prop(Terrace[1]);
        Crate(Load,FBay(V(-420,836,LowZ),.12),50.,104.,true);
        Barrel(Load,V(-330,806,LowZ),27.,84.,true);
        const int Tuns=Prop(Terrace[4]);
        Barrel(Tuns,V(884,1318,LowZ),28.,92.,true);
        Barrel(Tuns,V(948,1328,LowZ),26.,80.,true);

        // The counting floor.
        const FBay Bench(V(-1190,-465,0),0.);
        const int Counter=Prop(INDEX_NONE,150);
        Mass(Counter,Bench,V(-150,-35,-6),V(150,35,98),PineDark);
        if(Ornate)
        {
            for(double S:{-1.,1.})
            {
                const FBay Skin(Bench.At(V(0,S*35.,0)),S*Pi*.5);
                Planks(Counter,Skin,-150.,150.,8.,90.,PineMid,PineLight,30.);
                for(double T:{-100.,0.,100.})
                {
                    Pillow(Counter,Skin,1.2,T-42.,T+42.,15.,85.,1.4,4.,PineDark);
                    Inlay(Counter,Skin,T,50.,19.,Bronze);
                }
                for(double Z:{10.,89.})Pillow(Counter,Skin,.7,-149.,149.,Z-3.,Z+3.,2.5,1.4,Honey);
            }
            Dress(Counter,Bench,V(-157,-42,98),V(157,42,106),Honey);
            Dress(Counter,Bench,V(-55,-30,106),V(55,30,107.6),PineMid);
            for(double S:{-1.,1.})
            {
                Dress(Counter,Bench,V(-56,S*29.,106.6),V(56,S*31.,110.),Bronze);
                Dress(Counter,Bench,V(S*54.,-29.,106.6),V(S*56.,29.,109.6),Copper);
            }
            Dress(Counter,Bench,V(-54,-1,107),V(54,1,110.6),Bronze);
            Clutter(Counter,Bench,142.,30.,106.,true);
            Clutter(Counter,FBay(Bench.Base,Pi),130.,30.,106.,true);
        }
        Scales();
        Shelf(INDEX_NONE,FBay(V(-1075,-997,0),Pi*.5),108.,126.,3);
        Shelf(INDEX_NONE,FBay(V(-1405,997,0),-Pi*.5),146.,126.,3);
        const int Safe=Prop(INDEX_NONE,140);
        Strongbox(Safe,FBay(V(-1907,-240,0),0.),56.,66.,84.);
        Strongbox(Safe,FBay(V(-1907,-368,0),0.),58.,62.,70.);
        Brazier(V(-956,250,0));
        Brazier(V(-956,-250,0));
        Shelf(Loft[1][2],FBay(V(-1156,997,LowZ),-Pi*.5),52.,214.,4);
        Table(Loft[0][2],FBay(V(-1112,-800,LowZ),0.),60.,34.);

        // Cover on the two high terraces.
        Crate(Prop(Leads[0][2]),FBay(V(-1118,-640,HighZ),-.1),46.,92.,true);
        Crate(Prop(Leads[1][1]),FBay(V(-1392,926,HighZ),.14),54.,112.,true);
        const int Butts=Prop(Leads[1][0]);
        Barrel(Butts,V(-1900,646,HighZ),28.,90.,true);
        Barrel(Butts,V(-1838,642,HighZ),26.,78.,true);
    }
    // A bronze balance as tall as the clerk, on its own stone.
    void Scales()
    {
        const V Foot(-1030,190,0);
        const int Id=Prop(INDEX_NONE,130);
        Mass(Id,Foot+V(-46,-46,-6),Foot+V(46,46,56),Joint);
        if(!Ornate)return;
        Dress(Id,Plan,Foot+V(-51,-51,48),Foot+V(51,51,59),Quoin);
        // A stone die beneath the balance, and a chased bronze standard.
        const V Up=V::UpVector;
        for(int N=0;N<4;++N)
        {
            const FBay FaceBay(Foot+Compass(N*Pi*.5)*46.,N*Pi*.5);
            Pillow(Id,FaceBay,-.25,-41.,41.,4.,44.,2.,3.,Glacier[2]);
            Pillow(Id,FaceBay,1.,-32.,32.,9.,39.,1.7,3.,Footing);
            Flake(Id,FaceBay.At(V(2.5,0,24)),FaceBay.Out(),13.,3.,Bone,Bronze,.39);
        }
        Spun(Id,Foot,Up,24,{{58.,20.,Iron},{60.,22.,Copper},{63.,21.,Bronze},{64.,17.,Gold},
            {65.,14.,Copper},{69.,10.,Bronze},{72.,8.,Bronze},{76.,9.,Gold},{82.,6.,Copper},{146.,4.8,Bronze},
            {149.,7.,Gold},{152.,7.,Bronze},{155.,4.7,Copper},{190.,4.2,Bronze},{197.,5.,Gold},{204.,4.,Copper},
            {206.,7.,Gold},{209.,8.,Cobalt},{215.,7.,Ice},{225.,0.,Ice}});
        for(double S:{-1.,1.})
            Spun(Id,Foot+Lift(196.),V::ForwardVector*S,16,{{0.,8.,Copper},{6.,8.,Bronze},{7.,6.,Gold},{7.,4.6,Iron},{9.,3.,Bronze},{9.6,0.,Gold}});
        const V Arm(0,41,8);
        for(double S:{-1.,1.})
        {
            const V End=Foot+Lift(194.)+Arm*S,Pan=End-Lift(78.);
            // The beam thins out from the middle and ends in a knob over the chains.
            const FKnot Beam[]={{Foot+Lift(196.),4.8},{Foot+Lift(196.)+Arm*(.4*S),3.3},{Foot+Lift(196.)+Arm*(.88*S),2.2},{Foot+Lift(196.)+Arm*S,3.3},{Foot+Lift(196.)+Arm*(1.09*S),0.}};
            Tube(Id,Beam,14,[](int,const V& D){return Mix(Bronze,Gold,.4+.4*D.Z);});
            for(int N=0;N<3;++N)
            {
                const V Anchor=Pan+Compass(N*2.*Pi/3.)*15.6+Lift(.6);
                Rod(Id,End,Anchor,.82,Bronze,8);
                Ball(Id,Anchor,V(1.6,1.6,1.8),Gold,8);
            }
            // The loaded pan sits lower. A single calibrated weight hangs
            // opposite the stacks of freshly struck guild coins.
            Spun(Id,Pan,Up,32,{{-7.4,0.,Copper},{-6.8,9.,Copper},{-4.,13.,Bronze},{0.,16.,Bronze},
                {1.2,16.6,Gold},{1.8,16.,Gold},{1.2,15.,Bronze},{-4.8,11.,Copper},{-5.6,9.6,Bronze},{-5.6,0.,Bronze}});
            if(S>0.)
                Spun(Id,Pan,Up,20,{{-5.6,7.,Iron},{-4.,8.,Iron},{-1.,8.,Joint},{.5,7.,Iron},
                    {8.,5.,Iron},{9.,2.6,Bronze},{11.,2.6,Copper},{12.,4.,Bronze},{14.,3.,Gold},{14.6,0.,Gold}});
            else for(int N=0;N<3;++N)
                Coins(Id,Pan+Compass(N*2.*Pi/3.+.72)*5.4-Lift(5.6),4.,7.+5.*N,Mix(Bronze,Gold,.78));
        }
    }

    // ---- Yard -----------------------------------------------------------
    // Waist-high boards on sharpened stakes, half buried by the weather.
    void Barricade(double X,double Y,double Angle)
    {
        const FBay F(V(X,Y,0),Angle);
        const int Id=Prop(INDEX_NONE,120);
        Mass(Id,F,V(-12,-112,-24),V(12,112,106),PineDark);
        if(!Ornate)return;
        const FBay Front(F.At(V(12,0,0)),F.Turn),Back=Front.Behind(24.);
        for(const FBay* Skin:{&Front,&Back})
        {
            for(int K=0;K<4;++K)Pillow(Id,*Skin,0.,-112.,112.,2.+K*26.,26.+K*26.,3.,3.,K%2?PineMid:PineLight);
            for(double T:{-80.,0.,80.})Dress(Id,*Skin,V(2,T-7.,0),V(9,T+7.,104),PineDark);
            Drift(Id,Skin->At(V(16,-112,-4)),Skin->At(V(16,112,-4)),34,32,ESnow::Bank);
        }
        for(double T:{-102.,-51.,0.,51.,102.})
        {
            // Sharpened with an axe, in six flat cuts to a point a little off the middle.
            const V Stake=F.At(V(0,T,100)),Tip=Stake+Lift(30.)+Compass(2.*Pi*Stray(Stake,1))*2.6;
            for(int K=0;K<6;++K)
            {
                const V A=Compass(K*Pi/3.),B=Compass((K+1)*Pi/3.);
                Shard(Id,Stake+A*9.,Stake+B*9.,Tip,A+B,PineLight);
            }
        }
        Drift(Id,F.At(V(0,-108,104)),F.At(V(0,108,104)),15,13);
        const Paint& Field=Y>0.?Crimson:Cobalt;
        Spun(Id,Front.At(V(8,0,58)),Front.Out(),20,{{0.,30.,Iron},{3.4,30.4,Iron},{5.2,28.4,Iron},{4.8,26.,Iron},{4.8,26.,Field},{6.2,14.,Field},{6.6,0.,Field}});
        Flake(Id,Front.At(V(14.7,0,58)),Front.Out(),23.,3.,Bone,Mix(Bone,BoneShade,.6));
    }
    // The first Frosthorn, or so they say. It marks the middle of the court.
    void Trophy()
    {
        const V Heart(250,0,0);
        const int Id=Panel(Part::Masonry);
        Mass(Id,Heart+V(-84,-84,-30),Heart+V(84,84,44),Joint);
        Mass(Id,Heart+V(-46,-46,44),Heart+V(46,46,150),Joint);
        if(!Ornate)return;
        for(int N=0;N<4;++N)
        {
            const double A=N*Pi*.5;
            const FBay Step(Heart+Compass(A)*84.,A),Core(Heart+Compass(A)*46.,A);
            Courses(Id,Step,-84.,84.,0.,43.,21.);
            Courses(Id,Core,-46.,46.,44.,140.,32.);
            Drift(Id,Step.At(V(10,-86,-4)),Step.At(V(10,86,-4)),30,22,ESnow::Bank);
            Drift(Id,Step.At(V(-19,-78,43)),Step.At(V(-19,78,43)),18,13);
            Lozenge(Id,Core,V(6,0,96),20,30,Bronze);
            Lozenge(Id,Core,V(6.6,0,96),11,18,Gold);
        }
        Dress(Id,Plan,Heart+V(-54,-54,138),Heart+V(54,54,152),Quoin);
        Cushion(Id,Plan,Heart+V(-50,-50,152),Heart+V(50,50,168));
        for(double S:{-1.,1.})
            Tusk(Id,17.,1.5,23,10,[&](double T)
            {
                return Heart+V(12.*sin(3.*T),S*(14.+150.*sin(2.15*T)),150.+40.*T+236.*T*T);
            },.03);
        // An ice star hangs in a bronze ring between the horns, on a turned stem.
        const V Star=Heart+Lift(272.);
        Spun(Id,Heart+Lift(150.),V::UpVector,10,{{0.,7.,Bronze},{16.,6.,Bronze},{23.,3.4,Bronze},{34.,3.,Bronze},{39.,5.8,Bronze},{44.,3.,Bronze},{72.,2.6,Bronze}});
        Kit.Art(Id).Hoop(Kit.At(Star),52.,3.6,Bronze,32,6,Kit.Turn(FQuat(V::RightVector,Pi*.5)));
        Flake(Id,Star,V::ForwardVector,50.,9.,Mix(Ice,Snow,.4),Ice,.3,true);
    }
    // A coin sledge, loaded and roped, waiting for a team.
    void Sledge()
    {
        const FBay F(V(-330,330,0),.5);
        const int Id=Prop(INDEX_NONE,130);
        Bulk(Id,F,V(-118,-50,-8),V(118,50,92));
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            Spar(Id,F.At(V(-118,S*42.,5)),F.At(V(94,S*42.,5)),4,5,Iron);
            // The runner curls up in front and ends in a bronze knob.
            FKnot Curl[13];
            for(int J=0;J<11;++J)
            {
                const double T=.29*J;
                Curl[J]={F.At(V(92.+34.*sin(T),S*42.,5.+34.*(1.-cos(T)))),5.2-.22*J};
            }
            Curl[11]={F.At(V(96.,S*42.,72.4)),5.6};
            Curl[12]={F.At(V(89.,S*42.,72.)),0.};
            Tube(Id,Curl,6,[](int J,const V&){return Mix(Iron,Bronze,FMath::Min(1.,.14*J));});
            for(double X:{-90.,-20.,50.})Dress(Id,F,V(X-4.,S*38.,9),V(X+4.,S*46.,36),PineDark);
            Dress(Id,F,V(-112,S*36.,34),V(100,S*48.,42),PineDark);
        }
        for(int K=0;K<6;++K)Dress(Id,F,V(-110.+K*35.,-48,42),V(-79.+K*35.,48,47),K%2?PineMid:PineLight);
        Dress(Id,F,V(-104,-41,47),V(-28,41,92),PineLight);
        for(double X:{-92.,-40.})Dress(Id,F,V(X-5.,-43,47),V(X+5.,43,94),Iron);
        Cushion(Id,F,V(-107,-44,92),V(-25,44,106));
        // Five sacks lie on their sides. The last number is where a neck points, out over the
        // edge of the load, and the feet are together in the middle.
        static constexpr double Load[][4]={{4.,-22.,63.,-1.57},{4.,22.,63.,1.57},{46.,-18.,62.,-.4},{50.,22.,61.,.35},{26.,0.,84.,2.7}};
        for(const auto& Bag:Load)
        {
            const FQuat Pose=F.Turn*FQuat(V::UpVector,Bag[3])*FQuat(V::RightVector,Pi*.5);
            Sack(Id,F.At(V(Bag[0],Bag[1],Bag[2]))-Pose.GetAxisZ()*23.,Pose,FVector2D(16.,23.),54.,Mix(Linen,Leather,.2+.3*Frost.FRand()));
        }
        for(double X:{0.,48.})for(double S:{-1.,1.})Rod(Id,F.At(V(X,S*48.,46)),F.At(V(X+12.,0,99)),1.7,Honey,5);
        Drift(Id,F.At(V(-124,58,-4)),F.At(V(70,58,-4)),22,24,ESnow::Mound);
    }
    // Two steps of stacked trunks. From the upper one it is a short jump through
    // the gap in the gallery's outer rail, and an easy drop on the way out.
    void Trunks()
    {
        const int Id=Prop(INDEX_NONE,160);
        Bulk(Id,Plan,V(400,-1350,-20),V(580,-1264,238));
        Bulk(Id,Plan,V(400,-1438,-20),V(580,-1350,118));
        if(!Ornate)return;
        for(int Tier=0;Tier<2;++Tier)
        {
            const int Rows=Tier?6:3;
            const double Top=Tier?238.:118.,Rear=Tier?-1350.:-1438.,R=Top/Rows*.5;
            for(int J=0;J<Rows;++J)for(int K=0;K<2;++K)
            {
                const double Y=Rear+(K+.5)*44.,Z=(2*J+1)*R,Out=Frost.FRandRange(0.f,16.f);
                Rod(Id,V(392.-Out,Y,Z),V(588.+Out,Y,Z),21.,J%2?PineMid:PineDark,12);
                Rod(Id,V(391.-Out,Y,Z),V(589.+Out,Y,Z),16.5,Honey,12);
            }
            for(double X:{424.,556.})Dress(Id,Plan,V(X-6.,Rear-10.,0),V(X+6.,Rear,Top+(Tier?-4.:10.)),PineLight);
        }
        Powder(Id,V(490,-1394,118),70.,34.,PineMid);
        Powder(Id,V(500,-1306,238),64.,32.,PineMid);
    }
    void Yard()
    {
        Barricade(2390.,-600.,.16);
        Barricade(2390.,600.,-.16);
        Barricade(2090.,-1010.,.5);
        Barricade(2130.,980.,-.45);
        Brazier(V(1950,-330,0));
        Brazier(V(1950,330,0));
        Trophy();
        Sledge();
        const int Freight=Prop(INDEX_NONE,100);
        Crate(Freight,FBay(V(990,588,0),0.),48.,108.,true);
        Crate(Freight,FBay(V(1010,500,0),.2),32.,60.,true);
        Trunks();
    }

    // ---- Rooms ----------------------------------------------------------
    // Ten sockets, six of them on a floor. Every one has a way in on foot from
    // open ground, and the harder ones have two. No two chests share a column,
    // so a room that falls never lands on the one below.
    void Sockets()
    {
        // Behind the counter, at the back of the hall.
        Kit.Chest(V(-1860,-760,0),0.,INDEX_NONE,TEXT("Counting hall"));
        Kit.Walk({V(3100,0,0),V(900,0,0),V(560,-280,0),V(-60,-280,0),V(-420,0,0),V(-1010,0,0),V(-1100,-290,0),
            V(-1415,-330,0),V(-1480,-760,0),V(-1718,-760,0)});

        // The ledger gallery, by the indoor flight or straight up the back.
        Kit.Chest(V(-1300,-950,LowZ),Pi*.5,Loft[0][1],TEXT("Counting hall"));
        Kit.Walk({V(-2800,600,0),V(-1930,600,0),V(-1780,600,0),V(-1700,800,0),V(-1010,800,0),V(-954,560,0),V(-954,430,0),
            V(-1060,430,0),V(-1630,430,LowZ),V(-1770,430,LowZ),V(-1770,-808,LowZ),V(-1300,-808,LowZ)});
        Kit.Walk({V(-2060,-2300,0),V(-2060,-700,0),V(-2060,-130,LowZ),V(-2060,0,LowZ),V(-1930,0,LowZ),V(-1770,0,LowZ),
            V(-1770,-808,LowZ),V(-1300,-808,LowZ)});

        // The vault, off the passage through the stone wing.
        Kit.Chest(V(-755,1050,0),0.,INDEX_NONE,TEXT("Stone wing"));
        Kit.Walk({V(20,2700,0),V(20,1050,0),V(-613,1050,0)});

        // The armoury, through the +Y guardroom.
        Kit.Chest(V(560,1296,0),-Pi*.5,INDEX_NONE,TEXT("Stone wing"));
        Kit.Walk({V(3100,0,0),V(1460,0,0),V(1460,700,0),V(1400,900,0),V(1000,900,0),V(700,960,0),V(560,1010,0),V(560,1154,0)});

        // The -Y guardroom, from the open side through the arcade and the cabin.
        Kit.Chest(V(1700,-720,0),Pi,INDEX_NONE,TEXT("South tower"));
        Kit.Walk({V(170,-2600,0),V(170,-970,0),V(640,-970,0),V(880,-930,0),V(1130,-900,0),V(1300,-900,0),V(1400,-720,0),V(1558,-720,0)});

        // The two winch rooms. The far one can also be reached over the bridge.
        Kit.Chest(V(1700,-980,LowZ),Pi,GateFloor[0][1],TEXT("South tower"));
        Kit.Walk({V(3100,0,0),V(1000,0,0),V(880,-420,0),V(860,-590,0),V(750,-590,0),V(180,-590,LowZ),V(70,-590,LowZ),
            V(70,-900,LowZ),V(1300,-900,LowZ),V(1400,-980,LowZ),V(1558,-980,LowZ)});
        Kit.Chest(V(1700,980,LowZ),Pi,GateFloor[1][1],TEXT("North tower"));
        Kit.Walk({V(3100,0,0),V(900,0,0),V(760,330,0),V(720,590,0),V(600,590,0),V(30,590,LowZ),V(-80,590,LowZ),
            V(-80,900,LowZ),V(1300,900,LowZ),V(1400,980,LowZ),V(1558,980,LowZ)});
        Kit.Walk({V(3100,0,0),V(1000,0,0),V(880,-420,0),V(860,-590,0),V(750,-590,0),V(180,-590,LowZ),V(70,-590,LowZ),
            V(70,-900,LowZ),V(1300,-900,LowZ),V(1460,-760,LowZ),V(1460,700,LowZ),V(1460,980,LowZ),V(1558,980,LowZ)});

        // The lookouts, up the outer flight, and across the high bridge. This
        // walk shares a stretch of the terrace with the others, so that a rival
        // can change from one to the next up there.
        Kit.Chest(V(1760,830,HighZ),Pi,Lookout[1][1],TEXT("North tower"));
        Kit.Walk({V(2200,2200,0),V(1200,1505,0),V(960,1505,0),V(390,1505,LowZ),V(280,1505,LowZ),V(240,900,LowZ),V(320,900,LowZ),
            V(400,1100,LowZ),V(490,1100,LowZ),V(1060,1100,HighZ),V(1180,1100,HighZ),V(1300,830,HighZ),V(1618,830,HighZ)});
        Kit.Chest(V(1760,-830,HighZ),Pi,Lookout[0][1],TEXT("South tower"));
        Kit.Walk({V(3100,0,0),V(900,0,0),V(760,330,0),V(720,590,0),V(600,590,0),V(30,590,LowZ),V(-80,590,LowZ),
            V(-80,900,LowZ),V(280,900,LowZ),V(400,1100,LowZ),V(490,1100,LowZ),V(1060,1100,HighZ),V(1180,1100,HighZ),
            V(1185,640,HighZ),V(1185,-640,HighZ),V(1300,-830,HighZ),V(1618,-830,HighZ)});

        // The -Y hall terrace, up through either wing and along the high balcony.
        Kit.Chest(V(-1880,-900,HighZ),0.,Leads[0][0],TEXT("Counting hall"));
        Kit.Walk({V(-450,-2600,0),V(-450,-930,0),V(-250,-300,0),V(700,-300,0),V(880,-420,0),V(860,-590,0),V(750,-590,0),
            V(180,-590,LowZ),V(70,-590,LowZ),V(70,-1132,LowZ),V(-30,-1132,LowZ),V(-600,-1132,HighZ),V(-725,-1132,HighZ),
            V(-725,-900,HighZ),V(-1738,-900,HighZ)});
        Kit.Walk({V(3100,0,0),V(900,0,0),V(760,330,0),V(720,590,0),V(600,590,0),V(30,590,LowZ),V(-80,590,LowZ),
            V(-80,900,LowZ),V(80,1100,LowZ),V(80,1262,LowZ),V(-30,1262,LowZ),V(-600,1262,HighZ),V(-725,1262,HighZ),
            V(-725,-900,HighZ),V(-1738,-900,HighZ)});
    }

    // Supports first, then whatever rests on them.
    void Assemble()
    {
        Towers();
        Bridges();
        NorthWing();
        SouthWing();
        InHall=true;
        HallGround();
        HallUpper();
        Gables();
        HallRoof();
        Balconies();
        Hearth();
        InHall=false;
        Furnish();
        Yard();
        Sockets();
    }
};
}

void Frosthorn(FNightLandscape& Site,FVector Origin,double Yaw)
{
#if !UE_BUILD_SHIPPING
    const auto& Panels=Site.Architecture.Panels;
    const int FirstPanel=Panels.Num(),FirstBlock=Site.Obstacles.Num();
#endif
    FrosthornArt::FFrosthorn(Site,Origin,Yaw).Assemble();
#if !UE_BUILD_SHIPPING
    // The real cost of the place, for whoever sets its budget.
    int64 Triangles=0,Points=0;
    int Draws=0;
    for(int Id=FirstPanel;Id<Panels.Num();++Id)
        for(const Reef::FReefMesh* Mesh:{Panels[Id].Paint.Get(),Panels[Id].Cloth.Get()})
        {
            if(!Mesh || Mesh->P.IsEmpty())continue;
            Triangles+=Mesh->I.Num()/3;
            Points+=Mesh->P.Num();
            ++Draws;
        }
    UE_LOG(LogTemp,Display,TEXT("Frosthorn. %d panels, %d blocks, %d draws, %lld triangles, %lld points."),
        Panels.Num()-FirstPanel,Site.Obstacles.Num()-FirstBlock,Draws,Triangles,Points);
#endif
}
}
