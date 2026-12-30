#include "NightOasis.h"
#include "NightAtlas.h"
#include "NightLandscape.h"
#include "Misc/App.h"
#include <initializer_list>

// The caravanserai of Sunwash. Four ranges stand round a court and a well.
//
//             +Y  weavers' loft over an open loggia, under a blue vault
//   -X  domed hall          court, noria, two sails          gatehouse  +X
//             -Y  striped arcade under a terrace, wind tower at its far end
//
// It is a market as well. Awnings hang on the arcades, wool and copper on the walls,
// and a pool lies outside to the left of the gate as you come in. Sand has drifted up
// to every wall. None of that has a collider or a panel of its own.
//
// Walking levels are 0, 340 and 680. At 340 the terrace, the hall gallery, the
// loft and the gate chamber join in one loop. A stair inside the south range
// and another outside the hall reach it. A third climbs from the terrace to the
// wind tower, a running jump of 198 cm from the hall roof.
//
// What holds what. Every arch at ground level stands on two piers of its own
// panel. Slabs lie on the walls and arches under them, upper walls on slabs or
// on the wall below, roofs on upper walls, and furniture on its floor. A panel
// lists what it bears on and falls with the last of them. Only panels that
// reach into the earth have no support.
namespace ShoalArt
{
namespace OasisArt
{
using V=FVector;
using Tone=Reef::FPaint;
using Part=ENightPart;

constexpr double Eighth=UE_DOUBLE_PI*.25,Quarter=UE_DOUBLE_PI*.5,Tau=UE_DOUBLE_TWO_PI;
// Finished floors above the court, and how far every root goes down.
constexpr double One=340.,Two=680.,Sunk=-30.;
// All three flights share one section.
constexpr double Run=480.,Climb=340.,Breadth=188.;
static_assert(Climb/Run<.75 && Breadth>=170.);

// Pale stone that stays warm in the shade, two stripe colours, and one family
// of blue glazes. Brass is kept for lamps, fittings and the skyline.
const Tone Stone(0xf2cd9e,.9f,0.f,.07f),Cream(0xfbe8c8,.88f,0.f,.07f),Rose(0xdd9675,.88f,0.f,.06f);
const Tone Clay(0xd59a74,.9f),Umber(0xb57a58,.92f),Dusk(0x3a2340,.9f),Wood(0x5d303c,.78f),Cedar(0x9d5341,.83f);
const Tone Indigo(0x2e359f,.26f,.08f,.05f),Violet(0x4644ba,.26f,.08f,.05f),Lagoon(0x27a9b5,.28f,.1f,.05f);
const Tone Brass(0xffb653,.36f,.51f,.14f),Pane(0xffb148,.31f,.22f,.62f),Water(0x35c4c0,.08f,.1f,.25f);
const Tone Saffron(0xffb02e,.9f,0.f,.1f),Coral(0xee5540,.88f,0.f,.1f),Linen(0xfff0cf,.92f,0.f,.1f);
const Tone Frond(0x3f9160,.8f),Shoot(0x8fbf5a,.8f);
// Rope and yarn are so dull that the mason leaves them alone. Copper is for pans only.
const Tone Hemp(0xc79c62,.95f),Copper(0xcd7440,.3f,.5f,.06f);

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}

// Some of the colour and glow of a second paint, on the finish of the first.
static Tone Blend(const Tone& From,const Tone& To,double T)
{
    Tone Mix=From;
    Mix.Color=FMath::Lerp(From.Color,To.Color,float(FMath::Clamp(T,0.,1.)));
    return Mix;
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
// One section of something grown: its middle, half its breadth along the side of the
// whole, half its depth square to that, and its paint.
struct FGirth
{
    V At;
    double Wide,Deep;
    Tone Paint;
};
// One corner of a curved skin: its place, the way it looks and its paint.
struct FSpot
{
    V At,Out;
    Tone Paint;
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
// The way a curve runs through a point, from the step before it and the step after. The
// shorter one counts for more, since it keeps closer to the curve. If both counted alike,
// light would climb a dome of uneven rows by fits and starts, and show it in tiers.
template<class TStep> static TStep Through(const TStep& Back,const TStep& Ahead)
{
    return (Back.GetSafeNormal()*Ahead.Size()+Ahead.GetSafeNormal()*Back.Size()).GetSafeNormal();
}
// Lights a closed skin of turned rows in that way. A row that is drawn into a point keeps
// the light it has.
static void Burnish(Reef::FReefMesh& Mesh,int First,int Cols)
{
    const auto& P=Mesh.P;
    const int Last=(P.Num()-First)/Cols-1;
    for(int J=0;J<=Last;++J)for(int K=0;K<Cols;++K)
    {
        const int Row=First+J*Cols,Here=Row+K;
        const V Back=P[Here]-P[J>0?Here-Cols:Here],Ahead=P[J<Last?Here+Cols:Here]-P[Here];
        const V Rise=J==0?Ahead:J==Last?Back:Through(Back,Ahead);
        const V Out=((P[Row+(K+1)%Cols]-P[Row+(K+Cols-1)%Cols])^Rise).GetSafeNormal();
        if(!Out.IsZero())Mesh.N[Here]=(Out|Mesh.N[Here])<0.?-Out:Out;
    }
}

// A drawing surface. X leaves the wall, Y runs along it and Z is up.
struct FSide
{
    V Foot;
    FQuat Turn;
    FSide(V Base,double Yaw):Foot(Base),Turn(V::UpVector,Yaw){}
    V operator()(V Local) const {return Foot+Turn.RotateVector(Local);}
    V operator()(double Out,double Along,double Up) const {return (*this)(V(Out,Along,Up));}
    FSide Slide(double Along) const
    {
        FSide F=*this;
        F.Foot=(*this)(0.,Along,0.);
        return F;
    }
    // The far face of a wall this thick. Along runs the other way there.
    FSide Behind(double Depth) const
    {
        FSide F=*this;
        F.Foot=(*this)(-Depth,0.,0.);
        F.Turn=Turn*FQuat(V::UpVector,UE_DOUBLE_PI);
        return F;
    }
};

// An arch and the wall it is cut from. Half is half of the clear width, Spring
// the top of the jambs and Rise the height of the curve. The wall runs from Lo
// to Hi and from Low to Top. Crest is collider above Top, for a parapet that
// draws its own teeth.
struct FCut
{
    double Half,Spring,Rise,Lo,Hi,Low,Top,Depth;
    double Sill=-1000.,Crest=0.,Band=22.;
    // Whether grooves part the stones of its ring, as they always do over striped jambs. Only
    // art reads this.
    bool Joints=false;
};

struct FKhan
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, chest or walk reads this.
    const bool Ornate;
    // Uneven glazes. Colour alone, never a size or a place.
    FRandomStream Kiln;

    FKhan(FNightLandscape& Site,V Origin,double Yaw)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Kiln(23117){}

    int Panel(Part Type,std::initializer_list<int> Under={},int Strength=0)
    {
        const int Id=Kit.Panel(Type,Strength);
        for(const int Base:Under)Kit.RestOn(Id,Base);
        return Id;
    }

    // Boxes by two opposite corners, in the plan or on a face. Stop collides,
    // Trim is seen and Mass is both. Corners may arrive mirrored.
    void Stop(int Id,V Lo,V Hi){Kit.Block(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs());}
    void Trim(int Id,V Lo,V Hi,Tone Paint)
    {
        if(Ornate)Kit.Box(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Paint);
    }
    void Mass(int Id,V Lo,V Hi,Tone Paint){Stop(Id,Lo,Hi);Trim(Id,Lo,Hi,Paint);}
    void Stop(int Id,const FSide& F,V Lo,V Hi){Kit.Block(Id,F((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),F.Turn);}
    void Trim(int Id,const FSide& F,V Lo,V Hi,Tone Paint)
    {
        if(Ornate)Kit.Box(Id,F((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Paint,F.Turn);
    }
    void Mass(int Id,const FSide& F,V Lo,V Hi,Tone Paint){Stop(Id,F,Lo,Hi);Trim(Id,F,Lo,Hi,Paint);}
    // A bar let into a wall. The side that lies in the wall never shows and is not laid.
    void Bar(int Id,const FSide& F,V From,V To,Tone Paint)
    {
        const V A=From.ComponentMin(To),B=From.ComponentMax(To);
        Leaf(Id,F(B.X,A.Y,A.Z),F(B.X,B.Y,A.Z),F(B.X,B.Y,B.Z),F(B.X,A.Y,B.Z),Paint);
        Leaf(Id,F(A.X,A.Y,A.Z),F(B.X,A.Y,A.Z),F(B.X,A.Y,B.Z),F(A.X,A.Y,B.Z),Paint);
        Leaf(Id,F(B.X,B.Y,A.Z),F(A.X,B.Y,A.Z),F(A.X,B.Y,B.Z),F(B.X,B.Y,B.Z),Paint);
        Leaf(Id,F(B.X,A.Y,B.Z),F(B.X,B.Y,B.Z),F(A.X,B.Y,B.Z),F(A.X,A.Y,B.Z),Paint);
        Leaf(Id,F(A.X,A.Y,A.Z),F(A.X,B.Y,A.Z),F(B.X,B.Y,A.Z),F(B.X,A.Y,A.Z),Paint);
    }

    // Flat work. (P1-P0)^(P2-P0) points to the side that is seen.
    void Leaf(int Id,V P0,V P1,V P2,V P3,Tone Paint)
    {
        if(Ornate)Kit.Art(Id).Quad(Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Paint);
    }
    // The same, washed from its first two corners to its last two.
    void Leaf(int Id,V P0,V P1,V P2,V P3,Tone Low,Tone High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        Mesh.Quad(Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Low);
        for(int K=Mesh.Colors.Num()-2;K<Mesh.Colors.Num();++K)Mesh.Colors[K]=High.Color;
    }
    // One cell of a curved skin. It keeps four corners of its own, so that the mason lays
    // tile on it as on any flat leaf and paints meet in a clean line. Only the light runs
    // on into the next cell. Corners go round it, either way.
    void Cell(int Id,const FSpot& A,const FSpot& B,const FSpot& D,const FSpot& E)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(const FSpot* Spot:{&A,&B,&D,&E})Mesh.Vertex(Kit.At(Spot->At),Kit.Heading.RotateVector(Spot->Out),Spot->Paint);
        Stitch(Mesh,First,First+1,First+2);
        Stitch(Mesh,First,First+2,First+3);
    }
    // A narrow skin of Rows cells along an edge or a curve, between two or more lines of
    // corners. On gives the corner by row and line, with a light of its own. It turns an edge
    // where two lines look different ways, and runs on round an arch where each line turns
    // as it goes. A row may draw together into a point. If all of it is flat, the mason
    // dresses it like any wall.
    template<class TOn> void Fillet(int Id,int Rows,int Lines,TOn On)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(int J=0;J<=Rows;++J)for(int K=0;K<Lines;++K)
        {
            const FSpot Spot=On(J,K);
            Mesh.Vertex(Kit.At(Spot.At),Kit.Heading.RotateVector(Spot.Out),Spot.Paint);
        }
        for(int J=0;J<Rows;++J)for(int K=0;K+1<Lines;++K)
        {
            const int A=First+J*Lines+K,D=A+Lines+1;
            Stitch(Mesh,A,A+1,D);
            Stitch(Mesh,A,D,D-1);
        }
    }
    // A flat face with up to eight corners, which go round it either way.
    void Slice(int Id,const TArray<V,TInlineAllocator<8>>& Rim,V Out,const Tone& Paint)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(const V& P:Rim)Mesh.Vertex(Kit.At(P),Kit.Heading.RotateVector(Out),Paint);
        for(int K=2;K<Rim.Num();++K)Stitch(Mesh,First,First+K-1,First+K);
    }
    // A squared block, set like Trim and washed from its foot to its head. The upright corners
    // that Soft names are worn round by Ease, and light turns them. Only what Show names is
    // laid. 1, 2, 4 and 8 are the sides that look along +X, +Y, -X and -Y. The same numbers
    // stand for the corner where each of these begins, going round it as they do. 16 is
    // the top and 32 the underside.
    void Hewn(int Id,const FSide& F,V From,V To,double Ease,int Soft,int Show,const Tone& Low,const Tone& High)
    {
        if(!Ornate)return;
        const V A=From.ComponentMin(To),B=From.ComponentMax(To),Foot=Lift(A.Z),Head=Lift(B.Z);
        auto Has=[](int Set,int K){return (Set&(1<<(K%4)))!=0;};
        // Where a side begins or ends, in the plan of the block.
        auto Edge=[&](int K,bool End)
        {
            const int At=(End?K+1:K)%4;
            const V Spot(At<2?B.X:A.X,At==1 || At==2?B.Y:A.Y,0.);
            return Has(Soft,At)?Spot+Compass((K+1)*Quarter)*(End?-Ease:Ease):Spot;
        };
        TArray<V,TInlineAllocator<8>> Upper,Under;
        for(int K=0;K<4;++K)
        {
            const V Near=Edge(K,false),Far=Edge(K,true),Past=Edge(K+3,true);
            if(Has(Show,K))Leaf(Id,F(Near+Foot),F(Far+Foot),F(Far+Head),F(Near+Head),Low,High);
            if(Has(Soft,K))
            {
                const V Out=F.Turn.RotateVector(Compass(K*Quarter)),Before=F.Turn.RotateVector(Compass((K+3)*Quarter));
                Cell(Id,{F(Past+Foot),Before,Low},{F(Near+Foot),Out,Low},{F(Near+Head),Out,High},{F(Past+Head),Before,High});
                Upper.Add(F(Past+Head));
                Under.Add(F(Past+Foot));
            }
            Upper.Add(F(Near+Head));
            Under.Add(F(Near+Foot));
        }
        if(Show&16)Slice(Id,Upper,V::UpVector,High);
        if(Show&32)Slice(Id,Under,-V::UpVector,Low);
    }
    void Hewn(int Id,V From,V To,double Ease,int Soft,int Show,const Tone& Low,const Tone& High)
    {
        Hewn(Id,FSide(V::ZeroVector,0.),From,To,Ease,Soft,Show,Low,High);
    }
    // A flat strip on a face, whose two long edges roll down to it. It stands, or it lies
    // along the wall. A closed one rolls down at both ends as well.
    void Lath(int Id,const FSide& F,double S0,double S1,double Z0,double Z1,double Out,bool Stands,bool Closed,const Tone& Paint)
    {
        const V Ahead=F.Turn.GetAxisX(),Along=F.Turn.GetAxisY();
        const double Ease=FMath::Min(1.3*Out,.3*FMath::Min(S1-S0,Z1-Z0));
        Fillet(Id,Closed?3:1,4,[&](int J,int K)
        {
            // Lines 0 and 3 are the foot of the roll, and lines 1 and 2 its top.
            const int Row=Closed?J:3*J,I=Stands?K:Row,N=Stands?Row:K;
            auto Place=[Ease](int At,double Lo,double Hi){return At==0?Lo:At==1?Lo+Ease:At==2?Hi-Ease:Hi;};
            auto Outer=[](int At){return At==0?-1.:At==3?1.:0.;};
            // The foot looks outward, and lies in the shade of the strip.
            const V Rim=Along*(Stands || Closed?Outer(I):0.)+V::UpVector*(!Stands || Closed?Outer(N):0.);
            const bool Down=!Rim.IsZero();
            return FSpot{F(Down?-.3:Out,Place(I,S0,S1),Place(N,Z0,Z1)),Down?Rim.GetSafeNormal():Ahead,Down?Lit(Paint,.7):Paint};
        });
    }
    // The mark of the house in low relief: two crossed plates on a face, from Low to High out
    // of it. The bevel round each takes a light of its own.
    void Medal(int Id,const FSide& F,double Along,double Up,double R,double Low,double High,const Tone& Paint)
    {
        static constexpr double Sy[]={-1.,1.,1.,-1.},Sz[]={-1.,-1.,1.,1.};
        const V Ahead=F.Turn.GetAxisX();
        for(int K=0;Ornate && K<2;++K)
        {
            const FQuat Spin(V::ForwardVector,K*Eighth);
            const double Half=R*.7071,Cut=.1*R,Top=High+.35*K;
            const Tone Shade=Lit(Paint,.66),Bright=Gleam(Paint,.14);
            auto On=[&](int At,double Size,double X){return F(V(0,Along,Up)+Spin.RotateVector(V(X,Sy[At%4]*Size,Sz[At%4]*Size)));};
            for(int J=0;J<4;++J)
            {
                // The way out of the side between corners J and J+1.
                const V Flank=F.Turn.RotateVector(Spin.RotateVector(V(0,(Sy[J]+Sy[(J+1)%4])*.5,(Sz[J]+Sz[(J+1)%4])*.5)));
                const V Out=(Ahead*Cut+Flank*(Top-Low)).GetSafeNormal();
                Cell(Id,{On(J,Half,Low),Out,Shade},{On(J+1,Half,Low),Out,Shade},{On(J+1,Half-Cut,Top),Out,Paint},{On(J,Half-Cut,Top),Out,Paint});
            }
            Cell(Id,{On(0,Half-Cut,Top),Ahead,Paint},{On(1,Half-Cut,Top),Ahead,Paint},{On(2,Half-Cut,Top),Ahead,Bright},{On(3,Half-Cut,Top),Ahead,Bright});
        }
    }
    void Prick(Reef::FReefMesh& Mesh,V P0,V P1,V P2,Tone Paint)
    {
        P0=Kit.At(P0);P1=Kit.At(P1);P2=Kit.At(P2);
        const V Normal=((P1-P0)^(P2-P0)).GetSafeNormal();
        const int First=Mesh.P.Num();
        Mesh.Vertex(P0,Normal,Paint);Mesh.Vertex(P1,Normal,Paint);Mesh.Vertex(P2,Normal,Paint);
        Mesh.Tri(First,First+2,First+1);
    }
    void Facet(int Id,V P0,V P1,V P2,Tone Paint)
    {
        if(Ornate)Prick(Kit.Art(Id),P0,P1,P2,Paint);
    }
    void Plate(int Id,const FSide& F,double Out,double S0,double S1,double Z0,double Z1,Tone Paint)
    {
        Leaf(Id,F(Out,S0,Z0),F(Out,S1,Z0),F(Out,S1,Z1),F(Out,S0,Z1),Paint);
    }
    void Gem(int Id,const FSide& F,double Out,double Along,double Up,double Wide,double Tall,Tone Paint)
    {
        Leaf(Id,F(Out,Along-Wide,Up),F(Out,Along,Up-Tall),F(Out,Along+Wide,Up),F(Out,Along,Up+Tall),Paint);
    }
    // Two crossed squares, the mark of the house.
    void Star(int Id,const FSide& F,double Out,double Along,double Up,double R,Tone Paint)
    {
        const double Half=R*.7071;
        Gem(Id,F,Out,Along,Up,R,R,Paint);
        Plate(Id,F,Out+.25,Along-Half,Along+Half,Up-Half,Up+Half,Paint);
    }
    void Flag(int Id,double X0,double X1,double Y0,double Y1,double Z,Tone Paint)
    {
        const double Near=FMath::Min(Y0,Y1),Far=FMath::Max(Y0,Y1);
        Leaf(Id,V(X0,Near,Z),V(X1,Near,Z),V(X1,Far,Z),V(X0,Far,Z),Paint);
    }
    // A face that looks straight up, for patterns on a floor.
    static FSide Flat(V Center)
    {
        FSide F(Center,0.);
        F.Turn=FQuat(V::RightVector,-Quarter);
        return F;
    }

    // Lays what stands about the vertical so that it stands out of a face.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}
    void Disc(int Id,const FSide& F,V Hub,double Lo,double Hi,double R0,double R1,Tone Paint,int Steps)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(F(Hub)),Lo,Hi,R0,R1,Paint,Steps,0.,Tau,Kit.Turn(F.Turn*Outward()));
    }
    void Pole(int Id,V From,V To,double R,Tone Paint,int Sides=3)
    {
        if(Ornate)Kit.Rod(Id,From,To,R,Paint,Sides);
    }
    void Ball(int Id,V Center,double R,Tone Paint,int Steps=8)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Rows=Steps/2;
        Mould(Mesh,Rows,Steps,[&](int J,int K)
            {
                const double Rise=UE_DOUBLE_PI*(double(J)/Rows-.5);
                return Center+Compass(K*Tau/Steps)*(R*cos(Rise))+Lift(R*sin(Rise));
            },[&](int,int){return Paint;});
        Weather(Mesh,First,.66,1.04);
    }

    // Thrown on a wheel. The rings run up the outside, over the rim and down within it.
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
    // A roof that is thrown like that, and lit as the one curve its rings were taken from.
    void Domed(int Id,V Foot,std::initializer_list<FRing> Rings,int Sides)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Thrown(Id,Foot,Rings,Sides);
        Burnish(Mesh,First,Sides);
    }
    // Four sides about a plan of half sizes X and Y, all swept along one curve. A ring says
    // how high a row lies, how far it stands out from that plan, and its paint. Light runs
    // on from row to row, and the corners between the sides stay sharp.
    void Swept(int Id,V Foot,double X,double Y,std::initializer_list<FRing> Rings)
    {
        const FRing* Ring=Rings.begin();
        const int Last=int(Rings.size())-1;
        auto Step=[&](int J){return FVector2D(Ring[J+1].R-Ring[J].R,Ring[J+1].Z-Ring[J].Z);};
        for(int K=0;Ornate && K<4;++K)
        {
            const V Out=Compass(K*Quarter),Along=Compass(K*Quarter+Quarter);
            auto On=[&](int J,double Side)
            {
                const FVector2D Way=Through(Step(FMath::Max(J-1,0)),Step(FMath::Min(J,Last-1)));
                const V Where=Out*((K%2?Y:X)+Ring[J].R)+Along*(Side*((K%2?X:Y)+Ring[J].R))+Lift(Ring[J].Z);
                return FSpot{Foot+Where,Out*Way.Y-Lift(Way.X),Ring[J].Paint};
            };
            for(int J=0;J<Last;++J)Cell(Id,On(J,-1.),On(J,1.),On(J+1,1.),On(J+1,-1.));
        }
    }
    // Stone dressed to a plan of eight sides, with rings as above. Every side stays flat
    // and every corner sharp. A ring that is given twice only changes the paint.
    void Dressed(int Id,V Foot,std::initializer_list<FRing> Rings)
    {
        const FRing* Ring=Rings.begin();
        for(int J=1;Ornate && J<int(Rings.size());++J)
        {
            const FRing& Low=Ring[J-1];
            const FRing& High=Ring[J];
            if(FMath::Abs(Low.Z-High.Z)+FMath::Abs(Low.R-High.R)<.01)continue;
            for(int K=0;K<8;++K)
            {
                const V Near=Compass((K-.5)*Eighth),Far=Compass((K+.5)*Eighth);
                const V P0=Foot+Near*Low.R+Lift(Low.Z),P1=Foot+Far*Low.R+Lift(Low.Z);
                const V P2=Foot+Far*High.R+Lift(High.Z),P3=Foot+Near*High.R+Lift(High.Z),Out=((P1-P0)^(P2-P0)).GetSafeNormal();
                Cell(Id,{P0,Out,Low.Paint},{P1,Out,Low.Paint},{P2,Out,High.Paint},{P3,Out,High.Paint});
            }
        }
    }
    // Grown along a line that stays in one plane, with Side square to it. An end closes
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
                const double A=K*Tau/Sides-Quarter;
                Mesh.Vertex(Kit.At(Here.At+Side*(cos(A)*Here.Wide)+Down*(sin(A)*Here.Deep)),V::UpVector,Here.Paint);
            }
        }
        Knit(Mesh,First,Sides,true);
    }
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

    // A skin over rows of corners that run round a piece, counter-clockwise from above when
    // the rows go up. A row that draws together takes one corner here, and not one for every
    // column as in Weave. A row that is laid twice is a clean edge: of the paint if the two
    // differ in it, or else of the light.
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

    // A pot on a narrow foot. The collar starts in a clean line and ends in a rolled lip,
    // and the hollow goes down into the dark.
    void Jar(int Id,V Foot,double High,double Girth,const Tone& Body,const Tone& Neck)
    {
        if(!Ornate)return;
        // By shares of the height and the girth. More light than one is an edge in the sun.
        // Coat 0 is the body, 1 the collar and 2 the hollow.
        struct FTurn{double Z,R,Light;int Coat;bool Great;};
        static constexpr FTurn Outline[]={{0.,.52,.5,0,false},{.1,.72,.66,0,true},{.23,.88,.82,0,false},{.46,1.,1.,0,false},{.57,.96,1.06,0,true},
            {.67,.845,1.12,0,false},{.75,.675,.95,0,true},{.82,.5,.8,0,false},{.82,.5,.94,1,false},{.89,.44,.72,1,false},
            {.975,.625,1.,1,false},{1.,.59,1.3,1,false},{.95,.45,1.,2,false},{.8,0.,1.,2,false}};
        const bool Grand=Girth>16.;
        const int Sides=Girth<14.?10:Girth<20.?12:Girth<28.?14:16;
        TArray<FRing,TInlineAllocator<16>> Rings;
        for(const FTurn& Turn:Outline)
        {
            // Only a great jar takes every row.
            if(Turn.Great && !Grand)continue;
            const Tone& Raw=Turn.Coat==0?Body:Turn.Coat==1?Neck:Dusk;
            Rings.Add({Turn.Z*High,Turn.R*Girth,Turn.Light>1.?Gleam(Raw,Turn.Light-1.):Lit(Raw,Turn.Light)});
        }
        Mould(Kit.Art(Id),Rings.Num()-1,Sides,[&](int J,int K){return Foot+Compass(K*Tau/Sides)*Rings[J].R+Lift(Rings[J].Z);},
            [&](int J,int){return Rings[J].Paint;});
    }
    // A board with round corners and a soft edge, for a table that people sit at. Its top is
    // one flat face, so the grain still runs across it.
    void Tabletop(int Id,V Lo,V Hi,double Corner,const Tone& Paint)
    {
        if(!Ornate)return;
        // How far in from the edge each row lies, how high by shares of the thickness, and
        // how much light it gets.
        static constexpr double Edge[][3]={{3.,0.,.5},{.5,.16,.72},{0.,.5,.94},{.5,.86,1.06},{2.2,1.,1.}};
        constexpr int Cols=16;
        auto& Mesh=Kit.Art(Id);
        Mould(Mesh,4,Cols,[&](int J,int K)
            {
                // Four steps turn each corner. The first one is between +X and -Y.
                const int Turn=K/4;
                const V Heart(Turn<2?Hi.X-Corner:Lo.X+Corner,Turn%3?Hi.Y-Corner:Lo.Y+Corner,FMath::Lerp(Lo.Z,Hi.Z,Edge[J][1]));
                return Heart+Compass((Turn-1+K%4/3.)*Quarter)*(Corner-Edge[J][0]);
            },[&](int J,int){return Lit(Paint,Edge[J][2]);});
        // Light turns right over to the level of the top.
        const int Rim=Mesh.P.Num()-Cols,First=Mesh.P.Num();
        for(int K=0;K<Cols;++K)
        {
            const V Spot=Mesh.P[Rim+K];
            Mesh.N[Rim+K]=V::UpVector;
            Mesh.Vertex(Spot,V::UpVector,Paint);
            if(K>1)Mesh.Tri(First,First+K,First+K-1);
        }
    }
    // A timber whose four long edges are planed round. The broad faces stay flat and keep
    // their grain, and light turns from each to the next. Axis is the way that it runs, from
    // Low to High.
    void Planed(int Id,V Lo,V Hi,int Axis,double Ease,const Tone& Low,const Tone& High,bool Ends)
    {
        if(!Ornate)return;
        static constexpr double Faces[][2]={{1.,0.},{0.,1.},{-1.,0.},{0.,-1.}};
        const int U=(Axis+1)%3,W=(Axis+2)%3;
        const V Mid=(Lo+Hi)*.5,Half=(Hi-Lo)*.5;
        // Every face has two corners. The next face begins where the edge has turned.
        auto Out=[&](int K)
        {
            V Facing=V::ZeroVector;
            Facing[U]=Faces[K/2%4][0];
            Facing[W]=Faces[K/2%4][1];
            return Facing;
        };
        auto On=[&](int K,bool Far)
        {
            const double Side=K%2?1.:-1.,X=Faces[K/2%4][0],Y=Faces[K/2%4][1];
            V Spot=Mid;
            Spot[Axis]=Far?Hi[Axis]:Lo[Axis];
            Spot[U]+=X*Half[U]-Y*Side*(Half[U]-Ease);
            Spot[W]+=Y*Half[W]+X*Side*(Half[W]-Ease);
            return Spot;
        };
        for(int K=0;K<8;++K)
            Cell(Id,{On(K,false),Out(K),Low},{On(K+1,false),Out(K+1),Low},{On(K+1,true),Out(K+1),High},{On(K,true),Out(K),High});
        auto& Mesh=Kit.Art(Id);
        for(int End=0;Ends && End<2;++End)
        {
            V Facing=V::ZeroVector;
            Facing[Axis]=End?1.:-1.;
            const int First=Mesh.P.Num();
            for(int K=0;K<8;++K)Mesh.Vertex(Kit.At(On(K,End>0)),Kit.Heading.RotateVector(Facing),End?High:Low);
            for(int K=1;K<7;++K)Stitch(Mesh,First,First+K,First+K+1);
        }
    }
    // The same star cut from two plates of brass, for the skyline. It faces X, and the
    // bevel round each plate takes a light of its own.
    void Emblem(int Id,V Center,double R)
    {
        static constexpr double Sy[]={-1.,1.,1.,-1.},Sz[]={-1.,-1.,1.,1.};
        for(int K=0;Ornate && K<2;++K)
        {
            const FQuat Turn(V::ForwardVector,K*Eighth);
            const double Half=R*.7071,Cut=.16*R,Thick=3.+.4*K,Edge=.8;
            auto On=[&](int At,double Size,double Out){return Center+Turn.RotateVector(V(Out,Sy[At%4]*Size,Sz[At%4]*Size));};
            for(int J=0;J<4;++J)
            {
                // The way out of the side between corners J and J+1.
                const V Flank=Turn.RotateVector(V(0,(Sy[J]+Sy[(J+1)%4])*.5,(Sz[J]+Sz[(J+1)%4])*.5));
                Cell(Id,{On(J,Half,-Edge),Flank,Brass},{On(J+1,Half,-Edge),Flank,Brass},{On(J+1,Half,Edge),Flank,Brass},{On(J,Half,Edge),Flank,Brass});
                for(const double S:{-1.,1.})
                {
                    const V Out=(V(S*Cut,0,0)+Flank*(Thick-Edge)).GetSafeNormal();
                    const Tone Low=Lit(Brass,.7);
                    Cell(Id,{On(J,Half,S*Edge),Out,Low},{On(J+1,Half,S*Edge),Out,Low},{On(J+1,Half-Cut,S*Thick),Out,Brass},{On(J,Half-Cut,S*Thick),Out,Brass});
                }
            }
            for(const double S:{-1.,1.})
            {
                const V Out(S,0,0);
                const Tone Bright=Gleam(Brass);
                Cell(Id,{On(0,Half-Cut,S*Thick),Out,Brass},{On(1,Half-Cut,S*Thick),Out,Brass},{On(2,Half-Cut,S*Thick),Out,Bright},{On(3,Half-Cut,S*Thick),Out,Bright});
            }
        }
    }
    // A shallow fall of water from a brass spout. Long is how far the pipe stands out, and
    // Fling how much farther the water gets while it falls by Drop.
    void Spout(int Id,const FSide& F,double Along,double Up,double Long,double Fling,double Drop)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Side=F.Turn.GetAxisY();
        TArray<FGirth,TInlineAllocator<16>> Pipe,Jet;
        Pipe.Add({F(1.,Along,Up),6.4,6.4,Lit(Brass,.55)});
        Pipe.Add({F(6.,Along,Up),5.4,5.4,Brass});
        Pipe.Add({F(.72*Long,Along,Up-6.),5.,5.,Brass});
        Pipe.Add({F(Long-3.,Along,Up-9.),6.,6.,Lit(Brass,.8)});
        Pipe.Add({F(Long,Along,Up-9.6),6.2,6.2,Gleam(Brass,.3)});
        Pipe.Add({F(Long+.6,Along,Up-9.7),3.4,3.4,Dusk});
        Grown(Mesh,Pipe,Side,8);
        for(int K=0;K<=6;++K)
        {
            const double T=K/6.;
            Jet.Add({F(Long-1.+Fling*T,Along,Up-9.7-Drop*T*T),3.4+1.2*T,3.2-.8*T,Gleam(Water,.5*T*T)});
        }
        Grown(Mesh,Jet,Side,6);
    }
    // Where it breaks, in one low ring. This belongs to whatever holds the water.
    void Splash(int Id,V Where)
    {
        const Tone Foam=Gleam(Water,.7);
        Thrown(Id,Where,{{.9,12.,Gleam(Water,.15)},{1.7,8.6,Foam},{1.2,5.4,Water},{2.6,2.8,Foam},{2.8,0.,Foam}},10);
    }
    // Still water that deepens away from its rim.
    void Pond(int Id,double X0,double X1,double Y0,double Y1,double Z)
    {
        if(!Ornate)return;
        const Tone Shoal=Gleam(Water,.24),Middle=Lit(Water,.62),Depth=Lit(Water,.4);
        Weave(Kit.Art(Id),4,2,[&](int J,int K)
            {
                static constexpr double Share[]={0.,.16,.5,.84,1.};
                return V(FMath::Lerp(X0,X1,Share[J]),FMath::Lerp(Y0,Y1,K*.5),Z);
            },
            [&](int J,int K){return J%4==0 || K!=1?Shoal:J==2?Depth:Middle;},Lift(1.));
    }
    // Four sloping sides, open at both ends.
    void Taper(int Id,V Foot,double Z0,double X0,double Y0,double Z1,double X1,double Y1,Tone Paint)
    {
        static constexpr double Sx[]={-1.,1.,1.,-1.},Sy[]={-1.,-1.,1.,1.};
        for(int K=0;K<4;++K)
        {
            const int J=(K+1)%4;
            Leaf(Id,Foot+V(Sx[K]*X0,Sy[K]*Y0,Z0),Foot+V(Sx[J]*X0,Sy[J]*Y0,Z0),
                Foot+V(Sx[J]*X1,Sy[J]*Y1,Z1),Foot+V(Sx[K]*X1,Sy[K]*Y1,Z1),Paint);
        }
    }
    Tone Fired(Tone Glaze)
    {
        const float Gain=Kiln.FRandRange(.88f,1.14f),Shine=Glaze.Color.A;
        Glaze.Color*=Gain;
        Glaze.Color.A=Shine;
        return Glaze;
    }

    // The edge of an arch, where T runs from 0 at the left foot to 1 at the right.
    static FVector2D Arc(double T,double Half,double Spring,double Rise)
    {
        const double A=T*UE_DOUBLE_PI;
        return FVector2D(-cos(A)*Half,Spring+sin(A)*Rise);
    }
    // The way out of it at the same place, square to the curve.
    static FVector2D Square(double T,double Half,double Rise)
    {
        const double A=T*UE_DOUBLE_PI;
        return FVector2D(-cos(A)*Rise,sin(A)*Half).GetSafeNormal();
    }
    static V Square(const FSide& F,double T,double Half,double Rise)
    {
        const FVector2D Out=Square(T,Half,Rise);
        return F.Turn.RotateVector(V(0.,Out.X,Out.Y));
    }
    // Stone K of Count from the left foot.
    static FVector2D Sweep(int K,int Count,double Half,double Spring,double Rise){return Arc(double(K)/Count,Half,Spring,Rise);}
    // Fill from an arch out to a square frame. A ring of stones hides the lower edge, so four
    // straight pieces are enough as long as that edge runs well under them. A frame that is
    // narrower than the arch cuts off its feet.
    void Spandrel(int Id,const FSide& F,double Out,double Half,double Spring,double Rise,double S0,double S1,double Z1,Tone Paint)
    {
        if(S0<-Half)Plate(Id,F,Out,S0,-Half,Spring,Z1,Paint);
        if(S1>Half)Plate(Id,F,Out,Half,S1,Spring,Z1,Paint);
        constexpr int Count=4;
        const double Foot=FMath::Acos(FMath::Min(1.,FMath::Min(S1,-S0)/Half))/UE_DOUBLE_PI;
        auto On=[&](int K){return Arc(FMath::Lerp(Foot,1.-Foot,double(K)/Count),Half,Spring,Rise);};
        for(int K=0;K<Count;++K)
        {
            const FVector2D A=On(K),B=On(K+1);
            Leaf(Id,F(Out,A.X,A.Y),F(Out,B.X,B.Y),F(Out,B.X,Z1),F(Out,A.X,Z1),Paint);
        }
    }

    // How far a ring of stones stands out of its wall, how much of it is worn round toward
    // the opening and toward the wall, and half the breadth of a groove between two stones.
    // Every stone is cut into Fine straight pieces.
    static constexpr double Raised=3.5,Arris=1.6,Skirt=1.8,Groove=1.1;
    static constexpr int Fine=2;

    // Cut stones, paler toward their backs. The front of each stays flat and keeps its grain.
    // Its edges roll over, toward the opening and down to the wall, and light runs along both
    // of them as one curve from foot to foot. The keystone stands out a little farther. Eye
    // is where the roll toward the opening ends: on the glaze of a real arch, or behind a
    // pane. Joints cuts a groove between every two stones. Bare closes both feet from below,
    // where nothing carries them.
    void Voussoirs(int Id,const FSide& F,double Half,double Spring,double Rise,double Wide,int Count,const Tone& Odd,const Tone& Even,double Eye,bool Joints,bool Bare)
    {
        const V Ahead=F.Turn.GetAxisX();
        const int Key=Count/2;
        for(int K=0;Ornate && K<Count;++K)
        {
            const Tone Paint=K==Key?Lagoon:K%2?Even:Odd,Deep=Lit(Paint,.5);
            const double Out=Raised+(K==Key?1.5:0.);
            // Whether its left end and its right end go down into a groove.
            const bool Cut[]={K>0?(Joints || K==Key || K==Key+1):Bare,K<Count-1?(Joints || K==Key || K==Key-1):Bare};
            // Where row J of the stone lies on the arch. Its front stops short of a groove.
            auto Row=[&](int J,bool Short)
            {
                const double T=(K+double(J)/Fine)/Count,A=T*UE_DOUBLE_PI;
                if(!Short || !(J==0?Cut[0]:(J==Fine && Cut[1])))return T;
                const double Pace=UE_DOUBLE_PI*FVector2D((Half+.5*Wide)*sin(A),(Rise+.5*Wide)*cos(A)).Size();
                return T+(J==0?Groove:-Groove)/Pace;
            };
            auto On=[&](double T,double Off,double X)
            {
                const FVector2D P=Arc(T,Half+Off,Spring,Rise+Off);
                return F(X,P.X,P.Y);
            };
            // The light falls off a little toward both ends, which sets each stone off from the
            // next even where they meet without a groove.
            auto Face=[&](int J)
            {
                const double Lean=J==0?-.2:J==Fine?.2:0.;
                return (Ahead+(Square(F,Row(J,false),Half,Rise)^Ahead)*Lean).GetSafeNormal();
            };
            Fillet(Id,Fine,2,[&](int J,int L)
            {
                return FSpot{On(Row(J,true),L?Wide-Skirt:Arris,Out),Face(J),L?Paint:Lit(Paint,.86)};
            });
            Fillet(Id,Fine,2,[&](int J,int L)
            {
                const double T=Row(J,L==0);
                return L?FSpot{On(T,0.,Eye),-Square(F,T,Half,Rise),Lit(Paint,.72)}:FSpot{On(T,Arris,Out),Face(J),Paint};
            });
            Fillet(Id,Fine,2,[&](int J,int L)
            {
                const double T=Row(J,L==0);
                return L?FSpot{On(T,Wide,-.3),Square(F,T,Half+Wide,Rise+Wide),Lit(Paint,.8)}:FSpot{On(T,Wide-Skirt,Out),Face(J),Paint};
            });
            for(const int End:{0,1})
            {
                if(!Cut[End])continue;
                const int J=End*Fine;
                const double T=Row(J,false),Near=Row(J,true);
                const V Away=(Square(F,T,Half,Rise)^Ahead)*(End?1.:-1.);
                Cell(Id,{On(Near,Arris,Out),Face(J),Paint},{On(Near,Wide-Skirt,Out),Face(J),Paint},{On(T,Wide,-.3),Away,Deep},{On(T,0.,Eye),Away,Deep});
                // Under a foot, what is left between that edge and the wall.
                if(K==End*(Count-1))Slice(Id,{On(T,0.,Eye),On(T,Wide,-.3),On(T,0.,-.3)},Away,Deep);
            }
        }
    }
    // A ledge through a wall or on its face, Side to either hand and from Z0 up to Z1. Its
    // upper edge is worn round at X1, and at X0 as well if Both ends of it stand clear.
    void Ledge(int Id,const FSide& F,double X0,double X1,double Side,double Z0,double Z1,bool Both,const Tone& Paint)
    {
        if(!Ornate)return;
        constexpr double Ease=1.8;
        const V Ahead=F.Turn.GetAxisX(),Along=F.Turn.GetAxisY();
        const Tone Low=Lit(Paint,.84);
        const double Rear=Both?X0+Ease:X0,Brim=Z1-Ease;
        Leaf(Id,F(X1,-Side,Z0),F(X1,Side,Z0),F(X1,Side,Brim),F(X1,-Side,Brim),Low,Paint);
        Cell(Id,{F(X1,-Side,Brim),Ahead,Paint},{F(X1,Side,Brim),Ahead,Paint},{F(X1-Ease,Side,Z1),V::UpVector,Paint},{F(X1-Ease,-Side,Z1),V::UpVector,Paint});
        Leaf(Id,F(X1-Ease,-Side,Z1),F(X1-Ease,Side,Z1),F(Rear,Side,Z1),F(Rear,-Side,Z1),Paint);
        Leaf(Id,F(X0,-Side,Z0),F(X0,Side,Z0),F(X1,Side,Z0),F(X1,-Side,Z0),Low);
        if(Both)
        {
            Leaf(Id,F(X0,Side,Z0),F(X0,-Side,Z0),F(X0,-Side,Brim),F(X0,Side,Brim),Low,Paint);
            Cell(Id,{F(X0,Side,Brim),-Ahead,Paint},{F(X0,-Side,Brim),-Ahead,Paint},{F(Rear,-Side,Z1),V::UpVector,Paint},{F(Rear,Side,Z1),V::UpVector,Paint});
        }
        for(const double S:{-Side,Side})
            Slice(Id,{F(X0,S,Z0),F(X1,S,Z0),F(X1,S,Brim),F(X1-Ease,S,Z1),F(Rear,S,Z1),F(X0,S,Brim)},Along*(S>0.?1.:-1.),Paint);
    }
    // What a striped jamb ends in, and what the ring stands on: a roll of glaze that goes
    // round the jamb from one face of the wall to the other. Its belly turns under at the
    // foot and pales where it turns up. Side is the side of the opening, and Far where the
    // roll ends on the wall.
    void Impost(int Id,const FSide& F,double Side,double Half,double Far,double Back,double Top,const Tone& Glaze)
    {
        if(!Ornate)return;
        // For every line how far it lies in from the widest one, how high under the top, the
        // way it looks, out and up, and its light.
        static constexpr double Belly[][5]={{2.4,-8.6,.36,-.93,.55},{.3,-6.2,.93,-.37,.86},{0.,-2.4,.98,.2,1.04},{1.1,0.,.5,.87,1.16}};
        const V Ahead=F.Turn.GetAxisX(),Along=F.Turn.GetAxisY();
        auto On=[&](int J,int K)
        {
            // Rows 0 and 1 lie on the front, 2 and 3 in the opening, 4 and 5 on the back.
            constexpr double Ease=2.6;
            const auto& Line=Belly[K];
            const bool Within=J==2 || J==3,Rear=J>2;
            const double Step=5.5-Line[0]-(Within?Ease:0.),Near=Half-5.+Line[0]+(Within?0.:Ease);
            const V Out=Within?Along*-Side:Rear?-Ahead:Ahead;
            return FSpot{F(Rear?Back-Step:Step,Side*(J%5==0?Far:Near),Top+Line[1]),(Out*Line[2]+V::UpVector*Line[3]).GetSafeNormal(),
                Line[4]>1.?Gleam(Glaze,Line[4]-1.):Lit(Glaze,Line[4])};
        };
        Fillet(Id,5,4,On);
        TArray<V,TInlineAllocator<8>> Upper,Under,Stub;
        for(int J=0;J<6;++J)
        {
            Upper.Add(On(J,3).At);
            Under.Add(On(J,0).At);
        }
        for(int K=0;K<4;++K)Stub.Add(On(0,K).At);
        for(int K=3;K>=0;--K)Stub.Add(On(5,K).At);
        Slice(Id,Upper,V::UpVector,Glaze);
        Slice(Id,Under,-V::UpVector,Lit(Glaze,.5));
        Slice(Id,Stub,Along*Side,Lit(Glaze,.8));
    }

    // The curve as colliders. A tilted block lies along each shoulder, 8 cm
    // back from the chord, which splits the error either side of the curve.
    // Where the arch springs from a neighbour, a box fits inside the stone.
    void Haunches(int Id,const FSide& F,const FCut& C,double Room)
    {
        constexpr double Bite=8.;
        const double Wide=.5*C.Half,Tall=.866*C.Rise,Long=FMath::Sqrt(Wide*Wide+Tall*Tall);
        const double Thick=FMath::Min(.18*C.Rise,.5*(Room*Long/Tall-Bite)),Shift=Bite+Thick;
        for(const double S:{-1.,1.})
        {
            if(Thick<5.)
                Stop(Id,F,V(-C.Depth,S*.72*C.Half,C.Spring+.694*C.Rise),V(0,S*C.Half,C.Spring+C.Rise));
            else
                Kit.Block(Id,F(-C.Depth*.5,S*(.75*C.Half+Shift*Tall/Long),C.Spring+.433*C.Rise+Shift*Wide/Long),
                    V(C.Depth*.5,Long*.5,Thick),F.Turn*FQuat(V::ForwardVector,-S*FMath::Atan2(Tall,Wide)));
        }
    }
    // One bay of wall with a round-headed opening right through it. Both faces
    // are finished alike. A bay whose Low is at its crown is perched on piers
    // that belong to other panels.
    void Bay(int Id,const FSide& F,const FCut& C,Tone Odd,Tone Even,bool Striped=false)
    {
        const double Crown=C.Spring+C.Rise,Over=C.Top+C.Crest;
        const bool Perched=C.Low>Crown-1.;
        Stop(Id,F,V(-C.Depth,Perched?C.Lo:-C.Half,Crown),V(0,Perched?C.Hi:C.Half,Over));
        if(!Perched && C.Lo<-C.Half)Stop(Id,F,V(-C.Depth,C.Lo,C.Low),V(0,-C.Half,Over));
        if(!Perched && C.Hi>C.Half)Stop(Id,F,V(-C.Depth,C.Half,C.Low),V(0,C.Hi,Over));
        if(C.Sill>C.Low)Stop(Id,F,V(-C.Depth,-C.Half,C.Low),V(0,C.Half,C.Sill));
        Haunches(Id,F,C,Perched?0.:FMath::Min(C.Hi-C.Half,-C.Half-C.Lo));
        if(!Ornate)return;

        const int Count=C.Half<80.?7:11;
        const double Back=-C.Depth,Foot=FMath::Max(C.Low,C.Sill);
        // The edges of a jamb are worn round. Where no impost covers the head of such an edge,
        // it runs out into the corner under the ring.
        const bool Jambs=Foot<C.Spring;
        const int Rows=Striped?1:2;
        const double Ease=Jambs?2.:0.,Head=Striped?C.Spring:C.Spring-7.;
        for(const bool Rear:{false,true})
        {
            const FSide Face=Rear?F.Behind(C.Depth):F;
            const V Ahead=Face.Turn.GetAxisX(),Along=Face.Turn.GetAxisY();
            const double From=Rear?-C.Hi:C.Lo,To=Rear?-C.Lo:C.Hi;
            if(C.Sill>C.Low)Plate(Id,Face,0,From,To,C.Low,C.Sill,Stone);
            for(const double S:{-1.,1.})
            {
                const double End=S>0.?To:From,Edge=S*C.Half,Soft=S*(C.Half+Ease);
                if(S*End<=C.Half)continue;
                if(!Jambs)
                {
                    Plate(Id,Face,0,FMath::Min(Edge,End),FMath::Max(Edge,End),Foot,C.Top,Stone);
                    continue;
                }
                Slice(Id,{Face(0,End,C.Top),Face(0,End,Foot),Face(0,Soft,Foot),Face(0,Soft,Head),Face(0,Edge,C.Spring),Face(0,Edge,C.Top)},Ahead,Stone);
                Fillet(Id,Rows,2,[&](int J,int K)
                {
                    const double Cut=J<2?Ease:0.,Z=J==0?Foot:J==1?Head:C.Spring;
                    return FSpot{K?Face(-Cut,Edge,Z):Face(0,S*(C.Half+Cut),Z),K?Along*-S:Ahead,Gleam(Stone,.15)};
                });
            }
            Spandrel(Id,Face,0,C.Half+C.Band-4.,C.Spring,C.Rise+C.Band-4.,-C.Half,C.Half,C.Top,Stone);
            Voussoirs(Id,Face,C.Half,C.Spring,C.Rise,C.Band,Count,Odd,Even,Raised-Arris,Striped || C.Joints,!Striped && !Perched);
        }
        // The soffit is one round of light from the roll of one ring to that of the other. Its
        // glaze alternates from stone to stone.
        constexpr double Lip=Raised-Arris;
        const int Pieces=Count*Fine;
        for(int I=0;I<Pieces;++I)
        {
            const double T0=double(I)/Pieces,T1=double(I+1)/Pieces;
            const FVector2D A=Arc(T0,C.Half,C.Spring,C.Rise),B=Arc(T1,C.Half,C.Spring,C.Rise);
            const V Eye0=-Square(F,T0,C.Half,C.Rise),Eye1=-Square(F,T1,C.Half,C.Rise);
            const Tone Glaze=I/Fine%2?Violet:Indigo;
            Cell(Id,{F(Lip,A.X,A.Y),Eye0,Glaze},{F(Back-Lip,A.X,A.Y),Eye0,Glaze},{F(Back-Lip,B.X,B.Y),Eye1,Glaze},{F(Lip,B.X,B.Y),Eye1,Glaze});
        }
        if(Perched)
        {
            Leaf(Id,F(Back,-C.Half,C.Spring),F(0,-C.Half,C.Spring),F(0,-C.Half,Crown),F(Back,-C.Half,Crown),Stone);
            Leaf(Id,F(0,C.Half,C.Spring),F(Back,C.Half,C.Spring),F(Back,C.Half,Crown),F(0,C.Half,Crown),Stone);
        }
        for(const double S:{-1.,1.})
        {
            if(!Jambs)continue;
            Fillet(Id,Rows,2,[&](int J,int K)
            {
                const double Cut=J<2?Ease:0.;
                return FSpot{F(K?Back+Cut:-Cut,S*C.Half,J==0?Foot:J==1?Head:C.Spring),F.Turn.GetAxisY()*-S,Stone};
            });
        }
        if(C.Low>0.)
        {
            // The underside, seen once a floor or a pier has been shot away.
            if(C.Sill>C.Low)Leaf(Id,F(0,C.Lo,C.Low),F(Back,C.Lo,C.Low),F(Back,C.Hi,C.Low),F(0,C.Hi,C.Low),Stone);
            else for(const double S:{-1.,1.})
            {
                const double End=S>0.?C.Hi:C.Lo,Edge=S*C.Half,Soft=S*(C.Half+Ease);
                if(S*End>C.Half)Slice(Id,{F(0,End,C.Low),F(0,Soft,C.Low),F(-Ease,Edge,C.Low),F(Back+Ease,Edge,C.Low),F(Back,Soft,C.Low),F(Back,End,C.Low)},-V::UpVector,Stone);
            }
        }
        Leaf(Id,F(Back,C.Lo,C.Low),F(0,C.Lo,C.Low),F(0,C.Lo,C.Top),F(Back,C.Lo,C.Top),Stone);
        Leaf(Id,F(0,C.Hi,C.Low),F(Back,C.Hi,C.Low),F(Back,C.Hi,C.Top),F(0,C.Hi,C.Top),Stone);
        Leaf(Id,F(Back,C.Lo,C.Top),F(0,C.Lo,C.Top),F(0,C.Hi,C.Top),F(Back,C.Hi,C.Top),Stone);
        if(C.Sill>C.Low)Ledge(Id,F,Back-6.,6.,C.Half+9.,C.Sill-8.,C.Sill+.8,true,Cream);
        if(!Striped)return;
        // Seven courses to the spring, every other one rose, then a blue impost. Each of them
        // goes round the jamb in one block and turns both corners with a soft edge.
        const double Course=C.Spring/7.;
        for(const double S:{-1.,1.})
        {
            const int Worn=S>0.?9:6;
            const double Far=FMath::Min((S>0.?C.Hi:-C.Lo)-.5,C.Half+34.);
            for(const int K:{1,3,5})
                Hewn(Id,F,V(Back-1.5,S*(C.Half-1.5),K*Course),V(1.5,S*Far,(K+1)*Course),2.2,Worn,63,Lit(Rose,.92),Rose);
            Hewn(Id,F,V(Back-4.5,S*(C.Half-4.),-12),V(4.5,S*Far,14),2.6,Worn,31,Lit(Umber,.8),Umber);
            Impost(Id,F,S,C.Half,Far,Back,C.Spring+.6,Indigo);
        }
    }

    // Stone surround for a blind arch: two jambs, a ring and a sill. The jambs have the
    // section of the ring, which goes on from them.
    void Frame(int Id,const FSide& F,double Half,double Sill,double Spring,double Rise,double Wide,int Count,const Tone& Odd,const Tone& Even)
    {
        constexpr double Eye=.4;
        const V Ahead=F.Turn.GetAxisX(),Along=F.Turn.GetAxisY();
        for(const double S:{-1.,1.})
        {
            const double Near=S*(Half+Arris),Far=S*(Half+Wide-Skirt);
            const Tone Eaves=Lit(Even,.72),Flank=Lit(Even,.8);
            Plate(Id,F,Raised,FMath::Min(Near,Far),FMath::Max(Near,Far),Sill,Spring,Even);
            Cell(Id,{F(Raised,Near,Sill),Ahead,Even},{F(Eye,S*Half,Sill),Along*-S,Eaves},{F(Eye,S*Half,Spring),Along*-S,Eaves},{F(Raised,Near,Spring),Ahead,Even});
            Cell(Id,{F(Raised,Far,Sill),Ahead,Even},{F(-.3,S*(Half+Wide),Sill),Along*S,Flank},{F(-.3,S*(Half+Wide),Spring),Along*S,Flank},{F(Raised,Far,Spring),Ahead,Even});
        }
        Voussoirs(Id,F,Half,Spring,Rise,Wide,Count,Odd,Even,Eye,false,false);
        Ledge(Id,F,-1.,11.,Half+Wide+4.,Sill-9.,Sill,false,Cream);
    }
    // A panel under a round head in one piece, washed from its heart out to the rim.
    void Window(int Id,const FSide& F,double Out,double Half,double Sill,double Spring,double Rise,int Count,Tone Heart,Tone Rim)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const V Facing=Kit.Heading.RotateVector(F.Turn.GetAxisX());
        Mesh.Vertex(Kit.At(F(Out,0,FMath::Lerp(Sill,Spring+Rise,.46))),Facing,Heart);
        Mesh.Vertex(Kit.At(F(Out,-Half,Sill)),Facing,Rim);
        for(int K=0;K<=Count;++K)
        {
            const FVector2D Edge=Sweep(K,Count,Half,Spring,Rise);
            Mesh.Vertex(Kit.At(F(Out,Edge.X,Edge.Y)),Facing,Rim);
        }
        Mesh.Vertex(Kit.At(F(Out,Half,Sill)),Facing,Rim);
        const int Last=Mesh.P.Num()-1;
        for(int K=First+1;K<=Last;++K)Stitch(Mesh,First,K,K<Last?K+1:First+1);
    }
    // A lit pane behind a carved screen. It is a wall, and reads as one.
    void Screen(int Id,const FSide& Wall,double Along,double Sill,double Half,double Spring)
    {
        if(!Ornate)return;
        const FSide F=Wall.Slide(Along);
        const double Rise=Half*.9;
        constexpr int Count=7;
        // The lamp stands behind the middle of the pane, and smoulders at the frame.
        Tone Heart=Gleam(Pane,.35),Ember=Blend(Pane,Coral,.4);
        Heart.Color.A=.24f;
        Ember.Color.A=.1f;
        Window(Id,F,.8,Half,Sill,Spring,Rise,Count*Fine,Heart,Ember);
        // The laths are lit as if they were round, and their ends go in under the frame.
        const V Ahead=F.Turn.GetAxisX();
        auto Bat=[&](double Out,double S0,double S1,double Z0,double Z1,bool Stands)
        {
            const V Side=(Stands?F.Turn.GetAxisY():V::UpVector)*.36,Low=(Ahead-Side).GetSafeNormal(),High=(Ahead+Side).GetSafeNormal();
            Cell(Id,{F(Out,S0,Z0),Low,Wood},{F(Out,S1,Z0),Stands?High:Low,Wood},{F(Out,S1,Z1),High,Wood},{F(Out,S0,Z1),Stands?Low:High,Wood});
        };
        for(const double S:{-.4,0.,.4})
            Bat(2.2,S*Half-2.2,S*Half+2.2,Sill,Spring+Rise*FMath::Sqrt(1.-FMath::Square(FMath::Abs(S)-2.2/Half))+1.2,true);
        for(const double T:{.33,.66,1.})
        {
            const double Z=FMath::Lerp(Sill,Spring,T);
            Bat(1.6,-Half-1.2,Half+1.2,Z-2.,Z+2.,false);
        }
        Frame(Id,F,Half,Sill,Spring,Rise,11,Count,Indigo,Cream);
    }
    // A tall glazed panel with a chain of stars.
    void Lancet(int Id,const FSide& Wall,double Along,double Half,double Sill,double Spring,int Stars)
    {
        if(!Ornate)return;
        const FSide F=Wall.Slide(Along);
        const double Rise=Half*.9,Pitch=(Spring+Rise*.4-Sill)/Stars,R=FMath::Min(Half*.76,Pitch*.47);
        constexpr int Count=9;
        Window(Id,F,.8,Half,Sill,Spring,Rise,Count*Fine,Gleam(Indigo,.12),Lit(Indigo,.7));
        for(int K=0;K<Stars;++K)
        {
            const double Z=Sill+(K+.5)*Pitch;
            Star(Id,F,1.4,0,Z,R,K%2?Cream:Fired(Lagoon));
            Star(Id,F,2.2,0,Z,R*.55,K%2?Rose:Indigo);
        }
        Frame(Id,F,Half,Sill,Spring,Rise,12,Count,Rose,Cream);
    }
    // A glazed course with a chain of lozenges. It marks every floor line.
    void Frieze(int Id,const FSide& F,double S0,double S1,double Z,double High)
    {
        if(!Ornate)return;
        Bar(Id,F,V(-1,S0+.4,Z+.4),V(3,S1-.4,Z+High-.4),Fired(Indigo));
        const int Count=FMath::Max(1,int((S1-S0)/(High*1.9)));
        const double Pitch=(S1-S0)/Count;
        for(int K=0;K<Count;++K)
            Gem(Id,F,3.7,S0+(K+.5)*Pitch,Z+High*.5,High*.72,High*.34,K%2?Cream:Lagoon);
    }
    void Plinth(int Id,const FSide& F,double S0,double S1)
    {
        Bar(Id,F,V(-2,S0,Sunk),V(6,S1,26),Umber);
        Bar(Id,F,V(-2,S0,26),V(3.4,S1,34),Cream);
    }
    // Long and short stones round an outside corner, which is worn round. Sx and Sy point
    // away from it.
    void Quoins(int Id,V Corner,double Sx,double Sy,double Lo,double Hi)
    {
        const int Courses=FMath::Max(2,FMath::RoundToInt((Hi-Lo)/46.)),Worn=Sx>0.?(Sy>0.?2:1):(Sy>0.?4:8);
        const double Pitch=(Hi-Lo)/Courses;
        for(int K=0;K<Courses;++K)
        {
            const Tone& Paint=K%2?Cream:Rose;
            Hewn(Id,Corner+V(Sx*2.,Sy*2.,Lo+K*Pitch+.8),
                Corner+V(-Sx*(K%2?24.:44.),-Sy*(K%2?44.:24.),Lo+(K+1)*Pitch-.8),2.4,Worn,63,Lit(Paint,.93),Paint);
        }
    }
    // Coping and stepped teeth for the top 22 cm of a parapet. The slots are
    // 12 cm wide, too narrow to aim through, and share the wall's collider.
    void Crest(int Id,const FSide& F,double S0,double S1,double Depth,double Top)
    {
        if(!Ornate)return;
        Trim(Id,F,V(-Depth-3.,S0,Top-22),V(3,S1,Top-16),Indigo);
        const int Count=FMath::Max(1,FMath::RoundToInt((S1-S0)/84.));
        const double Pitch=(S1-S0)/Count;
        for(int K=0;K<Count;++K)
        {
            const double Mid=S0+(K+.5)*Pitch;
            Trim(Id,F,V(-Depth+2.,Mid-Pitch*.5+6.,Top-16),V(-2,Mid+Pitch*.5-6.,Top-7),Stone);
            Trim(Id,F,V(-Depth+2.,Mid-Pitch*.27,Top-7),V(-2,Mid+Pitch*.27,Top+2),Cream);
        }
    }
    void Parapet(int Id,const FSide& F,double S0,double S1,double Depth,double Bed)
    {
        Stop(Id,F,V(-Depth,S0,Bed),V(0,S1,Bed+96));
        Trim(Id,F,V(-Depth,S0,Bed),V(0,S1,Bed+74),Stone);
        Crest(Id,F,S0,S1,Depth,Bed+96);
    }
    // A balustrade on a centreline at floor level. It is solid cover, so its
    // pattern is inlaid and never pierced.
    void Rail(int Id,V From,V To)
    {
        const V Along=To-From;
        const double Half=Along.Size()*.5;
        const FSide F((From+To)*.5,FMath::Atan2(Along.Y,Along.X)-Quarter);
        Stop(Id,F,V(-8,-Half,0),V(8,Half,92));
        Trim(Id,F,V(-8,-Half,0),V(8,Half,84),Stone);
        Trim(Id,F,V(-11,-Half,84),V(11,Half,92),Indigo);
        const int Count=FMath::Max(1,FMath::RoundToInt(2.*Half/74.));
        for(const FSide& Face:{F,F.Behind(0.)})
            for(int K=0;K<Count;++K)
                Gem(Id,Face,8.6,((2.*K+1.)/Count-1.)*Half,43,19,29,K%2?Lagoon:Rose);
    }
    void Joists(int Id,double X0,double X1,int Count,double Y0,double Y1,double Top)
    {
        for(int K=0;K<Count;++K)
        {
            const double X=FMath::Lerp(X0,X1,(K+.5)/Count);
            Trim(Id,V(X-8.,Y0,Top-16),V(X+8.,Y1,Top+.5),Wood);
        }
    }
    // Half sizes. Three stars lie along the longer way. It is wool, whatever glaze lends it a
    // colour, or the mason would take it for tile. Its hem rolls over and lies down.
    void Rug(int Id,V Center,double X,double Y,Tone Field,Tone Border)
    {
        Field=Blend(Linen,Field,1.);
        Border=Blend(Linen,Border,1.);
        const Tone Worn=Lit(Border,.62);
        for(int K=0;K<4;++K)
        {
            const V Out=Compass(K*Quarter),Along=Compass(K*Quarter+Quarter),Rim=Center+Out*(K%2?Y:X)+Lift(.6),Half=Along*(K%2?X:Y);
            const V Fall=Out*1.8-Lift(.55),Miter=Along*1.8;
            Cell(Id,{Rim-Half,V::UpVector,Border},{Rim+Half,V::UpVector,Border},{Rim+Half+Fall+Miter,Out,Worn},{Rim-Half+Fall-Miter,Out,Worn});
        }
        Flag(Id,Center.X-X,Center.X+X,Center.Y-Y,Center.Y+Y,Center.Z+.6,Border);
        Flag(Id,Center.X-X+9.,Center.X+X-9.,Center.Y-Y+9.,Center.Y+Y-9.,Center.Z+1.1,Field);
        const V Step=X>Y?V(X*.6,0,0):V(0,Y*.6,0);
        const double R=FMath::Min(FMath::Max(X,Y)*.27,FMath::Min(X,Y)*.62);
        for(const int K:{-1,0,1})Star(Id,Flat(Center+Step*K),1.6,0,0,R,K?Linen:Border);
    }
    // Every lamp hangs from a hook on the panel that holds it. The tassel ends
    // Drop+3.2*R below the hook.
    void Lantern(int Id,V Hook,double Drop,double R)
    {
        if(!Ornate)return;
        constexpr uint32 Hue=0xff8a34;
        const V Heart=Hook-Lift(Drop+1.3*R);
        Kit.Kindle(Id,Kit.At(Heart),R,Hue);
        TArray<FGirth,TInlineAllocator<16>> Cord;
        Cord.Add({Hook,1.4,1.4,Wood});
        Cord.Add({Heart+Lift(1.35*R),1.4,1.4,Wood});
        Grown(Kit.Art(Id),Cord,V(1,0,0),4);
        // Blown glass between a tassel and a hood of brass, hottest round the middle.
        const FLinearColor Glow=Reef::Dye(Hue,.62f);
        const Tone Ember(Glow),Hot(FMath::Lerp(Glow,Reef::Dye(0xffb840,1.f),.66f)),Warm(FMath::Lerp(Glow,Reef::Dye(0xffce6a,1.f),.43f));
        const Tone Deep=Lit(Brass,.55),Bright=Gleam(Brass,.3);
        // Those of the vault and the tower are the largest, and turned a little finer.
        const int Sides=R<17.?10:12;
        Spun(Id,Heart,{{-1.88*R,0.,Bright},{-1.56*R,.11*R,Brass},{-1.28*R,.36*R,Brass},{-1.06*R,.62*R,Deep}},Sides);
        Spun(Id,Heart,{{-1.12*R,.5*R,Ember},{-.74*R,.9*R,Ember},{-.08*R,1.03*R,Hot},{.62*R,.87*R,Warm},{1.02*R,.6*R,Ember}},Sides);
        Spun(Id,Heart,{{.98*R,.6*R,Deep},{.92*R,1.04*R,Deep},{1.05*R,R,Bright},{1.3*R,.34*R,Brass},{1.54*R,0.,Bright}},Sides);
        if(R<15.)return;
        // The larger ones have a cage, whose four bars close round the glass.
        static constexpr double Cage[][2]={{-1.12,.54},{-.74,.94},{-.08,1.07},{.62,.91},{1.02,.64}};
        for(int K=0;K<4;++K)
        {
            const double A=(K+.5)*Quarter;
            TArray<FGirth,TInlineAllocator<16>> Rod;
            for(const auto& Q:Cage)Rod.Add({Heart+Compass(A)*(Q[1]*R)+Lift(Q[0]*R),.07*R,.07*R,Brass});
            Grown(Kit.Art(Id),Rod,Compass(A-Quarter),3);
        }
    }

    // The shared flight. Treads and the walking surface come from the kit.
    // Below them masonry fills the wedge, so nobody can stand or shoot under a
    // stair. Skip starts the fill further up, where its toe would otherwise
    // show through the slab that carries it. Near and Far put a solid rail on
    // either side, which leaves 172 cm or more between them.
    int Flight(V Foot,double Yaw,bool Near,bool Far,double Skip)
    {
        const int Id=Kit.Stairs(Foot,Yaw,Run,Climb,Breadth,Cream,Stone);
        const FSide F(Foot,Yaw);
        constexpr double Slope=Climb/Run,Side=Breadth*.5-4.;
        const double Angle=FMath::Atan(Slope),Long=Run/FMath::Cos(Angle);
        const FQuat Lean=F.Turn*FQuat(V::RightVector,-Angle);
        const double Mid=(Skip+420.)*.5;
        Kit.Block(Id,F(Mid,0,Mid*Slope)-Lean.GetAxisZ()*60.5,V((420.-Skip)*.5*Long/Run,Side,42.5),Lean);
        const double Bed=Skip>0.?0.:Sunk;
        if(Skip>0.)Stop(Id,F,V(60,-Side,Bed),V(170,Side,20));
        Stop(Id,F,V(160,-Side,Bed),V(280,Side,85));
        Stop(Id,F,V(280,-Side,Bed),V(400,Side,168));
        Stop(Id,F,V(400,-Side,Bed),V(Run,Side,255));
        for(const double S:{-1.,1.})
        {
            if(!(S>0.?Near:Far))continue;
            // Starting 48 cm up the slope keeps its leaning end inside the post.
            Kit.Block(Id,F(0,S*91.,0)+Lean.RotateVector(V(Long*.5+24.,0,35)),V(Long*.5-24.,5,35),Lean);
            for(const int K:{0,1})
            {
                const double X=K?Run-13.:11.,Z=K*Climb;
                Mass(Id,F,V(X-13.,S*86.,Z-12.),V(X+13.,S*97.,Z+104.),Cream);
                Ball(Id,F(X,S*91.5,Z+112.),10,Brass,12);
            }
        }
        if(!Ornate)return Id;

        // A beam that follows the slope from post to post.
        auto Beam=[&](double Y0,double Y1,double Z0,double Z1,Tone Paint)
        {
            constexpr double X0=22.,X1=Run-24.;
            const double L=FMath::Min(Y0,Y1),H=FMath::Max(Y0,Y1);
            auto On=[&](double X,double Y,double Z){return F(X,Y,X*Slope+Z);};
            Leaf(Id,On(X0,L,Z0),On(X1,L,Z0),On(X1,L,Z1),On(X0,L,Z1),Paint);
            Leaf(Id,On(X1,H,Z0),On(X0,H,Z0),On(X0,H,Z1),On(X1,H,Z1),Paint);
            Leaf(Id,On(X0,L,Z1),On(X1,L,Z1),On(X1,H,Z1),On(X0,H,Z1),Paint);
            Leaf(Id,On(X0,H,Z0),On(X0,L,Z0),On(X0,L,Z1),On(X0,H,Z1),Paint);
            Leaf(Id,On(X1,L,Z0),On(X1,H,Z0),On(X1,H,Z1),On(X1,L,Z1),Paint);
        };
        for(const double S:{-1.,1.})
        {
            const V Toe=F(0,S*Side,0),Base=F(Run,S*Side,0),Head=F(Run,S*Side,318);
            if(S>0.)Facet(Id,Base,Toe,Head,Stone);
            else Facet(Id,Toe,Base,Head,Stone);
            if(!(S>0.?Near:Far))continue;
            Beam(S*86.5,S*96.,-16,78,Stone);
            Beam(S*84.,S*98.5,78,85,Indigo);
        }
        Leaf(Id,F(Run,-Side,0),F(Run,Side,0),F(Run,Side,320),F(Run,-Side,320),Stone);
        const FSide Risers=F.Behind(0.);
        for(int K=0;K<20;++K)
            Plate(Id,Risers,.9-K*Run/20.,-66,66,K*17.+2.6,K*17.+14.4,Fired(K%4==1?Lagoon:Indigo));
        return Id;
    }

    // Panels that something else leans on. Pairs run south, then north.
    static double Way(int K){return K?1.:-1.;}
    int Court=INDEX_NONE,Tower=INDEX_NONE,TowerFloor=INDEX_NONE;
    int Arcade[2][3]={},GateArch[2]={},GateSide[2]={},Inner[2]={},Front[2]={},Chamber[2]={},View[2]={};
    int Souk[2]={},Street[4]={},Terrace[3]={};
    int Stable[2]={},Open[4]={},LoftFloor[3]={},LoftCourt[2]={},Bridge[2]={};
    int HallWall[2]={},HallBack[2]={},HallFlank[2]={},HallFront[3]={},HallUpper[2]={},HallRoof[2]={},Balcony[2]={};

    // The terrain is the ground floor. A buried footing carries the paving and
    // lies 15 cm down, below boots, bullets and the bots' survey.
    void Grounds()
    {
        Court=Panel(Part::Masonry);
        Kit.Block(Court,V(0,0,-34),V(480,480,19));
        if(!Ornate)return;
        const Tone Sand(0xe9c394,.92f),Pale(0xf7e2c0,.9f),Terra(0xcc8060,.92f);
        Flag(Court,-420,600,-450,450,.8,Sand);
        Flag(Court,600,1010,-450,450,.8,Terra);
        for(const double S:{-1.,1.})
        {
            // Bands of cool stone run on through the shaded walks.
            Flag(Court,-420,1010,S*450.,S*940.,.8,Terra);
            for(int K=0;K<12;++K)Flag(Court,-372.+K*113.,-334.+K*113.,S*508.,S*902.,1.4,Pale);
            Flag(Court,600,1690,S*104.,S*118.,1.6,Indigo);
            Flag(Court,60.*S-66.,60.*S-54.,-1610,-940,1.6,Indigo);
        }
        Flag(Court,1010,1690,-118,118,.8,Sand);
        Flag(Court,-126,6,-1610,-940,.8,Sand);
        Flag(Court,-1560,-1130,455,635,.8,Sand);
        Flag(Court,-668,-420,452,904,.8,Sand);
        Flag(Court,-1180,-420,-656,-452,.8,Sand);
        for(int K=0;K<6;++K)
        {
            Star(Court,Flat(V(705.+K*178.,0,0)),1.6,0,0,60,K%2?Pale:Rose);
            Star(Court,Flat(V(705.+K*178.,0,0)),2.3,0,0,30,K%2?Lagoon:Indigo);
        }
        // The star round the well is what a glider sees first.
        const FSide Well=Flat(V(90,0,0)),Dial=Flat(V(-800,0,0));
        Star(Court,Well,1.4,0,0,318,Pale);
        Star(Court,Well,2.,0,0,292,Indigo);
        Star(Court,Well,2.6,0,0,232,Lagoon);
        Star(Court,Well,3.2,0,0,212,Pale);
        Flag(Court,-1144,-420,-414,414,.8,Terra);
        Star(Court,Dial,1.4,0,0,306,Indigo);
        Star(Court,Dial,2.,0,0,284,Pale);
        Star(Court,Dial,2.6,0,0,196,Rose);
        Star(Court,Dial,3.2,0,0,176,Indigo);
    }

    void Arcades()
    {
        for(const int K:{0,1})for(int J=0;J<3;++J)
        {
            const int Id=Arcade[K][J]=Panel(Part::Masonry);
            const FSide F(V(-250.+340.*J,K?450.:-506.,0),-Quarter);
            Bay(Id,F,{138,196,92,-170,170,Sunk,316,56},Rose,Cream,true);
            const FSide Yard=K?F:F.Behind(56);
            for(const double S:{-1.,1.})Gem(Id,Yard,.8,S*150.,280,12,18,Lagoon);
        }
    }

    // A deep passage with an arch at each end and one into either arcade, so
    // nobody has to fight straight up the middle.
    void GateBase()
    {
        for(const int K:{0,1})
        {
            GateArch[K]=Panel(Part::Masonry);
            Bay(GateArch[K],FSide(V(K?1010.:636.,0,0),0.),{150,190,104,-180,180,Sunk,316,36,-1000,0,20},Indigo,Cream,true);
        }
        for(const int K:{0,1})
        {
            const double S=Way(K);
            GateSide[K]=Panel(Part::Masonry);
            Bay(GateSide[K],FSide(V(805,K?450.:-506.,0),-Quarter),{110,196,92,-205,205,Sunk,316,56},Rose,Cream,true);

            Inner[K]=Panel(Part::Masonry);
            Mass(Inner[K],V(600,S*180.,Sunk),V(636,S*450.,316),Stone);
            const FSide Yard(V(600,S*315.,0),UE_DOUBLE_PI);
            Plinth(Inner[K],Yard,-135,135);
            Screen(Inner[K],Yard,0,118,40,196);

            // One leaf of the gate hangs behind each foot of the great portal,
            // folded open against the wall.
            Front[K]=Panel(Part::Masonry);
            Mass(Front[K],V(974,S*180.,Sunk),V(1010,S*450.,316),Stone);
            Stop(Front[K],V(1010,S*150.,Sunk),V(1090,S*330.,316));
            Hewn(Front[K],V(1010,S*150.,Sunk),V(1090,S*330.,316),2.2,3,31,Stone,Stone);
            const int Gate=Panel(Part::Timber,{Front[K]});
            Stop(Gate,V(962,S*152.,3),V(974,S*300.,252));
            Hewn(Gate,V(962,S*152.,3),V(974,S*300.,252),2.2,12,31,Lit(Lagoon,.86),Lagoon);
            const FSide Door(V(962,S*226.,0),UE_DOUBLE_PI),Porch(V(1090,S*240.,0),0.),Wing(V(1010,S*390.,0),0.);
            // The star is cut in relief. Domed nails hold the two straps.
            Medal(Gate,Door,0,140,52,-.2,1.9,Brass);
            Medal(Gate,Door,0,140,30,1.7,3.1,Indigo);
            for(const double Z:{34.,222.})
            {
                Lath(Gate,Door,-70,70,Z,Z+11.,1.8,false,true,Brass);
                for(const double Y:{-58.,0.,58.})
                    Spun(Gate,Door(1.6,Y,Z+5.5),{{0,2.7,Lit(Brass,.55)},{1.1,2.1,Brass},{1.8,0,Gleam(Brass,.35)}},8,1.,Door.Turn*Outward());
            }
            Plinth(Front[K],Porch,-90,90);
            Lancet(Front[K],Porch,0,56,64,238,3);
            Plinth(Front[K],Wing,-60,60);
            Screen(Front[K],Wing,0,118,32,196);
            for(int J=0;J<5;++J)
                Hewn(Front[K],V(1012,S*148.5,36.+56.*J),V(1091.5,S*163.,64.+56.*J),2.4,K?1:2,63,Lit(Rose,.92),Rose);

            // The end of the side arch is the one plain stretch of this front.
            Plinth(GateSide[K],FSide(V(1010,S*478.,0),0.),-28,28);

            Chamber[K]=Panel(Part::Floor,{GateArch[0],GateArch[1],Inner[K],Front[K]});
            Mass(Chamber[K],V(600,0,316),V(1010,S*450.,One),Clay);
            Joists(Chamber[K],650,960,3,S*2.,S*449.,316);
            Frieze(Chamber[K],FSide(V(600,S*225.,0),UE_DOUBLE_PI),-225,225,316,24);
            Frieze(Chamber[K],FSide(V(1010,S*75.,0),0.),-75,75,316,24);
            Frieze(Chamber[K],Wing,-60,60,316,24);
            Lantern(Chamber[K],V(753,S*118.,316),8,15);
        }
    }

    // A long cool room behind the arcade, open to the street, the court and the
    // gate. Its street wall rises past the terrace to make a parapet.
    void SouthRange()
    {
        Souk[0]=Panel(Part::Masonry);
        Mass(Souk[0],V(-420,-904,Sunk),V(-384,-506,316),Stone);
        Lancet(Souk[0],FSide(V(-384,-705,0),0.),0,56,58,214,3);
        Souk[1]=Panel(Part::Masonry);
        const FSide East(V(1010,-705,0),0.);
        Stop(Souk[1],East,V(-36,-199,Sunk),V(0,199,One+96));
        Trim(Souk[1],East,V(-36,-199,Sunk),V(0,199,One+74),Stone);
        Plinth(Souk[1],East,-199,199);
        Frieze(Souk[1],East,-199,199,316,24);
        Crest(Souk[1],East,-199,199,36,One+96);
        for(const double S:{-92.,92.})Screen(Souk[1],East,S,130,38,208);

        static constexpr double Posts[]={-420.,-200.,180.,595.,1010.};
        for(int K=0;K<4;++K)
        {
            const bool Gateway=K==1;
            const double Mid=Gateway?-60.:(Posts[K]+Posts[K+1])*.5,S0=Posts[K]-Mid,S1=Posts[K+1]-Mid;
            const int Id=Street[K]=Panel(Part::Masonry);
            const FSide F(V(Mid,-940,0),-Quarter);
            if(Gateway)
            {
                Bay(Id,F,{110,200,90,S0,S1,Sunk,One+74,36,-1000,22},Rose,Cream,true);
                if(Ornate)
                {
                    // A forged arm bows over to the hook.
                    TArray<FGirth,TInlineAllocator<16>> Arm;
                    Arm.Add({F(-1,0,369),3.4,3.4,Lit(Brass,.6)});
                    Arm.Add({F(9,0,375.6),2.9,2.9,Brass});
                    Arm.Add({F(25,0,384),2.5,2.5,Brass});
                    Arm.Add({F(44,0,387.4),2.6,2.6,Gleam(Brass)});
                    Arm.Add({F(50,0,385.6),2.,2.,Brass});
                    Arm.Add({F(51.6,0,381.6),0.,0.,Gleam(Brass,.3)});
                    Grown(Kit.Art(Id),Arm,F.Turn.GetAxisY(),6);
                }
                Lantern(Id,F(44,0,385),3,15);
            }
            else
            {
                Stop(Id,F,V(-36,S0,Sunk),V(0,S1,One+96));
                Trim(Id,F,V(-36,S0,Sunk),V(0,S1,One+74),Stone);
                Plinth(Id,F,S0,S1);
                if(!K)Screen(Id,F,0,130,38,208);
                else for(const double S:{-104.,104.})Screen(Id,F,S,130,38,208);
            }
            Frieze(Id,F,S0,S1,316,24);
            Crest(Id,F,S0,S1,36,One+96);
        }
        Quoins(Street[3],V(1010,-940,0),1.,-1.,36,312);

        // Landings meet their stairs with a 5 mm lap. Much more and a round foot
        // would catch the edge of the slab before it left the slope.
        Terrace[0]=Panel(Part::Floor,{Arcade[0][0],Arcade[0][1],Souk[0],Street[0],Street[1]});
        Mass(Terrace[0],V(-420,-904,316),V(230,-450,One),Clay);
        Mass(Terrace[0],V(216,-904,One),V(230,-714,One+14),Cream);
        Terrace[1]=Panel(Part::Floor,{Arcade[0][1],Arcade[0][2],GateSide[0]});
        Mass(Terrace[1],V(230,-714,316),V(709.5,-450,One),Clay);
        Terrace[2]=Panel(Part::Floor,{GateSide[0],Souk[1],Street[3]});
        Mass(Terrace[2],V(709.5,-904,316),V(974,-506,One),Clay);
        Mass(Terrace[2],V(709.5,-506,316),V(1010,-450,One),Clay);
        Frieze(Terrace[2],FSide(V(1010,-478,0),0.),-28,28,316,24);
        Joists(Terrace[0],-380,225,5,-903,-507,316);
        Joists(Terrace[1],240,700,4,-713,-507,316);
        Joists(Terrace[2],715,970,2,-903,-507,316);
        Frieze(Terrace[0],FSide(V(-95,-450,0),Quarter),-325,325,316,24);
        Frieze(Terrace[1],FSide(V(415,-450,0),Quarter),-185,185,316,24);
        Lantern(Terrace[0],V(-259,-630,316),8,14);
        Lantern(Terrace[0],V(-17,-620,316),8,14);
        Lantern(Terrace[1],V(355,-610,316),8,14);
        Lantern(Terrace[2],V(842,-660,316),8,14);
        Rug(Terrace[0],V(-190,-582,One),118,58,Coral,Indigo);

        const int RailA=Panel(Part::Masonry,{Terrace[0]}),RailB=Panel(Part::Masonry,{Terrace[1]});
        Rail(RailA,V(-420,-458,One),V(230,-458,One));
        Rail(RailB,V(230,-458,One),V(600,-458,One));
        const int Guard=Panel(Part::Masonry,{Terrace[1]});
        Rail(Guard,V(230,-704,One),V(690,-704,One));

        Flight(V(230,-809,0),0.,true,false,0.);
        const int Upper=Flight(V(60,-809,One),UE_DOUBLE_PI,true,true,90.);
        Kit.RestOn(Upper,Terrace[0]);
        Kiosk();
    }

    // A small domed canopy marks the head of the stair for anyone in the court.
    void Kiosk()
    {
        const int Id=Panel(Part::Timber,{Terrace[2]},150);
        const V Heart(852,-796,0);
        for(const double X:{742.,962.})for(const double Y:{-894.,-698.})
        {
            Mass(Id,V(X-10.,Y-10.,One),V(X+10.,Y+10.,612),Stone);
            Trim(Id,V(X-13.,Y-13.,One-1.),V(X+13.,Y+13.,One+22),Indigo);
            Trim(Id,V(X-14.,Y-14.,586),V(X+14.,Y+14.,612.5),Cream);
        }
        Mass(Id,V(714,-920,612),V(990,-672,630),Cream);
        Stop(Id,Heart+V(-70,-70,630),Heart+V(70,70,706));
        // A drum of dark glaze that swells to a bead, one round of turquoise over it and a
        // turned finial: a foot rolled out over the crown, a waist, a bulb and a spike.
        Thrown(Id,Heart,{{630,112,Lit(Indigo,.62)},{634.4,113.2,Lit(Indigo,.9)},{640.4,112.8,Indigo},{644.6,110.2,Gleam(Indigo,.14)},{646.5,105,Lit(Indigo,.7)}},36);
        Domed(Id,Heart,{{645,105.5,Lit(Lagoon,.58)},{663,104,Lit(Lagoon,.84)},{672.6,101.7,Lit(Lagoon,.93)},{681,97.5,Lagoon},{690.2,91.9,Lagoon},{698,84.5,Lagoon},
            {712,67,Gleam(Lagoon,.1)},{723,46,Gleam(Lagoon,.16)},{730,24,Lit(Lagoon,.8)},{733,0,Lit(Lagoon,.6)}},36);
        Thrown(Id,Heart,{{728,15,Lit(Brass,.55)},{731,15.6,Brass},{733.8,13.2,Gleam(Brass)},{736,5.4,Lit(Brass,.6)},{739,6.4,Lit(Brass,.8)},{743,10.6,Brass},{747,12.4,Brass},
            {751.4,11.8,Brass},{755.4,9.2,Gleam(Brass,.3)},{759,5.6,Brass},{762.4,3.4,Lit(Brass,.7)},{784,0,Gleam(Brass,.3)}},14);
        for(int K=0;K<4;++K)
        {
            const double A=K*Quarter,Eave=K%2?124.:138.;
            Frieze(Id,FSide(Heart+Compass(A)*Eave,A),K%2?-137.:-123.,K%2?137.:123.,612,18);
        }
        Lantern(Id,V(906,-846,612),1,11);
    }

    // One tall room to the crown of the dome, with a gallery at the court end.
    void HallBase()
    {
        for(const int K:{0,1})
        {
            const double S=Way(K);
            HallWall[K]=Panel(Part::Masonry);
            Mass(HallWall[K],V(-1180,S*414.,Sunk),V(-780,S*450.,656),Stone);
            const FSide Out(V(-980,S*450.,0),S*Quarter),In(V(-962,S*414.,0),-S*Quarter);
            if(!K)Plinth(HallWall[K],Out,-200,200);
            Frieze(HallWall[K],Out,-200,200,616,24);
            Trim(HallWall[K],In,V(-1,-181,0),V(3,181,84),Indigo);
            Frieze(HallWall[K],In,-181,181,84,20);
            for(const double A:{-92.,92.})
            {
                Screen(HallWall[K],Out,A,434,38,520);
                Lancet(HallWall[K],In,A,46,148,430,5);
            }
            Quoins(HallWall[K],V(-1180,S*450.,0),-1.,S,36,610);

            HallBack[K]=Panel(Part::Masonry);
            Mass(HallBack[K],V(-1180,0,Sunk),V(-1144,S*414.,390),Stone);
            Mass(HallBack[K],V(-1180,S*130.,390),V(-1144,S*414.,656),Stone);
            const FSide West(V(-1180,S*207.,0),UE_DOUBLE_PI),Room(V(-1144,S*207.,0),0.);
            Plinth(HallBack[K],West,-207,207);
            Lancet(HallBack[K],West,-S*68.,64,70,474,5);
            Trim(HallBack[K],Room,V(-1,-207,0),V(3,207,84),Indigo);
            Frieze(HallBack[K],Room,-207,207,84,20);
        }
        // The postern gives onto the alley beside the wind tower.
        HallFlank[0]=Panel(Part::Masonry);
        Bay(HallFlank[0],FSide(V(-600,-450,0),-Quarter),{100,196,90,-180,180,Sunk,One,36},Rose,Cream,true);
        HallFlank[1]=Panel(Part::Masonry);
        Mass(HallFlank[1],V(-780,414,Sunk),V(-420,450,One),Stone);
        Lancet(HallFlank[1],FSide(V(-600,414,0),-Quarter),-40,54,58,214,3);
        for(int J=0;J<3;++J)
        {
            const int Id=HallFront[J]=Panel(Part::Masonry);
            const FSide F(V(-420,J==1?-292.:J==2?292.:0.,0),0.);
            if(J)Bay(Id,F,{94,200,84,-122,122,Sunk,One,36},Rose,Cream,true);
            else Bay(Id,F,{140,200,100,-170,170,Sunk,One,36},Indigo,Cream,true);
        }
        // Each half of the gallery lies between a column of its own and the
        // front arches. The column is part of it, so it needs nothing else.
        for(const int K:{0,1})
        {
            const double S=Way(K);
            Balcony[K]=Panel(Part::Floor);
            Mass(Balcony[K],V(-664,0,316),V(-456,S*414.,One),Cedar);
            Stop(Balcony[K],V(-662,S*160.,Sunk),V(-618,S*204.,316));
            Hewn(Balcony[K],V(-662,S*160.,Sunk),V(-618,S*204.,316),2.6,15,15,Stone,Stone);
            Hewn(Balcony[K],V(-667,S*155.,-10),V(-613,S*209.,20),3.,15,31,Lit(Umber,.8),Umber);
            Hewn(Balcony[K],V(-666,S*156.,262),V(-614,S*208.,272),3.,15,63,Lit(Indigo,.8),Indigo);
            Hewn(Balcony[K],V(-670,S*152.,298),V(-610,S*212.,316.5),3.,15,47,Lit(Cream,.84),Cream);
            Frieze(Balcony[K],FSide(V(-664,S*207.,0),UE_DOUBLE_PI),-207,207,316,24);
            const int Guard=Panel(Part::Masonry,{Balcony[K]});
            Rail(Guard,V(-656,0,One),V(-656,S*414.,One));
        }
    }

    // The cistern is solid, and the strongest panel here. It carries the wind
    // tower and one side of the bridge from the terrace to the gallery.
    void TowerBase()
    {
        Tower=Panel(Part::Masonry,{},480);
        Mass(Tower,V(-820,-1040,Sunk),V(-420,-660,656),Stone);
        const FSide South(V(-620,-1040,0),-Quarter),West(V(-820,-850,0),UE_DOUBLE_PI);
        Plinth(Tower,South,-200,200);
        Plinth(Tower,West,-190,190);
        Lancet(Tower,South,0,70,190,524,4);
        Lancet(Tower,West,0,70,76,524,5);
        Quoins(Tower,V(-820,-1040,0),-1.,-1.,36,650);
        Quoins(Tower,V(-820,-660,0),-1.,1.,36,650);
        Quoins(Tower,V(-420,-1040,0),1.,-1.,36,650);
        // Cool water from inside runs to a trough for the caravans.
        // The stream runs on to the ground, for the day somebody shoots the trough away.
        Thrown(Tower,South(0,0,128),{{0,27,Lit(Brass,.5)},{3,28,Brass},{6.4,25,Brass},{8,19.6,Gleam(Brass,.3)},{7,14.4,Lit(Brass,.7)},{4.6,11.6,Dusk},{4.6,0,Dusk}},16,1.,South.Turn*Outward());
        Spout(Tower,South,0,128,48,9,118);

        TowerFloor=Panel(Part::Floor,{Tower});
        Mass(TowerFloor,V(-832,-1052,656),V(-419.5,-648,Two),Clay);
        Frieze(TowerFloor,FSide(V(-626,-1052,0),-Quarter),-206,206,656,24);
        Frieze(TowerFloor,FSide(V(-832,-850,0),UE_DOUBLE_PI),-202,202,656,24);
        Frieze(TowerFloor,FSide(V(-626,-648,0),Quarter),-206,206,656,24);
        Star(TowerFloor,Flat(V(-620,-850,Two)),.8,0,0,150,Cream);
        Star(TowerFloor,Flat(V(-620,-850,Two)),1.4,0,0,128,Lagoon);

        const int Strip=Panel(Part::Floor,{Tower,HallFlank[0]});
        Mass(Strip,V(-660,-660,316),V(-420,-450,One),Clay);
        Frieze(Strip,FSide(V(-660,-555,0),UE_DOUBLE_PI),-105,105,316,24);
        Rail(Strip,V(-652,-660,One),V(-652,-450,One));

        const int Trough=Panel(Part::Masonry,{},180);
        Stop(Trough,V(-730,-1126,-10),V(-510,-1060,54));
        for(const double Y:{-1126.,-1070.})Trim(Trough,V(-730,Y,-10),V(-510,Y+10.,54),Stone);
        for(const double X:{-730.,-520.})Trim(Trough,V(X,-1117,-10),V(X+10.,-1069,54.6),Cream);
        Pond(Trough,-721,-519,-1117,-1069,48);
        Splash(Trough,South(54,0,48));
        const FSide Basin(V(-620,-1126,0),-Quarter);
        for(const double S:{-66.,0.,66.})Star(Trough,Basin,.8,S,24,17,S==0.?Lagoon:Indigo);
    }

    // The north range is a loggia below, open on both sides for loading, and a
    // walled loft above. The outer stair rises along the hall to its terrace.
    void NorthRange()
    {
        Stable[0]=Panel(Part::Masonry);
        Bay(Stable[0],FSide(V(-384,705,0),0.),{110,196,92,-199,199,Sunk,316,36},Rose,Cream,true);
        Stable[1]=Panel(Part::Masonry);
        Mass(Stable[1],V(974,506,Sunk),V(1010,904,316),Stone);
        const FSide East(V(1010,705,0),0.);
        Plinth(Stable[1],East,-199,199);
        for(const double S:{-92.,92.})Screen(Stable[1],East,S,130,38,208);
        for(int J=0;J<3;++J)
        {
            Open[J]=Panel(Part::Masonry);
            Bay(Open[J],FSide(V(-250.+340.*J,904,0),-Quarter),{120,196,92,-170,170,Sunk,316,36},Rose,Cream,true);
        }
        Open[3]=Panel(Part::Masonry);
        Mass(Open[3],V(600,904,Sunk),V(1010,940,316),Stone);
        const FSide Dunes(V(805,940,0),Quarter);
        Plinth(Open[3],Dunes,-205,205);
        for(const double S:{-100.,100.})Screen(Open[3],Dunes,S,130,38,208);
        Quoins(Open[3],V(1010,940,0),1.,1.,36,312);

        LoftFloor[0]=Panel(Part::Floor,{Arcade[1][0],Open[0],Stable[0]});
        LoftFloor[1]=Panel(Part::Floor,{Arcade[1][1],Arcade[1][2],Open[1],Open[2]});
        LoftFloor[2]=Panel(Part::Floor,{Arcade[1][2],Open[2],GateSide[1],Open[3],Stable[1]});
        static constexpr double Seams[]={-420.,-62.,474.,1010.};
        for(int J=0;J<3;++J)
        {
            const double X0=Seams[J],X1=Seams[J+1],Mid=(X0+X1)*.5,Half=(X1-X0)*.5;
            Mass(LoftFloor[J],V(X0,450,316),V(X1,940,One),J?Cedar:Clay);
            Joists(LoftFloor[J],X0+20.,X1-20.,J?4:3,507,903,316);
            Frieze(LoftFloor[J],FSide(V(Mid,940,0),Quarter),-Half,Half,316,24);
            // Past the court, the same edge is inside the gate chamber.
            const double End=FMath::Min(X1,600.);
            Frieze(LoftFloor[J],FSide(V((X0+End)*.5,450,0),-Quarter),(X0-End)*.5,(End-X0)*.5,316,24);
            Lantern(LoftFloor[J],V(Mid+(J?0.:51.),690,316),8,14);
        }
        Frieze(LoftFloor[2],East,-255,235,316,24);

        // An open terrace with a view of the court and the dunes. The rug over
        // its rail came off the loom next door. The rail stops 38 cm short of
        // the hall, too little to fall through, to leave the way in 178 wide.
        const int Rim=Panel(Part::Masonry,{LoftFloor[0]});
        Parapet(Rim,FSide(V(-250,914,0),-Quarter),-170,170,26,One);
        Parapet(Rim,FSide(V(-394,779,0),0.),-135,135,26,One);
        Rail(Rim,V(-382,458,One),V(-80,458,One));
        const FSide Yard(V(-250,447,One),-Quarter);
        if(Ornate)
        {
            // One cloth from hem to hem, with two stripes that run all the way over. Its rows
            // lie side by side along the rail. Its columns run from the terrace to the court,
            // each with its place, its height, its light and how loose it hangs there. The
            // stars need it flat.
            static constexpr double Across[]={-50.,-46.,-46.,-36.,-36.,-12.,12.,36.,36.,46.,46.,50.};
            static constexpr double Fall[][4]={{470.9,68.,.7,1.},{470.3,90.4,.9,0.},{468.3,93.2,1.,0.},{458.,93.6,1.,0.},{447.8,93.3,1.,0.},
                {446.1,90.6,1.,0.},{446.2,60.,.97,0.},{446.2,20.,.92,0.},{445.7,12.,.86,.5},{444.8,6.,.78,1.}};
            Weave(Kit.Art(Rim),11,9,[&](int J,int K)
                {
                    const auto& At=Fall[K];
                    return V(-250.+Across[J],At[0]+.8*At[3]*sin(.11*Across[J]+K),One+At[1]);
                },
                [&](int J,int K){return Lit(J==2 || J==3 || J==8 || J==9?Saffron:Coral,Fall[K][2]);},V(0,-1,1));
        }
        Star(Rim,Yard,1.3,0,48,27,Linen);
        Star(Rim,Yard,1.9,0,48,15,Indigo);

        const int Outside=Flight(V(-1144,545,0),0.,true,false,0.);
        const int Landing=Panel(Part::Floor,{Outside,Stable[0],HallFlank[1]});
        Mass(Landing,V(-664.5,450,316),V(-420,644,One),Clay);
        Frieze(Landing,FSide(V(-542,644,0),Quarter),-122,122,316,24);
        Rail(Landing,V(-664,636,One),V(-420,636,One));
    }

    // The portal, the chamber over the passage and its roof.
    void GateHouse()
    {
        for(const int K:{0,1})
        {
            View[K]=Panel(Part::Masonry,{Chamber[K]});
            Bay(View[K],FSide(V(636,Way(K)*225.,0),0.),{95,540,80,-225,225,One,656,36,440},Indigo,Cream);
        }
        // Two doors close the upper loop, from the terrace to the loft.
        Bridge[0]=Panel(Part::Masonry,{Terrace[1],Terrace[2]});
        Bridge[1]=Panel(Part::Masonry,{LoftFloor[2]});
        for(const int K:{0,1})
            Bay(Bridge[K],FSide(V(852,K?450.:-506.,0),-Quarter),{100,540,80,-252,158,One,656,56},Indigo,Cream);
        int Upper[2]={};
        for(const int K:{0,1})
        {
            const double S=Way(K);
            const int Id=Upper[K]=Panel(Part::Masonry,{Front[K],Chamber[K]});
            Bay(Id,FSide(V(1010,S*386.,0),0.),{42,530,42,K?-236.:-64.,K?64.:236.,One,656,36,450,0,18},Indigo,Cream);
            Stop(Id,V(1010,S*150.,316),V(1090,S*330.,520));
            Hewn(Id,V(1010,S*150.,316),V(1090,S*330.,520),2.2,3,63,Stone,Stone);
            const FSide Porch(V(1090,S*240.,0),0.);
            Frieze(Id,Porch,-90,90,316,24);
            Plate(Id,Porch,.8,-66,66,356,502,Indigo);
            Star(Id,Porch,1.5,0,429,60,Cream);
            Star(Id,Porch,2.2,0,429,40,Lagoon);
            for(const int J:{0,1,2})
                Hewn(Id,V(1012,S*148.5,372.+56.*J),V(1091.5,S*163.,400.+56.*J),2.4,K?1:2,63,Lit(Rose,.92),Rose);
        }
        const int Brow=Panel(Part::Masonry,{Chamber[0],Chamber[1]});
        Bay(Brow,FSide(V(1010,0,0),0.),{62,530,62,-150,150,One,656,36,440},Rose,Cream);

        // The great arch leans on both jambs and shades the gate below it.
        const int Portal=Panel(Part::Masonry,{Upper[0],Upper[1]},340);
        const FSide Face(V(1090,0,0),0.),Rear(V(1010,0,0),UE_DOUBLE_PI);
        Bay(Portal,Face,{150,520,150,-330,330,520,900,80,-1000,0,28,true},Rose,Cream);
        // A round moulding frames the inlay, whose edges go in under it and under the ring. The
        // upper length ends on the crowns of the other two.
        Spandrel(Portal,Face,.9,172,520,172,-298,298,854,Indigo);
        Lath(Portal,Face,-299.6,299.6,852,864,4.,false,false,Lagoon);
        for(const double S:{-1.,1.})
        {
            Lath(Portal,Face,302.*S-6.,302.*S+6.,520,864,4.,true,true,Lagoon);
            Star(Portal,Face,1.6,S*232.,782,52,Cream);
            Star(Portal,Face,2.4,S*232.,782,34,Coral);
            Star(Portal,Face,3.2,S*232.,782,17,Brass);
            Gem(Portal,Face,1.6,S*238.,630,30,58,Lagoon);
            Gem(Portal,Face,2.4,S*238.,630,17,34,Cream);
        }
        Frieze(Portal,Face,-330,330,870,26);
        Frieze(Portal,Rear,-330,330,870,26);
        Star(Portal,Rear,.8,0,776,74,Indigo);
        Star(Portal,Rear,1.6,0,776,46,Cream);
        // Seven teeth with slots 14 cm wide, and a brass star for the skyline.
        Stop(Portal,V(1018,-322,900),V(1082,322,948));
        for(int K=-3;K<=3;++K)
        {
            Trim(Portal,V(1018,K*92.-39.,900),V(1082,K*92.+39.,928),Stone);
            Trim(Portal,V(1018,K*92.-23.,928),V(1082,K*92.+23.,950),Indigo);
        }
        Stop(Portal,V(1046,-34,948),V(1054,34,1044));
        Pole(Portal,V(1050,0,946),V(1050,0,974),7,Brass,6);
        Emblem(Portal,V(1050,0,1002),48);
        for(const double A:{0.,UE_DOUBLE_PI})Star(Portal,FSide(V(1050,0,0),A),4.,0,1002,27,Coral);

        const int Roof=Panel(Part::Roof,{View[0],View[1],Bridge[0],Bridge[1],Upper[0],Upper[1],Brow});
        Mass(Roof,V(600,-506,656),V(1010,470,Two),Clay);
        Joists(Roof,650,960,3,-449,449,656);
        Frieze(Roof,FSide(V(600,-28,0),UE_DOUBLE_PI),-478,478,656,24);
        Frieze(Roof,FSide(V(805,-506,0),-Quarter),-205,205,656,24);
        for(const double S:{-1.,1.})
        {
            Frieze(Roof,FSide(V(1010,S*390.,0),0.),-60,60,656,24);
            Lantern(Roof,V(753,S*190.,656),14,15);
        }
        Star(Roof,Flat(V(805,-20,Two)),.8,0,0,160,Cream);
        Star(Roof,Flat(V(805,-20,Two)),1.4,0,0,138,Indigo);
        Star(Roof,Flat(V(805,-20,Two)),2.,0,0,72,Cream);
        const int Rim=Panel(Part::Masonry,{Roof});
        Parapet(Rim,FSide(V(626,-23,0),0.),-483,483,26,Two);
        Parapet(Rim,FSide(V(818,-506,0),-Quarter),-192,192,26,Two);
        Parapet(Rim,FSide(V(1010,-405,0),0.),-75,75,26,Two);
        Parapet(Rim,FSide(V(1010,395,0),0.),-65,65,26,Two);

        const int Table=Panel(Part::Prop,{Chamber[0]});
        Stop(Table,V(650,-330,One),V(730,-200,One+44));
        Tabletop(Table,V(647,-333,One+37),V(733,-197,One+44),13,Cedar);
        Planed(Table,V(657,-322,One),V(723,-208,One+37),2,6,Lit(Wood,.72),Wood,false);
        Jar(Table,V(690,-250,One+44),27,12,Brass,Lagoon);
        // Two cups, still full.
        for(const double Y:{-300.,-218.})
            Spun(Table,V(692,Y,One+44),{{0,3.6,Lit(Cream,.5)},{.9,4.2,Lit(Cream,.7)},{4.2,6.6,Cream},{8,7,Gleam(Rose,.3)},{7.6,6.2,Cream},{5.8,5.8,Lit(Cream,.7)},
                {5.8,5.8,Lit(Umber,.6)},{5.8,0,Lit(Umber,.4)}},12);
        Rug(Table,V(694,-265,One),56,104,Saffron,Coral);
    }

    // The wall that closes an end of the vault, above the springing line.
    void Lunette(int Id,const FSide& F)
    {
        Stop(Id,F,V(-36,-190,620),V(0,190,702));
        Stop(Id,F,V(-36,-110,702),V(0,110,780));
        const FSide Back=F.Behind(36);
        for(int K=0;K<2*VaultStripes;++K)
        {
            // It bends where the vault bends, or light would show between them.
            const double T0=Joint(K),T1=Joint(K+1);
            const FVector2D A=Arc(T0,222,620,187),B=Arc(T1,222,620,187);
            Leaf(Id,F(0,A.X,619),F(0,B.X,619),F(0,B.X,B.Y),F(0,A.X,A.Y),Stone);
            Leaf(Id,Back(0,-B.X,619),Back(0,-A.X,619),Back(0,-A.X,A.Y),Back(0,-B.X,B.Y),Stone);
            // The curved top, seen once the vault over it has gone.
            const V Out0=Square(F,T0,222,187),Out1=Square(F,T1,222,187);
            Cell(Id,{F(0,A.X,A.Y),Out0,Stone},{F(0,B.X,B.Y),Out1,Stone},{F(-36,B.X,B.Y),Out1,Stone},{F(-36,A.X,A.Y),Out0,Stone});
        }
    }
    // The vault has ten stripes of glaze, and each of them bends once more on its way. The
    // bend is a third up from its lower edge, so that the mason still lays whole courses
    // of the same tile. The two sides mirror each other.
    static constexpr int VaultStripes=10;
    static double Joint(int K){return (K/2+(K%2==0?0.:K<VaultStripes?.34:.66))/VaultStripes;}
    void Loft()
    {
        constexpr double Spine=695.;
        const FSide Door(V(-44,Spine,0),0.),East(V(1010,Spine,0),0.);
        const int Near=Panel(Part::Masonry,{LoftFloor[0],LoftFloor[1]});
        Bay(Near,Door,{100,530,66,-245,245,One,620,36,-1000,0,18},Indigo,Cream);
        Lunette(Near,Door);
        const FSide Terraced=Door.Behind(36);
        Star(Near,Terraced,.8,0,702,58,Indigo);
        Star(Near,Terraced,1.6,0,702,36,Lagoon);

        int Shady[2]={};
        for(const int J:{0,1})
        {
            LoftCourt[J]=Panel(Part::Masonry,{LoftFloor[1]});
            if(J)Kit.RestOn(LoftCourt[J],LoftFloor[2]);
            Bay(LoftCourt[J],FSide(V(117.+322.*J,450,0),-Quarter),{90,530,60,-161,161,One,620,56,440,0,20},Indigo,Cream);
            Shady[J]=Panel(Part::Masonry,{LoftFloor[1+J]});
            Bay(Shady[J],FSide(V(219.5+527.*J,904,0),-Quarter),{70,530,56,-263.5,263.5,One,620,36,440,0,20},Indigo,Cream);
        }
        const int Far=Panel(Part::Masonry,{LoftFloor[2]});
        Mass(Far,V(974,506,One),V(1010,904,620),Stone);
        Lunette(Far,East);
        for(const double S:{-98.,98.})Screen(Far,East,S,424,40,520);
        Star(Far,East,.8,0,700,72,Indigo);
        Star(Far,East,1.6,0,700,56,Pane);
        Star(Far,East,2.4,0,700,28,Coral);
        const FSide Hanging(V(974,730,0),UE_DOUBLE_PI);
        if(Ornate)
        {
            // It hangs by a sleeve, lies flat where the stars are sewn on, and loosens toward
            // its sides and its foot. Each row has its height, how far it stands off the wall
            // and its light. One that is given twice begins or ends a stripe.
            const Tone Wool=Blend(Linen,Violet,1.);
            static constexpr double Rows[][3]={{561.,.3,.7},{559.4,2.1,1.04},{554.4,2.4,1.},{550.,1.1,.82},{550.,1.1,.92},{540.,1.,1.},{540.,1.,.94},
                {474.,1.,1.},{422.,1.1,.98},{408.,1.4,.94},{408.,1.4,.98},{398.,1.9,1.},{398.,1.9,.9},{388.,2.6,.92}};
            static constexpr double Folds[][2]={{-74.,.3},{-66.,1.9},{-56.,.1},{0.,-.3},{56.,.1},{66.,1.9},{74.,.3}};
            Weave(Kit.Art(Far),13,6,[&](int J,int K)
                {
                    const double Loose=FMath::Clamp((550.-Rows[J][0])/162.,0.,1.);
                    return Hanging(Rows[J][1]+Folds[K][1]*Loose,Folds[K][0],Rows[J][0]);
                },
                [&](int J,int){return Lit(J==4 || J==5 || J==10 || J==11?Saffron:Wool,Rows[J][2]);},Hanging.Turn.GetAxisX());
        }
        Star(Far,Hanging,1.6,0,474,52,Linen);
        Star(Far,Hanging,2.4,0,474,30,Coral);

        // Three lengths of barrel vault on five slabs each. A slab's top is 6 cm
        // out from its chord, half way to the curve you see.
        static constexpr double Ribs[]={-92.,283.,646.,1022.};
        for(int J=0;J<3;++J)
        {
            const int Id=Panel(Part::Roof);
            if(!J)for(const int Base:{Near,LoftCourt[0],Shady[0]})Kit.RestOn(Id,Base);
            if(J==1)for(const int Base:{LoftCourt[1],Shady[0],Shady[1],Bridge[1]})Kit.RestOn(Id,Base);
            if(J==2)for(const int Base:{Shady[1],Far,Bridge[1]})Kit.RestOn(Id,Base);
            const double X0=Ribs[J],X1=Ribs[J+1];
            for(int K=0;K<5;++K)
            {
                const FVector2D A=Sweep(K,5,245,620,210),B=Sweep(K+1,5,245,620,210),Chord=B-A,Mid=(A+B)*.5;
                const FQuat Lean(V::ForwardVector,FMath::Atan2(Chord.Y,Chord.X));
                Kit.Block(Id,V((X0+X1)*.5,Spine+Mid.X,Mid.Y)-Lean.GetAxisZ()*6.,V((X1-X0)*.5,Chord.Size()*.5,12),Lean);
            }
            if(!Ornate)continue;
            auto On=[&](double X,double T,double In)
            {
                const FVector2D P=Arc(T,245.-In,620,210.-In);
                return V(X,Spine+P.X,P.Y);
            };
            auto Up=[](double T)
            {
                const FVector2D N=Square(T,245,210);
                return V(0,N.X,N.Y);
            };
            // One stretch of the round between two depths, closed on both sides.
            auto Rib=[&](double A,double B,double T0,double T1,double In,double Out,Tone Low,Tone High)
            {
                Cell(Id,{On(A,T0,Out),Up(T0),Low},{On(B,T0,Out),Up(T0),Low},{On(B,T1,Out),Up(T1),High},{On(A,T1,Out),Up(T1),High});
                Leaf(Id,On(A,T1,In),On(A,T0,In),On(A,T0,Out),On(A,T1,Out),Low);
                Leaf(Id,On(B,T0,In),On(B,T1,In),On(B,T1,Out),On(B,T0,Out),Low);
            };
            // Every stripe comes out of the kiln a little different. Neighbours run into each
            // other at the seam, and the whole round pales toward its crown.
            TArray<Tone,TInlineAllocator<VaultStripes>> Glaze;
            for(int K=0;K<VaultStripes;++K)Glaze.Add(Fired(K%2?Violet:Indigo));
            auto Coat=[&](int Stripe,int K)
            {
                const int Next=K%2?Stripe:K/2>Stripe?Stripe+1:Stripe-1;
                return Lit(Blend(Glaze[Stripe],Glaze[FMath::Clamp(Next,0,VaultStripes-1)],.3),.72+.36*sin(UE_DOUBLE_PI*Joint(K)));
            };
            for(int K=0;K<2*VaultStripes;++K)
            {
                const int Stripe=K/2;
                const double T0=Joint(K),T1=Joint(K+1);
                const Tone Lime=Stripe%2?Cream:Stone;
                Rib(X0,X1,T0,T1,24,0,Coat(Stripe,K),Coat(Stripe,K+1));
                // Within, the light comes from the lamps and thins out toward the crown.
                const Tone Low=Lit(Lime,1.-.16*sin(UE_DOUBLE_PI*T0)),High=Lit(Lime,1.-.16*sin(UE_DOUBLE_PI*T1));
                Cell(Id,{On(X0,T0,24),-Up(T0),Low},{On(X0,T1,24),-Up(T1),High},{On(X1,T1,24),-Up(T1),High},{On(X1,T0,24),-Up(T0),Low});
                Rib(X0,X0+28.,T0,T1,0,-6,Cream,Cream);
                if(J==2)Rib(X1-28.,X1,T0,T1,0,-6,Cream,Cream);
            }
            // The two feet of the vault, bare once a wall has gone.
            Leaf(Id,On(X0,0,24),On(X1,0,24),On(X1,0,0),On(X0,0,0),Stone);
            Leaf(Id,On(X0,1,0),On(X1,1,0),On(X1,1,24),On(X0,1,24),Stone);
            // A roll of turquoise along the ridge, closed at both ends.
            const Tone Shade=Lit(Lagoon,.7);
            TArray<FGirth,TInlineAllocator<16>> Ridge;
            Ridge.Add({V(X0+.5,Spine,830),0.,0.,Shade});
            Ridge.Add({V(X0+.5,Spine,830),9.4,9.4,Shade});
            Ridge.Add({V(X0+3.,Spine,830),11.,11.,Lagoon});
            Ridge.Add({V(X1-3.,Spine,830),11.,11.,Lagoon});
            Ridge.Add({V(X1-.5,Spine,830),9.4,9.4,Shade});
            Ridge.Add({V(X1-.5,Spine,830),0.,0.,Shade});
            Grown(Kit.Art(Id),Ridge,V(0,1,0),10);
            Lantern(Id,V((X0+X1)*.5,Spine,807),150,17);
        }

        const int Loom=Panel(Part::Prop,{LoftFloor[1]},110);
        Stop(Loom,V(322,846,One),V(466,884,One+158));
        for(const double X:{322.,454.})Planed(Loom,V(X,848,One),V(X+12.,882,One+158),2,2.4,Cedar,Cedar,true);
        Planed(Loom,V(318,850,One+146),V(470,880,One+159),0,3.6,Wood,Wood,true);
        Planed(Loom,V(333,850,One+12),V(455,880,One+28),0,4.4,Wood,Wood,true);
        if(Ornate)
        {
            // The warp is drawn thread by thread.
            Weave(Kit.Art(Loom),1,36,[&](int J,int K){return V(337.+114.*K/36.,K%2?865.4:863.4,One+(J?147.:27.));},
                [&](int J,int K){return Lit(Linen,(K%2?.56:1.)*(J?.86:1.));},V(0,-1,0));
            // What is finished winds round the lower beam. The cloth narrows a little as it
            // grows, and its last row is still uneven.
            static constexpr double Rows[][3]={{853.4,11.,.5},{849.4,14.4,.7},{848.4,20.,.9},{849.6,25.4,1.02},{853.2,28.9,1.06},{857.4,30.4,.9},{859.8,33.,.86},
                {860.,37.,.96},{860.,87.5,1.},{860.8,94.6,1.05},{863.8,97.4,1.04},{868.2,95.2,.8},{870.,88.,.66}};
            Weave(Kit.Art(Loom),12,7,[&](int J,int K)
                {
                    const double S=2.*K/7.-1.,Up=Rows[J][1],Ragged=J>8 && J<12?1.3*sin(5.1*S+1.)+.8*sin(9.*S):0.;
                    return V(394.+53.*S*(1.-.0005*FMath::Max(0.,Up-30.)),Rows[J][0],One+Up+Ragged);
                },
                [&](int J,int){return Lit(Coral,Rows[J][2]);},V(0,-1,0));
        }
        const FSide Weave(V(394,860,One+61),-Quarter);
        Star(Loom,Weave,.8,0,0,27,Linen);
        Star(Loom,Weave,1.6,0,0,15,Indigo);
    }

    void HallTop()
    {
        for(const int K:{0,1})
        {
            // The doors at the head of the outer stair and over the postern are met face to face.
            HallUpper[K]=Panel(Part::Masonry,{HallFlank[K]});
            Bay(HallUpper[K],FSide(V(-558,K?414.:-450.,0),-Quarter),{90,540,80,-222,138,One,656,36},Indigo,Cream);
        }
        const FSide Yard(V(-420,0,0),0.);
        const int Loggia=Panel(Part::Masonry,{HallFront[0],HallFront[1],HallFront[2]});
        for(const double Y:{-276.,0.,276.})
            Bay(Loggia,Yard.Slide(Y),{100,540,84,-138,138,One,656,36,440},Indigo,Cream);
        Frieze(Loggia,Yard,-414,414,One+6,24);

        // A window of coloured glass throws a star down the length of the hall.
        const int Glass=Panel(Part::Glass,{HallBack[0],HallBack[1]});
        Stop(Glass,V(-1172,-130,390),V(-1152,130,656));
        for(const FSide& Face:{FSide(V(-1152,0,0),0.),FSide(V(-1172,0,0),UE_DOUBLE_PI)})
        {
            const Tone Night(0x4a4bd0,.2f,.05f,.55f),Ember(0xff7a3c,.2f,.05f,.75f),Sea(0x35c9c4,.2f,.05f,.6f);
            // The pane is brightest behind the star, and night gathers in its corners.
            if(Ornate)Weave(Kit.Art(Glass),4,4,[&](int J,int I){return Face(0,65.*I-130.,66.5*J+390.);},
                [&](int J,int I){return Lit(Night,1.25-.09*((I-2)*(I-2)+(J-2)*(J-2)));},Face.Turn.GetAxisX());
            Star(Glass,Face,.8,0,523,122,Pane);
            Star(Glass,Face,1.6,0,523,92,Ember);
            Star(Glass,Face,2.4,0,523,60,Sea);
            Star(Glass,Face,3.2,0,523,30,Pane);
            for(const double S:{-1.,1.})
            {
                Plate(Glass,Face,4.,S*61.-2.5,S*61.+2.5,390,656,Wood);
                Plate(Glass,Face,4.,-130,130,520.+S*61.,525.+S*61.,Wood);
                Trim(Glass,Face,V(-1,S*120.,390),V(9,S*131.,656),Cream);
                Trim(Glass,Face,V(-1,-130,S>0.?645.:390.),V(9,130,S>0.?656.:401.),Cream);
            }
        }

        // The roof is a square with an eight-sided opening. Slanted blocks take
        // the corners, and the drum stands on all eight edges.
        const V Hub(-800,0,0);
        for(const int K:{0,1})
        {
            const double S=Way(K);
            const int Id=HallRoof[K]=Panel(Part::Roof,{HallWall[K],HallBack[K],HallUpper[K],Loggia});
            Mass(Id,V(-1180,S*280.,656),V(-420,S*450.,Two),Clay);
            Mass(Id,V(-1180,0,656),V(-1080,S*280.,Two),Clay);
            Mass(Id,V(-520,0,656),V(-420,S*280.,Two),Clay);
            for(const double T:{-1.,1.})
            {
                const double A=FMath::Atan2(S,T);
                Kit.Block(Id,Hub+Compass(A)*338.+Lift(668),V(58,116,12),FQuat(V::UpVector,A));
                const V P0=Hub+V(T*280.,S*116.,0),P1=Hub+V(T*280.,S*280.,0),P2=Hub+V(T*116.,S*280.,0);
                // From comes first by angle about the hub.
                const V From=T*S>0.?P0:P2,To=T*S>0.?P2:P0;
                Facet(Id,From+Lift(Two),P1+Lift(Two),To+Lift(Two),Clay);
                Facet(Id,To+Lift(656),P1+Lift(656),From+Lift(656),Clay);
                Leaf(Id,To+Lift(656),From+Lift(656),From+Lift(Two),To+Lift(Two),Cream);
            }
            // The court side has only a kerb. The ledge past the drum is 64 cm
            // wide, enough to edge along but not to share with a parapet.
            Mass(Id,V(-432,0,Two),V(-420,S*424.,Two+14),Cream);
            Frieze(Id,FSide(V(-420,S*225.,0),0.),-225,225,656,24);
            Frieze(Id,FSide(V(-1180,S*225.,0),UE_DOUBLE_PI),-225,225,656,24);
            Frieze(Id,FSide(V(-800,S*450.,0),S*Quarter),-380,380,656,24);

            const int Rim=Panel(Part::Masonry,{Id});
            if(K)Parapet(Rim,FSide(V(-800,424,0),-Quarter),-380,380,26,Two);
            else
            {
                // The gap faces the open side of the wind tower.
                Parapet(Rim,FSide(V(-950,-450,0),-Quarter),-230,230,26,Two);
                Parapet(Rim,FSide(V(-470,-450,0),-Quarter),-50,50,26,Two);
            }
        }
        Dome(Hub);
    }

    void Dome(V Hub)
    {
        const int Drum=Panel(Part::Masonry,{HallRoof[0],HallRoof[1]},360);
        for(int K=0;K<8;++K)
        {
            const FSide F(Hub+Compass(K*Eighth)*316.,K*Eighth);
            Stop(Drum,F,V(-36,-130.9,Two),V(0,130.9,850));
            Trim(Drum,F,V(-36,-130.9,Two),V(0,130.9,850),Stone);
            Frieze(Drum,F,-130,130,820,22);
            if(K%2)
            {
                Star(Drum,F,.8,0,752,52,Indigo);
                Star(Drum,F,1.6,0,752,33,Lagoon);
            }
            else Screen(Drum,F,0,714,42,764);
        }
        // The cornice swells out from under the frieze and rolls over at its lip. Whoever
        // walks the ledge has it at eye level.
        Thrown(Drum,Hub,{{845,308,Lit(Cream,.6)},{846.5,336,Lit(Cream,.74)},{851.5,352,Lit(Cream,.86)},{859.4,370.4,Lit(Cream,.97)},{861.8,373.8,Cream},
            {863.8,373.2,Cream},{864.7,369.4,Cream},{863.4,340,Lit(Cream,.8)}},64);

        // Outer and inner skin by radius and height, and three flat plates per
        // eighth that follow them. A quarter that is shot away shows its cut
        // edge and the stars inside. A course of the shell runs from one even line
        // to the next and all but the last bend once more on their way, so that no
        // bend is sharp against the sky. They do so a whole number of tiles up, and
        // no cell gets narrower than the mason needs to lay the same tile as ever.
        static constexpr double Shell[][2]={{352,850},{363.9,882},{368,905},{367,925.1},{362,965},{354.7,987.5},{334,1030},{319.6,1051.3},
            {286,1090},{270.9,1104.2},{222,1142},{185.7,1163.3},{148,1182},{111.3,1196.8},{74,1210},{26,1226}};
        static constexpr double Lining[][2]={{326,850},{342,905},{336,965},{308,1026},{262,1080},{202,1126},{134,1160},{66,1184},{22,1196}};
        static constexpr double Plates[][4]={{352,850,362,965},{362,965,286,1090},{286,1090,90,1204}};
        constexpr int Courses=UE_ARRAY_COUNT(Lining)-1,Crown=UE_ARRAY_COUNT(Shell)-1;
        static_assert(Crown==2*Courses-1);
        // How a line runs through one of its joints, as a step out and a step up. Its two
        // ends go on turning as the joints next to them do.
        auto Slope=[](const double (*Line)[2],int Last,int At)
        {
            auto Step=[&](int K){return FVector2D(Line[K+1][0]-Line[K][0],Line[K+1][1]-Line[K][1]);};
            const int Joint=FMath::Clamp(At,1,Last-1);
            const FVector2D Way=Through(Step(Joint-1),Step(Joint));
            return At==Joint?Way:(Step(At>0?Last-1:0).GetSafeNormal()*2.-Way).GetSafeNormal();
        };
        int Quarters[4]={};
        for(int Q=0;Q<4;++Q)
        {
            const int Id=Quarters[Q]=Panel(Part::Roof,{Drum});
            for(const auto& B:Plates)for(const int M:{0,1})
            {
                const double A=(Q*2.+M+.5)*Eighth,In=B[2]-B[0],Up=B[3]-B[1],Mid=(B[0]+B[2])*.5;
                const FQuat Lean=FQuat(V::UpVector,A)*FQuat(V::RightVector,FMath::Atan2(In,Up));
                Kit.Block(Id,Hub+Compass(A)*(Mid*.96)+Lift((B[1]+B[3])*.5)-Lean.GetAxisX()*12.,
                    V(12,Mid*.4,FMath::Sqrt(In*In+Up*Up)*.5),Lean);
            }
            if(!Ornate)continue;
            const double From=Q*Quarter,To=From+Quarter;
            auto On=[&](const double (&P)[2],double A,double Swell=1.){return Hub+Compass(A)*(P[0]*Swell)+Lift(P[1]);};
            const Tone Night(0x34307e,.6f,0.f,.12f);
            // The kiln gives a quarter eight courses of eight glazes, two to a flute. They all
            // come first, so that every corner can take some of the course that it borders on.
            TArray<Tone,TInlineAllocator<64>> Glaze;
            for(int K=0;K<8;++K)for(int I=0;I<8;++I)Glaze.Add(K==1?Fired(Lagoon):Fired(I/2%2?Violet:Indigo));
            // Sixteen soft flutes. Folds stand 3% proud of the valleys, and each is three cells
            // wide. K is the course and Line one of the lines of the shell on it. The turquoise
            // band keeps to itself, and so does the shade at the bottom of a valley.
            // Light turns evenly from one side of a flute to the other, as on a lobe that is
            // round right through, and it breaks only in the valley where two of them meet.
            auto Outer=[&](int K,int Line,int Flute,int Third)
            {
                static constexpr double Leans[]={-.331,-.111,.111,.331};
                const bool Fold=Third%3>0;
                const double A=From+(Flute+Third/3.)*Quarter*.25,Lean=Leans[Third];
                const FVector2D D=Slope(Shell,Crown,Line);
                auto Own=[&](int Course){return Blend(Glaze[8*Course+2*Flute],Glaze[8*Course+2*Flute+1],Third/3.);};
                // The paint where the course begins and where it ends. A bend on the way takes its share of both.
                auto Coat=[&](int Row)
                {
                    const int Next=Row>K?K+1:K-1;
                    const Tone Mixed=K==1 || Next==1 || Next<0 || Next>=Courses?Own(K):Blend(Own(K),Own(Next),.5);
                    return Lit(Mixed,(Fold?1.04:.74)*(.84+.025*Row));
                };
                const double Foot=Shell[2*K][1],Head=Shell[FMath::Min(2*K+2,Crown)][1];
                return FSpot{On(Shell[Line],A,Fold?1.03:1.),Compass(A+Lean)*D.Y-Lift(D.X),Blend(Coat(K),Coat(K+1),(Shell[Line][1]-Foot)/(Head-Foot))};
            };
            // Within, the sky is lighter over the horizon and deepest at the crown.
            auto Within=[&](int Row,int Col)
            {
                const double A=From+Col*Quarter*.25;
                const FVector2D D=Slope(Lining,Courses,Row);
                return FSpot{On(Lining[Row],A),Lift(D.X)-Compass(A)*D.Y,Lit(Blend(Night,Violet,.5-.07*Row),1.08-.05*Row)};
            };
            for(int Line=0;Line<Crown;++Line)for(int Flute=0;Flute<4;++Flute)for(int Third=0;Third<3;++Third)
            {
                const int K=Line/2;
                Cell(Id,Outer(K,Line,Flute,Third),Outer(K,Line,Flute,Third+1),Outer(K,Line+1,Flute,Third+1),Outer(K,Line+1,Flute,Third));
            }
            for(int K=0;K<Courses;++K)
            {
                const int Low=2*K,High=FMath::Min(Low+2,Crown);
                for(int I=0;I<4;++I)Cell(Id,Within(K,I+1),Within(K,I),Within(K+1,I),Within(K+1,I+1));
                Leaf(Id,On(Lining[K],From),On(Shell[Low],From),On(Shell[High],From),On(Lining[K+1],From),Rose);
                Leaf(Id,On(Shell[Low],To),On(Lining[K],To),On(Lining[K+1],To),On(Shell[High],To),Rose);
                if(High<Low+2)continue;
                // The cut follows the bend, or light would show under the glaze.
                Facet(Id,On(Shell[Low],From),On(Shell[Low+1],From),On(Shell[High],From),Rose);
                Facet(Id,On(Shell[High],To),On(Shell[Low+1],To),On(Shell[Low],To),Rose);
            }
            auto& Mesh=Kit.Art(Id);
            for(const int M:{0,1})
            {
                // Brass lies in every other valley as a true half round. It thins a little as it
                // climbs, and at the crown it runs out under the rim of the finial.
                const double A=From+M*Eighth;
                const V Flank=Compass(A+Quarter);
                auto Half=[&](int Line,int Col)
                {
                    const FVector2D D=Slope(Shell,Crown,Line);
                    const double Turn=(Col*.25-.5)*UE_DOUBLE_PI,High=Line<Crown?6.8-.17*Line:1.;
                    const V Up=Compass(A)*D.Y-Lift(D.X);
                    return FSpot{On(Shell[Line],A)+Flank*(7.*sin(Turn))+Up*(High*cos(Turn)),(Flank*(High*sin(Turn))+Up*(7.*cos(Turn))).GetSafeNormal(),
                        Lit(Brass,1.04-.095*FMath::Square(Col-2))};
                };
                const int First=Mesh.P.Num();
                Weave(Mesh,Crown,4,[&](int Line,int Col){return Half(Line,Col).At;},[&](int Line,int Col){return Half(Line,Col).Paint;},Compass(A)+Lift(1.));
                // It takes the light of the half round itself. Its cells are of uneven length, and
                // would light it in bars.
                for(int Line=0;Line<=Crown;++Line)for(int Col=0;Col<5;++Col)Mesh.N[First+5*Line+Col]=Kit.Heading.RotateVector(Half(Line,Col).Out);
            }
            // Lamps for stars. The lining is flat between its ribs, so a star is placed on the
            // plate that it hangs in front of and not on the true circle, which lies behind it.
            auto Plated=[&](int Row,double A)
            {
                const double S=(A-From)/(Quarter*.25);
                const int I=FMath::Min(int(S),3);
                return FMath::Lerp(On(Lining[Row],From+I*Quarter*.25),On(Lining[Row],From+(I+1)*Quarter*.25),S-I);
            };
            const Tone Spark=Gleam(Pane,.6);
            for(int J=0;J<9;++J)
            {
                const int K=1+J/3*2;
                const double A=(Q+(J%3+.3+.2*(J/3))/3.)*Quarter;
                const V Low=Plated(K,A),High=Plated(K+1,A),Rise=(High-Low).GetSafeNormal(),Wide=Compass(A+Quarter);
                const V Facing=(Rise^Wide).GetSafeNormal(),Mid=(Low+High)*.5+Facing*3.;
                const int First=Mesh.P.Num();
                Mesh.Vertex(Kit.At(Mid),Kit.Heading.RotateVector(Facing),Spark);
                for(int I=0;I<8;++I)
                {
                    const double Turn=I*Eighth,Long=I%2?3.6:13.;
                    Mesh.Vertex(Kit.At(Mid+Rise*(cos(Turn)*Long)+Wide*(sin(Turn)*Long)),Kit.Heading.RotateVector(Facing),Pane);
                }
                for(int I=0;I<8;++I)Stitch(Mesh,First,First+1+I,First+1+(I+1)%8);
            }
        }

        // The finial pins the crown, and a ring of lamps hangs from it to just
        // above the gallery. It falls when the last quarter goes.
        const int Cap=Panel(Part::Roof,{Quarters[0],Quarters[1],Quarters[2],Quarters[3]},110);
        Stop(Cap,Hub+V(-24,-24,1194),Hub+V(24,24,1310));
        // A skirt over the last course, a knop and a bead of turquoise, all on one stem. The
        // skirt ends in a rolled rim, which takes in the ribs and the heads of the flutes.
        const Tone Deep=Lit(Brass,.55),Bright=Gleam(Brass,.32);
        Thrown(Cap,Hub,{{1207,44,Deep},{1216.8,46.6,Deep},{1219.9,48.1,Brass},{1222.4,47.5,Brass},{1224.2,45.4,Bright},{1224.4,43,Brass},{1223.4,41,Deep},
            {1231,35,Brass},{1237.6,26.8,Brass},{1243,18,Brass},{1249,13,Deep},{1256,20,Brass},{1261.8,24.8,Brass},{1268,26.5,Brass},{1274.4,25.4,Gleam(Brass,.16)},
            {1280,22,Bright},{1285.6,16.8,Brass},{1290,11,Brass},{1295,8,Deep}},24);
        // The bead sits in the neck of the knop, and the stem hides its pole.
        Thrown(Cap,Hub,{{1293,7.4,Lagoon},{1297.5,12.4,Lagoon},{1302.5,14.6,Lagoon},{1307.5,14.9,Lagoon},{1312.5,13.5,Lagoon},{1316.6,10.6,Lagoon},
            {1319.6,6.3,Lagoon},{1320.6,3.4,Lagoon}},20,.66);
        Thrown(Cap,Hub,{{1318.6,6.4,Deep},{1321.4,7,Brass},{1324,4.6,Bright},{1328,3.8,Brass},{1357,3.6,Brass},{1360,5.6,Brass},{1363.4,5.4,Bright},
            {1368,3.6,Brass},{1379,2.4,Deep}},10);
        Emblem(Cap,Hub+Lift(1390),27);
        // The boss that the chains hang from, seen from the floor of the hall.
        Thrown(Cap,Hub,{{1189,0,Bright},{1190.5,9,Brass},{1194,19,Deep},{1192.5,27,Brass},{1197,33,Deep}},16);
        if(!Ornate)return;
        Kit.Art(Cap).Hoop(Kit.At(Hub+Lift(650)),112,4.5,Brass,36,8,Kit.Turn());
        const Tone Ember=Blend(Pane,Coral,.4),Hot=Gleam(Pane,.4);
        for(int K=0;K<8;++K)
        {
            const V Hang=Hub+Compass(K*Eighth)*112.+Lift(650);
            if(K%2)Pole(Cap,Hub+Lift(1196),Hang,1.5,Brass);
            Thrown(Cap,Hang,{{-36,0,Ember},{-32,7.4,Ember},{-26.5,11.6,Blend(Ember,Hot,.5)},{-20,13.2,Hot},{-9,10.6,Pane},{-5,8,Ember},{-5,8,Brass},{2,3.4,Brass}},10);
        }
    }

    // An open lookout under a tall slotted shaft, and on top a brass wheel
    // with cloth blades. Break both pairs of piers and all of it comes down.
    void TowerTop()
    {
        const V Core(-620,-850,0);
        int Piers[2]={};
        for(const int K:{0,1})
        {
            const double X=K?-480.:-820.;
            const int Id=Piers[K]=Panel(Part::Masonry,{TowerFloor});
            for(const double Y:{-1040.,-720.})
            {
                Mass(Id,V(X,Y,Two),V(X+60.,Y+60.,954),Stone);
                Trim(Id,V(X-4.,Y-4.,Two-1.),V(X+64.,Y+64.,Two+20),Umber);
                Trim(Id,V(X-1.5,Y-1.5,Two+70),V(X+61.5,Y+61.5,Two+98),Rose);
                Trim(Id,V(X-1.5,Y-1.5,Two+126),V(X+61.5,Y+61.5,Two+154),Rose);
                Trim(Id,V(X-5.,Y-5.,862),V(X+65.,Y+65.,870.6),Indigo);
            }
        }
        // Low walls on three sides. The north stays open for the jump, and the
        // stair comes in between the last sill and the pier, 185 cm wide.
        auto Sill=[&](int Id,V Lo,V Hi)
        {
            Stop(Id,Lo,Hi);
            Trim(Id,Lo,Hi-Lift(8),Stone);
            Trim(Id,V(Lo.X-3.,Lo.Y-3.,Hi.Z-8.),Hi+V(3,3,0),Indigo);
        };
        Sill(Piers[0],V(-820,-980,Two),V(-796,-720,Two+92));
        Sill(Piers[0],V(-760,-1040,Two),V(-480,-1016,Two+92));
        Sill(Piers[1],V(-444,-980,Two),V(-420,-905,Two+92));

        // These four arches frame nothing but sky.
        const int Ring=Panel(Part::Masonry,{Piers[0],Piers[1]},360);
        for(const double Y:{-1040.,-720.})
            Bay(Ring,FSide(V(-620,Y,0),-Quarter),{140,870,84,-200,200,954,1010,60},Indigo,Cream);
        for(const double X:{-760.,-420.})
            Bay(Ring,FSide(V(X,-850,0),0.),{130,870,84,-130,130,954,1010,60},Indigo,Cream);
        for(int K=0;K<4;++K)
        {
            const double Edge=K%2?190.:200.,Half=K%2?200.:190.;
            Frieze(Ring,FSide(Core+Compass(K*Quarter)*Edge,K*Quarter),-Half,Half,980,24);
        }

        const int Shaft=Panel(Part::Masonry,{Ring},360);
        Stop(Shaft,Core+V(-206,-196,1010),Core+V(206,196,1034));
        Stop(Shaft,Core+V(-169,-159,1034),Core+V(169,159,1450));
        Stop(Shaft,Core+V(-156,-146,1450),Core+V(156,146,1880));
        Stop(Shaft,Core+V(-174,-164,1880),Core+V(174,164,1962));
        Trim(Shaft,Core+V(-206,-196,1010),Core+V(206,196,1034),Cream);
        Taper(Shaft,Core,1034,176,166,1880,150,140,Stone);
        // A hollow cornice swings out to carry the top, and darkens as it turns down.
        Swept(Shaft,Core,150,140,{{1880,0,Cream},{1888,1.6,Cream},{1895.4,6.6,Lit(Cream,.95)},{1900.8,14,Lit(Cream,.88)},{1904,24,Lit(Cream,.8)}});
        Trim(Shaft,Core+V(-174,-164,1904),Core+V(174,164,1938),Indigo);
        Lantern(Shaft,Core+Lift(1010),16,17);
        for(int K=0;Ornate && K<4;++K)
        {
            // Points on the leaning face, by distance along it and height.
            const V Out=Compass(K*Quarter),Along=Compass(K*Quarter+Quarter);
            auto Skin=[&](double S,double Z,double Proud)
            {
                const double T=(Z-1034.)/846.;
                return Core+Out*(FMath::Lerp(K%2?166.:176.,K%2?140.:150.,T)+Proud)+Along*S+Lift(Z);
            };
            auto Patch=[&](double S0,double S1,double Z0,double Z1,double Proud,Tone Paint)
            {
                Leaf(Shaft,Skin(S0,Z0,Proud),Skin(S1,Z0,Proud),Skin(S1,Z1,Proud),Skin(S0,Z1,Proud),Paint);
            };
            auto Lozenge=[&](double Z,double Wide,double Tall,double Proud,Tone Paint)
            {
                Leaf(Shaft,Skin(-Wide,Z,Proud),Skin(0,Z-Tall,Proud),Skin(Wide,Z,Proud),Skin(0,Z+Tall,Proud),Paint);
            };
            Patch(-98,98,1078,1412,.8,Cream);
            Patch(-88,88,1088,1402,1.6,Indigo);
            for(const double Z:{1166.,1324.})
            {
                const Tone Heart=Z<1200.?Lagoon:Saffron;
                Lozenge(Z,74,74,2.4,Heart);
                Patch(-52,52,Z-52.,Z+52.,2.8,Heart);
                Lozenge(Z,40,40,3.6,Indigo);
                Patch(-28,28,Z-28.,Z+28.,4.,Indigo);
            }
            // Wind slots, dark between pale fins.
            Patch(-94,94,1470,1822,.8,Dusk);
            const FQuat Lean=FQuat(V::UpVector,K*Quarter)*FQuat(V::RightVector,-.0307);
            for(const double S:{-94.,-31.,31.,94.})Kit.Box(Shaft,Skin(S,1646,2.),V(7,7,182),Cream,Lean);
            for(const double Z:{1462.,1828.})Kit.Box(Shaft,Skin(0,Z,2.),V(9,108,8),Lagoon,Lean);
            const FSide Teeth(Core+Out*(K%2?164.:174.),K*Quarter);
            for(const int J:{-1,0,1})
            {
                const double Mid=J*(K%2?116.:109.);
                Trim(Shaft,Teeth,V(-26,Mid-40.,1938),V(-1,Mid+40.,1954),Stone);
                Trim(Shaft,Teeth,V(-26,Mid-22.,1954),V(-1,Mid+22.,1970),Cream);
            }
        }

        // The wheel looks half way between the path and the street.
        const int Wheel=Panel(Part::Timber,{Shaft},120);
        const FSide Hub(Core+Lift(2222),-.5);
        Stop(Wheel,Core+V(-9,-9,1938),Core+V(9,9,2276));
        for(const int K:{0,1})Kit.Block(Wheel,Hub(34,0,0),V(5,88,88),Hub.Turn*FQuat(V::ForwardVector,K*Eighth));
        if(!Ornate)return;
        // A little bell of a roof, with four sharp hips, closes round the foot of the mast.
        // The mast starts inside it, and is wider than the bell where that ends.
        Swept(Wheel,Core,0,0,{{1938,34,Lit(Brass,.6)},{1940.6,33.4,Gleam(Brass)},{1945,26.4,Brass},{1953,17.6,Brass},{1965,10.4,Lit(Brass,.9)},{1986,4.8,Lit(Brass,.72)}});
        Pole(Wheel,Core+Lift(1960),Core+Lift(2282),8,Wood,6);
        Ball(Wheel,Core+Lift(2288),15,Brass,10);
        const V Ahead=Hub.Turn.GetAxisX();
        Pole(Wheel,Hub(-8,0,0),Hub(46,0,0),9,Brass,10);
        Thrown(Wheel,Hub.Foot,{{42,0,Lit(Brass,.5)},{42,19,Lit(Brass,.6)},{46,21,Brass},{53,17.6,Brass},{59,11,Gleam(Brass,.3)},{63.5,3.8,Gleam(Brass,.4)},{64.5,0,Gleam(Brass,.4)}},14,1.,Hub.Turn*Outward());
        Kit.Art(Wheel).Hoop(Kit.At(Hub(34,0,0)),150,2.8,Brass,32,4,Kit.Turn(Hub.Turn*Outward()));
        auto& Silk=Kit.Ribbon(Wheel);
        for(int K=0;K<8;++K)
        {
            const double A=K*Eighth+.2,B=A+.56;
            const V Tip=Hub(34,cos(A)*150.,sin(A)*150.),Root=Hub(34,cos(A)*26.,sin(A)*26.),Trail=Hub(24,cos(B)*134.,sin(B)*134.);
            const Tone Dye=K%4==0?Coral:K%2?Linen:Saffron;
            Pole(Wheel,Hub(34,0,0),Tip,2.6,Wood);
            // The cloth is laced to its spoke and drawn to one corner, and fills behind it.
            static constexpr double Draw[]={0.,.36,.72,1.};
            Weave(Silk,3,3,[&](int J,int I)
                {
                    const double S=I/3.,W=Draw[J];
                    return FMath::Lerp(FMath::Lerp(Root,Tip,S),Trail,W)-Ahead*(34.*W*(1.-W)*(.35+.65*sin(UE_DOUBLE_PI*S)));
                },
                [&](int J,int){return Sway(Lit(Dye,.76+.9*Draw[J]*(1.-Draw[J])+.14*Draw[J]),.3*Draw[J]*Draw[J]);},Ahead);
        }
        // A long pennant shows the breeze to anyone choosing where to glide.
        const V Wind=Kit.Heading.UnrotateVector(V(.912,.41,0.)),Cross(-Wind.Y,Wind.X,0.);
        auto Stream=[&](double T,double E)
        {
            return Core+Lift(2270.-26.*T-E*(46.-26.*T))+Wind*(8.+232.*T)+Cross*(13.*sin(5.*T));
        };
        for(const double Half:{0.,.5})
        {
            const Tone Dye=Half>0.?Linen:Coral;
            Weave(Silk,11,1,[&](int J,int I){return Stream(J/11.,Half+.5*I);},
                [&](int J,int){return Sway(Lit(Dye,.76+.26*J/11.),1.5*J/11.);},-Cross);
        }
    }

    // ---- What the market hangs on the house. All of it is art on a panel that is there
    // already. It belongs to the one wall that carries it, and goes when that wall does.

    // A cord from knot to knot. Sag is how far its middle hangs below the straight line.
    void Strand(Reef::FReefMesh& Mesh,V From,V To,double Sag,double R,const Tone& Paint,int Steps=1,int Sides=3) const
    {
        const V Along=To-From,Level=Along^V::UpVector;
        const V Side=Level.SizeSquared()<1.e-4?V::ForwardVector:Level.GetSafeNormal();
        TArray<FGirth,TInlineAllocator<16>> Line;
        for(int K=0;K<=Steps;++K)
        {
            const double T=double(K)/Steps;
            Line.Add({From+Along*T-Lift(4.*Sag*T*(1.-T)),R,R,Paint});
        }
        Grown(Mesh,Line,Side,Sides);
    }
    // A tassel of wool with a bound head, whose skirt opens toward a hem that was cut by eye.
    // Long runs from the knot to the hem. On cloth it sways with its knot, by Loose, and more
    // toward its end. Below zero it hangs on stone and keeps still. A great one is turned finer.
    void Tassel(Reef::FReefMesh& Mesh,V Knot,double Long,const Tone& Wool,const Tone& Tie,double Loose,bool Great=false) const
    {
        // From the knot to the hem, and up again within: how far down and how far out by shares
        // of the length, and the light.
        static constexpr double Small[][3]={{0.,.03,.7},{.2,.17,1.08},{.34,.11,.58},{1.,.25,.9},{.84,0.,.4}};
        static constexpr double Large[][3]={{0.,.02,.7},{.1,.12,.94},{.2,.155,1.1},{.3,.1,.58},{.4,.15,.9},{.76,.225,1.04},{1.,.235,.8},{.86,0.,.4}};
        const double (*Rows)[3]=Great?Large:Small;
        const int Last=Great?7:4,Neck=Great?3:2,Cols=Great?8:5;
        Weave(Mesh,Last,Cols,[&](int J,int K)
            {
                const double Cut=J==Last-1?(K%2?.04:-.05):0.;
                return Knot+Compass(K*Tau/Cols+Knot.X)*(Long*Rows[J][1])-Lift(Long*(Rows[J][0]+Cut));
            },
            [&](int J,int K)
            {
                const double Down=Rows[J][0];
                const Tone Yarn=Lit(J==Neck?Tie:Wool,Rows[J][2]*(K%2?1.:.86));
                return Loose<0.?Yarn:Sway(Yarn,Loose+.22*Down*Down);
            });
    }
    // A ball of wool on the tip of a hem.
    void Bead(Reef::FReefMesh& Mesh,V Center,double R,const Tone& Wool,double Loose) const
    {
        static constexpr double Rows[][3]={{1.,0.,.7},{.42,.9,1.08},{-.42,.9,.9},{-1.,0.,.6}};
        Weave(Mesh,3,5,[&](int J,int K){return Center+Compass(K*Tau/5.+Center.Y)*(R*Rows[J][1])+Lift(R*Rows[J][0]);},
            [&](int J,int){return Sway(Lit(Wool,Rows[J][2]),Loose);});
    }
    // A running stitch in heavy thread. It lies over the cloth for one step and under it for
    // the next, so either side shows every other one. On is the seam from end to end, and
    // Loose how much of each gust the cloth takes there.
    template<class TOn,class TLoose> void Sewn(Reef::FReefMesh& Mesh,int Count,V Across,double Wide,const Tone& Thread,TOn On,TLoose Loose) const
    {
        for(int K=0;K<Count;++K)
        {
            const double T0=(K+.08)/Count,T1=(K+.92)/Count,Face=K%2?1.:-1.;
            const V From=On(T0),To=On(T1),Side=Across*(Wide*Face),Proud=((To-From)^Across).GetSafeNormal()*(.8*Face);
            const int First=Mesh.P.Num();
            Mesh.Quad(Kit.At(From-Side+Proud),Kit.At(To-Side+Proud),Kit.At(To+Side+Proud),Kit.At(From+Side+Proud),Thread);
            for(int I=0;I<4;++I)Mesh.UV[First+I].X=Loose(I==0 || I==3?T0:T1);
        }
    }

    // What an awning is cut to. It runs from S0 to S1 along its wall, and from a rail at High
    // out over a pole at Low that stands Reach from the wall. Two struts carry the pole. They
    // stand at Foot on the imposts of an arch, or in a stone Shoe where there are none.
    struct FShade
    {
        double S0,S1,High,Low,Reach,Foot;
        bool Shoe;
        // The breadths that are sewn together, an odd number, and the tongues of a second and
        // shorter cloth that lies over them. Without tongues there is only the one.
        int Strips,Tongues,Seed;
        Tone Dye,Pale,Over;
    };
    void Awning(int Id,const FSide& F,const FShade& Cut)
    {
        if(!Ornate)return;
        auto& Rig=Kit.Art(Id);
        auto& Cloth=Kit.Ribbon(Id);
        const V Ahead=F.Turn.GetAxisX(),Along=F.Turn.GetAxisY();
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Along);
        // How far the rail stands off the wall, and how deep the slope hangs in the middle.
        constexpr double Stand=8.4,Belly=5.;
        // The loom is narrow. Broad breadths took the dye, slim ones stayed pale, and no two of
        // them are alike in width, in light or in the tongue that they end in.
        struct FWeb{double S0,S1,Light,Drop;};
        TArray<FWeb,TInlineAllocator<16>> Webs;
        FRandomStream Shuttle(Cut.Seed);
        double Total=0.;
        for(int K=0;K<Cut.Strips;++K)
        {
            const double Broad=(K%2?.54:1.)*Shuttle.FRandRange(.84f,1.16f),Light=Shuttle.FRandRange(.92f,1.05f);
            const double Drop=(K%2?10.5:15.)+Shuttle.FRandRange(-1.4f,2.2f);
            Webs.Add({Total,Total+Broad,Light,Drop});
            Total+=Broad;
        }
        for(FWeb& Web:Webs)
        {
            Web.S0/=Total;
            Web.S1/=Total;
        }
        auto Sideways=[&](double S){return FMath::Lerp(Cut.S0,Cut.S1,S);};
        // The pole in front bends a little between its struts.
        auto Bow=[](double S){return 2.2*(1.-FMath::Square(2.*S-1.));};
        // The slope as if it were one plain cloth. T runs from the rail to the pole.
        auto Slope=[&](double S,double T)
        {
            return F(FMath::Lerp(Stand+1.,Cut.Reach+.6,T),Sideways(S),FMath::Lerp(Cut.High+3.,Cut.Low+2.4-Bow(S),T)-4.*Belly*T*(1.-T));
        };
        // A place on breadth K, from seam to seam by U. The cloth is tied up at every seam and
        // hangs from tie to tie, so soft hollows run down between the seams. Below zero T is
        // tucked in behind the rail. Past one it goes over the pole and down to a tongue at two.
        auto On=[&](int K,double U,double T)
        {
            const FWeb& Web=Webs[K];
            const double S=FMath::Lerp(Web.S0,Web.S1,U),Swell=FMath::Max(0.,sin(UE_DOUBLE_PI*U));
            if(T<0.)return F(Stand-2.9,Sideways(S),Cut.High+1.9);
            if(T<=1.)
            {
                const double Room=(Web.S1-Web.S0)*(Cut.S1-Cut.S0)/42.;
                return Slope(S,T)-Lift(Room*Swell*(2.6*FMath::Exp(-7.*T)+5.*T*(1.-T)));
            }
            const double Down=T-1.,Full=FMath::Lerp(6.5,Web.Drop,FMath::Pow(Swell,.8));
            return F(Cut.Reach+2.7+1.5*Down*sin(9.*S+Cut.Seed),Sideways(S),Cut.Low-Bow(S)+.6-Full*Down);
        };
        auto Give=[](double T){return T<=0.?0.:T<=1.?.26*T*(1.-T):.3*FMath::Square(T-1.);};
        struct FLine{int K;double U;};
        TArray<FLine,TInlineAllocator<64>> Lines;
        for(int K=0;K<Cut.Strips;++K)
        {
            const int Parts=K%2?3:4;
            for(int I=0;I<=Parts;++I)Lines.Add({K,double(I)/Parts});
        }
        static constexpr double Steps[]={-1.,0.,.1,.28,.5,.72,.9,1.,1.06,1.5,2.};
        Weave(Cloth,Lines.Num()-1,int(UE_ARRAY_COUNT(Steps))-1,[&](int J,int I){return On(Lines[J].K,Lines[J].U,Steps[I]);},
            [&](int J,int I)
            {
                // The sun has bleached the middle of every breadth. It stays deeper along the
                // seams, behind the rail and toward the hem.
                const FLine& Line=Lines[J];
                const double T=Steps[I],Shaded=T<0.?.6:T<.05?.86:T<=1.?1.:1.02-.12*(T-1.);
                return Sway(Lit(Line.K%2?Cut.Pale:Cut.Dye,Webs[Line.K].Light*(.93+.09*sin(UE_DOUBLE_PI*Line.U))*Shaded),Give(T));
            },Ahead+Lift(1.));
        const Tone Thread=Blend(Linen,Umber,.5);
        for(int K=1;K<Cut.Strips;++K)
            Sewn(Cloth,9,Along,.5,Thread,[&](double T){return On(K,0.,FMath::Lerp(.06,.96,T));},[&](double T){return Give(FMath::Lerp(.06,.96,T));});
        for(int K=0;K<Cut.Strips;K+=2)
            Tassel(Cloth,On(K,.5,2.)+Lift(.4),10.5+1.6*sin(2.3*K+Cut.Seed),K%4?Cut.Dye:Cut.Over,Cut.Pale,Give(2.));

        if(Cut.Tongues>0)
        {
            // The second cloth: how far down each row lies, whether it is in the pale border,
            // and its light. It floats a hand above the first, so the two never touch.
            static constexpr double Fall[][3]={{0.,0.,.78},{.1,0.,.92},{.38,0.,1.},{.68,0.,1.02},{.68,1.,.98},{.8,1.,1.},{.8,0.,1.02},{1.,0.,.9}};
            const int Spans=4*Cut.Tongues;
            auto Cape=[&](double Share,int I)
            {
                const double S=double(I)/Spans,Swell=FMath::Abs(sin(UE_DOUBLE_PI*.25*I));
                const double Hem=.52*FMath::Lerp(.78,1.,FMath::Pow(Swell,.7))*(.94+.06*sin(5.*S+Cut.Seed));
                return Slope(S,Hem*Share)+Ahead*(.5*Share)+Lift(1.3+3.4*Share+.8*Share*sin(8.*S+1.)-.9*Swell*FMath::Exp(-5.*Share));
            };
            Weave(Cloth,7,Spans,[&](int J,int I){return Cape(Fall[J][0],I);},
                [&](int J,int I){return Sway(Lit(Fall[J][1]>0.?Cut.Pale:Cut.Over,Fall[J][2]*(I%4?1.:.9)),.12*FMath::Square(Fall[J][0]));},Ahead+Lift(1.));
            for(int K=0;K<Cut.Tongues;++K)Bead(Cloth,Cape(1.,4*K+2),1.9,K%2?Cut.Pale:Cut.Dye,.12);
        }

        // The rail is turned cedar between two brass heads. A turn of cord holds the cloth up at
        // every seam, and two forged hooks take the rail from below.
        const double Half=(Cut.S1-Cut.S0)*.5,Mid=(Cut.S0+Cut.S1)*.5;
        const Tone Dull=Lit(Brass,.6),Bright=Gleam(Brass,.3),Bound=Lit(Hemp,.6),Aged=Lit(Cedar,.7);
        Spun(Id,F(Stand,Mid,Cut.High),{{-Half-7.,0.,Bright},{-Half-5.6,2.4,Brass},{-Half-3.2,3.1,Brass},{-Half-1.,2.,Dull},{-Half-1.,2.3,Aged},
            {0.,2.5,Cedar},{Half+1.,2.3,Aged},{Half+1.,2.,Dull},{Half+3.2,3.1,Brass},{Half+5.6,2.4,Brass},{Half+7.,0.,Bright}},7,1.,Lie);
        for(int K=0;K<=Cut.Strips;++K)
        {
            const double S=K<Cut.Strips?Webs[K].S0:1.;
            Spun(Id,F(Stand,FMath::Lerp(Cut.S0+1.4,Cut.S1-1.4,S),Cut.High),{{-1.3,2.7,Bound},{0.,4.,Hemp},{1.3,2.7,Bound}},6,1.,Lie);
        }
        for(const double Y:{Cut.S0+13.,Cut.S1-13.})
        {
            TArray<FGirth,TInlineAllocator<16>> Hook;
            Hook.Add({F(-.5,Y,Cut.High-7.),1.5,1.5,Dull});
            Hook.Add({F(Stand-.5,Y,Cut.High-3.7),1.2,1.2,Brass});
            Hook.Add({F(Stand+2.8,Y,Cut.High-3.),1.1,1.1,Brass});
            Hook.Add({F(Stand+3.8,Y,Cut.High-1.8),0.,0.,Bright});
            Grown(Rig,Hook,Along,4);
            Spun(Id,F(-.3,Y,Cut.High-7.),{{0.,3.7,Dull},{1.4,3.2,Brass},{2.,0.,Brass}},7,1.,F.Turn*Outward());
        }
        // The pole in front, and a strut under either end of it.
        TArray<FGirth,TInlineAllocator<16>> Boom;
        auto Spar=[&](double Y,double R,const Tone& Paint)
        {
            const double S=FMath::Clamp((Y-Cut.S0)/(Cut.S1-Cut.S0),0.,1.);
            Boom.Add({F(Cut.Reach,Y,Cut.Low-Bow(S)),R,R,Paint});
        };
        Spar(Cut.S0-8.,0.,Bright);
        Spar(Cut.S0-8.,1.5,Brass);
        Spar(Cut.S0-3.,1.8,Aged);
        Spar(Mid-.5*Half,1.85,Cedar);
        Spar(Mid,1.9,Cedar);
        Spar(Mid+.5*Half,1.85,Cedar);
        Spar(Cut.S1+3.,1.8,Aged);
        Spar(Cut.S1+8.,1.5,Brass);
        Spar(Cut.S1+8.,0.,Bright);
        Grown(Rig,Boom,Ahead,6);
        for(const double End:{Cut.S0-4.5,Cut.S1+4.5})
        {
            const V Heel=F(Cut.Shoe?5.:3.6,End,Cut.Foot),Head=F(Cut.Reach,End,Cut.Low-1.2);
            TArray<FGirth,TInlineAllocator<16>> Strut;
            Strut.Add({Heel,2.5,2.5,Aged});
            Strut.Add({(Heel+Head)*.5-Lift(1.6),2.,2.,Cedar});
            Strut.Add({Head,1.7,1.7,Cedar});
            Grown(Rig,Strut,Along,5);
            Spun(Id,F(Cut.Reach,End,Cut.Low),{{-2.4,1.9,Bound},{-1.1,3.2,Hemp},{1.1,3.2,Hemp},{2.4,1.9,Bound}},6,1.,Lie);
            if(Cut.Shoe)Hewn(Id,F,V(-.5,End-5.,Cut.Foot-13.),V(8.6,End+5.,Cut.Foot+1.6),1.8,3,59,Lit(Cream,.8),Cream);
            Tassel(Cloth,F(Cut.Reach,End+(End<Mid?-2.4:2.4),Cut.Low-1.4),18.,Cut.Over,Cut.Pale,0.,true);
        }
    }

    // A rope of tassels between two pegs of one wall. Their dyes follow no beat.
    void Swag(int Id,const FSide& F,double S0,double S1,double Z,double Sag,int Count,int Seed)
    {
        if(!Ornate)return;
        auto& Rig=Kit.Art(Id);
        constexpr double Out=8.;
        const Tone Wools[]={Blend(Hemp,Saffron,1.),Blend(Hemp,Coral,1.),Blend(Hemp,Violet,1.),Blend(Hemp,Linen,1.)};
        static constexpr int Order[]={0,1,0,2,1,3,0,1,2,0,3,1};
        const V From=F(Out,S0,Z),To=F(Out,S1,Z);
        Strand(Rig,From,To,Sag,.9,Hemp,8,4);
        for(const double S:{S0,S1})
            Spun(Id,F(-.3,S,Z),{{0.,3.2,Lit(Brass,.55)},{1.4,2.6,Brass},{2.,1.3,Lit(Brass,.7)},{8.8,1.3,Brass},{9.4,2.2,Gleam(Brass)},{10.4,0.,Gleam(Brass,.3)}},7,1.,F.Turn*Outward());
        FRandomStream Hand(Seed);
        for(int K=0;K<Count;++K)
        {
            const double T=(K+.5+Hand.FRandRange(-.16f,.16f))/Count,Long=Hand.FRandRange(10.5f,15.f);
            const int Pick=Order[(K+Seed)%int(UE_ARRAY_COUNT(Order))];
            Tassel(Rig,FMath::Lerp(From,To,T)-Lift(4.*Sag*T*(1.-T)+.5),Long,Wools[Pick],Wools[Pick==3?1:3],-1.);
        }
    }

    // The threads that are left over at the end of a weave. They hang or lie along Way, and
    // the side that shows is Way crossed with Along.
    void Fringe(int Id,V Middle,V Way,V Along,double Half,int Count,double Long,const Tone& Thread)
    {
        for(int K=0;Ornate && K<Count;++K)
        {
            const double S=Half*((2.*K+1.)/Count-1.),Far=Long*(.84+.16*sin(3.1*K+1.)),Slim=.62*Half/Count;
            const V Root=Middle+Along*S,Tip=Root+Way*Far+Along*(.16*Far*sin(5.3*K+Middle.X));
            Leaf(Id,Tip-Along*(.5*Slim),Tip+Along*(.5*Slim),Root+Along*Slim,Root-Along*Slim,Lit(Thread,.84),Thread);
        }
    }
    // One stripe of a runner: the share of its length where it begins, and its dye.
    struct FStripe
    {
        double From;
        Tone Dye;
    };
    // A woven length that somebody has hung out over a pole at Head. It runs down to Foot and
    // Half to either side, lies on the wall, and loosens toward its margins and its end. Over
    // is the height of a moulding that it has to clear. Its field stays flat for a pattern.
    void Runner(int Id,const FSide& F,double Head,double Foot,double Half,double Over,std::initializer_list<FStripe> Stripes)
    {
        if(!Ornate)return;
        struct FRow{double Z,Out;Tone Dye;};
        const FStripe* Stripe=Stripes.begin();
        const int Count=int(Stripes.size());
        TArray<FRow,TInlineAllocator<40>> Rows;
        // Up behind the pole, over it and down in front.
        Rows.Add({Head-1.,3.4,Lit(Stripe[0].Dye,.6)});
        Rows.Add({Head+2.3,5.6,Stripe[0].Dye});
        Rows.Add({Head-.2,8.1,Stripe[0].Dye});
        for(int K=0;K<Count;++K)
        {
            const double Z0=K?FMath::Lerp(Head,Foot,Stripe[K].From):Head-4.,Z1=FMath::Lerp(Head,Foot,K+1<Count?Stripe[K+1].From:1.);
            const int Parts=FMath::Max(1,FMath::CeilToInt32((Z0-Z1)/30.));
            for(int J=0;J<=Parts;++J)
            {
                const double Z=FMath::Lerp(Z0,Z1,double(J)/Parts);
                Rows.Add({Z,3.7+2.6*FMath::Exp((Z-Head+4.)/7.)+4.2*FMath::Exp(-FMath::Square((Z-Over)/20.)),Stripe[K].Dye});
            }
        }
        static constexpr double Folds[][2]={{-1.,2.},{-.86,-.4},{-.55,0.},{0.,0.},{.55,0.},{.86,-.4},{1.,2.}};
        auto Loose=[&](int J){return FMath::Clamp((Head-Rows[J].Z)/(Head-Foot),0.,1.);};
        Weave(Kit.Art(Id),Rows.Num()-1,6,[&](int J,int K){return F(Rows[J].Out+Loose(J)*Folds[K][1],Half*Folds[K][0],Rows[J].Z);},
            [&](int J,int K){return Lit(Rows[J].Dye,(K%6?1.:.84)*(1.02-.1*Loose(J)));},F.Turn.GetAxisX());
        Fringe(Id,F(Rows.Last().Out+.2,0,Foot+.4),-V::UpVector,F.Turn.GetAxisY(),Half,11,8.,Linen);
        const Tone Dull=Lit(Brass,.6),Bright=Gleam(Brass,.3);
        Spun(Id,F(5.6,0,Head),{{-Half-7.,0.,Bright},{-Half-5.,2.8,Brass},{-Half-2.6,1.6,Dull},{-Half-2.6,1.8,Cedar},{Half+2.6,1.8,Cedar},{Half+2.6,1.6,Dull},
            {Half+5.,2.8,Brass},{Half+7.,0.,Bright}},7,1.,FQuat::FindBetweenNormals(V::UpVector,F.Turn.GetAxisY()));
        for(const double S:{-Half-1.4,Half+1.4})
        {
            TArray<FGirth,TInlineAllocator<16>> Hook;
            Hook.Add({F(-.5,S,Head-5.),1.4,1.4,Dull});
            Hook.Add({F(5.6,S,Head-2.9),1.1,1.1,Brass});
            Hook.Add({F(9.,S,Head-1.4),0.,0.,Bright});
            Grown(Kit.Art(Id),Hook,F.Turn.GetAxisY(),4);
        }
    }
    // A hank of dyed wool, looped over a peg to dry. Four strands show, and they wind round
    // each other on the way down.
    void Hank(int Id,V Peg,double Long,double Girth,const Tone& Dye)
    {
        if(!Ornate)return;
        static constexpr double Rows[][3]={{0.,0.,.6},{.02,.42,.9},{.1,.5,1.},{.15,.34,.6},{.22,.66,.86},{.46,1.,1.},{.72,.94,1.02},{.9,.66,.9},{.98,.4,.7},{1.,0.,.5}};
        const Tone Wool=Blend(Hemp,Dye,1.);
        Weave(Kit.Art(Id),9,8,[&](int J,int K)
            {
                return Peg+Compass(K*Tau/8.+3.4*Rows[J][0])*(Girth*Rows[J][1]*(K%2?1.1:.82))-Lift(Long*Rows[J][0]);
            },
            [&](int J,int K){return Lit(Wool,Rows[J][2]*(K%2?1.06:.7));});
    }

    // A three-cornered sail drawn tight across the court. Its ropes are made
    // fast to a wall at each end and it falls with either one. Thin blocks
    // follow the cloth, so it takes a landing and stops a shot from above.
    // Everything after them is art. Breadths of cloth are sewn side by side and
    // laced to the ropes, and a shorter cloth hangs under the wide end, from
    // the share of the length that Under gives as far as the beam.
    void Sail(int First,int Second,V Hook,V Peak,V Left,V Right,Tone Stripe,Tone Lining,double Under,int Seed)
    {
        const int Id=Kit.Tether(First,Second);
        const V Long=(Left+Right)*.5-Peak,Wide=(Right-Left)*.5;
        const V Fore=Long.GetSafeNormal(),Sky=(Wide^Long).GetSafeNormal();
        const double Girth=(Wide-Fore*(Wide|Fore)).Size();
        const FQuat Lie=FRotationMatrix::MakeFromXZ(Fore,Sky).ToQuat();
        constexpr double Belly=24.;
        static constexpr double Bands[]={.22,.42,.62,.8,.97};
        for(int K=0;K<4;++K)
        {
            const double T=(Bands[K]+Bands[K+1])*.5;
            Kit.Block(Id,Peak+Long*T-Lift(2.6*Belly*T*(1.-T)),V(Long.Size()*(Bands[K+1]-Bands[K])*.5,Girth*T,2),Lie);
        }
        if(!Ornate)return;
        auto& Rig=Kit.Art(Id);
        auto& Cloth=Kit.Ribbon(Id);
        const double Length=Long.Size(),Reach=Wide.Size();
        const V Span=Wide/Reach;
        // Both margins are laced to their ropes at eleven places, from a nose of leather down to
        // the foot. The hem draws in between two of them, and a pleat runs in from each.
        constexpr int Ties=11,Spans=4*Ties;
        constexpr double Nose=.028,Tail=.985;
        auto Phase=[&](double T){return Ties*(T-Nose)/(Tail-Nose);};
        auto Brim=[&](double T)
        {
            const double Full=Reach*T;
            return Full-FMath::Min(3.2+6.5*FMath::Abs(sin(UE_DOUBLE_PI*Phase(T))),.36*Full);
        };
        // The cloth itself. T runs from the point to the beam, and X is the way out from the
        // middle. Its belly hangs where the blocks are, and never quite evenly.
        auto On=[&](double T,double X)
        {
            const double Full=FMath::Max(1.,Reach*T),Q=FMath::Clamp(X/Full,-1.,1.),Slack=4.*T*(1.-T)*(1.-Q*Q);
            const double Pleat=1.5*FMath::Min(1.,3.*T)*cos(Tau*Phase(T))*FMath::Exp((FMath::Abs(X)-Full)/22.);
            return Peak+Long*T+Span*X+Lift(Pleat+1.8*Slack*sin(4.6*T+2.1*Q+Seed)-Belly*Slack);
        };
        // Still along the ropes, and a few centimetres of life between them.
        auto Give=[&](double T,double X)
        {
            return .9*T*(1.-T)*(1.-FMath::Square(FMath::Min(1.,FMath::Abs(X)/FMath::Max(1.,Brim(T)))));
        };
        // How far out a thread runs. One is the seam of the hem, and what lies past it the edge.
        // Only the threads near the margin follow it in and out.
        auto Across=[&](double Q,double T)
        {
            const double Full=Reach*T,Outer=Brim(T),Hem=FMath::Min(5.5,.3*Outer),Calm=Full-FMath::Min(7.4,.36*Full)-Hem;
            return FMath::Abs(Q)>1.?Outer*FMath::Sign(Q):Q*FMath::Lerp(Calm,Outer-Hem,FMath::Pow(FMath::Abs(Q),6.));
        };
        // Cords hold the foot at every seam. Between two of them it draws in, by Bulge.
        auto Place=[&](double Q,double T,double Bulge)
        {
            return On(T-.0075*Bulge*FMath::Square(FMath::Clamp((T-.9)/(Tail-.9),0.,1.)),Across(Q,T));
        };

        // Broad breadths took the dye and slim ones stayed pale, but for one in the colour of the
        // lining. A seam is laid twice, once in either dye, so that they meet in a clean line
        // and the belly is still lit as one cloth. No two breadths are alike in width or light.
        struct FThread{double Q;int Coat;double Light,Bulge;};
        struct FStep{double T;int Zone;};
        const Tone Coats[]={Stripe,Linen,Lining,Lit(Lining,.82)};
        static constexpr double Loomed[]={1.,.46,1.12,.3,1.2,.5,.94};
        static constexpr int Dyes[]={0,1,0,2,0,1,0};
        constexpr int Looms=UE_ARRAY_COUNT(Loomed);
        FRandomStream Shuttle(Seed);
        double Widths[Looms]={},Total=0.;
        for(int K=0;K<Looms;++K)
        {
            Widths[K]=Loomed[K]*Shuttle.FRandRange(.88f,1.12f);
            Total+=Widths[K];
        }
        TArray<FThread,TInlineAllocator<32>> Threads;
        TArray<double,TInlineAllocator<12>> Seams;
        Threads.Add({-2.,3,.9,0.});
        Threads.Add({-1.,3,.94,0.});
        Seams.Add(-1.);
        double Edge=-1.;
        for(int K=0;K<Looms;++K)
        {
            const int Parts=K%2?1:2;
            const double Next=K+1<Looms?Edge+2.*Widths[K]/Total:1.,Light=Shuttle.FRandRange(.93f,1.06f);
            for(int I=0;I<=Parts;++I)
            {
                const double U=double(I)/Parts,Heart=I%Parts?1.:0.;
                Threads.Add({FMath::Lerp(Edge,Next,U),Dyes[K],Light*(.95+.05*Heart),Heart});
            }
            Seams.Add(Next);
            Edge=Next;
        }
        Threads.Add({1.,3,.94,0.});
        Threads.Add({2.,3,.9,0.});
        // Zone 1 is the leather, and zone 2 a border sewn across above the foot.
        TArray<FStep,TInlineAllocator<56>> Lengths;
        for(int I=0;I<=Spans;++I)
        {
            const int Before=I<=2?1:I<=Spans-6?0:I<=Spans-4?2:0,After=I<2?1:I<Spans-6?0:I<Spans-4?2:0;
            const double T=FMath::Lerp(Nose,Tail,double(I)/Spans);
            Lengths.Add({T,Before});
            if(After!=Before)Lengths.Add({T,After});
        }
        Weave(Cloth,Threads.Num()-1,Lengths.Num()-1,[&](int J,int K){return Place(Threads[J].Q,Lengths[K].T,Threads[J].Bulge);},
            [&](int J,int K)
            {
                const FThread& Thread=Threads[J];
                const FStep& Step=Lengths[K];
                const double Q=FMath::Clamp(Thread.Q,-1.,1.),Slack=Step.T*(1.-Step.T)*(1.-Q*Q);
                const Tone Raw=Step.Zone==1?Cedar:Step.Zone==2 && Thread.Coat<3?Lining:Coats[Thread.Coat];
                return Sway(Lit(Raw,Thread.Light*(.82+.85*Slack)),Give(Step.T,Across(Thread.Q,Step.T)));
            },Lift(1.));
        const Tone Yarn=Blend(Linen,Umber,.5);
        auto Onward=[](double S){return FMath::Lerp(.26,.975,S);};
        for(const double Q:Seams)
            Sewn(Cloth,40,Span,.5,Yarn,[&](double S){return Place(Q,Onward(S),0.);},[&](double S){return Give(Onward(S),Across(Q,Onward(S)));});

        // The shorter cloth hangs a hand lower and takes four fifths of the width. Its front hem
        // ends in five tongues, and it loosens toward them. Share is how far a place lies back
        // from that hem on the way to the beam.
        constexpr int Tongues=5;
        auto Share=[&](double T){return FMath::Clamp((T-Under)/(.972-Under),0.,1.);};
        auto Beneath=[&](double T,double X)
        {
            const double U=Share(T),Swell=FMath::Abs(sin(UE_DOUBLE_PI*.5*Tongues*(X/(.8*Reach*T)+1.)));
            return On(T,X)-Sky*(FMath::Lerp(18.,7.,U)+2.2*(1.-U)*Swell);
        };
        auto Idle=[&](double T,double X)
        {
            const double Q=FMath::Min(1.,FMath::Abs(X)/(.8*Reach*T));
            return (1.-Q*Q)*(.5*T*(1.-T)+.1*FMath::Square(1.-Share(T)));
        };
        // Column I of it, four to a tongue. Each row of Fall has its share, its coat and its light.
        auto Lower=[&](int I,double U)
        {
            const double T=FMath::Lerp(Under-.02*FMath::Pow(FMath::Abs(sin(UE_DOUBLE_PI*.25*I)),.7),.972,U);
            return FVector2D(T,.8*(.5*I/Tongues-1.)*Reach*T);
        };
        auto Below=[&](int I,double U)
        {
            const FVector2D Spot=Lower(I,U);
            return Beneath(Spot.X,Spot.Y);
        };
        static constexpr double Fall[][3]={{0.,1.,.9},{.07,1.,1.},{.07,0.,.94},{.32,0.,1.},{.64,0.,1.},{1.,0.,.84}};
        Weave(Cloth,5,4*Tongues,[&](int J,int I){return Below(I,Fall[J][0]);},
            [&](int J,int I)
            {
                const FVector2D Spot=Lower(I,Fall[J][0]);
                return Sway(Lit(Fall[J][1]>0.?Linen:Lining,Fall[J][2]*(I%4?1.:.92)),Idle(Spot.X,Spot.Y));
            },Lift(1.));
        for(int K=0;K<Tongues;++K)
        {
            const FVector2D Tip=Lower(4*K+2,0.);
            Tassel(Cloth,Beneath(Tip.X,Tip.Y)+Lift(.3),12.6+1.8*sin(2.1*K+Seed),K%2?Linen:Stripe,K%2?Stripe:Linen,Idle(Tip.X,Tip.Y));
        }

        // What is sewn on. The mark of the house lies on top of the sail for those who come in by
        // air, and under its lining for those who walk below. Every piece bends with the cloth
        // that carries it, and moves with it. Below, it is drawn flat from one tongue to the
        // next, as deep as they hang.
        const double Skew=Span|Fore,Belt=FMath::Lerp(Nose,Tail,double(Spans-5)/Spans);
        for(const bool High:{false,true})
        {
            auto Felt=[&](double T,double X,double Proud){return On(T,X)+Sky*(High?Proud:-Proud-FMath::Lerp(20.2,7.,Share(T)));};
            auto Loose=[&](double T,double X){return High?Give(T,X):Idle(T,X);};
            for(int K=0;K<4;++K)
            {
                const int Cells=K<2?3:2;
                const double Half=(K<2?50.:27.)*.7071,Spin=K%2*Eighth;
                auto Corner=[&](int J,int I)
                {
                    const double A=Half*(2.*J/Cells-1.),B=Half*(2.*I/Cells-1.),X=(A*sin(Spin)+B*cos(Spin))*Reach/Girth;
                    return FVector2D((High?.69:.755)+(A*cos(Spin)-B*sin(Spin)-X*Skew)/Length,X);
                };
                const Tone Dye=Lit(K<2?Linen:High?Lining:Stripe,.97+.03*(K%2));
                Weave(Cloth,Cells,Cells,[&](int J,int I){const FVector2D Spot=Corner(J,I);return Felt(Spot.X,Spot.Y,1.5+.6*K);},
                    [&](int J,int I){const FVector2D Spot=Corner(J,I);return Sway(Dye,Loose(Spot.X,Spot.Y));},High?Sky:-Sky);
            }
            // Five lozenges lie along the border on top, and below there is one to every tongue.
            for(int K=0;K<5;++K)
            {
                const double T0=High?Belt:Under-.003,X0=High?Across(.35*(K-2),Belt):.8*(.4*K-.8)*Reach*T0;
                const double Tall=High?15.:9.6,Broad=High?10.:6.2;
                const double Spots[4][2]={{T0-Tall/Length,X0},{T0,X0+Broad},{T0+Tall/Length,X0},{T0,X0-Broad}};
                auto Point=[&](int I){return Felt(Spots[I][0],Spots[I][1],1.3);};
                const V Facing=(Point(1)-Point(0))^(Point(2)-Point(0));
                const bool Turned=(Facing|Sky)*(High?1.:-1.)<0.;
                const int Start=Cloth.P.Num();
                Cloth.Quad(Kit.At(Point(0)),Kit.At(Point(Turned?3:1)),Kit.At(Point(2)),Kit.At(Point(Turned?1:3)),High?Linen:K%2?Stripe:Lining);
                for(int I=0;I<4;++I)
                {
                    const int From=Turned?(4-I)%4:I;
                    Cloth.UV[Start+I]=FVector2D(Loose(Spots[From][0],Spots[From][1]),0.);
                }
            }
        }

        // Ropes, laces and the tassels between them. The corners of the lining hang from them too.
        // A lace is only a flat strip of the cloth, which is seen from either side.
        for(const double Side:{-1.,1.})
        {
            const V Cable=(Side<0.?Left:Right)-Peak;
            Strand(Rig,Peak+Cable*.004,Peak+Cable,0.,1.5,Hemp,1,5);
            for(int K=1;K<=Ties;++K)
            {
                const double T=FMath::Lerp(Nose,Tail,double(K)/Ties);
                const V Eye=On(T,Side*(Brim(T)-1.));
                for(const double Off:{-.0045,.0045})
                {
                    const V Knot=Peak+Cable*(T+Off),Broad=((Knot-Eye)^Sky).GetSafeNormal()*.6;
                    Cloth.Quad(Kit.At(Eye-Broad),Kit.At(Eye+Broad),Kit.At(Knot+Broad),Kit.At(Knot-Broad),Sway(Linen,0.));
                }
                if(K%2==1 && K<Ties)
                    Tassel(Cloth,Peak+Cable*T-Lift(1.2),14.+3.*sin(2.7*K+Side+Seed),K%4==1?Lining:Stripe,Linen,0.);
            }
            Strand(Rig,Below(Side<0.?0:4*Tongues,0.),Peak+Cable*(Under-.012),0.,.7,Hemp);
        }
        // The foot is made fast to a planed beam on the wall, with a strap for every seam.
        Planed(Id,V(Left.X-9.,Left.Y-3.,Left.Z-4.),V(Right.X+9.,450,Left.Z+5.),0,2.,Lit(Cedar,.86),Cedar,true);
        for(const double Q:Seams)
        {
            const V Eye=Place(Q,Tail,0.),End=Eye+Long*((Left.Y-2.6-Eye.Y)/Long.Y);
            Strand(Rig,Eye-Long*.002,End,0.,.6,Linen);
            Trim(Id,V(End.X-1.1,Left.Y-3.5,Left.Z-4.5),V(End.X+1.1,450,Left.Z+5.5),Hemp);
        }
        for(const int I:{0,7,13,20})
        {
            const V Eye=Below(I,1.);
            Strand(Rig,Eye,V(Eye.X+.025*Long.X,Left.Y-1.4,Left.Z-3.8),0.,.6,Linen);
        }
        for(const double X:{Left.X-7.,Right.X+7.})Tassel(Cloth,V(X,Left.Y+1.,Left.Z-3.7),26.,Stripe,Linen,0.,true);

        // The point is lashed from ring to ring, and the first of them hangs in the wall.
        const FSide Wall(Hook,Peak.X>Hook.X?0.:UE_DOUBLE_PI);
        const Tone Dull=Lit(Brass,.6);
        Spun(Id,Wall(-.3,0,0),{{0.,5.6,Dull},{1.4,5.2,Brass},{2.2,3.,Brass},{3.4,1.7,Dull},{6.,1.6,Brass},{6.7,0.,Gleam(Brass,.3)}},9,1.,Wall.Turn*Outward());
        Rig.Hoop(Kit.At(Wall(7.6,0,0)),4.4,1.1,Brass,10,4,Kit.Turn(FQuat(V::ForwardVector,Quarter)));
        Rig.Hoop(Kit.At(Peak),4.2,1.1,Brass,10,4,Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Sky)));
        const V Ring=Wall(11.6,0,0),Haul=Peak-Ring,Tow=Haul.GetSafeNormal(),Beside=(Tow^V::UpVector).GetSafeNormal();
        for(const double S:{-1.,0.,1.})Strand(Rig,Ring+Beside*S,Peak-Tow*4.+Beside*(1.4*S),0.,.85,S==0.?Lit(Hemp,.8):Hemp,1,4);
        Strand(Rig,Ring+Haul*.26,Ring+Haul*.42,0.,2.2,Lit(Hemp,.7),1,6);
        Strand(Rig,Peak+Fore*4.,On(Nose+.004,0.),0.,1.1,Hemp,1,4);
    }

    // Blades that rise from one root. Each is a channel with a deep rib, and as ever one
    // of its margins is paler than the other. It closes to a single corner at either end,
    // and light rolls over the rib from half to half.
    void Agave(int Id,V Foot,double Size)
    {
        if(!Ornate)return;
        // How far along the blade each row lies, and half the breadth there.
        static constexpr double Blade[][2]={{.1,.072},{.25,.124},{.44,.136},{.64,.108},{.83,.06}};
        constexpr int Rows=UE_ARRAY_COUNT(Blade);
        auto& Mesh=Kit.Art(Id);
        for(int K=0;K<8;++K)
        {
            // No two of them lean aside alike.
            const double A=K*2.399,Pitch=K<5?.6:1.15,Droop=K<5?.26:.08,Stray=.07*sin(3.7*K+Foot.X);
            const V Ray=Compass(A)*cos(Pitch)+Lift(sin(Pitch)),Flank=Compass(A+Quarter),Up=Ray^Flank;
            const int First=Mesh.P.Num(),Start=Mesh.I.Num();
            auto Put=[&](double T,double Half,int I)
            {
                const double E=I-1.;
                const V Rib=Foot+Ray*(Size*T)+Lift(Size*Droop*T*(.6-T))+Flank*(Size*Stray*T*T);
                Mesh.Vertex(Kit.At(Rib+(Flank*E+Up*(.42*FMath::Abs(E)))*(Size*Half)),V::UpVector,
                    Lit(Blend(Frond,Shoot,.45*I+.4*T*T),(I==1?.8:1.)*(.42+.58*FMath::Min(1.,1.9*T))));
            };
            Put(0.,0.,1);
            for(const auto& Row:Blade)for(int I=0;I<3;++I)Put(Row[0],Row[1],I);
            Put(1.,0.,1);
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

    // Somebody has stopped at the well on the side of the gate. A striped cloth lies over the
    // rim with a ewer on it, and a cup and a bowl of pomegranates stand beside. All of it is on
    // the coping, out of everybody's way.
    void Still(int Id,V Well)
    {
        if(!Ornate)return;
        // Along the cloth: how far out it lies, how high, and its light. It clears the worn edge
        // of the stone and hangs free of the wall under it.
        static constexpr double Path[][3]={{109.6,52.6,.84},{118.,52.9,1.},{127.,52.9,1.},{133.,52.7,1.04},{136.5,50.2,1.06},{137.3,46.,.98},{137.4,39.,.95},
            {137.7,31.,.93},{138.4,23.4,.88}};
        // Across it, line by line, with the dye that each stripe has between two of them.
        static constexpr double Lines[][2]={{-48.,0.},{-44.,0.},{-44.,1.},{-40.8,1.},{-40.8,0.},{-34.6,0.},{-34.6,2.},{-28.4,2.},{-28.4,0.},{-22.2,0.},{-22.2,1.},{-19.,1.},
            {-19.,0.},{-15.,0.}};
        constexpr int Rows=int(UE_ARRAY_COUNT(Lines))-1,Cols=int(UE_ARRAY_COUNT(Path))-1;
        const Tone Dyes[]={Blend(Hemp,Coral,1.),Blend(Hemp,Linen,1.),Blend(Hemp,Saffron,1.)};
        Weave(Kit.Art(Id),Rows,Cols,[&](int J,int K)
            {
                // Its two hems lie down on the stone.
                const double Y=Lines[J][0],Free=FMath::Clamp((50.-Path[K][1])/27.,0.,1.),Hem=J%Rows?0.:.6*(1.-Free);
                return Well+V(Path[K][0]+1.1*Free*sin(.33*Y+1.),Y+.8*Free*sin(.2*Y),Path[K][1]+.7*Free*sin(.4*Y)-Hem);
            },
            [&](int J,int K){return Lit(Dyes[int(Lines[J][1])],Path[K][2]);},V(1,0,1));
        Fringe(Id,Well+V(138.7,-31.5,23.8),-V::UpVector,V::RightVector,16.6,11,6.,Linen);

        const Tone Deep=Lit(Brass,.55),Shade=Lit(Brass,.78),Bright=Gleam(Brass,.3);
        const V Ewer=Well+V(121,-31,52.8),Lip=Compass(-.9),Flank=Compass(-.9+Quarter);
        Spun(Id,Ewer,{{0.,4.5,Deep},{.7,5.2,Brass},{1.8,4.5,Shade},{3.2,3.,Deep},{4.6,3.7,Shade},{7.8,7.,Brass},{11.6,8.6,Brass},{14.8,8.3,Gleam(Brass,.1)},{17.8,6.4,Bright},
            {19.8,4.,Shade},{21.4,2.9,Deep},{25.4,3.1,Brass},{28.,4.4,Gleam(Brass)},{28.9,4.2,Bright},{28.2,3.3,Shade},{26.,2.5,Dusk},{26.,0.,Dusk}},11);
        TArray<FGirth,TInlineAllocator<16>> Beak,Grip;
        Beak.Add({Ewer+Lip*6.4+Lift(8.6),2.5,2.5,Shade});
        Beak.Add({Ewer+Lip*10.8+Lift(11.4),1.7,1.7,Brass});
        Beak.Add({Ewer+Lip*13.2+Lift(16.8),1.25,1.25,Brass});
        Beak.Add({Ewer+Lip*15.+Lift(21.8),1.1,1.1,Brass});
        Beak.Add({Ewer+Lip*17.4+Lift(23.8),1.3,1.1,Bright});
        Beak.Add({Ewer+Lip*17.8+Lift(23.6),0.,0.,Dusk});
        Grown(Kit.Art(Id),Beak,Flank,6);
        Grip.Add({Ewer-Lip*3.+Lift(26.2),.9,.9,Shade});
        Grip.Add({Ewer-Lip*8.4+Lift(27.4),1.,1.1,Brass});
        Grip.Add({Ewer-Lip*12.+Lift(22.6),1.,1.1,Brass});
        Grip.Add({Ewer-Lip*11.+Lift(16.4),.9,1.,Brass});
        Grip.Add({Ewer-Lip*7.8+Lift(12.4),.8,.8,Shade});
        Grown(Kit.Art(Id),Grip,Flank,5);

        Spun(Id,Well+V(122,-6.4,52),{{0.,3.6,Lit(Cream,.5)},{.9,4.2,Lit(Cream,.7)},{4.2,6.2,Cream},{7.6,6.6,Gleam(Rose,.3)},{7.2,5.8,Cream},{5.4,5.4,Lit(Cream,.7)},
            {5.4,5.4,Lit(Umber,.6)},{5.4,0.,Lit(Umber,.4)}},12);

        const V Bowl=Well+V(120.4,25,52);
        Spun(Id,Bowl,{{0.,4.3,Lit(Lagoon,.45)},{1.,4.8,Lit(Lagoon,.7)},{2.,4.3,Lit(Lagoon,.55)},{3.6,7.,Lit(Lagoon,.8)},{6.4,9.8,Lagoon},{8.6,11.,Gleam(Lagoon,.16)},{9.2,10.6,Cream},
            {8.4,9.8,Lit(Cream,.9)},{5.6,7.8,Lit(Cream,.72)},{4.,5.,Lit(Cream,.55)},{4.,0.,Lit(Cream,.45)}},14);
        // Three of them lie in the bowl and one on top. Each still has its little crown.
        static constexpr double Fruit[][5]={{4.6,.3,9.,4.3,.9},{4.7,2.35,8.8,4.1,-.7},{4.5,4.4,9.1,4.4,.5},{.6,1.2,14.8,4.,.25}};
        for(int K=0;K<4;++K)
        {
            const double (&At)[5]=Fruit[K];
            const V Heart=Bowl+Compass(At[1])*At[0]+Lift(At[2]),Up=(Compass(At[1]+1.1*K)*At[4]+Lift(1.)).GetSafeNormal();
            const Tone Skin(K%2?0xb8322eu:0xd2523cu,.46f);
            Ball(Id,Heart,At[3],Skin,8);
            Spun(Id,Heart+Up*(At[3]-.5),{{0.,.9,Lit(Skin,.7)},{1.7,1.6,Lit(Skin,1.1)},{1.3,.9,Lit(Skin,.6)},{.8,0.,Lit(Skin,.4)}},5,1.,FQuat::FindBetweenNormals(V::UpVector,Up));
        }
        // On the next side somebody sells spice, heaped to a point in two clay bowls.
        const FSide Beside(Well+Compass(Eighth)*120.2+Lift(52),Eighth);
        for(const int K:{0,1})
        {
            const Tone Spice=Lit(Blend(Hemp,K?Coral:Saffron,1.),K?.84:1.);
            Spun(Id,K?Beside(-1.2,15,0):Beside(.8,-13,0),{{0.,4.6,Lit(Rose,.45)},{1.,5.,Lit(Rose,.7)},{3.6,8.2,Lit(Rose,.86)},{6.6,10.2,Rose},{7.4,10.3,Gleam(Rose)},
                {7.6,9.4,Lit(Rose,.8)},{7.2,8.9,Lit(Rose,.6)},{7.2,8.9,Lit(Spice,.8)},{11.6,5.,Spice},{15.2,1.6,Lit(Spice,1.06)},{16.,0.,Lit(Spice,1.1)}},12);
        }
    }

    void Courtyard()
    {
        // The rim is waist high to a crouching player. Four crossed blocks make
        // the eight sides exactly.
        const V Well(90,0,0);
        const int Basin=Panel(Part::Masonry,{},200);
        for(int K=0;K<4;++K)Kit.Block(Basin,Well+Lift(19),V(130,53.85,31),FQuat(V::UpVector,K*Eighth));
        for(int K=0;K<8;++K)
        {
            const FSide F(Well+Compass(K*Eighth)*130.,K*Eighth);
            Plate(Basin,F,0,-53.9,53.9,-12,46,Stone);
            Plate(Basin,F,.8,-46,46,6,38,K%2?Indigo:Violet);
            Star(Basin,F,1.5,0,22,14,Cream);
        }
        // The coping is cut to the same plan. Its arrises are worn off, and it is damp within.
        Dressed(Basin,Well,{{43,138,Lit(Cream,.56)},{43.4,147,Lit(Cream,.7)},{43.4,147,Lit(Cream,.88)},{49.2,147,Cream},{52,143.6,Lit(Cream,1.05)},
            {52,117,Lit(Cream,.9)},{49.4,114,Lit(Cream,.72)},{49.4,114,Lagoon},{40,114,Lit(Lagoon,.55)}});
        // How far out each ring of the water lies, how high, and how pale it is or how deep.
        // It meets all eight sides, and it is pale again where the wheel stirs it.
        static constexpr double Ripple[][3]={{1.,0.,.3},{.85,-.3,.1},{.69,.3,-.3},{.52,-.3,-.5},{.35,.3,-.3},{.17,-.2,.16},{0.,.1,.3}};
        if(Ornate)Weave(Kit.Art(Basin),6,16,[&](int J,int K)
            {
                return Well+Compass(-K*Tau/16.)*((K%2?115.:106.2)*Ripple[J][0])+Lift(47.+Ripple[J][1]);
            },
            [&](int J,int)
            {
                const double Pale=Ripple[J][2];
                return Pale<0.?Lit(Water,1.+Pale):Gleam(Water,Pale);
            });
        Still(Basin,Well);

        // The noria lifts water in clay jars. It faces the gate, where it also
        // breaks the long view through to the hall.
        const int Noria=Panel(Part::Timber,{Basin},110);
        const FSide Mill(Well+Lift(146),0.);
        for(const double X:{-40.,40.})
        {
            Mass(Noria,Well+V(X-6.,-9,40),Well+V(X+6.,9,164),Cedar);
            Hewn(Noria,Well+V(X-8.,-12,156),Well+V(X+8.,12,168),2.6,15,63,Lit(Brass,.72),Gleam(Brass,.12));
        }
        for(const int K:{0,1})Kit.Block(Noria,Mill.Foot,V(13,70,70),FQuat(V::ForwardVector,K*Eighth));
        // Boards on both sides, and between them two tyres of glaze that round off to meet them.
        const FQuat Axle=Mill.Turn*Outward();
        const Tone Meet=Lit(Lagoon,.6),Tyre=Gleam(Lagoon,.16),Shade=Lit(Lagoon,.8);
        Disc(Noria,Mill,V(11.5,0,0),0,0,95.8,84.2,Cedar,24);
        Disc(Noria,Mill,V(-11.5,0,0),0,0,84.2,95.8,Cedar,24);
        Thrown(Noria,Mill.Foot,{{-11.5,95.8,Meet},{-9.2,98,Tyre},{9.2,98,Tyre},{11.5,95.8,Meet}},24,1.,Axle);
        Thrown(Noria,Mill.Foot,{{11.5,84.2,Meet},{9.2,82,Shade},{-9.2,82,Shade},{-11.5,84.2,Meet}},24,1.,Axle);
        // The axle turns in the posts on two round caps, and the nave swells round the spokes.
        Pole(Noria,Mill(-46,0,0),Mill(46,0,0),5,Brass,10);
        Thrown(Noria,Mill.Foot,{{-17,4.4,Lit(Brass,.5)},{-16.4,11.5,Lit(Brass,.8)},{-13.6,15.2,Brass},{-12,17.4,Gleam(Brass)},
            {12,17.4,Gleam(Brass)},{13.6,15.2,Brass},{16.4,11.5,Lit(Brass,.8)},{17,4.4,Lit(Brass,.5)}},16,1.,Axle);
        Thrown(Noria,Mill.Foot,{{45.5,8.4,Lit(Brass,.6)},{48,8,Brass},{50,5,Gleam(Brass)},{50.7,0,Gleam(Brass,.3)}},12,1.,Axle);
        Thrown(Noria,Mill.Foot,{{-50.7,0,Gleam(Brass,.3)},{-50,5,Gleam(Brass)},{-48,8,Brass},{-45.5,8.4,Lit(Brass,.6)}},12,1.,Axle);
        for(int K=0;Ornate && K<4;++K)Kit.Box(Noria,Mill.Foot,V(4,90,4),Wood,FQuat(V::ForwardVector,K*Eighth));
        // Paddles stand off the rim between the jars. The lowest ones reach the water.
        for(int K=0;Ornate && K<16;++K)
        {
            const FQuat Spoke(V::ForwardVector,(K+.5)*Eighth*.5);
            Kit.Box(Noria,Mill.Foot+Spoke.GetAxisY()*99.6,V(12.4,4.2,1.5),Cedar,Spoke);
        }
        for(int K=0;K<8;++K)
        {
            const double A=(K+.5)*Eighth;
            Jar(Noria,Mill(0,cos(A)*96.,sin(A)*96.-13.),27,13,Rose,Umber);
        }

        Sail(HallUpper[0],LoftCourt[0],V(-420,-436,644),V(-398,-428,636),V(-26,436,615),V(262,436,615),Saffron,Coral,.5,8101);
        Sail(View[0],LoftCourt[1],V(600,-436,644),V(578,-428,636),V(296,436,615),V(584,436,615),Coral,Violet,.6,8102);

        for(const int K:{0,1})
        {
            const V Spot(K?-80.:260.,K?407.:-407.,0);
            const int Id=Panel(Part::Prop);
            Mass(Id,Spot+V(-36,-36,-10),Spot+V(36,36,46),Stone);
            Trim(Id,Spot+V(-39,-39,46),Spot+V(39,37,52),Indigo);
            // The earth is banked up round the root.
            if(Ornate)Weave(Kit.Art(Id),4,4,[&](int J,int I)
                {
                    static constexpr double Share[]={-1.,-.56,0.,.56,1.};
                    const double X=Share[I],Y=Share[J];
                    return Spot+V(32.*X,32.*Y,52.7+3.2*(1.-X*X)*(1.-Y*Y));
                },
                [&](int J,int I){return Lit(Dusk,J%4==0 || I%4==0?.8:1.);},Lift(1.));
            Agave(Id,Spot+Lift(50),62);
        }

        // The hall belongs to the wayfinders, and so does this sphere.
        const V Heart(-800,0,0);
        const int Sphere=Panel(Part::Prop,{},140);
        Stop(Sphere,Heart+V(-34,-34,-10),Heart+V(34,34,64));
        Stop(Sphere,Heart+V(-42,-42,64),Heart+V(42,42,184));
        Dressed(Sphere,Heart,{{-10,48,Lit(Umber,.6)},{11.8,46.2,Umber},{14,43.8,Gleam(Umber)},{14,35.7,Lit(Umber,.76)},{14,35.7,Lit(Stone,.66)},{24,34.9,Stone},
            {53,32.2,Stone},{53,32.2,Lit(Indigo,.6)},{56,41,Lit(Indigo,.8)},{57,42,Indigo},{62.6,42,Indigo},{64,40.2,Gleam(Indigo)},{64,10,Indigo}});
        // The meridian rests in a saddle, and the globe turns on a rod with a bead at each end.
        Thrown(Sphere,Heart,{{64,14.6,Lit(Brass,.55)},{66,14.6,Brass},{67.6,12.2,Gleam(Brass)},{69.8,7.6,Lit(Brass,.8)},{74.5,6.2,Brass},{78.6,7.8,Gleam(Brass)},
            {79.2,6.4,Brass},{77,0,Lit(Brass,.6)}},14);
        Ball(Sphere,Heart+Lift(134),20,Lagoon,20);
        if(Ornate)
        {
            // People stand right beside the rings, so their section is properly round.
            const V Eye=Kit.At(Heart+Lift(134));
            auto& Mesh=Kit.Art(Sphere);
            Mesh.Hoop(Eye,60,3.4,Brass,32,8,Kit.Turn(FQuat(V::ForwardVector,Quarter)));
            Mesh.Hoop(Eye,55,2.8,Brass,32,7,Kit.Turn(FQuat(V::ForwardVector,.41)));
            Mesh.Hoop(Eye,50,2.6,Coral,32,7,Kit.Turn(FQuat(V::RightVector,1.1)));
            const V Pivot=V(sin(.41),0.,cos(.41))*66.;
            Pole(Sphere,Heart+Lift(134)-Pivot,Heart+Lift(134)+Pivot,2,Brass,8);
            for(const double S:{-1.,1.})Ball(Sphere,Heart+Lift(134)+Pivot*S,4.2,Brass,10);
        }

        // Oil and dates under the terrace, bales and rolled carpets in the loggia.
        const int Stores=Panel(Part::Prop);
        Stop(Stores,V(853,-889,-10),V(961,-833,70));
        Stop(Stores,V(882,-833,-10),V(963,-775,50));
        Jar(Stores,V(882,-860,0),84,31,Indigo,Brass);
        Jar(Stores,V(938,-866,0),66,25,Rose,Umber);
        Jar(Stores,V(904,-797,0),56,24,Lagoon,Cream);
        Jar(Stores,V(948,-808,0),42,17,Rose,Cream);

        const int Cargo=Panel(Part::Prop,{},130);
        Stop(Cargo,V(196,792,-10),V(324,896,82));
        Stop(Cargo,V(216,808,82),V(304,890,124));
        Stop(Cargo,V(243,808,124),V(277,890,148));
        Bale(Cargo,V(228.5,844,38.5),Linen);
        Bale(Cargo,V(291.5,844,38.5),Umber);
        // A roll is one skin, from the core at one end to the core at the other. Two cords bite
        // into the pile, and it swells between them.
        static constexpr double Rolls[][3]={{237,103,22},{283,103,22},{260,132,18}};
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,V::RightVector);
        for(int K=0;K<3;++K)
        {
            // Carpets are wool, whatever glaze lends them its colour. They only get lighter or
            // darker, never paler, since footsteps know a dyed cloth by its hue.
            const double R=Rolls[K][2];
            const Tone Dye=K==0?Coral:K==1?Blend(Linen,Indigo,1.):Saffron,Tie=K==2?Coral:Saffron;
            const Tone Edge=Lit(Dye,.66),Wear=Lit(Dye,1.1),Pile=Lit(Linen,.8),Bite=Lit(Dye,.88),Strand=Lit(Tie,.6);
            const V Mid(Rolls[K][0],849,Rolls[K][1]);
            Spun(Cargo,Mid,{{-41.4,0,Cedar},{-42,.24*R,Cedar},{-42,.24*R,Linen},{-41.6,.62*R,Pile},{-41.6,.62*R,Edge},{-41,.9*R,Edge},{-38.4,R,Wear},
                {-20.6,.96*R,Bite},{0,1.025*R,Dye},{20.6,.96*R,Bite},
                {38.4,R,Wear},{41,.9*R,Edge},{41.6,.62*R,Edge},{41.6,.62*R,Pile},{42,.24*R,Linen},{42,.24*R,Cedar},{41.4,0,Cedar}},14,.66,Lie);
            for(const double Y:{-20.6,20.6})Spun(Cargo,Mid,{{Y-2.8,.94*R,Strand},{Y,R+1.5,Tie},{Y+2.8,.94*R,Strand}},14,.66,Lie);
        }
    }

    // A stuffed bale that two straps draw in. It is one skin from end to end, and the
    // straps are only paint and a little relief on it.
    void Bale(int Id,V Middle,Tone Dye)
    {
        if(!Ornate)return;
        // From an end to the middle: how far out each row lies, its girth, and its light. The
        // rows of a strap are marked with a minus.
        static constexpr double Rows[][3]={{49.4,0.,.72},{50.,.8,.74},{46.6,.975,.9},{36.,1.,1.},{25.4,.94,.55},
            {25.4,.94,-.6},{25.,.968,-1.},{18.,.968,-1.},{17.6,.94,-.6},{17.6,.94,.55},{0.,1.,1.}};
        static constexpr double Corners[][2]={{.61,1.2},{.785,1.33},{.96,1.2}};
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Weave(Mesh,20,12,[&](int J,int K)
            {
                const auto& Row=Rows[J<11?J:20-J];
                const double A=K/3*Quarter+Corners[K%3][0],Out=Row[1]*Corners[K%3][1];
                return Middle+V(cos(A)*Out*31.,J<11?-Row[0]:Row[0],sin(A)*Out*43.2);
            },
            [&](int J,int)
            {
                const double Light=Rows[J<11?J:20-J][2];
                return Lit(Light<0.?Cedar:Dye,FMath::Abs(Light));
            });
        Weather(Mesh,First,.66);
    }

    // Two date palms frame the portal. They lean toward the path, and no frond
    // reaches a wall. Fronds are cloth and carry no collider.
    void DatePalm(V Foot,double Tall,double Bearing,int Seed)
    {
        const int Id=Panel(Part::Timber,{},150);
        const V Aim=Compass(Bearing);
        auto Stem=[&](double T){return Foot+Aim*(Tall*.2*T*T)+Lift(Tall*T);};
        for(int K=0;K<4;++K)
        {
            const V A=K?Stem(K*.25):Foot-Lift(14),B=Stem((K+1)*.25);
            Kit.Block(Id,(A+B)*.5,V(15.-1.5*K,15.-1.5*K,(B-A).Size()*.5),FQuat::FindBetweenNormals(V::UpVector,(B-A).GetSafeNormal()));
        }
        if(!Ornate)return;
        // The mason takes turned work under cloth for a palm and lays no grain on it, so
        // nothing on this trunk may be a flat facet.
        auto& Bole=Kit.Art(Id);
        const V Flank(-Aim.Y,Aim.X,0.),Crown=Stem(1.);
        auto Upward=[&](double T){return (Aim*(.4*T)+Lift(1.)).GetSafeNormal();};
        // The seats of old leaves lap up the trunk, four round lobes to a ring. People pass the
        // low rings at arm's length and see the last one from the terrace. Those swell out of a
        // dark foot and roll over at the lip. The rings between them only flare.
        struct FSeat{int Ring;double Rise,Swell,Jut;int Coat;};
        const int Rings=FMath::RoundToInt(Tall/50.);
        TArray<FSeat,TInlineAllocator<40>> Seats;
        for(int K=0;K<Rings;++K)
        {
            Seats.Add({K,0.,.87,1.,0});
            if(K>3 && K<Rings-1)
            {
                Seats.Add({K,.95,1.12,1.,2});
                continue;
            }
            // The last one stops short of the fronds.
            const double Full=K<Rings-1?1.:.88;
            Seats.Add({K,.4*Full,1.05,.3,1});
            Seats.Add({K,.86*Full,1.13,.8,2});
            Seats.Add({K,.965*Full,1.045,1.,3});
        }
        Seats.Add({Rings-1,.9,.6,1.,0});
        // A lobe stands over the gap between two of the ring below, and the foot of a ring
        // follows the lip that it rises from.
        auto Lobe=[&](int J,int K)
        {
            static constexpr double Outline[]={-1.,.5,.8,.5};
            return Outline[(K+2*Seats[J].Ring+(Seats[J].Rise>0.?0:2))%4];
        };
        constexpr int Around=16;
        Weave(Bole,Seats.Num()-1,Around,[&](int J,int K)
            {
                const FSeat& Seat=Seats[J];
                const double T=FMath::Lerp(-14./Tall,1.,(Seat.Ring+Seat.Rise)/Rings),A=K*Tau/Around;
                // It is stout at the root, and swells once more to carry the crown.
                const double Head=FMath::Max(0.,3.6*T-2.6),Out=Lobe(J,K)*Seat.Jut*(1.+.6*Head);
                const double R=(18.4-7.*T+7.*FMath::Exp(-11.*T)+3.6*Head*Head)*(Seat.Swell+.06*Out);
                const V Up=Upward(T);
                return Stem(T)+Flank*(cos(A)*R)+(Flank^Up)*(sin(A)*R)+Up*(5.2*Out);
            },
            [&](int J,int K)
            {
                const FSeat& Seat=Seats[J];
                const double T=(Seat.Ring+Seat.Rise)/Rings;
                const Tone Bark=Seat.Coat==0?Lit(Umber,.4):Seat.Coat==1?Blend(Umber,Cedar,.6):Blend(Cedar,Clay,.2*Seat.Coat+.2*Lobe(J,K));
                return Lit(Blend(Bark,Shoot,FMath::Clamp(2.*T-1.7,0.,.3)),.8+.3*T);
            });
        // The heart of the crown closes the trunk. A new frond stands furled in it.
        Thrown(Id,Crown,{{-18,10.5,Lit(Umber,.45)},{-5,15,Cedar},{6,14.5,Blend(Cedar,Shoot,.45)},{18,8.4,Blend(Shoot,Saffron,.3)},
            {31,4.2,Shoot},{44,3,Shoot},{58,0,Gleam(Shoot,.3)}},10,1.,FQuat::FindBetweenNormals(V::UpVector,Upward(1.)));
        for(int K=0;K<4;++K)
        {
            // Dates hang between the low fronds and clear of the trunk. It leans in under one
            // side of the crown, so there they reach out farther.
            const double Turn=Bearing+.46+1.6*K;
            const V Ray=Compass(Turn);
            const double Out=31.+9.*FMath::Max(0.,-(Ray|Aim));
            const V Bunch=Crown+Ray*Out-Lift(31.);
            const Tone Ripe=K%2?Saffron:Coral,Gap=Lit(Blend(Ripe,Umber,.5),.38);
            TArray<FGirth,TInlineAllocator<16>> Stalk;
            Stalk.Add({Crown+Ray*9.+Lift(3.),3.,2.6,Cedar});
            Stalk.Add({Crown+Ray*18.+Lift(8.5),2.4,2.,Saffron});
            Stalk.Add({Crown+Ray*(Out-4.5)+Lift(6.),2.1,1.9,Saffron});
            Stalk.Add({Crown+Ray*(Out-.4)-Lift(3.),1.9,1.8,Saffron});
            Stalk.Add({Bunch+Lift(13.),1.6,1.6,Blend(Saffron,Shoot,.4)});
            Grown(Bole,Stalk,Compass(Turn+Quarter),4);
            // Every other corner of a bunch is a date. The ones between lie in its shade.
            Weave(Bole,6,8,[&](int J,int I)
                {
                    const double B=UE_DOUBLE_PI*(J/6.-.5),R=9.4*cos(B)*(1.+.16*sin(B))*((J+I)%2?1.14:.9);
                    return Bunch+Compass(-I*Tau/8.)*R+Lift(18.*sin(B));
                },
                [&](int J,int I){return Lit((J+I)%2?Ripe:Gap,.8+.05*J);});
        }
        // Growth only. A stream of its own keeps the kiln colours where they are.
        FRandomStream Sap(Seed);
        auto& Plume=Kit.Ribbon(Id);
        for(int J=0;J<13;++J)
        {
            // The first are the oldest and hang out low. Each one after them stands a little higher.
            const V Ray=Compass(Bearing+J*2.399),Across(-Ray.Y,Ray.X,0.);
            const bool Low=J<8;
            const double Long=Sap.FRandRange(196.f,236.f),Far=Low?1.:1.1-.03*J,Soar=Low?.42+.04*J:.45+.06*J,Sag=Low?.92:1.02;
            // A frond bends down ever faster toward its tip. On the way it swings to one side,
            // and its blade rolls over with it.
            const double Swing=.13*sin(5.1*J+Bearing),Roll=3.2*Swing;
            auto Spine=[&](double T){return Crown+(Ray*(Far*T)+Across*(Swing*T*T)+Lift(T*(Soar-Sag*T*(.6+.4*T))))*Long;};
            auto Onward=[&](double T){return (Ray*Far+Across*(2.*Swing*T)+Lift(Soar-1.2*Sag*T*(1.+T))).GetSafeNormal();};
            // The way out of the rib and along the blade, on the side of Across.
            auto Aside=[&](double T)
            {
                const V Ahead=Onward(T),Level=(V::UpVector^Ahead).GetSafeNormal();
                return Level*cos(Roll*T)-(Ahead^Level)*sin(Roll*T);
            };
            auto Loose=[](double T){return .55*T*T;};
            // How far out each section of the rib lies, and half its breadth and depth. They stand
            // closer where it bends more, so that it never dips under the blade.
            static constexpr double Sections[][3]={{.03,6.4,4.4},{.11,4.1,3.2},{.27,3.,2.5},{.44,2.3,2.},{.58,1.8,1.7},{.7,1.4,1.4},{.8,1.1,1.1},
                {.88,.8,.9},{.95,0.,0.}};
            TArray<FGirth,TInlineAllocator<16>> Rib;
            for(const auto& Row:Sections)
                Rib.Add({Spine(Row[0]),Row[1],Row[2],Sway(Row[0]<.1?Cedar:Blend(Shoot,Saffron,.5-.4*Row[0]),Loose(Row[0]))});
            Grown(Plume,Rib,Across,3);
            // Old fronds hang out deep and warm, and the young ones stand up fresh.
            const double Young=J/12.;
            const Tone Fresh=Blend(Blend(Shoot,Saffron,.26),Gleam(Shoot),Young);
            constexpr int Leaflets=12;
            // The rib is bare at its foot. From there they sit along it, closest toward the tip.
            auto Node=[](double U){return .12+.78*U*(.7+U*(1.1-.8*U));};
            for(const double E:{-1.,1.})
            {
                // One half of every frond is paler than the other.
                const Tone Blade=Blend(Frond,Shoot,(E>0.?.48:.05)+.24*Young),Point=Blend(Blade,Fresh,E>0.?.9:.6),Middle=Blend(Blade,Point,.4);
                for(int K=0;K<Leaflets;++K)
                {
                    // The two halves take turns along the rib. A leaflet is a lance that rises from
                    // it, sweeps toward the tip and hangs to a fine point, some more than others.
                    // The points keep to the outline of one long blade.
                    const double U=K+(E>0.?.5:0.),T0=Node(U/(Leaflets+.5)),T1=Node((U+1.)/(Leaflets+.5)),Mid=(T0+T1)*.5;
                    const double Reach=Long*.21*sin(UE_DOUBLE_PI*(.12+.87*Mid)),Rake=.02+.42*(1.-Mid)*(.15+Mid);
                    const double Stray=sin(2.7*K+1.9*J+E),Hang=.69+.1*Stray;
                    const int First=Plume.P.Num();
                    // All of a half lie on one form, so the light passes from each to the next. The
                    // margins roll back a little, for a round light across it.
                    auto Put=[&](double S,double Margin,const Tone& Dye)
                    {
                        const double T=Mid+Rake*S*(.45+.55*S)+Margin*(T1-T0);
                        const V Ahead=Onward(T),Side=Aside(T),Above=Ahead^Side;
                        const V Where=Spine(T)+(Side*(E*S)+Above*(.24*S)-Lift(Hang*S*S))*Reach;
                        const V Facing=(Ahead^(Side+(Above*.24-Lift(2.*Hang*S))*E)).GetSafeNormal()+Ahead*(1.3*Margin);
                        Plume.Vertex(Kit.At(Where),Kit.Heading.RotateVector(Facing.GetSafeNormal()),Sway(Lit(Dye,1.+.1*Stray),Loose(T)+.12*S*S));
                    };
                    const Tone Root=Lit(Blade,.48+.24*Mid);
                    Put(0.,-.39,Root);
                    Put(0.,.39,Root);
                    Put(.38,-.45,Blade);
                    Put(.38,.45,Blade);
                    Put(.74,-.29,Middle);
                    Put(.74,.29,Middle);
                    Put(1.,0.,Point);
                    for(const int A:{First,First+2})
                    {
                        Stitch(Plume,A,A+2,A+3);
                        Stitch(Plume,A,A+3,A+1);
                    }
                    Stitch(Plume,First+4,First+6,First+5);
                }
            }
            // One last leaflet carries the rib on into a point.
            static constexpr double Spear[][2]={{.88,0.},{.93,3.2},{.967,2.3},{1.,0.}};
            const int Last=Plume.P.Num();
            for(int K=0;K<6;++K)
            {
                const double* Row=Spear[(K+1)/2];
                const double T=Row[0],Wide=K%2?-Row[1]:Row[1];
                const V Side=Aside(T),Facing=(Onward(T)^Side)+Side*(.15*Wide);
                Plume.Vertex(Kit.At(Spine(T)+Side*Wide),Kit.Heading.RotateVector(Facing.GetSafeNormal()),
                    Sway(Blend(Blend(Frond,Shoot,.4),Fresh,8.*T-7.),Loose(T)));
            }
            Stitch(Plume,Last,Last+1,Last+2);
            Stitch(Plume,Last+1,Last+3,Last+4);
            Stitch(Plume,Last+1,Last+4,Last+2);
            Stitch(Plume,Last+3,Last+5,Last+4);
        }
    }

    // ---- Where the house meets the desert. All of it is art on the buried footing, which
    // nobody can break. It follows the terrain and has no collider, so it stays low. Only
    // against a wall does it come over the ankle, and nowhere on a way that people walk.

    // The ground at a place in the plan, over the level of the court.
    double Ground(double X,double Y) const
    {
        const V World=Kit.At(V(X,Y,0.));
        return FNightLandscape::Height(World.X,World.Y)-Kit.Origin.Z;
    }
    // The sand there in the paint of the terrain, in more light or in less.
    Tone Dune(V Spot,double Light) const
    {
        Tone Earth(NightReach::Climate(FVector2D(Kit.At(Spot))).Paint,.95f);
        Earth.Color.A=0.f;
        return Lit(Earth,Light);
    }
    // What feet and shade have made of it, by Trodden from none to all.
    Tone Dune(V Spot,double Light,double Trodden) const
    {
        Tone Earth=Blend(Dune(Spot,Light),Lit(Umber,.6*Light),Trodden);
        Earth.Color.A=0.f;
        return Earth;
    }
    // The way that the wind blows on this island, turned into the plan of the house.
    V Gale() const {return Kit.Heading.UnrotateVector(V(.912,.41,0.));}

    // Sand that the wind has laid against a wall, from S0 to S1 along it. It climbs to High and
    // runs out to Reach, more where the wind falls straight on the wall and less in its lee. A
    // scour lies behind the brow, the brow is sharp, and the long face runs out hollow into
    // the ground. Its back stands within the wall, so that it is closed on the day the wall
    // is shot away. Step is how far the foot of the wall stands out.
    void Drift(const FSide& F,double S0,double S1,double High,double Reach,int Seed,double Step=6.)
    {
        if(!Ornate)return;
        // Line by line from the back to the toe: its place, where one is the brow and two the
        // toe, its height by shares of the brow, its light and how trodden it is.
        struct FLine{double Way,Rise,Light,Trodden;};
        static constexpr FLine Lines[]={{0.,0.,.5,.5},{0.,.84,.54,.5},{0.,.84,.6,.44},{.5,.79,.82,.16},{1.,1.,.98,0.},{1.,1.,1.06,0.},{1.2,.7,1.03,0.},
            {1.45,.38,1.,0.},{1.72,.13,.98,0.},{2.,0.,.97,0.}};
        constexpr int Last=int(UE_ARRAY_COUNT(Lines))-1;
        const V Wind=Gale();
        const double Into=-(F.Turn.GetAxisX()|Wind),Past=F.Turn.GetAxisY()|Wind;
        const double Tall=High*(1.+.22*Into),Deep=Reach*(1.+.2*Into),Skew=Past>0.?1.+.5*Past:1./(1.-.5*Past);
        const int Rows=FMath::Max(5,FMath::RoundToInt32((S1-S0)/23.));
        auto On=[&](int J,int K)
        {
            const double T=double(J)/Rows,S=FMath::Lerp(S0,S1,T);
            const double End=FMath::Pow(FMath::Max(0.,sin(UE_DOUBLE_PI*FMath::Pow(T,Skew))),.75);
            const double Brow=Tall*End*(.72+.19*sin(S/43.+Seed)+.09*sin(S/19.+2.*Seed));
            const double Near=Step+.3,Lip=Near+End*(8.+5.*sin(S/51.+3.*Seed));
            const double Toe=Lip+4.+Deep*End*(.74+.19*sin(S/57.+1.7*Seed)+.07*sin(S/25.+Seed)),Place=Lines[K].Way;
            V Spot=F(K==0?-13.:K==1?-2.:Place<=1.?FMath::Lerp(Near,Lip,Place):FMath::Lerp(Lip,Toe,Place-1.),S,0.);
            // It runs out under the ground at either end and all along its toe.
            Spot.Z+=Ground(Spot.X,Spot.Y)+(K==0?-5.:K==Last?-1.7:Brow*Lines[K].Rise-1.7*FMath::Max(0.,1.-Brow/3.));
            return Spot;
        };
        Weave(Kit.Art(Court),Rows,Last,On,[&](int J,int K){return Dune(On(J,K),Lines[K].Light,Lines[K].Trodden);},Lift(1.));
    }
    // In a corner between two walls the wind turns and leaves more behind. Sx and Sy point out
    // of the corner along either wall. The heap is longest there and hollow between them,
    // and its back goes no farther than the stone.
    void Nook(V Corner,double Sx,double Sy,double High,double Reach,int Seed)
    {
        if(!Ornate)return;
        // Bearings off the middle of the corner, in degrees, and the reach by shares.
        static constexpr double Arms[][2]={{50.,.9},{42.,1.},{31.,.78},{18.,.58},{6.,.5},{-6.,.5},{-18.,.58},{-31.,.78},{-42.,1.},{-50.,.9},
            {-70.,0.},{-110.,0.},{-150.,0.},{-190.,0.},{-230.,0.},{-270.,0.},{-290.,0.}};
        // From the toe up to the corner: how far out a ring lies, how high, its light and how
        // trodden it is.
        static constexpr double Rings[][4]={{1.,0.,.97,0.},{.8,.07,.98,0.},{.56,.24,1.03,0.},{.32,.5,1.,.04},{.12,.82,.82,.2},{0.,1.,.6,.4}};
        const V Wind=Gale();
        const double Middle=FMath::Atan2(Sy,Sx);
        auto On=[&](int J,int K)
        {
            const V Way=Compass(Middle+FMath::DegreesToRadians(Arms[K][0]));
            const double Long=Arms[K][1]>0.?Reach*Arms[K][1]*(1.+.16*(Way|Wind)+.08*sin(2.3*K+Seed)):14.;
            V Spot=Corner+Way*(Long*Rings[J][0]);
            Spot.Z=Ground(Spot.X,Spot.Y)+(J?High*Rings[J][1]:-1.7);
            return Spot;
        };
        Weave(Kit.Art(Court),int(UE_ARRAY_COUNT(Rings))-1,int(UE_ARRAY_COUNT(Arms)),On,[&](int J,int K)
            {
                // It darkens along either wall.
                const bool Close=FMath::Abs(Arms[K][0])>40.;
                return Dune(On(J,K),Rings[J][2]*(Close?.84:1.),FMath::Min(.5,Rings[J][3]+(Close?.14:0.)));
            });
    }
    // Sand that creeps in over the edge of a path. F looks away from the paving. The ridge
    // wanders over the border and back, sinks away in places and is steep where the wind
    // drops it. Shift moves all of it, and Thick keeps it from sinking.
    void Verge(const FSide& F,double S0,double S1,double High,double Reach,int Seed,double Shift=0.,double Thick=0.)
    {
        if(!Ornate)return;
        // By shares of the slope on either hand: the place of a line, its height and its light.
        static constexpr double Lines[][3]={{-1.,0.,.97},{-.5,.4,.98},{0.,1.,1.03},{0.,1.,1.03},{.5,.4,.98},{1.,0.,.97}};
        constexpr int Last=int(UE_ARRAY_COUNT(Lines))-1;
        const bool Inward=(F.Turn.GetAxisX()|Gale())<0.;
        const int Rows=FMath::Max(4,FMath::RoundToInt32((S1-S0)/25.));
        auto On=[&](int J,int K)
        {
            const double T=double(J)/Rows,S=FMath::Lerp(S0,S1,T),End=FMath::Sqrt(FMath::Max(0.,sin(UE_DOUBLE_PI*T)));
            const double Full=.56+.3*sin(S/53.+Seed)+.14*sin(S/22.+2.*Seed),Brow=High*End*FMath::Lerp(Full,1.,Thick)-1.;
            const double Body=FMath::Max(0.,Brow),Short=5.+1.7*Body,Long=14.+5.5*Body;
            double Ridge=Shift+Reach*(.1+.58*sin(S/78.+1.7*Seed)+.32*sin(S/33.+Seed));
            // The kind that never sinks closes a path. It has to run out past the last stone, and
            // by no even measure.
            if(Thick>0.)Ridge=FMath::Max(Ridge,9.+6.*(1.+sin(S/29.+2.*Seed))-(Inward?Long:Short));
            V Spot=F(Ridge+Lines[K][0]*((K<3)==Inward?Short:Long),S,0.);
            Spot.Z+=Ground(Spot.X,Spot.Y)+(K%Last?Brow*Lines[K][1]:-1.7);
            return Spot;
        };
        Weave(Kit.Art(Court),Rows,Last,On,[&](int J,int K){return Dune(On(J,K),Lines[K][2]*((K<3)==Inward?.9:1.));},Lift(1.));
    }
    // A little dune on open ground. Its horns run ahead with the wind, one of them farther than
    // the other, and a sharp brow curves from tip to tip.
    void Crescent(V Middle,double Size,double High,int Seed)
    {
        if(!Ornate)return;
        constexpr int Rows=12;
        // From the toe up the long back to the brow, and then down the short face: the share of
        // the way, the height and the light.
        static constexpr double Lines[][3]={{0.,0.,.97},{.36,.32,1.},{.7,.76,1.02},{1.,1.,1.06},{1.,1.,.86},{1.,0.,.84}};
        const V Wind=Gale(),Flank(-Wind.Y,Wind.X,0.);
        const double Lean=.2*sin(1.7*Seed);
        auto On=[&](int J,int K)
        {
            const double U=2.*J/Rows-1.,Arch=1.-U*U,Tall=High*FMath::Pow(Arch,.8);
            const double Brow=Size*(.62+Lean*U)*FMath::Pow(FMath::Abs(U),2.2),Toe=Brow-Size*(.12+.9*Arch);
            V Spot=Middle+Wind*(K<5?FMath::Lerp(Toe,Brow,Lines[K][0]):Brow+1.5*Tall+1.)+Flank*(.82*Size*U*(1.+.5*Lean*U));
            Spot.Z=Ground(Spot.X,Spot.Y)+(K%5?Tall*Lines[K][1]-1.7*FMath::Max(0.,1.-Tall/2.):-1.7);
            return Spot;
        };
        Weave(Kit.Art(Court),Rows,5,On,[&](int J,int K){return Dune(On(J,K),Lines[K][2]);},Lift(1.));
    }
    // Sand heaped round the foot of something. The wind draws it out on the far side.
    void Mound(V Middle,double Reach,double High,int Seed)
    {
        if(!Ornate)return;
        static constexpr double Rings[][4]={{1.,0.,.97,0.},{.76,.18,1.,0.},{.5,.56,1.03,0.},{.28,.9,.86,.16},{0.,1.,.6,.4}};
        constexpr int Cols=14;
        const V Wind=Gale();
        auto On=[&](int J,int K)
        {
            const double A=-K*Tau/Cols;
            const V Way=Compass(A);
            const double Long=Reach*(1.+.12*sin(2.*A+Seed)+.07*sin(3.*A+2.*Seed)+.34*FMath::Max(0.,Way|Wind));
            V Spot=Middle+Way*(Long*Rings[J][0]);
            Spot.Z=Ground(Spot.X,Spot.Y)+(J?High*Rings[J][1]:-1.7);
            return Spot;
        };
        Weave(Kit.Art(Court),int(UE_ARRAY_COUNT(Rings))-1,Cols,On,[&](int J,int K){return Dune(On(J,K),Rings[J][2],Rings[J][3]);});
    }
    // Trodden earth in the angle where a wall comes out of the ground. It is darkest at the
    // stone, runs out into the sand by an uneven line and sinks away at both ends.
    void Dirt(const FSide& F,double S0,double S1,double Step,int Seed)
    {
        if(!Ornate)return;
        static constexpr double Lines[][4]={{0.,4.2,.5,.7},{.2,2.2,.66,.5},{.55,.8,.86,.22},{1.,-1.2,.97,0.}};
        // The first and the last row are only as long as it takes to sink.
        constexpr double Lap=7.;
        const int Rows=2+FMath::Max(1,FMath::RoundToInt32((S1-S0)/34.));
        auto On=[&](int J,int K)
        {
            const double S=J==0?S0:J==Rows?S1:FMath::Lerp(S0+Lap,S1-Lap,(J-1.)/(Rows-2.));
            const double Wide=13.5+4.6*sin(S/47.+Seed)+2.6*sin(S/17.+2.*Seed);
            V Spot=F(K?Step+Wide*Lines[K][0]:Step-2.5,S,0.);
            Spot.Z+=Ground(Spot.X,Spot.Y)+(J%Rows?Lines[K][1]:-1.2);
            return Spot;
        };
        Weave(Kit.Art(Court),Rows,3,On,[&](int J,int K){return Dune(On(J,K),Lines[K][2],Lines[K][3]);},Lift(1.));
    }
    // A flagstone that has come loose. Sand holds one edge of it down.
    void Slab(double X,double Y,double Long,double Wide,double Turn,double Tilt,const Tone& Paint)
    {
        if(Ornate)Kit.Box(Court,V(X,Y,Ground(X,Y)-.8),V(Long,Wide,2.4),Paint,FQuat(V::UpVector,Turn)*FQuat(V::RightVector,Tilt));
    }

    // Grass and rushes in one stand, highest in the middle. A blade leans out from there, bows
    // over by its own weight and ends in a point. Root and Tip are its two paints.
    void Rushes(V Foot,double Spread,int Count,double Tall,const Tone& Root,const Tone& Tip,int Seed)
    {
        if(!Ornate)return;
        auto& Plume=Kit.Ribbon(Court);
        FRandomStream Sap(Seed);
        for(int K=0;K<Count;++K)
        {
            const double A=K*2.399+Seed,Share=FMath::Sqrt((K+.5)/Count);
            const V Ray=Compass(A+Sap.FRandRange(-.7f,.7f)),Flank(-Ray.Y,Ray.X,0.);
            const double High=Tall*(1.-.4*Share)*Sap.FRandRange(.74f,1.06f),Bow=High*Sap.FRandRange(.1f,.4f),Half=.7+.011*High;
            const double Light=Sap.FRandRange(.86f,1.1f);
            V Base=Foot+Compass(A)*(Spread*Share);
            Base.Z=Ground(Base.X,Base.Y)-2.;
            const int First=Plume.P.Num();
            auto Put=[&](double T,double Side)
            {
                const V Where=Base+Lift(High*T*(1.-.1*T))+Ray*(Bow*T*T)+Flank*(Half*Side);
                const V Facing=(Lift(1.)+Ray*.5+Flank*(.4*FMath::Sign(Side))).GetSafeNormal();
                Plume.Vertex(Kit.At(Where),Kit.Heading.RotateVector(Facing),Sway(Lit(Blend(Root,Tip,1.15*T),Light),.42*T*T));
            };
            // The breadth of it at three heights, and then the point.
            static constexpr double Blade[][2]={{0.,.7},{.42,1.},{.76,.62}};
            for(const auto& Row:Blade)for(const double S:{-1.,1.})Put(Row[0],S*Row[1]);
            Put(1.,0.);
            for(const int J:{First,First+2})
            {
                Stitch(Plume,J,J+1,J+3);
                Stitch(Plume,J,J+3,J+2);
            }
            Stitch(Plume,First+4,First+5,First+6);
        }
    }
    // Papyrus. A bare stem carries a mop of fine rays, which rise a little and hang over.
    void Papyrus(V Foot,double Tall,double Bearing)
    {
        if(!Ornate)return;
        auto& Plume=Kit.Ribbon(Court);
        const V Ray=Compass(Bearing),Flank(-Ray.Y,Ray.X,0.);
        Foot.Z=Ground(Foot.X,Foot.Y)-2.;
        auto Stem=[&](double T){return Foot+Lift(Tall*T)+Ray*(.17*Tall*T*T);};
        auto Loose=[](double T){return .4*T*T;};
        TArray<FGirth,TInlineAllocator<16>> Line;
        Line.Add({Stem(0.),1.5,1.5,Sway(Lit(Frond,.5),0.)});
        Line.Add({Stem(.5),1.15,1.15,Sway(Frond,Loose(.5))});
        Line.Add({Stem(1.),.75,.75,Sway(Shoot,Loose(1.))});
        Grown(Plume,Line,Flank,3);
        const V Head=Stem(1.);
        constexpr int Rays=13;
        for(int K=0;K<Rays;++K)
        {
            const double A=K*Tau/Rays+Bearing,Long=Tall*(.21+.035*sin(4.1*K+Tall)),Rise=.3+.24*sin(2.3*K+Bearing);
            const V Out=Compass(A),Side(-Out.Y,Out.X,0.);
            const int First=Plume.P.Num();
            auto Put=[&](V Where,const Tone& Dye,double Slack)
            {
                Plume.Vertex(Kit.At(Where),Kit.Heading.RotateVector((Lift(1.)+Out*.5).GetSafeNormal()),Sway(Dye,Slack));
            };
            const V Elbow=Head+Out*(.55*Long)+Lift(Long*Rise);
            Put(Head,Lit(Frond,.8),Loose(1.));
            Put(Elbow-Side*.85,Shoot,Loose(1.)+.05);
            Put(Elbow+Side*.85,Shoot,Loose(1.)+.05);
            Put(Head+Out*Long+Lift(Long*(Rise-.34)),Blend(Shoot,Saffron,.45),Loose(1.)+.11);
            Stitch(Plume,First,First+1,First+2);
            Stitch(Plume,First+1,First+3,First+2);
        }
    }

    // Ground water stands in a hollow beside the way in, and the palms live on it. It is an
    // opaque film just over the sand, smooth enough that sky and wall are mirrored in it, and
    // like the paving it has no collider. What the screen does not show cannot be mirrored,
    // and a crown is nearly always out of the picture. So this one is painted in: its trunk
    // goes under at the bank where Palm stands, and its fronds lie dark over the deep.
    void Pool(V Palm)
    {
        if(!Ornate)return;
        const V Eye(1335,452,0);
        const double Level=Ground(Eye.X,Eye.Y)+1.1;
        // How far out the water line lies. It puts out a finger toward the palm.
        auto Shore=[](double A)
        {
            const double Oval=1./FMath::Sqrt(FMath::Square(cos(A)/208.)+FMath::Square(sin(A)/170.));
            return Oval*(1.+.075*sin(2.*A+.7)+.06*sin(3.*A+2.1)+.035*sin(5.*A+.4))+30.*FMath::Exp(8.*(cos(A-1.9)-1.));
        };
        // The bank, from the dry sand in to the bed: how far outside the water line a ring lies,
        // how high, its light and how wet it is. What is wet to the brim takes a shine.
        static constexpr double Bank[][4]={{64.,-1.7,.97,0.},{41.,2.1,1.,0.},{21.,5.2,1.05,0.},{7.,3.2,.74,.3},{-1.,1.6,.5,1.},{-15.,-2.,.4,1.}};
        constexpr int Around=44;
        auto Brim=[&](int J,int K)
        {
            const double A=-K*Tau/Around,Steep=.86+.3*sin(2.*A+2.4)+.14*sin(5.*A+1.),Stray=1.+.2*sin(3.*A+1.)+.1*sin(7.*A);
            V Spot=Eye+Compass(A)*(Shore(A)+Bank[J][0]*(J<3?Stray:1.));
            Spot.Z=Ground(Spot.X,Spot.Y)+Bank[J][1]*(J>0 && J<4?Steep:1.);
            return Spot;
        };
        Weave(Kit.Art(Court),int(UE_ARRAY_COUNT(Bank))-1,Around,Brim,[&](int J,int K)
            {
                const double Wet=Bank[J][3];
                Tone Earth=Blend(Dune(Brim(J,K),Bank[J][2]),Lit(Frond,.55),.24*Wet);
                Earth.Color.A=0.f;
                Earth.Rough=float(.95-.55*Wet);
                return Earth;
            });

        // The film is laid out round the heart of that crown. Every frond has six lines: its
        // edges twice, once in the water and once in the shade, its rib, and the open water
        // before the next. Where a ripple crosses, it is a little wider or narrower.
        const Tone Shoal(0x5fae95,.07f,.16f),Middle(0x1f7c80,.06f,.24f),Depth(0x104a5c,.05f,.3f),Shade(0x082a30,.05f,.3f);
        const V Heart(1368,446,0);
        constexpr int Fronds=12,Lines=6;
        static constexpr double Rings[]={1.,.88,.74,.58,.42,.26,.12,0.};
        constexpr int Inmost=int(UE_ARRAY_COUNT(Rings))-1;
        struct FArm{double Bearing,Long;};
        TArray<FArm,TInlineAllocator<Fronds>> Arms;
        FRandomStream Glass(9281);
        for(int K=0;K<Fronds;++K)
        {
            // The first of them is the trunk. It goes on to the bank.
            const double Stray=Glass.FRandRange(-.07f,.07f),Long=Glass.FRandRange(92.f,140.f);
            Arms.Add({FMath::Atan2(Palm.Y-Heart.Y,Palm.X-Heart.X)-K*Tau/Fronds+(K?Stray:0.),K?Long:1000.});
        }
        auto Beyond=[&](V Spot){return FVector2D(Spot-Eye).Size()/(Shore(FMath::Atan2(Spot.Y-Eye.Y,Spot.X-Eye.X))+14.);};
        // How far the water goes from the heart by a bearing. Its rim lies under the bank.
        auto Far=[&](double A)
        {
            double Lo=0.,Hi=420.;
            for(int I=0;I<13;++I)
            {
                const double R=(Lo+Hi)*.5;
                if(Beyond(Heart+Compass(A)*R)<1.)Lo=R;
                else Hi=R;
            }
            return Lo;
        };
        TArray<V> Places;
        TArray<Tone> Paints;
        Places.Reserve((Inmost+1)*Fronds*Lines);
        Paints.Reserve((Inmost+1)*Fronds*Lines);
        for(int J=0;J<=Inmost;++J)for(int K=0;K<Fronds;++K)
        {
            const FArm& Arm=Arms[K];
            const double Next=K+1<Fronds?Arms[K+1].Bearing:Arms[0].Bearing-Tau;
            const double R=FMath::Max(1.,Rings[J]*Far(Arm.Bearing)),Full=K?FMath::Max(0.,1.-FMath::Cube(R/Arm.Long)):1.;
            const double Half=FMath::Min(.16,(K?12.:8.5)*(K?FMath::Max(0.,1.-FMath::Square(R/Arm.Long)):1.)*(J%2?.8:1.16)/R);
            for(int L=0;L<Lines;++L)
            {
                const double A=L<2?Arm.Bearing+Half:L==2?Arm.Bearing:L<5?Arm.Bearing-Half:(Arm.Bearing+Next)*.5;
                // It is dark all over in the heart.
                const double Dark=J>=Inmost-1?.84:L==2?.84*Full:L==1 || L==3?.66*Full:0.;
                V Spot=Heart+Compass(A)*(Rings[J]*Far(A));
                Spot.Z=Level+(J%Inmost?(J%2?.2:-.2):0.);
                const double Deep=FMath::Clamp(1.-Beyond(Spot),0.,1.);
                Places.Add(Spot);
                Paints.Add(Blend(Deep<.22?Blend(Shoal,Middle,Deep/.22):Blend(Middle,Depth,(Deep-.22)/.6),Shade,Dark));
            }
        }
        Weave(Kit.Art(Court),Inmost,Fronds*Lines,[&](int J,int K){return Places[J*Fronds*Lines+K];},[&](int J,int K){return Paints[J*Fronds*Lines+K];});

        // Lily pads, each cut in to the stalk, and one flower.
        const Tone Leafy(0x4f9a55,.94f),Bloom(0xf6b3bd,.94f);
        auto& Mesh=Kit.Art(Court);
        static constexpr double Pads[][4]={{1462.,520.,17.,.4},{1491.,484.,13.,2.7},{1438.,553.,12.,4.4},{1234.,350.,14.,1.3}};
        for(const auto& Pad:Pads)
        {
            constexpr int Sides=9;
            const V Stalk(Pad[0],Pad[1],Level+.7);
            const int First=Mesh.P.Num();
            Mesh.Vertex(Kit.At(Stalk),V::UpVector,Lit(Leafy,1.2));
            for(int K=0;K<=Sides;++K)
            {
                const V Out=Compass(Pad[3]+.24+K*(Tau-.48)/Sides);
                Mesh.Vertex(Kit.At(Stalk+Out*(Pad[2]*(K%2?1.:.95))+Lift(.5+.3*sin(2.1*K+Pad[2]))),Kit.Heading.RotateVector((Lift(1.)-Out*.22).GetSafeNormal()),Lit(Leafy,K%2?.98:.86));
            }
            for(int K=0;K<Sides;++K)Stitch(Mesh,First,First+1+K,First+2+K);
        }
        // Petals are seen from both sides, so they are cut from the cloth that the rushes take.
        const V Lotus(1473,499,Level+.6);
        for(int K=0;K<12;++K)
        {
            // Seven of them lie back and five still stand.
            const bool Lies=K<7;
            const double A=Lies?K*Tau/7.:K*Tau/5.+.4;
            const V Out=Compass(A),Side(-Out.Y,Out.X,0.);
            const V Belly=Lotus+Out*(Lies?4.8:2.5)+Lift(Lies?1.4:3.6),Tip=Lotus+Out*(Lies?9.:3.8)+Lift(Lies?4.2:8.4);
            Prick(Kit.Ribbon(Court),Lotus+Lift(Lies?.2:1.),Belly-Side*2.1,Belly+Side*2.1,Sway(Lit(Bloom,.8),0.));
            Prick(Kit.Ribbon(Court),Belly-Side*2.1,Tip,Belly+Side*2.1,Sway(Lies?Bloom:Gleam(Bloom,.35),0.));
        }
        Spun(Court,Lotus,{{.6,2.2,Lit(Saffron,.8)},{3.4,2.4,Saffron},{4.,0.,Gleam(Saffron)}},6);

        // Rushes grow on the far banks, away from the path, and papyrus stands over them.
        static constexpr double Stands[][4]={{2.42,32.,19.,94.},{2.8,24.,12.,76.},{1.34,27.,14.,84.},{.34,17.,9.,56.}};
        int Seed=9291;
        for(const auto& Stand:Stands)
            Rushes(Eye+Compass(Stand[0])*(Shore(Stand[0])+5.),Stand[1],int(Stand[2]),Stand[3],Lit(Frond,.55),Shoot,Seed++);
        static constexpr double Stems[][4]={{2.3,2.,104.,1.1},{2.36,14.,88.,2.6},{2.52,-3.,96.,4.},{1.24,4.,98.,5.4},{1.3,13.,80.,.5}};
        for(const auto& Stalk:Stems)Papyrus(Eye+Compass(Stalk[0])*(Shore(Stalk[0])+Stalk[1]),Stalk[2],Stalk[3]);

        // A jar for oil that was left here long before the last caravan. It is half full of sand.
        const V Low(1116,366,Ground(1116.,366.)+.6),Way=(Compass(-.72)+Lift(.27)).GetSafeNormal(),Flank=Compass(-.72+Quarter);
        const Tone Inside=Lit(Dusk,.8);
        Spun(Court,Low,{{0.,0.,Lit(Rose,.5)},{.6,4.,Lit(Rose,.6)},{3.,6.,Lit(Rose,.72)},{10.,11.4,Lit(Rose,.88)},{20.,16.,Rose},{30.,17.6,Rose},{30.,17.6,Lit(Umber,.8)},{35.,17.4,Lit(Umber,.8)},
            {35.,17.4,Rose},{42.,15.2,Gleam(Rose,.08)},{48.,10.8,Rose},{52.,7.6,Lit(Rose,.8)},{57.,7.,Lit(Umber,.9)},{61.4,8.8,Umber},{63.6,9.4,Gleam(Umber)},{64.,8.4,Umber},{61.,6.4,Inside},
            {50.,5.8,Inside},{50.,0.,Inside}},14,.72,FQuat::FindBetweenNormals(V::UpVector,Way));
        for(const double S:{-1.,1.})
        {
            TArray<FGirth,TInlineAllocator<16>> Ear;
            Ear.Add({Low+Way*43.+Flank*(S*13.),1.7,1.5,Lit(Rose,.7)});
            Ear.Add({Low+Way*46.5+Flank*(S*17.4),1.6,1.4,Rose});
            Ear.Add({Low+Way*53.+Flank*(S*16.6),1.5,1.3,Rose});
            Ear.Add({Low+Way*58.+Flank*(S*6.4),1.6,1.4,Lit(Rose,.7)});
            Grown(Mesh,Ear,Way^Flank,5);
        }
        Mound(V(1118,363,0),44,8,9299);
    }

    // The desert comes up to the house on every side. What faces the wind has the most of it,
    // the doors are kept swept, and the edges of the paths are lost in places.
    void Sands()
    {
        if(!Ornate)return;
        // The walls by the way they look, each measured along the plan.
        const FSide Porch(V(1090,0,0),0.),Wing(V(1010,0,0),0.),Road(V(0,-940,0),-Quarter),Rear(V(0,940,0),Quarter);
        const FSide Cistern(V(-620,-1040,0),-Quarter),Alley(V(-820,-850,0),UE_DOUBLE_PI),Flank(V(-980,-450,0),-Quarter),Back(V(-1180,0,0),UE_DOUBLE_PI);
        const FSide Climber(V(-900,635,0),Quarter),Yard(V(600,0,0),UE_DOUBLE_PI),Hall(V(-420,0,0),0.);

        Drift(Porch,166,344,13,62,9201);
        Drift(Porch,-340,-168,12,55,9202);
        Nook(V(1013,330,0),1.,1.,22,88,9203);
        Nook(V(1013,-330,0),1.,-1.,18,76,9204);
        Drift(Wing,405,640,17,70,9205);
        Drift(Wing,610,930,21,84,9206);
        Drift(Wing,-640,-400,14,58,9207);
        Drift(Wing,-936,-690,19,76,9208);
        // The street, on both sides of its door, and the corner where the cistern stands out.
        Nook(V(-420,-940,0),1.,-1.,28,112,9211);
        Drift(Road,-408,-214,17,64,9212);
        Drift(Road,96,430,15,60,9213);
        Drift(Road,400,742,20,78,9214);
        Drift(Road,720,1004,16,66,9215);
        Drift(Cistern,-204,-112,14,52,9221);
        Drift(Cistern,114,206,15,58,9222);
        Drift(Alley,-186,150,18,74,9223);
        Drift(Flank,-206,120,15,58,9231);
        Drift(Back,-420,-40,19,80,9232);
        Drift(Back,10,452,22,86,9233);
        Drift(Climber,-228,190,16,60,9234,0.);
        Drift(Rear,-1010,-794,20,82,9241);
        Drift(Rear,-826,-592,15,60,9242);
        // Less of it gets over the roofs. It gathers in the corners of the court and at the planters.
        Nook(V(597,446,0),-1.,-1.,9,58,9251);
        Nook(V(597,-446,0),-1.,1.,7.5,48,9252);
        Nook(V(-417,-446,0),1.,1.,10,64,9253);
        Nook(V(-417,446,0),1.,-1.,8,52,9254);
        Drift(FSide(V(260,-371,0),Quarter),-35,33,5,17,9255,0.);
        Drift(FSide(V(-80,371,0),-Quarter),-33,35,4.6,16,9256,0.);

        // Both edges of every path, and then its end.
        Verge(FSide(V(0,118,0),Quarter),-1696,-1104,6.5,13,9261);
        Verge(FSide(V(0,-118,0),-Quarter),1104,1696,6.,13,9262);
        Verge(FSide(V(1690,0,0),0.),-152,152,8.5,16,9263,-26.,.55);
        Verge(FSide(V(6,0,0),0.),-1614,-962,6.,12,9264);
        Verge(FSide(V(-126,0,0),UE_DOUBLE_PI),962,1614,6.5,12,9265);
        Verge(FSide(V(-60,-1610,0),-Quarter),-96,96,8.,14,9266,-24.,.55);
        Verge(FSide(V(0,635,0),Quarter),1156,1564,6.,12,9267);
        Verge(FSide(V(0,455,0),-Quarter),-1564,-1196,6.5,12,9268);
        Verge(FSide(V(-1560,545,0),UE_DOUBLE_PI),-118,118,8.,14,9269,-24.,.55);

        // Out in the open it lies in small dunes. A few of them have started over the paving.
        static constexpr double Barchans[][4]={{1426,-322,104,6.4},{1566,-508,78,5.2},{1232,-446,68,4.6},{1486,-72,46,5.2},{1606,82,40,5.},
            {334,-1168,108,6.6},{612,-1300,84,5.4},{-322,-1346,92,6.},{-22,-1430,42,5.},{-906,-1236,98,6.2},{-1404,-176,116,6.8},{-1486,232,78,5.2},
            {-1352,-628,96,6.},{-1398,574,44,5.},{-186,1196,108,6.6},{412,1284,92,5.8},{884,1176,76,5.2}};
        int Seed=9301;
        for(const auto& Row:Barchans)Crescent(V(Row[0],Row[1],0),Row[2],Row[3],Seed++);
        Mound(V(1250,700,0),76,8,9331);
        Mound(V(1290,-710,0),84,9,9332);
        // Stones that have worked loose from the ends of the paths.
        const Tone Sand(0xe9c394,.92f),Terra(0xcc8060,.92f);
        Slab(1652,157,19,14,.5,.13,Sand);
        Slab(1598,-161,16,16,1.2,-.15,Sand);
        Slab(1716,-47,14,11,.2,.17,Terra);
        Slab(34,-1552,17,13,.9,.14,Sand);
        Slab(-163,-1488,14,14,.3,-.16,Terra);
        Slab(-1521,668,18,13,1.4,.15,Sand);

        // Trodden earth along the foot of every wall outside.
        Dirt(Porch,136,346,6,1);
        Dirt(Porch,-346,-136,6,2);
        for(const double S:{-1.,1.})
        {
            Dirt(FSide(V(1050,330.*S,0),S*Quarter),-44,44,0,3);
            Dirt(FSide(V(1050,150.*S,0),-S*Quarter),-44,44,0,4);
        }
        Dirt(Wing,326,946,6,5);
        Dirt(Wing,-946,-326,6,6);
        Dirt(Road,-426,-172,6,7);
        Dirt(Road,52,1016,6,8);
        Dirt(Cistern,-208,208,6,9);
        Dirt(Alley,-196,196,6,10);
        Dirt(FSide(V(-420,-990,0),0.),-56,54,0,11);
        Dirt(FSide(V(-620,-660,0),Quarter),-202,200,0,12);
        Dirt(Flank,-208,274,6,13);
        Dirt(Flank,482,562,4.5,14);
        Dirt(Back,-458,458,6,15);
        Dirt(Climber,-236,246,0,16);
        Dirt(Rear,-1016,-552,6,17);
        Dirt(Rear,-312,-208,4.5,18);
        Dirt(Rear,28,132,4.5,19);
        Dirt(Rear,368,428,4.5,20);
        Dirt(FSide(V(-620,-1126,0),-Quarter),-114,114,0,21);
        // The same for the piers and walls of the court, and for the well.
        Dirt(Yard,174,452,6,22);
        Dirt(Yard,-452,-174,6,23);
        static constexpr double Piers[][2]={{-452,-382},{-202,-134},{134,202},{382,452}},Bays[][2]={{-424,-382},{-116,-44},{224,296},{564,602}};
        for(const auto& Ends:Piers)Dirt(Hall,Ends[0],Ends[1],4.5,24);
        for(const auto& Ends:Bays)
        {
            Dirt(FSide(V(0,450,0),-Quarter),Ends[0],Ends[1],4.5,25);
            Dirt(FSide(V(0,-450,0),Quarter),-Ends[1],-Ends[0],4.5,26);
        }
        for(int K=0;K<8;++K)Dirt(FSide(V(90,0,2.6)+Compass(K*Eighth)*130.,K*Eighth),-55,55,0,27+K);

        // Whatever can live on this ground keeps to the wall, to the trough and to the water.
        const Tone Stalk(0x94763f,.9f),Straw(0xe0bd68,.9f);
        static constexpr double Blades[][3]={{1140,-568,46},{1588,634,40},{-872,-1092,38}};
        for(const auto& Root:Blades)
        {
            Agave(Court,V(Root[0],Root[1],Ground(Root[0],Root[1])+1.),Root[2]);
            Mound(V(Root[0],Root[1],0),.95*Root[2],5,Seed++);
        }
        static constexpr double Tufts[][4]={{1106,-368,9,27},{1162,-622,7,20},{-748,-1108,8,24},{1046,-962,10,28},{-1236,-232,9,25},{-1214,404,8,29},{1196,742,8,22}};
        for(const auto& Tuft:Tufts)Rushes(V(Tuft[0],Tuft[1],0),Tuft[2],8,Tuft[3],Stalk,Straw,Seed++);
        // The trough runs over a little, and there it is green.
        Rushes(V(-488,-1096,0),13,10,34,Lit(Frond,.55),Shoot,Seed++);
    }

    // The market itself. Wherever a wall carries something, that wall owns it. It all hangs
    // flat or over the heads of people, so every lane and every sight line stays as wide as
    // it was.
    void Bazaar()
    {
        if(!Ornate)return;
        const FSide South(V(90,-450,0),Quarter),North(V(-250,450,0),-Quarter);
        // Three awnings on the arcades of the court stand on the imposts of their arches. The
        // middle of the north side is left open to the light. Two more hang outside on brackets
        // of stone.
        Awning(Arcade[0][1],South,{-158,158,309,262,94,197,false,9,6,9101,Saffron,Linen,Coral});
        Awning(Arcade[1][0],North,{-150,158,309,260,96,197,false,9,5,9102,Lagoon,Linen,Saffron});
        Awning(Arcade[1][2],FSide(V(430,450,0),-Quarter),{-158,150,308,266,80,197,false,11,0,9103,Violet,Linen,Saffron});
        Awning(Stable[1],FSide(V(1010,705,0),0.),{-156,148,301,256,98,196,true,9,6,9104,Coral,Linen,Saffron});
        Awning(Street[2],FSide(V(387.5,-940,0),-Quarter),{-160,160,300,258,86,196,true,7,0,9105,Saffron,Linen,Violet});

        // Tassels are strung over the three arches of the hall, which close the view from the gate.
        const FSide Hall(V(-420,0,0),0.);
        Swag(HallFront[0],Hall,-150,150,332,13,9,9111);
        Swag(HallFront[1],Hall.Slide(-292.),-104,104,328,15,6,9112);
        Swag(HallFront[2],Hall.Slide(292.),-104,104,328,15,6,9113);

        // Wool, whatever glaze lends it a hue.
        auto Wool=[](const Tone& Hue){return Blend(Linen,Hue,1.);};
        const Tone Red=Wool(Coral),Gold=Wool(Saffron),Blue=Wool(Violet),Pale=Wool(Linen);
        // A long runner hangs over the parapet between the windows beside the gate.
        const FSide Outside(V(1010,-705,0),0.);
        Runner(Souk[1],Outside,405,150,35,328,{{0.,Red},{.1,Pale},{.13,Blue},{.2,Pale},{.23,Red},{.44,Gold},{.465,Red},{.86,Pale},{.885,Blue},{.955,Red}});
        Star(Souk[1],Outside,4.5,0,254,18,Pale);
        Star(Souk[1],Outside,5.2,0,254,9.5,Blue);
        for(const double Z:{278.,230.})Gem(Souk[1],Outside,4.5,0,Z,7,4.4,Gold);
        Star(Souk[1],Outside,4.5,0,206,18,Pale);
        Star(Souk[1],Outside,5.2,0,206,9.5,Gold);

        // Within the gate a carpet is for sale on one hand, and copper on the other.
        const FSide Carpet=FSide(V(600,-315,0),UE_DOUBLE_PI).Slide(-95.);
        Runner(Inner[0],Carpet,246,92,30,-1000,{{0.,Blue},{.07,Gold},{.11,Blue},{.2,Pale},{.225,Red},{.78,Pale},{.805,Blue},{.9,Gold},{.94,Blue}});
        Star(Inner[0],Carpet,4.5,0,169,22,Pale);
        Star(Inner[0],Carpet,5.2,0,169,12.5,Blue);
        for(const double S:{-1.,1.})for(const double Z:{203.,135.})Gem(Inner[0],Carpet,4.5,16.*S,Z,6,8,Gold);
        Coppers(Inner[1],FSide(V(600,315,0),UE_DOUBLE_PI));

        // The dyer dries wool on both piers of the open arch.
        const FSide Pier(V(90,450,0),-Quarter);
        static constexpr double Hanks[][4]={{146.,46.,4.7,0},{156.,41.,4.4,1},{165.4,48.,4.6,2},{-161.,47.,4.7,1},{-149.,42.,4.5,3}};
        const Tone Dyes[]={Saffron,Coral,Violet,Lagoon};
        for(const double S:{-1.,1.})
        {
            const double S0=S>0.?140.5:-168.,S1=S>0.?169.:-142.;
            for(const double Y:{S0+1.6,S1-1.6})
                Spun(Arcade[1][1],Pier(-.3,Y,254),{{0.,2.6,Lit(Brass,.55)},{1.3,2.,Brass},{1.8,1.,Brass},{8.,1.,Brass},{8.6,1.8,Gleam(Brass)},{10.4,1.6,Brass},{11.,0.,Gleam(Brass,.3)}},7,1.,Pier.Turn*Outward());
            TArray<FGirth,TInlineAllocator<16>> Rod;
            Rod.Add({Pier(9.4,S0,254.),0.,0.,Lit(Cedar,.7)});
            for(const double Y:{S0,S1})Rod.Add({Pier(9.4,Y,254.),1.2,1.2,Cedar});
            Rod.Add({Pier(9.4,S1,254.),0.,0.,Lit(Cedar,.7)});
            Grown(Kit.Art(Arcade[1][1]),Rod,V::UpVector,5);
        }
        for(const auto& At:Hanks)Hank(Arcade[1][1],Pier(9.4,At[0],255.6),At[1],At[2],Dyes[int(At[3])]);

        // The weavers sit on a rug of their own at the way into the loggia.
        const V Seat(-215,392,1.);
        Rug(Court,Seat,62,34,Violet,Saffron);
        for(const double S:{-1.,1.})Fringe(Court,Seat+V(S*63.4,0,.35),V(S,0,0),V(0,S,0),32.,14,7.,Pale);
    }
    // Three pans on a rail beside a window. They hang face to the wall, and the light finds the
    // rings that the hammer left in them.
    void Coppers(int Id,const FSide& F)
    {
        if(!Ornate)return;
        auto& Rig=Kit.Art(Id);
        const Tone Dull=Lit(Copper,.5),Shine=Gleam(Copper,.26),Iron=Lit(Brass,.5);
        const V Along=F.Turn.GetAxisY();
        const FQuat Lie=F.Turn*Outward();
        for(const double Y:{59.,131.})
            Spun(Id,F(-.3,Y,238),{{0.,3.,Iron},{1.4,2.4,Brass},{2.,1.1,Iron},{6.,1.1,Brass},{6.8,1.9,Gleam(Brass)},{8.6,1.5,Brass},{9.2,0.,Gleam(Brass,.3)}},7,1.,Lie);
        Strand(Rig,F(7.4,57,238),F(7.4,134,238),0.,1.1,Brass,1,6);
        for(const double Y:{57.,134.})Ball(Id,F(7.4,Y,238),1.8,Brass,6);
        static constexpr double Pans[][2]={{67.6,8.5},{90.,11.},{118.4,14.5}};
        for(const auto& Pan:Pans)
        {
            const double S=Pan[0],R=Pan[1],Z=214.-R;
            Spun(Id,F(1.2,S,Z),{{0.,.94*R,Dusk},{.2,R,Dull},{1.,1.03*R,Shine},{1.9,R,Copper},{2.4,.955*R,Dull},{4.6,.9*R,Copper},{6.2,.78*R,Copper},{6.9,.66*R,Shine},{7.1,.6*R,Dull},{7.5,.4*R,Copper},{7.4,.36*R,Dull},{7.8,0.,Shine}},16,1.,Lie);
            // The handle is one strap that is riveted on and bent over the rail.
            TArray<FGirth,TInlineAllocator<16>> Grip;
            Grip.Add({F(3.4,S,Z+.78*R),1.7,.5,Iron});
            Grip.Add({F(3.6,S,Z+R+2.),1.5,.55,Brass});
            Grip.Add({F(5.4,S,232.),1.1,.6,Brass});
            Grip.Add({F(5.3,S,238.4),1.,.6,Brass});
            Grip.Add({F(7.4,S,240.2),1.,.6,Gleam(Brass)});
            Grip.Add({F(9.6,S,237.8),.9,.5,Brass});
            Grip.Add({F(9.8,S,237.1),0.,0.,Brass});
            Grown(Rig,Grip,Along,4);
        }
    }

    // Five rooms, one walk each, in the same order. Where walks share a way
    // they share its points, so that a bot can change from one to another.
    void Sockets()
    {
        // The hall, through the gate and round the well.
        Kit.Chest(V(-1070,250,0),0.,INDEX_NONE,TEXT("Domed hall"));
        Kit.Walk({V(1680,0,0),V(1050,0,0),V(618,0,0),V(420,0,0),V(240,230,0),V(-60,230,0),V(-300,0,0),V(-438,0,0),
            V(-560,0,0),V(-930,250,0)});
        // The south room, straight in from the street.
        Kit.Chest(V(-310,-705,0),0.,INDEX_NONE,TEXT("Wind tower"));
        Kit.Walk({V(-60,-1600,0),V(-60,-922,0),V(-60,-760,0),V(-170,-705,0)});
        // The gate chamber, by the arcade, the inner stair and the terrace.
        Kit.Chest(V(905,200,One),UE_DOUBLE_PI,Chamber[1],TEXT("Gatehouse"));
        Kit.Walk({V(1680,0,0),V(1050,0,0),V(618,0,0),V(440,0,0),V(90,-330,0),V(90,-478,0),V(100,-640,0),
            V(150,-809,0),V(230,-809,0),V(710,-809,One),V(852,-809,One),V(852,-432,One),V(790,-200,One),V(765,200,One)});
        // The loft, by the outer stair and the north terrace.
        Kit.Chest(V(900,800,One),UE_DOUBLE_PI,LoftFloor[2],TEXT("Gatehouse"));
        Kit.Walk({V(-1560,545,0),V(-1144,545,0),V(-664,545,One),V(-540,545,One),V(-400,547,One),V(-240,695,One),
            V(-62,695,One),V(120,695,One),V(760,800,One)});
        // The wind tower, by both flights of the south range.
        Kit.Chest(V(-735,-840,Two),0.,TowerFloor,TEXT("Wind tower"));
        Kit.Walk({V(-60,-1600,0),V(-60,-922,0),V(-60,-760,0),V(150,-809,0),V(230,-809,0),V(710,-809,One),
            V(852,-809,One),V(852,-584,One),V(145,-584,One),V(145,-809,One),V(60,-809,One),V(-420,-809,Two),
            V(-500,-820,Two),V(-595,-840,Two)});
    }

    // From the ground up, because a support has to exist before it is named.
    void Build()
    {
        Grounds();
        Arcades();
        GateBase();
        SouthRange();
        HallBase();
        TowerBase();
        NorthRange();
        GateHouse();
        Loft();
        HallTop();
        TowerTop();
        Courtyard();
        DatePalm(V(1290,-710,0),540,Quarter,7411);
        DatePalm(V(1250,700,0),610,-1.2,7412);
        Sands();
        Pool(V(1250,700,0));
        Bazaar();
        Sockets();
    }
};
}

void Oasis(FNightLandscape& Site,FVector Origin,double Yaw)
{
    OasisArt::FKhan(Site,Origin,Yaw).Build();
}
}
