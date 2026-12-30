#include "NightHangar.h"
#include "NightLandscape.h"
#include "Misc/App.h"

namespace ShoalArt
{
// The airpost from front to back:
//   packing floor   bent ribs under canvas, open in front and halfway down both sides
//   sorting room    on the same ground behind it, with a door under each landing
//   flight loft     over the sorting room, open to the packing floor, a mail ramp each side
//   landing deck    on top, by the outside stair at the back or along the canvas crest
// What carries what:
//   walls, front posts, lower mast > loft floors > upper walls, posts, mast > decks
//   decks > frame ribs > crown > the eight gores of the envelope
// Canvas hangs on the ribs at its two ends. A landing leans on its trestle and on the
// house. A panel stands while one support does, so every floor is held on three sides.
namespace HangarArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI;
// Finished floors above the ground. Suspended floors are all one thickness.
constexpr double LoftZ=340.,DeckZ=700.,SlabZ=24.;
// The house is centred on the axis of the envelope. WallY is its outside face.
constexpr double HubX=-410.,BackX=-860.,BrowX=40.,WallY=520.,Thick=30.;
// Side doors on both floors, and the ramps that climb to the upper pair.
constexpr double DoorNear=-310.,DoorFar=-510.,RampFoot=1410.,RampHead=730.;
// The outside stair climbs along +Y behind the house.
constexpr double StairX=-965.,StairFoot=-330.,StairHead=160.;
// Window ledges and heads in the loft. The doors there share the same head.
constexpr double LedgeZ=LoftZ+104.,HeadZ=LoftZ+260.;
// The bent ribs over the packing floor, and the half ellipse they follow.
constexpr double Bays[]={64.,342.,620.,898.};
constexpr double SpanY=640.,SpanZ=654.;
// The widest part of the envelope and its open mouth, above the ground.
constexpr double WaistZ=1750.,MouthZ=1040.;
// The middle of the marks painted on it, and the radius they are measured at.
constexpr double MarkZ=1600.,MarkR=520.;
// Where the wind blows in this town. The mill and the shops' windsocks agree.
constexpr double WindYaw=2.51;
// Corners of the mast in the house. The strands of a rope repeat after three of them, and a ring
// that nobody sees has half as many.
constexpr int MastRound=30;

const Paint Linen(0xfff0d2,.9f,0.f,.12f),Azure(0x2f8db4,.88f,0.f,.08f),Saffron(0xffb32e,.82f),Coral(0xea4a3c,.78f);
const Paint Navy(0x234f7a,.74f),Cedar(0xbb6f3b,.72f),Plum(0x4b3a4e,.78f),Lime(0xf7ead0,.86f),Skirt(0x35627e,.8f);
const Paint PlankA(0xc58a5a,.76f),PlankB(0xb67a4c,.76f),PlankC(0xd09a68,.76f),Stone(0xd9c6a4,.9f);
const Paint Gilt(0xf4bb50,.36f,.5f,.14f),Rope(0xe9d2a2,.9f),Wicker(0xd29c58,.86f),Rush(0x99643a,.88f);
const Paint Paper(0xfff8e8,.9f),Parcel(0xcf9a62,.88f),Lit(0xffb552,.34f,.08f,.8f);
// Blued iron for whatever takes a load, and the waxed thread that every sail here is sewn with.
const Paint Iron(0x4a5a74,.42f,.4f),Thread(0xffecc4,.92f);

static double Way(int K){return K?1.:-1.;}
static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
static const Paint& Plank(int K){return K%3==0?PlankA:K%3==1?PlankB:PlankC;}

// The same paint in other light, and one paint on its way to another.
static Paint Shade(Paint Tone,double Light)
{
    const float Glow=Tone.Color.A;
    Tone.Color*=float(Light);
    Tone.Color.A=Glow;
    return Tone;
}
static Paint Mix(Paint One,const Paint& Two,double T)
{
    One.Color=FMath::Lerp(One.Color,Two.Color,float(T));
    return One;
}

// Where a soft sheet is cut, along it or across it. A cut that is listed twice is the edge
// of a paint.
using FCuts=TArray<double,TInlineAllocator<48>>;
static FCuts Even(int Count)
{
    FCuts Cuts;
    for(int J=0;J<=Count;++J)Cuts.Add(double(J)/Count);
    return Cuts;
}
// A smooth way through pairs of numbers. T runs from 0 to 1 over all of them.
template<int Count>
static FVector2D Profile(const double (&Marks)[Count][2],double T)
{
    const double Far=FMath::Clamp(T,0.,1.)*(Count-1);
    const int K=FMath::Min(int(Far),Count-2);
    const double F=Far-K;
    auto Smooth=[&](int Axis)
    {
        const double P0=Marks[FMath::Max(K-1,0)][Axis],P1=Marks[K][Axis],P2=Marks[K+1][Axis],P3=Marks[FMath::Min(K+2,Count-1)][Axis];
        return P1+.5*F*(P2-P0+F*(2.*P0-5.*P1+4.*P2-P3+F*(3.*(P1-P2)+P3-P0)));
    };
    return FVector2D(Smooth(0),Smooth(1));
}

// One side of something square. X points out of it, Y runs along it and Z is up.
struct FFace
{
    V Base;
    FQuat Turn;
    FFace(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
};

/** One ring of a turned piece: how far it is from the axis, how high, and its paint. A ring that
 *  is buried in something else can do with every second corner. */
struct FRim
{
    double Reach,Rise;
    Paint Tone;
    int Every=1;
};
// 0 where ring J of an outline runs on into the next one. A ring that is listed twice is a
// hard edge, which is 1, or only the edge of a paint if its two tones differ, which is 2.
static int Crease(const FRim* Rims,int Count,int J)
{
    if(J<0 || J+1>=Count || Rims[J].Reach!=Rims[J+1].Reach || Rims[J].Rise!=Rims[J+1].Rise)return 0;
    return Rims[J].Tone.Color==Rims[J+1].Tone.Color?1:2;
}
// The way an outline looks at ring J. X is away from the axis and Y is up.
static FVector2D Bearing(const FRim* Rims,int Count,int J)
{
    static constexpr int Hop[]={1,0,2};
    const FRim& Prior=Rims[FMath::Max(0,J-Hop[Crease(Rims,Count,J-1)])];
    const FRim& After=Rims[FMath::Min(Count-1,J+Hop[Crease(Rims,Count,J)])];
    return FVector2D(After.Rise-Prior.Rise,Prior.Reach-After.Reach).GetSafeNormal();
}
// A turned piece, listed from its foot to its head. The rings share their corners, so light
// bends over a lip or a belly, and it takes fewer than a stack of drums. Lay winds three shades
// around it, one corner further along on every ring, the way the strands of a rope run.
static void Pour(Reef::FReefMesh& Mesh,V Foot,FQuat Lie,const FRim* Rims,int Count,int Sides,double Lay=0.)
{
    const V Axis=Lie.GetAxisZ();
    int Last=0;
    for(int J=0;J<Count;++J)
    {
        const FVector2D Look=Bearing(Rims,Count,J);
        const bool Joined=J>0 && !Crease(Rims,Count,J-1);
        const bool Tip=Rims[J].Reach<=0.,Shut=Joined && Rims[J-1].Reach<=0.;
        const int First=Mesh.P.Num(),Every=Rims[J].Every,Before=Joined?Rims[J-1].Every:1;
        for(int K=0;K<(Tip?1:Sides);K+=Every)
        {
            const V Spoke=Lie.RotateVector(Compass(K*2.*Pi/Sides));
            const V Out=Tip?Axis*(Look.Y<0.?-1.:1.):Spoke*Look.X+Axis*Look.Y;
            Mesh.Vertex(Foot+Spoke*Rims[J].Reach+Axis*Rims[J].Rise,Out,Shade(Rims[J].Tone,1.+Lay*(1-(K+J)%3)));
        }
        // An edge is laid once, at the last of the corners that it reaches over.
        for(int K=0;Joined && K<Sides;++K)
        {
            const int Next=(K+1)%Sides;
            if(!Shut && Next%Before==0)Mesh.Tri(Last+K/Before,Tip?First:First+Next/Every,Last+Next/Before);
            if(!Tip && Next%Every==0)Mesh.Tri(Shut?Last:Last+K/Before,First+K/Every,First+Next/Every);
        }
        Last=First;
    }
}
// A triangle that shows the side its corners are lit from.
static void Facet(Reef::FReefMesh& Mesh,int A,int B,int D)
{
    const V Side=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
    if(Side.SizeSquared()<=1.e-8)return;
    const bool Back=(Side|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))<0.;
    Mesh.Tri(A,Back?D:B,Back?B:D);
}

struct FHangar
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads this.
    const bool Ornate;
    const V Breeze;

    // Index 0 is the -Y side, index 1 the +Y side.
    int Rear[2]={},FlankRear[2]={},FlankFront[2]={},Post[2]={},Mast=INDEX_NONE;
    int LoftRear[2]={},LoftFront[2]={};
    int UpRear[2]={},UpFlankRear[2]={},UpFlankFront[2]={},UpPost[2]={},UpMast=INDEX_NONE;
    int DeckRear[2]={},DeckFront[2]={};
    int Bow[4]={},Gores[8]={};

    FHangar(FNightLandscape& Site,V Origin,double Yaw)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),
         Breeze(Kit.Heading.UnrotateVector(Compass(WindYaw))){}

    // Structure. Corners may arrive mirrored, so extents are always absolute.
    void Mass(int Id,V Lo,V Hi,Paint Tone)
    {
        Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    // The collider for a straight length of something bent. The bot chart reads a
    // box's own Z as its height, so steep lengths stand on end and none hang upside down.
    void Strut(int Id,V From,V To,V Side,double Wide,double Deep)
    {
        V Along=(To-From).GetSafeNormal();
        const double Half=(To-From).Size()*.5;
        const bool Steep=FMath::Abs(Along.Z)>.7072;
        if(Steep && Along.Z<0.)Along=-Along;
        if(!Steep && (Along^Side).Z<0.)Side=-Side;
        const FQuat Lie=(Steep?FRotationMatrix::MakeFromZY(Along,Side):FRotationMatrix::MakeFromXY(Along,Side)).ToQuat();
        Kit.Block(Id,(From+To)*.5,Steep?V(Deep,Wide,Half):V(Half,Wide,Deep),Lie);
    }

    // Ornament.
    void Trim(int Id,V Lo,V Hi,Paint Tone)
    {
        if(Ornate)Kit.Box(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Trim(int Id,const FFace& F,V Lo,V Hi,Paint Tone,FQuat Lean=FQuat::Identity)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn*Lean);
    }
    // Flush with a floor. Z is chosen so that no two layers share a height.
    void Flag(int Id,double X0,double X1,double Y0,double Y1,double Z,Paint Tone)
    {
        if(!Ornate)return;
        const double A=FMath::Min(Y0,Y1),B=FMath::Max(Y0,Y1);
        Kit.Art(Id).Quad(Kit.At(V(X0,A,Z)),Kit.At(V(X1,A,Z)),Kit.At(V(X1,B,Z)),Kit.At(V(X0,B,Z)),Tone);
    }
    void Turned(int Id,V At,double Lo,double Hi,double R0,double R1,Paint Tone,int Steps)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(At),Lo,Hi,R0,R1,Tone,Steps,0.,2.*Pi,Kit.Turn());
    }
    // Revolved about the way that a face looks.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}
    void Ring(int Id,const FFace& F,V At,double R,double Gauge,Paint Tone,int Steps,int Cross)
    {
        if(Ornate)Kit.Art(Id).Hoop(Kit.At(F.At(At)),R,Gauge,Tone,Steps,Cross,Kit.Turn(F.Turn*Outward()));
    }
    // A turned piece on the axis of Lie, listed upwards.
    void Spun(int Id,V Foot,FQuat Lie,std::initializer_list<FRim> Outline,int Sides)
    {
        if(Ornate)Pour(Kit.Art(Id),Kit.At(Foot),Kit.Turn(Lie),Outline.begin(),int(Outline.size()),Sides);
    }
    // The domed head of a nail or an eyelet.
    void Stud(int Id,V Seat,FQuat Lie,double R,const Paint& Tone,int Sides)
    {
        Spun(Id,Seat,Lie,{{R,-.2*R,Shade(Tone,.62)},{.96*R,.14*R,Shade(Tone,.86)},{.64*R,.44*R,Tone},{0.,.6*R,Shade(Tone,1.1)}},Sides);
    }

    // A soft surface through Where(U,W). Its corners are shared, so light and colour flow
    // over it. Tint paints the corner at cut J along it and cut K across. It faces the side
    // from which W runs to the left when U runs up.
    template<typename FWhere,typename FTint>
    void Drape(Reef::FReefMesh& Mesh,const FCuts& Us,const FCuts& Ws,FWhere&& Where,FTint&& Tint,bool Through=false)
    {
        constexpr double Hair=.002;
        const FQuat Pose=Kit.Turn();
        const int First=Mesh.P.Num(),Files=Ws.Num();
        for(int J=0;J<Us.Num();++J)for(int K=0;K<Files;++K)
        {
            // A pole has no slope, so light is taken just inside either end. On an
            // unbroken sheet let the tangent run through the neighbouring panel.
            const double U=Through?Us[J]:FMath::Clamp(Us[J],.01,.99),W=Ws[K];
            const V Climb=Where(U+Hair,W)-Where(U-Hair,W),Across=Where(U,W+Hair)-Where(U,W-Hair);
            Mesh.Vertex(Kit.At(Where(Us[J],W)),Pose.RotateVector((Across^Climb).GetSafeNormal(1.e-18)),Tint(J,K));
            if(!J || !K || Us[J]==Us[J-1] || W==Ws[K-1])continue;
            // Where a cut is drawn in to a point, there is only one triangle to lay.
            const int D=First+J*Files+K,B=D-Files;
            Facet(Mesh,B-1,D,B);
            Facet(Mesh,B-1,D-1,D);
        }
    }
    // A rope or a bar along any path, lit all round in one piece. Both ends are closed, unless
    // they are Sunk in whatever they are tied to. Lay winds three shades around it, as in Pour.
    void Strand(int Id,TConstArrayView<V> Path,double R,const Paint& Tone,int Sides,bool Sunk=false,double Lay=0.)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn();
        const int Last=Path.Num()-1,Base=Mesh.P.Num();
        V Ahead=(Path[1]-Path[0]).GetSafeNormal(),Side=FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector;
        for(int J=0;J<=Last;++J)
        {
            Ahead=(Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal();
            Side=(Side-Ahead*(Side|Ahead)).GetSafeNormal();
            const V Over=Ahead^Side;
            for(int K=0;K<Sides;++K)
            {
                const V Out=Side*cos(K*2.*Pi/Sides)+Over*sin(K*2.*Pi/Sides);
                Mesh.Vertex(Kit.At(Path[J]+Out*R),Pose.RotateVector(Out),Shade(Tone,1.+Lay*(1-(K+J)%3)));
                if(!J)continue;
                const int A=Base+(J-1)*Sides+K,B=Base+(J-1)*Sides+(K+1)%Sides;
                Mesh.Tri(A,B+Sides,B);
                Mesh.Tri(A,A+Sides,B+Sides);
            }
        }
        if(Sunk)return;
        for(int End:{0,Last})
        {
            const V Out=(End?Path[Last]-Path[Last-1]:Path[0]-Path[1]).GetSafeNormal();
            const int Tip=Mesh.P.Num(),Rim=Base+End*Sides;
            Mesh.Vertex(Kit.At(Path[End]+Out*(.35*R)),Pose.RotateVector(Out),Tone);
            for(int K=0;K<Sides;++K)Mesh.Tri(Tip,Rim+(End?(K+1)%Sides:K),Rim+(End?K:(K+1)%Sides));
        }
    }
    void Strand(int Id,V From,V To,double R,const Paint& Tone,int Sides=5,bool Sunk=false)
    {
        const V Path[]={From,To};
        Strand(Id,Path,R,Tone,Sides,Sunk);
    }
    // A straight round bar between two things that hide its ends for good, because they belong to
    // the same panel. So it is laid without any. The corners come in pairs, as on every lathe of
    // the kit, and the engraver finds the grain.
    void Dowel(int Id,V From,V To,double R,const Paint& Tone,int Sides)
    {
        if(!Ornate)return;
        const V Along=To-From;
        Kit.Art(Id).Lathe(Kit.At(From),0.,Along.Size(),R,R,Tone,Sides,0.,2.*Pi,
            Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Along.GetSafeNormal())));
    }
    // A box with every edge rolled over, for rails and brass that people brush past. It has
    // as many corners as a plain one, and light turns from face to face between them.
    void Eased(int Id,V Center,V Half,const Paint& Tone,FQuat Lie,double Ease=2.)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Inner=Half-V(FMath::Min(Ease,.7*Half.GetMin())),Middle=Kit.At(Center);
        const FQuat Pose=Kit.Turn(Lie);
        const int Base=Mesh.P.Num();
        // Three points stand at each corner, one for every face that meets there.
        for(int K=0;K<8;++K)for(int A=0;A<3;++A)
        {
            const V Sense(K&1?1.:-1.,K&2?1.:-1.,K&4?1.:-1.);
            V Spot=Inner*Sense,Out=V::ZeroVector;
            Spot[A]=Half[A]*Sense[A];
            Out[A]=Sense[A];
            Mesh.Vertex(Middle+Pose.RotateVector(Spot),Pose.RotateVector(Out),Tone);
        }
        auto On=[Base](int K,int A){return Base+K*3+A;};
        auto Pane=[&Mesh](int A,int B,int D,int F){Facet(Mesh,A,B,D);Facet(Mesh,A,D,F);};
        for(int A=0;A<3;++A)
        {
            const int B=(A+1)%3,D=(A+2)%3,U=1<<B,W=1<<D;
            for(const int S:{0,1<<A})Pane(On(S,A),On(S|U,A),On(S|U|W,A),On(S|W,A));
            for(const int S:{0,U,W,U|W})Pane(On(S,B),On(S|(1<<A),B),On(S|(1<<A),D),On(S,D));
        }
        for(int K=0;K<8;++K)Facet(Mesh,On(K,0),On(K,1),On(K,2));
    }
    // Square timber steamed along Path(T). Side is level and never turns, and Side ^
    // forward is the outside of the bend. It is one piece with rolled edges, so light runs
    // on along it. Glue paints the line down both flanks that shows it was bent from thin
    // boards.
    template<typename FPath>
    void Bend(int Id,int Count,V Side,double Wide,double Deep,const Paint& Tone,FPath&& Path,const Paint* Glue=nullptr)
    {
        if(!Ornate)return;
        // A line along the timber, with a normal in the plane of its cross section.
        struct FArris
        {
            double Aside,Over,Nx,Ny;
            Paint Coat;
        };
        // The list starts between two faces. Were it to start on one, the engraver would
        // take the timber for a lathe and lay courses around it.
        TArray<FArris,TInlineAllocator<32>> Lines;
        for(int E:{1,-1})
        {
            auto Line=[&](double X,double Y,double Nx,double Ny,const Paint& Color)
            {
                Lines.Add({E*X,E*Y,E*Nx,E*Ny,Color});
            };
            if(!Glue)
            {
                const double Ease=FMath::Min(2.4,.3*FMath::Min(Wide,Deep));
                Line(-Wide,Deep-Ease,-1.,0.,Tone);
                Line(Ease-Wide,Deep,0.,1.,Tone);
                Line(Wide-Ease,Deep,0.,1.,Tone);
                Line(Wide,Deep-Ease,1.,0.,Tone);
                continue;
            }
            // A five-centimetre rolled shoulder, a honey-coloured wear line and a
            // painted bead let into a darker groove in the side of the laminated arch.
            constexpr double Q=.707106781186548;
            const Paint Edge=Mix(Tone,Gilt,.23),Heart=Shade(Tone,.72);
            Line(-Wide,Deep-5.,-1.,0.,Tone);
            Line(-Wide+5.*(1.-Q),Deep-5.*(1.-Q),-Q,Q,Edge);
            Line(-Wide+5.,Deep,0.,1.,Shade(Tone,1.12));
            Line(0.,Deep+.6,0.,1.,Shade(Tone,.88));
            Line(Wide-5.,Deep,0.,1.,Shade(Tone,1.12));
            Line(Wide-5.*(1.-Q),Deep-5.*(1.-Q),Q,Q,Edge);
            Line(Wide,Deep-5.,1.,0.,Tone);
            Line(Wide,5.,1.,0.,Heart);
            Line(Wide-.7,2.,1.,0.,Shade(Heart,.65));
            Line(Wide-.7,2.,.96,.28,Shade(*Glue,.84));
            Line(Wide+.4,0.,1.,0.,Shade(*Glue,1.15));
            Line(Wide-.7,-2.,.96,-.28,*Glue);
            Line(Wide-.7,-2.,1.,0.,Shade(Heart,.65));
            Line(Wide,-5.,1.,0.,Heart);
        }
        const FQuat Pose=Kit.Turn();
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Round=Lines.Num();
        for(int J=0;J<=Count;++J)
        {
            // Lighter toward the sky, and darker where the ends run into something.
            const double T=double(J)/Count,Open=.9+.12*sin(Pi*T);
            const V Here=Path(T),Out=Side^(Path(T+.004)-Path(T-.004)).GetSafeNormal();
            for(int K=0;K<Round;++K)
            {
                const FArris& Line=Lines[K];
                const FArris& Next=Lines[(K+1)%Round];
                const V Look=Side*Line.Nx+Out*Line.Ny;
                Mesh.Vertex(Kit.At(Here+Side*Line.Aside+Out*Line.Over),Pose.RotateVector(Look),Shade(Line.Coat,Open*(.96+.1*Look.Z)));
                if(!J || (Line.Aside==Next.Aside && Line.Over==Next.Over))continue;
                const int A=First+(J-1)*Round+K,B=First+(J-1)*Round+(K+1)%Round;
                Mesh.Tri(A,B+Round,B);
                Mesh.Tri(A,A+Round,B+Round);
            }
        }
    }

    // Waist-high boards along a floor or up a slope. They are cover, so they are solid
    // from end to end, and the painted lozenges show on both faces.
    void Fence(int Id,V From,V To,V Side,double Tall,Paint Board,bool Inlaid=false)
    {
        if(((To-From)^Side).Z<0.)Swap(From,To);
        const FQuat Lie=FRotationMatrix::MakeFromXY(To-From,Side).ToQuat();
        const V Mid=(From+To)*.5,Rise=Lie.GetAxisZ();
        const double Long=(To-From).Size();
        Kit.Solid(Id,Mid+Rise*(Tall*.5),V(Long*.5,7,Tall*.5),Board,Lie);
        if(!Ornate)return;
        Eased(Id,Mid+Rise*(Tall+1.),V(Long*.5+1.,10.5,4),Linen,Lie);
        Kit.Box(Id,Mid+Rise*7.,V(Long*.5+.5,9,6.5),Plum,Lie);
        if(Inlaid)Eased(Id,Mid+Rise*15.,V(Long*.5-1.,8.,1.8),Gilt,Lie,1.);
        const int Count=FMath::Max(1,FMath::RoundToInt32(Long/118.));
        for(int J=0;J<Count;++J)
        {
            const V Heart=Mid+Lie.GetAxisX()*(Long*((J+.5)/Count-.5))+Rise*(Tall*.53);
            const FQuat Tilt=Lie*FQuat(V::RightVector,Pi*.25);
            if(Inlaid)
            {
                Eased(Id,Heart,V(19.6,8.6,19.6),Shade(Navy,.71),Tilt,2.6);
                Eased(Id,Heart,V(17.,10.6,17.),J%2?Coral:Saffron,Tilt,3.4);
            }
            else Kit.Box(Id,Heart,V(17,8.2,17),J%2?Coral:Saffron,Tilt);
        }
    }
    // The slanting coral, cream and blue border of an airmail letter, along an upright
    // band between two points. It lies just proud of the timber it is painted on.
    void Airmail(int Id,V From,V To,V Out,double Tall)
    {
        if(!Ornate)return;
        if((((To-From)^V::UpVector)|Out)<0.)Swap(From,To);
        const double Long=(To-From).Size(),Slant=Tall*.8;
        const V Along=(To-From)/Long;
        const int Count=FMath::Max(4,2*FMath::RoundToInt32((Long+Slant)/60.));
        const double Pitch=(Long+Slant)/Count;
        const V Normal=Kit.Turn().RotateVector(Out);
        auto& Mesh=Kit.Art(Id);
        for(int J=0;J<Count;++J)
        {
            const double Near=J*Pitch-Slant;
            const int K=Mesh.P.Num();
            auto Put=[&](double Far,double Rise)
            {
                // The first and last stripes are cut square, so one side can shrink to a point.
                Mesh.Vertex(Kit.At(From+Along*FMath::Clamp(Far,0.,Long)+Out*1.2+Lift(Rise)),Normal,J%2?Linen:J%4?Azure:Coral);
            };
            Put(Near,0.);
            Put(Near+Pitch,0.);
            Put(Near+Pitch+Slant,Tall);
            Put(Near+Slant,Tall);
            Mesh.Tri(K,K+2,K+1);
            Mesh.Tri(K,K+3,K+2);
        }
    }
    // Every lantern hangs by its cord from a panel of its own. It has the colours and the
    // light of those in every town, but it is turned in smooth pieces with fewer corners.
    void Lamp(int Id,V Hook,double Drop,double R,int Sides=12)
    {
        if(!Ornate)return;
        constexpr uint32 Hue=0xff8a2e;
        const V Heart=Hook-Lift(Drop);
        const FQuat Plumb=FQuat::Identity;
        Strand(Id,Hook,Heart+Lift(1.2*R),1.6,Plum,4,true);
        const Reef::C Red=Reef::Dye(Hue,.62f);
        const Paint Husk(Red),Warm(FMath::Lerp(Red,Reef::Dye(0xffb840,1.f),.66f)),Pale(FMath::Lerp(Red,Reef::Dye(0xffce6a,1.f),.43f));
        const Paint Gold(0xfbd67d,.26f,.58f,1.f),Frame(0x552837,.44f,.49f);
        // The paper from the lower cap to the upper one. On a large lantern it swells
        // between its hoops.
        static constexpr double Form[][2]={{.54,-1.18},{.92,-.84},{1.,-.2},{.97,.42},{.86,.76},{.49,1.13}};
        const Paint Dyes[]={Husk,Mix(Husk,Warm,.5),Warm,Pale,Mix(Husk,Pale,.5),Husk};
        const int Rows=R>30.?16:R>=20.?10:5;
        TArray<FRim,TInlineAllocator<20>> Body;
        for(int J=0;J<=Rows;++J)
        {
            const double T=5.*J/Rows,Full=Rows==5?1.:J%2?1.014:.986;
            const int K=FMath::Min(int(T),4);
            const FVector2D Place=Profile(Form,T*.2);
            Body.Add({Place.X*Full*R,Place.Y*R,Shade(Mix(Dyes[K],Dyes[K+1],T-K),Rows==5 || J%2?1.:.82)});
        }
        Pour(Kit.Art(Id),Kit.At(Heart),Kit.Turn(),Body.GetData(),Body.Num(),Sides);
        Spun(Id,Heart,Plumb,{{0.,-1.24*R,Frame},{.6*R,-1.2*R,Frame},{.6*R,-1.06*R,Shade(Frame,1.3)}},Sides);
        Spun(Id,Heart,Plumb,{{.61*R,1.06*R,Shade(Frame,.8)},{.6*R,1.2*R,Shade(Frame,1.3)},{0.,1.25*R,Frame}},Sides);
        Spun(Id,Heart,Plumb,{{.83*R,-.92*R,Shade(Gold,.8)},{.98*R,-.86*R,Gold},{.9*R,-.79*R,Gold}},Sides);
        Spun(Id,Heart,Plumb,{{.82*R,.79*R,Shade(Gold,.8)},{.93*R,.855*R,Gold},{.71*R,.925*R,Gold}},Sides);
        if(R>=20.)
        {
            // Four sprung wires cage the paper. On the lantern over the basket
            // it is the lower cap, seen directly overhead, that catches the eye.
            for(int K=0;K<4;++K)
            {
                const V Ray=Compass((K+.5)*.5*Pi);
                TArray<V,TInlineAllocator<11>> Arc;
                for(int J=0;J<=10;++J)
                {
                    const FVector2D P=Profile(Form,J*.1);
                    Arc.Add(Heart+(Ray*(P.X+.033)+Lift(P.Y))*R);
                }
                Strand(Id,Arc,R*.034,Frame,5,true);
            }
            Spun(Id,Heart,Plumb,{{0.,-1.86*R,Gold},{.11*R,-1.8*R,Gold},{.17*R,-1.64*R,Shade(Coral,.78)},
                {.13*R,-1.56*R,Coral},{.085*R,-1.5*R,Gilt},{.12*R,-1.4*R,Gilt},{.36*R,-1.34*R,Frame},
                {.56*R,-1.28*R,Gilt},{.55*R,-1.2*R,Shade(Gilt,.78)}},Sides);
            Spun(Id,Heart,Plumb,{{.56*R,1.15*R,Gilt},{.66*R,1.2*R,Shade(Gilt,1.2)},{.54*R,1.26*R,Frame},
                {.26*R,1.32*R,Frame},{.12*R,1.48*R,Gilt},{0.,1.5*R,Gilt}},Sides);
        }
        else Spun(Id,Heart,Plumb,{{0.,-1.84*R,Gold},{.13*R,-1.74*R,Gold},{.09*R,-1.24*R,Gold}},6);
        Kit.Kindle(Id,Kit.At(Heart),R,Hue);
    }
    void Porthole(int Id,const FFace& F,double Y,double Z,double R)
    {
        if(!Ornate)return;
        const FQuat Lie=F.Turn*Outward();
        Spun(Id,F.At(V(2.5,Y,Z)),Lie,{{R,0.,Shade(Lit,.8)},{0.,0.,Lit}},28);
        // A turned frame, deep enough to shade the edge of the glass. It is splayed from its crest
        // right down to that, and spends what this saves on a rounder outline.
        Spun(Id,F.At(V(0,Y,Z)),Lie,{{R+9.,-1.5,Shade(Cedar,.66)},{R+8.3,5.9,Cedar},{R+4.2,8.7,Shade(Cedar,1.14)},{R-2.4,2.7,Shade(Cedar,.6)}},28);
        Trim(Id,F,V(2,Y-2,Z-R),V(6,Y+2,Z+R),Plum);
        Trim(Id,F,V(2,Y-R,Z-2),V(6,Y+R,Z+2),Plum);
    }
    // Canvas that is rolled up and tied in two places. It is full between the ties and sags
    // a little there, and its layers are in shade at both ends.
    void Furl(int Id,V From,V To,double R,const Paint& Tone,int Files)
    {
        if(!Ornate)return;
        constexpr double Tie=.21,Apart=.5-Tie;
        const V Along=(To-From).GetSafeNormal(),Side=Along^V::UpVector;
        const double Long=(To-From).Size();
        auto Sag=[R](double U){return .1*R*FMath::Abs(1.-FMath::Square((U-.5)/Apart));};
        auto Full=[R,Long](double U)
        {
            const double End=FMath::Clamp(2.*Long/R*FMath::Min(U,1.-U),0.,1.),Near=(FMath::Abs(U-.5)-Apart)*Long/(1.1*R);
            return R*FMath::Sqrt(End*(2.-End))*(1.02-.14*FMath::Exp(-Near*Near));
        };
        const FCuts Us=R>12.?FCuts{0.,.004,.015,.035,.067,.067,.088,.12,.12,.17,.21,.25,.35,.5,.65,.75,.79,.83,.88,.88,.912,.933,.933,.965,.985,.996,1.}:
            FCuts{0.,.02,.21,.36,.5,.64,.79,.98,1.};
        const FCuts Ws=Even(Files);
        Drape(Kit.Art(Id),Us,Ws,[&](double U,double W)
        {
            const double Turn=2.*Pi*W;
            const double Pull=R>12.?1.+.044*sin(3.*Turn+U*7.)*sin(4.*Pi*U):1.;
            return FMath::Lerp(From,To,U)-Lift(Sag(U))+(Side*cos(Turn)-Lift(sin(Turn)))*(Full(U)*Pull);
        },[&](int J,int K)
        {
            const double Deep=FMath::Min(1.,Full(Us[J])/(.86*R));
            const int Selvedge=FMath::Min(J,Us.Num()-1-J);
            const Paint Bolt=R>12. && Selvedge>=5 && Selvedge<=7?Azure:Tone;
            return Shade(Bolt,(.5+.5*Deep)*(.95-.1*sin(2.*Pi*Ws[K])));
        });
        const double Grip=Full(Tie),Half=.36*R;
        for(double U:{Tie,1.-Tie})
        {
            Spun(Id,FMath::Lerp(From,To,U),FQuat::FindBetweenNormals(V::UpVector,Along),{{Grip-.8,-Half,Shade(Coral,.66)},
                {Grip+1.5,-.5*Half,Coral},{Grip+1.5,.5*Half,Shade(Coral,1.08)},{Grip-.8,Half,Shade(Coral,.76)}},Files+2);
            if(R<=12.)continue;
            const V Catch=FMath::Lerp(From,To,U)+(From.Y<0.?Side:-Side)*(Grip+1.6);
            Eased(Id,Catch,V(5.,2.,6.),Gilt,FQuat::Identity,1.6);
            Eased(Id,Catch,V(3.3,2.6,4.3),Shade(Coral,.67),FQuat::Identity,1.);
            Stud(Id,Catch+V(0,From.Y<0.?-2.8:2.8,0),FQuat(V::ForwardVector,From.Y<0.?.5*Pi:-.5*Pi),2.4,Gilt,9);
        }
    }
    // Skirting, posts and plate of a plastered wall. Half is measured along it.
    void Framing(int Id,const FFace& F,double Half,double Lo,double Hi)
    {
        Trim(Id,F,V(-1,-Half,Lo),V(4,Half,Lo+62.),Skirt);
        Trim(Id,F,V(-1,-Half,Lo+62.),V(6,Half,Lo+69.),Linen);
        Trim(Id,F,V(-1,-Half,Hi-20.),V(6,Half,Hi),Plum);
        for(double E:{-1.,1.})Trim(Id,F,V(-1,E*Half,Lo+69.),V(5,E*(Half-17.),Hi-20.),Plum);
    }
    // Two crossed laths, corner to corner.
    void Cross(int Id,const FFace& F,double Y,double Half,double Lo,double Hi,double Proud,double Wide,Paint Tone)
    {
        const double Tall=(Hi-Lo)*.5,Long=FMath::Sqrt(Half*Half+Tall*Tall),Lean=atan2(Tall,Half);
        for(double E:{-1.,1.})
            Trim(Id,F,V(Proud-3.,Y-Long,(Lo+Hi)*.5-Wide),V(Proud+E*.4,Y+Long,(Lo+Hi)*.5+Wide),Tone,FQuat(V::ForwardVector,E*Lean));
    }
    // An open window in the loft. The base of the face is the outside of the wall. The
    // canvas blind is rolled up out of the way.
    void Casement(int Id,const FFace& F,double Y,double Half)
    {
        if(!Ornate)return;
        Trim(Id,F,V(-35,Y-Half-7.,LedgeZ-1.),V(8,Y+Half+7.,LedgeZ+5.),Cedar);
        for(double E:{-1.,1.})
        {
            Trim(Id,F,V(-33,Y+E*(Half-1.),LedgeZ+5.),V(5,Y+E*(Half+10.),HeadZ),Cedar);
            // A loop of webbing carries the blind where it is tied.
            Trim(Id,F,V(-1,Y+E*.58*(Half+4.)-3.,HeadZ+1.),V(12,Y+E*.58*(Half+4.)+3.,HeadZ+4.),Coral);
        }
        Furl(Id,F.At(V(12,Y-Half-4.,HeadZ-7.)),F.At(V(12,Y+Half+4.,HeadZ-7.)),9.5,Azure,8);
        Cross(Id,F,Y,Half-6.,LoftZ+8.,LedgeZ-6.,3.,4.5,Plum);
    }
    // Boards for one quarter of a floor, and the joists that show below it.
    void Boarding(int Id,double X0,double X1,double S,double Z)
    {
        if(!Ornate)return;
        Planking(Id,X0+1.,X1-(X1>0.?1.:0.),S>0.?0.:-517.,S>0.?517.:0.,Z+.8,10,(S>0.?1:4)+(X1>0.?2:0)+(Z>LoftZ?3:0));
        for(double T:{.22,.62})
        {
            const double X=FMath::Lerp(X0,X1,T);
            Trim(Id,V(X-7,S*44,Z-SlabZ-17.),V(X+7,S*489,Z-SlabZ+1.),Plum);
        }
    }

    // A boarded floor. The butts are staggered, and every board is nailed down on both sides of one.
    // Years of handcarts have scuffed the boards pale down the aisle.
    void Planking(int Id,double X0,double X1,double Left,double Right,double Z,int Courses,int Seed)
    {
        const double Wide=(Right-Left)/Courses;
        const Paint Gap=Shade(Plum,.6),Nail=Shade(Iron,.62);
        for(int J=0;J<Courses;++J)
        {
            const double Y0=Left+Wide*J,Y1=Y0+Wide,Worn=1.-FMath::SmoothStep(60.,330.,FMath::Abs(Y0+.5*Wide));
            const int Butts=FMath::Max(1,int((X1-X0)/260.))+(J+Seed)%2;
            double From=X0;
            for(int K=0;K<=Butts;++K)
            {
                const double To=K==Butts?X1:FMath::Lerp(X0,X1,(K+.42+.07*((J*4+K*3+Seed)%7))/(Butts+.5));
                Flag(Id,From,To,Y0,Y1,Z,Shade(Plank(J+2*K+Seed),.88+.02*((J*7+K*5+Seed)%9)+.07*Worn));
                if(K>0)
                {
                    Flag(Id,From-.7,From+.7,Y0,Y1,Z+.5,Gap);
                    for(double E:{-1.,1.})for(double Across:{.2,.8})
                    {
                        const double X=From+7.*E,Y=Y0+Across*Wide;
                        Flag(Id,X-1.3,X+1.3,Y-1.3,Y+1.3,Z+.6,Nail);
                    }
                }
                From=To;
            }
            if(J>0)Flag(Id,X0,X1,Y0-.6,Y0+.6,Z+.5,Gap);
        }
    }
    // Flags on the footpath, three to a course. Each one is dressed to a soft edge that sinks into
    // the joint, and all of it stays under the paint of the landing mark.
    void Flagstones(int Id,double X0,double X1,double Half)
    {
        static constexpr double Deep[]={62.,75.,58.,69.};
        static constexpr double Joints[][2]={{.36,.71},{.27,.6},{.43,.68},{.32,.77}};
        Flag(Id,X0,X1,-Half,Half,1.,Shade(Stone,.56));
        double From=X0;
        for(int J=0;From<X1-1.;++J)
        {
            const double To=X1-From<1.5*Deep[J%4]?X1:From+Deep[J%4];
            const double Cuts[]={0.,Joints[J%4][0],Joints[J%4][1],1.};
            for(int K=0;K<3;++K)
            {
                const double Left=Half*(1.-2.*Cuts[K]),Right=Half*(1.-2.*Cuts[K+1]),Tone=.92+.034*((J*3+K*5)%5);
                Drape(Kit.Art(Id),{0.,.075,.925,1.},{0.,.06,.94,1.},[&](double U,double W)
                {
                    const double Rim=FMath::Min(1.,14.*FMath::Min(FMath::Min(U,1.-U),FMath::Min(W,1.-W)));
                    return V(FMath::Lerp(From+.9,To-.9,U),FMath::Lerp(Left-.9,Right+.9,W),1.2+.45*Rim);
                },[&](int Rank,int File){return Shade(Stone,Rank%3 && File%3?Tone:Tone*.8);});
            }
            From=To;
        }
    }
    // Four painted corners round a place where things are put down.
    void LoadingBay(int Id,double X0,double X1,double Y0,double Y1)
    {
        constexpr double Long=32.,Wide=5.;
        for(double X:{X0,X1})for(double Y:{Y0,Y1})
        {
            const double Ahead=X>X0?-1.:1.,Aside=Y>Y0?-1.:1.;
            Flag(Id,FMath::Min(X,X+Ahead*Long),FMath::Max(X,X+Ahead*Long),Y,Y+Aside*Wide,2.,Saffron);
            Flag(Id,FMath::Min(X,X+Ahead*Wide),FMath::Max(X,X+Ahead*Wide),Y+Aside*Wide,Y+Aside*Long,2.,Saffron);
        }
    }

    // Flush paving has no body and asks nothing of the ground. Planks run from the
    // sorting room to the mouth. Outside, a painted mark shows pilots which way is in.
    void Grounds()
    {
        const int Id=Kit.Paving();
        if(!Ornate)return;
        Planking(Id,BrowX,Bays[3]+20.,-624.,624.,1.,24,0);
        Planking(Id,BackX+Thick,BrowX,-490.,490.,1.,20,4);
        // A brass sill covers the ends of the boards where one floor meets the other.
        Flag(Id,BrowX-3.,BrowX+3.,-466,466,1.8,Shade(Gilt,.72));
        Flagstones(Id,Bays[3]+20.,1630.,118.);
        // Two bays are marked out for whatever stands in them, and clear of the aisle.
        LoadingBay(Id,622,870,322,450);
        LoadingBay(Id,698,848,-450,-310);
        for(double S:{-1.,1.})
        {
            Flag(Id,DoorFar,DoorNear,S*(WallY-Thick),S*700,1.6,Stone);
            Flag(Id,DoorFar,DoorNear,S*(RampFoot-8.),S*1490,1.,Stone);
        }
        // Three chevrons down the aisle, pointing at the sorting wall.
        auto& Mesh=Kit.Art(Id);
        for(double X:{190.,420.,650.})
        {
            auto Spot=[&](double Far,double Aside){return Kit.At(V(X+Far,Aside,2.));};
            Mesh.Quad(Spot(0,0),Spot(46,0),Spot(118,80),Spot(72,80),Linen);
            Mesh.Quad(Spot(72,-80),Spot(118,-80),Spot(46,0),Spot(0,0),Linen);
        }
        const V Mark=Kit.At(V(1250,0,0));
        // Every ring has the same corners, so no slit opens where two of them meet.
        Mesh.Lathe(Mark,2.,2.,214.,184.,Coral,48);
        Mesh.Lathe(Mark,2.,2.,184.,120.,Linen,48);
        Mesh.Lathe(Mark,2.,2.,120.,96.,Azure,48);
        Mesh.Lathe(Mark,2.,2.,96.,0.,Saffron,48);
        // It is a compass as well. Pilots line up on the long strokes as they come down.
        for(int J=0;J<16;++J)
        {
            const V Ray=Compass(J*Pi*.125),Wide=V(-Ray.Y,Ray.X,0.)*(J%4?J%2?1.4:2.4:3.8);
            const V In=V(1250,0,2.6)+Ray*(J%4?J%2?168.:160.:138.),Out=V(1250,0,2.6)+Ray*179.;
            Mesh.Quad(Kit.At(In-Wide),Kit.At(Out-Wide),Kit.At(Out+Wide),Kit.At(In+Wide),J%4?Navy:Azure);
        }
        // The letter in the middle is the right way up for someone walking in, so its
        // flap opens from the edge nearer the hangar.
        Flag(Id,1216,1284,-52,52,3.,Paper);
        Mesh.Quad(Kit.At(V(1216,-52,3.6)),Kit.At(V(1254,-5,3.6)),Kit.At(V(1254,4,3.6)),Kit.At(V(1216,-42,3.6)),Plum);
        Mesh.Quad(Kit.At(V(1254,-4,3.6)),Kit.At(V(1254,5,3.6)),Kit.At(V(1216,52,3.6)),Kit.At(V(1216,42,3.6)),Plum);
        Mesh.Lathe(Kit.At(V(1254,0,0)),4.2,4.2,13.,0.,Coral,16);
    }

    // Ranks of pigeonholes fill the back wall, on the line from the footpath through the
    // mouth. The carcass is solid. Shelves and letters only stand a hand proud of it.
    void Pigeonholes(int K)
    {
        const double S=Way(K);
        Mass(Rear[K],V(BackX+Thick,0,-4),V(-804,S*252,236),Plum);
        if(!Ornate)return;
        FRandomStream Clerk(5231+K);
        for(int J=0;J<5;++J)Trim(Rear[K],V(-806,S*(62.*J-1.),16),V(-795,S*(62.*J+5.),236),Cedar);
        for(int J=0;J<6;++J)Trim(Rear[K],V(-806,0,16.+43.*J),V(-794,S*252,21.+43.*J),Cedar);
        const Paint* Letters[]={&Paper,&Linen,&Paper,&Saffron,&Coral,&Azure};
        const Paint* const Roads[]={&Azure,&Coral,&Saffron,&Linen};
        for(int Row=0;Row<5;++Row)for(int J=0;J<4;++J)
        {
            if(Clerk.FRand()<.16f)continue;
            const double Wide=Clerk.FRandRange(13.f,22.f),Tall=Clerk.FRandRange(9.f,15.f),Lean=Clerk.FRandRange(-.12f,.12f);
            // Coloured post goes by road, and every road has a column of its own.
            const int Pick=Clerk.RandRange(0,int(UE_ARRAY_COUNT(Letters))-1);
            const Paint& Tone=Pick<3?*Letters[Pick]:*Roads[(J+2*K)%4];
            const FFace Slot(V(-804,S*(62.*J+34.),21.+43.*Row),0.);
            Trim(Rear[K],Slot,V(-1,-Wide,0),V(4,Wide,2.*Tall),Tone,FQuat(V::ForwardVector,Lean));
            if(Pick<3)Card(Rear[K],Slot,V(4.5,-.62*Wide,1.52*Tall),2.7,3.2,*Roads[(J+Row)%3],Lean);
            else Trim(Rear[K],Slot,V(3,-Wide-.3,.8*Tall),V(4.7,Wide+.3,.8*Tall+2.2),Rope,FQuat(V::ForwardVector,Lean));
        }
        Trim(Rear[K],V(-832,0,236),V(-792,S*258,246),Cedar);
        SortingWall(K,Roads);
    }
    // What turns the pigeonholes into a sorting wall: an enamel mark for the road over every column,
    // a card on every shelf, and a rolled lip on the cornice, with whatever would not fit on top.
    void SortingWall(int K,const Paint* const (&Roads)[4])
    {
        const double S=Way(K);
        const FFace Front(V(-794,0,0),0.),Top(V(-814,0,246),0.);
        Eased(Rear[K],V(-792,S*129.,241),V(3.,129.,6.6),Shade(Cedar,1.1),FQuat::Identity,2.4);
        for(int J=0;J<4;++J)
        {
            const double Y=S*(62.*J+34.);
            const V Seat(-789.,Y,241.);
            Spun(Rear[K],Seat,Outward(),{{7.8,-.6,Shade(Gilt,.7)},{7.4,1.,Gilt},{6.,1.2,Shade(Gilt,1.1)},{6.,1.2,*Roads[(J+2*K)%4]},{0.,2.,*Roads[(J+2*K)%4]}},12);
            for(int Row=0;Row<5;++Row)
            {
                Card(Rear[K],Front,V(.5,Y,18.5+43.*Row),9.4,2.1,Gilt);
                Card(Rear[K],Front,V(.8,Y,18.5+43.*Row),8.4,1.4,Paper);
            }
        }
        const bool Far=K>0;
        Packet(Rear[K],FFace(Top.At(V(0,S*(Far?222.:206.),0)),Far?.16:-.1),V(13.,19.,Far?10.:14.),Far?Azure:Parcel,Far?Rope:Coral,Far?2:0);
        Packet(Rear[K],FFace(Top.At(V(1.,S*(Far?170.:152.),0)),Far?-.2:.14),V(12.,Far?22.:15.,Far?8.:9.),Far?Parcel:Saffron,Far?Coral:Navy,Far?0:5);
        // Charts lie along the front of the cornice, one of them on the other two.
        const V Rolls[]={V(6.,0,4.4),V(-3.,3.,4.4),V(1.6,-2.,11.8)};
        for(const V& Roll:Rolls)
            Spun(Rear[K],Top.At(V(Roll.X,S*92.+Roll.Y-24.,Roll.Z)),FQuat(V::ForwardVector,-.5*Pi),{{0.,1.6,Shade(Parcel,.3)},{3.6,0.,Shade(Paper,.84)},{4.3,1.,Paper},
                {4.3,22.,Paper},{4.7,22.,Coral},{4.7,26.,Coral},{4.3,26.,Paper},{4.3,47.,Paper},{3.6,48.,Shade(Paper,.84)},{0.,46.4,Shade(Parcel,.3)}},9);
        if(!Far)return;
        // The ladder for the top row hooks over the cornice, and stands as close as it can.
        const V Lean(26.,0.,-249.);
        for(double E:{-1.,1.})
        {
            const V Head(-786.,155.+17.*E,250.);
            const V Rail[]={Head+V(-9.,0,-1.),Head+V(-6.,0,4.),Head+V(0,0,3.),Head+Lean*.05,Head+Lean};
            Strand(Rear[K],Rail,2.3,Cedar,6);
        }
        for(int J=1;J<8;++J)
        {
            const V Mid=V(-786.,155.,250.)+Lean*(J*.123);
            Strand(Rear[K],Mid-V(0,17.,0),Mid+V(0,17.,0),1.6,J%3?Wicker:Shade(Wicker,.86),6,true);
        }
    }

    // Whitewashed stone at ground level. The front is three open arches.
    void SortingRoom()
    {
        constexpr double Plate=LoftZ-SlabZ;
        for(int K:{0,1})
        {
            const double S=Way(K);
            Rear[K]=Kit.Panel(Part::Masonry);
            Mass(Rear[K],V(BackX,0,-40),V(BackX+Thick,S*WallY,Plate),Lime);
            Pigeonholes(K);
            FlankRear[K]=Kit.Panel(Part::Masonry);
            Mass(FlankRear[K],V(BackX+Thick,S*(WallY-Thick),-40),V(DoorFar,S*WallY,Plate),Lime);
            FlankFront[K]=Kit.Panel(Part::Masonry);
            Mass(FlankFront[K],V(DoorNear,S*(WallY-Thick),-40),V(-10,S*WallY,Plate),Lime);
            Mass(FlankFront[K],V(-10,S*466,-40),V(BrowX,S*WallY,Plate),Plum);
            Post[K]=Kit.Panel(Part::Timber,220);
            Mass(Post[K],V(-4,S*168,-40),V(BrowX,S*212,Plate),Plum);
        }
        Mast=Kit.Panel(Part::Timber,300);
        Kit.Block(Mast,V(HubX,0,Plate*.5-20.),V(30,30,Plate*.5+20.));
        if(!Ornate)return;

        for(int K:{0,1})
        {
            const double S=Way(K);
            const FFace Lane(V(-670,S*WallY,0),S*Pi*.5),Yard(V(-160,S*WallY,0),S*Pi*.5);
            Framing(FlankRear[K],Lane,160,-6,Plate);
            Framing(FlankFront[K],Yard,150,-6,Plate);
            Porthole(FlankFront[K],Yard,0,186,40);
            // The barn door is slid open on its rail. Y runs the other way on each side.
            const double Leaf=-S*63.;
            Trim(FlankRear[K],Lane,V(7,Leaf-94.,5),V(12,Leaf+94.,288),Azure);
            for(double E:{-1.,1.})Trim(FlankRear[K],Lane,V(11,Leaf+E*94.,5),V(15,Leaf+E*80.,288),Linen);
            for(double Z:{5.,274.})Trim(FlankRear[K],Lane,V(11,Leaf-80.,Z),V(15,Leaf+80.,Z+14.),Linen);
            Cross(FlankRear[K],Lane,Leaf,82,22,272,14.4,6,Linen);
            Trim(FlankRear[K],Lane,V(5,-S*364.,294),V(13,S*160.,301),Gilt);

            // Inside faces.
            const FFace Room(V(-670,S*(WallY-Thick),0),-S*Pi*.5),Bench(V(-160,S*(WallY-Thick),0),-S*Pi*.5);
            Framing(FlankRear[K],Room,160,0,Plate);
            Framing(FlankFront[K],Bench,150,0,Plate);
            Porthole(FlankFront[K],Bench,0,186,40);
            const FFace Back(V(BackX,S*260,0),Pi),Wall(V(BackX+Thick,S*371,0),0.);
            Framing(Rear[K],Back,254,-6,Plate);
            for(double Y:{-125.,125.})Porthole(Rear[K],Back,Y,186,40);
            Framing(Rear[K],Wall,118,0,Plate);
            Porthole(Rear[K],Wall,S*22.,196,36);
            // The bills for the festival are still up, and the ground crew keeps its spare lines behind.
            Poster(Rear[K],Wall,V(0,-S*68.,170),31.,K?Coral:Saffron);
            if(!K)Poster(Rear[K],Back,V(0,0,190),40.,Coral);
            else for(double E:{-1.,1.})Belay(Rear[K],Back,25.*E,222.,E>0.?Rope:Shade(Coral,.94));
            // A post on the back corner, where the two outside faces meet.
            Trim(Rear[K],V(BackX-7.,S*(WallY-24.),-6),V(BackX+Thick,S*(WallY+7.),Plate),Plum);

            // Shoe, collar and bent knees on the front posts.
            Knees(Post[K],S*190.,0.);
            Trim(FlankFront[K],V(-16,S*460,-2),V(46,S*(WallY+6.),24),Navy);
            Trim(FlankFront[K],V(-15,S*461,222),V(45,S*(WallY+5.),231),Gilt);
            // Letters for the island go in on one side of the aisle, and for abroad on the other.
            PostingBox(Post[K],V(BrowX,S*190.,0),0.,K?Coral:Azure);
            Fender(Post[K],V(18,S*190.,24),V(22,22,0),4);
            Fender(FlankFront[K],V(15,S*493.,24),V(25,27,0),3);
            DoorGear(FlankRear[K],Lane,Leaf,S);
            if(K)PegRail(FlankFront[K],Bench,-S*Pi*.5);
            else for(double E:{-1.,1.})Cubby(FlankFront[K],Bench,V(0,E*91.,138),34,31,3,2,E>0.?1:4);
        }
        Turned(Mast,V(HubX,0,0),-20,Plate,37,34,Cedar,MastRound);
        Boot(Mast,0,46,26,36.6);
        Whipping(Mast,131);
        Collar(Mast,258,41,12,Gilt);
        FingerBoard(Mast,234,1.,Azure);
        FingerBoard(Mast,209,-1.,Coral);
    }
    // A sliding door hangs from two wheels on its rail, and has a pull on the edge that opens.
    void DoorGear(int Id,const FFace& F,double Leaf,double S)
    {
        for(double E:{-1.,1.})
        {
            const V Wheel(10.,Leaf+62.*E,308.6);
            Spun(Id,F.At(Wheel),F.Turn*Outward(),{{0.,-3.4,Shade(Iron,.7)},{8.2,-3.4,Iron},{6.6,0.,Shade(Iron,.7)},{8.2,3.4,Iron},{0.,3.4,Shade(Iron,1.1)}},12);
            Eased(Id,F.At(V(16.4,Leaf+62.*E,280.)),V(1.4,4.2,33.),Iron,F.Turn,1.);
            for(double Z:{256.,268.})Stud(Id,F.At(V(17.8,Leaf+62.*E,Z)),F.Turn*Outward(),2.3,Gilt,8);
        }
        const double Y=Leaf-87.*S;
        const V Pull[]={F.At(V(14.,Y,104.)),F.At(V(19.,Y,108.)),F.At(V(20.4,Y,122.)),F.At(V(19.,Y,136.)),F.At(V(14.,Y,140.))};
        Strand(Id,Pull,1.7,Iron,6,true);
    }
    // Pegs on the wall across from the table, for what comes off the next cart. Angle is that of F.
    void PegRail(int Id,const FFace& F,double Angle)
    {
        const FQuat Peg=F.Turn*FQuat(V::RightVector,-.16)*Outward();
        for(double Y:{-112.,-74.,74.,112.})
            Spun(Id,F.At(V(3.6,Y,205.)),Peg,{{1.9,0.,Shade(Wicker,.8)},{1.7,11.,Wicker},{2.9,12.6,Wicker},{2.6,15.4,Shade(Wicker,1.1)},{0.,16.6,Wicker}},8);
        for(double E:{-1.,1.})Eased(Id,F.At(V(2.,93.*E,205.)),V(2.4,37.,5.),Cedar,F.Turn,1.4);
        HungBag(Id,F.At(V(13.8,-112.,206.)),9.,V(29.,15.,12.5),Linen,Coral,Angle);
        HungBag(Id,F.At(V(13.8,-74.,206.)),13.,V(25.,14.,12.),Parcel,Azure,Angle);
        Hank(Id,F,V(11.,74.,206.),14.,58.,Rope);
    }
    // A board on the mast with its end cut to a point, for people who have only just landed. Toward
    // is the side it points to. It hangs over their heads from a strap round the wood.
    void FingerBoard(int Id,double Z,double Toward,const Paint& Tone)
    {
        if(!Ornate)return;
        const FFace F(V(HubX+38.4,Toward*17.,Z),0.);
        Collar(Id,Z,36.8,5.,Iron);
        Eased(Id,F.Base,V(1.9,35.,10.),Tone,FQuat::Identity,1.4);
        Eased(Id,F.At(V(0,Toward*35.,0)),V(1.6,7.07,7.07),Tone,FQuat(V::ForwardVector,.25*Pi),1.);
        for(double E:{-1.,1.})Card(Id,F,V(2.2,-Toward*1.5,7.4*E),31.,.8,Linen);
        Card(Id,F,V(2.2,-Toward*8.,0),7.6,4.8,Paper);
        for(double E:{-1.,1.})Card(Id,F,V(2.5,3.8*E-Toward*8.,2.),4.5,.55,Navy,.63*E);
        for(double Y:{8.,15.,22.})Card(Id,F,V(2.2,Toward*Y,0),2.,3.6,Linen);
        Stud(Id,F.At(V(1.9,-Toward*28.,0)),Outward(),2.4,Gilt,8);
    }
    // All that goes round the mast has as many corners as the mast, and each of them stands on one
    // of the wood. So everything meets it in a level line. What ends inside the wood is a coarse
    // ring that nobody sees.
    //
    // The boot that it stands in on either floor: a straight wall, a rolled shoulder and a hollow
    // that runs up into the wood. Wood is the radius of the mast there.
    void Boot(int Id,double Floor,double R,double Tall,double Wood)
    {
        Spun(Id,V(HubX,0,Floor),FQuat::Identity,{{R,-2.,Shade(Navy,.72)},{R,.54*Tall,Navy},{R-2.2,.72*Tall,Shade(Navy,1.16)},
            {Wood+2.,.8*Tall,Shade(Navy,.9)},{Wood-.7,1.07*Tall,Shade(Navy,1.06)}},MastRound);
    }
    // Three turns of rope. Every one is round and laid in strands, with a sharp hollow between it
    // and the next.
    void Whipping(int Id,double Z)
    {
        if(!Ornate)return;
        const Paint Hollow=Shade(Rope,.7);
        TArray<FRim,TInlineAllocator<12>> Turns;
        for(int J=0;J<3;++J)
        {
            const double Mid=Z+13.*(J-1);
            Turns.Add({J>0?38.:34.4,Mid-6.5,Hollow,2});
            Turns.Add({42.6,Mid-3.2,Rope});
            Turns.Add({42.6,Mid+3.2,Shade(Rope,1.06)});
            Turns.Add({J<2?38.:34.4,Mid+6.5,Hollow,2});
        }
        Pour(Kit.Art(Id),Kit.At(V(HubX,0,0)),Kit.Turn(),Turns.GetData(),Turns.Num(),MastRound,.1);
    }
    // A hoop, bevelled above and below.
    void Collar(int Id,double Z,double R,double Deep,const Paint& Tone)
    {
        const double Flat=.3*Deep;
        Spun(Id,V(HubX,0,Z),FQuat::Identity,{{33.2,-.5*Deep,Shade(Tone,.68),2},{R,-Flat,Shade(Tone,.9)},{R,Flat,Tone},
            {33.2,.5*Deep,Shade(Tone,1.12),2}},MastRound);
    }
    // Shoe, collar and bent knees of a front post, from its own floor.
    void Knees(int Id,double Y,double Floor)
    {
        Trim(Id,V(-10,Y-28.,Floor-2.),V(46,Y+28.,Floor+24.),Navy);
        Trim(Id,V(-9,Y-27.,Floor+222.),V(45,Y+27.,Floor+231.),Gilt);
        for(double E:{-1.,1.})
            Bend(Id,8,V::ForwardVector,8,7,Cedar,[&](double T)
            {
                const double A=T*Pi*.5;
                return V(18,Y+E*(22.+66.*(1.-cos(A))),Floor+232.+72.*sin(A));
            });
    }

    // The loft floors, its open walls and the deck over them. Upper walls stand on the
    // edge of the floor, never on the wall below, so nothing is left in the air.
    void FlightLoft()
    {
        constexpr double Eave=DeckZ-SlabZ;
        for(int K:{0,1})
        {
            const double S=Way(K);
            LoftRear[K]=Kit.Panel(Part::Floor);
            Mass(LoftRear[K],V(BackX,0,LoftZ-SlabZ),V(HubX,S*WallY,LoftZ),PlankB);
            Kit.RestOn(LoftRear[K],Rear[K]);
            Kit.RestOn(LoftRear[K],FlankRear[K]);
            Kit.RestOn(LoftRear[K],Mast);
            LoftFront[K]=Kit.Panel(Part::Floor);
            Mass(LoftFront[K],V(HubX,0,LoftZ-SlabZ),V(BrowX,S*WallY,LoftZ),PlankB);
            Kit.RestOn(LoftFront[K],FlankFront[K]);
            Kit.RestOn(LoftFront[K],Post[K]);
            Kit.RestOn(LoftFront[K],Mast);
        }
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Id=UpRear[K]=Kit.Panel(Part::Timber);
            auto Bar=[&](double Y0,double Y1,double Lo,double Hi){Mass(Id,V(BackX,S*Y0,Lo),V(BackX+Thick,S*Y1,Hi),Lime);};
            Bar(0,WallY,HeadZ,Eave);
            Bar(0,60,LedgeZ,HeadZ);
            Bar(235,290,LedgeZ,HeadZ);
            // The -Y half has the way out to the stair where the other has a second window.
            Bar(0,K?WallY:290.,LoftZ,LedgeZ);
            if(K)Bar(460,WallY,LedgeZ,HeadZ);
            else Bar(480,WallY,LoftZ,HeadZ);
            Kit.RestOn(Id,LoftRear[K]);

            const int Far=UpFlankRear[K]=Kit.Panel(Part::Timber);
            const double In=S*(WallY-Thick),Out=S*WallY;
            Mass(Far,V(BackX+Thick,In,HeadZ),V(DoorNear,Out,Eave),Lime);
            Mass(Far,V(BackX+Thick,In,LoftZ),V(DoorFar,Out,LedgeZ),Lime);
            Mass(Far,V(BackX+Thick,In,LedgeZ),V(-770,Out,HeadZ),Lime);
            Mass(Far,V(-570,In,LedgeZ),V(DoorFar,Out,HeadZ),Lime);
            Kit.RestOn(Far,LoftRear[K]);

            const int Near=UpFlankFront[K]=Kit.Panel(Part::Timber);
            Mass(Near,V(DoorNear,In,HeadZ),V(-10,Out,Eave),Lime);
            Mass(Near,V(DoorNear,In,LoftZ),V(-10,Out,LedgeZ),Lime);
            Mass(Near,V(DoorNear,In,LedgeZ),V(-250,Out,HeadZ),Lime);
            Mass(Near,V(-60,In,LedgeZ),V(-10,Out,HeadZ),Lime);
            Mass(Near,V(-10,S*466,LoftZ),V(BrowX,Out,Eave),Plum);
            Kit.RestOn(Near,LoftFront[K]);

            UpPost[K]=Kit.Panel(Part::Timber,200);
            Mass(UpPost[K],V(-4,S*168,LoftZ),V(BrowX,S*212,Eave),Plum);
            Kit.RestOn(UpPost[K],LoftFront[K]);
        }
        UpMast=Kit.Panel(Part::Timber,260);
        Kit.Block(UpMast,V(HubX,0,(LoftZ+Eave)*.5),V(30,30,(Eave-LoftZ)*.5));
        for(int K:{0,1})
        {
            Kit.RestOn(UpMast,LoftRear[K]);
            Kit.RestOn(UpMast,LoftFront[K]);
        }
        for(int K:{0,1})
        {
            const double S=Way(K);
            DeckRear[K]=Kit.Panel(Part::Floor);
            Mass(DeckRear[K],V(BackX,0,Eave),V(HubX,S*WallY,DeckZ),PlankA);
            Kit.RestOn(DeckRear[K],UpRear[K]);
            Kit.RestOn(DeckRear[K],UpFlankRear[K]);
            Kit.RestOn(DeckRear[K],UpMast);
            DeckFront[K]=Kit.Panel(Part::Floor);
            Mass(DeckFront[K],V(HubX,0,Eave),V(BrowX,S*WallY,DeckZ),PlankA);
            Kit.RestOn(DeckFront[K],UpFlankFront[K]);
            Kit.RestOn(DeckFront[K],UpPost[K]);
            Kit.RestOn(DeckFront[K],UpMast);
        }
        if(Ornate)LoftTrim();
    }

    void LoftTrim()
    {
        constexpr double Eave=DeckZ-SlabZ;
        const FFace Back(V(BackX,0,0),Pi);
        for(int K:{0,1})
        {
            const double S=Way(K);
            Boarding(LoftRear[K],BackX,HubX,S,LoftZ);
            Boarding(LoftFront[K],HubX,BrowX,S,LoftZ);
            Boarding(DeckRear[K],BackX,HubX,S,DeckZ);
            Boarding(DeckFront[K],HubX,BrowX,S,DeckZ);
            Trim(LoftFront[K],V(8,0,LoftZ-SlabZ-24.),V(36,S*466,LoftZ-SlabZ+1.),Plum);
            Trim(DeckFront[K],V(8,0,Eave-24.),V(36,S*466,Eave+1.),Plum);

            // A navy string course marks the loft floor on the outside.
            const double Skin=S*(WallY+5.);
            Trim(LoftRear[K],V(BackX-5.,S*WallY,LoftZ-SlabZ-4.),V(-521,Skin,LoftZ+.4),Navy);
            Trim(LoftRear[K],V(BackX-5.,0,LoftZ-SlabZ-4.),V(BackX,Skin,LoftZ+.4),Navy);
            Trim(LoftFront[K],V(-295,S*WallY,LoftZ-SlabZ-4.),V(BrowX+4.,Skin,LoftZ+.4),Navy);
            Trim(LoftFront[K],V(BrowX,0,LoftZ-SlabZ-4.),V(BrowX+4.,Skin,LoftZ+.4),Navy);
            // It is bolted through in front, except where the chute covers it.
            for(int J=0;J<9;++J)
                if(!K || J<4 || J>6)Stud(LoftFront[K],V(BrowX+4.,S*(29.+58.*J),LoftZ-13.),Outward(),3.8,Gilt,9);

            const FFace Lane(V(-670,S*WallY,0),S*Pi*.5),Yard(V(-155,S*WallY,0),S*Pi*.5);
            Casement(UpFlankRear[K],Lane,0,100);
            Casement(UpFlankFront[K],Yard,0,95);
            Casement(UpRear[K],Back,-S*147.5,87.5);
            if(K)Casement(UpRear[K],Back,-S*375.,85);
            Trim(UpRear[K],V(BackX-6.,S*(WallY-24.),LoftZ),V(BackX+Thick,S*(WallY+6.),Eave),Plum);
            Trim(UpFlankFront[K],V(-16,S*460,LoftZ+222.),V(46,S*(WallY+6.),LoftZ+231.),Gilt);
            Knees(UpPost[K],S*190.,LoftZ);

            // Cedar linings make the way in from each landing easy to pick out.
            const double In=S*(WallY-Thick-4.),Out=S*(WallY+7.);
            Trim(UpFlankRear[K],V(DoorFar-14.,In,LoftZ),V(DoorFar+2.,Out,HeadZ),Cedar);
            Trim(UpFlankFront[K],V(DoorNear-2.,In,LoftZ),V(DoorNear+14.,Out,HeadZ),Cedar);
            Trim(UpFlankRear[K],V(DoorFar-14.,In,HeadZ-1.),V(DoorNear+14.,Out,HeadZ+15.),Cedar);
            // One lantern a side on each floor, off the lines that people walk.
            Lamp(LoftRear[K],V(-640,S*250,LoftZ-SlabZ),32,15);
            Lamp(DeckRear[K],V(-640,S*250,Eave),40,19);

            // The deck is bound like the edge of an airmail letter, all the way round.
            const double Lo=Eave-3.,Tall=SlabZ+3.;
            Trim(DeckRear[K],V(BackX-5.,S*WallY,Lo),V(HubX,Skin,DeckZ+.6),Linen);
            Trim(DeckFront[K],V(HubX,S*WallY,Lo),V(BrowX+5.,Skin,DeckZ+.6),Linen);
            Trim(DeckRear[K],V(BackX-5.,0,Lo),V(BackX,Skin,DeckZ+.6),Linen);
            Trim(DeckFront[K],V(BrowX,0,Lo),V(BrowX+5.,Skin,DeckZ+.6),Linen);
            Airmail(DeckRear[K],V(BackX-5.,Skin,Lo),V(HubX,Skin,Lo),V(0,S,0),Tall);
            Airmail(DeckFront[K],V(HubX,Skin,Lo),V(BrowX+5.,Skin,Lo),V(0,S,0),Tall);
            Airmail(DeckRear[K],V(BackX-5.,0,Lo),V(BackX-5.,Skin,Lo),V(-1,0,0),Tall);
            Airmail(DeckFront[K],V(BrowX+5.,0,Lo),V(BrowX+5.,Skin,Lo),V(1,0,0),Tall);
        }
        // The way out to the stair.
        Trim(UpRear[0],V(BackX-7.,-492,LoftZ),V(BackX+Thick+4.,-478,HeadZ),Cedar);
        Trim(UpRear[0],V(BackX-7.,-292,LoftZ),V(BackX+Thick+4.,-278,HeadZ),Cedar);
        Trim(UpRear[0],V(BackX-7.,-492,HeadZ-1.),V(BackX+Thick+4.,-278,HeadZ+15.),Cedar);
        Turned(UpMast,V(HubX,0,0),LoftZ,Eave,34,34,Cedar,MastRound);
        Boot(UpMast,LoftZ,45,24,34);
        for(int J=0;J<3;++J)Collar(UpMast,LoftZ+166.+26.*J,37,13,J==1?Linen:Coral);
        // Its head swells out to carry the deck, and ends inside that.
        Spun(UpMast,V(HubX,0,Eave-20.),FQuat::Identity,{{33.2,0.,Shade(Gilt,.68),2},{39.4,4.6,Shade(Gilt,.88)},{44.,12.4,Gilt},
            {44.,20.5,Shade(Gilt,1.06)}},MastRound);
    }

    // The edge of the loft over the packing floor, and the parcel chute that breaks it.
    // At fifty degrees the chute is a slide for parcels and players, never a way up.
    void Gallery()
    {
        const int Middle=Kit.Panel(Part::Prop,120);
        Fence(Middle,V(23,-168,LoftZ),V(23,168,LoftZ),V::ForwardVector,98,Azure,true);
        for(int K:{0,1})Kit.RestOn(Middle,LoftFront[K]);
        const int Wing=Kit.Panel(Part::Prop,120);
        Fence(Wing,V(23,-466,LoftZ),V(23,-212,LoftZ),V::ForwardVector,98,Azure,true);
        Kit.RestOn(Wing,LoftFront[0]);

        constexpr double Lane=341.;
        const V Top(34,Lane,LoftZ-1.),Foot(318,Lane,2);
        const int Chute=Kit.Panel(Part::Prop,130);
        const FQuat Slide=FRotationMatrix::MakeFromXY(Foot-Top,V::RightVector).ToQuat();
        const V Heart=(Top+Foot)*.5,Rise=Slide.GetAxisZ(),Along=Slide.GetAxisX();
        const double Half=(Foot-Top).Size()*.5;
        Kit.Solid(Chute,Heart-Rise*5.,V(Half,62,5),PlankC,Slide);
        for(double E:{-1.,1.})
        {
            Kit.Solid(Chute,Heart+V(0,67.*E,0)+Rise*9.,V(Half,5,19),Coral,Slide);
            Mass(Chute,V(164,Lane+E*48.,-20),V(177,Lane+E*62.,166),Cedar);
        }
        // Boards close the gallery on either side of its mouth.
        Mass(Chute,V(16,212,LoftZ),V(30,266,LoftZ+98.),Azure);
        Mass(Chute,V(16,416,LoftZ),V(30,466,LoftZ+98.),Azure);
        Kit.RestOn(Chute,LoftFront[1]);
        if(!Ornate)return;
        for(double Y:{239.,441.})
        {
            Eased(Chute,V(23,Y,LoftZ+99.),V(11.,27.,4.),Linen,FQuat::Identity);
            Eased(Chute,V(23,Y,LoftZ+52.),V(8.6,18.,18.),Shade(Navy,.71),FQuat(V::ForwardVector,Pi*.25),2.6);
            Eased(Chute,V(23,Y,LoftZ+52.),V(10.6,16.,16.),Saffron,FQuat(V::ForwardVector,Pi*.25),3.4);
        }
        // Rollers start a parcel on its way. Two painted bars slow it at the bottom.
        for(int J=0;J<3;++J)
        {
            const V Axle=Top+Along*(16.+17.*J)+Rise*1.5;
            Strand(Chute,Axle-V(0,60,0),Axle+V(0,60,0),4.2,Gilt,10);
        }
        for(double Far:{70.,104.})Kit.Box(Chute,Foot-Along*Far,V(9,61.5,.9),Linen,Slide);
        for(double E:{-1.,1.})
        {
            Kit.Box(Chute,Heart+V(0,67.*E,0)+Rise*29.,V(Half+2.,7,2.5),Linen,Slide);
            // Bolts through the sides, into the bearers below.
            for(int J=0;J<6;++J)
                Stud(Chute,Heart+V(0,72.*E,0)+Along*(Half*(J-2.5)*.36)+Rise*8.,FQuat(V::ForwardVector,-.5*Pi*E),4.,Gilt,9);
        }
        Trim(Chute,V(166,Lane-50.,52),V(175,Lane+50.,64),Cedar);
        Strand(Chute,V(171,Lane-49.,66),V(171,Lane+49.,150),1.6,Iron,6,true);
        // Nobody can stand below the low end of the slide, so parcels wait there for the cart.
        Packet(Chute,FFace(V(236,318,1),-.6),V(20,24,17),Saffron,Navy,1);
        Packet(Chute,FFace(V(196,362,1),-.35),V(22,26,26),Parcel,Coral,2);
        Packet(Chute,FFace(V(194,356,53),-.62),V(14,18,10),Linen,Azure,3);
        // The dial in the middle of the gallery reads the same wind as the socks outside.
        WindDial(Middle,FFace(V(30,0,LoftZ+50.),0.),40.);
    }

    // Mail comes up a one in two ramp on either side. The boards along the front of each
    // are cover from the path. The back is open, to jump off or to be caught on.
    void Ramps()
    {
        constexpr double Run=RampFoot-RampHead,Under=LoftZ-SlabZ;
        const double Lean=atan2(LoftZ,Run),Long=FMath::Sqrt(Run*Run+LoftZ*LoftZ);
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Trestle=Kit.Panel(Part::Timber,200);
            for(double X:{DoorFar+4.,DoorNear-4.})Mass(Trestle,V(X-12.,S*704,-30),V(X+12.,S*728,Under),Cedar);
            const int Landing=Kit.Panel(Part::Floor);
            Mass(Landing,V(-520,S*WallY,Under),V(-296,S*RampHead,LoftZ),PlankB);
            Kit.RestOn(Landing,Trestle);
            Kit.RestOn(Landing,FlankRear[K]);

            // The deck of the ramp stands on the ground at its foot and on legs of its own.
            const int Ramp=Kit.Panel(Part::Stair,200);
            const FQuat Climb=FQuat(V::UpVector,-S*Pi*.5)*FQuat(V::RightVector,-Lean);
            const V Core=V(HubX,S*(RampFoot+RampHead)*.5,LoftZ*.5)-Climb.GetAxisZ()*9.;
            Kit.Solid(Ramp,Core,V(Long*.5,100,9),PlankB,Climb);
            for(double X:{-496.,-324.})Mass(Ramp,V(X-11.,S*1001,-30),V(X+11.,S*1023,183),Cedar);

            // Boards end square to their slope. These run on behind the post at the head,
            // where a wedge would open otherwise.
            const int Board=Kit.Panel(Part::Timber,140);
            Fence(Board,V(-303,S*RampFoot,-14),V(-303,S*(RampHead-36.),LoftZ+4.),V::ForwardVector,104,Azure);
            Fence(Board,V(-303,S*RampHead,LoftZ),V(-303,S*(WallY+7.),LoftZ),V::ForwardVector,90,Azure);
            Mass(Board,V(-314,S*(RampHead-9.),LoftZ-4.),V(-292,S*(RampHead+11.),LoftZ+110.),Plum);
            Mass(Board,V(-314,S*1398,-20),V(-292,S*1418,112),Plum);
            Kit.RestOn(Board,Ramp);
            Kit.RestOn(Board,Landing);
            if(!Ornate)continue;

            for(int J=0;J<15;++J)
                Kit.Box(Ramp,Core+Climb.GetAxisX()*(Long*((J+.5)/15.-.5))+Climb.GetAxisZ()*10.,V(4.5,93,2.4),Linen,Climb);
            for(double E:{-1.,1.})
                Kit.Box(Ramp,Core+Climb.GetAxisY()*(E*96.),V(Long*.5,5,15),Navy,Climb);
            // A gilt ball is let into the head of either post.
            for(const V& Knob:{V(-303,S*(RampHead+1.),LoftZ+119.),V(-303,S*1408,121)})
                Spun(Board,Knob,FQuat::Identity,{{7.2,-9.6,Shade(Gilt,.66)},{11.3,-4.1,Shade(Gilt,.86)},{11.9,1.7,Gilt},{9.7,7.1,Shade(Gilt,1.06)},
                    {5.4,10.7,Shade(Gilt,1.1)},{0.,12.,Shade(Gilt,1.12)}},16);
            Airmail(Landing,V(-296,S*WallY,Under-.5),V(-296,S*RampHead,Under-.5),V(1,0,0),SlabZ+.5);
            Airmail(Landing,V(-520,S*WallY,Under-.5),V(-520,S*RampHead,Under-.5),V(-1,0,0),SlabZ+.5);
            Flag(Landing,-519,-297,S*(WallY+5.),S*(RampHead-1.),LoftZ+.8,PlankC);
            Trim(Trestle,V(-519,S*702,Under-20.),V(-301,S*729.5,Under+1.),Plum);
            for(double X:{DoorFar+4.,DoorNear-4.})
            {
                Trim(Trestle,V(X-16.,S*700,-2),V(X+16.,S*732,20),Navy);
                Trim(Ramp,V(X<HubX?-511.:-339.,S*997,-2),V(X<HubX?-481.:-309.,S*1027,20),Navy);
            }
            Lamp(Landing,V(HubX,S*640,Under),30,13);
        }
    }

    // One flight outside the back wall, between a porch off the loft and a perch at the
    // level of the deck. Each has posts of its own and is also bolted to the house.
    void BackStair()
    {
        const int Short=Kit.Panel(Part::Timber,200),Tall=Kit.Panel(Part::Timber,240);
        for(double Y:{-518.,-342.})Mass(Short,V(-1068,Y-12.,-30),V(-1044,Y+12.,LoftZ-SlabZ),Cedar);
        for(double Y:{174.,346.})Mass(Tall,V(-1068,Y-12.,-30),V(-1044,Y+12.,DeckZ-SlabZ),Cedar);
        // The porch runs a hand under the first tread, so the flight is seated on it.
        const int Porch=Kit.Panel(Part::Floor);
        Mass(Porch,V(-1072,-530,LoftZ-SlabZ),V(BackX,-316,LoftZ),PlankB);
        Kit.RestOn(Porch,Short);
        Kit.RestOn(Porch,Rear[0]);
        const int Perch=Kit.Panel(Part::Floor);
        Mass(Perch,V(-1072,StairHead,DeckZ-SlabZ),V(BackX,360,DeckZ),PlankA);
        Kit.RestOn(Perch,Tall);
        Kit.RestOn(Perch,DeckRear[1]);
        const int Flight=Kit.Stairs(V(StairX,StairFoot,LoftZ),Pi*.5,StairHead-StairFoot,DeckZ-LoftZ,190,Linen,Navy);
        Kit.RestOn(Flight,Porch);
        Kit.RestOn(Flight,Perch);

        const int Below=Kit.Panel(Part::Timber,130);
        Fence(Below,V(-1065,-530,LoftZ),V(-1065,-318,LoftZ),V::ForwardVector,92,Azure);
        Fence(Below,V(-1058,-523,LoftZ),V(BackX-6.,-523,LoftZ),V::RightVector,92,Azure);
        Mass(Below,V(-1078,StairFoot-8.,LoftZ-4.),V(-1054,StairFoot+10.,LoftZ+112.),Plum);
        Kit.RestOn(Below,Porch);
        // On up the slope of the flight by 60 cm, to close behind the post on the perch.
        const int Beside=Kit.Panel(Part::Timber,130);
        Fence(Beside,V(-1067,StairFoot,LoftZ-14.),V(-1067,StairHead+60.,DeckZ+30.),V::ForwardVector,104,Azure);
        Kit.RestOn(Beside,Flight);
        const int Above=Kit.Panel(Part::Timber,130);
        Fence(Above,V(-1065,StairHead+2.,DeckZ),V(-1065,360,DeckZ),V::ForwardVector,92,Azure);
        Fence(Above,V(-1058,353,DeckZ),V(BackX-6.,353,DeckZ),V::RightVector,92,Azure);
        Mass(Above,V(-1078,StairHead-4.,DeckZ-26.),V(-1054,StairHead+14.,DeckZ+112.),Plum);
        Kit.RestOn(Above,Perch);
        if(!Ornate)return;

        for(double Y:{-518.,-342.})Trim(Short,V(-1072,Y-16.,-2),V(-1040,Y+16.,20),Navy);
        for(double Y:{174.,346.})Trim(Tall,V(-1072,Y-16.,-2),V(-1040,Y+16.,20),Navy);
        // The tall pair is braced in its own plane, clear of the ground a player uses.
        const FFace Brace(V(-1056,260,0),Pi);
        Cross(Tall,Brace,0,86,290,600,2,5,Cedar);
        Trim(Tall,V(-1064,162,270),V(-1048,358,288),Plum);
        Flag(Porch,-1071,BackX-5.,-529,-318,LoftZ+.8,PlankC);
        Flag(Perch,-1071,BackX-5.,StairHead+1.,359,DeckZ+.8,PlankC);
        Airmail(Perch,V(-1072,StairHead,DeckZ-SlabZ-.5),V(-1072,360,DeckZ-SlabZ-.5),V(-1,0,0),SlabZ+.5);
        Airmail(Perch,V(-1072,360,DeckZ-SlabZ-.5),V(BackX-5.,360,DeckZ-SlabZ-.5),V(0,1,0),SlabZ+.5);
    }
    // The arch of the hall, grown outward by Proud. T runs from the -Y foot over the
    // crown to the +Y foot.
    static V Arch(double X,double T,double Proud=0.)
    {
        return V(X,-(SpanY+Proud)*cos(Pi*T),(SpanZ+Proud)*sin(Pi*T));
    }
    // Cloth reads its roughness channel as slack, zero where it is pinned. It goes from Low
    // at the first cut of a sheet to High at the last.
    static void Loosen(Reef::FReefMesh& Cloth,int First,const FCuts& Us,int Files,double Low,double High)
    {
        for(int I=First;I<Cloth.P.Num();++I)Cloth.UV[I].X=FMath::Lerp(Low,High,Us[(I-First)/Files]);
    }

    // The post's mark, a sealed letter with its flap down. The face is its middle.
    void Letter(int Id,const FFace& F,double Half,double Tall)
    {
        if(!Ornate)return;
        const double Drop=1.1*Tall,Lean=atan2(Drop,Half),Long=FMath::Sqrt(Half*Half+Drop*Drop)*.5;
        Trim(Id,F,V(-1,-Half-.09*Tall,-1.09*Tall),V(2,Half+.09*Tall,1.09*Tall),Plum);
        Trim(Id,F,V(0,-Half,-Tall),V(4,Half,Tall),Paper);
        for(double E:{-1.,1.})
            Kit.Box(Id,F.At(V(4,E*Half*.5,Tall-Drop*.5)),V(1.3+.2*E,Long,.055*Tall),Plum,F.Turn*FQuat(V::ForwardVector,E*Lean));
        // The wax stands in a soft rim round the stamp.
        const double Wax=1.+.04*Tall;
        Spun(Id,F.At(V(4.8,0,Tall-Drop)),F.Turn*Outward(),{{.3*Tall,0.,Shade(Coral,.66)},{.29*Tall,.8*Wax,Coral},{.21*Tall,1.3*Wax,Shade(Coral,1.12)},
            {.14*Tall,Wax,Shade(Coral,.8)},{.14*Tall,Wax,Saffron},{0.,1.2*Wax,Shade(Saffron,1.06)}},Tall>30.?18:10);
    }
    // A little compass rose struck into the sealing wax. Alternate long and
    // short points, each with a fold through it to catch the sun.
    void Rose(int Id,const FFace& F,V Seat,double Radius)
    {
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn(F.Turn);
        auto Ray=[](double Turn){return V(0.,cos(Turn),sin(Turn));};
        for(int J=0;J<8;++J)
        {
            const double Turn=J*.25*Pi;
            const V Root=Seat+V(.23*Radius,0.,0.),Tip=Seat+Ray(Turn)*(Radius*(J%2?.67:1.));
            for(double E:{-1.,1.})
            {
                const V Heel=Seat+Ray(Turn+E*Pi/8.)*(.35*Radius);
                const V Face=(((Tip-Root)^(Heel-Root))*E).GetSafeNormal();
                const int Base=Mesh.P.Num();
                const Paint Dye=E>0.?Shade(Gilt,.79):Mix(Gilt,Paper,.4);
                for(V Point:{Root,Tip,Heel})Mesh.Vertex(Kit.At(F.At(Point)),Pose.RotateVector(Face),Dye);
                Facet(Mesh,Base,Base+1,Base+2);
            }
        }
    }
    // Airmail edging is inlaid into the frame. The flap and its wax stand
    // proud of the envelope underneath, on both faces of the hanging sign.
    void FlightLetter(int Id,const FFace& F)
    {
        const FQuat Front=F.Turn*Outward();
        Eased(Id,F.At(V(9.,0,0)),V(2.6,64.,42.),Navy,F.Turn,2.);
        Eased(Id,F.At(V(11.,0,0)),V(1.3,60.,38.5),Linen,F.Turn,1.3);
        auto& Mesh=Kit.Art(Id);
        for(double E:{-1.,1.})
        {
            for(int K=-3;K<=3;++K)
                Drape(Mesh,{0.,1.},{0.,1.},[&](double U,double W)
                {
                    return F.At(V(12.65,15.*K+8.5*(W-.5)+4.*(U-.5),35.1*E+4.8*(U-.5)));
                },[&](int J,int){return Shade(K%2?Azure:Coral,J?1.:.82);});
            for(int K=-2;K<=2;++K)
                Drape(Mesh,{0.,1.},{0.,1.},[&](double U,double W)
                {
                    return F.At(V(12.65,56.7*E+4.8*(W-.5),14.*K+7.6*(U-.5)-4.*(W-.5)));
                },[&](int J,int){return Shade(K%2?Coral:Azure,J?1.:.82);});
            Strand(Id,F.At(V(12.8,52.*E,-31.)),F.At(V(12.8,13.*E,1.)),.85,Stone,6);
            for(double S:{-1.,1.})Stud(Id,F.At(V(11.4,60.9*E,39.*S)),Front,1.9,Gilt,8);
        }
        Drape(Mesh,Even(4),Even(8),[&](double U,double W)
        {
            const double X=15.8-2.7*U+1.6*sin(Pi*U)*sin(Pi*W);
            return F.At(V(X,53.*U*(2.*W-1.),-11.+43.*U));
        },[](int J,int){return Shade(Paper,1.12-.03*J);});
        for(double E:{-1.,1.})
        {
            Strand(Id,F.At(V(15.6,0,-11.)),F.At(V(13.,53.*E,32.)),1.85,Plum,9);
            Strand(Id,F.At(V(15.9,0,-8.)),F.At(V(13.,49.*E,32.)),.65,Gilt,6);
        }
        // The poured edge is softly lobed, with a shallow cup where the stamp fell.
        static constexpr double Wax[][2]={{11.,12.35},{14.2,14.1},{14.5,16.2},{12.8,18.4},{10.8,18.8},{9.2,17.3},{7.,17.1},{0.,17.25}};
        const double Rim[]={.46,.78,1.,1.13,1.08,.64,.87,.88};
        Drape(Mesh,Even(7),Even(32),[&](double U,double W)
        {
            const FVector2D Cut=Profile(Wax,U);
            const double A=2.*Pi*W,R=Cut.X*(1.+(.056*cos(7.*A)+.038*sin(4.*A))*(1.-FMath::SmoothStep(.25,.8,U)));
            return F.At(V(Cut.Y,R*cos(A),R*sin(A)-6.6));
        },[&](int J,int){return Shade(Coral,Rim[J]);});
        Rose(Id,F,V(17.25,0,-6.6),9.4);
    }
    // Flight feathers. The quills sweep upwards independently, with the
    // underside a deeper blue and a gold band just below each ivory tip.
    void Feathers(int Id,V Core,double Near)
    {
        if(!Ornate)return;
        static constexpr double Spread[][4]={{24,167,.35,28},{8,141,.218,14},{-9,115,.066,4},{-26,83,-.08,-3}};
        const FCuts Ws=Even(14);
        for(double E:{-1.,1.})for(int J=0;J<4;++J)
        {
            const FQuat Lean(V::ForwardVector,E*Spread[J][2]);
            const V Root=Core+V(0,E*Near,Spread[J][0]),Along=Lean.GetAxisY()*E,Over=Lean.GetAxisZ();
            const double Long=Spread[J][1],Tip=1.-20./Long,Line=Tip-4.8/Long,Deep=6.4-.42*J;
            const Paint& Vane=J%2?Navy:Azure;
            const FCuts Us={0.,.12*Line,.24*Line,.4*Line,.6*Line,.84*Line,Line,Line,Tip,Tip,
                .75*Tip+.25,.5*Tip+.5,.25*Tip+.75,.08*Tip+.92,.018*Tip+.982,1.};
            Drape(Kit.Art(Id),Us,Ws,[&](double U,double W)
            {
                const double Round=U<Tip?1.:FMath::Sqrt(FMath::Max(0.,1.-FMath::Square((U-Tip)/(1.-Tip))));
                const double Half=(7.35+5.1*sin(.83*Pi*U))*Round,Turn=-2.*Pi*E*W;
                const double Spine=(.88+.12*FMath::Pow(cos(Turn),8.))*Round;
                return Root+Along*(Long*U)+Over*(Spread[J][3]*U*U+Half*sin(Turn))+V(Deep*Spine*cos(Turn),0,0);
            },[&](int Rank,int File)
            {
                const double Sun=sin(-2.*Pi*E*Ws[File]),Ridge=File%7?.86+.23*Sun:1.24;
                const Paint Dye=Rank<7?Vane:Rank<9?Gilt:Linen;
                return Shade(Dye,(.78+.31*Us[Rank])*Ridge);
            });
        }
    }

    // Six cuts between ties. Keep the same cuts on the front lip and the last
    // length of cloth so neither can open a crack in the other.
    static FCuts Laced(double T0,double T1)
    {
        FCuts Cuts={0.};
        for(int K=int(96.*T0+.01)+1;K<96.*T1-.01;++K)Cuts.Add((K/96.-T0)/(T1-T0));
        Cuts.Add(1.);
        return Cuts;
    }
    static double LaceHeight(double T){return 20.3+1.3*cos(32.*Pi*T);}
    // A hand pulled a little too hard on every lacing. The creases fan out
    // diagonally from there and die away across the middle of each stripe.
    static double CanvasRise(int Bay,double T,double W)
    {
        const double Wave=32.*Pi*T,Span=sin(Pi*W),High=sin(Pi*T),Side=1.-High*High;
        const double Turn=sin(6.*Pi*T+2.51*Bay),Tuck=FMath::Square(2.*W-1.);
        const double Pull=cos(Wave+Span*(1.4*Turn+3.3*(2.*W-1.)))+.35*sin(.5*Wave-3.*W+Bay);
        const double Pleat=Span*(3.2*Tuck+1.2)*Pull;
        // The two rolled blinds pull their bottom edges taut.
        const double Blind=Bay==1?FMath::SmoothStep(.1925,.258,FMath::Min(T,1.-T)):1.;
        return FMath::Lerp(LaceHeight(T),32.+Side*(3.5+1.4*Turn)+1.4*sin(5.*Pi*W+Turn),Span*(.22+.78*Blind))
            +Pleat*(.72+Side)*Blind;
    }
    void Canvas(int Id,int Bay,double T0,double T1)
    {
        const double X0=Bays[Bay],X1=Bays[Bay+1];
        // Woven ticking just inside each blue stripe. Reverse the second half
        // so that the two edges keep the same width through all the bends.
        const FCuts Us=Laced(T0,T1);
        FCuts Ws={0.,.018,.042,.075,.115,.16,.197,.214,.214,.226,.226,.25,.25,.28,.325,.38,.44,.5};
        const int Middle=Ws.Num()-1;
        for(int K=Middle-1;K>=0;--K)Ws.Add(1.-Ws[K]);
        Drape(Kit.Art(Id),Us,Ws,[&](double U,double W)
        {
            const double T=FMath::Lerp(T0,T1,U);
            return Arch(FMath::Lerp(X0,X1,W),T,CanvasRise(Bay,T,W));
        },[&](int J,int K)
        {
            // Shade gathers beside the ropes, most of all where the lacing pulls.
            const int Stripe=FMath::Min(K,2*Middle-K);
            const double T=FMath::Lerp(T0,T1,Us[J]),W=Ws[K],Full=sin(Pi*W);
            const double Crease=CanvasRise(Bay,T,W)-(20.+13.*Full);
            const Paint Tone=Stripe>=12?Linen:Stripe==8 || Stripe==9?Mix(Azure,Linen,.6):Azure;
            return Shade(Tone,.89+.092*sin(Pi*T)+.06*Full+.02*Crease-FMath::Square(1.-Full)*(.19-.09*cos(32.*Pi*T)));
        },true);
    }
    // Where the cloth really is, which is flat between two of the cuts along it. Whatever is sewn on
    // follows this, so it neither sinks in nor stands off. Proud is positive on top.
    static V Taut(int Bay,double T,double W,double Proud)
    {
        const double Low=FMath::FloorToDouble(96.*T+1.e-6)/96.;
        auto On=[&](double Cut){return Arch(FMath::Lerp(Bays[Bay],Bays[Bay+1],W),Cut,CanvasRise(Bay,Cut,W)+Proud);};
        return FMath::Lerp(On(Low),On(Low+1./96.),96.*(T-Low));
    }
    // One long stitch of waxed thread between two places on the cloth. X is along the arch, Y across
    // the bay, and Z how proud it is. It faces up on top of the cloth, and down underneath.
    void Stitch(Reef::FReefMesh& Mesh,int Bay,V From,V To,double Half,const Paint& Tone)
    {
        const V A=Taut(Bay,From.X,From.Y,From.Z),B=Taut(Bay,To.X,To.Y,To.Z);
        const double Mid=.5*Pi*(From.X+To.X);
        const V Out(0.,-cos(Mid),sin(Mid)),Aside=((B-A)^Out).GetSafeNormal()*(From.Z>0.?-Half:Half);
        Mesh.Quad(Kit.At(A-Aside),Kit.At(B-Aside),Kit.At(B+Aside),Kit.At(A+Aside),Tone);
    }
    // Every stripe is a separate length of cloth. The thread of a seam shows on both faces, and brass
    // eyelets underneath take the lashings on either side of a rib.
    void SeamRigging(int Id,int Bay,double T0,double T1)
    {
        auto& Mesh=Kit.Art(Id);
        for(int K=FMath::CeilToInt32(96.*T0-.01);K+1<96.*T1+.01;++K)for(double W:{.2,.8})
        {
            Stitch(Mesh,Bay,V((K+.2)/96.,W,-1.1),V((K+.8)/96.,W,-1.1),1.2,Thread);
            // The boards at the foot cover the outside there.
            if(K>3 && K<92)Stitch(Mesh,Bay,V((K+.2)/96.,W,1.1),V((K+.8)/96.,W,1.1),1.2,Thread);
        }
        for(int K=1;K<15;++K)for(double E:{-1.,1.})
        {
            // They sit where Hall brings the lashings through, a little further along on one side.
            const double T=(K+.5)/16.+E*(K%2?.0055:-.0055);
            if(T<T0+.004 || T>T1-.004)continue;
            const V In(0.,cos(Pi*T),-sin(Pi*T));
            Spun(Id,Taut(Bay,T,E>0.?.07:.93,-.5),FQuat::FindBetweenNormals(V::UpVector,In),{{4.2,-.6,Shade(Gilt,.66)},{3.7,1.1,Gilt},
                {2.,1.1,Shade(Gilt,1.1)},{2.,1.1,Shade(Plum,.4)},{0.,.8,Shade(Plum,.4)}},7);
        }
    }
    // A mend in the roof. It has the cuts of the cloth that it lies on, and is whipped down all round.
    void Mend(int Id,int Bay,double T0,double T1,double W0,double W1,const Paint& Tone)
    {
        auto& Mesh=Kit.Art(Id);
        const FCuts Us=Laced(T0,T1);
        Drape(Mesh,Us,Even(5),[&](double U,double W)
        {
            return Taut(Bay,FMath::Lerp(T0,T1,U),FMath::Lerp(W0,W1,W),1.5);
        },[&](int J,int K){return Shade(Tone,(K==0 || K==5?.84:1.02)*(J==0 || J==Us.Num()-1?.86:1.));},true);
        for(int K=0;K<6;++K)
        {
            const double T=FMath::Lerp(T0,T1,(K+.5)/6.),W=FMath::Lerp(W0,W1,(K+.5)/6.);
            for(double E:{0.,1.})
            {
                // Each goes down into the cloth outside the edge, and comes up through the patch.
                const double Edge=FMath::Lerp(W0,W1,E),Brink=FMath::Lerp(T0,T1,E),Near=E>0.?2.3:.7,Off=E>0.?.7:2.3;
                Stitch(Mesh,Bay,V(T,Edge-.014,Near),V(T+.0011,Edge+.014,Off),.8,Thread);
                Stitch(Mesh,Bay,V(Brink-.0019,W,Near),V(Brink+.0019,W+.005,Off),.8,Thread);
            }
        }
    }
    // Four bent ribs and the canvas between them. The middle bay is rolled up on both
    // sides, which leaves a way in 250 cm wide halfway along each flank.
    void Hall()
    {
        constexpr double Furled=.1925;
        for(int J=0;J<4;++J)
        {
            const int Id=Bow[J]=Kit.Panel(Part::Timber,240);
            // A chord cuts inside the curve by 12 cm at most, so each is moved out by half.
            for(int I=0;I<8;++I)
            {
                const V From=Arch(Bays[J],I/8.,6.)-Lift(I?0.:24.),To=Arch(Bays[J],(I+1)/8.,6.)-Lift(I<7?0.:24.);
                Strut(Id,From,To,V::ForwardVector,14,17);
            }
        }
        // The hall is wider than the house. Three boards a side, stepped to the curve of
        // the first rib, stand in the gap at the corner.
        static constexpr double Tops[]={350.,286.,194.};
        for(double S:{-1.,1.})
        {
            const int Screen=Kit.Panel(Part::Timber,130);
            for(int J=0;J<3;++J)
                Mass(Screen,V(16,S*(WallY+36.*J),-30),V(34,S*(WallY+36.*(J+1)),Tops[J]),J%2?Linen:Azure);
            Trim(Screen,V(13,S*WallY,-2),V(37,S*(WallY+109.),14),Plum);
            ScreenGear(Screen,S);
        }
        for(int J=0;J<3;++J)for(int I=0;I<4;++I)
        {
            const bool Open=J==1 && (I==0 || I==3);
            const int Id=Kit.Panel(Part::Roof,Open?80:120);
            const double X=(Bays[J]+Bays[J+1])*.5,Half=(Bays[J+1]-Bays[J])*.5;
            const double T0=Open && !I?Furled:.25*I,T1=Open && I?1.-Furled:.25*(I+1);
            const int Chords=Open?1:2;
            for(int L=0;L<Chords;++L)
                Strut(Id,Arch(X,FMath::Lerp(T0,T1,double(L)/Chords),26.),Arch(X,FMath::Lerp(T0,T1,(L+1.)/Chords),26.),
                    V::ForwardVector,Half,7);
            const V Hem=Arch(X,I?T1:T0,22.);
            if(Open)Kit.Block(Id,Hem,V(Half-14.,17,17));
            Kit.RestOn(Id,Bow[J]);
            Kit.RestOn(Id,Bow[J+1]);
            if(!Ornate)continue;

            Canvas(Id,J,T0,T1);
            SeamRigging(Id,J,T0,T1);
            if(Open)
            {
                Furl(Id,Hem-V(Half-15.,0,0),Hem+V(Half-15.,0,0),17,Linen,20);
                // A cord hangs from either tie to let the blind down with. Their ends stay well over
                // the head of anyone who comes in below.
                for(double E:{-1.,1.})
                {
                    const V Low=Hem+V(E*72.,0,E>0.?-126.:-102.);
                    Strand(Id,Hem+V(E*72.,0,-14.),Low,1.2,Rope,5,true);
                    Spun(Id,Low,FQuat::Identity,{{0.,-10.,Shade(Coral,.8)},{2.9,-7.6,Coral},{3.7,-1.,Shade(Coral,1.1)},{2.,5.6,Coral},{0.,7.6,Coral}},8);
                }
                continue;
            }
            // Boards keep feet and weather off the bottom of the cloth. They turn in to it at
            // the top, so there is no slot to look down. Rods between the ribs carry the top
            // of each length. They keep their sawn ends, because either rib can break.
            if(I==0 || I==3)
            {
                const FCuts Us=I?FCuts{0.,.05,.11,.11,.17,.17,.28,.58,1.}:FCuts{0.,.42,.72,.83,.83,.89,.89,.95,1.};
                auto Tall=[I](double U){return I?1.-U:U;};
                Drape(Kit.Art(Id),Us,Even(15),[&](double U,double W)
                {
                    const double Up=Tall(U),T=I?1.-.036*Up:.036*Up;
                    const double Lip=5.+1.6*sin(Pi*Up)-8.*FMath::Square(FMath::Max(0.,5.*Up-4.));
                    return Arch(FMath::Lerp(Bays[J],Bays[J+1],W),T,CanvasRise(J,T,W)+Lip);
                },[&](int Rank,int)
                {
                    const int Course=I?Rank:Us.Num()-1-Rank;
                    return Shade(Course==3 || Course==4?Azure:Skirt,.72+.34*Tall(Us[Rank]));
                });
            }
            else for(double T:{.25,.5})
            {
                const bool Inner=I==2 && T>.4;
                const double Set=Inner?15.:14.;
                Kit.Rod(Id,Arch(Bays[J]+Set,I==1?T:1.-T,9.),Arch(Bays[J+1]-Set,I==1?T:1.-T,9.),Inner?3.5:5.,Cedar,10);
            }
            Stowage(Id,J,I);
        }

        // The mark over the mouth is carved, and stands on the front rib.
        const int Crest=Kit.Panel(Part::Timber,130);
        const V Core(912,0,770);
        Kit.Block(Crest,Core,V(8,70,48));
        for(double E:{-1.,1.})
        {
            Kit.Block(Crest,Core+V(0,E*142.,16),V(6,74,27),FQuat(V::ForwardVector,E*.27));
            Mass(Crest,V(905,E*42.-7.,656),V(919,E*42.+7.,726),Cedar);
        }
        Kit.RestOn(Crest,Bow[3]);
        if(!Ornate)return;

        Eased(Crest,Core,V(8.,69.,47.),Plum,FQuat::Identity,4.5);
        Eased(Crest,Core,V(9.6,66.6,44.6),Gilt,FQuat::Identity,3.4);
        for(double Turn:{0.,Pi})FlightLetter(Crest,FFace(Core,Turn));
        Feathers(Crest,Core,60.);
        for(double E:{-1.,1.})
        {
            const V Seat(Core.X,E*42.,680.);
            Eased(Crest,Seat+Lift(22.),V(8.,8.,14.),Azure,FQuat::Identity);
            for(double Up:{7.,37.})Eased(Crest,Seat+Lift(Up),V(9.5,9.5,3.5),Gilt,FQuat::Identity);
            Stud(Crest,Seat+V(8.,0,22.),Outward(),4.1,Gilt,10);
        }
        for(int J=0;J<4;++J)
        {
            const double X=Bays[J];
            Bend(Bow[J],64,V::ForwardVector,14,17,J==3?Coral:Cedar,[X](double T){return Arch(X,FMath::Lerp(-.0095,1.0095,T));},J==3?&Gilt:&Wicker);
            // A rope holds the canvas down over the rib, from one shoe to the other. It is laced
            // to it from side to side, everywhere but behind the boards at the foot. The lacing
            // ends between the cloth and the rib, out of sight.
            Hawser(Bow[J],X,.0135,.9865,24.,5.);
            for(int K=1;K<15;++K)
            {
                const double T=(K+.5)/16.;
                const double D=K%2?.0055:-.0055;
                const V Tie[]={Arch(X-13.,T-D,15.),Arch(X-6.,T-D*.5,26.),Arch(X,T,31.),
                    Arch(X+6.,T+D*.5,26.),Arch(X+13.,T+D,15.)};
                Strand(Bow[J],Tie,1.8,Rush,6,true);
                // Underneath, it comes in through an eyelet on one side of the rib, goes round that,
                // and out through one on the other. This is the half that people see from the floor.
                // Beside a blind that is rolled up there is no cloth, and it closes on the rib itself.
                const bool Bare=FMath::Min(T,1.-T)<.2;
                const V Enter=J==2 && Bare?Arch(X-13.,T-D,16.4):Arch(X-19.,T-D,20.6),Leave=J==1 && Bare?Arch(X+13.,T+D,16.4):Arch(X+19.,T+D,20.6);
                const V Lash[]={Enter,Arch(X-16.,T-D,8.),Arch(X-16.,T-D*.9,-14.6),Arch(X-11.6,T-D*.7,-19.4),
                    Arch(X+11.6,T+D*.7,-19.4),Arch(X+16.,T+D*.9,-14.6),Arch(X+16.,T+D,8.),Leave};
                Strand(Bow[J],Lash,1.9,Rope,5,true,.08);
            }
            RibIron(J);
            for(double S:{-1.,1.})
            {
                const V At(X,S*SpanY,0);
                Eased(Bow[J],At+Lift(13.),V(20.,28.,17.),Navy,FQuat::Identity,3.);
                Eased(Bow[J],At+Lift(30.),V(21.,27.,3.5),Gilt,FQuat::Identity);
                Eased(Bow[J],At+Lift(40.),V(16.,19.,7.5),Plum,FQuat::Identity);
                Stud(Bow[J],At+V(20.,0,14.),Outward(),5.8,Gilt,10);
                Stud(Bow[J],At+V(0.,-S*28.,14.),FQuat(V::ForwardVector,S*Pi*.5),5.8,Gilt,10);
                // The three ribs that stand in the wind are stayed to the turf. Either way in between
                // two of them keeps its whole width.
                if(J>0)Guy(Bow[J],Arch(X,S<0.?.105:.895,27.),V(X+(J==1?-14.:J==2?12.:28.),S*(806.+5.*J),0));
            }
            // Brass straps round the join between the knee and the crown.
            for(double T:{.145,.855})
            {
                const V Seat=Arch(X,T),Ahead=(Arch(X,T+.002)-Arch(X,T-.002)).GetSafeNormal();
                const FQuat Lie=FRotationMatrix::MakeFromZX(Ahead,V::ForwardVector).ToQuat();
                Eased(Bow[J],Seat,V(15.6,18.5,13.),Plum,Lie,2.4);
                Eased(Bow[J],Seat,V(16.4,19.5,8.5),Gilt,Lie,2.);
                Stud(Bow[J],Seat+V(16.4,0,0),Outward(),4.5,Shade(Gilt,.76),10);
            }
        }
        for(int J:{1,2})Lamp(Bow[J],Arch(Bays[J],.5,-16.),54,29,20);
        MouthTrim();
    }
    // What hangs from the rails under the roof, and the mends on top of it. Bay counts from the house,
    // and Length up from the -Y foot. A rail belongs to the same cloth, so nothing is left hanging.
    // It is drawn up close to the rails, clear of the aisle and of the view out from the gallery.
    void Stowage(int Id,int Bay,int Length)
    {
        auto Strop=[&](double X)
        {
            const V Rail=Arch(X,.25*(Length==1?1.:3.),9.);
            Kit.Art(Id).Hoop(Kit.At(Rail),6.7,1.8,Rope,10,5,Kit.Turn(FQuat(V::RightVector,.5*Pi)));
            return Rail-Lift(7.);
        };
        if(Length==1)
        {
            if(Bay==0)
            {
                Mend(Id,0,27.5/96.,30.5/96.,.46,.67,Parcel);
                Hank(Id,FFace(Strop(136.),0.),V(-2.,0,1.),17.,74.,Rope);
                Hank(Id,FFace(Strop(188.),.12),V(-2.,0,1.),14.,58.,Shade(Coral,.94));
            }
            if(Bay==2)
            {
                Mend(Id,2,33.5/96.,36.5/96.,.4,.6,Saffron);
                HungBag(Id,Strop(734.),20.,V(38.,18.,16.),Linen,Coral,.18);
                HungBag(Id,Strop(662.),36.,V(31.,15.,14.),Parcel,Azure,-.16);
            }
        }
        else if(Length==2)
        {
            if(Bay==0)HungBag(Id,Strop(146.),24.,V(35.,17.,15.),Linen,Azure,.1);
            if(Bay==1)Mend(Id,1,62.5/96.,64.5/96.,.33,.49,Mix(Coral,Linen,.3));
            if(Bay==2)Hoist(Id,Arch(772.,.75,9.));
        }
    }
    // Bolts go right through the laminations of a rib, and brass sockets take the ends of the rails.
    // The mouth has studs of its own, and nobody sees the side that is against the house.
    void RibIron(int Rib)
    {
        for(double E:{-1.,1.})
        {
            if(E<0.?Rib==0:Rib==3)continue;
            const double X=Bays[Rib]+14.*E;
            const FQuat Look(V::RightVector,.5*Pi*E);
            for(int K=1;K<12;++K)
            {
                if(K%3)Stud(Bow[Rib],Arch(X,K/12.),Look,5.4,Gilt,8);
                else Spun(Bow[Rib],Arch(X,K/12.,9.),Look,{{10.6,-.5,Shade(Gilt,.62)},{10.2,1.8,Gilt},{7.2,2.8,Shade(Gilt,1.1)},{6.6,8.,Gilt},{4.4,8.6,Shade(Gilt,.7)}},9);
            }
        }
    }
    // The boards in the corners beside the house. Today's route is up on one of them, and spare rope
    // hangs on the other by the slide.
    void ScreenGear(int Id,double S)
    {
        if(!Ornate)return;
        if(S<0.)
        {
            RouteBoard(Id,FFace(V(34,-560,142),0.),33.,40.);
            return;
        }
        const FFace F(V(34,0,0),0.);
        Belay(Id,F,539.,298.,Rope);
        Belay(Id,F,574.,262.,Shade(Coral,.94));
    }
    // A rope that follows the arch at X. It ends in a shoe or on the ground.
    void Hawser(int Id,double X,double T0,double T1,double Proud,double R)
    {
        if(!Ornate)return;
        TArray<V,TInlineAllocator<65>> Path;
        for(int J=0;J<=64;++J)Path.Add(Arch(X,FMath::Lerp(T0,T1,J/64.),Proud));
        Strand(Id,Path,R,Rope,8,true);
    }
    // The front rib is the way in, so it is painted, studded and hung with a scalloped
    // edge of cloth. The house end has a plain brim that tucks in under the edge of the deck.
    void MouthTrim()
    {
        const int Id=Bow[3];
        static constexpr double Lip=930.;
        Drape(Kit.Art(Id),Laced(0.,1.),{0.,.32,.74,1.},[](double U,double W)
        {
            return Arch(FMath::Lerp(Bays[3],Lip,W),U,FMath::Lerp(LaceHeight(U),22.,W)+3.*sin(Pi*W));
        },[](int,int K){return Shade(Azure,K==1 || K==2?1.1:.76);},true);
        Drape(Kit.Art(Bow[0]),Laced(0.,1.),{0.,.26,.64,1.},[](double U,double W)
        {
            const double Return=FMath::Square(FMath::Max(0.,1.-W/.26));
            return Arch(FMath::Lerp(41.,Bays[0],W),U,FMath::Lerp(19.,LaceHeight(U),W)-3.5*Return+2.*sin(Pi*W));
        },[](int,int K){return Shade(Azure,K==1 || K==2?1.02:.8);},true);
        // Clear of the walls it laps back over the boards at the corners.
        for(double From:{0.,.792})
            Drape(Kit.Art(Bow[0]),Laced(From,From+.208),{0.,1.},[From](double U,double W)
            {
                return Arch(FMath::Lerp(13.,47.,W),From+.208*U,19.);
            },[](int,int K){return Shade(Azure,K?1.02:.86);});
        Hawser(Id,Lip,0.,1.,22.,4.2);
        const FFace Front(V(Bays[3]+14.,0,0),0.);
        for(int J=1;J<12;++J)Stud(Id,Front.At(Arch(0.,J/12.)),Outward(),8.5,Gilt,16);
        for(double T:{.24,.76})Lamp(Id,Arch(Bays[3],T,-15.),42,20,20);
        // Festival pennons climb the rib on either side of the mark, and leave the walk along the
        // crest free. They stand more upright than the rib does. Those on the +Y side, where the wind
        // comes from, keep nearer the top, so that their cloth clears the shoulder of the roof.
        static constexpr double Staffs[]={.18,.265,.35,.65,.71,.77};
        const Paint* Colours[][2]={{&Coral,&Linen},{&Linen,&Azure},{&Saffron,&Coral},{&Saffron,&Azure},{&Coral,&Saffron},{&Linen,&Coral}};
        for(int J=0;J<6;++J)
        {
            const double T=Staffs[J];
            const V Rise=(V(0.,-cos(Pi*T),sin(Pi*T))+Lift(1.1)).GetSafeNormal();
            Pennon(Id,Arch(907.,T,23.),Rise,J==2 || J==3?131.:124.,*Colours[J][0],*Colours[J][1]);
        }

        // A rolled hem caught up in points, with a little gold braid sewn
        // along it. The loose scallops cup forward and ripple at the edge.
        static constexpr int Scallops=15,Steps=14;
        const FCuts Us={0.,.045,.095,.095,.16,.16,.34,.55,.74,.9,1.};
        FCuts Ws;
        for(int J=0;J<Scallops;++J)for(int K=0;K<=Steps;++K)Ws.Add((J+double(K)/Steps)/Scallops);
        auto& Cloth=Kit.Ribbon(Id);
        const int First=Cloth.P.Num();
        Drape(Cloth,Us,Ws,[](double U,double W)
        {
            const double Turn=2.*Pi*Scallops*W,Free=1.-U;
            const double Full=(FMath::Sqrt(.54-.5*cos(Turn))-.2)*1.22;
            const double Dip=29.+Full*(21.+2.*sin(30.*W)+1.6*cos(3.*Turn+.9));
            const double Flute=sin(2.*Turn+.7+15.*W)+.48*cos(3.*Turn-8.*W);
            const double Out=6.5*Full+3.5*Flute+3.*sin(26.*W)+2.2*cos(24.*W);
            const double Roll=1.4*sin(2.*Pi*FMath::Min(U/.17,1.));
            return Arch(Lip+1.2+Free*Out+Roll+3.8*sin(Pi*U),FMath::Lerp(.055,.945,W),21.-Dip*Free);
        },[&](int J,int K)
        {
            const double Full=sin(Pi*(K%(Steps+1))/Steps),U=Us[J];
            const double Groove=cos(4.*Pi*Scallops*Ws[K]+.7+15.*Ws[K])*(1.-U);
            const Paint Tone=J==3 || J==4?Saffron:K/(Steps+1)%2?Linen:Coral;
            return Shade(Tone,(.74+.32*Full)*(1.04-.3*U*U-.086*Groove)*(J==0?.68:J==1?1.16:1.));
        });
        Loosen(Cloth,First,Us,Ws.Num(),.3,0.);
        for(int K=0;K<=Scallops;++K)
        {
            const double T=FMath::Lerp(.055,.945,double(K)/Scallops);
            const V Seat=Arch(Lip+3.5,T,21.);
            Stud(Id,Seat,Outward(),5.1,Gilt,10);
        }
    }
    // Boards round the deck. They open at the stair, and in front, where a step down
    // leads out along the crest of the canvas.
    void Bulwarks()
    {
        auto Board=[&](V From,V To,V Side,int Support)
        {
            const int Id=Kit.Panel(Part::Timber,150);
            Fence(Id,From,To,Side,100,Azure,true);
            Kit.RestOn(Id,Support);
            return Id;
        };
        constexpr double Edge=WallY-9.,Stern=BackX+9.,Prow=BrowX-9.;
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Aft=Board(V(BackX+2.,S*Edge,DeckZ),V(HubX-1.,S*Edge,DeckZ),V::RightVector,DeckRear[K]);
            const int Fore=Board(V(HubX+1.,S*Edge,DeckZ),V(BrowX-2.,S*Edge,DeckZ),V::RightVector,DeckFront[K]);
            Board(V(Prow,S*104,DeckZ),V(Prow,S*(Edge-9.),DeckZ),V::ForwardVector,DeckFront[K]);
            // Spare lines are belayed along the inside, between one lozenge and the next. The face
            // starts level with the mast, and runs forward on one side and aft on the other.
            const FFace Inside(V(HubX,S*(Edge-7.),DeckZ),-S*Pi*.5);
            Belay(Aft,Inside,S*-336.,80.,K?Rope:Shade(Coral,.94));
            if(!K)Belay(Aft,Inside,S*-113.,80.,Rope);
            Belay(Fore,Inside,S*113.,80.,Rope);
            if(K)Belay(Fore,Inside,S*224.5,80.,Shade(Coral,.94));
        }
        Board(V(Stern,-(Edge-9.),DeckZ),V(Stern,-1,DeckZ),V::ForwardVector,DeckRear[0]);
        const int Id=Board(V(Stern,1,DeckZ),V(Stern,150,DeckZ),V::ForwardVector,DeckRear[1]);
        Fence(Id,V(Stern,370,DeckZ),V(Stern,Edge-9.,DeckZ),V::ForwardVector,100,Azure,true);
    }
    // A cleat on a wall or under the cap of a bulwark, and the hank that hangs from it.
    void Belay(int Id,const FFace& F,double Y,double Z,const Paint& Tone)
    {
        Cleat(Id,F,V(0,Y,Z),9.,0.);
        Hank(Id,F,V(5.,Y,Z+3.),12.,52.,Tone);
    }
    // What holds a rib of the frame while there is any wind: a stay to a ring in the corner of the
    // deck, set up hard with a bottle screw, and the uphaul of the crown belayed on its inside. A is
    // the bearing of the rib. All of it stands on the quarter of the deck that carries the rib.
    void Mooring(int Id,double A)
    {
        const V Bolt(HubX+(cos(A)>0.?412.:-412.),sin(A)>0.?482.:-482.,DeckZ),Ray=Compass(A);
        // The stay starts under the brass boss on the outside of the clamp.
        const V Eye=Cage(A,.13)+Ray*22.,Shackle=Bolt+Lift(7.),Taper=(Eye-Shackle).GetSafeNormal();
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Taper);
        Eased(Id,Bolt+Lift(1.8),V(10.,10.,2.),Navy,FQuat::Identity,1.4);
        for(double E:{-1.,1.})Stud(Id,Bolt+V(6.6*E,-6.6*E,3.7),FQuat::Identity,2.,Gilt,8);
        Kit.Art(Id).Hoop(Kit.At(Shackle),4.6,1.5,Gilt,10,5,Kit.Turn(FQuat(V::UpVector,A)*FQuat(V::ForwardVector,.5*Pi)));
        const V Screw=Shackle+Taper*38.;
        Strand(Id,Shackle+Taper*3.,Screw,1.4,Iron,6,true);
        Spun(Id,Screw,Lie,{{1.6,-13.,Shade(Gilt,.7)},{3.8,-10.,Gilt},{3.8,-10.,Shade(Gilt,.9)},{3.2,0.,Gilt},{3.8,10.,Shade(Gilt,.9)},{3.8,10.,Gilt},{1.6,13.,Shade(Gilt,1.1)}},8);
        Strand(Id,Screw+Taper*12.,Eye,1.9,Rope,6,true);

        const FFace Inner(Cage(A,.055)-Ray*18.4,A+Pi);
        Cleat(Id,Inner,V::ZeroVector,10.,0.);
        Hank(Id,Inner,V(5.,0,3.),13.,56.,Rope);
        V Uphaul[12];
        for(int J=0;J<12;++J)Uphaul[J]=Cage(A,FMath::Lerp(.057,.61,J/11.))-Ray*19.6;
        Strand(Id,Uphaul,1.4,Rope,5,true);
    }

    // Radius of the envelope at a height. A teardrop below its waist, half an egg above.
    static double Girth(double Z)
    {
        if(Z<WaistZ)return 545.-427.*FMath::Pow((WaistZ-Z)/(WaistZ-MouthZ),1.9);
        return 545.*FMath::Sqrt(FMath::Max(0.,1.-FMath::Square((Z-WaistZ)/600.)));
    }
    // Height of a place on a gore, from the mouth (0) past the waist (.5) to the top (1).
    static double Level(double T)
    {
        return T<.5?FMath::Lerp(MouthZ,WaistZ,2.*T):WaistZ+600.*sin((2.*T-1.)*1.4486);
    }
    // A cut through the envelope is halfway between a circle and an octagon. This is the
    // shape that seats its colliders, so it must not change with the look of the silk.
    static V Skin(double A,double Z,double Proud)
    {
        const double Off=A-FMath::RoundToDouble(A/(.25*Pi))*.25*Pi;
        const double Flat=.5+.5*cos(Pi/8.)/cos(Off),Slope=(Girth(Z+2.)-Girth(Z-2.))*.25;
        return V(HubX,0,Z)+Compass(A)*(Girth(Z)*Flat)+(Compass(A)-Lift(Slope)).GetSafeNormal()*Proud;
    }
    // The silk itself. Each of the eight gores fills to a broad soft face, a few centimetres
    // out from the shape above, and turns in to the tape at either seam. At both ends it is
    // drawn in round by a hoop.
    static V Billow(double A,double Z,double Proud)
    {
        const double Off=A-FMath::RoundToDouble(A/(.25*Pi))*.25*Pi,Loose=FMath::SmoothStep(0.,220.,FMath::Min(Z-MouthZ,2346.-Z));
        // Round, pinched channels between the lobes, fading at the hoops.
        // The diagonal draw of the stitching dies out long before the print.
        const double S=FMath::Abs(Off)*8./Pi;
        const double Edge=1.-(FMath::Sqrt(.01+FMath::Square(1.-S))-.1)/.905;
        const double Pull=.025*Edge*Edge*(1.-Edge)*sin(.018*Z+4.*Off+3.*A);
        const double Full=.978+Loose*(.014-.044*FMath::Pow(Edge,4.)+Pull),Slope=(Girth(Z+2.)-Girth(Z-2.))*.25;
        return V(HubX,0,Z)+Compass(A)*(Girth(Z)*Full)+(Compass(A)-Lift(Slope)).GetSafeNormal()*Proud;
    }
    // How far the silk stands out where it is gathered into the mouth. U runs from the hoop up
    // to the tape over the hem, and S from seam to seam. There are five folds to a gore, sharp
    // in the hollows, and every seam runs up the back of one.
    static double FoldBack(double U,double S)
    {
        const double Bias=.064*sin(Pi*S)*sin(Pi*U);
        return FMath::Abs(cos(2.5*Pi*(S+1.+Bias)));
    }
    static double Gather(double U,double S)
    {
        return 22.*FMath::Pow(U,.35)*FMath::Pow(1.-U,1.5)*FoldBack(U,S);
    }
    // One bent rib of the frame at bearing A, up from the deck and in to the crown.
    static V Cage(double A,double T)
    {
        // Distance from the axis, then height.
        static constexpr double Rib[][2]={{576,690},{600,1000},{611,1300},{611,1600},{586,1850},{522,2080},{408,2270},{243,2402},{62,2458}};
        static constexpr int Last=UE_ARRAY_COUNT(Rib)-1;
        const double Far=FMath::Clamp(T,0.,1.)*Last;
        const int K=FMath::Min(int(Far),Last-1);
        const double F=Far-K;
        auto Smooth=[&](int Axis)
        {
            const double P0=Rib[FMath::Max(K-1,0)][Axis],P1=Rib[K][Axis],P2=Rib[K+1][Axis],P3=Rib[FMath::Min(K+2,Last)][Axis];
            return P1+.5*F*(P2-P0+F*(2.*P0-5.*P1+4.*P2-P3+F*(3.*(P1-P2)+P3-P0)));
        };
        return V(HubX,0,Smooth(1))+Compass(A)*Smooth(0);
    }

    // The retired balloon. Its frame stands on the four quarters of the deck, the crown
    // sits on the frame, and the gores are laced to the crown. Lose the crown, or all
    // four ribs, and the whole sign comes down.
    void Balloon()
    {
        int Rib[4];
        for(int J=0;J<4;++J)
        {
            const double A=(J+.5)*Pi*.5;
            const V Side=Compass(A+Pi*.5);
            const int Id=Rib[J]=Kit.Panel(Part::Timber,220);
            // The lower half is close to straight. Above it every bend has its own box.
            static constexpr int Joint[]={0,3,4,5,6,7,8};
            for(int L=1;L<UE_ARRAY_COUNT(Joint);++L)Strut(Id,Cage(A,Joint[L-1]/8.),Cage(A,Joint[L]/8.),Side,15,18);
            // Bearings of 45, 135, 225 and 315 degrees.
            const int Quarter[]={DeckFront[1],DeckRear[1],DeckRear[0],DeckFront[0]};
            Kit.RestOn(Id,Quarter[J]);
            if(!Ornate)continue;
            Bend(Id,48,Side,15,18,Cedar,[A](double T){return Cage(A,T);},&Wicker);
            const FFace Shoe(Cage(A,0.),A);
            Eased(Id,Shoe.At(V(0,0,26.5)),V(26,22,17.5),Navy,Shoe.Turn,3.6);
            Eased(Id,Shoe.At(V(1.5,0,44.)),V(24,21,4.),Gilt,Shoe.Turn,2.1);
            for(double E:{-1.,1.})Stud(Id,Shoe.At(V(26.,E*10.,28.)),Shoe.Turn*Outward(),4.6,Gilt,10);
            for(double T:{.13,.62})
            {
                const V Seat=Cage(A,T),Ahead=(Cage(A,T+.01)-Cage(A,T-.01)).GetSafeNormal();
                const FQuat Lie=FRotationMatrix::MakeFromZY(Ahead,Side).ToQuat();
                Eased(Id,Seat,V(20.,17.,25.),Navy,Lie,3.);
                Eased(Id,Seat,V(21.5,18.5,11.),Gilt,Lie,2.6);
                for(double E:{-1.,1.})
                {
                    Eased(Id,Seat+Ahead*(E*21.),V(20.8,17.8,3.),Coral,Lie);
                    Stud(Id,Seat+Lie.GetAxisX()*(21.5*E),Lie*FQuat(V::RightVector,E*.5*Pi),5.8,Shade(Gilt,.79),10);
                }
            }
            // Each rib carries its own quarter of the hoop round the waist, lashed on with rope.
            Kit.Art(Id).Hoop(Kit.At(V(HubX,0,1812)),591,9,Cedar,24,8,Kit.Turn(),A-Pi*.25,A+Pi*.25);
            for(double E:{-1.,1.})
                Kit.Art(Id).Hoop(Kit.At(V(HubX,0,1812)),591,11.,Rope,3,8,Kit.Turn(),A+.042*E-.015,A+.042*E+.015);
            Mooring(Id,A);
        }

        const int Crown=Kit.Panel(Part::Timber,240);
        Kit.Block(Crown,V(HubX,0,2470),V(64,64,25));
        Kit.Block(Crown,V(HubX,0,2620),V(6,6,126));
        for(const int Id:Rib)Kit.RestOn(Crown,Id);
        Envelope(Crown);
        if(!Ornate)return;

        // One turned piece: a drum between two gilded rolls, and a cap that sweeps up to the
        // foot of the mast.
        Spun(Crown,V(HubX,0,2463),FQuat::Identity,{{0.,-15.,Shade(Coral,.6)},{80.,-15.,Shade(Coral,.7)},{80.,-15.,Shade(Gilt,.66)},{86.6,-18.6,Shade(Gilt,.8)},
            {89.6,-14.,Gilt},{86.6,-9.6,Shade(Gilt,1.1)},{83.6,-8.8,Gilt},{83.6,-8.8,Shade(Coral,.86)},{84.6,0.,Coral},{83.6,9.4,Shade(Coral,1.04)},
            {83.6,9.4,Shade(Gilt,.76)},{86.8,10.4,Gilt},{89.,15.,Shade(Gilt,1.08)},{85.,19.4,Shade(Gilt,1.12)},{78.,19.,Gilt},{78.,19.,Navy},
            {58.,24.,Navy},{40.,33.,Shade(Navy,1.1)},{28.,45.,Shade(Navy,1.16)},{24.,52.,Navy},{24.,52.,Shade(Gilt,.8)},{26.4,54.,Gilt},
            {24.,58.,Shade(Gilt,1.1)},{5.,60.,Gilt}},36);
        for(int J=0;J<12;++J)
        {
            const double Turn=Pi*J/6.;
            Stud(Crown,V(HubX,0,2463)+Compass(Turn)*84.,FQuat(V::UpVector,Turn)*Outward(),6.,Gilt,10);
        }
        Dowel(Crown,V(HubX,0,2500),V(HubX,0,2744),5.5,Cedar,10);
        Kit.Art(Crown).Globe(Kit.At(V(HubX,0,2748)),V(10.),Gilt,12);
        Windsock(Crown,V(HubX,0,2694),250,31,5.5);
        // No burner now. The biggest lantern in town hangs down the middle to the mouth.
        Lamp(Crown,V(HubX,0,2448),1362,52,28);
    }

    void Envelope(int Crown)
    {
        // Heights of each course of colliders, and how much of the gore's width it fills.
        static constexpr double Course[][3]={{1040,1300,.8},{1300,1560,.94},{1560,1900,1.},{1900,2160,.93},{2160,2345,.62}};
        for(int J=0;J<8;++J)
        {
            const double A=J*Pi*.25;
            const int Id=Gores[J]=Kit.Panel(Part::Roof,110);
            for(const auto& Tier:Course)
            {
                const V Low=Skin(A,Tier[0],0.),High=Skin(A,Tier[1],0.);
                const V Swell=(Skin(A,(Tier[0]+Tier[1])*.5,0.)-(Low+High)*.5)*.5;
                Strut(Id,Low+Swell,High+Swell,Compass(A+Pi*.5),.5*(Girth(Tier[0])+Girth(Tier[1]))*sin(Pi/8.)*Tier[2],9);
            }
            Kit.RestOn(Id,Crown);
            if(!Ornate)continue;

            Gore(Id,A,J%2?Linen:Saffron,J%2?Saffron:Coral);
            const bool Ahead=J<2 || J>6;
            if(J%4==0)PaintedLetter(Id,A);
            else if(J%2)PaintedWing(Id,Ahead?0.:Pi,J==1 || J==5?1.:-1.);
            else PaintedSeal(Id,A);
            // Two ropes lace it to the crown. One is made fast to an eyelet in the silk, and
            // the other goes on from the end of the tape.
            const V Eye=Billow(A,2334.,0.),Sky=(Billow(A,2334.,1.)-Eye).GetSafeNormal();
            Stud(Id,Eye,FQuat::FindBetweenNormals(V::UpVector,Sky),6.,Gilt,10);
            Strand(Id,Eye,V(HubX,0,2449)+Compass(A)*85.,2.4,Rope,5,true);
            Strand(Id,Billow(A+Pi/8.,Level(1.),0.),V(HubX,0,2449)+Compass(A+Pi/8.)*85.,2.4,Rope,5,true);
        }
    }
    // Silk from the mouth to the top, its bands cut in scallops. The colour runs from a warm
    // hem up to the plain cloth, with shade in the seams and in the gathers at both ends.
    // The lantern lights the lower half from inside, so it glows less with height.
    void Gore(int Id,double A,const Paint& Main,const Paint& Warm)
    {
        auto& Mesh=Kit.Art(Id);
        // From one seam to the other, closer together where the silk turns in.
        const FCuts Ws={-1.,-.963,-.91,-.84,-.74,-.62,-.48,-.33,-.17,0.,.17,.33,.48,.62,.74,.84,.91,.963,1.};
        auto Glowing=[](const Paint& Tone,double S,double Z)
        {
            const double Up=FMath::Clamp((Z-MouthZ)/1000.,0.,1.),Edge=FMath::Pow(FMath::Abs(S),5.);
            Paint Coat=Shade(Tone,1.045-.32*Edge+.024*sin(.019*Z+4.*S));
            Coat.Color.A=float((.02+.13*FMath::Square(1.-Up))*(1.1-.35*Edge));
            return Coat;
        };
        auto Band=[&](int Ranks,auto&& Low,auto&& High,auto&& Dye)
        {
            const FCuts Us=Even(Ranks);
            auto Height=[&](double U,double S){return Level(FMath::Lerp(Low(S),High(S),U));};
            Drape(Mesh,Us,Ws,[&](double U,double S){return Billow(A+S*Pi/8.,Height(U,S),0.);},[&](int J,int K)
            {
                const double Z=Height(Us[J],Ws[K]);
                return Glowing(Dye(Us[J],K,Z),Ws[K],Z);
            },true);
        };
        auto Flat=[](double T){return [T](double){return T;};};
        auto Hem=[](double T){return [T](double S){return T+.045*cos(.5*Pi*S);};};
        auto Swag=[](double T){return [T](double S){return T-.06*cos(.5*Pi*S);};};
        auto Plain=[](const Paint& Tone){return [&Tone](double,int,double){return Tone;};};
        // The hem is gathered into the hoop of the mouth. Its folds are fullest just above that,
        // and their ends tuck in under the navy tape, which is sewn over them.
        constexpr int SilkRows=25,CrownRows=8;
        const FCuts Gathers={0.,.024,.07,.15,.27,.43,.62,.82,1.},Files=Even(30);
        auto Hemmed=[](double U,double S){return Level(U*(.1025+.045*cos(.5*Pi*S)));};
        Drape(Mesh,Gathers,Files,[&](double U,double W)
        {
            const double S=2.*W-1.;
            return Billow(A+S*Pi/8.,Hemmed(U,S),Gather(U,S)-FMath::Pow(U,8.));
        },[&](int J,int K)
        {
            // Light comes through the backs of the folds, and shade lies between them.
            const double U=Gathers[J],S=2.*Files[K]-1.,Fold=FoldBack(U,S);
            return Glowing(Shade(Coral,FMath::Lerp(.54+.69*Fold,1.,U)),S,Hemmed(U,S));
        });
        // Cream and gold north stars on the skirt, following the valleys of
        // the pleats even on the underside where the player can look up.
        const FCuts Marks={0.,.18,.36,.44,.5,.56,.64,.82,1.};
        Drape(Mesh,Marks,Even(8),[&](double U,double W)
        {
            const double Height=.42+U*.42;
            const double S=(2.*W-1.)*.25*FMath::Pow(FMath::Max(0.,1.-2.*FMath::Abs(U-.5)),2.2);
            return Billow(A+S*Pi/8.,Hemmed(Height,S),Gather(Height,S)+2.2);
        },[&](int J,int K){return Shade(K==4?Paper:Saffron,.88+.2*Marks[J]);});
        Band(1,Hem(.1),Hem(.104),Plain(Saffron));
        Band(1,Hem(.104),Hem(.116),Plain(Navy));
        Band(SilkRows,Hem(.116),Swag(.785),[&](double,int,double Z){return Mix(Main,Warm,.42*FMath::Square(1.-FMath::Clamp((Z-1200.)/450.,0.,1.)));});
        Band(1,Swag(.785),Swag(.797),Plain(Coral));
        Band(1,Swag(.797),Swag(.8),Plain(Saffron));
        Band(CrownRows,Swag(.8),Flat(1.),[](double U,int K,double){return Shade(Navy,FMath::Lerp(1.1,K%2?1.28:.7,U*U));});

        // Tape over the seam with the next gore. It has the same cuts as the edge of the silk,
        // so the two run side by side all the way.
        FCuts Seam;
        for(double U:Gathers)Seam.Add(.1*U);
        auto Climb=[&Seam](double From,double To,int Ranks){for(int J=1;J<=Ranks;++J)Seam.Add(FMath::Lerp(From,To,double(J)/Ranks));};
        Climb(.1,.104,1);
        Climb(.104,.116,1);
        Climb(.116,.785,SilkRows);
        Climb(.785,.797,1);
        Climb(.797,.8,1);
        Climb(.8,1.,CrownRows);
        Drape(Mesh,Seam,{-1.,0.,1.},[&](double T,double S)
        {
            // Down at the mouth it rides on the fold below it.
            const double Z=Level(T),Aside=S*5.5/FMath::Max(40.,Girth(Z));
            const double Fold=Gather(FMath::Min(1.,T/.1025),1.-FMath::Abs(Aside)*8./Pi);
            return Billow(A+Pi/8.+Aside,Z,Fold+.8+2.*(1.-S*S));
        },[&](int J,int K){return Glowing(Shade(Navy,K==1?1.25:1.),.8,Level(Seam[J]));});
        // A hoop holds each end open. The tape is sewn round the lower one.
        const double Top=Level(1.);
        Mesh.Hoop(Kit.At(V(HubX,0,MouthZ)),Girth(MouthZ)*.98,6,Rush,8,8,Kit.Turn(),A-Pi/8.,A+Pi/8.);
        Mesh.Hoop(Kit.At(V(HubX,0,MouthZ)),Girth(MouthZ)*.98,7.4,Navy,3,6,Kit.Turn(),A+Pi/8.-.045,A+Pi/8.+.045);
        Mesh.Hoop(Kit.At(V(HubX,0,Top)),Girth(Top)*.98,4,Rush,6,6,Kit.Turn(),A-Pi/8.,A+Pi/8.);
    }

    // Paint on the envelope. Shape gives X round it and Y up it, from the middle of the
    // mark at bearing A.
    template<typename FShape,typename FTint>
    void Daub(int Id,double A,const FCuts& Us,const FCuts& Ws,double Proud,FShape&& Shape,FTint&& Tint)
    {
        Drape(Kit.Art(Id),Us,Ws,[&](double U,double W)
        {
            const FVector2D P=Shape(U,W);
            return Billow(A+P.X/MarkR,MarkZ+P.Y,Proud);
        },Tint);
    }
    void Patch(int Id,double A,double Half,double Tall,double Proud,const Paint& Tone)
    {
        const FCuts Us=Even(8);
        Daub(Id,A,Us,Even(16),Proud,[&](double U,double W){return FVector2D((2.*W-1.)*Half,(2.*U-1.)*Tall);},
            [&](int J,int){return Shade(Tone,.92+.08*Us[J]);});
    }
    // A disc or a ring, a little lighter toward its middle.
    void Spot(int Id,double A,FVector2D Mid,double R0,double R1,double Proud,const Paint& Tone,int Sides=18)
    {
        const FCuts Us=Even(R0>50. && R1<=0.?5:1);
        Daub(Id,A,Us,Even(Sides),Proud,[&](double U,double W)
        {
            const double Turn=2.*Pi*W,R=FMath::Lerp(R0,R1,U);
            return Mid+FVector2D(cos(Turn),sin(Turn))*R;
        },[&](int J,int){return Shade(Tone,.9+.14*Us[J]);});
    }
    void PaintedLetter(int Id,double A)
    {
        Patch(Id,A,166,112,2.6,Navy);
        Patch(Id,A,154,100,4.6,Paper);
        // The flap is folded over the rest, so it is the lighter of the two along the crease.
        const FCuts Us=Even(6);
        Daub(Id,A,Us,Even(16),5.8,[](double U,double W)
        {
            const double X=(2.*W-1.)*154.;
            return FVector2D(X,FMath::Lerp(.75*FMath::Abs(X)-16.,100.,U));
        },[&](int J,int){return Shade(Paper,1.03-.05*Us[J]);});
        for(double E:{-1.,1.})
            Daub(Id,A,{0.,1.},Even(10),E>0.?7.:7.6,[&](double U,double W)
            {
                // Both creases run left to right, so they face the same way.
                const FVector2D From=E>0.?FVector2D(0,-16):FVector2D(-154,100),To=E>0.?FVector2D(154,100):FVector2D(0,-16);
                const FVector2D Run=(To-From).GetSafeNormal();
                return FMath::Lerp(From,To,W)+FVector2D(-Run.Y,Run.X)*((U-.5)*13.);
            },[](int J,int){return Shade(Navy,J?1.12:.86);});
        Spot(Id,A,FVector2D(0,-12),42,34,9.,Shade(Coral,.6),28);
        Spot(Id,A,FVector2D(0,-12),34,0,9.,Coral,28);
        SkyRose(Id,A,-12.,26.,10.5);
    }
    void SkyRose(int Id,double A,double Mid,double R,double Proud)
    {
        for(int J=0;J<8;++J)
        {
            const double T=.25*Pi*J;
            const FVector2D Along(cos(T),sin(T)),Side(sin(T),-cos(T));
            Daub(Id,A,{0.,.32,.67,1.},{0.,.5,1.},Proud,[&](double U,double W)
            {
                const double Long=U<=.32?U:FMath::Lerp(.32,J%2?.66:1.,(U-.32)/.68);
                const double Wide=.32*tan(Pi/8.)*R*FMath::Min(U/.32,(1.-U)/.68);
                return FVector2D(0.,Mid)+Along*(R*Long)+Side*((2.*W-1.)*Wide);
            },[](int,int K){return K?Saffron:Paper;});
        }
        Spot(Id,A,FVector2D(0.,Mid),.29*R,0.,Proud+1.,Paper,16);
    }
    // Four feathers on the gore beside the letter. E is the side they point to.
    void PaintedWing(int Id,double A,double E)
    {
        // Height of the quill, reach, rise, bow, half width.
        static constexpr double Quill[][5]={{44,352,40,70,21},{8,318,14,44,20},{-28,262,-4,18,19},{-62,186,-20,-6,17}};
        // Cuts from the root to the tip, close together where the tip is round. Those of a
        // wing that points the other way run from its tip.
        static constexpr double Reach[]={0.,.07,.15,.23,.31,.39,.47,.55,.63,.7,.755,.755,.79,.79,.85,.9,.945,.977,.993,1.};
        static constexpr int Last=UE_ARRAY_COUNT(Reach)-1;
        FCuts Ws;
        for(int K=0;K<=Last;++K)Ws.Add(E>0.?Reach[K]:1.-Reach[Last-K]);
        for(int J=0;J<UE_ARRAY_COUNT(Quill);++J)
        {
            const double* Q=Quill[J];
            Daub(Id,A,{0.,.5,1.},Ws,3.,[&](double U,double W)
            {
                const double L=E>0.?W:1.-W,Slope=(Q[2]+2.*Q[3]*L)/Q[1];
                const double Wide=(2.*U-1.)*Q[4]*(.55+.45*L)*FMath::Sqrt(FMath::Max(.01,1.-FMath::Pow(FMath::Abs(L),6.)));
                const FVector2D Off=FVector2D(-Slope,1.).GetSafeNormal()*Wide;
                return FVector2D(E*(236.+Q[1]*L+Off.X),Q[0]+Q[2]*L+Q[3]*L*L+Off.Y);
            },[&](int Rank,int K)
            {
                // It pales toward the tip, and a light quill runs down the middle.
                const int Far=E>0.?K:Last-K;
                const Paint Dye=Far>12?Coral:Far>10?Saffron:J%2?Azure:Navy;
                return Shade(Dye,(.84+.24*Reach[Far])*(Rank==1?1.22:Rank==2?1.02:.86));
            });
        }
    }
    void PaintedSeal(int Id,double A)
    {
        Spot(Id,A,FVector2D(0,0),124,108,3.,Navy,36);
        Spot(Id,A,FVector2D(0,0),108,101,3.,Paper,36);
        Spot(Id,A,FVector2D(0,0),101,0,3.,Coral,36);
        for(int J=0;J<8;++J)
        {
            const double Turn=(J+.5)*Pi*.25;
            Spot(Id,A,FVector2D(cos(Turn),sin(Turn))*75.,10.,0,5.,Paper,14);
        }
        SkyRose(Id,A,0.,83.,6.);
    }

    // A striped sock on a swivel, streaming down the wind. Shank is the radius of the pole.
    void Windsock(int Id,V Swivel,double Long,double R,double Shank)
    {
        if(!Ornate)return;
        const V Side(-Breeze.Y,Breeze.X,0),Neck=Swivel+Breeze*24.;
        // A brass collar turns on the pole, and four stays hold the ring open.
        Spun(Id,Swivel,FQuat::Identity,{{Shank-.6,-7.,Shade(Gilt,.7)},{Shank+3.,-5.4,Gilt},{Shank+2.2,0.,Shade(Gilt,.86)},{Shank+3.,5.4,Gilt},
            {Shank-.6,7.,Shade(Gilt,1.1)}},12);
        for(int K=0;K<4;++K)
        {
            const double A=(K+.5)*Pi*.5;
            Strand(Id,Swivel,Neck+(Side*cos(A)+Lift(sin(A)))*R,1.5,Plum,4,true);
        }
        Kit.Art(Id).Hoop(Kit.At(Neck),R,2.8,Gilt,20,6,Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Breeze)));
        // Five lengths of cloth. Each fills between its seams, and the tail flutters.
        FCuts Us;
        for(int J=0;J<5;++J)for(int K=0;K<3;++K)Us.Add((J+.5*K)/5.);
        const FCuts Ws=Even(14);
        auto& Cloth=Kit.Ribbon(Id);
        const int First=Cloth.P.Num();
        Drape(Cloth,Us,Ws,[&](double U,double W)
        {
            const double Turn=2.*Pi*W,Full=(1.-.5*U)*(1.+.05*FMath::Abs(sin(5.*Pi*U)))*(1.+.07*U*U*U*sin(3.*Turn+1.));
            return Neck+Breeze*(Long*U)-Lift(.2*Long*U*U)+(Side*cos(Turn)+Lift(sin(Turn)))*(R*Full);
        },[&](int J,int K){return Shade(J/3%2?Linen:Coral,(J%3==1?1.:.84)+.07*sin(2.*Pi*Ws[K]));});
        Loosen(Cloth,First,Us,Ws.Num(),0.,.0052*Long);
    }

    // Seen from above the basket is a square with round corners, which turn about points this
    // far out along either axis.
    static constexpr double Nook=72.;
    // A place on it. W runs once round, anticlockwise from the start of the +X side, and gives
    // every side and every corner an eighth. Out counts from the middles of the corners.
    static V Hamper(double W,double Out,double Up)
    {
        const double Far=4.*(W-FMath::FloorToDouble(W));
        const int J=FMath::Min(int(Far),3);
        const double F=2.*(Far-J),A=.5*Pi*J;
        const V Middle(HubX,0,DeckZ+Up),Ahead=Compass(A),Aside=Compass(A+.5*Pi);
        if(F<1.)return Middle+Ahead*(Nook+Out)+Aside*(Nook*(2.*F-1.));
        return Middle+(Ahead+Aside)*Nook+Compass(A+.5*Pi*(F-1.))*Out;
    }
    // Cuts round it. Only the woven courses need extra cuts along the sides.
    static FCuts Rounded(int Bends,int Flats=1)
    {
        FCuts Cuts;
        for(int J=0;J<4;++J)
        {
            for(int K=0;K<Flats;++K)Cuts.Add(.25*J+.125*K/Flats);
            for(int K=0;K<Bends;++K)Cuts.Add(.25*J+.125*(1.+double(K)/Bends));
        }
        Cuts.Add(1.);
        return Cuts;
    }
    // The walls of the basket and its rim. Each course goes all the way round in one piece, so
    // light turns with it at the corners.
    void Wickerwork(int Id)
    {
        auto& Mesh=Kit.Art(Id);
        const FCuts Round=Rounded(5);
        // A roll of rush binds the foot.
        Drape(Mesh,Even(4),Round,[](double U,double W)
        {
            const double Turn=FMath::Lerp(-.4*Pi,.5*Pi,U);
            return Hamper(W,21.6+6.6*cos(Turn),7.6+6.6*sin(Turn));
        },[](int J,int){return Shade(Rush,.6+.14*J);});
        // Withies are coiled up from it, with shade between one round and the next and under
        // the rim. The numbers are two heights and how many rounds lie between them.
        static constexpr double Courses[][3]={{12.4,52.4,5.},{75.4,88.,2.}};
        // Paired rows of willow go alternately in front of and behind
        // the stakes. Let them flatten in the corners before they turn.
        const FCuts Weave=Rounded(6,16);
        for(int J=0;J<4;++J)for(int K=0;K<=8;++K)
        {
            const double W=.25*J+K/64.;
            Strand(Id,Hamper(W,21.8,8.),Hamper(W,21.8,92.),3.1,Rush,6,true);
        }
        for(const auto& Course:Courses)
        {
            const int Ranks=4*int(Course[2]);
            auto Rise=[&](double U){return FMath::Lerp(Course[0],Course[1],U);};
            Drape(Mesh,Even(Ranks),Weave,[&](double U,double W)
            {
                const double Travel=8.*(W-.25*FMath::FloorToDouble(W*4.));
                const double RiseOver=cos(8.*Pi*FMath::Min(Travel,1.));
                const double Step=sin(Pi*Course[2]*U);
                return Hamper(W,24.2+1.85*FMath::Abs(Step)+2.1*Step*RiseOver,Rise(U));
            },[&](int J,int K)
            {
                const double Open=1.-.34*FMath::Exp((Rise(double(J)/Ranks)-92.)/7.);
                const double Warm=.5+.5*cos(4.8*J+3.1*K);
                return Shade(Mix(Wicker,Rush,.17*Warm),Open*(J%4==0?.48:J%4==1?.84:J%4==2?1.12:.97));
            });
        }
        // The strap between them is painted like the edge of a letter. It is paced out in
        // quarters of the whole length, so a stripe is as wide in a corner as it is on a side.
        constexpr int Stripes=24;
        constexpr double Straight=.783;
        for(int J=0;J<Stripes;++J)
            Drape(Mesh,{0.,.5,1.},Even(6),[&](double U,double W)
            {
                const double Far=4.*(J+W)/Stripes+.104*U,Whole=FMath::FloorToDouble(Far),Rest=Far-Whole;
                const double Eighth=Rest<Straight?Rest/Straight:1.+(Rest-Straight)/(1.-Straight);
                return Hamper(.25*Whole+.125*Eighth,25.4,FMath::Lerp(51.8,76.2,U));
            },[&](int Rank,int){return Shade(J%2?Linen:J%4?Azure:Coral,.92+.05*Rank);});
        // Inside, the rounds are coarser, and it is dark toward the floor. This one runs the
        // other way to face inward, from the end of the first side, so the cuts in the corners
        // still fall on corners.
        Drape(Mesh,Even(16),Rounded(3),[](double U,double W)
        {
            return Hamper(.125-W,8.-1.7*FMath::Abs(sin(8.*Pi*U)),FMath::Lerp(2.,88.,U));
        },[](int J,int){return Shade(Wicker,(.5+.026*J)*(J%2?1.1:.76));});
        // The rim is one thick roll of rush, worn pale on top. It covers both walls, and its own
        // seam lies underneath.
        Drape(Mesh,Even(12),Rounded(6),[](double U,double W)
        {
            return Hamper(W,16.+9.5*sin(2.*Pi*U),92.-9.5*cos(2.*Pi*U));
        },[](int J,int){return Shade(Rush,.92-.26*cos(Pi*J/6.));});
        for(int J=0;J<4;++J)for(double E:{-1.,1.})
        {
            // Two narrow turns of cane under the suspension ropes.
            const double T=.25*J+.0625+E*.045;
            Drape(Mesh,Even(12),{0.,.3,.7,1.},[&](double U,double W)
            {
                const double A=2.*Pi*U,R=9.1+2.*sin(Pi*W);
                return Hamper(T+.008*(W-.5),16.+R*sin(A),92.-R*cos(A));
            },[](int,int K){return Shade(Rope,K==1 || K==2?1.:.63);},true);
        }
    }

    // The flight barometer is still bolted to the basket, with its red
    // pointer left on the fair-weather side of the dial.
    void Barometer(int Id)
    {
        const V Foot(HubX+97.,0.,DeckZ+50.);
        const FFace F(Foot,0.);
        const FQuat Lie=Outward();
        Spun(Id,Foot,Lie,{{26.,-4.,Plum},{27.,1.,Shade(Plum,.7)},{26.,4.,Navy},
            {24.,4.,Navy},{24.,4.,Shade(Gilt,.7)},{24.6,6.,Gilt},{23.8,9.,Shade(Gilt,1.18)},
            {22.2,9.6,Gilt},{20.,7.,Shade(Gilt,.6)},{20.,7.,Shade(Linen,.78)},{17.,7.,Linen},{0.,7.,Paper}},36);
        auto& Mesh=Kit.Art(Id);
        for(int K=-10;K<=10;++K)
        {
            const double Turn=.5*Pi+K*Pi/13.;
            const V Ray(0,cos(Turn),sin(Turn)),Side(0,sin(Turn),-cos(Turn));
            const double Half=K%2?.42:.85,Long=K%2?2.:4.;
            Drape(Mesh,{0.,1.},{0.,1.},[&](double U,double W)
            {
                return Foot+V(7.32,0.,0.)+Ray*(18.5-U*Long)+Side*((1.-2.*W)*Half);
            },[&](int,int){return K>6?Coral:Navy;});
        }
        const V Pivot=Foot+V(7.9,0,0),Arrow(0,.8,.6);
        Strand(Id,Pivot-Arrow*7.,Pivot+Arrow*15.,1.15,Coral,8);
        Stud(Id,Pivot+V(1.,0,0),Lie,3.4,Plum,12);
        Stud(Id,Pivot+V(2.8,0,0),Lie,1.6,Gilt,10);
        Rose(Id,F,V(7.08,0,-10.5),4.6);
        for(double E:{-1.,1.})
        {
            Eased(Id,F.At(V(0,E*28.,0)),V(3.,6.,6.),Navy,FQuat::Identity);
            Stud(Id,F.At(V(3.,E*28.,0)),Lie,3.,Gilt,10);
        }
    }

    // The basket stayed on the deck under its balloon. Its rim is just within a jump, so
    // it is a lookout as well as cover. Cords still tie it to the mouth over every corner,
    // and each is cut when either of its ends breaks.
    void Basket()
    {
        const int Id=Kit.Panel(Part::Prop,190);
        for(int J=0;J<4;++J)
        {
            const FFace F(V(HubX,0,DeckZ)+Compass(J*Pi*.5)*88.,J*Pi*.5);
            Kit.Block(Id,F.At(V(0,0,48.5)),V(8,J%2?80:96,47.5),F.Turn);
        }
        for(int K:{0,1})
        {
            Kit.RestOn(Id,DeckRear[K]);
            Kit.RestOn(Id,DeckFront[K]);
        }
        for(int J=0;J<4;++J)
        {
            const double A=(J+.5)*Pi*.5;
            const int Cord=Kit.Tether(Id,Gores[2*J+1]);
            if(!Ornate)continue;
            const V Low=V(HubX,0,DeckZ+264.)+Compass(A)*98.;
            for(double E:{-1.,1.})
            {
                // Each is hitched round the hoop of the mouth.
                Strand(Cord,Low,V(HubX,0,MouthZ-3.)+Compass(A+.3*E)*116.,1.8,Rope,5,true);
                Kit.Art(Cord).Hoop(Kit.At(V(HubX,0,MouthZ)),Girth(MouthZ)*.98,7.4,Rope,2,6,Kit.Turn(),A+.3*E-.03,A+.3*E+.03);
            }
            Spun(Cord,Low,FQuat::Identity,{{0.,-5.,Shade(Rope,.8)},{4.4,-3.,Shade(Rope,.9)},{5.2,.4,Rope},{3.6,4.,Rope},{0.,5.4,Rope}},7);
        }
        if(!Ornate)return;

        Flag(Id,HubX-80.,HubX+80.,-80,80,DeckZ+2.5,Rush);
        Wickerwork(Id);
        Barometer(Id);
        for(int J=0;J<4;++J)
        {
            const double A=J*Pi*.5;
            const FFace F(V(HubX,0,DeckZ)+Compass(A)*96.,A);
            for(double E:{-1.,1.})
            {
                // Two sandbags a side, each on a cord over the rim.
                const V Path[]={F.At(V(-7,E*52,101)),F.At(V(1,E*52,99)),F.At(V(5,E*52,86)),F.At(V(10,E*52,50))};
                Strand(Id,Path,1.6,Plum,4);
                Bag(Id,F.At(V(10,E*52,34)),F.Turn*FQuat(V::RightVector,-.5*Pi),V(17,13,11),Parcel,4,false);
            }
            // A round stake is let into the bend of each corner and ends under the rim. The
            // upright over it stands in a brass cup.
            const V Out=Compass(A+Pi*.25),Heel=V(HubX,0,DeckZ+90.)+Out*121.,Head=V(HubX,0,DeckZ+252.)+Out*98.;
            Strand(Id,V(HubX,0,DeckZ+1.)+Out*126.6,V(HubX,0,DeckZ+90.)+Out*126.6,4.6,Rush,8);
            Dowel(Id,Heel,Head,4.2,Cedar,8);
            const V Lean=(Head-Heel).GetSafeNormal();
            Spun(Id,Heel+Lean*8.,FQuat::FindBetweenNormals(V::UpVector,Lean),{{7.6,0.,Shade(Gilt,.7)},{7.8,4.,Gilt},{6.,12.,Shade(Gilt,1.08)},{4.,13.,Gilt}},10);
        }
        // The ring that took the load hangs just overhead, where every bend in it would show.
        Kit.Art(Id).Hoop(Kit.At(V(HubX,0,DeckZ+254.)),98,6.5,Cedar,40,8);
        Kit.Art(Id).Hoop(Kit.At(V(HubX,0,DeckZ+264.)),98,3.2,Gilt,40,6);
    }
    // A strapped case with the post's mark on both ends. Foot is the middle of its base.
    void Case(int Id,V Foot,double Turn,V Half,Paint Tone)
    {
        const FFace F(Foot,Turn);
        Kit.Solid(Id,F.At(Lift(Half.Z)),Half,Tone,F.Turn);
        if(!Ornate)return;
        for(double E:{-1.,1.})
        {
            Trim(Id,F,V(E*Half.X*.56-5.,-Half.Y-1.5,1),V(E*Half.X*.56+5.,Half.Y+1.5,2.*Half.Z+1.5),Plum);
            const double Wide=.46*Half.Y;
            Letter(Id,FFace(F.At(V(E*(Half.X+.4),0,Half.Z)),E>0.?Turn:Turn+Pi),Wide,.64*Wide);
        }
        // It has been about: brass on every corner, and a rope handle on either side.
        const double Cap=FMath::Min(5.2,.2*Half.Z),Lid=1.62*Half.Z;
        for(double A:{-1.,1.})for(double B:{-1.,1.})for(double D:{-1.,1.})
            Eased(Id,F.At(V(A*(Half.X-Cap+.9),B*(Half.Y-Cap+.9),Half.Z+D*(Half.Z-Cap+.9))),V(Cap),Gilt,F.Turn,1.6);
        for(double B:{-1.,1.})
        {
            const double Grip=.28*Half.X,Side=B*Half.Y;
            const V Loop[]={F.At(V(-Grip,Side,1.36*Half.Z)),F.At(V(-.86*Grip,Side+3.4*B,1.28*Half.Z)),F.At(V(0,Side+4.4*B,1.28*Half.Z-4.4)),
                F.At(V(.86*Grip,Side+3.4*B,1.28*Half.Z)),F.At(V(Grip,Side,1.36*Half.Z))};
            Strand(Id,Loop,1.4,Rope,6,true,.1);
            for(double E:{-1.,1.})Stud(Id,F.At(V(Grip*E,Side,1.36*Half.Z)),F.Turn*FQuat(V::ForwardVector,-.5*Pi*B),2.7,Gilt,7);
        }
        // The lid is sealed in front. The rest was added at one counter or another on the way.
        Trim(Id,F,V(-Half.X-.4,-Half.Y-.4,Lid),V(Half.X+.4,Half.Y+.4,Lid+1.2),Shade(Tone,.46));
        SealingWax(Id,F.At(V(Half.X+.6,0,Lid+.6)),F.Turn*Outward(),FMath::Min(4.4,.12*Half.Y));
        Stamp(Id,F,V(Half.X+.4,-.74*Half.Y,1.24*Half.Z),1.2+.085*Half.Y,Azure);
        Label(Id,F,V(Half.X+1.2,.72*Half.Y,1.56*Half.Z),FMath::Min(17.,.58*Half.Z),.16,Coral);
    }
    // A counter is boarded down to the floor, so what looks like cover is cover.
    void Counter(int Id,V Foot,V Half)
    {
        const double Top=2.*Half.Z;
        Kit.Solid(Id,Foot+Lift(Half.Z),Half,Skirt);
        if(!Ornate)return;
        Trim(Id,Foot-V(Half.X+4.,Half.Y+4.,7.-Top),Foot+V(Half.X+4.,Half.Y+4.,Top+1.),Cedar);
        Trim(Id,Foot-V(Half.X+2.,Half.Y+2.,0),Foot+V(Half.X+2.,Half.Y+2.,9),Plum);
        for(int J=-1;J<=1;++J)
            Kit.Box(Id,Foot+V(.62*J*Half.X,0,Half.Z),V(16,Half.Y+1.4,16),J?Saffron:Coral,FQuat(V::RightVector,Pi*.25));
    }
    // A stuffed bag along X of Lie, tied at the neck. Size is half its length, width and
    // height. Folds run down it from the tie, and one that lies on something is flat below.
    void Bag(int Id,V Heart,FQuat Lie,V Size,const Paint& Tone,int Folds,bool Lying)
    {
        if(!Ornate)return;
        // From the closed end to the ruff: how far along it, and how wide it is there.
        static constexpr double Form[][2]={{-1.,0.},{-.92,.5},{-.58,.88},{-.08,1.},{.42,.9},{.74,.52},{.9,.22},{1.03,.32},{1.2,.44}};
        // Three files to a fold: the back of it and both sides of the hollow that follows.
        const FCuts Us=Even(8),Ws=Even(3*Folds);
        auto Drawn=[](double U){return FMath::SmoothStep(.35,.78,U);};
        Drape(Kit.Art(Id),Us,Ws,[&](double U,double W)
        {
            const FVector2D P=Profile(Form,U);
            const double Turn=2.*Pi*W,Wide=FMath::Max(0.,P.Y)*(1.+.17*Drawn(U)*cos(Folds*Turn));
            double Up=Wide*sin(Turn);
            if(Lying)Up=(Up<-.7?-.7-.78*(-.7-Up):Up)+.9*FMath::Square(FMath::Max(0.,P.X-.6));
            return Heart+Lie.RotateVector(V(P.X,Wide*cos(Turn),Up)*Size);
        },[&](int J,int K)
        {
            return Shade(Tone,.93+(Lying?.1*sin(2.*Pi*Ws[K]):0.)+Drawn(Us[J])*(K%3?-.15:.08));
        });
        const double Neck=.13*(Size.Y+Size.Z);
        Kit.Art(Id).Hoop(Kit.At(Heart+Lie.RotateVector(V(.9*Size.X,0,Lying?.08*Size.Z:0.))),Neck,.35*Neck,Rope,8,4,Kit.Turn(Lie*FQuat(V::RightVector,.5*Pi)));
    }
    // The same on its side.
    void Sack(int Id,V Heart,V Size,double Turn,const Paint& Tone)
    {
        Bag(Id,Heart,FQuat(V::UpVector,Turn),Size,Tone,5,true);
    }

    // Fittings of the courier station, from here down to the goggles. All of it is trimming. Every
    // piece is drawn on the panel that carries it, so it goes when that does.

    // A slip of paper or a patch of paint that lies on a face. At is its middle, and Lean turns it
    // in the plane. It has one side and four corners, so there can be plenty of them.
    void Card(int Id,const FFace& F,V At,double Half,double Tall,const Paint& Tone,double Lean=0.)
    {
        if(!Ornate)return;
        const V Along=F.Turn.RotateVector(V(0.,cos(Lean),sin(Lean)))*Half,Up=F.Turn.RotateVector(V(0.,-sin(Lean),cos(Lean)))*Tall;
        const V Mid=F.At(At);
        Kit.Art(Id).Quad(Kit.At(Mid-Along-Up),Kit.At(Mid+Along-Up),Kit.At(Mid+Along+Up),Kit.At(Mid-Along+Up),Tone);
    }
    // A postage stamp: a cream margin, its colour, and a dark hill in front of the sky.
    void Stamp(int Id,const FFace& F,V At,double Size,const Paint& Tone)
    {
        Card(Id,F,At,Size,1.2*Size,Paper);
        Card(Id,F,At+V(.4,0,0),.78*Size,.96*Size,Tone);
        Card(Id,F,At+V(.8,0,-.5*Size),.78*Size,.46*Size,Shade(Tone,.5));
    }
    // Sealing wax with the print of a ring in it.
    void SealingWax(int Id,V Seat,FQuat Lie,double R)
    {
        Spun(Id,Seat,Lie,{{R,-.1*R,Shade(Coral,.62)},{.95*R,.24*R,Coral},{.66*R,.36*R,Shade(Coral,1.14)},
            {.54*R,.2*R,Shade(Coral,.76)},{0.,.26*R,Shade(Coral,1.04)}},10);
    }
    // A luggage label on a loop of twine. Hook is where the twine is tied, just proud of the face,
    // and Lean is how far the label has swung from there. Its band tells which road it takes.
    void Label(int Id,const FFace& F,V Hook,double Long,double Lean,const Paint& Road)
    {
        if(!Ornate)return;
        const V Down(0.,sin(Lean),-cos(Lean)),Over(0.,-cos(Lean),-sin(Lean));
        const V Eye=Hook+Down*(.35*Long);
        Strand(Id,F.At(Hook),F.At(Eye),.4,Rope,3,true);
        Drape(Kit.Art(Id),{0.,.16,.62,.62,.78,.78,1.},{0.,1.},[&](double U,double W)
        {
            return F.At(Eye+Down*(Long*(U-.09))+Over*((2.*W-1.)*.27*Long*FMath::Min(1.,.5+3.2*U)));
        },[&](int J,int){return J==3 || J==4?Road:Shade(Paper,J?1.:.88);});
        Stud(Id,F.At(Eye+V(.1,0,0)),F.Turn*Outward(),.085*Long,Gilt,6);
    }
    // A parcel done up in paper and string, with its label, a stamp, and a bow that somebody took
    // care over. The base of the face is the middle of its foot. Nothing stops anyone from walking
    // through it, so it only goes where a wall, a slope or a solid already keeps them off.
    void Packet(int Id,const FFace& F,V Half,const Paint& Tone,const Paint& Cord,int Mark)
    {
        if(!Ornate)return;
        const Paint* Roads[]={&Azure,&Coral,&Saffron};
        const double Top=2.*Half.Z,Off=(Mark%3-1)*.2*Half.X;
        Eased(Id,F.At(Lift(Half.Z)),Half,Tone,F.Turn,1.8);
        // String both ways, and one turn of it is never quite in the middle.
        Trim(Id,F,V(Off-1.,-Half.Y-.7,-.4),V(Off+1.,Half.Y+.7,Top+.7),Cord);
        Trim(Id,F,V(-Half.X-.9,-1.,-.4),V(Half.X+.9,1.,Top+.9),Cord);
        const V Knot(Off,0.,Top+1.2);
        for(double E:{-1.,1.})
        {
            const V Loop[]={F.At(Knot),F.At(Knot+V(1.6,4.4*E,2.8)),F.At(Knot+V(.4,8.4*E,1.8)),F.At(Knot+V(-2.,5.2*E,.4)),F.At(Knot)};
            Strand(Id,Loop,.75,Cord,4,true);
        }
        Stud(Id,F.At(Knot),F.Turn,1.9,Cord,6);
        FFace Front=F;
        Front.Base=F.At(V(Half.X+.3,0,0));
        const double Size=FMath::Min(3.8,.17*Half.Y+.8);
        Label(Id,Front,V(1.3,0,.92*Top),FMath::Min(15.,.64*Top),Mark%2?.42:-.34,*Roads[(Mark+1)%3]);
        Stamp(Id,Front,V(.2,-.66*Half.Y,Top-1.9*Size),Size,*Roads[Mark%3]);
    }
    // A rope made up in a hank. Its loops hang down a face from Hook, and the last turns are taken
    // round the neck to hold them together.
    void Hank(int Id,const FFace& F,V Hook,double Wide,double Long,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr int Steps=13;
        for(int K=0;K<3;++K)
        {
            V Path[Steps+1];
            for(int J=0;J<=Steps;++J)
            {
                const double A=2.*Pi*J/Steps,Drop=.5*(1.-cos(A)),Full=.3+.7*FMath::SmoothStep(.12,.62,Drop);
                Path[J]=F.At(Hook+V(1.7+1.2*K,sin(A)*Full*Wide*(1.-.16*K)+(K-1)*.08*Long*Drop,-Long*(1.-.1*K)*Drop));
            }
            Strand(Id,Path,1.55,Shade(Tone,1.04-.07*K),5,true,.12);
        }
        Eased(Id,F.At(Hook+V(2.9,0,-.25*Long)),V(3.4,.36*Wide+1.6,2.9),Shade(Tone,.9),F.Turn,1.8);
    }
    // A horn cleat on a face, its two arms along Lean. Seat is on the face itself.
    void Cleat(int Id,const FFace& F,V Seat,double Long,double Lean)
    {
        if(!Ornate)return;
        const FQuat Roll(V::ForwardVector,Lean);
        const V Arm=(F.Turn*Roll).GetAxisY();
        Eased(Id,F.At(Seat+V(.8,0,0)),V(1.3,.44*Long,2.8),Navy,F.Turn*Roll,.9);
        Strand(Id,F.At(Seat),F.At(Seat+V(5.4,0,0)),2.1,Shade(Gilt,.8),6,true);
        Spun(Id,F.At(Seat+V(5.6,0,0)),FQuat::FindBetweenNormals(V::UpVector,Arm),{{0.,-Long,Gilt},{1.1,-.93*Long,Gilt},{1.7,-.5*Long,Shade(Gilt,.9)},
            {2.6,-.14*Long,Gilt},{2.6,.14*Long,Gilt},{1.7,.5*Long,Shade(Gilt,.9)},{1.1,.93*Long,Gilt},{0.,Long,Gilt}},7);
    }
    // A pulley block, seen along its axle. The cheeks are turned from one wood, and the wheel that
    // runs between them is brass. An iron strop goes over both, up to whatever carries the block.
    void Pulley(int Id,const FFace& F,V Axle,double R)
    {
        if(!Ornate)return;
        const FQuat Lie=F.Turn*Outward();
        for(double E:{-1.,1.})
        {
            Spun(Id,F.At(Axle+V(.46*R*E,0,0)),Lie,{{0.,-.15*R,Shade(Cedar,.8)},{.9*R,-.15*R,Cedar},{1.04*R,0.,Shade(Cedar,.88)},
                {.9*R,.15*R,Cedar},{0.,.15*R,Shade(Cedar,1.1)}},14);
            Eased(Id,F.At(Axle+V(.65*R*E,0,.32*R)),V(.07*R,.17*R,.98*R),Iron,F.Turn,.6);
            Stud(Id,F.At(Axle+V(.7*R*E,0,0)),F.Turn*FQuat(V::RightVector,.5*Pi*E),.24*R,Gilt,8);
        }
        Spun(Id,F.At(Axle),Lie,{{.97*R,-.28*R,Shade(Gilt,.8)},{.76*R,0.,Shade(Gilt,.66)},{.97*R,.28*R,Gilt}},14);
        Eased(Id,F.At(Axle+V(0,0,1.3*R)),V(.74*R,.21*R,.13*R),Iron,F.Turn,.8);
    }
    // Rope wound on a square post where the carts come past, so that a hub only scuffs the rope. Foot
    // is on the axis of the post, and Half is half its width either way.
    void Fender(int Id,V Foot,V Half,int Turns)
    {
        if(!Ornate)return;
        constexpr double Round=3.1,Cut=5.;
        const double A=Half.X+2.5,B=Half.Y+2.5;
        TArray<V,TInlineAllocator<49>> Path;
        for(int J=0;J<=8*Turns;++J)
        {
            // It turns every corner in two steps, and climbs by its own width on each round.
            const int K=J%8;
            const double X=K==0 || K==7?-A:K==1 || K==6?Cut-A:K==2 || K==5?A-Cut:A;
            const double Y=K==1 || K==2?-B:K==0 || K==3?Cut-B:K==4 || K==7?B-Cut:B;
            Path.Add(Foot+V(X,Y,Round*(1.+.25*J)));
        }
        Strand(Id,Path,Round,Rope,6,true,.1);
    }
    // A guy from the rope over a rib to a stake in the turf. The line comes back up through a wooden
    // slide, which takes in its slack. A rag is tied to it, so that nobody trips in the dark.
    void Guy(int Id,V High,V Foot)
    {
        if(!Ornate)return;
        const V Away=V(Foot.X-High.X,Foot.Y-High.Y,0.).GetSafeNormal(),Side(-Away.Y,Away.X,0.);
        const V Lean=(V::UpVector+Away*.4).GetSafeNormal(),Eye=Foot+Lean*14.;
        auto Line=[&](double T){return FMath::Lerp(High,Eye,T)-Lift(8.*sin(Pi*T));};
        V Path[7];
        for(int J=0;J<7;++J)Path[J]=Line(J/6.);
        Strand(Id,Path,1.8,Rope,6,true,.1);
        const V Slide=Line(.62),Pull=(High-Eye).GetSafeNormal();
        const V Back[]={Slide+Side*3.4,Line(.8)+Side*4.6,Eye+Side*4.8};
        Strand(Id,Back,1.3,Shade(Rope,.9),5,true);
        Eased(Id,Slide+Side*1.7,V(2.2,4.8,8.),Cedar,FRotationMatrix::MakeFromZY(Pull,Side).ToQuat(),1.6);
        // The stake leans away from the pull. Its head has been painted, and hit often.
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Lean);
        Spun(Id,Foot,Lie,{{3.,-8.,Shade(Cedar,.6)},{4.2,6.,Cedar},{4.2,20.,Shade(Cedar,1.06)},{6.2,21.,Shade(Coral,.7)},{6.6,26.,Coral},
            {4.6,29.,Shade(Coral,1.1)},{0.,29.8,Shade(Wicker,1.1)}},9);
        Kit.Art(Id).Hoop(Kit.At(Eye),5.4,1.8,Rope,9,5,Kit.Turn(Lie));
        const V Knot=Line(.36);
        Drape(Kit.Art(Id),{0.,.5,1.},{0.,.5,1.},[&](double U,double W)
        {
            return Knot+Breeze*(21.*U*(1.-.3*W))-Lift(7.*W+5.*U*U+2.*sin(5.*U+2.*W));
        },[](int J,int K){return Shade(Coral,.8+.12*J+.08*K);});
    }
    // A festival pennon on a staff, its foot in a brass socket. Rise is the way the staff points. The
    // cloth is in the same batch as the scallops of the mouth, and moves the way they do.
    void Pennon(int Id,V Foot,V Rise,double Tall,const Paint& Field,const Paint& Fly)
    {
        if(!Ornate)return;
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Rise);
        const V Drift(-Breeze.Y,Breeze.X,0.),Head=Foot+Rise*(Tall-5.);
        Strand(Id,Foot,Foot+Rise*Tall,2.3,Cedar,7,true);
        Spun(Id,Foot,Lie,{{6.6,-4.,Shade(Gilt,.66)},{6.8,3.,Gilt},{4.4,6.5,Shade(Gilt,1.1)},{4.6,13.,Gilt},{2.2,15.,Shade(Gilt,.8)}},9);
        Spun(Id,Foot+Rise*Tall,Lie,{{2.2,-2.,Shade(Gilt,.7)},{4.9,2.,Gilt},{4.6,6.,Shade(Gilt,1.1)},{0.,11.,Gilt}},8);
        const double Hoist=.34*Tall,Long=.6*Tall,Beat=.02*Foot.Y;
        const FCuts Us={0.,.17,.36,.58,.58,.8,1.},Ws={0.,.25,.5,.75,1.};
        auto& Cloth=Kit.Ribbon(Id);
        const int First=Cloth.P.Num();
        Drape(Cloth,Us,Ws,[&](double U,double W)
        {
            // It is cut in a swallowtail, and it narrows and sinks a little on the way there.
            const double Far=Long*U*(1.-.26*U*(1.-FMath::Abs(2.*W-1.)));
            return Head-Rise*(Hoist*(W+.4*U*(.5-W)))+Breeze*Far-Lift(.14*Long*U*U)+Drift*(4.6*U*sin(5.2*U+1.5*W+Beat));
        },[&](int J,int K){return Shade(J>3?Fly:Field,.9+.05*(J%3)+.08*sin(Pi*Ws[K]));});
        Loosen(Cloth,First,Us,Ws.Num(),0.,.4);
    }
    // A mail bag hung up by its neck, with a band sewn round it and its label on. Hook is where the
    // line is made fast. Size is that of a Bag, so X is half its height.
    void HungBag(int Id,V Hook,double Drop,V Size,const Paint& Tone,const Paint& Band,double Turn)
    {
        if(!Ornate)return;
        const V Neck=Hook-Lift(Drop),Heart=Neck-Lift(.9*Size.X);
        const FFace F(Heart,Turn);
        const FQuat Lie=F.Turn*FQuat(V::RightVector,-.5*Pi);
        constexpr int Folds=6;
        Strand(Id,Hook,Neck,1.5,Rope,5,true);
        Bag(Id,Heart,Lie,Size,Tone,Folds,false);
        // It has the corners of the bag, a finger's breadth further out.
        Drape(Kit.Art(Id),{0.,.12,.5,.88,1.},Even(3*Folds),[&](double U,double W)
        {
            const double Up=-.34+.36*U,Belly=1.-(Up<-.08?.24:.2)*FMath::Abs(Up+.08);
            const double Wide=Belly+.01+.022*FMath::Min(1.,8.*FMath::Min(U,1.-U));
            return Heart+Lie.RotateVector(V(Up,Wide*cos(2.*Pi*W),Wide*sin(2.*Pi*W))*Size);
        },[&](int J,int){return Shade(Band,J==2?1.08:.86);});
        const V Tie(1.03*Size.Z,1.5,.74*Size.X);
        Strand(Id,Neck,F.At(Tie),.5,Rope,3,true);
        Label(Id,F,Tie,.46*Size.X,.16,Band);
    }
    // The packers' hoist. A block hangs from the rail that carries the canvas, high over the counter.
    // One part of the fall has a sealed parcel in the sling. The other is made up in a hank.
    void Hoist(int Id,V Rail)
    {
        if(!Ornate)return;
        constexpr double Wheel=12.5;
        const FFace F(Rail-Lift(33.),0.);
        for(double E:{-1.,1.})Kit.Art(Id).Hoop(Kit.At(Rail+V(4.2*E,0,0)),6.8,1.9,Rope,10,5,Kit.Turn(FQuat(V::RightVector,.5*Pi)));
        Strand(Id,Rail-Lift(6.),F.At(Lift(1.36*Wheel)),2.6,Iron,6,true);
        Pulley(Id,F,V::ZeroVector,Wheel);
        constexpr double Groove=.84*Wheel;
        const V Hook=F.At(V(0,-Groove,-46.)),Tail=F.At(V(0,Groove,-22.));
        const V Fall[]={Hook,F.At(V(0,-Groove,0)),F.At(V(0,-.6*Groove,.62*Wheel)),F.At(V(0,0,.86*Wheel)),
            F.At(V(0,.6*Groove,.62*Wheel)),F.At(V(0,Groove,0)),Tail};
        Strand(Id,Fall,1.7,Rope,6,true);
        Hank(Id,FFace(Tail,0.),V(-3.,0,4.),12.,40.,Rope);
        // An iron hook, and four legs down to the string round the parcel.
        const V Crook[]={Hook+Lift(4.),Hook+V(0,2.4,-2.),Hook+V(0,3.8,-6.4),Hook+V(0,.6,-9.6),Hook+V(0,-3.4,-7.)};
        Strand(Id,Crook,1.3,Iron,6);
        const V Half(23.,18.,15.);
        const FFace Load(Hook-Lift(27.+2.*Half.Z),.3);
        Packet(Id,Load,Half,Saffron,Coral,1);
        for(double E:{-1.,1.})
        {
            Strand(Id,Hook-Lift(9.),Load.At(V(E*Half.X,0,2.*Half.Z)),.9,Rope,4,true);
            Strand(Id,Hook-Lift(9.),Load.At(V(0,E*Half.Y,2.*Half.Z)),.9,Rope,4,true);
        }
    }
    // A wind dial. It reads like a chart that somebody stood on end, with the way ahead at the top.
    // The pointer is a vane, so its tail lies the way that the windsocks stream.
    void WindDial(int Id,const FFace& F,double R)
    {
        if(!Ornate)return;
        const bool Grand=R>30.;
        const double G=R/44.,Glass=8.4*G;
        const FQuat Lie=F.Turn*Outward();
        Spun(Id,F.Base,Lie,{{R+6.*G,-1.,Shade(Cedar,.6)},{R+6.6*G,4.*G,Cedar},{R+4.6*G,8.*G,Shade(Cedar,1.16)},{R+1.4*G,8.6*G,Shade(Cedar,.84)},
            {R+1.4*G,8.6*G,Shade(Gilt,.66)},{R+1.2*G,11.*G,Gilt},{R-.8*G,12.4*G,Shade(Gilt,1.14)},{R-2.8*G,11.*G,Gilt},{R-3.6*G,Glass,Shade(Gilt,.56)},
            {R-3.6*G,Glass,Shade(Navy,.66)},{R-6.*G,Glass,Navy},{.66*R,Glass,Navy},{.66*R,Glass,Paper},{.61*R,Glass,Paper},
            {.61*R,Glass,Shade(Azure,.76)},{0.,Glass,Azure}},Grand?40:22);
        const int Marks=Grand?32:16;
        for(int J=0;J<Marks;++J)
        {
            const int Rank=J%(Marks/4)==0?0:J%2?2:1;
            const double Turn=2.*Pi*J/Marks,Long=Rank==0?.085:Rank==1?.06:.034,Wide=Rank==0?.024:Rank==1?.015:.01;
            Card(Id,F,V(Glass+.6*G,.765*R*cos(Turn),.765*R*sin(Turn)),Long*R,Wide*R,Rank?Linen:Saffron,Turn);
        }
        Rose(Id,F,V(Glass+.2*G,0,0),.56*R);
        const V Drift=F.Turn.UnrotateVector(Breeze),Blow(0.,Drift.Y,-Drift.X),Pin(Glass+.17*R,0.,0.);
        Strand(Id,F.At(Pin-Blow*(.66*R)),F.At(Pin+Blow*(.62*R)),.028*R,Coral,6);
        Spun(Id,F.At(Pin-Blow*(.62*R)),F.Turn*FQuat::FindBetweenNormals(V::UpVector,-Blow),{{.115*R,0.,Shade(Coral,.7)},{.1*R,.02*R,Coral},{0.,.27*R,Shade(Coral,1.12)}},8);
        const double Swing=atan2(Blow.Z,Blow.Y);
        Card(Id,F,Pin+Blow*(.52*R)+V(.05*R,0,0),.13*R,.09*R,Coral,Swing);
        for(double Far:{.45,.52,.59})Card(Id,F,Pin+Blow*(Far*R)+V(.06*R,0,0),.012*R,.09*R,Paper,Swing);
        Stud(Id,F.At(Pin-V(.03*R,0,0)),Lie,.11*R,Gilt,12);
    }
    // A posting box under a little barrel roof, for the front of a post. Base is on the floor below
    // it, and Angle is the way it looks. It stands out no further than the shoe and a hand.
    void PostingBox(int Id,V Base,double Angle,const Paint& Tone)
    {
        if(!Ornate)return;
        const FFace F(Base,Angle);
        Eased(Id,F.At(V(1.4,0,127.)),V(1.8,18.8,33.),Cedar,F.Turn,1.2);
        Eased(Id,F.At(V(9.,0,125.)),V(8.4,15.6,22.),Tone,F.Turn,3.);
        Eased(Id,F.At(V(8.,0,101.)),V(6.6,12.,3.),Shade(Tone,.66),F.Turn,1.6);
        auto Vault=[&F](double X,double W,double Grow){return F.At(V(X,-(15.6+Grow)*cos(Pi*W),144.+(11.5+Grow)*sin(Pi*W)));};
        auto& Mesh=Kit.Art(Id);
        Drape(Mesh,{0.,1.},Even(8),[&](double U,double W){return FMath::Lerp(F.At(V(17.3,0,144.)),Vault(17.3,W,0.),U);},
            [&](int J,int){return Shade(Tone,J?1.12:.94);});
        Drape(Mesh,{0.,1.},Even(8),[&](double U,double W){return Vault(20.4*(1.-U),W,1.8);},
            [](int J,int){return Shade(Navy,J?.8:1.2);});
        V Rim[9];
        for(int J=0;J<9;++J)Rim[J]=Vault(20.4,J/8.,1.4);
        Strand(Id,Rim,1.2,Gilt,6);
        // A dark slot below a lip that keeps the rain out, the mark of the post, and a keyhole.
        Eased(Id,F.At(V(17.2,0,138.)),V(.9,10.6,2.1),Shade(Plum,.35),F.Turn,.6);
        Eased(Id,F.At(V(18.6,0,141.6)),V(2.6,12.4,1.1),Gilt,F.Turn*FQuat(V::RightVector,.5),.8);
        Letter(Id,FFace(F.At(V(17.4,0,121.)),Angle),10.5,7.4);
        Stud(Id,F.At(V(17.3,0,107.6)),F.Turn*Outward(),1.9,Gilt,8);
    }
    // A bank of drawers let into the end of a counter. Each has a card in a brass holder and a knob.
    // One of them was not pushed quite home.
    void Drawers(int Id,const FFace& F,double Half,double Lo,double Hi,int Files,int Ranks)
    {
        if(!Ornate)return;
        const double Wide=2.*Half/Files,Tall=(Hi-Lo)/Ranks;
        for(int J=0;J<Files;++J)for(int K=0;K<Ranks;++K)
        {
            const double Out=J==0 && K==Ranks-1?6.:0.;
            const V Mid(0.,Wide*(J+.5)-Half,Lo+Tall*(K+.5));
            Eased(Id,F.At(Mid+V(.8+.5*Out,0,0)),V(1.8+.5*Out,.5*Wide-1.5,.5*Tall-1.3),Mix(Cedar,PlankC,.22*((J+2*K)%3)),F.Turn,1.3);
            Card(Id,F,Mid+V(2.8+Out,0,.2*Tall),6.6,2.9,Shade(Gilt,.9));
            Card(Id,F,Mid+V(3.1+Out,0,.2*Tall),5.6,2.,Paper);
            Stud(Id,F.At(Mid+V(2.6+Out,0,-.19*Tall)),F.Turn*Outward(),2.7,Gilt,9);
        }
    }
    // A small rack of cubbies that hangs on a wall, with post for the next flights sorted into it. At
    // is its middle. It is no deeper than a hand is long.
    void Cubby(int Id,const FFace& F,V At,double Half,double Tall,int Files,int Ranks,int Seed)
    {
        if(!Ornate)return;
        constexpr double Deep=16.;
        const Paint* Roads[]={&Azure,&Saffron,&Coral,&Linen};
        const double Wide=2.*Half/Files,High=2.*Tall/Ranks;
        Trim(Id,F,At+V(-.5,-Half,-Tall),At+V(1.6,Half,Tall),Shade(Plum,.8));
        for(int J=0;J<=Files;++J)
        {
            const double Y=Wide*J-Half,Edge=J==0 || J==Files?1.6:1.1;
            Trim(Id,F,At+V(0,Y-Edge,-Tall),At+V(Deep-(Edge>1.5?0.:.8),Y+Edge,Tall),Cedar);
        }
        for(int K=0;K<=Ranks;++K)Trim(Id,F,At+V(0,-Half,High*K-Tall-1.1),At+V(Deep-.4,Half,High*K-Tall+1.1),Shade(Cedar,1.08));
        Eased(Id,F.At(At+V(.5*Deep,0,Tall+2.4)),V(.5*Deep+2.,Half+4.,1.9),Navy,F.Turn,1.2);
        for(int J=0;J<Files;++J)for(int K=0;K<Ranks;++K)
        {
            const Paint& Road=*Roads[(J+Seed)%4];
            const V Foot=At+V(0,Wide*(J+.5)-Half,High*K-Tall+1.1);
            Card(Id,F,Foot+V(Deep-.1,0,-1.1),.24*Wide,.95,Paper);
            const int Pick=(J*5+K*3+Seed)%6;
            if(Pick==4)continue;
            if(Pick==1)
            {
                // Two charts, rolled up and pushed in on top of each other.
                for(double E:{-1.,1.})
                    Spun(Id,F.At(Foot+V(2.,3.6*E,3.7)),F.Turn*Outward(),{{3.6,0.,Paper},{3.6,15.4,Paper},{2.8,16.,Shade(Paper,.8)},{0.,14.6,Shade(Parcel,.36)}},9);
                continue;
            }
            const double Lean=.05*((J*3+K*7+Seed)%5-2),Stack=.3*High+.05*High*((J+K*2+Seed)%4);
            Trim(Id,F,Foot+V(2.,-.36*Wide,0),Foot+V(Deep-4.4,.3*Wide,1.5*Stack),Pick%2?Paper:Linen,FQuat(V::ForwardVector,Lean));
            Trim(Id,F,Foot+V(4.,-.28*Wide,0),Foot+V(Deep-2.6,.37*Wide,1.1*Stack),Road,FQuat(V::ForwardVector,-.6*Lean));
        }
    }
    // The route board. The island is on it as the pilots see it, with a thread from pin to pin for
    // today's round. The other slips are for whoever is on the packing floor.
    void RouteBoard(int Id,const FFace& F,double Half,double Tall)
    {
        if(!Ornate)return;
        const FQuat Lie=F.Turn*Outward();
        Eased(Id,F.At(V(1.2,0,0)),V(2.,Half+4.,Tall+4.),Cedar,F.Turn,1.4);
        Eased(Id,F.At(V(4.4,0,Tall+6.4)),V(6.,Half+7.,1.8),Navy,F.Turn*FQuat(V::RightVector,.16),1.2);
        Card(Id,F,V(3.5,0,0),Half,Tall,Shade(Parcel,.74));
        const V Chart(4.,.25*Half,.1*Tall);
        Card(Id,F,Chart,.68*Half,.78*Tall,Paper,.025);
        Card(Id,F,Chart+V(.4,0,0),.61*Half,.7*Tall,Mix(Azure,Linen,.5),.025);
        const FCuts Us={0.,.62,.62,1.};
        const double Coast=.41*Half,Long=.46*Tall;
        Drape(Kit.Art(Id),Us,Even(20),[&](double U,double W)
        {
            // Bays and capes. The high ground follows the coast at a distance.
            const double A=-2.*Pi*W,R=U*(1.+.2*cos(2.*A+.7)+.13*sin(3.*A)+.06*cos(5.*A+1.));
            return F.At(Chart+V(.9+.5*(1.-U),R*Coast*cos(A),R*Long*sin(A)));
        },[](int J,int){return J<2?Shade(PlankA,1.04-.1*J):Mix(PlankC,Paper,.2*J-.2);});
        static constexpr double Pins[][2]={{.38,-.42},{.12,-.16},{.24,.2},{-.1,.4},{-.36,.12}};
        for(int J=0;J<UE_ARRAY_COUNT(Pins);++J)
        {
            const V Pin=Chart+V(1.8,Pins[J][0]*Half*1.1,Pins[J][1]*Tall);
            Stud(Id,F.At(Pin),Lie,1.8,J?Coral:Navy,7);
            if(!J)continue;
            const V Prior=Chart+V(1.8,Pins[J-1][0]*Half*1.1,Pins[J-1][1]*Tall);
            Strand(Id,F.At(Prior+V(.5,0,0)),F.At(Pin+V(.5,0,0)),.4,Coral,3,true);
        }
        // Slips of paper down the other side, a line or two on each.
        const Paint* Slips[]={&Saffron,&Paper,&Linen};
        for(int J=0;J<3;++J)
        {
            const double Lean=.07*(J%2?1.:-1.2);
            const V Slip(4.+.2*J,-(.7+.02*J)*Half,(.56-.56*J)*Tall);
            Card(Id,F,Slip,.23*Half,.23*Tall,*Slips[J],Lean);
            for(int K=0;K<3;++K)Card(Id,F,Slip+V(.4,.02*Half*(K-1),(.08-.08*K)*Tall),(K==2?.1:.16)*Half,.014*Tall,Navy,Lean);
            Stud(Id,F.At(Slip+V(.2,0,.17*Tall)),Lie,1.5,J==1?Azure:Coral,6);
        }
    }
    // A bill for the festival in a painted frame, with the balloon on it as it was when it flew. At is
    // its middle, Tall is half its height, and Main is the colour of the envelope.
    void Poster(int Id,const FFace& F,V At,double Tall,const Paint& Main)
    {
        if(!Ornate)return;
        const double Half=.72*Tall;
        Eased(Id,F.At(At+V(1.,0,0)),V(1.8,Half+2.8,Tall+2.8),Navy,F.Turn,1.2);
        Card(Id,F,At+V(3.1,0,0),Half,Tall,Paper);
        Card(Id,F,At+V(3.5,0,.16*Tall),.88*Half,.76*Tall,Mix(Azure,Linen,.3));
        const V Mouth=At+V(3.9,0,-.26*Tall);
        const FCuts Ws={-1.,-.36,-.36,.36,.36,1.};
        Drape(Kit.Art(Id),Even(9),Ws,[&](double U,double W)
        {
            // Narrow at the mouth and full above the middle, and closed at the top.
            const double Wide=.05*(1.-U)+.42*FMath::Pow(FMath::Max(0.,sin(Pi*FMath::Pow(FMath::Clamp(U,0.,1.),.82))),.8);
            return F.At(Mouth+V(0,W*Wide*Tall,1.04*Tall*U));
        },[&](int J,int K){return Shade(K==2 || K==3?Paper:Main,.86+.022*J);});
        Card(Id,F,Mouth+V(0,0,-.15*Tall),.085*Tall,.065*Tall,Cedar);
        for(double E:{-1.,1.})Card(Id,F,Mouth+V(.1,.055*Tall*E,-.045*Tall),.008*Tall,.05*Tall,Navy);
        Card(Id,F,At+V(3.5,0,-.74*Tall),.76*Half,.085*Tall,Coral);
        Card(Id,F,At+V(3.5,0,-.9*Tall),.5*Half,.03*Tall,Navy);
    }
    // What the ground crew reads before anything is let go: cups that count the wind, a vane that
    // looks into it, and a dial at the height of the eye. Heel is the foot of the pole.
    void WindStation(int Id,V Heel)
    {
        if(!Ornate)return;
        constexpr double Yard=446.,Half=72.;
        const FQuat Plumb=FQuat::Identity;
        Eased(Id,Heel+Lift(Yard),V(3.4,Half,4.2),Cedar,Plumb,1.6);
        Spun(Id,Heel+Lift(Yard-7.),Plumb,{{8.4,0.,Shade(Gilt,.7)},{12.4,2.2,Gilt},{12.4,11.8,Shade(Gilt,1.04)},{8.4,14.,Shade(Gilt,1.1)}},12);
        for(double E:{-1.,1.})
        {
            Eased(Id,Heel+V(0,E*Half,Yard),V(4.4,3.,5.2),Gilt,Plumb,1.4);
            Strand(Id,Heel+V(0,E*7.,Yard-42.),Heel+V(0,E*44.,Yard-2.),1.8,Iron,6,true);
        }
        const V Hub=Heel+V(0,Half-7.,Yard+38.);
        Strand(Id,Hub-Lift(36.),Hub,1.6,Iron,6,true);
        Spun(Id,Hub,Plumb,{{1.6,-7.,Shade(Gilt,.7)},{4.,-4.,Gilt},{4.,3.,Gilt},{0.,7.,Shade(Gilt,1.1)}},10);
        for(int K=0;K<4;++K)
        {
            const double A=.5*Pi*K+.5;
            const V Ray=Compass(A);
            Strand(Id,Hub,Hub+Ray*18.,1.,Iron,5,true);
            Spun(Id,Hub+Ray*25.,FQuat::FindBetweenNormals(V::UpVector,Compass(A+.5*Pi)),{{0.,-8.2,Shade(Coral,.8)},{5.,-6.6,Coral},{7.9,-2.6,Coral},
                {8.6,0.,Shade(Coral,1.14)},{7.5,.2,Paper},{6.6,-2.8,Shade(Paper,.86)},{0.,-6.4,Shade(Paper,.68)}},10);
        }
        const V Pivot=Heel+V(0,7.-Half,Yard+34.);
        Strand(Id,Pivot-Lift(32.),Pivot,1.6,Iron,6,true);
        Spun(Id,Pivot,Plumb,{{1.6,-6.,Shade(Gilt,.7)},{3.6,-3.,Gilt},{3.6,2.6,Gilt},{0.,6.,Shade(Gilt,1.1)}},10);
        Strand(Id,Pivot-Breeze*30.,Pivot+Breeze*24.,1.4,Gilt,6);
        Spun(Id,Pivot-Breeze*28.,FQuat::FindBetweenNormals(V::UpVector,-Breeze),{{5.6,0.,Shade(Gilt,.7)},{4.8,1.,Gilt},{0.,15.,Shade(Gilt,1.12)}},8);
        Drape(Kit.Art(Id),{0.,.3,.3,1.},{0.,.5,1.},[&](double U,double W)
        {
            return Pivot+Breeze*(15.+22.*U-9.*U*(1.-FMath::Abs(2.*W-1.)))+Lift((2.*W-1.)*(4.4+7.6*U));
        },[](int J,int K){return Shade(J<2?Saffron:Azure,K==1?1.14:.94);});

        // The halyard of the sock comes down to a cleat, and the dial hangs where the path goes by.
        const FFace Lee(Heel+V(0,8.8,0),.5*Pi),Path(Heel+V(8.6,0,0),0.);
        for(double E:{-1.,1.})Strand(Id,Lee.At(V(1.,2.2*E,578.)),Lee.At(V(2.4,1.4*E,122.)),1.,Rope,5,true);
        Cleat(Id,Lee,V(0,0,118.),10.,.5*Pi);
        Hank(Id,Lee,V(3.6,0,121.),11.,42.,Rope);
        Eased(Id,Path.At(V(2.4,0,154.)),V(2.4,19.,30.),Cedar,Plumb,1.8);
        WindDial(Id,FFace(Path.At(V(4.8,0,163.)),0.),12.8);
        Card(Id,Path,V(5.1,0,136.),13.,7.2,Paper);
        for(int K=0;K<3;++K)Card(Id,Path,V(5.4,K==2?3.:0.,140.-4.*K),K==2?7.:10.,.6,Navy);
    }

    // Labels wait on a cord below the edge of a counter, on the side that people pass. F is that side,
    // from the floor up.
    void LabelLine(int Id,const FFace& F,double Half)
    {
        if(!Ornate)return;
        constexpr int Last=12;
        // It sags between four studs. Far runs from -1 to 1 along it.
        auto Cord=[Half](double Far){return V(2.4,Half*Far,77.-5.*FMath::Abs(sin(1.5*Pi*(Far+1.))));};
        V Path[Last+1];
        for(int J=0;J<=Last;++J)Path[J]=F.At(Cord(J/6.-1.));
        Strand(Id,Path,.9,Rope,5,true);
        for(int J=0;J<=Last;J+=4)Stud(Id,F.At(V(.4,Half*(J/6.-1.),77.)),F.Turn*Outward(),3.1,Gilt,8);
        Label(Id,F,Cord(-.62)+V(1.1,0,0),15.,.14,Azure);
        Label(Id,F,Cord(-.46)+V(1.1,0,0),13.,-.2,Coral);
        Label(Id,F,Cord(.44)+V(1.1,0,0),15.,-.1,Saffron);
    }
    // An ink pad with two hand stamps beside it. At is on the top of whatever they stand on.
    void DeskSet(int Id,V At,double Turn)
    {
        if(!Ornate)return;
        const FFace F(At,Turn);
        Eased(Id,F.At(V(0,0,1.1)),V(5.,7.5,1.3),Plum,F.Turn,.8);
        Eased(Id,F.At(V(0,0,2.4)),V(3.8,6.2,.6),Shade(Coral,.7),F.Turn,.4);
        for(double E:{0.,1.})
            Spun(Id,F.At(V(1.5-3.*E,13.+9.5*E,0)),FQuat::Identity,{{3.8,-.2,Shade(Plum,.7)},{3.9,2.4,Plum},{3.2,3.2,Shade(Cedar,.8)},{1.6,5.,Cedar},
                {1.4,8.4,Shade(Cedar,.9)},{2.9,10.8,E>0.?Azure:Coral},{2.7,13.2,E>0.?Azure:Coral},{0.,14.6,Linen}},9);
    }
    // The packers' counter. The drawers face the mouth. What is in use lies on top, between the case
    // that has just been weighed and the scales.
    void PackingCounter(int Id)
    {
        if(!Ornate)return;
        const FQuat Plumb=FQuat::Identity;
        Drawers(Id,FFace(V(850,385,0),0.),39.,10.,78.,2,3);
        LabelLine(Id,FFace(V(745,343,0),-.5*Pi),98.);
        DeskSet(Id,V(782,349.5,88),-.5*Pi);
        // The day book is open at today, with a ribbon in it and a pen across the page.
        const FFace Book(V(754,361,88),.22);
        Eased(Id,Book.At(Lift(.9)),V(10.4,16.,1.1),Navy,Book.Turn,.7);
        Drape(Kit.Art(Id),{0.,1.},{0.,.1,.24,.38,.47,.5,.53,.62,.76,.9,1.},[&](double U,double W)
        {
            const double Leaf=FMath::Abs(2.*W-1.);
            return Book.At(V(19.*U-9.5,15.*(1.-2.*W),2.15+3.*FMath::Sqrt(FMath::Max(0.,Leaf))*(1.12-Leaf)));
        },[](int,int K){return Shade(Paper,K==5?.62:K==4 || K==6?.9:1.03);});
        const V Marker[]={Book.At(V(-9.,.6,3.2)),Book.At(V(4.,.8,3.2)),Book.At(V(10.4,.4,3.)),Book.At(V(13.,-.6,.8))};
        Strand(Id,Marker,.7,Coral,4);
        Strand(Id,Book.At(V(-3.,-11.,3.9)),Book.At(V(4.5,-2.,3.9)),.6,Cedar,5);
        // Brass weights, largest first, and the bell for service.
        for(int J=0;J<3;++J)
        {
            const double R=5.4-.95*J;
            Spun(Id,V(778.+13.*J-J*J,414.,88.),Plumb,{{R,-.2,Shade(Gilt,.7)},{R,1.5*R,Gilt},{.9*R,1.7*R,Shade(Gilt,1.1)},{.36*R,1.8*R,Shade(Gilt,.8)},
                {.36*R,2.1*R,Gilt},{.62*R,2.4*R,Gilt},{0.,2.8*R,Shade(Gilt,1.1)}},10);
        }
        Spun(Id,V(744,411,88),Plumb,{{7.,-.2,Shade(Plum,.8)},{7.,1.6,Plum},{6.4,1.8,Shade(Gilt,.7)},{6.,4.2,Gilt},{4.,6.8,Shade(Gilt,1.1)},{1.2,7.7,Gilt},
            {1.,9.,Shade(Gilt,.8)},{1.9,9.8,Gilt},{0.,11.2,Shade(Gilt,1.1)}},12);
        // A ball of string has rolled up against the wrapping paper.
        Kit.Art(Id).Globe(Kit.At(V(817,411,94.2)),V(6.4),Rope,10);
    }
    // The handcart, loaded and lashed. It has shafts to push it by and a chock at the wheel, because
    // somebody means to come back for it. F is the ground below the middle of the tray.
    void CartGear(int Id,const FFace& F)
    {
        if(!Ornate)return;
        for(double E:{-1.,1.})
        {
            const V Shaft[]={F.At(V(-58.,33.*E,42.)),F.At(V(-92.,33.*E,44.)),F.At(V(-112.,32.*E,53.)),F.At(V(-136.,31.*E,69.))};
            Strand(Id,Shaft,2.6,Cedar,7);
            Strand(Id,F.At(V(-121.,31.7*E,59.)),F.At(V(-138.,31.*E,70.3)),3.5,Coral,8);
            Airmail(Id,F.At(V(-84.,47.*E,55.)),F.At(V(84.,47.*E,55.)),F.Turn.RotateVector(V(0,E,0)),10.);
            // An iron tyre has been shrunk on to either wheel.
            const FQuat Abeam=F.Turn*FQuat(V::ForwardVector,-.5*Pi*E);
            Spun(Id,F.At(V(0,52.*E,44.)),Abeam,{{43.4,-3.2,Shade(Iron,.7)},{45.6,-2.7,Iron},{45.6,2.7,Iron},{43.4,3.2,Shade(Iron,1.1)}},24);
            Eased(Id,F.At(V(-34.,52.*E,3.2)),V(8.,5.,4.2),Wicker,F.Turn*FQuat(V::RightVector,-.34),1.4);
            for(double X:{-42.,58.})Stud(Id,F.At(V(X,47.*E,81.)),Abeam,3.6,Gilt,8);
        }
        Strand(Id,F.At(V(-107.,-32.,50.6)),F.At(V(-107.,32.,50.6)),1.9,Cedar,6,true);
        // Two lines go over the load from hook to hook.
        const V Aft[]={F.At(V(-42.,-49.6,82.)),F.At(V(-42.,-49.9,92.6)),F.At(V(-42.,-37.6,101.5)),F.At(V(-42.,-3.,102.)),F.At(V(-42.,31.6,101.5)),
            F.At(V(-42.,49.9,92.6)),F.At(V(-42.,49.6,82.))};
        const V Fore[]={F.At(V(58.,-49.6,82.)),F.At(V(58.,-49.9,92.6)),F.At(V(58.,-31.6,108.5)),F.At(V(58.,2.,109.)),F.At(V(58.,35.6,108.5)),
            F.At(V(58.,49.9,92.6)),F.At(V(58.,49.6,82.))};
        Strand(Id,Aft,1.5,Rope,6,true,.1);
        Strand(Id,Fore,1.5,Rope,6,true,.1);
        FFace Head=F,Flank=F;
        Head.Base=F.At(V(74.3,0,0));
        Flank.Base=F.At(V(0,-49.4,0));
        Flank.Turn=F.Turn*FQuat(V::UpVector,-.5*Pi);
        Stamp(Id,Head,V(0,-21.,98.),4.4,Coral);
        Stamp(Id,Head,V(0,-11.,98.),4.4,Azure);
        Label(Id,Flank,V(2.2,58.4,84.),16.,-.16,Coral);
        SealingWax(Id,F.At(V(15.,-13.,84.2)),F.Turn,5.);
    }
    // The pillar box has a door for the collector, a letter that was not pushed right in, and a
    // signal at its side that is up while there is something to fetch.
    void PillarGear(int Id,V Foot)
    {
        if(!Ornate)return;
        const FQuat Plumb=FQuat::Identity;
        for(double Z:{26.,73.4})
            Spun(Id,Foot+Lift(Z),Plumb,{{28.4,0.,Shade(Gilt,.7)},{30.5,1.,Gilt},{30.5,3.4,Shade(Gilt,1.06)},{28.4,4.4,Shade(Gilt,1.1)}},24);
        Drape(Kit.Art(Id),{0.,.05,.95,1.},{0.,.04,.2,.35,.5,.65,.8,.96,1.},[&](double U,double W)
        {
            const double Rim=FMath::Min(1.,25.*FMath::Min(FMath::Min(U,1.-U),FMath::Min(W,1.-W)));
            return Foot+Compass(1.7*(W-.5))*(28.5+1.7*Rim)+Lift(FMath::Lerp(32.6,71.4,U));
        },[](int J,int K){return Shade(Coral,J%3 && K%8?1.1:.62);});
        for(double Z:{38.,60.})
            Spun(Id,Foot+Compass(-.89)*29.6+Lift(Z),Plumb,{{0.,-.4,Gilt},{1.7,0.,Shade(Gilt,.8)},{1.7,6.4,Gilt},{0.,6.8,Shade(Gilt,1.1)}},8);
        const V Lock=Foot+Compass(.69)*30.+Lift(53.);
        Stud(Id,Lock,FQuat(V::UpVector,.69)*Outward(),2.8,Gilt,10);
        Eased(Id,Foot+V(35.,2.,89.2),V(7.4,9.4,.6),Paper,FQuat(V::UpVector,.1)*FQuat(V::RightVector,.12),.4);
        Spun(Id,Foot,Plumb,{{6.,126.2,Shade(Gilt,.7)},{6.6,128.4,Gilt},{3.2,130.6,Shade(Gilt,.8)},{4.8,134.4,Gilt},{0.,139.,Shade(Gilt,1.1)}},10);
        const V Pin=Foot+V(0,-30.5,74.);
        Stud(Id,Pin,FQuat(V::ForwardVector,.5*Pi),3.6,Gilt,9);
        Strand(Id,Pin-V(0,1.6,0),Pin+V(0,-3.,45.),1.4,Iron,6);
        Eased(Id,Pin+V(0,-12.,38.),V(.9,8.6,6.4),Saffron,Plumb,.6);
        Card(Id,FFace(Pin+V(1.,-12.,38.),0.),V(.2,0,0),5.,3.2,Paper);
    }

    // A courier has put down a pair of flight goggles on the yellow parcel.
    // The scarf lies under one earpiece and spills over the corner of the lid.
    void Goggles(int Id,const FFace& F)
    {
        auto& Mesh=Kit.Art(Id);
        static constexpr double Silk[][2]={{38.8,-23.},{40.6,-16.},{39.7,-8.},{39.,0.},
            {36.,3.3},{26.,3.5},{14.,3.1},{2.,2.7},{-10.,2.4}};
        const FCuts Cloth={0.,.06,.06,.102,.102,.147,.147,.18,.18,.24,.31,.375,.44,.5,.61,.72,.86,1.};
        const FCuts Pleats=Even(12);
        Drape(Mesh,Cloth,Pleats,[&](double U,double W)
        {
            const FVector2D Point=Profile(Silk,U);
            const double Fold=sin(Pi*(4.*W+1.2*U))+.28*cos(Pi*(8.*W-U));
            const double Flat=FMath::SmoothStep(.36,.52,U);
            return F.At(V(Point.X+1.25*Fold*(1.-Flat),-21.+9.*(2.*W-1.)+3.*U,
                Point.Y+Fold*Flat+FMath::Max(0.,1.-U*3.)*(4.*W+.5*Fold)));
        },[&](int J,int K)
        {
            const Paint Dye=J==2 || J==3 || J==6 || J==7?Linen:Coral;
            return Shade(Dye,.9+.15*sin(Pi*(4.*Pleats[K]+1.2*Cloth[J])));
        });
        // Thick russet strap with a pale welt, bent around behind the lenses.
        const FCuts Strap={0.,.1,.18,.18,.26,.26,.74,.74,.82,.82,.92,1.};
        Drape(Mesh,Strap,Even(22),[&](double U,double W)
        {
            const double A=.5*Pi+W*Pi;
            return F.At(V(10.+33.*cos(A),20.7*sin(A),9.5+8.2*cos(A)+8.*U));
        },[](int J,int){return J==3 || J==4 || J==7 || J==8?Wicker:Shade(Cedar,.58);});
        const Paint Sea(0x267797,.21f,.24f,.19f),Deep(0x133859,.3f,.19f,.1f),Gleam(0xbbfbff,.23f,.18f,.68f);
        for(double E:{-1.,1.})
        {
            const V Eye=F.At(V(12.,E*10.6,12.2));
            const FQuat Lie=F.Turn*FQuat(V::UpVector,E*.17)*FQuat(V::RightVector,-.23)*Outward();
            // The padded eyecup rolls back into the leather. The brass frame
            // steps up to the lens, a convex disc with two reflected streaks.
            Spun(Id,Eye,Lie,{{0.,-5.,Shade(Plum,.5)},{8.1,-5.,Plum},{10.2,-4.,Shade(Cedar,.6)},
                {10.8,-2.,Cedar},{10.1,.4,Shade(Plum,.84)},{9.9,.4,Plum},{9.9,.4,Shade(Gilt,.6)},
                {10.2,1.4,Gilt},{9.7,3.2,Shade(Gilt,1.1)},{8.6,3.6,Gilt},{8.1,3.,Shade(Gilt,.67)},
                {8.1,3.,Deep},{6.,4.2,Sea},{3.2,4.9,Sea},{0.,5.1,Mix(Sea,Gleam,.36)}},22);
            for(double R:{4.8,6.2})
            {
                V Glint[6];
                for(int J=0;J<6;++J)
                {
                    const double A=1.7+.18*J;
                    Glint[J]=Eye+Lie.RotateVector(V(R*cos(A),R*sin(A),R>5.?4.23:4.65));
                }
                Strand(Id,Glint,R>5.?.42:.24,Gleam,6);
            }
            Eased(Id,F.At(V(10.,21.*E,13.)),V(3.8,1.4,4.4),Gilt,F.Turn,1.2);
            Stud(Id,F.At(V(10.,22.3*E,13.)),F.Turn*FQuat(V::ForwardVector,-E*Pi*.5),1.45,Plum,8);
        }
        const V Bridge[]={F.At(V(15.,-4.,14.)),F.At(V(16.,-2.,16.)),F.At(V(16.2,0.,16.6)),
            F.At(V(16.,2.,16.)),F.At(V(15.,4.,14.))};
        Strand(Id,Bridge,1.6,Gilt,8,true);
    }

    void Furnish()
    {
        // Packing floor. Both pieces stand in the front bay, clear of the aisle and of
        // the side openings, and break the long view from the mouth to the back wall.
        const int Cases=Kit.Panel(Part::Prop,140);
        Case(Cases,V(772,-380,-1),.12,V(58,50,46),Parcel);
        Case(Cases,V(766,-374,91),.45,V(36,32,27),Saffron);
        const int Bench=Kit.Panel(Part::Prop,130);
        Counter(Bench,V(745,385,-1),V(105,42,44));
        Case(Bench,V(694,384,87),.22,V(34,26,20),Parcel);
        // Mail sacks break a fall off the chute. They are low enough to walk over.
        const int Sacks=Kit.Panel(Part::Prop,70);
        Kit.Block(Sacks,V(398,341,14),V(42,60,17));

        // Sorting room.
        const int Table=Kit.Panel(Part::Prop,130);
        Counter(Table,V(-160,-442,-1),V(110,42,44));

        // Loft. Bolts of balloon silk lie below one window, parcels wait below the other.
        const int Silk=Kit.Panel(Part::Prop,100);
        Kit.Block(Silk,V(-178,-444,LoftZ+41.),V(108,42,42));
        Kit.RestOn(Silk,LoftFront[0]);
        const int Queue=Kit.Panel(Part::Prop,110);
        Case(Queue,V(-190,424,LoftZ),0.,V(58,44,38),Parcel);
        Case(Queue,V(-206,420,LoftZ+76.),.3,V(32,28,21),Saffron);
        Kit.RestOn(Queue,LoftFront[1]);

        // Deck. Ballast is stacked where it covers the head of the stair.
        const int Ballast=Kit.Panel(Part::Prop,120);
        const V Heap(-640,-300,DeckZ);
        Kit.Block(Ballast,Heap+Lift(24),V(72,25,25));
        Kit.Block(Ballast,Heap+Lift(60),V(30,22,13));
        Kit.RestOn(Ballast,DeckRear[0]);

        // Outside. A loaded handcart, a letter box beside the path and the ground crew's
        // own windsock, which has room to swing right round.
        const int Cart=Kit.Panel(Part::Prop,120);
        const FFace Tray(V(1060,560,0),.5);
        Kit.Block(Cart,Tray.At(V(0,0,52)),V(84,54,55),Tray.Turn);
        const int Pillar=Kit.Panel(Part::Prop,100);
        const V Box(1120,-260,0);
        Kit.Block(Pillar,Box+Lift(60),V(26,26,66));
        const int Pole=Kit.Panel(Part::Timber,170);
        const V Heel(1010,-800,0);
        Kit.Solid(Pole,Heel+Lift(10),V(34,34,20),Navy);
        Kit.Block(Pole,Heel+Lift(320),V(9,9,300));
        if(!Ornate)return;

        Goggles(Cases,FFace(V(766,-374,145),.45));

        // The working end of the post. Each of these only adds trimming to a piece from the list above.
        PackingCounter(Bench);
        Drawers(Table,FFace(V(-50,-442,0),0.),39.,10.,78.,2,3);
        LabelLine(Table,FFace(V(-160,-400,0),.5*Pi),102.);
        DeskSet(Table,V(-118,-410,88),-.5*Pi);
        CartGear(Cart,Tray);
        PillarGear(Pillar,Box);
        WindStation(Pole,Heel);

        // Scales with one sealed letter against a weight. A turned foot carries a brass pillar,
        // which swells a little below the middle and ends in a finial over the beam.
        const V Scales(790,385,88),Low=Scales+V(-34,0,49),High=Scales+V(34,0,57);
        const FQuat Plumb=FQuat::Identity;
        Spun(Bench,Scales,Plumb,{{20.,-.5,Shade(Plum,.8)},{20.,2.4,Plum},{17.8,5.,Shade(Plum,1.25)},{3.,7.4,Plum,2}},18);
        Spun(Bench,Scales,Plumb,{{6.4,6.,Shade(Gilt,.7)},{2.6,10.4,Gilt},{3.5,27.,Shade(Gilt,1.06)},{2.1,50.,Shade(Gilt,.86)},{3.7,51.4,Gilt},
            {3.7,54.8,Shade(Gilt,1.08)},{1.7,56.8,Shade(Gilt,.8)},{2.6,60.2,Gilt},{0.,62.8,Shade(Gilt,1.1)}},8);
        // The beam is thickest where it is carried and has a knob at either end.
        Spun(Bench,(Low+High)*.5,FQuat::FindBetweenNormals(V::UpVector,(High-Low).GetSafeNormal()),{{0.,-36.,Gilt},{1.7,-34.2,Gilt},
            {1.,-31.,Shade(Gilt,.86)},{2.3,0.,Shade(Gilt,1.06)},{1.,31.,Shade(Gilt,.86)},{1.7,34.2,Gilt},{0.,36.,Gilt}},6);
        for(const V& Tip:{Low,High})
        {
            // From each knob three cords go down to the lip of a beaten dish.
            const V Dish=Tip-Lift(28);
            for(int K=0;K<3;++K)Strand(Bench,Tip,Dish+Compass(K*Pi/1.5)*12.1+Lift(1.4),.6,Gilt,3,true);
            Spun(Bench,Dish,Plumb,{{0.,-2.,Shade(Gilt,.6)},{12.6,1.2,Shade(Gilt,.86)},{12.,1.8,Shade(Gilt,1.1)},{0.,-1.,Shade(Gilt,.9)}},16);
        }
        Spun(Bench,Low-Lift(28),Plumb,{{4.9,-.4,Shade(Navy,.8)},{5.,6.6,Navy},{3.4,8.8,Shade(Navy,1.3)},{1.4,9.6,Navy},{1.4,9.6,Shade(Gilt,.8)},
            {2.2,11.6,Gilt},{0.,13.,Shade(Gilt,1.1)}},10);
        // The letter lies across the lip, between the cords.
        Trim(Bench,High+V(-9,-8,-26.6),High+V(9,8,-25.),Paper);
        Spun(Bench,High-Lift(25),Plumb,{{2.4,-.1,Shade(Coral,.7)},{1.9,.7,Coral},{0.,.9,Shade(Coral,1.1)}},8);
        // A roll of wrapping paper, dark down the middle.
        Spun(Bench,V(834,350,97),FQuat(V::ForwardVector,-.5*Pi),{{0.,.9,Shade(Parcel,.3)},{8.3,0.,Shade(Paper,.84)},{9.,.9,Paper},{9.,69.1,Paper},
            {8.3,70.,Shade(Paper,.84)},{0.,69.1,Shade(Parcel,.3)}},12);
        Sack(Sacks,V(382,308,16),V(29,25,18),.5,Linen);
        Sack(Sacks,V(386,374,16),V(29,25,18),2.3,Parcel);
        Sack(Sacks,V(422,341,15),V(26,23,17),-.3,Linen);

        // Letters tied in bundles, by colour.
        const Paint* Dyes[]={&Paper,&Saffron,&Paper,&Coral,&Azure};
        for(int J=0;J<5;++J)
        {
            const FFace Bundle(V(-246.+43.*J,-440.+7.*(J%3-1),87),.24*(J%3-1));
            Trim(Table,Bundle,V(-14,-20,0),V(14,20,9.+5.*(J*3%4)),*Dyes[J]);
            Trim(Table,Bundle,V(-15,-2,0),V(15,2,10.+5.*(J*3%4)),Plum);
        }

        static constexpr double Bolts[][2]={{-465,22},{-422,22},{-443.5,59}};
        const Paint* Silks[]={&Coral,&Saffron,&Azure};
        for(int J=0;J<3;++J)
        {
            const V From(-284,Bolts[J][0],LoftZ+Bolts[J][1]),To(-72,Bolts[J][0],LoftZ+Bolts[J][1]);
            // The layers at either end of a bolt are in shade toward its core.
            const Paint& Tone=*Silks[J];
            const double Long=To.X-From.X;
            Spun(Silk,From,FQuat(V::RightVector,.5*Pi),{{5.6,.6,Shade(Tone,.44)},{18.8,0.,Shade(Tone,.76)},{21.,1.7,Tone},
                {21.,Long-1.7,Tone},{18.8,Long,Shade(Tone,.76)},{5.6,Long-.6,Shade(Tone,.44)}},18);
            Kit.Rod(Silk,From-V(7,0,0),To+V(7,0,0),6,Cedar,12);
        }
        for(double X:{-262.,-94.})Trim(Silk,V(X-6.,-489,LoftZ),V(X+6.,-398,LoftZ+9.),Plum);

        static constexpr double Bags[][3]={{-46,13,.06},{0,13,-.05},{46,13,.04},{-24,37,-.06},{24,37,.05},{0,60,.03}};
        for(int J=0;J<UE_ARRAY_COUNT(Bags);++J)
            Sack(Ballast,Heap+V(Bags[J][0],0,Bags[J][1]),V(25,23,14),Bags[J][2]+(J%2?Pi:0.),J%3?Parcel:Linen);

        Trim(Cart,Tray,V(-82,-43,44),V(82,43,52),Cedar);
        for(double E:{-1.,1.})
        {
            Trim(Cart,Tray,V(-84,E*42,50),V(84,E*47,88),Azure);
            Trim(Cart,Tray,V(-86,E*41,86),V(86,E*48.5,92),Linen);
            Trim(Cart,Tray,V(E*79,-42,50),V(E*84,42,88),Azure);
            // Spoked wheels on one axle, and a leg that keeps it level.
            const FFace Wheel(Tray.At(V(0,E*52,44)),.5+E*Pi*.5);
            Ring(Cart,Wheel,V(0,0,0),40,4.5,Cedar,24,6);
            for(int J=0;J<3;++J)Trim(Cart,Wheel,V(-2,-39,-2.6),V(2,39,2.6),Cedar,FQuat(V::ForwardVector,J*Pi/3.));
            Spun(Cart,Wheel.Base,Wheel.Turn*Outward(),{{9.,1.,Shade(Gilt,.7)},{8.4,5.,Gilt},{4.6,7.6,Shade(Gilt,1.1)},{0.,8.4,Gilt}},12);
            Trim(Cart,Tray,V(-76,E*34-4.,0),V(-68,E*34+4.,46),Plum);
        }
        Dowel(Cart,Tray.At(V(0,-54,44)),Tray.At(V(0,54,44)),3.6,Plum,8);
        Trim(Cart,Tray,V(-70,-36,52),V(-14,30,100),Parcel);
        Trim(Cart,Tray,V(-8,-34,52),V(38,8,84),Saffron);
        Trim(Cart,Tray,V(42,-30,52),V(74,34,107),Parcel);
        Letter(Cart,FFace(Tray.At(V(84.4,0,69)),.5),23,14);
        Sack(Cart,Tray.At(V(14,24,64)),V(24,16,14),.7,Linen);

        // One turned outline from the plinth to the cap.
        Spun(Pillar,Box,FQuat::Identity,{{34.,-4.,Shade(Navy,.8)},{34.,8.,Navy},{32.6,11.6,Shade(Navy,1.2)},{29.,13.,Navy},{29.,13.,Shade(Coral,.76)},
            {29.,22.,Coral},{29.,98.,Coral},{29.,105.,Shade(Coral,.8)},{29.,105.,Shade(Navy,.8)},{32.6,106.2,Navy},{33.4,109.4,Navy},{32.2,113.,Shade(Navy,1.2)},
            {32.2,113.,Coral},{28.,118.6,Coral},{18.,124.2,Shade(Coral,1.06)},{0.,127.4,Shade(Coral,1.12)}},24);
        // The plate of the slot follows the drum, and rolls over to close on it all round.
        Drape(Kit.Art(Pillar),{0.,.16,.84,1.},{0.,.06,.35,.65,.94,1.},[&](double U,double W)
        {
            const double Proud=FMath::SmoothStep(0.,.16,FMath::Min(U,1.-U))*FMath::SmoothStep(0.,.06,FMath::Min(W,1.-W));
            return Box+Compass(1.02*(W-.5))*(28.4+2.6*Proud)+Lift(FMath::Lerp(85.4,92.6,U));
        },[](int J,int){return Shade(Plum,.84+.12*J);});
        // The mark is a flat plate, so a block behind it reaches back to the drum.
        Trim(Pillar,Box+V(22,-15.2,47.8),Box+V(28.6,15.2,68.2),Plum);
        Letter(Pillar,FFace(Box+V(29.4,0,58),0.),15,10);

        Dowel(Pole,Heel,Heel+Lift(628),9,Cedar,12);
        for(double Z:{52.,330.})
            Spun(Pole,Heel+Lift(Z),FQuat::Identity,{{8.4,0.,Shade(Gilt,.7)},{11.6,2.2,Gilt},{11.6,17.8,Shade(Gilt,1.04)},{8.4,20.,Shade(Gilt,1.1)}},12);
        Kit.Art(Pole).Globe(Kit.At(Heel+Lift(634)),V(14.),Gilt,14);
        Windsock(Pole,Heel+Lift(598),230,29,9.);
    }

    // One socket for each room. The first four walks lead to them in order. The other
    // three are a second way to the sorting room, the loft and the deck.
    void Sockets()
    {
        constexpr double L=LoftZ,D=DeckZ,Far=1580.;
        // Packing floor, in from the footpath and across to the -Y bay by the house.
        Kit.Chest(V(200,-470,0),Pi*.5);
        Kit.Walk({V(1600,0,0),V(960,0,0),V(480,-60,0),V(200,-334,0)});
        // Sorting room, by the side door below the -Y landing.
        Kit.Chest(V(-765,-385,0),0.);
        Kit.Walk({V(200,-1000,0),V(-180,-615,0),V(HubX,-615,0),V(HubX,-420,0),V(-629,-385,0)});
        // Loft, up the -Y ramp and round the mast.
        Kit.Chest(V(-765,385,L),0.,LoftRear[1]);
        Kit.Walk({V(HubX,-Far,0),V(HubX,-RampFoot,0),V(HubX,-RampHead,L),V(HubX,-600,L),V(HubX,-330,L),
            V(-560,-120,L),V(-629,385,L)});
        // Landing deck, up the +Y ramp, across the loft and up the outside stair.
        Kit.Chest(V(-95,290,D),Pi,DeckFront[1]);
        Kit.Walk({V(HubX,Far,0),V(HubX,RampFoot,0),V(HubX,RampHead,L),V(HubX,600,L),V(HubX,330,L),V(-560,120,L),
            V(-600,-200,L),V(-740,-385,L),V(StairX,-400,L),V(StairX,StairFoot,L),V(StairX,StairHead,D),
            V(StairX,260,D),V(-780,260,D),V(-560,260,D),V(-231,290,D)});

        // Straight through the hall and past the mast.
        Kit.Walk({V(1600,0,0),V(960,0,0),V(-180,0,0),V(HubX,-200,0),V(-629,-385,0)});
        Kit.Walk({V(HubX,Far,0),V(HubX,RampFoot,0),V(HubX,RampHead,L),V(HubX,600,L),V(HubX,400,L),V(-629,385,L)});
        Kit.Walk({V(HubX,-Far,0),V(HubX,-RampFoot,0),V(HubX,-RampHead,L),V(HubX,-600,L),V(HubX,-400,L),
            V(-740,-385,L),V(StairX,-400,L),V(StairX,StairFoot,L),V(StairX,StairHead,D),V(StairX,260,D),
            V(-780,260,D),V(-560,260,D),V(-231,290,D)});
    }

    void Build()
    {
        Grounds();
        SortingRoom();
        FlightLoft();
        Gallery();
        Ramps();
        BackStair();
        Hall();
        Bulwarks();
        Balloon();
        Basket();
        Furnish();
        Sockets();
    }
};
}

void Hangar(FNightLandscape& Site,FVector Origin,double Yaw)
{
    HangarArt::FHangar(Site,Origin,Yaw).Build();
}
}
