#include "NightQuarry.h"
#include "NightLandscape.h"

namespace ShoalArt
{
namespace QuarryKit
{
using Reef::V;
using Reef::FPaint;
using Reef::FReefMesh;
using Part=ENightPart;
constexpr double Round=UE_DOUBLE_TWO_PI;

// Quiet timber and stone leave the strong colour to cloth, salt and light.
const FPaint Plum(0x47304d,.78f),Umber(0x80495a,.74f),Brass(0xf0b24e,.34f,.5f,.16f);
const FPaint Rope(0xd3a970,.92f),Ivory(0xffe8c6,.88f);
const FPaint Ember(0xf2603c,.4f,0.f,.7f),Flame(0xffb74f,.32f,0.f,1.35f);
const FPaint Rind(0x4b4869,.92f),Frost(0xdcecf2,.74f),Vein(0xa9d0e6,.66f),Hollow(0x3a2f93,.3f,.1f,.3f);
const FPaint Reed(0xdab56c,.9f),Stalk(0xb5874a,.92f),Flesh(0xf6e4d4,.84f);
const FPaint Depths(0x1d6c84,.2f,.1f,.22f),Haze(0x72dcc8,.22f,.06f,.62f),Spore(0xfff0a8,.3f,0.f,2.3f);

struct FQuarryDye {uint32 Cloth,Stripe,Gem,Point;};
constexpr FQuarryDye SaltDyes[]={
    {0xe4503c,0xffe5c0,0x2f7df0,0xc4f4ff},{0xf0a034,0x4a3f7c,0x3fa0f0,0xdcfbff},
    {0xc43d70,0xffe5c0,0x5b78f4,0xd9e4ff},{0x14807f,0xffc268,0x3c6fe0,0xbfeaff}};
constexpr FQuarryDye SporeDyes[]={
    {0x2a8e93,0xffe9c2,0x7fd2ff,0xfff3cf},{0xf0a443,0x6a3f78,0xf587b9,0xffe3ea},
    {0xd9587f,0xffe9c2,0xa58cff,0xefe6ff},{0x3a4b9c,0xffd37c,0x66e0c0,0xf0ffe6}};

// Plan may move colliders. Craft only turns and scatters ornament, so an
// extra cosmetic draw never shifts any cover.
struct FQuarrySet
{
    FNightLandscape& Site;
    const V Origin;
    const double Yaw,Side,Front;
    FRandomStream Plan,Craft;
    const FPaint Cloth,Stripe,Gem,Point;
    // One camp has drawn the two dearest pieces of cover, so both are cut plainer.
    // Only their art depends on this.
    bool Tight=false;
    FQuarrySet(FNightLandscape& Land,V Base,double Angle,int Mirror,uint32 Key,const FQuarryDye& Dyes)
        :Site(Land),Origin(Base),Yaw(Angle),Side(Mirror&1?-1.:1.),Front(Mirror&2?-1.:1.),
         Plan(int32(Key)),Craft(int32(Key^0x5bd1e995u)),Cloth(Dyes.Cloth,.86f),Stripe(Dyes.Stripe,.88f),
         Gem(Dyes.Gem,.24f,.16f,.32f),Point(Dyes.Point,.2f,.12f,.5f){}

    V Foot(double X,double Y) const
    {
        return Origin+FQuat(V::UpVector,Yaw).RotateVector(V(X*Front,Y*Side,0));
    }
    // Every piece is built around its own foot, with its front on local +X.
    // Mirroring moves the feet and headings. Meshes are never turned inside out.
    FNightBuild Place(double X,double Y,double Facing) const
    {
        return FNightBuild(Site,Foot(X,Y),Yaw+atan2(Side*sin(Facing),Front*cos(Facing)));
    }
    // Faces the lane, with a little of the disorder of a working camp.
    FNightBuild Beside(double X,double Y,double Slack=.05)
    {
        const float Swing=float(Slack),Shift=110.f*Swing;
        const double DX=Plan.FRandRange(-Shift,Shift),DY=Plan.FRandRange(-Shift,Shift);
        const double Turn=Plan.FRandRange(-Swing,Swing);
        return Place(X+DX,Y+DY,(Y>0.?-1.:1.)*UE_DOUBLE_HALF_PI+Turn);
    }
};

// Separates neighbouring editions before they seed a linear random stream.
static uint32 Shuffle(uint32 Key)
{
    Key^=Key>>16;Key*=0x7feb352du;
    Key^=Key>>15;Key*=0x846ca68bu;
    return Key^(Key>>16);
}
static V Ray(double Angle,double Radius=1.,double Height=0.)
{
    return V(cos(Angle)*Radius,sin(Angle)*Radius,Height);
}
static FQuat Toward(V Way)
{
    return FQuat::FindBetweenNormals(V::UpVector,Way.GetSafeNormal());
}
static FPaint Shaded(FPaint Paint,float Gain)
{
    const float Glow=Paint.Color.A;
    Paint.Color*=Gain;
    Paint.Color.A=Glow;
    return Paint;
}
// Part of the way from one paint to the next, with its light and its gloss.
static FPaint Blend(FPaint One,const FPaint& Two,float T)
{
    One.Color=FMath::Lerp(One.Color,Two.Color,T);
    One.Rough=FMath::Lerp(One.Rough,Two.Rough,T);
    One.Metal=FMath::Lerp(One.Metal,Two.Metal,T);
    return One;
}
static bool Alike(const FPaint& One,const FPaint& Two)
{
    return One.Color==Two.Color && One.Rough==Two.Rough && One.Metal==Two.Metal;
}
// Cloth is matt and lets a little light through. The engraver leaves such a
// finish plain, where bare dye can pass for thatch or timber.
static FPaint Sailcloth(FPaint Dye)
{
    if(Dye.Rough<.8f || Dye.Color.A>0.f)return Dye;
    Dye.Color.A=.0225f;
    Dye.Rough=.88f;
    return Dye;
}
// Same clockwise convention as FReefMesh::Quad, with the normal on A, B, D.
static void Facet(FReefMesh& Mesh,V A,V B,V D,FPaint Paint)
{
    const V Normal=((B-A)^(D-A)).GetSafeNormal();
    const int K=Mesh.P.Num();
    Mesh.Vertex(A,Normal,Paint);Mesh.Vertex(B,Normal,Paint);Mesh.Vertex(D,Normal,Paint);
    Mesh.Tri(K,K+2,K+1);
}
// A flat face with any number of corners, counter-clockwise from the side
// that shows.
static void Pane(FReefMesh& Mesh,TConstArrayView<V> Edge,V Normal,FPaint Paint)
{
    const int K=Mesh.P.Num();
    for(const V& Spot:Edge)Mesh.Vertex(Spot,Normal,Paint);
    for(int J=2;J<Edge.Num();++J)Mesh.Tri(K,K+J,K+J-1);
}
// How many corners keep a ring as round as the widest one, which has Sides.
// The middle of a disc is a ring of one.
static int Corners(double Radius,double Widest,int Sides)
{
    if(Radius<=0.)return 1;
    return FMath::Clamp(FMath::RoundToInt32(Sides*FMath::Sqrt(Radius/Widest)),FMath::Min(5,Sides),Sides);
}
// Joins a ring of M corners to the one above it, which has N. They take one
// triangle for every corner of either ring.
static void Zip(FReefMesh& Mesh,int Low,int M,int High,int N)
{
    const int Up=M>1?M:0,Over=N>1?N:0;
    for(int I=0,J=0;I<Up || J<Over;)
    {
        if(J<Over && (I>=Up || (J+1)*Up<=(I+1)*Over))
        {
            Mesh.Tri(Low+I%M,High+J,High+(J+1)%N);
            ++J;
        }
        else
        {
            Mesh.Tri(Low+I,High+J%N,Low+(I+1)%M);
            ++I;
        }
    }
}

// One ring of a turned profile. Its paint covers the band up to the next
// ring, or melts into the next paint across that band. Light rolls over a
// soft ring however sharply it bends. Count is the number of its corners, if
// that is not the usual share of the widest ring. The two entries of a double
// ring need the same Count, or a crack opens between them.
struct FTurn
{
    double Radius,Height;
    FPaint Paint=FPaint(0xffffff);
    bool Melt=false,Soft=false;
    int Count=0;
};
using FProfile=std::initializer_list<FTurn>;
// A rounded lip. Both colour and light run on over it.
static FTurn Lip(double Radius,double Height,FPaint Paint,int Count=0)
{
    return {Radius,Height,Paint,true,true,Count};
}
// A share of the corners round an outline, for a ring that lies inside it.
static int Share(double Part,int Sides)
{
    return FMath::Max(5,FMath::RoundToInt32(Part*Sides));
}

// Cosines only. The opposite phase is then the exact mirror image, which is
// what lets two halves of one stone match across the lane.
static V Rim(const FTurn& Ring,double Angle,double Wobble,double Phase)
{
    const double Uneven=1.+Wobble*(.6*cos(3.*Angle+Phase)+.4*cos(5.*Angle-1.7*Phase));
    return Ray(Angle,Ring.Radius*Uneven,Ring.Height);
}
// Flat chiselled faces for salt, stone and joinery. Alternate faces differ in
// tone, which keeps the cut readable in open shade.
static void Carved(FNightBuild& B,int Id,V Base,FQuat Axis,FProfile Profile,int Sides,double Wobble=0.,double Phase=0.)
{
    constexpr float Cut[]={1.1f,.84f,.97f};
    FReefMesh& Mesh=B.Art(Id);
    const FQuat Frame=B.Turn(Axis);
    const V Centre=B.At(Base);
    auto Corner=[&](const FTurn& Ring,int J)
    {
        return Centre+Frame.RotateVector(Rim(Ring,(J%Sides)*Round/Sides,Wobble,Phase));
    };
    for(const FTurn* Ring=Profile.begin();Ring+1<Profile.end();++Ring)
    for(int J=0;J<Sides;++J)
    {
        const V A=Corner(Ring[0],J),Next=Corner(Ring[0],J+1),Above=Corner(Ring[1],J+1),Top=Corner(Ring[1],J);
        const FPaint Paint=Shaded(Ring->Paint,Cut[J%3]);
        if(Ring[0].Radius<=0.)Facet(Mesh,A,Above,Top,Paint);
        else if(Ring[1].Radius<=0.)Facet(Mesh,A,Next,Top,Paint);
        else Mesh.Quad(A,Next,Above,Top,Paint);
    }
}
// The same faces between two rings with different numbers of corners. This is
// where rough stone meets a rounder edge.
static void Hewn(FNightBuild& B,int Id,V Base,FQuat Axis,const FTurn& Low,int M,const FTurn& High,int N,double Wobble,double Phase)
{
    constexpr float Cut[]={1.1f,.84f,.97f};
    FReefMesh& Mesh=B.Art(Id);
    const FQuat Frame=B.Turn(Axis);
    const V Centre=B.At(Base);
    auto Corner=[&](const FTurn& Ring,int J,int Count)
    {
        return Centre+Frame.RotateVector(Rim(Ring,(J%Count)*Round/Count,Wobble,Phase));
    };
    for(int I=0,J=0;I<M || J<N;)
    {
        const bool Above=J<N && (I>=M || (J+1)*M<=(I+1)*N);
        const V Next=Above?Corner(High,J+1,N):Corner(Low,I+1,M);
        Facet(Mesh,Corner(Low,I,M),Next,Corner(High,J,N),Shaded(Low.Paint,Cut[(I+J)%3]));
        ++(Above?J:I);
    }
}
// Rounded glass, fungi and polished discs. The rings share their corners, so
// light and colour run on over a shallow bend. A sharp one keeps its crease,
// and a ring that is listed twice is only the edge between two paints. Sides
// belong to the widest ring. The others look as round with fewer, and that
// pays for more rings. A ring with a Count of its own goes further and puts the
// corners where the outline is. Pleat sets every other corner off in tone,
// like gills.
static void Blown(FNightBuild& B,int Id,V Base,FQuat Axis,FProfile Profile,int Sides,double Wobble=0.,double Phase=0.,float Pleat=0.f)
{
    FReefMesh& Mesh=B.Art(Id);
    const FQuat Frame=B.Turn(Axis);
    const V Centre=B.At(Base);
    const FTurn* Ring=Profile.begin();
    double Widest=0.;
    for(const FTurn& Each:Profile)Widest=FMath::Max(Widest,Each.Radius);
    TArray<int,TInlineAllocator<12>> Bands;
    for(int K=0;K+1<int(Profile.size());++K)
        if(Ring[K].Radius!=Ring[K+1].Radius || Ring[K].Height!=Ring[K+1].Height)Bands.Add(K);
    auto Slope=[&](int J)
    {
        const FTurn& Low=Ring[Bands[J]];
        const FTurn& High=Ring[Bands[J]+1];
        return FVector2D(High.Height-Low.Height,Low.Radius-High.Radius).GetSafeNormal();
    };
    // Whether light runs on from one band to the next.
    auto Runs=[&](int J)
    {
        return J>=0 && J+1<Bands.Num() &&
            (Ring[Bands[J]+1].Soft || Ring[Bands[J+1]].Soft || (Slope(J)|Slope(J+1))>.35);
    };
    auto Many=[&](int K)
    {
        return Ring[K].Count && Ring[K].Radius>0.?Ring[K].Count:Corners(Ring[K].Radius,Widest,Sides);
    };
    auto Lay=[&](int K,FVector2D Look,const FPaint& Paint)
    {
        const int First=Mesh.P.Num(),Count=Many(K);
        for(int J=0;J<Count;++J)
        {
            const double Angle=J*Round/Count;
            const float Tone=Count>1?(J%2?1.f-Pleat:1.f+Pleat):1.f;
            Mesh.Vertex(Centre+Frame.RotateVector(Rim(Ring[K],Angle,Wobble,Phase)),
                        Frame.RotateVector(Ray(Angle,Look.X,Look.Y)),Shaded(Paint,Tone));
        }
        return First;
    };
    int Ready=INDEX_NONE;
    for(int J=0;J<Bands.Num();++J)
    {
        const int K=Bands[J];
        const FVector2D Own=Slope(J),Tip(0.,FMath::Sign(Own.Y));
        const FVector2D Low=Ring[K].Radius<=0.?Tip:Runs(J-1)?(Own+Slope(J-1)).GetSafeNormal():Own;
        const FVector2D High=Ring[K+1].Radius<=0.?Tip:Runs(J)?(Own+Slope(J+1)).GetSafeNormal():Own;
        const FPaint& Fade=Ring[K].Melt?Ring[K+1].Paint:Ring[K].Paint;
        // A level disc in one paint needs no corner in its middle.
        const bool Hub=Ring[K].Radius<=0.,Level=Own.X==0. && (Hub || Ring[K+1].Radius<=0.) && Alike(Ring[K].Paint,Fade) &&
            ((Hub?High:Low)|Own)>.999;
        if(Level)
        {
            const int Edge=Hub?Lay(K+1,High,Fade):Ready>=0?Ready:Lay(K,Low,Ring[K].Paint);
            for(int L=2;L<Many(Hub?K+1:K);++L)Mesh.Tri(Edge,Edge+(Hub?L-1:L),Edge+(Hub?L:L-1));
            Ready=INDEX_NONE;
            continue;
        }
        const int Below=Ready>=0?Ready:Lay(K,Low,Ring[K].Paint),Above=Lay(K+1,High,Fade);
        Zip(Mesh,Below,Many(K),Above,Many(K+1));
        // The next band goes on from these corners if neither light nor paint breaks.
        Ready=Runs(J) && Bands[J+1]==K+1 && Alike(Fade,Ring[K+1].Paint)?Above:INDEX_NONE;
    }
}
// An open tapered tube at half the cost of a Rod. Bury or cover both ends.
static void Spar(FNightBuild& B,int Id,V From,V To,double Thick,double Thin,FPaint Paint,int Sides=6)
{
    const V Along=To-From;
    B.Art(Id).Lathe(B.At(From),0.,Along.Size(),Thick,Thin,Paint,Sides,0.,Round,B.Turn(Toward(Along)));
}
// A pole whose sawn ends show. A flat end needs no corner in its middle, so
// it is rounder than a Rod for the same cost.
static void Pole(FNightBuild& B,int Id,V From,V To,double Radius,FPaint Paint,int Sides)
{
    Spar(B,Id,From,To,Radius,Radius,Paint,Sides);
    const FQuat Lie=Toward(To-From);
    for(double S:{-1.,1.})
    {
        TArray<V,TInlineAllocator<12>> Edge;
        for(int J=0;J<Sides;++J)Edge.Add(B.At((S>0.?To:From)+Lie.RotateVector(Ray(S*J*Round/Sides,Radius))));
        Pane(B.Art(Id),Edge,B.Heading.RotateVector(Lie.GetAxisZ()*S),Paint);
    }
}
// A rolled mat that lies along Y on its load. The load hides the underside, so
// only Shown of its sides are there. Both of its ends are whole.
static void Mat(FNightBuild& B,int Id,V From,double Length,double Radius,FPaint Paint,int Sides,int Shown)
{
    const FQuat Lie=Toward(V::RightVector);
    const double Step=Round/Sides,Start=-.25*Round-.5*Shown*Step;
    B.Art(Id).Lathe(B.At(From),0.,Length,Radius,Radius,Paint,Shown,Start,Start+Shown*Step,B.Turn(Lie));
    for(double S:{-1.,1.})
    {
        TArray<V,TInlineAllocator<12>> Edge;
        for(int J=0;J<Sides;++J)Edge.Add(B.At(From+V(0,S>0.?Length:0.,0)+Lie.RotateVector(Ray(Start+S*J*Step,Radius))));
        Pane(B.Art(Id),Edge,B.Heading.RotateVector(V(0,S,0)),Shaded(Paint,.88f));
    }
}
// The four upright faces of a box. The ground and its load hide the others.
static void Stub(FNightBuild& B,int Id,V Centre,V Half,FPaint Paint)
{
    auto On=[&](int K,double Z){return B.At(Centre+V(K%4<2?Half.X:-Half.X,(K+1)%4<2?-Half.Y:Half.Y,Z));};
    for(int K=0;K<4;++K)B.Art(Id).Quad(On(K,-Half.Z),On(K+1,-Half.Z),On(K+1,Half.Z),On(K,Half.Z),Paint);
}
// A box without the faces that nobody can see. They are in the ground or against
// another piece, or they look down from below the eye of somebody who crouches.
// Each one saves two triangles, and a camp needs those for its curves.
constexpr int NoFore=1,NoRear=2,NoRight=4,NoLeft=8,NoTop=16,NoFoot=32;
static void Crate(FNightBuild& B,int Id,V Centre,V Half,FPaint Paint,int Hidden,FQuat R=FQuat::Identity)
{
    const FQuat Lie=B.Turn(R);
    const V Mid=B.At(Centre),Axes[]={Lie.GetAxisX()*Half.X,Lie.GetAxisY()*Half.Y,Lie.GetAxisZ()*Half.Z};
    for(int K=0;K<6;++K)
    {
        if((Hidden>>K)&1)continue;
        const double Way=K%2?-1.:1.;
        const V Out=Mid+Axes[K/2]*Way,Along=Axes[(K/2+1)%3]*Way,Up=Axes[(K/2+2)%3];
        B.Art(Id).Quad(Out-Along-Up,Out+Along-Up,Out+Along+Up,Out-Along+Up,Paint);
    }
}
// A sawn block with its upper edges planed off in crisp facets, where salt takes
// the light. It has no underside. 18 triangles.
static void Sawn(FNightBuild& B,int Id,V Centre,V Half,double Ease,FPaint Paint,FQuat R=FQuat::Identity)
{
    // Four corners at the foot, at the foot of the bevel and at the top.
    auto On=[&](int K,int Tier)
    {
        const double In=Tier>1?Ease:0.,X=K%4<2?Half.X-In:In-Half.X,Y=(K+1)%4<2?In-Half.Y:Half.Y-In;
        return B.At(Centre+R.RotateVector(V(X,Y,!Tier?-Half.Z:Tier>1?Half.Z:Half.Z-Ease)));
    };
    FReefMesh& Mesh=B.Art(Id);
    for(int Tier=0;Tier<2;++Tier)for(int K=0;K<4;++K)
        Mesh.Quad(On(K,Tier),On(K+1,Tier),On(K+1,Tier+1),On(K,Tier+1),Shaded(Paint,Tier?1.14f:1.f));
    Mesh.Quad(On(0,2),On(1,2),On(2,2),On(3,2),Paint);
}
// One soft skin over a grid, lit as a whole. Shape gives a corner by row and
// column in the frame of the build, and Tone its shade. The skin shows on the
// side of column x row. A row drawn together into a point takes one corner.
static void Drape(FNightBuild& B,int Id,int Rows,int Cols,FPaint Paint,TFunctionRef<V(int,int)> Shape,TFunctionRef<double(int,int)> Tone)
{
    FReefMesh& Mesh=B.Art(Id);
    const int First=Mesh.P.Num();
    int Below=0,Stride=0;
    for(int J=0;J<=Rows;++J)
    {
        const int Here=Mesh.P.Num(),Step=Shape(J,0).Equals(Shape(J,Cols),.001)?0:1;
        for(int K=0;K<=Step*Cols;++K)Mesh.Vertex(B.At(Shape(J,K)),V::ZeroVector,Shaded(Paint,float(Tone(J,K))));
        for(int K=0;J && K<Cols;++K)
        {
            const int A=Below+Stride*K,Next=A+Stride,E=Here+Step*K,D=E+Step;
            if(Stride)Mesh.Tri(A,D,Next);
            if(Step)Mesh.Tri(A,E,D);
            // Every corner of a cell gets the same light from it, so that a narrow
            // strap does not look twisted.
            const V Face=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[E]-Mesh.P[Next]);
            Mesh.N[A]+=Face;
            Mesh.N[E]+=Face;
            if(Stride)Mesh.N[Next]+=Face;
            if(Step)Mesh.N[D]+=Face;
        }
        Below=Here;
        Stride=Step;
    }
    for(int K=First;K<Mesh.P.Num();++K)Mesh.N[K]=Mesh.N[K].GetSafeNormal(UE_SMALL_NUMBER,V::UpVector);
}
// A place along a stalk, how thick it is there, and its paint.
struct FKnot
{
    V Spot;
    double Thick;
    FPaint Paint;
};
// A stalk or a net along any path. It is one piece, so it bends without a
// break. A knot that is listed twice is only the edge between two paints, and
// one of no thickness is a point. Bury or cover an open end. Lead is the way
// it sets out, if that is not toward the second knot.
static void Cane(FNightBuild& B,int Id,TConstArrayView<FKnot> Line,int Sides,V Lead=V::ZeroVector)
{
    FReefMesh& Mesh=B.Art(Id);
    const int Last=Line.Num()-1;
    double Widest=0.;
    for(const FKnot& Each:Line)Widest=FMath::Max(Widest,Each.Thick);
    V Side=V::ZeroVector;
    int Below=0,M=0;
    for(int K=0;K<=Last;++K)
    {
        const FKnot& Here=Line[K];
        const bool Again=K>0 && Line[K-1].Spot==Here.Spot,Twice=K<Last && Line[K+1].Spot==Here.Spot;
        const FKnot& Prior=Line[FMath::Max(0,K-(Again?2:1))];
        const FKnot& After=Line[FMath::Min(Last,K+(Twice?2:1))];
        const V Run=After.Spot-Prior.Spot;
        const V Ahead=!K && !Lead.IsZero()?Lead:Run.GetSafeNormal();
        if(!K)Side=FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector;
        Side=(Side-Ahead*(Side|Ahead)).GetSafeNormal();
        const V Over=Ahead^Side;
        const double Flare=(After.Thick-Prior.Thick)/Run.Size();
        const int First=Mesh.P.Num(),N=Corners(Here.Thick,Widest,Sides);
        for(int J=0;J<N;++J)
        {
            const double Angle=J*Round/N;
            const V Out=Side*cos(Angle)+Over*sin(Angle);
            Mesh.Vertex(B.At(Here.Spot+Out*Here.Thick),B.Heading.RotateVector(N>1?(Out-Ahead*Flare).GetSafeNormal():K?Ahead:-Ahead),Here.Paint);
        }
        if(K && !Again)Zip(Mesh,Below,M,First,N);
        Below=First;
        M=N;
    }
}
// Canvas with a darker lining behind it, which closes on the cloth at either
// hem. Shape takes 0..1 across the stripes, then 0..1 along them. Across x
// along is the dyed face. Cuts are the steps across one stripe. A pennant is
// a single skin with the same colours on both sides.
static void Canvas(FNightBuild& B,int Id,int Stripes,int Folds,FPaint Main,FPaint Band,TFunctionRef<V(double,double)> Shape,
    int Cuts=1,bool Lined=true)
{
    constexpr double Hair=.004;
    FReefMesh& Mesh=B.Art(Id);
    for(int J=0;J<Stripes;++J)
    {
        const FPaint Dye=Sailcloth(J%2?Band:Main);
        for(int Layer=0;Layer<(Lined?2:1);++Layer)
        {
            const int First=Mesh.P.Num();
            for(int K=0;K<=Folds;++K)for(int L=0;L<=Cuts;++L)
            {
                const double U=(J+double(L)/Cuts)/Stripes,T=double(K)/Folds;
                const V Look=((Shape(U+Hair,T)-Shape(U-Hair,T))^(Shape(U,T+Hair)-Shape(U,T-Hair))).GetSafeNormal();
                const double Gap=!Layer?0.:!K || K==Folds?.4:1.5;
                Mesh.Vertex(B.At(Shape(U,T)-Look*Gap),B.Heading.RotateVector(Layer?-Look:Look),
                            Shaded(Dye,float((Layer?.76:1.)*(1.03-.1*T))));
                if(!K || !L)continue;
                const int D=First+K*(Cuts+1)+L,A=D-Cuts-2;
                Mesh.Tri(A,Layer?A+1:D,Layer?D:A+1);
                Mesh.Tri(A,Layer?D:D-1,Layer?D-1:D);
            }
        }
    }
}
// The jewel on the head of a post. Salt is cut, but this is turned from brass, so
// light rolls over its shoulder. 2*Sides triangles.
static void Jewel(FNightBuild& B,int Id,V Seat,double Radius,double Tall,FPaint Paint,int Sides=7)
{
    Blown(B,Id,Seat,FQuat::Identity,{{0.,0.,Paint},{Radius,.36*Tall,Paint,false,true},{0.,Tall}},Sides);
}
static void Crystal(FNightBuild& B,int Id,const FQuarrySet& Set,V Foot,V Lean,double Length,double Radius,int Sides=6)
{
    Carved(B,Id,Foot,Toward(Lean),{{.82*Radius,0.,Set.Gem},{Radius,.7*Length,Set.Point},{0.,Length}},Sides,.09,Length);
}
// Paper in one round belly, brightest at the waist, with a dark cap at either end.
// People look up at it, so most of the corners go to the belly and the foot. Sides
// go round the waist. 90 triangles with 11, or 76 with 9.
static void Lantern(FNightBuild& B,int Id,V Hook,double R,int Sides=11)
{
    const V Heart=Hook-V(0,0,1.9*R);
    const int Low=Share(.6,Sides),Neck=Share(.75,Sides),Lid=Share(.45,Sides);
    B.Kindle(Id,B.At(Heart),R);
    Spar(B,Id,Hook,Heart+V(0,0,R),1.4,1.4,Plum,3);
    Blown(B,Id,Heart,FQuat::Identity,{{0.,-1.1*R,Plum},{.54*R,-.9*R,Plum,false,false,Low},{.54*R,-.9*R,Ember,true,false,Low},
        {.91*R,-.46*R,Blend(Ember,Flame,.62f),true,false,Sides},{R,.02*R,Flame,true},{.85*R,.52*R,Ember,false,false,Neck},
        {.52*R,.84*R,Plum,false,false,Lid},{0.,1.12*R}},Sides);
}

// Leans in the local XZ plane, and belongs to whatever it leans on. Sides are
// those of a rung.
static void Ladder(FNightBuild& B,int Id,V Foot,V Head,int Sides=3)
{
    for(int S:{-1,1})Spar(B,Id,Foot+V(0,S*22.,0),Head+V(0,S*17.,0),4.5,4.,Umber,4);
    for(int J=1;J<7;++J)
    {
        const V Rung=FMath::Lerp(Foot,Head,J/7.);
        Spar(B,Id,Rung-V(0,20,0),Rung+V(0,20,0),2.8,2.8,Brass,Sides);
    }
}
// The same trade wind fills every pennant and net, whichever way a camp faces.
static V Downwind(const FNightBuild& B)
{
    return B.Heading.UnrotateVector(V(.86,.51,0)).GetSafeNormal();
}

// A geode sawn open. Rind, frost, blue and a dark hollow are four broad
// rings, so the face still reads as one jewel from the drop. Its back is rough
// stone in flat facets. The sawn face is polished, and Sides go round it. The
// rings inside that outline make do with a share of them.
static void Geode(FNightBuild& B,int Id,const FQuarrySet& Set,V Centre,V Face,double R,double Phase,int Sides)
{
    const FQuat Axis=Toward(Face);
    const V Out=Axis.GetAxisZ();
    const FTurn Shoulder{.94*R,-.26*R,Rind},Brink{R,0.,Rind};
    Carved(B,Id,Centre,Axis,{{0.,-.86*R,Rind},{.6*R,-.66*R,Rind},Shoulder},12,.07,Phase);
    Hewn(B,Id,Centre,Axis,Shoulder,12,Brink,Sides,.07,Phase);
    const int Pale=Share(.7,Sides),Blue=Share(.62,Sides),Dark=Share(.46,Sides);
    Blown(B,Id,Centre,Axis,{Brink,{.87*R,.03*R,Frost,true,false,Pale},{.74*R,-.04*R,Vein,false,false,Blue},{.74*R,-.04*R,Set.Gem,true,false,Blue},
        {.5*R,-.3*R,Shaded(Set.Gem,.5f),false,false,Dark},{.5*R,-.3*R,Hollow,false,false,Dark},{0.,-.4*R}},Sides,.07,Phase);
    for(int J=0;J<6;++J)
    {
        const V Edge=Axis.RotateVector(Ray(J*Round/6.+Phase));
        Crystal(B,Id,Set,Centre+Edge*(.55*R)-Out*(.26*R),Out-Edge*.6,R*(J%2?.48:.66),.13*R,5);
    }
    Crystal(B,Id,Set,Centre-Out*(.38*R),Out,.92*R,.19*R);
    B.Block(Id,Centre-Out*(.4*R),V(.74*R,.74*R,.43*R),Axis);
}

// Two plank wheels and a pair of shafts resting on the ground. The stone
// needs the cart, and rolls away with it.
static void GeodeCart(FQuarrySet& Set,FNightBuild B)
{
    const int Cart=B.Panel(Part::Timber),Stone=B.Panel(Part::Masonry,180);
    B.RestOn(Stone,Cart);
    B.Block(Cart,V(0,0,43),V(92,112,49));
    Crate(B,Cart,V(95,0,86),V(4,86,18),Set.Cloth,NoFoot);
    Crate(B,Cart,V(0,0,76),V(92,84,8),Umber,NoFore|NoFoot);
    Crate(B,Cart,V(0,0,57),V(9,106,9),Plum,NoRight|NoLeft|NoTop|NoFoot);
    for(int S:{-1,1})
    {
        Crate(B,Cart,V(-3,S*84.,95),V(94,4,11),Set.Cloth,NoFoot);
        // The tyre is rolled over on the side that shows.
        Blown(B,Cart,V(0,S*105.,56),Toward(V(0,S,0)),{{0.,-7.,Plum},{62.,-7.,Plum},{62.,7.,Plum,false,true},
            {50.,7.,Set.Stripe,false,false,15},{15.,4.,Brass,false,false,7},{0.,15.}},20);
        Spar(B,Cart,V(-76,S*60.,74),V(-212,S*44.,4),6.5,5.,Plum,5);
    }
    Mat(B,Cart,V(-196,-58,12),116.,5.,Brass,6,4);
    Geode(B,Stone,Set,V(8,0,172),V(.88,0,.47),92.,Set.Craft.FRandRange(0.f,6.28f),20);
}

// The rear canvas is a windbreak down to the salt and the front lifts into an
// awning. Three sides stay open, with 249 cm under the lowest pennant.
static void AssayTent(FQuarrySet& Set,FNightBuild B)
{
    const int Frame=B.Panel(Part::Timber),Sail=B.Panel(Part::Roof),Bench=B.Panel(Part::Timber,120);
    B.RestOn(Sail,Frame);
    auto Sweep=[](double Y){return 18.*FMath::Square(Y/178.);};
    B.Block(Frame,V(-20,0,196),V(9,9,208));
    // The posts stand at eye level and are round. Canvas covers the ridge pole.
    Spar(B,Frame,V(-20,0,-12),V(-20,0,404),9.,6.5,Plum,8);
    Jewel(B,Frame,V(-20,0,400),12.,34.,Brass);
    // The canvas lies on the ridge pole, so only the belly of it is there.
    Drape(B,Frame,4,3,Plum,[&](int J,int K)
    {
        const double Y=J*89.-178.,Angle=-.5*Round*K/3.;
        return V(-20.+6.*cos(Angle),Y,337.+Sweep(Y)+6.*sin(Angle));
    },[](int,int){return 1.;});
    for(int S:{-1,1})
    {
        B.Block(Frame,V(143,S*166.,133),V(7,7,145));
        Spar(B,Frame,V(148,S*166.,-12),V(138,S*166.,282),7.,5.,Plum,8);
        Jewel(B,Frame,V(138,S*166.,279),8.,20.,Brass);
        Carved(B,Frame,V(-20,S*177.,355),Toward(V(0,S,.2)),{{8.,-3.,Brass},{0.,16.}},5);
        Spar(B,Frame,V(-20,S*174.,352),V(-64,S*218.,-6),2.,2.,Rope,3);
    }
    Spar(B,Frame,V(139,164,258),V(140,198,275),3.,2.5,Plum,4);
    Lantern(B,Frame,V(140,196,274),12.);
    Canvas(B,Sail,8,2,Set.Cloth,Set.Stripe,[&](double U,double T)
    {
        const double Y=FMath::Lerp(176.,-176.,U);
        return V(-20.+164.*T,Y,FMath::Lerp(346.+Sweep(Y),268.+.5*Sweep(Y),T)-30.*T*(1.-T));
    });
    Canvas(B,Sail,8,2,Set.Cloth,Set.Stripe,[&](double U,double T)
    {
        const double Y=FMath::Lerp(-176.,176.,U);
        return V(-20.-172.*T,Y,FMath::Lerp(346.+Sweep(Y),6.,T)-90.*T*(1.-T));
    });
    for(int J=0;J<8;++J)
    {
        const double Y=J*44.-176.;
        auto Hem=[&](double At,double Drop){return B.At(V(144,At,268.+.5*Sweep(At)-Drop));};
        const V Tab[]={Hem(Y,0.),Hem(Y+8.,13.),Hem(Y+22.,19.),Hem(Y+36.,13.),Hem(Y+44.,0.)};
        Pane(B.Art(Sail),Tab,B.Heading.GetAxisX(),Sailcloth(J%2?Set.Cloth:Set.Stripe));
    }
    B.Block(Sail,V(62,0,306),V(92,176,6),FQuat(V::RightVector,.459));
    B.Block(Sail,V(-106,0,164),V(186,176,6),FQuat(V::RightVector,-1.109));
    // The assayer weighs one sample against brass. Others wait in a tray.
    B.Block(Bench,V(46,0,45),V(37,112,51));
    Crate(B,Bench,V(46,0,90),V(38,114,6),Umber,NoFoot);
    Crate(B,Bench,V(80,0,66),V(2,100,18),Set.Stripe,NoTop|NoFoot);
    for(int S:{-1,1})
    {
        Stub(B,Bench,V(46,S*88.,39),V(28,8,45),Plum);
        // People look down into the dish, so its inside is what shows. The beam tapers
        // from the post out to the stem of either one.
        const V Dish(44,S*32.-58.,112.+S*6.);
        Blown(B,Bench,Dish,FQuat::Identity,{{15.,6.,Brass},{0.,0.,Brass}},12);
        Spar(B,Bench,Dish,Dish+V(0,0,34),1.3,1.3,Brass,3);
        Spar(B,Bench,V(44,-58,146),Dish+V(0,0,34),3.2,1.4,Brass,5);
    }
    Spar(B,Bench,V(44,-58,95),V(44,-58,150),4.,2.5,Brass,5);
    Crate(B,Bench,V(46,52,98),V(27,50,3),Ivory,NoFoot);
    for(int J=0;J<4;++J)
        Crystal(B,Bench,Set,V(46.+(J%2?9.:-9.),14.+J*25.,99),V(.12*J-.2,.1,1),26.+(J*17)%23,8.+J%3,5);
}

// Sawn salt with one blue block strapped on top. Its colliders are the
// visible blocks, so it makes honest crouching cover.
static void SaltStack(FQuarrySet& Set,FNightBuild B)
{
    const int Id=B.Panel(Part::Masonry,170);
    const FQuat Askew(V::UpVector,Set.Plan.FRandRange(-.22f,.22f));
    const V Prize(-2,-16,90);
    B.Block(Id,V(0,0,27),V(43,116,35));
    Sawn(B,Id,V(-2,-60,27),V(43,55,35),4.,Frost);
    Sawn(B,Id,V(2,59,27),V(42,57,35),4.,Vein);
    Sawn(B,Id,Prize,V(37,62,29),3.,Set.Gem,Askew);
    B.Block(Id,Prize,V(37,62,29),Askew);
    for(int S:{-1,1})Crate(B,Id,Prize+Askew.RotateVector(V(0,S*36.,0)),V(38.5,5,30.5),Rope,NoFoot,Askew);
    // The head of the pick is forged out to a point at either end.
    Spar(B,Id,V(70,76,-4),V(40,84,102),3.2,3.2,Umber,4);
    const V Eye(41,84,101);
    const FQuat Cant(V::ForwardVector,.14);
    const FKnot Pick[]={{Eye+Cant.RotateVector(V(0,-31,-9)),0.,Plum},{Eye+Cant.RotateVector(V(0,-17,-1.5)),3.,Plum},{Eye+V(0,0,1),4.8,Plum},
        {Eye+Cant.RotateVector(V(0,17,-1.5)),3.,Plum},{Eye+Cant.RotateVector(V(0,31,-9)),0.,Plum}};
    Cane(B,Id,Pick,5);
    Crystal(B,Id,Set,V(54,-92,-6),V(.5,-.2,1),46.,13.,5);
    Crystal(B,Id,Set,V(60,-64,-5),V(.3,.4,1),30.,10.,5);
}

// Three polished slices of one stone. From the road they are a row of moons, so
// most of the corners go to their outlines. Tight is for a camp that also has
// to pay for a sled.
static void AgateStand(FQuarrySet& Set,FNightBuild B,bool Tight)
{
    const int Id=B.Panel(Part::Masonry,150);
    const FQuat Lean=Toward(V(.978,0,.208));
    const double Phase=Set.Craft.FRandRange(0.f,6.28f);
    B.Block(Id,V(-2,0,84),V(78,118,12),Lean);
    Crate(B,Id,V(8,0,9),V(32,126,14),Plum,NoFoot);
    for(int S:{-1,1})Spar(B,Id,V(-62,S*62.,-8),V(-14,S*62.,138),6.,5.,Umber);
    // The rind leans in to a front edge that is polished round. Each ring deepens
    // toward the next.
    auto Slice=[&](V Heart,double R,int Sides)
    {
        const int Blue=Share(.7,Sides),Dark=Share(.44,Sides);
        Blown(B,Id,Heart,Lean,{{0.,-6.,Rind},{R,-6.,Rind},{.945*R,5.5,Rind,false,true,Sides},{.945*R,5.5,Frost,true,true,Sides},
            {.74*R,7.,Vein,false,false,Blue},{.74*R,7.,Set.Gem,true,false,Blue},{.4*R,7.,Shaded(Set.Gem,.55f),false,false,Dark},
            {.4*R,7.,Hollow,false,false,Dark},{0.,7.}},Sides,.05,Phase+R);
    };
    Slice(V(-2,-48,102),80.,Tight?14:24);
    Slice(V(14,60,84),62.,Tight?12:20);
    Slice(V(30,8,60),38.,Tight?10:16);
}

// Raked salt with a shovel left in it. Two stacked colliders follow the slope.
static void SaltHeap(FQuarrySet& Set,FNightBuild B)
{
    const int Id=B.Panel(Part::Masonry,130);
    const double R=Set.Plan.FRandRange(90.f,106.f),H=Set.Plan.FRandRange(138.f,166.f);
    // Loose salt slumps in a soft cone, with the furrows of the rake down it.
    Blown(B,Id,V::ZeroVector,FQuat::Identity,{{R,-12.,Vein,true},{.86*R,.13*H,Shaded(Frost,.92f),true},{.6*R,.47*H,Frost,true},
        {.3*R,.8*H,Frost},{0.,H}},14,.08,Set.Craft.FRandRange(0.f,6.28f),.05f);
    B.Block(Id,V(0,0,.18*H),V(.64*R,.64*R,.23*H));
    B.Block(Id,V(0,0,.6*H),V(.36*R,.36*R,.23*H));
    const V Grip(.5*R,.6*R,1.2*H);
    Spar(B,Id,V(.2*R,.3*R,.5*H),Grip,3.2,3.2,Umber,4);
    const FKnot Handle[]={{Grip-V(0,15,0),0.,Plum},{Grip-V(0,13,0),3.6,Plum},{Grip+V(0,13,0),3.6,Plum},{Grip+V(0,15,0),0.,Plum}};
    Cane(B,Id,Handle,5);
    Crystal(B,Id,Set,V(.5*R,-.5*R,.02*H),V(.6,-.5,1),.62*R,14.,5);
    Crystal(B,Id,Set,V(-.6*R,-.3*R,0),V(-.7,-.2,1),.5*R,12.,5);
    // A cloth marker claims the heap for its raker.
    Spar(B,Id,V(0,0,.9*H),V(0,0,H+78.),2.6,2.2,Plum,4);
    const V Breeze=Downwind(B);
    Canvas(B,Id,2,1,Set.Cloth,Set.Stripe,[&](double U,double T)
    {
        return Breeze*(3.+46.*U)+V(0,0,H+76.-38.*T+(T-.5)*24.*U);
    },1,false);
}

// Everything a nomad family owns, roped on one sled. Two soft packs and a pair
// of mats ride on it, with one jar. Tight is for a camp that also has to pay
// for the agates.
static void SledPack(FQuarrySet& Set,FNightBuild B,bool Tight)
{
    const int Id=B.Panel(Part::Prop,130),Cols=Tight?5:7;
    B.Block(Id,V(0,0,56),V(45,112,60));
    for(int S:{-1,1})
    {
        const double X=S*34.;
        if(Tight)
        {
            Crate(B,Id,V(X,0,4),V(6,128,10),Plum,NoFoot);
            continue;
        }
        // Each runner is one bent pole, and its nose curls up. Along the ground only its
        // back is there.
        B.Art(Id).Lathe(B.At(V(X,-128,3)),0.,210.,9.,9.,Plum,2,-.5*Round,0.,B.Turn(Toward(V::RightVector)));
        const FKnot Nose[]={{V(X,82,3),9.,Plum},{V(X,115,11),8.,Plum},{V(X,130,33),6.,Plum},{V(X,131,46),0.,Plum}};
        Cane(B,Id,Nose,4,V::RightVector);
        const V Butt[]={B.At(V(X,-128,12)),B.At(V(X-9.,-128,3)),B.At(V(X,-128,-6)),B.At(V(X+9.,-128,3))};
        Pane(B.Art(Id),Butt,-B.Heading.GetAxisY(),Shaded(Plum,1.2f));
    }
    // A corner of a pack in halves of its width and in its height, over the top
    // from one foot to the other. It tucks in a little where it stands.
    auto Bulk=[Cols](int K)
    {
        const double Angle=.5*Round*(1.-double(K)/Cols),X=cos(Angle);
        return FVector2D(FMath::Sign(X)*FMath::Sqrt(FMath::Abs(X))*(K%Cols?1.:.94),FMath::Sqrt(FMath::Max(0.,sin(Angle))));
    };
    // Rows are places along the pack and its girth there. It swells between the
    // ropes and rounds off toward either end.
    auto Pack=[&](V Foot,double Wide,double Tall,double Turned,FPaint Dye,TConstArrayView<FVector2D> Rows)
    {
        const FQuat Way(V::UpVector,Turned);
        Drape(B,Id,Rows.Num()-1,Cols,Sailcloth(Dye),[&](int J,int K)
        {
            const double Along=Rows[J].X,Girth=Rows[J].Y;
            if(Girth<=0.)return Foot+Way.RotateVector(V(0,Along,0));
            const FVector2D Place=Bulk(K);
            return Foot+Way.RotateVector(V(Wide*Girth*Place.X,Along,Tall*(.3+.7*Girth)*Place.Y));
        },[&](int J,int K){return (.74+.34*Bulk(K).Y)*(Rows[J].Y<.95?.9:1.);});
    };
    const FVector2D Broad[]={{-63.5,0.},{-62.,.8},{-53.,1.},{-36.,.92},{-2.,1.03},{32.,.92},{53.,1.},{62.,.82},{63.5,0.}};
    Pack(V(0,-44,12),44.,76.,0.,Set.Cloth,Broad);
    // The near end of this one is buried in the other.
    const FVector2D Short[]={{-50.,.8},{-38.,1.},{-2.,1.05},{34.,1.},{44.,.82},{45.5,0.}};
    Pack(V(2,64,12),40.,60.,.07,Set.Stripe,Short);
    Mat(B,Id,V(-15,-106,105),138.,18.,Set.Stripe,Tight?10:12,Tight?7:9);
    Mat(B,Id,V(20,-92,103),116.,16.,Umber,Tight?10:12,Tight?7:9);
    // Flat ropes run from one runner to the other, drawn tight over both mats.
    static constexpr double Lash[][2]={{-41.,4.},{-38.8,70.},{-33.8,107.4},{-27.5,119.},{-14.,123.8},{21.9,119.7},{33.5,113.},{36.9,102.5},{39.,70.},{41.,4.}};
    for(double Y:{-80.,-12.})
        Drape(B,Id,9,1,Rope,[Y](int J,int K){return V(Lash[J][0],Y+(K?-4.5:4.5),Lash[J][1]);},
            [](int J,int){return J<2 || J>7?.86:1.08;});
    Blown(B,Id,V(4,66,71),FQuat::Identity,{{18.,0.,Umber,false,false,7},{31.,22.,Set.Gem},{25.,45.,Umber,false,false,9},{11.,56.,Ivory,false,false,6},
        {14.,64.,Plum,false,true,Tight?6:8},{0.,64.}},Tight?10:12);
}

static void Windbreak(FQuarrySet& Set,FNightBuild B)
{
    const int Id=B.Panel(Part::Prop,110);
    B.Block(Id,V(0,0,106),V(5,126,94));
    for(int S:{-1,1})
    {
        Spar(B,Id,V(0,S*128.,-12),V(0,S*132.,218),6.5,5.,Plum);
        Jewel(B,Id,V(0,S*132.,214),9.,24.,Brass);
        Spar(B,Id,V(0,S*131.,196),V(-72,S*138.,-6),2.,2.,Rope,4);
    }
    // The wind has pushed a shallow belly into the cloth.
    auto Head=[](double Y){return 190.+10.*FMath::Square(Y/127.);};
    auto Belly=[&](double Y,double Z)
    {
        const double Down=FMath::Clamp((Head(Y)-Z)/(Head(Y)-13.),0.,1.);
        return 1.-6.*sin(.5*Round*Down)*(1.-FMath::Square(Y/127.));
    };
    Canvas(B,Id,8,2,Set.Cloth,Set.Stripe,[&](double U,double T)
    {
        const double Y=FMath::Lerp(127.,-127.,U),Z=FMath::Lerp(Head(Y),13.,T);
        return V(Belly(Y,Z),Y,Z);
    });
    // An applique crystal on both faces of the cloth. It is creased across the
    // middle and follows the belly.
    for(int S:{-1,1})
    for(int Layer=0;Layer<2;++Layer)
    {
        const double Proud=S>0?2.+Layer:-3.-Layer,W=Layer?20.:38.,H=Layer?38.:66.;
        auto On=[&](double Y,double Z){return B.At(V(Belly(Y,Z)+Proud,Y,Z));};
        const V Heart=On(0,104),Edge[]={On(-S*W,104),On(0,104.-H),On(S*W,104),On(0,104.+H)};
        for(int J=0;J<4;++J)Facet(B.Art(Id),Heart,Edge[J],Edge[(J+1)%4],Layer?Set.Gem:Ivory);
    }
}

// Three legs cross through one lashing and carry all the weight. The gem
// hangs plumb from its pulley, above the skids where it will land.
static void PrismHoist(FQuarrySet& Set,FNightBuild B)
{
    const int Legs=B.Panel(Part::Timber),Load=B.Panel(Part::Glass,130);
    B.RestOn(Load,Legs);
    const V Crown(-14,0,470),Axle(45,0,112);
    for(V Foot:{V(66,-152,-12),V(66,152,-12),V(-238,0,-12)})
    {
        const V Leg=Crown-Foot;
        Spar(B,Legs,Foot,Crown+Leg*.07,12.,8.,Plum,10);
        Blown(B,Legs,Crown+Leg*.07,Toward(Leg),{{9.4,-3.,Brass},{0.,16.}},8);
        B.Block(Legs,Foot+Leg*.5,V(9,9,Leg.Size()*.5),Toward(Leg));
    }
    Blown(B,Legs,Crown,FQuat::Identity,{{13.,-17.,Shaded(Rope,.7f),true,false,6},{21.,-11.,Rope,false,true},{22.5,0.,Shaded(Rope,1.08f),false,true},
        {21.,11.,Rope,false,true},{13.,17.,Rope,false,false,6}},10);
    // The windlass. Its spool flares to a cheek at either end, and the rope between
    // them is wound a little fuller in the middle.
    Spar(B,Legs,Axle-V(0,131,0),Axle+V(0,131,0),9.,9.,Umber,9);
    Blown(B,Legs,Axle,Toward(V(0,1,0)),{{9.,-42.,Umber,false,false,7},{23.,-39.,Umber,false,true},{16.8,-36.4,Rope,false,false,12},{18.6,0.,Rope,false,false,13},
        {16.8,36.4,Umber,false,false,12},{23.,39.,Umber,false,true},{9.,42.,Umber,false,false,7}},14);
    // The pulley hangs low enough to turn between the legs.
    const V Sheave=Crown-V(0,0,96),Hook(Sheave.X-24.,0,312);
    const V Plumb(Hook.X,0,0);
    for(int S:{-1,1})
    {
        // The two cranks are half a turn apart. Each is one bent bar, which runs from a
        // brass boss on the axle to a wooden grip and swings clear of the leg.
        const V Boss=Axle+V(0,S*131.,0),Throw=V(.479,0,.878)*(34.*S),Out(0,S,0);
        Blown(B,Legs,Boss,Toward(Out),{{9.2,-8.,Brass},{11.4,2.,Brass,false,true},{0.,6.5}},8);
        const FKnot Bar[]={{Boss,4.4,Brass},{Boss+Throw*.84,3.4,Brass},{Boss+Throw+Out*5.,3.1,Brass},{Boss+Throw+Out*5.,3.1,Umber},
            {Boss+Throw+Out*27.,3.9,Umber},{Boss+Throw+Out*29.5,0.,Umber}};
        Cane(B,Legs,Bar,6);
        Crate(B,Legs,Plumb+V(0,S*36.,1),V(66,12,6),Umber,NoFoot);
    }
    // A turned wheel with rolled flanges and a groove for the rope. Its flanks deepen
    // toward the pin, where a forged strap holds it and goes up into the lashing.
    Blown(B,Legs,Sheave,Toward(V(0,1,0)),{{0.,-12.,Brass,true},{7.,-6.8,Shaded(Brass,.7f),true,false,6},Lip(27.,-5.6,Brass),{21.6,0.,Shaded(Brass,.6f),true},
        Lip(27.,5.6,Brass),{7.,6.8,Shaded(Brass,.7f),true,false,6},{0.,12.,Brass}},14);
    const FKnot Strap[]={{Sheave+V(0,-8.6,0),2.6,Plum},{Sheave+V(0,-10,30),2.6,Plum},{Crown-V(0,0,12),2.6,Plum},{Sheave+V(0,10,30),2.6,Plum},{Sheave+V(0,8.6,0),2.6,Plum}};
    Cane(B,Legs,Strap,4);
    // The rope comes off the top of the spool, runs into the groove from the front and
    // drops behind the wheel, plumb over the skids.
    const FKnot Haul[]={{V(60,0,105),2.4,Rope},{Sheave+V(21.8,0,10.1),2.4,Rope},{Sheave+V(5,0,14),2.4,Rope}};
    Cane(B,Legs,Haul,5);
    Spar(B,Load,Sheave+V(-24,0,6),Hook,2.4,2.4,Rope,5);
    Carved(B,Load,Plumb,FQuat::Identity,{{0.,112.,Set.Gem},{40.,130.,Set.Gem},{54.,166.,Set.Gem},
        {54.,250.,Set.Point},{34.,286.,Set.Point},{0.,292.}},6,.05,1.);
    // A brass belt closes on the shoulder of the gem. Three ropes run from it, over
    // the edge of the crown and into one turned bob.
    Carved(B,Load,Plumb,FQuat::Identity,{{54.3,231.,Brass},{60.,240.,Brass},{54.3,251.}},6,.05,1.);
    Blown(B,Load,Hook,FQuat::Identity,{{0.,-6.,Brass},{5.6,1.,Brass,false,true},{2.8,8.,Brass,false,false,5}},6);
    for(int J=0;J<3;++J)
    {
        // Every rope lies along a corner of the gem, which is as uneven as the gem is.
        const double Angle=J*Round/3.;
        const FKnot Sling[]={{Hook,2.,Rope},{Plumb+Rim({35.8,289.},Angle,.05,1.),2.,Rope},{Plumb+Rim({58.6,241.},Angle,.05,1.),2.,Rope}};
        Cane(B,Load,Sling,3);
    }
    B.Block(Load,Plumb+V(0,0,202),V(45,45,88));
}

// A frame saw stopped halfway through a blue log. The gap below the log is
// real, and so is the notch of the two trestles that hold it.
static void SawCradle(FQuarrySet& Set,FNightBuild B)
{
    const int Rest=B.Panel(Part::Timber),Log=B.Panel(Part::Glass,140);
    B.RestOn(Log,Rest);
    for(double Y:{-104.,88.})
    {
        B.Block(Rest,V(0,Y,30),V(46,11,40));
        Crate(B,Rest,V(0,Y,4),V(60,11,9),Plum,NoFoot);
        for(int S:{-1,1})Crate(B,Rest,V(S*24.,Y,40),V(7,9,58),Umber,NoFoot,FQuat(V::RightVector,.62*S));
    }
    // Both of the sawn faces have their edges planed off.
    Carved(B,Rest,V(78,88,38),Toward(V(.86,0,.5)),{{0.,-6.,Vein},{40.6,-6.,Set.Gem},{44.,-2.8,Set.Gem},{44.,2.8,Set.Gem},{40.6,6.,Vein},{0.,6.}},6);
    Carved(B,Log,V(0,-178,90),Toward(V(0,1,0)),{{0.,0.,Vein},{42.6,0.,Set.Gem},{46.,3.6,Set.Gem},{46.,262.,Set.Point},{0.,350.}},6);
    B.Block(Log,V(0,-6,90),V(40,166,39));
    // The blade is toothed on either side of the log.
    Crate(B,Log,V(0,-142,116),V(98,1.3,9),Frost,NoFore|NoRear);
    for(int S:{-1,1})for(int J=0;J<7;++J)for(int T:{-1,1})
    {
        auto Edge=[&](double X,double Z){return B.At(V(S*(38.+7.6*(J+X)),-142.+.6*T,Z));};
        const V Root=Edge(0.,107.),Next=Edge(1.,107.);
        Facet(B.Art(Log),S*T>0?Root:Next,S*T>0?Next:Root,Edge(.5,101.5),Shaded(Frost,.9f));
    }
    // A turned brace keeps the cheeks of the frame apart. The rope above it pulls their
    // horns together, and a toggle through the twist holds it tight against the brace.
    const FKnot Brace[]={{V(-93,-142,172),4.4,Umber},{V(0,-142,172),6.2,Umber},{V(93,-142,172),4.4,Umber}};
    Cane(B,Log,Brace,6);
    const FKnot Cord[]={{V(-101,-142,218),2.4,Rope},{V(-44,-142,217),2.9,Rope},{V(0,-142,216),4.2,Shaded(Rope,1.08f)},{V(44,-142,217),2.9,Rope},{V(101,-142,218),2.4,Rope}};
    Cane(B,Log,Cord,6);
    const FKnot Toggle[]={{V(0,-144,231),0.,Umber},{V(0,-143.4,227),3.,Umber},{V(0,-133.6,171),2.4,Umber},{V(0,-132.8,165),0.,Umber}};
    Cane(B,Log,Toggle,6);
    // The cheeks are bent like a bow. The blade ends inside them, on a brass pin.
    for(int S:{-1,1})
    {
        const FPaint Dye=Set.Cloth;
        auto On=[S](double X,double Z){return V(S*X,-142,Z);};
        const FKnot Cheek[]={{On(92,92),0.,Shaded(Dye,.8f)},{On(93,97),4.2,Shaded(Dye,.84f)},{On(97,116),6.2,Dye},{On(95,146),6.,Dye},{On(94,174),6.6,Dye},
            {On(97,204),5.4,Dye},{On(105,226),3.6,Shaded(Dye,1.12f)},{On(110,232),0.,Shaded(Dye,1.12f)}};
        Cane(B,Log,Cheek,7);
        for(int T:{-1,1})Blown(B,Log,V(S*97.,-142.+T*3.7,116.),Toward(V(0,T,0)),{{4.8,0.,Brass},{0.,7.}},8);
    }
}

// Four metres of assay scale. The beam really dips toward the heavier pan,
// and both hanging loads keep the same rope length.
static void GreatBalance(FQuarrySet& Set,FNightBuild B)
{
    const int Mast=B.Panel(Part::Timber),Rough=B.Panel(Part::Glass,120),Weights=B.Panel(Part::Prop,110);
    B.RestOn(Rough,Mast);
    B.RestOn(Weights,Mast);
    B.Block(Mast,V(0,0,13),V(48,48,25));
    B.Block(Mast,V(0,0,206),V(12,12,170));
    Carved(B,Mast,V::ZeroVector,FQuat::Identity,{{66.,-10.,Rind},{56.,24.,Frost},{46.,36.,Set.Cloth},{0.,38.}},8);
    Spar(B,Mast,V(0,0,34),V(0,0,376),14.,10.,Plum,10);
    Jewel(B,Mast,V(0,0,370),22.,66.,Brass,9);
    const V Pivot(0,0,352);
    const FQuat Dip(V::ForwardVector,.13);
    B.Box(Mast,Pivot,V(8,176,9),Umber,Dip);
    Crate(B,Mast,Pivot+Dip.GetAxisZ()*12.,V(5,118,4),Brass,NoFoot,Dip);
    Blown(B,Mast,Pivot,Toward(V(1,0,0)),{{0.,-18.,Brass},{29.,-12.,Brass,false,true},{29.,12.,Brass,false,true},{0.,18.}},16);
    for(int S:{-1,1})
    {
        const int Id=S<0?Rough:Weights;
        const V Hook=Pivot+Dip.RotateVector(V(0,S*170.,-6));
        const V Pan(0,Hook.Y,Hook.Z-272.);
        // A spun dish with a rolled rim. The load stands on its floor, and it hangs too
        // low for anybody to see it from beneath.
        Blown(B,Id,Pan,FQuat::Identity,{{58.,8.,Brass,false,false,14},Lip(66.,19.,Brass),{57.,12.6,Shaded(Brass,.78f),false,false,14},{0.,12.2}},20);
        for(int J=0;J<3;++J)Spar(B,Id,Hook,Pan+Ray(J*Round/3.+.5,62.,16.),1.8,1.8,Rope,3);
        if(S<0)
        {
            Crystal(B,Id,Set,Pan+V(0,2,8),V(.06,.1,1),150.,31.);
            Crystal(B,Id,Set,Pan+V(24,-24,8),V(.5,-.3,1),84.,19.);
            Crystal(B,Id,Set,Pan+V(-20,24,8),V(-.4,.5,1),70.,17.);
            B.Block(Id,Pan+V(0,0,76),V(44,44,80));
        }
        else
        {
            // Two turned weights, the upper one with a knob to lift it by.
            Blown(B,Id,Pan+V(0,0,12),FQuat::Identity,{{45.,0.,Brass},{43.,26.,Umber,false,true},{28.,30.,Brass,false,false,13},
                {26.,55.,Umber,false,true,13},{8.,60.,Brass,false,false,6},{13.,67.,Brass,false,true,9},{0.,74.}},18);
            B.Block(Id,Pan+V(0,0,38),V(46,46,40));
        }
    }
}

// The lens faces the island's key light. Its focus lands on a crucible of
// melting salt, so the glow in the pot has an actual cause.
static void SunLens(FQuarrySet& Set,FNightBuild B)
{
    const int Yoke=B.Panel(Part::Timber),Lens=B.Panel(Part::Glass,120),Pot=B.Panel(Part::Prop,110);
    B.RestOn(Lens,Yoke);
    const V Sun(.819,0,.574),Hub(20,0,206);
    const FQuat Aim=Toward(Sun);
    for(int S:{-1,1})
    {
        const V Foot(20,S*122.,-12);
        B.Block(Yoke,Foot+V(0,0,116),V(9,9,116));
        Spar(B,Yoke,Foot,Foot+V(0,0,234),10.,8.,Plum,8);
        Jewel(B,Yoke,Foot+V(0,0,230),14.,32.,Brass);
        // The hoop swings on a pin through the post, which has a brass head outside.
        Blown(B,Yoke,V(Hub.X,S*125.6,Hub.Z),Toward(V(0,S,0)),{{7.,0.,Brass},{0.,8.4}},10);
        Crate(B,Yoke,V(8,S*122.,4),V(88,10,11),Umber,NoFoot);
    }
    Crate(B,Yoke,V(-62,0,4),V(9,120,8),Umber,NoRight|NoLeft|NoFoot);
    constexpr int Hoop=32;
    Blown(B,Lens,Hub,Aim,{{100.,-9.,Brass,false,false,Hoop},{114.,-9.,Brass,false,true},{114.,9.,Set.Cloth,false,true},
        {100.,9.,Brass,false,false,Hoop},{100.,-9.,Brass,false,false,Hoop}},Hoop);
    // Ground glass, clear in the middle and deep blue at the rim. The hoop hides
    // that rim, so it can do with fewer corners than the hoop.
    Blown(B,Lens,Hub,Aim,{{0.,-24.,Set.Point,true},{50.,-18.5,Set.Gem,true},{84.,-8.,Set.Gem,true},{102.,0.,Shaded(Set.Gem,.72f),true},
        {84.,8.,Set.Gem,true},{50.,18.5,Shaded(Set.Point,.9f),true},{0.,24.,Set.Point}},20);
    B.Block(Lens,Hub,V(86,86,16),Aim);
    const V Focus=Hub-Sun*((Hub.Z-70.)/Sun.Z);
    const V Foot(Focus.X,0,0);
    Blown(B,Pot,Foot,FQuat::Identity,{{32.,-8.,Rind,false,false,12},{46.,28.,Rind,false,false,16},{48.,56.,Brass,false,false,20},{51.,61.5,Brass,false,true},
        {45.,66.,Brass,false,true,20},{40.,61.5,Flame,true,false,14},{0.,60.,Spore}},20);
    B.Block(Pot,Foot+V(0,0,30),V(40,40,38));
    for(int S:{-1,1})Crate(B,Pot,Foot+V(14,S*68.,5),V(28,11,9),S<0?Set.Gem:Set.Point,NoFoot,FQuat(V::UpVector,.3*S));
}

// Half of one giant stone. Its other half waits across the lane.
static void GeodeHalf(FQuarrySet& Set,FNightBuild B,double R,double Phase)
{
    const int Id=B.Panel(Part::Masonry,320);
    Geode(B,Id,Set,V(0,0,.6*R),V(.96,0,.28),R,Phase,28);
    // This line touches the shoulder of the rind and tops the rim.
    Ladder(B,Id,V(-1.59*R,.12*R,-8),V(-.41*R,.12*R,1.66*R),4);
}

// Raw prisms still in the ground. Three colliders follow the two tall
// crystals and the shoulder-high mass around their feet.
static void Outcrop(FQuarrySet& Set,FNightBuild B)
{
    const int Id=B.Panel(Part::Masonry);
    const double Tall=Set.Plan.FRandRange(285.f,350.f);
    auto Grow=[&](V Foot,V Lean,double Length,double R)
    {
        Crystal(B,Id,Set,Foot,Lean,Length,R);
        if(Length>.65*Tall)
            B.Block(Id,Foot+Lean.GetSafeNormal()*(.46*Length),V(.8*R,.8*R,.46*Length),Toward(Lean));
    };
    Grow(V(0,0,-14),V(.1,.06,1),Tall,46.);
    Grow(V(-34,62,-12),V(-.12,.4,1),.7*Tall,36.);
    Grow(V(24,-66,-12),V(.2,-.46,1),.58*Tall,33.);
    Grow(V(60,28,-10),V(.6,.2,1),.4*Tall,26.);
    Grow(V(-58,-34,-10),V(-.55,-.2,1),.45*Tall,25.);
    Grow(V(66,-34,-8),V(.75,-.3,1),.25*Tall,17.);
    B.Block(Id,V(4,-14,40),V(72,82,48));
    // A rope collar and brass wedges mark the next cut.
    Carved(B,Id,V(11,7,96),Toward(V(.1,.06,1)),{{49.,0.,Rope},{49.,13.}},6);
    for(int J=-1;J<=1;++J)Crate(B,Id,V(60,8.+J*17.,138.+J*3.),V(13,4,5),Brass,NoRear,FQuat(V::RightVector,.2));
}

// A stitched parasol. Ten ribs hold its rim 262 cm above the salt. The cloth
// sinks a little between them, and its hem hangs down there in short points.
// It is a single skin, and that pays for a round rim.
static void SunShade(FQuarrySet& Set,FNightBuild B,double R)
{
    const int Pole=B.Panel(Part::Timber,120),Top=B.Panel(Part::Roof,110);
    B.RestOn(Top,Pole);
    B.Block(Pole,V(0,0,152),V(7,7,164));
    Spar(B,Pole,V(0,0,-12),V(0,0,326),7.5,5.5,Plum,8);
    Crate(B,Pole,V(26,18,22),V(24,24,26),Umber,NoTop|NoFoot,FQuat(V::UpVector,.5));
    Crate(B,Pole,V(26,18,51),V(26,26,5),Set.Gem,NoFoot,FQuat(V::UpVector,.5));
    Jewel(B,Top,V(0,0,322),13.,36.,Brass);
    constexpr int Gores=10;
    auto Skin=[&](double U,double T)
    {
        const double Slack=FMath::Abs(sin(.5*Round*Gores*U));
        return Ray(-U*Round,FMath::Lerp(9.,R,T)*(1.-.008*Slack*T),324.-34.*T-28.*T*T-7.*Slack*T*(1.-.6*T));
    };
    Canvas(B,Top,Gores,2,Set.Cloth,Set.Stripe,Skin,2,false);
    FReefMesh& Mesh=B.Art(Top);
    for(int J=0;J<Gores;++J)
    {
        const FPaint Dye=Shaded(Sailcloth(J%2?Set.Stripe:Set.Cloth),.92f);
        const double Middle=(J+.5)/Gores;
        const V Out=B.Heading.RotateVector(Ray(-Middle*Round));
        const int First=Mesh.P.Num();
        for(const V& Spot:{Skin(double(J)/Gores,1.),Skin(Middle,1.),Skin((J+1.)/Gores,1.),Skin(Middle,1.)-V(0,0,10)})
            Mesh.Vertex(B.At(Spot),Out,Dye);
        Mesh.Tri(First,First+3,First+1);
        Mesh.Tri(First+1,First+3,First+2);
    }
    B.Block(Top,V(0,0,290),V(.7*R,.7*R,20));
}

// Pennants over a ring of salt chimes. This is the camp seen from far away.
static void WindMast(FQuarrySet& Set,FNightBuild B)
{
    const int Id=B.Panel(Part::Timber,110);
    const V Breeze=Downwind(B),Across=Breeze^V::UpVector;
    B.Block(Id,V(0,0,248),V(8,8,260));
    Spar(B,Id,V(0,0,-12),V(0,0,508),9.,5.,Plum,8);
    Jewel(B,Id,V(0,0,504),12.,36.,Brass);
    Carved(B,Id,V::ZeroVector,FQuat::Identity,{{34.,-10.,Rind},{27.,18.,Frost},{0.,30.}},7);
    for(int K=0;K<3;++K)
    {
        const double Fly=122.-K*22.;
        Canvas(B,Id,3,1,K%2?Set.Stripe:Set.Cloth,K%2?Set.Cloth:Set.Stripe,[&](double U,double T)
        {
            return Breeze*(5.+Fly*U)+Across*(10.*sin(4.4*U+K))+V(0,0,484.-K*60.-15.*U+(T-.5)*(30.*U-42.));
        },2,false);
    }
    Blown(B,Id,V(0,0,330),FQuat::Identity,{{44.5,0.,Brass},{47.5,4.,Brass,false,true},{44.5,8.}},18);
    for(const V& Reach:{V(46,0,0),V(0,46,0)})Spar(B,Id,V(0,0,334)-Reach,V(0,0,334)+Reach,2.6,2.6,Brass,4);
    for(int J=0;J<5;++J)
    {
        const V Chime=Ray(J*Round/5.,46.,334.-(J*13)%29);
        Spar(B,Id,V(Chime.X,Chime.Y,332),Chime-V(0,0,24),1.2,1.2,Rope,3);
        Carved(B,Id,Chime-V(0,0,66),FQuat::Identity,{{0.,0.,Set.Gem},{8.,30.,Set.Point},{0.,44.}},4);
    }
}

// A second construction frame standing on a deck, or anything else it names.
static FNightBuild Upon(const FNightBuild& B,V Local)
{
    return FNightBuild(B.Site,B.At(Local),2.*atan2(B.Heading.Z,B.Heading.W));
}
// Five lashed bundles sweep up into one bound prow. The deck is a 30 cm step,
// below the 43 cm a capsule climbs without a jump.
constexpr double Deck=30.;
static int ReedRaft(FNightBuild& B,double Reach)
{
    const int Id=B.Panel(Part::Floor,150);
    B.Block(Id,V(0,0,13),V(116,Reach,17));
    B.Block(Id,V(0,Reach+46.,46),V(44,22,48));
    FReefMesh& Mesh=B.Art(Id);
    constexpr double Girth=25.8,Eighth=Round/8.;
    for(int J=-2;J<=2;++J)
    {
        const FPaint Bundle=J%2?Stalk:Reed;
        const V Butt(J*46.,-Reach,4),Nose(J*46.,Reach,4),Tie(J*6.,Reach+(J%2?75.:61.),112);
        // The ground and the next bundle hide the lower half, so it is not there.
        // Only the outer two go on down their open side.
        const int From=J<-1?-5:-4,To=J>1?1:0;
        Mesh.Lathe(B.At(Butt),0.,2.*Reach,Girth,Girth,Bundle,To-From,From*Eighth,To*Eighth,B.Turn(Toward(V::RightVector)));
        V Sawn[7];
        for(int K=0;K<7;++K)Sawn[K]=B.At(Butt+V(Girth*cos((1-K)*Eighth),0,-Girth*sin((1-K)*Eighth)));
        Pane(Mesh,Sawn,-B.Heading.GetAxisY(),Shaded(Bundle,1.12f));
        // One stem goes on from those corners and up to the tie.
        const V Pull(J*28.,Reach+(J%2?50.5:57.5),10);
        auto Bow=[&](double T){return Nose*((1.-T)*(1.-T))+Pull*(2.*T*(1.-T))+Tie*(T*T);};
        const FKnot Sweep[]={{Nose,Girth,Bundle},{Bow(.42),17.,Bundle},{Bow(.74),11.5,Shaded(Bundle,.94f)},{Tie,7.5,Shaded(Bundle,.8f)}};
        Cane(B,Id,Sweep,8,V::RightVector);
    }
    // Each lashing lies over the crests and bends down the outer two.
    for(double Y:{-.72,-.1,.6})
    {
        static constexpr double Over[][3]={{-113.5,23.6,-1.},{-92.,31.2,-.3},{92.,31.2,.3},{113.5,23.6,1.}};
        const int First=Mesh.P.Num();
        for(int K=0;K<4;++K)for(int S:{-1,1})
        {
            Mesh.Vertex(B.At(V(Over[K][0],Y*Reach+S*5.5,Over[K][1])),
                        B.Heading.RotateVector(V(Over[K][2],S*.7,1).GetSafeNormal()),Rope);
            if(!K || S<0)continue;
            const int A=First+2*K-2;
            Mesh.Tri(A,A+3,A+2);
            Mesh.Tri(A,A+1,A+3);
        }
    }
    Blown(B,Id,V(0,Reach+68.,102),FQuat::Identity,{{24.,0.,Rope},{23.,14.,Reed},{0.,50.}},7);
    return Id;
}

// A mote of light that bulges out of the glass or the weave it presses
// against. Its other half would never be seen.
static void Mote(FNightBuild& B,int Id,V Seat,V Out,double Proud)
{
    Blown(B,Id,Seat,Toward(Out),{{6.5,0.,Spore},{0.,Proud}},6);
}
// A blown vessel, brightest at its waist, with a rolled brass collar and a
// domed stopper. The motes press against the glass, so nothing floats once
// the vessel is broken.
static void MoonJar(FQuarrySet& Set,FNightBuild& B,int Id,V Foot,double R,double H)
{
    // The belly makes the outline, so that has the most corners.
    const bool Slight=R<45.;
    const int Belly=Slight?12:14,Chest=Slight?8:10,Neck=Slight?6:7,Collar=Slight?7:8;
    Blown(B,Id,Foot,FQuat::Identity,{{.56*R,0.,Brass,false,false,Collar},{.6*R,.055*H,Depths,true,false,Collar},{.97*R,.27*H,Haze,true,false,Belly},
        {R,.46*H,Flame,true},{.8*R,.69*H,Haze,false,false,Chest},{.36*R,.85*H,Brass,false,false,Neck},Lip(.43*R,.915*H,Stalk,Collar),
        {0.,H,Shaded(Stalk,1.25f)}},Belly);
    const double Phase=Set.Craft.FRandRange(0.f,6.28f);
    for(int J=0;J<4;++J)
    {
        const double Up=.3+.08*((J*3)%4),Angle=Phase+J*1.7;
        Mote(B,Id,Foot+Ray(Angle,.88*R,Up*H),Ray(Angle),.12*R+5.);
    }
    B.Block(Id,Foot+V(0,0,.48*H),V(.77*R,.77*R,.48*H));
}
static void Vessel(FQuarrySet& Set,FNightBuild& B,int Support,V Foot,double R,double H)
{
    const int Id=B.Panel(Part::Glass);
    B.RestOn(Id,Support);
    MoonJar(Set,B,Id,Foot,R,H);
}

// Gills in alternate tones close on the stem, and a rolled lip leads over to
// the dome, which pales toward its crown. Dome is its height in cap radii.
// Sides go round the brim, and the dome makes do with a share of them.
static void Cap(FNightBuild& B,int Id,const FQuarrySet& Set,V Seat,V Up,double R,double Dome,int Sides)
{
    const FQuat Axis=Toward(Up);
    Blown(B,Id,Seat,Axis,{{0.,.05*R,Set.Point,true},{.93*R,-.14*R,Set.Gem}},Sides,.04,R,.34f);
    Blown(B,Id,Seat,Axis,{{.93*R,-.14*R,Shaded(Set.Gem,.7f),true,false,Sides},Lip(R,-.04*R,Set.Gem),
        {.8*R,.35*Dome*R,Shaded(Set.Gem,1.14f),true,false,Share(.72,Sides)},{.45*R,.78*Dome*R,Shaded(Set.Gem,1.3f),true,false,Share(.45,Sides)},
        {0.,Dome*R,Shaded(Set.Gem,1.42f)}},Sides,.04,R);
}
// The stem spreads at its foot. That of a large one is drawn in above it.
static void Toadstool(FNightBuild& B,int Id,const FQuarrySet& Set,V Foot,V Lean,double Tall,double R,double Dome,int Sides)
{
    const V Up=Lean.GetSafeNormal(),Seat=Foot+Up*(Tall-Dome*R);
    const double Long=Tall-Dome*R+.1*R;
    const FPaint Root=Shaded(Flesh,.78f);
    if(R>40.)Blown(B,Id,Foot,Toward(Up),{{.31*R,-8.,Root,true},{.19*R,.34*Long,Flesh,true},{.17*R,Long,Shaded(Flesh,.88f)}},7);
    else Blown(B,Id,Foot,Toward(Up),{{.28*R,-8.,Root,true},{.17*R,Long,Flesh}},6);
    Cap(B,Id,Set,Seat,Up,R,Dome,Sides);
}

static void FungusRing(FQuarrySet& Set,FNightBuild B)
{
    const int Id=B.Panel(Part::Prop,100);
    const double Tall=Set.Plan.FRandRange(136.f,172.f);
    Toadstool(B,Id,Set,V(-6,-22,0),V(-.05,-.06,1),Tall,62.,.62,Set.Tight?12:16);
    Toadstool(B,Id,Set,V(14,56,0),V(.08,.16,1),.7*Tall,45.,.9,Set.Tight?10:12);
    Toadstool(B,Id,Set,V(22,-88,0),V(.1,-.2,1),.5*Tall,33.,.5,Set.Tight?8:10);
    Toadstool(B,Id,Set,V(48,14,0),V(.3,.05,1),.32*Tall,24.,.8,Set.Tight?7:8);
    B.Block(Id,V(-9,-26,.47*Tall),V(36,36,.5*Tall));
    B.Block(Id,V(18,61,.33*Tall),V(28,28,.37*Tall));
}

// The print of one enormous cap, stretched in a moon-shaped frame.
static void SporeScreen(FQuarrySet& Set,FNightBuild B)
{
    const int Id=B.Panel(Part::Prop,120);
    const V Heart(0,0,126);
    const FQuat Front=Toward(V(1,0,0));
    B.Block(Id,V(0,0,124),V(8,90,90));
    Blown(B,Id,Heart,Front,{{94.,-7.,Umber,false,false,23},{106.,0.,Umber,false,true},{94.,7.,Umber,false,false,23},{94.,-7.,Umber,false,false,23}},25);
    // The print is one skin that shows on both sides. It is drawn taut from the
    // hoop to the boss, which stands a little proud of it.
    Canvas(B,Id,14,1,Ivory,Set.Gem,[&](double U,double T)
    {
        return Heart+Front.RotateVector(Ray(-U*Round,FMath::Lerp(24.,97.,T),4.-3.*T));
    },1,false);
    Blown(B,Id,Heart,Front,{{0.,-6.,Brass},{27.,-3.,Set.Point,false,true},{27.,4.,Set.Point,false,true},{0.,8.}},10);
    for(int S:{-1,1})
    {
        Spar(B,Id,V(0,S*113.,-12),V(0,S*110.,192),7.,5.5,Plum);
        Jewel(B,Id,V(0,S*110.,188),10.,26.,Brass);
        Spar(B,Id,V(-2,S*110.,164),V(-66,S*116.,-6),3.5,3.,Umber,4);
    }
}

// Living samples on a shelf over an open field book.
static void FieldDesk(FQuarrySet& Set,FNightBuild B)
{
    const int Id=B.Panel(Part::Timber,130);
    B.Block(Id,V(0,0,43),V(40,106,49));
    B.Box(Id,V(0,0,86),V(42,108,6),Umber);
    B.Box(Id,V(38,0,62),V(2,92,17),Set.Cloth);
    B.Box(Id,V(-32,0,140),V(12,104,4),Umber);
    for(int S:{-1,1})
    {
        B.Box(Id,V(0,S*84.,37),V(32,8,43),Plum);
        B.Box(Id,V(-34,S*94.,114),V(5,5,24),Plum);
        B.Box(Id,V(10,S*14.-34.,95),V(20,14,1.6),Ivory,FQuat(V::ForwardVector,.18*S));
        const V Pot(-32,S*48.,144);
        Blown(B,Id,Pot,FQuat::Identity,{{10.,0.,Set.Stripe},{15.5,18.,Plum,false,true},{0.,16.5}},8);
        Toadstool(B,Id,Set,Pot+V(0,0,16),V(0,.12*S,1),40.-S*8.,19.,.7+S*.2,7);
    }
}

// Caps dry in one close row. Sight and shots still pass underneath them.
static void DryingRack(FQuarrySet& Set,FNightBuild B)
{
    const int Id=B.Panel(Part::Timber,120);
    for(int S:{-1,1})
    {
        for(int Leg:{-1,1})Spar(B,Id,V(Leg*46.,S*118.,-10),V(-Leg*7.,S*118.,232),6.5,5.,Plum,5);
        B.Block(Id,V(0,S*118.,104),V(24,8,114));
    }
    Pole(B,Id,V(0,-138,212),V(0,138,212),5.5,Umber,6);
    B.Block(Id,V(0,0,142),V(18,92,36));
    for(int J=0;J<5;++J)
    {
        const double R=26.+3.*((J*3)%4),Dome=J%2?.8:.55;
        const V Seat(0,J*44.-88.,J%2?126.:148.);
        Spar(B,Id,V(0,Seat.Y,212),Seat+V(0,0,Dome*R-3.),1.5,1.5,Rope,3);
        Cap(B,Id,Set,Seat,V::UpVector,R,Dome,Set.Tight?7:8);
    }
}

// One lily pad on a crooked stake, notched like the living leaf. It is a
// single skin. Its veins run out in alternate tones to a rim that curls up. Lamp
// is the number of sides on the lantern under it.
static void LeafShade(FQuarrySet& Set,FNightBuild B,double R,int Lamp)
{
    const int Stake=B.Panel(Part::Timber,120),Leaf=B.Panel(Part::Roof,110);
    B.RestOn(Leaf,Stake);
    B.Block(Stake,V(0,0,146),V(9,9,158));
    const FKnot Bough[]={{V(9,0,-12),10.,Shaded(Stalk,.8f)},{V(-5,0,150),8.,Stalk},{V(0,0,306),6.,Stalk}};
    Cane(B,Stake,Bough,7);
    auto Skin=[&](double U,double T)
    {
        const double Angle=-.34-U*(Round-.68);
        return Ray(Angle,FMath::Lerp(5.,R,T)*(1.+.05*T*sin(4.*Angle)),304.-34.*T+24.*T*T*T);
    };
    constexpr int Veins=14;
    constexpr double Hair=.004,Ribs[]={.42,.8,1.};
    FReefMesh& Mesh=B.Art(Leaf);
    const FPaint Dye=Sailcloth(Set.Cloth);
    const int Middle=Mesh.P.Num();
    Mesh.Vertex(B.At(V(0,0,304)),V::UpVector,Shaded(Dye,1.3f));
    for(int K=0;K<3;++K)for(int J=0;J<=Veins;++J)
    {
        const double U=double(J)/Veins,T=Ribs[K];
        const V Look=((Skin(U+Hair,T)-Skin(U-Hair,T))^(Skin(U,T+Hair)-Skin(U,T-Hair))).GetSafeNormal();
        const int Here=Mesh.P.Num(),Below=K?Here-Veins-1:Middle;
        Mesh.Vertex(B.At(Skin(U,T)),B.Heading.RotateVector(Look),Shaded(Dye,(J%2?1.24f:.94f)*(K<2?1.f:1.1f)));
        if(!J)continue;
        Mesh.Tri(K?Below-1:Below,Here-1,Here);
        if(K)Mesh.Tri(Below-1,Here,Below);
    }
    Jewel(B,Leaf,V(0,0,300),9.,22.,Brass);
    Lantern(B,Leaf,Ray(2.2,64.,292.),14.,Lamp);
    B.Block(Leaf,V(0,0,291),V(.69*R,.69*R,13));
}

// The great specimen. Its lip clears 250 cm, so a fight can pass beneath.
static void Colossus(FQuarrySet& Set,FNightBuild B)
{
    const int Stem=B.Panel(Part::Timber,200),Crown=B.Panel(Part::Roof,170);
    B.RestOn(Crown,Stem);
    const double R=Set.Plan.FRandRange(164.f,184.f);
    const V Seat(0,0,276);
    B.Block(Stem,V(0,0,126),V(28,28,138));
    // The stem spreads into the ground at one end and into the gills at the
    // other. A wavy veil hangs round it, and a brass bead sits lower down.
    Blown(B,Stem,V::ZeroVector,FQuat::Identity,{{56.,-12.,Shaded(Flesh,.7f),true},{37.,34.,Shaded(Flesh,.92f),true},{28.5,112.,Flesh,true},
        {26.,206.,Flesh,true},{36.,282.,Shaded(Flesh,.78f)}},12);
    Blown(B,Stem,V::ZeroVector,FQuat::Identity,{{62.,181.,Set.Point,true},{47.,200.,Flesh,true},{23.5,211.,Shaded(Flesh,.9f)}},14,.1,1.3,.1f);
    Blown(B,Stem,V::ZeroVector,FQuat::Identity,{{26.5,111.,Brass},{34.5,118.5,Brass,false,true},{26.5,126.}},9);
    // People fight below this one, so it has twice the gills of a small cap
    // and a full lip that hangs over the ends of them.
    const FPaint Gem=Set.Gem;
    Blown(B,Crown,Seat,FQuat::Identity,{{0.,.05*R,Set.Point,true},{.94*R,-.1*R,Gem}},28,.04,R,.4f);
    Blown(B,Crown,Seat,FQuat::Identity,{{.88*R,-.088*R,Shaded(Gem,.6f),true},Lip(.955*R,-.135*R,Shaded(Gem,.78f)),Lip(R,-.05*R,Gem),
        {.9*R,.1*R,Shaded(Gem,1.1f),true},{.68*R,.291*R,Shaded(Gem,1.24f),true},{.38*R,.471*R,Shaded(Gem,1.36f),true},
        {0.,.56*R,Shaded(Gem,1.44f)}},18,.04,R);
    for(int J=0;J<5;++J)
    {
        const V Out=Ray(J*2.4+.7),Look=Out*.656+V(0,0,.755);
        Blown(B,Crown,Seat+Out*(.84*R)+V(0,0,.152*R)-Look*4.,Toward(Look),
            {{(.07+.02*(J%3))*R,0.,Set.Point,true},{0.,13.,Shaded(Set.Point,1.1f)}},7);
    }
    Ladder(B,Crown,V(-R-50.,0,-6),V(-R+4.,0,274));
    B.Block(Crown,Seat+V(0,0,.2*R),V(.72*R,.72*R,.22*R));
}

// A long net streams from its hoop with tonight's catch inside the weave.
static void MothNet(FQuarrySet& Set,FNightBuild B)
{
    const int Id=B.Panel(Part::Timber,110);
    const V Breeze=Downwind(B),Mouth=V(0,0,386)+(Breeze^V::UpVector)*50.;
    const FQuat Fly=Toward(Breeze-V(0,0,.24));
    B.Block(Id,V(0,0,204),V(8,8,216));
    Spar(B,Id,V(0,0,-12),V(0,0,430),9.,5.5,Stalk);
    Jewel(B,Id,V(0,0,426),11.,32.,Brass);
    Blown(B,Id,V::ZeroVector,FQuat::Identity,{{34.,-10.,Stalk,true},{25.,14.,Reed},{0.,24.}},7);
    Blown(B,Id,Mouth,Fly,{{41.,-3.,Brass},{48.,0.,Brass,false,true},{41.,3.}},12);
    // The weave starts inside the hoop, and its tail hangs a little lower.
    auto Trail=[&](double Far){return Mouth+Fly.GetAxisZ()*Far-V(0,0,.0009*Far*Far);};
    const FKnot Net[]={{Trail(0.),42.,Set.Stripe},{Trail(42.),37.,Set.Stripe},{Trail(42.),37.,Set.Cloth},{Trail(92.),21.,Set.Cloth},
        {Trail(92.),21.,Set.Stripe},{Trail(120.),0.,Set.Stripe}};
    Cane(B,Id,Net,11);
    for(int J=0;J<4;++J)
    {
        const double Far=14.+22.*J,Wide=Far<42.?42.-Far*5./42.:37.-(Far-42.)*.32;
        const V Out=Fly.RotateVector(Ray(J*1.7));
        Mote(B,Id,Trail(Far)+Out*(.86*Wide),Out,.14*Wide+5.);
    }
}

// A fern as tall as a mast, still curled around the vessel it carries.
static void Fiddlehead(FQuarrySet& Set,FNightBuild B)
{
    const FPaint Frond(0x2f9678,.7f);
    const int Stem=B.Panel(Part::Timber),Jar=B.Panel(Part::Glass);
    B.RestOn(Jar,Stem);
    B.Block(Stem,V(-2,0,148),V(11,11,160));
    Blown(B,Stem,V::ZeroVector,FQuat::Identity,{{32.,-10.,Umber,true},{20.,20.,Frond},{0.,26.}},8);
    // Where the crook has got to after so many steps of its coil, how thick it
    // is there, and the fresher green toward its tip.
    auto Crook=[](double Step)
    {
        const double Angle=UE_DOUBLE_PI-Step*.95,R=66.-Step*5.2;
        return V(66.+cos(Angle)*R,0,306.+sin(Angle)*R);
    };
    auto Young=[&](double Step){return Shaded(Frond,float(.94+.05*Step));};
    TArray<FKnot,TInlineAllocator<28>> Stalks={{V(0,0,-12),14.,Shaded(Frond,.68f)},{V(-5,0,70),12.7,Shaded(Frond,.8f)},{V(-6,0,150),11.5,Shaded(Frond,.88f)},
        {V(-4,0,228),10.7,Shaded(Frond,.92f)},{V(0,0,296),10.1,Young(0.)}};
    for(int J=1;J<=18;++J)Stalks.Add({Crook(.5*J),10.-.33*J,Young(.5*J)});
    Stalks.Add({Crook(9.3),0.,Young(10.)});
    Cane(B,Stem,Stalks,9);
    // Leaflets still folded against the outside of the coil.
    for(int J=0;J<10;++J)
    {
        const double Step=.7+.6*J,Long=15.-.7*J;
        const V Root=Crook(Step),Out=(Root-V(66,0,306)).GetSafeNormal(),Ahead=(Crook(Step+.1)-Crook(Step-.1)).GetSafeNormal();
        const V Heel=Root+Out*(8.6-.62*Step),Tip=Heel+Out*(.62*Long)+Ahead*Long,Waist=(Heel+Tip)*.5+Out*(.2*Long);
        for(double S:{-1.,1.})
        {
            const V Flank=Waist+V(0,S*.34*Long,0)-Out*(.14*Long);
            Facet(B.Art(Stem),B.At(Heel),B.At(S>0.?Tip:Flank),B.At(S>0.?Flank:Tip),Shaded(Young(Step),S>0.?1.24f:1.06f));
        }
    }
    const V Perch=Crook(4.);
    Spar(B,Jar,Perch,Perch-V(0,0,36),1.6,1.6,Rope,3);
    MoonJar(Set,B,Jar,Perch-V(0,0,132),36.,100.);
}

// Bellows breathe through six glass horns and sort spores by pitch.
static void SporeOrgan(FQuarrySet& Set,FNightBuild B,int Support)
{
    const int Chest=B.Panel(Part::Timber,140),Pipes=B.Panel(Part::Glass,120);
    B.RestOn(Chest,Support);
    B.RestOn(Pipes,Chest);
    B.Solid(Chest,V(0,0,31),V(34,118,33),Umber);
    B.Box(Chest,V(35,0,34),V(2,104,20),Set.Cloth);
    B.Box(Chest,V(0,0,66),V(38,122,4),Plum);
    for(int J=0;J<3;++J)B.Box(Chest,V(0,125.+J*14.,34),V(29.-J*3.,7,29.-J*4.),J%2?Rope:Set.Stripe);
    Blown(B,Chest,V(40,-62,38),Toward(V(1,0,0)),{{0.,-5.,Plum},{30.,-4.,Plum},{30.,4.,Set.Stripe,false,true},{0.,8.}},10);
    for(int J=0;J<6;++J)
    {
        // Each bell opens in one sweep from a brass collar to a rolled lip.
        const double Tall=88.+96.*sin((J+.6)*.52);
        const V Root(-6,J*38.-95.,66);
        Spar(B,Pipes,Root,Root+V(0,0,Tall),10.,7.5,J%2?Haze:Depths,6);
        Blown(B,Pipes,Root+V(0,0,Tall),FQuat::Identity,{{9.,-4.,Brass},{12.,5.,Set.Gem,true},Lip(25.,24.,Set.Point),
            {16.,27.,Shaded(Set.Gem,.7f)}},10);
    }
    B.Block(Pipes,V(-6,0,156),V(17,112,90));
}

// A reed boat hauled above the tide. Sides are ordered by their own hand,
// so both outer hulls face outward.
static int ReedPunt(FNightBuild& B)
{
    constexpr double Half=190.;
    const int Id=B.Panel(Part::Timber,170);
    FReefMesh& Mesh=B.Art(Id);
    B.Block(Id,V(0,0,25),V(50,158,33));
    auto Section=[&](double U,double Out,double Up)
    {
        const double Rise=U*U*U*U,Beam=60.-52.*Rise;
        return V(Out*Beam,U*Half,FMath::Lerp(46.*Rise-8.,56.+62.*Rise,Up));
    };
    // One side of the hull, from the keel round the bilge and over the rolled
    // gunwale to the middle of the floor. Its ribs are closer where the ends
    // sweep up. Light runs on over every corner but the one along the floor.
    static constexpr double Ribs[]={-1.,-.84,-.62,-.34,0.,.34,.62,.84,1.};
    static constexpr double Hull[][2]={{0.,0.},{.74,.22},{.95,.6},{1.,1.},{.86,1.},{.78,.4},{0.,.4}};
    const FPaint Dyes[]={Shaded(Stalk,.86f),Reed,Reed,Rope,Stalk,Umber};
    for(int S:{-1,1})
    {
        auto Look=[&](int Strake,double U)
        {
            const V Low=Section(U,S*Hull[Strake][0],Hull[Strake][1]),High=Section(U,S*Hull[Strake+1][0],Hull[Strake+1][1]);
            const double Mid=.5*(Hull[Strake][0]+Hull[Strake+1][0]),Up=.5*(Hull[Strake][1]+Hull[Strake+1][1]);
            return (((Section(U+.01,S*Mid,Up)-Section(U-.01,S*Mid,Up))^(High-Low))*double(S)).GetSafeNormal();
        };
        for(int K=0;K<6;++K)
        {
            const int First=Mesh.P.Num();
            for(int J=0;J<9;++J)
            {
                const double U=Ribs[J];
                const V Own=Look(K,U),Low=K && K<5?(Own+Look(K-1,U)).GetSafeNormal():Own;
                const V High=K<4?(Own+Look(K+1,U)).GetSafeNormal():Own;
                Mesh.Vertex(B.At(Section(U,S*Hull[K][0],Hull[K][1])),B.Heading.RotateVector(Low),Dyes[K]);
                Mesh.Vertex(B.At(Section(U,S*Hull[K+1][0],Hull[K+1][1])),B.Heading.RotateVector(High),Dyes[K]);
                if(!J)continue;
                const int A=First+2*J-2;
                Mesh.Tri(A,S>0?A+3:A+2,S>0?A+2:A+3);
                Mesh.Tri(A,S>0?A+1:A+3,S>0?A+3:A+1);
            }
        }
        // Stem and stern are bound reeds that lean back over the boat.
        B.Box(Id,V(0,S*96.,50),V(53,8,3.5),Umber);
        const FKnot Horn[]={{V(0,S*180.,74),13.4,Reed},{V(0,S*205.,108),11.,Reed},{V(0,S*214.,140),8.6,Reed},{V(0,S*206.,172),6.4,Shaded(Reed,.86f)}};
        Cane(B,Id,Horn,6);
        Blown(B,Id,V(0,S*207.,165),FQuat::Identity,{{7.,0.,Rope},{10.,9.,Rope,false,true},{0.,29.}},6);
    }
    return Id;
}

// Seven bent canes make an open glasshouse. Break the cage and its giant
// still stands behind on the deck, with a collider of its own.
static void CaneHouse(FQuarrySet& Set,FNightBuild B,int Support)
{
    const int Cage=B.Panel(Part::Timber,130),Bloom=B.Panel(Part::Prop,110);
    B.RestOn(Cage,Support);
    B.RestOn(Bloom,Support);
    B.Block(Cage,V(0,0,126),V(72,72,128));
    for(int J=0;J<7;++J)
    {
        const double Angle=J*Round/7.;
        const FKnot Bow[]={{Ray(Angle,96.,-2.),5.6,Shaded(Stalk,.82f)},{Ray(Angle,106.,84.),5.2,Stalk},{Ray(Angle,90.,172.),4.8,Stalk},
            {Ray(Angle,48.,236.),4.4,Shaded(Stalk,1.08f)},{Ray(Angle,6.,262.),4.,Shaded(Stalk,1.08f)}};
        Cane(B,Cage,Bow,4);
    }
    // A padded curb keeps the feet of the canes together.
    Blown(B,Cage,V::ZeroVector,FQuat::Identity,{{103.,-2.,Umber,true},Lip(97.,11.,Set.Cloth),{89.,-2.,Umber}},16);
    Blown(B,Cage,V::ZeroVector,FQuat::Identity,{{109.,82.,Rope},{109.,90.}},14);
    Blown(B,Cage,V::ZeroVector,FQuat::Identity,{{94.,168.,Rope},{93.,176.}},14);
    Jewel(B,Cage,V(0,0,250),20.,48.,Brass,7);
    Toadstool(B,Bloom,Set,V(-6,8,0),V(.03,-.04,1),172.,64.,.7,14);
    Toadstool(B,Bloom,Set,V(34,-38,0),V(.14,-.16,1),78.,28.,.9,7);
    Toadstool(B,Bloom,Set,V(-32,-46,0),V(-.16,-.1,1),52.,21.,.55,7);
    B.Block(Bloom,V(-6,6,82),V(34,34,84));
}

// Cover is dealt to stations, never twice in one camp. Each piece is one
// panel within about 140 cm of its foot, and faces the lane.
static void SaltCover(FQuarrySet& Set,int Kind,FNightBuild B)
{
    switch(Kind)
    {
    case 0:SaltStack(Set,B);break;
    case 1:AgateStand(Set,B,Set.Tight);break;
    case 2:SledPack(Set,B,Set.Tight);break;
    case 3:SaltHeap(Set,B);break;
    default:Windbreak(Set,B);break;
    }
}
static void SporeCover(FQuarrySet& Set,int Kind,FNightBuild B)
{
    switch(Kind)
    {
    case 0:FungusRing(Set,B);break;
    case 1:SporeScreen(Set,B);break;
    case 2:FieldDesk(Set,B);break;
    default:DryingRack(Set,B);break;
    }
}

// Station numbers are centimetres in the camp frame before mirroring. The
// lane is the X axis. Fronts stay beyond 135 cm of it at every height.
// Reflected camps move pieces without mirroring them, so a prow may point to
// either end of the lane. The spacing allows for both.
static void SaltStory(FQuarrySet& Set,int Story)
{
    const int First=Set.Plan.RandHelper(5),Other=(First+1+Set.Plan.RandHelper(4))%5;
    // The agates and the sled. The saw yard can afford both of them in full.
    Set.Tight=Story!=2 && FMath::Min(First,Other)==1 && FMath::Max(First,Other)==2;
    switch(Story)
    {
    case 0: // Assay court. The day's find is wheeled up to the scales.
        AssayTent(Set,Set.Beside(-160,322));
        GeodeCart(Set,Set.Beside(-30,-316,.1));
        SaltCover(Set,First,Set.Beside(335,274,.2));
        SaltCover(Set,Other,Set.Beside(300,-290,.2));
        break;
    case 1: // Hoisting ground, beside the crystals it is emptying.
        PrismHoist(Set,Set.Beside(-120,318));
        Outcrop(Set,Set.Beside(210,-352,.1));
        WindMast(Set,Set.Beside(360,440));
        SaltCover(Set,First,Set.Beside(300,274,.2));
        SaltCover(Set,Other,Set.Beside(-235,-290,.2));
        break;
    case 2: // Saw yard, with the sawyer's shade behind the log.
        SawCradle(Set,Set.Beside(-90,268));
        SunShade(Set,Set.Beside(130,470),150.);
        WindMast(Set,Set.Beside(-420,332));
        SaltCover(Set,First,Set.Beside(-130,-290,.2));
        SaltCover(Set,Other,Set.Beside(270,-290,.2));
        break;
    case 3: // The great balance settles an argument over one stone.
        GreatBalance(Set,Set.Beside(-10,316));
        GeodeCart(Set,Set.Beside(-200,-316,.1));
        SaltCover(Set,First,Set.Beside(400,274,.2));
        SaltCover(Set,Other,Set.Beside(170,-292,.2));
        break;
    case 4: // Salt glass, melted by nothing but the sun.
    {
        // Opposite the yaw of the key light. Pitch is in the lens itself.
        const double SunYaw=FMath::DegreesToRadians(141.-180.);
        SunLens(Set,FNightBuild(Set.Site,Set.Foot(-130,376),SunYaw));
        Outcrop(Set,Set.Beside(70,-352,.1));
        WindMast(Set,Set.Beside(390,-400));
        SaltCover(Set,First,Set.Beside(330,276,.2));
        SaltCover(Set,Other,Set.Beside(-330,-292,.2));
        break;
    }
    default: // The road itself runs through a geode, split in two.
    {
        const double R=Set.Plan.FRandRange(144.f,156.f),Phase=Set.Craft.FRandRange(0.f,6.28f);
        GeodeHalf(Set,Set.Beside(-70,272),R,Phase);
        GeodeHalf(Set,Set.Beside(30,-276),R,-Phase);
        SunShade(Set,Set.Beside(270,455),145.);
        WindMast(Set,Set.Beside(-290,-412));
        SaltCover(Set,First,Set.Beside(-402,274,.2));
        SaltCover(Set,Other,Set.Beside(364,-292,.2));
        break;
    }
    }
}

static void SporeStory(FQuarrySet& Set,int Story)
{
    const int First=Set.Plan.RandHelper(4),Other=(First+1+Set.Plan.RandHelper(3))%4;
    // The ring of toadstools and the drying rack.
    Set.Tight=FMath::Min(First,Other)==0 && FMath::Max(First,Other)==3;
    switch(Story)
    {
    case 0: // The raft study, reading under a lily pad.
    {
        FNightBuild B=Set.Beside(-60,294);
        const int Raft=ReedRaft(B,200.);
        Vessel(Set,B,Raft,V(-42,-128,Deck),54.,158.);
        Vessel(Set,B,Raft,V(30,-36,Deck),38.,110.);
        LeafShade(Set,Set.Beside(170,476),150.,13);
        SporeCover(Set,First,Set.Beside(285,-292,.2));
        SporeCover(Set,Other,Set.Beside(-245,-300,.2));
        break;
    }
    case 1: // The giant specimen, with a ladder up to its crown.
    {
        Colossus(Set,Set.Beside(-130,392));
        FNightBuild B=Set.Beside(270,300);
        Vessel(Set,B,ReedRaft(B,130.),V(-30,-58,Deck),50.,146.);
        MothNet(Set,Set.Beside(-410,-332));
        SporeCover(Set,First,Set.Beside(-110,-288,.2));
        SporeCover(Set,Other,Set.Beside(270,-295,.2));
        break;
    }
    case 2: // Firefly nursery under a fern crook.
    {
        Fiddlehead(Set,Set.Beside(-270,330));
        FNightBuild B=Set.Beside(100,300);
        const int Raft=ReedRaft(B,185.);
        Vessel(Set,B,Raft,V(-44,-110,Deck),50.,150.);
        Vessel(Set,B,Raft,V(28,-18,Deck),35.,102.);
        SporeCover(Set,First,Set.Beside(295,-292,.2));
        SporeCover(Set,Other,Set.Beside(-150,-300,.2));
        break;
    }
    case 3: // The spore organ, tuned beside a long net.
    {
        FNightBuild B=Set.Beside(-70,300);
        const int Raft=ReedRaft(B,212.);
        SporeOrgan(Set,Upon(B,V(-46,-44,Deck)),Raft);
        Vessel(Set,B,Raft,V(46,150,Deck),40.,116.);
        MothNet(Set,Set.Beside(420,332));
        SporeCover(Set,First,Set.Beside(230,-292,.2));
        SporeCover(Set,Other,Set.Beside(-260,-292,.2));
        break;
    }
    case 4: // A collecting punt, unloaded onto its landing.
    {
        FNightBuild Boat=Set.Beside(-30,262),B=Set.Beside(-210,-302);
        Vessel(Set,Boat,ReedPunt(Boat),V(0,-62,16),40.,122.);
        Vessel(Set,B,ReedRaft(B,120.),V(-24,-40,Deck),52.,152.);
        MothNet(Set,Set.Beside(-400,352));
        SporeCover(Set,First,Set.Beside(400,276,.2));
        SporeCover(Set,Other,Set.Beside(190,-292,.2));
        break;
    }
    default: // The cane glasshouse.
    {
        FNightBuild B=Set.Beside(20,300);
        CaneHouse(Set,Upon(B,V(0,-26,Deck)),ReedRaft(B,150.));
        // The glasshouse has spent nearly all there is, so this lantern is a plain one.
        LeafShade(Set,Set.Beside(300,442),146.,9);
        SporeCover(Set,First,Set.Beside(-395,276,.2));
        SporeCover(Set,Other,Set.Beside(60,-292,.2));
        break;
    }
    }
}

#if !UE_BUILD_SHIPPING
// Measures the finished camp against its plot. Says nothing if it all fits.
static void Inspect(const FQuarrySet& Set,int FirstPanel,int FirstBlock,int Edition)
{
    const auto& Panels=Set.Site.Architecture.Panels;
    const auto& Blocks=Set.Site.Obstacles;
    const FQuat Heading(V::UpVector,Set.Yaw);
    double Reach=0.,Lane=1000.;
    int Tris=0;
    auto Measure=[&](V World)
    {
        const V Here=Heading.UnrotateVector(World-Set.Origin);
        Reach=FMath::Max(Reach,Here.Size2D());
        Lane=FMath::Min(Lane,FMath::Abs(Here.Y));
    };
    for(int I=FirstPanel;I<Panels.Num();++I)
    {
        Tris+=Panels[I].Paint->I.Num()/3;
        for(const V& Spot:Panels[I].Paint->P)Measure(Spot);
    }
    for(int I=FirstBlock;I<Blocks.Num();++I)
    for(int K=0;K<8;++K)
        Measure(Blocks[I].Center+Blocks[I].Rotation.RotateVector(
            Blocks[I].Extent*V(K&1?1.:-1.,K&2?1.:-1.,K&4?1.:-1.)));
    const int PanelCount=Panels.Num()-FirstPanel,BlockCount=Blocks.Num()-FirstBlock;
    if(Reach>755. || Lane<122.5 || PanelCount>7 || BlockCount>12 || Tris>1700)
        UE_LOG(LogTemp,Warning,TEXT("Quarry edition %d leaves its plot. Reach %.0f, lane %.0f, %d panels, %d blocks, %d triangles"),
            Edition,Reach,Lane,PanelCount,BlockCount,Tris);
}
#endif
}

void Quarry(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second)
{
    using namespace QuarryKit;
    // Neighbouring editions tell different stories. A story that returns has
    // new dyes and a new orientation, with no pairing repeated for 16 laps.
    const uint32 Serial=uint32(Edition),Lap=Serial/6u;
    const int Story=int(Serial%6u),Tint=int((Lap+Serial%6u)%4u),Mirror=int((Lap+Lap/4u)%4u);
    FQuarrySet Set(Site,Origin,Yaw,Mirror,Shuffle(2u*Serial+(Second?1u:0u)),Second?SporeDyes[Tint]:SaltDyes[Tint]);
#if !UE_BUILD_SHIPPING
    const int FirstPanel=Site.Architecture.Panels.Num(),FirstBlock=Site.Obstacles.Num();
#endif
    if(Second)SporeStory(Set,Story);
    else SaltStory(Set,Story);
    Site.Caches.Add(Set.Foot(0.,0.));
#if !UE_BUILD_SHIPPING
    Inspect(Set,FirstPanel,FirstBlock,Edition);
#endif
}
}
