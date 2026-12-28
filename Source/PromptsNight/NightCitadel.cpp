#include "NightCitadel.h"
#include "NightLandscape.h"
#include "Misc/App.h"

namespace ShoalArt
{
namespace CitadelArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI,Eighth=UE_DOUBLE_PI*.25;
// Finished walking levels above the courtyard.
constexpr double RampartZ=330.,TerraceZ=680.;

const Paint Ochre(0xe4b26a,.88f),Sand(0xf0c98a,.86f),Cream(0xfde3b1,.84f),Umber(0xa96f4c,.9f);
const Paint TileA(0xc8482f,.66f),TileB(0xdc633a,.66f),TileC(0xad3a2e,.66f);
const Paint Copper(0x2ba497,.43f,.34f),Patina(0x70d9be,.5f,.2f),Lagoon(0x175f69,.5f,.3f);
const Paint Gilt(0xffbf4b,.33f,.55f,.16f),Teak(0x68343f,.76f),Coral(0xf05b41,.72f),Navy(0x2b3464,.62f);
const Paint Glow(0xffb552,.34f,.08f,.8f),Ember(0xff8436,.38f,.05f,.95f);
// The tower's chased metalwork, enamel and ivory glass.
const Paint Bronze(0x945333,.39f,.52f,.05f),GoldLeaf(0xffde8a,.27f,.46f,.23f);
const Paint BlueSteel(0x20254b,.33f,.36f,.05f),Peacock(0x095164,.32f,.31f,.09f);
const Paint Turquoise(0x66f1ce,.23f,.13f,.71f),Alabaster(0xffefc4,.36f,.08f,.64f);

// Outlines of the mouldings, from the wall over the front and back to the wall. The first
// number is how far a corner stands out and the second how high it lies.
constexpr double Plinth[][2]={{-1.,84.},{7.2,80.6},{10.,76.6},{10.,0.}};
constexpr double Torus[][2]={{-1.,17.},{4.6,16.2},{8.2,12.9},{9.,8.5},{8.2,4.1},{4.6,.8},{-1.,0.}};
constexpr double Fillet[][2]={{-1.,13.},{5.4,12.2},{8.6,9.8},{9.6,6.5},{8.6,3.2},{5.4,.8},{-1.,0.}};
constexpr double Bead[][2]={{-1.,10.},{1.,9.6},{2.8,7.8},{3.4,5.},{2.8,2.2},{1.,.4},{-1.,0.}};
constexpr double Nosing[][2]={{-1.,12.},{13.,12.},{15.6,10.9},{17.,8.4},{16.6,5.2},{13.4,2.4},{-1.,0.}};
constexpr double Socle[][2]={{-1.,31.},{4.6,28.4},{8.,23.},{8.,-2.}};
constexpr double Shoe[][2]={{-1.,17.},{2.6,15.2},{4.,12.},{4.,-1.}};
constexpr double Capital[][2]={{11.,39.},{11.,29.},{10.,24.},{7.,18.},{3.6,11.},{1.4,4.},{.2,-2.}};
// This one hangs below the eave that it carries.
constexpr double Cushion[][2]={{9.,.5},{9.,-4.},{10.6,-6.6},{10.4,-10.},{7.6,-12.8},{4.,-15.},{1.6,-20.},{.2,-27.}};

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}

// Some of the colour and glow of a second paint, on the finish of the first.
static Paint Blend(Paint From,const Paint& To,double T)
{
    From.Color=FMath::Lerp(From.Color,To.Color,float(FMath::Clamp(T,0.,1.)));
    return From;
}
// The same paint in more light or in less. Its glow stays what it was.
static Paint Lit(Paint Tone,double Light)
{
    const float Shine=Tone.Color.A;
    Tone.Color*=float(Light);
    Tone.Color.A=Shine;
    return Tone;
}
// The same paint, burning brighter or lower.
static Paint Burn(Paint Tone,double Shine)
{
    Tone.Color.A=float(.25*Shine);
    return Tone;
}
// Where an edge or a rise catches the sun.
static Paint Gleam(const Paint& Tone,double T=.25){return Blend(Tone,Cream,T);}

// One ring of something turned: its height, its distance from the axis and its paint.
struct FRing
{
    double Z,R;
    Paint Tone;
};
// One section of something forged along a line: its middle, half its breadth along the side
// of the whole, half its depth square to that, and its paint.
struct FGirth
{
    V At;
    double Wide,Deep;
    Paint Tone;
};
// One corner of a cut stone: its place, the way it looks and its paint.
struct FSpot
{
    V At,Out;
    Paint Tone;
};
// One row of a blade: how far along it lies, half its breadth and the height of its ridge.
struct FEdge
{
    double T,Wide,High;
};

// Reef triangles run clockwise around the side that shows. This lays one that shows the
// side its corners are lit on. Corners in one place leave nothing to lay.
static void Stitch(Reef::FReefMesh& Mesh,int A,int B,int D)
{
    const V Area=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
    if(Area.SizeSquared()<1.e-4)return;
    if((Area|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))<0.)Mesh.Tri(A,D,B);
    else Mesh.Tri(A,B,D);
}
// Joins all rows of corners since First into one skin that is lit as a curve. Seen from
// the side that shows, columns run to the right when the rows run up. A closed skin
// goes on from the end of a row to its start. A row may draw together into a point, which
// makes a clean fan, and a row that is laid twice changes the paint but not the light.
static void Knit(Reef::FReefMesh& Mesh,int First,int Cols,bool Closed)
{
    auto& P=Mesh.P;
    auto& N=Mesh.N;
    const int Rows=(P.Num()-First)/Cols,Spans=Closed?Cols:Cols-1;
    for(int K=First;K<N.Num();++K)N[K]=V::ZeroVector;
    auto Sew=[&](int A,int B,int D)
    {
        const V Area=(P[D]-P[A])^(P[B]-P[A]);
        if(Area.SizeSquared()<1.e-4)return;
        N[A]+=Area;
        N[B]+=Area;
        N[D]+=Area;
        Mesh.Tri(A,B,D);
    };
    // From the last row down. The mason takes a triangle of new corners for a new piece,
    // and this way the whole skin stays one piece wherever its paint changes.
    for(int J=Rows-1;J>0;--J)for(int K=0;K<Spans;++K)
    {
        const int A=First+(J-1)*Cols+K,B=First+(J-1)*Cols+(K+1)%Cols;
        Sew(A,B+Cols,A+Cols);
        Sew(A,B,B+Cols);
    }
    for(int J=1;J<Rows;++J)for(int K=0;K<Cols;++K)
    {
        const int Here=First+J*Cols+K,Past=Here-Cols;
        if(!P[Here].Equals(P[Past],.001))continue;
        N[Here]+=N[Past];
        N[Past]=N[Here];
    }
    for(const int Row:{First,First+(Rows-1)*Cols})
    {
        if(!P[Row].Equals(P[Row+1],.001))continue;
        V Sum=V::ZeroVector;
        for(int K=0;K<Cols;++K)Sum+=N[Row+K];
        for(int K=0;K<Cols;++K)N[Row+K]=Sum;
    }
    for(int K=First;K<N.Num();++K)N[K]=N[K].GetSafeNormal(UE_SMALL_NUMBER,V::UpVector);
}
// The sun bleaches whatever looks up, and shade gathers under the rest.
static void Weather(Reef::FReefMesh& Mesh,int First,double Shade,double Sun)
{
    for(int K=First;K<Mesh.P.Num();++K)
    {
        FLinearColor& Color=Mesh.Colors[K];
        const float Shine=Color.A;
        Color*=float(FMath::Lerp(Shade,Sun,.5+.5*Mesh.N[K].Z));
        Color.A=Shine;
    }
}

// One face of the building. X points out, Y runs along the face, Z is up.
struct FBay
{
    V Base;
    FQuat Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    FBay(V In,FQuat Pose):Base(In),Turn(Pose){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
};

struct FCitadel
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads this.
    const bool Ornate;

    FCitadel(FNightLandscape& Site,V Origin,double Yaw):Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()){}

    // Structure. Corners may arrive mirrored, so extents are always absolute.
    void Mass(int Id,V Lo,V Hi,Paint Tone)
    {
        Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Stone(int Id,const FBay& F,V Lo,V Hi,Paint Tone)
    {
        Kit.Solid(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }

    // Ornament.
    void Dress(int Id,const FBay& F,V Lo,V Hi,Paint Tone,FQuat Lean=FQuat::Identity)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn*Lean);
    }
    void Turned(int Id,V At,double Lo,double Hi,double R0,double R1,Paint Tone,int Steps)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(At),Lo,Hi,R0,R1,Tone,Steps);
    }
    // Counter-clockwise corners seen from the visible side.
    void Shard(int Id,V P0,V P1,V P2,Paint Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        P0=Kit.At(P0);P1=Kit.At(P1);P2=Kit.At(P2);
        const V Normal=((P1-P0)^(P2-P0)).GetSafeNormal();
        const int K=Mesh.P.Num();
        Mesh.Vertex(P0,Normal,Tone);Mesh.Vertex(P1,Normal,Tone);Mesh.Vertex(P2,Normal,Tone);
        Mesh.Tri(K,K+2,K+1);
    }
    void Leaf(int Id,V P0,V P1,V P2,V P3,Paint Tone)
    {
        if(Ornate)Kit.Art(Id).Quad(Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Tone);
    }
    // Crisp eight-sided frustum. A0 and A1 are centre-to-face distances.
    void Octagon(int Id,V C,double Lo,double Hi,double A0,double A1,Paint Tone)
    {
        if(!Ornate)return;
        V Low[8],High[8];
        const double Corner=1./cos(Eighth*.5);
        for(int K=0;K<8;++K)
        {
            const V D=Compass((K+.5)*Eighth)*Corner;
            Low[K]=C+D*A0+Lift(Lo);
            High[K]=C+D*A1+Lift(Hi);
        }
        for(int K=0;K<8;++K)Leaf(Id,Low[K],Low[(K+1)%8],High[(K+1)%8],High[K],Tone);
        Leaf(Id,High[0],High[1],High[2],High[3],Tone);
        Leaf(Id,High[0],High[3],High[4],High[7],Tone);
        Leaf(Id,High[4],High[5],High[6],High[7],Tone);
        Leaf(Id,Low[3],Low[2],Low[1],Low[0],Tone);
        Leaf(Id,Low[7],Low[4],Low[3],Low[0],Tone);
        Leaf(Id,Low[7],Low[6],Low[5],Low[4],Tone);
    }
    // The exposed half of a tapered barrel tile, laid from eave to ridge. It is bright at its
    // lip, and Fade is the light that is left where the next one laps it. Wrap is half its
    // sweep, and more than a right angle takes it further round a ridge. Lip is how far its
    // lower end is closed inward, onto the tile that it laps.
    void Barrel(int Id,V Low,V High,V Out,double R0,double R1,Paint Tone,int Steps=6,double Fade=.68,double Wrap=Pi*.5,double Lip=0.)
    {
        if(!Ornate)return;
        const FQuat Lie=FRotationMatrix::MakeFromZX(High-Low,Out).ToQuat();
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mesh.Lathe(Kit.At(Low),0.,(High-Low).Size(),R0,R1,Lit(Tone,1.08),Steps,-Wrap,Wrap,Kit.Turn(Lie));
        for(int K=First+1;K<Mesh.P.Num();K+=2)Mesh.Colors[K]=Lit(Tone,Fade).Color;
        if(Lip>0.)Mesh.Lathe(Kit.At(Low),1.4,0.,R0-Lip,R0,Lit(Tone,.8),Steps,-Wrap,Wrap,Kit.Turn(Lie));
    }

    // ---- Modelling --------------------------------------------------------
    // Turned about the outward axis of a face. Angle zero lies along it.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}
    // A skin of Rows by Cols cells over any form, with shared corners. A sheet shows the
    // side that looks along Toward. Without one the skin closes around its rows.
    template<class TWhere,class TDye> void Weave(Reef::FReefMesh& Mesh,int Rows,int Cols,TWhere Where,TDye Dye,V Toward=V::ZeroVector) const
    {
        const bool Closed=Toward.IsZero();
        const int First=Mesh.P.Num(),Start=Mesh.I.Num(),Wide=Closed?Cols:Cols+1;
        for(int J=0;J<=Rows;++J)for(int K=0;K<Wide;++K)Mesh.Vertex(Kit.At(Where(J,K)),V::UpVector,Dye(J,K));
        Knit(Mesh,First,Wide,Closed);
        if(Closed)return;
        V Sum=V::ZeroVector;
        for(int K=First;K<Mesh.N.Num();++K)Sum+=Mesh.N[K];
        if((Sum|Kit.Heading.RotateVector(Toward))>=0.)return;
        for(int K=First;K<Mesh.N.Num();++K)Mesh.N[K]=-Mesh.N[K];
        for(int K=Start;K+2<Mesh.I.Num();K+=3)Swap(Mesh.I[K+1],Mesh.I[K+2]);
    }
    // Turned in one piece. The rings run up the outside, over the rim and down within it.
    void Thrown(int Id,V Foot,std::initializer_list<FRing> Rings,int Steps,FQuat Lie=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const V Base=Kit.At(Foot);
        const FQuat Pose=Kit.Turn(Lie);
        for(const FRing& Each:Rings)for(int K=0;K<Steps;++K)
            Mesh.Vertex(Base+Pose.RotateVector(Compass(-K*2.*Pi/Steps)*Each.R+Lift(Each.Z)),V::UpVector,Each.Tone);
        Knit(Mesh,First,Steps,true);
    }
    // The same about the outward axis of a face, from the wall over the rim and in to the
    // middle. Part of a turn is closed where it is cut.
    void Dish(int Id,const FBay& F,V Heart,std::initializer_list<FRing> Rings,int Steps,double From=0.,double To=2.*Pi)
    {
        if(!Ornate)return;
        if(To-From>1.99*Pi)
        {
            Thrown(Id,F.At(Heart),Rings,Steps,F.Turn*Outward());
            return;
        }
        auto& Mesh=Kit.Art(Id);
        const FRing* Row=Rings.begin();
        const int Last=int(Rings.size())-1;
        auto Spot=[&](double R,double A,double Proud){return F.At(Heart+V(Proud,R*cos(A),R*sin(A)));};
        Weave(Mesh,Last,Steps,[&](int J,int K){return Spot(Row[J].R,FMath::Lerp(From,To,double(K)/Steps),Row[J].Z);},
            [&](int J,int){return Row[J].Tone;},F.Turn.GetAxisX());
        for(const double S:{-1.,1.})
        {
            const double A=S<0.?From:To;
            Weave(Mesh,1,Last,[&](int J,int K){return Spot(Row[K].R,A,Row[J?K:0].Z);},
                [&](int,int K){return Lit(Row[K].Tone,.7);},F.Turn.RotateVector(V(0.,-S*sin(A),S*cos(A))));
        }
    }
    // Forged along a line that stays in one plane, with Side square to it. An end closes
    // where its section has no size.
    void Grown(Reef::FReefMesh& Mesh,TConstArrayView<FGirth> Line,V Side,int Sides) const
    {
        const int First=Mesh.P.Num(),Last=Line.Num()-1;
        for(int J=0;J<=Last;++J)
        {
            const FGirth& Here=Line[J];
            const V Ahead=Line[FMath::Min(J+1,Last)].At-Line[FMath::Max(J-1,0)].At,Down=(Side^Ahead).GetSafeNormal();
            for(int K=0;K<Sides;++K)
            {
                const double A=K*2.*Pi/Sides-Pi*.5;
                Mesh.Vertex(Kit.At(Here.At+Side*(cos(A)*Here.Wide)+Down*(sin(A)*Here.Deep)),V::UpVector,Here.Tone);
            }
        }
        Knit(Mesh,First,Sides,true);
    }
    // A turned band laid in pairs of corners, as the kit lays its own, so that the mason
    // still hangs tiles round it. The paint runs from one edge to the other.
    void Course(int Id,V Foot,double Lo,double Hi,double R0,double R1,const Paint& Low,const Paint& High,int Steps)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mesh.Lathe(Kit.At(Foot),Lo,Hi,R0,R1,Low,Steps,0.,2.*Pi,Kit.Turn());
        for(int K=First+1;K<Mesh.P.Num();K+=2)Mesh.Colors[K]=High.Color;
    }
    void Bulb(int Id,V Spot,V Size,const Paint& Tone,int Steps)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mesh.Globe(Kit.At(Spot),Size,Tone,Steps,Kit.Turn());
        Weather(Mesh,First,.66,1.05);
    }

    // One cell of cut stone. It keeps four corners of its own, so that the mason works it as
    // any flat leaf. The light may run on into the next cell. Corners go round it, either way.
    void Cell(int Id,const FSpot& A,const FSpot& B,const FSpot& D,const FSpot& E)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(const FSpot* Spot:{&A,&B,&D,&E})Mesh.Vertex(Kit.At(Spot->At),Kit.Heading.RotateVector(Spot->Out),Spot->Tone);
        Stitch(Mesh,First,First+1,First+2);
        Stitch(Mesh,First,First+2,First+3);
    }
    // One flat facet that looks along Toward, washed from its first two corners to its last.
    void Facet(int Id,V P0,V P1,V P2,V P3,V Toward,const Paint& Low,const Paint& High)
    {
        V Out=((P1-P0)^(P2-P0)).GetSafeNormal();
        if((Out|Toward)<0.)Out=-Out;
        Cell(Id,{P0,Out,Low},{P1,Out,Low},{P2,Out,High},{P3,Out,High});
    }
    // A bar let into a wall. What lies in the wall never shows and is not laid, and neither
    // are the ends of an upright or a level one.
    void Bar(int Id,const FBay& F,V From,V To,const Paint& Tone,bool Level)
    {
        const V A=From.ComponentMin(To),B=From.ComponentMax(To),Facing=F.Turn.GetAxisX();
        auto On=[&](double X,double Y,double Z){return F.At(V(X,Y,Z));};
        const Paint Shade=Lit(Tone,.82);
        Facet(Id,On(B.X,A.Y,A.Z),On(B.X,B.Y,A.Z),On(B.X,B.Y,B.Z),On(B.X,A.Y,B.Z),Facing,Tone,Tone);
        for(const bool Far:{false,true})
        {
            const double Y=Far?B.Y:A.Y,Z=Far?B.Z:A.Z,S=Far?1.:-1.;
            if(Level)Facet(Id,On(A.X,A.Y,Z),On(A.X,B.Y,Z),On(B.X,B.Y,Z),On(B.X,A.Y,Z),V(0.,0.,S),Shade,Tone);
            else Facet(Id,On(A.X,Y,A.Z),On(A.X,Y,B.Z),On(B.X,Y,B.Z),On(B.X,Y,A.Z),F.Turn.RotateVector(V(0.,S,0.)),Shade,Tone);
        }
    }
    // A joist under a flat ceiling at the foot of the bay. Its belly, its two sides and its
    // far end show.
    void Joist(int Id,const FBay& F,double X0,double X1,double Half,double Low,const Paint& Tone)
    {
        auto On=[&](double X,double S,double Z){return F.At(V(X,S*Half,Z));};
        const Paint Shade=Lit(Tone,.8);
        Facet(Id,On(X0,-1.,Low),On(X1,-1.,Low),On(X1,1.,Low),On(X0,1.,Low),V(0.,0.,-1.),Shade,Shade);
        for(const double S:{-1.,1.})
            Facet(Id,On(X0,S,Low),On(X1,S,Low),On(X1,S,.5),On(X0,S,.5),F.Turn.RotateVector(V(0.,S,0.)),Shade,Tone);
        Facet(Id,On(X1,-1.,Low),On(X1,1.,Low),On(X1,1.,.5),On(X1,-1.,.5),F.Turn.GetAxisX(),Shade,Tone);
    }
    // A moulding along a face. Its outline stands on Z, Depth out of the face, and keeps a
    // crisp edge wherever it turns sharply. Its ends are at Y0 and Y1 on the face and lean out
    // by Near and Far with every centimetre of depth, so that two of them meet in a mitre
    // round a corner. Ends tells which are closed, 1 for the first and 2 for the second.
    template<int N> void Ledge(int Id,const FBay& F,double Y0,double Y1,double Z,const double (&Line)[N][2],const Paint& Tone,
        double Near=0.,double Far=0.,double Depth=0.,int Ends=3)
    {
        if(!Ornate)return;
        auto Spot=[&](double X,double Up,int End){return F.At(V(X,End?Y1+Far*X:Y0-Near*X,Z+Up));};
        auto On=[&](int K,int End){return Spot(Depth+Line[K][0],Line[K][1],End);};
        auto Plain=[&](int K){return V(Line[K][1]-Line[K+1][1],0.,Line[K+1][0]-Line[K][0]).GetSafeNormal();};
        // The light on one edge of stretch K. It is shared with the stretch beyond unless
        // that one turns away too far.
        auto Look=[&](int K,int Beyond)
        {
            const V Own=Plain(K),Other=Beyond<0 || Beyond>N-2?Own:Plain(Beyond);
            return (Own|Other)>.72?(Own+Other).GetSafeNormal():Own;
        };
        auto Dye=[&](V Out){return Lit(Tone,1.+(Out.Z>0.?.06:.24)*Out.Z);};
        for(int K=0;K<N-1;++K)
        {
            const V Upper=Look(K,K-1),Lower=Look(K,K+1),Up=F.Turn.RotateVector(Upper),Down=F.Turn.RotateVector(Lower);
            Cell(Id,{On(K,0),Up,Dye(Upper)},{On(K,1),Up,Dye(Upper)},{On(K+1,1),Down,Dye(Lower)},{On(K+1,0),Down,Dye(Lower)});
        }
        auto& Mesh=Kit.Art(Id);
        for(const int End:{0,1})
        {
            if(!(Ends&(End+1)))continue;
            const V Out=Kit.Heading.RotateVector(F.Turn.RotateVector(V(End?-Far:-Near,End?1.:-1.,0.).GetSafeNormal()));
            const int First=Mesh.P.Num();
            for(int K=0;K<N;++K)Mesh.Vertex(Kit.At(On(K,End)),Out,Lit(Tone,.92));
            // It closes on the wall, straight below its first corner.
            Mesh.Vertex(Kit.At(Spot(Depth+Line[0][0],Line[N-1][1],End)),Out,Lit(Tone,.92));
            for(int K=1;K<N;++K)Stitch(Mesh,First,First+K,First+K+1);
        }
    }
    // The same all the way round a body with flat sides, mitred at every corner. Depth is the
    // distance from its middle to a side.
    template<int N> void Cornice(int Id,V Heart,int Sides,double Phase,double Depth,const double (&Line)[N][2],const Paint& Tone)
    {
        const double Step=2.*Pi/Sides,Lean=tan(Step*.5);
        for(int K=0;K<Sides;++K)Ledge(Id,FBay(Heart,Phase+K*Step),0.,0.,0.,Line,Tone,Lean,Lean,Depth,0);
    }
    // A coping stone. The light turns over its upper edges, while every face stays flat.
    void Cap(int Id,const FBay& F,V Lo,V Hi,double Ease,const Paint& Tone)
    {
        if(!Ornate)return;
        const V A=Lo.ComponentMin(Hi),B=Lo.ComponentMax(Hi),Mid=(A+B)*.5,Half=(B-A)*.5,Up(0.,0.,1.);
        const double Edge=B.Z-.8*Ease;
        const Paint Low=Lit(Tone,.86);
        static constexpr double Corners[][2]={{1.,-1.},{1.,1.},{-1.,1.},{-1.,-1.}};
        auto On=[&](int K,double In,double Z)
        {
            const auto& P=Corners[K%4];
            return F.At(V(Mid.X+P[0]*(Half.X-In),Mid.Y+P[1]*(Half.Y-In),Z));
        };
        Facet(Id,On(0,Ease,B.Z),On(1,Ease,B.Z),On(2,Ease,B.Z),On(3,Ease,B.Z),Up,Tone,Tone);
        Facet(Id,On(0,0.,A.Z),On(1,0.,A.Z),On(2,0.,A.Z),On(3,0.,A.Z),-Up,Low,Low);
        for(int K=0;K<4;++K)
        {
            const V Out=F.Turn.RotateVector(Compass(K*Pi*.5));
            Cell(Id,{On(K,Ease,B.Z),Up,Tone},{On(K+1,Ease,B.Z),Up,Tone},{On(K+1,0.,Edge),Out,Tone},{On(K,0.,Edge),Out,Tone});
            Cell(Id,{On(K,0.,Edge),Out,Tone},{On(K+1,0.,Edge),Out,Tone},{On(K+1,0.,A.Z),Out,Low},{On(K,0.,A.Z),Out,Low});
        }
    }
    // A table-cut jewel, set in a wall on one of its corners.
    void Gem(int Id,const FBay& F,V Heart,double Half,double Proud,const Paint& Tone)
    {
        if(!Ornate)return;
        const V Facing=F.Turn.GetAxisX();
        const Paint Deep=Lit(Tone,.72),Crest=Gleam(Tone,.3);
        auto On=[&](int K,double R,double X){return F.At(Heart+V(X,R*cos(K*Pi*.5),R*sin(K*Pi*.5)));};
        for(int K=0;K<4;++K)Facet(Id,On(K,Half,-.6),On(K+1,Half,-.6),On(K+1,.56*Half,Proud),On(K,.56*Half,Proud),Facing,Deep,Crest);
        Facet(Id,On(3,.56*Half,Proud),On(0,.56*Half,Proud),On(1,.56*Half,Proud),On(2,.56*Half,Proud),Facing,Tone,Crest);
    }
    // A blade with a crisp ridge down its middle, such as a ray or the hand of a clock. Its
    // rows run from Root to Tip, its edges lie at Seat, and it shows the side along Out.
    void Blade(int Id,V Root,V Tip,V Out,double Seat,std::initializer_list<FEdge> Rows,const Paint& Edge,const Paint& Ridge)
    {
        if(!Ornate)return;
        const V Run=Tip-Root,Side=(Out^Run).GetSafeNormal();
        const FEdge* Row=Rows.begin();
        for(const double S:{-1.,1.})
            Weave(Kit.Art(Id),int(Rows.size())-1,1,[&](int J,int I)
                {
                    return Root+Run*Row[J].T+(I?Out*Row[J].High:Side*(S*Row[J].Wide)+Out*Seat);
                },
                [&](int,int I){return I?Ridge:Edge;},Out);
    }

    // ---- Emblems and trim -------------------------------------------------
    // A carved sun. A rounded rim holds a domed heart, and every ray is a blade. Twelve rays
    // double as hour marks. Seat is where its edges lie, a little way into the wall. Two of
    // them back to back, with their edges at nought, close into a solid.
    void Sun(int Id,const FBay& F,V Heart,double Radius,double Reach,int Rays,double From=0.,double To=2.*Pi,Paint Core=Glow,double Seat=-.8)
    {
        if(!Ornate)return;
        const double R=Radius,Step=(To-From)/Rays,Wide=.4*Step*R,Shine=4.*Core.Color.A;
        // Those on the spire measure 24, and nobody comes within ten metres of them.
        const int Steps=FMath::RoundToInt32((R>60.?40.:R>24.?24.:16.)*(To-From)/(2.*Pi));
        const bool Burns=Shine>.4;
        const Paint Deep=Lit(Gilt,.5),Crest=Gleam(Gilt,.3);
        const Paint Rim=Burns?Burn(Blend(Core,Ember,.4),.7*Shine):Lit(Core,.72),Hot=Burns?Burn(Gleam(Core),1.1*Shine):Core;
        Dish(Id,F,Heart,{{Seat,R,Deep},{.05*R,1.015*R,Gilt},{.094*R,.97*R,Crest},{.1*R,.9*R,Crest},{.07*R,.84*R,Gilt},{.05*R,.79*R,Deep},
            {.05*R,.79*R,Rim},{.115*R,.48*R,Core},{.15*R,0.,Hot}},Steps,From,To);
        const V Middle=F.At(Heart),Facing=F.Turn.GetAxisX();
        for(int K=0;K<Rays;++K)
        {
            const double A=From+(K+.5)*Step,Tip=K%2?R+(Reach-R)*.66:Reach;
            const V D=F.Turn.RotateVector(V(0.,cos(A),sin(A)));
            Blade(Id,Middle+D*(.95*R),Middle+D*Tip,Facing,Seat,{{0.,.92*Wide,.082*R},{.34,.84*Wide,.088*R},{1.,0.,.012*R+.3}},Lit(Gilt,.7),Crest);
        }
    }
    // Hook is the fixing point. Every lantern hangs from its own panel. It is blown glass, and
    // it burns hottest above the middle. Four ribs carry the foot from the hood, and go in
    // under the rolled rim of either. Pose turns it, so that none of them hides the light.
    void Lantern(int Id,V Hook,double R,FQuat Pose=FQuat::Identity)
    {
        if(!Ornate)return;
        const V Heart=Hook-Lift(R*2.1);
        Kit.Kindle(Id,Kit.At(Heart),R);
        const Paint Crest=Gleam(Gilt),Deep=Lit(Gilt,.5),Warm=Blend(Ember,Glow,.6),Hot=Burn(Gleam(Glow),.95);
        // All four ribs have to meet the glass alike, whether on its corners or half way between
        // two of them, so this is always a multiple of four. The rim of the hood hides behind
        // the glass from below, and makes do with less.
        constexpr int Sides=20,Brim=16;
        // The outline of the glass, its height and its reach in shares of R.
        static constexpr double Bulge[][2]={{-.92,.56},{-.68,.8},{-.36,.965},{0.,1.02},{.36,.97},{.68,.812},{.92,.58}};
        constexpr int Top=UE_ARRAY_COUNT(Bulge)-1;
        auto Blown=[&](int J,const Paint& Tone){return FRing{Bulge[J][0]*R,Bulge[J][1]*R,Tone};};
        Thrown(Id,Heart,{Blown(0,Burn(Ember,.7)),Blown(1,Burn(Ember,.85)),Blown(2,Blend(Ember,Glow,.22)),Blown(3,Blend(Warm,Hot,.12)),
            Blown(4,Blend(Warm,Hot,.64)),Blown(5,Blend(Hot,Glow,.43)),Blown(6,Glow)},Sides,Pose);
        for(int K=0;K<4;++K)
        {
            // Half round, with its edges just within the glass.
            const V D=Pose.RotateVector(Compass((K+.5)*Pi*.5)),E(-D.Y,D.X,0.);
            Weave(Kit.Art(Id),Top,2,[&](int J,int I)
                {
                    const auto& Past=Bulge[FMath::Max(J-1,0)];
                    const auto& Next=Bulge[FMath::Min(J+1,Top)];
                    const V Out=(D*(Next[0]-Past[0])+Lift(Past[1]-Next[1])).GetSafeNormal();
                    return Heart+(D*Bulge[J][1]+Lift(Bulge[J][0])+E*(.055*(I-1))+Out*(I==1?.045:-.025))*R;
                },
                [&](int,int I){return I==1?Crest:Deep;},D);
        }
        // The foot ends in a drop. A collar closes the hood round the stem.
        Thrown(Id,Heart,{{-1.075*R,.05*R,Deep},{-R,.64*R,Gilt},{-.955*R,.715*R,Crest},{-.895*R,.71*R,Gilt},{-.87*R,.56*R,Deep}},Sides,Pose);
        Thrown(Id,Heart,{{-1.15*R,0.,Crest},{-1.11*R,.085*R,Gilt},{-1.06*R,.055*R,Deep}},8);
        Thrown(Id,Heart,{{.845*R,.56*R,Deep},{.885*R,.79*R,Lit(Gilt,.85)},{.94*R,.815*R,Crest},{R,.71*R,Gilt},{1.21*R,.15*R,Lit(Gilt,.8)}},Brim,Pose);
        Thrown(Id,Heart,{{1.18*R,.17*R,Deep},{1.25*R,.185*R,Crest},{1.31*R,.1*R,Gilt},{2.1*R,.1*R,Gilt}},8);
    }
    // The same below a flat ceiling, where a turned rose holds the stem.
    void Pendant(int Id,V Hook,double R)
    {
        const Paint Deep=Lit(Gilt,.5);
        Thrown(Id,Hook,{{-.2*R,.09*R,Deep},{-.13*R,.19*R,Gleam(Gilt)},{-.07*R,.34*R,Gilt},{.01*R,.36*R,Deep}},12);
        Lantern(Id,Hook,R);
    }
    // A forged bracket with a hanging lantern, under the string course. The arm tapers into a
    // rolled curl. Up to R=16 its lowest point stays 236 cm above the floor of the bay.
    void Sconce(int Id,const FBay& F,double Y,double R)
    {
        if(!Ornate)return;
        const V Fixing(0,Y,281),Side=F.Turn.GetAxisY();
        auto On=[&](double X,double Up){return F.At(Fixing+V(X,0.,Up));};
        const Paint Crest=Gleam(Gilt),Deep=Lit(Gilt,.55);
        auto& Mesh=Kit.Art(Id);
        // One oval plate takes the thrust of the arm and of the strut below it. It has a rolled
        // rim, and is bolted to the wall over the one and under the other.
        static constexpr double Shield[][3]={{-.6,6.6,13.3},{1.5,6.9,13.6},{2.7,5.5,12.2},{2.1,4.1,10.8},{2.5,0.,0.}};
        Weave(Mesh,4,12,[&](int J,int K)
            {
                const double A=-K*Pi/6.;
                return F.At(Fixing+V(Shield[J][0],Shield[J][1]*cos(A),Shield[J][2]*sin(A)-5.));
            },
            [&](int J,int){return J==1 || J==4?Gilt:J==2?Crest:Deep;});
        for(const double Up:{4.6,-14.5})Dish(Id,F,Fixing+V(2.,0.,Up),{{0.,1.3,Deep},{1.5,0.,Crest}},6);
        // The curl is part of a circle that draws in a little, and ends in a small knob.
        TArray<FGirth,TInlineAllocator<16>> Arm;
        Arm.Add({On(-.5,0.),2.8,3.2,Gilt});
        Arm.Add({On(.8*R,4.),2.2,2.6,Gilt});
        Arm.Add({On(1.45*R,7.),1.9,2.2,Crest});
        for(int K=0;K<10;++K)
        {
            const double A=(K<9?28.75*K-90.:162.)*Pi/180.,Far=4.9-.1*K,Thick=K<8?1.7-.065*K:K==8?1.5:0.;
            Arm.Add({On(1.82*R+Far*cos(A),12.7+Far*sin(A)),Thick,Thick,K==5?Crest:Gilt});
        }
        Grown(Mesh,Arm,Side,6);
        const FGirth Strut[]={{On(-.5,-10.6),1.8,2.1,Deep},{On(.36*R,-9.2),1.7,2.,Gilt},{On(.68*R,-5.8),1.5,1.8,Gilt},{On(.9*R,-.8),1.3,1.6,Crest},
            {On(1.02*R,4.8),1.2,1.4,Gilt}};
        Grown(Mesh,Strut,Side,6);
        // The arm slopes, so a knuckle is forged round it to hold the stem.
        Thrown(Id,On(1.6*R,7.2),{{-3.2,1.5,Deep},{-1.5,3.4,Gilt},{1.5,3.4,Crest},{3.4,0.,Gilt}},8);
        Lantern(Id,On(1.6*R,7.),R,F.Turn);
    }
    // One leaf of a shutter, folded back. Hinge is its near edge. Its head is the quarter of
    // the arch that it covers when it is closed, and its edges are eased all the way round.
    void Shutter(int Id,const FBay& F,double Hinge,double Far,double Low,double Spring,double Rail)
    {
        if(!Ornate)return;
        constexpr int Arc=8,Count=Arc+2;
        const double Wide=FMath::Abs(Far-Hinge),Hand=Far>Hinge?1.:-1.;
        const V Facing=F.Turn.GetAxisX();
        // Two corners at the foot, and then up over the quarter back to the hinge.
        auto Swing=[](int K){return Pi*.5*(1.+double(K-2)/(Arc-1));};
        auto On=[&](int K,double In,double X)
        {
            const double R=Wide-In,A=Swing(K);
            const double U=K==0?In:K==1?R:FMath::Clamp(Wide+R*cos(A),In,R),Z=K<2?Low+In:Spring+R*sin(A);
            return F.At(V(X,Hinge+Hand*U,Z));
        };
        auto Out=[&](int Stretch,int K)
        {
            const V Way=Stretch==0?V(0.,0.,-1.):Stretch==1?V(0.,1.,0.):Stretch==Count-1?V(0.,-1.,0.):V(0.,cos(Swing(K)),sin(Swing(K)));
            return F.Turn.RotateVector(V(0.,Hand*Way.Y,Way.Z));
        };
        const Paint Deep=Lit(Copper,.62),Foot=Lit(Copper,.88),Head=Lit(Copper,1.08);
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(int K=0;K<Count;++K)Mesh.Vertex(Kit.At(On(K,2.6,7.6)),Kit.Heading.RotateVector(Facing),K<2?Foot:Head);
        for(int K=1;K+1<Count;++K)Stitch(Mesh,First,First+K,First+K+1);
        for(int K=0;K<Count;++K)
        {
            const int Next=(K+1)%Count;
            Cell(Id,{On(K,2.6,7.6),Facing,K<2?Foot:Head},{On(Next,2.6,7.6),Facing,Next<2?Foot:Head},{On(Next,0.,0.),Out(K,Next),Deep},{On(K,0.,0.),Out(K,K),Deep});
        }
        // One strap, closed at the hinge and forged to a point.
        const double Near=Hinge+Hand*2.,Tip=Far-Hand*5.;
        Blade(Id,F.At(V(0.,Near,Rail)),F.At(V(0.,Tip,Rail)),Facing,7.,{{0.,4.6,7.},{0.,4.6,9.8},{.62,3.,9.4},{.7,4.8,9.4},{1.,0.,8.2}},Lit(Gilt,.7),Gleam(Gilt,.3));
    }
    void Window(int Id,const FBay& F,double Sill,double Half,double Tall,bool Shutters)
    {
        if(!Ornate)return;
        const double Spring=Sill+Tall,Rail=Sill+Tall*.5;
        // Always an even number, so that one corner lies on the crown above the upright bar.
        const int Arc=Half>40.?18:14;
        const V Facing=F.Turn.GetAxisX();
        // Corner K of the opening, from one foot over the crown to the other. Grow lies round
        // it and X out of the wall.
        auto On=[&](int K,double Grow,double X)
        {
            const double A=FMath::Clamp(K-1,0,Arc)*Pi/Arc,R=Half+Grow;
            return F.At(V(X,R*cos(A),K==0 || K==Arc+2?Sill:Spring+R*sin(A)));
        };
        // One sheet of glass. The lamp stands behind its heart, and it smoulders at the lead.
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const Paint Rim=Burn(Blend(Glow,Ember,.6),.55);
        Mesh.Vertex(Kit.At(F.At(V(3.,0.,Sill+.62*Tall))),Kit.Heading.RotateVector(Facing),Burn(Gleam(Glow,.35),.96));
        for(int K=0;K<=Arc+2;++K)Mesh.Vertex(Kit.At(On(K,1.,3.)),Kit.Heading.RotateVector(Facing),Rim);
        for(int K=0;K<=Arc+2;++K)Stitch(Mesh,First,First+1+K,First+1+(K+1)%(Arc+3));
        // The architrave is one roll, from the sill over the head and down again.
        static constexpr double Roll[][3]={{0.,2.,.6},{.9,7.2,.84},{3.8,9.7,1.04},{7.8,9.4,1.04},{10.8,6.2,.92},{11.5,-1.,.78}};
        Weave(Mesh,Arc+2,5,[&](int J,int I){return On(J,Roll[I][0],Roll[I][1]);},[&](int,int I){return Lit(Cream,Roll[I][2]);},Facing);
        Ledge(Id,F,-Half-17.,Half+17.,Sill-12.,Nosing,Cream);
        // The bars run on into the roll, which hides their ends.
        Bar(Id,F,V(2,-2.5,Sill),V(7,2.5,Spring+Half+1.2),Teak,false);
        for(const double Z:{Rail,Spring})Bar(Id,F,V(2,-Half-1.2,Z-2.5),V(6.5,Half+1.2,Z+2.5),Teak,true);
        if(Shutters)for(const double S:{-1.,1.})Shutter(Id,F,S*(Half+14.),S*(1.92*Half+14.),Sill+2.,Spring,Rail);
    }
    // Cut stones over a flat structural lintel. Spring is the lowest visible
    // point, at the jambs, and always leaves 235 cm of headroom. The joints stand square to
    // the curve. Every other stone is a little prouder, and the gilded key has a ridge.
    void Arch(int Id,const FBay& F,double Half,double Spring,double Crown,int Count=9)
    {
        if(!Ornate)return;
        const double Rise=Crown-Spring,R=(Half*Half+Rise*Rise)/(2.*Rise);
        const double Swing=asin(FMath::Min(1.,Half/R)),Pitch=2.*Swing/Count;
        const V Facing=F.Turn.GetAxisX();
        auto On=[&](double A,double Grow,double X){return F.At(V(X,sin(A)*(R+Grow),Crown-R+cos(A)*(R+Grow)));};
        // One stone between two joints, from Foot to Head round the curve. Its nose may stand
        // out further at one joint than at the other. Cheeks tells which joints show, 1 for
        // the first and 2 for the second.
        auto Cut=[&](double A,double B,double NoseA,double NoseB,double Foot,double Head,double Back,const Paint& Tone,int Cheeks)
        {
            const Paint Shade=Lit(Tone,.84);
            const V Up0=F.Turn.RotateVector(V(0.,sin(A),cos(A))),Up1=F.Turn.RotateVector(V(0.,sin(B),cos(B)));
            Facet(Id,On(A,Foot,NoseA),On(B,Foot,NoseB),On(B,Head,NoseB),On(A,Head,NoseA),Facing,Shade,Tone);
            Facet(Id,On(A,Foot,Back),On(B,Foot,Back),On(B,Head,Back),On(A,Head,Back),-Facing,Shade,Tone);
            Cell(Id,{On(A,Foot,Back),-Up0,Shade},{On(B,Foot,Back),-Up1,Shade},{On(B,Foot,NoseB),-Up1,Shade},{On(A,Foot,NoseA),-Up0,Shade});
            Cell(Id,{On(A,Head,Back),Up0,Tone},{On(B,Head,Back),Up1,Tone},{On(B,Head,NoseB),Up1,Tone},{On(A,Head,NoseA),Up0,Tone});
            if(Cheeks&1)Facet(Id,On(A,Foot,Back),On(A,Foot,NoseA),On(A,Head,NoseA),On(A,Head,Back),Facing^Up0,Shade,Tone);
            if(Cheeks&2)Facet(Id,On(B,Foot,Back),On(B,Foot,NoseB),On(B,Head,NoseB),On(B,Head,Back),Up1^Facing,Shade,Tone);
        };
        for(int K=0;K<Count;++K)
        {
            const double A=K*Pitch-Swing,Mid=A+Pitch*.5;
            if(K==Count/2)
            {
                Cut(A,Mid,10.5,15.,-4.,52.,-5.,Gilt,1);
                Cut(Mid,A+Pitch,15.,10.5,-4.,52.,-5.,Gilt,2);
            }
            else if(K%2)Cut(A,A+Pitch,7.,7.,0.,36.,-5.,Sand,0);
            else Cut(A,A+Pitch,8.2,8.2,0.,36.,-6.,Cream,3);
        }
    }
    // Alternating long and short stones up one side of an opening.
    void Jamb(int Id,const FBay& F,double Edge,double Toward,double Top)
    {
        constexpr int Rows=5;
        const double Pitch=Top/Rows;
        for(int K=0;K<Rows;++K)
            Dress(Id,F,V(-2,Edge,K*Pitch+1.),V(6,Edge+Toward*(K%2?22.:35.),(K+1)*Pitch-1.),K%2?Sand:Cream);
    }
    // A few proud blocks break up a big wall. Cosmetic stream only.
    void Ashlar(int Id,const FBay& F,double Half,double Lo,double Hi,int Count,int Seed)
    {
        if(!Ornate)return;
        FRandomStream Mason(Seed);
        for(int K=0;K<Count;++K)
        {
            const double Wide=Mason.FRandRange(24.f,42.f),Y=Mason.FRandRange(float(Wide-Half),float(Half-Wide));
            const double Z=Lo+(Hi-Lo)*(K+Mason.FRandRange(.2f,.8f))/Count;
            Dress(Id,F,V(-3,Y-Wide,Z-13.),V(2,Y+Wide,Z+13.),K%3==0?Umber:Sand);
        }
    }
    void Banner(int Id,const FBay& F,double Top,double Half,double Drop,Paint Cloth)
    {
        if(!Ornate)return;
        constexpr int Folds=8;
        const V Facing=F.Turn.GetAxisX(),Along=F.Turn.GetAxisY();
        const Paint Crest=Gleam(Gilt),Deep=Lit(Gilt,.5);
        auto& Mesh=Kit.Art(Id);
        // How far the cloth stands out from the wall. Its folds open toward the tails.
        auto Fold=[](double T,double Lane){return 13.+5.*T*sin(5.1*T+1.4*Lane);};
        // The cloth from side to side. A seam is laid twice, once in either dye.
        static constexpr double Lanes[]={-1.,-.84,-.84,-.42,0.,.42,.84,.84,1.};
        Weave(Mesh,8,Folds,[&](int J,int K)
            {
                // The centre line is shorter, which cuts a swallow tail.
                const double T=double(K)/Folds,Lane=Lanes[J];
                return F.At(V(Fold(T,Lane),Lane*Half,Top-Drop*T*(1.-.18*T*(1.-FMath::Abs(Lane)))));
            },
            [&](int J,int K){return Lit(J<2 || J>6?Gilt:Cloth,.84+.2*K/Folds);},Facing);

        // A turned pole on two hooks holds it clear of the stone.
        const double End=Half+10.;
        Thrown(Id,F.At(V(13.,0.,Top+1.)),{{-End-3.,0.,Crest},{-End-1.6,3.2,Gilt},{-End+1.2,4.7,Crest},{-End+4.,3.4,Gilt},{-End+5.4,1.9,Deep},{-End+6.6,3.1,Gilt},
            {End-6.6,3.1,Gilt},{End-5.4,1.9,Deep},{End-4.,3.4,Gilt},{End-1.2,4.7,Crest},{End+1.6,3.2,Gilt},{End+3.,0.,Crest}},10,F.Turn*FQuat::FindBetweenNormals(V::UpVector,V::RightVector));
        for(const double S:{-1.,1.})
        {
            const double Y=S*(Half-7.);
            const FGirth Hook[]={{F.At(V(-1.,Y,Top+4.4)),2.2,2.6,Deep},{F.At(V(6.6,Y,Top+6.2)),1.9,2.1,Gilt},{F.At(V(12.8,Y,Top+6.4)),1.6,1.7,Crest},{F.At(V(17.,Y,Top+2.)),1.4,1.4,Gilt},
                {F.At(V(15.,Y,Top-2.8)),1.2,1.2,Gilt}};
            Grown(Mesh,Hook,Along,4);
        }

        // The sun is sewn on, so it follows the folds.
        const int First=Mesh.P.Num();
        Sun(Id,F,V(0.,0.,Top-Drop*.4),Half*.3,Half*.64,8,0.,2.*Pi,Cream,0.);
        for(int K=First;K<Mesh.P.Num();++K)
        {
            const V Spot=F.Turn.UnrotateVector(Kit.Heading.UnrotateVector(Mesh.P[K]-Kit.Origin)-F.Base);
            const double Lane=FMath::Clamp(Spot.Y/Half,-1.,1.),Length=(Top-Spot.Z)/Drop;
            double T=Length;
            for(int J=0;J<3;++J)T=Length/(1.-.18*T*(1.-FMath::Abs(Lane)));
            Mesh.P[K]+=Kit.Heading.RotateVector(Facing)*(Fold(T,Lane)+.5);
        }
    }

    // A continuous sill, broad merlons and firing gaps. The bay sits on the
    // walkway with its centre line down the middle of the parapet.
    void Battlement(int Id,const FBay& F,double Half,int Count,double Broad,double Sill=52.,double Top=138.)
    {
        Stone(Id,F,V(-14,-Half,0),V(14,Half,Sill),Ochre);
        Cap(Id,F,V(-17,-Half,Sill-6.),V(17,Half,Sill+1.),2.4,Cream);
        for(int K=0;K<Count;++K)
        {
            const double Y=Half*((2.*K+1.)/Count-1.),Reach=Broad*.5;
            Stone(Id,F,V(-14,Y-Reach,Sill),V(14,Y+Reach,Top),Ochre);
            Cap(Id,F,V(-19,Y-Reach-5.,Top-9.),V(19,Y+Reach+5.,Top+1.),3.,Cream);
            Gem(Id,F,V(14,Y,(Sill+Top)*.5-4.),14.,3.6,Copper);
        }
    }
    // Steep red tile cone. A broad plate makes the eave solid, then two turned
    // boxes step up inside the slope.
    void Cone(int Id,V Eave,double R,double H)
    {
        Kit.Block(Id,Eave+Lift(H*.04),V(R*.77,R*.77,H*.04));
        Kit.Block(Id,Eave+Lift(H*.19),V(R*.58,R*.58,H*.11),FQuat(V::UpVector,Eighth));
        Kit.Block(Id,Eave+Lift(H*.46),V(R*.34,R*.34,H*.16));
        if(!Ornate)return;
        constexpr int Courses=6,Steps=30,Ribs=10;
        // The eave is the widest curve of a tower and hangs just over the deck, so it turns in
        // shorter steps than the slope above. There is still a corner below every hip.
        const int Round=R>250.?60:50;
        const Paint Crest=Gleam(Gilt,.3),Deep=Lit(Gilt,.5);
        Kit.Art(Id).Lathe(Kit.At(Eave),0.,0.,0.,R,Teak,Round,0.,2.*Pi,Kit.Turn());
        // A gilded roll closes it, from the ceiling round to the lowest tiles. The part between
        // those two would never show and is not laid.
        Thrown(Id,Eave,{{.3,R-6.3,Deep},{-4.2,R-1.9,Lit(Gilt,.85)},{-3.1,R+4.1,Gilt},{2.5,R+6.5,Gilt},{7.6,R+3.3,Crest},{7.9,R-2.8,Deep}},Round);
        for(int K=0;K<Courses;++K)
        {
            // Every course is bright along its lip and dark where the next one laps it. The
            // three reds lie closer together than they were fired, for a pattern without
            // stripes. The second band closes the lip from below.
            const double T0=double(K)/Courses,T1=(K+1.)/Courses,Lip=H*T0,Rim=R*(1.-T0)+4.;
            const Paint Tone=Blend(TileA,K%3==0?TileA:K%3==1?TileB:TileC,.55);
            Course(Id,Eave,Lip,H*T1+3.,Rim,FMath::Max(3.,R*(1.-T1)-1.),Lit(Tone,1.1),Lit(Tone,.66),K?Steps:Round);
            if(K)Course(Id,Eave,Lip+1.6,Lip,Rim-6.5,Rim,Lit(Tone,.42),Lit(Tone,.72),Steps);
        }
        for(int K=0;K<Ribs;++K)
        {
            // A hip roll runs down to a gilded boss, and a joist lies under each of them.
            const double A=K*2.*Pi/Ribs;
            const V D=Compass(A),Low=Eave+D*(R+3.)+Lift(3.),High=Eave+D*4.+Lift(H+2.);
            Barrel(Id,Low,High,D+Lift(R/H),10.,4.,TileC,6,.92);
            Dish(Id,FBay(Low,FRotationMatrix::MakeFromXZ(Low-High,V::UpVector).ToQuat()),V(0),{{-4.,10.4,Deep},{1.4,11.2,Gilt},{4.6,8.,Crest},{6.4,0.,Crest}},12);
            Joist(Id,FBay(Eave,A),11.,R-5.,3.6,-6.5,Teak);
        }
        // A boss gathers the joists, and their ends lie just inside it. The finial above is
        // turned in one piece.
        Thrown(Id,Eave,{{-9.4,0.,Crest},{-8.9,6.,Gilt},{-7.2,11.6,Gilt},{-3.6,14.6,Crest},{.5,17.4,Gilt}},20);
        Thrown(Id,Eave,{{H-20.,20.5,Deep},{H-15.,21.,Gilt},{H-3.,13.6,Gilt},{H+2.,8.6,Deep},{H+4.,9.4,Deep},{H+9.,15.2,Gilt},{H+16.,17.,Gilt},{H+23.,14.6,Crest},{H+28.,8.4,Gilt},
            {H+31.,5.,Deep},{H+35.,8.2,Crest},{H+39.,5.,Deep},{H+62.,3.4,Gilt},{H+67.,5.6,Deep},{H+71.,8.6,Gilt},{H+77.,8.8,Crest},{H+82.,5.4,Crest},{H+85.,0.,Crest}},16);
    }

    // Index 0 is the -Y side, index 1 the +Y side.
    static double Way(int K){return K?1.:-1.;}
    int Court=INDEX_NONE,Lintel=INDEX_NONE,Loggia=INDEX_NONE,Balcony=INDEX_NONE;
    int Front[2]={},Flank[2]={},Rear[2]={},Column[2]={};
    int UpFront[2]={},UpFlank[2]={},UpRear[2]={},UpColumn[2]={};
    int Deck[4]={},Terrace[4]={},Vault[2]={};

    void Flag(int Id,double X0,double X1,double Y0,double Y1,double Z,Paint Tone)
    {
        const double A=FMath::Min(Y0,Y1),C=FMath::Max(Y0,Y1);
        Leaf(Id,V(X0,A,Z),V(X1,A,Z),V(X1,C,Z),V(X0,C,Z),Tone);
    }

    // The terrain is the ground floor. A buried footing carries flat paving
    // and stays 15 cm down, below the bots' ground survey.
    void Grounds()
    {
        Court=Kit.Panel(Part::Masonry);
        Kit.Block(Court,V(300,0,-34),V(480,480,19));
        if(!Ornate)return;
        const Paint Paving(0xd3a067,.9f),Pale(0xecc98d,.88f),Clay(0xb86a4c,.9f),Carpet(0xbd4442,.93f);
        auto& Mesh=Kit.Art(Court);
        const V Heart(300,0,0),Middle=Kit.At(Heart);
        Mesh.Lathe(Middle,.9,.9,560.,0.,Paving,72);
        Mesh.Lathe(Middle,1.5,1.5,558.,538.,Lagoon,72);
        Mesh.Lathe(Middle,2.,2.,163.,146.,Copper,48);
        for(int K=0;K<16;++K)
        {
            const double A=K*Pi/8.,Tip=K%2?410.:528.;
            auto Spot=[&](double R,double Aside){return Heart+Compass(A+Aside)*R+Lift(1.6);};
            Leaf(Court,Spot(160.,0.),Spot(238.,-.112),Spot(Tip,0.),Spot(238.,.112),K%2?Clay:Pale);
        }
        Flag(Court,838,1424,-104,104,1.1,Paving);
        Flag(Court,-470,-238,-104,104,1.1,Paving);
        Flag(Court,108,292,500,905,1.1,Paving);
        Flag(Court,-1335,-1150,-512,-328,1.1,Paving);
        Flag(Court,-1150,-470,-565,565,.8,Clay);
        Flag(Court,-930,-470,-92,92,1.4,Carpet);
        Flag(Court,-930,-924,-86,86,1.9,Gilt);
        for(double S:{-1.,1.})
        {
            Flag(Court,838,1424,S*94,S*104,1.7,Pale);
            Flag(Court,-930,-470,S*80,S*86,1.9,Gilt);
            const V Below=Kit.At(V(710,S*700,0));
            Mesh.Lathe(Below,.9,.9,233.,0.,Clay,8,Eighth*.5,Eighth*.5+2.*Pi,Kit.Turn());
            Mesh.Lathe(Below,1.5,1.5,122.,111.,Gilt,40);
        }
    }

    // Alternating stones around an outside corner of the keep.
    void Corner(int Id,double S,double Lo,double Hi)
    {
        if(!Ornate)return;
        constexpr int Rows=5;
        const double Pitch=(Hi-Lo)/Rows;
        for(int K=0;K<Rows;++K)
        {
            const double Long=K%2?26.:46.,Deep=K%2?46.:26.;
            const V From(-1196,S*611,Lo+K*Pitch+1.),To(-1190+Long,S*(605-Deep),Lo+(K+1)*Pitch-1.);
            Kit.Box(Id,(From+To)*.5,((To-From)*.5).GetAbs(),K%2?Sand:Cream);
        }
    }

    void KeepBase()
    {
        for(int K:{0,1})
        {
            const double S=Way(K);
            Front[K]=Kit.Panel(Part::Masonry);
            Mass(Front[K],V(-470,S*115,-40),V(-430,S*605,306),Ochre);
            Flank[K]=Kit.Panel(Part::Masonry);
            Mass(Flank[K],V(-1190,S*565,-40),V(-470,S*605,306),Ochre);
            Column[K]=Kit.Panel(Part::Masonry);
            Mass(Column[K],V(-776,S*190-26,-40),V(-724,S*190+26,306),Sand);
        }
        Lintel=Kit.Panel(Part::Masonry);
        Mass(Lintel,V(-470,-115,262),V(-430,115,306),Ochre);
        for(int K:{0,1})Kit.RestOn(Lintel,Front[K]);
        // The postern is beside the foot of the inner stair.
        Rear[0]=Kit.Panel(Part::Masonry);
        Mass(Rear[0],V(-1190,-565,-40),V(-1150,-520,306),Ochre);
        Mass(Rear[0],V(-1190,-520,262),V(-1150,-320,306),Ochre);
        Rear[1]=Kit.Panel(Part::Masonry);
        Mass(Rear[1],V(-1190,-320,-40),V(-1150,565,306),Ochre);
        if(!Ornate)return;

        const FBay Door(V(-430,0,0),0.),Hall(V(-470,0,0),Pi);
        const FBay Lane(V(-1190,-420,0),Pi),Inner(V(-1150,-420,0),0.);
        Arch(Lintel,Door,115,238,262);
        Arch(Lintel,Hall,115,238,262);
        Arch(Rear[0],Lane,100,238,262);
        Arch(Rear[0],Inner,100,238,262);
        Jamb(Rear[0],Lane,100,1,236);
        Jamb(Rear[1],Lane,-100,-1,236);
        for(int K:{0,1})
        {
            const double S=Way(K);
            Jamb(Front[K],Door,S*115,S,236);
            Jamb(Front[K],Hall,-S*115,-S,236);
            const FBay Side(V(-945,S*605,0),S*Pi*.5),Room(V(-810,S*565,0),-S*Pi*.5);
            // They meet those of the rear wall in a mitre.
            Courses(Flank[K],Side,-245,245,S<0.?1.:0.,S>0.?1.:0.);
            Ashlar(Flank[K],Side,205,62,280,6,771+K);
            Corner(Flank[K],S,46,290);
            Dress(Flank[K],Room,V(-2,-340,0),V(4,340,64),Teak);
            Dress(Flank[K],Room,V(-2,-340,64),V(6,340,70),Gilt);
            for(double X:{-1062.,-842.})
            {
                Window(Flank[K],FBay(V(X,S*605,0),S*Pi*.5),128,30,82,false);
                Window(Flank[K],FBay(V(X,S*565,0),-S*Pi*.5),128,30,82,false);
            }
            Sconce(Flank[K],FBay(V(-950,S*565,0),-S*Pi*.5),0.,15);
            Sconce(Front[K],FBay(V(-470,S*300,0),Pi),0.,15);
            Pillar(Column[K],V(-750,S*190,0),26.,258.,268.);
        }
        const FBay Back(V(-1190,122,0),Pi);
        Courses(Rear[1],Back,-483,442,1.,0.);
        Ashlar(Rear[1],Back,380,62,280,9,773);
        for(double Y:{-90.,170.,430.})Window(Rear[1],FBay(V(-1190,Y,0),Pi),128,30,82,false);
        Ledge(Rear[0],FBay(V(-1190,-542,0),Pi),-22,63,-40,Plinth,Umber,0.,1.);
        Ledge(Rear[0],FBay(V(-1190,-460,0),Pi),-140,145,292,Torus,Cream,0.,1.);
    }
    // The trim of a square pillar: a broad foot, a gilded collar and a capital that swells
    // out of its narrow neck. Half is half its breadth. Collar and Crown are heights on it.
    void Pillar(int Id,V Foot,double Half,double Collar,double Crown)
    {
        if(!Ornate)return;
        Cornice(Id,Foot,4,0.,Half,Socle,Umber);
        Cornice(Id,Foot+Lift(Collar),4,0.,Half,Bead,Gilt);
        Cornice(Id,Foot+Lift(Crown),4,0.,Half,Capital,Cream);
    }

    void KeepGallery()
    {
        for(int K:{0,1})
        {
            const double S=Way(K);
            Deck[K]=Kit.Panel(Part::Floor);
            Mass(Deck[K],V(-955,0,306),V(-432,S*603,RampartZ),Teak);
            Kit.RestOn(Deck[K],Front[K]);
            Kit.RestOn(Deck[K],Flank[K]);
            Kit.RestOn(Deck[K],Column[K]);
        }
        // The stair well lies between the two rear floors.
        Deck[2]=Kit.Panel(Part::Floor);
        Mass(Deck[2],V(-1170,-603,306),V(-955,-200,RampartZ),Teak);
        Kit.RestOn(Deck[2],Flank[0]);
        Kit.RestOn(Deck[2],Rear[0]);
        Kit.RestOn(Deck[2],Rear[1]);
        Deck[3]=Kit.Panel(Part::Floor);
        Mass(Deck[3],V(-1170,210,306),V(-955,603,RampartZ),Teak);
        Kit.RestOn(Deck[3],Flank[1]);
        Kit.RestOn(Deck[3],Rear[1]);
        for(int K:{0,1})
        {
            const double S=Way(K);
            UpFront[K]=Kit.Panel(Part::Masonry);
            Mass(UpFront[K],V(-470,S*110,306),V(-430,S*605,656),Ochre);
            Kit.RestOn(UpFront[K],Front[K]);
            Kit.RestOn(UpFront[K],Deck[K]);
            // The side wall includes the lintel of the door to the ramparts.
            UpFlank[K]=Kit.Panel(Part::Masonry);
            Mass(UpFlank[K],V(-1190,S*565,306),V(-660,S*605,684),Ochre);
            Mass(UpFlank[K],V(-660,S*565,592),V(-470,S*605,684),Ochre);
            Kit.RestOn(UpFlank[K],Flank[K]);
            Kit.RestOn(UpFlank[K],Deck[K]);
            UpRear[K]=Kit.Panel(Part::Masonry);
            Mass(UpRear[K],V(-1190,0,306),V(-1150,S*565,656),Ochre);
            Kit.RestOn(UpRear[K],Rear[1]);
            Kit.RestOn(UpRear[K],K?Deck[3]:Rear[0]);
            UpColumn[K]=Kit.Panel(Part::Masonry);
            Mass(UpColumn[K],V(-776,S*190-26,RampartZ),V(-724,S*190+26,656),Sand);
            Kit.RestOn(UpColumn[K],Deck[K]);
        }
        Loggia=Kit.Panel(Part::Masonry);
        Mass(Loggia,V(-470,-110,592),V(-430,110,656),Ochre);
        for(int K:{0,1})Kit.RestOn(Loggia,UpFront[K]);
        // A balcony between the two courtyard flights, with a solid parapet.
        Balcony=Kit.Panel(Part::Floor);
        Mass(Balcony,V(-432,-140,306),V(-262,140,RampartZ),Cream);
        for(int K:{0,1})Kit.RestOn(Balcony,Front[K]);
        const int Rail=Kit.Panel(Part::Masonry);
        Mass(Rail,V(-284,-140,RampartZ),V(-262,140,428),Ochre);
        for(int K:{0,1})Mass(Rail,V(-430,Way(K)*118,RampartZ),V(-284,Way(K)*140,428),Ochre);
        Kit.RestOn(Rail,Balcony);
        if(!Ornate)return;

        const FBay Brow(V(-262,0,RampartZ),0.),Under(V(-430,0,0),0.);
        const FBay View(V(-430,0,RampartZ),0.),Inside(V(-470,0,RampartZ),Pi);
        Sun(Rail,Brow,V(0,0,47),25,42,12);
        Cap(Rail,Brow,V(-26,-145,93),V(5,145,103),2.6,Copper);
        Arch(Loggia,View,110,236,262);
        Arch(Loggia,Inside,110,236,262);
        for(int K:{0,1})
        {
            const double S=Way(K);
            Cap(Rail,Brow,V(-168,S*113,93),V(-26,S*145,102),2.6,Copper);
            Console(Balcony,Under,S*128.);
            Pendant(Balcony,V(-296,S*98,306),15);

            const FBay Face(V(-430,S*372,RampartZ),0.),Room(V(-470,S*372,RampartZ),Pi);
            Window(UpFront[K],Face,98,46,100,true);
            Window(UpFront[K],Room,98,46,100,false);
            Ledge(UpFront[K],Face,S<0.?-233.:-230.,S<0.?230.:233.,-23.5,Fillet,Cream);
            Ledge(UpFront[K],Face,S<0.?-233.:-262.,S<0.?262.:233.,313,Fillet,Cream);
            Jamb(UpFront[K],View,S*110,S,234);
            Banner(UpFront[K],FBay(V(-430,S*197,RampartZ),0.),278,33,190,Coral);

            const FBay Porch(V(-565,S*605,RampartZ),S*Pi*.5),Exit(V(-565,S*565,RampartZ),-S*Pi*.5);
            Arch(UpFlank[K],Porch,95,236,262);
            Arch(UpFlank[K],Exit,95,236,262);
            Jamb(UpFlank[K],Porch,S*95,S,234);
            Jamb(UpFront[K],Porch,-S*95,-S,234);
            Sconce(UpFlank[K],FBay(V(-716,S*605,RampartZ),S*Pi*.5),0.,15);
            const FBay Panelling(V(-905,S*565,RampartZ),-S*Pi*.5);
            Dress(UpFlank[K],Panelling,V(-2,-244,0),V(4,244,60),Lagoon);
            Dress(UpFlank[K],Panelling,V(-2,-244,60),V(6,244,66),Gilt);
            for(double X:{-1060.,-860.})
            {
                Window(UpFlank[K],FBay(V(X,S*605,RampartZ),S*Pi*.5),96,32,84,true);
                Window(UpFlank[K],FBay(V(X,S*565,RampartZ),-S*Pi*.5),96,32,84,false);
            }
            Corner(UpFlank[K],S,332,652);
            for(double Y:{150.,400.})Window(UpRear[K],FBay(V(-1190,S*Y,RampartZ),Pi),96,32,84,true);
            Ashlar(UpRear[K],FBay(V(-1190,S*280,RampartZ),Pi),240,12,310,5,781+K);

            Pillar(UpColumn[K],V(-750,S*190,RampartZ),26.,268.,288.);

            // Carpet, exposed joists and a gilded edge around the well.
            Flag(Deck[K],-850,-500,0,S*150,331,Lagoon);
            Flag(Deck[K],-850,-500,S*137,S*143,331.6,Gilt);
            for(double Y:{190.,400.})
                Dress(Deck[K],FBay(V(-712,S*Y,0),0.),V(-235,-8,290),V(240,8,307),Umber);
            Dress(Deck[K],FBay(V(-955,0,RampartZ),0.),V(-3,0,-2),V(5,K?210:-200,4),Gilt);
        }
    }
    // A carved bracket under the balcony. It sweeps out from the wall and rolls up in front.
    void Console(int Id,const FBay& F,double Y)
    {
        if(!Ornate)return;
        constexpr int Last=9;
        constexpr double Half=9.;
        static constexpr double Sweep[Last+1][2]={{-1.,238.},{11.,239.2},{23.,243.},{34.,249.4},{45.,257.6},{57.,266.},{70.,273.},{84.,278.4},{98.,281.6},{112.,283.}};
        const V Facing=F.Turn.GetAxisX();
        auto& Mesh=Kit.Art(Id);
        auto On=[&](int J,double Side,bool Top){return F.At(V(Sweep[J][0],Y+Half*Side,Top?306.5:Sweep[J][1]));};
        Weave(Mesh,Last,1,[&](int J,int I){return On(J,2*I-1,false);},[&](int J,int){return Lit(Sand,.64+.03*J);},V(0.,0.,-1.));
        for(const double S:{-1.,1.})
            Weave(Mesh,Last,1,[&](int J,int I){return On(J,S,I>0);},[&](int J,int I){return Lit(Sand,I?.98:.76+.02*J);},F.Turn.RotateVector(V(0.,S,0.)));
        Facet(Id,On(Last,-1.,false),On(Last,1.,false),On(Last,1.,true),On(Last,-1.,true),Facing,Sand,Sand);
        // The scroll is turned across it, with a gilded eye at either end.
        const Paint Deep=Lit(Sand,.6),Pale=Lit(Sand,1.06),Eye=Gleam(Gilt);
        Thrown(Id,F.At(V(106.,Y,291.)),{{-Half-3.6,0.,Eye},{-Half-3.,3.,Gilt},{-Half-1.4,4.,Lit(Gilt,.5)},{-Half-1.4,4.,Deep},{-Half-1.6,8.6,Sand},{-Half-.4,11.4,Pale},{1.-Half,11.8,Sand},{0.,10.4,Deep},
            {Half-1.,11.8,Sand},{Half+.4,11.4,Pale},{Half+1.6,8.6,Sand},{Half+1.4,4.,Deep},{Half+1.4,4.,Lit(Gilt,.5)},{Half+3.,3.,Gilt},{Half+3.6,0.,Eye}},16,
            F.Turn*FQuat::FindBetweenNormals(V::UpVector,V::RightVector));
    }

    int Wing[2]={};
    // Long tapering tiles run down each slope. The capped ends make a bright
    // scalloped eave that still reads from the drop.
    void Tiles(int Id,double S,double Fall)
    {
        if(!Ornate)return;
        constexpr int Lanes=19,Courses=3;
        const V Normal(0,S*Fall*.732,.681);
        for(int K=0;K<Lanes;++K)
        {
            const double X=-1185.+750.*K/(Lanes-1);
            const V Eave(X,S*(500.+134.*Fall),677.),Ridge(X,S*500.,821.);
            for(int J=0;J<Courses;++J)
            {
                const int Mix=(K*7+J*3+(S>0?1:0)+(Fall>0?2:0))%5;
                // The lowest one draws the scallops of the eave, and is rounder than the rest.
                Barrel(Id,FMath::Lerp(Eave,Ridge,double(J)/Courses),FMath::Lerp(Eave,Ridge,(J+1.06)/Courses),
                    Normal,21.5,17.,Mix==0?TileB:Mix==3?TileC:TileA,J?6:8);
            }
            // A domed disc closes its end, with the same corners.
            static constexpr double Dome[][3]={{21.5,0.,.78},{15.,2.8,.96},{0.,4.,1.06}};
            const V Down=(Eave-Ridge).GetSafeNormal();
            Weave(Kit.Art(Id),2,8,[&](int J,int I)
                {
                    const double A=I*Pi/8.;
                    return Eave+V(Dome[J][0]*cos(A),0.,0.)+Normal*(Dome[J][0]*sin(A))+Down*Dome[J][1];
                },
                [&](int J,int){return Lit(Sand,Dome[J][2]);},Down);
        }
    }
    void KeepTerrace()
    {
        // 47 degrees is too steep to stand on. The wings shelter the terrace
        // on both sides without becoming another floor.
        constexpr double Slope=.82137;
        for(int K:{0,1})
        {
            const double S=Way(K);
            Terrace[K]=Kit.Panel(Part::Floor);
            Mass(Terrace[K],V(-955,0,656),V(-424,S*370,TerraceZ),Sand);
            Kit.RestOn(Terrace[K],UpFront[K]);
            Kit.RestOn(Terrace[K],UpColumn[K]);
            Terrace[K+2]=Kit.Panel(Part::Floor);
            Mass(Terrace[K+2],V(-1190,S*370,656),V(-955,K?230:-180,TerraceZ),Sand);
            Kit.RestOn(Terrace[K+2],UpRear[K]);
            Kit.RestOn(Terrace[K+2],Terrace[K]);

            Wing[K]=Kit.Panel(Part::Roof);
            Kit.Solid(Wing[K],V(-810,S*561.1,742.6),V(395,98.4,8),TileC,FQuat(V::ForwardVector,-S*Slope));
            Kit.Solid(Wing[K],V(-810,S*438.9,742.6),V(395,98.4,8),TileC,FQuat(V::ForwardVector,S*Slope));
            Mass(Wing[K],V(-1200,S*420,656),V(-420,S*580,730),Ochre);
            Kit.RestOn(Wing[K],UpFlank[K]);
            Kit.RestOn(Wing[K],UpFront[K]);
            Kit.RestOn(Wing[K],UpRear[K]);

            const int Before=Kit.Panel(Part::Masonry);
            Battlement(Before,FBay(V(-446,S*275,TerraceZ),0.),91,1,84);
            Kit.RestOn(Before,Terrace[K]);
            const int Behind=Kit.Panel(Part::Masonry);
            Battlement(Behind,FBay(V(-1178,S*183,656),Pi),183,2,84,76,162);
            Kit.RestOn(Behind,UpRear[K]);
            if(!Ornate)continue;

            Tiles(Wing[K],S,1.);
            Tiles(Wing[K],S,-1.);
            // Ten lapped tiles ride on the ridge, level with the eye from the terrace. The slopes
            // meet inside their sweep. The lip of the first one lies in the gilded ball.
            for(int J=0;J<10;++J)
                Barrel(Wing[K],V(-1214.+80.8*J,S*500,824),V(-1214.+80.8*(J+1.05),S*500,824),V::UpVector,21.,18.,J%2?TileB:TileA,10,.72,Pi*.66,J?3.8:0.);
            for(double End:{-1.,1.})
            {
                const FBay Gable(V(End>0?-418.:-1202.,S*500,0),End>0?0.:Pi);
                Leaf(Wing[K],Gable.At(V(0,-124,652)),Gable.At(V(0,124,652)),Gable.At(V(0,130,678)),Gable.At(V(0,-130,678)),Sand);
                Shard(Wing[K],Gable.At(V(0,-130,678)),Gable.At(V(0,130,678)),Gable.At(V(0,0,814)),Sand);
                for(double Side:{-1.,1.})
                {
                    // Each rod is rounded over at the eave, and runs into the ball at the ridge.
                    const V Low=Gable.At(V(8,Side*140,672)),High=Gable.At(V(8,0,824));
                    Thrown(Wing[K],Low,{{-2.8,0.,Lit(Copper,.8)},{-1.4,5.8,Copper},{2.4,8.,Copper},{(High-Low).Size(),8.,Copper}},12,
                        FQuat::FindBetweenNormals(V::UpVector,(High-Low).GetSafeNormal()));
                }
                Sun(Wing[K],Gable,V(0,0,722),27,End>0?46:38,12);
                // A gilded ball closes the ridge, on a collar of its own that shuts on the tiles.
                const Paint Crest=Gleam(Gilt,.3),Deep=Lit(Gilt,.5);
                Dish(Wing[K],Gable,V(0,0,828),{{-9.,14.4,Deep},{-9.,21.6,Deep},{-7.,23.6,Gilt},{-2.,23.6,Crest},{0.,21.,Deep},{3.,21.4,Deep},{9.,23.8,Gilt},{16.,24.4,Gilt},
                    {24.,22.6,Crest},{31.,18.2,Gilt},{37.,10.8,Gilt},{40.,0.,Crest}},22);
            }
            // The sundial ring is split along the joint between the floors.
            Kit.Art(Terrace[K]).Lathe(Kit.At(V(-610,0,0)),681.,681.,114.,103.,Gilt,24,K?0.:-Pi,K?Pi:0.,Kit.Turn());
            Kit.Art(Terrace[K]).Lathe(Kit.At(V(-610,0,0)),680.6,680.6,103.,0.,Clayware(),24,K?0.:-Pi,K?Pi:0.,Kit.Turn());
            Dress(Terrace[K],FBay(V(-955,0,TerraceZ),0.),V(-3,0,-2),V(6,K?230:-180,5),Gilt);
            Dress(Terrace[K],FBay(V(-424,0,656),0.),V(-2,0,5),V(7,S*370,17),Gilt);
        }
        Dress(Terrace[2],FBay(V(-1052,-180,TerraceZ),0.),V(-98,-6,-2),V(97,3,5),Gilt);
    }
    static Paint Clayware(){return Paint(0xc27a52,.9f);}

    // The movement is visible from the bell terrace. A wheel has a
    // bevel round both sides, swept spokes and a turned brass arbor.
    // All four faces of the rim use the same pitches, right down to
    // the small flats on each side of a tooth.
    void Gear(int Id,const FBay& F,V At,double R,int Teeth,double Phase,Paint Tone)
    {
        const double Pitch=2.*Pi/Teeth,Bore=.72*R;
        const V Facing=F.Turn.GetAxisX(),Centre=F.At(At);
        const Paint Shade=Lit(Tone,.62),Pale=Gleam(Tone,.31);
        static constexpr double Tooth[][2]={{-.29,-2.4},{-.23,-1.5},{-.157,6.8},{-.12,7.6},
            {.12,7.6},{.157,6.8},{.23,-1.5},{.29,-2.4}};
        constexpr int Stations=UE_ARRAY_COUNT(Tooth);
        auto On=[&](int K,double X,double In,bool Hole=false)
        {
            const double A=Phase+(K/Stations+Tooth[K%Stations][0])*Pitch;
            const double Radius=Hole?Bore+In:R+Tooth[K%Stations][1]-In;
            return F.At(At+V(X,Radius*sin(A),Radius*cos(A)));
        };
        for(int K=0;K<Teeth*Stations;++K)
        {
            const int Next=K+1;
            const V Out=Facing^(On(Next,0.,0.)-On(K,0.,0.));
            Facet(Id,On(K,-3.4,0.),On(Next,-3.4,0.),On(Next,3.4,0.),On(K,3.4,0.),Out,Shade,Tone);
            Facet(Id,On(K,-3.4,0.,true),On(Next,-3.4,0.,true),On(Next,3.4,0.,true),On(K,3.4,0.,true),
                Centre-On(K,0.,0.,true),Shade,Shade);
            for(double S:{-1.,1.})
            {
                const double X=S*4.6;
                Facet(Id,On(K,3.4*S,0.),On(Next,3.4*S,0.),On(Next,X,.96),On(K,X,.96),Facing*S,Tone,Pale);
                Facet(Id,On(K,X,.96),On(Next,X,.96),On(Next,X,.9,true),On(K,X,.9,true),Facing*S,Pale,Tone);
                Facet(Id,On(K,X,.9,true),On(Next,X,.9,true),On(Next,3.4*S,0.,true),On(K,3.4*S,0.,true),Facing*S,Tone,Shade);
            }
        }
        for(int K=0;K<5;++K)
        {
            const double A=Phase+K*.4*Pi;
            auto Radial=[&](double T,double Bend)
            {
                return F.At(At+V(0.,T*R*sin(A+Bend),T*R*cos(A+Bend)));
            };
            const FGirth Spoke[]={{Radial(.23,0.),3.6,.116*R,Shade},{Radial(.36,.076),3.2,.092*R,Tone},
                {Radial(.49,.116),3.,.075*R,Pale},{Radial(.62,.092),3.2,.08*R,Tone},{Radial(.79,0.),3.5,.112*R,Shade}};
            Grown(Kit.Art(Id),Spoke,Facing,8);
            for(double S:{-1.,1.})
            {
                const FBay CapSide(Centre+Facing*(S*4.6),F.Turn*FQuat(V::UpVector,S>0.?0.:Pi));
                Dish(Id,CapSide,V(0,S*(Bore+2.9)*sin(A),(Bore+2.9)*cos(A)),
                    {{-.4,1.88,Bronze},{.54,1.94,Gilt},{1.24,1.43,GoldLeaf},{1.5,0.,GoldLeaf}},8);
            }
        }
        Dish(Id,F,At,{{-12.,0.,Turquoise},{-11.,.14*R,Copper},{-9.,.19*R,Peacock},{-8.,.25*R,Gilt},
            {-6.4,.31*R,GoldLeaf},{-4.,.32*R,Bronze},{4.,.32*R,Bronze},{6.4,.31*R,GoldLeaf},
            {8.,.25*R,Gilt},{9.,.19*R,Peacock},{11.,.14*R,Copper},{12.,0.,Turquoise}},24);
    }

    void Movement(int Id,V Core)
    {
        const FBay Works(Core,0.);
        // Set a tooth of the large wheel opposite a space on the small
        // one, along the true line between the two axles.
        const double Phase=atan2(-3.,75.);
        Gear(Id,Works,V(0,-52,1003),40,12,Phase,Gilt);
        Gear(Id,Works,V(0,23,1006),28,8,Phase+Pi/8.,Copper);
        // A fork straddles the pinion, so neither arm cuts the teeth.
        const V Bob(0.,42.,952.);
        for(double S:{-1.,1.})
        {
            const V Offset(9.*S,0,0);
            const FGirth Fork[]={{Core+Bob+Offset,2.2,3.5,Bronze},{Core+V(0,39,967)+Offset,2.4,2.6,Gilt},
                {Core+V(0,30,989)+Offset,1.8,1.96,GoldLeaf},{Core+V(0,23,1006)+Offset,2.2,3.2,Bronze}};
            Grown(Kit.Art(Id),Fork,V::ForwardVector,8);
        }
        Dish(Id,Works,Bob,{{-12.,0.,Alabaster},{-10.8,7.2,Glow},{-8.,12.2,Ember},{-7.,13.2,Bronze},
            {-7.6,15.4,Gilt},{-6.,17.6,GoldLeaf},{-3.8,18.,Gilt},{0.,18.5,Peacock},
            {3.8,18.,Gilt},{6.,17.6,GoldLeaf},{7.6,15.4,Gilt},{7.,13.2,Bronze},
            {8.,12.2,Ember},{10.8,7.2,Glow},{12.,0.,Alabaster}},32);

        // The underside of the case echoes the sundial in the terrace.
        // The open middle leaves the wheel bearings visible.
        Thrown(Id,Core,{{1011.,96.,Bronze},{1007.,95.6,Peacock},{1004.,97.,Gilt},{1003.2,99.8,GoldLeaf},
            {1005.,102.,Peacock},{1005.,110.6,Lagoon},{1003.2,113.6,Gilt},{1004.,116.,GoldLeaf},{1007.,117.,Bronze},{1011.,117.,Teak}},64);
        const FBay Under(Core+Lift(1005.),FRotationMatrix::MakeFromXZ(V::DownVector,V::ForwardVector).ToQuat());
        for(int K=0;K<24;++K)
        {
            const double A=K*Pi/12.;
            Gem(Id,Under,V(0,106.*sin(A),106.*cos(A)),K%3?2.8:4.,1.8,K%3?GoldLeaf:Turquoise);
        }
    }

    // Blue enamel in a bevelled seat. A mark is a tapered stroke in the
    // dial plane. The bevel runs back into the glass on all four sides.
    void ClockStroke(int Id,const FBay& F,V From,V To,double Foot,double Head,double High,Paint Tone)
    {
        const V X=F.Turn.GetAxisX(),Run=(To-From).GetSafeNormal(),Side=V::ForwardVector^Run;
        const double Edge=.44;
        const V Top[]={From-Side*Foot,To-Side*Head,To+Side*Head,From+Side*Foot};
        const V Lip[]={From-Side*(Foot+Edge)-Run*Edge,To-Side*(Head+Edge)+Run*Edge,
            To+Side*(Head+Edge)+Run*Edge,From+Side*(Foot+Edge)-Run*Edge};
        auto Face=[&](int K){return F.At(Top[K]+V(High,0,0));};
        auto Low=[&](int K){return F.At(Lip[K]+V(High-4.8,0,0));};
        Facet(Id,Face(0),Face(1),Face(2),Face(3),X,Tone,Gleam(Tone,.065));
        for(int K=0;K<4;++K)
        {
            const int Next=(K+1)%4;
            const V Across=F.Turn.RotateVector((Top[Next]-Top[K])^V::ForwardVector);
            Facet(Id,Low(K),Low(Next),Face(Next),Face(K),Across,Bronze,Tone);
        }
    }

    // The chapter ring and the upright Roman quarters. On a face
    // seen from outside, positive Y runs to the reader's left.
    void Hours(int Id,const FBay& F)
    {
        for(int K=0;K<60;++K)
        {
            const double A=Pi*K/30.;
            const V D(0.,cos(A),sin(A));
            if(K%5)ClockStroke(Id,F,D*77.4,D*81.2,.66,.84,9.6,Peacock);
            else
            {
                const bool Quarter=K%15==0;
                ClockStroke(Id,F,D*(Quarter?66.:69.),D*81.6,Quarter?1.8:1.1,Quarter?4.6:3.2,10.8,BlueSteel);
                Dish(Id,F,D*96.,{{8.,3.6,Bronze},{10.4,3.9,GoldLeaf},{11.2,3.,Gilt},{12.,2.5,Quarter?Turquoise:GoldLeaf},{12.8,0.,Alabaster}},8);
            }
        }
        auto Stroke=[&](double Y,double Z,double A,double B,double High=11.8)
        {
            ClockStroke(Id,F,V(0,Y+A,Z-7.),V(0,Y+B,Z+7.),1.46,1.34,High,BlueSteel);
        };
        auto Cross=[&](double Y,double Z)
        {
            Stroke(Y,Z,-4.8,4.8);
            Stroke(Y,Z,4.8,-4.8,12.2);
        };
        Cross(6.,54.);
        Stroke(-4.,54.,0.,0.);
        Stroke(-9.8,54.,0.,0.);
        for(double Y:{-60.,-54.,-48.})Stroke(Y,0.,0.,0.);
        Stroke(3.,-54.,.5,5.);
        Stroke(3.,-54.,-.5,-5.,12.2);
        Stroke(-6.,-54.,0.,0.);
        Stroke(60.,0.,0.,0.);
        Cross(49.6,0.);
    }

    // Two separate arbors hold the hands at ten past ten. A small
    // balance projects behind the boss at the tail of each hand.
    void Hands(int Id,const FBay& F)
    {
        const V X=F.Turn.GetAxisX();
        for(bool Minute:{false,true})
        {
            const double A=Minute?-Pi/3.:Pi*11./36.,Long=Minute?71.:47.,Wide=Minute?4.6:6.2;
            const V D=F.Turn.RotateVector(V(0.,sin(A),cos(A)));
            const V Centre=F.Base+X*(Minute?20.2:15.2);
            const FGirth Needle[]={{Centre-D*23.,0.,0.,BlueSteel},{Centre-D*18.,Wide*.84,1.65,Peacock},
                {Centre-D*12.,Wide*.72,1.9,BlueSteel},{Centre+D*(Long*.34),Wide*.64,2.,BlueSteel},
                {Centre+D*(Long*.62),Wide*1.32,2.2,Navy},{Centre+D*(Long*.81),Wide*.67,1.74,BlueSteel},
                {Centre+D*Long,0.,0.,BlueSteel}};
            Grown(Kit.Art(Id),Needle,X^D,6);
            Blade(Id,Centre+D*(Long*.45),Centre+D*(Long*.85),X,1.22,
                {{0.,.2,1.8},{.41,.39*Wide,3.25},{1.,.18,1.45}},Bronze,GoldLeaf);
        }
        Dish(Id,F,V(0),{{9.6,10.4,Bronze},{13.,11.8,GoldLeaf},{21.4,11.8,Gilt},{23.6,10.6,GoldLeaf},
            {24.,8.6,Bronze},{23.6,7.2,Peacock},{25.2,6.8,Copper},{27.4,4.5,Turquoise},{28.,0.,Alabaster}},24);
    }

    // The shell of each ray swells away from the masonry, with one
    // side in shade and a streak of burnished gold along the fold.
    void ClockFace(int Id,const FBay& F)
    {
        for(int K=0;K<12;++K)
        {
            const double A=Pi*K/6.,Long=K%2?132.:148.;
            const V D(0.,cos(A),sin(A)),Side=V::ForwardVector^D;
            Weave(Kit.Art(Id),5,6,[&](int J,int I)
            {
                static constexpr double At[]={0.,.17,.43,.67,.88,1.},Wide[]={19.6,18.,13.7,8.,3.,.7};
                static constexpr double Rise[]={7.8,10.4,9.,6.,3.8,.46},Curve[]={0.,.42,.74,1.,.86,.52,0.};
                const double T=At[J],Sweep=K%2?3.1*sin(T*Pi):0.;
                return F.At(D*FMath::Lerp(98.,Long,T)+Side*(Wide[J]*(I/3.-1.)+Sweep)+V(Rise[J]*Curve[I]-.52,0,0));
            },[&](int J,int I)
            {
                const Paint Face=I==3?GoldLeaf:I<3?Lit(Gilt,.72):Gilt;
                return Blend(Face,Bronze,J==0?.52:I%6==0?.74:.02);
            },F.Turn.GetAxisX());
        }
        // The rounded outer moulding holds an azure channel studded
        // at each hour. The inner bead casts a fine shadow on the glass.
        Dish(Id,F,V(0),{{-.9,103.2,Bronze},{3.4,106.,Bronze},{7.6,105.3,Gilt},{10.6,102.6,GoldLeaf},{11.2,100.2,Gilt},
            {9.2,99.,Bronze},{8.7,97.6,Peacock},{8.7,94.,Copper},{9.4,92.,Peacock},{11.6,90.8,Gilt},
            {12.1,89.,GoldLeaf},{11.,87.,Gilt},{7.,85.,Bronze}},72);
        Dish(Id,F,V(0),{{7.,85.,Glow},{7.8,78.,Gleam(Glow,.56)},{8.6,68.,Alabaster},
            {8.9,65.4,Alabaster},{9.,64.,Gilt},{9.1,62.6,Alabaster},{9.9,37.,Burn(Gleam(Glow,.65),.7)},{10.6,0.,Alabaster}},72);
        Hours(Id,F);
        Hands(Id,F);
    }

    // On the terrace the reeds are pale cut stone. Upstairs they
    // repeat in patinated copper. The folds stay within the width of
    // their pier and die into the foot and capital.
    void ClockPier(int Id,V Foot,bool High)
    {
        if(High)
        {
            static constexpr double Boot[][2]={{-.6,24.},{1.4,22.4},{2.2,18.},{3.8,15.2},{5.2,12.6},{5.2,9.},{4.6,5.},{4.6,-.8}};
            static constexpr double Head[][2]={{6.,.8},{6.,-7.},{4.4,-11.},{2.4,-14.4},{1.,-21.},{-.8,-26.}};
            Cornice(Id,Foot,4,0.,20.,Boot,Copper);
            Cornice(Id,Foot+Lift(216.),4,0.,20.,Head,Cream);
            Cornice(Id,Foot+Lift(184.),4,0.,20.,Bead,Gilt);
        }
        else
        {
            Cornice(Id,Foot+Lift(27.),4,0.,30.,Bead,Gilt);
            Cornice(Id,Foot+Lift(272.),4,0.,30.,Torus,Copper);
        }
        const double Half=High?20.:30.,Lo=High?12.:32.,Hi=High?189.:267.;
        for(int K=0;K<4;++K)
        {
            const double A=K*Pi*.5;
            const FBay F(Foot+Compass(A)*Half,A);
            const Paint Face=High?Copper:Sand;
            const Paint Reed[]={Lit(Face,.6),Face,High?Gleam(Copper,.32):Cream,Gilt,High?Peacock:Lagoon,
                Gilt,High?Gleam(Copper,.22):Cream,Face,Lit(Face,.66)};
            Weave(Kit.Art(Id),10,8,[&](int J,int I)
            {
                static constexpr double T[]={0.,.024,.052,.1,.21,.5,.79,.9,.948,.976,1.};
                static constexpr double Wide[]={1.,1.,.93,.74,.6,.53,.6,.74,.93,1.,1.};
                static constexpr double Across[]={-1.,-.9,-.7,-.52,0.,.52,.7,.9,1.};
                static constexpr double Rise[]={-.6,1.9,3.2,2.4,1.3,2.4,3.2,1.9,-.6};
                return F.At(V(Rise[I],(Half-2.)*Wide[J]*Across[I],FMath::Lerp(Lo,Hi,T[J])));
            },[&](int J,int I){return J==2 || J==8?Blend(Reed[I],GoldLeaf,.48):Reed[I];},F.Turn.GetAxisX());
            const V Centre(1.4,0,(Lo+Hi)*.5);
            Gem(Id,F,Centre,Half*.42,2.4,Gilt);
            Gem(Id,F,Centre+V(2.,0,0),Half*.26,1.8,High?Turquoise:Peacock);
            for(double S:{-1.,1.})
                Blade(Id,F.At(Centre+Lift(S*Half*.24)),F.At(Centre+Lift(S*Half*1.66)),F.Turn.GetAxisX(),-.38,
                    {{0.,2.6,2.1},{.34,2.3,1.75},{1.,0.,.46}},Bronze,GoldLeaf);
        }
    }

    // A mitred, reeded casing. On either side of the dial a pair of
    // chased leaves fills the corner between two rays.
    void Casework(int Id,const FBay& F)
    {
        const V Out=F.Turn.GetAxisX();
        for(double S:{-1.,1.})
        {
            const FRing Edge[]={{-.8,156.,Bronze},{2.6,157.6,Gilt},{5.1,160.,GoldLeaf},{5.4,162.4,Gilt},
                {3.1,164.2,Bronze},{2.8,166.2,Copper},{4.4,169.6,Cream},{4.4,183.8,Sand},{6.,186.,Cream},{6.,191.,Cream}};
            constexpr int Last=UE_ARRAY_COUNT(Edge)-1;
            for(int J=0;J<Last;++J)
            {
                auto At=[&](int I,double Z){return F.At(V(Edge[I].Z,S*Edge[I].R,Z));};
                Facet(Id,At(J,12.),At(J,290.),At(J+1,290.),At(J+1,12.),Out,Edge[J].Tone,Edge[J+1].Tone);
            }
            for(double Up:{-1.,1.})
            {
                Gem(Id,F,V(4.4,S*176.6,151.+Up*95.),7.2,3.3,Copper);
                for(double L:{-1.,1.})
                {
                    const V Root=F.At(V(0,S*(81.+3.*L),151.+Up*(79.-3.*L)));
                    const V Tip=F.At(V(0,S*(131.+L*14.),151.+Up*(109.-L*12.)));
                    Blade(Id,Root,Tip,Out,-.4,{{0.,.8,.74},{.48,6.2,4.1},{.74,5.7,4.6},{1.,0.,.64}},
                        L>0.?Bronze:Peacock,L>0.?GoldLeaf:Patina);
                }
                Gem(Id,F,V(0,S*140.,151.+Up*118.),8.6,3.6,Gilt);
            }
        }
    }

    // The inscription band follows the flare on a slope. The little
    // lozenges are cut on that slope, clear of both rolled lips.
    void GreatBell(int Id,V Core)
    {
        const Paint Hollow=Lit(Bronze,.28),Dull=Blend(Gilt,Bronze,.54),Warm=Gleam(Gilt,.15);
        const FRing Casting[]={{1501.,0.,Hollow},{1496.,20.,Hollow},{1474.,36.,Hollow},{1451.,40.,Lit(Bronze,.48)},
            {1434.,44.,Bronze},{1424.,47.6,Dull},{1406.,57.,Bronze},{1398.,62.,Dull},{1392.,66.,Dull},
            {1389.,69.5,Gilt},{1389.2,71.4,GoldLeaf},{1390.8,72.6,GoldLeaf},{1393.6,72.4,Warm},{1396.,71.,Gilt},
            {1399.,67.8,Dull},{1400.5,66.2,Bronze},{1402.,66.,Dull},{1403.4,66.5,Gilt},{1405.4,66.1,GoldLeaf},
            {1407.6,64.2,Gilt},{1409.,62.6,Peacock},{1417.,58.4,Copper},{1426.,53.7,Peacock},{1427.,54.2,Gilt},
            {1429.,54.4,GoldLeaf},{1431.,53.,Gilt},{1432.4,50.5,Bronze},{1435.,49.6,Dull},{1439.,48.2,Gilt},
            {1446.,46.6,Gilt},{1455.,44.8,Warm},{1465.,42.8,Gilt},{1473.,41.,Gilt},{1477.,40.2,Dull},
            {1478.6,41.,Gilt},{1480.8,41.2,GoldLeaf},{1482.6,40.3,Gilt},{1484.,38.6,Dull},
            {1491.,34.,Gilt},{1497.,28.,Warm},{1503.,19.,Gilt},{1508.,9.,Dull},{1510.,0.,Bronze}};
        // Inside and out are a single casting. Twelve shallow flutes
        // catch the light between the crown and the inscription.
        auto Flute=[&](int J,int K)
        {
            const double U=FMath::Clamp((Casting[J].Z-1435.)/42.,0.,1.);
            return J<27?0.:FMath::Square(sin(Pi*U))*(.5+.5*cos(Pi*K/3.));
        };
        Weave(Kit.Art(Id),UE_ARRAY_COUNT(Casting)-1,72,[&](int J,int K)
        {
            return Core+Lift(Casting[J].Z)+Compass(-K*Pi/36.)*(Casting[J].R+2.*Flute(J,K));
        },[&](int J,int K){return Lit(Casting[J].Tone,1.+.22*Flute(J,K));});
        for(int K=0;K<12;++K)
        {
            const V D=Compass(K*Pi/6.);
            const FBay F(Core+D*58.4+Lift(1417.),FRotationMatrix::MakeFromXZ(D+Lift(.524),V::UpVector).ToQuat());
            Gem(Id,F,V(0),K%3?5.6:8.2,2.,GoldLeaf);
            if(K%3==0)Gem(Id,F,V(1.4,0,0),4.4,1.8,Turquoise);
        }
        // A forged clapper with a bright striking surface.
        Thrown(Id,Core,{{1368.,0.,Bronze},{1369.,5.,Bronze},{1373.,10.,BlueSteel},{1378.,12.9,Teak},
            {1382.,13.4,Dull},{1385.,13.1,Gilt},{1392.,10.6,Bronze},{1398.,4.6,Teak},
            {1401.,4.1,BlueSteel},{1404.,3.,Bronze},{1502.,3.,Teak}},20);

        // The yoke and its two crossing beams. The second beam is a
        // little shallower to leave a clean joint at the crossing.
        Thrown(Id,Core,{{1497.,27.,Bronze},{1500.,29.,Gilt},{1504.,28.,GoldLeaf},{1508.,23.,Dull},{1511.,18.,Bronze},{1514.,8.,Bronze}},32);
        for(double Turn:{-Eighth,Eighth})
        {
            const FBay Span(Core,Turn);
            const double Lap=Turn<0.?0.:1.;
            Dress(Id,Span,V(-186,-9,1507.+Lap),V(186,9,1529.-Lap),Teak);
            for(double S:{-1.,1.})
            {
                const V Centre=Span.At(V(S*131.,0,1518));
                Thrown(Id,Centre,{{-9.,8.2,Bronze},{-6.,14.8,Gilt},{-4.8,15.4,GoldLeaf},{-3.,14.6,Bronze},
                    {3.,14.6,Peacock},{4.8,15.4,GoldLeaf},{6.,14.8,Gilt},{9.,8.2,Bronze}},12,Span.Turn*Outward());
            }
        }
    }

    // A continuous rolled eave. It spreads over the four corner
    // capitals, then rounds off under the drum of the cupola.
    void BellCanopy(int Id,V Core)
    {
        constexpr int Around=96;
        auto& Mesh=Kit.Art(Id);
        const FRing Edge[]={{1546.,0.,Lit(Cream,.75)},{1546.,160.,Lit(Cream,.85)},{1546.,195.,Cream},
            {1547.8,199.,Sand},{1550.2,201.,Bronze},{1551.6,201.6,Gilt},{1553.,201.,GoldLeaf},
            {1555.,201.6,Copper},{1558.,203.4,Peacock},{1560.8,202.,Gilt},{1562.,199.,GoldLeaf},{1562.,175.,Gilt}};
        Weave(Mesh,UE_ARRAY_COUNT(Edge)-1,Around,[&](int J,int K)
        {
            const double A=-K*2.*Pi/Around;
            const double Corner=FMath::Square(FMath::Square(sin(2.*A)));
            return Core+Lift(Edge[J].Z)+Compass(A)*(Edge[J].R+(J<2 || J==11?0.:29.*Corner*Corner));
        },[&](int J,int){return Edge[J].Tone;});
        // A flush-set boss above each capital.
        for(int K=0;K<4;++K)
        {
            const V At=Core+Compass((2.*K+1.)*Eighth)*211.;
            Thrown(Id,At,{{1560.,12.,Bronze},{1564.,13.,Gilt},{1567.,11.,GoldLeaf},{1567.,9.,Peacock},
                {1569.,8.,Copper},{1571.,6.,Turquoise},{1572.,0.,Alabaster}},16);
        }

        // The bell-shaped sheets of beaten copper swell between eight
        // gilded ribs. Patina gathers beneath the cup and along the folds.
        const FRing Roof[]={{1561.,186.,Lagoon},{1573.,187.4,Peacock},{1582.,187.6,Lagoon},
            {1586.,187.5,Patina},{1590.,187.1,Copper},{1602.,185.8,Copper},{1614.,183.4,Copper},
            {1626.,179.6,Copper},{1638.,174.5,Copper},{1650.,167.5,Copper},{1662.,158.6,Copper},
            {1674.,148.2,Copper},{1686.,136.8,Copper},{1698.,123.8,Copper},{1710.,108.6,Copper},
            {1721.,93.,Copper},{1731.,77.,Copper},{1740.,61.4,Copper},{1748.,48.4,Copper},
            {1755.,39.,Copper},{1761.,33.6,Lagoon},{1766.,30.6,Peacock},{1771.,28.,Peacock}};
        constexpr int Top=UE_ARRAY_COUNT(Roof)-1;
        auto Flare=[&](int J,double A)
        {
            const double T=(Roof[J].Z-1561.)/210.,Swell=.5+.5*cos(8.*A);
            return Roof[J].R+7.6*FMath::Square(sin(Pi*T))*Swell;
        };
        Weave(Mesh,Top,Around,[&](int J,int K)
        {
            const double A=-K*2.*Pi/Around;
            return Core+Lift(Roof[J].Z)+Compass(A)*Flare(J,A);
        },[&](int J,int K)
        {
            const double A=K*2.*Pi/Around,Swell=.5+.5*cos(8.*A),T=double(J)/Top;
            const double Shade=.78+.28*Swell+.05*sin(3.*A+6.*T)+.04*cos(5.*A-8.*T);
            return Lit(Blend(Roof[J].Tone,Patina,.24*T+.1*(1.-Swell)),Shade);
        });

        for(int K=0;K<8;++K)
        {
            const double A=(K+.5)*Eighth;
            const V D=Compass(A),Across=Compass(A+Pi*.5);
            Weave(Mesh,Top,8,[&](int J,int I)
            {
                const FRing& Past=Roof[FMath::Max(0,J-1)];
                const FRing& Next=Roof[FMath::Min(Top,J+1)];
                const V Normal=(D*(Next.Z-Past.Z)+Lift(Past.R-Next.R)).GetSafeNormal();
                const double U=I*.25-1.,Gauge=8.2-3.6*J/Top,Round=J==0 || J==Top?0.:1.;
                return Core+D*Roof[J].R+Lift(Roof[J].Z)+Across*(U*Gauge)+Normal*(Round*Gauge*(1.-U*U)-1.64);
            },[&](int,int I){return I==4?GoldLeaf:(I<2 || I>6)?Bronze:Gilt;},D+Lift(1.));

            // Each panel carries a single upturned leaf. Its enamel
            // centre is edged in gold, and both ends run into the shell.
            Weave(Mesh,9,8,[&](int J,int I)
            {
                static constexpr double Span[]={.12,.5,.85,1.,.94,.8,.6,.4,.2,.065};
                const double U=I*.25-1.,B=K*Eighth+.156*Span[J]*U;
                const double Deep=J==0 || J==9?0.:5.4*(1.-U*U);
                return Core+Lift(Roof[J+3].Z)+Compass(B)*(Flare(J+3,B)+Deep-1.35);
            },[&](int J,int I)
            {
                if(J==1 || J==8 || I==1 || I==7)return Gilt;
                if(I==2 || I==6)return Lagoon;
                return I==4?Gleam(Patina,.16):Copper;
            },Compass(K*Eighth)+Lift(.52));
        }
        Thrown(Id,Core,{{1561.,192.4,Bronze},{1564.,194.,Gilt},{1566.,193.6,GoldLeaf},
            {1569.,191.4,Gilt},{1570.,186.4,Bronze}},Around);
    }

    // One blown lamp under the solar finial. Six guards on its cup
    // run up into the collar of the spire.
    void SolarLantern(int Id,V Core)
    {
        Thrown(Id,Core,{{1763.,30.,Bronze},{1766.,35.,Gilt},{1769.,36.4,GoldLeaf},{1772.,36.,Gilt},
            {1775.,33.,Bronze},{1777.,29.,Peacock},{1780.,25.8,Copper},{1783.,24.6,Peacock},{1786.,25.4,Bronze},
            {1788.,28.,Gilt},{1790.,28.4,GoldLeaf},{1792.,25.,Bronze}},32);
        Thrown(Id,Core,{{1789.,25.2,Ember},{1796.,27.,Glow},{1802.,26.8,Burn(Alabaster,1.1)},
            {1808.,24.6,Burn(Gleam(Glow),.98)},{1815.,19.4,Glow},{1819.,14.,Ember},{1822.,9.,Ember}},32);
        auto& Mesh=Kit.Art(Id);
        for(int K=0;K<6;++K)
        {
            const double A=Pi*(K+.5)/3.;
            const V D=Compass(A);
            const FGirth Guard[]={{Core+D*25.+Lift(1788.),2.8,1.6,Bronze},
                {Core+D*27.8+Lift(1796.),2.2,1.5,Gilt},{Core+D*27.6+Lift(1802.),1.8,1.4,GoldLeaf},
                {Core+D*25.4+Lift(1809.),1.8,1.4,Gilt},{Core+D*20.2+Lift(1815.),2.,1.6,Gilt},
                {Core+D*12.+Lift(1820.),2.4,1.6,Bronze}};
            Grown(Mesh,Guard,Compass(A+Pi*.5),6);
        }
        Thrown(Id,Core,{{1815.,18.,Bronze},{1817.,20.,Gilt},{1819.,19.6,GoldLeaf},{1822.,15.,Gilt},
            {1826.,9.,Peacock},{1830.,7.4,Copper},{1834.,9.4,Gilt},{1837.,9.2,GoldLeaf},{1841.,6.2,Bronze},
            {1858.,5.2,Gilt},{1865.,7.8,GoldLeaf},{1869.,11.,Gilt},{1873.,12.,Bronze},{1878.,9.,Bronze}},20);

        // A solid sun takes the place of crossed flat crests. Two
        // inclined meridians pass between its forged rays. All the
        // rays spring from the same globe, even seen from above.
        const V Heart=Core+Lift(1896.);
        Weave(Mesh,14,32,[&](int J,int K)
        {
            const double A=Pi*(J/14.-.5);
            return Heart+Compass(-K*Pi/16.)*(24.*cos(A))+Lift(24.*sin(A));
        },[](int J,int){return Burn(Blend(Glow,Alabaster,sin(J*Pi/14.)),1.18);});
        for(int K=0;K<2;++K)
        {
            const V Axis=(Compass(.21+K*Pi*.5)+Lift(K?-.14:.35)).GetSafeNormal();
            Mesh.Hoop(Kit.At(Heart),K?36.:29.8,K?2.7:2.3,K?GoldLeaf:Copper,40,8,Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Axis)));
        }
        auto Ray=[&](V D,V Side,double Reach)
        {
            const FGirth Bladelet[]={{Heart+D*18.,3.6,4.6,Bronze},{Heart+D*24.,6.6,8.8,Gilt},
                {Heart+D*31.,6.8,7.6,Gilt},{Heart+D*39.,4.8,5.4,GoldLeaf},{Heart+D*Reach,0.,0.,Gilt}};
            Grown(Mesh,Bladelet,Side,8);
        };
        for(int K=0;K<8;++K)
        {
            const V D=Compass(K*Eighth),Side=Compass(K*Eighth+Pi*.5);
            Ray(D,Side,K%2?48.:61.);
            if(K%2==0)for(double S:{-1.,1.})Ray((D+Lift(S)).GetSafeNormal(),Side,56.);
        }
        Ray(V::UpVector,V::RightVector,61.);
    }

    // Four open piers on the terrace, a sun clock, the great bell and a
    // verdigris dome. Everything above stands until the last pier is gone.
    void ClockTower()
    {
        const int Chamber=Kit.Panel(Part::Masonry,420);
        Mass(Chamber,V(-795,-185,1010),V(-425,185,1330),Ochre);
        for(int K:{0,1})for(double X:{-460.,-760.})
        {
            const double S=Way(K);
            const int Pier=Kit.Panel(Part::Masonry);
            Mass(Pier,V(X-30,S*120,TerraceZ),V(X+30,S*180,1010),Ochre);
            Kit.RestOn(Pier,Terrace[K]);
            Kit.RestOn(Chamber,Pier);
            Pillar(Pier,V(X,S*150,TerraceZ),30.,262.,292.);
            if(Ornate)ClockPier(Pier,V(X,S*150,TerraceZ),false);
        }
        const int Belfry=Kit.Panel(Part::Masonry);
        for(double A:{-1.,1.})for(double E:{-1.,1.})
            Mass(Belfry,V(-610+A*132-20,E*132-20,1330),V(-610+A*132+20,E*132+20,1546),Ochre);
        Kit.Block(Belfry,V(-610,0,1452),V(50,50,58));
        Kit.RestOn(Belfry,Chamber);
        const int Dome=Kit.Panel(Part::Roof);
        Kit.Block(Dome,V(-610,0,1584),V(158,158,38));
        Kit.Block(Dome,V(-610,0,1665),V(108,108,43),FQuat(V::UpVector,Eighth));
        Kit.Block(Dome,V(-610,0,1833),V(26,26,125));
        Kit.RestOn(Dome,Belfry);
        if(!Ornate)return;

        const V Core(-610,0,0);
        // The chamber stands between two mouldings, and a gilded bead runs below the upper
        // one. All of them turn back over its edges.
        static constexpr double Skirt[][2]={{-1.,19.},{6.,18.2},{11.4,15.},{14.,10.},{14.,4.},{12.,0.},{-2.,0.},{-2.,4.}};
        static constexpr double Roll[][2]={{-1.,10.},{9.,9.6},{11.4,7.6},{12.,5.},{11.4,2.4},{9.,.4},{-1.,0.}};
        static constexpr double Brow[][2]={{-2.,24.},{-2.,28.},{16.6,28.},{20.,26.4},{20.,20.},{17.6,15.},{12.6,11.},{8.6,6.6},{7.,0.},{-1.,0.}};
        Cornice(Chamber,Core+Lift(1007),4,0.,185.,Skirt,Cream);
        Cornice(Chamber,Core+Lift(1296),4,0.,185.,Roll,Gilt);
        Cornice(Chamber,Core+Lift(1306),4,0.,185.,Brow,Copper);
        for(int K=0;K<4;++K)
        {
            const double A=K*Pi*.5;
            const FBay Face(Core+Compass(A)*185.+Lift(1010),A);
            Casework(Chamber,Face);
            ClockFace(Chamber,FBay(Face.At(V(0,0,151)),A));
            ClockPier(Belfry,Core+(Compass(A)+Compass(A+Pi*.5))*132.+Lift(1330.),true);
            Kit.Rod(Belfry,Core+Compass(A-Eighth)*186.7+Lift(1366),Core+Compass(A+Eighth)*186.7+Lift(1366),4.,Gilt,8);
            // Turned sockets fasten the rail into the stone. Leave
            // the middle slender, below the swing of the clapper.
            for(double S:{-1.,1.})
            {
                const V Along=Compass(A+S*Pi*.5),Rail=Core+Compass(A)*(186.7*cos(Eighth))+Lift(1366.);
                Thrown(Belfry,Rail,{{78.,3.5,Bronze},{80.,5.1,Gilt},{82.,5.8,GoldLeaf},{84.,5.6,Gilt},
                    {87.,4.6,Peacock},{96.,4.8,Copper},{101.,5.8,Peacock},{105.,8.6,Gilt},{107.,9.4,GoldLeaf},
                    {110.,9.6,Bronze},{114.,9.4,Bronze}},12,FQuat::FindBetweenNormals(V::UpVector,Along));
            }
        }
        Movement(Chamber,Core);
        GreatBell(Belfry,Core);
        BellCanopy(Dome,Core);
        SolarLantern(Dome,Core);
    }

    // Pale treads and verdigris strings mark every way up.
    void Flights()
    {
        Kit.Stairs(V(-1053,-260,0),Pi*.5,470,RampartZ,190,Cream,Copper);
        const int Upper=Kit.Stairs(V(-1053,-260,RampartZ),Pi*.5,490,TerraceZ-RampartZ,190,Cream,Copper);
        Kit.RestOn(Upper,Deck[2]);
        Kit.RestOn(Upper,UpRear[0]);
        constexpr double Run=455.;
        const double Angle=atan2(RampartZ,Run),Long=FMath::Sqrt(Run*Run+RampartZ*RampartZ);
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Id=Kit.Stairs(V(-335,S*150,0),S*Pi*.5,Run,RampartZ,190,Cream,Copper);
            // Masonry fills the wedge. Its toe is under the courtyard and its
            // upper corner is buried in the rampart.
            const FQuat Climb=FQuat(V::UpVector,S*Pi*.5)*FQuat(V::RightVector,-Angle);
            Kit.Solid(Id,V(-335,S*(150.+Run*.5),RampartZ*.5)-Climb.GetAxisZ()*141.,V(Long*.5,90,126),Ochre,Climb);
        }
    }

    // A round light in one skin, from the wall over its copper rim and in to the glass. Most
    // of them are at eye height. The glass is one wash from the lamp behind it to the lead.
    void Porthole(int Id,const FBay& F,double Z,double R)
    {
        if(!Ornate)return;
        const Paint Crest=Gleam(Copper,.3),Deep=Lit(Copper,.45),Rim=Burn(Blend(Glow,Ember,.5),.58),Hot=Burn(Gleam(Glow,.3),.95);
        Dish(Id,F,V(0,0,Z),{{-.6,R+8.6,Lit(Copper,.6)},{4.6,R+8.2,Copper},{8.,R+5.4,Crest},{8.2,R+2.6,Crest},{6.,R-.6,Copper},{2.6,R-1.6,Deep},
            {2.6,R-1.6,Rim},{3.8,0.,Hot}},R>30.?28:24);
        Bar(Id,F,V(1,-2,Z-R),V(6.4,2,Z+R),Teak,false);
        Bar(Id,F,V(1,-R,Z-2),V(6,R,Z+2),Teak,true);
    }
    // Plinth and string course line up all the way around the citadel. Their ends are at Y0
    // and Y1 on the face, and lean out where the wall turns a corner.
    void Courses(int Id,const FBay& F,double Y0,double Y1,double Near=0.,double Far=0.,double Depth=0.)
    {
        Ledge(Id,F,Y0,Y1,-40,Plinth,Umber,Near,Far,Depth);
        Ledge(Id,F,Y0,Y1,292,Torus,Cream,Near,Far,Depth);
    }
    int Parapet(const FBay& F,double Half,int Count,double Broad,int Support)
    {
        const int Id=Kit.Panel(Part::Masonry);
        Battlement(Id,F,Half,Count,Broad);
        Kit.RestOn(Id,Support);
        return Id;
    }
    // One thick length of curtain wall. Its top is the rampart walk.
    int Curtain(double S,double X0,double X1,int Merlons,double Broad)
    {
        const double X=(X0+X1)*.5,Half=(X1-X0)*.5;
        const int Id=Kit.Panel(Part::Masonry);
        Mass(Id,V(X0,S*605,-40),V(X1,S*795,RampartZ),Ochre);
        const FBay Sea(V(X,S*795,0),S*Pi*.5),Yard(V(X,S*605,0),-S*Pi*.5);
        Courses(Id,Sea,-Half,Half);
        Courses(Id,Yard,-Half,Half);
        Ashlar(Id,Sea,Half-8.,62,284,FMath::Max(2,int(Half/46.)),int(X*7.)+int(S*31.));
        Flag(Id,X0,X1,S*607,S*770,330.6,Clayware());
        Flag(Id,X0,X1,S*605,S*616,331,Cream);
        Parapet(FBay(V(X,S*781,RampartZ),S*Pi*.5),Half,Merlons,Broad,Id);
        return Id;
    }
    void Ramparts()
    {
        // The +Y side has a gate to the coast road. The other is unbroken.
        const int Behind=Curtain(1.,-700,-302,3,72);
        const int West=Curtain(1.,-302,95,3,72);
        const int East=Curtain(1.,305,494,1,84);
        const int Span=Kit.Panel(Part::Masonry);
        Mass(Span,V(95,605,264),V(305,795,RampartZ),Ochre);
        Kit.RestOn(Span,West);
        Kit.RestOn(Span,East);
        const int Crest=Parapet(FBay(V(200,781,RampartZ),Pi*.5),105,1,116,Span);
        const int Long=Curtain(-1.,-700,-103,4,78);
        const int Short=Curtain(-1.,-103,494,4,78);

        // Short diagonal links run from the corner towers to the gate.
        for(int K:{0,1})
        {
            const double S=Way(K);
            const FBay Link(V(952.2,S*457.8,0),-S*Eighth);
            const int Id=Kit.Panel(Part::Masonry);
            Stone(Id,Link,V(-126.5,-95,-40),V(126.5,95,RampartZ),Ochre);
            Dress(Id,Link,V(-126.5,-95,329),V(126.5,95,330.6),Clayware());
            Parapet(FBay(V(1016.9,S*507.7,RampartZ),S*Eighth),113,1,84,Id);
            const FBay Sea(V(1019.4,S*525,0),S*Eighth),Yard(V(885,S*390.6,0),S*Eighth+Pi);
            Courses(Id,Sea,-126,126);
            Courses(Id,Yard,-126,126);
            Porthole(Id,Sea,176,34);
            Sconce(Id,Yard,0.,16);
        }
        if(!Ornate)return;
        const FBay Coast(V(200,795,0),Pi*.5),Yard(V(200,605,0),-Pi*.5);
        Arch(Span,Coast,105,240,264);
        Arch(Span,Yard,105,240,264);
        Jamb(West,Coast,105,1,238);
        Jamb(East,Coast,-105,-1,238);
        Jamb(West,Yard,-105,-1,238);
        Jamb(East,Yard,105,1,238);
        Sconce(West,Coast,158.,16);
        Sconce(East,Coast,-158.,16);
        Sconce(West,Yard,-158.,16);
        Sconce(East,Yard,158.,16);
        Flag(Span,95,305,607,770,330.6,Clayware());
        Flag(Span,95,305,605,616,331,Cream);
        Ledge(Span,Coast,-105,105,308,Fillet,Cream);
        for(const double S:{-1.,1.})
            Sun(Crest,FBay(V(200,781.+14.*S,RampartZ),S*Pi*.5),V(2,0,90),28,42,12,0.,2.*Pi,Glow,-2.8);
        Porthole(Behind,FBay(V(-590,795,0),Pi*.5),176,34);
        Porthole(Behind,FBay(V(-420,795,0),Pi*.5),176,34);
        Banner(West,FBay(V(-200,795,0),Pi*.5),282,38,186,Lagoon);
        Banner(West,FBay(V(-45,795,0),Pi*.5),282,38,186,Coral);
        for(double X:{-570.,-400.,-230.})Porthole(Long,FBay(V(X,-795,0),-Pi*.5),176,34);
        Banner(Short,FBay(V(0,-795,0),-Pi*.5),282,38,186,Coral);
        Porthole(Short,FBay(V(170,-795,0),-Pi*.5),176,34);
        Banner(Short,FBay(V(340,-795,0),-Pi*.5),282,38,186,Lagoon);
        for(double X:{-150.,400.})Sconce(X<-103.?Long:Short,FBay(V(X,-605,0),Pi*.5),0.,16);
    }

    // Two eight-sided towers with a treasure vault below and a fighting deck
    // on the rampart walk. The curtain and the gate link each close one face.
    void Bastions()
    {
        for(int K:{0,1})
        {
            const double S=Way(K);
            const V Heart(710,S*700,0);
            // Degrees and sides are quoted for +Y and mirrored for -Y.
            auto Angle=[&](double Degrees){return S*Degrees*Pi/180.;};
            auto Wall=[&](int Id,double Degrees,double Near,double Far,double Lo,double Hi)
            {
                Stone(Id,FBay(Heart,Angle(Degrees)),V(216,S*Near,Lo),V(250,S*Far,Hi),Ochre);
            };
            auto Skin=[&](double Degrees,double Out){return FBay(Heart+Compass(Angle(Degrees))*Out,Angle(Degrees));};
            auto Room=[&](double Degrees){return FBay(Heart+Compass(Angle(Degrees))*216.,Angle(Degrees)+Pi);};

            const int Door=Kit.Panel(Part::Masonry);
            Wall(Door,270,-80,103.5,-40,306);
            Wall(Door,225,-100,100,264,306);
            const int Bow=Kit.Panel(Part::Masonry);
            Wall(Bow,0,-103.5,103.5,-40,306);
            Wall(Bow,45,-103.5,103.5,-40,306);
            const int Stern=Kit.Panel(Part::Masonry);
            Wall(Stern,90,-103.5,103.5,-40,306);
            Wall(Stern,135,-103.5,103.5,-40,306);
            const int Top=Vault[K]=Kit.Panel(Part::Floor);
            for(int J=0;J<4;++J)Stone(Top,FBay(Heart,J*Eighth),V(-250,-103.5,306),V(250,103.5,RampartZ),Sand);
            Kit.RestOn(Top,Door);
            Kit.RestOn(Top,Bow);
            Kit.RestOn(Top,Stern);
            const int Crown=Kit.Panel(Part::Masonry);
            for(int J=0;J<4;++J)
            {
                FBay Edge=Skin(J*45.,236.);
                Edge.Base.Z=RampartZ;
                Battlement(Crown,Edge,103.5,(K || J%2)?1:0,84);
            }
            Kit.RestOn(Crown,Top);
            if(!Ornate)continue;

            Kit.Art(Top).Lathe(Kit.At(Heart),331.2,331.2,270.,0.,Clayware(),8,Eighth*.5,Eighth*.5+2.*Pi,Kit.Turn());
            Turned(Top,Heart,331.7,331.7,142,131,Gilt,40);
            // A hollow moulding carries the deck out over the string course. Every side of
            // the tower meets the next one in a mitre.
            constexpr double Lean=.41421356;
            static constexpr double Gorge[][2]={{-1.,17.},{12.,17.},{14.8,16.},{16.3,13.6},{16.4,10.6},{14.,6.6},{8.,3.},{4.,0.},{-1.,0.}};
            Cornice(Top,Heart+Lift(308),8,0.,250.,Gorge,Cream);
            Arch(Door,Skin(225,250),88,240,264);
            for(double A:{0.,45.,90.,135.})
            {
                const int Id=A<90.?Bow:Stern;
                Courses(Id,FBay(Heart,Angle(A)),0.,0.,Lean,Lean,250.);
                if(A==0.||A==90.)Window(Id,Skin(A,250),124,34,86,true);
                else Porthole(Id,Skin(A,250),180,36);
                Porthole(Id,Room(A),196,28);
            }
            const FBay Yard=Skin(270,250);
            if(S>0.)Courses(Door,FBay(Heart,Angle(270)),-80.,0.,0.,Lean,250.);
            else Courses(Door,FBay(Heart,Angle(270)),0.,80.,Lean,0.,250.);
            Window(Door,Yard,124,34,86,true);
            Sconce(Door,Room(270),0.,14);
            Pendant(Top,Heart+Lift(306),15);
        }
    }

    // Three posts leave every line across the deck open under a tile cone.
    void Pavilion(V Foot,int Support,double A0,double A1,double A2,double Reach,double Eave,double R,double H,double Lamp)
    {
        const int Posts=Kit.Panel(Part::Timber);
        for(double A:{A0,A1,A2})
        {
            const FBay Post(Foot,A*Pi/180.);
            Stone(Posts,Post,V(Reach-11,-11,0),V(Reach+11,11,Eave),Copper);
            if(!Ornate)continue;
            Cornice(Posts,Post.At(V(Reach,0,0)),4,A*Pi/180.,11.,Shoe,Umber);
            Cornice(Posts,Post.At(V(Reach,0,Eave-35)),4,A*Pi/180.,11.,Bead,Gilt);
            // A cap of rolled copper spreads out of the bead to take the load of the cone.
            Cornice(Posts,Post.At(V(Reach,0,Eave)),4,A*Pi/180.,11.,Cushion,Copper);
        }
        Kit.RestOn(Posts,Support);
        const int Hat=Kit.Panel(Part::Roof);
        Cone(Hat,Foot+Lift(Eave),R,H);
        Kit.RestOn(Hat,Posts);
        Lantern(Hat,Foot+Lift(Eave),Lamp);
    }
    // The other deck stays open to the sky around a copper spyglass.
    void Spyglass()
    {
        const int Id=Kit.Panel(Part::Prop,120);
        const FBay Mount(V(710,700,RampartZ)+Compass(Eighth*.5)*165.,Eighth*.5);
        const FQuat Tilt=Mount.Turn*FQuat(V::RightVector,-.25);
        Stone(Id,Mount,V(-20,-20,0),V(20,20,132),Teak);
        Kit.Block(Id,Mount.At(V(45.5,0,163.6)),V(104,23,23),Tilt);
        Kit.RestOn(Id,Vault[1]);
        if(!Ornate)return;
        // Eyepiece, collars, both tubes and the lens are one skin, turned along its own axis. It
        // begins on the small dark glass within the cup that one looks into.
        const Paint Crest=Gleam(Gilt,.3),Deep=Lit(Gilt,.5);
        Thrown(Id,Mount.At(V(0,0,152)),{{-54.8,0.,Lit(Lagoon,.7)},{-55.2,4.8,Lit(Lagoon,.5)},{-55.2,4.8,Lit(Teak,.4)},{-57.6,6.4,Lit(Teak,.7)},{-57.2,9.2,Teak},{-54.8,10.8,Teak},
            {-41.,10.4,Lit(Teak,.7)},{-41.,10.4,Deep},{-40.,15.8,Gilt},{-37.6,17.2,Crest},{-31.6,17.,Gilt},{-30.,15.6,Deep},
            {-30.,15.6,Lit(Copper,.6)},{-28.6,18.4,Copper},{-24.,19.,Copper},{56.,19.,Copper},{57.6,18.6,Lit(Copper,.6)},{57.6,18.6,Deep},{59.,23.2,Gilt},{61.4,24.2,Crest},{66.,24.,Gilt},{68.,22.4,Deep},
            {68.,22.4,Lit(Patina,.7)},{72.,22.5,Patina},{140.,22.5,Lit(Patina,.8)},{140.,22.5,Deep},{141.6,25.,Gilt},{144.,26.2,Crest},{149.,26.,Crest},{151.,24.4,Gilt},{149.6,22.,Deep},{145.6,21.,Deep},
            {145.6,21.,Burn(Blend(Glow,Ember,.5),.5)},{148.6,12.,Glow},{149.8,0.,Burn(Gleam(Glow,.3),.9)}},24,Tilt*FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector));
        // The tube slopes and its post does not. A rest cut to the slope fills the wedge between
        // them, and holds the tube on both sides.
        auto Rest=[&](double X,double Y,bool Upper){return Mount.At(V(X,Y,Upper?141.6+.2553*X:131.));};
        const Paint Shade=Lit(Teak,.8);
        for(const double S:{-1.,1.})
        {
            Facet(Id,Rest(14.*S,-15.6,false),Rest(14.*S,15.6,false),Rest(14.*S,15.6,true),Rest(14.*S,-15.6,true),Mount.Turn.GetAxisX()*S,Shade,Teak);
            Facet(Id,Rest(-14.,15.6*S,false),Rest(14.,15.6*S,false),Rest(14.,15.6*S,true),Rest(-14.,15.6*S,true),Mount.Turn.GetAxisY()*S,Shade,Teak);
        }
        static constexpr double Step[][2]={{-1.,15.},{5.,13.4},{8.4,10.},{9.,6.},{9.,-1.}};
        Cornice(Id,Mount.Base,4,Eighth*.5,20.,Step,Umber);
        Cornice(Id,Mount.At(V(0,0,116)),4,Eighth*.5,20.,Bead,Gilt);
    }

    void Gatehouse()
    {
        int Drum[2]={};
        for(int K:{0,1})
        {
            const double S=Way(K);
            const V Heart(1130,S*280,0);
            const int Id=Drum[K]=Kit.Panel(Part::Masonry,360);
            for(int J=0;J<4;++J)Kit.Block(Id,Heart+Lift(145),V(160,66.3,185),FQuat(V::UpVector,J*Eighth));
            auto Skin=[&](double Degrees,double Out)
            {
                const double A=S*Degrees*Pi/180.;
                return FBay(Heart+Compass(A)*Out,A);
            };
            const int Crown=Kit.Panel(Part::Masonry);
            for(int J=0;J<3;++J)
            {
                FBay Edge=Skin(J*45.,146.);
                Edge.Base.Z=RampartZ;
                // The last sill stops short of the walk from the corner tower.
                if(J==2)Edge.Base.X+=15.;
                Battlement(Crown,Edge,J==2?51.:66.,J==1?1:0,96);
            }
            Kit.RestOn(Crown,Id);
            Pavilion(Heart+Lift(RampartZ),Id,45,180,-45,120,290,222,300,16);

            // Open leaves rest against the splayed faces beside the passage.
            const int Door=Kit.Panel(Part::Timber);
            const FBay Hinge(V(1263,S*161.2,0),-S*Eighth);
            Stone(Door,Hinge,V(-5,-62,4),V(5,62,250),Lagoon);
            Kit.RestOn(Door,Id);
            if(!Ornate)continue;

            Octagon(Id,Heart,-40,RampartZ,160,160,Ochre);
            Cornice(Id,Heart-Lift(40),8,0.,160.,Plinth,Umber);
            Cornice(Id,Heart+Lift(292),8,0.,160.,Torus,Cream);
            Kit.Art(Id).Lathe(Kit.At(Heart),331.2,331.2,172.,0.,Clayware(),8,Eighth*.5,Eighth*.5+2.*Pi,Kit.Turn());
            Banner(Id,Skin(0,160),284,42,196,K?Coral:Lagoon);
            Porthole(Id,Skin(45,160),180,32);
            Porthole(Id,Skin(90,160),180,32);
            Porthole(Id,Skin(180,160),180,32);
            // Straps run back to pins in the stone at the passage edge.
            for(double Z:{30.,224.})
            {
                Strap(Door,Hinge,5.,-S*62.,S,Z+6.5,112.);
                Dish(Door,Hinge,V(0,-S*54,Z+6.5),{{-18.6,7.,Lit(Gilt,.5)},{-17.,7.2,Gilt},{-15.8,5.,Gleam(Gilt)},{-14.6,4.2,Gilt},{-4.6,4.2,Gilt}},10);
            }
            // Each leaf carries half of one sun on the edge where they meet.
            Sun(Door,Hinge,V(5,S*61.,146),30,57,7,K?Pi*.5:-Pi*.5,K?Pi*1.5:Pi*.5);
        }
        const int Bridge=Kit.Panel(Part::Floor);
        Mass(Bridge,V(1000,-190,288),V(1260,190,332),Sand);
        for(int K:{0,1})Kit.RestOn(Bridge,Drum[K]);
        const int Crest=Kit.Panel(Part::Masonry);
        Mass(Crest,V(1234,-188,332),V(1262,188,384),Ochre);
        Kit.Block(Crest,V(1248,0,426),V(12,80,42));
        Kit.RestOn(Crest,Bridge);
        if(!Ornate)return;

        const FBay Outside(V(1260,0,0),0.),Yard(V(1000,0,0),Pi);
        // The arches spring from the splayed drum faces, 184 from the centre.
        Arch(Bridge,Outside,184,250,288,13);
        Arch(Bridge,Yard,184,250,288,13);
        Flag(Bridge,1002,1236,-188,188,332.6,Clayware());
        for(double S:{-1.,1.})Pendant(Bridge,V(1100,S*94,288),13);
        // A raised sunray portcullis. Its points stop 256 cm above the road.
        for(int J=-3;J<=3;++J)
        {
            Thrown(Bridge,V(1238,J*32,0),{{256.,0.,Gleam(Gilt)},{264.,4.2,Gilt},{270.,6.2,Gleam(Gilt)},{273.,5.,Lit(Gilt,.6)},{275.,3.2,Gilt},{289.,3.,Lit(Gilt,.7)}},12);
        }
        Cap(Crest,FBay(V(1248,0,332),0.),V(-18,-190,46),V(18,190,54),2.6,Copper);
        // Two half suns, back to back, finish the free-standing rays on both sides.
        for(double Turn:{0.,Pi})Sun(Crest,FBay(V(1248,0,382),Turn),V(0),100,190,11,0.,Pi,Glow,0.);
    }
    // A strap hinge, forged to a taper with a spearhead at its end. The leaf shows its face
    // at X. Edge is where the strap hangs, and Toward the way across.
    void Strap(int Id,const FBay& F,double X,double Edge,double Toward,double Z,double Long)
    {
        if(!Ornate)return;
        // How far along each row lies, half its breadth and the height of its ridge. It rises
        // from the leaf in the first one, which shuts its end.
        static constexpr double Forge[][3]={{0.,7.4,0.},{0.,7.4,3.8},{.07,7.2,3.8},{.36,5.2,3.4},{.77,3.8,3.1},{.82,3.2,3.},{.87,7.,3.3},{1.,0.,.8}};
        constexpr int Tip=UE_ARRAY_COUNT(Forge)-1;
        // Across it, from the leaf over the ridge and back.
        static constexpr double Brow[][3]={{-1.,0.,.58},{-1.,.42,.84},{0.,1.,1.14},{1.,.42,.84},{1.,0.,.58}};
        Weave(Kit.Art(Id),Tip,4,[&](int J,int I)
            {
                return F.At(V(X+Forge[J][2]*(J==Tip?1.:Brow[I][1]),Edge+Toward*Long*Forge[J][0],Z+Brow[I][0]*Forge[J][1]));
            },
            [&](int,int I){return Lit(Gilt,Brow[I][2]);},F.Turn.GetAxisX());
        for(const double T:{.05,.24,.52})
            Dish(Id,F,V(X+3.,Edge+Toward*Long*T,Z),{{0.,2.6,Lit(Gilt,.6)},{1.4,1.9,Gilt},{2.1,0.,Gleam(Gilt)}},8);
    }

    void Furnishings()
    {
        // The star basin is low cover. Its sun breaks the long gate sightline.
        const V Pool(300,0,0);
        const int Fountain=Kit.Panel(Part::Prop,150);
        for(int J:{0,1})Kit.Solid(Fountain,Pool+Lift(23),V(98,98,33),Sand,FQuat(V::UpVector,J*Eighth));
        Kit.Block(Fountain,Pool+Lift(151),V(30,30,95));

        // A sunfruit stall against the unbroken wall.
        const int Stall=Kit.Panel(Part::Prop,110);
        const FQuat Slant(V::ForwardVector,-.171);
        for(double X:{-40.,280.})Mass(Stall,V(X-8,-428,-4),V(X+8,-412,268),Teak);
        Kit.Block(Stall,V(120,-506,285),V(182,102,4),Slant);
        Mass(Stall,V(10,-560,-4),V(230,-492,88),Teak);

        // The harbour master's chart table in the gallery.
        const int Table=Kit.Panel(Part::Prop);
        const V Chart(-680,330,RampartZ);
        Kit.Block(Table,Chart+Lift(44),V(58,58,44));
        Kit.RestOn(Table,Deck[1]);

        const int Cargo=Kit.Panel(Part::Prop);
        const FBay Lower(V(796,368,0),Eighth),Upper(V(800,364,100),Eighth+.3);
        Stone(Cargo,Lower,V(-50,-60,-2),V(50,60,100),Coral);
        Stone(Cargo,Upper,V(-36,-40,0),V(36,40,72),Copper);
        if(!Ornate)return;

        const Paint Water(0x4deedb,.13f,.1f,.4f);
        const Paint Crest=Gleam(Gilt,.3),Deep=Lit(Gilt,.5);
        // The two squares of the star cross, so one rim sits a little higher. Both are
        // rounded over, and mitred at the points.
        static constexpr double Brim[][2]={{84.,53.},{84.,58.4},{86.4,61.2},{92.,62.2},{97.4,61.2},{100.2,57.8},{100.2,53.}};
        for(int J:{0,1})Cornice(Fountain,Pool+Lift(J),4,J*Eighth,0.,Brim,J?Cream:Gilt);
        for(int J:{0,1})
        {
            const FBay Basin(Pool+Lift(56.7+J*.5),J*Eighth);
            Leaf(Fountain,Basin.At(V(-85,-85,0)),Basin.At(V(85,-85,0)),Basin.At(V(85,85,0)),Basin.At(V(-85,85,0)),Water);
        }
        Octagon(Fountain,Pool,56,82,36,30,Umber);
        // A copper baluster under a gilded cup, in one skin.
        Thrown(Fountain,Pool,{{80.,24.,Lit(Copper,.6)},{84.,25.,Copper},{88.,22.4,Gleam(Copper)},{92.,17.,Lit(Copper,.6)},{99.,18.6,Copper},{111.,20.6,Gleam(Copper,.16)},{124.,17.,Copper},{137.,12.4,Lit(Copper,.7)},
            {143.,12.,Lit(Copper,.6)},{143.,12.,Deep},{146.,14.2,Crest},{149.,13.,Gilt},{153.,21.,Gilt},{157.,24.6,Crest},{161.,25.,Crest},{162.6,22.6,Gilt},{159.,10.,Deep},{158.,0.,Deep}},24);
        // A turned stem opens into a calyx, and the orb sits in that.
        Thrown(Fountain,Pool,{{158.6,7.4,Deep},{160.4,7.8,Gilt},{162.4,5.2,Crest},{165.,3.6,Deep},{169.,4.6,Gilt},{172.,3.4,Deep},
            {174.4,6.4,Gilt},{177.6,11.2,Crest},{178.4,10.6,Deep}},14);
        // The orb burns hottest above its middle, and is left open where the calyx holds it. The
        // two hoops share one pin through it.
        const FQuat Broad(V::ForwardVector,1.2),Slim(V::RightVector,.8);
        const V Heart=Pool+Lift(202),Pin=(Broad.GetAxisZ()^Slim.GetAxisZ()).GetSafeNormal();
        Thrown(Fountain,Heart,{{-25.7,8.3,Burn(Ember,.8)},{-21.8,15.9,Burn(Ember,.88)},{-15.9,21.8,Blend(Ember,Glow,.18)},{-8.3,25.7,Blend(Ember,Glow,.6)},{0.,27.,Glow},{8.3,25.7,Burn(Gleam(Glow,.2),.9)},
            {15.9,21.8,Burn(Gleam(Glow,.31),.95)},{21.8,15.9,Burn(Gleam(Glow,.3),.94)},{25.7,8.3,Burn(Gleam(Glow,.16),.88)},{27.,0.,Glow}},24);
        auto& Mesh=Kit.Art(Fountain);
        Mesh.Hoop(Kit.At(Heart),43,3.2,Gilt,40,6,Kit.Turn(Broad));
        Mesh.Hoop(Kit.At(Heart),38,2.6,Copper,36,6,Kit.Turn(Slim));
        Kit.Rod(Fountain,Heart-Pin*43.,Heart+Pin*43.,1.4,Gilt,6);
        for(int J=0;J<3;++J)Bulb(Fountain,Heart+Broad.RotateVector(Compass(J*2.1+.4)*43.),V(8.),J?Coral:Patina,14);

        // Nine lengths of cloth sag a little from the wall to a rail. A seam is laid twice,
        // once in either dye, and every length ends in a half round scallop.
        auto Dye=[](int Stripe)->const Paint&{return Stripe%2?Cream:Copper;};
        auto Cloth=[&](double X,double U){return V(X,-506.,285.)+Slant.RotateVector(V(0.,204.*U-102.,4.-3.2*sin(Pi*U)));};
        Weave(Kit.Art(Stall),17,6,[&](int J,int I){return Cloth(40.4*((J+1)/2)-61.8,I/6.);},[&](int J,int I){return Lit(Dye(J/2),.9+.02*I);},Lift(1.));
        for(int K=0;K<9;++K)
        {
            const double Drop=K%2?24.:28.;
            Weave(Kit.Art(Stall),1,8,[&](int J,int I)
                {
                    const double A=I*Pi/8.;
                    return Cloth(40.4*(K+.5-.5*cos(A))-61.8,1.)+V(0.,.8*J,-J*Drop*(.56+.44*sin(A)));
                },
                [&](int J,int){return Lit(Dye(K),J?1.:.86);},V(0.,1.,0.));
        }
        Kit.Rod(Stall,Cloth(-64.,.985)-Lift(5.),Cloth(304.,.985)-Lift(5.),3.2,Teak,10);
        Cap(Stall,FBay(V(120,-526,88),0.),V(-117,-40,-2),V(117,40,5),1.8,Cream);
        for(int J=0;J<7;++J)
        {
            // Sunfruit, dimpled where the stalk was. The counter hides what lies under them.
            const Paint& Rind=J%3==0?Coral:J%3==1?Gilt:Patina;
            Thrown(Stall,V(36+J*28,-526+9*(J%3-1),103),{{-10.6,4.6,Lit(Rind,.5)},{-7.3,9.4,Lit(Rind,.74)},{-2.6,12.,Lit(Rind,.92)},{2.6,12.,Rind},{7.,9.7,Gleam(Rind,.14)},{10.,6.,Gleam(Rind,.14)},{10.9,3.2,Lit(Rind,.9)},{9.,0.,Lit(Rind,.4)}},14);
        }

        // The chart table stands on one turned foot, and a brass rim keeps the sea on it.
        Thrown(Table,Chart,{{0.,46.,Lit(Umber,.8)},{4.,46.4,Umber},{8.,42.6,Gleam(Umber,.12)},{10.,30.,Lit(Umber,.7)},{10.,24.,Lit(Teak,.7)},{14.,21.,Teak},{32.,15.,Teak},{52.,14.,Teak},{64.,17.,Teak},{71.,26.,Teak},{74.5,38.,Lit(Teak,.7)}},24);
        Thrown(Table,Chart,{{74.,0.,Lit(Teak,.7)},{74.,72.,Lit(Teak,.8)},{76.,76.6,Teak},{80.,78.2,Teak},{85.,78.,Teak},{88.,76.8,Gleam(Teak,.1)},{88.,76.8,Deep},{90.6,76.,Gilt},{91.2,74.,Crest},{90.,72.4,Gilt},{88.3,71.8,Deep},
            {88.3,71.8,Lagoon},{88.3,0.,Lagoon}},40);
        // Two islands in relief. Their shores wander a little and begin just under the sea.
        auto Island=[&](V Spot,double Long,double Wide,double High,int Cols)
        {
            // From the shore up to the top: share of its reach, share of its height, and light.
            static constexpr double Relief[][3]={{1.,-.1,.7},{.8,.56,.88},{.45,.88,1.},{0.,1.,1.05}};
            Weave(Kit.Art(Table),3,Cols,[&](int J,int K)
                {
                    const double A=-K*2.*Pi/Cols,Reach=Relief[J][0]*(1.+.07*sin(2.*A+.6)+.05*sin(3.*A));
                    return Chart+Spot+V(Long*Reach*cos(A),Wide*Reach*sin(A),High*Relief[J][1]);
                },
                [&](int J,int){return Lit(Patina,Relief[J][2]);});
        };
        Island(V(-10,6,88.3),34,27,8.7,20);
        Island(V(37,-31,88.3),15,12,5.7,14);
        Thrown(Table,Chart+V(-14,2,0),{{95.,5.,Lit(Coral,.7)},{96.4,5.4,Coral},{99.,3.4,Coral},{107.,2.2,Coral},{109.,3.4,Coral},{112.,2.8,Gleam(Coral)},{113.6,0.,Gleam(Coral)}},10);

        for(const FBay* Case:{&Lower,&Upper})
        {
            const bool Big=Case==&Lower;
            const double X=Big?50:36,Y=Big?60:40,H=Big?100:72;
            for(double Side:{-1.,1.})
                Dress(Cargo,*Case,V(-X-2,Side*Y*.55-6,0),V(X+2,Side*Y*.55+6,H+2),Gilt);
            Dress(Cargo,*Case,V(-X-1,-Y-1,H-9),V(X+1,Y+1,H+1),Cream);
        }
    }

    // One walk per chest, in the same order. Every way in, every flight and
    // the full ring across the gate is covered once.
    void Sockets()
    {
        constexpr double L=RampartZ,T=TerraceZ;
        // Great hall, through the front gate.
        Kit.Chest(V(-690,495,0),-Pi*.5,INDEX_NONE,TEXT("Great hall"));
        Kit.Walk({V(1560,0,0),V(900,0,0),V(300,235,0),V(-180,0,0),V(-560,0,0),V(-690,355,0)});
        // Gallery, by the postern and the inner stair.
        Kit.Chest(V(-1085,-490,L),0.,Deck[2],TEXT("Great hall"));
        Kit.Walk({V(-1400,-420,0),V(-1053,-420,0),V(-1053,-260,0),V(-1053,210,L),V(-1053,330,L),V(-872,330,L),
            V(-872,-420,L),V(-940,-490,L)});
        // Bell terrace, by the -Y courtyard flight and the upper stair.
        // Over the open gallery, clear of the stair below if the bell
        // terrace falls. Keep the latch facing away from the battlement.
        Kit.Chest(V(-560,-248,T),Pi,Terrace[0],TEXT("Great hall"));
        Kit.Walk({V(1560,0,0),V(900,0,0),V(300,-235,0),V(-120,-60,0),V(-335,-40,0),V(-335,-150,0),V(-335,-605,L),
            V(-335,-688,L),V(-565,-688,L),V(-565,-470,L),V(-870,-345,L),V(-1053,-345,L),V(-1053,-260,L),
            V(-1053,230,T),V(-1053,300,T),V(-872,300,T),V(-872,-280,T),V(-700,-248,T)});
        // The two vaults. The second is entered from the coast road.
        Kit.Chest(V(802,-792,0),Pi*.75,INDEX_NONE,TEXT("West tower"));
        Kit.Walk({V(1560,0,0),V(880,0,0),V(420,-402,0),V(562,-544.5,0),V(703,-693,0)});
        Kit.Chest(V(802,792,0),-Pi*.75,INDEX_NONE,TEXT("East tower"));
        Kit.Walk({V(200,1400,0),V(200,700,0),V(200,470,0),V(420,402,0),V(562,544.5,0),V(703,693,0)});
        // The -Y deck, by the +Y flight and all the way across the gate.
        Kit.Chest(V(765.5,-834,L),Pi*.625,Vault[0],TEXT("West tower"));
        Kit.Walk({V(1560,0,0),V(900,0,0),V(300,235,0),V(-120,60,0),V(-335,40,0),V(-335,150,0),V(-335,605,L),
            V(-335,688,L),V(460,688,L),V(710,690,L),V(1130,280,L),V(1130,0,332),V(1130,-280,L),V(710,-700,L)});
        // The spyglass deck.
        Kit.Chest(V(654.5,834,L),-Pi*.375,Vault[1],TEXT("East tower"));
        Kit.Walk({V(1560,0,0),V(900,0,0),V(300,235,0),V(-120,60,0),V(-335,40,0),V(-335,150,0),V(-335,605,L),
            V(-335,688,L),V(460,688,L),V(710,700,L)});
    }

    void Build()
    {
        Grounds();
        KeepBase();
        KeepGallery();
        KeepTerrace();
        ClockTower();
        Flights();
        Ramparts();
        Bastions();
        Pavilion(V(710,-700,RampartZ),Vault[0],-22.5,112.5,-112.5,194,310,300,400,20);
        Spyglass();
        Gatehouse();
        Furnishings();
        Sockets();
    }
};
}

void SunCitadel(FNightLandscape& Site,FVector Origin,double Yaw)
{
    CitadelArt::FCitadel(Site,Origin,Yaw).Build();
}
}
