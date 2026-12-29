#include "NightLandscape.h"
#include "NightStructure.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"
#include <initializer_list>

// Miraj, the ksar of the Saffron Dunes. Local centimetres, with the path at +X.
//
//   X  1500..1850   the front range: tower, gallery, gate, gallery, bastion
//   X  -800..1250   Y -1600..-1000   south wing: dye works, blue alley, bath house
//   X -1060..1270   Y  1000..1600    north range: store and caravan hall
//   X -1900..-800   Y -1600..620     the keep, with a veranda over the court
//   the court lies between them, about a pool that holds a stone camel
//
// Walking levels are 0, 360 and 720. At 360 every roof joins in one loop: south
// terrace, tower, gate, bastion, north roof, a bridge over the west postern, the
// keep and round again. Two broad flights climb to it from the court and one
// from inside the keep. Three more reach 720: the tower's lookout, and the keep
// roof from either side. The veranda hangs off that roof on tall blue posts.
//
// What holds what. Anything that touches the earth is a root. A deck lies on the
// walls that touch its underside, an upper wall on the deck or wall under it, a
// roof on upper walls and posts, and fittings on whatever they are fixed to. A
// part falls with the last thing that carries it. A sail needs both its ends.
//
// Panels, colliders, supports, chests and walks are the same on every machine.
// Only art asks whether this process can draw.
namespace ShoalArt
{
void Miraj(FNightLandscape& Site,FVector Origin,double Yaw);

namespace MirajArt
{
using V=FVector;
using Tone=Reef::FPaint;
using Part=ENightPart;

constexpr double Quarter=UE_DOUBLE_PI*.5,Tau=UE_DOUBLE_TWO_PI;
// Finished decks, the undersides of their slabs, and how deep a root goes.
constexpr double One=360.,Two=720.,Bed=336.,Loft=696.,Sunk=-40.;
// Every flight has one section. It is 230 wide and 206 between its rails.
constexpr double Run=560.,Climb=360.,Broad=230.;
static_assert(Climb/Run<=.65 && Broad-24.>=200.);

// Sandstone that pales as it climbs, blue limewash, and one family of glazes.
const Tone Umber(0x9c5b3e,.93f,0.f,.03f),Terra(0xdb8f5e,.92f,0.f,.05f),Sand(0xf6c588,.9f,0.f,.06f),Bleach(0xffe3b4,.88f,0.f,.07f);
const Tone Brick(0xbd6a48,.9f,0.f,.04f),Cream(0xfff1d6,.88f,0.f,.07f),Rose(0xe9a98c,.9f,0.f,.05f);
const Tone Night(0x142a7c,.6f,.03f,.05f),Cobalt(0x2358d8,.62f,.02f,.06f),Haze(0x79b4ee,.8f,0.f,.06f);
const Tone Teal(0x1fb0ad,.32f,.08f,.06f),Saffron(0xffb327,.62f,0.f,.1f),Madder(0xd8452f,.7f,0.f,.07f),Plum(0x6d2b52,.8f,0.f,.03f);
const Tone Walnut(0x4e2c27,.82f),Cedar(0x96543a,.8f,0.f,.02f),Brass(0xffbf56,.35f,.5f,.14f),Amber(0xffb64c,.4f,.06f,.72f);
const Tone Water(0x36c9cc,.07f,.1f,.26f),Soot(0x2c1c2b,.9f),Frond(0x35925a,.8f,0.f,.03f),Shoot(0x9dc656,.8f,0.f,.03f);

// A wash of a wall, from its foot to its top. Street walls get a battered foot,
// beam ends and a course of cut stone without having to ask.
struct FCoat
{
    Tone Low,High;
    bool Street=false;
};
const FCoat Stone{Terra,Sand,true},Pale{Sand,Bleach},Lime{Rose,Cream},Azure{Night,Cobalt},Mist{Cobalt,Haze};

// A plane to draw on. S is a plan coordinate, X or Y as the wall runs, on both
// faces of a wall. Nothing has to be turned round in the head.
struct FFace
{
    V Base,Along,Out;
    V operator()(double S,double Z,double Proud=0.) const {return Base+Along*S+Out*Proud+V(0.,0.,Z);}
};

// A straight wall between two corners. It runs along its longer side.
struct FWall
{
    V Lo,Hi;
    bool Cross;
    FWall(V Low,V High):Lo(Low),Hi(High),Cross(High.Y-Low.Y>High.X-Low.X){}
    double S0() const {return Cross?Lo.Y:Lo.X;}
    double S1() const {return Cross?Hi.Y:Hi.X;}
    // T is 0 on the face toward -X or -Y and 1 on the other.
    V At(double S,double T,double Z) const
    {
        return Cross?V(FMath::Lerp(Lo.X,Hi.X,T),S,Z):V(S,FMath::Lerp(Lo.Y,Hi.Y,T),Z);
    }
    FFace Face(bool Back) const
    {
        const double S=Back?1.:-1.;
        return Cross?FFace{V(Back?Hi.X:Lo.X,0,0),V(0,1,0),V(S,0,0)}:FFace{V(0,Back?Hi.Y:Lo.Y,0),V(1,0,0),V(0,S,0)};
    }
};

// An opening through a wall. All those in one wall share a sill and a head.
struct FHole
{
    double Mid,Half;
};

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
static Tone Blend(const Tone& From,const Tone& To,double T)
{
    Tone Mix=From;
    Mix.Color=FMath::Lerp(From.Color,To.Color,float(FMath::Clamp(T,0.,1.)));
    return Mix;
}
// Blend keeps the finish of its first paint. This takes the finish along as well.
static Tone Melt(const Tone& From,const Tone& To,double T)
{
    const float S=float(FMath::Clamp(T,0.,1.));
    return Tone(FMath::Lerp(From.Color,To.Color,S),FMath::Lerp(From.Rough,To.Rough,S),FMath::Lerp(From.Metal,To.Metal,S));
}
// The same paint in more light or in less. Its glow stays what it was.
static Tone Lit(Tone Paint,double Light)
{
    const float Glow=Paint.Color.A;
    Paint.Color*=float(Light);
    Paint.Color.A=Glow;
    return Paint;
}
// Where an edge or a rise catches the sun.
static Tone Gleam(const Tone& Paint,double T=.2){return Blend(Paint,Cream,T);}
// Cloth reads its share of each gust from the channel that holds roughness.
static Tone Sway(Tone Paint,double Slack)
{
    Paint.Rough=float(Slack);
    Paint.Metal=0.f;
    return Paint;
}

// One ring of something turned: its height, its distance from the axis and its paint.
struct FRing
{
    double Z,R;
    Tone Paint;
};
// One cut through something grown or modelled: its middle, half its breadth along the
// side of the whole, half its depth square to that, and its paint.
struct FCut
{
    V At;
    double Wide,Deep;
    Tone Paint;
};
// One cut through a beast, in its own plane: the place of its back, that of its belly, and
// half its breadth between them. Its flanks may run on past the middle by Lobe. Peak draws
// the upper half in, as a hump does.
struct FGirth
{
    double X0,Z0,X1,Z1,Half,Lobe=0.,Peak=0.;
};
// A muscle on both flanks, or a hollow in them: its middle, its reach along and up, how far
// it leans ahead for every step up, and its height.
struct FMuscle
{
    double X,Z,Long,Tall,Lean,High;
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
// Lays the band between two closed rings of corners that are lit already. Each begins at its
// first corner and has so many. Those of the plainer ring are shared out over those of the
// finer one, and a ring of one corner is a point.
static void Splice(Reef::FReefMesh& Mesh,int Low,int Below,int High,int Above)
{
    const int Fine=FMath::Max(Below,Above);
    auto Corner=[Fine](int First,int Count,int Step){return First+Step*Count/Fine%Count;};
    for(int K=0;K<Fine;++K)
    {
        const int A=Corner(Low,Below,K),B=Corner(Low,Below,K+1),D=Corner(High,Above,K+1),E=Corner(High,Above,K);
        if(A!=B)Stitch(Mesh,A,B,D);
        if(D!=E)Stitch(Mesh,A,D,E);
    }
}
// A place on the smooth line through a row of marks. T counts them.
template<int Count> static FVector2D Through(const double (&Marks)[Count][2],double T)
{
    const int K=FMath::Clamp(int(T),0,Count-2);
    const double U=T-K;
    auto Mix=[&](int Axis)
    {
        const double P=Marks[FMath::Max(K-1,0)][Axis],Q=Marks[K][Axis],R=Marks[K+1][Axis],S=Marks[FMath::Min(K+2,Count-1)][Axis];
        return Q+.5*U*(R-P+U*(2.*P-5.*Q+4.*R-S+U*(3.*(Q-R)+S-P)));
    };
    return FVector2D(Mix(0),Mix(1));
}
// Joins all rows of corners since First into one skin that is lit as a curve. Seen from
// the side that shows, columns run to the right when the rows run up. A closed skin
// goes on from the end of a row to its start. A row may draw together into a point, and
// a row that is laid twice changes the paint but not the light.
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
    for(int J=1;J<Rows;++J)for(int K=0;K<Spans;++K)
    {
        const int A=First+(J-1)*Cols+K,B=First+(J-1)*Cols+(K+1)%Cols;
        Sew(A,B+Cols,A+Cols);
        Sew(A,B,B+Cols);
    }
    for(int J=1;J<Rows;++J)for(int K=0;K<Cols;++K)
    {
        const int Here=First+J*Cols+K,Below=Here-Cols;
        if(!P[Here].Equals(P[Below],.001))continue;
        N[Here]+=N[Below];
        N[Below]=N[Here];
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
static void Weather(Reef::FReefMesh& Mesh,int First,double Under,double Above=1.)
{
    for(int K=First;K<Mesh.P.Num();++K)
    {
        FLinearColor& Color=Mesh.Colors[K];
        const float Glow=Color.A;
        Color*=float(FMath::Lerp(Under,Above,.5+.5*Mesh.N[K].Z));
        Color.A=Glow;
    }
}
// Lights all corners since First by the faces laid since Start, each by its share.
static void Relight(Reef::FReefMesh& Mesh,int First,int Start)
{
    auto& N=Mesh.N;
    for(int K=First;K<N.Num();++K)N[K]=V::ZeroVector;
    for(int T=Start;T+2<Mesh.I.Num();T+=3)
    {
        const int A=Mesh.I[T],B=Mesh.I[T+1],D=Mesh.I[T+2];
        const V Area=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        N[A]+=Area;
        N[B]+=Area;
        N[D]+=Area;
    }
    for(int K=First;K<N.Num();++K)N[K]=N[K].GetSafeNormal(UE_SMALL_NUMBER,V::UpVector);
}

// A place on the skin of a beast. T counts its cuts, and A goes round from the back over the
// flank on +Y to the belly. A strap lies off the skin by Proud.
static V Hide(TConstArrayView<FGirth> Cuts,TConstArrayView<FMuscle> Muscles,double T,double A,double Proud=0.)
{
    const int At=FMath::Clamp(int(T),0,Cuts.Num()-2);
    const FGirth& Near=Cuts[At];
    const FGirth& Far=Cuts[At+1];
    const double U=T-At,Over=cos(A),Across=sin(A),Half=FMath::Lerp(Near.Half,Far.Half,U);
    const V Back=FMath::Lerp(V(Near.X0,0,Near.Z0),V(Far.X0,0,Far.Z0),U),Belly=FMath::Lerp(V(Near.X1,0,Near.Z1),V(Far.X1,0,Far.Z1),U);
    const V Up=(Back-Belly)*.5;
    V Spot=(Back+Belly)*.5+Up*(Over*(1.+Proud/FMath::Max(1.,Up.Size())));
    Spot.X+=FMath::Lerp(Near.Lobe,Far.Lobe,U)*Across*Across;
    Spot.Y=(Half*(1.-FMath::Lerp(Near.Peak,Far.Peak,U)*Over)+Proud)*Across;
    double Swell=0.;
    for(const FMuscle& Each:Muscles)
    {
        const double Rise=Spot.Z-Each.Z,Q=FMath::Square((Spot.X-Each.X-Each.Lean*Rise)/Each.Long)+FMath::Square(Rise/Each.Tall);
        if(Q<1.)Swell+=Each.High*FMath::Square(1.-Q*Q);
    }
    // It runs out before it comes to the middle, and wherever the body closes.
    Spot.Y+=Swell*FMath::Min(1.,Half/9.)*FMath::Clamp(1.6*Across,-1.,1.);
    return Spot;
}
// A cut between two others. One curve runs through all that are given, and T counts those.
static FGirth Flowing(TConstArrayView<FGirth> Cuts,double T)
{
    const int Last=Cuts.Num()-1,At=FMath::Clamp(int(T),0,Last-1);
    const double U=T-At;
    const FGirth& A=Cuts[FMath::Max(At-1,0)];
    const FGirth& B=Cuts[At];
    const FGirth& C=Cuts[At+1];
    const FGirth& D=Cuts[FMath::Min(At+2,Last)];
    auto Mix=[U](double P,double Q,double R,double S){return Q+.5*U*(R-P+U*(2.*P-5.*Q+4.*R-S+U*(3.*(Q-R)+S-P)));};
    return {Mix(A.X0,B.X0,C.X0,D.X0),Mix(A.Z0,B.Z0,C.Z0,D.Z0),Mix(A.X1,B.X1,C.X1,D.X1),Mix(A.Z1,B.Z1,C.Z1,D.Z1),
        FMath::Max(0.,Mix(A.Half,B.Half,C.Half,D.Half)),Mix(A.Lobe,B.Lobe,C.Lobe,D.Lobe),Mix(A.Peak,B.Peak,C.Peak,D.Peak)};
}

// The camel of the vane, the gate and the murals, in hundredths of its height from the ground
// up. One skin runs from under its tail over the hump and up the neck to the nose.
constexpr FGirth Strider[]={
    {-38.8,57.5,-38.8,57.5,0},{-37.4,65.5,-38,50,5.2},{-32,70.2,-32,45,8},{-19.5,73.8,-18.5,43,9.8,0,.15},{-14.4,82,-12.5,42.8,10,0,.4},
    {-9.6,89.4,-7,42.7,10,0,.52},{-3.5,93,-1.5,42.7,10,0,.58},{2.8,89.7,4,43,10,0,.52},{8,82.4,9,43.4,9.8,0,.4},{13.6,73.8,15,44,9.4,0,.15},
    {26,67.6,27.5,45.6,7.7},{32.2,66.8,36.5,48.8,6},{36.8,69.6,43.4,55.6,4.9},{40.6,75.8,48.4,66.2,4.2},{43.4,84,51.8,78.4,3.7},{45,92.4,54.2,89,3.5},
    {46.8,99.2,56.4,91,3.6},{51.2,101.3,59,90.4,3.9},{57,99.2,62.4,89.3,3.7},{63.5,95.6,66.6,88.2,3},{72.4,91.2,72,86.6,2.4},{74,88.6,74,88.6,0}};
// Its haunch, its shoulder and its cheek.
constexpr FMuscle Sinews[]={{-25,51,12,15,-.2,2.4},{21,51,11,15,-.2,2.2},{54,94,6,4,0,1.4}};
// An ear and the tail in the same units, and one leg about the line it stands on. Every entry
// is a place, a height, half the depth and half the thickness.
constexpr double Wisps[][4]={
    {49.2,98.5,0.,0.},{48.7,102.,1.5,1.},{47.8,105.5,0.,0.},
    {-35.,66.,0.,0.},{-36.8,61.,1.7,1.4},{-38.4,50.,1.3,1.2},{-38.6,42.,2.3,1.7},{-38.,37.,0.,0.}};
constexpr double Shank[][4]={{0.,54.,0.,0.},{0.,46.,6.2,4.2},{-2.,30.,3.4,2.6},{-.6,16.,2.7,2.1},{-1.6,4.,2.3,2.},{-.8,.4,3.6,2.8},{-.6,-.4,0.,0.}};
// Where the lines of its four legs stand.
constexpr double Stance[]={-30.,-17.5,17.,28.5};
// The crown of a date palm in the murals. Each frond bends over one place and ends in another.
// Then come the number of its leaflets to a side, and its light, by which it stands off from
// its neighbours.
constexpr double Fronds[][6]={
    {-.13,.98,-.42,.69,7,1.},{.29,.99,.56,.68,7,1.},{-.05,1.05,-.25,.93,6,.86},{.18,1.06,.37,.94,6,.86},
    {-.07,.83,-.31,.55,6,.92},{.24,.83,.45,.53,6,.92},{.01,.9,.04,1.05,5,1.06},{.13,.77,.24,.5,4,1.06}};
// A bunch of dates under it: the way out from the heart, the way up, and half the breadth.
constexpr double Dates[][3]={
    {.01,-.004,.006},{.052,-.006,.007},{.084,-.036,.011},{.092,-.064,.026},{.093,-.086,.021},{.094,-.108,.027},{.093,-.134,.02},{.092,-.16,0.}};

struct FKsar
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, chest or walk reads this.
    const bool Ornate;
    // Uneven glazes and plaster. It never moves anything that can be touched.
    FRandomStream Kiln;

    FKsar(FNightLandscape& Site,V Origin,double Yaw)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Kiln(50417){}

    // ---- Parts ----------------------------------------------------------------------

    int Make(Part Type,std::initializer_list<int> Under={},int Strength=0)
    {
        const int Id=Kit.Panel(Type,Strength);
        for(const int Base:Under)Kit.RestOn(Id,Base);
        return Id;
    }
    // Boxes by two opposite corners. Stop collides, Trim is seen and Mass is both.
    void Stop(int Id,V Lo,V Hi){Kit.Block(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs());}
    void Trim(int Id,V Lo,V Hi,const Tone& Paint)
    {
        if(Ornate)Kit.Box(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Paint);
    }
    void Mass(int Id,V Lo,V Hi,const Tone& Paint){Stop(Id,Lo,Hi);Trim(Id,Lo,Hi,Paint);}
    // A box washed from one paint at its foot to another at its head.
    void Tint(int Id,V Lo,V Hi,const Tone& Low,const Tone& High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const double Middle=Kit.At((Lo+Hi)*.5).Z;
        Trim(Id,Lo,Hi,Low);
        for(int K=First;K<Mesh.P.Num();++K)if(Mesh.P[K].Z>Middle)Mesh.Colors[K]=High.Color;
    }

    // A flat facet that looks along Toward, whichever way its corners go round.
    // The first two corners take Low and the others High. A facet may close to a point
    // in its last two corners, and then it is a single triangle.
    int Sheet(Reef::FReefMesh& Mesh,V P0,V P1,V P2,V P3,V Toward,const Tone& Low,const Tone& High) const
    {
        P0=Kit.At(P0);P1=Kit.At(P1);P2=Kit.At(P2);P3=Kit.At(P3);
        const V Facing=Kit.Heading.RotateVector(Toward);
        V Normal=((P2-P0)^(P3-P1)).GetSafeNormal(UE_SMALL_NUMBER,Facing.GetSafeNormal());
        const bool Turned=(Normal|Facing)<0.;
        if(Turned)Normal=-Normal;
        const int First=Mesh.P.Num();
        Mesh.Vertex(P0,Normal,Low);Mesh.Vertex(P1,Normal,Low);Mesh.Vertex(P2,Normal,High);Mesh.Vertex(P3,Normal,High);
        Stitch(Mesh,First,First+2,First+1);
        Stitch(Mesh,First,First+3,First+2);
        return First;
    }
    void Leaf(int Id,V P0,V P1,V P2,V P3,V Toward,const Tone& Low,const Tone& High)
    {
        if(Ornate)Sheet(Kit.Art(Id),P0,P1,P2,P3,Toward,Low,High);
    }
    void Leaf(int Id,V P0,V P1,V P2,V P3,V Toward,const Tone& Paint){Leaf(Id,P0,P1,P2,P3,Toward,Paint,Paint);}
    // A facet of something round. Every corner says which way the light finds it, and the
    // next facet goes on from there.
    void Cell(int Id,V P0,V P1,V P2,V P3,std::initializer_list<V> Ways,const Tone& Low,const Tone& High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V* Way=Ways.begin();
        const int First=Sheet(Mesh,P0,P1,P2,P3,Way[0]+Way[1]+Way[2]+Way[3],Low,High);
        for(int I=0;I<4;++I)Mesh.N[First+I]=Kit.Heading.RotateVector(Way[I]);
    }
    // Three corners. The last of them takes High.
    void Chip(int Id,V P0,V P1,V P2,V Toward,const Tone& Low,const Tone& High)
    {
        if(!Ornate)return;
        P0=Kit.At(P0);P1=Kit.At(P1);P2=Kit.At(P2);
        auto& Mesh=Kit.Art(Id);
        const V Facing=Kit.Heading.RotateVector(Toward);
        V Normal=((P1-P0)^(P2-P0)).GetSafeNormal(UE_SMALL_NUMBER,Facing.GetSafeNormal());
        if((Normal|Facing)<0.)Normal=-Normal;
        const int First=Mesh.P.Num();
        Mesh.Vertex(P0,Normal,Low);Mesh.Vertex(P1,Normal,Low);Mesh.Vertex(P2,Normal,High);
        Stitch(Mesh,First,First+2,First+1);
    }
    void Turned(int Id,V Foot,double Z0,double Z1,double R0,double R1,const Tone& Paint,int Steps=8,double From=0.)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(Foot),Z0,Z1,R0,R1,Paint,Steps,From,From+Tau,Kit.Turn());
    }
    void Pole(int Id,V From,V To,double R,const Tone& Paint,int Sides=5)
    {
        if(Ornate)Kit.Rod(Id,From,To,R,Paint,Sides);
    }
    void Ball(int Id,V Center,V Size,const Tone& Paint,int Steps=8,FQuat Lie=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mesh.Globe(Kit.At(Center),Size,Paint,Steps,Kit.Turn(Lie));
        Weather(Mesh,First,.68,1.04);
    }
    Tone Fired(const Tone& Glaze)
    {
        Tone Mix=Glaze;
        const float Shine=Mix.Color.A;
        Mix.Color*=Kiln.FRandRange(.86f,1.13f);
        Mix.Color.A=Shine;
        return Mix;
    }

    // ---- Rounded work -----------------------------------------------------------------

    // Turned on a wheel. The rings run up the outside, over the rim and down within it.
    void Thrown(int Id,V Foot,std::initializer_list<FRing> Rings,int Sides,double Under=1.,FQuat Lie=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const V Base=Kit.At(Foot);
        const FQuat Pose=Kit.Turn(Lie);
        for(const FRing& Ring:Rings)for(int K=0;K<Sides;++K)
            Mesh.Vertex(Base+Pose.RotateVector(Compass(-K*Tau/Sides)*Ring.R+Lift(Ring.Z)),V::UpVector,Ring.Paint);
        Knit(Mesh,First,Sides,true);
        if(Under<1.)Weather(Mesh,First,Under);
    }
    // Grown or modelled along a line that stays in one plane, with Side square to it. An
    // end closes where its cut has no size.
    void Grown(Reef::FReefMesh& Mesh,TConstArrayView<FCut> Cuts,V Side,int Sides,double Under=1.) const
    {
        const int First=Mesh.P.Num(),Last=Cuts.Num()-1;
        for(int J=0;J<=Last;++J)
        {
            const FCut& Cut=Cuts[J];
            const V Ahead=Cuts[FMath::Min(J+1,Last)].At-Cuts[FMath::Max(J-1,0)].At,Down=(Side^Ahead).GetSafeNormal();
            for(int K=0;K<Sides;++K)
            {
                const double A=K*Tau/Sides-Quarter;
                Mesh.Vertex(Kit.At(Cut.At+Side*(cos(A)*Cut.Wide)+Down*(sin(A)*Cut.Deep)),V::UpVector,Cut.Paint);
            }
        }
        Knit(Mesh,First,Sides,true);
        if(Under<1.)Weather(Mesh,First,Under);
    }
    // A skin of Rows by Cols cells over any form. A sheet shows the side that looks along
    // Toward. Without one the skin closes around its rows, which then run as Knit wants.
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
    // A skin over rows of corners that run round a piece, counter-clockwise from above when
    // the rows go up. Small ware stands about by the hundred, so a row that draws together
    // takes one corner here, and not one for every column as in Weave. A row that is laid
    // twice is a clean edge: of the paint if the two differ in it, or else of the light.
    template<class TWhere,class TDye> void Mould(Reef::FReefMesh& Mesh,int Rows,int Cols,TWhere Where,TDye Dye) const
    {
        const int First=Mesh.P.Num(),Start=Mesh.I.Num();
        TArray<int,TInlineAllocator<8>> Edges;
        int Low=First;
        bool Shut=false;
        for(int J=0;J<=Rows;++J)
        {
            const bool Point=Where(J,0).Equals(Where(J,1),.001);
            const int High=Mesh.P.Num();
            for(int K=0;K<(Point?1:Cols);++K)Mesh.Vertex(Kit.At(Where(J,K)),V::UpVector,Dye(J,K));
            const bool Twice=J>0 && !Point && !Shut && Mesh.P[High].Equals(Mesh.P[Low],.001);
            if(Twice && Mesh.Colors[High]!=Mesh.Colors[Low])Edges.Add(High);
            for(int K=0;J>0 && !Twice && K<Cols;++K)
            {
                const int Next=(K+1)%Cols;
                if(!Shut)Mesh.Tri(Low+K,Point?High:High+Next,Low+Next);
                if(!Point)Mesh.Tri(Shut?Low:Low+K,High+K,High+Next);
            }
            Low=High;
            Shut=Point;
        }
        Relight(Mesh,First,Start);
        for(const int Edge:Edges)for(int K=Edge;K<Edge+Cols;++K)
        {
            const V Shared=(Mesh.N[K]+Mesh.N[K-Cols]).GetSafeNormal(UE_SMALL_NUMBER,V::UpVector);
            Mesh.N[K]=Shared;
            Mesh.N[K-Cols]=Shared;
        }
    }
    // Turned ware in such a skin. It is listed like Thrown, from the foot up the outside,
    // over the rim and down within it.
    void Spun(int Id,V Foot,std::initializer_list<FRing> Rings,int Sides,double Under=1.,FQuat Lie=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const FRing* Ring=Rings.begin();
        Mould(Mesh,int(Rings.size())-1,Sides,[&](int J,int K){return Foot+Lie.RotateVector(Compass(K*Tau/Sides)*Ring[J].R+Lift(Ring[J].Z));},
            [&](int J,int){return Ring[J].Paint;});
        if(Under<1.)Weather(Mesh,First,Under);
    }
    // A block whose upper edges are eased. The ease is lit from the side round to the
    // top, so it takes a soft highlight while the broad faces stay crisp. A long course
    // keeps its two ends square, to meet the next one.
    void Coping(int Id,V From,V To,double Ease,const Tone& Paint)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Lo=From.ComponentMin(To),Hi=From.ComponentMax(To),Size=Hi-Lo;
        const double X[]={Lo.X,Hi.X,Hi.X,Lo.X},Y[]={Lo.Y,Lo.Y,Hi.Y,Hi.Y};
        const double EaseX=Size.X>4.*Size.Y?0.:Ease,EaseY=Size.Y>4.*Size.X?0.:Ease;
        auto Edge=[&](int At,double Z){return V(X[At%4],Y[At%4],Z);};
        auto Rim=[&](int At){return V(X[At%4]+(At%4==0 || At%4==3?EaseX:-EaseX),Y[At%4]+(At%4<2?EaseY:-EaseY),Hi.Z);};
        const Tone Low=Lit(Paint,.8),Bright=Gleam(Paint);
        for(int K=0;K<4;++K)
        {
            const V Out=K%2?V(K==1?1.:-1.,0,0):V(0,K?1.:-1.,0);
            Sheet(Mesh,Edge(K,Lo.Z),Edge(K+1,Lo.Z),Edge(K+1,Hi.Z-Ease),Edge(K,Hi.Z-Ease),Out,Low,Paint);
            const int First=Sheet(Mesh,Edge(K,Hi.Z-Ease),Edge(K+1,Hi.Z-Ease),Rim(K+1),Rim(K),Out+Lift(1.),Paint,Bright);
            for(int I=0;I<4;++I)Mesh.N[First+I]=I<2?Kit.Heading.RotateVector(Out):V::UpVector;
        }
        Sheet(Mesh,Rim(0),Rim(1),Rim(2),Rim(3),Lift(1.),Paint,Paint);
        Sheet(Mesh,Edge(0,Lo.Z),Edge(1,Lo.Z),Edge(2,Lo.Z),Edge(3,Lo.Z),Lift(-1.),Low,Low);
    }
    // A gilt knop with a bead on its neck. It sits on Foot and ends in a point.
    void Finial(int Id,V Foot,double R,double High,int Sides=10)
    {
        const Tone Deep=Lit(Brass,.58),Bright=Gleam(Brass,.35);
        Spun(Id,Foot,{{0.,.6*R,Deep},{.1*High,.64*R,Brass},{.2*High,.34*R,Deep},{.32*High,.82*R,Brass},{.43*High,R,Brass},
            {.6*High,.72*R,Bright},{.72*High,.26*R,Deep},{.82*High,.36*R,Brass},{High,0.,Bright}},Sides);
    }
    // A shallow dish with a rolled rim and a burnished middle.
    void Tray(int Id,V Foot,double R,const Tone& Glaze)
    {
        Spun(Id,Foot,{{0.,.84*R,Lit(Glaze,.52)},{2.2,R,Glaze},{3.2,.98*R,Gleam(Glaze,.38)},{2.8,.945*R,Gleam(Glaze,.2)},{1.8,.84*R,Lit(Glaze,.72)},
            {1.6,.5*R,Lit(Glaze,.9)},{1.7,0.,Gleam(Glaze,.14)}},R<20.?24:R<30.?28:32);
    }
    // A small cup without a handle, with tea in it. It stands on a foot ring, which reaches down
    // into the dish below it, and its lip is as thick as its wall.
    void Cup(int Id,V Foot,const Tone& Glaze)
    {
        Tone Tea=Lit(Cedar,.6);
        Tea.Rough=.27f;
        Spun(Id,Foot,{{-.4,2.1,Lit(Glaze,.5)},{.7,2.4,Glaze},{1.2,2.05,Lit(Glaze,.6)},{3.6,3.25,Lit(Glaze,.94)},{6.8,3.75,Gleam(Glaze,.2)},
            {7.4,3.5,Gleam(Glaze,.36)},{7.,3.15,Gleam(Glaze,.14)},{5.6,2.9,Lit(Glaze,.7)},{5.6,2.9,Tea},{5.7,0.,Gleam(Tea)}},12);
    }
    // An orange, or any fruit like it, dimpled round its stalk and never quite upright.
    void Orange(int Id,V Center,double R,const Tone& Skin,double Lean)
    {
        Spun(Id,Center,{{-.95*R,0.,Lit(Skin,.6)},{-.67*R,.72*R,Lit(Skin,.68)},{-.08*R,R,Lit(Skin,.9)},{.54*R,.83*R,Skin},{.86*R,.38*R,Gleam(Skin,.16)},{.7*R,0.,Lit(Cedar,.6)}},
            10,1.,FQuat(Compass(Lean),.4));
    }
    // A roll of paper that lies along Y. Either end shows the turns it is made of.
    void Scroll(int Id,V Center,double Half,double R,const Tone& Paper)
    {
        const Tone Dark=Lit(Paper,.46),Edge=Lit(Paper,.78);
        Spun(Id,Center,{{1.4-Half,0.,Dark},{-Half,.46*R,Paper},{-Half,.84*R,Edge},{.9-Half,R,Paper},{Half-.9,R,Paper},{Half,.84*R,Edge},{Half,.46*R,Paper},{Half-1.4,0.,Dark}},
            9,.66,FQuat::FindBetweenNormals(V::UpVector,V(0,1,0)));
    }
    // A folded cloth. Its two soft folds lie at the ends of X, or else at the ends of Y.
    void Folded(int Id,V Lo,V Hi,const Tone& Dye,bool AcrossX)
    {
        if(!Ornate)return;
        // The section: which end a corner is at, how far in from it and how high. Both are
        // shares of the thickness.
        static constexpr double Round[][3]={{0.,.36,0.},{1.,-.36,0.},{1.,0.,.3},{1.,0.,.7},{1.,-.36,1.},{0.,.36,1.},{0.,0.,.7},{0.,0.,.3}};
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const double Tall=Hi.Z-Lo.Z;
        Mould(Mesh,5,8,[&](int J,int K)
            {
                const bool Cap=J%5==0,Far=J>2;
                const double T=Cap?.5:Round[K][0],In=Cap?0.:Round[K][1]*Tall,Z=Lo.Z+Tall*(Cap?.5:Round[K][2]);
                return AcrossX?V(FMath::Lerp(Lo.X,Hi.X,T)+In,Far?Lo.Y:Hi.Y,Z):V(Far?Hi.X:Lo.X,FMath::Lerp(Lo.Y,Hi.Y,T)+In,Z);
            },[&](int J,int){return J<2 || J>3?Lit(Dye,.8):Dye;});
        Weather(Mesh,First,.7);
    }
    // Fodder or grain, heaped on a board.
    void Mound(int Id,V Center,V Half,const Tone& Paint)
    {
        if(!Ornate)return;
        static constexpr double Slope[][2]={{1.,0.},{.93,.36},{.7,.76},{.36,.96},{0.,1.}};
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mould(Mesh,4,12,[&](int J,int K)
            {
                const double A=K*Tau/12.,R=Slope[J][0]*(1.+.07*sin(3.*A+1.7*J+Center.X));
                return Center+V(cos(A)*R*Half.X,sin(A)*R*Half.Y,Slope[J][1]*Half.Z);
            },[&](int,int){return Paint;});
        Weather(Mesh,First,.62,1.05);
    }
    // Still water that deepens away from its rim.
    void Pond(int Id,double X0,double X1,double Y0,double Y1,double Z)
    {
        if(!Ornate)return;
        const Tone Shoal=Gleam(Water,.24),Middle=Lit(Water,.6),Depth=Lit(Water,.34);
        Weave(Kit.Art(Id),4,4,[&](int J,int K)
            {
                static constexpr double Share[]={0.,.16,.5,.84,1.};
                return V(FMath::Lerp(X0,X1,Share[J]),FMath::Lerp(Y0,Y1,Share[K]),Z);
            },
            [&](int J,int K){return J%4==0 || K%4==0?Shoal:J==2 && K==2?Depth:Middle;},Lift(1.));
    }
    // A brass spout and the water that falls from it in an arc. Long is how far the pipe
    // stands out, and Fling how much farther the water gets while it falls by Drop.
    void Spout(int Id,const FFace& F,double S,double Z,double Long,double Fling,double Drop)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        TArray<FCut,TInlineAllocator<16>> Pipe,Jet;
        Pipe.Add({F(S,Z,-1.),6.5,6.5,Lit(Brass,.55)});
        Pipe.Add({F(S,Z,2.6),6.2,6.2,Brass});
        Pipe.Add({F(S,Z,4.6),3.7,3.7,Lit(Brass,.7)});
        Pipe.Add({F(S,Z-.5,.7*Long),3.4,3.4,Brass});
        Pipe.Add({F(S,Z-1.5,Long),4.6,4.6,Gleam(Brass,.3)});
        Pipe.Add({F(S,Z-1.6,Long+.6),2.4,2.4,Soot});
        Grown(Mesh,Pipe,F.Along,8);
        for(int K=0;K<=6;++K)
        {
            const double T=K/6.;
            Jet.Add({F(S,Z-1.6-Drop*T*T,Long-1.+Fling*T),2.5+.9*T,2.3-.4*T,Blend(Water,Haze,.7*T*T)});
        }
        Grown(Mesh,Jet,F.Along,6);
        // It breaks where it lands, in one low ring.
        const Tone Foam=Gleam(Water,.7);
        Thrown(Id,F(S,Z-1.6-Drop,Long-1.+Fling),{{.9,11.,Blend(Water,Haze,.3)},{1.6,8.,Foam},{1.2,5.,Water},{2.4,2.6,Foam},{2.6,0.,Foam}},10);
    }

    // ---- Work on a face ---------------------------------------------------------------

    void Plate(int Id,const FFace& F,double S0,double S1,double Z0,double Z1,double Proud,const Tone& Paint)
    {
        Leaf(Id,F(S0,Z0,Proud),F(S1,Z0,Proud),F(S1,Z1,Proud),F(S0,Z1,Proud),F.Out,Paint);
    }
    // Seen from outside, Along runs the other way on half of the faces. This is -1 on those. A
    // skin that closes round something on a face follows it, or it would be lit from within.
    static double Handed(const FFace& F){return ((F.Along^Lift(1.))|F.Out)<0.?-1.:1.;}
    // A bar fixed to a wall. The side that is let into the wall never shows, so it is
    // not laid. Ends has 1 for an upper end on show and 2 for a lower one, since many a bar
    // runs in under another. There are more of these than of anything else.
    void Rib(int Id,const FFace& F,double S0,double S1,double Z0,double Z1,double Proud,const Tone& Paint,int Ends=3)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const double Left=FMath::Min(S0,S1),Right=FMath::Max(S0,S1),Low=FMath::Min(Z0,Z1),High=FMath::Max(Z0,Z1);
        Sheet(Mesh,F(Left,Low,Proud),F(Right,Low,Proud),F(Right,High,Proud),F(Left,High,Proud),F.Out,Paint,Paint);
        Sheet(Mesh,F(Left,Low,-1.),F(Left,Low,Proud),F(Left,High,Proud),F(Left,High,-1.),-F.Along,Paint,Paint);
        Sheet(Mesh,F(Right,Low,-1.),F(Right,Low,Proud),F(Right,High,Proud),F(Right,High,-1.),F.Along,Paint,Paint);
        if(Ends&1)Sheet(Mesh,F(Left,High,-1.),F(Right,High,-1.),F(Right,High,Proud),F(Left,High,Proud),Lift(1.),Paint,Paint);
        if(Ends&2)Sheet(Mesh,F(Left,Low,-1.),F(Right,Low,-1.),F(Right,Low,Proud),F(Left,Low,Proud),Lift(-1.),Paint,Paint);
    }
    void Gem(int Id,const FFace& F,double S,double Z,double Wide,double Tall,double Proud,const Tone& Paint)
    {
        Leaf(Id,F(S-Wide,Z,Proud),F(S,Z-Tall,Proud),F(S+Wide,Z,Proud),F(S,Z+Tall,Proud),F.Out,Paint);
    }
    // A stone cut to a blunt point. Its four sides each take their own light, and all of
    // them pale towards the tip.
    void Stud(int Id,const FFace& F,double S,double Z,double Wide,double Tall,double High,const Tone& Paint)
    {
        const V Tip=F(S,Z,High),West=F(S-Wide,Z),East=F(S+Wide,Z),Base=F(S,Z-Tall),Crown=F(S,Z+Tall);
        const Tone Low=Lit(Paint,.76),Bright=Gleam(Paint);
        Chip(Id,West,Base,Tip,F.Out,Low,Bright);
        Chip(Id,Base,East,Tip,F.Out,Low,Bright);
        Chip(Id,East,Crown,Tip,F.Out,Low,Bright);
        Chip(Id,Crown,West,Tip,F.Out,Low,Bright);
    }
    // A jewel in a gilt setting. Its point is cut back to a table, and the four sides
    // deepen towards the metal. Seat is how far whatever it is set in stands out.
    void Jewel(int Id,const FFace& F,double S,double Z,double Wide,double Tall,double High,const Tone& Paint,double Seat=0.)
    {
        if(!Ornate)return;
        static constexpr double Points[][2]={{-1.,0.},{0.,-1.},{1.,0.},{0.,1.}};
        auto Rim=[&](int At,double Size,double Proud){return F(S+Points[At%4][0]*Wide*Size,Z+Points[At%4][1]*Tall*Size,Seat+Proud);};
        const Tone Deep=Lit(Paint,.5),Bright=Gleam(Paint,.32);
        Gem(Id,F,S,Z,Wide+4.5,Tall+5.5,Seat+.8,Brass);
        for(int K=0;K<4;++K)Leaf(Id,Rim(K,1.,1.5),Rim(K+1,1.,1.5),Rim(K+1,.48,High),Rim(K,.48,High),F.Out,Deep,Paint);
        Leaf(Id,Rim(0,.48,High),Rim(1,.48,High),Rim(2,.48,High),Rim(3,.48,High),F.Out,Paint,Bright);
    }
    // A pane with a lamp behind it. It burns in the middle and smoulders at the frame.
    void Pane(int Id,const FFace& F,double S,double Z0,double Z1,double Half,double Proud)
    {
        if(!Ornate)return;
        Tone Heart=Gleam(Amber,.4),Ember=Blend(Amber,Madder,.45);
        Heart.Color.A=.27f;
        Ember.Color.A=.11f;
        const Tone Between=Blend(Ember,Amber,.62);
        Weave(Kit.Art(Id),2,2,[&](int J,int K){return F(S+(K-1.)*Half,FMath::Lerp(Z0,Z1,J*.5),Proud);},
            [&](int J,int K){return J==1 && K==1?Heart:J==1 || K==1?Between:Ember;},F.Out);
    }
    // Heat over the dunes. The zigzag is the mark of the house.
    void Shimmer(int Id,const FFace& F,double S0,double S1,double Z,double High,double Swing,double Proud,const Tone& Paint,double Pitch=46.)
    {
        if(!Ornate || S1-S0<8.)return;
        const int Count=2*FMath::Max(1,FMath::RoundToInt((S1-S0)/(2.*Pitch)));
        const double Step=(S1-S0)/Count;
        for(int K=0;K<Count;++K)
        {
            const double Z0=Z+(K%2?Swing:0.),Z1=Z+(K%2?0.:Swing),S=S0+K*Step;
            Leaf(Id,F(S,Z0,Proud),F(S+Step,Z1,Proud),F(S+Step,Z1+High,Proud),F(S,Z0+High,Proud),F.Out,Paint);
        }
    }
    // A glazed course with the zigzag on it. It marks the floor lines.
    void Frieze(int Id,const FFace& F,double S0,double S1,double Z0,double Z1)
    {
        if(!Ornate)return;
        Rib(Id,F,S0,S1,Z0,Z1,2.6,Fired(Cobalt));
        const double High=(Z1-Z0)*.26,Swing=(Z1-Z0)*.44;
        Shimmer(Id,F,S0+1.,S1-1.,Z0+(Z1-Z0-High-Swing)*.5,High,Swing,3.4,Cream,(Z1-Z0)*.95);
    }
    void Skirt(int Id,const FFace& F,double S0,double S1)
    {
        if(!Ornate || S1-S0<4.)return;
        constexpr double Toe=13.,Lip=2.5,High=78.;
        Leaf(Id,F(S0,-18,Toe+2.5),F(S1,-18,Toe+2.5),F(S1,High,Lip),F(S0,High,Lip),F.Out,Umber,Terra);
        Leaf(Id,F(S0,High,Lip),F(S1,High,Lip),F(S1,High,-1),F(S0,High,-1),V(0,0,1),Terra);
        Leaf(Id,F(S0,-18,0),F(S0,-18,Toe+2.5),F(S0,High,Lip),F(S0,High,0),-F.Along,Umber,Terra);
        Leaf(Id,F(S1,-18,0),F(S1,-18,Toe+2.5),F(S1,High,Lip),F(S1,High,0),F.Along,Umber,Terra);
    }
    // Roof beams run out through the wall under each deck. A course of studs
    // hangs in their shade.
    void Cornice(int Id,const FFace& F,double S0,double S1,double Top)
    {
        const double Long=S1-S0;
        if(!Ornate || Long<60.)return;
        const int Count=FMath::Max(1,FMath::RoundToInt(Long/104.));
        for(int K=0;K<Count;++K)
        {
            const double S=S0+(K+.5)*Long/Count;
            Rib(Id,F,S-6.,S+6.,Top-15.,Top-4.,29,K%3==1?Walnut:Cedar);
        }
        const int Cuts=2*Count+1;
        for(int K=0;K<Cuts;++K)
            Stud(Id,F,S0+(K+.5)*Long/Cuts,Top-31.,FMath::Min(19.,Long*.42/Cuts),11,7,K%2?Bleach:Terra);
    }
    // Where the plaster has gone, the brick shows. Low and wide, like real damp. What is left
    // of the plaster has come away round the gap, and stands up there in an uneven lip. It is
    // for the foot of a street wall, whose paint it takes where it runs out.
    void Worn(int Id,const FFace& F,double S,double Z,double Wide,double Tall)
    {
        if(!Ornate)return;
        const double Turn=Handed(F);
        // A place along the wall, a height, and how far off the wall that is.
        auto Spot=[&](int J,int K)
        {
            // Out from the broken edge: where the lip begins, its crest and the foot of the brick.
            static constexpr double Lip[][2]={{6.,-.3},{.8,2.4},{-.8,.5}};
            if(J>2)return V(S,Z,.5);
            const double A=K*Tau/12.,Reach=1.04+.08*sin(2.*A+.7*S)+.06*sin(5.*A+.4*Z);
            return V(S+Turn*cos(A)*(Wide*Reach+Lip[J][0]),Z+sin(A)*(Tall*Reach+Lip[J][0]),Lip[J][1]);
        };
        Mould(Kit.Art(Id),3,12,[&](int J,int K)
            {
                const V At=Spot(J,K);
                return F(At.X,At.Y,At.Z);
            },
            [&](int J,int K)
            {
                const Tone Plaster=Blend(Stone.Low,Stone.High,(Spot(J,K).Y-Sunk)/(Bed-Sunk));
                return J==0?Plaster:J==1?Gleam(Plaster,.24):J==2?Lit(Umber,.5):Blend(Umber,Terra,.5);
            });
        // Four courses of two bricks. The joints are staggered, and the plaster cuts them short.
        const double Half=FMath::Min(5.,.21*Tall-.5);
        for(int K=0;K<4;++K)
        {
            const double Row=(K-1.5)*Tall*.42,Side=((K%2)*.5-.3)*Wide,Next=Side+(K%2?-27.:27.);
            const double Reach=.86*Wide*FMath::Sqrt(1.-FMath::Square((FMath::Abs(Row)+Half)/Tall));
            auto Lay=[&](double Mid,const Tone& Clay)
            {
                const double From=FMath::Max(Mid-13.,-Reach),To=FMath::Min(Mid+13.,Reach);
                if(To-From>3.)Rib(Id,F,S+From,S+To,Z+Row-Half,Z+Row+Half,2.1,Clay);
            };
            Lay(Side,Fired(Brick));
            Lay(Next,Lit(Brick,.86+.06*K));
        }
    }
    // A timber lattice with a lamp behind it. It is a wall and looks like one.
    void Lattice(int Id,const FFace& F,double S,double Z0,double Z1,double Half,const Tone& Hood)
    {
        if(!Ornate)return;
        Pane(Id,F,S,Z0,Z1,Half,5);
        for(const double T:{-.5,0.,.5})Rib(Id,F,S+T*Half-1.8,S+T*Half+1.8,Z0,Z1,7,Walnut,0);
        for(int K=1;K<5;++K)
        {
            const double Z=FMath::Lerp(Z0,Z1,K/5.);
            Plate(Id,F,S-Half,S+Half,Z-1.8,Z+1.8,7.8,Walnut);
        }
        for(const double E:{-1.,1.})
        {
            Rib(Id,F,S+E*Half,S+E*(Half+8.),Z0-8.,Z1+8.,11,Cedar,2);
            Plate(Id,F,FMath::Min(S+E*(Half+8.),S+E*(Half+22.)),FMath::Max(S+E*(Half+8.),S+E*(Half+22.)),Z0-14.,Z1+18.,1.4,Cream);
            Rib(Id,F,S+E*(Half-4.)-5.,S+E*(Half-4.)+5.,Z0-26.,Z0-8.,9,Cedar,2);
        }
        // The head of the frame lies between its sides and close under the hood.
        Plate(Id,F,S-Half,S+Half,Z1,Z1+8.,11,Cedar);
        Leaf(Id,F(S-Half,Z1,-1),F(S+Half,Z1,-1),F(S+Half,Z1,11),F(S-Half,Z1,11),Lift(-1.),Cedar);
        Rib(Id,F,S-Half-6.,S+Half+6.,Z0-9.,Z0,15,Cedar);
        const double Wide=Half+18.,Eave=Z1+10.,Ridge=Z1+34.;
        const Tone Lee=Lit(Hood,.72);
        Leaf(Id,F(S-Wide,Eave,24),F(S+Wide,Eave,24),F(S+Wide-9.,Ridge,2),F(S-Wide+9.,Ridge,2),F.Out,Hood,Lee);
        Leaf(Id,F(S-Wide,Eave,24),F(S+Wide,Eave,24),F(S+Wide,Eave,1),F(S-Wide,Eave,1),V(0,0,-1),Walnut);
        for(const double E:{-1.,1.})Chip(Id,F(S+E*Wide,Eave,24),F(S+E*Wide,Eave,1),F(S+E*(Wide-9.),Ridge,2),F.Along*E,Hood,Lee);
    }
    // A tall blind niche of glazed tile, stepped at the head.
    void Niche(int Id,const FFace& F,double S,double Z0,double Z1,double Half,const Tone& Field)
    {
        if(!Ornate)return;
        const double Step=Half*.36;
        for(int K=0;K<3;++K)
        {
            const double Wide=Half-K*Step,Low=K?Z1+(K-1)*Step:Z0,High=Z1+K*Step;
            Plate(Id,F,S-Wide-7.,S+Wide+7.,K?Low:Z0-7.,High+7.,1.4+K*.4,Cream);
            // The glaze runs darker to the foot. Its first corners keep the plain paint, by
            // which the mason knows all three plates for one sheet of tile.
            const double Foot=Low-(K?1.:0.);
            Leaf(Id,F(S-Wide,High,3.4),F(S+Wide,High,3.4),F(S+Wide,Foot,3.4),F(S-Wide,Foot,3.4),F.Out,Field,K?Field:Lit(Field,.6));
        }
        const int Rows=FMath::Max(2,FMath::RoundToInt((Z1-Z0)/44.));
        const double Pitch=(Z1-Z0)/Rows;
        for(int K=0;K<Rows;++K)
            Shimmer(Id,F,S-Half+3.,S+Half-3.,Z0+K*Pitch+Pitch*.18,Pitch*.24,Pitch*.34,4.3,K%3==0?Saffron:K%3==1?Teal:Cream,Half*.5);
        Rib(Id,F,S-Half-10.,S+Half+10.,Z0-14.,Z0-6.,9,Cream);
    }
    // A stroke of inlay. Every point of its line is a place along the wall, a height and half
    // the breadth there. Both margins fall away, so the light rolls over it from side to side.
    template<class TDye> void Stroke(Reef::FReefMesh& Mesh,const FFace& F,TConstArrayView<V> Line,double Proud,TDye Dye) const
    {
        const int Last=Line.Num()-1;
        int Low=0;
        bool Point=false;
        for(int J=0;J<=Last;++J)
        {
            const V& Here=Line[J];
            const V Ahead=Line[FMath::Min(J+1,Last)]-Line[FMath::Max(J-1,0)],Aside=(Lift(Ahead.X)-F.Along*Ahead.Y).GetSafeNormal();
            const bool Shut=Here.Z<=0.;
            const int High=Mesh.P.Num();
            for(int I=0;I<(Shut?1:2);++I)
            {
                const double E=Shut?0.:2.*I-1.;
                Mesh.Vertex(Kit.At(F(Here.X,Here.Y,Proud)+Aside*(E*Here.Z)),Kit.Heading.RotateVector((F.Out+Aside*(.6*E)).GetSafeNormal()),Dye(J));
            }
            if(J && !Point)Stitch(Mesh,Low,Low+1,High);
            if(J && !Shut)Stitch(Mesh,Point?Low:Low+1,High,High+1);
            Low=High;
            Point=Shut;
        }
    }
    // A frond of inlay in one skin: a rib, and leaflets that end in points along both sides of
    // it. They are longest about the middle, lean on toward the tip and hang by Sag. Way is the
    // line of the rib on the wall, for T from 0 to 1. The light rolls over a frond as over a
    // stroke. Dye takes T, and whether the corner is the point of a leaflet.
    template<class TWay,class TDye> void Feather(Reef::FReefMesh& Mesh,const FFace& F,TWay Way,int Pairs,double Wide,double Sag,double Proud,TDye Dye) const
    {
        // A curve like this runs faster at one end. Leaflets stand at even steps of its length,
        // so this finds T for a share of that.
        constexpr int Marks=16;
        double Length[Marks+1]={};
        for(int K=1;K<=Marks;++K)Length[K]=Length[K-1]+(Way(double(K)/Marks)-Way(double(K-1)/Marks)).Size();
        auto Timed=[&](double Share)
        {
            const double Goal=Share*Length[Marks];
            int K=1;
            while(K<Marks && Length[K]<Goal)++K;
            return FMath::Min(1.,(K-1+(Goal-Length[K-1])/(Length[K]-Length[K-1]))/Marks);
        };
        const int First=Mesh.P.Num();
        auto Put=[&](const FVector2D& Spot,const FVector2D& Lean,const Tone& Paint)
        {
            Mesh.Vertex(Kit.At(F(Spot.X,Spot.Y,Proud)),Kit.Heading.RotateVector((F.Out+F.Along*Lean.X+Lift(Lean.Y)).GetSafeNormal()),Paint);
        };
        auto Onward=[&](double T){return (Way(FMath::Min(T+.02,1.))-Way(FMath::Max(T-.02,0.))).GetSafeNormal();};
        // The rib is bare near the heart, and its last joint lies short of the tip.
        auto Joint=[&](int J){return J?FMath::Lerp(.13,.92,double(J-1)/Pairs):0.;};
        for(int J=0;J<=Pairs+1;++J)for(const double E:{-1.,1.})
        {
            const double U=Joint(J),T=Timed(U);
            const FVector2D Ahead=Onward(T),Aside(-E*Ahead.Y,E*Ahead.X);
            Put(Way(T)+Aside*(Wide*FMath::Lerp(.2,.07,U)),Aside*.25,Dye(T,false));
        }
        for(int J=1;J<=Pairs;++J)for(const double E:{-1.,1.})
        {
            const double U=(Joint(J)+Joint(J+1))*.5,T=Timed(U),Full=FMath::Pow(sin(UE_DOUBLE_PI*FMath::Pow(U,.9)),.8);
            const FVector2D Ahead=Onward(T),Aside(-E*Ahead.Y,E*Ahead.X);
            Put(Way(T)+Ahead*(Wide*(.75+.5*U))+Aside*(Wide*Full)-FVector2D(0.,Sag),Aside*.7,Dye(T,true));
        }
        Put(Way(1.),FVector2D(0.,0.),Dye(1.,true));
        // Behind the corners of the rib come the points of the leaflets, and then the tip.
        const int Points=First+2*(Pairs+2);
        for(int J=0;J<=Pairs;++J)
        {
            const int Low=First+2*J;
            Stitch(Mesh,Low,Low+1,Low+3);
            Stitch(Mesh,Low,Low+3,Low+2);
            for(int I=0;J && I<2;++I)Stitch(Mesh,Low+I,Low+2+I,Points+2*(J-1)+I);
        }
        Stitch(Mesh,Points-2,Points-1,Points+2*Pairs);
    }
    // The two figures of the murals stand on Z. A negative height hangs one upside down, as in
    // water, and an image like that is drawn with fewer cuts. One wash runs through all of a
    // figure, deepest where it stands. The camel is a low relief of glazed tile.
    void Stray(int Id,const FFace& F,double S,double Z,double Wide,double High,double Proud,const Tone& Paint)
    {
        if(!Ornate)return;
        // Where its outline is cut, closest where that turns. Then a leg about its line: a place,
        // a height and half the breadth.
        static constexpr double Keep[]={0.,.45,1.,1.5,2.,2.5,3.,3.5,4.,4.5,5.,5.5,6.,6.5,7.,7.5,8.,8.5,9.,9.5,10.,11.,12.,13.,14.,15.,15.5,16.,16.5,17.,17.5,18.,19.,20.,20.6,21.};
        static constexpr double Few[]={0.,1.,2.,3.,4.,5.,5.5,6.,6.5,7.,8.,9.,10.,11.5,13.,15.,16.5,18.,20.,21.};
        static constexpr double Shin[][3]={{0.,46.,6.2},{-1.5,37.,4.2},{-2.,29.,3.5},{-1.3,22.,2.7},{-.6,14.,2.6},{-.8,.4,3.6}};
        auto& Mesh=Kit.Art(Id);
        const bool Image=High<0.;
        const TConstArrayView<double> Marks=Image?TConstArrayView<double>(Few):TConstArrayView<double>(Keep);
        TArray<FGirth,TInlineAllocator<40>> Cuts;
        for(const double T:Marks)Cuts.Add(Flowing(Strider,T));
        auto Wash=[&](double Up){return Lit(Paint,.62+.0044*Up);};
        auto On=[&](double X,double Up,double Half){return V(S+.01*X*Wide,Z+.01*Up*High,.01*Half*FMath::Abs(Wide));};
        // The legs come first and lie deepest, the far ones under the near.
        for(int K=0;K<4;++K)
        {
            TArray<V,TInlineAllocator<8>> Leg;
            TArray<double,TInlineAllocator<8>> Rise;
            for(int J=0;J<6;++J)
            {
                // An image keeps both ends and the knee.
                if(Image && J%5 && J!=2)continue;
                Leg.Add(On(Stance[K]+Shin[J][0],Shin[J][1],Shin[J][2]));
                Rise.Add(Shin[J][1]);
            }
            Stroke(Mesh,F,Leg,Proud-(K%2?.15:.3),[&](int J){return Lit(Wash(Rise[J]),K%2?1.:.82);});
        }
        if(!Image)
        {
            const V Ear[]={On(49.4,98,0),On(48.3,103.4,1.9),On(46.6,108.6,0)};
            const V Tail[]={On(-36,64,0),On(-37.6,57,1.5),On(-38.9,47,1.3),On(-38.7,40.5,2.1),On(-38,34,0)};
            Stroke(Mesh,F,Ear,Proud-.15,[&](int){return Wash(92.);});
            Stroke(Mesh,F,Tail,Proud-.15,[&](int J){return Wash(62.-7.*J);});
        }
        // An image has to stay under the ripples, so it is all but flat. Along both edges the
        // light falls away as it does on a stroke.
        const int First=Mesh.P.Num();
        Weave(Mesh,Cuts.Num()-1,2,[&](int J,int K)
            {
                const V P=Hide(Cuts,{},J,K*Quarter);
                return F(S+.01*P.X*Wide,Z+.01*P.Z*High,Proud+(Image?.05:.24)*P.Y);
            },[&](int J,int K){return Wash(Hide(Cuts,{},J,K*Quarter).Z);},F.Out);
        for(int Back=First;Back+2<Mesh.P.Num();Back+=3)
        {
            const V Roll=(Mesh.P[Back]-Mesh.P[Back+2]).GetSafeNormal()*.45;
            Mesh.N[Back]=(Mesh.N[Back]+Roll).GetSafeNormal();
            Mesh.N[Back+2]=(Mesh.N[Back+2]-Roll).GetSafeNormal();
        }
    }
    // A date palm in the same tile. Two bunches hang from its heart, and the fronds arch out
    // over them, each a little in front of the one before it. An image has only the trunk and
    // the greater fronds.
    void Datepalm(int Id,const FFace& F,double S,double Z,double Wide,double High,double Proud,const Tone& Paint)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const bool Image=High<0.;
        const double Size=FMath::Abs(Wide);
        const FVector2D Heart(.072,.7);
        auto On=[&](const FVector2D& P){return FVector2D(S+P.X*Wide,Z+P.Y*High);};
        auto Wash=[&](double Up,double Light){return Lit(Paint,(.62+.44*Up)*Light);};
        TArray<V,TInlineAllocator<16>> Line;
        // The seats of old leaves ring the trunk. Each spreads from a dark foot to a pale lip.
        const int Rings=Image?3:7,Rows=Image?Rings:2*Rings;
        auto Share=[&](int J){return (Image?double(J):J/2+.84*(J%2))/Rings;};
        for(int J=0;J<=Rows;++J)
        {
            const double U=Share(J),Swell=Image?1.:J%2?1.1:.86;
            Line.Add(V(On(FVector2D(Heart.X*U*U,Heart.Y*U)),Swell*(.027+.023*FMath::Square(1.-U))*Size));
        }
        Stroke(Mesh,F,Line,Proud,[&](int J){return Wash(Heart.Y*Share(J),Image?1.:J%2?1.12:.74);});
        for(const double E:{-1.,1.})
        {
            if(Image)continue;
            Line.Reset();
            for(const auto& Q:Dates)Line.Add(V(On(Heart+FVector2D(E*Q[0],Q[1])),Q[2]*Size));
            Stroke(Mesh,F,Line,Proud+.12,[&](int J){return Gleam(Wash(Heart.Y,J%2?.86:1.08),.16);});
        }
        for(int K=0;K<(Image?6:8);++K)
        {
            const FVector2D Bend(Fronds[K][0],Fronds[K][1]),Tip(Fronds[K][2],Fronds[K][3]);
            auto Course=[&](double T){return Heart*FMath::Square(1.-T)+Bend*(2.*T*(1.-T))+Tip*(T*T);};
            // The ripples lie over an image, and it keeps well under them.
            Feather(Mesh,F,[&](double T){return On(Course(T));},Image?(K<2?5:4):int(Fronds[K][4]),(K<6?.062:.052)*Size,.014*High,Proud+(Image?.1+.1*K:.24+.14*K),
                [&](double T,bool Point)
                {
                    const Tone Blade=Wash(Course(T).Y,Fronds[K][5]*(.96+.1*T));
                    return Point?Blade:Gleam(Blade,Image?.1:.22);
                });
        }
    }
    // The camel as modelled metal. Thick scales it from front to back, and Proud is the
    // plane through its middle, so that a wall can take half of it.
    void Beast(int Id,const FFace& F,double S,double Z,double Wide,double High,double Thick,double Proud,const Tone& Paint)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        auto On=[&](double X,double Y,double Up){return F(S+.01*X*Wide,Z+.01*Up*High,Proud+.01*Y*Thick);};
        auto Wash=[&](double Up){return Lit(Paint,.6+.0044*Up);};
        // A skin has to go round the same way on every face, whichever flank looks out.
        const double Sense=(F.Along^F.Out).Z<0.?-1.:1.;
        Weave(Mesh,int(UE_ARRAY_COUNT(Strider))-1,8,[&](int J,int K)
            {
                const V P=Hide(Strider,Sinews,J,Sense*K*Tau/8.);
                return On(P.X,P.Y,P.Z);
            },[&](int J,int K){return Wash(Hide(Strider,Sinews,J,K*Tau/8.).Z);});
        TArray<FCut,TInlineAllocator<16>> Limb;
        auto Add=[&](const double (&Q)[4],double Shift,double Aside)
        {
            Limb.Add({On(Q[0]+Shift,Aside,Q[1]),.01*Q[3]*Thick,.01*Q[2]*High,Wash(Q[1])});
            if(Limb.Num()<2 || Q[2]>0.)return;
            Grown(Mesh,Limb,F.Out,6);
            Limb.Reset();
        };
        for(const auto& Q:Wisps)Add(Q,0.,0.);
        for(int K=0;K<4;++K)for(const auto& Q:Shank)Add(Q,Stance[K],K%2?4.:-4.);
    }
    // What the ksar is named for. A traveller sees palms and a camel standing on
    // water that is only hot air, with their own image shivering under them.
    void Mirage(int Id,const FFace& F,double S,double Z0,double Z1,double Half,bool Rider)
    {
        if(!Ornate)return;
        const double Shore=FMath::Lerp(Z0,Z1,.46),Tall=(Z1-Shore)*.84;
        Rib(Id,F,S-Half-13.,S+Half+13.,Z0-13.,Z1+13.,3,Cream);
        Rib(Id,F,S-Half-6.,S+Half+6.,Z0-6.,Z1+6.,5,Night);
        Leaf(Id,F(S-Half,Shore,5.8),F(S+Half,Shore,5.8),F(S+Half,Z1,5.8),F(S-Half,Z1,5.8),F.Out,Saffron,Cream);
        Leaf(Id,F(S-Half,Z0,5.8),F(S+Half,Z0,5.8),F(S+Half,Shore,5.8),F(S-Half,Shore,5.8),F.Out,Night,Teal);
        // The shore and the ripples are the zigzag of the house, each laid in one band.
        auto Ripple=[&](double Reach,double Z,double Thick,double Swing,double Proud,const Tone& Paint,double Pitch)
        {
            const int Count=2*FMath::Max(1,FMath::RoundToInt(Reach/Pitch));
            Weave(Kit.Art(Id),1,Count,[&](int J,int K){return F(S+Reach*(2.*K/Count-1.),Z+(K%2?Swing:0.)+J*Thick,Proud);},[&](int,int){return Paint;},F.Out);
        };
        Ripple(Half,Shore-3.,7,9,7.4,Sand,Half*.24);
        const double Lean=Half*.42;
        Datepalm(Id,F,S-Lean*1.2,Shore,Tall*.86,Tall,6.6,Rider?Frond:Night);
        Datepalm(Id,F,S-Lean*1.2,Shore,Tall*.86,-Tall*.84,6.4,Cobalt);
        if(Rider)
        {
            Stray(Id,F,S+Lean*.8,Shore,Tall*.7,Tall*.62,6.8,Madder);
            Stray(Id,F,S+Lean*.8,Shore,Tall*.7,-Tall*.54,6.5,Plum);
        }
        else
        {
            Datepalm(Id,F,S+Lean*1.1,Shore,-Tall*.66,Tall*.74,6.8,Madder);
            Datepalm(Id,F,S+Lean*1.1,Shore,-Tall*.66,-Tall*.6,6.5,Plum);
        }
        for(int K=0;K<4;++K)Ripple(Half*(.96-.12*(K%2)),FMath::Lerp(Z0+7.,Shore-22.,K/3.),3.4,8,7.2,K%2?Haze:Cream,Half*.17);
    }

    // ---- Walls --------------------------------------------------------------------------

    // The curve of a pointed arch, from a jamb to the crown, in parts of its size. Five
    // stones make up a side. The lowest stands upright and the others bend once. The fifth
    // runs on over the crown. It keeps the point of the arch, but takes the last hand's
    // breadth in a narrow bevel, where the two sides would else meet in a hard crease.
    static constexpr double Bow[][2]={{1.,0.},{1.,.2},{.977,.328},{.93,.46},{.851,.584},{.74,.7},{.594,.803},{.42,.89},{.216,.95},{.055,.9873},{0.,.9936}};
    static constexpr int Bends=10;
    // Which paint a stretch of the curve takes. The stones alternate, and the bevel belongs to
    // the last of them.
    static bool Alternate(int Bend){return (FMath::Min(Bend,8)+1)/2%2>0;}
    // The way out of the stone on the inside of the curve. E is the side of the arch. Right at
    // the crown both sides look straight down, so the light rolls over it from one to the other.
    static V Soffit(const V& Along,double E,int At,double Half,double Rise)
    {
        if(At==Bends)return Lift(-1.);
        const int From=FMath::Max(At-1,0),To=At+1;
        return (Along*(-E*(Bow[To][1]-Bow[From][1])*Rise)-Lift((Bow[From][0]-Bow[To][0])*Half)).GetSafeNormal();
    }

    // The surround of one opening, on one face. Square heads get a cedar lintel.
    void Frame(int Id,const FFace& F,const FHole& H,double Foot,double Head,double Rise,bool Ledge)
    {
        const double L=H.Mid-H.Half,R=H.Mid+H.Half,Spring=Head-Rise,Low=FMath::Max(Foot,-14.);
        const double Jamb=FMath::Min(17.,H.Half*.3);
        // How much of an edge is worn round about an arch.
        constexpr double Ease=1.4;
        for(const double E:{-1.,1.})
        {
            const double Edge=E<0.?L:R;
            if(Rise<=0.)
            {
                // The lintel covers the head of a jamb, and a sill or the ground its foot.
                Rib(Id,F,Edge,Edge+E*Jamb,Low,Head,3.4,Cream,(Ledge || Foot<0.)?0:2);
                continue;
            }
            Rib(Id,F,Edge+E*Ease,Edge+E*Jamb,Low,Spring,3.4,Cream,1);
            Cell(Id,F(Edge,Low),F(Edge,Spring),F(Edge+E*Ease,Spring,3.4),F(Edge+E*Ease,Low,3.4),{F.Along*-E,F.Along*-E,F.Out,F.Out},Lit(Cream,.76),Cream);
        }
        if(Ledge)Rib(Id,F,L-Jamb-5.,R+Jamb+5.,Foot-8.,Foot,10,Cream);
        if(Rise<=0.)
        {
            Rib(Id,F,L-Jamb-9.,R+Jamb+9.,Head,Head+14.,7,Walnut);
            return;
        }
        // Tile fills the corners between the arch and a square frame, and goes in under the ring.
        constexpr double Under=7.;
        const double Side=H.Half+30.,Top=Head+20.;
        for(const double E:{-1.,1.})
        {
            // A place at one bend of the arch: how far out from its curve, and how far off the wall.
            auto On=[&](int At,double Grow,double Proud){return F(H.Mid+E*Bow[At][0]*(H.Half+Grow),Spring+Bow[At][1]*(Rise+Grow),Proud);};
            const double Near=H.Mid+E*(H.Half+Under),Far=H.Mid+E*Side;
            Plate(Id,F,FMath::Min(Near,Far),FMath::Max(Near,Far),Spring,Top,1.4,Cobalt);
            Rib(Id,F,Far,Far+E*9.,Low,Top+9.,5,Cream);
            for(int K=0;K<Bends;++K)
            {
                const Tone& Glaze=Alternate(K)?Saffron:Cream;
                const double A=H.Mid+E*Bow[K][0]*(H.Half+Under),B=H.Mid+E*Bow[K+1][0]*(H.Half+Under);
                // No tile fits over a stone that stands upright.
                if(FMath::Abs(B-A)>.1)Leaf(Id,On(K,Under,1.4),On(K+1,Under,1.4),F(B,Top,1.4),F(A,Top,1.4),F.Out,Cobalt);
                // The front of a stone is flat. Its edges roll over, one into the soffit and one down
                // to the tile, and the light runs on along both from the jamb to the crown.
                const V In=Soffit(F.Along,E,K,H.Half,Rise),Next=Soffit(F.Along,E,K+1,H.Half,Rise);
                Leaf(Id,On(K,Ease,4),On(K+1,Ease,4),On(K+1,13.4,4),On(K,13.4,4),F.Out,Lit(Glaze,.8),Glaze);
                Cell(Id,On(K,0,0),On(K+1,0,0),On(K+1,Ease,4),On(K,Ease,4),{In,Next,F.Out,F.Out},Lit(Glaze,.7),Glaze);
                Cell(Id,On(K,15,.9),On(K+1,15,.9),On(K+1,13.4,4),On(K,13.4,4),{-In,-Next,F.Out,F.Out},Lit(Glaze,.76),Glaze);
            }
            Stud(Id,F,H.Mid+E*(H.Half-4.),Top-17.,15,15,8,Brass);
        }
        Rib(Id,F,H.Mid-Side,H.Mid+Side,Top,Top+9.,5,Cream);
        Jewel(Id,F,H.Mid,Head+11.,8,8,6,Teal,4);
    }

    // A wall with a row of openings cut right through it. Piers, sill and lintel
    // are single colliders, so a wall with one door is three of them.
    void Wall(int Id,V Lo,V Hi,const FCoat& Near,const FCoat& Far,std::initializer_list<FHole> Holes={},double Sill=-1000.,double Head=0.,double Rise=0.,bool CaravanArch=false)
    {
        const FWall W(Lo,Hi);
        const double Low=Lo.Z,Top=Hi.Z,S0=W.S0(),S1=W.S1();
        const bool Open=Holes.size()>0,Ledge=Open && Sill>Low;
        const double Foot=Ledge?Sill:Low,Spring=Head-Rise;
        const V Long=W.Face(true).Along;
        if(!Open)Stop(Id,Lo,Hi);
        else
        {
            double From=S0;
            for(const FHole& H:Holes)
            {
                if(H.Mid-H.Half>From+1.)Stop(Id,W.At(From,0,Foot),W.At(H.Mid-H.Half,1,Head));
                From=H.Mid+H.Half;
            }
            if(S1>From+1.)Stop(Id,W.At(From,0,Foot),W.At(S1,1,Head));
            if(Ledge)Stop(Id,W.At(S0,0,Low),W.At(S1,1,Sill));
            Stop(Id,W.At(S0,0,Head),W.At(S1,1,Top));
            // A slab leans in each shoulder of an arch, just behind the curve.
            if(Rise>0.)for(const FHole& H:Holes)for(const double E:{-1.,1.})
            {
                const V A=W.At(H.Mid+E*.97*H.Half,.5,Spring+.36*Rise),B=W.At(H.Mid+E*.3*H.Half,.5,Spring+.95*Rise);
                const V Chord=(B-A).GetSafeNormal(),Up=(Lift(1.)-Chord*Chord.Z).GetSafeNormal();
                const double Thick=.17*Rise;
                Kit.Block(Id,(A+B)*.5+Up*Thick,V((B-A).Size()*.5,(W.Cross?Hi.X-Lo.X:Hi.Y-Lo.Y)*.5,Thick),FRotationMatrix::MakeFromXZ(Chord,Up).ToQuat());
            }
        }
        if(!Ornate)return;

        for(const bool Back:{false,true})
        {
            const FFace F=W.Face(Back);
            const FCoat& Coat=Back?Far:Near;
            auto Wash=[&](double A,double B,double Z0,double Z1)
            {
                if(B-A<.5 || Z1-Z0<.5)return;
                Leaf(Id,F(A,Z0),F(B,Z0),F(B,Z1),F(A,Z1),F.Out,Blend(Coat.Low,Coat.High,(Z0-Low)/(Top-Low)),Blend(Coat.Low,Coat.High,(Z1-Low)/(Top-Low)));
            };
            const bool Rooted=Coat.Street && Low<0.;
            double From=S0;
            for(const FHole& H:Holes)
            {
                const double L=H.Mid-H.Half,R=H.Mid+H.Half;
                Wash(From,L,Low,Top);
                if(Rooted && !Ledge)Skirt(Id,F,From>S0?From+17.:S0,L-17.);
                if(Ledge)Wash(L,R,Low,Sill);
                if(Rise<=0.)Wash(L,R,Head,Top);
                else for(const double E:{-1.,1.})for(int K=0;K<Bends;++K)
                {
                    const double A=H.Mid+E*Bow[K][0]*H.Half,B=H.Mid+E*Bow[K+1][0]*H.Half;
                    if(FMath::Abs(B-A)<.1)continue;
                    const Tone Crown=Blend(Coat.Low,Coat.High,1.);
                    Leaf(Id,F(A,Spring+Bow[K][1]*Rise),F(B,Spring+Bow[K+1][1]*Rise),F(B,Top),F(A,Top),F.Out,Crown);
                }
                if(CaravanArch)HallArch(Id,F,H,Head,Rise);
                else Frame(Id,F,H,Foot,Head,Rise,Ledge);
                From=R;
            }
            Wash(From,S1,Low,Top);
            if(Rooted)
            {
                if(!Open || Ledge)Skirt(Id,F,S0,S1);
                else Skirt(Id,F,From+17.,S1);
            }
            // An arch fills its wall to the top, and leaves no room for beam ends.
            if(Coat.Street && Rise<=0. && Top-Low>200.)Cornice(Id,F,S0,S1,Top);
        }
        // Limewash in the reveals. Blue keeps the flies out, or so they say.
        for(const FHole& H:Holes)
        {
            const double Z0=FMath::Max(Foot,-14.),Z1=Rise>0.?Spring:Head;
            for(const double E:{-1.,1.})
            {
                const double S=H.Mid+E*H.Half;
                Leaf(Id,W.At(S,0,Z0),W.At(S,1,Z0),W.At(S,1,Z1),W.At(S,0,Z1),Long*-E,Night,Cobalt);
                if(Rise>0.)for(int K=0;K<Bends;++K)
                {
                    const double A=H.Mid+E*Bow[K][0]*H.Half,B=H.Mid+E*Bow[K+1][0]*H.Half;
                    const double Za=Spring+Bow[K][1]*Rise,Zb=Spring+Bow[K+1][1]*Rise;
                    auto& Mesh=Kit.Art(Id);
                    const Tone& Glaze=Alternate(K)?Teal:Cobalt;
                    const int First=Sheet(Mesh,W.At(A,0,Za),W.At(A,1,Za),W.At(B,1,Zb),W.At(B,0,Zb),Long*-E+Lift(-.6),Glaze,Glaze);
                    // The stones show in their paint. The light runs on from the jamb to the crown.
                    for(int I=0;I<4;++I)Mesh.N[First+I]=Kit.Heading.RotateVector(Soffit(Long,E,I<2?K:K+1,H.Half,Rise));
                }
                else if(!Ledge && H.Half>70.)
                    for(int K=0;K<2;++K)    // two stepped corbels under the lintel
                    {
                        const double A=S-E*K*15.,B=S-E*(K+1)*15.;
                        Trim(Id,W.At(A,0,Head-28.+K*14.)-W.Face(true).Out*2.,W.At(B,1,Head)+W.Face(true).Out*2.,K?Cedar:Walnut);
                    }
            }
            if(Rise<=0.)Leaf(Id,W.At(H.Mid-H.Half,0,Head),W.At(H.Mid+H.Half,0,Head),W.At(H.Mid+H.Half,1,Head),W.At(H.Mid-H.Half,1,Head),Lift(-1.),Walnut);
            if(Ledge)Leaf(Id,W.At(H.Mid-H.Half,0,Sill),W.At(H.Mid+H.Half,0,Sill),W.At(H.Mid+H.Half,1,Sill),W.At(H.Mid-H.Half,1,Sill),Lift(1.),Cream);
        }
        // Ends, top and underside. A neighbour may be shot away.
        const FCoat& Cut=Near.Street?Near:Far;
        for(const double S:{S0,S1})
            Leaf(Id,W.At(S,0,Low),W.At(S,1,Low),W.At(S,1,Top),W.At(S,0,Top),Long*(S>S0?1.:-1.),Cut.Low,Cut.High);
        Leaf(Id,W.At(S0,0,Top),W.At(S1,0,Top),W.At(S1,1,Top),W.At(S0,1,Top),Lift(1.),Brick);
        if(Low>0.)Leaf(Id,W.At(S0,0,Low),W.At(S1,0,Low),W.At(S1,1,Low),W.At(S0,1,Low),Lift(-1.),Brick);
    }

    // A pilaster that clasps an outside corner. Sx and Sy point away from it.
    void Clasp(int Id,double X,double Y,double Sx,double Sy,double Z0,double Z1,const FCoat& Coat,double Wide=74.)
    {
        if(!Ornate)return;
        constexpr double Proud=9.;
        for(const bool Side:{false,true})
        {
            const V Out=Side?V(Sx,0,0):V(0,Sy,0),In=Side?V(0,-Sy,0):V(-Sx,0,0),Root(X,Y,0);
            const V Tip=Root+V(Sx,Sy,0)*Proud,End=Root+Out*Proud+In*Wide;
            Leaf(Id,Tip+Lift(Z0),End+Lift(Z0),End+Lift(Z1),Tip+Lift(Z1),Out,Coat.Low,Coat.High);
            Leaf(Id,End+Lift(Z0),End-Out*Proud+Lift(Z0),End-Out*Proud+Lift(Z1),End+Lift(Z1),In,Coat.Low,Coat.High);
        }
        Trim(Id,V(X+Sx*(Proud+3.),Y+Sy*(Proud+3.),Z1-9.),V(X-Sx*(Wide+3.),Y-Sy*(Wide+3.),Z1),Cream);
    }

    // ---- Decks and parapets -----------------------------------------------------------------

    void Flag(int Id,double X0,double X1,double Y0,double Y1,double Z,const Tone& Paint)
    {
        Leaf(Id,V(X0,Y0,Z),V(X1,Y0,Z),V(X1,Y1,Z),V(X0,Y1,Z),Lift(1.),Paint);
    }
    void Rhomb(int Id,double X,double Y,double Rx,double Ry,double Z,const Tone& Paint)
    {
        Leaf(Id,V(X-Rx,Y,Z),V(X,Y-Ry,Z),V(X+Rx,Y,Z),V(X,Y+Ry,Z),Lift(1.),Paint);
    }
    // A slab with its walking face at Z. Edges has a bit for each side on show:
    // 1 for +X, 2 for -X, 4 for +Y and 8 for -Y. Beams cross it the short way.
    void Deck(int Id,double X0,double X1,double Y0,double Y1,double Z,int Edges,bool Indoors)
    {
        const double Under=Z-(One-Bed);
        Stop(Id,V(X0,Y0,Under),V(X1,Y1,Z));
        if(!Ornate)return;
        const bool Wide=X1-X0>Y1-Y0;
        const double Long=Wide?X1-X0:Y1-Y0;
        Leaf(Id,V(X0,Y0,Under),V(X1,Y0,Under),V(X1,Y1,Under),V(X0,Y1,Under),Lift(-1.),Indoors?Cream:Rose);
        const int Joists=FMath::RoundToInt(Long/118.);
        for(int K=0;K<Joists;++K)
        {
            const double S=(Wide?X0:Y0)+(K+.5)*Long/Joists;
            if(Wide)Trim(Id,V(S-7.,Y0+37.,Under-13.),V(S+7.,Y1-37.,Under+.5),K%2?Cedar:Walnut);
            else Trim(Id,V(X0+37.,S-7.,Under-13.),V(X1-37.,S+7.,Under+.5),K%2?Cedar:Walnut);
        }
        const FWall Rim(V(X0,Y0,Under),V(X1,Y1,Z));
        for(int K=0;K<4;++K)
        {
            const bool Back=K%2==0,EndOn=K<2;
            const FFace F=EndOn?FFace{V(Back?X1:X0,0,0),V(0,1,0),V(Back?1.:-1.,0,0)}:FFace{V(0,Back?Y1:Y0,0),V(1,0,0),V(0,Back?1.:-1.,0)};
            const double S0=EndOn?Y0:X0,S1=EndOn?Y1:X1;
            Plate(Id,F,S0,S1,Under,Z,0,Brick);
            if(Edges>>K&1)Frieze(Id,F,S0,S1,Under,Z);
        }
        Flag(Id,X0,X1,Y0,Y1,Z,Indoors?Cream:Sand);
        const double Hem=Rim.Cross?(X1-X0)*.09:(Y1-Y0)*.09,Inner=Hem*1.5;
        const Tone& Border=Indoors?Cobalt:Terra;
        Flag(Id,X0+Hem,X1-Hem,Y0+Hem,Y0+Inner,Z+.7,Border);
        Flag(Id,X0+Hem,X1-Hem,Y1-Inner,Y1-Hem,Z+.7,Border);
        Flag(Id,X0+Hem,X0+Inner,Y0+Inner,Y1-Inner,Z+.7,Border);
        Flag(Id,X1-Inner,X1-Hem,Y0+Inner,Y1-Inner,Z+.7,Border);
        const double SpanX=X1-X0-2.*Inner,SpanY=Y1-Y0-2.*Inner;
        if(SpanX<60. || SpanY<60.)return;
        const int Across=FMath::Max(1,FMath::RoundToInt(SpanX/132.)),Down=FMath::Max(1,FMath::RoundToInt(SpanY/132.));
        const double Px=SpanX/Across,Py=SpanY/Down;
        for(int I=0;I<Across;++I)for(int J=0;J<Down;++J)
        {
            const double X=X0+Inner+(I+.5)*Px,Y=Y0+Inner+(J+.5)*Py;
            const bool Odd=(I+J)%2>0;
            Rhomb(Id,X,Y,Px*.46,Py*.46,Z+.7,Fired(Indoors?(Odd?Cobalt:Haze):(Odd?Rose:Terra)));
            if(Odd)Rhomb(Id,X,Y,Px*.2,Py*.2,Z+1.4,Indoors?Saffron:Teal);
        }
    }

    // Three steps up to a point, like the horns on every ksar in the south.
    // They grow from an outside corner. Sx and Sy point away from the building.
    void Horn(int Id,V Corner,double Sx,double Sy,double Size,double High)
    {
        Stop(Id,Corner,Corner+V(-Sx*Size*.74,-Sy*Size*.74,High));
        for(int K=0;K<4;++K)
        {
            const double Wide=Size*(1.-.25*K);
            Coping(Id,Corner+Lift(K*High*.25),Corner+V(-Sx*Wide,-Sy*Wide,(K+1)*High*.25+(K<3?1.:0.)),K<3?2.4:4.,K<2?Sand:K<3?Bleach:Cobalt);
        }
    }
    // Solid cover with a cap at 96, which a standing player can fire over. Each
    // tooth above it hides a whole player.
    void Parapet(int Id,V Lo,V Hi,const FCoat& Near,const FCoat& Far,int Teeth=0)
    {
        constexpr double Tooth=66.,Crest=46.;
        Wall(Id,Lo,Hi,Near,Far);
        const FWall W(Lo,Hi);
        const double S0=W.S0(),S1=W.S1();
        const V Deep=W.Face(true).Out;
        Coping(Id,W.At(S0,0,Hi.Z-8.)-Deep*3.,W.At(S1,1,Hi.Z+.8)+Deep*3.,2.2,Cobalt);
        for(int K=0;K<Teeth;++K)
        {
            const double S=FMath::Lerp(S0,S1,(K+.5)/Teeth);
            Stop(Id,W.At(S-Tooth*.5,0,Hi.Z),W.At(S+Tooth*.5,1,Hi.Z+Crest));
            for(int J=0;J<3;++J)
            {
                const double Half=Tooth*(.58-.17*J);
                Coping(Id,W.At(S-Half,0,Hi.Z+J*Crest/3.)-Deep*(1.5-J),W.At(S+Half,1,Hi.Z+(J+1)*Crest/3.)+Deep*(1.5-J),J<2?1.8:3.4,J==2?Cobalt:J?Bleach:Sand);
            }
            for(const bool Back:{false,true})Jewel(Id,W.Face(Back),S,Hi.Z-46.,16,24,7,K%2?Teal:Madder);
        }
    }
    // A carpet hung out to air. It lies flat on solid wall and hides nothing.
    void Drape(int Id,const FFace& F,double S,double Top,double Half,double Drop,const Tone& Field,const Tone& Edge)
    {
        if(!Ornate)return;
        Rib(Id,F,S-Half,S+Half,Top-Drop,Top,3.6,Edge);
        const double Left=S-Half+7.,Right=S+Half-7.,Foot=Top-Drop+7.,Head=Top-7.;
        Leaf(Id,F(Left,Head,4.4),F(Right,Head,4.4),F(Right,Foot,4.4),F(Left,Foot,4.4),F.Out,Field,Lit(Field,.7));
        const int Count=FMath::Max(1,FMath::RoundToInt(Drop/52.));
        for(int K=0;K<Count;++K)
        {
            const double Z=Top-Drop+(K+.5)*Drop/Count,Tall=Drop*.4/Count;
            Gem(Id,F,S,Z,Half*.62,Tall,5.2,Cream);
            Gem(Id,F,S,Z,Half*.4,Tall*.64,6.,Edge);
        }
        // Tassels, tight at the knot, full at the foot and lit as if they were round.
        const V West=(F.Out-F.Along*.6).GetSafeNormal(),East=(F.Out+F.Along*.6).GetSafeNormal();
        for(int K=0;K<7;++K)
        {
            const double Side=FMath::Lerp(S-Half+4.,S+Half-4.,K/6.),Hem=Top-Drop;
            Cell(Id,F(Side-2.7,Hem-11.,2.),F(Side+2.7,Hem-11.,2.),F(Side+1.2,Hem+.4,2.8),F(Side-1.2,Hem+.4,2.8),{West,East,East,West},Lit(Cream,.82),Cream);
        }
    }
    // Half sizes, for a raised floor. The hem rolls over and meets the floor all round.
    void Carpet(int Id,V Center,double X,double Y,const Tone& Field,const Tone& Edge)
    {
        for(int K=0;Ornate && K<4;++K)
        {
            const V Out=Compass(K*Quarter),Along=Compass(K*Quarter+Quarter),Rim=Center+Out*(K%2?Y:X)+Lift(2.1),Half=Along*(K%2?X:Y);
            const V Fall=Out*2.6-Lift(1.9),Miter=Along*2.6;
            auto& Mesh=Kit.Art(Id);
            const int First=Sheet(Mesh,Rim-Half+Fall-Miter,Rim+Half+Fall+Miter,Rim+Half,Rim-Half,Out+Lift(1.),Lit(Edge,.6),Edge);
            for(int I=0;I<4;++I)Mesh.N[First+I]=I<2?Kit.Heading.RotateVector(Out):V::UpVector;
        }
        Flag(Id,Center.X-X,Center.X+X,Center.Y-Y,Center.Y+Y,Center.Z+2.1,Edge);
        Flag(Id,Center.X-X+10.,Center.X+X-10.,Center.Y-Y+10.,Center.Y+Y-10.,Center.Z+2.8,Field);
        const bool Wide=X>Y;
        for(const int K:{-1,0,1})
        {
            const double Px=Center.X+(Wide?K*X*.58:0.),Py=Center.Y+(Wide?0.:K*Y*.58),R=FMath::Min(FMath::Max(X,Y)*.25,FMath::Min(X,Y)*.66);
            Rhomb(Id,Px,Py,R,R,Center.Z+3.5,K?Cream:Saffron);
            Rhomb(Id,Px,Py,R*.55,R*.55,Center.Z+4.2,Edge);
        }
    }

    // ---- Flights ------------------------------------------------------------------------------

    // Treads and walking surface come from the kit. Masonry fills the wedge below
    // them, so there is nowhere to hide under a flight. Left and Right are the
    // sides of someone going up. Floor is where the fill starts, below the foot.
    int Flight(V Foot,double Yaw,bool Left,bool Right,double Floor,std::initializer_list<int> Under={})
    {
        const int Id=Kit.Stairs(Foot,Yaw,Run,Climb,Broad,Bleach,Terra);
        for(const int Base:Under)Kit.RestOn(Id,Base);
        const FQuat Way(V::UpVector,Yaw);
        constexpr double Grade=Climb/Run,Side=Broad*.5-3.;
        const double Angle=FMath::Atan(Grade),Secant=1./FMath::Cos(Angle);
        const FQuat Lean=Way*FQuat(V::RightVector,-Angle);
        const V Rise=Lean.GetAxisZ();
        auto On=[&](double X,double Y,double Z){return Foot+Way.RotateVector(V(X,Y,Z));};
        auto Fill=[&](double X0,double X1,double Top)
        {
            Kit.Block(Id,On((X0+X1)*.5,0,(Floor+Top)*.5),V((X1-X0)*.5,Side,(Top-Floor)*.5),Way);
        };
        Kit.Block(Id,On(337,0,337*Grade)-Rise*44.,V(207.*Secant,Side,26),Lean);
        Fill(240,400,240*Grade-75.);
        Fill(400,Run,400*Grade-75.);
        for(const int E:{-1,1})
        {
            if(!(E<0?Left:Right))continue;
            // The rail leans back over the flight, so its foot starts behind the newel.
            Kit.Block(Id,On(0,E*(Broad*.5-6.),0)+Lean.RotateVector(V((Run+58.)*.5*Secant,0,38.7)),V((Run-18.)*.5*Secant,6,38.7),Lean);
        }
        if(!Ornate)return Id;

        const V Ahead=Way.GetAxisX(),Aside=Way.GetAxisY();
        for(const int E:{-1,1})
        {
            const V Out=Aside*E;
            const double Y=E*Side,Skin=E*(Side+.9);
            Leaf(Id,On(8,Y,0),On(Run,Y,0),On(Run,Y,Climb-18.),On(9,Y,1),Out,Terra,Sand);
            // Tiles climb beside the steps.
            for(int K=0;K<10;++K)
            {
                const double X=98.+K*46.,Z=X*Grade-62.;
                if(Z<4.)continue;
                Leaf(Id,On(X,Skin,Z),On(X+31.,Skin,Z),On(X+31.,Skin,Z+25.),On(X,Skin,Z+25.),Out,Fired(K%3==0?Saffron:K%3==1?Cobalt:Teal));
            }
            if(!(E<0?Left:Right))continue;
            auto Beam=[&](double Y0,double Y1,double Z0,double Z1,const Tone& Low,const Tone& High)
            {
                constexpr double X0=14.,X1=Run+2.;
                auto Rake=[&](double X,double W,double Z){return On(X,W,X*Grade+Z);};
                for(const bool Back:{false,true})
                {
                    const double W=Back?Y1:Y0;
                    Leaf(Id,Rake(X0,W,Z0),Rake(X1,W,Z0),Rake(X1,W,Z1),Rake(X0,W,Z1),Aside*(Back?1.:-1.),Low,High);
                }
                Leaf(Id,Rake(X0,Y0,Z1),Rake(X1,Y0,Z1),Rake(X1,Y1,Z1),Rake(X0,Y1,Z1),Rise,High);
            };
            const double Mid=E*(Broad*.5-6.);
            Beam(Mid-6.,Mid+6.,-14,84,Terra,Bleach);
            Beam(Mid-8.5,Mid+8.5,84,92,Cobalt,Cobalt);
            for(const bool Head:{false,true})
            {
                const double X=Head?Run:9.,Z=Head?Climb:0.;
                Kit.Box(Id,On(X,Mid,Z+49.),V(14,10,57),Sand,Way);
                // Every flight runs along an axis, so its corners still span a box.
                Coping(Id,On(X-16.,Mid-12.,Z+106.),On(X+16.,Mid+12.,Z+116.),2.6,Cobalt);
                Finial(Id,On(X,Mid,Z+115.5),7.5,20,14);
            }
        }
        Leaf(Id,On(Run,-Side,0),On(Run,Side,0),On(Run,Side,Climb-20.),On(Run,-Side,Climb-20.),Ahead,Terra,Sand);
        constexpr int Risers=22;
        for(int K=0;K<Risers;++K)
        {
            const double X=K*Run/Risers-1.1,Z=K*Climb/Risers;
            Leaf(Id,On(X,-90,Z+2.4),On(X,90,Z+2.4),On(X,90,Z+13.6),On(X,-90,Z+13.6),-Ahead,Fired(K%4==1?Teal:K%4==3?Saffron:Cobalt));
        }
        return Id;
    }

    // ---- Cloth, light and leaf ------------------------------------------------------------------

    // Souk cloth stretched from edge A to edge B. It is a cylinder with straight
    // sides, so three thin blocks follow it closely. It takes a landing, stops a
    // shot from above and comes down with either end.
    void Sail(int First,int Second,V A0,V A1,V B0,V B1,double Sag,const Tone& Dark,const Tone& Light)
    {
        const int Id=Kit.Tether(First,Second);
        constexpr int Bays=3;
        auto On=[&](double U,double W){return FMath::Lerp(FMath::Lerp(A0,A1,W),FMath::Lerp(B0,B1,W),U)-Lift(4.*Sag*U*(1.-U));};
        for(int K=0;K<Bays;++K)
        {
            const double U0=double(K)/Bays,U1=double(K+1)/Bays;
            const V Fore=On(U1,.5)-On(U0,.5),Wide=(On(U0,1.)+On(U1,1.)-On(U0,0.)-On(U1,0.))*.5;
            Kit.Block(Id,(On(U0,.5)+On(U1,.5))*.5,V(Fore.Size()*.5,Wide.Size()*.5,2.5),FRotationMatrix::MakeFromXY(Fore,Wide).ToQuat());
        }
        if(!Ornate)return;
        auto& Silk=Kit.Ribbon(Id);
        constexpr int Stripes=7,Folds=12;
        // Still at both rigs, and calm beside the ropes that hold its edges.
        auto Give=[](double U,double W){return 1.1*U*(1.-U)*(.3+2.8*W*(1.-W));};
        for(int J=0;J<Stripes;++J)
        {
            const Tone& Dye=J%2?Light:Dark;
            Weave(Silk,Folds,1,[&](int K,int I){return On(double(K)/Folds,double(J+I)/Stripes);},
                [&](int K,int I)
                {
                    const double U=double(K)/Folds;
                    return Sway(Lit(Dye,.76+.96*U*(1.-U)),Give(U,double(J+I)/Stripes));
                },Lift(1.));
        }
        // A cut hem flutters down either side, in tongues that share their knots with the
        // cloth. The ropes run along the same curve.
        const V Flank=((B0-A0)^Lift(1.)).GetSafeNormal();
        for(const double W:{0.,1.})
        {
            for(int K=0;K<Folds;++K)
            {
                const double U0=double(K)/Folds,U1=double(K+1)/Folds;
                const V P0=On(U0,W),P1=On(U1,W);
                Weave(Silk,2,1,[&](int J,int I)
                    {
                        const double In=J==0?0.:J==1?.12:.5;
                        return FMath::Lerp(P0,P1,I?1.-In:In)-Lift(J==0?0.:J==1?12.:22.);
                    },
                    [&](int J,int I){return Sway(Lit(Dark,.76+.12*J),Give(I?U1:U0,W)+(J==0?0.:J==1?.22:.6));},(P1-P0)^Lift(W>.5?-1.:1.));
            }
            TArray<FCut,TInlineAllocator<16>> Rope;
            for(int K=0;K<=Folds;++K)Rope.Add({On(double(K)/Folds,W),1.6,1.6,Cream});
            Grown(Kit.Art(Id),Rope,Flank,3);
        }
    }
    // The round hem of a tongue of cloth: how far in each row begins, and how far down it hangs.
    static constexpr double Scallop[][2]={{0.,0.},{.02,.58},{.13,.88},{.36,1.}};
    // A tongue between two knots. Held is how much of the wind its upper edge already takes,
    // so that it stays sewn to whatever is above it.
    void Tongue(Reef::FReefMesh& Silk,const V& P0,const V& P1,double Drop,double Held,V Toward,const Tone& Dye) const
    {
        Weave(Silk,3,1,[&](int J,int I)
            {
                const double In=Scallop[J][0],Down=Scallop[J][1];
                return FMath::Lerp(P0,P1,I?1.-In:In)-Lift(Drop*Down)+Toward*Down;
            },
            [&](int J,int){return Sway(Lit(Dye,.78+.22*Scallop[J][1]),FMath::Lerp(Held,.9,Scallop[J][1]));},Toward);
    }
    // One stripe of a canopy. Where and Shade give its rows from the wall to the front rail.
    // There it rolls over into a tongue of the same cloth, and the light runs on over the lip.
    template<class TWhere,class TShade> void Stripe(Reef::FReefMesh& Silk,int Folds,TWhere Where,TShade Shade,double Drop,double Held,V Toward,const Tone& Dye) const
    {
        Weave(Silk,Folds+3,1,[&](int J,int I)
            {
                if(J<=Folds)return Where(J,I);
                const double In=Scallop[J-Folds][0],Down=Scallop[J-Folds][1];
                return FMath::Lerp(Where(Folds,0),Where(Folds,1),I?1.-In:In)-Lift(Drop*Down)+Toward*Down;
            },
            [&](int J,int I)
            {
                if(J<=Folds)return Shade(J,I);
                const double Down=Scallop[J-Folds][1];
                return Sway(Lit(Dye,.78+.22*Down),FMath::Lerp(Held,.9,Down));
            },Lift(1.));
    }
    // Every lantern hangs from the panel it lights up with. It is blown glass between a
    // foot and a hood of brass, and it burns hottest round the middle.
    void Lantern(int Id,V Hook,double Drop,double R,uint32 Hue=0xff8b32,bool Beside=false,bool Hall=false)
    {
        if(!Ornate)return;
        const V Heart=Hook-Lift(Drop+1.4*R);
        Kit.Kindle(Id,Kit.At(Heart),R,Hue);
        TArray<FCut,TInlineAllocator<16>> Cord;
        Cord.Add({Hook,1.3,1.3,Walnut});
        Cord.Add({Heart+Lift(1.5*R),1.3,1.3,Walnut});
        Grown(Kit.Art(Id),Cord,V(1,0,0),4);
        const FLinearColor Glow=Reef::Dye(Hue,.62f);
        const Tone Ember(Glow),Hot(FMath::Lerp(Glow,Reef::Dye(0xffb840,1.f),.66f)),Warm(FMath::Lerp(Glow,Reef::Dye(0xffce6a,1.f),.43f));
        const Tone Deep=Lit(Brass,.55),Bright=Gleam(Brass,.3);
        if(Hall)
        {
            // In the caravan hall the brass cases have six bulging panes,
            // brightest at the waist, and an enamel cap cut like a bud.
            Mould(Kit.Art(Id),10,24,[&](int J,int K)
            {
                const double T=J*.1,A=Tau*K/24.,Flute=FMath::Square(sin(3.*A));
                const double FluteWidth=.5+(.45+.11*Flute)*sin(.5*Tau*T);
                return Heart+R*(Compass(A)*FluteWidth+Lift(2.08*T-1.08));
            },[&](int J,int K)
            {
                if(K%4==0)return J==2 || J==8?Bright:Deep;
                const double Light=sin(Tau*J/20.)*(K%4==2?1.:.74);
                return Blend(Ember,J<5?Hot:Warm,Light);
            });
            Spun(Id,Heart,{{-1.86*R,0.,Gleam(Brass)},{-1.68*R,.14*R,Brass},{-1.53*R,.1*R,Deep},
                {-1.32*R,.27*R,Cobalt},{-1.17*R,.59*R,Teal},{-1.09*R,.69*R,Brass},
                {-.99*R,.72*R,Bright},{-.94*R,.53*R,Deep}},20);
            Spun(Id,Heart,{{.86*R,.54*R,Deep},{.88*R,1.04*R,Deep},{.98*R,1.05*R,Brass},
                {1.04*R,.94*R,Bright},{1.12*R,.82*R,Teal},{1.28*R,.48*R,Cobalt},
                {1.43*R,.32*R,Night},{1.48*R,.35*R,Brass},{1.62*R,0.,Bright}},20);
            return;
        }
        // There are over fifty, so only the great ones of the halls are turned any finer, and
        // those beside a door or in the gateway, which people pass closest to.
        const int Sides=Beside?14:R<18.?10:12;
        Spun(Id,Heart,{{-1.86*R,0.,Bright},{-1.56*R,.11*R,Brass},{-1.28*R,.36*R,Brass},{-1.06*R,.62*R,Deep}},Sides);
        Spun(Id,Heart,{{-1.12*R,.5*R,Ember},{-.74*R,.9*R,Ember},{-.08*R,1.03*R,Hot},{.62*R,.87*R,Warm},{1.02*R,.6*R,Ember}},Sides);
        Spun(Id,Heart,{{.98*R,.6*R,Deep},{.92*R,R,Deep},{1.05*R,.97*R,Bright},{1.34*R,.34*R,Brass},{1.66*R,0.,Bright}},Sides);
        if(R<15.)return;
        // The larger ones have a cage, whose four bars close round the glass.
        static constexpr double Cage[][2]={{-1.12,.54},{-.74,.94},{-.08,1.07},{.62,.91},{1.02,.64}};
        for(int K=0;K<4;++K)
        {
            const double A=(K+.5)*Quarter;
            TArray<FCut,TInlineAllocator<16>> Bar;
            for(const auto& Q:Cage)Bar.Add({Heart+Compass(A)*(Q[1]*R)+Lift(Q[0]*R),.07*R,.07*R,Brass});
            Grown(Kit.Art(Id),Bar,Compass(A-Quarter),3);
        }
    }
    // A bracket on a wall, and the lantern on it.
    void Sconce(int Id,const FFace& F,double S,double Z,double R,uint32 Hue=0xff8b32,bool Hall=false)
    {
        if(!Ornate)return;
        const double Reach=R+14.,Turn=Handed(F);
        // The plate is drawn out to a point above and below, and falls away to the wall.
        static constexpr double Outline[][2]={{0.,-20.},{3.4,-16.},{6.2,-10.4},{7.,-4.},{6.2,2.},{3.6,7.4},{0.,12.},{-3.6,7.4},{-6.2,2.},{-7.,-4.},{-6.2,-10.4},{-3.4,-16.}};
        Mould(Kit.Art(Id),2,12,[&](int J,int K)
            {
                const double Size=J==0?1.:J==1?.68:0.;
                return F(S+Turn*Size*Outline[K][0],Z-4.+Size*(Outline[K][1]+4.),J==0?-.4:J==1?3.:3.5);
            },[&](int J,int){return J==0?Lit(Brass,.6):J==1?Brass:Gleam(Brass,.3);});
        TArray<FCut,TInlineAllocator<16>> Arm;
        Arm.Add({F(S,Z-14.,2),2.8,2.8,Lit(Brass,.6)});
        Arm.Add({F(S,Z-10.,Reach*.42),2.4,2.4,Brass});
        Arm.Add({F(S,Z,Reach*.8),2.1,2.1,Brass});
        Arm.Add({F(S,Z+6.5,Reach),1.9,1.9,Gleam(Brass)});
        Arm.Add({F(S,Z+14.,Reach+1.),2.6,2.6,Brass});
        Arm.Add({F(S,Z+17.,Reach-1.),0.,0.,Gleam(Brass)});
        Grown(Kit.Art(Id),Arm,F.Along,Hall?10:5);
        Lantern(Id,F(S,Z+5.,Reach),4,R,Hue,true,Hall);
    }
    // A pot on a narrow foot. The zigzag of the house runs round its shoulder, the glaze of its
    // neck ends where it happened to run, and its lip is as thick as the clay. That rolls over from
    // the outside to the inside, and so many hands have worn it smooth that it holds a ring of light
    // under any sky. Within it the neck goes down into the dark. A jar is lit by the line that
    // the potter drew and not by its facets, so its belly stays soft, and a finer ring can join on
    // to a plain one.
    void Jar(int Id,V Foot,double High,double Girth,const Tone& Body,const Tone& Neck)
    {
        if(!Ornate)return;
        // That line, from the foot to the underside of the lip, by shares of the girth and the height.
        static constexpr double Outline[][2]={{.5,0.},{.7,.1},{.885,.23},{1.,.4},{.955,.53},{.855,.61},{.665,.7},{.48,.79},{.425,.87},{.625,.965}};
        // The rings that lie on it. More light than one is an edge in the sun.
        struct FTurn{double T,Light;bool Painted,Great;};
        static constexpr FTurn Turns[]={{0.,.5,false,false},{1.,.68,false,true},{2.,.84,false,false},{3.,1.,false,false},{4.,1.1,false,false},
            {4.,.92,true,false},{5.,1.,true,false},{5.,1.1,false,false},{6.,.94,false,true},{7.,.78,false,false},
            {7.,.92,true,false},{8.,.72,true,false},{9.,1.,true,false}};
        const bool Grand=Girth>15.,Small=Girth<10.,Plain=Body.Color==Neck.Color;
        const int Sides=Small?10:!Grand?12:Girth<20.?16:18;
        const FVector2D Size(Girth,High);
        // No two of them stand turned the same way.
        const double Phase=.37*Foot.X+.21*Foot.Y;
        struct FPlace{FVector2D At,Look;};
        auto& Mesh=Kit.Art(Id);
        int Last=INDEX_NONE,Before=0;
        auto Ring=[&](int Corners,bool Joined,const Tone& Paint,auto&& Place)
        {
            const int First=Mesh.P.Num();
            for(int K=0;K<Corners;++K)
            {
                const double A=K*Tau/Corners;
                const FPlace Here=Place(A);
                const V Ray=Compass(A+Phase);
                Mesh.Vertex(Kit.At(Foot+Ray*Here.At.X+Lift(Here.At.Y)),Kit.Heading.RotateVector((Ray*Here.Look.X+Lift(Here.Look.Y)).GetSafeNormal()),Paint);
            }
            if(Joined)Splice(Mesh,Last,Before,First,Corners);
            Last=First;
            Before=Corners;
        };
        double Done=-1.;
        for(const FTurn& Turn:Turns)
        {
            // Only a great jar takes every ring, and nothing is painted on plain brass.
            const bool Again=Turn.T==Done;
            if((Turn.Great && !Grand) || (Plain && Again))continue;
            const Tone& Raw=Turn.Painted?Neck:Body;
            // Both edges of the band go up and down together from corner to corner.
            const bool Band=!Plain && Girth>=12. && (Turn.T==4. || Turn.T==5.),Glaze=!Plain && Turn.T==7.;
            // The belly of a middling jar gets more corners where it is widest, for the sake of its outline.
            Ring(Turn.T==3. && !Grand && !Small?2*Sides:Sides,Last>=0 && !Again,Turn.Light>1.?Gleam(Raw,Turn.Light-1.):Lit(Raw,Turn.Light),[&](double A)
                {
                    const double T=Turn.T+(Band?.42*cos(.5*Sides*A):Glaze?.1*sin(2.*A+Phase)+.055*sin(3.*A-1.7*Phase):0.);
                    const FVector2D Way=(Through(Outline,T+.02)-Through(Outline,T-.02))*Size;
                    return FPlace{Through(Outline,T)*Size,FVector2D(Way.Y,-Way.X).GetSafeNormal()};
                });
            Done=Turn.T;
        }
        // The lip, the inside of the neck and the dark. The roll has twice the corners of the body, because
        // people look down on it.
        auto Rim=[&](int Corners,double R,double Z,double Out,double Up,const Tone& Paint)
        {
            Ring(Corners,true,Paint,[&](double){return FPlace{FVector2D(R,Z)*Size,FVector2D(Out,Up)};});
        };
        auto Rubbed=[&](double Light,float Rough)
        {
            Tone Paint=Gleam(Neck,Light);
            Paint.Rough=FMath::Min(Paint.Rough,Rough);
            return Paint;
        };
        if(!Small)Rim(2*Sides,.622,.985,.85,.53,Rubbed(.2,.5f));
        Rim(2*Sides,.57,1.,.05,1.,Rubbed(.42,.3f));
        Rim(Sides,.495,.982,-.75,.66,Rubbed(.1,.55f));
        Rim(Sides,.37,.86,-.95,.31,Lit(Neck,.34));
        Rim(1,0.,.74,0.,1.,Soot);
    }
    // A flower pot off the same wheel as the jars. Its foot is trimmed and undercut, and the zigzag
    // of the house is brushed round its belly in Dye. Its collar rolls over into a worn lip, and
    // within that the wall goes down to the earth.
    void Potted(int Id,V Foot,const Tone& Clay,const Tone& Dye)
    {
        if(!Ornate)return;
        constexpr int Sides=18;
        // From the foot up the outside, over the lip and down within it: how high a row lies, how
        // far out, its light, how far the brush swings there, and whether it is clay, dye or earth.
        // Where the brush swings, a row lies on the wall at whatever height it comes to.
        static constexpr double Rows[][5]={
            {0.,6.5,.46,0.,0.},{.9,7.1,1.1,0.,0.},{1.9,6.35,.6,0.,0.},{3.2,7.55,.86,0.,0.},{6.2,0.,.98,1.1,0.},{6.2,0.,.94,1.1,1.},
            {9.2,0.,1.,1.1,1.},{9.2,0.,1.06,1.1,0.},{12.6,10.25,.84,0.,0.},{13.8,11.3,.7,0.,0.},{15.2,11.85,1.,0.,0.},
            {18.1,11.95,1.16,0.,0.},{19.4,11.2,1.4,0.,0.},{18.9,10.4,1.1,0.,0.},{16.9,9.9,.5,0.,0.},{16.9,9.9,.8,0.,2.},{17.4,0.,1.,0.,2.}};
        // No two stand turned the same way, and no stroke of the brush is quite like the last.
        const double Phase=.37*Foot.X+.21*Foot.Y+.13*Foot.Z;
        Mould(Kit.Art(Id),int(UE_ARRAY_COUNT(Rows))-1,Sides,[&](int J,int K)
            {
                const double* Row=Rows[J];
                double Z=Row[0],R=Row[1];
                if(Row[3]>0.)
                {
                    Z+=Row[3]*(K%2?1.:-1.)+.24*sin(2.3*K+Row[0]+7.*Phase);
                    R=7.55+(Z-3.2)*(.3723-.0181*(Z-7.9));
                }
                return Foot+Compass(Phase+K*Tau/Sides)*R+Lift(Z);
            },[&](int J,int)
            {
                const double* Row=Rows[J];
                const Tone& Raw=Row[4]>1.?Soot:Row[4]>0.?Dye:Clay;
                Tone Paint=Row[2]>1.?Gleam(Raw,Row[2]-1.):Lit(Raw,Row[2]);
                // Hands have worn the lip smooth.
                if(J>10 && J<14)Paint.Rough=FMath::Min(Paint.Rough,.42f);
                return Paint;
            });
    }
    // A stuffed square. Its corners are drawn out thin, a cord is sewn into the seam and a
    // button holds the middle down.
    void Cushion(int Id,V Center,double X,double Y,double High,const Tone& Dye)
    {
        if(!Ornate)return;
        // How far out each row lies, how high, and how much light it gets. The underside is
        // open, because it always lies on something.
        static constexpr double Stuffing[][3]={{.66,-.84,.5},{.965,-.24,.62},{1.,.02,1.},{.96,.26,.8},{.83,.74,1.},{.45,.98,1.05},{0.,.6,.6}};
        // One quarter of the outline: the ends of two sides, and the corner between them.
        static constexpr double Outline[][2]={{.985,.56},{.955,.955},{.56,.985}};
        const Tone Piping=Gleam(Dye,.34);
        Mould(Kit.Art(Id),6,12,[&](int J,int K)
            {
                const double Out=Stuffing[J][0],A=K/3*Quarter,Thick=K%3==1?1.-.46*Out*Out:1.;
                const V D=(Compass(A)*Outline[K%3][0]+Compass(A+Quarter)*Outline[K%3][1])*Out;
                return Center+V(D.X*X,D.Y*Y,Stuffing[J][1]*Thick*High);
            },[&](int J,int){return Lit(J==2?Piping:Dye,Stuffing[J][2]);});
        Spun(Id,Center+Lift(.6*High),{{-.8,3.2,Lit(Brass,.6)},{1.1,2.8,Brass},{2.1,0.,Gleam(Brass,.35)}},7);
    }
    // Leaves that arch out of one root. Each is a channel, broad below the middle, dark at
    // the heart of the plant and pale along its margins. It closes to a single corner at
    // either end, and light rolls over the midrib from one half to the other. A small one takes
    // fewer rows, unless it stands Close to where people pass.
    void Bush(int Id,V Foot,double Size,bool Close=false)
    {
        if(!Ornate)return;
        // How far along the leaf each row lies, and half the breadth there.
        static constexpr double Tall[][2]={{.12,.072},{.34,.128},{.6,.116},{.82,.066}},Short[][2]={{.17,.086},{.44,.132},{.73,.094}};
        auto& Mesh=Kit.Art(Id);
        const bool Large=Size>40. || Close;
        const int Rows=Large?4:3;
        for(int K=0;K<9;++K)
        {
            // No two of them lean aside alike.
            const double A=K*2.4,Pitch=K<5?.62:1.2,Droop=K<5?.34:.1,Stray=.09*sin(3.7*K+Foot.X);
            const V Ray=Compass(A)*cos(Pitch)+Lift(sin(Pitch)),Flank=Compass(A+Quarter),Up=Ray^Flank;
            const Tone Leafage=K%2?Frond:Blend(Frond,Shoot,.5);
            const int First=Mesh.P.Num(),Start=Mesh.I.Num();
            auto Put=[&](double T,double Half,double E)
            {
                const V Rib=Foot+Ray*(Size*T)+Lift(Size*Droop*T*(.6-T))+Flank*(Size*Stray*T*T);
                Mesh.Vertex(Kit.At(Rib+(Flank*E+Up*(.42*FMath::Abs(E)))*(Size*Half)),V::UpVector,
                    Lit(Blend(Leafage,Shoot,T*T+(E==0.?0.:.3)),.42+.58*FMath::Min(1.,1.9*T)));
            };
            Put(0.,0.,0.);
            for(int J=0;J<Rows;++J)
            {
                const double* Row=Large?Tall[J]:Short[J];
                for(const double E:{-1.,0.,1.})Put(Row[0],Row[1],E);
            }
            Put(1.,0.,0.);
            const int Tip=Mesh.P.Num()-1;
            for(int I=0;I<2;++I)
            {
                Mesh.Tri(First,First+2+I,First+1+I);
                for(int J=1;J<Rows;++J)
                {
                    const int High=First+1+3*J+I,Low=High-3;
                    Mesh.Tri(Low,Low+1,High+1);
                    Mesh.Tri(Low,High+1,High);
                }
                Mesh.Tri(Tip-3+I,Tip-2+I,Tip);
            }
            Relight(Mesh,First,Start);
        }
    }
    // A planter comes up to the knee, and hides someone who crouches behind the
    // leaves. Its earth is part of the block.
    void Planter(V Foot,double X,double Y,double Size,const Tone& Glaze,std::initializer_list<int> Under={})
    {
        const int Id=Make(Part::Prop,Under);
        const double Low=Under.size()?0.:-12.;
        Stop(Id,Foot+V(-X,-Y,Low),Foot+V(X,Y,50));
        Tint(Id,Foot+V(-X,-Y,Low),Foot+V(X,Y,43),Lit(Glaze,.5),Gleam(Glaze,.1));
        Coping(Id,Foot+V(-X-3.,-Y-3.,43),Foot+V(X+3.,Y+3.,50),2.4,Cream);
        Flag(Id,Foot.X-X+5.,Foot.X+X-5.,Foot.Y-Y+5.,Foot.Y+Y-5.,Foot.Z+50.7,Soot);
        const bool Wide=X>Y;
        const int Count=FMath::Max(1,FMath::RoundToInt(FMath::Max(X,Y)/42.));
        for(int K=0;K<Count;++K)
        {
            const double S=((K+.5)/Count*2.-1.)*FMath::Max(X,Y);
            Bush(Id,Foot+V(Wide?S:0.,Wide?0.:S,48),Size*(K%2?.84:1.));
        }
    }
    // Trunk and crown lean the same way. Fronds are cloth and stop nothing.
    void Palm(V Foot,double Tall,double Bearing,double Bend,int Seed)
    {
        const int Id=Make(Part::Timber,{},150);
        const V Aim=Compass(Bearing);
        auto Stem=[&](double T){return Foot+Aim*(Tall*Bend*T*T)+Lift(Tall*T);};
        for(int K=0;K<2;++K)
        {
            const V A=K?Stem(.55):Foot-Lift(20.),B=Stem(K?1.:.55);
            Kit.Block(Id,(A+B)*.5,V(15.-3.*K,15.-3.*K,(B-A).Size()*.5),FQuat::FindBetweenNormals(V::UpVector,(B-A).GetSafeNormal()));
        }
        if(!Ornate)return;
        // The mason takes turned pieces under cloth for a palm and lays no grain on them, so
        // nothing on this trunk may be a flat facet.
        auto& Bole=Kit.Art(Id);
        const V Flank(-Aim.Y,Aim.X,0.),Head=Stem(1.);
        auto Upward=[&](double T){return (Aim*(2.*Bend*T)+Lift(1.)).GetSafeNormal();};
        // The scales of old leaves lap up the trunk. A ring of them has three rows, a dark
        // seat, a belly and a pale lip, and its points stand over the gaps of the last ring.
        constexpr int Around=10;
        const int Rings=FMath::RoundToInt(Tall/50.);
        auto Tooth=[](int J,int K){return J%3==1?0.:(K+J/3+(J%3?0:1))%2?1.:-1.;};
        Weave(Bole,3*Rings,Around,[&](int J,int K)
            {
                static constexpr double Rise[]={0.,.55,.96},Swell[]={.9,1.02,1.1};
                const double T=FMath::Lerp(-20./Tall,1.,(J/3+Rise[J%3])/Rings),A=K*Tau/Around,Notch=Tooth(J,K);
                const double R=(19.-8.2*T+6.*FMath::Exp(-13.*T))*(Swell[J%3]+(J%3==2?.05*Notch:0.));
                const V Up=Upward(T);
                return Stem(T)+Flank*(cos(A)*R)+(Flank^Up)*(sin(A)*R)+Up*(5.*Notch);
            },
            [&](int J,int K)
            {
                const double T=double(J)/(3*Rings);
                const Tone Bark=J%3==0?Lit(Umber,.4):J%3==1?Melt(Umber,Cedar,.5):Melt(Cedar,Terra,.46+.2*Tooth(J,K));
                return Lit(Melt(Bark,Shoot,FMath::Clamp(2.*T-1.68,0.,.32)),.8+.3*T);
            });
        // The heart of the crown closes the trunk. A new frond stands furled in it.
        Thrown(Id,Head,{{-16.,12.5,Lit(Umber,.45)},{-6.,16.5,Cedar},{6.,16.,Blend(Cedar,Shoot,.45)},{20.,9.,Blend(Shoot,Saffron,.3)},
            {34.,4.4,Shoot},{50.,3.2,Shoot},{66.,0.,Gleam(Shoot,.3)}},8,1.,FQuat::FindBetweenNormals(V::UpVector,Upward(1.)));
        for(int K=0;K<5;++K)
        {
            const double Turn=K*Tau/5.+.3;
            const V Ray=Compass(Turn),Bunch=Head+Ray*24.-Lift(28.+5.*(K%2));
            const Tone Ripe=K%2?Saffron:Blend(Madder,Saffron,.25),Gap=Lit(Madder,.36);
            TArray<FCut,TInlineAllocator<16>> Stalk;
            Stalk.Add({Head+Ray*8.+Lift(2.),3.,2.4,Cedar});
            Stalk.Add({Head+Ray*19.+Lift(3.),2.4,2.,Saffron});
            Stalk.Add({Head+Ray*25.-Lift(5.),2.,1.8,Saffron});
            Stalk.Add({Bunch+Lift(14.),1.6,1.6,Blend(Saffron,Shoot,.4)});
            Grown(Bole,Stalk,Compass(Turn+Quarter),4);
            // Every other corner of a bunch is a date. The ones between lie in its shade.
            Weave(Bole,6,8,[&](int J,int I)
                {
                    const double B=UE_DOUBLE_PI*(J/6.-.5),R=10.*cos(B)*(1.+.16*sin(B))*((J+I)%2?1.14:.9);
                    return Bunch+Compass(-I*Tau/8.)*R+Lift(20.*sin(B));
                },[&](int J,int I){return Lit((J+I)%2?Ripe:Gap,.8+.05*J);});
        }
        FRandomStream Sap(Seed);
        auto& Plume=Kit.Ribbon(Id);
        for(int J=0;J<15;++J)
        {
            const V Ray=Compass(Bearing+J*2.4),Across(-Ray.Y,Ray.X,0.);
            const bool Low=J<9;
            const double Long=Sap.FRandRange(186.f,228.f)*(Low?1.:.78),Soar=Low?.42:1.12,Fall=Low?.94:1.1;
            auto Spine=[&](double T){return Head+Ray*(Long*T)+Lift(Long*(Soar*T-Fall*T*T));};
            auto Onward=[&](double T){return (Ray+Lift(Soar-2.*Fall*T)).GetSafeNormal();};
            auto Loose=[](double T){return .4*T*T;};
            TArray<FCut,TInlineAllocator<16>> Rib;
            for(const double T:{0.,.1,.24,.42,.62,.82,1.})
                Rib.Add({Spine(T),FMath::Lerp(5.,.8,FMath::Sqrt(T)),FMath::Lerp(3.6,.7,FMath::Sqrt(T)),Sway(Blend(Shoot,Saffron,.5-.4*T),Loose(T))});
            Grown(Plume,Rib,Across,3);
            // Old fronds hang out deep and warm, and the young ones stand up fresh.
            const Tone Blade=Blend(Frond,Shoot,Low?.12:.42),Point=Low?Blend(Shoot,Saffron,.16):Gleam(Shoot);
            const Tone Middle=Blend(Blade,Point,.38);
            constexpr int Leaflets=11;
            auto Joint=[](int K){return .06+.92*K/Leaflets;};
            for(const double E:{-1.,1.})
            {
                // The way up from the frond at T, where it falls off to the side by Slope. All
                // leaflets of a side lie on one form, so the light passes from each to the next.
                auto Above=[&](double T,double Slope){return (Onward(T)^(Across+Lift(E*Slope))).GetSafeNormal();};
                const int Base=Plume.P.Num();
                for(int K=0;K<=Leaflets;++K)
                {
                    const double T=Joint(K);
                    Plume.Vertex(Kit.At(Spine(T)),Kit.Heading.RotateVector(Above(T,.2)),Sway(Lit(Blade,.48+.24*T),Loose(T)));
                }
                for(int K=0;K<Leaflets;++K)
                {
                    // One leaves the rib square, sweeps toward the tip and hangs. Its margins roll
                    // back a little, for a round light across it.
                    const double T0=Joint(K),T1=Joint(K+1),Mid=(T0+T1)*.5,Sweep=FMath::Min(1.04,T1+.1)-Mid;
                    const double Reach=Long*.27*sin(UE_DOUBLE_PI*(.14+.8*T0)),Light=1.+.1*sin(2.7*K+1.9*J+E);
                    const int First=Plume.P.Num(),Seam=Base+K;
                    auto Put=[&](double S,double Margin,const Tone& Dye)
                    {
                        const double T=Mid+Sweep*S*(.45+.55*S)+Margin*(T1-T0);
                        const V Where=Spine(T)+Across*(E*Reach*S)+Lift(Reach*S*(.2-.65*S));
                        const V Facing=(Above(T,.2-1.3*S)+Onward(T)*(1.3*Margin)).GetSafeNormal();
                        Plume.Vertex(Kit.At(Where),Kit.Heading.RotateVector(Facing),Sway(Lit(Dye,Light),Loose(T)+.12*S*S));
                    };
                    Put(.4,-.42,Blade);
                    Put(.4,.42,Blade);
                    Put(.76,-.26,Middle);
                    Put(.76,.26,Middle);
                    Put(1.,0.,Point);
                    Stitch(Plume,Seam,First,First+1);
                    Stitch(Plume,Seam,First+1,Seam+1);
                    Stitch(Plume,First,First+2,First+3);
                    Stitch(Plume,First,First+3,First+1);
                    Stitch(Plume,First+2,First+4,First+3);
                }
            }
        }
    }
    // Rolled carpets, stacked and roped. The lower two rolls stop a crouching
    // player being seen, and the third makes the stack chest high.
    void Bales(V Foot,bool Cross,double Half,std::initializer_list<int> Under={},bool Loaded=false)
    {
        const int Id=Make(Part::Prop,Under,120);
        const double Low=Under.size()?0.:-10.;
        auto On=[&](double Across,double Long,double Z){return Foot+(Cross?V(Across,Long,Z):V(Long,Across,Z));};
        Stop(Id,On(-46,-Half,Low),On(46,Half,46));
        Stop(Id,On(-24,-Half+6.,46),On(24,Half-6.,87));
        if(!Ornate)return;
        // A roll is one skin, from the core at one end to the core at the other.
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Cross?V(0,1,0):V(1,0,0));
        for(int K=0;K<3;++K)
        {
            const double Across=K==2?0.:K?23.:-23.,Z=K==2?63.:23.,End=Half-(K==2?5.:0.),Knot=End*.55;
            const Tone& Dye=K==0?Madder:K==1?Cobalt:Saffron;
            const Tone& Core=K==1?Saffron:Plum;
            const Tone Edge=Lit(Dye,.7),Wear=Gleam(Dye,.14),Bite=Lit(Dye,.84),Strand=Lit(Cream,.6);
            const int Sides=Loaded?24:14;
            Spun(Id,On(Across,0,Z),{{-End-.4,0.,Core},{-End-1.,6.5,Core},{-End-1.,6.5,Cream},{-End-.8,14.5,Cream},{-End-.8,14.5,Edge},{-End-.2,20.5,Edge},{-End+2.6,23.,Wear},
                {-Knot,22.2,Bite},{0.,23.6,Dye},{Knot,22.2,Bite},
                {End-2.6,23.,Wear},{End+.2,20.5,Edge},{End+.8,14.5,Edge},{End+.8,14.5,Cream},{End+1.,6.5,Cream},{End+1.,6.5,Core},{End+.4,0.,Core}},Sides,.6,Lie);
            // Two ropes bite into the pile, and it swells between them.
            for(const double Tie:{-Knot,Knot})Spun(Id,On(Across,0,Z),{{Tie-3.2,21.7,Strand},{Tie,24.8,Cream},{Tie+3.2,21.7,Strand}},Sides,.6,Lie);
            if(!Loaded)continue;
            // Follow the rounds of the exposed selvage back into the roll.
            const V Center=On(Across,0.,Z);
            for(double E:{-1.,1.})
            {
                TArray<FCut,TInlineAllocator<36>> Coil;
                for(int J=0;J<=32;++J)
                {
                    const double T=J/32.,A=K+2.25*T*Tau,R=3.+15.8*T;
                    const V P=Center+Lie.RotateVector(Compass(A)*R+Lift(E*(End+.78)));
                    Coil.Add({P,.86,.81,J<8?Strand:J<24?Edge:Cream});
                }
                Grown(Kit.Art(Id),Coil,Lie.GetAxisZ(),5,.77);
            }
            Mould(Kit.Art(Id),6,24,[&](int J,int I)
            {
                const double Along=(J-3.)*4.+(I%4<2?3.:-3.);
                const double R=23.6-1.4*FMath::Abs(Along)/Knot+(J%6?.69:-.52);
                return Center+Lie.RotateVector(Compass(Tau*I/24.)*R+Lift(Along));
            },[&](int J,int){return J==3?Dye:J%2?Cream:Core;});
        }
    }
    // Coarse cloth, gathered under a rolled mouth and heaped over the brim.
    void Sack(int Id,V Foot,double R,double High,const Tone& Heap)
    {
        if(!Ornate)return;
        const double H=High,Phase=.37*Foot.X+.21*Foot.Y;
        const FRing Rings[]={{-4.,.8*R,Lit(Cream,.5)},{.24*H,1.02*R,Lit(Cream,.82)},{.54*H,1.01*R,Cream},{.77*H,.8*R,Lit(Bleach,.72)},
            {.87*H,.88*R,Bleach},{.97*H,.88*R,Cream},{1.01*H,.81*R,Cream},{.97*H,.73*R,Lit(Bleach,.58)},
            {.97*H,.73*R,Lit(Heap,.62)},{1.1*H,.46*R,Heap},{1.21*H,0.,Gleam(Heap)}};
        // How deep the folds are in each row.
        static constexpr double Folds[]={0.,.01,.02,.07,.045,.025,.02,.02,.02,0.,0.};
        Mould(Kit.Art(Id),10,12,[&](int J,int K)
            {
                // It slumps a little to one side or another, and so does the heap.
                const double A=K*Tau/12.,Slump=J<3?.035*sin(2.*A+Phase):J==9?.07*sin(3.*A-Phase):0.;
                return Foot+Compass(A)*(Rings[J].R*(1.+Slump+(K%2?Folds[J]:-Folds[J])))+Lift(Rings[J].Z);
            },[&](int J,int){return Rings[J].Paint;});
    }

    // ---- The building, from the path inward ------------------------------------------------------

    static FFace Front(double X){return {V(X,0,0),V(0,1,0),V(1,0,0)};}
    static FFace Behind(double X){return {V(X,0,0),V(0,1,0),V(-1,0,0)};}
    static FFace North(double Y){return {V(0,Y,0),V(1,0,0),V(0,1,0)};}
    static FFace South(double Y){return {V(0,Y,0),V(1,0,0),V(0,-1,0)};}
    // Pairs run south, then north. The two ends of a mirrored stretch, in order.
    static double Hand(int K){return K?1.:-1.;}
    static double Lesser(int K,double A,double B){return K?A:-B;}
    static double Greater(int K,double A,double B){return K?B:-A;}

    // A solid mass with four finished sides, which lean in by Batter to the top.
    // Its collider stands half way through the slope.
    void Pile(int Id,V Lo,V Hi,const FCoat& Coat,double Batter=0.,const Tone& Cap=Sand)
    {
        const V Slim(Batter*.5,Batter*.5,0);
        Stop(Id,Lo+Slim,Hi-Slim);
        if(!Ornate)return;
        for(int K=0;K<4;++K)
        {
            const bool Back=K%2==0,EndOn=K<2;
            const double S0=EndOn?Lo.Y:Lo.X,S1=EndOn?Hi.Y:Hi.X;
            const double Plane=EndOn?(Back?Hi.X:Lo.X):(Back?Hi.Y:Lo.Y);
            const FFace F=EndOn?(Back?Front(Plane):Behind(Plane)):(Back?North(Plane):South(Plane));
            Leaf(Id,F(S0,Lo.Z),F(S1,Lo.Z),F(S1-Batter,Hi.Z,-Batter),F(S0+Batter,Hi.Z,-Batter),F.Out,Coat.Low,Coat.High);
            if(!Coat.Street)continue;
            if(Lo.Z<0.)Skirt(Id,F,S0,S1);
            FFace Upper=F;
            Upper.Base-=F.Out*Batter;
            if(Hi.Z-Lo.Z>200.)Cornice(Id,Upper,S0+Batter,S1-Batter,Hi.Z);
        }
        Flag(Id,Lo.X+Batter,Hi.X-Batter,Lo.Y+Batter,Hi.Y-Batter,Hi.Z,Cap);
        if(Lo.Z>0.)Leaf(Id,Lo,V(Hi.X,Lo.Y,Lo.Z),V(Hi.X,Hi.Y,Lo.Z),V(Lo.X,Hi.Y,Lo.Z),Lift(-1.),Brick);
    }
    void Pennon(int Id,V Hoist,double Long,double Broadest,const Tone& Upper,const Tone& Lower)
    {
        if(!Ornate)return;
        auto& Silk=Kit.Ribbon(Id);
        const V Wind(-.42,.9,0.),Aside(-Wind.Y,Wind.X,0.);
        auto On=[&](double T,double E){return Hoist+Wind*(6.+Long*T)+Aside*(9.*sin(6.*T))-Lift(16.*T+Broadest*(E+(.5-E)*T*.8));};
        constexpr int Folds=11;
        for(const double Half:{0.,.5})
        {
            const Tone& Dye=Half>0.?Lower:Upper;
            Weave(Silk,Folds,1,[&](int K,int I){return On(double(K)/Folds,Half+.5*I);},
                [&](int K,int)
                {
                    const double T=double(K)/Folds;
                    return Sway(Lit(Dye,.76+.26*T),1.6*T);
                },Aside);
        }
    }
    // A square roof that sweeps up in one curve through a few levels, each given by its
    // height, half its breadth and its glaze. Every course keeps corners of its own, for
    // the mason to lay tiles on. Only the light runs on from one to the next.
    void Sweep(int Id,V Center,std::initializer_list<FRing> Levels,int Courses,double Gauge)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FRing* Key=Levels.begin();
        const int Last=int(Levels.size())-1,Rows=Last*Courses;
        auto Knot=[&](int At)
        {
            // Past either end the line goes on as it came.
            const FRing& Here=Key[FMath::Clamp(At,0,Last)];
            const FRing& Next=Key[At<0?1:Last-1];
            const FVector2D P(Here.R,Here.Z);
            return At<0 || At>Last?P*2.-FVector2D(Next.R,Next.Z):P;
        };
        // Half the breadth and the height, where T counts the levels.
        auto Line=[&](double T)
        {
            const int At=FMath::Min(int(T),Last-1);
            const double U=T-At;
            const FVector2D A=Knot(At-1),B=Knot(At),C=Knot(At+1),D=Knot(At+2);
            return (B*2.+(C-A)*U+(A*2.-B*5.+C*4.-D)*(U*U)+(B*3.-A-C*3.+D)*(U*U*U))*.5;
        };
        auto Grade=[&](double T){return Line(FMath::Min(T+.02,double(Last)))-Line(FMath::Max(T-.02,0.));};
        auto Glaze=[&](double T)
        {
            const int At=FMath::Min(int(T),Last-1);
            return Melt(Key[At].Paint,Key[At+1].Paint,T-At);
        };
        for(int J=0;J<Rows;++J)
        {
            const double T0=double(J)/Courses,T1=double(J+1)/Courses;
            const FVector2D Low=Line(T0),High=Line(T1),Steep[]={Grade(T0),Grade(T1)};
            for(int K=0;K<4;++K)
            {
                const V Out=Compass(K*Quarter),Along=Compass(K*Quarter+Quarter);
                const int First=Sheet(Mesh,Center+(Out-Along)*Low.X+Lift(Low.Y),Center+(Out+Along)*Low.X+Lift(Low.Y),
                    Center+(Out+Along)*High.X+Lift(High.Y),Center+(Out-Along)*High.X+Lift(High.Y),Out+Lift(.5),Glaze(T0),Glaze(T1));
                for(int I=0;I<4;++I)Mesh.N[First+I]=Kit.Heading.RotateVector((Out*Steep[I/2].Y-Lift(Steep[I/2].X)).GetSafeNormal());
            }
        }
        // A roll covers each hip, down to a gilt knob at the eave.
        for(const double Sx:{-1.,1.})for(const double Sy:{-1.,1.})
        {
            TArray<FCut,TInlineAllocator<16>> Hip;
            for(int J=0;J<=Rows;++J)
            {
                const FVector2D P=Line(double(J)/Courses);
                const double R=Gauge*(1.-.45*J/Rows);
                Hip.Add({Center+V(Sx*P.X,Sy*P.X,P.Y+1.),R,R,Lit(Saffron,.8+.2*J/Rows)});
            }
            Grown(Mesh,Hip,V(-Sy,Sx,0).GetSafeNormal(),5);
            Ball(Id,Hip[0].At,V(1.7*Gauge),Brass,6);
        }
    }
    // A book on a shelf. Its back is rounded, and a sliver of the pages shows on top.
    void Volume(int Id,const FFace& F,double S0,double S1,double Z0,double Z1,double Proud,const Tone& Paint)
    {
        if(!Ornate)return;
        static constexpr double Round[][2]={{0.,0.},{0.,.6},{.2,.9},{.5,1.},{.8,.9},{1.,.6},{1.,0.}};
        Weave(Kit.Art(Id),1,6,[&](int J,int K){return F(FMath::Lerp(S0,S1,Round[K][0]),J?Z1:Z0,(Proud+1.)*Round[K][1]-1.);},
            [&](int J,int K){return Lit(Paint,(J?1.:.8)*(K==3?1.06:1.));},F.Out);
        const double Inset=.2*(S1-S0);
        Leaf(Id,F(S0,Z1-.6,-1.),F(S1,Z1-.6,-1.),F(S1-Inset,Z1-.6,.84*Proud),F(S0+Inset,Z1-.6,.84*Proud),Lift(1.),Cream);
    }
    // A cloth that hangs to the ground round a block, in shallow pleats. The zigzag is woven
    // into it and turns on every ridge. It stays inside what the block stops.
    void Valance(int Id,V Foot,double X,double Y,double Low,double High,const Tone& Cloth,const Tone& Hem)
    {
        if(!Ornate)return;
        // One corner of the plan, and how far the cloth stands out there when it is loose.
        struct FPleat{V At,Out;double Slack;};
        TArray<FPleat,TInlineAllocator<64>> Line;
        for(int Side=0;Side<4;++Side)
        {
            const V Out=Compass(Side*Quarter),Along=Compass(Side*Quarter+Quarter);
            const double Far=(Side%2?Y:X)-3.,Half=(Side%2?X:Y)-7.;
            const int Count=2*FMath::Max(1,FMath::RoundToInt((Half+3.)/19.));
            for(int I=0;I<=Count;++I)Line.Add({Foot+Out*Far+Along*(Half*(2.*I/Count-1.)),Out,I%2?2.7:I%Count?.3:1.2});
        }
        const double Top=High-7.;
        auto Ridge=[&](int K){return Line[K].Slack>2.;};
        auto Level=[&](int J,int K)
        {
            const double Zig=High*(Ridge(K)?.31:.18);
            return J==0?Low:J<3?Zig:J<5?Zig+.1*High:Top;
        };
        Mould(Kit.Art(Id),5,Line.Num(),[&](int J,int K)
            {
                const double Z=Level(J,K);
                return Line[K].At+Line[K].Out*(Line[K].Slack*(1.-FMath::Max(0.,Z)/Top))+Lift(Z);
            },
            [&](int J,int K)
            {
                const double Fold=Ridge(K)?1.:.88;
                if(J==2 || J==3)return Lit(Hem,Fold);
                return Lit(Cloth,Fold*FMath::Lerp(.6,1.,FMath::Max(0.,Level(J,K))/Top));
            });
    }
    // A table, a bench or a counter. It is one block to the floor, with a cloth
    // that hangs to the ground so that nothing seems to be open under it. A workbench
    // is boarded instead and shows its timber.
    int Counter(V Foot,double X,double Y,double High,const Tone& Cloth,const Tone& Hem,std::initializer_list<int> Under={})
    {
        const int Id=Make(Part::Prop,Under,110);
        const double Low=Under.size()?0.:-10.;
        Stop(Id,Foot+V(-X,-Y,Low),Foot+V(X,Y,High));
        if(!Ornate)return Id;
        const bool Boarded=Cloth.Color==Walnut.Color || Cloth.Color==Cedar.Color;
        if(Boarded)Tint(Id,Foot+V(-X+3.,-Y+3.,Low),Foot+V(X-3.,Y-3.,High-7.),Lit(Cloth,.6),Cloth);
        else Valance(Id,Foot,X,Y,Low,High,Cloth,Hem);
        Coping(Id,Foot+V(-X,-Y,High-7.),Foot+V(X,Y,High),1.6,Cedar);
        for(int K=0;Boarded && K<4;++K)
        {
            const bool Back=K%2==0,EndOn=K<2;
            const double Plane=EndOn?Foot.X+(Back?X-3.:3.-X):Foot.Y+(Back?Y-3.:3.-Y);
            const FFace F=EndOn?(Back?Front(Plane):Behind(Plane)):(Back?North(Plane):South(Plane));
            const double Mid=EndOn?Foot.Y:Foot.X,Half=(EndOn?Y:X)-4.;
            Shimmer(Id,F,Mid-Half,Mid+Half,Foot.Z+High*.18,High*.1,High*.13,.9,Hem,19);
        }
        return Id;
    }

    int Portal=0,Postern=0,Outer[2]={},Arcade[2]={},Blank[2]={},Turret[2]={},Cheek[2]={},GateDeck[2]={},Gallery[2]={};
    int TowerWall[4]={},TowerUp[4]={},TowerFloor=0,Lookout=0;

    // Two tall turrets, a glazed arch between them and a covered way to either
    // side. The south way is open to the court, and the north one is blue and dark.
    void Gate()
    {
        Portal=Make(Part::Masonry,{},380);
        Wall(Portal,V(1810,-172,Sunk),V(1870,172,One),Lime,Lime,{{0,110}},-1000,318,112);
        Postern=Make(Part::Masonry);
        Wall(Postern,V(1500,-200,Sunk),V(1540,200,Bed),Stone,Lime,{{0,110}},-1000,304,104);

        Arcade[0]=Make(Part::Masonry);
        Wall(Arcade[0],V(1500,-1000,Sunk),V(1540,-600,Bed),Stone,Lime,{{-800,110}},-1000,270);
        Arcade[1]=Make(Part::Masonry);
        Wall(Arcade[1],V(1500,-600,Sunk),V(1540,-200,Bed),Stone,Lime,{{-400,110}},-1000,270);
        Blank[0]=Make(Part::Masonry);
        Wall(Blank[0],V(1500,200,Sunk),V(1540,600,Bed),Pale,Azure);
        Blank[1]=Make(Part::Masonry);
        Wall(Blank[1],V(1500,600,Sunk),V(1540,1000,Bed),Pale,Azure);
        for(const double Y:{330.,730.})Niche(Blank[Y>600.],Front(1540),Y,64,196,36,Teal);
        Lattice(Blank[0],Behind(1500),318,120,222,40,Teal);

        for(const int K:{0,1})
        {
            const double E=Hand(K);
            const FCoat& Within=K?Azure:Lime;
            Outer[K]=Make(Part::Masonry);
            Wall(Outer[K],V(1810,Lesser(K,458,1000),Sunk),V(1850,Greater(K,458,1000),Bed),Within,Stone,{{E*740,42}},120,232);
            for(const double Y:{590.,890.})Lattice(Outer[K],Front(1850),E*Y,128,236,35,K?Teal:Cobalt);
            Worn(Outer[K],Front(1850),E*672,100,30,15);

            // The turrets are solid up to the deck, and lean in a little.
            Turret[K]=Make(Part::Masonry,{},420);
            Pile(Turret[K],V(1800,Lesser(K,160,470),Sunk),V(2010,Greater(K,160,470),One),Stone,10);
            Mirage(Turret[K],Front(2006.5),E*315,104,298,100,K==0);
            Sconce(Turret[K],K?South(165):North(-165),1936,246,15);

            Cheek[K]=Make(Part::Masonry);
            Wall(Cheek[K],V(1540,Lesser(K,160,200),Sunk),V(1810,Greater(K,160,200),Bed),K?Lime:Within,K?Within:Lime,{{1675,100}},-1000,270);

            GateDeck[K]=Make(Part::Floor,{Portal,Turret[K],Cheek[K],Postern,K?Blank[0]:Arcade[1]});
            Deck(GateDeck[K],1500,1810,Lesser(K,0,460),Greater(K,0,460),One,2,false);
            Lantern(GateDeck[K],V(1675,E*84,Bed-13),4,15,0xff8b32,true);
            Lantern(GateDeck[K],V(1600,E*330,Bed-13),4,14);
            Gallery[K]=Make(Part::Floor,{Outer[K],K?Blank[0]:Arcade[0],K?Blank[1]:Arcade[1]});
            Deck(Gallery[K],1500,1850,Lesser(K,460,1000),Greater(K,460,1000),One,3,false);
            Lantern(Gallery[K],V(1602,E*760,Bed-13),4,14,K?0x3aa8ff:0xff8b32);

            const int Rim=Make(Part::Masonry,{Gallery[K]});
            Parapet(Rim,V(1820,Lesser(K,460,1000),One),V(1850,Greater(K,460,1000),One+96),Lime,Stone,3);

            // A sentry's room, open at the back, with one window on the road.
            const int Watch=Make(Part::Masonry,{Turret[K],GateDeck[K]},340);
            Wall(Watch,V(1960,Lesser(K,170,460),One),V(2000,Greater(K,170,460),690),Lime,Stone,{{E*315,64}},456,606);
            Wall(Watch,V(1690,Lesser(K,420,460),One),V(1960,Greater(K,420,460),690),K?Lime:Stone,K?Stone:Lime);
            Wall(Watch,V(1690,Lesser(K,170,210),One),V(1960,Greater(K,170,210),690),K?Stone:Lime,K?Lime:Stone);
            Lattice(Watch,K?North(460):South(-460),1840,470,578,40,K?Teal:Cobalt);
            Clasp(Watch,2000,E*460,1,E,One,690,Azure,38);
            Clasp(Watch,2000,E*170,1,-E,One,690,Azure,38);
            const int Lid=Make(Part::Roof,{Watch},240);
            Deck(Lid,1680,2010,Lesser(K,160,470),Greater(K,160,470),714,15,false);
            Horn(Lid,V(2010,E*470,714),1,E,104,142);
            Horn(Lid,V(2010,E*160,714),1,-E,104,142);
            Lantern(Lid,V(1830,E*315,690-13),4,13);
            // The house colours, one to each turret.
            Thrown(Lid,V(1740,E*315,714),{{0,28,Lit(Cobalt,.55)},{5,29,Cobalt},{9,24,Lit(Cobalt,.8)},{22,18,Cobalt},{28,17,Gleam(Cobalt)},{31,12,Cobalt},{31,0,Cobalt}},12);
            Pole(Lid,V(1740,E*315,740),V(1740,E*315,1010),4.5,Cedar,6);
            Finial(Lid,V(1740,E*315,1006),9,30);
            Pennon(Lid,V(1740,E*315,1002),230,58,K?Cobalt:Madder,K?Cream:Saffron);
        }

        // The gable steps up between the turrets, and hides whoever is on the deck.
        const int Gable=Make(Part::Masonry,{Portal});
        Wall(Gable,V(1830,-168,One),V(1870,168,464),Lime,Azure);
        Stop(Gable,V(1830,-106,464),V(1870,106,552));
        Stop(Gable,V(1830,-52,552),V(1870,52,630));
        Trim(Gable,V(1830,-106,464),V(1870,106,552),Cobalt);
        Trim(Gable,V(1830,-52,552),V(1870,52,630),Cobalt);
        Trim(Gable,V(1826,-171,458),V(1874,171,466),Cream);
        Trim(Gable,V(1826,-110,546),V(1874,110,554),Cream);
        Trim(Gable,V(1826,-56,624),V(1874,56,632),Cream);
        const FFace Sign=Front(1870);
        for(int K=0;K<3;++K)Shimmer(Gable,Sign,-158,158,376.+K*27.,7,14,1.6+.4*K,K==1?Saffron:K?Cream:Teal,33);
        Beast(Gable,Sign,-8,468,86,76,64,1.6,Brass);
        Jewel(Gable,Sign,0,592,25.5,21,12,Brass);
        for(const double E:{-1.,1.})Finial(Gable,V(1850,E*88,553.5),12,34);
        Finial(Gable,V(1850,0,631.5),17,54,12);

        // Low rails along the court side, with a carpet or two over them.
        const int Balcony=Make(Part::Masonry,{GateDeck[0],GateDeck[1]});
        Parapet(Balcony,V(1500,-200,One),V(1520,200,One+92),Lime,Lime);
        Drape(Balcony,Behind(1500),-104,One+89,34,80,Madder,Saffron);
        Drape(Balcony,Behind(1500),104,One+89,34,80,Cobalt,Cream);
        const int Walk=Make(Part::Masonry,{Gallery[0]});
        Parapet(Walk,V(1500,-900,One),V(1520,-520,One+92),Lime,Lime);
        Drape(Walk,Behind(1500),-710,One+89,46,82,Saffron,Plum);
        const int Guard=Make(Part::Masonry,{Gallery[1]});
        Parapet(Guard,V(1500,470,One),V(1520,820,One+92),Lime,Lime);

        // What the watch keeps in its galleries. The way through stays clear.
        const int Store=Counter(V(1786,-905,0),24,58,74,Walnut,Brass);
        for(int K=0;K<3;++K)Jar(Store,V(1786,-945.+K*40.,74),34.+7.*(K%2),13,K==1?Cobalt:Rose,Cream);
        const int Rack=Make(Part::Prop,{Outer[1]},100);
        Mass(Rack,V(1782,852,8),V(1810,968,30),Walnut);
        Mass(Rack,V(1790,852,150),V(1810,968,166),Walnut);
        for(int K=0;K<6;++K)
        {
            const double Y=862.+K*19.;
            Pole(Rack,V(1788,Y,30),V(1794,Y,236),2.2,Cedar,5);
            Spun(Rack,V(1794,Y,230),{{0,2.4,Lit(Brass,.55)},{6,5.1,Brass},{13,4.7,Brass},{21.5,2.5,Gleam(Brass,.2)},{29,0,Gleam(Brass,.4)}},8);
        }
    }

    // The landmark. Guardroom, watch room and an open lookout, under a lantern
    // that can be seen from the next region.
    void Tower()
    {
        TowerWall[0]=Make(Part::Masonry);
        Wall(TowerWall[0],V(1250,-1560,Sunk),V(1290,-1000,Bed),Mist,Lime,{{-1300,110}},-1000,270);
        TowerWall[1]=Make(Part::Masonry);
        Wall(TowerWall[1],V(1810,-1560,Sunk),V(1850,-1000,Bed),Lime,Stone,{{-1290,46}},120,232);
        TowerWall[2]=Make(Part::Masonry,{},320);
        Wall(TowerWall[2],V(1250,-1600,Sunk),V(1850,-1560,Bed),Stone,Lime);
        TowerWall[3]=Make(Part::Masonry);
        Wall(TowerWall[3],V(1290,-1040,Sunk),V(1810,-1000,Bed),Lime,Stone,{{1675,110}},-1000,270);
        for(const double Y:{-1455.,-1125.})Lattice(TowerWall[1],Front(1850),Y,122,236,38,Cobalt);
        Mirage(TowerWall[2],South(-1600),1550,100,290,112,true);
        for(const double X:{1340.,1760.})Niche(TowerWall[2],South(-1600),X,104,236,32,Cobalt);
        Clasp(TowerWall[2],1850,-1600,1,-1,-16,Bed,Azure,88);
        Clasp(TowerWall[0],1250,-1000,-1,1,-16,Bed,Azure,38);
        Lattice(TowerWall[3],North(-1000),1394,122,226,42,Teal);

        TowerFloor=Make(Part::Floor,{TowerWall[0],TowerWall[1],TowerWall[2],TowerWall[3]});
        Deck(TowerFloor,1250,1850,-1600,-1000,One,9,true);
        Frieze(TowerFloor,North(-1000),1250,1498,Bed,One);
        Lantern(TowerFloor,V(1500,-1240,Bed-13),6,16);

        TowerUp[0]=Make(Part::Masonry,{TowerFloor,TowerWall[0]});
        Wall(TowerUp[0],V(1250,-1560,One),V(1290,-1000,Loft),Stone,Lime,{{-1180,90}},-1000,626);
        TowerUp[1]=Make(Part::Masonry,{TowerFloor,TowerWall[1]});
        Wall(TowerUp[1],V(1810,-1560,One),V(1850,-1000,Loft),Lime,Stone,{{-1430,54},{-1170,54}},456,606);
        TowerUp[2]=Make(Part::Masonry,{TowerFloor,TowerWall[2]});
        Wall(TowerUp[2],V(1250,-1600,One),V(1850,-1560,Loft),Stone,Lime,{{1550,74}},456,606);
        TowerUp[3]=Make(Part::Masonry,{TowerFloor,TowerWall[3]});
        Wall(TowerUp[3],V(1290,-1040,One),V(1810,-1000,Loft),Lime,Stone,{{1675,100}},-1000,626);
        Niche(TowerUp[1],Front(1850),-1300,428,618,32,Night);
        for(const double X:{1382.,1718.})Niche(TowerUp[2],South(-1600),X,428,618,34,X<1500.?Cobalt:Night);
        Lattice(TowerUp[3],North(-1000),1412,480,584,40,Cobalt);
        Clasp(TowerUp[2],1850,-1600,1,-1,One,Loft,Azure,88);
        Clasp(TowerUp[2],1250,-1600,-1,-1,One,Loft,Azure,88);
        Clasp(TowerUp[3],1850,-1000,1,1,One,Loft,Azure,38);
        Clasp(TowerUp[3],1250,-1000,-1,1,One,Loft,Azure,38);

        Lookout=Make(Part::Floor,{TowerUp[0],TowerUp[1],TowerUp[2],TowerUp[3]});
        Deck(Lookout,1250,1850,-1600,-1000,Two,15,false);
        Lantern(Lookout,V(1500,-1260,Loft-13),6,16);

        int Pier[4]={};
        for(int K=0;K<4;++K)
        {
            const double Sx=K%2?1.:-1.,Sy=K<2?-1.:1.,X=1550.+Sx*258.,Y=-1300.+Sy*258.;
            Pier[K]=Make(Part::Masonry,{Lookout},300);
            Pile(Pier[K],V(X-42.,Y-42.,Two),V(X+42.,Y+42.,1010),Azure,3);
            Niche(Pier[K],Sx>0.?Front(1849):Behind(1251),Y,772,934,20,Teal);
            Niche(Pier[K],Sy>0.?North(-1001):South(-1599),X,772,934,20,Saffron);
            for(const double Z:{727.,995.})Trim(Pier[K],V(X-45.,Y-45.,Z-7.),V(X+45.,Y+45.,Z+7.),Cream);
        }
        // Chest-high cover on all four sides, with a gap where the flight comes up.
        const int Fore=Make(Part::Masonry,{Lookout}),Flank=Make(Part::Masonry,{Lookout}),Yard=Make(Part::Masonry,{Lookout}),Gap=Make(Part::Masonry,{Lookout});
        Parapet(Fore,V(1822,-1516,Two),V(1850,-1084,Two+96),Lime,Lime);
        Parapet(Flank,V(1334,-1600,Two),V(1766,-1572,Two+96),Lime,Lime);
        Parapet(Yard,V(1334,-1028,Two),V(1766,-1000,Two+96),Lime,Lime);
        Parapet(Gap,V(1250,-1292,Two),V(1278,-1084,Two+96),Lime,Lime);
        Drape(Fore,Front(1850),-1300,Two+92,62,84,Madder,Saffron);
        Drape(Flank,South(-1600),1550,Two+92,62,84,Cobalt,Cream);
        Drape(Yard,North(-1000),1550,Two+92,62,84,Madder,Saffron);

        const V Heart(1550,-1300,0);
        const int Crown=Make(Part::Roof,{Pier[0],Pier[1],Pier[2],Pier[3]},420);
        Deck(Crown,1228,1872,-1622,-978,1034,15,false);
        Trim(Crown,V(1220,-1630,1034),V(1880,-970,1044),Cream);
        for(const double Sx:{-1.,1.})for(const double Sy:{-1.,1.})
            Horn(Crown,Heart+V(Sx*330.,Sy*330.,1040),Sx,Sy,128,184);
        for(int K=0;Ornate && K<4;++K)
        {
            // Roof beams under the crown, and a tooth between each pair of horns.
            const V Out=Compass(K*Quarter),Along=Compass(K*Quarter+Quarter);
            for(const double S:{-190.,-95.,0.,95.,190.})
                Trim(Crown,Heart+Out*318.+Along*(S-7.)+Lift(990),Heart+Out*354.+Along*(S+7.)+Lift(1004),FMath::Abs(S)<1.?Walnut:Cedar);
            // The slab is paved like the decks below it, for whoever comes in from above.
            const V Inlay=Heart+Lift(1044.7),Middle=Inlay+Out*199.;
            Leaf(Crown,Inlay+Out*288.-Along*288.,Inlay+Out*288.+Along*270.,Inlay+Out*270.+Along*270.,Inlay+Out*270.-Along*288.,Lift(1.),Terra);
            Rhomb(Crown,Middle.X,Middle.Y,52,52,1044.7,Rose);
            Rhomb(Crown,Middle.X,Middle.Y,23,23,1045.4,Teal);
        }
        Lantern(Crown,Heart+Lift(1010-13),3,18);    // it hangs clear of a tall head

        const int Beacon=Make(Part::Glass,{Crown},260);
        Mass(Beacon,Heart+V(-122,-122,1034),Heart+V(122,122,1086),Cobalt);
        Stop(Beacon,Heart+V(-104,-104,1086),Heart+V(104,104,1372));
        const int Cap=Make(Part::Roof,{Beacon},220);
        Mass(Cap,Heart+V(-134,-134,1372),Heart+V(134,134,1396),Cream);
        Stop(Cap,Heart+V(-98,-98,1396),Heart+V(98,98,1456));
        Stop(Cap,Heart+V(-46,-46,1456),Heart+V(46,46,1566));
        Stop(Cap,Heart+V(-7,-7,1566),Heart+V(7,7,1736));
        if(!Ornate)return;

        auto& Glass=Kit.Art(Beacon);
        const V Flame=Kit.At(Heart);
        Trim(Beacon,Heart+V(-128,-128,1078),Heart+V(128,128,1088),Cream);
        // One blown skin in eight gores. It burns hottest along the belly, and eight bars of
        // brass follow its valleys from collar to collar.
        const Tone Deep=Lit(Brass,.52),Bright=Gleam(Brass,.32);
        Tone Ember=Blend(Amber,Madder,.3),Hot=Gleam(Amber,.32);
        Ember.Color.A=.14f;
        Hot.Color.A=.25f;
        auto Blown=[](double T){return 81.+31.*sin(UE_DOUBLE_PI*T);};
        Weave(Glass,9,16,[&](int J,int K){return Heart+Compass(-K*Tau/16.)*(Blown(J/9.)*(K%2?1.:.955))+Lift(1088.+246.*J/9.);},
            [&](int J,int K){return Blend(Ember,Hot,sin(UE_DOUBLE_PI*J/9.)*(K%2?1.:.6));});
        for(int K=0;K<8;++K)
        {
            const double A=K*UE_DOUBLE_PI*.25;
            TArray<FCut,TInlineAllocator<16>> Bar;
            for(int J=0;J<=8;++J)Bar.Add({Heart+Compass(A)*(Blown(J/8.)*.955+2.4)+Lift(1088.+246.*J/8.),3.2,3.6,Lit(Brass,.7+.3*sin(UE_DOUBLE_PI*J/8.))});
            Grown(Glass,Bar,Compass(A-Quarter),4);
        }
        Glass.Hoop(Flame+Lift(1211),112.5,4.6,Brass,24,5,Kit.Turn());
        Thrown(Beacon,Heart,{{1088,94,Deep},{1094,95,Brass},{1100,90,Bright},{1104,80,Deep}},16);
        Thrown(Beacon,Heart,{{1321,78,Deep},{1325,92,Brass},{1332,89,Bright},{1343,73,Brass},{1357,62,Brass},{1373,60,Deep}},16);
        for(const double Sx:{-1.,1.})for(const double Sy:{-1.,1.})
        {
            const V Post=Heart+V(Sx*100.,Sy*100.,0);
            Trim(Beacon,Post+V(-10,-10,1086),Post+V(10,10,1372),Cream);
            Trim(Beacon,Post+V(-13,-13,1340),Post+V(13,13,1372),Cobalt);
        }
        Kit.Kindle(Beacon,Flame+Lift(1206),40);

        Sweep(Cap,Heart,{{1396,130,Cobalt},{1470,72,Teal},{1566,34,Haze}},2,4);
        Coping(Cap,Heart+V(-40,-40,1560),Heart+V(40,40,1580),3,Cream);
        // Two knops on one spire, turned from a single bar.
        Thrown(Cap,Heart,{{1579,31,Deep},{1584,32,Brass},{1592,22,Brass},{1603,11,Deep},{1611,10,Brass},{1621,16,Brass},{1634,20.5,Brass},{1646,17.5,Bright},
            {1656,8.5,Brass},{1661,7,Deep},{1669,11.5,Brass},{1676,12,Bright},{1685,7,Brass},{1696,4.7,Brass}},12);
        Pole(Cap,Heart+Lift(1690),Heart+Lift(1742),4.7,Brass,8);
        // The camel always knows which way the wind is coming from.
        Pole(Cap,Heart+V(0,-62,1740.5),Heart+V(0,66,1740.5),2.6,Brass,6);
        for(const double Y:{-64.,68.})Ball(Cap,Heart+V(0,Y,1740.5),V(5,6,5),Brass,6);
        Beast(Cap,Front(1550),-1308,1742,118,102,72,0,Brass);
        Pennon(Cap,Heart+Lift(1716),240,34,Madder,Saffron);
    }

    // Striped cloth on a light frame, for a stall or a terrace. It falls from High
    // at the back to Low over two posts. Toward points out of the shade, and Foot
    // is under the middle of the front hem. Rear adds the posts a wall would save.
    int Awning(V Foot,V Toward,double Half,double Deep,double Low,double High,bool Rear,const Tone& Dark,const Tone& Light,std::initializer_list<int> Under={})
    {
        const int Id=Make(Part::Timber,Under,130);
        const V Aside(-Toward.Y,Toward.X,0.),Back=Foot-Toward*Deep;
        const double Root=Under.size()?0.:-12.;
        for(const double E:{-1.,1.})
        {
            const V Post=Foot+Aside*(E*(Half-9.))-Toward*9.;
            Mass(Id,Post+V(-5.5,-5.5,Root),Post+V(5.5,5.5,Low-1.),Cedar);
            if(!Rear)continue;
            const V Stay=Back+Aside*(E*(Half-9.))+Toward*9.;
            Mass(Id,Stay+V(-5.5,-5.5,Root),Stay+V(5.5,5.5,High-4.),Cedar);
        }
        const V Slope=Toward*Deep-Lift(High-Low);
        Kit.Block(Id,Back+Lift(High)+Slope*.5,V(Slope.Size()*.5,Half,3),FRotationMatrix::MakeFromXY(Slope,Aside).ToQuat());
        if(!Ornate)return Id;
        auto& Silk=Kit.Ribbon(Id);
        const int Stripes=2*FMath::Max(1,FMath::RoundToInt(Half/36.))+1;
        constexpr int Folds=4;
        auto On=[&](double U,double W){return Back+Lift(High-9.*U*(1.-U))+Slope*U+Aside*((W*2.-1.)*Half);};
        for(int J=0;J<Stripes;++J)
        {
            const Tone& Dye=J%2?Light:Dark;
            Stripe(Silk,Folds,[&](int K,int I){return On(double(K)/Folds,double(J+I)/Stripes);},
                [&](int K,int)
                {
                    const double U=double(K)/Folds;
                    return Sway(Lit(Dye,.72+.28*U),.7*U*(1.-U));
                },20,0,Toward,Dye);
        }
        for(const double U:{0.,1.})Pole(Id,On(U,0.)-Lift(4.),On(U,1.)-Lift(4.),3.2,Walnut,5);
        for(const double W:{0.,1.})
        {
            Pole(Id,On(0.,W)-Lift(4.),On(1.,W)-Lift(4.),2.6,Walnut,4);
            Spun(Id,On(1.,W),{{-7,0,Lit(Brass,.6)},{-4.6,4.5,Lit(Brass,.8)},{.3,6,Brass},{4.9,4.2,Gleam(Brass,.15)},{7,0,Gleam(Brass,.35)}},9);
        }
        return Id;
    }
    // A scrap of awning on brass stays, over a door. Cloth stops nothing.
    void Hood(int Id,const FFace& F,double S,double Z,double Half,const Tone& Dark,const Tone& Light)
    {
        if(!Ornate)return;
        auto& Silk=Kit.Ribbon(Id);
        constexpr double Reach=76.,Fall=38.;
        const int Stripes=2*FMath::Max(1,FMath::RoundToInt(Half/34.))+1;
        constexpr int Folds=3;
        // The cloth sags a little on its way from the wall to the rail.
        auto On=[&](double T,double At){return F(At,Z-Fall*T-7.*T*(1.-T),1.+(Reach-1.)*T);};
        for(int J=0;J<Stripes;++J)
        {
            const double A=S+Half*(2.*J/Stripes-1.),B=S+Half*(2.*(J+1)/Stripes-1.);
            const Tone& Dye=J%2?Light:Dark;
            Stripe(Silk,Folds,[&](int K,int I){return On(double(K)/Folds,I?B:A);},
                [&](int K,int)
                {
                    const double T=double(K)/Folds;
                    return Sway(Lit(Dye,.64+.36*T),.2*T);
                },19,.2,F.Out,Dye);
        }
        for(const double E:{-1.,1.})Pole(Id,F(S+E*(Half-4.),Z-Fall-44.,1),F(S+E*(Half-4.),Z-Fall-2.,Reach-3.),1.8,Brass,4);
        Pole(Id,F(S-Half,Z-Fall-1.,Reach),F(S+Half,Z-Fall-1.,Reach),2.2,Walnut,4);
    }
    // Cloth hung from a line to dry. The hem moves most.
    void Hang(int Id,V A,V B,double Drop,const Tone& Dye,const Tone& Hem)
    {
        if(!Ornate)return;
        auto& Silk=Kit.Ribbon(Id);
        const V Side=((B-A)^Lift(1.)).GetSafeNormal();
        auto On=[&](double T,double Z){return FMath::Lerp(A,B,T)-Lift(Z)+Side*(5.*sin(T*17.)*Z/Drop);};
        constexpr int Folds=15;
        // It was dipped from below, so the dye is deepest over the hem.
        for(const bool Low:{false,true})
        {
            auto Down=[&](int J){return Low?.85+.15*J:.85*J/3.;};
            Weave(Silk,Low?1:3,Folds,[&](int J,int K){return On(double(K)/Folds,Drop*Down(J));},
                [&](int J,int){return Sway(Low?Hem:Blend(Blend(Dye,Cream,.36),Dye,1.3*Down(J)),.8*Down(J));},Side);
        }
        Pole(Id,A+(A-B)*.06+Lift(1.),B+(B-A)*.06+Lift(1.),1.6,Walnut,3);
    }

    int SouthStreet[5]={},SouthYard[5]={},Party[2]={},SouthDeck[4]={},SouthRail[3]={};

    // Dye works, a blue alley and a bath house, all under one long terrace.
    void SouthWing()
    {
        constexpr double Cut[]={-800.,-370.,60.,390.,820.,1250.};
        auto Street=[&](int K,const FCoat& Room,std::initializer_list<FHole> Holes,double Sill,double Head)
        {
            SouthStreet[K]=Make(Part::Masonry);
            Wall(SouthStreet[K],V(Cut[K],-1600,Sunk),V(Cut[K+1],-1560,Bed),Stone,Room,Holes,Sill,Head);
        };
        auto Yard=[&](int K,const FCoat& Room,std::initializer_list<FHole> Holes,double Sill,double Head)
        {
            SouthYard[K]=Make(Part::Masonry);
            Wall(SouthYard[K],V(Cut[K],-1040,Sunk),V(Cut[K+1],-1000,Bed),Room,Stone,Holes,Sill,Head);
        };
        Street(0,Lime,{},0,0);
        Street(1,Lime,{},0,0);
        Street(2,Azure,{{225,110}},-1000,270);
        Street(3,Mist,{},0,0);
        Street(4,Mist,{{1035,45}},120,232);
        Yard(0,Lime,{},0,0);
        Yard(1,Lime,{{-155,110}},-1000,270);
        Yard(2,Azure,{{225,110}},-1000,270);
        Yard(3,Mist,{{605,45}},120,232);
        Yard(4,Mist,{},0,0);
        for(int K=0;K<2;++K)
        {
            Party[K]=Make(Part::Masonry);
            Wall(Party[K],V(K?350:60,-1560,Sunk),V(K?390:100,-1040,Bed),K?Azure:Lime,K?Mist:Azure,{{-1300,110}},-1000,270);
        }

        SouthDeck[0]=Make(Part::Floor,{SouthStreet[0],SouthStreet[1],SouthYard[0],SouthYard[1]});
        SouthDeck[1]=Make(Part::Floor,{SouthStreet[1],SouthStreet[2],SouthYard[1],SouthYard[2],Party[0]});
        SouthDeck[2]=Make(Part::Floor,{SouthStreet[2],SouthStreet[3],SouthYard[2],SouthYard[3],Party[1]});
        SouthDeck[3]=Make(Part::Floor,{SouthStreet[3],SouthStreet[4],SouthYard[3],SouthYard[4]});
        constexpr double Slab[]={-800.,-290.,220.,735.,1250.},Rampart[]={-800.,-120.,560.,1250.};
        constexpr double Rail[][2]={{-420.,-120.},{120.,420.},{560.,900.}};
        for(int K=0;K<4;++K)Deck(SouthDeck[K],Slab[K],Slab[K+1],-1600,-1000,One,12,false);
        for(int K=0;K<3;++K)
        {
            const int Shield=Make(Part::Masonry,{SouthDeck[K],SouthDeck[K+1]});
            Parapet(Shield,V(Rampart[K],-1600,One),V(Rampart[K+1],-1570,One+96),Stone,Lime,K==1?3:1);
            // The gaps between these rails are for leaving in a hurry.
            SouthRail[K]=Make(Part::Masonry,{SouthDeck[K],SouthDeck[K+1]});
            Parapet(SouthRail[K],V(Rail[K][0],-1020,One),V(Rail[K][1],-1000,One+92),Lime,Lime);
            Drape(SouthRail[K],North(-1000),(Rail[K][0]+Rail[K][1])*.5,One+89,58,82,K==1?Cobalt:Madder,K==1?Cream:Saffron);
        }

        const FFace Road=South(-1600),Court=North(-1000);
        for(int K=0;K<3;++K)Lattice(SouthStreet[0],Road,-721.+K*136.,122,236,35,K==1?Teal:Cobalt);
        for(int K=0;K<3;++K)Niche(SouthStreet[1],Road,-275.+K*120.,104,232,33,K==1?Night:Teal);
        Hood(SouthStreet[2],Road,225,314,128,Madder,Cream);
        for(const double X:{87.,363.})Sconce(SouthStreet[2],Road,X,226,13);
        Mirage(SouthStreet[3],Road,605,102,290,130,false);
        for(const double X:{905.,1165.})Lattice(SouthStreet[4],Road,X,122,236,35,Cobalt);
        for(const double X:{-690.,-480.})Niche(SouthYard[0],Court,X,104,232,33,Cobalt);
        Worn(SouthYard[0],Court,-585,150,34,20);
        Hood(SouthYard[1],Court,-155,314,128,Saffron,Cream);
        Hood(SouthYard[2],Court,225,314,128,Cobalt,Cream);
        for(const double X:{-318.,24.})Sconce(SouthYard[1],Court,X,226,13);
        Lattice(SouthYard[4],Court,1140,122,236,40,Teal);

        // The dye works. Three vats let into one stone bench, and the week's cloth
        // hung over the colour it came out of.
        const int Vats=Make(Part::Masonry,{},150);
        Mass(Vats,V(-430,-1540,-10),V(-60,-1440,58),Sand);
        Trim(Vats,V(-434,-1544,52),V(-56,-1436,62),Bleach);
        for(int K=0;K<3;++K)
        {
            const Tone& Dye=K==0?Saffron:K==1?Madder:Cobalt;
            const V Vat(-368.+K*123.,-1490,0);
            Spun(Vats,Vat,{{60,49,Lit(Cream,.6)},{65,48.5,Cream},{67.4,46.5,Cream},{67.6,42,Cream},{65,39.5,Lit(Cream,.7)},{60,38.5,Lit(Brick,.6)}},28);
            Spun(Vats,Vat,{{63.6,39.6,Lit(Dye,.46)},{64.4,31,Lit(Dye,.8)},{64.4,13,Dye},{64.8,0,Gleam(Dye,.24)}},28);
            Gem(Vats,North(-1440),Vat.X,24,30,17,.8,Dye);
            Hang(SouthDeck[K?1:0],Vat+V(-44,0,316),Vat+V(44,0,316),204,Dye,Cream);
        }
        const int Shelf=Counter(V(-640,-1065,0),120,24,84,Walnut,Saffron);
        for(int K=0;K<4;++K)Sack(Shelf,V(-726.+K*57.,-1065,86),19,26,K==0?Saffron:K==1?Cobalt:K==2?Madder:Teal);
        Lantern(SouthDeck[0],V(-560,-1230,Bed-13),4,15);
        Lantern(SouthDeck[1],V(-110,-1230,Bed-13),4,15);

        // The alley. Pots on the walls take no room from anyone who has to run. Each stands
        // on a small shelf of its own.
        for(int K=0;Ornate && K<12;++K)
        {
            const int East=K/6;
            const FFace F=East?Behind(350):Front(100);
            const double S=(K%6<3?-1530.:-1152.)+(K%3)*41.,Z=138.+38.*((2*K+East)%3);
            const V Pot=F(S,Z,13);
            const Tone& Clay=K%3==0?Madder:K%3==1?Saffron:Cream;
            Rib(Party[East],F,S-8.,S+8.,Z-3.,Z,21,Cedar);
            Potted(Party[East],Pot,Clay,K%3==0?Cream:K%3==1?Cobalt:Madder);
            Bush(Party[East],Pot+Lift(17),26,true);
        }
        Lantern(SouthDeck[2],V(248,-1130,Bed-13),4,15,0x54b8ff);
        Lantern(SouthDeck[2],V(248,-1470,Bed-13),4,15);

        // The bath house. Steam has bleached the blue out of its walls.
        const int Basin=Make(Part::Masonry,{},180);
        Stop(Basin,V(700,-1190,-10),V(1060,-1042,47));
        for(const double Y:{-1190.,-1056.})Trim(Basin,V(700,Y,-10),V(1060,Y+14.,51),Cream);
        for(const double X:{700.,1046.})Trim(Basin,V(X,-1176,-10),V(X+14.,-1056,51),Cream);
        Pond(Basin,712,1048,-1178,-1054,45);
        Frieze(Basin,South(-1190),702,1058,8,42);
        for(int K=0;K<4;++K)Rhomb(Basin,756.+K*83.,-1116,30,38,45.6,K%2?Haze:Teal);
        Niche(SouthYard[4],South(-1040),890,104,232,42,Teal);
        Spout(SouthYard[4],South(-1040),890,90,28,9,43);
        const int Bench=Make(Part::Masonry,{},150);
        Mass(Bench,V(450,-1558,-10),V(780,-1500,38),Haze);
        Trim(Bench,V(446,-1558,36),V(784,-1496,44),Cream);
        Frieze(Bench,North(-1500),452,778,6,30);
        for(int K=0;K<3;++K)Folded(Bench,V(478.+4.*K,-1548,44.+7.*K),V(520.-3.*K,-1510,51.+7.*K),K==1?Teal:Cream,false);
        for(int K=0;K<2;++K)Jar(Bench,V(690.+K*44.,-1530,44),32.+9.*K,12,Cobalt,Brass);
        for(const double X:{560.,720.})Niche(SouthStreet[3],North(-1560),X,104,232,34,Cobalt);
        Lantern(SouthDeck[2],V(640,-1236,Bed-13),4,16,0x4fe3d0);
        Lantern(SouthDeck[3],V(1040,-1236,Bed-13),4,16,0x4fe3d0);

        // A shaded corner of the terrace, between the two flights.
        Awning(V(225,-1318,One),V(0,1,0),188,244,246,302,true,Madder,Cream,{SouthDeck[1],SouthDeck[2]});
        const int Divan=Counter(V(225,-1535,One),150,29,40,Cobalt,Saffron,{SouthDeck[1],SouthDeck[2]});
        for(int K=0;K<4;++K)Cushion(Divan,V(117.+K*72.,-1537,One+47),29,24,9,K%2?Saffron:Madder);
        const int Tea=Counter(V(225,-1424,One),42,32,34,Madder,Cream,{SouthDeck[1],SouthDeck[2]});
        Tray(Tea,V(225,-1424,One+34),27,Brass);
        Jar(Tea,V(222,-1428,One+36),20,8,Brass,Brass);
        for(int K=0;K<4;++K)Cup(Tea,V(225,-1424,One+36)+Compass(K*Quarter+.6)*18.,Teal);
        Planter(V(5,-1532,One),25,25,58,Teal,{SouthDeck[1]});
        Planter(V(445,-1532,One),25,25,58,Teal,{SouthDeck[2]});
    }

    // The house zigzag, right round a square pier.
    void Girdle(int Id,V Foot,double Half,double Z,double High,double Swing,const Tone& Paint)
    {
        for(const bool Back:{false,true})
        {
            const double E=Back?Half:-Half;
            Shimmer(Id,Back?Front(Foot.X+E):Behind(Foot.X+E),Foot.Y-Half,Foot.Y+Half,Foot.Z+Z,High,Swing,.6,Paint,Half*.5);
            Shimmer(Id,Back?North(Foot.Y+E):South(Foot.Y+E),Foot.X-Half,Foot.X+Half,Foot.Z+Z,High,Swing,.6,Paint,Half*.5);
        }
    }

    int KeepWest[4]={},KeepSouth[2]={},KeepEast[5]={},KeepMid[2]={},HallNorth[2]={},BlockNorth[2]={},Column[2]={};
    int HallDeck[2]={},StairDeck[3]={},PatioDeck[2]={};

    // The great hall, with the stair hall south of it and the counting room north.
    void Keep()
    {
        auto West=[&](int K,double Y0,double Y1,const FCoat& Room,std::initializer_list<FHole> Holes,double Sill,double Head)
        {
            KeepWest[K]=Make(Part::Masonry,{},300);
            Wall(KeepWest[K],V(-1900,Y0,Sunk),V(-1860,Y1,Bed),Stone,Room,Holes,Sill,Head);
        };
        auto East=[&](int K,double Y0,double Y1,const FCoat& Room,const FCoat& Court,std::initializer_list<FHole> Holes,double Head,double Rise)
        {
            KeepEast[K]=Make(Part::Masonry,{},300);
            Wall(KeepEast[K],V(-840,Y0,Sunk),V(-800,Y1,Bed),Room,Court,Holes,-1000,Head,Rise);
        };
        West(0,-1600,-1000,Lime,{{-1180,110}},-1000,270);
        West(1,-1000,-500,Lime,{},0,0);
        West(2,-500,0,Lime,{},0,0);
        West(3,0,620,Azure,{{310,45}},120,232);
        East(0,-1560,-1000,Lime,Lime,{{-1180,110}},270,0);
        East(1,-1000,-680,Lime,Stone,{},0,0);
        East(2,-680,-320,Lime,Stone,{{-500,110}},304,104);
        East(3,-320,0,Lime,Stone,{},0,0);
        East(4,0,620,Azure,Stone,{{310,110}},270,0);
        for(int K=0;K<2;++K)
        {
            const double X0=K?-1330.:-1860.;
            KeepSouth[K]=Make(Part::Masonry,{},300);
            Wall(KeepSouth[K],V(X0,-1600,Sunk),V(K?-800.:-1330.,-1560,Bed),Stone,Lime);
            BlockNorth[K]=Make(Part::Masonry);
            Wall(BlockNorth[K],V(X0,580,Sunk),V(K?-840.:-1330.,620,Bed),Azure,Stone);
            KeepMid[K]=Make(Part::Masonry);
            HallNorth[K]=Make(Part::Masonry);

            const V Foot(-1350,K?-260.:-740.,0);
            Column[K]=Make(Part::Masonry,{},320);
            Pile(Column[K],Foot+V(-29,-29,Sunk),Foot+V(29,29,Bed),Azure,4,Cream);
            Trim(Column[K],Foot+V(-35,-35,-12),Foot+V(35,35,22),Cream);
            Trim(Column[K],Foot+V(-34,-34,286),Foot+V(34,34,300),Saffron);
            Trim(Column[K],Foot+V(-41,-41,300),Foot+V(41,41,Bed),Cream);
            Girdle(Column[K],Foot,28.4,64,9,20,Cream);
            Girdle(Column[K],Foot,28,238,9,20,Teal);
        }
        Wall(KeepMid[0],V(-1860,-1040,Sunk),V(-1350,-1000,Bed),Lime,Lime);
        Wall(KeepMid[1],V(-1350,-1040,Sunk),V(-840,-1000,Bed),Lime,Lime,{{-1010,110}},-1000,270);
        Wall(HallNorth[0],V(-1860,-40,Sunk),V(-1350,0,Bed),Lime,Azure);
        Wall(HallNorth[1],V(-1350,-40,Sunk),V(-840,0,Bed),Lime,Azure,{{-1095,110}},-1000,270);

        HallDeck[0]=Make(Part::Floor,{KeepWest[1],KeepWest[2],KeepMid[0],HallNorth[0],Column[0],Column[1]});
        HallDeck[1]=Make(Part::Floor,{KeepEast[1],KeepEast[2],KeepEast[3],KeepMid[1],HallNorth[1],Column[0],Column[1]});
        Deck(HallDeck[0],-1900,-1350,-1000,0,One,2,true);
        Deck(HallDeck[1],-1350,-800,-1000,0,One,1,true);
        PatioDeck[0]=Make(Part::Floor,{KeepWest[3],HallNorth[0],BlockNorth[0]});
        PatioDeck[1]=Make(Part::Floor,{KeepEast[4],HallNorth[1],BlockNorth[1]});
        Deck(PatioDeck[0],-1900,-1350,0,620,One,6,false);
        Deck(PatioDeck[1],-1350,-800,0,620,One,5,false);

        // The stair comes up through a well. One strut takes the long side of it.
        const int Strut=Make(Part::Timber,{},200);
        Mass(Strut,V(-1354,-1326,Sunk),V(-1326,-1298,Bed),Cobalt);
        Trim(Strut,V(-1359,-1328,-12),V(-1321,-1293,18),Cream);
        Trim(Strut,V(-1364,-1328,310),V(-1316,-1288,Bed),Cedar);
        StairDeck[0]=Make(Part::Floor,{KeepWest[0],KeepSouth[0],KeepMid[0]});
        StairDeck[1]=Make(Part::Floor,{KeepEast[0],KeepSouth[1],KeepMid[1]});
        StairDeck[2]=Make(Part::Floor,{KeepMid[0],KeepMid[1],Strut});
        Deck(StairDeck[0],-1900,-1560,-1600,-1000,One,10,true);
        Deck(StairDeck[1],-1120,-800,-1600,-1000,One,8,true);
        Deck(StairDeck[2],-1560,-1120,-1328,-1000,One,8,true);
        Mass(StairDeck[0],V(-1560,-1600,Bed),V(-1120,-1560,One),Brick);
        Frieze(StairDeck[0],South(-1600),-1560,-1120,Bed,One);
        const int Brink=Make(Part::Masonry,{StairDeck[2]}),Verge=Make(Part::Masonry,{StairDeck[1]});
        Parapet(Brink,V(-1560,-1328,One),V(-1120,-1314,One+92),Lime,Lime);
        Parapet(Verge,V(-1120,-1560,One),V(-1106,-1328,One+92),Lime,Lime);
        Flight(V(-1000,-1443,0),UE_DOUBLE_PI,true,false,Sunk);

        const FFace Dune=Behind(-1900),Court=Front(-800),Road=South(-1600),Camp=North(620);
        Hood(KeepWest[0],Dune,-1180,314,128,Madder,Cream);
        Lattice(KeepWest[0],Dune,-1430,122,236,40,Teal);
        Mirage(KeepWest[1],Dune,-750,102,292,124,true);
        for(const double Y:{-400.,-260.})Lattice(KeepWest[2],Dune,Y,122,236,36,Cobalt);
        for(const double Y:{130.,490.})Niche(KeepWest[3],Dune,Y,104,232,33,Teal);
        Worn(KeepWest[3],Dune,212,112,24,14);
        Mirage(KeepSouth[0],Road,-1580,102,292,128,false);
        for(int K=0;K<3;++K)Lattice(KeepSouth[1],Road,-1200.+K*138.,122,236,36,K==1?Teal:Cobalt);
        for(int K=0;K<3;++K)Niche(BlockNorth[0],Camp,-1710.+K*122.,104,232,33,K==1?Night:Teal);
        Lattice(BlockNorth[1],Camp,-1205,122,236,40,Cobalt);
        Niche(KeepEast[1],Court,-830,96,236,40,Cobalt);
        Niche(KeepEast[3],Court,-170,96,236,40,Cobalt);
        for(const double Y:{-656.,-344.})Sconce(KeepEast[2],Court,Y,236,15);
        Hood(KeepEast[4],Court,310,314,128,Cobalt,Cream);
        for(const double Y:{104.,516.})Niche(KeepEast[4],Court,Y,104,232,33,Y>300.?Teal:Night);

        // The hall. A long table, a carpet still on its loom, and bales to duck behind.
        Mirage(KeepWest[1],Front(-1860),-770,112,290,112,false);
        Mirage(KeepWest[2],Front(-1860),-230,112,290,112,true);
        for(const double Y:{-840.,-160.})Niche(KeepEast[Y>-500.?3:1],Behind(-840),Y,96,232,38,Teal);
        const int Feast=Counter(V(-1590,-230,0),150,40,74,Madder,Saffron);
        for(const double Y:{-313.,-147.})
        {
            Mass(Feast,V(-1732,Y-16.,-10),V(-1448,Y+16.,42),Walnut);
            for(int K=0;K<4;++K)Cushion(Feast,V(-1698.+K*72.,Y,43),24,14,5,K%2?Cobalt:Saffron);
        }
        for(int K=0;K<5;++K)
        {
            const V Place(-1706.+K*58.,-230.+13.*(K%2?1.:-1.),74);
            Tray(Feast,Place,17,K%2?Brass:Teal);
            if(K%2)Jar(Feast,Place+Lift(1.6),26,9,Cobalt,Cream);
            else for(int J=0;J<4;++J)Orange(Feast,Place+Compass(J*Tau/3.)*(J<3?6.5:0.)+Lift(J<3?6.5:14.6),6,K?Saffron:Madder,2.3*J+K);
        }
        const int Loom=Make(Part::Timber,{},120);
        Stop(Loom,V(-1640,-990,-10),V(-1440,-958,204));
        for(const double X:{-1640.,-1454.})Trim(Loom,V(X,-990,-10),V(X+14.,-958,204),Walnut);
        Trim(Loom,V(-1627,-976,26),V(-1453,-970,190),Bleach);
        for(const double Z:{26.,190.})Pole(Loom,V(-1646,-973,Z),V(-1434,-973,Z),7,Cedar,12);
        for(int K=0;K<13;++K)Rib(Loom,North(-970),-1621.6+K*13.6,-1619.8+K*13.6,34,184,.8,Cream);
        Drape(Loom,North(-970),-1540,124,82,86,Madder,Saffron);
        Pole(Loom,V(-1630,-964,128),V(-1450,-964,128),2.4,Brass,8);
        Bales(V(-1225,-893,0),false,72);
        Lantern(HallDeck[0],V(-1560,-560,Bed-13),4,18);
        Lantern(HallDeck[1],V(-1130,-640,Bed-13),4,18);
        Lantern(HallDeck[1],V(-1010,-250,Bed-13),4,15);

        // Water for whoever has just come up the west road.
        const int Cool=Counter(V(-1560,-1063,0),132,22,58,Cobalt,Cream);
        for(int K=0;K<5;++K)Jar(Cool,V(-1668.+K*54.,-1063,58),40.+8.*(K%2),18,K%2?Terra:Rose,K%2?Cream:Cobalt);
        Lantern(StairDeck[2],V(-1310,-1130,Bed-13),4,15);
        Lantern(StairDeck[0],V(-1735,-1290,Bed-13),4,15,0x54b8ff);

        // The counting room, where every caravan is written down.
        const int Desk=Counter(V(-1570,330,0),36,96,76,Cobalt,Saffron);
        if(Ornate)
        {
            // The great book lies open. Both pages swell up and run down into the spine.
            static constexpr double Page[][2]={{0.,0.},{.8,2.4},{14.,3.2},{32.,3.8},{45.,3.4},{50.,2.1},{52.,.6}};
            Weave(Kit.Art(Desk),3,12,[&](int J,int K)
                {
                    const auto& Spot=Page[K<6?K:12-K];
                    return V(J<2?-1588.:-1552.,K<6?276.+Spot[0]:378.-.96*Spot[0],76.+(J%3?Spot[1]:0.));
                },
                [&](int J,int K){return Lit(K<7?Cream:Bleach,K==6?.5:J%3?1.:.72);},Lift(1.));
        }
        for(int K=0;K<3;++K)
            Spun(Desk,V(-1572,258.-3.*K,76.+4.*K),{{0,8.2-K,Lit(Brass,.55)},{.9,9.-K,Brass},{3.2,9.-K,Brass},{4,8.1-K,Gleam(Brass,.35)},{4,0,Brass}},20);
        Jar(Desk,V(-1566,400,76),17,7,Teal,Brass);
        const int Ledger=Counter(V(-1180,554,0),150,24,88,Walnut,Brass);
        for(int K=0;K<6;++K)
        {
            if(K%2)Jar(Ledger,V(-1304.+K*50.,554,88),36,13,K==3?Madder:Cobalt,Cream);
            else for(int J=0;J<3;++J)Scroll(Ledger,V(-1315.+K*50.+9.*J,555,J==1?101.6:94.),15,6,J==1?Rose:Bleach);
        }
        Bales(V(-1700,86,0),false,80);
        Drape(HallNorth[0],North(0),-1490,262,66,150,Madder,Cream);
        Lantern(PatioDeck[0],V(-1500,410,Bed-13),4,15);
        Lantern(PatioDeck[1],V(-1010,410,Bed-13),4,15,0x54b8ff);
    }

    // The head of a blue wall: beam ends, studs and a line of heat under them. A
    // pale course runs along its foot, unless there is a door to walk through.
    void Belt(int Id,const FFace& F,double S0,double S1,bool Door=false)
    {
        Cornice(Id,F,S0,S1,Loft);
        Shimmer(Id,F,S0+6.,S1-6.,Door?642:626,6,Door?8:13,1.6,Cream,40);
        if(!Door)Rib(Id,F,S0,S1,One,One+11.,3,Cream);
    }

    int UpWest[3]={},UpSouth[2]={},UpEast[3]={},UpMid=0,UpNorth[2]={};

    // Blue over sand. One long room at the level of the terraces, with a garden
    // on the roof of the counting room beside it.
    void Upper()
    {
        UpWest[0]=Make(Part::Masonry,{StairDeck[0],KeepWest[0]});
        Wall(UpWest[0],V(-1900,-1600,One),V(-1860,-1000,Loft),Azure,Lime);
        UpWest[1]=Make(Part::Masonry,{HallDeck[0],KeepWest[1]});
        Wall(UpWest[1],V(-1900,-1000,One),V(-1860,-500,Loft),Azure,Lime,{{-750,64}},456,606);
        UpWest[2]=Make(Part::Masonry,{HallDeck[0],KeepWest[2]});
        Wall(UpWest[2],V(-1900,-500,One),V(-1860,0,Loft),Azure,Lime);
        UpSouth[0]=Make(Part::Masonry,{StairDeck[0],KeepSouth[0]});
        Wall(UpSouth[0],V(-1860,-1600,One),V(-1330,-1560,Loft),Azure,Lime);
        UpSouth[1]=Make(Part::Masonry,{StairDeck[0],StairDeck[1],KeepSouth[1]});
        Wall(UpSouth[1],V(-1330,-1600,One),V(-800,-1560,Loft),Azure,Lime,{{-960,64}},456,606);
        UpEast[0]=Make(Part::Masonry,{StairDeck[1],KeepEast[0]});
        Wall(UpEast[0],V(-840,-1560,One),V(-800,-1000,Loft),Lime,Azure,{{-1180,90}},-1000,626);
        UpEast[1]=Make(Part::Masonry,{HallDeck[1],KeepEast[1],KeepEast[2]});
        Wall(UpEast[1],V(-840,-1000,One),V(-800,-500,Loft),Lime,Azure,{{-750,88}},456,606);
        UpEast[2]=Make(Part::Masonry,{HallDeck[1],KeepEast[2],KeepEast[3]});
        Wall(UpEast[2],V(-840,-500,One),V(-800,0,Loft),Lime,Azure,{{-250,88}},456,606);
        UpMid=Make(Part::Masonry,{StairDeck[0],StairDeck[1],StairDeck[2],HallDeck[0],HallDeck[1],KeepMid[0],KeepMid[1]},340);
        Wall(UpMid,V(-1860,-1040,One),V(-840,-1000,Loft),Lime,Lime,{{-1600,110},{-1100,110}},-1000,626);
        UpNorth[0]=Make(Part::Masonry,{HallDeck[0],HallNorth[0]});
        Wall(UpNorth[0],V(-1860,-40,One),V(-1350,0,Loft),Lime,Azure);
        UpNorth[1]=Make(Part::Masonry,{HallDeck[1],HallNorth[1]});
        Wall(UpNorth[1],V(-1350,-40,One),V(-840,0,Loft),Lime,Azure,{{-930,80}},-1000,626);

        const FFace Dune=Behind(-1900),Court=Front(-800),Road=South(-1600),Garden=North(0);
        Belt(UpWest[0],Dune,-1600,-1000);
        Belt(UpWest[1],Dune,-1000,-500);
        Belt(UpWest[2],Dune,-500,0);
        Belt(UpSouth[0],Road,-1860,-1330);
        Belt(UpSouth[1],Road,-1330,-800);
        Belt(UpEast[0],Court,-1300,-1000,true);
        Belt(UpEast[1],Court,-1000,-500);
        Belt(UpEast[2],Court,-500,0);
        Belt(UpNorth[1],Garden,-1050,-840,true);
        for(int K=0;K<3;++K)Niche(UpWest[0],Dune,-1420.+K*124.,424,560,36,K==1?Madder:Saffron);
        for(const double Y:{-908.,-592.})Lattice(UpWest[1],Dune,Y,466,576,36,Saffron);
        for(const double Y:{-400.,-270.})Niche(UpWest[2],Dune,Y,424,560,36,Y<-300.?Saffron:Teal);
        for(int K=0;K<3;++K)Lattice(UpSouth[0],Road,-1738.+K*146.,466,576,40,K==1?Madder:Saffron);
        for(const double X:{-1210.,-868.})Niche(UpSouth[1],Road,X,424,560,34,X<-1000.?Saffron:Teal);
        Clasp(UpSouth[1],-800,-1600,1,-1,One,Loft,Lime,60);
        Hood(UpEast[0],Court,-1180,682,112,Saffron,Cream);
        for(const double Y:{-910.,-590.})Lattice(UpEast[1],Court,Y,466,576,34,Saffron);
        for(const double Y:{-410.,-90.})Lattice(UpEast[2],Court,Y,466,576,34,Saffron);
        Hood(UpNorth[1],Garden,-930,682,102,Madder,Cream);

        // The long room. Seats round two walls, books on a third.
        Carpet(HallDeck[0],V(-1590,-330,One),175,150,Madder,Saffron);
        Carpet(HallDeck[1],V(-930,-430,One),66,250,Cobalt,Cream);
        const int Divan=Counter(V(-1826,-330,One),32,212,40,Cobalt,Saffron,{HallDeck[0]});
        for(int K=0;K<5;++K)Cushion(Divan,V(-1838,-496.+K*83.,One+50),17,35,17,K%2?Saffron:Madder);
        const int Sofa=Counter(V(-1560,-74,One),206,32,40,Madder,Saffron,{HallDeck[0]});
        for(int K=0;K<5;++K)Cushion(Sofa,V(-1726.+K*83.,-62,One+50),35,17,17,K%2?Cream:Cobalt);
        const int Low=Counter(V(-1600,-330,One),70,46,34,Plum,Brass,{HallDeck[0]});
        Tray(Low,V(-1600,-330,One+34),36,Brass);
        Jar(Low,V(-1606,-324,One+36),27,10,Brass,Brass);
        for(int K=0;K<5;++K)Cup(Low,V(-1600,-330,One+36)+Compass(K*Tau/5.)*25.,K%2?Teal:Madder);
        const int Case=Make(Part::Timber,{HallDeck[0],HallDeck[1]},110);
        Mass(Case,V(-1450,-1000,One),V(-1250,-974,564),Walnut);
        for(int K=0;Ornate && K<4;++K)
        {
            const double Z=374.+K*46.;
            Plate(Case,North(-974),-1443,-1257,Z,Z+39.,.5,Soot);
            double S=-1440.;
            for(int J=0;S<-1272.;++J)
            {
                const double Thick=Kiln.FRandRange(8.f,15.f),Tall=Kiln.FRandRange(24.f,35.f);
                if((J+K)%6!=4)Volume(Case,North(-974),S,S+Thick-1.,Z,Z+Tall,6,Fired(J%4==0?Madder:J%4==1?Cobalt:J%4==2?Saffron:Cream));
                S+=Thick;
            }
        }
        Drape(UpNorth[0],South(-40),-1560,646,110,150,Cobalt,Saffron);
        Lattice(UpMid,North(-1000),-912,470,580,34,Teal);

        // The head of the inner stair keeps a long press of linen.
        const int Press=Counter(V(-1832,-1300,One),26,116,88,Walnut,Saffron,{StairDeck[0]});
        for(int K=0;K<4;++K)for(int J=0;J<2+K%2;++J)
            Folded(Press,V(-1850,-1402.+K*54.,One+88+J*8.),V(-1814+J*2.,-1360.+K*54.-J*3.,One+96+J*8.),(K+J)%3==0?Cream:(K+J)%3==1?Teal:Rose,true);

        // The garden. Its west end lies in the shadow of the high landing.
        const int Dusk=Make(Part::Masonry,{PatioDeck[0]}),Hedge=Make(Part::Masonry,{PatioDeck[0],PatioDeck[1]}),Dawn=Make(Part::Masonry,{PatioDeck[1]});
        Parapet(Dusk,V(-1900,0,One),V(-1870,620,One+96),Stone,Lime);
        Parapet(Hedge,V(-1870,590,One),V(-1060,620,One+96),Lime,Stone,2);
        Parapet(Dawn,V(-820,0,One),V(-800,560,One+92),Lime,Lime);
        for(const double Y:{150.,410.})Drape(Dawn,Court,Y,One+89,54,82,Y<300.?Saffron:Madder,Y<300.?Plum:Cream);
        Planter(V(-1560,548,One),190,30,66,Cobalt,{PatioDeck[0]});
        Planter(V(-1170,548,One),66,30,62,Cobalt,{PatioDeck[1]});
        const int Seat=Counter(V(-1560,472,One),130,24,42,Madder,Cream,{PatioDeck[0]});
        for(int K=0;K<3;++K)Cushion(Seat,V(-1644.+K*84.,472,One+46),30,18,6,K==1?Saffron:Teal);
    }

    int RoofHall[2]={},RoofStair[2]={},Veranda[2]={},Loggia=0;

    // The top deck. A rifle on the veranda rules the court below it. There are two
    // ways up to take it back, one from the terrace and one from the garden.
    void Roof()
    {
        RoofHall[0]=Make(Part::Floor,{UpWest[1],UpWest[2],UpMid,UpNorth[0]});
        RoofHall[1]=Make(Part::Floor,{UpEast[1],UpEast[2],UpMid,UpNorth[1]});
        RoofStair[0]=Make(Part::Floor,{UpWest[0],UpSouth[0],UpMid});
        RoofStair[1]=Make(Part::Floor,{UpEast[0],UpSouth[1],UpMid});
        for(int K=0;K<2;++K)
        {
            const double X0=K?-1350.:-1900.,X1=K?-800.:-1350.;
            Deck(RoofHall[K],X0,X1,-1000,0,Two,K?4:6,false);
            Deck(RoofStair[K],X0,X1,-1600,-1000,Two,K?9:10,false);
        }
        Lantern(RoofHall[0],V(-1560,-560,Loft-13),6,18);
        Lantern(RoofHall[1],V(-1090,-620,Loft-13),6,18);
        Lantern(RoofStair[0],V(-1720,-1130,Loft-13),6,15);
        Lantern(RoofStair[1],V(-960,-1270,Loft-13),6,15,0x54b8ff);

        // Four posts, two storeys tall, stand in the court and carry the veranda.
        int Stilt[4]={};
        constexpr double Row[]={-960.,-700.,-300.,-40.};
        for(int K=0;K<4;++K)
        {
            const V Foot(-600,Row[K],0);
            Stilt[K]=Make(Part::Masonry,{},320);
            Pile(Stilt[K],Foot+V(-20,-20,Sunk),Foot+V(20,20,Loft),Azure,2,Cream);
            Trim(Stilt[K],Foot+V(-26,-26,-12),Foot+V(26,26,44),Cream);
            Trim(Stilt[K],Foot+V(-24,-24,332),Foot+V(24,24,362),Cream);
            for(int J=0;J<2;++J)Trim(Stilt[K],Foot+V(-14,-28.-J*12.,642.+J*18.),Foot+V(14,28.+J*12.,661.+J*17.),J?Cedar:Walnut);
            Girdle(Stilt[K],Foot,20,118,8,16,Cream);
            Girdle(Stilt[K],Foot,19.6,432,8,16,Saffron);
            Girdle(Stilt[K],Foot,19.4,560,8,16,Cream);
        }
        Loggia=Make(Part::Masonry,{RoofHall[1],UpEast[1],UpEast[2]},320);
        Wall(Loggia,V(-830,-1000,Two),V(-800,0,1024),Lime,Pale,{{-730,110},{-270,110}},-1000,952);
        Stop(Loggia,V(-830,-572,1024),V(-800,-428,1100));
        const FFace Court=Front(-800);
        for(int J=0;J<2;++J)
        {
            const double Half=72.-32.*J,Z=1024.+40.*J;
            Trim(Loggia,V(-830,-500.-Half,Z),V(-800,-500.+Half,Z+40.),Cobalt);
            Trim(Loggia,V(-834,-504.-Half,Z+34.),V(-796,-496.+Half,Z+42.),Cream);
        }
        Jewel(Loggia,Court,-500,1062,21,19,11,Brass);
        Finial(Loggia,V(-815,-500,1105.5),13,40);
        Cornice(Loggia,Court,-1000,0,1024);
        Niche(Loggia,Court,-500,772,922,54,Cobalt);
        for(const double Y:{-915.,-85.})Niche(Loggia,Court,Y,772,922,32,Teal);
        for(int K=0;K<2;++K)
        {
            const double Y0=K?-500.:-1000.,Mid=Y0+250.;
            Veranda[K]=Make(Part::Floor,{Stilt[2*K],Stilt[2*K+1],UpEast[K+1]});
            Deck(Veranda[K],-800,-560,Y0,Y0+500.,Two,K?5:9,false);
            Trim(Veranda[K],V(-613,Y0,678),V(-587,Y0+500.,Loft),Cedar);
            Lantern(Veranda[K],V(-690,Mid,Loft-13),10,18);
            const int Rail=Make(Part::Masonry,{Veranda[K]});
            Parapet(Rail,V(-582,Y0,Two),V(-562,Y0+500.,Two+96),Lime,Azure);
            Parapet(Rail,V(-800,K?-20:-1000,Two),V(-582,K?0:-980,Two+96),K?Lime:Azure,K?Azure:Lime);
            for(const double E:{-1.,1.})Drape(Rail,Front(-562),Mid+E*118.,Two+92,56,88,E*(K-.5)>0.?Madder:Saffron,E*(K-.5)>0.?Cream:Plum);
            Awning(V(-563,K?-255:-745,Two),V(1,0,0),238,237,236,278,false,K?Madder:Cobalt,Cream,{Veranda[K],Loggia});
        }

        auto Edge=[&](V Lo,V Hi,bool Beyond,int Teeth,std::initializer_list<int> Under)
        {
            Parapet(Make(Part::Masonry,Under),Lo,Hi,Beyond?Lime:Stone,Beyond?Stone:Lime,Teeth);
        };
        Edge(V(-1900,-1600,Two),V(-1870,-1000,Two+96),false,1,{RoofStair[0]});
        Edge(V(-1900,-1000,Two),V(-1870,0,Two+96),false,2,{RoofHall[0]});
        Edge(V(-1870,-1600,Two),V(-1350,-1570,Two+96),false,1,{RoofStair[0]});
        Edge(V(-1350,-1600,Two),V(-800,-1570,Two+96),false,1,{RoofStair[1]});
        Edge(V(-830,-1290,Two),V(-800,-1000,Two+96),true,0,{RoofStair[1]});
        Edge(V(-1600,-30,Two),V(-830,0,Two+96),true,2,{RoofHall[0],RoofHall[1]});

        // A landing on legs over the garden, at the head of the west flight.
        int Leg[2]={};
        for(int K=0;K<2;++K)
        {
            const V Foot(K?-1640:-1876,206,One);
            Leg[K]=Make(Part::Masonry,{PatioDeck[0]},240);
            Pile(Leg[K],Foot+V(-20,-20,0),Foot+V(20,20,Bed),Azure,2,Cream);
            Trim(Leg[K],Foot+V(-23,-23,306),Foot+V(23,23,Bed),Cream);
            Girdle(Leg[K],Foot,19.6,150,8,16,Saffron);
        }
        const int Perch=Make(Part::Floor,{Leg[0],Leg[1],UpNorth[0]});
        Deck(Perch,-1900,-1620,0,230,Two,6,false);
        const int Eyrie=Make(Part::Masonry,{Perch});
        Parapet(Eyrie,V(-1900,210,Two),V(-1620,230,Two+92),Lime,Stone);
        Parapet(Eyrie,V(-1900,0,Two),V(-1880,210,Two+92),Stone,Lime);

        // Three flights to the top: from the garden, the terrace and to the lookout.
        Flight(V(-1060,115,One),UE_DOUBLE_PI,true,false,0,{PatioDeck[0],PatioDeck[1],Perch});
        Flight(V(-240,-1420,One),UE_DOUBLE_PI,true,true,0,{SouthDeck[0],SouthDeck[1],RoofStair[1]});
        Flight(V(690,-1420,One),0,true,true,0,{SouthDeck[2],SouthDeck[3],Lookout});

        // Shade for the hot hours, under blue tile.
        const V Heart(-1400,-500,Two);
        constexpr double Eave=262.;
        int Mast[4]={};
        for(int K=0;K<4;++K)
        {
            const V Foot=Heart+V(K%2?190:-190,K<2?-190:190,0);
            Mast[K]=Make(Part::Timber,{RoofHall[K%2]},190);
            Pile(Mast[K],Foot+V(-15,-15,0),Foot+V(15,15,Eave),Mist,1.5,Cream);
            Trim(Mast[K],Foot+V(-19,-19,0),Foot+V(19,19,26),Cream);
            Trim(Mast[K],Foot+V(-19,-46,Eave-22.),Foot+V(19,46,Eave-10.),Cedar);
            Trim(Mast[K],Foot+V(-46,-19,Eave-11.),Foot+V(46,19,Eave+1.),Walnut);
            Girdle(Mast[K],Foot,15,112,7,13,Saffron);
        }
        const int Shade=Make(Part::Roof,{Mast[0],Mast[1],Mast[2],Mast[3]},240);
        Stop(Shade,Heart+V(-262,-262,Eave),Heart+V(262,262,Eave+44.));
        Stop(Shade,Heart+V(-126,-126,Eave+44.),Heart+V(126,126,Eave+168.));
        Trim(Shade,Heart+V(-262,-262,Eave),Heart+V(262,262,Eave+17.),Cream);
        for(const bool Back:{false,true})
        {
            const double E=Back?262.:-262.;
            Frieze(Shade,Back?Front(Heart.X+E):Behind(Heart.X+E),Heart.Y-262.,Heart.Y+262.,Heart.Z+Eave,Heart.Z+Eave+18.);
            Frieze(Shade,Back?North(Heart.Y+E):South(Heart.Y+E),Heart.X-262.,Heart.X+262.,Heart.Z+Eave,Heart.Z+Eave+18.);
        }
        Sweep(Shade,Heart,{{Eave+18.,282,Night},{Eave+86.,158,Cobalt},{Eave+188.,66,Teal},{Eave+306.,6,Haze}},3,4.6);
        Leaf(Shade,Heart+V(-282,-282,Eave+18.),Heart+V(282,-282,Eave+18.),Heart+V(282,282,Eave+18.),Heart+V(-282,282,Eave+18.),Lift(-1.),Walnut);
        for(const double R:{170.,104.})
            Leaf(Shade,Heart+V(-R,0,Eave-.6-R*.004),Heart+V(0,-R,Eave-.6-R*.004),Heart+V(R,0,Eave-.6-R*.004),Heart+V(0,R,Eave-.6-R*.004),Lift(-1.),R>120.?Cobalt:Saffron);
        const Tone Deep=Lit(Brass,.55),Bright=Gleam(Brass,.35);
        Thrown(Shade,Heart+Lift(Eave),{{294,12,Deep},{301,13.5,Brass},{306,8,Deep},{311,8.5,Brass},{320,14.5,Brass},{329,12,Bright},{336,5,Deep},{344,8.6,Brass},{351,8.4,Bright},{360,3.9,Brass}},12);
        Pole(Shade,Heart+Lift(Eave+356.),Heart+Lift(Eave+392.),3.6,Brass,6);
        Pennon(Shade,Heart+Lift(Eave+388.),190,30,Saffron,Madder);
        Lantern(Shade,Heart+Lift(Eave-2.),2,14);
        Carpet(RoofHall[0],Heart+V(-62,0,0),104,150,Madder,Saffron);
        const int Mint=Counter(Heart+V(-60,0,0),36,36,36,Cobalt,Cream,{RoofHall[0]});
        Tray(Mint,Heart+V(-60,0,36),26,Brass);
        Jar(Mint,Heart+V(-60,0,38),24,9,Brass,Brass);
        for(const double Y:{-96.,96.})Cushion(RoofHall[0],Heart+V(-62,Y,9),32,26,9,Y<0.?Teal:Saffron);
        Bales(V(-1180,-882,Two),false,74,{RoofHall[1]});
        Planter(V(-1590,-1520,Two),104,28,60,Teal,{RoofStair[0]});

        // Horned spurs shore up the two west corners.
        for(int K=0;K<2;++K)
        {
            const V Low=K?V(-1995,-135,0):V(-1990,-1690,0),Foot=Low+V(65,65,0);
            const int Spur=Make(Part::Masonry,{},420);
            Pile(Spur,Low+Lift(Sunk),Low+V(130,130,950),Stone,12);
            Horn(Spur,V(Low.X+12.,K?Low.Y+118.:Low.Y+12.,950),-1,K?1:-1,106,134);
            for(const double Z:{342.,520.,700.,850.})Girdle(Spur,Foot,65.-12.*(Z+40.)/990.,Z,12,24,Z<400. || Z>800.?Cobalt:Z<600.?Teal:Cream);
        }
    }

    int NorthWall[5]={},NorthCourt[5]={},RangeDeck[4]={},NorthRail=0,Bridge=0;

    // ---- The caravan hall -----------------------------------------------------------
    // A little eight-petalled tile, pinched up in the middle. The glaze
    // pools at the outer edge and the ridges wear through to the slip.
    void SunTile(int Id,const FFace& F,double S,double Z,double R,double Seat,const Tone& Dye)
    {
        if(!Ornate)return;
        constexpr double Reach[]={.97,1.,.93,.85,.77,.49,.32,.23,0.};
        constexpr double Proud[]={-.056,.045,.094,.097,.083,.15,.16,.22,.28};
        const double Sense=Handed(F);
        const Tone Coat[]={Night,Brass,Cream,Cream,Night,Dye,Dye,Brass,Amber};
        Mould(Kit.Art(Id),8,32,[&](int J,int K)
        {
            const double A=K*Tau/32.,Fold=.5+.5*cos(8.*A);
            const double Radius=R*Reach[J]*(1.-.22*(1.-Fold)*FMath::SmoothStep(.25,.7,Reach[J]));
            return F(S+Sense*Radius*cos(A),Z+Radius*sin(A),Seat+R*(Proud[J]+(J==5?.067*Fold:0.)));
        },[&](int J,int K){return Lit(Coat[J],.94+.1*cos(K*Quarter)+.09*sin(K*Tau/32.));});
    }
    // Palms cut in blue faience. The shafts are fluted and the six broad
    // leaves turn by a little under the weight of the springing.
    void HallShaft(int Id,V Root,double Tall,double R,const Tone& Dye)
    {
        if(!Ornate)return;
        Spun(Id,Root,{{-12.,1.24*R,Umber},{.058*Tall,1.24*R,Terra},{.078*Tall,1.16*R,Sand},
            {.086*Tall,1.23*R,Cream},{.11*Tall,1.25*R,Bleach},{.125*Tall,1.12*R,Brass},
            {.138*Tall,.88*R,Night},{.166*Tall,.97*R,Dye},{.18*Tall,.72*R,Night}},24,.77);
        Mould(Kit.Art(Id),9,24,[&](int J,int K)
        {
            const double U=J/9.,A=K*Tau/24.+.86*U,Flute=.5+.5*cos(6.*K*Tau/24.);
            return Root+Compass(A)*(R*(.73+.128*Flute+.07*sin(U*Tau*.5)))+Lift(Tall*(.157+.659*U));
        },[&](int J,int K)
        {
            const double U=J/9.,Flute=.5+.5*cos(K*Quarter);
            return Lit(Melt(Dye,Teal,.44*Flute+.1),.57+.35*sin(U*Quarter)+.21*Flute);
        });
        Spun(Id,Root,{{.795*Tall,.69*R,Night},{.808*Tall,.97*R,Brass},{.829*Tall,1.03*R,Gleam(Brass)},
            {.837*Tall,.94*R,Night},{.863*Tall,.95*R,Dye},{.892*Tall,1.07*R,Teal},
            {.932*Tall,1.27*R,Bleach},{.939*Tall,1.27*R,Cream},{.95*Tall,1.1*R,Saffron},
            {.965*Tall,1.26*R,Brass},{.993*Tall,1.29*R,Cream},{Tall,1.18*R,Bleach},{Tall,0.,Sand}},24,.8);
    }
    // Both faces of the camel gate follow the existing opening exactly.
    // Over the reveals, ten blocks of glaze stand off the cobalt backing.
    void HallArch(int Id,const FFace& F,const FHole& H,double Head,double Rise)
    {
        if(!Ornate)return;
        const double Spring=Head-Rise,Top=Head+24.,Post=H.Half+23.;
        constexpr double Width[]={0.,.6,2.2,3.9,6.2,14.8,16.,18.2,20.8,22.};
        constexpr double Relief[]={0.,4.2,7.6,8.9,9.6,9.6,9.1,10.1,8.4,.55};
        constexpr int Joints[]={0,1,3,5,7,10};
        for(double E:{-1.,1.})
        {
            const double Edge=H.Mid+E*H.Half,End=H.Mid+E*(H.Half+45.);
            Rib(Id,F,Edge+E,End,-13.,Spring,3.6,Cream);
            Cell(Id,F(Edge,-13.),F(Edge,Spring),F(Edge+E,Spring,3.6),F(Edge+E,-13.,3.6),
                {-F.Along*E,-F.Along*E,F.Out,F.Out},Terra,Cream);
            Plate(Id,F,Edge+6.*E,End,Spring,Top,1.4,Night);
            Rib(Id,F,End,End+E*7.,-12.,Top,5.8,Cream);
            Rib(Id,F,End-E*3.,End-E*.8,0.,Top,6.1,Teal);
            HallShaft(Id,F(H.Mid+E*Post,0.,10.),Spring,16.7,F.Out.Y>0.?Cobalt:Night);
            SunTile(Id,F,H.Mid+E*111.,298.,22.,1.7,Teal);
            auto Curve=[&](double T,double Grow,double Stand)
            {
                const int At=FMath::Min(int(T),Bends-1);
                const FVector2D Low(Bow[At][0],Bow[At][1]),High(Bow[At+1][0],Bow[At+1][1]);
                const FVector2D P=FMath::Lerp(FMath::Lerp(Low,High,T-At),Through(Bow,T),FMath::Min(1.,Grow*.4));
                return F(H.Mid+E*P.X*(H.Half+Grow),Spring+P.Y*(Rise+Grow),Stand);
            };
            for(int K=0;K<Bends;++K)
            {
                const double A=H.Mid+E*Bow[K][0]*(H.Half+6.),B=H.Mid+E*Bow[K+1][0]*(H.Half+6.);
                if(FMath::Abs(B-A)>.1)Leaf(Id,Curve(K,6.,1.4),Curve(K+1,6.,1.4),F(B,Top,1.4),F(A,Top,1.4),F.Out,Night,Cobalt);
            }
            for(int K=0;K<5;++K)
            {
                const double Start=Joints[K],Length=Joints[K+1]-Start;
                const int Rows=3*int(Length);
                const Tone& Stone0=K%2?Saffron:Cream;
                Weave(Kit.Art(Id),Rows,9,[&](int J,int L)
                {
                    const double Dip=(J==0 || J==Rows)?.87:0.;
                    return Curve(Start+Length*J/Rows,Width[L],Relief[L]-(L?Dip:0.));
                },[&](int J,int L)
                {
                    const Tone& Glaze=L==7?Brass:L==8?Teal:L==9?Night:Stone0;
                    return Lit(Glaze,(J==0 || J==Rows?.67:1.)*(L<2?.72:L==3?1.12:1.));
                },F.Out);
                if(K%2)
                    Spun(Id,Curve(Start+.5*Length,10.,8.8),{{0.,3.7,Plum},{1.7,3.8,Brass},{2.6,2.9,Teal},{3.6,0.,Haze}},12,1.,
                        FQuat::FindBetweenNormals(V::UpVector,F.Out));
            }
        }
        Rib(Id,F,H.Mid-162.,H.Mid+162.,Top,Top+6.,7.,Cream);
        Jewel(Id,F,H.Mid,Head+12.,8.,10.,6.,Teal,9.6);
    }

    // A band of metal and blue tile goes down the jambs and across the
    // saddle stone. No sill on the path through to the store.
    void Threshold(int Id)
    {
        if(!Ornate)return;
        for(const FFace& F:{Front(590),Behind(810)})
        {
            Plate(Id,F,1562,1598,0,198,.36,Teal);
            Plate(Id,F,1565,1595,0,198,.72,Night);
            for(int J=0;J<5;++J)
            {
                const double Z=35.+J*34.5;
                Jewel(Id,F,1580.,Z,9.,11.,2.1,J%2?Haze:Teal,.72);
                if(J<4)Gem(Id,F,1580.,Z+17.25,2.6,2.6,1.74,Cream);
            }
            for(double Y:{1563.4,1596.6})Pole(Id,F(Y,-8.,.65),F(Y,199.,.65),1.08,Brass,9);
            Plate(Id,F,1561,1599,0.,16.,2.,Brass);
        }
        Coping(Id,V(590.2,1558,-12),V(809.8,1602,1.4),1.9,Terra);
        Flag(Id,591,809,1561,1599,1.85,Night);
        for(int K=0;K<9;++K)
        {
            const double S=700.+(K-4)*24.;
            Rhomb(Id,S,1580,11.6,17.2,2.24,K%2?Teal:Sand);
            Rhomb(Id,S,1580,6.,10.4,2.68,K%2?Cream:Cobalt);
        }
        // Short cedar brackets under a projecting course. The shade is
        // high enough for the whole of the pointed opening to show.
        const FFace F=North(1600);
        Coping(Id,V(531.,1599.,334.),V(869.,1647.,346.),2.6,Walnut);
        Coping(Id,V(525.,1598.,346.),V(875.,1652.,353.),2.4,Teal);
        const FFace Nose=North(1647);
        Shimmer(Id,Nose,533.,867.,335.,3.4,4.4,.8,Saffron,17.);
        for(double S:{554.,846.})
        {
            const FCut Strut[]={{F(S,274.,1.),8.,8.,Walnut},{F(S,284.,8.),7.,8.,Cedar},
                {F(S,304.,14.),5.4,5.8,Sand},{F(S,317.,21.),6.,5.8,Cedar},
                {F(S,327.,34.),7.,6.,Cedar},{F(S,336.,40.),9.,7.4,Walnut}};
            Grown(Kit.Art(Id),Strut,F.Along,10,.69);
        }
    }

    // A procession in the shade of a date palm. The little brass sun
    // and the whole frieze come away with their stretch of parapet.
    void CaravanSign(int Id)
    {
        if(!Ornate)return;
        const FFace F=North(1600);
        Rib(Id,F,540.,860.,365.,444.,3.6,Cream);
        Rib(Id,F,545.,855.,369.,440.,5.,Teal);
        Leaf(Id,F(550.,372.,5.7),F(850.,372.,5.7),F(850.,437.,5.7),F(550.,437.,5.7),F.Out,Night,Cobalt);
        Datepalm(Id,F,578.,380.,48.,51.,6.7,Teal);
        for(int K=0;K<3;++K)
        {
            const double S=624.+K*68.,High=K==0?46.:K==1?51.:38.;
            Stray(Id,F,S,380.,High*1.05,High,7.5,K==1?Saffron:Cream);
            Gem(Id,F,S,380.+High*.63,High*.14,High*.16,10.8,K%2?Teal:Madder);
        }
        Shimmer(Id,F,551.,849.,374.,2.75,3.,7.1,Saffron,19.);
        SunTile(Id,F,819.,409.,23.,6.6,Saffron);
        Coping(Id,V(536.,1598.,361.),V(864.,1613.,368.),2.,Cobalt);
        Coping(Id,V(536.,1598.,441.),V(864.,1613.,447.),2.,Bleach);
    }

    // Three blind arches, each holding a different panel of glazed tile.
    void HallNiche(int Id,const FFace& F,double S,int K)
    {
        if(!Ornate)return;
        const double Crown=K==1?218.:207.,Rise=50.,Half=42.;
        const Tone& Field=K==1?Night:K==0?Teal:Cobalt;
        Leaf(Id,F(S-Half,98.,2.),F(S+Half,98.,2.),F(S+Half,Crown,2.),F(S-Half,Crown,2.),F.Out,Lit(Field,.48),Field);
        for(double E:{-1.,1.})
        {
            auto Curve=[&](int J,double Grow,double Out)
            {
                const FVector2D Bend=Through(Bow,.5*J);
                return F(S+E*Bend.X*(Half+Grow),Crown+Bend.Y*(Rise+Grow),Out);
            };
            for(int J=0;J<20;++J)
                Chip(Id,Curve(J,0.,2.),Curve(J+1,0.,2.),F(S,Crown,2.),F.Out,Field,Field);
            constexpr double Reach[]={-2.,-.4,2.,7.,10.,11.},Edge[]={1.,5.,7.,7.4,5.8,-.4};
            Weave(Kit.Art(Id),20,5,[&](int J,int L){return Curve(J,Reach[L],Edge[L]);},
                [&](int J,int L){return Lit(L==2?Brass:L==5?Terra:Cream,J%4?.99:.79);},F.Out);
            Rib(Id,F,S+E*Half,S+E*(Half+11.),98.,Crown,5.7,Cream);
            Pole(Id,F(S+E*(Half+1.),98.,6.),F(S+E*(Half+1.),Crown,6.),1.55,Brass,8);
        }
        Shimmer(Id,F,S-40.,S+40.,105.,3.,5.,3.4,Cream,14.);
        if(K==1)
        {
            Stray(Id,F,S-10.,121.,64.,67.,4.2,Saffron);
            SunTile(Id,F,S,219.,21.,3.,Teal);
        }
        else
        {
            Datepalm(Id,F,S,115.,K==0?66.:-66.,79.,3.2,K?Teal:Cream);
            Spun(Id,F(S+(K?14.:-14.),216.,2.),{{-.6,11.,Night},{1.4,12.,Brass},{2.8,11.,Saffron},
                {4.2,7.,Amber},{4.8,0.,Bleach}},18,1.,FQuat::FindBetweenNormals(V::UpVector,F.Out));
        }
        Coping(Id,F(S-55.,89.,-1.),F(S+55.,99.,14.),2.4,Cream);
    }

    // Turned cedar spindles and a pitched hood of alternating blue tiles.
    void HallWindow(int Id,const FFace& F,double S)
    {
        Lattice(Id,F,S,122.,236.,36.,Cobalt);
        if(!Ornate)return;
        for(int K=-1;K<=1;++K)
            Spun(Id,F(S+K*18.,122.,8.3),{{0.,2.83,Walnut},{5.,3.3,Cedar},{9.,1.8,Brass},
                {29.,1.82,Cedar},{40.,2.5,Walnut},{52.,1.87,Brass},{56.,3.2,Saffron},
                {59.,3.2,Cedar},{63.,1.8,Walnut},{90.,1.9,Cedar},{104.,2.2,Brass},
                {110.,3.,Cedar},{114.,3.,Walnut}},9,.74);
        Weave(Kit.Art(Id),4,24,[&](int J,int K)
        {
            const double U=J*.25,Bump=1.-cos(K*Quarter);
            return F(S+(K-12.)*(54.-9.*U)/12.,246.+24.*U+1.18*Bump,25.2-22.*U+.87*Bump);
        },[&](int J,int K){return Lit(K%8<4?Cobalt:Teal,(K%4?1.:.7)*(.82+.055*J));},F.Out+Lift(1.));
        Pole(Id,F(S-55.,246.,26.),F(S+55.,246.,26.),2.1,Brass,9);
    }

    // A heavy saddle blanket on a rail. The diamonds follow the folds of
    // the wool right to the selvage and the knots are tied to its hem.
    void SaddleCloth(int Id,const FFace& F,double S,double High,double Drop,double Half,const Tone& Field,const Tone& Edge)
    {
        if(!Ornate)return;
        Pole(Id,F(S-Half-6.,High,8.),F(S+Half+6.,High,8.),3.6,Walnut,12);
        for(double E:{-1.,1.})
        {
            const double Pin=S+E*(Half+3.);
            Spun(Id,F(Pin,High),{{-.4,4.6,Cedar},{6.,4.,Cedar},{11.,4.,Brass},{12.6,2.8,Gleam(Brass)},{13.,0.,Sand}},10,.72,
                FQuat::FindBetweenNormals(V::UpVector,F.Out));
        }
        auto Fold=[&](double T,double U)
        {
            const double Full=.55+.45*T,Roll=sin(11.*U+.75*T+.024*S);
            const double Z=High+3.1-T*Drop+T*T*(2.8*Roll+2.9*U);
            return F(S+Half*U+T*1.6*sin(6.*U),Z,12.+Full*(2.9*Roll+1.7*cos(6.*U+.04*S)));
        };
        Weave(Kit.Art(Id),24,18,[&](int J,int K){return Fold(J/24.,K/9.-1.);},
            [&](int J,int K)
            {
                const int Rim=FMath::Min(K,18-K),Row=FMath::Min(J,24-J);
                const int Diamond=FMath::Abs(K-9)+FMath::Abs(Row-6);
                const Tone& Dye=Rim==0 || Row==0?Plum:Rim==1 || Row==1?Edge:
                    Diamond==0 || Diamond==1?Saffron:Diamond<=3?Field:Diamond==4?Cream:
                    Diamond==5?Edge:K%2 && J%4==0?Bleach:Field;
                return Lit(Dye,.85+.115*cos(11.*(K/9.-1.)+.031*J+.024*S)+.09*cos(.147*J));
            },F.Out);
        for(int N=-4;N<=4;++N)
        {
            const V Knot=Fold(1.,N*.225);
            Spun(Id,Knot,{{-13.+N%3,2.1,Lit(Edge,.68)},{-11.,2.4,Edge},{-6.,1.5,Cream},
                {-4.8,.94,Plum},{-3.2,1.64,Edge},{-1.8,1.7,Cream},{.8,.7,Edge}},7,.75);
        }
    }

    // The ends of the beams go into the two long walls. The crosspieces
    // carry the lanterns and are split where the two decks come apart.
    void HallTimber()
    {
        if(!Ornate)return;
        const FFace F=North(1040.);
        constexpr double Cuts[]={100.,340.,805.,1270.};
        for(int K=0;K<3;++K)
        {
            const int Id=NorthCourt[K+2];
            const double A=Cuts[K],B=Cuts[K+1];
            Rib(Id,F,A+.2,B-.2,288.,312.,3.5,Night);
            Shimmer(Id,F,A+1.,B-1.,291.,5.,11.,4.2,Teal,22.);
            Shimmer(Id,F,A+1.,B-1.,294.6,5.,11.,4.9,Cream,22.);
            Rib(Id,F,A+.2,B-.2,312.,320.,7.1,Cedar);
        }
        for(int K=0;K<2;++K)
        {
            const int Id=RangeDeck[2+K];
            const double A=K?665.:100.,B=K?1270.:665.;
            Coping(Id,V(A,1209.,316.),V(B,1231.,332.),2.,Walnut);
            for(double Y:{1209.,1231.})
            {
                const FFace Beam=Y<1220.?South(Y):North(Y);
                Shimmer(Id,Beam,A+1.,B-1.,319.,3.,7.,.82,Saffron,24.);
            }
            for(int J=0;J<5;++J)
            {
                const double X=60.+K*605.+(J+.5)*121.;
                for(double D:{-1.,1.})
                {
                    if(D>0. && X>530. && X<870.)continue;
                    const V At(X,D<0.?1040.:1560.,0.);
                    const FCut Cuts0[]={{At+V(0,D,284),6.,4.2,Cedar},{At+V(0,-6.*D,292),7.8,6.8,Walnut},
                        {At+V(0,-11.*D,302),6.2,4.8,Cedar},{At+V(0,-25.*D,315),5.5,5.1,Sand},
                        {At+V(0,-47.*D,324),5.4,5.6,Walnut}};
                    Grown(Kit.Art(Id),Cuts0,V::ForwardVector,8,.73);
                }
            }
        }
        const int Walls[]={NorthCourt[3],NorthCourt[4]};
        for(int K=0;K<2;++K)
        {
            const double Mid=K?1037.5:572.5;
            for(double E:{-1.,1.})
            {
                const double Jamb=Mid+E*118.5;
                Rib(Walls[K],F,Jamb-6.,Jamb+6.,7.,267.,4.4,Teal);
                for(int N=0;N<6;++N)Gem(Walls[K],F,Jamb,29.+N*43.,4.,12.,5.1,N%2?Saffron:Cream);
            }
            Shimmer(Walls[K],F,Mid-128.,Mid+128.,273.,3.6,6.2,7.9,Bleach,18.);
        }
    }

    // Rolled leather tack hangs from pegs behind each manger. Each
    // bridle has a short strap over the longer reins and its own bit.
    void Tack(int Id,double X,const Tone& Dye)
    {
        if(!Ornate)return;
        const FFace F=South(1560.);
        const FQuat Out=FQuat::FindBetweenNormals(V::UpVector,F.Out);
        Coping(Id,F(X-135.,219.,1.),F(X+135.,237.,11.),2.,Cedar);
        Coping(Id,F(X-141.,236.,-.6),F(X+141.,244.,17.),2.,Walnut);
        for(double E:{-1.,1.})
        {
            const double Hook=X+E*85.;
            Spun(Id,F(Hook,225.),{{9.,7.7,Walnut},{12.,7.4,Brass},{13.,4.,Cedar},
                {24.,3.7,Walnut},{28.,6.2,Brass},{31.,4.1,Gleam(Brass)},{32.,0.,Amber}},14,.64,Out);
            const double Fall=57.+5.*sin(X+.3*E);
            for(int K=0;K<2;++K)
            {
                TArray<FCut,TInlineAllocator<28>> Strap;
                for(int J=0;J<=24;++J)
                {
                    const double A=J*Tau/24.,T=.5-.5*cos(A);
                    const double S=Hook+sin(A)*(K?24.:16.)*(.68+.45*T)+T*T*E*(K?-4.:6.);
                    const V P=F(S,229.2-T*(K?Fall*1.24:Fall*2.),16.+5.*K);
                    Strap.Add({P,1.5,K?2.9:2.3,J==6 || J==18?Brass:K?Dye:Walnut});
                }
                Grown(Kit.Art(Id),Strap,F.Out,6,.65);
            }
            const V Bit=F(Hook+6.*E,223.-Fall*2.,16.);
            Kit.Art(Id).Hoop(Kit.At(Bit),6.7,1.42,Brass,15,6,Kit.Turn(Out));
            Pole(Id,Bit-F.Along*10.,Bit+F.Along*10.,1.28,Teal,8);
        }
        // A painted leather flap with a gilt badge, cut back to a point at its foot.
        Weave(Kit.Art(Id),10,12,[&](int J,int K)
        {
            const double U=J*.1,W=(K-6.)/6.;
            const double High=225.-U*(89.-29.*FMath::Square(W));
            return F(X+W*(47.-7.*U),High,12.+3.5*sin(U*Quarter*2.)+2.1*cos(W*Quarter*2.));
        },[&](int J,int K){return K%12==0 || J==10?Brass:J==8?Cream:Lit(Dye,.85+.14*cos(K*Quarter));},F.Out);
        SunTile(Id,F,X,190.,25.,16.5,Saffron);
    }
    void MangerTrim(int Id,double X)
    {
        if(!Ornate)return;
        const FFace F=South(1499.);
        Coping(Id,F(X-147.,55.,-5.),F(X+147.,66.,3.),1.9,Cedar);
        for(double E:{-1.,1.})
        {
            const double End=X+E*143.;
            Coping(Id,F(End-4.,57.,-57.),F(End+4.,68.,1.),1.4,Walnut);
            Rib(Id,F,End-4.,End+4.,-9.,55.,1.8,Walnut);
            for(int K=0;K<3;++K)
                Spun(Id,F(End,9.+K*18.,1.4),{{0.,2.5,Umber},{1.,2.46,Brass},{1.6,0.,Bleach}},8,.6,
                    FQuat::FindBetweenNormals(V::UpVector,F.Out));
            const V Ring=F(X+E*91.,31.,5.);
            Kit.Art(Id).Hoop(Kit.At(Ring),8.4,1.65,Brass,18,6,Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,F.Out)));
            Pole(Id,Ring+Lift(8.)-F.Out*10.,Ring+Lift(8.)+F.Out*2.,2.6,Walnut,10);
        }
        for(int K=-3;K<=3;++K)
        {
            const double S=X+K*38.;
            Jewel(Id,F,S,39.,9.,6.,3.4,K%2?Cobalt:Teal,-1.9);
        }
    }

    // Where the camels sleep. A store, an open hall with a gate for loaded beasts,
    // and a bridge that joins their roof to the keep over the west postern.
    void NorthRange()
    {
        constexpr double Cut[]={-1060.,-500.,60.,530.,870.,1270.},Seam[]={-1060.,-440.,60.,340.,805.,1270.};
        auto Camp=[&](int K,std::initializer_list<FHole> Holes,double Sill,double Head,double Rise)
        {
            NorthWall[K]=Make(Part::Masonry);
            Wall(NorthWall[K],V(Cut[K],1560,Sunk),V(Cut[K+1],1600,Bed),Lime,Stone,Holes,Sill,Head,Rise,K==3);
        };
        auto Yard=[&](int K,const FCoat& Coat,std::initializer_list<FHole> Holes,double Head)
        {
            NorthCourt[K]=Make(Part::Masonry);
            Wall(NorthCourt[K],V(Seam[K],1000,Sunk),V(Seam[K+1],1040,Bed),Coat,Lime,Holes,-1000,Head);
        };
        Camp(0,{{-780,45}},120,232,0);
        Camp(1,{},0,0,0);
        Camp(2,{},0,0,0);
        Camp(3,{{700,110}},-1000,304,104);
        Threshold(NorthWall[3]);
        Camp(4,{},0,0,0);
        Yard(0,Stone,{{-620,110}},270);
        Yard(1,Pale,{},0);
        Yard(2,Pale,{},0);
        Yard(3,Stone,{{572.5,110}},270);
        Yard(4,Stone,{{1037.5,110}},270);
        const int Butt=Make(Part::Masonry),Cross=Make(Part::Masonry);
        Wall(Butt,V(-1060,1040,Sunk),V(-1020,1560,Bed),Stone,Lime);
        Wall(Cross,V(60,1040,Sunk),V(100,1560,Bed),Lime,Lime,{{1300,110}},-1000,270);

        RangeDeck[0]=Make(Part::Floor,{NorthWall[0],NorthCourt[0],Butt});
        RangeDeck[1]=Make(Part::Floor,{NorthWall[1],NorthCourt[0],NorthCourt[1]});
        RangeDeck[2]=Make(Part::Floor,{NorthWall[2],NorthWall[3],NorthCourt[2],NorthCourt[3],Cross});
        RangeDeck[3]=Make(Part::Floor,{NorthWall[3],NorthWall[4],NorthCourt[3],NorthCourt[4]});
        constexpr double Slab[]={-1060.,-500.,60.,665.,1270.},Rampart[]={-1060.,-300.,500.,1270.};
        for(int K=0;K<4;++K)Deck(RangeDeck[K],Slab[K],Slab[K+1],1000,1600,One,K==0?6:K==2?4:12,false);
        Frieze(RangeDeck[0],South(1000),-800,-500,Bed,One);
        Frieze(RangeDeck[2],South(1000),60,120,Bed,One);
        Frieze(RangeDeck[2],South(1000),350,665,Bed,One);
        for(int K=0;K<3;++K)
        {
            const int ParapetId=Make(Part::Masonry,{RangeDeck[K],RangeDeck[K+1]});
            Parapet(ParapetId,V(Rampart[K],1570,One),V(Rampart[K+1],1600,One+96),Lime,Stone,K==1?2:1);
            if(K==2)CaravanSign(ParapetId);
        }
        Parapet(Make(Part::Masonry,{RangeDeck[0]}),V(-1060,1000,One),V(-1030,1570,One+96),Stone,Lime);

        const FFace Desert=North(1600),Court=South(1000),Dune=Behind(-1060);
        const int Sill=Make(Part::Masonry,{RangeDeck[0],RangeDeck[1]});
        Parapet(Sill,V(-800,1000,One),V(60,1020,One+92),Lime,Lime);
        Drape(Sill,Court,-640,One+89,60,82,Madder,Saffron);
        NorthRail=Make(Part::Masonry,{RangeDeck[2],RangeDeck[3]});
        Parapet(NorthRail,V(560,1000,One),V(900,1020,One+92),Lime,Lime);
        Drape(NorthRail,Court,730,One+89,58,82,Cobalt,Cream);

        // The flight from the court meets the roof at a landing of solid stone.
        Flight(V(-440,885,0),0,true,false,Sunk);
        const int Quay=Make(Part::Masonry,{},340);
        Pile(Quay,V(120,770,Sunk),V(350,1000,One),Pale);
        Rhomb(Quay,226,885,92,92,One+.7,Terra);
        Rhomb(Quay,226,885,54,54,One+1.4,Teal);
        for(const bool East:{false,true})
        {
            const FFace F=East?Front(350):South(770);
            const double S0=East?770.:120.,S1=East?1000.:350.,Mid=(S0+S1)*.5;
            Skirt(Quay,F,S0,S1);
            Frieze(Quay,F,S0,S1,Bed,One);
            Niche(Quay,F,Mid,98,232,48,East?Teal:Cobalt);
        }
        const int Newel=Make(Part::Masonry,{Quay});
        Parapet(Newel,V(332,770,One),V(350,1000,One+92),Lime,Lime);
        Parapet(Newel,V(120,770,One),V(332,788,One+92),Lime,Lime);

        const int Span=Make(Part::Masonry,{},300);
        Wall(Span,V(-1060,620,Sunk),V(-1020,1000,Bed),Stone,Stone,{{810,110}},-1000,270);
        Bridge=Make(Part::Floor,{Span,BlockNorth[1],NorthCourt[0]});
        Deck(Bridge,-1060,-800,620,1000,One,3,false);
        Lantern(Bridge,V(-930,810,Bed-13),4,16);
        for(const bool East:{false,true})
        {
            const int Side=Make(Part::Masonry,{Bridge});
            Parapet(Side,V(East?-820:-1060,620,One),V(East?-800:-1040,1000,One+92),East?Lime:Stone,Lime);
            Drape(Side,East?Front(-800):Dune,810,One+89,72,82,East?Cobalt:Madder,East?Saffron:Cream);
        }
        Hood(Span,Dune,810,314,128,Cobalt,Cream);
        for(const double Y:{664.,956.})Sconce(Span,Dune,Y,226,13);

        for(const double X:{-935.,-625.})Lattice(NorthWall[0],Desert,X,122,236,36,Teal);
        Mirage(NorthWall[1],Desert,-220,102,292,130,true);
        for(int K=0;K<3;++K)HallNiche(NorthWall[2],Desert,150.+K*122.,K);
        Sconce(NorthWall[2],Desert,506,240,14,0xff8b32,true);
        Sconce(NorthWall[4],Desert,894,240,14,0xff8b32,true);
        for(const double X:{1010.,1160.})HallWindow(NorthWall[4],Desert,X);
        Worn(NorthWall[1],Desert,-420,120,28,16);
        Hood(NorthCourt[0],Court,-620,314,128,Madder,Cream);
        Sconce(NorthCourt[0],Court,-470,226,13);
        Sconce(NorthCourt[4],Court,838,236,14);

        // The store.
        const int Heap=Make(Part::Prop,{},120);
        Stop(Heap,V(-1014,1476,-10),V(-850,1556,56));
        for(int K=0;K<8;++K)Sack(Heap,V(-991.+(K%4)*39.,K<4?1533.:1497.,0),21,33,K%3==0?Saffron:K%3==1?Bleach:Madder);
        for(int K=0;K<3;++K)Sack(Heap,V(-971.+K*39.,1530,31),20,31,K==1?Teal:Saffron);
        const int Oil=Make(Part::Prop,{},100);
        Stop(Oil,V(-430,1044,-10),V(-110,1094,72));
        for(int K=0;K<6;++K)Jar(Oil,V(-403.+K*53.,1069,-3),76.+6.*(K%2),25,K%3==0?Terra:K%3==1?Rose:Cobalt,Cream);
        const int Shelf=Counter(V(-290,1533,0),150,24,90,Walnut,Saffron);
        for(int K=0;K<6;++K)
        {
            const V Foot(-415.+K*50.,1535,90);
            if(K%2)
            {
                Jar(Shelf,Foot,34,12,K==3?Teal:Madder,Cream);
                continue;
            }
            // A casket with eased edges and a clasp.
            const double Lid=20.+K*2.;
            Coping(Shelf,Foot+V(-17,-13,0),Foot+V(17,13,Lid),2.4,K==2?Cobalt:Cedar);
            Stud(Shelf,South(Foot.Y-13.),Foot.X,Foot.Z+Lid-7.,3.4,4.6,1.8,Brass);
        }
        Lantern(RangeDeck[0],V(-790,1190,Bed-13),4,15);
        Lantern(RangeDeck[1],V(-230,1200,Bed-13),4,15);

        // The caravan hall. Two mangers, and a load that nobody has claimed.
        HallTimber();
        SaddleCloth(NorthCourt[3],North(1040.),752.,244.,161.,41.,Madder,Saffron);
        SaddleCloth(NorthCourt[4],North(1040.),858.,254.,146.,41.,Cobalt,Teal);
        SaddleCloth(Cross,Front(100.),1482.,246.,157.,47.,Teal,Cream);
        Mirage(NorthCourt[2],North(1040.),222.,116.,264.,94.,true);
        Tack(NorthWall[2],330.,Madder);
        Tack(NorthWall[4],1080.,Cobalt);
        for(const double X:{330.,1080.})
        {
            const int Manger=Counter(V(X,1528,0),146,29,60,Cedar,Cream);
            MangerTrim(Manger,X);
            for(int K=0;K<4;++K)
            {
                const double Shift=4.*sin(X+2.4*K);
                Mound(Manger,V(X-102.+K*68.,1528,59.6),V(41,22,14.4+Shift*.6),K%2?Saffron:Shoot);
                Bush(Manger,V(X-96.+K*64.,1528.+Shift,66),26.+Shift,true);
            }
        }
        Bales(V(206,1128,0),false,72,{},true);
        Lantern(RangeDeck[2],V(390,1220,Bed-13),4,16,0xff8b32,false,true);
        Lantern(RangeDeck[3],V(1020,1220,Bed-13),4,16,0xff8b32,false,true);

        // Something green and something soft to hide behind on the long roof.
        Planter(V(-880,1520,One),92,28,62,Teal,{RangeDeck[0]});
        Planter(V(880,1520,One),124,28,64,Cobalt,{RangeDeck[3]});
        Bales(V(430,1420,One),true,72,{RangeDeck[2]});
    }

    // The north end of the front range. A low gun deck answers the high tower.
    void Bastion()
    {
        Flight(V(1385,440,0),Quarter,false,true,Sunk);
        const int Inside=Make(Part::Masonry),Alley=Make(Part::Masonry),Fore=Make(Part::Masonry),Flank=Make(Part::Masonry,{},320);
        Wall(Inside,V(1270,1000,Sunk),V(1310,1600,Bed),Lime,Lime,{{1300,110}},-1000,270);
        // Its end shows in the desert front, and wears the same plaster as its neighbours.
        const FFace Desert=North(1600);
        Leaf(Inside,Desert(1270,Sunk,.7),Desert(1310,Sunk,.7),Desert(1310,Bed,.7),Desert(1270,Bed,.7),Desert.Out,Stone.Low,Stone.High);
        Skirt(Inside,Desert,1270,1310);
        Wall(Alley,V(1310,1000,Sunk),V(1810,1040,Bed),Azure,Lime,{{1675,110}},-1000,270);
        Wall(Fore,V(1810,1000,Sunk),V(1850,1600,Bed),Lime,Stone,{{1290,46}},120,232);
        Wall(Flank,V(1310,1560,Sunk),V(1810,1600,Bed),Lime,Stone);
        const int Top=Make(Part::Floor,{Inside,Alley,Fore,Flank});
        Deck(Top,1270,1850,1000,1600,One,5,false);
        const int East=Make(Part::Masonry,{Top}),Far=Make(Part::Masonry,{Top});
        Parapet(East,V(1820,1000,One),V(1850,1600,One+96),Lime,Stone,2);
        Parapet(Far,V(1270,1570,One),V(1820,1600,One+96),Lime,Stone,2);
        for(const double Y:{1125.,1455.})Lattice(Fore,Front(1850),Y,122,236,38,Teal);
        Mirage(Flank,North(1600),1560,102,292,126,false);

        const V Low(1812,1562,0),Foot=Low+V(65,65,0);
        const int Spur=Make(Part::Masonry,{},420);
        Pile(Spur,Low+Lift(Sunk),Low+V(130,130,620),Stone,10);
        Horn(Spur,V(Low.X+120.,Low.Y+120.,620),1,1,110,130);
        for(const double Z:{342.,470.,560.})Girdle(Spur,Foot,65.-10.*(Z+40.)/660.,Z,12,24,Z<400.?Cobalt:Z<500.?Cream:Teal);

        // The biggest parasol in the dunes.
        const V Stem(1590,1400,One);
        const int Parasol=Make(Part::Timber,{Top},140);
        Stop(Parasol,Stem+V(-7,-7,0),Stem+V(7,7,252));
        Stop(Parasol,Stem+V(-140,-140,252),Stem+V(140,140,278));
        Coping(Parasol,Stem+V(-27,-27,0),Stem+V(27,27,13),2.6,Cream);
        Coping(Parasol,Stem+V(-18,-18,13),Stem+V(18,18,24),3.2,Cobalt);
        Pole(Parasol,Stem,Stem+Lift(332),5.5,Cedar,12);
        Finial(Parasol,Stem+Lift(323),13,46,12);
        if(Ornate)
        {
            // One domed line from the peak to the rim. Every gore is a little full between
            // its ribs, and the shade gathers along the seams.
            auto& Silk=Kit.Ribbon(Parasol);
            constexpr int Gores=16,Rows=6;
            auto On=[&](double T,double Turn){return Stem+Compass(Turn*Tau/Gores)*(188.*T)+Lift(322.-76.*FMath::Pow(T,1.54));};
            for(int K=0;K<Gores;++K)
            {
                const Tone& Dye=K%2?Cream:Madder;
                Weave(Silk,Rows,2,[&](int J,int I)
                    {
                        const double T=double(J)/Rows;
                        if(I!=1)return On(T,K+.5*I);
                        return FMath::Lerp(On(T,K),On(T,K+1.),.5)+Lift(5.5*sin(UE_DOUBLE_PI*T));
                    },
                    [&](int J,int I)
                    {
                        const double T=double(J)/Rows;
                        return Sway(Lit(Dye,(I==1?1.:.8)*(.8+.2*T)),.12*T*T);
                    },Lift(1.));
                Tongue(Silk,On(1.,K),On(1.,K+1.),25,.12,Compass((K+.5)*Tau/Gores),K%2?Saffron:Cream);
                if(K%2)Pole(Parasol,Stem+Lift(286),On(1.,K)-Lift(1),1.7,Walnut,3);
            }
        }

        // The armoury under it.
        const int Arms=Make(Part::Prop,{},120);
        Stop(Arms,V(1556,1530,-10),V(1796,1560,204));
        Trim(Arms,V(1556,1544,24),V(1796,1558,204),Plum);
        Trim(Arms,V(1556,1530,-10),V(1796,1558,26),Walnut);
        for(int K=0;K<9;++K)
        {
            const V Point(1570.+K*26.5,1541,K%2?214.:228.);
            Pole(Arms,V(Point.X,1537,26),Point,2.2,Cedar,5);
            Spun(Arms,Point-Lift(5.),{{0,2.4,Lit(Brass,.55)},{5.2,4.7,Brass},{11,4.3,Brass},{18.4,2.3,Gleam(Brass,.2)},{25,0,Gleam(Brass,.4)}},8);
        }
        // Domed shields with a gilt rim and a boss, hung by their backs.
        const FQuat Outward=FQuat::FindBetweenNormals(V::UpVector,V(0,-1,0));
        for(int K=0;K<3;++K)
        {
            const Tone& Field=K==1?Saffron:Cobalt;
            const Tone Bright=Gleam(Brass,.3);
            Spun(Arms,V(1604.+K*72.,1546,132),{{0,27.6,Lit(Brass,.5)},{3,29.4,Brass},{5.4,28.4,Bright},{5.4,28.4,Field},{11,21.4,Gleam(Field,.12)},{11,21.4,Cream},{13.8,12.6,Cream},
                {13.8,12.6,Field},{15,8.4,Lit(Field,.7)},{15,8.4,Brass},{19,6.4,Brass},{21.4,0,Bright}},24,.72,Outward);
        }
        const int Trade=Counter(V(1396,1104,0),68,34,74,Plum,Brass);
        for(int K=0;K<4;++K)Pole(Trade,V(1346.+K*30.,1082,76),V(1354.+K*30.,1128,76),2,K%2?Brass:Cedar,8);
        Lantern(Top,V(1570,1230,Bed-13),4,16);
    }

    // The kneeling camel at the well, in units of its own. X runs from its tail to its nose
    // and Z starts under its belly. One skin lies over the rump, and another runs from the
    // chest up the neck to the lips. The rug covers the place where the two would meet.
    void Carve(int Idol)
    {
        if(!Ornate)return;
        constexpr double Size=1.55;
        constexpr int Around=16;
        // From the tail to the lips. The rug lies over the cuts from 6 to 17, the neck goes up
        // from 23 to 31, and the eye is by 35.
        static constexpr FGirth Body[]={
            {-90.4,47,-90.4,47,0},{-90,55.5,-90.8,33,12,-4.6},{-86.5,60.8,-87,22,20.5,-4.4,.08},{-80,66.7,-80,15,25.5,-2.4,.12},{-71,72.8,-71,9.5,28.5,-.8,.12},
            {-61.5,77.4,-61.5,6,31,0,.08},{-52,80.8,-52,4.3,33.4},{-46,82.3,-46,3.7,34.7},{-39,83.6,-39,2.4,35.9},{-32,84.6,-32,1.4,36.8},{-25,85.3,-25,.7,37.4},
            {-14,85.8,-14,.2,37.9},{-2,86,-2,0,38},{9,86,9,0,38},{16,85.9,16,.1,38},{23,85.8,23,.2,37.8},{30,85.5,30,.5,37.5},{36,85.1,36,.9,37},
            {44,84.2,44,1.8,35.4},{53,82.6,53,3.4,32.5,0,.08},{62.5,79.6,63,6.2,30,0,.14},{72,76,73.5,11,27.5,0,.16},{81,73.2,85,18.5,24.6,0,.14},
            {89,72,97,28,21,0,.08},{96,74.2,109,38.5,18.2},{101.5,80.2,120.5,51,16.5},{105.6,89.6,129.5,66.5,15.2},{108.8,102,135,85,14},{111,116,137.3,104,13},
            {112.3,130,138,122,12.3},{112.9,142,138.4,136.4,12},{113.2,152.5,139.6,141.4,12},{115,161,142.4,142,12.3},{120,166.6,145.4,141.8,12.6},
            {127.6,168.9,148.4,141.3,12.7},{136,168,151.4,140.9,12.2},{144.5,164.6,155,140.8,11,0,.1},{153,160.6,159.4,140.8,9.6,0,.14},{161.5,157.3,164.4,140.8,8.9,0,.14},
            {169,154.6,169.6,140.2,9.1,0,.1},{175,151,174,139.4,8.2,.4},{178.2,146.4,177,140,5.4,1.2},{178.4,142.6,178.4,142.6,0}};
        // The haunch, the knee under the rug, the hip bone, the shoulder and the hollow behind
        // it. Then the cheek, the brow, the socket of the eye, the cheekbone, the side of the
        // nose and the lips.
        static constexpr FMuscle Muscles[]={
            {-64,25,31,35,-.25,8},{-38,21,13,13,0,1.2},{-58,63,11,9,0,1.8},{65,29,24,38,-.3,5.2},{43,40,9,30,-.2,-1.5},
            {134,149,13,9,0,1.5},{136.5,164.2,10,4.8,0,2.6},{139.6,158,8,5,0,-2.4},{151,152.4,11,5,0,1.1},{160.5,151,7,5,0,-.9},{170.5,145.5,8,6,0,1.5}};
        auto& Mesh=Kit.Art(Idol);
        auto On=[&](double X,double Y,double Z){return V(322.+Size*X,120.+Size*Y,84.+Size*Z);};
        auto Skin=[&](double T,double A,double Proud=0.)
        {
            const V P=Hide(Body,Muscles,T,A,Proud);
            return On(P.X,P.Y,P.Z);
        };
        // A piece of its own, on the middle of the statue.
        auto Limb=[&](std::initializer_list<FCut> Cuts,int Sides)
        {
            TArray<FCut,TInlineAllocator<16>> Laid;
            for(const FCut& Cut:Cuts)Laid.Add({On(Cut.At.X,0,Cut.At.Z),Cut.Wide*Size,Cut.Deep*Size,Cut.Paint});
            Grown(Mesh,Laid,V(0,1,0),Sides,.6);
        };
        const Tone Dusk=Blend(Sand,Terra,.45);
        // Both skins darken where they go in under the rug.
        const int Rump=Mesh.P.Num();
        Weave(Mesh,7,Around,[&](int J,int K){return Skin(J,K*Tau/Around);},[&](int J,int){return Lit(Sand,J<6?1.:J<7?.76:.5);});
        Weather(Mesh,Rump,.56);
        const int Chest=Mesh.P.Num();
        Weave(Mesh,25,Around,[&](int J,int K){return Skin(17+J,K*Tau/Around);},[&](int J,int K)
            {
                // The wool is darker down the throat, and the lips are darkest.
                const double Throat=J>6 && J<15?FMath::Clamp(-.2-1.2*cos(K*Tau/Around),0.,.8):0.;
                return J==25?Umber:Lit(Blend(Blend(Sand,Dusk,Throat),Terra,(J-20)/3.),J==0?.66:J==24?.84:1.);
            });
        Weather(Mesh,Chest,.56);
        // The hump stands in a stuffed ring, which sags to the rug at either side of it.
        Limb({{V(-11,0,88),23,33,Lit(Sand,.7)},{V(-12.5,0,100),19.5,27.5,Sand},{V(-13.7,0,109),14.8,20.4,Gleam(Sand)},{V(-14.7,0,115.4),9.4,12.8,Gleam(Sand,.25)},
            {V(-15.2,0,119.4),4.2,5.6,Gleam(Sand,.35)},{V(-15.4,0,120.6),0,0,Gleam(Sand,.4)}},14);
        const int Pad=Mesh.P.Num();
        Weave(Mesh,4,Around,[&](int J,int K)
            {
                static constexpr double Roll[][3]={{85.,29.,20.},{87.,36.2,26.4},{90.5,37.6,27.8},{94.,35.,25.4},{96.,26.,18.}};
                const V Ray=Compass(-K*Tau/Around);
                return On(Ray.X*Roll[J][1]-11.2,Ray.Y*Roll[J][2],Roll[J][0]-6.5*Ray.Y*Ray.Y);
            },[&](int J,int){return J==2?Gleam(Madder,.14):Lit(Madder,J==0?.5:J==4?.6:1.);});
        Weather(Mesh,Pad,.6);
        // The folded legs, from the elbow and from the hock to the toes. A foot is cloven, and
        // its two toes run on past the cleft between them.
        static constexpr FGirth Fore[]={
            {41,9,41,9,0},{44,16.2,43.5,1.2,6.6},{54,18,54,.4,8.4},{68,17,68,.6,8},{80,14.8,80,.8,6.9},{87.5,15.6,88,.4,7.5},{95,13.2,95,.9,5.9},
            {103,12.2,103,.8,6.1},{110.5,12,110,0,8.3,.5},{117,9.6,116.4,-.3,9,2.2},{120.4,5.4,119.8,.2,7,3.2},{119.2,2.6,119.2,2.6,0}};
        static constexpr FGirth Hind[]={
            {-95.5,7,-95.5,7,0},{-93,12.6,-92.6,1,5.4},{-85,14.4,-85,.4,7},{-72,12.8,-72,.6,6},{-56,12.2,-56,.6,5.5},{-42,12.4,-42,.6,6},
            {-33,12,-33.4,.1,8,.4},{-26.4,9.8,-27,-.3,8.7,2},{-22.6,5.6,-23.2,.2,6.8,3},{-23.8,2.6,-23.8,2.6,0}};
        auto Leg=[&](TConstArrayView<FGirth> Cuts,double Aside)
        {
            const int First=Mesh.P.Num();
            Weave(Mesh,Cuts.Num()-1,12,[&](int J,int K)
                {
                    const V P=Hide(Cuts,{},J,K*Tau/12.);
                    return On(P.X,Aside+P.Y,P.Z-(K?0.:.9*Cuts[J].Lobe));
                },[&](int J,int)
                {
                    const int Left=Cuts.Num()-1-J;
                    return Left<2?Blend(Terra,Umber,.7):Left<4?Terra:Left<6?Dusk:Sand;
                });
            Weather(Mesh,First,.6);
        };
        // The lower jaw closes the mouth from below. The lip hangs over it a little.
        Limb({{V(134,0,147),0,0,Sand},{V(139,0,145.4),9.4,5.4,Lit(Sand,.8)},{V(148,0,143),8.8,5,Lit(Sand,.84)},{V(158,0,140.4),7.1,4,Dusk},{V(166,0,138.8),6.2,3.4,Terra},
            {V(171.5,0,138.4),5.4,3,Terra},{V(174.4,0,139),0,0,Umber}},8);
        Limb({{V(-82,0,54),3.4,3.4,Sand},{V(-90,0,50),3.2,3.2,Dusk},{V(-95,0,40),2.7,2.7,Dusk},{V(-96.5,0,28),2.5,2.5,Dusk},{V(-96,0,19),4.6,4.6,Terra},{V(-95,0,10),3.6,3.6,Umber},{V(-94,0,4),0,0,Umber}},6);
        // The rug follows the flesh under it, from hem to hem over the back. Its bands of dye
        // meet in clean lines, where a row is laid twice.
        static constexpr double Web[][3]={{5.9,-1.4,0},{6,1.8,0},{7,2.4,0},{8,2.4,0},{8,2.4,1},{9,2.4,1},{10,2.4,1},{10,2.4,2},{11,2.4,2},
            {12,2.4,2},{13,2.4,2},{13,2.4,1},{14,2.4,1},{15,2.4,1},{15,2.4,0},{16,2.4,0},{17,1.8,0},{17.13,-1.4,0}};
        constexpr double Hem=2.1;
        const int Rug=Mesh.P.Num();
        Weave(Mesh,17,14,[&](int J,int K){return Skin(Web[J][0],Hem*(K/7.-1.),Web[J][1]);},
            [&](int J,int){return Lit(Web[J][2]<1.?Madder:Web[J][2]<2.?Saffron:Cobalt,J%17?1.:.5);},Lift(1.));
        Weather(Mesh,Rug,.56);
        // A strap lies round the neck or the head like another skin. It is rounded, turns in at
        // both edges, and hangs below the jaw by Drop.
        auto Strap=[&](double T,double Half,int Rows,double Proud,double Drop,const Tone& Dye)
        {
            const int First=Mesh.P.Num();
            Weave(Mesh,Rows,Around,[&](int J,int K)
                {
                    const double U=2.*J/Rows-1.,A=K*Tau/Around;
                    const V P=Hide(Body,Muscles,T+U*Half,A,Proud*(1.25*(1.-U*U*U*U)-.25));
                    return On(P.X,P.Y,P.Z+Drop*FMath::Min(0.,cos(A)));
                },[&](int J,int){return J%Rows?Dye:Lit(Dye,.66);});
            Weather(Mesh,First,.62);
        };
        // The collar with its bell, the crown of the halter behind the ears and the noseband.
        Strap(26.9,.5,4,3.6,0,Saffron);
        Strap(32.5,.36,3,1.9,4,Madder);
        Strap(37,.62,3,2,5.6,Madder);
        Thrown(Idol,On(138,0,64.2),{{3.6,0,Soot},{1.4,8,Soot},{0,9.4,Lit(Brass,.6)},{1.8,10.4,Brass},{7.5,7.8,Brass},{15,5.8,Gleam(Brass,.3)},{20,2.6,Brass},{22,0,Brass}},10);
        const Tone Pupil(Night.Color,.16f,.04f);
        for(const double E:{-1.,1.})
        {
            Leg(Fore,E*24);
            Leg(Hind,E*32.5);
            // The belly lies in the shade behind the fringe. One tooth hangs from each fold of the hem.
            Weave(Mesh,3,2,[&](int J,int K){return Skin(6.+4.*J,E*(1.95+.46*K),-.6);},[&](int,int K){return Lit(Sand,.54-.1*K);},V(0,E,-1));
            for(int J=6;J<17;++J)for(int I=0,Teeth=J>9 && J<13?2:1;I<Teeth;++I)
            {
                const V P0=Skin(J+double(I)/Teeth,E*Hem,2.4),P1=Skin(J+double(I+1)/Teeth,E*Hem,2.4);
                Chip(Idol,P0,P1,(P0+P1)*.5+V(0,E,-9.6),V(0,E,0),Lit(Saffron,.74),Cream);
            }
            // An eye of polished stone. A mark on a lid is a cut, an angle and how far it stands
            // off the skin there. Both lids close where they meet, at the corners of the eye.
            Spun(Idol,Skin(34.65,E*1.33,-.6),{{0,5.7,Soot},{2.9,4.6,Pupil},{4.9,0,Pupil}},8,1.,FQuat::FindBetweenNormals(V::UpVector,V(.16,E,.06).GetSafeNormal()));
            auto Lid=[&](std::initializer_list<V> Marks,double Thick,const Tone& Paint,int Sides)
            {
                TArray<FCut,TInlineAllocator<16>> Rim;
                for(const V& Mark:Marks)
                {
                    const double Full=Mark.Z>0.?Thick*Size:0.;
                    Rim.Add({Skin(Mark.X,E*Mark.Y,Mark.Z),1.25*Full,Full,Paint});
                }
                Grown(Mesh,Rim,V(0,1,0),Sides);
            };
            Lid({V(33.95,1.4,0),V(34.4,1.15,1.6),V(35,1.01,1.9),V(35.3,1.15,1.6),V(35.15,1.4,0)},1.6,Dusk,5);
            Lid({V(33.95,1.4,0),V(33.95,1.57,1.1),V(34.45,1.6,1.3),V(35.15,1.4,0)},1.1,Lit(Sand,.9),4);
            // The slit of a nostril, along the upper side of the lips.
            TArray<FCut,TInlineAllocator<16>> Nostril;
            for(const V& Mark:{V(38.9,.87,0),V(39.3,.95,1.1),V(39.8,1.03,1.3),V(40.4,1.13,0)})
                Nostril.Add({Skin(Mark.X,E*Mark.Y,.1),Mark.Z*Size,.5*Mark.Z*Size,Soot});
            Grown(Mesh,Nostril,V(0,0,1),4);
            // An ear is a leaf, folded round a dark hollow that looks ahead and out.
            const V Axis=V(-.353,E*.27,.894).GetSafeNormal(),Open=(V(.78,E*.62,.12)-Axis*(V(.78,E*.62,.12)|Axis)).GetSafeNormal(),Side=Open^Axis;
            const int Ear=Mesh.P.Num();
            Weave(Mesh,4,6,[&](int J,int K)
                {
                    static constexpr double Taper[][2]={{0.,2.5},{5.4,4.},{11.4,4.},{16.6,2.5},{20.4,0.}};
                    const double A=K*Tau/6.;
                    const V P=V(123.4,E*7.8,162.4)+Axis*Taper[J][0]+(Open*(.72*cos(A))+Side*sin(A))*(Taper[J][1]*(K?1.:-.3));
                    return On(P.X,P.Y,P.Z);
                },[&](int J,int K){return Lit(J<3?Sand:Dusk,K?1.:.42);});
            Weather(Mesh,Ear,.66);
            // A strap runs down the cheek from the crown to the noseband, and a stud holds it.
            Weave(Mesh,4,1,[&](int J,int I){return Skin(32.6+1.02*J,E*(1.86+.24*I),J%4?1.9:.5);},[&](int J,int){return Lit(Madder,J%4?1.:.7);},V(0,E,0));
            const FQuat Outward=FQuat::FindBetweenNormals(V::UpVector,V(0,E,0));
            Spun(Idol,Skin(36.95,E*1.98,1.8)-Lift(2.2*Size),{{0,4.2,Lit(Brass,.6)},{2.2,3.4,Brass},{3.8,0,Gleam(Brass,.4)}},6,1.,Outward);
            // A saddle bag hangs from two straps that go in under the ring. Its flap has a corded
            // edge, and comes down to a gilt boss.
            for(const double T:{10.7,12.3})
                Weave(Mesh,3,1,[&](int J,int I){return Skin(T+.36*(I-.5),E*FMath::Lerp(1.42,.58,J/3.),3.6);},[&](int J,int){return Lit(Cedar,J?1.:.7);},V(0,E,1));
            const int Bag=Mesh.P.Num();
            Weave(Mesh,10,8,[&](int J,int K)
                {
                    // How full it is at each row, and how far up its body the lower rows lie.
                    static constexpr double Full[]={0.,.76,.97,1.,1.,1.08,1.1,1.1,1.05,.84,0.},Low[]={0.,.07,.42,.82,1.};
                    const double Turn=(K-4)*.42,Swing=sin(Turn),Edge=30.+11.*Swing*Swing;
                    const double Z=J<5?FMath::Lerp(16.,Edge,Low[J]):J==5?Edge:J<8?Edge+2.2:J==8?FMath::Lerp(Edge,52.,.62):J==9?50.6:52.4;
                    const double X=-8.+19.*Full[J]*FMath::Sign(Swing)*FMath::Pow(FMath::Abs(Swing),.8);
                    return On(X,E*(38.-2.2*FMath::Max(0,2-J)+13.*Full[J]*FMath::Pow(FMath::Max(0.,cos(Turn)),.7)),Z);
                },[&](int J,int)
                {
                    static constexpr double Light[]={.4,.62,.86,1.,.5,.8,1.,1.,1.12,1.,.8};
                    return Lit(J==5 || J==6?Saffron:Teal,Light[J]);
                },V(0,E,0));
            Weather(Mesh,Bag,.62);
            Spun(Idol,On(-8,E*51.7,33.4),{{0,5.8,Lit(Brass,.6)},{2.4,4.9,Brass},{4.6,0,Gleam(Brass,.4)}},8,1.,Outward);
        }
    }

    // The caravan court. It has cover at the knee, the waist and overhead, and none
    // of it stands in front of a door.
    void Caravan()
    {
        // A pool shallow enough to wade in, with a rim to crouch behind.
        const int Pool=Make(Part::Masonry,{},320);
        for(const bool Far:{false,true})
        {
            const double X=Far?634.:0.,Y=Far?244.:-30.;
            Mass(Pool,V(0,Y,-12),V(660,Y+26.,48),Sand);
            Mass(Pool,V(X,-4,-12),V(X+26.,244,48),Sand);
            Trim(Pool,V(-4,Y-4.,44),V(664,Y+30.,52),Cream);
            Trim(Pool,V(X-4.,0,44),V(X+30.,240,52),Cream);
            Frieze(Pool,Far?North(270):South(-30),2,658,10,38);
            Frieze(Pool,Far?Front(660):Behind(0),-28,268,10,38);
            Plate(Pool,Far?South(244):North(-4),26,634,0,44,.8,Cobalt);
            Plate(Pool,Far?Behind(634):Front(26),-4,244,0,44,.8,Cobalt);
        }
        Pond(Pool,20,640,-10,250,30);
        for(int K=0;K<9;++K)Rhomb(Pool,66.+K*66.,K%2?17.:221.,27,8,30.6,Haze);

        // The camel that gave the well its name. It has knelt here ever since.
        const int Idol=Make(Part::Masonry,{},440);
        Mass(Idol,V(165,40,-12),V(525,200,76),Sand);
        Trim(Idol,V(159,34,72),V(531,206,84),Cream);
        Stop(Idol,V(184,60,76),V(452,180,238));
        Stop(Idol,V(452,92,150),V(566,148,348));
        for(const bool Far:{false,true})
        {
            Frieze(Idol,Far?North(200):South(40),167,523,40,68);
            Frieze(Idol,Far?Front(525):Behind(165),42,198,40,68);
        }
        Carve(Idol);
        for(const double Y:{72.,168.})Spout(Idol,Front(525),Y,60,15,19,28.4);

        // Sails cross the court from terrace to terrace. Two rigs hold them up, and
        // each sail comes down with either of its ends.
        int Rig[2]={};
        for(int K=0;K<2;++K)
        {
            const double Y=K?430.:-350.;
            Rig[K]=Make(Part::Timber,{},240);
            for(const double X:{560.,900.})
            {
                const V Foot(X,Y,0);
                Stop(Rig[K],Foot+V(-10,-10,Sunk),Foot+V(10,10,574));
                // People run past the foot of it and the lowest wrap, so those are the round ones.
                Turned(Rig[K],Foot,-14,574,12.5,9,Cedar,16);
                Thrown(Rig[K],Foot,{{-14,22,Lit(Sand,.6)},{7,21.3,Lit(Sand,.84)},{9.4,20.2,Gleam(Sand)},{27,18.2,Lit(Sand,.94)},{33,16.2,Gleam(Sand)},{35,11,Lit(Sand,.7)}},20);
                for(int J=0;J<3;++J)
                {
                    // Painted wraps, rolled in at both edges.
                    const Tone& Wrap=J==1?Cream:Cobalt;
                    const double Z=150.+J*150.,R=12.9-J*.7;
                    Thrown(Rig[K],Foot,{{Z,R-2.6,Lit(Wrap,.6)},{Z+2.4,R,Wrap},{Z+23.6,R-.1,Gleam(Wrap)},{Z+26.,R-2.8,Lit(Wrap,.6)}},J?12:20);
                }
                Finial(Rig[K],Foot+Lift(572.5),12.5,44);
            }
            Pole(Rig[K],V(536,Y,560),V(924,Y,560),5.5,Walnut,6);
            for(const double X:{652.,808.})Lantern(Rig[K],V(X,Y,554),30,15);
        }
        Sail(SouthRail[2],Rig[0],V(570,-1010,452),V(890,-1010,452),V(570,-350,556),V(890,-350,556),66,Madder,Cream);
        Sail(Rig[0],Rig[1],V(570,-350,556),V(890,-350,556),V(570,430,556),V(890,430,556),92,Cobalt,Cream);
        Sail(Rig[1],NorthRail,V(570,430,556),V(890,430,556),V(570,1010,452),V(890,1010,452),58,Saffron,Cream);

        // Fruit on one stall and brass on the other. Their awnings are nailed to the
        // wall behind them, and go when it goes.
        for(int K=0;K<2;++K)
        {
            const double X=K?960.:590.;
            const int Stall=Counter(V(X,-830,0),104,31,86,K?Cobalt:Madder,K?Saffron:Cream);
            const int Sun=Awning(V(X,-782,0),V(0,1,0),124,218,238,304,false,K?Teal:Saffron,K?Cream:Madder,{SouthYard[3+K]});
            Lantern(Sun,V(X-30.,-884,262),2,12);
            for(int J=0;J<3;++J)
            {
                const V Foot(X-66.+J*66.,-830,86);
                if(K)
                {
                    Jar(Stall,Foot+V(-14,4,0),30.+7.*J,12,J==1?Cobalt:Brass,Brass);
                    Jar(Stall,Foot+V(15,-6,0),21,9,J==1?Brass:Teal,Brass);
                    continue;
                }
                const Tone& Fruit=J==0?Saffron:J==1?Madder:Shoot;
                // A bowl turned from one block, on a foot of its own.
                Spun(Stall,Foot,{{0,17.6,Lit(Cedar,.46)},{1.2,18.9,Cedar},{2.2,18.2,Lit(Cedar,.6)},{4.2,23.2,Lit(Cedar,.84)},{7.4,26.2,Cedar},{9.9,27.6,Gleam(Cedar,.08)},
                    {11.2,27.2,Gleam(Cedar,.3)},{11.1,26.1,Gleam(Cedar,.16)},{9.4,24.8,Lit(Cedar,.7)},{6.2,21.6,Lit(Cedar,.5)},{5,0,Lit(Cedar,.4)}},24);
                for(int I=0;I<7;++I)Orange(Stall,Foot+Compass(I*Tau/6.)*(I<6?14.:0.)+Lift(I<6?13.:23.),9,Fruit,2.3*I+J);
            }
        }
        Bales(V(-190,-226,0),true,78);

        // Two palms drink from the pool, and two more mark the road for strangers.
        Palm(V(-196,424,0),640,-.7,.13,11);
        Palm(V(1118,318,0),560,2.5,.15,23);
        Palm(V(2330,-880,0),600,.7,.14,37);
        Palm(V(2390,760,0),660,-2.6,.12,51);
    }

    // Ten chests, six on the ground and four upstairs. Every walk begins on the
    // sand outside and stops 140 short of its own latch.
    void Sockets()
    {
        // The great hall, straight in through both gates.
        Kit.Chest(V(-1700,-500,0),0,INDEX_NONE,TEXT("Keep"));
        Kit.Walk({V(3100,0,0),V(1655,0,0),V(1250,0,0),V(980,-500,0),V(-820,-500,0),V(-1560,-500,0)});
        // The bath house, from the south road.
        Kit.Chest(V(1130,-1470,0),UE_DOUBLE_PI,INDEX_NONE,TEXT("South wing"));
        Kit.Walk({V(225,-3100,0),V(225,-1300,0),V(700,-1300,0),V(990,-1470,0)});
        // The store, from the caravan gate.
        Kit.Chest(V(-900,1300,0),0,INDEX_NONE,TEXT("North range"));
        Kit.Walk({V(700,3100,0),V(700,1300,0),V(-760,1300,0)});
        // The guardroom under the tower, by the south gallery.
        Kit.Chest(V(1420,-1440,0),0,INDEX_NONE,TEXT("Watchtower"));
        Kit.Walk({V(3100,0,0),V(1675,0,0),V(1675,-1440,0),V(1560,-1440,0)});
        // The long room, from the west postern: up to the north roof and back
        // over the bridge.
        Kit.Chest(V(-1700,-760,One),0,HallDeck[0],TEXT("Keep"));
        Kit.Walk({V(-3100,810,0),V(-800,810,0),V(-560,885,0),V(-440,885,0),V(120,885,One),V(235,885,One),V(235,1130,One),
            V(-930,1130,One),V(-930,-760,One),V(-1560,-760,One)});
        // The store roof, up the flight inside the gate.
        Kit.Chest(V(-560,1420,One),0,RangeDeck[0],TEXT("North range"));
        Kit.Walk({V(3100,0,0),V(1385,0,0),V(1385,440,0),V(1385,1000,One),V(1385,1130,One),V(200,1130,One),V(-200,1420,One),V(-420,1420,One)});
        // The veranda, up through the keep and out over the south terrace. The
        // second way in climbs from the garden.
        Kit.Chest(V(-700,-130,Two),-Quarter,Veranda[1],TEXT("Keep"));
        Kit.Walk({V(-3100,-1180,0),V(-930,-1180,0),V(-930,-1443,0),V(-1000,-1443,0),V(-1560,-1443,One),V(-1700,-1443,One),
            V(-1700,-1180,One),V(-820,-1180,One),V(-130,-1180,One),V(-130,-1420,One),V(-240,-1420,One),V(-800,-1420,Two),
            V(-1000,-1420,Two),V(-1000,-730,Two),V(-700,-730,Two),V(-700,-270,Two)});
        Kit.Walk({V(-3100,810,0),V(-800,810,0),V(-560,885,0),V(-440,885,0),V(120,885,One),V(235,885,One),V(235,1130,One),
            V(-930,1130,One),V(-930,115,One),V(-1060,115,One),V(-1620,115,Two),V(-1760,115,Two),V(-1760,-120,Two),
            V(-1000,-120,Two),V(-1000,-270,Two),V(-700,-270,Two)});
        // The lookout: round the whole front wall, through the tower and up.
        Kit.Chest(V(1700,-1300,Two),UE_DOUBLE_PI,Lookout,TEXT("Watchtower"));
        Kit.Walk({V(3100,0,0),V(1385,0,0),V(1385,440,0),V(1385,1000,One),V(1385,1130,One),V(1605,1130,One),V(1605,-860,One),
            V(1675,-930,One),V(1675,-1180,One),V(1228,-1180,One),V(580,-1180,One),V(580,-1420,One),V(690,-1420,One),
            V(1250,-1420,Two),V(1400,-1420,Two),V(1560,-1300,Two)});
        // The dye works, off the blue alley.
        Kit.Chest(V(-640,-1400,0),0,INDEX_NONE,TEXT("South wing"));
        Kit.Walk({V(225,-3100,0),V(225,-1300,0),V(-300,-1300,0),V(-500,-1400,0)});
        // The armoury under the gun deck, by the dark gallery.
        Kit.Chest(V(1420,1440,0),0,INDEX_NONE,TEXT("Bastion"));
        Kit.Walk({V(3100,0,0),V(1675,0,0),V(1675,1440,0),V(1560,1440,0)});
    }

    // From the ground up. Nothing may rest on a part that is not built yet.
    void Build()
    {
        Gate();
        Tower();
        SouthWing();
        Keep();
        Upper();
        Roof();
        NorthRange();
        Bastion();
        Caravan();
        Sockets();
    }
};
}

void Miraj(FNightLandscape& Site,FVector Origin,double Yaw)
{
    MirajArt::FKsar(Site,Origin,Yaw).Build();
}
}
