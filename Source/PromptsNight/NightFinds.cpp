#include "NightStructure.h"
#include "NightAtlas.h"
#include "Misc/App.h"

// Once a year the lantern parade walks right round the island, and it never
// gets home with everything it set out with. These are the things it left in
// the open fields, and what the neighbours have made of them since.
//
// They share one hand. Each has a single big glazed or lacquered shape, hard
// inlaid bands, one warm accent and one part that the sea wind can move. Each
// is also honest cover, so the shape is drawn around its colliders.
//
// Panels, supports and colliders are laid first and alike on every machine.
// Nothing before the Painting guard may depend on whether there is a screen.
namespace NightFinds
{
namespace FindArt
{
using V=FVector;
using V2=FVector2D;
using Q=FQuat;
using Tint=FLinearColor;
using Coat=Reef::FPaint;
using FMesh=Reef::FReefMesh;
using EPart=ENightPart;

constexpr double Lap=UE_DOUBLE_TWO_PI,Quarter=UE_DOUBLE_HALF_PI;
// Every body runs this deep, below the lowest corner of its own ground.
constexpr double Buried=-70.;
constexpr uint32 Cream=0xffefd2,Brass=0xf0b04a,Vermilion=0xdb4330,Cobalt=0x2858b0,Plum=0x4a2c50,Soot=0x2b2137;

// ---- Colour. Alpha is light in these materials, so a dye starts with none.

static Tint Hue(uint32 Hex){return Reef::Dye(Hex,0.f);}
static Tint Blend(Tint A,Tint B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
static Tint Dim(Tint A,double K){return Tint(float(A.R*K),float(A.G*K),float(A.B*K),A.A);}
static Coat Glaze(Tint Base,float Rough=.5f,float Metal=0.f,float Glow=0.f)
{
    Base.A=Glow*.25f;
    return Coat(Base,Rough,Metal);
}
static Coat Gilt(float Glow=.12f){return Coat(Brass,.3f,.5f,Glow);}

// ---- Shapes.

// The edge of a rounded plan at one bearing. Square is 2 for an ellipse and
// climbs towards a well worn box.
static V2 Rim(double A,double X,double Y,double Square=2.)
{
    if(X<=0. || Y<=0.)return V2::ZeroVector;
    const double U=cos(A),W=sin(A);
    const double R=pow(pow(FMath::Abs(U)/X,Square)+pow(FMath::Abs(W)/Y,Square),-1./Square);
    return V2(U*R,W*R);
}

// A brush with a frame of its own, so a head or a lid can be drawn round its
// own middle and then set down anywhere on the find.
struct FPen
{
    FMesh& Mesh;
    V Foot;
    Q Pose;
    V At(V P) const {return Foot+Pose.RotateVector(P);}
    FPen Set(V P,Q Twist=Q::Identity) const {return {Mesh,At(P),Pose*Twist};}
    void Box(V Center,V Half,Coat Paint,Q Twist=Q::Identity) const {Mesh.Box(At(Center),Half,Paint,Pose*Twist);}
    void Rod(V From,V To,double Radius,Coat Paint,int Sides=6) const {Mesh.Rod(At(From),At(To),Radius,Paint,Sides);}
    void Ball(V Center,V Half,Coat Paint,int Sides=8,Q Twist=Q::Identity) const {Mesh.Globe(At(Center),Half,Paint,Sides,Pose*Twist);}
    // Lies flat in the pen's own plane until it is twisted.
    void Ring(V Center,double Radius,double Gauge,Coat Paint,Q Twist=Q::Identity,int Steps=18,int Sides=5) const
    {
        Mesh.Hoop(At(Center),Radius,Gauge,Paint,Steps,Sides,Pose*Twist);
    }
};

// Soft shares colour between neighbours. Inlaid keeps soft light but gives each
// cell a hard edge, for marquetry. Cut also flattens each cell to one facet.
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
    TArray<V> At,Out;
    At.Reserve(Ring*(Tall+1));
    for(int J=0;J<=Tall;++J)for(int I=0;I<Ring;++I)At.Add(Pen.At(Shape(I,J)));
    Out.Init(V::ZeroVector,At.Num());
    auto Facing=[&At](int A,int B,int D){return (At[D]-At[A])^(At[B]-At[A]);};
    auto Corners=[Ring](int I,int J)->FCell
    {
        const int Row=J*Ring,Next=(I+1)%Ring;
        return {Row+I,Row+Next,Row+Ring+I,Row+Ring+Next};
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
        // A row drawn together into one point takes one light. The far side is
        // asked, because two neighbours may also meet where a seam closes.
        for(int J:{0,Tall})
        {
            if(!At[J*Ring].Equals(At[J*Ring+Ring/2],.001))continue;
            V Sum=V::ZeroVector;
            for(int I=0;I<Ring;++I)Sum+=Out[J*Ring+I];
            for(int I=0;I<Ring;++I)Out[J*Ring+I]=Sum;
        }
    }
    const int First=M.P.Num();
    if(Look==ELook::Soft)
        for(int J=0;J<=Tall;++J)for(int I=0;I<Ring;++I)
            M.Vertex(At[J*Ring+I],Out[J*Ring+I].GetSafeNormal(1.e-20,V::UpVector),Dye(I,J,I,J));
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
                M.Vertex(At[From],Look==ELook::Cut?Flat:Out[From].GetSafeNormal(1.e-20,V::UpVector),Dye(AtI,AtJ,I,J));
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
// is how far its flutes stand out, as a share of its width, and Shift is how
// far its middle has wandered along Y.
struct FHoop
{
    double Z,X,Y;
    Coat Paint;
    double Wave,Shift;
    FHoop(double Up,double Round,Coat Finish):Z(Up),X(Round),Y(Round),Paint(Finish),Wave(0.),Shift(0.){}
    FHoop(double Up,double Wide,double Long,Coat Finish,double Fold=0.,double Slip=0.)
        :Z(Up),X(Wide),Y(Long),Paint(Finish),Wave(Fold),Shift(Slip){}
};

// A loft, lowest hoop first. The same hoop written twice is a seam, where the
// colour and the light may break. Any point of its side can be asked for by
// bearing and height, so that trim always lies true.
struct FForm
{
    TArray<FHoop,TInlineAllocator<24>> Hoops;
    double Square;
    int Flutes;
    FForm(std::initializer_list<FHoop> Stack,double Corner=2.,int Folds=0):Hoops(Stack),Square(Corner),Flutes(Folds){}

    V Point(int K,double A) const
    {
        const FHoop& H=Hoops[K];
        const V2 P=Rim(A,H.X,H.Y,Square)*(1.+H.Wave*cos(Flutes*A));
        return V(P.X,P.Y+H.Shift,H.Z);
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

// ---- Trim. A Map is any surface given as (U,W) with its outside at U ^ W.

template<class FMap>
static V Skim(const FMap& Map,double U,double W,double Lift)
{
    constexpr double Step=.004;
    const V Out=(Map(U+Step,W)-Map(U-Step,W))^(Map(U,W+Step)-Map(U,W-Step));
    return Map(U,W)+Out.GetSafeNormal(1.e-20)*Lift;
}
// A chip let into a surface, sized in the surface's own units. Every second
// corner is drawn in to Waist, so four make a lozenge and ten make a flower.
template<class FMap>
static void Inlay(const FPen& Pen,const FMap& Map,V2 Mid,V2 Size,int Corners,Coat Paint,double Waist=1.,double Spin=0.,double Lift=1.2)
{
    FMesh& M=Pen.Mesh;
    const int Core=M.P.Num();
    const V Out=Pen.Pose.RotateVector(Skim(Map,Mid.X,Mid.Y,1.)-Map(Mid.X,Mid.Y));
    M.Vertex(Pen.At(Skim(Map,Mid.X,Mid.Y,Lift+.4)),Out,Paint);
    for(int K=0;K<Corners;++K)
    {
        const double A=Spin+Lap*K/Corners,R=K%2?Waist:1.;
        M.Vertex(Pen.At(Skim(Map,Mid.X+Size.X*R*cos(A),Mid.Y+Size.Y*R*sin(A),Lift)),Out,Paint);
    }
    for(int K=0;K<Corners;++K)M.Tri(Core,Core+1+(K+1)%Corners,Core+1+K);
}
// A line of colour along a surface. Half is its reach to either side.
template<class FMap,class FTrack>
static void Stripe(const FPen& Pen,const FMap& Map,const FTrack& Track,V2 Half,int Steps,Coat Paint,double Lift=1.)
{
    const V2 Run=Track(1./Steps)-Track(0.);
    const double Hand=Half.X*Run.Y-Half.Y*Run.X<0.?-1.:1.;
    Skin(Pen,1,Steps,false,[&](int I,int J)
    {
        const V2 P=Track(double(J)/Steps)+Half*(I?Hand:-Hand);
        return Skim(Map,P.X,P.Y,Lift);
    },[&](int,int,int,int){return Paint;});
}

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
// towards the plane that Face looks out of, which makes a paddle or a strap.
template<class FPath,class FGirth,class FDye>
static void Limb(const FPen& Pen,int Steps,int Sides,const FPath& Path,const FGirth& Girth,const FDye& Dye,
                 V Face=V::UpVector,double Flat=1.,ELook Look=ELook::Soft)
{
    TArray<V,TInlineAllocator<32>> Spine,Side;
    for(int J=0;J<=Steps;++J)Spine.Add(Path(double(J)/Steps));
    auto Along=[&](int J){return (Spine[FMath::Min(J+1,Steps)]-Spine[FMath::Max(J-1,0)]).GetSafeNormal();};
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
    },[&](int,int J,int,int){return Dye(double(J)/Steps);},Look);
}
static void Cord(const FPen& Pen,const FWay& Path,double Radius,Coat Paint,int Steps=8,int Sides=4)
{
    Limb(Pen,Steps,Sides,Path,[Radius](double){return Radius;},[&](double){return Paint;});
}
// One of the eight corners of a block whose upright arrises are planed off.
static V2 Planed(int I,double X,double Y,double Plane)
{
    constexpr double AcrossX[]={1.,1.,1.,-1.,-1.,-1.,-1.,1.},AcrossY[]={-1.,1.,1.,1.,1.,-1.,-1.,-1.};
    const bool Broad=I%4<2;
    return V2(AcrossX[I]*(Broad?X:X-Plane),AcrossY[I]*(Broad?Y-Plane:Y));
}
// A block planed on every arris, which is what catches the sun on joinery.
static void Slab(const FPen& Pen,V Center,V Half,double Plane,Coat Paint,Q Twist=Q::Identity)
{
    const double Level[]={-Half.Z,-Half.Z,Plane-Half.Z,Half.Z-Plane,Half.Z,Half.Z};
    const Coat Worn(Dim(Paint.Color,1.28),Paint.Rough,Paint.Metal);
    Skin(Pen.Set(Center,Twist),8,5,true,[&](int I,int J)
    {
        if(J==0 || J==5)return V(0.,0.,Level[J]);
        const double In=J==1 || J==4?Plane:0.;
        const V2 P=Planed(I,Half.X-In,Half.Y-In,Plane-In);
        return V(P.X,P.Y,Level[J]);
    },[&](int,int,int Col,int Row){return Row==1 || Row==3 || Col%2?Worn:Paint;},ELook::Cut);
}

// A six sided crystal standing on its pen and leaning along Way.
static void Spar(const FPen& Pen,V Foot,V Way,double Radius,double Length,Tint Root,Tint Tip,float Glow=.15f)
{
    const Coat Low=Glaze(Root,.08f,.05f,Glow),Mid=Glaze(Blend(Root,Tip,.65),.07f,.05f,Glow*.8f),High=Glaze(Tip,.06f,.05f,Glow);
    const FForm Shape({{0.,Radius*.84,Low},{Length-Radius*1.5,Radius,Mid},{Length-Radius*.4,Radius*.44,High},{Length,0.,High}});
    Shape.Draw(Pen.Set(Foot,Q::FindBetweenNormals(V::UpVector,Way.GetSafeNormal())),6,ELook::Cut);
}

// ---- The place itself.

struct FSpot
{
    FNightBuild& Kit;
    const double Damp;
    const Tint Earth,Silt;      // the painted ground, and the same soil in the wet
    const V Breeze;             // the sea wind, seen from this heading
    const bool Painting;
    TArray<int,TInlineAllocator<4>> Parts;

    FSpot(FNightBuild& Build,float Wet,Tint Soil)
        :Kit(Build),Damp(FMath::Clamp(double(Wet),0.,1.)),Earth(Soil.R,Soil.G,Soil.B,0.f),
         Silt(Dim(Blend(Earth,Hue(0x5a4866),.16+.14*Damp),.78-.2*Damp)),
         Breeze(Build.Heading.UnrotateVector(V(.912,.41,0.))),Painting(FApp::CanEverRender()){}

    int Part(EPart Type,int Strength,int Under=INDEX_NONE)
    {
        const int Id=Kit.Panel(Type,Strength);
        if(Under!=INDEX_NONE)Kit.RestOn(Id,Under);
        Parts.Add(Id);
        return Id;
    }
    // Cover is written by its floor and its top, the two heights a crouching
    // player cares about. It always stands square.
    void Cover(int Id,double X,double Y,double Deep,double Wide,double Floor,double Top) const
    {
        Kit.Block(Id,V(X,Y,(Floor+Top)*.5),V(Deep,Wide,(Top-Floor)*.5));
    }
    // The real ground under a local point. The limit only matters on a test
    // bench, where a find may stand far off the island's own surface.
    double Ground(double X,double Y) const
    {
        const V P=Kit.At(V(X,Y,0.));
        return FMath::Clamp(NightReach::Height(P.X,P.Y)-Kit.Origin.Z,-64.,64.);
    }
    FPen Pen(int Id,V Foot=V::ZeroVector,Q Pose=Q::Identity) const {return {Kit.Art(Id),Kit.At(Foot),Kit.Turn(Pose)};}
    // Cloth reads its roughness as sway: 0 where it is tied, up to 1 where loose.
    FPen Cloth(int Id) const {return {Kit.Ribbon(Id),Kit.Origin,Kit.Turn()};}
    void Lamp(int Id,V Heart,double Radius,uint32 Dye=0xff8a3c) const {Kit.WorldWick(Id,Kit.At(Heart),Radius,Dye,10);}

    void Streamer(int Id,V Root,double Length,double Width,Tint Near,Tint Far,double Droop=.35,double Veer=0.) const
    {
        const V Flow=Breeze*cos(Veer)+(V::UpVector^Breeze)*sin(Veer),Aside=V::UpVector^Flow;
        Skin(Cloth(Id),1,9,false,[&](int I,int J)
        {
            const double T=J/9.,Curl=.4+1.3*T*sin(5.2*T+Veer);
            const V Wide=V::UpVector*cos(Curl)+Aside*sin(Curl);
            return Root+Flow*(Length*T)+V::UpVector*(5.*T*sin(7.*T)-Droop*Length*T*T)+Wide*((I-.5)*Width*(1.-.35*T));
        },[&](int,int J,int,int){return Coat(Blend(Near,Far,J/9.),.02f+.08f*J);});
    }
    // A spill of something dry: a low cone on the real ground. Dye is asked for
    // a bearing and for how far out it lies.
    template<class FDye>
    void Heap(int Id,V2 Mid,V2 Size,double Tall,const FDye& Dye) const
    {
        const double Core=Ground(Mid.X,Mid.Y);
        constexpr double Out[]={1.,.76,.47,.2,0.},Up[]={-.12,.15,.5,.86,1.};
        Skin(Pen(Id),24,4,true,[&](int I,int J)
        {
            const double A=Lap*I/24.,R=Out[J]*(1.+.09*sin(3.*A+.07*Mid.X)+.05*cos(5.*A));
            const double X=Mid.X+Size.X*R*cos(A),Y=Mid.Y+Size.Y*R*sin(A);
            return V(X,Y,FMath::Lerp(Core,Ground(X,Y),Out[J])+Tall*Up[J]);
        },[&](int,int J,int Col,int){return Dye(Lap*(Col+.5)/24.,Out[J]);},ELook::Inlaid);
    }
    // Soil drifts against anything heavy. It follows the real ground, runs out
    // just under the lawn and lies deeper on the side that faces the wind.
    void Bank(int Id,V2 Mid,V2 Body,double Square,double Rise,double Skirt) const
    {
        const double Windward=atan2(-Breeze.Y,-Breeze.X);
        Skin(Pen(Id),28,3,true,[&](int I,int J)
        {
            const double A=Lap*I/28.,Lean=.5+.5*cos(A-Windward);
            const double Far=Skirt*(.66+.34*Lean+.13*sin(3.*A+Mid.Y)),High=Rise*(.72+.28*Lean);
            const double Out=J==0?Far:J==1?Far*.4:J==2?3.:-18.,Up=J==0?-5.:J==1?High*.42:J==2?High:High+2.;
            const V2 P=Mid+Rim(A,Body.X+Out,Body.Y+Out,Square);
            return V(P.X,P.Y,Ground(P.X,P.Y)+Up);
        },[&](int,int J,int,int){return Glaze(J==0?Earth:Blend(Dim(Earth,1.06),Silt,(J-1)*.42),.92f);});
    }
    // Salt grows wherever something stands still on the flats. Shin high at most.
    void Crust(int Id,std::initializer_list<V> Knees) const
    {
        const FPen P=Pen(Id);
        int K=0;
        for(const V& Knee:Knees)    // X and Y, then the length of the longest
        {
            const V Out=V(Knee.X,Knee.Y,0.).GetSafeNormal(),Aside=V::UpVector^Out;
            const V Foot(Knee.X,Knee.Y,Ground(Knee.X,Knee.Y)-6.);
            const Tint Root=Blend(Hue(0x9fdfe0),Earth,.35),Tip=K%2?Hue(0xf7f3ff):Hue(0xe6fffb);
            Spar(P,Foot,V::UpVector+Out*.3,Knee.Z*.22,Knee.Z,Root,Tip);
            Spar(P,Foot+Aside*(Knee.Z*.3),V::UpVector+Out*.4+Aside*.6,Knee.Z*.16,Knee.Z*.68,Root,Tip);
            Spar(P,Foot-Aside*(Knee.Z*.26),V::UpVector+Out*.2-Aside*.7,Knee.Z*.14,Knee.Z*.54,Root,Tip);
            ++K;
        }
    }
    // Beds a finished find in its field. Light falls away towards the ground, and
    // the lowest hand of every piece takes on the colour and grain of the soil.
    // Whatever is drawn after this stays clean.
    void Bed(int Id,V2 Mid,V2 Body,double Square,double Rise,double Skirt) const
    {
        const double Tide=24.+16.*Damp;
        for(int Each:Parts)
        {
            FMesh& M=Kit.Art(Each);
            for(int K=0;K<M.P.Num();++K)
            {
                const V Local=M.P[K]-Kit.Origin;
                const double Floor=FMath::Clamp(NightReach::Height(M.P[K].X,M.P[K].Y)-Kit.Origin.Z,-64.,64.),Above=Local.Z-Floor;
                const double Day=.8+.24*FMath::SmoothStep(0.,170.,Above);
                const double Grime=.74*FMath::Square(1.-FMath::Clamp(Above/Tide,0.,1.));
                const float Glow=M.Colors[K].A;
                M.Colors[K]=Blend(Dim(M.Colors[K],Day),Silt,Grime);
                M.Colors[K].A=Glow;
                M.UV[K].X=FMath::Lerp(M.UV[K].X,.92-.4*Damp,Grime);
                M.UV[K].Y*=1.-Grime;
            }
        }
        Bank(Id,Mid,Body,Square,Rise,Skirt);
    }
};

// ---- Closer work, for the finds that hold up to a look from arm's length.

static Coat Between(const Coat& A,const Coat& B,double T)
{
    const float K=float(FMath::Clamp(T,0.,1.));
    return Coat(Blend(A.Color,B.Color,T),FMath::Lerp(A.Rough,B.Rough,K),FMath::Lerp(A.Metal,B.Metal,K));
}
// The bearing of one column on a rounded plan. Columns gather where the plan
// turns its corners and thin out along its sides, which are nearly flat.
static double Bearing(int I,int Count,double X,double Y,double Square)
{
    const double T=Lap*I/Count,U=cos(T),W=sin(T),K=2./Square;
    return atan2(Y*FMath::Sign(W)*pow(FMath::Abs(W),K),X*FMath::Sign(U)*pow(FMath::Abs(U),K));
}
// Draws a loft on those bearings, set for its broadest hoop. A lower Gather
// spreads the columns out again, for a body whose folds need them everywhere.
// Its seams, and all the trim that asks it for a place, stay where they were.
static void Mould(const FPen& Pen,const FForm& Form,int Count,double Gather=1.)
{
    double X=1.,Y=1.;
    for(const FHoop& H:Form.Hoops)if(H.X*H.Y>X*Y){X=H.X;Y=H.Y;}
    auto Turn=[&](int I)
    {
        const double Even=Lap*I/Count;
        return Even+Gather*FMath::UnwindRadians(Bearing(I,Count,X,Y,Form.Square)-Even);
    };
    for(int Start=0;Start+1<Form.Hoops.Num();)
    {
        int Stop=Start+1;
        while(Stop+1<Form.Hoops.Num() && !Form.Seam(Stop))++Stop;
        Skin(Pen,Count,Stop-Start,true,[&](int I,int J){return Form.Point(Start+J,Turn(I));},
            [&](int,int J,int,int){return Form.Hoops[Start+J].Paint;});
        Start=Stop+1;
    }
}
// Two rows that lie on one line, because the paint changes there, share their light. They
// keep their own where the shape itself turns a corner. Low is the first of Count corners in
// the lower row, and the upper row comes straight after it.
static void Fuse(FMesh& M,int Low,int Count)
{
    for(int K=Low;K<Low+Count;++K)
    {
        V& Lower=M.N[K];
        V& Upper=M.N[K+Count];
        if((Lower|Upper)<.82)continue;
        Lower=(Lower+Upper).GetSafeNormal();
        Upper=Lower;
    }
}
// Fired ware: a loft like that of Mould, in one light from its foot to its lip however many
// glazes it wears. Without a Gather its columns are even, as on anything thrown round.
static void Fired(const FPen& Pen,const FForm& Form,int Count,double Gather=0.)
{
    const int First=Pen.Mesh.P.Num();
    Mould(Pen,Form,Count,Gather);
    // Every hoop has been laid once and in order, so its row is easy to find.
    for(int K=0;K+1<Form.Hoops.Num();++K)
        if(Form.Seam(K))Fuse(Pen.Mesh,First+K*Count,Count);
}
// The half of a bead that shows. Its back is let into whatever carries it. Size
// is its reach upright and across, for a bead that looks out level.
static void Boss(const FPen& Pen,V Seat,V Way,V2 Size,double Proud,Coat Low,Coat High,int Sides=12)
{
    FForm({{-.3*Proud,.97*Size.X,.97*Size.Y,Low},{.38*Proud,.92*Size.X,.92*Size.Y,Low},{.8*Proud,.6*Size.X,.6*Size.Y,High},{Proud,0,0,High}})
        .Draw(Pen.Set(Seat,FRotationMatrix::MakeFromZX(Way,V::UpVector).ToQuat()),Sides);
}
// Winds the strands of a rope round whatever was drawn from First on, light and
// dark by turns. The rope needs an even number of sides, and of steps if it is
// closed into a ring.
static void Twine(FMesh& M,int First,int Sides)
{
    for(int K=First;K<M.P.Num();++K)
        M.Colors[K]=Dim(M.Colors[K],((K-First)/Sides+(K-First)%Sides)%2?1.18:.64);
}
static void Rope(const FPen& Pen,const FWay& Path,double Radius,Coat Paint,int Steps,int Sides=4)
{
    const int First=Pen.Mesh.P.Num();
    Cord(Pen,Path,Radius,Paint,Steps,Sides);
    Twine(Pen.Mesh,First,Sides);
}
// A blossom let into a surface. Its petals are round and slightly full, and shade
// off toward the heart. Radius is in centimetres whatever the surface counts in,
// so it stays round at a corner. Crown is how far its middle stands up.
template<class FMap>
static void Floret(const FPen& Pen,const FMap& Map,V2 Mid,double Radius,Coat Petal,Coat Heart,double Spin,double Lift,
                   double Crown=.8,int Petals=5)
{
    constexpr double Step=.004;
    const V2 Size(2.*Step*Radius/V::Dist(Map(Mid.X+Step,Mid.Y),Map(Mid.X-Step,Mid.Y)),
                  2.*Step*Radius/V::Dist(Map(Mid.X,Mid.Y+Step),Map(Mid.X,Mid.Y-Step)));
    FMesh& M=Pen.Mesh;
    const V Eye=Skim(Map,Mid.X,Mid.Y,Lift+Crown),Out=(Skim(Map,Mid.X,Mid.Y,Lift+Crown+1.)-Eye).GetSafeNormal();
    const int Core=M.P.Num(),Corners=6*Petals;
    M.Vertex(Pen.At(Eye),Pen.Pose.RotateVector(Out),Between(Petal,Heart,.4));
    for(int K=0;K<Corners;++K)
    {
        const double A=Spin+Lap*K/Corners,Full=pow(FMath::Abs(sin(UE_DOUBLE_PI*K/6.)),.55),R=.55+.45*Full;
        const V P=Skim(Map,Mid.X+Size.X*R*cos(A),Mid.Y+Size.Y*R*sin(A),Lift);
        M.Vertex(Pen.At(P),Pen.Pose.RotateVector((Out+(P-Eye).GetSafeNormal()*.32).GetSafeNormal()),Between(Between(Petal,Heart,.22),Petal,Full));
    }
    for(int K=0;K<Corners;++K)M.Tri(Core,Core+1+(K+1)%Corners,Core+1+K);
    Inlay(Pen,Map,Mid,Size*.3,10,Heart,1.,Spin,Lift+.75*Crown+.8);
}
// A chip like Inlay, but fired into the glaze, so it takes the same light as the
// surface round it. Its colour pools in the middle.
template<class FMap>
static void Enamel(const FPen& Pen,const FMap& Map,V2 Mid,V2 Size,int Corners,Coat Edge,Coat Heart,double Waist,double Lift)
{
    FMesh& M=Pen.Mesh;
    const int Core=M.P.Num();
    auto Put=[&](double U,double W,double Up,const Coat& Paint)
    {
        const V P=Skim(Map,U,W,Up);
        M.Vertex(Pen.At(P),Pen.Pose.RotateVector((Skim(Map,U,W,Up+1.)-P).GetSafeNormal()),Paint);
    };
    Put(Mid.X,Mid.Y,Lift+.5,Heart);
    for(int K=0;K<Corners;++K)
    {
        const double A=Lap*K/Corners,R=K%2?Waist:1.;
        Put(Mid.X+Size.X*R*cos(A),Mid.Y+Size.Y*R*sin(A),Lift,Edge);
    }
    for(int K=0;K<Corners;++K)M.Tri(Core,Core+1+(K+1)%Corners,Core+1+K);
}
// A rounded bead along a surface: a hem, a welt or a mended crack. Half is its
// reach to either side. It thins to a point over Taper, a share of its length.
template<class FMap,class FTrack>
static void Welt(const FPen& Pen,const FMap& Map,const FTrack& Track,V2 Half,int Steps,double Proud,Coat Low,Coat High,double Taper=0.)
{
    const V2 Run=Track(1./Steps)-Track(0.);
    const double Hand=Half.X*Run.Y-Half.Y*Run.X<0.?-1.:1.;
    Skin(Pen,3,Steps,false,[&](int I,int J)
    {
        constexpr double Reach[]={-1.,-.5,.5,1.},Up[]={-.5,1.,1.,-.5};
        const double T=double(J)/Steps,Full=Taper>0.?sqrt(FMath::Clamp(FMath::Min(T,1.-T)/Taper,0.,1.)):1.;
        const V2 P=Track(T)+Half*(Hand*Reach[I]*Full);
        return Skim(Map,P.X,P.Y,Proud*Up[I]*Full);
    },[&](int I,int,int,int){return I==0 || I==3?Low:High;});
}
// A panel raised out of a surface and worked smooth: round corners, a rim that rolls
// over, and a full field with one carved line running round it.
template<class FMap>
static void Carve(const FPen& Pen,const FMap& Map,V2 Mid,V2 Half,double Lift,Coat Edge,Coat Foot,Coat Head)
{
    constexpr int Corners=16;
    auto Ring=[](int I){return Rim(Bearing(I,Corners,1.,1.,4.),1.,1.,4.);};
    auto Spot=[&](int I,double Share,double Up){const V2 P=Mid+Half*Ring(I)*Share;return Skim(Map,P.X,P.Y,Up);};
    Skin(Pen,Corners,2,true,[&](int I,int J)
    {
        constexpr double Share[]={1.,.96,.88},Up[]={-.2,.66,1.};
        return Spot(I,Share[J],Lift*Up[J]);
    },[&](int,int,int,int){return Edge;});
    Skin(Pen,Corners,4,true,[&](int I,int J)
    {
        constexpr double Share[]={.88,.7,.6,.32,0.},Up[]={1.,1.24,1.06,1.42,1.5};
        return Spot(I,Share[J],Lift*Up[J]);
    },[&](int I,int J,int,int)
    {
        constexpr double Share[]={.88,.7,.6,.32,0.},Light[]={.84,1.1,.68,1.,1.1};
        const Coat Wood=Between(Foot,Head,.5+.5*Ring(I).Y*Share[J]);
        return Coat(Dim(Wood.Color,Light[J]),Wood.Rough,Wood.Metal);
    });
}
// A full leaf from Root to Tip, arched along its length and cupped about a pale
// midrib. Up is the way its face looks. A leaf as long as an arm needs more Steps,
// or its outline shows corners.
static void Blade(const FPen& Pen,V Root,V Tip,V Up,double Half,double Arch,Coat Low,Coat High,int Steps=6)
{
    const V Side=((Tip-Root)^Up).GetSafeNormal(),Face=(Side^(Tip-Root)).GetSafeNormal();
    Skin(Pen,4,Steps,false,[&](int I,int J)
    {
        // Narrow at the root, broadest halfway along, and nothing at all at the tip.
        const double T=double(J)/Steps,X=.5*I-1.,Reach=Half*(.16*(1.-T)+4.44*pow(T,1.07)*pow(1.-T,1.2));
        return FMath::Lerp(Root,Tip,T)+Side*(X*Reach)+Face*(Arch*sin(UE_DOUBLE_PI*T)+.4*Reach*X*X);
    },[&](int I,int J,int,int)
    {
        const Coat Green=Between(Low,High,double(J)/Steps);
        return Coat(Dim(Green.Color,I==2?1.24:I%2?.92:1.04),Green.Rough);
    });
}
// A length in centimetres, in the units that a surface counts in at one spot.
template<class FMap>
static V2 Measure(const FMap& Map,V2 Mid,double Length)
{
    constexpr double Step=.004;
    return V2(Length/V::Dist(Map(Mid.X+Step,Mid.Y),Map(Mid.X-Step,Mid.Y)),
              Length/V::Dist(Map(Mid.X,Mid.Y+Step),Map(Mid.X,Mid.Y-Step)))*(2.*Step);
}
// A bead for the price of a chip. Its middle stands up and its light falls away all
// round, which is as much of a bead this small as anybody sees. Every second corner
// is drawn in to Waist, so it will also do for a tuft of spines.
template<class FMap>
static void Stud(const FPen& Pen,const FMap& Map,V2 Mid,double Radius,double Proud,Coat Paint,int Corners=8,double Waist=1.,double Spin=0.)
{
    const V2 Size=Measure(Map,Mid,Radius);
    const V Eye=Skim(Map,Mid.X,Mid.Y,Proud),Out=(Skim(Map,Mid.X,Mid.Y,Proud+1.)-Eye).GetSafeNormal();
    const Coat Foot(Dim(Paint.Color,.62),Paint.Rough,Paint.Metal);
    FMesh& M=Pen.Mesh;
    const int Core=M.P.Num();
    M.Vertex(Pen.At(Eye),Pen.Pose.RotateVector(Out),Paint);
    for(int K=0;K<Corners;++K)
    {
        const double A=Spin+Lap*K/Corners,R=K%2?Waist:1.;
        const V P=Skim(Map,Mid.X+Size.X*R*cos(A),Mid.Y+Size.Y*R*sin(A),-.3);
        M.Vertex(Pen.At(P),Pen.Pose.RotateVector(((P-Eye).GetSafeNormal()+Out*.9).GetSafeNormal()),Foot);
    }
    for(int K=0;K<Corners;++K)M.Tri(Core,Core+1+(K+1)%Corners,Core+1+K);
}
// A motif trailed on in thick slip. Outline gives its reach at one bearing and how full
// it stands there, both as shares. Its rim lies at Seat, which belongs under whatever
// carries it, so that no gap opens below it when it is seen from low along the surface.
template<class FMap,class FOutline>
static void Relief(const FPen& Pen,const FMap& Map,V2 Mid,V2 Size,int Corners,const FOutline& Outline,double Seat,double Proud,
                   Coat Edge,Coat Crest,Coat Heart)
{
    Skin(Pen,Corners,2,true,[&](int I,int J)
    {
        const double A=Lap*I/Corners;
        const V2 Reach=Outline(A);
        const V2 P=Mid+V2(Size.X*cos(A),Size.Y*sin(A))*(J==0?Reach.X:J==1?.86*Reach.X:0.);
        return Skim(Map,P.X,P.Y,Seat+Proud*(J==0?0.:J==1?Reach.Y:1.));
    },[&](int,int J,int,int){return J==0?Edge:J==1?Crest:Heart;});
}
// A grid laid on a surface by the surface's own coordinates. Place gives U, W and a
// lift. The light is that of the surface and not of the cells, so pieces of two
// colours can meet along any line without a crease.
template<class FMap,class FPlace,class FDye>
static void Drape(const FPen& Pen,const FMap& Map,int Wide,int Tall,const FPlace& Place,const FDye& Dye)
{
    constexpr double Step=.004;
    FMesh& M=Pen.Mesh;
    const int First=M.P.Num(),Ring=Wide+1;
    for(int J=0;J<=Tall;++J)for(int I=0;I<=Wide;++I)
    {
        const V K=Place(I,J);
        const V Out=((Map(K.X+Step,K.Y)-Map(K.X-Step,K.Y))^(Map(K.X,K.Y+Step)-Map(K.X,K.Y-Step))).GetSafeNormal(1.e-20,V::UpVector);
        M.Vertex(Pen.At(Map(K.X,K.Y)+Out*K.Z),Pen.Pose.RotateVector(Out),Dye(I,J));
    }
    // Where a cell is cut off by the edge of the piece, nothing is left to draw.
    auto Cell=[&M](int A,int B,int D)
    {
        if(((M.P[B]-M.P[A])^(M.P[D]-M.P[A])).SizeSquared()>1.e-4)M.Tri(A,B,D);
    };
    for(int J=0;J<Tall;++J)for(int I=0;I<Wide;++I)
    {
        const int A=First+J*Ring+I;
        Cell(A,A+Ring,A+1);
        Cell(A+1,A+Ring,A+Ring+1);
    }
}
// A bead that may turn any way it likes across a surface. A Welt has fixed sides and
// may not, but this one finds its sides from the way it runs. Girth is half its breadth.
template<class FMap,class FTrack,class FGirth>
static void Scroll(const FPen& Pen,const FMap& Map,const FTrack& Track,int Steps,const FGirth& Girth,Coat Low,Coat High)
{
    Skin(Pen,3,Steps,false,[&](int I,int J)
    {
        constexpr double Reach[]={-1.,-.55,.55,1.},Up[]={-.35,.8,.8,-.35};
        const double T=double(J)/Steps,R=Girth(T);
        const V2 P=Track(T),Fore=Track(FMath::Min(T+.01,1.)),Aft=Track(FMath::Max(T-.01,0.));
        const V At=Map(P.X,P.Y),Out=Skim(Map,P.X,P.Y,1.)-At;
        const V Side=((Map(Fore.X,Fore.Y)-Map(Aft.X,Aft.Y))^Out).GetSafeNormal();
        return At+Side*(Reach[I]*R)+Out*(Up[I]*R);
    },[&](int I,int,int,int){return I==0 || I==3?Low:High;});
}

// ---- Blossom wood. Deep green shade and pink litter, so these are warm cedar,
// festival blue and dark lacquer.

// The stream moved in the night and left the turtle ferry in the trees. She was
// cut from one cedar and still carries her cushion, her rope rail and her stern
// lamp. Somebody has moored her to a stake, in case she follows the water.
static void Ferry(FSpot& S)
{
    const int Hull=S.Part(EPart::Timber,280);
    S.Cover(Hull,0,0,96,142,Buried,158);
    S.Cover(Hull,0,4,68,102,158,188);
    S.Cover(Hull,0,-202,33,38,Buried,198);
    if(!S.Painting)return;

    const Tint Cedar=Hue(0xb65a30),Heart=Hue(0x6b2f34),Honey=Hue(0xf0ab62);
    const FPen Pen=S.Pen(Hull);
    // A painted strake under a gunwale worked to a full round.
    constexpr int Ribs=40;
    Mould(Pen,FForm({{Buried,100,154,Glaze(Heart,.7f)},{0,114,168,Glaze(Heart,.7f)},{28,125,179,Glaze(Cedar,.6f)},
        {28,125,179,Coat(Cream,.55f)},{40,129,183,Coat(Cream,.55f)},
        {40,129,183,Glaze(Dim(Honey,.74),.46f)},{43,133,187,Glaze(Honey,.46f)},{50,135,189,Glaze(Dim(Honey,1.1),.46f)},
        {58,132.5,186.5,Glaze(Honey,.46f)},{62,127,181,Glaze(Cedar,.46f)}},3.2),Ribs);

    // The shell by bearing, and by the share of the way up from its rim. Its own
    // columns are those of the hull, so the two meet without a crack.
    auto Dome=[](double U,double W)
    {
        const V2 Arc=Rim(W*Quarter,1.,1.,3.),Plan=Rim(U,127.,181.,3.2)*Arc.X;
        return V(Plan.X,Plan.Y,62.+140.*Arc.Y);
    };
    Skin(Pen,Ribs,7,true,[&](int I,int J)
    {
        constexpr double Way[]={0.,.15,.28,.4,.5,.6,.7,1.};
        return Dome(Bearing(I,Ribs,135.,189.,3.2),Way[J]);
    },[&](int,int J,int,int){return Glaze(Dim(Heart,.72+.05*J),.8f);});
    for(int K=0;K<10;++K)
        Carve(Pen,Dome,V2(Lap*K/10.,.34),V2(.29,.27),7.,Coat(Brass,.42f,.35f,.05f),
            Glaze(Blend(Heart,Cedar,.62+.2*(K%2)),.5f),Glaze(Blend(Cedar,Honey,.5+.2*(K%2)),.5f));

    // A quilted seat for the passengers, piped in cream, inside a rail with a gap
    // to board by. It is drawn down along ten seams and full between them.
    Skin(Pen,Ribs,3,true,[&](int I,int J)
    {
        constexpr double Up[]={-2.,3.5,8.,9.5},Way[]={.68,.668,.68,.705};
        return Dome(Lap*I/Ribs,Way[J])+V(0.,0.,Up[J]);
    },[](int,int J,int,int){return Glaze(Dim(Hue(Cream),J==0?.7:1.),.6f);});
    auto Puff=[](int I){return pow(FMath::Abs(sin(UE_DOUBLE_PI*I/4.)),.7);};
    Skin(Pen,Ribs,4,true,[&](int I,int J)
    {
        constexpr double Up[]={8.,11.5,13.,12.,9.},Way[]={.7,.74,.82,.92,1.},Sink[]={0.,2.5,4.5,3.5,0.};
        return Dome(Lap*I/Ribs,Way[J])+V(0.,0.,Up[J]-Sink[J]*(1.-Puff(I)));
    },[&](int I,int J,int,int){return Glaze(Dim(Hue(Cobalt),J==0 || J==4?.72:.66+.5*Puff(I)),.72f);});
    Boss(Pen,V(0,0,210),V::UpVector,V2(9,9),5.,Gilt(),Gilt(.2f),14);
    const FForm Post({{-5,3.2,Gilt()},{4,3.2,Gilt()},{8,1.9,Gilt()},{22,1.9,Gilt()},{26,3.6,Gilt()},{30,2.9,Gilt()},{32.5,0,Gilt()}});
    for(int K=0;K<8;++K)
    {
        const V Here=Dome(Lap*(K+.5)/8.,.64),Next=Dome(Lap*(K+1.5)/8.,.64),Top(0,0,27);
        Post.Draw(Pen.Set(Here),8);
        // It hangs clear of the seat, which it crosses at the corners.
        if(K!=7)Rope(Pen,FWay{Here+Top,(Here+Next)*.5+V(0,0,17),Next+Top},1.9,Coat(Vermilion,.7f),9);
    }

    // Her neck grows out of the keel, the way a prow does.
    Limb(Pen,12,16,FWay{V(0,-130,-40),V(0,-182,6),V(0,-202,66),V(0,-198,126),V(0,-206,172)},
        [](double T){return FMath::Lerp(52.,30.,T);},[&](double T){return Glaze(Blend(Heart,Cedar,.3+T),.55f);});
    const FPen Face=Pen.Set(V(0,-212,184));
    const Coat Jaw=Glaze(Honey,.46f),Lip=Glaze(Dim(Honey,.6),.46f),Pate=Glaze(Cedar,.46f),Brow=Glaze(Blend(Cedar,Honey,.4),.46f);
    // The upper beak closes a little way over the lower one. That draws her mouth.
    const FForm Head({{-31,0,Jaw},{-29,11,14,Jaw},{-24,21.5,27,Jaw},{-16,29,37,Jaw},{-9,31.5,40,Lip},
        {-9,31.5,40,Pate},{-10.5,33.5,42.5,Pate},{-7,34.8,43.8,Pate},{4,35,44,Pate},{14,31,39.5,Pate},
        {22,23.5,30,Brow},{28,13.5,17.5,Brow},{31,0,Brow}},2.2);
    Head.Draw(Face,20);
    for(int Side:{-1,1})
    {
        const double A=-Quarter+.9*Side;
        const V Out(cos(A),sin(A),0.),Aside=V::UpVector^Out,Eye=Head(A,8.);
        Boss(Face,Eye-Out*1.5,Out,V2(10,9),8.5,Coat(Soot,.08f),Coat(Soot,.08f),14);
        Face.Ball(Eye+Out*4.9-Aside*(2.5*Side)+V(0,0,.6),V(2.4,2.4,2.4),Coat(Cream,.2f,0.f,.4f),6);
        // A heavy lid, thickest at its middle, with both ends let into the brow.
        Limb(Face,8,7,[&](double T)
        {
            const double B=UE_DOUBLE_PI*T;
            return Eye+Aside*(10.5*cos(B))+Out*(8.6*sin(B)-3.6)+V(0,0,1.+8.*sin(B));
        },[](double T){return 1.5+4.*sin(UE_DOUBLE_PI*T);},[&](double T){return Between(Pate,Jaw,.3+.7*sin(UE_DOUBLE_PI*T));},Out,.85);
        Inlay(Face,Head,V2(-Quarter+.12*Side,2.),V2(.04,1.7),8,Coat(Soot,.5f),1.,0.,.6);
    }
    Pen.Ring(V(0,-199,130),36.,7.5,Coat(Cobalt,.72f),Q(V::ForwardVector,.12),24,7);
    Boss(Pen,V(0,-239.5,126),V(0,-1.,-.12),V2(7,7),8.,Gilt(),Gilt(.3f));
    S.Streamer(Hull,V(12,-232,128),82.,15.,Hue(Cobalt),Hue(0x6fa6e0),.4);

    for(int Side:{-1,1})for(int End:{-1,1})
    {
        const bool Bow=End<0;
        const V2 Mid=Bow?V2(Side*176.,-150.):V2(Side*152.,172.),Tip=Bow?V2(Side*198.,-134.):V2(Side*164.,190.);
        const FWay Fin{V(Side*104.,End*96.,34.),V(Side*140.,End*(Bow?126.:140.),27.),
            V(Mid.X,Mid.Y,S.Ground(Mid.X,Mid.Y)+11.),V(Tip.X,Tip.Y,S.Ground(Tip.X,Tip.Y)+4.)};
        // Its stations close up toward the tip, which is what rounds the paddle.
        auto Late=[](double T){return T*(2.-T);};
        Limb(Pen,9,10,[&](double T){return Fin(Late(T));},[&](double T)
        {
            const double Out=Late(T);
            return (Bow?1.:.74)*FMath::Lerp(22.,36.,Out)*sqrt(FMath::Max(0.,1.-Out*Out*Out));
        },[&](double T){return Glaze(Blend(Cedar,Honey,Late(T)*1.1),.5f);},V::UpVector,.3);
        Boss(Pen,V(Side*125.,End*98.,47.),V(Side,0.,0.),V2(11,12),9.5,Gilt(.05f),Gilt());
    }
    Limb(Pen,12,7,FWay{V(0,150,120),V(0,188,196),V(0,214,214),V(0,227,195)},[](double T){return 4.4-1.7*T;},[](double){return Gilt();});
    S.Lamp(Hull,V(0,227,177),14.);

    const double Shore=S.Ground(164,-183);
    const Coat Pine(Cream,.8f);
    FForm({{0,6.4,Pine},{44,6.1,Pine},{49.5,5.2,Pine},{52,2.8,Pine},{52.7,0,Pine}})
        .Draw(Pen.Set(V(162,-181,Shore-16.),Q::FindBetweenNormals(V::UpVector,V(7,-5,52).GetSafeNormal())),12);
    Pen.Ring(V(167,-184.6,Shore+23.),7.2,2.6,Coat(Vermilion,.7f),Q::Identity,14,6);
    Rope(Pen,FWay{V(26,-222,124),V(82,-214,50),V(128,-199,Shore+14.),V(166,-184,Shore+23.)},2.2,Coat(0xe3bf84,.85f),18);

    // The wood has started to keep her too: one cushion of moss, high enough to
    // close over the scutes, and what has seeded itself in it.
    auto Mound=[&](double U,double W)
    {
        const double Swell=sin(UE_DOUBLE_PI*(U-.72)/.8)*sin(UE_DOUBLE_PI*(W-.22)/.52);
        return Skim(Dome,U,W,-3.+21.*sqrt(FMath::Max(Swell,0.))*(1.+.1*sin(11.*U+17.*W)));
    };
    Skin(Pen,9,6,false,[&](int I,int J){return Mound(.72+.8*I/9.,.22+.52*J/6.);},
        [](int I,int J,int,int){return Glaze(Blend(Hue(0x3f7f35),Hue(0xa6cb58),.15*J+.07*(I%3)),.95f);});
    for(int K=0;K<3;++K)
        Floret(Pen,Mound,V2(.98+.15*K,.42+.1*(K%2)),9.5,K%2?Coat(Cream,.7f):Coat(0xf78fb2,.7f),Coat(Brass,.6f),K,.9,1.4);
    S.Bed(Hull,V2(0,0),V2(114,168),3.2,17.,54.);
    S.Bank(Hull,V2(0,-190),V2(44,44),2.,13.,32.);
}

// The parade's giant sat down under the blossom, untied its lunch and was called
// away. A patterned cloth with its two ears up, chopsticks through the knot, and
// one rice ball that rolled out and came to rest against the side.
static void Luncheon(FSpot& S)
{
    const double Lawn=S.Ground(150,92);
    const int Bundle=S.Part(EPart::Timber,250),Rice=S.Part(EPart::Prop,100);
    S.Cover(Bundle,0,0,104,146,Buried,160);
    S.Cover(Bundle,0,0,60,90,160,188);
    S.Cover(Rice,149,92,26,37,Lawn-40.,Lawn+76.);
    if(!S.Painting)return;

    const Tint Deep=Hue(0x1c3c86),Bright=Hue(0x3f7ccd);
    const FPen Pen=S.Pen(Bundle);
    auto Weave=[&](double T){return Glaze(Blend(Deep,Bright,T),.78f);};
    const Coat Milk(Cream,.75f),Red(Vermilion,.75f);
    // The cloth breaks over a round shoulder and runs in close under the knot.
    const FForm Wrap({{Buried,108,156,Weave(0.)},{8,121,171,Weave(.1)},
        {8,121,171,Milk},{22,124,174,Milk},
        {22,124,174,Red},{29,125,175,Red},
        {29,125,175,Weave(.2)},{76,128,179,Weave(.45),.004},{120,126.4,176.6,Weave(.63),.012},{144,121.5,170.5,Weave(.76),.023},
        {160,114.5,162,Weave(.87),.036},{172,101.5,145,Weave(1.),.066},{182,79,115,Weave(1.),.098},{190,53,76,Weave(.92),.125},
        {195,30,40,Weave(.8),.16},{198,9,12,Weave(.55),.1}},4.,8);
    Mould(Pen,Wrap,56,.35);
    // One corner comes out from under the knot and down the front to a point. Its
    // columns stand on the ridges and in the gutters of the cloth beneath.
    auto Reach=[](double W){return .94*FMath::Clamp((W-36.)/136.,0.,1.);};
    Skin(Pen,8,14,false,[&](int I,int J)
    {
        constexpr double Across[]={-1.,-.985,-.8355,-.4178,0.,.4178,.8355,.985,1.},Up[]={-.8,2.2,2.8,3.,3.2,3.,2.8,2.2,-.8};
        const double W=36.+11.5*J;
        return Skim(Wrap,Reach(W)*Across[I],W,Up[I]);
    },[&](int,int J,int,int){return Weave(.38+.045*J);});
    auto Flap=[&](double U,double W){return Skim(Wrap,U,W,2.4);};
    for(double Side:{-1.,1.})
    {
        // Its hem. One side is a shade higher, so that they cross at the point.
        Welt(Pen,Flap,[&](double T)
        {
            const double W=FMath::Lerp(39.,194.,T);
            return V2(Side*FMath::Max(0.,Reach(W)-.02),W);
        },V2(.021*Side,-2.8),20,1.5+.2*Side,Glaze(Dim(Hue(Cream),.72),.75f),Milk);
        // Big crests, staggered in two rows. They leave the front to the fold.
        for(int K=0;K<7;++K)
            Floret(Pen,Wrap,V2(Side*Lap*(30.+20.*K)/360.,K%2?118.:66.),17.,Milk,Red,Quarter-Lap/10.,1.2,2.4);
    }
    Floret(Pen,Wrap,V2(UE_DOUBLE_PI,118.),17.,Milk,Red,Quarter-Lap/10.,1.2,2.4);
    Floret(Pen,Flap,V2(0.,118.),21.,Milk,Red,Quarter-Lap/10.,1.2,2.6);

    // The knot is one turn of cloth pulled tight over another, so it is creased.
    const Coat Drawn(Vermilion,.74f),Tuck=Glaze(Dim(Hue(Vermilion),.6),.74f);
    FForm({{-31,0,Tuck},{-29,10,7.5,Tuck},{-25,16.5,12.5,Drawn},{-18,20,15,Drawn},{-12,18.4,13.6,Tuck},{-5,23,17,Drawn},
        {5,23,17,Drawn},{12,18.4,13.6,Tuck},{18,20,15,Drawn},{25,16.5,12.5,Drawn},{29,10,7.5,Tuck},{31,0,Tuck}},2.2)
        .Draw(Pen.Set(V(0,0,205),Q(V::ForwardVector,-Quarter)),14);
    // Its two ears are dished toward the front, and darker down the hollow.
    const FPen Cloth=S.Cloth(Bundle);
    for(double Side:{-1.,1.})
    {
        const FWay Ear{V(0,Side*12,203),V(3,Side*44,238),V(5,Side*76,262),V(-6,Side*106,247)};
        Skin(Cloth,10,12,true,[&](int I,int J)
        {
            const double T=J/12.,A=Lap*I/10.,Girth=9.*(1.-T)+98.*T*(1.-T)*(1.-.35*T);
            const V Way=(Ear(T+.02)-Ear(T-.02)).GetSafeNormal(),Aside=(V::ForwardVector^Way).GetSafeNormal();
            return Ear(T)+Aside*(Girth*cos(A))+(Way^Aside)*(Girth*(.2*sin(A)+.36*(cos(A)*cos(A)-.4)));
        },[&](int I,int J,int,int)
        {
            const double T=J/12.;
            const Tint Silk=Blend(Bright,Hue(Cream),FMath::SmoothStep(.5,.9,T));
            return Coat(I==2 || I==3?Dim(Silk,.78):Silk,.32f*float(T*T));
        });
    }
    // Lacquered chopsticks: a round butt, a gilt band, and a long gilt point.
    for(int K:{0,1})
    {
        const V Thick(46+K*15,-176+K*9,175-K*4),Thin(28+K*5,170+K*7,201-K*7);
        const double Long=V::Dist(Thick,Thin);
        const Coat Gloss(Vermilion,.24f);
        FForm({{0,0,Gloss},{1,3.4,Gloss},{4,4.8,Gloss},{.05*Long,4.8,Gloss},
            {.05*Long,4.8,Gilt()},{.058*Long,5.6,Gilt()},{.112*Long,5.6,Gilt()},{.12*Long,4.8,Gilt()},
            {.12*Long,4.8,Gloss},{.74*Long,4.2,Gloss},
            {.74*Long,4.2,Gilt()},{.75*Long,4.,Gilt()},{.988*Long,2.6,Gilt()},{Long,0,Gilt()}})
            .Draw(Pen.Set(Thick,Q::FindBetweenNormals(V::UpVector,(Thin-Thick).GetSafeNormal())),10);
    }

    // The ball stands on its flat side. In this pose local -X is up and +Z, the
    // face with the plum in it, looks at whoever is coming.
    const FPen Ball=S.Pen(Rice,V(149,92,Lawn+34.),Q(V::UpVector,.22)*Q(V::RightVector,Quarter-.15));
    const Coat Grain(0xfff3df,.86f),Warm(0xf3dcc2,.86f);
    const FForm Press({{-25,0,0,Warm},{-24.3,15,15,Warm,-.13},{-21.5,28.5,28.5,Warm,-.13},{-15,37.6,37.6,Warm,-.13},{-6,41.2,41.2,Warm,-.13},
        {6,41.2,41.2,Grain,-.13},{15,37.6,37.6,Grain,-.13},{21.5,28.5,28.5,Grain,-.13},{24.3,15,15,Grain,-.13},{25,0,0,Grain}},2.,3);
    // Pressed by hand, so it is a little uneven where the grains stand up.
    auto Lump=[](int I,int J){return J%9?sin(7.*Lap*I/24.+2.1*J)+sin(11.*Lap*I/24.-1.3*J):0.;};
    Skin(Ball,24,9,true,[&](int I,int J){return Press.Point(J,Lap*I/24.)*(1.+.007*Lump(I,J));},[&](int I,int J,int,int)
    {
        const Coat& Laid=Press.Hoops[J].Paint;
        return Coat(Dim(Laid.Color,1.+.035*Lump(I,J)),Laid.Rough);
    });
    // A band of seaweed goes round the foot of it from face to face, and lies as
    // close to the rice as a wet leaf does.
    Skin(Ball,5,11,false,[](int I,int J)
    {
        constexpr double Side[]={16.6,15.8,5.,-5.,-15.8,-16.6};
        constexpr double Down[]={9.4,10.2,14.,25.2,33.5,36.7,36.7,33.5,25.2,14.,10.2,9.4},Out[]={23.6,25.4,25.,22.3,15.5,6.2,-6.2,-15.5,-22.3,-25.,-25.4,-23.6};
        const double In=I%5?1.:.935;
        return V(Down[J]*In,Side[I],Out[J]*In);
    },[](int I,int J,int,int){return Glaze(Dim(Hue(0x24433b),J==1 || J==10?1.5:I%5?1.:.8),.6f);});
    Boss(Ball,V(-9,0,23.2),V::UpVector,V2(9,9),5.4,Coat(0xb52d26,.2f),Coat(0xe8604a,.2f),14);
    S.Bed(Bundle,V2(0,0),V2(121,171),4.,15.,50.);
    S.Bank(Rice,V2(149,92),V2(26,38),2.4,7.,20.);
}

// And that is where it left its shoe. A lacquer clog with blossom inlaid along
// the side, planted by the woodcutters with lantern-cherries, whose paper fruit
// nod in the wind and stay lit until morning.
static void Clog(FSpot& S)
{
    const int Shoe=S.Part(EPart::Timber,270);
    S.Cover(Shoe,0,0,98,142,Buried,158);
    S.Cover(Shoe,0,-84,58,50,158,184);
    S.Cover(Shoe,0,-196,36,32,46,150);
    if(!S.Painting)return;

    const Tint Dark=Hue(0x4d1f42),Gloss=Hue(0x8c2f58);
    const Coat Low=Glaze(Dark,.24f),Mid=Glaze(Blend(Dark,Gloss,.5),.2f),High=Glaze(Gloss,.18f);
    const Coat Lining(Cream,.6f),Moss(0x4c8a3c,.95f),Fresh(0xa5cc5b,.95f),Rose(0xf58db0,.4f),Sole(0xd9b48c,.8f);
    const FPen Pen=S.Pen(Shoe);
    // A gilt bead runs round the sole and a fuller one round the lip. The lacquer
    // between them swells and lightens as it climbs.
    const FForm Shell({{Buried,98,156,Sole},{0,106,167,Sole},{20,110,172,Coat(Cream,.7f)},
        {20,110,172,Gilt()},{21.5,113.2,175.2,Gilt()},{27,113.2,175.2,Gilt()},{29,110,172,Gilt()},
        {29,110,172,Low},{58,113.5,175.4,Between(Low,Mid,.5)},{90,115,177,Mid},{122,113.6,175,Between(Mid,High,.6)},{150,110,171,High},
        {150,110,171,Gilt()},{151.5,111,172,Gilt()},{158,111.2,172.2,Gilt()},{162.5,107.5,168.5,Gilt()},{163,101.5,162.5,Gilt()},{159.5,96,157,Gilt()},
        {159.5,96,157,Lining},{150,90,150,Lining},
        {150,90,150,Moss},{157,64,110,Between(Moss,Fresh,.6)},{161.5,30,52,Fresh},{162.5,0,0,Fresh}},3.6);
    Mould(Pen,Shell,36);
    // The toecap rises from inside the shoe and closes over the lip in front.
    const FPen Toe=Pen.Set(V(0,-86,118));
    const Coat Sheen=Glaze(Blend(Gloss,Hue(0xf58db0),.14),.18f);
    const FForm Vamp({{4,102,84,High},{13,105,92,High},{28,103,94.5,High},{41,97,91,High},{53,87,82.5,High},{64,72.5,68,High},
        {74,54,49.5,Sheen},{81,31,28.5,Sheen},{84,0,0,Sheen}},2.3);
    Mould(Toe,Vamp,30);
    Welt(Toe,Vamp,[](double T){return V2(UE_DOUBLE_PI*T,44.+22.*sin(UE_DOUBLE_PI*T));},V2(0,4.6),24,3.4,Gilt(),Gilt(),.03);
    Limb(Pen,14,16,FWay{V(0,-128,60),V(0,-184,78),V(0,-217,116),V(0,-220,158),V(0,-198,178)},
        [](double T){return 8.+58.*pow(1.-T,1.15);},[&](double T){return Glaze(Blend(Blend(Dark,Gloss,.6),Hue(Brass),(T-.72)*4.),.2f);});
    Pen.Ball(V(0,-190,186),V(12,12,12),Gilt(),12);

    // The strap goes right over the instep, W running towards the toe. It clears
    // the gilt lip, so its edges fold in to meet the lacquer. Its stations crowd
    // over the two shoulders, and the first and the last of them close its ends.
    auto Arch=[](double U,double W){const V2 R=Rim(U,124.,180.,3.1);return V(R.X,-W,26.+R.Y);};
    constexpr int Links=26;
    constexpr double Across[3][4]={{-22.,-22.5,-19.5,-16.5},{-16.5,-6.,6.,16.5},{16.5,19.5,22.5,22.}};
    constexpr double Rise[3][4]={{-17.,4.6,7.8,5.6},{5.6,7.,7.,5.6},{5.6,7.8,4.6,-17.}};
    for(int K=0;K<3;++K)
        Skin(Pen,Links,3,false,[&](int I,int J)
        {
            const double U=Bearing(FMath::Clamp(I-1,0,Links-2),2*(Links-2),124.,180.,3.1);
            return Skim(Arch,FMath::Clamp(U,.02,UE_DOUBLE_PI-.02),80.+Across[K][J],I==0 || I==Links?-17.:Rise[K][J]);
        },[&](int,int J,int,int){return K!=1?Gilt():J%3?Coat(0xef6a48,.62f):Coat(Vermilion,.62f);});
    for(double Side:{.62,UE_DOUBLE_PI-.62})
    {
        const V Seat=Skim(Arch,Side,80.,7.),Way=Skim(Arch,Side,80.,8.)-Seat;
        Boss(Pen,Seat,Way,V2(17,14.5),5.5,Gilt(),Gilt(),16);
        Boss(Pen,Seat+Way*4.,Way,V2(11,9),5.,Coat(0x1d418c,.1f,.1f,.1f),Coat(0x5b8fe6,.1f,.1f,.25f),14);
    }
    // One spray of blossom each side, growing towards the heel.
    for(double Side:{0.,UE_DOUBLE_PI})
    {
        const double Way=Side>0.?-1.:1.;
        Welt(Pen,Shell,[&](double T){return V2(Side+Way*FMath::Lerp(-.28,1.2,T),62.+44.*T-26.*sin(UE_DOUBLE_PI*T));},V2(0,2.3),18,1.8,
            Gilt(.05f),Gilt(.05f),.3);
        constexpr double Spray[][3]={{-.2,92,1.},{.16,50,.72},{.42,104,.86},{.78,62,1.},{1.12,112,.7}};
        for(const auto& Bud:Spray)
            Floret(Pen,Shell,V2(Side+Way*Bud[0],Bud[1]),20.*Bud[2],Rose,Coat(Cream,.4f),Bud[0]*4.,2.,3.);
    }

    // The planting is drawn on the cloth mesh, so the whole stem sways as one.
    const FPen Air=S.Cloth(Shoe);
    const FWay Stems[]={{V(-26,22,154),V(-34,24,214),V(-30,4,254),V(-6,-38,228)},
        {V(8,78,156),V(4,76,222),V(16,96,270),V(54,124,232)},{V(-12,126,154),V(-22,132,208),V(-24,154,244),V(-4,200,206)}};
    for(const FWay& Stem:Stems)
    {
        Limb(Air,10,5,Stem,[](double T){return 2.8-1.5*T;},
            [](double T){return Coat(Blend(Hue(0x3f7a3a),Hue(0xa8b94e),T),.24f*float(T));});
        for(double T:{.6,.8,1.})
        {
            // Five paper ribs meet at the foot. A pod sways just as far as its stem
            // does where it hangs, so that the two never part.
            const float Sway=.24f*float(T);
            const FForm Pod({{-17,0,0,Coat(0xff6a2a,Sway,0.f,.75f)},{-12.5,6.6,6.6,Coat(0xff7028,Sway,0.f,.75f),.1},
                {-5,11.8,11.8,Coat(0xff8630,Sway,0.f,.7f),.1},{3,12.2,12.2,Coat(0xffa43e,Sway,0.f,.58f),.09},
                {10,6.6,6.6,Coat(0xffc65a,Sway,0.f,.4f),.05},{14.5,0,0,Coat(0x7fae4a,Sway)}},2.,5);
            Pod.Draw(Air.Set(Stem(T)-V(0,0,14)),10);
        }
    }
    constexpr double Fan[][3]={{.4,40,52},{1.7,64,46},{2.7,96,50},{-.7,104,54},{.9,132,48},{3.6,30,42}};
    for(const auto& F:Fan)
    {
        const V Root(8.*cos(F[0]),F[1]+8.*sin(F[0]),154.),Way(cos(F[0]),sin(F[0]),.55);
        Blade(Pen,Root,Root+Way*F[2],V(-.45*cos(F[0]),-.45*sin(F[0]),1.),13.,6.,Coat(0x2f6f3a,.8f),Coat(0x9ccb58,.8f));
    }
    S.Kit.Kindle(Shoe,S.Kit.At(V(10,70,222)),17.,0xff8a3c);
    S.Bed(Shoe,V2(0,0),V2(107,167),3.6,16.,52.);
}

// ---- Saffron dunes. Hot sand, so cold sea glazes and one red fruit.

// The best urn came off the last spice wagon. The dune has it by the shoulder,
// the stopper leans where it rolled, and at the mouth three spices have run
// together. Somebody once mended it in gold and will be sorry to hear.
static void Urn(FSpot& S)
{
    const double Sand=S.Ground(150,62);
    const int Pot=S.Part(EPart::Masonry,260),Stopper=S.Part(EPart::Masonry,110);
    S.Cover(Pot,0,10,100,136,Buried,158);
    S.Cover(Pot,0,10,62,122,158,190);
    S.Cover(Pot,16,-166,60,40,Buried,138);
    S.Cover(Stopper,150,62,17,52,Sand-36.,Sand+106.);
    if(!S.Painting)return;

    const Coat Night(Cobalt,.16f),Dark(0x1b2f72,.2f),Sea(0x17898f,.14f),Foam(0x55d2bd,.14f);
    const Coat Milk(Cream,.22f),Ember(0xe8553a,.2f),Hollow(0x2a1c30,.8f),Clay(0xb4623c,.88f);
    // Glaze has pooled in the hollows, and the gold is dull along its edges.
    const Coat Dusk=Between(Dark,Night,.5),Pooled(Dim(Milk.Color,.8),Milk.Rough),Worn=Glaze(Dim(Hue(Brass),.62),.3f,.5f);
    const Coat Shade(Dim(Dark.Color,.6),Dark.Rough),Pit(Dim(Hollow.Color,.4),Hollow.Rough);
    // Lying down, +Z runs out of the mouth and +Y is up. It was made to stand on a ring of bare
    // clay round a hollow foot. Every belt is a low bead, the lip rolls right over into the
    // mouth, and the throat stays narrow until it is past the drift, then opens into the dark.
    const FPen Pen=S.Pen(Pot,V(0,4,84),Q(V::UpVector,.09)*Q(V::ForwardVector,Quarter+.055));
    const FForm Body({{-214,0,Dark},{-215.4,45,Dark},{-220.4,51.6,Shade},
        {-220.4,51.6,Clay},{-222.6,57.6,Clay},{-220.4,65,Clay},
        {-220.4,65,Dark},{-215.6,68.4,Dusk},{-209.4,69,Dusk},{-201.6,66.2,Dark},{-195,61,Dark},
        {-195,61,Dark},{-188.3,72.2,Dark},{-181,83,Dark},{-171.9,94.3,Between(Dark,Dusk,.5)},{-162,104.5,Dusk},
        {-152.1,111.9,Between(Dusk,Night,.5)},{-142,117.5,Night},{-132,121.4,Night},{-122,124,Night},
        {-122,124,Worn},{-120.2,126.6,Gilt()},{-115.2,127,Gilt()},{-113,125,Worn},
        {-113,125,Milk},{-70,129,Milk},
        {-70,129,Worn},{-68.2,131.5,Gilt()},{-63,131.9,Gilt()},{-61,130,Worn},
        {-61,130,Sea},{0,132,Foam},{56,130,Sea},
        {56,130,Worn},{57.9,131.9,Gilt()},{62.8,131.5,Gilt()},{65,129,Worn},
        {65,129,Ember},{84,125,Coat(0xf0704a,.2f)},{100,119,Ember},
        {100,119,Worn},{103.1,119.9,Gilt()},{107.6,117.9,Gilt()},{109,115,Worn},
        {109,115,Night},{115.3,110.5,Night},{122,104.5,Night},{128.2,96.7,Between(Night,Dusk,.5)},{134,88,Dusk},{144,70,Dark},
        {144,70,Pooled},{147.6,64.9,Milk},{153,61.4,Milk},{160,59.7,Milk},{167,59.7,Milk},{174.6,61.7,Milk},{182,66,Pooled},
        {182,66,Dark},{184.2,73.6,Dusk},{188,80.4,Night},{193.6,85.4,Night},{200,87.8,Night},{205.4,86.4,Night},{209,82,Night},
        {209,82,Gilt()},{210.8,79.8,Gilt()},{211.6,77.3,Gilt()},{210.9,74.8,Gilt()},{209,73,Worn},
        {209,73,Hollow},{199,60.5,Hollow},{180,53,Between(Hollow,Pit,.5)},{130,50,Pit},{100,72,Pit},{100,0,Pit}});
    // Three columns to each of the sixteen lozenges, so every one of them lies the same way.
    Fired(Pen,Body,48);
    // The lozenges bow out a little between their four points. The blossoms have four full
    // petals, parted by a crease.
    auto Lozenge=[](double A){return V2(Rim(A,1.,1.,1.16).Size(),1.);};
    auto Petals=[](double A){const double Full=pow(FMath::Abs(cos(2.*A)),.55);return V2(.55+.45*Full,.4+.6*Full);};
    auto Shown=[](double A){return sin(A)>=-.72;};    // the rest are under the sand
    const Coat Coal(Dim(Ember.Color,.66),Ember.Rough);
    for(int K=0;K<16;++K)
    {
        const V2 Tile(Lap*K/16.,-91.5),Bud(Lap*(K+.5)/16.,82.5);
        if(Shown(Tile.X))
        {
            Relief(Pen,Body,Tile,V2(.168,17),12,Lozenge,-.4,2.,Dark,Between(Dark,Night,.7),Night);
            Relief(Pen,Body,Tile,V2(.07,7),12,Lozenge,1.,1.7,Coal,Ember,Coat(0xf58a5c,.2f));
        }
        if(!Shown(Bud.X))continue;
        Relief(Pen,Body,Bud,Measure(Body,Bud,14.5),24,Petals,-.4,2.,Pooled,Milk,Milk);
        Stud(Pen,Body,Bud,4.6,3.2,Night,10);
    }
    // The wave is trailed on in slip, so it stands up a little from the glaze. Its stations close
    // up over every crest and in every trough, where it bends.
    auto Swing=[](double T){const double K=FMath::Lerp(-5.34,24.24,T);return K+.25*sin(2.*K);};
    Welt(Pen,Body,[&](double T){const double K=Swing(T);return V2(K/6.,8.+17.*sin(K));},V2(0,3.6),78,1.2,Pooled,Milk);
    Stripe(Pen,Body,[&](double T){const double K=Swing(T);return V2(K/6.,-20.+17.*sin(K));},V2(0,1.5),78,Gilt(),.9);
    // Two cracks filled with gold, proud enough to ride over the belts.
    Welt(Pen,Body,[](double T){return V2(.42+.5*T+.06*sin(11.*T)+.035*sin(27.*T),FMath::Lerp(-186.,130.,T));},V2(.02,0),45,3.3,
        Gilt(.3f),Gilt(.3f),.06);
    Welt(Pen,Body,[](double T){return V2(.7+.52*T+.04*sin(13.*T),FMath::Lerp(-34.,42.,T));},V2(.013,-1.6),16,2.4,Gilt(.3f),Gilt(.3f),.25);
    // The handle swells into the pot at both of its roots. It leaves the neck squarely, so
    // that its end lies within the wall and can't be seen from inside the mouth.
    Limb(Pen,20,12,FWay{V(0,55.5,164),V(0,70,164),V(0,106,182),V(0,137,152),V(0,127,114),V(0,106,95)},
        [](double T){return 8.5+4.5*pow(FMath::Abs(2.*T-1.),5.);},[&](double T){return Between(Dark,Night,sin(UE_DOUBLE_PI*T));});
    const int Cordage=Pen.Mesh.P.Num();
    Pen.Ring(V(0,0,163),61.5,4.2,Coat(Vermilion,.7f),Q::Identity,40,6);
    Twine(Pen.Mesh,Cordage,6);
    S.Streamer(Pot,V(58,-158,118),80.,14.,Hue(Vermilion),Hue(0xff9a5c));

    const FPen Lean=S.Pen(Stopper,V(150,62,Sand+56.),Q(V::UpVector,.2)*Q(V::RightVector,1.31));
    Fired(Lean,FForm({{-9,0,Hollow},{-9,52,Hollow},
        {-9,52,Dark},{-6.8,57,Night},{-2.6,60,Night},{2,60.5,Night},{5,59.8,Night},
        {5,59.8,Gilt()},{7.4,58.2,Gilt()},{8.4,55,Worn},
        {8.4,55,Milk},{11.4,46.6,Milk},{15,38,Milk},
        {15,38,Foam},{18.7,28,Between(Foam,Sea,.5)},{21.4,12,Sea}}),40);
    // Its knob is turned by itself, with a narrow waist and a full round head. The foot of
    // that is let into the lid.
    FForm({{18.4,16.2,Worn},{21.8,12.4,Worn},{24.6,10.7,Worn},{27.6,10.3,Gilt()},{30.4,11.9,Gilt()},{33.6,14.2,Gilt()},
        {37,15,Gilt()},{40.6,13.3,Gilt()},{43.3,8.6,Gilt()},{44.5,0,Gilt()}}).Draw(Lean,20);

    S.Bed(Pot,V2(0,14),V2(98,164),2.6,21.,56.);
    S.Bank(Stopper,V2(156,62),V2(12,46),2.,9.,24.);
    // Three spices in one spill, which has slipped in gullies and run together.
    const double Core=S.Ground(24,-214);
    constexpr double Spread[]={1.,.86,.67,.46,.27,.12,0.},Tall[]={-.12,.05,.26,.52,.77,.94,1.};
    Skin(S.Pen(Pot),36,6,true,[&](int I,int J)
    {
        const double A=Lap*I/36.,R=Spread[J]*(1.+.09*sin(3.*A+1.68)+.05*cos(5.*A)+.022*cos(9.*A));
        const double X=24.+84.*R*cos(A),Y=-214.+70.*R*sin(A);
        return V(X,Y,FMath::Lerp(Core,S.Ground(X,Y),Spread[J])+50.*Tall[J]);
    },[&](int I,int J,int,int)
    {
        const double A=Lap*I/36.+.3*sin(7.*Spread[J]);
        const uint32 Spice=A<2.4 || A>5.35?0xf8a91d:A>4.35?0xd8402a:0x7f2b5a;
        return Glaze(Dim(Hue(Spice),(1.1-.22*Spread[J])*(I%4==2?.88:1.03)),.95f);
    });
}

// The wind-up beetle pulled those wagons until its spring ran out, nose down in
// a dune of its own making. The key takes six to turn, so it is still up there.
static void Beetle(FSpot& S)
{
    const int Shell=S.Part(EPart::Timber,270);
    S.Cover(Shell,0,-11,98,127,Buried,158);
    S.Cover(Shell,0,-30,62,88,158,190);
    S.Cover(Shell,0,164,38,38,Buried,98);
    S.Cover(Shell,0,224,12,18,98,196);
    S.Cover(Shell,0,-70,9,56,204,281);
    if(!S.Painting)return;

    const Coat Deep(0x16306f,.2f,.2f),Blue(0x1c62a8,.18f,.2f),Teal(0x1fa7a4,.17f,.2f),Mint(0x5bdcb4,.17f,.2f);
    const Coat Red(0xc93a34,.24f,.1f),Coral(0xf0694a,.24f,.1f),Milk(Cream,.3f);
    const FPen Pen=S.Pen(Shell);
    // Along the body +Z runs to the nose and -Y is up, so the spine is at Top.
    constexpr double Top=-Quarter;
    const FPen Long=Pen.Set(V(0,0,70),Q(V::ForwardVector,-Quarter));
    // Round at the tail and full at the waist, with the edge of every plate rolled in.
    const FForm Body({{-187,0,Deep},{-185.4,26,29.5,Deep},{-179.5,50.5,58,Deep},{-168,76,87.5,Between(Deep,Blue,.5)},{-150,97,111,Blue},
        {-122,112.6,124.7,Blue},{-88,119,129.6,Between(Blue,Teal,.6)},{-46,122,132,Between(Teal,Mint,.33)},{-6,122,132,Mint},{18,120,130,Mint},
        {27,117.6,127.6,Mint},{32,113,123,Mint},
        {32,113,123,Gilt()},{37,105,114,Gilt()},{43,105,114,Gilt()},
        {43,105,114,Red},{46.5,113,122.6,Red},{55,118.4,128.4,Between(Red,Coral,.25)},{74,120,130,Between(Red,Coral,.65)},{95,118.4,128.4,Coral},
        {113,111.8,121,Coral},{128,98,106.8,Between(Coral,Red,.5)},{138.5,79,86.5,Red},{143,66,72,Red},
        {143,66,72,Deep},{143,0,0,Deep}},2.5);
    Mould(Long,Body,36);
    for(double Side:{-1.,0.,1.})
    {
        const Coat Line=Side==0.?Gilt():Milk;
        Welt(Long,Body,[Side](double T){return V2(Top+Side*(1.02+.1*sin(UE_DOUBLE_PI*T)),FMath::Lerp(-176.,31.,T));},
            V2(Side==0.?.024:.017,0),14,Side==0.?2.6:1.8,Line,Line,.05);
    }
    // A month of moons down each wing case, small at the tail. Each is one sliver,
    // raised along its middle and run out to a horn at either end.
    const Coat Shade(Dim(Milk.Color,.78),Milk.Rough);
    for(double Side:{-1.,1.})for(int K=0;K<4;++K)
    {
        const V2 Mid(Top+Side*(.58+.02*K),-140.+47.*K),Size=Measure(Body,Mid,16.5*(.74+.13*K));
        const double Lean=atan2(.242,.348*Side);
        Skin(Long,2,10,false,[&](int I,int J)
        {
            // From the bite that is taken out of a disc to the rim of that disc.
            const double T=J/5.-1.,Near=Lean+UE_DOUBLE_PI+1.84*T,Far=Lean+UE_DOUBLE_PI+2.261*T;
            const V2 Bite=V2(cos(Lean),sin(Lean))*.424+V2(cos(Near),sin(Near))*.8,Full(cos(Far),sin(Far));
            const V2 P=Mid+Size*(Bite+(Full-Bite)*(.5*I));
            return Skim(Body,P.X,P.Y,(I==1?2.2*(1.-T*T):0.)-.25);
        },[&](int I,int,int,int){return I==1?Milk:Shade;});
    }
    for(int K=0;K<9;++K)for(double W:{57.,111.})
        Stud(Long,Body,V2(Top+.34*(K-4),W),4.4,2.2,Gilt());
    for(double Side:{0.,.98})
        Floret(Long,Body,V2(Top+Side,84),21.,Milk,Gilt(.35f),0.,1.2,1.8,8);

    FForm({{139,40.6,34,Deep},{151,48.4,40.7,Deep},{163,49.8,41.9,Between(Deep,Blue,.3)},{175,45.5,38.2,Between(Deep,Blue,.6)},
        {186,34.6,29,Between(Deep,Blue,.8)},{193,20,16.8,Blue},{196,0,Blue}}).Draw(Long.Set(V(0,10,0)),18);
    auto Horn=[](double T){return Glaze(Blend(Hue(Brass),Hue(Cream),T),.26f,.4f*float(1.-T),.1f);};
    // The horn and its back tine are one sweep. Only the front tine is set on.
    Limb(Pen,15,10,FWay{V(0,172,72),V(0,208,88),V(0,229,132),V(0,224,170),V(0,216,196),V(0,196,215)},
        [](double T){return T<.6?19.-15.*T:25.*(1.-T);},[&](double T){return Horn(T<.6?.55*T:.33+1.675*(T-.6));});
    Limb(Pen,7,8,FWay{V(0,226,148),V(0,234,180),V(0,252,197)},[](double T){return 9.4*(1.-T);},[&](double T){return Horn(.26+.74*T);});
    for(int Side:{-1,1})
    {
        // An amber eye in a gilt socket.
        const V Out=V(Side*.8,.5,.26).GetSafeNormal(),Seat(Side*40.,173.,76.5);
        Boss(Pen,Seat,Out,V2(16,14.5),8.,Gilt(),Gilt(),16);
        Boss(Pen,Seat+Out*5.,Out,V2(12.4,11.6),11.,Coat(0xff8f24,.08f,0.f,.55f),Coat(0xffc85a,.08f,0.f,.85f),14);
        // Each feeler ends in a little club.
        Limb(Pen,11,6,FWay{V(Side*20,186,80),V(Side*44,212,102),V(Side*70,218,82)},[](double T)
        {
            return T>.999?0.:FMath::Max(1.9,5.*sqrt(FMath::Max(0.,1.-FMath::Square((T-.9)*10.))));
        },[](double){return Gilt();});
        // Six legs, folded tight, each foot on the sand where it stopped. The thigh
        // is the fuller half, and the knee wears a cap.
        for(int K=0;K<3;++K)
        {
            const double Y=-104.+88.*K,Splay=14.*(K-1);
            const V Toe(Side*142.,Y+2.4*Splay,S.Ground(Side*142.,Y+2.4*Splay)-5.),Knee(Side*129.,Y+Splay,64.);
            Limb(Pen,8,7,FWay{V(Side*98.,Y,20.),Knee,Toe},[](double T){return T<.5?8.+4.*sin(Lap*T):11.25-6.5*T;},
                [](double T){return Glaze(Blend(Hue(0x7d4a2e),Hue(Brass),T),.34f,.4f);});
            Boss(Pen,Knee,V(Side*.72,0.,.69),V2(10.5,10.5),11.,Gilt(.05f),Gilt(),8);
        }
        Pen.Ring(V(0,-70+Side*30,250),24.,7.,Gilt(),Q(V::RightVector,Quarter),20,7);
    }
    // The key stands on a turned collar, and the loops of its bow meet in a boss.
    FForm({{195,18.4,Gilt()},{201,19.4,Gilt()},{206.5,17.4,Gilt()},{210,11.2,Gilt()},{215,8.2,Gilt()},{236,7.4,Gilt()}}).Draw(Pen.Set(V(0,-70,0)),12);
    Pen.Ball(V(0,-70,247),V(9,12,14),Gilt(),10);
    S.Streamer(Shell,V(0,232,142),92.,17.,Hue(Vermilion),Hue(0xffa858));
    S.Bed(Shell,V2(0,-16),V2(105,160),2.6,20.,54.);
    S.Bank(Shell,V2(6,180),V2(50,32),2.,30.,48.);
}

// The harvest queen's own float, a pomegranate that eight people could carry
// and nobody could carry home. The heat split it, and the lamp seeds packed
// inside have been shining out of the gash ever since.
static void Pomegranate(FSpot& S)
{
    const int Fruit=S.Part(EPart::Timber,250);
    S.Cover(Fruit,0,0,94,138,Buried,158);
    S.Cover(Fruit,0,0,58,84,158,192);
    S.Cover(Fruit,0,86,25,26,192,230);
    if(!S.Painting)return;

    const Coat Wine(0x74142f,.3f),Rind(0xbf2438,.22f),Blush(0xee5a42,.22f),Pith(0xffe3bd,.7f);
    const FPen Pen=S.Pen(Fruit);
    // Its shoulder turns over in short steps, since that is the edge it has against the sky.
    const FForm Body({{Buried,92,128,Wine},{-10,118,160,Wine,.01},{18,124.6,169.6,Between(Wine,Rind,.6),.013},{56,128,174,Rind,.014},{76.4,128.5,175.1,Rind,.014},
        {96,128,175,Rind,.014},{113,126.4,173.3,Between(Rind,Blush,.37),.014},{128,123.6,170,Between(Rind,Blush,.7),.014},{140.9,119.5,164.5,Between(Rind,Blush,.86),.0135},
        {152,114.4,157.6,Blush,.013},{161.6,109,150.5,Blush,.0125},{170,102,141.4,Blush,.012},{177.4,92.1,128.2,Between(Blush,Rind,.35),.0115},
        {184,80.6,112.6,Between(Blush,Rind,.7),.011},{189.9,68.1,95.3,Between(Rind,Wine,.1),.0105},{195,55.5,77.6,Between(Rind,Wine,.35),.01},
        {203,33,46,Wine},{207,13,18,Wine},{208,0,0,Wine}},3.2,6);
    // The rind is deepest in the gutters between its six lobes, and ripens along their backs.
    auto Lobe=[](double A){return .97+.1*cos(6.*A);};
    const int First=Pen.Mesh.P.Num();
    Mould(Pen,Body,48,.7);
    for(int K=First;K<Pen.Mesh.P.Num();++K)
    {
        const V P=Pen.Pose.UnrotateVector(Pen.Mesh.P[K]-Pen.Foot);
        Pen.Mesh.Colors[K]=Dim(Pen.Mesh.Colors[K],Lobe(atan2(P.Y,P.X)));
    }
    // The gilt ribs are measured closer together toward the crown, where they bend.
    for(double A:{1.12,2.15,UE_DOUBLE_PI,4.13,5.16})
        Welt(Pen,Body,[A](double T){return V2(A,196.-200.*pow(1.-T,1.6));},V2(.02,0),20,2.3,Gilt(.05f),Gilt(.05f),.1);

    // The split, as a leaf shape on its slant. K shrinks it about its middle.
    auto Slant=[](double Long,double Short){return V2(-.06+(Long*.87-Short*.5)/128.,96.+Long*.5+Short*.87);};
    auto Gash=[&](double A,double K){return Slant(80.*K*cos(A),46.*K*sin(A)*sqrt(FMath::Abs(sin(A))));};
    // It is three skins, so that each edge is a clean one. The rind swells and rolls
    // over, the pith turns down inside it, and the chamber is dark behind the seeds.
    constexpr int Stitches=44;
    auto Brink=[&](int I,double Size,double Lift)
    {
        const V2 P=Gash(Lap*I/Stitches,Size);
        return Skim(Body,P.X,P.Y,Lift);
    };
    constexpr double Lip[]={1.27,1.18,1.1,1.035,.985,.95},Swell[]={-.8,1.6,5.9,8.6,9.3,8.2};
    Skin(Pen,Stitches,5,true,[&](int I,int J){return Brink(I,Lip[J],Swell[J]);},[&](int I,int J,int,int)
    {
        // Where it leaves the fruit it has the colour that the fruit has there.
        constexpr double Ripe[]={0.,.35,.75,1.,1.,1.};
        const V2 P=Gash(Lap*I/Stitches,Lip[J]);
        const Coat Peel=Between(Rind,Blush,FMath::Max(Ripe[J],(P.Y-96.)/44.));
        return Coat(Dim(Peel.Color,FMath::Lerp(Lobe(P.X),1.,Ripe[J])),Peel.Rough);
    });
    Skin(Pen,Stitches,2,true,[&](int I,int J){return Brink(I,.95-.05*J,J==0?8.2:J==1?6.:2.2);},
        [&](int,int J,int,int){return J<2?Pith:Coat(0xf2a08a,.6f);});
    Skin(Pen,Stitches,3,true,[&](int I,int J)
    {
        constexpr double Size[]={.85,.58,.3,0.},Lift[]={2.2,1.5,1.2,1.2};
        return Brink(I,Size[J],Lift[J]);
    },[](int,int J,int,int){return Glaze(Blend(Hue(0x8a1c3c),Hue(0x4e0c26),.5*J),.5f);});
    for(int J=-2;J<=2;++J)for(int I=-4;I<=4;++I)
    {
        const double Long=20.*I+(J%2?10.:0.),Short=17.*J,Edge=FMath::Square(Long/72.)+FMath::Square(Short/38.);
        if(Edge>=1.)continue;
        const V2 P=Slant(Long,Short);
        const V Bed=Skim(Body,P.X,P.Y,5.),Out=Skim(Body,P.X,P.Y,6.)-Bed;
        // Plump in the middle and squeezed small along the rind.
        const double Fat=1.08-.24*Edge;
        FForm({{-5,7.6*Fat,Coat(0x8e0f33,.1f,0.f,.2f)},{1,10.7*Fat,Coat(0xd81d3c,.08f,0.f,.5f)},{6.4*Fat,9.5*Fat,Coat(0xf43446,.08f,0.f,.68f)},
            {10.4*Fat,5.4*Fat,Coat(0xff5c58,.08f,0.f,.78f)},{12.4*Fat,0,Coat(0xffa08a,.08f,0.f,.8f)}})
            .Draw(Pen.Set(Bed,Q::FindBetweenNormals(V::UpVector,Out)*Q(V::UpVector,1.3*I+2.1*J)),10);
    }
    S.Kit.Kindle(Fruit,S.Kit.At(V(142,-8,100)),20.,0xff5a48);

    // Six sepals with an inside as well as an outside, gilt at their points.
    const FPen Crown=Pen.Set(V(0,58,184),Q(V::ForwardVector,-.5));
    const Coat Tipped(Brass,.3f,.3f,.05f);
    constexpr int Rays=48;
    // Eight columns to a sepal. Its sides are full and its tip is a point, and the notch that
    // parts it from the next one is narrow.
    auto Peak=[](int I){const double X=1.-.25*FMath::Abs(I%8-4);return 1.-.55*X-.45*X*X*X;};
    auto Sepal=[&](int I,double Share){return Between(Blush,Tipped,Share*(.25+.75*Peak(I)));};
    Skin(Crown,Rays,6,true,[&](int I,int J)
    {
        constexpr double Up[]={-10.,6.,22.,34.,43.,48.,50.},Out[]={40.,28.5,23.2,25.,28.4,31.4,33.};
        constexpr double Rise[]={0.,0.,0.,0.,2.5,7.,12.},Flare[]={0.,0.,0.,2.,8.5,17.5,27.};
        const double A=Lap*I/Rays,R=Out[J]+Flare[J]*Peak(I);
        return V(R*cos(A),R*sin(A),Up[J]+Rise[J]*Peak(I));
    },[&](int I,int J,int,int){return J<3?Rind:Sepal(I,J<5?0.:J==5?.35:1.);});
    Skin(Crown,Rays,4,true,[&](int I,int J)
    {
        constexpr double Up[]={25.,33.,41.5,48.2,50.},Out[]={15.,20.,25.6,30.2,33.},Rise[]={0.,0.,2.,6.8,12.},Flare[]={0.,0.,7.5,17.,27.};
        const double A=-Lap*I/Rays,R=Out[J]+Flare[J]*Peak(I);
        return V(R*cos(A),R*sin(A),Up[J]+Rise[J]*Peak(I));
    },[&](int I,int J,int,int){return J<2?Rind:Sepal(I,J<3?0.:J==3?.35:1.);});
    Boss(Crown,V(0,0,27),V::UpVector,V2(19,19),13.,Gilt(),Gilt(.35f),18);
    Blade(Pen,V(6,34,196),V(50,-56,228),V(.15,.25,1),21.,8.,Coat(0x17593f,.3f),Coat(0x72c162,.3f),12);
    Blade(Pen,V(-6,34,196),V(-58,-34,216),V(-.2,.25,1),18.,7.,Coat(0x17593f,.3f),Coat(0x72c162,.3f),12);
    // Stubs of the two carrying poles, still where they were put down. A plain rod
    // keeps its grain, and the flat pin through each ferrule tells the engraver that
    // this is joinery and not the trunk of a palm.
    for(int Side:{-1,1})for(int End:{-1,1})
    {
        const V Grip(Side*70,End*216,S.Ground(Side*70,End*216)+9.),Yoke(Side*70,End*140,FMath::Lerp(4.,Grip.Z,.4));
        const double Long=V::Dist(Yoke,Grip);
        const FPen Shaft=Pen.Set(Yoke,Q::FindBetweenNormals(V::UpVector,(Grip-Yoke).GetSafeNormal()));
        Pen.Rod(Yoke,Grip,8.5,Coat(0x9a5230,.6f),14);
        FForm({{.83*Long,8.3,Gilt()},{.85*Long,10.8,Gilt()},{.99*Long,10.8,Gilt()},{1.02*Long,8.6,Gilt()},{1.03*Long,0,Gilt()}}).Draw(Shaft,14);
        Shaft.Box(V(0,0,.92*Long),V(12.2,1.7,1.7),Gilt());
    }
    S.Streamer(Fruit,V(4,98,214),76.,14.,Hue(Cream),Hue(Vermilion));
    S.Bed(Fruit,V2(0,0),V2(119,162),3.2,18.,54.);
}

// Its twin lost its neck on the same road, years before. A barrel cactus moved
// in, grew until it fitted, and now flowers once for every parade that passes.
static void Tenant(FSpot& S)
{
    const int Pot=S.Part(EPart::Masonry,260),Cactus=S.Part(EPart::Prop,130,Pot);
    S.Cover(Pot,0,0,96,136,Buried,158);
    S.Cover(Cactus,0,0,62,86,158,244);
    if(!S.Painting)return;

    const Coat Clay(0xb4623c,.88f),Milk(Cream,.24f),Night(Cobalt,.16f),Lapis(0x1d3580,.18f),Ember(0xe8604a,.22f),Soil(0x6e4030,.95f);
    const Coat Worn=Glaze(Dim(Hue(Brass),.62),.3f,.5f);
    const FPen Pen=S.Pen(Pot);
    // It wears the same low gilt beads as its twin.
    const FForm Body({{Buried,108,146,Clay},{0,121,163,Clay},{24,126,169,Clay},
        {24,126,169,Worn},{25.8,128.6,171.6,Gilt()},{30,129,172,Gilt()},{32,127,170,Worn},
        {32,127,170,Milk},{66,130,174,Milk},
        {66,130,174,Worn},{67.8,132.5,176.5,Gilt()},{72.2,132.5,176.5,Gilt()},{74,130,174,Worn},
        {74,130,174,Lapis},{108,130,174,Night},
        {108,130,174,Milk},{116,129,173,Milk},
        {116,129,173,Ember},{133,127.6,171.2,Ember},{147,123,165,Coat(0xf0744e,.22f)},{156,117.4,157.8,Ember},{160,114,153,Ember}},2.8);
    constexpr int Staves=42;
    Fired(Pen,Body,Staves,1.);
    // Where the neck snapped. It stands on the columns of the pot, so that the two
    // meet without a crack. The glaze and the throw of the inside are smooth, and only
    // the raw edge of the clay between them is broken into facets.
    auto Snap=[](int I,int Row)
    {
        constexpr double Teeth[]={6,14,20,12,9,22,30,19,14,6,4,15,25,17,12,8,21,34,24,16,9};
        const double Up=Teeth[I%21],In=Row==0?0.:Row==1?.32*Up:Row==2?.32*Up+9.:10.;
        const V2 P=Rim(Bearing(I,Staves,132.5,176.5,2.8),114.-In,153.-In,2.8);
        return V(P.X,P.Y,Row==0?160.:Row==1?160.+Up:Row==2?157.5+Up:156.);
    };
    const int Neck=Pen.Mesh.P.Num();
    Skin(Pen,Staves,1,true,Snap,[&](int,int J,int,int){return J?Glaze(Dim(Ember.Color,.8),.22f):Ember;});
    // The shoulder still sweeps up into what is left of the neck.
    Fuse(Pen.Mesh,Neck-Staves,Staves);
    Skin(Pen,Staves,1,true,[&](int I,int J){return Snap(I,J+1);},[&](int,int,int,int){return Clay;},ELook::Cut);
    Skin(Pen,Staves,1,true,[&](int I,int J){return Snap(I,J+2);},[&](int,int J,int,int){return Glaze(Dim(Clay.Color,J?.42:.8),.88f);});
    // Soil, down to where the tenant fills the pot.
    Mould(Pen,FForm({{157,106,144,Soil},{163.5,84,114,Soil,.02},{166.5,46,64,Soil,.03}},2.8,7),24);

    Stripe(Pen,Body,[](double T){return V2(Lap*T,int(48.*T+.5)%2?58.5:39.5);},V2(0,3.4),48,Night,1.3);
    for(int K=0;K<14;++K)
    {
        const V2 Eye(Lap*(K+.5)/14.,91.),Gem(Lap*(K+1.)/14.,129.);
        Floret(Pen,Body,Eye,13.5,Milk,Ember,Quarter-Lap/10.,1.2,1.4);
        Enamel(Pen,Body,Gem,Measure(Body,Gem,9.8),8,Gilt(),Gilt(.22f),.74,1.2);
    }
    Welt(Pen,Body,[](double T){return V2(.3+.2*T+.07*sin(9.*T)+.04*sin(25.*T),FMath::Lerp(159.,6.,T));},V2(.018,0),26,3.1,
        Gilt(.3f),Gilt(.3f),.05);

    // The tenant. Pale ribs over dark gutters, a tuft of spines on every rib. Four
    // columns make a rib, and two of them stand in close to the gutter. That leaves
    // the rib full and the gutter narrow.
    const FPen Up=S.Pen(Cactus);
    const Coat Rough(0x2f9a72,.5f);
    const FForm Barrel({{150,58,80,Rough,.05},{168,75,102,Rough,.068},{190,83.4,111.8,Rough,.075},{212,84.4,113,Rough,.077},{231,76.6,102.6,Rough,.074},
        {246,61,81.5,Rough,.066},{256,41,55,Rough,.05},{261,18,24.5,Rough,.02},{262.5,0,0,Rough}},2.2,14);
    Skin(Up,56,8,true,[&](int I,int J)
    {
        constexpr double Share[]={0.,.34,.5,.66},Full[]={1.,.3,-1.,.3};
        const FHoop& H=Barrel.Hoops[J];
        const V2 P=Rim(Lap*(I/4+Share[I%4])/14.,H.X,H.Y,Barrel.Square)*(1.+H.Wave*Full[I%4]);
        return V(P.X,P.Y,H.Z);
    },[](int I,int J,int,int)
    {
        constexpr double Light[]={1.,.62,0.,.62};
        return Glaze(Blend(Blend(Hue(0x0f4f4c),Hue(0x2f9a72),Light[I%4]),Hue(0xb7e07a),(.12+.075*J)*Light[I%4]),.5f);
    });
    for(int K=0;K<14;++K)for(double Z:{180.,206.,232.})
        Stud(Up,Barrel,V2(Lap*K/14.,Z),7.,3.2,Coat(Cream,.6f),6,.3,Quarter);
    const FForm Bloom({{0,4.5,Coat(0xa9c95a,.6f)},{7,12.5,12.5,Coat(0xf0527e,.45f),.03},{14.5,19.5,19.5,Coat(0xf98a94,.45f),.15},
        {18,25.5,25.5,Coat(0xffc0ac,.45f),.28}},2.,5);
    const FForm Pollen({{6,6.2,Gilt(.15f)},{12.5,4.6,Gilt(.3f)},{15.5,0,Gilt(.4f)}});
    for(int K=0;K<6;++K)
    {
        const double A=Lap*(K+.25*(K%2))/6.;
        const V Out(cos(A),sin(A),0.);
        const FPen Stem=Up.Set(V(33.*Out.X,46.*Out.Y,253.),Q::FindBetweenNormals(V::UpVector,(Out*.8+V::UpVector).GetSafeNormal()));
        Bloom.Draw(Stem,20);
        Pollen.Draw(Stem,8);
    }
    // Two pieces of the neck, propped back up by someone tidy. Shin high, so
    // that they never crowd whoever is using the pot for cover. Each is as thick as
    // the wall it came from, and raw all round its edge.
    for(int K:{0,1})
    {
        const V2 At(137.-3.*K,-78.+136.*K);
        const FPen Shard=Pen.Set(V(At.X,At.Y,S.Ground(At.X,At.Y)-6.),Q(V::UpVector,.3*(At.Y/80.))*Q(V::RightVector,-.3));
        auto Sherd=[K](int Col,int Row,double Deep)
        {
            constexpr double Peak[]={5,12,17,10,14,21,7};
            const double A=.26*(Col/3.-1.);
            return V((105.-Deep)*cos(A)-105.,(105.-Deep)*sin(A)*(1.-.12*Row),11.*Row+(Row==2?Peak[K?6-Col:Col]:0.));
        };
        for(int Tier:{0,1})
            Skin(Shard,6,1,false,[&](int I,int J){return Sherd(I,Tier+J,0.);},[&](int,int,int,int){return Tier?Milk:Night;});
        Skin(Shard,6,2,false,[&](int I,int J){return Sherd(6-I,J,5.);},[&](int,int,int,int){return Glaze(Dim(Clay.Color,.7),.88f);});
        Skin(Shard,10,1,false,[&](int I,int J)
        {
            // Up one side, along the break and down the other.
            return Sherd(FMath::Clamp(I-2,0,6),FMath::Min3(I,10-I,2),5.*J);
        },[&](int,int,int,int){return Clay;},ELook::Cut);
    }
    S.Streamer(Pot,V(74,108,176),84.,14.,Hue(0x2aa9a4),Hue(Cream));
    S.Bed(Pot,V2(0,0),V2(122,164),2.8,19.,54.);
}

// ---- Goldwind downs. Mustard grass under a wide sky, so festival red, white
// and blue that can be read from the next hill.

// The great kite came in on a reel with a cracked cheek and got no further. They
// have spread it over the works to keep the rain off, face out, still half on
// its roll, until somebody can find a wheelwright.
static void Kite(FSpot& S)
{
    const int Reel=S.Part(EPart::Timber,270),Sail=S.Part(EPart::Prop,100,Reel);
    S.Cover(Reel,0,0,92,158,Buried,158);
    S.Cover(Reel,0,0,58,140,158,180);
    S.Cover(Sail,-38,0,24,126,186,236);
    if(!S.Painting)return;

    const Coat Red(Vermilion,.78f),Milk(Cream,.78f),Blue(Cobalt,.78f),Board(0x5b3040,.55f),Pale(0xc98a56,.6f),Iron(0x3b3654,.45f,.5f);
    const Tint Hemp=Hue(0xe2b978);
    // Along the axle +Z is world +Y, and -Y is up.
    const FPen Pen=S.Pen(Reel),Axle=S.Pen(Reel,V(0,0,92),Q(V::ForwardVector,-Quarter));
    // Hemp cable, wound on in fat turns. Its strands show along the top of each, and
    // its cut end shows where the far cheek is gone.
    Skin(Axle,28,16,true,[](int I,int J)
    {
        const double A=Lap*I/28.,R=J%2?101.:93.;
        return V(R*cos(A),R*sin(A),-144.+18.*J);
    },[&](int I,int J,int,int){return Glaze(Dim(Hemp,J%2==0?.42:(I+J/2)%2?1.08:.8),.9f);});
    FForm({{143.6,93,Glaze(Dim(Hemp,.55),.9f)},{143.6,0,Board}}).Draw(Axle,14);
    // A cheek is boards inside a red rim and a round iron tyre. Face says which side
    // of the boards is drawn right in to the hub. The drum or the grass hides the
    // other, all but the ring outside the last turn of cable. Where a cheek has broken
    // the raw timber stands out in splinters.
    auto Cheek=[&](const FPen& At,double From,double To,int Steps,double Face)
    {
        constexpr double R[]={14,101,101,105,121,121,124,124,121,121,105,101,101,14},Z[]={-8,-8,-8,-11,-11,-11,-7.5,7.5,11,11,11,8,8,8};
        constexpr int First[]={0,2,5,9,12},Bands[]={1,2,3,2,1};
        const bool Whole=To-From>Lap-.01;
        for(int K=0;K<5;++K)
        {
            const double Inmost=K==(Face<0.?4:0)?90.:0.;
            Skin(At,Steps,Bands[K],Whole,[&](int I,int J)
            {
                const int Id=First[K]+J;
                const double A=FMath::Lerp(From,To,double(I)/Steps),Out=FMath::Max(R[Id],Inmost);
                return V(Out*cos(A),Out*sin(A),Z[Id]);
            },[&](int,int J,int,int)
            {
                return K==2?Iron:K%2?Red:Coat(Dim(Board.Color,R[First[K]+J]<50.?.8:1.15),Board.Rough);
            });
        }
        if(Whole)return;
        for(int Side:{-1,1})
        {
            const double End=Side<0?From:To;
            const V Along(cos(End),sin(End),0.),Past=V(-sin(End),cos(End),0.)*double(Side);
            Skin(At,6,3,false,[&](int I,int J)
            {
                constexpr double Jag[]={2.,8.5,3.,10.5,4.,7.5,1.5},High[]={-8.2,-7.2,7.2,8.2};
                const int K=Side>0?6-I:I;
                return Along*(16.+17.7*K)+Past*(J%3?Jag[K]:-1.)+V(0.,0.,High[J]*(K>4?1.33:1.));
            },[&](int,int,int,int){return Pale;},ELook::Cut);
        }
    };
    const FPen Near=Axle.Set(V(0,0,-152)),Far=Axle.Set(V(0,0,152));
    Cheek(Near,0.,Lap,32,-1.);
    Cheek(Far,-.52,4.62,26,1.);
    for(int K=0;K<6;++K)
    {
        const double A=.26+Lap*K/6.;
        const V Out(cos(A),sin(A),0.);
        Near.Box(Out*59.-V(0,0,10.5),V(41,8,2.6),Pale,Q(V::UpVector,A));
        if(K<4)Far.Box(Out*59.+V(0,0,10.5),V(41,8,2.6),Pale,Q(V::UpVector,A));
    }
    // Only the two ends of the axle can be seen, each through a flange that holds the
    // feet of the spokes.
    const Coat Worn=Gilt(.05f);
    const FForm Hub({{159.5,28,Worn},{165.5,28,Worn},{168.4,25,Worn},{169.4,17.4,Worn},{174,16.6,Worn},{177.6,13.6,Worn},{179,0,Worn}});
    for(double Turn:{0.,UE_DOUBLE_PI})Hub.Draw(Axle.Set(V::ZeroVector,Q(V::RightVector,Turn)),14);
    Limb(Pen,12,8,FWay{V(0,-172,92),V(0,-192,92),V(16,-197,70),V(48,-198,38)},[](double){return 5.5;},[&](double){return Iron;});
    FForm({{-1,0,Pale},{.6,5.8,Pale},{3.5,7.6,Pale},{18,6.6,Pale},{33,7.8,Pale},{36,6,Pale},{37.2,0,Pale}})
        .Draw(Pen.Set(V(48,-190,36),Q::FindBetweenNormals(V::UpVector,V(2,-36,-2).GetSafeNormal())),10);
    // The piece that broke out of the far cheek, flat in the grass.
    Cheek(Pen.Set(V(88,112,S.Ground(88,190)+7.),Q(V::ForwardVector,.05)),1.1,2.08,7,1.);

    // The sheet, by the share across it and by knots down from the roll. It keeps
    // clear of the drum, falls sheer and runs out along the ground to a point.
    auto Knot=[&](double U,int K)
    {
        constexpr double Out[]={-32,0,46,82,103,111,115,123,148,178},Up[]={197,201,191,162,122,84,44,9,3,3};
        constexpr double Half[]={112,124,133,137,138,138,140,146,112,22};
        const double Y=-U*Half[K],X=Out[K]+2.6*sin(4.*U+1.7*K);
        return V(X,Y,Up[K]+(K>6?S.Ground(X,Y):0.));
    };
    auto Weave=[&](double U,double W)
    {
        // It bends through its knots, and has no crease at any of them.
        const int K=FMath::Clamp(int(W),0,8);
        const double T=W-K;
        const V A=Knot(U,FMath::Max(K-1,0)),B=Knot(U,K),D=Knot(U,K+1),E=Knot(U,FMath::Min(K+2,9));
        return B+((D-A)+((A*2.-B*5.+D*4.-E)+((B-D)*3.+E-A)*T)*T)*(.5*T);
    };
    const FPen Cloth=S.Pen(Sail);
    // Chevrons, each of them a strip that is cut along its own colour and puffed a
    // little between its seams.
    for(int N=0;N<13;++N)
        Drape(Cloth,Weave,16,2,[N](int I,int J)
        {
            const double U=I/8.-1.;
            return V(U,FMath::Clamp(N+.5*J-3.5*FMath::Abs(U),0.,9.),0.);
        },[&](int,int J)
        {
            const Coat& Bolt=N%3==0?Red:N%3==1?Milk:Blue;
            return Coat(Dim(Bolt.Color,J==1?1.04:.86),Bolt.Rough);
        });
    // What is sewn on lies in layers, each with its edge drawn down to the one below.
    auto Disc=[&](V2 Mid,V2 Size,int Corners,int Rings,double Lift,const Coat& Edge,const Coat& Heart)
    {
        Drape(Cloth,Weave,Corners,Rings,[&](int I,int J)
        {
            const double A=Lap*I/Corners,R=1.-double(J)/Rings;
            return V(Mid.X+Size.X*R*cos(A),Mid.Y+Size.Y*R*sin(A),J?Lift:Lift-1.1);
        },[&](int,int J){return Between(Edge,Heart,double(J)/Rings);});
    };
    const Coat Pupil(Soot,.4f),Glint(Cream,.3f,0.f,.3f);
    for(double Side:{-1.,1.})
    {
        const V2 Eye(.42*Side,3.75);
        Disc(Eye,V2(.262,.94),24,2,1.8,Coat(Dim(Milk.Color,.82),Milk.Rough),Milk);
        Disc(Eye,V2(.178,.63),20,2,3.2,Coat(Dim(Blue.Color,.7),Blue.Rough),Coat(0x4a82d6,.78f));
        Disc(Eye,V2(.094,.33),16,1,4.7,Pupil,Pupil);
        Disc(Eye+V2(-.05,-.19),V2(.032,.115),10,1,5.9,Glint,Glint);
        Welt(Cloth,Weave,[Eye](double T){const double A=UE_DOUBLE_PI*(.1+.8*T);return V2(Eye.X+.32*cos(A),Eye.Y-1.14*sin(A));},V2(0,.14),14,1.9,
            Gilt(),Gilt(),.2);
        const int Hem=Cloth.Mesh.P.Num();
        Limb(Cloth,20,4,[&](double T){return Weave(Side,8.9*T);},[](double){return 3.;},[&](double){return Glaze(Hemp,.85f);});
        Twine(Cloth.Mesh,Hem,4);
    }
    Enamel(Cloth,Weave,V2(0,5.15),V2(.13,.8),8,Coat(0xf4a72c,.7f),Coat(0xffc55c,.7f),.74,1.8);

    // The rest of it, still rolled. The layers show at both ends, and the cloth is
    // fuller between its ties than under them.
    const FPen Roll=S.Pen(Sail,V(-38,0,212),Q(V::ForwardVector,-Quarter));
    FForm({{-131,0,Milk},{-131,8.6,Milk},{-131,8.6,Blue},{-130,14,Blue},{-130,14,Milk},{-129,20,Milk},
        {-129,20,Red},{-126.4,24.6,Red},{-100,26.2,Red},{-79,24.4,Red},{-72,25,Red},
        {-72,25,Milk},{-58,25.6,Milk},{-58,25.6,Blue},{0,26.4,Blue},{58,25.6,Blue},{58,25.6,Milk},{72,25,Milk},
        {72,25,Red},{79,24.4,Red},{100,26.2,Red},{126.4,24.6,Red},{129,20,Red},
        {129,20,Milk},{130,14,Milk},{130,14,Blue},{131,8.6,Blue},{131,8.6,Milk},{131,0,Milk}}).Draw(Roll,18);
    const Coat Cane(0xd9b35c,.5f);
    const FForm Stub({{128,4.6,Cane},{147,4.6,Cane},{150,3.4,Cane},{151.4,0,Cane}});
    for(double Turn:{0.,UE_DOUBLE_PI})Stub.Draw(Roll.Set(V::ZeroVector,Q(V::RightVector,Turn)),8);
    for(double Z:{-77.,77.})Roll.Ring(V(0,0,Z),25.2,2.6,Gilt(),Q::Identity,18,4);

    auto Lawn=[&](double X,double Y){return V(X,Y,S.Ground(X,Y)+4.);};
    const FWay Tail{Lawn(176,0),Lawn(212,-30),Lawn(230,-84),Lawn(212,-140)};
    Rope(Cloth,Tail,2.,Glaze(Hemp,.85f),14);
    for(int K=1;K<5;++K)
    {
        const V Here=Tail(K*.25),Run=(Tail(K*.25-.04)-Here).GetSafeNormal(),Away=Run^V::UpVector;
        const Coat Bow=K%2?Red:Blue;
        for(double Side:{-1.,1.})
            Skin(Cloth,4,3,false,[&](int I,int J)
            {
                // Ribbon, gathered at the string and notched at its loose end.
                constexpr double Broad[]={2.6,7.6,10.8,9.},Puff[]={2.5,8.,7.,4.};
                const double X=.5*I-1.,Reach=8.6*J-(J==3?4.*(1.-FMath::Abs(X)):0.);
                return Here+Away*(Side*Reach)-Run*(Side*X*Broad[J])+V(0.,0.,Puff[J]*(1.-.4*X*X));
            },[&](int,int J,int,int){return Between(Milk,Bow,.5*J);});
    }
    S.Streamer(Sail,V(-38,134,212),104.,22.,Hue(Vermilion),Hue(Cream),.3);
    S.Streamer(Sail,V(-38,-134,212),118.,22.,Hue(Cobalt),Hue(Cream),.3,.22);
    S.Bed(Reel,V2(0,0),V2(92,156),3.,13.,48.);
}

// It breathed out for the last time on this hill. One of the sailmakers has
// patched the worst of it, and when the wind is in the west it can still find a
// single low note.
static void Squeezebox(FSpot& S)
{
    const int Bellows=S.Part(EPart::Timber,250);
    S.Cover(Bellows,0,0,98,184,Buried,170);
    if(!S.Painting)return;

    const Coat Dark(0x9c2230,.62f),Bright(0xe2503a,.62f),Tape(0xf6cf7c,.5f),Wood(0x3f2450,.26f),Milk(Cream,.4f),Blue(Cobalt,.3f);
    constexpr double Bow=.2,Span=750.;
    constexpr int Pleats=11,Edges=12;
    // The section of the box. Its upper corners turn in three short steps. The lower
    // ones lie in the grass and are only cut off.
    constexpr double AtX[]={108,108,78,-78,-108,-108,-102,-91.5,-78,78,91.5,102},AtZ[]={94,-94,-124,-124,-94,94,107.5,118,124,124,118,107.5};
    const FPen Pen=S.Pen(Bellows);
    // The whole box is bent into a shallow bow, both ends down. Phi is the way
    // round it, X and Up lie in the section, and Along steps out past one end.
    auto Fold=[](double Phi,double X,double Up,double Along)
    {
        return V(X,(Span+Up)*sin(Phi)+Along*cos(Phi),50.+(Span+Up)*cos(Phi)-Along*sin(Phi)-Span*cos(Bow));
    };
    // Eleven folds of card. Each climbs dark to a rounded tape and falls away bright,
    // and both of its sides sink into shade at the bottom of the fold.
    auto Pleat=[&](int I,double At,double Full)
    {
        return Fold(Bow*(2.*At/Pleats-1.),AtX[I]*Full,AtZ[I]*Full,0.);
    };
    const Coat Gutter=Glaze(Dim(Dark.Color,.5),.62f),Lee=Glaze(Dim(Bright.Color,.45),.62f),Hem=Glaze(Dim(Tape.Color,.78),.5f);
    for(int K=0;K<Pleats;++K)
    {
        Skin(Pen,Edges,1,true,[&](int I,int J){return Pleat(I,K+.41*J,J?1.:.86);},[&](int,int J,int,int){return J?Dark:Gutter;});
        Skin(Pen,Edges,2,true,[&](int I,int J){return Pleat(I,K+.41+.09*J,J==1?1.022:1.);},[&](int,int J,int,int){return J==1?Tape:Hem;});
        Skin(Pen,Edges,1,true,[&](int I,int J){return Pleat(I,K+.59+.41*J,J?.86:1.);},[&](int,int J,int,int){return J?Lee:Bright;});
    }

    for(int End:{-1,1})
    {
        const double Phi=End*Bow;
        // Each end is a turned box: a bead, a plain band, a fuller bead that rolls over
        // the edge, and a panel sunk inside it.
        constexpr double Grow[]={.85,1.06,1.06,1.09,1.09,1.065,1.065,1.065,1.065,1.09,1.085,1.045,.985,.965,.965,0.};
        constexpr double Out[]={0.,0.,0.,2.,6.5,8.5,8.5,28.5,28.5,30.5,36.,39.5,39.5,37.6,37.6,37.6};
        constexpr int First[]={0,2,6,8,14},Bands[]={1,3,1,5,1};
        for(int K=0;K<5;++K)
            Skin(Pen,Edges,Bands[K],true,[&](int I,int J)
            {
                const int Id=End>0?I:(Edges-I)%Edges,Row=First[K]+J;
                return Fold(Phi,AtX[Id]*Grow[Row],AtZ[Id]*Grow[Row],End*Out[Row]);
            },[&](int,int J,int,int){return K%2?Gilt():K==4?Glaze(Dim(Wood.Color,J?1.25:.8),.26f):Wood;});
        auto Face=[&](double U,double W){return Fold(Phi,-End*U,W,End*38.);};
        const V Ahead=Skim(Face,0.,22.,1.)-Face(0.,22.);
        const Q Level=FRotationMatrix::MakeFromZX(Ahead,V::UpVector).ToQuat();
        // The fretwork is a flower round a glazed boss.
        Floret(Pen,Face,V2(0,22),70.,Milk,Blue,Lap/16.,.6,1.6,8);
        Boss(Pen,Skim(Face,0.,22.,1.),Ahead,V2(36.5,36.5),7.,Glaze(Dim(Blue.Color,.7),.3f),Blue,20);
        Floret(Pen,Face,V2(0,22),18.,Gilt(.3f),Coat(Vermilion,.3f),Quarter-Lap/10.,7.1,1.8);
        const FForm Key({{-1,8.6,Glaze(Dim(Milk.Color,.7),.4f)},{3.8,7.4,Milk},{5.8,0,Milk}});
        for(int K=0;K<6;++K)Key.Draw(Pen.Set(Face(-62.5+25.*K,-62.+14.*(K%2)),Level),10);
        // A hand strap, padded where the hand goes and bolted down at both its feet.
        Limb(Pen,12,8,[&](double T){return Fold(Phi,FMath::Lerp(-72.,72.,T),128.+33.*sin(UE_DOUBLE_PI*T),End*18.);},
            [](double T){return 10.+2.6*sin(UE_DOUBLE_PI*T);},
            [](double T){return Glaze(Blend(Hue(0x7a3f35),Hue(0xa8604a),sin(UE_DOUBLE_PI*T)),.7f);},V::UpVector,.3);
        for(int Side:{-1,1})
            Boss(Pen,Fold(Phi,Side*66.,131.,End*18.),V(0.,sin(Phi),cos(Phi)),V2(13.5,8.5),5.5,Gilt(),Gilt(),10);
        S.Streamer(Bellows,Fold(Phi,30.,158.,End*18.),84.,15.,Hue(End>0?Cobalt:Vermilion),Hue(Cream),.45,.2*End);
    }
    // Across the front U runs down and W along the bow. The patch is stretched over
    // the folds, and every stitch climbs over the hem that it holds.
    auto Front=[&](double U,double W){return Fold(W,109.,-U,0.);};
    Carve(Pen,Front,V2(-39,.0635),V2(33.,.0485),2.6,Blue,Milk,Milk);
    for(int K=0;K<5;++K)for(double U:{-72.,-6.})
        Welt(Pen,Front,[U,K](double T){return V2(U-7.+14.*T,.025+.0192*K);},V2(0,.0026),4,4.2,Hem,Tape,.4);
    S.Bed(Bellows,V2(0,0),V2(103,180),5.,15.,50.);
}

// A clay whistle as big as a hay cart, made to call the wind down for the kites.
// It lay down here and settled like a hen. Children leave their own first
// whistles beside it, so by now it has a clutch.
static void Whistle(FSpot& S)
{
    const int Bird=S.Part(EPart::Masonry,260);
    S.Cover(Bird,0,-12,96,126,Buried,158);
    S.Cover(Bird,0,-14,58,84,158,188);
    S.Cover(Bird,0,-142,34,38,158,236);
    // The curved neck of the whistle joins the belly to the mouthpiece.
    // Without this span a shot can pass through the solid clay.
    S.Cover(Bird,0,137,54,24,77,152);
    S.Cover(Bird,0,186,34,26,112,200);
    if(!S.Painting)return;

    const Coat Milk(0xffeed4,.2f),Night(Cobalt,.16f),Red(Vermilion,.18f),Sun(0xf4a62a,.18f),Hollow(Soot,.8f);
    const FPen Pen=S.Pen(Bird);
    // Along the back +Z runs to the mouthpiece and -Y is up.
    constexpr double Top=-Quarter;
    const FPen Long=Pen.Set(V(0,0,66),Q(V::ForwardVector,-Quarter));
    const FForm Belly({{-180,0,0,Milk,0,-6},{-178,24,26.5,Milk,0,-6},{-171,60,66,Milk,0,-5.5},{-158,88,96,Milk,0,-4},{-136,109,118.5,Milk,0,-1.5},
        {-104,120.5,129.5,Milk},{-60,124.2,132.2,Milk},{-10,124.2,132.2,Milk},{40,122,129,Milk,0,-1},{78,116.5,122.5,Milk,0,-5.5},
        {95,112.4,118.4,Milk,0,-9.4},{108,108,114,Milk,0,-13}},3.);
    // The neck swings up out of the belly and opens in a bell. Its rings lean with it,
    // so it stays a round pipe all the way. Each has a station that carries on from the
    // belly's, then how far along and how high it stands, its lean, and its section.
    constexpr double Neck[][7]={{108,108,13,0,108,114,3},{116,115.6,18.2,.012,103.4,106.6,2.95},{124,122.7,24.5,.033,97,98,2.9},{140,136.7,39,.077,82,81.5,2.7},
        {154,149.5,56,.117,66,64.6,2.5},{166,161.7,72.2,.172,55.5,51,2.35},{176,173.2,87.2,.243,46.5,40.4,2.2},{184,183,98.5,.309,41.5,34.6,2.2},
        {194,192.2,107.7,.347,37.8,31.6,2.2},{208,203,118.5,.379,34.4,29,2.2},{220,212.5,127,.415,32.6,27.9,2.2},{224,216.5,130.7,.43,33.8,29,2.2},
        {228,220.5,134.2,.445,37.2,32.6,2.2},{231,223.8,136.8,.455,38.6,34,2.2},{233,225.8,138.2,.46,36.6,32,2.2},{235,225.2,137.8,.46,30.5,26,2.2},
        {240,218,131.9,.44,24,19.6,2.2},{246,209,123.8,.4,0,0,2.2}};
    auto Collar=[&](int K,double A)
    {
        const double* N=Neck[K];
        const V2 P=Rim(A,N[4],N[5],N[6]);
        return V(P.X,P.Y*cos(N[3])-N[2],N[1]+P.Y*sin(N[3]));
    };
    // The whole bird by bearing and station, for everything that is painted on it.
    auto Shape=[&](double A,double W)
    {
        if(W<=108.)return Belly(A,W);
        int K=0;
        while(K<16 && Neck[K+1][0]<=W)++K;
        return FMath::Lerp(Collar(K,A),Collar(K+1,A),(W-Neck[K][0])/(Neck[K+1][0]-Neck[K][0]));
    };
    // One skin from the tail feathers to the first band, and one for each band after it. The
    // light runs on from each into the next, so only the glaze changes along the pipe.
    constexpr int Around=32,Down=11;
    auto Column=[](int I){return Bearing(I,Around,124.2,132.2,3.);};
    Skin(Long,Around,Down+5,true,[&](int I,int J){return J<Down?Belly.Point(J,Column(I)):Collar(J-Down,Column(I));},[&](int,int,int,int){return Milk;});
    auto Band=[&](int From,int To,const Coat& Low,const Coat& High)
    {
        const int Here=Long.Mesh.P.Num();
        Skin(Long,Around,To-From,true,[&](int I,int J){return Collar(From+J,Column(I));},
            [&](int,int J,int,int){return Between(Low,High,double(J)/(To-From));});
        Fuse(Long.Mesh,Here-Around,Around);
    };
    Band(5,7,Night,Night);
    Band(7,8,Red,Red);
    Band(8,10,Night,Night);
    Band(10,15,Gilt(),Gilt());
    Band(15,17,Glaze(Dim(Hue(Soot),1.6),.8f),Hollow);

    // Painted shapes lie in the glaze and take its light. Each is a shade deeper at
    // its edge, as brushwork is.
    auto Glyph=[&](V2 Mid,int Corners,int Rings,double Lift,const Coat& Ink,const auto& Outline)
    {
        Drape(Long,Shape,Corners,Rings,[&](int I,int J)
        {
            const V2 P=Mid+Outline(Lap*I/Corners)*(1.-double(J)/Rings);
            return V(P.X,P.Y,Lift);
        },[&](int,int J){return J?Ink:Coat(Dim(Ink.Color,.72),Ink.Rough);});
    };
    for(double Side:{0.,UE_DOUBLE_PI})
    {
        const double Up=Side>0.?1.:-1.;
        const V2 Wing(Side+.42*Up,-16);
        Glyph(Wing,28,3,1.6,Night,[](double A){return V2(.5*cos(A)*(1.-.45*sin(A)),84.*sin(A));});
        const Coat Quill[]={Red,Sun,Milk};
        for(int K=0;K<3;++K)
        {
            Glyph(Wing+V2(.23*Up*(1-K),10.-8.*K),16,2,3.,Quill[K],[](double A){return V2(.088*cos(A)*(1.-.4*sin(A)),44.*sin(A));});
            const V2 Dot=Wing+V2(.21*Up*(1-K),-52.);
            Enamel(Long,Shape,Dot,Measure(Shape,Dot,6.4),12,Glaze(Dim(Milk.Color,.82),.2f),Milk,1.,3.8);
        }
        const double Low=Side-.17*Up;
        Stripe(Long,Shape,[Low](double T){return V2(Low+.05*sin(26.*T),FMath::Lerp(-150.,124.,T));},V2(.032,0),52,Night,1.4);
        Stripe(Long,Shape,[=](double T){return V2(Low+.085*Up+.05*sin(26.*T),FMath::Lerp(-150.,124.,T));},V2(.013,0),52,Red,1.4);
    }
    // Finger holes. Each has a rolled gilt rim with the dark of the pipe inside it.
    constexpr double Stops[][2]={{-.36,-62},{.36,-62},{-.33,-8},{.33,-8},{0,44}};
    for(const auto& Stop:Stops)
    {
        const V2 Mid(Top+Stop[0],Stop[1]),Size=Measure(Shape,Mid,1.);
        Skin(Long,14,3,true,[&](int I,int J)
        {
            constexpr double Round[]={14.5,12.6,9.8,8.4},Lift[]={-.4,2.8,2.4,.5};
            const V2 P=Mid+Size*V2(cos(Lap*I/14.),sin(Lap*I/14.))*Round[J];
            return Skim(Shape,P.X,P.Y,Lift[J]);
        },[](int,int J,int,int){return J==3?Glaze(Dim(Hue(Brass),.4),.3f,.5f):Gilt();});
        Enamel(Long,Shape,Mid,Size*8.9,14,Hollow,Hollow,1.,.3);
    }
    Enamel(Long,Shape,V2(Top,207.),V2(.5,7.),16,Hollow,Hollow,1.,1.2);
    for(int K=0;K<10;++K)
    {
        const Coat Ink=K%2?Sun:Red;
        Enamel(Long,Shape,V2(Top+.4*(K-4.5),K%2?-134.:-126.),V2(.09,13),8,Glaze(Dim(Ink.Color,.72),.18f),Ink,.74,1.6);
    }

    const FPen Face=Pen.Set(V(0,-142,200));
    const FForm Head({{-42,0,Milk},{-40,13.5,15.5,Milk},{-34,26,30,Milk},{-22,37.4,43,Milk},{-7,43.4,49.4,Milk},{9,44.4,50.4,Milk},
        {9,44.4,50.4,Night},{20,40.2,45.6,Night},{30,31,35.2,Night},{38,17.6,20,Night},{42,0,Night}});
    Fired(Face,Head,22);
    for(int Side:{-1,1})
    {
        const double A=-Quarter+.96*Side;
        const V Out(cos(A),sin(A),0.),Eye=Head(A,-3.);
        Boss(Face,Eye-Out*1.2,Out,V2(8.8,7.8),7.2,Coat(Soot,.08f),Coat(Soot,.08f),14);
        Face.Ball(Eye+Out*3.7+V(0,0,2.6),V(2.3,2.3,2.3),Coat(Cream,.2f,0.f,.4f),6);
        Enamel(Face,Head,V2(-Quarter+1.46*Side,-15.),V2(.2,8.5),14,Glaze(Dim(Red.Color,.8),.18f),Red,1.,1.2);
    }
    // The beak is full at its root and a little hooked, with a line to part it.
    const Coat Ripe=Between(Sun,Red,.55);
    const FForm Beak({{-12,18.5,16.5,Sun},{0,17.2,14.6,Sun},{12,13.4,10.6,Sun},{23,8,5.9,Ripe,0,-.9},{32,3.2,2.4,Red,0,-2.6},{36,0,0,Red,0,-3.8}});
    const FPen Bill=Pen.Set(V(0,-186,196),Q(V::ForwardVector,Quarter+.14));
    Beak.Draw(Bill,12);
    for(double Side:{0.,UE_DOUBLE_PI})
        Stripe(Bill,Beak,[Side](double T){return V2(Side,FMath::Lerp(1.,31.,T));},V2(.07,0),4,Coat(0x8f3a1c,.4f),.5);
    // The comb is one piece in three lobes, with six stations to each of them. They close up
    // toward both of its tips, which is what rounds those. End is how far off the nearer tip
    // is. It is exactly nothing at either one, so both of them close in a clean fan.
    const FWay Crest{V(0,-190,230),V(0,-170,239),V(0,-146,246),V(0,-122,239),V(0,-104,226)};
    auto End=[](double T)
    {
        const double Even=FMath::Min(T,1.-T);
        return Even<1./3.?pow(3.*Even,1.6)/3.:Even;
    };
    Limb(Pen,18,8,[&](double T){return Crest(T<.5?End(T):1.-End(T));},[&](double T)
    {
        const double A=UE_DOUBLE_PI*End(T);
        return (3.4+3.8*FMath::Abs(sin(3.*A)))*pow(sin(A),.35);
    },[&](double){return Red;},V::UpVector,2.1);
    Pen.Ring(V(0,-140,184),46.,6.5,Coat(0x2f9c86,.75f),Q::Identity,22,6);
    S.Streamer(Bird,V(38,-146,182),90.,17.,Hue(0x2f9c86),Hue(0xf4d06a),.4);

    S.Bed(Bird,V2(0,-24),V2(109,144),3.,18.,52.);
    const FForm Egg({{-15,0,Milk},{-13,7,Milk},{-8,11.3,Milk},{-3,13,Milk},{-3,13,Night},{3,13.1,Night},
        {3,13.1,Milk},{9,11,Milk},{14,6.6,Between(Milk,Red,.35)},{17,0,Red}});
    constexpr double Clutch[][3]={{139,18,.4},{152,42,-.5},{133,58,.9}};
    for(const auto& C:Clutch)
        Fired(Pen.Set(V(C[0],C[1],S.Ground(C[0],C[1])+10.),Q(V::UpVector,3.*C[2])*Q(V::RightVector,C[2])),Egg,12);
}

// ---- Saltglass flats. Pale blue ground under a violet sky, so whatever the
// parade left is warm, and only what has grown here since is crystal.

// The crystal cutters' sled snapped a runner, sat down through the crust and was
// left until somebody could fetch a carpenter. Cut crystal goes on growing when
// nobody is watching, so there is a good deal more of the load than there was.
static void Sleigh(FSpot& S)
{
    const int Sled=S.Part(EPart::Timber,260),Load=S.Part(EPart::Glass,140,Sled);
    S.Cover(Sled,0,0,92,148,Buried,106);
    S.Cover(Sled,0,139,76,14,106,180);
    S.Cover(Sled,92,-196,11,46,40,174);
    S.Cover(Sled,-92,-204,11,38,14,84);
    S.Cover(Load,0,-14,66,94,106,164);
    S.Cover(Load,0,-12,40,50,164,218);
    if(!S.Painting)return;

    const Q Sunk(V::ForwardVector,.035);    // a little nose down
    const Tint Wine=Hue(0x5c1a3a),Flame=Hue(0xdb4530);
    const Coat Quilt(0xf3ab3d,.75f),Frost(0xeaf8f6,.6f);
    const FPen Pen=S.Pen(Sled,V::ZeroVector,Sunk);
    // The tub by bearing, and by the share of the way up to a rail that sweeps
    // high behind the driver.
    auto Tub=[](double U,double W)
    {
        const double End=sin(U),Rail=104.+80.*FMath::SmoothStep(.55,.95,End)+20.*FMath::SmoothStep(.55,.95,-End);
        const double Swell=12.*sin(2.2*W);
        const V2 P=Rim(U,76.+Swell,140.+Swell,4.);
        return V(P.X,P.Y,W*Rail);
    };
    // Its columns crowd at the corners, which is also where the rail sweeps up.
    constexpr int Staves=40;
    auto Stave=[](int I){return Bearing(I,Staves,88.,152.,4.);};
    Skin(Pen,Staves,6,true,[&](int I,int J)
    {
        constexpr double Way[]={-.7,0.,.2,.42,.64,.8,.9};
        return Tub(Stave(I),Way[J]);
    },[&](int,int J,int,int){return Glaze(Blend(Wine,Flame,(J-1)*.2),.2f);});
    // The rail is a full roll of gilt that turns down a little on the inside.
    Skin(Pen,Staves,5,true,[&](int I,int J)
    {
        constexpr double In[]={0.,0.,0.,.985,.925,.9},Up[]={0.,0.,0.,3.4,2.6,-4.};
        const double U=Stave(I);
        if(J<3)return Skim(Tub,U,J==0?.9:J==1?.925:.975,J==0?0.:J==1?2.6:2.8);
        const V Lip=Tub(U,1.);
        return V(Lip.X*In[J],Lip.Y*In[J],Lip.Z+Up[J]);
    },[&](int,int J,int,int){return J==0 || J==5?Glaze(Dim(Hue(Brass),.62),.3f,.5f):Gilt();});
    // Inside it is quilted down to the boards, drawn in along ten seams.
    auto Puff=[](int I){return pow(FMath::Abs(sin(UE_DOUBLE_PI*I/4.)),.7);};
    Skin(Pen,Staves,3,true,[&](int I,int J)
    {
        constexpr double In[]={.9,.89,.875,.85},Full[]={0.,.035,.035,0.};
        const V Lip=Tub(Stave(I),1.);
        const double Out=In[J]-Full[J]*Puff(I);
        return V(Lip.X*Out,Lip.Y*Out,FMath::Lerp(Lip.Z-4.,90.,J/3.));
    },[&](int I,int J,int,int){return Glaze(Dim(Quilt.Color,J==0 || J==3?.7:.66+.4*Puff(I)),.75f);});
    Skin(Pen,Staves,1,true,[&](int I,int J)
    {
        const V Lip=Tub(Stave(I),1.);
        return J?V(0.,0.,93.):V(Lip.X*.85,Lip.Y*.85,90.);
    },[&](int,int,int,int){return Frost;});
    // A salt star on each side, cut like the rose of a compass, so every point has a
    // bright face and a dark one. It lies between two volutes in relief.
    auto Star=[&](double Side,V2 Size,double Low,double High,const Coat& Bright,const Coat& Shade)
    {
        Skin(Pen,16,1,true,[&](int I,int J)
        {
            const double A=Lap*I/16.,R=I%2?.52:1.;
            return J?Skim(Tub,Side,.56,High):Skim(Tub,Side+Size.X*R*cos(A),.56+Size.Y*R*sin(A),Low);
        },[&](int,int,int Col,int){return Col%2?Shade:Bright;},ELook::Cut);
    };
    for(double Side:{0.,UE_DOUBLE_PI})
    {
        Star(Side,V2(.34,.27),.4,4.6,Coat(Cream,.3f),Glaze(Dim(Hue(Cream),.7),.3f));
        Star(Side,V2(.21,.17),2.5,7.,Glaze(Hue(0x37bccb),.1f,.1f,.2f),Glaze(Hue(0x147c8c),.1f,.1f,.2f));
        const V Seat=Skim(Tub,Side,.56,6.2);
        Boss(Pen,Seat,Skim(Tub,Side,.56,7.2)-Seat,V2(6,6),4.2,Gilt(),Gilt(.3f),10);
        // A spot on this side in centimetres, along from the middle and up from the
        // ground. A volute that is laid out so stays round where the rail sweeps up.
        auto Panel=[&](double Far,double Up)
        {
            const double U=Side+atan2(Far,87.*pow(1.-pow(Far/151.,4.),.25));
            return V2(U,Up/Tub(U,1.).Z);
        };
        for(double Way:{-1.,1.})
        {
            Scroll(Pen,Tub,[&](double T)
            {
                const double A=-2.3+8.2*T,R=28.-23.*T;
                return Panel(Way*(80.+R*cos(A)),66.+R*sin(A));
            },24,[](double T){return 4.3*sqrt(FMath::Min(1.,T*12.))*(1.-.4*T);},Glaze(Dim(Hue(Brass),.7),.3f,.5f),Gilt());
            Stud(Pen,Tub,Panel(80.*Way,66.),6.6,5.2,Gilt(.2f));
        }
    }

    // A runner by the share of its length. It comes up out of the crust at the
    // front and winds itself into a curl.
    auto Curl=[](double A){const double R=90.-9.*A;return V2(-R*sin(A),-R*cos(A));};
    auto Runner=[&](double X,double T)
    {
        if(T<.2)return V(X,FMath::Lerp(170.,-170.,5.*T),26.+14.*FMath::Square(1.-5.*T));
        const V2 P=Curl(9.5*(T-.2));
        return V(X,P.X-170.,P.Y+116.);
    };
    // Three stations do for the straight, and all the others go round the curl.
    auto Pace=[](double T,int Steps,double End){const double K=T*Steps;return K<3.?K*.2/3.:.2+(End-.2)*(K-3.)/(Steps-3.);};
    auto Ice=[](double T){return Glaze(Blend(Hue(0x118ea6),Hue(0xc8fbff),T),.07f,.05f,.3f);};
    // The ice is ground in six long flats. Each is a strip of its own, so the edges
    // between them stay sharp while the light runs unbroken round the curl. Across is
    // square to the plane that the curl lies in.
    auto Grind=[](const FPen& At,int Steps,V Across,const auto& Path,const auto& Girth,const auto& Dye)
    {
        for(int Side=0;Side<6;++Side)
            Skin(At,1,Steps,false,[&](int I,int J)
            {
                const double T=double(J)/Steps,A=Lap*(Side+I)/6.,R=Girth(T);
                const V Along=(Path(FMath::Min(T+.002,1.))-Path(FMath::Max(T-.002,0.))).GetSafeNormal();
                return Path(T)+Across*(R*cos(A))+(Along^Across)*(R*sin(A));
            },[&](int,int J,int,int)
            {
                const Coat Lit=Dye(double(J)/Steps);
                return Coat(Dim(Lit.Color,Side%2?1.12:.88),Lit.Rough,Lit.Metal);
            });
    };
    Grind(Pen,33,V::ForwardVector,[&](double T){return Runner(92.,Pace(T,33,1.));},[&](double T){return 10.5-4.5*Pace(T,33,1.);},
        [&](double T){return Ice(Pace(T,33,1.));});
    Grind(Pen,9,V::ForwardVector,[&](double T){return Runner(-92.,Pace(T,9,.326));},[](double T){return T<.95?10.2:0.;},Ice);
    Pen.Ball(Runner(92.,1.),V(8,11,11),Gilt(.2f),10);
    const FForm Clasp({{-6.3,8.8,Gilt()},{-5.2,13.4,Gilt()},{5.2,13.4,Gilt()},{6.3,8.8,Gilt()}});
    for(double X:{-92.,92.})
    {
        Pen.Ball(Runner(X,0.),V(12,8,12),Gilt(),10);
        for(double T:{.04,.1,.16})Clasp.Draw(Pen.Set(Runner(X,T),Q(V::ForwardVector,-Quarter)),10);
    }
    // The rest of the broken one lies where it fell.
    const FPen Snapped=S.Pen(Sled,V(-16,-222,S.Ground(-16,-222)+6.),Q(V::UpVector,.5)*Q(V::RightVector,.06));
    Grind(Snapped,24,V::UpVector,[&](double T){const V2 P=Curl(1.3+6.3*T);return V(P.X,P.Y,0.);},
        [](double T){return T<.01 || T>.99?0.:9.8-4.4*T;},[&](double T){return Ice(.35+.65*T);});

    // The load: where each crystal stands, how it leans, how thick and how long.
    const FPen Crystal=S.Pen(Load,V::ZeroVector,Sunk);
    constexpr double Spars[][6]={{0,-8,.04,-.08,37,150},{30,-58,.3,-.42,28,112},{-32,-52,-.4,-.3,27,108},{34,30,.34,.24,29,116},
        {-32,34,-.34,.3,27,118},{4,62,.1,.42,24,98},{48,-14,.5,-.04,23,84},{-48,-8,-.46,.06,22,90},{2,-92,0,-.5,23,88},
        {46,-92,.36,-.4,17,62},{-44,-94,-.3,-.35,16,58},{48,64,.4,.3,17,64},{-46,66,-.3,.36,16,60}};
    // Cut crystal has six broad faces, with narrow ground edges between them to catch
    // the light, and a point that stands a little off its middle.
    auto Gem=[](const FPen& At,double Radius,double Length,Tint Root,Tint Tip)
    {
        Skin(At,12,3,true,[&](int I,int J)
        {
            constexpr double Share[]={.84,1.,.44,0.},Lean[]={0.,0.,.1,.2};
            const double A=Lap*(I/2)/6.+(I%2?.2:0.),R=Radius*Share[J],Up=J==0?0.:Length-Radius*(J==1?1.5:J==2?.4:0.);
            return V(R*cos(A)+Radius*Lean[J],R*sin(A)-.6*Radius*Lean[J],Up);
        },[&](int,int J,int Col,int)
        {
            const Tint Deep=Blend(Root,Tip,J==0?0.:J==1?.65:1.);
            return Col%2?Glaze(Deep,.07f,.05f,.3f):Glaze(Blend(Deep,Tip,.75),.06f,.05f,.42f);
        },ELook::Cut);
    };
    for(int K=0;K<13;++K)
    {
        const double* P=Spars[K];
        const bool Violet=K%3==1;
        Gem(Crystal.Set(V(P[0],P[1],86.),Q::FindBetweenNormals(V::UpVector,V(P[2],P[3],1.).GetSafeNormal())),P[4],P[5],
            Hue(Violet?0x6a4fc4:0x14899f),Hue(Violet?0xf6dcff:0xdcfff8));
    }

    Limb(Pen,16,7,FWay{V(50,146,150),V(52,158,216),V(50,146,262),V(48,116,268),V(48,102,250)},[](double T){return 4.-1.2*T;},[](double){return Gilt();});
    S.Lamp(Sled,V(48,93,232),14.);
    S.Streamer(Sled,V(52,150,222),92.,17.,Hue(Vermilion),Hue(0xffd0a0));
    S.Bed(Sled,V2(0,0),V2(84,148),4.,20.,54.);
    S.Crust(Sled,{V(114,104,36),V(110,-58,27),V(-114,40,34),V(-40,172,30)});
}

// The sea went out of these flats an age ago and left one glassful behind, with
// the ship that used to sail on it. The bottle cracked in last winter's frost. The
// ship had both fans up within the hour, and has been waiting for the tide since.
static void Bottle(FSpot& S)
{
    const int Glass=S.Part(EPart::Glass,250),Ship=S.Part(EPart::Timber,110,Glass);
    S.Cover(Glass,0,22,97,150,Buried,132);
    S.Cover(Glass,0,22,76,146,132,160);
    S.Cover(Glass,0,-192,34,64,22,98);
    S.Cover(Ship,0,12,18,62,160,180);
    if(!S.Painting)return;

    // The bottle lies along +Z with its cork towards -Y, and +Y is up. For every
    // station: its place and its girth.
    constexpr double Along[]={-158,-164.5,-175,-180,-178.5,-170.5,-158,-142,-66,10,86,101,115,127.5,136,142.3,150,158.5,167.5,179,194,212};
    constexpr double Girth[]={0,42,68,83,93.5,100.6,103.5,104,104,104,104,102.2,97.2,89.4,82.4,76,67,55.4,45.6,38.8,35.7,35};
    constexpr double Level=76.;    // how high the water stands above the axis
    const FPen Pen=S.Pen(Glass),Long=S.Pen(Glass,V(0,0,60),Q(V::ForwardVector,Quarter));
    // The glass by bearing and by the number of a station.
    auto Vial=[&](double U,double W)
    {
        const int K=FMath::Clamp(int(W),0,20);
        auto Ring=[&](int J)
        {
            const double R=Girth[J];
            const V2 P=Rim(U,R,R,FMath::Clamp(.6+R/40.,2.,3.2));
            return V(P.X,P.Y,Along[J]);
        };
        return FMath::Lerp(Ring(K),Ring(K+1),W-K);
    };
    // How far round from the top the water begins. It runs out along the shoulder.
    auto Shore=[&](int J)
    {
        const double R=Girth[J],Corner=FMath::Clamp(.6+R/40.,2.,3.2);
        return R>Level?atan2(R*pow(1.-pow(Level/R,Corner),1./Corner),Level):0.;
    };
    auto Sea=[](double Up){return Glaze(Blend(Hue(0x123468),Hue(0x1fb3a4),(Up+70.)/146.),.1f,.05f,.1f);};
    const Coat Air(0xd9f4f2,.08f,0.f,.25f),Shine(0xe9fffb,.1f,0.f,.3f),Foam(Cream,.3f,0.f,.2f);
    // Below the water the glass is painted as what is inside. All of it takes its light
    // from one surface, so nothing shows where the painting changes.
    constexpr int Around=32;
    auto Wet=[&](int I,int J){const double From=Shore(J);return V(Quarter+FMath::Lerp(From,Lap-From,double(I)/Around),FMath::Max(double(J),.002),0.);};
    Drape(Long,Vial,Around,21,Wet,[&](int I,int J)
    {
        const V At=Wet(I,J);
        return Sea(J<3?-70.:Vial(At.X,At.Y).Y);
    });
    // How far round the break has opened it, tooth by tooth.
    constexpr double Broke[]={-112,-94,-78,-62,-44,-26,-8,10,28,44,60,74,86},Gape[]={0,.3,.6,.42,.72,.55,.76,.56,.7,.38,.52,.18,0};
    auto Tooth=[&](int K,double Side){return Gape[K]*(Side>0.?1.:K%2?.86:1.08);};
    auto Flank=[](double U,double W){const V2 P=Rim(U,104.,104.,3.2);return V(P.X,P.Y,W);};
    for(double Side:{-1.,1.})
    {
        // The glass above the water, whole at both ends: six stations, then the thirteen
        // teeth, then five stations more. Its foot is lapped under the painted part.
        Drape(Long,Vial,4,23,[&](int I,int J)
        {
            constexpr double Share[]={0.,.5,.72,.87,1.};
            const int K=J-6,Id=Side>0.?I:4-I;
            const bool Torn=K>=0 && K<13;
            const double W=Torn?7.+(Broke[K]+142.)/76.:J<6?J+2.:J-8.;
            const double Head=Torn?Tooth(K,Side):0.,Foot=Shore(Torn?7:int(W))+.04;
            return V(Quarter+Side*FMath::Lerp(Head,Foot,Share[Id]),W,Id==4?-.4:0.);
        },[&](int I,int J)
        {
            const int Id=Side>0.?I:4-I;
            return Id==4?Between(Air,Sea(76.),.45):Id==0 && J>6 && J<18?Shine:Air;
        });
        // The broken edge: a bright chipped lip and the thickness of the glass behind it,
        // with a smaller tooth between every two. The lip is wider there, because a small
        // tooth stands out beyond the glass that the lip has to cover.
        Skin(Long,2,24,false,[&](int I,int J)
        {
            constexpr double Lift[]={.7,.4,-3.6};
            const int K=J/2,Next=FMath::Min(K+1,12),Id=Side>0.?2-I:I;
            const double Turn=J%2?.5*(Tooth(K,Side)+Tooth(Next,Side))-.07:Tooth(K,Side);
            const double Back=Id==0?(J%2?.13:.055):Id==1?-.01:.02;
            const double W=7.+(FMath::Lerp(Broke[K],Broke[Next],J%2?.5:0.)+142.)/76.;
            return Skim(Vial,Quarter+Side*FMath::Max(Turn+Back,0.),W,Lift[Id]);
        },[&](int,int,int Col,int){return (Col==0)==(Side>0.)?Glaze(Dim(Shine.Color,.8),.06f,0.f,.4f):Shine;},ELook::Cut);
        Stripe(Long,Flank,[Side](double T){const double W=FMath::Lerp(-148.,100.,T);return V2(Quarter+Side*(.885+.012*sin(.11*W)),W);},V2(.02,0),34,Foam,1.4);
        Enamel(Long,Flank,V2(Quarter+Side*1.07,-57.),V2(.021,76.),14,Shine,Shine,1.,1.1);
        Enamel(Long,Flank,V2(Quarter+Side*1.07,49.),V2(.021,16.),12,Shine,Shine,1.,1.1);
    }
    // It kept its fish as well: how far up the flank, how far along, and how big.
    constexpr double Shoal[][3]={{-.06,-74,1.},{.3,-14,.72},{.02,50,.86}};
    for(double Side:{0.,UE_DOUBLE_PI})for(const auto& F:Shoal)
    {
        const double K=F[2];
        const V2 Mid(Side+(Side>0.?-F[0]:F[0]),F[1]);
        const Coat Scales(K>.9?Vermilion:0xffa63au,.2f,0.f,.3f),Fin=Glaze(Dim(Scales.Color,.66),.2f,0.f,.2f);
        Drape(Long,Flank,18,2,[&](int I,int J)
        {
            const double A=Lap*I/18.,R=1.-.5*J;
            return V(Mid.X+.125*K*R*cos(A)*(1.+.3*sin(A)),Mid.Y+27.*K*R*sin(A),1.5);
        },[&](int,int J){return J?Scales:Fin;});
        // The tail opens out behind it in a fork.
        Drape(Long,Flank,4,2,[&](int I,int J)
        {
            constexpr double Broad[]={.15,.085,.03},Back[]={-45.,-33.,-20.};
            const double X=.5*I-1.;
            return V(Mid.X+X*Broad[J]*K,Mid.Y+(Back[J]+(J==0?10.*(1.-FMath::Abs(X)):0.))*K,1.3);
        },[&](int,int J){return J?Scales:Fin;});
        Stud(Long,Flank,Mid+V2(0,15.*K),6.*K,3.7,Coat(Soot,.1f));
    }
    const Coat Stem=Sea(-16.),Lip=Sea(76.),Cork(0xc98d5a,.9f),Wax(Vermilion,.35f);
    FForm({{207,35.2,Stem},{210.5,39,Between(Stem,Lip,.5)},{215,44.4,Lip},{220,46.4,Lip},{227,45.8,Lip},{231.5,42,Lip},{232.6,36.5,Lip},
        {230.5,31.4,Stem},{226,30,Stem},{226,30,Cork},{245,32.8,Cork}}).Draw(Long,22);
    // Sealing wax, which ran down the cork a little before it set.
    Skin(Long,22,5,true,[&](int I,int J)
    {
        constexpr double Up[]={244.,246.,250.5,255.5,259.,260.5},Out[]={0.,35.6,36.6,33.4,23.,0.};
        const double A=Lap*I/22.,Run=pow(FMath::Max(0.,cos(5.*A+.6)),3.),Z=Up[J]-(J==0?10.5*Run:J==1?2.5*Run:0.);
        const double R=J==0?30.7+.147*(Z-226.):Out[J];
        return V(R*cos(A),R*sin(A),Z);
    },[&](int,int J,int,int){return J?Wax:Glaze(Dim(Hue(Vermilion),.7),.35f);});
    const int Loose=Long.Mesh.P.Num();
    Long.Ring(V(0,0,190),37.5,4.2,Coat(0xe3bf84,.85f),Q::Identity,26,6);
    Twine(Long.Mesh,Loose,6);
    S.Streamer(Glass,V(38,-190,58),84.,15.,Hue(Vermilion),Hue(0xffc08a));

    // The last of the sea, up to the edge of the glass.
    auto Swell=[](int I,int J)
    {
        const double X=17.12*(I-5),Y=17.17*J-90.,Calm=1.-.8*FMath::Square(X/86.);
        return V(X,Y,135.5+Calm*(2.7*sin(.075*Y+.03*X)+1.8*sin(.06*X-.05*Y+1.)));
    };
    Skin(Pen,10,12,false,Swell,[&](int I,int J,int,int)
    {
        return Glaze(Blend(Hue(0x12938f),Hue(0xb2f7df),FMath::Square((Swell(I,J).Z-131.)/9.)),.07f,0.f,.12f);
    });

    const FPen Hull=S.Pen(Ship,V(0,12,135)),Deck=S.Pen(Ship),Sail=S.Cloth(Ship);
    const Coat Boards(0xe0a25c,.6f),Red(Vermilion,.3f),Milk(Cream,.35f);
    // Two lines shape her. The sheer gives half her beam, the place and the height of
    // the rail, and the keel runs below it from the same stem to the same stern.
    const FWay Sheer{V(0,-80,62),V(9,-62,45),V(18,-32,31),V(21,8,27),V(18,44,33),V(13,62,47),V(0,68,46)};
    const FWay Keel{V(0,-80,57),V(0,-62,10),V(0,-32,-8),V(0,8,-10),V(0,44,-7),V(0,62,8),V(0,68,30)};
    // The deck is laid plank by plank, so that every one of them keeps its grain.
    Skin(Hull,4,12,false,[&](int I,int J)
    {
        const V Rail=Sheer(J/12.);
        const double X=.5*I-1.;
        return V(X*Rail.X,Rail.Y,Rail.Z-5.*(1.-X*X));
    },[&](int,int,int,int){return Boards;},ELook::Inlaid);
    for(double Side:{-1.,1.})
    {
        // Red above and cream below, round the turn of the bilge.
        for(int Tier:{0,2})
            Skin(Hull,2,12,false,[&](int I,int J)
            {
                constexpr double Out[]={1.,.97,.8,.46,0.},Sunk[]={0.,.3,.57,.84,1.};
                const int K=Tier+(Side>0.?I:2-I);
                const V Rail=Sheer(J/12.);
                return V(Side*Out[K]*Rail.X,Rail.Y,FMath::Lerp(Rail.Z,Keel(J/12.).Z,Sunk[K]));
            },[&](int,int,int,int){return Tier?Milk:Red;});
        Limb(Hull,12,5,[&](double T){const V Rail=Sheer(T);return V(Side*Rail.X,Rail.Y,Rail.Z);},[](double){return 2.2;},[](double){return Gilt();});
    }
    // Festival fans for sails, pleated like the paper ones. Every other fold is in
    // the shade, and each fan turns on a gilt rivet.
    const Tint Dyes[]={Hue(Vermilion),Hue(Cream),Hue(0xf4a72c)};
    auto Fan=[&](V Foot,double Size,double Lean,double Spread,int Folds)
    {
        Skin(Sail,2*Folds,3,false,[&](int I,int J)
        {
            constexpr double Out[]={.2,.6,.86,1.};
            const double A=Lean+Spread*(.5*I/Folds-.5),R=Size*Out[J];
            return Foot+V((I%2?-.035:.035)*R+9.*Out[J]*Out[J],R*sin(A),R*cos(A));
        },[&](int,int J,int Col,int Row){return Coat(Dim(Dyes[Row],Col%2?.84:1.04),.02f+.09f*J);},ELook::Cut);
        Deck.Ball(Foot,V(5.5,6,6),Gilt(),8);
    };
    Fan(V(-3,24,166),86.,.06,2.5,9);
    Fan(V(5,-40,172),52.,-.32,2.1,7);
    Deck.Rod(V(-3,24,156),V(-3,24,262),2.8,Boards,8);
    Deck.Ball(V(-3,24,264),V(5,5,5),Gilt(),8);
    Deck.Rod(V(5,-40,160),V(5,-56,222),2.2,Boards,8);
    Deck.Rod(V(0,78,178),V(0,84,196),2.2,Gilt(),8);
    S.Streamer(Ship,V(-3,24,258),62.,12.,Hue(Cobalt),Hue(Cream),.2);
    S.Lamp(Ship,V(0,84,207),8.5);
    S.Bed(Glass,V2(0,20),V2(95,154),3.2,17.,50.);
    S.Crust(Glass,{V(114,-64,32),V(108,132,38),V(-114,10,34),V(34,-168,24)});
}

// The tide left in such a hurry that it forgot the diver's helmet. A goldfish has
// the use of it now. Somebody keeps a light on behind the glass, and the coral on
// its shoulder has not noticed that anything is different.
static void Helmet(FSpot& S)
{
    const int Dome=S.Part(EPart::Masonry,270);
    S.Cover(Dome,0,0,97,138,Buried,158);
    S.Cover(Dome,0,0,58,82,158,206);
    if(!S.Painting)return;

    const Tint Copper=Hue(0xb9552f),Sun=Hue(0xf4a968);
    const Coat Old=Glaze(Blend(Hue(0x2f8f86),Copper,.25),.42f,.25f),Warm=Glaze(Copper,.34f,.3f),Mid=Glaze(Blend(Copper,Sun,.5),.3f,.3f),Fine=Glaze(Sun,.28f,.3f);
    const Coat Night(Cobalt,.2f),Milk(Cream,.3f);
    const FPen Pen=S.Pen(Dome);
    const Coat Shaded(Dim(Warm.Color,.7),Warm.Rough,Warm.Metal),Tarnish=Glaze(Dim(Hue(Brass),.6),.3f,.5f);
    // The copper is darkest where it meets a ring, and brightest over the crown.
    const FForm Body({{Buried,112,154,Old},{12,116.8,160.8,Old},{34,107,149,Between(Old,Warm,.7)},
        {34,107,149,Gilt()},{37.5,109.8,151.8,Gilt()},{43.5,108.4,150.2,Gilt()},{46,98,138,Tarnish},
        {46,98,138,Night},{64,98,138,Night},
        {64,98,138,Tarnish},{69,102,142,Gilt()},{74,98,138,Tarnish},
        {74,98,138,Shaded},{94,102.4,142.6,Warm},{120,103.2,142.8,Between(Warm,Mid,.6)},{143,98.2,136.2,Between(Mid,Fine,.4)},{163,86.6,121,Fine},
        {180,69.5,97.4,Fine},{192,51,72,Between(Fine,Mid,.4)},{200,37,53,Shaded},
        {200,37,53,Tarnish},{206.5,38.4,54.6,Gilt()},{211.5,31.5,45,Gilt()},{213.6,16,23,Gilt()},{214,0,0,Gilt()}},2.4);
    Mould(Pen,Body,44);
    // Six stations to a wave, and two of them on its crest and in its trough.
    Stripe(Pen,Body,[](double T){return V2(Lap*T,55.+4.2*sin(14.*Lap*T+UE_DOUBLE_PI/6.));},V2(0,1.7),84,Milk,1.2);
    // Round nuts. The half that would lie in the metal is not drawn.
    const FForm Nut({{-1.5,7.8,Tarnish},{3.8,6.6,Gilt()},{6.6,0,Gilt()}}),Lug({{-1.2,5.8,Tarnish},{4.8,4.9,Gilt()},{7.2,0,Gilt()}});
    for(int K=0;K<12;++K)
    {
        const double U=Lap*(K+.5)/12.;
        const V At=Body(U,23.);
        Nut.Draw(Pen.Set(At,Q::FindBetweenNormals(V::UpVector,Skim(Body,U,23.,1.)-At)),8);
    }

    // Each window stands off the metal in a collar, with a domed lens let into it. In
    // its own frame +Z looks out and -X is up.
    auto Window=[&](double U,double Z,double Size,int Sides)
    {
        const V At=Body(U,Z);
        const FPen Frame=Pen.Set(At,Q::FindBetweenNormals(V::UpVector,Skim(Body,U,Z,1.)-At));
        FForm({{-28,Size+9,Shaded},{5,Size+10,Mid},{5,Size+10,Gilt()},{9.6,Size+8,Gilt()},{10.4,Size+3,Gilt()},{3,Size-1,Tarnish},
            {3,Size-1,Coat(0xd9501f,.1f,0.f,.4f)},{8.1,Size*.56,Coat(0xff9a34,.08f,0.f,.78f)},{10.5,0.,Coat(0xffe2a0,.06f,0.f,1.f)}}).Draw(Frame,Sides);
        return Frame;
    };
    const FPen Front=Window(0.,119.,38.,28);
    for(int K=0;K<4;++K)
    {
        const double A=Quarter*(K+.5);
        Lug.Draw(Front.Set(V(44.*cos(A),44.*sin(A),9.8)),8);
    }
    for(double Side:{-1.,1.})
    {
        // Two bars bow out over the glass, and are pinned where they cross.
        const FPen Grille=Window(.98*Side,122.,25.,20);
        for(double Turn:{0.,Quarter})
            Limb(Grille,4,5,[&](double T){const double K=2.*T-1.;return V(29.*K*cos(Turn),29.*K*sin(Turn),14.5-6.*K*K);},[](double){return 2.6;},
                [](double){return Gilt();});
        Lug.Draw(Grille.Set(V(0,0,15)),8);
    }
    Window(UE_DOUBLE_PI,122.,28.,16);
    S.Kit.Kindle(Dome,S.Kit.At(V(126,0,118)),24.,0xffa24a);
    // The goldfish is only ever seen as a shadow on the glass, and follows its curve.
    auto Pane=[](double U,double W){return V(U,W,3.+7.5*(1.-(U*U+W*W)/(37.*37.)));};
    const Coat Shade(0x7c1f33,.3f),Spark(0xffb04a,.1f,0.f,.8f);
    auto Dark=[&](int,int){return Shade;};
    Drape(Front,Pane,16,2,[](int I,int J)
    {
        // Blunt at the nose, and drawn out fine towards the tail.
        const double A=Lap*I/16.,R=1.-.5*J;
        return V(3.-9.6*R*sin(A)*(1.-.4*cos(A)),-4.+17.*R*cos(A),.9);
    },Dark);
    Drape(Front,Pane,4,2,[](int I,int J)
    {
        constexpr double Broad[]={2.4,6.,13.},Back[]={9.,17.,27.};
        const double X=.5*I-1.;
        return V(3.+X*Broad[J],Back[J]-(J==2?8.*(1.-FMath::Abs(X)):0.),.8);
    },Dark);
    Drape(Front,Pane,3,1,[](int I,int J)
    {
        constexpr double Tall[]={1.,8.,7.,2.};
        return V(-4.4-J*Tall[I],-10.+6.*I+3.*J,.8);
    },Dark);
    Enamel(Front,Pane,V2(.8,-14.),V2(1.6,1.6),8,Spark,Spark,1.,1.6);
    Enamel(Front,Pane,V2(-9,-23),V2(2.6,2.6),10,Milk,Milk,1.,.9);
    Enamel(Front,Pane,V2(-17,-20),V2(1.8,1.8),10,Milk,Milk,1.,.9);

    Pen.Ring(V(0,0,224),14.,4.4,Gilt(),Q(V::RightVector,Quarter),16,6);
    S.Streamer(Dome,V(0,4,234),96.,17.,Hue(Vermilion),Hue(Cream));
    Floret(Pen,Body,V2(-.5,86),13.,Coat(0xffc9b8,.7f),Coat(0xc4304e,.6f),Quarter-Lap/10.,1.6,2.2);
    const FWay Boughs[]={{V(20,92,150),V(26,110,186),V(18,120,222)},{V(24,104,174),V(44,116,196),V(54,124,218)},
        {V(14,96,156),V(-6,122,182),V(-20,138,206)},{V(-2,116,176),V(-8,118,204),V(-4,124,232)},{V(20,96,152),V(50,108,170),V(70,118,190)}};
    constexpr double Thick[]={10,7,8.5,6.5,7.5};
    // Every bough swells a little before its round end, the way living coral does.
    for(int K=0;K<5;++K)
        Limb(Pen,8,7,Boughs[K],[&](double T)
        {
            return Thick[K]*(1.-.34*T+.3*exp(-FMath::Square((T-.87)*8.)))*sqrt(FMath::Max(0.,1.-pow(T,10.)));
        },[](double T){return Glaze(Blend(Hue(0xb3284a),Hue(0xffbfa6),T),.6f,0.f,.15f);});
    S.Bed(Dome,V2(0,0),V2(115,159),2.4,17.,54.);

    // The air line has run out over the salt, with a little of the sea still in it.
    const V Seat=Body(2.42,92.),Out=Skim(Body,2.42,92.,1.)-Seat;
    auto Floor=[&](double X,double Y){return V(X,Y,S.Ground(X,Y)+7.);};
    FForm({{-10,20,Warm},{3,19.4,Warm},{3,19.4,Gilt()},{7,18,Gilt()},{9.4,13,Tarnish},{18,12.2,Gilt()},{21,9.2,Gilt()}})
        .Draw(Pen.Set(Seat,Q::FindBetweenNormals(V::UpVector,Out)),12);
    const int Loose=Pen.Mesh.P.Num();
    Cord(Pen,FWay{Seat+Out*14.,Seat+Out*42.-V(0,0,24),Floor(-134,190),Floor(-36,232),Floor(74,204),Floor(150,230),Floor(206,170),Floor(196,104)},
        9.,Coat(0xd4483a,.6f),30,6);
    // The wire inside it shows through as two pale spirals.
    for(int K=Loose;K<Pen.Mesh.P.Num();++K)
        Pen.Mesh.Colors[K]=Dim(Pen.Mesh.Colors[K],((K-Loose)/6+(K-Loose)%6)%3?.88:1.3);
    // It ends in a turned nozzle, and the bore of that is dark.
    const V Nose=Floor(196,108);
    FForm({{0,9.6,Tarnish},{2.5,11.8,Gilt()},{16,11.2,Gilt()},{20,13.4,Gilt()},{23.6,13.4,Gilt()},{24.4,10.8,Tarnish},
        {24.4,10.8,Coat(Soot,.5f)},{16,9.4,Coat(Soot,.5f)},{16,0,Coat(Soot,.5f)}})
        .Draw(Pen.Set(Nose,Q::FindBetweenNormals(V::UpVector,(Floor(194,84)-Nose).GetSafeNormal())),10);
    S.Heap(Dome,V2(190,46),V2(38,44),6.,[](double,double Far)
    {
        return Far>.9?Coat(0xe9fff7,.3f):Glaze(Blend(Hue(0x0f8f98),Hue(0x7fe9d2),Far),.05f,0.f,.12f);
    });
    S.Crust(Dome,{V(122,-96,38),V(-56,-164,30),V(-128,-30,34)});
}

// Everybody has heard of the mill that grinds salt and cannot be told to stop.
// This is as far as the sea got with it. The neighbours have lashed the handle
// down with a festival ribbon and take turns to empty the drawer.
static void Mill(FSpot& S)
{
    const int Case=S.Part(EPart::Timber,270);
    S.Cover(Case,0,0,96,138,Buried,160);
    S.Cover(Case,0,0,60,86,160,206);
    S.Cover(Case,121,0,34,58,Buried,62);
    if(!S.Painting)return;

    const Tint Deep=Hue(0x1d3f93),Sky=Hue(0x3f7fd6);
    const Coat Joinery(Plum,.4f),Red(Vermilion,.24f),Milk(Cream,.35f),Saffron(0xf6b545,.35f),Sage(0x2aa08c,.35f);
    const FPen Pen=S.Pen(Case);
    // The case swells a little between its plinth and its cornice.
    auto Belly=[](double W){return 8.*sin(2.6*FMath::Clamp((W-16.)/124.,0.,1.));};
    // In section it has four flat sides, and corners that turn in two short steps. The
    // columns begin where the front face does.
    constexpr int Edges=12;
    auto Section=[](int I,double Grow)
    {
        const int K=(I+11)%12,Corner=K/3;
        const double A=Quarter*(Corner+.5*(K%3)),X=83.+Grow,Y=125.+Grow;
        return V2((Corner==0 || Corner==3?X:-X)+9.*cos(A),(Corner<2?Y:-Y)+9.*sin(A));
    };
    constexpr double Height[]={Buried,9,14.5,16,16,44,78,112,140,140,142.5,147,147,149,153,155,155,160,164,164,164};
    constexpr double Jut[]={16,16,11,0,0,0,0,0,0,0,5.6,8.6,8.6,10,10,8.6,8.6,6.4,2.6,2.6,0};
    constexpr int First[]={0,4,9,12,16,19},Bands[]={3,4,2,3,2,1};
    for(int K=0;K<6;++K)
        Skin(Pen,Edges,Bands[K],true,[&](int I,int J)
        {
            const int Row=First[K]+J;
            if(Row==20)return V(0.,0.,Height[Row]);
            const V2 P=Section(I,Jut[Row]+Belly(Height[Row]));
            return V(P.X,P.Y,Height[Row]);
        },[&](int I,int J,int,int)
        {
            // The turn of every corner is rubbed pale, on the paint and on the wood.
            const bool Rubbed=(I+11)%3==1;
            if(K==1)return Glaze(Blend(Deep,Sky,J*.25+(Rubbed?.45:0.)),.22f);
            return K==3?Gilt():Coat(Dim(Joinery.Color,Rubbed?1.7:1.),Joinery.Rough);
        });
    // The four faces in quarter turns from the front. U runs across, W is height.
    auto Face=[&](int Turn)
    {
        return [=](double U,double W){return Q(V::UpVector,Turn*Quarter).RotateVector(V((Turn%2?134.:92.)+Belly(W),U,W));};
    };
    for(int Turn=0;Turn<4;++Turn)
    {
        const auto Side=Face(Turn);
        const double Half=Turn%2?72.:116.,Low=Turn?26.:72.,Mid=.5*(Low+132.),High=.5*(132.-Low),R=Turn?40.:24.;
        // Each panel is framed by a gilt bead with round corners.
        auto Frame=[&](int I,double In,double Lift)
        {
            const V2 P=Rim(Bearing(I,16,Half-In,High-In,7.),Half-In,High-In,7.);
            return Skim(Side,P.X,Mid+P.Y,Lift);
        };
        Skin(Pen,16,3,true,[&](int I,int J)
        {
            constexpr double In[]={0.,1.5,4.,5.5},Lift[]={-.4,2.8,2.8,1.7};
            return Frame(I,In[J],Lift[J]);
        },[&](int,int J,int,int){return J==0 || J==3?Glaze(Dim(Hue(Brass),.62),.3f,.5f):Gilt();});
        Skin(Pen,16,1,true,[&](int I,int J){return J?Skim(Side,0.,Mid,2.3):Frame(I,5.5,1.7);},
            [&](int,int J,int,int){return J?Milk:Glaze(Dim(Milk.Color,.86),.35f);});
        // The sun is built up in three layers, and each one stands clear of the last.
        auto Raised=[&](double Lift){return [=](double U,double W){return Skim(Side,U,W,Lift);};};
        Stud(Pen,Raised(2.9),V2(0,Mid),R,3.2,Red,20,.62);
        Stud(Pen,Raised(5.),V2(0,Mid),.56*R,2.6,Saffron,20,.66,Lap/40.);
        Stud(Pen,Raised(7.2),V2(0,Mid),.22*R,3.4,Joinery,10);
        if(Turn%2)continue;
        for(double Way:{-1.,1.})
        {
            Enamel(Pen,Raised(2.4),V2(Way*(R+24.),Mid),V2(20,9),8,Glaze(Dim(Sage.Color,.68),.35f),Sage,.74,.4);
            Floret(Pen,Raised(2.4),V2(Way*(R+58.),Mid),11.,Red,Saffron,Quarter-Lap/10.,.4,1.2);
        }
    }

    Stripe(Pen,Face(0),[](double T){return V2(0.,FMath::Lerp(4.,66.,T));},V2(56,0),2,Coat(Soot,.8f),.6);
    Pen.Box(V(118,0,13),V(34,50,4),Joinery);
    for(double Side:{-1.,1.})Pen.Box(V(118,Side*51.,36),V(34,3.5,23),Joinery);
    Slab(Pen,V(152,0,36),V(6,58,27),4.,Glaze(Blend(Deep,Sky,.6),.22f));
    FForm({{0,6.6,Gilt()},{4,5,Gilt()},{8,5,Gilt()},{11.5,9.4,Gilt()},{16,11.2,Gilt()},{19.6,8.2,Gilt()},{21,0,Gilt()}})
        .Draw(Pen.Set(V(155,0,40),Q(V::RightVector,Quarter)),10);

    const Coat Bronze(0xd98f34,.32f,.45f,.04f),Bright(0xffd074,.28f,.45f,.08f);
    FForm({{159,80,110,Red},{162,83.4,113.4,Red},{166,83,113,Red},{168.5,77.5,106.6,Red}},2.2).Draw(Pen,28);
    // The bell is cast in twelve lobes. Three columns make a lobe, two on its swell and
    // one down in the gutter, where the bronze is dark.
    const FForm Bell({{167,75.5,104.4,Bronze,-.02},{177,78.6,108,Bronze,-.035},{189,74.6,103,Between(Bronze,Bright,.35),-.045},{200.5,62,86,Bright,-.05},
        {210.5,43.5,60.5,Bright,-.05},{217.5,25,34.6,Bright,-.035},{220.5,16,22,Bright}},2.2,12);
    Skin(Pen,36,6,true,[&](int I,int J){return Bell.Point(J,Lap*I/36.);},[&](int I,int J,int,int)
    {
        const Coat& Cast=Bell.Hoops[J].Paint;
        return Coat(Dim(Cast.Color,I%3?1.04:.56),Cast.Rough,Cast.Metal);
    });
    FForm({{219.5,16,22,Red},{222,20.5,27.5,Red},{226,19.6,26.4,Red},{229.6,12,16,Red},{231,0,0,Red}},2.2).Draw(Pen,16);
    // The crank: a turned hub, one forged arm, and a pear of a handle to hold it by.
    FForm({{226,8.8,Gilt()},{232,6.8,Gilt()},{239,9.6,Gilt()},{246,10.8,Gilt()},{252,8,Gilt()},{255,0,Gilt()}}).Draw(Pen,10);
    Limb(Pen,12,8,FWay{V(0,6,240),V(0,-38,250),V(0,-88,232),V(0,-130,238)},[](double T){return 7.6-1.6*T;},[](double){return Gilt();},V::UpVector,.76);
    Pen.Ball(V(0,-131,238),V(8,8,8),Gilt());
    FForm({{236,4.8,Joinery},{246,4.4,Joinery},{246,4.4,Red},{249.5,8.6,Red},{256,14,Red},{265,15.6,Red},{273,12.8,Red},{279,6.4,Red},{280.5,0,Red}})
        .Draw(Pen.Set(V(0,-131,0)),14);
    const FForm Nail({{-1,6.4,Gilt()},{3.2,5.2,Gilt()},{5.6,0,Gilt()}});
    for(double Side:{-1.,1.})
    {
        // The ribbon is flat, and drawn tight to a nail in the cornice.
        Limb(Pen,6,4,FWay{V(0,-131,241),V(Side*36.,-141,197),V(Side*70.,-147,152)},[](double){return 4.2;},[](double){return Coat(Vermilion,.7f);},
            V::RightVector,.22);
        Nail.Draw(Pen.Set(V(Side*70.,-144.5,151),Q(V::ForwardVector,Quarter)),8);
    }
    S.Streamer(Case,V(0,-133,244),104.,18.,Hue(Vermilion),Hue(Cream));
    S.Bed(Case,V2(0,0),V2(107,149),7.,15.,50.);

    // It is still running over.
    const Coat Salt(0xf6faff,.6f,0.f,.12f);
    S.Heap(Case,V2(186,-12),V2(54,76),32.,[](double,double Far){return Glaze(Blend(Hue(0xffffff),Hue(0xb9c9ee),Far),.6f,0.f,.12f);});
    FForm({{44,31,46,Salt},{54,27,40.5,Salt},{61.5,17,26,Salt},{65.5,7.5,11.5,Salt},{66.6,0,0,Salt}},3.).Draw(Pen.Set(V(118,0,0)),16);
    Limb(Pen,8,7,FWay{V(128,-16,60),V(157,-16,67),V(170,-15,44),V(180,-14,10)},[](double T){return 15.+7.*T;},[&](double){return Salt;},V::UpVector,.35);
    S.Crust(Case,{V(-122,-72,34),V(56,-168,28),V(-44,168,36)});
}

// ---- Moon marsh. Violet ground and cold little lights, so jade and coral, with
// lamp amber kept for whatever is awake.

// The paper toad from the rain dance was put out here to dry, and a firefly has
// settled on the reed in front of it. That was eleven summers ago. Neither of
// them has given way.
static void Toad(FSpot& S)
{
    const int Paper=S.Part(EPart::Timber,250);
    S.Cover(Paper,-10,0,100,142,Buried,158);
    S.Cover(Paper,-10,0,66,98,158,178);
    S.Cover(Paper,100,0,28,72,Buried,100);
    for(double Side:{-1.,1.})S.Cover(Paper,14,Side*66.,29,30,178,210);
    if(!S.Painting)return;

    const Tint Moss=Hue(0x124a4c),Jade=Hue(0x1f8a6c),Leafy=Hue(0x7fcf86);
    auto Hide=[&](double T){return Glaze(T<.5?Blend(Moss,Jade,2.*T):Blend(Jade,Leafy,2.*T-1.),.4f);};
    const Coat Lilac(0xc9a8ff,.35f,0.f,.5f),Pearl(0xf6ecff,.3f,0.f,.8f),Lip(0xf4dfa6,.5f),Hush(Soot,.55f);
    const FPen Pen=S.Pen(Paper,V(-10,0,0)),Here=S.Pen(Paper),Air=S.Cloth(Paper);
    const FForm Body({{Buried,100,150,Hide(0.)},{6,112.5,165,Hide(.06)},{44,119.4,173.4,Hide(.3)},{84,118,171.8,Hide(.46)},{116,110.6,161,Hide(.6)},
        {140,98.5,143,Hide(.71)},{158,81,117.6,Hide(.83)},{171,58.5,84.6,Hide(.93)},{179,32,46,Hide(1.)},{182.5,0,0,Hide(1.)}},3.);
    Mould(Pen,Body,44);
    // The canes it is built on show through the paper. They bend where the paper does.
    for(int K=1;K<10;++K)
        Stripe(Pen,Body,[K](double T)
        {
            constexpr double Bends[]={6.,44.,84.,116.,140.,158.,171.,174.};
            return V2(Lap*K/10.,Bends[int(7.*T+.5)]);
        },V2(.012,0),7,Glaze(Moss,.5f),1.2);
    constexpr double Spots[][3]={{3.1,120,1.},{2.52,92,.8},{-2.46,104,.9},{2.74,148,.7},{-2.78,152,.62},{1.86,122,.85},
        {-1.84,112,.8},{1.5,146,.55},{-1.5,150,.6},{2.2,50,.6},{-2.1,56,.7}};
    // Every wart is a bead with a brighter one coming up through the middle of it.
    for(const auto& F:Spots)
    {
        Stud(Pen,Body,V2(F[0],F[1]),17.5*F[2],5.4*F[2],Lilac,12);
        Stud(Pen,Body,V2(F[0],F[1]),13.*F[2],8.*F[2],Pearl,10);
    }

    // The mouth is a dark line between two lips, and all three meet at its corners.
    auto Grin=[](double T,double Up){const double K=2.*T-1.;return V2(1.24*K,104.+13.*K*K+Up);};
    auto Fine=[](double T){return sqrt(FMath::Max(0.,1.-pow(FMath::Abs(2.*T-1.),3.)));};
    Drape(Pen,Body,18,1,[&](int I,int J)
    {
        const V2 P=Grin(I/18.,(J?5.6:-5.6)*Fine(I/18.));
        return V(P.X,P.Y,1.);
    },[&](int,int){return Hush;});
    Scroll(Pen,Body,[&](double T){return Grin(T,8.4*Fine(T));},18,[&](double T){return 5.6*Fine(T);},Glaze(Dim(Lip.Color,.7),.5f),Lip);
    Scroll(Pen,Body,[&](double T){return Grin(T,-7.6*Fine(T));},18,[&](double T){return 4.2*Fine(T);},Hide(.5),Hide(.85));
    // Its throat is the lantern, lying along Y. The paper is stretched from cane to
    // cane, so it only turns where there is a cane under it.
    const FPen Throat=S.Pen(Paper,V(98,0,60),Q(V::ForwardVector,-Quarter));
    const Coat Ember(0xe0562a,.5f,0.f,.4f),Flame(0xffa23c,.45f,0.f,.75f),Heart(0xffd684,.4f,0.f,1.f);
    const Coat Dusk=Between(Ember,Flame,.4),Glow=Between(Flame,Heart,.7);
    const FForm Sac({{-80,0,0,Ember},{-76,11.5,13.5,Ember},{-62,22.8,27.4,Dusk},{-41,30,35.8,Flame},{-17,34.6,40.6,Glow},{0,35.4,41.6,Heart},
        {17,34.6,40.6,Glow},{41,30,35.8,Flame},{62,22.8,27.4,Dusk},{76,11.5,13.5,Ember},{80,0,0,Ember}});
    Sac.Draw(Throat,18);
    for(double Z:{-62.,-41.,-17.,17.,41.,62.})
        Stripe(Throat,Sac,[Z](double T){return V2(Lap*(T-.5)*2./3.,Z);},V2(0,1.5),12,Coat(0x8a3a2c,.6f),.9);
    S.Kit.Kindle(Paper,S.Kit.At(V(142,0,60)),26.,0xffa23c);

    for(double Side:{-1.,1.})
    {
        // Half shut, and a little crossed, since the reed is so near its nose.
        const double Y=66.*Side,Look=-7.-7.*Side;
        // Three shells, and only as much of each as can be seen: the brow that the ball
        // is set in, the front of the ball, and a heavy lid with a rolled edge that hangs
        // a little lower on the outside.
        FForm({{-16,34,35,Hide(.66)},{4,36,37,Hide(.76)},{20,30.4,31.2,Hide(.84)},{31,20,20.6,Hide(.9)},{37.5,0,0,Hide(.92)}}).Draw(Here.Set(V(12,Y,172)),14);
        FForm({{-2,26.9,28.4,Coat(0xe8741a,.1f,0.f,.3f)},{10,25.2,26.6,Coat(0xff9c2c,.1f,0.f,.45f)},{19.5,19.4,20.4,Coat(0xffb83a,.1f,0.f,.55f)},
            {25.6,11,11.6,Coat(0xffcf5c,.1f,0.f,.6f)},{28,0,0,Coat(0xffcf5c,.1f,0.f,.6f)}}).Draw(Here.Set(V(24,Y,181),Q(V::RightVector,Quarter)),16);
        FForm({{-4.5,31.4,32,Hide(.62)},{-2.4,33.4,34,Hide(.85)},{7,31.6,32.2,Hide(.95)},{16,24.6,25,Hide(1.)},{22.6,13.4,13.6,Hide(1.)},{25,0,0,Hide(1.)}})
            .Draw(Here.Set(V(20.5,Y,188),Q(V::ForwardVector,-.12*Side)),16);
        // The pupil lies on the ball by how far it is across and up from the middle.
        auto Ball=[&](double U,double W)
        {
            return V(24.+28.*sqrt(FMath::Max(0.,1.-FMath::Square(U/28.5)-FMath::Square(W/27.))),Y+U,181.+W);
        };
        const Coat Pupil(Soot,.08f),Glint(Cream,.2f,0.f,.5f);
        Enamel(Here,Ball,V2(Look,-5.),V2(10.5,5.2),14,Pupil,Pupil,1.,1.);
        Enamel(Here,Ball,V2(Look+3.4,-2.6),V2(2.7,2.2),8,Glint,Glint,1.,2.1);
        const V2 Nostril(.09*Side,136.);
        Enamel(Pen,Body,Nostril,Measure(Body,Nostril,3.4),10,Hush,Hush,1.,1.);

        // The arm is slim at the wrist and closes in a knuckle, just past the roots of the
        // fingers. Every finger runs out into a round pad.
        const V Paw(116.,108.*Side,S.Ground(116.,108.*Side)+7.);
        Limb(Here,9,8,FWay{V(50,116.*Side,84),V(90,136.*Side,54),V(106,124.*Side,22),Paw+V(8,-5.*Side,-2)},
            [](double T){return T<1.?19.5-12.5*T+4.*pow(T,5.):0.;},[&](double T){return Hide(.7-.2*T);});
        for(int K=-1;K<2;++K)
        {
            const V Reach(24.-6.*FMath::Abs(K),15.*K,-4.),Toe=Paw+Reach;
            Limb(Here,5,6,FWay{Paw,Paw+Reach*.5+V(0,0,2),Toe,Toe+V(Reach.X,Reach.Y,0.).GetSafeNormal()*8.},[](double T)
            {
                constexpr double Full[]={8.5,6.6,5.6,7.8,8.6,0.};
                return Full[int(5.*T+.5)];
            },[&](double T){return T>.5?Lilac:Hide(.55);},V::UpVector,.66);
        }
        // Of the haunch only the outer half stands clear of the body.
        FForm({{-14,53,44,Hide(.3)},{8,57,47,Hide(.4)},{23,47.5,39.2,Hide(.48)},{33.5,31.6,26,Hide(.54)},{40,0,0,Hide(.56)}})
            .Draw(Here.Set(V(-42,146.*Side,44),Q(V::ForwardVector,-Quarter*Side)),16);
        // The foot is webbed: narrow at the heel, and drawn out between three toes.
        const V Sole(6,172.*Side,S.Ground(6.,172.*Side)-3.);
        Skin(Here,6,4,false,[&](int I,int J)
        {
            constexpr double Wide[]={5.,10.,13.,16.,19.},Tall[]={0.,1.,.85,.5,.12};
            const double X=I/3.-1.;
            return Sole+V(-34.+17.*J+(J==4 && I%2?9.:0.),-X*Wide[J],18.*Tall[J]*(1.-X*X)*(J>1 && I%2==0?.72:1.));
        },[&](int I,int J,int,int){return J==4 && I%2?Lilac:Hide(.22+.05*J+(I%2?.06:0.));});
    }

    // A lily pad for a hat, with the flower still on it. Both nod a little.
    const FPen Pad=Air.Set(V(-48,8,185),Q(V::UpVector,.6)*Q(V::RightVector,-.16));
    Skin(Pad,24,3,false,[](int I,int J)
    {
        constexpr double Out[]={0.,.45,.85,1.},Up[]={0.,2.,0.,5.};
        const double A=-.2-(Lap-.4)*I/24.,R=44.*Out[J];
        return V(R*cos(A),R*sin(A),Up[J]+(J==3?2.*sin(5.*A):0.));
    },[](int I,int J,int,int)
    {
        // Pale veins run out from the notch, one to every third column.
        return Coat(Dim(Blend(Hue(0xc3e57c),Hue(0x2f8f5c),J/3.),I%3?.94:1.25),.1f);
    });
    // A petal, or a wing: cupped along its middle, and curling up towards its tip.
    auto Petal=[](const FPen& At,V Root,V Tip,V Up,double Half,double Curl,const Coat& Low,const Coat& High)
    {
        const V Side=((Tip-Root)^Up).GetSafeNormal(),Face=(Side^(Tip-Root)).GetSafeNormal();
        Skin(At,2,4,false,[&](int I,int J)
        {
            constexpr double Broad[]={.3,.88,1.,.66,0.};
            const double T=.25*J,Reach=Half*Broad[J];
            return FMath::Lerp(Root,Tip,T)+Side*((I-1)*Reach)+Face*(Curl*(T*T-T)+(I==1?0.:.42*Reach));
        },[&](int,int J,int,int){return Between(Low,High,.25*J);});
    };
    for(int K=0;K<11;++K)
    {
        const bool Inner=K>5;
        const double A=Inner?Lap*(K+.5)/5.:Lap*K/6.;
        const V Out(cos(A),sin(A),0.),Root(-44,2,187),Tip=Root+Out*(Inner?11.:25.)+V(0,0,Inner?24.:13.);
        Petal(Air,Root,Tip,V::UpVector-Out*.7,8.,14.,Coat(0xffe6f0,.1f),Coat(0xf0609e,.1f));
    }
    Air.Ball(V(-44,2,195),V(5,5,6),Coat(0xffcf5a,.1f,0.f,.5f),6);

    // The reed bows under the firefly, so they are drawn to sway as one.
    const double Mud=S.Ground(152,-98)-8.;
    Limb(Air,10,4,FWay{V(152,-98,Mud),V(154,-96,84),V(151,-86,158),V(143,-62,196)},[](double T){return 2.6-1.4*T;},
        [](double T){return Coat(Blend(Hue(0x2f6b52),Hue(0xb9cf6a),T),.22f*float(T*T));});
    const FPen Fly=Air.Set(V(142,-58,202));
    Fly.Ball(V(0,6,0),V(6,10,6.5),Coat(0xffb640,.22f,0.f,1.f));
    Fly.Ball(V(0,-6,1.5),V(5,5.5,5),Coat(Soot,.22f),6);
    for(double Side:{-1.,1.})
        Petal(Fly,V(0,-1,5),V(17.*Side,13,20),V::UpVector,6.,6.,Coat(0xf4fbff,.24f),Coat(0xbfe9ff,.24f));
    for(double Tall:{104.,142.})
    {
        const double X=.12*Tall+150.;
        Limb(Air,6,4,FWay{V(X,-112,Mud),V(X+2.,-114,.6*Tall),V(X-3.,-116,Tall)},[](double){return 1.8;},
            [](double T){return Coat(Blend(Hue(0x2f6b52),Hue(0x9fbf62),T),.2f*float(T*T));});
        Air.Ball(V(X-3.,-116,Tall+4.),V(5,5,15),Coat(0x7a3f2a,.2f));
    }
    S.Bed(Paper,V2(-10,0),V2(109,161),3.,15.,50.);
}

// The night post, which set out with the winter letters and is making excellent
// time by its own reckoning. Anybody it passes may open a drawer and look.
static void Courier(FSpot& S)
{
    const int Snail=S.Part(EPart::Timber,260),Post=S.Part(EPart::Prop,100,Snail);
    S.Cover(Snail,0,0,78,174,Buried,44);
    S.Cover(Snail,0,10,84,104,44,170);
    S.Cover(Snail,0,10,70,66,170,210);
    S.Cover(Snail,0,-172,32,36,44,170);
    S.Cover(Post,0,152,48,28,44,156);
    if(!S.Painting)return;

    const Coat Flesh(0xf3cda0,.5f),Blush(0xd98a7c,.55f),Night(Cobalt,.4f),Wine(0x5a1f3c,.4f),Coral(0xe8553f,.28f),Milk(Cream,.35f),Teal(0x1f8f98,.35f);
    const FPen Pen=S.Pen(Snail);
    // The foot lies flat along the ground and is paler towards its hem. Its stations
    // close up at both ends, where it comes to a point.
    const FWay Sole{V(0,208,S.Ground(0,208)+2.),V(0,110,-6),V(0,-20,-6),V(0,-130,-6),V(0,-206,S.Ground(0,-206)+2.)};
    Skin(Pen,12,12,true,[&](int I,int J)
    {
        const double T=.5-.5*cos(UE_DOUBLE_PI*J/12.),A=Lap*I/12.,R=88.*pow(FMath::Max(0.,1.-pow(FMath::Abs(2.*T-1.),2.6)),.6);
        return Sole(T)+V(R*cos(A),0.,.62*R*sin(A));
    },[&](int I,int,int,int){return Between(Flesh,Blush,.35+.9*sin(Lap*I/12.));});

    // Neck, head and eye stalks are built ring by ring. For each ring: how far along and
    // how high its middle stands, how far it has bowed over, and its width across and
    // through. On all of them a bearing of Quarter is the back, or the crown.
    auto Bowed=[](const double* Hoop,double A)
    {
        const V2 P=Rim(A,Hoop[3],Hoop[4]);
        return V(P.X,Hoop[0]+P.Y*cos(Hoop[2]),Hoop[1]+P.Y*sin(Hoop[2]));
    };
    // Neck and head are one skin, from inside the shell to the tip of the nose.
    constexpr double Rings[][5]={{-66,-14,1.04,46,46},{-128,21,.98,43,42},{-155,47,.66,38.5,37},{-172,78,.36,33.5,32.5},{-180,107,.18,30,29.5},{-185,128,.3,30.6,31},
        {-185.8,136.7,.49,32,32.6},{-188.9,144.8,.706,32.6,32},{-195.6,150.4,.948,31.6,28.4},{-210.8,152.8,1.249,26.2,21.3},{-222.4,152.4,1.41,16,11.8},
        {-227.6,151.8,1.5,0,0}};
    auto Visage=[&](double U,double W)
    {
        const int K=FMath::Clamp(int(W),0,10);
        return FMath::Lerp(Bowed(Rings[K],U),Bowed(Rings[K+1],U),W-K);
    };
    Skin(Pen,16,11,true,[&](int I,int J){return Visage(Lap*I/16.,J);},[&](int I,int J,int,int)
    {
        return Between(Blush,Flesh,.24*J-.2*sin(Lap*I/16.));
    });
    // It smiles, and it is out in all weathers.
    Drape(Pen,Visage,14,1,[](int I,int J)
    {
        const double K=I/7.-1.;
        return V(-Quarter+1.15*K,9.75-.75*K*K+(J?.15:-.15)*sqrt(1.-K*K*K*K),.45);
    },[&](int,int){return Wine;});
    for(double Side:{-1.,1.})
    {
        const V2 Cheek(-Quarter+1.42*Side,8.65);
        Enamel(Pen,Visage,Cheek,Measure(Visage,Cheek,6.),14,Flesh,Coat(0xee8068,.5f),1.,.5);
        // Eyes on stalks, lit so that it can read the addresses. Each stalk opens into a cup
        // that is low in front, and its lip is the lower lid. The ball looks out over that,
        // and a heavier lid hangs down from above.
        constexpr double Stalk[][6]={{-211,157,.5,8.6,8.6,15},{-215.6,170,.36,7.3,7.3,17.4},{-219.6,183,.14,5.6,5.6,19.8},{-221,201,-.05,4.7,4.7,23},
            {-218.9,217,-.08,5.5,5.5,26},{-217,224.2,.06,8.6,8.6,26.8},{-215.6,228,.24,11.7,11.7,27},{-216.2,232.2,.43,13.1,13.1,27},
            {-216.6,233.1,.43,11.5,11.5,27}};    // and how far out to its own side it leans
        Skin(Pen,12,8,true,[&](int I,int J){return Bowed(Stalk[J],Lap*I/12.)+V(Side*Stalk[J][5],0.,0.);},[&](int,int J,int,int)
        {
            constexpr double Rosy[]={0.,.1,.35,.45,.3,0.,0.,0.,1.};
            return Between(Flesh,Blush,Rosy[J]);
        });
        const V Eye(27.*Side,-217,234);
        FForm({{-6,10.4,Coat(0xf08a24,.1f,0.f,.5f)},{2.5,11.74,Coat(0xffae3c,.1f,0.f,.8f)},{7.8,9.1,Coat(0xffc456,.1f,0.f,.95f)},
            {11,4.8,Coat(0xffd878,.1f,0.f,1.f)},{12,0,Coat(0xffd878,.1f,0.f,1.f)}}).Draw(Pen.Set(Eye,Q(V::ForwardVector,Quarter)),14);
        FForm({{-1.6,12.4,Blush},{0,13.4,Flesh},{5.4,12,Flesh},{9.8,8,Flesh},{12.2,0,Flesh}}).Draw(Pen.Set(Eye+V(0,1.2,1.6),Q(V::ForwardVector,-.2)),14);
        auto Ball=[&](double U,double W){return Eye+V(U,-sqrt(FMath::Max(0.,144.-U*U-W*W)),W);};
        const Coat Pupil(Soot,.08f),Glint(Cream,.2f,0.f,.5f);
        Enamel(Pen,Ball,V2(Side,-2.5),V2(3.8,4.5),14,Pupil,Pupil,1.,.7);
        Enamel(Pen,Ball,V2(Side-1.6,.2),V2(1.4,1.6),8,Glint,Glint,1.,1.6);
    }
    // The cap sits on the crown of the head, and its peak stands clear of the brow.
    const FPen Cap=Pen.Set(V(0,-174,170.5),Q(V::ForwardVector,.12));
    FForm({{-6,0,0,Wine},{-6,22.4,24.4,Wine},{-6,22.4,24.4,Night},{8,23.2,25.2,Night},{8,23.2,25.2,Gilt()},{10.5,24.8,26.8,Gilt()},{13,23.4,25.4,Gilt()},
        {13,23.4,25.4,Night},{18,27.6,29.6,Night},{22.5,27.8,29.8,Night},{25.6,22,24,Night},{26.4,0,0,Night}}).Draw(Cap,16);
    Skin(Cap,8,3,false,[](int I,int J)
    {
        constexpr double Out[]={-1.,10.5,9.7,-1.},Up[]={7.4,6.8,5.4,5.6};
        const double K=.25*I-1.,A=-Quarter-.98*K,Reach=J%3?Out[J]*sqrt(1.-K*K):Out[J];
        return V((23.2+Reach)*cos(A),(25.2+Reach)*sin(A),Up[J]);
    },[](int,int,int,int){return Coat(Soot,.26f);});
    Boss(Cap,V(0,-28.2,13.6),V(0,-1.,-.25),V2(5.8,5.4),3.2,Gilt(),Gilt(.3f),10);

    // The shell is a round cabinet. A and R are bearing and radius on one of its
    // two faces, clockwise from the bottom. Groove is the line the spiral follows.
    const V Hub(0,10,114);
    auto Disc=[](double A,double R){return V(64.+32.*(1.-FMath::Square(R/108.)),-R*sin(A),-R*cos(A));};
    auto Groove=[](double A){return FMath::Clamp(24.*A/Lap,0.,72.);};
    constexpr int Spokes=32;
    const Coat Worn=Glaze(Dim(Hue(Brass),.62),.3f,.5f),Seal(Vermilion,.3f);
    // A knob, or a blob of wax: the front half of a bead, looking out along +Z.
    auto Bead=[](double Round,double Proud,const Coat& Foot,const Coat& Crown)
    {
        return FForm({{0,Round,Foot},{.62*Proud,.82*Round,Crown},{Proud,0,Crown}});
    };
    for(double Dir:{0.,UE_DOUBLE_PI})
    {
        const FPen Side=Pen.Set(Hub,Q(V::UpVector,Dir));
        // One long whorl, wound from the middle outwards. Its steps are long where it is
        // small, and its inner edge is tucked under the turn before, in a sharp groove.
        auto Along=[](int I){const double K=I/84.;return Lap*(4.*K*(1.35-.35*K)-1.);};
        Skin(Side,84,3,false,[&](int I,int J)
        {
            constexpr double Over[]={0.,.22,.66,1.},Full[]={0.,.3,.29,0.};
            const double A=Along(I),Low=Groove(A),Fat=Groove(A+Lap)-Low;
            return Disc(A,Low+Fat*Over[J]-(J?0.:FMath::Min(Low,1.)))+V(Fat*Full[J]-(J?0.:1.2),0.,0.);
        },[&](int I,int J,int,int)
        {
            return J%3?Glaze(Blend(Milk.Color,Coral.Color,(Along(I)/Lap+1.)/3.4),.3f):Wine;
        });
        // The track for the drawers, between a gilt bead inside it and one outside.
        constexpr double Out[]={70.,73.,76.,76.,104.,104.,106.6,109.},High[]={-.8,1.9,0.,0.,0.,0.,1.9,-.6};
        constexpr int First[]={0,3,5},Bands[]={2,1,2};
        for(int K=0;K<3;++K)
            Skin(Side,Spokes,Bands[K],true,[&](int I,int J){return Disc(Lap*I/Spokes,Out[First[K]+J])+V(High[First[K]+J],0.,0.);},
                [&](int,int J,int,int){return K==1?Wine:J==1?Gilt():Worn;});
        for(int K=2;K<11;++K)
        {
            const double U=Lap*K/12.;
            const Coat& Front=K%2?Milk:Teal;
            if(K!=(Dir>0.?4:5) && K!=(Dir>0.?7:9))
            {
                // A drawer is bent to the track, and edged in gilt.
                Skin(Side,4,3,false,[&](int I,int J)
                {
                    constexpr double Wide[]={-.222,-.19,0.,.19,.222},Tall[]={77.6,81.,99.,102.4};
                    return Skim(Disc,U+Wide[I],Tall[J],I%4==0 || J%3==0?-.9:3.8);
                },[&](int,int,int Col,int Row){return Col%3==0 || Row!=1?Gilt(.04f):Front;},ELook::Inlaid);
                const V Grip=Skim(Disc,U,90.,3.6);
                Bead(4.4,4.,Worn,Gilt(.2f)).Draw(Side.Set(Grip,Q::FindBetweenNormals(V::UpVector,Skim(Disc,U,90.,4.6)-Grip)),8);
                continue;
            }
            // Pulled out, with somebody's letters standing up in it.
            const V Mid=Disc(U,90.),Away(0.,-sin(U),-cos(U));
            const Q Upright(V::ForwardVector,UE_DOUBLE_PI-U),Outward=Upright*Q(V::RightVector,Quarter);
            Side.Box(Mid+V(7,0,0),V(10,18,12),Front,Upright);
            Side.Box(Mid+V(17.4,0,0),V(1.4,19,13),Gilt(),Upright);
            Side.Box(Mid+V(18.7,0,0),V(.6,15.4,9.4),Front,Upright);
            Bead(4.4,4.,Worn,Gilt(.2f)).Draw(Side.Set(Mid+V(19.2,0,0),Outward),8);
            Side.Box(Mid+V(2,0,0)+Away*15.,V(1.1,12,9),Coat(0xffd9a6,.8f),Upright*Q(V::ForwardVector,-.22));
            Side.Box(Mid+V(9,0,0)+Away*13.,V(1.1,13,10),Milk,Upright*Q(V::ForwardVector,.16));
            Bead(3.6,1.7,Glaze(Dim(Seal.Color,.7),.3f),Seal).Draw(Side.Set(Mid+V(10,0,0)+Away*17.,Outward),8);
        }
    }
    // The wall of the cabinet stands on the same spokes as its two faces. Both of its
    // edges carry the stripes of the night mail.
    const FPen Wall=Pen.Set(Hub,Q(V::RightVector,Quarter));
    FForm({{-64,109,Worn},{-58,113,Gilt()}}).Draw(Wall,Spokes);
    FForm({{-51,114,Coral},{0,118.4,Glaze(Dim(Coral.Color,1.12),.28f)},{51,114,Coral}}).Draw(Wall,Spokes);
    FForm({{58,113,Gilt()},{64,109,Worn}}).Draw(Wall,Spokes);
    for(double End:{-1.,1.})
        Skin(Wall,Spokes,1,true,[&](int I,int J)
        {
            const bool Outer=(J==0)==(End<0.);
            const double A=Lap*I/Spokes,R=Outer?113.:114.;
            return V(R*cos(A),R*sin(A),End*(Outer?58.:51.));
        },[&](int,int,int Col,int){return Col%2==0?Milk:Col%4==1?Night:Wine;},ELook::Inlaid);
    // The mouth of the shell rolls back in a gilt lip round the neck. Behind that it is
    // dark, and closed.
    FForm({{0,50,50,Coral},{32,57,53.4,Coral},{44,64.5,59,Coral},{44,64.5,59,Worn},{48.6,69.4,63.4,Gilt()},{52.4,67.6,61.6,Gilt()},{52.6,63,57,Worn},
        {52.6,63,57,Wine},{42,54,48.6,Wine},{14,44,42,Wine},{8,0,0,Glaze(Dim(Wine.Color,.6),.4f)}}).Draw(Pen.Set(V(0,-44,50),Q(V::ForwardVector,Quarter)),20);

    // Ribbon has a softer finish than any timber, or the engraver would give it grain.
    const FPen Pile=S.Pen(Post);
    const Coat Tape(Vermilion,.57f),Saffron(0xf4a72c,.75f);
    const Q Askew(V::UpVector,.14);
    Slab(Pile,V(0,152,57),V(48,29,26),5.,Teal);
    Pile.Box(V(0,152,57),V(49,4,27),Tape);
    Pile.Box(V(0,152,57),V(4.5,30,27),Tape);
    Slab(Pile,V(3,150,103),V(40,25,20),5.,Milk,Askew);
    Pile.Box(V(3,150,103),V(41,4,21),Night,Askew);
    Pile.Box(V(3,150,103),V(4.5,26,21),Night,Askew);
    // The sack is drawn in at the neck, so its gathers deepen towards the string. Above
    // that its mouth stands open round the foot of the streamer.
    const Coat Shade=Glaze(Dim(Saffron.Color,.7),.75f),Lining=Glaze(Dim(Tape.Color,.6),.57f);
    FForm({{121,23,20,Shade},{127.5,31,26.4,Saffron},{139,33,28,Saffron},{150,27.6,23.4,Saffron,-.03},{157.5,16.6,14.2,Saffron,-.07},{162.5,8,7.6,Shade,-.06},
        {162.5,8,7.6,Tape,-.06},{165.5,7.4,7,Tape},{170.5,11.5,10.4,Tape,.14},{175,16.4,14.6,Tape,.26},
        {175,16.4,14.6,Lining,.26},{166,0,0,Lining}},2.,5).Draw(Pile.Set(V(0,150,0)),20);
    S.Streamer(Post,V(0,150,166),86.,15.,Hue(Cobalt),Hue(Cream));
    S.Kit.Kindle(Snail,S.Kit.At(V(0,-234,232)),18.,0xffb648);
    S.Bed(Snail,V2(0,0),V2(84,186),2.6,14.,48.);
    // How far it has come since this morning.
    Skin(Pen,4,8,false,[&](int I,int J)
    {
        const double T=J/8.,Y=176.+150.*T,X=(I-2)*(19.-9.*T)+16.*sin(2.6*T);
        return V(X,Y,S.Ground(X,Y)+(I%4?3.:-5.));
    },[](int,int,int,int){return Coat(0xe9ddff,.1f,0.f,.12f);});
}
}

void Artifact(FNightBuild& Kit,int Field,int Variation,float Damp,FLinearColor Earth)
{
    using namespace FindArt;
    using FTale=void(*)(FSpot&);
    static constexpr FTale Blossom[]={Ferry,Luncheon,Clog},Dunes[]={Urn,Beetle,Pomegranate,Tenant},Downs[]={Kite,Squeezebox,Whistle};
    static constexpr FTale Flats[]={Sleigh,Bottle,Helmet,Mill},Marsh[]={Toad,Courier};

    // More sites than tales only means that a tale is told twice.
    FSpot Spot(Kit,Damp,Earth);
    const int Take=FMath::Max(0,Variation);
    switch(Field)
    {
    case 4:Dunes[Take%4](Spot);break;
    case 5:Downs[Take%3](Spot);break;
    case 6:Flats[Take%4](Spot);break;
    case 7:Marsh[Take%2](Spot);break;
    default:Blossom[Take%3](Spot);break;
    }
}
}
