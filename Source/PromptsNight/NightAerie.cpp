#include "NightAerie.h"
#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// Plan, in local centimetres from the telescope pier. The footpath and the main
// door are at +X. The pier stands 320 cm behind the middle of the lot.
//
//   ground  ski watch, an octagon        doors in front, behind and to the shed
//           sled shed on the +Y side     its own door, under the porch
//   345     orrery room                  inner stair, terrace, toboggan run
//           terrace over the shed        front stair
//   690     dome and gallery             inner stair, terrace stair
//
// A stone pier rises through all three floors to carry the telescope, and the
// clock drive that turns it runs up the side. Bring down the foot of the pier
// and the telescope goes with it. Walls carry floors, floors carry the next
// walls, and each leaf of the dome stands on the two bays of drum below it.
//
// Panels, collision, supports, sockets and walks never depend on whether this
// process can draw. Only trim is skipped on a headless server.
namespace ShoalArt
{
namespace AerieArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Tau=UE_DOUBLE_TWO_PI,Eighth=Tau/8.,Facet=Tau/16.;
// Finished floors, the depth of a floor, and where the dome springs from.
constexpr double Loft=345.,Summit=690.,Deep=24.,Spring=980.;
// Radius of the dome at its corners, half the width of the slit and its bearing.
constexpr double Sweep=528.,Slit=118.,Bearing=Eighth;
constexpr double Setback=320.;

const Paint Granite(0x7b779b,.88f),Gneiss(0x565178,.9f),Quoin(0xb7b1cb,.86f);
const Paint Larch(0xc67a42,.76f),Deal(0xb0693f,.78f),Cedar(0x9c5637,.8f),Walnut(0x56303c,.74f),Cream(0xffe8c2,.82f);
const Paint Night(0x2a46a8,.6f),Midnight(0x1c2b6d,.7f),Gold(0xffdc8c,.36f,.28f,.5f),Thread(0x9db4ee,.6f,0.f,.12f);
const Paint Copper(0xd67f4b,.38f,.42f),Penny(0xa9553a,.44f,.38f),Brass(0xffbe4a,.32f,.52f,.16f);
const Paint Patina[]={Paint(0x3fa791,.5f,.2f),Paint(0x55bba2,.5f,.2f),Paint(0x338f83,.5f,.2f),Paint(0x6bcab0,.52f,.18f)};
const Paint Snow(0xf3f8ff,.9f),Shade(0xc0d0f1,.88f),Ice(0xa5e6ff,.14f,.05f,.34f);
const Paint Amber(0xffb148,.31f,.2f,.72f),Ember(0xff6a30,.4f,0.f,1.f),Coral(0xef5b46,.66f),Lens(0x8fe4ff,.1f,.1f,.5f);

// The figures the watch steers home by: the Skier, the Whale and the Kite. Each
// star is a place on the board and a size.
struct FSign
{
    double Stars[8][3];
    int Lines[8][2];
    int Count,Links;
};
constexpr FSign Signs[]={
    {{{-.92,-.62,.7},{-.34,-.5,.55},{.02,-.04,.9},{-.2,.4,.6},{.1,.86,1.},{.46,.22,.6},{.94,-.3,.75}},
     {{0,1},{1,2},{2,3},{3,4},{2,5},{5,6}},7,6},
    {{{-.95,.02,.7},{-.55,.5,.6},{.05,.62,.95},{.5,.2,.65},{.2,-.42,.55},{-.5,-.5,.75},{.86,.72,.85},{.96,-.06,.6}},
     {{0,1},{1,2},{2,3},{3,4},{4,5},{5,0},{3,6},{3,7}},8,8},
    {{{-.1,.95,1.},{-.52,.28,.6},{.4,.34,.65},{.02,-.3,.8},{.3,-.62,.45},{.06,-.9,.6}},
     {{0,1},{0,2},{1,3},{2,3},{3,4},{4,5}},6,6}};

// How snow lies on the line it follows: rolled over an edge, heaped on open ground, or
// blown against a wall.
enum class ESnow : uint8 { Roll, Heap, Bank };
// One place on the outline of a turned piece: how far up its axle, how far out from it
// and its paint. The same place twice running leaves a sharp edge there.
struct FTurn
{
    double Up,Out;
    Paint Tone;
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

// A wall seen from outside. X is out from Foot, Y runs along it and Z is up.
struct FFace
{
    V Foot;
    FQuat Q;
    FFace(V Base,double Angle):Foot(Base),Q(V::UpVector,Angle){}
    V operator()(double Away,double Along,double Up) const {return Foot+Q.RotateVector(V(Away,Along,Up));}
    V Out() const {return Q.GetAxisX();}
    V Side() const {return Q.GetAxisY();}
};
// An opening in the middle of a wall. With its sill at the foot it is a doorway.
struct FGap {double Half=0.,Sill=0.,Head=0.;};

struct FAerie
{
    using FRim=TArray<V,TInlineAllocator<8>>;
    FNightBuild Kit;
    const bool Ornate;
    FRandomStream Frost;    // ornament only
    const FFace Plan;       // for anything square to the path

    // Index 0 of a pair is the -Y side. Faces count from +X towards +Y. Floors
    // come in four: front -Y, front +Y, back -Y and back +Y.
    int DoorJamb[2]={},DoorHead=0,Ground[8]={},Upper[8]={},Pier[2]={};
    int LowFloor[4]={},HighFloor[4]={},Walkway[4]={},Rails[8]={},Drum[8]={},Leaves[8]={};
    int Shed[6]={},Terrace[2]={},Porch=0,PorchPosts=0,Bell=0;

    FAerie(FNightLandscape& Site,V Origin,double Yaw)
        :Kit(Site,Origin+FQuat(V::UpVector,Yaw).RotateVector(V(-Setback,0,0)),Yaw),
         Ornate(FApp::CanEverRender()),Frost(51907),Plan(V::ZeroVector,0.){}

    static double Way(int K){return K?1.:-1.;}
    static FFace Bay(int K){return FFace(V::ZeroVector,K*Eighth);}
    // One of the sixteen flats of the drum and the dome.
    static FFace Flat(int I){return FFace(V::ZeroVector,(I+.5)*Facet);}

    // Structure, from any two opposite corners in the space of a face.
    void Mass(int Id,const FFace& F,V Lo,V Hi,const Paint& Tone)
    {
        const V Mid=(Lo+Hi)*.5;
        Kit.Solid(Id,F(Mid.X,Mid.Y,Mid.Z),((Hi-Lo)*.5).GetAbs(),Tone,F.Q);
    }
    void Wall(int Id,const FFace& F,double Within,double Skin,double Half,double Lo,double Hi,FGap Gap,const Paint& Tone)
    {
        if(Gap.Half<=0.)
        {
            Mass(Id,F,V(Within,-Half,Lo),V(Skin,Half,Hi),Tone);
            return;
        }
        for(double S:{-1.,1.})Mass(Id,F,V(Within,S*Gap.Half,Lo),V(Skin,S*Half,Hi),Tone);
        Mass(Id,F,V(Within,-Gap.Half,Gap.Head),V(Skin,Gap.Half,Hi),Tone);
        if(Gap.Sill>Lo)Mass(Id,F,V(Within,-Gap.Half,Lo),V(Skin,Gap.Half,Gap.Sill),Tone);
    }

    // Ornament from here down.
    void Trim(int Id,const FFace& F,V Lo,V Hi,const Paint& Tone,FQuat Lean=FQuat::Identity)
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
    // A flat convex cut that faces Out, whichever way its corners are listed.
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
    void Shard(int Id,V P0,V P1,V P2,V Toward,const Paint& Tone)
    {
        const V Rim[]={P0,P1,P2};
        const V Out=((P1-P0)^(P2-P0)).GetSafeNormal();
        Cut(Id,Rim,(Out|Toward)<0.?-Out:Out,Tone);
    }
    void Patch(int Id,V P0,V P1,V P2,V P3,V Toward,const Paint& Tone)
    {
        const V Rim[]={P0,P1,P2,P3};
        const V Out=((P2-P0)^(P3-P1)).GetSafeNormal();
        Cut(Id,Rim,(Out|Toward)<0.?-Out:Out,Tone);
    }
    // What is left of a cut on the far side of an upright plane.
    static FRim Pare(const FRim& Rim,V Side,double Keep)
    {
        FRim Left;
        for(int I=0;I<Rim.Num();++I)
        {
            const V A=Rim[I],B=Rim[(I+1)%Rim.Num()];
            const double Here=(A|Side)-Keep,Next=(B|Side)-Keep;
            if(Here>=0.)Left.Add(A);
            if((Here>=0.)!=(Next>=0.))Left.Add(FMath::Lerp(A,B,Here/(Here-Next)));
        }
        return Left;
    }
    void Hoop(int Id,V Heart,V Axle,double R,double Gauge,const Paint& Tone,int Steps,int Cross=5)
    {
        if(Ornate)Kit.Art(Id).Hoop(Kit.At(Heart),R,Gauge,Tone,Steps,Cross,Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Axle)));
    }
    void Ball(int Id,V Heart,double R,const Paint& Tone,int Steps=12)
    {
        if(Ornate)Kit.Art(Id).Globe(Kit.At(Heart),V(R),Tone,Steps,Kit.Heading);
    }
    void Rod(int Id,V From,V To,double R,const Paint& Tone,int Sides=8)
    {
        if(Ornate)Kit.Rod(Id,From,To,R,Tone,Sides);
    }

    // The rounded work. Each piece is one skin with shared normals, so that the light and
    // the paint run on across it.
    //
    // Spun is turned round an axle, from its foot up, or only part of the way round. The
    // light follows the outline too, except over an edge that is meant to be sharp.
    void Spun(int Id,V Foot,V Axle,int Sides,std::initializer_list<FTurn> Outline,double From=0.,double To=Tau)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Axle));
        const V Base=Kit.At(Foot),Up=Pose.GetAxisZ();
        const FTurn* Step=Outline.begin();
        const int Count=int(Outline.size());
        const bool Whole=To-From>Tau-.01;
        // Which way the outline faces from one step to the next, out and up. A sharp edge
        // has no length, so it has no say.
        auto Facing=[&](int J)
        {
            if(J<0 || J+1>=Count)return FVector2D(0.,0.);
            return FVector2D(Step[J+1].Up-Step[J].Up,Step[J].Out-Step[J+1].Out).GetSafeNormal();
        };
        int Near=0;
        for(int J=0;J<Count;++J)
        {
            const FTurn& Here=Step[J];
            const FVector2D Under=Facing(J-1),Lean=(Under+Facing(J)).GetSafeNormal();
            const bool Point=Here.Out<=0.,Sewn=J>0 && !Under.IsZero();
            const int Far=Mesh.P.Num(),Spots=Point?1:Whole?Sides:Sides+1;
            for(int K=0;K<Spots;++K)
            {
                const V D=Pose.RotateVector(Compass(From+K*(To-From)/Sides));
                Mesh.Vertex(Base+D*Here.Out+Up*Here.Up,Point?Up*(Lean.Y<0.?-1.:1.):D*Lean.X+Up*Lean.Y,Here.Tone);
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
    // A bent piece. Line gives each knot in turn. A last knot without thickness closes it.
    template<class FLine>
    void Tube(int Id,int Steps,int Sides,FLine&& Line,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        V Ahead=(Line(1).At-Line(0).At).GetSafeNormal();
        V Across=(Ahead^(FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
        int Near=0;
        for(int J=0;J<=Steps;++J)
        {
            const FKnot Here=Line(J),Back=Line(FMath::Max(J-1,0)),Fore=Line(FMath::Min(J+1,Steps));
            const V Reach=Fore.At-Back.At,Onward=Reach.GetSafeNormal();
            Across=FQuat::FindBetweenNormals(Ahead,Onward).RotateVector(Across);
            Ahead=Onward;
            const V Beside=Ahead^Across;
            const double Swell=(Fore.R-Back.R)/FMath::Max(.01,Reach.Size());
            const bool Point=J>0 && Here.R<=0.;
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
                const V Out=Across*cos(K*Tau/Sides)+Beside*sin(K*Tau/Sides);
                Mesh.Vertex(Kit.At(Here.At+Out*Here.R),Kit.Heading.RotateVector(Point?Ahead:(Out-Ahead*Swell).GetSafeNormal()),Tone);
            }
            Near=Far;
        }
    }
    // Squared stuff steamed to a curve. Its four edges stay crisp, and each face takes one
    // light from end to end. Level is the way across it that never turns, and Wide is half
    // its breadth there at each share of the way.
    template<class FPath,class FWide>
    void Bent(int Id,int Steps,FPath&& Path,V Level,FWide&& Wide,double Tall,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        V Ends[2][4],Way[2];
        for(int J=0;J<=Steps;++J)
        {
            const double T=double(J)/Steps,Here=FMath::Clamp(T,.01,.99);
            const V Heart=Path(T),Ahead=(Path(Here+.01)-Path(Here-.01)).GetSafeNormal(),Over=(Ahead^Level).GetSafeNormal();
            const V Out[]={Level,Over,-Level,-Over},Edge[]={Level*Wide(T),Over*Tall,Level*-Wide(T),Over*-Tall};
            const int End=J?1:0;
            Way[End]=J?Ahead:-Ahead;
            // One edge of all four faces and then the other. In pairs of a face, the
            // engraver would take them for the staves of a barrel.
            for(int Turn:{3,1})for(int K=0;K<4;++K)
                Mesh.Vertex(Kit.At(Heart+Edge[K]+Edge[(K+Turn)%4]),Kit.Heading.RotateVector(Out[K]),Tone);
            for(int K=0;K<4;++K)
            {
                Ends[End][K]=Heart+Edge[K]+Edge[(K+3)%4];
                if(!J)continue;
                const int A=First+(J-1)*8+K;
                Mesh.Tri(A,A+12,A+4);
                Mesh.Tri(A,A+8,A+12);
            }
        }
        for(int End:{0,1})Cut(Id,Ends[End],Way[End],Tone);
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
        const bool Flip=(Normal(Rows/2,Cols/2)|Kit.Heading.RotateVector(Toward))<0.;
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Cols;++I)
        {
            Mesh.Vertex(Spot(J,I),Normal(J,I)*(Flip?-1.:1.),Hue(J,I));
            if(J==Rows || I==Cols)continue;
            const int A=First+J*Row+I,B=A+Row,D=B+1,E=A+1;
            if(Flip){Mesh.Tri(A,B,D);Mesh.Tri(A,D,E);}
            else{Mesh.Tri(A,D,B);Mesh.Tri(A,E,D);}
        }
    }
    // A metal casting with two flat faces, which roll into its rim over an eased edge. Edge
    // lists one side of the outline from the foot up, as how far out from the middle line and
    // how far along it, and the other side is its mirror image. The faces lie at Low and High
    // along Across^Along.
    void Casting(int Id,V Heart,V Across,V Along,TConstArrayView<FVector2D> Edge,double Low,double High,double Ease,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Through=Across^Along;
        const int First=Mesh.P.Num(),Count=Edge.Num(),Round=2*Count;
        auto Corner=[&](int K)
        {
            const int J=(K+Round)%Round;
            return J<Count?Edge[J]:FVector2D(-Edge[Round-1-J].X,Edge[Round-1-J].Y);
        };
        auto Facing=[&](int K)
        {
            const FVector2D Run=(Corner(K+1)-Corner(K)).GetSafeNormal();
            return FVector2D(Run.Y,-Run.X);
        };
        auto Set=[&](FVector2D Place,double Up,V Normal)
        {
            Mesh.Vertex(Kit.At(Heart+Across*Place.X+Along*Place.Y+Through*Up),Kit.Heading.RotateVector(Normal),Tone);
        };
        for(int K=0;K<Round;++K)
        {
            // Four points at every corner: the low face, both sides of the rim and the high face.
            const FVector2D Rim=Corner(K),Lean=(Facing(K-1)+Facing(K)).GetSafeNormal(),Flat=Rim-Lean*Ease;
            const V Out=Across*Lean.X+Along*Lean.Y;
            Set(Flat,Low,-Through);
            Set(Rim,Low+Ease,Out);
            Set(Rim,High-Ease,Out);
            Set(Flat,High,Through);
            const int A=First+4*K,B=First+4*((K+1)%Round);
            for(int J=0;J<3;++J)
            {
                Mesh.Tri(A+J,A+J+1,B+J);
                Mesh.Tri(A+J+1,B+J+1,B+J);
            }
        }
        for(int K=0;K+1<Count;++K)
        {
            const int A=First+4*K,B=A+4,D=First+4*(Round-2-K),E=D+4;
            Mesh.Tri(A,B,D);
            Mesh.Tri(A,D,E);
            Mesh.Tri(A+3,D+3,B+3);
            Mesh.Tri(A+3,E+3,D+3);
        }
    }

    // A turned brass ball on a ring.
    void Knob(int Id,V Heart,double R,V Axle=V::UpVector)
    {
        Spun(Id,Heart,Axle,R>7.?12:9,{{-1.02*R,.5*R,Tint(Brass,.62)},{-.8*R,.66*R,Brass},{-.6*R,.52*R,Tint(Brass,.8)},{-.34*R,.86*R,Brass},
            {.02*R,R,Brass},{.4*R,.93*R,Brass},{.74*R,.68*R,Brass},{.95*R,.34*R,Tint(Brass,1.08)},{1.02*R,0.,Tint(Brass,1.15)}});
    }
    // A clock wheel. The teeth are cut square, with a narrow bevel round the face, and the
    // rim and the boss stand proud of the web between them. Three young moons are let into
    // the web of a large one. Both gives it a second face, for a wheel that can be seen from
    // behind.
    void Cog(int Id,V Heart,V Axle,double R,double Half,int Teeth,double Phase,const Paint& Tone,bool Both=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        // All of it is laid out in the space of the wheel, where Z runs along the axle.
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Axle);
        auto Spot=[&](V Place){return Kit.At(Heart+Lie.RotateVector(Place));};
        auto Set=[&](V Place,V Lean,const Paint& Hue){Mesh.Vertex(Spot(Place),Kit.Heading.RotateVector(Lie.RotateVector(Lean.GetSafeNormal())),Hue);};
        const double Pitch=Tau/Teeth,Rim=.8*R,Web=.35*Half,Ease=.5;
        // Four corners to a tooth, from one root over the top to the other, as shares of the
        // pitch. They are counted on round the wheel, and Facing is the way out from the edge
        // that follows one.
        const int Round=4*Teeth;
        static constexpr double Turn[]={-.27,-.15,.15,.27},Tall[]={-1.,8.,8.,-1.};
        auto Angle=[&](int K){return Phase+((K+Round)/4+Turn[(K+Round)%4])*Pitch;};
        auto Corner=[&](int K){return Compass(Angle(K))*(R+Tall[(K+Round)%4]);};
        auto Facing=[&](int K){return ((Corner(K+1)-Corner(K))^V::UpVector).GetSafeNormal();};
        for(int K=0;K<Round;++K)
        {
            const V A=Corner(K),B=Corner(K+1),Foot(0.,0.,Both?Ease-Half:-Half),Top(0.,0.,Half-Ease);
            Mesh.Quad(Spot(A+Foot),Spot(B+Foot),Spot(B+Top),Spot(A+Top),Tint(Tone,K%4==1?1.1:K%4==3?.6:.82));
        }
        for(double S:{1.,-1.})
        {
            if(S<0. && !Both)break;
            const V Rise(0.,0.,S);
            auto Face=[&](int X,int Y,int Z){Mesh.Tri(X,S>0.?Y:Z,S>0.?Z:Y);};
            // Every corner has a point on the flat of the face, and one at the foot of either
            // bevel that meets there. After them come two for each tooth on the inside of the rim.
            const int First=Mesh.P.Num(),Ring=First+3*Round;
            for(int K=0;K<Round;++K)
            {
                const V Place=Corner(K),Back=Facing(K-1),Fore=Facing(K);
                Set(Place-(Back+Fore)*(Ease/(1.+(Back|Fore)))+Rise*Half,Rise,Tone);
                for(const V& Out:{Back,Fore})Set(Place+Rise*(Half-Ease),Out+Rise,Tint(Tone,1.12));
            }
            for(int K=0;K<Teeth;++K)for(int J:{0,3})Set(Compass(Angle(4*K+J))*Rim+Rise*Half,Rise,Tone);
            for(int K=0;K<Round;++K)
            {
                const int A=First+3*K,B=First+3*((K+1)%Round);
                Face(A,B+1,A+2);
                Face(A,B,B+1);
            }
            for(int K=0;K<Teeth;++K)
            {
                // The tooth, the rim below it, and the rim as far as the next one.
                const int Next=(K+1)%Teeth,A=First+12*K,B=First+12*Next,D=Ring+2*K,E=Ring+2*Next;
                Face(A,A+6,A+3);
                Face(A,A+9,A+6);
                Face(D,A+9,A);
                Face(D,D+1,A+9);
                Face(D+1,B,A+9);
                Face(D+1,E,B);
            }
            Spun(Id,Heart,Axle*S,R>24.?24:18,{{Half-.1,Rim+.3,Tint(Tone,.7)},{Web,Rim-.5,Tint(Tone,.56)},{Web,Rim-.5,Tint(Tone,.86)},{Web,.34*R,Tint(Tone,.7)},
                {Web,.34*R,Tint(Walnut,.8)},{Half+2.,.3*R,Walnut},{Half+3.,.2*R,Tint(Walnut,1.4)},{Half+3.2,0.,Tint(Walnut,1.4)}});
            // The moons are of dark enamel. The two edges of one are true arcs, which meet in a
            // single point at either horn. The edges are let into the metal and the back between
            // them is rounded, so the outline is keen and nothing lies in the plane of the web.
            constexpr int Cuts=8;
            const Paint Enamel(Midnight.Color,.42f);
            const double Far=Rim-2.,Near=Far-.2*R,Open=.43*Tau/3.,Wide=Far*sin(Open),Bow=Near-Far*cos(Open);
            const double Bend=(Wide*Wide+Bow*Bow)/(2.*Bow),Arc=asin(Wide/Bend);
            for(int K=0;R>17. && K<3;++K)
            {
                const double Middle=Phase+(K+.5)*Tau/3.;
                const V Ahead=Compass(Middle),Aside=Compass(Middle+Tau/4.);
                const int Horn=Mesh.P.Num();
                for(int J=0;J<=Cuts;++J)
                {
                    const double T=2.*J/Cuts-1.;
                    const V Outer=Compass(Middle+Open*T)*Far,Inner=Aside*(Bend*sin(Arc*T))+Ahead*(Near-Bend+Bend*cos(Arc*T));
                    const V Across=Outer-Inner,Lean=Across.GetSafeNormal();
                    // The outer edge, the back and the inner edge. A horn has only the one point.
                    const bool Point=J%Cuts==0;
                    for(int N=Point?1:0;N<(Point?2:3);++N)
                    {
                        const double Side=1.-N,Up=Web-.1+(N==1?.22*Across.Size():0.);
                        Set((Outer+Inner)*.5+Across*(.5*Side)+Rise*Up,Rise+Lean*(.8*Side),Tint(Enamel,N==1?1.3:.8));
                    }
                }
                // Either half of the back is a strip with a fan at both ends.
                for(int N=0;N<2;++N)
                {
                    const int Start=Horn+1+N,End=Start+3*(Cuts-2);
                    Face(Horn,Start+1,Start);
                    for(int Q=Start;Q<End;Q+=3)
                    {
                        Face(Q+1,Q+3,Q);
                        Face(Q+1,Q+4,Q+3);
                    }
                    Face(End+1,Horn+3*Cuts-2,End);
                }
            }
        }
    }

    // A star with a little raised gilding. It faces Right cross Rise.
    void Star(int Id,V Heart,V Right,V Rise,double R,const Paint& Tone,double Waist=.3)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num();
        const V Out=(Right^Rise).GetSafeNormal(),Normal=Kit.Heading.RotateVector(Out);
        Mesh.Vertex(Kit.At(Heart+Out*FMath::Min(2.4,.16*R)),Normal,Tint(Tone,1.26));
        for(int I=0;I<8;++I)
        {
            const double A=I*Eighth,Reach=I%2?R*Waist:R;
            const V D=Right*cos(A)+Rise*sin(A);
            const V Lean=(Out+D*(I%2?.28:.14)).GetSafeNormal();
            Mesh.Vertex(Kit.At(Heart+D*Reach),Kit.Heading.RotateVector(Lean),I%2?Tint(Tone,.76):Tone);
        }
        for(int I=0;I<8;++I)Mesh.Tri(K,K+1+(I+1)%8,K+1+I);
    }
    void Figure(int Id,int Which,V Heart,V Right,V Rise,double Wide,double High,double Size)
    {
        if(!Ornate)return;
        const FSign& Sign=Signs[Which];
        const V Out=Right^Rise;
        auto Spot=[&](int I){return Heart+Right*(Sign.Stars[I][0]*Wide)+Rise*(Sign.Stars[I][1]*High);};
        for(int I=0;I<Sign.Links;++I)
        {
            const V From=Spot(Sign.Lines[I][0]),To=Spot(Sign.Lines[I][1]);
            const V Aside=(Out^(To-From)).GetSafeNormal()*1.2;
            Patch(Id,From-Aside,To-Aside,To+Aside,From+Aside,Out,Thread);
        }
        for(int I=0;I<Sign.Count;++I)Star(Id,Spot(I)+Out*.7,Right,Rise,Size*Sign.Stars[I][2],Gold);
    }

    // Eight-sided lights are the mark of the house. Within is the inner skin.
    void Gem(int Id,V Heart,V Right,V Rise,double R,const Paint& Tone)
    {
        V Rim[8];
        for(int K=0;K<8;++K)Rim[K]=Heart+(Right*cos((K+.5)*Eighth)+Rise*sin((K+.5)*Eighth))*R;
        Cut(Id,Rim,Right^Rise,Tone);
    }
    // The same in glass, with a flame somewhere behind it. It is deepest at the rim.
    void Pane(int Id,V Heart,V Right,V Rise,double R,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Normal=Kit.Heading.RotateVector(Right^Rise);
        const int First=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Heart),Normal,Tint(Tone,1.12));
        for(int K=0;K<8;++K)
        {
            const double A=(K+.5)*Eighth;
            Mesh.Vertex(Kit.At(Heart+(Right*cos(A)+Rise*sin(A))*R),Normal,Tint(Tone,.72));
            Mesh.Tri(First,First+1+(K+1)%8,First+1+K);
        }
    }
    void Oculus(int Id,const FFace& F,double Skin,double Within,double Along,double Up,double R)
    {
        if(!Ornate)return;
        const V Heart=F(Skin,Along,Up),Out=F.Out(),Right=F.Side(),Rise=V::UpVector;
        // Turn the octagonal bezel to put a flat directly below the light.
        // The glass is bowed on both sides and the mullions pass at different
        // depths. Their intersection is hidden by a little blue boss.
        const Paint Flame(0xffdf98,.24f,.1f,1.3f);
        auto Glaze=[&](V Pin,V Axis,V Across)
        {
            const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Axis);
            const V Start=Q.UnrotateVector(Across);
            const double From=atan2(Start.Y,Start.X)+.5*Eighth;
            Spun(Id,Pin,Axis,8,{{-1.,R+11.,Walnut},{4.,R+13.,Tint(Cedar,.7)},{6.,R+12.,Copper},
                {8.,R+10.,Gold},{9.,R+9.,Cream},{10.,R+5.,Cream},{9.,R+1.,Tint(Cream,.8)},{6.,R-1.,Walnut},
                {4.,R-2.,Brass},{4.,R-2.,Ember},{5.4,.7*R,Amber},{6.,0.,Flame}},From,From+Tau);
            Spar(Id,Pin+Axis*6.-Across*R,Pin+Axis*6.+Across*R,2.5,2.4,Walnut,Axis);
            Spar(Id,Pin+Axis*7.-Rise*R,Pin+Axis*7.+Rise*R,2.5,2.8,Walnut,Axis);
            Spun(Id,Pin,Axis,16,{{5.,R*.28,Copper},{11.,R*.29,Brass},{12.,R*.25,Gold},
                {12.,R*.22,Night},{12.,0.,Midnight}});
            Star(Id,Pin+Axis*12.5,Across,Rise,R*.34,Gold);
        };
        Glaze(Heart,Out,Right);
        Glaze(F(Within,Along,Up),-Out,-Right);
    }

    // Wind-packed snow along an edge. It runs out in a round nose at both ends, and a short
    // one does with fewer rows. A bank falls away along (To-From)^Up, from whatever stands
    // behind its line. Saddle is the pitch of a roof that it lies astride.
    void Drift(int Id,V From,V To,double Wide,double High,ESnow Lie=ESnow::Roll,double Saddle=0.)
    {
        if(!Ornate)return;
        double Swell[4];
        for(double& Gust:Swell)Gust=High*Frost.FRandRange(.86f,1.14f);
        // From one side to the other, as shares of the width and of the height. A roll
        // hangs over the edge a little and draws in again below it.
        static constexpr double Share[3][8][2]={
            {{-.7,-.14},{-1.,.42},{-.5,.96},{.44,1.},{1.,.48},{.72,-.14},{0.,0.},{0.,0.}},
            {{-1.1,-.1},{-.86,.3},{-.56,.79},{-.2,.99},{.18,1.},{.54,.83},{.86,.34},{1.12,-.1}},
            {{-1.02,.9},{-.4,1.},{.12,.72},{.62,.24},{1.2,-.12},{0.,0.},{0.,0.},{0.,0.}}};
        const auto& Section=Share[int(Lie)];
        const int Cols=Lie==ESnow::Roll?5:Lie==ESnow::Heap?7:4;
        const double Long=(To-From).Size();
        double At[9],Full[9];
        int Rows=0;
        auto Row=[&](double Along,double Body)
        {
            At[Rows]=Along/Long;
            Full[Rows++]=Body;
        };
        if(Lie==ESnow::Heap)
        {
            // Ploughed up steeply, so it still covers all of the bodies inside it.
            static constexpr double Skirt[][2]={{0.,0.},{10.,.3},{26.,.7},{46.,.98}};
            for(int K=0;K<4;++K)Row(Skirt[K][0],Skirt[K][1]);
            Row(.5*Long,1.);
            for(int K=3;K>=0;--K)Row(Long-Skirt[K][0],Skirt[K][1]);
        }
        else
        {
            const double Nose=FMath::Min(.36*Long,1.5*Wide+4.);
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
        }
        auto Tall=[&](double T)
        {
            const double Leg=FMath::Clamp(3.*T,0.,2.999);
            const int N=int(Leg);
            return FMath::Lerp(Swell[N],Swell[N+1],Leg-N);
        };
        const V Aside=((To-From)^V::UpVector).GetSafeNormal();
        Sheet(Id,Rows-1,Cols,V::UpVector,[&](int J,int I)
        {
            // The very tip is flat, so its points are spread evenly there. Folded back like
            // the roll they would leave no way for the light to fall.
            const double Body=Full[J],X=Wide*FMath::Lerp(.42*(2.*I/Cols-1.),Section[I][0],Body);
            return FMath::Lerp(From,To,At[J])+Aside*X+V(0,0,Tall(At[J])*(Section[I][1]*Body-.13*(1.-Body))-Saddle*FMath::Abs(X));
        },[&](int,int I){return I && I<Cols?Snow:Shade;});
    }
    // One icicle, white where it leaves the eave. A long one is waisted where the water ran
    // down it, and hangs a little out of true.
    void Icicle(int Id,V Root,double Long)
    {
        constexpr int Sides=5;
        auto& Mesh=Kit.Art(Id);
        const double R=2.4+.07*Long,Swing=Tau*Stray(Root,1);
        const V Sway=Compass(Swing)*(.05*Long);
        const bool Waisted=Long>22.;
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
            const double Long=Longest*Frost.FRandRange(.35f,1.f);
            const V Root=FMath::Lerp(From,To,(K+Frost.FRandRange(.2f,.8f))/double(Count));
            Icicle(Id,Root,Long);
        }
    }
    // The hook is on the part that carries the lamp, so no cord starts in mid-air.
    // Its lowest point is Cord plus three times R below the hook. The paper is one skin,
    // red at both ends and gold where the flame stands. Sides is for a lamp that people
    // walk right up to, and the others take theirs from their size.
    void Lamp(int Id,V Hook,double Cord,double R,int Sides=0)
    {
        if(!Ornate)return;
        constexpr uint32 Wick=0xff7a2e;
        const V Heart=Hook-V(0,0,Cord+1.2*R),Rise=V::UpVector;
        if(!Sides)Sides=R<14.?8:R<17.?10:12;
        Tube(Id,1,6,[&](int J){return FKnot{J?Heart+V(0,0,1.1*R):Hook,1.6};},Walnut);
        Kit.Kindle(Id,Kit.At(Heart),R,Wick);
        const Paint Red(Reef::Dye(Wick,.62f)),Iron(0x552837,.44f,.49f),Gilt(0xfbd67d,.26f,.58f,1.f);
        const Paint Flame=Mix(Red,Paint(Reef::Dye(0xffb840)),.66),Glow=Mix(Red,Paint(Reef::Dye(0xffce6a)),.43);
        Spun(Id,Heart,Rise,Sides,{{-1.1*R,.6*R,Red},{-.96*R,.8*R,Mix(Red,Flame,.27)},{-.72*R,.945*R,Mix(Red,Flame,.61)},{-.2*R,R,Flame},
            {.36*R,.965*R,Mix(Flame,Glow,.57)},{.8*R,.8*R,Mix(Glow,Red,.21)},{1.1*R,.54*R,Red}});
        // Two dark caps, a gilt band over each, and a tassel.
        Spun(Id,Heart,Rise,Sides,{{-1.24*R,0.,Iron},{-1.22*R,.56*R,Iron},{-1.06*R,.69*R,Iron}});
        Spun(Id,Heart,Rise,Sides,{{1.05*R,.62*R,Iron},{1.22*R,.58*R,Iron},{1.27*R,0.,Iron}});
        Spun(Id,Heart,Rise,Sides,{{-.91*R,.86*R,Gilt},{-.81*R,.92*R,Gilt}});
        Spun(Id,Heart,Rise,Sides,{{.83*R,.79*R,Gilt},{.86*R,.94*R,Gilt},{.9*R,.73*R,Gilt}});
        Spun(Id,Heart,Rise,5,{{-1.86*R,0.,Gilt},{-1.8*R,.08*R,Gilt},{-1.5*R,.13*R,Gilt},{-1.22*R,.06*R,Gilt}});
    }
    // On an iron arm that springs from a rose on the wall. It arches clear over the lamp and
    // comes down on the hook.
    void Sconce(int Id,const FFace& F,double Skin,double Along,double Up,double R)
    {
        const double Far=2.*R+2.;
        auto Spot=[&](double Away,double Rise){return F(Skin+Away,Along,Up+Rise);};
        Spun(Id,Spot(-.4,.2),F.Out(),10,{{0.,6.2,Tint(Penny,.6)},{2.2,6.,Penny},{3.4,4.4,Penny},{3.8,0.,Penny}});
        Tube(Id,8,6,[&](int J)
        {
            // The turn is tightest at the hook, so the knots lie closer there. The last closes it.
            if(J>7)return FKnot{Spot(Far+.3,3.4),0.};
            const double B=FMath::Pow(1.-J/7.,1.4),A=1.-B;
            return FKnot{Spot(-B*B*B+.75*Far*A*B*B+2.7*Far*A*A*B+Far*A*A*A,-B*B*B+37.5*A*B*B+54.*A*A*B+5.4*A*A*A),2.8-.8*A};
        },Penny);
        Lamp(Id,Spot(Far,6.),4.,R,14);
    }

    // A stuffed seat, round along every edge and at every corner.
    void Cushion(int Id,const FFace& F,V Lo,V Hi,const Paint& Tone)
    {
        static constexpr double Across[]={0.,.02,.14,.86,.98,1.},Climb[]={0.,.6,1.,1.,.6,0.};
        const double Along[]={Lo.Y,Lo.Y+.8,Lo.Y+6.,Hi.Y-6.,Hi.Y-.8,Hi.Y};
        auto Rise=[&](int J,int I){return FMath::Min(Climb[I],Climb[J]);};
        Sheet(Id,5,5,V::UpVector,[&](int J,int I)
        {
            const double In=J%5?0.:.04;
            return F(FMath::Lerp(Lo.X,Hi.X,FMath::Lerp(In,1.-In,Across[I])),Along[J],FMath::Lerp(Lo.Z,Hi.Z,Rise(J,I)));
        },[&](int J,int I){return Tint(Tone,Rise(J,I)<.4?.66:1.);});
    }

    // A breastwork of solid board. It hides a crouched body, and a standing
    // player aims across it.
    void Rail(int Id,V From,V To,double Tall,bool Frosty)
    {
        const V Run=To-From;
        const double Half=Run.Size2D()*.5;
        const FFace F((From+To)*.5,atan2(Run.Y,Run.X)-UE_DOUBLE_HALF_PI);
        Mass(Id,F,V(-8,-Half,0),V(8,Half,Tall),Larch);
        if(!Ornate)return;
        Trim(Id,F,V(-10,-Half-1.,0),V(10,Half+1.,12),Walnut);
        Trim(Id,F,V(-12,-Half-3.,Tall-7.),V(12,Half+3.,Tall+1.),Walnut);
        const int Bays=FMath::Max(1,FMath::RoundToInt32(Half/62.));
        const double Pitch=Half/Bays;
        for(int I=0;I<Bays;++I)for(double S:{-1.,1.})
        {
            const double Y=(2*I+1)*Pitch-Half;
            Trim(Id,F,V(S*7.,Y-Pitch+7.,19),V(S*9.4,Y+Pitch-7.,Tall-14.),Night);
            Star(Id,F(S*10.,Y,Tall*.5+3.),F.Side()*S,V::UpVector,FMath::Min(19.,Pitch*.5),Cream);
        }
        if(Frosty)Drift(Id,F(0,-Half,Tall+.5),F(0,Half,Tall+.5),13,11);
    }

    // The turn of a climb. X runs up it and Z stands square to the treads.
    static FQuat Slope(double Yaw,double Run,double Rise)
    {
        return FQuat(V::UpVector,Yaw)*FQuat(V::RightVector,-atan2(Rise,Run));
    }
    // Side boards for an open flight, 50 cm above the treads. Hand picks the
    // side: -1 and 1 are left and right as you climb, 0 is both.
    void Banister(int Id,V Low,double Yaw,double Run,double Rise,double Half,int Hand)
    {
        const FQuat Q=Slope(Yaw,Run,Rise);
        const double Long=FMath::Sqrt(Run*Run+Rise*Rise)*.5;
        const V Mid=Low+Q.GetAxisX()*Long;
        for(int S:{-1,1})
        {
            if(Hand && Hand!=S)continue;
            const V Heart=Mid+Q.GetAxisY()*(S*(Half+5.))+Q.GetAxisZ()*20.;
            Kit.Solid(Id,Heart,V(Long,5,30),Larch,Q);
            if(!Ornate)continue;
            Kit.Box(Id,Heart+Q.GetAxisZ()*29.,V(Long+2.,8,4),Walnut,Q);
            Kit.Box(Id,Heart+Q.GetAxisY()*(S*4.4),V(Long-14.,1.8,13),Night,Q);
            Drift(Id,Heart+Q.GetAxisZ()*33.-Q.GetAxisX()*Long,Heart+Q.GetAxisZ()*33.+Q.GetAxisX()*Long,9,8);
        }
    }
    // Boards around an opening. They run right through the wall, so one set
    // dresses both skins. A window also gets a sill.
    void Frame(int Id,const FFace& F,double Within,double Skin,const FGap& Gap,double Base,double Wide,const Paint& Tone)
    {
        const bool Door=Gap.Sill<=Base;
        const double Edge=Gap.Half+Wide;
        for(double S:{-1.,1.})
            Trim(Id,F,V(Within-7.,S*(Gap.Half+1.),Door?Base:Gap.Sill),V(Skin+7.,S*Edge,Gap.Head+2.),Tone);
        Trim(Id,F,V(Within-9.,-Edge-4.,Gap.Head+1.),V(Skin+10.,Edge+4.,Gap.Head+Wide),Tone);
        if(!Door)Trim(Id,F,V(Within-12.,-Edge-2.,Gap.Sill-9.),V(Skin+13.,Edge+2.,Gap.Sill+1.),Walnut);
    }
    // A half-round copper gutter with a rolled lip, and the weather it has collected.
    void Gutter(int Id,const FFace& F,double Away,double From,double To,double Up)
    {
        if(!Ornate)return;
        static constexpr double Trough[][2]={{-7.,-1.},{-7.,-9.},{-3.6,-15.4},{1.6,-17.},{6.,-12.8},{7.6,-5.},{8.2,-1.8},{6.,.4}};
        constexpr int Last=UE_ARRAY_COUNT(Trough)-1;
        auto Lip=[&](double Along,int I){return F(Away+Trough[I][0],Along,Up+Trough[I][1]);};
        Sheet(Id,1,Last,V::DownVector,[&](int J,int I){return Lip(J?To:From,I);},[](int,int I){return Tint(Copper,I<3?.68:I>5?1.24:1.);});
        for(int End:{0,1})
        {
            FRim Rim;
            for(int I=0;I<=Last;++I)Rim.Add(Lip(End?To:From,I));
            Cut(Id,Rim,F.Side()*(End==(To>From?1:0)?1.:-1.),Copper);
        }
        Drift(Id,F(Away-2.,From,Up),F(Away-2.,To,Up),10,10);
        Icicles(Id,F(Away+3.,From,Up-17.),F(Away+3.,To,Up-17.),FMath::RoundToInt32(FMath::Abs(To-From)/38.),28);
    }
    // One ski. Front is the way its tip curls. It is steamed from a single board, with a
    // round heel, a waist and a round nose. A strap for the boot arches over the foot plate.
    void Ski(int Id,V Heel,V Tip,V Front,const Paint& Tone)
    {
        if(!Ornate)return;
        const V Run=(Tip-Heel).GetSafeNormal(),Side=(Front^Run).GetSafeNormal(),Plate=FMath::Lerp(Heel,Tip,.44)+Front*1.8;
        const double Long=(Tip-Heel).Size();
        // Centimetres short of the tip, half the breadth there and how far it has curled. The
        // marks close up toward the nose, where the outline turns fastest.
        const double Mark[][3]={{Long,3.2,0.},{Long-5.,4.5,0.},{42.,4.4,0.},{26.,4.8,.6},{14.,4.6,2.8},{7.5,4.05,5.1},{3.2,2.95,7.05},{.9,1.65,8.3},{0.,.5,8.8}};
        constexpr int Last=UE_ARRAY_COUNT(Mark)-1;
        auto Read=[&](double T,int Item)
        {
            const double At=FMath::Clamp(T,0.,1.)*Last;
            const int N=FMath::Min(int(At),Last-1);
            return FMath::Lerp(Mark[N][Item],Mark[N+1][Item],At-N);
        };
        Bent(Id,Last,[&](double T){return Tip-Run*Read(T,0)+Front*Read(T,2);},Side,[&](double T){return Read(T,1);},1.1,Tone);
        Spar(Id,Plate-Run*11.,Plate+Run*11.,3.2,1.2,Walnut,Front);
        Sheet(Id,1,6,Front,[&](int J,int I)
        {
            const double A=UE_DOUBLE_PI*I/6.;
            return Plate+Run*(J?6.4:2.)-Side*(3.9*cos(A))+Front*(5.6*FMath::Pow(FMath::Max(0.,sin(A)),.7)-.6);
        },[](int,int){return Cedar;});
    }
    // A ski pole, stuck in the snow: a slim cane with a grip bound in leather and a brass cap.
    void Cane(int Id,V Foot,V Head)
    {
        const double Long=(Head-Foot).Size();
        Spun(Id,Foot,(Head-Foot)/Long,8,{{0.,1.2,Walnut},{Long-17.,1.5,Walnut},{Long-17.,1.5,Tint(Cedar,.6)},{Long-16.,2.2,Cedar},{Long-9.,1.9,Cedar},
            {Long-2.4,2.4,Cedar},{Long-2.4,2.4,Tint(Brass,.7)},{Long-.8,2.,Brass},{Long,0.,Tint(Brass,1.12)}});
    }
    // A length of firewood that lies along X, from the wall at Heel to a sawn face at End. No
    // two are quite as round, and all are a little taller than broad, so they bear on each
    // other. The bark is laid in pairs from end to end and the cut is one flat disc, because
    // that is how the engraver knows where the grain runs and where the rings belong.
    void Billet(int Id,V Heel,double End,double R,const Paint& Bark)
    {
        if(!Ornate)return;
        constexpr int Sides=14;
        const V East=V::ForwardVector;
        const double Own=Tau*Stray(Heel,3);
        auto& Mesh=Kit.Art(Id);
        auto Girth=[&](double A){return R*(1.+.075*FMath::Square(sin(A))+.022*cos(3.*A+Own)+.013*cos(5.*A+2.*Own));};
        // One point on the outline, at some share of its girth. Lean turns its light toward the
        // sawn end.
        auto Put=[&](int K,double X,double Share,double Lean,const Paint& Tone)
        {
            const double A=K*Tau/Sides,Reach=Girth(A),Turn=(Girth(A+.01)-Girth(A-.01))/.02;
            const V Out=V(0.,Reach*cos(A)+Turn*sin(A),Reach*sin(A)-Turn*cos(A)).GetSafeNormal();
            Mesh.Vertex(Kit.At(V(X,Heel.Y+Share*Reach*cos(A),Heel.Z+Share*Reach*sin(A))),
                Kit.Heading.RotateVector((Out*(1.-Lean)+East*Lean).GetSafeNormal()),Tone);
        };
        const int Skin=Mesh.P.Num();
        for(int K=0;K<=Sides;++K)
        {
            const Paint Tone=Tint(Bark,1.+.14*sin(K*Tau/Sides));
            Put(K,Heel.X,1.,0.,Tone);
            Put(K,End-1.3,1.,0.,Tone);
            if(!K)continue;
            const int At=Skin+2*K-2;
            Mesh.Tri(At,At+3,At+2);
            Mesh.Tri(At,At+1,At+3);
        }
        // The saw has frayed the bark at its edge. Inside that the wood is pale, and it
        // darkens toward the heart.
        const int Rim=Mesh.P.Num();
        for(int K=0;K<Sides;++K)
        {
            Put(K,End-1.3,1.,.4,Tint(Bark,.86));
            Put(K,End,.88,.7,Tint(Bark,.6));
        }
        for(int K=0;K<Sides;++K)
        {
            const int At=Rim+2*K,Next=Rim+2*((K+1)%Sides);
            Mesh.Tri(At,Next+1,Next);
            Mesh.Tri(At,At+1,Next+1);
        }
        const int Heart=Mesh.P.Num();
        Mesh.Vertex(Kit.At(V(End+.06,Heel.Y,Heel.Z)),Kit.Heading.RotateVector(East),Mix(Cream,Larch,.62));
        for(int K=0;K<Sides;++K)Put(K,End+.06,.885,1.,Mix(Cream,Larch,.24));
        for(int K=0;K<Sides;++K)Mesh.Tri(Heart,Heart+1+(K+1)%Sides,Heart+1+K);
        // About half of them have split a little as they dried.
        if(Stray(Heel,5)>.5)return;
        const double Split=Tau*Stray(Heel,7);
        const V Arm(0.,cos(Split),sin(Split)),Aside(0.,-sin(Split),cos(Split)),Mid(End+.3,Heel.Y,Heel.Z);
        Shard(Id,Mid+Arm*(.06*R),Mid+Arm*(.78*R)-Aside*.7,Mid+Arm*(.78*R)+Aside*.7,East,Tint(Walnut,.6));
    }
    // A rack against a wall, with X pointing into the room. One slot is always
    // empty, because somebody is still out there.
    void SkiRack(int Id,const FFace& F,int Slots,int Empty)
    {
        const double Half=Slots*15.+2.;
        Kit.Block(Id,F(12,0,99),V(12,Half,99),F.Q);
        if(!Ornate)return;
        const Paint Boards[]={Coral,Cream,Patina[1],Night};
        for(double Up:{58.,150.})Trim(Id,F,V(6,-Half,Up),V(23,Half,Up+9.),Walnut);
        for(int N=0;N<Slots;++N)
        {
            if(N==Empty)continue;
            for(double Pair:{-5.6,5.6})
            {
                const double Y=(N+.5)*30.-Slots*15.+Pair;
                Ski(Id,F(15,Y,3),F(19,Y,184.+N%2*9.),F.Out(),Boards[N%4]);
            }
        }
    }
    // Half a ring of inlay, because the front floors part along the middle.
    void Inlay(int Id,int J,double Up,double R0,double R1,const Paint& Tone)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(V(0,0,Up)),0.,0.,R1,R0,Tone,28,J?0.:-UE_DOUBLE_PI,J?UE_DOUBLE_PI:0.,Kit.Turn());
    }

    // The pieces of floor along each face. A wall holds up the piece above it
    // and stands on the piece below.
    static constexpr int Pieces[8][2]={{0,1},{1,1},{1,1},{3,3},{2,3},{2,2},{0,0},{0,0}};

    // Ground floor: a stone octagon with an open window on either side of the
    // door, a way out behind and a way through to the shed. The front bay is
    // two jambs, so the main door outlives either one of them.
    void SkiWatch()
    {
        constexpr double Within=528.,Skin=560.,Low=-30.,High=321.;
        constexpr FGap Gaps[]={{},{70.,108.,236.},{110.,Low,262.},{},{},{105.,Low,262.},{},{70.,108.,236.}};
        DoorHead=Kit.Panel(Part::Masonry);
        Mass(DoorHead,Plan,V(Within,-115,262),V(Skin,115,High),Granite);
        for(int J:{0,1})
        {
            DoorJamb[J]=Kit.Panel(Part::Masonry);
            Mass(DoorJamb[J],Plan,V(Within,Way(J)*115.,Low),V(Skin,Way(J)*233.,High),Granite);
            Kit.RestOn(DoorHead,DoorJamb[J]);
        }
        for(int K=1;K<8;++K)
        {
            Ground[K]=Kit.Panel(Part::Masonry);
            Wall(Ground[K],Bay(K),Within,Skin,233.,Low,High,Gaps[K],Granite);
        }
        // Benches to fire from under the windows, and a rack of skis by the stair.
        for(int K:{1,7})Mass(Ground[K],Bay(K),V(484,-150,0),V(530,150,45),Walnut);
        SkiRack(Ground[3],FFace(Bay(3)(529,0,0),3.*Eighth+UE_DOUBLE_PI),6,4);
        if(!Ornate)return;

        for(int K=0;K<8;++K)
        {
            const FFace F=Bay(K),Corner(V::ZeroVector,(K+.5)*Eighth);
            const FGap& Gap=Gaps[K];
            const bool Window=Gap.Sill>0.,Blind=K && Gap.Half<=0.;
            const double Clear=!K?116.:Window || Blind?0.:Gap.Half+1.;
            for(int J:{0,1})
            {
                const int Id=K?Ground[K]:DoorJamb[J];
                const double S=Way(J);
                Trim(Id,F,V(556,S*Clear,Low),V(570,S*236.,38),Gneiss);
                Trim(Id,F,V(521,S*Clear,0),V(530,S*215.,92),Cedar);
                Trim(Id,F,V(519,S*Clear,92),V(530,S*214.,98),Walnut);
            }
            const int Post=K?Ground[K]:DoorJamb[1];
            Trim(Post,Corner,V(585,-31,Low),V(619,31,38),Gneiss);
            for(int N=0;N<6;++N)
            {
                const double Broad=N%2?17.:27.;
                Trim(Post,Corner,V(580,-Broad,39.+N*46.),V(N%2?612.:609.,Broad,83.+N*46.),Quoin);
            }
            if(Gap.Half>0.)Frame(Ground[K],F,Within,Skin,Gap,0.,22.,Window?Cream:Cedar);
            if(Window)
            {
                Drift(Ground[K],F(566,-66,109),F(566,66,109),8,9);
                Cushion(Ground[K],F,V(481,-148,37),V(529,148,48.4),Coral);
            }
            if(!Blind)continue;
            if(K!=3)Oculus(Ground[K],F,Skin,Within,0.,190.,32.);
            // A few proud stones break up the blind walls.
            for(int N=0;N<5;++N)
            {
                const double Broad=Frost.FRandRange(22.f,36.f),Y=(N%2?1.:-1.)*Frost.FRandRange(92.f,166.f);
                const double Up=64.+N*47.+Frost.FRandRange(-8.f,8.f);
                Trim(Ground[K],F,V(557,Y-Broad,Up-12.),V(563,Y+Broad,Up+12.),N%2?Gneiss:Quoin);
            }
        }

        // The way in: a cedar frame, the house star and a lamp on either side.
        const V Right=V::RightVector,Rise=V::UpVector;
        for(int J:{0,1})
        {
            const double S=Way(J);
            Trim(DoorJamb[J],Plan,V(519,S*116.,0),V(579,S*142.,264),Cedar);
            Trim(DoorJamb[J],Plan,V(576,S*120.,27.),V(581,S*138.,254.),Midnight);
            for(double A:{31.,198.})
            {
                Trim(DoorJamb[J],Plan,V(575,S*115.5,A),V(584,S*143.,A+6.),Brass);
                Star(DoorJamb[J],V(581.6,S*129.,A+30.),Right,Rise,8.,Gold);
            }
            Sconce(DoorJamb[J],Plan,Skin,S*188.,246,15);
        }
        Trim(DoorHead,Plan,V(516,-156,263),V(584,156,297),Walnut);
        // A round board with a rolled rim.
        Spun(DoorHead,V(572,0,284),V::ForwardVector,32,{{0.,0.,Tint(Cream,.7)},{0.,38.,Tint(Cream,.62)},{12.,38.6,Cream},{15.6,37.4,Cream},{16.8,35.4,Tint(Cream,1.1)},
            {15.,33.4,Tint(Cream,.74)},{15.,0.,Cream}});
        const V Seal(588,0,284);
        Spun(DoorHead,Seal,V::ForwardVector,32,{{-4.,33.,Penny},{1.,34.,Brass},{3.,32.,Gold},{3.,30.,Brass},
            {2.,29.,Midnight},{2.,0.,Night}});
        Graduations(DoorHead,Seal+V(2.6,0,0),Right,Rise,23.,28.,32,4,Cream);
        Star(DoorHead,Seal+V(3.2,0,0),Right,Rise,22.,Gold);
        for(double S:{-1.,1.})
        {
            // Two comet trails inlaid into the lintel.
            for(int K=0;K<2;++K)
                Tube(DoorHead,10,6,[&](int I)
                {
                    const double T=I/10.;
                    return FKnot{V(584.6,S*(31.+(102.-22.*K)*T),282.-K*9.+6.*sin(5.*T)),(3.4-.9*K)*(1.-T)};
                },K?Copper:Brass);
            Star(DoorHead,V(584.7,S*139.,279.),Right,Rise,10.,Cream);
        }
        Drift(DoorHead,V(577,-150,297),V(577,150,297),8,8);
        Sconce(Ground[5],Bay(5),Skin,170,246,14);
    }

    // One pier carries the telescope and stands clear of every wall. The clock
    // in its foot turns a shaft that runs on up through both rooms.
    void Piers()
    {
        for(int J:{0,1})
        {
            const double Base=J*Loft;
            const int Id=Pier[J]=Kit.Panel(Part::Masonry);
            Mass(Id,Plan,V(-54,-54,J?Loft:-30.),V(54,54,Base+Loft-1.),Gneiss);
            Trim(Id,Plan,V(-62,-62,J?Loft:-30.),V(62,62,Base+24.),Granite);
            Trim(Id,Plan,V(-58,-58,Base+296.),V(58,58,Base+305.),Brass);
            Rod(Id,V(64,-42,J?Loft:226.),V(64,-42,Base+Loft-Deep),3,Brass);
            Trim(Id,Plan,V(54,-46,Base+284.),V(69,-38,Base+291.),Penny);
            for(int K=1-J;K<4;++K)
            {
                const FFace F(V::ZeroVector,K*Eighth*2.);
                Trim(Id,F,V(53,-33,Base+108.),V(56,33,Base+264.),Night);
                Star(Id,F(56.8,0,Base+208.),F.Side(),V::UpVector,25,Gold);
                Star(Id,F(56.8,10,Base+142.),F.Side(),V::UpVector,12,Cream);
            }
        }
        Kit.RestOn(Pier[1],Pier[0]);
        Kit.Block(Pier[0],V(68,0,167),V(14,52,107));
        if(!Ornate)return;

        const V East=V::ForwardVector,Right=V::RightVector,Rise=V::UpVector;
        const int Clock=Pier[0];
        Trim(Clock,Plan,V(53,-50,62),V(57,50,272),Midnight);
        for(double S:{-1.,1.})Trim(Clock,Plan,V(54,S*46.,60),V(82,S*52.,274),Walnut);
        for(double Up:{60.,266.})Trim(Clock,Plan,V(54,-52,Up),V(83,52,Up+8.),Walnut);
        Pane(Clock,V(57.8,-4,208),Right,Rise,39,Amber);
        Cog(Clock,V(67,-8,214),East,27,3,12,0.,Brass);
        Cog(Clock,V(67,25.6,179.7),East,13,3,7,.2,Copper);
        Cog(Clock,V(67,-5.6,156),East,18,3,9,.1,Brass);
        // The indices and the two fired hands read against the gear.
        const V Dial(70.6,-8,214);
        Graduations(Clock,Dial,Right,Rise,22.,26.,24,2,Midnight);
        for(int K:{0,1})
        {
            const double A=K?.94:2.56;
            const V Pin=Dial+East*(3.+K),Along=Right*cos(A)+Rise*sin(A),Across=East^Along;
            const Paint& Hue=K?Cream:Midnight;
            const V Tip=Pin+Along*(K?24.:18.);
            for(double S:{-1.,1.})
                Shard(Clock,Pin-Along*4.,Pin+Across*(S*2.4),Tip,East,Hue);
        }
        Spun(Clock,Dial,East,14,{{.4,2.2,Walnut},{4.6,3.,Brass},{5.6,2.2,Gold},{6.,0.,Brass}});
        const V Bob(77,24,106);
        Rod(Clock,V(77,0,254),Bob,1.6,Brass,6);
        Spun(Clock,Bob,East,22,{{-3.2,0.,Penny},{-2.8,9.,Penny},{-1.6,12.4,Tint(Copper,.8)},{0.,13.6,Copper},{1.6,12.4,Copper},{2.8,9.,Copper},{3.2,0.,Tint(Copper,1.12)}});
        Star(Clock,Bob+East*3.9,Right,Rise,11,Gold);

        // An orrery circles the upper room, 245 cm above its floor. Every world is one
        // skin, with belts that fade into it and a pale pole.
        const int Heavens=Pier[1];
        const V Hub(0,0,614);
        auto World=[&](V Heart,double R,V Pole,const Paint& Land,const Paint& Cloud)
        {
            Spun(Heavens,Heart,Pole,18,{{-R,0.,Tint(Land,.62)},{-.92*R,.39*R,Tint(Land,.74)},{-.7*R,.714*R,Mix(Land,Cloud,.3)},{-.38*R,.925*R,Tint(Land,.88)},
                {0.,R,Mix(Land,Cloud,.55)},{.38*R,.925*R,Land},{.7*R,.714*R,Mix(Land,Cloud,.25)},{.92*R,.39*R,Mix(Land,Cloud,.8)},{R,0.,Cloud}});
        };
        Hoop(Heavens,Hub,Rise,84,6,Amber,36);
        for(int N=0;N<3;++N)
        {
            const double Orbit=110.+N*50.,A=.7+N*2.2;
            const V Spoke(cos(A),sin(A),0.),Place=Hub+Spoke*Orbit;
            Hoop(Heavens,Hub,Rise,Orbit,2.2,Brass,40+8*N,4);
            Rod(Heavens,Hub+Spoke*50.,Hub+Spoke*210.,2,Penny);
            if(N<2)Knob(Heavens,Hub+Spoke*212.,4.,Spoke);
            if(N==0)World(Place,13.,V(.3,-.2,1.).GetSafeNormal(),Coral,Cream);
            if(N==2)World(Place,13.,V(-.2,.34,1.).GetSafeNormal(),Patina[3],Cream);
            if(N!=1)continue;
            // The big one leans, and its ring leans with it.
            const V Pole=V(.4,.2,1.).GetSafeNormal();
            World(Place,18.,Pole,Ice,Night);
            Spun(Heavens,Place,Pole,32,{{0.,24.,Tint(Gold,.8)},{-1.2,27.6,Tint(Gold,.66)},{0.,32.,Gold},{1.2,27.6,Gold},{0.,24.,Tint(Gold,.8)}});
        }
    }

    // The two upper floors share one plan: a half on either side of the pier and
    // a narrow back on either side of the stair well.
    void Floor(int (&Ids)[4],double Top)
    {
        const double Low=Top-Deep,Over=Top+.8;
        for(int J:{0,1})
        {
            const double S=Way(J);
            const FFace Bow(V::ZeroVector,S*Eighth),Stern(V::ZeroVector,S*3.*Eighth);
            const int Front=Ids[J]=Kit.Panel(Part::Floor);
            Mass(Front,Plan,V(-235,0,Low),V(567,S*235.,Top),Cedar);
            Mass(Front,Plan,V(-235,S*235.,Low),V(235,S*567.,Top),Cedar);
            Mass(Front,Bow,V(330,-235,Low),V(567,235,Top),Cedar);
            const int Back=Ids[J+2]=Kit.Panel(Part::Floor);
            Mass(Back,Plan,V(-567,0,Low),V(-415,S*235.,Top),Cedar);
            Mass(Back,Plan,V(-400,S*232.,Low),V(-235,S*400.,Top),Cedar);
            Mass(Back,Plan,V(-318,S*400.,Low),V(-235,S*484.,Top),Cedar);
            Mass(Back,Plan,V(-484,S*232.,Low),V(-400,S*316.,Top),Cedar);
            Mass(Back,Stern,V(505,-235,Low),V(567,235,Top),Cedar);
            if(!Ornate)continue;
            // Every other board is a shade lighter, cut to the line of the walls.
            for(int N=0;N<12;N+=2)
            {
                const double Y0=N*47.,Y1=Y0+47.,X0=FMath::Min(567.,801.9-Y0),X1=FMath::Min(567.,801.9-Y1);
                const double Well=N<5?-415.:-235.;
                Patch(Front,V(-235,S*Y0,Over),V(X0,S*Y0,Over),V(X1,S*Y1,Over),V(-235,S*Y1,Over),V::UpVector,Deal);
                Patch(Back,V(-X0,S*Y0,Over),V(Well,S*Y0,Over),V(Well,S*Y1,Over),V(-X1,S*Y1,Over),V::UpVector,Deal);
            }
        }
    }
    void LowerFloor()
    {
        Floor(LowFloor,Loft);
        for(int J:{0,1})
        {
            Kit.RestOn(LowFloor[J],DoorJamb[J]);
            Kit.RestOn(LowFloor[J],Pier[0]);
        }
        for(int K=1;K<8;++K)
            for(int Piece:Pieces[K])Kit.RestOn(LowFloor[Piece],Ground[K]);
        if(!Ornate)return;
        for(int J:{0,1})
        {
            const double S=Way(J);
            const int Front=LowFloor[J],Back=LowFloor[J+2];
            for(double Y:{90.,250.,410.})
                Trim(Front,Plan,V(-230,S*Y-8.,303),V(FMath::Min(520.,740.-Y),S*Y+8.,322),Walnut);
            Lamp(Front,V(262,S*250.,304),6,17);
            Lamp(Front,V(-130,S*410.,304),6,15);
            Inlay(Front,J,Loft+1.4,150,176,Night);
            Inlay(Front,J,Loft+1.8,176,181,Gold);
            // No gutter where the terrace and the run meet the wall.
            Gutter(Front,Bay(0),567,0,S*237.,Loft);
            Gutter(Front,Bay(J?1:7),567,-237,J?212:237,Loft);
            Gutter(Back,Bay(J?3:5),567,J?-212:-237,237,Loft);
            Gutter(Back,Bay(4),567,0,-S*237.,Loft);
        }
    }
    // The underside is the painted sky of the room below. The top is laid out
    // like the setting circle of an instrument.
    void UpperFloor()
    {
        Floor(HighFloor,Summit);
        for(int K=0;K<8;++K)
            for(int Piece:Pieces[K])Kit.RestOn(HighFloor[Piece],Upper[K]);
        for(int J:{0,1})Kit.RestOn(HighFloor[J],Pier[1]);
        if(!Ornate)return;
        constexpr double Sky=665.2;
        const V Down=-V::UpVector,Right=V::RightVector,Rise=V::ForwardVector;
        for(int J:{0,1})
        {
            const double S=Way(J);
            const int Front=HighFloor[J],Back=HighFloor[J+2];
            const V Fore[]={V(-235,0,Sky),V(527,0,Sky),V(527,S*218.,Sky),V(218,S*527.,Sky),V(-235,S*527.,Sky)};
            const V Aft[]={V(-235,S*232.,Sky),V(-235,S*510.,Sky),V(-513,S*232.,Sky)};
            const V Strip[]={V(-527,0,Sky),V(-415,0,Sky),V(-415,S*232.,Sky),V(-513,S*232.,Sky),V(-527,S*218.,Sky)};
            Cut(Front,Fore,Down,Midnight);
            Cut(Back,Aft,Down,Midnight);
            Cut(Back,Strip,Down,Midnight);
            Figure(Front,J,V(J?235.:275.,S*247.,Sky-.6),Right,Rise,J?150.:160.,145,22);
            Star(Back,V(-330,S*330.,Sky-.8),Right,Rise,20,Gold);
            Star(Back,V(-470,S*120.,Sky-.8),Right,Rise,14,Gold);
            Lamp(Front,V(322,S*150.,Sky),6,16);

            Inlay(Front,J,Summit+1.4,176,214,Night);
            Inlay(Front,J,Summit+1.8,214,219,Gold);
            Inlay(Front,J,Summit+1.5,170,176,Brass);
            // Twelve beams of a marquetry compass. Its ends stop on this
            // piece of the deck even when the neighbouring floor falls.
            for(int N=0;N<6;++N)
            {
                const double A=S*(N+.5)*UE_DOUBLE_PI/6.;
                Star(Front,V(cos(A)*195.,sin(A)*195.,Summit+2.),V::ForwardVector,V::RightVector,N%3?9.:14.,Cream);
                const V D=Compass(A),Start=D*88.+V(0,0,Summit+1.5),Tip=D*164.+V(0,0,Summit+1.5);
                const V Mid=D*141.+V(0,0,Summit+1.5),Aside=(V::UpVector^D)*(N%2?12.:18.);
                Shard(Front,Start,Mid+Aside,Tip,V::UpVector,Midnight);
                Shard(Front,Start,Mid-Aside,Tip,V::UpVector,Brass);
                for(int K=1;K<6;++K)
                {
                    if(K==3)continue;
                    const V Ray=Compass(A+S*(K-3)*Tau/72.),Across=(V::UpVector^Ray)*1.4;
                    const V Outer=Ray*214.+V(0,0,Summit+2.1),Inner=Outer-Ray*(K%2?8.:13.);
                    Patch(Front,Inner-Across,Outer-Across,Outer+Across,Inner+Across,V::UpVector,Gold);
                }
            }
        }
    }

    // Orrery room: boarded walls over a painted frieze. It looks down the path
    // through a wide lookout, and opens on the terrace and the toboggan run.
    void OrreryRoom()
    {
        constexpr double Within=528.,Skin=556.,High=666.,Frieze=443.;
        constexpr FGap Gaps[]={{150.,445.,585.},{},{105.,Loft,597.},{},{},{66.,445.,580.},{105.,Loft,597.},{}};
        const V Rise=V::UpVector;
        for(int K=0;K<8;++K)
        {
            const int Id=Upper[K]=Kit.Panel(Part::Timber);
            const FFace F=Bay(K),Corner(V::ZeroVector,(K+.5)*Eighth);
            const FGap& Gap=Gaps[K];
            Wall(Id,F,Within,Skin,231,Loft,High,Gap,Larch);
            if(K)Kit.RestOn(Id,Ground[K]);
            else for(int Jamb:DoorJamb)Kit.RestOn(Id,Jamb);
            for(int Piece:Pieces[K])Kit.RestOn(Id,LowFloor[Piece]);
            if(!Ornate)continue;

            const bool Door=Gap.Half>0. && Gap.Sill<=Loft;
            const double Edge=Gap.Half>0.?Gap.Half+22.:0.,Clear=Door?Edge:0.;
            for(double S:{-1.,1.})
            {
                Trim(Id,F,V(553,S*Clear,Loft+2.),V(561,S*230.,Frieze),Night);
                Trim(Id,F,V(552,S*Edge,Frieze),V(564,S*232.,Frieze+8.),Cream);
                Trim(Id,F,V(522,S*Clear,Loft),V(530,S*215.,Loft+88.),Cedar);
                Trim(Id,F,V(520,S*Clear,Loft+88.),V(530,S*214.,Loft+94.),Walnut);
                if(Door)Star(Id,F(561.6,S*179.,396),F.Side(),Rise,30,Gold);
                for(double Y:{64.,111.,158.,205.})
                    if(Y>Gap.Half+30.)Trim(Id,F,V(554,S*Y-4.,Frieze+8.),V(561,S*Y+4.,641),Cedar);
            }
            if(!Door)Figure(Id,(K+2)%3,F(561.6,0,396),F.Side(),Rise,176,35,15);
            Trim(Id,F,V(551,-233,640),V(565,233,667),Walnut);
            Trim(Id,Corner,V(582,-15,Loft),V(609,15,664),Cedar);
            Trim(Id,Corner,V(552,-12,Loft),V(574,12,664),Cedar);
            if(Gap.Half<=0.)Oculus(Id,F,Skin,Within,0.,545.,42.);
            else Frame(Id,F,Within,Skin,Gap,Loft,22.,Cream);
            if(Gap.Half>0. && !Door)Drift(Id,F(563,4.-Gap.Half,446),F(563,Gap.Half-4.,446),7,8);
        }

        // A copper awning over the lookout, pitched to shed its snow.
        const FQuat Pitch(V::RightVector,.519);
        const V Hood(598,0,617),Fall=Pitch.GetAxisX(),Proud=Pitch.GetAxisZ();
        Kit.Solid(Upper[0],Hood,V(48,170,3),Copper,Pitch);
        if(!Ornate)return;
        for(int N=-2;N<=2;++N)Kit.Box(Upper[0],Hood+V(0,N*82.,0)+Proud*4.,V(48,3,4),Penny,Pitch);
        for(double S:{-1.,1.})
            Spar(Upper[0],V(558,S*160.,556),V(626,S*160.,594),4,5,Walnut);
        // Part of the snow has slid already. What is left holds on to the wall, and rolls
        // over at a hem that wanders from one seam to the next.
        Sheet(Upper[0],5,8,Proud,[&](int J,int I)
        {
            static constexpr double Down[]={0.,.52,.84,.97,1.},Lift[]={11.,12.4,10.8,6.4,2.4,-.8};
            const double U=I/8.,Y=FMath::Lerp(-168.,167.,U),Full=FMath::Sqrt(FMath::Min(1.,5.*FMath::Min(U,1.-U)));
            const double Hem=FMath::Lerp(8.,-7.,FMath::SmoothStep(10.,84.,Y))+3.*sin(.045*Y+.6)-9.*(1.-Full);
            // It turns in under itself, but not at the two ends, where it is thin.
            const double Way=J<5?Down[J]:FMath::Lerp(1.05,.94,Full);
            return Hood+V(0,Y,0)+Fall*FMath::Lerp(-46.,Hem,Way)+Proud*(3.+Lift[J]*Full);
        },[](int J,int){return J<4?Snow:Shade;});
        Icicles(Upper[0],V(638,-162,592),V(638,162,592),9,26);
    }

    // The gallery is four sections of two bays each. Every breastwork is a panel
    // of its own, and one of them stands open for the stair from the terrace.
    void Gallery()
    {
        for(int N=0;N<4;++N)
        {
            const int Id=Walkway[N]=Kit.Panel(Part::Floor);
            for(int K:{2*N,2*N+1})
            {
                const FFace F=Bay(K),Corner(V::ZeroVector,(K+.5)*Eighth);
                Mass(Id,F,V(566,-295,Summit-Deep),V(712,295,Summit),Cedar);
                Kit.RestOn(Id,Upper[K]);
                if(!Ornate)continue;
                for(int B=-6;B<6;B+=2)
                {
                    const double Y0=B/6.,Y1=(B+1.)/6.,Over=Summit+.8;
                    Patch(Id,F(568,Y0*235.,Over),F(692,Y0*286.,Over),F(692,Y1*286.,Over),F(568,Y1*235.,Over),V::UpVector,Deal);
                }
                for(double Y:{-150.,0.,150.})Trim(Id,F,V(565,Y-6.,648),V(706,Y+6.,667),Walnut);
                // The edge board stops on either side of the terrace stair.
                const double Gate=K==2?95.:0.;
                for(double S:{-1.,1.})
                {
                    Trim(Id,F,V(708,S*Gate,659),V(720,S*298.,692),Walnut);
                    Icicles(Id,F(717,S*(Gate+6.),659),F(717,S*284.,659),5,30);
                }
                Spar(Id,Corner(598,0,576),Corner(748,0,661),7,9,Walnut);
                Lamp(Id,Corner(706,0,632),12,15);
            }
        }
        for(int K=0;K<8;++K)
        {
            const int Id=Rails[K]=Kit.Panel(Part::Timber);
            const FFace F=Bay(K),Corner(V::ZeroVector,(K+.5)*Eighth);
            Kit.RestOn(Id,Walkway[K/2]);
            if(K==2)for(double S:{-1.,1.})Rail(Id,F(700,S*95.,Summit),F(700,S*293.,Summit),95,true);
            else Rail(Id,F(700,-293,Summit),F(700,293,Summit),95,true);
            Trim(Id,Corner,V(746,-11,Summit),V(770,11,Summit+107.),Walnut);
            Knob(Id,Corner(758,0,Summit+117.),11);
        }
    }

    // The drum is sixteen flats in eight bays: five long windows, a door to the
    // gallery on either side and a blind bay behind.
    void DrumRoom()
    {
        constexpr double Within=480.,Skin=504.,Half=100.4,Sill=Summit+95.,Head=945.;
        const V Rise=V::UpVector;
        for(int K=0;K<8;++K)
        {
            const int Id=Drum[K]=Kit.Panel(Part::Timber);
            const bool Door=K==2 || K==6,Blind=K==4;
            for(int Piece:Pieces[K])Kit.RestOn(Id,HighFloor[Piece]);
            for(double S:{-1.,1.})
            {
                // Along this flat, S points away from the middle of the bay.
                const FFace F(V::ZeroVector,K*Eighth+S*Facet*.5);
                Mass(Id,F,V(Within,-Half,Blind?Summit:Head),V(Skin,Half,Spring),Night);
                if(Door)Mass(Id,F,V(Within,S*4.6,Summit),V(Skin,S*Half,Head),Night);
                else if(!Blind)
                {
                    Mass(Id,F,V(Within,-Half,Summit),V(Skin,Half,Sill),Night);
                    Mass(Id,F,V(Within,S*78.,Sill),V(Skin,S*Half,Head),Night);
                }
                if(!Ornate)continue;
                Trim(Id,F,V(474,-95,Head+8.),V(482,95,Head+15.),Ember);
                if(Blind)
                {
                    Figure(Id,S<0.?0:2,F(504.8,0,834),F.Side(),Rise,72,104,17);
                    continue;
                }
                if(Door)
                {
                    Trim(Id,F,V(474,S*5.6,Summit),V(512,S*25.,Head+4.),Cream);
                    Trim(Id,F,V(473,-S*100.,Head+1.),V(514,S*29.,Head+17.),Cream);
                    Sconce(Id,F,Skin,S*62.,Summit+232.,13);
                    Star(Id,F(504.8,S*62.,Summit+110.),F.Side(),Rise,24,Gold);
                    continue;
                }
                Trim(Id,F,V(474,-101,Sill-9.),V(513,101,Sill+.8),Cream);
                Trim(Id,F,V(500,-101,Head+1.),V(511,101,Head+9.),Cream);
                Trim(Id,F,V(502,-99,Head+9.),V(509,99,Head+15.),Brass);
                const V Pin=F(504.,0,Summit+45.);
                Spun(Id,Pin,F.Out(),16,{{-1.,27.,Midnight},{2.,29.,Copper},{4.,27.,Brass},{4.,24.,Gold},
                    {3.,22.,Midnight},{3.,0.,Night}});
                for(double Sign:{-1.,1.})
                {
                    const V Wing=Pin+F.Side()*(Sign*24.)+F.Out();
                    const V Tip=Wing+F.Side()*(Sign*48.);
                    Shard(Id,Wing-Rise*12.,Wing+Rise*12.,Tip,F.Out(),Copper);
                    Star(Id,Tip+F.Out(),F.Side(),Rise,6.,Cream);
                }
                Star(Id,Pin+F.Out()*3.6,F.Side(),Rise,20.,Gold);
            }
            const FFace Corner(V::ZeroVector,(K+.5)*Eighth);
            Trim(Id,Corner,V(474,-13,Summit),V(521,13,Spring-14.),Cream);
            Star(Id,Corner(521.8,0,866),Corner.Side(),Rise,11,Gold);
        }
        // The crank that walks the whole dome round. The shaft stands far enough off the wall for
        // the wheel to turn, and two brackets on the window jamb carry it in brass bearings.
        const FFace Winch=Flat(5);
        const V Wheel=Winch(453,-89,Summit+120.),Pinion=Winch(453,-89,988);
        Tube(Drum[3],1,10,[&](int J){return FKnot{J?Pinion:Wheel,3.};},Penny);
        for(double Up:{Summit+154.,Summit+234.})
        {
            Spun(Drum[3],Winch(480.4,-89,Up),-Winch.Out(),10,{{0.,6.4,Tint(Penny,.6)},{2.2,6.,Penny},{5.,3.4,Penny},{9.,2.4,Penny},{24.,2.8,Penny}});
            Spun(Drum[3],Winch(453,-89,Up),Rise,12,{{-5.,3.,Tint(Brass,.6)},{-4.2,4.8,Brass},{4.2,4.8,Brass},{5.,3.,Tint(Brass,.6)}});
        }
        // The pinion shows its face to the room, and a plain lid is enough for its back.
        Cog(Drum[3],Pinion,-Rise,24,4,13,0.,Brass);
        Spun(Drum[3],Pinion,Rise,13,{{3.9,23.,Tint(Brass,.8)},{3.9,0.,Tint(Brass,.8)}});
        Hoop(Drum[3],Wheel,Rise,21,2.4,Brass,28,7);
        for(const V& Arm:{Winch.Side(),Winch.Out()})
            Tube(Drum[3],4,6,[&](int J){return FKnot{Wheel+Arm*(10.2*(J-2)),J%2?1.4:1.9};},Brass);
        // The boss, and a grip worn thin in the middle.
        Spun(Drum[3],Wheel,Rise,12,{{-6.4,0.,Tint(Brass,1.15)},{-5.6,2.8,Brass},{-3.4,4.6,Brass},{-2.8,5.8,Brass},{2.8,5.8,Brass},{4.2,4.8,Brass},{7.,3.,Tint(Brass,.7)}});
        Spun(Drum[3],Wheel-Winch.Out()*21.,Rise,10,{{0.,2.,Tint(Walnut,.7)},{3.,3.,Walnut},{9.,2.4,Walnut},{14.,3.3,Walnut},{16.4,2.4,Tint(Walnut,1.3)},{17.,0.,Tint(Walnut,1.3)}});
    }

    // Corners of the dome, sixteen to a ring and four rings to the crown.
    static V Node(int I,int Row)
    {
        const double A=I*Facet,B=Row*Facet;
        return V(cos(A)*cos(B)*Sweep,sin(A)*cos(B)*Sweep,Spring+sin(B)*Sweep);
    }
    // How far the copper is beaten out from a flat sheet (0) towards a true sphere (1).
    // The last row is left flatter, because a glider can land on it.
    static double Fullness(double Row){return FMath::Lerp(.6,.25,FMath::SmoothStep(1.,3.,Row));}
    // A place on the skin, counted in corners round the dome and in rings up it. The seams
    // stay where the corners are, and Proud lifts it off the copper.
    static V Shell(double I,double Row,double Proud=0.)
    {
        const V Hub(0,0,Spring);
        const int Left=FMath::FloorToInt32(I),Ring=FMath::Clamp(FMath::FloorToInt32(Row),0,2);
        const V Low=FMath::Lerp(Node(Left,Ring),Node(Left+1,Ring),I-Left),High=FMath::Lerp(Node(Left,Ring+1),Node(Left+1,Ring+1),I-Left);
        const V Flat=FMath::Lerp(Low,High,Row-Ring),Way=(Flat-Hub).GetSafeNormal();
        return FMath::Lerp(Flat,Hub+Way*Sweep,Fullness(Row))+Way*Proud;
    }
    // Where the skin of the first leaf comes within Off of the middle of the slit, counted
    // from its far seam. The second leaf is its mirror image, counted back from 4.
    static double Brink(double Row,double Off=Slit)
    {
        const V Aside(sin(Bearing),-cos(Bearing),0.);
        double Shut=0.,Open=2.;
        for(int N=0;N<14;++N)
        {
            const double Mid=(Shut+Open)*.5;
            ((Shell(Mid,Row)|Aside)>Off?Shut:Open)=Mid;
        }
        return Shut;
    }
    // What the slit has left of sheet I on one level. Gap is -1 when it opens to the right
    // of the sheet, 1 when it opens to the left and 0 on every other leaf.
    static FVector2D Span(int I,int Gap,double Row)
    {
        double From=I,To=I+1.;
        if(Gap<0)To=FMath::Clamp(Brink(Row),From,To);
        if(Gap>0)From=FMath::Clamp(4.-Brink(Row),From,To);
        if(FMath::Abs(To-1.)<.00025)To=1.;
        if(FMath::Abs(From-3.)<.00025)From=3.;
        return FVector2D(From,To);
    }
    static double Course(int K,double Notch)
    {
        if(K<=18)return K/9.;
        return K<=21?FMath::Lerp(2.,Notch,(K-18)/3.):FMath::Lerp(Notch,3.,(K-21)/6.);
    }
    // One sheet of the dome, or of the lining if Proud is below zero. All of them are lit
    // as parts of one ball, so nothing but the seams and the patina tells them apart. One
    // that the slit has swallowed by its last level comes to a point there. That level is a
    // single corner, and a fan runs out to it from the level before.
    void Beat(int Id,int I,int Gap,int Band,double Notch,double Proud,const Paint& Low,const Paint& High)
    {
        constexpr int Cuts=9,Next=Cuts+1;
        const bool Within=Proud<0.;
        const V Hub(0,0,Spring);
        // Every edge has the same sampling as the sheet on its other side.
        // All of the last course visits the notch, including the blind bays.
        const bool Pointed=Band==2 && (I==1 || I==2);
        const int Rows=Pointed?3:Cuts;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Tip=First+Rows*Next;
        for(int K=0;K<=Rows;++K)
        {
            const double Row=Course(Band*Cuts+K,Notch);
            const FVector2D Reach=Span(I,Gap,Row);
            for(int N=0;N<=(Pointed && K==Rows?0:Cuts);++N)
            {
                const double U=N/double(Cuts),At=Pointed && K==Rows?(I==1?1.:3.):FMath::Lerp(Reach.X,Reach.Y,U);
                const V Spot=Shell(At,Row,Proud),Way=(Spot-Hub).GetSafeNormal();
                Paint Tone=Mix(Low,High,Row-Band);
                if(Within)
                {
                    // A single tilted band of sky runs across the whole vault.
                    const double Wave=Way.Z-.54+.29*Way.X+.16*sin(5.*Way.Y+Way.X);
                    const double Veil=FMath::Exp(-19.*Wave*Wave);
                    const double Edge=Wave+.06*sin(14.*Way.X+11.*Way.Y);
                    Tone=Mix(Tone,Paint(0x51378e,.6f,0.f,.18f),.75*Veil);
                    Tone=Mix(Tone,Paint(0x4783b0,.6f,0.f,.26f),.78*FMath::Exp(-145.*Edge*Edge));
                }
                else
                {
                    // Streaks left by thawing snow. Darker metal around each
                    // joint gives way to a little exposed copper at the foot.
                    const double Stain=.5+.5*sin(At*19.+.44*sin(Row*6.+At)+2.*sin(At*5.));
                    const double Dry=sin(U*UE_DOUBLE_PI)*sin(UE_DOUBLE_PI*(Row-Band));
                    Tone=Mix(Tone,Patina[3],.3*Stain);
                    Tone=Mix(Tone,Copper,.36*(1.-FMath::SmoothStep(.06,.3,Row)));
                    Tone=Tint(Tone,.78+.24*Dry+.1*Stain);
                }
                Mesh.Vertex(Kit.At(Spot),Kit.Heading.RotateVector(Within?-Way:Way),Tone);
                if(K==Rows || N==Cuts)continue;
                const int A=First+K*Next+N;
                if(Pointed && K+1==Rows)
                {
                    Mesh.Tri(A,Within?A+1:Tip,Within?Tip:A+1);
                    continue;
                }
                Mesh.Tri(A,Within?A+1:A+Next+1,Within?A+Next+1:A+1);
                Mesh.Tri(A,Within?A+Next+1:A+Next,Within?A+Next:A+Next+1);
            }
        }
    }
    // A rolled seam along a line on the skin, Wide to either side of it. Line answers with
    // a corner and a ring for each share of the way.
    template<class FLine>
    void Seam(int Id,int Steps,FLine&& Line,double Wide,double High,const Paint& Tone,bool Inner=false)
    {
        // Across, up, and how the light leans over it.
        static constexpr double Fold[][4]={{-1.,0.,-.9,.3},{-.6,1.,-.45,.9},{.6,1.,.45,.9},{1.,0.,.9,.3}};
        const V Hub(0,0,Spring);
        auto Place=[&](double T){const FVector2D Spot=Line(T);return Shell(Spot.X,Spot.Y,Inner?-10.:0.);};
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(int J=0;J<=Steps;++J)
        {
            const double T=double(J)/Steps,Here=FMath::Clamp(T,.01,.99);
            const V Foot=Place(T),Way=(Foot-Hub).GetSafeNormal()*(Inner?-1.:1.);
            const V Aside=((Place(Here+.01)-Place(Here-.01))^Way).GetSafeNormal();
            for(int K=0;K<4;++K)
            {
                Mesh.Vertex(Kit.At(Foot+Aside*(Fold[K][0]*Wide)+Way*(Fold[K][1]*(High+1.)-1.)),
                    Kit.Heading.RotateVector((Aside*Fold[K][2]+Way*Fold[K][3]).GetSafeNormal()),K%3?Tone:Tint(Tone,.66));
                if(!J || K==3)continue;
                const int A=First+4*J-4+K;
                Mesh.Tri(A,A+5,A+1);
                Mesh.Tri(A,A+4,A+5);
            }
        }
    }
    // The snow that has stayed on a sheet beside the crown. Its hem is rolled and sags
    // between the seams, and it thins out on either side of the weather.
    void Blanket(int Id,int I)
    {
        auto Melt=[](int M){return .18+.46*FMath::Frac(M*.618);};
        // The fold returns into the metal along its lower edge. Adjacent
        // leaves use the same drift depth at their common seam.
        static constexpr double Fold[]={.021,-.026,-.035,.016,.12,.41,.72,1.};
        static constexpr double Depth[]={0.,.32,.67,.91,.98,1.12,1.,.86};
        const V Hub(0,0,Spring);
        Sheet(Id,7,9,(Shell(I+.5,2.6)-Hub).GetSafeNormal(),[&](int J,int K)
        {
            const double T=K/9.,At=I+T;
            const double Curl=.09+.036*sin(At*8.);
            const double Hem=2.+FMath::Lerp(Melt(I),Melt(I+1),T)-Curl*sin(T*UE_DOUBLE_PI);
            const double Full=FMath::SmoothStep(0.,.78,FMath::Min(At-6.,14.-At));
            const double Gust=13.+1.8*cos(At*5.)+1.1*sin(At*13.);
            const double Row=FMath::Lerp(Hem,3.,Fold[J]);
            return Shell(At,Row,Depth[J]*(1.8+Gust*Full)-2.1);
        },[&](int J,int K)
        {
            static constexpr double Light[]={0.,.1,.42,.79,.9,1.,.96,.72};
            return Mix(Shade,Snow,Light[J]*(.96+.04*sin(3.*I+K/3.)));
        });
    }
    // The block behind one cut of the dome. It is as wide as the cut is on
    // average, which keeps it out of the slit.
    void Bear(int Id,const FRim& Rim,V Out,double Thick)
    {
        if(Rim.Num()<3)return;
        const V Level=(V::UpVector^Out).GetSafeNormal(),Climb=Out^Level;
        double Area=0.,Middle=0.,Low=DBL_MAX,High=-DBL_MAX;
        for(int I=0;I<Rim.Num();++I)
        {
            const double Up=Rim[I]|Climb;
            Low=FMath::Min(Low,Up);
            High=FMath::Max(High,Up);
            if(I<2)continue;
            const double Slice=(((Rim[I-1]-Rim[0])^(Rim[I]-Rim[0]))|Out)*.5;
            Area+=Slice;
            Middle+=Slice*((Rim[0]+Rim[I-1]+Rim[I])|Level)/3.;
        }
        if(FMath::Abs(Area)<2000.)return;
        const double Tall=High-Low,Wide=FMath::Abs(Area)/Tall;
        const V Heart=Out*((Rim[0]|Out)-Thick*.5)+Level*(Middle/Area)+Climb*((Low+High)*.5);
        Kit.Block(Id,Heart,V(Thick*.5,Wide*.5,Tall*.5),FRotationMatrix::MakeFromXZ(Out,Climb).ToQuat());
    }
    // One lunar phase per leaf, including the two on the shutter faces.
    // The bright limb is circular. The terminator is the projection of a
    // great circle, so quarter moons have a straight edge.
    void Moon(int Id,V Heart,double R,int Phase)
    {
        const V Out=(Heart-V(0,0,Spring)).GetSafeNormal();
        const V Right=(V::UpVector^Out).GetSafeNormal(),Up=Out^Right;
        const Paint Sky(0x162761,.37f,.1f,.16f),Light(0xffefbf,.28f,.13f,.98f);
        const double Low=R>40.?-10.:-5.;
        Spun(Id,Heart,Out,36,{{Low,.96*R,Tint(Penny,.54)},{3.,R,Penny},{7.,R,Copper},{10.,.95*R,Tint(Brass,1.2)},
            {10.,.95*R,Midnight},{10.,.8*R,Midnight},{10.,.8*R,Brass},{12.,.77*R,Gold},{11.,.74*R,Brass},
            {10.,.72*R,Sky},{10.,0.,Midnight}});
        Graduations(Id,Heart+Out*10.5,Right,Up,.81*R,.94*R,36,3,Gold);
        if(Phase==0)
        {
            Star(Id,Heart+Out*11.,Right,Up,.58*R,Light);
            return;
        }
        const double Dark=cos(Phase*Eighth),Hand=Phase>4?-1.:1.;
        Sheet(Id,20,6,Out,[&](int J,int I)
        {
            const double A=(J/20.-.5)*UE_DOUBLE_PI*.99;
            const double Y=sin(A),X=Hand*cos(A)*FMath::Lerp(Dark,1.,I/6.);
            return Heart+(Right*X+Up*Y)*(.66*R)+Out*(11.+3.*(1.-X*X-Y*Y));
        },[&](int J,int I)
        {
            const double T=I/6.;
            return Mix(Amber,Light,.42+.48*sin(J*UE_DOUBLE_PI/20.)+.1*T);
        });
    }

    // Eight leaves of verdigris, painted with stars inside. The slit is cut out of
    // the first two, and its shutters lie folded back on either side.
    void Dome()
    {
        const V Hub(0,0,Spring),Across(-sin(Bearing),cos(Bearing),0.),Rise=V::UpVector;
        // The slit narrows the two sheets beside it. On its way to the crown it swallows
        // the nearer one, and Notch is the level where it reaches the seam between them.
        double Notch=2.;
        for(double Step=.5;Step>1.e-6;Step*=.5)if((Shell(1.,Notch+Step)|-Across)>Slit)Notch+=Step;
        for(int J=0;J<8;++J)
        {
            const int Id=Leaves[J]=Kit.Panel(Part::Roof);
            for(int K:{J,(J+1)%8})Kit.RestOn(Id,Drum[K]);
            const bool Open=J<2;
            const int Gap=Open?(J?1:-1):0;
            const V Side=J?Across:-Across;
            for(int I:{2*J,2*J+1})
            {
                for(int Row=0;Row<3;++Row)
                {
                    FRim Rim={Node(I,Row),Node(I+1,Row),Node(I+1,Row+1),Node(I,Row+1)};
                    const V Out=((Rim[2]-Rim[0])^(Rim[3]-Rim[1])).GetSafeNormal();
                    if(Open)Rim=Pare(Rim,Side,Slit);
                    if(Open && Row<2)
                    {
                        // Scaling from the hub keeps the shutter whole across a seam.
                        FRim Shutter=Pare(Pare(Rim,Side,Slit+10.),-Side,-Slit-124.);
                        for(V& Spot:Shutter)Spot=Hub+(Spot-Hub)*1.045;
                        Bear(Id,Shutter,Out,9);
                    }
                    Bear(Id,Rim,Out,14);
                    if(!Ornate || Rim.Num()<3)continue;

                    const Paint& Verdigris=Patina[(I*5+Row*3)%4];
                    Beat(Id,I,Gap,Row,Notch,0.,Tint(Verdigris,.84),Tint(Verdigris,1.06));
                    Beat(Id,I,Gap,Row,Notch,-10.,Mix(Midnight,Night,.36-.12*Row),Mix(Midnight,Night,.24-.12*Row));
                    for(int N=0;N<3;++N)
                    {
                        // Positive weights keep every star on its own sheet.
                        V Spot=V::ZeroVector;
                        double Sum=0.;
                        for(const V& End:Rim)
                        {
                            const double Weight=Frost.FRandRange(.12f,1.f);
                            Spot+=End*Weight;
                            Sum+=Weight;
                        }
                        // The lining is beaten out with the copper, and the star with both.
                        const V Flat=Spot/Sum-Hub,Way=Flat.GetSafeNormal(),East=(Rise^Way).GetSafeNormal();
                        const double Reach=FMath::Lerp(Flat.Size(),Sweep,Fullness(FMath::Asin(Way.Z)/Facet))-13.;
                        Star(Id,Hub+Way*Reach,-East,Way^East,Frost.FRandRange(5.f,12.f),N?Cream:Gold);
                    }
                    // The weather side keeps its snow.
                    if(Row==2 && I>5 && I<14)Blanket(Id,I);
                }
                if(!Ornate)continue;
                // A rolled seam runs down every corner as far as the slit allows, and a finer
                // one round either ring between the rows.
                const double Stop=!Open || I==0?3.:I==2?0.:Notch;
                if(Stop>0.)
                {
                    auto Run=[&](double T){return FVector2D(I,T*Stop);};
                    Seam(Id,18,Run,5.,7.4,Copper);
                    Seam(Id,18,Run,3.2,3.,Brass,true);
                }
                for(double Ring:{1.,2.})
                {
                    const FVector2D Reach=Span(I,Gap,Ring);
                    if(Reach.Y-Reach.X<=.01)continue;
                    auto Run=[&](double T){return FVector2D(FMath::Lerp(Reach.X,Reach.Y,T),Ring);};
                    Seam(Id,9,Run,4.,4.6,Penny);
                    Seam(Id,9,Run,2.6,2.2,Copper,true);
                }
            }
            if(!Ornate)continue;

            // The ring the dome turns on, in one curve to a leaf and toothed for the crank.
            const double From=2.*J*Facet,To=From+2.*Facet;
            Spun(Id,V::ZeroVector,Rise,6,{{966.,502.,Tint(Copper,.56)},{966.,531.4,Tint(Copper,.66)},{969.,534.6,Copper},{987.4,534.6,Copper},{992.,517.,Tint(Copper,1.14)}},From,To);
            Spun(Id,V::ZeroVector,Rise,6,{{993.,507.,Penny},{993.,491.,Tint(Penny,1.1)},{990.,488.6,Penny},{983.,488.6,Tint(Penny,.8)},{981.,507.,Tint(Penny,.6)}},From,To);
            // The teeth narrow to their tips like those of a cog, and their roots are in the ring.
            for(int N=0;N<6;++N)
            {
                const FFace F(V::ZeroVector,From+(N+.5)*Facet/3.);
                const V Root[]={F(532,-9,971),F(532,9,971),F(532,9,986),F(532,-9,986)};
                const V Tip[]={F(543,-6,973.4),F(543,6,973.4),F(543,6,983.6),F(543,-6,983.6)};
                Patch(Id,Tip[0],Tip[1],Tip[2],Tip[3],F.Out(),Tint(Brass,1.1));
                for(int K=0;K<4;++K)
                {
                    const int Next=(K+1)%4;
                    Patch(Id,Root[K],Root[Next],Tip[Next],Tip[K],Root[K]+Root[Next]-Root[0]-Root[2],Brass);
                }
            }

            // The thickness of a leaf shows at its edges once a neighbour or the crown has gone.
            for(int End:{0,1})
            {
                if(Open && End!=J)continue;
                const double At=2.*(J+End);
                Sheet(Id,27,1,Compass(At*Facet+UE_DOUBLE_HALF_PI)*(End?1.:-1.),
                    [&](int K,int N){return Shell(At,Course(K,Notch),N?-10.:0.);},[](int,int){return Penny;});
            }
            const double Top=Brink(3.),Here=J==1?4.-Top:2.*J,There=J==0?Top:2.*J+2.;
            const int Count=Open?9:18;
            Sheet(Id,1,Count,Rise,[&](int K,int N){return Shell(FMath::Lerp(Here,There,double(N)/Count),3.,K?-10.:0.);},[](int,int){return Penny;});
            if(!Open)
            {
                Moon(Id,Shell(J*2.+1.,1.46),54.,8-J);
                continue;
            }

            // A copper rail guards the edge of the slit. The shutter lies folded back beside
            // it, and is the same skin again a hand's breadth further out.
            Bent(Id,27,[&](double T){const double At=Brink(3.*T);return Shell(J?4.-At:At,3.*T);},Side,[](double){return 6.;},16.,Copper);
            auto Flap=[&](double K,double Off,double Under)
            {
                const double Row=K/3.,At=Brink(Row,Off);
                const V Way=Shell(J?4.-At:At,Row)-Hub;
                return Hub+Way*1.045-Way.GetSafeNormal()*Under;
            };
            const V Front=Shell(J?2.6:1.4,1.)-Hub;
            constexpr double Near=Slit+10.,Far=Slit+124.;
            Moon(Id,Flap(3,(Near+Far)*.5,0.),34.,J?7:0);
            Sheet(Id,18,6,Front,[&](int K,int N){return Flap(K/3.,FMath::Lerp(Near,Far,N/6.),0.);},[](int K,int N)
            {
                return Tint(Copper,(N%6?.82:.54)+.018*K);
            });
            Sheet(Id,18,6,-Front,[&](int K,int N){return Flap(K/3.,FMath::Lerp(Near,Far,N/6.),9.);},[](int,int){return Penny;});
            for(int End:{0,1})
            {
                Sheet(Id,18,1,Side*(End?1.:-1.),[&](int K,int N){return Flap(K/3.,End?Far:Near,N?9.:0.);},[](int,int){return Penny;});
                Sheet(Id,1,6,Rise*(End?1.:-1.),[&](int K,int N){return Flap(End*6,FMath::Lerp(Near,Far,N/6.),K?9.:0.);},[](int,int){return Penny;});
                // Raised guides and the stays that keep the blind captive
                // when it is pulled back from the slit.
                const double Track=End?Far-12.:Near+12.;
                Bent(Id,18,[&](double T){return Flap(6.*T,Track,-1.2);},Side,[](double){return 3.6;},3.2,Brass);
                for(double At:{.45,1.65,4.35,5.55})
                {
                    const V Stud=Flap(At,Track,0.);
                    Spun(Id,Stud,(Stud-Hub).GetSafeNormal(),12,{{-1.,8.,Tint(Penny,.56)},{4.,9.,Copper},{6.,8.,Brass},
                        {6.4,5.6,Walnut},{7.4,4.6,Brass},{9.,2.,Gold},{9.2,0.,Gold}});
                }
            }
        }
    }

    // The crown holds the leaves together above the slit and lifts the beacon, a
    // star with a long point on every side and a short one in every corner.
    void Beacon()
    {
        const V Rise=V::UpVector;
        const int Crown=Kit.Panel(Part::Roof);
        for(int Leaf:Leaves)Kit.RestOn(Crown,Leaf);
        Kit.Block(Crown,V(0,0,1492),V(140,140,30),FQuat(Rise,Facet));
        Kit.Block(Crown,V(0,0,1556),V(32,32,34));
        // The painted ceiling, a rolled rim and the copper are one turned piece. The seams of the
        // leaves end under that rim, which stands high enough to cover them. From there the copper
        // sweeps up ever steeper. The snow lies on it like a cushion, round the foot of a brass finial.
        Spun(Crown,V::ZeroVector,Rise,40,{{1466.,0.,Midnight},{1466.,204.,Midnight},{1466.,204.,Tint(Penny,.56)},{1458.4,208.,Tint(Penny,.6)},{1458.7,214.,Tint(Penny,.76)},
            {1462.2,218.6,Penny},{1468.,219.3,Penny},{1472.6,215.8,Tint(Penny,1.1)},{1473.5,210.7,Tint(Penny,1.1)},{1473.5,210.7,Tint(Copper,.76)},{1479.6,190.,Tint(Copper,.92)},
            {1489.,170.,Tint(Copper,1.04)},{1505.,152.,Tint(Copper,1.1)}});
        Spun(Crown,V::ZeroVector,Rise,40,{{1503.,150.,Shade},{1509.,156.,Shade},{1519.,149.,Snow},{1529.,118.,Snow},{1536.,76.,Snow},{1538.4,38.,Snow}});
        Spun(Crown,V::ZeroVector,Rise,22,{{1535.,45.8,Tint(Brass,.62)},{1540.4,42.4,Brass},{1549.,31.4,Brass},{1560.,25.4,Brass},{1572.,25.,Brass},{1581.,28.6,Brass},
            {1587.6,28.4,Brass},{1591.,21.,Tint(Brass,1.12)},{1591.6,0.,Brass}});

        const int Lantern=Kit.Panel(Part::Prop,130);
        const V Heart(0,0,1668);
        Kit.Block(Lantern,Heart,V(44,44,58));
        Kit.RestOn(Lantern,Crown);
        if(!Ornate)return;
        // Looking up from the eyepiece, the seams of the vault meet the
        // rays of a sun. The dial on the ceiling faces down into the room.
        const V Zenith(0,0,1466);
        Spun(Crown,Zenith,-Rise,48,{{-2.,194.,Tint(Penny,.64)},{4.,193.,Brass},{7.,188.,Gold},
            {7.,184.,Copper},{5.,182.,Walnut},{5.,182.,Night},{5.,161.,Night},
            {5.,161.,Brass},{7.,158.,Gold},{6.,154.,Brass},{-1.,152.,Penny}});
        Graduations(Crown,Zenith-Rise*5.7,V::RightVector,V::ForwardVector,162.,181.,96,6,Gold);
        for(int J=0;J<16;++J)
        {
            const V Along=Compass(J*Facet),Across=Rise^Along;
            const V Tip=Zenith+Along*(J%2?108.:150.)+Rise*.4;
            const V Near=Zenith+Along*45.+Rise*.4,Peak=Zenith+Along*60.-Rise*12.;
            for(double S:{-1.,1.})
                Shard(Crown,Near+Across*(S*8.),Peak,Tip,-Rise,S<0.?Penny:Gold);
            Star(Crown,Zenith+Compass((J+.5)*Facet)*129.-Rise*1.5,V::RightVector,V::ForwardVector,7.,Cream);
        }
        Spun(Crown,Zenith,-Rise,36,{{-1.,55.,Penny},{7.,59.,Brass},{12.,57.,Gold},{15.,52.,Brass},{13.,49.,Penny},
            {13.,49.,Ember},{19.,42.,Amber},{24.,28.,Gold},{27.,0.,Cream}});
        constexpr double Core=26.;
        // The flame is in the heart of it, so every point is a shade deeper than its root.
        auto Ray=[&](V Tip,V A,V B,const Paint& Tone)
        {
            auto& Mesh=Kit.Art(Lantern);
            const int First=Mesh.P.Num();
            Shard(Lantern,Heart+Tip,Heart+A,Heart+B,A+B,Tone);
            Mesh.Colors[First]=Tint(Tone,.68).Color;
        };
        for(int Axis=0;Axis<3;++Axis)for(double S:{-1.,1.})
        {
            V Tip=V::ZeroVector,Rim[4];
            Tip[Axis]=S*92.;
            for(int N=0;N<4;++N)
            {
                Rim[N]=V::ZeroVector;
                Rim[N][Axis]=S*Core;
                Rim[N][(Axis+1+N%2)%3]=N<2?Core:-Core;
            }
            for(int N=0;N<4;++N)
            {
                const V A=Rim[N],B=Rim[(N+1)%4];
                Ray(Tip,A,B,N%2?Amber:Gold);
            }
        }
        for(double X:{-1.,1.})for(double Y:{-1.,1.})for(double Z:{-1.,1.})
        {
            const V Tip=V(X,Y,Z)*36.,Rim[]={V(X,Y,0)*Core,V(0,Y,Z)*Core,V(X,0,Z)*Core};
            for(int N=0;N<3;++N)
            {
                const V A=Rim[N],B=Rim[(N+1)%3];
                Ray(Tip,A,B,N?Ember:Amber);
            }
        }
        Hoop(Lantern,Heart,V::ForwardVector,104,3.6,Brass,44,4);
        Hoop(Lantern,Heart,V::RightVector,97,3,Brass,44,4);
        // A tilted ecliptic carries twelve glass markers. Its dark enamel
        // edge silhouettes the fire of the star in the centre.
        const V Pole=V(.48,-.46,1.).GetSafeNormal(),West=(Rise^Pole).GetSafeNormal(),North=Pole^West;
        Spun(Lantern,Heart,Pole,48,{{-2.,99.,Penny},{-3.,103.,Gold},{-2.8,111.,Brass},{-1.6,114.,Midnight},
            {1.6,114.,Midnight},{2.8,111.,Brass},{3.,103.,Gold},{2.,99.,Penny},{-2.,99.,Penny}});
        for(int J=0;J<12;++J)
        {
            const V D=West*cos(J*Tau/12.)+North*sin(J*Tau/12.);
            const Paint& Glass=J%3?Amber:Lens;
            Spun(Lantern,Heart+D*109.,D,10,{{0.,5.,Penny},{5.,6.4,Brass},{7.,5.,Gold},{8.,3.,Penny},
                {8.,3.,Glass},{12.,4.8,Glass},{15.,3.,Glass},{J%3?16.:25.,0.,Cream}});
        }
    }

    // Divisions on a flat brass or enamel ring. The shorter graduations
    // leave the inner part of the scale free for the index.
    void Graduations(int Id,V Pin,V Right,V Up,double Inner,double Outer,int Count,int Major,const Paint& Tone)
    {
        const V Out=Right^Up;
        for(int I=0;I<Count;++I)
        {
            const double A=Tau*I/Count;
            const V D=Right*cos(A)+Up*sin(A),Cross=Up*cos(A)-Right*sin(A);
            const bool Long=I%Major==0;
            const V Side=Cross*((Long?.13:.059)*Outer*Tau/Count);
            const V Start=Pin+D*(Long?Inner:FMath::Lerp(Inner,Outer,.47)),End=Pin+D*Outer;
            Patch(Id,Start-Side,End-Side,End+Side,Start+Side,Out,Long?Tone:Tint(Tone,.72));
        }
    }

    // The objective catches a ribbon of aurora over a deep blue horizon.
    // Both the highlight and the little points of light follow the actual
    // curvature of the lens. Right and Up lie in its tangent plane.
    void Objective(int Id,V Pivot,V Sight,V Right,V Up)
    {
        constexpr int Around=56,Rings=14;
        constexpr double Radius=57.2;
        const Paint Blue(0x283283,.1f,.16f,.26f),Sky(0x32b1f4,.1f,.14f,.6f);
        const Paint Mint(0x86ffdf,.11f,.14f,.74f),White(0xf0ffff,.1f,.08f,1.15f);
        auto Depth=[](double R){return 685.2-17.2*R*R/(Radius*Radius);};
        auto& Mesh=Kit.Art(Id);
        const int Pole=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Pivot+Sight*Depth(0.)),Kit.Heading.RotateVector(Sight),Mix(Blue,Sky,.36));
        for(int J=1;J<=Rings;++J)
        {
            const int First=Mesh.P.Num();
            const double T=double(J)/Rings,R=Radius*T;
            for(int I=0;I<Around;++I)
            {
                const double A=I*Tau/Around,X=T*cos(A),Y=T*sin(A);
                const V D=Right*cos(A)+Up*sin(A);
                const V Normal=(Sight+D*(34.4*T/Radius)).GetSafeNormal();
                const double Arc=Y-.28-.15*sin(4.*X-.4),Rim=FMath::SmoothStep(.82,1.,T);
                const double Belt=FMath::Clamp(.44+.39*Y+.22*sin(5.*T-2.*Y),0.,1.);
                Paint Tone=Mix(Blue,Sky,Belt);
                Tone=Mix(Tone,Mint,.82*FMath::Exp(-51.*Arc*Arc));
                Tone=Mix(Tone,Lens,.56*FMath::Exp(-120.*(T-.82)*(T-.82)));
                Mesh.Vertex(Kit.At(Pivot+Sight*Depth(R)+D*R),Kit.Heading.RotateVector(Normal),Mix(Tone,Blue,.83*Rim));
                const int Next=(I+1)%Around,Near=J==1?Pole:First-Around+I;
                Mesh.Tri(Near,First+Next,First+I);
                if(J>1)Mesh.Tri(Near,First-Around+Next,First+Next);
            }
        }
        Sheet(Id,2,18,Sight,[&](int J,int I)
        {
            const double T=I/18.,A=.98+1.58*T,R=45.-J*5.*sin(UE_DOUBLE_PI*(.028+.944*T));
            return Pivot+Sight*(Depth(R)+.62)+(Right*cos(A)+Up*sin(A))*R;
        },[&](int J,int){return J==2?Lens:White;});
        for(int K=0;K<3;++K)
        {
            const double A=K==0?.58:K==1?.42:3.8,R=K==0?30.:K==1?39.:42.;
            const V D=Right*cos(A)+Up*sin(A);
            const V Axis=(Sight+D*(34.4*R/(Radius*Radius))).GetSafeNormal();
            const V Cross=(Up^Axis).GetSafeNormal();
            Star(Id,Pivot+Sight*(Depth(R)+.76)+D*R,Cross,Axis^Cross,K==0?8.:3.2,White);
        }
    }

    // The bell is lined with dark copper to keep false light out of the
    // instrument. Twelve leaves of fired blue enamel climb to its rolled lip.
    void Aperture(int Id,V Pivot,V Sight,V Right,V Up)
    {
        const Paint Shadow=Tint(Penny,.26),Bright=Tint(Brass,1.24);
        Spun(Id,Pivot,Sight,48,{{635.,43.,Tint(Brass,.56)},{638.,48.,Brass},{641.,51.2,Bright},
            {645.,51.6,Brass},{656.,53.,Copper},{666.,55.6,Copper},{676.,59.,Copper},{685.,63.,Brass},
            {690.,67.4,Brass},{693.,71.,Bright},{696.,72.,Brass},{699.,71.,Bright},{700.,69.,Brass},
            {700.,69.,Tint(Brass,.66)},{700.,64.,Tint(Brass,.8)},{700.,64.,Bright},{699.,62.,Brass},{696.,61.,Copper},
            {690.,60.,Shadow},{677.,58.,Shadow},{668.,57.,Tint(Midnight,.44)}});
        static constexpr double Along[]={645.,647.,656.,666.,676.,685.,688.,690.};
        static constexpr double Reach[]={50.,52.,53.,55.6,59.,63.,65.,66.};
        for(int K=0;K<12;++K)
        {
            const double Angle=(K+.5)*Tau/12.;
            auto Out=[&](double A){return Right*cos(A)+Up*sin(A);};
            Sheet(Id,7,6,Out(Angle),[&](int J,int I)
            {
                const double T=J/7.,U=I/3.-1.;
                const double Full=sin(UE_DOUBLE_PI*T);
                const double A=Angle+U*(.044+.172*Full);
                return Pivot+Sight*Along[J]+Out(A)*(Reach[J]+(3.-4.*U*U)*Full);
            },[&](int J,int I)
            {
                if(I<=1 || I>=5 || J==1 || J==6)return Bright;
                return Mix(Night,Patina[1],(I==3?.46:.16)+.06*J);
            });
        }
        Graduations(Id,Pivot+Sight*700.5,Right,Up,64.4,68.8,72,6,Midnight);
        Objective(Id,Pivot,Sight,Right,Up);
    }

    // The three figures on the outside frieze are repeated in gold leaf
    // on the telescope. Lay them out on a flat chart, then curl each
    // point and every line of the chart onto the blue barrel.
    void StarChart(int Id,V Pivot,V Sight,V Right,V Up)
    {
        auto& Mesh=Kit.Art(Id);
        auto Radial=[&](double A){return Right*cos(A)+Up*sin(A);};
        auto Place=[&](double X,double Y,double R){return Pivot+Sight*X+Radial(Y/40.)*R;};
        for(int K=0;K<3;++K)
        {
            const FSign& Sign=Signs[K];
            const double Centre=40.*(K*Tau/3.-Tau/12.);
            auto Abscissa=[&](int I){return 296.+101.*Sign.Stars[I][0];};
            auto Height=[&](int I){return Centre+30.*Sign.Stars[I][1];};
            for(int J=0;J<Sign.Links;++J)
            {
                const int A=Sign.Lines[J][0],B=Sign.Lines[J][1];
                const FVector2D Run=FVector2D(Abscissa(B)-Abscissa(A),Height(B)-Height(A)).GetSafeNormal();
                Sheet(Id,6,1,Radial(Centre/40.),[&](int N,int I)
                {
                    const double T=N/6.,Side=I?1.1:-1.1;
                    return Place(FMath::Lerp(Abscissa(A),Abscissa(B),T)-Side*Run.Y,
                        FMath::Lerp(Height(A),Height(B),T)+Side*Run.X,40.64);
                },[](int,int){return Thread;});
            }
            for(int J=0;J<Sign.Count;++J)
            {
                const int First=Mesh.P.Num();
                for(int I=0;I<=8;++I)
                {
                    const double B=(I-1)*Eighth,R=I?Sign.Stars[J][2]*(I%2?10.8:3.6):0.;
                    const double X=Abscissa(J)+R*sin(B),Y=Height(J)+R*cos(B);
                    const V Spot=Place(X,Y,I?41.24:43.4);
                    Mesh.Vertex(Kit.At(Spot),Kit.Heading.RotateVector(Radial(Y/40.)),I?Gold:Amber);
                    if(I)Mesh.Tri(First,First+1+I%8,First+I);
                }
            }
        }
        // The atlas is indexed at both ends. Six long strokes mark the
        // hours on each band, and half hours fall between them.
        for(double S:{-1.,1.})
        {
            const double X=296.+S*122.;
            Spun(Id,Pivot+Sight*X,Sight,36,{{-3.8,39.6,Penny},{-2.,41.8,Brass},{0.,42.6,Gold},{2.,41.8,Brass},{3.8,39.6,Penny}});
            for(int K=0;K<36;++K)
            {
                const double A=K*Tau/36.,Long=K%6?K%3?4.:7.:11.;
                const V D=Radial(A),Side=Radial(A+Tau*.25)*(K%3?.68:1.2);
                const V Start=Pivot+D*40.65+Sight*(X-S*3.),End=Start-Sight*(S*Long);
                Patch(Id,Start-Side,End-Side,End+Side,Start+Side,D,K%3?Cream:Gold);
            }
        }
    }

    // A satin copper draw tube. Shallow flutes alternate with raised
    // runners of brass between the two leather collars.
    void DrawTube(int Id,V Pivot,V Sight,V Right,V Up)
    {
        const Paint Leather(0x713439,.68f),Bright=Tint(Brass,1.16);
        for(double X:{464.,614.})
        {
            Spun(Id,Pivot+Sight*X,Sight,40,{{-8.,43.5,Tint(Brass,.5)},{-6.,46.6,Bright},{-4.,47.,Brass},
                {-3.4,46.4,Leather},{3.4,46.4,Leather},{4.,47.,Brass},{6.,46.6,Bright},{8.,43.5,Tint(Brass,.5)}});
        }
        for(int K=0;K<12;++K)
        {
            const double A=Tau*K/12.;
            const V D=Right*cos(A)+Up*sin(A);
            Sheet(Id,6,6,D,[&](int J,int I)
            {
                static constexpr double Along[]={465.,474.,490.,536.,588.,603.,614.};
                static constexpr double Width[]={.12,.22,.2,.138,.2,.22,.12};
                const double U=I/3.-1.,Angle=A+Width[J]*U;
                const double R=43.5+(K%3?2.:3.4)*(1.-U*U);
                return Pivot+Sight*Along[J]+(Right*cos(Angle)+Up*sin(Angle))*R;
            },[&](int J,int I)
            {
                if(K%3==0)return I==3?Bright:Brass;
                return Mix(Penny,Tint(Copper,1.24),I==3?.33+.6*sin(J*Tau/12.):.15);
            });
            if(K%3)continue;
            for(double X:{464.,614.})
                Spun(Id,Pivot+Sight*X,D,10,{{44.,3.3,Tint(Brass,.5)},{47.,3.6,Brass},{49.,2.4,Bright},{49.6,0.,Brass}});
        }
    }

    // The altitude scale stays with the fork. Its red pointer is keyed
    // directly to the optical axis, with a little sapphire at the pivot.
    void Altitude(int Id,V Pivot,const FFace& Mount,V Sight)
    {
        const V Axle=-Mount.Side(),Right=Mount.Out(),Rise=V::UpVector;
        const Paint Ivory(0xffe3ad,.48f),Blue(0x1650a1,.18f,.2f,.35f);
        Spun(Id,Pivot,Axle,36,{{73.,12.,Penny},{75.,17.,Copper},{75.6,24.,Penny},{77.,27.,Copper},
            {79.,28.4,Brass},{82.,28.,Tint(Brass,1.16)},{84.,26.,Brass},{84.,24.,Penny},{82.,23.,Walnut},
            {82.,23.,Ivory},{82.,0.,Ivory}});
        const V Face=Pivot+Axle*82.45;
        Graduations(Id,Face,Right,Rise,16.4,22.,36,3,Midnight);
        const V Pin=Face+Axle*1.6,Across=(Axle^Sight)*2.2;
        for(double S:{-1.,1.})
        {
            const V Point=Pin+Sight*(S>0.?20.6:-10.);
            Shard(Id,Pin-Across,Point,Pin+Across,Axle,S>0.?Coral:Midnight);
        }
        Spun(Id,Pin,Axle,16,{{-2.6,4.8,Penny},{.6,5.,Brass},{1.8,4.,Gold},{1.7,3.2,Midnight},
            {2.6,2.8,Blue},{3.4,1.8,Blue},{3.6,0.,Lens}});
    }

    // The azimuth circle stands above a granite foot. Its four index
    // blocks are part of the pedestal and point to the same divisions.
    void Azimuth(int Id)
    {
        const V Base(0,0,Summit),Rise=V::UpVector;
        const Paint Ink(0x152663,.36f,.16f),Light=Tint(Brass,1.22);
        Spun(Id,Base,Rise,48,{{14.,0.,Walnut},{14.,65.,Tint(Penny,.56)},{16.,69.,Copper},{18.,71.,Brass},
            {21.,71.,Light},{23.,69.,Brass},{23.,69.,Ink},{23.,60.,Ink},{23.,60.,Penny},
            {24.,58.,Light},{25.,55.,Brass},{25.,40.,Penny}});
        Graduations(Id,Base+Rise*23.55,V::ForwardVector,V::RightVector,60.6,68.2,96,4,Gold);
        for(int K=0;K<4;++K)
        {
            const FFace F(Base,Bearing+K*UE_DOUBLE_HALF_PI);
            Trim(Id,F,V(41.,-25.,25.),V(44.,25.,76.),Penny);
            Trim(Id,F,V(43.,-21.,29.),V(45.,21.,73.),Ink);
            Star(Id,F(45.7,0,52.),F.Side(),Rise,17.,Gold);
            for(double S:{-1.,1.})
            {
                Trim(Id,F,V(41.,S*30.,22.),V(46.,S*36.,78.),Copper);
                for(double H:{35.,68.})
                    Spun(Id,F(45.,S*33.,H),F.Out(),8,{{0.,2.5,Penny},{1.8,2.6,Brass},{2.8,1.8,Light},{3.,0.,Brass}});
            }
            Shard(Id,F(44.,-8.,32.),F(44.,8.,32.),F(65.,0.,24.6),Rise,Coral);
        }
    }

    // The great telescope is trained through the slit. It stands on the pier and
    // on nothing else, so it can be felled from three floors down.
    void Telescope()
    {
        const int Id=Kit.Panel(Part::Prop,240);
        Kit.RestOn(Id,Pier[1]);
        const FFace Mount(V::ZeroVector,Bearing);
        const FQuat Aim=Slope(Bearing,1.,.8391);
        const V Pivot(0,0,895),Sight=Aim.GetAxisX(),Top=Aim.GetAxisZ();
        Mass(Id,Mount,V(-42,-42,Summit),V(42,42,Summit+104.),Walnut);
        // The two arms stop a body as plain boxes. What is seen of them is cast, further down.
        for(double S:{-1.,1.})Kit.Block(Id,Mount(0,S*64.,Summit+156.),V(20,10,72),Mount.Q);
        Kit.Block(Id,Pivot+Sight*255.,V(440,46,46),Aim);
        if(!Ornate)return;

        // One glass from the eye to the sky. A rolled collar of brass
        // covers every joint between the lengths of tube.
        constexpr int Sides=32;
        const FQuat Lie=Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Sight));
        auto& Mesh=Kit.Art(Id);
        auto Barrel=[&](double From,double To,double R,const Paint& Tone){Mesh.Lathe(Kit.At(Pivot),From,To,R,R,Tone,Sides,0.,Tau,Lie);};
        auto Collar=[&](double Along,double Half,double R0,double R,double R1)
        {
            Spun(Id,Pivot+Sight*Along,Sight,Sides,{{-Half,R0,Tint(Brass,.56)},{-.85*Half,FMath::Lerp(R0,R,.53),Tint(Brass,.72)},{-.47*Half,FMath::Lerp(R0,R,.88),Tint(Brass,.9)},
                {0.,R,Brass},{.6*Half,FMath::Lerp(R1,R,.8),Brass},{Half,R1,Tint(Brass,.62)}});
        };
        Spun(Id,Pivot,Sight,Sides,{{-150.,32.,Tint(Walnut,.54)},{-139.,32.,Walnut},{-127.,32.,Tint(Cedar,.82)},
            {-73.,32.,Walnut},{-56.,32.,Tint(Walnut,.56)}});
        Collar(-55,8,31.6,37.4,34.6);
        Spun(Id,Pivot,Sight,Sides,{{-52.,35.,Penny},{-32.,35.,Copper},{3.,35.,Tint(Copper,.78)},
            {55.,35.,Tint(Copper,1.12)},{129.,35.,Copper},{152.,35.,Penny}});
        Collar(156,9,34.6,42.4,39.6);
        const Paint Azure(0x273891,.29f,.16f,.12f),Mid(0x184887,.24f,.12f,.14f);
        Spun(Id,Pivot,Sight,Sides,{{160.,40.,Tint(Azure,.6)},{193.,40.,Azure},{297.,40.,Mid},{392.,40.,Azure},{432.,40.,Tint(Azure,.65)}});
        Collar(437,10,39.6,46.6,43.6);
        Barrel(442,642,44,Copper);

        // The eye end. A cup of turned wood holds a small round lens, and its lip is rolled for
        // the brow. It sits in a brass tube that slides in and out of the back plate, which has the
        // same sides as the barrel it closes.
        Spun(Id,Pivot,Sight,24,{{-209.,0.,Tint(Lens,1.1)},{-207.4,7.4,Tint(Lens,.45)},{-207.4,7.4,Tint(Walnut,.5)},{-212.6,10.4,Walnut},{-214.,12.,Tint(Walnut,1.2)},
            {-213.9,13.2,Tint(Walnut,1.3)},{-212.6,14.3,Walnut},{-210.,14.5,Walnut},{-200.,12.4,Walnut},{-188.4,12.,Tint(Walnut,.7)}});
        Spun(Id,Pivot,Sight,Sides,{{-189.,11.,Tint(Brass,.5)},{-189.,20.6,Tint(Brass,.66)},{-187.,22.6,Brass},{-182.,22.6,Brass},{-180.,20.8,Tint(Brass,.8)},{-180.,20.8,Brass},
            {-158.,20.8,Tint(Brass,.8)},{-158.,20.8,Tint(Brass,.66)},{-155.6,26.6,Tint(Brass,.8)},{-153.8,31.,Brass},{-151.4,33.2,Brass},{-148.4,33.9,Brass},{-145.6,33.,Brass},{-144.,31.2,Tint(Brass,.62)}});
        for(double S:{-1.,1.})Spun(Id,Pivot-Sight*169.,Aim.GetAxisY()*S,16,{{19.,2.2,Tint(Brass,.7)},{26.2,2.2,Tint(Brass,.8)},{26.6,5.4,Tint(Brass,.8)},{27.8,6.5,Brass},{30.6,6.5,Brass},{31.9,5.2,Brass},{32.4,0.,Tint(Brass,1.1)}});

        // Twin knurled edges on the focuser. They leave room between
        // them for the pair of screws that clamp the eyepiece in place.
        for(double X:{-184.,-161.})
        {
            const V Centre=Pivot+Sight*X;
            const double R=X<-180.?22.6:20.8;
            Spun(Id,Centre,Sight,Sides,{{-2.8,R-.5,Tint(Brass,.54)},{-2.,R+1.,Brass},{2.,R+1.,Brass},{2.8,R-.5,Penny}});
            for(int K=0;K<24;++K)
            {
                const V D=Aim.RotateVector(V(0,cos(K*Tau/24.),sin(K*Tau/24.)));
                const V Grip=Centre+D*(R+.84);
                Spar(Id,Grip-Sight*2.,Grip+Sight*2.,1.1,.68,Tint(Brass,.68),D);
            }
        }
        Aperture(Id,Pivot,Sight,Aim.GetAxisY(),Top);

        StarChart(Id,Pivot,Sight,Aim.GetAxisY(),Top);
        DrawTube(Id,Pivot,Sight,Aim.GetAxisY(),Top);

        // The finder rides on two turned posts, each with a clamp round the tube. A ring just short
        // of the flare keeps the light even along all of the straight part.
        Spun(Id,Pivot+Top*60.,Sight,16,{{-131.,0.,Tint(Lens,.9)},{-130.,5.4,Tint(Lens,.42)},{-130.,5.4,Tint(Walnut,.6)},{-133.2,7.,Walnut},{-134.2,8.,Tint(Walnut,1.2)},{-134.1,9.,Tint(Walnut,1.3)},
            {-132.8,9.6,Walnut},{-126.,8.8,Walnut},{-122.4,9.4,Walnut},{-121.4,8.4,Tint(Walnut,.7)},{-121.4,8.4,Brass},{80.,8.7,Brass},{84.,9.,Brass},{92.,11.,Brass},{108.,12.8,Brass},{110.,11.6,Tint(Brass,1.12)},
            {104.,9.8,Tint(Penny,.5)},{104.,9.8,Tint(Lens,.42)},{107.,0.,Lens}});
        for(double Out:{-76.,50.})
        {
            const V Place=Pivot+Sight*Out;
            const double Low=Out<0.?31.:34.;
            Spun(Id,Place,Top,10,{{Low,6.6,Tint(Penny,.6)},{Low+3.4,6.2,Penny},{Low+5.8,3.6,Penny},{Low+9.,2.7,Penny},{46.6,2.7,Penny},{53.,3.4,Tint(Penny,.7)}});
            Spun(Id,Place+Top*60.,Sight,16,{{-3.6,8.2,Tint(Penny,.6)},{-2.6,10.6,Penny},{2.6,10.6,Penny},{3.6,8.2,Tint(Penny,.6)}});
        }

        // The fork is three castings. A yoke lies on the pedestal, and each arm flares at the
        // foot and ends in a round head about the trunnion.
        const V Side=Mount.Side(),Rise=V::UpVector,Wheel=Mount(0,94,841);
        const FVector2D Yoke[]={{19.,-76.},{22.6,-75.},{25.,-72.6},{26.,-69.},{26.,69.},{25.,72.6},{22.6,75.},{19.,76.}};
        TArray<FVector2D,TInlineAllocator<16>> Arm={{20.,790.},{20.,796.4},{17.4,801.},{15.3,809.},{14.2,822.},{14.,846.},{14.3,866.},{15.3,877.6}};
        for(int K=0;K<7;++K)
        {
            const double A=FMath::DegreesToRadians(17.4*K-30.);
            Arm.Emplace(20.*cos(A),895.+20.*sin(A));
        }
        Trim(Id,Mount,V(-56,-56,Summit),V(56,56,Summit+16.),Granite);
        Azimuth(Id);
        Casting(Id,V::ZeroVector,Mount.Out(),Side,Yoke,Summit+84.,Summit+105.,2.4,Penny);
        for(double S:{-1.,1.})
        {
            Casting(Id,Side*(S*64.),Mount.Out(),Rise,Arm,-10.,10.,2.4,Penny);
            // A boss stands out from the barrel, and the trunnion runs from it to a bearing.
            Spun(Id,Pivot,Side*S,16,{{28.6,19.,Tint(Brass,.56)},{36.8,19.,Brass},{38.8,17.8,Brass},{40.6,15.2,Brass},{42.4,13.3,Tint(Brass,.8)},{49.8,13.,Brass},
                {49.8,13.,Tint(Brass,.6)},{50.4,17.2,Brass},{54.4,17.6,Brass}});
        }
        // It is capped on one side. On the other it carries the great wheel, which is broader
        // than the arm and so has a back.
        Altitude(Id,Pivot,Mount,Sight);
        Spun(Id,Pivot,Side,16,{{73.4,15.4,Tint(Brass,.6)},{76.4,15.,Brass},{78.4,13.,Tint(Brass,.7)}});
        Cog(Id,Mount(0,82,895),Side,34,4,14,0.,Brass,true);
        Cog(Id,Mount(0,82,841),Side,12,4,6,.3,Copper);
        // The hand wheel that raises it, on three turned spokes.
        Spun(Id,Mount(0,0,841),Side,12,{{73.4,5.6,Tint(Brass,.6)},{75.6,5.2,Brass},{76.8,2.9,Brass},{92.,2.8,Brass}});
        Hoop(Id,Wheel,Side,20,2.4,Walnut,28,7);
        Spun(Id,Wheel+Mount.Out()*17.32-Rise*10.,Side,12,{{-2.6,2.,Penny},{1.2,3.6,Brass},{3.2,3.5,Brass},
            {4.6,2.6,Cedar},{8.8,2.4,Walnut},{12.4,3.,Cedar},{14.,2.6,Brass},{14.4,0.,Brass}});
        for(int N=0;N<3;++N)
        {
            const double A=UE_DOUBLE_HALF_PI+N*Tau/3.;
            const V Spoke=Mount.Out()*cos(A)+Rise*sin(A);
            Tube(Id,3,6,[&](int J){return FKnot{Wheel+Spoke*(3.+5.4*J),J%3?1.4:1.9};},Brass);
        }
        Spun(Id,Wheel,Side,12,{{-4.4,2.8,Tint(Brass,.6)},{-3.4,5.,Brass},{3.,5.2,Brass},{4.6,4.,Brass},{5.4,2.4,Tint(Brass,.8)},{7.8,2.8,Brass},{9.6,1.4,Brass},{10.,0.,Tint(Brass,1.15)}});
        // The weight that balances it all hangs from a strap close to the eye end, where it
        // clears the pedestal.
        const V Weight=Pivot-Sight*130.;
        Spun(Id,Weight,Sight,Sides,{{-4.8,31.2,Tint(Brass,.6)},{-3.4,33.9,Brass},{3.4,33.9,Brass},{4.8,31.2,Tint(Brass,.6)}});
        Spun(Id,Weight,-Top,24,{{31.,6.8,Tint(Brass,.6)},{35.6,6.4,Brass},{38.,4.4,Brass},{40.4,4.2,Tint(Brass,.7)},{40.4,4.2,Tint(Penny,.6)},{40.8,12.8,Tint(Penny,.76)},{41.8,15.2,Penny},
            {44.,16.4,Penny},{59.,16.4,Penny},{61.2,15.2,Penny},{62.2,12.8,Penny},{62.6,4.4,Tint(Penny,.8)},{62.6,4.4,Brass},{65.4,3.2,Brass},{66.2,0.,Tint(Brass,1.1)}});
    }

    // Two flights share one well beside the pier. Cupboards fill the wedge under
    // the lowest treads, and boards guard the drop from both rooms above.
    void InnerStairs()
    {
        constexpr double Heading=-UE_DOUBLE_HALF_PI;
        const int Low=Kit.Stairs(V(-325,235,0),Heading,470,Loft,180,Cream,Night);
        Mass(Low,Plan,V(-411,-20,0),V(-239,60,98),Larch);
        Mass(Low,Plan,V(-411,60,0),V(-239,140,46),Larch);
        const int High=Kit.Stairs(V(-325,235,Loft),Heading,470,Summit-Loft,180,Cream,Night);
        Kit.RestOn(High,LowFloor[3]);
        for(int J:{0,1})
        {
            const int Below=Kit.Panel(Part::Timber),Above=Kit.Panel(Part::Timber);
            Rail(Below,V(-227,0,Loft),V(-227,J?170:-235,Loft),95,false);
            Kit.RestOn(Below,LowFloor[J]);
            Rail(Above,V(-227,0,Summit),V(-227,J?251:-235,Summit),95,false);
            Kit.RestOn(Above,HighFloor[J]);
        }
        const int End=Kit.Panel(Part::Timber);
        Rail(End,V(-415,243,Summit),V(-235,243,Summit),95,false);
        Kit.RestOn(End,HighFloor[3]);
        for(double Y:{-14.,22.})
        {
            Trim(Low,Plan,V(-241,Y,8),V(-236,Y+32.,90),Night);
            Ball(Low,V(-234,Y<0.?Y+27.:Y+5.,52),2.8,Brass,8);
        }
        Trim(Low,Plan,V(-241,66,8),V(-236,134,40),Night);
        Ball(Low,V(-234,100,30),2.8,Brass,8);
    }

    // What the watch left lying about: an atlas shelf on the open side of the
    // well, a chart under the oculus and a stool drawn up to the eyepiece.
    void Study()
    {
        const int Atlas=Kit.Panel(Part::Prop),Desk=Kit.Panel(Part::Prop),Stool=Kit.Panel(Part::Prop,60);
        Mass(Atlas,Plan,V(-478,-150,Summit),V(-418,150,Summit+110.),Walnut);
        for(int J:{2,3})Kit.RestOn(Atlas,HighFloor[J]);
        const FFace Nook(V(0,0,Loft),-Eighth),Perch(V(0,0,Summit),Bearing+UE_DOUBLE_PI);
        Mass(Desk,Nook,V(440,-70,0),V(505,70,78),Walnut);
        Kit.RestOn(Desk,LowFloor[0]);
        Mass(Stool,Perch,V(212,-22,0),V(256,22,45),Cedar);
        Kit.RestOn(Stool,HighFloor[0]);
        if(!Ornate)return;

        const V Rise=V::UpVector;
        const Paint Spines[]={Night,Coral,Patina[0],Cream,Copper};
        Trim(Atlas,Plan,V(-421,-143,Summit+7.),V(-417,143,Summit+103.),Midnight);
        Trim(Atlas,Plan,V(-421,-149,Summit+51.),V(-412,149,Summit+57.),Cedar);
        Trim(Atlas,Plan,V(-481,-153,Summit+103.),V(-411,153,Summit+110.8),Cedar);
        for(int N=0;N<14;++N)
        {
            const double Base=Summit+(N%2?57.:8.),Y=-138.+N/2*40.;
            Trim(Atlas,Plan,V(-420,Y,Base),V(-413,Y+Frost.FRandRange(24.f,37.f),Base+Frost.FRandRange(29.f,41.f)),Spines[(N*3+N/5)%5]);
            for(double Height:{3.,23.})Trim(Atlas,Plan,V(-414,Y+1.,Base+Height),V(-411.8,Y+23.,Base+Height+1.8),Brass);
            Star(Atlas,V(-412.4,Y+12.,Base+14.),V::RightVector,Rise,N%2?5.:7.,N%2?Gold:Cream);
        }
        // A star globe and a few rolled charts on top.
        const V Globe(-448,-72,Summit+142.);
        Spun(Atlas,V(-448,-72,Summit+110.),Rise,16,{{0.,17.,Tint(Walnut,.7)},{2.,17.6,Walnut},{4.,14.4,Tint(Walnut,1.3)},{6.,7.,Walnut},{9.,4.4,Walnut},{12.6,5.8,Walnut}});
        Spun(Atlas,Globe,Rise,20,{{-23.,0.,Midnight},{-21.2,9.,Midnight},{-15.4,17.2,Mix(Midnight,Night,.6)},{-5.4,22.4,Night},{5.4,22.4,Night},{15.4,17.2,Night},{21.2,9.,Tint(Night,1.2)},{23.,0.,Tint(Night,1.3)}});
        // It turns on two pins in a leaning ring.
        Hoop(Atlas,Globe,V(.35,0,1.).GetSafeNormal(),27,2,Brass,30,6);
        for(double S:{-1.,1.})Tube(Atlas,1,6,[&](int J){return FKnot{Globe+V(0,S*(J?26.:21.),0),1.2};},Brass);
        // Five gold stars on the side that faces the room.
        for(int N=0;N<5;++N)
        {
            const V Way=V(cos(.62*(N-2)),sin(.62*(N-2)),.5*sin(2.3*N+.6)).GetSafeNormal(),East=(Rise^Way).GetSafeNormal();
            Star(Atlas,Globe+Way*23.4,East,Way^East,N%2?2.6:3.8,Gold);
        }
        for(int N=0;N<3;++N)
            Rod(Atlas,V(-460+N*14,36+N*9,Summit+116.),V(-457+N*14,94+N*7,Summit+116.),5.4,N==1?Coral:Cream,12);

        Trim(Desk,Nook,V(445,-63,77),V(500,63,78.8),Night);
        Figure(Desk,1,Nook(472,0,79.2),Nook.Side(),-Nook.Out(),54,21,7);
        // A pair of dividers, about to step off the distance between
        // the two stars in the tail of the whale.
        const V Hinge=Nook(449,19,80.6);
        for(double Y:{36.,46.})Rod(Desk,Hinge,Nook(466,Y,79.9),.84,Brass,6);
        Spun(Desk,Hinge,Rise,10,{{-2.,2.6,Penny},{1.4,2.8,Brass},{2.4,1.8,Gold},{2.6,0.,Brass}});
        for(double S:{-1.,1.})
        {
            Trim(Desk,Nook,V(437,S*5.,38),V(441,S*64.,70),Cedar);
            Ball(Desk,Nook(435,S*34.,54),2.8,Brass,8);
        }
        // A lamp on a turned foot, and a cup.
        Spun(Desk,Nook(491,52,78),Rise,14,{{.4,8.,Tint(Brass,.6)},{1.8,8.4,Brass},{3.4,5.,Brass},{6.,2.4,Brass},{21.,1.9,Brass},{25.,4.6,Brass},{28.,5.4,Tint(Brass,1.1)}});
        Ball(Desk,Nook(491,52,112),9,Amber,14);
        Spun(Desk,Nook(491,52,112),Rise,14,{{3.,9.,Penny},{5.,10.,Brass},{6.,8.,Copper},{9.,4.,Brass},{12.,2.,Copper},{13.,0.,Gold}});
        Spun(Desk,Nook(453,-54,78),Rise,14,{{0.,3.4,Tint(Coral,.6)},{1.4,4.2,Coral},{9.6,4.9,Coral},{10.2,4.6,Tint(Coral,1.15)},{9.6,4.2,Coral},{7.6,4.,Tint(Coral,.5)},{7.6,0.,Tint(Walnut,.7)}});
        Tube(Desk,10,6,[&](int J)
        {
            const double A=(J/10.-.5)*UE_DOUBLE_PI;
            return FKnot{Nook(449.-4.*cos(A),-54,83.6+3.*sin(A)),.88};
        },Coral);
        Cushion(Stool,Perch,V(209.6,-24.4,38),V(258.4,24.4,49.6),Coral);
    }

    // The sled shed is built of timber on the +Y side. Its roof is the terrace.
    void SledShed()
    {
        constexpr double Low=-30.,High=321.,Within=314.,Skin=340.;
        constexpr FGap Fore{70.,112.,236.},Aft{60.,118.,232.};
        for(int& Id:Shed)Id=Kit.Panel(Part::Timber);
        // Beside the front stair, with the porch door beyond. The short returns
        // close the corners against the stone of the octagon.
        const FFace East(V(0,700,0),0.),West(V(0,1152,0),UE_DOUBLE_PI),North(V::ZeroVector,UE_DOUBLE_HALF_PI);
        Wall(Shed[0],East,Within,Skin,138,Low,High,Fore,Larch);
        Mass(Shed[0],Plan,V(Within,838,Low),V(Skin,1135,High),Larch);
        Mass(Shed[0],Plan,V(230,556,Low),V(Within,588,High),Larch);
        Mass(Shed[1],Plan,V(Within,1135,262),V(Skin,1344,High),Larch);
        Kit.RestOn(Shed[1],Shed[0]);
        Kit.RestOn(Shed[1],Shed[2]);
        Mass(Shed[2],Plan,V(0,1344,Low),V(Skin,1370,High),Larch);
        Mass(Shed[3],Plan,V(-Skin,1344,Low),V(0,1370,High),Larch);
        Mass(Shed[4],Plan,V(-Skin,562,Low),V(-Within,960,High),Larch);
        Mass(Shed[4],Plan,V(-Within,556,Low),V(-230,588,High),Larch);
        Wall(Shed[5],West,Within,Skin,192,Low,High,Aft,Larch);
        SkiRack(Shed[4],FFace(V(-314,770,0),0.),8,5);
        if(!Ornate)return;

        Frame(Shed[0],East,Within,Skin,Fore,0.,18.,Cream);
        Frame(Shed[5],West,Within,Skin,Aft,0.,18.,Cream);
        Trim(Shed[0],Plan,V(306,1117,0),V(348,1134,264),Cream);
        Trim(Shed[2],Plan,V(306,1345,0),V(348,1363,264),Cream);
        Trim(Shed[1],Plan,V(304,1115,263),V(351,1366,284),Cream);
        Trim(Shed[0],Plan,V(334,562,Low),V(349,1116,32),Gneiss);
        Trim(Shed[4],Plan,V(-349,562,Low),V(-334,960,32),Gneiss);
        Trim(Shed[5],Plan,V(-349,960,Low),V(-334,1378,32),Gneiss);
        for(double Y:{612.,664.,716.,768.,820.,872.,924.})Trim(Shed[4],Plan,V(-344,Y-4.,32),V(-337,Y+4.,320),Cedar);
        for(double Y:{990.,1040.,1262.,1312.})Trim(Shed[5],Plan,V(-344,Y-4.,32),V(-337,Y+4.,320),Cedar);
        // Two painted boards on the end wall show what the watch steers home by.
        for(int J:{0,1})
        {
            const int Id=J?Shed[2]:Shed[3];
            const double S=Way(J),Y=-S*172.;
            Trim(Id,North,V(1364,0,Low),V(1379,-S*349.,32),Gneiss);
            Trim(Id,North,V(1362,-S*328.,32),V(1376,-S*346.,320),Walnut);
            Trim(Id,North,V(1367,Y-124.,94),V(1374,Y+124.,262),Night);
            for(double Up:{88.,258.})Trim(Id,North,V(1367,Y-132.,Up),V(1378,Y+132.,Up+10.),Cream);
            for(double Side:{-1.,1.})Trim(Id,North,V(1367,Y+Side*122.,90),V(1377,Y+Side*132.,264),Cream);
            Figure(Id,J,North(1374.6,Y,177),North.Side(),V::UpVector,102,62,19);
        }
    }

    // Terrace, porch and the two outdoor flights. The first climbs from the path
    // to the porch, the second from the terrace to the gallery.
    void TerraceDeck()
    {
        for(int J:{0,1})
        {
            Terrace[J]=Kit.Panel(Part::Floor);
            Mass(Terrace[J],Plan,V(-340,J?965:562,Loft-Deep),V(340,J?1370:965,Loft),Cedar);
        }
        for(int Below:{Ground[2],Shed[0],Shed[4]})Kit.RestOn(Terrace[0],Below);
        for(int Below:{Shed[2],Shed[3],Shed[5]})Kit.RestOn(Terrace[1],Below);
        PorchPosts=Kit.Panel(Part::Timber);
        for(double Y:{1122.,1356.})Mass(PorchPosts,Plan,V(503,Y-13.,-30),V(529,Y+13.,321),Cedar);
        Porch=Kit.Panel(Part::Floor);
        Mass(Porch,Plan,V(338,1106,Loft-Deep),V(530,1370,Loft),Cedar);
        Kit.RestOn(Porch,PorchPosts);
        Kit.RestOn(Porch,Shed[2]);

        auto Parapet=[&](int Deck,V From,V To)
        {
            const int Id=Kit.Panel(Part::Timber);
            Rail(Id,From,To,95,true);
            Kit.RestOn(Id,Deck);
            return Id;
        };
        for(double S:{-1.,1.})
        {
            const int Return=Parapet(Terrace[0],V(S*332.,574,Loft),V(S*332.,965,Loft));
            Rail(Return,V(S*324.,582,Loft),V(S*244.,582,Loft),95,true);
        }
        Parapet(Terrace[1],V(332,965,Loft),V(332,1106,Loft));
        Parapet(Terrace[1],V(-332,965,Loft),V(-332,1354,Loft));
        Parapet(Terrace[1],V(-340,1362,Loft),V(340,1362,Loft));
        const int Corner=Parapet(Porch,V(522,1106,Loft),V(522,1370,Loft));
        Rail(Corner,V(514,1362,Loft),V(340,1362,Loft),95,true);

        constexpr double Up=UE_DOUBLE_HALF_PI;
        const int Front=Kit.Stairs(V(435,640,0),Up,470,Loft,180,Cream,Night);
        Banister(Front,V(435,640,0),Up,470,Loft,90,-1);
        for(double X:{360.,510.})Mass(Front,Plan,V(X-8.,1066,-30),V(X+8.,1082,304),Walnut);
        const int Back=Kit.Stairs(V(0,1180,Loft),-Up,470,Summit-Loft,180,Cream,Night);
        Banister(Back,V(0,1180,Loft),-Up,470,Summit-Loft,90,0);
        for(double S:{-1.,1.})Mass(Back,Plan,V(S*62.,976,Loft),V(S*78.,992,474),Walnut);
        Kit.RestOn(Back,Terrace[1]);
        if(!Ornate)return;

        // Boards run across. They stop short of the breastworks.
        for(int N=0;N<17;N+=2)
        {
            const double Y0=568.+N*47.,Y1=FMath::Min(1354.,Y0+47.),Over=Loft+.8;
            const int Id=Terrace[Y0<965.?0:1];
            Patch(Id,V(-324,Y0,Over),V(324,Y0,Over),V(324,Y1,Over),V(-324,Y1,Over),V::UpVector,Deal);
        }
        for(int N=0;N<5;N+=2)
            Patch(Porch,V(342,1118+N*47,Loft+.8),V(514,1118+N*47,Loft+.8),V(514,1165+N*47,Loft+.8),V(342,1165+N*47,Loft+.8),V::UpVector,Deal);
        for(double Y:{640.,760.,880.,1040.,1160.,1280.})Trim(Terrace[Y<965.?0:1],Plan,V(-314,Y-8.,303),V(314,Y+8.,322),Walnut);
        Lamp(Terrace[0],V(60,760,304),6,17);
        Lamp(Terrace[1],V(60,1160,304),6,17);
        Lamp(Porch,V(434,1240,Loft-Deep),6,16);

        const FFace West(V::ZeroVector,UE_DOUBLE_PI),North(V::ZeroVector,UE_DOUBLE_HALF_PI);
        Gutter(Terrace[0],West,340,-590,-965,Loft);
        Gutter(Terrace[1],West,340,-965,-1376,Loft);
        Gutter(Terrace[1],North,1370,-338,346,Loft);
        Gutter(Porch,North,1370,-536,-338,Loft);
        Trim(Porch,Plan,V(524,1106,324),V(537,1376,344),Copper);
        Trim(Terrace[0],Plan,V(334,562,324),V(347,965,344),Copper);
        for(double Y:{1122.,1356.})
        {
            Trim(PorchPosts,Plan,V(498,Y-18.,-30),V(534,Y+18.,26),Gneiss);
            Trim(PorchPosts,Plan,V(499,Y-17.,296),V(533,Y+17.,322),Walnut);
            Star(PorchPosts,V(529.8,Y,232),V::RightVector,V::UpVector,11,Gold);
        }
        // Snow that nobody has swept out of the corners. It is banked against the boards.
        Drift(Terrace[1],V(-306,1338,Loft),V(120,1338,Loft),20,17,ESnow::Bank);
        Drift(Terrace[0],V(308,930,Loft),V(308,640,Loft),18,15,ESnow::Bank);
        Drift(Porch,V(498,1330,Loft),V(498,1140,Loft),16,13,ESnow::Bank);
    }

    // A patrol sled, 208 long and 52 to its deck, with the rescue box strapped on.
    void Sled(int Id,const FFace& F,const Paint& Tone)
    {
        Kit.Block(Id,F(0,0,26),V(104,42,26),F.Q);
        Mass(Id,F,V(18,-24,51),V(68,24,82),Night);
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            const double Y=S*35.;
            // Each runner is one strip of iron. It is straight as far as the last post, and
            // then sweeps up and back to the bar that the sled is drawn by.
            Bent(Id,8,[&](double T)
            {
                if(T<.125)return F(FMath::Lerp(-102.,62.,8.*T),Y,4);
                const double A=(T-.125)/.875,B=1.-A;
                return F(62.*B*B*B+276.*A*B*B+336.*A*A*B+100.*A*A*A,Y,4.*B*B*B+12.*A*B*B+54.*A*A*B+57.*A*A*A);
            },F.Side(),[](double){return 3.4;},4.,Penny);
            for(double X:{-78.,0.,66.})Trim(Id,F,V(X-4.,Y-4.,6),V(X+4.,Y+4.,45),Walnut);
        }
        for(int N=0;N<4;++N)Trim(Id,F,V(-104,N*21.-41.,44),V(97,N*21.-22.,52),Tone);
        // The bar comes through both runners and is rounded off there.
        Spun(Id,F(100,0,56),F.Side(),10,{{-41.2,0.,Tint(Walnut,1.3)},{-40.5,2.1,Tint(Walnut,1.15)},{-38.8,3.,Walnut},{38.8,3.,Walnut},{40.5,2.1,Tint(Walnut,1.15)},{41.2,0.,Tint(Walnut,1.3)}});
        // A bedroll in two straps.
        Spun(Id,F(-82,0,62),F.Side(),14,{{-33.,0.,Tint(Cream,.6)},{-32.6,7.,Tint(Cream,.8)},{-30.8,10.8,Cream},{30.8,10.8,Cream},{32.6,7.,Tint(Cream,.8)},{33.,0.,Tint(Cream,.6)}});
        for(double S:{-1.,1.})Spun(Id,F(-82,S*18.,62),F.Side(),14,{{-2.6,11.3,Walnut},{2.6,11.3,Walnut}});
        Trim(Id,F,V(16,-26,76),V(70,26,84),Walnut);
        Star(Id,F(68.8,0,64),F.Side(),V::UpVector,10,Gold);
    }

    // The quick way down. A run leaves the orrery room on the -Y side and can be
    // climbed as easily as it is slid.
    void Toboggan()
    {
        const int Posts=Kit.Panel(Part::Timber),Landing=Kit.Panel(Part::Floor),Guard=Kit.Panel(Part::Timber);
        Mass(Landing,Plan,V(-125,-719,Loft-Deep),V(125,-556,Loft),Cedar);
        for(double S:{-1.,1.})
        {
            Mass(Posts,Plan,V(S*96.,-712,-30),V(S*120.,-688,321),Walnut);
            Rail(Guard,V(S*117.,-719,Loft),V(S*117.,-575,Loft),95,true);
        }
        Kit.RestOn(Landing,Posts);
        Kit.RestOn(Landing,Ground[6]);
        Kit.RestOn(Guard,Landing);

        // Two slopes on one centreline. The lower one runs on into the ground.
        const int Run=Kit.Panel(Part::Stair);
        const V Foot(0,-1470,-10.4),Knee(0,-1130,78);
        auto Slide=[&](V Low,double Length,double Climb)
        {
            const FQuat Q=Slope(UE_DOUBLE_HALF_PI,Length,Climb);
            const double Half=FMath::Sqrt(Length*Length+Climb*Climb)*.5;
            const V Mid=Low+Q.GetAxisX()*Half,Aside=Q.GetAxisY(),Proud=Q.GetAxisZ();
            Kit.Solid(Run,Mid-Proud*9.,V(Half,104,9),Night,Q);
            for(double S:{-1.,1.})Kit.Solid(Run,Mid+Aside*(S*98.)+Proud*13.,V(Half,6,13),Larch,Q);
            if(!Ornate)return;
            Kit.Box(Run,Mid,V(Half,76,1),Snow,Q);
            for(double S:{-1.,1.})
            {
                Kit.Box(Run,Mid+Aside*(S*27.),V(Half,7,1.6),Ice,Q);
                const V Lip=Mid+Aside*(S*98.)+Proud*26.;
                Drift(Run,Lip-Q.GetAxisX()*Half,Lip+Q.GetAxisX()*Half,9,8);
                for(double T:{-.6,0.,.6})
                    Star(Run,Mid+Q.GetAxisX()*(T*Half)+Aside*(S*104.7)+Proud*13.,Q.GetAxisX()*-S,Proud,10,Gold);
            }
        };
        Slide(Foot,340,88.4);
        Slide(Knee,414,Loft-78.);
        for(double S:{-1.,1.})
        {
            Mass(Run,Plan,V(S*78.,-838,-30),V(S*98.,-822,256),Walnut);
            Mass(Run,Plan,V(S*78.,-1008,-30),V(S*98.,-992,146),Walnut);
            Spar(Run,V(S*88.,-824,20),V(S*88.,-996,120),5,5,Cedar);
        }
        if(!Ornate)return;
        for(int N=0;N<3;N+=2)
            Patch(Landing,V(-108,-712+N*47,Loft+.8),V(108,-712+N*47,Loft+.8),V(108,-665+N*47,Loft+.8),V(-108,-665+N*47,Loft+.8),V::UpVector,Deal);
        for(double S:{-1.,1.})
        {
            Trim(Posts,Plan,V(S*90.,-718,-30),V(S*126.,-682,26),Gneiss);
            Trim(Landing,Plan,V(S*121.,-722,324),V(S*133.,-572,344),Copper);
            Icicles(Landing,V(S*129.,-712,324),V(S*129.,-590,324),4,26);
        }
    }

    // A pennant flies downwind on every machine. On cloth the roughness channel
    // is how far a point may sway, so the hoist stays put and the tip is loose.
    void Pennant(int Id,V Hoist,double Long,double Half,const Paint& Tone)
    {
        if(!Ornate)return;
        const V Lee=Kit.Heading.UnrotateVector(V(.912,.41,0.)),Aside=V::UpVector^Lee;
        auto& Cloth=Kit.Ribbon(Id);
        constexpr int Folds=10;
        const int First=Cloth.P.Num();
        auto Spine=[&](double T){return Hoist+Lee*(Long*T)+Aside*(sin(T*5.2)*9.*T)-V(0,0,T*T*Long*.16);};
        for(int N=0;N<=Folds;++N)
        {
            // Every fold turns its own way to the light.
            const double T=double(N)/Folds;
            const V Normal=Kit.Heading.RotateVector((V::UpVector^(Spine(T+.01)-Spine(T-.01))).GetSafeNormal());
            Paint Dyed=Tone;
            Dyed.Rough=float(T*.9);
            for(double S:{-1.,1.})Cloth.Vertex(Kit.At(Spine(T)+V(0,0,S*Half*(1.-.86*T))),Normal,Dyed);
            if(!N)continue;
            const int K=First+2*N-2;
            Cloth.Tri(K,K+3,K+1);
            Cloth.Tri(K,K+2,K+3);
        }
    }
    // The watch bell. Its streamers show the wind to anyone gliding in.
    void WatchBell()
    {
        Bell=Kit.Panel(Part::Prop,110);
        Kit.RestOn(Bell,Terrace[1]);
        const V Heart(-278,1304,Loft),Rise=V::UpVector;
        Mass(Bell,Plan,V(-322,1262,Loft),V(-234,1346,Loft+42.),Granite);
        for(double X:{-314.,-242.})Mass(Bell,Plan,V(X-6.,1297,Loft+42.),V(X+6.,1311,Loft+262.),Walnut);
        Mass(Bell,Plan,V(-332,1294,Loft+246.),V(-224,1314,Loft+264.),Walnut);
        for(double S:{-1.,1.})
            Kit.Solid(Bell,Heart+V(0,S*20.,280),V(64,27,2.5),Copper,FQuat(V::ForwardVector,-S*.6));
        Kit.Block(Bell,Heart+V(0,0,198),V(22,22,34));
        if(!Ornate)return;
        // Cast in one pour, from the dark of its hollow out over a thick round lip. From there the wall
        // sweeps in to a waist and over a round shoulder to the crown. The posts leave 30 cm on either
        // side of its middle, which is what sets the breadth of the lip. An iron shank with a flange at
        // either end bolts it to the beam.
        Spun(Bell,Heart,Rise,30,{{206.,0.,Tint(Penny,.24)},{202.,12.,Tint(Penny,.28)},{170.,20.6,Tint(Penny,.5)},{162.2,25.5,Tint(Brass,.56)},{161.5,26.9,Tint(Brass,.86)},
            {162.1,28.3,Brass},{163.6,28.9,Tint(Brass,1.08)},{165.,28.2,Tint(Brass,1.06)},{167.8,26.2,Brass},{171.7,24.1,Tint(Brass,.96)},{178.,22.2,Tint(Brass,.94)},
            {190.,20.,Tint(Brass,.94)},{206.2,18.6,Brass},{214.5,16.2,Tint(Brass,1.04)},{220.6,12.8,Tint(Brass,1.08)},{224.7,8.4,Tint(Brass,1.1)},{226.7,3.9,Tint(Brass,1.1)}});
        Spun(Bell,Heart,Rise,14,{{223.8,7.8,Tint(Penny,.6)},{226.8,7.4,Penny},{229.4,4.6,Penny},{233.,3.6,Penny},{241.,3.6,Penny},{244.,5.4,Penny},{246.6,7.,Tint(Penny,.7)}});
        // The clapper is a wooden ball on an iron stem, which runs up into the roof of the hollow.
        Spun(Bell,Heart,Rise,12,{{152.,0.,Tint(Walnut,.7)},{153.5,3.7,Tint(Walnut,.8)},{157.2,5.9,Walnut},{161.2,5.,Walnut},{163.8,2.2,Tint(Walnut,1.2)},
            {163.8,2.2,Tint(Penny,.6)},{166.,1.4,Tint(Penny,.6)},{204.,1.3,Tint(Penny,.3)}});
        // A round rope from the clapper, knotted over a coral grip, with its end hanging free.
        Spun(Bell,Heart,Rise,8,{{96.2,0.,Tint(Cream,.6)},{96.4,1.9,Tint(Cream,.8)},{100.6,1.5,Cream},{102.6,1.5,Tint(Cream,.7)},{102.6,1.5,Tint(Coral,.66)},{104.,4.,Coral},{107.6,5.2,Coral},
            {111.8,4.3,Coral},{115.,2.2,Tint(Coral,.8)},{115.,2.2,Cream},{116.4,2.9,Cream},{118.,2.6,Cream},{119.2,1.5,Tint(Cream,.8)},{121.4,1.4,Cream},{153.,1.4,Cream}});
        Trim(Bell,Plan,V(-326,1258,Loft+36.),V(-230,1350,Loft+42.8),Quoin);
        // It sits astride the little roof, which falls away at 34 degrees on either side.
        Drift(Bell,Heart+V(-60,0,293),Heart+V(60,0,293),17,10,ESnow::Roll,.684);
        Rod(Bell,Heart+V(0,0,280),Heart+V(0,0,440),2.4,Brass);
        Knob(Bell,Heart+V(0,0,444),6);
        Pennant(Bell,Heart+V(0,0,418),176,17,Coral);
        Pennant(Bell,Heart+V(0,0,374),128,11,Gold);
    }

    // A bank of ploughed snow. A drift is lower at its ends, so there is a tall
    // body under the middle and a low one, no higher than a step, under it all.
    void Berm(V Heart,double Angle,double Half,int Pairs)
    {
        const int Id=Kit.Panel(Part::Prop,150);
        const FFace F(Heart,Angle);
        Kit.Block(Id,F(0,-.05*Half,31),V(28,.73*Half,41),F.Q);
        Kit.Block(Id,F(0,0,10),V(30,Half-8.,20),F.Q);
        // Its skirts run out a little past either body, too low to hide behind.
        Drift(Id,F(0,-Half-12.,0),F(0,Half+12.,0),66,104,ESnow::Heap);
        for(int N=0;N<Pairs;++N)
        {
            const double Y=N*74.-22.;
            for(double Pair:{0.,12.})Ski(Id,F(-12,Y+Pair,50),F(-20,Y+Pair*1.7,246),F.Out(),N?Patina[1]:Coral);
            Cane(Id,F(2,Y+36.,60),F(-4,Y+42.,196));
        }
    }
    // Low cover on every approach: firewood kept dry under the front stair, two
    // banks of snow, and a pair of sleds.
    void Yard()
    {
        const int Logs=Kit.Panel(Part::Prop,110),Rescue=Kit.Panel(Part::Prop,110),Spare=Kit.Panel(Part::Prop);
        Kit.Block(Logs,V(435,940,53),V(84,90,63));
        // No two logs are quite as thick, and neighbours never end level, so no two cuts share a
        // plane. Their far ends are out of sight against the shed.
        for(int Row=0;Row<4;++Row)for(int N=0;N<6-Row%2;++N)
            Billet(Logs,V(351,865.+N*30.+Row%2*15.,15.+Row*28.),518.-1.3*((2*N+Row)%5),15.1-.2*((3*N+5*Row)%4),(N+Row)%3?Cedar:Walnut);
        Sled(Rescue,FFace(V(960,720,0),2.2),Coral);
        Sled(Spare,FFace(V(175,905,0),UE_DOUBLE_HALF_PI),Larch);
        Berm(V(935,-430,0),.35,132,2);
        Berm(V(-520,-900,0),5.*Eighth,132,1);
    }

    // Two masts by the footpath, and the strings of lanterns that lead the eye up
    // to the gallery. A string falls when either end does.
    void Strings()
    {
        for(int J:{0,1})
        {
            const double S=Way(J),Y=S*330.;
            const int Mast=Kit.Panel(Part::Prop,110);
            Mass(Mast,Plan,V(1158,Y-22.,-30),V(1202,Y+22.,46),Granite);
            Mass(Mast,Plan,V(1171,Y-9.,46),V(1189,Y+9.,430),Walnut);
            const int Line=Kit.Tether(Mast,Rails[J?0:7]);
            if(!Ornate)continue;

            Trim(Mast,Plan,V(1154,Y-26.,40),V(1206,Y+26.,48),Quoin);
            Trim(Mast,Plan,V(1168,Y-12.,408),V(1192,Y+12.,418),Brass);
            Spar(Mast,V(1180,Y+S*14.,392),V(1180,Y-S*54.,392),4,4,Walnut);
            Lamp(Mast,V(1180,Y-S*48.,389),4,17);
            Knob(Mast,V(1180,Y,438),9);
            Star(Mast,V(1181,Y,468),V::RightVector,V::UpVector,24,Gold,.4);
            Star(Mast,V(1179,Y,468),-V::RightVector,V::UpVector,24,Gold,.4);

            const V From(1180,Y,424),To=FFace(V::ZeroVector,S*Facet)(758,0,Summit+102.);
            auto Sag=[&](double T){return FMath::Lerp(From,To,T)-V(0,0,T*(1.-T)*260.);};
            // The rope stops just short of the corner post, where it is spliced to an iron ring.
            constexpr double Stop=.963;
            const V Splice=Sag(Stop),Pull=(To-Splice).GetSafeNormal();
            Tube(Line,12,6,[&](int K){return FKnot{Sag(Stop*K/12.),1.3};},Walnut);
            Hoop(Line,Splice+Pull*4.4,(Pull^V::UpVector).GetSafeNormal(),4.4,.9,Penny,12);
            Spun(Line,Splice,-Pull,7,{{-2.4,0.,Tint(Walnut,.8)},{-1.6,2.1,Walnut},{.4,2.9,Walnut},{2.4,2.2,Tint(Walnut,.8)},{3.2,1.9,Walnut},{9.6,1.9,Walnut},{10.4,1.2,Tint(Walnut,.7)}});
            for(int N=0;N<5;++N)Lamp(Line,Sag(.14+N*.18),5,N%2?10.:13.);
            // Bunting between the lanterns. The knots are still and the tips sway.
            auto& Cloth=Kit.Ribbon(Line);
            const V Along=(To-From).GetSafeNormal2D(),Normal=Kit.Heading.RotateVector(V::UpVector^Along);
            for(int N=0;N<8;++N)
            {
                Paint Dyed=N%3==0?Coral:N%3==1?Cream:Patina[1];
                Dyed.Rough=0.f;
                const V Knot=Sag(.2+N/2*.18+N%2*.06);
                const int K=Cloth.P.Num();
                Cloth.Vertex(Kit.At(Knot-Along*11.),Normal,Dyed);
                Cloth.Vertex(Kit.At(Knot+Along*11.),Normal,Dyed);
                Dyed.Rough=.45f;
                Cloth.Vertex(Kit.At(Knot-V(0,0,31)),Normal,Dyed);
                Cloth.Tri(K,K+1,K+2);
            }
        }
    }

    // Everything flat is paint on the terrain, in one panel without a body: the
    // stone floor of the watch, the boards of the shed and the swept footpath.
    void Grounds()
    {
        const int Id=Kit.Paving();
        if(!Ornate)return;
        const V Rise=V::UpVector;
        auto& Mesh=Kit.Art(Id);
        V Hall[8];
        for(int K=0;K<8;++K)Hall[K]=FFace(V::ZeroVector,(K+.5)*Eighth)(571,0,1);
        Cut(Id,Hall,Rise,Gneiss);
        const FFace Lane=Bay(5);
        Patch(Id,Lane(527,-105,1),Lane(588,-105,1),Lane(588,105,1),Lane(527,105,1),Rise,Gneiss);
        Patch(Id,V(527,-115,1),V(572,-115,1),V(572,115,1),V(527,115,1),Rise,Gneiss);
        Patch(Id,V(-110,527,1),V(110,527,1),V(110,564,1),V(-110,564,1),Rise,Cedar);
        Patch(Id,V(-314,564,1),V(314,564,1),V(314,1344,1),V(-314,1344,1),Rise,Cedar);
        for(double Y=564.;Y<1300.;Y+=97.5)
            Patch(Id,V(-314,Y,1.7),V(314,Y,1.7),V(314,Y+48.,1.7),V(-314,Y+48.,1.7),Rise,Deal);
        Patch(Id,V(314,1136,1),V(556,1136,1),V(556,1343,1),V(314,1343,1),Rise,Gneiss);

        // The rose of eight points, once around the pier and once on the path.
        auto Rose=[&](V Heart,double R)
        {
            Mesh.Lathe(Kit.At(Heart),0.,0.,R*1.1,R*1.045,Quoin,64);
            for(int K=0;K<8;++K)
            {
                const FFace F(Heart,K*Eighth);
                Patch(Id,F(R*.1,0,0),F(R*.36,-R*.1,0),F(K%2?R*.66:R,0,0),F(R*.36,R*.1,0),Rise,K%2?Night:Quoin);
            }
        };
        Rose(V(0,0,1.9),426);
        Mesh.Lathe(Kit.At(V(1010,0,2.2)),0.,0.,258.,0.,Gneiss,48);
        Rose(V(1010,0,3),222);
        Star(Id,V(1010,0,3.7),V::ForwardVector,V::RightVector,34,Gold,.4);

        // Flags on the footpath, two and three to a row.
        for(int N=0;N<16;++N)
        {
            const int Count=N%2?2:3;
            for(int K=0;K<Count;++K)
            {
                V Flag[]={V(0,0,0),V(1,0,0),V(1,1,0),V(0,1,0)};
                for(V& Spot:Flag)
                {
                    const double Long=Spot.X*82.+Frost.FRandRange(-4.f,4.f);
                    const double Broad=3.+Spot.Y*(244./Count-6.)+Frost.FRandRange(-4.f,4.f);
                    Spot=V(575.+N*89.+Long,-122.+244.*K/Count+Broad,1.4);
                }
                Cut(Id,Flag,Rise,(N*2+K)%3?Granite:Quoin);
            }
        }
        // Stepping stones to the front stair, the porch, the back door and the run.
        auto Stones=[&](V From,V To,int Count)
        {
            for(int N=0;N<Count;++N)
            {
                const double A=Frost.FRandRange(0.f,.8f),R=Frost.FRandRange(25.f,35.f);
                const V Right(cos(A),sin(A),0.);
                Gem(Id,FMath::Lerp(From,To,(N+.5)/Count)+Right*(N%2?9.:-9.),Right,Rise^Right,R,N%3?Granite:Quoin);
            }
        };
        Stones(V(845,225,1.4),V(470,590,1.4),6);
        Stones(V(800,330,1.4),V(610,1170,1.4),10);
        Stones(V(-460,-460,1.4),V(-980,-980,1.4),8);
        Stones(V(0,-1490,1.4),V(0,-1630,1.4),2);
    }

    // Every room has a case and at least two ways to it. The walks cover each
    // door, each flight, the run and both sides of the terrace.
    void Sockets()
    {
        constexpr double L=Loft,T=Summit,Quarter=UE_DOUBLE_HALF_PI;
        // The hall, by the main door and by the back.
        Kit.Chest(V(0,-460,0),Quarter,INDEX_NONE,TEXT("Ski watch"));
        Kit.Walk({V(1960,0,0),V(640,0,0),V(430,0,0),V(140,-250,0),V(0,-324,0)});
        Kit.Walk({V(-880,-880,0),V(-396,-396,0),V(-300,-300,0),V(0,-324,0)});
        // The sled shed, by the porch and through the hall.
        Kit.Chest(V(-235,1215,0),0.,INDEX_NONE,TEXT("Sled shed"));
        Kit.Walk({V(1000,1240,0),V(435,1240,0),V(327,1240,0),V(100,1235,0),V(-99,1215,0)});
        Kit.Walk({V(1960,0,0),V(640,0,0),V(400,0,0),V(250,260,0),V(0,420,0),V(0,640,0),V(-130,820,0),V(-130,1060,0),V(-99,1215,0)});
        // The orrery room, by the inner stair, the terrace and the run.
        Kit.Chest(V(325,325,L),Quarter*2.5,LowFloor[1],TEXT("Ski watch"));
        Kit.Walk({V(1960,0,0),V(640,0,0),V(400,0,0),V(200,300,0),V(-200,330,0),V(-325,300,0),V(-325,235,0),V(-325,-235,L),
            V(-315,-290,L),V(-120,-330,L),V(250,-200,L),V(290,0,L),V(229,229,L)});
        Kit.Walk({V(1940,150,0),V(1000,120,0),V(560,480,0),V(435,560,0),V(435,640,0),V(435,1110,L),V(435,1230,L),V(250,1240,L),
            V(215,1150,L),V(215,700,L),V(160,640,L),V(0,630,L),V(0,440,L),V(150,330,L),V(229,229,L)});
        Kit.Walk({V(0,-1600,0),V(0,-1430,0),V(0,-1130,78),V(0,-716,L),V(0,-640,L),V(0,-440,L),V(200,-260,L),V(290,0,L),V(229,229,L)});
        // The dome, by both inner flights and up the outside.
        Kit.Chest(V(293,-293,T),Quarter*1.5,HighFloor[0],TEXT("Ski watch"));
        Kit.Walk({V(1960,0,0),V(640,0,0),V(400,0,0),V(200,300,0),V(-200,330,0),V(-325,300,0),V(-325,235,0),V(-325,-235,L),
            V(-315,-290,L),V(-140,-290,L),V(-140,290,L),V(-325,300,L),V(-325,235,L),V(-325,-235,T),V(-315,-285,T),
            V(-120,-330,T),V(60,-300,T),V(197,-197,T)});
        Kit.Walk({V(1940,150,0),V(1000,120,0),V(560,480,0),V(435,560,0),V(435,640,0),V(435,1110,L),V(435,1235,L),V(0,1280,L),
            V(0,1180,L),V(0,710,T),V(0,590,T),V(0,440,T),V(190,330,T),V(330,60,T),V(270,-130,T),V(197,-197,T)});
        // The terrace, behind the stair to the gallery.
        Kit.Chest(V(-250,650,L),Quarter,Terrace[0],TEXT("Sled shed"));
        Kit.Walk({V(1940,150,0),V(1000,120,0),V(560,480,0),V(435,560,0),V(435,640,0),V(435,1110,L),V(435,1235,L),V(0,1280,L),
            V(-165,1272,L),V(-165,1000,L),V(-250,786,L)});
    }

    void Build()
    {
        Grounds();
        SkiWatch();
        Piers();
        LowerFloor();
        OrreryRoom();
        UpperFloor();
        Gallery();
        DrumRoom();
        Dome();
        Beacon();
        Telescope();
        InnerStairs();
        Study();
        SledShed();
        TerraceDeck();
        Toboggan();
        WatchBell();
        Yard();
        Strings();
        Sockets();
    }
};
}

void Aerie(FNightLandscape& Site,FVector Origin,double Yaw)
{
    AerieArt::FAerie(Site,Origin,Yaw).Build();
}
}
