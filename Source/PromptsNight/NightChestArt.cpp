#include "NightChestArt.h"
#include "ReefGeometry.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"

namespace ShoalArt
{
namespace ChestArt
{
using Reef::V;
using Reef::FPaint;
using Reef::FReefMesh;

// Seen from above the coffer is a blunt bow with a flat transom. The planks,
// the rim, the tray and the nine flutes of the lid are all cut to this line.
// Its stations crowd into the quarters, so the hull turns evenly.
constexpr double Stern=-36.,Bow=80.5,Beam=48.5,Bluff=3.2,Middle=4.25;
constexpr double Waterline[]={-90.,-58.,-43.,-35.,-29.5,-25.,-21.,-16.5,-10.,10.,16.5,21.,25.,29.5,35.,43.,58.,90.};
constexpr double Keel[]={-90.,-43.,-29.5,-21.,-10.,10.,21.,29.5,43.,90.};
constexpr int Flutes=9;
constexpr double Vein=.045,Sole=51.3,Small=.004;
const V Pin(-38.,0.,51.5),Axle(46.4,0.,28.5),Heel(-28.,0.,0.);

const FPaint Plum(0x2e1c38,.5,.14),Brass(0xe99b38,.29,.6,.13),Gilt(0xffd68a,.21,.5,.27),Coral(0xdd4a3e,.3,.06,.1);
const FPaint Jade(0x2cc09c,.2,.14,.07),Lagoon(0x0b5663,.22,.2,.03),Pearl(0xffeed6,.24,.1,.12),Blush(0xeb9b8c,.28,.1,.07);
const FPaint Rose(0xd23a57,.9,0,.05),Wine(0x74152f,.93),Dusk(0x170d20,.95),Resin(0x9c4a16,.13,.22,.12),Rope(0xf2d09a,.86);

// Additive light. Alpha is the strength at each vertex.
static FPaint Ember(double Heat,uint32 Hue=0xffa42f){return FPaint(Reef::Dye(Hue,float(Heat)));}

struct FCut { V At,Out; };
static FCut Cut(double Angle)
{
    // Continue smoothly past the transom. The outer flutes need a tangent there.
    const V D(cos(Angle),sin(Angle),0.);
    const double Fore=FMath::Abs(D.X),Side=FMath::Abs(D.Y);
    const double Reach=pow(pow(Fore/Bow,Bluff)+pow(Side/Beam,Bluff),-1./Bluff);
    const V Out(FMath::Sign(D.X)*pow(Fore*Reach/Bow,Bluff-1.)/Bow,FMath::Sign(D.Y)*pow(Side*Reach/Beam,Bluff-1.)/Beam,0.);
    return {V(Stern,0.,0.)+D*Reach,Out.GetSafeNormal()};
}

// One edge of a moulding. Out is measured from the waterline.
struct FHem { double Z,Out; };
static V Stitch(const FHem& Edge,double Degrees)
{
    const FCut W=Cut(FMath::DegreesToRadians(Degrees));
    V P=W.At+W.Out*Edge.Out;
    // The transom tapers with the hull, but proud mouldings finish flush
    // so the hinges have a flat back to sit on.
    if(FMath::Abs(Degrees)>89.)P.X-=FMath::Min(Edge.Out,0.);
    return V(P.X,P.Y,Edge.Z);
}

static FPaint Mix(FPaint From,FPaint To,double T)
{
    const float U=float(T);
    return FPaint(FMath::Lerp(From.Color,To.Color,U),FMath::Lerp(From.Rough,To.Rough,U),FMath::Lerp(From.Metal,To.Metal,U));
}

// Fill between two rows of points that run the same way round. They need not
// have as many steps as each other, so each row is as fine as its size asks.
// Rows run from -Y to +Y around the bow. The strip then faces out when High
// is above Low, up when High is inside it and down when High is outside it.
static void Zip(FReefMesh& M,int Low,int LowSteps,int High,int HighSteps)
{
    for(int I=0,J=0;I<LowSteps || J<HighSteps;)
    {
        const bool Upper=I==LowSteps || (J<HighSteps && (J+1)*LowSteps<=(I+1)*HighSteps);
        M.Tri(Low+I,High+J,Upper?High+J+1:Low+I+1);
        ++(Upper?J:I);
    }
}

// One line along a moulding. Lean is how far the surface has rolled there, in
// degrees. It looks straight out at 0, up at 90 and into the well at 180. A
// line that is Tucked, behind the next plank or under a lip, is only cut at the
// keel's stations.
struct FLine { FHem Edge; double Lean; FPaint Paint; bool Tucked=false; };
// Neighbouring strips share their points, so a few lines read as one rolled
// moulding. Start another for a hard edge. The transom is closed square.
static void Mould(FReefMesh& M,TConstArrayView<double> Stations,std::initializer_list<FLine> Lines)
{
    TArray<int,TInlineAllocator<8>> Starts;
    for(const FLine& Line:Lines)
    {
        const TConstArrayView<double> Cuts=Line.Tucked?MakeArrayView(Keel):Stations;
        const int K=M.P.Num();
        const double Roll=FMath::DegreesToRadians(Line.Lean);
        for(double Degrees:Cuts)
        {
            const V Out=Cut(FMath::DegreesToRadians(Degrees)).Out;
            M.Vertex(Stitch(Line.Edge,Degrees),Out*cos(Roll)+V::UpVector*sin(Roll),Line.Paint);
        }
        if(Starts.Num())Zip(M,Starts.Last(),K-Starts.Last()-1,K,Cuts.Num()-1);
        Starts.Add(K);
    }
    Starts.Add(M.P.Num());
    const FLine* Line=Lines.begin();
    // Keep the corners against the sides crisp. Each plank rolls over
    // its own lip at the stern, with a shared tangent at the bend.
    for(int J=1;J<int(Lines.size());++J)
    {
        const int Low=Starts[J-1],High=Starts[J],End=Starts[J+1];
        const int K=M.P.Num();
        M.Quad(M.P[High-1],M.P[Low],M.P[High],M.P[End-1],Line[J-1].Paint);
        for(int I=K+2;I<K+4;++I)
        {
            M.Colors[I]=Line[J].Paint.Color;
            M.UV[I]=M.UV[High];
        }
        if(J>1 && (M.N[K-1]|M.N[K])>.70)
        {
            const V Roll=(M.N[K-1]+M.N[K]).GetSafeNormal();
            for(int I=K-2;I<K+2;++I)M.N[I]=Roll;
        }
    }
}

// One ring of a turned part. Along climbs its axis. Lean rolls the surface
// from straight out at 0 to facing up the axis at 90. Broad stretches the ring
// along the Y of its frame, for a flare that is wider than it is deep.
struct FRing { double Along,Radius,Lean; FPaint Paint; double Broad=1.; int Sides=0; };
// List a ring twice for a hard edge or a change of paint. A radius of zero is
// a tip. From and Sweep are in degrees and leave out a side nobody can see. A
// part with a side left out may also give a ring a number of Sides of its own.
static void Turn(FReefMesh& M,V At,FQuat Frame,int Sides,std::initializer_list<FRing> Rings,double From=0.,double Sweep=360.)
{
    const V Axis=Frame.GetAxisZ();
    const bool Open=Sweep<=359.;
    const FRing* Below=nullptr;
    int Old=0,Had=0;
    for(const FRing& Ring:Rings)
    {
        const int K=M.P.Num(),Count=Open && Ring.Sides?Ring.Sides:Sides;
        const double Roll=FMath::DegreesToRadians(Ring.Lean);
        for(int J=0;J<(Ring.Radius>0.?Count+int(Open):1);++J)
        {
            const double A=FMath::DegreesToRadians(From+Sweep*J/Count);
            const V Spot=Frame.RotateVector(V(cos(A),sin(A)*Ring.Broad,0.));
            const V D=Frame.RotateVector(V(cos(A)*Ring.Broad,sin(A),0.).GetSafeNormal());
            M.Vertex(At+Spot*Ring.Radius+Axis*Ring.Along,(D*cos(Roll)+Axis*sin(Roll)).GetSafeNormal(),Ring.Paint);
        }
        if(Below && (Below->Along!=Ring.Along || Below->Radius!=Ring.Radius))
        {
            const bool Foot=Below->Radius>0.,Head=Ring.Radius>0.;
            if(Open && Foot && Head)Zip(M,Old,Had,K,Count);
            else for(int J=0,Edge=Head?Count:Had;J<Edge;++J)
            {
                const int Next=Open?J+1:(J+1)%Edge;
                if(Foot)M.Tri(Old+J,Head?K+Next:K,Old+Next);
                if(Head)M.Tri(Foot?Old+J:Old,K+J,K+Next);
            }
        }
        Below=&Ring;
        Old=K;
        Had=Count;
    }
}
// A rivet with a low round head, for a plate that faces Out.
static void Rivet(FReefMesh& M,V At,V Out)
{
    Turn(M,At,FQuat::FindBetweenNormals(V::UpVector,Out),6,{{-.1,1.05,12.,Mix(Brass,Plum,.3)},{.7,0.,90.,Gilt}});
}

// A cast plate with eased edges, let into whatever is behind it. Its face is
// lit as if it were a little crowned. The outline is the same on both sides. It
// starts with the two corners at the foot and runs counter-clockwise when Wide
// points right and Tall points up.
static void Plaque(FReefMesh& M,V At,V Wide,V Tall,double Proud,std::initializer_list<FVector2D> Outline,FPaint Edge,FPaint Face)
{
    constexpr double Ease=.7;
    const V Out=Wide^Tall;
    const FVector2D* Corner=Outline.begin();
    const int K=M.P.Num(),Count=int(Outline.size());
    for(int Level=0;Level<3;++Level)
    for(int J=0;J<Count;++J)
    {
        const FVector2D Spot=Corner[J];
        const FVector2D Run=(Spot-Corner[(J+Count-1)%Count]).GetSafeNormal()+(Corner[(J+1)%Count]-Spot).GetSafeNormal();
        const V Side=(Wide*Run.Y-Tall*Run.X).GetSafeNormal();
        const double Inset=Level?Ease:0.;
        const V P=At+Wide*(Spot.X-FMath::Sign(Spot.X)*Inset)+Tall*(Spot.Y-FMath::Sign(Spot.Y)*Inset)+Out*(Level?Proud:0.);
        M.Vertex(P,(Level==2?Out+Side*.34:Side+Out*(Level?1.2:.2)).GetSafeNormal(),Level?Face:Edge);
        if(Level!=1)continue;
        const int Next=(J+1)%Count;
        M.Tri(K+J,K+Count+Next,K+Next);
        M.Tri(K+J,K+Count+J,K+Count+Next);
    }
    // Close the face from its foot up, one pair of corners at a time, so the light
    // on it stays even from side to side.
    const int Flat=K+Count*2;
    for(int J=1;2*J<Count;++J)
    {
        const int Left=(Count+1-J)%Count;
        M.Tri(Flat+Left,Flat+J+1,Flat+J);
        M.Tri(Flat+Left,Flat+Count-J,Flat+J+1);
    }
}

// Three strands laid into a rope. Each step of the path carries them a sixth
// of a turn round it. The path must never run along Away, which points out from
// whatever the rope hangs against. The face that looks back at that is left out.
static void Lay(FReefMesh& M,TConstArrayView<V> Path,V Away,double Gauge)
{
    constexpr int Cross=6;
    const FPaint Groove(0xa97844,.9);
    const int First=M.P.Num(),Last=Path.Num()-1;
    for(int J=0;J<=Last;++J)
    {
        const V Along=(Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal();
        const V Side=(Away^Along).GetSafeNormal(),Over=Along^Side;
        for(int I=0;I<Cross;++I)
        {
            const double A=(I+J+.5)*UE_DOUBLE_TWO_PI/Cross;
            const V D=Side*cos(A)+Over*sin(A);
            M.Vertex(Path[J]+D*(Gauge*(I%2?.88:1.05)),D,I%2?Groove:Rope);
            if(!J || (I+J)%Cross==4)continue;
            // Split along the lie of the strand. The other way pinches it.
            const int K=First+(J-1)*Cross,Next=(I+1)%Cross;
            M.Tri(K+I,K+Cross+I,K+Next);
            M.Tri(K+Next,K+Cross+I,K+Cross+Next);
        }
    }
}

// A course of light between two levels.
static void Course(FReefMesh& M,TConstArrayView<double> Stations,FHem Low,FHem High,FPaint From,FPaint To)
{
    const int K=M.P.Num();
    const double Fall=Low.Out-High.Out;
    for(int J=0;J<Stations.Num();++J)
    {
        const V Out=Cut(FMath::DegreesToRadians(Stations[J])).Out;
        const V Normal=(Out*(High.Z-Low.Z)+V::UpVector*Fall).GetSafeNormal();
        M.Vertex(Stitch(Low,Stations[J]),Normal,From);
        M.Vertex(Stitch(High,Stations[J]),Normal,To);
        if(!J)continue;
        const int A=K+J*2-2;
        M.Tri(A,A+3,A+2);
        M.Tri(A,A+1,A+3);
    }
}
static void Dish(FReefMesh& M,TConstArrayView<double> Stations,FHem Edge,double Depth,FPaint Rim,FPaint Center)
{
    const int K=M.P.Num(),Count=Stations.Num();
    M.Vertex(V(Middle,0.,Depth),V::UpVector,Center);
    for(int J=0;J<Count;++J)
    {
        M.Vertex(Stitch(Edge,Stations[J]),V::UpVector,Rim);
        M.Tri(K,K+1+(J+1)%Count,K+1+J);
    }
}

// Every chest on the island carries M, whose well is a dark blank. Open has
// the same outside and a finished inside.
static void BuildHull(FReefMesh& M,FReefMesh& Open,FReefMesh& Fire)
{
    const FQuat Front=FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector);
    const FQuat Sideways=FQuat::FindBetweenNormals(V::UpVector,V::RightVector);
    const FPaint Plate=Mix(Brass,Gilt,.35);
    // The foot of the hull stands out dark against snow and sand, so it is cut as
    // finely as the rest.
    Mould(M,Waterline,{{{2.5,-10.},-30.,Plum},{{9.,-8.},-8.,Plum,true}});
    Mould(M,Waterline,{{{8.6,-5.2},-30.,Brass},{{11.,-4.8},22.,Gilt},{{12.4,-6.4},72.,Brass,true}});
    // Three lapped strakes, like a skiff. The painted shade sits where the
    // plank above overhangs, so the laps read without any direct sun. Each is
    // lit with the belly of a steamed plank. The upper edge is always behind
    // the next plank. The lower edge of the first is let into the brass. The
    // other two have a round lip that is polished paler and rolls under, back to
    // the plank below. The line where it ends lies in the shade, so that is tucked.
    Mould(M,Waterline,{{{11.2,-6.05},-30.,FPaint(0x17627a,.24,.16,.03)},{{21.2,-4.1},14.,FPaint(0x0a2c45,.3,.16),true}});
    Mould(M,Waterline,{{{20.8,-3.85},-66.,FPaint(0x125f6b,.26,.16,.02),true},{{22.6,-2.62},-14.,FPaint(0x1f8b94,.22,.16,.03)},
        {{30.7,-2.},16.,FPaint(0x0c3f54,.3,.16),true}});
    Mould(M,Waterline,{{{30.3,-1.75},-62.,FPaint(0x177a76,.26,.16,.03),true},{{32.1,-.53},-10.,FPaint(0x27ab9f,.22,.16,.04)},
        {{40.2,-.9},20.,FPaint(0x0e5362,.3,.16),true}});
    // The coral wale stands out past the strakes. It has the same round lip below,
    // and its upper edge is behind the brass.
    Mould(M,Waterline,{{{39.7,-.55},-62.,FPaint(0xa83a31,.34,.06,.07),true},{{41.3,1.05},-12.,Coral},
        {{45.6,.9},30.,FPaint(0xbd3d33,.32,.06,.06),true}});
    // The glow rests just outside this rim. Keep it inside 2.9.
    Mould(M,Waterline,{{{45.2,2.5},-28.,Brass},{{48.4,2.8},14.,Mix(Brass,Gilt,.6)},{{50.,1.4},62.,Gilt}});
    // Binnacle behind the wheel. It stops just below the coral strake. The
    // helm brings a finer bezel to cover its edge from close by.
    Turn(M,V(0,0,Axle.Z),Front,9,{{38.,11.6,4.,Brass},{44.4,11.,20.,Brass},{44.4,11.,90.,Plum},{44.4,0.,90.,Plum}});
    for(int S:{-1,1})
    {
        // Bun feet. The hull hides the side that is left out of each, and the
        // neck tucks in behind the brass. Nobody sees the rings at either end.
        auto Bun=[&](V At,double From,double Sweep)
        {
            Turn(M,At,FQuat::Identity,9,{{0.,5.2,-48.,Brass,1.,4},{1.3,6.55,-27.,Brass},{3.8,6.9,8.,Gilt},{9.,4.4,30.,Gilt,1.,4}},From,Sweep);
        };
        const FCut Quarter=Cut(S*FMath::DegreesToRadians(31.));
        const double Toe=FMath::RadiansToDegrees(FMath::Atan2(Quarter.Out.Y,Quarter.Out.X));
        Bun(Quarter.At-Quarter.Out*10.,Toe-100.,200.);
        Bun(V(-26.,37.*S,0.),S>0?12.:-270.,258.);
        // The middle knuckle of a hinge and the leaf below it, which covers
        // the side of the knuckle that is left out.
        Turn(M,Pin+V(0,26.*S,0),Sideways,8,{{-3.2,2.3,-18.,Gilt},{3.2,2.3,18.,Gilt}},82.,288.);
        Plaque(M,V(-35.,26.*S,42.5),-V::RightVector,V::UpVector,2.7,
               {{-2.4,-7.6},{2.4,-7.6},{4.6,-4.4},{4.6,7.6},{-4.6,7.6},{-4.6,-4.4}},Brass,Plate);
        // A rope becket to lift it by. Both ends run up into a cast clamp. The
        // side curves away under that, so set its root well in.
        Plaque(M,V(-6.,45.2*S,34.),V(-S,0,0),V::UpVector,5.4,
               {{-10.4,-2.8},{10.4,-2.8},{10.9,-1.},{8.4,2.8},{-8.4,2.8},{-10.9,-1.}},Brass,Plate);
        constexpr int Knots=8;
        V Becket[Knots];
        for(int J=0;J<Knots;++J)
        {
            // It stops just inside the clamp, so none of it is laid out of sight.
            const double A=UE_DOUBLE_PI*(1.+FMath::Lerp(.016,.984,J/(Knots-1.)));
            Becket[J]=V(-6.+8.*cos(A),48.9*S,33.+8.*sin(A));
        }
        Lay(M,Becket,V(0,S,0),1.5);
        for(int End:{-1,1})
        {
            Rivet(M,V(-6.+5.4*End,50.6*S,34.1),V(0,S,0));
            Rivet(M,V(-37.7,26.*S,42.2+3.4*End),-V::ForwardVector);
        }
    }

    Open=M;
    // The blank lies inside the hollow of the rim, so a coarser edge will do.
    Dish(M,Keel,{48.4,2.6},48.4,Dusk,Dusk);
    Mould(Open,Waterline,{{{50.,1.4},62.,Gilt},{{50.,-3.6},90.,Brass}});
    Mould(Open,Waterline,{{{50.,-3.6},180.,Plum},{{20.,-6.5},172.,Dusk,true}});
    Dish(Open,Keel,{20.,-6.5},20.,Dusk,Dusk);
    for(int S:{-1,1})
    {
        // The quadrants on the lid turn about the hinge pin, so they always
        // pass through these two fairleads. A cast arm holds each to the side.
        Plaque(Open,V(-7.6,39.*S,47.2),V(S,0,0),V(0,S,0),2.2,{{-2.2,-5.},{2.2,-5.},{3.8,7.},{-3.8,7.}},Brass,Plate);
        Turn(Open,V(-7.6,34.*S,0.),FQuat::Identity,10,{{48.1,2.4,-8.,Brass},{56.2,1.8,-10.,Gilt},{57.9,2.55,20.,Gilt},{58.6,0.,90.,Brass}});
    }

    // Lantern light through the seam, washing down over the gunwale.
    Course(Fire,Waterline,{45.,3.1},{48.6,3.1},Ember(0.),Ember(.42));
    Course(Fire,Waterline,{48.6,3.1},{50.3,1.6},Ember(.42),Ember(.9));
    Course(Fire,Waterline,{50.1,.5},{51.4,.5},Ember(1.),Ember(1.));
    // A halo over the jewel. It is round, so the wheel can turn beneath it.
    const int K=Fire.P.Num();
    constexpr int Points=10;
    Fire.Vertex(V(50.9,0,Axle.Z),V::ForwardVector,Ember(.85,0xffbf55));
    for(int J=0;J<Points;++J)
    {
        const double A=J*UE_DOUBLE_TWO_PI/Points;
        Fire.Vertex(V(50.9,8.5*cos(A),Axle.Z+8.5*sin(A)),V::ForwardVector,Ember(0.));
        Fire.Tri(K,K+1+(J+1)%Points,K+1+J);
    }
}

// Half a scallop, hinged at its umbo. U runs from there to the lip and F
// across one flute. One section makes both the jade back and pearl lining.
struct FShell { double Hub,Lip,Rise,Crest,Inset,Lobe; };
constexpr FShell Carapace{64.,55.,10.5,2.2,1.4,3.6},Lining{61.,51.6,10.2,1.6,-2.2,0.};
static FCut Lip(int Flute,double F){return Cut(UE_DOUBLE_PI*((Flute+F)/Flutes-.5));}
static V Scallop(const FShell& S,double U,int Flute,double F)
{
    const double Wave=sin(UE_DOUBLE_PI*F);
    const FCut W=Lip(Flute,F);
    const V Edge=W.At+W.Out*(S.Inset+S.Lobe*Wave);
    // The factor scales the skewed arch to a height of one.
    const double Arch=3.443*pow(U,.8)*(1.-U)*(S.Rise+S.Crest*Wave);
    return V(FMath::Lerp(Stern,Edge.X,U),Edge.Y*U,FMath::Lerp(S.Hub,S.Lip,U)+Arch);
}
static V Across(const FShell& S,double U,int Flute,double F)
{
    return Scallop(S,U,Flute,F+Small)-Scallop(S,U,Flute,F-Small);
}
static V Relief(const FShell& S,double U,int Flute,double F)
{
    return ((Scallop(S,U+Small,Flute,F)-Scallop(S,U-Small,Flute,F))^Across(S,U,Flute,F)).GetSafeNormal();
}
// Leave a slot for the brass between neighbours, but none at the transom. A
// flute bends most along its crest, so the cuts draw together there.
static double Station(int Flute,int J,int Cuts)
{
    const double T=double(J)/Cuts;
    return FMath::Lerp(Flute?Vein:0.,Flute<Flutes-1?1.-Vein:1.,T+.055*sin(UE_DOUBLE_TWO_PI*T));
}
// A row across each flute. The flutes widen towards the lip, so give the outer
// rows more cuts.
struct FRow { double U; int Cuts; };
static void Fan(FReefMesh& M,const FShell& S,int Flute,TConstArrayView<FRow> Rows,FPaint Edge,FPaint Crown,bool Inside)
{
    int Old=0,Had=0;
    for(const FRow& Row:Rows)
    {
        const int K=M.P.Num();
        for(int J=0;J<=Row.Cuts;++J)
        {
            const double F=Station(Flute,J,Row.Cuts);
            M.Vertex(Scallop(S,Row.U,Flute,F),Relief(S,Row.U,Flute,F)*(Inside?-1.:1.),Mix(Edge,Crown,sin(UE_DOUBLE_PI*F)));
        }
        if(Had && Inside)Zip(M,Old,Had,K,Row.Cuts);
        else if(Had)Zip(M,K,Row.Cuts,Old,Had);
        Old=K;
        Had=Row.Cuts;
    }
}
// Cloisonne wire in the valley between this flute and the next. It lies flat
// and takes the light as a half-round.
static void Wire(FReefMesh& M,const FShell& S,int Flute,TConstArrayView<FRow> Rows,FPaint Paint,bool Inside)
{
    for(int Row=0;Row<Rows.Num();++Row)
    {
        const double U=Rows[Row].U;
        const V A=Scallop(S,U,Flute,1.-Vein),B=Scallop(S,U,Flute+1,Vein);
        const V Up=(Relief(S,U,Flute,1.-Vein)+Relief(S,U,Flute+1,Vein)).GetSafeNormal()*(Inside?-1.:1.);
        const V Side=(B-A).GetSafeNormal()*.7;
        const int K=M.P.Num();
        M.Vertex(A,(Up-Side).GetSafeNormal(),Paint);
        M.Vertex(B,(Up+Side).GetSafeNormal(),Paint);
        if(Row && Inside)Zip(M,K-2,1,K,1);
        else if(Row)Zip(M,K,1,K-2,1);
    }
}
// A feathered glow resting just above the wire, brightest at the lip.
static void Leak(FReefMesh& Fire,const FShell& S,int Flute,TConstArrayView<FRow> Rows)
{
    constexpr double Spill=Vein*2.6;
    const int K=Fire.P.Num();
    for(int Row=0;Row<Rows.Num();++Row)
    {
        const double U=Rows[Row].U;
        const V Mid=(Scallop(S,U,Flute,1.-Vein)+Scallop(S,U,Flute+1,Vein))*.5;
        Fire.Vertex(Scallop(S,U,Flute,1.-Spill)+V(0,0,.55),V::UpVector,Ember(0.));
        Fire.Vertex(Mid+V(0,0,.75),V::UpVector,Ember(.45+.55*U,0xffbf55));
        Fire.Vertex(Scallop(S,U,Flute+1,Spill)+V(0,0,.55),V::UpVector,Ember(0.));
        if(!Row)continue;
        for(int Half:{0,1})
        {
            const int A=K+Row*3-3+Half;
            Fire.Tri(A,A+4,A+3);
            Fire.Tri(A,A+1,A+4);
        }
    }
}

// M is the lid of a shut chest, blank underneath. Open is the same lid lined
// with pearl.
static void BuildLid(FReefMesh& M,FReefMesh& Open,FReefMesh& Fire)
{
    constexpr int Brink=6,Round=Flutes*(Brink+1)-1;
    // The arch of the back is the outline of the chest. Its rows stand where each
    // bends it by much the same, and the first lies under the rim of the sun.
    constexpr FRow Rows[]={{.185,2},{.285,3},{.4,4},{.525,5},{.665,6},{.825,6},{1.,Brink}},Folds[]={{.16,2},{.4,4},{.68,4},{1.,4}};
    // The light over the wires keeps to rows of its own. The shell comes up to
    // within a few millimetres of it, and never through it.
    constexpr FRow Vents[]={{.15,2},{.34,4},{.52,6},{.75,6},{1.,Brink}};
    const FQuat Sideways=FQuat::FindBetweenNormals(V::UpVector,V::RightVector);
    for(int Flute=0;Flute<Flutes;++Flute)Fan(M,Carapace,Flute,Rows,Lagoon,Jade,false);
    for(int Flute=0;Flute<Flutes-1;++Flute)
    {
        Wire(M,Carapace,Flute,Rows,Brass,false);
        Leak(Fire,Carapace,Flute,Vents);
    }
    // One line of points all the way round the scalloped lip, along its brow
    // or its sole.
    auto Brim=[&](FReefMesh& Into,bool Brow,double Lean,FPaint Paint)
    {
        const int K=Into.P.Num();
        const double Roll=FMath::DegreesToRadians(Lean);
        for(int Flute=0;Flute<Flutes;++Flute)
        for(int J=0;J<=Brink;++J)
        {
            const double F=Station(Flute,J,Brink);
            V At=Scallop(Carapace,1.,Flute,F);
            if(!Brow)At.Z=Sole;
            const V Face=(Across(Carapace,1.,Flute,F)^V::UpVector).GetSafeNormal();
            Into.Vertex(At,Face*cos(Roll)+V::UpVector*sin(Roll),Paint);
        }
        return K;
    };
    // The gilded lip rolls over from its sole to the jade.
    const int Hem=Brim(M,false,-32.,Brass),Ridge=Brim(M,true,40.,Gilt);
    Zip(M,Hem,Round,Ridge,Round);

    // A brass sun covers the point where the flutes meet, on both faces. Its
    // rim turns down into the shell, so it sits there like a cast boss. The foot
    // is buried in the shell, so it only needs a point in each valley.
    constexpr int Rays=Flutes*2;
    auto Umbo=[&](FReefMesh& Into,const FShell& S,double U,double Lift,double Height,bool Inside)
    {
        const double Face=Inside?-1.:1.,Sunk=Inside?-1.4:-.9;
        const V Hub(Stern,0.,Height);
        const int K=Into.P.Num();
        Into.Vertex(Hub,V::UpVector*Face,Gilt);
        for(bool Foot:{false,true})
        for(int J=0;J<=Rays;J+=Foot?2:1)
        {
            const int Flute=FMath::Min(J/2,Flutes-1);
            const double F=J*.5-Flute;
            V At=Scallop(S,U+(Foot?.005:-.015),Flute,F);
            At.Z=Scallop(S,U,Flute,F).Z+Face*(Foot?Sunk:Lift);
            const V Away=(At-Hub).GetSafeNormal2D();
            Into.Vertex(At,(V::UpVector*(Foot?.5*Face:Face)+Away*(Foot?1.:.35)).GetSafeNormal(),J%2?Mix(Brass,Gilt,.55):Brass);
        }
        for(int J=1;J<=Rays;++J)
        {
            if(Inside)Into.Tri(K,K+J,K+J+1);
            else Into.Tri(K,K+J+1,K+J);
        }
        if(Inside)Zip(Into,K+1,Rays,K+Rays+2,Flutes);
        else Zip(Into,K+Rays+2,Flutes,K+1,Rays);
        return K;
    };
    // A low dome is cast on the plate of a sun: how far out each ring lies, as a
    // share of the way to every other point of the rim, how high it is, as a share
    // of Tall, and its lean. Tall is negative on the inside, where the dome hangs
    // down. The foot rests on the plate in the valleys. Outside, the plate rises
    // over it between them. Inside, the plate draws back there, so the foot is
    // Sunk far enough to meet it all the way round.
    struct FDome { double Share,Rise,Lean; FPaint Paint; };
    const FDome Dome[]={{.46,0.,10.,Mix(Brass,Plum,.35)},{.41,.7,38.,Mix(Brass,Gilt,.35)},{.25,.92,70.,Gilt}};
    auto Boss=[&](FReefMesh& Into,int Plate,double Tall,double Sunk)
    {
        const V Hub=Into.P[Plate];
        const int K=Into.P.Num();
        int Old=K;
        for(const FDome& Ring:Dome)
        {
            const int Next=Into.P.Num();
            const double Roll=FMath::DegreesToRadians(Ring.Lean);
            for(int J=0;J<=Flutes;++J)
            {
                const V Away=Into.P[Plate+1+J*2]-Hub;
                V At=Hub+Away*Ring.Share;
                At.Z=Next>K?Hub.Z+Ring.Rise*Tall:At.Z-FMath::Sign(Tall)*Sunk;
                Into.Vertex(At,Away.GetSafeNormal2D()*cos(Roll)+V::UpVector*(FMath::Sign(Tall)*sin(Roll)),Ring.Paint);
            }
            if(Next>K && Tall>0.)Zip(Into,Old,Flutes,Next,Flutes);
            else if(Next>K)Zip(Into,Next,Flutes,Old,Flutes);
            Old=Next;
        }
        const int Top=Into.P.Num();
        Into.Vertex(Hub+V(0,0,Tall),V::UpVector*FMath::Sign(Tall),Gilt);
        for(int J=Old;J<Old+Flutes;++J)
        {
            if(Tall>0.)Into.Tri(Top,J+1,J);
            else Into.Tri(Top,J,J+1);
        }
        return K;
    };
    // Keep this dome below the crests of the flutes. Then the lid is no taller for
    // it, and takes no more room behind the chest as it opens.
    const int Sun=Umbo(M,Carapace,.21,.5,71.4,false),Knob=Boss(M,Sun,1.4,0.);
    // It is cut off flat at the stern. Its back stands on the edge of the plate,
    // and goes over from +Y to -Y as the gable does.
    const int Flat=M.P.Num();
    for(int J:{Knob+Flutes,Sun,Knob,Knob+Flutes*2+1,Knob+Flutes*3+2,Knob+Flutes*3+3,Knob+Flutes*2+2,Knob+Flutes+1})
        M.Vertex(M.P[J],-V::ForwardVector,Brass);
    Zip(M,Flat,2,Flat+3,4);
    // Close the flat back under the arch, working from +Y to -Y. It rises to
    // meet the back edge of the sun.
    TArray<V,TInlineAllocator<15>> Gable;
    for(int J=UE_ARRAY_COUNT(Rows)-1;J>0;--J)Gable.Add(Scallop(Carapace,Rows[J].U,Flutes-1,1.));
    for(int J:{Sun+Rays+1,Sun,Sun+1})Gable.Add(M.P[J]);
    for(int J=1;J<UE_ARRAY_COUNT(Rows);++J)Gable.Add(Scallop(Carapace,Rows[J].U,0,0.));
    const FPaint Slate(0x0c3f54,.34,.14);
    const int Back=M.P.Num();
    for(double Y:{Gable[0].Y,Gable.Last().Y})M.Vertex(V(Stern,Y,Sole),-V::ForwardVector,Slate);
    for(const V& P:Gable)M.Vertex(V(Stern,P.Y,P.Z),-V::ForwardVector,Slate);
    Zip(M,Back,1,Back+2,Gable.Num()-1);

    // The hasp laps over the lip, hangs in front of the top handle of the
    // wheel and ends in a rolled thumb-piece. X and Z follow its face. Six lines
    // take it out of the shell and over the lip, and seven more shape the
    // thumb-piece, so both bend evenly and have a round outline. The long Drop
    // between them is straight.
    struct FStrap { double X,Z,Half,Lean; FPaint Paint; };
    constexpr int Drop=5;
    const FPaint Warm=Mix(Brass,Gilt,.4);
    const FStrap Strap[]={
        {44.35,57.85,.7,85.,Brass},{45.15,57.78,2.2,81.,Brass},{46.6,57.45,3.1,72.,Warm},
        {48.3,56.7,3.35,57.,Gilt},{49.5,55.6,3.4,35.,Gilt},{50.1,54.1,3.35,8.,Gilt},
        {49.9,43.2,2.85,1.,Brass},{50.08,41.2,3.3,9.,Warm},{50.4,39.8,4.25,9.,Gilt},{50.5,38.9,4.65,-2.,Gilt},
        {50.32,37.9,4.5,-21.,Gilt},{49.9,37.25,3.75,-49.,Gilt},{49.2,36.95,2.4,-76.,Gilt}};
    const int Tongue=M.P.Num();
    for(const FStrap& Cross:Strap)
    {
        const int K=M.P.Num();
        const double Roll=FMath::DegreesToRadians(Cross.Lean);
        const V Face(cos(Roll),0.,sin(Roll));
        for(double Side:{-1.,-.72,.72,1.})
        {
            const bool Edge=FMath::Abs(Side)>.9;
            const V At=V(Cross.X,Side*Cross.Half,Cross.Z)-Face*(Edge?1.1:0.);
            M.Vertex(At,(Face*(Edge?.4:1.)+V::RightVector*(Edge?Side:Side*.55)).GetSafeNormal(),Edge?Mix(Cross.Paint,Brass,.7):Cross.Paint);
        }
        if(K>Tongue)Zip(M,K,3,K-4,3);
    }
    // One rivet holds it to the shell.
    Rivet(M,V(45.9,0.,57.6),V(.222,0.,.975));
    for(int S:{-1,1})
    {
        // The outer knuckles of a hinge are one tube through the middle one
        // on the hull, and the pin ends in a round head on either side. The leaf
        // stands on the gable above it.
        Turn(M,Pin+V(0,26.*S,0),Sideways,8,{{-9.,0.,-90.,Gilt},{-8.,2.05,-22.,Brass},{8.,2.05,22.,Brass},{9.,0.,90.,Gilt}});
        Plaque(M,V(-35.6,26.*S,58.),-V::RightVector,V::UpVector,2.1,
               {{-7.2,-6.2},{7.2,-6.2},{7.2,2.4},{4.,6.2},{-4.,6.2},{-7.2,2.4}},Brass,Mix(Brass,Gilt,.35));
        for(int End:{-1,1})Rivet(M,V(-37.7,26.*S+4.4*End,57.),-V::ForwardVector);
    }

    Open=M;
    // Shut, the sole only shows its gilded edge past the gunwale. It lies a little
    // up inside the lip, which keeps the outline, so every other point will do.
    const int Sill=M.P.Num();
    for(int Flute=0;Flute<Flutes;++Flute)
    for(int J=0;J<=Brink;J+=2)
    {
        V At=Scallop(Carapace,1.,Flute,Station(Flute,J,Brink));
        At.Z=Sole+.3;
        M.Vertex(At,V::DownVector,Gilt);
    }
    const int Dark=M.P.Num();
    M.Vertex(V(Middle,0,Sole),V::DownVector,Dusk);
    for(int J=Sill;J<Dark;++J)M.Tri(Dark,J,J+1<Dark?J+1:Sill);
    // The free end of the hasp swings up into view with the lid, so close its
    // back from edge to edge. The last step goes round the tip to meet the face.
    const int Lapped=Open.P.Num();
    for(int J=Drop;J<=UE_ARRAY_COUNT(Strap);++J)
    {
        const int K=Open.P.Num();
        const bool Tip=J==UE_ARRAY_COUNT(Strap);
        for(int Side:{Tip?-3:0,Tip?-2:3})Open.Vertex(Open.P[Tongue+J*4+Side],-V::ForwardVector,Brass);
        if(K>Lapped)Zip(Open,K-2,1,K,1);
    }
    // Standing open, the sole is a scalloped gold frame around the lining.
    const int Outer=Brim(Open,false,-58.,Gilt),Inner=Open.P.Num();
    for(int Flute=0;Flute<Flutes;++Flute)
    for(int J=0;J<3;++J)
    {
        const FCut W=Lip(Flute,Station(Flute,J,2));
        Open.Vertex(W.At-W.Out*3.+V(0,0,Sole),(V::DownVector-W.Out*.6).GetSafeNormal(),Brass);
    }
    for(int Flute=0;Flute<Flutes;++Flute)
    {
        Zip(Open,Inner+Flute*3,2,Outer+Flute*(Brink+1),Brink);
        Fan(Open,Lining,Flute,Folds,Blush,Pearl,true);
        if(!Flute)continue;
        Zip(Open,Inner+Flute*3-1,1,Outer+Flute*(Brink+1)-1,1);
        Wire(Open,Lining,Flute-1,Folds,Gilt,true);
    }
    Boss(Open,Umbo(Open,Lining,.2,1.,64.8,true),-2.2,.75);
    // Sextant quadrants, cut from flat bar. A boss holds the upper end to the
    // lining. The lower end is still inside its fairlead when the lid reaches
    // the stop.
    for(int S:{-1,1})
    {
        constexpr int Steps=9;
        const V Centre=Pin+V(0,34.*S,0);
        auto Ray=[](int J)
        {
            const double A=FMath::DegreesToRadians(FMath::Lerp(-76.,19.,double(J)/Steps));
            return V(cos(A),0.,sin(A));
        };
        const int K=Open.P.Num();
        for(int J=0;J<=Steps;++J)
        for(int I=0;I<4;++I)
        {
            // The first and the last corner lie on the outer edge.
            const double Fore=I%3?-1.:1.,Side=I<2?1.:-1.;
            const V Out=Ray(J);
            Open.Vertex(Centre+Out*(31.+1.2*Fore)+V(0,.6*Side,0),(Out*(.6*Fore)+V(0,Side,0)).GetSafeNormal(),I%3?Mix(Brass,Gilt,.4):Gilt);
            if(!J)continue;
            const int Old=K+J*4-4,Next=(I+1)%4;
            Open.Tri(Old+I,Old+4+I,Old+Next);
            Open.Tri(Old+Next,Old+4+I,Old+4+Next);
        }
        // The bar ends in a valley between two flutes, so sink the rim well in.
        Turn(Open,Centre+Ray(Steps)*31.,FQuat::FindBetweenNormals(V::UpVector,V(-.294,-.366*S,-.883)),10,{{-.7,3.6,8.,Brass},{1.9,0.,90.,Gilt}});
    }
    for(FReefMesh* Part:{&M,&Open,&Fire})
        for(V& P:Part->P)P-=Pin;
}

// Eight turned handles on a cast wheel. Alternate metals show the spin. It is
// only drawn from close by, so the finest work on the chest goes here. It runs
// just in front of the binnacle, so the spokes and the rim have no back.
static void BuildHelm(FReefMesh& M)
{
    const FQuat Front=FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector);
    const FPaint Shade=Mix(Brass,Plum,.28),Shine=Mix(Brass,Gilt,.6),Line=Mix(Brass,Plum,.45);
    for(int J=0;J<8;++J)
    {
        // A spoke is slim at the waist and flares into the hub and the rim. It
        // leans its light towards theirs there, so all of it looks poured in
        // one piece. Both ends stay inside the metal they run into.
        const FPaint Grip=J%2?Coral:Gilt;
        const FQuat Spoke(V::ForwardVector,J*UE_DOUBLE_PI*.25);
        Turn(M,V::ZeroVector,Spoke,4,{{4.,1.25,60.,Mix(Grip,Plum,.55),1.5},{5.9,.84,0.,Mix(Grip,Brass,.15)},
            {8.3,1.1,-55.,Shade,1.75}},-120.,240.);
        // Outside, a brass socket holds a grip that swells to the palm. The two
        // parts meet at the bottom of a narrow, turned groove.
        Turn(M,V::ZeroVector,Spoke,6,{{9.,.95,24.,Shade,1.65},{10.4,1.04,6.,Shine},{10.8,.79,37.,Line},
            {10.8,.79,-39.,Grip},{11.2,1.1,-31.,Grip},{12.3,1.3,-2.,Grip},
            {13.75,1.04,40.,Grip},{14.4,0.,90.,Grip}},-120.,240.);
    }
    // Hands have polished the rim on both sides of a fine chased line. The line
    // is flush with the metal beside it and only takes the light like a hollow.
    // Each flank is one slope, lit as if it were rolled over.
    Turn(M,V::ZeroVector,Front,24,{{-.7,10.,-10.,Shade},{1.3,9.16,64.,Shine},{1.3,9.16,118.,Line},
        {1.3,8.04,62.,Line},{1.3,8.04,116.,Shine},{-.7,7.2,190.,Shade}});

    // The hub holds a domed amber jewel in a rolled collar. The halo hangs
    // just in front, so the jewel must not reach 4.5. The barrel only shows
    // between the spokes, so that is where its corners are.
    const FPaint Deep(0x6e2e0e,.13,.22,.07),Core(0xc76a22,.13,.2,.16);
    Turn(M,V::ZeroVector,Front,8,{{-1.6,4.6,-4.,Plum},{1.5,4.5,10.,Plum}},22.5);
    Turn(M,V::ZeroVector,Front,18,{{1.3,4.7,5.,Brass},{2.3,4.35,45.,Gilt},{2.5,3.6,95.,Gilt},{2.1,3.1,140.,Brass}});
    Turn(M,V::ZeroVector,Front,18,{{2.05,3.2,12.,Deep},{3.1,2.72,44.,Resin},{3.85,1.5,70.,Core},{4.1,0.,90.,Core}});
    // A fine bezel over the plain edge of the binnacle. Being round, it can
    // turn with the wheel and never show it. Its back is inside the planks.
    Turn(M,V::ZeroVector,Front,24,{{-8.4,11.9,0.,Brass},{-2.,11.4,26.,Gilt},{-1.7,10.2,112.,Brass}});
}

// The cradle that held the prize. Its hollow stays in view, so an opened
// chest reads as spent from across a room.
static void BuildTray(FReefMesh& M,FReefMesh& Fire)
{
    // The same line as the hull, drawn in and carried on along the transom.
    constexpr int Bowed=UE_ARRAY_COUNT(Waterline),Aft=6,Count=Bowed+Aft;
    // Lean is as for a moulding. Every other point is a crease in the velvet.
    struct FLevel { double Z,Scale,Lean; FPaint Ridge,Crease; double Tuck=0.; };
    auto Upholster=[&](std::initializer_list<FLevel> Levels)
    {
        const V Fit(.76,.62,1.);
        const int First=M.P.Num();
        for(const FLevel& Level:Levels)
        {
            const int K=M.P.Num(),Old=K-Count;
            const double Roll=FMath::DegreesToRadians(Level.Lean);
            for(int J=0;J<Count;++J)
            {
                FCut W{V(Stern,Beam*(1.-2.*(J-Bowed+1)/(Aft+1.)),0.),-V::ForwardVector};
                if(J<Bowed)W=Cut(FMath::DegreesToRadians(Waterline[J]));
                // Share the corner between the side and the transom.
                if(J==0 || J==Bowed-1)W.Out-=V::ForwardVector;
                const V Out=(W.Out/Fit).GetSafeNormal();
                const V At=(W.At-V(Middle,0,0))*Fit*Level.Scale;
                M.Vertex(V(At.X,At.Y,Level.Z-(J%2?Level.Tuck:0.)),Out*cos(Roll)+V::UpVector*sin(Roll),J%2?Level.Crease:Level.Ridge);
            }
            if(K==First)continue;
            Zip(M,Old,Count-1,K,Count-1);
            M.Tri(K-1,M.P.Num()-1,K);
            M.Tri(K-1,K,Old);
        }
        return M.P.Num()-Count;
    };
    Upholster({{-4.,1.,-6.,Brass,Brass},{.6,1.,12.,Mix(Brass,Gilt,.6),Mix(Brass,Gilt,.6)},{1.6,.965,82.,Gilt,Gilt},{.8,.93,150.,Brass,Brass}});
    const FPaint Plush=Mix(Wine,Rose,.6),Shade=Mix(Wine,Dusk,.45);
    const int Hollow=Upholster({{.2,.945,28.,Wine,Shade},{2.7,.88,46.,Plush,Mix(Wine,Rose,.15),.3},{3.95,.74,92.,Rose,Plush,.45},
        {3.1,.6,120.,Plush,Mix(Wine,Rose,.15),.35},{.4,.5,144.,Wine,Shade},{-1.9,.42,126.,Dusk,Dusk}});
    const int Bed=M.P.Num();
    M.Vertex(V(0,0,-2.4),V::UpVector,Dusk);
    for(int J=0;J<Count;++J)M.Tri(Bed,Hollow+(J+1)%Count,Hollow+J);
    // A turned pedestal. It is long enough for the whole foot to stay under
    // the floor of the well once the cradle tips forward.
    Turn(M,V::ZeroVector,FQuat::Identity,10,{{-35.,5.,2.,Brass},{-14.,3.6,2.,Mix(Brass,Gilt,.4)},{-6.5,4.6,-36.,Gilt},{-4.,8.,-62.,Brass}});

    for(int J=0;J<8;++J)
    {
        const double A=(J+.5)*UE_DOUBLE_PI*.25;
        const V Out(cos(A),sin(A),0),Wide(-sin(A),cos(A),0);
        const V Foot=Out*V(15,17,0)+V(0,0,2),Tip=Out*V(25,29,0)+V(0,0,62.+9.*sin(J*2.4));
        const int K=Fire.P.Num();
        for(int Side:{-1,0,1})Fire.Vertex(Foot+Wide*(4.*Side),Out,Ember(Side?0.:.34));
        for(int Side:{-1,0,1})Fire.Vertex(Tip+Wide*(8.*Side),Out,Ember(0.));
        for(int Half:{0,1})
        {
            Fire.Tri(K+Half,K+Half+4,K+Half+3);
            Fire.Tri(K+Half,K+Half+1,K+Half+4);
        }
    }
    const int Cone=Fire.P.Num();
    Fire.Lathe(V(0,0,-1),0.,42.,8.,20.,Ember(.3),10);
    for(int J=Cone+1;J<Fire.P.Num();J+=2)Fire.Colors[J].A=0.f;
}

// Four-point sparks on a widening spiral. Moving and scaling the component
// is enough to send them up, with no geometry to update.
static void BuildMotes(FReefMesh& M)
{
    for(int J=0;J<10;++J)
    {
        const double A=J*2.39996,Lift=FMath::Frac(J*.618034+.2),Size=2.6+1.3*sin(J*1.7);
        const V At=V(cos(A),sin(A),0)*(9.+19.*Lift)+V(0,0,6.+60.*Lift);
        for(V Flat:{V::ForwardVector,V::RightVector})
        {
            const int K=M.P.Num();
            const V Arms[]={V(0,0,1.6),Flat,V(0,0,-1.6),-Flat};
            M.Vertex(At,V::UpVector,Ember(1.,J%3?0xffc452:0xfff3c8));
            for(int I=0;I<4;++I)
            {
                M.Vertex(At+Arms[I]*Size,V::UpVector,Ember(0.));
                M.Tri(K,K+1+(I+1)%4,K+1+I);
            }
        }
    }
}

// Triangles, counted by hand. Shut: hull 857, lid 1069, helm 806 and 240 of
// lantern light, so 2972, or 2166 from too far off to see the helm. Open, once
// the light is gone: hull 1041, lid 1637, helm 806 and tray 468, so 3952.
struct FKit
{
    FReefMesh Hull,Seam,Lid,Veins,Helm,Tray,Rays,Motes;
    // The same two shells with their insides, for a chest that is opened.
    FReefMesh OpenHull,OpenLid;
    static void Sunburst(FReefMesh& Mesh)
    {
        // Follow the shading already sculpted into the scallop. The gold
        // enamel has honey shadows, cream edges and a satin highlight.
        for(int I=0;I<Mesh.Colors.Num();++I)
        {
            auto& Tone=Mesh.Colors[I];
            const float Sea=FMath::Max(Tone.G,Tone.B)-Tone.R;
            if(Sea<.026f)continue;
            const float Value=FMath::Clamp(Tone.G*1.36f+Tone.B*.31f,0.f,1.f);
            const auto Gem=Value<.57f?
                FMath::Lerp(Reef::Dye(0x972f06),Reef::Dye(0xffb418),Value/.57f):
                FMath::Lerp(Reef::Dye(0xffb418),Reef::Dye(0xffefa0),(Value-.57f)/.43f);
            Tone=Gem.CopyWithNewOpacity(.047f+.089f*Value);
            Mesh.UV[I]=FVector2D(.245,.57);
        }
    }

    explicit FKit(bool Gold=false)
    {
        BuildHull(Hull,OpenHull,Seam);
        BuildLid(Lid,OpenLid,Veins);
        BuildHelm(Helm);
        BuildTray(Tray,Rays);
        BuildMotes(Motes);
        if(Gold)
        {
            for(auto* Shell:{&Hull,&Lid,&OpenHull,&OpenLid,&Helm})Sunburst(*Shell);
            for(auto* Glow:{&Seam,&Veins,&Rays,&Motes})for(auto& Light:Glow->Colors)
                Light=Reef::Dye(0xffe475,Light.A);
        }
    }
};
// Two cached finishes. Only build a shell when the player first sees one.
static const FKit& Carved(bool Gold)
{
    if(Gold)
    {
        static const FKit Fluted(true);
        return Fluted;
    }
    static const FKit Kit;
    return Kit;
}

// Step response of a damped spring. It first peaks Over past the target
// after Peak seconds, and has a closed form at any other time.
static double Swing(double T,double Peak,double Over)
{
    if(T<=0.)return 0.;
    const double Rate=UE_DOUBLE_PI/Peak,Damp=-log(Over)/Peak;
    return 1.-exp(-Damp*T)*(cos(Rate*T)+Damp/Rate*sin(Rate*T));
}

struct FBeat
{
    FTransform Hull,Lid,Helm,Tray,Motes;
    double Amber=0.,Flare=0.;
};
// T is zero while shut. The wheel whirls as the hull crouches, the lid
// springs up its quadrants and the chest rocks on its heels when they stop.
static FBeat Perform(double T,double Clock)
{
    constexpr double Release=.1;
    const double Breath=.5+.5*sin(1.9*Clock);
    // Every few seconds something inside gives the lid two small knocks.
    const double Stir=FMath::Frac(Clock/6.7)*(6.7/.62);
    const double Knock=Stir<1.?FMath::Abs(sin(UE_DOUBLE_TWO_PI*Stir))*(1.-Stir)*(1.-FMath::SmoothStep(0.,.06,T)):0.;
    const double After=T-Release;
    const double Crouch=After<0.?FMath::Square(sin(.5*UE_DOUBLE_PI*T/Release)):exp(-9.*After)*cos(21.*After);
    const double Tall=1.-.055*Crouch,Broad=1./sqrt(Tall);
    const double Kick=After-.2;
    const double Rock=Kick>0. && Kick<.6?1.8*exp(-5.5*Kick)*FMath::Abs(sin(5.*UE_DOUBLE_PI*Kick)):0.;

    const V Stretch(Broad,Broad,Tall);
    const FQuat Lean(V::RightVector,-FMath::DegreesToRadians(Rock));
    auto Seat=[&](V P){return Heel+Lean.RotateVector(P*Stretch-Heel);};
    auto Pitch=[&](double Degrees){return Lean*FQuat(V::RightVector,-FMath::DegreesToRadians(Degrees));};
    auto Slow=[](double X){return 1.-pow(1.-FMath::Clamp(X,0.,1.),3.);};

    FBeat Beat;
    Beat.Hull=FTransform(Lean,Seat(V::ZeroVector),Stretch);
    Beat.Lid=FTransform(Pitch(1.3*Knock+84.*Swing(After,.32,.05)),Seat(Pin));
    // Stop half a handle round, so the gap is under the hasp.
    const double Whirl=UE_DOUBLE_TWO_PI*1.3125*Slow(T/.36)+.12*Knock;
    Beat.Helm=FTransform(Lean*FQuat(V::ForwardVector,Whirl),Seat(Axle));
    const double Lift=Swing(T-.2,.36,.1);
    Beat.Tray=FTransform(Pitch(-17.*Lift),Seat(V(Middle,0,FMath::Lerp(33.,51.,Lift))));
    const double Age=FMath::Max(0.,T-.12),Drift=Slow(Age/1.2);
    Beat.Motes=FTransform(FQuat(V::UpVector,4.2*Drift),V(Middle,0,46.+9.*Drift+4.*Age),
                          V(.25+.75*Drift,.25+.75*Drift,.2+.8*Drift));
    Beat.Amber=(1.45+.5*Breath+.9*Knock)*(1.+1.4*FMath::SmoothStep(0.,.1,T))*(1.-FMath::SmoothStep(.3,1.3,T));
    Beat.Flare=FMath::SmoothStep(.07,.2,T)*(1.-FMath::SmoothStep(.5,1.7,T));
    return Beat;
}
}

void FChestArt::Begin(USceneComponent* Root,bool Gold,float Depth)
{
    if(Depth>0.f)
    {
        // A low glimmer visible through the opaque lake finish. No light,
        // wake simulation or update on the thousands of ordinary sockets.
        Reef::FReefMesh Glint;
        Glint.Hoop(FVector::ZeroVector,57.,1.65,Reef::FPaint(0x64e4ff,.3f,0,1.4f),36,4);
        for(int I=0;I<9;++I)
        {
            const double A=I*2.4;
            const FVector At=FVector(FMath::Cos(A),FMath::Sin(A),0.)*(22.+4.*I)+FVector(0,0,4.+(I*17)%31);
            Glint.Globe(At,FVector(2.6,2.6,5.+I%4),Reef::FPaint(I%2?0xffe484:0xdcffff,.3f,0,3.f),5);
        }
        auto* Mark=Glint.Render(Root,TEXT("Enamel"),false);
        Mark->SetRelativeLocation(FVector(0,0,Depth+3.));
        Mark->SetCullDistance(5500);
        Ripple=Mark;
    }
    Legendary=Gold;
    if(!Root || Hull.IsValid() || !FApp::CanEverRender() || Root->GetNetMode()==NM_DedicatedServer)return;
    const auto& Kit=ChestArt::Carved(Legendary);
    auto* Body=Kit.Hull.Render(Root,TEXT("Lacquer"));
    auto* Cover=Kit.Lid.Render(Root,TEXT("Lacquer"));
    auto* Wheel=Kit.Helm.Render(Root,TEXT("Lacquer"),false);
    Kit.Seam.Section(Body,1,TEXT("Add"));
    Kit.Veins.Section(Cover,1,TEXT("Add"));
    if(auto* Glow=Body->CreateDynamicMaterialInstance(1))
    {
        Cover->SetMaterial(1,Glow);
        Amber=Glow;
    }
    Body->SetCullDistance(11000);
    Cover->SetCullDistance(11000);
    Wheel->SetCullDistance(4800);
    Origin=Root;
    Hull=Body;
    Lid=Cover;
    Helm=Wheel;
    // Neighbouring chests should not breathe in step.
    const FVector At=Root->GetComponentLocation();
    Phase=float(40.*FMath::Frac(At.X*.0137+At.Y*.0071));
    Pose(-1.f,0.f);
}

// The parts below are only made for a chest that somebody opens.
void FChestArt::RaiseTray(USceneComponent* Root)
{
    const auto& Kit=ChestArt::Carved(Legendary);
    // A shut chest carries no inside. Fit it before the lid starts to lift.
    // The outside is the same in both, so nothing seems to change.
    Kit.OpenHull.Section(Hull.Get(),0,TEXT("Lacquer"));
    Kit.OpenLid.Section(Lid.Get(),0,TEXT("Lacquer"));
    auto* Cradle=Kit.Tray.Render(Root,TEXT("Lacquer"),false);
    Kit.Rays.Section(Cradle,1,TEXT("Add"));
    Flare=Cradle->CreateDynamicMaterialInstance(1);
    Cradle->SetCullDistance(4800);
    Tray=Cradle;
}
void FChestArt::Kindle(USceneComponent* Root)
{
    auto* Sparks=ChestArt::Carved(Legendary).Motes.Render(Root,TEXT("Add"),false);
    if(auto* Shine=Flare.Get())Sparks->SetMaterial(0,Shine);
    Motes=Sparks;
    // Lit for the reveal alone. It casts no shadow, so keep its reach short
    // enough that it hardly tints the far side of a wall.
    auto* Light=Reef::Make<UPointLightComponent>(Root);
    Light->SetRelativeLocation(FVector(8,0,88));
    Light->SetIntensityUnits(ELightUnits::Lumens);
    Light->SetIntensity(0.f);
    Light->SetLightColor(Reef::Dye(0xffb04a));
    Light->SetAttenuationRadius(290.f);
    Light->SetSourceRadius(11.f);
    Light->SetCastShadows(false);
    Lamp=Light;
}

// Pop the real shell off its hinge. Reuse only already-visible pieces,
// including the gilded finish. No new physics bodies or replicated debris.
bool FChestArt::Scatter(double Age)
{
    using namespace ChestArt;
    if(Shown!=EShown::Shut || Age>=.81 || !Hull.IsValid() || !Lid.IsValid() || !Helm.IsValid())return false;
    auto Toss=[Age](UProceduralMeshComponent& Part,V At,V Pivot,V Velocity,FRotator Spin,double End)
    {
        const double T=FMath::Clamp(Age,0.,End);
        const double Size=FMath::Max(.001,1.-FMath::SmoothStep(.46*End,End,T));
        const auto Twist=(Spin*T).Quaternion();
        const V Offset=Pivot-Twist.RotateVector(Pivot*Size);
        Part.SetRelativeTransform(FTransform(Twist,At+Offset+Velocity*T-V(0,0,780.*T*T),V(Size)));
    };
    Toss(*Lid.Get(),Pin,V(41,0,6),V(-95,294,659),FRotator(521,-165,380),.81);
    Toss(*Hull.Get(),V::ZeroVector,V(2,0,20),V(-155,-239,393),FRotator(-155,257,364),.48);
    Toss(*Helm.Get(),Axle,V::ZeroVector,V(332,-163,561),FRotator(252,177,827),.69);
    return true;
}

void FChestArt::Pose(float OpenSeconds,float Clock)
{
    static const FName Lux(TEXT("Lux"));
    auto* Root=Origin.Get();
    auto* Body=Hull.Get();
    auto* Cover=Lid.Get();
    auto* Wheel=Helm.Get();
    if(!Root || !Body || !Cover || !Wheel)return;
    const bool Opened=OpenSeconds>=0.f;
    const double T=Opened?FMath::Min(double(OpenSeconds),Finale):0.;
    const EShown Now=!Opened?EShown::Shut:T<Finale?EShown::Opening:EShown::Open;
    if(Now==EShown::Open && Shown==Now)return;
    if(auto* Mark=Ripple.Get())
    {
        if(Opened)Mark->SetVisibility(false);
        else
        {
            const double Pulse=FMath::Sin(Clock*3.+Phase);
            Mark->SetRelativeScale3D(FVector(1.+Pulse*.12,1.+Pulse*.12,1.-Pulse*.36));
        }
    }
    // The idle shimmer only runs while the chest is on screen.
    if(Now==EShown::Shut && Shown==Now && !Cover->WasRecentlyRendered(.3f))return;
    Shown=Now;
    if(Opened && !Tray.IsValid())RaiseTray(Root);
    if(Now==EShown::Opening && !Motes.IsValid())Kindle(Root);

    const auto Beat=ChestArt::Perform(T,double(Clock)+Phase);
    const bool Lit=Beat.Amber>.01,Burning=Beat.Flare>.01;
    auto Section=[](UProceduralMeshComponent* Part,bool On)
    {
        if(Part->IsMeshSectionVisible(1)!=On)Part->SetMeshSectionVisible(1,On);
    };
    auto Present=[](USceneComponent* Part,bool On)
    {
        if(Part->IsVisible()!=On)Part->SetVisibility(On);
    };
    Body->SetRelativeTransform(Beat.Hull);
    Cover->SetRelativeTransform(Beat.Lid);
    Wheel->SetRelativeTransform(Beat.Helm);
    Section(Body,Lit);
    Section(Cover,Lit);
    if(auto* Glow=Amber.Get();Glow && Lit)Glow->SetScalarParameterValue(Lux,float(Beat.Amber*(Opened?1.:(Legendary?3.95:2.25))));
    if(auto* Shine=Flare.Get();Shine && Burning)Shine->SetScalarParameterValue(Lux,float(2.2*Beat.Flare));
    if(auto* Cradle=Tray.Get())
    {
        Cradle->SetRelativeTransform(Beat.Tray);
        Section(Cradle,Burning);
        Present(Cradle,Opened);
    }
    if(auto* Sparks=Motes.Get())
    {
        Sparks->SetRelativeTransform(Beat.Motes);
        Present(Sparks,Burning);
    }
    if(auto* Light=Lamp.Get())
    {
        Light->SetIntensity(float(66.*Beat.Flare));
        Present(Light,Burning);
    }
}
}
