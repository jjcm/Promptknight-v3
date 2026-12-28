#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// Four ruins on level ground, in local centimetres with the approach at +X.
//
//   Blossom Wood    the Petal Warden, buried to the chest, with its court, gate and tangle
//                   a stone hand that has come up holding a tree
//   Moonlit Marsh   the Drowned Coil, a shell that stands as an arch inside a crocodile
//                   a leaning turret shell with a hatchling curled round its pool
//
// The great stones are part of the land. Their collision has no panel, so nothing
// can break them, and one paving panel carries all of their art. Gates, walls and
// jars that somebody built are ordinary panels and come down like any other.
// Panels, collision, supports, sockets and walks never depend on whether this
// process can draw. Everything behind Ornate is only paint.
namespace ShoalArt
{
void Monolith(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant);

namespace MonolithArt
{
using V=FVector;
using Q=FQuat;
using C=FLinearColor;
using Flat=FVector2D;
using Ink=Reef::FPaint;
using Part=ENightPart;

constexpr double Tau=UE_DOUBLE_TWO_PI,Deg=UE_DOUBLE_PI/180.;
// How a loft ends. It comes to a point at its foot or its tip, or is a sheet and not a tube.
// One whose outline is hollow is Laced shut at its foot, straight across from side to side.
constexpr int ShutFoot=1,ShutTip=2,Unrolled=4,Laced=8;

static V Lift(double Z){return V(0.,0.,Z);}
static V Ray(double A,double Z=0.){return V(cos(A),sin(A),Z);}
static double Soft(double Lo,double Hi,double X){return FMath::SmoothStep(Lo,Hi,X);}
static double Bump(double X,double Wide){return exp(-FMath::Square(X/Wide));}
static Q Spin(double Yaw){return Q(V::UpVector,Yaw);}
// Yaw first, then a dip that lowers the +X end, then a roll about X.
static Q Pose(double Yaw,double Dip,double Roll)
{
    return Q(V::UpVector,Yaw)*Q(V::RightVector,Dip)*Q(V::ForwardVector,Roll);
}
static Q Facing(V Out){return FRotationMatrix::MakeFromXZ(Out,V::UpVector).ToQuat();}

// Chance by address and never by sequence, so no ornament can disturb another.
static double Chance(int Key)
{
    uint32 H=uint32(Key)*0x9e3779b1u+0x7f4a7c15u;
    H^=H>>15;H*=0x85ebca6bu;
    H^=H>>13;H*=0xc2b2ae35u;
    H^=H>>16;
    return H/4294967296.;
}
static double Chance(int Key,double Lo,double Hi){return FMath::Lerp(Lo,Hi,Chance(Key));}
static double Pebble(int X,int Y,int Z)
{
    return Chance(int(uint32(X)*73856093u^uint32(Y)*19349663u^uint32(Z)*83492791u));
}
// Smooth noise in space from -1 to 1, with features of about this size.
static double Mottle(V P,double Size)
{
    P/=Size;
    const int X=FMath::FloorToInt32(P.X),Y=FMath::FloorToInt32(P.Y),Z=FMath::FloorToInt32(P.Z);
    auto Curve=[](double T){return T*T*(3.-2.*T);};
    const double U=Curve(P.X-X),W=Curve(P.Y-Y),T=Curve(P.Z-Z);
    double Layer[2]={};
    for(int K=0;K<2;++K)
        Layer[K]=FMath::Lerp(FMath::Lerp(Pebble(X,Y,Z+K),Pebble(X+1,Y,Z+K),U),
                             FMath::Lerp(Pebble(X,Y+1,Z+K),Pebble(X+1,Y+1,Z+K),U),W);
    return 2.*FMath::Lerp(Layer[0],Layer[1],T)-1.;
}
// A smooth curve through every node, with U from 0 to 1.
static V Along(TConstArrayView<V> Nodes,double U)
{
    const int Last=Nodes.Num()-1;
    const double T=FMath::Clamp(U,0.,1.)*Last;
    const int K=FMath::Min(int(T),Last-1);
    const double S=T-K;
    const V B=Nodes[K],D=Nodes[K+1];
    const V A=K>0?Nodes[K-1]:B*2.-D,E=K+2<=Last?Nodes[K+2]:D*2.-B;
    return (B*2.+(D-A)*S+(A*2.-B*5.+D*4.-E)*(S*S)+(B*3.-A-D*3.+E)*(S*S*S))*.5;
}
// The rim of a rounded box at one bearing. Bulge 2 is an ellipse, and more is squarer.
static V Rim(double A,double Deep,double Wide,double Bulge)
{
    return Ray(A)*pow(pow(FMath::Abs(cos(A))/Deep,Bulge)+pow(FMath::Abs(sin(A))/Wide,Bulge),-1./Bulge);
}
// How many chords it takes before the corners of a round line stop showing. Sweep is in
// turns, and Slack is how far a chord may cut inside the curve.
static int Chords(double Radius,double Sweep=1.,double Slack=.5)
{
    return FMath::Max(2,FMath::CeilToInt32(FMath::Abs(Sweep)*UE_DOUBLE_PI/acos(1.-FMath::Min(.5,Slack/FMath::Max(Radius,1.)))));
}
// Shares of a length for rows that crowd together toward its tip, where a form turns fastest.
static double Hasten(double U,double Power=1.35){return 1.-pow(FMath::Max(0.,1.-U),Power);}
// The axes that a limb has at one place along its curve. Side ^ Over = Run.
struct FPerch
{
    V At,Side,Over,Run;
    V Arm(double W) const {return Side*cos(Tau*W)+Over*sin(Tau*W);}
};
using FPerches=TArray<FPerch,TInlineAllocator<32>>;
// They are carried along the curve from its foot and never twist.
static FPerches Carry(TConstArrayView<V> Path,V Sky,TConstArrayView<double> Marks)
{
    FPerches Perches;
    V Up=Sky;
    for(double U:Marks)
    {
        const V Ahead=(Along(Path,U+.004)-Along(Path,U-.004)).GetSafeNormal();
        Up=(Up-Ahead*(Up|Ahead)).GetSafeNormal(1.e-8,V::UpVector);
        Perches.Add(FPerch{Along(Path,U),Up^Ahead,Up,Ahead});
    }
    return Perches;
}
// A standing form whose rounded plan changes as it climbs. Each row holds its half depth
// along X, its half width along Y and its height.
struct FStature
{
    V Foot;
    TArray<V> Rows;
    double Bulge=3.;

    V Girth(double Z) const
    {
        const int Last=Rows.Num()-1;
        int K=0;
        while(K<Last-1 && Z>Rows[K+1].Z)++K;
        return Along(Rows,(K+FMath::Clamp((Z-Rows[K].Z)/(Rows[K+1].Z-Rows[K].Z),0.,1.))/Last);
    }
    V Out(double A,double Z) const
    {
        const V Row=Girth(Z),P=Rim(A,Row.X,Row.Y,Bulge);
        return V(FMath::Sign(P.X)*pow(FMath::Abs(P.X)/Row.X,Bulge-1.)/Row.X,
                 FMath::Sign(P.Y)*pow(FMath::Abs(P.Y)/Row.Y,Bulge-1.)/Row.Y,0.).GetSafeNormal();
    }
    V At(double A,double Z) const
    {
        const V Row=Girth(Z);
        return Foot+Rim(A,Row.X,Row.Y,Bulge)+Lift(Z);
    }
};

// ---- Colour. A ramp from the damp foot of a stone to its worn edges.

struct FOchre
{
    C Deep,Body,Pale,Worn;
    FOchre(uint32 First,uint32 Second,uint32 Third,uint32 Fourth,double Glow=0.)
        :Deep(Reef::Dye(First,0.f)),Body(Reef::Dye(Second,float(.12*Glow))),
         Pale(Reef::Dye(Third,float(.25*Glow))),Worn(Reef::Dye(Fourth,float(.25*Glow))){}
    C At(double T) const
    {
        if(T<.4)return FMath::Lerp(Deep,Body,float(FMath::Max(0.,T)/.4));
        if(T<.75)return FMath::Lerp(Body,Pale,float((T-.4)/.35));
        return FMath::Lerp(Pale,Worn,float(FMath::Min(1.,(T-.75)/.25)));
    }
};
// What a thing is made of, what was laid into it, and what has settled on it since.
// Lush runs from bare at 0 to a cushion on every ledge at 1.
struct FStuff
{
    FOchre Stone,Trim,Growth;
    double Lush=.5,Coat=.88,Sleek=.5,Metal=0.;
};
// One corner of a form. Shade darkens a hollow or lights an edge, Trim lets the inlay
// through and Bare keeps the growth away.
struct FKnot
{
    V P;
    double Shade=0.,Trim=0.,Bare=0.;
};
static Ink Weather(const FStuff& Stuff,const FKnot& Knot,V Normal)
{
    const double Grain=.6*Mottle(Knot.P,230.)+.4*Mottle(Knot.P+V(71.,13.,37.),67.);
    const double Damp=1.-Soft(-10.,170.,Knot.P.Z);
    const double T=.47+.2*Normal.Z+.11*Grain+.04*FMath::Min(1.,Knot.P.Z/3000.)-.15*Damp+Knot.Shade;
    const double Moss=(1.-Knot.Bare)*Soft(0.,.34,.62*Normal.Z+.42*Grain+.28*Damp+Stuff.Lush-.92);
    const C Under=FMath::Lerp(Stuff.Stone.At(T),Stuff.Trim.At(T+.04),float(Knot.Trim));
    const C Over=Stuff.Growth.At(.42+.26*Normal.Z+.2*Grain+.6*Knot.Shade);
    return Ink(FMath::Lerp(Under,Over,float(Moss)),float(FMath::Lerp(FMath::Lerp(Stuff.Coat,Stuff.Sleek,Knot.Trim),.93,Moss)),
               float(Stuff.Metal*Knot.Trim*(1.-Moss)));
}
static Ink Mix(const Ink& A,const Ink& B,double T)
{
    const float Share=float(T);
    return Ink(FMath::Lerp(A.Color,B.Color,Share),FMath::Lerp(A.Rough,B.Rough,Share),FMath::Lerp(A.Metal,B.Metal,Share));
}

// ---- Welded forms. Faces run counterclockwise from outside.

struct FCast
{
    TArray<FKnot> Knots;
    TArray<int> Faces;
    void Tri(int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);}
    // Folded along the shorter diagonal.
    void Quad(int A,int B,int D,int E)
    {
        const double Down=(Knots[A].P-Knots[D].P).SizeSquared(),Rise=(Knots[B].P-Knots[E].P).SizeSquared();
        if(Down<=Rise){Tri(A,B,D);Tri(A,D,E);}
        else{Tri(A,B,E);Tri(B,D,E);}
    }
};

// ---- Hewn stone. A block is what is left between a handful of saw cuts.

struct FCut
{
    V Out;
    double At;
};
struct FNick
{
    V P;
    int Edge;
};
using FOutline=TArray<FNick,TInlineAllocator<24>>;

// Two axes across a unit direction, chosen so that X ^ Y = Out.
static void Span(V Out,V& X,V& Y)
{
    X=((FMath::Abs(Out.Z)>.9?V::ForwardVector:V::UpVector)^Out).GetSafeNormal();
    Y=Out^X;
}
// Keep what lies behind one cut. Each edge remembers the cut that made it.
static void Shear(FOutline& Loop,const FCut& Cut,int Id)
{
    FOutline Kept;
    const int Count=Loop.Num();
    for(int J=0;J<Count;++J)
    {
        const FNick A=Loop[J],B=Loop[(J+1)%Count];
        const double Here=(Cut.Out|A.P)-Cut.At,There=(Cut.Out|B.P)-Cut.At;
        if(Here<=0.)Kept.Add(A);
        if((Here<=0.)!=(There<=0.))Kept.Add(FNick{FMath::Lerp(A.P,B.P,Here/(Here-There)),Here<=0.?Id:A.Edge});
    }
    Loop=MoveTemp(Kept);
}
struct FHewn
{
    V Heart,Size;
    Q Lie;
    TArray<FCut,TInlineAllocator<40>> Cuts;

    FHewn(V Centre,V Extent,Q Turned=Q::Identity,bool Boxed=true):Heart(Centre),Size(Extent),Lie(Turned)
    {
        if(Boxed)for(const V& Way:{V(1,0,0),V(-1,0,0),V(0,1,0),V(0,-1,0),V(0,0,1),V(0,0,-1)})Chip(Way,0.);
    }
    // Take a bite off whatever part of the block reaches furthest this way in its own frame.
    FHewn& Chip(V Way,double Bite)
    {
        const V Along0=Way.GetSafeNormal(),Out=Lie.RotateVector(Along0);
        Cuts.Add(FCut{Out,(Out|Heart)+(Along0.GetAbs()|Size)-Bite});
        return *this;
    }
    // A clean break through one place on the site. What lies toward Way is gone.
    FHewn& Split(V Way,V Through)
    {
        const V Out=Way.GetSafeNormal();
        Cuts.Add(FCut{Out,Out|Through});
        return *this;
    }
    // The outline of one side, or nothing when other cuts have taken all of it.
    FOutline Side(int K) const
    {
        const FCut& Own=Cuts[K];
        V X,Y;
        Span(Own.Out,X,Y);
        const V Middle=Heart+Own.Out*(Own.At-(Own.Out|Heart));
        const double Far=3.*Size.Size()+200.;
        FOutline Loop;
        Loop.Add(FNick{Middle-X*Far-Y*Far,INDEX_NONE});
        Loop.Add(FNick{Middle+X*Far-Y*Far,INDEX_NONE});
        Loop.Add(FNick{Middle+X*Far+Y*Far,INDEX_NONE});
        Loop.Add(FNick{Middle-X*Far+Y*Far,INDEX_NONE});
        for(int J=0;J<Cuts.Num() && Loop.Num()>2;++J)if(J!=K)Shear(Loop,Cuts[J],J);
        for(int J=Loop.Num()-1;J>=0 && Loop.Num()>2;--J)
            if((Loop[J].P-Loop[(J+1)%Loop.Num()].P).SizeSquared()<.04)Loop.RemoveAt(J);
        if(Loop.Num()<3)Loop.Reset();
        return Loop;
    }
    // Rub every edge down with one more cut. A few stay keen and a few go in a broad slant.
    void Wear(double Width,int Key)
    {
        const int Count=Cuts.Num();
        TArray<FCut,TInlineAllocator<40>> Facets;
        for(int K=0;K<Count;++K)
        {
            const FOutline Loop=Side(K);
            for(int J=0;J<Loop.Num();++J)
            {
                const int Other=Loop[J].Edge;
                if(Other<=K)continue;
                const V From=Loop[J].P,To=Loop[(J+1)%Loop.Num()].P;
                const double Bend=Cuts[K].Out|Cuts[Other].Out,Long=(To-From).Size();
                const double Luck=Chance(Key+K*61+Other),Broad=Width*(Luck<.8?1.:2.1);
                if(Bend>.52 || Long<Width || Luck<.14)continue;
                const double Deep=.5*Broad*FMath::Sqrt((1.-Bend)/FMath::Max(.2,1.+Bend));
                const double Near=Deep*Chance(Key+K*67+Other+500,.5,1.2),Away=Deep*Chance(Key+K*71+Other+900,.5,1.2);
                const V Out=((Cuts[K].Out+Cuts[Other].Out).GetSafeNormal()+(To-From)*((Away-Near)/(Long*Long))).GetSafeNormal();
                Facets.Add(FCut{Out,(Out|From)-Near});
            }
        }
        Cuts.Append(Facets);
    }
};

// ---- The mason. It holds the kit and knows which panel is being painted.

struct FArc
{
    // Centre, the radius where it starts and ends, and the same for its bearing in turns.
    double X,Y,Near,Far,From,To;
};
// A flat place to carve on. Across ^ Rise looks out of the stone.
struct FTablet
{
    V Centre,Out,Rise;
    double Size;
    V Across() const {return Rise^Out;}
    V At(Flat P,double Proud=0.) const {return Centre+Across()*(P.X*Size)+Rise*(P.Y*Size)+Out*Proud;}
};
struct FCrown
{
    V At;
    double Wide;
};
// A stone that lies where it fell.
struct FLie
{
    V At,Half;
    double Yaw,Dip,Roll;
};

struct FMason
{
    FNightBuild Kit;
    const bool Ornate;
    // All the art that nobody can break, and the panel that is being painted now.
    const int Rock;
    int Easel;

    FMason(FNightLandscape& Site,V Origin,double Yaw)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Rock(Kit.Paving()),Easel(Rock){}

    // -- Collision that stays for good. These run on every machine.

    void Mass(V Centre,V Size,Q Turned=Q::Identity)
    {
        Kit.Site.Block(Kit.At(Centre),Size,Kit.Turn(Turned));
    }
    // One box along a limb. Its own Z is always the axis nearest the sky, as the chart expects.
    void Bone(V From,V To,double Thick)
    {
        const V Run=(To-From).GetSafeNormal();
        const double Long=.5*(To-From).Size();
        if(FMath::Abs(Run.Z)>.70711)
            Mass((From+To)*.5,V(Thick,Thick,Long),FRotationMatrix::MakeFromZX(Run.Z>0.?Run:-Run,V::ForwardVector).ToQuat());
        else Mass((From+To)*.5,V(Long,Thick,Thick),FRotationMatrix::MakeFromXZ(Run,V::UpVector).ToQuat());
    }
    // One flat box along a petal or a plate that faces Out, under the same rule.
    void Plank(V From,V To,V Out,double Broad,double Thick)
    {
        const V Run=(To-From).GetSafeNormal(),Side=(Out^Run).GetSafeNormal();
        const V Axes[]={Run,Side,Run^Side};
        const V Half(.5*(To-From).Size(),Broad,Thick);
        int Up=0;
        for(int K=1;K<3;++K)if(FMath::Abs(Axes[K].Z)>FMath::Abs(Axes[Up].Z))Up=K;
        const int Next=(Up+1)%3,After=(Up+2)%3;
        Mass((From+To)*.5,V(Half[Next],Half[After],Half[Up]),
             FRotationMatrix::MakeFromZX(Axes[Up].Z<0.?-Axes[Up]:Axes[Up],Axes[Next]).ToQuat());
    }

    // -- Paint. All of it does nothing on a headless server.

    Reef::FReefMesh& Mesh(){return Kit.Art(Easel);}
    void Put(Reef::FReefMesh& Into,V P,V Normal,const Ink& Paint)
    {
        Into.Vertex(Kit.At(P),Kit.Heading.RotateVector(Normal),Paint);
    }
    // Bends sharper than Crease, a cosine, keep a hard edge. Gentler ones shade as one
    // curve. A corner counts by its angle and by the breadth of its face, so nobody can see
    // which way a quad was folded. Only light ever breaks at an edge. Paint goes by the mean
    // of all the faces round a knot and runs on across it, or every strip would have a tone
    // of its own. Nothing that the soil hides is drawn.
    void Lay(const FCast& Cast,double Crease,const FStuff& Stuff)
    {
        if(!Ornate)return;
        auto& Into=Mesh();
        const TArray<int>& Faces=Cast.Faces;
        const int Count=Faces.Num()/3,Total=Cast.Knots.Num();
        TArray<V> Unit,Mean;
        TArray<double> Share;
        TArray<int> First,Around;
        Unit.Reserve(Count);
        Share.Reserve(3*Count);
        Mean.Init(V::ZeroVector,Total);
        First.SetNumZeroed(Total+1);
        for(int F=0;F<Count;++F)
        {
            const V Tip[]={Cast.Knots[Faces[3*F]].P,Cast.Knots[Faces[3*F+1]].P,Cast.Knots[Faces[3*F+2]].P};
            const V Normal=(Tip[1]-Tip[0])^(Tip[2]-Tip[0]);
            const double Twice=Normal.Size();
            Unit.Add(Normal.GetSafeNormal(1.e-6));
            for(int K=0;K<3;++K)
            {
                const int Id=Faces[3*F+K];
                Share.Add(Twice*atan2(Twice,(Tip[(K+1)%3]-Tip[K])|(Tip[(K+2)%3]-Tip[K])));
                Mean[Id]+=Unit[F]*Share.Last();
                ++First[Id+1];
            }
        }
        for(int K=1;K<First.Num();++K)First[K]+=First[K-1];
        TArray<int> Next=First;
        Around.SetNumZeroed(Faces.Num());
        for(int K=0;K<Faces.Num();++K)Around[Next[Faces[K]]++]=K;
        struct FTwin{int Id;V Normal;};
        TArray<TArray<FTwin,TInlineAllocator<3>>> Twins;
        Twins.SetNum(Total);
        for(int F=0;F<Count;++F)
        {
            if(Unit[F].IsZero())continue;
            double Top=-BIG_NUMBER;
            for(int K=0;K<3;++K)Top=FMath::Max(Top,Cast.Knots[Faces[3*F+K]].P.Z);
            if(Top<-6.)continue;
            int Corner[3]={};
            for(int K=0;K<3;++K)
            {
                const int Id=Faces[3*F+K];
                V Sum=V::ZeroVector;
                for(int G=First[Id];G<First[Id+1];++G)
                {
                    const int Other=Around[G];
                    if((Unit[Other/3]|Unit[F])>=Crease)Sum+=Unit[Other/3]*Share[Other];
                }
                const V Normal=Sum.GetSafeNormal(1.e-6,Unit[F]);
                Corner[K]=INDEX_NONE;
                for(const FTwin& Twin:Twins[Id])if((Twin.Normal|Normal)>.9995)Corner[K]=Twin.Id;
                if(Corner[K]!=INDEX_NONE)continue;
                Corner[K]=Into.P.Num();
                Twins[Id].Add(FTwin{Corner[K],Normal});
                Put(Into,Cast.Knots[Id].P,Normal,Weather(Stuff,Cast.Knots[Id],Mean[Id].GetSafeNormal(1.e-6,Normal)));
            }
            Into.Tri(Corner[0],Corner[2],Corner[1]);
        }
    }
    // A turned form. Rows climb and columns go round, counterclockwise from above. Form
    // answers the knot in row R and column K.
    template<class TForm>
    void Weave(int Rows,int Cols,int Shut,double Crease,const FStuff& Stuff,TForm Form)
    {
        if(!Ornate)return;
        FCast Cast;
        TArray<int,TInlineAllocator<64>> Line;
        const bool Rolled=!(Shut&Unrolled);
        auto Pinched=[&](int R){return (R==0 && (Shut&ShutFoot)) || (R==Rows && (Shut&ShutTip));};
        for(int R=0;R<=Rows;++R)
        {
            Line.Add(Cast.Knots.Num());
            for(int K=0;K<(Pinched(R)?1:Rolled?Cols:Cols+1);++K)Cast.Knots.Add(Form(R,K));
        }
        for(int R=0;R<Rows;++R)
        for(int K=0;K<Cols;++K)
        {
            const bool Low=Pinched(R),High=Pinched(R+1);
            const int Next=Rolled?(K+1)%Cols:K+1;
            const int A=Line[R]+(Low?0:K),B=Line[R]+(Low?0:Next),D=Line[R+1]+(High?0:Next),E=Line[R+1]+(High?0:K);
            if(Low && High)continue;
            if(Low)Cast.Tri(A,D,E);
            else if(High)Cast.Tri(A,B,D);
            else Cast.Quad(A,B,D,E);
        }
        // A fan from the middle of a hollow outline would fold over itself. Each column of the
        // first half is joined to the one across from it instead, and either end is a triangle.
        for(int K=0;(Shut&Laced) && 2*K<Cols;++K)
        {
            const int Near=Line[0]+K,Far=Line[0]+Cols-K;
            if(K==0)Cast.Tri(Far-1,Near+1,Near);
            else if(2*K+2>=Cols)Cast.Tri(Far,Near+1,Near);
            else Cast.Quad(Far,Far-1,Near+1,Near);
        }
        Lay(Cast,Crease,Stuff);
    }
    // The same by shares. Rows climb with U and columns go round with W.
    template<class TForm>
    void Loft(int Rows,int Cols,int Shut,double Crease,const FStuff& Stuff,TForm Form)
    {
        Weave(Rows,Cols,Shut,Crease,Stuff,[&](int R,int K){return Form(double(R)/Rows,double(K)/Cols);});
    }
    // A limb along a curve, with a ring at each of these shares of its length. Skin answers a
    // knot whose P.X is the reach at (U,W) and whose P.Y pushes that corner further along. W
    // starts to one side and is toward Sky at a quarter.
    template<class TSkin>
    void Limb(const TArray<V>& Path,V Sky,TConstArrayView<double> Marks,int Cols,int Shut,double Crease,const FStuff& Stuff,TSkin Skin)
    {
        if(!Ornate)return;
        const FPerches Perches=Carry(Path,Sky,Marks);
        const int Last=Marks.Num()-1;
        Weave(Last,Cols,Shut,Crease,Stuff,[&](int R,int K)
        {
            const double W=double(K)/Cols;
            const FPerch& Here=Perches[R];
            FKnot Knot=Skin(Marks[R],W);
            // An end that has closed to a point is on the curve itself.
            const bool Point=(R==0 && (Shut&ShutFoot)) || (R==Last && (Shut&ShutTip));
            const double Reach=Point?0.:Knot.P.X,Push=Knot.P.Y;
            Knot.P=Here.At+Here.Arm(W)*Reach+Here.Run*Push;
            return Knot;
        });
    }
    // The same with evenly spaced rings.
    template<class TSkin>
    void Limb(const TArray<V>& Path,V Sky,int Rows,int Cols,int Shut,double Crease,const FStuff& Stuff,TSkin Skin)
    {
        if(!Ornate)return;
        TArray<double> Marks;
        for(int R=0;R<=Rows;++R)Marks.Add(double(R)/Rows);
        Limb(Path,Sky,TConstArrayView<double>(Marks),Cols,Shut,Crease,Stuff,Skin);
    }
    void Hew(FHewn Block,const FStuff& Stuff,int Key,double Wear=10.,double Shade=0.,double Trim=0.)
    {
        if(!Ornate)return;
        auto& Into=Mesh();
        const int Broad=Block.Cuts.Num();
        if(Wear>0.)Block.Wear(Wear,Key*997);
        for(int K=0;K<Block.Cuts.Num();++K)
        {
            const FOutline Loop=Block.Side(K);
            const int Count=Loop.Num();
            double Top=-BIG_NUMBER;
            V Middle=V::ZeroVector;
            for(const FNick& Nick:Loop)
            {
                Top=FMath::Max(Top,Nick.P.Z);
                Middle+=Nick.P/double(Count);
            }
            if(Count<3 || Top<-6.)continue;
            const V Out=Block.Cuts[K].Out;
            const bool Worn=K>=Broad;
            const double Tone=Shade+(Worn?.13:.1*(Chance(Key*131+K)-.5));
            const int Base=Into.P.Num();
            for(int J=0;J<Count;++J)
            {
                // A worn edge rolls over a little into the faces on either side of it. It stays
                // flat enough for the engraver, who gives up on anything past 21 degrees.
                V Normal=Out;
                if(Worn)
                {
                    for(int Edge:{Loop[(J+Count-1)%Count].Edge,Loop[J].Edge})
                        if(Edge>=0 && Edge<Broad)Normal+=Block.Cuts[Edge].Out*.5;
                    Normal=Normal.GetSafeNormal();
                }
                // Paint has gone from the edges. The engraver judges a face by its first corner,
                // so that bare rim is also what makes it stone. Rose to the edge passes for boards.
                Put(Into,Loop[J].P,Normal,Weather(Stuff,FKnot{Loop[J].P,Tone,.08*Trim},Out));
            }
            if(Worn || Trim<=.05)
            {
                for(int J=2;J<Count;++J)Into.Tri(Base,Base+J,Base+J-1);
                continue;
            }
            for(int J=0;J<Count;++J)
            {
                const V P=FMath::Lerp(Loop[J].P,Middle,.17);
                Put(Into,P,Out,Weather(Stuff,FKnot{P,Tone,Trim*(.88+.3*Mottle(P,47.))},Out));
            }
            for(int J=0;J<Count;++J)
            {
                const int Next=(J+1)%Count;
                Into.Tri(Base+J,Base+Count+Next,Base+Next);
                Into.Tri(Base+J,Base+Count+J,Base+Count+Next);
                if(J>1)Into.Tri(Base+Count,Base+Count+J,Base+Count+J-1);
            }
        }
    }
    // A dressed block with a couple of corners knocked off.
    void Block(V Centre,V Size,Q Turned,const FStuff& Stuff,int Key,double Wear=10.,double Shade=0.,double Trim=0.)
    {
        if(!Ornate)return;
        FHewn Cube(Centre,Size,Turned);
        const double Least=Size.GetMin();
        for(int K=0;K<2;++K)
        {
            const V Way(Chance(Key*17+K)<.5?-1.:1.,Chance(Key*19+K)<.5?-1.:1.,Chance(Key*23+K,.4,1.3));
            Cube.Chip(Way,Least*Chance(Key*29+K,.16,.5));
        }
        Hew(Cube,Stuff,Key,Wear,Shade,Trim);
    }
    // A loose stone with no two sides square to each other, sunk a little into the soil.
    void Scree(V At,double Size,const FStuff& Stuff,int Key)
    {
        if(!Ornate)return;
        const V Half(Size*Chance(Key+1,.75,1.1),Size*Chance(Key+2,.6,.9),Size*Chance(Key+3,.5,.75));
        FHewn Lump(At+Lift(.4*Half.Z),Half,Pose(Chance(Key+4)*Tau,Chance(Key+5,-.3,.3),Chance(Key+6,-.3,.3)),false);
        for(int K=0;K<6;++K)Lump.Chip(Ray(Tau*(K+Chance(Key+10+K,-.3,.3))/6.,Chance(Key+20+K,-.1,.6)),Size*Chance(Key+30+K,0.,.16));
        Lump.Chip(V(Chance(Key+40,.1,.5),Chance(Key+41,-.4,.4),1.),0.).Chip(V(-.6,Chance(Key+42,-.5,.5),1.),Size*.1).Chip(V(0,0,-1),0.);
        Hew(Lump,Stuff,Key,Size*.09);
    }

    // A raised cord that follows a surface. Its back is round, its corners are mitred, and it
    // runs out to a chiselled point at both ends unless it is closed. A closed one ends on the
    // place where it began. Bands is how many strips go over its back, or none to let its width
    // decide. Girths thin it along the way, and Foot is how much darker it is where it lies on.
    void Bead(TConstArrayView<V> Line,TConstArrayView<V> Outs,double Wide,double Tall,const FStuff& Stuff,
              double Shade=.12,double Trim=1.,bool Closed=false,int Bands=0,TConstArrayView<double> Girths={},double Foot=-.34)
    {
        if(!Ornate)return;
        struct FStop{V P,Out;double Full;};
        TArray<FStop,TInlineAllocator<48>> Stops;
        const int Last=Line.Num()-1;
        for(int J=0;J<=(Closed?Last-1:Last);++J)
        {
            const double Full=Girths.IsEmpty()?1.:Girths[J];
            if(Closed || (J>0 && J<Last))
            {
                Stops.Add(FStop{Line[J],Outs[J],Full});
                continue;
            }
            const V Inward=Line[J?Last-1:1]-Line[J];
            const FStop Tip{Line[J],Outs[J],0.};
            const FStop Neck{Line[J]+Inward*FMath::Min(.4,1.3*Wide/FMath::Max(.01,Inward.Size())),Outs[J],.92*Full};
            Stops.Add(J?Neck:Tip);
            Stops.Add(J?Tip:Neck);
        }
        const int Count=Stops.Num(),Strips=Bands>0?Bands:Wide<5.?2:Wide<16.?4:6;
        FCast Cast;
        TArray<int,TInlineAllocator<48>> Rows;
        for(int J=0;J<Count;++J)
        {
            const FStop& Here=Stops[J];
            Rows.Add(Cast.Knots.Num());
            // At a point all the strips run out into one knot, so the light has no seam there.
            if(Here.Full<=0.)
            {
                Cast.Knots.Add(FKnot{Here.P,Shade,Trim,.8});
                continue;
            }
            V Next=Stops[Closed?(J+1)%Count:FMath::Min(J+1,Count-1)].P-Here.P;
            V Prior=Here.P-Stops[Closed?(J+Count-1)%Count:FMath::Max(J-1,0)].P;
            if(Next.IsNearlyZero(1.e-3))Next=Prior;
            if(Prior.IsNearlyZero(1.e-3))Prior=Next;
            const V From=(Here.Out^Prior).GetSafeNormal(),To=(Here.Out^Next).GetSafeNormal();
            const V Aside=(From+To)/FMath::Max(.5,1.+(From|To));
            for(int K=0;K<=Strips;++K)
            {
                const double A=UE_DOUBLE_PI*K/Strips,Rise=pow(FMath::Max(0.,sin(A)),.8);
                const bool Low=K==0 || K==Strips;
                Cast.Knots.Add(FKnot{Here.P+Aside*(Wide*Here.Full*cos(A))+Here.Out*(Low?-2.:Tall*Here.Full*Rise),
                    Shade+(Low?Foot:.12*(Rise-1.)),Low?.3*Trim:Trim,Low?.6:.8});
            }
        }
        for(int J=0;J<(Closed?Count:Count-1);++J)
        {
            const int Onward=(J+1)%Count;
            const bool Opens=Stops[J].Full<=0.,Shuts=Stops[Onward].Full<=0.;
            if(Opens && Shuts)continue;
            for(int K=0;K<Strips;++K)
            {
                const int Here=Rows[J]+(Opens?0:K),Ahead=Rows[Onward]+(Shuts?0:K);
                if(Opens)Cast.Tri(Here,Ahead+1,Ahead);
                else if(Shuts)Cast.Tri(Here+1,Ahead,Here);
                else Cast.Quad(Here+1,Ahead+1,Ahead,Here);
            }
        }
        Lay(Cast,-.3,Stuff);
    }
    void Carve(const FTablet& Tablet,TConstArrayView<FArc> Arcs,double Wide,double Tall,const FStuff& Stuff,double Shade=.12)
    {
        if(!Ornate)return;
        for(const FArc& Arc:Arcs)
        {
            const double Sweep=FMath::Abs(Arc.To-Arc.From),Radius=Tablet.Size*(.65*FMath::Max(Arc.Near,Arc.Far)+.35*FMath::Min(Arc.Near,Arc.Far));
            const int Count=FMath::Clamp(Chords(Radius,Sweep),3,44);
            TArray<V> Line,Outs;
            for(int J=0;J<=Count;++J)
            {
                const double T=double(J)/Count,A=Tau*FMath::Lerp(Arc.From,Arc.To,T),R=FMath::Lerp(Arc.Near,Arc.Far,T);
                Line.Add(Tablet.At(Flat(Arc.X+R*cos(A),Arc.Y+R*sin(A))));
                Outs.Add(Tablet.Out);
            }
            Bead(Line,Outs,Wide,Tall,Stuff,Shade,1.,FMath::IsNearlyEqual(Sweep,1.) && Arc.Near==Arc.Far);
        }
    }
    void Rule(const FTablet& Tablet,std::initializer_list<Flat> Marks,double Wide,double Tall,const FStuff& Stuff,double Shade=.12)
    {
        if(!Ornate)return;
        TArray<V> Line,Outs;
        for(const Flat& Mark:Marks){Line.Add(Tablet.At(Mark));Outs.Add(Tablet.Out);}
        Bead(Line,Outs,Wide,Tall,Stuff,Shade,1.,Line.Num()>3 && Line[0].Equals(Line.Last(),.1));
    }
    // A ring worn round a limb at one place along its curve. Girth answers how far the skin
    // beneath it reaches at a bearing, so it lies close all the way round. Sky has to be the
    // one that the limb was drawn with. A Plait draws in every other link and makes it a rope.
    template<class TGirth>
    void Torc(const TArray<V>& Path,V Sky,double U,double Wide,double Tall,const FStuff& Stuff,double Shade,int Count,TGirth Girth,double Plait=0.)
    {
        if(!Ornate)return;
        double Marks[9];
        for(int J=0;J<9;++J)Marks[J]=U*J/8.;
        const FPerch Seat=Carry(Path,Sky,Marks).Last();
        TArray<V> Line,Outs;
        TArray<double> Links;
        for(int J=0;J<=Count;++J)
        {
            const double W=double(J%Count)/Count;
            Line.Add(Seat.At+Seat.Arm(W)*(Girth(W)-.3*Tall));
            Outs.Add(Seat.Arm(W));
            Links.Add(J%2?1.-Plait:1.);
        }
        Bead(Line,Outs,Wide,1.3*Tall,Stuff,Shade,1.,true,0,Links);
    }
    // A flagstone no higher than the sole of a shoe. Its corners run counterclockwise.
    void Flag(TConstArrayView<V> Loop,const FStuff& Stuff,double Shade,double Trim=0.)
    {
        if(!Ornate)return;
        const int Count=Loop.Num();
        V Middle=V::ZeroVector;
        for(const V& P:Loop)Middle+=P/double(Count);
        FCast Cast;
        Cast.Knots.Add(FKnot{V(Middle.X,Middle.Y,2.7),Shade,Trim,.35});
        for(int J=0;J<Count;++J)
        {
            const V Inner=FMath::Lerp(Loop[J],Middle,.06);
            Cast.Knots.Add(FKnot{V(Inner.X,Inner.Y,2.5),Shade+.05,Trim,.2});
            Cast.Knots.Add(FKnot{V(Loop[J].X,Loop[J].Y,-1.),Shade-.22,0.,0.});
        }
        for(int J=0;J<Count;++J)
        {
            const int Here=1+2*J,Next=1+2*((J+1)%Count);
            Cast.Tri(0,Here,Next);
            Cast.Quad(Here+1,Next+1,Next,Here);
        }
        Lay(Cast,.9,Stuff);
    }
    // A split in a skin of stone, black at heart and broken pale along both of its lips. It is
    // widest in the middle.
    void Rift(TConstArrayView<V> Line,TConstArrayView<V> Outs,double Wide,const FStuff& Stuff)
    {
        if(!Ornate)return;
        TArray<double> Girths;
        for(int J=0;J<Line.Num();++J)Girths.Add(FMath::Lerp(.35,1.,sin(UE_DOUBLE_PI*J/FMath::Max(1,Line.Num()-1)))*(J%2?1.12:.86));
        Bead(Line,Outs,Wide,1.8,Stuff,-.52,0.,false,2,Girths,.56);
    }
    // One that wanders from one place on a flat face to another.
    void Crack(V From,V To,V Out,double Wide,const FStuff& Stuff,int Key)
    {
        if(!Ornate)return;
        const V Run=To-From,Aside=(Out^Run).GetSafeNormal();
        const int Count=FMath::Clamp(FMath::CeilToInt32(Run.Size()/42.),4,18);
        TArray<V> Line,Outs;
        for(int J=0;J<=Count;++J)
        {
            const bool End=J==0 || J==Count;
            Line.Add(From+Run*(double(J)/Count)+Aside*(End?0.:(J%2?1.:-1.)*Run.Size()*Chance(Key+J,.008,.045)));
            Outs.Add(Out);
        }
        Rift(Line,Outs,Wide,Stuff);
    }

    // -- Things that grow. A leaf is one sheet, seen from either side.

    void Shard(Reef::FReefMesh& Into,V A,V B,V D,const Ink& Paint)
    {
        const V Normal=((B-A)^(D-A)).GetSafeNormal(1.e-6,V::UpVector);
        const int Base=Into.P.Num();
        Put(Into,A,Normal,Paint);Put(Into,B,Normal,Paint);Put(Into,D,Normal,Paint);
        Into.Tri(Base,Base+2,Base+1);
    }
    // Seven points and six facets that shade as one curve. The sides rise from the midrib,
    // and the leaf pales from its heel to its tip. The first point is the heel, and then come
    // the midrib, the tip and both sides. Give is what the wind takes of each if it is cloth.
    static constexpr double Give[]={0.,.22,.9,.07,.34,.07,.34};
    void Leaf(Reef::FReefMesh& Into,V From,V Tip,V Up,double Wide,const Ink& Lit,const Ink& Dim)
    {
        const V Run=Tip-From,Left=(Up^Run).GetSafeNormal(1.e-8,V::RightVector),Sky=(Run^Left).GetSafeNormal(1.e-8,V::UpVector);
        const int Base=Into.P.Num();
        auto Edge=[&](double Hand,double T,double Share,double Pale)
        {
            Put(Into,From+Run*T+Left*(Hand*Share*Wide)+Sky*(.26*Share*Wide),(Sky-Left*(.42*Hand)).GetSafeNormal(),Mix(Dim,Lit,Pale));
        };
        Put(Into,From,Sky,Mix(Dim,Lit,-.18));
        Put(Into,From+Run*.45-Sky*(.05*Wide),Sky,Mix(Dim,Lit,.36));
        Put(Into,Tip,Sky,Lit);
        Edge(1.,.24,.76,.62);
        Edge(1.,.57,.92,.94);
        Edge(-1.,.24,.76,.3);
        Edge(-1.,.57,.92,.68);
        static constexpr int Facets[][3]={{0,1,3},{1,4,3},{1,2,4},{0,5,1},{5,6,1},{6,2,1}};
        for(const int (&Facet)[3]:Facets)Into.Tri(Base+Facet[0],Base+Facet[2],Base+Facet[1]);
    }
    // An open flower that looks along Look. Cup lifts the tips of its petals. Each petal is
    // nicked at its rim and deepens toward the heart.
    void Bloom(Reef::FReefMesh& Into,V At,V Look,double Size,int Petals,double Cup,const Ink& Lit,const Ink& Dim,const Ink& Heart,double Turn)
    {
        V X,Y;
        Span(Look,X,Y);
        auto On=[&](double A,double Reach,double Rise){return At+(X*cos(A)+Y*sin(A))*(Size*Reach)+Look*(Size*Rise);};
        const double Fan=Tau/Petals;
        const Ink Deep=Mix(Dim,Lit,-.3);
        for(int K=0;K<Petals;++K)
        {
            const double A=Turn+Fan*K;
            const int Base=Into.P.Num();
            const V Way=X*cos(A)+Y*sin(A),Aside=Look^Way;
            auto Brink=[&](double Lean,double Reach,double Rise,double Pale)
            {
                Put(Into,On(A+Lean*Fan,Reach,Rise),(Look-Way*(.8*Cup)-Aside*(1.1*Lean)).GetSafeNormal(),Mix(Dim,Lit,Pale));
            };
            Put(Into,On(A,.07,.02),Look,Deep);
            Brink(-.43,.56,.1+.42*Cup,.45);
            Brink(-.2,1.,Cup,1.);
            Brink(0.,.84,.86*Cup,.8);
            Brink(.2,1.,Cup,1.);
            Brink(.43,.56,.1+.42*Cup,.3);
            for(int J=1;J<5;++J)Into.Tri(Base,Base+J+1,Base+J);
        }
        for(int K=0;K<3;++K)Shard(Into,On(Turn+Tau*K/3.,.2,.08),On(Turn+Tau*(K+1)/3.,.2,.08),On(0.,0.,.32),Heart);
    }
    // A rounded stud on a face, Wide across and High along Rise. Its size settles how many
    // sides it gets unless somebody says otherwise.
    void Boss(V Centre,V Out,V Rise,double Wide,double High,double Proud,const FStuff& Stuff,double Shade=0.,double Trim=0.,int Cols=0,int Rows=0)
    {
        const V Across=Rise^Out;
        if(Cols<=0)Cols=FMath::Clamp(Chords(FMath::Max(Wide,High),1.,.7),9,26);
        if(Rows<=0)Rows=FMath::Clamp(Cols/5,2,5);
        Loft(Rows,Cols,ShutTip,.5,Stuff,[&](double U,double W)
        {
            const double Swell=cos(.25*Tau*U),Rising=sin(.25*Tau*U);
            const V Arm=Across*(cos(W*Tau)*Wide)+Rise*(sin(W*Tau)*High);
            return FKnot{Centre+Arm*Swell+Out*(Proud*Rising),Shade-.14*(1.-U),Trim,.5};
        });
    }
    // Arching fronds from one crown, each with leaflets on both sides of its rib. They are
    // cloth too and nod in the wind, more and more toward their tips.
    void Fern(V Root,double Reach,int Fronds,const FOchre& Green,int Key)
    {
        if(!Ornate)return;
        auto& Into=Kit.Ribbon(Easel);
        constexpr int Pairs=6;
        const V Heart=Kit.At(Root);
        for(int F=0;F<Fronds;++F)
        {
            const int First=Into.P.Num();
            const V Way=Ray(Tau*(F+Chance(Key+F,-.3,.3))/Fronds),Side(-Way.Y,Way.X,0.);
            const double Long=Reach*Chance(Key+F+40,.72,1.1),High=Long*Chance(Key+F+80,.55,.95);
            auto Rib=[&](double T){return Root+Way*(Long*T)+Lift(High*(2.2*T-1.85*T*T));};
            for(int J=1;J<=Pairs;++J)
            {
                const double T=J/(Pairs+1.),Wide=Long*.27*sin(Tau*(.05+.42*T));
                const V Near=Rib(T-.08),Far=Rib(T+.055),Sky=((Far-Near)^Side).GetSafeNormal(1.e-8,V::UpVector);
                const Ink Heel(Green.At(.14+.3*T),.76f),Tint(Green.At(.4+.4*T+Chance(Key+F*9+J,-.06,.06)),.72f),Edge(Green.At(.62+.34*T),.7f);
                for(double Hand:{-1.,1.})
                {
                    // A leaflet is broad at the rib, sweeps forward and droops to its point.
                    const V Out=Side*Hand,Belly=Rib(T+.075)+Out*(.56*Wide)+Lift(.06*Wide),Tip=Rib(T)+Way*(.12*Long)+Out*Wide-Lift(.32*Wide);
                    const int Base=Into.P.Num();
                    Put(Into,Near,Sky,Heel);
                    Put(Into,Far,Sky,Heel);
                    Put(Into,Belly,(Sky+Out*.25).GetSafeNormal(),Tint);
                    Put(Into,Tip,(Sky+Out*.7).GetSafeNormal(),Edge);
                    // Seen from the sky it winds one way on the left of the rib and the other on its right.
                    for(int N=1;N<3;++N)Into.Tri(Base,Base+(Hand>0.?N+1:N),Base+(Hand>0.?N:N+1));
                }
            }
            Leaf(Into,Rib(.84),Rib(1.05),V::UpVector,.06*Long,Ink(Green.At(.95),.7f),Ink(Green.At(.6),.72f));
            for(int I=First;I<Into.P.Num();++I)Into.UV[I].X=.4*FMath::Square(FMath::Min(1.,(Into.P[I]-Heart).Size2D()/Long));
        }
    }
    // Vines that hang from a ledge. They are cloth, pinned at the top and free at the
    // bottom, so they stir in the wind and never stop anybody.
    void Curtain(V From,V To,V Out,int Strands,double Short,double Long,const FOchre& Green,const Ink& Bud,int Key)
    {
        if(!Ornate)return;
        auto& Into=Kit.Ribbon(Easel);
        const V Aside=(To-From).GetSafeNormal();
        for(int K=0;K<Strands;++K)
        {
            const int Own=Key+K*53;
            const V Hook=FMath::Lerp(From,To,(K+Chance(Own,.1,.9))/Strands)+Out*Chance(Own+1,1.,15.);
            const double Drop=Chance(Own+2,Short,Long),Phase=Tau*Chance(Own+3);
            const int Knots=FMath::Clamp(FMath::RoundToInt32(Drop/58.),3,9),First=Into.P.Num();
            auto Hang=[&](double U){return Hook-Lift(Drop*U)+Out*(9.*sin(4.*U+Phase)*U)+Aside*(13.*sin(3.*U+2.*Phase)*U);};
            for(int J=1;J<=Knots;++J)
            {
                const double U=double(J)/Knots;
                const V Upper=Hang(U-1./Knots),Here=Hang(U),Slim=Aside*(2.4*(1.15-U));
                const Ink Stalk(Green.At(.2+.2*U),.8f),Lit(Green.At(.5+.4*U+Chance(Own+J+9,-.1,.1)),.7f),Dim(Green.At(.32+.36*U),.72f);
                const V Face=((Here-Upper)^Slim).GetSafeNormal(1.e-6,Out);
                const int Base=Into.P.Num();
                for(const V& P:{Upper-Slim,Here-Slim,Here+Slim,Upper+Slim})Put(Into,P,Face,Stalk);
                Into.Tri(Base,Base+2,Base+1);
                Into.Tri(Base,Base+3,Base+2);
                const double Size=Chance(Own+J+20,17.,31.)*(1.1-.35*U),Hand=J%2?1.:-1.;
                Leaf(Into,Here,Here+Aside*(Hand*Size)+Out*(.3*Size)-Lift(.62*Size),Out,.42*Size,Lit,Dim);
                Leaf(Into,Hang(U-.5/Knots),Hang(U-.5/Knots)-Aside*(Hand*.9*Size)+Out*(.4*Size)-Lift(.6*Size),Out,.38*Size,Dim,Lit);
            }
            if(K%3==0)Bloom(Into,Hang(1.),(Out-Lift(.6)).GetSafeNormal(),Chance(Own+4,11.,17.),5,.4,Bud,Bud,Ink(0xffd36a,.5f,0.f,.5f),Phase);
            const double Top=Kit.At(Hook).Z;
            for(int I=First;I<Into.P.Num();++I)
                Into.UV[I].X=.0042*Drop*FMath::Square(FMath::Clamp((Top-Into.P[I].Z)/Drop,0.,1.));
        }
    }
    // One cloud of blossom or leaf. It is heaped up from billows that go dark where they press
    // together. Loose petals peel off its skin and break the outline. They are lit like the
    // place they lie on, so the whole cloud turns from sun to shade as one form.
    void Cloud(V Centre,double Wide,double High,const FStuff& Stuff,const Ink& Lit,const Ink& Dim,int Key,int Loose,int Flowers)
    {
        if(!Ornate)return;
        constexpr int Tiers=7,Cols=18;
        const double Phase=Tau*Chance(Key),Squash=Chance(Key+1,.78,1.);
        const Q Turn=Spin(Tau*Chance(Key+2));
        static constexpr double Reach[]={0.,.6,.92,1.,.93,.7,.37,0.},Rise[]={-.14,-.25,-.17,.05,.38,.7,.93,1.};
        auto Skin=[&](int R,double W)
        {
            const double A=Tau*W,Lobe=.5+.5*cos(5.*A+Phase),Swell=R>0 && R<Tiers?.86+.15*Lobe:1.;
            const V P=Centre+Turn.RotateVector(V(cos(A)*Wide*Reach[R]*Swell,sin(A)*Wide*Squash*Reach[R]*Swell,High*(Rise[R]+(R>0?.08*Lobe:0.))));
            // Noise that is folded at zero swells in round heaps with a crease between them.
            const double Heap=FMath::Abs(Mottle(P+V(19.*Key,0.,0.),.46*Wide));
            return FKnot{P+(P-Centre+Lift(.2*High)).GetSafeNormal()*(Wide*(.21*Heap-.05)),
                .15*(Lobe-.55)+.34*(Heap-.3)+.1*(Rise[R]-.3),0.,1.};
        };
        Weave(Tiers,Cols,ShutFoot|ShutTip,.1,Stuff,[&](int R,int K){return Skin(R,double(K)/Cols);});
        // The loose ones are cloth, like the vines, and lift a little in every gust.
        auto& Into=Kit.Ribbon(Easel);
        for(int K=0;K<Loose;++K)
        {
            // Every other one hangs at the rim. The rest are strewn over the crown.
            const int R=K%2?4+K/2%3:2+K/2%2,First=Into.P.Num();
            const double W=.618*K+Chance(Key+10+K,-.04,.04),Size=.19*Wide*Chance(Key+40+K,.7,1.3);
            const V Root=Skin(R,W).P,Sky=(Root-Centre+Lift(.3*High)).GetSafeNormal(),Fall=(Skin(R-1,W).P-Root).GetSafeNormal();
            const V Way=(Fall+(Sky^Fall)*Chance(Key+70+K,-.9,.9)+Sky*Chance(Key+100+K,.25,.7)).GetSafeNormal();
            Leaf(Into,Root-Sky*(.12*Size)-Way*(.2*Size),Root+Way*Size,Sky,.36*Size,Lit,Dim);
            for(int I=First;I<Into.P.Num();++I)Into.UV[I].X=.4*Give[I-First];
        }
        const int First=Into.P.Num();
        for(int K=0;K<Flowers;++K)
        {
            const FKnot Seat=Skin(K%2?4:5,Chance(Key+130+K));
            Bloom(Into,Seat.P,(Seat.P-Centre+Lift(.6*Wide)).GetSafeNormal(),Wide*Chance(Key+150+K,.1,.16),5,.35,Lit,Dim,Ink(0xffd36a,.5f,0.f,.4f),K*2.1);
        }
        for(int I=First;I<Into.P.Num();++I)Into.UV[I].X=.03;
    }
    // A root or a bough. It tapers from one girth to the other, swells at the joints and is
    // roped with cords of bark that wind slowly round it.
    void Bough(const TArray<V>& Path,double Thick,double Thin,const FStuff& Bark,int Key,int Rows=12,int Cols=8,int Shut=ShutTip)
    {
        Limb(Path,V(.31,.17,.94),Rows,Cols,Shut,.25,Bark,[&](double U,double W)
        {
            const double Knob=1.+.12*sin(9.*U+Key)+.08*cos(2.*Tau*W+5.*U+Key),Cord=cos(3.*Tau*W+7.*U+Key);
            return FKnot{V(FMath::Lerp(Thick,Thin,pow(U,.8))*Knob*(1.+.07*Cord),0.,0.),.13*Cord-.03};
        });
    }
    // One leaning trunk, a bough to every cloud of leaves, and the clouds themselves. A trunk
    // that is held up in the air by its roots needs ShutFoot. It hangs in them by a round
    // boss, or you could look up inside it.
    void Tree(const TArray<V>& Trunk,double Girth,std::initializer_list<FCrown> Crowns,const FStuff& Bark,const FStuff& Foliage,
              const Ink& Lit,const Ink& Dim,int Key,int Shut=0)
    {
        if(!Ornate)return;
        static constexpr double Marks[]={0.,.014,.05,.12,.21,.32,.44,.57,.71,.85,1.};
        Limb(Trunk,V(.31,.17,.94),Marks,12,Shut,.25,Bark,[&](double U,double W)
        {
            const double Cord=cos(4.*Tau*W+6.*U+Key),Knob=1.+.1*sin(9.*U+Key)+.07*cos(2.*Tau*W+5.*U+Key)+.07*Cord;
            const double Belly=Shut&ShutFoot?FMath::Sqrt(FMath::Min(1.,U/.12)):1.;
            return FKnot{V(Girth*FMath::Lerp(1.,.42,pow(U,.8))*Knob*Belly,0.,0.),.13*Cord-.03-.16*(1.-Belly)};
        });
        // Blossom comes loose more easily than the leather leaves of a mangrove.
        const V Fork=Trunk.Last();
        const bool Hung=(Shut&ShutFoot)!=0;
        int K=0;
        for(const FCrown& Crown:Crowns)
        {
            const V Reach=Crown.At-Fork;
            const double Own=.34*Girth*Chance(Key+K,.8,1.15);
            Bough({Fork-Reach*.08,Fork+Reach*.5-Lift(.12*Reach.Size()),Crown.At+Lift(.2*Crown.Wide)},Own,.3*Own,Bark,Key+K+20,6,6);
            Cloud(Crown.At,Crown.Wide,.54*Crown.Wide,Foliage,Lit,Dim,Key+131*K+60,Hung?14:22,Hung?0:3);
            ++K;
        }
    }
    // Low stones to fight from, in ones and twos.
    void Cover(std::initializer_list<FLie> Stones,const FStuff& Stuff,int Key)
    {
        for(const FLie& Stone:Stones)
        {
            const Q Turned=Pose(Stone.Yaw,Stone.Dip,Stone.Roll);
            Mass(Stone.At,Stone.Half,Turned);
            Block(Stone.At,Stone.Half,Turned,Stuff,Key++,14.);
        }
    }
    // Petals lying where they fell, each folded once and no thicker than paper.
    void Strew(V Around,double Spread,int Count,double Size,const Ink& Lit,const Ink& Dim,int Key)
    {
        if(!Ornate)return;
        for(int K=0;K<Count;++K)
        {
            const V At=Around+Ray(Tau*Chance(Key+K))*(Spread*FMath::Sqrt(Chance(Key+K+300)))+Lift(Chance(Key+K+600,2.5,4.5));
            const V Way=Ray(Tau*Chance(Key+K+900))*(Size*Chance(Key+K+1200,.6,1.2));
            Leaf(Mesh(),At,At+Way,V::UpVector,.34*Way.Size(),Lit,Dim);
        }
    }
    // A handful of open flowers close to the soil. The wind barely reaches them.
    void Posy(V Around,double Spread,int Count,double Size,int Petals,const Ink& Lit,const Ink& Dim,const Ink& Heart,int Key)
    {
        if(!Ornate)return;
        auto& Into=Kit.Ribbon(Easel);
        const int First=Into.P.Num();
        for(int K=0;K<Count;++K)
        {
            const V Aside=Ray(Tau*Chance(Key+K))*(Spread*FMath::Sqrt(Chance(Key+K+300)));
            const double Own=Size*Chance(Key+K+600,.65,1.15);
            Bloom(Into,Around+Aside+Lift(.55*Own),(V::UpVector*1.6+Aside.GetSafeNormal()).GetSafeNormal(),Own,Petals,.45,Lit,Dim,Heart,Key+K);
        }
        for(int I=First;I<Into.P.Num();++I)Into.UV[I].X=.02;
    }
};

// ==== Blossom Wood. Pale river stone, worn paint in rose and jade, and moss on all of it.

const FOchre RiverStone(0x3b3650,0x8b8490,0xcfc0ae,0xf9edd3),EmeraldMoss(0x1b4736,0x3a8743,0x83c049,0xd6eb7e);
const FOchre RosePaint(0x5a2347,0xb44678,0xf08dac,0xffd8d4),JadePaint(0x0d4a4a,0x1d957f,0x7eddb2,0xe8ffef,.22);
const FOchre SpiritJade(0x138a7c,0x3fd9b4,0xa6ffdc,0xf2fff8,1.7),GoldPaint(0x6a3c2c,0xc78934,0xf3c55c,0xffefb2);
const FOchre FigBark(0x36233a,0x755264,0xb58b84,0xeacfb6),VineGreen(0x174b38,0x2f8a4a,0x7dc653,0xd9f08a);
const FOchre CherryCloud(0x9a2f6a,0xe0689c,0xffa9c6,0xffe6e6);
// The same stone with jade, rose or light laid into its carving.
const FStuff JadeWork{RiverStone,JadePaint,EmeraldMoss,.5,.88,.4,0.},RoseWork{RiverStone,RosePaint,EmeraldMoss,.5,.88,.62,0.};
const FStuff SpiritWork{RiverStone,SpiritJade,EmeraldMoss,.3,.86,.25,0.},GoldWork{RiverStone,GoldPaint,EmeraldMoss,.42,.88,.4,.35};
const FStuff FigWood{FigBark,RosePaint,EmeraldMoss,.42,.84,.7,0.},CherryBlow{CherryCloud,CherryCloud,CherryCloud,-1.,.82,.8,0.};
const Ink PetalLit(0xffc3d6,.6f),PetalDim(0xf07fae,.62f),PetalDeep(0xd94f8e,.6f);

// How one face differs from another. The split leans by Slant, passes Off from the middle
// and has let one side slide back by Slip. Spall is how much of a cheek has fallen away.
struct FMien
{
    double Brow=1.,Lips=1.,Jaw=1.,Slant=0.,Off=9.,Slip=0.,Spall=0.;
    int Skip=1;
};
// How far each place on a face stands out, in half widths of that face, and its shade.
static FKnot Feature(double Y,double Z,const FMien& Mien)
{
    const double A=FMath::Abs(Y);
    const double Socket=Bump(A-.43,.25)*Bump(Z-.27,.16);
    const double Shelf=Bump(Z-.5-.05*cos(4.*(A-.42)),.085)*Soft(.05,.17,A)*(1.-Soft(.74,.96,A));
    const double Cheek=Bump(A-.6,.26)*Bump(Z+.16,.25);
    const double Upper=Bump(Z+.49,.055)*(1.-Soft(.27,.47,A))*(1.-.3*Bump(A,.05));
    const double Lower=Bump(Z+.68,.065)*(1.-Soft(.21,.42,A));
    const double Line=Bump(Z+.585,.022)*(1.-Soft(.42,.54,A));
    const double Corner=Bump(A-.49,.06)*Bump(Z+.575,.07),Chin=Bump(A,.26)*Bump(Z+1.,.14);
    // The fold from the wing of the nose past the corner of the mouth, the groove under the
    // nose, and the hollow between the lower lip and the chin.
    const double Fold=Bump(A-.27+.94*(Z+.27),.055)*Soft(-.76,-.6,Z)*(1.-Soft(-.36,-.24,Z));
    const double Gutter=Bump(A,.045)*Bump(Z+.4,.07),Dip=Bump(A,.2)*Bump(Z+.8,.05);
    const double Out=-.15*Socket+.12*Mien.Brow*Shelf+.075*Cheek+.16*Mien.Lips*(Upper+Lower)-.08*Line-.05*Corner+.13*Mien.Jaw*Chin
        -.035*Fold-.03*Gutter-.035*Dip;
    return FKnot{V(Out,0.,0.),-.24*Socket+.08*Shelf+.03*Cheek+.05*(Upper+Lower)-.32*Line-.16*Corner+.03*Chin-.11*Fold-.07*Gutter-.08*Dip};
}

struct FSanctuary:FMason
{
    using FMason::FMason;

    // A guardian's face. It looks along the X of Look, and S is half its width. The brows,
    // eyelids, nose and ears are pieces of their own, so they stay crisp from the footpath.
    void Visage(V At,Q Look,double S,const FMien& Mien,int Key)
    {
        if(!Ornate)return;
        // Rows and columns crowd where the lips, lids and brows turn. The slit of the mouth has
        // an even number, so a face that skips every other row still has it.
        static constexpr double Levels[]={-1.34,-1.26,-1.18,-1.1,-1.03,-.96,-.89,-.83,-.78,-.735,-.695,-.66,-.632,-.608,-.585,-.562,-.53,-.495,-.455,-.41,-.355,
            -.29,-.22,-.14,-.06,.01,.07,.12,.17,.22,.27,.32,.37,.42,.47,.51,.55,.6,.67,.77,.9};
        static constexpr double Bearings[]={0.,.06,.12,.18,.24,.3,.36,.42,.48,.54,.6,.67,.75,.85,.98,1.14,1.33,1.54,1.75};
        constexpr int High=int(UE_ARRAY_COUNT(Levels))-1,Wide=int(UE_ARRAY_COUNT(Bearings))-1;
        constexpr double Turn=62.*Deg;
        auto Set=[&](V P){return At+Look.RotateVector(P*S);};
        // A place on the skin, in units of S. B goes round the face from its middle.
        auto Flesh=[&](double B,double Z)
        {
            const double A=Turn*B,Fore=.88-.1*Soft(.5,1.1,Z)+.05*Bump(Z+.55,.35)-.3*Soft(1.04,1.36,-Z);
            const double Broad=1.-.07*Soft(0.,.9,Z)-.42*Soft(.3,1.36,-Z);
            const double R=pow(pow(FMath::Abs(cos(A))/Fore,3.)+pow(FMath::Abs(sin(A))/Broad,3.),-1./3.);
            const V P(R*cos(A),R*sin(A),Z);
            const double Front=Soft(.02,.42,cos(A));
            FKnot Knot=Feature(P.Y,Z,Mien);
            const double Slid=Mien.Slip*Soft(-.02,.02,P.Y*cos(Mien.Slant)+Z*sin(Mien.Slant)-Mien.Off);
            const double Gone=Mien.Spall*Soft(0.,.4,1.-Flat((P.Y+.7)/.36,(Z+.8)/.4).Size());
            const V Place=Set(P);
            const double Worn=.022*Mottle(Place,1.1*S)+.013*Mottle(Place,.3*S);
            const double Out=Front*Knot.P.X*(1.-Gone)-Slid-Gone*(.15+.08*Mottle(Place,.22*S))+Worn;
            Knot.P=P+Ray(.6*A)*Out-Lift(.45*Slid);
            Knot.Shade=Front*Knot.Shade*(1.-Gone)+.12*Gone+2.*Worn;
            Knot.Bare=FMath::Max(.35,Gone);
            return Knot;
        };
        Loft(High/Mien.Skip,2*Wide/Mien.Skip,Unrolled,.5,JadeWork,[&](double U,double W)
        {
            const int J=FMath::RoundToInt32(W*2.*Wide)-Wide;
            FKnot Knot=Flesh(J<0?-Bearings[-J]:Bearings[J],Levels[FMath::RoundToInt32(U*High)]);
            Knot.P=Set(Knot.P);
            return Knot;
        });
        // Marks on the face are given as bearing and height, and this follows a curve through them.
        const bool Fine=Mien.Skip<2;
        auto Trace=[&](const TArray<V>& Marks,int Count,TArray<V>& Line,TArray<V>& Outs)
        {
            for(int J=0;J<=Count;++J)
            {
                const V Mark=Along(Marks,double(J)/Count);
                const V P=Flesh(Mark.X,Mark.Y).P;
                Line.Add(Set(P+Ray(.8*Turn*Mark.X)*Mark.Z));
                Outs.Add(Look.RotateVector(Ray(.8*Turn*Mark.X)));
            }
        };
        // A line drawn there. With Swell it is chiselled like a brow, full near its root and
        // drawn out thin at both ends.
        auto Draw=[&](const TArray<V>& Marks,int Count,double Broad,double Tall,const FStuff& Stuff,double Shade,double Trim,bool Swell=false,int Bands=0)
        {
            TArray<V> Line,Outs;
            TArray<double> Girths;
            Trace(Marks,Count,Line,Outs);
            for(int J=0;J<=Count && Swell;++J)Girths.Add(1.45*pow(sin(UE_DOUBLE_PI*(.12+.8*pow(double(J)/Count,.75))),1.2));
            Bead(Line,Outs,Broad*S,Tall*S,Stuff,Shade,Trim,false,Bands,Girths);
        };
        // The nose climbs from under its tip to the bridge between the brows.
        const V Bridge[]={V(-.31,.17,0.),V(-.285,.2,.24),V(-.2,.2,.33),V(-.09,.155,.3),V(.08,.115,.2),V(.26,.09,.11),V(.45,.08,.03)};
        Loft(Fine?12:6,Fine?8:6,Unrolled,.7,JadeWork,[&](double U,double W)
        {
            const V Row=Along(Bridge,U);
            const double Aside=2.*W-1.,Rib=1.-pow(FMath::Abs(Aside),1.7);
            const V P(Flesh(Aside*Row.Y,Row.X).P.X+Row.Z*Rib-.05*pow(FMath::Abs(Aside),3.),Aside*Row.Y,Row.X);
            return FKnot{Set(P),.1*Rib-.3*(1.-Soft(.04,.2,U)),0.,.2};
        });
        const V Fore=Look.GetAxisX(),Side=Look.GetAxisY(),Rise=Look.GetAxisZ();
        for(double Hand:{-1.,1.})
        {
            const V Cheek=(Fore*.75+Side*(.66*Hand)).GetSafeNormal();
            Boss(Set(V(Flesh(.19*Hand,-.2).P.X,.18*Hand,-.21)),Cheek,Rise,.085*S,.075*S,.11*S,JadeWork,-.02,0.,Fine?14:9,Fine?4:3);
            // Heavy lids over a slit of light. The eye is still awake.
            const V Ahead=(Fore+Side*(.28*Hand)).GetSafeNormal(),Across=Rise^Ahead,Eye=Set(Flesh(.44*Hand,.26).P-V(.02,0.,0.));
            Boss(Eye,Ahead,Rise,.21*S,.12*S,.13*S,JadeWork,.04,0.,Fine?24:16,Fine?6:4);
            // A place on the swell of the lid, in the lid's own frame.
            auto Lid=[&](double T,double Up,double Proud)
            {
                const double Aside=.92*(2.*T-1.),Level=(Up+.02*cos(Tau*.5*(T-.5)))/.12;
                const double Full=FMath::Sqrt(FMath::Max(0.,1.-Aside*Aside-Level*Level));
                return Eye+(Across*(.21*Aside)+Rise*(.12*Level)+Ahead*(.13*Full+Proud))*S;
            };
            TArray<V> Slit,Fold,Outs;
            const int Lash=Fine?14:8;
            for(int J=0;J<=Lash;++J)
            {
                Slit.Add(Lid(double(J)/Lash,-.045,.004));
                Fold.Add(Lid(double(J)/Lash,.012,.014));
                Outs.Add(Ahead);
            }
            Bead(Slit,Outs,.036*S,.016*S,SpiritWork,.2,1.,false,2);
            Bead(Fold,Outs,.034*S,.04*S,JadeWork,.06,0.,false,4);
            const int Fair=Fine?4:2;
            Draw({V(.2*Hand,.2,.01),V(.27*Hand,.33,.02),V(.44*Hand,.4,.03),V(.62*Hand,.34,.02),V(.74*Hand,.2,.01)},Fine?16:9,.03,.035,JadeWork,.05,0.,false,Fair);
            Draw({V(.24*Hand,.17,.01),V(.44*Hand,.12,.03),V(.66*Hand,.17,.01)},Fine?10:6,.024,.026,JadeWork,.02,0.,false,Fair);
            // A brow that runs out into a curl at the temple.
            Draw({V(.07*Hand,.31,.02),V(.1*Hand,.43,.03),V(.22*Hand,.54,.03),V(.4*Hand,.6,.03),V(.6*Hand,.585,.03),V(.78*Hand,.5,.02),
                V(.88*Hand,.37,.02),V(.84*Hand,.26,.02),V(.75*Hand,.28,.02),V(.76*Hand,.36,.02)},Fine?30:16,.055,.075,JadeWork,.1,0.,true,Fine?6:4);
            // Paint marks on whichever cheek is still whole.
            if(!Fine || (Hand<0. && Mien.Spall>0.))continue;
            TArray<V> Coil;
            for(int J=0;J<=12;++J)
            {
                const double T=J/12.,A=Tau*1.35*T;
                Coil.Add(V(Hand*(.69+(.21-.17*T)*cos(A)),-.2+(.21-.17*T)*sin(A),.004));
            }
            Draw(Coil,26,.024,.02,RoseWork,.12,1.,false,2);
            Draw({V(.12*Hand,-.84,.004),V(.13*Hand,-.96,.004),V(.1*Hand,-1.1,.004)},6,.022,.018,RoseWork,.12,1.,false,2);
        }
        {
            TArray<V> Line,Outs;
            Trace({V(-.52,-.56,0.),V(-.3,-.59,0.),V(0.,-.575,0.),V(.3,-.59,0.),V(.52,-.56,0.)},Fine?16:8,Line,Outs);
            Rift(Line,Outs,.02*S,JadeWork);
        }
        // Long ears, with a flower spool in each lobe.
        for(double Hand:{-1.,1.})
        {
            const V Aside=(Side*Hand+Fore*.2).GetSafeNormal(),Lobe=Set(V(.08,1.*Hand,-.4));
            Boss(Set(V(-.02,.94*Hand,-.04)),Aside,Rise,.17*S,.42*S,.17*S,JadeWork,0.,0.,Fine?16:12,3);
            Boss(Lobe,Aside,Rise,.27*S,.27*S,.12*S,RoseWork,0.,.8,Fine?22:14,3);
            Boss(Lobe+Aside*(.1*S),Aside,Rise,.13*S,.13*S,.09*S,GoldWork,.1,1.,Fine?14:10,3);
            Block(Lobe-Rise*(.44*S)+Aside*(.03*S),V(.09,.07,.18)*S,Look,JadeWork,Key+int(Hand),.03*S,.05);
        }
        if(Mien.Slip>0.)
        {
            // The dark line of the split itself, from the band to the jaw.
            const V Run(-sin(Mien.Slant),cos(Mien.Slant),0.),Seat(Mien.Off*cos(Mien.Slant),Mien.Off*sin(Mien.Slant),0.);
            TArray<V> Marks;
            for(int J=0;J<=9;++J)
            {
                V Mark=Seat+Run*FMath::Lerp(-1.1,.95,J/9.);
                Mark.X+=J%2?.022:-.022;
                Mark.Z=.012;
                Marks.Add(Mark);
            }
            TArray<V> Line,Outs;
            Trace(Marks,30,Line,Outs);
            Rift(Line,Outs,.026*S,JadeWork);
        }
    }

    // A small petal of carved stone: a raised rim, a painted dish and a rib down the middle.
    void Petal(V Root,V Way,V Out,double Long,double Broad,double Thick,double Bow,const FStuff& Stuff,int Rows=6)
    {
        if(!Ornate)return;
        const V Side=(Out^Way).GetSafeNormal();
        static constexpr double Lateral[]={1.,.5,0.,-.5,-1.,-.5,0.,.5},Height[]={.35,.08,.95,.08,.35,-.55,-.7,-.55};
        Weave(Rows,8,ShutTip,.62,Stuff,[&](int R,int K)
        {
            const double T=Hasten(double(R)/Rows),Taper=pow(FMath::Max(0.,sin(UE_DOUBLE_PI*(.16+.84*T))),.62)*(1.-.3*Soft(.72,1.,T));
            const V P=Root+Way*(Long*T)+Out*(Bow*Long*T*T)+(Side*(Lateral[K]*Broad)+Out*(Height[K]*Thick*(1.-.35*T)))*(R==Rows?0.:Taper);
            const bool Dish=K==1 || K==3;
            return FKnot{P,(Dish?-.07+.1*T:K==2?.1:K>4?-.14:.06)-.16*(1.-Soft(0.,.35,T)),Dish?.95*(1.-.4*Soft(.5,1.,T)):.12,0.};
        });
    }
    // The same at the size of a boat, for whatever can be seen from close by. A rolled rim
    // keeps its keen edge round the whole outline. Veins leave the rib and climb toward the
    // rim, because every row of the mesh is swept forward and every other one is raised. Keep
    // is how much of the petal is left. Anything under one ends in a fresh, ragged break. The
    // dish of one that is Trodden is filled to within a finger of its rim, where feet are.
    void Lotus(V Root,V Way,V Out,double Long,double Broad,double Thick,double Bow,double Keep,const FStuff& Stuff,int Key,int Rows=12,bool Trodden=false)
    {
        if(!Ornate)return;
        const V Side=(Out^Way).GetSafeNormal();
        const bool Whole=Keep>=1.;
        // Eleven places across the front, from one edge to the other, and five back underneath.
        static constexpr double Lateral[]={1.,.93,.8,.48,.15,0.,-.15,-.48,-.8,-.93,-1.,-.78,-.36,0.,.36,.78};
        static constexpr double Height[]={.16,.52,.3,.04,.26,.74,.26,.04,.3,.52,.16,-.4,-.64,-.78,-.64,-.4};
        static constexpr double Shades[]={.02,.12,-.1,-.03,-.11,.15,-.11,-.03,-.1,.12,.02,-.12,-.15,-.16,-.15,-.12};
        static constexpr double Paints[]={.05,.06,.5,.96,.84,.16,.84,.96,.5,.06,.05,.12,.12,.12,.12,.12};
        // How far a break rises at each of those places, as a share of Long. Places that lie close
        // together rise together, so it goes in a few broad bites. If every place had only its own
        // luck, the brim would stand up like the teeth of a saw.
        double Own[16]={},Bites[16]={};
        for(int K=0;K<16 && !Whole;++K)Own[K]=Chance(Key+K,-.045,.045);
        for(int K=0;K<16 && !Whole;++K)
        {
            double Sum=0.,Share=0.;
            for(int J=0;J<16;++J)
            {
                const double Near=Bump(Lateral[K]-Lateral[J],.22);
                Sum+=Near*Own[J];
                Share+=Near;
            }
            Bites[K]=FMath::Clamp(Sum/Share+.3*Own[K],-.045,.045);
        }
        auto Skin=[&](int R,int K)
        {
            const double U=double(R)/Rows,Brink=1.-1./Rows,Aside=FMath::Abs(Lateral[K]);
            const double Along0=Whole?Hasten(U):Keep*FMath::Min(1.,U/Brink),T=Along0+(Whole?.42*Aside*Along0*(1.-Along0):0.);
            const double Taper=pow(FMath::Max(0.,sin(UE_DOUBLE_PI*(.16+.84*T))),.62)*(1.-.34*Soft(.7,1.,T));
            const bool Front=K<11,Dish=Front && Aside>.1 && Aside<.9,Tip=R==Rows,Broken=!Whole && R>=Rows-1;
            // A bite out of the rim here and there.
            const bool Chipped=Front && Aside>.9 && !Tip && Chance(Key*7+R*31+(K<5?1:2))<.2;
            const double Jag=Broken?Long*Bites[K]:0.;
            double Rise=Height[K]+(Dish?R%2?.09:-.07:0.);
            if(Trodden && Front)Rise=Aside>.99?.5:.86+.08*Height[K];
            const double Deep=Thick*(Trodden?FMath::Min(1.,4.*Taper):(1.-.35*T)*FMath::Min(1.,1.5*Taper));
            const V Middle=Root+Way*(Long*T+Jag)+Out*(Bow*Long*T*T);
            const V P=Tip?Middle:Middle+Side*(Lateral[K]*Broad*Taper*(Chipped?.955:1.))+Out*(Rise*Deep);
            const double Patch=Soft(-.8,.05,Mottle(P,.6*Broad+60.))*(1.-.45*Soft(.5,1.,T));
            return FKnot{P,Shades[K]+(Dish?R%2?.04:-.05:0.)+(Broken?.14:0.)+(Chipped?.1:0.)-.17*(1.-Soft(0.,.3,T))+.05*Soft(.7,1.,T),
                Broken || Chipped?0.:Paints[K]*Patch,Broken || Chipped?1.:0.};
        };
        if(Whole)
        {
            Weave(Rows,16,ShutTip,.62,Stuff,Skin);
            return;
        }
        Weave(Rows-1,16,0,.62,Stuff,Skin);
        // The dish is hollow, so a fan from the middle of the break would fold over itself. The
        // break is laid across instead, from the brim in front to the one behind, with five low
        // places between them. All of it is one pale, uneven face, and only the brim is keen.
        static constexpr int Pairs[][2]={{2,15},{3,14},{5,13},{7,12},{8,11}};
        static constexpr int Facets[][3]={{0,1,16},{1,2,16},{2,3,16},{3,17,16},{3,4,17},{4,18,17},{4,5,18},{5,6,18},{6,19,18},{6,7,19},{7,20,19},{7,8,20},
            {8,9,20},{9,10,20},{10,11,20},{11,12,19},{11,19,20},{12,13,18},{12,18,19},{13,14,17},{13,17,18},{14,15,16},{14,16,17},{15,0,16}};
        FCast Break;
        for(int K=0;K<16;++K)Break.Knots.Add(FKnot{Skin(Rows-1,K).P,.15,0.,1.});
        for(int J=0;J<5;++J)
        {
            const V Half=(Break.Knots[Pairs[J][0]].P+Break.Knots[Pairs[J][1]].P)*.5;
            Break.Knots.Add(FKnot{Half-Way*(Thick*(.3+4.*Bites[3*J])),.02+1.5*Bites[3*J],0.,1.});
        }
        for(const int (&Facet)[3]:Facets)Break.Tri(Facet[0],Facet[1],Facet[2]);
        Lay(Break,-1.,Stuff);
    }
    // A feather of carved stone. A round shaft runs up its middle. The barbs are cut slantwise
    // on both sides of it, so every other row of the mesh is a groove that nicks the edge too.
    void Plume(V Root,V Way,V Out,double Long,double Broad,double Thick,double Bow,const FStuff& Stuff,int Barbs=7)
    {
        if(!Ornate)return;
        const V Side=(Out^Way).GetSafeNormal();
        static constexpr double Lateral[]={1.,.55,.13,0.,-.13,-.55,-1.,-.5,0.,.5},Height[]={.12,.5,.36,1.,.36,.5,.12,-.42,-.58,-.42};
        const int Rows=2*Barbs;
        Weave(Rows,10,ShutTip,.6,Stuff,[&](int R,int K)
        {
            const double Aside=FMath::Abs(Lateral[K]),U=Hasten(double(R)/Rows,1.2),T=U+.55*Aside*U*(1.-U);
            const double Taper=pow(FMath::Max(0.,sin(UE_DOUBLE_PI*(.1+.9*pow(T,1.12)))),.55);
            const bool Front=K<7,Shaft=Aside<.1,Groove=R%2==1 && Front && !Shaft;
            const V Middle=Root+Way*(Long*T)+Out*(Bow*Long*T*T);
            const V P=R==Rows?Middle:Middle+Side*(Lateral[K]*Broad*Taper*(Groove && Aside>.9?.88:1.))
                +Out*((Height[K]-(Groove?.34:0.))*Thick*(1.-.4*T)*FMath::Min(1.,1.6*Taper));
            const double Paint=!Front || Shaft?.1:(.4+.55*Soft(.15,.5,T))*Soft(-.9,.0,Mottle(P,Broad+40.));
            return FKnot{P,(!Front?-.14:Shaft?.15:Groove?-.17:Aside>.9?.1:.05)-.16*(1.-Soft(0.,.25,T)),Paint,0.};
        });
    }
    // The stepped band above a face, and a stone flower on its brow.
    void Diadem(V At,Q Look,double S,int Key,bool Rich)
    {
        if(!Ornate)return;
        auto Set=[&](V P){return At+Look.RotateVector(P*S);};
        const int Lower=Rich?9:5,Upper=Rich?7:3;
        for(int K=0;K<Lower;++K)
        {
            const double A=Tau*.62*((K+.5)/Lower-.5);
            Block(Set(Ray(A)*V(.92,.95,0.)+Lift(.98)),V(.13,.26*Tau/Lower,.15)*S,Look*Spin(A),K%2?RoseWork:JadeWork,Key+K,.045*S,K%2?0.:.03,K%2?.8:0.);
            if(Rich && K!=Lower/2)Boss(Set(Ray(A)*V(1.05,1.08,0.)+Lift(.98)),Look.RotateVector(Ray(A)),Look.GetAxisZ(),.08*S,.08*S,.06*S,GoldWork,.1,1.,10,2);
        }
        for(int K=0;K<Upper;++K)
        {
            const double A=Tau*.56*((K+.5)/Upper-.5);
            Block(Set(Ray(A)*V(.78,.82,0.)+Lift(1.24)),V(.14,.207*Tau/Upper,.12)*S,Look*Spin(A),JadeWork,Key+20+K,.04*S,-.02);
        }
        const V Fore=Look.GetAxisX(),Rise=Look.GetAxisZ(),Heart=Set(V(1.07,0.,1.12));
        const int Petals=Rich?8:5;
        for(int K=0;K<Petals;++K)
        {
            const double A=Tau*K/Petals;
            const V Way=Look.GetAxisY()*sin(A)+Rise*cos(A);
            Petal(Heart+Way*(.07*S),(Way+Fore*.16).GetSafeNormal(),Fore,.36*S,.13*S,.05*S,.25,RoseWork,Rich?6:5);
        }
        Boss(Heart,Fore,Rise,.13*S,.13*S,.13*S,SpiritWork,.12,1.,Rich?20:14,4);
    }
    // Pleated cloth of stone behind a head, and the crown of the skull that it hangs from. A
    // pleat takes four columns, so its ridge and its hollow are both round.
    void Headcloth(V At,Q Look,double S,int Rows,int Pleats)
    {
        const int Cols=4*Pleats;
        Weave(Rows,Cols,Unrolled,.5,RoseWork,[&](int R,int K)
        {
            const double Z=FMath::Lerp(-1.3,1.04,double(R)/Rows),A=Tau*FMath::Lerp(.262,.738,double(K)/Cols),Pleat=cos(UE_DOUBLE_HALF_PI*K);
            const double Flare=.2*Soft(.1,1.3,-Z)*FMath::Abs(sin(A))-.14*Soft(.45,1.1,Z);
            const V P=Rim(A,.98,1.06,2.6)*(1.+Flare+.035*Pleat);
            return FKnot{At+Look.RotateVector((P+Lift(Z))*S),.11*Pleat-.05,(K+2)/4%2?.85:0.,0.};
        });
        static constexpr double Reach[]={.9,.88,.72,.42,0.},Height[]={.86,1.12,1.34,1.46,1.5};
        Weave(4,20,ShutTip,.5,JadeWork,[&](int R,int K)
        {
            return FKnot{At+Look.RotateVector((Ray(Tau*K/20.)*Reach[R]+Lift(Height[R]))*S),.02};
        });
    }

    // Signs of the forest: a sun in bloom, a moon, an eye, a sprout, a bird and a jaguar.
    void Glyph(const FTablet& Tablet,int Kind,const FStuff& Stuff)
    {
        if(!Ornate)return;
        const double Wide=.05*Tablet.Size,Tall=.055*Tablet.Size;
        auto Dot=[&](double X,double Y,double R)
        {
            const double Broad=R*Tablet.Size;
            Boss(Tablet.At(Flat(X,Y)),Tablet.Out,Tablet.Rise,Broad,Broad,.6*Broad,Stuff,.1,1.);
        };
        auto Line=[&](std::initializer_list<Flat> Marks){Rule(Tablet,Marks,Wide,Tall,Stuff);};
        auto Arcs=[&](TConstArrayView<FArc> Set){Carve(Tablet,Set,Wide,Tall,Stuff);};
        Rule(Tablet,{Flat(-1.,-1.),Flat(1.,-1.),Flat(1.,1.),Flat(-1.,1.),Flat(-1.,-1.)},.6*Wide,.6*Tall,JadeWork,-.04);
        switch(Kind)
        {
        case 0:
        {
            static constexpr FArc Sun[]={{0.,0.,.42,.42,0.,1.},{0.,0.,.3,.05,0.,1.5}};
            Arcs(Sun);
            for(int K=0;K<8;++K)
            {
                const Flat Way(cos(Tau*K/8.),sin(Tau*K/8.));
                Line({Way*.54,Way*(K%2?.72:.88)});
            }
            break;
        }
        case 1:
        {
            static constexpr FArc Moon[]={{-.06,0.,.7,.7,.16,.84},{.16,0.,.56,.56,.2,.8}};
            Arcs(Moon);
            Dot(.34,0.,.16);Dot(.62,.34,.08);Dot(.62,-.34,.08);
            break;
        }
        case 2:
        {
            static constexpr FArc Eye[]={{0.,-.6,.95,.95,.109,.391},{0.,.6,.95,.95,.609,.891},{0.,0.,.23,.23,0.,1.}};
            Arcs(Eye);
            Dot(0.,0.,.11);
            for(int K=-1;K<2;++K)Line({Flat(.32*K,.56-.06*K*K),Flat(.42*K,.86-.08*K*K)});
            Line({Flat(.1,-.46),Flat(.02,-.66),Flat(.1,-.88)});
            break;
        }
        case 3:
        {
            static constexpr FArc Sprout[]={{.3,.22,.3,.05,.5,-.8},{-.3,.22,.3,.05,0.,1.3},{.25,-.38,.25,.05,.5,-.6},{-.25,-.38,.25,.05,0.,1.1}};
            Arcs(Sprout);
            Line({Flat(0.,-.88),Flat(0.,-.3),Flat(0.,.26)});
            Dot(0.,.68,.14);
            break;
        }
        case 4:
        {
            static constexpr FArc Bird[]={{-.3,.42,.22,.22,0.,1.},{.05,-.12,.55,.12,.3,1.45}};
            Arcs(Bird);
            Dot(-.32,.44,.07);
            Line({Flat(-.5,.5),Flat(-.82,.3),Flat(-.48,.28)});
            Line({Flat(.36,-.5),Flat(.62,-.58),Flat(.86,-.8)});
            Line({Flat(.16,-.66),Flat(.36,-.74),Flat(.54,-.9)});
            break;
        }
        default:
            for(double Hand:{-1.,1.})
            {
                const FArc Half[]={{.4*Hand,.2,.22,.22,0.,1.},{.52*Hand,.68,.2,.2,-.05,.55},{.2*Hand,-.36,.2,.2,.5,1.}};
                Arcs(Half);
                Dot(.4*Hand,.2,.09);
                Line({Flat(.5*Hand,-.24),Flat(.88*Hand,-.12)});
                Line({Flat(.5*Hand,-.44),Flat(.88*Hand,-.5)});
            }
            Line({Flat(-.17,-.08),Flat(0.,-.27),Flat(.17,-.08)});
        }
    }

    // An arm of carved stone, and how far its skin reaches round the middle. Rings that are
    // worn on it ask the same question. The shoulder closes over a Cap at the root of an arm
    // that has one, and an arm with a Wrist draws in a little at the end.
    struct FBrawn
    {
        double Thick,Thin,Cap;
        bool Wrist;
        int Key;

        double At(double U,double W) const
        {
            const double Worn=.022*Mottle(V(15.*U+Key,3.*cos(Tau*W),3.*sin(Tau*W)),1.);
            double Full=FMath::Lerp(Thick,Thin,U)*Rim(Tau*W,1.,1.,2.7).Size()*(1.+.035*sin(13.*U+Key)+.03*cos(3.*Tau*W+9.*U)+Worn);
            if(Cap>0.)Full*=FMath::Sqrt(1.-FMath::Square(FMath::Max(0.,1.-U/Cap)));
            if(Wrist)Full*=1.-.16*Soft(.93,1.,U);
            return Full;
        }
    };
    // It was built from drums, and a groove runs round it at every one of the Joints. An end
    // that has snapped off is a pale, uneven face: a torn brim, a step inside it and a heart.
    void Sleeve(const TArray<V>& Path,const FBrawn& Arm,int Rows,int Snapped,std::initializer_list<double> Joints={})
    {
        if(!Ornate)return;
        constexpr int Cols=44;
        constexpr double Bite=125.,Lip=.009;
        const bool Stump=(Snapped&ShutFoot)!=0,Torn=(Snapped&ShutTip)!=0;
        const double First=Stump?.07:0.,End=Torn?.93:1.;
        auto Beside=[&](double U,double Gap)
        {
            for(double Joint:Joints)if(FMath::Abs(U-Joint)<Gap)return true;
            return false;
        };
        TArray<double> Marks;
        if(Stump){Marks.Add(0.);Marks.Add(.5*First);}
        for(int R=0;R<=Rows;++R)
        {
            const double U=FMath::Lerp(First,End,double(R)/Rows);
            if(!Beside(U,2.5*Lip))Marks.Add(U);
        }
        if(Torn){Marks.Add(.5*(1.+End));Marks.Add(1.);}
        for(double Joint:Joints)for(double Off:{-Lip,0.,Lip})Marks.Add(Joint+Off);
        Marks.Sort();
        Limb(Path,V::UpVector,Marks,Cols,Snapped|ShutFoot,.45,JadeWork,[&](double U,double W)
        {
            const double Full=Arm.At(U,W);
            const bool High=Torn && U>End-.001,Low=Stump && U<First+.001;
            if(High || Low)
            {
                // A broken drum has broad, related facets. Carry each
                // fracture through several columns, with smaller chips at the lip.
                const int Place=Arm.Key+FMath::RoundToInt32(W*Cols);
                const double A=Tau*W,Strata=.45*cos(4.*A+Arm.Key)+.24*sin(9.*A)+.31*Chance(Place,-1.,1.);
                const double In=High?(U-End)/(1.-End):1.-U/First,Way=High?1.:-1.;
                const double Push=In>.9?-.3:In>.4?Strata*.24:.31+.28*Strata;
                return FKnot{V(In>.4?.58*Full:Full,Way*Bite*Push,0.),In>.4?.025+.12*Strata:.14+.06*Strata,0.,1.};
            }
            const bool Groove=Beside(U,.4*Lip);
            return FKnot{V(Full-(Groove?13.:0.),0.,0.),(Groove?-.34:Beside(U,1.2*Lip)?.07:0.)+.03*sin(17.*U+4.*Tau*W)};
        });
    }
    // The girth of a finger as a share of its thickness in X, and its shade in Y. W is a
    // quarter on the back of it. Each joint swells under two folds of skin and has a deep
    // crease on the side of the palm, with soft pads between the creases.
    static V Phalanx(double U,double W,bool Whole=true)
    {
        const double Up=sin(Tau*W),Back=pow(FMath::Max(0.,Up),1.5),Palm=pow(FMath::Max(0.,-Up),1.5);
        double Share=1.+.03*cos(2.*Tau*W),Tone=0.;
        if(!Whole)return V(Share+.09*Bump(U-.8,.22),0.,0.);
        for(double Joint:{.36,.7})
        {
            const double Off=U-Joint,Fold=Bump(FMath::Abs(Off)-.02,.009);
            Share+=.085*Bump(Off,.09)-.04*Back*Fold-.085*Palm*Bump(Off,.024);
            Tone-=.2*Back*Fold+.24*Palm*Bump(Off,.028);
        }
        Share+=.06*Palm*(Bump(U-.18,.1)+Bump(U-.53,.09)+Bump(U-.87,.08));
        if(U>.9)Share*=FMath::Sqrt(FMath::Max(0.,1.-FMath::Square((U-.9)/.1)));
        return V(Share,Tone,0.);
    }
    // One finger. Its nail looks toward Back. A finger that is Gone ends in a break, and a
    // Loose one starts with a break because the rest of the hand is somewhere else. Close is
    // for one that people walk right up to.
    void Digit(const TArray<V>& Path,V Back,double Thick,double Thin,bool Gone,bool Close=false,bool Loose=false)
    {
        if(!Ornate)return;
        static constexpr double Finest[]={0.,.1,.2,.28,.32,.34,.36,.38,.4,.46,.54,.62,.66,.68,.7,.72,.74,.8,.86,.9,.935,.965,.988,1.};
        static constexpr double Plain[]={0.,.13,.25,.34,.36,.38,.5,.6,.68,.7,.72,.82,.9,.95,.985,1.},Short[]={0.,.2,.4,.6,.78,.9,.95,1.};
        const int Cols=Close?14:10;
        TArray<double> Marks;
        if(Gone)Marks.Append(Short,int(UE_ARRAY_COUNT(Short)));
        else if(Close)Marks.Append(Finest,int(UE_ARRAY_COUNT(Finest)));
        else Marks.Append(Plain,int(UE_ARRAY_COUNT(Plain)));
        if(Loose){Marks.Insert(.03,1);Marks.Insert(.06,2);}
        Limb(Path,Back,Marks,Cols,ShutTip|(Loose?ShutFoot:0),.4,JadeWork,[&](double U,double W)
        {
            const double Full=FMath::Lerp(Thick,Thin,U);
            const V Shape=Phalanx(U,W,!Gone);
            const bool High=Gone && U>.899,Low=Loose && U<.061;
            if(High || Low)
            {
                const int Place=int(Thick)+13*FMath::RoundToInt32(W*Cols);
                const double In=High?(U-.9)/.1:1.-U/.06,Way=High?1.:-1.;
                const double Push=In>.9?-.35:In>.4?Chance(Place+7,-.2,.3):Chance(Place,.05,.8);
                return FKnot{V(Full*(In>.4?.58:Shape.X),Way*Thin*Push,0.),In>.4?.04+.1*Chance(Place+5):.15,0.,1.};
            }
            return FKnot{V(Full*Shape.X,0.,0.),Shape.Y+.03*Bump(U-.9,.08)};
        });
        if(Gone)return;
        // The nail is a plate that dips under the skin at its root and along both sides, and
        // runs out over the rounding of the tip. It has the axes of the ring behind it.
        static constexpr double Quick[]={.8,.835,.88,.925,.965,.99},Lifts[]={.95,1.03,1.055,1.045,.95,.76},Dyes[]={.3,.65,1.,1.,1.,.8};
        constexpr int Across=6;
        const FPerches Bed=Carry(Path,Back,Marks);
        Weave(int(UE_ARRAY_COUNT(Quick))-1,Across,Unrolled,.4,RoseWork,[&](int R,int K)
        {
            const double U=Quick[R],S=2.*K/Across-1.,W=.25+.125*S;
            int Near=0;
            while(Near+1<Marks.Num() && Marks[Near+1]<=U)++Near;
            const double Reach=FMath::Lerp(Thick,Thin,U)*(Phalanx(.84,W).X*Lifts[R]-.115*S*S);
            return FKnot{Along(Path,U)+Bed[Near].Arm(W)*Reach,.04+(R==5?.1:0.)-.1*FMath::Abs(S),Dyes[R],.7};
        });
    }
    // A hand laid flat on the ground. The thumb is on the left of its reach when Thumb is 1
    // and on the right when it is -1. The finger called Lost has snapped at the joint.
    void Hand(V Wrist,V Knuckle,double Thumb,int Lost)
    {
        const V Run=(Knuckle-Wrist).GetSafeNormal2D(),Side(-Run.Y,Run.X,0.);
        Plank(Wrist,Knuckle,V::UpVector,185.,110.);
        Plank(Knuckle+Lift(15.),Knuckle+Run*290.-Lift(25.),V::UpVector,180.,60.);
        if(!Ornate)return;
        // Four sinews fan out over the back of it, and each ends in a knuckle.
        static constexpr double Marks[]={0.,.08,.16,.24,.32,.4,.47,.54,.6,.66,.71,.76,.8,.836,.87,.9,.93,.956,.975,.99,1.};
        Limb({Wrist-Run*60.,(Wrist+Knuckle)*.5-Lift(20.),Knuckle+Run*45.},V::UpVector,Marks,44,ShutTip,.35,JadeWork,[&](double U,double W)
        {
            const double Flatter=Soft(0.,.55,U),Aside=cos(Tau*W),Back=Soft(.1,.6,sin(Tau*W));
            const V Spot=Rim(Tau*W,FMath::Lerp(198.,190.,Flatter),FMath::Lerp(192.,84.,Flatter),2.6);
            double Sinew=0.;
            for(int K=0;K<4;++K)Sinew=FMath::Max(Sinew,Bump(Aside-(.74-.493*K)*Soft(-.4,.8,U),.13));
            const double Rise=Back*Soft(.2,.75,U)*((Sinew-.4)*.09+.15*Sinew*Bump(U-.86,.1));
            return FKnot{V(Spot.Size()*(1.+Rise)*(U>.95?.9:1.),0.,0.),.5*Rise-.08*Back*(1.-Sinew)*Soft(.3,.8,U)};
        });
        static constexpr double Long[]={290.,335.,318.,245.};
        for(int K=0;K<4;++K)
        {
            const V Root=Knuckle+Side*(Thumb*(1.5-K)*94.)-Run*(40.+14.*FMath::Abs(K-1.2))+Lift(12.);
            const V Joint=Root+Run*(.42*Long[K])+Lift(44.),Tip(Root.X+Run.X*1.12*Long[K],Root.Y+Run.Y*1.12*Long[K],20.);
            if(K==Lost){Digit({Root,(Root+Joint)*.5+Lift(16.),Joint},V::UpVector,60.,52.,true,true);continue;}
            const TArray<V> Path{Root,Joint,(Joint+Tip)*.5+Lift(12.),Tip};
            Digit(Path,V::UpVector,60.,44.,false,true);
            if(K==2)
            {
                Torc(Path,V::UpVector,.2,12.,13.,GoldWork,.06,36,[](double W){return 56.8*Phalanx(.2,W).X;});
                const V Ring=Along(Path,.2),Ahead=(Along(Path,.208)-Along(Path,.192)).GetSafeNormal();
                const V Normal=(V::UpVector-Ahead*Ahead.Z).GetSafeNormal();
                Boss(Ring+Normal*51.,Normal,Ahead,22.,21.,17.,GoldWork,.04,1.,22,6);
                Boss(Ring+Normal*60.,Normal,Ahead,14.,13.,16.,JadeWork,.08,1.,20,5);
            }
        }
        const V Base=FMath::Lerp(Wrist,Knuckle,.3)+Side*(Thumb*150.);
        const V Tip=Base+Run*265.+Side*(Thumb*155.);
        Digit({Base,Base+Run*100.+Side*(Thumb*118.)-Lift(12.),V(Tip.X,Tip.Y,24.)},V::UpVector,68.,48.,false,true);
    }
    // Owl or jaguar, nobody remembers. A mask of rings and planes, twice S across.
    void Mask(V At,Q Look,double S)
    {
        if(!Ornate)return;
        const V Fore=Look.GetAxisX(),Rise=Look.GetAxisZ();
        const FTablet Face{At,Fore,Rise,S};
        for(double Hand:{-1.,1.})
        {
            const FArc Rings[]={{.44*Hand,.14,.36,.36,0.,1.}};
            Carve(Face,Rings,.075*S,.11*S,JadeWork);
            const FArc Plumes[]={{.95*Hand,-.12,.42,.42,Hand>0.?.5:0.,Hand>0.?.78:-.28},{.95*Hand,-.12,.68,.68,Hand>0.?.54:-.04,Hand>0.?.76:-.26}};
            Carve(Face,Plumes,.055*S,.07*S,RoseWork);
            Boss(Face.At(Flat(.44*Hand,.14)),Fore,Rise,.2*S,.2*S,.17*S,SpiritWork,.1,1.,18,4);
            // A brow like a wing. It starts heavy over the beak, sweeps up and out along one
            // curve and is drawn to a point at the corner of the face. A thinner feather
            // follows it underneath.
            const V Sweep[]={V(.05*Hand,.33,0.),V(.2*Hand,.52,.01),V(.46*Hand,.67,.01),V(.74*Hand,.77,.01),V(1.02*Hand,.88,.02)};
            for(int Feather=0;Feather<2;++Feather)
            {
                constexpr int Steps=12;
                TArray<V> Line,Outs;
                TArray<double> Girths;
                for(int J=0;J<=Steps;++J)
                {
                    const double T=double(J)/Steps;
                    const V Mark=Along(Sweep,Feather?.26+.68*T:T);
                    Line.Add(Face.At(Flat(Mark.X,Mark.Y-(Feather?.105-.03*T:0.)),(Mark.Z-(Feather?.02:0.))*S));
                    Outs.Add((Fore+Rise*.22).GetSafeNormal());
                    Girths.Add(1.3*pow(sin(UE_DOUBLE_PI*(.17+.79*pow(T,.85))),.9));
                }
                Bead(Line,Outs,(Feather?.07:.125)*S,(Feather?.13:.23)*S,GoldWork,Feather?-.04:.06,1.,false,Feather?2:4,Girths);
            }
        }
        // The beak hooks over from between the eyes. A keel runs down the front of it, and the
        // gape is a dark line along both sides.
        static constexpr double Marks[]={0.,.08,.2,.34,.48,.62,.75,.86,.95,1.};
        const TArray<V> Hook{At+Rise*(.2*S)-Fore*(.06*S),At+Rise*(.02*S)+Fore*(.2*S),At-Rise*(.3*S)+Fore*(.31*S),At-Rise*(.68*S)+Fore*(.2*S)};
        Limb(Hook,Fore,Marks,12,ShutFoot|ShutTip,.5,GoldWork,[&](double U,double W)
        {
            const double Up=sin(Tau*W),Keel=pow(FMath::Max(0.,Up),4.),Gape=Bump(Up+.1,.2)*Soft(.15,.4,U);
            const double Full=.235*S*FMath::Sqrt(FMath::Min(1.,.25+3.*U))*pow(FMath::Max(0.,1.-pow(U,2.4)),.75);
            return FKnot{V(Full*(1.+.2*Keel-.07*Gape),0.,0.),.12*Keel-.3*Gape+.1*U-.14*(1.-Soft(0.,.2,U)),.92-.3*Gape,.8};
        });
        const V Smile[]={V(-.5,-.76,0.),V(-.24,-.86,0.),V(0.,-.89,0.),V(.24,-.86,0.),V(.5,-.76,0.)};
        TArray<V> Lip,Ahead;
        for(int J=0;J<=10;++J)
        {
            const V Mark=Along(Smile,J/10.);
            Lip.Add(Face.At(Flat(Mark.X,Mark.Y)));
            Ahead.Add(Fore);
        }
        Bead(Lip,Ahead,.06*S,.05*S,JadeWork,-.2,1.);
    }
    // A lesser guardian on its own footing: folded wings, a mask and three stone feathers.
    // A broken one has dropped its head beside it.
    void Sentinel(V Foot,double Yaw,bool Whole,int Key)
    {
        const Q Turned=Pose(Yaw,Whole?-.03:.04,Whole?.025:-.05);
        auto Set=[&](V P){return Foot+Turned.RotateVector(P);};
        const V Dropped=Foot+Spin(Yaw).RotateVector(V(250.,-150.,86.));
        const Q Lying=Pose(Yaw+.5,-.75,.35);
        Mass(Set(V(0.,0.,Whole?430.:180.)),V(140.,152.,Whole?450.:200.),Turned);
        if(!Whole)Plank(Dropped-Lying.GetAxisZ()*115.,Dropped+Lying.GetAxisZ()*115.,Lying.GetAxisX(),140.,120.);
        if(!Ornate)return;
        Block(Set(V(0.,0.,40.)),V(172.,184.,66.),Turned,JadeWork,Key,12.);
        FHewn Trunk(Set(V(0.,0.,330.)),V(118.,136.,245.),Turned,false);
        Trunk.Chip(V(1.,0.,.1),0.).Chip(V(-1.,0.,.1),0.).Chip(V(0.,1.,.1),0.).Chip(V(0.,-1.,.1),0.).Chip(V(0.,0.,1.),0.).Chip(V(0.,0.,-1.),0.);
        if(!Whole)Trunk.Split(Turned.RotateVector(V(.35,.3,1.)),Set(V(0.,0.,370.)));
        Hew(Trunk,JadeWork,Key+1,12.);
        const V Slope=Turned.RotateVector(V(1.,0.,.1).GetSafeNormal()),Rise=Turned.RotateVector(V(-.1,0.,1.).GetSafeNormal());
        const FTablet Breast{Set(V(142.,0.,330.)),Slope,Rise,135.};
        // The broken one has nothing left above the middle of its breast to carve on.
        const double Pinion=Whole?.95:-.38;
        for(double Hand:{-1.,1.})
        {
            const double From=Hand>0.?.5:0.,To=Hand>0.?.75:-.25;
            const FArc Wing[]={{.95*Hand,Pinion,.34,.34,From,To},{.95*Hand,Pinion,.63,.63,From,To},{.95*Hand,Pinion,.92,.92,From,To}};
            Carve(Breast,Wing,8.,9.,RoseWork);
        }
        Crack(Breast.At(Flat(-.5,Whole?.9:-.12)),Breast.At(Flat(.2,-1.2)),Slope,6.,JadeWork,Key);
        const V Skull=Whole?Set(V(4.,0.,692.)):Dropped;
        const Q Gaze=Whole?Turned:Lying;
        Block(Skull,V(146.,160.,124.),Gaze,JadeWork,Key+2,14.);
        Mask(Skull+Gaze.GetAxisX()*146.,Gaze,142.);
        for(int K=-1;K<2;++K)
        {
            if(!Whole && K<1)continue;
            const V Way=Gaze.RotateVector(V(-.14,sin(.46*K),cos(.46*K))).GetSafeNormal(),Out=Gaze.GetAxisX();
            Plume(Skull+Gaze.RotateVector(V(-30.,88.*K,96.)),Way,(Out-Way*(Out|Way)).GetSafeNormal(),K?270.:345.,K?72.:86.,24.,.08,K?JadeWork:RoseWork,K?6:7);
        }
    }
    // A column that somebody set up, so it comes down again. Its drums never sit quite true.
    void Pillar(V Foot,double High,bool Whole,int Key)
    {
        const int Id=Kit.Panel(Part::Masonry);
        const Q Turned=Spin(Tau*Chance(Key));
        Kit.Block(Id,Foot+Lift(.5*High-8.),V(55.,55.,.5*High+8.),Turned);
        if(Whole)Kit.Block(Id,Foot+Lift(High+44.),V(86.,86.,48.),Turned);
        if(!Ornate)return;
        Easel=Id;
        const int Drums=FMath::Max(2,FMath::RoundToInt32(High/125.)),Brim=3*Drums-2,Rows=Brim+(Whole?0:1);
        Block(Foot+Lift(10.),V(84.,84.,26.),Turned,JadeWork,Key,8.);
        // Eight keen edges climb it, with a broad round hollow between every two.
        constexpr int Cols=24;
        Weave(Rows,Cols,Whole?0:ShutTip,.72,JadeWork,[&](int R,int K)
        {
            const int Drum=R/3;
            const V Slid(Chance(Key+Drum*7,-5.,5.),Chance(Key+Drum*11,-5.,5.),0.);
            if(R>Brim)return FKnot{Foot+Slid+Lift(High-24.),.1,0.,1.};
            const double Low=32.+(High-32.)*Drum/Drums,Top=32.+(High-32.)*(Drum+1)/Drums;
            const bool Raw=!Whole && R==Brim,Groove=R%3==2,Arris=K%3==0;
            const double Z=(R%3==0?Low+3.:Groove?Top:Top-3.)+(Raw?Chance(Key+K,-34.,14.):0.);
            const double Full=(56.-5.*Z/High)*(Groove?.86:Arris?1.045:.945);
            return FKnot{Foot+Slid*(Groove?0.:1.)+Ray(Tau*K/Cols+.12*Drum)*Full+Lift(Z),Groove?-.36:Arris?.08:-.08,0.,Raw?1.:0.};
        });
        if(Whole)
        {
            // Eight petals open under the slab.
            Weave(5,Cols,0,.6,RoseWork,[&](int R,int K)
            {
                const double U=R/5.;
                const bool Cleft=K%3==0;
                return FKnot{Foot+Ray(Tau*K/Cols)*(FMath::Lerp(50.,94.,pow(U,1.6))*(Cleft?1.-.13*U:1.04))+Lift(High-6.+62.*U),
                    Cleft?-.2:.1*U-.03,Cleft?.2:.95-.4*U};
            });
            Block(Foot+Lift(High+74.),V(92.,92.,18.),Turned,JadeWork,Key+1,7.);
        }
        TArray<V> Climb;
        const double Phase=Tau*Chance(Key+3);
        for(int J=0;J<=6;++J)Climb.Add(Foot+Ray(Phase+1.05*J)*(60.-1.1*J)+Lift(J?.86*High*J/6.:-12.));
        Bough(Climb,8.,3.,FigWood,Key+5,18,6);
        for(int J=1;J<=9;++J)
        {
            const V Spot=Along(Climb,J/9.5),Away=(Spot-Foot).GetSafeNormal2D();
            const double Size=Chance(Key+J+30,22.,38.);
            Leaf(Mesh(),Spot,Spot+Away*(.7*Size)+Lift((J%2?.5:-.7)*Size),Away,.4*Size,Ink(VineGreen.At(.74),.7f),Ink(VineGreen.At(.42),.74f));
        }
        Easel=Rock;
    }
    // A length of old wall along its own X in uneven courses, all of it one panel. A ragged
    // one has lost a little of its top course.
    int Wall(V Middle,V Half,double Yaw,int Courses,int Bays,bool Ragged,int Key)
    {
        const int Id=Kit.Panel(Part::Masonry);
        const Q Turned=Spin(Yaw);
        Kit.Block(Id,Middle,Half,Turned);
        if(!Ornate)return Id;
        Easel=Id;
        const double Tall=Half.Z/Courses,Bay=2.*Half.X/Bays;
        for(int R=0;R<Courses;++R)
        for(int K=0;K<Bays;++K)
        {
            // Joints lean one way in one course and the other way in the next.
            const double Lap=(R%2?.24:-.24)*Bay,From=-Half.X+K*Bay+(K?Lap:0.),To=-Half.X+(K+1)*Bay+(K+1<Bays?Lap:0.);
            const double Cut=Ragged && R+1==Courses && Chance(Key+K*5)<.5?.74:1.;
            const V Spot(.5*(From+To),Chance(Key+R*9+K,-2.,2.),-Half.Z+Tall*(2.*R+Cut));
            Block(Middle+Turned.RotateVector(Spot),V(.5*(To-From)-1.,Half.Y*Chance(Key+R*7+K,.97,1.06),Tall*Cut-.6),Turned,
                  JadeWork,Key+R*13+K,7.,Chance(Key+R*17+K,-.06,.05));
        }
        Easel=Rock;
        return Id;
    }

    // Unlike the fallen guardian, the Warden can be seen from directly
    // below the chin. Cut the nose, sockets, lips and chin in one surface.
    // B goes round from the bridge and Z climbs from the middle of the face.
    void Portrait(V At,Q Look,double S)
    {
        const V Fore=Look.GetAxisX(),Rise=Look.GetAxisZ(),Side=Look.GetAxisY();
        auto Set=[&](V P){return At+Look.RotateVector(P*S);};
        auto Smile=[](double A){return -.58+.062*Soft(.1,.52,A)-.009*Bump(A,.085);};
        // The fault passes round the eye, then slips towards the jaw.
        auto Fault=[](double Z)
        {
            return .46-.34*Z+.33*Bump(Z-.26,.24)+.012*sin(34.*Z)+.008*sin(57.*Z);
        };
        auto Skin=[&](double B,double Z)
        {
            const double A=FMath::Abs(B),Angle=B*62.*Deg;
            const double Deep=.88-.1*Soft(.5,1.1,Z)+.05*Bump(Z+.55,.35)-.3*Soft(1.04,1.36,-Z);
            const double Broad=1.-.07*Soft(0.,.9,Z)-.42*Soft(.3,1.36,-Z);
            const V Base=Rim(Angle,Deep,Broad,3.)+Lift(Z);
            const double Socket=Bump(A-.445,.25)*Bump(Z-.28,.175);
            const double Lid=Bump(A-.445,.19)*Bump(Z-.22,.105);
            const double Brow=Bump(Z-.51-.06*cos(5.*(A-.42)),.1)*Soft(.04,.2,A)*(1.-Soft(.68,.95,A));
            const double Cheek=Bump(A-.56,.26)*Bump(Z+.135,.29);
            const double Bridge=Bump(A,.108+.035*Bump(Z+.12,.2))*Bump(Z+.02,.35);
            const double Tip=Bump(A,.145)*Bump(Z+.188,.107),Wing=Bump(A-.174,.081)*Bump(Z+.219,.078);
            const double Nostril=Bump(A-.132,.06)*Bump(Z+.263-.18*(A-.14),.029);
            const double Fold=Bump(A-.27+.88*(Z+.25),.048)*Soft(-.72,-.56,Z)*(1.-Soft(-.33,-.22,Z));
            const double Groove=Bump(A,.049)*Bump(Z+.376,.074);
            const double H=Z-Smile(A),Tuck=1.-Soft(.285,.535,A);
            const double Upper=Bump(H-.069-.023*Bump(A-.107,.065),.059)*Tuck*(1.-.15*Bump(A,.06));
            const double Lower=Bump(H+.084,.074)*(1.-Soft(.21,.515,A));
            const double Line=Bump(H,.02)*(1.-Soft(.42,.54,A)),Corner=Bump(A-.51,.047)*Bump(H,.05);
            const double Chin=Bump(A,.31)*Bump(Z+.972,.164),Dip=Bump(A,.22)*Bump(Z+.802,.052);
            const double Relief=-.132*Socket+.084*Lid+.113*Brow+.087*Cheek+.19*Bridge+.184*Tip+.133*Wing
                -.074*Nostril-.034*Fold-.035*Groove+.127*Upper+.115*Lower-.047*Line-.048*Corner+.13*Chin-.039*Dip;
            const double Light=-.2*Socket+.085*Lid+.08*Brow+.055*Cheek+.064*Bridge+.06*Tip+.04*Wing
                -.34*Nostril-.13*Fold-.09*Groove+.06*(Upper+Lower)-.43*Line-.18*Corner+.026*Chin-.12*Dip;

            const V Spot=Set(Base);
            const double Grain=Mottle(Spot,68.),Tooth=Mottle(Spot,23.);
            const double Seam=B-Fault(Z),Slip=.055*Soft(-.019,.019,Seam);
            const double Split=Bump(Seam,.019+.006*Grain),Lip=Bump(FMath::Abs(Seam)-.033,.017);
            const double Scar=Soft(.4,.85,1.-Flat((B+.77)/.38,(Z+.74)/.43).Size()+.13*Grain+.057*Tooth);
            const double Wear=.016*Mottle(Spot,490.)+.008*Grain+.0025*Tooth;
            const double Depth=Relief*(1.-Scar)-Scar*(.14+.051*Grain+.019*Tooth)-.03*Split-Slip+Wear;
            const V P=Set(Base+Ray(.32*Angle)*Depth-Lift(.4*Slip));
            const double Shade=Light*(1.-Scar)-.4*Split+.1*Lip+Scar*(.04+.14*Tooth)+2.*Wear;
            const double Dye=(Upper+Lower)*(.25+.09*Grain)*(1.-Scar);
            return FKnot{P,Shade,Dye,FMath::Max(.43,Scar)};
        };
        const V Heights[]={Lift(-1.34),Lift(-.88),Lift(-.66),Lift(-.46),Lift(-.22),Lift(.042),Lift(.26),Lift(.55),Lift(.925)};
        Loft(128,128,Unrolled,.16,RoseWork,[&](double U,double W)
        {
            const double X=2.*W-1.;
            return Skin(X*(.98+.77*FMath::Square(X*X)),Along(Heights,U).Z);
        });
        // A cut follows the skin at every sample across its width. Its lips
        // sink into the carving even where it crosses a ledge or the fault.
        auto Cut=[&](const TArray<V>& Marks,int Steps,double Wide,double High,const FStuff& Stuff,double Shade,double Trim)
        {
            const int Across=Wide>.034?10:6;
            Loft(Steps,Across,Unrolled|ShutFoot|ShutTip,.22,Stuff,[&](double U,double W)
            {
                const V Mark=Along(Marks,U),D=Along(Marks,U+.003)-Along(Marks,U-.003);
                const double Taper=pow(FMath::Max(0.,sin(.5*Tau*U)),.48),X=2.*W-1.;
                const V P=Mark+V(D.Y,-D.X,0.).GetSafeNormal()*(X*Wide*Taper*Mark.Z);
                const V Out=Look.RotateVector(Ray(.42*P.X));
                const double Arch=Taper*Mark.Z*sqrt(FMath::Max(0.,1.-X*X));
                return FKnot{Skin(P.X,P.Y).P+Out*(S*((High+.013)*Arch-.013)),Shade-.19*X*X,Trim,.77};
            });
        };
        for(double Hand:{-1.,1.})
        {
            // The lid overlaps a lens of spirit jade, warm white in the
            // centre and green where the lashes cast their shadow.
            auto Lid=[&](double Low,double High,double Proud,const FStuff& Stuff,bool Glass)
            {
                Loft(34,10,Unrolled|ShutFoot|ShutTip,.18,Stuff,[&](double U,double W)
                {
                    const double X=2.*U-1.,Y=2.*W-1.,Taper=sqrt(FMath::Max(0.,1.-X*X));
                    const double Z=.231+.025*X*Hand+.019*(1.-X*X)+Taper*FMath::Lerp(High,Low,W);
                    const double B=.444*Hand+.224*X;
                    const double Dome=Taper*pow(FMath::Max(0.,1.-Y*Y),.61);
                    const V P=Skin(B,Z).P+Look.RotateVector(Ray(.4*B))*(S*(Proud*Dome-.012));
                    const double Tint=Glass?.42*Bump(X+.05*Hand,.3)-.13*Y:.09*Dome-.12*Y;
                    return FKnot{P,Tint-.12*(1.-Taper),Glass?1.:0.,1.};
                });
            };
            Lid(-.059,.035,.065,SpiritWork,true);
            Lid(-.012,.114,.1,JadeWork,false);
            Lid(-.11,-.025,.064,JadeWork,false);
            Cut({V(.21*Hand,.228,.6),V(.262*Hand,.328,.85),V(.445*Hand,.393,1.),V(.606*Hand,.36,.8),V(.728*Hand,.23,.55)},
                32,.028,.033,JadeWork,.06,0.);
            Cut({V(.23*Hand,.173,.5),V(.444*Hand,.117,1.),V(.693*Hand,.178,.72)},28,.023,.021,JadeWork,.015,0.);
            Cut({V(.066*Hand,.325,.52),V(.12*Hand,.478,1.16),V(.285*Hand,.577,1.26),V(.5*Hand,.598,1.),
                V(.69*Hand,.54,.86),V(.851*Hand,.423,.77),V(.869*Hand,.29,.64),V(.804*Hand,.246,.54),
                V(.763*Hand,.303,.58),V(.796*Hand,.365,.37)},62,.056,.071,JadeWork,.095,.05);
            Cut({V(.055*Hand,-.262,.6),V(.121*Hand,-.26,1.),V(.187*Hand,-.239,.8),V(.202*Hand,-.217,.3)},
                20,.018,.005,JadeWork,-.43,0.);
            // Only the unbroken cheek still bears its spiral of vermilion.
            if(Hand<0.)continue;
            TArray<V> Coil;
            for(int K=0;K<=20;++K)
            {
                const double U=K/20.,A=Tau*1.33*U;
                Coil.Add(V(.686+(.217-.175*U)*cos(A),-.188+(.225-.175*U)*sin(A),1.13-.22*U));
            }
            Cut(Coil,70,.024,.016,RoseWork,.1,1.);
            Cut({V(.125,-.836,1.),V(.134,-.942,.9),V(.102,-1.093,.8)},15,.023,.012,RoseWork,.08,.92);
        }
        // Hairline branches off the break and the exposed edge of a flake
        // of the opposite cheek. They end before crossing the mouth.
        Cut({V(Fault(.694),.694,1.),V(.425,.749,1.),V(.47,.729,.93),V(.609,.806,.74),V(.697,.8,.28)},34,.014,.008,JadeWork,-.45,0.);
        Cut({V(Fault(-.424),-.424,1.),V(.686,-.49,1.),V(.747,-.486,.82),V(.808,-.58,.57),V(.914,-.62,.26)},32,.014,.009,JadeWork,-.46,0.);
        Cut({V(-.775,-.626,.82),V(-.701,-.51,1.),V(-.734,-.424,.9),V(-.679,-.354,.63),V(-.682,-.216,.32)},36,.014,.007,JadeWork,-.46,0.);
        for(double Hand:{-1.,1.})
        {
            const V Out=(Side*Hand+Fore*.29).GetSafeNormal(),Ear=Set(V(-.035,.93*Hand,-.04));
            const V Lobe=Set(V(.065,.992*Hand,-.406));
            Boss(Ear,Out,Rise,.193*S,.454*S,.196*S,JadeWork,-.05,0.,32,10);
            // The backs of the spools are visible below the ears.
            Loft(16,40,ShutFoot|ShutTip,.35,RoseWork,[&](double U,double W)
            {
                const V D=(Rise^Out)*cos(Tau*W)+Rise*sin(Tau*W);
                const double A=.5*Tau*U;
                return FKnot{Lobe+(D*(.265*sin(A))-Out*(.128*cos(A)))*S,.16*U-.11,.82};
            });
            Rosette(Lobe+Out*(.058*S),Out,Rise,.232*S,9,Hand*.42);
            const V Pendant=Lobe-Rise*(.208*S)+Out*(.032*S);
            Corolla(Pendant,-Rise,Out,.411*S,.115*S,.063*S,.06,1.,JadeWork,193+int(Hand),14);
        }
    }
    // A single carved lotus petal. The ridge, scooped dishes and their rolled
    // edges are one piece. A bent vein crosses each dish every few rows.
    void Corolla(V Root,V Way,V Out,double Long,double Broad,double Thick,double Bow,double Keep,
                 const FStuff& Stuff,int Key,int Rows)
    {
        if(!Ornate)return;
        const V Side=(Out^Way).GetSafeNormal(),Face=(Way^Side).GetSafeNormal();
        const int Cols=Long>800.?40:Long>440.?28:Long>175.?20:16,Half=Cols/2;
        const bool Whole=Keep>=1.;
        const double Angle=Tau*Chance(Key),Lean=Chance(Key+1,-.074,.074);
        auto Surface=[&](int R,int K)
        {
            if(!R)return FKnot{Root-Way*(.48*Broad),-.26};
            if(R==Rows && Whole)
                return FKnot{Root+Way*Long+Out*(Long*Bow)+Side*(Broad*Lean),.13,.1,.34};
            const double U=(R-1.)/(Rows-1.),A=Tau*K/Cols;
            const double X=cos(A)*(.72+.28*FMath::Square(cos(A))),Y=sin(A),Edge=FMath::Abs(X);
            const double Step=Whole?Hasten(U,1.28):U*Keep;
            const double T=Step+.36*Edge*Step*(Keep-Step);
            const double Fall=Whole?0.:Soft(.48,1.,U);
            const double Jag=Long*Fall*(.021*sin(5.*X+Angle)+.012*sin(11.*X+2.*Angle)+.006*cos(23.*X-Angle)+.003*Y);
            const double Width=pow(FMath::Max(0.,sin(.5*Tau*(.16+.84*T))),.645)*(1.-.31*Soft(.68,1.,T));
            const double Height=(1.-.32*T)*FMath::Min(1.,1.52*Width);
            const double Rib=Bump(X,.132),Rim0=Bump(Edge-.883,.105);
            const double Dish=Soft(.04,.24,Edge)*(1.-Soft(.63,.9,Edge));
            const double Vein=FMath::Square(.5+.5*cos(Tau*(7.*T-.65*Edge*Edge+.15*X)+Angle));
            const double Shell=.08+.31*X*X+(Y>0.?Y*(.08+.61*Rib+.6*Rim0+.16*Vein*Dish):.94*Y);
            // Small scallops lost from the exposed rims. The chips take
            // paint from the whole cut instead of mottling every point.
            const double Bite=Soft(.71,1.,Edge)*Soft(.48,.92,sin(19.*T+Angle+3.*X))*
                (.4+.6*FMath::Square(cos(12.*T-Angle)))*Soft(.03,.19,T)*(1.-Soft(.79,.96,T));
            const double Across=Broad*(Width*X*(1.-.059*Bite)+T*(Lean+.047*(1.-T)*sin(6.*T+Angle)));
            const V P=Root+Way*(Long*T+Jag)+Side*Across+Out*(Bow*Long*T*T)+Face*(Thick*Height*(Shell-.135*Bite));
            const double Grain=Mottle(P,.43*Broad+20.),Patch=Soft(-.68,-.03,Grain+.23*Mottle(P,53.));
            const double Exposure=FMath::Max(Bite,Soft(.8,1.,U)*(Whole?.46:1.));
            const double Color=Y>0.?(.12+.85*Dish+.19*Rim0):.2+.45*Bump(X,.19);
            const double Tint=Color*(.39+.6*Patch)*(1.-Exposure);
            const double Shade=(Y>0.?.12*Rib+.16*Rim0+Dish*(.093*Vein-.084):-.14)
                +.04*Grain+.14*Exposure-.15*(1.-Soft(0.,.3,T));
            return FKnot{P,Shade,Tint,.28+.69*Exposure};
        };
        Weave(Rows,Cols,ShutFoot|(Whole?ShutTip:0),.28,Stuff,Surface);

        if(Long>450. && Keep>.3)
        {
            TArray<V> Rib,Outs;
            TArray<double> Widths;
            for(int R=1;R<Rows-1;++R)
            {
                const double U=(R-1.)/(Rows-1.);
                Rib.Add(Surface(R,Cols/4).P-Face*(.11*Thick));
                Outs.Add(Face);
                Widths.Add(.2+.8*sin(.5*Tau*U));
            }
            Bead(Rib,Outs,.033*Broad,.267*Thick,GoldWork,.09,.95,false,6,Widths);
        }
        if(Whole)return;
        // The surviving rim and the break share a boundary point for point.
        // A recessed spine between the two skins catches the jagged shadow.
        FCast Fracture;
        TArray<int> Mid;
        for(int K=0;K<Cols;++K)Fracture.Knots.Add(FKnot{Surface(Rows,K).P,.14,0.,1.});
        Mid.Add(0);
        for(int K=1;K<Half;++K)
        {
            const V P=(Fracture.Knots[K].P+Fracture.Knots[Cols-K].P)*.5;
            const double Depth=Chance(Key+K,.09,.34)*sin(.5*Tau*K/Half);
            Mid.Add(Fracture.Knots.Add(FKnot{P-Way*(Depth*Thick),.13-.54*Depth,0.,1.}));
        }
        Mid.Add(Half);
        Fracture.Tri(0,1,Mid[1]);
        Fracture.Tri(0,Mid[1],Cols-1);
        for(int K=1;K<Half-1;++K)
        {
            Fracture.Quad(K,K+1,Mid[K+1],Mid[K]);
            Fracture.Quad(Mid[K],Mid[K+1],Cols-K-1,Cols-K);
        }
        Fracture.Tri(Half-1,Half,Mid[Half-1]);
        Fracture.Tri(Mid[Half-1],Half,Half+1);
        Lay(Fracture,.62,Stuff);
    }

    // A lotus jewel, seated in a gold cup. The petals hold the inner light.
    void Rosette(V Heart,V Out,V Up,double Size,int Count,double Turn)
    {
        const V Side=(Up^Out).GetSafeNormal();
        Loft(10,36,ShutFoot|ShutTip,.32,GoldWork,[&](double U,double W)
        {
            const double R=.53*sin(.5*Tau*U),D=-.053-.365*cos(.5*Tau*U);
            const V P=Heart+(Side*(R*cos(Tau*W))+Up*(R*sin(Tau*W))+Out*D)*Size;
            return FKnot{P,.1*U-.04,.96,.84};
        });
        for(int K=0;K<Count;++K)
        {
            const double A=Turn+Tau*K/Count;
            const V D=Side*sin(A)+Up*cos(A);
            Corolla(Heart+D*(Size*.238),(D+Out*.22).GetSafeNormal(),Out,
                Size*(K%2?.79:.735),Size*(2.35/Count),Size*.133,.123,1.,K%2?RoseWork:JadeWork,982+K,11);
            const V Seat=Heart+D*(Size*.426)+Out*(.06*Size);
            Boss(Seat,Out,Up,Size*.068,Size*.068,Size*.15,GoldWork,.1,1.,10,3);
        }
        Boss(Heart+Out*(.156*Size),Out,Up,.355*Size,.355*Size,.282*Size,GoldWork,.07,1.,32,7);
        Boss(Heart+Out*(.321*Size),Out,Up,.261*Size,.261*Size,.23*Size,SpiritWork,.14,1.,32,9);
    }

    // The pleats flare over the shoulders. A pair of coloured selvedges
    // follows the folds, with rose pigment left at the turn of each.
    void Headdress(V At,Q Look,double S)
    {
        auto Set=[&](V P){return At+Look.RotateVector(P*S);};
        const V Up=Look.GetAxisZ(),Fore=Look.GetAxisX();
        Loft(28,90,Unrolled,.25,RoseWork,[&](double U,double W)
        {
            const double Z=FMath::Lerp(-1.34,1.04,U),A=Tau*FMath::Lerp(.262,.738,W);
            const double Pleat=cos(9.*Tau*W+.53*sin(4.*U+7.*W));
            const double Flare=.22*Soft(.1,1.3,-Z)*FMath::Abs(sin(A))-.14*Soft(.45,1.1,Z);
            const V P=Rim(A,.98,1.06,2.6)*(1.+Flare+.04*Pleat);
            const double Dye=.5-.4*cos(4.5*Tau*W),Edge=Bump(U-.106,.026)+Bump(U-.184,.023);
            return FKnot{Set(P+Lift(Z)),.14*Pleat-.062+.08*Edge,FMath::Lerp(Dye,.96,Edge),.13};
        });
        Loft(15,56,ShutTip,.28,JadeWork,[&](double U,double W)
        {
            const double A=UE_DOUBLE_HALF_PI*U;
            return FKnot{Set(Ray(Tau*W)*(.936*cos(A))+Lift(.82+.68*sin(A))),.024};
        });
        for(int K=0;K<9;++K)
        {
            const double A=Tau*.62*((K+.5)/9.-.5);
            const V Out=Look.RotateVector(Ray(A)),Centre=Set(Ray(A)*V(.92,.95,0.)+Lift(.98));
            Block(Centre,V(.13,.182,.15)*S,Look*Spin(A),K%2?RoseWork:JadeWork,960+K,.045*S,K%2?0.:.03,K%2?.8:0.);
            if(K==4)continue;
            const V Gem=Centre+Out*(.126*S);
            Boss(Gem,Out,Up,.086*S,.086*S,.052*S,GoldWork,.07,1.,24,6);
            Boss(Gem+Out*(.029*S),Out,Up,.057*S,.057*S,.043*S,K%2?JadeWork:RoseWork,.09,1.,20,5);
            for(double D:{-1.,1.})
            {
                const V Arm=((Up^Out)*D+Up*.12).GetSafeNormal();
                Corolla(Gem+Arm*(.061*S),Arm,Out,.106*S,.034*S,.025*S,.06,1.,GoldWork,3001+K,7);
            }
        }
        for(int K=0;K<7;++K)
        {
            const double A=Tau*.56*((K+.5)/7.-.5);
            const V Centre=Set(Ray(A)*V(.78,.82,0.)+Lift(1.24)),Out=Look.RotateVector(Ray(A));
            Block(Centre,V(.14,.186,.12)*S,Look*Spin(A),JadeWork,980+K,.04*S,-.02);
            if(K!=3)Corolla(Centre+Out*(.131*S)-Up*(.063*S),Up,Out,.211*S,.088*S,.045*S,.29,1.,RoseWork,3031+K,11);
        }
        Rosette(Set(V(1.07,0.,1.12)),Fore,Up,.459*S,10,.012);
    }

    // Leaves and blossom are cloth. The woody runner grows through the
    // stone at both ends. Suspended shoots share its curve at their roots.
    void Garland(const TArray<V>& Path,V Out,int Strands,double Short,double Long,int Key)
    {
        Bough(Path,11.,6.,FigWood,Key,6*Path.Num(),12,ShutFoot|ShutTip);
        auto& Into=Kit.Ribbon(Easel);
        auto Leaflet=[&](V Foot,V Tip,V Front,double Half,const Ink& Dim,const Ink& Lit,double Twist)
        {
            const V Run=Tip-Foot,Across=(Front^Run).GetSafeNormal(),Sky=(Run^Across).GetSafeNormal();
            const int First=Into.P.Num();
            for(int J=0;J<=6;++J)for(int K=0;K<=4;++K)
            {
                const double U=J/6.,X=K*.5-1.,Belly=sin(.5*Tau*U);
                const double Size=Half*(.02+.98*pow(FMath::Max(0.,Belly),.72)*(1.16-.35*U));
                const double Roll=Twist*U+.36*X;
                const V P=Foot+Run*U+Across*(X*Size)+Sky*(Half*Belly*.38+Roll*X*Size);
                const V N=(Sky-Across*(Roll+.3*X)-Run.GetSafeNormal()*(.35*cos(.5*Tau*U))).GetSafeNormal();
                Put(Into,P,N,Mix(Dim,Lit,.18+.49*U+.11*X+(K==2?.19:0.)));
                if(!J || !K)continue;
                const int Here=First+5*J+K;
                Into.Tri(Here-6,Here-5,Here);
                Into.Tri(Here-6,Here,Here-1);
            }
        };
        for(int K=0;K<Strands;++K)
        {
            const int Own=Key+K*53,First=Into.P.Num();
            const double T=.09+.82*(K+Chance(Own,.1,.9))/Strands;
            const V Hook=Along(Path,T),Aside=(V::UpVector^Out).GetSafeNormal();
            const double Drop=Chance(Own+2,Short,Long),Phase=Tau*Chance(Own+3);
            const int Knots=FMath::Clamp(FMath::RoundToInt32(Drop/49.),3,10);
            auto Hang=[&](double U)
            {
                return Hook-Lift(Drop*U)+Out*((8.*sin(4.*U+Phase)+16.)*U)+Aside*(18.*sin(4.*U+2.*Phase)*U);
            };
            for(int J=0;J<=2*Knots;++J)
            {
                const double U=.5*J/Knots;
                const V Spot=Hang(U);
                for(int I=0;I<7;++I)
                {
                    const V N=Ray(-I*Tau/7.);
                    Put(Into,Spot+N*(3.6-3.*U),N,Ink(VineGreen.At(.23+.18*U+.08*N.Y),.72f));
                    if(!J)continue;
                    const int Here=First+7*J,Next=(I+1)%7;
                    Into.Tri(Here-7+I,Here+I,Here+Next);
                    Into.Tri(Here-7+I,Here+Next,Here-7+Next);
                }
            }
            for(int J=1;J<=2*Knots;++J)
            {
                const double U=.5*J/Knots,Fan=Chance(Own+J+26,.68,1.23),Hand=J%2?1.:-1.;
                const double Reach=Chance(Own+J+15,21.,41.)*(1.1-.46*U);
                const V Root=Hang(U),End=Root+(Aside*(Hand*Fan)+Out*(.35+.14*sin(Phase+J))-Lift(.69))*Reach;
                const Ink Lit(VineGreen.At(.52+.36*U+Chance(Own+J+9,-.06,.06)),.61f),Dim(VineGreen.At(.18+.22*U),.72f);
                Leaflet(Root,End,Out-Aside*(.43*Hand),.49*Reach,Dim,Lit,.52*sin(Phase+J));
            }
            if(K%3==0)
            {
                const V Flower=Hang(1.),Look=(Out-Lift(.45)).GetSafeNormal();
                const double Width=Chance(Own+4,17.,26.);
                const Ink Pollen(0xffca57,.51f,.04f,.62f);
                Bloom(Into,Flower,Look,Width,5,.3,PetalLit,PetalDeep,Pollen,Phase);
                Bloom(Into,Flower+Look*(.09*Width),Look,.65*Width,5,.6,PetalLit,PetalDim,Pollen,Phase+.1*Tau);
            }
            const double Top=Kit.At(Hook).Z;
            for(int I=First;I<Into.P.Num();++I)
                Into.UV[I].X=.0038*Drop*FMath::Square(FMath::Clamp((Top-Into.P[I].Z)/Drop,0.,1.));
        }
    }

    // ---- The Petal Warden. It is buried to the chest, with its arms laid round a court.
    // One arm has broken, one petal of its nine has fallen, and a fig lives on its shoulder.
    void Warden()
    {
        const FStature Body{V(-950.,0.,0.),{V(520.,760.,-80.),V(540.,820.,250.),V(560.,900.,500.),V(560.,960.,750.),V(520.,930.,930.),
            V(440.,760.,1040.),V(360.,480.,1110.),V(320.,350.,1160.),V(310.,340.,1300.)},3.};
        const Q Look=Pose(0.,.1,.045);
        const V Skull(-900.,0.,1720.),Crown(-1010.,0.,1900.);
        // Both arms start inside the chest, and from the elbow down they are bedded in the soil.
        const TArray<V> Left{V(-960.,740.,930.),V(-900.,1290.,700.),V(-720.,1600.,250.),V(-250.,1560.,190.),V(330.,1330.,165.)};
        const TArray<V> Right{V(-960.,-740.,930.),V(-900.,-1290.,700.),V(-720.,-1600.,250.),V(-300.,-1585.,205.)};
        const TArray<V> Shorn{V(70.,-1530.,180.),V(210.,-1455.,172.),V(350.,-1370.,165.)};

        Mass(V(-950.,0.,330.),V(500.,780.,350.));
        Mass(V(-950.,0.,820.),V(480.,870.,150.));
        Mass(V(-950.,0.,1060.),V(370.,570.,110.));
        Mass(V(-395.,0.,165.),V(48.,630.,180.));
        Mass(V(-1480.,0.,250.),V(65.,320.,265.));
        Mass(Skull-Lift(10.),V(410.,440.,560.),Look);
        for(int K=0;K+1<Left.Num();++K)Bone(Left[K],Left[K+1],K<2?245.:K<3?230.:200.);
        for(int K=0;K+1<Right.Num();++K)Bone(Right[K],Right[K+1],K<2?245.:230.);
        Bone(Shorn[0],Shorn[2],195.);
        Hand(Left.Last(),V(640.,1200.,75.),-1.,INDEX_NONE);
        Hand(Shorn.Last(),V(650.,-1225.,75.),1.,2);

        // The headdress is a lotus standing behind the face. How much is left of each petal:
        static constexpr double Keeps[]={1.,.5,1.,1.,1.,1.,1.,.2,1.};
        for(int K=0;K<9;++K)
        {
            const double Lean=(K-4)/4.,A=.5*UE_DOUBLE_PI*Lean;
            const V Way=V(-.2,sin(A),cos(A)).GetSafeNormal(),Out=(V::ForwardVector-Way*Way.X).GetSafeNormal();
            const double Long=1240.-250.*Lean*Lean,Broad=225.-35.*FMath::Abs(Lean);
            const V Root=Crown+Way*330.-V(K%2?70.:0.,0.,0.);
            if(Keeps[K]>.3)Plank(Root,Root+Way*(Long*(Keeps[K]<1.?Keeps[K]:.93)),Out,.7*Broad,44.);
            Corolla(Root,Way,Out,Long,Broad,48.,.05,Keeps[K],RoseWork,700+K*31,Keeps[K]<.3?10:Keeps[K]<1.?19:34);
        }
        if(!Ornate)return;

        for(int K=0;K<8;++K)
        {
            const double Lean=(K-3.5)/4.,A=.5*UE_DOUBLE_PI*Lean;
            const V Way=V(-.12,sin(A),cos(A)).GetSafeNormal();
            Corolla(Crown+Way*300.+V(60.,0.,0.),Way,(V::ForwardVector-Way*Way.X).GetSafeNormal(),
                600.-110.*Lean*Lean,118.,32.,.12,1.,JadeWork,1001+K,22);
        }
        // An eight-sided clasp on the back of the headcloth, for whoever comes round behind.
        const V Rear=-Look.GetAxisX(),Clasp=Skull+Look.RotateVector(V(-460.,0.,60.));
        FHewn Disc(Clasp,V(50.,232.,232.),Look);
        for(double Flank:{-1.,1.})Disc.Chip(V(0.,Flank,1.),96.).Chip(V(0.,Flank,-1.),96.);
        Hew(Disc,RoseWork,1010,16.,0.,.4);
        Glyph(FTablet{Clasp+Rear*50.5,Rear,Look.GetAxisZ(),132.},3,SpiritWork);
        static constexpr FArc RimCuts[]={{0.,0.,1.,1.,0.,1.}};
        Carve(FTablet{Clasp+Rear*50.,Rear,Look.GetAxisZ(),206.},RimCuts,7.,7.5,GoldWork);
        for(int K=0;K<4;++K)
        {
            const double A=Tau*K/4.;
            const V Seat=Clasp+Rear*49.+Look.RotateVector(V(0.,sin(A),cos(A)))*172.;
            Boss(Seat,Rear,Look.GetAxisZ(),14.,14.,11.,JadeWork,.08,1.,16,5);
        }

        Portrait(Skull,Look,470.);
        Headdress(Skull,Look,470.);

        // Everything that is carved on the body is laid on this one skin.
        auto Hide=[&](double A,double Z,double Proud=0.)
        {
            const V P=Body.At(A,Z);
            const double Front=Soft(0.,.5,cos(A)),Y=FMath::Abs(P.Y);
            const double Swell=Front*(58.*Bump(Y-340.,230.)*Bump(Z-690.,180.)-26.*Bump(Y,60.)*Bump(Z-640.,220.));
            return P+Body.Out(A,Z)*(Swell+11.*Mottle(P,430.)+5.*Mottle(P,150.)+Proud);
        };
        // The rows that make a joint come in threes. The rest crowd over the turn of the
        // shoulders, which stands against the sky.
        static constexpr double Courses[]={-20.,80.,200.,316.,330.,344.,410.,480.,555.,624.,640.,656.,715.,770.,830.,884.,900.,916.,
            950.,985.,1013.,1040.,1064.,1085.,1106.,1125.,1150.,1180.,1290.};
        constexpr int Last=int(UE_ARRAY_COUNT(Courses))-1,Round=88;
        Weave(2*Last,Round,0,.31,JadeWork,[&](int R,int K)
        {
            const double Z=R%2?.5*(Courses[R/2]+Courses[R/2+1]):Courses[R/2];
            const double Gap=FMath::Min3(FMath::Abs(Z-330.),FMath::Abs(Z-640.),FMath::Abs(Z-900.));
            const double Joint=1.-Soft(0.,14.,Gap),Lip=Bump(Gap-16.,5.);
            const V P=Hide(Tau*K/Round,Z,-17.*Joint);
            return FKnot{P,-.34*Joint+.065*Lip+.042*Mottle(P,70.)};
        });
        // Upright joints run along edges of that skin, so they lie flat against it.
        static constexpr int Beds[][2]={{0,3},{5,9},{11,15},{17,21}};
        for(int R=0;R<4;++R)
        for(int K=0;K<9;++K)
        {
            const double A=Tau*FMath::RoundToInt32(Round*(K+.5*(R%2)+Chance(R*9+K+40,-.16,.16))/9.)/Round;
            TArray<V> Seam,Outs;
            for(int J=Beds[R][0];J<=Beds[R][1];++J){Seam.Add(Hide(A,Courses[J]));Outs.Add(Body.Out(A,Courses[J]));}
            Rift(Seam,Outs,9.,JadeWork);
        }
        {
            // A split that runs from the left shoulder down into the lap.
            static constexpr double Split[][2]={{.98,1015.},{.9,975.},{.8,930.},{.78,888.},{.72,850.},{.59,815.},{.5,770.},{.55,732.},{.56,690.},{.44,645.},
                {.36,590.},{.41,548.},{.42,500.},{.31,462.},{.24,420.},{.29,378.},{.3,330.}};
            TArray<V> Line,Outs;
            for(const double (&Mark)[2]:Split){Line.Add(Hide(Mark[0],Mark[1],1.));Outs.Add(Body.Out(Mark[0],Mark[1]));}
            Rift(Line,Outs,20.,JadeWork);
        }

        // A collar of rope, paint and hanging petals, with a jewel over the heart. The painted
        // band is a cushion between two ropes, cut with a tooth at every link.
        auto Collar=[&](double T,double Drop,double Proud){return Hide(1.2*T,1010.-310.*(1.-T*T)-Drop,Proud);};
        constexpr int Links=120;
        TArray<V> Rope,Fringe,Away;
        TArray<double> Plait;
        for(int J=0;J<=Links;++J)
        {
            const double T=2.*J/Links-1.;
            Rope.Add(Collar(T,0.,-10.));
            Fringe.Add(Collar(T,95.,-10.));
            Away.Add(Body.Out(1.2*T,750.));
            Plait.Add(.96-.115*cos(Tau*J/6.));
        }
        Weave(10,Links,Unrolled,.32,RoseWork,[&](int R,int K)
        {
            const double U=R/10.,Belly=sin(UE_DOUBLE_PI*U);
            const double Tooth=FMath::Square(.5+.5*cos(Tau*(K/6.+FMath::Abs(U-.5))));
            const double Height=2.+14.*Belly+6.*Tooth;
            return FKnot{Collar(2.*K/Links-1.,95.*(1.-U),Height),.12*Belly-.16+.16*Tooth,.72+.24*Tooth,.48};
        });
        Bead(Rope,Away,26.,40.,GoldWork,.04,1.,false,8,Plait);
        Bead(Fringe,Away,22.,34.,JadeWork,.06,1.,false,8);
        for(int K=0;K<11;++K)
        {
            if(K==5 || K==8)continue;
            const double T=(K-5)/5.6;
            const V Out=Body.Out(1.2*T,750.);
            const V Seat=Collar(T,152.,-10.);
            Boss(Seat,Out,V::UpVector,38.,60.,38.,K%2?JadeWork:RoseWork,.02,1.,24,7);
            if(K==4 || K==6)continue;
            Boss(Seat+Out*22.,Out,V::UpVector,17.,34.,13.,GoldWork,.06,1.,16,5);
            const V Drop=Collar(T,256.,4.)-Collar(T,188.,3.);
            Corolla(Collar(T,188.,4.),Drop.GetSafeNormal(),Out,85.,29.,13.,.08,1.,K%2?RoseWork:JadeWork,3801+K,9);
        }
        // It stands clear of the breastbone, where the chest is hollow.
        const V Jewel=Hide(0.,560.,24.);
        Rosette(Jewel,V::ForwardVector,V::UpVector,162.,8,0.);

        // Five carved stones stand against the lap, and a blind door is cut in the back.
        static constexpr double Stelae[][4]={{-512.,290.,-.06,.03},{-256.,338.,.03,-.02},{0.,392.,0.,0.},{255.,350.,-.04,.025},{508.,300.,.07,-.04}};
        static constexpr int Signs[]={4,1,0,3,5};
        for(int K=0;K<5;++K)
        {
            const double* Row=Stelae[K];
            const Q Turned=Pose(Row[2],-.04,Row[3]);
            const V Middle(-398.,Row[0],.5*Row[1]-12.);
            Block(Middle,V(38.,114.,.5*Row[1]+12.),Turned,JadeWork,300+K,9.,K%2?-.04:.03);
            Glyph(FTablet{Middle+Turned.GetAxisX()*38.5+Turned.GetAxisZ()*(.5*Row[1]-118.),Turned.GetAxisX(),Turned.GetAxisZ(),92.},
                  Signs[K],K==2?SpiritWork:K%2?RoseWork:GoldWork);
        }
        for(double Hand0:{-1.,1.})Block(V(-1500.,252.*Hand0,200.),V(55.,60.,222.),Q::Identity,JadeWork,320+int(Hand0),12.);
        Block(V(-1496.,0.,474.),V(64.,336.,54.),Pose(0.,0.,.012),JadeWork,324,12.,.03);
        Block(V(-1476.,0.,205.),V(36.,196.,216.),Q::Identity,JadeWork,325,0.,-.08);
        Glyph(FTablet{V(-1512.5,0.,250.),V::BackwardVector,V::UpVector,152.},2,SpiritWork);

        const FBrawn Whole{330.,200.,.19,true,1100},Snapped{330.,250.,.25,false,1120},Stub{214.,200.,0.,true,1140};
        Sleeve(Left,Whole,42,0,{.21,.47,.63,.8});
        Sleeve(Right,Snapped,34,ShutTip,{.21,.5,.68,.82});
        Sleeve(Shorn,Stub,14,ShutFoot);
        auto Ring=[&](const TArray<V>& Path,const FBrawn& Arm,double U,double Wide,double Tall,const FStuff& Stuff,double Shade)
        {
            Torc(Path,V::UpVector,U,Wide,Tall,Stuff,Shade,52,[&](double W){return Arm.At(U,W);});
        };
        Ring(Left,Whole,.27,18.,26.,GoldWork,.04);
        Ring(Left,Whole,.33,13.,18.,JadeWork,.06);
        Ring(Left,Whole,.88,16.,24.,GoldWork,.04);
        Ring(Left,Whole,.94,11.,16.,RoseWork,.06);
        Ring(Right,Snapped,.36,18.,26.,GoldWork,.04);
        // Three petals bend over the right shoulder like armour. Their roots are in the neck.
        const V Brace=(Along(Right,.24)-Along(Right,.05)).GetSafeNormal(),Above=(V::UpVector-Brace*Brace.Z).GetSafeNormal();
        for(int K=-1;K<2;++K)
        {
            const V Out=Above*cos(.85*K)+(Above^Brace)*sin(.85*K);
            Corolla(Along(Right,.05)-Brace*140.+Out*(K?105.:120.),Brace*.693+Out*.721,Out*.693-Brace*.721,
                520.,185.,34.,-.4,1.,RoseWork,1160+K,24);
        }

        // The fig on the left shoulder has sent its roots down over everything.
        const V Seat(-930.,950.,1030.);
        Tree({Seat,V(-900.,1090.,1230.),V(-850.,1290.,1400.)},62.,
             {{V(-830.,1400.,1540.),320.},{V(-600.,1230.,1450.),235.},{V(-1060.,1540.,1450.),265.},{V(-870.,1700.,1320.),230.},{V(-1120.,1250.,1590.),240.}},
             FigWood,CherryBlow,PetalLit,PetalDim,1200);
        Bough({Seat,Hide(1.1,960.,13.),Hide(.86,760.,11.),Hide(.8,520.,9.),Hide(.72,260.,7.),Hide(.7,-14.,16.)},32.,11.,FigWood,1300,18);
        Bough({Seat,Hide(1.35,960.,12.),Hide(1.5,700.,10.),Hide(1.4,380.,8.),Hide(1.48,-14.,14.)},27.,9.,FigWood,1310);
        Bough({Seat,Hide(2.1,960.,13.),Hide(2.4,700.,11.),Hide(2.3,380.,9.),Hide(2.45,-14.,15.)},30.,10.,FigWood,1320);
        // This one follows the ridge of the arm as far as the elbow and then goes to ground.
        Bough({Seat,V(-905.,1122.,1116.),V(-851.,1466.,940.),V(-731.,1696.,628.),V(-572.,1662.,471.),V(-488.,1840.,301.),V(-466.,1868.,110.),V(-452.,1884.,-22.)},
              30.,9.,FigWood,1330,20);

        // A woody garland slips under the chipped petal and reappears
        // across its neighbour. The broken half of the halo bears no weight.
        Garland({V(-1108.,-499.,1900.),V(-1038.,-611.,1745.),V(-1061.,-837.,1689.),
            V(-1126.,-1016.,1754.),V(-1194.,-1062.,1900.)},V::ForwardVector,8,140.,430.,1400);
        Garland({V(-1206.,-609.,2152.),V(-1101.,-741.,2083.),V(-1102.,-875.,1980.),
            V(-1151.,-981.,2010.),V(-1205.,-1161.,1900.)},V::ForwardVector,5,105.,251.,1570);
        Garland({Collar(-.735,81.,-21.),Collar(-.65,108.,29.),Collar(-.544,163.,58.),Collar(-.46,94.,9.),
            Collar(-.35,137.,44.),Collar(-.252,153.,45.),Collar(-.189,87.,-16.)},V::ForwardVector,7,108.,312.,1450);
        for(double D:{-1.,1.})
        {
            const V Start=D>0.?Along(Left,.134):Along(Right,.184);
            const V End=D>0.?Along(Left,.245):Along(Right,.323);
            Garland({Start+V(147.,0.,-119.),V(-679.,D*1033.,629.),V(-641.,D*1173.,518.),
                V(-702.,D*1242.,519.),End+V(172.,0.,-109.)},V::ForwardVector,6,62.,D>0.?170.:205.,D>0.?1500:1550);
        }
    }
    // A standing stone with a rounded head and one sign cut in its face.
    void Stele(V Foot,Q Turned,double High,int Kind,const FStuff& Stuff,int Key)
    {
        const V Out=Turned.GetAxisX(),Rise=Turned.GetAxisZ(),Middle=Foot+Rise*(.5*High-16.),Half(34.,118.,.5*High+16.);
        Mass(Middle,Half,Turned);
        if(!Ornate)return;
        FHewn Stone(Middle,Half,Turned);
        Stone.Chip(V(0.,1.,.8),Chance(Key,26.,44.)).Chip(V(0.,-1.,.8),Chance(Key+1,26.,60.)).Chip(V(0.,.35,1.),9.).Chip(V(0.,-.3,1.),12.);
        Hew(Stone,JadeWork,Key,10.);
        Glyph(FTablet{Middle+Out*34.5+Rise*(.5*High-138.),Out,Rise,90.},Kind,Stuff);
    }
    // The court between its arms is a flower of flagstones with a path out to the gate.
    void Court()
    {
        Cover({{V(1060.,500.,36.),V(100.,62.,66.),.5,.08,-.06},{V(830.,-590.,38.),V(118.,66.,64.),-.35,-.05,.07},
               {V(150.,-700.,44.),V(78.,72.,84.),.2,.05,.05},{V(1500.,-540.,30.),V(72.,58.,60.),1.1,-.09,.04}},JadeWork,1700);
        if(!Ornate)return;
        const V Heart(430.,0.,0.);
        TArray<V> Eye;
        for(int K=0;K<8;++K)
        {
            const double A=Tau*K/8.;
            const V Loop[]={Heart+Ray(A)*66.,Heart+Ray(A-.27)*150.,Heart+Ray(A-.2)*214.,Heart+Ray(A)*262.,Heart+Ray(A+.2)*214.,Heart+Ray(A+.27)*150.};
            Flag(Loop,K%2?JadeWork:RoseWork,.04,.92);
            Eye.Add(Heart+Ray(A)*54.);
        }
        Flag(Eye,GoldWork,.05,.95);
        auto Slab=[&](double A,double Half,double Near,double Far,double Shade)
        {
            const V Loop[]={Heart+Ray(A-Half)*Near,Heart+Ray(A-Half)*Far,Heart+Ray(A)*(Far*1.02),Heart+Ray(A+Half)*Far,Heart+Ray(A+Half)*Near};
            Flag(Loop,JadeWork,Shade);
        };
        for(int K=0;K<10;++K)Slab(Tau*K/10.+Chance(1740+K,-.03,.03),.275,292.,436.+Chance(1760+K,-16.,16.),Chance(1780+K,-.1,.06));
        for(int K=0;K<15;++K)if(Chance(1800+K)>.2)Slab(Tau*(K+.5)/15.,.186,468.+Chance(1820+K,-8.,8.),626.+Chance(1840+K,-40.,24.),Chance(1860+K,-.1,.06));
        for(int J=0;J<22;++J)
        {
            if(Chance(1880+J)<.15)continue;
            const double X=1180.+168.*(J/2),Long=77.*Chance(1910+J,.86,1.04),Near=Chance(1940+J,5.,13.),Far=Chance(1970+J,122.,172.);
            const double Low=J%2?Near:-Far,High=J%2?Far:-Near,Skew=Chance(2000+J,-10.,10.);
            const V Loop[]={V(X-Long,Low,0.),V(X+Long-Skew,Low,0.),V(X+Long,High,0.),V(X-Long+Skew,High,0.)};
            Flag(Loop,JadeWork,Chance(2030+J,-.1,.07));
        }
    }
    // The gate was put up by hands, so hands can bring it down.
    void Gate()
    {
        constexpr double Stand=1850.;
        const V Fore=V::ForwardVector,Rise=V::UpVector;
        int Tops[2]={};
        for(int K=0;K<2;++K)
        {
            const double Way=K?1.:-1.;
            auto Set=[&](double X,double Y,double Z){return V(Stand+X,Way*(470.+Y),Z);};
            const int Foot=Kit.Panel(Part::Masonry),Top=Kit.Panel(Part::Masonry),Key=2100+K*60;
            Kit.Block(Foot,Set(0.,0.,255.),V(124.,154.,267.));
            Kit.Block(Top,Set(0.,0.,786.),V(108.,140.,264.));
            Kit.RestOn(Top,Foot);
            Tops[K]=Top;
            Easel=Foot;
            Block(Set(0.,0.,38.),V(138.,168.,50.),Q::Identity,JadeWork,Key,13.);
            Block(Set(0.,0.,255.),V(118.,148.,166.),Q::Identity,JadeWork,Key+1,11.,.03);
            Block(Set(-2.,-78.,471.),V(122.,75.,49.),Q::Identity,JadeWork,Key+2,9.,-.03);
            Block(Set(2.,76.,471.),V(119.,75.,49.),Q::Identity,JadeWork,Key+3,9.,.02);
            Glyph(FTablet{Set(118.5,0.,258.),Fore,Rise,120.},K?5:4,K?GoldWork:RoseWork);
            Easel=Top;
            Block(Set(0.,0.,640.),V(104.,136.,117.),Q::Identity,JadeWork,Key+4,11.);
            Block(Set(2.,-69.,826.),V(108.,67.,66.),Q::Identity,JadeWork,Key+5,9.,.02);
            Block(Set(-3.,70.,826.),V(105.,67.,66.),Q::Identity,JadeWork,Key+6,9.,-.04);
            Block(Set(0.,0.,922.),V(96.,128.,29.),Q::Identity,RoseWork,Key+7,5.,-.02,.8);
            Block(Set(0.,0.,1000.),V(131.,166.,49.),Q::Identity,JadeWork,Key+8,13.,.04);
            Glyph(FTablet{Set(104.5,0.,640.),Fore,Rise,88.},0,JadeWork);
            Curtain(Set(134.,-150.,956.),Set(134.,150.,956.),Fore,5,170.,540.,VineGreen,PetalLit,Key+20);
            Easel=Rock;
            Wall(V(Stand-30.,Way*840.,112.),V(205.,60.,122.),.5*UE_DOUBLE_PI,2,2,true,Key+30);
        }
        const int Beam=Kit.Panel(Part::Masonry),Crest=Kit.Panel(Part::Masonry);
        Kit.Block(Beam,V(Stand,0.,1150.),V(118.,690.,100.));
        Kit.RestOn(Beam,Tops[0]);
        Kit.RestOn(Beam,Tops[1]);
        Kit.Block(Crest,V(Stand,0.,1392.),V(62.,236.,143.));
        Kit.RestOn(Crest,Beam);
        if(!Ornate)return;
        Easel=Beam;
        for(int K=0;K<5;++K)
        {
            const bool Middle=K==2;
            Block(V(Stand+(Middle?12.:0.),276.*(K-2),Middle?1146.:1150.),V(Middle?126.:116.,137.,Middle?123.:98.),Pose(0.,0.,.006*(K-2)),
                  JadeWork,2240+K,12.,K%2?-.04:.03);
        }
        Glyph(FTablet{V(Stand+138.5,0.,1146.),Fore,Rise,96.},2,SpiritWork);
        for(double Way:{-1.,1.})
        {
            TArray<V> Line,Outs;
            for(int J=0;J<=34;++J)
            {
                Line.Add(V(Stand+117.,Way*FMath::Lerp(166.,664.,J/34.),1150.+38.*sin(.4*J)));
                Outs.Add(Fore);
            }
            Bead(Line,Outs,10.,14.,RoseWork,.08,1.);
        }
        Curtain(V(Stand+72.,-318.,1054.),V(Stand+72.,318.,1054.),Fore,11,90.,345.,VineGreen,PetalDeep,2260);
        Curtain(V(Stand-78.,318.,1054.),V(Stand-78.,-318.,1054.),-Fore,7,80.,300.,VineGreen,PetalLit,2280);
        Easel=Crest;
        Block(V(Stand,0.,1368.),V(60.,152.,119.),Q::Identity,JadeWork,2300,12.);
        Mask(V(Stand+60.,0.,1370.),Q::Identity,134.);
        for(int K=0;K<5;++K)
        {
            const double A=.56*(K-2);
            const V Way=V(-.1,sin(A),cos(A)).GetSafeNormal();
            Plume(V(Stand-12.,118.*sin(A),1372.+96.*cos(A)),Way,(Fore-Way*Way.X).GetSafeNormal(),K%2?235.:275.,72.,20.,.08,K%2?JadeWork:RoseWork,6);
        }
        Easel=Rock;
    }
    // Columns, steps and a terrace. The petal that fell from the headdress came to rest on
    // the arm, so it is a ramp up to the elbow and a roof over the way through below.
    void Tangle()
    {
        const V Root(250.,2700.,-45.),Tip(-800.,1480.,790.);
        const V Way=(Tip-Root).GetSafeNormal(),Out=(V::UpVector-Way*Way.Z).GetSafeNormal(),Half=FMath::Lerp(Root,Tip,.5);
        Plank(Root,Half,Out,165.,44.);
        Plank(Half,FMath::Lerp(Root,Tip,.93),Out,150.,42.);
        Lotus(Root,Way,Out,(Tip-Root).Size(),228.,50.,0.,1.,RoseWork,1500,18,true);

        Pillar(V(1760.,1500.,0.),540.,true,2500);
        Pillar(V(880.,1590.,0.),390.,false,2540);
        Pillar(V(800.,2130.,0.),600.,true,2580);
        Pillar(V(330.,2270.,0.),250.,false,2620);
        Pillar(V(900.,-1750.,0.),330.,false,2660);

        const int South=Wall(V(1350.,2124.,111.),V(236.,24.,121.),0.,2,3,false,2700);
        const int North=Wall(V(1350.,2476.,111.),V(236.,24.,121.),0.,2,3,false,2740);
        const int Deck=Kit.Panel(Part::Floor);
        Kit.Block(Deck,V(1350.,2300.,241.),V(250.,206.,9.));
        Kit.RestOn(Deck,South);
        Kit.RestOn(Deck,North);
        const int Rail=Wall(V(1228.,2118.,297.),V(122.,16.,48.),0.,1,2,true,2780);
        Kit.RestOn(Rail,Deck);
        Kit.Stairs(V(2012.,2300.,0.),UE_DOUBLE_PI,420.,250.,170.,Ink(0xcfc0ae,.86f),Ink(0x8b8490,.88f));
        Stele(V(-1345.,2436.,0.),Pose(-.571,-.05,.03),330.,3,SpiritWork,2800);
        if(!Ornate)return;
        Easel=South;
        Glyph(FTablet{V(1236.,2098.,114.),V::LeftVector,V::UpVector,84.},1,RoseWork);
        Glyph(FTablet{V(1466.,2098.,114.),V::LeftVector,V::UpVector,84.},5,GoldWork);
        Easel=Deck;
        for(int J=0;J<6;++J)
            Block(V(1350.+167.*(J%3-1),2300.+(J<3?-103.:103.),241.),V(82.5,102.,9.),Q::Identity,JadeWork,2820+J,5.,J%2?-.05:.03);
        Curtain(V(1101.,2130.,234.),V(1101.,2470.,234.),V::BackwardVector,6,50.,130.,VineGreen,PetalLit,2840);
        Easel=Rock;
    }
    // A second Warden fell long ago. Its head lies looking at the sky over the court.
    void Fallen()
    {
        const V Skull(650.,-2050.,135.);
        const Q Look=Pose(.6,-.9,.5);
        Plank(Skull-Look.GetAxisZ()*300.,Skull+Look.GetAxisZ()*390.,Look.GetAxisX(),275.,235.);
        Visage(Skull,Look,300.,FMien{.85,1.2,.9,0.,9.,0.,0.,2},3000);
        Diadem(Skull,Look,300.,3040,false);
        Headcloth(Skull,Look,300.,5,6);
        // The neck is a stump of raw stone, turned toward the court. The break steps down from
        // a ragged brim to its heart.
        Weave(5,20,ShutFoot,.45,JadeWork,[&](int R,int K)
        {
            static constexpr double Level[]={-1.27,-1.31,-1.38,-1.16,-.86,-.5},Reach[]={0.,.42,.74,.75,.74,.72};
            const double Torn=R==1?Chance(3080+K,-.05,.05):R==2?Chance(3060+K,-.1,.09):0.;
            const V P=Ray(Tau*K/20.)*Reach[R]+V(-.06,0.,Level[R]+Torn);
            return FKnot{Skull+Look.RotateVector(P*300.),R<2?.02+.1*Chance(3100+K+R):R==2?.14:0.,0.,R<3?1.:0.};
        });
        // One petal of its own stands in the soil behind the cache.
        const V Root(8.,-2352.,-40.),Way=V(-.16,.2,.97).GetSafeNormal(),South(.6,-.8,0.),Out=(South-Way*(South|Way)).GetSafeNormal();
        Plank(Root,Root+Way*440.,Out,135.,34.);
        Lotus(Root,Way,Out,640.,172.,36.,.06,.7,RoseWork,3080,10);
        Stele(V(-2350.,-600.,0.),Pose(UE_DOUBLE_PI-.35,-.07,.05),330.,1,GoldWork,3100);
        Stele(V(-2440.,900.,0.),Pose(UE_DOUBLE_PI+.3,.05,-.07),400.,0,RoseWork,3110);
    }
    void Grove()
    {
        const V Stem(640.,2560.,0.);
        Mass(V(618.,2545.,150.),V(38.,38.,165.));
        Mass(V(262.,-2032.,110.),V(24.,24.,125.));
        if(!Ornate)return;
        Tree({Stem-Lift(20.),V(600.,2540.,220.),V(680.,2490.,470.),V(650.,2420.,650.)},46.,
             {{V(640.,2400.,770.),330.},{V(860.,2330.,680.),240.},{V(455.,2240.,710.),250.},{V(550.,2630.,730.),250.},{V(770.,2540.,870.),240.}},
             FigWood,CherryBlow,PetalLit,PetalDim,3200);
        for(int K=0;K<5;++K)
        {
            const V Way=Ray(Tau*(K+Chance(3260+K,-.25,.25))/5.);
            Bough({Stem+Lift(60.),Stem+Way*62.+Lift(30.),Stem+Way*150.+Lift(8.),Stem+Way*235.-Lift(14.)},17.,6.,FigWood,3270+K,9,8);
        }
        Tree({V(300.,-2010.,-20.),V(235.,-2050.,200.),V(300.,-2110.,400.)},27.,
             {{V(290.,-2140.,520.),240.},{V(115.,-2050.,470.),190.},{V(410.,-2250.,505.),175.}},FigWood,CherryBlow,PetalLit,PetalDim,3300);
        struct FTuft{double X,Y,Size;};
        static constexpr FTuft Ferns[]={{-300.,-790.,112.},{-180.,-1190.,125.},{560.,1560.,104.},{1640.,1360.,98.},{700.,2280.,112.},{60.,2560.,118.},
            {-600.,2520.,124.},{-1420.,2180.,110.},{-1580.,-540.,122.},{-1620.,560.,112.},{-2230.,-470.,104.},{1010.,-2160.,108.},{470.,-1640.,100.},
            {-130.,-2260.,116.},{2010.,-690.,98.},{1960.,780.,96.}};
        static constexpr FTuft Shards[]={{-200.,-1720.,38.},{-80.,-1400.,30.},{10.,-1740.,26.},{-310.,-1330.,34.},{1010.,-1900.,40.},{960.,-2320.,34.},
            {430.,-1560.,30.},{1700.,-930.,36.},{1950.,-1080.,30.},{1720.,1120.,34.},{1960.,950.,28.},{-430.,-740.,30.},{1180.,1480.,32.},{1480.,-1180.,34.},
            {-900.,2320.,30.},{120.,1740.,32.}};
        static constexpr FTuft Posies[]={{-300.,-560.,70.},{-296.,300.,60.},{-292.,-130.,44.},{1090.,-1450.,75.},{900.,-1960.,70.},{440.,2330.,80.},
            {-1290.,2230.,55.},{-1640.,-300.,60.},{2030.,560.,60.}};
        int Key=3400;
        for(const FTuft& Tuft:Ferns)Fern(V(Tuft.X,Tuft.Y,-4.),Tuft.Size,6,VineGreen,Key+=127);
        for(const FTuft& Tuft:Shards)Scree(V(Tuft.X,Tuft.Y,0.),Tuft.Size,JadeWork,Key+=61);
        for(const FTuft& Tuft:Posies)Posy(V(Tuft.X,Tuft.Y,0.),Tuft.Size,5,15.,5,PetalLit,PetalDeep,Ink(0xffd36a,.5f,0.f,.6f),Key+=47);
        Strew(V(640.,2330.,0.),430.,30,15.,PetalLit,PetalDim,Key+=1501);
        Strew(V(-560.,1180.,0.),380.,26,15.,PetalLit,PetalDim,Key+=1501);
        Strew(V(180.,-2280.,0.),330.,22,14.,PetalLit,PetalDim,Key+=1501);
    }
    void Sanctuary()
    {
        Warden();
        Court();
        Gate();
        Sentinel(V(1300.,1300.,0.),-.2,true,2400);
        Sentinel(V(1300.,-1300.,0.),.25,false,2440);
        Tangle();
        Fallen();
        Grove();
        // What is left of the spirit's light, by the signs that still hold it.
        Kit.Kindle(Rock,Kit.At(V(-270.,0.,265.)),18.,0x7dffcf);
        Kit.Kindle(Rock,Kit.At(V(-1645.,0.,320.)),20.,0x7dffcf);
        Kit.Kindle(Rock,Kit.At(V(-1250.,2375.,235.)),16.,0x7dffcf);
        Kit.Kindle(Rock,Kit.At(V(70.,-2435.,250.)),16.,0xffa3cc);
        // Behind the Warden's back, through the arch of its left arm.
        Kit.Chest(V(-1760.,0.,0.),UE_DOUBLE_PI);
        Kit.Walk({V(3400.,0.,0.),V(1850.,0.,0.),V(650.,0.,0.),V(-150.,800.,0.),V(-700.,1060.,0.),V(-1250.,1085.,0.),V(-1800.,880.,0.),V(-2150.,300.,0.),V(-1902.,0.,0.)});
        // By the crown of the fallen head.
        Kit.Chest(V(150.,-2540.,0.),atan2(-.8,.6));
        Kit.Walk({V(3380.,-700.,0.),V(2350.,-1650.,0.),V(1500.,-2400.,0.),V(760.,-2800.,0.),V(235.,-2654.,0.)});
        // Through the columns and under the petal.
        Kit.Chest(V(-1180.,2330.,0.),-.571);
        Kit.Walk({V(3350.,850.,0.),V(2500.,1250.,0.),V(1950.,1720.,0.),V(1100.,1830.,0.),V(500.,1900.,0.),V(-330.,1985.,0.),V(-780.,2085.,0.),V(-1061.,2253.,0.)});
    }

    // ---- The companion. A hand has come up through the soil with a tree in its palm. The
    // roots that spill over the rim and down to the ground make a small room round the wrist.
    void Moongate(double Stand)
    {
        const int Right=Kit.Panel(Part::Masonry),Left=Kit.Panel(Part::Masonry),Arch=Kit.Panel(Part::Masonry);
        Kit.RestOn(Arch,Right);
        Kit.RestOn(Arch,Left);
        for(int K=0;K<11;++K)
        {
            const int Id=K<3?Right:K>7?Left:Arch;
            const double A=(-26.+23.2*K)*Deg;
            const bool Level=FMath::Abs(sin(A))>.70711;
            const V Spot(Stand,388.*cos(A),172.+388.*sin(A)),Half=Level?V(54.,79.,58.):V(54.,58.,79.);
            const Q Turned=Pose(0.,0.,Level?A-.5*UE_DOUBLE_PI:cos(A)>0.?A:A-UE_DOUBLE_PI);
            Kit.Block(Id,Spot,Half,Turned);
            Easel=Id;
            Block(Spot,Half,Turned,K%3==1?RoseWork:JadeWork,4500+K,12.,K%2?-.04:.03,K%3==1?.6:0.);
        }
        Easel=Arch;
        Glyph(FTablet{V(Stand+54.5,0.,560.),V::ForwardVector,V::UpVector,48.},0,SpiritWork);
        // The vines follow the round of the arch in three short lengths.
        for(int K=0;K<3;++K)
        {
            const double From=(56.+23.*K)*Deg,To=From+22.*Deg;
            Curtain(V(Stand+30.,346.*cos(From),172.+346.*sin(From)),V(Stand+30.,346.*cos(To),172.+346.*sin(To)),V::ForwardVector,2,45.,150.,VineGreen,PetalDeep,4530+K*7);
        }
        Easel=Rock;
    }
    void Offering()
    {
        const TArray<V> Arm{V(60.,-40.,-90.),V(20.,-18.,180.),V(0.,0.,400.),V(0.,0.,560.)};
        // Four fingers and a thumb: where each stands on the rim and how far it reaches.
        static constexpr double Bearings[]={62.,104.,146.,188.,-48.},Lengths[]={.94,1.05,1.,.5,.88};
        Mass(V(14.,-12.,250.),V(204.,204.,340.));
        Mass(V(14.,-12.,250.),V(204.,204.,340.),Spin(.25*UE_DOUBLE_PI));
        Mass(V(0.,0.,690.),V(350.,350.,98.),Spin(.3));
        TArray<V> Fingers[5];
        for(int K=0;K<5;++K)
        {
            const V Way=Ray(Bearings[K]*Deg);
            const double Long=Lengths[K];
            TArray<V>& Path=Fingers[K];
            if(K==3)Path={Way*350.+Lift(700.),Way*448.+Lift(850.),Way*500.+Lift(990.)};
            else if(K==4)Path={Way*340.+Lift(690.),Way*540.+Lift(810.),Way*592.+Lift(985.),Way*462.+Lift(1185.)};
            else Path={Way*346.+Lift(700.),Way*502.+Lift(700.+275.*Long),Way*474.+Lift(700.+530.*Long),Way*268.+Lift(700.+742.*Long)};
            Bone(Path[0],Path[1],78.);
            Bone(Path[1],Path.Last(),K==3?72.:66.);
        }
        // The rest of the little finger lies by the path.
        const TArray<V> Lost{V(255.,-705.,58.),V(420.,-770.,74.),V(590.,-815.,56.),V(700.,-835.,30.)};
        Bone(Lost[0],Lost[2],66.);
        Mass(V(-20.,8.,860.),V(34.,34.,130.));
        static constexpr double Runners[]={15.,83.,125.,228.,283.};
        for(double Bearing:Runners)Bone(Ray(Bearing*Deg)*514.,Ray(Bearing*Deg)*508.+Lift(620.),20.);

        Moongate(1250.);
        Stele(V(760.,-1010.,0.),Pose(-.12,-.05,.04),340.,4,RoseWork,4600);
        Stele(V(-420.,-1220.,0.),Pose(-1.7,.05,-.05),420.,1,GoldWork,4610);
        Stele(V(-1360.,-330.,0.),Pose(UE_DOUBLE_PI+.2,-.06,-.03),300.,5,RoseWork,4620);
        Stele(V(-860.,1190.,0.),Pose(1.9,-.04,.06),380.,3,SpiritWork,4630);
        Cover({{V(960.,-420.,36.),V(92.,64.,66.),.7,.06,.05},{V(330.,1300.,36.),V(104.,60.,64.),-.3,-.07,.04},{V(-1010.,-800.,34.),V(80.,72.,64.),.4,.05,-.08}},JadeWork,4640);
        Kit.Kindle(Rock,Kit.At(V(-345.,130.,345.)),18.,0x7dffcf);
        Kit.Kindle(Rock,Kit.At(V(170.,20.,905.)),22.,0xffa3cc);
        // Behind the wrist, under the palm.
        Kit.Chest(V(-470.,0.,0.),UE_DOUBLE_PI);
        Kit.Walk({V(2080.,0.,0.),V(1250.,0.,0.),V(820.,420.,0.),V(240.,960.,0.),V(-520.,820.,0.),V(-880.,330.,0.),V(-612.,0.,0.)});
        if(!Ornate)return;

        // How far the wrist reaches at each place. The two ropes of the cuff lie on it, and one
        // joint runs round it where the palm was set on.
        auto Reach=[&](double U,double W)
        {
            const double Worn=.016*Mottle(V(9.*U,3.*cos(Tau*W),3.*sin(Tau*W)),1.);
            return FMath::Lerp(262.,206.,U)*Rim(Tau*W,1.,1.,2.7).Size()*(1.+.03*sin(9.*U)+.03*cos(3.*Tau*W+7.*U)+Worn);
        };
        static constexpr double Courses[]={0.,.16,.28,.38,.47,.55,.62,.688,.7,.712,.78,.85,.92,1.};
        Limb(Arm,V::ForwardVector,Courses,32,0,.45,JadeWork,[&](double U,double W)
        {
            const double Off=FMath::Abs(U-.7);
            return FKnot{V(Reach(U,W)-(Off<.005?12.:0.),0.,0.),(Off<.005?-.34:Off<.015?.07:0.)+.03*sin(14.*U+4.*Tau*W)};
        });
        // The palm. Its radius and height climb from the wrist over the rim and down to the
        // bed of the tree. Sinews fan up the outside to a knuckle under every finger, the ball
        // of the thumb is the broadest, and the skin between them sags like webbing.
        const V Cup[]={V(205.,505.,0.),V(262.,572.,0.),V(372.,640.,0.),V(436.,712.,0.),V(446.,768.,0.),V(408.,784.,0.),V(330.,748.,0.),V(170.,716.,0.),V(0.,708.,0.)};
        static constexpr double Climbs[]={0.,.06,.125,.19,.25,.31,.375,.435,.49,.54,.59,.65,.75,.875,1.};
        constexpr int Rise=int(UE_ARRAY_COUNT(Climbs))-1,Girdle=50;
        Weave(Rise,Girdle,ShutTip,.5,JadeWork,[&](int R,int K)
        {
            const double U=Climbs[R],A=Tau*K/Girdle;
            const V Row=Along(Cup,U),Way=Ray(A);
            double Knuckle=0.,Sinew=0.;
            for(int J=0;J<5;++J)
            {
                const double Off=2.*sin(.5*(A-Bearings[J]*Deg)),Ball=J==4?1.35:1.;
                Knuckle=FMath::Max(Knuckle,Bump(Off,.3*Ball));
                Sinew=FMath::Max(Sinew,Bump(Off,.13*Ball));
            }
            const double Outside=Soft(.04,.22,U)*(1.-Soft(.55,.68,U)),Brim=Bump(U-.54,.075);
            const V P=Way*(Row.X*(1.+Outside*(.09*Knuckle+.035*Sinew-.03)))+Lift(Row.Y+Soft(.2,.42,U)*(1.-Soft(.6,.76,U))*(48.*Knuckle-26.));
            return FKnot{P+Way*(R<Rise?9.*Mottle(P,180.)+4.*Mottle(P,70.):0.),
                Outside*(.13*Sinew+.12*Knuckle-.15)+.07*Brim-.1*Soft(.6,.72,U)};
        });
        for(int K=0;K<5;++K)
        {
            const V Way=Ray(Bearings[K]*Deg);
            Digit(Fingers[K],Way,K==4?96.:88.,K==3?76.:62.,K==3,true);
        }
        Torc(Fingers[1],Ray(Bearings[1]*Deg),.2,13.,18.,GoldWork,.05,24,[](double W){return 82.8*Phalanx(.2,W).X;});
        Torc(Fingers[4],Ray(Bearings[4]*Deg),.24,11.,15.,RoseWork,.06,24,[](double W){return 87.8*Phalanx(.24,W).X;});
        Digit(Lost,V(.2,.35,.9).GetSafeNormal(),78.,60.,false,true,true);

        // A cuff of signs round the wrist, between two ropes.
        const V Wrist(18.,-16.,205.);
        for(int K=0;K<12;++K)
        {
            const V Way=Ray(Tau*K/12.);
            const Q Turned=Spin(Tau*K/12.);
            Block(Wrist+Way*254.,V(25.,64.,66.),Turned,K%2?RoseWork:JadeWork,4700+K,9.,K%2?-.02:.04,K%2?.55:0.);
            if(K%2==0)Glyph(FTablet{Wrist+Way*279.5,Way,V::UpVector,49.},K/2,K==0 || K==6?SpiritWork:GoldWork);
        }
        for(double U:{.28,.5})Torc(Arm,V::ForwardVector,U,17.,36.,GoldWork,.04,44,[&](double W){return Reach(U,W);},.17);

        const V Stem(-20.,8.,725.);
        Tree({Stem-Lift(24.),V(20.,30.,880.),V(-50.,-10.,1050.),V(-10.,20.,1190.)},44.,
             {{V(50.,30.,1360.),285.},{V(215.,-170.,1230.),215.},{V(190.,220.,1200.),225.},{V(-130.,-220.,1270.),190.},{V(-160.,190.,1190.),185.},{V(70.,20.,1530.),205.}},
             FigWood,CherryBlow,PetalLit,PetalDim,4800);
        for(int K=0;K<5;++K)
        {
            const V Way=Ray(Runners[K]*Deg),Aside(-Way.Y,Way.X,0.);
            Bough({Stem+Lift(24.),Way*220.+Lift(772.),Way*448.+Lift(792.),Way*508.+Aside*12.+Lift(610.),Way*512.-Aside*14.+Lift(310.),Way*566.+Lift(90.),Way*665.+Aside*20.-Lift(18.)},
                  27.,12.,FigWood,4900+K,20,8);
        }
        for(int K=0;K<7;++K)
        {
            const double From=(-32.+52.*K)*Deg,To=From+34.*Deg;
            Curtain(Ray(From)*430.+Lift(716.),Ray(To)*430.+Lift(716.),Ray(.5*(From+To)),3,90.,340.,VineGreen,K%2?PetalDeep:PetalLit,4920+K*7);
        }
        Curtain(Fingers[2][1]-Lift(20.)-Ray(1.05)*60.,Fingers[2][1]-Lift(20.)+Ray(1.05)*60.,Ray(146.*Deg),3,120.,300.,VineGreen,PetalLit,4990);

        // The paving that it broke when it came up. There is bare soil under the cache.
        for(int K=0;K<13;++K)
        {
            if(K==6 || K==7)continue;
            const double A=Tau*(K+Chance(5000+K,-.15,.15))/13.,Near=318.+Chance(5020+K,-8.,14.),Far=Chance(5040+K,430.,520.),Half=Chance(5060+K,.17,.215);
            const V Loop[]={Ray(A-Half)*Near,Ray(A-Half)*Far,Ray(A)*(1.03*Far),Ray(A+Half)*Far,Ray(A+Half)*Near};
            Flag(Loop,K%4==1?RoseWork:JadeWork,Chance(5080+K,-.1,.07),K%4==1?.7:0.);
        }
        for(int K=0;K<9;++K)
        {
            const double X=690.+132.*K,Low=Chance(5100+K,-128.,-86.),High=Chance(5120+K,84.,130.),Skew=Chance(5140+K,-14.,14.);
            const V Loop[]={V(X-58.,Low,0.),V(X+58.+Skew,Low,0.),V(X+58.,High,0.),V(X-58.+Skew,High,0.)};
            Flag(Loop,JadeWork,Chance(5160+K,-.1,.07));
        }
        struct FTuft{double X,Y,Size;};
        static constexpr FTuft Ferns[]={{330.,-250.,96.},{-90.,-560.,112.},{-310.,560.,104.},{880.,-930.,100.},{-520.,-1090.,112.},{1190.,560.,96.},{-980.,1080.,108.},{420.,1180.,92.}};
        static constexpr FTuft Shards[]={{230.,-560.,36.},{160.,-900.,28.},{760.,-690.,32.},{1130.,-560.,34.},{1370.,520.,28.},{-280.,-420.,30.},{-1200.,-480.,32.},{-700.,1290.,30.},{560.,210.,26.}};
        static constexpr FTuft Posies[]={{380.,130.,60.},{-420.,-330.,55.},{660.,-930.,60.},{-1290.,-190.,55.},{180.,-640.,60.}};
        int Key=5200;
        for(const FTuft& Tuft:Ferns)Fern(V(Tuft.X,Tuft.Y,-4.),Tuft.Size,6,VineGreen,Key+=127);
        for(const FTuft& Tuft:Shards)Scree(V(Tuft.X,Tuft.Y,0.),Tuft.Size,JadeWork,Key+=61);
        for(const FTuft& Tuft:Posies)Posy(V(Tuft.X,Tuft.Y,0.),Tuft.Size,5,15.,5,PetalLit,PetalDeep,Ink(0xffd36a,.5f,0.f,.6f),Key+=47);
        Strew(V(140.,0.,0.),760.,46,15.,PetalLit,PetalDim,Key+=1501);
    }
};

// ==== Moonlit Marsh. Violet shell, jade hide, pearl and lamplight, and nothing is square.

const FOchre ShellStone(0x2a2150,0x7063a8,0xb7a8de,0xf4eaff),TealMoss(0x12383f,0x1e7b73,0x58c4a4,0xc4f5cf);
const FOchre LilacLight(0x5b3fc4,0x9a78ff,0xcbb4ff,0xf4ecff,1.5),AmberLight(0xc8641a,0xffa63a,0xffd07a,0xfff2c8,2.2);
const FOchre Nacre(0xb982b6,0xf3c0dd,0xbdeeea,0xfffaf2,.5),LotusPaint(0x7d3a86,0xdb82c4,0xffc4e4,0xfff3ee,.25);
const FOchre CrocHide(0x142c39,0x2b6f72,0x79c5ae,0xdff8dd),Ivory(0x6b5a74,0xd6c3b2,0xffefd2,0xfffbf2);
const FOchre MangroveBark(0x2c1842,0x6f3d90,0xb073cb,0xe9bdf0),TealLeaf(0x10404f,0x1c8785,0x5bd4b2,0xc9ffdb);
const FOchre LilyPad(0x1b3a52,0x2a7d78,0x6ccf9c,0xe4a4d8),MoonCap(0x3b44c4,0x5c97ff,0x9ae6ff,0xf0ffff,1.3);
const FStuff CoilWork{ShellStone,LilacLight,TealMoss,.42,.8,.3,0.},LilyWork{ShellStone,LotusPaint,TealMoss,.34,.8,.4,0.};
const FStuff PearlWork{Nacre,LilacLight,TealMoss,-1.,.2,.2,.1},EmberWork{ShellStone,AmberLight,TealMoss,.2,.8,.25,0.};
const FStuff CrocWork{CrocHide,LotusPaint,TealMoss,.44,.8,.4,0.},FangWork{Ivory,Ivory,TealMoss,-.1,.45,.45,0.};
const FStuff RootWood{MangroveBark,LilacLight,TealMoss,.3,.74,.4,0.},MarshLeaf{TealLeaf,TealLeaf,TealLeaf,-1.,.72,.72,0.};
const FStuff LotusBloom{LotusPaint,LotusPaint,LotusPaint,-1.,.5,.5,0.},PadSkin{LilyPad,LilyPad,LilyPad,-1.,.4,.4,0.};
const FStuff CapSkin{MoonCap,MoonCap,MoonCap,-1.,.4,.4,0.};
const Ink LeafLit(0x7df0c4,.6f,0.f,.25f),LeafDim(0x2a9c94,.66f),Spark(0xffc04a,.5f,0.f,2.4f);
const Ink Pond(0x1a1a52,.07f,.25f,.22f),PondRim(0x5a4fb8,.16f,.1f,.5f);

// An open coil in an upright plane. A bearing in radians climbs along the shell from its
// mouth to its eye, and every length shrinks by the same share for each radian.
struct FCoil
{
    V Heart,Across,Out;
    double Reach,Girth,Mouth,Shrink,Seam;

    double Scale(double A) const {return exp(-Shrink*(A-Mouth));}
    V At(double A) const {return Heart+(Across*cos(A)+(Out^Across)*sin(A))*(Reach*Scale(A));}
    V Run(double A) const
    {
        return (Across*(-sin(A)-Shrink*cos(A))+(Out^Across)*(cos(A)-Shrink*sin(A))).GetSafeNormal();
    }
    // Round the tube W is 0 toward the eye, a quarter toward Out and a half along the keel.
    V Away(double A,double W) const {return (Out^Run(A))*cos(Tau*W)+Out*sin(Tau*W);}
    V Skin(double A,double W,double Ribs,double Proud=0.) const
    {
        const double Rib=pow(.5+.5*cos(Ribs*(A-Seam)),1.4)*(.3+.7*Soft(-.9,.5,-cos(Tau*W)));
        const V Spot=Rim(Tau*W,1.,.9,2.2)*(Girth*Scale(A)*(.95+.11*Rib+.05*Bump(W-.5,.05)));
        return At(A)+(Out^Run(A))*Spot.X+Out*Spot.Y+Away(A,W)*Proud;
    }
};

struct FMoonMarsh:FMason
{
    using FMason::FMason;

    // The ruin with the hatchling is small, and all that grows and floats there is seen from
    // close by, so it is drawn rounder. The great shell has several times as much of it, and
    // all of that has to fit into one batch.
    bool Snug=false;

    // One stretch of a hollow shell in rows and columns. Cells that are Gone have broken
    // away. Cells that are Lined also show the inner wall, and every break has a rim. The
    // rows of a turret climb like a stair, and Lead is how many of them make one turn.
    template<class TSkin,class TGone,class TLined>
    void Husk(int Rows,int Cols,int Lead,const FStuff& Stuff,TSkin Skin,TGone Gone,TLined Lined)
    {
        if(!Ornate)return;
        FCast Outer,Inner;
        const int Count=(Rows+1)*Cols;
        for(int R=0;R<=Rows;++R)for(int K=0;K<Cols;++K)Outer.Knots.Add(Skin(R,K,false));
        for(int R=0;R<=Rows;++R)for(int K=0;K<Cols;++K)Inner.Knots.Add(Skin(R,K,true));
        auto Lap=[&](int& R,int& K)
        {
            if(K<0){K+=Cols;R-=Lead;}
            else if(K>=Cols){K-=Cols;R+=Lead;}
        };
        auto Id=[&](int R,int K){Lap(R,K);return FMath::Clamp(R,0,Rows)*Cols+K;};
        auto Open=[&](int R,int K){Lap(R,K);return R>=0 && R<Rows && Gone(R,K);};
        // A break never runs straight, so its corners wander a little along the wall.
        for(int R=0;R<=Rows;++R)
        for(int K=0;K<Cols;++K)
        {
            const int Holes=int(Open(R,K))+int(Open(R-1,K))+int(Open(R,K-1))+int(Open(R-1,K-1));
            if(Holes==0 || Holes==4)continue;
            const V Drift=(Outer.Knots[Id(R,K+1)].P-Outer.Knots[Id(R,K-1)].P)*Chance(R*97+K,-.15,.15)
                         +(Outer.Knots[Id(R+1,K)].P-Outer.Knots[Id(R-1,K)].P)*Chance(R*89+K+5000,-.15,.15);
            Outer.Knots[Id(R,K)].P+=Drift;
            Inner.Knots[Id(R,K)].P+=Drift;
        }
        for(int J=0;J<Count;++J)Inner.Knots.Add(FKnot{Outer.Knots[J].P,.18,0.,1.});
        for(int R=0;R<Rows;++R)
        for(int K=0;K<Cols;++K)
        {
            if(Open(R,K))continue;
            const int A=Id(R,K),B=Id(R,K+1),D=Id(R+1,K+1),E=Id(R+1,K);
            Outer.Quad(A,B,D,E);
            if(Lined(R,K))Inner.Quad(B,A,E,D);
            if(Open(R-1,K))Inner.Quad(A,B,Count+B,Count+A);
            if(Open(R+1,K))Inner.Quad(Count+E,Count+D,D,E);
            if(Open(R,K+1))Inner.Quad(B,D,Count+D,Count+B);
            if(Open(R,K-1))Inner.Quad(E,A,Count+A,Count+E);
        }
        Lay(Outer,.55,Stuff);
        Lay(Inner,.6,PearlWork);
    }
    // Rings of petals round a heart. Flat ones are cut in stone, and with a Cup they are
    // flowers on the water. Each petal is a soft spoon with a low rib. It is dark in the
    // throat and pales all the way to its tip. One that is small or Far off does without the
    // ring that its heart hides. It also gets by with a single row to a petal, unless it is
    // Snug.
    void Lily(V At,V Out,V Rise,double Size,double Cup,const FStuff& Stuff,const FStuff& Heart,bool Far=false)
    {
        if(!Ornate)return;
        constexpr double Trim=.9;
        const V Across=Rise^Out;
        const bool Small=Far || Size<45.,Spare=Far || (Small && !Snug);
        // How far out a row lies, its breadth, the height of its rib and of its edges, how much
        // of the cup it takes there, and its shade. The first is the only one of a spare petal.
        static constexpr double Rows[][6]={{.63,1.,.115,.01,.42,.0},{.44,.74,.105,.02,.19,-.14},{.78,.76,.095,.02,.62,.1}};
        FCast Cast;
        for(int Ring=0;Ring<(Small?2:3);++Ring)
        {
            const int Count=10-2*Ring;
            const double Long=Size*(1.-.27*Ring),Low=Size*.11*Ring,Half=.34*Tau/Count,Lifted=Cup*(1.+.5*Ring);
            for(int K=0;K<Count;++K)
            {
                const double A=Tau*(K+.5*(Ring%2))/Count;
                auto Spot=[&](double Turn,double R,double Up){return At+(Across*cos(A+Turn)+Rise*sin(A+Turn))*(Long*R)+Out*(Low+Size*Up);};
                const int Throat=Cast.Knots.Add(FKnot{Spot(0.,.18,0.),-.34,Trim,.7});
                int Behind=INDEX_NONE;
                for(int J=Spare?0:1;J<(Spare?1:3);++J)
                {
                    const double* Row=Rows[J];
                    const int Here=Cast.Knots.Num();
                    for(int Hand=-1;Hand<2;++Hand)
                        Cast.Knots.Add(FKnot{Spot(Hand*Half*Row[1],Row[0],(Hand?Row[3]:Row[2])+Row[4]*Lifted),Row[5]+(Hand?.02:.07),Trim,.7});
                    if(Behind==INDEX_NONE){Cast.Tri(Throat,Here,Here+1);Cast.Tri(Throat,Here+1,Here+2);}
                    else{Cast.Quad(Behind,Here,Here+1,Behind+1);Cast.Quad(Behind+1,Here+1,Here+2,Behind+2);}
                    Behind=Here;
                }
                const int Tip=Cast.Knots.Add(FKnot{Spot(0.,1.,.03+Lifted),.24,Trim,.7});
                Cast.Tri(Behind,Tip,Behind+1);
                Cast.Tri(Behind+1,Tip,Behind+2);
            }
        }
        Lay(Cast,.3,Stuff);
        Boss(At+Out*(.22*Size),Out,Rise,.17*Size,.17*Size,.22*Size,Heart,.12,1.,Spare?8:Small?10:14,Spare?2:3);
    }
    // A leaf that floats. Its rim is turned up and goes round in five waves, with a vein out to
    // the crest of each.
    void Pad(V At,double Size,double Turn)
    {
        if(!Ornate)return;
        const int Count=Snug?20:10;
        FCast Cast;
        Cast.Knots.Add(FKnot{At,-.16});
        for(int J=0;J<=Count;++J)
        {
            const double A=Turn+Tau*(.03+.94*J/Count),Wave=cos(5.*Tau*J/Count);
            Cast.Knots.Add(FKnot{At+Ray(A)*(.84*Size)+Lift(.012*Size),.045+.075*Wave});
            Cast.Knots.Add(FKnot{At+Ray(A)*(Size*(.995+.025*Wave))+Lift((.0675+.0175*Wave)*Size),.3025+.0375*Wave});
            if(!J)continue;
            const int Here=1+2*J;
            Cast.Tri(0,Here-2,Here);
            Cast.Quad(Here-2,Here-1,Here+1,Here);
        }
        Lay(Cast,.3,PadSkin);
    }
    // Still water, no deeper than a pane of glass, with pads and lotus on it.
    void Pool(V Centre,double Long,double Broad,double Yaw,int Pads,int Flowers,int Key)
    {
        if(!Ornate)return;
        auto& Into=Mesh();
        const int Count=Snug?60:40;
        auto Edge=[&](double A,double Share,double Z)
        {
            const double Wave=Share*(1.+.09*sin(3.*A+Key)+.06*sin(5.*A+2.*Key));
            return Centre+Spin(Yaw).RotateVector(V(Long*cos(A),Broad*sin(A),0.)*Wave)+Lift(Z);
        };
        const int Base=Into.P.Num();
        Put(Into,Centre+Lift(1.8),V::UpVector,Pond);
        for(int J=0;J<=Count;++J)
        {
            const double A=Tau*J/Count;
            Put(Into,Edge(A,.93,1.8),V::UpVector,Pond);
            Put(Into,Edge(A,1.,.9),V::UpVector,PondRim);
            if(!J)continue;
            const int Here=Base+1+2*J;
            Into.Tri(Base,Here,Here-2);
            Into.Tri(Here-2,Here+1,Here-1);
            Into.Tri(Here-2,Here,Here+1);
        }
        for(int K=0;K<Pads;++K)
            Pad(Edge(Tau*Chance(Key+K),.86*FMath::Sqrt(Chance(Key+K+40,.08,1.)),3.+.7*(K%4)),Chance(Key+K+80,24.,58.),Tau*Chance(Key+K+120));
        for(int K=0;K<Flowers;++K)
            Lily(Edge(Tau*(K+Chance(Key+K+160,.1,.9))/Flowers,Chance(Key+K+200,.25,.8),6.),V::UpVector,Ray(Tau*Chance(Key+K+240)),
                 Chance(Key+K+280,24.,40.),.5,LotusBloom,EmberWork);
    }
    // A tooth, a claw or a spine. It swells out of a stained collar, has a keen edge fore and
    // aft, and bends on its way to a tip that is worn just short of sharp. One that is Far
    // off keeps the bend and drops the rest.
    void Fang(V Root,V Tip,V Bend,double Thick,const FStuff& Stuff,int Cols=8,bool Far=false)
    {
        if(!Ornate)return;
        static constexpr double Close[]={0.,.07,.22,.47,.73,.92,1.},Plain[]={0.,.14,.5,.85,1.};
        Limb({Root,(Root+Tip)*.5+Bend,Tip},Bend,Far?TConstArrayView<double>(Plain):TConstArrayView<double>(Close),Cols,ShutTip,.5,Stuff,[&](double U,double W)
        {
            const double Keen=Far?0.:pow(FMath::Abs(cos(Tau*W)),5.)*Soft(.04,.3,U),Collar=Bump(U-.06,.07);
            return FKnot{V(Thick*(1.-.3*U-.5*U*U)*(1.+.11*Keen+.12*Collar),0.,0.),.24*U-.06-.26*(1.-Soft(0.,.2,U))+.08*Keen};
        });
    }
    // A plate that stands along a back, thick at the root and bent over by Lean. A ridge runs
    // up either face of it to the point.
    void Blade(V Root,V Way,V Out,double Long,double Broad,double Thick,V Lean,const FStuff& Stuff,double Trim=0.,bool Far=false)
    {
        if(!Ornate)return;
        const V Side=(Out^Way).GetSafeNormal();
        static constexpr double Lateral[]={1.,.55,0.,-.55,-1.,-.55,0.,.55},Height[]={0.,.66,1.15,.66,0.,-.66,-1.15,-.66};
        const int Rows=Far?3:6;
        Weave(Rows,8,ShutTip,.62,Stuff,[&](int R,int K)
        {
            const double U=Hasten(double(R)/Rows,1.25),Taper=R==Rows?0.:pow(1.-U,.62);
            const bool Brink=K%4==0,Ridge=K%4==2;
            return FKnot{Root+Way*(Long*U)+Lean*(U*U)+(Side*(Lateral[K]*Broad)+Out*(Height[K]*Thick))*Taper,
                         (Brink?.13:Ridge?.05:-.1)+.12*U-.16*(1.-Soft(0.,.3,U)),Brink?0.:Trim*(1.-U)};
        });
    }
    // Fireflies. Each is two upright diamonds. The wind moves the top corners a little more
    // than the bottom ones, so every gust that passes folds a light shut and opens it again.
    void Fireflies(V Around,V Spread,int Count,int Key)
    {
        if(!Ornate)return;
        auto& Into=Kit.Ribbon(Easel);
        for(int K=0;K<Count;++K)
        {
            const V At=Around+Spread*V(Chance(Key+K,-1.,1.),Chance(Key+K+100,-1.,1.),Chance(Key+K+200,-1.,1.));
            const double Size=Chance(Key+K+300,3.2,5.4),Slack=Chance(Key+K+400,2.,4.),Turn=Tau*Chance(Key+K+500);
            for(int J=0;J<2;++J)
            {
                const V Side=Ray(Turn+.25*Tau*J)*(.62*Size),Look=Ray(Turn+.25*Tau*J-.25*Tau);
                const int Base=Into.P.Num();
                Put(Into,At-Side,Look,Spark);Put(Into,At+Side,Look,Spark);
                Put(Into,At+Lift(Size),Look,Spark);Put(Into,At-Lift(Size),Look,Spark);
                Into.Tri(Base,Base+2,Base+1);Into.Tri(Base,Base+1,Base+3);
                Into.UV[Base].X=Into.UV[Base+1].X=Slack;
                Into.UV[Base+2].X=Slack+.3;
                Into.UV[Base+3].X=Slack-.3;
            }
        }
    }
    // Rushes at the edge of the water. They are cloth, so they bow in the wind.
    void Rushes(V Around,double Spread,int Count,double High,int Key)
    {
        if(!Ornate)return;
        auto& Into=Kit.Ribbon(Easel);
        for(int K=0;K<Count;++K)
        {
            const V Foot=Around+Ray(Tau*Chance(Key+K))*(Spread*FMath::Sqrt(Chance(Key+K+60)))-Lift(6.);
            const double Tall=High*Chance(Key+K+120,.6,1.1),Turn=Tau*Chance(Key+K+180);
            const V Tip=Foot+Ray(Turn)*(.26*Tall)+Lift(Tall);
            const int First=Into.P.Num();
            Leaf(Into,Foot,Tip,Ray(Turn),Chance(Key+K+240,4.5,8.),Ink(TealLeaf.At(.78),.6f),Ink(TealLeaf.At(.4),.66f));
            for(int I=First;I<Into.P.Num();++I)Into.UV[I].X=Give[I-First];
        }
    }
    void Glowcap(V Foot,double High,double Wide,int Key)
    {
        if(!Ornate)return;
        const V Way=Ray(Tau*Chance(Key)),Top=Foot+Way*(.22*High)+Lift(High),Up=(V::UpVector+Way*.3).GetSafeNormal();
        Limb({Foot-Lift(8.),Foot+Way*(.02*High)+Lift(.5*High),Top+Up*(.25*Wide)},V::ForwardVector,3,Snug?8:6,0,.2,PearlWork,[&](double U,double)
        {
            return FKnot{V(Wide*(.2-.1*U+.05*Bump(U-.12,.12)),0.,0.),-.25+.2*U};
        });
        // Gills run out to a bright rim that rolls over into a smooth crown. They go in pairs of
        // light and dark, so there is always an even number of columns.
        const V Side=(Up^V::ForwardVector).GetSafeNormal();
        const int Cols=Snug?2*FMath::DivideAndRoundUp(Chords(Wide,1.,.7),2):12;
        Weave(5,Cols,ShutTip,.3,CapSkin,[&](int R,int K)
        {
            static constexpr double Reach[]={.2,.9,1.,.88,.52,0.},Height[]={.02,-.12,-.05,.25,.55,.66},Shades[]={-.32,-.14,.26,.03,.0,.1};
            const double A=Tau*K/Cols;
            return FKnot{Top+(Side*cos(A)+(Up^Side)*sin(A))*(Wide*Reach[R])+Up*(Wide*Height[R]),Shades[R]+(R<2?K%2?.08:-.06:0.)};
        });
    }
    // A mangrove on stilts. Its legs are solid where a body can meet them. The leg numbered
    // Gap was never there, so that is the way in.
    void Mangrove(V Foot,double High,double Spread,int Legs,int Gap,double Turn,V Fork,std::initializer_list<FCrown> Crowns,int Key)
    {
        for(int K=0;K<Legs;++K)
        {
            const V Way=Ray(Turn+Tau*K/Legs);
            if(K!=Gap)Bone(Foot+Way*(.75*Spread)+Lift(.7*High),Foot+Way*(1.02*Spread),.044*Spread);
        }
        Mass(FMath::Lerp(Foot+Lift(High),Fork,.4),V(.1*Spread,.1*Spread,.55*(Fork.Z-High)));
        if(!Ornate)return;
        // Where the path runs in between the legs, they have as many sides as it takes to show all
        // three cords of their bark.
        const int Round=Snug?12:8;
        for(int K=0;K<Legs;++K)
        {
            if(K==Gap)continue;
            const V Way=Ray(Turn+Tau*K/Legs),Aside=V(-Way.Y,Way.X,0.)*(K%2?1.:-1.),Hip=Foot+Lift(High);
            const V Knee=Foot+Way*(.74*Spread)+Lift(High*Chance(Key+K,.66,.78));
            Bough({Hip+Lift(.2*High)+Way*8.,Hip+Way*(.36*Spread)+Lift(.02*High),Knee,Foot+Way*(.93*Spread)+Lift(.3*High),Foot+Way*(1.08*Spread)-Lift(18.)},
                  .056*Spread,.026*Spread,RootWood,Key+K+20,12,Round,0);
            // The prop grows out of the knee and starts inside it, so no end shows.
            Bough({Knee-Way*(.012*Spread),Foot+Way*(.86*Spread)+Aside*(.2*Spread)+Lift(.42*High),Foot+Way*(.98*Spread)+Aside*(.36*Spread)-Lift(14.)},
                  .028*Spread,.014*Spread,RootWood,Key+K+40,6,3*Round/4,ShutFoot);
        }
        const V Hip=Foot+Lift(High-.06*Spread);
        Tree({Hip,FMath::Lerp(Hip,Fork,.5)+V(.05*Spread,-.06*Spread,0.),Fork},.13*Spread,Crowns,RootWood,MarshLeaf,LeafLit,LeafDim,Key+60,ShutFoot);
    }
    // A jar of fireflies that somebody has hung on a stick to mark the way.
    void Jar(V Foot,double Yaw,int Key)
    {
        const int Id=Kit.Panel(Part::Prop);
        const V Way=Ray(Yaw),Hook=Foot+Way*48.+Lift(204.);
        Kit.Block(Id,Foot+Lift(110.),V(9.,9.,122.),Spin(Yaw));
        Kit.Kindle(Id,Kit.At(Hook-Lift(34.)),15.,0xffb648);
        if(!Ornate)return;
        Easel=Id;
        Bough({Foot-Lift(12.),Foot-Way*6.+Lift(96.),Foot+Way*3.+Lift(204.),Foot+Way*30.+Lift(236.),Hook+Lift(14.)},8.5,3.5,RootWood,Key,16,12,ShutTip);
        // Round glass, brightest where the lights hover, under a stopper with a rolled lip. It
        // hangs at the height of the eye, and no ring of it turns by much more than the last. The
        // only hard edge is the one at its neck, where the stopper sits.
        constexpr int Cols=24,Rows=14,Neck=9;
        Weave(Rows,Cols,ShutFoot|ShutTip,.55,EmberWork,[&](int R,int K)
        {
            static constexpr double Reach[]={0.,9.2,12.4,14.5,15.5,15.6,14.9,13.2,10.9,9.2,10.6,11.1,10.5,8.4,0.},
                Height[]={-50.,-49.8,-48.3,-44.8,-40.,-34.5,-28.6,-23.,-18.7,-16.4,-15.7,-14.,-12.2,-10.1,-8.6};
            static constexpr double Cork[]={-.3,-.08,-.16,-.27,-.27};
            const bool Stopper=R>Neck;
            return FKnot{Hook+Ray(Tau*K/Cols)*Reach[R]+Lift(Height[R]),Stopper?Cork[R-Neck-1]:.02+.16*Bump(Height[R]+37.,11.),Stopper?0.:1.,1.};
        });
        // It hangs in a loop of wire.
        const V Aside(-Way.Y,Way.X,0.);
        Limb({Hook+Aside*10.4-Lift(13.),Hook+Aside*8.6-Lift(1.),Hook+Lift(12.),Hook-Aside*8.6-Lift(1.),Hook-Aside*10.4-Lift(13.)},Way,12,6,0,-.3,RootWood,[](double,double)
        {
            return FKnot{V(.9,0.,0.),.05};
        });
        Fireflies(Hook-Lift(20.),V(46.,46.,34.),5,Key+50);
        Easel=Rock;
    }
    // A twisted column of shell. Somebody raised these too, and they can fall again.
    void Spindle(V Foot,double High,bool Whole,int Key)
    {
        const int Id=Kit.Panel(Part::Masonry);
        Kit.Block(Id,Foot+Lift(.5*High-8.),V(46.,46.,.5*High+8.),Spin(Tau*Chance(Key)));
        if(!Ornate)return;
        Easel=Id;
        // Six cords wind up it. Each has a keen back, and the hollow between two is round.
        constexpr int Cols=18;
        const int Rows=FMath::Clamp(FMath::RoundToInt32(High/30.),8,16);
        Weave(Rows,Cols,ShutTip,.72,CoilWork,[&](int R,int K)
        {
            static constexpr double Cords[]={1.09,.9,.88},Shades[]={.12,-.1,-.16};
            const double U=double(R)/Rows,Climbed=FMath::Min(1.,R/(Rows-1.));
            const bool Raw=!Whole && R==Rows-1;
            const double Flare=1.+.42*exp(-Climbed*High/38.)+(Whole?.4*Soft(.86,1.,Climbed):0.);
            const V P=Foot+Ray(Tau*K/Cols+2.6*U)*(R==Rows?0.:(52.-9.*U)*Flare*Cords[K%3])
                +Lift(High*Climbed-(R==0?10.:0.)+(Raw?Chance(Key+K,-34.,12.):R==Rows?-14.:0.));
            return FKnot{P,Shades[K%3],K%3?0.:.5*U,Raw?1.:0.};
        });
        if(Whole)Boss(Foot+Lift(High-20.),V::UpVector,V::ForwardVector,44.,44.,62.,PearlWork,.05,.35,18,5);
        Easel=Rock;
    }
    // A standing stone cut to the shape of a lotus petal, with an open flower on its face.
    void Sepal(V Foot,double Yaw,double Dip,double High,double Broad,int Key)
    {
        const Q Turned=Pose(Yaw,Dip,Chance(Key,-.05,.05));
        const V Out=Turned.GetAxisX(),Rise=Turned.GetAxisZ(),Side=Out^Rise;
        Plank(Foot-Rise*20.,Foot+Rise*(.9*High),Out,.78*Broad,30.);
        // Broad across the face and slim through it, with a curl at the tip. A round, painted
        // rim runs all the way round, and veins climb the sunken face inside it.
        static constexpr double Lateral[]={1.,.955,.87,.77,.42,0.,-.42,-.77,-.87,-.955,-1.,-.87,-.45,0.,.45,.87};
        static constexpr double Depths[]={0.,.64,.97,.8,.88,.97,.88,.8,.97,.64,0.,-.68,-.94,-1.,-.94,-.68};
        static constexpr double Paints[]={.62,.9,.8,.12,0.,.06,0.,.12,.8,.9,.62,.25,0.,0.,0.,.25};
        constexpr int Rows=14;
        Weave(Rows,16,ShutTip,.6,LilyWork,[&](int R,int K)
        {
            const double Aside=FMath::Abs(Lateral[K]),Climbed=Hasten(double(R)/Rows,1.3),U=Climbed+.3*Aside*Climbed*(1.-Climbed);
            const double Full=R==Rows?0.:Broad*pow(FMath::Max(0.,sin(UE_DOUBLE_PI*(.2+.8*U))),.7),Slab=34.*(1.-.4*U)*FMath::Min(1.,2.2*Full/Broad);
            const bool Face=K>2 && K<8,Crest=K==1 || K==2 || K==8 || K==9;
            return FKnot{Foot+Rise*((High+30.)*U-30.)+Side*(Full*Lateral[K])+Out*(Slab*Depths[K]+(Face && K!=5?R%2?1.3:-1.:0.)+40.*U*U*U),
                (Crest?.12:K==3 || K==7?-.17:Face?R%2?.03:-.06:-.05)+.08*U,Paints[K]*(1.-.3*Soft(.6,1.,U))};
        });
        // The face climbs outward toward its curl, and the flower leans back with it.
        const double Slope=28./(High+30.);
        Lily(Foot+Rise*(.56*High)+Out*32.5,(Out-Rise*Slope).GetSafeNormal(),(Rise+Out*Slope).GetSafeNormal(),.62*Broad,0.,LilyWork,EmberWork);
    }

    // ---- The Drowned Coil. A shell as tall as a cliff stands in the marsh on its mouth and
    // its lowest turn. There is a room in the mouth and a way through between the turns.
    void Coil()
    {
        const V Across=V(.218,.976,0.).GetSafeNormal(),Fore=Across^V::UpVector;
        constexpr double Mouth=-.395,Low=Mouth-.37;
        constexpr int Cols=24;
        const FCoil Shell{V(-700.,-512.,1030.),Across,Fore,1950.,640.,Mouth,.1695,.025};
        const V Room(-321.,1186.,0.);

        // The wall of the room is a ring of slabs that lean with it. Seven of the eight sides
        // reach the soil and the eighth stops above the door.
        auto Meet=[&](double W,double Z)
        {
            double A=Low;
            while(A<0. && Shell.Skin(A,W,0.).Z<Z)A+=.01;
            return A;
        };
        for(int J=0;J<8;++J)
        {
            const double W=(4.5+3.*J)/Cols;
            Plank(Shell.Skin(Meet(W,J?-25.:480.),W,0.,-65.),Shell.Skin(-.22,W,0.,-65.),Shell.Away(-.32,W),.4*Shell.Girth,55.);
        }
        static constexpr double Joints[]={-.235,.31,.86,1.41,1.96,2.51,3.06,3.61,4.16,4.71,5.3,5.9,6.5,7.5,8.5,9.5};
        for(int J=0;J+1<int(UE_ARRAY_COUNT(Joints));++J)
            Bone(Shell.At(Joints[J]),Shell.At(Joints[J+1]),.8*Shell.Girth*Shell.Scale(.5*(Joints[J]+Joints[J+1])));
        Mass(Shell.Heart,V(90.,235.,235.),Facing(Fore));
        Kit.Kindle(Rock,Kit.At(Room+Lift(430.)),28.,0xcdb6ff);
        if(!Ornate)return;

        // A violet keel, twin nacre seams and a lip of lighter stone on the leading side of
        // each rib. The ribs sweep back on the flanks but meet on the keel under the spines.
        const FStuff Conch{FOchre(0x25183f,0x665199,0xb9a4e0,0xffe7ed),
                          FOchre(0x502391,0x9468ea,0xc8c1ff,0xf2fffb,1.3),TealMoss,.42,.69,.25,.07};
        auto Belt=[](int Count,std::initializer_list<double> Offs)
        {
            TArray<double> Round;
            for(int K=0;K<Count;++K)if(K%(Count/2)!=Count/4)Round.Add(double(K)/Count);
            for(double Flank:{.25,.75})for(double Off:Offs)Round.Add(Flank+Off);
            Round.Sort();
            return Round;
        };
        const TArray<double> Broad=Belt(Cols,{-.028,-.0115,.0115,.028}),Slim=Belt(24,{-.03,-.012,0.,.012,.03}),Least=Belt(16,{-.036,0.,.036});
        auto Knot=[&](double A,double W,double Rim0,double Ribs,bool In)
        {
            const double Angle=Tau*W,Heel=cos(Angle),Phase=Ribs*(A-Shell.Seam),Full=Shell.Girth*Shell.Scale(A);
            const double Flank=FMath::Abs(FMath::Abs(W-.5)-.25),Off=Flank/Rim0;
            const double Swing=sin(2.*Angle)*sin(2.*Angle)*(.8+.24*cos(3.*Angle+.7*sin(5.*A)));
            const double Rib=cos(Phase+Swing),Scallop=.5+.5*Rib;
            const double Edge=Bump(sin(.5*(Phase+Swing+.88)),.34),Groove=Bump(Off-1.,.27);
            const double Slope=.3+.7*Soft(-.9,.5,-Heel),Keel=Bump(W-.5,.044);
            const double Sweep=.11*Slope*(pow(Scallop,1.4)-pow(.5+.5*cos(Phase),1.4));
            const double Ripple=sin(2.*Phase+.7+Swing)*Scallop;
            if(In)
            {
                const V P=Shell.Skin(A,W,Ribs,Full*(-.095+Sweep+.007*Ripple));
                return FKnot{P,.055*Rib+.16*Mottle(P,190.)-.075+.06*Ripple,.15*Edge,1.};
            }
            const double Vein=Bump(Off,.56),Fleck=Bump(Off-2.1-.53*Rib,.53);
            const double Relief=Sweep+.012*Ripple+.023*Vein-.012*Groove+.009*Fleck+.018*Keel*Scallop;
            const V P=Shell.Skin(A,W,Ribs,Full*Relief);
            const double Shade=.145*Rib-.058+.088*Edge+.14*Keel-.17*Groove+.08*Fleck+.09*Mottle(P,122.);
            return FKnot{P,Shade,.95*Vein+.29*Fleck*Scallop+.1*Edge*(1.-Vein),Vein};
        };
        // Subdivide the old courses after testing the openings. Four new cells always
        // inherit one old cell's break, including the shared jamb of the door and light.
        constexpr double Step=UE_DOUBLE_PI/36.;
        TArray<double> Beds;
        Beds.Add(Low);
        for(int J=-18;J<16;++J)Beds.Add(Shell.Seam+Step*J/2.);
        for(int J=12;J<=99;++J)Beds.Add(Shell.Seam+Step*J/1.5);
        auto Middle=[&](int R,int K)
        {
            return Flat(.5*(Beds[R]+Beds[R+1]),.5*(Broad[K]+(K+1<Broad.Num()?Broad[K+1]:1.)));
        };
        auto HalfStep=[](const TArray<double>& Marks,int Index)
        {
            const int I=Index/2;
            if(!(Index&1))return Marks[I];
            return .5*(Marks[I]+(I+1<Marks.Num()?Marks[I+1]:1.));
        };
        Husk(2*(Beds.Num()-1),2*Broad.Num(),0,Conch,[&](int R,int K,bool In)
        {
            return Knot(HalfStep(Beds,R),HalfStep(Broad,K),.028,36.,In);
        },[&](int R,int K)
        {
            const Flat Cell=Middle(R/2,K/2);
            const int Post=FMath::FloorToInt32(Cols*Cell.Y+.01);
            if(Post>=3 && Post<=5 && Shell.Skin(Beds[R/2+1],double(Post)/Cols,0.).Z<(Post==4?470.:Post==3?430.:400.))return true;
            return FMath::Square(((Cell.X-Shell.Seam)/Step-27.1)/3.4)+FMath::Square((Cols*Cell.Y-7.1)/3.4)<1.;
        },[&](int R,int K)
        {
            const Flat Cell=Middle(R/2,K/2);
            const double Rib=(Cell.X-Shell.Seam)/Step;
            return Cell.X<-.212 || (Rib>19. && Rib<35. && Cols*Cell.Y<15.);
        });
        // The inner turns have broader ribs. Each has Turns of them, in Rows rows.
        auto Whorl=[&](double From,int Turns,int Rows,const TArray<double>& Round,double Rim0,int Shut)
        {
            Weave(Rows,Round.Num(),Shut,.38,Conch,[&](int R,int K)
            {
                const double A=From+Tau/24.*Turns*R/Rows;
                return (Shut&ShutTip) && R==Rows?FKnot{Shell.At(A)}:Knot(A,Round[K],Rim0,24.,false);
            });
        };
        const double Second=Shell.Seam+66.*Step,Third=Second+20.*Tau/24.,End=Third+15.*Tau/24.;
        Whorl(Second,20,100,Slim,.03,0);
        Whorl(Third,15,60,Least,.036,ShutTip);
        for(double A:{Second,Third})
        {
            // A pair of rolled rims meet around a rose-coloured suture.
            const double T=Shell.Girth*Shell.Scale(A);
            Weave(8,48,0,.32,LilyWork,[&](int R,int K)
            {
                static constexpr double AlongRim[]={-.16,-.13,-.095,-.064,-.03,.022,.066,.106,.15};
                static constexpr double Height[]={-.2,.02,.067,.08,.047,.108,.115,.072,-.21};
                static constexpr double Shade[]={-.3,-.15,.16,.05,-.25,.02,.17,-.05,-.3};
                const double W=K/48.,Knotwork=cos(12.*Tau*W);
                return FKnot{Shell.Skin(A,W,0.,T*Height[R]*(1.+.11*Knotwork))+Shell.Run(A)*(T*(AlongRim[R]+.013*sin(6.*Tau*W))),
                             Shade[R]+.06*Knotwork,R==4?.22:.89,.8};
            });
        }
        // The last chamber curls in to hold the pearl. Two little fingers of shell come up
        // over the edge of the orb, one on each face of the spiral.
        const V Arm=(Shell.At(End)-Shell.Heart).GetSafeNormal(),Hook=Fore^Arm;
        Loft(23,44,ShutFoot|ShutTip,.25,PearlWork,[&](double U,double W)
        {
            const double Turn=Tau*W,Angle=UE_DOUBLE_PI*U;
            const V P=Shell.Heart+((Across*cos(Turn)+V::UpVector*sin(Turn))*sin(Angle)-Fore*cos(Angle))*98.;
            const double Fire=Bump((P-Shell.Heart).Z+18.*sin(3.*Turn)-12.,22.)*sin(Angle);
            return FKnot{P,.05+.13*Fire+.09*Mottle(P,54.),.76-.55*Fire,1.};
        });
        Limb({Shell.At(End-.38),Shell.Heart+Arm*129.-Hook*18.,Shell.Heart+Arm*103.+Hook*17.,Shell.Heart+Arm*64.+Hook*46.},
             Fore,15,18,ShutFoot|ShutTip,.32,Conch,[&](double U,double W)
        {
            const double Fold=cos(Tau*5.*W+1.3*U);
            return FKnot{V((39.+6.*Fold)*(1.-.48*U*U),0.,0.),-.11+.14*U+.08*Fold,.4*Soft(.25,1.,Fold),1.};
        });
        for(double Hand:{-1.,1.})
        {
            const V Out=Fore*Hand;
            Limb({Shell.Heart+Arm*134.-Hook*23.,Shell.Heart+Arm*102.+Out*36.,Shell.Heart+Arm*76.+Out*63.+Hook*24.,
                  Shell.Heart+Arm*58.+Out*67.+Hook*44.},Out,12,12,ShutFoot|ShutTip,.35,LilyWork,[&](double U,double W)
            {
                return FKnot{V(24.*pow(1.-U,.62),0.,0.),.19*U+.12*cos(Tau*W),.24+.68*U,1.};
            });
        }

        // Waterlilies on round stones that are let into the shell, deep enough to close over the
        // hollows between its ribs. They follow the glowing line like beads.
        auto Medal=[&](V Seat,V Out,V Rise,double Size,bool Far)
        {
            const V Aside=Rise^Out;
            // A scalloped cup is sunk well below the troughs on either side of its rib.
            Weave(8,36,ShutFoot|ShutTip,.44,Conch,[&](int R,int K)
            {
                if(R==0)return FKnot{Seat-Out*(Size*(Far?.93:.59)),-.26};
                static constexpr double Reach[]={0.,.81,1.06,1.085,1.057,1.012,.956,.76,0.};
                static constexpr double Proud[]={0.,-.65,-.22,-.044,.032,.068,.021,-.012,.026};
                static constexpr double Shades[]={0.,-.25,-.12,-.19,.12,.18,-.16,-.22,-.1};
                const double A=Tau*K/36.,Rim0=Reach[R]*(1.+.022*cos(9.*A));
                const double Depth=!Far && R==1?-.34:Proud[R];
                return FKnot{Seat+(Aside*cos(A)+Rise*sin(A))*(Size*Rim0)+Out*(Size*Depth),Shades[R],R==5?.45:0.,.8};
            });
            // Two offset crowns, each spooned petal folded about its own luminous keel.
            for(int Tier=0;Tier<2;++Tier)for(int J=0;J<(Tier?6:9);++J)
            {
                const double A=Tau*(Tier?(J+.46)/6.:J/9.),Long=(Tier?.648:.969)+.023*sin(5.*A);
                Loft(5,Far?6:8,ShutFoot|ShutTip,.26,LilyWork,[&](double U,double W)
                {
                    const double Turn=A+.134*U*(Tier?-1.:1.),Sail=sin(.5*Tau*U),Rim0=cos(Tau*W);
                    const V Radial=Aside*cos(Turn)+Rise*sin(Turn),Tangent=Rise*cos(Turn)-Aside*sin(Turn);
                    const double Height=-.08+.082*Tier+.125*Soft(0.,.34,U)+.098*Sail+.036*U*U+Sail*(.052*sin(Tau*W)+.038*Rim0*Rim0);
                    const V P=Seat+(Radial*FMath::Lerp(.09,Long,U)+Tangent*(.14*Rim0*Sail)+Out*Height)*Size;
                    return FKnot{P,-.28+.5*U+.09*sin(Tau*W),.88+.1*Tier,1.};
                });
            }
            Boss(Seat,Out,Rise,.184*Size,.184*Size,.375*Size,EmberWork,.11,1.,18,5);
        };
        auto Flank=[&](double A,double W){Medal(Shell.Skin(A,W,0.,8.),Shell.Away(A,W),Shell.Run(A),.42*Shell.Girth*Shell.Scale(A),true);};
        for(double A:{.29,.87,1.56,3.1,3.74})Flank(A,.25);
        for(double A:{.29,1.56,3.1})Flank(A,.75);
        for(int J=1;J<24;++J)
        {
            // A spine and a knob on every rib, bent back toward the mouth.
            const double A=Shell.Seam+Tau*J/36.,T=Shell.Girth*Shell.Scale(A);
            const V Root=Shell.Skin(A,.5,36.,-.07*T),Ahead=Shell.Run(A);
            Limb({Root,Root+Shell.Away(A,.5)*(.23*T)-Ahead*(.035*T),Root+Shell.Away(A,.5)*(.37*T)-Ahead*(.17*T)},
                 Ahead,9,12,ShutFoot|ShutTip,.34,Conch,[&](double U,double W)
            {
                const double Fold=cos(4.*Tau*W+.6*U),Basal=Bump(U-.28,.1);
                const double Thick=.112*T*pow(1.-U,.68)*(1.+.09*Fold+.19*Basal);
                return FKnot{V(Thick,0.,0.),-.23+.54*U+.088*Fold+.1*Basal,.4*Basal,.72};
            });
            if(J<12 || J>15)
            {
                const V Out=Shell.Away(A,.375),Side=Ahead^Out;
                const V Seat=Shell.Skin(A,.375,36.,-.062*T);
                Loft(6,14,ShutFoot|ShutTip,.43,Conch,[&](double U,double W)
                {
                    const double Full=sin(.5*Tau*U)*(1.12-.31*U),Turn=Tau*W;
                    const V P=Seat+((Side*(.102*cos(Turn))+Ahead*(.087*sin(Turn)))*Full+Out*(.177*U)-Ahead*(.052*U*U))*T;
                    return FKnot{P,-.22+.41*U+.07*cos(3.*Turn),.68*Bump(U-.78,.18),.94};
                });
            }
        }
        // Walls of pearl between the chambers: one roofs the room and three show in the break.
        auto Septum=[&](double A,double Belly,int Count)
        {
            const double T=Shell.Girth*Shell.Scale(A);
            Loft(5,Count,ShutTip,.3,PearlWork,[&](double U,double W)
            {
                const V P=Shell.At(A)+(Shell.Skin(A,-W,0.,-.1*T)-Shell.At(A))*cos(.25*Tau*U)+Shell.Run(A)*(Belly*T*sin(.25*Tau*U));
                return FKnot{P,.2*Mottle(P,150.)-.1+.16*U,.9*Soft(.6,1.,U),1.};
            });
        };
        Septum(-.255,.16,24);
        for(double Row:{24.4,26.8,29.2})Septum(Shell.Seam+Step*Row,-.22,16);

        // The room: a ring of paving, pearls by the wall and one more lily behind the cache.
        for(int K=0;K<12;++K)
        {
            const double A=Tau*K/12.,Half=.225;
            const V Loop[]={Room+Ray(A-Half)*326.,Room+Ray(A-Half)*Chance(6000+K,410.,436.),Room+Ray(A)*448.,Room+Ray(A+Half)*Chance(6020+K,410.,436.),Room+Ray(A+Half)*326.};
            Flag(Loop,K%2?LilyWork:PearlWork,Chance(6040+K,-.12,.04),K%2?.7:0.);
        }
        static constexpr double Pearls[][3]={{58.,455.,24.},{74.,480.,15.},{98.,468.,30.},{196.,470.,27.},{214.,490.,17.},{246.,462.,22.}};
        for(const double (&Row)[3]:Pearls)
            Boss(Room+Ray(Row[0]*Deg)*Row[1]-Lift(.3*Row[2]),V::UpVector,V::ForwardVector,Row[2],Row[2],1.35*Row[2],PearlWork,.1,.25,10,3);
        {
            // The wall is as thick as a tenth of the shell, and its ribs stand out inside too.
            const double W=.6875,A=Meet(W,235.);
            Medal(Shell.Skin(A,W,0.,-.2*Shell.Girth-30.),-Shell.Away(A,W),Shell.Run(A),150.,false);
        }
        Fireflies(Room+Lift(240.),V(330.,330.,130.),14,6100);

        // Weed hangs from the top turn, and mangrove roots have climbed the tower from behind.
        Curtain(Shell.Skin(1.12,.1,0.,-12.),Shell.Skin(1.48,.1,0.,-12.),Fore,6,220.,560.,TealLeaf,LeafLit,6700);
        Curtain(Shell.Skin(1.58,.1,0.,-12.),Shell.Skin(1.94,.1,0.,-12.),Fore,6,260.,640.,TealLeaf,LeafLit,6760);
        static constexpr double Climbs[][6][2]={{{-.51,.6},{-.2,.65},{.08,.58},{.34,.47},{.6,.4},{.86,.33}},{{-.5,.52},{-.24,.46},{0.,.42},{.2,.345},{.4,.31},{.56,.2}},
            {{-.57,.72},{-.26,.77},{.02,.72},{.3,.64},{.6,.6},{.9,.52}},{{-.69,.83},{-.37,.9},{-.08,.93},{.2,.88},{.42,.8},{.7,.78}}};
        for(int K=0;K<4;++K)
        {
            TArray<V> Path;
            for(const double (&Mark)[2]:Climbs[K])Path.Add(Shell.Skin(Mark[0],Mark[1],0.,9.));
            Bough(Path,31.,9.,RootWood,6800+K,18,6);
        }
    }

    // A small cousin of the great shell, half out of the mud. It makes good cover. A keen
    // crest stands on every rib, and the hollow behind it takes two rows.
    void Fossil(V At,Q Turned,double Size)
    {
        Mass(At,V(.3*Size,.84*Size,.84*Size),Turned);
        if(!Ornate)return;
        const FCoil Shell{At,Turned.GetAxisY(),Turned.GetAxisX(),.77*Size,.235*Size,-.6,.0986,-.6};
        constexpr int Rows=37;
        const int Cols=Snug?12:8;
        Weave(Rows,Cols,ShutFoot|ShutTip,.4,CoilWork,[&](int R,int K)
        {
            // The last few ribs wind up too tight to be told apart.
            const double A=-.6+Tau/27.*(R<30?R:30.+3.*(R-30.)),Ridge=cos(9.*(A+.6));
            if(R==0 || R==Rows)return FKnot{Shell.At(A),R?.1:-.3};
            return FKnot{Shell.Skin(A,double(K)/Cols,9.),.15*Ridge-.03+(2*K==Cols?.08:0.),.25*FMath::Max(0.,Ridge)};
        });
    }
    // The same hooked plates edge both the crown and the broken back.
    void CoilCrest(V Root,V Way,V Ridge,double Long,double Broad,double Thick,V Lean)
    {
        if(!Ornate)return;
        const V Side=Ridge^Way;
        Loft(9,14,ShutFoot|ShutTip,.37,CrocWork,[&](double U,double W)
        {
            const double Turn=Tau*W,Keel=pow(FMath::Abs(sin(Turn)),3.);
            const double Full=pow(1.-U,.69)*(1.+.32*sin(UE_DOUBLE_PI*U));
            const V P=Root+Way*(Long*U)+Lean*(U*U)+
                (Side*(Broad*cos(Turn))+Ridge*(sin(Turn)*Thick*(1.+.57*Keel)))*Full;
            return FKnot{P,-.2+.31*U+.095*Keel,.54*Keel+.18*U,.59};
        });
    }
    // A length of the crocodile's back, half sunk, with a double row of plates along it. Both
    // ends are broken, and the plates lean away from the head.
    void Hulk(const TArray<V>& Path,double Thick,double Thin,int Rows,int Pairs,int Key)
    {
        for(int J=1;J<Path.Num();++J)
            Bone(Path[J-1],Path[J],.76*FMath::Lerp(Thick,Thin,(J-.5)/(Path.Num()-1.)));
        if(!Ornate)return;
        constexpr int Cols=40;
        constexpr double Bite=92.;
        const int Bands=Rows+8;
        Limb(Path,V::UpVector,Bands,Cols,ShutFoot|ShutTip,.38,CrocWork,[&](double U,double W)
        {
            // Follow the original fractures, rounding their shoulders. The ridges of the
            // hide fan out on the flanks, away from the paired crests.
            const int R=FMath::RoundToInt32(U*Bands),K=FMath::RoundToInt32(W*Cols),End=FMath::Min(R,Bands-R);
            const double Way=2*R<Bands?-1.:1.,Full=FMath::Lerp(Thick,Thin,U)*Rim(Tau*W,1.06,.86,2.3).Size();
            auto Fracture=[&](int Off)
            {
                return FMath::Lerp(Chance(Key+K/2+Off),Chance(Key+(K/2+1)%20+Off),(K%2)*.5);
            };
            if(End==0)return FKnot{V(0.,-.3*Way*Bite,0.),.0,0.,1.};
            if(End==1)return FKnot{V(.6*Full,Way*Bite*(-.2+.45*Fracture(40)),0.),.02+.1*Fracture(80),0.,1.};
            if(End==2)return FKnot{V(.97*Full,Way*Bite*(-.05+.5*Fracture(0)),0.),.15,0.,1.};
            const double Arch=sin(Tau*W),Crest=cos(Tau*(6.*U+.47*Arch)+.28*sin(3.*Tau*W));
            const double Fold=cos(8.*Tau*W+.62*sin(Tau*U)),Shield=.5+.5*Fold*Crest;
            const double Scale=.973+.049*Shield+.034*Crest*Soft(.1,.8,Arch);
            return FKnot{V(Full*Scale,0.,0.),-.13+.22*Shield+.061*Crest,.18*Bump(Arch-.9,.084)};
        });
        for(int J=0;J<Pairs;++J)
        for(double Hand:{-1.,1.})
        {
            const double U=.12+.76*(J+.5+.18*Hand)/Pairs,Full=FMath::Lerp(Thick,Thin,U),A=.25*Tau-.42*Hand;
            const V Run=(Along(Path,U+.01)-Along(Path,U-.01)).GetSafeNormal(),Over=(V::UpVector-Run*Run.Z).GetSafeNormal(),Side=Over^Run;
            const V Way=(Over+Side*(.3*Hand)+Run*.12).GetSafeNormal(),Out=(Side-Way*(Side|Way)).GetSafeNormal();
            const double Long=Full*Chance(Key+J*7+int(Hand)+60,.4,.58);
            CoilCrest(Along(Path,U)+Side*(Full*cos(A))+Over*(.86*Full*sin(A)-22.),Way,Out,Long,.28*Full,.074*Full,Run*(.26*Long));
        }
    }

    // A tail or a small body: tiled hide that runs out to a point, with one row of plates on
    // the side toward Crest. One that is Far off has plainer plates and comes up out of the mud.
    // One close by has finer scales, so they stand up less, and its neck is drawn in to fit
    // inside the back of a skull.
    void Serpent(const TArray<V>& Path,V Crest,double Thick,double Thin,int Rows,int Cols,int Plates,bool Far)
    {
        if(!Ornate)return;
        const double Tile=Far?1.:.55,Nape=Far?1.:.68;
        auto Girth=[&](double U)
        {
            return FMath::Lerp(Thick,Thin,U)*FMath::Lerp(Nape,1.,Soft(0.,.13,U))*pow(FMath::Clamp((1.-U)/.17,0.,1.),.7);
        };
        TArray<double> Marks;
        for(int R=0;R<=Rows;++R)Marks.Add(double(R)/Rows);
        // One that comes up out of the mud has its full girth as far down as the end of its path,
        // and the soil hides where it is shut. If it ran in to a point over the first row, the
        // blunt side of that cone would stand on the mud like the end of a sawn log.
        if(Far)Marks.Insert(.1/Rows,1);
        Limb(Path,Crest,Marks,Cols,ShutFoot|ShutTip,.5,CrocWork,[&](double U,double W)
        {
            const bool Scale=(FMath::RoundToInt32(U*Rows)+FMath::RoundToInt32(W*Cols))%2!=0;
            return FKnot{V(Girth(U)*(1.+Tile*(Scale?.045:-.03)),0.,0.),(Scale?.08:-.09)-.05*Soft(.2,.9,-sin(Tau*W))};
        });
        V Over=Crest;
        for(int J=1;J<=Plates;++J)
        {
            const double U=J/(Plates+1.5),Full=Girth(U);
            const V Run=(Along(Path,U+.004)-Along(Path,U-.004)).GetSafeNormal();
            Over=(Over-Run*(Over|Run)).GetSafeNormal();
            Blade(Along(Path,U)+Over*(.9*Full),Over,Over^Run,Full*(J%2?.95:.7),.44*Full,.1*Full,Run*(.3*Full),CrocWork,.75,Far);
        }
    }

    // The jaws and the temple share these overlapping, lance-shaped scales. The keel
    // travels a little off centre as the leading edge curls down into the hide.
    void CoilScale(V Seat,V Out,V Way,double Long,double Broad,double Thick,double Flush)
    {
        if(!Ornate)return;
        const V Run=(Way-Out*(Way|Out)).GetSafeNormal(),Aside=Out^Run;
        Loft(7,10,ShutFoot|ShutTip,.35,CrocWork,[&](double U,double W)
        {
            const double Full=sin(UE_DOUBLE_PI*U),X=cos(Tau*W),Y=sin(Tau*W);
            const double Spine=pow(FMath::Max(0.,Y),4.);
            const V P=Seat+Run*(Long*(2.*U-1.))+Aside*(Broad*Full*(X*(1.22-.56*U)+.12*U))
                +Out*(Thick*(Full*(.9+.52*Y+.36*Spine)-.74));
            return FKnot{P,-.2+.22*U+.09*Spine+.085*Y,Flush*Full*(.48+.5*Spine),.5};
        });
    }

    // The pink root sheath and the enamel are the same turned surface. Seat is measured
    // along each tooth so that even a short tooth has some crown below its collar.
    void CoilTooth(V Root,V Tip,V Bend,double Thick,double Seat)
    {
        if(!Ornate)return;
        const FStuff Enamel{FOchre(0x694561,0xcfad94,0xffebc2,0xffffee),FOchre(0x4b204d,0x983c72,0xf48b98,0xffc8b4),
                            TealMoss,-1.,.36,.46,0.};
        const double Neck=Seat/(Tip-Root).Size(),Run=1.-Neck;
        const double Marks[]={0.,.28*Neck,.64*Neck,.86*Neck,.97*Neck,Neck,Neck+.034*Run,Neck+.077*Run,
            Neck+.16*Run,Neck+.32*Run,Neck+.5*Run,Neck+.67*Run,Neck+.81*Run,Neck+.91*Run,Neck+.971*Run,1.};
        Limb({Root,(Root+Tip)*.5+Bend,Tip},Bend,Marks,16,ShutFoot|ShutTip,.38,Enamel,[&](double U,double W)
        {
            const double T=FMath::Max(0.,(U-Neck)/Run),A=Tau*W;
            const double Flute=cos(5.*A+1.4*U),Keen=pow(FMath::Abs(cos(A)),6.);
            const double Gum=1.-Soft(Neck,Neck+.04*Run,U),Lip=Bump(U/Neck-.83,.2);
            const double Width=(1.-.32*U-.42*U*U)*(1.+.043*Flute+.115*Keen+.21*Lip+.08*Gum);
            const double Tint=-.14+.39*Soft(.025,.93,T)+.062*Flute+.095*Keen-.18*Bump(T-.045,.052)+.24*Lip;
            return FKnot{V(Thick*Width*(1.-.38*Soft(.82,1.,T)),0.,0.),Tint,Gum,1.};
        });
    }

    // A socket deep enough to cast its own shadow. Both sides of the waterline use the
    // same ellipse, then the facets of the amber run inwards to a single curved slit.
    void CoilEye(V Eye,V Out,V Rise,double Hand)
    {
        if(!Ornate)return;
        constexpr int Facets=68;
        const V Aside=Rise^Out;
        const FStuff Gold{FOchre(0x080c19,0x0b1620,0x1c293e,0x3d5161),FOchre(0x7a2718,0xf2771f,0xffcc47,0xfff4b6,1.92),
                          TealMoss,-1.,.125,.21,.06};
        auto Globe=[](double X,double Y){return 89.-.0038*X*X-.0062*Y*Y;};
        auto Border=[&](double A)
        {
            const double X=cos(A),Y=sin(A);
            return Flat(100.*X*(1.-.055*Y),76.*Y*(1.-.19*X*X)+8.*Hand*X);
        };
        Weave(12,Facets,ShutFoot,.29,CrocWork,[&](int R,int K)
        {
            if(!R)return FKnot{Eye-Out*136.,-.22};
            static constexpr double Span0[]={0.,1.64,1.61,1.56,1.47,1.37,1.3,1.25,1.18,1.09,1.055,1.028,1.};
            static constexpr double Height[]={0.,-92.,-31.,-9.,7.,11.,8.,20.,28.,29.,23.,12.,0.};
            static constexpr double Brow[]={0.,0.,0.,6.,14.,19.,22.,22.,23.,18.,15.,7.,0.};
            static constexpr double Tint[]={0.,-.2,-.09,.01,.08,-.02,-.22,-.08,.08,.17,.07,-.22,-.48};
            const double A=Tau*K/Facets,High=Soft(-.44,.89,sin(A)),Flute=cos(11.*A+.34*sin(4.*A));
            const Flat Rim0=Border(A);
            const double Hood=(.82+.18*High)*sin(UE_DOUBLE_PI*(R-1)/11.);
            const double Wide=Span0[R]+Hood*(.021*Flute+.073*High);
            const double Relief=Globe(Rim0.X,Rim0.Y)+Height[R]-46.*(Wide-1.)+Brow[R]*High+3.8*Hood*Flute;
            return FKnot{Eye+(Aside*Rim0.X+Rise*Rim0.Y)*Wide+Out*Relief,Tint[R]+.07*Hood*Flute,
                         R==10?.32:R==9?.15:0.,.94};
        });
        Weave(14,Facets,ShutTip,.28,Gold,[&](int R,int K)
        {
            static constexpr double Reach[]={1.,.972,.925,.882,.76,.64,.51,.36,.25,.15,.078,.04,0.,0.,0.};
            static constexpr double Gilt[]={.02,.16,.84,1.,1.,.97,1.,.96,.98,1.,.92,.56,0.,0.,0.};
            static constexpr double Shade[]={-.34,-.27,-.09,.02,.13,.21,.19,.15,.21,.27,.14,-.08,-.42,-.49,-.35};
            const double A=Tau*K/Facets,S=sin(A),C0=cos(A);
            const double Ray0=.5*sin(16.*A+.8*S)+.28*cos(24.*A)+Chance(78000+K,-.4,.4);
            const double Span0=Reach[R],Pinch=R==14?0.:R==13?.68:1.;
            const Flat Rim0=Border(A);
            const double X=FMath::Lerp(-Hand*7.+Pinch*17.*C0*(1.-.62*S*S),Rim0.X,Span0);
            const double Y=FMath::Lerp(59.*S*Pinch,Rim0.Y,Span0);
            const double Flare=sin(UE_DOUBLE_PI*Span0);
            return FKnot{Eye+Aside*X+Rise*Y+Out*Globe(X,Y),Shade[R]+Flare*(.21*Ray0-.18*S),Gilt[R],1.};
        });
        auto Gleam=[&](double X,double Y,double Size)
        {
            const V N=(Out+Aside*(.0076*X)+Rise*(.0124*Y)).GetSafeNormal();
            const V P=Eye+Aside*X+Rise*Y+Out*Globe(X,Y)-N*(.18*Size);
            Boss(P,N,(Rise-N*(N|Rise)).GetSafeNormal(),Size,.88*Size,.53*Size,PearlWork,.58,0.,14,4);
        };
        Gleam(-22.,29.,9.1);
        Gleam(-9.,38.,4.);
    }

    // ---- The crocodile that lies round the shell. Its open jaws are the gate, the back has
    // broken in the middle, and the tail comes up out of the marsh and curls over.
    void Crocodile()
    {
        const V Hinge(1230.,0.,420.),Fore(cos(.42),0.,sin(.42)),Up(-sin(.42),0.,cos(.42));
        // Half the width and the height of the upper jaw, from the back of the skull forward.
        static constexpr double Slices[][3]={{-170.,330.,120.},{-60.,405.,235.},{80.,432.,290.},{230.,415.,262.},{390.,360.,205.},{560.,312.,172.},{740.,276.,152.},
            {920.,252.,142.},{1090.,246.,146.},{1230.,258.,160.},{1350.,238.,150.},{1430.,176.,112.},{1475.,90.,60.}};
        constexpr int Last=int(UE_ARRAY_COUNT(Slices))-1;
        static constexpr double Upper[]={165.,112.,188.,120.,172.,106.,152.,122.,178.},Lower[]={120.,188.,132.,208.,142.,172.,112.};
        Plank(Hinge-Fore*150.+Up*95.,Hinge+Fore*420.+Up*95.,Up,375.,128.);
        Plank(Hinge+Fore*420.+Up*55.,Hinge+Fore*1450.+Up*55.,Up,240.,84.);
        for(double Hand:{-1.,1.})
        {
            const TArray<V> Jaw{V(1290.,388.*Hand,150.),V(1640.,352.*Hand,112.),V(2050.,300.*Hand,62.),V(2440.,240.*Hand,-38.)};
            const FStature Cheek{V(1235.,382.*Hand,0.),{V(150.,66.,-20.),V(172.,84.,130.),V(160.,78.,300.),V(196.,92.,455.)},2.4};
            Mass(V(1235.,382.*Hand,210.),V(165.,74.,232.));
            Bone(Jaw[0],Jaw[1],62.);
            Bone(Jaw[1],FMath::Lerp(Jaw[2],Jaw[3],.5),54.);
            // A fan of folds runs around the jaw joint. The crest rolls into the skull
            // and a second set of plates sweeps forward over the corner of the mouth.
            constexpr int Tiers=27,Round=34;
            Weave(Tiers,Round,ShutTip,.41,CrocWork,[&](int R,int K)
            {
                if(R==Tiers)return FKnot{Cheek.Foot+Lift(492.)};
                const double U=R/(Tiers-1.),A=Tau*K/Round,Z=FMath::Lerp(-20.,462.,U);
                const double Arch=sin(3.*A+.56)*.22+.54*cos(A),Fold=cos(Tau*(4.5*U+Arch));
                const double Joint=Bump(U-.73-.15*cos(A),.15),Edge=Bump(U-.81-.15*cos(A),.066);
                const double Proud=5.*Fold+18.*Joint+6.*Edge-28.*Soft(.91,1.,U);
                const V P=Cheek.At(A,Z)+Cheek.Out(A,Z)*Proud;
                return FKnot{P,-.12+.075*Fold+.16*Joint+.075*Edge+.1*Mottle(P,56.),.19*Edge};
            });
            if(Ornate)for(int J=0;J<5;++J)
            {
                const double A=Hand*(.92+.327*J),Z=261.+65.*cos(A)+19.*sin(2.*A);
                const V Out=Cheek.Out(A,Z);
                CoilScale(Cheek.At(A,Z)+Out*6.,Out,V(-.48,0.,-.88),70.-4.*J,37.-2.*J,21.,.22);
            }
            // Lift the gum over each root, with a pale ridge between it and the hide.
            Limb(Jaw,V::UpVector,48,28,ShutTip,.4,CrocWork,[&](double U,double W)
            {
                const double High=sin(Tau*W),Bite=.5+.5*cos(8.*Tau*(U-.08)),Edge=Bump(High-.78,.091);
                const double Gum=Soft(.78,.98,High),Arc=cos(Tau*(6.*W-.7*U));
                const double Scale=cos(Tau*(10.*U+.33*Arc)),Lobe=.5+.5*Arc*Scale;
                const double Full=FMath::Lerp(78.,50.,U)*FMath::Sqrt(FMath::Min(1.,(1.-U)/.12));
                const double Thick=Full*(.96+.078*Lobe+.06*Edge+Gum*(.014+.13*Bite));
                return FKnot{V(Thick,0.,0.),-.14+.18*Lobe+.16*Edge+.11*Gum*Bite,.87*Gum,.8*Gum};
            });
            for(int J=0;J<7;++J)
            {
                const double U=.08+.125*J,Long=Lower[J];
                const V Root=Along(Jaw,U)+Lift(.62*FMath::Lerp(78.,50.,U)),Tip=Root+V(14.,24.*Hand,Long);
                if(Long>180.)Bone(Root-Lift(30.),FMath::Lerp(Root,Tip,.75),24.);
                CoilTooth(Root-Lift(12.),Tip,V(0.,.1*Long*Hand,0.),.2*Long+4.,.56*FMath::Lerp(78.,50.,U)+9.);
            }
        }
        Hulk({V(980.,-600.,-30.),V(700.,-930.,0.),V(380.,-1200.,10.)},300.,350.,16,5,7000);
        Hulk({V(40.,-1440.,10.),V(-380.,-1650.,15.),V(-860.,-1830.,0.)},358.,300.,16,7,7100);
        const TArray<V> Tail{V(-1060.,-1862.,-200.),V(-1450.,-2030.,120.),V(-1680.,-2240.,480.),V(-1770.,-2340.,900.),V(-1755.,-2255.,1290.),
            V(-1715.,-2045.,1480.),V(-1685.,-1865.,1390.),V(-1690.,-1865.,1230.),V(-1705.,-1975.,1185.)};
        for(int K=0;K<5;++K)Bone(Tail[K],Tail[K+1],.8*FMath::Lerp(208.,32.,(K+.5)/8.));
        const TArray<V> Leg{V(760.,-880.,130.),V(1010.,-1010.,205.),V(1240.,-1120.,110.),V(1330.,-1160.,36.)};
        Bone(Leg[0],Leg[2],92.);
        Mass(V(1440.,-1190.,14.),V(150.,165.,58.));
        if(!Ornate)return;

        // One curve runs through all the slices, or the snout would bend at every one of them.
        auto Slice=[&](double At)
        {
            int K=0;
            while(K<Last-1 && At>Slices[K+1][0])++K;
            const int Before=FMath::Max(0,K-1),After=FMath::Min(Last,K+2);
            const double Gap=Slices[K+1][0]-Slices[K][0],T=FMath::Clamp((At-Slices[K][0])/Gap,0.,1.);
            double Size[2]={};
            for(int J=0;J<2;++J)
            {
                const double From=Slices[K][J+1],To=Slices[K+1][J+1];
                const double Leave=Gap*(To-Slices[Before][J+1])/(Slices[K+1][0]-Slices[Before][0]);
                const double Reach=Gap*(Slices[After][J+1]-From)/(Slices[After][0]-Slices[K][0]);
                Size[J]=FMath::CubicInterp(From,Leave,To,Reach,T);
            }
            return Flat(Size[0],Size[1]);
        };
        // A place on the upper jaw: how far along, and a bearing from the left lip over the
        // top to the right lip and back across the palate.
        auto Hide=[&](double At,double A,double Proud=0.)
        {
            const Flat Size=Slice(At);
            const double Aside=cos(A),Over=sin(A),Y=Size.X*FMath::Sign(Aside)*pow(FMath::Abs(Aside),.7);
            const double Z=Over>=0.?Size.Y*pow(Over,.8):(40.+.3*Size.Y)*pow(-Over,1.2)-40.;
            return Hinge+Fore*At+V(0.,Y+Aside*Proud,0.)+Up*(Z+Over*Proud);
        };
        // A dark seam follows the lip. Its fleshy roll swells over each socket, then
        // turns under the jaw into transverse, slightly swept folds across the palate.
        constexpr int Rungs=88,Girdle=72;
        Weave(Rungs,Girdle,Laced|ShutTip,.37,CrocWork,[&](int R,int K)
        {
            if(R==Rungs)return FKnot{Hinge+Fore*1492.+Up*16.,.1};
            const double At=FMath::Lerp(Slices[0][0],Slices[Last][0],Hasten(R/(Rungs-1.),1.29));
            const double A=Tau*K/Girdle,Fade=1.-.55*Soft(1390.,1475.,At);
            // Taper the lip back to an unbroken oval where the skull is laced shut.
            const double Swell=Fade*Soft(-170.,-96.,At);
            const double Row=(At-398.)/119.,Socket=.5+.5*cos(Tau*Row),Line=Soft(260.,397.,At)*(1.-Soft(1350.,1460.,At));
            const double Gum=Socket*Line,Deep=1.-Soft(-100.,620.,At);
            if(2*K<=Girdle)
            {
                const double Arch=sin(A),Crease=Bump(Arch-.172,.077),Edge=Bump(Arch-.073,.063);
                const double Lane=cos(14.*A+.54*sin(At*.012)),Tile=cos(Tau*Row+.68*Lane+.6*cos(3.*A));
                const double Shield=.5+.5*Lane*Tile,Bridge=Bump(Arch-.87,.063);
                const double Proud=Swell*(14.*Shield-6.+7.*Bridge+9.*Edge-6.*Crease+(7.+8.*Gum)*Bump(Arch,.15));
                const V P=Hide(At,A,Proud);
                const double Shade=-.123+.19*Shield+.064*Bridge+.09*Edge-.16*Crease+.11*Mottle(P,103.);
                return FKnot{P,Shade,.16*Edge,Edge};
            }
            const int I=FMath::Min(K-Girdle/2,Girdle-K);
            const double High=-sin(A),Side=cos(A);
            const Flat Size=Slice(At);
            const double Fold=cos(Tau*Row+.96*Side*Side+.22*sin(At*.019));
            double Over=(40.+.3*Size.Y)*pow(High,1.2)-40.-Fade*(4.+13.*Fold+3.*cos(2.*Tau*Row));
            double AlongLip=0.,Shade=-.16-.2*Deep+.12*Fold,Trim=.79;
            if(I<=9)
            {
                static constexpr double Lateral[]={0.,15.,14.,8.,-1.,-11.,-16.,-14.,-9.,-4.};
                static constexpr double Below[]={0.,-13.,-25.,-34.,-38.,-35.,-27.,-19.,-12.,-5.};
                static constexpr double Tone[]={0.,-.13,.12,.17,.04,-.19,-.23,-.17,-.1,-.09};
                const double Ridge=Bump(I-3.,2.),Turn=Soft(6.,11.,I);
                AlongLip=Swell*(Lateral[I]+Gum*Ridge*8.);
                Over=FMath::Lerp(Fade*(Below[I]-7.*Gum*Ridge),Over,Turn);
                Shade=FMath::Lerp(Tone[I]-.11*Deep+.09*Gum,Shade,Turn);
                Trim=I==1?.32:I<=5?.97:.83;
            }
            const double Lateral=FMath::Sign(Side)*(Size.X*pow(FMath::Abs(Side),.7)+AlongLip);
            return FKnot{Hinge+Fore*At+V(0.,Lateral,0.)+Up*Over,Shade,Trim,1.};
        });
        auto SkinOut=[&](double At,double A)
        {
            const V Across=Hide(At,A+.004)-Hide(At,A-.004),Run=Hide(At+1.,A)-Hide(At-1.,A);
            return (Across^Run).GetSafeNormal();
        };
        for(double Hand:{-1.,1.})
        {
            const double Lip=Hand>0.?0.:UE_DOUBLE_PI,Temple=Hand>0.?.62:UE_DOUBLE_PI-.62;
            const V Flank(0.,Hand,0.),Out=(Fore*.17+Flank*.77+Up*.6).GetSafeNormal();
            const V Rise=(Up-Out*(Up|Out)).GetSafeNormal();
            CoilEye(Hide(76.,Temple,-13.),Out,Rise,Hand);

            // Three recurved shields carry the brow back into the nape. Their fluted
            // edges pick up the rose tips of the spines on the animal's back.
            for(int J=0;J<3;++J)
            {
                const double A=Temple+.34*Hand,Long=150.-22.*J;
                const V Root=Hide(-96.+66.*J,A,-17.);
                const V Way=(Up*.85+Flank*.45-Fore*.3).GetSafeNormal();
                const V Ridge=(Flank-Way*(Flank|Way)).GetSafeNormal();
                CoilCrest(Root,Way,Ridge,Long,42.,14.,-Fore*34.);
            }
            // A short fan of scales under the eye gives way to broad plates on the muzzle.
            for(int J=0;J<6;++J)
            {
                const double At=-83.+57.*J,B=.26-.12*sin(.2*UE_DOUBLE_PI*J),A=Lip+Hand*B;
                const V Way=Fore*(.67-.21*J)-Up;
                CoilScale(Hide(At,A,3.),SkinOut(At,A),Way,38.+10.*sin(.71*J),28.,17.,.31);
            }
            const double Vent=UE_DOUBLE_HALF_PI-.5*Hand;
            const V Nostril=Hide(1262.,Vent),N=SkinOut(1262.,Vent);
            const V Sniff=(Fore-N*(Fore|N)).GetSafeNormal(),Across=Sniff^N;
            Weave(13,36,ShutFoot|ShutTip,.39,CrocWork,[&](int R,int K)
            {
                static constexpr double Reach[]={0.,1.,1.04,.98,.87,.76,.72,.65,.56,.45,.41,.34,.24,0.};
                static constexpr double Height[]={-50.,-33.,-7.,7.,14.,18.,28.,35.,37.,32.,22.,13.,8.,7.};
                static constexpr double Tone[]={0.,-.12,-.09,.01,-.12,-.2,-.01,.1,.19,.06,-.27,-.58,-.69,-.8};
                const double Turn=Tau*K/36.,X=cos(Turn),Y=sin(Turn);
                const V P=Nostril+(Across*(58.*X*(1.-.25*Y))+Sniff*(69.*Y))*Reach[R]+N*(Height[R]+9.*Y*Reach[R]);
                return FKnot{P,Tone[R],R==8?.14:0.,.86};
            });
            for(int J=0;J<7;++J)
            {
                const double At=330.+132.*J,A=UE_DOUBLE_HALF_PI-Hand*(.56+.074*cos(.74*J));
                CoilScale(Hide(At,A,3.),SkinOut(At,A),-Fore,63.-1.7*J,48.-1.2*J,27.,.38);
            }
            for(int J=0;J<9;++J)
            {
                const double At=398.+119.*J,A=Lip+Hand*(.367+.036*sin(1.9*J));
                CoilScale(Hide(At,A,4.),SkinOut(At,A),Fore-.26*Up,53.-2.*cos(J),34.-.82*J,17.,.12);
                const V Root=Hide(At,Lip,-41.)+Up*26.;
                CoilTooth(Root,Root-Up*(Upper[J]+18.)+V(0.,37.*Hand,0.)+Fore*14.,V(0.,.1*Upper[J]*Hand,0.),.19*Upper[J]+6.,69.);
            }
            Curtain(Hide(560.,Lip,-26.),Hide(1190.,Lip,-26.),V(0.,Hand,0.),5,90.,250.,TealLeaf,LeafLit,7200+20*int(Hand));
        }
        // From the court you see the back of the skull, so a flower lies on the slope of its nape.
        const V Nape=(Up*.69-Fore*.724).GetSafeNormal();
        Lily(Hinge-Fore*115.+Up*177.5+Nape*10.,Nape,(Fore*.69+Up*.724).GetSafeNormal(),76.,0.,LilyWork,EmberWork);

        Serpent(Tail,V(-.55,-.8,.25),208.,32.,52,18,16,true);
        Limb(Leg,V::UpVector,21,22,0,.42,CrocWork,[&](double U,double W)
        {
            const double Bend=cos(5.*Tau*W+.34*sin(2.*Tau*U)),Fold=cos(5.*Tau*U+.57*Bend);
            const double Shield=.5+.5*Bend*Fold;
            return FKnot{V(FMath::Lerp(142.,88.,U)*(.953+.084*Shield),0.,0.),-.09+.16*Shield+.043*Fold};
        });
        for(int J=0;J<4;++J)
        {
            const V Way=Ray((-68.+33.*J)*Deg),Root(1330.,-1165.,52.);
            Bough({Root-Way*50.,Root+Way*105.+Lift(18.),Root+Way*205.-Lift(12.)},52.,38.,CrocWork,7300+J,11,12);
            Fang(Root+Way*176.+Lift(4.),Root+Way*305.-Lift(40.),Lift(30.),27.,FangWork,14);
        }
    }
    // One loose slab in a path across wet ground.
    void Step(V At,double Size,const FStuff& Stuff,double Trim,int Key)
    {
        if(!Ornate)return;
        V Loop[6];
        const double Turn=Tau*Chance(Key);
        for(int J=0;J<6;++J)Loop[J]=At+Ray(Turn+Tau*(J+Chance(Key+J+1,-.22,.22))/6.)*(Size*Chance(Key+J+8,.84,1.12));
        Flag(Loop,Stuff,Chance(Key+15,-.12,.05),Trim);
    }
    void Marsh()
    {
        Coil();
        Crocodile();
        // Three mangroves. The first stands on tall enough legs to have a room under it.
        Mangrove(V(-420.,-2450.,0.),430.,430.,8,0,0.,V(-470.,-2500.,800.),
                 {{V(-480.,-2480.,930.),330.},{V(-200.,-2360.,830.),240.},{V(-720.,-2560.,820.),250.},{V(-400.,-2740.,840.),230.},{V(-560.,-2270.,850.),220.}},7400);
        Mangrove(V(-1060.,1830.,0.),360.,360.,5,INDEX_NONE,.3,V(-1120.,1880.,690.),
                 {{V(-1150.,1900.,820.),300.},{V(-880.,1990.,740.),220.},{V(-1380.,1780.,730.),235.},{V(-1100.,2120.,760.),220.}},7500);
        Mangrove(V(1700.,1350.,0.),300.,300.,4,INDEX_NONE,.8,V(1740.,1390.,560.),
                 {{V(1750.,1400.,680.),255.},{V(1930.,1300.,600.),190.},{V(1560.,1500.,610.),200.}},7600);
        Sepal(V(-1992.,548.,0.),-.2198,-.06,420.,150.,7700);
        Sepal(V(980.,1060.,0.),-.9,-.05,380.,135.,7710);
        Sepal(V(180.,-340.,0.),.15,.05,300.,115.,7720);
        Sepal(V(2150.,-900.,0.),.2,-.07,340.,125.,7730);
        Spindle(V(-1900.,210.,0.),360.,true,7740);
        Spindle(V(-1720.,870.,0.),250.,false,7760);
        Spindle(V(-2140.,830.,0.),430.,true,7780);
        Jar(V(2700.,330.,0.),-1.57,7800);
        Jar(V(1010.,-330.,0.),1.3,7820);
        Jar(V(-180.,480.,0.),-1.8,7840);
        Jar(V(860.,960.,0.),-1.9,7860);
        Jar(V(700.,-2080.,0.),-1.4,7880);
        Fossil(V(830.,-430.,50.),Pose(.4,-.35,0.),122.);
        Fossil(V(235.,390.,38.),Pose(1.2,-.5,0.),98.);
        Fossil(V(1580.,-770.,54.),Pose(-.5,-.28,0.),132.);
        Fossil(V(-1270.,-60.,44.),Pose(2.3,-.4,0.),112.);
        Kit.Kindle(Rock,Kit.At(V(1480.,0.,350.)),20.,0xffb648);
        Kit.Kindle(Rock,Kit.At(V(-20.,-560.,125.)),16.,0xffb648);
        Kit.Kindle(Rock,Kit.At(V(-600.,325.,300.)),16.,0xcdb6ff);
        Kit.Kindle(Rock,Kit.At(V(-1740.,375.,230.)),16.,0xffb648);
        Kit.Kindle(Rock,Kit.At(V(-330.,-2330.,290.)),16.,0xffb648);
        // One straight line in through the jaws, across the court and under the coil.
        Kit.Chest(V(-1797.,504.,0.),-.2198);
        Kit.Walk({V(3400.,0.,0.),V(2500.,0.,0.),V(1230.,0.,0.),V(538.,-18.,0.),V(50.,91.,0.),V(-536.,222.,0.),V(-1170.,364.,0.),V(-1658.,473.,0.)});
        // Into the mouth of the shell.
        Kit.Chest(V(-460.,1284.,0.),atan2(-.575,.818));
        Kit.Walk({V(3300.,900.,0.),V(2100.,840.,0.),V(1250.,740.,0.),V(620.,525.,0.),V(211.,812.,0.),V(-344.,1202.,0.)});
        // Between the legs of the first mangrove.
        Kit.Chest(V(-460.,-2450.,0.),0.);
        Kit.Walk({V(3300.,-1200.,0.),V(2100.,-1750.,0.),V(1000.,-2250.,0.),V(250.,-2450.,0.),V(-318.,-2450.,0.)});
        if(!Ornate)return;

        // The tongue is a path of scales that leads to a lily in the middle of the court.
        for(int J=0;J<9;++J)
        {
            const int Count=J%2?2:3;
            const double X=1190.+148.*J,Wide=FMath::Lerp(168.,112.,J/8.);
            for(int K=0;K<Count;++K)
            {
                const double Y=Wide*(K-.5*(Count-1));
                const V Loop[]={V(X-66.,Y-.47*Wide,0.),V(X+36.,Y-.47*Wide,0.),V(X+79.,Y-.22*Wide,0.),V(X+79.,Y+.22*Wide,0.),V(X+36.,Y+.47*Wide,0.),V(X-66.,Y+.47*Wide,0.)};
                Flag(Loop,LilyWork,Chance(7900+J*3+K,-.12,.06),(J+K)%2?.75:.2);
            }
        }
        const V Heart(610.,-20.,0.);
        TArray<V> Eye;
        for(int K=0;K<10;++K)
        {
            const double A=Tau*K/10.,Next=A+.05*Tau;
            const V Loop[]={Heart+Ray(A)*72.,Heart+Ray(A-.23)*168.,Heart+Ray(A-.18)*258.,Heart+Ray(A)*330.,Heart+Ray(A+.18)*258.,Heart+Ray(A+.23)*168.};
            Flag(Loop,K%2?LilyWork:PearlWork,0.,K%2?.9:0.);
            const V Dart[]={Heart+Ray(Next)*254.,Heart+Ray(Next-.1)*306.,Heart+Ray(Next)*362.,Heart+Ray(Next+.1)*306.};
            Flag(Dart,CoilWork,.05,.8);
            Eye.Add(Heart+Ray(A)*60.);
        }
        Flag(Eye,EmberWork,.05,.9);
        const V Gate(-536.,222.,0.),Fore(.976,-.218,0.),Side(.218,.976,0.);
        for(int K=0;K<11;++K)Step(Gate+Fore*(715.-152.*K)+Side*Chance(7950+K,-16.,16.),Chance(7970+K,60.,74.),K%3==1?PearlWork:CoilWork,0.,7990+K*17);
        for(int K=0;K<4;++K)Step(FMath::Lerp(V(620.,525.,0.),V(211.,812.,0.),(K+.4)/4.),Chance(8180+K,50.,62.),K%2?PearlWork:CoilWork,0.,8190+K*17);

        Pool(V(-60.,-800.,0.),520.,290.,.35,12,6,8300);
        Pool(V(-1500.,-480.,0.),400.,320.,-.3,8,4,8700);
        Pool(V(1950.,1650.,0.),320.,230.,.5,6,3,9100);
        struct FTuft{double X,Y,High,Wide;};
        static constexpr FTuft Reeds[]={{430.,-640.,150.,70.},{300.,-1000.,130.,60.},{-320.,-1080.,140.,70.},{-560.,-900.,120.,60.},{60.,-490.,110.,50.},{-1180.,-700.,150.,70.},
            {-1840.,-620.,140.,70.},{-1650.,-160.,120.,55.},{-1320.,-810.,130.,60.},{2240.,1500.,140.,60.},{1690.,1850.,130.,60.},{2080.,1890.,150.,60.},{1010.,-1480.,120.,60.},{-900.,-2150.,130.,70.}};
        static constexpr FTuft Caps[]={{-760.,-2200.,70.,34.},{-130.,-2640.,52.,26.},{-690.,-2640.,88.,40.},{20.,560.,60.,28.},{345.,1150.,64.,30.},{1130.,-640.,58.,28.},{-110.,-1170.,74.,34.},
            {-1260.,-1690.,66.,30.},{-2100.,330.,58.,27.},{-1960.,900.,80.,36.},{1560.,540.,50.,24.},{2050.,-700.,62.,29.},{1850.,1540.,70.,32.},{-900.,1500.,60.,28.}};
        static constexpr FTuft Shards[]={{1480.,540.,34.,0.},{1080.,-1420.,32.,0.},{190.,-1350.,38.,0.},{130.,-1480.,28.,0.},{-1010.,-1960.,36.,0.},{-1080.,-1840.,26.,0.},{440.,1420.,32.,0.},
            {-1160.,-330.,30.,0.},{-2250.,440.,28.,0.},{2380.,420.,30.,0.},{2420.,-400.,34.,0.},{-880.,860.,32.,0.},{1320.,1250.,28.,0.},{-1380.,1500.,36.,0.}};
        int Key=9400;
        for(const FTuft& Tuft:Reeds)Rushes(V(Tuft.X,Tuft.Y,0.),Tuft.Wide,10,Tuft.High,Key+=331);
        for(const FTuft& Tuft:Caps)Glowcap(V(Tuft.X,Tuft.Y,0.),Tuft.High,Tuft.Wide,Key+=17);
        for(const FTuft& Tuft:Shards)Scree(V(Tuft.X,Tuft.Y,0.),Tuft.High,CoilWork,Key+=61);
        Fireflies(V(520.,-40.,230.),V(480.,420.,150.),22,Key+=701);
        Fireflies(V(-536.,222.,280.),V(260.,260.,150.),14,Key+=701);
        Fireflies(V(-420.,-2450.,240.),V(420.,420.,140.),16,Key+=701);
        Fireflies(V(-1800.,480.,240.),V(420.,380.,140.),14,Key+=701);
        Fireflies(V(-60.,-780.,140.),V(480.,300.,100.),16,Key+=701);
        Fireflies(V(1950.,1650.,140.),V(320.,260.,90.),10,Key+=701);
        Fireflies(V(1500.,0.,330.),V(260.,200.,110.),8,Key+=701);
    }

    // ---- The companion: a turret shell that leans over the marsh, a scallop as tall as a
    // house, and a hatchling asleep with one eye open round its own lily pool.
    void Listing()
    {
        Snug=true;
        // The turret is a cone that shrinks by the same share with every turn.
        const V Foot(-900.,760.,-160.),Peak(-1120.,1010.,1500.),Axis=(Peak-Foot).GetSafeNormal();
        const V Over=(V::ForwardVector-Axis*Axis.X).GetSafeNormal(),Side=Over^Axis;
        constexpr double Turns=7.,Share=.72;
        auto Girth=[&](double N){return 420.*pow(Share,N);};
        auto Climb=[&](double N){return Foot+Axis*((Peak-Foot).Size()*(1.-pow(Share,N))/(1.-pow(Share,Turns)));};
        static constexpr double Floors[]={0.,.9,2.,3.4,5.6};
        for(int J=0;J<4;++J)Bone(Climb(Floors[J]),Climb(Floors[J+1]),.82*Girth(.5*(Floors[J]+Floors[J+1])));

        // The scallop stands on its hinge and faces the way in.
        const V Hinge(-770.,-120.,-60.),Tall=V(-.1,0.,1.).GetSafeNormal(),Look=(V::ForwardVector-Tall*Tall.X).GetSafeNormal(),Broad=Tall^Look;
        constexpr double Reach=850.;
        auto Fan=[&](double A,double R,double Ridge)
        {
            const double Far=Reach*R*(1.+.035*Ridge*R);
            return Hinge+(Broad*sin(A)+Tall*cos(A))*Far+Look*(Reach*(.36*R*R-.13*R)+17.*Ridge*FMath::Min(1.,3.*R));
        };
        static constexpr double Rays[][2]={{-72.,130.},{-42.,215.},{0.,265.},{42.,215.},{72.,130.}};
        for(const double (&Row)[2]:Rays)
        {
            // The low rays are short enough to be one plank. The others bend with the cup.
            const bool Bent=FMath::Abs(Row[0])<60.;
            const V From=Fan(Row[0]*Deg,.06,0.),Knee=Fan(Row[0]*Deg,.62,0.),To=Fan(Row[0]*Deg,.97,0.);
            Plank(From,Bent?Knee:To,Look,Row[1],26.);
            if(Bent)Plank(Knee,To,Look,Row[1]*1.15,26.);
        }

        // A four-legged mangrove stands astride the path.
        Mangrove(V(900.,20.,0.),400.,420.,4,INDEX_NONE,.25*UE_DOUBLE_PI,V(850.,60.,760.),
                 {{V(860.,50.,880.),300.},{V(1080.,-90.,790.),220.},{V(680.,220.,790.),225.},{V(940.,260.,760.),200.}},16000);

        const TArray<V> Coiled{V(930.,-690.,46.),V(780.,-790.,40.),V(620.,-930.,34.),V(330.,-1010.,30.),V(40.,-890.,26.),V(-60.,-620.,16.),V(110.,-390.,-14.)};
        for(int K=0;K+1<Coiled.Num();++K)Bone(Coiled[K],Coiled[K+1],.8*FMath::Lerp(100.,34.,(K+.5)/(Coiled.Num()-1.)));
        const V Brow(975.,-672.,52.),Nose=V(.95,.3,-.06).GetSafeNormal();
        Plank(Brow-Nose*40.,Brow+Nose*300.,V::UpVector,70.,50.);

        Sepal(V(1430.,-440.,0.),.3,-.06,290.,108.,16100);
        Sepal(V(1360.,530.,0.),-.35,.06,250.,96.,16110);
        Spindle(V(-330.,470.,0.),270.,false,16120);
        Jar(V(1660.,-270.,0.),1.5,16140);
        Jar(V(420.,330.,0.),-1.6,16160);
        Jar(V(-500.,250.,0.),-1.2,16180);
        Fossil(V(-260.,-720.,46.),Pose(.7,-.35,0.),116.);
        Kit.Kindle(Rock,Kit.At(V(-420.,-290.,240.)),18.,0xffb648);
        Kit.Kindle(Rock,Kit.At(V(330.,-560.,130.)),16.,0xffb648);
        // On the threshold of the scallop.
        Kit.Chest(V(-520.,-120.,0.),0.);
        Kit.Walk({V(2080.,0.,0.),V(1300.,10.,0.),V(900.,20.,0.),V(420.,-32.,0.),V(-378.,-120.,0.)});
        if(!Ornate)return;

        // The turret is wound and not stacked. Every row runs along the seam between two whorls
        // and arrives a whole turn higher where it started, so the seam and the glowing line
        // stay sharp all the way up. Whorls holds the places of the rows between two seams.
        // One turn too many at either end is folded flat on the rim.
        static constexpr double Whorls[]={0.,.04,.12,.25,.4,.5,.52,.6,.62,.75,.88,.96};
        constexpr int Lead=int(UE_ARRAY_COUNT(Whorls)),Cols=20,Rows=Lead*(int(Turns)+2);
        auto Wound=[&](int R,int K){return FMath::Clamp(R/Lead-1.+Whorls[R%Lead]+double(K)/Cols,0.,Turns);};
        // The middle of a cell in eighths of a turn and sixteenths of the way round.
        auto Cell=[&](int R,int K){return Flat(4.*(Wound(R,K)+Wound(R+1,K+1)),16.*(K+.5)/Cols);};
        Husk(Rows,Cols,Lead,CoilWork,[&](int R,int K,bool In)
        {
            const double N=Wound(R,K),W=double(K)/Cols,Whorl=FMath::Frac(N-W+8.);
            const double Full=Girth(N)*(.8+.24*pow(FMath::Max(0.,sin(UE_DOUBLE_PI*Whorl)),.7)-(In?.1:0.));
            const V P=Climb(N)+(Side*cos(Tau*W)+Over*sin(Tau*W))*Full;
            if(In)return FKnot{P,.2*Mottle(P,120.),0.,1.};
            const double Off=FMath::Abs(Whorl-.56);
            return FKnot{P,.08-.36*Bump(FMath::Min(Whorl,1.-Whorl),.09)-(Off>.05 && Off<.07?.16:0.)+.07*Mottle(P,90.),Off<.05?.95:0.};
        },[&](int R,int K)
        {
            const Flat Spot=Cell(R,K);
            return FMath::Square((Spot.X-19.)/3.7)+FMath::Square((Spot.Y-4.9)/2.5)<1.;
        },[&](int R,int K)
        {
            const Flat Spot=Cell(R,K);
            return Spot.X>11. && Spot.X<28. && (Spot.Y<10. || Spot.Y>15.);
        });
        Fang(Climb(Turns-.2),Climb(Turns)+Axis*70.,Over*4.,Girth(Turns)*1.1,CoilWork,14,true);
        TArray<V> Pillar;
        for(int J=0;J<=8;++J){const double N=1.2+.28*J;Pillar.Add(Climb(N)+(Side*cos(5.*N)+Over*sin(5.*N))*(.16*Girth(N)));}
        Limb(Pillar,V::ForwardVector,22,10,0,.4,PearlWork,[&](double U,double W)
        {
            return FKnot{V(FMath::Lerp(62.,30.,U)*(1.+.22*cos(2.*Tau*W+16.*U)),0.,0.),.1*cos(2.*Tau*W+16.*U),.8*U,1.};
        });
        for(int J=0;J<26;++J)
        {
            const double N=.5+J/8.,W=FMath::Frac(N-.3+8.);
            if(N>1.7 && N<2.9 && W>.08 && W<.5)continue;
            const V Way=Side*cos(Tau*W)+Over*sin(Tau*W);
            // The lowest are as broad as a table and stand within reach, so those are properly round.
            const bool Close=N<1.6;
            Boss(Climb(N)+Way*(1.*Girth(N)),Way,Axis,.13*Girth(N),.11*Girth(N),.12*Girth(N),CoilWork,.12,0.,Close?0:11,Close?0:2);
        }

        // Two skins of scallop, pearl in front and ribbed stone behind, and the lip between. A
        // flute takes six columns and has a round back between two narrow folds. The shell has
        // stopped growing three times, and each time left a low step across the pearl.
        constexpr int Ribs=26,Fine=3*Ribs;
        static constexpr double Rings[]={0.,.12,.25,.36,.385,.48,.58,.605,.7,.78,.805,.89,.95,1.},Backs[]={0.,.15,.32,.52,.72,.88,1.};
        auto Flute=[](int K){return 2.*pow(FMath::Abs(sin(UE_DOUBLE_PI*K/6.)),.8)-1.;};
        auto Edge=[&](int K,double U,double Back)
        {
            const double A=FMath::Lerp(-80.,80.,double(K)/Fine)*Deg,Place=double(K)/3.;
            // Some of the rim is broken away.
            const double Bitten=Soft(17.,18.6,Place)*(1.-Soft(20.6,22.,Place)),Torn=1.-Bitten*(.17+.05*Chance(16240+K,-1.,1.));
            return Fan(A,Torn*U,Flute(K))-Look*Back;
        };
        // Bearings run from left to right in one skin and back again in the other.
        constexpr int Growth=int(UE_ARRAY_COUNT(Rings))-1,Rear=int(UE_ARRAY_COUNT(Backs))-1;
        Weave(Growth,Fine,Unrolled,.6,PearlWork,[&](int R,int K)
        {
            const double U=Rings[R],Ridge=Flute(K);
            const bool Lap=R==3 || R==6 || R==9,Under=R==4 || R==7 || R==10;
            const V P=Edge(K,.04+.96*U,Under?5.:Lap?-3.:0.);
            return FKnot{P,.13*Ridge-.03+.12*Mottle(P,170.)-.12*(1.-U)+(Under?-.15:Lap?.07:0.),Ridge<-.5?.4*U:0.,1.};
        });
        Weave(Rear,Fine,Unrolled,.6,CoilWork,[&](int R,int K)
        {
            return FKnot{Edge(Fine-K,.04+.96*Backs[R],30.),.13*Flute(Fine-K)-.04};
        });
        Weave(1,Fine,Unrolled,.6,PearlWork,[&](int R,int K){return FKnot{Edge(K,1.,30.*R),.16,0.,1.};});
        Lily(Hinge+Tall*250.+Look*20.,Look,Tall,125.,.12,LilyWork,EmberWork);

        // The hatchling. Its head rests on the bank and one lid is not quite shut.
        Serpent(Coiled,V::UpVector,100.,34.,66,22,17,false);
        // How far along the head each place lies, and its half width and half height.
        const V Face[]={V(-70.,84.,62.),V(0.,104.,82.),V(70.,98.,80.),V(140.,70.,56.),V(205.,54.,42.),V(262.,52.,43.),V(305.,42.,34.)};
        const V Aside=V::UpVector^Nose,Rise=Nose^Aside;
        constexpr int Skull=26,Round=26;
        Weave(Skull,Round,ShutFoot|ShutTip,.55,CrocWork,[&](int R,int K)
        {
            if(R==0 || R==Skull)return FKnot{Brow+Nose*(R?334.:-82.)+Rise*8.};
            // The first two rings round the jowls off over the neck, and the last one the snout.
            const bool Scale=(R+K)%2!=0;
            const double Push=R==1?-10.:R==2?-6.:R==Skull-1?17.:0.,Tuck=R==1 || R==Skull-1?.72:R==2?.96:1.;
            const V Row=Along(Face,FMath::Min(1.,(R-1.)/(Skull-3.)));
            const double A=Tau*K/Round,Top=Soft(.2,.7,sin(A)),Small=FMath::Lerp(1.,.45,Soft(100.,240.,Row.X));
            const V Spot=Rim(A,Row.Y,Row.Z,2.5);
            // Brows stand over the eyes, and a low saddle dips between them.
            const double Ridge=.13*Bump(Row.X-58.,34.)*Top*(Bump(FMath::Abs(cos(A))-.55,.22)-.5*Bump(cos(A),.25));
            return FKnot{Brow+Nose*(Row.X+Push)+(Aside*Spot.X+Rise*Spot.Y)*((1.+(Scale?.022:-.019)*Small+Ridge)*Tuck),
                (Scale?.08:-.08)*Small+.6*Ridge-.05*Soft(.2,.9,-sin(A))};
        });
        for(double Hand:{-1.,1.})
        {
            const V Out=(Aside*(.75*Hand)+Rise*.6+Nose*.2).GetSafeNormal(),Lid=(Rise-Out*(Rise|Out)).GetSafeNormal(),Eye=Brow+Nose*52.+Aside*(66.*Hand)+Rise*50.;
            const bool Awake=Hand>0.;
            Boss(Eye,Out,Lid,31.,27.,26.,EmberWork,.08,Awake?.95:0.,24,6);
            // An upright pupil in the open eye, and one long seam where the other is shut.
            const V Way=Awake?Lid:Out^Lid;
            TArray<V> Slit,Outs,Cover;
            TArray<double> Pupil;
            for(int J=0;J<=10;++J)
            {
                const double T=.86*(J/5.-1.),B=UE_DOUBLE_PI*(1.1*J/10.-.05);
                Slit.Add(Eye+Way*(28.*T)+Out*(26.*FMath::Sqrt(1.-T*T)+1.2));
                Outs.Add((Out+Way*T).GetSafeNormal());
                Pupil.Add(Awake?.25+1.1*sin(UE_DOUBLE_PI*J/10.):.6);
                Cover.Add(Eye+(Out^Lid)*(35.*cos(B))+Lid*(29.*sin(B))+Out*(9.+7.*sin(B)));
            }
            Bead(Slit,Outs,4.8,1.4,CrocWork,-.5,0.,false,2,Pupil);
            Limb(Cover,Out,12,8,ShutFoot|ShutTip,.5,CrocWork,[&](double U,double W)
            {
                return FKnot{V(8.*FMath::Sqrt(FMath::Max(0.,sin(UE_DOUBLE_PI*(.05+.9*U)))),0.,0.),.12*sin(Tau*W)};
            });
            const V Nostril=Brow+Nose*268.+Aside*(20.*Hand)+Rise*36.;
            Boss(Nostril,Rise,Nose,16.,14.,12.,CrocWork,.1,0.,14,3);
            Boss(Nostril+Rise*10.6,Rise,Nose,6.5,5.,2.2,CrocWork,-.55,0.,14,2);
            // The mouth is this share of the head long, from just in front of the jowl to the snout.
            constexpr double Gape=.93;
            TArray<V> Lip,Away;
            for(int J=0;J<=18;++J)
            {
                const V Row=Along(Face,1.-Gape*(1.-J/18.));
                Lip.Add(Brow+Nose*Row.X+Aside*(Hand*(1.02*Row.Y+1.))-Rise*(6.+7.*sin(1.9*J/3.)));
                Away.Add(Aside*Hand);
            }
            Rift(Lip,Away,4.6,CrocWork);
            for(int J=0;J<4;++J)
            {
                const V Root=Along(Lip,1.-(.58-.15*J)/Gape);
                Fang(Root-Rise*8.-Aside*(6.*Hand),Root+Rise*Chance(16300+J,17.,27.)+Aside*(5.*Hand),Aside*(4.*Hand),7.5,FangWork);
            }
        }

        Pool(V(330.,-660.,0.),300.,210.,.12,8,5,16400);
        for(int K=0;K<13;++K)
        {
            const double X=1740.-164.*K,Y=FMath::Lerp(20.,-120.,FMath::Clamp((900.-X)/1278.,0.,1.));
            Step(V(X,Y+Chance(16800+K,-15.,15.),0.),Chance(16820+K,58.,74.),K%3==1?PearlWork:LilyWork,K%3==1?0.:.4,16840+K*17);
        }
        struct FTuft{double X,Y,High,Wide;};
        static constexpr FTuft Reeds[]={{560.,-420.,130.,55.},{60.,-1050.,140.,60.},{800.,-1010.,120.,55.},{-240.,-450.,120.,50.},{-560.,900.,140.,60.},{1150.,700.,120.,55.}};
        static constexpr FTuft Caps[]={{-420.,560.,72.,34.},{-1290.,520.,60.,28.},{-1080.,-420.,80.,36.},{610.,300.,48.,23.},{1240.,-230.,54.,26.},{-180.,-940.,62.,30.},{-960.,-640.,52.,25.}};
        static constexpr FTuft Shards[]={{-60.,340.,32.,0.},{-620.,480.,36.,0.},{1190.,330.,28.,0.},{-1010.,170.,34.,0.},{760.,-1120.,30.,0.},{-640.,-830.,32.,0.}};
        int Key=17200;
        for(const FTuft& Tuft:Reeds)Rushes(V(Tuft.X,Tuft.Y,0.),Tuft.Wide,10,Tuft.High,Key+=331);
        for(const FTuft& Tuft:Caps)Glowcap(V(Tuft.X,Tuft.Y,0.),Tuft.High,Tuft.Wide,Key+=17);
        for(const FTuft& Tuft:Shards)Scree(V(Tuft.X,Tuft.Y,0.),Tuft.High,CoilWork,Key+=61);
        Fireflies(V(330.,-640.,150.),V(380.,300.,100.),16,Key+=701);
        Fireflies(V(-420.,-120.,230.),V(330.,360.,150.),14,Key+=701);
        Fireflies(V(900.,20.,230.),V(360.,360.,110.),12,Key+=701);
        Fireflies(V(-820.,640.,420.),V(420.,380.,260.),12,Key+=701);
    }
};
}

void Monolith(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant)
{
    // Only two biomes have monoliths. Anywhere else this builds nothing at all.
    if(Region==2)
    {
        MonolithArt::FSanctuary Kit(Site,Origin,Yaw);
        if(Variant==0)Kit.Sanctuary();
        else Kit.Offering();
    }
    else if(Region==7)
    {
        MonolithArt::FMoonMarsh Kit(Site,Origin,Yaw);
        if(Variant==0)Kit.Marsh();
        else Kit.Listing();
    }
}
}
