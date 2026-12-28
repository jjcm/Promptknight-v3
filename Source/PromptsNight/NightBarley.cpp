#include "NightLandscape.h"
#include "Misc/App.h"

namespace ShoalArt
{
// The Barley Abbey of Goldwind Downs. The town list declares this as well.
void Barley(FNightLandscape& Site,FVector Origin,double Yaw);

namespace BarleyArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI,Eighth=UE_DOUBLE_PI*.25,Quarter=UE_DOUBLE_PI*.5;
// Finished floors above the courtyard. Slabs are 24 cm thick.
constexpr double WalkZ=360.,DeckZ=720.,Under=336.,Below=696.;
// Walls are bedded this deep, and every ground floor door is this high.
constexpr double Bed=-40.,Head=264.;
// Rise over run of every pitched roof. It is 47 degrees, too steep to stand on.
constexpr double Steep=1.07;
// Half a side of an eight-sided tower, for one centimetre from centre to face.
constexpr double Splay=.41421356;

// Honey stone with cream copings, four ages of straw, oiled oak and the
// red and yellow of the grocers who hold the abbey now. The mason knows straw by how
// rich it is. Golden is only just rich enough, and any paler he would plaster it. Amber
// stops short of that on purpose, or he would thatch the stairs and the paving.
const Paint Honey(0xe6b566,.88f),Butter(0xf1cd86,.87f),Amber(0xcf9658,.9f),Coping(0xfdebc2,.84f),Plinth(0x9a6a48,.92f);
const Paint Straw(0xdca645,.95f),Golden(0xf2c764,.94f),Stubble(0xc58a34,.96f),Smoke(0x8f5f2c,.96f);
const Paint Oak(0x8a5836,.82f),Tar(0x5d3a2e,.85f),Ash(0xb9855a,.84f);
const Paint Red(0xd93a2c,.74f),Yellow(0xffc42e,.72f),Linen(0xfff0d2,.86f);
const Paint Slate(0x5f8795,.6f),Shale(0x4c6f80,.62f),Dove(0x86a9b0,.6f);
const Paint Gilt(0xf4bb50,.33f,.52f,.14f),Iron(0x40394a,.5f,.55f),Copper(0xc8733f,.36f,.5f),Verdigris(0x6cb7a2,.5f,.2f);
const Paint Ivy(0x7f9a45,.9f),Fennel(0xa9b95a,.9f);
const Paint Glow(0xffb552,.34f,.08f,.8f),Ember(0xff8436,.38f,.05f,.95f);

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
// Any direction square to this one.
static V Athwart(V Run){return (Run^(FMath::Abs(Run.Z)>.7*Run.Size()?V::ForwardVector:V::UpVector)).GetSafeNormal();}

// Some of the colour and glow of a second paint, on the finish of the first.
static Paint Blend(const Paint& From,const Paint& To,double T)
{
    Paint Mixed=From;
    Mixed.Color=FMath::Lerp(From.Color,To.Color,float(FMath::Clamp(T,0.,1.)));
    return Mixed;
}
// Here the finish melts as well. On cloth that is its share of the wind.
static Paint Melt(const Paint& From,const Paint& To,double T)
{
    const float Share=float(FMath::Clamp(T,0.,1.));
    return Paint(FMath::Lerp(From.Color,To.Color,Share),FMath::Lerp(From.Rough,To.Rough,Share),FMath::Lerp(From.Metal,To.Metal,Share));
}
// The same paint in more light or in less. Its glow stays what it was.
static Paint Lit(Paint Tone,double Light)
{
    const float Shine=Tone.Color.A;
    Tone.Color*=float(Light);
    Tone.Color.A=Shine;
    return Tone;
}
// Where an edge or a rise catches the sun.
static Paint Gleam(const Paint& Tone,double T=.2){return Blend(Tone,Linen,T);}
// Cloth reads its share of each gust from the channel that holds roughness.
static Paint Sway(Paint Tone,double Slack)
{
    Tone.Rough=float(Slack);
    Tone.Metal=0.f;
    return Tone;
}
// Loose straw in three shades that lie close together. A roof is combed and not striped.
static Paint Reed(int Mix)
{
    return Mix%3==0?Golden:Mix%3==1?Blend(Golden,Straw,.7):Blend(Straw,Stubble,.55);
}
// A number from 0 to 1 that belongs to a place. It is drawn from no stream.
static double Quirk(V Place,int Salt)
{
    return FMath::Frac(43758.5453*sin(.129898*Place.X+.78233*Place.Y+.37719*Place.Z+1.618*Salt));
}

// One ring of something turned: its height, its distance from the axis and its paint.
struct FRing
{
    double Z,R;
    Paint Tone;
};
// One section of something grown: its middle, half its breadth along the side of the
// whole, half its depth square to that, and its paint.
struct FGirth
{
    V At;
    double Wide,Deep;
    Paint Tone;
};
// One corner of a curved skin: its place, the way it looks and its paint.
struct FSpot
{
    V At,Out;
    Paint Tone;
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
// makes a clean fan, and a row that is laid twice changes the paint but not the light. The
// ends of the rows must not all meet in one point. Each would bring a light of its own there.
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
static void Weather(Reef::FReefMesh& Mesh,int First,double Shade,double Sun=1.)
{
    for(int K=First;K<Mesh.P.Num();++K)
    {
        FLinearColor& Color=Mesh.Colors[K];
        const float Shine=Color.A;
        Color*=float(FMath::Lerp(Shade,Sun,.5+.5*Mesh.N[K].Z));
        Color.A=Shine;
    }
}

// One face of a wall. X points out, Y runs along it and Z is up.
struct FBay
{
    V Base;
    FQuat Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    FBay(V In,FQuat Pose):Base(In),Turn(Pose){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
    FBay Shift(double Y,double Z=0.) const {return FBay(At(V(0.,Y,Z)),Turn);}
    // The far side of the same wall. Its Y runs the other way.
    FBay Back(double Thick) const {return FBay(At(V(-Thick,0.,0.)),Turn*FQuat(V::UpVector,UE_DOUBLE_PI));}
};

struct FAbbey
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads this.
    const bool Ornate;

    FAbbey(FNightLandscape& Site,V Origin,double Yaw):Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()){}

    // ---- Structure --------------------------------------------------------
    // Corners may arrive mirrored, so extents are always absolute.
    void Mass(int Id,V Lo,V Hi,const Paint& Tone)
    {
        Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Stone(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        Kit.Solid(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }
    void Rest(int Id,std::initializer_list<int> Supports)
    {
        for(const int Support:Supports)Kit.RestOn(Id,Support);
    }
    int Wall(V Lo,V Hi,const Paint& Tone,std::initializer_list<int> Supports={})
    {
        const int Id=Kit.Panel(Part::Masonry);
        Mass(Id,Lo,Hi,Tone);
        Rest(Id,Supports);
        return Id;
    }
    int Boards(V Lo,V Hi,const Paint& Tone,std::initializer_list<int> Supports)
    {
        const int Id=Kit.Panel(Part::Floor);
        Mass(Id,Lo,Hi,Tone);
        Rest(Id,Supports);
        return Id;
    }

    // ---- Ornament ---------------------------------------------------------
    void Dress(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone,FQuat Lean=FQuat::Identity)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn*Lean);
    }
    void Trim(int Id,V Lo,V Hi,const Paint& Tone)
    {
        if(Ornate)Kit.Box(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Bulb(int Id,V Spot,V Size,const Paint& Tone,int Steps=8,FQuat Pose=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mesh.Globe(Kit.At(Spot),Size,Tone,Steps,Kit.Turn(Pose));
        // Whatever does not burn by itself lies in its own shade.
        if(Tone.Color.A<.1f)Weather(Mesh,First,.68,1.04);
    }
    void Pole(int Id,V From,V To,double Radius,const Paint& Tone,int Sides=6)
    {
        if(Ornate)Kit.Rod(Id,From,To,Radius,Tone,Sides);
    }
    // A squared timber between two points.
    void Beam(int Id,V From,V To,double Wide,double Deep,const Paint& Tone)
    {
        if(!Ornate)return;
        const V Run=To-From;
        const V Sky=FMath::Abs(Run.GetSafeNormal().Z)>.96?V::ForwardVector:V::UpVector;
        Kit.Box(Id,(From+To)*.5,V(Run.Size()*.5,Wide*.5,Deep*.5),Tone,FRotationMatrix::MakeFromXZ(Run,Sky).ToQuat());
    }
    // Revolved about the outward axis. Angle zero lies along the face.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}
    void Ring(int Id,const FBay& F,V Spot,double R,double Gauge,const Paint& Tone,int Steps,int Cross=5,double From=0.,double To=2.*Pi)
    {
        if(Ornate)Kit.Art(Id).Hoop(Kit.At(F.At(Spot)),R,Gauge,Tone,Steps,Cross,Kit.Turn(F.Turn*Outward()),From,To);
    }
    // Counter-clockwise corners seen from the visible side.
    void Shard(int Id,V P0,V P1,V P2,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        P0=Kit.At(P0);P1=Kit.At(P1);P2=Kit.At(P2);
        const V Normal=((P1-P0)^(P2-P0)).GetSafeNormal();
        const int K=Mesh.P.Num();
        Mesh.Vertex(P0,Normal,Tone);Mesh.Vertex(P1,Normal,Tone);Mesh.Vertex(P2,Normal,Tone);
        Mesh.Tri(K,K+2,K+1);
    }
    void Leaf(int Id,V P0,V P1,V P2,V P3,const Paint& Tone)
    {
        if(Ornate)Kit.Art(Id).Quad(Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Tone);
    }
    // A crisp many-sided drum or spire. A0 and A1 run from the centre to a face, and the
    // paint runs from Low to High.
    void Frustum(int Id,V C,double Lo,double Hi,double A0,double A1,int Sides,double Phase,const Paint& Low,const Paint& High,bool Lid=true)
    {
        if(!Ornate)return;
        const double Step=2.*Pi/Sides,Corner=1./cos(Step*.5);
        TArray<V,TInlineAllocator<16>> Foot,Rim;
        for(int K=0;K<Sides;++K)
        {
            const V D=Compass(Phase+(K+.5)*Step)*Corner;
            Foot.Add(C+D*A0+Lift(Lo));
            Rim.Add(C+D*A1+Lift(Hi));
        }
        for(int K=0;K<Sides;++K)Leaf(Id,Foot[K],Foot[(K+1)%Sides],Rim[(K+1)%Sides],Rim[K],Low,High);
        if(!Lid)return;
        for(int K=1;K+1<Sides;++K)
        {
            Shard(Id,Rim[0],Rim[K],Rim[K+1],High);
            Shard(Id,Foot[0],Foot[K+1],Foot[K],Low);
        }
    }
    void Frustum(int Id,V C,double Lo,double Hi,double A0,double A1,int Sides,double Phase,const Paint& Tone,bool Lid=true)
    {
        Frustum(Id,C,Lo,Hi,A0,A1,Sides,Phase,Tone,Tone,Lid);
    }

    // ---- Modelling --------------------------------------------------------
    // The same leaf, washed from its first two corners to its last two.
    void Leaf(int Id,V P0,V P1,V P2,V P3,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        Mesh.Quad(Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Low);
        for(int K=Mesh.Colors.Num()-2;K<Mesh.Colors.Num();++K)Mesh.Colors[K]=High.Color;
    }
    // One cell of a curved skin. It keeps four corners of its own, so that the mason cuts
    // stone on it as on any flat leaf, and paints meet in a clean line. Only the light runs
    // on into the next cell. Corners go round it, either way.
    void Cell(int Id,const FSpot& A,const FSpot& B,const FSpot& D,const FSpot& E)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(const FSpot* Spot:{&A,&B,&D,&E})Mesh.Vertex(Kit.At(Spot->At),Kit.Heading.RotateVector(Spot->Out),Spot->Tone);
        Stitch(Mesh,First,First+1,First+2);
        Stitch(Mesh,First,First+2,First+3);
    }
    // A bar let into a wall. What lies in the wall never shows and is not laid. Hidden is 1
    // for an upright whose ends are covered, and 2 for a level bar.
    void Bar(int Id,const FBay& F,V From,V To,const Paint& Tone,int Hidden=0)
    {
        const V A=From.ComponentMin(To),B=From.ComponentMax(To);
        auto On=[&](double X,double Y,double Z){return F.At(V(X,Y,Z));};
        Leaf(Id,On(B.X,A.Y,A.Z),On(B.X,B.Y,A.Z),On(B.X,B.Y,B.Z),On(B.X,A.Y,B.Z),Tone);
        if(Hidden!=2)
        {
            Leaf(Id,On(A.X,A.Y,A.Z),On(B.X,A.Y,A.Z),On(B.X,A.Y,B.Z),On(A.X,A.Y,B.Z),Tone);
            Leaf(Id,On(B.X,B.Y,A.Z),On(A.X,B.Y,A.Z),On(A.X,B.Y,B.Z),On(B.X,B.Y,B.Z),Tone);
        }
        if(Hidden==1)return;
        Leaf(Id,On(B.X,A.Y,B.Z),On(B.X,B.Y,B.Z),On(A.X,B.Y,B.Z),On(A.X,A.Y,B.Z),Tone);
        Leaf(Id,On(A.X,A.Y,A.Z),On(A.X,B.Y,A.Z),On(B.X,B.Y,A.Z),On(B.X,A.Y,A.Z),Tone);
    }
    // A split lath that lies on a roof. Nobody sees its back or its ends.
    void Lath(int Id,V From,V To,V Out,double Wide,double Tall,const Paint& Tone)
    {
        const V Side=(Out^(To-From)).GetSafeNormal()*Wide,Rise=Out*Tall;
        Leaf(Id,From-Side+Rise,To-Side+Rise,To+Side+Rise,From+Side+Rise,Tone);
        Leaf(Id,From+Side+Rise,To+Side+Rise,To+Side,From+Side,Tone);
        Leaf(Id,To-Side+Rise,From-Side+Rise,From-Side,To-Side,Tone);
    }

    // Thrown on a wheel. The rings run up the outside, over the rim and down within it.
    // Shade is the light that is left on whatever looks down.
    void Thrown(int Id,V Foot,std::initializer_list<FRing> Rings,int Sides,double Shade=1.,FQuat Lie=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const V Base=Kit.At(Foot);
        const FQuat Pose=Kit.Turn(Lie);
        for(const FRing& Each:Rings)for(int K=0;K<Sides;++K)
            Mesh.Vertex(Base+Pose.RotateVector(Compass(-K*2.*Pi/Sides)*Each.R+Lift(Each.Z)),V::UpVector,Each.Tone);
        Knit(Mesh,First,Sides,true);
        if(Shade<1.)Weather(Mesh,First,Shade);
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
                const double A=K*2.*Pi/Sides-Quarter;
                Mesh.Vertex(Kit.At(Here.At+Side*(cos(A)*Here.Wide)+Down*(sin(A)*Here.Deep)),V::UpVector,Here.Tone);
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
    // A turned band laid in pairs of corners, as the kit lays its own, so that the mason
    // still wraps straw or staves round it. The paint runs from one edge to the other.
    void Course(int Id,V Foot,double Lo,double Hi,double R0,double R1,const Paint& Low,const Paint& High,int Steps,FQuat Pose=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mesh.Lathe(Kit.At(Foot),Lo,Hi,R0,R1,Low,Steps,0.,2.*Pi,Kit.Turn(Pose));
        for(int K=First+1;K<Mesh.P.Num();K+=2)Mesh.Colors[K]=High.Color;
    }
    // A coopered wall round an axis, with its rings listed from the foot. Every stave is a board
    // in a shade of its own, flat enough for the mason to grain it as one timber. A ring that is
    // laid twice is a joint in all of them, and belongs under a hoop. The light runs on over
    // that and along a stave. Across a stave it turns less than the outline does, and one edge
    // lies in shade, so each stands apart from the next.
    void Cooper(int Id,V Foot,std::initializer_list<FRing> Rings,int Count,FQuat Lie=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Foot);
        const FQuat Pose=Kit.Turn(Lie);
        const FRing* Line=Rings.begin();
        const int Rows=int(Rings.size());
        // Which way the wall looks, out and along, over the nearest rise from here on.
        auto Slant=[&](int J,int Step)
        {
            for(;J>=0 && J+1<Rows;J+=Step)
                if(Line[J+1].Z>Line[J].Z)return FVector2D(Line[J+1].Z-Line[J].Z,Line[J].R-Line[J+1].R).GetSafeNormal();
            return FVector2D(0.,0.);
        };
        for(int K=0;K<Count;++K)
        {
            const double Own=.9+.2*Quirk(Foot,K);
            for(int J=0;J<Rows;++J)
            {
                const FRing& Each=Line[J];
                const FVector2D Look=(Slant(J-1,-1)+Slant(J,1)).GetSafeNormal();
                const int Here=Mesh.P.Num();
                for(const int Far:{0,1})
                {
                    const V Out=Compass((K+(Far?.8:.2))*2.*Pi/Count)*Look.X+Lift(Look.Y);
                    Mesh.Vertex(Base+Pose.RotateVector(Compass((K+Far)*2.*Pi/Count)*Each.R+Lift(Each.Z)),
                        Pose.RotateVector(Out),Lit(Each.Tone,Far?.8*Own:Own));
                }
                if(!J || Each.Z<=Line[J-1].Z)continue;
                Stitch(Mesh,Here-2,Here-1,Here+1);
                Stitch(Mesh,Here-2,Here+1,Here);
            }
        }
    }
    // The head of a cask, made of six boards that are let in below a rim of sixteen staves. It lies
    // Z along the axis, and Side is 1 if it looks that way and -1 if it looks back.
    void Barrelhead(int Id,V Foot,double Z,double R,double Side,const Paint& Wood,FQuat Lie)
    {
        if(!Ornate)return;
        // Each board lies between two chords of the ring, and reaches these places on it.
        static constexpr int Chords[][5]={{-2,-1,0,1,2},{-3,-2,2,3},{-4,-3,3,4},{-5,-4,4,5},{-6,-5,5,6},{6,7,8,9,10}};
        auto& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Foot);
        const FQuat Pose=Kit.Turn(Lie);
        const int Salt=Side>0.?20:40,Twist=int(8.*Quirk(Foot,Salt));
        for(int K=0;K<6;++K)
        {
            const Paint Board=Lit(Wood,.88+.24*Quirk(Foot,Salt+1+K));
            const int First=Mesh.P.Num(),Corners=K%5?4:5;
            for(int J=0;J<Corners;++J)
                Mesh.Vertex(Base+Pose.RotateVector(Compass((Chords[K][J]+Twist)*.5*Eighth)*R+Lift(Z)),Pose.RotateVector(Lift(Side)),Board);
            for(int J=2;J<Corners;++J)Stitch(Mesh,First,First+J-1,First+J);
        }
    }
    // A turned finial on the end of a pole. R is the girth of its ball.
    void Knob(int Id,V Spot,double R,const Paint& Tone)
    {
        const Paint Deep=Lit(Tone,.55),Crest=Gleam(Tone,.3);
        Thrown(Id,Spot,{{-1.9*R,.5*R,Deep},{-1.75*R,.74*R,Tone},{-1.55*R,.74*R,Tone},{-1.4*R,.42*R,Deep},{-1.05*R,.5*R,Deep},{-.6*R,.9*R,Tone},
            {-.05*R,1.04*R,Tone},{.5*R,.8*R,Crest},{.9*R,.34*R,Tone},{1.5*R,.1*R,Crest},{1.62*R,0.,Crest}},12);
    }

    // One plump grain, from its seat to its point.
    void Kernel(Reef::FReefMesh& Mesh,V Root,V Tip,double R,int Sides,const Paint& Low,const Paint& High) const
    {
        static constexpr double Swell[][2]={{0.,0.},{.26,1.},{.66,.84},{1.,0.}};
        const V Run=Tip-Root,Side=Athwart(Run),Over=(Run^Side).GetSafeNormal();
        Weave(Mesh,3,Sides,[&](int J,int K)
            {
                const double A=-K*2.*Pi/Sides;
                return Root+Run*Swell[J][0]+(Side*cos(A)+Over*sin(A))*(R*Swell[J][1]);
            },
            [&](int J,int){return Melt(Low,High,Swell[J][0]);});
    }
    // The beard that springs from the point of a grain. Bow pushes its middle aside.
    void Awn(Reef::FReefMesh& Mesh,V Root,V Tip,V Bow,double R,const Paint& Low,const Paint& High) const
    {
        const V Run=Tip-Root,Side=Athwart(Run),Over=(Run^Side).GetSafeNormal();
        Weave(Mesh,2,3,[&](int J,int K)
            {
                const double T=J*.5,A=-K*2.*Pi/3.;
                return Root+Run*T+Bow*(4.*T*(1.-T))+(Side*cos(A)+Over*sin(A))*(R*(1.-T));
            },
            [&](int J,int){return Melt(Low,High,J*.5);});
    }
    // A leaf of five lobes, in a clean fan round its heart and lit as a shallow dome. It
    // looks along the X of Lie and hangs with its point down.
    void Leaflet(Reef::FReefMesh& Mesh,V Heart,FQuat Lie,double Size,const Paint& Vein,const Paint& Rim) const
    {
        static constexpr double Lobes[][2]={{0.,.66},{-.6,.7},{-.96,.05},{-.42,-.18},{0.,-1.05},{.42,-.18},{.96,.05},{.6,.7}};
        const int First=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Heart),Kit.Heading.RotateVector(Lie.GetAxisX()),Vein);
        for(const auto& At:Lobes)
            Mesh.Vertex(Kit.At(Heart+Lie.RotateVector(V(-.09,At[0],At[1])*Size)),
                Kit.Heading.RotateVector(Lie.RotateVector(V(1.,.42*At[0],.42*At[1]).GetSafeNormal())),Rim);
        for(int K=0;K<8;++K)Stitch(Mesh,First,First+1+K,First+1+(K+1)%8);
    }
    // One loose corner of cloth in one clean triangle. Its first two points are sewn on.
    void Flap(Reef::FReefMesh& Silk,V A,V B,V Tip,const Paint& Sewn,const Paint& Loose) const
    {
        const V P=Kit.At(A),Q=Kit.At(B),End=Kit.At(Tip),Way=((Q-P)^(End-P)).GetSafeNormal();
        const int K=Silk.P.Num();
        Silk.Vertex(P,Way,Sewn);Silk.Vertex(Q,Way,Sewn);Silk.Vertex(End,Way,Loose);
        Silk.Tri(K,K+2,K+1);
    }

    // One stone of a four-centred arch. Curve holds half the span and the heights of the
    // spring, the knee and the crown. The stone goes from U0 to U1 along it, and its joints
    // stand square to it. Cheeks tells which joints show, 1 for the lower and 2 for the upper.
    void Voussoir(int Id,const FBay& F,double S,const double (&Curve)[4],double U0,double U1,double Rear,double Front,double Tall,const Paint& Tone,int Cheeks)
    {
        if(!Ornate)return;
        const V Facing=F.Turn.GetAxisX();
        const Paint Shade=Lit(Tone,.84);
        V Foot[2],Out[2];
        for(const int End:{0,1})
        {
            const double U=End?U1:U0,W=1.-U;
            Foot[End]=V(0.,S*Curve[0]*W*(W+1.44*U),W*W*Curve[1]+2.*U*W*Curve[2]+U*U*Curve[3]);
            Out[End]=V(0.,2.*S*(W*(Curve[2]-Curve[1])+U*(Curve[3]-Curve[2])),Curve[0]*(2.*W-1.44*(1.-2.*U))).GetSafeNormal();
        }
        auto On=[&](int End,double Grow,double X){return F.At(Foot[End]+Out[End]*Grow+V(X,0.,0.));};
        const V Up0=F.Turn.RotateVector(Out[0]),Up1=F.Turn.RotateVector(Out[1]);
        Cell(Id,{On(0,0.,Front),Facing,Shade},{On(1,0.,Front),Facing,Shade},{On(1,Tall,Front),Facing,Tone},{On(0,Tall,Front),Facing,Tone});
        Cell(Id,{On(0,0.,Rear),-Facing,Shade},{On(1,0.,Rear),-Facing,Shade},{On(1,Tall,Rear),-Facing,Tone},{On(0,Tall,Rear),-Facing,Tone});
        Cell(Id,{On(0,0.,Rear),-Up0,Shade},{On(1,0.,Rear),-Up1,Shade},{On(1,0.,Front),-Up1,Shade},{On(0,0.,Front),-Up0,Shade});
        Cell(Id,{On(0,Tall,Rear),Up0,Tone},{On(1,Tall,Rear),Up1,Tone},{On(1,Tall,Front),Up1,Tone},{On(0,Tall,Front),Up0,Tone});
        for(const int End:{0,1})
        {
            if(!(Cheeks&(End+1)))continue;
            const V Away=(Facing^(End?Up1:Up0))*(End?S:-S);
            Cell(Id,{On(End,0.,Rear),Away,Shade},{On(End,0.,Front),Away,Shade},{On(End,Tall,Front),Away,Tone},{On(End,Tall,Rear),Away,Tone});
        }
    }
    // Stones of a four-centred arch, laid over a flat structural lintel. Spring is
    // the lowest point, at the jambs, and Crown the highest. Every other stone is longer and
    // stands prouder than the next, and only those show their cheeks.
    void Arch(int Id,const FBay& F,double Half,double Spring,double Crown,int Count=5)
    {
        if(!Ornate)return;
        const double Curve[4]={Half,Spring,Crown-(Crown-Spring)*.12,Crown};
        for(const double S:{-1.,1.})for(int K=0;K<Count;++K)
        {
            const bool Short=K%2>0;
            Voussoir(Id,F,S,Curve,double(K)/Count,(K+1.)/Count,Short?-5.:-7.,Short?7.:9.,Short?29.:35.,Short?Butter:Coping,Short?0:K+1==Count?1:3);
        }
        // The key is a wedge that hangs a little below the rest.
        const V Facing=F.Turn.GetAxisX(),Up(0.,0.,1.);
        const Paint Shade=Lit(Amber,.84),Worn=Lit(Amber,1.06);
        auto On=[&](double Y,double Rise,double X){return F.At(V(X,Y,Crown+Rise));};
        Cell(Id,{On(-9.5,-4.,12.),Facing,Shade},{On(9.5,-4.,12.),Facing,Shade},{On(13.5,35.,12.),Facing,Worn},{On(-13.5,35.,12.),Facing,Worn});
        Cell(Id,{On(-9.5,-4.,-5.),-Facing,Shade},{On(9.5,-4.,-5.),-Facing,Shade},{On(9.5,2.,-5.),-Facing,Shade},{On(-9.5,2.,-5.),-Facing,Shade});
        Cell(Id,{On(-9.5,-4.,-5.),-Up,Shade},{On(9.5,-4.,-5.),-Up,Shade},{On(9.5,-4.,12.),-Up,Shade},{On(-9.5,-4.,12.),-Up,Shade});
        Cell(Id,{On(-13.5,35.,-1.),Up,Worn},{On(13.5,35.,-1.),Up,Worn},{On(13.5,35.,12.),Up,Worn},{On(-13.5,35.,12.),Up,Worn});
        for(const double S:{-1.,1.})
        {
            const V Side=F.Turn.RotateVector(V(0.,S*.995,-.102));
            Cell(Id,{On(S*9.5,-4.,-5.),Side,Shade},{On(S*9.5,-4.,12.),Side,Shade},{On(S*13.5,35.,12.),Side,Worn},{On(S*13.5,35.,-5.),Side,Worn});
        }
        // A gilded stud, cut in four facets.
        const V Stud=On(0.,16.,16.6),Points[]={On(6.6,16.,11.6),On(0.,29.,11.6),On(-6.6,16.,11.6),On(0.,3.,11.6)};
        for(int K=0;K<4;++K)Shard(Id,Points[K],Points[(K+1)%4],Stud,Gilt);
    }
    // Alternating long and short stones up one side of an opening.
    void Jamb(int Id,const FBay& F,double Edge,double Toward,double Top)
    {
        constexpr int Rows=5;
        const double Pitch=Top/Rows;
        for(int K=0;K<Rows;++K)
            Dress(Id,F,V(-2.,Edge,K*Pitch+1.),V(6.,Edge+Toward*(K%2?20.:34.),(K+1)*Pitch-1.),K%2?Butter:Coping);
    }
    // A doorway in one go, seen from one side. Both jambs may be other panels.
    void Portal(int Over,int Left,int Right,const FBay& F,double Half,double Crown=Head)
    {
        Arch(Over,F,Half,Crown-26.,Crown);
        Jamb(Left,F,-Half,-1.,Crown-28.);
        Jamb(Right,F,Half,1.,Crown-28.);
    }
    // Dressed stones round an outside corner. SX and SY point away from the wall.
    void Quoins(int Id,V Corner,double SX,double SY,double Lo,double Hi)
    {
        if(!Ornate)return;
        const int Rows=FMath::Max(2,FMath::RoundToInt32((Hi-Lo)/54.));
        const double Pitch=(Hi-Lo)/Rows;
        for(int K=0;K<Rows;++K)
        {
            const double Long=K%2?28.:52.,Deep=K%2?52.:28.;
            Trim(Id,Corner+V(SX*6.,SY*6.,Lo+K*Pitch+1.),Corner+V(-SX*Long,-SY*Deep,Lo+(K+1)*Pitch-1.),K%2?Butter:Coping);
        }
    }
    // Tiles or boards over a finished floor. The slab shows in the joints.
    void Paved(int Id,double X0,double X1,double Y0,double Y1,double Z,int Nx,int Ny,const Paint& A,const Paint& B,const Paint& D)
    {
        if(!Ornate)return;
        const double Ax=FMath::Min(X0,X1),Ay=FMath::Min(Y0,Y1),Dx=FMath::Abs(X1-X0)/Nx,Dy=FMath::Abs(Y1-Y0)/Ny;
        for(int J=0;J<Nx;++J)for(int K=0;K<Ny;++K)
        {
            const int Mix=(J*7+K*5+J*K)%5;
            const double X=Ax+J*Dx+1.2,Y=Ay+K*Dy+1.2;
            Leaf(Id,V(X,Y,Z),V(X+Dx-2.4,Y,Z),V(X+Dx-2.4,Y+Dy-2.4,Z),V(X,Y+Dy-2.4,Z),Mix<2?A:Mix<4?B:D);
        }
    }
    // Plinth below and string course above. They line up all the way round, and
    // the default height keeps the string on the wall and off the slab it carries.
    void Courses(int Id,const FBay& F,double Y0,double Y1,bool Ground=true,double Top=Under+8.)
    {
        if(Ground)
        {
            Dress(Id,F,V(-2.,Y0,Bed),V(9.,Y1,38.),Plinth);
            Dress(Id,F,V(-2.,Y0,38.),V(6.,Y1,46.),Amber);
        }
        Dress(Id,F,V(-2.,Y0,Top-31.),V(5.,Y1,Top-22.),Amber);
        Dress(Id,F,V(-2.,Y0,Top-22.),V(9.,Y1,Top-10.),Coping);
    }
    // A few proud and a few sunken blocks break up a big wall. Cosmetic stream only.
    // Lights are the middles of windows, and no stone comes within Clear of one.
    void Ashlar(int Id,const FBay& F,double Y0,double Y1,double Lo,double Hi,int Count,int Seed,
        std::initializer_list<double> Lights={},double Clear=46.)
    {
        if(!Ornate)return;
        FRandomStream Mason(Seed);
        for(int K=0;K<Count;++K)
        {
            const double Wide=Mason.FRandRange(18.f,37.f),Room=FMath::Max(1.,Y1-Y0-2.*Wide-6.);
            const double Y=Y0+Wide+3.+Room*Mason.FRand(),Z=Lo+(Hi-Lo)*(K+.2+.6*Mason.FRand())/Count;
            const double Tall=K%4==1?9.:13.;
            bool Free=true;
            for(const double Light:Lights)Free=Free && FMath::Abs(Y-Light)>Wide+Clear;
            if(!Free)continue;
            Dress(Id,F,V(-3.,Y-Wide,Z-Tall),V(K%4==2?3.5:2.,Y+Wide,Z+Tall),K%4==0?Amber:K%4==2?Coping:Butter);
        }
    }
    // Ivy climbs out of one corner of a wall and thins as it goes.
    void Creeper(int Id,const FBay& F,double Y,double Z,double Wide,double Tall,int Count,int Seed)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        FRandomStream Vine(Seed);
        // The stem winds up through the middle of its leaves.
        TArray<FGirth,TInlineAllocator<16>> Stem;
        for(int K=0;K<=8;++K)
        {
            const double U=K/8.,Thick=2.3-1.6*U;
            Stem.Add({F.At(V(1.6,Y+.34*Wide*(1.-.8*U)*sin(5.*U+Seed),Z+.96*Tall*U-4.)),Thick,Thick,Blend(Oak,Ivy,.6*U)});
        }
        Grown(Mesh,Stem,F.Turn.GetAxisX(),4);
        for(int K=0;K<Count;++K)
        {
            const double U=(K+.5)/Count,Spread=Wide*(1.-.8*U),Size=Vine.FRandRange(9.f,18.f)*(1.-.35*U);
            const V Spot(2.+Vine.FRandRange(0.f,5.f),Y+Spread*(2.*Vine.FRand()-1.),Z+Tall*U);
            const FQuat Hang=F.Turn*FQuat(V::ForwardVector,Vine.FRandRange(-1.f,1.f))*FQuat(V::UpVector,.2);
            const double Hand=K%2?1.:-1.;
            for(const int J:{0,1})
            {
                // The smaller one of each pair grows beside the other, on the side that is
                // turned away from the wall.
                const Paint Leafage=K%3==0?Fennel:Blend(Ivy,Fennel,.25*U);
                Leaflet(Mesh,F.At(Spot)+Hang.RotateVector(V(J?-1.:1.6,-J*Size,J*Hand*Size*.55)),Hang*FQuat(V::ForwardVector,J*Hand*.8),
                    Size*(J?.64:1.02),Blend(Leafage,Fennel,.5),Lit(Leafage,(J?.62:.78)+.16*U));
            }
        }
    }
    // A pointed light with leaded panes. The glass is one sheet, and the stones round its
    // head follow the curve and meet in a point.
    void Lancet(int Id,const FBay& F,double Sill,double Half,double Tall,const Paint& Pane)
    {
        if(!Ornate)return;
        constexpr int Parts=4;
        constexpr double Deep=8.,Broad=11.;
        const double Spring=Sill+Tall;
        const V Facing=F.Turn.GetAxisX();
        // Joint K on a curve that runs Grow outside the edge of the glass. Every curve ends
        // over the middle, whatever its radius is.
        auto Lean=[&](int K,double Grow){return acos(Half/(2.*Half+Grow))*K/Parts;};
        auto On=[&](double S,int K,double Grow,double X)
        {
            const double A=Lean(K,Grow),R=2.*Half+Grow;
            return F.At(V(X,S*(R*cos(A)-Half),Spring+R*sin(A)));
        };
        auto Out=[&](double S,int K,double Grow)
        {
            const double A=Lean(K,Grow);
            return F.Turn.RotateVector(V(0.,S*cos(A),sin(A)));
        };

        // The lamp stands behind the heart of the pane, and it smoulders at the lead.
        const bool Burns=Pane.Color.A>.1f;
        Paint Heart=Gleam(Pane,Burns?.4:.1),Rim=Burns?Blend(Pane,Ember,.5):Lit(Pane,.7);
        if(Burns)
        {
            Heart.Color.A=.24f;
            Rim.Color.A=.13f;
        }
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        auto Put=[&](V Spot,const Paint& Tone){Mesh.Vertex(Kit.At(Spot),Kit.Heading.RotateVector(Facing),Tone);};
        Put(F.At(V(2.5,0.,Sill+.62*Tall)),Heart);
        for(const double S:{-1.,1.})Put(F.At(V(2.5,S*Half,Sill)),Rim);
        for(int K=0;K<=Parts;++K)Put(On(1.,K,0.,2.5),Rim);
        for(int K=Parts-1;K>=0;--K)Put(On(-1.,K,0.,2.5),Rim);
        const int Last=Mesh.P.Num()-1;
        for(int K=First+1;K<=Last;++K)Stitch(Mesh,First,K,K<Last?K+1:First+1);

        for(const double S:{-1.,1.})
        {
            for(int K=0;K<Parts;++K)
            {
                const Paint Tone=K%2?Butter:Coping,Shade=Lit(Tone,.82);
                const V In0=-Out(S,K,0.),In1=-Out(S,K+1,0.),Up0=Out(S,K,Broad),Up1=Out(S,K+1,Broad);
                Cell(Id,{On(S,K,Broad,Deep),Facing,Tone},{On(S,K+1,Broad,Deep),Facing,Tone},{On(S,K+1,0.,Deep),Facing,Shade},{On(S,K,0.,Deep),Facing,Shade});
                Cell(Id,{On(S,K,0.,Deep),In0,Shade},{On(S,K+1,0.,Deep),In1,Shade},{On(S,K+1,0.,1.),In1,Shade},{On(S,K,0.,1.),In0,Shade});
                Cell(Id,{On(S,K,Broad,Deep),Up0,Tone},{On(S,K+1,Broad,Deep),Up1,Tone},{On(S,K+1,Broad,-1.),Up1,Tone},{On(S,K,Broad,-1.),Up0,Tone});
            }
            Bar(Id,F,V(-1.,S*Half,Sill),V(Deep,S*(Half+Broad),Spring),Coping,1);
        }
        Bar(Id,F,V(-1.,-Half-15.,Sill-12.),V(15.,Half+15.,Sill),Coping);
        Bar(Id,F,V(2.,-2.,Sill),V(6.,2.,Spring+Half*1.6),Tar,1);
        for(const double Z:{Spring,Sill+Tall*.5})Bar(Id,F,V(2.,-Half,Z-2.),V(6.,Half,Z+2.),Tar,2);
    }
    // A plank shutter with two ledges and a brace, folded back on the wall.
    void Shutter(int Id,const FBay& F,double Y0,double Y1,double Lo,double Hi,const Paint& Tone)
    {
        Dress(Id,F,V(1.,Y0,Lo),V(6.,Y1,Hi),Tone);
        for(double Z:{Lo+16.,Hi-16.})Dress(Id,F,V(5.,Y0+3.,Z-5.),V(9.,Y1-3.,Z+5.),Linen);
        Beam(Id,F.At(V(7.,Y0+8.,Lo+22.)),F.At(V(7.,Y1-8.,Hi-22.)),3.,8.,Linen);
    }

    // ---- Cloth and light --------------------------------------------------
    // The region's wind, seen from inside the abbey.
    V Breeze() const {return Kit.Heading.UnrotateVector(Compass(2.51));}
    // A swallow-tailed grocer's banner with an ear of barley down the middle.
    void Banner(int Id,const FBay& F,double Top,double Half,double Drop,const Paint& Field,const Paint& Hem)
    {
        if(!Ornate)return;
        constexpr int Rows=7;
        auto Fold=[&](double U,double W,double Proud)
        {
            // Pleats open toward the tails, and the whole cloth leans a little on the wind.
            const double Ease=5.*U*sin(5.*U+1.3*W)+2.2*U*sin(4.4*W+.7);
            return F.At(V(15.+Proud+Ease,W*Half,Top-Drop*U*(1.-.16*U*(1.-FMath::Abs(W)))));
        };
        auto Facing=[&](double U,double W)
        {
            const V Along=Fold(U,W+.02,0.)-Fold(U,W-.02,0.),Up=Fold(U-.01,W,0.)-Fold(U+.01,W,0.);
            return Kit.Heading.RotateVector((Along^Up).GetSafeNormal());
        };
        auto Slack=[&](double U){return .0034*Drop*U;};
        Dress(Id,F,V(-2.,-Half-8.,Top-3.),V(19.,Half+8.,Top+4.),Tar);
        for(double S:{-1.,1.})Bulb(Id,F.At(V(15.,S*(Half+10.),Top)),V(6.),Gilt,8);
        // The cloth from side to side. A seam is laid twice, once in either dye.
        static constexpr double Seams[]={-1.,-.75,-.5,-.5,-.17,.17,.5,.5,.75,1.};
        auto& Silk=Kit.Ribbon(Id);
        Weave(Silk,9,Rows,[&](int J,int K){return Fold(double(K)/Rows,Seams[J],0.);},
            [&](int J,int K)
            {
                const double U=double(K)/Rows;
                return Sway(Lit(J<3 || J>6?Hem:Field,.86+.16*U),Slack(U));
            },F.Turn.GetAxisX());

        auto Put=[&](double U,double W,double Light)
        {
            Silk.Vertex(Kit.At(Fold(U,W,1.8)),Facing(U,W),Sway(Lit(Linen,Light),Slack(U)));
        };
        // How far along a grain its two shoulders are, and how broad.
        static constexpr double Plump[][2]={{.3,1.},{.68,.74}};
        for(int K=0;K<7;++K)
        {
            // Grains in two rows, and one at the tip. Each is a clean fan round its own heart.
            const double S=K==6?0.:K%2?1.:-1.,U=K==6?.17:.28+.075*K,W=.2*S;
            auto Rib=[&](double T,double Side,double Light)
            {
                Put(U+FMath::Lerp(.06,-.055,T),W*FMath::Lerp(.5,1.5,T)+.13*Side,Light);
            };
            const int Heart=Silk.P.Num();
            Rib(.42,0.,1.08);
            Rib(0.,0.,.7);
            for(const int J:{0,1})Rib(Plump[J][0],Plump[J][1],.84);
            Rib(1.,0.,.96);
            for(const int J:{1,0})Rib(Plump[J][0],-Plump[J][1],.84);
            for(int J=0;J<6;++J)Stitch(Silk,Heart,Heart+1+J,Heart+1+(J+1)%6);
            // And its beard.
            const int Point=Silk.P.Num();
            for(const double Side:{-.022,.022})Put(U-.045,W*1.42+Side,.9);
            Put(U-.13,W*1.95,.96);
            Stitch(Silk,Point,Point+1,Point+2);
        }
        Weave(Silk,4,1,[&](int J,int I){return Fold(.3+.13*J,I?.03:-.03,1.4);},
            [&](int J,int){return Sway(Lit(Linen,.8),Slack(.3+.13*J));},F.Turn.GetAxisX());
    }
    // A long pennant in two colours, flying down the wind.
    void Pennant(int Id,V Knot,double Long,double Half,const Paint& Upper,const Paint& Lower)
    {
        if(!Ornate)return;
        constexpr int Parts=10;
        const V Wind=Breeze(),Aside=Wind^V::UpVector;
        // The lower edge, the seam in either dye and the upper edge.
        static constexpr double Seams[]={-1.,0.,0.,1.};
        Weave(Kit.Ribbon(Id),3,Parts,[&](int J,int K)
            {
                const double U=double(K)/Parts;
                return Knot+Wind*(Long*U)+Aside*(.035*Long*U*sin(7.*U+.4*Seams[J]))+
                    Lift(Seams[J]*Half*(1.-.78*U)-.16*Long*U*U+.05*Long*U*sin(6.*U));
            },
            [&](int J,int K)
            {
                const double U=double(K)/Parts;
                return Sway(Lit(J<2?Lower:Upper,.82+.22*U),2.2*U);
            },Aside);
    }
    // Grocers' bunting. It comes down when either end does.
    void Bunting(int First,int Second,V From,V To,double Sag,int Flags)
    {
        const int Id=Kit.Tether(First,Second);
        if(!Ornate)return;
        auto Cord=[&](double U){return FMath::Lerp(From,To,U)-Lift(4.*Sag*U*(1.-U));};
        const V Run=(To-From).GetSafeNormal2D(),Face=Run^V::UpVector;
        TArray<FGirth,TInlineAllocator<16>> Rope;
        for(int K=0;K<=12;++K)Rope.Add({Cord(K/12.),1.5,1.5,Tar});
        Grown(Kit.Art(Id),Rope,Face,3);
        const double Wide=.36/Flags;
        auto& Silk=Kit.Ribbon(Id);
        for(int K=0;K<Flags;++K)
        {
            // Two triangles fan out from the tip, and the light turns over the fold between them.
            const double U=(K+.5)/Flags;
            const Paint& Dye=K%3==0?Red:K%3==1?Yellow:Linen;
            const int Corner=Silk.P.Num();
            for(int J=-1;J<2;++J)
                Silk.Vertex(Kit.At(Cord(U+J*Wide)),Kit.Heading.RotateVector((Face+Run*(.4*J)).GetSafeNormal()),Sway(Lit(Dye,J?.84:1.02),.12));
            Silk.Vertex(Kit.At(Cord(U)-Lift(38.)),Kit.Heading.RotateVector(Face),Sway(Dye,1.1));
            for(int J=0;J<2;++J)Stitch(Silk,Corner+J,Corner+J+1,Corner+3);
        }
    }
    // Hook is the fixing point. Every lantern hangs from its own panel. It is blown glass
    // between a foot and a hood of iron, and it burns hottest round the middle.
    void Lantern(int Id,V Hook,double Drop,double R)
    {
        if(!Ornate)return;
        constexpr uint32 Hue=0xff8a2e;
        const V Heart=Hook-Lift(Drop);
        Kit.Rod(Id,Hook,Heart+Lift(1.2*R),1.6,Tar,5);
        Kit.Kindle(Id,Kit.At(Heart),R,Hue);
        const FLinearColor Flame=Reef::Dye(Hue,.62f);
        const Paint Coal(Flame),Hot(FMath::Lerp(Flame,Reef::Dye(0xffb840,1.f),.66f)),Warm(FMath::Lerp(Flame,Reef::Dye(0xffce6a,1.f),.43f));
        const Paint Dark=Lit(Iron,.8),Bright=Gleam(Gilt);
        constexpr int Sides=10;
        Thrown(Id,Heart,{{-1.86*R,0.,Bright},{-1.58*R,.12*R,Gilt},{-1.3*R,.34*R,Dark},{-1.05*R,.62*R,Dark}},Sides);
        Thrown(Id,Heart,{{-1.1*R,.5*R,Coal},{-.72*R,.92*R,Coal},{-.06*R,1.03*R,Hot},{.62*R,.88*R,Warm},{1.*R,.6*R,Coal}},Sides);
        Thrown(Id,Heart,{{.97*R,.6*R,Dark},{.9*R,1.05*R,Dark},{1.*R,1.03*R,Bright},{1.18*R,.42*R,Dark},{1.3*R,0.,Dark}},Sides);
    }
    // A forged bracket with a lantern. The arm tapers into a curl, and a scroll carries it
    // from below. The lowest point is 3.4 R under Z.
    void Sconce(int Id,const FBay& F,double Y,double Z,double R)
    {
        if(!Ornate)return;
        auto On=[&](double X,double Up){return F.At(V(X*R,Y,Z+Up*R));};
        const Paint Worn=Gleam(Iron,.16);
        const V Side=F.Turn.GetAxisY();
        TArray<FGirth,TInlineAllocator<16>> Arm,Scroll;
        Arm.Add({On(-.06,-.05),2.7,3.6,Iron});
        Arm.Add({On(.7,0.),2.1,2.8,Iron});
        Arm.Add({On(1.45,.03),1.8,2.2,Worn});
        Arm.Add({On(2.,.12),1.6,1.7,Worn});
        Arm.Add({On(2.3,.4),1.4,1.4,Worn});
        Arm.Add({On(2.16,.66),1.2,1.1,Iron});
        Arm.Add({On(1.9,.62),.9,.8,Iron});
        Arm.Add({On(1.84,.46),0.,0.,Iron});
        Scroll.Add({On(-.06,-1.56),2.3,2.6,Iron});
        Scroll.Add({On(.32,-1.42),2.,2.2,Iron});
        Scroll.Add({On(.74,-1.04),1.7,1.9,Worn});
        Scroll.Add({On(1.04,-.54),1.5,1.7,Iron});
        Scroll.Add({On(1.2,-.04),1.4,1.5,Iron});
        Grown(Kit.Art(Id),Arm,Side,4);
        Grown(Kit.Art(Id),Scroll,Side,4);
        Bar(Id,F,V(-1.,Y-3.6,Z-1.95*R),V(1.8,Y+3.6,Z+.45*R),Iron);
        Lantern(Id,F.At(V(R*1.9,Y,Z)),R*1.5,R);
    }

    // ---- Parapets and stairs ----------------------------------------------
    // A continuous sill, broad merlons and firing gaps. The bay stands on the
    // walkway with its centre line down the middle of the parapet.
    void Battlement(int Id,const FBay& F,double Half,int Count,double Broad,double Sill=54.,double Top=138.)
    {
        Stone(Id,F,V(-14.,-Half,0.),V(14.,Half,Sill),Honey);
        Dress(Id,F,V(-18.,-Half,Sill-5.),V(18.,Half,Sill+2.),Coping);
        for(int K=0;K<Count;++K)
        {
            const double Y=Half*((2.*K+1.)/Count-1.),Reach=Broad*.5;
            Stone(Id,F,V(-14.,Y-Reach,Sill),V(14.,Y+Reach,Top),Honey);
            Dress(Id,F,V(-19.,Y-Reach-5.,Top-8.),V(19.,Y+Reach+5.,Top+2.),Coping);
            Dress(Id,F,V(-10.,Y-Reach-1.,Top+2.),V(10.,Y+Reach+1.,Top+9.),Butter);
            // A blind cross, the old sign of the house.
            Dress(Id,F,V(13.,Y-3.,Sill+15.),V(15.5,Y+3.,Top-19.),Amber);
            Dress(Id,F,V(13.,Y-12.,Top-42.),V(15.5,Y+12.,Top-36.),Amber);
        }
    }
    // A plain low wall for a corner that needs cover but no firing gaps.
    void Breastwork(int Id,const FBay& F,double Y0,double Y1,double Tall)
    {
        Stone(Id,F,V(-12.,Y0,0.),V(12.,Y1,Tall),Honey);
        Dress(Id,F,V(-17.,Y0,Tall-7.),V(17.,Y1,Tall+2.),Coping);
    }
    // A solid board rail along a level edge or beside a stair. Side points across.
    void Fence(int Id,V From,V To,V Side,double Tall,const Paint& Board,const Paint& Cap)
    {
        if(((To-From)^Side).Z<0.)Swap(From,To);
        const FQuat Lie=FRotationMatrix::MakeFromXY(To-From,Side).ToQuat();
        const V Mid=(From+To)*.5,Rise=Lie.GetAxisZ();
        const double Long=(To-From).Size();
        Kit.Solid(Id,Mid+Rise*(Tall*.5),V(Long*.5,7.,Tall*.5),Board,Lie);
        if(!Ornate)return;
        Kit.Box(Id,Mid+Rise*(Tall+1.),V(Long*.5+3.,11.,4.),Cap,Lie);
        Kit.Box(Id,Mid+Rise*(Tall*.5),V(Long*.5,8.5,3.),Cap,Lie);
        const int Posts=FMath::Max(2,FMath::RoundToInt32(Long/115.));
        for(int K=0;K<=Posts;++K)
            Kit.Box(Id,FMath::Lerp(From,To,double(K)/Posts)+Rise*(Tall*.5),V(5.,9.5,Tall*.5),Cap,Lie);
    }
    // Masonry below a stair, from its foot out to Fill. Lo is the ground it stands
    // on, and the stair's own slab covers the slope.
    void Wedge(int Id,const FBay& Foot,double Slope,double Fill,double Deep,double Half,double Lo,int Seed)
    {
        const double A=atan(Slope),Long=(Fill-Deep*sin(A))/cos(A),Near=Long*cos(A)+8.;
        const double Top=Near*Slope-20.,Late=(Near+Fill)*.5,Last=Late*Slope-20.;
        const FQuat Climb(V::RightVector,-A);
        Kit.Block(Id,Foot.At(Climb.GetAxisX()*(Long*.5)-Climb.GetAxisZ()*((Deep+15.)*.5)),V(Long*.5,Half,(Deep-15.)*.5),Foot.Turn*Climb);
        Kit.Block(Id,Foot.At(V((Near+Fill)*.5,0.,(Top+Lo)*.5)),V((Fill-Near)*.5,Half,(Top-Lo)*.5),Foot.Turn);
        Kit.Block(Id,Foot.At(V((Late+Fill)*.5,0.,(Last+Top)*.5)),V((Fill-Late)*.5,Half,(Last-Top)*.5),Foot.Turn);
        if(!Ornate)return;
        FRandomStream Mason(Seed);
        const double Start=FMath::Max(0.,(Lo+12.)/Slope),End=Fill*Slope-12.,Low=Start*Slope-12.;
        for(double S:{-1.,1.})
        {
            const double Y=S*(Half+2.);
            const V P0=Foot.At(V(Start,Y,Lo)),P1=Foot.At(V(Fill,Y,Lo)),P2=Foot.At(V(Fill,Y,End)),P3=Foot.At(V(Start,Y,Low));
            if(Low-Lo<.1)
            {
                // On a finished floor the slope runs out to nothing, and this side has three corners.
                if(S<0.)Shard(Id,P0,P1,P2,Honey);
                else Shard(Id,P0,P2,P1,Honey);
            }
            else if(S<0.)Leaf(Id,P0,P1,P2,P3,Honey);
            else Leaf(Id,P3,P2,P1,P0,Honey);
            const FBay Face(Foot.At(V(0.,Y,0.)),Foot.Turn*FQuat(V::UpVector,S*Quarter));
            for(int K=0;K<7;++K)
            {
                // Along the wall, Y of the face runs against S.
                const double U=Fill*(.34+.09*K),Z=Lo+(U*Slope-34.-Lo)*Mason.FRandRange(.25f,.9f),Wide=Mason.FRandRange(17.f,30.f);
                Dress(Id,Face,V(-3.,-S*(U-Wide),Z-10.),V(2.5,-S*(U+Wide),Z+10.),K%3==0?Amber:K%3==1?Butter:Coping);
            }
            Dress(Id,Face,V(-2.,-S*(Start+64.),Lo),V(6.,-S*Fill,Lo+(Lo<0.?66.:22.)),Plinth);
        }
        Leaf(Id,Foot.At(V(Fill,-Half,Lo)),Foot.At(V(Fill,Half,Lo)),Foot.At(V(Fill,Half,End)),Foot.At(V(Fill,-Half,End)),Honey);
    }
    // A stone stair on solid ground, with nothing hollow underneath.
    int Flight(V Start,double Yaw,double Run,double Rise,double Width,int Seed)
    {
        const int Id=Kit.Stairs(Start,Yaw,Run,Rise,Width,Coping,Amber);
        Wedge(Id,FBay(Start,Yaw),Rise/Run,Run,260.,Width*.5-3.,Bed,Seed);
        return Id;
    }

    // ---- Signs of the house -----------------------------------------------
    // One ear of barley on a turned seat. Three rows of plump grains wind up the straw, one
    // more crowns it, and a long beard bows out of the point of each.
    void Ear(int Id,V Foot,V Aim,double Long,const Paint& Grain)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const double L=Long;
        const V Axis=Aim.GetSafeNormal(),Side=(Axis^V(.31,.95,.08)).GetSafeNormal(),Out=Axis^Side;
        const Paint Husk=Lit(Blend(Grain,Stubble,.45),.72),Ripe=Blend(Grain,Golden,.7);
        Thrown(Id,Foot,{{-.03*L,.07*L,Husk},{.02*L,.082*L,Grain},{.05*L,.052*L,Husk},{.09*L,.028*L,Husk},{.68*L,.014*L,Grain}},8,1.,
            FQuat::FindBetweenNormals(V::UpVector,Axis));
        for(int J=0;J<10;++J)
        {
            const double Slim=1.-.05*J,A=J*2.*Pi/3.+.18*J;
            const V D=J<9?Side*cos(A)+Out*sin(A):V::ZeroVector;
            const V Root=Foot+Axis*(L*(.34+.045*J))+D*(.014*L),Tip=Root+(Axis*.17+D*.062)*(L*Slim);
            Kernel(Mesh,Root,Tip,.045*L*Slim,5,Husk,Ripe);
            Awn(Mesh,Tip-Axis*(.02*L),Tip+(Axis*.3+D*.17)*(L*Slim),D*(-.02*L),.01*L,Ripe,Lit(Grain,.8));
        }
    }
    // The harvest wheel. A turned rim holds eight plump grains with a crease down each of
    // them, a beard stands between every two, and a boss swells out of the middle.
    void Wheel(int Id,const FBay& F,V Heart,double R,const Paint& Rim,const Paint& Core)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Middle=F.At(Heart),Out=F.Turn.GetAxisX();
        const FQuat Lie=F.Turn*Outward();
        const Paint Deep=Lit(Rim,.5),Crest=Gleam(Rim,.25),Husk=Lit(Rim,.62),Ripe=Blend(Rim,Golden,.4);
        Paint Hot=Gleam(Core,.3);
        Hot.Color.A=Core.Color.A;
        Thrown(Id,Middle,{{-.1*R,1.04*R,Deep},{0.,1.07*R,Rim},{.05*R,1.055*R,Rim},{.078*R,R,Crest},{.05*R,.945*R,Rim},{0.,.93*R,Deep},{-.1*R,.95*R,Deep}},
            R>60.?36:R>30.?28:20,1.,Lie);
        Thrown(Id,Middle,{{-.04*R,.37*R,Deep},{.045*R,.375*R,Rim},{.085*R,.345*R,Crest},{.06*R,.305*R,Deep},
            {.06*R,.305*R,Blend(Core,Rim,.35)},{.115*R,.2*R,Core},{.135*R,0.,Hot}},R>30.?20:12,1.,Lie);
        // Along a grain: its place, its breadth and its height. Across it: the two lobes on
        // either side of the crease, and their light.
        static constexpr double Swell[][3]={{0.,0.,0.},{.16,.62,.55},{.42,1.,1.},{.74,.72,.72},{1.,0.,0.}};
        static constexpr double Lobes[][3]={{-1.,0.,.7},{-.52,1.,1.06},{0.,.62,.82},{.52,1.,1.06},{1.,0.,.7}};
        for(int K=0;K<8;++K)
        {
            const double A=K*Eighth,B=A+.5*Eighth;
            const V D=F.Turn.RotateVector(V(0.,cos(A),sin(A))),E=F.Turn.RotateVector(V(0.,-sin(A),cos(A)));
            Weave(Mesh,4,4,[&](int J,int I)
                {
                    return Middle+D*(R*(.36+.57*Swell[J][0]))+E*(.135*R*Swell[J][1]*Lobes[I][0])+
                        Out*(R*(.085*Swell[J][2]*Lobes[I][1]-.01));
                },
                [&](int J,int I){return Lit(Blend(Husk,Ripe,.35+1.4*Swell[J][0]*(1.3-Swell[J][0])),Lobes[I][2]);},Out);
            // The beard has two facets, lit as one round spike.
            const V Ray=F.Turn.RotateVector(V(0.,cos(B),sin(B))),Cross=F.Turn.RotateVector(V(0.,-sin(B),cos(B)));
            const int Point=Mesh.P.Num();
            for(const int S:{-1,0,1})
                Mesh.Vertex(Kit.At(Middle+Ray*(.42*R)+Cross*(.024*S*R)+Out*(S?0.:.045*R)),
                    Kit.Heading.RotateVector((Out+Cross*S).GetSafeNormal()),Lit(Rim,S?.6:.95));
            Mesh.Vertex(Kit.At(Middle+Ray*(.9*R)+Out*(.012*R)),Kit.Heading.RotateVector(Out),Crest);
            for(const int S:{0,1})Stitch(Mesh,Point+S,Point+S+1,Point+3);
        }
    }

    // ---- Thatch -----------------------------------------------------------
    // One tongue of loose straw. It swells out of the layer that it lies on, narrows to a
    // round end and curls over there. Root is the middle of its upper edge on the slope,
    // and Rise is how high it lies. It stays flat enough for the mason to comb.
    void Tongue(int Id,V Root,V Across,V Down,V Out,double Half,double Long,double Rise,const Paint& Tone)
    {
        if(!Ornate)return;
        // How far down each row lies at its sides and in its middle, how high, how broad, in
        // how much light, and how far it already looks down the slope.
        static constexpr double Comb[][6]={{0.,0.,0.,1.,.88,-.05},{.52,.52,1.,1.,1.,0.},{.84,.93,.8,.93,1.06,.14},{.92,1.,-5.,.84,.56,4.}};
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(const int J:{0,1,2,2,3})for(int K=-1;K<2;++K)
        {
            const auto& Row=Comb[J];
            const V Spot=Root+Across*(K*Half*Row[3])+Down*(Long*Row[K?0:1])+Out*(Rise+Row[2]-(K?.6:0.));
            Mesh.Vertex(Kit.At(Spot),Kit.Heading.RotateVector((Out+Across*(.17*K)+Down*Row[5]).GetSafeNormal()),Lit(Tone,Row[4]));
        }
        // The last two rows are the curl. It has corners of its own, and so has its shade.
        for(const int J:{0,3,9})for(int K=0;K<2;++K)
        {
            const int A=First+J+K;
            Stitch(Mesh,A,A+1,A+4);
            Stitch(Mesh,A,A+4,A+3);
        }
    }
    // One layer of a pitched roof, which laps the layer below it. Lip is the middle of its
    // lower edge on the slope. It is pale there, and dark where the next layer covers it.
    void Layer(int Id,V Lip,V Along,V Climb,V Out,double Half,double Long,double Rise,const Paint& Tone,int Turn)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Cells=FMath::Max(1,FMath::RoundToInt32(Half/60.)),Wide=Cells+1;
        auto Row=[&](double Up,double Z,double Light,V Way)
        {
            for(int K=0;K<Wide;++K)
            {
                // Sun and rain were not even along the roof, and no comb runs quite straight.
                const double Worn=Light*(1.+.05*sin(2.3*K+1.9*Turn));
                Mesh.Vertex(Kit.At(Lip+Along*(Half*(2.*K/Cells-1.))+Climb*Up+Out*Z),
                    Kit.Heading.RotateVector((Way+Along*(K%2?.05:-.05)).GetSafeNormal()),Lit(Tone,Worn));
            }
        };
        auto Join=[&](int Lower,int Upper)
        {
            for(int K=0;K<Cells;++K)
            {
                Stitch(Mesh,Lower+K,Lower+K+1,Upper+K+1);
                Stitch(Mesh,Lower+K,Upper+K+1,Upper+K);
            }
        };
        Row(0.,Rise,1.04,Out-Climb*.14);
        Row(.6*Long,Rise-2.2,.98,Out);
        Row(Long,Rise-6.,.62,Out+Climb*.04);
        Join(First,First+Wide);
        Join(First+Wide,First+2*Wide);
        // The cut edge rolls under.
        Row(0.,Rise,1.04,Out-Climb*.5);
        Row(-1.5,Rise-9.,.56,Out*.1-Climb);
        Join(First+3*Wide,First+4*Wide);
    }
    // A bolster of straw, laid in pairs of corners like the kit's own lathe, so that the
    // mason combs it too. Side points across it, and Wide and Deep are half its breadth
    // that way and square to it. Cut closes its far end as well as the near one.
    void Bolster(int Id,V From,V To,V Side,double Wide,double Deep,const Paint& Tone,int Sides=10,bool Cut=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Way=(To-From).GetSafeNormal(),Over=Way^Side;
        auto Rim=[&](int K){const double A=K*2.*Pi/Sides;return Side*(cos(A)*Wide)+Over*(sin(A)*Deep);};
        const int First=Mesh.P.Num();
        for(int K=0;K<=Sides;++K)
        {
            const double A=K*2.*Pi/Sides;
            const V Out=Kit.Heading.RotateVector((Side*(cos(A)/Wide)+Over*(sin(A)/Deep)).GetSafeNormal());
            Mesh.Vertex(Kit.At(From+Rim(K)),Out,Tone);
            Mesh.Vertex(Kit.At(To+Rim(K)),Out,Tone);
            if(!K)continue;
            const int Here=First+2*K;
            Stitch(Mesh,Here-2,Here,Here+1);
            Stitch(Mesh,Here-2,Here+1,Here-1);
        }
        Weather(Mesh,First,.66,1.05);
        for(const bool Far:{false,true})
        {
            if(Far && !Cut)break;
            const int Heart=Mesh.P.Num();
            const V End=Far?To:From,Out=Kit.Heading.RotateVector(Far?Way:-Way);
            Mesh.Vertex(Kit.At(End),Out,Tone);
            for(int K=0;K<Sides;++K)Mesh.Vertex(Kit.At(End+Rim(K)),Out,Lit(Tone,.74));
            for(int K=0;K<Sides;++K)Stitch(Mesh,Heart,Heart+1+K,Heart+1+(K+1)%Sides);
        }
    }
    // One pitch of a roof. Low and High are the middles of its eave and its ridge
    // on the upper face, and Along runs down the ridge. At 46 degrees nobody can
    // stand on it. One of the two pitches also carries the ridge roll.
    void Pitch(int Id,V Low,V High,V Along,double Half,int Seed,bool Roll)
    {
        const V Climb=(High-Low).GetSafeNormal();
        V Out=Along^Climb;
        if(Out.Z<0.)Out=-Out;
        const FQuat Lie=FRotationMatrix::MakeFromXZ(Along,Out).ToQuat();
        const double Long=(High-Low).Size();
        Kit.Solid(Id,(Low+High)*.5-Out*8.,V(Half,Long*.5,8.),Straw,Lie);
        if(!Ornate)return;

        FRandomStream Reeds(Seed);
        auto Spot=[&](double X,double Y,double Z){return Low+Along*X+Climb*Y+Out*Z;};
        const int Rows=FMath::Max(3,FMath::RoundToInt32(Long/118.)),Tufts=FMath::Max(3,FMath::RoundToInt32(Half/25.));
        const double Step=Long/Rows,Wide=Half/Tufts;
        for(int J=0;J<Rows;++J)
        {
            // Each layer of straw laps the one below it and ends in loose tongues.
            Layer(Id,Spot(0.,J*Step-5.,0.),Along,Climb,Out,Half+3.,Step+10.,11.5,Blend(Straw,Reed(J+2),.6),Seed+J);
            for(int K=0;K<Tufts;++K)
            {
                const double Reach=Reeds.FRandRange(9.f,21.f);
                Tongue(Id,Spot((2.*K+1.-Tufts)*Wide,J*Step+6.+.6*Reach,0.),Along,-Climb,Out,Wide-1.2,2.*Reach,11.6,Reed(J+K));
            }
        }
        // Rolled verges, a rolled eave, the rafters and one purlin.
        for(double S:{-1.,1.})Bolster(Id,Spot(S*(Half+3.),-4.,-2.),Spot(S*(Half+3.),Long+3.,-2.),Along,7.5,14.5,Stubble);
        Bolster(Id,Spot(-Half-3.,1.,-8.),Spot(Half+3.,1.,-8.),Climb,8.,10.,Stubble,8);
        const int Rafters=FMath::Max(2,FMath::RoundToInt32(Half/58.));
        for(int K=0;K<Rafters;++K)
            Kit.Box(Id,Spot(Half*((2.*K+1.)/Rafters-1.),Long*.5,-20.),V(5.,Long*.5-6.,5.),Oak,Lie);
        Kit.Box(Id,Spot(0.,Long*.44,-28.),V(Half,6.,6.),Tar,Lie);

        // A cut ridge, scalloped along the edge and pegged with crossed hazel.
        const int Cuts=FMath::Max(2,FMath::RoundToInt32(Half/23.));
        Layer(Id,Spot(0.,Long-52.,0.),Along,Climb,Out,Half+5.,60.,18.,Golden,Seed);
        for(int K=0;K<Cuts;++K)
        {
            const double X=Half*((2.*K+1.)/Cuts-1.),Turn=K%2?13.:-13.;
            Tongue(Id,Spot(X,Long-49.,0.),Along,-Climb,Out,.84*Half/Cuts,24.,16.4,K%2?Golden:Reed(1));
            Lath(Id,Spot(X-Turn,Long-46.,15.6),Spot(X+Turn,Long-4.,13.2),Out,2.,3.4,Tar);
        }
        if(Roll)Bolster(Id,High+Lift(17.)-Along*(Half+9.),High+Lift(17.)+Along*(Half+9.),V(Along.Y,-Along.X,0.),14.,12.,Golden,10,true);
    }
    // Boards, studs and the wheel fill the end of a pitched roof. The bay stands
    // on the middle of the wall face. Eave and Peak are heights, Half the span.
    void Gable(int Id,const FBay& F,double Half,double Eave,double Peak,const Paint& Fill,double Sign)
    {
        if(!Ornate)return;
        const double Tall=Peak-Eave;
        const V A=F.At(V(1.,-Half,Eave)),B=F.At(V(1.,Half,Eave)),D=F.At(V(1.,0.,Peak));
        Shard(Id,A,B,D,Fill);
        const V Inward=F.Turn.RotateVector(V(-18.,0.,0.));
        Shard(Id,B+Inward,A+Inward,D+Inward,Ash);
        for(int K=-3;K<=3;++K)
        {
            const double Y=Half*K*.235;
            Dress(Id,F,V(1.,Y-5.,Eave),V(6.,Y+5.,Eave+Tall*(1.-FMath::Abs(Y)/Half)-6.),Oak);
        }
        Dress(Id,F,V(-4.,-Half,Eave-8.),V(9.,Half,Eave+8.),Oak);
        Dress(Id,F,V(1.,-Half*.56,Eave+Tall*.42),V(8.,Half*.56,Eave+Tall*.42+11.),Oak);
        for(double S:{-1.,1.})
            Beam(Id,F.At(V(9.,S*(Half+16.),Eave-16.*Tall/Half)),F.At(V(9.,0.,Peak+2.)),13.,20.,Tar);
        if(Sign>0.)
        {
            // Low on the boards, so that a hoist has room above it. The wheel is let into a
            // turned board with a raised rim.
            const double Reach=Sign*1.18,Z=Eave+Reach+14.;
            Thrown(Id,F.At(V(9.,0.,Z)),{{0.,Reach,Lit(Tar,.7)},{2.6,Reach,Tar},{4.4,Reach-2.4,Ash},{3.,Reach-5.,Lit(Red,.62)},
                {2.,.8*Reach,Red},{2.,0.,Lit(Red,1.06)}},32,1.,F.Turn*Outward());
            Wheel(Id,F,V(13.,0.,Z),Sign,Gilt,Glow);
        }
        Ear(Id,F.At(V(7.,0.,Peak+14.)),V(0.,0.,1.),86.,Straw);
    }
    // A thatched cone. Two crossed plates make the eave solid all the way round and
    // end where the straw does, so it shelters the floor below from above. Two more
    // boxes step up along the slope. The caller puts something on the peak.
    void Cone(int Id,V Eave,double R,double H,int Seed)
    {
        for(double Twist:{0.,Eighth})Kit.Block(Id,Eave+Lift(H*.03),V(R*.73,R*.73,H*.03),FQuat(V::UpVector,Twist));
        Kit.Block(Id,Eave+Lift(H*.18),V(R*.58,R*.58,H*.12),FQuat(V::UpVector,Eighth));
        Kit.Block(Id,Eave+Lift(H*.46),V(R*.34,R*.34,H*.16));
        if(!Ornate)return;
        constexpr int Rows=6,Steps=32;
        FRandomStream Reeds(Seed);
        auto& Mesh=Kit.Art(Id);
        const V Foot=Kit.At(Eave);
        Mesh.Lathe(Foot,0.,0.,0.,R,Straw,Steps);
        Mesh.Hoop(Foot+Lift(3.),R,9.,Stubble,Steps,6);
        for(int K=0;K<12;++K)
            Kit.Box(Id,Eave+Compass(K*Pi/6.)*(R*.52)-Lift(5.),V(R*.46,5.,6.),Oak,FQuat(V::UpVector,K*Pi/6.));
        Mesh.Hoop(Foot-Lift(7.),R*.62,6.,Tar,24,4);
        for(int J=0;J<Rows;++J)
        {
            // Each layer is pale at its lip and dark where the next one laps it. The lip rolls
            // under, and tongues of loose straw hang over all but the last two.
            const double T0=double(J)/Rows,T1=(J+1.)/Rows,Rim=R*(1.-T0)+9.,Neck=FMath::Max(3.,R*(1.-T1)+1.);
            const double Lip=H*T0,Top=H*T1+4.,Mid=FMath::Lerp(Lip,Top,.6),Waist=FMath::Lerp(Rim,Neck,.6);
            const Paint Tone=Blend(Straw,Reed(J%3==0?1:J%3==1?0:2),.6),Worn=Lit(Tone,.97);
            Course(Id,Eave,Lip,Mid,Rim,Waist,Lit(Tone,1.05),Worn,Steps);
            Course(Id,Eave,Mid,Top,Waist,Neck,Worn,Lit(Tone,.6),Steps);
            Thrown(Id,Eave,{{Lip-7.,Rim-6.,Lit(Tone,.5)},{Lip-2.5,Rim+1.,Lit(Tone,.86)},{Lip+2.,Rim-.6,Lit(Tone,1.05)}},Steps);
            if(J>3)continue;
            const int Tufts=FMath::RoundToInt32(2.*Pi*Rim/54.);
            for(int K=0;K<Tufts;++K)
            {
                const double Reach=Reeds.FRandRange(10.f,21.f);
                const V D=Compass((K+.5*(J%2))*2.*Pi/Tufts),Fall=(D*R-Lift(H)).GetSafeNormal(),Out=(D*H+Lift(R)).GetSafeNormal();
                Tongue(Id,Eave+D*Rim+Lift(Lip)-Fall*(.7*Reach),V::UpVector^D,Fall,Out,Pi*Rim/Tufts-1.3,2.*Reach,2.2,Reed(J+K+2));
            }
        }
        // The peak is tied off with a red cord.
        Thrown(Id,Eave,{{H-22.,29.,Lit(Golden,.8)},{H-13.,23.,Golden},{H-5.,16.6,Lit(Golden,.7)},{H+1.,15.4,Golden},{H+9.,15.,Golden},
            {H+15.,11.,Lit(Golden,1.05)},{H+17.,0.,Lit(Golden,.8)}},14);
        Mesh.Hoop(Foot+Lift(H-3.),17.,3.6,Red,14,5);
    }
    // One tier of a square hat of straw. Thatch does not fold, so its hips are rounded over. It
    // is laid in pairs of corners, and the mason combs it right round. A0 and A1 run from the
    // middle to a side. Only the lowest tier shows its underside.
    void Hipped(int Id,V C,double Lo,double Hi,double A0,double A1,const Paint& Low,const Paint& High,bool Lowest)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        // Three corners to a hip, where it begins, in its middle and where it ends. It takes up
        // a sixth of the way from a corner to the middle of the side.
        auto Look=[](int K){return Compass((K/3+.5*(K%3))*Quarter);};
        auto Plan=[&](int K){return Compass((K/3+.5)*Quarter)*1.1737973+Look(K)*.17;};
        const int First=Mesh.P.Num();
        for(int K=0;K<=12;++K)
        {
            const V Out=Kit.Heading.RotateVector((Look(K)*(Hi-Lo)+Lift((Plan(K)|Look(K))*(A0-A1))).GetSafeNormal());
            Mesh.Vertex(Kit.At(C+Plan(K)*A0+Lift(Lo)),Out,Low);
            Mesh.Vertex(Kit.At(C+Plan(K)*A1+Lift(Hi)),Out,High);
            if(!K)continue;
            const int Here=First+2*K;
            Stitch(Mesh,Here-2,Here,Here+1);
            Stitch(Mesh,Here-2,Here+1,Here-1);
        }
        if(!Lowest)return;
        const int Base=Mesh.P.Num();
        for(int K=0;K<12;++K)Mesh.Vertex(Kit.At(C+Plan(K)*A0+Lift(Lo)),V(0.,0.,-1.),High);
        for(int K=1;K<11;++K)Stitch(Mesh,Base,Base+K,Base+K+1);
    }

    // ---- Goods ------------------------------------------------------------
    // All of these are drawn only. The part that carries them brings the collider.
    // Sixteen staves under four hoops, with a boarded head. A cask that is laid on its side
    // shows both of its ends.
    void Cask(int Id,V Foot,double R,double H,const Paint& Stave,FQuat Pose=FQuat::Identity)
    {
        if(!Ornate)return;
        constexpr int Sides=16;
        const bool Laid=!Pose.IsIdentity();
        // How far out the wood lies. The staves are jointed and bent under the two inner hoops,
        // and swell a little more toward the belly.
        auto Girth=[&](double Z)
        {
            const double T=FMath::Min(Z,H-Z)/H;
            return R*(T<.27?.84+.139*T/.27:.979+.021*(T-.27)/.23);
        };
        auto Bend=[&](double Z,double Light){return FRing{Z,Girth(Z),Lit(Stave,Light)};};
        const double Low=.27*H,High=.73*H;
        Cooper(Id,Foot,{Bend(Laid?.9:0.,.86),Bend(Low,1.05),Bend(Low,1.05),Bend(.5*H,1.1),Bend(High,1.05),Bend(High,1.05),Bend(H-.9,.92)},Sides,Pose);
        // A hoop lies along the wood and runs out into it toward the belly. Its outer edge stands
        // proud, is rubbed bright and rolls over into the wood as well, so nothing shows behind.
        const Paint Dull=Lit(Iron,.7),Bright=Gleam(Iron,.07);
        for(const double U:{.07,.27,.73,.93})
        {
            const double Lo=U*H-3.2,Hi=U*H+3.2,Crest=U<.5?Lo+1.5:Hi-1.5;
            Thrown(Id,Foot,{{Lo,Girth(Lo)-.3,U<.5?Bright:Dull},{Crest,Girth(Crest)+1.2,Iron},{Hi,Girth(Hi)-.3,U<.5?Dull:Bright}},Sides,1.,Pose);
        }
        // The rim begins where the staves end. It is worn round outside and cut square within.
        const Paint Rim=Gleam(Stave,.12),Shade=Lit(Stave,.55);
        Thrown(Id,Foot,{{H-.9,Girth(H-.9),Stave},{H,.822*R,Rim},{H,.785*R,Rim},{H-4.2,.765*R,Shade}},Sides,1.,Pose);
        Barrelhead(Id,Foot,H-4.,.78*R,1.,Ash,Pose);
        if(!Laid)return;
        Thrown(Id,Foot,{{4.2,.765*R,Shade},{0.,.785*R,Rim},{0.,.822*R,Rim},{.9,Girth(.9),Stave}},Sides,1.,Pose);
        Barrelhead(Id,Foot,4.,.78*R,-1.,Ash,Pose);
    }
    // One skin from the ground over the full belly, through the tie and out into the frill.
    void Sack(int Id,V Foot,double R,double H,double Yaw,const Paint& Cloth,const Paint& Tie)
    {
        if(!Ornate)return;
        // Height, girth and light of every row.
        static constexpr double Fill[][3]={{0.,0.,.5},{.01,.55,.56},{.08,.9,.74},{.26,1.03,.93},{.46,1.03,1.},{.62,.94,1.04},{.76,.7,.95},
            {.87,.23,.6},{.94,.31,.9},{1.06,.45,1.05},{.98,.2,.5}};
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const FQuat Lie(V::UpVector,Yaw);
        Weave(Mesh,10,12,[&](int J,int K)
            {
                // It bulges where the grain has settled, and gathers in folds toward the tie.
                const double A=-K*Pi/6.,Fold=J<4?1.+.05*sin(3.*A+1.):1.+(J>5?.1:.035)*(K%2?1.:-1.);
                return Foot+Lie.RotateVector(V(cos(A)*R,sin(A)*.84*R,0.)*(Fill[J][1]*Fold))+Lift(Fill[J][0]*H);
            },
            [&](int J,int K){return Lit(Cloth,Fill[J][2]*(J>5 && K%2==0?.86:1.));});
        Weather(Mesh,First,.72);
        Thrown(Id,Foot,{{.835*H,.25*R,Lit(Tie,.7)},{.87*H,.33*R,Tie},{.905*H,.26*R,Lit(Tie,.8)}},10);
    }
    // The bay stands on the middle of its foot.
    void Crate(int Id,const FBay& F,V Half,const Paint& Tone,const Paint& Batten)
    {
        const double H=Half.Z*2.;
        Dress(Id,F,V(-Half.X,-Half.Y,0.),V(Half.X,Half.Y,H),Tone);
        for(double S:{-1.,1.})
        {
            Dress(Id,F,V(-Half.X-2.,S*Half.Y*.6-6.,0.),V(Half.X+2.,S*Half.Y*.6+6.,H+2.),Batten);
            Dress(Id,F,V(-Half.X-2.5,-Half.Y-2.5,H*(.5+S*.38)-5.),V(Half.X+2.5,Half.Y+2.5,H*(.5+S*.38)+5.),Batten);
        }
    }
    // A woven basket, heaped over the brim. Every course of the wall passes in front of one stake
    // and behind the next, and is lit as if it were round. The one in the middle is dark.
    void Basket(int Id,V Foot,double R,double H,const Paint& Fruit,const Paint& Other,int Count=8)
    {
        if(!Ornate)return;
        constexpr int Stakes=16;
        const int Rows=H>30.?5:3;
        auto& Mesh=Kit.Art(Id);
        auto Out=[](int K){return Compass(-K*2.*Pi/Stakes);};
        for(int J=0;J<Rows;++J)
        {
            const int First=Mesh.P.Num();
            for(int K=0;K<Stakes;++K)
            {
                const Paint Cane=Lit(J==Rows/2?Oak:Ash,((J+K)%2?.7:1.06)*(.8+.2*(J+1.)/Rows));
                for(const int Up:{0,1})
                {
                    const double T=double(J+Up)/Rows;
                    Mesh.Vertex(Kit.At(Foot+Out(K)*(R*(1.-.28*FMath::Cube(1.-T)))+Lift(T*H)),
                        Kit.Heading.RotateVector((Out(K)+Lift(Up?.45:-.55)).GetSafeNormal()),Cane);
                }
            }
            for(int K=0;K<Stakes;++K)
            {
                const int Here=First+2*K,Next=First+2*((K+1)%Stakes);
                Stitch(Mesh,Here,Next,Next+1);
                Stitch(Mesh,Here,Next+1,Here+1);
            }
        }
        // The rim is bound with cane that leans over it, from the wall up and down again to the
        // dark bed that the fruit lies in. How far out each ring is, how high, and its light:
        static constexpr double Brim[][3]={{-.4,-3.6,.6},{3.4,-.8,.95},{1.,3.2,1.1},{-3.2,.6,.5}};
        Weave(Mesh,4,Stakes,[&](int J,int K)
            {
                return J<4?Foot+Out(K)*(R+Brim[J][0])+Lift(H+Brim[J][1]):Foot+Lift(H+.03*R);
            },
            [&](int J,int K){return J>2?Lit(Tar,.5):Lit((J+K)%2?Oak:Blend(Oak,Ash,.6),Brim[J][2]);});
        const double Size=.27*R;
        for(int K=0;K<Count;++K)
        {
            // Fruit lies every way up, and has a hollow where its stalk was.
            const Paint& Peel=K%3==1?Other:Fruit;
            Thrown(Id,Foot+Compass(K*2.4)*(R*.68*FMath::Sqrt((K+.3)/Count))+Lift(H+R*.1),{{-.6*Size,.8*Size,Lit(Peel,.5)},{.24*Size,Size,Lit(Peel,.94)},
                {.8*Size,.62*Size,Gleam(Peel,.08)},{.68*Size,0.,Lit(Peel,.55)}},8,1.,FQuat(Compass(1.9*K),.3));
        }
    }
    // Something loose that was tipped out, like grain or earth. It runs from a blunt crest down
    // to a thin foot, at the slope that it takes by itself, and a few soft furrows lie in its
    // flanks. Boxed, it fills four walls. Otherwise it lies round. The bay stands in the middle
    // of the foot, and Size holds half its breadth both ways and its height.
    void Heap(int Id,const FBay& F,V Size,int Sides,bool Boxed,const Paint& Tone)
    {
        if(!Ornate)return;
        // How far from the crest each ring lies, how high, and in how much light.
        static constexpr double Rings[][3]={{1.,0.,.74},{.76,.17,.92},{.46,.6,1.},{.19,.93,1.05},{0.,1.,1.07}};
        auto Furrow=[](int J,double A){return J==1 || J==2?sin(3.*A+.8)+.6*sin(5.*A):0.;};
        Weave(Kit.Art(Id),4,Sides,[&](int J,int K)
            {
                const double A=-K*2.*Pi/Sides,T=Rings[J][0];
                const V D=Compass(A);
                // Along a wall it stands a little uneven. On a floor its foot wanders instead.
                const double Reach=T*(Boxed?FMath::Lerp(1.,1./D.GetAbsMax(),T*T):1.+.05*sin(3.*A+.8));
                const double Rise=Rings[J][1]+.05*Furrow(J,A)+(Boxed && J==0?.06*(1.+sin(2.*A+.6)):0.);
                return F.At((D*Reach+V(-.07*(1.-T),.07*(1.-T),Rise))*Size);
            },
            [&](int J,int K){return Lit(Tone,Rings[J][2]*(1.+.05*Furrow(J,-K*2.*Pi/Sides)));});
    }
    // One bound sheaf. Its cut end is at Foot and its ears are at Tip. The straw lies in twelve
    // ribs, and no two sheaves have quite the same ones.
    void Bundle(int Id,V Foot,V Tip,double R,const Paint& Band)
    {
        if(!Ornate)return;
        constexpr int Ribs=12;
        auto& Mesh=Kit.Art(Id);
        const V Run=Tip-Foot;
        const double H=Run.Size();
        const V Axis=Run/H;
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Axis);
        const bool Stands=Axis.Z>.5;
        // Which way every rib looks, how far out it lies, and where its straw starts and ends.
        V Out[Ribs],Look[Ribs],Base[Ribs],Crown[Ribs];
        double Rib[Ribs];
        for(int K=0;K<Ribs;++K)
        {
            Out[K]=Pose.RotateVector(Compass(-K*2.*Pi/Ribs));
            Rib[K]=(K%2?.93:1.01)+.05*Quirk(Foot,K);
            Base[K]=Foot+Out[K]*(R*Rib[K]);
            // A sheaf that stands is cut level with the floor.
            if(Stands)Base[K]-=Axis*((Base[K].Z-Foot.Z)/Axis.Z);
            Crown[K]=Foot+Axis*((K%2?.818:.782)*H)+Out[K]*(R*Rib[K]);
        }
        if(!Stands)
        {
            // The cut end of one that lies down shows. It is pale round the edge and dark in the heart.
            const int Heart=Mesh.P.Num();
            Mesh.Vertex(Kit.At(Foot+Axis*(.06*R)),Kit.Heading.RotateVector(-Axis),Smoke);
            for(int K=0;K<Ribs;++K)
                Mesh.Vertex(Kit.At(Base[K]),Kit.Heading.RotateVector((Out[K]*.5-Axis).GetSafeNormal()),Lit(Blend(Stubble,Golden,.4),K%2?.74:1.05));
            for(int K=0;K<Ribs;++K)Stitch(Mesh,Heart,Heart+1+K,Heart+1+(K+1)%Ribs);
        }
        // The straw below the tie and above it. Either half is laid in pairs of corners along it, so
        // that the mason combs it. It is darkest under the tie, and a little dark under the ears.
        for(const bool Upper:{false,true})
        {
            const int First=Mesh.P.Num();
            for(int K=0;K<=Ribs;++K)
            {
                const int J=K%Ribs;
                const double Light=K%2?.8:1.04;
                const V Waist=Foot+Axis*(.455*H)+Out[J]*(.55*R);
                Look[J]=Kit.Heading.RotateVector((Out[J]*((Upper?.345:.455)*H)+Axis*((Upper?-.45:.45)*R)).GetSafeNormal());
                Mesh.Vertex(Kit.At(Upper?Waist:Base[J]),Look[J],Lit(Upper?Straw:Stubble,(Upper?.8:1.)*Light));
                Mesh.Vertex(Kit.At(Upper?Crown[J]:Waist),Look[J],Lit(Upper?Golden:Straw,(Upper?.84:.78)*Light));
                if(!K)continue;
                const int Here=First+2*K;
                Stitch(Mesh,Here-2,Here,Here+1);
                Stitch(Mesh,Here-2,Here+1,Here-1);
            }
        }
        // The ears take over where the straw ends, in the same ribs, and the sun runs on over the seam.
        // Their mass rounds over into the middle. How far up each ring is, how far out, and its tone:
        static constexpr double Dome[][3]={{0.,0.,.98},{.88,.9,1.02},{.935,.6,1.06},{.967,0.,.7}};
        const int Seam=Mesh.P.Num();
        Weave(Mesh,3,Ribs,[&](int J,int K)
            {
                return J?Foot+Axis*(H*Dome[J][0])+Out[K]*(R*Dome[J][1]*(1.7*Rib[K]-.7)):Crown[K];
            },
            [&](int J,int K){return Lit(J<3?Golden:Straw,Dome[J][2]*(K%2?.76:1.04));});
        for(int K=0;K<Ribs;++K)Mesh.N[Seam+K]=Look[K];

        // Knot points to the side of the sheaf that shows, which is up, or outward if it leans on others.
        const V Knot=(V::UpVector-Axis*Axis.Z).GetSafeNormal(1.e-4,Pose.GetAxisY()),Cross=Axis^Knot;
        // Two ears stand in the middle, and five nod over the edge on that side. Each is one skin from
        // its root down in the mass to the end of its beard. How far out, how far up and how stout:
        static constexpr double Nod[2][4][3]=
        {
            {{.22,.92,.92},{.4,1.06,1.},{.54,1.115,.22},{.8,1.19,0.}},
            {{.68,.845,.92},{1.1,.955,1.},{1.4,.988,.22},{2.05,1.03,0.}}
        };
        const int Ears=Mesh.P.Num();
        for(int K=0;K<7;++K)
        {
            const auto& Arc=Nod[K>1?1:0];
            const double Own=Quirk(Foot,20+K),Long=.84+.16*Quirk(Foot,30+K),A=K>1?1.02*(K-4)+.36*(Own-.5):2.6*K-1.2+Own;
            const V Lean=Knot*cos(A)+Cross*sin(A);
            const Paint Ripe=K%3?Golden:Blend(Golden,Stubble,.3);
            auto Cut=[&](int J,const Paint& Tone)
            {
                const double Far=R*FMath::Lerp(Arc[0][0],Arc[J][0],Long),Rise=H*FMath::Lerp(Arc[0][1],Arc[J][1],Long);
                return FGirth{Foot+Axis*Rise+Lean*Far,.16*R*Arc[J][2],.13*R*Arc[J][2],Tone};
            };
            const FGirth Line[]={Cut(0,Lit(Straw,.7)),Cut(1,Lit(Ripe,1.05)),Cut(2,Ripe),Cut(3,Stubble)};
            Grown(Mesh,Line,Axis^Lean,4);
        }
        Weather(Mesh,Ears,.72,1.06);

        // The tie is drawn into the straw above and below, and knotted. Its two loose ends lie flat,
        // which also tells the mason that this is no palm where cloth sways beside it.
        const Paint Fold=Lit(Band,.7);
        Thrown(Id,Foot,{{.395*H,.58*R,Fold},{.455*H,.69*R,Band},{.515*H,.595*R,Lit(Band,.82)}},Ribs,1.,Pose);
        Thrown(Id,Foot+Axis*(.455*H)+Knot*(.58*R),{{0.,.18*R,Fold},{.16*R,.155*R,Band},{.22*R,0.,Gleam(Band,.15)}},6,1.,FQuat::FindBetweenNormals(V::UpVector,Knot));
        for(const double S:{-1.,1.})
        {
            const V Near=Foot+Axis*(.45*H)+Knot*(.72*R)+Cross*(.04*S*R),End=Foot+Axis*(.285*H)+Knot*(.82*R)+Cross*(.27*S*R);
            Leaf(Id,End-Cross*(.085*R),End+Cross*(.085*R),Near+Cross*(.045*R),Near-Cross*(.045*R),Lit(Band,1.05),Lit(Band,.75));
        }
    }
    // Sheaves stood together to dry. The block is the whole shock.
    int Shock(V Foot,double Yaw,double Size)
    {
        const int Id=Kit.Panel(Part::Prop,110);
        Kit.Block(Id,Foot+Lift(62.*Size),V(52.*Size,52.*Size,72.*Size),FQuat(V::UpVector,Yaw));
        for(int K=0;K<6;++K)
        {
            const V D=Compass(Yaw+K*Pi/3.);
            Bundle(Id,Foot+D*(56.*Size)-Lift(6.),Foot+D*(17.*Size)+Lift((148.+7.*(K%3))*Size),23.*Size,K%2?Red:Yellow);
        }
        return Id;
    }

    // ---- Gatehouse and front ramparts -------------------------------------
    // Index 0 is the -Y side, index 1 the +Y side.
    static double Way(int K){return K?1.:-1.;}
    int GateFront[2]={},GateSide[2]={},GateFlank[2]={},GateRear[2]={},GateLoft[2]={},GatePost[2]={};
    int GateSign=INDEX_NONE;
    // Near and far on the +Y side, then near and far on the -Y side.
    int Rampart[4]={};

    // Two hollow lodges carry an open loft under one big thatched gable.
    void Gatehouse()
    {
        constexpr double Eave=640.,Peak=Eave+470.*Steep;
        int Roof[2]={};
        for(int K:{0,1})
        {
            const double S=Way(K);
            GateFront[K]=Wall(V(1790.,S*110.,Bed),V(1840.,S*430.,Under),Honey);
            GateSide[K]=Wall(V(1350.,S*110.,Bed),V(1790.,S*160.,Under),Honey);
            GateFlank[K]=Wall(V(1350.,S*380.,Bed),V(1790.,S*430.,Under),Honey);
            // The lodge door faces the courtyard.
            GateRear[K]=Wall(V(1300.,S*110.,Bed),V(1350.,S*190.,Under),Honey);
            Mass(GateRear[K],V(1300.,S*350.,Bed),V(1350.,S*430.,Under),Honey);
            Mass(GateRear[K],V(1300.,S*190.,Head),V(1350.,S*350.,Under),Honey);
            GateLoft[K]=Boards(V(1300.,0.,Under),V(1840.,S*430.,WalkZ),Ash,{GateFront[K],GateSide[K],GateFlank[K],GateRear[K]});
            GatePost[K]=Kit.Panel(Part::Timber);
            for(double X:{1318.,1586.,1824.})Mass(GatePost[K],V(X-14.,S*402.,WalkZ),V(X+14.,S*430.,670.),Oak);
            Kit.RestOn(GatePost[K],GateLoft[K]);
            Roof[K]=Kit.Panel(Part::Roof);
            Pitch(Roof[K],V(1570.,S*470.,Eave),V(1570.,0.,Peak),V(1.,0.,0.),335.,9101+K,K==1);
            Kit.RestOn(Roof[K],GatePost[K]);

            const int Crest=Kit.Panel(Part::Masonry);
            Battlement(Crest,FBay(V(1826.,S*215.,WalkZ),0.),215.,2,96.);
            Breastwork(Crest,FBay(V(1700.,S*416.,WalkZ),S*Quarter),-95.,95.,86.);
            Kit.RestOn(Crest,GateLoft[K]);
            // The gates stand open against the front of the lodges.
            const int Door=Kit.Panel(Part::Timber);
            Mass(Door,V(1843.,S*114.,4.),V(1853.,S*222.,262.),Red);
            Kit.RestOn(Door,GateFront[K]);
            if(!Ornate)continue;

            const FBay Face(V(1840.,S*270.,0.),0.),Yard(V(1300.,S*270.,0.),Pi);
            const FBay Outer(V(1570.,S*430.,0.),S*Quarter),Lane(V(1570.,S*110.,0.),-S*Quarter);
            Courses(GateFront[K],Face,-160.,160.);
            Quoins(GateFront[K],V(1840.,S*430.,0.),1.,S,46.,312.);
            Jamb(GateFront[K],FBay(V(1840.,0.,0.),0.),S*110.,S,240.);
            Ashlar(GateFront[K],Face,-150.,150.,60.,300.,5,9110+K);
            Banner(GateFront[K],Face.Shift(S*72.),318.,45.,205.,K?Yellow:Red,K?Red:Yellow);
            Sconce(GateFront[K],Face,-S*14.,296.,13.);
            Courses(GateFlank[K],Outer,-220.,220.);
            Ashlar(GateFlank[K],Outer,-210.,210.,60.,110.,3,9112+K);
            for(double Y:{-105.,105.})Lancet(GateFlank[K],Outer.Shift(Y),122.,25.,84.,Glow);
            Courses(GateSide[K],Lane,-220.,220.);
            Ashlar(GateSide[K],Lane,-200.,200.,60.,300.,6,9114+K);
            Sconce(GateSide[K],Lane,0.,296.,12.);
            Portal(GateRear[K],GateRear[K],GateRear[K],Yard,80.);
            Dress(GateRear[K],Yard,V(-2.,-160.,313.),V(9.,160.,Under-2.),Coping);
            Quoins(GateRear[K],V(1300.,S*430.,0.),-1.,S,46.,312.);
            Paved(GateLoft[K],1302.,1811.,S*2.,S*402.,WalkZ+.7,2,8,Ash,Oak,Straw);
            Trim(GateLoft[K],V(1294.,S*2.,Under-3.),V(1301.,S*430.,WalkZ-1.),Tar);
            Trim(GateLoft[K],V(1839.,S*2.,Under-3.),V(1846.,S*430.,WalkZ-1.),Coping);
            for(double X:{1440.,1570.,1700.})Trim(GateLoft[K],V(X-7.,S*160.,Under-14.),V(X+7.,S*380.,Under+1.),Tar);
            Lantern(GateLoft[K],V(1570.,S*270.,Under),32.,13.);

            // Braces, tie beams and a lamp in the rafters.
            for(double X:{1318.,1586.,1824.})
            {
                Beam(GatePost[K],V(X,S*430.,663.),V(X,0.,663.),15.,18.,Oak);
                Beam(GatePost[K],V(X,S*412.,560.),V(X,S*318.,656.),11.,11.,Ash);
                Trim(GatePost[K],V(X-18.,S*398.,WalkZ),V(X+18.,S*434.,WalkZ+15.),Tar);
            }
            for(double S2:{-1.,1.})Beam(GatePost[K],V(1586.+S2*12.,S*416.,560.),V(1586.+S2*104.,S*416.,658.),11.,11.,Ash);
            Beam(GatePost[K],V(1304.,S*416.,663.),V(1838.,S*416.,663.),16.,18.,Tar);
            Lantern(GatePost[K],V(1586.,S*200.,656.),46.,14.);

            // Straps, studs and half a wheel on each leaf.
            const FBay Hung(V(1853.,S*168.,0.),0.);
            for(double Z:{47.,213.})Strap(Door,Hung,-S*54.,S,Z,103.);
            for(double Y:{-36.,0.,36.})Dress(Door,Hung,V(-1.,Y-1.5,6.),V(1.5,Y+1.5,260.),Tar);
            Dress(Door,Hung,V(-1.,-54.,250.),V(3.,54.,262.),Yellow);
            Wheel(Door,Hung,V(2.,0.,132.),34.,Gilt,Yellow);
        }
        // Flat stones over the road, dressed as two arches.
        const int Arches[2]={Wall(V(1796.,-110.,292.),V(1840.,110.,Under),Honey,{GateFront[0],GateFront[1]}),
            Wall(V(1300.,-110.,292.),V(1344.,110.,Under),Honey,{GateRear[0],GateRear[1]})};
        GateSign=Kit.Panel(Part::Timber);
        const int Loading=Kit.Panel(Part::Timber);
        for(int K:{0,1})
        {
            // Stepped boards follow the slope of the roof behind each gable end.
            const int Id=K?Loading:GateSign;
            const double X=K?1304.:1820.;
            Mass(Id,V(X,-250.,662.),V(X+16.,250.,852.),Ash);
            Mass(Id,V(X,-120.,852.),V(X+16.,120.,990.),Ash);
            Rest(Id,{GatePost[0],GatePost[1]});
        }
        if(!Ornate)return;
        const FBay Road(V(1840.,0.,0.),0.),Court(V(1300.,0.,0.),Pi);
        Arch(Arches[0],Road,110.,244.,292.,6);
        Arch(Arches[1],Court,110.,244.,292.,6);
        for(double S:{-1.,1.})Jamb(GateRear[S>0.?0:1],Court,S*110.,S,240.);
        Gable(GateSign,FBay(V(1836.,0.,0.),0.),430.,660.,1119.,Linen,82.);
        Gable(Loading,FBay(V(1304.,0.,0.),Pi),430.,660.,1119.,Linen,0.);
        Kit.Rod(GateSign,V(1846.,0.,1110.),V(1846.,0.,1392.),4.5,Tar,6);
        Knob(GateSign,V(1846.,0.,1398.),9.,Gilt);
        Pennant(GateSign,V(1846.,0.,1356.),250.,27.,Red,Yellow);
        // A hoist looks over the courtyard. Its load is up, out of everybody's way.
        Dress(Loading,Court,V(-4.,-52.,700.),V(2.,52.,858.),Red);
        for(double Y:{-52.,0.,52.})Dress(Loading,Court,V(0.,Y-4.,700.),V(5.,Y+4.,862.),Tar);
        Hoist(Loading,V(1330.,0.,936.),V(1176.,0.,936.),V(1192.,0.,0.),118.);
    }
    // A strap hinge, forged to a taper with a spearhead at its end. The bay lies on the
    // door. Edge is where it hangs, and Toward the way across.
    void Strap(int Id,const FBay& F,double Edge,double Toward,double Z,double Long)
    {
        if(!Ornate)return;
        // How far along each row lies, half its breadth and the height of its ridge.
        static constexpr double Forge[][3]={{0.,8.4,3.8},{.07,8.,3.8},{.34,5.8,3.5},{.76,4.,3.2},{.81,3.4,3.1},{.86,7.6,3.4},{1.,0.,.8}};
        // Across it, from the door over the ridge and back.
        static constexpr double Brow[][3]={{-1.,0.,.6},{-1.,.42,.86},{0.,1.,1.14},{1.,.42,.86},{1.,0.,.6}};
        Weave(Kit.Art(Id),6,4,[&](int J,int I)
            {
                return F.At(V(Forge[J][2]*(J==6?1.:Brow[I][1]),Edge+Toward*Long*Forge[J][0],Z+Brow[I][0]*Forge[J][1]));
            },
            [&](int,int I){return Lit(Iron,Brow[I][2]);},F.Turn.GetAxisX());
        // The knuckle turns on its pin, and three rivets hold the rest.
        Thrown(Id,F.At(V(1.6,Edge,Z)),{{-12.4,0.,Iron},{-11.4,2.8,Iron},{-9.4,2.,Lit(Iron,.7)},{-8.8,3.6,Iron},{8.8,3.6,Iron},{9.4,2.,Lit(Iron,.7)},
            {11.4,2.8,Iron},{12.4,0.,Gleam(Iron,.2)}},8);
        for(const double T:{.17,.42,.66})
            Thrown(Id,F.At(V(3.,Edge+Toward*Long*T,Z)),{{0.,2.3,Lit(Iron,.7)},{1.3,1.6,Iron},{1.8,0.,Gleam(Iron,.24)}},6,1.,F.Turn*Outward());
    }
    // A gallows beam, its wheel, a taut rope and one sack hoisted most of the way.
    void Hoist(int Id,V Root,V Tip,V Load,double Drop)
    {
        if(!Ornate)return;
        const V Along=(Tip-Root).GetSafeNormal2D();
        Beam(Id,Root,Tip,17.,20.,Oak);
        Beam(Id,FMath::Lerp(Root,Tip,.22)-Lift(74.),FMath::Lerp(Root,Tip,.7)-Lift(8.),12.,12.,Tar);
        const V Hub(Load.X,Load.Y,Tip.Z-27.);
        const FBay Sheave(Hub,atan2(Along.Y,Along.X)+Quarter);
        // The rope runs in a groove between two copper cheeks.
        const Paint Cheek=Gleam(Copper,.2),Hollow=Lit(Copper,.5),Dish=Lit(Copper,.8);
        Thrown(Id,Hub,{{-6.,0.,Iron},{-5.6,3.6,Iron},{-4.2,4.6,Hollow},{-4.6,12.4,Copper},{-3.4,14.8,Cheek},{-2.4,14.2,Copper},{0.,11.4,Hollow},
            {2.4,14.2,Copper},{3.4,14.8,Cheek},{4.6,12.4,Copper},{4.2,4.6,Dish},{5.6,3.6,Iron},{6.,0.,Iron}},18,1.,Sheave.Turn*Outward());
        Beam(Id,Hub+Lift(20.),Hub-Lift(2.),5.,14.,Iron);
        const V Neck=Hub-Lift(Drop-44.);
        Kit.Rod(Id,Hub+Along*13.,Neck+Along*1.,2.2,Linen,5);
        Sack(Id,Neck-Lift(80.),27.,78.,.6,Linen,Red);
    }

    // Thick walls from the gate to the corner towers. The top is the walk, and
    // the inner edge stays open for a leap down into the courtyard.
    void Ramparts()
    {
        const double Ends[4][2]={{430.,745.},{745.,1060.},{-815.,-430.},{-1200.,-815.}};
        for(int K=0;K<4;++K)
        {
            const double Y0=Ends[K][0],Y1=Ends[K][1],Mid=(Y0+Y1)*.5,Half=(Y1-Y0)*.5;
            // The last length is wider. It leads under the high stair to the drum.
            const double Inner=K==3?1160.:1300.;
            Rampart[K]=Wall(V(Inner,Y0,Bed),V(1600.,Y1,WalkZ),Honey);
            const int Crest=Kit.Panel(Part::Masonry);
            Battlement(Crest,FBay(V(1586.,Mid,WalkZ),0.),Half,2,Half*.56);
            Kit.RestOn(Crest,Rampart[K]);
            if(!Ornate)continue;
            const FBay Field(V(1600.,Mid,0.),0.),Yard(V(Inner,Mid,0.),Pi);
            Courses(Rampart[K],Field,-Half,Half,true,356.);
            Courses(Rampart[K],Yard,-Half,Half,true,356.);
            if(K%2)Ashlar(Rampart[K],Field,-Half,Half,58.,312.,8,9130+K,{-86.,86.},32.);
            else Ashlar(Rampart[K],Field,-Half,Half,58.,312.,8,9130+K,{Way(K==0)*92.},32.);
            Ashlar(Rampart[K],Yard,-Half,Half,58.,312.,6,9140+K);
            Paved(Rampart[K],Inner,1571.,Y0,Y1,WalkZ+.7,K==3?5:3,4,Butter,Amber,Coping);
            if(K%2==0)
            {
                Banner(Rampart[K],Field.Shift(Way(K==0)*-34.),318.,50.,196.,K?Yellow:Red,K?Red:Yellow);
                Lancet(Rampart[K],Field.Shift(Way(K==0)*92.),128.,14.,92.,Tar);
                Sconce(Rampart[K],Yard,0.,300.,14.);
            }
            else
            {
                for(double Y:{-86.,86.})Lancet(Rampart[K],Field.Shift(Y),128.,14.,92.,Tar);
                Creeper(Rampart[K],Yard,Way(K==1)*(Half-70.),0.,64.,250.,26,9150+K);
            }
        }
        if(Ornate)Quoins(Rampart[3],V(1160.,-815.,0.),-1.,1.,46.,322.);
    }

    // ---- Eight-sided towers -----------------------------------------------
    // One wall with one opening. The bay stands on the outer face at floor level.
    // Y0 to Y1 is the wall and A to B the opening. A door has its sill at Lo.
    void Pierced(int Id,const FBay& F,double Thick,double Y0,double Y1,double Lo,double Hi,double A,double B,double Sill,double Top)
    {
        Stone(Id,F,V(-Thick,Y0,Lo),V(0.,A,Hi),Honey);
        Stone(Id,F,V(-Thick,B,Lo),V(0.,Y1,Hi),Honey);
        Stone(Id,F,V(-Thick,A,Top),V(0.,B,Hi),Honey);
        if(Sill>Lo+1.)Stone(Id,F,V(-Thick,A,Lo),V(0.,B,Sill),Honey);
    }
    // Dressed stone round a real firing window, for one face of the wall.
    void Loophole(int Id,const FBay& F,double A,double B,double Sill,double Top)
    {
        if(!Ornate)return;
        const FBay Mid=F.Shift((A+B)*.5);
        const double Half=(B-A)*.5;
        Dress(Id,Mid,V(-3.,-Half-13.,Sill-9.),V(14.,Half+13.,Sill+1.),Coping);
        for(double S:{-1.,1.})for(int K=0;K<3;++K)
        {
            const double Pitch=(Top-Sill)/3.;
            Dress(Id,Mid,V(-2.,S*Half,Sill+K*Pitch+1.),V(6.,S*(Half+(K%2?14.:24.)),Sill+(K+1)*Pitch-1.),K%2?Butter:Coping);
        }
        Arch(Id,Mid,Half,Top-14.,Top,3);
    }
    // Small blocks that carry a projecting edge.
    void Corbels(int Id,const FBay& F,double Half,double Top,int Count,const Paint& Tone)
    {
        for(int K=0;K<Count;++K)
        {
            const double Y=Half*((2.*K+1.)/Count-1.);
            Dress(Id,F,V(-2.,Y-8.,Top-18.),V(14.,Y+8.,Top),Tone);
            Dress(Id,F,V(-2.,Y-6.,Top-34.),V(7.,Y+6.,Top-18.),Amber);
        }
    }
    // A ring of eight facets. Facet K looks out at K eighths of a turn. Owner gives
    // each one its panel, in rising order. Kind is 0 for plain, 1 for a door, 2 for a
    // firing window and 3 for a blind side that another wall meets. Heart is on the
    // finished floor, Lo and Hi are above it.
    void Tower(V Heart,double R,double Lo,double Hi,double Half,const int (&Owner)[8],const int (&Kind)[8],int* Walls,int Seed)
    {
        constexpr double Thick=40.;
        const double Side=R*Splay;
        const bool Ground=Lo<0.;
        int Made=0;
        for(int K=0;K<8;++K)
        {
            if(Owner[K]>=Made)Walls[Made++]=Kit.Panel(Part::Masonry);
            const int Id=Walls[Owner[K]];
            const FBay F(Heart+Compass(K*Eighth)*R,K*Eighth);
            if(Kind[K]%3==0)Stone(Id,F,V(-Thick,-Side,Lo),V(0.,Side,Hi),Honey);
            else if(Kind[K]==1)Pierced(Id,F,Thick,-Side,Side,Lo,Hi,-Half,Half,Lo,Head);
            else Pierced(Id,F,Thick,-Side,Side,Lo,Hi,-58.,58.,96.,250.);
            if(!Ornate)continue;

            const FBay Room=F.Back(Thick);
            const double Corner=(K+.5)*Eighth,Reach=R/cos(Eighth*.5);
            const FQuat Lie(V::UpVector,Corner);
            Kit.Box(Id,Heart+Compass(Corner)*(Reach-7.)+Lift((Lo+Hi)*.5),V(13.,14.,(Hi-Lo)*.5),Butter,Lie);
            Kit.Box(Id,Heart+Compass(Corner)*(Reach-5.)+Lift(Hi-14.),V(16.,18.,12.),Coping,Lie);
            if(Ground)Kit.Box(Id,Heart+Compass(Corner)*(Reach-4.)+Lift(4.),V(17.,19.,46.),Plinth,Lie);
            Dress(Id,F,V(-2.,-Side,Hi-24.),V(9.,Side,Hi-12.),Coping);
            if(Kind[K]==1)
            {
                Portal(Id,Id,Id,F,Half);
                Portal(Id,Id,Id,Room,Half);
                continue;
            }
            if(Ground)Dress(Id,F,V(-2.,-Side,Bed),V(9.,Side,38.),Plinth);
            if(Kind[K]==2)
            {
                Loophole(Id,F,-58.,58.,96.,250.);
                Loophole(Id,Room,-58.,58.,96.,250.);
                continue;
            }
            if(Kind[K]==3)continue;
            Lancet(Id,F,116.,K%2?24.:30.,K%2?84.:92.,Glow);
            Ashlar(Id,F,-Side+16.,-56.,Lo+100.,Hi-34.,3,Seed+K);
            Ashlar(Id,F,56.,Side-16.,Lo+100.,Hi-34.,3,Seed+K+8);
        }
    }
    // An eight-sided floor out of four crossed slabs, and its paving.
    int Round(V Heart,double R,double Top,TConstArrayView<int> Supports,const Paint& Field,const Paint& Star)
    {
        const int Id=Kit.Panel(Part::Floor);
        for(int K=0;K<4;++K)Stone(Id,FBay(Heart,K*Eighth),V(-R,-R*Splay,Top-24.),V(R,R*Splay,Top),Coping);
        for(const int Support:Supports)Kit.RestOn(Id,Support);
        if(!Ornate)return Id;
        auto& Mesh=Kit.Art(Id);
        const double Inner=(R-42.)/cos(Eighth*.5);
        Mesh.Lathe(Kit.At(Heart),Top+.8,Top+.8,Inner,0.,Field,8,Eighth*.5,Eighth*.5+2.*Pi,Kit.Turn());
        Mesh.Lathe(Kit.At(Heart),Top+1.4,Top+1.4,Inner*.93,Inner*.87,Amber,8,Eighth*.5,Eighth*.5+2.*Pi,Kit.Turn());
        for(int K=0;K<8;++K)
        {
            const double A=K*Eighth;
            const V D=Compass(A)*(Inner*.8),E=Compass(A+.21)*(Inner*.36),B=Compass(A-.21)*(Inner*.36);
            const V Up=Heart+Lift(Top+1.8);
            Leaf(Id,Up+Compass(A)*(Inner*.14),Up+B,Up+D,Up+E,K%2?Star:Coping);
        }
        return Id;
    }

    // ---- Malt drum --------------------------------------------------------
    static V DrumHeart(){return V(1450.,-1640.,0.);}
    int DrumLow[6]={},DrumHigh[7]={};
    int DrumFloor=INDEX_NONE,DrumDeck=INDEX_NONE;

    // The big one. A still house, a map room and an open deck under a thatched hat.
    void MaltDrum()
    {
        const V Heart=DrumHeart();
        constexpr double R=440.;
        // Doors to the courtyard, the cloister and the fields. At 184 cm the bots'
        // chart joins the room to the yard, whichever way the site is turned.
        Tower(Heart,R,Bed,Under,92.,{0,0,1,2,3,4,4,5},{0,0,3,1,1,0,0,1},DrumLow,9200);
        DrumFloor=Round(Heart,R,WalkZ,DrumLow,Ash,Straw);
        // Doors to the front rampart and the covered wall walk.
        Tower(Heart+Lift(WalkZ),R,0.,Under,90.,{0,1,2,3,4,5,5,6},{0,2,1,0,1,0,0,2},DrumHigh,9220);
        const int Over[]={0,0,1,2,3,4,5};
        for(int K=0;K<7;++K)Rest(DrumHigh[K],{DrumFloor,DrumLow[Over[K]]});
        DrumDeck=Round(Heart,R,DeckZ,DrumHigh,Butter,Amber);

        // Seven parapets. The eighth side is the head of the high stair.
        const int Crown[3]={Kit.Panel(Part::Masonry),Kit.Panel(Part::Masonry),Kit.Panel(Part::Masonry)};
        const int Side[]={0,0,-1,1,1,2,2,2},Bearer[]={0,1,2,3,4,5,5,6};
        for(int K=0;K<8;++K)
        {
            const FBay Edge(Heart+Compass(K*Eighth)*(R-14.)+Lift(DeckZ),K*Eighth);
            if(Side[K]>=0)Battlement(Crown[Side[K]],Edge,R*Splay,1,148.);
            else for(int J:{0,1})
            {
                // Seen from inside, the stub on the right belongs to the next facet.
                Stone(Crown[J],Edge,V(-14.,Way(J)*112.,0.),V(14.,Way(J)*R*Splay,86.),Honey);
                Dress(Crown[J],Edge,V(-18.,Way(J)*110.,79.),V(18.,Way(J)*R*Splay,88.),Coping);
            }
            Corbels(DrumHigh[Bearer[K]],FBay(Heart+Compass(K*Eighth)*R,K*Eighth),R*Splay-20.,Below-24.,4,Coping);
        }
        for(const int Id:Crown)Kit.RestOn(Id,DrumDeck);

        const int Posts=Kit.Panel(Part::Timber);
        for(double A:{Pi*.125,Pi*.875,Pi*1.625})
        {
            const FBay Post(Heart+Lift(DeckZ),A);
            Stone(Posts,Post,V(318.,-12.,0.),V(342.,12.,252.),Oak);
            Dress(Posts,Post,V(314.,-16.,-1.),V(346.,16.,16.),Tar);
            for(double S:{-1.,1.})Beam(Posts,Post.At(V(330.,S*8.,176.)),Post.At(V(330.,S*72.,242.)),10.,10.,Ash);
            Pole(Posts,Post.At(V(330.,0.,244.)),Post.At(V(20.,0.,244.)),6.,Tar);
        }
        Kit.RestOn(Posts,DrumDeck);
        const int Hat=Kit.Panel(Part::Roof);
        Cone(Hat,Heart+Lift(970.),500.,520.,9240);
        Kit.RestOn(Hat,Posts);
        if(!Ornate)return;

        Lantern(Hat,Heart+Lift(958.),22.,14.);
        Lantern(DrumDeck,Heart+V(-90.,110.,Below),40.,15.);
        Lantern(DrumFloor,Heart+V(-60.,60.,Under),36.,16.);
        // The pole flies the longest pennant in the downs.
        Kit.Rod(Hat,Heart+Lift(1478.),Heart+Lift(1742.),5.,Tar,8);
        Knob(Hat,Heart+Lift(1752.),12.,Gilt);
        Pennant(Hat,Heart+Lift(1690.),350.,46.,Yellow,Red);
        const FBay Dawn(Heart+V(R,0.,0.),0.),Lane(Heart+Compass(3.*Eighth)*R,3.*Eighth),Rear(Heart+Compass(7.*Eighth)*R,7.*Eighth);
        for(double S:{-1.,1.})
        {
            Banner(DrumHigh[0],Dawn.Shift(S*118.,WalkZ),304.,42.,214.,S>0.?Red:Yellow,S>0.?Yellow:Red);
            Banner(DrumLow[0],Dawn.Shift(S*118.),304.,36.,176.,S>0.?Yellow:Red,S>0.?Red:Yellow);
            Sconce(DrumLow[2],Lane,S*138.,276.,13.);
            Sconce(DrumLow[5],Rear,S*138.,276.,13.);
        }
        Creeper(DrumLow[4],FBay(Heart+Compass(5.*Eighth)*R,5.*Eighth),80.,0.,86.,310.,34,9250);
    }

    // ---- Cloister and covered wall walk -----------------------------------
    int Cloister[5]={},Arcade[5]={},WallWalk[4]={};
    int YardStair=INDEX_NONE,HighStair=INDEX_NONE;

    // Open arches below, thatch above, and a postern out to the barley.
    void WallWalks()
    {
        const double Cuts[]={-1180.,-790.,-380.,-180.,230.,640.,1060.};
        for(int K=0;K<5;++K)
        {
            // The gap between the third and the fourth cut is the postern.
            const double X0=Cuts[K<2?K:K+1],X1=Cuts[K<2?K+1:K+2];
            Cloister[K]=Wall(V(X0,-1880.,Bed),V(X1,-1840.,Under),Honey);
            if(K==1)Mass(Cloister[K],V(-380.,-1880.,Head),V(-180.,-1840.,Under),Honey);
            if(K%3==0 || K==4)
            {
                const double X=K==0?-985.:K==3?435.:850.;
                Mass(Cloister[K],V(X-26.,-1914.,Bed),V(X+26.,-1880.,238.),Butter);
                Trim(Cloister[K],V(X-32.,-1921.,Bed),V(X+32.,-1880.,40.),Plinth);
                if(Ornate)Kit.Box(Cloister[K],V(X,-1896.,249.),V(30.,24.,5.),Coping,FQuat(V::ForwardVector,.62));
            }
            if(!Ornate)continue;
            const double Mid=(X0+X1)*.5,Half=(X1-X0)*.5;
            const FBay Field(V(Mid,-1880.,0.),-Quarter),Room=Field.Back(40.);
            Courses(Cloister[K],Field,-Half,Half);
            Courses(Cloister[K],Room,-Half,Half);
            Ashlar(Cloister[K],Field,-Half+8.,Half-8.,60.,306.,9,9300+K,{-110.,110.},42.);
            for(double Y:{-110.,110.})
            {
                // Banners hang on either side of the postern.
                if((K==1 && Y>0.) || (K==2 && Y<0.))continue;
                Lancet(Cloister[K],Field.Shift(Y),120.,25.,86.,Glow);
                Lancet(Cloister[K],Room.Shift(-Y),120.,25.,86.,Glow);
            }
        }
        const double Bays[]={-1070.,-1000.,-575.,-505.,-55.,125.,345.,525.,950.,1030.};
        for(int K=0;K<5;++K)
        {
            const double X0=Bays[2*K],X1=Bays[2*K+1],X=(X0+X1)*.5,Half=(X1-X0)*.5;
            Arcade[K]=Wall(V(X0,-1490.,Bed),V(X1,-1440.,Under),Butter);
            const FBay Foot(V(X,-1465.,0.),0.);
            Dress(Arcade[K],Foot,V(-Half-7.,-32.,Bed),V(Half+7.,32.,34.),Plinth);
            Dress(Arcade[K],Foot,V(-Half-5.,-30.,34.),V(Half+5.,30.,42.),Amber);
            Dress(Arcade[K],Foot,V(-Half-6.,-31.,226.),V(Half+6.,31.,240.),Coping);
        }
        const int Lefts[]={0,1,3};
        for(const int Left:Lefts)
        {
            const double X0=Bays[2*Left+1],X1=Bays[2*Left+2],X=(X0+X1)*.5,Half=(X1-X0)*.5;
            const int Id=Wall(V(X0,-1490.,300.),V(X1,-1440.,Under),Honey,{Arcade[Left],Arcade[Left+1]});
            const FBay Yard(V(X,-1440.,0.),Quarter);
            Arch(Id,Yard,Half,242.,300.,8);
            Arch(Id,Yard.Back(50.),Half,242.,300.,8);
        }

        const double Slabs[]={-1060.,-540.,-20.,490.,1010.};
        const int Outer[4][2]={{0,1},{1,2},{2,3},{3,4}};
        for(int K=0;K<4;++K)
        {
            const double X0=Slabs[K],X1=Slabs[K+1],X=(X0+X1)*.5;
            WallWalk[K]=Boards(V(X0,-1880.,Under),V(X1,-1440.,WalkZ),Coping,
                {Cloister[Outer[K][0]],Cloister[Outer[K][1]],Arcade[K],Arcade[K+1]});
            // Close the corner beside the oast.
            if(K==0)Mass(WallWalk[K],V(-1145.,-1880.,Under),V(X0,-1790.,WalkZ),Coping);
            const int Crest=Kit.Panel(Part::Masonry);
            const double Start=K==0?-1145.:X0,Half=(X1-Start)*.5;
            Battlement(Crest,FBay(V((Start+X1)*.5,-1866.,WalkZ),-Quarter),Half,2,Half*.5);
            Kit.RestOn(Crest,WallWalk[K]);
            Paved(WallWalk[K],X0,X1,-1851.,-1441.,WalkZ+.7,5,4,Butter,Coping,Amber);
            Trim(WallWalk[K],V(X-9.,-1840.,Under-16.),V(X+9.,-1490.,Under+1.),Butter);
            Lantern(WallWalk[K],V(X,-1665.,Under-14.),26.,13.);
        }

        // Rails and roof posts. The last quarter of the walk is open to the sky.
        auto Rail=[&](double X0,double X1,std::initializer_list<int> Supports)
        {
            const int Id=Kit.Panel(Part::Timber);
            Fence(Id,V(X0,-1452.,WalkZ),V(X1,-1452.,WalkZ),V(0.,1.,0.),88.,Ash,Tar);
            Rest(Id,Supports);
            return Id;
        };
        Rail(-1026.,-554.,{WallWalk[0]});
        Rail(-526.,104.,{WallWalk[1],WallWalk[2]});
        Rail(366.,548.,{WallWalk[2],WallWalk[3]});
        Rail(748.,1000.,{WallWalk[3]});
        const double Stations[]={-1040.,-540.,-20.,470.};
        int Posts[4]={};
        constexpr double Eave=632.,Peak=Eave+245.*Steep;
        for(int K=0;K<4;++K)
        {
            const double X=Stations[K];
            Posts[K]=Kit.Panel(Part::Timber);
            for(double Y:{-1866.,-1454.})
            {
                Mass(Posts[K],V(X-12.,Y-12.,WalkZ),V(X+12.,Y+12.,646.),Oak);
                for(double S:{-1.,1.})
                    if((K>0 || S>0.) && (K<3 || S<0.))Beam(Posts[K],V(X+S*8.,Y,560.),V(X+S*76.,Y,636.),10.,10.,Tar);
                const double In=Y<-1660.?1.:-1.;
                Beam(Posts[K],V(X,Y+In*8.,566.),V(X,Y+In*72.,640.),10.,10.,Tar);
            }
            Beam(Posts[K],V(X,-1884.,645.),V(X,-1436.,645.),13.,16.,Oak);
            Beam(Posts[K],V(X,-1660.,650.),V(X,-1660.,860.),11.,11.,Ash);
            Kit.RestOn(Posts[K],WallWalk[K]);
            if(K)Kit.RestOn(Posts[K],WallWalk[K-1]);
        }
        for(int K=0;K<3;++K)for(int J:{0,1})
        {
            const double S=Way(J),X=(Slabs[K]+Slabs[K+1])*.5,Half=(Slabs[K+1]-Slabs[K])*.5;
            const int Id=Kit.Panel(Part::Roof);
            Pitch(Id,V(X,-1660.+S*245.,Eave),V(X,-1660.,Peak),V(1.,0.,0.),Half,9320+2*K+J,J==1);
            Rest(Id,{Posts[K],Posts[K+1]});
            if(J)Lantern(Id,V(X+60.,-1600.,Peak-86.),110.,13.);
            if(J && K==2)Ear(Id,V(498.,-1660.,Peak+22.),V(.2,0.,1.),86.,Straw);
        }

        // A little crane swings sacks up through the gap in the rail.
        const int Crane=Kit.Panel(Part::Timber);
        Mass(Crane,V(725.,-1480.,WalkZ),V(747.,-1458.,712.),Oak);
        Kit.RestOn(Crane,WallWalk[3]);
        Trim(Crane,V(719.,-1486.,WalkZ),V(753.,-1452.,WalkZ+20.),Tar);
        Hoist(Crane,V(752.,-1494.,704.),V(628.,-1312.,704.),V(638.,-1327.,0.),124.);
        if(!Ornate)return;
        const FBay Postern(V(-280.,-1880.,0.),-Quarter);
        Portal(Cloister[1],Cloister[1],Cloister[2],Postern,100.);
        Portal(Cloister[1],Cloister[2],Cloister[1],Postern.Back(40.),100.);
        for(double S:{-1.,1.})
        {
            const int Id=Cloister[S>0.?2:1];
            Sconce(Id,Postern,S*152.,284.,13.);
            Banner(Id,Postern.Shift(S*222.),306.,38.,186.,S>0.?Red:Yellow,S>0.?Yellow:Red);
        }
        Creeper(Cloister[0],FBay(V(-1080.,-1880.,0.),-Quarter),0.,0.,72.,300.,30,9340);
        Creeper(Cloister[4],FBay(V(960.,-1880.,0.),-Quarter),0.,0.,60.,210.,20,9341);
    }

    // Yard to wall walk, and from the front rampart up to the drum. The second is
    // hollow near its head, so the way to the map room runs below it.
    void SouthStairs()
    {
        YardStair=Flight(V(235.,-850.,0.),-Quarter,590.,WalkZ,220.,9350);
        Fence(YardStair,V(338.,-900.,50.*WalkZ/590.),V(338.,-1438.,588.*WalkZ/590.),V(1.,0.,0.),82.,Honey,Coping);
        constexpr double Slope=WalkZ/590.;
        const V Foot(1450.,-610.,WalkZ);
        HighStair=Kit.Stairs(Foot,-Quarter,590.,WalkZ,210.,Coping,Amber);
        Wedge(HighStair,FBay(Foot,-Quarter),Slope,320.,150.,102.,0.,9351);
        Fence(HighStair,V(1562.,-650.,WalkZ+40.*Slope),V(1562.,-1196.,WalkZ+586.*Slope),V(1.,0.,0.),82.,Honey,Coping);
        // It leans on both lengths of rampart and on the drum itself.
        Rest(HighStair,{Rampart[2],Rampart[3],DrumHigh[2]});
        // A slim newel ends each parapet.
        Newel(YardStair,V(338.,-902.,30.),86.);
        Newel(HighStair,V(1562.,-652.,WalkZ+24.),88.);
    }
    void Newel(int Id,V Foot,double Tall)
    {
        const FBay Post(Foot,0.);
        Dress(Id,Post,V(-11.,-11.,-24.),V(11.,11.,Tall),Butter);
        Dress(Id,Post,V(-14.,-14.,Tall),V(14.,14.,Tall+8.),Coping);
        // A stone ball on a short neck.
        const Paint Shade=Lit(Butter,.7);
        Thrown(Id,Foot+Lift(Tall+8.),{{-.5,8.2,Shade},{1.8,7.8,Butter},{3.4,5.,Shade},{4.8,5.8,Shade},{8.6,10.2,Butter},{13.2,11.6,Butter},{17.8,10.2,Butter},
            {21.4,5.8,Coping},{22.8,0.,Coping}},14,.78);
    }

    // ---- Oast ------------------------------------------------------------
    static V OastHeart(){return V(-1400.,-1600.,0.);}
    int OastLow[6]={},OastHigh[6]={};
    int OastFloor=INDEX_NONE;

    // The hop kiln in the corner, with a steep hat and a white cowl.
    void Oast()
    {
        const V Heart=OastHeart();
        constexpr double R=340.;
        Tower(Heart,R,Bed,Under,80.,{0,1,2,3,3,4,4,5},{1,0,1,0,0,0,0,0},OastLow,9400);
        OastFloor=Round(Heart,R,WalkZ,OastLow,Oak,Ash);
        Tower(Heart+Lift(WalkZ),R,0.,330.,80.,{0,1,2,3,3,4,4,5},{1,0,1,0,2,0,0,0},OastHigh,9420);
        for(int K=0;K<6;++K)Rest(OastHigh[K],{OastFloor,OastLow[K]});
        const int Hat=Kit.Panel(Part::Roof);
        Cone(Hat,Heart+Lift(690.),372.,560.,9440);
        for(const int Id:OastHigh)Kit.RestOn(Hat,Id);
        if(!Ornate)return;

        Lantern(OastFloor,Heart+V(70.,60.,Under),34.,14.);
        Lantern(Hat,Heart+V(40.,40.,684.),44.,15.);
        for(int K:{5,7})
        {
            const FBay F(Heart+Compass(K*Eighth)*R,K*Eighth);
            Creeper(OastLow[K==5?4:5],F,K==5?-70.:60.,0.,60.,K==5?290.:180.,24,9445+K);
        }
        // The cowl turns its back on the wind and carries a gilded vane. It bows further to
        // lee the higher it gets, and its mouth is a dark arch on the sheltered side.
        const V Neck=Heart+Lift(1236.),Lee=Breeze(),Abeam=V::UpVector^Lee;
        auto Bow=[&](double T){return Neck+Lift(6.+146.*T)+Lee*(36.*T*FMath::Sqrt(T));};
        auto Girth=[](double T){return 45.-27.*T-9.*T*T;};
        auto& Mesh=Kit.Art(Hat);
        Thrown(Hat,Neck,{{-36.,52.,Lit(Tar,.6)},{-4.,49.,Tar},{-1.,53.,Tar},{4.,53.,Gleam(Tar,.12)},{9.,45.,Lit(Tar,.7)}},20);
        Mesh.Hoop(Kit.At(Neck+Lift(10.)),46.,4.,Red,24,5);
        TArray<FGirth,TInlineAllocator<16>> Skin,Finger;
        for(const double T:{0.,.14,.32,.52,.72,.9})Skin.Add({Bow(T),Girth(T),Girth(T),Lit(Linen,.8+.24*T)});
        Skin.Add({Bow(1.),8.,8.,Linen});
        Skin.Add({Bow(1.03),0.,0.,Lit(Linen,.9)});
        Grown(Mesh,Skin,Abeam,18);
        for(const bool Mouth:{false,true})
        {
            // First the frame, and on top of it the dark.
            static constexpr double Arch[][2]={{0.,1.},{.36,.95},{.66,.78},{.88,.48},{1.,0.}};
            Weave(Mesh,4,4,[&](int J,int I)
                {
                    const double T=(Mouth?.12:.07)+(Mouth?.48:.6)*Arch[J][0],A=(Mouth?.56:.7)*Arch[J][1]*(.5*I-1.);
                    const V Ahead=(Lift(146.)+Lee*(54.*FMath::Sqrt(T))).GetSafeNormal(),Way=(Abeam^Ahead).GetSafeNormal();
                    return Bow(T)+(Way*cos(A)+Abeam*sin(A))*(Girth(T)+(Mouth?2.4:1.4));
                },
                [&](int J,int I){return Mouth?Lit(Tar,I==2?.4:.62+.08*J):Lit(Ash,I%4==0?.74:.95);},Lee);
        }
        // A finger points down the wind and ends in an ear of barley.
        const double Reach[][3]={{28.,136.,4.2},{60.,138.,3.4},{90.,129.,2.8},{112.,114.,2.4},{122.,103.,0.}};
        for(const auto& At:Reach)Finger.Add({Neck+Lee*At[0]+Lift(At[1]),At[2],At[2],Tar});
        Grown(Mesh,Finger,Abeam,6);
        Ear(Hat,Neck+Lee*108.+Lift(116.),Lee+V(0.,0.,.5),70.,Gilt);
    }

    // ---- Harvest hall and granary -----------------------------------------
    int HallEast[3]={},HallWest[4]={},HallSouth[2]={},HallPost[3]={},Granary[4]={};
    int HallFill=INDEX_NONE;

    int Plaster(V Lo,V Hi,std::initializer_list<int> Supports)
    {
        const int Id=Kit.Panel(Part::Timber,200);
        Mass(Id,Lo,Hi,Linen);
        Rest(Id,Supports);
        return Id;
    }
    // Studs, rails and braces over plaster, for one face of the wall.
    void Framing(int Id,const FBay& F,double Y0,double Y1,double Lo,double Hi,int Bays)
    {
        if(!Ornate)return;
        const double Wide=(Y1-Y0)/Bays,Rail=Lo+(Hi-Lo)*.6;
        Dress(Id,F,V(-2.,Y0,Lo),V(7.,Y1,Lo+16.),Tar);
        Dress(Id,F,V(-2.,Y0,Hi-16.),V(7.,Y1,Hi),Tar);
        Dress(Id,F,V(-2.,Y0,Rail-6.),V(4.,Y1,Rail+6.),Oak);
        for(int K=0;K<=Bays;++K)
        {
            const double Y=FMath::Clamp(Y0+K*Wide,Y0+7.,Y1-7.);
            Dress(Id,F,V(-2.,Y-7.,Lo),V(5.,Y+7.,Hi),Oak);
            if(K==Bays)continue;
            const double A=Y0+K*Wide+8.,B=Y0+(K+1)*Wide-8.;
            Beam(Id,F.At(V(1.,K%2?B:A,Lo+16.)),F.At(V(1.,K%2?A:B,Rail-6.)),5.,11.,Oak);
        }
    }
    // An oak frame round a real opening, with shutters folded back.
    void Casement(int Id,const FBay& F,double A,double B,double Sill,double Top,const Paint& Tone,bool Shutters)
    {
        Dress(Id,F,V(-4.,A-13.,Sill-9.),V(14.,B+13.,Sill+1.),Tar);
        Dress(Id,F,V(-4.,A-13.,Top-1.),V(11.,B+13.,Top+10.),Tar);
        Dress(Id,F,V(-4.,A-11.,Sill),V(9.,A+1.,Top),Oak);
        Dress(Id,F,V(-4.,B-1.,Sill),V(9.,B+11.,Top),Oak);
        if(!Shutters)return;
        const double Wide=(B-A)*.5;
        Shutter(Id,F,A-14.-Wide,A-14.,Sill+2.,Top-2.,Tone);
        Shutter(Id,F,B+14.,B+14.+Wide,Sill+2.,Top-2.,Tone);
    }
    // A cartwheel with eight candles, over a table and never over a path.
    void Chandelier(int Id,V Hook,double Drop,double R)
    {
        if(!Ornate)return;
        const V Hub=Hook-Lift(Drop);
        auto& Mesh=Kit.Art(Id);
        Mesh.Hoop(Kit.At(Hub),R,4.,Oak,20,5);
        Kit.Rod(Id,Hook,Hub,2.,Iron,5);
        for(int K=0;K<8;++K)
        {
            const V D=Compass(K*Eighth);
            if(K%2==0)Kit.Rod(Id,Hub+D*R,Hook-Lift(4.),1.2,Iron,4);
            Beam(Id,Hub,Hub+D*R,4.,4.,Oak);
            Mesh.Lathe(Kit.At(Hub+D*R),2.,15.,3.4,3.,Linen,6);
            Bulb(Id,Hub+D*R+Lift(20.),V(2.6,2.6,6.),Glow,6);
        }
        // A turned boss gathers the spokes.
        Thrown(Id,Hub,{{-12.,0.,Gleam(Gilt)},{-9.6,2.6,Gilt},{-7.,1.7,Lit(Gilt,.6)},{-5.,6.,Lit(Oak,.7)},{-1.,8.4,Oak},{3.,7.8,Oak},{6.,4.4,Lit(Oak,.8)},{9.,2.4,Iron}},12);
        Kit.Kindle(Id,Kit.At(Hub+Lift(16.)),18.);
    }

    void HarvestHall()
    {
        // Ground floor in stone. Two doors on the yard, one on the fields, one into
        // the oast and the bell tower for a back room.
        HallEast[0]=Wall(V(-1200.,-1260.,Bed),V(-1150.,-950.,Under),Honey);
        HallEast[1]=Wall(V(-1200.,-770.,Bed),V(-1150.,-310.,Under),Honey);
        Mass(HallEast[1],V(-1200.,-950.,Head),V(-1150.,-770.,Under),Honey);
        HallEast[2]=Wall(V(-1200.,-110.,Bed),V(-1150.,420.,Under),Honey);
        Mass(HallEast[2],V(-1200.,-310.,Head),V(-1150.,-110.,Under),Honey);
        HallWest[0]=Wall(V(-2000.,-1260.,Bed),V(-1950.,-870.,Under),Honey);
        HallWest[1]=Wall(V(-2000.,-870.,Bed),V(-1950.,-520.,Under),Honey);
        HallWest[2]=Wall(V(-2000.,-340.,Bed),V(-1950.,60.,Under),Honey);
        Mass(HallWest[2],V(-2000.,-520.,Head),V(-1950.,-340.,Under),Honey);
        HallWest[3]=Wall(V(-2000.,60.,Bed),V(-1950.,420.,Under),Honey);
        HallSouth[0]=Wall(V(-1950.,-1260.,Bed),V(-1480.,-1210.,Under),Honey);
        Mass(HallSouth[0],V(-1480.,-1260.,Head),V(-1320.,-1210.,Under),Honey);
        HallSouth[1]=Wall(V(-1320.,-1260.,Bed),V(-1200.,-1210.,Under),Honey);
        HallFill=Wall(V(-1950.,370.,Bed),V(-1780.,420.,Under),Honey);
        // The chimney climbs past the terrace, right behind the fire in the hall.
        Mass(HallWest[3],V(-2050.,202.,Bed),V(-2000.,278.,770.),Butter);
        Trim(HallWest[3],V(-2057.,195.,Bed),V(-2000.,285.,40.),Plinth);
        Trim(HallWest[3],V(-2055.,197.,WalkZ+8.),V(-2000.,283.,WalkZ+20.),Coping);
        Trim(HallWest[3],V(-2058.,194.,738.),V(-1992.,286.,752.),Amber);
        Trim(HallWest[3],V(-2060.,192.,752.),V(-1990.,288.,771.),Coping);
        for(double Y:{222.,258.})
            Thrown(HallWest[3],V(-2025.,Y,0.),{{769.,14.6,Lit(Plinth,.7)},{774.,14.8,Plinth},{777.,12.9,Lit(Plinth,.8)},{801.,10.4,Plinth},{808.,10.2,Lit(Plinth,.7)},
                {810.5,13.8,Amber},{817.,14.4,Lit(Amber,1.08)},{821.,12.6,Amber},{818.5,10.6,Smoke},{800.,9.4,Lit(Smoke,.4)},{800.,0.,Lit(Smoke,.3)}},14);
        const double Props[]={-1065.,-140.};
        const int Backs[]={0,2};
        for(int K=0;K<2;++K)
        {
            const int Id=HallWest[Backs[K]];
            const double Y=Props[K];
            Mass(Id,V(-2036.,Y-28.,Bed),V(-2000.,Y+28.,244.),Butter);
            Trim(Id,V(-2043.,Y-34.,Bed),V(-2000.,Y+34.,40.),Plinth);
            if(Ornate)Kit.Box(Id,V(-2017.,Y,255.),V(26.,32.,5.),Coping,FQuat(V::RightVector,-.62));
        }
        const double Rows[]={-870.,-480.,-90.};
        for(int K=0;K<3;++K)
        {
            HallPost[K]=Kit.Panel(Part::Timber,220);
            const V Foot(-1575.,Rows[K],0.);
            Mass(HallPost[K],Foot+V(-23.,-23.,Bed),Foot+V(23.,23.,Under),Oak);
            Trim(HallPost[K],Foot+V(-33.,-33.,Bed),Foot+V(33.,33.,26.),Plinth);
            Trim(HallPost[K],Foot+V(-29.,-29.,26.),Foot+V(29.,29.,34.),Coping);
            Beam(HallPost[K],V(-1952.,Rows[K],323.),V(-1198.,Rows[K],323.),24.,25.,Oak);
            for(double S:{-1.,1.})
            {
                Beam(HallPost[K],Foot+V(S*20.,0.,236.),Foot+V(S*100.,0.,314.),14.,14.,Ash);
                Beam(HallPost[K],Foot+V(0.,S*20.,250.),Foot+V(0.,S*84.,328.),12.,12.,Ash);
            }
            for(double Z:{120.,132.})Lashing(HallPost[K],Foot+Lift(Z),23.,2.6,K%2?Yellow:Red);
        }

        // Four floors, so the yard side and the terrace can fall on their own.
        const double Joints[]={-1260.,-870.,-480.,-90.,420.};
        for(int K=0;K<4;++K)
        {
            Granary[K]=Kit.Panel(Part::Floor,210);
            Mass(Granary[K],V(-2000.,Joints[K],Under),V(-1150.,Joints[K+1],WalkZ),Ash);
            for(double X:{-1870.,-1725.,-1425.,-1280.})Trim(Granary[K],V(X-6.,Joints[K]+12.,Under-13.),V(X+6.,Joints[K+1]-12.,Under+1.),Oak);
            Trim(Granary[K],V(-1151.,Joints[K],Under-1.),V(-1142.,Joints[K+1],WalkZ+1.),Coping);
            Trim(Granary[K],V(-2008.,Joints[K],Under-1.),V(-1999.,Joints[K+1],WalkZ+1.),Coping);
        }
        Rest(Granary[0],{HallEast[0],HallEast[1],HallWest[0],HallSouth[0],HallSouth[1],HallPost[0]});
        Rest(Granary[1],{HallEast[1],HallWest[1],HallPost[0],HallPost[1]});
        Rest(Granary[2],{HallEast[1],HallEast[2],HallWest[2],HallPost[1],HallPost[2]});
        Rest(Granary[3],{HallEast[2],HallWest[2],HallWest[3],HallFill,HallPost[2]});

        // Upper floor in oak and plaster under a great open thatch.
        constexpr double Plate=690.;
        const int East[2]={Plaster(V(-1200.,-1260.,WalkZ),V(-1150.,-860.,Plate),{Granary[0],HallEast[0]}),
            Plaster(V(-1200.,-700.,WalkZ),V(-1150.,-310.,Plate),{Granary[1],Granary[2],HallEast[1]})};
        Mass(East[0],V(-1200.,-860.,WalkZ),V(-1150.,-700.,456.),Linen);
        Mass(East[0],V(-1200.,-860.,612.),V(-1150.,-700.,Plate),Linen);
        Mass(East[1],V(-1200.,-310.,624.),V(-1150.,-130.,Plate),Linen);
        Mass(East[1],V(-1200.,-130.,WalkZ),V(-1150.,-50.,Plate),Linen);
        const int West[2]={Plaster(V(-2000.,-1260.,WalkZ),V(-1950.,-660.,Plate),{Granary[0],Granary[1],HallWest[0],HallWest[1]}),
            Plaster(V(-2000.,-500.,WalkZ),V(-1950.,-50.,Plate),{Granary[2],HallWest[2]})};
        Mass(West[0],V(-2000.,-660.,WalkZ),V(-1950.,-500.,456.),Linen);
        Mass(West[0],V(-2000.,-660.,612.),V(-1950.,-500.,Plate),Linen);
        const int South[2]={Plaster(V(-1950.,-1260.,WalkZ),V(-1480.,-1210.,Plate),{Granary[0],HallSouth[0]}),
            Plaster(V(-1320.,-1260.,WalkZ),V(-1200.,-1210.,Plate),{Granary[0],HallSouth[1]})};
        Mass(South[0],V(-1480.,-1260.,624.),V(-1320.,-1210.,Plate),Linen);
        const int North[2]={Plaster(V(-1950.,-100.,WalkZ),V(-1500.,-50.,Plate),{Granary[2],Granary[3]}),
            Plaster(V(-1300.,-100.,WalkZ),V(-1200.,-50.,Plate),{Granary[2],Granary[3]})};
        Mass(North[0],V(-1500.,-100.,624.),V(-1300.,-50.,Plate),Linen);

        const int Ends[2]={Kit.Panel(Part::Timber),Kit.Panel(Part::Timber)};
        for(int K:{0,1})
        {
            const double Y=K?-70.:-1258.;
            Mass(Ends[K],V(-1865.,Y,Plate),V(-1285.,Y+18.,836.),Ash);
            Mass(Ends[K],V(-1720.,Y,836.),V(-1430.,Y+18.,988.),Ash);
        }
        Rest(Ends[0],{South[0],South[1]});
        Rest(Ends[1],{North[0],North[1]});

        constexpr double Eave=640.,Peak=Eave+495.*Steep;
        const double Spans[]={-1290.,-880.,-470.,-20.};
        int Roof[3][2]={};
        for(int K=0;K<3;++K)for(int J:{0,1})
        {
            // J is 0 for the side over the fields and 1 for the yard.
            const double Y=(Spans[K]+Spans[K+1])*.5,Half=(Spans[K+1]-Spans[K])*.5;
            Roof[K][J]=Kit.Panel(Part::Roof);
            Pitch(Roof[K][J],V(-1575.+Way(J)*495.,Y,Eave),V(-1575.,Y,Peak),V(0.,1.,0.),Half,9500+2*K+J,J==1);
            const int* Plates=J?East:West;
            if(K<2)Kit.RestOn(Roof[K][J],Plates[0]);
            if(K>0)Kit.RestOn(Roof[K][J],Plates[1]);
        }
        for(int J:{0,1})
        {
            Kit.RestOn(Roof[0][J],South[J]);
            Kit.RestOn(Roof[2][J],North[J]);
        }

        // The terrace between the granary and the tower was once the nave.
        const int Crest[2]={Kit.Panel(Part::Masonry),Kit.Panel(Part::Masonry)};
        Battlement(Crest[0],FBay(V(-1986.,185.,WalkZ),Pi),235.,2,122.);
        Battlement(Crest[0],FBay(V(-1886.,406.,WalkZ),Quarter),86.,1,92.);
        Battlement(Crest[1],FBay(V(-1164.,276.,WalkZ),0.),144.,1,138.);
        for(const int Id:Crest)Kit.RestOn(Id,Granary[3]);

        const int Legs=Kit.Panel(Part::Timber);
        for(double Y:{-545.,115.})
        {
            Mass(Legs,V(-962.,Y-12.,Bed),V(-938.,Y+12.,Under),Oak);
            Trim(Legs,V(-970.,Y-20.,Bed),V(-930.,Y+20.,24.),Plinth);
            Beam(Legs,V(-958.,Y,250.),V(-1040.,Y,330.),12.,12.,Ash);
            const double In=Y<0.?1.:-1.;
            Beam(Legs,V(-950.,Y+In*8.,250.),V(-950.,Y+In*88.,330.),12.,12.,Ash);
        }
        const int Balcony=Boards(V(-1150.,-560.,Under),V(-930.,130.,WalkZ),Ash,{Legs,HallEast[1],HallEast[2]});
        const int Rail=Kit.Panel(Part::Timber);
        Fence(Rail,V(-938.,-558.,WalkZ),V(-938.,-60.,WalkZ),V(1.,0.,0.),88.,Red,Linen);
        Fence(Rail,V(-938.,66.,WalkZ),V(-938.,128.,WalkZ),V(1.,0.,0.),88.,Red,Linen);
        for(double Y:{-552.,122.})Fence(Rail,V(-1148.,Y,WalkZ),V(-946.,Y,WalkZ),V(0.,1.,0.),88.,Red,Linen);
        Kit.RestOn(Rail,Balcony);
        if(!Ornate)return;

        // ---- Dressing of the ground floor.
        const FBay Yard(V(-1150.,0.,0.),0.),Hall(V(-1200.,0.,0.),Pi),Field(V(-2000.,0.,0.),Pi),Inner(V(-1950.,0.,0.),0.);
        Courses(HallEast[0],Yard,-1260.,-950.);
        Courses(HallEast[1],Yard,-770.,-310.);
        Courses(HallEast[2],Yard,-110.,420.);
        Portal(HallEast[1],HallEast[0],HallEast[1],Yard.Shift(-860.),90.);
        Portal(HallEast[1],HallEast[1],HallEast[0],Hall.Shift(860.),90.);
        Portal(HallEast[2],HallEast[1],HallEast[2],Yard.Shift(-210.),100.);
        Portal(HallEast[2],HallEast[2],HallEast[1],Hall.Shift(210.),100.);
        Lancet(HallEast[0],Yard.Shift(-1105.),120.,30.,92.,Glow);
        for(double Y:{-640.,-430.})Lancet(HallEast[1],Yard.Shift(Y),120.,30.,92.,Glow);
        for(double Y:{80.,300.})Lancet(HallEast[2],Yard.Shift(Y),120.,30.,92.,Glow);
        Ashlar(HallEast[1],Yard,-600.,-470.,60.,300.,3,9510);
        Ashlar(HallEast[2],Yard,130.,250.,60.,300.,5,9511);
        Sconce(HallEast[1],Yard,-718.,286.,13.);
        Sconce(HallEast[1],Yard,-362.,286.,13.);
        Sconce(HallEast[2],Yard,-58.,286.,13.);
        Quoins(HallEast[0],V(-1150.,-1260.,0.),1.,-1.,46.,312.);
        for(int K=0;K<4;++K)
        {
            // The bay looks along -Y here, so every length is turned round.
            const double Y0[]={870.,520.,-60.,-420.},Y1[]={1260.,870.,340.,-60.};
            Courses(HallWest[K],Field,Y0[K],Y1[K]);
            const double Mid=(Y0[K]+Y1[K])*.5+(K==1?25.:0.);
            Ashlar(HallWest[K],Field,Y0[K]+20.,Y1[K]-20.,60.,300.,8,9520+K,{Mid-100.,Mid+100.},42.);
            for(double Y:{-100.,100.})Lancet(HallWest[K],Field.Shift(Mid+Y),120.,26.,88.,Glow);
        }
        Portal(HallWest[2],HallWest[2],HallWest[1],Field.Shift(430.),90.);
        Portal(HallWest[2],HallWest[1],HallWest[2],Inner.Shift(-430.),90.);
        for(double Y:{304.,556.})Sconce(HallWest[Y<400.?2:1],Field,Y,286.,13.);
        Quoins(HallWest[0],V(-2000.,-1260.,0.),-1.,-1.,46.,312.);
        Quoins(HallWest[3],V(-2000.,420.,0.),-1.,1.,46.,312.);
        Courses(HallFill,FBay(V(-1886.,420.,0.),Quarter),-64.,86.);
        const FBay Kiln(V(-1400.,-1210.,0.),Quarter);
        Portal(HallSouth[0],HallSouth[1],HallSouth[0],Kiln,80.);
        // Wainscot and a painted rail tie the inside together.
        for(int K=0;K<4;++K)
        {
            const double Y0[]={-1210.,-870.,-340.,60.},Y1[]={-870.,-556.,60.,370.};
            Dress(HallWest[K],Inner,V(-1.,Y0[K]+(K==2?36.:0.),0.),V(4.,Y1[K],92.),Oak);
            Dress(HallWest[K],Inner,V(-1.,Y0[K]+(K==2?36.:0.),92.),V(7.,Y1[K],100.),K%2?Yellow:Red);
        }
        Dress(HallEast[1],Hall,V(-1.,346.,0.),V(4.,734.,92.),Oak);
        Dress(HallEast[1],Hall,V(-1.,346.,92.),V(7.,734.,100.),Red);
        Dress(HallEast[2],Hall,V(-1.,-420.,0.),V(4.,74.,92.),Oak);
        Dress(HallEast[2],Hall,V(-1.,-420.,92.),V(7.,74.,100.),Yellow);
        Chandelier(Granary[1],V(-1390.,-620.,Under),62.,58.);
        Lantern(Granary[0],V(-1700.,-1040.,Under),34.,14.);
        Lantern(Granary[2],V(-1700.,-300.,Under),34.,14.);
        Lantern(Granary[3],V(-1450.,190.,Under),34.,14.);

        // ---- Dressing of the granary, the terrace and the balcony.
        for(int K=0;K<3;++K)Paved(Granary[K],-1949.,-1201.,FMath::Max(Joints[K],-1210.),Joints[K+1],WalkZ+.7,9,2,Ash,Straw,Oak);
        Paved(Granary[3],-1971.,-1179.,-49.,391.,WalkZ+.7,8,5,Butter,Coping,Amber);
        Paved(Granary[3],-1949.,-1201.,-90.,-50.,WalkZ+.7,9,1,Ash,Straw,Oak);
        Paved(Balcony,-1149.,-946.,-545.,115.,WalkZ+.7,2,8,Ash,Straw,Oak);
        const FBay Up=Yard.Shift(0.,WalkZ),Loft=Hall.Shift(0.,WalkZ),Far=Field.Shift(0.,WalkZ),Near=Inner.Shift(0.,WalkZ);
        constexpr double Tall=Plate-WalkZ;
        Framing(East[0],Up,-1260.,-860.,0.,Tall,4);
        Framing(East[0],Loft,860.,1210.,0.,Tall,3);
        Framing(East[1],Up,-700.,-310.,0.,Tall,4);
        Framing(East[1],Loft,310.,700.,0.,Tall,4);
        Framing(West[0],Far,660.,1260.,0.,Tall,6);
        Framing(West[0],Near,-1210.,-660.,0.,Tall,5);
        Framing(West[1],Far,50.,500.,0.,Tall,4);
        Framing(West[1],Near,-500.,-100.,0.,Tall,4);
        Casement(East[0],Up,-860.,-700.,96.,252.,Red,true);
        Casement(East[0],Loft,700.,860.,96.,252.,Red,false);
        Casement(West[0],Far,500.,660.,96.,252.,Yellow,true);
        Casement(West[0],Near,-660.,-500.,96.,252.,Yellow,false);
        Casement(East[1],Up,-310.,-130.,0.,Head,Yellow,false);
        Casement(East[1],Loft,130.,310.,0.,Head,Yellow,false);
        const FBay Terrace(V(-1575.,-50.,WalkZ),Quarter),Stage(V(-1575.,-100.,WalkZ),-Quarter),Kitchen(V(-1575.,-1210.,WalkZ),Quarter);
        // Y runs against X on the terrace side, and with it on the inside.
        Framing(North[0],Terrace,-75.,425.,0.,Tall,5);
        Framing(North[1],Terrace,-425.,-275.,0.,Tall,2);
        Framing(North[0],Stage,-375.,75.,0.,Tall,4);
        Casement(North[0],Terrace,-275.,-75.,0.,Head,Red,false);
        Casement(North[0],Stage,75.,275.,0.,Head,Red,false);
        Framing(South[0],Kitchen,-95.,375.,0.,Tall,4);
        Casement(South[0],Kitchen,-255.,-95.,0.,Head,Red,false);
        Banner(North[0],Terrace.Shift(170.),314.,48.,214.,Red,Yellow);
        Banner(North[0],Terrace.Shift(325.),314.,48.,214.,Yellow,Red);
        Gable(Ends[0],FBay(V(-1575.,-1258.,0.),-Quarter),425.,Plate,1143.,Linen,0.);
        Gable(Ends[1],FBay(V(-1575.,-52.,0.),Quarter),425.,Plate,1143.,Linen,76.);
        // Tie beams, king posts and a lantern in each bay of the roof.
        for(int K=0;K<3;++K)
        {
            const double Y=(Spans[K]+Spans[K+1])*.5+(K==0?30.:K==2?-24.:0.);
            const int Id=Roof[K][1];
            Beam(Id,V(-1996.,Y,680.),V(-1154.,Y,680.),17.,20.,Oak);
            Beam(Id,V(-1575.,Y,690.),V(-1575.,Y,1128.),15.,15.,Oak);
            for(double S:{-1.,1.})Beam(Id,V(-1575.+S*12.,Y,760.),V(-1575.+S*190.,Y,936.),12.,12.,Ash);
            Lantern(Id,V(-1575.+(K==1?110.:-90.),Y,670.),36.,14.);
        }
        // The big loading beam points straight down the terrace.
        const FBay Loading(V(-1575.,-50.,0.),Quarter);
        Dress(Ends[1],Loading,V(-1.,-46.,Plate+14.),V(8.,46.,Plate+50.),Tar);
        Hoist(Ends[1],V(-1575.,-80.,1052.),V(-1575.,122.,1052.),V(-1575.,104.,0.),112.);
        for(double Y:{-400.,-180.,40.})Lantern(Balcony,V(-1000.,Y,Under),30.,12.);
        for(int K=0;K<6;++K)
        {
            // Window boxes hang on the outside of the balcony rail.
            const double Y=-510.+K*78.;
            Trim(Rail,V(-930.,Y-27.,WalkZ+30.),V(-914.,Y+27.,WalkZ+48.),Oak);
            for(int J=0;J<4;++J)Bulb(Rail,V(-921.,Y-20.+J*13.,WalkZ+53.+2.*(J%2)),V(8.),(J+K)%3==0?Yellow:(J+K)%3==1?Ivy:Red,8);
            // Leaves spill over the front.
            for(int J=0;J<3;++J)
                Leaflet(Kit.Art(Rail),V(-912.2,Y-17.+17.*J,WalkZ+46.-2.*(J%2)),FQuat(V::RightVector,-.2)*FQuat(V::ForwardVector,.5*J-.5),9.5,Blend(Ivy,Fennel,.5),Lit(Ivy,.8));
        }
    }

    // ---- Bell tower -------------------------------------------------------
    int TowerLow[5]={},TowerHigh[5]={},BellPier[4]={};
    int TowerFloor=INDEX_NONE,TowerDeck=INDEX_NONE,TowerCrown=INDEX_NONE;

    // The only part of the abbey that kept its slates. Two rooms and an open belfry.
    void BellTower()
    {
        constexpr double X0=-1800.,X1=-1140.,Y0=420.,Y1=1080.,Thick=50.;
        for(int Level:{0,1})
        {
            const double Lo=Level?WalkZ:Bed,Hi=Level?Below:Under,Floor=Level?WalkZ:0.;
            int* Walls=Level?TowerHigh:TowerLow;
            Walls[0]=Wall(V(X0,Y0,Lo),V(-1560.,Y0+Thick,Hi),Honey);
            Mass(Walls[0],V(-1560.,Y0,Floor+Head),V(-1380.,Y0+Thick,Hi),Honey);
            Walls[1]=Wall(V(-1380.,Y0,Lo),V(X1,Y0+Thick,Hi),Honey);
            Walls[2]=Wall(V(X1-Thick,Y0+Thick,Lo),V(X1,840.,Hi),Honey);
            Mass(Walls[2],V(X1-Thick,840.,Floor+Head),V(X1,1020.,Hi),Honey);
            Walls[3]=Wall(V(X1-Thick,1020.,Lo),V(X1,Y1,Hi),Honey);
            if(Level)
            {
                // Real firing windows to the north and the west.
                Pierced(Walls[3],FBay(V(-1470.,Y1,Floor),Quarter),Thick,-280.,330.,0.,Hi-Floor,-90.,90.,96.,252.);
                Walls[4]=Kit.Panel(Part::Masonry);
                Pierced(Walls[4],FBay(V(X0,750.,Floor),Pi),Thick,-280.,280.,0.,Hi-Floor,-90.,90.,96.,252.);
                for(int K=0;K<5;++K)Rest(Walls[K],{TowerFloor,TowerLow[K]});
                TowerDeck=Boards(V(X0,Y0,Below),V(X1,Y1,DeckZ),Coping,{Walls[0],Walls[1],Walls[2],Walls[3],Walls[4]});
            }
            else
            {
                Mass(Walls[3],V(X0,Y1-Thick,Lo),V(X1-Thick,Y1,Hi),Honey);
                Walls[4]=Wall(V(X0,Y0+Thick,Lo),V(X0+Thick,Y1-Thick,Hi),Honey);
                TowerFloor=Boards(V(X0,Y0,Under),V(X1,Y1,WalkZ),Coping,{Walls[0],Walls[1],Walls[2],Walls[3],Walls[4]});
                Kit.RestOn(Granary[3],Walls[0]);
                Kit.RestOn(Granary[3],Walls[1]);
            }
            if(!Ornate)continue;

            const FBay South(V(-1470.,Y0,Floor),-Quarter),North(V(-1470.,Y1,Floor),Quarter);
            const FBay East(V(X1,750.,Floor),0.),West(V(X0,750.,Floor),Pi);
            const double Top=Hi-Floor+8.;
            Portal(Walls[0],Walls[0],Walls[1],South,90.);
            Portal(Walls[0],Walls[1],Walls[0],South.Back(Thick),90.);
            Portal(Walls[2],Walls[2],Walls[3],East.Shift(180.),90.);
            Portal(Walls[2],Walls[3],Walls[2],East.Back(Thick).Shift(-180.),90.);
            Courses(Walls[3],North,-330.,330.,!Level,Top);
            Courses(Walls[4],West,-330.,330.,!Level,Top);
            Courses(Walls[2],East,-280.,90.,!Level,Top);
            Courses(Walls[0],South,-330.,90.,false,Top);
            Courses(Walls[1],South,90.,330.,false,Top);
            for(const FBay* Face:{&North,&West})
            {
                const int Id=Face==&North?Walls[3]:Walls[4];
                if(Level)Ashlar(Id,*Face,-316.,316.,30.,300.,9,9600+Id%2,{0.},116.);
                else Ashlar(Id,*Face,-316.,316.,60.,300.,12,9602+Id%2,{-170.,0.,170.});
            }
            Ashlar(Walls[2],East,-268.,60.,60.,300.,6,9604+Level,{Level?900.:-130.});
            const double Sole=Level?2.:46.;
            Quoins(Walls[3],V(X0,Y1,Floor),-1.,1.,Sole,Top-32.);
            Quoins(Walls[0],V(X0,Y0,Floor),-1.,-1.,Sole,Top-32.);
            Quoins(Walls[1],V(X1,Y0,Floor),1.,-1.,Sole,Top-32.);
            // This one sits back, behind the jamb of the door next to it.
            Quoins(Walls[3],V(X1-4.,Y1,Floor),1.,1.,Sole,Top-32.);
            if(Level)
            {
                for(double S:{-1.,1.})
                {
                    const int Id=S<0.?Walls[0]:Walls[1];
                    Sconce(Id,South,S*138.,286.,13.);
                    Banner(Id,South.Shift(S*222.),304.,42.,206.,S<0.?Yellow:Red,S<0.?Red:Yellow);
                    // Bell ropes with woollen grips, tied up above head height.
                    const V Rope(-1470.+S*70.,640.,0.);
                    Kit.Rod(TowerDeck,Rope+Lift(566.),Rope+Lift(Hi),1.6,Linen,5);
                    const Paint& Wool=S<0.?Red:Yellow;
                    Thrown(TowerDeck,Rope,{{564.4,0.,Lit(Wool,.6)},{565.4,2.6,Lit(Wool,.7)},{569.,4.,Wool},{596.,4.3,Lit(Wool,.9)},{617.,4.8,Wool},{622.,1.4,Lit(Wool,.8)}},8);
                }
                // The rope of the great bell comes down in the corner, below the pier that leads
                // it. Its grip is striped, and hangs over the grocer's counter.
                const V Great(-1688.6,531.4,0.);
                // Every rope comes through a boss of oak in the ceiling.
                for(const V& Hole:{Great,V(-1540.,640.,0.),V(-1400.,640.,0.)})
                    Thrown(TowerDeck,Hole+Lift(Hi),{{-1.6,2.,Lit(Tar,.5)},{-3.,3.,Gleam(Oak,.1)},{-2.2,4.8,Oak},{0.,5.4,Lit(Oak,.7)}},10);
                Kit.Rod(TowerDeck,Great+Lift(566.),Great+Lift(Hi),1.6,Linen,6);
                Thrown(TowerDeck,Great,{{564.4,0.,Lit(Red,.6)},{565.4,2.6,Lit(Red,.7)},{569.,4.,Red},{582.,4.2,Lit(Red,.94)},{582.,4.2,Yellow},{600.,4.5,Lit(Yellow,.94)},
                    {600.,4.5,Red},{617.,4.8,Red},{622.,1.4,Lit(Red,.8)}},10);
                for(const FBay* Face:{&North,&West})
                {
                    const int Id=Face==&North?Walls[3]:Walls[4];
                    Loophole(Id,*Face,-90.,90.,96.,252.);
                    Loophole(Id,Face->Back(Thick),-90.,90.,96.,252.);
                }
                Banner(Walls[4],West.Shift(-204.),306.,44.,214.,Red,Yellow);
                Banner(Walls[4],West.Shift(204.),306.,44.,214.,Yellow,Red);
            }
            else
            {
                for(double Y:{-170.,0.,170.})
                {
                    Lancet(Walls[3],North.Shift(Y),120.,30.,96.,Glow);
                    Lancet(Walls[4],West.Shift(Y),120.,30.,96.,Glow);
                }
                Lancet(Walls[2],East.Shift(-130.),120.,30.,96.,Glow);
                Creeper(Walls[4],West,-272.,0.,54.,300.,30,9606);
            }
            Paved(Level?TowerDeck:TowerFloor,X0+Thick,X1-Thick,Y0+Thick,Y1-Thick,(Level?DeckZ:WalkZ)+.7,6,6,Butter,Coping,Amber);
            Lantern(Level?TowerDeck:TowerFloor,V(-1470.,750.,Hi),36.,15.);
        }

        TowerCrown=Kit.Panel(Part::Masonry,360);
        Mass(TowerCrown,V(X0-12.,Y0-12.,1120.),V(X1+12.,Y1+12.,1200.),Honey);
        for(int K=0;K<4;++K)
        {
            // Stone piers hold up the bell, the crown and the spire until the last one goes.
            const double SX=Way(K&1),SY=Way(K>>1);
            const V C(-1470.+SX*275.,750.+SY*275.,0.);
            BellPier[K]=Wall(C+V(-55.,-55.,DeckZ),C+V(55.,55.,1120.),Honey,{TowerDeck});
            Kit.RestOn(TowerCrown,BellPier[K]);
            Trim(BellPier[K],C+V(-61.,-61.,DeckZ),C+V(61.,61.,DeckZ+26.),Plinth);
            Trim(BellPier[K],C+V(-60.,-60.,1004.),C+V(60.,60.,1016.),Coping);
            Trim(BellPier[K],C+V(-64.,-64.,1096.),C+V(64.,64.,1121.),Butter);
            Quoins(BellPier[K],C+V(SX*55.,SY*55.,0.),SX,SY,DeckZ+28.,1002.);
            // The braces are crooked oak. Each bows up out of the opening that it frames, and
            // two of them make an arch of every side.
            Knee(BellPier[K],C+V(-SX*50.,SY*10.,1010.),C+V(-SX*158.,SY*10.,1112.),13.,15.,17.,Oak);
            Knee(BellPier[K],C+V(SX*10.,-SY*50.,1010.),C+V(SX*10.,-SY*158.,1112.),13.,15.,17.,Oak);
            // A moulded neck under the cap, and an ear of barley cut at eye level into both
            // faces that look into the loft.
            Trim(BellPier[K],C+V(-58.,-58.,1086.),C+V(58.,58.,1091.),Coping);
            Trim(BellPier[K],C+V(-61.5,-61.5,1091.),C+V(61.5,61.5,1096.5),Butter);
            for(const FBay& Inner:{FBay(C+V(-SX*55.,0.,DeckZ),SX>0.?Pi:0.),FBay(C+V(0.,-SY*55.,DeckZ),-SY*Quarter)})
            {
                Dress(BellPier[K],Inner,V(-1.,-21.,92.),V(2.2,21.,178.),Butter);
                Carved(BellPier[K],Inner,V(2.2,0.,97.),V(0.,0.,1.),60.,6,Coping);
            }
        }
        const int Crest[3]={Kit.Panel(Part::Masonry),Kit.Panel(Part::Masonry),Kit.Panel(Part::Masonry)};
        Battlement(Crest[0],FBay(V(-1470.,434.,DeckZ),-Quarter),220.,1,170.);
        Battlement(Crest[1],FBay(V(-1470.,1066.,DeckZ),Quarter),220.,2,96.);
        Battlement(Crest[2],FBay(V(-1786.,750.,DeckZ),Pi),220.,1,170.);
        for(const int Id:Crest)Kit.RestOn(Id,TowerDeck);

        const V Hub(-1470.,750.,0.);
        const int Bell=Kit.Panel(Part::Prop,260);
        Kit.Block(Bell,Hub+Lift(1040.),V(62.,62.,66.));
        Kit.RestOn(Bell,TowerCrown);
        // Three steps inside the slope of the slates.
        const int Spire=Kit.Panel(Part::Roof,260);
        Kit.Block(Spire,Hub+Lift(1255.),V(292.,292.,55.));
        Kit.Block(Spire,Hub+Lift(1385.),V(190.,190.,75.));
        Kit.Block(Spire,Hub+Lift(1550.),V(70.,70.,90.));
        Kit.RestOn(Spire,TowerCrown);
        if(!Ornate)return;

        for(int K=0;K<4;++K)
        {
            const double A=K*Quarter;
            const FBay Face(Hub+Compass(A)*342.,A);
            Dress(TowerCrown,Face,V(-2.,-352.,1120.),V(8.,352.,1134.),Amber);
            Dress(TowerCrown,Face,V(-2.,-358.,1182.),V(16.,358.,1202.),Coping);
            Corbels(TowerCrown,Face,330.,1182.,9,Butter);
            // A bed mould runs under the cornice. Two lengths go through and two butt against them.
            Dress(TowerCrown,Face,V(-2.,K%2?-339.9:-352.5,1175.),V(10.5,K%2?339.9:352.5,1182.),Butter);
            // Between the corbels the frieze is carved, with barley and bells in turn.
            for(int J=0;J<8;++J)
            {
                const double Y=330.*((2.*J+2.)/9.-1.);
                Dress(TowerCrown,Face,V(-1.,Y-26.,1138.),V(2.4,Y+26.,1178.),Butter);
                if((J+K)%2)Tolled(TowerCrown,Face,V(2.4,Y,1144.5),1.,Coping);
                else for(const double S:{-1.,1.})Carved(TowerCrown,Face,V(2.4,Y,1140.),V(0.,S*.56,.83),28.,4,Coping);
            }
            // A beast looks out of every corner, below the knob of the hip.
            Spout(TowerCrown,Hub+Compass(A+Eighth)*483.7+Lift(1165.),A+Eighth);
        }
        // A frame of oak under the crown carries the bell: two bearers over the blocks of the
        // headstock, trimmed at their ends and joisted between. None of it comes near an opening.
        for(const double S:{-1.,1.})
        {
            Trim(TowerCrown,Hub+V(S*166.-13.,-212.,1106.),Hub+V(S*166.+13.,212.,1120.5),Oak);
            Trim(TowerCrown,Hub+V(-153.,S*205.-6.,1110.),Hub+V(153.,S*205.+6.,1120.5),Tar);
            Trim(TowerCrown,Hub+V(-153.,S*110.-5.,1112.),Hub+V(153.,S*110.+5.,1120.5),Ash);
        }
        Chime(Bell,Hub+Lift(968.),1.,Copper,Gilt);
        Ringing(Bell,BellPier[0],Hub);

        // Slates hung one by one, with leaded hips. The three slates lie closer together than
        // they were quarried, for a pattern without stripes. Dark boarding lies under them all,
        // and its foot is the soffit of the eave.
        constexpr double Base=1196.,Tall=545.,Wide=378.;
        const Paint Boarding=Lit(Blend(Slate,Shale,.55),.62);
        Frustum(Spire,Hub,Base-9.,Base+Tall-6.,Wide+2.,2.,4,0.,Boarding,Boarding,true);
        Slating(Spire,Hub,Base,Tall,Wide,30);
        Eaves(Spire,Hub,Base,Wide);
        for(int K=0;K<4;++K)
        {
            const V Corner=Compass((K+.5)*Quarter)*(Wide*1.41421356);
            HipRoll(Spire,Hub+Corner*1.015+Lift(Base),Hub+Lift(Base+Tall));
            // Little lights keep watch from every slope, and a louvred one above each lets the bell out.
            Dormer(Spire,FBay(Hub+Compass(K*Quarter)*358.+Lift(Base+50.),K*Quarter),Tall/Wide,358.-Wide*(1.-50./Tall),40+2*K);
            Lucarne(Spire,FBay(Hub+Compass(K*Quarter)*(Wide*(1.-286./Tall))+Lift(Base+286.),K*Quarter),Tall/Wide,60+2*K);
        }
        // A leaden cap gathers the hips. Out of it rise a gilded ball, a collar and the pin.
        const V Peak=Hub+Lift(Base+Tall);
        const Paint Lead=Lit(Verdigris,.66),Dim=Lit(Gilt,.55),Glint=Gleam(Gilt,.28);
        Thrown(Spire,Peak,{{-25.,37.,Lead},{-20.,36.5,Verdigris},{-11.,25.,Verdigris},{-4.,16.4,Lead},{-2.,17.6,Verdigris},{1.,16.8,Lead},{2.,9.,Dim},{5.,10.4,Dim},
            {9.,15.4,Gilt},{15.,17.,Gilt},{21.,14.6,Glint},{25.5,8.4,Gilt},{29.,5.6,Dim},{33.,9.2,Gilt},{36.,9.2,Glint},{39.,5.,Dim},{58.,3.4,Gilt}},24);
        Vane(Spire,Peak+Lift(56.));
    }
    // A brace sawn out of a crooked oak. It rises from From to To and bows by Sag toward the
    // corner that it stiffens, so the opening under it keeps all its room. It runs on a little
    // way past To, into whatever it carries. Every face is laid in lengths of its own, for the
    // mason to take the grain round the curve.
    void Knee(int Id,V From,V To,double Sag,double Wide,double Deep,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr int Lengths=6;
        const V Run=To-From,Along=Run.GetSafeNormal(),Bow=(V::UpVector-Along*Along.Z).GetSafeNormal(),Aside=(Along^V::UpVector).GetSafeNormal();
        const Paint Shade=Lit(Tone,.84);
        V Spot[Lengths+1],Rise[Lengths+1],Fore[Lengths+1];
        for(int K=0;K<=Lengths;++K)
        {
            const double T=1.06*K/Lengths;
            Spot[K]=From+Run*T+Bow*(4.*Sag*T*(1.-T));
            Fore[K]=(Run+Bow*(4.*Sag*(1.-2.*T))).GetSafeNormal();
            Rise[K]=(Bow-Fore[K]*(Bow|Fore[K])).GetSafeNormal();
        }
        auto On=[&](int K,double A,double B){return Spot[K]+Aside*(A*Wide*.5)+Rise[K]*(B*Deep*.5);};
        for(int K=0;K<Lengths;++K)
        {
            const V Up0=Rise[K],Up1=Rise[K+1];
            Cell(Id,{On(K,-1.,1.),Up0,Tone},{On(K,1.,1.),Up0,Tone},{On(K+1,1.,1.),Up1,Tone},{On(K+1,-1.,1.),Up1,Tone});
            Cell(Id,{On(K,-1.,-1.),-Up0,Shade},{On(K,1.,-1.),-Up0,Shade},{On(K+1,1.,-1.),-Up1,Shade},{On(K+1,-1.,-1.),-Up1,Shade});
            for(const double S:{-1.,1.})
                Cell(Id,{On(K,S,-1.),Aside*S,Tone},{On(K,S,1.),Aside*S,Tone},{On(K+1,S,1.),Aside*S,Tone},{On(K+1,S,-1.),Aside*S,Tone});
        }
        // Both ends are sawn square.
        for(const int K:{0,Lengths})
        {
            const V Cut=K?Fore[K]:-Fore[K];
            Cell(Id,{On(K,-1.,-1.),Cut,Shade},{On(K,1.,-1.),Cut,Shade},{On(K,1.,1.),Cut,Tone},{On(K,-1.,1.),Cut,Tone});
        }
    }
    // A stone beast that leans out of a corner of the crown, under the eave. He is one skin from
    // his shoulders to his snout, with two horns laid back, and his mouth is open for the rain.
    void Spout(int Id,V Root,double Yaw)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Out=Compass(Yaw),Side=Compass(Yaw+Quarter);
        // How far out each cut lies, how far it has sunk, and half its breadth and its depth.
        static constexpr double Beast[][4]={{-8.,0.,12.,12.},{8.,-1.,11.,11.5},{24.,-3.5,8.5,9.5},{38.,-7.,8.,9.},{48.,-9.5,10.5,11.},{56.,-12.,11.,10.5},
            {64.,-15.,8.5,7.5},{70.,-17.5,6.8,5.4},{72.4,-18.4,0.,0.}};
        const int First=Mesh.P.Num();
        TArray<FGirth,TInlineAllocator<16>> Body;
        for(const auto& At:Beast)Body.Add({Root+Out*At[0]+Lift(At[1]),At[2],At[3],Lit(Butter,At[0]<30.?1.:1.04)});
        Grown(Mesh,Body,Side,10);
        for(const double S:{-1.,1.})
        {
            const V Brow=Root+Out*50.+Side*(S*5.6)-Lift(.5);
            Kernel(Mesh,Brow,Brow-Out*9.+Side*(S*3.)+Lift(9.),3.2,5,Butter,Coping);
        }
        Weather(Mesh,First,.72,1.04);
        for(const double S:{-1.,1.})Bulb(Id,Root+Out*58.6+Side*(S*8.4)-Lift(8.4),V(2.,2.,2.4),Lit(Tar,.6),6);
        Bulb(Id,Root+Out*70.6-Lift(18.2),V(3.2,4.6,3.),Lit(Tar,.45),8,FQuat(V::UpVector,Yaw));
    }
    // An ear of barley cut in relief. The bay lies on the stone. Foot is where its straw starts
    // and Aim the way it grows, both on the face, and Long is its length to the last grain. Half
    // of every grain stays in the stone.
    void Carved(int Id,const FBay& F,V Foot,V Aim,double Long,int Sides,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Out=F.Turn.GetAxisX(),Up=F.Turn.RotateVector(Aim.GetSafeNormal()),Across=Out^Up,Root=F.At(Foot);
        const Paint Deep=Lit(Tone,.7),Crest=Gleam(Tone,.16);
        const double L=Long;
        Awn(Mesh,Root+Up*(.42*L)+Out*(.016*L),Root,V::ZeroVector,.024*L,Crest,Deep);
        for(int J=0;J<7;++J)
        {
            const double Hand=J==6?0.:J%2?1.:-1.;
            const V Seat=Root+Up*(L*(.34+.095*J))+Across*(.022*L*Hand)+Out*(.012*L),Tip=Seat+(Up*(J==6?1.:.84)+Across*(.54*Hand))*(.19*L);
            Kernel(Mesh,Seat,Tip,.055*L,Sides,Deep,Crest);
            if(J>1)Awn(Mesh,Tip-Up*(.03*L),Tip+(Up+Across*(.42*Hand))*(.2*L),V::ZeroVector,.014*L,Crest,Deep);
        }
    }
    // A little bell cut in the same stone, mouth down, with its clapper showing. Half of it
    // stays in the wall as well. The bay lies on the stone and Mouth on the face.
    void Tolled(int Id,const FBay& F,V Mouth,double Size,const Paint& Tone)
    {
        const double S=Size;
        const Paint Deep=Lit(Tone,.7),Crest=Gleam(Tone,.16);
        Thrown(Id,F.At(Mouth),{{0.,0.,Lit(Tone,.5)},{0.,10.5*S,Deep},{1.*S,11.6*S,Tone},{3.*S,11.*S,Tone},{6.*S,8.6*S,Tone},{12.*S,6.6*S,Tone},{18.*S,5.6*S,Tone},
            {22.*S,4.*S,Crest},{24.5*S,1.7*S,Deep},{27.*S,2.6*S,Tone},{29.*S,0.,Crest}},12);
        Bulb(Id,F.At(Mouth-Lift(1.2*S)),V(2.4*S),Tone,8);
    }
    // All that rings the great bell, hung under the crown and clear of anyone below. The bell
    // sits up against its headstock, strapped through its canons. Half a wheel hangs from the
    // headstock, and the rope lies under that, climbs over a sheave on the crown and is led
    // to the corner of a pier, which takes it down through the floor.
    void Ringing(int Id,int Pier,V Hub)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        constexpr double Axle=1100.;
        const V Arbor=Hub+Lift(Axle);
        // The clapper, from its flight and its ball up to the staple in the crown.
        Thrown(Id,Hub,{{951.,0.,Iron},{951.6,3.2,Iron},{955.,3.8,Iron},{957.,8.6,Iron},{961.,13.4,Iron},{967.,15.,Gleam(Iron,.12)},{973.,13.4,Iron},{978.,8.2,Iron},
            {982.,4.4,Iron},{1040.,3.,Iron},{1061.,2.6,Iron},{1062.5,4.6,Iron},{1069.,4.6,Iron}},16,.7);
        // The headstock turns in two blocks of oak, with an iron ferrule and a pin at either end.
        Beam(Id,Arbor-V(180.,0.,0.),Arbor+V(180.,0.,0.),26.,24.,Tar);
        for(const double S:{-1.,1.})
        {
            const V End=Arbor+V(S*180.,0.,0.);
            Trim(Id,End+V(-S*25.,-22.,-22.),End+V(-S*3.,22.,21.),Oak);
            Trim(Id,End+V(-S*26.2,-7.,-23.6),End+V(-S*1.8,7.,-22.),Iron);
            Trim(Id,End+V(-S*2.2,-14.2,-13.2),End+V(S*.6,14.2,13.2),Iron);
            Thrown(Id,End,{{.6,6.2,Iron},{4.,6.,Gleam(Iron,.2)},{5.4,4.4,Iron},{5.4,0.,Lit(Iron,.8)}},10,1.,FQuat::FindBetweenNormals(V::UpVector,V(S,0.,0.)));
            // A strap goes up through the canons on this side and over the top.
            const V Hasp=Arbor+V(S*12.,0.,0.);
            for(const double T:{-1.,1.})Trim(Id,Hasp+V(-2.5,T*13.,-14.6),Hasp+V(2.5,T*15.4,13.4),Iron);
            Trim(Id,Hasp+V(-2.5,-15.4,12.),Hasp+V(2.5,15.4,14.4),Iron);
        }
        // Half a wheel: a rail across the headstock, the rim below it and five spokes between.
        const FBay Wheeling(Arbor-V(120.,0.,0.),0.);
        Beam(Id,Wheeling.At(V(0.,-67.,0.)),Wheeling.At(V(0.,67.,0.)),7.,9.,Oak);
        Ring(Id,Wheeling,V::ZeroVector,64.,3.6,Oak,28,8,Pi,2.*Pi);
        Trim(Id,Wheeling.Base+V(-4.5,-14.4,-13.4),Wheeling.Base+V(4.5,14.4,13.4),Iron);
        for(int K=1;K<6;++K)
        {
            const V D(0.,-cos(K*Pi/6.),-sin(K*Pi/6.));
            Beam(Id,Wheeling.At(D*12.),Wheeling.At(D*62.),4.4,5.6,K%2?Oak:Ash);
        }
        // The rope is knotted to the far end of the rail and lies in the rim.
        Ring(Id,Wheeling,V::ZeroVector,68.6,1.5,Linen,28,6,Pi,2.*Pi);
        Bulb(Id,Wheeling.At(V(0.,68.6,2.)),V(2.8),Linen,6);
        // A copper sheave in an iron stirrup turns it down again.
        const V Block=Wheeling.At(V(0.,-75.4,10.));
        const Paint Cheek=Gleam(Copper,.2),Groove=Lit(Copper,.6);
        Thrown(Id,Block,{{-2.6,0.,Iron},{-2.6,3.,Iron},{-2.2,7.4,Copper},{-1.4,7.6,Cheek},{-.8,5.6,Groove},{.8,5.6,Groove},{1.4,7.6,Cheek},{2.2,7.4,Copper},
            {2.6,3.,Iron},{2.6,0.,Iron}},14,1.,Outward());
        for(const double S:{-1.,1.})Trim(Id,Block+V(S*3.,-4.6,-4.),Block+V(S*4.2,4.6,10.5),Iron);
        TArray<FGirth,TInlineAllocator<16>> Line;
        auto Lay=[&](V Spot){Line.Add({Spot,1.5,1.5,Linen});};
        Lay(Wheeling.At(V(0.,-68.6,.4)));
        Lay(Wheeling.At(V(0.,-68.6,9.)));
        for(const double A:{.35,.87,1.4,1.92,2.4365})Lay(Block+V(0.,6.8*cos(A),6.8*sin(A)));
        Grown(Mesh,Line,V(1.,0.,0.),6);
        // From there it runs down to a ring in the corner of the pier, with a little slack in it.
        const V Leave=Line.Last().At,Cleat(Hub.X-222.,Hub.Y-222.,938.),Fall=Cleat-Leave;
        Line.Reset();
        for(int K=0;K<=8;++K)Lay(Leave+Fall*(K/8.)-Lift(.3*K*(8-K)));
        Grown(Mesh,Line,(Fall^V::UpVector).GetSafeNormal(),6);
        Bulb(Id,Cleat+V(2.,2.,-2.),V(5.),Iron,8);
        // The pier keeps the rest: two staples hold the rope to its corner, and a boss of oak on
        // the plinth lets it through to the ringers below.
        const V Run=Cleat+V(3.4,3.4,0.);
        Kit.Rod(Pier,Run-Lift(3.),V(Run.X,Run.Y,DeckZ+27.),1.5,Linen,6);
        for(const double Z:{812.,880.})Bulb(Pier,V(Run.X-1.2,Run.Y-1.2,Z),V(2.6,2.6,1.6),Iron,6);
        Thrown(Pier,V(Run.X,Run.Y,DeckZ+26.),{{0.,5.6,Lit(Oak,.7)},{1.8,5.,Oak},{2.6,3.4,Gleam(Oak,.1)},{1.4,2.,Lit(Tar,.5)}},10);
    }
    // A gabled light on the slope of the spire. The bay stands on its sill, Gap in front of the
    // slates, and Slope is the rise of the spire over its run. The stone goes down into the
    // roof, so nothing hangs in the air below the sill. Its own little roof is slated like the
    // big one, a gilded ear is carved in the gable and a turned knob ends the ridge.
    void Dormer(int Id,const FBay& F,double Slope,double Gap,int Salt)
    {
        Dress(Id,F,V(-150.,-42.,-26.),V(0.,42.,92.),Honey);
        Lancet(Id,F,16.,18.,32.,Glow);
        if(!Ornate)return;
        const V Back=-F.Turn.GetAxisX();
        const Paint Shade=Lit(Butter,.6);
        Shard(Id,F.At(V(12.,-56.,84.)),F.At(V(12.,56.,84.)),F.At(V(12.,0.,156.)),Butter);
        // The gable oversails the wall, and shows its bed from below.
        Sheet(Id,F.At(V(0.,-56.,84.)),F.At(V(12.,-56.,84.)),F.At(V(12.,56.,84.)),F.At(V(0.,56.,84.)),V(0.,0.,-1.),Shade,Shade);
        for(const double S:{-1.,1.})
        {
            // A kneeler carries each foot of it.
            Dress(Id,F,V(0.,S*42.,72.),V(13.,S*57.,81.6),Coping);
            Gablet(Id,F.At(V(14.,S*56.,84.)),Back,F.Turn.RotateVector(V(0.,-S*56.,72.)/91.214),F.Turn.RotateVector(V(0.,S*72.,56.)/91.214),91.214,
                20.+Gap+84./Slope,20.+Gap+156./Slope,4,19.,Salt+(S>0.?1:0));
            Pole(Id,F.At(V(13.,S*58.,81.6)),F.At(V(13.,0.,157.6)),3.6,Verdigris,8);
        }
        Pole(Id,F.At(V(15.,0.,158.)),F.At(V(-20.-Gap-156./Slope,0.,158.)),3.4,Verdigris,8);
        // The apron starts where the lead meets the foot of the wall.
        Flashing(Id,F,Slope,Gap,42.,Slope*(5.2*Slope/FMath::Sqrt(1.+Slope*Slope)-Gap),81.,true);
        Knob(Id,F.At(V(13.,0.,168.)),4.6,Gilt);
        Ear(Id,F.At(V(13.2,0.,95.)),V(0.,0.,1.),46.,Gilt);
    }
    // A louvred light high on the spire, to let the bell out. It is framed in tarred oak under
    // a slated gable of its own, its cheeks are hung with slate, and an ear of barley stands on
    // its ridge. The bay stands on the slates at its sill.
    void Lucarne(int Id,const FBay& F,double Slope,int Salt)
    {
        if(!Ornate)return;
        const V Back=-F.Turn.GetAxisX();
        const Paint Dusk=Lit(Tar,.4),Cheek=Lit(Blend(Slate,Shale,.5),.86);
        // The dark of the spire lies behind the boards.
        Sheet(Id,F.At(V(9.,-27.,2.)),F.At(V(9.,27.,2.)),F.At(V(9.,27.,76.)),F.At(V(9.,-27.,76.)),F.Turn.GetAxisX(),Dusk,Dusk);
        Dress(Id,F,V(-2.,-31.,-4.),V(25.,31.,3.),Tar);
        Dress(Id,F,V(12.,-31.,75.),V(24.,31.,83.),Tar);
        // Six boards, each with its outer edge down to shed the rain.
        for(int K=0;K<6;++K)
            Dress(Id,F,V(9.,-20.5,8.+11.5*K),V(23.,20.5,10.4+11.5*K),K%2?Oak:Ash,FQuat(V::RightVector,.62));
        Shard(Id,F.At(V(24.5,-31.,83.)),F.At(V(24.5,31.,83.)),F.At(V(24.5,0.,118.4)),Tar);
        for(const double S:{-1.,1.})
        {
            Dress(Id,F,V(13.,S*20.,2.),V(22.,S*29.,76.),Tar);
            // The cheek goes up behind the eave of the gable, so that no daylight shows under it.
            Sheet(Id,F.At(V(20.,S*27.,-2.)),F.At(V(-4.,S*27.,-2.)),F.At(V(-88./Slope-4.,S*27.,88.)),F.At(V(20.,S*27.,88.)),F.Turn.GetAxisY()*S,
                Lit(Cheek,.84),Cheek);
            Gablet(Id,F.At(V(27.,S*35.,80.)),Back,F.Turn.RotateVector(V(0.,-S*35.,40.)/53.151),F.Turn.RotateVector(V(0.,S*40.,35.)/53.151),53.151,
                32.+80./Slope,32.+120./Slope,3,16.,Salt+(S>0.?1:0));
            Pole(Id,F.At(V(26.,S*36.4,78.4)),F.At(V(26.,0.,121.)),2.6,Verdigris,6);
        }
        Pole(Id,F.At(V(28.,0.,121.2)),F.At(V(-32.-120./Slope,0.,121.2)),2.8,Verdigris,6);
        Flashing(Id,F,Slope,0.,27.,4.,74.,false);
        Ear(Id,F.At(V(25.,0.,121.)),F.Turn.RotateVector(V(.22,0.,1.)),34.,Gilt);
    }
    // A gilded cockerel turned into the wind, over an arrow and four short arms. He is
    // modelled in the round, 42 cm from his feet to his comb.
    void Vane(int Id,V Pin)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const Paint Deep=Lit(Gilt,.6),Crest=Gleam(Gilt,.28);
        const V Star=Pin-Lift(26.);
        for(int K=0;K<4;++K)
        {
            // Every arm tapers, and holds an ear of barley out to its quarter of the sky.
            const V D=Compass(K*Quarter);
            const FGirth Arm[]={{Star,2.7,2.7,Deep},{Star+D*12.,1.8,2.1,Gilt},{Star+D*28.,1.2,1.3,Gilt}};
            Grown(Mesh,Arm,V::UpVector^D,6);
            Ear(Id,Star+D*27.,D+Lift(.42),30.,Gilt);
        }
        const V Nose=-Breeze(),Side=V::UpVector^Nose,Mid=Pin+Lift(52.);
        auto On=[&](double X,double Z){return Mid+Nose*X+Lift(Z);};
        const int First=Mesh.P.Num();
        // From the root of the tail over the breast and the neck to the beak.
        static constexpr double Bird[][4]={{-26.,17.,0.,0.},{-20.,14.5,2.6,4.6},{-9.,10.,5.2,8.2},{3.,8.,6.2,9.6},{13.,13.,5.4,8.6},{19.5,22.,3.8,5.8},
            {23.,30.,3.1,4.4},{27.5,35.,3.3,3.9},{32.5,34.6,2.2,2.6},{36.,33.4,1.1,1.2},{41.,31.6,0.,0.}};
        TArray<FGirth,TInlineAllocator<16>> Body;
        for(const auto& At:Bird)Body.Add({On(At[0],At[1]),At[2],At[3],Gilt});
        Grown(Mesh,Body,Side,12);
        // Five sickle feathers. Each bows over its own middle.
        static constexpr double Sickles[][4]={{-25.,37.,-37.,41.},{-31.,34.,-45.,30.},{-32.,27.,-46.,19.},{-32.,20.,-45.,9.},{-28.,13.,-39.,2.}};
        for(const auto& At:Sickles)
        {
            const V Root=On(-19.,15.),Bend=On(At[0],At[1]),End=On(At[2],At[3]);
            auto Along=[&](double T){return FMath::Lerp(FMath::Lerp(Root,Bend,T),FMath::Lerp(Bend,End,T),T);};
            const FGirth Quill[]={{Root,1.2,1.8,Deep},{Along(.36),1.1,3.6,Gilt},{Along(.72),.8,3.,Crest},{End,0.,0.,Crest}};
            Grown(Mesh,Quill,Side,4);
        }
        Kernel(Mesh,On(33.,31.5),On(31.,24.),1.7,4,Deep,Gilt);
        Weather(Mesh,First,.7,1.06);
        static constexpr double Comb[][2]={{20.,34.},{24.,37.6},{28.,38.8},{32.,37.}},Points[][2]={{20.5,41.},{25.5,42.},{30.5,41.4}};
        for(int K=0;K<3;++K)Shard(Id,On(Comb[K][0],Comb[K][1]),On(Comb[K+1][0],Comb[K+1][1]),On(Points[K][0],Points[K][1]),Crest);
        Kit.Rod(Id,Pin,Mid,2.2,Gilt,6);
        // The arrow lies below him.
        const V Shaft=Pin+Lift(30.);
        Kit.Rod(Id,Shaft-Nose*44.,Shaft+Nose*46.,1.8,Gilt,6);
        Kernel(Mesh,Shaft+Nose*42.,Shaft+Nose*60.,4.4,6,Deep,Crest);
        Leaf(Id,Shaft-Nose*47.+Lift(6.5),Shaft-Nose*47.-Lift(6.5),Shaft-Nose*33.-Lift(1.),Shaft-Nose*33.+Lift(1.),Crest,Deep);
    }

    // The same turning as Thrown, from rings that were counted out.
    void Turned(int Id,V Foot,TConstArrayView<FRing> Rings,int Sides,FQuat Lie=FQuat::Identity,double Shade=1.)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const V Base=Kit.At(Foot);
        const FQuat Pose=Kit.Turn(Lie);
        for(const FRing& Each:Rings)for(int K=0;K<Sides;++K)
            Mesh.Vertex(Base+Pose.RotateVector(Compass(-K*2.*Pi/Sides)*Each.R+Lift(Each.Z)),V::UpVector,Each.Tone);
        Knit(Mesh,First,Sides,true);
        if(Shade<1.)Weather(Mesh,First,Shade);
    }
    // Slates hung one by one on a pitch, in lapped courses that break bond. Eave is a point on
    // its lower edge, Side runs along that, Climb goes up the slope and Out looks away from it.
    // The pitch reaches from Low to High across, both asked at any distance up the slope, and a
    // slate is cut where it would pass either. Each lifts at its tail, leans a little from its
    // neighbours and has an edge of its own, which stays under two centimetres thick so that
    // the mason leaves it bare. With Bands, every sixth course is cut to a point in the palest
    // slate. Size is the breadth of one slate, Drop is how far the first course hangs over the
    // eave, and Salt gives every pitch slates of its own. A course too short for one slate
    // ends the pitch. Something else has to cover what is left above it.
    template<class TLow,class THigh> void Hang(int Id,V Eave,V Side,V Climb,V Out,double Long,int Rows,double Size,double Drop,bool Bands,int Salt,
        TLow Low,THigh High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const double Gauge=Long/Rows,Lap=.36*Gauge,Fine=FMath::Min(1.,Size/27.);
        const double Proud=4.2*Fine,Bedded=Fine,Thick=1.8*Fine;
        for(int J=0;J<Rows;++J)
        {
            const double Lip=J?J*Gauge-1.:-Drop,Nail=FMath::Min((J+1)*Gauge+Lap,Long-.5),From=Low(Lip),Reach=High(Lip)-From;
            if(Reach<1.1*Size)break;
            const bool Pointed=Bands && J%6==4;
            const int Count=FMath::Max(1,FMath::RoundToInt32(Reach/(Pointed?.89*Size:Size)));
            const double Broad=Reach/Count,Shift=J%2?.5:0.;
            for(int K=0;K<Count+(J%2);++K)
            {
                const V Place(Salt*7.3+J*1.7,K*3.1+Salt,J*.61);
                const double Left=From+(K-Shift)*Broad+.25,Right=Left+Broad-.5;
                const double Tail=Lip+(J?2.2*Fine*(Quirk(Place,1)-.5):0.),Span=Nail-Tail;
                if(FMath::Min(Right,From+Reach)-FMath::Max(Left,From)<4.)continue;
                // Three quarries, and no two slates weathered alike.
                const double Vein=Quirk(Place,2),Wear=.93+.14*Quirk(Place,3);
                const Paint Tone=Pointed?Blend(Slate,Dove,.8):Blend(Slate,Vein<.36?Shale:Vein<.74?Slate:Dove,.55);
                const V Way=(Out+Climb*((Proud-Bedded)/Span)).GetSafeNormal();
                auto On=[&](double X,double S)
                {
                    const double Near=Low(S),Far=FMath::Max(Near,double(High(S)));
                    return Eave+Climb*S+Side*FMath::Clamp(X,Near,Far)+Out*FMath::Lerp(Proud,Bedded,(S-Tail)/Span);
                };
                // Round from the head: place across, place up the slope and the lean.
                const double Cut=Pointed?.42*Broad:3.2*Fine,Mid=.5*(Left+Right);
                const double Plain[][3]={{Left,Nail,-1.},{Right,Nail,1.},{Right,Tail+Cut,1.},{Right-Cut,Tail,.6},{Left+Cut,Tail,-.6},{Left,Tail+Cut,-1.}};
                const double Spear[][3]={{Left,Nail,-1.},{Right,Nail,1.},{Right,Tail+Cut,1.},{Mid,Tail-2.,0.},{Left,Tail+Cut,-1.}};
                const double (*Edge)[3]=Pointed?Spear:Plain;
                const int Corners=Pointed?5:6,First=Mesh.P.Num();
                for(int I=0;I<Corners;++I)
                    Mesh.Vertex(Kit.At(On(Edge[I][0],Edge[I][1])),Kit.Heading.RotateVector((Way+Side*(.11*Edge[I][2])).GetSafeNormal()),
                        Lit(Tone,Wear*(I<2?.7:1.06)));
                for(int I=2;I<Corners;++I)Stitch(Mesh,First,First+I-1,First+I);
                // The cut edge of the tail, from one shoulder round to the other.
                const int Rim=Mesh.P.Num();
                for(int I=2;I<Corners;++I)
                {
                    const V Spot=On(Edge[I][0],Edge[I][1]),Look=Kit.Heading.RotateVector((Side*(.75*Edge[I][2])-Climb).GetSafeNormal());
                    Mesh.Vertex(Kit.At(Spot),Look,Lit(Tone,.52*Wear));
                    Mesh.Vertex(Kit.At(Spot-Way*Thick),Look,Lit(Tone,.4*Wear));
                }
                for(int I=0;I+3<Corners;++I)
                {
                    Stitch(Mesh,Rim+2*I,Rim+2*I+2,Rim+2*I+3);
                    Stitch(Mesh,Rim+2*I,Rim+2*I+3,Rim+2*I+1);
                }
            }
        }
    }
    // The four slopes of a spire in slates, cut at the hips. Wide is half its foot. The leaden
    // cap covers whatever is left under the peak.
    void Slating(int Id,V Hub,double Base,double Tall,double Wide,int Rows)
    {
        const double Long=FMath::Sqrt(Wide*Wide+Tall*Tall);
        for(int Face=0;Face<4;++Face)
        {
            const V D=Compass(Face*Quarter);
            // Half the breadth of the slope this far up it, just short of the hip.
            auto Half=[&](double S){return FMath::Max(0.,Wide*(1.-S/Long)-1.);};
            // The first course hangs as far over the eave as the old lip did, and no further.
            Hang(Id,Hub+D*Wide+Lift(Base),Compass(Face*Quarter+Quarter),(Lift(Tall)-D*Wide)/Long,(D*Tall+Lift(Wide))/Long,Long,Rows,26.,7.,true,Face,
                [&](double S){return -Half(S);},Half);
        }
    }
    // A flat leaf that shows the side looking along Toward, whichever way its corners go round.
    // It is washed from its first two corners to its last two.
    void Sheet(int Id,V P0,V P1,V P2,V P3,V Toward,const Paint& Low,const Paint& High)
    {
        if((((P1-P0)^(P2-P0))|Toward)<0.)Leaf(Id,P3,P2,P1,P0,High,Low);
        else Leaf(Id,P0,P1,P2,P3,Low,High);
    }
    // Lead dressed over the slates where a light stands in the roof: a strip beside either
    // cheek with its outer edge turned down, and an apron below the front of one that is built
    // of stone. The bay stands as it does for the light and Half is half the breadth between
    // the cheeks. The strips run from Low to High above the sill.
    void Flashing(int Id,const FBay& F,double Slope,double Gap,double Half,double Low,double High,bool Apron)
    {
        if(!Ornate)return;
        const V Away=F.Turn.RotateVector(V(Slope,0.,1.).GetSafeNormal()),Fall=F.Turn.RotateVector(V(1.,0.,-Slope).GetSafeNormal());
        const Paint Lead=Lit(Verdigris,.66),Dull=Lit(Verdigris,.5);
        const double Foot=Apron?Low-13.:Low;
        // A place over the slates: this far aside, this high above the sill and this proud of the roof.
        auto On=[&](double Y,double Z,double Proud){return F.At(V(-Gap-Z/Slope,Y,Z))+Away*Proud;};
        for(const double S:{-1.,1.})
        {
            const double In=S*Half,Rim=S*(Half+7.);
            Sheet(Id,On(In,Low,5.2),On(Rim,Low,5.2),On(Rim,High,5.2),On(In,High,5.2),Away,Lead,Lead);
            Sheet(Id,On(Rim,Foot,5.2),On(Rim,Foot,.6),On(Rim,High,.6),On(Rim,High,5.2),F.Turn.GetAxisY()*S,Dull,Dull);
        }
        if(!Apron)return;
        Sheet(Id,On(-Half-7.,Low,5.2),On(Half+7.,Low,5.2),On(Half+7.,Foot,5.2),On(-Half-7.,Foot,5.2),Away,Lead,Lead);
        Sheet(Id,On(-Half-7.,Foot,5.2),On(Half+7.,Foot,5.2),On(Half+7.,Foot,.6),On(-Half-7.,Foot,.6),Fall,Dull,Dull);
    }
    // One pitch of a small gable in the same slates, with the boarding that shows in their
    // joints and the oak that shows from below. Eave is the front corner of its lower edge and
    // Back runs along that into the big roof. It is Near long at the eave and Far at the ridge.
    void Gablet(int Id,V Eave,V Back,V Climb,V Out,double Deep,double Near,double Far,int Rows,double Size,int Salt)
    {
        if(!Ornate)return;
        auto Room=[&](double S){return FMath::Lerp(Near,Far,FMath::Clamp(S/Deep,0.,1.));};
        Hang(Id,Eave,Back,Climb,Out,Deep,Rows,Size,2.6,false,Salt,[](double){return 0.;},Room);
        const V Foot=Eave-Climb*2.,Ridge=Eave+Climb*Deep;
        const Paint Boarding=Lit(Blend(Slate,Shale,.55),.62);
        Sheet(Id,Foot-Out*.5,Foot+Back*Near-Out*.5,Ridge+Back*Far-Out*.5,Ridge-Out*.5,Out,Boarding,Boarding);
        Sheet(Id,Foot-Out*1.7,Foot+Back*Near-Out*1.7,Ridge+Back*Far-Out*1.7,Ridge-Out*1.7,-Out,Lit(Oak,.74),Lit(Oak,.56));
        // A tarred board closes the eave, up to the tails of the first course.
        const V Brim=Out*(2.2*FMath::Min(1.,Size/27.));
        Sheet(Id,Foot-Out*1.7,Foot+Back*Near-Out*1.7,Foot+Back*Near+Brim,Foot+Brim,-Climb,Lit(Tar,.8),Tar);
    }
    // Under the first course of the spire runs a tarred board, and the feet of the rafters show
    // below the boarding, between that and the cornice.
    void Eaves(int Id,V Hub,double Base,double Wide)
    {
        constexpr int Feet=22;
        for(int K=0;K<4;++K)
        {
            // The board stands just inside the tails of the slates, so that no sky shows between.
            const FBay F(Hub+Compass(K*Quarter)*(Wide+6.6)+Lift(Base),K*Quarter);
            // Two boards run through and two butt against them, so no corner is laid twice.
            const double Half=K%2?Wide-5.5:Wide+6.6;
            Dress(Id,F,V(-12.,-Half,-12.6),V(0.,Half,-5.6),Tar);
            for(int J=0;J<Feet;++J)
            {
                const double Y=(Wide-26.)*((2.*J+1.)/Feet-1.);
                Dress(Id,F,V(-27.,Y-3.6,-16.4),V(-11.,Y+3.6,-9.2),J%2?Oak:Lit(Oak,.9));
            }
        }
    }
    // A copper roll down one hip, green with age. It is welted every arm's length and thins
    // toward the peak, where the cap takes it in. Over the eave it ends in a turned knob.
    void HipRoll(int Id,V Foot,V Peak)
    {
        if(!Ornate)return;
        constexpr int Welts=11;
        const V Run=Peak-Foot;
        const double Long=Run.Size()-30.;
        const Paint Dark=Lit(Verdigris,.62),Bright=Gleam(Verdigris,.2);
        auto Girth=[&](double Z){return 8.6-2.4*Z/Long;};
        TArray<FRing,TInlineAllocator<64>> Rings;
        Rings.Add({-17.,0.,Dark});
        Rings.Add({-15.4,5.2,Verdigris});
        Rings.Add({-10.,9.8,Bright});
        Rings.Add({-4.6,8.8,Verdigris});
        Rings.Add({-1.4,6.,Dark});
        for(int K=0;K<Welts;++K)
        {
            const double Z0=Long*K/Welts,Z1=Long*(K+1.)/Welts,Mid=.5*(Z0+Z1);
            Rings.Add({Z0,Girth(Z0)+2.3,Bright});
            Rings.Add({Z0+2.6,Girth(Z0)+2.1,Verdigris});
            Rings.Add({Z0+4.4,Girth(Z0),Dark});
            Rings.Add({Mid+2.,Girth(Mid),Verdigris});
            Rings.Add({Z1-1.8,Girth(Z1),Lit(Verdigris,.84)});
        }
        Rings.Add({Long,Girth(Long)+1.6,Verdigris});
        Rings.Add({Long+8.,Girth(Long)-1.,Dark});
        Turned(Id,Foot,Rings,10,FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal()),.8);
    }

    // ---- Broken clerestory, grand stair and high terrace ------------------
    int Nave[5]={},Ruin[6]={},Deck[4]={};
    int HighPatio=INDEX_NONE,Landing=INDEX_NONE;

    // Loose blocks along the top of a wall that lost the rest of itself. Most is
    // the tallest one, and it stays small wherever somebody could stand. None of
    // them is quite level any more, but they lean less in those places as well.
    void Rubble(int Id,const FBay& F,double Y0,double Y1,double Top,int Seed,double Most=27.)
    {
        if(!Ornate)return;
        FRandomStream Mason(Seed);
        double Y=Y0+2.;
        for(int K=0;K<24 && Y<Y1-14.;++K)
        {
            const double Wide=FMath::Min(double(Mason.FRandRange(26.f,58.f)),Y1-2.-Y);
            const double Tall=K%4==3?0.:Most*Mason.FRandRange(.25f,1.f),In=Mason.FRandRange(0.f,7.f);
            if(Tall>0.)Dress(Id,F,V(-49.+In,Y,Top-3.),V(-1.-In*.4,Y+Wide-2.,Top+Tall),K%3==0?Coping:K%3==1?Butter:Amber,FQuat(V::ForwardVector,.0022*Most*sin(2.3*K+Seed)));
            Y+=Wide;
        }
    }
    void Clerestory()
    {
        // The nave wall. Its arches lead into the undercroft of the threshing deck.
        Nave[0]=Wall(V(-1140.,700.,Bed),V(-812.,750.,WalkZ),Honey);
        Nave[1]=Wall(V(-612.,700.,Bed),V(-517.,750.,WalkZ),Honey);
        Mass(Nave[1],V(-812.,700.,Head),V(-612.,750.,WalkZ),Honey);
        Mass(Nave[1],V(-517.,700.,Head),V(-317.,750.,WalkZ),Honey);
        Nave[2]=Wall(V(-317.,700.,Bed),V(210.,750.,WalkZ),Honey);
        Nave[3]=Wall(V(210.,700.,Bed),V(745.,750.,WalkZ),Honey);
        Nave[4]=Wall(V(945.,700.,Bed),V(1110.,750.,WalkZ),Honey);
        Mass(Nave[4],V(745.,700.,Head),V(945.,750.,WalkZ),Honey);
        if(!Ornate)return;
        const FBay Yard(V(0.,700.,0.),-Quarter),Vault(V(0.,750.,0.),Quarter);
        const double Doors[]={-712.,-417.,845.};
        for(int K=0;K<3;++K)
        {
            const int Over=K<2?Nave[1]:Nave[4],Left=K==0?Nave[0]:K==1?Nave[1]:Nave[3],Right=K==0?Nave[1]:K==1?Nave[2]:Nave[4];
            Portal(Over,Left,Right,Yard.Shift(Doors[K]),100.);
            Portal(Over,Right,Left,Vault.Shift(-Doors[K]),100.);
        }
        Courses(Nave[0],Vault,812.,1140.);
        Courses(Nave[2],Vault,-210.,317.);
        Courses(Nave[3],Vault,-745.,-210.);
        Courses(Nave[3],Yard,600.,745.,true,352.);
        Courses(Nave[4],Yard,945.,1110.,true,352.);
        Ashlar(Nave[3],Yard,330.,600.,190.,312.,5,9612);
        Ashlar(Nave[2],Vault,-200.,300.,60.,300.,9,9613);
        for(double X:{-940.,-1050.})Lancet(Nave[0],Vault.Shift(-X),122.,24.,84.,Glow);
        for(double X:{330.,480.,630.})Lancet(Nave[3],Vault.Shift(-X),122.,28.,90.,Glow);
        Sconce(Nave[3],Yard,705.,290.,13.);
        Sconce(Nave[4],Yard,985.,290.,13.);
        Quoins(Nave[4],V(1110.,700.,0.),1.,-1.,46.,322.);
    }
    // Everything above the deck. It waits for the slabs it stands on.
    void HighWalls()
    {
        const double Middle[]={-1000.,-710.,-400.,130.},Half[]={140.,150.,160.,170.};
        const double Tops[]={336.,680.,540.,400.},Sills[]={96.,400.,180.,95.},Heads[]={252.,620.,400.,280.},Light[]={90.,70.,70.,70.};
        for(int K=0;K<4;++K)
        {
            Ruin[K]=Kit.Panel(Part::Masonry,300);
            const FBay F(V(Middle[K],700.,WalkZ),-Quarter),Room=F.Back(50.);
            Pierced(Ruin[K],F,50.,-Half[K],Half[K],0.,Tops[K],-Light[K],Light[K],Sills[K],Heads[K]);
            if(!Ornate)continue;
            Loophole(Ruin[K],F,-Light[K],Light[K],Sills[K],Heads[K]);
            Loophole(Ruin[K],Room,-Light[K],Light[K],Sills[K],Heads[K]);
            if(K==0)continue;
            // A stone ring and the stump of a mullion are left of the tracery.
            const double Eye=Heads[K]-33.;
            Ring(Ruin[K],F,V(-25.,0.,Eye),28.,5.,Coping,24,6);
            for(double S:{-1.,1.})Dress(Ruin[K],F,V(-29.,S*31.,Eye-4.),V(-21.,S*Light[K],Eye+4.),Butter);
            Dress(Ruin[K],F,V(-30.,-4.,Sills[K]),V(-20.,4.,Sills[K]+(K==2?30.:20.)),Coping);
            for(const FBay* Face:{&F,&Room})
            {
                Ashlar(Ruin[K],*Face,-Half[K],Half[K],16.,Sills[K]-22.,K==1?6:3,9620+K);
                if(K>1)Ashlar(Ruin[K],*Face,-Half[K],Half[K],Heads[K]+62.,Tops[K]-12.,3,9624+K);
            }
            Rubble(Ruin[K],F,-Half[K],Half[K],Tops[K],9628+K);
            Dress(Ruin[K],F,V(-2.,-Half[K],Heads[K]+42.),V(7.,Half[K],Heads[K]+50.),Coping);
        }
        // One side of the great arch still reaches over the way through.
        Mass(Ruin[2],V(-240.,700.,692.),V(-196.,750.,772.),Honey);
        Ruin[4]=Kit.Panel(Part::Masonry);
        Mass(Ruin[4],V(300.,700.,WalkZ),V(520.,750.,500.),Honey);
        Mass(Ruin[4],V(520.,700.,WalkZ),V(700.,750.,414.),Honey);
        Ruin[5]=Kit.Panel(Part::Masonry);
        Battlement(Ruin[5],FBay(V(905.,725.,WalkZ),-Quarter),205.,2,112.);
        Rest(Ruin[0],{Nave[0],Deck[0]});
        Rest(Ruin[1],{Nave[0],Nave[1],Deck[0]});
        Rest(Ruin[2],{Nave[1],Nave[2],Deck[1]});
        Rest(Ruin[3],{Nave[2],Nave[3],Deck[2]});
        Rest(Ruin[4],{Nave[3],Deck[2],Deck[3]});
        Rest(Ruin[5],{Nave[3],Nave[4],Deck[3]});

        // The high terrace joins the grand stair to the belfry.
        const int Legs[2]={Wall(V(-905.,420.,Bed),V(-860.,465.,Below),Butter),Wall(V(-905.,1035.,WalkZ),V(-860.,1080.,Below),Butter,{Deck[0]})};
        HighPatio=Boards(V(-1140.,420.,Below),V(-860.,1080.,DeckZ),Coping,{TowerHigh[1],TowerHigh[2],Ruin[0],Legs[0],Legs[1]});
        const int Crest[2]={Kit.Panel(Part::Masonry),Kit.Panel(Part::Masonry)};
        Battlement(Crest[0],FBay(V(-1000.,434.,DeckZ),-Quarter),140.,1,132.);
        Battlement(Crest[1],FBay(V(-1000.,1066.,DeckZ),Quarter),140.,1,132.);
        Battlement(Crest[1],FBay(V(-874.,901.,DeckZ),0.),151.,1,150.);
        for(const int Id:Crest)Kit.RestOn(Id,HighPatio);

        // Two broad flights. The first is solid, and the second bridges the yard arches.
        Flight(V(580.,585.,0.),Pi,590.,WalkZ,230.,9640);
        Landing=Wall(V(-270.,470.,Bed),V(-10.,700.,WalkZ),Honey);
        Breastwork(Landing,FBay(V(-140.,482.,WalkZ),-Quarter),-130.,130.,86.);
        const int Prop=Wall(V(-588.,474.,Bed),V(-546.,516.,514.),Butter);
        const int Second=Kit.Stairs(V(-270.,585.,WalkZ),Pi,590.,WalkZ,230.,Coping,Amber);
        constexpr double Slope=WalkZ/590.;
        Fence(Second,V(-282.,477.,WalkZ+12.*Slope),V(-858.,477.,WalkZ+588.*Slope),V(0.,1.,0.),84.,Honey,Coping);
        Rest(Second,{Landing,Prop,HighPatio});
        if(!Ornate)return;

        const FBay Gap(V(-140.,700.,0.),-Quarter);
        static constexpr double Curve[]={100.,602.,690.,702.};
        for(int K=0;K<7;++K)
        {
            // Five stones hang on at one side of the gap and two at the other. They
            // follow the same curve as every other arch, eight stones to a side.
            const bool West=K<5,Short=K%2>0;
            const double U=(West?K:K-5)/8.;
            Voussoir(Ruin[West?2:3],Gap,West?-1.:1.,Curve,U,U+.125,Short?-51.:-52.4,Short?1.:2.4,Short?31.:35.,Short?Butter:Coping,Short?0:3);
        }
        Rubble(Ruin[4],FBay(V(410.,700.,WalkZ),-Quarter),-110.,110.,140.,9634,16.);
        Rubble(Ruin[4],FBay(V(610.,700.,WalkZ),-Quarter),-90.,90.,54.,9635,6.);
        Creeper(Ruin[1],FBay(V(-800.,750.,WalkZ),Quarter),0.,0.,54.,420.,34,9636);
        Creeper(Ruin[3],FBay(V(250.,750.,WalkZ),Quarter),0.,0.,46.,290.,26,9637);
        Creeper(Nave[2],FBay(V(150.,750.,0.),Quarter),0.,0.,44.,250.,18,9638);
        Paved(HighPatio,-1139.,-889.,449.,1051.,DeckZ+.7,3,7,Butter,Coping,Amber);
        Trim(HighPatio,V(-861.,420.,Below-1.),V(-852.,1080.,DeckZ-1.),Amber);
        for(double Y:{419.,1081.})Trim(HighPatio,V(-1140.,Y-4.,Below-1.),V(-860.,Y+4.,DeckZ-1.),Amber);
        Lantern(HighPatio,V(-1000.,900.,Below),36.,14.);
        Lantern(HighPatio,V(-1000.,560.,Below),40.,16.);
        for(int K:{0,1})
        {
            const FBay Foot(V(-882.5,K?1057.5:442.5,0.),0.);
            Dress(Legs[K],Foot,V(-29.,-29.,K?WalkZ:Bed),V(29.,29.,K?WalkZ+22.:34.),Plinth);
            Dress(Legs[K],Foot,V(-30.,-30.,Below-26.),V(30.,30.,Below+1.),Coping);
        }
        const FBay Shrine(V(-140.,470.,0.),-Quarter);
        Courses(Landing,Shrine,-130.,130.,true,352.);
        Ashlar(Landing,Shrine,-128.,128.,60.,300.,9,9641,{0.},50.);
        Lancet(Landing,Shrine,96.,34.,104.,Ember);
        Trim(Landing,V(-270.,470.,WalkZ+.2),V(-10.,700.,WalkZ+.9),Butter);
        Dress(Prop,FBay(V(-567.,495.,0.),0.),V(-28.,-28.,Bed),V(28.,28.,34.),Plinth);
        Dress(Prop,FBay(V(-567.,495.,0.),0.),V(-27.,-27.,452.),V(27.,27.,470.),Coping);
        // A sloping cap closes the wedge between the pier and the flight.
        Dress(Prop,FBay(V(-579.5,495.,520.7),0.),V(-30.,-26.,-6.),V(30.,26.,6.),Coping,FQuat(V::RightVector,atan(Slope)));
        Newel(Second,V(-284.,477.,WalkZ+8.),90.);
    }

    // ---- Threshing deck ---------------------------------------------------
    int DeckPost[3]={},DeckWall[5]={};
    int Shed=INDEX_NONE;

    // A broad working floor in the sun, over a vaulted store. The grand stair, the
    // barley ramp and the bastion all lead up to it.
    void ThreshingDeck()
    {
        const double Joints[]={-1140.,-580.,-20.,540.,1110.};
        const double Cuts[]={-1140.,-820.,-305.,120.,540.,1110.};
        for(int K=0;K<5;++K)DeckWall[K]=Wall(V(Cuts[K],1430.,Bed),V(K==1?-495.:Cuts[K+1],1480.,Under),Honey);
        // One arch of the store looks out on the fields.
        Mass(DeckWall[1],V(-495.,1430.,Head),V(-305.,1480.,Under),Honey);
        const int Flank=Wall(V(-1140.,1080.,Bed),V(-1100.,1430.,Under),Honey);
        for(int K:{0,4})
        {
            const double X=K?905.:-820.;
            Mass(DeckWall[K],V(X-26.,1480.,Bed),V(X+26.,1516.,238.),Butter);
            Trim(DeckWall[K],V(X-32.,1480.,Bed),V(X+32.,1523.,40.),Plinth);
            if(Ornate)Kit.Box(DeckWall[K],V(X,1497.,249.),V(30.,26.,5.),Coping,FQuat(V::ForwardVector,-.62));
        }
        for(int K=0;K<3;++K)
        {
            // Each column stands under a joint and carries both slabs.
            const double X=Joints[K+1];
            const V Foot(X,1120.,0.);
            DeckPost[K]=Wall(Foot+V(-30.,-30.,Bed),Foot+V(30.,30.,Under),Butter);
            Trim(DeckPost[K],Foot+V(-39.,-39.,Bed),Foot+V(39.,39.,30.),Plinth);
            Trim(DeckPost[K],Foot+V(-35.,-35.,30.),Foot+V(35.,35.,38.),Amber);
            Trim(DeckPost[K],Foot+V(-36.,-36.,214.),Foot+V(36.,36.,232.),Coping);
            Trim(DeckPost[K],V(X-13.,752.,Under-24.),V(X+13.,1428.,Under+1.),Butter);
            for(int J=0;J<4;++J)
            {
                const V D=Compass(J*Quarter);
                Beam(DeckPost[K],Foot+D*28.+Lift(232.),Foot+D*118.+Lift(326.),22.,20.,Butter);
            }
        }
        for(int K=0;K<4;++K)Deck[K]=Boards(V(Joints[K],750.,Under),V(Joints[K+1],1480.,WalkZ),Coping,{});
        Rest(Deck[0],{Nave[0],Nave[1],Flank,DeckWall[0],DeckWall[1],DeckPost[0]});
        Rest(Deck[1],{Nave[1],Nave[2],DeckWall[1],DeckWall[2],DeckPost[0],DeckPost[1]});
        Rest(Deck[2],{Nave[2],Nave[3],DeckWall[2],DeckWall[3],DeckPost[1],DeckPost[2]});
        Rest(Deck[3],{Nave[3],Nave[4],DeckWall[4],DeckPost[2]});

        // Parapets to the fields, with a way through for the ramp.
        const double Crests[4][2]={{-1140.,-580.},{-580.,-150.},{50.,540.},{540.,1110.}};
        int Crest[4]={};
        for(int K=0;K<4;++K)
        {
            const double Half=(Crests[K][1]-Crests[K][0])*.5;
            Crest[K]=Kit.Panel(Part::Masonry);
            Battlement(Crest[K],FBay(V((Crests[K][0]+Crests[K][1])*.5,1466.,WalkZ),Quarter),Half,K%3?1:2,K%3?Half*.9:Half*.5);
            Kit.RestOn(Crest[K],Deck[K]);
        }
        // The west edge stops short. There is a rick below for anyone in a hurry.
        Breastwork(Crest[0],FBay(V(-1128.,1184.,WalkZ),Pi),-104.,104.,92.);
        const int East=Kit.Panel(Part::Masonry);
        Battlement(East,FBay(V(1096.,1002.5,WalkZ),0.),252.5,2,126.);
        Kit.RestOn(East,Deck[3]);

        // An open shed keeps the rain off the last of the grain.
        Shed=Kit.Panel(Part::Timber);
        for(double X:{660.,1040.})for(double Y:{1080.,1428.})
        {
            Mass(Shed,V(X-13.,Y-13.,WalkZ),V(X+13.,Y+13.,630.),Oak);
            Trim(Shed,V(X-19.,Y-19.,WalkZ),V(X+19.,Y+19.,WalkZ+18.),Tar);
            const double In=X<850.?1.:-1.,Across=Y<1254.?1.:-1.;
            Beam(Shed,V(X+In*8.,Y,544.),V(X+In*84.,Y,616.),11.,11.,Ash);
            Beam(Shed,V(X,Y+Across*8.,554.),V(X,Y+Across*84.,630.),11.,11.,Ash);
        }
        Kit.RestOn(Shed,Deck[3]);
        for(int J:{0,1})
        {
            const int Id=Kit.Panel(Part::Roof);
            Pitch(Id,V(850.,1254.+Way(J)*204.,620.),V(850.,1254.,620.+204.*Steep),V(1.,0.,0.),225.,9700+J,J==1);
            Kit.RestOn(Id,Shed);
            if(J)for(double S:{-1.,1.})Ear(Id,V(850.+S*222.,1254.,852.),V(S*.25,0.,1.),80.,Straw);
        }

        // Carts bring the barley up a long solid ramp from the fields.
        constexpr double Slope=WalkZ/630.;
        const int Ramp=Flight(V(690.,1590.,0.),Pi,630.,WalkZ,220.,9710);
        Fence(Ramp,V(670.,1692.,20.*Slope),V(62.,1692.,628.*Slope),V(0.,1.,0.),86.,Honey,Coping);
        Newel(Ramp,V(668.,1692.,12.),88.);
        const int Stage=Wall(V(-160.,1480.,Bed),V(60.,1700.,WalkZ),Honey);
        Breastwork(Stage,FBay(V(-148.,1590.,WalkZ),Pi),-110.,110.,92.);
        Breastwork(Stage,FBay(V(-38.,1688.,WalkZ),Quarter),-98.,98.,92.);
        if(!Ornate)return;

        for(double Y:{1080.,1428.})Beam(Shed,V(632.,Y,621.),V(1068.,Y,621.),16.,18.,Tar);
        for(double X:{660.,1040.})
        {
            Beam(Shed,V(X,1074.,636.),V(X,1434.,636.),15.,18.,Oak);
            Beam(Shed,V(X,1254.,644.),V(X,1254.,808.),13.,13.,Oak);
            for(double S:{-1.,1.})Beam(Shed,V(X,1254.+S*8.,668.),V(X,1254.+S*82.,714.),10.,10.,Ash);
        }
        Lantern(Shed,V(850.,1428.,612.),30.,13.);
        Lantern(Shed,V(850.,1080.,612.),30.,13.);

        const FBay Field(V(0.,1480.,0.),Quarter),Vault(V(0.,1430.,0.),-Quarter);
        const FBay West(V(-1140.,1255.,0.),Pi),Room(V(-1100.,1255.,0.),0.);
        for(int K=0;K<4;++K)
        {
            const double X0=Joints[K],X1=Joints[K+1];
            Paved(Deck[K],X0+1.,X1-1.,752.,1451.,WalkZ+.7,5,6,K%2?Coping:Butter,K%2?Butter:Coping,Amber);
            Trim(Deck[K],V(X0,1479.,Under-3.),V(X1,1487.,WalkZ-1.),Amber);
            Lantern(Deck[K],V((X0+X1)*.5,K%2?900.:1290.,Under),34.,14.);
        }
        // The threshing floor. Worn boards, a low kerb and a good deal of straw. The boards are
        // cut to the round of the kerb, and the flails have bleached the middle of them.
        const V Hub(-300.,1110.,WalkZ);
        const FBay Planks(Hub,.35);
        Kit.Art(Deck[1]).Hoop(Kit.At(Hub),226.,3.4,Oak,48,6);
        for(int K=-5;K<=5;++K)
        {
            const Paint& Board=K%3==0?Ash:K%2?Straw:Oak;
            auto On=[&](int Edge,double Along,double Z)
            {
                const double X=K*40.+19.2*Edge;
                return Planks.At(V(X,Along*FMath::Sqrt(222.4*222.4-X*X),Z));
            };
            Weave(Kit.Art(Deck[1]),2,2,[&](int J,int I){return On(J-1,I-1.,2.2);},
                [&](int J,int I){return Lit(Board,1.08-.3*(On(J-1,I-1.,0.)-Hub).SizeSquared2D()/(222.4*222.4));},Lift(1.));
            for(const int Edge:{-1,1})Leaf(Deck[1],On(Edge,-Edge,.4),On(Edge,Edge,.4),On(Edge,Edge,2.2),On(Edge,-Edge,2.2),Lit(Board,.7));
        }
        FRandomStream Chaff(9720);
        for(int K=0;K<44;++K)
        {
            const double A=Chaff.FRand()*2.*Pi,Reach=FMath::Sqrt(Chaff.FRand())*205.;
            Kit.Box(Deck[1],Hub+Compass(A)*Reach+Lift(3.1),V(Chaff.FRandRange(9.f,21.f),1.6,.7),K%3?Golden:Stubble,FQuat(V::UpVector,3.*A));
        }

        Portal(DeckWall[1],DeckWall[2],DeckWall[1],Field.Shift(400.),95.);
        Portal(DeckWall[1],DeckWall[1],DeckWall[2],Vault.Shift(-400.),95.);
        for(double S:{-1.,1.})
        {
            const int Id=DeckWall[S>0.?1:2];
            Banner(Id,Field.Shift(400.+S*200.),306.,32.,190.,S>0.?Red:Yellow,S>0.?Yellow:Red);
            Sconce(Id,Field,400.+S*141.,286.,13.);
        }
        Courses(DeckWall[0],Field,820.,1140.);
        Courses(DeckWall[1],Field,495.,820.);
        Courses(DeckWall[2],Field,160.,305.);
        Courses(DeckWall[4],Field,-1110.,-690.);
        const double Inside[5][2]={{-1100.,-820.},{-820.,-495.},{-305.,120.},{120.,540.},{540.,1110.}};
        for(int K=0;K<5;++K)
        {
            Courses(DeckWall[K],Vault,Inside[K][0],Inside[K][1]);
            if(K==2 || K==3)Ashlar(DeckWall[K],Vault,Inside[K][0]+44.,Inside[K][1]-8.,60.,300.,7,9740+K);
        }
        const double Lights[]={-1040.,-930.,-690.,770.,1015.};
        for(int K=0;K<5;++K)
        {
            const int Id=DeckWall[K<2?0:K<3?1:4];
            Lancet(Id,Field.Shift(-Lights[K]),122.,26.,88.,Glow);
            Lancet(Id,Vault.Shift(Lights[K]),122.,26.,88.,Glow);
        }
        Ashlar(DeckWall[0],Field,856.,1080.,60.,300.,8,9745,{930.,1040.},43.);
        Ashlar(DeckWall[4],Field,-1104.,-696.,60.,300.,10,9746,{-770.,-905.,-1015.},43.);
        Quoins(DeckWall[0],V(-1140.,1480.,0.),-1.,1.,46.,312.);
        for(const FBay* Face:{&West,&Room})
        {
            Courses(Flank,*Face,-175.,175.);
            for(double Y:{-84.,84.})Lancet(Flank,Face->Shift(Y),122.,26.,88.,Glow);
        }

        const FBay Prow(V(-50.,1700.,0.),Quarter),Cheek(V(-160.,1590.,0.),Pi);
        Courses(Stage,Prow,-110.,110.,true,352.);
        Courses(Stage,Cheek,-110.,110.,true,352.);
        Quoins(Stage,V(-160.,1700.,0.),-1.,1.,46.,322.);
        Banner(Stage,Prow,318.,48.,206.,Yellow,Red);
        Lancet(Stage,Cheek,128.,14.,92.,Tar);
        Ashlar(Stage,Cheek,-108.,56.,60.,300.,6,9747,{0.},32.);
        Paved(Stage,-135.,59.,1481.,1675.,WalkZ+.7,2,2,Butter,Coping,Amber);
    }

    // ---- Grocers' bastion --------------------------------------------------
    static V BastionHeart(){return V(1450.,1400.,0.);}
    int BastionWall[6]={};
    int BastionFloor=INDEX_NONE;

    // A low drum under a market tent. It balances the tall one across the gate and
    // ties the front rampart to the threshing deck.
    void Bastion()
    {
        const V Heart=BastionHeart();
        constexpr double R=340.;
        // The deck meets it on the fifth side and the rampart on the seventh. The
        // only door lies between them, as wide as those of the drum.
        Tower(Heart,R,Bed,Under,92.,{0,0,1,2,3,4,5,5},{0,0,0,0,3,1,3,0},BastionWall,9730);
        BastionFloor=Round(Heart,R,WalkZ,BastionWall,Butter,Red);
        const int Crown[3]={Kit.Panel(Part::Masonry),Kit.Panel(Part::Masonry),Kit.Panel(Part::Masonry)};
        const int Side[]={0,0,1,1,-1,2,-1,0},Bearer[]={0,0,1,2,3,4,5,5};
        for(int K=0;K<8;++K)
        {
            if(Side[K]<0)continue;
            const V D=Compass(K*Eighth);
            Battlement(Crown[Side[K]],FBay(Heart+D*(R-14.)+Lift(WalkZ),K*Eighth),R*Splay,1,118.);
            Corbels(BastionWall[Bearer[K]],FBay(Heart+D*R,K*Eighth),R*Splay-16.,Under-24.,4,Coping);
        }
        // This piece closes the corner beside the deck's own parapet.
        Mass(Crown[1],V(1111.,1480.,WalkZ),V(1137.,1541.,WalkZ+138.),Honey);
        Trim(Crown[1],V(1106.,1480.,WalkZ+130.),V(1142.,1545.,WalkZ+140.),Coping);
        for(const int Id:Crown)Kit.RestOn(Id,BastionFloor);

        // The poles stand in four corners, out of both ways through.
        const int Poles=Kit.Panel(Part::Timber);
        for(int K=0;K<4;++K)
        {
            const FBay Post(Heart+Lift(WalkZ),(K+.75)*Quarter),Next(Heart+Lift(WalkZ),(K+1.75)*Quarter);
            Stone(Poles,Post,V(298.,-12.,0.),V(322.,12.,306.),Linen);
            for(double Z:{0.,96.,192.})Dress(Poles,Post,V(296.5,-13.5,Z),V(323.5,13.5,Z+48.),Red);
            Beam(Poles,Post.At(V(310.,0.,270.)),Next.At(V(310.,0.,270.)),11.,13.,Oak);
            Beam(Poles,Post.At(V(310.,0.,303.)),Post.At(V(14.,0.,452.)),9.,11.,Oak);
        }
        Kit.RestOn(Poles,BastionFloor);
        const V Rim=Heart+Lift(636.);
        const int Tent=Kit.Panel(Part::Roof,130);
        // The corners of this plate reach the rim of the cloth.
        Kit.Block(Tent,Rim+Lift(14.),V(272.,272.,12.));
        Kit.Block(Tent,Rim+Lift(62.),V(120.,120.,36.),FQuat(V::UpVector,Eighth));
        Kit.RestOn(Tent,Poles);
        if(!Ornate)return;

        constexpr double Wide=384.,Tall=200.;
        constexpr int Stripes=16;
        auto Dye=[](int Stripe)->const Paint&{return Stripe%2?Linen:Stripe%4?Yellow:Red;};
        // The canvas hangs from the peak in one soft curve and sags a little between its ribs.
        // Turn counts stripes, and T runs from the rim to the peak.
        auto On=[&](double Turn,double T)
        {
            const double Sag=9.*FMath::Square(sin(Pi*Turn))*sin(Pi*T);
            return Rim+Compass(2.*Pi*Turn/Stripes)*(Wide*(1.-T)*(1.-.16*T))+Lift(Tall*T-Sag);
        };
        auto& Mesh=Kit.Art(Tent);
        auto& Silk=Kit.Ribbon(Tent);
        // Three rows to a stripe. A rib is laid twice, once in either dye. The cloth ends just
        // inside the pole and not in a point.
        auto Gore=[](int J){return J/3+.5*(J%3);};
        auto Climb=[](int I){return FMath::Min(.25*I,.99);};
        const int First=Mesh.P.Num();
        Weave(Mesh,3*Stripes-1,4,[&](int J,int I){return On(Gore(J),Climb(I));},
            [&](int J,int I){return Lit(Dye(J/3),(J%3==1?.95:1.03)*(.86+.05*I));},Lift(1.));
        for(int J=0;J<3*Stripes;++J)for(int I=0;I<5;++I)
        {
            // Every corner is lit on the curve itself, so nothing breaks at a rib, at the peak or
            // where the last stripe meets the first.
            const double Turn=Gore(J),T=Climb(I);
            const V Abeam=Compass(2.*Pi*Turn/Stripes+Quarter),Rise=On(Turn,T+.01)-On(Turn,T-.01);
            Mesh.N[First+5*J+I]=Kit.Heading.RotateVector((Abeam^Rise).GetSafeNormal());
        }
        for(int K=0;K<Stripes;++K)
        {
            // A scalloped valance, sewn to the rim and loose along its hem.
            static constexpr double Scallop[][2]={{0.,21.},{.2,34.},{.5,42.},{.8,34.},{1.,21.}};
            const V Out=Compass(2.*Pi*(K+.5)/Stripes);
            Weave(Silk,1,4,[&](int J,int I)
                {
                    const double X=2.*Scallop[I][0];
                    const V Sewn=X<1.?FMath::Lerp(On(K,0.),On(K+.5,0.),X):FMath::Lerp(On(K+.5,0.),On(K+1.,0.),X-1.);
                    return Sewn-Lift(J*Scallop[I][1])+Out*(1.5*J);
                },
                [&](int J,int I){return J?Sway(Dye(K),.45+.45*Scallop[I][1]/42.):Sway(Lit(Dye(K),.78),.05);},Out);
            // One light runs on from each scallop to the next, all the way round the rim.
            for(int J=0;J<10;++J)
                Silk.N[Silk.N.Num()-10+J]=Kit.Heading.RotateVector(Compass(2.*Pi*(K+Scallop[J%5][0])/Stripes));
        }
        Mesh.Hoop(Kit.At(Rim),Wide,3.,Tar,2*Stripes,4,Kit.Turn());
        const V Peak=Rim+Lift(Tall);
        Kit.Rod(Tent,Peak-Lift(14.),Peak+Lift(158.),4.,Tar,6);
        Knob(Tent,Peak+Lift(164.),9.,Gilt);
        Thrown(Tent,Peak,{{-9.,19.,Lit(Gilt,.55)},{-3.,17.,Gilt},{2.,11.,Lit(Gilt,.6)},{7.,14.4,Gilt},{12.,12.4,Gleam(Gilt,.24)},{17.,6.4,Gilt},{21.,4.4,Lit(Gilt,.6)}},14);
        Pennant(Tent,Peak+Lift(132.),200.,25.,Yellow,Red);
        Lantern(Tent,Peak-Lift(10.),142.,16.);
        Lantern(BastionFloor,Heart+V(-70.,70.,Under),34.,15.);
        for(int K=0;K<3;++K)
        {
            // Two small banners on every side that faces the road.
            const FBay F(Heart+Compass(K*Eighth)*R,K*Eighth);
            for(int J:{0,1})Banner(BastionWall[K<2?0:1],F.Shift(Way(J)*90.),304.,26.,168.,(J+K)%2?Yellow:Red,(J+K)%2?Red:Yellow);
        }
        for(double S:{-1.,1.})Sconce(BastionWall[4],FBay(Heart+Compass(5.*Eighth)*R,5.*Eighth),S*130.,276.,10.);
        Creeper(BastionWall[2],FBay(Heart+Compass(3.*Eighth)*R,3.*Eighth),78.,0.,56.,280.,28,9750);
    }

    // ---- Furniture --------------------------------------------------------
    // One piece with one collider. The bay stands on the middle of its foot, and a
    // piece without a floor below it goes a little way into the ground.
    int Stock(const FBay& F,V Half,int Support=INDEX_NONE,int Strength=100)
    {
        const double Sink=Support==INDEX_NONE?8.:0.;
        const int Id=Kit.Panel(Part::Prop,Strength);
        Kit.Block(Id,F.At(Lift(Half.Z-Sink*.5)),Half+Lift(Sink*.5),F.Turn);
        if(Support!=INDEX_NONE)Kit.RestOn(Id,Support);
        return Id;
    }
    // A bell, mouth down. At full size it is 188 cm across, and round enough for whoever stands
    // under its lip.
    void Chime(int Id,V Mouth,double Size,const Paint& Body,const Paint& Band)
    {
        if(!Ornate)return;
        // One casting. It starts under the crown, runs down inside to the lip, and over that up
        // to the crown again. Above the lip run a reed, two raised bands and one more reed
        // under the shoulder. The head is flat, for a headstock to sit on, with a boss in its
        // middle. The waist is straight between the bands, where the barley stands.
        const double S=Size;
        const bool Great=S>.8;
        const Paint Shoulder=Gleam(Body,.16),Dull=Lit(Body,.84),Worn=Gleam(Band,.18),Hollow=Lit(Body,.24),Seam=Lit(Band,.7);
        Thrown(Id,Mouth,{{102.*S,0.,Hollow},{98.*S,36.*S,Hollow},{58.*S,51.*S,Hollow},{20.*S,72.*S,Lit(Body,.36)},{3.*S,87.*S,Lit(Body,.6)},
            {0.,92.*S,Dull},{2.*S,95.4*S,Worn},{8.*S,95.*S,Band},{13.*S,89.4*S,Seam},{14.*S,88.4*S,Body},
            {18.4*S,84.*S,Body},{19.*S,83.4*S,Dull},{19.7*S,84.7*S,Band},{20.7*S,84.1*S,Worn},{21.3*S,81.4*S,Dull},{22.*S,80.4*S,Body},{28.*S,75.4*S,Dull},
            {29.*S,76.8*S,Band},{33.*S,74.6*S,Worn},{34.*S,71.8*S,Dull},{40.*S,68.1*S,Body},{48.*S,65.8*S,Body},{58.*S,62.9*S,Body},{66.*S,60.7*S,Body},
            {69.*S,59.8*S,Dull},{70.*S,62.*S,Band},{74.*S,61.6*S,Worn},{75.*S,58.8*S,Dull},{84.*S,56.8*S,Body},{91.*S,55.3*S,Dull},{91.8*S,56.8*S,Band},
            {93.2*S,56.4*S,Worn},{94.*S,54.6*S,Dull},{96.*S,54.2*S,Body},{104.*S,50.8*S,Shoulder},{110.*S,47.*S,Shoulder},{114.*S,42.6*S,Shoulder},
            {116.4*S,37.2*S,Shoulder},{117.6*S,30.*S,Body},{118.*S,22.*S,Dull},{118.*S,14.*S,Dull},{119.6*S,13.2*S,Seam},{121.4*S,11.4*S,Worn},{122.*S,0.,Seam}},
            Great?64:40);
        auto& Mesh=Kit.Art(Id);
        // A string of beads lies between the lip and the reed.
        const int Beads=Great?36:24;
        for(int K=0;K<Beads;++K)Bulb(Id,Mouth+(Compass(K*2.*Pi/Beads)*86.5+Lift(16.))*S,V(1.7*S),Band,6);
        // Four canons stand on the head, two on either side of whatever carries the bell.
        for(int K=0;K<4;++K)
            Mesh.Hoop(Kit.At(Mouth+V(K&1?12.:-12.,K&2?17.5:-17.5,117.2)*S),8.*S,2.5*S,K%3?Body:Dull,10,6,Kit.Turn(FQuat(V::ForwardVector,Quarter)),0.,Pi);
        // Ears of barley stand round the waist, cast in one piece with it. Each has its straw,
        // six grains in two ranks and one more to crown it, and the last three are bearded.
        const int Ears=Great?8:6;
        const Paint Husk=Lit(Band,.66),Ripe=Gleam(Band,.14);
        for(int K=0;K<Ears;++K)
        {
            const double A=(K+.5)*2.*Pi/Ears;
            const V Out=Compass(A),Across=Compass(A+Quarter),Rise=(Lift(1.)-Out*.2857).GetSafeNormal();
            // A place on the casting: this high above the mouth, this far aside and this proud.
            auto On=[&](double Z,double Y,double Proud){return Mouth+(Out*(65.8-.2857*(Z-48.)+Proud)+Across*Y+Lift(Z))*S;};
            Awn(Mesh,On(43.,0.,.5),On(36.4,0.,.2),V::ZeroVector,1.3*S,Ripe,Husk);
            for(int J=0;J<7;++J)
            {
                const double Hand=J==6?0.:J%2?1.:-1.;
                const V Root=On(41.+2.6*J,1.1*Hand,.7),Tip=Root+(Rise*(J==6?1.:.84)+Across*(.54*Hand))*(7.6*S);
                Kernel(Mesh,Root,Tip,2.5*S,5,Husk,Ripe);
                if(J>3)Awn(Mesh,Tip-Rise*(1.2*S),Tip+(Rise+Across*(.5*Hand))*(5.2*S),V::ZeroVector,.7*S,Ripe,Husk);
            }
        }
    }
    // Rope wound on a drum. Every turn is a ridge, with shade between it and the next.
    void Coil(int Id,V From,V To,double R,int Turns,const Paint& Tone)
    {
        if(!Ornate)return;
        const V Run=To-From,Side=Athwart(Run),Over=(Run^Side).GetSafeNormal();
        const int Rows=2*Turns+2;
        Weave(Kit.Art(Id),Rows,12,[&](int J,int K)
            {
                const double A=-K*Pi/6.,T=FMath::Clamp((J-1.)/(Rows-2.),0.,1.),Girth=J==0 || J==Rows?0.:J%2?.9*R:1.04*R;
                return From+Run*T+(Side*cos(A)+Over*sin(A))*Girth;
            },
            [&](int J,int){return Lit(Tone,J%2?.64:1.);});
    }
    // A cord round a square post. It lies on the faces and turns softly at the corners.
    void Lashing(int Id,V Heart,double Half,double Gauge,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Weave(Mesh,16,6,[&](int J,int K)
            {
                const double A=J*Pi/8.,B=K*Pi/3.;
                const V Out=Compass(A);
                const double Reach=FMath::Min((Half+.8*Gauge)/Out.GetAbsMax(),1.41421356*Half+.6*Gauge);
                return Heart+Out*(Reach+Gauge*cos(B))+Lift(Gauge*sin(B));
            },
            [&](int,int){return Tone;});
        Weather(Mesh,First,.62,1.06);
    }
    // Books, jars and gaps, in no special order.
    void Shelves(int Id,const FBay& F,V Half,int Rows,int Seed)
    {
        if(!Ornate)return;
        const double Tall=2.*Half.Z,Pitch=(Tall-5.)/Rows;
        Dress(Id,F,V(-Half.X,-Half.Y,0.),V(4.-Half.X,Half.Y,Tall),Tar);
        for(double S:{-1.,1.})Dress(Id,F,V(-Half.X,S*Half.Y,0.),V(Half.X,S*(Half.Y-6.),Tall),Oak);
        const Paint* Spines[]={&Red,&Yellow,&Dove,&Linen,&Verdigris,&Stubble};
        FRandomStream Clerk(Seed);
        for(int J=0;J<=Rows;++J)
        {
            Dress(Id,F,V(-Half.X,-Half.Y,J*Pitch),V(Half.X,Half.Y,J*Pitch+5.),Oak);
            if(J==Rows)break;
            const double Foot=J*Pitch+5.,Room=Pitch-12.;
            double Y=9.-Half.Y;
            for(int K=0;K<40 && Y<Half.Y-22.;++K)
            {
                const int Kind=Clerk.RandRange(0,5);
                if(Kind==0){Y+=11.;continue;}
                if(Kind==1)
                {
                    // A stoneware jar with a copper lid, in one skin.
                    const V Jar=F.At(V(2.,Y+8.,Foot));
                    Thrown(Id,Jar,{{0.,6.2,Lit(Butter,.6)},{.06*Room,7.1,Lit(Butter,.9)},{.38*Room,7.6,Butter},{.5*Room,6.8,Butter},{.55*Room,5.,Lit(Butter,.65)},
                        {.56*Room,5.4,Copper},{.61*Room,5.2,Gleam(Copper,.2)},{.68*Room,3.,Copper},{.7*Room,0.,Copper}},8);
                    Y+=18.;
                    continue;
                }
                const double Wide=Clerk.FRandRange(5.f,9.f),High=Room*Clerk.FRandRange(.68f,1.f);
                Dress(Id,F,V(6.-Half.X,Y,Foot),V(Half.X-5.,Y+Wide-.8,Foot+High),*Spines[(Kind+J+K)%6]);
                Y+=Wide;
            }
        }
    }

    // Every room has a trade. The furniture keeps off the walks, and off the places
    // where a chest from the floor above comes down.
    void Rooms()
    {
        // The harvest supper in the hall.
        const FBay Feast(V(-1390.,-620.,0.),0.);
        const int Table=Stock(Feast,V(46.,132.,41.),INDEX_NONE,150);
        Kit.Block(Table,Feast.At(Lift(20.)),V(92.,118.,24.));
        Dress(Table,Feast,V(-46.,-132.,74.),V(46.,132.,82.),Oak);
        // The runner is one long cloth, and hangs over both ends.
        Draped(Table,Feast,0.,V(17.,134.,83.6),58.,2.1,Red);
        for(double S:{-1.,1.})
        {
            Dress(Table,Feast,V(-38.,S*92.-7.,0.),V(38.,S*92.+7.,74.),Tar);
            Dress(Table,Feast,V(S*64.,-118.,37.),V(S*92.,118.,44.),Oak);
            for(double Y:{-94.,94.})Dress(Table,Feast,V(S*67.,Y-6.,0.),V(S*89.,Y+6.,37.),Tar);
        }
        for(int K=0;K<6;++K)
        {
            const double S=Way(K%2),Y=84.*(K/2-1);
            const V Place=Feast.At(V(S*31.,Y,82.));
            Thrown(Table,Place,{{0.,6.6,Lit(Butter,.7)},{2.6,12.,Butter},{2.9,11.4,Gleam(Butter)},{1.7,8.,Linen},{1.7,0.,Linen}},12);
            Bulb(Table,Place+Lift(5.),V(8.5,6.,4.5),K%3?Straw:Stubble,8);
            Thrown(Table,Feast.At(V(S*27.,Y+21.,82.)),{{0.,4.6,Lit(Copper,.6)},{1.2,4.2,Copper},{8.,4.7,Copper},{11.,5.3,Gleam(Copper,.25)},{10.4,4.5,Copper},{7.,4.2,Lit(Amber,.6)},{7.,0.,Lit(Amber,.7)}},9);
        }
        Basket(Table,Feast.At(Lift(83.)),25.,15.,Red,Yellow,9);

        // A fire below the terrace, in front of the big chimney.
        const int Hearth=Wall(V(-1950.,150.,Bed),V(-1886.,330.,Under),Butter);
        const FBay Fire(V(-1886.,240.,0.),0.);
        // Soot on stone. With the finish of oak the mason would board it.
        Dress(Hearth,Fire,V(-3.,-54.,0.),V(1.5,54.,104.),Paint(Tar.Color,.92f));
        Arch(Hearth,Fire,54.,84.,104.,4);
        Jamb(Hearth,Fire,-54.,-1.,82.);
        Jamb(Hearth,Fire,54.,1.,82.);
        Dress(Hearth,Fire,V(-2.,-92.,148.),V(20.,92.,157.),Oak);
        for(double Y:{-72.,72.})Dress(Hearth,Fire,V(-2.,Y-7.,128.),V(14.,Y+7.,148.),Tar);
        Dress(Hearth,Fire,V(-2.,-92.,Under-16.),V(8.,92.,Under-1.),Coping);
        Pole(Hearth,Fire.At(V(10.,-36.,8.)),Fire.At(V(10.,34.,9.)),7.,Oak,7);
        Pole(Hearth,Fire.At(V(15.,-28.,19.)),Fire.At(V(8.,30.,21.)),6.,Smoke,7);
        for(int K=0;K<5;++K)
        {
            // Tongues of flame, the tallest in the middle. Each swells and leans into its point.
            const double X=4.+3.*(K%2),Y=15.*K-30.,Tall=34.+13.*(K%2)+(K==2?20.:0.);
            if(Ornate)Kernel(Kit.Art(Hearth),Fire.At(V(X,Y-2.,10.)),Fire.At(V(X+2.,Y+4.,12.+Tall)),8.6,6,Ember,Glow);
        }
        if(Ornate)Kit.Kindle(Hearth,Kit.At(Fire.At(V(34.,0.,62.))),22.);

        const int Ale=Stock(FBay(V(-1244.,190.,0.),0.),V(43.,132.,47.));
        for(int K=0;K<3;++K)Cask(Ale,V(-1244.,102.+88.*K,0.),41.,K==1?96.:90.,K==1?Ash:Oak);
        const int Meal=Stock(FBay(V(-1800.,-1158.,0.),0.),V(102.,44.,38.));
        for(int K=0;K<4;++K)Sack(Meal,V(50.*K-1875.,9.*(K%2)-1162.,0.),30.,72.,.8*K,K%2?Linen:Butter,K%2?Red:Yellow);

        // The granary has two bins of grain, a pair of scales and sacks to fill.
        auto Bin=[&](double Middle,int Floor)
        {
            const FBay F(V(-1856.,Middle,WalkZ),0.);
            const int Id=Stock(F,V(92.,148.,46.),Floor,130);
            for(double S:{-1.,1.})
            {
                Dress(Id,F,V(S*92.,-148.,0.),V(S*85.,148.,90.),Ash);
                Dress(Id,F,V(-85.,S*148.,0.),V(85.,S*141.,90.),Ash);
                for(double T:{-1.,0.,1.})Dress(Id,F,V(S*95.,T*140.-7.,0.),V(S*90.,T*140.+7.,94.),Oak);
                Dress(Id,F,V(S*94.,-150.,84.),V(S*83.,150.,92.),Tar);
                Dress(Id,F,V(-83.,S*150.,84.),V(83.,S*139.,92.),Tar);
            }
            // The grain lies against all four boards.
            Heap(Id,F.Shift(0.,72.),V(85.6,141.6,24.),16,true,Golden);
        };
        Bin(-1050.,Granary[0]);
        Bin(-285.,Granary[2]);
        const FBay Scales(V(-1560.,-400.,WalkZ),.25);
        const int Weigh=Stock(Scales,V(26.,60.,62.),Granary[2]);
        Dress(Weigh,Scales,V(-22.,-26.,0.),V(22.,26.,8.),Tar);
        const Paint Dim=Lit(Gilt,.58),Glint=Gleam(Gilt,.26),Burnt=Lit(Copper,.58),Shine=Gleam(Copper,.2);
        Thrown(Weigh,Scales.Base,{{8.,9.4,Dim},{11.,9.8,Gilt},{14.,6.,Dim},{20.,4.4,Gilt},{60.,3.6,Gilt},{63.,5.4,Glint},{66.,3.6,Dim},{108.,3.,Gilt},{114.,4.8,Gilt},
            {120.,6.4,Glint},{125.,4.2,Gilt},{128.,2.,Dim},{132.,0.,Glint}},12);
        if(Ornate)
        {
            // The beam is thickest over its pivot and turns up at both ends.
            const FGirth Yoke[]={{Scales.At(V(0.,-53.,109.6)),.7,.8,Glint},{Scales.At(V(0.,-49.,106.2)),1.3,1.7,Gilt},{Scales.At(V(0.,0.,112.4)),2.3,3.8,Gilt},
                {Scales.At(V(0.,49.,117.8)),1.3,1.7,Gilt},{Scales.At(V(0.,53.,122.2)),.7,.8,Glint}};
            Grown(Kit.Art(Weigh),Yoke,Scales.Turn.GetAxisX(),6);
        }
        for(double S:{-1.,1.})
        {
            // The side with the sack in it hangs lower.
            const V Pan=Scales.At(V(0.,S*48.,S<0.?40.:52.)),Hook=Scales.At(V(0.,S*49.,S<0.?106.:118.));
            for(int K=0;K<3;++K)Pole(Weigh,Pan+Compass(K*Pi/1.5)*19.,Hook,.7,Iron,4);
            Thrown(Weigh,Pan,{{-4.4,0.,Burnt},{-3.8,9.,Burnt},{-.8,18.4,Copper},{1.4,21.4,Shine},{1.,20.4,Shine},{-1.8,14.,Copper},{-2.6,0.,Burnt}},16);
        }
        Sack(Weigh,Scales.At(V(0.,-48.,38.4)),15.,34.,.4,Linen,Red);
        for(int K=0;K<3;++K)
        {
            const double High=7.6+3.*K;
            Thrown(Weigh,Scales.At(V(7.*K-7.,48.,50.)),{{0.,4.2,Lit(Iron,.7)},{High,3.6,Iron},{High+.8,2.6,Gleam(Iron)},{High+1.2,1.2,Iron},{High+2.8,1.9,Iron},{High+4.,0.,Gleam(Iron)}},8);
        }
        const int Corn=Stock(FBay(V(-1248.,-1030.,WalkZ),0.),V(38.,94.,38.),Granary[0]);
        for(int K=0;K<3;++K)Sack(Corn,V(6.*(K%2)-1250.,62.*K-1092.,WalkZ),31.,72.,1.1*K,K==1?Butter:Linen,K==1?Yellow:Red);

        // The old bell cracked and never left the ground floor of its tower.
        const FBay Old(V(-1272.,562.,0.),.4);
        const int Relic=Stock(Old,V(58.,58.,50.),INDEX_NONE,200);
        for(double Y:{-34.,34.})Dress(Relic,Old,V(-60.,Y-7.,0.),V(60.,Y+7.,13.),Tar);
        Chime(Relic,Old.At(Lift(14.)),.66,Verdigris,Copper);
        const double Crack[4][3]={{2.3,2.,95.4},{2.42,24.,79.},{2.24,50.,65.3},{2.36,80.,57.8}};
        auto Split=[&](int J){return Old.At(Lift(14.+.66*Crack[J][1]))+Compass(Crack[J][0])*(.66*Crack[J][2]+.6);};
        for(int K=0;K<3;++K)Beam(Relic,Split(K),Split(K+1),2.6,2.6,Tar);
        // The ringers share their chamber with a grocer's counter.
        const FBay Till(V(-1674.,514.,WalkZ),Quarter);
        const int Counter=Stock(Till,V(32.,62.,46.),TowerFloor);
        Dress(Counter,Till,V(-30.,-60.,4.),V(28.,60.,86.),Red);
        Dress(Counter,Till,V(-32.,-64.,84.),V(34.,64.,92.),Oak);
        Dress(Counter,Till,V(-32.,-62.,0.),V(31.,62.,6.),Tar);
        for(int K=0;K<9;++K)
        {
            const double Y=40.*(K%3)-40.,Z=12.+25.*(K/3);
            Dress(Counter,Till,V(27.,Y-17.,Z),V(30.,Y+17.,Z+20.),K%2?Yellow:Linen);
            Bulb(Counter,Till.At(V(32.,Y,Z+10.)),V(2.6),Gilt,6);
        }
        for(int K=0;K<4;++K)
        {
            // Hand bells in four sizes.
            const V Hand=Till.At(V(4.,27.*K-42.,92.));
            const double Tall=10.+K,Lip=7.+.7*K;
            Thrown(Counter,Hand,{{0.,Lip-.4,Dim},{.8,Lip,Glint},{.3*Tall,.76*Lip,Gilt},{.78*Tall,.55*Lip,Gilt},{Tall-.4,.3*Lip,Dim},{Tall,1.5,Tar},{Tall+4.,2.2,Tar},
                {Tall+10.,2.5,Tar},{Tall+12.,1.8,Gilt},{Tall+13.,0.,Glint}},10);
        }

        // Malt and copper on the ground floor of the drum.
        const FBay Brew(V(1602.,-1488.,0.),0.);
        const int Still=Stock(Brew,V(80.,80.,98.),INDEX_NONE,180);
        const V Pot=Brew.At(V(-22.,-22.,0.)),Tub=Brew.At(V(46.,46.,0.));
        // A copper pot in a ring of brick, bound twice in brass. It is one skin up to the
        // collar, and a swan neck carries the steam over into the tub.
        Thrown(Still,Pot,{{0.,57.,Lit(Amber,.6)},{5.,57.2,Amber},{31.,54.6,Amber},{34.,51.4,Lit(Amber,1.06)},{34.4,46.6,Lit(Amber,.5)},{34.4,46.6,Burnt},{42.,52.,Copper},
            {50.,54.,Copper},{50.6,55.8,Gilt},{54.,55.8,Glint},{54.6,54.4,Copper},{70.,55.4,Shine},{85.6,53.4,Copper},{86.2,55.,Gilt},{89.6,54.6,Glint},{90.2,52.2,Copper},
            {104.,44.4,Shine},{114.,35.,Copper},{122.,24.,Copper},{129.,17.4,Burnt},{131.,19.4,Gilt},{134.,19.,Glint},{135.,15.6,Burnt},{152.,13.,Copper}},18);
        if(Ornate)
        {
            const V Over=(Tub-Pot).GetSafeNormal2D();
            static constexpr double Swan[][3]={{0.,150.,13.},{1.,167.,11.6},{9.,181.,10.4},{28.,188.,9.4},{54.,182.,8.6},{78.,166.,8.},{92.,147.,7.6},{96.2,125.,7.4},{96.2,84.,7.4}};
            TArray<FGirth,TInlineAllocator<16>> Pipe;
            for(const auto& At:Swan)Pipe.Add({Pot+Over*At[0]+Lift(At[1]),At[2],At[2],At[1]>180.?Shine:Copper});
            Grown(Kit.Art(Still),Pipe,V::UpVector^Over,10);
        }
        Cask(Still,Tub,32.,92.,Oak);
        const FBay Mouth(Pot+Compass(5.*Eighth)*54.,5.*Eighth);
        Dress(Still,Mouth,V(-6.,-15.,5.),V(4.,15.,28.),Iron);
        Dress(Still,Mouth,V(2.,-11.,8.),V(5.,11.,23.),Ember);
        if(Ornate)Kit.Kindle(Still,Kit.At(Mouth.At(V(26.,0.,22.))),16.);
        const int Malt=Stock(FBay(V(1450.,-1290.,0.),0.),V(76.,36.,38.));
        for(int K=0;K<3;++K)Sack(Malt,V(1402.+48.*K,5.*(K%2)-1292.,0.),29.,72.,.7*K,K==1?Linen:Butter,K==1?Yellow:Red);

        // The map room above, with all the downs on one round table.
        const V Chart(1580.,-1480.,WalkZ);
        const int Map=Stock(FBay(Chart,0.),V(45.,45.,41.),DrumFloor);
        Thrown(Map,Chart,{{0.,27.,Lit(Tar,.7)},{3.,28.,Tar},{7.,24.,Tar},{10.,12.,Lit(Tar,.8)},{14.,8.4,Oak},{38.,6.6,Oak},{43.,10.4,Ash},{48.,7.,Oak},{66.,8.,Oak},{75.5,20.,Lit(Oak,.7)}},12);
        // The top with a rounded edge, and the sheet that lies on it.
        Thrown(Map,Chart,{{75.,0.,Lit(Tar,.8)},{75.,49.,Tar},{76.4,52.,Oak},{80.4,52.6,Oak},{82.4,50.6,Ash},{82.4,45.6,Ash},{82.4,45.6,Lit(Linen,.7)},{82.6,41.,Linen},{82.6,0.,Linen}},24);
        const double Roads[][4]={{-40.,-8.,-4.,4.},{-4.,4.,22.,-30.},{-4.,4.,12.,38.},{-30.,26.,34.,14.}};
        for(int K=0;K<4;++K)
        {
            const double* Road=Roads[K];
            Beam(Map,Chart+V(Road[0],Road[1],83.),Chart+V(Road[2],Road[3],83.),K==3?3.4:1.4,.8,K==3?Dove:Red);
            Bulb(Map,Chart+V(Road[2],Road[3],85.),V(2.2),K%2?Yellow:Red,6);
        }
        Thrown(Map,Chart+V(-24.,-32.,0.),{{82.6,4.,Lit(Linen,.7)},{85.,3.3,Linen},{95.4,2.9,Linen},{96.6,1.9,Linen},{96.,0.,Lit(Linen,.8)}},8);
        Bulb(Map,Chart+V(-24.,-32.,101.),V(2.6,2.6,6.),Glow,6);
        const FBay Library(V(1450.,-2008.,WalkZ),Quarter);
        const int Ledgers=Stock(Library,V(20.,82.,94.),DrumFloor);
        Shelves(Ledgers,Library,V(20.,82.,94.),5,9760);
        // Apples for whoever keeps watch on the open deck.
        const FBay Lookout(V(1640.,-1760.,DeckZ),.3);
        const int Apples=Stock(Lookout,V(40.,40.,42.),DrumDeck);
        Crate(Apples,Lookout,V(38.,38.,28.),Ash,Oak);
        Basket(Apples,Lookout.At(Lift(57.)),30.,22.,Red,Golden,9);

        // The oast has its furnace below and full hop pockets above.
        const FBay Stove(V(-1545.,-1745.,0.),Eighth),Loft(V(-1545.,-1745.,WalkZ),Eighth);
        const int Kiln=Stock(Stove,V(62.,62.,68.),INDEX_NONE,180);
        Frustum(Kiln,Stove.Base,0.,16.,66.,66.,8,Eighth,Plinth);
        Frustum(Kiln,Stove.Base,16.,92.,61.,57.,8,Eighth,Lit(Amber,.85),Lit(Amber,1.04));
        Frustum(Kiln,Stove.Base,92.,100.,63.,63.,8,Eighth,Coping);
        Frustum(Kiln,Stove.Base,100.,150.,55.,17.,8,Eighth,Amber,Lit(Amber,.7));
        Pole(Kiln,Stove.At(Lift(146.)),Stove.At(Lift(Under-2.)),14.,Iron,10);
        Dress(Kiln,Stove,V(54.,-24.,18.),V(66.,24.,64.),Iron);
        Dress(Kiln,Stove,V(62.,-18.,24.),V(67.5,18.,56.),Ember);
        for(double Y:{-9.,0.,9.})Dress(Kiln,Stove,V(66.,Y-1.5,22.),V(69.,Y+1.5,60.),Iron);
        if(Ornate)Kit.Kindle(Kiln,Kit.At(Stove.At(V(90.,0.,44.))),20.);
        const int Hops=Stock(Loft,V(60.,60.,70.),OastFloor);
        const double Pockets[][2]={{-28.,-28.},{-28.,28.},{28.,0.}};
        for(int K=0;K<3;++K)
        {
            // A packed pocket bulges, and its mouth is rolled back over the hops.
            const V Foot=Loft.At(V(Pockets[K][0],Pockets[K][1],0.));
            const Paint& Hemp=K==1?Linen:Butter;
            Thrown(Hops,Foot,{{0.,24.,Lit(Hemp,.5)},{5.,29.6,Lit(Hemp,.76)},{36.,32.2,Hemp},{78.,31.6,Hemp},{108.,29.4,Lit(Hemp,.84)},{113.,31.4,Lit(Stubble,.8)},
                {117.5,34.,Stubble},{122.,33.4,Lit(Stubble,1.1)},{123.,29.6,Stubble},{118.,27.6,Lit(Stubble,.5)}},16);
            for(int J=0;J<6;++J)Bulb(Hops,Foot+Compass(J*Pi/3.)*15.+Lift(121.+3.*(J%2)),V(13.,13.,11.),J%2?Fennel:Ivy,8);
        }

        // Benches and shields in the lodges, a winch and sacks in the loft above.
        for(int K:{0,1})
        {
            const double S=Way(K);
            const FBay Seat(V(1525.,S*358.,0.),-S*Quarter),Rack(V(1525.,S*380.,0.),-S*Quarter);
            const int Bench=Stock(Seat,V(20.,78.,23.));
            Dress(Bench,Seat,V(-20.,-78.,39.),V(20.,78.,46.),Oak);
            for(double Y:{-60.,60.})Dress(Bench,Seat,V(-15.,Y-6.,0.),V(15.,Y+6.,39.),Tar);
            Dress(Bench,Seat,V(-17.,-72.,46.),V(17.,-8.,50.),K?Yellow:Red);
            for(int J=0;J<3;++J)
            {
                // A domed shield. The rim, the field, its pale ring and the boss are one skin.
                const V Boss(0.,54.*J-54.,178.+16.*(J%2));
                const Paint& Field=(J+K)%2?Yellow:Red;
                const Paint Shade=Lit(Field,.68);
                Thrown(GateFlank[K],Rack.At(Boss),{{0.,25.8,Lit(Tar,.7)},{3.8,26.,Tar},{5.4,24.6,Iron},{5.,22.8,Shade},{6.4,15.8,Field},{6.5,15.2,Linen},{7.2,9.6,Linen},{7.3,9.,Field},
                    {7.6,6.4,Shade},{9.2,5.6,Gilt},{12.,3.4,Gleam(Gilt,.26)},{13.,0.,Gleam(Gilt,.26)}},18,1.,Rack.Turn*Outward());
            }
        }
        const FBay Winch(V(1700.,226.,WalkZ),0.);
        const int Reel=Stock(Winch,V(42.,60.,44.),GateLoft[1]);
        for(double Y:{-46.,46.})
        {
            for(double X:{-34.,34.})Beam(Reel,Winch.At(V(X,Y,0.)),Winch.At(V(X*.15,Y,76.)),9.,9.,Oak);
            Dress(Reel,Winch,V(-40.,Y-6.,0.),V(40.,Y+6.,9.),Tar);
        }
        Pole(Reel,Winch.At(V(0.,-58.,62.)),Winch.At(V(0.,58.,62.)),6.,Tar,8);
        Pole(Reel,Winch.At(V(0.,-36.,62.)),Winch.At(V(0.,36.,62.)),17.,Ash,12);
        Coil(Reel,Winch.At(V(0.,-31.,62.)),Winch.At(V(0.,31.,62.)),19.6,7,Linen);
        for(int K=0;K<4;++K)
        {
            const V D(cos(K*Eighth),0.,sin(K*Eighth));
            Beam(Reel,Winch.At(V(0.,56.,62.)-D*24.),Winch.At(V(0.,56.,62.)+D*24.),4.,4.,Oak);
        }
        const int Spare=Stock(FBay(V(1350.,330.,WalkZ),0.),V(34.,56.,38.),GateLoft[1]);
        for(double Y:{-28.,28.})Sack(Spare,V(1350.,330.+Y,WalkZ),29.,72.,Y*.05,Y<0.?Butter:Linen,Red);
    }

    // The two stores on the ground, below the bastion and below the deck.
    void Stores()
    {
        for(int K:{0,1})
        {
            // One heap on either side of the way in.
            const FBay F(BastionHeart()+Compass((K?3.:7.)*Eighth)*200.,Eighth);
            const int Fruit=Stock(F,V(52.,52.,30.));
            const double Rings[][2]={{-26.,-25.},{-24.,27.},{27.,0.}};
            for(int J=0;J<3;++J)
                Basket(Fruit,F.At(V(Rings[J][0],Rings[J][1],0.)),25.,40.+5.*(J%2),(J+K)%2?Yellow:Red,(J+K)%2?Stubble:Golden,8);
        }
        const FBay Cradle(V(546.,804.,0.),0.);
        const int Vats=Stock(Cradle,V(128.,43.,43.),INDEX_NONE,130);
        for(double Y:{-24.,24.})Dress(Vats,Cradle,V(-128.,Y-6.,0.),V(128.,Y+6.,12.),Tar);
        for(int K=0;K<3;++K)
        {
            Cask(Vats,Cradle.At(V(86.*K-86.,-42.,44.)),40.,84.,K==1?Oak:Ash,FQuat(V::ForwardVector,-Quarter));
            // A turned tap is let into the head, with a flat key to open it.
            const V Tap=Cradle.At(V(86.*K-86.,37.4,20.)),Pour=Cradle.Turn.RotateVector(V(0.,.9923,-.124)),Key=Tap+Pour*11.8;
            Thrown(Vats,Tap,{{0.,4.6,Lit(Gilt,.6)},{1.4,4.4,Gilt},{2.4,2.4,Lit(Gilt,.7)},{9.,2.5,Gilt},{10.,3.4,Gleam(Gilt)},{13.6,3.3,Gilt},{16.8,2.4,Gleam(Gilt)},
                {16.8,0.,Lit(Tar,.5)}},8,1.,FQuat::FindBetweenNormals(V::UpVector,Pour));
            if(!Ornate)continue;
            const FGirth Handle[]={{Key+Lift(2.4),1.4,1.4,Lit(Gilt,.7)},{Key+Lift(5.4),1.2,1.2,Gilt},{Key+Lift(7.),3.2,.9,Gilt},{Key+Lift(9.4),2.8,.8,Gleam(Gilt)},
                {Key+Lift(10.),0.,0.,Gleam(Gilt)}};
            Grown(Kit.Art(Vats),Handle,Cradle.Turn.GetAxisX(),4);
        }
        const FBay Shelf(V(200.,1380.,0.),0.);
        const int Goods=Stock(Shelf,V(172.,43.,46.),INDEX_NONE,130);
        Cask(Goods,Shelf.At(V(-130.,0.,0.)),40.,92.,Oak);
        Cask(Goods,Shelf.At(V(-44.,2.,0.)),39.,86.,Ash);
        const FBay Pallet(Shelf.At(V(50.,0.,0.)),.06);
        Crate(Goods,Pallet,V(42.,38.,30.),Ash,Oak);
        Crate(Goods,FBay(Pallet.At(Lift(62.)),.3),V(24.,22.,14.),Yellow,Tar);
        Basket(Goods,Shelf.At(V(134.,0.,0.)),34.,58.,Golden,Red,9);
        const FBay Stack(V(-1034.,1366.,0.),.18);
        const int Boxes=Stock(Stack,V(54.,48.,57.),INDEX_NONE,130);
        Crate(Boxes,Stack,V(52.,46.,34.),Ash,Oak);
        Crate(Boxes,FBay(Stack.At(V(-6.,4.,70.)),-.12),V(34.,32.,21.),Red,Tar);
    }

    // ---- Courtyard and working floor --------------------------------------
    // A sheaf pressed square. Its faces stay flat, for the mason to comb and for feet to
    // stand on, but they are lit as if they swelled toward their middles.
    void Pad(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        const V Mid=(Lo+Hi)*.5,Half=(Hi-Lo)*.5;
        const Paint Low=Lit(Tone,.82),High=Lit(Tone,1.05);
        for(int K=0;K<5;++K)
        {
            // Four sides and the top.
            const V Out=K<4?Compass(K*Quarter):V(0.,0.,1.),Side=K<4?Compass(K*Quarter+Quarter):V(1.,0.,0.),Rise=Out^Side;
            auto Corner=[&](double A,double B)
            {
                const V Way=Out+Side*A+Rise*B;
                return FSpot{F.At(Mid+Way*Half),F.Turn.RotateVector((Out+(Side*A+Rise*B)*.2).GetSafeNormal()),B<0. && K<4?Low:High};
            };
            Cell(Id,Corner(-1.,-1.),Corner(1.,-1.),Corner(1.,1.),Corner(-1.,1.));
        }
    }
    // A squash with eight ribs, dipped where its stalk grows.
    void Squash(int Id,V Heart,double R,const Paint& Tone,double Turn)
    {
        if(!Ornate)return;
        static constexpr double Rind[][2]={{-.66,0.},{-.62,.5},{-.3,.93},{.08,1.03},{.46,.8},{.66,.42},{.6,.16},{.56,0.}};
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Weave(Mesh,7,16,[&](int J,int K)
            {
                const double A=-K*Eighth*.5,Rib=R*Rind[J][1]*(K%2?.93:1.05);
                return Heart+V(cos(A)*Rib,sin(A)*Rib,R*Rind[J][0]);
            },
            [&](int,int K){return Lit(Tone,K%2?.8:1.04);});
        Weather(Mesh,First,.6,1.04);
        Awn(Mesh,Heart+Lift(.5*R),Heart+Lift(.6*R+10.)+Compass(Turn)*6.,V::ZeroVector,3.,Lit(Fennel,.7),Fennel);
    }
    // A spoked wheel with an iron tyre. The bay stands on its hub.
    void Cartwheel(int Id,const FBay& F,double R,const Paint& Spoke)
    {
        if(!Ornate)return;
        const FQuat Lie=F.Turn*Outward();
        const Paint Shade=Lit(Tar,.62);
        Thrown(Id,F.Base,{{-3.4,R-7.4,Shade},{-3.6,R-1.2,Tar},{-3.,R,Iron},{3.,R,Iron},{3.6,R-1.2,Tar},{3.4,R-7.4,Gleam(Tar,.12)},{-3.4,R-7.4,Shade}},24,1.,Lie);
        Thrown(Id,F.Base,{{-6.,0.,Shade},{-6.,5.,Tar},{-3.6,7.4,Tar},{3.6,7.4,Gleam(Tar,.12)},{8.,5.2,Tar},{9.,5.7,Iron},{11.,5.,Iron},{12.,0.,Gleam(Iron,.2)}},12,1.,Lie);
        auto& Mesh=Kit.Art(Id);
        for(int K=0;K<8;++K)
        {
            // Spokes are waisted, and square in section.
            const V D=F.Turn.RotateVector(V(0.,cos(K*Eighth),sin(K*Eighth)));
            const FGirth Stave[]={{F.Base+D*5.,2.,2.6,Lit(Spoke,.7)},{F.Base+D*(.55*R),1.4,1.9,Spoke},{F.Base+D*(R-6.),1.7,2.3,Lit(Spoke,.82)}};
            Grown(Mesh,Stave,F.Turn.GetAxisX(),4);
        }
    }
    // A strap or a cloth, drawn over something square and down on both sides. It lies flat and
    // goes round the two upper edges in one piece, and its selvedges tuck under by Tuck. The bay
    // stands in the middle of what it covers, and it runs along Y. Size holds half its width,
    // how far out it hangs and how high it lies. Hem is the height where it ends.
    void Draped(int Id,const FBay& F,double Aside,V Size,double Hem,double Tuck,const Paint& Tone)
    {
        if(!Ornate)return;
        // Up one side and over the edge: how far in, how far down, and the way it looks.
        static constexpr double Bend[][4]={{0.,0.,1.,0.},{0.,3.6,1.,0.},{1.05,1.05,1.,1.},{3.6,0.,0.,1.}};
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(int J=0;J<8;++J)for(int K=0;K<4;++K)
        {
            const auto& Row=Bend[J<4?J:7-J];
            const double S=J<4?-1.:1.,E=K<2?-1.:1.;
            const bool Sunk=K%3==0;
            const V Spot(Aside+E*(Size.X+(Sunk?FMath::Min(1.,.4*Tuck):0.)),S*(Size.Y-(Sunk?Tuck:Row[0])),J%7==0?Hem:Size.Z-(Sunk?Tuck:Row[1]));
            const V Look=V(0.,S*Row[2],Row[3]).GetSafeNormal()+V(E*(Sunk?3.:.3),0.,0.);
            Mesh.Vertex(Kit.At(F.At(Spot)),Kit.Heading.RotateVector(F.Turn.RotateVector(Look.GetSafeNormal())),Lit(Tone,Sunk?.5:1.));
            if(!J || !K)continue;
            const int Here=First+4*J+K;
            Stitch(Mesh,Here-5,Here-4,Here);
            Stitch(Mesh,Here-5,Here,Here-1);
        }
    }
    // Sheaves stacked square and strapped down. The top is flat enough to land on.
    int Rick(const FBay& F,double Half,double Tall,int Seed)
    {
        const int Id=Stock(F,V(Half,Half,Tall*.5),INDEX_NONE,140);
        if(!Ornate)return Id;
        FRandomStream Reeds(Seed);
        constexpr int Rows=4;
        for(int J=0;J<Rows;++J)for(int K=0;K<4;++K)
        {
            // The long sheaves change sides from one layer to the next.
            const double SX=Way(K&1),SY=Way(K>>1),Cut=Half*(J%2?.16:-.16),Out=Reeds.FRandRange(-2.f,5.f);
            const double X0=SX>0.?Cut+1.:-Half-Out,X1=SX>0.?Half+Out:Cut-1.;
            const double Y0=SY>0.?1.-Cut:-Half-Out,Y1=SY>0.?Half+Out:-Cut-1.;
            Pad(Id,F,V(X0,Y0,Tall*J/Rows+(J?.8:-8.)),V(X1,Y1,Tall*(J+1.)/Rows),Reed(J+K));
        }
        const FBay Across(F.Base,F.Turn*FQuat(V::UpVector,Quarter));
        for(double T:{-.5,.5})
        {
            // The straps bite so deep into the straw that no gap shows under them.
            Draped(Id,F,T*Half,V(3.4,Half+6.,Tall+1.4),-4.,10.,Red);
            Draped(Id,Across,T*Half,V(3.4,Half+7.,Tall+2.2),-4.,10.,Yellow);
        }
        for(int K=0;K<16;++K)
        {
            // Loose straw where the stack meets the ground.
            const FBay Edge(F.Base,F.Turn*FQuat(V::UpVector,K*Quarter));
            const double Y=Half*Reeds.FRandRange(-.92f,.92f),Wide=Reeds.FRandRange(9.f,19.f);
            Tongue(Id,Edge.At(V(Half+1.,Y,10.)),Edge.Turn.GetAxisY(),Edge.Turn.RotateVector(V(.735,0.,-.678)),Edge.Turn.RotateVector(V(.678,0.,.735)),
                Wide,18.,0.,K%3?Straw:Golden);
        }
        return Id;
    }
    // Low cover at different heights, with a clear lane between any two pieces.
    void Courtyard()
    {
        Rick(FBay(V(-480.,-640.,0.),.12),86.,118.,9770);

        // The well has a straw hat, like everything else here.
        const FBay Water(V(150.,230.,0.),0.);
        const int Well=Stock(Water,V(55.,55.,42.),INDEX_NONE,200);
        const int Hood=Kit.Panel(Part::Roof,90);
        Kit.Block(Hood,Water.At(Lift(253.)),V(60.,60.,15.));
        Kit.RestOn(Hood,Well);
        // The drum, its worn coping and the shaft are one skin, down to the water.
        Thrown(Well,Water.Base,{{-10.,61.,Lit(Honey,.6)},{10.,60.6,Lit(Honey,.9)},{74.,59.,Honey},{75.5,62.,Lit(Coping,.72)},{77.,67.2,Lit(Coping,.9)},{82.6,67.6,Coping},
            {86.,64.4,Coping},{86.,48.4,Coping},{83.4,45.4,Lit(Coping,.8)},{80.,44.8,Amber},{49.,44.8,Lit(Amber,.4)}},20);
        // Still water has a shine of its own. It lies in the well and in the trough.
        const Paint Pool(Shale.Color,.1f,.1f);
        Thrown(Well,Water.Base,{{50.,45.4,Lit(Pool,1.1)},{50.2,30.,Pool},{49.9,13.,Lit(Pool,.55)},{50.,0.,Lit(Pool,.42)}},20);
        for(int K=0;K<14;++K)
        {
            const double A=(K+.5)*Pi/7.,Z=K%2?22.:54.;
            Dress(Well,FBay(Water.Base+Compass(A)*59.,A),V(-4.,-12.,Z-10.),V(3.,12.,Z+10.),K%4<2?Butter:Amber);
        }
        for(double S:{-1.,1.})
        {
            Trim(Well,Water.At(V(-5.,S*53.-5.,62.)),Water.At(V(5.,S*53.+5.,250.)),Oak);
            Beam(Well,Water.At(V(0.,S*50.,204.)),Water.At(V(0.,S*16.,242.)),7.,7.,Tar);
        }
        Pole(Well,Water.At(V(0.,-60.,168.)),Water.At(V(0.,66.,168.)),4.,Tar,8);
        Coil(Well,Water.At(V(0.,-14.,168.)),Water.At(V(0.,14.,168.)),8.2,5,Linen);
        Pole(Well,Water.At(V(8.,0.,166.)),Water.At(V(0.,0.,130.)),1.2,Linen,5);
        if(Ornate)
        {
            // A cranked handle, and a bail over the bucket.
            const FGirth Crank[]={{Water.At(V(0.,63.,168.)),1.9,1.9,Iron},{Water.At(V(0.,67.6,167.4)),1.8,1.8,Iron},{Water.At(V(0.,69.4,162.)),1.6,1.6,Iron},
                {Water.At(V(0.,69.8,150.)),1.6,1.6,Iron},{Water.At(V(0.,72.4,146.2)),1.7,1.7,Iron},{Water.At(V(0.,82.,146.)),1.9,1.9,Oak},{Water.At(V(0.,82.6,146.)),0.,0.,Oak}};
            Grown(Kit.Art(Well),Crank,V(1.,0.,0.),5);
            Kit.Art(Well).Hoop(Kit.At(Water.At(Lift(118.))),12.8,.8,Iron,10,4,Kit.Turn(FQuat(V::ForwardVector,Quarter)),0.,Pi);
        }
        // The pail is coopered like the casks, from fourteen staves in one hoop.
        const V Pail=Water.At(Lift(97.));
        Cooper(Well,Pail,{{0.,10.9,Lit(Ash,.78)},{21.3,13.9,Lit(Ash,1.08)}},14);
        Thrown(Well,Pail,{{13.,12.5,Lit(Iron,.7)},{17.2,14.2,Iron},{18.4,13.2,Gleam(Iron,.07)}},14);
        Thrown(Well,Pail,{{21.3,13.9,Ash},{22.,13.4,Gleam(Ash,.12)},{21.7,12.7,Ash},{4.,10.,Lit(Tar,.7)},{4.,0.,Lit(Tar,.6)}},14);
        // Three tiers of straw, pale along the lip and dark where the next one laps them.
        static constexpr double Tiers[][4]={{238.,274.,88.,58.},{266.,304.,65.,35.},{296.,336.,42.,1.4}};
        for(int K=0;K<3;++K)
        {
            const double* Tier=Tiers[K];
            const Paint Tone=Reed(2-K);
            Hipped(Hood,Water.Base,Tier[0],Tier[1],Tier[2],Tier[3],Lit(Tone,1.05),Lit(Tone,.7),K==0);
            if(K==2)break;
            const double Run=Tier[2]-Tier[3],Rise=Tier[1]-Tier[0],Slant=FMath::Sqrt(Run*Run+Rise*Rise),Broad=.915*Tier[2]/(4-K);
            for(int J=0;J<4;++J)for(int I=0;I<4-K;++I)
            {
                // Loose tongues along every lip, as far as the hips.
                const V D=Compass(J*Quarter),Side=Compass(J*Quarter+Quarter),Fall=(D*Run-Lift(Rise))/Slant,Out=(D*Rise+Lift(Run))/Slant;
                Tongue(Hood,Water.At(D*Tier[2]+Side*(Broad*(2.*I-3.+K))+Lift(Tier[0]))-Fall*(9.+3.*((I+J)%2)),Side,Fall,Out,Broad-.8,20.,1.2,Reed(I+J+K));
            }
        }
        Ear(Hood,Water.At(Lift(328.)),V(0.,0.,1.),58.,Straw);

        // The old market cross wears a wheel of barley for the season.
        const FBay Cross(V(560.,110.,0.),0.);
        const int Pillar=Stock(Cross,V(57.,57.,21.),INDEX_NONE,240);
        Kit.Block(Pillar,Cross.At(Lift(94.)),V(42.,42.,52.));
        // The shaft stops a shot, and nobody can stand inside it on the sheaves.
        Kit.Block(Pillar,Cross.At(Lift(225.)),V(15.,15.,79.));
        Frustum(Pillar,Cross.Base,-8.,34.,62.,58.,8,0.,Honey);
        Frustum(Pillar,Cross.Base,34.,42.,63.,63.,8,0.,Coping);
        Frustum(Pillar,Cross.Base,42.,296.,17.,12.,8,0.,Butter);
        Frustum(Pillar,Cross.Base,288.,304.,20.,20.,8,0.,Coping);
        for(int K=0;K<3;++K)Frustum(Pillar,Cross.Base,176.+34.*K,186.+34.*K,17.,17.,8,0.,K%2?Yellow:Red);
        for(int K=0;K<4;++K)
        {
            const V D=Compass((K+.5)*Quarter);
            Bundle(Pillar,Cross.At(D*42.+Lift(41.)),Cross.At(D*17.+Lift(146.)),18.,K%2?Yellow:Red);
        }
        Wheel(Pillar,Cross,V(5.,0.,350.),45.,Gilt,Glow);
        Wheel(Pillar,FBay(Cross.Base,Pi),V(5.,0.,350.),45.,Gilt,Glow);
        Ear(Pillar,Cross.At(Lift(390.)),V(0.,0.,1.),70.,Straw);

        // A hay wagon, left just where it is most in the way of an archer.
        const FBay Cart(V(690.,-900.,0.),Pi+.14);
        const int Wagon=Stock(Cart,V(112.,52.,63.),INDEX_NONE,170);
        Dress(Wagon,Cart,V(-108.,-44.,44.),V(108.,44.,54.),Tar);
        for(double S:{-1.,1.})
        {
            Dress(Wagon,Cart,V(-110.,S*50.,54.),V(110.,S*44.,78.),Red);
            Dress(Wagon,Cart,V(-112.,S*52.,75.),V(112.,S*42.,82.),Yellow);
            Dress(Wagon,Cart,V(S*110.,-44.,54.),V(S*104.,44.,80.),Red);
            // A shaft starts out of sight in the frame. It is shaved thinner toward its end, and
            // rounded off there.
            const V Butt=Cart.At(V(108.,S*28.,49.)),Reach=Cart.At(V(206.,S*22.,7.))-Butt;
            const FQuat Rake=FQuat::FindBetweenNormals(V::UpVector,Reach.GetSafeNormal());
            const double Long=Reach.Size();
            Course(Wagon,Butt,-4.,Long-2.,4.6,3.4,Oak,Gleam(Oak,.1),8,Rake);
            Thrown(Wagon,Butt,{{Long-2.,3.4,Gleam(Oak,.1)},{Long-.5,2.7,Gleam(Oak)},{Long,0.,Gleam(Oak)}},8,1.,Rake);
            for(double X:{-66.,68.})
            {
                const double R=X<0.?40.:34.;
                Cartwheel(Wagon,FBay(Cart.At(V(X,S*55.,R)),Cart.Turn*FQuat(V::UpVector,S*Quarter)),R,Yellow);
            }
        }
        for(int K=0;K<7;++K)
        {
            // Four sheaves below and three above, heads and tails in turn.
            const double Y=K<4?22.*K-33.:22.*K-110.,Z=K<4?71.:99.,S=Way(K%2);
            Bundle(Wagon,Cart.At(V(S*92.,Y,Z)),Cart.At(V(S*-44.,Y,Z+2.)),18.,K%2?Red:Yellow);
        }

        // The grocers' own stall faces the road from the gate to the hall.
        const FBay Stall(V(-330.,220.,0.),-Quarter);
        const int Trade=Stock(Stall,V(32.,106.,46.),INDEX_NONE,130);
        const int Awning=Kit.Panel(Part::Roof,90);
        const FQuat Lean(V::RightVector,.2);
        Kit.Block(Awning,Stall.At(V(6.,0.,242.)),V(70.,120.,4.),Stall.Turn*Lean);
        Kit.RestOn(Awning,Trade);
        Dress(Trade,Stall,V(-28.,-102.,0.),V(26.,102.,84.),Ash);
        Dress(Trade,Stall,V(-32.,-108.,84.),V(36.,108.,92.),Oak);
        for(int K=0;K<6;++K)Dress(Trade,Stall,V(25.,34.*K-101.,7.),V(29.,34.*K-69.,80.),K%2?Red:K%4?Yellow:Linen);
        for(double Y:{-100.,100.})
        {
            Pole(Trade,Stall.At(V(31.,Y,0.)),Stall.At(V(31.,Y,236.)),4.,Oak,7);
            Pole(Trade,Stall.At(V(-28.,Y,0.)),Stall.At(V(-28.,Y,248.)),4.,Oak,7);
        }
        for(int K=0;K<4;++K)
            Basket(Trade,Stall.At(V(4.,49.*K-74.,92.)),21.,14.,K==0?Red:K==1?Golden:K==2?Fennel:Yellow,K%2?Red:Stubble,7);
        if(Ornate)
        {
            // The cloth bellies between its two rails. Each seam is laid twice, once in either
            // dye, and the scalloped edge moves in the wind.
            auto Dye=[](int Stripe)->const Paint&{return Stripe%2?Linen:Stripe%4?Yellow:Red;};
            auto Cloth=[&](double T,double Y)
            {
                return Stall.At(V(6.,0.,242.)+Lean.RotateVector(V(146.*T-72.,Y,5.-6.*sin(Pi*T))));
            };
            Weave(Kit.Art(Awning),15,5,[&](int J,int I){return Cloth(.2*I,30.*((J+1)/2)-120.);},
                [&](int J,int I){return Lit(Dye(J/2),.82+.04*I);},Lift(1.));
            for(int K=0;K<8;++K)
            {
                static constexpr double Scallop[][2]={{0.,13.},{.2,22.},{.5,27.},{.8,22.},{1.,13.}};
                Weave(Kit.Ribbon(Awning),1,4,[&](int J,int I){return Cloth(1.,30.*(K+Scallop[I][0])-120.)-Lift(J*Scallop[I][1]);},
                    [&](int J,int I){return J?Sway(Dye(K),.3+.25*Scallop[I][1]/27.):Sway(Lit(Dye(K),.8),.03);},Stall.Turn.GetAxisX());
            }
        }
        Wheel(Awning,FBay(Stall.At(V(81.,0.,222.)),Stall.Turn),V(0.,0.,0.),17.,Gilt,Glow);
        Lantern(Awning,Stall.At(V(0.,62.,238.)),25.,10.);

        // Casks by the hall, crates below the rampart and a trough for the horses.
        const int Keg=Stock(FBay(V(-1094.,-648.,0.),0.),V(42.,84.,46.));
        Cask(Keg,V(-1094.,-690.,0.),40.,92.,Oak);
        Cask(Keg,V(-1097.,-607.,0.),38.,84.,Ash);
        const FBay Pile(V(1236.,-560.,0.),.07);
        const int Boxes=Stock(Pile,V(44.,76.,47.),INDEX_NONE,130);
        Crate(Boxes,Pile.Shift(-37.),V(41.,36.,34.),Ash,Oak);
        Crate(Boxes,Pile.Shift(39.),V(38.,35.,26.),Oak,Tar);
        Crate(Boxes,FBay(Pile.At(V(2.,38.,54.)),.3),V(27.,25.,18.),Red,Tar);
        const FBay Trough(V(-1106.,-1080.,0.),0.);
        const int Basin=Stock(Trough,V(31.,84.,25.),INDEX_NONE,200);
        Dress(Basin,Trough,V(-29.,-82.,-6.),V(29.,82.,42.),Butter);
        Leaf(Basin,Trough.At(V(-22.5,-75.5,43.)),Trough.At(V(22.5,-75.5,43.)),Trough.At(V(22.5,75.5,43.)),Trough.At(V(-22.5,75.5,43.)),Lit(Pool,1.1));
        for(double S:{-1.,1.})
        {
            Dress(Basin,Trough,V(S*31.,-84.,36.),V(S*22.,84.,50.),Coping);
            Dress(Basin,Trough,V(-22.,S*84.,36.),V(22.,S*75.,50.),Coping);
        }
        // Squashes, in a stone bed across the view from the gate.
        const FBay Bedding(V(-130.,-420.,0.),.15);
        const int Border=Stock(Bedding,V(36.,106.,31.),INDEX_NONE,200);
        Dress(Border,Bedding,V(-35.,-105.,-6.),V(35.,105.,34.),Honey);
        Dress(Border,Bedding,V(-39.,-109.,32.),V(39.,109.,41.),Coping);
        // Dark earth, raked up a little toward the middle. It is rougher than oak, or the mason
        // would lay boards on it.
        Heap(Border,Bedding.Shift(0.,40.4),V(36.,107.,5.),8,true,Paint(Tar.Color,.96f));
        for(int K=0;K<9;++K)
        {
            const double R=13.+3.*(K%4),Y=22.*K-88.;
            Squash(Border,Bedding.At(V(K%2?13.:-12.,Y,42.+.6*R)),R,K%4==0?Red:K%4==2?Stubble:Yellow,2.2*K);
            if(!Ornate)continue;
            // Two broad leaves lie between it and the next one.
            const Paint& Leafage=K%2?Ivy:Fennel;
            for(const int J:{0,1})
                Leaflet(Kit.Art(Border),Bedding.At(V((K%2?-1.:1.)*(14.-9.*J),Y+9.*J,48.+2.5*J)),FQuat(V::UpVector,1.9*K+2.1*J)*FQuat(V::RightVector,.24-Quarter),
                    15.-4.*J,Blend(Leafage,Fennel,.6),Lit(Leafage,.78));
        }
    }
    // Sheaves waiting for the flail, a winnowing machine, and somewhere to jump.
    void DeckGoods()
    {
        const FBay Pile(V(-760.,1290.,WalkZ),0.);
        const int Sheaves=Stock(Pile,V(72.,54.,46.),Deck[0]);
        for(int K=0;K<5;++K)
        {
            const double X=K<3?47.*K-47.:47.*K-164.5,Z=K<3?23.:62.,S=Way(K%2);
            Bundle(Sheaves,Pile.At(V(X,S*52.,Z)),Pile.At(V(X,S*-40.,Z+1.)),23.,K%2?Yellow:Red);
        }
        const FBay Mill(V(350.,1330.,WalkZ),.1);
        const int Fan=Stock(Mill,V(58.,40.,62.),Deck[2],120);
        for(double X:{-48.,-6.})for(double Y:{-29.,29.})Dress(Fan,Mill,V(X-4.,Y-4.,0.),V(X+4.,Y+4.,104.),Tar);
        Dress(Fan,Mill,V(-52.,-27.,34.),V(4.,27.,98.),Red);
        Dress(Fan,Mill,V(-54.,-29.,60.),V(6.,29.,68.),Yellow);
        // Four boards make the hopper. It is open at the top, and heaped with grain.
        const FBay Hopper(Mill.At(V(-24.,0.,98.)),Mill.Turn);
        auto Board=[&](int K,double Half,double Z){return Hopper.At(Compass((K+.5)*Quarter)*(1.41421356*Half)+Lift(Z));};
        for(int K=0;K<4;++K)
        {
            // Its outside, its rim, and as much of its inside as the grain leaves bare.
            Leaf(Fan,Board(K,15.,0.),Board(K+1,15.,0.),Board(K+1,30.,25.),Board(K,30.,25.),Lit(Ash,.78),Lit(Ash,1.05));
            Leaf(Fan,Board(K,30.,25.),Board(K+1,30.,25.),Board(K+1,27.4,25.),Board(K,27.4,25.),Gleam(Ash));
            Leaf(Fan,Board(K+1,21.4,15.),Board(K,21.4,15.),Board(K,27.4,25.),Board(K+1,27.4,25.),Lit(Ash,.6),Lit(Ash,.9));
        }
        Heap(Fan,Hopper.Shift(0.,19.4),V(25.2,25.2,11.2),8,true,Golden);
        // The drum of the fan. From the dark eye in one cheek, over two rolled red rims and the
        // yellow back to the other eye, it is one skin.
        const FQuat Across=Mill.Turn*FQuat::FindBetweenNormals(V::UpVector,V::RightVector);
        const Paint Dark=Lit(Tar,.5),Dull=Lit(Yellow,.74),Lip=Gleam(Red,.12);
        Thrown(Fan,Mill.At(V(26.,0.,60.)),{{-20.,0.,Dark},{-20.,12.,Dark},{-28.4,13.2,Tar},{-29.6,15.8,Lip},{-28.,18.4,Red},{-28.,18.4,Dull},{-27.6,26.6,Yellow},{-27.6,26.6,Red},
            {-28.8,29.2,Lip},{-26.2,32.,Red},{-23.8,30.6,Red},{-23.8,30.6,Dull},{0.,31.2,Yellow},{23.8,30.6,Dull},{23.8,30.6,Red},{26.2,32.,Red},{28.8,29.2,Lip},
            {27.6,26.6,Red},{27.6,26.6,Yellow},{28.,18.4,Dull},{28.,18.4,Red},{29.6,15.8,Lip},{28.4,13.2,Tar},{20.,12.,Dark},{20.,0.,Dark}},18,.8,Across);
        Pole(Fan,Mill.At(V(26.,-32.,60.)),Mill.At(V(26.,35.,60.)),2.6,Iron,8);
        if(Ornate)
        {
            // The crank sweeps up to a turned handle.
            const FGirth Crank[]={{Mill.At(V(22.4,34.,59.2)),0.,0.,Iron},{Mill.At(V(24.,34.,59.4)),2.,2.9,Iron},{Mill.At(V(30.,34.,60.2)),1.9,2.5,Iron},
                {Mill.At(V(37.,34.,65.)),1.8,2.2,Iron},{Mill.At(V(42.4,34.,71.6)),1.8,2.1,Iron},{Mill.At(V(45.,34.,78.6)),1.7,1.9,Gleam(Iron)},{Mill.At(V(45.5,34.,80.4)),0.,0.,Gleam(Iron)}};
            Grown(Kit.Art(Fan),Crank,Mill.Turn.GetAxisY(),6);
        }
        Thrown(Fan,Mill.At(V(44.,35.,76.)),{{-2.,1.4,Iron},{.5,1.6,Lit(Oak,.7)},{1.,2.4,Oak},{7.,3.1,Oak},{12.,2.5,Oak},{13.4,1.4,Gleam(Oak)},{13.8,0.,Oak}},8,1.,Across);
        // What comes down the chute lies in a heap at its foot.
        Dress(Fan,Mill,V(-58.,-22.,14.),V(-20.,22.,19.),Ash,FQuat(V::RightVector,-.5));
        Heap(Fan,FBay(Mill.At(V(-52.,0.,0.)),Mill.Turn),V(25.,27.,11.),12,false,Golden);
        // The west edge of the deck has no parapet above this one.
        Rick(FBay(V(-1252.,1370.,0.),.06),92.,112.,9771);
    }

    // ---- Outworks ----------------------------------------------------------
    // Standing barley. Every stalk sways, and none of it stops anybody.
    void Crop(int Id,const FBay& F,double X0,double X1,double Y0,double Y1,int Count,int Seed)
    {
        if(!Ornate)return;
        FRandomStream Furrow(Seed);
        auto& Silk=Kit.Ribbon(Id);
        for(int K=0;K<Count;++K)
        {
            const double X=FMath::Lerp(X0,X1,double(Furrow.FRand())),Y=FMath::Lerp(Y0,Y1,(K+double(Furrow.FRand()))/Count);
            const double High=Furrow.FRandRange(70.f,102.f),A=Furrow.FRand()*Pi;
            const V Foot=F.At(V(X,Y,-3.)),Side=Compass(A),Nod=Compass(2.*A+1.);
            const V Neck=Foot+Lift(High)+Nod*9.,Tip=Neck+Lift(17.)+Nod*11.;
            const Paint& Reedy=K%4?Straw:Fennel;
            const Paint& Husk=K%3?Golden:Straw;
            // The straw bows under its ear, and so it takes more of the wind the higher it gets.
            Weave(Silk,2,1,[&](int J,int I)
                {
                    const double T=J*.5;
                    return Foot+Lift(High*T)+Nod*(9.*T*T)+Side*((1.8-.9*T)*(2*I-1));
                },
                [&](int J,int){return Sway(Lit(Reedy,.66+.17*J),.105*J*J);},Side^V::UpVector);
            if(K%2)
            {
                // Every other one still has a blade.
                const V Way=Compass(A+1.9),Edge=Compass(A+1.9+Quarter),Root=Foot+Lift(.42*High)+Nod*1.6;
                Weave(Silk,2,1,[&](int J,int I)
                    {
                        const double T=J*.5;
                        return Root+Way*(27.*T)+Lift(30.*T-26.*T*T)+Edge*((J==2?0.:1.5+.4*J)*(2*I-1));
                    },
                    [&](int J,int){return Sway(Lit(Blend(Fennel,Straw,.4*J),.74+.13*J),.07+.09*J);},Lift(1.));
            }
            // A plump ear, and three beards that fan out of its point.
            Kernel(Silk,Neck-Nod*.8-Lift(1.2),Tip,3.1,4,Sway(Lit(Husk,.7),.42),Sway(Husk,.55));
            for(int J=-1;J<2;++J)
            {
                const V Seat=Neck+(Tip-Neck)*.72+Side*(1.1*J);
                Flap(Silk,Seat-Side*.8,Seat+Side*.8,Tip+Lift(18.-3.*J*J)+Nod*(9.+2.*J)+Side*(7.5*J),Sway(Husk,.51),Sway(Stubble,.7));
            }
        }
    }
    // A stone as it came out of the field. Cell holds the corners of its place in the wall, round
    // from the lower left. The face stays flat, for the mason to grain it. The worn edge round it
    // is one soft skin that runs back into the joint. Mix gives every stone a shape of its own.
    void Fieldstone(int Id,const FBay& F,const FVector2D (&Cell)[4],double Proud,const Paint& Tone,int Mix)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const double Bleach=1.+.06*sin(3.3*Mix);
        auto Put=[&](V Spot,V Out,double Light)
        {
            Mesh.Vertex(Kit.At(F.At(Spot)),Kit.Heading.RotateVector(F.Turn.RotateVector(Out.GetSafeNormal())),Lit(Tone,Light*Bleach));
        };
        // First the four corners of the face. Then the same ones again, each with its own corner
        // at the bottom of the joint.
        for(const bool Worn:{false,true})for(int K=0;K<4;++K)
        {
            const double A=K==1 || K==2?1.:-1.,B=K>1?1.:-1.,One=.5+.5*sin(2.7*Mix+1.9*K),Two=.5+.5*sin(4.3*Mix+2.6*K);
            const V Edge(-.5,Cell[K].X-A*(.5+1.6*One),Cell[K].Y-B*(.5+1.2*Two)),Aside(0.,A,B);
            Put(V(Proud+.4*(One-Two),Edge.Y-A*(2.2+1.2*Two),Edge.Z-B*(2.+One)),V(1.,0.,0.)+Aside*.19,K>1?1.04:.93);
            if(Worn)Put(Edge,V(.36,0.,0.)+Aside*.7,K>1?.66:.48);
        }
        for(const int K:{1,2})Stitch(Mesh,First,First+K,First+K+1);
        for(int K=0;K<4;++K)
        {
            const int Here=First+4+2*K,Next=First+4+2*((K+1)%4);
            Stitch(Mesh,Here,Here+1,Next+1);
            Stitch(Mesh,Here,Next+1,Next);
        }
    }
    // A slab on edge along the top of a field wall. Rain has worn its back round, and that is
    // laid in pairs of corners for the mason. Its ends are cut flat, and show wherever the next
    // slab is lower.
    void Cope(int Id,const FBay& F,double Y0,double Y1,double Top,double Lean,const Paint& Tone)
    {
        if(!Ornate)return;
        // Across the wall: how far out each corner lies, how high, the way it looks and its light.
        const double Brow=Top-1.2-.35*(Top-82.);
        const double Back[][5]={{-16.4,71.5,-.97,.26,.7},{-14.,Brow,-.68,.73,1.},{0.,Top,0.,1.,1.06},{14.,Brow,.68,.73,1.},{16.4,71.5,.97,.26,.7}};
        const V Mid(0.,(Y0+Y1)*.5,(74.+Top)*.5);
        const FQuat Tilt=F.Turn*FQuat(V::ForwardVector,Lean);
        auto& Mesh=Kit.Art(Id);
        auto Put=[&](int K,double Y,V Out,double Light)
        {
            Mesh.Vertex(Kit.At(F.At(Mid)+Tilt.RotateVector(V(Back[K][0],Y-Mid.Y,Back[K][1]-Mid.Z))),
                Kit.Heading.RotateVector(Tilt.RotateVector(Out.GetSafeNormal())),Lit(Tone,Light));
        };
        const int First=Mesh.P.Num();
        for(int K=0;K<5;++K)
        {
            for(const double Y:{Y0,Y1})Put(K,Y,V(Back[K][2],0.,Back[K][3]),Back[K][4]);
            if(!K)continue;
            const int Here=First+2*K;
            Stitch(Mesh,Here-2,Here,Here+1);
            Stitch(Mesh,Here-2,Here+1,Here-1);
        }
        for(const double S:{-1.,1.})
        {
            const int Base=Mesh.P.Num();
            for(int K=0;K<5;++K)Put(K,S<0.?Y0:Y1,V(0.,S,0.),.84);
            for(int K=1;K<4;++K)Stitch(Mesh,Base,Base+K,Base+K+1);
        }
    }
    // A dry-stone field wall with a strip of barley on its far side.
    int Dyke(const FBay& F,double Half,int Seed)
    {
        const int Id=Kit.Panel(Part::Masonry,180);
        // Its heart is only seen down in the joints, and there it is dark.
        Stone(Id,F,V(-17.,-Half,-24.),V(17.,Half,80.),Lit(Amber,.6));
        if(!Ornate)return Id;
        FRandomStream Mason(Seed);
        // Nothing is level without mortar. The lowest stones begin in the ground, and the
        // highest reach the copes.
        auto Joint=[&](int J,double Y){return J<1?-5.:J>3?80.:20.*J+2.*sin(.034*Y+2.1*J+Seed);};
        // One stone of course J. Along is 1 on the long sides. At an end it counts the thickness
        // of the wall for its length, so that every course arrives where the next side takes it up.
        auto Lay=[&](const FBay& Skin,int J,double Y0,double Y1,double Along,double Proud,int Hue,int Mix)
        {
            const double Near=Y0*Along,Far=Y1*Along;
            const FVector2D Cell[4]={FVector2D(Y0,Joint(J,Near)),FVector2D(Y1,Joint(J,Far)),FVector2D(Y1,Joint(J+1,Far)),FVector2D(Y0,Joint(J+1,Near))};
            Fieldstone(Id,Skin,Cell,Proud,Hue%4==0?Butter:Hue%4==1?Plinth:Hue%4==2?Honey:Amber,Mix);
        };
        for(const FBay& Face:{F.Shift(0.),F.Back(0.)})
        {
            const FBay Skin(Face.At(V(17.,0.,0.)),Face.Turn);
            for(int J=0;J<4;++J)
            {
                double Y=Mason.FRandRange(0.f,20.f)-Half;
                for(int K=0;K<30 && Y<Half-24.;++K)
                {
                    // Every course runs from one end of the wall to the other.
                    const double Wide=FMath::Min(double(Mason.FRandRange(24.f,52.f)),Half-2.-Y),Proud=1.+3.5*Mason.FRand(),Next=Y+Wide;
                    Lay(Skin,J,K?Y:-Half,Next<Half-24.?Next:Half,1.,Proud,J+K,9*J+K);
                    Y=Next;
                }
            }
        }
        for(const double S:{-1.,1.})
        {
            // One long stone and two short ones take turns at both ends.
            const FBay End(F.At(V(0.,S*Half,0.)),F.Turn*FQuat(V::UpVector,S*Quarter));
            for(int J=0;J<4;++J)for(int K=0;K<=J%2;++K)
            {
                const double Cut=J==1?-2.:2.5;
                Lay(End,J,K?Cut:-17.,J%2 && !K?Cut:17.,-Half/17.,2.2+.8*sin(2.3*J+K+S),J+2*K+1,7*J+3*K+5);
            }
        }
        double Y=-Half;
        for(int K=0;K<60 && Y<Half-8.;++K)
        {
            // Copes stand on edge, all leaning the same way.
            const double Wide=FMath::Min(double(Mason.FRandRange(10.f,17.f)),Half-Y),Top=82.+7.*Mason.FRand();
            Cope(Id,F,Y+.6,Y+Wide-.6,Top,.12+.04*sin(1.9*K),K%3?Butter:Honey);
            Y+=Wide;
        }
        Crop(Id,F,38.,150.,8.-Half,Half-8.,FMath::RoundToInt32(Half*.24),Seed+1);
        return Id;
    }
    // A square flag in quarters, flying straight down the wind.
    void Flag(int Id,V Knot,double Long,double Tall,const Paint& A,const Paint& B)
    {
        if(!Ornate)return;
        const V Wind=Breeze(),Aside=Wind^V::UpVector;
        auto Spot=[&](double U,double W)
        {
            return Knot+Wind*(Long*U)+Aside*(.08*Long*U*sin(6.5*U+.6*W))-Lift(Tall*W+.12*Long*U*U);
        };
        // The near half and the far half, with a quarter of either dye above the other. The
        // seam between them is laid twice.
        static constexpr double Seams[]={0.,.5,.5,1.};
        for(const int Half:{0,1})
            Weave(Kit.Ribbon(Id),3,5,[&](int J,int I){return Spot(.5*Half+.1*I,Seams[J]);},
                [&](int J,int I)
                {
                    const double U=.5*Half+.1*I;
                    return Sway(Lit((J<2)==(Half==0)?A:B,.86+.16*U),1.5*U);
                },Aside);
    }
    // Cover on the way in. The road from the gate stays open to the edge.
    void Outworks()
    {
        const double Stands[4][3]={{2540.,-560.,1.},{-2290.,820.,1.08},{-860.,-2330.,1.04},{430.,2370.,1.}};
        for(int K=0;K<4;++K)
        {
            const FBay Foot(V(Stands[K][0],Stands[K][1],0.),.4+1.1*K);
            const int Id=Shock(Foot.Base,.4+1.1*K,Stands[K][2]);
            for(double S:{-1.,1.})Crop(Id,FBay(Foot.Base,S*Quarter),66.,112.,-70.,70.,9,9780+2*K+(S>0.?1:0));
        }
        Dyke(FBay(V(2400.,985.,0.),0.),250.,9790);
        Dyke(FBay(V(2372.,-1130.,0.),-.12),230.,9793);
        Dyke(FBay(V(-2390.,150.,0.),Pi),270.,9796);

        for(int K:{0,1})
        {
            // Two tall flags mark the road, with bunting back to the gable.
            const double S=Way(K);
            const V Foot(2140.,S*455.,0.);
            const int Mast=Stock(FBay(Foot,0.),V(25.,25.,24.),INDEX_NONE,150);
            Frustum(Mast,Foot,-8.,40.,29.,25.,8,0.,Honey);
            Frustum(Mast,Foot,40.,48.,30.,30.,8,0.,Coping);
            Pole(Mast,Foot+Lift(44.),Foot+Lift(560.),5.,Tar,8);
            const Paint& Dye=K?Yellow:Red;
            for(double Z:{120.,300.,480.})Thrown(Mast,Foot,{{Z-.6,4.4,Lit(Dye,.6)},{Z+1.4,6.6,Dye},{Z+14.6,6.6,Dye},{Z+16.6,4.4,Dye}},8);
            Knob(Mast,Foot+Lift(574.),11.,Gilt);
            Flag(Mast,Foot+Lift(548.),165.,108.,K?Yellow:Red,K?Red:Yellow);
            Bunting(GateSign,Mast,V(1842.,S*236.,846.),Foot+Lift(422.),44.,9);
        }

        // Nobody has told the crows that he is made of straw.
        const FBay Guard(V(2470.,560.,0.),.35);
        const int Crow=Stock(Guard,V(20.,24.,84.),INDEX_NONE,90);
        Pole(Crow,Guard.At(Lift(-6.)),Guard.At(Lift(150.)),4.5,Oak,8);
        Pole(Crow,Guard.At(V(0.,-66.,124.)),Guard.At(V(0.,66.,128.)),3.6,Oak,6);
        Scarecrow(Crow,Guard);
        Crop(Crow,Guard,-90.,-34.,-80.,80.,16,9799);
    }
    // A coat, a bib and a sack for a head, stuffed until they are round.
    void Scarecrow(int Id,const FBay& F)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        // Height, girth and light of the coat, from its ragged hem over the belt to the collar.
        static constexpr double Coat[][3]={{58.,24.4,.56},{64.,25.2,.82},{73.,23.4,1.},{83.6,20.6,.86},{84.,21.8,1.},{92.,20.6,1.},{92.4,19.4,.84},
            {108.,18.6,1.04},{121.,17.,1.06},{130.,12.,.94},{134.,6.8,.66}};
        Weave(Mesh,10,14,[&](int J,int K)
            {
                const double A=-K*Pi/7.,Hem=J?0.:3.*sin(5.*A);
                return F.At(V(.74*Coat[J][1]*cos(A),Coat[J][1]*sin(A),Coat[J][0]+Hem));
            },
            [&](int J,int){return Lit(J==4 || J==5?Tar:Red,Coat[J][2]);});
        for(const double S:{-1.,1.})
        {
            const FGirth Sleeve[]={{F.At(V(0.,S*7.,123.)),9.4,9.,Lit(Red,.9)},{F.At(V(0.,S*24.,122.)),8.6,8.2,Red},{F.At(V(0.,S*42.,123.4)),7.6,7.2,Lit(Red,.92)},
                {F.At(V(0.,S*53.,125.)),9.,8.4,Lit(Red,1.05)},{F.At(V(0.,S*54.4,125.2)),7.2,6.6,Lit(Red,.4)},{F.At(V(0.,S*54.6,125.2)),0.,0.,Lit(Red,.22)}};
            Grown(Mesh,Sleeve,F.Turn.GetAxisX(),8);
            // A trouser leg over a tuft of straw.
            Thrown(Id,F.At(V(0.,S*11.,0.)),{{4.,8.4,Lit(Golden,.62)},{13.6,5.6,Lit(Straw,.62)},{13.,9.2,Lit(Shale,.5)},{15.,10.2,Shale},{32.,9.,Lit(Shale,.92)},{50.,9.8,Shale},
                {63.,10.8,Lit(Shale,.8)}},10);
            for(int K=0;K<4;++K)
            {
                // Straw hangs out of both sleeves.
                const V Cuff=F.At(V(2.4*K-3.6,S*54.,121.6)),Broad=F.Turn.RotateVector(V(1.8,0.,0.));
                const Paint& Tone=K%2?Straw:Golden;
                Flap(Kit.Ribbon(Id),Cuff-Broad,Cuff+Broad,F.At(V(3.*K-5.,S*(58.+3.*K),97.+6.*(K%2))),Sway(Lit(Tone,.8),.1),Sway(Tone,.6));
            }
        }
        // The bib follows his belly. Its pocket is flat, or the mason would take him for a palm.
        Weave(Mesh,4,4,[&](int J,int I)
            {
                const double Z=55.+15.*J,R=27.6-.155*(Z-61.)+(J?0.:1.6),A=(.34*I-.68)*(1.-.07*J);
                return F.At(V(.74*R*cos(A)+.6,R*sin(A),Z));
            },
            [&](int J,int I){return Lit(Linen,(I%4?1.:.84)*(.82+.05*J));},F.Turn.GetAxisX());
        Leaf(Id,F.At(V(20.8,-7.,68.)),F.At(V(20.8,7.,68.)),F.At(V(19.6,7.,79.)),F.At(V(19.6,-7.,79.)),Lit(Linen,.8),Lit(Yellow,.95));

        // His head is a sack that is tied at the neck. A stitched smile follows it round.
        Thrown(Id,F.Base,{{131.,5.6,Stubble},{133.4,7.4,Stubble},{135.6,6.4,Lit(Linen,.6)},{138.,9.,Lit(Linen,.82)},{143.6,13.6,Linen},{150.,15.2,Linen},{157.,14.4,Lit(Linen,.86)},{162.6,13.,Lit(Linen,.5)}},14);
        for(double Y:{-5.,5.})Bulb(Id,F.At(V(14.6,Y,151.)),V(1.8),Tar,8);
        Kernel(Mesh,F.At(V(13.4,0.,148.)),F.At(V(22.,0.,146.6)),2.7,6,Lit(Yellow,.8),Blend(Yellow,Red,.45));
        Weave(Mesh,4,1,[&](int J,int I)
            {
                const double A=.24*J-.48,Z=140.2+3.4*FMath::Square(.5*J-1.)+1.2*I,Low=143.6-Z,R=14.05-FMath::Max(.82*Low,.25*Low);
                return F.At(V(R*cos(A),R*sin(A),Z));
            },
            [&](int,int){return Tar;},F.Turn.GetAxisX());
        // His hat is plaited straw, above and below, with a rolled edge and a red band.
        Course(Id,F.Base,157.,162.,31.,14.8,Straw,Lit(Golden,.9),18);
        Course(Id,F.Base,161.4,156.4,14.8,31.,Lit(Straw,.75),Straw,18);
        Thrown(Id,F.Base,{{156.,29.8,Lit(Stubble,.7)},{155.9,31.6,Stubble},{157.2,32.,Golden},{157.7,30.4,Straw}},18);
        Course(Id,F.Base,162.,177.6,14.8,9.6,Lit(Golden,.9),Golden,18);
        Thrown(Id,F.Base,{{177.2,9.8,Golden},{180.6,7.8,Golden},{182.2,0.,Lit(Golden,1.06)}},18);
        Thrown(Id,F.Base,{{162.,15.6,Lit(Red,.7)},{163.4,16.,Red},{167.2,14.6,Red},{168.,13.4,Lit(Red,.7)}},18);
    }

    // ---- Flags, flowers, rooms and routes ---------------------------------
    // Long lines of flags run down from the broken clerestory. All of them hang
    // well over head height, and each one falls with either of its ends.
    void Fair()
    {
        Bunting(Ruin[1],DrumHigh[3],V(-575.,699.,1024.),V(1136.,-1326.,674.),150.,34);
        Bunting(Ruin[1],GatePost[1],V(-575.,699.,1000.),V(1304.,412.,652.),110.,26);
        Bunting(Ruin[2],Arcade[2],V(-420.,699.,884.),V(35.,-1438.,318.),110.,28);
        Bunting(Ruin[2],Shed,V(-252.,751.,884.),V(654.,1254.,792.),56.,14);
    }
    // The region's own flowers along the foot of the walls. They have no collision,
    // and every door, stair and walk is left clear.
    void Planting()
    {
        if(!Ornate)return;
        static constexpr double Beds[][2]=
        {
            // Outside, from the gate round by the drum and the hall, and back.
            {1890.,340.},{1890.,-340.},{1655.,-505.},{1655.,-760.},{1655.,-1090.},{1935.,-1560.},{1880.,-1870.},{1590.,-2105.},
            {1350.,-2125.},{1050.,-1945.},{760.,-1935.},{540.,-1935.},{330.,-1935.},{90.,-1935.},{-90.,-1935.},{-470.,-1935.},
            {-690.,-1935.},{-1080.,-1945.},{-1560.,-1960.},{-1745.,-1790.},{-2060.,-1180.},{-2060.,-930.},{-2060.,-700.},{-2060.,-235.},
            {-2060.,-40.},{-2060.,110.},{-2060.,345.},{-1855.,560.},{-1855.,790.},{-1855.,1010.},{-1690.,1135.},{-1500.,1135.},
            {-1040.,1535.},{-930.,1535.},{-690.,1535.},{-215.,1530.},{-215.,1660.},{1010.,1535.},{1180.,1700.},{1420.,1795.},
            {1660.,1730.},{1810.,1560.},{1845.,1330.},{1655.,960.},{1655.,520.},
            // In the courtyard.
            {-205.,425.},{-75.,425.},{70.,428.},{290.,428.},{-1100.,-20.},{-1100.,330.},{1255.,-745.},{468.,190.},{655.,205.},
            {-540.,-1398.},{35.,-1398.},{435.,-1398.}
        };
        auto Plant=[&](const TCHAR* Species,V Spot,double Yaw,double Scale)
        {
            Kit.Site.Canopy.Add(FName(Species),Kit.At(Spot-Lift(3.)),Yaw,Scale);
        };
        int Count=0;
        for(const auto& Plot:Beds)
        {
            const int J=Count++;
            const V Spot(Plot[0],Plot[1],0.);
            Plant(J%3==1?TEXT("Caltha"):TEXT("Willowherb"),Spot,2.4*J,.86+.13*(J%4));
            Plant(J%2?TEXT("Fern"):TEXT("Caltha"),Spot+Compass(1.7*J)*30.,1.3*J,.6+.1*(J%3));
        }
    }

    // Ten rooms and lookouts, each with one chest and its own way there. Between
    // them the walks use the gate, the postern, the field arch and the barley ramp,
    // all four stairs, and every bridge between two roofs.
    void Sockets()
    {
        const V Road(3100.,0.,0.),Gate(1960.,0.,0.),Yard(1200.,0.,0.);
        // The harvest hall, straight across the courtyard.
        Kit.Chest(V(-1850.,-210.,0.),0.,INDEX_NONE,TEXT("Harvest hall"));
        Kit.Walk({Road,Gate,Yard,V(300.,-80.,0.),V(-1000.,-210.,0.),V(-1290.,-210.,0.),V(-1708.,-210.,0.)});
        // The granary. In by the postern, up to the wall walk and through the oast.
        Kit.Chest(V(-1850.,-780.,WalkZ),0.,Granary[1],TEXT("Harvest hall"));
        Kit.Walk({V(-280.,-2600.,0.),V(-280.,-1950.,0.),V(-280.,-1660.,0.),V(-280.,-1300.,0.),V(-60.,-700.,0.),V(235.,-700.,0.),
            V(235.,-850.,0.),V(235.,-1440.,WalkZ),V(235.,-1610.,WalkZ),V(-1060.,-1610.,WalkZ),V(-1400.,-1600.,WalkZ),
            V(-1400.,-1240.,WalkZ),V(-1400.,-780.,WalkZ),V(-1708.,-780.,WalkZ)});
        // The store below the threshing deck, by the arch from the fields.
        Kit.Chest(V(250.,812.,0.),Quarter,INDEX_NONE,TEXT("Threshing house"));
        Kit.Walk({V(-400.,2500.,0.),V(-400.,1600.,0.),V(-400.,1455.,0.),V(-400.,1250.,0.),V(-200.,1020.,0.),V(100.,960.,0.),
            V(250.,954.,0.)});
        // The still house in the foot of the drum.
        Kit.Chest(V(1450.,-1975.,0.),Quarter,INDEX_NONE,TEXT("Round tower"));
        Kit.Walk({Road,Gate,Yard,V(900.,-600.,0.),V(1000.,-1150.,0.),V(1033.,-1223.,0.),V(1139.,-1329.,0.),V(1245.,-1435.,0.),
            V(1450.,-1833.,0.)});
        // The map room, along the open end of the wall walk.
        Kit.Chest(V(1785.,-1640.,WalkZ),Pi,DrumFloor,TEXT("Round tower"));
        Kit.Walk({Road,Gate,Yard,V(700.,-300.,0.),V(235.,-700.,0.),V(235.,-850.,0.),V(235.,-1440.,WalkZ),V(235.,-1640.,WalkZ),
            V(1010.,-1640.,WalkZ),V(1643.,-1640.,WalkZ)});
        // The top of the drum. Up the barley ramp and right along the front.
        Kit.Chest(V(1213.,-1877.,DeckZ),Eighth,DrumDeck,TEXT("Round tower"));
        Kit.Walk({V(1000.,2600.,0.),V(900.,1590.,0.),V(690.,1590.,0.),V(60.,1590.,WalkZ),V(-50.,1590.,WalkZ),V(-50.,1300.,WalkZ),
            V(600.,1150.,WalkZ),V(960.,1335.,WalkZ),V(1200.,1355.,WalkZ),V(1450.,1300.,WalkZ),V(1450.,1060.,WalkZ),V(1450.,430.,WalkZ),
            V(1450.,-430.,WalkZ),V(1450.,-610.,WalkZ),V(1450.,-1200.,DeckZ),V(1450.,-1500.,DeckZ),V(1313.4,-1776.6,DeckZ)});
        // The belfry, by both flights of the grand stair.
        Kit.Chest(V(-1700.,750.,DeckZ),0.,TowerDeck,TEXT("Bell tower"));
        Kit.Walk({Road,Gate,Yard,V(850.,330.,0.),V(760.,585.,0.),V(580.,585.,0.),V(-10.,585.,WalkZ),V(-270.,585.,WalkZ),
            V(-860.,585.,DeckZ),V(-1000.,620.,DeckZ),V(-1250.,640.,DeckZ),V(-1558.,750.,DeckZ)});
        // The ringing chamber below it, across the threshing floor.
        Kit.Chest(V(-1690.,940.,WalkZ),0.,TowerFloor,TEXT("Bell tower"));
        Kit.Walk({V(1000.,2600.,0.),V(900.,1590.,0.),V(690.,1590.,0.),V(60.,1590.,WalkZ),V(-50.,1590.,WalkZ),V(-50.,1300.,WalkZ),
            V(-600.,1000.,WalkZ),V(-1000.,930.,WalkZ),V(-1300.,930.,WalkZ),V(-1548.,940.,WalkZ)});
        // The gate loft, through the gap in the clerestory and over the bastion.
        Kit.Chest(V(1736.,-250.,WalkZ),Pi,GateLoft[0],TEXT("Gatehouse"));
        Kit.Walk({Road,Gate,Yard,V(850.,330.,0.),V(760.,585.,0.),V(580.,585.,0.),V(-10.,585.,WalkZ),V(-140.,585.,WalkZ),
            V(-140.,900.,WalkZ),V(300.,1080.,WalkZ),V(960.,1335.,WalkZ),V(1200.,1355.,WalkZ),V(1450.,1300.,WalkZ),V(1450.,1060.,WalkZ),
            V(1450.,430.,WalkZ),V(1450.,-100.,WalkZ),V(1594.,-250.,WalkZ)});
        // The fruit store in the bastion, behind the front rampart.
        Kit.Chest(V(1623.,1573.,0.),-3.*Eighth,INDEX_NONE,TEXT("Bastion"));
        Kit.Walk({Road,Gate,Yard,V(1205.,500.,0.),V(1205.,800.,0.),V(1110.,1060.,0.),V(1210.,1160.,0.),V(1522.6,1472.6,0.)});
    }

#if !UE_BUILD_SHIPPING
    // Measures the finished build against its brief. First holds the number of
    // panels, boxes, chests and walks that were there before it.
    void Audit(const int (&First)[4]) const
    {
        const auto& Plan=Kit.Site.Architecture;
        const auto& Solids=Kit.Site.Obstacles;
        double Rim=0.,Crest=0.;
        int Loose=0,Astray=0,Points=0;
        auto Mark=[&](V World)
        {
            const V P=Kit.Heading.UnrotateVector(World-Kit.Origin);
            Rim=FMath::Max(Rim,P.Size2D());
            Crest=FMath::Max(Crest,P.Z);
            return P.Z;
        };
        for(int Id=First[0];Id<Plan.Panels.Num();++Id)
        {
            const auto& Piece=Plan.Panels[Id];
            double Low=1.e6;
            for(const int K:Piece.Boxes)for(int J=0;J<8;++J)
            {
                const V Corner(J&1?1.:-1.,J&2?1.:-1.,J&4?1.:-1.);
                Low=FMath::Min(Low,Mark(Solids[K].Center+Solids[K].Rotation.RotateVector(Solids[K].Extent*Corner)));
            }
            for(const V& P:Piece.Paint->P)Mark(P);
            Points+=Piece.Paint->P.Num();
            // Only what is bedded in the ground may go without a support.
            if(Piece.Supports.IsEmpty() && Low>0.)++Loose;
        }
        const int Panels=Plan.Panels.Num()-First[0],Boxes=Solids.Num()-First[1],Chests=Plan.Rooms.Num()-First[2];
        for(int K=0;K<Chests;++K)
        {
            const auto& Socket=Plan.Rooms[First[2]+K];
            const V Reach=Plan.Walks[First[3]+K].Last()-Socket.Foot;
            if(Reach.Size()<134. || Reach.Size()>150. || (Reach.GetSafeNormal()|Socket.Facing.GetAxisX())<.999)++Astray;
        }
        const bool Good=Panels>=190 && Panels<=300 && Boxes<500 && Rim<=2920. && Crest<=1900. && Loose==0 && Astray==0;
        UE_LOG(LogTemp,Display,TEXT("Barley Abbey. %d panels, %d boxes, %d points, %d chests, rim %.0f, top %.0f"),
            Panels,Boxes,Points,Chests,Rim,Crest);
        UE_CLOG(!Good,LogTemp,Warning,TEXT("Barley Abbey breaks its brief. %d panels, %d boxes, rim %.0f, top %.0f, %d loose, %d astray"),
            Panels,Boxes,Rim,Crest,Loose,Astray);
    }
#endif

    // Supports come before whatever stands on them. Every call but Planting makes
    // panels, so none of them may be skipped on any machine.
    void Build()
    {
#if !UE_BUILD_SHIPPING
        const auto& Plan=Kit.Site.Architecture;
        const int First[4]={Plan.Panels.Num(),Kit.Site.Obstacles.Num(),Plan.Rooms.Num(),Plan.Walks.Num()};
#endif
        Gatehouse();
        Ramparts();
        MaltDrum();
        SouthStairs();
        WallWalks();
        Oast();
        HarvestHall();
        BellTower();
        Clerestory();
        ThreshingDeck();
        HighWalls();
        Bastion();
        Rooms();
        Stores();
        Courtyard();
        DeckGoods();
        Outworks();
        Fair();
        Planting();
        Sockets();
#if !UE_BUILD_SHIPPING
        Audit(First);
#endif
    }
};
}

void Barley(FNightLandscape& Site,FVector Origin,double Yaw)
{
    BarleyArt::FAbbey(Site,Origin,Yaw).Build();
}
}
