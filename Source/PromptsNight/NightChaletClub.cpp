#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// A small rescue station on the ski trail. The street and the footpath are at +X.
//
//   ground  dispatch hall   front door, and a side door under the lean-to
//           sled bay        door under the gallery, and a barn door on the +Y side
//   340     crew loft       over the hall, with doors to the gallery and to the deck
//           sun deck        over the bay, open to the sky, in the lee of the chimney
//
// Everyone climbs outdoors. The front stair turns back on itself at a half landing and
// comes up beside the gallery. The crew stair runs straight off the back of the deck.
//
// Outer walls and posts stand on the ground. They carry floors, floors carry the next
// walls, walls carry gables and roofs, and the beacon stands on the roof. The three
// editions share every wall, floor, stair, socket and walk. Boards, colours, gable
// ends, the dormer, the beacon and the mark on the roundel are what change.
//
// Panels, bodies, supports, sockets and walks never depend on whether this process can
// draw. Only ornament is skipped on a headless server.
namespace ShoalArt
{
void ChaletClub(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);

namespace ChaletClubArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Quarter=UE_DOUBLE_HALF_PI,Tau=UE_DOUBLE_TWO_PI;
// Finished upper floor, the depth of a floor, its underside, the half landing and the
// head of every door above its own floor.
constexpr double LoftZ=340.,SlabZ=24.,UnderZ=LoftZ-SlabZ,RestZ=170.,HeadZ=262.;
// Outside faces of the house and the bay, and the lines on which their floors part.
constexpr double AftX=-420.,ForeX=300.,HubX=-60.,WallT=24.;
constexpr double WestY=-560.,RidgeY=-230.,PartyY=100.,SplitY=450.,EastY=800.;
// The underside of the roof meets the outside of the walls at the plate.
constexpr double PlateZ=655.,Slant=42.*UE_DOUBLE_PI/180.,Steep=.9004040443,EaveY=375.;
constexpr double RidgeZ=PlateZ+(PartyY-RidgeY)*Steep,RoofT=30.;
constexpr double TailX=-465.,ProwX=540.,BayX=335.;
// The lean-to starts lower on the wall and is gentle enough to stand on.
constexpr double LeanZ=404.,LeanY=-880.,LeanRise=134./320.;
// Outer edge of the gallery, the two flights of the front stair and the crew stair.
constexpr double GalleryX=505.,LowX=612.,HighX=402.,FootY=330.,TurnY=620.,Broad=190.;
constexpr double CrewX=-987.,CrewY=540.,CrewWide=200.;

const Paint Snow(0xf6faff,.9f),Shade(0xc6d9f7,.88f),Ice(0xa5e6ff,.14f,.05f,.34f);
const Paint Slates[]={Paint(0x252b3d,.5f,.08f),Paint(0x2f3750,.52f,.08f),Paint(0x1d2233,.48f,.08f),Paint(0x394363,.54f,.08f)};
const Paint SlateEdge(0x151926,.6f),Granite(0x7f89ab,.88f),Gneiss(0x59618a,.9f),Quoin(0xb3bedb,.86f);
const Paint Ivory(0xfff4dd,.74f),Honey(0xd99a58,.76f),Cream(0xffe6bd,.84f),Walnut(0x47304a,.76f);
const Paint PlankA(0xc58a5a,.78f),PlankB(0xb67a4c,.78f),PlankC(0xd09a68,.78f);
const Paint Iron(0x343248,.42f,.56f),Brass(0xffc04e,.32f,.5f,.16f),Rope(0xf0d49a,.9f),Soot(0x221c2e,.92f);
const Paint Lit(0xffb851,.32f,.1f,.78f),Cold(0xa9ecff,.24f,.05f,.5f),Ember(0xff6a2c,.5f,0.f,2.f),Flame(0xffc04a,.5f,0.f,2.7f);

struct FCoat
{
    uint32 Boards[3];       // the cold blues, from pale to deep
    uint32 Deep,Red;        // frames and shutters, and the painted braces
    uint32 Cloth[2];
    uint32 Lamp,Beam;       // lanterns, and the beacon
};
constexpr FCoat Coats[]={
    {{0x74c3ef,0x57aee4,0x3f93cf},0x1f4f8c,0xe83a30,{0xffc13b,0xe83a30},0xffa03c,0xff4a34},
    {{0x5f9fe6,0x4486d6,0x316dbd},0x1c3a7c,0xf4582f,{0x43cfb6,0xffd45a},0xff8f3a,0xff7a2c},
    {{0x9fe0ea,0x7fcbdc,0x5fb0c8},0x1d5f7a,0xcf2c48,{0xff8d3d,0x7a63d8},0xffb04a,0xff3d5c}};

// How snow lies on the line it follows: rolled over an edge, heaped on open ground, or
// blown against a wall.
enum class ESnow : uint8 { Roll, Heap, Bank };
// One place on the outline of a turned piece: how far up its axle, how far out from it
// and its paint. The same place twice running leaves a sharp edge there. A Spare ring has
// every other corner only, for a place where nobody sees how round it is.
struct FTurn
{
    double Up,Out;
    Paint Tone;
    bool Spare=false;
};
// One place along a bent piece, and how thick it is there.
struct FKnot
{
    V At;
    double R;
};
static V Compass(double A){return V(cos(A),sin(A),0.);}
static Paint Tint(Paint Tone,double K)
{
    for(float* Each:{&Tone.Color.R,&Tone.Color.G,&Tone.Color.B})*Each*=float(K);
    return Tone;
}
static Paint Mix(Paint A,const Paint& B,double T)
{
    A.Color=FMath::Lerp(A.Color,B.Color,float(T));
    return A;
}
// A number from 0 to 1 that belongs to a place. It takes nothing from the stream, so
// everything that is laid later stays where it was.
static double Stray(V P,int Salt)
{
    return FMath::Frac(43758.5453*sin(.129898*P.X+.78233*P.Y+.37719*P.Z+1.618*Salt));
}

// An upright working plane. Away is out of it, Along runs level across it, Up is up.
struct FSide
{
    V Foot,Out,Run;
    FQuat Q;
    FSide(V Base,V Normal,V Level):Foot(Base),Out(Normal),Run(Level),
        Q(FRotationMatrix::MakeFromXZ(Normal,V::UpVector).ToQuat()){}
    FSide(V Base,double Angle):FSide(Base,V(cos(Angle),sin(Angle),0.),V(-sin(Angle),cos(Angle),0.)){}
    V operator()(double Away,double Along,double Up) const {return Foot+Out*Away+Run*Along+V(0.,0.,Up);}
};

// One slope of a roof. Run is measured down it from the top and Lift square to it. Hand
// is the side of the house that it falls towards.
struct FPitch
{
    double Y,Z,Cs,Sn;
    int S;
    FQuat Lie;
    FPitch(double TopY,double TopZ,double Angle,int Hand):Y(TopY),Z(TopZ),Cs(cos(Angle)),Sn(sin(Angle)),S(Hand),
        Lie(V::ForwardVector,-Hand*Angle){}
    V At(double X,double Run,double Lift) const {return V(X,Y+S*(Run*Cs+Lift*Sn),Z-Run*Sn+Lift*Cs);}
    V Out() const {return V(0.,S*Sn,Cs);}
    V Down() const {return V(0.,S*Cs,-Sn);}
};

struct FClub
{
    FNightBuild Kit;
    const int Look;
    const FCoat& Coat;
    const bool Ornate;
    FRandomStream Frost;    // ornament only
    const Paint Boards[3],Deep,Red,Cloth[2];
    // Weather sides of the building. Partition stands between the hall and the bay, and
    // faces the bay below and the deck above.
    const FSide Street,Rear,Trail,Lee,Partition;

    // Pairs run from the back of the house to the front, or from -Y to +Y. Floors come in
    // fours: back and front of the -Y half, then back and front of the +Y half.
    int ShopWall=0,Display=0,DoorPier=0,WestWall[2]={},RearWall[2]={},PartyWall[2]={},HallPost=0;
    int BayFront[2]={},BaySide[2]={},BayRear[2]={},BayPost=0;
    int Hearth=0,Stack=0,Pot=0;
    int LoftFloor[4]={},Deck[4]={},Posts[4]={},Gallery[3]={};
    int LoftFront[2]={},LoftWest[2]={},LoftRear[2]={},LoftParty[2]={},Gable[2]={};
    int Roof[2][3]={};
    int Landing=0,Corner=0;

    FClub(FNightLandscape& Site,V Origin,double Yaw,int Edition)
        :Kit(Site,Origin,Yaw),Look(((Edition%3)+3)%3),Coat(Coats[Look]),Ornate(FApp::CanEverRender()),Frost(40427+Look*977),
         Boards{Paint(Coat.Boards[0],.66f),Paint(Coat.Boards[1],.66f),Paint(Coat.Boards[2],.68f)},
         Deep(Coat.Deep,.6f),Red(Coat.Red,.52f),Cloth{Paint(Coat.Cloth[0],.86f),Paint(Coat.Cloth[1],.86f)},
         Street(V(ForeX,0,0),V(1,0,0),V(0,1,0)),Rear(V(AftX,0,0),V(-1,0,0),V(0,1,0)),
         Trail(V(0,WestY,0),V(0,-1,0),V(1,0,0)),Lee(V(0,EastY,0),V(0,1,0),V(1,0,0)),
         Partition(V(0,PartyY,0),V(0,1,0),V(1,0,0)){}

    static double Way(int K){return K?1.:-1.;}

    // Structure. These run the same on every host.
    int Add(Part Type,std::initializer_list<int> Below={},int Strength=0)
    {
        const int Id=Kit.Panel(Type,Strength);
        for(int Support:Below)Kit.RestOn(Id,Support);
        return Id;
    }
    // Any two opposite corners.
    void Mass(int Id,V Lo,V Hi,const Paint& Tone){Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);}
    void Body(int Id,V Lo,V Hi){Kit.Block(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs());}
    void Mass(int Id,const FSide& F,V Lo,V Hi,const Paint& Tone)
    {
        const V Mid=(Lo+Hi)*.5;
        Kit.Solid(Id,F(Mid.X,Mid.Y,Mid.Z),((Hi-Lo)*.5).GetAbs(),Tone,F.Q);
    }
    void Body(int Id,const FSide& F,V Lo,V Hi)
    {
        const V Mid=(Lo+Hi)*.5;
        Kit.Block(Id,F(Mid.X,Mid.Y,Mid.Z),((Hi-Lo)*.5).GetAbs(),F.Q);
    }

    // Ornament from here down.
    void Trim(int Id,V Lo,V Hi,const Paint& Tone)
    {
        if(Ornate)Kit.Box(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Trim(int Id,const FSide& F,V Lo,V Hi,const Paint& Tone,FQuat Lean=FQuat::Identity)
    {
        if(!Ornate)return;
        const V Mid=(Lo+Hi)*.5;
        Kit.Box(Id,F(Mid.X,Mid.Y,Mid.Z),((Hi-Lo)*.5).GetAbs(),Tone,F.Q*Lean);
    }
    // A squared timber between two points. Tall is measured along Up.
    void Spar(int Id,V From,V To,double Wide,double Tall,const Paint& Tone,V Up=V::UpVector)
    {
        if(!Ornate)return;
        const V Run=To-From;
        Kit.Box(Id,(From+To)*.5,V(Run.Size()*.5,Wide,Tall),Tone,FRotationMatrix::MakeFromXZ(Run,Up).ToQuat());
    }
    void Rod(int Id,V From,V To,double R,const Paint& Tone,int Sides=6)
    {
        if(Ornate)Kit.Rod(Id,From,To,R,Tone,Sides);
    }
    void Ball(int Id,V Heart,V Size,const Paint& Tone,int Steps=8)
    {
        if(Ornate)Kit.Art(Id).Globe(Kit.At(Heart),Size,Tone,Steps,Kit.Heading);
    }
    // One turned band about Axle.
    void Spun(int Id,V Foot,V Axle,double Lo,double Hi,double R0,double R1,const Paint& Tone,int Steps)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(Foot),Lo,Hi,R0,R1,Tone,Steps,0.,Tau,
            Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Axle)));
    }
    void Hoop(int Id,V Heart,V Axle,double R,double Gauge,const Paint& Tone,int Steps,int Cross=5)
    {
        if(Ornate)Kit.Art(Id).Hoop(Kit.At(Heart),R,Gauge,Tone,Steps,Cross,Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Axle)));
    }
    // A turned piece in one skin, built up from its foot. The light runs on round the axle
    // and along the outline too, except over an edge that is meant to be sharp. Phase is how
    // far round its first corner lies. With a Twist each ring has its corners halfway between
    // those of the last, so a small round thing shows twice as many from the side.
    void Turned(int Id,V Foot,V Axle,int Sides,std::initializer_list<FTurn> Outline,double Phase=0.,bool Twist=false)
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
        // Which corner of a ring stands at a side. A spare ring has one for every two sides, and a
        // point has one for them all.
        auto Stand=[Sides](int Round,int K){return K*Round/Sides%Round;};
        int Near=0,Held=1;
        for(int J=0;J<Count;++J)
        {
            const FTurn& Here=Step[J];
            const FVector2D Under=Facing(J-1),Lean=(Under+Facing(J)).GetSafeNormal();
            const bool Point=Here.Out<=0.,Sewn=J>0 && !Under.IsZero();
            const int Far=Mesh.P.Num(),Round=Point?1:Here.Spare?Sides/2:Sides;
            // The two halves of a sharp edge stay together.
            if(Twist && Sewn)Phase-=.5*Tau/Sides;
            for(int K=0;K<Round;++K)
            {
                const V D=Pose.RotateVector(Compass(K*Tau/Round+Phase));
                Mesh.Vertex(Base+D*Here.Out+Up*Here.Up,Point?Up*(Lean.Y<0.?-1.:1.):D*Lean.X+Up*Lean.Y,Here.Tone);
            }
            for(int K=0;Sewn && K<Sides;++K)
            {
                const int A=Near+Stand(Held,K),B=Near+Stand(Held,K+1),D=Far+Stand(Round,K),E=Far+Stand(Round,K+1);
                if(A!=B)Mesh.Tri(A,E,B);
                if(D!=E)Mesh.Tri(A,D,E);
            }
            Near=Far;
            Held=Round;
        }
    }
    // A bent piece. Line gives each knot in turn. One without thickness closes an end.
    template<class FLine>
    void Tube(int Id,int Steps,int Sides,FLine&& Line,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        V Ahead=(Line(1).At-Line(0).At).GetSafeNormal();
        V Across=(Ahead^(FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
        int Near=0;
        bool Shut=false;
        for(int J=0;J<=Steps;++J)
        {
            const FKnot Here=Line(J),Back=Line(FMath::Max(J-1,0)),Fore=Line(FMath::Min(J+1,Steps));
            const V Reach=Fore.At-Back.At,Onward=Reach.GetSafeNormal();
            Across=FQuat::FindBetweenNormals(Ahead,Onward).RotateVector(Across);
            Ahead=Onward;
            const V Beside=Ahead^Across;
            const double Swell=(Fore.R-Back.R)/FMath::Max(.01,Reach.Size());
            const bool Point=Here.R<=0.;
            const int Far=Mesh.P.Num();
            for(int K=0;K<(Point?1:Sides);++K)
            {
                const V Out=Across*cos(K*Tau/Sides)+Beside*sin(K*Tau/Sides);
                Mesh.Vertex(Kit.At(Here.At+Out*Here.R),Kit.Heading.RotateVector(Point?Ahead*(J?1.:-1.):(Out-Ahead*Swell).GetSafeNormal()),Tone);
            }
            for(int K=0;J && K<Sides;++K)
            {
                const int Next=(K+1)%Sides;
                if(!Shut)Mesh.Tri(Near+K,Point?Far:Far+Next,Near+Next);
                if(!Point)Mesh.Tri(Shut?Near:Near+K,Far+K,Far+Next);
            }
            Near=Far;
            Shut=Point;
        }
    }
    // A flat cut that faces Out, whichever way its corners are listed. It is filled from the
    // first corner, so that one has to see all the others.
    void Cut(int Id,TConstArrayView<V> Rim,V Out,const Paint& Tone)
    {
        if(!Ornate || Rim.Num()<3)return;
        V Area=V::ZeroVector;
        for(int I=2;I<Rim.Num();++I)Area+=(Rim[I-1]-Rim[0])^(Rim[I]-Rim[0]);
        const int Flip=(Area|Out)<0.?1:0;
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num();
        const V Normal=Kit.Heading.RotateVector(Out);
        for(const V& Spot:Rim)Mesh.Vertex(Kit.At(Spot),Normal,Tone);
        for(int I=2;I<Rim.Num();++I)Mesh.Tri(K,K+I-Flip,K+I-1+Flip);
    }
    void Patch(int Id,V P0,V P1,V P2,V P3,V Toward,const Paint& Tone)
    {
        if(!Ornate)return;
        const V Rim[]={P0,P1,P2,P3};
        const V Out=((P2-P0)^(P3-P1)).GetSafeNormal();
        Cut(Id,Rim,(Out|Toward)<0.?-Out:Out,Tone);
    }
    // Paint on an upright face, between two heights.
    void Coatwork(int Id,const FSide& F,double Away,double A0,double A1,double Lo,double Hi,const Paint& Tone)
    {
        Patch(Id,F(Away,A0,Lo),F(Away,A1,Lo),F(Away,A1,Hi),F(Away,A0,Hi),F.Out,Tone);
    }
    // Three corners, shut the way that their light says.
    static void Facet(Reef::FReefMesh& Mesh,int A,int B,int D)
    {
        const V Cross=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        const bool Wrong=(Cross|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))<0.;
        Mesh.Tri(A,Wrong?D:B,Wrong?B:D);
    }
    // Glass with a light behind it, deeper at its foot and paler at its head. The change is even
    // all the way up, so the fold across the pane never shows. Sense is -1 if it faces back.
    void Glow(int Id,const FSide& F,double Away,double A0,double A1,double Lo,double Hi,const Paint& Tone,double Sense=1.)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num();
        for(int J=0;J<4;++J)
            Mesh.Vertex(Kit.At(F(Away,J==1 || J==2?A1:A0,J>1?Hi:Lo)),Kit.Heading.RotateVector(F.Out*Sense),Tint(Tone,J>1?1.12:.86));
        Facet(Mesh,K,K+1,K+2);
        Facet(Mesh,K,K+2,K+3);
    }
    // A glazing bar. It is Wide to either side on the glass and half that in front, and round
    // between. Nobody sees its back or its ends.
    void Muntin(int Id,V From,V To,V Out,double Wide,double Proud,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Side=(Out^(To-From)).GetSafeNormal();
        const int K=Mesh.P.Num();
        for(const V& End:{From,To})for(int J=0;J<4;++J)
        {
            const bool Front=J==1 || J==2;
            const double S=J<2?-1.:1.;
            Mesh.Vertex(Kit.At(End+Side*(S*(Front?.5*Wide:Wide))+Out*(Front?Proud:0.)),Kit.Heading.RotateVector(Front?Out:Side*S),Tone);
        }
        for(int J=0;J<3;++J)
        {
            Facet(Mesh,K+J,K+J+1,K+J+5);
            Facet(Mesh,K+J,K+J+5,K+J+4);
        }
    }
    // A box with its edges and corners eased. A side keeps its own light, so it stays flat and
    // only the narrow arris between two of them turns. It has no more corners than a plain box.
    // With Grain the sides are pieces of their own, as the relief of stone wants them.
    void Eased(int Id,const FSide& F,V Lo,V Hi,double Ease,const Paint& Tone,bool Grain=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Mid=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs(),Core=Half-V(Ease);
        const V Ways[]={F.Out,F.Run,V::UpVector};
        const int First=Mesh.P.Num();
        // Corner K has a bit for each axis, and stands once on each of the three sides there.
        for(int K=0;K<8;++K)for(int Axis=0;Axis<3;++Axis)
        {
            const V Way(K&1?1.:-1.,K&2?1.:-1.,K&4?1.:-1.);
            V Spot=Mid+Way*Core;
            Spot[Axis]=Mid[Axis]+Way[Axis]*Half[Axis];
            Mesh.Vertex(Kit.At(F(Spot.X,Spot.Y,Spot.Z)),Kit.Heading.RotateVector(Ways[Axis]*Way[Axis]),Tone);
        }
        auto Mark=[First](int K,int Axis){return First+3*K+Axis;};
        auto Cell=[&Mesh](int A,int B,int D,int E)
        {
            Facet(Mesh,A,B,D);
            Facet(Mesh,A,D,E);
        };
        for(int Axis=0;Axis<3;++Axis)
        {
            // Four arrises run along each axis and join the sides of the other two.
            const int Next=(Axis+1)%3,Last=(Axis+2)%3,T=1<<Axis,U=1<<Next,W=1<<Last;
            for(int Edge:{0,U,W,U|W})Cell(Mark(Edge,Next),Mark(Edge|T,Next),Mark(Edge|T,Last),Mark(Edge,Last));
        }
        for(int K=0;K<8;++K)Facet(Mesh,Mark(K,0),Mark(K,1),Mark(K,2));
        for(int Axis=0;Axis<3;++Axis)for(int End:{0,1<<Axis})
        {
            const int U=1<<((Axis+1)%3),W=1<<((Axis+2)%3);
            int Rim[]={Mark(End,Axis),Mark(End|U,Axis),Mark(End|U|W,Axis),Mark(End|W,Axis)};
            if(Grain)for(int& Each:Rim)
            {
                const V Spot=Mesh.P[Each],Out=Mesh.N[Each];
                Each=Mesh.P.Num();
                Mesh.Vertex(Spot,Out,Tone);
            }
            Cell(Rim[0],Rim[1],Rim[2],Rim[3]);
        }
    }
    // The same, square to the house.
    void Eased(int Id,V Lo,V Hi,double Ease,const Paint& Tone,bool Grain=false)
    {
        Eased(Id,FSide(V::ZeroVector,0.),Lo,Hi,Ease,Tone,Grain);
    }
    // A squared timber with its four long edges planed off. It runs from the middle of one end to
    // the middle of the other, Wide to either side along Side and Tall to either side square to
    // that. A mark is how far along it is, and how much has come off every edge there. The sides
    // keep their own light, so they stay flat, and only the planed edge between two of them turns.
    // Ends is 1 if the first end shows, 2 if the last one does and 3 for both. With Grain the
    // sides are pieces of their own, and one end has to be there even if nobody sees it, because
    // the relief of painted timber asks for a neighbour that is square to it.
    void Timber(int Id,V From,V To,V Side,double Wide,double Tall,std::initializer_list<FVector2D> Marks,const Paint& Tone,int Ends=0,bool Grain=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Run=(To-From).GetSafeNormal(),Over=Run^Side;
        const V Ways[]={Side,Over,-Side,-Over};
        const double Reach[]={Wide,Tall,Wide,Tall};
        // The outline has two corners on each of its sides, counted round the run.
        auto Spot=[&](const FVector2D& Mark,int K)
        {
            const int Near=K/2,Next=(Near+1)%4;
            return From+Run*Mark.X+Ways[Near]*Reach[Near]+Ways[Next]*((K%2?1.:-1.)*(Reach[Next]-Mark.Y));
        };
        auto Put=[&](const FVector2D& Mark,int K)
        {
            Mesh.Vertex(Kit.At(Spot(Mark,K)),Kit.Heading.RotateVector(Ways[K/2]),Tone);
        };
        auto Sawn=[&](bool Last)
        {
            const FVector2D& Mark=Last?*(Marks.end()-1):*Marks.begin();
            V Rim[8];
            for(int K=0;K<8;++K)Rim[K]=Spot(Mark,K);
            Cut(Id,Rim,Run*(Last?1.:-1.),Tone);
        };
        // The list starts between two sides. Were it to start on one, the engraver would take the
        // timber for a lathe and lay the grain across it.
        const int First=Mesh.P.Num(),Rings=int(Marks.size());
        for(const FVector2D& Mark:Marks)for(int K=1;K<=8;++K)Put(Mark,K%8);
        for(int J=1;J<Rings;++J)for(int K=0;K<8;K+=Grain?2:1)
        {
            const int A=First+8*J-8+K,B=First+8*J-8+(K+1)%8;
            Mesh.Tri(A,B+8,B);
            Mesh.Tri(A,A+8,B+8);
        }
        for(int S=0;Grain && S<4;++S)
        {
            const int Base=Mesh.P.Num();
            for(const FVector2D& Mark:Marks)for(int E:{0,1})Put(Mark,2*S+E);
            for(int J=1;J<Rings;++J)
            {
                const int A=Base+2*J-2;
                Mesh.Tri(A,A+3,A+1);
                Mesh.Tri(A,A+2,A+3);
            }
            if(S==1 && Ends)Sawn(Ends!=1);
        }
        if(Ends && !Grain)Sawn(Ends!=1);
        if(Ends==3)Sawn(false);
    }
    // One that is planed alike from end to end.
    void Timber(int Id,V From,V To,V Side,double Wide,double Tall,double Planed,const Paint& Tone,int Ends=0,bool Grain=false)
    {
        Timber(Id,From,To,Side,Wide,Tall,{{0.,Planed},{(To-From).Size(),Planed}},Tone,Ends,Grain);
    }
    // A brace in the nook between a post and the beam that it carries. It is sawn to a hollow
    // curve below, so it is stout at both ends and slim between. Nook is where the face of the
    // one meets the underside of the other, and Along leads away from the post. It bears on the
    // beam as far out as Reach, and on the post as far down as Drop.
    void Knee(int Id,V Nook,V Along,double Reach,double Drop,double Half,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr int Steps=5;
        constexpr double Planed=2.4;
        auto& Mesh=Kit.Art(Id);
        const V Rise=V::UpVector,Side=Along^Rise,Back=(Rise*(.69*Reach)-Along*(.7*Drop)).GetSafeNormal();
        const int First=Mesh.P.Num();
        for(int J=0;J<=Steps;++J)
        {
            // It goes a little further than it has to, so both ends are let into the wood.
            const double T=FMath::Lerp(-.02,1.02,double(J)/Steps),Bow=.2*T*(1.-T),Bend=.2*(1.-2.*T);
            const V Low=Nook+Along*(Reach*T-Drop*Bow)+Rise*(Reach*Bow-Drop*(1.-T));
            const V High=Nook+Along*(.69*Reach*T)-Rise*(.7*Drop*(1.-T));
            const V Under=(Along*(Drop+Reach*Bend)-Rise*(Reach-Drop*Bend)).GetSafeNormal();
            // Round it from the back edge of one cheek: where, and which way it looks.
            const V Ring[][2]={{High+Side*Half,Side},{Low-Under*Planed+Side*Half,Side},{Low+Side*(Half-Planed),Under},{Low-Side*(Half-Planed),Under},
                {Low-Under*Planed-Side*Half,-Side},{High-Side*Half,-Side},{High-Side*Half,Back},{High+Side*Half,Back}};
            for(const auto& Each:Ring)Mesh.Vertex(Kit.At(Each[0]),Kit.Heading.RotateVector(Each[1]),Tone);
            for(int K=0;J && K<7;++K)
            {
                // The back has corners of its own, and nothing lies between them and the cheek.
                if(K==5)continue;
                const int A=First+8*J-8+K;
                Facet(Mesh,A,A+1,A+9);
                Facet(Mesh,A,A+9,A+8);
            }
        }
    }
    // A soft surface with shared normals through Shape(Row,Col). Toward leaves its middle.
    // Every edge that meets a point has the same say in where it faces, however short it is,
    // or a long slope would flatten the roll beside it.
    template<typename FShape,typename FTint>
    void Soft(int Id,int Rows,int Cols,V Toward,FShape&& Shape,FTint&& Tint)
    {
        if(!Ornate)return;
        TArray<V,TInlineAllocator<96>> Net;
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Cols;++I)Net.Add(Kit.At(Shape(J,I)));
        auto Node=[&](int J,int I){return Net[J*(Cols+1)+I];};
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
        const bool Flip=(Normal(Rows/2,Cols/2)|Kit.Heading.RotateVector(Toward))<0.;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Cols;++I)
        {
            Mesh.Vertex(Node(J,I),Normal(J,I)*(Flip?-1.:1.),Tint(J,I));
            if(J==Rows || I==Cols)continue;
            const int A=First+J*(Cols+1)+I,B=A+Cols+1,D=B+1,E=A+1;
            if(Flip){Mesh.Tri(A,B,D);Mesh.Tri(A,D,E);}
            else{Mesh.Tri(A,D,B);Mesh.Tri(A,E,D);}
        }
    }

    // Snow as it settles on a ledge, one helping on top of another. It runs out in a round
    // nose at both ends, and a short one does with fewer rows. A heap is steep at its ends,
    // so it covers the bodies inside it. A bank falls away along Up^(To-From), from whatever
    // stands behind its line.
    void Drift(int Id,V From,V To,double Wide,double High,int Tiers=1,ESnow Lie=ESnow::Roll)
    {
        if(!Ornate)return;
        // From one side to the other, as shares of the width and of the height. A roll hangs
        // over the edge a little and draws in again below it.
        static constexpr double Share[3][8][2]={
            {{-.7,-.14},{-1.,.42},{-.5,.96},{.44,1.},{1.,.48},{.72,-.14},{0.,0.},{0.,0.}},
            {{-1.08,-.1},{-.95,.3},{-.69,.85},{-.24,1.},{.22,1.},{.67,.86},{.95,.32},{1.1,-.1}},
            {{-1.02,.9},{-.4,1.},{.12,.72},{.62,.24},{1.2,-.12},{0.,0.},{0.,0.},{0.,0.}}};
        const V Aside=(V::UpVector^(To-From)).GetSafeNormal();
        const bool Sheer=Lie==ESnow::Heap;
        for(int Tier=0;Tier<Tiers;++Tier)
        {
            const double Keep=1.-.32*Tier,Slide=Tier?double(Frost.FRandRange(-.08f,.08f)):0.,Base=Tier*High*.74;
            double Swell[7];
            for(double& Each:Swell)Each=double(Frost.FRandRange(.84f,1.14f));

            const int Kind=Sheer && !Tier?1:Lie==ESnow::Bank?2:0,Cols=Kind==1?7:Kind?4:5;
            const auto& Section=Share[Kind];
            const double Long=(To-From).Size()*Keep,Half=Wide*(1.-.17*Tier),Nose=Sheer?.17:FMath::Min(.36,(1.5*Half+4.)/Long);
            double At[12],Full[12];
            int Rows=0;
            auto Row=[&](double T,double Body)
            {
                At[Rows]=T;
                Full[Rows++]=Body;
            };
            Row(0.,0.);
            if(Sheer && Long>=130.)Row(.18*Nose,.4);
            Row(Nose*(Sheer?.42:.3),Sheer?.76:.68);
            if(Sheer || Long>=130.)Row(Nose,.97);
            // A short roll is full only at its middle. In a longer one the middle may lie under
            // the next helping, and then it does without rows of its own.
            const int Lead=Rows;
            const int Mids=Long<130.?(Sheer?0:1):Tier+1<Tiers?0:Sheer?1:FMath::Clamp(int(Long/120.)-1,0,4);
            for(int K=1;K<=Mids;++K)Row(FMath::Lerp(Nose,1.-Nose,K/(Mids+1.)),1.);
            for(int K=Lead-1;K>=0;--K)Row(1.-At[K],Full[K]);
            auto Tall=[&](double T)
            {
                const double Leg=FMath::Clamp(6.*T,0.,5.999);
                const int N=int(Leg);
                return High*FMath::Lerp(Swell[N],Swell[N+1],Leg-N);
            };
            Soft(Id,Rows-1,Cols,V::UpVector,[&](int J,int I)
            {
                // The very tip is flat, so its points are spread evenly there. Folded back like
                // the roll they would leave no way for the light to fall.
                const double Body=Full[J],X=Half*FMath::Lerp(.504*(2.*I/Cols-1.),Section[I][0],Body);
                return FMath::Lerp(From,To,.5+Slide+(At[J]-.5)*Keep)+Aside*X
                    +V(0.,0.,Base+Tall(At[J])*Section[I][1]*Body-.1*High*(1.-Body));
            },[&](int J,int I){return Mix(Snow,Shade,FMath::Clamp((.6-Section[I][1]*Full[J])/.7,0.,1.));});
        }
    }
    // One icicle, white where it leaves the eave. A long one is waisted where the water ran
    // down it, and hangs a little out of true.
    void Icicle(int Id,V Root,double Long)
    {
        constexpr int Sides=5;
        auto& Mesh=Kit.Art(Id);
        const double R=2.4+Long*.07,Swing=Tau*Stray(Root,1);
        const V Sway=Compass(Swing)*(.05*Long);
        const bool Waisted=Long>30.;
        const int Tip=Mesh.P.Num(),Rings=Waisted?2:1;
        Mesh.Vertex(Kit.At(Root+Sway-V(0,0,Long)),V::DownVector,Ice);
        for(int J=0;J<Rings;++J)
        {
            // The lower ring first, if there are two, and then the root.
            const bool Low=Waisted && !J;
            const int Far=Tip+1+J*Sides;
            for(int K=0;K<Sides;++K)
            {
                const V D=Compass(Swing+K*Tau/Sides);
                Mesh.Vertex(Kit.At(Root+(Low?Sway*.4-V(0,0,.44*Long):V(0,0,2.))+D*(Low?.55*R:R)),
                    Kit.Heading.RotateVector((D-V(0,0,1.1*R/Long)).GetSafeNormal()),Low?Ice:Mix(Ice,Snow,.45));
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
            const double Long=Longest*double(Frost.FRandRange(.35f,1.f));
            const V Root=FMath::Lerp(From,To,(K+double(Frost.FRandRange(.2f,.8f)))/Count);
            Icicle(Id,Root,Long);
        }
    }
    // A cap of snow on the top of a post. Foot is the top of the post.
    void Cap(int Id,V Foot,double R,double Tall)
    {
        Turned(Id,Foot,V::UpVector,8,{{-.12*Tall,.8*R,Shade},{.3*Tall,R,Mix(Snow,Shade,.3)},{.78*Tall,.62*R,Snow},{Tall,0.,Snow}});
    }
    // A blanket of snow on a slope, round at every edge and corner.
    void Blanket(int Id,V Mid,V Half,FQuat Lie)
    {
        // One mirrored quarter of the rolled edge. The outer corner takes three
        // distinct steps around the lip, so its two tangents never coincide.
        static constexpr double Reach[3][3]={{.922,.9524,.96},{.8983,.959,1.},{.86,.86,.86}};
        static constexpr double Height[3][3]={{-1.,-.86,-1.},{-.86,-.28,.1},{-1.,.1,1.}};
        auto Edge=[](int K){return FMath::Min(K,5-K);};
        auto Out=[&](int A,int B){return (A<3?-1.:1.)*Reach[Edge(A)][Edge(B)];};
        auto Rise=[&](int J,int I){return Height[Edge(J)][Edge(I)];};
        Soft(Id,5,5,Lie.GetAxisZ(),[&](int J,int I)
        {
            return Mid+Lie.RotateVector(V(Out(J,I)*Half.X,Out(I,J)*Half.Y,Rise(J,I)*Half.Z));
        },[&](int J,int I){return Mix(Snow,Shade,.5-.5*Rise(J,I));});
    }
    // A pole in bands of red and ivory, open at the top. Every band has points of its own,
    // so the paint is cut clean.
    void Pole(int Id,V Foot,double R,double Band,int Bands,int Sides)
    {
        for(int K=0;K<Bands;++K)
            Turned(Id,Foot+V(0,0,K*Band),V::UpVector,Sides,{{0.,R,K%2?Ivory:Red},{Band,R,K%2?Ivory:Red}});
    }
    // A caged lamp under a red hood. Its ends are dark iron with a bright rolled rim, as on the
    // lanterns of the chalets. Its foot is Cord plus two and a half times R below the hook,
    // and the hook is always on the part that carries it.
    void Lamp(int Id,V Hook,double Cord,double R)
    {
        if(!Ornate)return;
        const V Heart=Hook-V(0,0,Cord+1.3*R),Rise=V::UpVector;
        // The small one on the desk does with fewer corners, and so does the one that hangs high up
        // under the ridge. There is always a corner halfway between two sides of the house, where
        // the ribs go. That leaves clear glass towards the street.
        const int Sides=R<10. || Cord>5.?16:24;
        constexpr double Phase=.5*Quarter;
        const Paint Coal(Coat.Lamp,.4f,0.f,1.5f),Wick(0xffd070,.4f,0.f,2.3f),Rim=Tint(Iron,1.6),Dark=Tint(Iron,.6);
        // The glass is one skin with a soft belly, and burns deepest at its foot. Its widest ring and
        // the two at its ends stand out against dark iron, so those have every corner. The marks are
        // how high it is, how wide and how hot.
        static constexpr double Glass[][3]={{-.9,.58,0.},{-.55,.765,.32},{-.08,.86,.8},{.36,.842,1.},{.79,.7,.85}};
        auto Blown=[&](int J){return FTurn{Glass[J][0]*R,Glass[J][1]*R,Mix(Coal,Wick,Glass[J][2]),J%2>0};};
        Turned(Id,Heart,Rise,Sides,{Blown(0),Blown(1),Blown(2),Blown(3),Blown(4)},Phase);
        // Four ribs run up it from the ring to the hood. Each is a bar with a round back. Both its
        // edges lie in the glass, so it still shows where it stands on the outline of the lamp.
        auto& Mesh=Kit.Art(Id);
        const Paint Worn=Tint(Iron,1.25);
        for(int K=0;K<4;++K)
        {
            const V D=Compass((K+.5)*Quarter),Side=Compass((K+1.5)*Quarter);
            const int First=Mesh.P.Num();
            for(int J=0;J<5;++J)
            {
                for(int S:{-1,0,1})
                    Mesh.Vertex(Kit.At(Heart+D*((Glass[J][1]+(S?-.03:.05))*R)+Side*(.065*R*S)+V(0,0,Glass[J][0]*R)),
                        Kit.Heading.RotateVector((D*(S?.5:1.)+Side*(.87*S)).GetSafeNormal()),S?Iron:Worn);
                if(!J)continue;
                for(int S:{0,1})
                {
                    const int A=First+3*J-3+S;
                    Mesh.Tri(A,A+4,A+1);
                    Mesh.Tri(A,A+3,A+4);
                }
            }
        }
        // The glass stands in an iron ring, and the floor inside that is glass as well, because a
        // lamp is mostly seen from below. An iron button holds the floor in the middle. The ring is
        // round wherever it borders on lit glass.
        Turned(Id,Heart,Rise,Sides,{{-1.1*R,0.,Mix(Coal,Wick,.6)},{-1.05*R,.5*R,Mix(Coal,Wick,.25),true}},Phase);
        Turned(Id,Heart,Rise,Sides,{{-1.06*R,.46*R,Dark},{-1.14*R,.55*R,Iron,true},{-.94*R,.72*R,Rim},{-.86*R,.6*R,Dark}},Phase);
        Turned(Id,Heart,Rise,6,{{-1.2*R,0.,Rim},{-1.16*R,.08*R,Rim},{-1.07*R,.13*R,Iron}});
        // The hood is dark below. It flares to its rim in one even curve, and an iron collar closes
        // it round the stem. People look up at both rims from close by, and those are the round ones.
        Turned(Id,Heart,Rise,Sides,{{.8*R,.64*R,Dark},{.72*R,1.1*R,Dark},{.77*R,1.16*R,Rim},{.77*R,1.16*R,Tint(Red,.86)},{.88*R,.84*R,Tint(Red,.94),true},
            {1.045*R,.52*R,Tint(Red,1.03),true},{1.26*R,.2*R,Tint(Red,1.12),true}},Phase);
        const double Neck=FMath::Min(Cord+1.3*R,1.31*R+5.);
        Turned(Id,Heart,Rise,8,{{1.17*R,.3*R,Dark},{1.31*R,.21*R,Rim},{Neck,1.5,Iron}},0.,true);
        if(Cord>5.)Turned(Id,Heart,Rise,5,{{Neck-.5,1.5,Iron},{Cord+1.3*R,1.5,Iron}});
        Kit.Kindle(Id,Kit.At(Heart),R,Coat.Lamp);
    }
    // The iron plate by which a lamp is fixed to the boards over it. Into is the way into them.
    void Rose(int Id,V Hook,V Into,double R)
    {
        Turned(Id,Hook,Into,12,{{-2.2,1.2,Tint(Iron,.6)},{-1.8,.4*R,Tint(Iron,1.6)},{.4,.46*R,Iron}});
    }
    // A lamp under level boards.
    void Pendant(int Id,V Hook,double Cord,double R)
    {
        Rose(Id,Hook,V::UpVector,R);
        Lamp(Id,Hook,Cord,R);
    }
    // A wrought arm like those on the chalets. It springs from below Root, bows over, and winds
    // up into a scroll that ends in a hammered bud. A lamp hangs from the dip before the scroll,
    // Reach away from Root and level with it.
    void Crook(int Id,V Root,V Out,double Reach)
    {
        // How far out in shares of the reach and in centimetres, how high, and how thick. No knot
        // bends it by much more than the next, so the scroll has no corners.
        static constexpr double Bend[][4]={{0,-3,-15,3},{0,1.3,-13.3,3},{.168,0,-10.3,2.9},{.357,0,-2.7,2.7},{.48,0,.25,2.6},{.631,0,1.75,2.5},{.791,0,1.5,2.4},
            {.948,0,.5,2.25},{1,3.1,-.1,2.15},{1,5.05,.5,2.1},{1,6.5,1.85,2.05},{1,7.25,3.55,1.95},{1,7.25,5.35,1.85},{1,6.55,6.9,1.75},{1,5.3,7.95,1.65},
            {1,3.85,8.35,1.55},{1,2.4,8.15,1.45},{1,1.25,7.45,1.35},{1,.55,6.35,1.4},{1,.4,5.2,1.75},{1,.7,4.15,1.4},{1,1.1,3.3,0}};
        constexpr int Last=UE_ARRAY_COUNT(Bend)-1;
        Tube(Id,Last,6,[&](int J){return FKnot{Root+Out*(Bend[J][0]*Reach+Bend[J][1])+V(0,0,Bend[J][2]),Bend[J][3]};},Iron);
        // A bead is forged on to it where the stem of the lamp goes in.
        Turned(Id,Root+Out*Reach+V(0,0,.3),(Out-V(0,0,.13)).GetSafeNormal(),8,{{-2.4,1.9,Iron},{0.,3.4,Tint(Iron,1.6)},{2.4,1.9,Iron}});
    }
    // A forged plate on a wall, half round at both ends, with a bolt in each of them.
    void Plaque(int Id,const FSide& F,double Along,double Up,double HalfW,double HalfH,double Proud)
    {
        if(!Ornate)return;
        constexpr int Sides=12;
        constexpr double Arris=1.4;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(int J=0;J<3;++J)for(int K=0;K<Sides;++K)
        {
            // Up the side in two rings, and a third one inside them that is the face. No corner
            // lies level with the middle, so both flanks of the plate are straight.
            const double A=(K+.5)*Tau/Sides,R=J<2?HalfW:HalfW-Arris;
            const double High=R*sin(A)+(sin(A)<0.?HalfW-HalfH:HalfH-HalfW);
            Mesh.Vertex(Kit.At(F(!J?0.:J<2?Proud-Arris:Proud,Along+R*cos(A),Up+High)),
                Kit.Heading.RotateVector(J<2?F.Run*cos(A)+V(0,0,sin(A)):F.Out),J?Iron:Tint(Iron,.6));
        }
        for(int J=0;J<2;++J)for(int K=0;K<Sides;++K)
        {
            const int A=First+J*Sides+K,B=First+J*Sides+(K+1)%Sides;
            Facet(Mesh,A,B,B+Sides);
            Facet(Mesh,A,B+Sides,A+Sides);
        }
        for(int K=2;K<Sides;++K)Facet(Mesh,First+2*Sides,First+2*Sides+K-1,First+2*Sides+K);
        for(double S:{-1.,1.})
            Turned(Id,F(Proud,Along,Up+S*(HalfH-3.)),F.Out,6,{{0.,1.5,Iron},{.9,1.1,Tint(Iron,1.6)},{1.2,0.,Tint(Iron,1.6)}});
    }
    // On such an arm, which leaves the boards through an iron plate.
    void Sconce(int Id,const FSide& F,double Along,double Up,double R)
    {
        const double Far=2.*R+3.;
        Crook(Id,F(0.,Along,Up+7.),F.Out,Far);
        Plaque(Id,F,Along,Up-3.,4.6,11.,5.2);
        Lamp(Id,F(Far,Along,Up+7.),3.,R);
    }
    // A small turned pull for a door or a drawer. Foot lies on the face of it.
    void Knob(int Id,V Foot,V Out,double R)
    {
        Turned(Id,Foot,Out,8,{{0.,.62*R,Tint(Brass,.7)},{.85*R,R,Brass},{1.75*R,0.,Tint(Brass,1.15)}});
    }
    // A block with soft edges on a flat place. It has eight shared corners and five faces,
    // and looks out along Right^Rise.
    void Pad(int Id,V Heart,V Right,V Rise,double HalfW,double HalfH,double Proud,double Arris,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Out=Right^Rise;
        const int K=Mesh.P.Num();
        for(int Ring:{0,1})for(int J=0;J<4;++J)
        {
            const double S=J==1 || J==2?1.:-1.,T=J>1?1.:-1.,In=Ring?Arris:0.;
            const V Normal=Ring?Out+Right*(S*.26)+Rise*(T*.26):Out*.4+Right*(S*.7)+Rise*(T*.7);
            Mesh.Vertex(Kit.At(Heart+Right*(S*(HalfW-In))+Rise*(T*(HalfH-In))+Out*(Ring?Proud:0.)),
                Kit.Heading.RotateVector(Normal.GetSafeNormal()),Tone);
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
    // Something stuffed or folded, on a flat place. Its sides swell a little and its top is
    // drawn in by Ease. It looks out along Right^Rise, like a pad, and nobody sees its back.
    void Cushion(int Id,V Heart,V Right,V Rise,FVector2D Half,double Proud,FVector2D Ease,const Paint& Tone)
    {
        if(!Ornate)return;
        // Three rings: how high, how much of Ease they are drawn in, how far they look out, and
        // their light.
        static constexpr double Ring[][4]={{0,.35,-.1,.74},{.55,0,.55,.97},{1,1,3.4,1.06}};
        auto& Mesh=Kit.Art(Id);
        const V Out=Right^Rise;
        const int First=Mesh.P.Num();
        for(int N=0;N<3;++N)for(int J=0;J<4;++J)
        {
            const double S=J==1 || J==2?1.:-1.,T=J>1?1.:-1.;
            const V Spot=Right*(S*(Half.X-Ring[N][1]*Ease.X))+Rise*(T*(Half.Y-Ring[N][1]*Ease.Y))+Out*(Ring[N][0]*Proud);
            Mesh.Vertex(Kit.At(Heart+Spot),Kit.Heading.RotateVector((Right*S+Rise*T+Out*Ring[N][2]).GetSafeNormal()),Tint(Tone,Ring[N][3]));
        }
        for(int N=0;N<2;++N)for(int J=0;J<4;++J)
        {
            const int A=First+4*N,Next=(J+1)%4;
            Mesh.Tri(A+J,A+4+Next,A+Next);
            Mesh.Tri(A+J,A+4+J,A+4+Next);
        }
        Mesh.Tri(First+8,First+10,First+9);
        Mesh.Tri(First+8,First+11,First+10);
    }
    // A thin board, bent along its length and rounded at its edges. Line is its middle at each
    // knot, Half is half its breadth there, and Level is the way across it. A knot without
    // breadth closes an end.
    template<class FLine,class FHalf,class FLevel,class FHue>
    void Blade(int Id,int Steps,double Thick,FLine&& Line,FHalf&& Half,FLevel&& Level,FHue&& Hue)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        int Near=0;
        bool Shut=false;
        for(int J=0;J<=Steps;++J)
        {
            const V Here=Line(J),Ahead=(Line(FMath::Min(J+1,Steps))-Line(FMath::Max(J-1,0))).GetSafeNormal();
            const V Across=Level(Ahead),Over=(Ahead^Across).GetSafeNormal();
            const V Out[]={Across,Over,-Across,-Over};
            const bool Point=Half(J)<=0.;
            const int Far=Mesh.P.Num();
            for(int K=0;K<(Point?1:4);++K)
                Mesh.Vertex(Kit.At(Point?Here:Here+Out[K]*(K%2?Thick:Half(J))),Kit.Heading.RotateVector(Point?Ahead*(J?1.:-1.):Out[K]),Hue(J));
            for(int K=0;J && K<4;++K)
            {
                const int Next=(K+1)%4;
                if(!Shut)Mesh.Tri(Near+K,Point?Far:Far+Next,Near+Next);
                if(!Point)Mesh.Tri(Shut?Near:Near+K,Far+K,Far+Next);
            }
            Near=Far;
            Shut=Point;
        }
    }
    // Two crossed braces in a bay, Gauge to either side of its diagonals. On boards each end is
    // cut to fit the corner it runs into, and the sides are rounded over to a flat face. Those
    // have no backs, because nobody can see them. An open bay is seen from behind too.
    void Saltire(int Id,const FSide& F,double A0,double A1,double Lo,double Hi,double Away,double Gauge,const Paint& Tone,bool Open=false)
    {
        if(!Ornate)return;
        const double Wide=A1-A0,Tall=Hi-Lo,Long=FMath::Sqrt(Wide*Wide+Tall*Tall);
        auto& Mesh=Kit.Art(Id);
        for(int K:{0,1})
        {
            if(Open)
            {
                Spar(Id,F(Away+.6*K,A0,K?Hi:Lo),F(Away+.6*K,A1,K?Lo:Hi),Gauge,2.2,Tone,F.Out);
                continue;
            }
            // The second one is the first upside down. Six corners go round each: a tip, the two
            // ends of one long side, the other tip and the two ends of the other side.
            const double Flip=K?-1.:1.;
            const V Lean=(F.Run*Wide+V(0,0,Flip*Tall))/Long,Beside=(F.Run*Tall-V(0,0,Flip*Wide))/Long;
            const V Ways[]={-Lean,Beside,Beside,Lean,-Beside,-Beside};
            const int First=Mesh.P.Num();
            for(int Ring:{0,1})
            {
                const double Half=Gauge-.8*Ring,U=Half*Long/Tall,W=Half*Long/Wide;
                const double Rim[][2]={{0.,0.},{U,0.},{Wide,Tall-W},{Wide,Tall},{Wide-U,Tall},{0.,W}};
                for(int J=0;J<6;++J)
                    Mesh.Vertex(Kit.At(F(Away+.6*K+(Ring?2.2:-2.6),A0+Rim[J][0],K?Hi-Rim[J][1]:Lo+Rim[J][1])),
                        Kit.Heading.RotateVector(Ring?F.Out:Ways[J]),Tone);
            }
            for(int J=0;J<6;++J)
            {
                const int Next=(J+1)%6;
                Facet(Mesh,First+J,First+Next,First+6+Next);
                Facet(Mesh,First+J,First+6+Next,First+6+J);
            }
            for(int J=2;J<6;++J)Facet(Mesh,First+6,First+5+J,First+6+J);
        }
    }
    // One ski. Front is the way its tip curls. It is broadest at the shovel, round at both
    // ends, and has a strap for the boot.
    void Ski(int Id,V Heel,V Tip,V Front,const Paint& Tone)
    {
        const V Run=(Tip-Heel).GetSafeNormal(),Side=(Front^Run).GetSafeNormal();
        const double Long=(Tip-Heel).Size();
        // Centimetres short of the tip, half the breadth there and how far it has curled.
        const double Mark[][3]={{Long,0.,0.},{Long-3.,3.9,0.},{26.,4.6,.3},{11.,4.1,2.8},{3.,2.6,6.4},{0.,0.,8.4}};
        constexpr int Last=UE_ARRAY_COUNT(Mark)-1;
        Blade(Id,Last,1.3,[&](int J){return Tip-Run*Mark[J][0]+Front*Mark[J][2];},[&](int J){return Mark[J][1];},
            [&](V){return Side;},[&](int){return Tone;});
        Pad(Id,FMath::Lerp(Heel,Tip,.44)+Front*.4,-Side,Run,4.7,4.6,2.8,1.4,Iron);
    }
    void Disc(int Id,V Heart,V Out,double R0,double R1,const Paint& Tone,int Steps){Spun(Id,Heart,Out,0.,0.,R0,R1,Tone,Steps);}

    // The mark of the station on a red roundel. Right cross Rise is the way it faces.
    void Badge(int Id,V Heart,V Right,V Rise,double R)
    {
        if(!Ornate)return;
        const V Out=Right^Rise;
        auto Spot=[&](double U,double W,double Proud){return Heart+Right*(U*R)+Rise*(W*R)+Out*Proud;};
        // The great one on the deck is walked over, so it is rounder than the signs.
        const int Steps=R>90.?44:24;
        Disc(Id,Heart,Out,R,R*.86,Ivory,Steps);
        Disc(Id,Heart,Out,R*.86,0.,Look==1?Deep:Red,Steps);
        if(Look==0)
        {
            // Two peaks, with the beacon lit on the higher one.
            const V Far[]={Spot(.36,.16,.8),Spot(.02,-.42,.8),Spot(.72,-.42,.8)};
            const V Near[]={Spot(-.12,.46,1.4),Spot(-.68,-.42,1.4),Spot(.38,-.42,1.4)};
            const V Cap[]={Spot(-.12,.46,2.),Spot(-.36,.08,2.),Spot(-.24,.17,2.),Spot(-.13,.04,2.),Spot(-.02,.18,2.),Spot(.1,.07,2.)};
            Cut(Id,Far,Out,Boards[0]);
            Cut(Id,Near,Out,Deep);
            Cut(Id,Cap,Out,Snow);
            Disc(Id,Spot(-.12,.62,1.4),Out,R*.12,0.,Brass,R>90.?20:10);
        }
        else if(Look==1)for(int K=0;K<6;++K)
        {
            // A snow crystal, six arms with a pair of barbs on each.
            const double A=K*Tau/6.+Quarter;
            auto Limb=[&](double From,double Turn,double Long,double Half,double Proud)
            {
                const V Root(cos(A)*From,sin(A)*From,0.),Along(cos(A+Turn),sin(A+Turn),0.),Side(-Along.Y,Along.X,0.);
                auto Tip=[&](double T,double S){const V P=Root+Along*T+Side*(S*Half);return Spot(P.X,P.Y,Proud);};
                Patch(Id,Tip(0.,-1.),Tip(Long,-1.),Tip(Long,1.),Tip(0.,1.),Out,Snow);
            };
            Limb(0.,0.,.74,.05,1.);
            for(double Turn:{-.95,.95})Limb(.4,Turn,.24,.042,1.4);
        }
        else
        {
            // Crossed skis under a low sun.
            Disc(Id,Spot(0.,.14,.8),Out,R*.3,0.,Brass,R>90.?32:16);
            for(double S:{-1.,1.})
            {
                const double Proud=S>0.?1.4:2.;
                Patch(Id,Spot(-S*.56,-.6,Proud),Spot(-S*.44,-.66,Proud),Spot(S*.5,.44,Proud),Spot(S*.38,.52,Proud),Out,Snow);
                Patch(Id,Spot(S*.38,.52,Proud),Spot(S*.5,.44,Proud),Spot(S*.5,.66,Proud),Spot(S*.44,.68,Proud),Out,Snow);
            }
        }
    }

    // Painted boards on the weather side of a wall. The edition picks how they are laid.
    void Clad(int Id,const FSide& F,double A0,double A1,double Lo,double Hi)
    {
        if(!Ornate)return;
        if(Look==1)
        {
            // Level boards, each one lapped over the next below.
            const int Rows=FMath::Max(1,FMath::RoundToInt32((Hi-Lo)/27.));
            const double Step=(Hi-Lo)/Rows;
            for(int K=0;K<Rows;++K)
            {
                const double Z=Lo+K*Step;
                Patch(Id,F(3.6,A0,Z),F(3.6,A1,Z),F(.8,A1,Z+Step),F(.8,A0,Z+Step),F.Out,Boards[K%2]);
                Patch(Id,F(0.,A0,Z),F(0.,A1,Z),F(3.6,A1,Z),F(3.6,A0,Z),-V::UpVector,Boards[2]);
            }
            return;
        }
        const int Count=FMath::Max(1,FMath::RoundToInt32((A1-A0)/(Look?26.:32.)));
        const double Step=(A1-A0)/Count;
        for(int K=0;K<Count;++K)
        {
            const double B0=A0+K*Step,B1=B0+Step;
            if(Look==0)
            {
                // Upright boards, with a batten over every joint.
                Coatwork(Id,F,.9,B0,B1,Lo,Hi,Boards[(2*K+K/3)%3]);
                if(!K)continue;
                Coatwork(Id,F,3.4,B0-2.8,B0+2.8,Lo,Hi,Boards[0]);
                for(double S:{-1.,1.})
                    Patch(Id,F(.6,B0+S*2.8,Lo),F(3.4,B0+S*2.8,Lo),F(3.4,B0+S*2.8,Hi),F(.6,B0+S*2.8,Hi),F.Run*S,Boards[2]);
                continue;
            }
            // Boards cut to a point. A tall wall has two courses, the upper over the lower.
            const int Courses=Hi-Lo>190.?2:1;
            for(int N=0;N<Courses;++N)
            {
                const double Away=1.2+1.8*N,Foot=Lo+N*((Hi-Lo)*.5-9.),Top=N+1<Courses?Lo+(Hi-Lo)*.5+2.:Hi;
                const V Rim[]={F(Away,B0,Foot+11.),F(Away,(B0+B1)*.5,Foot),F(Away,B1,Foot+11.),F(Away,B1,Top),F(Away,B0,Top)};
                Cut(Id,Rim,F.Out,Boards[N+1==Courses?K%2:1+K%2]);
            }
        }
    }
    // Warm boards on the side of a room. Sense is -1 behind the wall and 1 in front of it.
    void Line(int Id,const FSide& F,double Sense,double A0,double A1,double Lo,double Hi,double Floor)
    {
        if(!Ornate)return;
        const double Away=Sense<0.?-WallT-.8:.8,Dado=Floor+92.;
        auto Band=[&](double Z0,double Z1,const Paint& Tone)
        {
            Patch(Id,F(Away,A0,Z0),F(Away,A1,Z0),F(Away,A1,Z1),F(Away,A0,Z1),F.Out*Sense,Tone);
        };
        if(Lo<Dado)Band(Lo,FMath::Min(Dado,Hi),Honey);
        if(Hi>Dado)Band(FMath::Max(Dado,Lo),Hi,Cream);
        if(Lo<Dado && Hi>Dado)Trim(Id,F,V(Away,A0,Dado-5.),V(Away+Sense*3.,A1,Dado+4.),Walnut);
    }
    // A length of outside wall. It lies behind F and stands on a floor or in the ground.
    void Wall(int Id,const FSide& F,double A0,double A1,double Lo,double Hi,double Floor)
    {
        Mass(Id,F,V(-WallT,A0,Lo),V(0,A1,Hi),Boards[1]);
        Line(Id,F,-1.,A0,A1,FMath::Max(Lo,Floor),Hi,Floor);
        Clad(Id,F,A0,A1,Lo<0.?34.:Lo,Hi);
        if(Lo<0.)Trim(Id,F,V(-2,A0,-20),V(7,A1,34),Granite);
    }
    // A length of wall between two rooms.
    void Screen(int Id,const FSide& F,double A0,double A1,double Lo,double Hi)
    {
        Mass(Id,F,V(-WallT,A0,Lo),V(0,A1,Hi),Honey);
        for(double Sense:{-1.,1.})Line(Id,F,Sense,A0,A1,FMath::Max(Lo,0.),Hi,0.);
    }
    // Timbers around a way through. They line it and stand proud of both skins. Their edges are
    // planed off, and left almost square where one meets another.
    void Portal(int Id,const FSide& F,double A0,double A1,double Floor,const Paint& Tone)
    {
        const double Head=Floor+HeadZ,Long=A1-A0+38.;
        // The red is a gloss paint and lies smooth. The blue is matt, and shows the timber.
        const bool Grain=Tone.Rough>.55f;
        for(double Y:{A0-6.,A1+6.})
            Timber(Id,F(-9.5,Y,Floor),F(-9.5,Y,Head+1.),F.Run,7.,18.5,{{0.,2.4},{HeadZ-33.,2.4},{HeadZ-26.,.8},{HeadZ+1.,.8}},Tone,Grain?2:0,Grain);
        Timber(Id,F(-8.5,A0-19.,Head+7.5),F(-8.5,A1+19.,Head+7.5),V::UpVector,8.5,21.5,
            {{0.,.8},{24.,.8},{31.,2.4},{Long-31.,2.4},{Long-24.,.8},{Long,.8}},Tone,3,Grain);
    }
    // A lit window, framed on both sides of a solid wall. Leaf is the width of a shutter.
    void Window(int Id,const FSide& F,double Along,double Up,double Half,double High,double Leaf)
    {
        if(!Ornate)return;
        const double Foot=Up-High,Top=Up+High,Bar=Up+High*.24+2.;
        for(double S:{1.,-1.})
        {
            // The upright glazing bar stands a little in front of the level one.
            const double Face=S>0.?0.:-WallT;
            Glow(Id,F,Face+S*4.4,Along-Half,Along+Half,Foot,Top,Lit,S);
            Muntin(Id,F(Face+S*4.2,Along,Foot),F(Face+S*4.2,Along,Top),F.Out*S,2.,2.4,Ivory);
            Muntin(Id,F(Face+S*4.2,Along-Half,Bar),F(Face+S*4.2,Along+Half,Bar),F.Out*S,2.,1.8,Ivory);
        }
        // The frame is planed and the sill is eased out of doors, where the lamps shine along
        // the wall. Indoors both are plain.
        for(double E:{-1.,1.})
        {
            const double Jamb=Along+E*(Half+4.);
            Timber(Id,F(3,Jamb,Foot),F(3,Jamb,Top),F.Run,4.,5.,1.4,Deep,2,true);
            Trim(Id,F,V(2.-WallT,Along+E*Half,Foot),V(-WallT-8.,Along+E*(Half+8.),Top),Deep);
        }
        Timber(Id,F(3.2,Along-Half-8.,Top+4.),F(3.2,Along+Half+8.,Top+4.),V::UpVector,4.,5.2,1.4,Deep,3,true);
        Eased(Id,F,V(-2,Along-Half-13.,Foot-9.),V(13,Along+Half+13.,Foot),1.8,Ivory);
        Trim(Id,F,V(2.-WallT,Along-Half-8.,Top),V(-WallT-8.4,Along+Half+8.,Top+8.),Deep);
        Trim(Id,F,V(2.-WallT,Along-Half-13.,Foot-9.),V(-WallT-13.,Along+Half+13.,Foot),Ivory);
        Drift(Id,F(6,Along-Half-9.,Up-High),F(6,Along+Half+9.,Up-High),7,9);
        if(Leaf<=0.)return;
        for(double E:{-1.,1.})
        {
            const double Near=Along+E*(Half+10.),Mid=Near+E*Leaf*.5,Wide=Leaf*.29,Eye=Up+High*.42;
            Trim(Id,F,V(3,Near,Up-High-5.),V(8.5,Near+E*Leaf,Up+High+6.),Deep);
            Patch(Id,F(9.1,Mid-Wide,Eye),F(9.1,Mid,Eye-Wide*1.4),F(9.1,Mid+Wide,Eye),F(9.1,Mid,Eye+Wide*1.4),F.Out,Ivory);
            Coatwork(Id,F,9.1,Near+E*3.,Near+E*(Leaf-3.),Up-High*.62,Up-High*.62+7.,Red);
        }
    }
    // Planks on a finished floor, and the joists that show below it.
    void Planking(int Id,double X0,double X1,double Y0,double Y1,double Top,int Joists)
    {
        if(!Ornate)return;
        const Paint* Tones[]={&PlankA,&PlankB,&PlankC};
        const int Count=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/47.));
        const double Step=(Y1-Y0)/Count;
        for(int K=0;K<Count;++K)
            Patch(Id,V(X0,Y0+K*Step,Top+.8),V(X1,Y0+K*Step,Top+.8),V(X1,Y0+(K+1)*Step,Top+.8),V(X0,Y0+(K+1)*Step,Top+.8),
                V::UpVector,*Tones[(K*2+K/4)%3]);
        for(int K=0;K<Joists;++K)
        {
            const double X=FMath::Lerp(X0,X1,(K+.5)/Joists);
            Trim(Id,V(X-7.,Y0+8.,Top-SlabZ-15.),V(X+7.,Y1-8.,Top-SlabZ+1.),Walnut);
        }
    }
    // A breast-high wall of boards along the edge of a floor, braced in red on the weather
    // side. It hides a crouched body, and a standing player aims across it.
    void Parapet(int Id,V From,V To,V Out,int Tiers)
    {
        const double Long=(To-From).Size(),Half=Long*.5;
        const FSide F((From+To)*.5,Out,(To-From)/Long);
        Mass(Id,F,V(-6,-Half,0),V(6,Half,92),Boards[1]);
        if(!Ornate)return;
        Trim(Id,F,V(-8,-Half,0),V(8,Half,11),Deep);
        Trim(Id,F,V(-10,-Half,88),V(10,Half,97),Deep);
        const int Bays=FMath::Max(1,FMath::RoundToInt32(Long/112.));
        const double Step=Long/Bays;
        for(int K=0;K<Bays;++K)
        {
            const double A0=K*Step-Half,A1=A0+Step;
            Coatwork(Id,F,6.6,A0,A1,11,88,Boards[K%2?2:0]);
            Saltire(Id,F,A0+4.,A1-4.,11,88,7.6,4.4,Red);
            if(K)Trim(Id,F,V(-8,A0-4.,11),V(9.4,A0+4.,88),Ivory);
        }
        Drift(Id,F(0,-Half,97),F(0,Half,97),13,11,Tiers);
    }
    // An open rail up a flight, on the right hand (1) or the left (-1) of someone climbing.
    // Only the beam along the top is solid, so shots pass between the braces.
    void Handrail(int Id,V Low,double Yaw,double Run,double Rise,double Off,int Hand,int Bays)
    {
        const FQuat Level(V::UpVector,Yaw),Climb=Level*FQuat(V::RightVector,-atan2(Rise,Run));
        const V Ahead=Level.GetAxisX(),Aside=Level.GetAxisY()*double(Hand);
        auto Spot=[&](double T,double Up){return Low+Ahead*(Run*T)+Aside*Off+V(0,0,Rise*T+Up);};
        Kit.Solid(Id,Spot(.5,84.),V(FMath::Sqrt(Run*Run+Rise*Rise)*.5,5,8),Red,Climb);
        if(!Ornate)return;
        for(int K=0;K<=Bays;++K)
        {
            const bool Newel=K==0 || K==Bays;
            const double T=double(K)/Bays,Half=Newel?7.:4.5,Top=Newel?112.:78.;
            Kit.Box(Id,Spot(T,Top*.5-7.),V(Half,Half,Top*.5+7.),Newel?Deep:Red,Level);
            if(Newel)Cap(Id,Spot(T,Top),10.,11.);
            if(K==Bays)continue;
            const double Next=double(K+1)/Bays;
            Spar(Id,Spot(T,12),Spot(Next,74),3,2,Ivory,Aside);
            Spar(Id,Spot(T,74)+Aside*.6,Spot(Next,12)+Aside*.6,3,2,Ivory,Aside);
        }
        Drift(Id,Spot(.05,91),Spot(.95,91),8,9);
    }

    // A pale post where two outside walls meet.
    void Stile(int Id,double X,double Y,double Lo,double Hi)
    {
        const V Heart(X+(X>HubX?-4.:4.),Y+(Y>RidgeY?-4.:4.),0.);
        Eased(Id,Heart+V(-12.5,-12.5,Lo),Heart+V(12.5,12.5,Hi),2.4,Ivory);
    }
    // The dressing of a red post that stands out of doors: a stone below it, two pale bands at
    // the height of the chest, and edges planed off between those joints. The upper cut ends at
    // Stop, where a brace comes in, and the post ends at Top. The shaft goes on into the ground.
    void Shaft(int Id,V Foot,double Top,double Stop)
    {
        Timber(Id,Foot-V(0,0,30),Foot+V(0,0,Top),V::ForwardVector,12.,12.,{{0.,.9},{70.,.9},{77.,3.2},{134.,3.2},{141.,.9},
            {184.,.9},{191.,3.2},{Stop+23.,3.2},{Stop+30.,.9},{Top+30.,.9}},Red,2);
        Eased(Id,Foot+V(-17,-17,-4),Foot+V(17,17,30),3.,Gneiss,true);
        for(double Z:{118.,138.})Eased(Id,Foot+V(-13.5,-13.5,Z),Foot+V(13.5,13.5,Z+9.),1.6,Ivory);
    }
    int Pillar(double Y)
    {
        const int Id=Add(Part::Timber,{},220);
        const V Foot(HubX,Y,0);
        Mass(Id,Foot+V(-13,-13,-30),Foot+V(13,13,UnderZ),Red);
        Trim(Id,Foot+V(-17,-17,-4),Foot+V(17,17,26),Deep);
        for(double Z:{112.,132.})Trim(Id,Foot+V(-14.5,-14.5,Z),Foot+V(14.5,14.5,Z+9.),Ivory);
        for(const V& Arm:{V(1,0,0),V(-1,0,0),V(0,1,0),V(0,-1,0)})
            Spar(Id,Foot+Arm*11.+V(0,0,258),Foot+Arm*58.+V(0,0,310),6,6,Red);
        return Id;
    }

    // Every outside wall is a root, so a breach stays where it was made.
    void GroundFloor()
    {
        constexpr double Low=-30.,In=ForeX-WallT,Back=AftX+WallT;
        ShopWall=Add(Part::Timber);
        Wall(ShopWall,Street,WestY,-520.,Low,UnderZ,0.);
        Wall(ShopWall,Street,-240.,-195.,Low,UnderZ,0.);
        Mass(ShopWall,V(In,-520,Low),V(ForeX,-240,62),Deep);
        Mass(ShopWall,V(In,-520,250),V(ForeX,-240,UnderZ),Deep);
        Display=Add(Part::Glass,{ShopWall});
        Body(Display,V(246,-520,62),V(294,-240,250));
        DoorPier=Add(Part::Timber);
        Wall(DoorPier,Street,15.,120.,Low,UnderZ,0.);
        Wall(DoorPier,Street,-195.,15.,HeadZ,UnderZ,0.);
        BayFront[0]=Add(Part::Timber);
        Wall(BayFront[0],Street,320.,560.,Low,UnderZ,0.);
        Wall(BayFront[0],Street,120.,320.,HeadZ,UnderZ,0.);
        BayFront[1]=Add(Part::Timber);
        Wall(BayFront[1],Street,560.,EastY,Low,UnderZ,0.);

        WestWall[0]=Add(Part::Timber);
        Wall(WestWall[0],Trail,Back,-310.,Low,UnderZ,0.);
        Wall(WestWall[0],Trail,-310.,-110.,HeadZ,UnderZ,0.);
        WestWall[1]=Add(Part::Timber);
        Wall(WestWall[1],Trail,-110.,In,Low,UnderZ,0.);
        RearWall[0]=Add(Part::Timber);
        Wall(RearWall[0],Rear,WestY,RidgeY,Low,UnderZ,0.);
        RearWall[1]=Add(Part::Timber);
        Wall(RearWall[1],Rear,RidgeY,PartyY,Low,UnderZ,0.);
        PartyWall[0]=Add(Part::Timber);
        Screen(PartyWall[0],Partition,-250.,-20.,Low,UnderZ);
        PartyWall[1]=Add(Part::Timber);
        Screen(PartyWall[1],Partition,180.,In,Low,UnderZ);
        Screen(PartyWall[1],Partition,-20.,180.,HeadZ,UnderZ);
        HallPost=Pillar(RidgeY);

        BaySide[0]=Add(Part::Timber);
        Wall(BaySide[0],Lee,Back,-280.,Low,UnderZ,0.);
        Wall(BaySide[0],Lee,-280.,-40.,HeadZ,UnderZ,0.);
        BaySide[1]=Add(Part::Timber);
        Wall(BaySide[1],Lee,-40.,In,Low,UnderZ,0.);
        BayRear[0]=Add(Part::Timber);
        Wall(BayRear[0],Rear,PartyY,SplitY,Low,UnderZ,0.);
        BayRear[1]=Add(Part::Timber);
        Wall(BayRear[1],Rear,SplitY,EastY,Low,UnderZ,0.);
        BayPost=Pillar(SplitY);
        if(!Ornate)return;

        Portal(DoorPier,Street,-195.,15.,0.,Red);
        Portal(BayFront[0],Street,120.,320.,0.,Deep);
        Portal(WestWall[0],Trail,-310.,-110.,0.,Red);
        Portal(PartyWall[1],Partition,-20.,180.,0.,Deep);
        Portal(BaySide[0],Lee,-280.,-40.,0.,Red);
        Window(WestWall[1],Trail,96.,180.,52.,48.,30.);
        Window(RearWall[0],Rear,-408.,184.,48.,46.,28.);
        Window(RearWall[1],Rear,-100.,198.,46.,42.,26.);
        Window(BaySide[1],Lee,186.,180.,46.,48.,27.);
        Window(BayRear[0],Rear,342.,184.,42.,46.,0.);
        Window(BayRear[1],Rear,722.,184.,38.,46.,0.);
        Stile(ShopWall,ForeX,WestY,-20.,UnderZ);
        Stile(RearWall[0],AftX,WestY,-20.,UnderZ);
        Stile(BayFront[1],ForeX,EastY,-20.,UnderZ);
        Stile(BayRear[1],AftX,EastY,-20.,UnderZ);

        // The front door stands open against its pier, and the barn door has been run back.
        FrontDoor();
        Trim(BaySide[1],Lee,V(2,-40,284),V(9,104,291),Iron);
        Trim(BaySide[1],Lee,V(9,-18,6),V(14,96,288),Deep);
        for(double Z:{12.,140.,268.})Trim(BaySide[1],Lee,V(13,-14,Z),V(17,92,Z+11.),Ivory);
        Saltire(BaySide[1],Lee,-14.,92.,23.,140.,15.,5.,Red);
        Saltire(BaySide[1],Lee,-14.,92.,151.,268.,15.,5.,Red);
        Shopfront();
    }

    // The front door, swung right round on its hinges. Its frame holds four panes over a braced
    // panel, and all of that is set back a little in the frame.
    void FrontDoor()
    {
        const int Id=DoorPier;
        const FSide& F=Street;
        const V Rise=V::UpVector;
        Trim(Id,F,V(4,32,6),V(7.6,105,255),Deep);
        for(double A:{36.5,100.5})Timber(Id,F(7,A,5),F(7,A,256),F.Run,5.5,3.,.9,Deep,2,true);
        // How high the middle of each rail is, and half its height.
        static constexpr double Rails[][2]={{14.,9.},{142.,8.},{245.,11.}};
        for(const auto& Rail:Rails)Timber(Id,F(7,42,Rail[0]),F(7,95,Rail[0]),Rise,Rail[1],3.,.9,Deep,3,true);
        Glow(Id,F,7.9,42.,95.,150.,234.,Lit);
        Muntin(Id,F(7.7,68.5,150),F(7.7,68.5,234),F.Out,2.,1.9,Ivory);
        Muntin(Id,F(7.7,42,190),F(7.7,95,190),F.Out,2.,1.5,Ivory);
        Saltire(Id,F,41.5,95.5,22.5,134.5,7.,4.4,Red);
        // A brass knob on a round plate, on the side that swings.
        Turned(Id,F(10,100.5,122),F.Out,10,{{0.,4.4,Tint(Brass,.7)},{1.2,4.,Brass},{1.9,1.8,Tint(Brass,.7)},{4.8,4.5,Brass},{7.6,3.5,Tint(Brass,1.15)},{8.6,0.,Tint(Brass,1.15)}});
        for(double Up:{44.,212.})
        {
            // One leaf of a hinge is on the jamb and the other on the door. The pin stands between.
            Pad(Id,F(9,21.4,Up),F.Run,Rise,4.4,3.4,1.1,.8,Iron);
            Pad(Id,F(10,36.2,Up),F.Run,Rise,5.,3.4,1.1,.8,Iron);
            Turned(Id,F(9.2,28.3,Up),Rise,8,{{-6.2,0.,Tint(Iron,1.6)},{-5.2,2.2,Iron},{5.2,2.2,Iron},{6.2,0.,Tint(Iron,1.6)}});
        }
    }

    // A rescue helmet, with a white band rolled over its rim. It rests 6 cm below Heart.
    void Helmet(int Id,V Heart)
    {
        Turned(Id,Heart,V::UpVector,18,{{-6.,13.4,Walnut},{-5.,15.4,Ivory},{-1.6,17.2,Ivory},{1.4,16.6,Ivory},{2.,14.8,Ivory},{2.,14.8,Red},{8.6,12.4,Red},
            {13.8,7.4,Red},{15.6,0.,Red}});
    }

    // The station's shopfront. Everything that a party might need to borrow is in the case.
    void Shopfront()
    {
        const V Rise=V::UpVector;
        Trim(ShopWall,Street,V(-1,-520,-20),V(9,-240,12),Granite);
        for(int K=0;K<4;++K)
        {
            const double A=-520.+K*70.;
            Trim(ShopWall,Street,V(-1,A+5.,17),V(4,A+65.,55),Boards[0]);
            Trim(ShopWall,Street,V(3,A+14.,25),V(6.4,A+56.,47),Boards[2]);
        }
        // Two uprights and a head with planed edges case the window, over an eased sill.
        for(double A:{-520.,-240.})Timber(ShopWall,Street(-9.5,A,60),Street(-9.5,A,252),Street.Run,7.,18.5,2.,Boards[0],2,true);
        Timber(ShopWall,Street(-9,-528,254.5),Street(-9,-232,254.5),Rise,6.5,19.,2.,Boards[0],3,true);
        Eased(ShopWall,Street,V(-4,-531,55),V(16,-229,64),2.2,Ivory);
        Trim(ShopWall,Street,V(-1,-526,267),V(5,-234,312),Boards[2]);
        for(int K=0;K<5;++K)
        {
            const double A=-492.+K*56.;
            Patch(ShopWall,Street(5.7,A-15.,290),Street(5.7,A,276),Street(5.7,A+15.,290),Street(5.7,A,304),Street.Out,K%2?Red:Ivory);
        }
        Drift(ShopWall,Street(9,-526,64),Street(9,-234,64),9,12,2);

        Trim(Display,V(243,-520,62),V(249,-240,250),Walnut);
        Glow(Display,Street,249.6-ForeX,-514.,-246.,66.,247.,Cold);
        Trim(Display,V(246,-520,60),V(295,-240,66),Ivory);
        Trim(Display,V(246,-520,246),V(295,-240,251),Walnut);
        for(double Y:{-520.,-246.})Trim(Display,V(246,Y,62),V(295,Y+6.,250),Walnut);
        for(double Y:{-450.,-380.,-310.})Timber(Display,V(294.5,Y,61),V(294.5,Y,249),V::ForwardVector,3.5,2.5,1.2,Boards[0]);
        Timber(Display,V(294,-516,209.5),V(294,-244,209.5),Rise,2.5,3.,1.,Boards[0]);
        for(double Y:{-500.,-362.,-290.})
            Patch(Display,V(296,Y,120),V(296,Y+9.,120),V(296,Y+35.,196),V(296,Y+26.,196),Street.Out,Snow);
        // Helmet, rope, axes, and blankets with a lamp on them.
        Trim(Display,V(258,-501,66),V(286,-467,90),Honey);
        Helmet(Display,V(272,-484,95));
        for(int K=0;K<3;++K)Hoop(Display,V(262+K*6,-415,98),Street.Out,25.-K*2.,4.2,K==1?Cloth[0]:Rope,22,4);
        for(double S:{-1.,1.})
        {
            const V Heel(256+S*2.,-345-S*24.,70),Head(256+S*2.,-345+S*22.,182);
            Spar(Display,Heel,Head,2.4,2.4,PlankC,Street.Out);
            Spar(Display,Head-V(0,17,-4),Head+V(0,17,-7),3.4,2,Iron,Street.Out);
        }
        for(int K=0;K<3;++K)
            Cushion(Display,V(272,-276,66+K*13),V::ForwardVector,V::RightVector,FVector2D(16,24-K*2),12.8,FVector2D(2.4,2.4),K==1?Ivory:Cloth[K/2]);
        Turned(Display,V(272,-276,104.4),Rise,20,{{0.,7.,Tint(Iron,.6),true},{1.4,8.4,Tint(Iron,1.6)},{2.8,7.2,Tint(Iron,.6),true},{2.8,7.2,Tint(Lit,.8),true},{7.4,8.9,Lit},
            {13.,9.3,Lit},{20.,8.2,Lit,true},{20.,8.2,Tint(Iron,.6),true},{19.4,11.8,Tint(Iron,1.6)},{19.4,11.8,Red},{24.,6.6,Red,true},{29.,2.4,Red,true},{30.6,0.,Iron}});

        // The back of the case is the chart of the trails, for the crew in the hall.
        const V In=-Street.Out;
        Trim(Display,V(239,-478,96),V(243.6,-282,232),Ivory);
        Patch(Display,V(238.4,-470,104),V(238.4,-290,104),V(238.4,-290,224),V(238.4,-470,224),In,Cold);
        const double Peaks[][3]={{-436.,30.,82.},{-380.,46.,108.},{-326.,32.,74.}};
        for(int K=0;K<3;++K)
        {
            const double Y=Peaks[K][0],Half=Peaks[K][1],High=Peaks[K][2],X=237.8-K*.5;
            const V Slope[]={V(X,Y,104.+High),V(X,Y-Half,104),V(X,Y+Half,104)};
            const V Peak[]={V(X-.3,Y,104.+High),V(X-.3,Y-Half*.34,104.+High*.66),V(X-.3,Y,104.+High*.76),V(X-.3,Y+Half*.34,104.+High*.66)};
            Cut(Display,Slope,In,Boards[K%2+1]);
            Cut(Display,Peak,In,Snow);
        }
        for(int K=0;K<7;++K)
        {
            const double Y=-456.+K*24.,Z=126.+18.*sin(K*1.3);
            Patch(Display,V(235.8,Y,Z),V(235.8,Y+13.,Z+3.),V(235.8,Y+13.,Z+8.),V(235.8,Y,Z+5.),In,Red);
        }
    }

    // One tongue of a fire. It swells above its foot, leans to one side and then curls over to the
    // other at its tip. It is flatter from front to back, and its colour runs from Root up to Tip
    // without a step. Sway is how far the tip is carried along Side.
    void Tongue(int Id,V Foot,V Side,V Front,double High,double R,double Sway,const Paint& Root,const Paint& Tip)
    {
        if(!Ornate)return;
        // How high, how far over, how thick, and how far from the one colour to the other.
        static constexpr double Lick[][4]={{0.,0.,.5,0.},{.1,-.08,.84,.05},{.24,-.18,1.,.18},{.42,-.2,.86,.42},{.6,-.02,.6,.66},{.77,.3,.35,.85},{.91,.74,.15,.97},{1.,1.12,0.,1.}};
        constexpr int Sides=8,Last=UE_ARRAY_COUNT(Lick)-1;
        constexpr double Flat=.72;
        auto& Mesh=Kit.Art(Id);
        auto Heart=[&](int J){return Foot+Side*(Lick[J][1]*Sway)+V(0.,0.,Lick[J][0]*High);};
        const int First=Mesh.P.Num();
        for(int J=0;J<=Last;++J)
        {
            const int Back=FMath::Max(J-1,0),Fore=FMath::Min(J+1,Last);
            const V Reach=Heart(Fore)-Heart(Back),Ahead=Reach.GetSafeNormal(),Across=(Side-Ahead*(Side|Ahead)).GetSafeNormal();
            const double Thick=Lick[J][2]*R,Swell=(Lick[Fore][2]-Lick[Back][2])*R/Reach.Size();
            const Paint Tone=Mix(Root,Tip,Lick[J][3]);
            for(int K=0;K<(J<Last?Sides:1);++K)
            {
                const double A=K*Tau/Sides;
                const V Out=(Across*(cos(A)*Flat)+Front*sin(A)).GetSafeNormal();
                Mesh.Vertex(Kit.At(Heart(J)+Across*(cos(A)*Thick)+Front*(sin(A)*Thick*Flat)),
                    Kit.Heading.RotateVector(J<Last?(Out-Ahead*Swell).GetSafeNormal():Ahead),Tone);
            }
            // The last ring is a single corner.
            const int Below=First+(J-1)*Sides,Here=Below+Sides;
            for(int K=0;J && K<Sides;++K)
            {
                const int Next=(K+1)%Sides;
                Facet(Mesh,Below+K,Below+Next,J<Last?Here+Next:Here);
                if(J<Last)Facet(Mesh,Below+K,Here+Next,Here+K);
            }
        }
    }
    // A fire in the face of the chimney. F stands on the finished floor.
    void Fireplace(int Id,const FSide& F)
    {
        if(!Ornate)return;
        for(double S:{-1.,1.})Trim(Id,F,V(-2,S*48.,0),V(15,S*73.,122),Gneiss);
        Trim(Id,F,V(-2,-79,120),V(19,79,139),Quoin);
        Trim(Id,F,V(-2,-85,138),V(25,85,146),Walnut);
        Coatwork(Id,F,.8,-48.,48.,0.,120.,Soot);
        Trim(Id,F,V(1,-46,0),V(17,46,7),Gneiss);
        for(double S:{-1.,1.})Rod(Id,F(5,S*32.,14),F(13,-S*28.,22),6.,Walnut,9);
        // A heap of coals, some of them burnt out.
        Soft(Id,6,3,F.Out+V::UpVector,[&](int J,int I)
        {
            static constexpr double Lie[][2]={{15.,0.},{13.,5.},{8.,7.4},{1.,5.8}};
            return F(Lie[I][0],-31.+J*62./6.,6.8+(J%6?Lie[I][1]*(1.+.22*sin(2.3*J+1.9*I)):0.));
        },[&](int J,int I){return (I+J)%2?Mix(Soot,Ember,.5):Ember;});
        // Three tongues rise out of it and curl apart. They are a deep orange among the coals, and the
        // tall one is pale gold by the time it reaches its tip.
        const Paint Pale(0xffe39a,.5f,0.f,2.7f);
        Tongue(Id,F(10,0,11),F.Run,F.Out,66.,13.,13.,Mix(Flame,Ember,.6),Pale);
        Tongue(Id,F(10.5,-19,11),F.Run,F.Out,40.,10.,-9.,Ember,Flame);
        Tongue(Id,F(8.5,19,11),F.Run,F.Out,40.,10.,8.,Ember,Flame);
        Kit.Kindle(Id,Kit.At(F(34,0,44)),20.,0xff8a3a);
    }
    // Proud stones on the four faces of a pier.
    void Rubble(int Id,V Lo,V Hi,int Count)
    {
        if(!Ornate)return;
        for(int K=0;K<Count;++K)
        {
            const int Face=K%4;
            const double T=double(Frost.FRandRange(.16f,.84f)),Wide=double(Frost.FRandRange(13.f,22.f)),Tall=double(Frost.FRandRange(9.f,14.f));
            const double Z=FMath::Lerp(Lo.Z,Hi.Z,(K+.5)/Count);
            const V Heart=Face<2?V(Face?Hi.X:Lo.X,FMath::Lerp(Lo.Y,Hi.Y,T),Z):V(FMath::Lerp(Lo.X,Hi.X,T),Face==2?Lo.Y:Hi.Y,Z);
            // Its edges are struck off. The faces are cut one by one, so they keep their grain.
            const V Out=Face<2?V(Face?1.:-1.,0.,0.):V(0.,Face==2?-1.:1.,0.),Side=V::UpVector^Out;
            const Paint& Tone=K%3?Quoin:Gneiss;
            auto Spot=[&](double S,double Up,bool Front)
            {
                return Heart+Side*(S*(Front?Wide-2.8:Wide))+V(0.,0.,Up*(Front?Tall-2.8:Tall))+Out*(Front?3.4:-.4);
            };
            Patch(Id,Spot(-1.,-1.,true),Spot(1.,-1.,true),Spot(1.,1.,true),Spot(-1.,1.,true),Out,Tone);
            for(double S:{-1.,1.})
            {
                Patch(Id,Spot(S,-1.,false),Spot(S,1.,false),Spot(S,1.,true),Spot(S,-1.,true),Out+Side*S,Tone);
                Patch(Id,Spot(-1.,S,false),Spot(1.,S,false),Spot(1.,S,true),Spot(-1.,S,true),Out+V(0.,0.,S),Tone);
            }
        }
    }
    // One stack warms the hall, the bay, the loft wall and the deck. Break it at the foot
    // and all of it comes down.
    void Chimney()
    {
        Hearth=Add(Part::Masonry,{},430);
        Mass(Hearth,V(-402,40,-30),V(-250,230,UnderZ),Granite);
        Stack=Add(Part::Masonry,{Hearth},340);
        Mass(Stack,V(-398,102,UnderZ),V(-254,228,720),Granite);
        Pot=Add(Part::Masonry,{Stack});
        Mass(Pot,V(-392,108,720),V(-260,222,1064),Granite);
        if(!Ornate)return;

        const V Rise=V::UpVector;
        Fireplace(Hearth,FSide(V(-326,40,0),V(0,-1,0),V(1,0,0)));
        Fireplace(Stack,FSide(V(-326,228,LoftZ),V(0,1,0),V(1,0,0)));
        Rubble(Hearth,V(-402,40,150),V(-250,230,300),8);
        Rubble(Stack,V(-398,102,500),V(-254,228,700),10);
        Rubble(Pot,V(-392,108,744),V(-260,222,940),12);
        Trim(Stack,V(-405,95,712),V(-247,235,728),Quoin);
        Drift(Stack,V(-400,229,728),V(-252,229,728),9,13);
        Trim(Pot,V(-395,105,976),V(-257,225,1022),Red);
        for(double Z:{970.,1022.})Trim(Pot,V(-397,103,Z),V(-255,227,Z+7.),Ivory);
        Trim(Pot,V(-405,95,1064),V(-247,235,1082),Gneiss);
        Drift(Pot,V(-402,165,1082),V(-250,165,1082),66,24,2);
        for(double X:{-364.,-288.})
        {
            // A clay pot draws in towards its head, under a rolled collar of stone. Its mouth is open,
            // and black with soot.
            Turned(Pot,V(X,165,1082),Rise,16,{{0.,18.,Tint(Red,.8)},{26.,15.4,Red},{54.,14.,Tint(Red,.84)},{54.,14.,Tint(Gneiss,.7)},{57.4,17.4,Gneiss},{61.6,18.3,Gneiss},
                {64.6,16.2,Tint(Gneiss,1.12)},{63.,13.,Tint(Gneiss,.6)},{63.,13.,Soot},{48.,0.,Tint(Soot,.6)}});
        }
        // The roundel is as high as the ridge, clear of the roof from the street.
        Spun(Pot,V(-262,165,866),Street.Out,0.,8.,50.,48.,Iron,24);
        Badge(Pot,V(-254,165,866),V::RightVector,Rise,48.);
        Spun(Pot,V(-326,220,866),Lee.Out,0.,8.,50.,48.,Iron,24);
        Badge(Pot,V(-326,228,866),-V::ForwardVector,Rise,48.);
    }

    static FPitch Pitch(int S){return FPitch(RidgeY,RidgeZ,Slant,S);}

    int Slab(double X0,double X1,double Y0,double Y1,double Top,int Joists,std::initializer_list<int> Below)
    {
        const int Id=Add(Part::Floor,Below);
        Mass(Id,V(X0,Y0,Top-SlabZ),V(X1,Y1,Top),PlankB);
        Planking(Id,X0,X1,Y0,Y1,Top,Joists);
        return Id;
    }
    int Guard(int Floor,V From,V To,V Out,int Tiers)
    {
        const int Id=Add(Part::Timber,{Floor},120);
        Parapet(Id,From,To,Out,Tiers);
        return Id;
    }
    // Taller boards along the back of the deck. With the chimney they keep the wind off it.
    void Windbreak(int Floor,double Y0,double Y1)
    {
        const int Id=Add(Part::Timber,{Floor},130);
        Mass(Id,V(AftX,Y0,LoftZ),V(AftX+12.,Y1,LoftZ+148.),Boards[1]);
        if(!Ornate)return;
        const double Mid=(Y0+Y1)*.5;
        const FSide Room(V(AftX+12.,0,LoftZ),V(1,0,0),V(0,1,0));
        for(double A:{Y0+5.,Mid,Y1-5.})
        {
            Trim(Id,Rear,V(-1,A-5.,LoftZ),V(5,A+5.,LoftZ+148.),Red);
            Trim(Id,Room,V(-1,A-5.,0),V(5,A+5.,148),Red);
        }
        Clad(Id,Rear,Y0,Y1,LoftZ+2.,LoftZ+146.);
        Coatwork(Id,Room,.8,Y0,Y1,0.,146.,Honey);
        Saltire(Id,Rear,Y0+10.,Mid-5.,LoftZ+2.,LoftZ+146.,3.4,4.6,Red);
        Saltire(Id,Rear,Mid+5.,Y1-10.,LoftZ+2.,LoftZ+146.,3.4,4.6,Red);
        Trim(Id,V(AftX-6.,Y0,LoftZ+146.),V(AftX+18.,Y1,LoftZ+155.),Deep);
        Drift(Id,V(AftX+6.,Y0,LoftZ+155.),V(AftX+6.,Y1,LoftZ+155.),15,15,2);
        // What the wind has left at the foot of the boards.
        Drift(Id,V(AftX+17.,Y1-6.,LoftZ),V(AftX+17.,Y0+6.,LoftZ),16,24,1,ESnow::Bank);
    }

    // The loft floor, the sun deck and the gallery that joins them. Each piece is held on
    // three sides, and nothing falls until the last support of its own has gone.
    void UpperFloors()
    {
        LoftFloor[0]=Slab(AftX,HubX,WestY,RidgeY,LoftZ,2,{RearWall[0],WestWall[0],HallPost});
        LoftFloor[1]=Slab(HubX,ForeX,WestY,RidgeY,LoftZ,2,{ShopWall,WestWall[1],HallPost});
        LoftFloor[2]=Slab(AftX,HubX,RidgeY,PartyY,LoftZ,2,{RearWall[1],PartyWall[0],Hearth,HallPost});
        LoftFloor[3]=Slab(HubX,ForeX,RidgeY,PartyY,LoftZ,2,{DoorPier,PartyWall[1],HallPost});
        Deck[0]=Slab(AftX,HubX,PartyY,SplitY,LoftZ,2,{BayRear[0],PartyWall[0],Hearth,BayPost});
        Deck[1]=Slab(HubX,ForeX,PartyY,SplitY,LoftZ,2,{BayFront[0],PartyWall[1],BayPost});
        Deck[2]=Slab(AftX,HubX,SplitY,EastY,LoftZ,2,{BayRear[1],BaySide[0],BayPost});
        Deck[3]=Slab(HubX,ForeX,SplitY,EastY,LoftZ,2,{BayFront[1],BaySide[1],BayPost});

        constexpr double PostY[]={-547.,-225.,112.,318.};
        for(int K=0;K<4;++K)
        {
            Posts[K]=Add(Part::Timber,{},200);
            const V Foot(490,PostY[K],0);
            Body(Posts[K],Foot+V(-12,-12,-30),Foot+V(12,12,UnderZ));
            Shaft(Posts[K],Foot,UnderZ,204.);
            Drift(Posts[K],Foot+V(2,-21,0),Foot+V(2,21,0),23,20,1,ESnow::Heap);
            for(double S:{-1.,1.})
                if(K+S>-.5 && K+S<3.5)Knee(Posts[K],Foot+V(0,S*12.,UnderZ-16.),V(0,S,0),81.,93.,7.,Red);
        }
        // All three have their joists in line, and the lamps hang clear between them.
        Gallery[0]=Slab(ForeX,GalleryX,WestY,-225.,LoftZ,2,{ShopWall,Posts[0],Posts[1]});
        Gallery[1]=Slab(ForeX,GalleryX,-225.,112.,LoftZ,2,{DoorPier,Posts[1],Posts[2]});
        Gallery[2]=Slab(ForeX,GalleryX,112.,FootY,LoftZ,2,{BayFront[0],Posts[2],Posts[3]});

        const V Fore=Street.Out;
        const int WestRail=Guard(Gallery[0],V(499,WestY,LoftZ),V(499,-225,LoftZ),Fore,2);
        Parapet(WestRail,V(ForeX,WestY+6.,LoftZ),V(493,WestY+6.,LoftZ),Trail.Out,1);
        const int MidRail=Guard(Gallery[1],V(499,-225,LoftZ),V(499,112,LoftZ),Fore,2);
        Guard(Gallery[2],V(499,112,LoftZ),V(499,FootY,LoftZ),Fore,1);
        Guard(Deck[1],V(294,FootY,LoftZ),V(294,SplitY,LoftZ),Fore,1);
        Guard(Deck[3],V(294,SplitY,LoftZ),V(294,EastY,LoftZ),Fore,2);
        Corner=Guard(Deck[3],V(HubX,EastY-6.,LoftZ),V(288,EastY-6.,LoftZ),Lee.Out,2);
        // A mast for the string of lamps stands in the corner of the rail.
        Mass(Corner,V(276,776,LoftZ),V(288,788,LoftZ+318.),Red);
        Guard(Deck[2],V(AftX+12.,EastY-6.,LoftZ),V(HubX,EastY-6.,LoftZ),Lee.Out,2);
        Windbreak(Deck[0],230.,CrewY-CrewWide*.5);
        Windbreak(Deck[2],CrewY+CrewWide*.5,EastY);
        if(!Ornate)return;

        Badge(MidRail,V(511,-56,LoftZ+47.),V::RightVector,V::UpVector,40.);
        for(double Z:{120.,236.})Trim(Corner,V(274,774,LoftZ+Z),V(290,790,LoftZ+Z+12.),Ivory);
        Cap(Corner,V(282,782,LoftZ+318.),12.,16.);
        Icicles(Deck[3],V(302,TurnY+20.,UnderZ),V(302,EastY-14.,UnderZ),5,22);
        // A pale band marks the upper floor all the way round, with weather hanging off it.
        for(int J:{0,1})
        {
            const double X0=J?HubX:AftX,X1=J?ForeX:HubX;
            Trim(LoftFloor[J],V(X0,WestY-5.,UnderZ-3.),V(X1,WestY,LoftZ+.4),Ivory);
            Trim(Deck[2+J],V(X0,EastY,UnderZ-3.),V(X1,EastY+5.,LoftZ+.4),Ivory);
            Icicles(Deck[2+J],V(X0+20.,EastY+3.,UnderZ-3.),V(X1-20.,EastY+3.,UnderZ-3.),8,30);
        }
        Trim(LoftFloor[0],V(AftX-5.,WestY-5.,UnderZ-3.),V(AftX,RidgeY,LoftZ+.4),Ivory);
        Trim(LoftFloor[2],V(AftX-5.,RidgeY,UnderZ-3.),V(AftX,PartyY,LoftZ+.4),Ivory);
        Trim(Deck[0],V(AftX-5.,PartyY,UnderZ-3.),V(AftX,CrewY-CrewWide*.5,LoftZ+.4),Ivory);
        Trim(Deck[2],V(AftX-5.,CrewY+CrewWide*.5,UnderZ-3.),V(AftX,EastY+5.,LoftZ+.4),Ivory);
        for(int K=0;K<3;++K)
        {
            const double Y0=K?PostY[K]:WestY,Y1=K<2?PostY[K+1]:FootY;
            Trim(Gallery[K],V(GalleryX,Y0,UnderZ-4.),V(GalleryX+5.,Y1,LoftZ+.4),Ivory);
            Timber(Gallery[K],V(490,Y0,UnderZ-7.5),V(490,Y1,UnderZ-7.5),V::ForwardVector,12.,8.5,2.4,Red,3);
            Icicles(Gallery[K],V(GalleryX+3.,Y0+12.,UnderZ-4.),V(GalleryX+3.,Y1-12.,UnderZ-4.),K<2?8:4,26);
        }
        Pendant(LoftFloor[1],V(150,-350,UnderZ),3,15);
        Pendant(LoftFloor[2],V(-190,-20,UnderZ),3,15);
        Pendant(Deck[1],V(120,300,UnderZ),3,15);
        Pendant(Deck[2],V(-240,620,UnderZ),3,15);
        for(double Y:{-168.,-12.})Pendant(Gallery[1],V(420,Y,UnderZ),2,16);
        Pendant(Gallery[0],V(420,-400,UnderZ),2,14);
        Pendant(Gallery[2],V(420,220,UnderZ),2,16);
    }

    // The crew's room under the roof. Its walls stand on the edge of their own floor and
    // not on the walls below, so nothing is left hanging when that goes.
    void CrewLoft()
    {
        constexpr double In=ForeX-WallT,Back=AftX+WallT,Door=LoftZ+HeadZ,LedgeZ=455.,LintelZ=600.;
        LoftFront[0]=Add(Part::Timber,{LoftFloor[1]});
        Wall(LoftFront[0],Street,WestY,-330.,LoftZ,PlateZ,LoftZ);
        Wall(LoftFront[0],Street,-330.,-130.,Door,PlateZ,LoftZ);
        LoftFront[1]=Add(Part::Timber,{LoftFloor[3]});
        Wall(LoftFront[1],Street,-130.,PartyY,LoftZ,PlateZ,LoftZ);
        // An open casement gives on to the lean-to, which will bear a person's weight.
        LoftWest[0]=Add(Part::Timber,{LoftFloor[0]});
        Wall(LoftWest[0],Trail,Back,-260.,LoftZ,PlateZ,LoftZ);
        Wall(LoftWest[0],Trail,-120.,HubX,LoftZ,PlateZ,LoftZ);
        Wall(LoftWest[0],Trail,-260.,-120.,LoftZ,LedgeZ,LoftZ);
        Wall(LoftWest[0],Trail,-260.,-120.,LintelZ,PlateZ,LoftZ);
        LoftWest[1]=Add(Part::Timber,{LoftFloor[1]});
        Wall(LoftWest[1],Trail,HubX,In,LoftZ,PlateZ,LoftZ);
        LoftRear[0]=Add(Part::Timber,{LoftFloor[0]});
        Wall(LoftRear[0],Rear,WestY,RidgeY,LoftZ,PlateZ,LoftZ);
        LoftRear[1]=Add(Part::Timber,{LoftFloor[2]});
        Wall(LoftRear[1],Rear,RidgeY,PartyY,LoftZ,PlateZ,LoftZ);
        LoftParty[0]=Add(Part::Timber,{LoftFloor[2]});
        Wall(LoftParty[0],Partition,Back,HubX,LoftZ,PlateZ,LoftZ);
        LoftParty[1]=Add(Part::Timber,{LoftFloor[3]});
        Wall(LoftParty[1],Partition,140.,In,LoftZ,PlateZ,LoftZ);
        Wall(LoftParty[1],Partition,HubX,140.,Door,PlateZ,LoftZ);
        if(!Ornate)return;

        Portal(LoftFront[0],Street,-330.,-130.,LoftZ,Red);
        Portal(LoftParty[1],Partition,HubX,140.,LoftZ,Red);
        Window(LoftFront[0],Street,-446.,500.,46.,50.,26.);
        Window(LoftFront[1],Street,-14.,500.,46.,50.,26.);
        Window(LoftWest[1],Trail,110.,500.,50.,48.,28.);
        Window(LoftRear[0],Rear,-395.,500.,48.,48.,28.);
        Window(LoftRear[1],Rear,-66.,500.,48.,48.,28.);
        Window(LoftParty[1],Partition,206.,500.,32.,44.,0.);
        Stile(LoftFront[0],ForeX,WestY,LoftZ,PlateZ);
        Stile(LoftFront[1],ForeX,PartyY,LoftZ,PlateZ);
        Stile(LoftRear[0],AftX,WestY,LoftZ,PlateZ);
        for(double A:{-260.,-120.})Trim(LoftWest[0],Trail,V(-WallT-4.,A-7.,LedgeZ),V(8,A+7.,LintelZ),Deep);
        Trim(LoftWest[0],Trail,V(-WallT-6.,-272,LintelZ-1.),V(10,-108,LintelZ+11.),Deep);
        Trim(LoftWest[0],Trail,V(-WallT-9.,-272,LedgeZ-8.),V(12,-108,LedgeZ+1.),Ivory);
        // Skis that have been retired to the wall of the deck.
        Trim(LoftParty[0],Partition,V(2,-214,LoftZ+112.),V(8,-102,LoftZ+121.),Walnut);
        for(double S:{-1.,1.})
            Ski(LoftParty[0],Partition(9.+S,-158.-S*52.,LoftZ+52.),Partition(9.+S,-158.+S*46.,LoftZ+222.),Partition.Out,S<0.?Red:Cloth[0]);
        Sconce(LoftParty[0],Partition,-84.,LoftZ+214.,13.);
        Sconce(LoftFront[0],Street,-352.,LoftZ+222.,13.);
        Sconce(LoftFront[1],Street,-108.,LoftZ+222.,13.);
    }

    // The ends of the roof. Heavy red rafters carry it, and the street end is glazed.
    void Gables()
    {
        // Three steps fill the triangle below the rafters. Their corners are lost behind them.
        constexpr double Steps[][3]={{187.,690.,750.},{120.,750.,804.},{60.,804.,858.}};
        for(int J:{0,1})
        {
            const double X=J?ForeX-10.:AftX+10.;
            const int Id=Gable[J]=Add(Part::Timber,{J?LoftFront[0]:LoftRear[0],J?LoftFront[1]:LoftRear[1]},200);
            for(int S:{-1,1})
            {
                const FPitch P=Pitch(S);
                Kit.Solid(Id,P.At(X,222.,-35.),V(18,222,35),Red,P.Lie);
                if(Ornate)Kit.Box(Id,P.At(X,226.,-61.),V(20,206,4),Ivory,P.Lie);
            }
            Mass(Id,V(X-20.,WestY+14.,648),V(X+20.,PartyY-14.,690),Red);
            Trim(Id,V(X-21.5,WestY+30.,664),V(X+21.5,PartyY-30.,672),Ivory);
        }
        const V Left(0,RidgeY-187.,690),Right(0,RidgeY+187.,690),Top(0,RidgeY,858);
        auto Wedge=[&](int Id,double X,V Out,const Paint& Tone)
        {
            const V Rim[]={Top+V(X,0,0),Left+V(X,0,0),Right+V(X,0,0)};
            Cut(Id,Rim,Out,Tone);
        };
        for(const auto& Step:Steps)Body(Gable[0],V(AftX,RidgeY-Step[0],Step[1]),V(AftX+WallT,RidgeY+Step[0],Step[2]));
        const int Glass=Add(Part::Glass,{Gable[1]});
        for(const auto& Step:Steps)Body(Glass,V(ForeX-18.,RidgeY-Step[0],Step[1]),V(ForeX-6.,RidgeY+Step[0],Step[2]));
        if(!Ornate)return;

        Wedge(Gable[0],AftX-.6,Rear.Out,Boards[0]);
        Wedge(Gable[0],AftX+WallT+.6,Street.Out,Cream);
        // A round light in a moulded frame, with two glazing bars across it.
        Turned(Gable[0],V(AftX-.6,RidgeY,748),Rear.Out,20,{{0.,40.,Tint(Ivory,.8)},{4.6,39.4,Ivory},{6.6,36.4,Tint(Ivory,1.06)},{4.6,32.4,Ivory},{1.4,31.8,Tint(Ivory,.66)},
            {1.4,31.8,Tint(Lit,.86)},{1.8,0.,Tint(Lit,1.14)}});
        for(int K:{0,1})
        {
            const V Heart(AftX-3.-.4*K,RidgeY,748),Arm=K?V(0,0,33):V(0,33,0);
            Spar(Gable[0],Heart-Arm,Heart+Arm,2.4,2,Ivory,Rear.Out);
        }
        Wedge(Glass,ForeX-5.,Street.Out,Lit);
        Wedge(Glass,ForeX-19.,Rear.Out,Lit);
        // The glazing bars change with the edition.
        auto Bar=[&](double Y0,double Z0,double Y1,double Z1,double Wide,const Paint& Tone)
        {
            Spar(Glass,V(ForeX-11.,RidgeY+Y0,Z0),V(ForeX-11.,RidgeY+Y1,Z1),Wide,11.,Tone,Street.Out);
        };
        Bar(0,690,0,858,Look==1?4.:7.,Red);
        for(double S:{-1.,1.})
        {
            if(Look==0)
            {
                Bar(S*6.,694,S*88.,772,5.,Red);
                Bar(S*60.,690,S*60.,748,3.,Ivory);
            }
            else if(Look==1)
            {
                for(double Y:{44.,88.,132.})Bar(S*Y,690,S*Y,858.-Y*Steep,3.,Ivory);
                Bar(0,748,S*122.,748.+.5*S,3.5,Ivory);
            }
            else
            {
                Bar(S*94.,690,S*3.,772,4.5,Ivory);
                Bar(S*94.,690,S*138.,732,4.5,Ivory);
            }
        }
    }

    // A length of roof: boards below, slates above, and one body for the lot.
    void Pane(int Id,const FPitch& P,double X0,double X1,double Top,double Eave,double Thick)
    {
        const double X=(X0+X1)*.5,Half=(X1-X0)*.5,Mid=(Top+Eave)*.5,Long=(Eave-Top)*.5;
        Kit.Block(Id,P.At(X,Mid,Thick*.5),V(Half,Long,Thick*.5),P.Lie);
        if(!Ornate)return;
        Kit.Box(Id,P.At(X,Mid,Thick*.2),V(Half,Long,Thick*.2),PlankA,P.Lie);
        Kit.Box(Id,P.At(X,Mid,Thick*.7),V(Half,Long,Thick*.3),SlateEdge,P.Lie);
        for(double T:{.2,.8})Kit.Box(Id,P.At(FMath::Lerp(X0,X1,T),Eave*.5-6.,-7.),V(6,Eave*.5-10.,8),Walnut,P.Lie);
    }
    // Courses of slate from the eave up. Each one is tipped, so its foot throws a line.
    void Slating(int Id,const FPitch& P,double X0,double X1,double From,double To,double Thick)
    {
        if(!Ornate)return;
        const int Rows=FMath::Max(1,FMath::RoundToInt32((To-From)/44.)),Count=FMath::Max(2,FMath::RoundToInt32((X1-X0)/56.));
        const double Course=(To-From)/Rows,Wide=(X1-X0)/Count;
        for(int Row=0;Row<Rows;++Row)for(int K=0;K<Count+Row%2;++K)
        {
            const double Shift=Row%2?.5:0.,A=FMath::Max(X0,X0+(K-Shift)*Wide)+.8,B=FMath::Min(X1,X0+(K+1.-Shift)*Wide)-.8;
            const double Low=To-Row*Course+double(Frost.FRandRange(-5.f,4.f)),High=To-(Row+1)*Course-3.;
            const Paint& Tone=Slates[Frost.RandRange(0,3)];
            Patch(Id,P.At(A,Low,Thick+6.),P.At(B,Low,Thick+6.),P.At(B,High,Thick+.8),P.At(A,High,Thick+.8),P.Out(),Tone);
            Patch(Id,P.At(A,Low,Thick),P.At(B,Low,Thick),P.At(B,Low,Thick+6.),P.At(A,Low,Thick+6.),P.Down(),SlateEdge);
        }
    }
    // Snow over the ridge, as far down each side as it has held.
    void Crest(int Id,const FPitch& P,double X0,double X1)
    {
        constexpr double Down[]={0.,.3,.66,.92,1.06,1.},Deepness[]={26.,24.,20.,12.,3.,-4.};
        auto Reach=[&](double X){return 94.+27.*sin(X*.0193+P.S*1.1+Look)+13.*sin(X*.047+P.S);};
        // Enough rows for the lower edge to swing in curves.
        constexpr int Rows=8;
        Soft(Id,Rows,5,P.Out(),[&](int J,int I)
        {
            const double X=FMath::Lerp(X0,X1,double(J)/Rows),Fill=FMath::Min(1.,.08+FMath::Min(X-TailX,ProwX-X)/55.);
            const double Lift=RoofT+5.+Deepness[I]*(I<5?Fill:1.);
            return P.At(X,I?Down[I]*Reach(X):-Lift*Steep,Lift);
        },[](int,int I){return I>3?Shade:I==3?Mix(Snow,Shade,.35):Snow;});
    }
    // A snow fence above the eave, with two falls of snow stacked up behind it.
    void Bank(int Id,const FPitch& P,double X0,double X1,double Fence,double Thick)
    {
        if(!Ornate)return;
        const double A=X0+12.,B=X1-12.,X=(A+B)*.5;
        for(double Lift:{14.,31.})Kit.Box(Id,P.At(X,Fence,Thick+Lift),V((B-A)*.5,2.6,5.6),Red,P.Lie);
        for(double T:{.1,.5,.9})Kit.Box(Id,P.At(FMath::Lerp(A,B,T),Fence+4.,Thick+17.),V(3,4,20),Iron,P.Lie);
        constexpr double Full[]={0.,.76,1.,.84,1.,.72,0.};
        constexpr double Back[2][6]={{-150.,-120.,-78.,-38.,-10.,-4.},{-98.,-84.,-58.,-32.,-14.,-8.}};
        constexpr double Rise[2][6]={{0.,11.,24.,33.,33.,4.},{22.,34.,45.,51.,46.,26.}};
        for(int Tier=0;Tier<2;++Tier)
        {
            const double Swell=double(Frost.FRandRange(.88f,1.1f)),Slide=Tier*double(Frost.FRandRange(-24.f,24.f)),Trimmed=Tier*46.;
            Soft(Id,6,5,P.Out(),[&](int J,int I)
            {
                const double Fill=Full[J]*Swell,At=FMath::Lerp(A+Trimmed,B-Trimmed,J/6.)+Slide;
                return P.At(At,Fence+Back[Tier][I]*(.72+.28*Fill)+7.*sin(At*.04)*(I<2?1.:0.),Thick+4.+Rise[Tier][I]*(Tier?.38+.62*Fill:Fill));
            },[](int,int I){return I>4?Shade:I==4?Mix(Snow,Shade,.3):Snow;});
        }
    }
    // Painted boards over the cut end of a roof. What hangs below them goes by edition.
    void Verge(int Id,const FPitch& P,double X,double Dir,double Eave)
    {
        if(!Ornate)return;
        const double Mid=(Eave+4.)*.5,Long=(Eave+10.)*.5;
        Kit.Box(Id,P.At(X+Dir*4.,Mid,8.),V(4,Long,31),Red,P.Lie);
        Kit.Box(Id,P.At(X+Dir*6.,Mid,38.),V(8,Long+2.,4),Ivory,P.Lie);
        Kit.Box(Id,P.At(X+Dir*7.,Mid,-12.),V(3,Long-1.,3),Ivory,P.Lie);
        if(!Look)return;
        const V Out(Dir,0,0);
        for(int K=0;K<9;++K)
        {
            const double Run=34.+K*(Eave-52.)/8.;
            if(Look==1)Disc(Id,P.At(X+Dir*2.,Run,-23.),Out,15.,0.,Ivory,10);
            else
            {
                const V Tooth[]={P.At(X+Dir*2.,Run,-46.),P.At(X+Dir*2.,Run-17.,-20.),P.At(X+Dir*2.,Run+17.,-20.)};
                Cut(Id,Tooth,Out,Ivory);
            }
        }
    }
    // What stands on the point of a gable.
    void Finial(int Id,double X,double Dir)
    {
        if(!Ornate)return;
        const V Peak(X+Dir*8.,RidgeY,RidgeZ+44.),Rise=V::UpVector,Out(Dir,0,0);
        if(Look==0)for(int S:{-1,1})
        {
            // A pair of ski tips, crossed. Each is bent in one piece, with a white end. The
            // marks are how far it lies down the slope and over it, and half its breadth.
            static constexpr double Mark[][3]={{74.,20.,0.},{68.,20.,6.6},{-40.,22.6,7.2},{-82.,26.,6.9},{-101.,36.,6.3},{-113.,48.,5.2},{-121.,60.,0.}};
            const FPitch P=Pitch(S);
            const double At=X+Dir*(12.+2.5*S);
            Blade(Id,6,2.4,[&](int J){return P.At(At,Mark[J][0],Mark[J][1]);},[&](int J){return Mark[J][2];},
                [&](V Ahead){return (Out^Ahead).GetSafeNormal();},[&](int J){return J>4?Ivory:Cloth[0];});
        }
        else if(Look==1)
        {
            Trim(Id,Peak+V(-7,-7,-84),Peak+V(7,7,62),Ivory);
            Turned(Id,Peak,Rise,10,{{62.,6.,Deep},{61.,11.,Deep},{61.,11.,Red},{67.,9.4,Red},{112.,0.,Red}});
            Turned(Id,Peak,Rise,10,{{21.,8.,Deep},{20.,15.,Deep},{20.,15.,Red},{34.,15.,Red}});
            Cap(Id,Peak+V(0,0,34),16.,12.);
        }
        else
        {
            // A snow crystal in a hoop. Whoever runs along the ridge comes right up to it.
            const V Heart=Peak+V(0,0,44);
            Hoop(Id,Heart,Out,41.,4.,Red,28);
            for(int K=0;K<3;++K)
            {
                const double A=K*Tau/6.+Quarter;
                const V Arm(0,cos(A)*40.,sin(A)*40.);
                Spar(Id,Heart-Arm,Heart+Arm,2.6,2.6,Ivory,Out);
            }
            Ball(Id,Heart+V(0,0,44),V(13,24,8),Snow,8);
        }
    }

    // Six lengths of black slate. The front pair runs out over the gallery.
    void Roofs()
    {
        const double Eave=EaveY/cos(Slant);
        for(int J:{0,1})
        {
            const FPitch P=Pitch(J?1:-1);
            const int* Walls=J?LoftParty:LoftWest;
            for(int B=0;B<3;++B)
            {
                const double X0=TailX+B*BayX,X1=X0+BayX;
                const int Id=Roof[J][B]=Add(Part::Roof,{B<2?Walls[0]:Walls[1],B==0?Gable[0]:B==1?Walls[1]:Gable[1]});
                Pane(Id,P,X0,X1,-20.,Eave,RoofT);
                Slating(Id,P,X0,X1,58.,Eave+7.,RoofT);
                Crest(Id,P,X0,X1);
                Bank(Id,P,X0,X1,Eave-76.,RoofT);
                // Short over the deck, where people walk below.
                Icicles(Id,P.At(X0+16.,Eave+3.,9.),P.At(X1-16.,Eave+3.,9.),7,J?13.:40.);
                if(B==1)continue;
                Verge(Id,P,B?ProwX:TailX,B?1.:-1.,Eave);
                if(J)Finial(Id,B?ProwX:TailX,B?1.:-1.);
            }
        }
        if(!Ornate)return;
        Lamp(Roof[0][1],V(-40,RidgeY-6.,RidgeZ-8.),190,20);
        Rod(Roof[0][1],V(-40,RidgeY-6.,RidgeZ-30.),V(-40,RidgeY-6.,RidgeZ+4.),4.,Iron,6);
    }

    // A dormer that breaks one slope. It is cover for anyone who fights along the ridge.
    void Dormer()
    {
        const int J=Look==1?1:0,Id=Add(Part::Roof,{Roof[J][1]},130);
        const double S=Way(J),X=Look==2?80.:-10.;
        auto Lay=[&](double Off){return RidgeY+S*Off;};
        const double Half=Look==2?44.:60.,Top=Look==2?872.:862.;
        Mass(Id,V(X-Half,Lay(112),768),V(X+Half,Lay(238),Top),Boards[1]);
        const FSide F(V(X,Lay(238),0),V(0,S,0),V(1,0,0));
        if(Look==0)
        {
            const FPitch Lid(Lay(92),912.,.27,J?1:-1);
            Kit.Solid(Id,Lid.At(X,88,7),V(Half+14.,90,7),Slates[0],Lid.Lie);
            // The cheeks, between the level top of the walls and the slope of the lid.
            Kit.Solid(Id,Lid.At(X,75.5,-17.5),V(Half-.2,75.5,18.5),Boards[1],Lid.Lie);
            Blanket(Id,Lid.At(X,84,19),V(Half+7.,78,8),Lid.Lie);
            Drift(Id,V(X-Half-4.,Lay(136),918),V(X+Half+4.,Lay(136),918),34,22,2);
        }
        else for(double E:{-1.,1.})
        {
            // Lids of a small gable, run back until the big roof swallows them. The third
            // edition has a steeper one.
            const double Tilt=Look==2?1.02:.74,Long=(Half+16.)/cos(Tilt)*.5,Inner=Look==2?48.:74.,Deepness=(262.-Inner)*.5;
            const FQuat Lie(V::RightVector,E*Tilt);
            const V Heart(X+E*(Half+16.)*.5,Lay(262.-Deepness),Top+Half*tan(Tilt)-(Half+16.)*.5*tan(Tilt)+6.);
            Kit.Solid(Id,Heart,V(Long,Deepness,6),Slates[1],Lie);
            Blanket(Id,Heart+Lie.GetAxisZ()*9.-Lie.GetAxisX()*(E*Long*.2),V(Long*.72,Deepness-8.,6),Lie);
            if(Ornate)Kit.Box(Id,Heart+V(0,S*(Deepness+2.),0),V(Long+1.,4,9),Red,Lie);
        }
        if(!Ornate)return;
        if(Look)
        {
            const double Peak=Top+Half*tan(Look==2?1.02:.74);
            const V Rim[]={F(-1.,0.,Peak),F(-1.,-Half,Top),F(-1.,Half,Top)};
            Cut(Id,Rim,F.Out,Boards[0]);
        }
        const double Sill=Look==2?800.:796.;
        Coatwork(Id,F,1.6,-Half+13.,Half-13.,Sill,Top-12.,Lit);
        for(double E:{-1.,1.})Trim(Id,F,V(-1,E*(Half-13.),Sill-6.),V(6,E*(Half+1.),Top),Ivory);
        Trim(Id,F,V(-1,-Half,Top-12.),V(6.6,Half,Look?Top:873.),Ivory);
        Trim(Id,F,V(-1,-3,Sill),V(5,3,Top-12.),Red);
        Trim(Id,F,V(-1,-Half-4.,Sill-12.),V(12,Half+4.,Sill-2.),Red);
        Drift(Id,F(7,-Half-2.,Sill-2.),F(7,Half+2.,Sill-2.),9,10);
    }

    // A drum of lenses between two iron rings, under a red hood with snow on it. It stands at
    // the height of the eye for anyone up on the ridge.
    void Lens(int Id,V Foot,double R,double Tall)
    {
        if(!Ornate)return;
        constexpr int Sides=20;
        const V Rise=V::UpVector;
        const Paint Beam(Coat.Beam,.3f,0.f,2.2f),Heart(0xffefb4,.2f,0.f,3.f),Rim=Tint(Iron,1.6),Dark=Tint(Iron,.6);
        // The seat is planed off along both its edges, and the upper one is worn bright.
        Turned(Id,Foot,Rise,Sides,{{0.,R*1.11,Dark},{1.4,R*1.14,Iron},{7.4,R*1.14,Iron},{9.2,R*1.09,Rim},{9.6,R*.8,Iron,true}});
        // Three lenses one above another, and each has a swell of its own. The middle one is the
        // brightest and the fullest. A brass ring covers either joint, and its edges lie in the glass.
        const Paint Deeper=Tint(Beam,.86),Gleam=Tint(Brass,1.15),Worn=Tint(Brass,.8);
        Turned(Id,Foot,Rise,Sides,{{8.,R*.84,Deeper,true},{Tall*.19,R*.93,Beam,true},{Tall*.35,R,Beam},{Tall*.35,R,Heart},{Tall*.5,R*1.055,Heart},{Tall*.65,R,Heart},
            {Tall*.65,R,Beam},{Tall*.81,R*.93,Beam,true},{Tall,R*.84,Deeper,true}});
        for(double T:{.35,.65})Turned(Id,Foot+V(0,0,Tall*T),Rise,Sides,{{-2.3,R-.9,Worn},{0.,R+3.,Gleam},{2.3,R-.9,Worn}});
        for(int K=0;K<4;++K)
        {
            const V Arm(cos((K+.5)*Quarter)*R*1.07,sin((K+.5)*Quarter)*R*1.07,0.);
            Turned(Id,Foot+Arm,Rise,6,{{6.,2.3,Iron},{Tall,2.3,Iron}});
        }
        // The hood is dark below and has a rolled iron rim, like those of the lamps.
        Turned(Id,Foot,Rise,Sides,{{Tall,R*.8,Dark,true},{Tall-.4,R*1.27,Dark},{Tall+R*.05,R*1.33,Rim},{Tall+R*.11,R*1.29,Iron},{Tall+R*.11,R*1.29,Tint(Red,.86)},
            {Tall+R*.4,R*.82,Red,true},{Tall+R*.9,R*.16,Red,true}});
        Turned(Id,Foot,Rise,12,{{Tall+R*.34,R*.84,Shade},{Tall+R*.46,R*.9,Mix(Snow,Shade,.4)},{Tall+R*.72,R*.58,Snow},{Tall+R*1.02,R*.12,Snow}});
        Rod(Id,Foot+V(0,0,Tall+R*.8),Foot+V(0,0,Tall+R*2.),2.4,Brass,6);
        Kit.Kindle(Id,Kit.At(Foot+V(0,0,Tall*.5)),R*1.4,Coat.Beam);
    }
    // A streamer, blown the way that every flag on the island blows. On cloth the roughness
    // channel is slack, so the hoist stays put and the tip is loose.
    void Streamer(int Id,V Hoist,double Long,double Half,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr int Folds=6;
        const V Wind=Kit.Heading.UnrotateVector(V(.912,.41,0.)),Aside=V::UpVector^Wind,Normal=Kit.Heading.RotateVector(Aside);
        auto& Flag=Kit.Ribbon(Id);
        const int First=Flag.P.Num();
        for(int N=0;N<=Folds;++N)
        {
            const double T=double(N)/Folds;
            const V Spine=Hoist+Wind*(Long*T)+Aside*(sin(T*5.2)*9.*T)-V(0,0,T*T*Long*.16);
            Paint Dyed=Tone;
            Dyed.Rough=float(T*.9);
            for(double S:{-1.,1.})Flag.Vertex(Kit.At(Spine+V(0,0,S*Half*(1.-.86*T))),Normal,Dyed);
            if(!N)continue;
            const int K=First+2*N-2;
            Flag.Tri(K,K+3,K+1);
            Flag.Tri(K,K+2,K+3);
        }
    }

    // The rescue beacon. A trestle, a cupola or a mast carries it, and it falls with the
    // two lengths of roof that it bestrides.
    void Beacon()
    {
        const int Bay=Look==1?1:2,Perch=Add(Part::Timber,{Roof[0][Bay],Roof[1][Bay]},140);
        const int Light=Add(Part::Glass,{Perch},110);
        const V Foot(Look==0?384.:Look==1?37.:448.,RidgeY,0);
        if(Look==0)
        {
            Mass(Perch,Foot+V(-46,-46,1122),Foot+V(46,46,1134),Deep);
            for(double A:{-1.,1.})for(double B:{-1.,1.})
            {
                Body(Perch,Foot+V(A*42.-6.,B*42.-6.,950),Foot+V(A*42.+6.,B*42.+6.,1122));
                Spar(Perch,Foot+V(A*52.,B*56.,936),Foot+V(A*36.,B*36.,1124),6,6,Red);
            }
            Body(Light,Foot+V(-34,-34,1134),Foot+V(34,34,1226));
            Lens(Light,Foot+V(0,0,1134),34,74);
            for(int K=0;K<4;++K)
            {
                const FSide F(Foot,K*Quarter);
                Saltire(Perch,F,-41.,41.,1036.,1108.,41.,4.,Ivory,true);
                Trim(Perch,F,V(40,-48,1134),V(47,48,1141),Red);
            }
            Drift(Perch,Foot+V(-40,-43,1134),Foot+V(40,-43,1134),9,10);
            Streamer(Light,Foot+V(0,0,1262),168,15,Cloth[0]);
        }
        else if(Look==1)
        {
            Mass(Perch,Foot+V(-50,-50,930),Foot+V(50,50,1072),Boards[1]);
            for(double A:{-1.,1.})for(double B:{-1.,1.})Mass(Perch,Foot+V(A*46.-6.,B*46.-6.,1072),Foot+V(A*46.+6.,B*46.+6.,1158),Red);
            Body(Perch,Foot+V(-60,-60,1158),Foot+V(60,60,1190));
            Body(Light,Foot+V(-27,-27,1072),Foot+V(27,27,1152));
            Lens(Light,Foot+V(0,0,1072),25,58);
            for(int K=0;K<4;++K)
            {
                // Four slopes of slate over the lamp, each with its own cap of snow.
                const FSide F(Foot,K*Quarter);
                const V Roofing[]={F(0,0,1240),F(68,-68,1156),F(68,68,1156)};
                const V Capping[]={F(0,0,1246),F(43,-43,1191),F(43,43,1191)};
                const V Soffit[]={F(0,0,1157),F(68,-68,1156),F(68,68,1156)};
                const V Out=F.Out*.777+V(0,0,.629);
                Cut(Perch,Roofing,Out,Slates[K%4]);
                Cut(Perch,Capping,Out,Snow);
                // The cap is thick, and its edge comes down to the slates.
                Patch(Perch,F(43,-43,1191),F(43,43,1191),F(44.5,44.5,1184),F(44.5,-44.5,1184),F.Out,Shade);
                Cut(Perch,Soffit,-V::UpVector,Walnut);
                Saltire(Perch,F,-40.,40.,1002.,1062.,51.,4.4,Red);
                Trim(Perch,F,V(48,-52,1064),V(55,52,1076),Ivory);
            }
            Rod(Perch,Foot+V(0,0,1236),Foot+V(0,0,1330),2.6,Brass,6);
            Streamer(Perch,Foot+V(0,0,1312),158,15,Cloth[1]);
        }
        else
        {
            Mass(Perch,Foot+V(-9,-9,956),Foot+V(9,9,1196),Red);
            Body(Light,Foot+V(-29,-29,1196),Foot+V(29,29,1276));
            Lens(Light,Foot+V(0,0,1196),28,62);
            // An iron dish closes round the top of the mast and carries the seat of the lamp.
            Turned(Light,Foot+V(0,0,1196),V::UpVector,20,{{-16.,8.8,Tint(Iron,.6),true},{-15.,13.6,Iron,true},{-9.,15.,Iron,true},{-2.,28.,Iron},{.6,30.8,Tint(Iron,1.6)}});
            for(double Z:{1050.,1098.,1146.})Trim(Perch,Foot+V(-10,-10,Z),Foot+V(10,10,Z+20.),Ivory);
            for(double S:{-1.,1.})
            {
                Rod(Perch,Foot+V(0,0,1172),Foot+V(S*76.-30.,0,994),1.5,Iron,4);
                Rod(Perch,Foot+V(0,0,1172),Foot+V(0,S*112.,896),1.5,Iron,4);
            }
            // Cups to measure the wind, on a yard below the lamp. Each is a hollow half ball, and they
            // all look the same way round.
            const Paint Hollow=Tint(Cloth[0],.5);
            for(int K=0;K<3;++K)
            {
                const V Arm(cos(K*Tau/3.+.4),sin(K*Tau/3.+.4),0.);
                Rod(Perch,Foot+V(0,0,1126),Foot+Arm*44.+V(0,0,1126),1.8,Iron,4);
                Turned(Perch,Foot+Arm*48.+V(0,0,1126),V(-Arm.Y,Arm.X,0.),10,{{-9.,0.,Cloth[0]},{-6.4,6.4,Cloth[0]},{.6,9.,Cloth[0]},{.6,9.,Hollow},{-5.6,5.8,Hollow},
                    {-8.,0.,Hollow}},0.,true);
            }
            Streamer(Light,Foot+V(0,0,1300),168,15,Cloth[1]);
        }
    }

    // Skis and boots are left under the lean-to, out of the wind. It is set back from the
    // street, so the whole front corner of the house stands clear of it.
    void LeanTo()
    {
        const FPitch P(WestY,LeanZ,atan(LeanRise),-1);
        const double Eave=345./P.Cs;
        const int Fence=Add(Part::Timber),Post=Add(Part::Timber,{},200),Rack=Add(Part::Prop,{},130);
        Mass(Fence,V(AftX,LeanY,-30),V(AftX+14.,WestY-1.,250),Boards[1]);
        Body(Post,V(-44,LeanY,-30),V(-20,LeanY+24.,268));
        Body(Post,V(AftX+14.,LeanY+3.,256),V(-44,LeanY+21.,270));
        Mass(Rack,V(-398,LeanY+4.,-10),V(-150,LeanY+18.,104),Boards[2]);
        int Lids[2];
        for(int K:{0,1})
        {
            const double X0=K?-220.:-440.,X1=X0+220.;
            Lids[K]=Add(Part::Roof,{K?Post:Fence,LoftWest[0]});
            Pane(Lids[K],P,X0,X1,0.,Eave,22.);
            Slating(Lids[K],P,X0,X1,2.,Eave+7.,22.);
            Bank(Lids[K],P,X0,X1,Eave-54.,22.);
            Trim(Lids[K],V(FMath::Max(X0,AftX),WestY-13.,LeanZ+8.),V(X1,WestY,LeanZ+34.),Iron);
            Icicles(Lids[K],P.At(X0+14.,Eave+3.,8.),P.At(X1-14.,Eave+3.,8.),5,15);
        }
        if(!Ornate)return;

        const FSide Room(V(AftX+14.,0,0),V(1,0,0),V(0,1,0)),Hang(V(0,LeanY+18.,0),V(0,1,0),V(1,0,0)),Weather(V(0,LeanY,0),V(0,-1,0),V(1,0,0));
        Clad(Fence,Rear,LeanY,WestY-1.,34.,250.);
        Trim(Fence,Rear,V(-2,LeanY,-20),V(7,WestY-1.,34),Granite);
        Coatwork(Fence,Room,.8,LeanY,WestY-1.,0.,250.,Honey);
        Saltire(Fence,Rear,LeanY+6.,WestY-7.,34.,246.,3.4,6.,Red);
        Trim(Fence,V(AftX-5.,LeanY-3.,246),V(AftX+19.,WestY-1.,256),Deep);
        Spar(Fence,V(AftX+7.,LeanY+14.,256),V(AftX+7.,WestY-14.,384),6,6,Red);
        // A rail runs from the post to the fence, with a knee under it. A straight brace goes up from
        // the post to the boards of the roof.
        Shaft(Post,V(-32,LeanY+12.,0),268.,180.);
        Timber(Post,V(AftX+14.,LeanY+12.,263),V(-44,LeanY+12.,263),V::RightVector,9.,7.,2.,Red,3);
        Knee(Post,V(-44,LeanY+12.,256),-V::ForwardVector,74.,72.,6.,Red);
        Timber(Post,V(-32,LeanY+16.,199),V(-32,LeanY+130.,331),V::ForwardVector,6.,6.,1.8,Red);
        Verge(Lids[1],P,0.,1.,Eave);
        Verge(Lids[0],P,-440.,-1.,Eave);
        // The lamp hangs plumb from a plate that lies along the slope of the boards.
        const V Hook(-118,-640,LeanZ-80.*LeanRise);
        Rose(Lids[1],Hook,P.Out(),14.);
        Lamp(Lids[1],Hook,5,14);
        // The rack, with one place empty because somebody is still out there.
        for(double Up:{60.,150.})Trim(Rack,Hang,V(0,-396,Up),V(11,-152,Up+9.),Walnut);
        for(double X:{-394.,-274.,-160.})Trim(Rack,Hang,V(-8,X-4.,0),V(0,X+4.,162),Walnut);
        const Paint* Tones[]={&Red,&Cloth[0],&Ivory,&Boards[0],&Cloth[1]};
        for(int K=0;K<7;++K)
        {
            if(K==4)continue;
            for(double S:{-5.6,5.6})
            {
                const double X=-376.+K*33.+S;
                Ski(Rack,Hang(20,X,2),Hang(13,X,182.+K%3*8.),Hang.Out,*Tones[K%5]);
            }
        }
        for(double A:{-396.,-314.,-232.})Saltire(Rack,Weather,A+4.,A+78.,12.,96.,-1.6,4.4,Red);
        Trim(Rack,V(-400,LeanY+1.,102),V(-148,LeanY+21.,110),Deep);
        Drift(Rack,V(-398,LeanY+9.,110),V(-150,LeanY+9.,110),12,11,2);
        for(int K=0;K<3;++K)for(double S:{-7.,7.})
        {
            const double X=-352.+K*62.+S;
            Trim(Rack,V(X-5.,LeanY+34.,0),V(X+5.,LeanY+58.,11),K==1?Deep:Walnut);
            Trim(Rack,V(X-5.,LeanY+34.,10),V(X+5.,LeanY+46.,30),K==1?Red:Boards[2]);
        }
    }

    // The front stair, side on to anyone who comes up the path. It climbs away to the left,
    // turns on a square landing and comes back to the gallery under the open sky.
    void FrontStair()
    {
        constexpr double Run=TurnY-FootY,Side=Broad*.5+5.,FarY=840.,OutX=715.;
        const int Low=Kit.Stairs(V(LowX,FootY,0),Quarter,Run,RestZ,Broad,Ivory,Deep);
        Mass(Low,V(524,440,-30),V(700,530,38),Deep);
        Mass(Low,V(524,530,-30),V(700,TurnY,90),Deep);
        const int Legs=Add(Part::Timber,{},200);
        Mass(Legs,V(690,TurnY,-30),V(714,TurnY+24.,RestZ-SlabZ),Red);
        Mass(Legs,V(690,FarY-24.,-30),V(714,FarY,RestZ-SlabZ),Red);
        Mass(Legs,V(306,FarY-24.,-30),V(330,FarY,RestZ-SlabZ),Red);
        Landing=Slab(ForeX,OutX,TurnY,FarY,RestZ,2,{Legs,BayFront[1]});
        const int High=Kit.Stairs(V(HighX,TurnY,RestZ),-Quarter,Run,LoftZ-RestZ,Broad,Ivory,Deep);
        Kit.RestOn(High,Landing);
        Kit.RestOn(High,BayFront[0]);
        Handrail(Add(Part::Timber,{Low},110),V(LowX,FootY,0),Quarter,Run,RestZ,Side,-1,3);
        Handrail(Add(Part::Timber,{High},110),V(HighX,TurnY,RestZ),-Quarter,Run,LoftZ-RestZ,Side,1,3);
        const int Brow=Guard(Landing,V(OutX-6.,TurnY,RestZ),V(OutX-6.,FarY,RestZ),Street.Out,2);
        Parapet(Brow,V(ForeX,FarY-6.,RestZ),V(OutX-12.,FarY-6.,RestZ),Lee.Out,2);
        if(!Ornate)return;

        // Boards close the wedge below the first flight. Its red brace points up the stair.
        const V Flank[]={V(707.4,380,0),V(707.4,TurnY,0),V(707.4,TurnY,142)};
        const V Inside[]={V(516.6,380,0),V(516.6,TurnY,0),V(516.6,TurnY,142)};
        Cut(Low,Flank,Street.Out,Boards[1]);
        Cut(Low,Inside,Rear.Out,Boards[2]);
        Trim(Low,V(702,392,-20),V(712,TurnY-1.,13),Granite);
        Spar(Low,V(709.4,452,16),V(709.4,602,112),5,2.4,Red,Street.Out);
        Spar(Low,V(709.4,604,13),V(709.4,604,132),5,2.4,Red,Street.Out);
        for(double Y:{TurnY+12.,FarY-12.})Trim(Legs,V(685,Y-17.,-4),V(719,Y+17.,26),Gneiss);
        Trim(Legs,V(690,TurnY+24.,120),V(712,FarY-24.,146),Red);
        Trim(Landing,V(OutX,TurnY,RestZ-28.),V(OutX+5.,FarY+5.,RestZ+.4),Ivory);
        Trim(Landing,V(ForeX,FarY,RestZ-28.),V(OutX,FarY+5.,RestZ+.4),Ivory);
        Icicles(Landing,V(OutX+3.,TurnY+16.,RestZ-28.),V(OutX+3.,FarY-10.,RestZ-28.),6,24);
        // Swept snow lies against the wall all the way up.
        Drift(High,V(315,TurnY-14.,RestZ+7.),V(315,FootY+22.,LoftZ-14.),16,26,1,ESnow::Bank);
        Drift(Landing,V(317,FarY-26.,RestZ),V(317,TurnY+34.,RestZ),18,20,1,ESnow::Bank);
        // A tall lamp on the corner of the landing marks the turn at night. Its arm springs from
        // an iron collar on the pole.
        const V Mast(709,834,RestZ),Rise=V::UpVector;
        Turned(Brow,Mast+V(0,0,90),Rise,10,{{0.,4.6,Red},{222.,4.6,Red}});
        Turned(Brow,Mast+V(0,0,291),Rise,10,{{-5.,4.5,Tint(Iron,.6)},{-2.7,5.8,Iron},{0.,6.3,Tint(Iron,1.6)},{2.7,5.8,Iron},{5.,4.5,Tint(Iron,.6)}},0.,true);
        Crook(Brow,Mast+V(0,0,305),V(-1,-1,0).GetSafeNormal(),38.2);
        Cap(Brow,Mast+V(0,0,312),9.,12.);
        Lamp(Brow,V(682,807,RestZ+305.),3,16);
    }

    // The crew stair, straight off the back of the deck and down to the trail. Two iron
    // runners let a loaded sled follow the crew down it.
    void CrewStair()
    {
        constexpr double Run=AftX-CrewX,Side=CrewWide*.5+5.,Grade=LoftZ/Run;
        const int Flight=Kit.Stairs(V(CrewX,CrewY,0),0.,Run,LoftZ,CrewWide,Ivory,Deep);
        for(double X:{-650.,-476.})for(double S:{-1.,1.})
            Mass(Flight,V(X-9.,CrewY+S*86.-9.,-30),V(X+9.,CrewY+S*86.+9.,(X-9.-CrewX)*Grade-24.),Red);
        for(int Hand:{-1,1})Handrail(Add(Part::Timber,{Flight},110),V(CrewX,CrewY,0),0.,Run,LoftZ,Side,Hand,5);
        if(!Ornate)return;

        const FQuat Climb(V::RightVector,-atan(Grade));
        const V Mid((CrewX+AftX)*.5,CrewY,LoftZ*.5);
        for(double S:{-1.,1.})
        {
            // They bear on the nose of every tread.
            Kit.Box(Flight,Mid+V(0,S*32.,0)+Climb.GetAxisZ()*15.5,V(Run*.5/cos(atan(Grade))-14.,3.4,2.4),Iron,Climb);
            Drift(Flight,V(CrewX+34.,CrewY+S*86.,20),V(AftX-30.,CrewY+S*86.,LoftZ-18.),11,25);
            for(double X:{-650.,-476.})Trim(Flight,V(X-14.,CrewY+S*86.-14.,-4),V(X+14.,CrewY+S*86.+14.,24),Gneiss);
        }
        const FSide Tall(V(-476,CrewY,0),V(-1,0,0),V(0,1,0)),Short(V(-650,CrewY,0),V(-1,0,0),V(0,1,0));
        Saltire(Flight,Tall,-78.,78.,40.,250.,0.,5.,Red,true);
        Saltire(Flight,Short,-78.,78.,34.,150.,0.,5.,Red,true);
        // Red and white poles show the crew where the stair begins in a white-out.
        for(double S:{-1.,1.})
        {
            const V Foot(CrewX-14.,CrewY+S*118.,-8);
            Pole(Flight,Foot,3.4,52.,4,8);
            Turned(Flight,Foot+V(0,0,208),V::UpVector,8,{{0.,3.4,Ivory},{1.6,0.,Ivory}});
        }
    }

    // The hall: a counter to report to, dry things to put on, and stores behind.
    void HallFittings()
    {
        const int Counter=Add(Part::Prop,{},140),Bench=Add(Part::Prop,{},110),Stores=Add(Part::Prop);
        Mass(Counter,V(72,-500,-6),V(124,-272,94),Boards[1]);
        Mass(Bench,V(-394,-336,-6),V(-350,-178,42),Honey);
        Mass(Stores,V(-98,-535,-6),V(20,-502,176),Walnut);
        if(!Ornate)return;

        const V Rise=V::UpVector;
        Trim(Counter,V(64,-508,94),V(132,-264,102),Walnut);
        for(int K=0;K<3;++K)
        {
            const double Y=-494.+K*74.;
            Trim(Counter,V(69,Y,14),V(73,Y+68.,82),K==1?Red:Boards[0]);
        }
        Badge(Counter,V(67.6,-386,48),-V::RightVector,Rise,27.);
        Trim(Counter,V(76,-470,102),V(116,-414,107),Ivory);
        Trim(Counter,V(79,-442,107),V(114,-439,108),Red);
        // The bell, polished along its shoulder.
        Turned(Counter,V(96,-300,102),Rise,18,{{0.,11.6,Tint(Brass,.7)},{1.,12.,Tint(Brass,1.15)},{6.4,9.8,Brass},{10.6,5.4,Tint(Brass,1.15)},{13.,0.,Brass}});
        Trim(Counter,V(84,-370,102),V(120,-326,132),Deep);
        Disc(Counter,V(83,-355,118),Rear.Out,8.,0.,Lit,16);
        Disc(Counter,V(83,-338,118),Rear.Out,5.,0.,Brass,12);
        Rod(Counter,V(112,-332,130),V(118,-326,178),1.2,Iron,4);

        // Jackets on the high back of a bench, where boots are laced.
        Trim(Bench,V(-394,-340,42),V(-346,-174,50),Walnut);
        Trim(Bench,V(-396,-338,-4),V(-390,-176,138),PlankC);
        Trim(Bench,V(-397,-341,138),V(-386,-173,145),Walnut);
        const Paint* Jackets[]={&Red,&Cloth[0],&Boards[2]};
        for(int K=0;K<3;++K)
        {
            const double Y=-310.+K*53.;
            Rod(Bench,V(-392,Y,130),V(-378,Y,134),2,Iron,5);
            Cushion(Bench,V(-390.4,Y,97),V::RightVector,Rise,FVector2D(15,31),14.4,FVector2D(4.5,6),*Jackets[K]);
            Cushion(Bench,V(-390.4,Y,91),V::RightVector,Rise,FVector2D(15.6,3),15.1,FVector2D(4.5,.3),Ivory);
            for(double S:{-1.,1.})
            {
                // Sleeves hang from a round shoulder.
                const FKnot Sleeve[]={{V(-383,Y+S*12.,128.6),0.},{V(-383,Y+S*15.4,124),4.6},{V(-382.6,Y+S*18.8,104),5.2},{V(-382,Y+S*21.2,78),4.6},{V(-382,Y+S*21.4,75.6),0.}};
                Tube(Bench,4,6,[&](int J){return Sleeve[J];},*Jackets[K]);
            }
        }
        for(int K=0;K<3;++K)for(double S:{-7.,7.})
            Trim(Bench,V(-376,-306.+K*50.+S-5.,50),V(-354,-306.+K*50.+S+5.,62),K==1?Red:Walnut);

        for(int Row=0;Row<4;++Row)
        {
            const double Z=16.+Row*41.;
            Trim(Stores,V(-94,-504,Z+30.),V(16,-499,Z+36.),Honey);
            for(int K=0;K<4;++K)
            {
                const double X=-80.+K*27.,Tall=14.+(K*5+Row*3)%4*4.;
                Trim(Stores,V(X-10.,-506,Z-5.),V(X+10.,-500,Z-5.+Tall),(K+Row)%4==0?Red:(K+Row)%4==1?Ivory:(K+Row)%4==2?Cloth[0]:Boards[0]);
            }
        }
        // The medicine cupboard, and mittens drying by the fire.
        Trim(PartyWall[0],V(-126,62,112),V(-46,77,190),Ivory);
        Trim(PartyWall[0],V(-122,60.6,116),V(-50,63,186),Snow);
        Badge(PartyWall[0],V(-86,59.6,151),V::ForwardVector,Rise,23.);
        Rod(PartyWall[0],V(-240,66,172),V(-142,66,172),1.8,Rope,5);
        for(double X:{-240.,-142.})Rod(PartyWall[0],V(X,78,174),V(X,63,171),2.4,Walnut,5);
        for(int K=0;K<4;++K)
        {
            const double X=-228.+K*24.;
            Pad(PartyWall[0],V(X,70,160),V::ForwardVector,Rise,6.,12.,8.,2.4,K%2?Cloth[1]:Red);
            Pad(PartyWall[0],V(X+6.5,69,157),V::ForwardVector,Rise,3.5,5.,6.,1.6,K%2?Cloth[1]:Red);
        }
    }

    // A rescue sled, 208 long and 50 to its deck. F faces the way it is pulled.
    void Sled(int Id,const FSide& F,const Paint& Tone)
    {
        Body(Id,F,V(-104,-41,0),V(104,41,50));
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            Spar(Id,F(-104,S*34.,4),F(74,S*34.,4),3.4,4,Red);
            // The runner sweeps up at the front and leans back to the bar.
            const FKnot Curl[]={{F(70,S*34.,4),4.2},{F(87,S*34.,8),4.1},{F(99,S*34.,20),4.},{F(103,S*34.,36),3.9},{F(101,S*34.,50),3.8},{F(96,S*34.,62),0.}};
            Tube(Id,5,5,[&](int J){return Curl[J];},Red);
            for(double X:{-80.,-8.,60.})Trim(Id,F,V(X-4.,S*31.,7),V(X+4.,S*37.,40),Walnut);
            Rod(Id,F(-100,S*26.,46),F(-142,S*22.,84),2.4,Honey,5);
        }
        Rod(Id,F(-142,-24,84),F(-142,24,84),2.8,Red,6);
        Rod(Id,F(97,-36,59),F(97,36,59),3,Honey,6);
        for(int K=0;K<4;++K)Trim(Id,F,V(-104,K*20.5-41.,40),V(92,K*20.5-22.,46),K%2?PlankC:PlankA);
        // A bedroll strapped down, with the hood folded back at its head.
        const V Beside=V::UpVector^F.Out;
        Cushion(Id,F(-15,0,46),F.Out,Beside,FVector2D(73,29),14.,FVector2D(5,5),Tone);
        Cushion(Id,F(-70,0,58),F.Out,Beside,FVector2D(18,28),7.4,FVector2D(3,4),Ivory);
        for(double X:{-34.,24.})Cushion(Id,F(X,0,46),F.Out,Beside,FVector2D(3,30.2),15.4,FVector2D(.3,5),Walnut);
        Rod(Id,F(72,-28,56),F(72,28,56),10,Ivory,12);
    }
    void BayFittings()
    {
        const int Litter=Add(Part::Prop,{},120),Bench=Add(Part::Prop,{},130),Racking=Add(Part::Prop,{},120);
        Sled(Litter,FSide(V(-322,480,0),Quarter),Cloth[0]);
        Mass(Bench,V(-242,102,-6),V(-66,156,84),PlankB);
        Mass(Racking,V(234,346,-6),V(274,532,158),Walnut);
        if(!Ornate)return;

        const V Rise=V::UpVector;
        Trim(Bench,V(-248,101,84),V(-60,164,92),PlankC);
        for(int K=0;K<3;++K)Trim(Bench,V(-238.+K*58.,154,16),V(-186.+K*58.,158.6,74),K==1?Red:Boards[0]);
        // A ski in the vice, waxed on one side so far.
        Trim(Bench,V(-172,124,92),V(-136,150,108),Iron);
        Ski(Bench,V(-240,136,107),V(-72,136,107),Rise,Red);
        Trim(Bench,V(-114,110,92),V(-92,124,104),Iron);
        Rod(Bench,V(-103,117,104),V(-103,117,118),3,Walnut,5);
        Trim(Bench,V(-240,101,84),V(-68,105,206),Walnut);
        for(int K=0;K<6;++K)
        {
            const double X=-226.+K*28.,Long=28.+K%3*9.;
            Trim(Bench,V(X-2.,104,198.-Long),V(X+2.,108,198),PlankC);
            Trim(Bench,V(X-(K%2?9.:5.),104,196.-Long),V(X+(K%2?9.:5.),109.,205.-Long),Iron);
        }
        for(int Row=0;Row<4;++Row)
        {
            const double Z=14.+Row*37.;
            Trim(Racking,V(230,348,Z+27.),V(236,530,Z+33.),Honey);
            for(int K=0;K<4;++K)
            {
                const double Y=370.+K*45.;
                if(Row==3)Rod(Racking,V(231,Y,Z+10.),V(262,Y,Z+10.),10,K%2?Cloth[1]:Ivory,12);
                else Trim(Racking,V(230.6,Y-18.,Z),V(236,Y+18.,Z+15.+(K+Row)%3*4.),(K+Row)%3==0?Red:(K+Row)%3==1?Cloth[0]:Boards[0]);
            }
        }
        // Coils of rope on the wall behind the sled.
        for(int K=0;K<2;++K)Hoop(BayRear[1],V(AftX+WallT+6.,560+K*62,176),Street.Out,24.-K*3.,4.6,K?Cloth[0]:Rope,14,4);
        for(int K=0;K<2;++K)Rod(BayRear[1],V(AftX+WallT-2.,560+K*62,199),V(AftX+WallT+12.,560+K*62,203),2.4,Iron,5);
    }

    // A seat sawn from a log, with a fleece on it.
    void Stool(int Id,V Foot,const Paint& Tone)
    {
        Body(Id,Foot+V(-17,-17,0),Foot+V(17,17,44));
        if(!Ornate)return;
        const V Rise=V::UpVector;
        // The bark spreads a little at the foot and is worn off at the upper edge. Of the sawn face
        // only a ring shows round the fleece.
        Turned(Id,Foot,Rise,16,{{0.,23.,Tint(Walnut,.8)},{37.6,20.4,Walnut},{39.8,19.,Tint(Walnut,1.2)},{39.8,19.,PlankC},{40.,15.,PlankC}});
        Turned(Id,Foot,Rise,16,{{39.6,16.2,Tint(Tone,.66)},{41.4,18.6,Tint(Tone,.9)},{44.6,15.6,Tone},{45.8,0.,Tint(Tone,1.06)}});
    }
    // A length of firewood that lies along Y, sawn at End, and at Heel as well if Both ends show. No
    // two are quite as round. The bark is laid in pairs from end to end and a cut is one flat disc
    // of its own, because that is how the engraver knows where the grain runs and where the rings
    // belong. It asks for more than eight corners before it takes a disc for a log.
    void Billet(int Id,V Heel,double End,double R,const Paint& Bark,const Paint& Sawn,bool Both=false)
    {
        if(!Ornate)return;
        constexpr int Sides=12;
        const double Own=Tau*Stray(Heel,3);
        auto& Mesh=Kit.Art(Id);
        auto Spot=[&](int K,double Y)
        {
            const double A=K*Tau/Sides,Girth=R*(1.+.025*cos(2.*A+Own)+.022*cos(3.*A+2.*Own));
            return Kit.At(V(Heel.X+Girth*cos(A),Y,Heel.Z+Girth*sin(A)));
        };
        const int Skin=Mesh.P.Num();
        for(int K=0;K<=Sides;++K)
        {
            const double A=K*Tau/Sides;
            const V Out=Kit.Heading.RotateVector(V(cos(A),0.,sin(A)));
            const Paint Tone=Tint(Bark,1.+.16*sin(A));
            Mesh.Vertex(Spot(K,Heel.Y),Out,Tone);
            Mesh.Vertex(Spot(K,End),Out,Tone);
            if(!K)continue;
            const int At=Skin+2*K-2;
            Facet(Mesh,At,At+1,At+3);
            Facet(Mesh,At,At+3,At+2);
        }
        // The wood is pale under the bark and darkens toward the heart.
        for(double S:{1.,-1.})
        {
            if(S<0. && !Both)break;
            const double Y=S>0.?End:Heel.Y;
            const V Out=Kit.Heading.RotateVector(V(0.,S,0.));
            const int Core=Mesh.P.Num();
            Mesh.Vertex(Kit.At(V(Heel.X,Y,Heel.Z)),Out,Tint(Sawn,.86));
            for(int K=0;K<Sides;++K)Mesh.Vertex(Spot(K,Y),Out,Tint(Sawn,1.06));
            for(int K=0;K<Sides;++K)Facet(Mesh,Core,Core+1+K,Core+1+(K+1)%Sides);
        }
    }

    // The loft: a bunk for the night crew, lockers, kit on a low shelf, and the radio.
    // Every piece stands wholly on one length of floor, so it goes when that does.
    void LoftFittings()
    {
        constexpr double L=LoftZ;
        const int Bunk=Add(Part::Prop,{LoftFloor[1]},110),Locker=Add(Part::Prop,{LoftFloor[2]},130);
        const int Desk=Add(Part::Prop,{LoftFloor[2]},110),Shelf=Add(Part::Prop,{LoftFloor[3]},110);
        Mass(Bunk,V(52,-534,L),V(262,-442,L+34.),PlankB);
        Mass(Locker,V(-394,-228,L),V(-352,-132,L+176.),Boards[2]);
        for(double X:{-330.,-196.})Mass(Desk,V(X,26,L),V(X+46.,74,L+68.),PlankB);
        Mass(Desk,V(-336,22,L+68.),V(-144,75,L+75.),Walnut);
        Mass(Shelf,V(240,-112,L),V(275,70,L+86.),Walnut);
        Stool(Desk,V(-240,-14,L),Red);
        if(!Ornate)return;

        const V Rise=V::UpVector,Front=Trail.Out;
        Trim(Bunk,V(258,-537,L),V(267,-439,L+88.),Deep);
        Trim(Bunk,V(47,-537,L),V(55,-439,L+58.),Deep);
        for(int K=0;K<3;++K)
        {
            Trim(Bunk,V(60.+K*66.,-443,L+7.),V(120.+K*66.,-439,L+28.),K==1?Red:Boards[0]);
            Knob(Bunk,V(90.+K*66.,-439,L+18.),V::RightVector,2.6);
        }
        const V Along=V::ForwardVector,Beside=V::RightVector;
        Cushion(Bunk,V(156.5,-488,L+34.),Along,Beside,FVector2D(101.5,45),13.,FVector2D(3,3),Ivory);
        Cushion(Bunk,V(124.3,-487,L+45.),Along,Beside,FVector2D(69.7,47),8.,FVector2D(3,4),Cloth[0]);
        for(double X:{82.5,170.5})Cushion(Bunk,V(X,-487,L+45.),Along,Beside,FVector2D(6.5,47.6),8.7,FVector2D(.3,4),Ivory);
        Ball(Bunk,V(227,-488,L+52.),V(21,34,9),Snow,10);

        for(int K=0;K<3;++K)
        {
            const double Y=-228.+K*32.;
            Trim(Locker,V(-353,Y+1.5,L+8.),V(-348.6,Y+30.5,L+170.),K==1?Red:Boards[0]);
            for(double Z:{142.,150.,158.})Trim(Locker,V(-349,Y+8.,L+Z),V(-347.8,Y+24.,L+Z+3.),Walnut);
            Knob(Locker,V(-348.6,Y+25.,L+90.),V::ForwardVector,2.4);
        }
        Helmet(Locker,V(-374,-206,L+182.));
        Cushion(Locker,V(-374,-158,L+175.8),Along,Beside,FVector2D(16,20),18.,FVector2D(3,3),Cloth[1]);
        Cushion(Locker,V(-374,-158,L+175.8),Along,Beside,FVector2D(16.6,4),18.7,FVector2D(3,.3),Ivory);

        for(double X:{-330.,-196.})for(int K=0;K<3;++K)
        {
            Trim(Desk,V(X+3.,23,L+5.+K*21.),V(X+43.,27,L+23.+K*21.),K==1?Boards[0]:Honey);
            Knob(Desk,V(X+23.,23,L+14.+K*21.),Front,2.4);
        }
        // The set, its microphone, the log of the day's calls and a lamp to write by.
        Trim(Desk,V(-318,42,L+75.),V(-254,70,L+112.),Deep);
        Trim(Desk,V(-315,40.4,L+79.),V(-257,43,L+108.),Iron);
        for(double X:{-303.,-281.})Disc(Desk,V(X,40,L+97.),Front,8.,0.,Lit,16);
        for(int K=0;K<4;++K)Disc(Desk,V(-306.+K*13.,40,L+84.),Front,3.4,0.,K==1?Red:Brass,10);
        Rod(Desk,V(-258,66,L+110.),V(-252,66,L+168.),1.1,Iron,4);
        Rod(Desk,V(-232,46,L+75.),V(-236,38,L+98.),1.4,Iron,4);
        Ball(Desk,V(-236.4,37,L+101.),V(4.8),Iron,6);
        Trim(Desk,V(-216,30,L+75.),V(-178,58,L+77.4),Ivory);
        Trim(Desk,V(-198,29.6,L+75.),V(-195,58.4,L+78.),Red);
        // Its brass stem rises out of a turned foot, goes half way round an oval and comes down
        // over the neck of the lamp, where it is a little thicker to cover that.
        const V Stand(-158,64,L+75.);
        Turned(Desk,Stand,Rise,12,{{0.,5.6,Tint(Brass,.7)},{1.2,5.5,Tint(Brass,1.15)},{2.6,3.5,Brass},{4.4,2.1,Brass},{7.,1.6,Brass}},0.,true);
        constexpr int Bends=10;
        Tube(Desk,Bends,6,[&](int J)
        {
            if(J==0)return FKnot{Stand+V(0,0,6),1.6};
            if(J==Bends)return FKnot{Stand+V(0,-15,40),1.9};
            const double A=(J-1)*UE_DOUBLE_PI/(Bends-2);
            return FKnot{Stand+V(0,7.5*cos(A)-7.5,42.5+5.5*sin(A)),J<Bends-1?1.6:1.75};
        },Brass);
        Lamp(Desk,V(-158,49,L+118.),2,8);

        // The chart of the runs and the weather glass hang on the wall over it.
        const int Chart=LoftParty[0];
        Trim(Chart,V(-318,71,L+128.),V(-196,77,L+206.),Walnut);
        Patch(Chart,V(-313,70.6,L+133.),V(-201,70.6,L+133.),V(-201,70.6,L+201.),V(-313,70.6,L+201.),Front,Cold);
        const double Peaks[][3]={{-286.,26.,48.},{-250.,36.,61.},{-222.,20.,39.}};
        for(int K=0;K<3;++K)
        {
            const double X=Peaks[K][0],Half=Peaks[K][1],High=Peaks[K][2],Y=70.-K*.5,Z=L+133.;
            const V Slope[]={V(X,Y,Z+High),V(X-Half,Y,Z),V(X+Half,Y,Z)};
            const V Peak[]={V(X,Y-.3,Z+High),V(X-Half*.34,Y-.3,Z+High*.66),V(X,Y-.3,Z+High*.76),V(X+Half*.34,Y-.3,Z+High*.66)};
            Cut(Chart,Slope,Front,Boards[K%2+1]);
            Cut(Chart,Peak,Front,Snow);
        }
        // The glass has a rolled brass bezel, with the dial set back in it.
        Turned(Chart,V(-162,76,L+166.),Front,18,{{0.,23.6,Tint(Brass,.7)},{3.2,22.8,Brass},{4.8,20.4,Tint(Brass,1.2)},{3.2,18.,Brass},{1.2,17.6,Tint(Brass,.6)},
            {1.2,17.6,Ivory},{1.2,0.,Ivory}});
        Spar(Chart,V(-164,74,L+162.),V(-152,74,L+176.),1.4,.8,Red,Front);

        Trim(Shelf,V(236,-116,L+86.),V(276,74,L+93.),Honey);
        for(int Row=0;Row<2;++Row)
        {
            const double Z=L+10.+Row*39.;
            Trim(Shelf,V(237,-110,Z-5.),V(242,68,Z),Honey);
            for(int K=0;K<5;++K)
            {
                const double Y=-91.+K*35.,Tall=17.+(K*3+Row*2)%4*4.;
                Trim(Shelf,V(237.6,Y-14.,Z),V(242,Y+14.,Z+Tall),(K+Row)%3==0?Red:(K+Row)%3==1?Ivory:Cloth[0]);
            }
        }
        for(int K=0;K<2;++K)Hoop(Shelf,V(251,-88,L+97.+K*7.),Rise,13.-K,4.,K?Cloth[0]:Rope,12,4);
        // A flask with a brass cup.
        Turned(Shelf,V(251,-28,L+93.),Rise,10,{{0.,8.,Red},{23.,8.,Red},{23.,7.3,Tint(Brass,.7)},{29.4,6.6,Brass},{31.,5.,Tint(Brass,1.15)},{31.,0.,Brass}});
        Trim(Shelf,V(241,14,L+93.),V(261,58,L+108.),Ivory);
        Trim(Shelf,V(240.4,32,L+92.),V(261.6,40,L+108.7),Red);

        // A rug between the two doors.
        const int Rug=LoftFloor[3];
        Trim(Rug,V(46,-198,L),V(218,-14,L+1.8),Cloth[0]);
        Trim(Rug,V(55,-189,L),V(209,-23,L+2.4),Ivory);
        Trim(Rug,V(63,-181,L),V(201,-31,L+3.),Boards[2]);
        for(int K=0;K<3;++K)
        {
            const double Y=-156.+K*50.;
            Patch(Rug,V(76,Y,L+3.6),V(132,Y-22.,L+3.6),V(188,Y,L+3.6),V(132,Y+22.,L+3.6),Rise,K==1?Red:Cloth[0]);
        }
    }

    // A lounger, its head to the back of the deck. A crouched player fits behind it.
    void Lounger(double Y,const Paint& Tone)
    {
        constexpr double L=LoftZ;
        const int Id=Add(Part::Prop,{Deck[3]},110);
        const FQuat Lean(V::RightVector,.75);
        const V Back(47,Y,L+62.);
        Body(Id,V(74,Y-30.,L),V(206,Y+30.,L+42.));
        Kit.Solid(Id,Back,V(39,30,3),PlankC,Lean);
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            Trim(Id,V(70,Y+S*30.-2.5,L+28.),V(208,Y+S*30.+2.5,L+39.),Red);
            for(double X:{78.,190.})Trim(Id,V(X,Y+S*28.-3.,L),V(X+9.,Y+S*28.+3.,L+32.),Walnut);
            Spar(Id,V(34,Y+S*25.,L+73.),V(44,Y+S*25.,L),3,3,Walnut);
        }
        // A stuffed seat with three bands sewn round it, and a back and a pillow to match.
        Cushion(Id,V(140,Y,L+30.),V::ForwardVector,V::RightVector,FVector2D(64,27),14.,FVector2D(4,4),Tone);
        for(double X:{103.,141.,179.})
            Cushion(Id,V(X,Y,L+30.),V::ForwardVector,V::RightVector,FVector2D(5,27.5),14.7,FVector2D(.4,4),Ivory);
        const V Down=Lean.GetAxisX(),Across=Lean.GetAxisY(),Front=Lean.GetAxisZ();
        Cushion(Id,Back+Front*2.8,Down,Across,FVector2D(36,27),7.,FVector2D(3,3),Tone);
        Cushion(Id,Back+Front*8.6-Down*23.,Down,Across,FVector2D(10,20),7.4,FVector2D(3.4,4),Ivory);
    }
    // A striped parasol through a round table. Its hem is well over anyone's head.
    void Parasol(V Foot)
    {
        const int Id=Add(Part::Prop,{Deck[3]},110);
        Body(Id,Foot+V(-5,-5,0),Foot+V(5,5,310));
        Body(Id,Foot+V(-27,-27,64),Foot+V(27,27,72));
        if(!Ornate)return;

        constexpr int Gores=8;
        constexpr double Reach=106.,Hem=271.,Top=315.;
        const V Rise=V::UpVector,Peak=Foot+V(0,0,Top);
        Rod(Id,Foot,Foot+V(0,0,Top+2.),3.8,PlankC,8);
        Spun(Id,Foot,Rise,0.,9.,29.,24.,Gneiss,18);
        Disc(Id,Foot+V(0,0,9),Rise,24.,0.,Gneiss,18);
        // The table has a rounded edge. It is broad, so it needs the most sides.
        Turned(Id,Foot,Rise,30,{{65.,0.,Walnut},{65.,36.6,Walnut},{65.,36.6,Tint(Honey,.8)},{67.,38.,Honey},{70.4,38.,Tint(Honey,1.1)},{72.,36.8,Tint(Honey,1.18)},
            {72.,36.8,PlankC},{72.,0.,PlankC}});
        for(double S:{-1.,1.})
        {
            // Two mugs of something dark and hot.
            const Paint& Glaze=S>0.?Red:Ivory;
            Turned(Id,Foot+V(S*17.,S*11.,72),Rise,12,{{0.,3.9,Tint(Glaze,.8)},{9.6,4.6,Glaze},{10.2,4.1,Tint(Glaze,1.1)},{8.4,3.8,Tint(Glaze,.6)},{8.4,3.8,Soot},{8.4,0.,Soot}});
        }
        for(int K=0;K<Gores;++K)
        {
            // The canvas sags a little between its ribs, and a scalloped flap hangs from its hem,
            // no lower than 15 cm below their ends.
            const V Ribs[]={Compass(K*Tau/Gores)*Reach-Rise*(Top-Hem),Compass((K+1)*Tau/Gores)*Reach-Rise*(Top-Hem)};
            const V Dir=Compass((K+.5)*Tau/Gores),Slope=Dir*.41+Rise*.912;
            const Paint& Tone=K%2?Ivory:Cloth[0];
            auto Canvas=[&](double T,int I){return Peak+FMath::Lerp(Ribs[0],Ribs[1],.5*I)*T-Slope*(I==1?5.*T:0.);};
            for(double Side:{1.,-1.})
            {
                static constexpr double Rows[]={.04,.36,.7,1.};
                Soft(Id,3,2,Slope*Side,[&](int J,int I){return Canvas(Rows[J],I)-Rise*(Side<0.?1.6:0.);},
                    [&](int,int I){return Tint(Tone,(Side<0.?.84:1.)*(I==1?.94:1.04));});
                Soft(Id,1,2,Dir*Side,[&](int J,int I){return Canvas(1.,I)-Rise*(J?I==1?10.4:6.:0.);},[&](int J,int){return Tint(Tone,J?.88:1.);});
            }
            Tube(Id,1,3,[&](int J){return FKnot{Peak+(J?Ribs[0]-Rise*3.:-Rise*7.),1.2};},Walnut);
        }
        Turned(Id,Foot,Rise,12,{{Top-22.,44.,Shade},{Top-10.,38.,Mix(Snow,Shade,.3)},{Top+1.,20.,Snow},{Top+8.,6.,Snow}});
        Ball(Id,Foot+V(0,0,Top+9.),V(8,8,7),Red,8);
    }

    // The sun deck. Seats are drawn up to the fire at the back, loungers look out over the
    // trail, and the roundel on the boards is what anyone gliding in will steer for.
    void SunDeck()
    {
        constexpr double L=LoftZ;
        const V Rise=V::UpVector;
        const int Settle=Add(Part::Prop,{Deck[0]},110),Seats=Add(Part::Prop,{Deck[0]},110);
        const int Crates=Add(Part::Prop,{Deck[3]},140),Scope=Add(Part::Prop,{Deck[3]});
        Mass(Settle,V(-404,292,L+34.),V(-360,430,L+43.),PlankC);
        for(double Y:{304.,398.})Mass(Settle,V(-400,Y,L),V(-366,Y+20.,L+34.),Walnut);
        Stool(Seats,V(-196,332,L),Cloth[1]);
        Stool(Seats,V(-248,382,L),Cloth[0]);
        Mass(Crates,V(216,456,L),V(282,522,L+62.),Boards[1]);
        Mass(Crates,V(224,464,L+62.),V(272,512,L+102.),PlankC);
        Body(Scope,V(236,582,L),V(256,602,L+132.));
        Lounger(606.,Cloth[0]);
        Lounger(730.,Cloth[1]);
        Parasol(V(-28,668,L));
        if(!Ornate)return;

        Badge(Deck[1],V(120,285,L+2.2),V::RightVector,-V::ForwardVector,130.);
        const V Along=V::ForwardVector,Beside=V::RightVector;
        Cushion(Settle,V(-382.5,325,L+43.),Along,Beside,FVector2D(20.5,27),6.6,FVector2D(3,3),Red);
        Cushion(Settle,V(-382.5,323,L+43.),Along,Beside,FVector2D(21.1,5),7.3,FVector2D(3,.3),Ivory);
        Cushion(Settle,V(-383,392,L+43.),Along,Beside,FVector2D(15,20),13.,FVector2D(4,5),Cloth[0]);

        for(double Y:{466.,504.})Trim(Crates,V(213.6,Y,L),V(284.4,Y+8.,L+64.),Ivory);
        Trim(Crates,V(222,485,L+62.),V(274,491,L+104.),Red);
        Badge(Crates,V(215.2,489,L+31.),-V::RightVector,Rise,14.);
        Hoop(Crates,V(248,488,L+107.),Rise,14.,4.2,Rope,12,4);

        // A brass glass on a tripod, trained on the foot of the run.
        const V Eye(246,592,L+122.),Aim=V(1.,-.12,.09).GetSafeNormal();
        for(int K=0;K<3;++K)
        {
            const double A=K*Tau/3.+.5;
            Tube(Scope,1,5,[&](int J){return FKnot{J?V(246.+cos(A)*24.,592.+sin(A)*24.,L):V(246,592,L+110.),J?2.6:2.1};},Honey);
        }
        Spun(Scope,V(246,592,L+104.),Rise,0.,14.,4.,6.,Iron,6);
        // An iron eyepiece, a beaded brass tube, and a hood round the glass.
        Turned(Scope,Eye,Aim,14,{{-34.,0.,Iron},{-33.6,3.6,Iron},{-26.,3.1,Iron},{-26.,3.1,Brass},{-25.6,5.8,Brass},{-23.6,5.3,Brass},{18.,5.5,Brass},
            {18.,5.5,Deep},{18.4,7.2,Deep},{33.6,7.4,Deep},{34.4,6.,Deep},{34.,6.,Cold},{34.4,0.,Cold}});
    }

    // Ploughed snow in two helpings, to crouch behind. A pole marks it in a storm.
    void Berm(V Foot,double Angle,double Half)
    {
        const int Id=Add(Part::Prop,{},180);
        const FSide F(Foot,Angle);
        Body(Id,F,V(-30,20.-Half,-10),V(30,Half-20.,32));
        Body(Id,F,V(-24,-.5*Half,32),V(24,.5*Half,78));
        if(!Ornate)return;
        Drift(Id,F(0,-Half,-5),F(0,Half,-5),46,58,2,ESnow::Heap);
        Pole(Id,F(3,Half*.4,48),2.6,36.,3,7);
        Cap(Id,F(3,Half*.4,156),5.,6.);
    }
    // Somebody had an hour to spare between calls.
    void Snowman(V Foot,double Angle)
    {
        const int Id=Add(Part::Prop);
        const FSide F(Foot,Angle);
        const V Rise=V::UpVector;
        Body(Id,F,V(-24,-24,-10),V(24,24,86));
        Body(Id,F,V(-14,-14,86),V(14,14,120));
        if(!Ornate)return;
        // Three balls packed into one body, bluer where they meet, and a knitted cap with a
        // rolled brim.
        const Paint Fold=Mix(Snow,Shade,.75),Carrot(0xff8a2c,.7f);
        Turned(Id,F(0,0,0),Rise,18,{{-6.,0.,Shade},{0.,22.,Shade},{11.,33.6,Fold},{25.,36.,Snow},{40.,32.,Snow},{50.,22.8,Fold},{57.,24.4,Snow},
            {69.,26.,Snow},{82.,21.4,Snow},{89.,14.4,Fold},{95.,15.8,Snow},{104.,17.,Snow},{112.,15.8,Snow}});
        Turned(Id,F(0,0,111),Rise,18,{{-1.2,16.,Ivory},{-.4,18.4,Ivory},{2.8,18.8,Ivory},{4.,16.4,Ivory},{4.,16.4,Red},{10.,13.8,Red},{14.4,6.8,Red},{15.6,0.,Red}});
        Hoop(Id,F(0,0,88),Rise,15.,4.8,Cloth[0],18);
        Spar(Id,F(17,8,88),F(26,13,58),5.,2.,Cloth[0],F.Out);
        Turned(Id,F(14,0,103),F.Out,7,{{0.,3.9,Tint(Carrot,.8)},{8.,2.9,Carrot},{20.,0.,Carrot}});
        for(double S:{-1.,1.})
        {
            Ball(Id,F(15.4,S*5.6,107.6),V(2.2),Soot,6);
            Rod(Id,F(2,S*21.,76),F(10,S*50.,97),1.9,Walnut,4);
            Rod(Id,F(8,S*42.,91),F(17,S*52.,86),1.3,Walnut,4);
        }
        for(double Up:{58.,68.,78.})Ball(Id,F(25,0,Up),V(2.6),Deep,6);
    }
    // One pole of the gate that the footpath runs through.
    int GateMast(double Y)
    {
        const int Id=Add(Part::Prop,{},130);
        const V Foot(1150,Y,0);
        Body(Id,Foot+V(-8,-8,-20),Foot+V(8,8,334));
        if(!Ornate)return Id;
        Pole(Id,Foot-V(0,0,2),6.5,56.,6,10);
        Cap(Id,Foot+V(0,0,334),11.,13.);
        Drift(Id,Foot+V(-2,-34,-3),Foot+V(2,34,-3),32,34,1,ESnow::Heap);
        Streamer(Id,Foot+V(0,0,306),112,13,Cloth[Y>0.?1:0]);
        return Id;
    }

    // Cover on every side of the house, none of it nearer than arm's length to a way in.
    void Yard()
    {
        const int Wood=Add(Part::Prop,{},110),Rack=Add(Part::Prop,{},130);
        Body(Wood,V(330,654,-10),V(678,804,112));
        Mass(Rack,V(552,-798,-10),V(566,-582,92),Boards[2]);
        Sled(Add(Part::Prop,{},130),FSide(V(890,720,0),2.2),Cloth[0]);
        Snowman(V(655,-515,0),.45);
        Berm(V(930,-500,0),-.35,130.);
        Berm(V(985,400,0),.35,130.);
        Berm(V(-770,-170,0),UE_DOUBLE_PI+.2,125.);
        Berm(V(220,1040,0),Quarter+.3,120.);
        if(!Ornate)return;

        // Logs kept dry below the landing, cut ends to the +Y side. Their other ends are lost in the
        // heap. The last log of each row lies along the street in full, and is sawn at both ends.
        Trim(Wood,V(332,656,-4),V(674,786,103),Walnut);
        for(int Row=0;Row<4;++Row)
        {
            const double Z=15.+Row*27.;
            for(int K=0;K<10-Row%2;++K)
            {
                const double X=347.+K*34.5+Row%2*17.,End=806.+(K*5+Row*3)%4*2.5;
                Billet(Wood,V(X,End-37.,Z),End,16.-.2*((3*K+5*Row)%4),Walnut,(K+Row)%3?PlankC:PlankA);
            }
            Billet(Wood,V(671,654.6,Z),804.,14.,Row%2?PlankB:Walnut,PlankC,true);
        }

        // Skis that belong to whoever is indoors. The rack faces the street, beside the
        // shopfront and not before it.
        const FSide Show(V(566,-690,0),0.),Weather(V(552,-690,0),V(-1,0,0),V(0,1,0));
        for(double A:{-106.,0.,106.})Trim(Rack,Show,V(-19,A-5.,-10),V(3,A+5.,166),Walnut);
        for(double Up:{58.,150.})Trim(Rack,Show,V(-2,-111,Up),V(11,111,Up+9.),Red);
        for(double A:{-102.,4.})Saltire(Rack,Weather,A,A+98.,8.,86.,1.2,4.4,Red);
        const Paint* Tones[]={&Red,&Cloth[0],&Boards[0],&Ivory,&Cloth[1]};
        for(int K=0;K<8;++K)
        {
            if(K==2)continue;
            const double A=-93.+K*26.6;
            for(double S:{-5.6,5.6})Ski(Rack,Show(21,A+S,2),Show(13,A+S,178.+K*7%4*8.),Show.Out,*Tones[K%5]);
            if(K%3==0)Rod(Rack,Show(27,A+13.,0),Show(13,A+13.,134),1.4,Iron,4);
        }
        Trim(Rack,V(548,-803,92),V(566,-577,99),Deep);
        Drift(Rack,V(556,-801,99),V(556,-579,99),12,12,2);
    }

    // A slack line between two posts, with lamps or bunting on it. It falls with either.
    void Festoon(int First,int Second,V From,V To,double Sag,int Count,bool Bunting)
    {
        const int Id=Kit.Tether(First,Second);
        if(!Ornate)return;
        constexpr int Links=10;
        auto Hang=[&](double T){return FMath::Lerp(From,To,T)-V(0,0,4.*Sag*T*(1.-T));};
        Tube(Id,Links,3,[&](int J){return FKnot{Hang(double(J)/Links),1.3};},Rope);
        if(!Bunting)
        {
            for(int K=0;K<Count;++K)
            {
                const V Heart=Hang((K+1.)/(Count+1.))-V(0,0,11);
                // A round bulb, brightest about its middle, in a dark iron collar that the line
                // runs through.
                const Paint Bulb(K%2?0xffd070u:Coat.Lamp,.4f,0.f,2.f);
                Turned(Id,Heart,V::UpVector,10,{{-7.6,0.,Tint(Bulb,.9)},{-6.1,3.7,Tint(Bulb,.95)},{-2.9,6.,Bulb},{1.3,6.4,Tint(Bulb,1.08)},{5.6,4.4,Tint(Bulb,.78)}},0.,true);
                Turned(Id,Heart,V::UpVector,10,{{4.8,4.9,Tint(Iron,.6)},{6.4,5.3,Tint(Iron,1.6)},{12.,2.,Iron}},0.,true);
                if(K%2==0)Kit.Kindle(Id,Kit.At(Heart),8.,Coat.Lamp);
            }
            return;
        }
        // The knots are still and the tips are loose.
        auto& Flags=Kit.Ribbon(Id);
        const V Along=(To-From).GetSafeNormal2D(),Normal=Kit.Heading.RotateVector(V::UpVector^Along);
        const Paint* Tones[]={&Red,&Ivory,&Cloth[0],&Boards[0]};
        for(int K=0;K<Count;++K)
        {
            const V Knot=Hang((K+.5)/Count);
            const int N=Flags.P.Num();
            Paint Dyed=*Tones[K%4];
            Dyed.Rough=0.f;
            Flags.Vertex(Kit.At(Knot-Along*13.),Normal,Dyed);
            Flags.Vertex(Kit.At(Knot+Along*13.),Normal,Dyed);
            Dyed.Rough=.42f;
            Flags.Vertex(Kit.At(Knot-V(0,0,27)),Normal,Dyed);
            Flags.Tri(N,N+1,N+2);
        }
    }
    // Lamps cross the deck from the chimney, and lead down to it over the front stair.
    void Strings()
    {
        const V Mast(282,782,LoftZ+312.);
        const int Near=GateMast(-260.),Far=GateMast(260.);
        Rod(Stack,V(-259,221,702),V(-246,234,702),2.4,Iron,5);
        Festoon(Stack,Corner,V(-248,232,701),Mast,34.,7,false);
        Festoon(Roof[1][2],Corner,Pitch(1).At(524.,498.,10.),Mast,22.,5,false);
        Festoon(Near,Far,V(1150,-260,317),V(1150,260,317),24.,13,true);
    }

    // A chest for every room, each with a way in from the street and one from the back. A
    // raised chest stands over clear ground, so it has somewhere to fall.
    void Sockets()
    {
        constexpr double L=LoftZ,R=RestZ;
        // The hall.
        Kit.Chest(V(-345,-100,0),0.);
        Kit.Walk({V(1620,0,0),V(640,-90,0),V(-203,-100,0)});
        Kit.Walk({V(900,-1200,0),V(150,-715,0),V(-210,-715,0),V(-210,-330,0),V(-203,-100,0)});
        // The sled bay.
        Kit.Chest(V(150,700,0),-Quarter);
        Kit.Walk({V(1620,0,0),V(760,200,0),V(150,220,0),V(150,558,0)});
        Kit.Walk({V(-160,1250,0),V(-160,788,0),V(-160,640,0),V(0,558,0),V(150,558,0)});
        // The crew loft, by the front stair and the gallery or by the crew stair and the deck.
        Kit.Chest(V(-330,-430,L),0.,LoftFloor[0]);
        Kit.Walk({V(1620,0,0),V(900,140,0),V(LowX,215,0),V(LowX,FootY,0),V(LowX,TurnY,R),V(LowX,725,R),V(HighX,725,R),
            V(HighX,TurnY,R),V(HighX,FootY,L),V(HighX,-230,L),V(180,-230,L),V(-188,-430,L)});
        Kit.Walk({V(-1300,CrewY,0),V(CrewX,CrewY,0),V(AftX,CrewY,L),V(-300,CrewY,L),V(40,330,L),V(40,20,L),V(-188,-430,L)});
        // The sun deck.
        Kit.Chest(V(-330,690,L),0.,Deck[2]);
        Kit.Walk({V(1620,0,0),V(900,140,0),V(LowX,215,0),V(LowX,FootY,0),V(LowX,TurnY,R),V(LowX,725,R),V(HighX,725,R),
            V(HighX,TurnY,R),V(HighX,FootY,L),V(HighX,215,L),V(180,215,L),V(-100,480,L),V(-188,690,L)});
        Kit.Walk({V(-1300,CrewY,0),V(CrewX,CrewY,0),V(AftX,CrewY,L),V(-188,CrewY,L),V(-188,690,L)});
    }

    // A panel can only rest on one that has been made, so the house goes up from the ground.
    void Build()
    {
        GroundFloor();
        Chimney();
        UpperFloors();
        CrewLoft();
        Gables();
        Roofs();
        Dormer();
        Beacon();
        LeanTo();
        FrontStair();
        CrewStair();
        HallFittings();
        BayFittings();
        LoftFittings();
        SunDeck();
        Yard();
        Strings();
        Sockets();
    }
};
}

void ChaletClub(FNightLandscape& Site,FVector Origin,double Yaw,int Edition)
{
    ChaletClubArt::FClub(Site,Origin,Yaw,Edition).Build();
}
}
