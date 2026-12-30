#include "NightNocturne.h"
#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// Plan, in local centimetres. The path arrives from +X. The house is a crescent
// of five 30 degree bays struck from Focus, with the forecourt inside its arms.
//
//   bay angle   240          210 180 150        120
//   ground      green room   hall               cafe
//               stage door   front door         garden door, serving hatch
//   340         a terrace over the whole crescent, the salon across its middle
//
// There are two ways up: the organ stair inside the hall, and the performance
// steps outside the -Y tip. The salon's walls carry the cymbal roof. The horn
// stands on that roof and on the brass column that runs up through the house,
// and it comes down when both have gone.
//
// Panels, collision, supports, sockets and walks never depend on whether this
// process can draw. Only ornament is skipped on a headless server.
namespace ShoalArt
{
namespace NocturneArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Circle=UE_DOUBLE_TWO_PI;
// Upper floor, the underside of that floor, ground floor door heads and the
// top of the salon walls.
constexpr double LoftZ=340.,BeamZ=318.,HeadZ=262.,EaveZ=700.;
// Half width of a bay for each centimetre of its radius: the tangent of 15.
constexpr double Splay=.2679492;
const V Focus(230.,0.,0.),Salon(-670.,0.,0.);

const Paint RoseWood(0xa85c4c,.6f),DarkWood(0x7b4350,.68f),PlumWood(0x4b325c,.66f),Indigo(0x3f4a94,.5f,.08f);
const Paint HoneyDeck(0xd79d60,.72f),HoneyPale(0xe8bb7c,.72f),Ivory(0xf6e2c6,.56f),Velvet(0xa93350,.92f);
const Paint Brass(0xf2b04a,.31f,.52f,.14f),BrassPale(0xffd88c,.27f,.46f,.22f),BrassDeep(0xb9742f,.36f,.48f,.05f);
const Paint CoralDeep(0xee5a46,.62f),CoralPale(0xff8b6b,.62f);
const Paint AmberPane(0xffae48,.34f,.06f,.86f),Candle(0xffd27a,.32f,0.f,1.45f),MintGlow(0x7ff2d8,.24f,.05f,.95f);
const Paint NightBlue(0x242454,.35f,.13f,.08f),Iris(0x5553a9,.32f,.12f,.21f),AquaGlass(0x28aba9,.26f,.16f,.36f);
const Paint Pearl(0xffefcd,.25f,.14f,.68f),Bronze(0x85482d,.42f,.45f),BrightGold(0xffd36b,.29f,.48f,.28f);
const Paint StoneDusk(0x76689a,.88f),StoneInk(0x4d4478,.86f);
// The dark inside of a pipe.
const Paint Hollow(0x2c1d38,.96f);
// The court is warm, so that fighters and the indigo marsh both stand off it.
const Paint CourtCream(0xdcc0ae,.88f),CourtRose(0xbd8d93,.88f),CourtMauve(0x9a7ea6,.88f);

static V Lift(double Z){return V(0.,0.,Z);}
static Paint Tinted(Paint Base,float Gain)
{
    Base.Color=FLinearColor(Base.Color.R*Gain,Base.Color.G*Gain,Base.Color.B*Gain,Base.Color.A);
    return Base;
}
static Paint Mixed(Paint A,const Paint& B,double T)
{
    A.Color=FMath::Lerp(A.Color,B.Color,float(T));
    return A;
}
// A fair curve through a few places, from the first of them (0) to the last (1).
static V Fair(const V* Way,int Count,double T)
{
    const double Along=FMath::Clamp(T,0.,1.)*(Count-1);
    const int I=FMath::Min(Count-2,int(Along));
    const V Leave=I?(Way[I+1]-Way[I-1])*.5:Way[1]-Way[0];
    const V Arrive=I+2<Count?(Way[I+2]-Way[I])*.5:Way[I+1]-Way[I];
    return FMath::CubicInterp(Way[I],Leave,Way[I+1],Arrive,Along-I);
}
// One place on the outline of a turned piece, or on the section of a moulding: how far up
// it lies, how far out, and its paint. The same place twice running leaves a sharp edge.
struct FTurn
{
    double Up,Out;
    Paint Tone;
};
// Where a moulding stops: At for a place that lies on its face, and Lean further along for
// every centimetre that one stands out from there. Two ends that lean alike meet in a mitre.
// Shut closes the cut.
struct FStop
{
    double At,Lean;
    bool Shut;
    FStop(double Place,double Slope=0.,bool Closed=false):At(Place),Lean(Slope),Shut(Closed){}
    double operator()(double Out) const {return At+Lean*Out;}
};

// A face or a bay of the building. X points out, Y runs along it and Z is up.
struct FBay
{
    V Base;
    FQuat Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    FBay(V In,FQuat Facing):Base(In),Turn(Facing){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
    // The same frame moved to a point on it and turned about the upright.
    FBay Beside(V Local,double Angle) const {return FBay(At(Local),Turn*FQuat(V::UpVector,Angle));}
};
// Bays and seams of the crescent, where local X is the distance from Focus.
static FBay Radial(double Degrees,double Z=0.){return FBay(Focus+Lift(Z),FMath::DegreesToRadians(Degrees));}
// Faces of the eight-sided salon, where local X is the distance from its axis.
static FBay Octant(double Degrees,double Z=0.){return FBay(Salon+Lift(Z),FMath::DegreesToRadians(Degrees));}
// Side 0 has the performance steps at -Y and side 1 the cafe at +Y. Distances
// along a bay are given for side 0 and multiplied by Hand for the other.
static double Way(int K){return K?1.:-1.;}
static double Hand(int K){return K?-1.:1.;}
static FBay HallBay(int K,double Z=0.){return Radial(180.-30.*Way(K),Z);}
static FBay WingBay(int K,double Z=0.){return Radial(180.-60.*Way(K),Z);}
static FBay SeamOf(int K,double Z=0.){return Radial(180.-45.*Way(K),Z);}
static FBay TipOf(int K,double Z=0.){return Radial(180.-75.*Way(K),Z);}

// The stage is laid flush in the court, between the dance floor and the cafe, with the piano and
// the drums on it. It is only paving: it stops nobody, and the aisle and every walk pass it by.
// Its plan is a crescent, what is left of a circle once a smaller one round Focus is taken out.
// Angles on it are in radians from its own axis, and its two horns end at StageHorn.
constexpr double StageAxis=80.,StageFront=236.,StageShift=387.7,StageRound=330.3,StageHorn=1.0039;
// How far from Focus the back edge lies in a direction, once it has been drawn in by Inset.
static double StageBack(double Angle,double Inset=0.)
{
    const double Off=StageShift*sin(Angle),R=StageRound-Inset;
    return StageShift*cos(Angle)+FMath::Sqrt(FMath::Max(0.,R*R-Off*Off));
}
// Whether the boards cover a place in the court, whose angles count from the path.
static bool OnStage(double R,double Angle)
{
    const double Off=Angle-FMath::DegreesToRadians(StageAxis);
    return R>StageFront && FMath::Abs(Off)<StageHorn && R<StageBack(Off,4.);
}
// How wet a stone of the court is. The marsh comes up along the foot of the walls, most of all
// behind the house, and a few hollows never quite dry.
static double Damp(double R,double Angle)
{
    const double Off=FMath::RadiansToDegrees(FMath::Abs(Angle-Circle*.5));
    const double Rear=R>1190. && Off<84.?.8+.2*sin(Angle*9.):0.;
    const double Wall=R<620. && Off<74.?.7*FMath::SmoothStep(470.,590.,R):0.;
    const double Pool=.85*FMath::SmoothStep(.42,.86,sin(.0093*R+2.1*sin(Angle*2.))*sin(Angle*3.+.0031*R+.6));
    return FMath::Clamp(FMath::Max3(Rear,Wall,Pool),0.,1.);
}

// The crescent horn. U runs from the mouthpiece round the crescent and out of
// the bell, which leaves the plane of the crescent along local X. It is drawn
// 345 cm in radius and used at several sizes.
struct FBrassHorn
{
    FBay Frame;
    double Size;
    V At(double U) const
    {
        if(U<.8)
        {
            const double T=U/.8,A=FMath::DegreesToRadians(155.+245.*T),R=300.+45.*T;
            return Frame.At(V(0,R*cos(A),R*sin(A))*Size);
        }
        const double T=(U-.8)*5.,W=1.-T;
        return Frame.At((V(0,264.3,221.8)*(W*W*W)+V(0,171.4,339.6)*(3.*W*W*T)+V(94,150,419)*(3.*W*T*T)+V(235,150,470)*(T*T*T))*Size);
    }
    V Ahead(double U) const {return (At(FMath::Min(1.,U+.004))-At(FMath::Max(0.,U-.004))).GetSafeNormal();}
    double Girth(double U) const
    {
        const double Cup=U<.03?12.*(1.-U/.03):0.,Flare=U>.8?91.*FMath::Pow((U-.8)*5.,3.4):0.;
        return (10.+66.*FMath::Pow(U,1.1)+Cup+Flare)*Size;
    }
};

struct FNocturne
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads this.
    const bool Ornate;

    FNocturne(FNightLandscape& Site,V Origin,double Yaw):Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()){}

    // ---- Structure ------------------------------------------------------
    // Corners may arrive mirrored, so extents are always absolute.
    void Mass(int Id,V Lo,V Hi,Paint Tone)
    {
        Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Mass(int Id,const FBay& F,V Lo,V Hi,Paint Tone)
    {
        Kit.Solid(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }
    // Collision behind art that has a truer shape than a box.
    void Bulk(int Id,const FBay& F,V Lo,V Hi)
    {
        Kit.Block(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),F.Turn);
    }
    // A sloping plate whose upper face runs from one point to the other.
    void Plate(int Id,V From,V To,double Half,double Thick)
    {
        const FQuat Q=FRotationMatrix::MakeFromXZ(To-From,V::UpVector).ToQuat();
        Kit.Block(Id,(From+To)*.5-Q.GetAxisZ()*(Thick*.5),V((To-From).Size()*.5,Half,Thick*.5),Q);
    }
    // One chord of a curved bar. Its upright axis stays within 45 degrees of
    // vertical, as the bot chart expects.
    void Chord(int Id,V From,V To,double Thick)
    {
        const V Along=(To-From).GetSafeNormal();
        const double Long=(To-From).Size()*.5;
        const bool Steep=FMath::Abs(Along.Z)>.70711;
        const FQuat Q=(Steep?FRotationMatrix::MakeFromZX(Along.Z>0.?Along:-Along,V::ForwardVector)
                            :FRotationMatrix::MakeFromXZ(Along,V::UpVector)).ToQuat();
        Kit.Block(Id,(From+To)*.5,Steep?V(Thick,Thick,Long):V(Long,Thick,Thick),Q);
    }

    // ---- Ornament -------------------------------------------------------
    void Trim(int Id,const FBay& F,V Lo,V Hi,Paint Tone,FQuat Lean=FQuat::Identity)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn*Lean);
    }
    void Pole(int Id,V From,V To,double Radius,Paint Tone,int Sides=6)
    {
        if(Ornate)Kit.Rod(Id,From,To,Radius,Tone,Sides);
    }
    // The same with both its ends let into something, so nothing has to close them.
    void Tube(int Id,V From,V To,double Radius,Paint Tone,int Sides=6)
    {
        if(!Ornate)return;
        const V Reach=To-From;
        const FQuat Along=FQuat::FindBetweenNormals(V::UpVector,Reach.GetSafeNormal());
        Kit.Art(Id).Lathe(Kit.At(From),0,Reach.Size(),Radius,Radius,Tone,Sides,0,Circle,Kit.Turn(Along));
    }
    void Ball(int Id,V At,V Size,Paint Tone,int Steps=8)
    {
        if(Ornate)Kit.Art(Id).Globe(Kit.At(At),Size,Tone,Steps,Kit.Turn());
    }
    void Turned(int Id,V At,double Lo,double Hi,double R0,double R1,Paint Tone,int Steps)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(At),Lo,Hi,R0,R1,Tone,Steps,0,Circle,Kit.Turn());
    }
    // Revolved about the outward axis of a face. Angle zero lies along Y.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}
    void Disc(int Id,const FBay& F,V At,double Lo,double Hi,double R0,double R1,Paint Tone,int Steps,double From=0.,double To=Circle)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(F.At(At)),Lo,Hi,R0,R1,Tone,Steps,From,To,Kit.Turn(F.Turn*Outward()));
    }
    // Counter-clockwise corners seen from the visible side.
    void Leaf(int Id,V P0,V P1,V P2,V P3,Paint Tone)
    {
        if(Ornate)Kit.Art(Id).Quad(Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Tone);
    }
    void Shard(int Id,V P0,V P1,V P2,Paint Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Normal=Kit.Turn().RotateVector(((P1-P0)^(P2-P0)).GetSafeNormal());
        const int K=Mesh.P.Num();
        for(const V& Corner:{P0,P1,P2})Mesh.Vertex(Kit.At(Corner),Normal,Tone);
        Mesh.Tri(K,K+2,K+1);
    }

    // The same leaf with one colour along its foot and another along its head.
    void Fade(int Id,V P0,V P1,V P2,V P3,Paint Low,Paint High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num();
        Leaf(Id,P0,P1,P2,P3,Low);
        Mesh.Colors[K+2]=Mesh.Colors[K+3]=High.Color;
    }

    // Which way an outline looks from one step to the next, out and up. A sharp edge has
    // no length, so it has no say.
    static FVector2D Facing(const FTurn* Step,int Count,int J)
    {
        if(J<0 || J+1>=Count)return FVector2D(0.,0.);
        return FVector2D(Step[J+1].Up-Step[J].Up,Step[J].Out-Step[J+1].Out).GetSafeNormal();
    }
    // A turned piece in one skin, from its foot up. The light runs on round the axle and
    // along the outline too, except over an edge that is meant to be sharp. Pose turns the
    // axle away from the upright, and From and To cut a part out of the round. In a whole
    // piece Stagger turns every ring by half a side against the one below, which shows twice
    // as many corners round a rim for the same points. The sides of a long shaft stay straight.
    void Spun(int Id,V At,FQuat Pose,int Sides,const FTurn* Step,int Count,double From=0.,double To=Circle,bool Stagger=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn(Pose);
        const V Base=Kit.At(At),Axle=World.GetAxisZ();
        const bool Whole=To-From>Circle-.01;
        int Near=0;
        double Shift=0.;
        for(int J=0;J<Count;++J)
        {
            const FTurn& Here=Step[J];
            const FVector2D Under=Facing(Step,Count,J-1),Lean=(Under+Facing(Step,Count,J)).GetSafeNormal();
            const bool Point=Here.Out<=0.,Sewn=J>0 && !Under.IsZero();
            if(Stagger && Whole && Sewn && FMath::Abs(Here.Up-Step[J-1].Up)<2.*FMath::Max(Here.Out,Step[J-1].Out))Shift-=.5;
            const int Far=Mesh.P.Num(),Spots=Point?1:Whole?Sides:Sides+1;
            for(int K=0;K<Spots;++K)
            {
                const double A=From+(K+Shift)*(To-From)/Sides;
                const V D=World.RotateVector(V(cos(A),sin(A),0.));
                Mesh.Vertex(Base+D*Here.Out+Axle*Here.Up,Point?Axle*(Lean.Y<0.?-1.:1.):D*Lean.X+Axle*Lean.Y,Here.Tone);
            }
            for(int K=0;Sewn && K<Sides;++K)
            {
                const int Next=Whole?(K+1)%Sides:K+1;
                const bool Open=Step[J-1].Out>0.;
                if(Open)Mesh.Tri(Near+K,Point?Far:Far+Next,Near+Next);
                if(!Point)Mesh.Tri(Open?Near+K:Near,Far+K,Far+Next);
            }
            Near=Far;
        }
    }
    void Spun(int Id,V At,FQuat Pose,int Sides,std::initializer_list<FTurn> Outline,double From=0.,double To=Circle,bool Stagger=false)
    {
        Spun(Id,At,Pose,Sides,Outline.begin(),int(Outline.size()),From,To,Stagger);
    }
    void Spun(int Id,V At,int Sides,std::initializer_list<FTurn> Outline,bool Stagger=false)
    {
        Spun(Id,At,FQuat::Identity,Sides,Outline.begin(),int(Outline.size()),0.,Circle,Stagger);
    }
    // A piece turned about a line from one place towards another. Its steps count from the first.
    void Turnery(int Id,V From,V To,int Sides,std::initializer_list<FTurn> Outline)
    {
        const FQuat Along=FQuat::FindBetweenNormals(V::UpVector,(To-From).GetSafeNormal());
        Spun(Id,From,Along,Sides,Outline.begin(),int(Outline.size()),0.,Circle,true);
    }
    // A square post from its foot up. Half is half its plan, and Out of a step is how far that
    // place stands proud of the plan. Its corners are worn round by Worn, and no more than that
    // where a moulding steps out. A corner has two spots, one on each face, and the light turns
    // between them. The spots run up the post one after another, so a plain shaft of two steps
    // takes the grain of its wood all the way round. Pose turns the post on its foot.
    void Squared(int Id,V At,FVector2D Half,double Worn,std::initializer_list<FTurn> Outline,FQuat Pose=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn(Pose);
        const FTurn* Step=Outline.begin();
        const int Count=int(Outline.size()),First=Mesh.P.Num();
        const double Narrow=FMath::Min(Half.X,Half.Y);
        for(int K=0;K<=8;++K)
        {
            const int Side=K/2%4;
            const double A=Side*Circle*.25,Deep=Side%2?Half.Y:Half.X,Wide=Side%2?Half.X:Half.Y;
            const V Out(cos(A),sin(A),0.),Along=V(-sin(A),cos(A),0.)*(K%2?1.:-1.);
            for(int J=0;J<Count;++J)
            {
                const double Proud=Step[J].Out,Round=FMath::Min(Worn,.7*(Narrow+Proud));
                const FVector2D Under=Facing(Step,Count,J-1),Lean=(Under+Facing(Step,Count,J)).GetSafeNormal();
                const V Spot=At+Pose.RotateVector(Out*(Deep+Proud)+Along*(Wide+Proud-Round)+Lift(Step[J].Up));
                Mesh.Vertex(Kit.At(Spot),World.RotateVector(Out*Lean.X+Lift(Lean.Y)),Step[J].Tone);
                if(!K || Under.IsZero())continue;
                const int Here=First+K*Count+J,Back=Here-Count;
                Mesh.Tri(Back-1,Here,Here-1);
                Mesh.Tri(Back-1,Back,Here);
            }
        }
    }
    // A length of a moulding, planed along a face. The section starts at its foot. All of it
    // counts for the light, but only its places from First up to Last are drawn. Low and High
    // give the two ends at any distance out, so that it can run into a corner.
    void Planed(int Id,const FBay& F,const FTurn* Step,int Count,int First,int Last,TFunctionRef<double(double)> Low,TFunctionRef<double(double)> High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn(F.Turn);
        const int Start=Mesh.P.Num();
        for(int J=First;J<Last;++J)
        {
            const FTurn& Here=Step[J];
            const FVector2D Under=Facing(Step,Count,J-1),Lean=(Under+Facing(Step,Count,J)).GetSafeNormal();
            const V Normal=World.RotateVector(V(Lean.X,0,Lean.Y));
            for(double T:{Low(Here.Out),High(Here.Out)})Mesh.Vertex(Kit.At(F.At(V(Here.Out,T,Here.Up))),Normal,Here.Tone);
            if(J==First || Under.IsZero())continue;
            const int A=Start+2*(J-First)-2;
            Mesh.Tri(A,A+3,A+1);
            Mesh.Tri(A,A+2,A+3);
        }
    }
    // A moulding from T0 to T1. An end that is shut is a flat cut: one fan about the middle
    // of the side where the section is open. An edge that the section names twice, to keep it
    // sharp, is still only one corner of the cut.
    void Moulding(int Id,const FBay& F,const FStop& T0,const FStop& T1,const FTurn* Step,int Count)
    {
        if(!Ornate)return;
        const bool Swapped=T1.At<T0.At;
        const FStop& Low=Swapped?T1:T0;
        const FStop& High=Swapped?T0:T1;
        Planed(Id,F,Step,Count,0,Count,Low,High);
        auto& Mesh=Kit.Art(Id);
        const FTurn& Foot=Step[0];
        const FTurn& Head=Step[Count-1];
        for(bool Far:{false,true})
        {
            const FStop& Stop=Far?High:Low;
            if(!Stop.Shut)continue;
            const V Normal=Kit.Turn(F.Turn).RotateVector(V(Far?-Stop.Lean:Stop.Lean,Far?1.:-1.,0).GetSafeNormal());
            const Paint Cut=Tinted(Foot.Tone,.8f);
            const int Heart=Mesh.P.Num();
            auto Spot=[&](double Out,double Up){Mesh.Vertex(Kit.At(F.At(V(Out,Stop(Out),Up))),Normal,Cut);};
            Spot((Foot.Out+Head.Out)*.5,(Foot.Up+Head.Up)*.5);
            for(int J=0;J<Count;++J)
            {
                if(J && Facing(Step,Count,J-1).IsZero())continue;
                Spot(Step[J].Out,Step[J].Up);
                const int Here=Mesh.P.Num()-1;
                if(J)Mesh.Tri(Heart,Far?Here-1:Here,Far?Here:Here-1);
            }
        }
    }
    void Moulding(int Id,const FBay& F,const FStop& T0,const FStop& T1,std::initializer_list<FTurn> Section)
    {
        Moulding(Id,F,T0,T1,Section.begin(),int(Section.size()));
    }
    static FStop Sawn(double At){return FStop(At,0.,true);}
    // A moulding that stops where it can be seen. Its section turns both corners and runs on
    // across the ends, beads, hollows and all. Out counts from the line that an end runs back
    // to. A section with places on both sides of that line has to be the same on either side,
    // and there an end runs right across. Every place lies as far in from an end as it does
    // from the front, but never more than Deep, which keeps a flat top square.
    void Returned(int Id,const FBay& F,double T0,double T1,const FTurn* Step,int Count,double Deep=DBL_MAX)
    {
        if(!Ornate)return;
        double Proud=0.;
        bool Both=false;
        for(int J=0;J<Count;++J)
        {
            Proud=FMath::Max(Proud,Step[J].Out);
            Both|=Step[J].Out<0.;
        }
        const double Near=FMath::Min(T0,T1),Far=FMath::Max(T0,T1);
        auto In=[&](double Out){return FMath::Min(Deep,Proud-FMath::Abs(Out));};
        Planed(Id,F,Step,Count,0,Count,[&](double Out){return Near+In(Out);},[&](double Out){return Far-In(Out);});
        // Only the front of the section goes round.
        auto Turns=[&](int J){return J<Count && Step[J].Out>0. && Proud-Step[J].Out<Deep+.01;};
        int First=0;
        while(First<Count && !Turns(First))++First;
        int Last=First;
        while(Turns(Last))++Last;
        auto Back=[&](double Out){return Both?Out:0.;};
        Planed(Id,F.Beside(V(0,Far-Proud,0),Circle*.25),Step,Count,First,Last,[](double Out){return -Out;},Back);
        Planed(Id,F.Beside(V(0,Near+Proud,0),-Circle*.25),Step,Count,First,Last,[&](double Out){return -Back(Out);},[](double Out){return Out;});
    }
    void Returned(int Id,const FBay& F,double T0,double T1,std::initializer_list<FTurn> Section,double Deep=DBL_MAX)
    {
        Returned(Id,F,T0,T1,Section.begin(),int(Section.size()),Deep);
    }
    // The frame of a moulding that stands on a face, T along it. The length of the moulding
    // goes up the face, and its section across.
    static FBay Upright(const FBay& F,double T){return FBay(F.At(V(0,T,0)),F.Turn*FQuat(V::ForwardVector,Circle*.25));}
    // A frame with mitred corners round T0 to T1 and Z0 to Z1. Up counts inwards from its
    // outer edge and Out from X. A door has no sill.
    void Frame(int Id,const FBay& F,double X,double T0,double T1,double Z0,double Z1,std::initializer_list<FTurn> Section,bool Door=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn(F.Turn);
        const FTurn* Step=Section.begin();
        const int Count=int(Section.size());
        static const V Inwards[]={V(0,0,1),V(0,-1,0),V(0,0,-1),V(0,1,0)};
        for(int Side=Door?1:0;Side<4;++Side)
        {
            const int First=Mesh.P.Num();
            for(int J=0;J<Count;++J)
            {
                const FVector2D Under=Facing(Step,Count,J-1),Lean=(Under+Facing(Step,Count,J)).GetSafeNormal();
                const V Normal=World.RotateVector(V(Lean.X,0,0)+Inwards[Side]*Lean.Y);
                for(int K:{Side,(Side+1)%4})
                {
                    const double In=Step[J].Up,T=K==1 || K==2?T1-In:T0+In,Z=K<2?Z0+In:Z1-In;
                    Mesh.Vertex(Kit.At(F.At(V(X+Step[J].Out,T,Z))),Normal,Step[J].Tone);
                }
                if(Under.IsZero())continue;
                const int A=First+2*J-2;
                Mesh.Tri(A,A+3,A+1);
                Mesh.Tri(A,A+2,A+3);
            }
        }
    }
    // The section of a board with a round front edge. Out counts from the back of the board.
    static TArray<FTurn,TInlineAllocator<8>> Nosing(double Depth,double Lo,double Hi,Paint Tone)
    {
        const double R=(Hi-Lo)*.5;
        const Paint Under=Tinted(Tone,.68f);
        return {{Lo,0.,Under},{Lo,Depth-R,Under},{Lo+.3*R,Depth-.3*R,Tinted(Tone,.84f)},{Lo+R,Depth,Tone},{Hi-.3*R,Depth-.3*R,Tone},
            {Hi,Depth-R,Tone},{Hi,Depth-R-2.,Tone},{Hi,0.,Tone}};
    }
    // Such a board, with the same round edge along both ends. X of the frame points out of the
    // front, and the board goes back Depth from it.
    void Slab(int Id,const FBay& F,double T0,double T1,double Depth,double Lo,double Hi,Paint Tone)
    {
        const auto Board=Nosing(Depth,Lo,Hi,Tone);
        Returned(Id,F.Beside(V(-Depth,0,0),0.),T0,T1,Board.GetData(),Board.Num(),(Hi-Lo)*.5);
    }
    // A bar from X0 to X1 and Lo to Hi with every edge rounded, at its ends too.
    void Batten(int Id,const FBay& F,double T0,double T1,double X0,double X1,double Lo,double Hi,Paint Tone)
    {
        const double Mid=(Lo+Hi)*.5,Half=(X1-X0)*.5;
        // The narrow suitcase handle has less than 2 cm per side below
        // its fillet. Leave room for the flat so its two seams can't cross.
        const double R=FMath::Min((Hi-Lo)*.3,Half*.8);
        const double Inset=FMath::Min(2.,(Half-R)*.75);
        const Paint Under=Tinted(Tone,.7f);
        Returned(Id,F.Beside(V((X0+X1)*.5,0,0),0.),T0,T1,{{Mid,-Half,Tone},{Lo+R,-Half,Tone},{Lo,R-Half,Under},{Lo,R+Inset-Half,Under},
            {Lo,Half-R-Inset,Under},{Lo,Half-R,Under},{Lo+R,Half,Tone},{Hi-R,Half,Tone},{Hi,Half-R,Tone},{Hi,R-Half,Tone},{Hi-R,-Half,Tone},{Mid,-Half,Tone}},R);
    }
    // The section of a brass rail over the head of a low wall. Z is that head, Body half the
    // thickness of the wall and Half that of the rail.
    static TArray<FTurn,TInlineAllocator<10>> Railing(double Z,double Body,double Half)
    {
        return {{Z-2.,Body-.2,BrassDeep},{Z-2.,Half-1.6,BrassDeep},{Z-.6,Half,Brass},{Z+2.2,Half-.2,Brass},{Z+4.,Half-3.,BrassPale},
            {Z+4.,3.-Half,BrassPale},{Z+2.2,.2-Half,Brass},{Z-.6,-Half,Brass},{Z-2.,1.6-Half,BrassDeep},{Z-2.,.2-Body,BrassDeep}};
    }
    // Both ends of a length of it are open. They meet another in a mitre or run into something.
    void Coping(int Id,const FBay& F,const FStop& T0,const FStop& T1,double Z,double Body,double Half)
    {
        const auto Rail=Railing(Z,Body,Half);
        Moulding(Id,F,T0,T1,Rail.GetData(),Rail.Num());
    }
    // The free end of such a rail, where its section turns half round over the end of the wall.
    // It reaches Half further than T, and the light runs on into it from the straight.
    void Bullnose(int Id,const FBay& F,double T,double Z,double Half)
    {
        Spun(Id,F.At(V(0,T,0)),F.Turn,8,{{Z-2.,0.,BrassDeep},{Z-2.,Half-1.6,BrassDeep},{Z-.6,Half,Brass},{Z+2.2,Half-.2,Brass},
            {Z+4.,Half-3.,BrassPale},{Z+4.,0.,BrassPale}},0.,Circle*.5);
    }
    // A line of light between two brass lips. It swells a little, like the glass of a tube, and
    // it has the round ends of one. There the lower half of its section turns half round over
    // the end. An end that leans has none, since it goes on into a mitre.
    void Filament(int Id,const FBay& F,const FStop& T0,const FStop& T1,double Z,double Half,Paint Light=MintGlow)
    {
        const double Lo=Z-Half,Hi=Z+Half;
        Moulding(Id,F,T0,T1,{{Lo-1.6,-.4,BrassDeep},{Lo-1.2,1.8,Brass},{Lo,2.2,BrassPale},{Lo,2.2,Light},{Lo+.3,1.4,Light},{Z,2.6,Light},
            {Hi-.3,1.4,Light},{Hi,2.2,Light},{Hi,2.2,BrassPale},{Hi+1.2,1.8,Brass},{Hi+1.6,-.4,BrassDeep}});
        const double Middle=(T0.At+T1.At)*.5;
        for(const FStop* End:{&T0,&T1})
        {
            if(End->Lean!=0.)continue;
            const double From=End->At<Middle?Circle*.25:-Circle*.25;
            Spun(Id,F.At(V(0,End->At,Z)),F.Turn*Outward(),6,{{-.4,Half+1.6,BrassDeep},{1.8,Half+1.2,Brass},{2.2,Half,BrassPale},{2.2,Half,Light},
                {1.4,Half-.3,Light},{2.6,0.,Light}},From,From+Circle*.5);
        }
    }
    // A turned foot with a ball on it, for the head of a post. R is the size of the ball.
    void Finial(int Id,V At,double R,int Sides)
    {
        Spun(Id,At,Sides,{{0.,.76*R,BrassDeep},{.2*R,.8*R,Brass},{.34*R,.68*R,BrassPale},{.54*R,.45*R,BrassDeep},{.54*R,.45*R,BrassDeep},
            {.78*R,.82*R,Brass},{1.14*R,.985*R,BrassPale},{1.56*R,.985*R,BrassPale},{1.92*R,.82*R,BrassPale},{2.2*R,.52*R,Brass},{2.35*R,0.,BrassPale}},true);
    }
    // The turned foot of a round post. A roll of plum wood draws in to a hollow and comes out
    // again in a bead, and from there a brass collar sweeps up until it closes on the shaft.
    // Wide is the roll and Neck the bead. The collar ends just over Tall, where the post is as
    // thick as Shaft.
    void Socle(int Id,V Foot,double Wide,double Neck,double Shaft,double Tall,int Sides)
    {
        const double In=Wide-Neck;
        const Paint Shade=Tinted(PlumWood,.66f),Crest=Tinted(PlumWood,1.3f);
        Spun(Id,Foot,Sides,{{-10.,Wide-.4,Shade},{.14*Tall,Wide,PlumWood},{.3*Tall,Wide-.22*In,Crest},{.39*Tall,Wide-.62*In,PlumWood},
            {.54*Tall,Neck-.9,Shade},{.76*Tall,Neck+.1,Crest},{.76*Tall,Neck+.1,BrassDeep},{.83*Tall,Neck+.9,Brass},
            {.91*Tall,Neck-.3,BrassPale},{1.05*Tall,Shaft+.9,Brass},{1.1*Tall,Shaft-.7,BrassDeep}},true);
    }
    // A square newel 112 cm tall under a finial. It stands on a skirting, and a bead and a
    // hollow lead up to its cap. The skirting is closed below, and Sunk of it is underground.
    void Newel(int Id,V Foot,FVector2D Half,double Sunk,double R)
    {
        constexpr double Worn=2.4;
        const double Less=1.-FMath::Min(Half.X,Half.Y);
        const Paint Shade=Tinted(PlumWood,.66f),Crest=Tinted(PlumWood,1.3f);
        Squared(Id,Foot,Half,Worn,{{2.,0.,Shade},{106.,0.,PlumWood}});
        Squared(Id,Foot,Half,Worn,{{-Sunk,Less-.6,Shade},{-Sunk,2.,Shade},{1.6,3.,PlumWood},{13.,2.6,PlumWood},{16.,.6,Crest},
            {16.,.6,BrassDeep},{17.8,2.,BrassPale},{19.8,-.4,BrassDeep}});
        Squared(Id,Foot,Half,Worn,{{98.,-.4,BrassDeep},{100.,1.9,BrassPale},{102.,.5,BrassDeep},
            {102.,.5,Shade},{105.6,1.5,PlumWood},{109.4,3.8,Crest},{112.4,3.2,Crest},{114.,Less,PlumWood}});
        Finial(Id,Foot+Lift(112.),R,14);
    }
    // A turned arm that holds a lamp out from a wall: a rose, a bar and a knob. The arm climbs a
    // little, so the foot of the rose is let into the wall. It lies Rose along the arm.
    void Bracket(int Id,V From,V To,double Rose)
    {
        const double Long=(To-From).Size();
        Turnery(Id,From,To,8,{{Rose,8.,BrassDeep},{Rose+3.2,8.2,Brass},{Rose+6.4,3.9,BrassPale},{Long-6.,3.2,BrassPale},
            {Long-2.4,5.2,BrassPale},{Long+1.6,4.4,Brass},{Long+3.6,0.,BrassPale}});
    }
    // The mouth of an organ pipe that looks along X. Two lips lie round its body, each drawn out
    // to a point like the leaf of a bay tree, and swell towards the dark slit between them. R is
    // the body. It has a corner in front and one at every Step to either side of that, and the
    // lips are bent over the same corners.
    void Lips(int Id,V Foot,double R,double Step)
    {
        constexpr double Low=33.6,High=42.;
        static constexpr double Pout[]={.4,1.2,1.7,1.2,.4},Leafed[]={.1,.6,1.,.6,.1},Proud[]={1.,.74,.1};
        const V Front(1,0,0);
        auto Spot=[&](int I,double Out,double Z)
        {
            const double A=(I-2)*Step,Far=R+FMath::Max(.12,Out);
            return Foot+V(Far*cos(A),Far*sin(A),Z);
        };
        // The slit is cut behind both of them.
        static constexpr double Cut[][2]={{Low,1.},{Low+.7,0.},{High-.7,0.},{High,1.}};
        Sheet(Id,3,4,Front,[&](int J,int I){return Spot(I,Cut[J][1]*Pout[I],Cut[J][0]);},[](int,int){return Hollow;});
        for(bool Upper:{false,true})
            Sheet(Id,2,4,Front,[&](int J,int I){return Spot(I,Proud[J]*Pout[I],(Upper?High:Low)+(Upper?12.5:-6.4)*Leafed[I]*J*.5);},
                [](int J,int){return Mixed(BrassPale,BrassDeep,.5*J);});
    }
    // A soft surface, row by row. Toward leaves the front of its middle. Every edge that
    // meets a point has the same say in where it faces, however short it is, or a long
    // slope would flatten the roll beside it.
    template<class FShape,class FHue>
    void Sheet(int Id,int Rows,int Cols,V Toward,FShape&& Shape,FHue&& Hue)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Row=Cols+1;
        TArray<V,TInlineAllocator<96>> Grid;
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Cols;++I)Grid.Add(Kit.At(Shape(J,I)));
        auto Spot=[&](int J,int I){return Grid[J*Row+I];};
        auto Normal=[&](int J,int I)
        {
            V Down=V::ZeroVector,Along=V::ZeroVector;
            for(int S:{-1,0})
            {
                if(J+S>=0 && J+S<Rows)Down+=(Spot(J+S+1,I)-Spot(J+S,I)).GetSafeNormal();
                if(I+S>=0 && I+S<Cols)Along+=(Spot(J,I+S+1)-Spot(J,I+S)).GetSafeNormal();
            }
            return (Down^Along).GetSafeNormal();
        };
        const bool Flip=(Normal(Rows/2,Cols/2)|Kit.Turn().RotateVector(Toward))<0.;
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Cols;++I)
        {
            Mesh.Vertex(Spot(J,I),Normal(J,I)*(Flip?-1.:1.),Hue(J,I));
            if(J==Rows || I==Cols)continue;
            const int A=First+J*Row+I,B=A+Row,D=B+1,E=A+1;
            if(Flip){Mesh.Tri(A,B,D);Mesh.Tri(A,D,E);}
            else{Mesh.Tri(A,D,B);Mesh.Tri(A,E,D);}
        }
    }
    // A stuffed seat, round along every edge and at every corner.
    void Cushion(int Id,const FBay& F,V Lo,V Hi,Paint Tone)
    {
        static constexpr double Across[]={0.,.02,.14,.86,.98,1.},Climb[]={0.,.6,1.,1.,.6,0.};
        const double Along[]={Lo.Y,Lo.Y+.8,Lo.Y+6.,Hi.Y-6.,Hi.Y-.8,Hi.Y};
        auto Rise=[&](int J,int I){return FMath::Min(Climb[I],Climb[J]);};
        Sheet(Id,5,5,F.Turn.GetAxisZ(),[&](int J,int I)
        {
            const double In=J%5?0.:.04;
            return F.At(V(FMath::Lerp(Lo.X,Hi.X,FMath::Lerp(In,1.-In,Across[I])),Along[J],FMath::Lerp(Lo.Z,Hi.Z,Rise(J,I))));
        },[&](int J,int I){return Tinted(Tone,Rise(J,I)<.4?.66f:1.f);});
    }
    // The crescent is built in flats of 30 degrees. This turns the light on them as if they
    // had been bent to its curve, so that it runs on from bay to bay. Only faces that look
    // along the radius are touched, and no point moves.
    void Follow(int Id,int First=0)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Heart=Kit.At(Focus);
        for(int J=First;J<Mesh.N.Num();++J)
        {
            V& Normal=Mesh.N[J];
            const V Out=(Mesh.P[J]-Heart).GetSafeNormal2D();
            const double Level=Normal.Size2D(),Look=Normal|Out;
            if(Level>.2 && FMath::Abs(Look)>.955*Level)Normal=Out*(Look<0.?-Level:Level)+V(0,0,Normal.Z);
        }
    }

    // A round bar of changing girth along any line, with normals that follow
    // the flare. Drawn inside out, it lines the throat of a bell.
    void Sweep(int Id,TConstArrayView<V> Line,TConstArrayView<double> Girth,int Sides,TFunctionRef<Paint(int)> Coat,bool Inside=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn();
        const int Rows=Line.Num(),First=Mesh.P.Num();
        V Ahead=(Line[1]-Line[0]).GetSafeNormal();
        V Across=(Ahead^(FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
        for(int J=0;J<Rows;++J)
        {
            const int Fore=FMath::Min(J+1,Rows-1),Back=FMath::Max(J-1,0);
            const V Reach=Line[Fore]-Line[Back],Onward=Reach.GetSafeNormal();
            Across=FQuat::FindBetweenNormals(Ahead,Onward).RotateVector(Across);
            Ahead=Onward;
            const V Beside=Ahead^Across;
            const double Swell=(Girth[Fore]-Girth[Back])/FMath::Max(1.,Reach.Size());
            const Paint Tone=Coat(J);
            for(int K=0;K<Sides;++K)
            {
                const double A=K*Circle/Sides;
                const V Out=Across*cos(A)+Beside*sin(A);
                const V Normal=(Out-Ahead*Swell).GetSafeNormal()*(Inside?-1.:1.);
                Mesh.Vertex(Kit.At(Line[J]+Out*Girth[J]),World.RotateVector(Normal),Tone);
                if(!J)continue;
                const int Near=First+(J-1)*Sides,Far=Near+Sides,Next=(K+1)%Sides;
                Mesh.Tri(Near+K,Inside?Near+Next:Far+Next,Inside?Far+Next:Near+Next);
                Mesh.Tri(Near+K,Inside?Far+Next:Far+K,Inside?Far+K:Far+Next);
            }
        }
    }
    // Ribs, brackets and scrolls. Curve maps 0 to 1 onto a line in local space.
    void Bough(int Id,int Count,double R0,double R1,Paint Tone,int Sides,TFunctionRef<V(double)> Curve)
    {
        if(!Ornate)return;
        TArray<V> Line;
        TArray<double> Girth;
        for(int J=0;J<=Count;++J)
        {
            const double T=double(J)/Count;
            Line.Add(Curve(T));
            Girth.Add(FMath::Lerp(R0,R1,T));
        }
        Sweep(Id,Line,Girth,Sides,[&](int){return Tone;});
    }

    // A carved band that follows a line on a face: a flat crest between two worn shoulders. Line
    // maps 0 to 1 onto a place along the face and up it, and Half is half the width of the band
    // there. It stands Proud of X and slopes down to the face at both ends. Its back is open, so
    // it has to lie on something, and two bands that cross need a different Proud.
    void Fretwork(int Id,const FBay& F,double X,double Proud,int Count,Paint Tone,TFunctionRef<FVector2D(double)> Line,TFunctionRef<double(double)> Half)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn(F.Turn);
        const Paint Shade=Tinted(Tone,.6f);
        const int First=Mesh.P.Num();
        for(int J=0;J<=Count;++J)
        {
            const double T=double(J)/Count,Wide=Half(T);
            const FVector2D Spot=Line(T),Ahead=(Line(FMath::Min(1.,T+.01))-Line(FMath::Max(0.,T-.01))).GetSafeNormal();
            const FVector2D Aside(-Ahead.Y,Ahead.X);
            for(int K=0;K<4;++K)
            {
                const bool Crest=K%3!=0;
                const double S=K<2?-1.:1.,Out=S*(Crest?FMath::Max(.3*Wide,Wide-.5*Proud):Wide),Lean=S*(Crest?.34:1.3);
                const double High=Crest && J>0 && J<Count?Proud:-.2;
                Mesh.Vertex(Kit.At(F.At(V(X+High,Spot.X+Aside.X*Out,Spot.Y+Aside.Y*Out))),
                    World.RotateVector(V(1.,Aside.X*Lean,Aside.Y*Lean).GetSafeNormal()),Crest?Tone:Shade);
                if(!J || !K)continue;
                const int Here=First+4*J+K,Back=Here-4;
                Mesh.Tri(Back-1,Back,Here-1);
                Mesh.Tri(Back,Here,Here-1);
            }
        }
    }
    // A velvet curtain gathered against a face, from Top down to Hem. A gilt cord at Tie draws
    // it in towards T1, and under that it falls open again. Without one it hangs straight. Every
    // second pleat lies back on X, both edges too, and the crests stand Deep out from there.
    void Drape(int Id,const FBay& F,double X,double T0,double T1,double Hem,double Top,double Deep,int Pleats,double Tie=0.)
    {
        if(!Ornate)return;
        // From the heading down: how high, how far the free edge is drawn in, and how full.
        struct FDrop
        {
            double Z,In,Full;
        };
        const bool Tied=Tie>0.;
        const double Waist=Tied?Tie:FMath::Lerp(Hem,Top,.4);
        const FDrop Drops[]={{Top,0.,.5},{Top-4.,0.,.86},{FMath::Lerp(Top,Waist,.4),.06,1.},{FMath::Lerp(Top,Waist,.72),.26,.92},
            {FMath::Lerp(Top,Waist,.92),.54,.66},{Waist,.64,.5},{FMath::Lerp(Waist,Hem,.14),.58,.64},{FMath::Lerp(Waist,Hem,.5),.46,.92},
            {Hem+4.6,.4,1.},{Hem+4.6,.4,1.},{Hem,.4,1.05}};
        constexpr int Rows=UE_ARRAY_COUNT(Drops)-1;
        const int Cols=4*Pleats;
        const Paint Gilt(0xf2c063,.58f);
        auto Crest=[](int I){return .5-.5*cos(I*Circle*.25);};
        Sheet(Id,Rows,Cols,F.Turn.GetAxisX(),[&](int J,int I)
        {
            const FDrop& Drop=Drops[J];
            const double Full=Tied?Drop.Full:FMath::Max(.8,Drop.Full);
            const double Out=Deep*Full*Crest(I)*(.88+.12*sin(I*1.9+J*.5));
            return F.At(V(X+.3+Out,FMath::Lerp(FMath::Lerp(T0,T1,Tied?Drop.In:0.),T1,double(I)/Cols),Drop.Z));
        },[&](int J,int I){return Tinted(J>Rows-2?Gilt:Velvet,float(.46+.72*Crest(I)));});
        if(!Tied)return;
        // The cord goes round the front of the gathers to a rosette on the wall, and its end hangs
        // from there in a tassel.
        const double Free=FMath::Lerp(T0,T1,.6),Reach=.5*Deep+2.4;
        Bough(Id,8,1.5,1.5,Gilt,6,[&](double T){return F.At(V(X+Reach*sin(T*Circle*.5),FMath::Lerp(Free,T1,T),Waist+4.*T*T));});
        Spun(Id,F.At(V(X-.3,T1,Waist+4.)),F.Turn*Outward(),10,{{0.,4.2,BrassDeep},{2.4,4.8,Brass},{4.6,3.2,BrassPale},{5.6,0.,BrightGold}});
        Spun(Id,F.At(V(X+4.2,T1,Waist+2.)),7,{{-19.,0.,Gilt},{-18.4,2.7,Gilt},{-8.,2.,Gilt},{-7.,3.,BrightGold},{-4.,2.5,BrightGold},{0.,.7,Gilt}});
    }
    // A brass rod with a ball at each end, for a curtain to hang from. Three studs hold it X off
    // the face. T0 is the lower end.
    void CurtainRod(int Id,const FBay& F,double X,double T0,double T1,double Z)
    {
        const double Long=T1-T0;
        Turnery(Id,F.At(V(X,T0,Z)),F.At(V(X,T1,Z)),8,{{-5.4,0.,BrassPale},{-3.8,2.7,BrassPale},{-1.,3.8,BrassPale},{1.8,2.8,Brass},{3.4,1.7,BrassDeep},{3.4,1.7,Brass},
            {Long-3.4,1.7,Brass},{Long-3.4,1.7,BrassDeep},{Long-1.8,2.8,Brass},{Long+1.,3.8,BrassPale},{Long+3.8,2.7,BrassPale},{Long+5.4,0.,BrassPale}});
        for(double T:{T0+8.,.5*(T0+T1),T1-8.})Tube(Id,F.At(V(-1,T,Z)),F.At(V(X,T,Z)),1.2,BrassDeep,6);
    }
    // A bulb in a spun dish that looks along X. Its light falls off across the dish in the paint
    // alone, so it costs no lamp. R is the rim.
    void Dish(int Id,const FBay& F,V At,double R,int Sides)
    {
        Spun(Id,F.At(At),F.Turn*Outward(),Sides,{{-.3,.94*R,BrassDeep},{.2*R,R+.3,Brass},{.3*R,R,BrassPale},{.24*R,.88*R,Mixed(Brass,AmberPane,.35)},
            {.14*R,.62*R,Mixed(AmberPane,Candle,.25)},{.1*R,.34*R,Candle},{.1*R,.3*R,AmberPane},{.34*R,.4*R,Candle},{.62*R,.3*R,Candle},{.74*R,0.,Pearl}});
    }

    // Hook is inside timber of the same panel, so no cord starts in mid-air.
    // The lantern ends 3.1 radii below its cord. Its paper is one skin, red at both ends
    // and gold where the flame stands.
    void Lantern(int Id,V Hook,double Cord,double Radius,uint32 Hue=0xff8238)
    {
        if(!Ornate)return;
        const double R=Radius;
        const V Heart=Hook-Lift(Cord+1.23*R);
        const int Sides=R<13.?10:14;
        Tube(Id,Hook,Heart+Lift(1.1*R),1.6,PlumWood,4);
        Kit.Kindle(Id,Kit.At(Heart),R,Hue);
        const Paint Red(Reef::Dye(Hue,.62f)),Cap(0x552837,.44f,.49f),Gilt(0xfbd67d,.26f,.58f,1.f);
        const Paint Flame=Mixed(Red,Paint(Reef::Dye(0xffb840)),.66),Glow=Mixed(Red,Paint(Reef::Dye(0xffce6a)),.43);
        Spun(Id,Heart,Sides,{{-1.1*R,.6*R,Red},{-.84*R,.93*R,Mixed(Red,Flame,.6)},{-.08*R,R,Flame},{.7*R,.88*R,Glow},{1.1*R,.54*R,Red}});
        // Two dark caps, a gilt band beside each, and a tassel. The bands look down and
        // out, since nobody stands above a lantern.
        Spun(Id,Heart,Sides,{{-1.24*R,0.,Cap},{-1.22*R,.56*R,Cap},{-1.06*R,.66*R,Cap}});
        Spun(Id,Heart,Sides,{{1.05*R,.6*R,Cap},{1.22*R,.57*R,Cap},{1.27*R,0.,Cap}});
        Spun(Id,Heart,Sides,{{-.9*R,.9*R,Gilt},{-.82*R,.96*R,Gilt}});
        Spun(Id,Heart,Sides,{{.81*R,.78*R,Gilt},{.88*R,.94*R,Gilt}});
        Spun(Id,Heart,5,{{-1.86*R,.05*R,Gilt},{-1.5*R,.13*R,Gilt},{-1.22*R,.06*R,Gilt}});
    }

    // A glowing sound hole, the long s of a fiddle's front with a round eye at
    // each end. Lean is 1 or -1 and mirrors it. The ivory round it is bevelled, and the
    // lit paper swells a little over that, brightest down the middle.
    void SoundHole(int Id,const FBay& F,V Heart,double Tall,double Lean)
    {
        if(!Ornate)return;
        // One line along the stroke: a share of its half width, how much further, how far
        // off the wall, and which way it leans.
        struct FLane
        {
            double Share,Grow,Proud,Tilt;
            Paint Tone;
        };
        constexpr int Count=12;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn(F.Turn);
        const Paint Edge=Tinted(Ivory,.72f);
        auto Stroke=[&](std::initializer_list<FLane> Lanes)
        {
            const int First=Mesh.P.Num(),Row=int(Lanes.size());
            for(int J=0;J<=Count;++J)
            {
                const double T=2.*J/Count-1.,Wide=Tall*(.07-.043*T*T);
                int K=0;
                for(const FLane& Lane:Lanes)
                {
                    const V Spot(Lane.Proud,Lean*Tall*.21*T*T*T+Lane.Share*Wide+Lane.Grow,Tall*.5*sin(1.72*T)/sin(1.72));
                    Mesh.Vertex(Kit.At(F.At(Heart+Spot)),World.RotateVector(V(1.,Lane.Tilt,0.).GetSafeNormal()),Lane.Tone);
                    if(J && K)
                    {
                        const int Here=First+J*Row+K,Under=Here-Row;
                        Mesh.Tri(Under-1,Here,Under);
                        Mesh.Tri(Under-1,Here-1,Here);
                    }
                    ++K;
                }
            }
        };
        Stroke({{-1.,-3.4,.4,-1.1,Edge},{-1.,-1.2,2.2,-.3,Ivory},{1.,1.2,2.2,.3,Ivory},{1.,3.4,.4,1.1,Edge}});
        Stroke({{-1.,0.,2.8,-.3,AmberPane},{0.,0.,3.5,0.,Candle},{1.,0.,2.8,.3,AmberPane}});
        const double Eye=Tall*.066;
        for(double End:{-1.,1.})
        {
            const V Spot=F.At(Heart+V(.2,Lean*End*Tall*.15,Tall*End*.47));
            Spun(Id,Spot,F.Turn*Outward(),12,{{.4,Eye+3.4,Edge},{2.4,Eye+1.2,Ivory},{2.4,Eye+1.2,AmberPane},{3.8,0.,Candle}});
        }
        Trim(Id,F,Heart+V(1.,-Tall*.13,-1.6),Heart+V(4.6,Tall*.13,1.6),Ivory);
    }

    // The terrace parapets are one long keyboard. It covers a crouched body and
    // a standing aim clears it. The ends are on its centre line, at deck level.
    // Free is false for one that fits between two posts.
    void Keyboard(int Id,V From,V To,int Note=0,bool Free=true)
    {
        constexpr double Tall=96.,Half=11.;
        const V Along=To-From;
        const double Long=Along.Size()*.5;
        const FBay F((From+To)*.5,atan2(Along.Y,Along.X)-Circle*.25);
        Mass(Id,F,V(-Half,-Long,0),V(Half,Long,Tall),Ivory);
        if(!Ornate)return;
        // A brass shoe runs all round its foot, with a mitre at every corner.
        const FTurn Shoe[]={{0.,Half+1.8,BrassDeep},{4.6,Half+1.8,Brass},{7.4,Half+.8,BrassPale},{8.,Half-.4,BrassDeep}};
        constexpr int Steps=UE_ARRAY_COUNT(Shoe);
        const double Reach=Free?Long-Half:Long,Lean=Free?1.:0.;
        for(double S:{-1.,1.})
        {
            Moulding(Id,F.Beside(V::ZeroVector,S>0.?0.:Circle*.5),{-Reach,-Lean},{Reach,Lean},Shoe,Steps);
            if(Free)Moulding(Id,F.Beside(V(0,S*Reach,0),S*Circle*.25),{0.,-1.},{0.,1.},Shoe,Steps);
        }
        // One round lip lies over the heads of all the keys and turns down at both ends. Between
        // posts those are out of sight.
        const Paint Worn=Tinted(Ivory,.8f);
        const double Edge=Long+(Free?1.:3.);
        Returned(Id,F,-Edge,Edge,{{92.8,Half-.2,Worn},{95.2,Half+1.,Ivory},{97.2,Half-1.,Ivory},{97.2,1.-Half,Ivory},{95.2,-Half-1.,Ivory},{92.8,.2-Half,Worn}});
        const int Count=FMath::Max(1,FMath::RoundToInt32(Long/21.));
        const double Wide=2.*Long/Count;
        // The keys have a worn ivory face on either side of the rail.
        // Their ends roll back into the solid keybed, leaving a shadow
        // on either side of a join. The sharps sit proud of that roll.
        for(int J=0;J<Count;++J)for(double S:{-1.,1.})
        {
            const double Mid=(J+.5)*Wide-Long;
            const Paint Coat=Mixed(Ivory,HoneyPale,.075+.06*sin((J+Note)*1.36));
            Sheet(Id,2,4,F.Turn.GetAxisX()*S,[&](int K,int I)
            {
                static constexpr double At[]={-.5,-.42,0.,.42,.5},Proud[]={-.28,.52,.78,.52,-.28};
                static constexpr double Z[]={7.3,16.,94.6};
                return F.At(V(S*(Half+Proud[I]),Mid+At[I]*(Wide-1.6),Z[K]));
            },[&](int K,int I){return Tinted(Coat,K?I%4?1.02f:.72f:.67f);});
        }
        for(int J=1;J<Count;++J)
        {
            // Sharps in twos and threes, as on any piano.
            const double Y=J*Wide-Long;
            const int Degree=(Note+J-1)%7;
            const bool Sharp=Degree!=2 && Degree!=6;
            const double Gap=Half+(Sharp?.7:1.5);
            Trim(Id,F,V(-Gap,Y-1.1,7),V(Gap,Y+1.1,Sharp?46.:Tall+1.8),PlumWood);
            if(!Sharp)continue;
            Ebony(Id,F,V(-Half-2.6,Y-Wide*.27,45),V(Half+2.6,Y+Wide*.27,Tall+3.2));
            if(Degree==0 || Degree==3)for(double S:{-1.,1.})
            {
                const FBay Key=F.Beside(V(S*(Half+2.95),Y,55.),S>0.?0.:Circle*.5);
                Glint(Id,Key,V::ZeroVector,3.4,5.6,1.15,BrightGold);
            }
        }
    }
    // A black key. Its sides are square and its top edges are worn round.
    void Ebony(int Id,const FBay& F,V Lo,V Hi)
    {
        const V Mid=(Lo+Hi)*.5,Half=(Hi-Lo)*.5;
        const FQuat World=Kit.Turn(F.Turn);
        auto& Mesh=Kit.Art(Id);
        auto Corner=[&](int J,double In,double Up)
        {
            const double S=J%3?-1.:1.,T=J<2?1.:-1.;
            return Kit.At(F.At(Mid+V(S*(Half.X-In),T*(Half.Y-In),Up)));
        };
        const double Shoulder=Half.Z-2.6;
        for(int J=0;J<4;++J)
        {
            const int Next=(J+1)%4;
            Mesh.Quad(Corner(J,0.,-Half.Z),Corner(Next,0.,-Half.Z),Corner(Next,0.,Shoulder),Corner(J,0.,Shoulder),PlumWood);
        }
        const int First=Mesh.P.Num();
        for(int Ring:{0,1})for(int J=0;J<4;++J)
        {
            const double S=J%3?-1.:1.,T=J<2?1.:-1.;
            Mesh.Vertex(Corner(J,Ring?2.4:0.,Ring?Half.Z:Shoulder),World.RotateVector((Ring?V(.22*S,.22*T,1.):V(S,T,.7)).GetSafeNormal()),
                Tinted(PlumWood,Ring?1.4f:1.1f));
        }
        for(int J=0;J<4;++J)
        {
            const int Next=(J+1)%4;
            Mesh.Tri(First+J,First+4+Next,First+Next);
            Mesh.Tri(First+J,First+4+J,First+4+Next);
        }
        Mesh.Tri(First+4,First+6,First+5);
        Mesh.Tri(First+4,First+7,First+6);
    }

    // Panels that a later part stands on or decorates. Pairs run -Y first.
    int RearWall=INDEX_NONE,DoorHead=INDEX_NONE,Column=INDEX_NONE;
    int Jamb[2]={},Casement[2]={},HallWall[2]={},Divider[2]={},InnerWall[2]={},WingWall[2]={},TipWall[2]={};
    int SalonFront=INDEX_NONE,SalonRear=INDEX_NONE,Gallery[2]={},Arm[2]={};
    int Facet[4]={},Lintel[3]={},Screen=INDEX_NONE,Stem=INDEX_NONE,WellRail=INDEX_NONE;
    int TipRail[2]={},OuterRail[2]={},Organ=INDEX_NONE,Ascent=INDEX_NONE,Pier=INDEX_NONE,Tiers=INDEX_NONE;
    int Cymbal[4]={},Crown=INDEX_NONE,Horn=INDEX_NONE,Mast[2]={};

    // ---- Ground floor ---------------------------------------------------
    // Walls start 24 cm down, are 30 cm thick and carry the floor at 318. Each
    // is as long as its outer face, which closes the corner with its neighbour.
    void GroundWalls()
    {
        const FBay Axis=Radial(180.),Door(V(-370,0,0),0.);
        RearWall=Kit.Panel(Part::Timber,220);
        Mass(RearWall,Axis,V(1170,-321.5,-24),V(1200,321.5,BeamZ),RoseWood);
        DoorHead=Kit.Panel(Part::Timber);
        Mass(DoorHead,Axis,V(600,-111,HeadZ),V(630,111,BeamZ),RoseWood);
        // The brass column runs from the hall to the horn.
        Column=Kit.Panel(Part::Timber,220);
        Bulk(Column,FBay(V(-738,0,0),0.),V(-14,-14,-24),V(14,14,BeamZ));
        for(int K:{0,1})
        {
            const double S=Way(K);
            const FBay Hall=HallBay(K),Seam=SeamOf(K);
            // The front door is the bell of a horn. Its flare is solid too.
            Jamb[K]=Kit.Panel(Part::Timber,200);
            Mass(Jamb[K],Axis,V(600,-S*111,-24),V(630,-S*168.8,BeamZ),RoseWood);
            Mass(Jamb[K],Door,V(0,S*150,-24),V(34,S*164,150),BrassDeep);
            Mass(Jamb[K],FBay(Door.At(V(17,S*131.5,0)),S*atan2(37.,34.)),V(-25,0,-24),V(25,S*14,150),Brass);
            Bulk(DoorHead,Axis,V(600,S*78,229),V(630,S*111,HeadZ));
            Kit.RestOn(DoorHead,Jamb[K]);

            // Open lights onto the forecourt. They are for looking and shooting
            // through, since each is narrower than a fighter.
            Casement[K]=Kit.Panel(Part::Timber);
            Mass(Casement[K],Hall,V(600,-168.8,-24),V(630,168.8,104),RoseWood);
            Mass(Casement[K],Hall,V(600,-168.8,HeadZ),V(630,168.8,BeamZ),RoseWood);
            for(double End:{-1.,1.})
            {
                Mass(Casement[K],Hall,V(600,End*122,104),V(630,End*168.8,HeadZ),RoseWood);
                Mass(Casement[K],Hall,V(607,End*36,104),V(623,End*48,HeadZ),Indigo);
            }
            Mass(Casement[K],Hall,V(630,-118,-24),V(670,118,46),DarkWood);

            HallWall[K]=Kit.Panel(Part::Timber,220);
            Mass(HallWall[K],Hall,V(1170,-321.5,-24),V(1200,321.5,BeamZ),RoseWood);
            Divider[K]=Kit.Panel(Part::Timber,200);
            Mass(Divider[K],Seam,V(621,-15,-24),V(700,15,BeamZ),DarkWood);
            Mass(Divider[K],Seam,V(700,-15,HeadZ),V(922,15,BeamZ),DarkWood);
            Mass(Divider[K],Seam,V(922,-15,-24),V(1236,15,BeamZ),DarkWood);

            InnerWall[K]=Kit.Panel(Part::Timber);
            WingWall[K]=Kit.Panel(Part::Timber,200);
            TipWall[K]=Kit.Panel(Part::Timber,200);
            Bulk(TipWall[K],TipOf(K),V(1091,-17,-24),V(1125,17,BeamZ));
        }

        const FBay Stage=WingBay(0),Cafe=WingBay(1),Garden=TipOf(1);
        Mass(InnerWall[0],Stage,V(600,-168.8,-24),V(630,168.8,BeamZ),RoseWood);
        Mass(TipWall[0],TipOf(0),V(621,-15,-24),V(1112,15,BeamZ),RoseWood);
        for(double End:{-1.,1.})
        {
            // The stage door is 210 wide.
            Mass(WingWall[0],Stage,V(1050,End*105,-24),V(1080,End*289.4,BeamZ),RoseWood);
            Mass(InnerWall[1],Cafe,V(600,End*96,108),V(630,End*168.8,HeadZ),RoseWood);
        }
        Mass(WingWall[0],Stage,V(1050,-105,HeadZ),V(1080,105,BeamZ),RoseWood);
        // The cafe serves the forecourt through a hatch 192 wide.
        Mass(InnerWall[1],Cafe,V(600,-168.8,-24),V(630,168.8,108),RoseWood);
        Mass(InnerWall[1],Cafe,V(600,-168.8,HeadZ),V(630,168.8,BeamZ),RoseWood);
        Mass(WingWall[1],Cafe,V(1050,-289.4,-24),V(1080,289.4,BeamZ),RoseWood);
        // Its garden door is 222 wide.
        Mass(TipWall[1],Garden,V(621,-15,-24),V(700,15,BeamZ),RoseWood);
        Mass(TipWall[1],Garden,V(700,-15,HeadZ),V(922,15,BeamZ),RoseWood);
        Mass(TipWall[1],Garden,V(922,-15,-24),V(1112,15,BeamZ),RoseWood);

        // The light runs round the crescent from bay to bay, outside and in.
        for(int Id:{RearWall,DoorHead})Follow(Id);
        for(int K:{0,1})for(int Id:{Jamb[K],Casement[K],HallWall[K],InnerWall[K],WingWall[K]})Follow(Id);
    }

    // ---- Upper floor ----------------------------------------------------
    // Four crossed boxes make an exact octagon. The rear half is cut into
    // steps around the stair well, and those steps end inside the salon wall.
    void Floors()
    {
        constexpr double Deep=LoftZ-BeamZ,Apothem=372.,Side=154.1,Corner=526.1;
        const FBay Plan=Octant(0.,BeamZ);
        SalonFront=Kit.Panel(Part::Floor,240);
        Bulk(SalonFront,Plan,V(-85,-Side,0),V(Apothem,Side,Deep));
        Bulk(SalonFront,Plan,V(-85,-Apothem,0),V(Side,Apothem,Deep));
        for(double Turn:{-45.,45.})Bulk(SalonFront,Octant(Turn,BeamZ),V(34,-Side,0),V(Apothem,Side,Deep));
        Kit.RestOn(SalonFront,Column);
        for(int Id:Jamb)Kit.RestOn(SalonFront,Id);

        // The well is open from X -935 to -755 and from Y -220 to 190.
        SalonRear=Kit.Panel(Part::Floor,240);
        for(int K:{0,1})
        {
            constexpr int Cuts=5;
            const double Lip=K?190.:220.;
            for(int J=0;J<Cuts;++J)
            {
                const double Y0=FMath::Lerp(Lip,Apothem,double(J)/Cuts),Y1=FMath::Lerp(Lip,Apothem,(J+1.)/Cuts);
                Bulk(SalonRear,Plan,V(Y1-Corner,Way(K)*Y0,0),V(-85,Way(K)*Y1,Deep));
            }
        }
        Bulk(SalonRear,Plan,V(-Apothem,-Side,0),V(-265,Side,Deep));
        Bulk(SalonRear,Plan,V(-336,-190,0),V(-265,190,Deep));
        Bulk(SalonRear,Plan,V(-306,-220,0),V(-265,-190,Deep));
        Kit.RestOn(SalonRear,RearWall);
        Kit.RestOn(SalonRear,SalonFront);

        // Terrace courses, as inner and outer radius and the two ends. They run
        // under the salon wall on one side and past the seam on the other.
        static constexpr double Courses[][4]={{600,720,-113,193},{720,840,-81,225},{840,960,-125,257},
            {960,1080,-194,289},{1080,1200,-263,305},{1125,1200,-321,-263}};
        for(int K:{0,1})
        {
            const double S=Hand(K);
            const FBay Hall=HallBay(K,BeamZ),Wing=WingBay(K,BeamZ);
            Gallery[K]=Kit.Panel(Part::Floor,220);
            for(const auto& C:Courses)Bulk(Gallery[K],Hall,V(C[0],S*C[2],0),V(C[1],S*C[3],Deep));
            Bulk(Gallery[K],Radial(180.,BeamZ),V(1125,S*215,0),V(1200,S*321.5,Deep));
            Kit.RestOn(Gallery[K],HallWall[K]);
            Kit.RestOn(Gallery[K],Casement[K]);
            Kit.RestOn(Gallery[K],Divider[K]);

            Arm[K]=Kit.Panel(Part::Floor,220);
            for(int J=0;J<4;++J)
            {
                const double Near=600.+120.*J;
                Bulk(Arm[K],Wing,V(Near,-S*Splay*(Near+120.),0),V(Near+120.,S*Splay*(Near+60.),Deep));
            }
            Kit.RestOn(Arm[K],WingWall[K]);
            Kit.RestOn(Arm[K],InnerWall[K]);
            Kit.RestOn(Arm[K],TipWall[K]);
            Kit.RestOn(Arm[K],Divider[K]);
        }
    }

    // ---- The lantern salon ----------------------------------------------
    // Four glazed corners carry everything above. Three sides stand open for
    // 200 cm under a lintel, and the rear is a screen with a record bench.
    void SalonWalls()
    {
        constexpr double In=348.,Out=372.,Side=154.1,High=EaveZ-LoftZ,Head=260.;
        for(int J=0;J<4;++J)
        {
            Facet[J]=Kit.Panel(Part::Glass,150);
            Mass(Facet[J],Octant(45.+90.*J,LoftZ),V(In,-Side,0),V(Out,Side,High),PlumWood);
            if(J!=2)Mass(Facet[J],Octant(90.*J,LoftZ),V(In,100,0),V(Out,Side,High),PlumWood);
            if(J!=1)Mass(Facet[J],Octant(90.*(J+1),LoftZ),V(In,-Side,0),V(Out,-100,High),PlumWood);
            Kit.RestOn(Facet[J],J==0 || J==3?SalonFront:SalonRear);
        }
        // Front, +Y and -Y. Each lintel spans two corners.
        static constexpr int Bearing[][3]={{0,0,3},{90,0,1},{270,2,3}};
        for(int J=0;J<3;++J)
        {
            Lintel[J]=Kit.Panel(Part::Timber);
            Mass(Lintel[J],Octant(Bearing[J][0],LoftZ),V(In,-100,Head),V(Out,100,High),PlumWood);
            Kit.RestOn(Lintel[J],Facet[Bearing[J][1]]);
            Kit.RestOn(Lintel[J],Facet[Bearing[J][2]]);
        }
        Screen=Kit.Panel(Part::Timber,190);
        const FBay Rear=Octant(180.,LoftZ);
        Mass(Screen,Rear,V(In,-Side,0),V(Out,Side,High),PlumWood);
        // Nobody has to walk behind the well: the bench fills that strip.
        Mass(Screen,Rear,V(267,-150,0),V(In,150,52),DarkWood);
        Kit.RestOn(Screen,SalonRear);

        const int Balcony=Kit.Panel(Part::Timber);
        Keyboard(Balcony,Octant(0.,LoftZ).At(V(360,-100,0)),Octant(0.,LoftZ).At(V(360,100,0)),0,false);
        Kit.RestOn(Balcony,SalonFront);
        WellRail=Kit.Panel(Part::Timber);
        // It turns the corner over the foot of the stair and stops short of its head.
        Mass(WellRail,V(-751,-232,LoftZ),V(-739,140,LoftZ+92.),DarkWood);
        Mass(WellRail,V(-935,-232,LoftZ),V(-751,-220,LoftZ+92.),DarkWood);
        Kit.RestOn(WellRail,SalonFront);
        // The rail over it is mitred at that corner. Its far end is cut to the slant of the salon
        // wall, and a little timber goes with it into the corner there.
        const FBay Flank(V(-745,-46,LoftZ),0.),Corner(V(-843,-226,LoftZ),-Circle*.25);
        Coping(WellRail,Flank,{-180.,-1.},180,92,6,10);
        Bullnose(WellRail,Flank,180,92,10);
        Coping(WellRail,Corner,{-94.,1.},{98.,1.},92,6,10);
        Trim(WellRail,Corner,V(-6,-103,0),V(6,-92,92),DarkWood);
        Filament(WellRail,Flank.Beside(V(6,0,0),0.),-180,180,43,3);
        // The column goes on up through the salon to the crown of the roof.
        Stem=Kit.Panel(Part::Timber,190);
        Bulk(Stem,FBay(V(-738,0,LoftZ),0.),V(-14,-14,0),V(14,14,410));
        Kit.RestOn(Stem,SalonFront);
        Kit.RestOn(Stem,Column);
    }

    // ---- Terrace parapets -----------------------------------------------
    void Parapets()
    {
        for(int K:{0,1})
        {
            const double S=Hand(K);
            const FBay Hall=HallBay(K,LoftZ),Wing=WingBay(K,LoftZ),Seam=SeamOf(K,LoftZ),Tip=TipOf(K,LoftZ);
            OuterRail[K]=Kit.Panel(Part::Timber,190);
            Keyboard(OuterRail[K],Hall.At(V(1189,-S*320,0)),Hall.At(V(1189,S*320,0)));
            Keyboard(OuterRail[K],Radial(180.,LoftZ).At(V(1189,S*228,0)),Radial(180.,LoftZ).At(V(1189,S*320,0)),3);
            Keyboard(OuterRail[K],Seam.At(V(1092,0,0)),Seam.At(V(1230,0,0)),5);
            // A planter closes the narrow end of the terrace behind the salon.
            Mass(OuterRail[K],Hall,V(1118,-S*318,0),V(1178,-S*235,56),Indigo);
            Kit.RestOn(OuterRail[K],Gallery[K]);

            const int InnerRail=Kit.Panel(Part::Timber);
            Keyboard(InnerRail,Hall.At(V(611,-S*114,0)),Hall.At(V(611,S*165,0)),2);
            Kit.RestOn(InnerRail,Gallery[K]);
            const int CourtRail=Kit.Panel(Part::Timber);
            Keyboard(CourtRail,Wing.At(V(611,-S*165,0)),Wing.At(V(611,S*165,0)),4);
            Kit.RestOn(CourtRail,Arm[K]);
            const int WingRail=Kit.Panel(Part::Timber,190);
            Keyboard(WingRail,Wing.At(V(1069,-S*287,0)),Wing.At(V(1069,S*287,0)),1);
            Kit.RestOn(WingRail,Arm[K]);
            for(int Id:{OuterRail[K],InnerRail,CourtRail,WingRail})Follow(Id);

            // The -Y tip is open for 290 cm where the steps arrive.
            TipRail[K]=Kit.Panel(Part::Timber);
            if(K)Keyboard(TipRail[K],Tip.At(V(618,0,0)),Tip.At(V(1112,0,0)));
            else
            {
                Keyboard(TipRail[K],Tip.At(V(618,0,0)),Tip.At(V(706,0,0)));
                Keyboard(TipRail[K],Tip.At(V(996,0,0)),Tip.At(V(1112,0,0)),3);
            }
            // The body of the scroll that finishes the corner.
            Bulk(TipRail[K],Tip,V(1091,-17,0),V(1125,17,162));
            Kit.RestOn(TipRail[K],Arm[K]);
        }
    }

    // ---- Ways up --------------------------------------------------------
    void Flights()
    {
        // Inside, the stair is the case of a pipe organ. The space below is
        // closed in steps that stay under the slope.
        Organ=Kit.Stairs(V(-845,-290,0),Circle*.25,480,LoftZ,176,Ivory,PlumWood);
        static constexpr double Case[][3]={{-130,-50,90},{-50,30,147},{30,110,204},{110,186,260}};
        for(const auto& C:Case)Mass(Organ,V(-933,C[0],-10),V(-757,C[1],C[2]),DarkWood);
        // A rank of pipes stands in front of the case and climbs with the treads.
        for(int J=0;J<8;++J)
        {
            const double Y=-240.+56.*J;
            Bulk(Organ,FBay(V(-748,Y,0),0.),V(-9,-28,-10),V(9,28,(Y+290.)*LoftZ/480.-8.));
        }

        // Outside, the performance steps rise 340 in 490. The space below them
        // is solid. Its slanted end is buried in the pier.
        Ascent=Kit.Stairs(V(620,-840,0),Circle*.5,490,LoftZ,260,Ivory,PlumWood);
        const FQuat Climb=FQuat(V::UpVector,Circle*.5)*FQuat(V::RightVector,-atan2(LoftZ,490.));
        const V Middle(375,-840,LoftZ*.5);
        Kit.Solid(Ascent,Middle-Climb.GetAxisZ()*77.5,V(298,127,62.5),DarkWood,Climb);
        Mass(Ascent,V(130,-967,-20),V(250,-713,230),DarkWood);
        Mass(Ascent,V(250,-967,-20),V(375,-713,148),DarkWood);
        // A solid balustrade on the outer side only. The other overlooks the seats.
        Kit.Solid(Ascent,Middle+V(0,-137,0)+Climb.GetAxisZ()*33.,V(298,7,43),Indigo,Climb);
        // The newels at both ends of it are drawn in OrganArt.
        const FBay Plain(V::ZeroVector,0.);
        Bulk(Ascent,Plain,V(640,-994,-24),V(672,-966,112));

        Pier=Kit.Panel(Part::Masonry);
        Mass(Pier,V(46,-1000,-24),V(130,-690,LoftZ),DarkWood);
        // This one runs in under the end of the arm, whose boards cover it.
        Bulk(Pier,TipOf(0),V(710,-7,-24),V(1020,83,LoftZ));
        Trim(Pier,TipOf(0),V(710,16,-24),V(1020,83,LoftZ-1.),DarkWood);
        Trim(Pier,TipOf(0),V(706,15,LoftZ-5.),V(1024,86,LoftZ+.6),HoneyDeck);
        Trim(Pier,FBay(V(88,-845,0),0.),V(-42,-156,LoftZ-5.),V(44,156,LoftZ+.5),HoneyDeck);
        Bulk(Pier,Plain,V(118,-994,LoftZ),V(160,-972,LoftZ+112.));
        const int PierRail=Kit.Panel(Part::Timber);
        Keyboard(PierRail,V(118,-989,LoftZ),V(-24,-989,LoftZ));
        Keyboard(PierRail,V(130,-701,LoftZ),V(60,-701,LoftZ));
        Kit.RestOn(PierRail,Pier);

        // Three rows of seats face the forecourt. Each is one 42 cm step. They
        // stop short of the mast, which stands in the corner by the pier.
        Tiers=Kit.Panel(Part::Timber,220);
        for(int J=0;J<3;++J)Mass(Tiers,V(104,-710+60*J,-20),V(560,-650+60*J,126-42*J),DarkWood);
    }

    // ---- The cymbal roof ------------------------------------------------
    static double CymbalZ(double Radius){return 684.+.2683*(478.-Radius);}
    void Roof()
    {
        // Each quarter has two rings of plates under the metal. They follow the
        // 15 degree slope to within 15 cm, and it can be walked on.
        for(int J=0;J<4;++J)
        {
            Cymbal[J]=Kit.Panel(Part::Roof,190);
            for(double Turn:{22.5,67.5})
            {
                const FBay F=Octant(90.*J+Turn);
                Plate(Cymbal[J],F.At(V(130,0,CymbalZ(130.))),F.At(V(300,0,CymbalZ(300.))),110,16);
                Plate(Cymbal[J],F.At(V(290,0,CymbalZ(290.))),F.At(V(474,0,CymbalZ(474.))),185,16);
            }
            Kit.RestOn(Cymbal[J],Facet[J]);
        }
        // A quarter also spans between the lintels or the screen at its ends.
        static constexpr int Spans[4][2]={{0,1},{1,3},{3,2},{2,0}};
        for(int J=0;J<4;++J)for(int End:Spans[J])Kit.RestOn(Cymbal[J],End<3?Lintel[End]:Screen);
        Crown=Kit.Panel(Part::Roof,220);
        const FBay Cup=Octant(0.);
        Bulk(Crown,Cup,V(-104,-104,744),V(104,104,812));
        Bulk(Crown,Cup,V(-78,-78,812),V(78,78,870));
        for(int Id:Cymbal)Kit.RestOn(Crown,Id);
        Kit.RestOn(Crown,Stem);
    }

    // Collision for a horn: chords round the crescent, then a thick plate just
    // behind the mouth of the bell.
    void HornBody(int Id,const FBrassHorn& B,int Chords)
    {
        for(int J=0;J<Chords;++J)
        {
            const double U0=.88*J/Chords,U1=.88*(J+1)/Chords;
            Chord(Id,B.At(U0),B.At(U1),FMath::Max(5.,B.Girth((U0+U1)*.5)*.88));
        }
        const FQuat Q=FRotationMatrix::MakeFromXZ(B.Ahead(.97),V::UpVector).ToQuat();
        Kit.Block(Id,B.At(.955),V(34,108,108)*B.Size,Q);
    }
    // Give the inside and outside of the bell the same stations and
    // transport one set of axes down the bend. This keeps a constant
    // thickness where the light from the throat used to show through
    // the underside of the flare.
    void BellWork(int Id,const FBrassHorn& B,int Round)
    {
        constexpr int Rings=18;
        const int Rows=B.Size>.5?Rings:12;
        struct FHoop
        {
            V Centre,Normal,Across,Up;
            double Radius,Flute;
        };
        FHoop Ring[Rings+1];
        V Across=B.Frame.Turn.GetAxisX();
        for(int J=0;J<=Rows;++J)
        {
            const double T=double(J)/Rows,U=.8+.2*T;
            const V N=B.Ahead(U);
            Across=(Across-N*(Across|N)).GetSafeNormal();
            Ring[J]={B.At(U),N,Across,N^Across,B.Girth(U),B.Size*3.6*FMath::Square(sin(Circle*.5*T))};
        }
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn();
        const double Wall=5.6*B.Size;
        for(bool Inside:{false,true})
        {
            for(int I=0;I<Round;++I)
            {
                const double A=Circle*I/Round,Flute=.5+.5*cos(8.*A);
                auto Spot=[&](int J)
                {
                    const FHoop& H=Ring[J];
                    const double Radius=H.Radius+H.Flute*Flute-(Inside?Wall:0.);
                    return H.Centre+(H.Across*cos(A)+H.Up*sin(A))*Radius;
                };
                const int First=Mesh.P.Num(),Next=I+1<Round?First+Rows+1:First-(Rows+1)*I;
                for(int J=0;J<=Rows;++J)
                {
                    const FHoop& H=Ring[J];
                    const double T=double(J)/Rows;
                    const V Ahead=Spot(FMath::Min(J+1,Rows))-Spot(FMath::Max(J-1,0));
                    const V Around=(H.Up*cos(A)-H.Across*sin(A))*(H.Radius+H.Flute*Flute-(Inside?Wall:0.))
                        -(H.Across*cos(A)+H.Up*sin(A))*(4.*H.Flute*sin(8.*A));
                    const V Normal=(Around^Ahead).GetSafeNormal()*(Inside?-1.:1.);
                    // An amber throat opening into warm gold, and eight
                    // flutes which catch pale reflected light on the bow.
                    Paint Tone=Inside?Mixed(Bronze,AmberPane,FMath::SmoothStep(.04,.76,T)):Mixed(BrassDeep,Brass,FMath::SmoothStep(.04,.68,T));
                    Tone=Mixed(Tone,BrassPale,FMath::SmoothStep(.64,1.,T)*.78+.18*Flute);
                    Mesh.Vertex(Kit.At(Spot(J)),World.RotateVector(Normal),Tone);
                    if(!J)continue;
                    const int A0=First+J-1,B0=Next+J-1;
                    Mesh.Tri(A0,Inside?B0:B0+1,Inside?B0+1:B0);
                    Mesh.Tri(A0,Inside?B0+1:A0+1,Inside?A0+1:B0+1);
                }
            }
        }
        const FHoop& Lip=Ring[Rows];
        const double R=Lip.Radius,S=B.Size;
        const FQuat Tilt=FRotationMatrix::MakeFromXZ(Lip.Across,Lip.Normal).ToQuat();
        Spun(Id,Lip.Centre,Tilt,Round,{{0.,R,BrassPale},{1.5*S,R+3.1*S,BrightGold},{3.8*S,R+4.4*S,BrassPale},
            {6.4*S,R+3.6*S,Brass},{8.4*S,R+.9*S,BrightGold},{8.4*S,R-2.2*S,BrassPale},{6.8*S,R-5.6*S,Brass},
            {4.*S,R-7.*S,BrassDeep},{1.4*S,R-7.*S,Brass},{0.,R-Wall,BrassPale}});
        const FHoop& Seat=Ring[0];
        const FQuat Root=FRotationMatrix::MakeFromXZ(Seat.Across,Seat.Normal).ToQuat();
        Spun(Id,Seat.Centre,Root,Round,{{0.,Seat.Radius-Wall,Bronze},{-7.*S,36.*S,BrassDeep},
            {-11.*S,26.*S,AmberPane},{-16.*S,18.*S,Bronze},{-18.*S,0.,Hollow}});
    }
    // Sides go round the tube. The bell is far wider, so its skin, its throat and its lip
    // take Round of them, and a ferrule covers the place where the two meet.
    void HornArt(int Id,const FBrassHorn& B,int Sides,int Round)
    {
        if(!Ornate)return;
        const double Size=B.Size;
        static constexpr double Ferrules[]={.2,.46,.72,.8};
        TArray<V> Line;
        TArray<double> Girth,Place;
        auto Row=[&](double U)
        {
            Line.Add(B.At(U));
            Girth.Add(B.Girth(U));
            Place.Add(U);
        };
        // The brass is tarnished beside a ferrule and bright at both ends, with no step
        // from one tone to the next.
        auto Metal=[&](int J)
        {
            const double U=Place[J],Bright=FMath::Max(1.-U/.05,(U-.86)/.14);
            double Dull=0.;
            for(double Band:Ferrules)Dull=FMath::Max(Dull,1.-FMath::Abs(U-Band)/.045);
            return Mixed(Mixed(Brass,BrassDeep,.8*Dull),BrassPale,FMath::Clamp(Bright,0.,1.));
        };
        const int Bends=Sides+16;
        for(double U:{0.,.012,.03,.06})Row(U);
        for(int J=0;J<=Bends;++J)Row(.1+.7*J/Bends);
        Sweep(Id,Line,Girth,Sides,Metal);
        BellWork(Id,B,Round);
        auto Pose=[&](double U){return FQuat::FindBetweenNormals(V::UpVector,B.Ahead(U));};
        for(double U:Ferrules)
        {
            const double R=B.Girth(U);
            Spun(Id,B.At(U),Pose(U),U<.8?Sides:Round,{{-9.*Size,R-3.*Size,Bronze},{-7.*Size,R+2.*Size,Brass},
                {-5.*Size,R+4.2*Size,BrassPale},{-3.6*Size,R+4.3*Size,BrightGold},{-3.*Size,R+3.6*Size,NightBlue},
                {3.*Size,R+3.6*Size,Iris},{3.6*Size,R+4.3*Size,BrightGold},{5.*Size,R+4.2*Size,BrassPale},
                {7.*Size,R+2.*Size,Brass},{9.*Size,R-3.*Size,Bronze}});
        }
        // A hollow mouthpiece with a round rim.
        const double Cup=B.Girth(0.);
        Spun(Id,B.At(0.),Pose(0.),Sides,{{9.*Size,0.,BrassDeep},{2.*Size,.66*Cup,BrassDeep},{-1.5*Size,.9*Cup,BrassPale},{1.5*Size,1.06*Cup,BrassPale}});
        // Recessed pads of pearl in gilt cups. The middle valve is
        // pressed, with a cool flash of enamel round its shorter stem.
        for(int J=0;J<3;++J)
        {
            const double U=.5+.045*J,Low=B.Girth(U),Top=Low+46.*Size,Tip=Low+(J==1?64.:82.)*Size;
            const V Root=B.At(U);
            Spun(Id,Root,FQuat::FindBetweenNormals(V::UpVector,(B.Frame.Base-Root).GetSafeNormal()),FMath::Max(7,Sides-5),
                {{Low-5.*Size,14.*Size,Bronze},{Low+6.*Size,15.6*Size,Brass},{Low+12.*Size,14.*Size,BrassDeep},
                {Top-8.*Size,14.*Size,Brass},{Top-8.*Size,14.*Size,BrassDeep},{Top-6.*Size,16.*Size,BrassPale},
                {Top-3.*Size,15.6*Size,J==1?AquaGlass:NightBlue},{Top,15.*Size,BrassPale},{Top+Size,5.*Size,BrassDeep},
                {Top+Size,5.*Size,Brass},{Tip,5.*Size,Brass},{Tip,5.*Size,Bronze},{Tip+Size,12.*Size,BrassDeep},
                {Tip+5.*Size,12.4*Size,BrassPale},{Tip+7.*Size,10.*Size,BrightGold},{Tip+6.6*Size,8.6*Size,Bronze},
                {Tip+6.6*Size,8.6*Size,Ivory},{Tip+8.4*Size,6.2*Size,Pearl},{Tip+9.5*Size,0.,J==1?MintGlow:Pearl}});
        }
    }

    // The great horn stands in the cup of the cymbal with its bell to the path.
    // Two stays brace it across its own plane.
    void GreatHorn()
    {
        const FBrassHorn B{FBay(Salon+Lift(1156.),.3),.74};
        Horn=Kit.Panel(Part::Roof,280);
        HornBody(Horn,B,8);
        Kit.RestOn(Horn,Crown);
        if(!Ornate)return;
        HornArt(Horn,B,26,56);
        Spun(Horn,Salon+Lift(872.),18,{{-8.,47.,BrassDeep},{3.,45.,BrassDeep},{12.,36.,Brass},{23.,31.,Brass},{28.,32.4,BrassPale},{31.,29.,BrassDeep}});
        for(double S:{-1.,1.})
        {
            const V Foot=Salon+B.Frame.Turn.RotateVector(V(0,S*92.,0))+Lift(842.);
            Tube(Horn,Foot,B.At(S>0.?.5:.27),7,BrassPale,10);
            Spun(Horn,Foot,8,{{0.,12.,Brass},{7.,9.8,BrassPale},{11.,4.8,BrassPale},{12.,0.,BrassPale}},true);
        }
    }

    // ---- Rigging --------------------------------------------------------
    // A coral sail hangs from a mast at each tip of the crescent and is held
    // out by a pair of ground posts. It needs the mast and the posts, so it
    // comes down with either.
    void Rigging()
    {
        constexpr double Truck=1060.;
        // The two post heads for each side: outer, then front.
        const V Heads[2][2]={{V(20,-1290,540),V(700,-1010,480)},{V(40,1290,470),V(660,1010,430)}};
        for(int K:{0,1})
        {
            const FBay Step=TipOf(K);
            const V Foot=Step.At(V(600,0,0)),Peak=Foot+Lift(Truck-34.);
            Mast[K]=Kit.Panel(Part::Timber,240);
            Bulk(Mast[K],Step,V(584,-16,-24),V(616,16,Truck));
            const int Posts=Kit.Panel(Part::Timber,130);
            for(const V& Cleat:Heads[K])Bulk(Posts,FBay(V(Cleat.X,Cleat.Y,0),0.),V(-10,-10,-24),V(10,10,Cleat.Z+14.));
            const int Sail=Kit.Tether(Mast[K],Posts);
            Canvas(Sail,Peak,Heads[K][0],Heads[K][1]);
            // Paper lanterns run from each mast to the lip of the roof.
            const int String=Kit.Tether(Mast[K],Cymbal[K?0:3]);
            const V From=Foot+Lift(810.),To=Octant(Way(K)*50.).At(V(476,0,680));
            auto Cord=[&](double T){return FMath::Lerp(From,To,T)-Lift(300.*T*(1.-T));};
            if(!Ornate)continue;
            Bough(String,10,1.7,1.7,PlumWood,5,Cord);
            for(int J=1;J<=4;++J)Lantern(String,Cord(J*.2),7,J%2?14.:11.,J%2?0xff7a34:0xff5a4c);

            // The spar tapers, with a round brass band where the rigging is made fast.
            Turned(Mast[K],Foot,-10,420,20,17,RoseWood,18);
            Turned(Mast[K],Foot,420,Truck,17,10,RoseWood,18);
            Socle(Mast[K],Foot,28,23.6,19.7,38,18);
            for(double Z:{300.,448.,810.,1028.})
            {
                const double R=FMath::Lerp(20.,10.,Z/Truck);
                Spun(Mast[K],Foot,18,{{Z-10.,R-.4,BrassDeep},{Z-5.6,R+3.9,Brass},{Z,R+5.,BrassPale},{Z+5.6,R+3.9,Brass},{Z+10.,R-.4,BrassDeep}},true);
            }
            Spun(Mast[K],Foot+Lift(Truck+12.),10,{{-14.,9.4,BrassDeep},{-5.,16.3,Brass},{5.,16.3,BrassPale},{13.,10.9,BrassPale},{17.,0.,Brass}},true);
            Pennant(Mast[K],Foot+Lift(Truck-6.),K?1.9:1.6);
            for(const V& Cleat:Heads[K])
            {
                constexpr double Knob=12.4;
                const V Base(Cleat.X,Cleat.Y,0);
                const Paint Shade=Tinted(PlumWood,.6f);
                Turned(Posts,Base,-8,Cleat.Z-12.,13,8.2,RoseWood,16);
                Socle(Posts,Base,20.4,16.6,12.7,24,16);
                // A brass ferrule closes the head of the post, right up to the foot of a finial. The
                // sail's line goes twice round the neck of that and leaves over the upper turn.
                Spun(Posts,Cleat,12,{{-25.,7.8,BrassDeep},{-23.,9.7,Brass},{-20.,9.7,BrassPale},{-18.,8.9,BrassDeep},{-8.,.76*Knob,BrassDeep}});
                Finial(Posts,Cleat-Lift(8.),Knob,12);
                Spun(Posts,Cleat,12,{{-5.,7.4,Shade},{-3.8,10.2,PlumWood},{-1.8,10.4,PlumWood},{-.8,9.,Shade},{.2,11.2,PlumWood},{2.2,11.2,PlumWood},{3.2,9.6,Shade}},true);
                RingBed(Posts,Base,20,47,1.75,30+2*K+(Cleat.X>100.?1:0));
            }
        }
    }

    // Cloth lives in the wind material, where the first UV channel is sway. It
    // is nothing along the ropes, so every edge stays on its line.
    void Canvas(int Id,V Peak,V Outer,V Front)
    {
        const V Middle=(Peak+Outer+Front)/3.;
        auto Eased=[&](V P){return P+(Middle-P).GetSafeNormal()*30.;};
        const V A=Eased(Peak),B=Eased(Outer),D=Eased(Front),Foot=D-B;
        V Up=((B-A)^(D-A)).GetSafeNormal();
        if(Up.Z<0.)Up*=-1.;
        // Hollow edges and a full belly, as a cut sail has.
        auto Cloth=[&](double U,double W)
        {
            const double Bow=sin(W*Circle*.5),T=U*(1.-.1*Bow);
            const double Aside=.5+(W-.5)*(1.-.16*sin(T*Circle*.5));
            return A+(FMath::Lerp(B,D,Aside)-A)*T+Up*(26.*sin(T*Circle*.5)*Bow);
        };
        // Three plates in the plane of the cloth follow it to about 15 cm.
        const double Tall=((B-A)^(D-A)).Size()/Foot.Size();
        const FQuat Lie=FRotationMatrix::MakeFromZX(Up,Foot).ToQuat();
        static constexpr double Bands[][2]={{.8,.16},{.48,.16},{.2,.12}};
        for(const auto& Band:Bands)
            Kit.Block(Id,Cloth(Band[0],.5)-Up*8.,V(.43*Band[0]*Foot.Size(),Band[1]*Tall,5),Lie);
        if(!Ornate)return;

        constexpr int Gores=6,Rows=10,Halves=2;
        auto& Mesh=Kit.Ribbon(Id);
        const FQuat World=Kit.Turn();
        const bool Mirrored=((Foot^(B-A))|Up)<0.;
        for(int G=0;G<Gores;++G)
        {
            const int First=Mesh.P.Num();
            for(int J=0;J<=Rows;++J)for(int K=0;K<=Halves;++K)
            {
                const double U=FMath::Max(.004,double(J)/Rows),W=(G+double(K)/Halves)/Gores;
                V Normal=(Cloth(U,W+.01)-Cloth(U,W-.01))^(Cloth(U+.01,W)-Cloth(U-.01,W));
                if((Normal|Up)<0.)Normal*=-1.;
                Paint Dye=J==Rows?Ivory:G%2?CoralPale:CoralDeep;
                Dye.Rough=float(.5*sin(U*Circle*.5)*sin(W*Circle*.5));
                Mesh.Vertex(Kit.At(Cloth(U,W)),World.RotateVector(Normal.GetSafeNormal()),Dye);
                if(!J || !K)continue;
                const int P11=First+J*(Halves+1)+K,P10=P11-1,P01=P10-Halves,P00=P01-1;
                Mesh.Tri(P00,Mirrored?P11:P10,Mirrored?P10:P11);
                Mesh.Tri(P00,Mirrored?P01:P11,Mirrored?P11:P01);
            }
        }
        // Bolt ropes bend where the cloth does, so neither leaves the other. A brass
        // thimble at each corner takes the lashing to its fixing.
        Bough(Id,Rows,3.4,3.4,Ivory,7,[&](double T){return Cloth(T,0.);});
        Bough(Id,Rows,3.4,3.4,Ivory,7,[&](double T){return Cloth(T,1.);});
        Bough(Id,Gores*Halves,3.4,3.4,Ivory,7,[&](double T){return Cloth(1.,T);});
        for(const V& Corner:{A,B,D})Ball(Id,Corner,V(6.4),Brass,10);
        Tube(Id,Peak,A,3.,PlumWood,7);
        Tube(Id,Outer,B,3.,PlumWood,7);
        Tube(Id,Front,D,3.,PlumWood,7);
        for(double T:{.4,.68})Lantern(Id,Cloth(T,1.),12,15);
    }
    // A long swallow-tailed streamer. Sway grows towards the free end.
    void Pennant(int Id,V Hoist,double Reach)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Ribbon(Id);
        // Every flag on the island flies with the same breeze.
        const V Wind=Kit.Heading.UnrotateVector(V(.912,.41,0.)),Aside(-Wind.Y,Wind.X,0.);
        constexpr int Folds=14;
        // The middle of the free end is cut back between the two tails.
        auto Spot=[&](int J,int Side)
        {
            const double T=double(J)/Folds-(J==Folds && Side==1?.065:0.);
            return Hoist+Wind*(100.*Reach*T)+Aside*(13.*sin(5.*T)*T)+Lift((Side-1.)*(15.-10.*T)-34.*T*T);
        };
        for(int J=0;J<Folds;++J)
        {
            // Each length of colour has its own edges, but the light runs on over them.
            const int First=Mesh.P.Num();
            const Paint& Dye=J/2%3==2?Ivory:CoralDeep;
            for(int Row:{J,J+1})
            {
                const double T=double(Row)/Folds;
                const V Along=Wind*(100.*Reach)+Aside*(13.*(sin(5.*T)+5.*T*cos(5.*T)))-Lift(68.*T);
                const V Normal=Kit.Turn().RotateVector((Along^V::UpVector).GetSafeNormal());
                for(int Side=0;Side<3;++Side)
                {
                    Mesh.Vertex(Kit.At(Spot(Row,Side)),Normal,Dye);
                    Mesh.UV.Last().X=1.9*T;
                }
            }
            for(int K:{First,First+1})
            {
                Mesh.Tri(K,K+4,K+3);
                Mesh.Tri(K,K+1,K+4);
            }
        }
    }

    // ---- Furniture and cover --------------------------------------------
    // Rope lacing up the side of a drum, drawn as one zigzag. It lies on the shell, so only
    // the half of the rope that shows is there.
    void Lacing(int Id,V Foot,double Lo,double Hi,double Radius,int Turns)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        for(int J=0;J<2*Turns;++J)
        {
            V Peg[2],Out[2];
            for(int End:{0,1})
            {
                const double A=(J+End)*Circle/(2.*Turns);
                Out[End]=V(cos(A),sin(A),0);
                Peg[End]=Foot+Out[End]*Radius+Lift((J+End)%2?Hi:Lo);
            }
            const V Along=(Peg[1]-Peg[0]).GetSafeNormal();
            const int First=Mesh.P.Num();
            for(int End:{0,1})
            {
                const V Aside=(Along^Out[End]).GetSafeNormal();
                for(int Side:{-1,0,1})
                    Mesh.Vertex(Kit.At(Peg[End]+Aside*(1.4*Side)+Out[End]*(Side?-1.2:1.2)),Kit.Turn().RotateVector((Aside*Side+Out[End]*.7).GetSafeNormal()),Ivory);
            }
            for(int K:{First,First+1})
            {
                Mesh.Tri(K,K+4,K+1);
                Mesh.Tri(K,K+3,K+4);
            }
        }
    }
    void Drum(int Id,V Foot,double Radius,double Tall,Paint Shell,int Sides)
    {
        if(!Ornate)return;
        const double R=Radius;
        Turned(Id,Foot,-4,Tall-5,R-2,R-2,Shell,Sides);
        // Two rolled hoops. The upper one holds the skin, which dips over its edge.
        Spun(Id,Foot,Sides,{{3.,R-2.2,BrassDeep},{6.5,R+.4,BrassPale},{10.,R-2.2,BrassDeep}},true);
        Spun(Id,Foot,Sides,{{Tall-10.,R-2.2,BrassDeep},{Tall-7.2,R+.3,Brass},{Tall-2.6,R+.2,BrassPale},{Tall-1.,R-2.4,Brass},
            {Tall-1.,R-2.4,Tinted(Ivory,.78f)},{Tall,R-5.,Ivory},{Tall,R-5.,Ivory},{Tall,0.,Ivory}},true);
    }
    // A cymbal is one thin skin, from under its cup out to the edge and back, with two dark lines
    // left on it by the lathe. R is its edge.
    void Splash(int Id,V At,FQuat Pose,double R,int Sides)
    {
        const double S=R/28.2;
        Spun(Id,At,Pose,Sides,{{-1.6*S,0.,BrassDeep},{-4.6*S,27.8*S,BrassDeep},{-4.1*S,28.2*S,BrassPale},{-2.9*S,23.4*S,BrassPale},{-2.7*S,22.4*S,BrassDeep},
            {-1.2*S,17.*S,BrassPale},{-.4*S,13.6*S,BrassDeep},{1.*S,8.*S,BrassPale},{4.2*S,5.4*S,Brass},{5.4*S,0.,BrassPale}});
    }
    // What makes a lounge kit of the drum table on the stage. The middle drum is played, the coral
    // one is the drummer's seat, and the brushes lie where they were put down. X is away from the
    // seats in the court. The stands are thin, and stay within a hand of the drums.
    void Cocktail(int Id,const FBay& F)
    {
        if(!Ornate)return;
        // The ride is clamped to the side of the middle drum and leans towards whoever plays it.
        const V Rod(34,-17,0);
        Turnery(Id,F.At(Rod+Lift(18)),F.At(Rod+Lift(118)),8,{{0.,0.,BrassPale},{.8,1.6,Brass},{93.,1.3,BrassPale},{94.,2.5,BrassDeep},{96.,2.5,Brass},
            {97.4,1.,BrassPale},{106.,.9,BrassPale},{106.8,0.,BrassPale}});
        for(double Z:{31.,59.})Turnery(Id,F.At(V(29,-14.5,Z)),F.At(V(39,-19.5,Z)),7,{{0.,2.4,BrassDeep},{7.4,2.6,Brass},{8.8,1.5,BrassPale},{9.3,0.,BrassPale}});
        Splash(Id,F.At(Rod+Lift(117.4)),F.Turn*FQuat(V::ForwardVector,-.2)*FQuat(V::RightVector,-.12),26,24);
        // The hi-hat stands between that drum and the one beside it.
        const V Hat(-16,-48,0);
        Spun(Id,F.At(Hat),10,{{3.4,8.4,PlumWood},{4.8,8.8,BrassDeep},{6.,6.4,Brass},{8.,1.6,BrassPale},{8.,1.2,Brass},{103.,1.,BrassPale},{104.,0.,BrassPale}});
        Splash(Id,F.At(Hat+Lift(87)),F.Turn*FQuat(V::ForwardVector,Circle*.5),15.5,18);
        Splash(Id,F.At(Hat+Lift(93)),F.Turn,15.5,18);
        for(double S:{-1.,1.})
        {
            // A wire brush: a turned grip, and a fan of wires that rests on the skin.
            const FBay Brush(F.At(V(-3,7.*S+6.,74.9)),F.Turn*FQuat(V::UpVector,Circle*.25+.42*S));
            Turnery(Id,Brush.Base,Brush.At(V(1,0,.05)),7,{{-1.,.5,Brass},{.6,1.1,BrassPale},{2.,.9,CoralDeep},{14.,1.1,CoralDeep},{15.6,.8,BrassPale},{16.4,0.,Brass}});
            Sheet(Id,1,6,V::UpVector,[&](int J,int I){return Brush.At(V(J?-13.:-.6,(I-3)*(J?2.2:.25),J?-.5:.1));},
                [](int,int I){return I%2?BrassDeep:BrassPale;});
        }
        Spun(Id,F.At(V(0,78,0)),18,{{45.6,18.,Tinted(Velvet,.6f)},{48.4,19.6,Velvet},{51.6,17.,Velvet},{53.,8.,Velvet},{52.6,0.,Tinted(Velvet,.7f)}});
    }
    // A marching drum serves as a table between two low ones. Played is the set on the stage.
    void DrumTable(V Foot,double Angle,int Floor,Paint Shell,bool Played=false)
    {
        const int Id=Kit.Panel(Part::Prop);
        const FBay F(Foot,Angle);
        Bulk(Id,F,V(-32,-32,-4),V(32,32,74));
        for(double End:{-1.,1.})Bulk(Id,F,V(-16,End*78-16,-4),V(16,End*78+16,46));
        if(Floor!=INDEX_NONE)Kit.RestOn(Id,Floor);
        Drum(Id,Foot,36,74,Shell,22);
        Lacing(Id,Foot,11,64,35,7);
        for(double End:{-1.,1.})Drum(Id,F.At(V(0,End*78,0)),19,46,End>0.?CoralDeep:Indigo,16);
        if(!Ornate)return;
        if(Played)
        {
            Cocktail(Id,F);
            return;
        }
        // A lit glass and a cup that has an inside.
        Spun(Id,Foot+V(9,-7,0),12,{{73.8,5.4,AmberPane},{77.5,6.2,Candle},{86.,4.8,Candle},{88.,3.2,AmberPane},{87.,0.,Candle}});
        Spun(Id,Foot+V(-11,9,0),12,{{73.8,3.,BrassDeep},{77.,4.4,Brass},{83.,5.5,BrassPale},{83.,4.7,BrassPale},{79.,3.6,DarkWood},{79.,0.,DarkWood}});
    }

    // A grand piano in the open court. The case is solid to the ground, so it
    // is honest cover, and the raised lid throws its colour at the seats.
    void Piano()
    {
        const int Id=Kit.Panel(Part::Prop,170);
        const V Foot(430,315,0);
        const FBay F(Foot,Circle*.5+.35);
        // Three boxes step in with the hollow side, and two make up the lid.
        Bulk(Id,F,V(-112,-72,-20),V(-4,66,100));
        Bulk(Id,F,V(-4,-72,-20),V(40,38,100));
        Bulk(Id,F,V(40,-72,-20),V(100,2,100));
        Bulk(Id,F,V(-168,-17,-10),V(-134,17,46));
        constexpr double Tilt=.72;
        const V Hinge(0,-72,103);
        const FQuat Open(V::ForwardVector,Tilt);
        Kit.Block(Id,F.At(Hinge+Open.RotateVector(V(-40,68,0))),V(52,68,3),F.Turn*Open);
        Kit.Block(Id,F.At(Hinge+Open.RotateVector(V(54,42,0))),V(42,42,3),F.Turn*Open);
        if(!Ornate)return;
        // The outline runs along the bass side, round the tail and back up the
        // hollow treble side, as one fair curve between the two corners by the keys.
        static const V Plan[]={V(44,-72,0),V(74,-72,0),V(95,-62,0),V(104,-40,0),V(101,-16,0),V(84,2,0),V(58,14,0),V(34,28,0),V(14,48,0),V(-6,64,0),V(-34,72,0),V(-64,72,0)};
        constexpr int Cols=24;
        V Rim[Cols+1],Side[Cols+1];
        for(int J=0;J<=Cols;++J)Rim[J]=J==0?V(-94,-72,0):J==Cols?V(-94,72,0):Fair(Plan,UE_ARRAY_COUNT(Plan),(J-1.)/(Cols-2.));
        for(int J=0;J<=Cols;++J)
        {
            const V Along=Rim[FMath::Min(J+1,Cols)]-Rim[FMath::Max(J-1,0)];
            Side[J]=V(Along.Y,-Along.X,0).GetSafeNormal();
        }
        // One line round the case: its share of the plan, how much further out, how high.
        struct FRail
        {
            double Share,Swell,Up;
            Paint Tone;
        };
        auto Band=[&](V Toward,bool Across,std::initializer_list<FRail> Rails)
        {
            const FRail* Rail=Rails.begin();
            const int Rows=int(Rails.size())-1;
            auto Spot=[&](int J,int I){return F.At(Rim[I]*Rail[J].Share+Side[I]*Rail[J].Swell+Lift(Rail[J].Up));};
            Sheet(Id,Rows,Cols,Toward,Spot,[&](int J,int){return Rail[J].Tone;});
            // The end under the keys is square.
            for(int J=0;Across && J<Rows;++J)Fade(Id,Spot(J,Cols),Spot(J,0),Spot(J+1,0),Spot(J+1,Cols),Rail[J].Tone,Rail[J+1].Tone);
        };
        const V Tail=F.Turn.RotateVector(Side[Cols/2]);
        Band(Tail,true,{{.84,0.,-6.,Tinted(PlumWood,.6f)},{.856,0.,34.,PlumWood},{.9,0.,54.,PlumWood}});
        Band(Tail,true,{{.9,0.,54.,BrassDeep},{.95,0.,56.6,Brass},{1.,.2,60.4,BrassPale}});
        Band(Tail,false,{{1.,0.,60.4,Indigo},{1.,0.,95.,Tinted(Indigo,1.25f)}});
        Band(Tail,false,{{1.,-.2,95.,BrassDeep},{1.,1.2,98.,BrassPale},{1.,-.2,101.,Brass}});
        // Over the rounded rim and down to the strings.
        Band(V::UpVector,false,{{1.,-.2,101.,Indigo},{1.,-2.4,102.2,Tinted(Indigo,1.3f)},{1.,-6.,101.,Indigo},{1.,-6.2,94.,Tinted(Indigo,.6f)}});
        Trim(Id,F,V(-94,-71.8,60),V(-87,71.8,101.6),Indigo);

        // A flat board cut to the outline, as one fan.
        auto Fan=[&](V Heart,V Face,bool Over,Paint Middle,Paint Border,TFunctionRef<V(int)> Edge)
        {
            auto& Mesh=Kit.Art(Id);
            const int First=Mesh.P.Num();
            const V Normal=Kit.Turn().RotateVector(Face);
            Mesh.Vertex(Kit.At(Heart),Normal,Middle);
            for(int J=0;J<=Cols;++J)Mesh.Vertex(Kit.At(Edge(J)),Normal,Border);
            for(int J=0;J<=Cols;++J)
            {
                const int Here=First+1+J,Next=First+1+(J+1)%(Cols+1);
                Mesh.Tri(First,Over?Next:Here,Over?Here:Next);
            }
        };
        Fan(F.At(V(-8,-14,95)),V::UpVector,true,HoneyPale,Tinted(HoneyPale,.74f),[&](int J){return F.At(Rim[J]-Side[J]*5.4+Lift(95.));});
        // The lid is the same outline swung up on the bass side.
        const FQuat Swung=F.Turn*Open;
        auto Lid=[&](int J,double Swell,double Up){return F.At(Hinge+Open.RotateVector(Rim[J]+Side[J]*Swell+V(0,72,Up)));};
        Fan(F.At(Hinge+Open.RotateVector(V(-8,58,3))),Swung.GetAxisZ(),true,Tinted(Indigo,1.3f),Indigo,[&](int J){return Lid(J,0.,3.);});
        Fan(F.At(Hinge+Open.RotateVector(V(-8,58,-3))),-Swung.GetAxisZ(),false,CoralPale,Tinted(CoralPale,.8f),[&](int J){return Lid(J,0.,-3.);});
        auto Lip=[&](int J,int I){return Lid(I,J==1?1.2:0.,3.*(J-1));};
        auto Gilt=[](int J,int){return J==1?BrassPale:Brass;};
        Sheet(Id,2,Cols,Swung.RotateVector(Side[Cols/2]),Lip,Gilt);
        for(int J:{0,1})Fade(Id,Lip(J,Cols),Lip(J,0),Lip(J+1,0),Lip(J+1,Cols),Gilt(J,0),Gilt(J+1,0));
        for(int J=0;J<9;++J)Tube(Id,F.At(V(-70,-60+13*J,97)),F.At(V(76-J*J*1.6,-60+9*J,97)),.8,Brass,3);
        Tube(Id,F.At(V(20,40,98)),F.At(Hinge+Open.RotateVector(V(20,100,-2))),1.8,Brass,6);
        // Keybed and cheeks at the player's end. Every key has a round lip, and the fallboard
        // behind them bears the house crescent.
        Trim(Id,F,V(-114,-68,60),V(-93,68,72),Indigo);
        for(double End:{-1.,1.})Trim(Id,F,V(-114,End*62,60),V(-93,End*71,84),Indigo);
        for(int J=0;J<14;++J)
        {
            constexpr double Key=124./14.;
            const double Y=Key*(J+.5)-62.;
            const Paint Coat=Mixed(Ivory,HoneyPale,.06+.06*sin(J*2.2));
            Sheet(Id,3,2,V::UpVector,[&](int K,int I)
            {
                static constexpr double Out[]={-113.4,-113.6,-112.4,-93.},Up[]={71.6,75.4,76.3,76.5};
                return F.At(V(Out[K],Y+(I-1)*(.5*Key-.28),Up[K]-(I==1?0.:.24)));
            },[&](int K,int){return K?Coat:Tinted(Coat,.66f);});
            if(J%7==2 || J%7==6)continue;
            const Paint Crest=Tinted(PlumWood,1.4f);
            Moulding(Id,F.Beside(V(0,Y+.5*Key,0),-Circle*.25),Sawn(-107.4),Sawn(-93.4),{{74.6,2.4,PlumWood},{78.4,2.2,PlumWood},{79.6,1.4,Crest},
                {79.6,-1.4,Crest},{78.4,-2.2,PlumWood},{74.6,-2.4,PlumWood}});
        }
        const FBay Fall=F.Beside(V(-94,0,0),Circle*.5);
        Purfling(Id,Fall,0,-58,58,82,98.4);
        Crescent(Id,Fall,V(.3,0,90.2),6.4,.8,12);
        for(double S:{-1.,1.})Glint(Id,Fall,V(.4,S*13.,90.2),2.6,3.8,.9,BrightGold);
        for(double Y:{-9.,0.,9.})Batten(Id,F.Beside(V(0,Y,0),Circle*.25),77,97,-1.7,1.7,7,8.6,BrassPale);
        Drum(Id,F.At(V(-151,0,0)),19,46,Velvet,16);

        // Tonight's tune stands on a desk that leans back under the lid.
        Trim(Id,F,V(-87.4,-66,97.6),V(-61,66,101.2),Indigo);
        const FBay Desk(F.At(V(-72,12,101.2)),F.Turn*FQuat(V::UpVector,Circle*.5)*FQuat(V::RightVector,-.3));
        Batten(Id,Desk,-42,42,-2,0,-.4,25,RoseWood);
        Batten(Id,Desk,-42.6,42.6,-.4,4.4,-1,1,Brass);
        const Paint Paper(0xfff0d6,.94f);
        for(double S:{-1.,1.})
        {
            // A page curls at its outer edge and dips into the fold.
            Sheet(Id,2,3,Desk.Turn.GetAxisX(),[&](int J,int I)
            {
                const double Curl=I==3?1.5:I==0?.9:.25;
                return Desk.At(V(.3+Curl*(J==2?1.25:.8),S*(.6+7.8*I),1.2+10.8*J));
            },[&](int J,int I){return Tinted(Paper,I==0?.8f:J==2?1.f:.94f);});
            // Three staves of swing: one long note and two short.
            for(int K=0;K<3;++K)
            {
                const double Z=5.+6.2*K,Middle=S*12.;
                Inlay(Id,Desk,1.05,Middle-6.6,Middle+6.6,Z,Z+.4,PlumWood);
                for(double Beat:{-4.8,.6,3.4})Inlay(Id,Desk,1.15,Middle+Beat-.8,Middle+Beat+.8,Z+.9+.7*((K+int(Beat+5.))%3),Z+2.1+.7*((K+int(Beat+5.))%3),PlumWood);
            }
        }
        // A brass lamp bends over the page. Its shade is brightest next to the bulb.
        Spun(Id,F.At(V(-79,60,101)),10,{{0.,5.2,BrassDeep},{1.6,5.4,Brass},{2.6,3.4,BrassPale},{4.,1.1,Brass}});
        Bough(Id,9,1.,.8,Brass,6,[&](double T)
        {
            const double W=1.-T;
            return F.At(V(-79,60,103)*(W*W*W)+V(-78,63,136)*(3.*W*W*T)+V(-82,53,152)*(3.*W*T*T)+V(-86,36,142)*(T*T*T));
        });
        const FQuat Tip=FQuat::FindBetweenNormals(V::UpVector,F.Turn.RotateVector(V(-.3,.2,.93)).GetSafeNormal());
        Spun(Id,F.At(V(-86,36,141)),Tip,12,{{-1.6,0.,Candle},{-2.2,3.4,Candle},{-6.6,7.,AmberPane},{-7.4,7.8,BrassPale},{-6.4,8.,Brass},
            {-2.2,5.4,BrassPale},{.6,2.4,Brass},{2.4,1.6,BrassDeep},{3.,0.,BrassPale}});
        Spun(Id,F.At(V(-86,36,141)),Tip,8,{{-7.4,0.,Pearl},{-6.4,1.9,Candle},{-4.2,2.4,Candle},{-2.,1.2,AmberPane}});

        // The singer and the tenor share the crook of the case, which already keeps feet out.
        Microphone(Id,F.Beside(V(48,58,3.4),Circle*.25));
        Saxophone(Id,F.Beside(V(78,27,3.4),Circle*.25+.25));
    }
    // A spring microphone. The capsule hangs in its ring like a moon in a halo, on a stand with a
    // clutch halfway up. X is the way it looks.
    void Microphone(int Id,const FBay& F)
    {
        if(!Ornate)return;
        constexpr double Tall=146.;
        Spun(Id,F.Base,14,{{0.,12.,Bronze},{1.2,12.6,BrassDeep},{2.8,11.6,BrassPale},{4.2,6.8,Brass},{6.,2.8,BrassDeep},{8.4,2.2,BrassPale},
            {8.4,1.5,Brass},{82.,1.5,BrassPale}});
        Spun(Id,F.Base,10,{{80.,1.4,BrassDeep},{81.6,2.9,Brass},{88.4,2.9,BrassPale},{90.,1.,BrassDeep},{90.,1.,Brass},{Tall-16.,1.,BrassPale},
            {Tall-16.,1.,BrassDeep},{Tall-14.6,2.6,BrassPale},{Tall-11.8,1.5,Brass}});
        const V Heart=F.At(V(0,0,Tall));
        const FQuat Look=F.Turn*Outward();
        Spun(Id,Heart,Look,26,{{-1.7,10.9,BrassDeep},{-1.2,12.1,Brass},{0.,12.6,BrassPale},{1.2,12.1,BrightGold},{1.7,10.9,BrassPale},{1.2,9.7,Brass},
            {0.,9.2,BrassDeep},{-1.2,9.7,BrassDeep},{-1.7,10.9,BrassDeep}});
        // The grille is turned in rings over a dark cloth.
        Spun(Id,Heart,Look,18,{{-3.6,0.,BrassDeep},{-3.2,4.4,Bronze},{-1.6,6.2,Brass},{1.4,6.2,BrassPale},{2.4,5.4,BrightGold},{2.4,5.4,Hollow},{2.,4.6,Hollow},
            {2.9,3.9,Pearl},{2.3,3.1,Hollow},{3.1,2.3,Pearl},{2.6,1.5,Hollow},{3.2,0.,Pearl}});
        for(int J=0;J<8;++J)
        {
            const double A=Circle*(J+.5)/8.;
            const V Out(0,cos(A),sin(A));
            Tube(Id,F.At(Lift(Tall)+Out*5.8),F.At(Lift(Tall)+Out*9.8),.5,J%2?BrassPale:BrassDeep,4);
        }
    }
    // A tenor saxophone on its stand. X is the way the bell looks.
    void Saxophone(int Id,const FBay& F)
    {
        if(!Ornate)return;
        // Each place is how far along X, the girth, and how high. The first line runs from the
        // mouthpiece down the body and round the bow, and the second opens into the bell.
        static const V Body[]={V(-20,1.1,82.5),V(-15.5,1.3,85.6),V(-9.6,1.35,86.4),V(-5.6,1.5,82),V(-4.8,1.75,74),V(-4.4,2.45,50),
            V(-4,3.25,24),V(-2.2,3.55,14.2),V(2.6,3.75,10.6),V(7.2,3.95,15),V(8.7,4.1,24)};
        static const V Bell[]={V(8.7,4.1,24),V(9.2,4.8,33),V(10.2,6,42),V(12.2,8.4,49),V(15.6,12.4,54)};
        constexpr int Bends=30,Flare=8;
        TArray<V> Line;
        TArray<double> Girth,Inner;
        auto Row=[&](const V& Place)
        {
            Line.Add(F.At(V(Place.X,0,Place.Z)));
            Girth.Add(Place.Y);
        };
        for(int J=0;J<=Bends;++J)Row(Fair(Body,UE_ARRAY_COUNT(Body),double(J)/Bends));
        Sweep(Id,Line,Girth,10,[](int J){return J<4?Tinted(PlumWood,.42f):Mixed(Brass,BrassPale,.5+.5*cos(J*.42));});
        Line.Reset();
        Girth.Reset();
        for(int J=0;J<=Flare;++J)
        {
            Row(Fair(Bell,UE_ARRAY_COUNT(Bell),double(J)/Flare));
            Inner.Add(Girth.Last()-.6);
        }
        Sweep(Id,Line,Girth,18,[](int J){return Mixed(Brass,BrassPale,double(J)/Flare);});
        Sweep(Id,Line,Inner,18,[](int J){return Mixed(Bronze,BrassPale,FMath::Square(double(J)/Flare));},true);
        const FQuat Mouth=FQuat::FindBetweenNormals(V::UpVector,(Line[Flare]-Line[Flare-1]).GetSafeNormal());
        Kit.Art(Id).Hoop(Kit.At(Line[Flare]),12.1,.9,BrightGold,18,5,Kit.Turn(Mouth));
        // Ferrules where the neck and the bell join on, and a brace between the two tubes.
        Spun(Id,F.At(V(-5.2,0,78)),10,{{-1.6,1.5,BrassDeep},{-.7,2.5,BrassPale},{.8,2.5,BrightGold},{1.6,1.5,BrassDeep}});
        Spun(Id,F.At(V(8.7,0,24)),12,{{-1.8,3.9,BrassDeep},{-.9,4.9,BrassPale},{.9,4.9,BrightGold},{1.8,4.,BrassDeep}});
        Tube(Id,F.At(V(-2.4,0,36)),F.At(V(5.4,0,36)),.7,BrassPale,5);
        // Pearl keys down the side that the path sees, between their rods.
        const FQuat Aside=F.Turn*FQuat(V::ForwardVector,-Circle*.25);
        for(int J=0;J<6;++J)
            Spun(Id,F.At(V(-4.7+.1*J,1.8+.25*J,66.-8.2*J)),Aside,8,{{0.,1.9,BrassDeep},{.9,2.1,BrassPale},{1.5,1.6,Brass},{1.5,1.3,Pearl},{1.9,0.,Pearl}});
        Spun(Id,F.At(V(9,4.4,31)),Aside,9,{{0.,2.7,BrassDeep},{1.2,3.,BrassPale},{2.,2.2,Brass},{2.2,0.,BrightGold}});
        for(double S:{-1.,1.})Tube(Id,F.At(V(-4.8+2.6*S,1.3,70)),F.At(V(-4.+3.7*S,2.2,22)),.4,BrassPale,5);
        // The stand holds it by the body and under the bow, from the side away from the keys.
        const Paint Iron=Tinted(PlumWood,.8f);
        const V Knee(0,-5.6,6.4);
        Tube(Id,F.At(Knee-Lift(2.)),F.At(V(0,-5.6,47)),.9,Iron,6);
        for(const V& Toe:{V(11,8,.6),V(-11,8,.6),V(0,-9.4,.6)})Tube(Id,F.At(Knee),F.At(Toe),.9,Iron,6);
        Tube(Id,F.At(V(0,-5.6,46)),F.At(V(-4.4,-2.4,46)),.8,Iron,5);
        Bough(Id,6,.9,.9,Iron,6,[&](double T){return F.At(V(1.8,-6.+12.*T,10.6-4.8*sin(T*Circle*.5)));});
    }

    // Two smaller horns on drum plinths mark the way in. They differ in size and
    // both turn their bells towards whoever comes up the path.
    void Sculptures()
    {
        for(int K:{0,1})
        {
            const int Id=Kit.Panel(Part::Prop,200);
            const double Size=K?.34:.29,Tall=K?56.:78.;
            const V Foot(K?870.:845.,Way(K)*565.,0);
            for(double Turn:{0.,Circle*.125})Bulk(Id,FBay(Foot,Turn),V(-46,-46,-20),V(46,46,Tall));
            const FBrassHorn B{FBay(Foot+Lift(Tall-5.+353.*Size),-Way(K)*.72),Size};
            HornBody(Id,B,5);
            Drum(Id,Foot,58,Tall,K?CoralDeep:Indigo,28);
            Lacing(Id,Foot,11,Tall-10.,57,9);
            HornArt(Id,B,16,32);
            RingBed(Id,Foot,59,94,1.5,40+K);
        }
    }

    // Brass crooks hold a lantern over each side of the path.
    void PathLamps()
    {
        for(int K:{0,1})
        {
            const int Id=Kit.Panel(Part::Prop,110);
            const V Foot(1270,Way(K)*250.,0);
            constexpr double Tall=330.,End=4.1;
            Bulk(Id,FBay(Foot,0.),V(-10,-10,-24),V(10,10,Tall));
            if(!Ornate)continue;
            Socle(Id,Foot,24.4,15.4,9.4,29,16);
            // The standard swells over its foot, draws in under a ring at the height of a hip and
            // runs straight up from there. The bead at the top hides where it goes on into a
            // crescent. The lantern ends 224 cm up, clear of a head on the path's edge.
            Spun(Id,Foot,14,{{26.,9.,BrassDeep},{40.,10.4,Mixed(BrassDeep,Brass,.6)},{56.,11.2,Brass},{72.,10.5,Brass},{86.,9.,Mixed(BrassDeep,Brass,.4)},{96.,8.1,BrassDeep},
                {96.,8.1,BrassDeep},{98.6,10.1,BrassPale},{102.4,10.1,BrassPale},{105.,8.1,BrassDeep},{105.,8.1,BrassDeep},{Tall-6.,6.84,BrassDeep}},true);
            constexpr int Bends=18;
            auto Crook=[&](double A){return Foot+V(0,-Way(K)*62.*(1.-cos(A)),Tall+62.*sin(A));};
            TArray<V> Line={Foot+Lift(Tall-8.)};
            TArray<double> Girth={6.86};
            for(int J=0;J<=Bends;++J)
            {
                Line.Add(Crook(End*J/Bends));
                Girth.Add(FMath::Lerp(6.8,4.4,double(J)/Bends));
            }
            Sweep(Id,Line,Girth,12,[](int J){return Mixed(BrassDeep,Brass,FMath::Max(0.,(J-1.)/Bends));});
            Bead(Id,Foot,Tall-5.,6.8,3.6,15.,Brass,14);
            // The bar ends in a drop that lies along it, and the lantern hangs from its middle.
            const V Tip=Crook(End);
            Turnery(Id,Tip,Tip*2.-Crook(End-.05),12,{{-7.4,3.6,BrassDeep},{-4.8,6.4,Brass},{0.,8.,BrassPale},{4.8,6.4,BrassPale},{8.,0.,Brass}});
            Lantern(Id,Tip,3,17);
        }
    }

    // The band's corner of the hall. Everything on the riser goes with it.
    void Bandstand()
    {
        const FBay F=HallBay(0);
        const int Riser=Kit.Panel(Part::Timber,170);
        Mass(Riser,F,V(905,0,-20),V(1168,232,22),HoneyDeck);
        // Its two open sides have a board with a round edge over a line of light. All four are
        // mitred at the corner, and their other ends are in the walls.
        const FBay Apron=F.Beside(V(905,116,0),Circle*.5),Flank=F.Beside(V(1036.5,0,0),-Circle*.25);
        const auto Board=Nosing(40,17.6,22.6,HoneyPale);
        Moulding(Riser,Apron.Beside(V(-37.4,0,0),0.),Sawn(-118.6),{78.6,1.},Board.GetData(),Board.Num());
        Moulding(Riser,Flank.Beside(V(-37.4,0,0),0.),{-94.1,-1.},Sawn(134),Board.GetData(),Board.Num());
        Filament(Riser,Apron,-116,{116.,1.},12,2.6);
        Filament(Riser,Flank,{-131.5,-1.},134,12,2.6);

        const int Kick=Kit.Panel(Part::Prop);
        Bulk(Kick,F,V(1000,66,22),V(1112,196,104));
        Kit.RestOn(Kick,Riser);
        const int Bass=Kit.Panel(Part::Prop);
        Bulk(Bass,F,V(1126,6,22),V(1162,64,206));
        Kit.RestOn(Bass,Riser);
        if(!Ornate)return;
        // Local X of Room points from the band into the hall.
        const FBay Room=F.Beside(V(1020,131,60),Circle*.5);
        const FQuat Lying=Room.Turn*Outward();
        Spun(Kick,Room.Base,Lying,28,{{-20.,0.,CoralDeep},{-20.,37.,CoralDeep},{-20.,37.,CoralDeep},{19.,37.,CoralDeep}});
        Spun(Kick,Room.Base,Lying,28,{{17.4,36.6,BrassDeep},{20.2,40.,Brass},{24.6,40.,BrassPale},{26.6,37.4,Brass},{26.6,37.4,Tinted(Ivory,.78f)},
            {27.2,34.6,Ivory},{27.2,34.6,Ivory},{27.2,0.,Ivory}});
        Disc(Kick,Room,V(27.7,-5,0),0,0,22,0,Indigo,28);
        Disc(Kick,Room,V(28.2,3,3),0,0,18,0,Ivory,28);
        Drum(Kick,F.At(V(1048,78,22)),18,54,Indigo,16);
        Drum(Kick,F.At(V(1044,188,22)),21,42,Indigo,16);
        for(double Y:{74.,190.})
        {
            // Each cymbal is one thin skin, from under its cup out to the edge and back.
            const V Stand=F.At(V(1086,Y,22));
            Spun(Kick,Stand,7,{{-.4,8.,BrassDeep},{2.,7.,Brass},{5.6,2.3,BrassPale},{5.6,2.3,BrassPale},{98.,1.8,BrassPale}});
            Spun(Kick,Stand,18,{{99.,0.,BrassDeep},{96.,27.8,BrassDeep},{96.5,28.2,BrassPale},{99.4,17.,Brass},{101.6,8.,BrassPale},{104.8,5.4,Brass},{106.,0.,BrassPale}});
        }
        // Double bass: one body with two bouts and a waist, a long neck and a scroll. Its
        // belly swells, and the varnish is darkest at the edge.
        const FBay Front(F.At(V(1132,35,0)),Room.Turn);
        static const V Outline[]={V(0,0,30),V(0,16,31.2),V(0,28,41),V(0,34,60),V(0,29,77),V(0,20.5,90),V(0,22.5,101),V(0,26.4,113),V(0,21,127),V(0,9,136.6),V(0,0,137.4)};
        static constexpr double Share[]={1.,.965,.8,.03},Proud[]={4.,5.4,6.6,7.2};
        constexpr int Around=32;
        auto Edge=[&](int I,double Scale,double X)
        {
            const double T=2.*I/Around;
            const V Spot=Fair(Outline,UE_ARRAY_COUNT(Outline),FMath::Min(T,2.-T));
            return Front.At(V(X,(T>1.?-Scale:Scale)*Spot.Y,84.+Scale*(Spot.Z-84.)));
        };
        const Paint Varnish[]={Tinted(RoseWood,.62f),Tinted(HoneyDeck,.8f),HoneyDeck,HoneyPale};
        Tube(Bass,Front.At(V(-9,0,21)),Front.At(V(-9,0,34)),1.8,Brass,5);
        Sheet(Bass,1,Around,V::UpVector,[&](int J,int I){return Edge(I,1.,J?4.:-22.);},[&](int J,int){return J?Varnish[0]:RoseWood;});
        Sheet(Bass,3,Around,Front.Turn.GetAxisX(),[&](int J,int I){return Edge(I,Share[J],Proud[J]);},[&](int J,int){return Varnish[J];});
        Trim(Bass,Front,V(4.,-3.4,96),V(8.8,3.4,186.4),PlumWood);
        Trim(Bass,Front,V(3.6,-3.7,186),V(9.7,3.7,187.8),Ivory);
        Trim(Bass,Front,V(4,-12,72),V(11,12,75),Ivory);
        Trim(Bass,Front,V(5,-4.4,41),V(9.9,4.4,58),PlumWood);
        for(double Side:{-1.,1.})SoundHole(Bass,Front,V(6.8,Side*14,82),28,-Side);
        for(double Y:{-2.2,0.,2.2})Tube(Bass,Front.At(V(9.4,Y,46)),Front.At(V(9.4,Y,187)),.5,BrassPale,3);
        // Behind the fingerboard the neck is round. It grows out of the shoulders, leans back
        // above the nut and winds in to a scroll, all in one line.
        static const V Nape[]={V(-6,0,128),V(.5,0,146),V(1.6,0,167),V(1.4,0,186),V(-2.6,0,196.4),V(-4.2,0,203)};
        const V Eye(2.2,0,203);
        constexpr int Neck=7,Coils=17;
        TArray<V> Line;
        TArray<double> Girth;
        for(int J=0;J<Neck;++J)
        {
            const double T=double(J)/Neck;
            Line.Add(Front.At(Fair(Nape,UE_ARRAY_COUNT(Nape),T)));
            Girth.Add(FMath::Lerp(4.8,2.9,FMath::Sqrt(T)));
        }
        for(int J=0;J<=Coils;++J)
        {
            const double T=double(J)/Coils,A=Circle*(.5-1.45*T),R=FMath::Lerp(6.4,1.7,T);
            Line.Add(Front.At(Eye+V(R*cos(A),0,R*sin(A))));
            Girth.Add(2.8-1.2*T);
        }
        Sweep(Bass,Line,Girth,8,[](int J){return Tinted(RoseWood,1.12f-.013f*J);});
        // The eye of it stands out on either side, and two pegs go right through the head.
        Spun(Bass,Front.At(Eye),Front.Turn*FQuat(V::ForwardVector,Circle*.25),10,{{-4.8,0.,RoseWood},{-4.2,1.7,RoseWood},{-3.,2.4,Varnish[0]},
            {3.,2.4,Varnish[0]},{4.2,1.7,RoseWood},{4.8,0.,RoseWood}},0.,Circle,true);
        for(double Z:{190.4,195.8})
        {
            const double X=1.4-.38*(Z-186.);
            Turnery(Bass,Front.At(V(X,-9.4,Z)),Front.At(V(X,9.4,Z)),6,{{0.,0.,PlumWood},{.8,1.8,PlumWood},{3.6,1.5,PlumWood},{4.8,.7,BrassDeep},
                {14.,.7,BrassDeep},{15.2,1.5,PlumWood},{18.,1.8,PlumWood},{18.8,0.,PlumWood}});
        }
    }

    // The cafe bar runs through the wall under its hatch.
    void Bar()
    {
        const FBay F=WingBay(1);
        const int Id=Kit.Panel(Part::Prop,150);
        Mass(Id,F,V(630,-140,-20),V(694,140,108),DarkWood);
        if(!Ornate)return;
        // Its top is a marimba, and the longest bars are at the till.
        Slab(Id,F.Beside(V(594,0,0),Circle*.5),-94,94,35.8,106,111,Ivory);
        Slab(Id,F.Beside(V(701,0,0),0.),-142,142,71,106,111,Ivory);
        for(int J=0;J<13;++J)
        {
            const double Y=-131.+21.8*J,Long=33.-1.1*J,Foot=34.+J*3.4;
            const Paint& Tone=J%2?HoneyDeck:RoseWood;
            Moulding(Id,F.Beside(V(662,Y,0),Circle*.25),Sawn(-Long),Sawn(Long),{{110.6,9.,Tone},{112.6,9.,Tone},{113.5,7.4,Tone},{113.8,0.,Tone},
                {113.5,-7.4,Tone},{112.6,-9.,Tone},{110.6,-9.,Tone}});
            // The pipe below is let into the front of the bar. Its foot is beaten round, and its
            // wall shows round the bore.
            Spun(Id,F.At(V(698,Y,0)),F.Turn,10,{{Foot-1.6,0.,BrassDeep},{Foot-.3,3.8,BrassDeep},{Foot+2.4,5.9,BrassDeep},{Foot+5.4,6.4,Mixed(BrassDeep,Brass,.4)},
                {Foot+5.4,6.4,Mixed(BrassDeep,Brass,.4)},{103.6,6.4,BrassPale},{103.6,6.4,BrassPale},{104.4,5.5,BrassPale},{104.4,5.5,Hollow},{88.,0.,Hollow}},
                -Circle*.365,Circle*.365);
        }
        // A round foot rail, which turns back into the bar at both ends.
        Returned(Id,F.Beside(V(692.6,0,0),0.),-139,139,{{13.6,1.,BrassDeep},{15.,5.,BrassDeep},{19.,6.8,BrassPale},{23.,5.,Brass},{24.4,1.,BrassDeep}});
        // At the other end from the coffee a cake stands on a brass foot under a wire cover. It
        // is iced, with a cherry for every bar.
        const V Stand=F.At(V(664,92,113.6));
        Spun(Id,Stand,16,{{0.,7.4,BrassDeep},{1.4,7.6,Brass},{2.6,3.,BrassPale},{8.,2.,Brass},{10.,4.,BrassDeep},{11.4,16.6,BrassDeep},{12.6,17.2,BrassPale},
            {13.2,16.,Brass},{13.2,12.6,Brass},{13.2,12.6,RoseWood},{19.6,12.4,HoneyPale},{19.6,12.4,Ivory},{22.4,12.,Ivory},{23.8,8.,Ivory},{24.,0.,CoralPale}});
        for(int J=0;J<8;++J)
        {
            const double A=Circle*J/8.;
            Spun(Id,Stand+V(8.6*cos(A),8.6*sin(A),23.2),6,{{0.,1.2,Velvet},{1.2,1.7,CoralDeep},{2.4,1.,CoralPale},{2.8,0.,CoralPale}});
        }
        for(int J=0;J<3;++J)
        {
            const double A=Circle*J/6.;
            Bough(Id,8,.5,.5,BrassPale,4,[&](double T)
            {
                const double Over=T*Circle*.5;
                return Stand+V(cos(A),sin(A),0)*(15.6*cos(Over))+Lift(13.+19.*sin(Over));
            });
        }
        Spun(Id,Stand+Lift(31.4),8,{{0.,1.,Brass},{1.6,2.2,BrassPale},{3.6,1.6,BrightGold},{4.2,0.,BrightGold}});
        // The coffee engine is all bells and pipes.
        const V Urn=F.At(V(664,-96,113));
        Spun(Id,Urn,20,{{0.,24.4,PlumWood},{5.6,24.4,PlumWood},{8.,21.6,PlumWood},{8.,21.6,BrassDeep},{10.4,22.8,BrassPale},{13.,21.,BrassDeep},
            {13.,21.,Brass},{40.,21.,Brass},{40.,21.,BrassDeep},{42.8,22.8,BrassPale},{46.,20.6,Brass},{53.,14.4,BrassPale},{58.,7.,Brass},
            {60.,4.2,BrassDeep},{63.,6.4,Brass},{67.,13.4,BrassPale},{66.6,12.2,BrassPale},{62.6,0.,BrassDeep}});
        Turnery(Id,Urn+Lift(26),F.At(V(692,-96,128)),8,{{21.,2.4,BrassDeep},{27.6,2.4,Brass},{30.2,3.4,BrassPale},{30.4,2.2,Brass},{30.4,2.2,Hollow},{27.,0.,Hollow}});
        for(int J=0;J<4;++J)
        {
            const V Cup=F.At(V(646+17*(J%2),-40+30*J,113.4));
            const Paint& Glaze=J%2?CoralPale:Ivory;
            Spun(Id,Cup,12,{{0.,3.,Tinted(Glaze,.7f)},{2.6,4.8,Glaze},{8.,6.,Glaze},{8.,5.2,Glaze},{5.4,4.2,DarkWood},{5.4,0.,DarkWood}});
        }
    }

    void GreenRoom()
    {
        const FBay Tip=TipOf(0),F=WingBay(0);
        const int Table=Kit.Panel(Part::Prop);
        Mass(Table,Tip,V(840,-59,-20),V(990,-15,78),RoseWood);
        // Two instrument cases beside the stage door, the horn case on top.
        const int Cases=Kit.Panel(Part::Prop);
        Bulk(Cases,F,V(985,-214,-20),V(1046,-126,54));
        Bulk(Cases,F,V(991,-202,54),V(1040,-138,94));
        if(!Ornate)return;
        Slab(Table,Tip.Beside(V(915,-64,0),-Circle*.25),-79,79,49,78,83,HoneyPale);
        // A round mirror stands on the table top with bulbs over its upper half.
        // Its frame has X into the room.
        const FBay Mirror=Tip.Beside(V(915,-15,131),-Circle*.25);
        const Paint Silver(0xb8a6cc,.16f,.1f);
        Spun(Table,Mirror.Base,Mirror.Turn*Outward(),28,{{.6,47.,BrassDeep},{3.4,49.,Brass},{5.8,46.6,BrassPale},{5.6,43.4,Brass},{4.,42.,BrassDeep},
            {4.,42.,Tinted(Silver,.8f)},{4.4,0.,Tinted(Silver,1.2f)}});
        for(int J=0;J<9;++J)
        {
            const double A=J*Circle/16.;
            Spun(Table,Mirror.At(V(0,45.*cos(A),45.*sin(A))),Mirror.Turn*Outward(),8,{{1.4,3.2,AmberPane},{4.4,5.,Candle},{7.8,4.2,Candle},{10.,0.,Candle}},0.,Circle,true);
        }
        Spun(Table,Tip.At(V(872,-40,0)),12,{{82.8,4.8,Velvet},{86.,7.,Velvet},{92.,8.4,Velvet},{97.,6.8,Velvet},{97.4,5.8,BrassPale},{94.,0.,PlumWood}});
        Spun(Table,Tip.At(V(952,-38,0)),12,{{82.8,4.4,MintGlow},{86.,5.8,MintGlow},{94.,5.,MintGlow},{99.,2.4,MintGlow},{104.,2.8,Brass},{104.6,0.,BrassPale}});
        // Both cases have been on many tours, and are worn round at the corners. The big one is
        // staved. The lid of the other is domed, and the grip on it closes the crown.
        const V Stand=F.At(V(1015.5,-170,0));
        const FVector2D Big(30.5,44.),Small(24.5,32.);
        const Paint Crest=Tinted(PlumWood,1.3f),Rubbed=Tinted(CoralDeep,1.12f);
        Squared(Cases,Stand,Big,5,{{-2.,0.,Tinted(PlumWood,.66f)},{50.,0.,PlumWood}},F.Turn);
        Squared(Cases,Stand,Big,5,{{50.,0.,PlumWood},{52.6,-.7,Crest},{54.,-3.,Crest},{54.,-20.,PlumWood}},F.Turn);
        Squared(Cases,Stand,Small,7,{{53.6,-1.8,Tinted(CoralDeep,.6f)},{56.4,0.,CoralDeep},{80.,0.,CoralDeep},{87.4,-1.4,CoralDeep},
            {91.4,-4.8,Rubbed},{93.4,-10.6,Rubbed},{94.,-23.7,CoralDeep}},F.Turn);
        Batten(Cases,F,-184,-156,1012.4,1018.6,93.2,97,PlumWood);
        auto Strap=[&](const FVector2D& Half,double Worn,double Z)
        {
            Squared(Cases,Stand,Half,Worn,{{Z,-.4,BrassDeep},{Z+.7,1.4,Brass},{Z+3.1,1.4,BrassPale},{Z+3.8,-.4,BrassDeep}},F.Turn);
        };
        for(double Z:{4.,38.})Strap(Big,5,Z);
        for(double Z:{57.,76.})Strap(Small,7,Z);
        for(double Y:{-190.,-150.})Trim(Cases,F,V(984,Y-6,26),V(986,Y+6,36),BrassPale);
    }

    void SalonRoom()
    {
        const FBay F=Octant(45.,LoftZ);
        const int Sofa=Kit.Panel(Part::Prop);
        Mass(Sofa,F,V(262,-96,-4),V(340,96,42),Velvet);
        Mass(Sofa,F,V(312,-96,42),V(342,96,88),Velvet);
        Kit.RestOn(Sofa,SalonFront);
        const int Player=Kit.Panel(Part::Prop);
        const V Foot(-706,-152,LoftZ);
        const FBay G(Foot,.7);
        Mass(Player,G,V(-23,-23,-4),V(23,23,76),RoseWood);
        Bulk(Player,G,V(-16,-22,76),V(34,22,142));
        Kit.RestOn(Player,SalonFront);
        if(!Ornate)return;
        for(double Y:{-64.,0.,64.})
        {
            Cushion(Sofa,F,V(257,Y-31.2,40),V(317,Y+31.2,51),CoralDeep);
            // The one behind it leans back a little into the frame.
            const FBay Back(F.At(V(314,Y,71)),F.Turn*FQuat(V::RightVector,.05-Circle*.25));
            Cushion(Sofa,Back,V(-20,-31.2,0),V(20,31.2,9),CoralDeep);
        }
        for(double End:{-1.,1.})
        {
            // Rolled arms with a rosewood eye.
            Spun(Sofa,F.At(V(301,End*98,46)),F.Turn*FQuat(V::ForwardVector,Circle*.25),18,{{-7.6,0.,RoseWood},{-6.6,11.,RoseWood},{-6.6,11.,BrassDeep},
                {-7.2,16.6,Brass},{-4.6,20.,BrassPale},{4.6,20.,BrassPale},{7.2,16.6,Brass},{6.6,11.,BrassDeep},{6.6,11.,RoseWood},{7.6,0.,RoseWood}});
            Trim(Sofa,F,V(262,End*92,0),V(340,End*104,40),RoseWood);
        }
        // The gramophone still turns out the old tunes.
        Trim(Player,G,V(-25,-25,72),V(25,25,77),HoneyPale);
        for(double Z:{12.,42.})Trim(Player,G,V(22,-18,Z),V(24.4,18,Z+24.),PlumWood);
        const Paint Shellac(0x43345c,.19f);
        Spun(Player,Foot+V(-3,-2,0),24,{{77.,16.8,Shellac},{79.4,17.2,Shellac},{80.,16.2,Shellac},{80.,6.4,Shellac},{80.,6.4,CoralDeep},{80.5,0.,CoralDeep}});
        // Its horn is bent along one fair line and flares without a step. The lip is rolled.
        const V Neck[]={G.At(V(-16,14,80)),G.At(V(-20,12,96)),G.At(V(-14,8,112)),G.At(V(2,3,122)),G.At(V(18,0,127)),G.At(V(30,-1,130))};
        static const V Bore[]={V(2.4,0,0),V(3,0,0),V(4.4,0,0),V(8,0,0),V(16,0,0),V(29,0,0)};
        constexpr int Rows=8;
        TArray<V> Line;
        TArray<double> Outer,Inner;
        for(int J=0;J<=Rows;++J)
        {
            const double T=double(J)/Rows;
            Line.Add(Fair(Neck,UE_ARRAY_COUNT(Neck),T));
            Outer.Add(Fair(Bore,UE_ARRAY_COUNT(Bore),T).X);
            Inner.Add(Outer.Last()-.5);
        }
        constexpr int Round=20;
        Sweep(Player,Line,Outer,Round,[](int J){return Mixed(Brass,BrassPale,double(J)/Rows);});
        Sweep(Player,Line,Inner,Round,[](int J){return Mixed(AmberPane,BrassPale,FMath::Square(double(J)/Rows));},true);
        const FQuat Mouth=FQuat::FindBetweenNormals(V::UpVector,(Line[Rows]-Line[Rows-1]).GetSafeNormal());
        Kit.Art(Player).Hoop(Kit.At(Line[Rows]),29.,1.4,BrassPale,Round,5,Kit.Turn(Mouth));
    }

    void Tables()
    {
        DrumTable(V(330,1060,0),0.,INDEX_NONE,CoralDeep);
        DrumTable(V(240,655,0),Circle*.25,INDEX_NONE,Indigo,true);
        DrumTable(WingBay(1).At(V(960,-140,0)),Circle/3.,INDEX_NONE,RoseWood);
        DrumTable(HallBay(1).At(V(1000,90,0)),Circle*5./12.,INDEX_NONE,Indigo);
        DrumTable(WingBay(1,LoftZ).At(V(745,-135,0)),Circle*7./12.,Arm[1],CoralDeep);
        // A long bench looks back over the court from the steps' side.
        const FBay F=HallBay(0,LoftZ);
        const int Bench=Kit.Panel(Part::Prop);
        Mass(Bench,F,V(1128,-60,-4),V(1176,140,46),RoseWood);
        Cushion(Bench,F,V(1125.5,-62,43),V(1177,142,50.5),Velvet);
        Kit.RestOn(Bench,Gallery[0]);
    }

    // ---- Decks and ceilings ---------------------------------------------
    // A round ring on a post, with both its edges let into the post, as far as the middle of
    // its flat sides.
    void Bead(int Id,V At,double Z,double Radius,double Swell,double Tall,Paint Tone,int Steps)
    {
        const Paint Dim=Tinted(Tone,.66f);
        const double Let=Radius*cos(Circle*.5/Steps)-.5;
        Spun(Id,At,Steps,{{Z-Tall*.5,Let,Dim},{Z-Tall*.24,Radius+Swell*.86,Tone},{Z+Tall*.24,Radius+Swell*.86,Tone},{Z+Tall*.5,Let,Dim}},true);
    }
    // Boards run along the bay, each with the ceiling below it. Low and High
    // give the two ends of a board at any distance out, and S mirrors them.
    void Boards(int Id,const FBay& F,double R0,double R1,int Rows,double S,TFunctionRef<double(double)> Low,TFunctionRef<double(double)> High)
    {
        if(!Ornate)return;
        for(int J=0;J<Rows;++J)
        {
            const double Near=FMath::Lerp(R0,R1,double(J)/Rows),Far=FMath::Lerp(R0,R1,(J+1.)/Rows);
            V Edge[]={V(Near,S*Low(Near),0),V(Far,S*Low(Far),0),V(Far,S*High(Far),0),V(Near,S*High(Near),0)};
            if(S<0.)Swap(Edge[1],Edge[3]);
            Leaf(Id,F.At(Edge[0]),F.At(Edge[1]),F.At(Edge[2]),F.At(Edge[3]),Tinted(J%2?HoneyPale:HoneyDeck,J%3?1.f:.92f));
            for(V& Corner:Edge)Corner.Z=BeamZ-LoftZ;
            Leaf(Id,F.At(Edge[0]),F.At(Edge[3]),F.At(Edge[2]),F.At(Edge[1]),J%2?HoneyDeck:HoneyPale);
        }
    }
    // The line where a hall bay's terrace meets three faces of the salon, and
    // beyond them the seam with the bay behind it.
    static double SalonEdge(double R)
    {
        double Edge=DBL_MAX;
        for(double Face:{15.,60.,105.})
        {
            const double A=FMath::DegreesToRadians(Face);
            Edge=FMath::Min(Edge,-450.+(372.-(R-779.4229)*cos(A))/sin(A));
        }
        return FMath::Max(Edge,-Splay*R);
    }
    void Decks()
    {
        if(!Ornate)return;
        // Rows break where the salon turns a corner, so no board is notched.
        static constexpr double Runs[][3]={{600,831.98,6},{831.98,1098.87,7},{1098.87,1124.72,1},{1124.72,1200,2}};
        for(int K:{0,1})
        {
            const double S=Hand(K);
            const FBay Hall=HallBay(K,LoftZ),Wing=WingBay(K,LoftZ);
            for(const auto& Run:Runs)
                Boards(Gallery[K],Hall,Run[0],Run[1],int(Run[2]),S,[](double R){return SalonEdge(R);},[](double R){return Splay*R;});
            Boards(Arm[K],Wing,600,1080,12,S,[](double R){return -Splay*R;},[](double R){return Splay*R+15.53;});
            // The corner of terrace behind the salon is a single triangle.
            const V Back[]={V(-970,-S*321.5,LoftZ),V(-894.7,-S*301.4,LoftZ),V(-970,-S*226.1,LoftZ)};
            const V Under=Lift(LoftZ-BeamZ);
            Shard(Gallery[K],Back[0],Back[K?2:1],Back[K?1:2],HoneyDeck);
            Shard(Gallery[K],Back[0]-Under,Back[K?1:2]-Under,Back[K?2:1]-Under,HoneyDeck);
            // Joists, clear of the salon's own floor.
            for(double T:{S*36.,S*140.})Trim(Gallery[K],Hall,V(638,T-7,-36),V(1168,T+7,-20),RoseWood);
            for(double T:{-100.,0.,100.})Trim(Arm[K],Wing,V(632,T-7,-36),V(1048,T+7,-20),RoseWood);
        }

        const FBay Plan=Octant(0.,LoftZ);
        auto Reach=[](double X){return FMath::Min(372.,526.087-FMath::Abs(X));};
        auto Mirrored=[&](double X){return -Reach(X);};
        Boards(SalonFront,Plan,-85,154.087,6,1.,Mirrored,Reach);
        Boards(SalonFront,Plan,154.087,372,6,1.,Mirrored,Reach);
        Boards(SalonRear,Plan,-372,-265,3,1.,Mirrored,Reach);
        // Either side of the stair well.
        auto Foot=[](double){return -220.;};
        auto Head=[](double){return 190.;};
        Boards(SalonRear,Plan,-265,-154.087,3,1.,Mirrored,Foot);
        Boards(SalonRear,Plan,-154.087,-85,2,1.,Mirrored,Foot);
        Boards(SalonRear,Plan,-265,-154.087,3,1.,Head,Reach);
        Boards(SalonRear,Plan,-154.087,-85,2,1.,Head,Reach);
        auto Skirt=[&](int Id,V From,V To)
        {
            const V Under=Lift(LoftZ-BeamZ);
            Leaf(Id,From-Under,To-Under,To,From,PlumWood);
        };
        Skirt(SalonFront,V(-755,190,LoftZ),V(-755,-220,LoftZ));
        Skirt(SalonRear,V(-935,-220,LoftZ),V(-935,190,LoftZ));
        Skirt(SalonRear,V(-755,-220,LoftZ),V(-935,-220,LoftZ));
        Skirt(SalonRear,V(-935,190,LoftZ),V(-755,190,LoftZ));

        // The dance floor is a record, laid in the boards.
        const V Spindle=Salon+V(112,0,LoftZ);
        Turned(SalonFront,Spindle,.7,.7,124,117,MintGlow,44);
        Turned(SalonFront,Spindle,.7,.7,117,40,PlumWood,44);
        for(double R:{102.,84.,66.})Turned(SalonFront,Spindle,1.2,1.2,R,R-4.,Indigo,40);
        Turned(SalonFront,Spindle,1.2,1.2,40.6,0,CoralDeep,32);
        Turned(SalonFront,Spindle,1.7,1.7,7,0,BrassPale,16);
    }

    // Every floor ends in a plum cornice: a brass bead at its foot, a hollow with a line of
    // light in it, and a wave up to the boards. X of the frame points out of the edge.
    void Fascia(int Id,const FBay& F,const FStop& T0,const FStop& T1)
    {
        const Paint Shade=Tinted(PlumWood,.66f),Crest=Tinted(PlumWood,1.3f);
        Moulding(Id,F,T0,T1,{{BeamZ-4.,-6.,Shade},{BeamZ-4.,3.4,Shade},
            {BeamZ-4.,3.4,BrassDeep},{BeamZ-2.4,5.7,Brass},{BeamZ+.6,6.6,BrassPale},{BeamZ+3.6,5.7,Brass},{BeamZ+5.2,3.4,BrassDeep},
            {BeamZ+5.2,3.4,Shade},{BeamZ+7.2,3.2,PlumWood},{BeamZ+9.2,5.2,Crest},
            {BeamZ+9.2,5.2,MintGlow},{BeamZ+10.,4.,MintGlow},{BeamZ+14.,4.,MintGlow},{BeamZ+14.8,5.2,MintGlow},
            {BeamZ+14.8,5.2,Crest},{BeamZ+17.4,5.2,PlumWood},{BeamZ+19.8,3.8,PlumWood},{LoftZ-.4,3.4,Crest},{LoftZ-.4,-3.,PlumWood}});
    }
    void Edges()
    {
        if(!Ornate)return;
        // Every corner that stands out is a mitre, so the line of light runs on round it. An end
        // leans by the tangent of half the turn. Splay does for two bays, which meet at 30
        // degrees. A long edge turns 75 to the end of an arm on the court side and 105 on the
        // outside, and two sides of the salon turn 45.
        constexpr double Inner=.767327,Outer=1.303225,Side=.414214;
        for(int K:{0,1})
        {
            const double S=Hand(K);
            const FBay Hall=HallBay(K),Wing=WingBay(K);
            Fascia(Gallery[K],Hall.Beside(V(1200,0,0),0.),{-S*321.54,-S*Splay},{S*329.82,S*Outer});
            Fascia(Gallery[K],Radial(180.).Beside(V(1200,0,0),0.),S*226,{S*321.54,S*Splay});
            Fascia(Gallery[K],SeamOf(K).Beside(V(0,S*8,0),S*Circle*.25),Sawn(-S*1112),{-S*1244.48,-S*Outer});
            Fascia(Arm[K],Wing.Beside(V(1080,0,0),0.),-S*289,{S*305.43,S*Outer});
            Fascia(Arm[K],TipOf(K).Beside(V(0,S*15.5,0),S*Circle*.25),{-S*625.32,S*Inner},{-S*1122.25,-S*Outer});
            // A frame that has been turned to face out runs the other way.
            Fascia(Arm[K],Wing.Beside(V(600,0,0),Circle*.5),{S*160.77,-S*Splay,true},{-S*176.82,-S*Inner});
            Fascia(Gallery[K],Hall.Beside(V(600,0,0),Circle*.5),S*113,{-S*160.77,S*Splay});
            for(int Id:{Gallery[K],Arm[K]})Follow(Id);
            // Only the parts of the salon that overhang a wall.
            Fascia(SalonFront,Octant(45.*Way(K)).Beside(V(372,0,0),0.),S*84,{S*154.09,S*Side});
            Fascia(SalonRear,Octant(180.-45.*Way(K)).Beside(V(372,0,0),0.),-S*52,{-S*154.09,-S*Side});
        }
        Fascia(SalonFront,Octant(0.).Beside(V(372,0,0),0.),{-154.09,-Side},{154.09,Side});
        Fascia(SalonRear,Octant(180.).Beside(V(372,0,0),0.),{-154.09,-Side},{154.09,Side});
        // Bent brass brackets under the back, which stands 72 cm out. Each grows out of a
        // turned drop on the wall.
        for(double Y:{-150.,150.})
        {
            Bough(SalonRear,10,8,6,BrassDeep,12,[&](double T)
            {
                const double A=T*Circle*.25;
                return V(-970.-60.*(1.-cos(A)),Y,204.+110.*sin(A));
            });
            Spun(SalonRear,V(-970,Y,204),12,{{-11.,0.,BrassPale},{-9.,4.2,BrassPale},{-4.4,8.4,BrassPale},{0.,9.8,Brass},{4.,9.2,Brass},{6.4,7.2,BrassDeep}},true);
        }
    }

    // Turned posts. The hall's column opens into the ceiling like a trumpet,
    // and its twin in the salon does the same under the cymbal.
    void Columns()
    {
        if(!Ornate)return;
        // Every length of shaft keeps its own edges, or the rings on it would bend its light.
        const V Foot(-738,0,0);
        Spun(Column,Foot,28,{{-6.,25.,PlumWood},{11.,24.2,PlumWood},{17.,22.4,PlumWood},
            {17.,22.4,BrassDeep},{20.,23.,Brass},{24.,21.2,BrassPale},{29.,17.8,Brass},{34.,16.6,BrassDeep},
            {34.,16.6,BrassDeep},{88.,15.8,BrassDeep},{88.,15.8,BrassDeep},{92.2,19.8,BrassPale},{93.6,19.8,Brass},
            {94.4,19.2,NightBlue},{96.,19.2,AquaGlass},{97.6,19.2,NightBlue},{98.4,19.8,Brass},{99.8,19.8,BrassPale},{104.,15.6,BrassDeep},
            {104.,15.6,Bronze},{206.,14.6,Bronze},{206.,14.6,BrassDeep},{210.2,18.6,BrassPale},{211.6,18.6,Brass},
            {212.4,18.,NightBlue},{214.,18.,AquaGlass},{215.6,18.,NightBlue},{216.4,18.6,Brass},{217.8,18.6,BrassPale},{222.,14.4,BrassDeep},
            {222.,14.4,BrassDeep},{252.,14.4,BrassDeep},{274.,16.8,Brass},{291.,21.6,Brass},{303.,29.2,BrassPale},{312.,39.,BrassPale},{BeamZ,50.,BrassPale}});
        Flutes(Column,Foot,104.,206.,15.6,14.6,2.8,Brass,10);
        // Five branches on the side away from the stair.
        for(int J=0;J<5;++J)
        {
            const double A=(J-2)*.62;
            auto Branch=[&](double T)
            {
                const double Bend=T*Circle*.25;
                return Foot+V(cos(A),sin(A),0)*(8.+150.*(1.-cos(Bend)))+Lift(232.+80.*sin(Bend));
            };
            Bough(Column,14,8,5,Brass,10,Branch);
            Spun(Column,Branch(1.),12,{{-8.,0.,Pearl},{-7.,4.2,J%2?Candle:MintGlow},{-5.8,5.,AquaGlass},
                {-5.8,5.,Bronze},{-5.6,6.4,Brass},{-4.,7.3,BrassPale},{2.4,6.6,Brass},{6.4,3.4,BrassDeep}});
        }
        Spun(Stem,Foot,24,{{336.,24.6,PlumWood},{346.,23.8,PlumWood},{351.,21.8,PlumWood},
            {351.,21.8,BrassDeep},{354.,22.2,Brass},{358.,20.2,BrassPale},{365.,15.,Brass},{371.,13.4,BrassDeep},
            {371.,13.4,BrassDeep},{462.,13.,BrassDeep},{462.,13.,BrassDeep},{466.2,17.2,BrassPale},{467.6,17.2,Brass},
            {468.4,16.6,NightBlue},{470.,16.6,AquaGlass},{471.6,16.6,NightBlue},{472.4,17.2,Brass},{473.8,17.2,BrassPale},{478.,12.9,BrassDeep},
            {478.,12.9,Bronze},{582.,12.5,Bronze},{582.,12.5,BrassDeep},{586.2,16.7,BrassPale},{587.6,16.7,Brass},
            {588.4,16.1,NightBlue},{590.,16.1,AquaGlass},{591.6,16.1,NightBlue},{592.4,16.7,Brass},{593.8,16.7,BrassPale},{598.,12.4,BrassDeep},
            {598.,12.4,BrassDeep},{690.,12.,BrassDeep},{710.,14.,Brass},{728.,18.8,Brass},{743.,27.6,BrassPale},{755.,40.,BrassPale},{768.,62.,BrassPale}});
        Flutes(Stem,Foot,478.,582.,12.9,12.5,2.4,Brass,10);

        for(int K:{0,1})
        {
            const FBay Tip=TipOf(K);
            const V Corner=Tip.At(V(1108,0,0));
            Footing(TipWall[K],Corner,28.8,18);
            Turned(TipWall[K],Corner,30,270,22,20,RoseWood,18);
            for(double Z:{78.,236.})Bead(TipWall[K],Corner,Z,Z<100.?21.4:20.1,6,18,Brass,18);
            Spun(TipWall[K],Corner,18,{{262.,19.8,BrassDeep},{265.5,22.8,BrassPale},{270.,20.8,BrassDeep},{270.,20.8,Brass},{286.,22.2,Brass},{299.,26.,BrassPale},{BeamZ,36.,BrassPale}},true);
            // The scroll of a bass finishes each arm of the crescent. It grows out of its neck
            // in one line and winds in to a brass eye, with shorter steps where it is widest.
            Spun(TipRail[K],Corner,14,{{LoftZ,27.6,PlumWood},{LoftZ+12.,26.4,PlumWood},{LoftZ+18.,23.,PlumWood},{LoftZ+18.,23.,BrassDeep},
                {LoftZ+21.,22.4,Brass},{LoftZ+24.,15.,BrassPale}},true);
            const V Heart=Corner+Lift(LoftZ+135);
            auto Scroll=[&](double T)
            {
                const double A=-Circle*.25+T*Circle*1.75,R=FMath::Lerp(40.,7.,T);
                return Heart+Tip.Turn.GetAxisX()*(R*cos(A))+Lift(R*sin(A));
            };
            // The bend from the neck into the scroll takes Bow to swing round at each end.
            constexpr double Join=.045,Last=.93,Bow=33.5;
            constexpr int Coils=26;
            const V Nape=Corner+Lift(LoftZ+73.),Brow=Scroll(Join),Onward=(Scroll(Join+.002)-Brow).GetSafeNormal();
            TArray<V> Line={Corner+Lift(LoftZ+18.)};
            TArray<double> Girth={17.};
            for(int J=0;J<4;++J)
            {
                const double T=J*.25;
                Line.Add(FMath::CubicInterp(Nape,Lift(Bow),Brow,Onward*Bow,T));
                Girth.Add(FMath::Lerp(13.5,12.-7.*Join,T));
            }
            for(int J=0;J<=Coils;++J)
            {
                const double U=double(J)/Coils,T=FMath::Lerp(Join,Last,U*(.72+.28*U));
                Line.Add(Scroll(T));
                Girth.Add(12.-7.*T);
            }
            Sweep(TipRail[K],Line,Girth,14,[](int J){return Tinted(RoseWood,J?1.06f-.0095f*J:.8f);});
            // The bar ends inside the eye, whose round side is the one that is seen.
            Spun(TipRail[K],Scroll(1.),Tip.Turn*FQuat(V::ForwardVector,Circle*.25),14,{{-12.,0.,BrassPale},{-9.4,7.6,Brass},{-4.,11.8,BrassPale},
                {4.,11.8,BrassPale},{9.4,7.6,Brass},{12.,0.,BrassPale}},0.,Circle,true);
        }
    }

    // ---- The metal ------------------------------------------------------
    // Three lights between the rose and the wall heads, with a hanging
    // lamp under the broad one. The brass rims turn up into the ceiling
    // and the glass bows down from them. Each belongs to its own quarter.
    void Skylights(int Id,double From)
    {
        constexpr int Cells=12;
        auto Band=[](int J,int I){return FMath::Min(FMath::Min(J,Cells-J),FMath::Min(I,Cells-I));};
        for(int K=0;K<3;++K)
        {
            const double Mid=From+Circle*(1.+3.*K)/32.;
            const bool Broad=K==1;
            const Paint Glass[]={Bronze,BrassPale,BrassDeep,Broad?Velvet:NightBlue,
                Broad?AmberPane:Iris,Broad?Candle:AquaGlass,Broad?Pearl:MintGlow};
            Sheet(Id,Cells,Cells,V::DownVector,[&](int J,int I)
            {
                static constexpr double Drop[]={-1.,4.2,5.8,4.1,4.7,6.2,7.1};
                const double T=double(J)/Cells,U=2.*I/Cells-1.;
                const double R=FMath::Lerp(145.,338.,T),A=Mid+U*(.032+(Broad?.225:.093)*sin(T*Circle*.5));
                return Salon+V(R*cos(A),R*sin(A),CymbalZ(R)-13.-Drop[Band(J,I)]);
            },[&](int J,int I){return Glass[Band(J,I)];});
        }
    }
    void RoofArt()
    {
        if(!Ornate)return;
        // A chased sunburst on the bow, and a ring of night sky inside
        // the rolled lip. The relief is pressed into the metal itself.
        auto Mark=[](double R,const Paint& Tone,double Sunk=0.){return FTurn{CymbalZ(R)-Sunk,R,Tone};};
        const FTurn Metal[]={Mark(478.,BrassPale),Mark(455.,BrassPale),Mark(438.5,BrassPale),Mark(436.,BrassDeep,.8),Mark(433.5,Brass),
            Mark(425.,BrassPale,-.8),Mark(423.,NightBlue),Mark(410.,Indigo),Mark(397.,NightBlue),Mark(395.,BrightGold,-.8),
            Mark(390.,Brass),Mark(362.,BrassDeep),Mark(309.,Brass),Mark(261.,BrassPale),Mark(218.,Brass),Mark(173.,BrassDeep),Mark(150.,BrassDeep)};
        constexpr int Steps=48;
        auto Ray=[](double R,int I)
        {
            static constexpr double Raised[]={0.,.06,.72,1.,.72,.06};
            const double T=FMath::Clamp((R-151.)/((I/6)%2?167.:228.),0.,1.);
            return Raised[I%6]*FMath::Square(sin(T*Circle*.5));
        };
        for(int J=0;J<4;++J)
        {
            const double From=J*Circle*.25,To=From+Circle*.25;
            auto& Mesh=Kit.Art(Cymbal[J]);
            auto Band=[&](double R0,double Z0,double R1,double Z1,const Paint& Tone)
            {
                Mesh.Lathe(Kit.At(Salon),Z0,Z1,R0,R1,Tone,Steps,From,To,Kit.Turn());
            };
            // The underside is 13 cm lower, which seats it on the wall heads.
            auto Below=[](double R){return CymbalZ(R)-13.;};
            Sheet(Cymbal[J],UE_ARRAY_COUNT(Metal)-1,Steps,V::UpVector,[&](int K,int I)
            {
                const double A=FMath::Lerp(From,To,double(I)/Steps),R=Metal[K].Out;
                return Salon+V(R*cos(A),R*sin(A),Metal[K].Up+3.4*Ray(R,I));
            },[&](int K,int I)
            {
                return Mixed(Metal[K].Tone,BrassPale,.46*Ray(Metal[K].Out,I));
            });
            for(int K=0;K<8;++K)
            {
                const double A=From+Circle*(K+.5)/32.;
                const V Out(cos(A),sin(A),0);
                const FBay Star(Salon+Out*410.+Lift(CymbalZ(410.)-.15),FRotationMatrix::MakeFromXZ(Out*.2683+V::UpVector,-Out).ToQuat());
                Glint(Cymbal[J],Star,V::ZeroVector,K%2?7.:14.,K%2?6.:10.,2.4,K%2?MintGlow:Pearl);
            }
            Band(120,Below(120),360,Below(360),HoneyPale);
            Band(360,Below(360),478,Below(478),RoseWood);
            Skylights(Cymbal[J],From);
            // The rim is rolled round both of them, and is open on the side between them.
            Spun(Cymbal[J],Salon,FQuat::Identity,Steps,{{673.2,470.5,Brass},{670.4,481.,Brass},{677.5,486.,BrassPale},{684.4,482.,BrassPale},{684.4,474.,BrassPale}},From,To);
            for(double A:{From,To})
            {
                const V Out(cos(A),sin(A),0);
                const V Lip=Salon+Out*478.,Eye=Salon+Out*150.;
                const V Cut[]={Lip+Lift(Below(478.)),Eye+Lift(Below(150.)),Eye+Lift(CymbalZ(150.)),Lip+Lift(CymbalZ(478.))};
                const bool Last=A>From;
                Leaf(Cymbal[J],Cut[0],Cut[Last?1:3],Cut[2],Cut[Last?3:1],PlumWood);
            }
            // Rafters run from the corners of the salon to the rose.
            for(double Turn:{22.5,67.5})
            {
                const FBay F=Octant(90.*J+Turn);
                Tube(Cymbal[J],F.At(V(462,0,Below(462.)+1.)),F.At(V(112,0,Below(112.)+1.)),7,PlumWood,8);
                Spun(Cymbal[J],F.At(V(464,0,Below(464.)-2.)),8,{{-11.,0.,BrassPale},{-8.4,7.1,BrassPale},{-1.6,10.9,BrassPale},{5.8,9.3,BrassDeep}},true);
            }
            // One lamp hangs from each quarter, well over a jumping head.
            const FBay Middle=Octant(90.*J+45.);
            Lantern(Cymbal[J],Middle.At(V(236,0,Below(236.))),46,16,J%2?0xff7a34:0xff9a3c);
        }
        // The cup stands on a rolled foot, with a line of light above it.
        Spun(Crown,Salon,48,{{768.,151.,BrassDeep},{773.,153.6,Brass},{778.,151.4,BrassPale},{778.,151.4,MintGlow},{779.4,149.8,MintGlow},{787.6,147.2,MintGlow},{789.,147.8,MintGlow},
            {789.,147.8,BrassPale},{795.,145.2,BrassPale},{807.,136.4,Brass},{823.,124.6,Brass},{840.,109.4,BrassPale},{856.,91.,BrassPale},{868.,69.,Brass},{877.,41.,Brass},{882.,0.,BrassPale}});
        // From inside, a lamplit rose closes the ceiling. It is hollow, in a turned frame.
        Spun(Crown,Salon,40,{{768.,0.,MintGlow},{765.8,33.,AquaGlass},{766.8,60.,Candle},{765.4,89.,Pearl},{763.,123.,AmberPane}});
        Spun(Crown,Salon,40,{{764.,121.,BrassDeep},{760.4,124.,Brass},{760.4,130.,BrassPale},{764.,136.,BrassDeep}});
        for(int J=0;J<8;++J)
        {
            const FBay F=Octant(45.*J);
            Tube(Crown,F.At(V(30,0,763)),F.At(V(126,0,763)),3.4,PlumWood,6);
        }
        Spun(Crown,Salon,16,{{767.,25.,BrassDeep},{758.6,28.,BrassPale},{758.6,32.,BrassPale},{767.,35.,BrassDeep}});
        // A brass moulding ties the heads of the salon walls together, mitred at every corner.
        for(int J=0;J<8;++J)
        {
            const int Bearer=J%2?Facet[J/2]:J==0?Lintel[0]:J==2?Lintel[1]:J==4?Screen:Lintel[2];
            Moulding(Bearer,Octant(45.*J),{0.,-.414214},{0.,.414214},{{671.6,371.,BrassDeep},{673.,374.4,Brass},{676.,376.6,BrassPale},{680.,374.6,BrassDeep},{684.,375.,Brass},
                {687.6,378.6,BrassPale},{690.6,378.,Brass},{692.,371.,BrassDeep}});
        }
    }

    // ---- Walls ----------------------------------------------------------
    // A flat rectangle on a face, looking out along X.
    void Inlay(int Id,const FBay& F,double X,double T0,double T1,double Z0,double Z1,Paint Tone)
    {
        Leaf(Id,F.At(V(X,T0,Z0)),F.At(V(X,T1,Z0)),F.At(V(X,T1,Z1)),F.At(V(X,T0,Z1)),Tone);
    }
    // A pale line let into the wood near its edge, as on the belly of a violin. It stands
    // up a little and is worn round on both sides.
    void Purfling(int Id,const FBay& F,double X,double T0,double T1,double Z0,double Z1)
    {
        const Paint Worn=Tinted(HoneyPale,.72f);
        Frame(Id,F,X,T0,T1,Z0,Z1,{{0.,-.2,Worn},{.7,.9,HoneyPale},{3.6,.9,HoneyPale},{4.3,-.2,Worn}});
    }
    // The brass round an opening. A hatch has a sill and a door has none.
    void Architrave(int Id,const FBay& F,double X,double T0,double T1,double Z0,double Z1,bool Door)
    {
        Frame(Id,F,X,T0,T1,Z0,Z1,{{0.,-.4,BrassDeep},{1.2,2.6,Brass},{4.,4.2,BrassPale},{6.8,2.4,Brass},{7.6,1.2,BrassDeep},{10.4,1.2,Brass},{11.4,-.4,BrassDeep}},Door);
    }
    // The foot of a wall: stone with a hollowed edge, and a brass bead on it at Z. At both
    // ends the edge and the bead turn the corner of the stone and run back into the wall.
    void Plinth(int Id,const FBay& F,double X,double T0,double T1,double Z)
    {
        Trim(Id,F,V(X-2,T0,-12),V(X+8,T1,Z-5.),StoneInk);
        Returned(Id,F.Beside(V(X-2.4,0,0),0.),T0,T1,{{Z-5.,10.4,StoneInk},{Z-2.4,9.6,StoneDusk},{Z,5.8,StoneInk},
            {Z,5.8,BrassDeep},{Z+1.4,7.6,Brass},{Z+3.6,8.,BrassPale},{Z+5.6,6.2,Brass},{Z+6.4,2.,BrassDeep}});
    }
    // The same foot, 38 high, turned round a post. R is the stone at its edge, and the bead
    // closes on a post 7 cm slimmer than that.
    void Footing(int Id,V At,double R,int Sides)
    {
        Spun(Id,At,Sides,{{-12.,R+1.6,Tinted(StoneInk,.86f)},{33.,R,StoneInk},{35.6,R-.8,StoneDusk},{38.,R-4.6,StoneInk},
            {38.,R-4.6,BrassDeep},{39.4,R-2.8,Brass},{41.6,R-2.4,BrassPale},{43.6,R-4.2,Brass},{44.4,R-8.4,BrassDeep}},true);
    }
    // The post on an outer corner of the hall. The foot of both walls runs on round it, the
    // shaft leans in a little on its way up, and its head opens like a bell under the cornice.
    void CornerPost(int Id,const FBay& Corner)
    {
        if(!Ornate)return;
        Footing(Id,Corner.At(V(1247,0,0)),20.5,16);
        constexpr int Rows=5;
        TArray<V> Line;
        TArray<double> Girth;
        for(int J=0;J<=Rows;++J)
        {
            const double Z=FMath::Lerp(34.,288.,double(J)/Rows),T=(Z+8.)/322.;
            Line.Add(Corner.At(V(1240.+13.*FMath::Square(1.-T)-6.*sin(T*Circle*.5),0,Z)));
            Girth.Add(14.-4.*T);
        }
        Sweep(Id,Line,Girth,14,[](int J){return Tinted(DarkWood,.78f+.07f*J);});
        Spun(Id,Corner.At(V(1238.6,0,0)),14,{{282.6,8.6,BrassDeep},{285.,12.2,Brass},{288.6,12.2,BrassPale},{291.,9.8,BrassDeep},{291.,9.8,BrassDeep},
            {299.,10.6,Brass},{306.,12.2,Brass},{310.6,14.4,BrassPale},{313.,14.6,BrassPale},{314.4,12.4,Brass},{314.4,0.,BrassDeep}},true);
    }
    // The outside of a wall: its foot and the pale line. Past takes the foot further at either
    // end, where it dies into something. Only the pier is not on the curve of the crescent.
    void Skin(int Id,const FBay& F,double X,double T0,double T1,FVector2D Past=FVector2D(0.,0.),bool Bent=true)
    {
        const int First=Kit.Art(Id).N.Num();
        Plinth(Id,F,X,T0-Past.X,T1+Past.Y,38);
        Purfling(Id,F,X,T0+18,T1-18,60,300);
        if(Bent)Follow(Id,First);
    }
    // The inside: a dark dado between a skirting and a moulded rail.
    void Dado(int Id,const FBay& F,double X,double T0,double T1)
    {
        const int First=Kit.Art(Id).N.Num();
        const FBay Inside=F.Beside(V(X,0,0),Circle*.5);
        Trim(Id,F,V(X-4,T0,-4),V(X+1,T1,88),DarkWood);
        Moulding(Id,Inside,T0,T1,{{-3.,5.4,PlumWood},{9.6,5.4,PlumWood},{12.2,5.,PlumWood},{13.6,3.8,PlumWood}});
        Moulding(Id,Inside,T0,T1,{{84.6,3.8,BrassDeep},{86.,5.,Brass},{88.2,4.8,BrassDeep},{90.,6.6,Brass},{92.2,6.4,BrassPale},{93.4,4.4,Brass},{93.6,-.4,BrassDeep}});
        Follow(Id,First);
    }
    // A little cut star, inset in the local YZ plane. Alternating sides
    // of each long point catch different amounts of light.
    void Glint(int Id,const FBay& F,V At,double Wide,double Tall,double Depth,Paint Tone)
    {
        const V Peak=F.At(At+V(Depth,0,0));
        auto Point=[&](int J)
        {
            const double A=J*Circle/8.,R=J%2?.278:1.;
            return F.At(At+V(0,R*Wide*cos(A),R*Tall*sin(A)));
        };
        for(int J=0;J<8;++J)
            Shard(Id,Peak,Point(J),Point(J+1),J%2?Tone:Tinted(Tone,.68f));
    }

    // A sliver of light between two intersecting circles. The corners
    // of the outer and inner arcs run together at a single point on
    // each horn. Between them the glass swells over a golden backing.
    void Crescent(int Id,const FBay& F,V Heart,double R,double Depth,int Rows)
    {
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Start=Mesh.I.Num();
        const V D=V(0,.27,.2).GetSafeNormal(),Across=V::ForwardVector^D;
        const double Outer=.8,Inner=.66,Off=FMath::Sqrt(.27*.27+.2*.2);
        const double Cut=(Outer*Outer-Inner*Inner+Off*Off)/(2.*Off);
        const double Outside=acos(-Cut/Outer),Inside=acos((Off-Cut)/Inner);
        constexpr int Cuts=6;
        static constexpr double Reach[]={0.,.074,.22,.48,.76,.934,1.},Full[]={0.,.6,.88,1.,.84,.53,0.};
        int Last=First;
        for(int J=0;J<=Rows;++J)
        {
            const double T=J*2./Rows-1.;
            const V A=(Across*sin(T*Outside)-D*cos(T*Outside))*Outer;
            const V B=(Across*sin(T*Inside)-D*cos(T*Inside))*Inner+D*Off;
            const bool Point=J==0 || J==Rows;
            const int Now=Mesh.P.Num();
            for(int K=0;K<=(Point?0:Cuts);++K)
            {
                const double Rise=Full[K]*(1.-T*T);
                const V P=Heart+FMath::Lerp(A,B,Reach[K])*R+V(Rise*Depth,0,0);
                const Paint Tone=Mixed(AmberPane,Pearl,.12+.75*Rise+.11*Full[K]);
                Mesh.Vertex(Kit.At(F.At(P)),V::ZeroVector,Tone);
            }
            for(int K=0;J && K<Cuts;++K)
            {
                const int A0=J==1?Last:Last+K,B0=Point?Now:Now+K;
                if(J!=1)Mesh.Tri(A0,Point?Now:B0+1,A0+1);
                if(!Point)Mesh.Tri(A0,B0,B0+1);
            }
            Last=Now;
        }
        // Weight each corner by the actual area of the curved glass.
        for(int I=Start;I<Mesh.I.Num();I+=3)
        {
            const int A=Mesh.I[I],B=Mesh.I[I+1],C=Mesh.I[I+2];
            const V N=(Mesh.P[C]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
            for(int K:{A,B,C})Mesh.N[K]+=N;
        }
        for(int K=First;K<Mesh.P.Num();++K)Mesh.N[K]=Mesh.N[K].GetSafeNormal();
    }

    // The house seal. The field of enamel is gently lighter round its
    // edge, between the lamp and a second, finer ring of gilt.
    void Moon(int Id,const FBay& F,V Heart,double Radius)
    {
        const bool Large=Radius>60.;
        const int Steps=Large?64:32;
        const double G=Radius*.056+.66;
        const V Spot=F.At(Heart);
        const FQuat Pose=F.Turn*Outward();
        Spun(Id,Spot,Pose,Steps,{{-.5,Radius+1.12*G,Bronze},{.34*G,Radius+1.18*G,BrassDeep},
            {.72*G,Radius+.82*G,Brass},{1.08*G,Radius+.26*G,BrassPale},{1.04*G,Radius-.18*G,BrightGold},
            {.48*G,Radius-.63*G,Bronze},{.46*G,Radius-.92*G,NightBlue},{.52*G,Radius-1.05*G,BrightGold},
            {.65*G,Radius-1.22*G,BrightGold},{.6,Radius-1.45*G,BrassDeep},{.6,Radius-1.45*G,Iris},
            {.6,Radius*.69,Indigo},{.6,0.,NightBlue}});
        Crescent(Id,F,Heart+V(.45,0,0),Radius,.092*Radius,Large?48:24);
        Glint(Id,F,Heart+V(.88,.17*Radius,.13*Radius),.115*Radius,.18*Radius,Radius*.055,MintGlow);
        if(!Large)return;
        Glint(Id,F,Heart+V(.86,-.19*Radius,.42*Radius),.049*Radius,.078*Radius,2.6,Pearl);
        Glint(Id,F,Heart+V(.86,.46*Radius,-.09*Radius),.054*Radius,.092*Radius,3.,BrightGold);
        for(int K=0;K<8;++K)
        {
            const double A=Circle*K/8.;
            const V Seat=F.At(Heart+V(G*.84,Radius*cos(A),Radius*sin(A)));
            Spun(Id,Seat,Pose,10,{{-2.,4.2,Bronze},{1.6,4.6,BrightGold},{2.2,3.4,BrassDeep},{3.2,3.,K%2?Pearl:MintGlow},{4.2,0.,Pearl}});
        }
    }

    // The front door is the bell of a horn, lit just inside its lip. One outline makes the
    // arch and both its legs: from the wall over a rolled lip, down the flare, back through
    // the wall and out again as a moulding round the opening in the hall.
    void DoorArt()
    {
        if(!Ornate)return;
        const FBay Door(V(-370,0,0),0.);
        const V Heart(0,0,150);
        constexpr double Half=Circle*.5;
        const FTurn Bell[]={{0.,165.6,BrassDeep},{28.,165.6,BrassDeep},{34.6,164.9,Brass},{38.2,161.6,BrassPale},{39.,157.,BrassPale},{36.8,152.,BrassPale},
            {31.,145.2,Brass},{24.,135.4,Brass},{15.,124.6,Brass},{7.,115.6,BrassDeep},{0.,110.6,BrassDeep},{-31.,110.2,BrassDeep},
            {-35.6,112.6,Brass},{-36.4,118.,BrassPale},{-34.6,123.,BrassDeep},{-34.6,150.,BrassDeep},{-36.4,154.,BrassPale},{-34.,159.6,Brass},{-29.6,161.,BrassDeep}};
        constexpr int Count=UE_ARRAY_COUNT(Bell);
        Spun(DoorHead,Door.At(Heart),Door.Turn*Outward(),42,Bell,Count,0.,Half);
        // A strip of enamel follows the flare. Its ends meet the same
        // section on the jambs, and every star lies on its own tangent.
        const FTurn Ribbon[]={{32.,148.,Bronze},{35.,146.8,BrightGold},{34.,144.,Brass},
            {33.4,143.,NightBlue},{23.,131.,Iris},{22.4,130.,BrassDeep},{21.8,128.,BrightGold},{16.,127.6,Bronze}};
        Spun(DoorHead,Door.At(Heart),Door.Turn*Outward(),42,Ribbon,UE_ARRAY_COUNT(Ribbon),0.,Half);
        for(int J=0;J<15;++J)
        {
            const double A=Half*(J+.5)/15.;
            const V D(0,cos(A),sin(A)),Tangent(0,-sin(A),cos(A));
            const V Centre=Door.At(Heart+D*137.+V(28.8,0,0));
            const FBay Seat(Centre,FRotationMatrix::MakeFromXZ(V::ForwardVector-D*.87,Tangent).ToQuat());
            if(J==7)
            {
                Spun(DoorHead,Centre,Seat.Turn*Outward(),18,{{-3.,12.,Bronze},{.8,12.6,Brass},{2.,11.,BrightGold},{1.4,9.,NightBlue},{1.4,0.,Iris}});
                Glint(DoorHead,Seat,V(2.,0,0),8.,8.8,3.2,MintGlow);
            }
            else Glint(DoorHead,Seat,V::ZeroVector,J%2?3.:5.4,J%2?4.:8.,2.,J%2?MintGlow:Pearl);
        }
        // A lit tube is let into the throat, as far as its middle.
        Spun(DoorHead,Door.At(Heart),Door.Turn*Outward(),42,{{10.6,120.1,Candle},{10.9,115.9,Candle},{6.7,115.8,Candle}},0.,Half);
        for(int K:{0,1})
        {
            const double S=Way(K);
            const FBay Leg(Door.Base,FRotationMatrix::MakeFromXZ(V(0,S,0),V::ForwardVector).ToQuat());
            Moulding(Jamb[K],Leg,S*-4.,S*150.,Bell,Count);
            Moulding(Jamb[K],Leg,S*12.,S*150.,Ribbon,UE_ARRAY_COUNT(Ribbon));
            const FBay Strip(Door.At(V(28.8,S*137.,0)),atan2(-S*.87,1.));
            for(double Z:{28.,56.,84.,112.,140.})
                Glint(Jamb[K],Strip,V(0,0,Z),3.8,6.4,1.8,Z==84.?MintGlow:Pearl);
            Tube(Jamb[K],Door.At(V(9,S*117.6,-4)),Door.At(V(9,S*117.6,150)),2.6,Candle,4);
            Trim(Jamb[K],Door,V(-4,S*113,-10),V(42,S*171,14),StoneInk);
            // A bent arm grows out of the wall and holds a lantern in front of each
            // corner window.
            auto Arch=[&](double T)
            {
                const double A=T*Circle*.42;
                return Door.At(V(62.*T-2.,S*(162.+34.*T),236.+48.*sin(A)));
            };
            Bough(Jamb[K],10,5,3.4,BrassPale,9,Arch);
            Turnery(Jamb[K],Arch(1.),Arch(1.)*2.-Arch(.98),8,{{-4.4,2.9,BrassDeep},{-1.,5.2,Brass},{3.,4.6,BrassPale},{5.6,0.,BrassPale}});
            Lantern(Jamb[K],Arch(1.),2,14);
        }
    }

    // An inlaid brass reed on each side of the indigo mullion. Both
    // capital and foot stay within the width of the timber.
    void Reed(int Id,const FBay& F)
    {
        const FTurn Stemwork[]={{104.,5.7,Bronze},{108.,5.7,Brass},{110.,5.7,BrassPale},{113.,5.,Bronze},
            {116.,5.1,Brass},{119.,4.8,BrightGold},{123.,3.4,BrassDeep},{141.,1.45,BrassPale},
            {180.,1.05,Brass},{225.,1.45,BrassPale},{246.,3.4,BrassDeep},{249.,5.1,BrightGold},
            {252.,4.6,Brass},{255.,4.7,Bronze},{257.,5.7,BrassPale},{259.,5.7,Brass},{264.,5.7,Bronze}};
        Sheet(Id,UE_ARRAY_COUNT(Stemwork)-1,4,F.Turn.GetAxisX(),[&](int J,int I)
        {
            const FTurn& Spot=Stemwork[J];
            const double U=.5*I-1.,Rise=.9+.34*Spot.Out;
            return F.At(V(Rise*(1.-U*U)-.22,Spot.Out*U,Spot.Up));
        },[&](int J,int I){return Tinted(Stemwork[J].Tone,I%4==0?.6f:I==2?1.1f:.94f);});
        Glint(Id,F,V(.4,0,180.),5.6,17.,3.,BrightGold);
        Glint(Id,F,V(2.5,0,180.),3.,9.5,2.2,MintGlow);
    }

    // The belly of an archtop, carved out of a wall inside its purfling. It climbs from the edge
    // in a short hollow to a level field that stands Rise off the wall, where sound holes can be
    // let in. The lacquer is a sunburst, amber in the middle and nearly black round the edge.
    void Soundboard(int Id,const FBay& F,double X,double T0,double T1,double Rise)
    {
        if(!Ornate)return;
        constexpr double Z0=64.6,Z1=295.4,Tall=Z1-Z0;
        constexpr int Rows=11;
        const double Long=T1-T0;
        const int Cols=Long>300.?16:10;
        // Even the amber is no lighter than plain rosewood, or the lit holes would be lost on it.
        const Paint Amber(0xb8622f,.34f),Cherry(0x8c3d35,.37f),Umber(0x3f1c34,.42f);
        // Where the lines of the carving lie. They are close together in the hollow.
        auto Mark=[](int K,int Count,double Reach)
        {
            static constexpr double Edge[]={0.,3.,9.,20.};
            const int Far=Count-K;
            return K<4?Edge[K]:Far<4?Reach-Edge[Far]:FMath::Lerp(20.,Reach-20.,(K-3.)/(Count-6.));
        };
        auto Climb=[](double In,double Reach){return FMath::SmoothStep(0.,20.,FMath::Min(In,Reach-In));};
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Sheet(Id,Rows,Cols,F.Turn.GetAxisX(),[&](int J,int I)
        {
            const double T=Mark(I,Cols,Long),Z=Mark(J,Rows,Tall);
            return F.At(V(X-.1+Rise*Climb(T,Long)*Climb(Z,Tall),T0+T,Z0+Z));
        },[&](int J,int I)
        {
            const double A=FMath::Abs(2.*Mark(I,Cols,Long)/Long-1.),B=FMath::Abs(2.*Mark(J,Rows,Tall)/Tall-1.);
            const double Out=FMath::Pow(A*A*A+B*B*B,1./3.);
            return Mixed(Mixed(Amber,Cherry,FMath::SmoothStep(.12,.74,Out)),Umber,FMath::SmoothStep(.62,1.04,Out));
        });
        // It is too shallow to show its arch, so the light is turned on it as if it had more.
        const FQuat World=Kit.Turn(F.Turn);
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Cols;++I)
        {
            V& Normal=Mesh.N[First+J*(Cols+1)+I];
            const V Arch(0,.3*(2.*Mark(I,Cols,Long)/Long-1.),.2*(2.*Mark(J,Rows,Tall)/Tall-1.));
            Normal=(Normal+World.RotateVector(Arch)).GetSafeNormal();
        }
    }
    // What the strings of a double bass need, at the size of a wall: a tailpiece hung from a
    // button, a carved bridge between the sound holes, and a nut under the cornice. X is the field
    // of the belly, and the wall lies 4 cm behind that.
    void Bridgework(int Id,const FBay& F,double X)
    {
        if(!Ornate)return;
        Spun(Id,F.At(V(X-5.,0,69)),F.Turn*Outward(),12,{{0.,5.4,BrassDeep},{6.6,5.8,Brass},{8.6,4.4,BrassPale},{9.,2.6,BrassDeep},{9.6,0.,BrightGold}});
        for(double S:{-1.,1.})Tube(Id,F.At(V(X+2.6,S*1.8,70)),F.At(V(X+2.6,S*5.,90)),1.1,PlumWood,5);
        Fretwork(Id,F,X,5.6,8,PlumWood,[](double T){return FVector2D(0.,FMath::Lerp(82.,142.,T));},[](double T){return 10.5+12.*FMath::Pow(T,1.6);});
        Glint(Id,F,V(X+5.5,0,116),6.4,13,1.6,Pearl);
        // Two legs that draw in to a waist, a heart between them and a crown over both.
        for(double S:{-1.,1.})
            Fretwork(Id,F,X,8,14,Ivory,[&](double T)
            {
                static const V Leg[]={V(55,153,0),V(45,154.4,0),V(34,162,0),V(28,174,0),V(31.5,185,0),V(43,192,0),V(55,195,0)};
                const V Spot=Fair(Leg,UE_ARRAY_COUNT(Leg),T);
                return FVector2D(S*Spot.X,Spot.Y);
            },[](double T){return 4.6+2.4*sin(T*Circle*.5);});
        Fretwork(Id,F,X,6.6,6,Tinted(Ivory,.92f),[](double T){return FVector2D(0.,FMath::Lerp(168.,206.,T));},[](double){return 17.;});
        Fretwork(Id,F,X,7.3,6,Ivory,[](double T){return FVector2D(60.*T-30.,172.);},[](double){return 4.6;});
        Fretwork(Id,F,X,9.2,16,Ivory,[](double T)
        {
            const double A=2.*T-1.;
            return FVector2D(60.*A,206.-12.*A*A);
        },[](double T){return 5.4-1.6*FMath::Square(2.*T-1.);});
        for(double S:{-1.,1.})Disc(Id,F,V(X+6.9,S*3.7,191.4),0,0,4.8,0,Hollow,12);
        Shard(Id,F.At(V(X+6.9,8,189.4)),F.At(V(X+6.9,-8,189.4)),F.At(V(X+6.9,0,179)),Hollow);
        Slab(Id,F.Beside(V(X+10,0,0),0.),-34,34,16,297.6,306.6,Ivory);
        for(int J=0;J<4;++J)
        {
            const double Side=(J-1.5)/1.5;
            const V Crown0=F.At(V(X+10.6,38.*Side,207.-4.8*Side*Side));
            Tube(Id,F.At(V(X+4.6,13.*Side,130)),Crown0,1.5,BrassPale,5);
            Tube(Id,Crown0,F.At(V(X+7.4,25.*Side,302)),1.5,BrassPale,5);
        }
    }
    // The cover of a resonator guitar, spun out of brass. The cafe's lamps show through its holes.
    void Resonator(int Id,const FBay& F,V Heart,double R)
    {
        if(!Ornate)return;
        const FQuat Look=F.Turn*Outward();
        Spun(Id,F.At(Heart),Look,40,{{-.4,R+1.4,BrassDeep},{2.6,R+1.,Brass},{4.4,R-1.6,BrassPale},{4.2,R-5.,Brass},{2.6,R-7.4,BrassDeep},{3.6,.8*R,Brass},
            {5.4,.74*R,BrassPale},{5.4,.42*R,Brass},{4.6,.38*R,BrassDeep},{6.8,.32*R,BrassPale},{8.4,.2*R,BrightGold},{8.8,0.,BrassPale}});
        for(int J=0;J<8;++J)
        {
            const double A=Circle*(J+.5)/8.;
            Spun(Id,F.At(Heart+V(5.2,.58*R*cos(A),.58*R*sin(A))),Look,10,{{.3,.13*R,BrassDeep},{1.1,.122*R,BrassPale},{.8,.104*R,BrassDeep},{.8,.104*R,AmberPane},{1.,0.,Candle}});
        }
    }
    // A phrase of swing in upright battens, as long and as short as a needle would cut it. A thin
    // brass groove runs through them, and lamps with their light on a dish stand over every sixth.
    void Phrase(int Id,const FBay& F,double T0,int Count)
    {
        if(!Ornate)return;
        static constexpr double Beats[]={15,34,58,42,22,50,66,46,20,13,38,62,48,26,44,60,30,16};
        constexpr int Bars=UE_ARRAY_COUNT(Beats);
        constexpr double Step=17.,Groove=190.;
        for(int J=0;J<Count;++J)
        {
            const double Half=Beats[J%Bars];
            const Paint Tone=Mixed(RoseWood,HoneyPale,.12+.8*Half/66.),Edge=Tinted(Tone,.6f);
            Moulding(Id,Upright(F,T0+Step*J),Sawn(Groove-Half),Sawn(Groove+Half),{{-4.2,-.2,Edge},{-4.,2.2,Edge},{-2.8,3.4,Tone},{2.8,3.4,Tone},{4.,2.2,Edge},{4.2,-.2,Edge}});
            if(J%6==2)Dish(Id,F,V(0,T0+Step*(J+.5),277),9.4,14);
        }
        Batten(Id,F,T0-11.,T0+Step*(Count-1)+11.,-.6,1.8,Groove-1.2,Groove+1.2,Brass);
    }
    // The wall behind the cafe's shelves is a glowing panel in a brass arch. Small bulbs hang from
    // both shelves, and what they throw on the panel is painted there.
    void BackBar(int Id,const FBay& F)
    {
        if(!Ornate)return;
        constexpr double Half=206.,Spring=212.,Apart=76.;
        const Paint Dark=Tinted(RoseWood,.42f);
        auto Lit=[](double T,double Z)
        {
            double Sum=0.;
            for(double Row:{133.,191.})for(int K=-2;K<=2;++K)
                Sum+=1./(1.+(FMath::Square(T-Apart*K)+1.7*FMath::Square(Z-Row))/620.);
            return FMath::Min(1.,.8*Sum);
        };
        auto Spot=[](int J,int I)
        {
            const double T=Half*(I/15.-1.),Top=Spring+40.*FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(T/Half)));
            return V(.8,T,FMath::Lerp(95.,Top,.1*J));
        };
        Sheet(Id,10,30,F.Turn.GetAxisX(),[&](int J,int I){return F.At(Spot(J,I));},[&](int J,int I)
        {
            const V Here=Spot(J,I);
            const double Glow=Lit(Here.Y,Here.Z);
            return Mixed(Mixed(Dark,AmberPane,.86*Glow),Candle,.5*Glow*Glow);
        });
        Fretwork(Id,F,.6,3.2,30,Brass,[&](double T)
        {
            if(T<.2)return FVector2D(-Half,FMath::Lerp(94.,Spring,5.*T));
            if(T>.8)return FVector2D(Half,FMath::Lerp(94.,Spring,5.-5.*T));
            const double A=(T-.2)/.6*Circle*.5;
            return FVector2D(-Half*cos(A),Spring+40.*sin(A));
        },[](double){return 3.;});
        for(double Under:{138.,196.})for(int K=-2;K<=2;++K)
            Spun(Id,F.At(V(9,Apart*K,Under)),8,{{-8.4,0.,Pearl},{-6.8,2.3,Candle},{-4.,3.1,Candle},{-1.8,2.,AmberPane},{-1.8,2.4,BrassDeep},{.4,2.1,Brass}});
    }

    void HallArt()
    {
        if(!Ornate)return;
        const FBay Axis=Radial(180.);
        auto Strung=[&](int Id,const FBay& F,double X,double Spread,double Tall)
        {
            // Every bay of the back is the belly of a bass, strung up to the terrace.
            constexpr double Rise=4.;
            Soundboard(Id,F,X,-299.5,299.5,Rise);
            for(double S:{-1.,1.})SoundHole(Id,F,V(X+Rise+.1,S*Spread,176),Tall,-S);
            Bridgework(Id,F,X+Rise);
        };
        Skin(RearWall,Axis,1200,-322,322);
        Strung(RearWall,Axis,1200,104,160);
        Dado(RearWall,Axis,1170,-312,312);
        // The beds behind the house leave the middle of each bay to its strings.
        for(double S:{-1.,1.})WallBed(RearWall,Axis,1209,S*205.,92,46,int(3.+S));
        for(int K:{0,1})
        {
            const FBay Hall=HallBay(K),Court=Hall.Beside(V(600,0,0),Circle*.5),Seam=SeamOf(K);
            Skin(HallWall[K],Hall,1200,-322,322);
            Strung(HallWall[K],Hall,1200,112,190);
            Dado(HallWall[K],Hall,1170,-312,312);
            for(double S:{-1.,1.})WallBed(HallWall[K],Hall,1209,S*212.,84,46,int(7.+5.*K+S));

            // What the court sees through the windows: velvet behind the band, and a phrase of
            // their tune along the wall on both sides of the stair. All of it is over the dado.
            const FBay Inside=Hall.Beside(V(1170,0,0),Circle*.5);
            if(K)Phrase(HallWall[K],Inside,-258,18);
            else
            {
                CurtainRod(HallWall[K],Inside,4.6,-254,66,297);
                Drape(HallWall[K],Inside,0,-250,62,97,296,6,13);
                Phrase(HallWall[K],Inside,84,12);
            }
            // The two ways into the wings are hung with it too, tied back to the posts so that
            // the opening stays clear, and under a frill that ends above its head.
            for(double S:{-1.,1.})
            {
                const FBay Face=Seam.Beside(V(0,S*15.,0),S*Circle*.25);
                const bool Front=S*Way(K)>0.;
                // The bandstand comes up to the outer post of one of them. In the wings there is
                // a single curtain on a rod of its own.
                Drape(Divider[K],Face,0,-S*930.,-S*992.,Front && !K?25.:5.,Front?271.:262.,9,4,118);
                if(!Front)
                {
                    CurtainRod(Divider[K],Face,5,S>0.?-998.:932.,S>0.?-932.:998.,263);
                    continue;
                }
                Drape(Divider[K],Face,0,-S*692.,-S*657.,5,271,8,3,118);
                Drape(Divider[K],Face,0,-S*694.,-S*994.,270,306,5.4,10);
            }
            for(double Bay:{180.-15.*Way(K),180.-45.*Way(K)})CornerPost(HallWall[K],Radial(Bay));
            Batten(Divider[K],Seam.Beside(V(811,0,0),Circle*.25),-115,115,-17,17,HeadZ-.6,HeadZ+7.,Brass);

            // The windows by the door have a brass sill and a lit line below. All that runs
            // along this wall in the court goes on into the walls that it meets there. The
            // sill is two boards back to back, and the one in the hall stops short of them.
            const int First=Kit.Art(Casement[K]).N.Num();
            Slab(Casement[K],Court.Beside(V(8,0,0),0.),-175,175,20,100,106,Brass);
            Slab(Casement[K],Court.Beside(V(-34,0,0),Circle*.5),-163,163,22,100,106,Brass);
            Batten(Casement[K],Court,-175,175,-2,6.4,HeadZ-2.,HeadZ+5.,Brass);
            Plinth(Casement[K],Court,0,-166,166,30);
            Purfling(Casement[K],Court,0,-142,142,42,92);
            Filament(Casement[K],Court,-118,118,66,3,AmberPane);
            Follow(Casement[K],First);
            for(double S:{-1.,1.})
            {
                Reed(Casement[K],Hall.Beside(V(607,S*42.,0),Circle*.5));
                Reed(Casement[K],Hall.Beside(V(623,S*42.,0),0.));
                // The line of light runs into a pair of cast brass buttons.
                Spun(Casement[K],Court.At(V(0,S*119.,66)),Court.Turn*Outward(),14,
                    {{-.6,9.,Bronze},{2.6,9.6,Brass},{3.8,8.,BrassPale},{3.2,6.2,Bronze},{3.,5.2,NightBlue},{3.,0.,Iris}});
                Glint(Casement[K],Court,V(3.4,S*119.,66.),3.8,5.1,2.1,Pearl);
            }
            Cushion(Casement[K],Hall,V(630.5,-119,43),V(672.5,119,50.5),Velvet);
        }
        // Three lamps down the middle of the hall. All end above 260.
        for(int K:{0,1})Lantern(Gallery[K],HallBay(K).At(V(830,Hand(K)*36.,306)),2,14);
        Lantern(SalonFront,V(-556,0,BeamZ+2.),4,15);
    }

    void WingArt()
    {
        if(!Ornate)return;
        // The green room keeps its back to the court, so that wall has the moon.
        const FBay Stage=WingBay(0),Cafe=WingBay(1),Garden=TipOf(1);
        const FBay Back=Stage.Beside(V(600,0,0),Circle*.5),Hatch=Cafe.Beside(V(600,0,0),Circle*.5);
        // Its foot runs on behind the lower one of the hall windows, and so does the cafe's.
        Skin(InnerWall[0],Back,0,-159,159,FVector2D(0,16));
        Moon(InnerWall[0],Back,V(0,0,180),98);
        // A curtain has been drawn back from it. On one side the mast stands close.
        CurtainRod(InnerWall[0],Back,5.4,-137,149,291);
        for(double S:{-1.,1.})Drape(InnerWall[0],Back,.8,S*109.,S>0.?146.:-135.,54,290,9,S>0.?4:3,136);
        // The stage door has a crescent lamp over it. The foot of the wall dies into its
        // brass, which stands 1 cm further out.
        for(double S:{-1.,1.})
        {
            Skin(WingWall[0],Stage,1080,S>0.?118.:-289.,S>0.?289.:-118.,S>0.?FVector2D(8,0):FVector2D(0,8));
            Soundboard(WingWall[0],Stage,1080,S>0.?140.5:-266.5,S>0.?266.5:-140.5,4);
            SoundHole(WingWall[0],Stage,V(1084.1,S*203,180),164,-S);
            WallBed(WingWall[0],Stage,1089,S*212.,60,42,int(20.+S));
            // The green room hears the same tune, over the heads of the cases.
            Phrase(WingWall[0],Stage.Beside(V(1050,0,0),Circle*.5),S>0.?126.:-245.,8);
            Trim(WingWall[0],Stage,V(1048,S*103,-4),V(1089,S*119,HeadZ),Brass);
        }
        Trim(WingWall[0],Stage,V(1048,-119,HeadZ-2.),V(1089,119,HeadZ+14.),Brass);
        Architrave(WingWall[0],Stage,1089,-117,117,-12,HeadZ+12.,true);
        Bracket(WingWall[0],Stage.At(V(1078,0,298)),Stage.At(V(1122,0,304)),.6);
        Lantern(WingWall[0],Stage.At(V(1118,0,303)),3,14);

        // The cafe serves the court under a coral awning.
        Skin(InnerWall[1],Hatch,0,-159,159,FVector2D(16,0));
        for(double S:{-1.,1.})Trim(InnerWall[1],Hatch,V(-31,S*95,106),V(1,S*106,HeadZ),Brass);
        Trim(InnerWall[1],Hatch,V(-31,-106,HeadZ-1.),V(1,106,HeadZ+8.),Brass);
        Architrave(InnerWall[1],Hatch,.4,-106.4,106.4,95.6,HeadZ+10.4,false);
        Awning(InnerWall[1],Hatch);
        Skin(WingWall[1],Cafe,1080,-289,289);
        Soundboard(WingWall[1],Cafe,1080,-266.5,266.5,4);
        for(double S:{-1.,1.})SoundHole(WingWall[1],Cafe,V(1084.1,S*96,176),190,-S);
        Resonator(WingWall[1],Cafe,V(1084,0,180),64);
        for(double S:{-1.,1.})WallBed(WingWall[1],Cafe,1089,S*176.,86,46,int(24.+S));
        Dado(WingWall[1],Cafe,1050,-278,278);
        BackBar(WingWall[1],Cafe.Beside(V(1050,0,0),Circle*.5));
        for(double Edge:{698.,924.})Trim(TipWall[1],Garden,V(Edge-6,-18,-4),V(Edge+6,18,HeadZ),Brass);
        Trim(TipWall[1],Garden,V(692,-18,HeadZ-2.),V(930,18,HeadZ+10.),Brass);
        Architrave(TipWall[1],Garden.Beside(V(811,-18,0),-Circle*.25),0,-118.8,118.8,-12,HeadZ+9.8,true);
        Bracket(TipWall[1],Garden.At(V(811,-12,296)),Garden.At(V(811,-56,302)),1.6);
        Lantern(TipWall[1],Garden.At(V(811,-52,301)),3,14);

        // Two shelves of cups and bottles face the court through the hatch.
        for(int Row:{0,1})
        {
            const double Z=142.+58.*Row;
            Slab(WingWall[1],Cafe.Beside(V(1026,0,0),Circle*.5),-196,196,26,Z-4.,Z,HoneyPale);
            for(int J=0;J<9;++J)
            {
                const V Spot=Cafe.At(V(1037,-172+43*J,Z-.2));
                if((J+Row)%3)
                {
                    const Paint& Glaze=J%2?Indigo:CoralDeep;
                    const Paint& Light=J%2?MintGlow:AmberPane;
                    // Dipped in glaze to the shoulder. Lit glass runs on over that in one curve,
                    // up a slender neck to a rolled lip.
                    Spun(WingWall[1],Spot,10,{{0.,5.8,Tinted(Glaze,.62f)},{1.6,6.5,Tinted(Glaze,.8f)},{19.,7.,Glaze},{19.,7.,Light},{22.6,6.3,Light},{26.,4.1,Light},
                        {29.,2.7,Light},{32.8,2.2,Light},{34.2,2.8,Light},{35.2,2.1,Light},{34.8,0.,Light}});
                }
                // A bowl on a narrow foot. The wall is full and rolls in at the lip.
                else Spun(WingWall[1],Spot,12,{{0.,4.8,Tinted(Ivory,.62f)},{1.8,4.7,Tinted(Ivory,.74f)},{4.4,7.9,Ivory},{8.8,10.4,Ivory},{12.2,11.2,Ivory},{13.,10.7,Ivory},
                    {12.,10.,Tinted(Ivory,.8f)},{12.,10.,CoralPale},{11.4,0.,CoralPale}});
            }
        }
        for(double T:{-74.,0.,74.})Lantern(Arm[1],Cafe.At(V(664,T,BeamZ+1.)),18,11,0xff6a4c);
        Lantern(Arm[0],Stage.At(V(840,0,305)),2,14);
    }

    // A short striped awning. It hangs above 250 and is only cloth.
    void Awning(int Id,const FBay& F)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Ribbon(Id);
        constexpr int Stripes=9,Rows=3,Points=8;
        constexpr double Half=122.,Wide=2.*Half/Stripes;
        static constexpr double Fall[][2]={{2,308},{30,301.4},{60,289.6},{86,272}};
        const FQuat World=Kit.Turn(F.Turn);
        for(int J=0;J<Stripes;++J)
        {
            // The light follows the sag of the cloth, and runs on over every stripe.
            const double T0=J*Wide-Half,T1=T0+Wide;
            const Paint& Dye=J%2?Ivory:CoralDeep;
            const int First=Mesh.P.Num();
            for(int K=0;K<=Rows;++K)
            {
                const double* Above=Fall[FMath::Max(K-1,0)];
                const double* Below=Fall[FMath::Min(K+1,Rows)];
                const V Sky=World.RotateVector(V(Above[1]-Below[1],0,Below[0]-Above[0]).GetSafeNormal());
                for(double T:{T0,T1})
                {
                    Mesh.Vertex(Kit.At(F.At(V(Fall[K][0],T,Fall[K][1]))),Sky,Dye);
                    Mesh.UV.Last().X=.16*K/Rows;
                }
                if(!K)continue;
                const int Here=First+2*K;
                Mesh.Tri(Here-2,Here+1,Here);
                Mesh.Tri(Here-2,Here-1,Here+1);
            }
            const int Tongue=Mesh.P.Num();
            for(int P=0;P<=Points;++P)
            {
                const double A=P*Circle*.5/Points;
                Mesh.Vertex(Kit.At(F.At(V(86,(T0+T1)*.5-Wide*.5*cos(A),272.-17.*sin(A)))),World.GetAxisX(),Dye);
                Mesh.UV.Last().X=.16+.3*sin(A);
                if(P>1)Mesh.Tri(Tongue,Tongue+P,Tongue+P-1);
            }
        }
        Pole(Id,F.At(V(86,-Half,272)),F.At(V(86,Half,272)),2.4,Brass,8);
        for(double S:{-1.,1.})Tube(Id,F.At(V(0,S*114,262)),F.At(V(86,S*114,272)),2.,Brass,6);
    }

    // Both flights climb the height of a floor on square treads. This gives each tread a
    // worn nosing with a shadow under it, and runs a brass bead up the open side.
    void Treads(int Id,V Start,double Yaw,double Run,double Width)
    {
        if(!Ornate)return;
        const int Count=FMath::CeilToInt32(LoftZ/17.);
        const double Deep=Run/Count,Tall=LoftZ/Count,Half=Width*.5-9.;
        const FBay Flight(Start,Yaw);
        for(int J=0;J<Count;++J)
        {
            const FBay Riser=Flight.Beside(V(J*Deep-.2,0,J*Tall),Circle*.5);
            Fade(Id,Riser.At(V(.5,-Half,0)),Riser.At(V(.5,Half,0)),Riser.At(V(.5,Half,Tall-3.6)),Riser.At(V(.5,-Half,Tall-3.6)),Tinted(Ivory,.86f),Tinted(Ivory,.46f));
            Moulding(Id,Riser,-Half,Half,{{Tall-4.6,.2,Tinted(Ivory,.62f)},{Tall-3.4,1.8,Tinted(Ivory,.8f)},{Tall-1.4,2.6,Ivory},{Tall+.3,1.5,Ivory},
                {Tall+.6,-1.4,Ivory},{Tall-.2,-3.8,Ivory}});
        }
        const FQuat Climb=Flight.Turn*FQuat(V::RightVector,-atan2(LoftZ,Run));
        const FBay String(Flight.At(V(Run*.5,-Width*.5-1.,LoftZ*.5)),FRotationMatrix::MakeFromXZ(-Flight.Turn.GetAxisY(),Climb.GetAxisZ()).ToQuat());
        // Its cut ends stand a little clear of the end of the string board.
        const double Long=FMath::Sqrt(Run*Run+LoftZ*LoftZ)*.5+.4;
        Moulding(Id,String,Sawn(-Long),Sawn(Long),{{1.4,-.2,BrassDeep},{2.4,1.5,Brass},{4.6,2.,BrassPale},{6.4,1.,Brass},{6.9,-1.4,Brass},{5.8,-4.4,BrassDeep}});
    }

    // Six shallow flutes on the part of each pipe that faces the room.
    // The metal is polished along one edge and cool in the valley. The
    // flutes gather in gently just below the crown.
    void Flutes(int Id,V Foot,double Lo,double Hi,double Bottom,double Top,double Deep,Paint Tone,int Count)
    {
        const Paint Cool=Mixed(Tinted(Tone,.48f),AquaGlass,.22);
        const double Pitch=Circle/(Count+2);
        for(int K=0;K<Count;++K)
        {
            const double Middle=(K-.5*(Count-1))*Pitch;
            Sheet(Id,5,4,V(cos(Middle),sin(Middle),0),[&](int J,int I)
            {
                static constexpr double At[]={0.,.07,.22,.75,.94,1.},Weight[]={0.,.8,1.,1.,.7,0.};
                const double T=At[J],U=.5*I-1.,A=Middle+.49*Pitch*U;
                const double R=FMath::Lerp(Bottom,Top,T)-.35+Deep*Weight[J]*(1.-U*U);
                return Foot+V(cos(A)*R,sin(A)*R,FMath::Lerp(Lo,Hi,T));
            },[&](int J,int I)
            {
                const Paint Shine=I==2?Mixed(Tone,BrassPale,.35):I==3?Tone:Cool;
                return J%5==0?Cool:Shine;
            });
        }
    }

    // The foot and the body of a flue pipe meet at a dark seat. Leave
    // a plain length of pipe for the two lips on either side of its mouth.
    void Flue(int Id,V Foot,double Height,int Note)
    {
        constexpr int Sides=18;
        constexpr double R=9.;
        const Paint Silver(0xf2d7b1,.29f,.42f,.16f);
        const Paint Metal=Note%5==1?Silver:Note%3==1?BrassPale:Note%3?Mixed(Brass,Bronze,.38):Brass;
        const double Knee=FMath::Min(24.,Height*.36),Bore=FMath::Min(18.,Height*.44);
        const double Step=Height-4.4;
        Spun(Id,Foot,Sides,{{-4.,3.8,Bronze},{.42*Knee,6.3,Metal},{.8*Knee,8.8,Metal},{Knee,9.5,BrassDeep},
            {Knee,9.5,BrightGold},{Knee+1.,9.8,BrassPale},{Knee+2.8,9.6,Bronze},{Knee+3.6,R,NightBlue},
            {Knee+3.6,R,Tinted(Metal,.74f)},{Step,R,Metal}});
        // Looking down from the stair, the rolled brass lip turns into a
        // cool inner wall. Every bore has a bottom well below the roll.
        Spun(Id,Foot,Sides,{{Height-5.,8.7,Bronze},{Height-3.5,9.8,Metal},{Height-1.7,10.2,BrassPale},
            {Height-.45,9.8,BrightGold},{Height,8.6,Metal},{Height-.8,7.6,BrassDeep},
            {Height-.8,7.6,PlumWood},{Height-Bore,7.2,Hollow},{Height-Bore,7.2,Hollow},{Height-Bore,0.,Hollow}});
        if(Height<=60.)return;
        Lips(Id,Foot,R,Circle/Sides);
        if(Height<76.)return;
        Flutes(Id,Foot,54.6,Height-5.,R,R,1.36,Metal,6);
        // Enamel bands repeat with the octave. Their gilt lips sit over
        // the roots of the fluting.
        if(Note%7==0 || Note%7==3)
            Spun(Id,Foot,Sides,{{55.,8.8,Bronze},{56.,10.1,BrassPale},{57.,10.2,BrightGold},{57.,10.2,NightBlue},
                {62.,10.2,Iris},{62.,10.2,BrightGold},{63.,10.1,Brass},{64.,8.8,Bronze}});
    }

    // The stair's case is dressed as a rank of organ pipes that climbs with it.
    void OrganArt()
    {
        if(!Ornate)return;
        Treads(Organ,V(-845,-290,0),Circle*.25,480,176);
        Treads(Ascent,V(620,-840,0),Circle*.5,490,260);
        for(int J=0;J<22;++J)
        {
            const double Y=-279.+21.4*J,Top=(Y+290.)*LoftZ/480.-6.;
            if(FMath::Abs(Y)<20. || Top<10.)continue;
            Flue(Organ,V(-748,Y,0),Top,J);
        }
        // The rack board is split round the central pier. Each foot
        // disappears into the dark wood below the lip of brass.
        const FBay Rank(V(-748.,0,0),0.);
        for(int K:{0,1})
        {
            const double Start=K?19.:-270.,End=K?182.:-19.;
            Moulding(Organ,Rank,Sawn(Start),Sawn(End),{{-4.,-11.,PlumWood},{-4.,10.,PlumWood},{5.,10.8,DarkWood},
                {8.,10.8,RoseWood},{9.,12.,Brass},{11.,11.8,BrassPale},{12.,9.,BrassDeep},{12.,-11.,PlumWood}});
        }
        // A handrail follows the treads on the wall side of the climb. It is turned in one
        // piece, with a ball and a collar at each end, and lies in the open heads of its posts.
        const V Low(-928,-290,88),High(-928,190,LoftZ+88.);
        const double Long=(High-Low).Size();
        Turnery(Organ,Low,High,10,{{-6.4,0.,BrassPale},{-5.,3.4,BrassPale},{-1.8,5.4,BrassPale},{2.2,5.3,Brass},{5.8,3.2,BrassDeep},{7.6,4.9,BrassPale},{9.8,4.,Brass},{9.8,4.,Brass},
            {Long-9.8,4.,Brass},{Long-9.8,4.,Brass},{Long-7.6,4.9,BrassPale},{Long-5.8,3.2,BrassDeep},{Long-2.2,5.3,Brass},{Long+1.8,5.4,BrassPale},{Long+5.,3.4,BrassPale},{Long+6.4,0.,BrassPale}});
        for(double T:{.04,.5,.96})
        {
            const V Foot(-928,FMath::Lerp(-290.,190.,T),LoftZ*T);
            Spun(Organ,Foot,8,{{3.,3.9,BrassDeep},{19.,2.7,Brass},{77.,2.4,Brass},{86.,3.4,BrassPale}});
        }

        // Outside, a brass rail runs up the balustrade between two newels.
        const FQuat Climb=FQuat(V::UpVector,Circle*.5)*FQuat(V::RightVector,-atan2(LoftZ,490.));
        const FBay Rail(V(375,-977,LoftZ*.5),FRotationMatrix::MakeFromXZ(V(0,-1,0),Climb.GetAxisZ()).ToQuat());
        Coping(Ascent,Rail,-299,299,77,7,10.8);
        Newel(Ascent,V(656,-980,0),FVector2D(16,14),6,17);
        Newel(Pier,V(139,-983,LoftZ),FVector2D(21,11),0,16);
        // The upper newel stands clear of the head of the slope, and a little to one side. The
        // rail eases over to the level on its way there, and draws in to enter a single face.
        constexpr int Stops=3;
        constexpr double Round=26.;
        const V Centre=Rail.At(V(0,-299,78.-Round));
        auto& Mesh=Kit.Art(Ascent);
        const int First=Mesh.P.Num();
        for(int S=0;S<=Stops;++S)
        {
            const double T=double(S)/Stops,Ease=T*T*(3.-2.*T),Tilt=T*atan2(LoftZ,490.);
            const V Up(sin(Tilt),0,cos(Tilt));
            const FBay Stop(Centre+Up*(Round-78.)+V(0,6.*(Ease-1.),0),FRotationMatrix::MakeFromXZ(V(0,-1,0),Up).ToQuat());
            const auto Section=Railing(77,6.+Ease,8.2+2.6*Ease);
            const int Row=Section.Num();
            for(int J=0;J<Row;++J)
            {
                const FTurn& Spot=Section[J];
                const FVector2D Lean=(Facing(Section.GetData(),Row,J-1)+Facing(Section.GetData(),Row,J)).GetSafeNormal();
                Mesh.Vertex(Kit.At(Stop.At(V(Spot.Out,0,Spot.Up))),Kit.Turn(Stop.Turn).RotateVector(V(Lean.X,0,Lean.Y)),Spot.Tone);
                if(!S || !J)continue;
                const int Here=First+S*Row+J,Back=Here-Row;
                Mesh.Tri(Back-1,Here,Here-1);
                Mesh.Tri(Back-1,Back,Here);
            }
        }
        // Below it, the wedge between the end of the balustrade and the newel is filled.
        Shard(Ascent,V(159,-970,LoftZ+41.),V(159,-977,LoftZ+68.5),V(173.5,-970,LoftZ+62.3),Indigo);
        Shard(Ascent,V(159,-984,LoftZ+41.),V(173.5,-984,LoftZ+62.3),V(159,-989,LoftZ+68.5),Indigo);
        // The outer flank is strung like a harp, shortest string at the foot.
        for(int J=0;J<9;++J)
        {
            const double X=162.+48.*J;
            Tube(Ascent,V(X,-973,-4),V(X,-973,(620.-X)*LoftZ/490.-6.),1.7,BrassPale,6);
        }
        // Only the pier's two outer ends show beside the steps. The foot of the first runs into
        // the wall of the arm, and the other three ends are free.
        Skin(Pier,TipOf(0).Beside(V(1020,38,0),0.),0,-22,45,FVector2D(10,-1),false);
        Skin(Pier,FBay(V(88,-1000,0),-Circle*.25),0,-41,41,FVector2D::ZeroVector,false);
        Moon(Pier,FBay(V(88,-690,0),Circle*.25),V(0,-9,234),27);
        const FBay Seats(V(0,-710,0),0.);
        for(int J=0;J<3;++J)
        {
            const double Y=60.*J,Z=126.-42.*J;
            const FBay Front=Seats.Beside(V(332,Y+60,0),Circle*.25);
            Slab(Tiers,Front.Beside(V(3,0,0),0.),-230,230,33,Z-5.,Z+.6,HoneyDeck);
            Filament(Tiers,Front,-220,220,Z-12.5,1.6);
            for(int K=0;K<2;++K)
            {
                const Paint& Cover=(J+K)%2?Velvet:CoralDeep;
                Spun(Tiers,Seats.At(V(150.+76.*J+210.*K,Y+34.,Z)),18,{{0.,22.4,Tinted(Cover,.6f)},{3.2,25.,Cover},{7.6,21.4,Cover},{9.6,10.,Cover},{9.,0.,Tinted(Cover,.7f)}});
            }
        }
    }

    // ---- Glazing --------------------------------------------------------
    // Each leaded light has a warm centre. The glass between the arcs
    // changes from honey to apricot, with a little of the violet sky
    // caught along the top and small differences between the four lights.
    void Pane(int Id,const FBay& F,double T0,double T1,double Z0,double Z1,double Handed,int Panel)
    {
        constexpr int Cells=16;
        const Paint Apricot(0xee7741,.29f,.1f,.82f),Rose(0xce5572,.31f,.12f,.54f);
        Sheet(Id,Cells,Cells,F.Turn.GetAxisX(),[&](int J,int K)
        {
            const double U=double(K)/Cells,W=double(J)/Cells;
            const double Bow=.64*sin(U*Circle*2.)*sin(U*Circle*2.)*sin(W*Circle*.5);
            return F.At(V(.8+Bow,FMath::Lerp(T0,T1,U),FMath::Lerp(Z0,Z1,W)));
        },[&](int J,int K)
        {
            const double U=double(K)/Cells,W=double(J)/Cells;
            const double Along=FMath::Lerp(T0,T1,U)*Handed-124.,Up=FMath::Lerp(Z0,Z1,W)-47.;
            const double R=FMath::Sqrt(Along*Along+Up*Up);
            const double Ray=.5+.5*cos((R-55.)*Circle/74.);
            const double Hot=sin(U*Circle*.5)*sin((.22+.78*W)*Circle*.5);
            const double Tint=.11*sin(Panel*1.82+U*6.*Handed+W*3.);
            Paint Tone=Mixed(Apricot,AmberPane,FMath::Clamp(.52+.46*Ray+Tint,0.,1.));
            Tone=Mixed(Tone,Candle,FMath::Clamp(.72*Hot+.33*Ray,0.,1.));
            return Mixed(Tone,Rose,.76*FMath::SmoothStep(238.,328.,R));
        });
    }
    // The salon is the lantern. Each corner is a lit pane behind three strings,
    // with waves of sound spreading across it from the front.
    void SalonArt()
    {
        if(!Ornate)return;
        for(int J=0;J<4;++J)
        {
            for(int Side:{0,1})
            {
                const FBay F=Octant(45.+90.*J,LoftZ).Beside(V(Side?348:372,0,0),Side?Circle*.5:0.);
                const bool Right=(J>1)!=(Side==1);
                const double Turn=Right?Circle*.25:0.;
                const double S=Right?1.:-1.;
                Pane(Facet[J],F,-126,126,46,318,S,J);
                Frame(Facet[J],F,0,-133,133,39,325,{{0.,-.6,BrassDeep},{1.4,4.2,Brass},{4.2,5.8,BrassPale},{7.2,4.4,Brass},{9.4,.5,BrassDeep}});
                for(double T:{-63.,0.,63.})Moulding(Facet[J],Upright(F,T),44,320,{{-2.8,.4,PlumWood},{-1.7,3.8,PlumWood},{1.7,3.8,PlumWood},{2.8,.4,PlumWood}});
                // Each wave starts and ends inside the frame, and a wider one has more steps. It
                // is half round, since its back would lie in the pane.
                for(double R:{92.,166.,240.})
                {
                    const Paint& Crest=R>200.?BrassPale:PlumWood;
                    const Paint Edge=Tinted(Crest,.6f);
                    const V Pin=F.At(V(0,S*124.,47));
                    const int Segments=R<100.?12:R<200.?20:28;
                    Spun(Facet[J],Pin,F.Turn*Outward(),Segments,
                        {{.3,R+4.4,Edge},{4.8,R+3.6,Crest},{6.2,R+1.8,Crest},{6.6,R,R>200.?Pearl:BrassDeep},
                        {6.2,R-1.8,Crest},{4.8,R-3.6,Crest},{.3,R-4.4,Edge}},Turn-4./R,Turn+Circle*.25+4./R);
                }
                // Suspended stars of coloured glass at the two ends of the
                // musical phrase. The heavy leading is on the outside.
                const V Jewel(2.1,-S*92.,246.);
                Tube(Facet[J],F.At(V(2.2,Jewel.Y,249.)),F.At(V(2.2,Jewel.Y,317.)),1.2,PlumWood);
                Glint(Facet[J],F,Jewel,22.,38.,1.1,PlumWood);
                Glint(Facet[J],F,Jewel+V(1.3,0,0),16.,30.,3.4,AquaGlass);
                Glint(Facet[J],F,V(2.1,-S*31.,282.),8.6,14.,2.1,Pearl);
                Glint(Facet[J],F,V(2.1,S*94.,90.),11.8,20.,1.,PlumWood);
                Glint(Facet[J],F,V(3.3,S*94.,90.),7.8,13.,2.7,MintGlow);
            }
            // The posts of each opening carry a saxophone's keys.
            auto Keys=[&](const FBay& F,double T)
            {
                // Pearl buttons in padded brass.
                for(double Z:{92.,164.,236.})
                {
                    const Paint Lustre=Z==164.?MintGlow:Pearl;
                    Spun(Facet[J],F.At(V(372,T,Z)),F.Turn*Outward(),18,{{-.5,17.,Bronze},{1.6,18.,Brass},
                        {4.4,16.6,BrassPale},{6.2,14.8,Brass},{6.4,12.2,Bronze},{5.2,10.8,NightBlue},{6.,9.6,BrassPale},
                        {6.,9.6,Tinted(Ivory,.84f)},{8.,8.,Mixed(Lustre,Ivory,.46)},{10.,4.8,Lustre},{10.4,0.,Pearl}});
                }
                // The rod that carries them comes to a point above and below.
                Spun(Facet[J],F.At(V(375,T,0)),7,{{27.,0.,Brass},{31.,2.4,BrassDeep},{31.,2.4,BrassDeep},{309.,2.4,BrassDeep},{309.,2.4,BrassDeep},{313.,0.,Brass}});
            };
            if(J!=2)Keys(Octant(90.*J,LoftZ),127);
            if(J!=1)Keys(Octant(90.*(J+1),LoftZ),-127);
        }
        for(int J=0;J<3;++J)
        {
            const FBay F=Octant(J==2?270.:90.*J,LoftZ);
            Batten(Lintel[J],F,-104,104,345,377.4,257,265,Brass);
            Purfling(Lintel[J],F,372,-90,90,276,330);
            // The same seal in miniature over the three openings, flanked
            // by the sweeping lines of a stave.
            Moon(Lintel[J],F,V(372,0,303),18.);
            for(double S:{-1.,1.})
            {
                for(int K=-1;K<=1;++K)
                    Bough(Lintel[J],10,2.8,.84,K?Brass:BrightGold,6,[&](double T)
                    {
                        const double End=FMath::Max(0.,1.-T*6.),Tip=FMath::Max(0.,T*10.-9.);
                        return F.At(V(372.65-4.*End-2.*Tip,S*(13.+(K?52.:62.)*T),303.+K*7.+7.*sin(4.6*T)));
                    });
                Glint(Lintel[J],F,V(373.,S*76.,296.),4.5,7.,1.8,MintGlow);
            }
        }

        const FBay Rear=Octant(180.,LoftZ),Bench=Rear.Beside(V(348,0,0),Circle*.5);
        Moon(Screen,Rear,V(372,0,196),112);
        Moon(Screen,Bench,V(0,0,200),92);
        Purfling(Screen,Rear,372,-142,142,26,330);
        // Records in crates along the bench, sorted by nobody.
        Slab(Screen,Rear.Beside(V(261.6,0,0),Circle*.5),-152,152,86.4,50,55,HoneyPale);
        static const Paint* const Sleeves[]={&CoralDeep,&Indigo,&HoneyPale,&Velvet,&MintGlow,&Ivory,&PlumWood};
        for(int Crate:{0,1})
        {
            for(double X:{290.,330.})Trim(Screen,Rear,V(X-2,Way(Crate)*52.,54),V(X+2,Way(Crate)*140.,76),RoseWood);
            for(int J=0;J<11;++J)
            {
                const double T=Way(Crate)*(57.+7.8*J),Tall=30.+3.*((5*J+Crate)%4);
                Trim(Screen,Rear,V(293,T-2,54),V(327,T+2,54.+Tall),*Sleeves[(3*J+Crate)%UE_ARRAY_COUNT(Sleeves)]);
            }
        }

        // Reeds with lit heads fill the planters at both ends of the terrace.
        for(int K:{0,1})
        {
            const FBay Hall=HallBay(K,LoftZ);
            Inlay(OuterRail[K],FBay(Hall.At(V(1148,-Hand(K)*276.,56.4)),Hall.Turn*FQuat(V::RightVector,-Circle*.25)),0,-39,39,-27,27,StoneInk);
            for(int J=0;J<7;++J)
            {
                const double Reach=52.+17.*((J*3)%5),Out=9.*sin(J*2.1);
                const V Root=Hall.At(V(1148.+13.*cos(J*2.4),-Hand(K)*(246.+10.*J),54));
                const V Tip=Root+Hall.Turn.RotateVector(V(Out,9.*cos(J*1.3),Reach));
                Tube(OuterRail[K],Root,Tip,1.8,StoneDusk,6);
                const Paint& Lit=J%3?MintGlow:CoralPale;
                Spun(OuterRail[K],Tip,8,{{-11.,0.,Tinted(Lit,.6f)},{-4.,3.9,Lit},{4.,3.7,Lit},{11.,0.,Lit}},true);
            }
        }
    }

    // ---- The jazz garden ------------------------------------------------
    // It grows along the foot of the back walls and round the posts and plinths, where the marsh
    // keeps the stone wet. Nothing in it blocks anybody, and it all ends below the keyboards'
    // height, so a standing aim clears it. Each bed belongs to whatever it leans on.
    //
    // One round stone, sunk a little. Size is half its length, half its width and its height.
    void Cobble(int Id,V At,V Size,double Yaw,Paint Tone)
    {
        if(!Ornate)return;
        constexpr int Sides=8;
        static constexpr double Out[]={.9,1.,.7},Up[]={-.3,.36,.86};
        auto& Mesh=Kit.Art(Id);
        const FBay F(At,Yaw);
        const FQuat World=Kit.Turn(F.Turn);
        const int First=Mesh.P.Num();
        for(int J=0;J<3;++J)for(int K=0;K<Sides;++K)
        {
            const double A=K*Circle/Sides,X=Out[J]*cos(A),Y=Out[J]*sin(A);
            const V Normal=V(X/Size.X,Y/Size.Y,FMath::Max(0.,Up[J])/Size.Z).GetSafeNormal();
            Mesh.Vertex(Kit.At(F.At(V(X*Size.X,Y*Size.Y,Up[J]*Size.Z))),World.RotateVector(Normal),J?Tone:Tinted(Tone,.6f));
            const int Row=First+J*Sides,Next=(K+1)%Sides;
            if(J==2)Mesh.Tri(Row+K,First+3*Sides,Row+Next);
            else
            {
                Mesh.Tri(Row+K,Row+Sides+Next,Row+Next);
                Mesh.Tri(Row+K,Row+Sides+K,Row+Sides+Next);
            }
        }
        Mesh.Vertex(Kit.At(F.At(Lift(Size.Z))),V::UpVector,Tone);
    }
    // A broad leaf with a fold down its middle, which arches over from Root to Tip. It has two
    // skins, so that it can be seen from below.
    void Frond(int Id,V Root,V Tip,double Wide,double Arch,Paint Low,Paint High)
    {
        const V Reach=Tip-Root,Aside=(Reach^V::UpVector).GetSafeNormal();
        for(double Side:{1.,-1.})
            Sheet(Id,4,2,V::UpVector*Side,[&](int J,int I)
            {
                static constexpr double Full[]={.14,.78,1.,.62,.03};
                const double T=.25*J,Span=Wide*Full[J];
                return Root+Reach*T+Aside*((I-1)*Span)+Lift(4.*Arch*T*(1.-T)-(I==1?.22*Span:0.)+.15*Side);
            },[&](int J,int I){return Tinted(Mixed(Low,High,.25*J),I==1?.8f:1.f);});
    }
    // A marsh lily with a trumpet for a flower and a little light down its throat. Look is the way
    // the bell opens, and the stem swings round into that from below.
    void Trumpet(int Id,V Root,V Bell,V Look,Paint Petal)
    {
        const Paint Green(0x2f7a68,.58f),Throat=Mixed(Petal,AmberPane,.72),Edge=Mixed(Petal,Ivory,.6);
        const V Ahead=Look.GetSafeNormal(),Seat=Bell-Ahead*3.;
        const double Rise=(Bell.Z-Root.Z)*.6;
        Bough(Id,7,1.1,.8,Green,5,[&](double T)
        {
            const double W=1.-T;
            return Root*(W*W*W)+(Root+Lift(Rise))*(3.*W*W*T)+(Seat-Ahead*(.45*Rise))*(3.*W*T*T)+Seat*(T*T*T);
        });
        Spun(Id,Bell,FQuat::FindBetweenNormals(V::UpVector,Ahead),9,{{-3.6,.9,Green},{0.,2.2,Green},{3.,2.5,Mixed(Green,Petal,.5)},{9.,3.3,Petal},
            {13.6,6.,Petal},{16.,10.2,Edge},{16.6,11.4,Edge},{15.4,9.6,Petal},{11.6,4.6,Throat},{6.,1.6,Throat},{5.,0.,Candle}});
    }
    // A bulrush, whose head is the felt of a drumstick.
    void Rush(int Id,V Root,V Tip)
    {
        const Paint Stalk(0x5a9a80,.6f),Felt(0x9a5a44,.95f);
        Tube(Id,Root,Tip,.9,Stalk,5);
        Turnery(Id,Tip,Tip*2.-Root,7,{{-1.,.9,Stalk},{.6,2.7,Tinted(Felt,.7f)},{2.6,3.2,Felt},{10.6,3.2,Felt},{12.8,2.2,Tinted(Felt,1.2f)},{13.6,.7,Stalk},{19.,0.,Stalk}});
    }
    // A bed of all that. Place maps a share of the way along the bed, and a share of the way out
    // from what it leans on, onto the ground. Seed only varies it, and draws nothing at random.
    void MarshBed(int Id,int Stones,int Seed,TFunctionRef<V(double,double)> Place)
    {
        if(!Ornate)return;
        const Paint Soil(0x2b2350,.32f),Deep(0x236058,.55f),Fresh(0x62b79a,.5f);
        auto Wave=[&](int K,double Rate){return sin(K*Rate+1.9*Seed);};
        auto Away=[&](double A){return (Place(A,1.)-Place(A,0.)).GetSafeNormal();};
        Sheet(Id,1,2*Stones,V::UpVector,[&](int J,int I){return Place(.5*I/Stones,double(J))+Lift(2.3);},
            [&](int J,int){return J?Soil:Tinted(Soil,.6f);});
        for(int K=0;K<=Stones;++K)
        {
            const double A=double(K)/Stones,Grow=.5+.5*Wave(K,2.7);
            const V Out=Away(A);
            Paint Wet=Mixed(StoneInk,StoneDusk,.6+.25*Wave(K,1.3));
            Wet.Rough=.22f;
            Cobble(Id,Place(A,1.)+Lift(1.),V(9.+4.4*Grow,7.+2.4*Grow,6.4+4.4*Grow),atan2(Out.Y,Out.X)+Circle*.25+.5*Wave(K,1.7),Wet);
        }
        const int Leaves=Stones+3;
        for(int K=0;K<Leaves;++K)
        {
            const double A=(K+.5)/Leaves;
            const V Root=Place(A,.4)+Lift(1.6),Lean=FQuat(V::UpVector,.95*Wave(K,2.3)).RotateVector(Away(A));
            Frond(Id,Root,Root+Lean*(24.+8.*Wave(K,1.3))+Lift(12.+4.5*Wave(K,3.1)),5.6+1.6*Wave(K,.9),13.+4.*Wave(K,2.1),Deep,Fresh);
        }
        for(int K=0;K<2;++K)
        {
            const double A=.27+.46*K+.04*Wave(K,2.2);
            const V Root=Place(A,.25)+Lift(1.),Lean=FQuat(V::UpVector,.5-K).RotateVector(Away(A));
            Trumpet(Id,Root,Root+Lean*15.+Lift(50.+11.*Wave(K,1.6)),Lean+Lift(.5),(K+Seed)%2?CoralPale:Ivory);
        }
        for(int K=0;K<3;++K)
        {
            const double A=.12+.38*K+.03*Wave(K,1.4);
            const V Root=Place(A,.16);
            Rush(Id,Root,Root+Away(A)*(3.+3.*Wave(K,2.6))+Lift(62.+10.*Wave(K,1.1)));
        }
    }
    // Such a bed against a wall. T is its middle and Long half its length.
    void WallBed(int Id,const FBay& F,double X,double T,double Long,double Deep,int Seed)
    {
        MarshBed(Id,FMath::RoundToInt32(Long/11.),Seed,[&](double A,double D)
        {
            return F.At(V(X+D*Deep*(.3+.7*sin(A*Circle*.5)),T+Long*(2.*A-1.),0));
        });
    }
    // And round the foot of something, on the side that looks away from the dance floor.
    void RingBed(int Id,V Foot,double R0,double R1,double Half,int Seed)
    {
        const double Middle=atan2(Foot.Y-Focus.Y,Foot.X-Focus.X);
        MarshBed(Id,FMath::RoundToInt32(2.*Half*R1/24.),Seed,[&](double A,double D)
        {
            const double Bearing=Middle+Half*(2.*A-1.),R=FMath::Lerp(R0,R1,D);
            return Foot+V(R*cos(Bearing),R*sin(Bearing),0);
        });
    }

    // ---- The stage ------------------------------------------------------
    // Seven footlights stand along its front, one to every third key, and all of their light is
    // paint. This is how much of it reaches a place: it fans out behind each hood and fades with
    // the distance.
    static constexpr int Footlights=7;
    static double FootlightAt(int K){return (K-.5*(Footlights-1))*.27377;}
    static double Footglow(double R,double Angle)
    {
        const double Behind=FMath::Max(0.,R-StageFront);
        double Sum=0.;
        for(int K=0;K<Footlights;++K)
        {
            const double Aside=(Angle-FootlightAt(K))*R/(8.+.3*Behind);
            Sum+=exp(-Aside*Aside);
        }
        return FMath::Min(1.,Sum)*exp(-FMath::Square(Behind/92.));
    }
    // A foot sinks 4 cm into the boards at most and 5 into a sharp. Only the bosses at the horns
    // and the hoods of the lamps stand higher, and the hoods end under 12.
    void StageArt(int Id)
    {
        if(!Ornate)return;
        const FBay Deck=Radial(StageAxis);
        auto Polar=[&](double R,double A,double Z){return Deck.At(V(R*cos(A),R*sin(A),Z));};
        // Dark bearers show in the gaps between the boards and at both ends of the keys.
        Sheet(Id,1,44,V::UpVector,[&](int J,int I)
        {
            const double A=StageHorn*(I/22.-1.);
            return Polar(J?FMath::Max(240.,StageBack(A,3.)):239.,A,2.7);
        },[](int,int){return Tinted(PlumWood,.55f);});

        // The boards run across the stage, so they lie lengthwise for whoever comes up the path and
        // never crowd into hairlines there. Five courses end at the keys on either side of them,
        // and the rest go right through in two or three lengths. Their edges are worn round, they
        // are palest by the microphone, and they catch the lamps in front.
        constexpr double Lip=286.5,Round=StageRound-3.5;
        const V Mark(290,-118,0);
        auto Chorus=[](double R,double Off){return FMath::Sqrt(FMath::Max(0.,R*R-Off*Off));};
        auto Board=[&](double Near,double Wide,double From,double To,int Side,int Grain)
        {
            const double Middle=Near+.5*Wide,Half=Chorus(Round,Middle-StageShift);
            const double Long=(To-From)*(Side?Half-Chorus(Lip,Middle):2.*Half);
            const int Rows=FMath::Max(1,FMath::CeilToInt32(Long/(Middle<390.?20.:72.)));
            const Paint Coat=Mixed(Tinted(HoneyDeck,float(.84+.05*((3*Grain)%5))),RoseWood,.11*(Grain%4));
            auto Spot=[&](int J,int I)
            {
                const double Out=Middle+(I-1)*(.5*Wide-.45),Far=Chorus(Round,Out-StageShift);
                const double A=Side?Side*Chorus(Lip,Out):-Far,B=Side?Side*Far:Far;
                return V(Out,FMath::Lerp(A,B,FMath::Lerp(From,To,double(J)/Rows)),I==1?3.6:3.3);
            };
            Sheet(Id,Rows,2,V::UpVector,[&](int J,int I){return Deck.At(Spot(J,I));},[&](int J,int I)
            {
                const V Here=Spot(J,I);
                const double Worn=exp(-(Here-Mark).SizeSquared2D()/4900.),Lit=Footglow(Here.Size2D(),atan2(Here.Y,Here.X));
                return Mixed(Mixed(I==1?Coat:Tinted(Coat,.82f),HoneyPale,.6*Worn),Candle,.4*Lit);
            });
        };
        constexpr int Short=5,Through=18;
        constexpr double Start=162.,Cut=(Lip-Start)/Short,Course=(StageShift+Round-Lip)/Through;
        for(int K=0;K<Short;++K)for(int Side:{-1,1})Board(Start+K*Cut,Cut,0.,1.,Side,2*K+Side+1);
        for(int K=0;K<Through;++K)
        {
            // The last few courses are short enough for two lengths.
            const int Lengths=K<14?3:2;
            for(int J=0;J<Lengths;++J)
            {
                auto Joint=[&](int End){return End==0?0.:End==Lengths?1.:(End+.16*sin(K*2.4+End))/Lengths;};
                Board(Lip+K*Course,Course,Joint(J)+(J?.0012:0.),Joint(J+1)-(J+1<Lengths?.0012:0.),0,5*K+2*J+3);
            }
        }

        // The front is a keyboard, laid for whoever dances up to it: three octaves of keys with a
        // round lip, and the sharps on their far ends in twos and threes.
        constexpr int Keys=21;
        constexpr double Reach=.9582,Pitch=2.*Reach/Keys;
        for(int K=0;K<Keys;++K)
        {
            static constexpr double Along[]={242.2,245.,262.,283.4},Dip[]={.5,0.,0.,.1};
            static constexpr double Share[]={-.5,-.41,0.,.41,.5},Roll[]={.5,.05,0.,.05,.5};
            const double Middle=(K+.5)*Pitch-Reach;
            const Paint Coat=Mixed(Ivory,HoneyPale,.08+.07*sin(K*1.36));
            auto Bearing=[&](int J,int I){return Middle+Share[I]*(Pitch-1.3/Along[J]);};
            Sheet(Id,3,4,V::UpVector,[&](int J,int I){return Polar(Along[J],Bearing(J,I),3.9-Dip[J]-Roll[I]);},
                [&](int J,int I){return Mixed(Tinted(Coat,I%4?1.f:.7f),Candle,.42*Footglow(Along[J],Bearing(J,I)));});
            const int Degree=K%7;
            if(K+1==Keys || Degree==2 || Degree==6)continue;
            Ebony(Id,Deck.Beside(V::ZeroVector,Middle+.5*Pitch),V(260,-7.2,2.2),V(283.6,7.2,5.));
        }

        // Brass keeps the edges: a nosing in front, a fillet behind the keys and a band round the
        // back. The first and the last meet at each horn, under a boss that hides the joint.
        constexpr double Arc=2.4841;
        Spun(Id,Focus,Deck.Turn,48,{{3.1,StageFront+5.6,BrassDeep},{4.5,StageFront+4.6,BrassPale},{4.6,StageFront+1.8,BrightGold},
            {3.,StageFront-.6,Brass},{.9,StageFront-1.6,BrassDeep}},-StageHorn,StageHorn);
        Spun(Id,Focus,Deck.Turn,40,{{3.,288.7,BrassDeep},{4.4,287.6,BrassPale},{4.4,285.2,BrassPale},{3.,284.1,BrassDeep}},-.962,.962);
        Spun(Id,Deck.At(V(StageShift,0,0)),Deck.Turn,60,{{.9,StageRound+1.6,BrassDeep},{3.,StageRound+.6,Brass},{4.6,StageRound-1.8,BrassPale},
            {4.5,StageRound-4.6,BrassPale},{3.1,StageRound-5.6,BrassDeep}},-Arc,Arc);
        for(double S:{-1.,1.})
        {
            const V Seat=Polar(237.9,S*StageHorn,0.);
            Spun(Id,Seat,14,{{.8,11.6,BrassDeep},{3.8,11.8,Brass},{5.4,9.8,BrassPale},{5.6,6.8,BrightGold},{5.1,6.2,NightBlue},{5.1,0.,Iris}});
            Glint(Id,FBay(Seat,Outward().Inverse()),V(5.2,0,0),4.4,5.6,1.1,Pearl);
        }
        // The ring of light in the paving runs on across the boards.
        Kit.Art(Id).Lathe(Kit.At(Focus),4.05,4.05,455.,449.,MintGlow,28,-.7732,.7732,Kit.Turn(Deck.Turn));

        for(int K=0;K<Footlights;++K)
        {
            // Each hood is half a scallop shell with its back to the dance floor. The lamp's own
            // seat is brightest at the glass.
            const double A=FootlightAt(K);
            const FBay Hood(Polar(240.4,A,4.8),Deck.Turn*FQuat(V::UpVector,A));
            for(bool Inside:{false,true})
                Sheet(Id,3,10,Hood.Turn.GetAxisX()*(Inside?1.:-1.),[&](int J,int I)
                {
                    const double Bend=(I-5)*.36,Rise=.5*J,Size=(Inside?.92:1.)*(I%2?7.2:7.9);
                    return Hood.At(V(-Size*cos(Bend)*cos(Rise),Size*sin(Bend)*cos(Rise),.84*Size*sin(Rise)));
                },[&](int J,int I){return Inside?Mixed(Candle,Brass,.3*J):J?I%2?Brass:BrassPale:BrassDeep;});
            Spun(Id,Polar(240.4,A,0.),10,{{1.,9.8,BrassDeep},{3.6,9.6,Brass},{4.9,9.,BrassPale},{4.9,9.,BrassDeep},{5.,2.8,Mixed(BrassDeep,Candle,.6)},
                {5.,2.2,AmberPane},{7.2,3.2,Candle},{9.2,2.4,Candle},{10.2,0.,Pearl}});
        }

        // An oval rug lies under the drums.
        const V Rug(240,640,0);
        Sheet(Id,7,36,V::UpVector,[&](int J,int I)
        {
            static constexpr double Share[]={1.,.94,.94,.8,.8,.75,.75,.02},Up[]={3.8,4.3,4.3,4.5,4.5,4.5,4.5,4.6};
            const double A=I*Circle/36.;
            return Rug+V(128.*Share[J]*cos(A),52.*Share[J]*sin(A),Up[J]);
        },[](int J,int I){return J<2?Tinted(HoneyPale,I%2?.98f:.66f):J<4?Tinted(Velvet,.6f):J<6?HoneyPale:Velvet;});
    }
    // Rain that has stood in a hollow of the paving. It is dark and quite smooth, so it holds the
    // sky, and the stone round it is wet.
    void Puddle(int Id,V At,double Long,double Wide,double Yaw,int Seed)
    {
        const FBay F(At,Yaw);
        const Paint Water(0x3c3d7c,.05f,.04f),Brim(0x5a5088,.26f);
        Sheet(Id,3,18,V::UpVector,[&](int J,int I)
        {
            static constexpr double Share[]={1.,.9,.84,.03};
            const double A=I*Circle/18.,R=Share[J]*(1.+.16*sin(2.*A+Seed)+.1*sin(3.*A+1.7*Seed));
            return F.At(V(Long*R*cos(A),Wide*R*sin(A),2.1));
        },[&](int J,int){return J<2?Brim:Water;});
    }

    // ---- Paving and planting --------------------------------------------
    void Court()
    {
        // The panel exists on every machine. Only what is drawn on it can be
        // skipped, otherwise panel numbers would differ on a headless server.
        const int Id=Kit.Paving();
        if(!Ornate)return;
        FRandomStream Grain(70211);
        auto& Mesh=Kit.Art(Id);
        Turned(Id,Focus,.7,.7,1318,0,StoneInk,96);
        auto Indoors=[](double R,double A)
        {
            const double Off=FMath::RadiansToDegrees(FMath::Abs(A-Circle*.5));
            const double Bay=Off<15.?0.:Off<45.?30.:60.;
            return R>600. && Off<75. && R*cos(FMath::DegreesToRadians(Off-Bay))<(Bay>45.?1040.:1160.);
        };
        // Courses widen as they leave the dance floor, like rings of sound. The last
        // one is broken up so that the paving has no hard edge.
        static constexpr double Rings[]={172,236,304,376,452,532,616,704,796,892,992,1096,1204,1316,1400};
        constexpr int Courses=UE_ARRAY_COUNT(Rings)-1;
        for(int J=0;J<Courses;++J)
        {
            const double R0=Rings[J]+1.5,R1=Rings[J+1]-1.5,R=(R0+R1)*.5;
            const int Count=FMath::RoundToInt32(R*Circle/104.);
            const double Wide=Circle/Count;
            for(int K=0;K<Count;++K)
            {
                const double A=(K+.5*(J%2))*Wide,Mid=A+Wide*.5;
                const float Shade=Grain.FRandRange(.93f,1.05f);
                const bool Missing=Grain.FRand()<.36f && J==Courses-1;
                if(Missing || Indoors(R,Mid))continue;
                // Nobody sees a stone that lies wholly under the stage.
                if(OnStage(R0,A) && OnStage(R1,A) && OnStage(R1,Mid) && OnStage(R1,A+Wide))continue;
                // Paler stones lead from the path to the dance floor and the door. Wet ones are
                // darker, and they shine.
                const bool Aisle=FMath::Abs(R*sin(Mid))<84.;
                const double Wet=Damp(R,Mid)*(Aisle?.3:1.);
                Paint Tone=Tinted(Aisle?CourtCream:J%2?CourtRose:CourtMauve,Shade*float(1.-.3*Wet));
                Tone.Rough=float(FMath::Lerp(.88,.24,Wet));
                // Near the middle the rings are tight, so a stone there is bent once in the
                // middle to keep its joints even.
                const int Halves=J<8?2:1,First=Mesh.P.Num();
                for(int P=0;P<=Halves;++P)
                {
                    for(double Radius:{R0,R1})
                    {
                        const double Angle=FMath::Lerp(A+1.5/Radius,A+Wide-1.5/Radius,double(P)/Halves);
                        Mesh.Vertex(Kit.At(Focus+V(Radius*cos(Angle),Radius*sin(Angle),1.8)),V::UpVector,Tone);
                    }
                    if(!P)continue;
                    const int Here=First+2*P;
                    Mesh.Tri(Here-2,Here,Here-1);
                    Mesh.Tri(Here-1,Here,Here+1);
                }
            }
        }
        // Lit rings, whole inside the crescent and open towards the path.
        const double Open=FMath::DegreesToRadians(104.);
        for(double R:{452.,796.,1204.})
        {
            const double Half=R>600.?Open:Circle*.5;
            Mesh.Lathe(Kit.At(Focus),2.4,2.4,R+3.,R-3.,R>1000.?BrassPale:MintGlow,64,-Half,Half,Kit.Turn());
        }
        Turned(Id,Focus,2.2,2.2,170,0,Indigo,52);
        Turned(Id,Focus,2.8,2.8,162,155,MintGlow,52);
        const FBay Seal(Focus,Outward().Inverse());
        Crescent(Id,Seal,V(2.06,0,0),151.,1.52,56);
        Glint(Id,Seal,V(2.72,24,21),18.,28.,.8,Pearl);
        Glint(Id,Seal,V(2.72,64,-19),9.,14.,.8,MintGlow);
        Glint(Id,Seal,V(2.72,-29,57),6.,10.,.8,BrassPale);

        // Boards in the hall and the green room, and a chequered cafe floor.
        auto Course=[&](const FBay& F,double R0,double R1,int Parts,TFunctionRef<Paint(int)> Tone)
        {
            for(int J=0;J<Parts;++J)
            {
                const double A=(2.*J/Parts-1.)*Splay,B=(2.*(J+1)/Parts-1.)*Splay;
                Leaf(Id,F.At(V(R0,A*R0,2.4)),F.At(V(R1,A*R1,2.4)),F.At(V(R1,B*R1,2.4)),F.At(V(R0,B*R0,2.4)),Tone(J));
            }
        };
        for(double Bay:{150.,180.,210.,240.})for(int J=0;J<(Bay>220.?8:10);++J)
            Course(Radial(Bay),625.+55.*J,680.+55.*J,1,[&](int){return Tinted(J%2?HoneyPale:HoneyDeck,J%3?.96f:.88f);});
        for(int J=0;J<7;++J)
        {
            const double R0=625.+62.*J;
            Course(WingBay(1),R0,R0+62.,FMath::RoundToInt32(2.*Splay*R0/62.),[&](int K){return (J+K)%2?Ivory:Indigo;});
        }
        // Brass sills, and a rug between the green room's two doors.
        Inlay(Id,FBay(V(0,0,3),FQuat(V::RightVector,-Circle*.25)),0,-110,110,368,404,Brass);
        const V Rug=WingBay(0).At(V(850,34,0));
        Turned(Id,Rug,3.,3.,128,112,CoralPale,44);
        Turned(Id,Rug,3.,3.,112,0,Velvet,44);
        Turned(Id,Rug,3.5,3.5,70,62,HoneyPale,40);

        StageArt(Id);
        // How far from Focus and at how many degrees, and half the length and width. They keep off
        // the rings of light and the aisle.
        static constexpr double Hollows[][4]={{1000,64,58,30},{985,-38,50,27},{700,-14,44,20},{1262,150,48,20},{1262,210,42,22}};
        for(int J=0;J<int(UE_ARRAY_COUNT(Hollows));++J)
        {
            const double* Pool=Hollows[J];
            Puddle(Id,Radial(Pool[1]).At(V(Pool[0],0,0)),Pool[2],Pool[3],FMath::DegreesToRadians(Pool[1]+90.),J);
        }
    }

    // The island's own instanced flowers, on open ground beside the walls. They
    // have no collision, and every door, stair and walk is left clear.
    void Planting()
    {
        if(!Ornate)return;
        auto Plant=[&](const TCHAR* Species,V Spot,double Yaw,double Scale)
        {
            Kit.Site.Canopy.Add(FName(Species),Kit.At(Spot-Lift(3)),Yaw,Scale);
        };
        int Count=0;
        auto Clump=[&](V Spot)
        {
            const int J=Count++;
            Plant(J%3==0?TEXT("Fern"):J%3==1?TEXT("Cyclamen"):TEXT("Caltha"),Spot,J*2.4,.95+.17*(J%4));
            Plant(J%2?TEXT("Caltha"):TEXT("Butterbur"),Spot+V(29.*cos(J*1.7),29.*sin(J*1.7),0),J*1.3,.64+.12*(J%3));
        };
        for(double T:{-250.,-150.,150.,250.})Clump(Radial(180.).At(V(1246,T,0)));
        for(int K:{0,1})
        {
            for(double T:{-262.,-60.,60.,262.})Clump(HallBay(K).At(V(1248,T,0)));
            for(double T:{-116.,116.})Clump(HallBay(K).At(V(566,T,0)));
            Clump(V(K?948:936,Way(K)*(K?640.:648.),0));
        }
        for(double T:{-210.,-70.,70.,210.})Clump(WingBay(1).At(V(1128,T,0)));
        for(double T:{-108.,0.,108.})Clump(WingBay(0).At(V(566,T,0)));
    }

    // ---- Rooms and routes -----------------------------------------------
    // Five rooms, five chests, each against a wall and facing its room. The
    // walks end 136 cm in front of one. Between them they use all five doors on
    // the ground, both ways up and both side openings of the salon.
    void Sockets()
    {
        const FBay Hall=HallBay(1),Cafe=WingBay(1),Green=WingBay(0);
        const FBay Lounge=Octant(-45.,LoftZ),Terrace=WingBay(1,LoftZ);
        const double Half=Circle*.5;
        Kit.Chest(Hall.At(V(1110,-120,0)),Circle*150./360.+Half);
        Kit.Chest(Cafe.At(V(985,60,0)),Circle*120./360.+Half);
        Kit.Chest(Green.At(V(690,40,0)),Circle*240./360.);
        Kit.Chest(Lounge.At(V(288,0,0)),Circle*135./360.,SalonFront);
        // Stagger the balcony and cafe cases. Both can occupy the cafe
        // after a floor break without blocking the walk to either latch.
        Kit.Chest(Terrace.At(V(985,180,0)),Circle*120./360.+Half,Arm[1]);
        const V HallCase=Hall.At(V(974,-120,0)),CafeCase=Cafe.At(V(849,60,0)),GreenCase=Green.At(V(826,40,0));
        const V SalonCase=Lounge.At(V(152,0,0)),TerraceCase=Terrace.At(V(849,180,0));

        // From the path to each room on the ground, by its own way in.
        const V Path(1640,0,0),Inside(-470,0,0);
        Kit.Walk({Path,Inside,V(-540,200,0),HallCase});
        Kit.Walk({V(1300,760,0),V(400,868,0),TipOf(1).At(V(811,0,0)),CafeCase});
        Kit.Walk({V(-520,-1299,0),Green.At(V(1065,0,0)),GreenCase});
        // The hall also opens into both wings.
        Kit.Walk({Path,Inside,V(-500,160,0),V(-393,487,0),SeamOf(1).At(V(811,0,0)),CafeCase});
        Kit.Walk({Path,Inside,V(-500,-160,0),V(-393,-487,0),SeamOf(0).At(V(811,0,0)),GreenCase});
        // Up the organ stair, then across the salon or out to the terrace.
        const V Foot(-845,-290,0),Head(-845,190,LoftZ),Landing(-845,225,LoftZ),Well(-690,232,LoftZ);
        Kit.Walk({Path,Inside,V(-600,-200,0),V(-700,-345,0),V(-845,-340,0),Foot,Head,Landing,Well,SalonCase});
        Kit.Walk({Path,Inside,V(-600,-200,0),V(-700,-345,0),V(-845,-340,0),Foot,Head,Landing,Well,
            V(-670,300,LoftZ),V(-670,460,LoftZ),V(-520,480,LoftZ),TerraceCase});
        // Up the performance steps and in from the far side of the terrace.
        Kit.Walk({Path,V(1180,-600,0),V(960,-840,0),V(620,-840,0),V(130,-840,LoftZ),V(40,-840,LoftZ),V(-190,-727,LoftZ),
            V(-520,-480,LoftZ),V(-670,-460,LoftZ),V(-670,-300,LoftZ),SalonCase});
    }

    // Supports come before whatever stands on them. Every call down to Court
    // makes panels, so none of them may be skipped on any machine.
    void Raise()
    {
        GroundWalls();
        Floors();
        SalonWalls();
        Parapets();
        Flights();
        Roof();
        GreatHorn();
        Rigging();
        Piano();
        Sculptures();
        PathLamps();
        Bandstand();
        Bar();
        GreenRoom();
        SalonRoom();
        Tables();
        Court();

        Decks();
        Edges();
        Columns();
        RoofArt();
        DoorArt();
        HallArt();
        WingArt();
        OrganArt();
        SalonArt();
        Planting();

        Sockets();
    }
};
}

void Nocturne(FNightLandscape& Site,FVector Origin,double Yaw)
{
    NocturneArt::FNocturne(Site,Origin,Yaw).Raise();
}
}
